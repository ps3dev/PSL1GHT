#ifndef __MARS_JQ_H__
#define __MARS_JQ_H__

#include <ppu-types.h>

#include <mars/base.h>
#include <mars/context.h>
#include <mars/error.h>
#include <mars/jq_types.h>
#include <mars/job_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * \brief <b>[host]</b> Creates a job queue and starts the modules that run its jobs.
 *
 * Each of params->num_spus modules is a workload of the context: a module runs on one MPU at a
 * time, so the jobs of a queue spread over as many MPUs as it has modules. A module keeps the
 * text of up to 4 programs loaded where they run: without a program area only the last. For
 * a fifth it forgets one of them, taking them in turn, so five or more programs whose jobs take
 * turns load their text again for every job. For text of a few KB that costs next to nothing;
 * it costs more the larger the text.
 *
 * With a program area (params->program_area) every job's buffers start after it, whatever its
 * program, and only programs made to lie within it run: programs made at offsets side by side
 * in it (mars_job_program_create_at()) share it.
 *
 * With params->copy_size the queue keeps descriptor copies for MARS_JQ_SUBMIT_COPY: as many as it
 * can have jobs, about depth + 6 per module, each copy_size rounded up to 128 bytes.
 *
 * \param[in] mars		- context to run the jobs in
 * \param[out] id_ret		- the job queue's id
 * \param[in] name		- name of up to MARS_JQ_NAME_LEN_MAX characters, or NULL
 * \param[in] params		- queue parameters, or NULL for the defaults
 * \return
 *	MARS_SUCCESS		- the queue takes jobs
 * \n	MARS_ERROR_NULL		- mars or id_ret is NULL
 * \n	MARS_ERROR_PARAMS	- name too long, or a parameter out of range
 * \n	MARS_ERROR_MEMORY	- not enough memory for the queue
 * \n	MARS_ERROR_LIMIT	- no room in the workload queue for the modules
 */
int mars_jq_create(struct mars_context *mars, struct mars_jq_id *id_ret,
		   const char *name, const struct mars_jq_params *params);

/**
 * \brief <b>[host]</b> Lets the modules run the jobs left in the queue, ends them and frees it.
 *
 * Wait on the fences of the jobs first if their results are needed: destroy does not report
 * them. Submits, barriers and invalidations that come while destroy runs are refused with
 * MARS_ERROR_STATE; one already under way is finished first, and its job runs. Once destroy
 * returned the queue is gone: id must not be used again.
 */
int mars_jq_destroy(struct mars_jq_id *id);

/**
 * \brief <b>[host]</b> Submits a job.
 *
 * The descriptor and everything it names must stay unchanged until the job finished. With
 * MARS_JQ_SUBMIT_COPY the job runs from a copy of the descriptor: the descriptor may change or be
 * freed once mars_jq_submit() returned, but what it names (program, inputs, read-only data and
 * where the output goes) must still stay. The job sees the copy's address in mars_job_env.
 *
 * \param[in] id		- the job queue
 * \param[in] job		- job descriptor in main memory, MARS_JOB_ALIGN aligned
 * \param[in] group		- the job's group, 0 to MARS_JQ_GROUPS - 1
 * \param[in] fence_ea		- fence to count the job on, or 0
 * \param[in] flags		- MARS_JQ_SUBMIT_*
 * \return
 *	MARS_SUCCESS		- the job is in the queue
 * \n	MARS_ERROR_BUSY		- the queue is full and MARS_JQ_SUBMIT_TRY was given
 * \n	MARS_ERROR_ALIGN	- the descriptor, its program or the fence is not aligned
 * \n	MARS_ERROR_FORMAT	- the descriptor's header or DMA entries are not valid
 * \n	MARS_ERROR_LIMIT	- the program and buffers do not fit in an SPU's LS, the queue has
 *				  a program area the program does not lie within, or the descriptor
 *				  is larger than the queue's copy_size with MARS_JQ_SUBMIT_COPY
 * \n	MARS_ERROR_PARAMS	- a flag unknown, group out of range, or MARS_JQ_SUBMIT_COPY to a
 *				  queue without copy_size
 * \n	MARS_ERROR_STATE	- the queue is being destroyed
 */
