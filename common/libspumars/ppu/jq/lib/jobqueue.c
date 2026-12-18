#include <stddef.h>
#include <string.h>

#include <mars/base.h>
#include <mars/context.h>
#include <mars/error.h>
#include <mars/workload_queue.h>

#include "mars/jq.h"

#include "jq_internal_types.h"
#include "../../base/lib/context_internal.h"

extern const unsigned char mars_jq_module_entry[];

static inline struct mars_jq *jq_get(const struct mars_jq_id *id)
{
	return (struct mars_jq *)mars_ea_to_ptr(id->jq_ea);
}

static int params_get(struct mars_context *mars, const struct mars_jq_params *params,
		      struct mars_jq_params *out)
{
	uint32_t num_mpus = mars_context_get_num_mpus(mars);

	if (params)
		*out = *params;
	else
		memset(out, 0, sizeof(*out));

	if (!out->depth)
		out->depth = MARS_JQ_DEPTH_DEFAULT;
	if (out->depth < MARS_JQ_DEPTH_MIN || out->depth > MARS_JQ_DEPTH_MAX ||
	    (out->depth & (out->depth - 1)))
		return MARS_ERROR_PARAMS;

	if (!out->num_spus)
		out->num_spus = num_mpus < MARS_JQ_SPUS_MAX ? num_mpus : MARS_JQ_SPUS_MAX;
	if (out->num_spus > MARS_JQ_SPUS_MAX || out->num_spus > num_mpus)
		return MARS_ERROR_PARAMS;

	if (!out->jobs_per_take)
		out->jobs_per_take = MARS_JQ_JOBS_PER_TAKE_DEFAULT;
	if (out->jobs_per_take > MARS_JQ_JOBS_PER_TAKE_MAX)
		return MARS_ERROR_PARAMS;

	if (out->flags & ~(MARS_JQ_FLAG_BUSY_WAIT | MARS_JQ_FLAG_NO_PREFETCH))
		return MARS_ERROR_PARAMS;

	if ((out->program_area & (MARS_JQ_LS_ALIGN - 1)) || out->program_area > MARS_JOB_LS_MAX)
		return MARS_ERROR_PARAMS;

	if ((out->copy_size & MARS_JOB_ALIGN_MASK) || out->copy_size > MARS_JOB_SIZE_MAX ||
	    (out->copy_size && out->copy_size < MARS_JOB_SIZE_MIN))
		return MARS_ERROR_PARAMS;

	return MARS_SUCCESS;
}

static int module_add(struct mars_context *mars, uint64_t jq_ea, uint8_t index,
		      uint16_t *workload_id_ret)
{
	int ret;
	uint64_t workload_ea;
	struct mars_jq_context *context;

	ret = mars_workload_queue_add_begin(mars, workload_id_ret, &workload_ea,
					    mars_jq_module_entry, MARS_JQ_MODULE_NAME);
	if (ret != MARS_SUCCESS)
		return ret;

	context = mars_ea_work_area_get(workload_ea, MARS_JQ_CONTEXT_ALIGN,
					MARS_JQ_CONTEXT_SIZE);
	/* add_begin put the module's load info in the reserved part: keep it */
	memset((uint8_t *)context + MARS_WORKLOAD_RESERVED_SIZE, 0,
	       MARS_JQ_CONTEXT_SIZE - MARS_WORKLOAD_RESERVED_SIZE);
	context->jq_ea = jq_ea;
	context->index = index;

	mars_ea_put(workload_ea, context, MARS_JQ_CONTEXT_SIZE);
	mars_ea_sync();

	ret = mars_workload_queue_add_end(mars, *workload_id_ret, 0);
	if (ret != MARS_SUCCESS)
		mars_workload_queue_add_end(mars, *workload_id_ret, 1);

	return ret;
}

static int module_schedule(struct mars_context *mars, uint16_t workload_id, uint8_t priority)
{
	int ret;
	uint64_t workload_ea;

	ret = mars_workload_queue_schedule_begin(mars, workload_id, priority, &workload_ea);
	if (ret != MARS_SUCCESS)
		return ret;

	return mars_workload_queue_schedule_end(mars, workload_id, 0);
}

