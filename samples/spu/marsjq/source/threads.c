#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <sys/thread.h>
#include <lv2/systime.h>

#include <mars/context.h>
#include <mars/jq.h>

#include "jqtest.h"
#include "sample.h"

/*
 * Several PPU threads on one queue or fence, and destroying a queue that still has work: jobs
 * queued, and a module that left its SPU at a barrier.
 */

#define THREAD_PRIORITY		1000
#define THREAD_STACK		0x4000

/* lines of 128 bytes a JQTEST_HOLD job watches and says it started in */
#define LINE_WORDS			32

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

static int hold_started(const uint32_t *line)
{
	return __atomic_load_n(&line[4], __ATOMIC_SEQ_CST) != 0;
}

/* waits up to a second for the hold job of line to start */
static int hold_wait_started(const uint32_t *line)
{
	s64 start = sysGetSystemTime();

	while (!hold_started(line)) {
		if (sysGetSystemTime() - start > 1000000)
			return 0;
	}
	return 1;
}

static int thread_start(sys_ppu_thread_t *id, void (*entry)(void *), void *arg, char *name)
{
	return sysThreadCreate(id, entry, arg, THREAD_PRIORITY, THREAD_STACK, THREAD_JOINABLE,
			       name);
}

/*
 * 4 threads submit 256 jobs each to one queue of the smallest depth, each with a fence of its
 * own: they find it full again and again, and sleep for room side by side. Then the same in lists
 * of SUBMITTER_LIST jobs, which take what room there is.
 */
#define SUBMITTERS			4
#define SUBMITTER_JOBS		256
#define SUBMITTER_LIST		7

struct submitter {
	const struct mars_jq_id *jq;
	struct jqtest_job *jobs;
	uint32_t *in;
	uint32_t *out;
	const struct jqtest_ro *ro;
	uint64_t fence;
	int ret;				/* the first call that did not return MARS_SUCCESS, or 0 */
	uint32_t submitted;
	uint32_t list;			/* jobs a submit takes */
};

static void submitter_main(void *arg)
{
	struct submitter *s = arg;
	const struct mars_job *list[SUBMITTER_LIST];
	uint32_t j, n, k;
	int ret;

	for (j = 0; j < SUBMITTER_JOBS; j += n) {
		n = SUBMITTER_JOBS - j < s->list ? SUBMITTER_JOBS - j : s->list;
		for (k = 0; k < n; k++) {
			job_init(&s->jobs[j + k], s->in + (j + k) * JQTEST_WORDS,
				 s->out + (j + k) * JQTEST_WORDS, s->ro, j + k);
			list[k] = (const struct mars_job *)&s->jobs[j + k];
		}
		ret = n == 1 ? mars_jq_submit(s->jq, list[0], 0, s->fence, 0) :
			mars_jq_submit_list(s->jq, list, n, 0, s->fence, 0);
		if (ret != MARS_SUCCESS) {
			s->ret = ret;
			sysThreadExit(0);
		}
		s->submitted += n;
	}
	s->ret = mars_jq_fence_wait(s->fence);

	sysThreadExit(0);
}

static void test_submitters(uint32_t list)
{
	struct mars_jq_params params = { MARS_JQ_DEPTH_MIN, 0, 0, 0, MARS_JQ_FLAG_NONE };
	struct mars_jq_id jq;
	struct submitter s[SUBMITTERS];
	sys_ppu_thread_t ids[SUBMITTERS];
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t t, *in = words_alloc(SUBMITTER_JOBS);
	char what[64];
	u64 retval;

	fill(in, SUBMITTER_JOBS, 83);
	ro->scale = 89;
	memset(s, 0, sizeof(s));

	CHECK(mars_jq_create(mars, &jq, "submitters", &params));
	for (t = 0; t < SUBMITTERS; t++) {
		s[t].jq = &jq;
		s[t].jobs = jobs_alloc(SUBMITTER_JOBS);
		s[t].in = in;
		s[t].out = words_alloc(SUBMITTER_JOBS);
		s[t].ro = ro;
		s[t].list = list;
		memset(s[t].out, 0, SUBMITTER_JOBS * JQTEST_WORDS * sizeof(uint32_t));
		CHECK(mars_jq_fence_create(&s[t].fence));
	}
	for (t = 0; t < SUBMITTERS; t++)
		CHECK(thread_start(&ids[t], submitter_main, &s[t], "submitter"));
	for (t = 0; t < SUBMITTERS; t++)
		sysThreadJoin(ids[t], &retval);
	CHECK(mars_jq_destroy(&jq));

	for (t = 0; t < SUBMITTERS; t++) {
		snprintf(what, sizeof(what), "submitting thread %u of %u%s", t + 1, SUBMITTERS,
			 list > 1 ? ", in lists" : "");
		if (s[t].ret != MARS_SUCCESS) {
			printf("  FAIL %s: returned %d after %u submits\n", what, s[t].ret,
			       s[t].submitted);
			failures++;
		} else
			verify(what, in, s[t].out, SUBMITTER_JOBS, 89, 0);

		mars_jq_fence_destroy(s[t].fence);
		free(s[t].out);
		free(s[t].jobs);
	}

	free(in);
	free(ro);
}

