#include <string.h>

#include <mars/base.h>
#include <mars/context.h>
#include <mars/error.h>
#include <mars/mutex.h>
#include <mars/workload_queue.h>

#include "mars/task_event_flag.h"

#include "task_event_flag_internal_types.h"


static inline uint64_t event_flag_bits_ea(uint64_t event_flag_ea)
{
	return event_flag_ea +
	       offsetof(marsTaskEventFlag, bits);
}

int marsTaskEventFlagCreate(marsContext *mars,
			    uint64_t *event_flag_ea_ret,
			    uint8_t direction,
			    uint8_t clear_mode)
{
	marsTaskEventFlag *event_flag;
	uint64_t event_flag_ea;

	/* check function params */
	if (!mars)
		return MARS_ERROR_NULL;
	if (!event_flag_ea_ret)
		return MARS_ERROR_NULL;
	if (direction != MARS_TASK_EVENT_FLAG_HOST_TO_MPU &&
		direction != MARS_TASK_EVENT_FLAG_MPU_TO_HOST &&
		direction != MARS_TASK_EVENT_FLAG_MPU_TO_MPU)
		return MARS_ERROR_PARAMS;
	if (clear_mode != MARS_TASK_EVENT_FLAG_CLEAR_AUTO &&
		clear_mode != MARS_TASK_EVENT_FLAG_CLEAR_MANUAL)
		return MARS_ERROR_PARAMS;

	/* allocate event flag instance */
	event_flag_ea = marsEaMemalign(MARS_TASK_EVENT_FLAG_ALIGN,
				       MARS_TASK_EVENT_FLAG_SIZE);
	if (!event_flag_ea)
		return MARS_ERROR_MEMORY;

	/* prepare work area for initialization */
	event_flag = marsEaWorkAreaGet(event_flag_ea,
				       MARS_TASK_EVENT_FLAG_ALIGN,
				       MARS_TASK_EVENT_FLAG_SIZE);

	/* intialize event flag instance on work area */
	event_flag->mars_context_ea = marsPtrToEa(mars);
	event_flag->bits = 0;
	event_flag->direction = direction;
	event_flag->clear_mode = clear_mode;
	event_flag->wait_count = 0;
	event_flag->host_wait_count = 0;

	/* update event flag on EA */
	marsEaPut(event_flag_ea, event_flag, MARS_TASK_EVENT_FLAG_SIZE);
	marsEaSync();

	marsMutexReset(event_flag_ea);

	/* return event flag instance pointer */
	*event_flag_ea_ret = event_flag_ea;

	return MARS_SUCCESS;
}

int marsTaskEventFlagDestroy(uint64_t event_flag_ea)
{
	marsTaskEventFlag *event_flag;

	/* check function params */
	if (!event_flag_ea)
		return MARS_ERROR_NULL;

	/* prepare work area */
	event_flag = marsEaWorkAreaGet(event_flag_ea,
				       MARS_TASK_EVENT_FLAG_ALIGN,
				       MARS_TASK_EVENT_FLAG_SIZE);

	marsEaGet(event_flag_ea, event_flag, MARS_TASK_EVENT_FLAG_SIZE);

	/* make sure no tasks in wait list */
	if (event_flag->wait_count)
		return MARS_ERROR_STATE;

	marsEaFree(event_flag_ea);

	return MARS_SUCCESS;
}

int marsTaskEventFlagClear(uint64_t event_flag_ea, uint32_t bits)
{
	uint32_t new_bits;
	uint64_t bits_ea;

	if (!event_flag_ea)
		return MARS_ERROR_NULL;

	bits_ea = event_flag_bits_ea(event_flag_ea);

	marsMutexLock(event_flag_ea);

	/* clear the necessary bits */
	new_bits = marsEaGetUint32(bits_ea) & ~bits;
	marsEaPutUint32(bits_ea, new_bits);

	marsMutexUnlock(event_flag_ea);

	return MARS_SUCCESS;
}

int marsTaskEventFlagSet(uint64_t event_flag_ea, uint32_t bits)
{
	int ret;
	int i;
	marsContext *mars;
	marsTaskEventFlag *event_flag;

	/* check function params */
	if (!event_flag_ea)
		return MARS_ERROR_NULL;

	/* prepare work area */
	event_flag = marsEaWorkAreaGet(event_flag_ea,
				       MARS_TASK_EVENT_FLAG_ALIGN,
				       MARS_TASK_EVENT_FLAG_SIZE);

	/* get event flag from EA */
	marsMutexLockGet(event_flag_ea, (marsMutex *)event_flag);

	/* check event flag status */
	ret = MARS_ERROR_NULL;
	if (!event_flag->mars_context_ea)
		goto end;
	ret = MARS_ERROR_STATE;
	if (event_flag->direction != MARS_TASK_EVENT_FLAG_HOST_TO_MPU)
		goto end;

	/* get mars context pointer */
	mars = marsEaToPtr(event_flag->mars_context_ea);

	/* set the necessary bits */
	event_flag->bits |= bits;

	/* save current set bits */
	bits = event_flag->bits;

	/* search through wait list for tasks to be signalled */
	for (i = 0; i < event_flag->wait_count; i++) {
		/* check condition based on wait mode */
		switch (event_flag->wait_mask_mode[i]) {
		case MARS_TASK_EVENT_FLAG_MASK_OR:
			if ((bits & event_flag->wait_mask[i]) == 0)
				continue;
			break;
		case MARS_TASK_EVENT_FLAG_MASK_AND:
			if ((bits & event_flag->wait_mask[i]) !=
			    event_flag->wait_mask[i])
				continue;
			break;
		}

		/* signal the task to go to ready state */
		ret = marsWorkloadQueueSignalSend(mars,
						  event_flag->wait_id[i]);
		if (ret != MARS_SUCCESS)
			goto end;

		/* flush id from wait list */
		event_flag->wait_count--;
		memmove(&event_flag->wait_id[i],
			&event_flag->wait_id[i + 1],
			sizeof(uint16_t) * (event_flag->wait_count - i));
		memmove(&event_flag->wait_mask[i],
			&event_flag->wait_mask[i + 1],
			sizeof(uint32_t) * (event_flag->wait_count - i));
		memmove(&event_flag->wait_mask_mode[i],
			&event_flag->wait_mask_mode[i + 1],
			sizeof(uint8_t) * (event_flag->wait_count - i));
		i--;
	}

	ret = MARS_SUCCESS;

end:
	marsMutexUnlockPut(event_flag_ea, (marsMutex *)event_flag);

	return ret;
}

