/*
 * rsxtimestamp - exercises rsxSetTimeStamp() and gcmGetTimeStamp().
 *
 * Every frame writes timestamp 0, clears the screen to a changing colour,
 * writes timestamp 1, then reads both back and checks that the clear took
 * a positive, sane amount of GPU time and that frames move forward in time.
 *
 * A graphics exception handler is installed, and a frame that never finishes
 * within WAIT_TIMEOUT_US counts as "RSX stopped", so a fault is reported
 * instead of hanging silently.
 *
 * Results go to stdout and to LOG_PATH (flushed after every line, so the file
 * survives a console that has to be switched off).
 * Runs for RUN_FRAMES frames, or until START is pressed or the XMB quits it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <malloc.h>
#include <ppu-types.h>

#include <io/pad.h>
#include <rsx/rsx.h>
#include <lv2/systime.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>

#define CB_SIZE				0x100000
#define HOST_SIZE			(32*1024*1024)
#define FB_COUNT			2

#define TS_BEGIN			0
#define TS_END				1
#define WAIT_LABEL_INDEX	255
#define WAIT_TIMEOUT_US		2000000		/* 2 s: far longer than any frame */

#define RUN_FRAMES			1800		/* about 30 seconds at 60 Hz */
#define REPORT_EVERY		60
#define MAX_CLEAR_NS		100000000ULL	/* 100 ms */

#define LOG_PATH			"/dev_hdd0/tmp/rsxtimestamp.log"

static gcmContextData *context;
static gcmSurface surface;
static FILE *log_file;

static u32 display_width;
static u32 display_height;
static u32 color_pitch;
static u32 color_offset[FB_COUNT];
static u32 depth_pitch;
static u32 depth_offset;
static u32 fb = 0;

static volatile int running = 1;
static volatile u32 gfx_exceptions = 0;
static volatile u32 gfx_exception_value = 0;

static void logLine(const char *fmt,...)
{
	va_list args;

	va_start(args,fmt);
	vprintf(fmt,args);
	va_end(args);
	fflush(stdout);

	if(log_file) {
		va_start(args,fmt);
		vfprintf(log_file,fmt,args);
		va_end(args);
		fflush(log_file);
	}
}

static void graphics_exception(const u32 val)
{
	/* runs on another thread: only record it; the main loop logs it */
	gfx_exception_value = val;
	gfx_exceptions++;
}

static void sysutil_exit_callback(u64 status,u64 param,void *usrdata)
{
	if(status==SYSUTIL_EXIT_GAME)
		running = 0;
}

static void initScreen()
{
	videoState state;
	videoResolution res;
	videoConfiguration vconfig;
	u32 i;
	void *host_addr = memalign(1024*1024,HOST_SIZE);

	rsxInit(&context,CB_SIZE,HOST_SIZE,host_addr);

	videoGetState(0,0,&state);
	videoGetResolution(state.displayMode.resolution,&res);

	memset(&vconfig,0,sizeof(vconfig));
	vconfig.resolution = state.displayMode.resolution;
	vconfig.format = VIDEO_BUFFER_FORMAT_XRGB;
	vconfig.pitch = res.width*4;
	videoConfigure(0,&vconfig,NULL,0);

	display_width = res.width;
	display_height = res.height;
	color_pitch = display_width*4;
	depth_pitch = display_width*4;

	gcmSetFlipMode(GCM_FLIP_VSYNC);

	for(i=0;i<FB_COUNT;i++) {
		void *buffer = rsxMemalign(64,display_height*color_pitch);
		rsxAddressToOffset(buffer,&color_offset[i]);
		gcmSetDisplayBuffer(i,color_offset[i],color_pitch,display_width,display_height);
	}
	rsxAddressToOffset(rsxMemalign(64,display_height*depth_pitch),&depth_offset);

	memset(&surface,0,sizeof(surface));
	surface.colorFormat = GCM_SURFACE_X8R8G8B8;
	surface.colorTarget = GCM_SURFACE_TARGET_0;
	surface.colorLocation[0] = GCM_LOCATION_RSX;
	surface.colorPitch[0] = color_pitch;
	for(i=1;i<GCM_MAX_MRT_COUNT;i++) {
		surface.colorLocation[i] = GCM_LOCATION_RSX;
		surface.colorOffset[i] = color_offset[0];
		surface.colorPitch[i] = 64;
	}
	surface.depthFormat = GCM_SURFACE_ZETA_Z24S8;
	surface.depthLocation = GCM_LOCATION_RSX;
	surface.depthOffset = depth_offset;
	surface.depthPitch = depth_pitch;
	surface.type = GCM_SURFACE_TYPE_LINEAR;
	surface.antiAlias = GCM_SURFACE_CENTER_1;
	surface.width = display_width;
	surface.height = display_height;

	*(vu32*)gcmGetLabelAddress(WAIT_LABEL_INDEX) = 0;
	gcmResetFlipStatus();
}

