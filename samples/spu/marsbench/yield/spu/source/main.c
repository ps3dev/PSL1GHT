#include <mars/task.h>

/* yield as often as asked, and return how often that was */
int marsTaskMain(const marsTaskArgs *task_args)
{
	uint32_t yields = task_args->type.u32[0];
	uint32_t i;

	for (i = 0; i < yields; i++)
		if (marsTaskYield())
			return -1;

	return yields;
}
