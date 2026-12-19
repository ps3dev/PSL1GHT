/*! \file vsh/plugin.h
 \brief Lifecycle helpers for VSH plugins.

 A VSH plugin's module_start runs on the loader's thread and must return
 quickly, so the plugin's work runs on a thread of its own; module_stop asks
 that thread to finish and waits for it.

 \code
 static vsh_plugin_thread worker;

 static void run(vsh_plugin_thread *t)
 {
     while (!vshPluginShouldStop(t)) {
         ...
         sysUsleep(100000);
     }
 }

 int plugin_start(size_t args, void *argp)
 {
     vshPluginThreadStart(&worker, run, 1000, 0x4000, "my_plugin");
     return SYS_PRX_RESIDENT;
 }

 int plugin_stop(size_t args, void *argp)
 {
     vshPluginThreadStop(&worker);
     return SYS_PRX_STOP_OK;
 }
 \endcode

 A plugin that ends its own life (unloads itself from its thread) is not
 covered yet.
*/

#ifndef __VSH_PLUGIN_H__
#define __VSH_PLUGIN_H__

#include <ppu-types.h>
#include <sys/thread.h>
#include <lv2/thread.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vsh_plugin_thread vsh_plugin_thread;

struct vsh_plugin_thread {
	sys_ppu_thread_t id;
	volatile s32 stop;
	s32 running;
	void (*entry)(vsh_plugin_thread *t);
};

/* The thread's first function: run the entry, then end the thread. */
static inline void __vsh_plugin_thread_main(void *arg)
{
	vsh_plugin_thread *t = (vsh_plugin_thread *)arg;

	t->entry(t);
	sysThreadExit(0);
}

/*! \brief Start \p entry on a new joinable thread.
 \param t Thread state, kept until vshPluginThreadStop returns.
 \param entry Function the thread runs; it should return once
 vshPluginShouldStop(t) is true.
 \param priority Thread priority (0 highest .. 3071 lowest; 1000 is typical).
 \param stack Stack size in bytes (for example 0x4000).
 \param name Thread name.
 \return 0, or the error from sysThreadCreate. */
static inline s32 vshPluginThreadStart(vsh_plugin_thread *t, void (*entry)(vsh_plugin_thread *t),
				       s32 priority, u64 stack, const char *name)
{
	s32 res;

	t->stop = 0;
	t->entry = entry;
	res = sysThreadCreate(&t->id, __vsh_plugin_thread_main, t, priority, stack, THREAD_JOINABLE,
			      (char *)name);
	t->running = res == 0;
	return res;
}

/*! \brief Whether the thread was asked to finish (by vshPluginThreadStop). */
static inline s32 vshPluginShouldStop(const vsh_plugin_thread *t)
{
	return t->stop;
}

/*! \brief Ask the thread to finish and wait for it.  Safe to call when the
 thread was never started. */
static inline void vshPluginThreadStop(vsh_plugin_thread *t)
{
	u64 ret;

	if (!t->running)
		return;
	t->stop = 1;
	sysThreadJoin(t->id, &ret);
	t->running = 0;
}

#ifdef __cplusplus
}
#endif

#endif /* __VSH_PLUGIN_H__ */
