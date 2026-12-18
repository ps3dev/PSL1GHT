#ifndef __MARS_JOB_H__
#define __MARS_JOB_H__

#include <stdint.h>

#include <mars/job_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * What a job finds when it starts. Its buffers are in LS, each 128-byte aligned, and may lie
 * elsewhere for each run: a module loads the next job into buffers of its own while one runs.
 *
 *   in		the inputs of the descriptor, back to back; the rest of in_size bytes holds
 *		whatever was there
 *   out	out_size bytes for the results, or in itself for MARS_JOB_FLAG_INOUT
 *   scratch	scratch_size bytes, contents undefined
 *   ro		the read-only entries, each in a buffer of its own; kept for later jobs, so
 *		never written to
 *
 * Below the read-only data is the job's stack, of stack_size bytes. Nothing in LS outlives the
 * job but the read-only data and the program's text: bss is zeroed and data loaded again for each
 * run.
 *
 * A job returns its results by DMA put from in or out on dma_tag. The module waits for that tag
 * before it reuses the buffers, so the job need not: the output goes out while the next job runs,
 * and the job counts as finished once it is in main memory. DMA on any other tag must be finished
 * before the job returns. dma_tag is one of MARS_JOB_DMA_TAGS from MARS_JOB_DMA_TAG; those and
 * tags 29 to 31 belong to the module and kernel.
 *
 * A job runs to its end without waiting for the host or for other jobs. Its fence and group may
 * count the job that ran before it on the SPU only once it returned: a job that waits for a host
 * thread that waits for those can deadlock.
 *
 * A job submitted with MARS_JQ_SUBMIT_EXCLUSIVE runs alone on its SPU: no other job's output or
 * inputs move while it runs. It may use any tag but 29 to 31, and free_size bytes of LS from
 * free, which lie between its scratch and its stack; contents undefined. Other jobs find free 0.
 */
struct mars_job_env {
	void *in;
	void *out;
	void *scratch;
	const void *ro[MARS_JOB_RO_MAX];
	uint32_t num_ro;
	uint32_t dma_tag;
	void *free;				/* exclusive jobs: LS of their own beyond their buffers */
	uint32_t free_size;		/* multiple of 128 */
	uint64_t job_ea;		/* the descriptor in main memory */
	int32_t error;			/* 0 when the job starts: mars_job_fail() sets it */
	uint32_t pad;
};

/**
 * \brief <b>[job]</b> Marks the job as failed, with error.
 *
 * The job still returns as it would, and counts as finished. Its fence counts it as failed too,
 * and keeps the error of the first job that failed, which the host reads with
 * mars_jq_fence_failed(). A job without a fence fails unseen. The last error a job sets counts.
 *
 * \param[in] env		- the job's env, as mars_job_main() got it
 * \param[in] error		- what the job failed with: any value but 0, which unsets it
 */
static inline void mars_job_fail(const struct mars_job_env *env, int32_t error)
{
	/* env is the module's, in the job's LS: only the job's view of it is const */
	((struct mars_job_env *)env)->error = error;
}

/**
 * \brief <b>[job]</b> Entry of a job program.
 *
 * \param[in] env		- the job's buffers
 * \param[in] job		- the job's descriptor, copied to LS
 */
void mars_job_main(const struct mars_job_env *env, const struct mars_job *job);

#ifdef __cplusplus
	}
#endif

#endif /* __MARS_JOB_H__ */
