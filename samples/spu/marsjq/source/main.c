#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <sys/spu.h>
#include <sys/thread.h>
#include <sys/systime.h>
#include <lv2/process.h>
#include <lv2/systime.h>
#include <mars/context.h>
#include <mars/jq.h>

#include "jqtest.h"
#include "sample.h"
#include "job_bin.h"

/* jobs on every SPU of the context, waited for by a fence */
static void test_fan_out(const marsJqId *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 1);
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 3;

	CHECK(marsJqFenceCreate(&fence));
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, 10 + j);
		CHECK(marsJqSubmit(jq, (marsJob *)&jobs[j], 0, fence, 0));
	}
	CHECK(marsJqFenceWait(fence));
	CHECK(marsJqFenceTryWait(fence));

	verify("fan out", in, out, NUM_JOBS, 3, 10);

	marsJqFenceDestroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/*
 * Stage 2 reads what stage 1 wrote, ordered by a barrier on group 1 only; jobs of group 2 run
 * meanwhile without waiting for it.
 */
static void test_barrier(const marsJqId *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *mid = words_alloc(NUM_JOBS);
	uint32_t *out = words_alloc(NUM_JOBS), *other = words_alloc(NUM_JOBS);
	struct jqtest_job *stage1 = jobs_alloc(NUM_JOBS), *stage2 = jobs_alloc(NUM_JOBS);
	struct jqtest_job *group2 = jobs_alloc(NUM_JOBS);
	struct jqtest_ro *ro1 = ro, *ro2 = ro + 1;	/* two entries of its own */
	uint64_t fence;

	fill(in, NUM_JOBS, 100);
	memset(mid, 0xff, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	memset(other, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro1->scale = 2;
	ro2->scale = 5;

	CHECK(marsJqFenceCreate(&fence));

	/* stage 1, group 1: mid = in * 2 + j */
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&stage1[j], in + j * JQTEST_WORDS, mid + j * JQTEST_WORDS, ro1, j);
		CHECK(marsJqSubmit(jq, (marsJob *)&stage1[j], 1, fence, 0));
	}

	CHECK(marsJqBarrier(jq, 1 << 1, 0));

	/* stage 2, group 1, and group 2 mixed in: none of group 2 waits for the barrier */
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&stage2[j], mid + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro2, j);
		CHECK(marsJqSubmit(jq, (marsJob *)&stage2[j], 1, fence, 0));

		job_init(&group2[j], in + j * JQTEST_WORDS, other + j * JQTEST_WORDS, ro2, j);
		CHECK(marsJqSubmit(jq, (marsJob *)&group2[j], 2, fence, 0));
	}

	CHECK(marsJqFenceWait(fence));

	verify("barrier stage 1", in, mid, NUM_JOBS, 2, 0);
	verify("barrier stage 2", mid, out, NUM_JOBS, 5, 0);
	verify("barrier other group", in, other, NUM_JOBS, 5, 0);

	marsJqFenceDestroy(fence);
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
	marsJqParams params = { 16, 1, 0, 0, MARS_JQ_FLAG_NONE };
	marsJqId jq;
	uint32_t j, busy = 0, *in = words_alloc(NUM_JOBS * 4), *out = words_alloc(NUM_JOBS * 4);
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS * 4);
	uint64_t fence;

	fill(in, NUM_JOBS * 4, 7);
	memset(out, 0, NUM_JOBS * 4 * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 9;

	CHECK(marsJqCreate(mars, &jq, "full", &params));
	CHECK(marsJqFenceCreate(&fence));

	for (j = 0; j < NUM_JOBS * 4; j++) {
		int ret;

		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		ret = marsJqSubmit(&jq, (marsJob *)&jobs[j], 0, fence, MARS_JQ_SUBMIT_TRY);
		if (ret == MARS_ERROR_BUSY) {
			busy++;
			ret = marsJqSubmit(&jq, (marsJob *)&jobs[j], 0, fence, 0);
		}
		CHECK(ret);
	}
	CHECK(marsJqFenceWait(fence));
	CHECK(marsJqDestroy(&jq));

	printf("  ..   full queue: %u of %u submits found it full\n", busy, NUM_JOBS * 4);
	verify("full queue", in, out, NUM_JOBS * 4, 9, 0);

	marsJqFenceDestroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/* read-only data changed in main memory reaches the jobs after an invalidation */
static void test_invalidate(const marsJqId *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 3);
	CHECK(marsJqFenceCreate(&fence));

	ro->scale = 4;
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		CHECK(marsJqSubmit(jq, (marsJob *)&jobs[j], 0, fence, 0));
	}
	CHECK(marsJqFenceWait(fence));
	verify("before invalidate", in, out, NUM_JOBS, 4, 0);

	ro->scale = 6;
	CHECK(marsJqInvalidate(jq, 0));
	for (j = 0; j < NUM_JOBS; j++)
		CHECK(marsJqSubmit(jq, (marsJob *)&jobs[j], 0, fence, 0));
	CHECK(marsJqFenceWait(fence));
	verify("after invalidate", in, out, NUM_JOBS, 6, 0);

	marsJqFenceDestroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/* jobs of two programs in turn: no job runs the program of the job before, nothing is prefetched */
