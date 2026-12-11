/*
 * A minimal VSH plugin: when the XMB is idle a few seconds after boot it
 * shows a notification, then keeps a worker thread running until the plugin
 * is stopped.
 *
 * The C library calls (snprintf here) go to the XMB's own C library; see the
 * Makefile.
 */
#include <stdio.h>
#include <sys/moduleexport.h>
#include <sys/systime.h>
#include <vsh/vsh.h>
#include <vsh/plugin.h>

SYS_MODULE_INFO(vsh_plugin, 0, 1, 0);
SYS_MODULE_START(plugin_start);
SYS_MODULE_STOP(plugin_stop);

static vsh_plugin_thread worker;

/* Sleep in short steps, so that a stop request is seen quickly. */
static int pause_ms(vsh_plugin_thread *t, u32 ms)
{
	for (; ms > 0 && !vshPluginShouldStop(t); ms -= 100)
		sysUsleep(100 * 1000);
	return !vshPluginShouldStop(t);
}

static void run(vsh_plugin_thread *t)
{
	char text[64];

	/* Let the XMB finish starting. */
	if (!pause_ms(t, 10000))
		return;
	snprintf(text, sizeof(text), "Hello from a PSL1GHT plugin (mode %u)", vshmain_get_running_mode());
	vshNotify(text);

	while (pause_ms(t, 1000)) {
		/* the plugin's work */
	}
}

int plugin_start(size_t args, void *argp)
{
	/* Runs on the loader's thread: start the worker and return at once. */
	vshPluginThreadStart(&worker, run, 1000, 0x4000, "vsh_plugin");
	return SYS_PRX_RESIDENT;
}

int plugin_stop(size_t args, void *argp)
{
	vshPluginThreadStop(&worker);
	return SYS_PRX_STOP_OK;
}
