/*
 * MARS benchmark: tasks that yield their SPU over and over.
 *
 * Measures a task context switch: the task saves its context, its kernel puts it back in the ready
 * state, picks the next ready task and restores it. With one task per SPU the kernel picks the
 * same task again, whose context is still in local storage; with several per SPU every yield
 * saves one task's context to main memory and loads another's.
 *
 * The time is per yield over all SPUs: with several SPUs, they yield at the same time.
 */
#include "bench.h"
#include "spu_bin.h"

#define TASKS_MAX		24
#define YIELDS			1000	/* yields of each task in each run */

static void measure(uint32_t spus, int tasks)
{
	struct mars_context *mars = bench_context(spus);
	struct mars_task_id ids[TASKS_MAX];
	struct mars_task_args args;
	struct bench_stats stats = {0};
	char config[48];
	int i, run;

	for (i = 0; i < tasks; i++)
		BENCH_CHECK(mars_task_create(mars, &ids[i], "yield", spu_bin,
					     MARS_TASK_CONTEXT_SAVE_SIZE_MAX));

	args.type.u32[0] = YIELDS;

	for (run = -1; run < BENCH_RUNS; run++) {
		uint64_t start = bench_now();

		for (i = 0; i < tasks; i++)
			BENCH_CHECK(mars_task_schedule(&ids[i], &args, 0));
		for (i = 0; i < tasks; i++) {
			int32_t exit_code;

			BENCH_CHECK(mars_task_wait(&ids[i], &exit_code));
			if (exit_code != YIELDS) {
				printf("task %d ended with %d\n", i, (int)exit_code);
				exit(1);
			}
		}

		bench_add(&stats, run, bench_now() - start);
	}

	for (i = 0; i < tasks; i++)
		BENCH_CHECK(mars_task_destroy(&ids[i]));
	BENCH_CHECK(mars_context_destroy(mars));

	sprintf(config, "%u SPU%s, %d task%s", spus, spus == 1 ? "" : "s", tasks,
		tasks == 1 ? "" : "s");
	bench_print(config, &stats, tasks * YIELDS, "yield");
}

int main(int argc, char *argv[])
{
	bench_start("MARS benchmark: yield",
		    "tasks call mars_task_yield over and over");

	measure(1, 1);				/* the context stays in local storage */
	measure(1, 4);				/* every yield switches to another task */
	measure(BENCH_SPUS, BENCH_SPUS);
	measure(BENCH_SPUS, TASKS_MAX);

	bench_end();
	return 0;
}
