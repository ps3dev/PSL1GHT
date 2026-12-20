#ifndef __MARS_JOB_TYPES_H__
#define __MARS_JOB_TYPES_H__

#include <stdint.h>

/*
 * A job is a short SPU program run once on a set of inputs. It is described by a job descriptor
 * in main memory: a 48-byte header, then the job's DMA entries (inputs first, read-only data
 * after them), then data of the job's own, which the job reads from its descriptor.
 *
 * The program comes from marsJobProgramCreate(), made from an SPU ELF linked from LS address
 * 0 with its relocations kept (JOB_LDFLAGS in spu_rules), marsJobMain as its entry: it is
 * relocated to where the modules run it when the program is made. Before the job starts its inputs are in one
 * LS buffer, back to back, and each read-only entry is in a buffer of its own. Read-only data
 * stays cached on the SPU for jobs that name the same addresses and sizes, until
 * marsJqInvalidate().
 */

#define MARS_JOB_ALIGN				16
#define MARS_JOB_ALIGN_MASK			0xf
#define MARS_JOB_SIZE_MIN			64	/* header and two entries */
#define MARS_JOB_SIZE_MAX			512	/* the header and up to 58 entries with data */
#define MARS_JOB_HEADER_SIZE		48

#define MARS_JOB_RO_MAX				4	/* read-only entries per job */
#define MARS_JOB_DMA_SIZE_MAX		16384	/* bytes per input entry */

/* LS a job runs in, at the top of LS: its program and bss, its buffers, scratch, stack and
 * read-only data together. Below it lie the kernel, the job queue module and the descriptors
 * of the job running and the next. */
#define MARS_JOB_LS_MAX				0x3a200
#define MARS_JOB_STACK_SIZE_DEFAULT	0x2000

/* first of the two tags of jobs' output DMA (marsJobEnv.dma_tag), which the module waits for
 * after the job returned: these and tags 29 to 31 belong to the module and kernel, the job may use
 * any other */
#define MARS_JOB_DMA_TAG			1
#define MARS_JOB_DMA_TAGS			2

/* job header flags */
#define MARS_JOB_FLAG_NONE			0x0
#define MARS_JOB_FLAG_INOUT			0x1	/* outputs go to the input buffer: no out_size */

#ifdef __cplusplus
extern "C" {
#endif

/*
 * One DMA entry, in the MFC list element format: the upper 32 bits come from dma_ea_high. The
 * entries live in a descriptor's uint64_t data, so they may alias it.
 */
typedef struct _mars_job_dma {
	uint32_t size;
	uint32_t eal;
} __attribute__((may_alias)) marsJobDma;

typedef struct _mars_job_header {
	uint64_t program_ea;	/* from marsJobProgramCreate() */
	uint32_t size;			/* descriptor bytes: multiple of 16, MIN..MAX */
	uint32_t flags;			/* MARS_JOB_FLAG_* */
	uint32_t dma_ea_high;	/* upper 32 bits of every input and read-only address */
	uint16_t num_in;		/* input entries, first in the descriptor's data */
	uint16_t num_ro;		/* read-only entries, after the inputs */
	uint32_t in_size;		/* LS input buffer bytes: at least the inputs' sizes together */
	uint32_t out_size;		/* LS output buffer bytes, multiple of 16 */
	uint32_t scratch_size;	/* LS scratch buffer bytes, multiple of 16 */
	uint32_t stack_size;	/* LS stack bytes, multiple of 16: 0 for MARS_JOB_STACK_SIZE_DEFAULT */
	uint32_t reserved[2];
} __attribute__((aligned(MARS_JOB_ALIGN))) marsJobHeader;

/* a job descriptor of any size: data holds the DMA entries, then the job's own data */
typedef struct _mars_job {
	marsJobHeader header;
	uint64_t data[];
} __attribute__((aligned(MARS_JOB_ALIGN))) marsJob;

/*
 * Declares a job descriptor type of a fixed size, a multiple of 16 bytes from MARS_JOB_SIZE_MIN to
 * MARS_JOB_SIZE_MAX: MARS_JOB_TYPE(my_job, 192) declares struct my_job.
 */
#define MARS_JOB_TYPE(name, bytes)										\
	struct name {														\
		marsJobHeader header;									\
		uint64_t data[((bytes) - MARS_JOB_HEADER_SIZE) / 8];			\
	} __attribute__((aligned(MARS_JOB_ALIGN)))

/* the DMA entries of a job descriptor: inputs from 0, read-only data from header.num_in */
#define MARS_JOB_DMA(job)		((marsJobDma *)(job)->data)

/* the job's own data, after its DMA entries */
#define MARS_JOB_USER_DATA(job)												\
	((void *)&(job)->data[(job)->header.num_in + (job)->header.num_ro])

/*
 * Fills a DMA entry: a multiple of 16 bytes from a 16-byte aligned address. An input entry is
 * also at most MARS_JOB_DMA_SIZE_MAX bytes; a read-only entry may be larger.
 * Returns 0, or -1 when size or address break those rules.
 */
static inline int marsJobDmaSet(marsJobDma *dma, uint32_t size, uint64_t ea)
{
	if ((size | (uint32_t)ea) & 0xf)
		return -1;

	dma->size = size;
	dma->eal = (uint32_t)ea;
	return 0;
}

#ifdef __cplusplus
	}
#endif

#endif /* __MARS_JOB_TYPES_H__ */
