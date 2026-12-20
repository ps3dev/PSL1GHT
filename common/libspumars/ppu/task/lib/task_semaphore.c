#include <mars/base.h>
#include <mars/error.h>
#include <mars/mutex.h>

#include "mars/task_semaphore.h"

#include "task_semaphore_internal_types.h"

int marsTaskSemaphoreCreate(marsContext *mars,
			    uint64_t *semaphore_ea_ret,
			    int32_t count)
{
	marsTaskSemaphore *semaphore;
	uint64_t semaphore_ea;

	/* check function params */
	if (!mars)
		return MARS_ERROR_NULL;
	if (!semaphore_ea_ret)
		return MARS_ERROR_NULL;

	/* allocate semaphore instance */
	semaphore_ea = marsEaMemalign(MARS_TASK_SEMAPHORE_ALIGN,
				      MARS_TASK_SEMAPHORE_SIZE);
	if (!semaphore_ea)
		return MARS_ERROR_MEMORY;

	/* prepare work area for initialization */
	semaphore = marsEaWorkAreaGet(semaphore_ea,
				      MARS_TASK_SEMAPHORE_ALIGN,
				      MARS_TASK_SEMAPHORE_SIZE);

	/* initialize semaphore instance */
	semaphore->mars_context_ea = marsPtrToEa(mars);
	semaphore->count = count;
	semaphore->wait_count = 0;
	semaphore->wait_head = 0;

	/* update semaphore on EA */
	marsEaPut(semaphore_ea, semaphore, MARS_TASK_SEMAPHORE_SIZE);
	marsEaSync();

	marsMutexReset(semaphore_ea);

	/* return semaphore instance */
	*semaphore_ea_ret = semaphore_ea;

	return MARS_SUCCESS;
}

int marsTaskSemaphoreDestroy(uint64_t semaphore_ea)
{
	marsTaskSemaphore *semaphore;

	/* check function params */
	if (!semaphore_ea)
		return MARS_ERROR_NULL;

	/* prepare work area */
	semaphore = marsEaWorkAreaGet(semaphore_ea,
				      MARS_TASK_SEMAPHORE_ALIGN,
				      MARS_TASK_SEMAPHORE_SIZE);

	marsEaGet(semaphore_ea, semaphore, MARS_TASK_SEMAPHORE_SIZE);

	/* make sure no tasks in wait list */
	if (semaphore->wait_count)
		return MARS_ERROR_STATE;

	marsEaFree(semaphore_ea);

	return MARS_SUCCESS;
}
