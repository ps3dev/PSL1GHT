#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <lv2/systime.h>

#include <mars/context.h>
#include <mars/jq.h>

#include "jqtest.h"
#include "sample.h"

/*
 * Options the tests of main.c leave out: jobs that compute in place, jobs with several inputs,
 * read-only entries beyond the first and their cache, a queue made where one was, and a stack
 * of a size of the job's own; queues on fewer SPUs than the context has, and queues whose
 * modules busy-wait.
 */

static void pass_or_fail(const char *what, uint32_t bad)
{
	if (bad) {
		printf("  FAIL %s: %u wrong\n", what, bad);
		failures++;
	} else
		printf("  ok   %s\n", what);
}

static struct jqtest_params *params_of(struct jqtest_job *job)
{
	return MARS_JOB_USER_DATA(job);
}

/*
 * MARS_JOB_FLAG_INOUT: each job computes in its input buffer and puts its results from there,
 * on one SPU with prefetch and without. With prefetch the next job loads into another buffer
 * while one computes in place and its output goes out.
 */
#define INOUT_WORDS		4096
#define INOUT_PASSES	2

static void test_inout(void)
{
	static const struct {
		const char *name;
		uint8_t flags;
	} runs[] = {
		{ "in place, prefetch", MARS_JQ_FLAG_NONE },
		{ "in place, no prefetch", MARS_JQ_FLAG_NO_PREFETCH },
	};
	uint32_t bytes = NUM_JOBS * INOUT_WORDS * sizeof(uint32_t);
	uint32_t j, k, *in = memalign(128, bytes), *out = memalign(128, bytes);
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	for (j = 0; j < NUM_JOBS * INOUT_WORDS; j++)
		in[j] = 3 + 5 * j;
	ro->scale = 61;

	CHECK(mars_jq_fence_create(&fence));
	for (k = 0; k < sizeof(runs) / sizeof(runs[0]); k++) {
		struct mars_jq_params params = { 0, 1, 0, 0, runs[k].flags };
		struct mars_jq_id jq;

		memset(out, 0, bytes);
		CHECK(mars_jq_create(mars, &jq, "inout", &params));
		for (j = 0; j < NUM_JOBS; j++) {
			job_init_words(&jobs[j], in + j * INOUT_WORDS, out + j * INOUT_WORDS, ro, j,
				       INOUT_WORDS);
			jobs[j].header.flags = MARS_JOB_FLAG_INOUT;
			jobs[j].header.out_size = 0;
			params_of(&jobs[j])->passes = INOUT_PASSES;
			CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
		}
		CHECK(mars_jq_fence_wait(fence));
		CHECK(mars_jq_destroy(&jq));

		verify_passes(runs[k].name, in, out, NUM_JOBS, 61, 0, INOUT_WORDS, INOUT_PASSES);
	}

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(ro);
	free(out);
	free(in);
}

/*
 * Jobs with four inputs of 16 bytes to 6 KB, which lie apart and out of order in main memory:
 * the job finds them back to back in its input buffer, in the order of its descriptor.
 */
#define GATHER_IN		4
#define GATHER_WORDS	3076		/* the inputs' words together */
#define GATHER_STRIDE	3200		/* words of main memory each job's inputs lie in */

static const uint32_t gather_words[GATHER_IN] = { 4, 512, 1024, 1536 };
static const uint32_t gather_offset[GATHER_IN] = { 2112, 1568, 2144, 0 };

static void job_init_gather(struct jqtest_job *job, const uint32_t *pool, uint32_t *out,
			    const struct jqtest_ro *ro, uint32_t add)
{
	struct jqtest_params *params;
	uint32_t e, bytes = GATHER_WORDS * sizeof(uint32_t);

	memset(job, 0, sizeof(*job));
	job->header.program_ea = program;
	job->header.size = sizeof(*job);
	job->header.dma_ea_high = (uint32_t)(mars_ptr_to_ea(pool) >> 32);
	job->header.num_in = GATHER_IN;
	job->header.num_ro = 1;
	job->header.in_size = bytes;
	job->header.out_size = bytes;

	for (e = 0; e < GATHER_IN; e++)
		mars_job_dma_set(&MARS_JOB_DMA(job)[e], gather_words[e] * sizeof(uint32_t),
				 mars_ptr_to_ea(pool + gather_offset[e]));
	mars_job_dma_set(&MARS_JOB_DMA(job)[GATHER_IN], sizeof(*ro), mars_ptr_to_ea(ro));

	params = MARS_JOB_USER_DATA(job);
	params->out_ea = mars_ptr_to_ea(out);
	params->add = add;
	params->passes = 1;
}