static void module_remove(struct mars_context *mars, uint16_t workload_id)
{
	uint64_t workload_ea;

	if (mars_workload_queue_remove_begin(mars, workload_id, &workload_ea) == MARS_SUCCESS)
		mars_workload_queue_remove_end(mars, workload_id, 0);
}

/*
 * Tells the modules to finish once the ring is empty, waits for the num_scheduled first to
 * finish, removes the num_added first and frees the queue.
 */
static int modules_end(struct mars_context *mars, struct mars_jq *jq, int num_added,
		       int num_scheduled)
{
	int i, ret = MARS_SUCCESS, spins = 0;
	uint64_t workload_ea;

	/*
	 * Refuse new submits, then let those that got past the refusal store their command: the
	 * modules end only once the ring is empty after exit is set, and must not end before a
	 * command they have yet to run.
	 */
	__atomic_store_n(&jq->tail.closing, 1, __ATOMIC_SEQ_CST);
	while (__atomic_load_n(&jq->tail.submitting, __ATOMIC_SEQ_CST))
		mars_spin_wait(&spins);

	__atomic_store_n(&jq->head.exit, MARS_JQ_EXIT_ON, __ATOMIC_SEQ_CST);

	/* a module waiting for a command wakes on its signal and sees exit */
	for (i = 0; i < num_scheduled; i++)
		mars_workload_queue_signal_send(mars, jq->config.workload_id[i]);

	for (i = 0; i < num_scheduled; i++) {
		int r = mars_workload_queue_wait(mars, jq->config.workload_id[i], &workload_ea);

		if (r != MARS_SUCCESS && ret == MARS_SUCCESS)
			ret = r;
	}

	for (i = 0; i < num_added; i++)
		module_remove(mars, jq->config.workload_id[i]);

	mars_ea_free(mars_ptr_to_ea(jq));

	return ret;
}

int mars_jq_create(struct mars_context *mars, struct mars_jq_id *id_ret,
		   const char *name, const struct mars_jq_params *params)
{
	int ret = MARS_SUCCESS, i, num_added, num_scheduled;
	uint32_t size, ring_size, copy_count = 0, copy_stride = 0;
	uint64_t jq_ea;
	struct mars_jq *jq;
	struct mars_jq_command *ring;
	struct mars_jq_params p;

	if (!mars)
		return MARS_ERROR_NULL;
	if (!id_ret)
		return MARS_ERROR_NULL;
	if (name && strlen(name) > MARS_JQ_NAME_LEN_MAX)
		return MARS_ERROR_PARAMS;

	ret = params_get(mars, params, &p);
	if (ret != MARS_SUCCESS)
		return ret;

	id_ret->mars_context_ea = 0;
	id_ret->jq_ea = 0;

	/* the copies follow the ring, which ends on a line: depth is a power of 2 of 16 or more */
	ring_size = p.depth * sizeof(struct mars_jq_command);
	size = sizeof(struct mars_jq) + ring_size;
	if (p.copy_size) {
		copy_count = MARS_JQ_COPY_COUNT(p.depth, p.num_spus);
		copy_stride = (p.copy_size + MARS_JQ_LINE_SIZE - 1) & ~(MARS_JQ_LINE_SIZE - 1);
		size += copy_count * copy_stride;
	}
	jq_ea = mars_ea_memalign(MARS_JQ_ALIGN, size);
	if (!jq_ea)
		return MARS_ERROR_MEMORY;

	jq = mars_ea_to_ptr(jq_ea);
	memset(jq, 0, sizeof(struct mars_jq));

	/*
	 * Modules keep programs and read-only data for the queue and generation they loaded them
	 * for. A queue made where a destroyed one was must not find those: start from a generation
	 * of its own.
	 */
	jq->head.generation = mars_get_ticks();

	jq->config.mars_context_ea = mars_ptr_to_ea(mars);
	jq->config.ring_ea = jq_ea + sizeof(struct mars_jq);
	jq->config.depth = p.depth;
	jq->config.program_area = p.program_area;
	jq->config.num_spus = p.num_spus;
	jq->config.jobs_per_take = p.jobs_per_take;
	jq->config.flags = p.flags;
	if (copy_count) {
		jq->config.copies_ea = jq->config.ring_ea + ring_size;
		jq->config.copy_count = copy_count;
		jq->config.copy_stride = copy_stride;
		jq->config.copy_size = p.copy_size;
		memset(mars_ea_to_ptr(jq->config.copies_ea), 0, copy_count * copy_stride);
	}
	if (name)
		strcpy((char *)jq->config.name, name);

	/* every command is free for a submitter at its own position */
	ring = mars_ea_to_ptr(jq->config.ring_ea);
	memset(ring, 0, p.depth * sizeof(struct mars_jq_command));
	for (i = 0; i < (int)p.depth; i++)
		ring[i].seq = i;

	for (num_added = 0; num_added < p.num_spus; num_added++) {
		ret = module_add(mars, jq_ea, num_added, &jq->config.workload_id[num_added]);
		if (ret != MARS_SUCCESS)
			break;
	}

	/* the modules read the queue once they run */
	mars_ea_sync();

	num_scheduled = 0;
	if (ret == MARS_SUCCESS) {
		for (; num_scheduled < num_added; num_scheduled++) {
			ret = module_schedule(mars, jq->config.workload_id[num_scheduled],
					      p.priority);
			if (ret != MARS_SUCCESS)
				break;
		}
	}

	if (ret != MARS_SUCCESS) {
		modules_end(mars, jq, num_added, num_scheduled);
		return ret;
	}

	id_ret->mars_context_ea = mars_ptr_to_ea(mars);
	id_ret->jq_ea = jq_ea;

	return MARS_SUCCESS;
}