/*
 * Threads asleep on one fence. Two wait for the first of two jobs that hold their SPUs, a third
 * for both: when the first is let go the two must wake and the third sleep on, until the second
 * is let go too.
 */
#define SLEEPERS			3

struct sleeper {
	uint64_t fence;
	int ret;
	uint32_t woke;			/* set once the wait returned */
};

static void sleeper_main(void *arg)
{
	struct sleeper *s = arg;

	s->ret = mars_jq_fence_wait(s->fence);
	__atomic_store_n(&s->woke, 1, __ATOMIC_SEQ_CST);

	sysThreadExit(0);
}

static uint32_t woken(struct sleeper *s, uint32_t first, uint32_t n)
{
	uint32_t t, woke = 0;

	for (t = first; t < first + n; t++)
		woke += __atomic_load_n(&s[t].woke, __ATOMIC_SEQ_CST);

	return woke;
}

/* waits up to us for n sleepers from first to wake, and returns how many did */
static uint32_t wait_woken(struct sleeper *s, uint32_t first, uint32_t n, s64 us)
{
	s64 start = sysGetSystemTime();

	while (woken(s, first, n) < n && sysGetSystemTime() - start < us)
		;

	return woken(s, first, n);
}

static void test_sleepers(void)
{
	struct mars_jq_id jq;
	struct sleeper s[SLEEPERS];
	sys_ppu_thread_t ids[SLEEPERS];
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t t, early, first, second, late, *in = words_alloc(1), *spare = words_alloc(1);
	uint32_t *lines = memalign(128, 2 * LINE_WORDS * sizeof(uint32_t));
	struct jqtest_job *holds = jobs_alloc(2);
	uint64_t fence;
	u64 retval;

	fill(in, 1, 0);
	ro->scale = 1;
	memset(lines, 0, 2 * LINE_WORDS * sizeof(uint32_t));
	memset(s, 0, sizeof(s));

	CHECK(mars_jq_create(mars, &jq, "sleepers", NULL));
	CHECK(mars_jq_fence_create(&fence));
	for (t = 0; t < SLEEPERS; t++)
		s[t].fence = fence;

	/* threads 0 and 1 wait for the first job, thread 2 for both */
	hold_init(&holds[0], in, lines, ro);
	CHECK(mars_jq_submit(&jq, (struct mars_job *)&holds[0], 0, fence, 0));
	CHECK(thread_start(&ids[0], sleeper_main, &s[0], "sleeper"));
	CHECK(thread_start(&ids[1], sleeper_main, &s[1], "sleeper"));
	wait_us(20000);
	hold_init(&holds[1], in, lines + LINE_WORDS, ro);
	CHECK(mars_jq_submit(&jq, (struct mars_job *)&holds[1], 0, fence, 0));
	CHECK(thread_start(&ids[2], sleeper_main, &s[2], "sleeper"));
	wait_us(20000);
	early = woken(s, 0, SLEEPERS);

	hold_release(lines);
	first = wait_woken(s, 0, 2, 1000000);
	wait_us(20000);
	second = woken(s, 2, 1);

	hold_release(lines + LINE_WORDS);
	late = wait_woken(s, 2, 1, 1000000);

	/* a sleeper that missed its wake-up wakes at the next job's */
	if (woken(s, 0, SLEEPERS) < SLEEPERS) {
		job_init(&holds[0], in, spare, ro, 0);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&holds[0], 0, fence, 0));
	}
	for (t = 0; t < SLEEPERS; t++)
		sysThreadJoin(ids[t], &retval);
	CHECK(mars_jq_fence_wait(fence));
	CHECK(mars_jq_destroy(&jq));

	if (!early && first == 2 && !second && late == 1 && !s[0].ret && !s[1].ret && !s[2].ret)
		printf("  ok   three threads asleep on one fence woke at their jobs\n");
	else {
		printf("  FAIL three threads asleep on one fence: %u woke early, %u of 2 at the "
		       "first job, %u before the second, %u of 1 at the second\n", early, first,
		       second, late);
		failures++;
	}

	mars_jq_fence_destroy(fence);
	free(holds);
	free(lines);
	free(spare);
	free(in);
	free(ro);
}

