// Audio decoder test: decodes a short MP3 with libadec and checks the sound that comes out.
//
// data/tone.mp3 is half a second at 48 kHz, 440 Hz on the left and 1000 Hz, half as loud, on the
// right, made with
//   ffmpeg -f lavfi -i "aevalsrc=0.5*sin(2*PI*440*t)|0.25*sin(2*PI*1000*t):s=48000:d=0.5"
//          -c:a libmp3lame -b:a 128k -write_xing 0 -id3v2_version 0 tone.mp3
// LAME scales its input by 0.95, so the peaks to expect are 0.475 and 0.2375.
// An access unit is one MP3 frame, 1152 samples for each channel.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <malloc.h>
#include <ppu-asm.h>
#include <ppu-types.h>

#include <sys/process.h>
#include <sysmodule/sysmodule.h>
#include <codec/adec.h>

#include "tone_mp3.h"

SYS_PROCESS_PARAM(1001, 0x100000);

#define RATE			48000
#define FRAME_SAMPLES	1152
#define MAX_FRAMES		32
#define TIMEOUT_MS		5000

static volatile u32 aus_done = 0;
static volatile u32 pcms_out = 0;
static volatile u32 seq_done = 0;
static volatile u32 dec_error = 0;

// the output, as interleaved stereo; every frame starts 128-byte aligned
static f32 pcm[MAX_FRAMES][FRAME_SAMPLES*2] __attribute__((aligned(128)));

static u32 adec_callback(u32 handle,u32 msgtype,u32 msgdata,u32 arg)
{
	switch(msgtype) {
		case ADEC_CALLBACK_AUDONE: aus_done++; break;
		case ADEC_CALLBACK_PCMOUT: pcms_out++; break;
		case ADEC_CALLBACK_SEQDONE: seq_done = 1; break;
		case ADEC_CALLBACK_ERROR: dec_error = msgdata ? msgdata : 1; break;
	}
	return 0;
}

