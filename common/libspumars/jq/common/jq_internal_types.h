#ifndef __MARS_JQ_INTERNAL_TYPES_H__
#define __MARS_JQ_INTERNAL_TYPES_H__

#include <stdint.h>

#include "mars/workload_types.h"
#include "mars/jq_types.h"

#define MARS_JQ_MODULE_NAME					"MARS JOB"

#define MARS_JQ_CONTEXT_SIZE				MARS_WORKLOAD_CONTEXT_SIZE
#define MARS_JQ_CONTEXT_ALIGN				MARS_WORKLOAD_CONTEXT_ALIGN

#define MARS_JQ_LINE_SIZE					128
#define MARS_JQ_ALIGN						128
#define MARS_JQ_MAX_JOBS_PER_SPU_DEFAULT	4

/*
 * The job queue lives in main memory, one cache line per party that writes it, so that a
 * module's lock-line reservation on one is not lost to writes meant for another:
 *
 *   config	written once by mars_jq_create(), read by everyone
 *   tail	submitters reserve commands here
 *   head	modules take commands here, and say when they are idle or the host waits for room
 *   group	jobs of each group taken and finished, for barriers
 *
 * then the ring of depth commands.
 *
 * The ring is a bounded queue of many producers and many consumers in which every command
 * carries a sequence number. A command at position pos is free for a submitter when its seq is
 * pos, holds a command for the modules when its seq is pos + 1, and is free again for the
 * submitter one lap later when a module has set its seq to pos + depth. A submitter claims pos by
 * moving tail from pos to pos + 1, writes the command, and only then stores seq; a module
 * likewise claims a command by moving head. Positions are 32-bit and wrap.
 */

/* mars_jq_command.type */
#define MARS_JQ_COMMAND_JOB					1
#define MARS_JQ_COMMAND_BARRIER				2
#define MARS_JQ_COMMAND_INVALIDATE			3

/* mars_jq_command.flags */
#define MARS_JQ_COMMAND_FLAG_EXCLUSIVE		0x1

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
	uint64_t reserved;
} __attribute__((aligned(16)));

struct mars_jq_config {
	uint64_t mars_context_ea;
	uint64_t ring_ea;
	uint32_t depth;
	uint8_t num_spus;
	uint8_t max_jobs_per_spu;
	uint8_t flags;			/* MARS_JQ_FLAG_* */
	uint8_t pad;
	uint16_t workload_id[MARS_JQ_SPUS_MAX];
	uint8_t name[MARS_JQ_NAME_LEN_MAX + 1];
} __attribute__((aligned(MARS_JQ_LINE_SIZE)));

struct mars_jq_tail {
	uint32_t tail;			/* next position a submitter claims */
} __attribute__((aligned(MARS_JQ_LINE_SIZE)));

struct mars_jq_head {
	uint32_t head;			/* next position a module takes */
	uint32_t idle;			/* bit per module waiting for a command to come */
	uint32_t host_wait;		/* host threads asleep on head for room in the ring */
	uint32_t exit;			/* MARS_JQ_EXIT_*: modules finish once the ring is empty */
} __attribute__((aligned(MARS_JQ_LINE_SIZE)));

struct mars_jq_group {
	uint32_t taken[MARS_JQ_GROUPS];	/* jobs of the group modules took */
	uint32_t done[MARS_JQ_GROUPS];	/* jobs of the group that finished */
} __attribute__((aligned(MARS_JQ_LINE_SIZE)));

struct mars_jq {
	struct mars_jq_config config;
	struct mars_jq_tail tail;
	struct mars_jq_head head;
	struct mars_jq_group group;
} __attribute__((aligned(MARS_JQ_ALIGN)));

#define MARS_JQ_FENCE_SIZE					128
#define MARS_JQ_FENCE_ALIGN					128
#define MARS_JQ_FENCE_ALIGN_MASK			0x7f

/*
 * A fence counts the jobs submitted with it and the jobs of those that finished. A module adds
 * to done with a lock-line update that also reads host_wait, and signals the host only when a
 * host thread sleeps on the fence.
 */
struct mars_jq_fence {
	uint32_t done;			/* jobs finished: the watch point of waiting host threads */
	uint32_t host_wait;		/* host threads asleep on done */
	uint32_t submitted;		/* jobs submitted with the fence */
	uint32_t pad[29];
} __attribute__((aligned(MARS_JQ_FENCE_ALIGN)));

/* the per-module workload context */
struct mars_jq_context {
	uint8_t workload_reserved[MARS_WORKLOAD_RESERVED_SIZE];
	uint64_t jq_ea;			/* the job queue the module runs */
	uint8_t index;			/* the module's bit in mars_jq_head.idle */
	uint8_t pad[MARS_JQ_CONTEXT_SIZE - MARS_WORKLOAD_RESERVED_SIZE - sizeof(uint64_t) -
		    sizeof(uint8_t)];
} __attribute__((aligned(MARS_JQ_CONTEXT_ALIGN)));

/*
 * A job program: its image is the program's loadable segments as linked from LS address 0, in
 * the allocation after this header. bss_size bytes after the image are zeroed before each run.
 */
#define MARS_JOB_PROGRAM_HEADER_SIZE		128
#define MARS_JOB_PROGRAM_ALIGN				128

struct mars_job_program {
	uint64_t image_ea;
	uint32_t image_size;	/* multiple of 16 */
	uint32_t bss_size;
	uint32_t entry;			/* LS offset of mars_job_main from the image's start */
	uint8_t pad[MARS_JOB_PROGRAM_HEADER_SIZE - sizeof(uint64_t) - 3 * sizeof(uint32_t)];
} __attribute__((aligned(MARS_JOB_PROGRAM_ALIGN)));

#endif /* __MARS_JQ_INTERNAL_TYPES_H__ */
