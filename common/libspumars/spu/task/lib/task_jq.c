#include <stddef.h>
#include <string.h>
#include <spu_mfcio.h>

#include <mars/error.h>
#include <mars/task.h>
#include <mars/task_jq.h>

#include "jq_internal_types.h"
#include "../module/task_module.h"

/*
 * A submit from a task follows the host's (see jq_internal_types.h), by lock-line updates where
 * the host uses atomic instructions: one of the tail line claims the position, counts the submit
 * in submitting and takes the next copy to look at, refused once closing is set, so destroy
 * waits for it; the command and its seq go into the ring line in one update.
 */

#define TAG					MARS_TASK_MODULE_DMA_TAG

static struct mars_jq_config config __attribute__((aligned(128)));
static union {
	struct mars_jq_tail tail;
	struct mars_jq_head head;
	struct mars_jq_fence fence;
	struct mars_jq_command ring[MARS_JQ_COMMANDS_PER_LINE];
	struct mars_job job;
	uint8_t bytes[MARS_JQ_LINE_SIZE];
} line __attribute__((aligned(128)));
static struct mars_jq_command ring_line[MARS_JQ_COMMANDS_PER_LINE] __attribute__((aligned(128)));
static struct mars_job_program program __attribute__((aligned(128)));
static uint8_t copy[MARS_JOB_SIZE_MAX] __attribute__((aligned(128)));

static void getllar(void *ls, uint64_t ea)
{
	mfc_getllar(ls, ea, 0, 0);
	mfc_read_atomic_status();
}

/* 1 when the line was stored, 0 when the reservation was lost */
static int putllc(void *ls, uint64_t ea)
{
	mfc_putllc(ls, ea, 0, 0);
	return !(mfc_read_atomic_status() & MFC_PUTLLC_STATUS);
}

static void load(void *ls, uint64_t ea, uint32_t size)
{
	mars_dma_get(ls, ea, size, TAG);
	mars_dma_wait(TAG);
}

static uint64_t ring_line_ea(uint32_t pos)
{
	uint32_t index = pos & (config.depth - 1) & ~(MARS_JQ_COMMANDS_PER_LINE - 1);

	return config.ring_ea + (uint64_t)index * sizeof(struct mars_jq_command);
}

/*
 * Claims the position at the tail. Returns MARS_SUCCESS with *pos_ret and *copy_ret, the copy
 * to look at first, or the error it gave up with.
 */
static int claim(uint64_t tail_ea, uint32_t flags, uint32_t *pos_ret, uint32_t *copy_ret)
{
	for (;;) {
		uint32_t pos;
		int32_t diff;

		getllar(&line, tail_ea);
		if (line.tail.closing)
			return MARS_ERROR_STATE;
		pos = line.tail.tail;

		/* the reservation on the tail line holds while the ring line is read */
		load(ring_line, ring_line_ea(pos), MARS_JQ_LINE_SIZE);
		diff = (int32_t)(ring_line[pos & (MARS_JQ_COMMANDS_PER_LINE - 1)].seq - pos);
		if (diff < 0) {
			/* holds the command of a lap before: the ring is full */
			if (flags & MARS_JQ_SUBMIT_TRY)
				return MARS_ERROR_BUSY;
			mars_task_yield();
			continue;
		}
		if (diff > 0)
			continue;

		*pos_ret = pos;
		*copy_ret = line.tail.copy_next;
		line.tail.tail = pos + 1;
		line.tail.submitting++;
		line.tail.copy_next++;
		if (putllc(&line, tail_ea))
			return MARS_SUCCESS;
	}
}

/*
 * Takes a free copy, from index i on, and writes the descriptor in copy to it: its first line,
 * which holds the mark, in the update that takes it, then the rest. One is free, or about to
 * be, once a position is claimed (see MARS_JQ_COPY_COUNT).
 */
static uint64_t copy_take(uint32_t i, uint32_t size)
{
	uint32_t first = size < MARS_JQ_LINE_SIZE ? size : MARS_JQ_LINE_SIZE, n;

	for (n = 0;; i++, n++) {
		uint64_t ea = config.copies_ea + (uint64_t)(i % config.copy_count) * config.copy_stride;
		int taken;

		/* none free in a whole round: their jobs finish while other workloads run */
		if (n == config.copy_count) {
			mars_task_yield();
			n = 0;
		}

		for (;;) {
			getllar(&line, ea);
			if (MARS_JQ_COPY_MARK(&line.job)) {
				taken = 0;
				break;
			}
			memcpy(line.bytes, copy, first);
			if (putllc(&line, ea)) {
				taken = 1;
				break;
			}
		}
		if (!taken)
			continue;

		if (size > MARS_JQ_LINE_SIZE) {
			mars_dma_put(copy + MARS_JQ_LINE_SIZE, ea + MARS_JQ_LINE_SIZE,
				     size - MARS_JQ_LINE_SIZE, TAG);
			mars_dma_wait(TAG);
		}
		return ea;
	}
}

