#include <mars/task.h>

/* a task that does nothing: it returns its argument, for the PPU to check */
int marsTaskMain(const marsTaskArgs *task_args)
{
	return task_args->type.u32[0];
}