/*
 * Destroying a queue that still has work runs it first: 64 jobs of some 60 us each, destroyed
 * right after they were submitted; and jobs whose modules left their SPUs at a barrier held shut,
 * destroyed from another thread before the barrier opens. A submit while destroy runs is refused.
 */
#define PENDING_WORDS		4096
#define PENDING_PASSES		12
#define PARKED_JOBS			16

struct destroyer {
	struct mars_jq_id *jq;
	int ret;
	uint32_t done;
};

static void destroyer_main(void *arg)
{
	struct destroyer *d = arg;

	d->ret = mars_jq_destroy(d->jq);
	__atomic_store_n(&d->done, 1, __ATOMIC_SEQ_CST);

	sysThreadExit(0);
}

static void test_destroy_pending(void)
{
	struct mars_jq_params params_parked = { 0, 2, 0, 0, MARS_JQ_FLAG_NONE };
	struct mars_jq_id jq, copy;
	struct destroyer d;
	sys_ppu_thread_t id;
	uint32_t bytes = NUM_JOBS * PENDING_WORDS * sizeof(uint32_t);
	uint32_t j, *in = memalign(128, bytes), *out = memalign(128, bytes);
	uint32_t *line = memalign(128, LINE_WORDS * sizeof(uint32_t));
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	struct jqtest_job *jobs = jobs_alloc(NUM_JOBS), *hold = jobs_alloc(1);
	uint64_t fence;
	u64 retval;
	int finished, waited, refused;

	for (j = 0; j < NUM_JOBS * PENDING_WORDS; j++)
		in[j] = 97 + 3 * j;
	ro->scale = 101;
	CHECK(mars_jq_fence_create(&fence));

	/* jobs still queued */
	memset(out, 0, bytes);
	CHECK(mars_jq_create(mars, &jq, "pending", NULL));
	for (j = 0; j < NUM_JOBS; j++) {
		job_init_words(&jobs[j], in + j * PENDING_WORDS, out + j * PENDING_WORDS, ro, j,
			       PENDING_WORDS);
		((struct jqtest_params *)MARS_JOB_USER_DATA(&jobs[j]))->passes = PENDING_PASSES;
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}
	CHECK(mars_jq_destroy(&jq));
	finished = mars_jq_fence_try_wait(fence) == MARS_SUCCESS;
	CHECK(mars_jq_fence_wait(fence));
	if (finished)
		printf("  ok   destroy ran the jobs still queued\n");
	else {
		printf("  FAIL destroy returned before the jobs still queued finished\n");
		failures++;
	}
	verify_passes("jobs still queued at destroy", in, out, NUM_JOBS, 101, 0, PENDING_WORDS,
		      PENDING_PASSES);

	/* jobs at a barrier held shut, their modules off their SPUs: destroyed meanwhile */
	memset(out, 0, bytes);
	memset(line, 0, LINE_WORDS * sizeof(uint32_t));
	memset(&d, 0, sizeof(d));
	CHECK(mars_jq_create(mars, &jq, "parked", &params_parked));
	hold_init(hold, in, line, ro);
	CHECK(mars_jq_submit(&jq, (struct mars_job *)hold, 0, fence, 0));
	CHECK(mars_jq_barrier(&jq, 1 << 0, 0));
	for (j = 0; j < PARKED_JOBS; j++) {
		job_init(&jobs[j], in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&jobs[j], 0, fence, 0));
	}
	wait_us(5000);

	copy = jq;
	d.jq = &jq;
	CHECK(thread_start(&id, destroyer_main, &d, "destroyer"));
	wait_us(5000);
	waited = !__atomic_load_n(&d.done, __ATOMIC_SEQ_CST);
	refused = mars_jq_submit(&copy, (struct mars_job *)&jobs[0], 0, 0, 0) == MARS_ERROR_STATE;

	hold_release(line);
	sysThreadJoin(id, &retval);
	finished = mars_jq_fence_try_wait(fence) == MARS_SUCCESS;
	CHECK(mars_jq_fence_wait(fence));

	expect("destroy while modules waited at a barrier", d.ret, MARS_SUCCESS);
	if (waited && finished)
		printf("  ok   it returned once the jobs behind the barrier finished\n");
	else {
		printf("  FAIL destroy %s\n", waited ? "returned before the jobs behind the barrier "
		       "finished" : "returned while the barrier was shut");
		failures++;
	}
	if (refused)
		printf("  ok   submit refused while destroy ran\n");
	else {
		printf("  FAIL submit not refused while destroy ran\n");
		failures++;
	}
	verify("jobs behind the barrier at destroy", in, out, PARKED_JOBS, 101, 0);

	mars_jq_fence_destroy(fence);
	free(hold);
	free(jobs);
	free(ro);
	free(line);
	free(out);
	free(in);
}