static void test_programs(const marsJqId *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 11);
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 13;

	CHECK(marsJqFenceCreate(&fence));
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		if (j & 1)
			jobs[j].header.program_ea = program2;
		CHECK(marsJqSubmit(jq, (marsJob *)&jobs[j], 0, fence, 0));
	}
	CHECK(marsJqFenceWait(fence));
	verify("two programs in turn", in, out, NUM_JOBS, 13, 0);

	marsJqFenceDestroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/*
 * Jobs whose scratch leaves LS for one slot of in and out buffers, not two: they load one after
 * another. The margin holds the program's image and bss, but not that and a second slot of 2 KB.
 */
static void test_one_slot(const marsJqId *jq, struct jqtest_ro *ro)
{
	uint32_t j, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	uint32_t slot = 2 * JQTEST_WORDS * sizeof(uint32_t), margin = PROGRAM_LS_MAX;
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 17);
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 19;

	CHECK(marsJqFenceCreate(&fence));
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		jobs[j].header.scratch_size = MARS_JOB_LS_MAX -
			MARS_JOB_STACK_SIZE_DEFAULT - 128 - slot - margin;
		CHECK(marsJqSubmit(jq, (marsJob *)&jobs[j], 0, fence, 0));
	}
	CHECK(marsJqFenceWait(fence));
	verify("room for one slot only", in, out, NUM_JOBS, 19, 0);

	marsJqFenceDestroy(fence);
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
	struct jqtest_job *jobs = jobs_alloc(SPEED_JOBS), *hold = jobs_alloc(1);
	uint32_t *release = memalign(128, 128);
	uint64_t fence;

	for (j = 0; j < SPEED_JOBS * SPEED_WORDS; j++)
		in[j] = 23 + j;
	ro->scale = 29;

	CHECK(marsJqFenceCreate(&fence));
	for (k = 0; k < sizeof(runs) / sizeof(runs[0]); k++) {
		marsJqParams params = { 2 * SPEED_JOBS * SPEED_ROUNDS, 1, 0, 0,
						 runs[k].flags };
		marsJqId jq;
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
		CHECK(marsJqCreate(mars, &jq, "speed", &params));

		CHECK(marsJqSubmit(&jq, (marsJob *)hold, 0, 0, 0));
		for (r = 0; r < SPEED_ROUNDS; r++) {
			for (j = 0; j < SPEED_JOBS; j++)
				CHECK(marsJqSubmit(&jq, (marsJob *)&jobs[j], 0, fence, 0));
		}

		start = sysGetSystemTime();
		__atomic_store_n(&release[0], 1, __ATOMIC_SEQ_CST);
		CHECK(marsJqFenceWait(fence));
		t = sysGetSystemTime() - start;
		printf("  ..   %s: %u jobs of 16 KB on 1 SPU in %lld us, %lld.%02lld us a job\n",
		       runs[k].name, SPEED_JOBS * SPEED_ROUNDS, (long long)t,
		       (long long)(t / (SPEED_JOBS * SPEED_ROUNDS)),
		       (long long)(t * 100 / (SPEED_JOBS * SPEED_ROUNDS) % 100));

		CHECK(marsJqDestroy(&jq));
		snprintf(what, sizeof(what), "jobs of %s", runs[k].name);
		if (!runs[k].copy)
			verify_words(what, in, out, SPEED_JOBS, 29, 0, SPEED_WORDS);
		else if (memcmp(in, out, bytes)) {
			printf("  FAIL %s: output is not the input\n", what);
			failures++;
		} else
			printf("  ok   %s\n", what);
	}

	marsJqFenceDestroy(fence);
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
	marsJqParams params = { 0, 1, 0, 0, MARS_JQ_FLAG_NONE };
	marsJqId jq;
	uint32_t j, i, bad = 0, *in = words_alloc(NUM_JOBS), *out = words_alloc(NUM_JOBS);
	uint32_t slot = 2 * JQTEST_WORDS * sizeof(uint32_t);
	/* LS for a job, less the program, a slot, the stack and ro */
	uint32_t free_min = MARS_JOB_LS_MAX - PROGRAM_LS_MAX - slot -
			    MARS_JOB_STACK_SIZE_DEFAULT - 128;
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS);
	uint64_t fence;

	fill(in, NUM_JOBS, 31);
	memset(out, 0, NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t));
	ro->scale = 37;

	CHECK(marsJqCreate(mars, &jq, "exclusive", &params));
	CHECK(marsJqFenceCreate(&fence));
	for (j = 0; j < NUM_JOBS; j++) {
		int exclusive = (j & 7) == 7;

		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		if (exclusive)
			((struct jqtest_params *)MARS_JOB_USER_DATA(&jobs[j]))->copy = JQTEST_FILL;
		CHECK(marsJqSubmit(&jq, (marsJob *)&jobs[j], 0, fence,
				   exclusive ? MARS_JQ_SUBMIT_EXCLUSIVE : 0));
	}
	CHECK(marsJqFenceWait(fence));
	CHECK(marsJqDestroy(&jq));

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

	marsJqFenceDestroy(fence);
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
	marsJqParams params_b = { 0, 1, 0, 0, MARS_JQ_FLAG_NONE };
	marsJqId a, b;
	uint32_t j, bytes = NUM_JOBS * JQTEST_WORDS * sizeof(uint32_t);
	uint32_t *in = words_alloc(NUM_JOBS), *out_a = words_alloc(NUM_JOBS);
	uint32_t *out_b = words_alloc(NUM_JOBS), *release = memalign(128, 128);
	struct jqtest_job *jobs_a = jobs_alloc(NUM_JOBS), *jobs_b = jobs_alloc(NUM_JOBS);
	struct jqtest_job *hold = jobs_alloc(1);
	uint64_t fence_a, fence_b;
	s64 start;
	int ran;

	fill(in, NUM_JOBS, 41);
	memset(out_a, 0, bytes);
	memset(out_b, 0, bytes);
	memset(release, 0, 128);
	ro->scale = 43;

	CHECK(marsJqCreate(mars, &a, "shared a", NULL));
	CHECK(marsJqCreate(mars, &b, "shared b", &params_b));
	CHECK(marsJqFenceCreate(&fence_a));
	CHECK(marsJqFenceCreate(&fence_b));

	job_init(hold, in, release, ro, 0);
	((struct jqtest_params *)MARS_JOB_USER_DATA(hold))->copy = JQTEST_HOLD;
	CHECK(marsJqSubmit(&a, (marsJob *)hold, 1, fence_a, 0));
	CHECK(marsJqBarrier(&a, 1 << 1, 0));
	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs_a[j], in + j * JQTEST_WORDS, out_a + j * JQTEST_WORDS, ro, j);
		CHECK(marsJqSubmit(&a, (marsJob *)&jobs_a[j], 1, fence_a, 0));
	}

	for (j = 0; j < NUM_JOBS; j++) {
		job_init(&jobs_b[j], in + j * JQTEST_WORDS, out_b + j * JQTEST_WORDS, ro, j);
		CHECK(marsJqSubmit(&b, (marsJob *)&jobs_b[j], 0, fence_b, 0));
	}

	/* 2 s for queue B, then queue A is let go either way */
	start = sysGetSystemTime();
	while (!(ran = marsJqFenceTryWait(fence_b) == MARS_SUCCESS) &&
	       sysGetSystemTime() - start < 2000000)
		;
	__atomic_store_n(&release[0], 1, __ATOMIC_SEQ_CST);

	CHECK(marsJqFenceWait(fence_a));
	CHECK(marsJqFenceWait(fence_b));
	CHECK(marsJqDestroy(&b));
	CHECK(marsJqDestroy(&a));

	if (ran)
		printf("  ok   queue B ran while queue A waited at a barrier\n");
	else {
		printf("  FAIL queue B did not run while queue A waited at a barrier\n");
		failures++;
	}
	verify("queue A after its barrier", in, out_a, NUM_JOBS, 43, 0);
	verify("queue B", in, out_b, NUM_JOBS, 43, 0);

	marsJqFenceDestroy(fence_b);
	marsJqFenceDestroy(fence_a);
	free(hold);
	free(jobs_b);
	free(jobs_a);
	free(release);
	free(out_b);
	free(out_a);
	free(in);
}

