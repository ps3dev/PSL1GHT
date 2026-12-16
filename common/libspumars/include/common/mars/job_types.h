#ifndef __MARS_JOB_TYPES_H__
#define __MARS_JOB_TYPES_H__

#include <stdint.h>

/*
 * A job is a short SPU program run once on a set of inputs. It is described by a job descriptor
 * in main memory: a 48-byte header, then the job's DMA entries (inputs first, read-only data
 * after them), then data of the job's own, which the job reads from its descriptor.
 *
 * The program comes from mars_job_program_create(). Before the job starts its inputs are in one
 * LS buffer, each entry rounded up to 16 bytes, and each read-only entry is in a buffer of its own.
 * Read-only data stays cached on the SPU for jobs that name the same address and size, until
 * mars_jq_invalidate().
 */

#define MARS_JOB_ALIGN				16
#define MARS_JOB_ALIGN_MASK			0xf
#define MARS_JOB_SIZE_MIN			64	/* header and two entries */
#define MARS_JOB_SIZE_MAX			1024
#define MARS_JOB_HEADER_SIZE		48

#define MARS_JOB_RO_MAX				4	/* read-only entries per job */
#define MARS_JOB_DMA_SIZE_MAX		16384	/* bytes per input entry */

/* job header flags */
#define MARS_JOB_FLAG_NONE			0x0
#define MARS_JOB_FLAG_INOUT			0x1	/* outputs go to the input buffer: no out_size */

#ifdef __cplusplus
extern "C" {
#endif

/* one DMA entry, in the MFC list element format: the upper 32 bits come from dma_ea_high */
struct mars_job_dma {
	uint32_t size;
	uint32_t eal;
};

struct mars_job_header {
	uint64_t program_ea;	/* from mars_job_program_create() */
	uint32_t size;			/* descriptor bytes: multiple of 16, MIN..MAX */
	uint32_t flags;			/* MARS_JOB_FLAG_* */
	uint32_t dma_ea_high;	/* upper 32 bits of every input and read-only address */
	uint16_t num_in;		/* input entries, first in the descriptor's data */
	uint16_t num_ro;		/* read-only entries, after the inputs */
	uint32_t in_size;		/* LS input buffer bytes: the inputs, each rounded up to 16 */
	uint32_t out_size;		/* LS output buffer bytes, multiple of 16 */
	uint32_t scratch_size;	/* LS scratch buffer bytes, multiple of 16 */
	uint32_t stack_size;	/* LS stack bytes, multiple of 16: 0 for the default */
	uint32_t reserved[2];
} __attribute__((aligned(MARS_JOB_ALIGN)));

/* a job descriptor of any size: data holds the DMA entries, then the job's own data */
struct mars_job {
	struct mars_job_header header;
	uint64_t data[];
} __attribute__((aligned(MARS_JOB_ALIGN)));

/* a job descriptor type of a fixed size, e.g. MARS_JOB_TYPE(mars_job128, 128) */
#define MARS_JOB_TYPE(name, bytes)										\
	struct name {														\
		struct mars_job_header header;									\
		uint64_t data[((bytes) - MARS_JOB_HEADER_SIZE) / 8];			\
	} __attribute__((aligned(MARS_JOB_ALIGN)))

MARS_JOB_TYPE(mars_job64, 64);
MARS_JOB_TYPE(mars_job128, 128);
MARS_JOB_TYPE(mars_job256, 256);

/* the DMA entries of a job descriptor: inputs from 0, read-only data from header.num_in */
#define MARS_JOB_DMA(job)		((struct mars_job_dma *)(job)->data)

/* the job's own data, after its DMA entries */
#define MARS_JOB_USER_DATA(job)												\
	((void *)&(job)->data[(job)->header.num_in + (job)->header.num_ro])

/*
 * Fills a DMA entry. The MFC moves 1, 2, 4 or 8 bytes from an address of that alignment, or a
 * multiple of 16 bytes up to MARS_JOB_DMA_SIZE_MAX from a 16-byte aligned address.
 * Returns 0, or -1 when size or address break those rules.
 */
static inline int mars_job_dma_set(struct mars_job_dma *dma, uint32_t size, uint64_t ea)
{
	uint32_t align = size < 16 ? size : 16;

	if (size > MARS_JOB_DMA_SIZE_MAX)
		return -1;
	if (size < 16 ? (size & (size - 1)) : (size & 0xf))
		return -1;
	if (size && (ea & (align - 1)))
		return -1;

	dma->size = size;
	dma->eal = (uint32_t)ea;
	return 0;
}

#ifdef __cplusplus
	}
#endif

#endif /* __MARS_JOB_TYPES_H__ */