int mars_jq_destroy(struct mars_jq_id *id)
{
	int ret;
	struct mars_jq *jq;

	if (!id)
		return MARS_ERROR_NULL;
	if (!id->mars_context_ea || !id->jq_ea)
		return MARS_ERROR_PARAMS;

	jq = jq_get(id);
	ret = modules_end(mars_ea_to_ptr(id->mars_context_ea), jq, jq->config.num_spus,
			  jq->config.num_spus);

	id->mars_context_ea = 0;
	id->jq_ea = 0;

	return ret;
}

struct room_param {
	uint32_t depth;
	uint32_t pos;
};

/* the command at pos is free once modules took the one of a lap before: head passed pos - depth */
static int test_room(uint32_t head, void *param)
{
	const struct room_param *room = (const struct room_param *)param;

	return (int32_t)(head + room->depth - room->pos) > 0 ? MARS_SUCCESS : -1;
}

/*
 * Waits until the modules took the command a lap before pos. A module signals the host only
 * while a host thread sleeps on head, as that signal waits for lv2: so watch head for a while
 * first, and count this thread in host_wait only when it has to sleep.
 */
static int wait_room(struct mars_jq *jq, uint32_t pos)
{
	int ret;
	uint64_t head_ea = mars_ptr_to_ea(&jq->head.head);
	struct room_param room = { jq->config.depth, pos };

	ret = mars_ea_cond_spin(head_ea, test_room, &room);
	if (ret < 0) {
		__atomic_add_fetch(&jq->head.host_wait, 1, __ATOMIC_SEQ_CST);
		ret = mars_ea_cond_sleep(head_ea, test_room, &room);
		__atomic_sub_fetch(&jq->head.host_wait, 1, __ATOMIC_SEQ_CST);
	}

	return ret < 0 ? MARS_SUCCESS : ret;
}

/*
 * Wakes the modules that wait for a command. A module sets its idle bit and then looks at the
 * ring again before it waits for its signal; the submitter stores the command and then looks at
 * the idle bits. The full barrier between the two keeps a command from being missed by both.
 * Taking the bits makes only one submitter signal each module.
 */