/*
 * Jobs that wait at a barrier must not stay with the modules that left their SPUs there. Queue A
 * has jobs behind a job that holds its SPU, then a barrier and one more; once its other modules
 * left, jobs of queue B hold every other SPU, and one of B, of a higher priority, waits for the
 * last. Then A's first job is let go: the module that ran it must run all of A's jobs while B
 * still holds the rest.
 */
#define LEFT_SPUS		6
#define LEFT_LINE_WORDS	32		/* a 128-byte line of its own to each job that holds */

static void left_run(struct jqtest_ro *ro, uint32_t num_jobs)
{
	marsJqParams params_b = { 0, 0, 50, 1, MARS_JQ_FLAG_NO_PREFETCH };
	marsJqId a, b;
	uint32_t j, started, bytes = num_jobs * JQTEST_WORDS * sizeof(uint32_t);
	uint32_t *in = words_alloc(num_jobs), *mid = words_alloc(num_jobs);
	uint32_t *out = words_alloc(1);
	uint32_t *lines = memalign(128, (LEFT_SPUS + 1) * LEFT_LINE_WORDS * sizeof(uint32_t));
	uint32_t *line_a = lines + LEFT_SPUS * LEFT_LINE_WORDS;
	struct jqtest_job *jobs = jobs_alloc(num_jobs + 1), *holds = jobs_alloc(LEFT_SPUS + 1);
	uint64_t fence_a, fence_b;
	int ran;
	s64 start, t;

	fill(in, num_jobs, 59);
	memset(mid, 0, bytes);
	memset(out, 0, JQTEST_WORDS * sizeof(uint32_t));
	memset(lines, 0, (LEFT_SPUS + 1) * LEFT_LINE_WORDS * sizeof(uint32_t));
	ro->scale = 61;

	CHECK(marsJqCreate(mars, &a, "left a", NULL));
	CHECK(marsJqCreate(mars, &b, "left b", &params_b));
	CHECK(marsJqFenceCreate(&fence_a));
	CHECK(marsJqFenceCreate(&fence_b));

	hold_init(&holds[LEFT_SPUS], in, line_a, ro);
	CHECK(marsJqSubmit(&a, (marsJob *)&holds[LEFT_SPUS], 1, fence_a, 0));
	CHECK(marsJqBarrier(&a, 1 << 1, 0));
	for (j = 0; j < num_jobs; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, mid + j * JQTEST_WORDS, ro, j);
		CHECK(marsJqSubmit(&a, (marsJob *)&jobs[j], 1, fence_a, 0));
	}
	/* reads what the last of them wrote */
	CHECK(marsJqBarrier(&a, 1 << 1, 0));
	job_init(&jobs[num_jobs], mid + (num_jobs - 1) * JQTEST_WORDS, out, ro, 0);
	CHECK(marsJqSubmit(&a, (marsJob *)&jobs[num_jobs], 1, fence_a, 0));

	/* time for A's other modules to take the jobs and leave */
	if (!hold_wait_started(line_a))
		printf("  ..   the job that holds queue A did not start\n");
	start = sysGetSystemTime();
	while (sysGetSystemTime() - start < 5000)
		;

	for (j = 0; j < LEFT_SPUS; j++) {
		hold_init(&holds[j], in, lines + j * LEFT_LINE_WORDS, ro);
		CHECK(marsJqSubmit(&b, (marsJob *)&holds[j], 0, fence_b, 0));
	}
	start = sysGetSystemTime();
	do {
		for (j = 0, started = 0; j < LEFT_SPUS; j++)
			started += hold_started(lines + j * LEFT_LINE_WORDS);
	} while (started < LEFT_SPUS - 1 && sysGetSystemTime() - start < 1000000);

	/* 100 ms for jobs of a few us, then queue B is let go either way */
	start = sysGetSystemTime();
	hold_release(line_a);
	ran = marsJqFenceWaitTimeout(fence_a, 100000) == MARS_SUCCESS;
	t = sysGetSystemTime() - start;
	for (j = 0; j < LEFT_SPUS; j++)
		hold_release(lines + j * LEFT_LINE_WORDS);

	CHECK(marsJqFenceWait(fence_a));
	CHECK(marsJqFenceWait(fence_b));
	CHECK(marsJqDestroy(&b));
	CHECK(marsJqDestroy(&a));

	if (started != LEFT_SPUS - 1) {
		printf("  FAIL queue B held %u SPUs, not %u\n", started, LEFT_SPUS - 1);
		failures++;
	} else if (ran)
		printf("  ok   %u jobs left at a barrier ran on the one SPU not taken, in %lld us\n",
		       num_jobs, (long long)t);
	else {
		printf("  FAIL of %u jobs left at a barrier some waited for the SPUs another queue had\n",
		       num_jobs);
		failures++;
	}
	verify("jobs left at a barrier", in, mid, num_jobs, 61, 0);
	verify("the job behind them", mid + (num_jobs - 1) * JQTEST_WORDS, out, 1, 61, 0);

	marsJqFenceDestroy(fence_b);
	marsJqFenceDestroy(fence_a);
	free(holds);
	free(jobs);
	free(lines);
	free(out);
	free(mid);
	free(in);
}

