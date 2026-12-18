#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <lv2/systime.h>

#include <mars/context.h>
#include <mars/task.h>
#include <mars/jq.h>

#include "jqtest.h"
#include "sample.h"
#include "task_bin.h"

/*
 * Jobs submitted from MARS tasks with mars_task_jq_submit(): what it refuses, a task that fills
 * a queue and yields for room, tasks and the host submitting to one queue side by side, a task
 * that submits with MARS_JQ_SUBMIT_TRY behind a job that holds the only SPU, and copies a task
 * took that a module holds off its SPU.
 */
#define TASK_JOBS			400
#define TASK_SIDE_JOBS		200
#define TASK_DEPTH			16

/* lines of 128 bytes a JQTEST_HOLD job watches and says it started in */
#define HOLD_LINE_WORDS		32

static void wait_us(s64 us)
{
	s64 start = sysGetSystemTime();

	while (sysGetSystemTime() - start < us)
		;
}

static void hold_init(struct jqtest_job *job, const uint32_t *in, uint32_t *line,
		      const struct jqtest_ro *ro)
{
	job_init(job, in, line, ro, 0);
	((struct jqtest_params *)MARS_JOB_USER_DATA(job))->copy = JQTEST_HOLD;
}

static void hold_release(uint32_t *line)
{
	__atomic_store_n(&line[0], 1, __ATOMIC_SEQ_CST);
}

/* waits up to a second for the hold job of line to start */
static int hold_wait_started(const uint32_t *line)
{
	s64 start = sysGetSystemTime();

	while (!__atomic_load_n(&line[4], __ATOMIC_SEQ_CST)) {
		if (sysGetSystemTime() - start > 1000000)
			return 0;
	}
	return 1;
}

static void plan_init(struct jqtest_task_plan *plan, const struct mars_jq_id *jq, uint64_t fence,
		      const uint32_t *in, uint32_t *out, const struct jqtest_ro *ro,
		      uint32_t first, uint32_t jobs)
{
	memset(plan, 0, sizeof(*plan));
	plan->mars_context_ea = jq->mars_context_ea;
	plan->jq_ea = jq->jq_ea;
	plan->fence_ea = fence;
	plan->program_ea = program;
	plan->in_ea = mars_ptr_to_ea(in);
	plan->out_ea = mars_ptr_to_ea(out);
	plan->ro_ea = mars_ptr_to_ea(ro);
	plan->mode = JQTEST_TASK_RUN;
	plan->first = first;
	plan->jobs = jobs;
}

/* starts a task on plan: 0 when it could not be */
static int task_start(struct mars_task_id *id, struct jqtest_task_plan *plan)
{
	struct mars_task_args args;
	int ret;

	ret = mars_task_create(mars, id, "jq submit", task_bin, MARS_TASK_CONTEXT_SAVE_SIZE_MAX);
	if (ret != MARS_SUCCESS) {
		printf("  FAIL mars_task_create returned %d\n", ret);
		failures++;
		return 0;
	}

	memset(&args, 0, sizeof(args));
	args.type.u64[0] = mars_ptr_to_ea(plan);
	ret = mars_task_schedule(id, &args, 0);
	if (ret != MARS_SUCCESS) {
		printf("  FAIL mars_task_schedule returned %d\n", ret);
		failures++;
		mars_task_destroy(id);
		return 0;
	}
	return 1;
}

static void task_end(struct mars_task_id *id)
{
	int32_t exit_code;

	mars_task_wait(id, &exit_code);
	mars_task_destroy(id);
}

/* the task's own report: every job submitted */
static void plan_check(const char *what, const struct jqtest_task_plan *plan)
{
	if (plan->ret || plan->submitted != plan->jobs) {
		printf("  FAIL %s: %u of %u submitted, %u busy, error %d\n", what, plan->submitted,
		       plan->jobs, plan->busy, plan->ret);
		failures++;
	}
}

