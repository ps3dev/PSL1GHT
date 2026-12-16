#include <stddef.h>
#include <spu_intrinsics.h>
#include <spu_mfcio.h>

#include <mars/error.h>
#include <mars/module.h>
#include <mars/job.h>

#include "jq_module.h"

/* tag of the module's own loads: the kernel has 31, the job MARS_JOB_DMA_TAG */
#define JQ_DMA_TAG				30

/*
 * What the module keeps in LS across runs, at MARS_JQ_LS_META: the text of the last program at
 * MARS_JOB_BASE_ADDR and the read-only entries at the top of LS. It holds only while no other
 * module ran on the SPU, and only for the queue and generation it was loaded for.
 */
struct jq_meta {
	uint64_t jq_ea;				/* queue the rest is for, 0 for nothing held */
	uint64_t program_ea;		/* program whose text is loaded, or 0 */
	uint32_t generation;
	uint32_t num_ro;			/* read-only entries loaded */
	uint64_t pad;
	struct {
		uint64_t ea;
		uint32_t size;
		uint32_t pad;
	} ro[MARS_JOB_RO_MAX];
};

#define meta					((struct jq_meta *)MARS_JQ_LS_META)
#define job_ls					((struct mars_job *)MARS_JQ_LS_JOB)

/* a job taken from the ring, with what it was handed when taken */
struct jq_taken {
	uint64_t job_ea;
	uint64_t fence_ea;
	uint32_t job_size;
	uint32_t generation;
	uint16_t group;
	uint16_t gate;
};

static struct mars_jq_config config __attribute__((aligned(128)));
static struct mars_jq_head head __attribute__((aligned(128)));
static struct mars_jq_command ring_line[MARS_JQ_COMMANDS_PER_LINE] __attribute__((aligned(128)));
static union {
	struct mars_jq_group group;
	struct mars_jq_fence fence;
} line __attribute__((aligned(128)));
static struct mars_job_program program __attribute__((aligned(128)));

static struct jq_taken batch[MARS_JQ_BATCH_MAX];
static uint32_t batch_count;

static uint64_t jq_ea, head_ea, group_ea;
static uint32_t idle_bit;

/* defined in jq_switch.S */
extern void jq_exit(void) __attribute__((noreturn));
extern void jq_wait(void) __attribute__((noreturn));
extern void jq_yield(void) __attribute__((noreturn));
extern void jq_job_call(uint32_t entry, const struct mars_job_env *env,
			const struct mars_job *job, void *stack_top);

/* called by jq_switch.S */
void __module_main(void);

static inline void getllar(void *ls, uint64_t ea)
{
	mfc_getllar(ls, ea, 0, 0);
	mfc_read_atomic_status();
}

/* 1 when the line was stored, 0 when the reservation was lost */
static inline int putllc(void *ls, uint64_t ea)
{
	mfc_putllc(ls, ea, 0, 0);
	return !(mfc_read_atomic_status() & MFC_PUTLLC_STATUS);
}

static void load(void *ls, uint64_t ea, uint32_t size)
{
	mars_module_dma_get(ls, ea, size, JQ_DMA_TAG);
}

static void load_wait(void)
{
	mars_module_dma_wait(JQ_DMA_TAG);
}

static uint64_t ring_line_ea(uint32_t pos)
{
	uint32_t index = pos & (config.depth - 1) & ~(MARS_JQ_COMMANDS_PER_LINE - 1);

	return config.ring_ea + (uint64_t)index * sizeof(struct mars_jq_command);
}

/* whether the command at pos is in the ring for the modules */
static int ring_ready(uint32_t pos)
{
	getllar(ring_line, ring_line_ea(pos));

	return ring_line[pos & (MARS_JQ_COMMANDS_PER_LINE - 1)].seq == pos + 1;
}

/*
 * Takes the commands ready at head, up to the end of their ring line and max_jobs jobs, into
 * batch. Barriers and invalidations are done by taking them. Returns the number of commands
 * taken, 0 when the ring is empty.
 */
