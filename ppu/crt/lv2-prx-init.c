/*
 * lv2-prx-init.c - module runtime for PRX modules (part of lv2-prx-crt.o).
 *
 * 1. Entry wrappers.  The management export record points at
 *    __psl1ght_prx_start / __psl1ght_prx_stop instead of module_start /
 *    module_stop:
 *
 *      start: run the module's constructors (.preinit_array, .ctors,
 *             .init_array), then module_start.  If module_start does not
 *             return SYS_PRX_RESIDENT, Lv-2 unloads the module, so the
 *             destructors run first.
 *      stop:  module_stop, then, if it returned SYS_PRX_STOP_OK, the
 *             destructors (atexit/__cxa_atexit handlers in reverse order,
 *             .fini_array, .dtors).
 *
 *    When the module uses newlib, lv2-prx-libc.o is linked too and
 *    __psl1ght_prx_libc_fini flushes stdio and frees the module's heap after
 *    the destructors.
 *
 *    A module is not linked with crtbegin/crtend (-nostartfiles), so nothing
 *    else runs them.  .ctors is walked backwards and .dtors forwards, as
 *    libgcc's crtstuff does: lv2-prx.ld sorts them like the standard script.
 *
 * 2. atexit / __cxa_atexit / __dso_handle.  C++ registers static-object
 *    destructors with __cxa_atexit(fn, obj, &__dso_handle).  These module-local
 *    definitions keep the handlers in the module (newlib's own would only run
 *    them at a process exit, after the module is gone) and run them at stop.
 *
 * 3. __getreent.  newlib's errno, malloc and stdio reach their state through
 *    __getreent(), and newlib's own getreent.o keeps that state in
 *    thread-local storage, which a module cannot have.  This definition (an
 *    object file, so it wins over libc.a) gives the module one reent
 *    structure of its own.  It is shared by all threads that call into the
 *    module: errno and stdio buffers are not per thread.
 *
 * 4. The plugin loader's thread.  When Cobra/HEN load a VSH plugin, the
 *    kernel runs module_start and module_stop on a thread of its own: no TLS
 *    area, a 4 KiB stack and a poisoned return address (0xBADADD00), so a
 *    plain return crashes the XMB.  The wrappers detect that thread (a return
 *    address that is 0, misaligned or the poison value, or r13 = 0, no TLS
 *    area at all; PS3DK also treats r13 below 0x7000 as no TLS, which is not
 *    used here so that a normal caller is never taken for the loader) and
 *    then end it with system call 41 (thread exit; liblv2's
 *    sys_ppu_thread_exit would read TLS), the result as its exit code.  After
 *    module_stop they also send the final stop report the loader does not
 *    send: system call 482 on the module's own id (system call 461) with the
 *    option block {0x28, 2, 0, result, 0}, which moves the module from
 *    stopping to stopped so that the unload can finish.  On the normal path
 *    (sysPrxStartModule/sysPrxStopModule from a program) they return as
 *    before; liblv2 sends that report itself.  The detection and the report
 *    follow PS3DK's documentation (docs/tools/prx-gen.md, "VSH plugins"; MIT,
 *    https://github.com/FirebirdTA01/PS3DK).
 *
 * Everything here is static to the module; nothing is exported.
 */
#include <stddef.h>
#include <sys/reent.h>
#include <ppu-lv2.h>

#define SYS_PRX_RESIDENT 0
#define SYS_PRX_STOP_OK  0

typedef void (*func_ptr)(void);

/* From lv2-prx.ld. */
extern func_ptr __preinit_array_start[] __attribute__((weak, visibility("hidden")));
extern func_ptr __preinit_array_end[] __attribute__((weak, visibility("hidden")));
extern func_ptr __init_array_start[] __attribute__((weak, visibility("hidden")));
extern func_ptr __init_array_end[] __attribute__((weak, visibility("hidden")));
extern func_ptr __fini_array_start[] __attribute__((weak, visibility("hidden")));
extern func_ptr __fini_array_end[] __attribute__((weak, visibility("hidden")));
extern func_ptr __psl1ght_prx_ctors_start[] __attribute__((weak, visibility("hidden")));
extern func_ptr __psl1ght_prx_ctors_end[] __attribute__((weak, visibility("hidden")));
extern func_ptr __psl1ght_prx_dtors_start[] __attribute__((weak, visibility("hidden")));
extern func_ptr __psl1ght_prx_dtors_end[] __attribute__((weak, visibility("hidden")));

/* The module's own entry points (lv2-prx-crt.S has weak defaults). */
extern int module_start(size_t args, void *argp);
extern int module_stop(size_t args, void *argp);

/* Overridden by lv2-prx-libc.o when the module uses newlib.  A weak
   definition rather than a weak reference: a module must not carry a
   relocation against an undefined symbol. */
