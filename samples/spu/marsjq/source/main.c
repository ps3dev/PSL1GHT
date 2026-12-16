#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <sys/spu.h>

#include <mars/context.h>
#include <mars/jq.h>

#include "jqtest.h"
#include "job_bin.h"

#define NUM_JOBS		64

static struct mars_context *mars;
static uint64_t program;
static int failures;

#define CHECK(call)															\
	do {																	\
		int ret_ = (call);													\
		if (ret_ != MARS_SUCCESS) {											\
			printf("  FAIL %s:%d: %s returned %d\n", __FILE__, __LINE__,	\
			       #call, ret_);											\
			failures++;														\
			return;															\
		}																	\
	} while (0)

static uint32_t *words_alloc(uint32_t jobs)
{
	return memalign(128, jobs * JQTEST_WORDS * sizeof(uint32_t));
}

static struct mars_job256 *jobs_alloc(uint32_t jobs)
{
	return memalign(128, jobs * sizeof(struct mars_job256));
}

static void job_init(struct mars_job256 *job, const uint32_t *in, uint32_t *out,
		     const struct jqtest_ro *ro, uint32_t add)
{
	struct jqtest_params *params;
	uint32_t bytes = JQTEST_WORDS * sizeof(uint32_t);

	memset(job, 0, sizeof(*job));
	job->header.program_ea = program;
	job->header.size = sizeof(*job);
	job->header.dma_ea_high = (uint32_t)(mars_ptr_to_ea(in) >> 32);
	job->header.num_in = 1;
	job->header.num_ro = 1;
	job->header.in_size = bytes;
	job->header.out_size = bytes;

	mars_job_dma_set(&MARS_JOB_DMA(job)[0], bytes, mars_ptr_to_ea(in));
	mars_job_dma_set(&MARS_JOB_DMA(job)[1], sizeof(*ro), mars_ptr_to_ea(ro));

	params = MARS_JOB_USER_DATA(job);
	params->out_ea = mars_ptr_to_ea(out);
	params->add = add;
}

/* out of job j must be in * scale + add + j */
static void verify(const char *what, const uint32_t *in, const uint32_t *out, uint32_t jobs,
		   uint32_t scale, uint32_t add)
{
	uint32_t j, i, bad = 0;

	for (j = 0; j < jobs; j++) {
		for (i = 0; i < JQTEST_WORDS; i++) {
			uint32_t k = j * JQTEST_WORDS + i;
			uint32_t want = in[k] * scale + add + j;

			if (out[k] != want) {
				if (!bad)
					printf("  FAIL %s: job %u word %u is 0x%08x, not 0x%08x%s\n",
					       what, j, i, out[k], want,
					       out[k] == JQTEST_NOT_FRESH ?
					       " (bss or data not fresh)" : "");
				bad++;
			}
		}
	}

	if (bad) {
		printf("  FAIL %s: %u words wrong\n", what, bad);
		failures++;
	} else
		printf("  ok   %s\n", what);
}

static void fill(uint32_t *words, uint32_t jobs, uint32_t base)
{
	uint32_t k;

	for (k = 0; k < jobs * JQTEST_WORDS; k++)
		words[k] = base + k;
}

/* jobs on every SPU of the context, waited for by a fence */
static void test_fan_out(const struct mars_jq_id *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	struct mars_job256 *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 1);
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 3;

	CHECK(mars_jq_fence_create(&fence));
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, 10 + j);
		CHECK(mars_jq_submit(jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}
	CHECK(mars_jq_fence_wait(fence));
	CHECK(mars_jq_fence_try_wait(fence));

	verify("fan out", in, out, NUM_JOBS, 3, 10);

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/*
 * Stage 2 reads what stage 1 wrote, ordered by a barrier on group 1 only; jobs of group 2 run
 * meanwhile without waiting for it.
 */
static void test_barrier(const struct mars_jq_id *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *mid = words_alloc(NUM_JOBS);
	uint32_t *out = words_alloc(NUM_JOBS), *other = words_alloc(NUM_JOBS);
	struct mars_job256 *stage1 = jobs_alloc(NUM_JOBS), *stage2 = jobs_alloc(NUM_JOBS);
	struct mars_job256 *group2 = jobs_alloc(NUM_JOBS);
	struct jqtest_ro *ro1 = ro, *ro2 = ro + 1;	/* two entries of its own */
	uint64_t fence;

	fill(in, NUM_JOBS, 100);
	memset(mid, 0xff, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	memset(other, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro1->scale = 2;
	ro2->scale = 5;

	CHECK(mars_jq_fence_create(&fence));

	/* stage 1, group 1: mid = in * 2 + j */
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&stage1[j], in + j * JQTEST_WORDS, mid + j * JQTEST_WORDS, ro1, j);
		CHECK(mars_jq_submit(jq, (struct mars_job *)&stage1[j], 1, fence, 0));
	}

	CHECK(mars_jq_barrier(jq, 1 << 1, 0));

	/* stage 2, group 1, and group 2 mixed in: none of group 2 waits for the barrier */
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&stage2[j], mid + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro2, j);
		CHECK(mars_jq_submit(jq, (struct mars_job *)&stage2[j], 1, fence, 0));

		job_init(&group2[j], in + j * JQTEST_WORDS, other + j * JQTEST_WORDS, ro2, j);
		CHECK(mars_jq_submit(jq, (struct mars_job *)&group2[j], 2, fence, 0));
	}

	CHECK(mars_jq_fence_wait(fence));

	verify("barrier stage 1", in, mid, NUM_JOBS, 2, 0);
	verify("barrier stage 2", mid, out, NUM_JOBS, 5, 0);
	verify("barrier other group", in, other, NUM_JOBS, 5, 0);

	mars_jq_fence_destroy(fence);
	free(group2);
	free(stage2);
	free(stage1);
	free(other);
	free(out);
	free(mid);
	free(in);
}