static int take(uint32_t max_jobs)
{
	for (;;) {
		uint32_t pos, first, n, i, jobs;
		uint64_t line_ea;

		getllar(&head, head_ea);
		pos = head.head;
		first = pos & (MARS_JQ_COMMANDS_PER_LINE - 1);
		line_ea = ring_line_ea(pos);

		/* the commands at pos stay as read until head moves past them */
		getllar(ring_line, line_ea);
		for (n = 0, jobs = 0; first + n < MARS_JQ_COMMANDS_PER_LINE; n++) {
			const struct mars_jq_command *command = &ring_line[first + n];

			if (command->seq != pos + n + 1)
				break;
			if (command->type == MARS_JQ_COMMAND_JOB) {
				if (jobs == max_jobs)
					break;
				jobs++;
			}
		}
		if (!n)
			return 0;

		getllar(&head, head_ea);
		if (head.head != pos)
			continue;

		batch_count = 0;
		for (i = 0; i < n; i++) {
			const struct mars_jq_command *command = &ring_line[first + i];
			uint32_t g;

			switch (command->type) {
			case MARS_JQ_COMMAND_JOB:
				g = command->group & (MARS_JQ_GROUPS - 1);
				batch[batch_count].job_ea = command->job_ea;
				batch[batch_count].fence_ea = command->fence_ea;
				batch[batch_count].job_size = command->job_size;
				batch[batch_count].generation = head.generation;
				batch[batch_count].group = g;
				batch[batch_count].gate = head.gate[g];
				batch_count++;
				head.taken[g]++;
				break;
			case MARS_JQ_COMMAND_BARRIER:
				for (g = 0; g < MARS_JQ_GROUPS; g++) {
					if (command->group & (1 << g))
						head.gate[g] = head.taken[g];
				}
				break;
			case MARS_JQ_COMMAND_INVALIDATE:
				head.generation++;
				break;
			}
		}
		head.head = pos + n;

		if (!putllc(&head, head_ea))
			continue;

		/* the commands are copied: free them for the submitters, a lap later */
		do {
			getllar(ring_line, line_ea);
			for (i = 0; i < n; i++)
				ring_line[first + i].seq = pos + i + config.depth;
		} while (!putllc(ring_line, line_ea));

		/* head as stored: a host thread asleep for room learns of it */
		if (head.host_wait)
			mars_module_host_signal_send(head_ea);

		return n;
	}
}

/*
 * The ring is empty: leave the SPU until a command comes, or finish when the queue ends. Returns
 * only when a command came meanwhile.
 */
static void idle(void)
{
	if (config.flags & MARS_JQ_FLAG_BUSY_WAIT) {
		getllar(&head, head_ea);
		if (head.exit != MARS_JQ_EXIT_OFF && !ring_ready(head.head))
			jq_exit();

		/* ready again at once, unless other workloads want the SPU */
		jq_yield();
	}

	do {
		getllar(&head, head_ea);
		head.idle |= idle_bit;
	} while (!putllc(&head, head_ea));

	if (ring_ready(head.head)) {
		do {
			getllar(&head, head_ea);
			head.idle &= ~idle_bit;
		} while (!putllc(&head, head_ea));

		return;
	}

	/* no command can come once exit is set: mars_jq_destroy() signals every module after it */
	if (head.exit != MARS_JQ_EXIT_OFF)
		jq_exit();

	jq_wait();
}

/* waits until every job of the group taken before the job's barrier finished */
static void gate_wait(const struct jq_taken *taken)
{
	getllar(&line, group_ea);
	if ((int16_t)(line.group.done[taken->group] - taken->gate) >= 0)
		return;

	/* each store to the line ends the reservation: look again then */
	spu_write_event_mask(MFC_LLR_LOST_EVENT);
	do {
		spu_read_event_status();
		spu_write_event_ack(MFC_LLR_LOST_EVENT);
		getllar(&line, group_ea);
	} while ((int16_t)(line.group.done[taken->group] - taken->gate) < 0);
	spu_write_event_mask(0);
}

static void count_done(const struct jq_taken *taken)
{
	do {
		getllar(&line, group_ea);
		line.group.done[taken->group]++;
	} while (!putllc(&line, group_ea));

	if (!taken->fence_ea)
		return;

	do {
		getllar(&line, taken->fence_ea);
		line.fence.done++;
	} while (!putllc(&line, taken->fence_ea));

	/* host_wait as read with the update: a host thread asleep on done learns of it */
	if (line.fence.host_wait)
		mars_module_host_signal_send(taken->fence_ea + offsetof(struct mars_jq_fence, done));
}

static void zero(void *ls, uint32_t size)
{
	vec_uchar16 *p = (vec_uchar16 *)ls;
	vec_uchar16 *end = (vec_uchar16 *)((uint8_t *)ls + size);

	while (p < end)
		*p++ = spu_splats((unsigned char)0);
}