void __psl1ght_prx_libc_fini(void) __attribute__((weak));
void __psl1ght_prx_libc_fini(void)
{
}

/* ------------------------------------------------------------------------- */

void *__dso_handle __attribute__((visibility("hidden"))) = &__dso_handle;

#define PRX_ATEXIT_MAX 64

static struct {
	void (*fn)(void *);
	void *arg;
} exit_handlers[PRX_ATEXIT_MAX];
static int exit_count;

int __cxa_atexit(void (*fn)(void *), void *arg, void *dso)
{
	(void)dso;
	if (exit_count >= PRX_ATEXIT_MAX)
		return -1;
	exit_handlers[exit_count].fn = fn;
	exit_handlers[exit_count].arg = arg;
	exit_count++;
	return 0;
}

static void call_noarg(void *fn)
{
	((void (*)(void))fn)();
}

int atexit(void (*fn)(void))
{
	return __cxa_atexit(call_noarg, (void *)fn, &__dso_handle);
}

/* ------------------------------------------------------------------------- */

static struct _reent module_reent;
static int reent_ready;

struct _reent *__getreent(void)
{
	if (!reent_ready) {
		_REENT_INIT_PTR(&module_reent);
		reent_ready = 1;
	}
	return &module_reent;
}

/* ------------------------------------------------------------------------- */

static int initialized;

static void run_init(void)
{
	func_ptr *p;

	if (initialized)
		return;
	initialized = 1;
	for (p = __preinit_array_start; p && p < __preinit_array_end; p++)
		(*p)();
	/* .ctors: last entry first.  Skip the 0 / -1 markers an odd object may
	   carry (there is no crtbegin/crtend list head here). */
	if (__psl1ght_prx_ctors_start)
		for (p = __psl1ght_prx_ctors_end; p > __psl1ght_prx_ctors_start; ) {
			func_ptr f = *--p;
			if (f && f != (func_ptr)-1)
				f();
		}
	for (p = __init_array_start; p && p < __init_array_end; p++)
		(*p)();
}

static void run_fini(void)
{
	func_ptr *p;

	if (!initialized)
		return;
	initialized = 0;
	while (exit_count > 0) {
		exit_count--;
		exit_handlers[exit_count].fn(exit_handlers[exit_count].arg);
	}
	if (__fini_array_start)
		for (p = __fini_array_end; p > __fini_array_start; )
			(*--p)();
	for (p = __psl1ght_prx_dtors_start; p && p < __psl1ght_prx_dtors_end; p++)
		if (*p && *p != (func_ptr)-1)
			(*p)();
	__psl1ght_prx_libc_fini();
}

/* ------------------------------------------------------------------------- */
/* The plugin loader's thread (see 4. above). */

#define PLUGIN_LOADER_POISON 0xBADADD00u

static int on_plugin_loader_thread(void *ret)
{
	u64 lr = (u64)ret, tp;

	__asm__ volatile ("mr %0, 13" : "=r"(tp));
	return lr == 0 || (lr & 3) != 0 || (u32)lr == PLUGIN_LOADER_POISON || tp == 0;
}

static void __attribute__((noreturn)) thread_exit(u64 code)
{
	lv2syscall1(41, code);
	for (;;)
		;
}

static s32 own_module_id(void)
{
	lv2syscall1(461, (u64)&exit_count);	/* any address inside the module */
	return_to_user_prog(s32);
}

/* Static: the loader's thread has only a 4 KiB stack. */
static u64 stop_report[5];

static void send_stop_report(int result)
{
	s32 id = own_module_id();

	stop_report[0] = sizeof(stop_report);	/* 0x28 */
	stop_report[1] = 2;			/* command: stop finished */
	stop_report[2] = 0;
	stop_report[3] = result;		/* 0 stopped, 1 cannot stop */
	stop_report[4] = 0;
	{
		lv2syscall3(482, (u64)id, 0, (u64)stop_report);
	}
}

int __psl1ght_prx_start(size_t args, void *argp)
{
	int res, loader_thread = on_plugin_loader_thread(__builtin_return_address(0));

	run_init();
	res = module_start(args, argp);
	if (res != SYS_PRX_RESIDENT)
		run_fini();		/* Lv-2 unloads the module */
	if (loader_thread)
		thread_exit((u64)(s64)res);
	return res;
}

int __psl1ght_prx_stop(size_t args, void *argp)
{
	int res, loader_thread = on_plugin_loader_thread(__builtin_return_address(0));

	res = module_stop(args, argp);
	if (res == SYS_PRX_STOP_OK)
		run_fini();
	if (loader_thread) {
		send_stop_report(res == SYS_PRX_STOP_OK ? 0 : 1);
		thread_exit((u64)(s64)res);
	}
	return res;
}