static void test_left(struct jqtest_ro *ro)
{
	left_run(ro, LEFT_SPUS - 1);		/* one to each module that leaves */
	left_run(ro, 2 * (LEFT_SPUS - 1));	/* more than one to some */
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
		uint8_t jobs_per_take;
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
	struct jqtest_job *jobs = jobs_alloc(12);
	uint64_t fence;

	for (j = 0; j < 12 * SPEED_WORDS; j++)
		in[j] = 47 + j;
	ro->scale = 53;
	for (j = 0; j < 12; j++) {
		job_init_words(&jobs[j], in + j * SPEED_WORDS, out + j * SPEED_WORDS, ro, j,
			       SPEED_WORDS);
		((struct jqtest_params *)MARS_JOB_USER_DATA(&jobs[j]))->passes = SPREAD_PASSES;
	}

	CHECK(marsJqFenceCreate(&fence));
	for (q = 0; q < sizeof(queues) / sizeof(queues[0]); q++) {
		marsJqParams params = { 0, 0, 0, queues[q].jobs_per_take, queues[q].flags };
		marsJqId jq;
		s64 best[3];

		CHECK(marsJqCreate(mars, &jq, "spread", &params));
		for (k = 0; k < 3; k++) {
			best[k] = 0;
			for (r = 0; r < SPREAD_RUNS; r++) {
				s64 start = sysGetSystemTime(), t;

				for (j = 0; j < bursts[k]; j++)
					CHECK(marsJqSubmit(&jq, (marsJob *)&jobs[j], 0, fence, 0));
				CHECK(marsJqFenceWait(fence));
				t = sysGetSystemTime() - start;
				if (!r || t < best[k])
					best[k] = t;
			}
		}
		CHECK(marsJqDestroy(&jq));

		printf("  ..   %s: 1 job %lld us, 6 jobs %lld us, 12 jobs %lld us\n",
		       queues[q].name, (long long)best[0], (long long)best[1], (long long)best[2]);
	}
	verify_passes("spread jobs", in, out, 12, 53, 0, SPEED_WORDS, SPREAD_PASSES);

	marsJqFenceDestroy(fence);
	free(jobs);
	free(out);
	free(in);
}

