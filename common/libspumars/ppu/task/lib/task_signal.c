#include <mars/base.h>
#include <mars/context.h>
#include <mars/error.h>
#include <mars/workload_queue.h>

#include "mars/task_signal.h"

int marsTaskSignalSend(marsTaskId *id)
{
	int ret;
	marsContext *mars;

	/* check function params */
	if (!id)
		return MARS_ERROR_NULL;

	/* get mars context pointer */
	mars = marsEaToPtr(id->mars_context_ea);
	if (!mars)
		return MARS_ERROR_PARAMS;

	/* send signal to workload */
	ret = marsWorkloadQueueSignalSend(mars, id->workload_id);
	if (ret != MARS_SUCCESS)
		return ret;

	return MARS_SUCCESS;
}
