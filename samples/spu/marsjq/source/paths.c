#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <mars/context.h>
#include <mars/jq.h>

#include "jqtest.h"
#include "sample.h"

/*
 * Options the tests of main.c leave out: jobs that compute in place, jobs with several inputs,
 * read-only entries beyond the first and their cache, and a stack of a size of the job's own.
 */

static void pass_or_fail(const char *what, uint32_t bad)
{
	if (bad) {
		printf("  FAIL %s: %u wrong\n", what, bad);
		failures++;
	} else
		printf("  ok   %s\n", what);
}

static struct jqtest_params *params_of(struct mars_job256 *job)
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
	struct mars_job256 *jobs = jobs_alloc(NUM_JOBS);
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

static void job_init_gather(struct mars_job256 *job, const uint32_t *pool, uint32_t *out,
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
	struct mars_job256 *jobs = jobs_alloc(NUM_JOBS);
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
 *   A B C D, A B C D again, A B, A B E D twice, D C B A, C alone, A B C D
 */
#define RO_BUFS			5
#define RO_SETS			8
#define RO_CYCLES		6
#define RO_JOBS			(RO_SETS * RO_CYCLES)

static const uint32_t ro_size[RO_BUFS] = { 16, 4096, 32768, 1024, 2048 };	/* A to E */

static const struct {
	uint32_t num;
	uint8_t buf[MARS_JOB_RO_MAX];
} ro_sets[RO_SETS] = {
	{ 4, { 0, 1, 2, 3 } },
	{ 4, { 0, 1, 2, 3 } },
	{ 2, { 0, 1 } },
	{ 4, { 0, 1, 4, 3 } },
	{ 4, { 0, 1, 4, 3 } },
	{ 4, { 3, 2, 1, 0 } },
	{ 1, { 2 } },
	{ 4, { 0, 1, 2, 3 } },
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
		if (entry->addr < MARS_JOB_BASE_ADDR || entry->addr + ro_size[b] > 0x40000)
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
	struct mars_job256 *jobs = jobs_alloc(RO_JOBS);
	uint64_t fence;

	memset(in, 0, 128);
	for (b = 0; b < RO_BUFS; b++) {
		bufs[b] = memalign(128, ro_size[b]);
		for (k = 0; k < ro_size[b] / sizeof(uint32_t); k++)
			bufs[b][k] = ((b + 1) << 24) ^ (k * 2654435761u);
	}

	for (j = 0; j < RO_JOBS; j++) {
		struct mars_job256 *job = &jobs[j];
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
		free(bufs[b]);
	free(jobs);
	free(reports);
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
	struct mars_job256 *job = jobs_alloc(1);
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
		job->header.scratch_size = (0x40000 - MARS_JOB_BASE_ADDR - PROGRAM_LS_MAX - 256 -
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
		else if (!report->ro_ok)
			wrong = "the stack ran into ro";
		else if (report->used != runs[k].use)
			wrong = "the stack did not hold what the job put on it";
		else if (report->sp >= report->ro_low || report->sp < report->ro_low - stack)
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

void test_paths(void)
{
	test_inout();
	test_gather();
	test_ro_cache();
	test_stack();
}
