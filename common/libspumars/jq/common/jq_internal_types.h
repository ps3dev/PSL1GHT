#ifndef __MARS_JQ_INTERNAL_TYPES_H__
#define __MARS_JQ_INTERNAL_TYPES_H__

#include <stdint.h>

#include "mars/error.h"
#include "mars/workload_types.h"
#include "mars/jq_types.h"
#include "mars/job_types.h"

#define MARS_JQ_MODULE_NAME					"MARS JOB"

#define MARS_JQ_CONTEXT_SIZE				MARS_WORKLOAD_CONTEXT_SIZE
#define MARS_JQ_CONTEXT_ALIGN				MARS_WORKLOAD_CONTEXT_ALIGN

#define MARS_JQ_LINE_SIZE					128
#define MARS_JQ_ALIGN						128
#define MARS_JQ_BATCH_MAX					MARS_JQ_JOBS_PER_TAKE_MAX	/* jobs a module takes at once */
#define MARS_JQ_JOBS_PER_TAKE_DEFAULT		2

/*
 * The job queue lives in main memory, one cache line per party that writes it, so that a
 * module's lock-line reservation on one is not lost to writes meant for another:
 *
 *   config	written once by marsJqCreate(), read by everyone
 *   tail	submitters claim commands here
 *   head	modules take commands here, and say when they are idle or the host waits for room
 *   group	jobs of each group that finished, for barriers, and modules waiting for them
 *   held	areas, one per module, for the jobs a module leaves when it waits for a barrier off
 *		its SPU
 *
 * then the ring of depth commands.
 *
 * The ring is a bounded queue of many producers and many consumers in which every command
 * carries a sequence number. A command at position pos is free for a submitter when its seq is
 * pos, holds a command for the modules when its seq is pos + 1, and is free again for the
 * submitter one lap later when a module has set its seq to pos + depth. A submitter claims pos by
 * moving tail from pos to pos + 1, writes the command, and only then stores seq; a module claims
 * the commands it read by moving head in one lock-line update. Positions are 32-bit and wrap.
 *
 * Barriers: the module that takes a job of group g counts it in taken[g] and hands it the gate
 * gate[g], in the same update that moves head, so in the order of the ring. A barrier sets gate[g]
 * to taken[g] for its groups. A job starts once done[g] reached its gate: the jobs of g taken
 * after a barrier cannot start before that, so done[g] reaching gate[g] means every job of g
 * before the barrier finished. The counters are 16-bit and compared by their difference, which must
 * stay below 32768: a gate that falls MARS_JQ_GATE_REACH behind taken[g] is moved up to that
 * distance. That orders nothing: of the jobs taken, only those the modules hold are not done, a
 * few dozen at most, so every job that far back finished already.
 *
 * A module whose job waits for its gate watches done for a while, then leaves its SPU: in the
 * update that reads done it sets its bit in waiting[g] and lowers wake_at[g] to its gate, and it
 * keeps the jobs it holds in its held area. The module whose job brings done[g] to wake_at[g]
 * moves the bits of waiting[g] to ready in that update and signals those modules; one whose gate
 * is still shut waits again.
 *
 * Jobs held are not bound to the module that took them: once signalled it may get no SPU for
 * long, while another workload has them all. So a module on its SPU takes the jobs held under a
 * bit of ready, before any from the ring, by clearing the bit; and one about to leave at a gate
 * while ready has a bit takes those jobs, leaves its own under that bit, now in waiting[g], and
 * keeps its SPU. In the same update the two modules swap held areas, which area names: the jobs
 * taken then lie in an area no other module writes, and those left in the other's. A module back
 * on an SPU looks under its own bit first, in waiting and ready, and finds nothing there when
 * another took its jobs. It has no bit set from then on, and only then writes its area. The jobs
 * of an area stay together, in the order of the ring: none waits for one behind it.
 *
 * Idle modules: a module sets its bit in idle and then looks at the ring again before it waits
 * for its workload signal; a submitter stores a command and then, after a full barrier, takes the
 * idle bits and signals those modules. A module that finds a command after setting its bit clears
 * the bit itself; a signal it then receives as well only makes it look at the ring once more.
 */

/* how far a group's gate may fall behind the jobs of the group taken */
#define MARS_JQ_GATE_REACH					0x4000

/* mars_jq_command.type */
#define MARS_JQ_COMMAND_JOB					1
#define MARS_JQ_COMMAND_BARRIER				2
#define MARS_JQ_COMMAND_INVALIDATE			3

/* mars_jq_command.flags */
#define MARS_JQ_COMMAND_FLAG_EXCLUSIVE		0x1
#define MARS_JQ_COMMAND_FLAG_COPY			0x2		/* job_ea is a copy of the queue's */