static int fence_done(const char *what, uint64_t fence)
{
	int ret = mars_jq_fence_wait_timeout(fence, 2000000);

	if (ret != MARS_SUCCESS) {
		printf("  FAIL %s: jobs not finished in 2 s (%d)\n", what, ret);
		failures++;
	}
	return ret == MARS_SUCCESS;
}

static void test_task_refused(void)
{
	struct mars_jq_params params = { .num_spus = 1, .copy_size = 256 };
	struct mars_jq_params nocopy = { .num_spus = 1 };
	struct jqtest_task_plan *plan = memalign(128, sizeof(*plan));
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t *in = words_alloc(1), *out = words_alloc(1);
	struct mars_jq_id jq, jq_nocopy;
	struct mars_task_id id;

	CHECK(mars_jq_create(mars, &jq, "task refused", &params));
	CHECK(mars_jq_create(mars, &jq_nocopy, "task no copies", &nocopy));
	plan_init(plan, &jq, 0, in, out, ro, 0, 1);
	plan->mode = JQTEST_TASK_REFUSED;
	plan->nocopy_jq_ea = jq_nocopy.jq_ea;
	if (task_start(&id, plan)) {
		task_end(&id);
		expect("a task's submit refuses group 16", plan->codes[0], MARS_ERROR_PARAMS);
		expect("a task's submit refuses a descriptor of size 0", plan->codes[1],
		       MARS_ERROR_FORMAT);
		expect("a task's submit refuses a descriptor larger than the queue's copies",
		       plan->codes[2], MARS_ERROR_LIMIT);
		expect("a task's submit refuses a queue without copies", plan->codes[3],
		       MARS_ERROR_PARAMS);
	}
	CHECK(mars_jq_destroy(&jq_nocopy));
	CHECK(mars_jq_destroy(&jq));

	free(out);
	free(in);
	free(ro);
	free(plan);
}

/* one task fills a queue of 16 on 2 SPUs from idle, and yields for room */
static void test_task_run(void)
{
	struct mars_jq_params params = { .depth = TASK_DEPTH, .num_spus = 2,
					 .jobs_per_take = MARS_JQ_JOBS_PER_TAKE_MAX,
					 .copy_size = sizeof(struct jqtest_job) };
	struct jqtest_task_plan *plan = memalign(128, sizeof(*plan));
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t *in = words_alloc(TASK_JOBS), *out = words_alloc(TASK_JOBS);
	struct mars_jq_id jq;
	struct mars_task_id id;
	uint64_t fence;

	fill(in, TASK_JOBS, 137);
	ro->scale = 139;
	memset(out, 0, TASK_JOBS * JQTEST_WORDS * sizeof(uint32_t));

	CHECK(mars_jq_create(mars, &jq, "task run", &params));
	CHECK(mars_jq_fence_create(&fence));
	/* the modules found the queue empty and wait for a signal: the task's submits must wake them */
	wait_us(20000);

	plan_init(plan, &jq, fence, in, out, ro, 0, TASK_JOBS);
	if (task_start(&id, plan)) {
		task_end(&id);
		plan_check("jobs a task submitted", plan);
		if (fence_done("jobs a task submitted", fence))
			verify("jobs a task submitted to a queue of 16, from idle modules", in, out,
			       TASK_JOBS, 139, 0);
	}
	CHECK(mars_jq_destroy(&jq));

	mars_jq_fence_destroy(fence);
	free(out);
	free(in);
	free(ro);
	free(plan);
}