static void test_gather(void)
{
	static const struct {
		const char *name;
		uint8_t num_spus;
	} runs[] = {
		{ "four inputs, 1 SPU", 1 },
		{ "four inputs, every SPU", 0 },
	};
	uint32_t pool_bytes = NUM_JOBS * GATHER_STRIDE * sizeof(uint32_t);
	uint32_t bytes = NUM_JOBS * GATHER_WORDS * sizeof(uint32_t);
	uint32_t *pool = memalign(128, pool_bytes), *want_in = memalign(128, bytes);
	uint32_t *out = memalign(128, bytes);
	uint32_t j, e, k, at;
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	for (k = 0; k < NUM_JOBS * GATHER_STRIDE; k++)
		pool[k] = 0x10000 + 7 * k;
	ro->scale = 67;

	/* the inputs as the jobs find them: in descriptor order, back to back */
	for (j = 0; j < NUM_JOBS; j++) {
		at = j * GATHER_WORDS;
		for (e = 0; e < GATHER_IN; e++) {
			memcpy(want_in + at, pool + j * GATHER_STRIDE + gather_offset[e],
			       gather_words[e] * sizeof(uint32_t));
			at += gather_words[e];
		}
	}

	CHECK(mars_jq_fence_create(&fence));
	for (k = 0; k < sizeof(runs) / sizeof(runs[0]); k++) {
		struct mars_jq_params params = { 0, runs[k].num_spus, 0, 0, MARS_JQ_FLAG_NONE };
		struct mars_jq_id jq;

		memset(out, 0, bytes);
		CHECK(mars_jq_create(mars, &jq, "gather", &params));
		for (j = 0; j < NUM_JOBS; j++) {
			job_init_gather(&jobs[j], pool + j * GATHER_STRIDE, out + j * GATHER_WORDS,
					ro, j);
			CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
		}
		CHECK(mars_jq_fence_wait(fence));
		CHECK(mars_jq_destroy(&jq));

		verify_words(runs[k].name, want_in, out, NUM_JOBS, 67, 0, GATHER_WORDS);
	}

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(ro);
	free(out);
	free(want_in);
	free(pool);
}

/*
 * Jobs with up to four read-only entries, of 16 bytes to 32 KB, report what each holds. Modules
 * keep entries from the top of LS down while they and those above them stay the same, so the
 * sets come in an order that keeps some, drops some, adds and swaps:
 *
 *   A B C D, A B C D again, A B, A B C D, A B E D twice, D C B A, C alone, F alone, B alone
 *
 * A B C D right after A B finds C and D where the stack of A B lay. A B E D right after A B C D
 * keeps D at its address in main memory, but E above it is smaller than C, so D lies higher.
 * F is the first KB of B: B after F has F's address but is larger. The cycle goes on to the
 * next one's A B C D. On 1 SPU the jobs run in this order; on every SPU, in whatever order
 * each module takes them.
 */
#define RO_BUFS			6
#define RO_SETS			10
#define RO_CYCLES		6
#define RO_JOBS			(RO_SETS * RO_CYCLES)

/* A to F: F is B's first KB, at B's address */
static const uint32_t ro_size[RO_BUFS] = { 16, 4096, 32768, 1024, 2048, 1024 };
#define RO_F			5
#define RO_F_OF			1

static const struct {
	uint32_t num;
	uint8_t buf[MARS_JOB_RO_MAX];
} ro_sets[RO_SETS] = {
	{ 4, { 0, 1, 2, 3 } },
	{ 4, { 0, 1, 2, 3 } },
	{ 2, { 0, 1 } },
	{ 4, { 0, 1, 2, 3 } },
	{ 4, { 0, 1, 4, 3 } },
	{ 4, { 0, 1, 4, 3 } },
	{ 4, { 3, 2, 1, 0 } },
	{ 1, { 2 } },
	{ 1, { RO_F } },
	{ 1, { 1 } },
};

/* what is wrong with the report of a job of set s, or NULL */
static const char *ro_check(const struct jqtest_ro_report *report, uint32_t s,
			    uint32_t *const bufs[RO_BUFS])
{
	uint32_t i, k;

	if (report->num_ro != ro_sets[s].num)
		return "num_ro";
	if (!report->aligned)
		return "an entry not 128-byte aligned";

	for (i = 0; i < report->num_ro; i++) {
		const struct jqtest_ro_entry *entry = &report->entry[i];
		uint32_t b = ro_sets[s].buf[i], n = ro_size[b] / sizeof(uint32_t);

		if (entry->first != bufs[b][0] || entry->last != bufs[b][n - 1] ||
		    entry->sum != jqtest_ro_sum(bufs[b], n))
			return "an entry holds what it should not";
		if (entry->addr < 0x40000 - MARS_JOB_LS_MAX || entry->addr + ro_size[b] > 0x40000)
			return "an entry outside the job's LS";

		/* no two entries overlap */
		for (k = 0; k < i; k++) {
			const struct jqtest_ro_entry *other = &report->entry[k];

			if (entry->addr < other->addr + ro_size[ro_sets[s].buf[k]] &&
			    other->addr < entry->addr + ro_size[b])
				return "two entries overlap";
		}
	}

	return NULL;
}

