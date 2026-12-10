/*
 * hellomod - the module half of the prxload sample.
 *
 * A PRX module cannot use thread-local storage, so it avoids newlib (errno,
 * malloc and stdio all reach it); only TLS-free code and lv2 imports.
 */
#include <sys/moduleexport.h>
#include <lv2/systime.h>

SYS_MODULE_INFO(hellomod, 0, 1, 0);
SYS_MODULE_START(hellomod_start);
SYS_MODULE_STOP(hellomod_stop);

static int started;
static int calls;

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
	static const char text[] = "Hello from a PRX module!";
	int i;

	calls++;
	for (i = 0; i < size - 1 && text[i]; i++)
		buf[i] = text[i];
	if (size > 0)
		buf[i] = 0;
	return i;
}

/* Exported: how many times hellomod_greet ran; -1 if module_start did not run. */
int hellomod_calls(void)
{
	return started ? calls : -1;
}

/* Exported: the module can call lv2 like any program (an import of sysPrxForUser). */
long long hellomod_uptime(void)
{
	return sysGetSystemTime();
}