int mars_jq_submit(const struct mars_jq_id *id, const struct mars_job *job,
		   uint8_t group, uint64_t fence_ea, uint32_t flags);

/**
 * \brief <b>[host]</b> Submits count jobs of one group, counted on one fence, as
 * mars_jq_submit() would one after the other.
 *
 * Every descriptor is checked first: when one is refused, none is submitted. The jobs take
 * positions in the queue in their order, as many at a time as it has room for, and each run of
 * them costs one update of the queue's tail and of the fence, and wakes idle modules once.
 * Jobs submitted meanwhile by other threads may come between two runs. With MARS_JQ_SUBMIT_TRY
 * all of them are submitted or none: MARS_ERROR_BUSY when the queue has no room for count
 * jobs, MARS_ERROR_PARAMS when count is larger than its depth.
 *
 * \param[in] id		- the job queue
 * \param[in] jobs		- count job descriptors, as for mars_jq_submit()
 * \param[in] count		- jobs in jobs: 0 submits none
 * \param[in] group		- the jobs' group, 0 to MARS_JQ_GROUPS - 1
 * \param[in] fence_ea		- fence to count the jobs on, or 0
 * \param[in] flags		- MARS_JQ_SUBMIT_*, for every job
 * \return as mars_jq_submit()
 */
int mars_jq_submit_list(const struct mars_jq_id *id, const struct mars_job *const *jobs,
			uint32_t count, uint8_t group, uint64_t fence_ea, uint32_t flags);

/**
 * \brief <b>[host]</b> Orders the jobs of the groups in group_mask.
 *
 * Jobs of those groups submitted after the barrier start only once all jobs of those groups
 * submitted before it finished. Only MARS_JQ_SUBMIT_TRY applies to flags.
 */
int mars_jq_barrier(const struct mars_jq_id *id, uint16_t group_mask, uint32_t flags);

/**
 * \brief <b>[host]</b> Drops the programs and read-only data the modules cached.
 *
 * Jobs submitted after it load them from main memory again. Only MARS_JQ_SUBMIT_TRY applies to
 * flags.
 */
int mars_jq_invalidate(const struct mars_jq_id *id, uint32_t flags);

/**
 * \brief <b>[host]</b> Creates a fence, which counts the jobs submitted with it.
 */
int mars_jq_fence_create(uint64_t *fence_ea_ret);

/**
 * \brief <b>[host]</b> Frees a fence. No job submitted with it may still run.
 */
int mars_jq_fence_destroy(uint64_t fence_ea);

/**
 * \brief <b>[host]</b> Waits until every job submitted with the fence so far finished.
 */
int mars_jq_fence_wait(uint64_t fence_ea);

/**
 * \brief <b>[host]</b> Like mars_jq_fence_wait(), but returns MARS_ERROR_BUSY at once while a job
 * submitted with the fence has not finished.
 */
int mars_jq_fence_try_wait(uint64_t fence_ea);

/**
 * \brief <b>[host]</b> Like mars_jq_fence_wait(), but gives up after usec microseconds.
 *
 * It watches the fence for about 20 microseconds before it sleeps, so it may return that much
 * later than usec. With usec 0 it is mars_jq_fence_try_wait(); a usec too large to count, such as
 * UINT64_MAX, waits as long as mars_jq_fence_wait().
 *
 * \return
 *	MARS_SUCCESS		- every job submitted with the fence so far finished
 * \n	MARS_ERROR_BUSY		- a job submitted with the fence had not finished after usec
 * \n	MARS_ERROR_NULL		- fence_ea is 0
 * \n	MARS_ERROR_ALIGN	- fence_ea is not aligned
 */
int mars_jq_fence_wait_timeout(uint64_t fence_ea, uint64_t usec);