static void test_ro_cache(void)
{
	static const struct {
		const char *name;
		uint8_t num_spus;
	} runs[] = {
		{ "read-only entries, 1 SPU", 1 },
		{ "read-only entries, every SPU", 0 },
	};
	uint32_t *bufs[RO_BUFS], *in = memalign(128, 128);
	uint32_t b, j, k, i, bad;
	struct jqtest_ro_report *reports = memalign(128, RO_JOBS * sizeof(*reports));
	struct jqtest_job *jobs = jobs_alloc(RO_JOBS);
	uint64_t fence;

	memset(in, 0, 128);
	for (b = 0; b < RO_BUFS; b++) {
		if (b == RO_F) {
			bufs[b] = bufs[RO_F_OF];
			continue;
		}
		bufs[b] = memalign(128, ro_size[b]);
		for (k = 0; k < ro_size[b] / sizeof(uint32_t); k++)
			bufs[b][k] = ((b + 1) << 24) ^ (k * 2654435761u);
	}

	for (j = 0; j < RO_JOBS; j++) {
		struct jqtest_job *job = &jobs[j];
		struct jqtest_params *params;
		uint32_t s = j % RO_SETS;

		memset(job, 0, sizeof(*job));
		job->header.program_ea = program;
		job->header.size = sizeof(*job);
		job->header.dma_ea_high = (uint32_t)(mars_ptr_to_ea(in) >> 32);
		job->header.num_in = 1;
		job->header.num_ro = ro_sets[s].num;
		job->header.in_size = 16;
		job->header.out_size = sizeof(*reports);

		mars_job_dma_set(&MARS_JOB_DMA(job)[0], 16, mars_ptr_to_ea(in));
		for (i = 0; i < ro_sets[s].num; i++)
			mars_job_dma_set(&MARS_JOB_DMA(job)[1 + i], ro_size[ro_sets[s].buf[i]],
					 mars_ptr_to_ea(bufs[ro_sets[s].buf[i]]));

		params = MARS_JOB_USER_DATA(job);
		params->out_ea = mars_ptr_to_ea(&reports[j]);
		params->copy = JQTEST_RO_CHECK;
		params->passes = 1;
	}

	CHECK(mars_jq_fence_create(&fence));
	for (k = 0; k < sizeof(runs) / sizeof(runs[0]); k++) {
		struct mars_jq_params params = { 0, runs[k].num_spus, 0, 0, MARS_JQ_FLAG_NONE };
		struct mars_jq_id jq;

		memset(reports, 0, RO_JOBS * sizeof(*reports));
		CHECK(mars_jq_create(mars, &jq, "ro", &params));
		for (j = 0; j < RO_JOBS; j++)
			CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
		CHECK(mars_jq_fence_wait(fence));
		CHECK(mars_jq_destroy(&jq));

		for (j = 0, bad = 0; j < RO_JOBS; j++) {
			const char *wrong = ro_check(&reports[j], j % RO_SETS, bufs);

			if (wrong) {
				if (!bad)
					printf("  FAIL %s: job %u (set %u): %s\n", runs[k].name, j,
					       j % RO_SETS, wrong);
				bad++;
			}
		}
		pass_or_fail(runs[k].name, bad);
	}

	mars_jq_fence_destroy(fence);
	for (b = 0; b < RO_BUFS; b++)
		if (b != RO_F)
			free(bufs[b]);
	free(jobs);
	free(reports);
	free(in);
}

/*
 * A queue made where a destroyed one was finds nothing its modules held: its jobs read their
 * read-only entry, of the same address and size, after the host changed it in between. The
 * first queue's jobs run on every SPU, so each module that ran one holds the old entry.
 */
#define REUSE_WORDS		1024

static void reuse_run(const char *what, const struct mars_jq_id *jq, struct jqtest_job *jobs,
		      struct jqtest_ro_report *reports, const uint32_t *ro, uint64_t fence)
{
	uint32_t j, bad = 0;

