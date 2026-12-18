#include <string.h>

#include <mars/base.h>
#include <mars/error.h>

#include "mars/jq.h"

#include "jq_internal_types.h"

int mars_jq_fence_create(uint64_t *fence_ea_ret)
{
	uint64_t fence_ea;

	if (!fence_ea_ret)
		return MARS_ERROR_NULL;

	fence_ea = mars_ea_memalign(MARS_JQ_FENCE_ALIGN, MARS_JQ_FENCE_SIZE);
	if (!fence_ea)
		return MARS_ERROR_MEMORY;

	memset(mars_ea_to_ptr(fence_ea), 0, MARS_JQ_FENCE_SIZE);
	mars_ea_sync();

	*fence_ea_ret = fence_ea;

	return MARS_SUCCESS;
}

int mars_jq_fence_destroy(uint64_t fence_ea)
{
	if (!fence_ea)
		return MARS_ERROR_NULL;
	if (fence_ea & MARS_JQ_FENCE_ALIGN_MASK)
		return MARS_ERROR_ALIGN;

	mars_ea_free(fence_ea);

	return MARS_SUCCESS;
}

/* every job counted up to the target finished: done reached it, wrapping */
static int test_done(uint32_t done, void *param)
{
	uint32_t target = *(const uint32_t *)param;

	return (int32_t)(done - target) >= 0 ? MARS_SUCCESS : -1;
}

static int fence_get(uint64_t fence_ea, struct mars_jq_fence **fence_ret)
{
	if (!fence_ea)
		return MARS_ERROR_NULL;
	if (fence_ea & MARS_JQ_FENCE_ALIGN_MASK)
		return MARS_ERROR_ALIGN;

	*fence_ret = mars_ea_to_ptr(fence_ea);

	return MARS_SUCCESS;
}

/* counts this thread asleep on the fence for target: the lowest count a sleeping thread waits for
 * is the one modules signal at */
static void sleep_enter(struct mars_jq_fence *fence, uint32_t target)
{
	uint64_t old = __atomic_load_n(&fence->sleep, __ATOMIC_RELAXED), new;

	do {
		uint32_t threads = MARS_JQ_FENCE_SLEEP_THREADS(old);
		uint32_t wake = MARS_JQ_FENCE_SLEEP_WAKE(old);

		if (!threads || (int32_t)(target - wake) < 0)
			wake = target;
		new = MARS_JQ_FENCE_SLEEP(threads + 1, wake);
	} while (!__atomic_compare_exchange_n(&fence->sleep, &old, new, 1,
					      __ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
}

/* a thread that leaves keeps wake as it is: a thread that waits for more is signalled earlier
 * than it needs, and tests done again */
static void sleep_leave(struct mars_jq_fence *fence)
{
	uint64_t old = __atomic_load_n(&fence->sleep, __ATOMIC_RELAXED), new;

	do {
		new = MARS_JQ_FENCE_SLEEP(MARS_JQ_FENCE_SLEEP_THREADS(old) - 1,
					  MARS_JQ_FENCE_SLEEP_WAKE(old));
	} while (!__atomic_compare_exchange_n(&fence->sleep, &old, new, 1,
					      __ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
}

/*
 * A module signals the host only while a host thread sleeps on the fence, and only once done
 * reached what one waits for, as that signal waits for lv2: so watch done for a while first, and
 * say what this thread waits for only when it has to sleep. The module reads sleep in the same
 * lock-line update that adds to done, so either it sees this thread counted, or this thread sees
 * done changed before it sleeps. A thread that gives up leaves as one that woke does.
 */
static int fence_wait(uint64_t fence_ea, int timed, uint64_t usec)
{
	int ret;
	uint32_t target;
	uint64_t done_ea;
	struct mars_jq_fence *fence;

	ret = fence_get(fence_ea, &fence);
	if (ret != MARS_SUCCESS)
		return ret;

	target = __atomic_load_n(&fence->submitted, __ATOMIC_ACQUIRE);
	done_ea = mars_ptr_to_ea(&fence->done);

	ret = mars_ea_cond_spin(done_ea, test_done, &target);
	if (ret < 0) {
		sleep_enter(fence, target);
		if (timed)
			ret = mars_ea_cond_sleep_timeout(done_ea, test_done, &target, usec);
		else
			ret = mars_ea_cond_sleep(done_ea, test_done, &target);
		sleep_leave(fence);
		if (ret < 0)
			return MARS_ERROR_BUSY;
	}

	return ret;
}

int mars_jq_fence_wait(uint64_t fence_ea)
{
	return fence_wait(fence_ea, 0, 0);
}

int mars_jq_fence_wait_timeout(uint64_t fence_ea, uint64_t usec)
{
	if (!usec)
		return mars_jq_fence_try_wait(fence_ea);

	return fence_wait(fence_ea, 1, usec);
}

int mars_jq_fence_failed(uint64_t fence_ea, uint32_t *count, int32_t *error)
{
	int ret;
	uint64_t both;
	struct mars_jq_fence *fence;

	if (!count)
		return MARS_ERROR_NULL;

	ret = fence_get(fence_ea, &fence);
	if (ret != MARS_SUCCESS)
		return ret;

	/* one load: a module stores both in the update that counts the job done */
	both = __atomic_load_n((uint64_t *)&fence->failed, __ATOMIC_ACQUIRE);
	*count = (uint32_t)(both >> 32);
	if (error)
		*error = (int32_t)(uint32_t)both;

	return MARS_SUCCESS;
}

int mars_jq_fence_try_wait(uint64_t fence_ea)
{
	int ret;
	uint32_t target;
	struct mars_jq_fence *fence;

	ret = fence_get(fence_ea, &fence);
	if (ret != MARS_SUCCESS)
		return ret;

	target = __atomic_load_n(&fence->submitted, __ATOMIC_ACQUIRE);

	return test_done(__atomic_load_n(&fence->done, __ATOMIC_ACQUIRE), &target) == MARS_SUCCESS ?
		MARS_SUCCESS : MARS_ERROR_BUSY;
}
