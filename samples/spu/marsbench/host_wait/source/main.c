/*
 * MARS benchmark: PPU threads wait on a task's event flag and push into a task queue it keeps full.
 *
 * Covers the two host waits the other benchmarks never reach: mars_task_event_flag_wait on an
 * MPU_TO_HOST event flag, and mars_task_queue_push into a full HOST_TO_MPU queue. A host thread
 * watches the value for up to 20 us, then counts itself in the event flag or queue and sleeps,
 * and only the task's signal wakes it. The task answers after a delay: with none, the watch
 * mostly sees the answer; with 100 us, every wait sleeps; with delays from 0 to 40 us, the
 * watch, the count and the task's signal race. With two PPU threads, both wait on the same event
 * flag or push into the same queue, so the task signals while two of them are counted asleep.
 *
 * A wait whose signal is lost never ends: a watchdog then stops the program with a FAIL.
 *
 * The time is per round over all threads: one task answering every thread once.
 */
#include <string.h>

#include <sys/thread.h>
#include <lv2/process.h>
#include <lv2/thread.h>

#include <mars/task_event_flag.h>
#include <mars/task_queue.h>

#include "bench.h"
#include "spu_bin.h"

/* what the task does, in args u16[8]; the same values as in the task */
#define TEST_EVENT_FLAG		0	/* set a bit for each thread, wait for all of them to answer */
#define TEST_QUEUE		1	/* pop what the threads push, in their order */

/* how long the task waits before it answers, in args u16[10]; the same values as in the task */
#define DELAY_NONE		0
#define DELAY_MIXED		1	/* 0 to 40 us, a different one each round */
#define DELAY_SLEEP		2	/* 100 us: past the watch, so every wait sleeps */

#define THREADS_MAX		2
#define ROUNDS			1000	/* rounds in each run */
#define ROUNDS_SLEEP		200	/* rounds in each run with DELAY_SLEEP */

#define THREAD_PRIORITY		1000
#define THREAD_STACK		0x4000

#define WATCHDOG_SECONDS	30
#define WATCHDOG_PRIORITY	500
#define WATCHDOG_STACK		0x1000

struct waiter {
	int test;
	int thread;
	int rounds;
	uint64_t to_host;	/* the event flag the task sets, or the queue the thread pushes to */
	uint64_t to_task;	/* the event flag the thread answers on */
	int failed;
};

static s64 run_start;

static void waiter_main(void *arg)
{
	struct waiter *w = arg;
	uint64_t msg[2] __attribute__((aligned(16)));
	uint32_t bit = 1 << w->thread;
	uint32_t bits;
	int round, ret = 0;

	for (round = 0; round < w->rounds && !ret; round++) {
		if (w->test == TEST_EVENT_FLAG) {
			ret = mars_task_event_flag_wait(w->to_host, bit,
							MARS_TASK_EVENT_FLAG_MASK_OR, &bits);
			if (!ret && !(bits & bit))
				ret = -1;
			if (!ret)
				ret = mars_task_event_flag_clear(w->to_host, bit);
			if (!ret)
				ret = mars_task_event_flag_set(w->to_task, bit);
		} else {
			msg[0] = w->thread;
			msg[1] = round;
			ret = mars_task_queue_push(w->to_host, msg);
		}
	}

	if (ret) {
		printf("thread %d failed in round %d: %d\n", w->thread, round - 1, ret);
		w->failed = 1;
	}
	sysThreadExit(0);
}