/*
 * Waits on a fence that give up: at once, after a while asleep, and one that a job ends before
 * its time is up.
 */
#define TIMEOUT_SHORT		5000		/* us: a wait that runs out */
#define TIMEOUT_LATE		50000		/* us it may return after that */
#define TIMEOUT_LONG		2000000		/* us: a wait that a job ends first */

struct timed_sleeper {
	uint64_t fence;
	int ret;
	s64 took;				/* us the wait took */
	uint32_t woke;
};

static void timed_sleeper_main(void *arg)
{
	struct timed_sleeper *s = arg;
	s64 start = sysGetSystemTime();

	s->ret = mars_jq_fence_wait_timeout(s->fence, TIMEOUT_LONG);
	s->took = sysGetSystemTime() - start;
	__atomic_store_n(&s->woke, 1, __ATOMIC_SEQ_CST);

	sysThreadExit(0);
}

static void test_fence_timeout(void)
{
	struct mars_jq_id jq;
	struct timed_sleeper s;
	sys_ppu_thread_t id;
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t early, *in = words_alloc(1);
	uint32_t *line = memalign(128, LINE_WORDS * sizeof(uint32_t));
	struct jqtest_job *hold = jobs_alloc(1);
	uint64_t fence;
	s64 start, took;
	u64 retval;
	int ret;

	fill(in, 1, 0);
	ro->scale = 1;
	memset(line, 0, LINE_WORDS * sizeof(uint32_t));
	memset(&s, 0, sizeof(s));

	CHECK(mars_jq_create(mars, &jq, "fence timeout", NULL));
	CHECK(mars_jq_fence_create(&fence));
	hold_init(hold, in, line, ro);
	CHECK(mars_jq_submit(&jq, (struct mars_job *)hold, 0, fence, 0));

	expect("a fence wait with no time returns at once while a job runs",
	       mars_jq_fence_wait_timeout(fence, 0), MARS_ERROR_BUSY);

	start = sysGetSystemTime();
	ret = mars_jq_fence_wait_timeout(fence, TIMEOUT_SHORT);
	took = sysGetSystemTime() - start;
	if (ret == MARS_ERROR_BUSY && took >= TIMEOUT_SHORT && took < TIMEOUT_SHORT + TIMEOUT_LATE)
		printf("  ok   a fence wait gave up after %lld us of %u\n", (long long)took,
		       TIMEOUT_SHORT);
	else {
		printf("  FAIL a fence wait of %u us returned %d after %lld us\n", TIMEOUT_SHORT,
		       ret, (long long)took);
		failures++;
	}

	/* the thread is asleep when the job ends: the module must signal it as any other */
	s.fence = fence;
	CHECK(thread_start(&id, timed_sleeper_main, &s, "timed sleeper"));
	wait_us(20000);
	early = __atomic_load_n(&s.woke, __ATOMIC_SEQ_CST);
	hold_release(line);
	sysThreadJoin(id, &retval);
	if (!early && s.ret == MARS_SUCCESS && s.took < TIMEOUT_LONG / 2)
		printf("  ok   a job woke a fence wait with time left, after %lld us\n",
		       (long long)s.took);
	else {
		printf("  FAIL a fence wait with time left: woke early %u, returned %d after %lld "
		       "us of %u\n", early, s.ret, (long long)s.took, TIMEOUT_LONG);
		failures++;
	}

	expect("a fence wait with time returns at once once its jobs finished",
	       mars_jq_fence_wait_timeout(fence, TIMEOUT_SHORT), MARS_SUCCESS);
	CHECK(mars_jq_destroy(&jq));

	mars_jq_fence_destroy(fence);
	free(hold);
	free(line);
	free(in);
	free(ro);
}

