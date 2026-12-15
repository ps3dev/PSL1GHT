/*
 * What every MARS benchmark shares on the PPU: SPU setup, the timebase and the result lines.
 *
 * A benchmark measures each of its configurations BENCH_RUNS times, after one run that warms the
 * SPUs and caches up and is not counted, and prints the best and the mean time an operation took.
 * The best run is the one to compare between builds of libspumars: it is the least disturbed by
 * whatever else the system did meanwhile.
 */
#ifndef __MARSBENCH_BENCH_H__
#define __MARSBENCH_BENCH_H__

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#include <ppu-asm.h>
#include <sys/spu.h>
#include <sys/systime.h>

#include <mars/context.h>
#include <mars/task.h>

#define BENCH_SPUS		6	/* SPUs the system gives this program */
#define BENCH_RUNS		5	/* measured runs of each configuration */

/* stop the benchmark with the failing call and its MARS error code */
#define BENCH_CHECK(call) \
	do { \
		int bench_ret_ = (call); \
		if (bench_ret_) { \
			printf("%s:%d: %s failed: %d\n", __FILE__, __LINE__, #call, bench_ret_); \
			exit(1); \
		} \
	} while (0)

struct bench_stats {
	uint64_t best;			/* ticks of the fastest run */
	uint64_t total;			/* ticks of all runs */
	int runs;
};

static uint64_t bench_timebase;		/* timebase ticks a second */

static inline uint64_t bench_now(void)
{
	return __gettime();
}

static void bench_start(const char *title, const char *what)
{
	sysSpuInitialize(BENCH_SPUS, 0);
	bench_timebase = sysGetTimebaseFrequency();

	printf("\n%s\n%s\n", title, what);
	printf("best and mean of %d runs\n\n", BENCH_RUNS);
}

static struct mars_context *bench_context(uint32_t spus)
{
	struct mars_context *mars;

	BENCH_CHECK(mars_context_create(&mars, spus, 200, 100));
	return mars;
}

/* run is -1 for the warm-up run, which is not counted */
static void bench_add(struct bench_stats *stats, int run, uint64_t ticks)
{
	if (run < 0)
		return;
	if (!stats->runs || ticks < stats->best)
		stats->best = ticks;
	stats->total += ticks;
	stats->runs++;
}

/* ops is how many operations each run did, op what one of them is */
static void bench_print(const char *config, const struct bench_stats *stats, uint64_t ops,
			const char *op)
{
	double best = (double)stats->best * 1e6 / bench_timebase / ops;
	double mean = (double)stats->total * 1e6 / bench_timebase / ops / stats->runs;

	printf("  %-30s %9.3f us/%s best  %9.3f mean  %10.0f %ss/s\n",
	       config, best, op, mean, 1e6 / best, op);
}

static void bench_end(void)
{
	printf("\ndone\n");
}

#endif