static void measure(int test, int threads, int delay)
{
	static const char *const delays[] = { "0 us", "0-40 us", "100 us" };
	struct mars_context *mars = bench_context(1);
	struct mars_task_id id;
	struct mars_task_args args;
	struct waiter waiters[THREADS_MAX];
	sys_ppu_thread_t tids[THREADS_MAX];
	struct bench_stats stats = {0};
	uint64_t to_host, to_task = 0;
	int rounds = delay == DELAY_SLEEP ? ROUNDS_SLEEP : ROUNDS;
	char config[48];
	int i, run;

	if (test == TEST_EVENT_FLAG) {
		BENCH_CHECK(mars_task_event_flag_create(mars, &to_host,
							MARS_TASK_EVENT_FLAG_MPU_TO_HOST,
							MARS_TASK_EVENT_FLAG_CLEAR_MANUAL));
		BENCH_CHECK(mars_task_event_flag_create(mars, &to_task,
							MARS_TASK_EVENT_FLAG_HOST_TO_MPU,
							MARS_TASK_EVENT_FLAG_CLEAR_AUTO));
	} else {
		/* one entry: every push after the first waits for the task to pop */
		BENCH_CHECK(mars_task_queue_create(mars, &to_host, 16, 1,
						   MARS_TASK_QUEUE_HOST_TO_MPU));
	}
	BENCH_CHECK(mars_task_create(mars, &id, "host_wait", spu_bin,
				     MARS_TASK_CONTEXT_SAVE_SIZE_MAX));

	memset(&args, 0, sizeof(args));
	args.type.u64[0] = to_host;
	args.type.u64[1] = to_task;
	args.type.u16[8] = test;
	args.type.u16[9] = threads;
	args.type.u16[10] = delay;
	args.type.u16[11] = bench_timebase / 1000000;	/* ticks a us */
	args.type.u32[6] = rounds;

	for (run = -1; run < BENCH_RUNS; run++) {
		uint64_t start = bench_now();
		int32_t exit_code;

		BENCH_CHECK(mars_task_schedule(&id, &args, 0));

		for (i = 0; i < threads; i++) {
			waiters[i] = (struct waiter){ test, i, rounds, to_host, to_task, 0 };
			BENCH_CHECK(sysThreadCreate(&tids[i], waiter_main, &waiters[i],
						    THREAD_PRIORITY, THREAD_STACK, THREAD_JOINABLE,
						    "host_wait"));
		}
		for (i = 0; i < threads; i++) {
			u64 retval;

			BENCH_CHECK(sysThreadJoin(tids[i], &retval));
			if (waiters[i].failed)
				exit(1);
		}

		BENCH_CHECK(mars_task_wait(&id, &exit_code));
		if (exit_code != threads * rounds) {
			printf("task ended with %d, not %d\n", (int)exit_code, threads * rounds);
			exit(1);
		}

		bench_add(&stats, run, bench_now() - start);
	}

	BENCH_CHECK(mars_task_destroy(&id));
	if (test == TEST_EVENT_FLAG) {
		BENCH_CHECK(mars_task_event_flag_destroy(to_host));
		BENCH_CHECK(mars_task_event_flag_destroy(to_task));
	} else {
		BENCH_CHECK(mars_task_queue_destroy(to_host));
	}
	BENCH_CHECK(mars_context_destroy(mars));

	sprintf(config, "%s, %d thread%s, %s", test == TEST_EVENT_FLAG ? "event flag" : "full queue",
		threads, threads == 1 ? "" : "s", delays[delay]);
	bench_print(config, &stats, rounds, "round");
}

static void watchdog(void *arg)
{
	(void)arg;

	while (sysGetSystemTime() - run_start < WATCHDOG_SECONDS * 1000000LL)
		sysSleep(1);

	printf("  FAIL not finished in %u s: a wait after the last result above never ended\n",
	       WATCHDOG_SECONDS);
	fflush(stdout);
	sysProcessExit(1);
}

int main(int argc, char *argv[])
{
	sys_ppu_thread_t watchdog_id;
	int test, threads, delay;

	bench_start("MARS benchmark: host_wait",
		    "ppu threads wait on a task's event flag, and push into a queue it keeps full");

	run_start = sysGetSystemTime();
	if (sysThreadCreate(&watchdog_id, watchdog, NULL, WATCHDOG_PRIORITY, WATCHDOG_STACK, 0,
			    "watchdog"))
		printf("  no watchdog: a lost signal will hang the program\n");

	for (test = TEST_EVENT_FLAG; test <= TEST_QUEUE; test++)
		for (threads = 1; threads <= THREADS_MAX; threads++)
			for (delay = DELAY_NONE; delay <= DELAY_SLEEP; delay++)
				measure(test, threads, delay);

	bench_end();
	return 0;
}