#define MARS_JQ_COMMAND_SIZE				32
#define MARS_JQ_COMMANDS_PER_LINE			(MARS_JQ_LINE_SIZE / MARS_JQ_COMMAND_SIZE)

/* mars_jq_head.exit */
#define MARS_JQ_EXIT_OFF					0
#define MARS_JQ_EXIT_ON						1

struct mars_jq_command {
	uint32_t seq;
	uint8_t type;			/* MARS_JQ_COMMAND_* */
	uint8_t flags;			/* MARS_JQ_COMMAND_FLAG_* */
	uint16_t group;			/* JOB: its group; BARRIER: mask of groups */
	uint64_t job_ea;		/* JOB: the job descriptor */
	uint64_t fence_ea;		/* JOB: fence to count the job on when it finished, or 0 */
	uint32_t job_size;		/* JOB: the descriptor's size */
	uint32_t pad;
} __attribute__((aligned(16)));

struct mars_jq_config {
	uint64_t mars_context_ea;
	uint64_t ring_ea;
	uint32_t depth;
	uint32_t program_area;	/* marsJqParams.program_area */
	uint8_t num_spus;
	uint8_t jobs_per_take;
	uint8_t flags;			/* MARS_JQ_FLAG_* */
	uint8_t pad;
	uint16_t workload_id[MARS_JQ_SPUS_MAX];
	uint8_t name[MARS_JQ_NAME_LEN_MAX + 1];
	uint8_t pad2[2];
	uint64_t copies_ea;		/* the descriptor copies, or 0 for none */
	uint32_t copy_count;
	uint32_t copy_stride;	/* bytes from one copy to the next, a multiple of 128 */
	uint32_t copy_size;		/* marsJqParams.copy_size */
} __attribute__((aligned(MARS_JQ_LINE_SIZE)));

struct mars_jq_tail {
	uint32_t tail;			/* next position a submitter claims */
	uint32_t closing;		/* set by destroy: submits are refused */
	uint32_t submitting;	/* submits between their look at closing and their command stored */
	uint32_t copy_next;		/* the copy a submit looks at first: each takes the next */
} __attribute__((aligned(MARS_JQ_LINE_SIZE)));

struct mars_jq_head {
	uint32_t head;			/* next position a module takes */
	uint32_t idle;			/* bit per module waiting for a command to come */
	uint32_t host_wait;		/* host threads asleep on head for room in the ring */
	uint32_t exit;			/* MARS_JQ_EXIT_*: modules finish once the ring is empty */
	uint32_t generation;	/* invalidations taken: cached programs and data of an older are void */
	uint32_t pad[3];
	uint16_t taken[MARS_JQ_GROUPS];	/* jobs of each group taken */
	uint16_t gate[MARS_JQ_GROUPS];	/* done count a job of the group taken now waits for */
} __attribute__((aligned(MARS_JQ_LINE_SIZE)));

struct mars_jq_group {
	uint16_t done[MARS_JQ_GROUPS];		/* jobs of each group that finished */
	uint16_t wake_at[MARS_JQ_GROUPS];	/* lowest gate of a module waiting for the group */
	uint8_t waiting[MARS_JQ_GROUPS];	/* bit per module waiting for the group off its SPU */
	uint8_t area[MARS_JQ_SPUS_MAX];		/* the held area each module has */
	uint8_t ready;						/* bit per module whose held jobs any module may take */
} __attribute__((aligned(MARS_JQ_LINE_SIZE)));

/* the jobs a module leaves when it waits off its SPU: the modules' own layout */
#define MARS_JQ_HELD_SIZE					256

struct mars_jq_held {
	uint8_t data[MARS_JQ_HELD_SIZE];
} __attribute__((aligned(MARS_JQ_LINE_SIZE)));

struct mars_jq {
	struct mars_jq_config config;
	struct mars_jq_tail tail;
	struct mars_jq_head head;
	struct mars_jq_group group;
	struct mars_jq_held held[MARS_JQ_SPUS_MAX];
} __attribute__((aligned(MARS_JQ_ALIGN)));

#define MARS_JQ_FENCE_SIZE					128
#define MARS_JQ_FENCE_ALIGN					128
#define MARS_JQ_FENCE_ALIGN_MASK			0x7f

/*
 * A fence counts the jobs submitted with it and the jobs of those that finished. A host thread that
 * sleeps on done says so in sleep: the number of sleeping threads, and the lowest count of done
 * one of them waits for. A module adds to done with a lock-line update that also reads sleep, and
 * signals the host only when a thread sleeps and done reached that count.
 */