static void wake_idle(struct mars_jq *jq)
{
	int i;
	uint32_t idle;
	struct mars_context *mars;

	__atomic_thread_fence(__ATOMIC_SEQ_CST);

	if (!__atomic_load_n(&jq->head.idle, __ATOMIC_RELAXED))
		return;

	idle = __atomic_exchange_n(&jq->head.idle, 0, __ATOMIC_SEQ_CST);
	if (!idle)
		return;

	mars = mars_ea_to_ptr(jq->config.mars_context_ea);
	for (i = 0; i < jq->config.num_spus; i++) {
		if (idle & (1u << i))
			mars_workload_queue_signal_send(mars, jq->config.workload_id[i]);
	}
}

/*
 * Takes a free copy and copies job to it, all but the word that marks it in use. The caller has
 * claimed its position in the ring, so one is free (see MARS_JQ_COPY_COUNT) or about to be: a
 * module frees a copy as its job finishes.
 */
static uint64_t copy_take(struct mars_jq *jq, const struct mars_job *job)
{
	uint32_t i = __atomic_fetch_add(&jq->tail.copy_next, 1, __ATOMIC_RELAXED);
	uint32_t n, count = jq->config.copy_count, size = job->header.size;
	int spins = 0;

	for (;;) {
		for (n = 0; n < count; n++, i++) {
			uint64_t ea = jq->config.copies_ea + (uint64_t)(i % count) * jq->config.copy_stride;
			struct mars_job *copy = mars_ea_to_ptr(ea);
			uint32_t *mark = &MARS_JQ_COPY_MARK(copy), unused = 0;

			if (__atomic_load_n(mark, __ATOMIC_RELAXED) ||
			    !__atomic_compare_exchange_n(mark, &unused, 1, 0, __ATOMIC_ACQUIRE,
							 __ATOMIC_RELAXED))
				continue;

			memcpy(copy, job, offsetof(struct mars_job_header, reserved));
			copy->header.reserved[1] = job->header.reserved[1];
			memcpy(copy->data, job->data, size - MARS_JOB_HEADER_SIZE);

			return ea;
		}
		mars_spin_wait(&spins);
	}
}

static int push_command(struct mars_jq *jq, uint8_t type, uint8_t command_flags, uint16_t group,
			uint64_t job_ea, uint32_t job_size, uint64_t fence_ea, uint32_t flags)
{
	int ret;
	uint32_t pos, mask = jq->config.depth - 1;
	struct mars_jq_command *ring = mars_ea_to_ptr(jq->config.ring_ea);
	struct mars_jq_command *command;

	pos = __atomic_load_n(&jq->tail.tail, __ATOMIC_RELAXED);
	for (;;) {
		uint32_t seq;
		int32_t diff;

		command = &ring[pos & mask];
		seq = __atomic_load_n(&command->seq, __ATOMIC_ACQUIRE);
		diff = (int32_t)(seq - pos);

		if (diff == 0) {
			/* free: claim it, or learn the tail another submitter moved it to */
			if (__atomic_compare_exchange_n(&jq->tail.tail, &pos, pos + 1, 1,
							__ATOMIC_RELAXED, __ATOMIC_RELAXED))
				break;
		} else if (diff < 0) {
			/* still holds the command of a lap before: the ring is full */
			if (flags & MARS_JQ_SUBMIT_TRY)
				return MARS_ERROR_BUSY;

			ret = wait_room(jq, pos);
			if (ret != MARS_SUCCESS)
				return ret;

			pos = __atomic_load_n(&jq->tail.tail, __ATOMIC_RELAXED);
		} else {
			/* another submitter claimed it meanwhile */
			pos = __atomic_load_n(&jq->tail.tail, __ATOMIC_RELAXED);
		}
	}

	/* the copy is written before the command is stored, which makes it the modules' */
	if (command_flags & MARS_JQ_COMMAND_FLAG_COPY)
		job_ea = copy_take(jq, mars_ea_to_ptr(job_ea));

	command->type = type;
	command->flags = command_flags;
	command->group = group;
	command->job_ea = job_ea;
	command->fence_ea = fence_ea;
	command->job_size = job_size;
	command->pad = 0;

	/* counted before a module can finish the job, so a wait for it never misses it */
	if (fence_ea) {
		struct mars_jq_fence *fence = mars_ea_to_ptr(fence_ea);

		__atomic_add_fetch(&fence->submitted, 1, __ATOMIC_SEQ_CST);
	}

	/* the command is complete before a module can see it */
	__atomic_store_n(&command->seq, pos + 1, __ATOMIC_RELEASE);

	wake_idle(jq);

	return MARS_SUCCESS;
}

