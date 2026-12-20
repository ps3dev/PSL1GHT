#include <mars/base.h>
#include <mars/context.h>
#include <mars/error.h>
#include <mars/mutex.h>
#include <mars/workload_queue.h>

#include "mars/task_queue.h"

#include "task_queue_internal_types.h"

static inline uint64_t queue_count_ea(uint64_t queue_ea)
{
	return queue_ea + offsetof(marsTaskQueue, count);
}

int marsTaskQueueCreate(marsContext *mars,
			uint64_t *queue_ea_ret,
			uint32_t size,
			uint32_t depth,
			uint8_t direction)
{
	marsTaskQueue *queue;
	uint64_t queue_ea;
	uint64_t buffer_ea;

	/* check function params */
	if (!mars)
		return MARS_ERROR_NULL;
	if (!queue_ea_ret)
		return MARS_ERROR_NULL;
	if (size & MARS_TASK_QUEUE_ENTRY_SIZE_MASK)
		return MARS_ERROR_PARAMS;
	if (size > MARS_TASK_QUEUE_ENTRY_SIZE_MAX)
		return MARS_ERROR_PARAMS;
	if (direction != MARS_TASK_QUEUE_HOST_TO_MPU &&
	    direction != MARS_TASK_QUEUE_MPU_TO_HOST &&
	    direction != MARS_TASK_QUEUE_MPU_TO_MPU)
		return MARS_ERROR_PARAMS;

	/* allocate queue instance */
	queue_ea = marsEaMemalign(MARS_TASK_QUEUE_ALIGN,
				  MARS_TASK_QUEUE_SIZE);
	if (!queue_ea)
		return MARS_ERROR_MEMORY;

	/* prepare work area for initialization */
	queue = marsEaWorkAreaGet(queue_ea,
				  MARS_TASK_QUEUE_ALIGN,
				  MARS_TASK_QUEUE_SIZE);

	/* allocate queue buffer instance */
	buffer_ea = marsEaMemalign(MARS_TASK_QUEUE_BUFFER_ALIGN,
				   size * depth);
	if (!buffer_ea) {
		marsEaFree(queue_ea);
		return MARS_ERROR_MEMORY;
	}

	/* initialize queue instance */
	queue->mars_context_ea = marsPtrToEa(mars);
	queue->host_wait_count = 0;
	queue->buffer_ea = buffer_ea;
	queue->push_ea = buffer_ea;
	queue->pop_ea = buffer_ea;
	queue->size = size;
	queue->depth = depth;
	queue->direction = direction;
	queue->count = 0;
	queue->push_wait_count = 0;
	queue->pop_wait_count = 0;
	queue->push_wait_head = 0;
	queue->pop_wait_head = 0;

	/* update queue on EA */
	marsEaPut(queue_ea, queue, MARS_TASK_QUEUE_SIZE);
	marsEaSync();

	marsMutexReset(queue_ea);

	/* return queue instance pointer */
	*queue_ea_ret = queue_ea;

	return MARS_SUCCESS;
}

int marsTaskQueueDestroy(uint64_t queue_ea)
{
	marsTaskQueue *queue;

	/* check function params */
	if (!queue_ea)
		return MARS_ERROR_NULL;

	/* prepare work area */
	queue = marsEaWorkAreaGet(queue_ea,
				  MARS_TASK_QUEUE_ALIGN,
				  MARS_TASK_QUEUE_SIZE);

	marsEaGet(queue_ea, queue, MARS_TASK_QUEUE_SIZE);

	/* make sure no tasks in wait list */
	if (queue->push_wait_count || queue->pop_wait_count)
		return MARS_ERROR_STATE;

	/* free shared memory */
	marsEaFree(queue->buffer_ea);
	marsEaFree(queue_ea);

	return MARS_SUCCESS;
}

int marsTaskQueueCount(uint64_t queue_ea, uint32_t *count)
{
	/* check function params */
	if (!queue_ea)
		return MARS_ERROR_NULL;
	if (!count)
		return MARS_ERROR_NULL;
	if (queue_ea & MARS_TASK_QUEUE_ALIGN_MASK)
		return MARS_ERROR_ALIGN;

	/* get queue from EA */
	marsMutexLock(queue_ea);

	/* return current items in queue */
	*count = marsEaGetUint32(queue_count_ea(queue_ea));

	marsMutexUnlock(queue_ea);

	return MARS_SUCCESS;
}

