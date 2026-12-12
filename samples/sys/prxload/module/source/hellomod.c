/*
 * hellomod - the module half of the prxload sample.
 *
 * Shows a module's entry points, a static constructor (run before
 * module_start), newlib (snprintf; the build links the module's newlib
 * support automatically) and an lv2 import.
 */
#include <stdio.h>
#include <sys/moduleexport.h>
#include <lv2/systime.h>

SYS_MODULE_INFO(hellomod, 0, 1, 0);
SYS_MODULE_START(hellomod_start);
SYS_MODULE_STOP(hellomod_stop);

static int started;
static int calls;
static int constructed;

/* Static constructors and C++ static objects run before module_start. */
__attribute__((constructor)) static void hellomod_init(void)
{
	constructed = 1;
}

int hellomod_start(size_t args, void *argp)
{
	/* Runs once, on the loading thread, inside sysPrxStartModule. */
	started = 1;
	return SYS_PRX_RESIDENT;
}

int hellomod_stop(size_t args, void *argp)
{
	started = 0;
	return SYS_PRX_STOP_OK;
}

/* Exported: writes a greeting into buf and returns its length. */
int hellomod_greet(char *buf, int size)
{
	calls++;
	return snprintf(buf, size, "Hello from a %s module!", "PRX");
}

/* Exported: how many times hellomod_greet ran; -1 if the constructor or
   module_start did not run. */
int hellomod_calls(void)
{
	return started && constructed ? calls : -1;
}

/* Exported: the module can call lv2 like any program (an import of sysPrxForUser). */
long long hellomod_uptime(void)
{
	return sysGetSystemTime();
}