/* what create and submit refuse */
static void test_refused(const marsJqId *jq, struct jqtest_ro *ro)
{
	marsJqParams params = { 0, 1, 0, MARS_JQ_JOBS_PER_TAKE_MAX + 1, MARS_JQ_FLAG_NONE };
	marsJqId other;
	uint32_t *words = words_alloc(1);
	struct jqtest_job *job = jobs_alloc(1);
	int ret;

	ret = marsJqCreate(mars, &other, "refused", &params);
	expect("refuses a queue taking more jobs at once than it can", ret, MARS_ERROR_PARAMS);
	if (ret == MARS_SUCCESS)
		marsJqDestroy(&other);

	job_init(job, words, words, ro, 0);
	job->header.scratch_size = 0x3c000;
	expect("refuses a job too large for LS",
	       marsJqSubmit(jq, (marsJob *)job, 0, 0, 0), MARS_ERROR_LIMIT);

	/*
	 * Scratch that leaves 64 KB of LS beside the job's program, buffers and ro, less the
	 * program: it fits with the default stack, not with a stack of 64 KB.
	 */
	job_init(job, words, words, ro, 0);
	job->header.stack_size = 0x10000;
	job->header.scratch_size = MARS_JOB_LS_MAX - 0x10000 -
				   2 * JQTEST_WORDS * sizeof(uint32_t) - 128;
	expect("refuses a job whose stack does not fit",
	       marsJqSubmit(jq, (marsJob *)job, 0, 0, 0), MARS_ERROR_LIMIT);

	job_init(job, words, words, ro, 0);
	MARS_JOB_DMA(job)[0].size = 20;
	expect("refuses an input not a multiple of 16",
	       marsJqSubmit(jq, (marsJob *)job, 0, 0, 0), MARS_ERROR_FORMAT);

	job_init(job, words, words, ro, 0);
	expect("refuses group 16",
	       marsJqSubmit(jq, (marsJob *)job, 16, 0, 0), MARS_ERROR_PARAMS);

	/* sizes past LS: their sum would wrap around to one that fits */
	job_init(job, words, words, ro, 0);
	job->header.in_size = 0xfffffff0;
	expect("refuses an input buffer larger than LS",
	       marsJqSubmit(jq, (marsJob *)job, 0, 0, 0), MARS_ERROR_LIMIT);

	job_init(job, words, words, ro, 0);
	MARS_JOB_DMA(job)[1].size = 0xffffff80;
	expect("refuses a read-only entry larger than LS",
	       marsJqSubmit(jq, (marsJob *)job, 0, 0, 0), MARS_ERROR_LIMIT);

	/* refused on its size alone, before anything past the 256 bytes is read */
	job_init(job, words, words, ro, 0);
	job->header.size = MARS_JOB_SIZE_MAX + 16;
	expect("refuses a descriptor over MARS_JOB_SIZE_MAX",
	       marsJqSubmit(jq, (marsJob *)job, 0, 0, 0), MARS_ERROR_FORMAT);

	free(job);
	free(words);
}

