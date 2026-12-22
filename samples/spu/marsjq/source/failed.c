#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <mars/base.h>
#include <mars/context.h>
#include <mars/error.h>
#include <mars/jq.h>

#include "jqtest.h"
#include "sample.h"
#include "job_bin.h"

/*
 * Jobs that fail: what their fences count, and the first error they keep. A job fails by
 * marsJobFail(), and with MARS_ERROR_LIMIT when the module cannot fit it and does not run it.
 */
#define ORDER_JOBS			64
#define SPREAD_JOBS			300
#define HOLD_LINE_WORDS		32

/* where a program keeps its bss size: struct mars_job_program, internal to the library */
#define PROGRAM_BSS_WORD	4

static void set_fail(struct jqtest_job *job, uint32_t arg)
{
	struct jqtest_params *params = MARS_JOB_USER_DATA(job);

	params->copy = JQTEST_FAIL;
	params->arg = arg;
}

static void expect_failed(const char *what, uint64_t fence, uint32_t count, int32_t error)
{
	uint32_t got_count;
	int32_t got_error;
	int ret = marsJqFenceFailed(fence, &got_count, &got_error);

	if (ret != MARS_SUCCESS || got_count != count || got_error != error) {
		printf("  FAIL %s: %u failed with %d (%d), not %u with %d\n", what, got_count,
		       got_error, ret, count, error);
		failures++;
	} else
		printf("  ok   %s\n", what);
}

/*
 * On one SPU jobs finish in order: of 64, every eighth from job 3 fails with 100 + its number,
 * every eighth from job 5 sets an error and takes it back. 16 jobs after them on a fence of their
 * own find no error left by the ones before.
 */
