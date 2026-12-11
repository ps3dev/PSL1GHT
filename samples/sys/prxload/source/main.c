/*
 * prxload - loads the hellomod PRX module (built in module/), starts it and
 * calls its exports through the stub library libhellomod.a.
 *
 * It loads the signed hellomod.sprx: in RPCS3 that works whether this program is
 * a signed or fake-signed SELF; on a console it has been tested with a signed
 * program (HEN, from an installed package).  The raw hellomod.prx is
 * only a fallback for RPCS3, when this program runs as a raw .elf.  (There is no
 * fake-signed module: HEN shuts the console down loading one.)
 *
 * The module files sit next to this program.  It looks in the directory from
 * argv[0] first: on a console /app_home is not mapped for a game installed on
 * the HDD.  RPCS3 maps /app_home, which is the fallback.
 */
#include <stdio.h>
#include <string.h>
#include <sys/prx.h>

extern int hellomod_greet(char *buf, int size);
extern int hellomod_calls(void);
extern long long hellomod_uptime(void);

static const char *containers[] = { "hellomod.sprx", "hellomod.prx" };

int main(int argc, char *argv[])
{
	sysPrxId id = -1;
	s32 res, modres = 0;
	char buf[64];
	char selfdir[256], path[300];
	const char *dirs[2];
	unsigned i, d, ndirs = 0;
	int len, calls, ok;

	/* The directory this program was started from, then /app_home. */
	if (argc > 0 && argv[0] && strrchr(argv[0], '/')) {
		snprintf(selfdir, sizeof(selfdir), "%s", argv[0]);
		*strrchr(selfdir, '/') = 0;
		dirs[ndirs++] = selfdir;
	}
	if (!ndirs || strcmp(selfdir, "/app_home"))
		dirs[ndirs++] = "/app_home";

	for (i = 0; i < sizeof(containers) / sizeof(containers[0]) && id < 0; i++) {
		for (d = 0; d < ndirs; d++) {
			snprintf(path, sizeof(path), "%s/%s", dirs[d], containers[i]);
			id = sysPrxLoadModule(path, 0, NULL);
			printf("load %s -> 0x%08x\n", path, (unsigned)id);
			if (id >= 0) break;
		}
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
