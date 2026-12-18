#ifndef __MARS_TASK_JQ_H__
#define __MARS_TASK_JQ_H__

#include <stdint.h>

#include <mars/jq_types.h>
#include <mars/job_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * \brief <b>[MPU]</b> Submits a job to a job queue from a MARS task.
 *
 * The descriptor is in the task's local storage: the job runs from a copy of it, which the
 * queue keeps, so the queue must have been made with a copy_size of at least the descriptor's
 * size, and the descriptor may be written anew once this returned. What it names, the program
 * and the job's buffers, must stay until the job finished, as for mars_jq_submit().
 *
 * When the queue is full the task yields until there is room, unless MARS_JQ_SUBMIT_TRY is
 * given. It wakes the modules that wait for a command, as a submit from the host does. The job
 * may be counted on a fence the host waits for.
 *
 * Uses DMA tag 31 (MARS_TASK_MODULE_DMA_TAG), as the task library's other calls do.
 *
 * \param[in] id		- the job queue, as mars_jq_create() made it
 * \param[in] job		- job descriptor in LS, MARS_JOB_ALIGN aligned
 * \param[in] group		- the job's group, 0 to MARS_JQ_GROUPS - 1
 * \param[in] fence_ea		- fence to count the job on, or 0
 * \param[in] flags		- MARS_JQ_SUBMIT_TRY, MARS_JQ_SUBMIT_EXCLUSIVE; MARS_JQ_SUBMIT_COPY
 *				  is implied
 * \return
 *	MARS_SUCCESS		- the job is in the queue
 * \n	MARS_ERROR_NULL		- id or job is NULL
 * \n	MARS_ERROR_PARAMS	- a flag unknown, group out of range, no queue in id, or a queue
 *				  without copy_size
 * \n	MARS_ERROR_BUSY		- the queue is full and MARS_JQ_SUBMIT_TRY was given
 * \n	MARS_ERROR_ALIGN	- the descriptor, its program or the fence is not aligned
 * \n	MARS_ERROR_FORMAT	- the descriptor's header or DMA entries are not valid
 * \n	MARS_ERROR_LIMIT	- the job does not fit in an SPU's LS, its program lies outside the
 *				  queue's program area, or the descriptor is larger than copy_size
 * \n	MARS_ERROR_STATE	- the queue is being destroyed
 */
int mars_task_jq_submit(const struct mars_jq_id *id, const struct mars_job *job,
			uint8_t group, uint64_t fence_ea, uint32_t flags);

#ifdef __cplusplus
	}
#endif

#endif /* __MARS_TASK_JQ_H__ */