static void test_failed_order(struct jqtest_ro *ro)
{
	marsJqParams params = { .num_spus = 1, .jobs_per_take = MARS_JQ_JOBS_PER_TAKE_MAX };
	uint32_t *in = words_alloc(ORDER_JOBS + 16), *out = words_alloc(ORDER_JOBS + 16);
	struct jqtest_job *jobs = jobs_alloc(ORDER_JOBS + 16);
	marsJqId jq;
	uint64_t fence, after;
	uint32_t j;

	fill(in, ORDER_JOBS + 16, 179);
	ro->scale = 181;
	memset(out, 0, (ORDER_JOBS + 16) * JQTEST_WORDS * sizeof(uint32_t));

	CHECK(marsJqCreate(mars, &jq, "failed in order", &params));
	CHECK(marsJqFenceCreate(&fence));
	CHECK(marsJqFenceCreate(&after));

	for (j = 0; j < ORDER_JOBS + 16; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		if (j < ORDER_JOBS && j % 8 == 3)
			set_fail(&jobs[j], 100 + j);
		if (j < ORDER_JOBS && j % 8 == 5)
			set_fail(&jobs[j], 0);
	}
	for (j = 0; j < ORDER_JOBS + 16; j++)
		CHECK(marsJqSubmit(&jq, (marsJob *)&jobs[j], 0,
				   j < ORDER_JOBS ? fence : after, 0));

	CHECK(marsJqFenceWait(fence));
	CHECK(marsJqFenceWait(after));
	expect_failed("a fence counts the jobs that failed, and keeps the first error", fence,
		      ORDER_JOBS / 8, 103);
	expect_failed("jobs after failed ones on a fence of their own do not fail", after, 0, 0);
	verify("jobs that failed computed all the same", in, out, ORDER_JOBS + 16, 181, 0);

	CHECK(marsJqDestroy(&jq));
	marsJqFenceDestroy(after);
	marsJqFenceDestroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/* on every SPU: every third of 300 jobs fails, with 1000 + its number */
static void test_failed_spread(struct jqtest_ro *ro)
{
	uint32_t *in = words_alloc(SPREAD_JOBS), *out = words_alloc(SPREAD_JOBS);
	struct jqtest_job *jobs = jobs_alloc(SPREAD_JOBS);
	marsJqId jq;
	uint32_t j, count;
	int32_t error;
	uint64_t fence;

	fill(in, SPREAD_JOBS, 191);
	ro->scale = 193;
	memset(out, 0, SPREAD_JOBS * JQTEST_WORDS * sizeof(uint32_t));

	CHECK(marsJqCreate(mars, &jq, "failed spread", NULL));
	CHECK(marsJqFenceCreate(&fence));
	for (j = 0; j < SPREAD_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		if (j % 3 == 0)
			set_fail(&jobs[j], 1000 + j);
		CHECK(marsJqSubmit(&jq, (marsJob *)&jobs[j], 0, fence, 0));
	}
	CHECK(marsJqFenceWait(fence));

	CHECK(marsJqFenceFailed(fence, &count, &error));
	if (count != SPREAD_JOBS / 3 || error < 1000 || error >= 1000 + SPREAD_JOBS ||
	    (error - 1000) % 3) {
		printf("  FAIL jobs failing on every SPU: %u failed with %d, not %u with one of "
		       "theirs\n", count, error, SPREAD_JOBS / 3);
		failures++;
	} else
		printf("  ok   jobs failing on every SPU: %u counted, first error %d\n", count,
		       error);
	verify("jobs on every SPU, some failed", in, out, SPREAD_JOBS, 193, 0);

	CHECK(marsJqDestroy(&jq));
	marsJqFenceDestroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/*
 * A job whose program grew past its LS after it was submitted, behind a hold: the module does
 * not run it, and it fails with MARS_ERROR_LIMIT. The job after it runs.
 */
static void test_failed_unrun(struct jqtest_ro *ro)
{
	marsJqParams params = { .num_spus = 1 };
	uint32_t *in = words_alloc(3), *out = words_alloc(3);
	uint32_t *line = memalign(128, HOLD_LINE_WORDS * sizeof(uint32_t));
	struct jqtest_job *jobs = jobs_alloc(3);
	uint32_t *bss, bss_was;
	marsJqId jq;
	uint64_t fence, grown;

	fill(in, 3, 197);
	ro->scale = 199;
	memset(out, 0, 3 * JQTEST_WORDS * sizeof(uint32_t));
	memset(line, 0, HOLD_LINE_WORDS * sizeof(uint32_t));

	CHECK(marsJobProgramCreate(job_bin, job_bin_size, &grown));
	CHECK(marsJqCreate(mars, &jq, "failed unrun", &params));
	CHECK(marsJqFenceCreate(&fence));

	hold_init(&jobs[0], in, line, ro);
	CHECK(marsJqSubmit(&jq, (marsJob *)&jobs[0], 0, 0, 0));
	if (!hold_wait_started(line)) {
		printf("  FAIL a job not run: the hold did not start\n");
		failures++;
		return;
	}

	job_init(&jobs[1], in + JQTEST_WORDS, out + JQTEST_WORDS, ro, 1);
	jobs[1].header.program_ea = grown;
	job_init(&jobs[2], in + 2 * JQTEST_WORDS, out + 2 * JQTEST_WORDS, ro, 2);
	CHECK(marsJqSubmit(&jq, (marsJob *)&jobs[1], 0, fence, 0));
	CHECK(marsJqSubmit(&jq, (marsJob *)&jobs[2], 0, fence, 0));

	bss = (uint32_t *)marsEaToPtr(grown) + PROGRAM_BSS_WORD;
	bss_was = *bss;
	*bss = MARS_JOB_LS_MAX;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	hold_release(line);

	if (marsJqFenceWaitTimeout(fence, 2000000) != MARS_SUCCESS) {
		printf("  FAIL a job not run: jobs did not finish in 2 s\n");
		failures++;
	} else {
		expect_failed("a job the module cannot fit fails unrun, with MARS_ERROR_LIMIT",
			      fence, 1, MARS_ERROR_LIMIT);
		if (out[JQTEST_WORDS] != 0) {
			printf("  FAIL a job not run wrote its output\n");
			failures++;
		}
		verify("the job after one not run", in + 2 * JQTEST_WORDS,
		       out + 2 * JQTEST_WORDS, 1, 199, 2);
	}
	*bss = bss_was;

	CHECK(marsJqDestroy(&jq));
	marsJqFenceDestroy(fence);
	marsJobProgramDestroy(grown);
	free(jobs);
	free(line);
	free(out);
	free(in);
}

static void test_failed_refused(void)
{
	uint32_t count;
	int32_t error;
	uint64_t fence;

	CHECK(marsJqFenceCreate(&fence));
	expect("marsJqFenceFailed refuses no fence", marsJqFenceFailed(0, &count, &error),
	       MARS_ERROR_NULL);
	expect("marsJqFenceFailed refuses a fence not aligned",
	       marsJqFenceFailed(fence + 8, &count, &error), MARS_ERROR_ALIGN);
	expect("marsJqFenceFailed refuses no count", marsJqFenceFailed(fence, 0, &error),
	       MARS_ERROR_NULL);
	expect("marsJqFenceFailed takes no error", marsJqFenceFailed(fence, &count, 0),
	       MARS_SUCCESS);
	marsJqFenceDestroy(fence);
}

void test_failed(void)
{
	/* modules keep read-only data by address: each test has an entry of its own */
	struct jqtest_ro *ro = memalign(128, 3 * sizeof(struct jqtest_ro));

	test_failed_order(&ro[0]);
	test_failed_spread(&ro[1]);
	test_failed_unrun(&ro[2]);
	test_failed_refused();
	free(ro);
}