// Size of the MPEG-1 layer 3 frame at data, 0 if there is none.
static u32 frame_size(const u8 *data,u32 left)
{
	static const u16 kbps[16] = {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
	static const u16 rates[4] = {441,480,320,0};
	u32 size;

	if(left < 4 || data[0]!=0xff || (data[1]&0xfe)!=0xfa) return 0;
	if(!kbps[data[2]>>4] || !rates[(data[2]>>2)&3]) return 0;
	size = 1440*kbps[data[2]>>4]/rates[(data[2]>>2)&3] + ((data[2]>>1)&1);
	return size <= left ? size : 0;
}

// Waits a millisecond; gives up when the decoder has not answered for too long.
static int wait_ms(u32 *waited)
{
	usleep(1000);
	if(++*waited < TIMEOUT_MS) return 0;
	printf("the decoder does not answer\n");
	return 1;
}

static int take_pcm(u32 handle,u32 *taken)
{
	while(*taken < pcms_out) {
		u32 item_addr = 0;
		const adecPcmItem *item;
		s32 ret;

		ret = adecGetPcmItem(handle,&item_addr);
		if(ret) { printf("adecGetPcmItem: 0x%08x\n",ret); return 1; }

		item = (const adecPcmItem*)(u64)item_addr;
		if(*taken >= MAX_FRAMES || item->size!=sizeof(pcm[0])) {
			printf("frame %u: %u bytes, expected %u\n",*taken,item->size,(u32)sizeof(pcm[0]));
			return 1;
		}

		ret = adecGetPcm(handle,pcm[*taken]);
		if(ret) { printf("adecGetPcm: 0x%08x\n",ret); return 1; }
		(*taken)++;
	}
	return 0;
}

// Checks the frequency and the peak of a channel, over 200 ms in the middle.
static int check_tone(const char *name,int channel,u32 frames,int hz,f32 peak)
{
	const f32 *s = pcm[0] + channel;
	u32 i, first = frames*FRAME_SAMPLES/2 - RATE/10, crossings = 0;
	f32 max = 0.0f;
	int got, ok;

	for(i=first;i<first + RATE/5;i++) {
		if(s[2*i] < 0.0f && s[2*(i + 1)] >= 0.0f) crossings++;
		if(fabsf(s[2*i]) > max) max = fabsf(s[2*i]);
	}
	got = crossings*5;
	ok = abs(got - hz) <= 5 && fabsf(max - peak) < 0.01f;
	printf("%s: %d Hz, peak %.3f: %s\n",name,got,max,ok ? "ok" : "WRONG");
	return !ok;
}

int main(int argc,const char *argv[])
{
	adecType type;
	adecAttr attr;
	adecConfig config;
	adecClosure closure;
	adecParamMp3 param;
	u32 handle = 0, taken = 0, count = 0, at = 0, size, waited;
	void *mem;
	int errors = 0;
	s32 ret;

	printf("adectest started...\n");

	ret = sysModuleLoad(SYSMODULE_ADEC_MP3);
	if(ret) { printf("sysModuleLoad: 0x%08x\n",ret); return 1; }

	type.codec_type = ADEC_CODEC_TYPE_MP3;
	ret = adecQueryAttr(&type,&attr);
	if(ret) { printf("adecQueryAttr: 0x%08x\n",ret); errors++; goto unload; }

	mem = memalign(128,attr.mem_size);
	if(!mem) { printf("no memory for the decoder (%u bytes)\n",attr.mem_size); errors++; goto unload; }
	config.mem_size = attr.mem_size;
	config.mem_addr = (u32)(u64)mem;
	config.ppu_thread_prio = 400;
	config.spu_thread_prio = 200;
	config.ppu_thread_stack_size = 0x4000;

	closure.fn = (u32)__get_opd32(adec_callback);
	closure.arg = 0;

	ret = adecOpen(&type,&config,&closure,&handle);
	if(ret) { printf("adecOpen: 0x%08x\n",ret); errors++; goto freemem; }

	param.word_size = ADEC_MP3_WORD_SIZE_FLOAT;
	ret = adecStartSequence(handle,&param);
	if(ret) { printf("adecStartSequence: 0x%08x\n",ret); errors++; goto close; }

	while(!errors && !dec_error && (size = frame_size(tone_mp3 + at,tone_mp3_size - at))!=0) {
		adecAU au;

		memset(&au,0,sizeof(au));
		au.start_addr = (u32)(u64)(tone_mp3 + at);
		au.size = size;
		au.pts.low = au.pts.hi = ADEC_TS_INVALID;

		ret = adecDecodeAu(handle,&au);
		if(ret) { printf("adecDecodeAu %u: 0x%08x\n",count,ret); errors++; break; }
		at += size;
		count++;

		waited = 0;
		while(aus_done < count && !dec_error && !errors) {
			errors += take_pcm(handle,&taken);
			errors += wait_ms(&waited);
		}
	}

	ret = adecEndSequence(handle);
	if(ret) { printf("adecEndSequence: 0x%08x\n",ret); errors++; }
	waited = 0;
	while(!ret && !seq_done && !dec_error && !errors) {
		errors += take_pcm(handle,&taken);
		errors += wait_ms(&waited);
	}
	if(!errors) errors += take_pcm(handle,&taken);

	printf("%u MP3 frames in, %u blocks of samples out\n",count,taken);
	if(dec_error) { printf("decoder error 0x%08x\n",dec_error); errors++; }
	if(at!=tone_mp3_size) { printf("stopped at byte %u of %u\n",at,(u32)tone_mp3_size); errors++; }
	if(!errors && taken*FRAME_SAMPLES > RATE/4) {
		errors += check_tone("left",0,taken,440,0.475f);
		errors += check_tone("right",1,taken,1000,0.2375f);
	} else
		errors++;

close:
	adecClose(handle);
freemem:
	free(mem);
unload:
	sysModuleUnload(SYSMODULE_ADEC_MP3);

	printf("adectest done: %s (%d errors)\n",errors ? "FAIL" : "PASS",errors);
	return 0;
}