/*
 * Counts the submit in submitting before it looks at closing, as destroy sets closing before it
 * looks at submitting: one of the two sees the other, so a submit is either refused or waited
 * for, and destroy frees nothing a submit still writes to.
 */
static int push(struct mars_jq *jq, uint8_t type, uint8_t command_flags, uint16_t group,
		uint64_t job_ea, uint32_t job_size, uint64_t fence_ea, uint32_t flags)
{
	int ret = MARS_ERROR_STATE;

	__atomic_add_fetch(&jq->tail.submitting, 1, __ATOMIC_SEQ_CST);
	if (!__atomic_load_n(&jq->tail.closing, __ATOMIC_SEQ_CST))
		ret = push_command(jq, type, command_flags, group, job_ea, job_size, fence_ea,
				   flags);
	__atomic_sub_fetch(&jq->tail.submitting, 1, __ATOMIC_SEQ_CST);

	return ret;
}

static int job_check(const struct mars_job *job, uint32_t program_area)
{
	const struct mars_job_header *header = &job->header;
	const struct mars_job_dma *dma = MARS_JOB_DMA(job);
	const struct mars_job_program *program;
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
	if (MARS_JOB_HEADER_SIZE + sizeof(struct mars_job_dma) *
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

	/* a module runs only what fits in its LS */
	program = mars_ea_to_ptr(header->program_ea);
	if (mars_jq_ls_job_need(program, program_area, header, dma + header->num_in) >
	    MARS_JQ_LS_JOB_MAX)
		return MARS_ERROR_LIMIT;

	return MARS_SUCCESS;
}

int mars_jq_submit(const struct mars_jq_id *id, const struct mars_job *job,
		   uint8_t group, uint64_t fence_ea, uint32_t flags)
{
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

	ret = job_check(job, jq_get(id)->config.program_area);
	if (ret != MARS_SUCCESS)
		return ret;

	if (flags & MARS_JQ_SUBMIT_COPY) {
		if (!jq_get(id)->config.copy_size)
			return MARS_ERROR_PARAMS;
		if (job->header.size > jq_get(id)->config.copy_size)
			return MARS_ERROR_LIMIT;
	}

	return push(jq_get(id), MARS_JQ_COMMAND_JOB,
		    ((flags & MARS_JQ_SUBMIT_EXCLUSIVE) ? MARS_JQ_COMMAND_FLAG_EXCLUSIVE : 0) |
		    ((flags & MARS_JQ_SUBMIT_COPY) ? MARS_JQ_COMMAND_FLAG_COPY : 0),
		    group, mars_ptr_to_ea(job), job->header.size, fence_ea, flags);
}

int mars_jq_barrier(const struct mars_jq_id *id, uint16_t group_mask, uint32_t flags)
{
	if (!id)
		return MARS_ERROR_NULL;
	if (!id->jq_ea)
		return MARS_ERROR_PARAMS;
	if (!group_mask)
		return MARS_ERROR_PARAMS;
	if (flags & ~MARS_JQ_SUBMIT_TRY)
		return MARS_ERROR_PARAMS;

	return push(jq_get(id), MARS_JQ_COMMAND_BARRIER, 0, group_mask, 0, 0, 0, flags);
}

int mars_jq_invalidate(const struct mars_jq_id *id, uint32_t flags)
{
	if (!id)
		return MARS_ERROR_NULL;
	if (!id->jq_ea)
		return MARS_ERROR_PARAMS;
	if (flags & ~MARS_JQ_SUBMIT_TRY)
		return MARS_ERROR_PARAMS;

	return push(jq_get(id), MARS_JQ_COMMAND_INVALIDATE, 0, 0, 0, 0, 0, flags);
}
