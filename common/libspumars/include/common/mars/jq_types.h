#ifndef __MARS_JQ_TYPES_H__
#define __MARS_JQ_TYPES_H__

#include <stdint.h>

#define MARS_JQ_NAME_LEN_MAX			21

#define MARS_JQ_SPUS_MAX				8		/* modules one job queue runs on */

#define MARS_JQ_DEPTH_MIN				16
#define MARS_JQ_DEPTH_MAX				16384
#define MARS_JQ_DEPTH_DEFAULT			256

#define MARS_JQ_JOBS_PER_TAKE_MAX		4		/* marsJqParams.jobs_per_take, at most */

/*
 * Jobs belong to one of 16 groups. A barrier names groups by a mask: jobs of those groups
 * submitted after it start only once the jobs of those groups submitted before it finished.
 * Jobs of other groups go on meanwhile. A job between two barriers on MARS_JQ_GROUP_MASK_ALL runs
 * while no other job of the queue does.
 */
#define MARS_JQ_GROUPS					16
#define MARS_JQ_GROUP_MASK_ALL			0xffff

/* marsJqParams.flags */
#define MARS_JQ_FLAG_NONE				0x00
#define MARS_JQ_FLAG_BUSY_WAIT			0x01	/* a module keeps its SPU while the queue is empty */
#define MARS_JQ_FLAG_NO_PREFETCH		0x02	/* a module loads a job only once the one before
						   finished, and takes no jobs ahead while one runs */

/* flags of marsJqSubmit(), marsJqBarrier() and marsJqInvalidate() */
#define MARS_JQ_SUBMIT_NONE				0x00
#define MARS_JQ_SUBMIT_TRY				0x01	/* MARS_ERROR_BUSY at once when the queue is full */
#define MARS_JQ_SUBMIT_EXCLUSIVE		0x02	/* the job runs alone on its SPU, with the LS and DMA
						   tags of the others (see marsJobEnv) */
#define MARS_JQ_SUBMIT_COPY				0x04	/* the job runs from a copy of its descriptor, made
						   by marsJqSubmit(): only for a queue with
						   copy_size, marsJqSubmit() only */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _mars_jq_id {
	uint64_t mars_context_ea;
	uint64_t jq_ea;
} marsJqId;

/* A field left 0 takes its default, so name only the fields set: { .num_spus = 1 } */
typedef struct _mars_jq_params {
	uint32_t depth;				/* commands the queue holds: power of 2, 0 for the default */
	uint8_t num_spus;			/* modules running jobs: 0 for every MPU of the context */
	uint8_t priority;			/* workload priority of the modules */
	uint8_t jobs_per_take;		/* jobs a module takes from the queue at once, and ahead
					   while one runs: up to MARS_JQ_JOBS_PER_TAKE_MAX, 0 for
					   the default */
	uint8_t flags;				/* MARS_JQ_FLAG_* */
	uint32_t program_area;		/* LS bytes from the start of a job's LS kept for programs, a
					   multiple of 128: every job's buffers start after them, and
					   only programs that lie within them run. 0 to start each
					   job's buffers after its own program */
	uint32_t copy_size;			/* bytes of the largest descriptor MARS_JQ_SUBMIT_COPY copies, a
					   multiple of 16 up to MARS_JOB_SIZE_MAX: the queue keeps
					   room for as many copies as it can have jobs. 0 for no
					   copies. A task's marsTaskJqSubmit() always copies */
} marsJqParams;

#ifdef __cplusplus
	}
#endif

#endif /* __MARS_JQ_TYPES_H__ */
