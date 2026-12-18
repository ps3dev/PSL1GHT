/*
 * MARS benchmark: round trips from the PPU through a task and back.
 *
 * Measures how fast the PPU and a task answer each other: the PPU pushes a message into a task
 * queue, the task, waiting in mars_task_queue_pop, is signalled and picked up by a kernel, pops it
 * and pushes it into a second queue, whose push signals the PPU, waiting in mars_task_queue_pop.
 * With several tasks the PPU pushes to all of them before it waits for the answers.
 *
 * The time is per round trip over all tasks: with several tasks, their round trips overlap.
 */
#include <mars/task_queue.h>

#include "bench.h"
#include "spu_bin.h"

#define TASKS_MAX		BENCH_SPUS
#define ROUND_TRIPS		1000	/* round trips through each task in each run */
#define QUEUE_DEPTH		2

static void measure(uint32_t spus, int tasks)
{
	struct mars_context *mars = bench_context(spus);
	struct mars_task_id ids[TASKS_MAX];
	uint64_t to_task[TASKS_MAX], from_task[TASKS_MAX];
	uint64_t msg[2] __attribute__((aligned(16)));
	struct mars_task_args args;
	struct bench_stats stats = {0};
	char config[48];
	int i, run, trip;

	for (i = 0; i < tasks; i++) {
		BENCH_CHECK(mars_task_queue_create(mars, &to_task[i], sizeof(msg), QUEUE_DEPTH,
						   MARS_TASK_QUEUE_HOST_TO_MPU));
		BENCH_CHECK(mars_task_queue_create(mars, &from_task[i], sizeof(msg), QUEUE_DEPTH,
						   MARS_TASK_QUEUE_MPU_TO_HOST));
		BENCH_CHECK(mars_task_create(mars, &ids[i], "host_queue", spu_bin,
					     MARS_TASK_CONTEXT_SAVE_SIZE_MAX));
	}

	for (run = -1; run < BENCH_RUNS; run++) {
		uint64_t start;

		for (i = 0; i < tasks; i++) {
			args.type.u64[0] = to_task[i];
			args.type.u64[1] = from_task[i];
			args.type.u32[4] = ROUND_TRIPS;
			BENCH_CHECK(mars_task_schedule(&ids[i], &args, 0));
		}

		start = bench_now();

		for (trip = 0; trip < ROUND_TRIPS; trip++) {
			for (i = 0; i < tasks; i++) {
				msg[0] = trip;
				msg[1] = i;
				BENCH_CHECK(mars_task_queue_push(to_task[i], msg));
			}
			for (i = 0; i < tasks; i++) {
				BENCH_CHECK(mars_task_queue_pop(from_task[i], msg));
				if (msg[0] != (uint64_t)trip || msg[1] != (uint64_t)i) {
					printf("task %d answered %llu/%llu to %d/%d\n", i,
					       (unsigned long long)msg[0],
					       (unsigned long long)msg[1], trip, i);
					exit(1);
				}
			}
		}

		bench_add(&stats, run, bench_now() - start);

		for (i = 0; i < tasks; i++) {
			int32_t exit_code;

			BENCH_CHECK(mars_task_wait(&ids[i], &exit_code));
			if (exit_code != ROUND_TRIPS) {
				printf("task %d ended with %d\n", i, (int)exit_code);
				exit(1);
			}
		}
	}

	for (i = 0; i < tasks; i++) {
		BENCH_CHECK(mars_task_destroy(&ids[i]));
		BENCH_CHECK(mars_task_queue_destroy(to_task[i]));
		BENCH_CHECK(mars_task_queue_destroy(from_task[i]));
	}
	BENCH_CHECK(mars_context_destroy(mars));

	sprintf(config, "%u SPU%s, %d task%s", spus, spus == 1 ? "" : "s", tasks,
		tasks == 1 ? "" : "s");
	bench_print(config, &stats, tasks * ROUND_TRIPS, "round trip");
}

int main(int argc, char *argv[])
{
	bench_start("MARS benchmark: host_queue",
		    "the PPU pushes into a task queue, the task pushes it back in another");

	/* one task on more and more SPUs: the kernels idle meanwhile all wake for each signal */
	measure(1, 1);
	measure(2, 1);
	measure(3, 1);
	measure(4, 1);
	measure(BENCH_SPUS, 1);
	measure(BENCH_SPUS, TASKS_MAX);

	bench_end();
	return 0;
}