int marsTaskQueueClear(uint64_t queue_ea)
{
	int i;
	marsContext *mars;
	marsTaskQueue *queue;

	/* check function params */
	if (!queue_ea)
		return MARS_ERROR_NULL;
	if (queue_ea & MARS_TASK_QUEUE_ALIGN_MASK)
		return MARS_ERROR_ALIGN;

	/* prepare work area */
	queue = marsEaWorkAreaGet(queue_ea,
				  MARS_TASK_QUEUE_ALIGN,
				  MARS_TASK_QUEUE_SIZE);

	marsMutexLockGet(queue_ea, (marsMutex *)queue);

	/* get mars context pointer */
	mars = marsEaToPtr(queue->mars_context_ea);

	/* signal all waiting tasks that queue is ready for push */
	for (i = 0; i < queue->push_wait_count; i++)
		marsWorkloadQueueSignalSend(mars, queue->push_wait_id[0]);

	/* flush all ids from push wait list */
	queue->push_wait_count = 0;

	/* clear the queue count and push/pop ea */
	queue->count = 0;
	queue->push_ea = queue->buffer_ea;
	queue->pop_ea = queue->buffer_ea;

	marsMutexUnlockPut(queue_ea, (marsMutex *)queue);

	return MARS_SUCCESS;
}

static void push_update(marsTaskQueue *queue)
{
	marsContext *mars = marsEaToPtr(queue->mars_context_ea);

	/* signal waiting task that queue is ready for pop */
	if (queue->pop_wait_count) {
		/* signal waiting task */
		marsWorkloadQueueSignalSend(mars,
			queue->pop_wait_id[queue->pop_wait_head]);

		/* flush id from pop wait list */
		queue->pop_wait_count--;
		queue->pop_wait_head++;
		queue->pop_wait_head %= MARS_TASK_QUEUE_WAIT_MAX;
	}

	/* increment queue count */
	queue->count++;

	/* increment queue push ea */
	queue->push_ea += queue->size;

	/* wrap to front of queue if necessary */
	if (queue->push_ea == queue->buffer_ea + (queue->size * queue->depth))
		queue->push_ea = queue->buffer_ea;
}

/*
 * Wait until test passes for the queue's count, with the queue unlocked meanwhile, and lock it
 * again. A task signals the host only while a host thread sleeps on the queue, as that signal
 * waits for lv2: so watch the count for a while first, and count this thread in the queue, under
 * its lock, only when it has to sleep.
 */
static int wait_count(uint64_t queue_ea, marsTaskQueue *queue,
		      int (*test)(uint32_t, void *))
{
	int ret;

	marsMutexUnlockPut(queue_ea, (marsMutex *)queue);

	ret = marsEaCondSpin(queue_count_ea(queue_ea), test, queue);

	marsMutexLockGet(queue_ea, (marsMutex *)queue);

	if (ret < 0 && (*test)(queue->count, queue) < 0) {
		queue->host_wait_count++;
		marsMutexUnlockPut(queue_ea, (marsMutex *)queue);

		ret = marsEaCondSleep(queue_count_ea(queue_ea), test, queue);

		marsMutexLockGet(queue_ea, (marsMutex *)queue);
		queue->host_wait_count--;
	}

	return ret < 0 ? MARS_SUCCESS : ret;
}

static int test_not_full(uint32_t count, void *param)
{
	const marsTaskQueue *queue =
		(const marsTaskQueue *)param;

	return (count != queue->depth) ? MARS_SUCCESS : -1;
}

