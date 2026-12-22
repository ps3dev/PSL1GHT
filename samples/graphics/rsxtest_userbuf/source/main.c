// Test for command buffers of your own: rsxSetupContextData, and rsxSetCurrentBuffer with
// rsxSetUserCallback.
//
// Each check fills a 4 KB buffer with 3000 two-word commands, far more than fit. The callback,
// called when a command does not fit before the end, counts the calls and starts over at the
// beginning of the buffer. The buffer is followed by guard words that no command may touch.
// The RSX never runs these buffers: only how librsx fills them is checked.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <ppu-types.h>

#include <sys/process.h>
#include <rsx/rsx.h>

SYS_PROCESS_PARAM(1001, 0x100000);

#define CB_SIZE		0x100000
#define HOST_SIZE	(32*1024*1024)

#define BUF_BYTES	4096
#define BUF_WORDS	(BUF_BYTES/4)
#define GUARD_WORDS	64
#define GUARD		0xdeadbeef
#define COMMANDS	3000

static u32 buffer[BUF_WORDS + GUARD_WORDS] __attribute__((aligned(128)));
static u32 wraps;

static s32 wrap_callback(gcmContextData *context,u32 count)
{
	wraps++;
	context->current = context->begin;
	return 0;
}

static void clear_buffer()
{
	u32 i;

	for(i=0;i<BUF_WORDS + GUARD_WORDS;i++)
		buffer[i] = (i < BUF_WORDS) ? 0 : GUARD;
	wraps = 0;
}

static int fill_and_check(const char *name,gcmContextData *context)
{
	u32 i;
	int errors = 0;

	for(i=0;i<COMMANDS;i++)
		rsxSetClearColor(context,i);

	for(i=BUF_WORDS;i<BUF_WORDS + GUARD_WORDS;i++) {
		if(buffer[i]!=GUARD) {
			printf("  guard word %u overwritten\n",i - BUF_WORDS);
			errors++;
			break;
		}
	}
	if(wraps==0) {
		printf("  the callback was never called\n");
		errors++;
	}
	if(context->current < context->begin || context->current > context->end) {
		printf("  context->current is outside the buffer\n");
		errors++;
	}

	printf("%s: %s (%u callbacks, %d errors)\n",name,errors ? "FAIL" : "PASS",wraps,errors);
	return errors;
}

int main(int argc,const char *argv[])
{
	gcmContextData own;
	gcmContextData *context = NULL;
	gcmContextData *user = NULL;
	void *host_addr = memalign(1024*1024,HOST_SIZE);
	int errors = 0;
	u32 words;

	printf("rsxtest_userbuf started...\n");

	if(rsxInit(&context,CB_SIZE,HOST_SIZE,host_addr)!=0) {
		printf("rsxInit failed\n");
		return 1;
	}

	// rsxSetupContextData: the end of the buffer, then the callback
	printf("rsxSetupContextData: start\n");
	clear_buffer();
	memset(&own,0,sizeof(own));
	rsxSetupContextData(&own,buffer,BUF_BYTES,wrap_callback);
	words = (u32)(own.end - own.begin);
	printf("  context->end is %u words after begin (expected %u)\n",words,BUF_WORDS - 1);
	if(words!=BUF_WORDS - 1) {
		// filling it would write far past the buffer
		printf("rsxSetupContextData: FAIL (buffer not filled)\n");
		errors++;
	} else
		errors += fill_and_check("rsxSetupContextData",&own);

	// rsxSetCurrentBuffer with rsxSetUserCallback: the callback must be callable
	printf("rsxSetCurrentBuffer/rsxSetUserCallback: start\n");
	clear_buffer();
	rsxSetCurrentBuffer(&user,buffer,BUF_BYTES);
	rsxSetUserCallback(wrap_callback);
	errors += fill_and_check("rsxSetCurrentBuffer/rsxSetUserCallback",user);

	rsxSetDefaultCommandBuffer(&context);

	printf("rsxtest_userbuf done: %s\n",errors ? "FAIL" : "PASS");
	return 0;
}
