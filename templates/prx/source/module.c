/* A minimal PRX module: one exported function and custom start/stop. */
#include <sys/moduleexport.h>

SYS_MODULE_INFO(mymodule, 0, 1, 0);
SYS_MODULE_START(mymodule_start);
SYS_MODULE_STOP(mymodule_stop);

static int calls;

int mymodule_start(size_t args, void *argp)
{
	/* Runs on the caller's thread when the application calls sysPrxStartModule. */
	return SYS_PRX_RESIDENT;
}

int mymodule_stop(size_t args, void *argp)
{
	return SYS_PRX_STOP_OK;
}

/* Exported in exports.S. */
int mymodule_add(int a, int b)
{
	calls++;
	return a + b;
}
