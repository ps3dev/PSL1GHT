/*
 * MARS benchmark: pairs of tasks pass an event flag back and forth.
 *
 * Measures a round trip between two tasks: one sets a bit and waits for the other's bit, the other
 * waits for the first bit and sets its own. Each wait puts the task in the waiting state and frees
 * its SPU; each set signals the waiting task, which a kernel then picks up again. On one SPU both
 * tasks share it, so every wait is a context switch to the other task.
 *
 * The time is per round trip over all pairs: with several pairs, they run at the same time.
 */
#include <mars/task_event_flag.h>

#include "bench.h"
#include "spu_bin.h"

#define PAIRS_MAX		3
#define ROUND_TRIPS		1000	/* round trips of each pair in each run */

static void measure(uint32_t spus, int pairs)
{
	struct mars_context *mars = bench_context(spus);
	struct mars_task_id ids[PAIRS_MAX][2];
	uint64_t flags[PAIRS_MAX];
	struct mars_task_args args;
	struct bench_stats stats = {0};
	char config[48];
	int pair, role, run;

	for (pair = 0; pair < pairs; pair++) {
		BENCH_CHECK(mars_task_event_flag_create(mars, &flags[pair],
							MARS_TASK_EVENT_FLAG_MPU_TO_MPU,
							MARS_TASK_EVENT_FLAG_CLEAR_AUTO));
		for (role = 0; role < 2; role++)
			BENCH_CHECK(mars_task_create(mars, &ids[pair][role], "event_flag", spu_bin,
						     MARS_TASK_CONTEXT_SAVE_SIZE_MAX));
	}

	for (run = -1; run < BENCH_RUNS; run++) {
		uint64_t start = bench_now();

		for (pair = 0; pair < pairs; pair++) {
			for (role = 0; role < 2; role++) {
				args.type.u64[0] = flags[pair];
				args.type.u32[2] = ROUND_TRIPS;
				args.type.u32[3] = role;
				BENCH_CHECK(mars_task_schedule(&ids[pair][role], &args, 0));
			}
		}
		for (pair = 0; pair < pairs; pair++) {
			for (role = 0; role < 2; role++) {
				int32_t exit_code;

				BENCH_CHECK(mars_task_wait(&ids[pair][role], &exit_code));
				if (exit_code != ROUND_TRIPS) {
					printf("pair %d task %d ended with %d\n", pair, role,
					       (int)exit_code);
					exit(1);
				}
			}
		}

		bench_add(&stats, run, bench_now() - start);
	}

	for (pair = 0; pair < pairs; pair++) {
		for (role = 0; role < 2; role++)
			BENCH_CHECK(mars_task_destroy(&ids[pair][role]));
		BENCH_CHECK(mars_task_event_flag_destroy(flags[pair]));
	}
	BENCH_CHECK(mars_context_destroy(mars));

	sprintf(config, "%u SPU%s, %d pair%s", spus, spus == 1 ? "" : "s", pairs,
		pairs == 1 ? "" : "s");
	bench_print(config, &stats, pairs * ROUND_TRIPS, "round trip");
}

int main(int argc, char *argv[])
{
	bench_start("MARS benchmark: event_flag",
		    "two tasks set an event flag bit, the other waits for it, and back");

	measure(1, 1);
	measure(2, 1);
	measure(BENCH_SPUS, PAIRS_MAX);

	bench_end();
	return 0;
}
