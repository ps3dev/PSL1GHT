#ifndef __MARS_JOB_H__
#define __MARS_JOB_H__

#include <stdint.h>

#include <mars/job_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * What a job finds when it starts. Its buffers are in LS, each 128-byte aligned:
 *
 *   in		the inputs of the descriptor, back to back, each rounded up to 16 bytes
 *   out	out_size bytes for the results, or in itself for MARS_JOB_FLAG_INOUT
 *   scratch	scratch_size bytes, contents undefined
 *   ro		the read-only entries, each in a buffer of its own; shared with other jobs, so
 *		never written to
 *
 * A job returns its results by DMA put from in or out on dma_tag. The module waits for that tag
 * before it reuses the buffers, so the job need not; DMA on any other tag must be finished
 * before the job returns.
 */
struct mars_job_env {
	void *in;
	void *out;
	void *scratch;
	const void *ro[MARS_JOB_RO_MAX];
	uint32_t num_ro;
	uint32_t dma_tag;
	uint64_t job_ea;		/* the descriptor in main memory */
};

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
