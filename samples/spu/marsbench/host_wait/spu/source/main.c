#include <mars/task.h>
#include <mars/task_event_flag.h>
#include <mars/task_queue.h>

/* the same values as on the PPU */
#define TEST_EVENT_FLAG		0
#define TEST_QUEUE		1

#define DELAY_NONE		0
#define DELAY_MIXED		1
#define DELAY_SLEEP		2

#define THREADS_MAX		2

static uint64_t msg[2] __attribute__((aligned(16)));

/* wait before answering, so that the PPU thread may be asleep by then */
static void delay(int pattern, uint32_t round, uint32_t ticks_per_us)
{
	uint32_t us, start;

	if (pattern == DELAY_NONE)
		return;
	us = pattern == DELAY_MIXED ? round * 7 % 41 : 100;

	start = mars_task_get_ticks();
	while (mars_task_get_ticks() - start < us * ticks_per_us)
		;
}

/* answer every PPU thread rounds times, and return how many answers that were */
int mars_task_main(const struct mars_task_args *task_args)
{
	uint64_t to_host = task_args->type.u64[0];
	uint64_t to_task = task_args->type.u64[1];
	uint32_t test = task_args->type.u16[8];
	uint32_t threads = task_args->type.u16[9];
	uint32_t pattern = task_args->type.u16[10];
	uint32_t ticks_per_us = task_args->type.u16[11];
	uint32_t rounds = task_args->type.u32[6];
	uint32_t all = (1 << threads) - 1;
	uint64_t next[THREADS_MAX] = {0};
	uint32_t bits;
	uint32_t i;

	if (test == TEST_EVENT_FLAG) {
		/* wake every thread with its bit, and wait until all of them answered */
		for (i = 0; i < rounds; i++) {
			delay(pattern, i, ticks_per_us);
			if (mars_task_event_flag_set(to_host, all))
				return -1;
			if (mars_task_event_flag_wait(to_task, all, MARS_TASK_EVENT_FLAG_MASK_AND,
						      &bits))
				return -2;
		}
		return threads * rounds;
	}

	/* pop each thread's messages, which must come in the order it pushed them */
	for (i = 0; i < threads * rounds; i++) {
		delay(pattern, i, ticks_per_us);
		if (mars_task_queue_pop(to_host, msg))
			return -1;
		if (msg[0] >= threads || msg[1] != next[msg[0]])
			return -2;
		next[msg[0]]++;
	}
	return threads * rounds;
}