	memset(reports, 0, NUM_JOBS * sizeof(*reports));
	for (j = 0; j < NUM_JOBS; j++)
		CHECK(mars_jq_submit(jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	CHECK(mars_jq_fence_wait(fence));

	for (j = 0; j < NUM_JOBS; j++) {
		const struct jqtest_ro_entry *entry = &reports[j].entry[0];

		if (reports[j].num_ro != 1 || entry->first != ro[0] ||
		    entry->last != ro[REUSE_WORDS - 1] ||
		    entry->sum != jqtest_ro_sum(ro, REUSE_WORDS)) {
			if (!bad)
				printf("  FAIL %s: job %u read 0x%08x, not 0x%08x\n", what, j,
				       entry->first, ro[0]);
			bad++;
		}
	}
	pass_or_fail(what, bad);
}

static void test_queue_reuse(void)
{
	uint32_t j, k, *in = memalign(128, 128);
	uint32_t *ro = memalign(128, REUSE_WORDS * sizeof(uint32_t));
	struct jqtest_ro_report *reports = memalign(128, NUM_JOBS * sizeof(*reports));
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	struct mars_jq_id jq;
	uint64_t fence, first_ea;

	memset(in, 0, 128);
	for (k = 0; k < REUSE_WORDS; k++)
		ro[k] = 0x11000000 ^ (k * 2654435761u);

	for (j = 0; j < NUM_JOBS; j++) {
		struct jqtest_job *job = &jobs[j];
		struct jqtest_params *params;

		memset(job, 0, sizeof(*job));
		job->header.program_ea = program;
		job->header.size = sizeof(*job);
		job->header.dma_ea_high = (uint32_t)(mars_ptr_to_ea(in) >> 32);
		job->header.num_in = 1;
		job->header.num_ro = 1;
		job->header.in_size = 16;
		job->header.out_size = sizeof(*reports);
		mars_job_dma_set(&MARS_JOB_DMA(job)[0], 16, mars_ptr_to_ea(in));
		mars_job_dma_set(&MARS_JOB_DMA(job)[1], REUSE_WORDS * sizeof(uint32_t),
				 mars_ptr_to_ea(ro));

		params = MARS_JOB_USER_DATA(job);
		params->out_ea = mars_ptr_to_ea(&reports[j]);
		params->copy = JQTEST_RO_CHECK;
		params->passes = 1;
	}

	CHECK(mars_jq_fence_create(&fence));
	CHECK(mars_jq_create(mars, &jq, "reuse 1", NULL));
	reuse_run("a queue before one made where it was", &jq, jobs, reports, ro, fence);
	first_ea = jq.jq_ea;
	CHECK(mars_jq_destroy(&jq));

	for (k = 0; k < REUSE_WORDS; k++)
		ro[k] = 0x22000000 ^ (k * 2654435761u);

	/* the allocator hands the freed block out again: nothing else was allocated meanwhile */
	CHECK(mars_jq_create(mars, &jq, "reuse 2", NULL));
	if (jq.jq_ea == first_ea)
		reuse_run("a queue made where one was", &jq, jobs, reports, ro, fence);
	else
		printf("  ..   a queue made where one was: made elsewhere, not checked\n");
	CHECK(mars_jq_destroy(&jq));

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(reports);
	free(ro);
	free(in);
}

/*
 * A job whose scratch takes all the LS its program, buffers, stack and ro leave it uses nearly
 * all of its stack: with stack_size of 64 KB, and with the default.
 */
static void test_stack(void)
{
	static const struct {
		const char *name;
		uint32_t stack_size;	/* 0 for the default */
		uint32_t use;
	} runs[] = {
		{ "a stack of 64 KB", 0x10000, 0xf000 },
		{ "the default stack", 0, MARS_JOB_STACK_SIZE_DEFAULT - 0x400 },
	};
	uint32_t k, *in = memalign(128, 128);
	struct jqtest_stack *report = memalign(128, sizeof(*report));
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	struct jqtest_job *job = jobs_alloc(1);
	uint64_t fence;

	memset(in, 0, 128);
	ro->scale = 0x600d;
	ro->pad[0] = 0x5eed;
	ro->pad[1] = 0xface;
	ro->pad[2] = 0xfeed;

	CHECK(mars_jq_fence_create(&fence));
	for (k = 0; k < sizeof(runs) / sizeof(runs[0]); k++) {
		struct mars_jq_params params = { 0, 1, 0, 0, MARS_JQ_FLAG_NONE };
		struct mars_jq_id jq;
		struct jqtest_params *job_params;
		uint32_t stack = runs[k].stack_size ? runs[k].stack_size :
			MARS_JOB_STACK_SIZE_DEFAULT;
		const char *wrong = NULL;

		memset(job, 0, sizeof(*job));
		job->header.program_ea = program;
		job->header.size = sizeof(*job);
		job->header.dma_ea_high = (uint32_t)(mars_ptr_to_ea(in) >> 32);
		job->header.num_in = 1;
		job->header.num_ro = 1;
		job->header.in_size = 16;
		job->header.out_size = sizeof(*report);
		job->header.stack_size = runs[k].stack_size;
		/* LS less the program, in and out (128 bytes each), the stack and ro */
		job->header.scratch_size = (MARS_JOB_LS_MAX - PROGRAM_LS_MAX - 256 -
					    stack - 128) & ~127;
		mars_job_dma_set(&MARS_JOB_DMA(job)[0], 16, mars_ptr_to_ea(in));
		mars_job_dma_set(&MARS_JOB_DMA(job)[1], sizeof(*ro), mars_ptr_to_ea(ro));

		job_params = MARS_JOB_USER_DATA(job);
		job_params->out_ea = mars_ptr_to_ea(report);
		job_params->copy = JQTEST_STACK;
		job_params->passes = 1;
		job_params->arg = runs[k].use;

		memset(report, 0, sizeof(*report));
		CHECK(mars_jq_create(mars, &jq, "stack", &params));
		CHECK(mars_jq_submit(&jq, (struct mars_job *)job, 0, fence, 0));
		CHECK(mars_jq_fence_wait(fence));
		CHECK(mars_jq_destroy(&jq));

		if (!report->scratch_ok)
			wrong = "the stack ran into scratch";
		else if (!report->ro_ok || report->ro_word[0] != ro->scale ||
			 report->ro_word[1] != ro->pad[0] || report->ro_word[2] != ro->pad[1] ||
			 report->ro_word[3] != ro->pad[2])
			wrong = "the stack ran into ro";
		else if (report->used != runs[k].use)
			wrong = "the stack did not hold what the job put on it";
		/* the frame it was called with, 32 bytes, holds the job's link register */
		else if (report->sp >= report->ro_low || report->sp < report->ro_low - stack ||
			 report->chain + 32 > report->ro_low || report->chain <= report->sp)
			wrong = "the stack pointer lay outside the stack";
		else if (report->ro_low - stack < report->scratch_end)
			wrong = "scratch reaches into the stack";

		if (wrong) {
			printf("  FAIL %s: %s (sp 0x%x, scratch to 0x%x, ro from 0x%x)\n",
			       runs[k].name, wrong, report->sp, report->scratch_end, report->ro_low);
			failures++;
		} else
			printf("  ok   %s\n", runs[k].name);
	}

	mars_jq_fence_destroy(fence);
	free(job);
	free(ro);
	free(report);
	free(in);
}

/* lines of 128 bytes a JQTEST_HOLD job watches and says it started in: one per job */
#define HOLD_LINE_WORDS	32

static void hold_init(struct jqtest_job *job, const uint32_t *in, uint32_t *line,
		      const struct jqtest_ro *ro)
{
	job_init(job, in, line, ro, 0);
	params_of(job)->copy = JQTEST_HOLD;
}

static int hold_started(const uint32_t *line)
{
	return __atomic_load_n(&line[4], __ATOMIC_SEQ_CST) != 0;
}

static void hold_release(uint32_t *line)
{
	__atomic_store_n(&line[0], 1, __ATOMIC_SEQ_CST);
}

static void wait_us(s64 us)
{
	s64 start = sysGetSystemTime();

	while (sysGetSystemTime() - start < us)
		;
}

/*
 * A queue of 2 modules on a context of 6 MPUs, at a priority not the default: of 3 jobs that
 * hold their SPU, 2 start, and the third only once one of them finished. Each module takes one
 * job at a time and none ahead, so which job waits does not depend on how they were taken. That
 * jobs of a higher priority queue run first is not tested: modules give up their SPU only when
 * they wait or yield, so the order would depend on timing.
 */
#define SPUS_HOLDS		3

static void test_spus(void)
{
	struct mars_jq_params params = { 0, 2, 50, 1, MARS_JQ_FLAG_NO_PREFETCH };
	struct mars_jq_id jq;
	uint32_t j, started, at_once, *in = words_alloc(1);
	uint32_t *lines = memalign(128, SPUS_HOLDS * HOLD_LINE_WORDS * sizeof(uint32_t));
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	struct jqtest_job *jobs = jobs_alloc(SPUS_HOLDS);
	uint64_t fence;
	int third;
	s64 start;

	fill(in, 1, 0);
	memset(lines, 0, SPUS_HOLDS * HOLD_LINE_WORDS * sizeof(uint32_t));
	ro->scale = 1;

	CHECK(mars_jq_fence_create(&fence));
	CHECK(mars_jq_create(mars, &jq, "2 spus", &params));
	for (j = 0; j < SPUS_HOLDS; j++) {
		hold_init(&jobs[j], in, lines + j * HOLD_LINE_WORDS, ro);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}

	/* 2 start within 1 s, and the third does not in the 20 ms after */
	start = sysGetSystemTime();
	do {
		for (j = 0, started = 0; j < SPUS_HOLDS; j++)
			started += hold_started(lines + j * HOLD_LINE_WORDS);
	} while (started < 2 && sysGetSystemTime() - start < 1000000);
	wait_us(20000);
	for (j = 0, at_once = 0; j < SPUS_HOLDS; j++)
		at_once += hold_started(lines + j * HOLD_LINE_WORDS);

	/* let one go: the third starts within 1 s */
	for (j = 0; j < SPUS_HOLDS && !hold_started(lines + j * HOLD_LINE_WORDS); j++)
		;
	if (j < SPUS_HOLDS)
		hold_release(lines + j * HOLD_LINE_WORDS);
	start = sysGetSystemTime();
	do {
		for (j = 0, started = 0; j < SPUS_HOLDS; j++)
			started += hold_started(lines + j * HOLD_LINE_WORDS);
	} while (started < SPUS_HOLDS && sysGetSystemTime() - start < 1000000);
	third = started == SPUS_HOLDS;

	for (j = 0; j < SPUS_HOLDS; j++)
		hold_release(lines + j * HOLD_LINE_WORDS);
	CHECK(mars_jq_fence_wait(fence));
	CHECK(mars_jq_destroy(&jq));

	if (at_once == 2)
		printf("  ok   a queue of 2 SPUs ran 2 jobs at once\n");
	else {
		printf("  FAIL a queue of 2 SPUs ran %u jobs at once\n", at_once);
		failures++;
	}
	if (third)
		printf("  ok   its third job ran once one of them finished\n");
	else {
		printf("  FAIL its third job did not run once one of them finished\n");
		failures++;
	}

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(ro);
	free(lines);
	free(in);
}

/*
 * MARS_JQ_FLAG_BUSY_WAIT: the modules keep their SPUs while the queue is empty and while a job
 * waits at a barrier, yielding them only to workloads that want them. On every SPU: jobs fanned
 * out; jobs behind a barrier that stays shut for 1 ms; jobs after the queue sat empty for 10 ms;
 * destroy while it is empty. Then a second queue must run its jobs while a busy-waiting queue
 * sits empty on every SPU.
 */
static void test_busy_wait(void)
{
	struct mars_jq_params params = { 0, 0, 0, 0, MARS_JQ_FLAG_BUSY_WAIT };
	struct mars_jq_params params_b = { 0, 1, 0, 0, MARS_JQ_FLAG_NONE };
	struct mars_jq_id jq, b;
	uint32_t j, bytes = NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t), early;
	uint32_t *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	uint32_t *line = memalign(128, HOLD_LINE_WORDS * sizeof(uint32_t));
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS), *hold = jobs_alloc(1);
	uint64_t fence;
	s64 start;
	int ran;