#define MARS_JQ_FENCE_SLEEP(threads, wake)	(((uint64_t)(threads) << 32) | (uint32_t)(wake))
#define MARS_JQ_FENCE_SLEEP_THREADS(sleep)	((uint32_t)((sleep) >> 32))
#define MARS_JQ_FENCE_SLEEP_WAKE(sleep)		((uint32_t)(sleep))

struct mars_jq_fence {
	uint32_t done;			/* jobs finished: the watch point of waiting host threads */
	uint32_t submitted;		/* jobs submitted with the fence */
	uint64_t sleep;			/* MARS_JQ_FENCE_SLEEP(): host threads asleep on done, and for what */
	uint32_t failed;		/* of done, jobs that failed: marsJobFail(), or not run */
	int32_t error;			/* what the first of them failed with: read with failed, at once */
	uint32_t pad[26];
} __attribute__((aligned(MARS_JQ_FENCE_ALIGN)));

/*
 * Descriptor copies: a submit with MARS_JQ_SUBMIT_COPY takes a free copy once it has claimed its
 * position in the ring, and the module that runs the job frees it once the job finished, before it
 * counts the job on the fence: a host thread that waited for the fence finds its copies free. A
 * copy is in use while the first word of its header's reserved is not 0; that word is not copied.
 *
 * A copy is in use from its submit until its job finished: while the command waits in the ring,
 * depth at most, and while a module holds the job, as many as its batch holds and the job whose
 * output is on its way. With that many copies a submit that claimed a position finds one free.
 */
#define MARS_JQ_COPY_MARK(job)				((job)->header.reserved[0])
#define MARS_JQ_COPY_COUNT(depth, num_spus)	((depth) + (num_spus) * (MARS_JQ_BATCH_MAX + 2))

/* the per-module workload context */
struct mars_jq_context {
	uint8_t workload_reserved[MARS_WORKLOAD_RESERVED_SIZE];
	uint64_t jq_ea;			/* the job queue the module runs */
	uint8_t index;			/* the module's bit in mars_jq_head.idle */
	uint8_t pad[MARS_JQ_CONTEXT_SIZE - MARS_WORKLOAD_RESERVED_SIZE - sizeof(uint64_t) -
		    sizeof(uint8_t)];
} __attribute__((aligned(MARS_JQ_CONTEXT_ALIGN)));

/*
 * A job program: its image is the program's loadable segments, linked from LS address 0 and
 * relocated to base, MARS_JQ_LS_PROGRAM and the offset given to marsJobProgramCreate(), in
 * the allocation after this header. The first text_size bytes are never written by the job,
 * so a module that still holds them loads only the rest. bss_size bytes after the image are
 * zeroed before each run.
 */
#define MARS_JOB_PROGRAM_HEADER_SIZE		128
#define MARS_JOB_PROGRAM_ALIGN				128

struct mars_job_program {
	uint64_t image_ea;
	uint32_t image_size;	/* multiple of 16 */
	uint32_t text_size;		/* multiple of 16, at most image_size */
	uint32_t bss_size;		/* multiple of 16 */
	uint32_t entry;			/* LS address of marsJobMain */
	uint32_t base;			/* LS address the image is loaded at, a multiple of 128 */
	uint32_t stamp;			/* when it was made: tells programs made at one address apart */
	uint8_t pad[MARS_JOB_PROGRAM_HEADER_SIZE - sizeof(uint64_t) - 6 * sizeof(uint32_t)];
} __attribute__((aligned(MARS_JOB_PROGRAM_ALIGN)));

/*
 * Local storage of a module:
 *
 *   0x00000	kernel
 *   0x02a00	module text, data and bss, its stack a part of the bss: spu/Makefile fails the
 *		build when the module reaches META, and prints the room left below it
 *   META	what the module keeps loaded across runs: survives as long as no other module ran
 *   JOB	two descriptor slots, MARS_JOB_SIZE_MAX bytes each: the running job's and the next's
 *   PROGRAM	the job's program and bss at its offset, or the queue's program area, then
 *		up to 3 slots of in and out buffers, as many as fit (see
 *		mars_jq_ls_job_need), then scratch
 *   ...	free
 *		the job's stack
 *   top	the job's read-only data, entry 0 highest
 */
#define MARS_JQ_LS_MODULE_STACK_SIZE		0x400
#define MARS_JQ_LS_TOP						0x40000
#define MARS_JQ_LS_PROGRAM					(MARS_JQ_LS_TOP - MARS_JOB_LS_MAX)
#define MARS_JQ_LS_JOB						(MARS_JQ_LS_PROGRAM - 2 * MARS_JOB_SIZE_MAX)
#define MARS_JQ_LS_META						(MARS_JQ_LS_JOB - MARS_JQ_LS_META_SIZE)
#define MARS_JQ_LS_META_SIZE				0x100

