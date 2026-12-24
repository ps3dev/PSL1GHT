// Prints what libsysutil_avconf_ext knows: the gamma and size of the screen, and the audio
// devices connected, such as microphones and headsets. Output goes to the TTY.

#include <stdio.h>
#include <math.h>
#include <ppu-types.h>

#include <sys/process.h>
#include <sysmodule/sysmodule.h>
#include <sysutil/video.h>
#include <sysutil/avconf_ext.h>

SYS_PROCESS_PARAM(1001, 0x100000);

static audioDeviceInfo devices[AUDIO_DEVICES_MAX];

static void print_devices(const char *what,s32 count)
{
	s32 i;

	if(count < 0) { printf("audio %s: error 0x%08x\n",what,count); return; }

	printf("audio %s: %d\n",what,count);
	for(i=0;i<count && i<AUDIO_DEVICES_MAX;i++)
		printf("  %u: %.64s, port type %u, %u channels\n",devices[i].deviceNumber,devices[i].name,
			devices[i].portType,devices[i].availableModes[0].channel);
}

int main(int argc,const char *argv[])
{
	f32 gamma = 0.0f, changed = 0.0f, inches = 0.0f;
	s32 ret;

	ret = sysModuleLoad(SYSMODULE_AVCONF_EXT);
	if(ret) { printf("sysModuleLoad: 0x%08x\n",ret); return 1; }

	// change the gamma, and put it back
	ret = videoGetGamma(VIDEO_PRIMARY,&gamma);
	if(ret) printf("videoGetGamma: 0x%08x\n",ret);
	else {
		printf("gamma: %.2f\n",gamma);

		ret = videoSetGamma(VIDEO_PRIMARY,1.1f);
		if(!ret) ret = videoGetGamma(VIDEO_PRIMARY,&changed);
		printf("gamma set to 1.10: %s\n",!ret && fabsf(changed - 1.1f) < 0.01f ? "ok" : "FAILED");
		videoSetGamma(VIDEO_PRIMARY,gamma);
	}

	ret = videoGetScreenSize(VIDEO_PRIMARY,&inches);
	if(ret==(s32)VIDEO_ERROR_VALUE_IS_NOT_SET) printf("screen size: not set\n");
	else if(ret) printf("videoGetScreenSize: 0x%08x\n",ret);
	else printf("screen size: %.1f inches\n",inches);

	print_devices("inputs",audioInGetAvailableDeviceInfo(AUDIO_DEVICES_MAX,devices));
	print_devices("outputs",audioOutGetAvailableDeviceInfo(AUDIO_DEVICES_MAX,devices));

	sysModuleUnload(SYSMODULE_AVCONF_EXT);
	printf("avconftest done\n");
	return 0;
}
