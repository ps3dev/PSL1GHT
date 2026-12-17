/*
 * rsxcgc_ppu.c
 *
 * The compiler keeps global state, so it compiles one program at a time: on the PPU, calls from
 * several threads wait for each other on a lightweight mutex. The compiler's own rsxCgcCompile is
 * built as rsxCgcCompileUnlocked (see the Makefile).
 */

#include <lv2/mutex.h>

#include "rsxcgc.h"

int rsxCgcCompileUnlocked(const char *name, const char *source, const char *const *args, int nargs,
						  rsxCgcResult *res);

static sys_lwmutex_t rsxCgcLock;

/* before main(), so that no two threads can create it */
static void __attribute__((constructor)) rsxCgcCreateLock(void)
{
	sys_lwmutex_attr_t attr = { SYS_LWMUTEX_PROTOCOL_FIFO, SYS_LWMUTEX_ATTR_NOT_RECURSIVE, "rsxcgc" };

	sysLwMutexCreate(&rsxCgcLock, &attr);
}

int rsxCgcCompile(const char *name, const char *source, const char *const *args, int nargs,
				  rsxCgcResult *res)
{
	int ret;

	sysLwMutexLock(&rsxCgcLock, 0);
	ret = rsxCgcCompileUnlocked(name, source, args, nargs, res);
	sysLwMutexUnlock(&rsxCgcLock);
	return ret;
}