static u32 frameColor(u32 frame)
{
	u32 step = frame%768;
	u32 v = step%256;

	if(step<256) return ((255 - v)<<16) | (v<<8);	/* red to green */
	if(step<512) return ((255 - v)<<8) | v;			/* green to blue */
	return (v<<16) | (255 - v);						/* blue to red */
}

static void clearScreen(u32 color)
{
	surface.colorOffset[0] = color_offset[fb];
	rsxSetSurface(context,&surface);
	rsxSetColorMask(context,GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
	rsxSetColorMaskMrt(context,0);
	rsxSetScissor(context,0,0,display_width,display_height);
	rsxSetClearColor(context,color);
	rsxSetClearDepthStencil(context,0xffffff00);
	rsxClearSurface(context,GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A | GCM_CLEAR_Z | GCM_CLEAR_S);
}

/* flip, then wait for the frame's label; returns 0 if the RSX never got there */
static int finishFrame(u32 label)
{
	u64 start;

	rsxSetWriteBackendLabel(context,WAIT_LABEL_INDEX,label);
	gcmSetFlip(context,fb);
	rsxFlushBuffer(context);
	gcmSetWaitFlip(context);

	start = sysGetSystemTime();
	while(*(vu32*)gcmGetLabelAddress(WAIT_LABEL_INDEX)!=label) {
		if(gfx_exceptions || sysGetSystemTime() - start>WAIT_TIMEOUT_US)
			return 0;
		usleep(30);
	}

	start = sysGetSystemTime();
	while(gcmGetFlipStatus()!=0) {
		if(gfx_exceptions || sysGetSystemTime() - start>WAIT_TIMEOUT_US)
			return 0;
		usleep(200);
	}
	gcmResetFlipStatus();

	fb ^= 1;
	return 1;
}

int main(int argc,const char *argv[])
{
	padInfo padinfo;
	padData paddata;
	u32 frame,label = 0,i;
	u64 prev_begin = 0;
	u32 failures = 0;
	int stopped = 0;

	memset(&paddata, 0, sizeof(paddata));

	log_file = fopen(LOG_PATH,"a");

	logLine("rsxtimestamp started (log: %s)\n",log_file ? LOG_PATH : "stdout only");

	ioPadInit(7);
	sysUtilRegisterCallback(0,sysutil_exit_callback,NULL);
	initScreen();
	gcmSetGraphicsHandler(graphics_exception);

	logLine("display %ux%u, running %u frames (START to stop early)\n",display_width,display_height,RUN_FRAMES);

	for(frame=1;running && frame<=RUN_FRAMES;frame++) {
		u64 ts_begin,ts_end;

		sysUtilCheckCallback();
		ioPadGetInfo(&padinfo);
		for(i=0;i<MAX_PADS;i++) {
			if(padinfo.status[i]) {
				ioPadGetData(i,&paddata);
				if(paddata.BTN_START) running = 0;
			}
		}

		/* the commands under test: time a full-screen clear */
		rsxSetTimeStamp(context,TS_BEGIN);
		clearScreen(frameColor(frame));
		rsxSetTimeStamp(context,TS_END);

		/* the backend writes reports in order, so once the frame's label lands both reports have too */
		if(!finishFrame(++label)) {
			stopped = 1;
			break;
		}

		ts_begin = gcmGetTimeStamp(TS_BEGIN);
		ts_end = gcmGetTimeStamp(TS_END);

		/* a full-screen clear takes microseconds; anything past MAX_CLEAR_NS is a broken reading */
		if(ts_end<ts_begin || ts_begin<=prev_begin || ts_end - ts_begin>MAX_CLEAR_NS) {
			failures++;
			if(failures<=10)
				logLine("frame %u: BAD timestamps begin=0x%016llx end=0x%016llx previous begin=0x%016llx\n",
					frame,(unsigned long long)ts_begin,(unsigned long long)ts_end,(unsigned long long)prev_begin);
		} else if(frame%REPORT_EVERY==0) {
			logLine("frame %u: clear took %llu ns, %llu ns since previous frame (begin=0x%016llx end=0x%016llx)\n",
				frame,(unsigned long long)(ts_end - ts_begin),(unsigned long long)(ts_begin - prev_begin),
				(unsigned long long)ts_begin,(unsigned long long)ts_end);
		}
		prev_begin = ts_begin;
	}

	if(gfx_exceptions)
		logLine("graphics exception 0x%x (%u times)\n",gfx_exception_value,gfx_exceptions);

	if(stopped) {
		logLine("rsxtimestamp done: RSX stopped at frame %u: FAIL\n",frame);
	} else {
		rsxFinish(context,1);
		logLine("rsxtimestamp done: %u frames, %u bad timestamp pairs: %s\n",
			frame - 1,failures,(failures || gfx_exceptions) ? "FAIL" : "PASS");
	}

	ioPadEnd();
	if(log_file) fclose(log_file);
	return 0;
}
