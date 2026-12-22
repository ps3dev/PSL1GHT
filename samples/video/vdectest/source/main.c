// Video decoder test: decodes a short H.264 stream with libvdec and checks the picture
// information the decoder reports in vdecH264Info.
//
// data/testsrc.h264 is 10 frames of ffmpeg's testsrc, 320x240, made with
//   ffmpeg -f lavfi -i testsrc=size=320x240:rate=30 -frames:v 10 -c:v libx264 -profile:v main
//          -level 3.0 -bf 2 -x264-params "aud=1:keyint=10:scenecut=0:bframes=2:b-adapt=0"
//          -color_primaries bt709 -color_trc bt709 -colorspace bt709 -pix_fmt yuv420p
//          -f h264 testsrc.h264
// Its headers give what the decoder must report: picture order counts 0, 2, 4, ... 18 in output
// order (with B-frames they are coded as 0, 6, 2, 4, 12, ...), VUI with video signal type,
// BT.709 colour description and timing info, progressive frames and CABAC.
// Every access unit starts with an access unit delimiter, which is where the stream is split.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <unistd.h>
#include <malloc.h>
#include <ppu-asm.h>
#include <ppu-types.h>

#include <sys/process.h>
#include <sysmodule/sysmodule.h>
#include <codec/vdec.h>

#include "testsrc_h264.h"

SYS_PROCESS_PARAM(1001, 0x100000);

#define WIDTH			320
#define HEIGHT			240
#define FRAMES			10
#define MAX_AUS			32

static volatile u32 aus_done = 0;
static volatile u32 pics_out = 0;
static volatile u32 seq_done = 0;
static volatile u32 dec_error = 0;

// the decoder writes the picture with DMA: it must be 128-byte aligned
static u32 picture[WIDTH*HEIGHT] __attribute__((aligned(128)));

static u32 vdec_callback(u32 handle,u32 msgtype,u32 msgdata,u32 arg)
{
	switch(msgtype) {
		case VDEC_CALLBACK_AUDONE: aus_done++; break;
		case VDEC_CALLBACK_PICOUT: pics_out++; break;
		case VDEC_CALLBACK_SEQDONE: seq_done = 1; break;
		case VDEC_CALLBACK_ERROR: dec_error = msgdata ? msgdata : 1; break;
	}
	return 0;
}

// Access units start at each access unit delimiter (NAL unit type 9), start code included.
static u32 split_aus(const u8 *data,u32 size,u32 *start,u32 *len)
{
	u32 i, n = 0;

	for(i=0;i + 3 < size && n < MAX_AUS;i++) {
		if(data[i]==0 && data[i + 1]==0 && data[i + 2]==1 && (data[i + 3]&0x1f)==9) {
			u32 at = (i > 0 && data[i - 1]==0) ? i - 1 : i;
			if(n) len[n - 1] = at - start[n - 1];
			start[n++] = at;
		}
	}
	if(n) len[n - 1] = size - start[n - 1];
	return n;
}

static int check(const char *what,int value,int expected)
{
	if(value==expected) return 0;
	printf("  %s: %d, expected %d\n",what,value,expected);
	return 1;
}

static int take_pictures(u32 handle,u32 *taken)
{
	vdecPictureFormat format;
	int errors = 0;

	format.format_type = VDEC_PICFMT_ARGB32;
	format.alpha = 0xff;

	while(*taken < pics_out) {
		u32 item_addr = 0;
		const vdecPicture *pic;
		const vdecH264Info *info;
		const u8 *raw;
		s32 ret;
		u32 n = *taken;

		ret = vdecGetPicItem(handle,&item_addr);
		if(ret) { printf("vdecGetPicItem: 0x%08x\n",ret); return errors + 1; }

		pic = (const vdecPicture*)(u64)item_addr;
		info = (const vdecH264Info*)(u64)pic->codec_specific_addr;
		raw = (const u8*)info;

		printf("picture %u: pic_order_count %d %d, pic_struct %u\n",n,info->pic_order_count[0],
			info->pic_order_count[1],info->pic_struct);
		errors += check("pic_order_count[0]",info->pic_order_count[0],2*n);

		if(n==0) {
			u32 i;

			printf("  bytes 12-35 of the info:");
			for(i=12;i<36;i++) printf(" %02x",raw[i]);
			printf("\n");

			errors += check("width",info->width,WIDTH);
			errors += check("height",info->height,HEIGHT);
			errors += check("vui_parameters_present_flag",info->vui_parameters_present_flag,1);
			errors += check("frame_mbs_only_flag",info->frame_mbs_only_flag,1);
			errors += check("video_signal_type_present_flag",info->video_signal_type_present_flag,1);
			errors += check("video_full_range_flag",info->video_full_range_flag,0);
			errors += check("color_description_present_flag",info->color_description_present_flag,1);
			errors += check("color_primaries",info->color_primaries,1);
			errors += check("transfer_characteristics",info->transfer_characteristics,1);
			errors += check("matrix_coefficients",info->matrix_coefficients,1);
			errors += check("timing_info_present_flag",info->timing_info_present_flag,1);
			errors += check("fixed_frame_rate_flag",info->fixed_frame_rate_flag,0);
			errors += check("entropy_coding_mode_flag",info->entropy_coding_mode_flag,1);
		}

		// convert with the matrix the stream asks for: matrix_coefficients 1 is BT.709
		format.color_matrix = (info->matrix_coefficients==1) ? VDEC_COLOR_MATRIX_BT709 :
															   VDEC_COLOR_MATRIX_BT601;
		ret = vdecGetPicture(handle,&format,picture);
		if(ret) { printf("vdecGetPicture: 0x%08x\n",ret); return errors + 1; }
		(*taken)++;
	}
	return errors;
}