#define MARS_JQ_LS_ALIGN					128
#define MARS_JQ_LS_ROUND(size)				(((size) + MARS_JQ_LS_ALIGN - 1) & ~(MARS_JQ_LS_ALIGN - 1))

/*
 * The LS from MARS_JQ_LS_PROGRAM on that a job's buffers start after: the queue's program area,
 * or without one the end of the job's program. A program past the area is refused by a size
 * past what a job has.
 */
static inline uint32_t mars_jq_ls_programs(const struct mars_job_program *program,
					   uint32_t program_area)
{
	uint32_t end = MARS_JQ_LS_ROUND(program->base - MARS_JQ_LS_PROGRAM + program->image_size +
					program->bss_size);

	if (!program_area)
		return end;
	return end <= program_area ? program_area : MARS_JOB_LS_MAX + 1;
}

/* what a job takes of LS from MARS_JQ_LS_PROGRAM on: a module runs only jobs it fits in */
static inline uint32_t mars_jq_ls_job_need(const struct mars_job_program *program,
					   uint32_t program_area,
					   const marsJobHeader *header,
					   const marsJobDma *ro)
{
	uint32_t i, need;

	need = mars_jq_ls_programs(program, program_area) +
	       MARS_JQ_LS_ROUND(header->in_size) +
	       MARS_JQ_LS_ROUND(header->out_size) +
	       MARS_JQ_LS_ROUND(header->scratch_size) +
	       (header->stack_size ? header->stack_size : MARS_JOB_STACK_SIZE_DEFAULT);

	for (i = 0; i < header->num_ro; i++)
		need += MARS_JQ_LS_ROUND(ro[i].size);

	return need;
}

#define MARS_JQ_LS_JOB_MAX					MARS_JOB_LS_MAX

/*
 * What submit checks of a descriptor before it looks at the program: MARS_SUCCESS, or what it
 * refuses the job with. The caller then checks with mars_jq_ls_job_need() that the job fits
 * with its program, whose header it has where it can read it: on the host in place, on an SPU
 * a copy in LS.
 */
static inline int mars_jq_job_check(const marsJob *job)
{
	const marsJobHeader *header = &job->header;
	const marsJobDma *dma = MARS_JOB_DMA(job);
	uint32_t i, in_size = 0;

	if (header->size < MARS_JOB_SIZE_MIN || header->size > MARS_JOB_SIZE_MAX ||
	    (header->size & MARS_JOB_ALIGN_MASK))
		return MARS_ERROR_FORMAT;
	if (!header->program_ea)
		return MARS_ERROR_FORMAT;
	if (header->flags & ~MARS_JOB_FLAG_INOUT)
		return MARS_ERROR_FORMAT;
	if ((header->flags & MARS_JOB_FLAG_INOUT) && header->out_size)
		return MARS_ERROR_FORMAT;
	if (header->num_ro > MARS_JOB_RO_MAX)
		return MARS_ERROR_FORMAT;
	if (MARS_JOB_HEADER_SIZE + sizeof(marsJobDma) *
	    (header->num_in + header->num_ro) > header->size)
		return MARS_ERROR_FORMAT;
	if ((header->in_size | header->out_size | header->scratch_size | header->stack_size) & 0xf)
		return MARS_ERROR_FORMAT;

	/* inputs land back to back by one list DMA: each a multiple of 16 bytes, at most 16 KB */
	for (i = 0; i < header->num_in; i++) {
		if (!dma[i].size || dma[i].size > MARS_JOB_DMA_SIZE_MAX ||
		    ((dma[i].size | dma[i].eal) & 0xf))
			return MARS_ERROR_FORMAT;
		in_size += dma[i].size;
	}
	if (in_size > header->in_size)
		return MARS_ERROR_FORMAT;

	/* read-only data is moved in 16-byte blocks of any number */
	for (; i < header->num_in + header->num_ro; i++) {
		if (!dma[i].size || ((dma[i].size | dma[i].eal) & 0xf))
			return MARS_ERROR_FORMAT;
		if (dma[i].size > MARS_JQ_LS_JOB_MAX)
			return MARS_ERROR_LIMIT;
	}

	/* each size on its own first: a sum of sizes past LS could wrap around to a small one */
	if (header->in_size > MARS_JQ_LS_JOB_MAX || header->out_size > MARS_JQ_LS_JOB_MAX ||
	    header->scratch_size > MARS_JQ_LS_JOB_MAX || header->stack_size > MARS_JQ_LS_JOB_MAX)
		return MARS_ERROR_LIMIT;

	if (header->program_ea & (MARS_JOB_PROGRAM_ALIGN - 1))
		return MARS_ERROR_ALIGN;

	return MARS_SUCCESS;
}

#endif /* __MARS_JQ_INTERNAL_TYPES_H__ */
