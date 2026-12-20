#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>

#include <mars/base.h>
#include <mars/error.h>
#include <mars/mutex.h>
#include <mars/workload_queue.h>

#include "callback_internal_types.h"
#include "kernel_internal_types.h"
#include "workload_internal_types.h"

#include "context_internal.h"

static inline uint64_t get_workload_ea(uint64_t queue_ea, int workload_id)
{
	uint64_t context_ea =
		marsEaGetUint64(queue_ea +
				offsetof(struct mars_workload_queue_header,
				context_ea));
	int context_index =
		workload_id - (workload_id / MARS_WORKLOAD_PER_BLOCK) - 1;

	return context_ea + context_index * MARS_WORKLOAD_CONTEXT_SIZE;
}

static void callback_process(marsContext *mars, uint16_t workload_id)
{
	uint64_t workload_callback_ea;
	struct mars_workload_callback *workload_callback;
	marsCallbackArgs out;
	int spins = 0;

	/* wait until workload is put into wait state */
	while (!marsWorkloadQueueQuery(mars, workload_id,
				       MARS_WORKLOAD_QUERY_IS_WAITING))
		mars_spin_wait(&spins);

	/* get ea of workload callback structure */
	workload_callback_ea =
		get_workload_ea(mars->workload_queue_ea, workload_id) +
		MARS_WORKLOAD_MODULE_SIZE;

	/* prepare work area for queue */
	workload_callback =
		marsEaWorkAreaGet(workload_callback_ea,
				  MARS_WORKLOAD_CALLBACK_ALIGN,
				  MARS_WORKLOAD_CALLBACK_SIZE);

	/* get workload callback structure from ea */
	marsEaGet(workload_callback_ea, workload_callback,
		  MARS_WORKLOAD_CALLBACK_SIZE);

	/* call the callback and store the return value */
	workload_callback->callback_ret =
		((marsCallback)
			marsEaToPtr(workload_callback->callback_ea))
				(&workload_callback->callback_args, &out);

	/* copy output args back into callback structure */
	workload_callback->callback_args = out;

	/* update workload data on ea */
	marsEaPut(workload_callback_ea, workload_callback,
		  MARS_WORKLOAD_CALLBACK_SIZE);
}

static int callback_queue_pop(uint64_t queue_ea, uint16_t *workload_id)
{
	struct mars_callback_queue *queue;

	/* prepare work area for queue */
	queue = marsEaWorkAreaGet(queue_ea,
				  MARS_CALLBACK_QUEUE_ALIGN,
				  MARS_CALLBACK_QUEUE_SIZE);

	/* lock the queue */
	marsMutexLockGet(queue_ea, (marsMutex *)queue);

	/* queue is empty (false signal?) */
	if (!queue->count) {
		marsMutexUnlock(queue_ea);
		return MARS_ERROR_STATE;
	}

	/* get workload id from head of queue */
	*workload_id = queue->workload_id[queue->head];

	/* decrement count */
	queue->count--;

	/* increment head */
	queue->head++;

	/* wrap head to front of queue if necessary */
	if (queue->head == MARS_CALLBACK_QUEUE_MAX)
		queue->head = 0;

	/* if queue is empty reset the queue flag */
	if (!queue->count)
		queue->flag = MARS_CALLBACK_QUEUE_FLAG_NONE;

	/* unlock the queue */
	marsMutexUnlockPut(queue_ea, (marsMutex *)queue);

	return MARS_SUCCESS;
}

static int callback_queue_state(uint32_t flag, void *param)
{
	(void)param;

	/* exit flag is set so return */
	switch (flag) {
	case MARS_CALLBACK_QUEUE_FLAG_EXIT:
		return MARS_ERROR_STATE;
	case MARS_CALLBACK_QUEUE_FLAG_PUSH:
		return MARS_SUCCESS;
	default:
		return -1;
	}
}

static void callback_handler_thread(void *arg)
{
	marsContext *mars = (marsContext *)arg;
	uint64_t queue_ea = mars->callback_queue_ea;
	uint16_t workload_id;
	int ret;

	while (1) {
		/* wait until kernel requests callback processing */
		ret = marsEaCondWait(
			queue_ea + offsetof(struct mars_callback_queue, flag),
			callback_queue_state, NULL);
		if (ret != MARS_SUCCESS)
			break;

		/* pop the workload id requesting callback */
		ret = callback_queue_pop(queue_ea, &workload_id);
		if (ret != MARS_SUCCESS)
			continue;

		/* process the callback requested by workload */
		callback_process(mars, workload_id);

		/* signal the workload for completion of callback */
		marsWorkloadQueueSignalSend(mars, workload_id);
	}

	sysThreadExit(0);
}