	fill(in, NUM_JOBS, 71);
	ro->scale = 73;

	CHECK(mars_jq_fence_create(&fence));
	CHECK(mars_jq_create(mars, &jq, "busy", &params));

	memset(out, 0, bytes);
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}
	CHECK(mars_jq_fence_wait(fence));
	verify("busy-wait: fan out", in, out, NUM_JOBS, 73, 0);

	/* none of the jobs behind the barrier may run while the hold job holds it shut */
	memset(out, 0, bytes);
	memset(line, 0, HOLD_LINE_WORDS * sizeof(uint32_t));
	hold_init(hold, in, line, ro);
	CHECK(mars_jq_submit(&jq, (struct mars_job *)hold, 0, fence, 0));
	CHECK(mars_jq_barrier(&jq, 1 << 0, 0));
	for (j = 0; j < NUM_JOBS; j++)
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	wait_us(1000);
	for (j = 0, early = 0; j < NUM_JOBS * JQTEST_WORDS; j++)
		early += out[j] != 0;
	hold_release(line);
	CHECK(mars_jq_fence_wait(fence));
	if (!early)
		printf("  ok   busy-wait: nothing ran past a shut barrier\n");
	else {
		printf("  FAIL busy-wait: %u words written past a shut barrier\n", early);
		failures++;
	}
	verify("busy-wait: jobs behind a barrier", in, out, NUM_JOBS, 73, 0);

	wait_us(10000);
	memset(out, 0, bytes);
	for (j = 0; j < NUM_JOBS; j++)
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	CHECK(mars_jq_fence_wait(fence));
	verify("busy-wait: jobs after the queue sat empty", in, out, NUM_JOBS, 73, 0);

	wait_us(10000);
	expect("busy-wait: destroy while empty", mars_jq_destroy(&jq), MARS_SUCCESS);

	/* 2 s for queue B beside an empty busy-waiting queue on every SPU */
	CHECK(mars_jq_create(mars, &jq, "busy", &params));
	CHECK(mars_jq_create(mars, &b, "beside busy", &params_b));
	wait_us(10000);
	memset(out, 0, bytes);
	for (j = 0; j < NUM_JOBS; j++)
		CHECK(mars_jq_submit(&b, (struct mars_job *)&jobs[j], 0, fence, 0));
	start = sysGetSystemTime();
	while (!(ran = mars_jq_fence_try_wait(fence) == MARS_SUCCESS) &&
	       sysGetSystemTime() - start < 2000000)
		;
	CHECK(mars_jq_destroy(&jq));
	CHECK(mars_jq_fence_wait(fence));
	CHECK(mars_jq_destroy(&b));
	if (ran)
		printf("  ok   a queue ran beside a busy-waiting one\n");
	else {
		printf("  FAIL a queue did not run beside a busy-waiting one\n");
		failures++;
	}
	verify("jobs beside a busy-waiting queue", in, out, NUM_JOBS, 73, 0);

	mars_jq_fence_destroy(fence);
	free(hold);
	free(jobs);
	free(ro);
	free(line);
	free(out);
	free(in);
}

