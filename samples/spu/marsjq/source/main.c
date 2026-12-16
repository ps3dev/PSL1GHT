#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <sys/spu.h>
#include <lv2/systime.h>

#include <mars/context.h>
#include <mars/jq.h>

#include "jqtest.h"
#include "job_bin.h"

#define NUM_JOBS		64

static struct mars_context *mars;
static uint64_t program, program2;	/* the same job, made twice: two programs to a module */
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

static void job_init_words(struct mars_job256 *job, const uint32_t *in, uint32_t *out,
			   const struct jqtest_ro *ro, uint32_t add, uint32_t words)
{
	struct jqtest_params *params;
	uint32_t bytes = words * sizeof(uint32_t);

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
	params->passes = 1;
}

static void job_init(struct mars_job256 *job, const uint32_t *in, uint32_t *out,
		     const struct jqtest_ro *ro, uint32_t add)
{
	job_init_words(job, in, out, ro, add, JQTEST_WORDS);
}

/* out of job j must be in * scale + add + j, done passes times over its own result */
static void verify_passes(const char *what, const uint32_t *in, const uint32_t *out,
			  uint32_t jobs, uint32_t scale, uint32_t add, uint32_t words, uint32_t passes)
{
	uint32_t j, i, p, bad = 0;

	for (j = 0; j < jobs; j++) {
		for (i = 0; i < words; i++) {
			uint32_t k = j * words + i;
			uint32_t want = in[k];

			for (p = 0; p < passes; p++)
				want = want * scale + add + j;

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

static void verify_words(const char *what, const uint32_t *in, const uint32_t *out, uint32_t jobs,
			 uint32_t scale, uint32_t add, uint32_t words)
{
	verify_passes(what, in, out, jobs, scale, add, words, 1);
}

static void verify(const char *what, const uint32_t *in, const uint32_t *out, uint32_t jobs,
		   uint32_t scale, uint32_t add)
{
	verify_words(what, in, out, jobs, scale, add, JQTEST_WORDS);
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

/* jobs of two programs in turn: no job runs the program of the job before, nothing is prefetched */
static void test_programs(const struct mars_jq_id *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	struct mars_job256 *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 11);
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 13;

	CHECK(mars_jq_fence_create(&fence));
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		if (j & 1)
			jobs[j].header.program_ea = program2;
		CHECK(mars_jq_submit(jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}
	CHECK(mars_jq_fence_wait(fence));
	verify("two programs in turn", in, out, NUM_JOBS, 13, 0);

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/* LS the sample's job program takes, image and bss: the tests that fill LS leave this for it */
#define PROGRAM_LS_MAX	0x800

/*
 * Jobs whose scratch leaves LS for one slot of in and out buffers, not two: they load one after
 * another. The margin holds the program's image and bss, but not that and a second slot of 2 KB.
 */
static void test_one_slot(const struct mars_jq_id *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	uint32_t slot = 2 * JQTEST_WORDS * sizeof(uint32_t), margin = PROGRAM_LS_MAX;
	struct mars_job256 *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 17);
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 19;

	CHECK(mars_jq_fence_create(&fence));
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		jobs[j].header.scratch_size = 0x40000 - MARS_JOB_BASE_ADDR -
			MARS_JOB_STACK_SIZE_DEFAULT - 128 - slot - margin;
		CHECK(mars_jq_submit(jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}
	CHECK(mars_jq_fence_wait(fence));
	verify("room for one slot only", in, out, NUM_JOBS, 19, 0);

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/*
 * The same stream of jobs on one SPU, with and without prefetch: 16 KB in and 16 KB out each.
 * A job first holds the SPU until every job is queued, so the time is the SPU's alone, not the
 * submitting thread's. Jobs that compute show what the loads cost beside the work; jobs that
 * only copy show what they cost on their own.
 */
#define SPEED_JOBS		64
#define SPEED_ROUNDS	16
#define SPEED_WORDS		4096

static void test_speed(struct jqtest_ro *ro)
{
	static const struct {
		const char *name;
		uint8_t flags;
		uint32_t copy;
	} runs[] = {
		{ "compute, prefetch", MARS_JQ_FLAG_NONE, 0 },
		{ "compute, no prefetch", MARS_JQ_FLAG_NO_PREFETCH, 0 },
		{ "copy, prefetch", MARS_JQ_FLAG_NONE, 1 },
		{ "copy, no prefetch", MARS_JQ_FLAG_NO_PREFETCH, 1 },
	};
	uint32_t bytes = SPEED_JOBS * SPEED_WORDS * sizeof(uint32_t);
	uint32_t r, j, k, *in = memalign(128, bytes), *out = memalign(128, bytes);
	struct mars_job256 *jobs = jobs_alloc(SPEED_JOBS), *hold = jobs_alloc(1);
	uint32_t *release = memalign(128, 128);
	uint64_t fence;

	for (j = 0; j < SPEED_JOBS * SPEED_WORDS; j++)
		in[j] = 23 + j;
	ro->scale = 29;

	CHECK(mars_jq_fence_create(&fence));
	for (k = 0; k < sizeof(runs) / sizeof(runs[0]); k++) {
		struct mars_jq_params params = { 2 * SPEED_JOBS * SPEED_ROUNDS, 1, 0, 0,
						 runs[k].flags };
		struct mars_jq_id jq;
		s64 start, t;
		char what[64];

		for (j = 0; j < SPEED_JOBS; j++) {
			job_init_words(&jobs[j], in + j * SPEED_WORDS, out + j * SPEED_WORDS, ro, j,
				       SPEED_WORDS);
			((struct jqtest_params *)MARS_JOB_USER_DATA(&jobs[j]))->copy = runs[k].copy;
		}

		job_init_words(hold, in, release, ro, 0, SPEED_WORDS);
		((struct jqtest_params *)MARS_JOB_USER_DATA(hold))->copy = JQTEST_HOLD;
		memset(release, 0, 128);

		memset(out, 0, bytes);
		CHECK(mars_jq_create(mars, &jq, "speed", &params));

		CHECK(mars_jq_submit(&jq, (struct mars_job *)hold, 0, 0, 0));
		for (r = 0; r < SPEED_ROUNDS; r++) {
			for (j = 0; j < SPEED_JOBS; j++)
				CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
		}

		start = sysGetSystemTime();
		__atomic_store_n(&release[0], 1, __ATOMIC_SEQ_CST);
		CHECK(mars_jq_fence_wait(fence));
		t = sysGetSystemTime() - start;
		printf("  ..   %s: %u jobs of 16 KB on 1 SPU in %lld us, %lld.%02lld us a job\n",
		       runs[k].name, SPEED_JOBS * SPEED_ROUNDS, (long long)t,
		       (long long)(t / (SPEED_JOBS * SPEED_ROUNDS)),
		       (long long)(t * 100 / (SPEED_JOBS * SPEED_ROUNDS) % 100));

		CHECK(mars_jq_destroy(&jq));
		snprintf(what, sizeof(what), "jobs of %s", runs[k].name);
		if (!runs[k].copy)
			verify_words(what, in, out, SPEED_JOBS, 29, 0, SPEED_WORDS);
		else if (memcmp(in, out, bytes)) {
			printf("  FAIL %s: output is not the input\n", what);
			failures++;
		} else
			printf("  ok   %s\n", what);
	}

	mars_jq_fence_destroy(fence);
	free(release);
	free(hold);
	free(jobs);
	free(out);
	free(in);
}

/*
 * Every 8th job of a stream on one SPU runs exclusive: it fills the LS it is given and runs DMA on
 * every tag a job may use, between jobs that are prefetched and whose output goes out while the
 * next runs. Those jobs come out right only if none of that was theirs.
 */
static void test_exclusive(struct jqtest_ro *ro)
{
	struct mars_jq_params params = { 0, 1, 0, 0, MARS_JQ_FLAG_NONE };
	struct mars_jq_id jq;
	uint32_t j, i, bad = 0, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	uint32_t slot = 2 * JQTEST_WORDS * sizeof(uint32_t);
	/* LS for a job, less the program, a slot, the stack and ro */
	uint32_t free_min = 0x40000 - MARS_JOB_BASE_ADDR - PROGRAM_LS_MAX - slot -
			    MARS_JOB_STACK_SIZE_DEFAULT - 128;
	struct mars_job256 *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 31);
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 37;

	CHECK(mars_jq_create(mars, &jq, "exclusive", &params));
	CHECK(mars_jq_fence_create(&fence));
	for (j = 0; j < NUM_JOBS; j++) {
		int exclusive = (j & 7) == 7;

		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		if (exclusive)
			((struct jqtest_params *)MARS_JOB_USER_DATA(&jobs[j]))->copy = JQTEST_FILL;
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence,
				     exclusive ? MARS_JQ_SUBMIT_EXCLUSIVE : 0));
	}
	CHECK(mars_jq_fence_wait(fence));
	CHECK(mars_jq_destroy(&jq));

	for (j = 0; j < NUM_JOBS; j++) {
		const uint32_t *o = out + j * JQTEST_WORDS;

		if ((j & 7) == 7) {
			const struct jqtest_fill *f = (const struct jqtest_fill *)o;

			if (f->ok != JQTEST_FILL_OK || f->free_size < free_min) {
				if (!bad)
					printf("  FAIL exclusive: job %u: ok 0x%08x, %u bytes free, "
					       "not at least %u\n", j, f->ok, f->free_size, free_min);
				bad++;
			}
			continue;
		}
		for (i = 0; i < JQTEST_WORDS; i++) {
			uint32_t k = j * JQTEST_WORDS + i;

			if (o[i] != in[k] * 37 + j) {
				if (!bad)
					printf("  FAIL exclusive: job %u word %u is 0x%08x, not 0x%08x\n",
					       j, i, o[i], in[k] * 37 + j);
				bad++;
				break;
			}
		}
	}
	if (bad) {
		printf("  FAIL exclusive: %u jobs wrong\n", bad);
		failures++;
	} else
		printf("  ok   exclusive jobs among prefetched ones\n");

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/*
 * Two queues on the same SPUs. The jobs of queue A wait at a barrier behind a job that holds its
 * SPU until the host lets go, on every SPU queue A has; queue B's jobs must run meanwhile, on the
 * SPUs A's waiting modules left. Then the host lets go, and A's jobs run.
 */
static void test_shared(struct jqtest_ro *ro)
{
	struct mars_jq_params params_b = { 0, 1, 0, 0, MARS_JQ_FLAG_NONE };
	struct mars_jq_id a, b;
	uint32_t j, bytes = NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t);
	uint32_t *in = words_alloc(NUM_JOBS), *out_a = words_alloc(NUM_JOBS);
	uint32_t *out_b = words_alloc(NUM_JOBS), *release = memalign(128, 128);
	struct mars_job256 *jobs_a = jobs_alloc(NUM_JOBS), *jobs_b = jobs_alloc(NUM_JOBS);
	struct mars_job256 *hold = jobs_alloc(1);
	uint64_t fence_a, fence_b;
	s64 start;
	int ran;

	fill(in, NUM_JOBS, 41);
	memset(out_a, 0, bytes);
	memset(out_b, 0, bytes);
	memset(release, 0, 128);
	ro->scale = 43;

	CHECK(mars_jq_create(mars, &a, "shared a", NULL));
	CHECK(mars_jq_create(mars, &b, "shared b", &params_b));
	CHECK(mars_jq_fence_create(&fence_a));
	CHECK(mars_jq_fence_create(&fence_b));

	job_init(hold, in, release, ro, 0);
	((struct jqtest_params *)MARS_JOB_USER_DATA(hold))->copy = JQTEST_HOLD;
	CHECK(mars_jq_submit(&a, (struct mars_job *)hold, 1, fence_a, 0));
	CHECK(mars_jq_barrier(&a, 1 << 1, 0));
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs_a[j], in + j * JQTEST_WORDS, out_a + j * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(&a, (struct mars_job *)&jobs_a[j], 1, fence_a, 0));
	}

	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs_b[j], in + j * JQTEST_WORDS, out_b + j * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(&b, (struct mars_job *)&jobs_b[j], 0, fence_b, 0));
	}

	/* 2 s for queue B, then queue A is let go either way */
	start = sysGetSystemTime();
	while (!(ran = mars_jq_fence_try_wait(fence_b) == MARS_SUCCESS) &&
	       sysGetSystemTime() - start < 2000000)
		;
	__atomic_store_n(&release[0], 1, __ATOMIC_SEQ_CST);

	CHECK(mars_jq_fence_wait(fence_a));
	CHECK(mars_jq_fence_wait(fence_b));
	CHECK(mars_jq_destroy(&b));
	CHECK(mars_jq_destroy(&a));

	if (ran)
		printf("  ok   queue B ran while queue A waited at a barrier\n");
	else {
		printf("  FAIL queue B did not run while queue A waited at a barrier\n");
		failures++;
	}
	verify("queue A after its barrier", in, out_a, NUM_JOBS, 43, 0);
	verify("queue B", in, out_b, NUM_JOBS, 43, 0);

	mars_jq_fence_destroy(fence_b);
	mars_jq_fence_destroy(fence_a);
	free(hold);
	free(jobs_b);
	free(jobs_a);
	free(release);
	free(out_b);
	free(out_a);
	free(in);
}