/*
 * A module that hangs or crashes its SPU leaves the host waiting on a fence, or in destroy, for
 * good, and the context unusable. The watchdog ends the sample then: the last check printed is
 * where it hung. It runs ahead of the tests' threads, which may busy-wait.
 */
#define WATCHDOG_SECONDS	30
#define WATCHDOG_PRIORITY	500
#define WATCHDOG_STACK		0x1000

static s64 run_start;

static void watchdog(void *arg)
{
	(void)arg;

	while (sysGetSystemTime() - run_start < WATCHDOG_SECONDS * 1000000LL)
		sysSleep(1);

	printf("  FAIL the sample did not finish in %u s: it hung after the last check above\n",
	       WATCHDOG_SECONDS);
	printf("MARS job queue sample FAILED\n");
	fflush(stdout);
	sysProcessExit(1);
}

int main(int argc, char *argv[])
{
	marsJqId jq;
	/*
	 * Modules keep read-only data loaded by address until marsJqInvalidate(), so each test
	 * has entries of its own, and only test_invalidate changes one it used before.
	 */
	struct jqtest_ro *ro = memalign(128, 15 * sizeof(struct jqtest_ro));
	sys_ppu_thread_t watchdog_id;
	int ret;

	printf("MARS job queue sample start\n");

	run_start = sysGetSystemTime();
	if (sysThreadCreate(&watchdog_id, watchdog, NULL, WATCHDOG_PRIORITY, WATCHDOG_STACK, 0,
			    "watchdog") != 0)
		printf("  ..   no watchdog: a hang will not end the sample\n");

	sysSpuInitialize(6, 0);

	ret = marsContextCreate(&mars, 6, 200, 100);
	if (ret != MARS_SUCCESS) {
		printf("FAIL marsContextCreate returned %d\n", ret);
		return 1;
	}

	ret = marsJobProgramCreate(job_bin, job_bin_size, &program);
	if (ret != MARS_SUCCESS) {
		printf("FAIL marsJobProgramCreate returned %d\n", ret);
		return 1;
	}
	ret = marsJobProgramCreate(job_bin, job_bin_size, &program2);
	if (ret != MARS_SUCCESS) {
		printf("FAIL marsJobProgramCreate returned %d\n", ret);
		return 1;
	}

	ret = marsJqCreate(mars, &jq, "sample", NULL);
	if (ret != MARS_SUCCESS) {
		printf("FAIL marsJqCreate returned %d\n", ret);
		return 1;
	}

	test_fan_out(&jq, &ro[0]);
	test_barrier(&jq, &ro[1]);
	test_invalidate(&jq, &ro[3]);
	test_programs(&jq, &ro[6]);
	test_one_slot(&jq, &ro[7]);
	test_refused(&jq, &ro[4]);

	ret = marsJqDestroy(&jq);
	expect("destroy", ret, MARS_SUCCESS);

	test_full(&ro[5]);
	test_exclusive(&ro[9]);
	test_shared(&ro[10]);
	test_left(&ro[14]);
	test_speed(&ro[8]);
	test_spread(&ro[11]);
	test_paths();
	test_queue_options(&ro[13]);
	test_threads();
	test_tasks();
	test_failed();
	test_reloc(&ro[12]);

	marsJobProgramDestroy(program2);
	marsJobProgramDestroy(program);
	marsContextDestroy(mars);
	free(ro);

	printf("MARS job queue sample %s in %lld ms\n", failures ? "FAILED" : "PASSED",
	       (long long)((sysGetSystemTime() - run_start) / 1000));

	return failures ? 1 : 0;
}
