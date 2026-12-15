#include <mars/task.h>

/* yield as often as asked, and return how often that was */
int mars_task_main(const struct mars_task_args *task_args)
{
	uint32_t yields = task_args->type.u32[0];
	uint32_t i;

	for (i = 0; i < yields; i++)
		if (mars_task_yield())
			return -1;

	return yields;
}