/* two tasks and the host submit to one queue at once, on one fence */
static void test_task_side_by_side(void)
{
	struct mars_jq_params params = { .depth = TASK_DEPTH, .num_spus = 2,
					 .copy_size = sizeof(struct jqtest_job) };
	struct jqtest_task_plan *plans = memalign(128, 2 * sizeof(*plans));
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t *in = words_alloc(3 * TASK_SIDE_JOBS), *out = words_alloc(3 * TASK_SIDE_JOBS);
	struct jqtest_job *jobs = jobs_alloc(TASK_SIDE_JOBS);
	struct mars_jq_id jq;
	struct mars_task_id ids[2];
	uint32_t j, t, started = 0;
	uint64_t fence;

	fill(in, 3 * TASK_SIDE_JOBS, 149);
	ro->scale = 151;
	memset(out, 0, 3 * TASK_SIDE_JOBS * JQTEST_WORDS * sizeof(uint32_t));

	CHECK(mars_jq_create(mars, &jq, "task side by side", &params));
	CHECK(mars_jq_fence_create(&fence));

	for (t = 0; t < 2; t++) {
		plan_init(&plans[t], &jq, fence, in, out, ro, t * TASK_SIDE_JOBS, TASK_SIDE_JOBS);
		started += task_start(&ids[t], &plans[t]);
	}
	for (j = 2 * TASK_SIDE_JOBS; j < 3 * TASK_SIDE_JOBS; j++) {
		struct jqtest_job *job = &jobs[j - 2 * TASK_SIDE_JOBS];

		job_init(job, in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)job, 0, fence, 0));
	}
	for (t = 0; t < started; t++)
		task_end(&ids[t]);
	if (started == 2) {
		plan_check("jobs the first task submitted beside the host", &plans[0]);
		plan_check("jobs the second task submitted beside the host", &plans[1]);
		if (fence_done("two tasks and the host on one queue", fence))
			verify("jobs two tasks and the host submitted to one queue at once", in, out,
			       3 * TASK_SIDE_JOBS, 151, 0);
	}
	CHECK(mars_jq_destroy(&jq));

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(out);
	free(in);
	free(ro);
	free(plans);
}

/*
 * A hold keeps the only SPU: of 20 jobs with MARS_JQ_SUBMIT_TRY the first 16 fit. They all wait
 * behind the hold, so a fence that did not count them ends its wait before they ran.
 */
static void test_task_try(void)
{
	struct mars_jq_params params = { .depth = TASK_DEPTH, .num_spus = 1,
					 .copy_size = sizeof(struct jqtest_job) };
	struct jqtest_task_plan *plan = memalign(128, sizeof(*plan));
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t *in = words_alloc(TASK_DEPTH + 4), *out = words_alloc(TASK_DEPTH + 4);
	uint32_t *line = memalign(128, HOLD_LINE_WORDS * sizeof(uint32_t));
	struct jqtest_job *hold = jobs_alloc(1);
	struct mars_jq_id jq;
	struct mars_task_id id;
	uint64_t fence;

	fill(in, TASK_DEPTH + 4, 157);
	ro->scale = 163;
	memset(out, 0, (TASK_DEPTH + 4) * JQTEST_WORDS * sizeof(uint32_t));
	memset(line, 0, HOLD_LINE_WORDS * sizeof(uint32_t));

	CHECK(mars_jq_create(mars, &jq, "task try", &params));
	CHECK(mars_jq_fence_create(&fence));
	hold_init(hold, in, line, ro);
	CHECK(mars_jq_submit(&jq, (struct mars_job *)hold, 1, 0, 0));
	hold_wait_started(line);

	plan_init(plan, &jq, fence, in, out, ro, 0, TASK_DEPTH + 4);
	plan->flags = MARS_JQ_SUBMIT_TRY;
	if (task_start(&id, plan)) {
		task_end(&id);
		if (plan->ret || plan->submitted != TASK_DEPTH || plan->busy != 4) {
			printf("  FAIL a task's submits with MARS_JQ_SUBMIT_TRY to a full queue: %u "
			       "submitted, %u busy, error %d, not %u, 4, 0\n", plan->submitted,
			       plan->busy, plan->ret, TASK_DEPTH);
			failures++;
		} else
			printf("  ok   a task's submits with MARS_JQ_SUBMIT_TRY: %u in, 4 busy\n",
			       TASK_DEPTH);
	}
	hold_release(line);
	if (fence_done("a task's submits with MARS_JQ_SUBMIT_TRY", fence)) {
		/* at once, the last job first: the fence counted the task's jobs */
		uint32_t last = out[(TASK_DEPTH - 1) * JQTEST_WORDS];

		verify("jobs a task submitted with MARS_JQ_SUBMIT_TRY", in, out, TASK_DEPTH, 163, 0);
		if (!last) {
			printf("  FAIL a task's jobs: the fence ended its wait before the last job\n");
			failures++;
		}
	}
	CHECK(mars_jq_destroy(&jq));

	mars_jq_fence_destroy(fence);
	free(hold);
	free(line);
	free(out);
	free(in);
	free(ro);
	free(plan);
}