/*
 * A module that leaves its SPU at a barrier keeps the job that waits and every job it took
 * ahead, MARS_JQ_JOBS_PER_TAKE_MAX of them at most, and takes them all back when it returns.
 * Commands are placed so that it holds that many: hold A (group 0) keeps one module, hold B
 * (group 1) the other while the ring fills; at position 2 a barrier on group 0, at 3 job X of
 * group 0, then a full ring line of jobs from 4 on and more behind them. Once B is released its
 * module takes the barrier and X, the end of a line, then the line after it ahead; X waits for A
 * and the module leaves its SPU with X and the 4 after it. Releasing A brings it back.
 * With copy the jobs run from copies of one descriptor, which stay theirs while held.
 */
#define HELD_JOBS			12

static void test_held_full(int copy)
{
	struct mars_jq_params params = { .num_spus = 2, .jobs_per_take = MARS_JQ_JOBS_PER_TAKE_MAX,
					 .copy_size = copy ? sizeof(struct jqtest_job) : 0 };
	const char *what = copy ? "a module holding a full take of copies at a barrier" :
		"a module holding a full take at a barrier";
	struct mars_jq_id jq;
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t j, *in = words_alloc(HELD_JOBS + 1), *out = words_alloc(HELD_JOBS + 1);
	uint32_t *lines = memalign(128, 2 * LINE_WORDS * sizeof(uint32_t));
	struct jqtest_job *holds = jobs_alloc(2), *jobs = jobs_alloc(HELD_JOBS);
	uint64_t fence;
	int ret;

	fill(in, HELD_JOBS + 1, 97);
	ro->scale = 101;
	memset(out, 0, (HELD_JOBS + 1) * JQTEST_WORDS * sizeof(uint32_t));
	memset(lines, 0, 2 * LINE_WORDS * sizeof(uint32_t));

	CHECK(mars_jq_create(mars, &jq, "held full", &params));
	CHECK(mars_jq_fence_create(&fence));

	hold_init(&holds[0], in, lines, ro);
	CHECK(mars_jq_submit(&jq, (struct mars_job *)&holds[0], 0, fence, 0));
	if (!hold_wait_started(lines)) {
		printf("  FAIL %s: hold A did not start\n", what);
		failures++;
		return;
	}
	hold_init(&holds[1], in, lines + LINE_WORDS, ro);
	CHECK(mars_jq_submit(&jq, (struct mars_job *)&holds[1], 1, fence, 0));
	if (!hold_wait_started(lines + LINE_WORDS)) {
		printf("  FAIL %s: hold B did not start\n", what);
		failures++;
		return;
	}

	CHECK(mars_jq_barrier(&jq, 1 << 0, 0));
	for (j = 0; j < HELD_JOBS; j++) {
		struct jqtest_job *job = copy ? &jobs[0] : &jobs[j];

		job_init(job, in + (j + 1) * JQTEST_WORDS, out + (j + 1) * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)job, 0, fence,
				     copy ? MARS_JQ_SUBMIT_COPY : 0));
		if (copy)
			memset(job, 0x5a, sizeof(*job));
	}

	hold_release(lines + LINE_WORDS);
	/* long past the 20 us the module watches the gate for before it leaves */
	wait_us(20000);
	hold_release(lines);

	ret = mars_jq_fence_wait_timeout(fence, 2000000);
	if (ret != MARS_SUCCESS) {
		/* the modules are past help: leave the queue, a destroy would wait for them */
		printf("  FAIL %s: its jobs did not finish in 2 s (%d)\n", what, ret);
		failures++;
		return;
	}
	CHECK(mars_jq_destroy(&jq));
	verify_words(what, in + JQTEST_WORDS,
		     out + JQTEST_WORDS, HELD_JOBS, 101, 0, JQTEST_WORDS);

	mars_jq_fence_destroy(fence);
	free(jobs);
	free(holds);
	free(lines);
	free(out);
	free(in);
	free(ro);
}