static int push(uint64_t queue_ea, const void *data, int try)
{
	int ret;
	marsTaskQueue *queue;

	/* check function params */
	if (!queue_ea)
		return MARS_ERROR_NULL;
	if (queue_ea & MARS_TASK_QUEUE_ALIGN_MASK)
		return MARS_ERROR_ALIGN;

	/* prepare work area */
	queue = marsEaWorkAreaGet(queue_ea,
				  MARS_TASK_QUEUE_ALIGN,
				  MARS_TASK_QUEUE_SIZE);

	marsMutexLockGet(queue_ea, (marsMutex *)queue);

	/* check queue status */
	ret = MARS_ERROR_STATE;
	if (queue->direction != MARS_TASK_QUEUE_HOST_TO_MPU)
		goto end;

	/* queue is full so wait */
	while (queue->count == queue->depth) {
		/* only try so return busy */
		ret = MARS_ERROR_BUSY;
		if (try)
			goto end;

		ret = wait_count(queue_ea, queue, test_not_full);
		if (ret)
			goto end;
	}

	/* copy data into queue */
	marsEaPut(queue->push_ea, data, queue->size);

	/* update queue data */
	push_update(queue);

	ret = MARS_SUCCESS;
end:
	marsMutexUnlockPut(queue_ea, (marsMutex*)queue);

	return ret;
}

int marsTaskQueuePush(uint64_t queue_ea, const void *data)
{
	return push(queue_ea, data, 0);
}

int marsTaskQueueTryPush(uint64_t queue_ea, const void *data)
{
	return push(queue_ea, data, 1);
}

static void pop_update(marsTaskQueue *queue)
{
	marsContext *mars = marsEaToPtr(queue->mars_context_ea);

	/* signal waiting task that queue is ready for push */
	if (queue->push_wait_count) {
		/* signal waiting task */
		marsWorkloadQueueSignalSend(mars,
			queue->push_wait_id[queue->push_wait_head]);

		/* flush id from push wait list */
		queue->push_wait_count--;
		queue->push_wait_head++;
		queue->push_wait_head %= MARS_TASK_QUEUE_WAIT_MAX;
	}

	/* decrement queue count */
	queue->count--;

	/* increment queue pop ea */
	queue->pop_ea += queue->size;

	/* wrap to front of queue if necessary */
	if (queue->pop_ea == queue->buffer_ea + (queue->size * queue->depth))
		queue->pop_ea = queue->buffer_ea;
}

static int test_not_empty(uint32_t count, void *param)
{
	(void)param;

	return count ? MARS_SUCCESS : -1;
}

static int pop(uint64_t queue_ea, void *data, int peek, int try)
{
	int ret;
	marsTaskQueue *queue;

	/* check function params */
	if (!queue_ea)
		return MARS_ERROR_NULL;
	if (queue_ea & MARS_TASK_QUEUE_ALIGN_MASK)
		return MARS_ERROR_ALIGN;

	/* prepare work area */
	queue = marsEaWorkAreaGet(queue_ea,
				  MARS_TASK_QUEUE_ALIGN,
				  MARS_TASK_QUEUE_SIZE);

	marsMutexLockGet(queue_ea, (marsMutex *)queue);

	ret = MARS_ERROR_STATE;
	if (queue->direction != MARS_TASK_QUEUE_MPU_TO_HOST)
		goto end;

	/* queue is empty so wait */
	while (!queue->count) {
		/* only try so return busy */
		ret = MARS_ERROR_BUSY;
		if (try)
			goto end;

		ret = wait_count(queue_ea, queue, test_not_empty);
		if (ret)
			goto end;
	}

	/* copy data from queue */
	marsEaGet(queue->pop_ea, data, queue->size);

	/* update queue data only if this is not a peek operation */
	if (!peek)
		pop_update(queue);

	ret = MARS_SUCCESS;
end:
	marsMutexUnlockPut(queue_ea, (marsMutex *)queue);

	return ret;
}

int marsTaskQueuePop(uint64_t queue_ea, void *data)
{
	return pop(queue_ea, data, 0, 0);
}

int marsTaskQueueTryPop(uint64_t queue_ea, void *data)
{
	return pop(queue_ea, data, 0, 1);
}

int marsTaskQueuePeek(uint64_t queue_ea, void *data)
{
	return pop(queue_ea, data, 1, 0);
}

int marsTaskQueueTryPeek(uint64_t queue_ea, void *data)
{
	return pop(queue_ea, data, 1, 1);
}
