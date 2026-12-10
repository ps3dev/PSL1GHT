/*
 * prxload - loads the hellomod PRX module (built in module/), starts it and
 * calls its exports through the stub library libhellomod.a.
 *
 * The module's container must match how this program was booted: a raw .elf
 * loads hellomod.prx, a .fake.self loads hellomod.fake.sprx and a signed .self
 * loads hellomod.sprx.  The program simply tries them in that order.
 */
#include <stdio.h>
#include <sys/prx.h>

extern int hellomod_greet(char *buf, int size);
extern int hellomod_calls(void);
extern long long hellomod_uptime(void);

static const char *containers[] = {
	"/app_home/hellomod.sprx",
	"/app_home/hellomod.fake.sprx",
	"/app_home/hellomod.prx",
};

int main(int argc, char *argv[])
{
	sysPrxId id = -1;
	s32 res, modres = 0;
	char buf[64];
	unsigned i;
	int len, calls, ok;

	for (i = 0; i < sizeof(containers) / sizeof(containers[0]); i++) {
		id = sysPrxLoadModule(containers[i], 0, NULL);
		printf("load %s -> 0x%08x\n", containers[i], (unsigned)id);
		if (id >= 0) break;
	}
	if (id < 0) {
		printf("PRX_FAIL: no container could be loaded\n");
		return 1;
	}

	/* Runs the module's module_start; modres receives its return value. */
	res = sysPrxStartModule(id, 0, NULL, &modres, 0, NULL);
	printf("start -> 0x%08x, module_start returned %d\n", (unsigned)res, modres);
	if (res < 0) {
		printf("PRX_FAIL: sysPrxStartModule\n");
		return 1;
	}

	/* The module's exports are now ordinary function calls. */
	len = hellomod_greet(buf, sizeof(buf));
	printf("hellomod_greet: \"%s\" (%d chars)\n", buf, len);
	calls = hellomod_calls();
	printf("hellomod_calls: %d\n", calls);
	printf("hellomod_uptime: %lld us\n", hellomod_uptime());
	ok = len == 24 && calls == 1;   /* module_start ran, and its data is writable */

	res = sysPrxStopModule(id, 0, NULL, &modres, 0, NULL);
	printf("stop -> 0x%08x, module_stop returned %d\n", (unsigned)res, modres);
	res = sysPrxUnloadModule(id, 0, NULL);
	printf("unload -> 0x%08x\n", (unsigned)res);

	printf(ok ? "PRX_OK\n" : "PRX_FAIL\n");
	return !ok;
}
