#include <mars/task.h>

/* a task that does nothing: it returns its argument, for the PPU to check */
int mars_task_main(const struct mars_task_args *task_args)
{
	return task_args->type.u32[0];
}