/*
 * More jobs of one group than its 16-bit counters reach, with no barrier: 40000 jobs of group 3,
 * then a barrier on it and one job behind. A gate left at 0 would shut once 32768 jobs were done.
 * 10 s for them, then the queue is left as it is, and the fence too.
 */
#define MANY_JOBS		40000

static void test_many_jobs(void)
{
	struct mars_jq_id jq;
	uint32_t j, bytes = NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t);
	uint32_t *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;
	s64 start;
	int ret;

	fill(in, NUM_JOBS, 103);
	memset(out, 0, bytes);
	ro->scale = 107;

	CHECK(mars_jq_fence_create(&fence));
	CHECK(mars_jq_create(mars, &jq, "many", NULL));
	for (j = 0; j < NUM_JOBS; j++)
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);

	/* the same descriptors again and again: unchanged, so they may be in the queue twice */
	for (j = 0; j < MANY_JOBS; j++)
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j % NUM_JOBS], 3, fence, 0));
	CHECK(mars_jq_barrier(&jq, 1 << 3, 0));
	CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[0], 3, fence, 0));

	start = sysGetSystemTime();
	while ((ret = mars_jq_fence_try_wait(fence)) == MARS_ERROR_BUSY &&
	       sysGetSystemTime() - start < 10000000)
		;
	if (ret != MARS_SUCCESS) {
		printf("  FAIL %u jobs of one group did not finish in 10 s\n", MANY_JOBS + 1);
		failures++;
		return;
	}
	CHECK(mars_jq_destroy(&jq));
	verify("40000 jobs of one group, then a barrier", in, out, NUM_JOBS, 107, 0);

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(ro);
	free(out);
	free(in);
}

/*
 * Jobs that run from copies of their descriptors: one descriptor, written anew for each job and
 * scribbled over once submitted, for many more jobs than the queue has copies, so each copy is
 * taken again and again. Two SPUs and barriers between groups, so modules hold jobs at gates.
 */
#define COPY_JOBS			400
#define COPY_DEPTH			16