int main(int argc,const char *argv[])
{
	vdecType type;
	vdecAttr attr;
	vdecConfig config;
	vdecClosure closure;
	u32 handle = 0, taken = 0, i, count;
	u32 au_start[MAX_AUS], au_len[MAX_AUS];
	void *mem;
	int errors = 0;
	s32 ret;

	printf("vdectest started...\n");
	printf("sizeof(vdecH264Info) %u, pic_order_count at %u, nalUnitPresentFlags at %u\n",
		(u32)sizeof(vdecH264Info),(u32)offsetof(vdecH264Info,pic_order_count),
		(u32)offsetof(vdecH264Info,nalUnitPresentFlags));

	ret = sysModuleLoad(SYSMODULE_VDEC_H264);
	if(ret) { printf("sysModuleLoad: 0x%08x\n",ret); return 1; }

	type.codec_type = VDEC_CODEC_TYPE_H264;
	type.profile_level = 42;		// level 4.2
	ret = vdecQueryAttr(&type,&attr);
	if(ret) { printf("vdecQueryAttr: 0x%08x\n",ret); errors++; goto unload; }

	mem = memalign(1024*1024,attr.mem_size);
	if(!mem) { printf("no memory for the decoder (%u bytes)\n",attr.mem_size); errors++; goto unload; }
	config.mem_addr = (u32)(u64)mem;
	config.mem_size = attr.mem_size;
	config.ppu_thread_prio = 400;
	config.ppu_thread_stack_size = 0x4000;
	config.spu_thread_prio = 200;
	config.num_spus = 1;

	closure.fn = (u32)__get_opd32(vdec_callback);
	closure.arg = 0;

	ret = vdecOpen(&type,&config,&closure,&handle);
	if(ret) { printf("vdecOpen: 0x%08x\n",ret); errors++; goto freemem; }

	ret = vdecStartSequence(handle);
	if(ret) { printf("vdecStartSequence: 0x%08x\n",ret); errors++; goto close; }

	count = split_aus(testsrc_h264,testsrc_h264_size,au_start,au_len);
	printf("%u access units\n",count);

	for(i=0;i<count && !dec_error;i++) {
		vdecAU au;

		memset(&au,0,sizeof(au));
		au.packet_addr = (u32)(u64)(testsrc_h264 + au_start[i]);
		au.packet_size = au_len[i];
		au.pts.low = au.pts.hi = VDEC_TS_INVALID;
		au.dts.low = au.dts.hi = VDEC_TS_INVALID;

		ret = vdecDecodeAu(handle,VDEC_DECODER_MODE_NORMAL,&au);
		if(ret) { printf("vdecDecodeAu %u: 0x%08x\n",i,ret); errors++; break; }

		while(aus_done <= i && !dec_error) {
			errors += take_pictures(handle,&taken);
			usleep(1000);
		}
		errors += take_pictures(handle,&taken);
	}

	ret = vdecEndSequence(handle);
	if(ret) { printf("vdecEndSequence: 0x%08x\n",ret); errors++; }
	while(!seq_done && !dec_error) {
		errors += take_pictures(handle,&taken);
		usleep(1000);
	}
	errors += take_pictures(handle,&taken);

	if(dec_error) { printf("decoder error 0x%08x\n",dec_error); errors++; }
	errors += check("pictures",taken,FRAMES);

close:
	vdecClose(handle);
freemem:
	free(mem);
unload:
	sysModuleUnload(SYSMODULE_VDEC_H264);

	printf("vdectest done: %s (%d errors)\n",errors ? "FAIL" : "PASS",errors);
	return 0;
}
