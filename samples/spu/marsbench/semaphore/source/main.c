/*
 * MARS benchmark: tasks contend for a semaphore.
 *
 * Measures a semaphore that more tasks want than it lets in: each task acquires it, increments a
 * counter in main memory, and releases it. A task that finds it taken waits, and the release
 * signals the next one. The counter checks that the semaphore let one task in at a time.
 *
 * The time is per acquire and release over all tasks.
 */
#include <malloc.h>
#include <string.h>

#include <mars/task_semaphore.h>

#include "bench.h"
#include "spu_bin.h"

#define TASKS_MAX		24
#define ACQUIRES		500	/* acquires of each task in each run */

static void measure(uint32_t spus, int tasks)
{
	struct mars_context *mars = bench_context(spus);
	struct mars_task_id ids[TASKS_MAX];
	uint64_t semaphore;
	volatile uint32_t *counter;
	struct mars_task_args args;
	struct bench_stats stats = {0};
	char config[48];
	int i, run;

	counter = memalign(128, 128);
	if (!counter) {
		printf("no memory for the counter\n");
		exit(1);
	}
	memset((void *)counter, 0, 128);

	BENCH_CHECK(mars_task_semaphore_create(mars, &semaphore, 1));
	for (i = 0; i < tasks; i++)
		BENCH_CHECK(mars_task_create(mars, &ids[i], "semaphore", spu_bin,
					     MARS_TASK_CONTEXT_SAVE_SIZE_MAX));

	args.type.u64[0] = semaphore;
	args.type.u64[1] = (uint64_t)(uintptr_t)counter;
	args.type.u32[4] = ACQUIRES;

	for (run = -1; run < BENCH_RUNS; run++) {
		uint64_t start;

		counter[0] = 0;
		start = bench_now();

		for (i = 0; i < tasks; i++)
			BENCH_CHECK(mars_task_schedule(&ids[i], &args, 0));
		for (i = 0; i < tasks; i++) {
			int32_t exit_code;

			BENCH_CHECK(mars_task_wait(&ids[i], &exit_code));
			if (exit_code != ACQUIRES) {
				printf("task %d ended with %d\n", i, (int)exit_code);
				exit(1);
			}
		}

		bench_add(&stats, run, bench_now() - start);

		if (counter[0] != (uint32_t)(tasks * ACQUIRES)) {
			printf("counter is %u, not %u: the semaphore let tasks in together\n",
			       (unsigned)counter[0], (unsigned)(tasks * ACQUIRES));
			exit(1);
		}
	}

	for (i = 0; i < tasks; i++)
		BENCH_CHECK(mars_task_destroy(&ids[i]));
	BENCH_CHECK(mars_task_semaphore_destroy(semaphore));
	BENCH_CHECK(mars_context_destroy(mars));
	free((void *)counter);

	sprintf(config, "%u SPU%s, %d tasks", spus, spus == 1 ? "" : "s", tasks);
	bench_print(config, &stats, tasks * ACQUIRES, "acquire");
}

int main(int argc, char *argv[])
{
	bench_start("MARS benchmark: semaphore",
		    "tasks acquire a semaphore of 1, increment a counter, and release it");

	measure(2, 2);
	measure(BENCH_SPUS, BENCH_SPUS);
	measure(BENCH_SPUS, TASKS_MAX);

	bench_end();
	return 0;
}