/*
 * Copies a task took stay its jobs' while a module holds them off its SPU, as test_copies_held
 * checks for the host's: holds A, B and C pin three modules, a barrier on group 0 waits behind
 * A; a task submits HELD_COPIES jobs of group 0, B takes them and leaves its SPU holding them,
 * and a second task submits FILL_COPIES jobs of group 2 for C, more than the queue has copies.
 */
#define HELD_COPIES			4
#define FILL_COPIES			96

static void test_task_copies_held(void)
{
	struct mars_jq_params params = { .depth = MARS_JQ_DEPTH_MIN, .num_spus = 3,
					 .jobs_per_take = MARS_JQ_JOBS_PER_TAKE_MAX,
					 .copy_size = sizeof(struct jqtest_job) };
	struct jqtest_task_plan *plans = memalign(128, 2 * sizeof(*plans));
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t *in = words_alloc(HELD_COPIES + FILL_COPIES);
	uint32_t *out = words_alloc(HELD_COPIES + FILL_COPIES);
	uint32_t *lines = memalign(128, 3 * HOLD_LINE_WORDS * sizeof(uint32_t));
	struct jqtest_job *holds = jobs_alloc(3);
	struct mars_jq_id jq;
	struct mars_task_id id;
	uint64_t fence;
	uint32_t j;

	fill(in, HELD_COPIES + FILL_COPIES, 167);
	ro->scale = 173;
	memset(out, 0, (HELD_COPIES + FILL_COPIES) * JQTEST_WORDS * sizeof(uint32_t));
	memset(lines, 0, 3 * HOLD_LINE_WORDS * sizeof(uint32_t));

	CHECK(mars_jq_create(mars, &jq, "task copies held", &params));
	CHECK(mars_jq_fence_create(&fence));

	for (j = 0; j < 3; j++) {
		hold_init(&holds[j], in, lines + j * HOLD_LINE_WORDS, ro);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&holds[j], j, fence, 0));
		if (!hold_wait_started(lines + j * HOLD_LINE_WORDS)) {
			printf("  FAIL copies a task took, held off an SPU: hold %u did not start\n", j);
			failures++;
			return;
		}
	}
	CHECK(mars_jq_barrier(&jq, 1 << 0, 0));

	plan_init(&plans[0], &jq, fence, in, out, ro, 0, HELD_COPIES);
	if (task_start(&id, &plans[0])) {
		task_end(&id);
		plan_check("jobs a task submitted behind a barrier", &plans[0]);
	}

	/* B takes them and leaves its SPU, long past the 20 us it watches the gate */
	hold_release(lines + HOLD_LINE_WORDS);
	wait_us(20000);

	/* C runs jobs through every copy not in use, the task yielding for room */
	hold_release(lines + 2 * HOLD_LINE_WORDS);
	plan_init(&plans[1], &jq, fence, in, out, ro, HELD_COPIES, FILL_COPIES);
	plans[1].group = 2;
	if (task_start(&id, &plans[1])) {
		task_end(&id);
		plan_check("jobs a task submitted while others were held", &plans[1]);
	}
	wait_us(20000);

	hold_release(lines);
	if (fence_done("copies a task took, held off an SPU", fence))
		verify("jobs from copies a task took, held off an SPU, and from every other copy",
		       in, out, HELD_COPIES + FILL_COPIES, 173, 0);
	CHECK(mars_jq_destroy(&jq));

	mars_jq_fence_destroy(fence);
	free(holds);
	free(lines);
	free(out);
	free(in);
	free(ro);
	free(plans);
}

void test_tasks(void)
{
	test_task_refused();
	test_task_run();
	test_task_side_by_side();
	test_task_try();
	test_task_copies_held();
}