/* a 16-command queue on one SPU: TRY fails while it is full, a blocking submit waits for room */
static void test_full(struct jqtest_ro *ro)
{
	struct mars_jq_params params = { 16, 1, 0, 0, MARS_JQ_FLAG_NONE };
	struct mars_jq_id jq;
	uint32_t j, busy = 0, *in = words_alloc(NUM_JOBS * 4), *out = words_alloc(NUM_JOBS * 4);
	struct mars_job256 *jobs = jobs_alloc(NUM_JOBS * 4);
	uint64_t fence;

	fill(in, NUM_JOBS * 4, 7);
	memset(out, 0, NUM_JOBS * 4 * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 9;

	CHECK(mars_jq_create(mars, &jq, "full", &params));
	CHECK(mars_jq_fence_create(&fence));

	for (j = 0; j < NUM_JOBS * 4; j++) {
		int ret;

		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		ret = mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, MARS_JQ_SUBMIT_TRY);
		if (ret == MARS_ERROR_BUSY) {
			busy++;
			ret = mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0);
		}
		CHECK(ret);
	}
	CHECK(mars_jq_fence_wait(fence));
	CHECK(mars_jq_destroy(&jq));

	printf("  ..   full queue: %u of %u submits found it full\n", busy, NUM_JOBS * 4);
	verify("full queue", in, out, NUM_JOBS * 4, 9, 0);

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/* read-only data changed in main memory reaches the jobs after an invalidation */
static void test_invalidate(const struct mars_jq_id *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	struct mars_job256 *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 3);
	CHECK(mars_jq_fence_create(&fence));

	ro->scale = 4;
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}
	CHECK(mars_jq_fence_wait(fence));
	verify("before invalidate", in, out, NUM_JOBS, 4, 0);

	ro->scale = 6;
	CHECK(mars_jq_invalidate(jq, 0));
	for (j = 0; j < NUM_JOBS; j++)
		CHECK(mars_jq_submit(jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	CHECK(mars_jq_fence_wait(fence));
	verify("after invalidate", in, out, NUM_JOBS, 6, 0);

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(out);
	free(in);
}

static void expect(const char *what, int ret, int want)
{
	if (ret == want)
		printf("  ok   %s\n", what);
	else {
		printf("  FAIL %s: returned %d, not %d\n", what, ret, want);
		failures++;
	}
}

/* what submit refuses */
static void test_refused(const struct mars_jq_id *jq, struct jqtest_ro *ro)
{
	uint32_t *words = words_alloc(1);
	struct mars_job256 *job = jobs_alloc(1);

	job_init(job, words, words, ro, 0);
	job->header.scratch_size = 0x3c000;
	expect("refuses a job too large for LS",
	       mars_jq_submit(jq, (struct mars_job *)job, 0, 0, 0), MARS_ERROR_LIMIT);

	job_init(job, words, words, ro, 0);
	MARS_JOB_DMA(job)[0].size = 20;
	expect("refuses an input not a multiple of 16",
	       mars_jq_submit(jq, (struct mars_job *)job, 0, 0, 0), MARS_ERROR_FORMAT);

	job_init(job, words, words, ro, 0);
	expect("refuses group 16",
	       mars_jq_submit(jq, (struct mars_job *)job, 16, 0, 0), MARS_ERROR_PARAMS);

	free(job);
	free(words);
}

int main(int argc, char *argv[])
{
	struct mars_jq_id jq;
	/*
	 * Modules keep read-only data loaded by address until mars_jq_invalidate(), so each test
	 * has entries of its own, and only test_invalidate changes one it used before.
	 */
	struct jqtest_ro *ro = memalign(128, 8 * sizeof(struct jqtest_ro));
	int ret;

	printf("MARS job queue sample start\n");

	sysSpuInitialize(6, 0);

	ret = mars_context_create(&mars, 6, 200, 100);
	if (ret != MARS_SUCCESS) {
		printf("FAIL mars_context_create returned %d\n", ret);
		return 1;
	}

	ret = mars_job_program_create(job_bin, &program);
	if (ret != MARS_SUCCESS) {
		printf("FAIL mars_job_program_create returned %d\n", ret);
		return 1;
	}

	ret = mars_jq_create(mars, &jq, "sample", NULL);
	if (ret != MARS_SUCCESS) {
		printf("FAIL mars_jq_create returned %d\n", ret);
		return 1;
	}

	test_fan_out(&jq, &ro[0]);
	test_barrier(&jq, &ro[1]);
	test_invalidate(&jq, &ro[3]);
	test_refused(&jq, &ro[4]);

	ret = mars_jq_destroy(&jq);
	expect("destroy", ret, MARS_SUCCESS);

	test_full(&ro[5]);

	mars_job_program_destroy(program);
	mars_context_destroy(mars);
	free(ro);

	printf("MARS job queue sample %s\n", failures ? "FAILED" : "PASSED");

	return failures ? 1 : 0;
}