/*
 * How evenly bursts of long jobs spread over the SPUs: 1, 6 and 12 jobs of 16 KB at once on every
 * SPU, on a queue that takes jobs ahead and on one that does not. Spread evenly, 6 jobs take about
 * as long as 1, and 12 as long as 2.
 */
#define SPREAD_RUNS		10
#define SPREAD_PASSES	12		/* a job of some 60 us: long beside the time to start it */

static void test_spread(struct jqtest_ro *ro)
{
	static const struct {
		const char *name;
		uint8_t max_jobs;
		uint8_t flags;
	} queues[] = {
		{ "2 per take, taking ahead", 2, MARS_JQ_FLAG_NONE },
		{ "2 per take, not taking ahead", 2, MARS_JQ_FLAG_NO_PREFETCH },
		{ "1 per take, taking ahead", 1, MARS_JQ_FLAG_NONE },
		{ "1 per take, not taking ahead", 1, MARS_JQ_FLAG_NO_PREFETCH },
	};
	static const uint32_t bursts[] = { 1, 6, 12 };
	uint32_t bytes = 12 * SPEED_WORDS * sizeof(uint32_t);
	uint32_t q, k, r, j, *in = memalign(128, bytes), *out = memalign(128, bytes);
	struct mars_job256 *jobs = jobs_alloc(12);
	uint64_t fence;

	for (j = 0; j < 12 * SPEED_WORDS; j++)
		in[j] = 47 + j;
	ro->scale = 53;
	for (j = 0; j < 12; j++) {
		job_init_words(&jobs[j], in + j * SPEED_WORDS, out + j * SPEED_WORDS, ro, j,
			       SPEED_WORDS);
		((struct jqtest_params *)MARS_JOB_USER_DATA(&jobs[j]))->passes = SPREAD_PASSES;
	}

	CHECK(mars_jq_fence_create(&fence));
	for (q = 0; q < sizeof(queues) / sizeof(queues[0]); q++) {
		struct mars_jq_params params = { 0, 0, 0, queues[q].max_jobs, queues[q].flags };
		struct mars_jq_id jq;
		s64 best[3];

		CHECK(mars_jq_create(mars, &jq, "spread", &params));
		for (k = 0; k < 3; k++) {
			best[k] = 0;
			for (r = 0; r < SPREAD_RUNS; r++) {
				s64 start = sysGetSystemTime(), t;

				for (j = 0; j < bursts[k]; j++)
					CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
				CHECK(mars_jq_fence_wait(fence));
				t = sysGetSystemTime() - start;
				if (!r || t < best[k])
					best[k] = t;
			}
		}
		CHECK(mars_jq_destroy(&jq));

		printf("  ..   %s: 1 job %lld us, 6 jobs %lld us, 12 jobs %lld us\n",
		       queues[q].name, (long long)best[0], (long long)best[1], (long long)best[2]);
	}
	verify_passes("spread jobs", in, out, 12, 53, 0, SPEED_WORDS, SPREAD_PASSES);

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(out);
	free(in);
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

	/* refused on its size alone, before anything past the 256 bytes is read */
	job_init(job, words, words, ro, 0);
	job->header.size = MARS_JOB_SIZE_MAX + 16;
	expect("refuses a descriptor over MARS_JOB_SIZE_MAX",
	       mars_jq_submit(jq, (struct mars_job *)job, 0, 0, 0), MARS_ERROR_FORMAT);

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
	struct jqtest_ro *ro = memalign(128, 12 * sizeof(struct jqtest_ro));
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
	ret = mars_job_program_create(job_bin, &program2);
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
	test_programs(&jq, &ro[6]);
	test_one_slot(&jq, &ro[7]);
	test_refused(&jq, &ro[4]);

	ret = mars_jq_destroy(&jq);
	expect("destroy", ret, MARS_SUCCESS);

	test_full(&ro[5]);
	test_exclusive(&ro[9]);
	test_shared(&ro[10]);
	test_speed(&ro[8]);
	test_spread(&ro[11]);

	mars_job_program_destroy(program2);
	mars_job_program_destroy(program);
	mars_context_destroy(mars);
	free(ro);

	printf("MARS job queue sample %s\n", failures ? "FAILED" : "PASSED");

	return failures ? 1 : 0;
}
