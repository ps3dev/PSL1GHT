#include <mars/base.h>
#include <mars/error.h>
#include <mars/mutex.h>

#include "mars/task_barrier.h"

#include "task_barrier_internal_types.h"

int marsTaskBarrierCreate(marsContext *mars,
			  uint64_t *barrier_ea_ret,
			  uint32_t total)
{
	marsTaskBarrier *barrier;
	uint64_t barrier_ea;

	/* check function params */
	if (!mars)
		return MARS_ERROR_NULL;
	if (!barrier_ea_ret)
		return MARS_ERROR_NULL;
	if (!total || total > MARS_TASK_BARRIER_WAIT_MAX)
		return MARS_ERROR_PARAMS;

	/* allocate barrier instance */
	barrier_ea = marsEaMemalign(MARS_TASK_BARRIER_ALIGN,
				    MARS_TASK_BARRIER_SIZE);
	if (!barrier_ea)
		return MARS_ERROR_MEMORY;

	/* prepare work area for initialization */
	barrier = marsEaWorkAreaGet(barrier_ea,
				    MARS_TASK_BARRIER_ALIGN,
				    MARS_TASK_BARRIER_SIZE);

	/* initialize barrier instance on work area */
	barrier->mars_context_ea = marsPtrToEa(mars);
	barrier->total = total;
	barrier->notified_count = 0;
	barrier->waited_count = 0;
	barrier->notify_wait_count = 0;
	barrier->wait_count = 0;

	/* update barrier on EA */
	marsEaPut(barrier_ea, barrier, MARS_TASK_BARRIER_SIZE);
	marsEaSync();

	marsMutexReset(barrier_ea);

	/* return barrier instance pointer */
	*barrier_ea_ret = barrier_ea;

	return MARS_SUCCESS;
}

int marsTaskBarrierInitialize(uint64_t barrier_ea,
								 uint32_t total)
{
	marsTaskBarrier *barrier;

	/* check function params */
	if (!barrier_ea)
		return MARS_ERROR_NULL;
	if (!total || total > MARS_TASK_BARRIER_WAIT_MAX)
		return MARS_ERROR_PARAMS;

	/* prepare work area */
	barrier = marsEaWorkAreaGet(barrier_ea,
				    MARS_TASK_BARRIER_ALIGN,
				    MARS_TASK_BARRIER_SIZE);

	marsEaGet(barrier_ea, barrier, MARS_TASK_BARRIER_SIZE);

	/* initialize barrier instance on work area */
	barrier->total = total;
	barrier->notified_count = 0;
	barrier->waited_count = 0;
	barrier->notify_wait_count = 0;
	barrier->wait_count = 0;

	/* update barrier on EA */
	marsEaPut(barrier_ea, barrier, MARS_TASK_BARRIER_SIZE);
	marsEaSync();

	marsMutexReset(barrier_ea);

	return MARS_SUCCESS;
}
								 
int marsTaskBarrierDestroy(uint64_t barrier_ea)
{
	marsTaskBarrier *barrier;

	/* check function params */
	if (!barrier_ea)
		return MARS_ERROR_NULL;

	/* prepare work area */
	barrier = marsEaWorkAreaGet(barrier_ea,
				    MARS_TASK_BARRIER_ALIGN,
				    MARS_TASK_BARRIER_SIZE);

	marsEaGet(barrier_ea, barrier, MARS_TASK_BARRIER_SIZE);

	/* make sure no tasks in wait list */
	if (barrier->wait_count)
		return MARS_ERROR_STATE;

	marsEaFree(barrier_ea);

	return MARS_SUCCESS;
}
