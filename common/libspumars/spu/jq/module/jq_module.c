#include <spu_mfcio.h>

#include <mars/error.h>
#include <mars/module.h>

#include "jq_module.h"

/* the module's workload context: the queue it runs and its bit in the idle mask */
static struct mars_jq_context *context;

extern void jq_exit(void);

/*
 * Not taking jobs yet: the module finishes at once, so that mars_jq_create() and
 * mars_jq_destroy() can be exercised before the job pipeline exists.
 */
void __module_main(void)
{
	context = (struct mars_jq_context *)mars_module_get_workload();
	(void)context;

	jq_exit();
}
