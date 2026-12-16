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

/*
 * A module signals the host only while a host thread sleeps on the fence, as that signal waits
 * for lv2: so watch done for a while first, and count this thread in host_wait only when it has
 * to sleep. The module reads host_wait in the same lock-line update that adds to done, so either
 * it sees this thread counted, or this thread sees done changed before it sleeps.
 */
int mars_jq_fence_wait(uint64_t fence_ea)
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
		__atomic_add_fetch(&fence->host_wait, 1, __ATOMIC_SEQ_CST);
		ret = mars_ea_cond_sleep(done_ea, test_done, &target);
		__atomic_sub_fetch(&fence->host_wait, 1, __ATOMIC_SEQ_CST);
	}

	return ret < 0 ? MARS_SUCCESS : ret;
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
