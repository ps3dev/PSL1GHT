#include <mars/task.h>
#include <mars/task_queue.h>

static uint64_t msg[2] __attribute__((aligned(16)));

/* pass messages from one queue to the other as often as asked, and return how often that was */
int mars_task_main(const struct mars_task_args *task_args)
{
	uint64_t to_task = task_args->type.u64[0];
	uint64_t from_task = task_args->type.u64[1];
	uint32_t round_trips = task_args->type.u32[4];
	uint32_t i;

	for (i = 0; i < round_trips; i++) {
		if (mars_task_queue_pop(to_task, msg))
			return -1;
		if (mars_task_queue_push(from_task, msg))
			return -1;
	}

	return round_trips;
}