static void test_copies(struct jqtest_ro *ro)
{
	struct mars_jq_params params = { .depth = COPY_DEPTH, .num_spus = 2,
					 .jobs_per_take = MARS_JQ_JOBS_PER_TAKE_MAX,
					 .copy_size = sizeof(struct jqtest_job) };
	struct mars_jq_params bad = { .num_spus = 1 };
	struct mars_jq_id jq;
	struct jqtest_job *job = jobs_alloc(1);
	uint32_t j, *in = words_alloc(COPY_JOBS), *out = words_alloc(COPY_JOBS);
	uint64_t fence;
	int ret;

	bad.copy_size = 72;
	expect("refuses a copy size not a multiple of 16", mars_jq_create(mars, &jq, "copies", &bad),
	       MARS_ERROR_PARAMS);
	bad.copy_size = 32;
	expect("refuses a copy size below MARS_JOB_SIZE_MIN",
	       mars_jq_create(mars, &jq, "copies", &bad), MARS_ERROR_PARAMS);
	bad.copy_size = MARS_JOB_SIZE_MAX + 16;
	expect("refuses a copy size over MARS_JOB_SIZE_MAX",
	       mars_jq_create(mars, &jq, "copies", &bad), MARS_ERROR_PARAMS);

	fill(in, COPY_JOBS, 103);
	ro->scale = 107;
	memset(out, 0, COPY_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	job_init(job, in, out, ro, 0);

	/* refused: a queue without copies, a descriptor larger than its copies */
	bad.copy_size = 0;
	CHECK(mars_jq_create(mars, &jq, "no copies", &bad));
	expect("refuses a copy on a queue without copies",
	       mars_jq_submit(&jq, (struct mars_job *)job, 0, 0, MARS_JQ_SUBMIT_COPY),
	       MARS_ERROR_PARAMS);
	CHECK(mars_jq_destroy(&jq));
	bad.copy_size = sizeof(*job) - 64;
	CHECK(mars_jq_create(mars, &jq, "small copies", &bad));
	expect("refuses a descriptor larger than the queue's copies",
	       mars_jq_submit(&jq, (struct mars_job *)job, 0, 0, MARS_JQ_SUBMIT_COPY),
	       MARS_ERROR_LIMIT);
	CHECK(mars_jq_destroy(&jq));

	CHECK(mars_jq_create(mars, &jq, "copies", &params));
	CHECK(mars_jq_fence_create(&fence));
	for (j = 0; j < COPY_JOBS; j++) {
		if (j && !(j % 16))
			CHECK(mars_jq_barrier(&jq, 1 << ((j / 16) & 1), 0));
		job_init(job, in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)job, (j / 16) & 1, fence,
				     MARS_JQ_SUBMIT_COPY));
		memset(job, 0x5a, sizeof(*job));
	}
	ret = mars_jq_fence_wait_timeout(fence, 5000000);
	if (ret != MARS_SUCCESS) {
		printf("  FAIL jobs from copies of one descriptor: not finished in 5 s (%d)\n", ret);
		failures++;
		return;
	}
	CHECK(mars_jq_destroy(&jq));
	verify("jobs from copies of one descriptor, scribbled over after each submit", in, out,
	       COPY_JOBS, 107, 0);

	mars_jq_fence_destroy(fence);
	free(out);
	free(in);
	free(job);
}

/*
 * Lists of jobs: what a list with one bad descriptor leaves (nothing), lists longer than the
 * queue, lists from copies, lists that must fit at once (MARS_JQ_SUBMIT_TRY) behind a job that
 * holds the only SPU, and what submitting costs the host one job at a time and in a list: the
 * list goes in at once, so a fence that counted it as fewer jobs ends its wait early.
 */
#define LIST_JOBS			1000
#define LIST_DEPTH			16
#define LIST_SPEED_JOBS		1024

static void lists_point(const struct mars_job **list, struct jqtest_job *jobs, uint32_t n)
{
	uint32_t j;

	for (j = 0; j < n; j++)
		list[j] = (const struct mars_job *)&jobs[j];
}

