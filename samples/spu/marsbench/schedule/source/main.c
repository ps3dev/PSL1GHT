/*
 * MARS benchmark: schedule tasks that do nothing and wait for them to finish.
 *
 * Measures what a task costs from start to end: the PPU schedules it, a kernel finds it, loads the
 * task module and the task, runs it, marks it finished and signals the PPU, which wakes up in
 * mars_task_wait. The tasks save no context, so this is the cost of a run-to-completion task.
 */
#include "bench.h"
#include "spu_bin.h"

#define TASKS			24	/* tasks scheduled in each round */
#define ROUNDS			100	/* rounds in each run */

static void measure(uint32_t spus)
{
	struct mars_context *mars = bench_context(spus);
	struct mars_task_id ids[TASKS];
	struct mars_task_args args;
	struct bench_stats stats = {0};
	char config[48];
	int i, run, round;

	for (i = 0; i < TASKS; i++)
		BENCH_CHECK(mars_task_create(mars, &ids[i], "schedule", spu_bin, 0));

	for (run = -1; run < BENCH_RUNS; run++) {
		uint64_t start = bench_now();

		for (round = 0; round < ROUNDS; round++) {
			for (i = 0; i < TASKS; i++) {
				args.type.u32[0] = i;
				BENCH_CHECK(mars_task_schedule(&ids[i], &args, 0));
			}
			for (i = 0; i < TASKS; i++) {
				int32_t exit_code;

				BENCH_CHECK(mars_task_wait(&ids[i], &exit_code));
				if (exit_code != i) {
					printf("task %d ended with %d\n", i, (int)exit_code);
					exit(1);
				}
			}
		}

		bench_add(&stats, run, bench_now() - start);
	}

	for (i = 0; i < TASKS; i++)
		BENCH_CHECK(mars_task_destroy(&ids[i]));
	BENCH_CHECK(mars_context_destroy(mars));

	sprintf(config, "%u SPU%s, %d tasks", spus, spus == 1 ? "" : "s", TASKS);
	bench_print(config, &stats, TASKS * ROUNDS, "task");
}

int main(int argc, char *argv[])
{
	bench_start("MARS benchmark: schedule",
		    "schedule tasks that do nothing, then wait for each of them");

	measure(1);
	measure(BENCH_SPUS);

	bench_end();
	return 0;
}