static int test_any_bits(uint32_t bits, void *param)
{
	const uint32_t *mask = (const uint32_t *)param;

	return (bits & *mask) ? MARS_SUCCESS : -1;
}

static int test_all_bits(uint32_t bits, void *param)
{
	const uint32_t *mask = (const uint32_t *)param;

	return ((bits & *mask) == *mask) ? MARS_SUCCESS : -1;
}

/*
 * Wait until test passes for the event flag's bits, with the event flag unlocked meanwhile, and
 * lock it again. A task signals the host only while a host thread sleeps on the event flag, as
 * that signal waits for lv2: so watch the bits for a while first, and count this thread in the
 * event flag, under its lock, only when it has to sleep.
 */
static int wait_bits(uint64_t event_flag_ea, marsTaskEventFlag *event_flag,
		     int (*test)(uint32_t, void *), uint32_t *mask)
{
	int ret;
	uint64_t bits_ea = event_flag_bits_ea(event_flag_ea);

	marsMutexUnlockPut(event_flag_ea, (marsMutex *)event_flag);

	ret = marsEaCondSpin(bits_ea, test, mask);

	marsMutexLockGet(event_flag_ea, (marsMutex *)event_flag);

	if (ret < 0 && (*test)(event_flag->bits, mask) < 0) {
		event_flag->host_wait_count++;
		marsMutexUnlockPut(event_flag_ea, (marsMutex *)event_flag);

		ret = marsEaCondSleep(bits_ea, test, mask);

		marsMutexLockGet(event_flag_ea, (marsMutex *)event_flag);
		event_flag->host_wait_count--;
	}

	return ret < 0 ? MARS_SUCCESS : ret;
}

static int wait(uint64_t event_flag_ea,
		uint32_t mask, uint8_t mask_mode, uint32_t *bits, int try)
{
	int ret;
	marsTaskEventFlag *event_flag;

	/* check function params */
	if (!event_flag_ea)
		return MARS_ERROR_NULL;

	/* prepare work area */
	event_flag = marsEaWorkAreaGet(event_flag_ea,
				       MARS_TASK_EVENT_FLAG_ALIGN,
				       MARS_TASK_EVENT_FLAG_SIZE);

	/* get event flag from EA */
	marsMutexLockGet(event_flag_ea, (marsMutex *)event_flag);

	/* check function params */
	ret = MARS_ERROR_STATE;
	if (event_flag->direction != MARS_TASK_EVENT_FLAG_MPU_TO_HOST)
		goto end;
	ret = MARS_ERROR_PARAMS;
	if (mask_mode != MARS_TASK_EVENT_FLAG_MASK_OR &&
		mask_mode != MARS_TASK_EVENT_FLAG_MASK_AND)
		goto end;

	/* check condition based on wait mode */
	switch (mask_mode) {
	case MARS_TASK_EVENT_FLAG_MASK_OR:
		while ((event_flag->bits & mask) == 0) {
			/* get current bits status if return bits requested */
			if (bits)
				*bits = event_flag->bits;

			/* only try so return busy */
			ret = MARS_ERROR_BUSY;
			if (try)
				goto end;

			/* wait until condition is met */
			ret = wait_bits(event_flag_ea, event_flag,
					test_any_bits, &mask);
			if (ret)
				goto end;
		}
		break;
	case MARS_TASK_EVENT_FLAG_MASK_AND:
		while ((event_flag->bits & mask) != mask) {
			/* get current bits status if return bits requested */
			if (bits)
				*bits = event_flag->bits;

			/* only try so return busy */
			ret = MARS_ERROR_BUSY;
			if (try)
				goto end;

			/* wait until condition is met */
			ret = wait_bits(event_flag_ea, event_flag,
					test_all_bits, &mask);
			if (ret)
				goto end;
		}
		break;
	}

	/* return bits if requested */
	if (bits)
		*bits = event_flag->bits;

	/* clear event if clear mode is auto */
	if (event_flag->clear_mode == MARS_TASK_EVENT_FLAG_CLEAR_AUTO)
		event_flag->bits &= ~mask;

	ret = MARS_SUCCESS;

end:
	marsMutexUnlockPut(event_flag_ea, (marsMutex *)event_flag);

	return ret;
}

int marsTaskEventFlagWait(uint64_t event_flag_ea,
			  uint32_t mask, uint8_t mask_mode,
			  uint32_t *bits)
{
	return wait(event_flag_ea, mask, mask_mode, bits, 0);
}

int marsTaskEventFlagTryWait(uint64_t event_flag_ea,
			     uint32_t mask, uint8_t mask_mode,
			     uint32_t *bits)
{
	return wait(event_flag_ea, mask, mask_mode, bits, 1);
}