static void test_lists(struct jqtest_ro *ro)
{
	struct mars_jq_params params = { .depth = LIST_DEPTH, .num_spus = 2,
					 .copy_size = sizeof(struct jqtest_job) };
	struct mars_jq_params speed = { .depth = 2 * LIST_SPEED_JOBS, .num_spus = 1 };
	struct mars_jq_id jq;
	struct jqtest_job *jobs = jobs_alloc(LIST_SPEED_JOBS), *hold = jobs_alloc(1);
	const struct mars_job **list = malloc(LIST_SPEED_JOBS * sizeof(*list));
	uint32_t j, last, *in = words_alloc(LIST_SPEED_JOBS), *out = words_alloc(LIST_SPEED_JOBS);
	uint32_t *line = memalign(128, HOLD_LINE_WORDS * sizeof(uint32_t));
	uint64_t fence;
	s64 start, one = 0, listed = 0;
	int ret;

	fill(in, LIST_SPEED_JOBS, 127);
	ro->scale = 131;
	CHECK(mars_jq_fence_create(&fence));
	CHECK(mars_jq_create(mars, &jq, "lists", &params));

	/* refused: nothing of the list is submitted */
	memset(out, 0, 8 * JQTEST_WORDS * sizeof(uint32_t));
	for (j = 0; j < 8; j++)
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
	lists_point(list, jobs, 8);
	jobs[5].header.size = 0;
	expect("refuses a list with a bad descriptor in it",
	       mars_jq_submit_list(&jq, list, 8, 0, fence, 0), MARS_ERROR_FORMAT);
	list[5] = NULL;
	expect("refuses a list with a NULL in it", mars_jq_submit_list(&jq, list, 8, 0, fence, 0),
	       MARS_ERROR_NULL);
	expect("refuses a list longer than the queue with MARS_JQ_SUBMIT_TRY",
	       mars_jq_submit_list(&jq, list, LIST_DEPTH + 1, 0, fence, MARS_JQ_SUBMIT_TRY),
	       MARS_ERROR_PARAMS);
	expect("submits a list of no jobs", mars_jq_submit_list(&jq, list, 0, 0, fence, 0),
	       MARS_SUCCESS);
	wait_us(10000);
	expect("nothing of the refused lists ran", mars_jq_fence_try_wait(fence), MARS_SUCCESS);
	for (j = 0; j < 8 * JQTEST_WORDS && !out[j]; j++)
		;
	pass_or_fail("nothing of the refused lists was written", j < 8 * JQTEST_WORDS);

	/* longer than the queue: in runs, as it has room */
	memset(out, 0, LIST_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	for (j = 0; j < LIST_JOBS; j++)
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
	lists_point(list, jobs, LIST_JOBS);
	CHECK(mars_jq_submit_list(&jq, list, LIST_JOBS, 0, fence, 0));
	CHECK(mars_jq_fence_wait(fence));
	verify("a list of 1000 jobs on a queue of 16", in, out, LIST_JOBS, 131, 0);

	/* from copies: every descriptor scribbled over once the list is in */
	memset(out, 0, LIST_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	for (j = 0; j < LIST_JOBS; j++)
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
	CHECK(mars_jq_submit_list(&jq, list, LIST_JOBS, 0, fence, MARS_JQ_SUBMIT_COPY));
	memset(jobs, 0x5a, LIST_JOBS * sizeof(*jobs));
	CHECK(mars_jq_fence_wait(fence));
	verify("a list of 1000 jobs from copies", in, out, LIST_JOBS, 131, 0);
	CHECK(mars_jq_destroy(&jq));

	/* all or none: a hold keeps the only SPU, the queue fills behind it */
	params.num_spus = 1;
	CHECK(mars_jq_create(mars, &jq, "lists try", &params));
	memset(line, 0, HOLD_LINE_WORDS * sizeof(uint32_t));
	memset(out, 0, LIST_DEPTH * JQTEST_WORDS * sizeof(uint32_t));
	hold_init(hold, in, line, ro);
	CHECK(mars_jq_submit(&jq, (struct mars_job *)hold, 1, 0, 0));
	for (j = 0; j < 1000 && !hold_started(line); j++)
		wait_us(1000);
	/* one job more than fits: the list refused takes it */
	for (j = 0; j < LIST_DEPTH + 1; j++)
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
	lists_point(list, jobs, LIST_DEPTH + 1);
	CHECK(mars_jq_submit_list(&jq, list, 10, 0, fence, MARS_JQ_SUBMIT_TRY));
	expect("refuses a list the queue has no room for with MARS_JQ_SUBMIT_TRY",
	       mars_jq_submit_list(&jq, list + 10, 7, 0, fence, MARS_JQ_SUBMIT_TRY),
	       MARS_ERROR_BUSY);
	expect("submits a list that just fits with MARS_JQ_SUBMIT_TRY",
	       mars_jq_submit_list(&jq, list + 10, 6, 0, fence, MARS_JQ_SUBMIT_TRY),
	       MARS_SUCCESS);
	hold_release(line);
	ret = mars_jq_fence_wait_timeout(fence, 2000000);
	if (ret != MARS_SUCCESS) {
		printf("  FAIL lists that had to fit at once: not finished in 2 s (%d)\n", ret);
		failures++;
		return;
	}
	CHECK(mars_jq_destroy(&jq));
	verify("lists that had to fit at once", in, out, LIST_DEPTH, 131, 0);

	/* the host's cost: jobs behind a hold, so that no module takes one meanwhile */
	CHECK(mars_jq_create(mars, &jq, "lists speed", &speed));
	for (j = 0; j < LIST_SPEED_JOBS; j++)
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
	lists_point(list, jobs, LIST_SPEED_JOBS);
	for (j = 0; j < 2; j++) {
		memset(out, 0, LIST_SPEED_JOBS * JQTEST_WORDS * sizeof(uint32_t));
		memset(line, 0, HOLD_LINE_WORDS * sizeof(uint32_t));
		CHECK(mars_jq_submit(&jq, (struct mars_job *)hold, 1, 0, 0));
		while (!hold_started(line))
			;
		start = sysGetSystemTime();
		if (j) {
			CHECK(mars_jq_submit_list(&jq, list, LIST_SPEED_JOBS, 0, fence, 0));
			listed = sysGetSystemTime() - start;
		} else {
			uint32_t k;

			for (k = 0; k < LIST_SPEED_JOBS; k++)
				CHECK(mars_jq_submit(&jq, list[k], 0, fence, 0));
			one = sysGetSystemTime() - start;
		}
		hold_release(line);
		CHECK(mars_jq_fence_wait(fence));

		/*
		 * At once, the last job first, which finishes milliseconds after the hold: the
		 * fence counted every job of the list, not one for the list.
		 */
		last = out[(LIST_SPEED_JOBS - 1) * JQTEST_WORDS];
		verify(j ? "every job of a list done once its fence says so" :
		       "every job submitted one at a time done once its fence says so",
		       in, out, LIST_SPEED_JOBS, 131, 0);
		if (!last) {
			printf("  FAIL %s: the fence ended its wait before the last job\n",
			       j ? "a list" : "jobs one at a time");
			failures++;
		}
	}
	CHECK(mars_jq_destroy(&jq));
	printf("  ..   submitting %u jobs: one at a time %lld us, in a list %lld us\n",
	       LIST_SPEED_JOBS, (long long)one, (long long)listed);

	mars_jq_fence_destroy(fence);
	free(line);
	free(out);
	free(in);
	free(list);
	free(hold);
	free(jobs);
}

void test_queue_options(struct jqtest_ro *ro)
{
	test_spus();
	test_busy_wait();
	test_many_jobs();
	test_copies(ro);
	test_lists(ro);
}

void test_paths(void)
{
	test_inout();
	test_gather();
	test_ro_cache();
	test_queue_reuse();
	test_stack();
}