static void job_run(const struct jq_taken *taken)
{
	struct mars_job *job = job_ls;
	const struct mars_job_header *header = &job->header;
	const struct mars_job_dma *dma;
	struct mars_job_env env;
	uint32_t ls, top, keep, i, same;

	load(job, taken->job_ea, taken->job_size);
	load_wait();
	dma = MARS_JOB_DMA(job);

	load(&program, header->program_ea, sizeof(program));
	load_wait();

	/* submit refused jobs that do not fit: one that still does not is not run */
	if (mars_jq_ls_job_need(&program, header, dma + header->num_in) > MARS_JQ_LS_JOB_MAX)
		return;

	/* what is held for an older generation or another queue is void */
	if (meta->jq_ea != jq_ea || meta->generation != taken->generation) {
		meta->jq_ea = jq_ea;
		meta->generation = taken->generation;
		meta->program_ea = 0;
		meta->num_ro = 0;
	}

	/* the program: its text stays while the same program runs again */
	keep = meta->program_ea == header->program_ea ? program.text_size : 0;
	meta->program_ea = header->program_ea;
	if (program.image_size > keep)
		load((void *)(MARS_JOB_BASE_ADDR + keep), program.image_ea + keep,
		     program.image_size - keep);
	zero((void *)(MARS_JOB_BASE_ADDR + program.image_size), program.bss_size);

	/* the buffers after the program */
	ls = MARS_JQ_LS_ROUND(MARS_JOB_BASE_ADDR + program.image_size + program.bss_size);
	env.in = (void *)ls;
	ls += MARS_JQ_LS_ROUND(header->in_size);
	env.out = (header->flags & MARS_JOB_FLAG_INOUT) ? env.in : (void *)ls;
	ls += MARS_JQ_LS_ROUND(header->out_size);
	env.scratch = (void *)ls;

	/* read-only data from the top down: an entry stays while it and those above it are the same */
	top = MARS_JQ_LS_TOP;
	same = 1;
	for (i = 0; i < MARS_JOB_RO_MAX; i++) {
		const struct mars_job_dma *ro = &dma[header->num_in + i];
		uint64_t ea;

		env.ro[i] = 0;
		if (i >= header->num_ro)
			continue;

		ea = ((uint64_t)header->dma_ea_high << 32) | ro->eal;
		top -= MARS_JQ_LS_ROUND(ro->size);
		env.ro[i] = (const void *)top;

		same = same && i < meta->num_ro && meta->ro[i].ea == ea && meta->ro[i].size == ro->size;
		if (!same) {
			load((void *)top, ea, ro->size);
			meta->ro[i].ea = ea;
			meta->ro[i].size = ro->size;
		}
	}
	/* the job's stack may overwrite what was held below */
	meta->num_ro = header->num_ro;

	/* the inputs back to back, by one list DMA of the descriptor's input entries */
	if (header->num_in)
		mfc_getl(env.in, (uint64_t)header->dma_ea_high << 32, dma,
			 header->num_in * sizeof(struct mars_job_dma), JQ_DMA_TAG, 0, 0);

	load_wait();

	/* code was loaded */
	spu_sync();

	env.num_ro = header->num_ro;
	env.dma_tag = MARS_JOB_DMA_TAG;
	env.job_ea = taken->job_ea;

	jq_job_call(program.entry, &env, job, (void *)top);

	/* the job's output is in main memory before it counts as finished */
	mars_module_dma_wait(MARS_JOB_DMA_TAG);
}

void __module_main(void)
{
	struct mars_jq_context *context = (struct mars_jq_context *)mars_module_get_workload();
	uint32_t i, max_jobs;

	/* a signal that came while the module ran is answered by looking at the ring below */
	mars_module_workload_signal_reset();

	jq_ea = context->jq_ea;
	idle_bit = 1 << context->index;
	head_ea = jq_ea + offsetof(struct mars_jq, head);
	group_ea = jq_ea + offsetof(struct mars_jq, group);

	load(&config, jq_ea, sizeof(config));
	load_wait();

	/* another module ran since: nothing it left in LS is ours */
	if (!mars_module_workload_query(mars_module_get_workload_id(),
					MARS_WORKLOAD_QUERY_IS_MODULE_CACHED))
		meta->jq_ea = 0;

	max_jobs = config.max_jobs_per_spu < MARS_JQ_BATCH_MAX ?
		config.max_jobs_per_spu : MARS_JQ_BATCH_MAX;

	for (;;) {
		if (!take(max_jobs)) {
			idle();
			continue;
		}

		for (i = 0; i < batch_count; i++) {
			gate_wait(&batch[i]);
			job_run(&batch[i]);
			count_done(&batch[i]);
		}
	}
}