/*
 * Copies of jobs a module holds off its SPU stay theirs while other jobs go through every other
 * copy. Holds A, B and C (groups 0, 1, 2) pin the three modules; behind them a barrier on group
 * 0 and HELD_COPIES jobs of group 0, from copies. Released, B takes them, finds them waiting for
 * A and leaves its SPU holding them. Released, C runs FILL_COPIES jobs of group 2, more than the
 * queue has copies, each from a copy. Then A is released, and B runs what it held.
 */
#define HELD_COPIES			4
#define FILL_COPIES			96

static void test_copies_held(void)
{
	struct mars_jq_params params = { .depth = MARS_JQ_DEPTH_MIN, .num_spus = 3,
					 .jobs_per_take = MARS_JQ_JOBS_PER_TAKE_MAX,
					 .copy_size = sizeof(struct jqtest_job) };
	struct mars_jq_id jq;
	struct jqtest_ro *ro = memalign(128, sizeof(*ro));
	uint32_t j, *in = words_alloc(FILL_COPIES), *out = words_alloc(HELD_COPIES);
	uint32_t *fill_out = words_alloc(FILL_COPIES);
	uint32_t *lines = memalign(128, 3 * LINE_WORDS * sizeof(uint32_t));
	struct jqtest_job *holds = jobs_alloc(3), *job = jobs_alloc(1);
	uint64_t fence;
	int ret;

	fill(in, FILL_COPIES, 109);
	ro->scale = 113;
	memset(out, 0, HELD_COPIES * JQTEST_WORDS * sizeof(uint32_t));
	memset(fill_out, 0, FILL_COPIES * JQTEST_WORDS * sizeof(uint32_t));
	memset(lines, 0, 3 * LINE_WORDS * sizeof(uint32_t));

	CHECK(mars_jq_create(mars, &jq, "copies held", &params));
	CHECK(mars_jq_fence_create(&fence));

	for (j = 0; j < 3; j++) {
		hold_init(&holds[j], in, lines + j * LINE_WORDS, ro);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)&holds[j], j, fence, 0));
		if (!hold_wait_started(lines + j * LINE_WORDS)) {
			printf("  FAIL copies held off an SPU: hold %u did not start\n", j);
			failures++;
			return;
		}
	}

	CHECK(mars_jq_barrier(&jq, 1 << 0, 0));
	for (j = 0; j < HELD_COPIES; j++) {
		job_init(job, in + j * JQTEST_WORDS, out + j * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)job, 0, fence, MARS_JQ_SUBMIT_COPY));
		memset(job, 0x5a, sizeof(*job));
	}

	/* B takes them and leaves its SPU, long past the 20 us it watches the gate */
	hold_release(lines + LINE_WORDS);
	wait_us(20000);

	/* C runs jobs through every copy not in use, a submit waiting for room at a time */
	hold_release(lines + 2 * LINE_WORDS);
	for (j = 0; j < FILL_COPIES; j++) {
		job_init(job, in + j * JQTEST_WORDS, fill_out + j * JQTEST_WORDS, ro, j);
		CHECK(mars_jq_submit(&jq, (struct mars_job *)job, 2, fence, MARS_JQ_SUBMIT_COPY));
		memset(job, 0x5a, sizeof(*job));
	}
	wait_us(20000);

	hold_release(lines);
	ret = mars_jq_fence_wait_timeout(fence, 2000000);
	if (ret != MARS_SUCCESS) {
		printf("  FAIL copies held off an SPU: jobs did not finish in 2 s (%d)\n", ret);
		failures++;
		return;
	}
	CHECK(mars_jq_destroy(&jq));
	verify("jobs through every other copy meanwhile", in, fill_out, FILL_COPIES, 113, 0);
	verify("jobs from copies held off an SPU", in, out, HELD_COPIES, 113, 0);

	mars_jq_fence_destroy(fence);
	free(job);
	free(holds);
	free(lines);
	free(fill_out);
	free(out);
	free(in);
	free(ro);
}

void test_threads(void)
{
	test_submitters(1);
	test_submitters(SUBMITTER_LIST);
	test_sleepers();
	test_fence_timeout();
	test_held_full(0);
	test_held_full(1);
	test_copies_held();
	test_destroy_pending();
}