int mars_callback_queue_create(marsContext *mars, uint32_t ppu_prio)
{
	int ret;
	int i;
	uint64_t queue_ea;
	struct mars_callback_queue *queue;

	/* check function params */
	if (!mars)
		return MARS_ERROR_NULL;
	if (mars->callback_queue_ea)
		return MARS_ERROR_STATE;

	/* allocate queue instance */
	queue_ea = marsEaMemalign(MARS_CALLBACK_QUEUE_ALIGN,
				  MARS_CALLBACK_QUEUE_SIZE);
	if (!queue_ea)
		return MARS_ERROR_MEMORY;

	/* prepare work area for queue */
	queue = marsEaWorkAreaGet(queue_ea,
				  MARS_CALLBACK_QUEUE_ALIGN,
				  MARS_CALLBACK_QUEUE_SIZE);

	/* initialize queue structure */
	queue->flag = MARS_CALLBACK_QUEUE_FLAG_NONE;
	queue->count = 0;
	queue->head = 0;
	queue->tail = 0;

	for (i = 0; i < MARS_CALLBACK_QUEUE_MAX; i++)
		queue->workload_id[i] = MARS_WORKLOAD_ID_NONE;

	/* update queue on EA */
	marsEaPut(queue_ea, queue, MARS_CALLBACK_QUEUE_SIZE);

	/* reset mutex portion of queue header */
	marsMutexReset(queue_ea);

	/* sync EA */
	marsEaSync();

	/* set the host callback queue instance in the mars context */
	mars->callback_queue_ea = queue_ea;

	/* create the host callback handler thread */
	ret = sysThreadCreate(&mars->callback_handler, callback_handler_thread, mars, ppu_prio, 4096, THREAD_JOINABLE, "mars_callback_handler");
	if (ret) {
		marsEaFree(queue_ea);
		return MARS_ERROR_INTERNAL;
	}

	return MARS_SUCCESS;
}

int mars_callback_queue_destroy(marsContext *mars)
{
	int ret;
	uint64_t ret_val;
	uint64_t queue_ea;
	struct mars_callback_queue *queue;

	/* check function params */
	if (!mars)
		return MARS_ERROR_NULL;
	if (!mars->callback_queue_ea)
		return MARS_ERROR_PARAMS;

	queue_ea = mars->callback_queue_ea;

	/* prepare work area for queue */
	queue = marsEaWorkAreaGet(mars->callback_queue_ea,
				  MARS_CALLBACK_QUEUE_ALIGN,
				  MARS_CALLBACK_QUEUE_SIZE);

	/* get queue from ea */
	marsEaGet(queue_ea, queue, MARS_CALLBACK_QUEUE_SIZE);

	/* make sure queue is empty */
	if (queue->count)
		return MARS_ERROR_STATE;
	
	/* join the host callback handler thread */
	ret = sysThreadJoin(mars->callback_handler, &ret_val);
	if (ret)
		return MARS_ERROR_INTERNAL;
	
	/* free host callback queue instance */
	marsEaFree(queue_ea);

	/* set the workload queue to NULL for error checking */
	mars->callback_queue_ea = 0;

	return MARS_SUCCESS;
}

int mars_callback_queue_exit(marsContext *mars)
{
	uint64_t queue_ea;

	/* check function params */
	if (!mars)
		return MARS_ERROR_NULL;
	if (!mars->callback_queue_ea)
		return MARS_ERROR_PARAMS;

	queue_ea = mars->callback_queue_ea;

	/* set callback queue exit flag */
	marsEaPutUint32(
		queue_ea + offsetof(struct mars_callback_queue, flag),
		MARS_CALLBACK_QUEUE_FLAG_EXIT);

	/* signal callback handler to wake up from wait */
	marsEaCondSignal(
		queue_ea + offsetof(struct mars_callback_queue, flag), 1);

	return MARS_SUCCESS;
}