/**
 * \brief <b>[host]</b> Reads how many jobs counted on the fence failed, and the first error.
 *
 * A job fails when it calls mars_job_fail(), or with MARS_ERROR_LIMIT when the module could not
 * fit it in LS and did not run it. It still counts as finished. The count and the error are of
 * all jobs the fence counted since it was made: read them once mars_jq_fence_wait() returned,
 * and the jobs it waited for are in them.
 *
 * \param[in] fence_ea		- the fence
 * \param[out] count		- jobs that failed
 * \param[out] error		- what the first of them failed with, 0 when none did; may be NULL
 * \return
 *	MARS_SUCCESS		- count and error read
 * \n	MARS_ERROR_NULL		- fence_ea or count is 0
 * \n	MARS_ERROR_ALIGN	- fence_ea is not aligned
 */
int mars_jq_fence_failed(uint64_t fence_ea, uint32_t *count, int32_t *error);

/**
 * \brief <b>[host]</b> Makes a job program from a job's SPU ELF.
 *
 * The program's loadable segments are copied and relocated to where the modules run them, so
 * the ELF image may be freed afterwards. Put the returned address in the program_ea of the job
 * descriptors that run it.
 *
 * The ELF must be linked from LS address 0 with its relocations kept and its symbols, as
 * JOB_LDFLAGS in spu_rules links it: not stripped. Any code can be relocated, addresses in
 * initialized data included; addresses in main memory cannot.
 *
 * Nothing outside the elf_size bytes from elf_image is read: an ELF cut short is refused.
 *
 * The program runs at the start of the LS a job has: mars_job_program_create_at() with an
 * ls_offset of 0.
 *
 * \param[in] elf_image		- the job's ELF
 * \param[in] elf_size		- its size in bytes
 * \param[out] program_ea_ret	- the program
 * \return
 *	MARS_SUCCESS		- the program can run
 * \n	MARS_ERROR_NULL		- elf_image or program_ea_ret is NULL
 * \n	MARS_ERROR_LIMIT	- the program and its bss do not fit in MARS_JOB_LS_MAX
 * \n	MARS_ERROR_FORMAT	- not an SPU ELF a job can run, or one that cannot be relocated
 * \n	MARS_ERROR_MEMORY	- not enough memory for the program
 */
int mars_job_program_create(const void *elf_image, uint32_t elf_size, uint64_t *program_ea_ret);

/**
 * \brief <b>[host]</b> Makes a job program from a job's SPU ELF, to run ls_offset bytes into the
 * LS a job has.
 *
 * As mars_job_program_create(), but the program runs ls_offset bytes into the MARS_JOB_LS_MAX
 * bytes of LS a job has: a job's buffers, scratch, stack and read-only data share what the
 * program leaves from ls_offset on. Programs made at offsets where they do not overlap can lie
 * side by side, in the program area of a queue (see mars_jq_create()).
 *
 * \param[in] elf_image		- the job's ELF
 * \param[in] elf_size		- its size in bytes
 * \param[in] ls_offset		- where the program runs, from the start of a job's LS: a
 *				  multiple of 128
 * \param[out] program_ea_ret	- the program
 * \return
 *	MARS_SUCCESS		- the program can run
 * \n	MARS_ERROR_NULL		- elf_image or program_ea_ret is NULL
 * \n	MARS_ERROR_ALIGN	- ls_offset is not a multiple of 128
 * \n	MARS_ERROR_LIMIT	- the program and its bss do not fit in MARS_JOB_LS_MAX from ls_offset
 * \n	MARS_ERROR_FORMAT	- not an SPU ELF a job can run, or one that cannot be relocated
 * \n	MARS_ERROR_MEMORY	- not enough memory for the program
 */
int mars_job_program_create_at(const void *elf_image, uint32_t elf_size, uint32_t ls_offset,
			       uint64_t *program_ea_ret);

/**
 * \brief <b>[host]</b> Frees a job program. No job running it may still be in a queue.
 *
 * Modules keep a program's text loaded for later jobs, by its address and when it was made: a
 * program made later at the same address is not taken for this one.
 */
int mars_job_program_destroy(uint64_t program_ea);

#ifdef __cplusplus
	}
#endif

#endif /* __MARS_JQ_H__ */