/* wakes the modules that wait for a command, as the host's wake_idle() does */
static void wake_idle(uint64_t head_ea)
{
	uint32_t idle, i;

	do {
		getllar(&line, head_ea);
		idle = line.head.idle;
		if (!idle)
			return;
		line.head.idle = 0;
	} while (!putllc(&line, head_ea));

	for (i = 0; i < config.num_spus; i++) {
		if (idle & (1 << i))
			mars_task_module_signal_send(config.workload_id[i]);
	}
}

int mars_task_jq_submit(const struct mars_jq_id *id, const struct mars_job *job,
			uint8_t group, uint64_t fence_ea, uint32_t flags)
{
	uint64_t jq_ea, tail_ea, line_ea, job_ea;
	uint32_t pos, copy_i, size;
	struct mars_jq_command *command;
	int ret;

	if (!id || !job)
		return MARS_ERROR_NULL;
	if (!id->jq_ea)
		return MARS_ERROR_PARAMS;
	if (group >= MARS_JQ_GROUPS)
		return MARS_ERROR_PARAMS;
	if (flags & ~(MARS_JQ_SUBMIT_TRY | MARS_JQ_SUBMIT_EXCLUSIVE | MARS_JQ_SUBMIT_COPY))
		return MARS_ERROR_PARAMS;
	if ((uintptr_t)job & MARS_JOB_ALIGN_MASK)
		return MARS_ERROR_ALIGN;
	if (fence_ea & MARS_JQ_FENCE_ALIGN_MASK)
		return MARS_ERROR_ALIGN;

	jq_ea = id->jq_ea;
	load(&config, jq_ea + offsetof(struct mars_jq, config), sizeof(config));
	if (!config.copy_size)
		return MARS_ERROR_PARAMS;

	ret = mars_jq_job_check(job);
	if (ret != MARS_SUCCESS)
		return ret;
	size = job->header.size;
	if (size > config.copy_size)
		return MARS_ERROR_LIMIT;

	/* a module runs only what fits in its LS */
	load(&program, job->header.program_ea, sizeof(program));
	if (mars_jq_ls_job_need(&program, config.program_area, &job->header,
				MARS_JOB_DMA(job) + job->header.num_in) > MARS_JQ_LS_JOB_MAX)
		return MARS_ERROR_LIMIT;

	/* nothing fails once the position is claimed: it must get its command */
	memcpy(copy, job, size);
	MARS_JQ_COPY_MARK((struct mars_job *)copy) = 1;

	tail_ea = jq_ea + offsetof(struct mars_jq, tail);
	ret = claim(tail_ea, flags, &pos, &copy_i);
	if (ret != MARS_SUCCESS)
		return ret;

	job_ea = copy_take(copy_i, size);

	/* counted before a module can finish the job, so a wait for it never misses it */
	if (fence_ea) {
		do {
			getllar(&line, fence_ea);
			line.fence.submitted++;
		} while (!putllc(&line, fence_ea));
	}

	/* the command and its seq at once: complete when a module sees it */
	line_ea = ring_line_ea(pos);
	do {
		getllar(&line, line_ea);
		command = &line.ring[pos & (MARS_JQ_COMMANDS_PER_LINE - 1)];
		command->type = MARS_JQ_COMMAND_JOB;
		command->flags = MARS_JQ_COMMAND_FLAG_COPY |
			((flags & MARS_JQ_SUBMIT_EXCLUSIVE) ? MARS_JQ_COMMAND_FLAG_EXCLUSIVE : 0);
		command->group = group;
		command->job_ea = job_ea;
		command->fence_ea = fence_ea;
		command->job_size = size;
		command->pad = 0;
		command->seq = pos + 1;
	} while (!putllc(&line, line_ea));

	/* woken before submitting drops: once it is 0 a destroy can free the queue and its modules */
	wake_idle(jq_ea + offsetof(struct mars_jq, head));

	do {
		getllar(&line, tail_ea);
		line.tail.submitting--;
	} while (!putllc(&line, tail_ea));

	return MARS_SUCCESS;
}
