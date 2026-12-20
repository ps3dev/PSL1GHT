#include <stddef.h>

#include <mars/task.h>
#include <mars/task_event_flag.h>

#define PING			0x1	/* set by role 0, waited for by role 1 */
#define PONG			0x2	/* set by role 1, waited for by role 0 */

/* pass the event flag back and forth as often as asked, and return how often that was */
int marsTaskMain(const marsTaskArgs *task_args)
{
	uint64_t flag = task_args->type.u64[0];
	uint32_t round_trips = task_args->type.u32[2];
	uint32_t role = task_args->type.u32[3];
	uint32_t set = role ? PONG : PING;
	uint32_t wait = role ? PING : PONG;
	uint32_t i;

	for (i = 0; i < round_trips; i++) {
		if (!role && marsTaskEventFlagSet(flag, set))
			return -1;
		if (marsTaskEventFlagWait(flag, wait, MARS_TASK_EVENT_FLAG_MASK_OR, NULL))
			return -1;
		if (role && marsTaskEventFlagSet(flag, set))
			return -1;
	}

	return round_trips;
}
