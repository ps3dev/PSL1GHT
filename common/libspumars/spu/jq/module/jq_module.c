#include <stddef.h>
#include <spu_intrinsics.h>
#include <spu_mfcio.h>

#include <mars/error.h>
#include <mars/module.h>
#include <mars/job.h>

#include "jq_module.h"

/* tags of the module's own loads: the kernel has 31, the jobs' outputs MARS_JOB_DMA_TAG on */
#define JQ_DMA_TAG				30
#define JQ_PREFETCH_TAG			29		/* what comes for the next job while one runs */

/* how long a job's gate is watched before the module leaves its SPU: 20 us of the 79.8 MHz
 * decrementer */
#define JQ_GATE_SPIN_TICKS		1596

/*
 * What the module keeps in LS across runs, at MARS_JQ_LS_META: the text of up to
 * JQ_PROGRAMS_HELD programs, each where it runs, and the read-only entries at the top of LS. It
 * holds only while no other module ran on the SPU, and only for the queue and generation it was
 * loaded for. A program is held by its address and stamp: one made later at the same address is
 * another. Without a program area a job's buffers follow its program, over any other.
 */
#define JQ_PROGRAMS_HELD		4

struct jq_meta {
	uint64_t jq_ea;				/* queue the rest is for, 0 for nothing held */
	uint32_t generation;
	uint32_t num_ro;			/* read-only entries loaded */
	struct {
		uint64_t ea;
		uint32_t size;
		uint32_t pad;
	} ro[MARS_JOB_RO_MAX];
	uint32_t program_next;		/* the entry a program takes when none is free */
	uint32_t pad[3];
	struct {
		vec_uint4 id;			/* address and stamp, as jq_program_id() makes them: 0 for none */
		uint32_t base;			/* the LS it takes, image and bss */
		uint32_t end;
		uint32_t pad[2];
	} programs[JQ_PROGRAMS_HELD];
};

#define meta					((struct jq_meta *)MARS_JQ_LS_META)

typedef char jq_meta_fits[sizeof(struct jq_meta) <= MARS_JQ_LS_META_SIZE ? 1 : -1];

/*
 * A job taken from the ring, with what it was handed when taken. Jobs run in the order taken, and
 * take turns in the two descriptor slots and output tags, and in up to 3 in and out slots, so the
 * next job can load while one runs and the output of the one before goes out.
 */
struct jq_taken {
	uint64_t job_ea;
	uint64_t fence_ea;
	union {
		uint32_t generation;	/* until it ran */
		int32_t error;			/* once it ran: what it failed with, 0 if it did not */
	};
	uint16_t job_size;			/* at most MARS_JOB_SIZE_MAX */
	uint16_t gate;
	union {
		uint32_t start;			/* JQ_TAKEN_START(slot): the rest 0 */
		struct {
			uint8_t slot;		/* its descriptor slot and output tag, by turns */
			uint8_t loading;	/* its descriptor comes on JQ_PREFETCH_TAG */
			uint8_t prefetched;	/* its inputs come on in_tag, the rest as the last job's */
			uint8_t buf;		/* its in and out slot, of buf_count */
		};
	};
	uint8_t group;
	uint8_t in_tag;				/* tag its prefetched inputs come on */
	uint8_t exclusive;			/* it runs alone: nothing loads or goes out meanwhile */
	uint8_t copy;				/* job_ea is a copy of the queue's, freed once it finished */
} __attribute__((aligned(16)));	/* two quadwords: copied often */

#define JQ_TAKEN_START(slot)	((uint32_t)(slot) << 24)

static struct mars_jq_config config __attribute__((aligned(128)));
static struct mars_jq_head head __attribute__((aligned(128)));
/*
 * A line of main memory as read by a lock-line update: each use reads it anew, and none keeps
 * what it read across a call to another.
 */
static union {
	struct mars_jq_group group;
	struct mars_jq_fence fence;
	struct mars_jq_tail tail;
	struct mars_jq_command ring[MARS_JQ_COMMANDS_PER_LINE];
	marsJobHeader copy;
} line __attribute__((aligned(128)));

#define ring_line				line.ring
static struct mars_job_program program __attribute__((aligned(128)));
static uint64_t program_ea;		/* whose header program holds, or gets on JQ_DMA_TAG: 0 for none */

/*
 * The jobs taken and not yet run, from pos to count: laid out as in a held area, where a module
 * that leaves its SPU at a gate puts them, the waiting job first. A take fills jobs from 1 on, so
 * the job that was before pos can always go back there: one more than a take brings.
 */
static struct jq_held {
	uint32_t pos;
	uint32_t count;
	uint32_t pad[2];
	struct jq_taken jobs[MARS_JQ_BATCH_MAX + 1];
} held __attribute__((aligned(16)));

typedef char jq_held_fits[sizeof(struct jq_held) <= MARS_JQ_HELD_SIZE ? 1 : -1];

#define batch					held.jobs
#define batch_pos				held.pos
#define batch_count				held.count

static uint32_t slot_next;

/*
 * The buffers of the job laid out last: the distance between its in and out slots, and how many
 * fit, up to 3. With 3 the next job loads into a slot no job uses; with 2 into that of the job
 * before, whose output may still be on its way.
 */
static marsJobEnv env;
static uint32_t slot_stride, buf_count, stack_top;

/*
 * The job that ran last, its output maybe still on its way: it counts as finished once that
 * arrived. It is finished before anything could wait for it or reuse its buffers.
 */
static struct jq_taken pending;
static int pending_set;

static uint64_t jq_ea, head_ea, group_ea, held_ea;
static uint32_t idle_bit, module_index;

/*
 * mars_jq_group.ready as last read: held jobs a module may take, which come before those in the
 * ring. Only a hint: it is read again to take them, and before the module leaves for lack of jobs.
 */
static uint32_t held_ready;

/* defined in jq_switch.S */
extern void jq_exit(void) __attribute__((noreturn));
extern void jq_wait(void) __attribute__((noreturn));
extern void jq_yield(void) __attribute__((noreturn));
extern void jq_job_call(uint32_t entry, const marsJobEnv *env,
			const marsJob *job, void *stack_top);

/* called by jq_switch.S */
void __module_main(void);

static inline marsJob *job_desc(uint32_t slot)
{
	return (marsJob *)(MARS_JQ_LS_JOB + slot * MARS_JOB_SIZE_MAX);
}

/* a job's output tag: the job before it may still be putting on the other */
static inline uint32_t slot_tag(uint32_t slot)
{
	return MARS_JOB_DMA_TAG + slot;
}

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
	marsModuleDmaGet(ls, ea, size, JQ_DMA_TAG);
}

static void load_wait(void)
{
	marsModuleDmaWait(JQ_DMA_TAG);
}

static void prefetch_wait(void)
{
	marsModuleDmaWait(JQ_PREFETCH_TAG);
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
 * batch, which must be empty, and which then holds only the jobs among them. Barriers and
 * invalidations are done by taking them. Taking ahead, while a job runs, stops at any command but
 * a job: a job behind a barrier is left for a module that can start it. A module takes a second
 * job, or one ahead, only when the ring still holds one for each other module: the last jobs of a
 * burst go one to a module. Returns the number of
 * commands taken, 0 when there was none to take: the batch may be empty even when some were.
 */
static int take(uint32_t max_jobs, int ahead)
{
	for (;;) {
		uint32_t pos, first, n, i, jobs, slot;
		uint64_t line_ea;

		/* a try that lost head leaves nothing behind: the next may find the ring empty */
		batch_pos = 1;
		batch_count = 1;

		getllar(&head, head_ea);
		pos = head.head;
		first = pos & (MARS_JQ_COMMANDS_PER_LINE - 1);

		/* commands claimed by submitters: some may not be stored yet */
		getllar(&line, head_ea - offsetof(struct mars_jq, head) + offsetof(struct mars_jq, tail));
		if (line.tail.tail - pos + ahead <= config.num_spus) {
			if (ahead)
				return 0;
			max_jobs = 1;
		}
		line_ea = ring_line_ea(pos);

		/* the commands at pos stay as read until head moves past them */
		getllar(ring_line, line_ea);
		for (n = 0, jobs = 0; first + n < MARS_JQ_COMMANDS_PER_LINE; n++) {
			const struct mars_jq_command *command = &ring_line[first + n];

			if (command->seq != pos + n + 1)
				break;
			if (ahead && command->type != MARS_JQ_COMMAND_JOB)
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

		/* slots are handed out for good only once head moved: this try may be lost */
		slot = slot_next;
		for (i = 0; i < n; i++) {
			const struct mars_jq_command *command = &ring_line[first + i];
			uint32_t g;

			switch (command->type) {
			case MARS_JQ_COMMAND_JOB:
				g = command->group & (MARS_JQ_GROUPS - 1);
				if ((uint16_t)(head.taken[g] - head.gate[g]) > MARS_JQ_GATE_REACH)
					head.gate[g] = head.taken[g] - MARS_JQ_GATE_REACH;
				batch[batch_count].job_ea = command->job_ea;
				batch[batch_count].fence_ea = command->fence_ea;
				batch[batch_count].job_size = command->job_size;
				batch[batch_count].generation = head.generation;
				batch[batch_count].group = g;
				batch[batch_count].gate = head.gate[g];
				batch[batch_count].start = JQ_TAKEN_START(slot);
				batch[batch_count].exclusive =
					!!(command->flags & MARS_JQ_COMMAND_FLAG_EXCLUSIVE);
				batch[batch_count].copy = command->flags & MARS_JQ_COMMAND_FLAG_COPY;
				slot ^= 1;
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
		slot_next = slot;

		/* the commands are copied: free them for the submitters, a lap later */
		do {
			getllar(ring_line, line_ea);
			for (i = 0; i < n; i++)
				ring_line[first + i].seq = pos + i + config.depth;
		} while (!putllc(ring_line, line_ea));

		/* head as stored: a host thread asleep for room learns of it */
		if (head.host_wait)
			marsModuleHostSignalSend(head_ea);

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

	/* no command can come once exit is set: marsJqDestroy() signals every module after it */
	if (head.exit != MARS_JQ_EXIT_OFF)
		jq_exit();

	jq_wait();
}

/* whether every job of the group taken before the job's barrier finished */
static int gate_open(const struct jq_taken *taken)
{
	getllar(&line, group_ea);

	return (int16_t)(line.group.done[taken->group] - taken->gate) >= 0;
}

/*
 * Takes the held area of the module whose bit is given, in the group line as read: it gets this
 * module's area for it, and what lies in the one taken is this module's alone once the line is
 * stored.
 */
static void held_area_swap(uint32_t bit)
{
	uint32_t other = __builtin_ctz(bit), area = line.group.area[other];

	line.group.area[other] = line.group.area[module_index];
	line.group.area[module_index] = area;
	line.group.ready &= ~bit;
}

/* the jobs in the module's held area become the batch: line is the group line as stored */
static void __attribute__((noinline)) held_load(void)
{
	uint32_t i;

	held_ready = line.group.ready;
	load(&held, held_ea + line.group.area[module_index] * MARS_JQ_HELD_SIZE, sizeof(held));
	load_wait();

	for (i = batch_pos; i < batch_count; i++) {
		batch[i].start = JQ_TAKEN_START(slot_next);
		slot_next ^= 1;
	}
}

/*
 * Takes held jobs into the batch, which must be empty, with no job unfinished: those under the
 * module's own bit, which it finds only when it comes back to an SPU, or else those of a module
 * signalled for them that did not take them yet. Returns 0 when there were none.
 */
static int __attribute__((noinline)) held_take(void)
{
	/* a byte per group, on a quadword of the line */
	vec_uchar16 *waiting = (vec_uchar16 *)line.group.waiting;
	vec_uchar16 own = spu_splats((unsigned char)idle_bit);
	uint32_t bit;

	do {
		getllar(&line, group_ea);
		held_ready = line.group.ready;

		bit = held_ready & idle_bit;
		if (spu_extract(spu_orx((vec_uint4)spu_and(*waiting, own)), 0))
			bit = idle_bit;
		if (!bit)
			bit = held_ready & -held_ready;
		if (!bit)
			return 0;

		*waiting = spu_andc(*waiting, own);
		held_area_swap(bit);
	} while (!putllc(&line, group_ea));

	held_load();
	return 1;
}

/*
 * Waits until gate_open(), and returns 1. The gate is watched for a while; then the module leaves
 * the jobs it holds, the waiting one first, in its held area, to be signalled when the gate opens,
 * and leaves its SPU. But when jobs another module left can run, it takes those in place of its
 * own at once, and returns 0: the batch holds them. Nothing of the module's own may be on its way
 * then: the caller finished the job before.
 */
static int __attribute__((noinline)) gate_wait(const struct jq_taken *taken)
{
	uint32_t start = spu_read_decrementer(), g = taken->group, bit;

	if (gate_open(taken))
		return 1;

	/* each store to the line ends the reservation: look again then */
	spu_write_event_mask(MFC_LLR_LOST_EVENT);
	while (!line.group.ready) {
		if (spu_readchcnt(SPU_RdEventStat)) {
			spu_read_event_status();
			spu_write_event_ack(MFC_LLR_LOST_EVENT);
			if (gate_open(taken)) {
				spu_write_event_mask(0);
				return 1;
			}
		} else if (!(config.flags & MARS_JQ_FLAG_BUSY_WAIT) &&
			   start - spu_read_decrementer() > JQ_GATE_SPIN_TICKS)
			break;	/* the decrementer counts down */
	}
	/* no event is waited for any more: one that comes now is dropped by the ack */
	spu_write_event_mask(0);
	spu_write_event_ack(MFC_LLR_LOST_EVENT);

	/* the next job's descriptor may be on its way: its LS is another module's once this leaves */
	prefetch_wait();

	/* in place before the update that lets others take them; no other changes the area meanwhile */
	batch[--batch_pos] = *taken;
	marsModuleDmaPut(&held, held_ea + line.group.area[module_index] * MARS_JQ_HELD_SIZE,
			 sizeof(held), JQ_DMA_TAG);
	load_wait();

	/* the update that reads done signs up the module that is to be signalled when the gate opens */
	do {
		if (gate_open(taken)) {
			batch_pos++;
			return 1;
		}

		bit = line.group.ready & -line.group.ready;
		if (bit)
			held_area_swap(bit);

		if (!line.group.waiting[g] || (int16_t)(taken->gate - line.group.wake_at[g]) < 0)
			line.group.wake_at[g] = taken->gate;
		line.group.waiting[g] |= bit ? bit : idle_bit;
	} while (!putllc(&line, group_ea));

	/* a signal sent since the sign-up makes the wait end at once */
	if (!bit)
		jq_wait();

	held_load();
	return 0;
}

static void count_done(const struct jq_taken *taken)
{
	uint32_t g = taken->group, wake, i;

	/* the copy is free before the job counts: whoever waited for it may take it then */
	if (taken->copy) {
		do {
			getllar(&line, taken->job_ea);
			line.copy.reserved[0] = 0;	/* MARS_JQ_COPY_MARK */
		} while (!putllc(&line, taken->job_ea));
	}

	/*
	 * done as stored: the modules waiting off their SPUs for it are signalled, and the jobs they
	 * left are for whoever comes first
	 */
	do {
		getllar(&line, group_ea);
		line.group.done[g]++;
		wake = line.group.waiting[g];
		if (wake && (int16_t)(line.group.done[g] - line.group.wake_at[g]) >= 0)
			line.group.waiting[g] = 0;
		else
			wake = 0;
		line.group.ready |= wake;
	} while (!putllc(&line, group_ea));
	held_ready = line.group.ready;

	for (i = 0; wake; i++, wake >>= 1) {
		if (wake & 1)
			marsModuleWorkloadSignalSet(config.workload_id[i]);
	}

	if (!taken->fence_ea)
		return;

	do {
		getllar(&line, taken->fence_ea);
		line.fence.done++;
		if (taken->error && !line.fence.failed++)
			line.fence.error = taken->error;
	} while (!putllc(&line, taken->fence_ea));

	/* sleep as read with the update: a host thread asleep for this count learns of it */
	if (MARS_JQ_FENCE_SLEEP_THREADS(line.fence.sleep) &&
	    (int32_t)(line.fence.done - MARS_JQ_FENCE_SLEEP_WAKE(line.fence.sleep)) >= 0)
		marsModuleHostSignalSend(taken->fence_ea + offsetof(struct mars_jq_fence, done));
}

static void zero(void *ls, uint32_t size)
{
	vec_uchar16 *p = (vec_uchar16 *)ls;
	vec_uchar16 *end = (vec_uchar16 *)((uint8_t *)ls + size);

	while (p < end)
		*p++ = spu_splats((unsigned char)0);
}

/* LS of the job's in and out buffers: one slot of in_size and out_size bytes */
static uint32_t slot_size(const marsJobHeader *header)
{
	return MARS_JQ_LS_ROUND(header->in_size) + MARS_JQ_LS_ROUND(header->out_size);
}

/*
 * Lays out the buffers of a job of the loaded program in its in and out slot: as many slots of in
 * and out buffers after the program, or the queue's program area, as fit, up to 3, then scratch.
 * Returns 0 when the job does not fit.
 */
static int layout(const marsJobHeader *header, const marsJobDma *ro,
		  uint32_t buf, int exclusive)
{
	uint32_t ls, need = mars_jq_ls_job_need(&program, config.program_area, header, ro);

	/*
	 * submit refused jobs that do not fit: one that still does not, which only a descriptor or
	 * program changed after submit makes, is not run, but still counted as finished, with no
	 * error, so that its fence and group are not held up for good
	 */
	if (need > MARS_JQ_LS_JOB_MAX)
		return 0;

	slot_stride = slot_size(header);
	buf_count = 1;
	if (!exclusive && !(config.flags & MARS_JQ_FLAG_NO_PREFETCH)) {
		while (buf_count < 3 && need + buf_count * slot_stride <= MARS_JQ_LS_JOB_MAX)
			buf_count++;
	}

	ls = MARS_JQ_LS_PROGRAM + mars_jq_ls_programs(&program, config.program_area);
	env.in = (void *)(ls + buf * slot_stride);
	env.out = (header->flags & MARS_JOB_FLAG_INOUT) ? env.in :
		  (void *)((uint32_t)env.in + MARS_JQ_LS_ROUND(header->in_size));
	env.scratch = (void *)(ls + buf_count * slot_stride);

	return 1;
}

/* the inputs back to back, by one list DMA of the descriptor's input entries: fenced, after
 * what went before on tag */
static void inputs_load(void *in, const marsJob *job, uint32_t tag, int fenced)
{
	const marsJobHeader *header = &job->header;
	uint32_t size = header->num_in * sizeof(marsJobDma);

	if (!header->num_in)
		return;

	if (fenced)
		mfc_getlf(in, (uint64_t)header->dma_ea_high << 32, MARS_JOB_DMA(job), size, tag, 0, 0);
	else
		mfc_getl(in, (uint64_t)header->dma_ea_high << 32, MARS_JOB_DMA(job), size, tag, 0, 0);
}

/*
 * Whether the program whose header is loaded, at program_ea, is held with its text where it
 * runs. Either way it is held from now on: an entry is made for it, and those of programs it or,
 * without a program area, the job's buffers overwrite are dropped.
 */
static int __attribute__((noinline)) program_hold(uint64_t program_ea)
{
	vec_uint4 id = { program_ea >> 32, program_ea, program.stamp, 0 }, none = spu_splats(0u);
	uint32_t end = program.base + program.image_size + program.bss_size;
	uint32_t i, held = JQ_PROGRAMS_HELD, empty = JQ_PROGRAMS_HELD;

	for (i = 0; i < JQ_PROGRAMS_HELD; i++) {
		if (spu_extract(spu_gather(spu_cmpeq(meta->programs[i].id, id)), 0) == 0xf)
			held = i;
		else if (!config.program_area ||
			 (meta->programs[i].base < end && program.base < meta->programs[i].end))
			meta->programs[i].id = none;
		if (spu_extract(spu_gather(spu_cmpeq(meta->programs[i].id, none)), 0) == 0xf)
			empty = i;
	}
	if (held < JQ_PROGRAMS_HELD)
		return 1;

	if (empty == JQ_PROGRAMS_HELD)
		empty = meta->program_next++ % JQ_PROGRAMS_HELD;
	meta->programs[empty].id = id;
	meta->programs[empty].base = program.base;
	meta->programs[empty].end = end;
	return 0;
}

/*
 * Loads what the job needs but its inputs when they were prefetched: its descriptor, program and
 * read-only data, and lays out its buffers. Returns 0 when the job does not fit, and is not run.
 */
static int job_prepare(const struct jq_taken *taken)
{
	marsJob *job = job_desc(taken->slot);
	const marsJobHeader *header = &job->header;
	const marsJobDma *dma;
	uint32_t top, keep, i, same;

	if (!taken->loading) {
		load(job, taken->job_ea, taken->job_size);
		load_wait();
	}
	dma = MARS_JOB_DMA(job);

	/* a prefetched job finds its program's header loaded, or on its way */
	if (!taken->prefetched) {
		load(&program, header->program_ea, sizeof(program));
		program_ea = header->program_ea;
	}
	load_wait();

	if (!layout(header, dma + header->num_in, taken->buf, taken->exclusive))
		return 0;

	/* what is held for an older generation or another queue is void */
	if (meta->jq_ea != jq_ea || meta->generation != taken->generation) {
		meta->jq_ea = jq_ea;
		meta->generation = taken->generation;
		meta->num_ro = 0;
		for (i = 0; i < JQ_PROGRAMS_HELD; i++)
			meta->programs[i].id = spu_splats(0u);
	}

	keep = program_hold(header->program_ea) ? program.text_size : 0;
	if (program.image_size > keep)
		load((void *)(program.base + keep), program.image_ea + keep,
		     program.image_size - keep);
	zero((void *)(program.base + program.image_size), program.bss_size);

	/* read-only data from the top down: an entry stays while it and those above it are the same */
	top = MARS_JQ_LS_TOP;
	same = 1;
	for (i = 0; i < MARS_JOB_RO_MAX; i++) {
		const marsJobDma *ro = &dma[header->num_in + i];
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
	stack_top = top;

	/* an exclusive job has the LS between its scratch and its stack */
	env.free = 0;
	env.free_size = 0;
	if (taken->exclusive) {
		uint32_t free = (uint32_t)env.scratch + MARS_JQ_LS_ROUND(header->scratch_size);
		uint32_t stack = header->stack_size ? header->stack_size : MARS_JOB_STACK_SIZE_DEFAULT;
		uint32_t end = (top - stack) & ~(MARS_JQ_LS_ALIGN - 1);

		if (end > free) {
			env.free = (void *)free;
			env.free_size = end - free;
		}
	}

	if (taken->prefetched) {
		prefetch_wait();
		marsModuleDmaWait(taken->in_tag);
	} else
		inputs_load(env.in, job, JQ_DMA_TAG, 0);

	load_wait();

	/* code was loaded */
	spu_sync();

	env.num_ro = header->num_ro;
	env.dma_tag = slot_tag(taken->slot);
	env.job_ea = taken->job_ea;

	return 1;
}

/*
 * Whether next, laid out as the job prepared last, finds everything but its inputs as that job
 * leaves it: the same read-only data and buffer sizes, of the same generation, with two slots
 * laid out, and its gate open, so its inputs are final. Without a program area its buffers
 * follow its program, which must be the same; with one they follow the area, and its program's
 * text and data load once the job before finished.
 */
static int prefetch_fits(const struct jq_taken *next, const struct jq_taken *cur)
{
	const marsJobHeader *h = &job_desc(next->slot)->header;
	const marsJobHeader *c = &job_desc(cur->slot)->header;
	const marsJobDma *hro = MARS_JOB_DMA(job_desc(next->slot)) + h->num_in;
	uint32_t i;

	if (buf_count < 2 || next->exclusive || next->generation != cur->generation)
		return 0;
	if ((h->program_ea != c->program_ea && !config.program_area) || h->flags != c->flags ||
	    h->in_size != c->in_size || h->out_size != c->out_size ||
	    h->scratch_size != c->scratch_size || h->stack_size != c->stack_size ||
	    h->num_ro != c->num_ro)
		return 0;

	/* the entries cur left in LS, as meta tells them */
	for (i = 0; i < h->num_ro; i++) {
		if (meta->ro[i].ea != (((uint64_t)h->dma_ea_high << 32) | hro[i].eal) ||
		    meta->ro[i].size != hro[i].size)
			return 0;
	}

	return gate_open(next);
}

/*
 * The next job's descriptor arrived: start its inputs into the in and out slot after cur's if it
 * can run as cur did. When that is the slot of the job before cur, whose output may still be on
 * its way, the inputs come after that output, on its tag. The header of another program comes
 * too, as cur, prepared, needs its own no more.
 */
static void prefetch(struct jq_taken *next, const struct jq_taken *cur)
{
	uint64_t ea;

	prefetch_wait();

	if (!prefetch_fits(next, cur))
		return;

	next->buf = cur->buf + 1 == buf_count ? 0 : cur->buf + 1;
	next->in_tag = JQ_PREFETCH_TAG;
	if (pending_set && pending.buf == next->buf)
		next->in_tag = slot_tag(pending.slot);

	inputs_load((void *)((uint32_t)env.in + (next->buf - cur->buf) * slot_stride),
		    job_desc(next->slot), next->in_tag, next->in_tag != JQ_PREFETCH_TAG);
	next->prefetched = 1;

	ea = job_desc(next->slot)->header.program_ea;
	if (ea != program_ea) {
		load(&program, ea, sizeof(program));
		program_ea = ea;
	}
}

static void pending_finish(void)
{
	if (!pending_set)
		return;

	marsModuleDmaWait(slot_tag(pending.slot));
	count_done(&pending);
	pending_set = 0;
}

void __module_main(void)
{
	struct mars_jq_context *context = (struct mars_jq_context *)marsModuleGetWorkload();
	uint32_t max_jobs, ahead;

	/* a signal that came while the module ran is answered by looking at the ring below */
	marsModuleWorkloadSignalReset();

	jq_ea = context->jq_ea;
	module_index = context->index;
	idle_bit = 1 << module_index;
	head_ea = jq_ea + offsetof(struct mars_jq, head);
	group_ea = jq_ea + offsetof(struct mars_jq, group);
	held_ea = jq_ea + offsetof(struct mars_jq, held);

	load(&config, jq_ea, sizeof(config));
	load_wait();

	/* another module ran since: nothing it left in LS is ours */
	if (!marsModuleWorkloadQuery(marsModuleGetWorkloadId(),
				     MARS_WORKLOAD_QUERY_IS_MODULE_CACHED))
		meta->jq_ea = 0;

	max_jobs = config.jobs_per_take < MARS_JQ_BATCH_MAX ?
		config.jobs_per_take : MARS_JQ_BATCH_MAX;

	/* back from waiting off the SPU for a gate: the jobs left then come first */
	held_take();
	ahead = !(config.flags & MARS_JQ_FLAG_NO_PREFETCH);

	for (;;) {
		struct jq_taken cur, *next = 0;
		uint32_t entry;
		int run;

		/*
		 * The module leaves the SPU only here, with no job taken or unfinished, or in
		 * gate_wait(). Jobs left at a gate that opened come before those in the ring: the job
		 * that ran last may have opened it. A take may bring only barriers and invalidations:
		 * take again until a job came.
		 */
		if (batch_pos == batch_count) {
			if (held_ready) {
				pending_finish();
				if (held_take())
					continue;
			}
			if (!take(max_jobs, 0)) {
				pending_finish();
				if (!held_take())
					idle();
			}
			continue;
		}

		cur = batch[batch_pos++];

		/* the next job's descriptor comes while this one loads and runs, unless it runs alone */
		if (ahead && !cur.exclusive) {
			if (batch_pos == batch_count && !held_ready)
				take(max_jobs, 1);
			if (batch_pos < batch_count) {
				next = &batch[batch_pos];
				mfc_get(job_desc(next->slot), next->job_ea, next->job_size,
					JQ_PREFETCH_TAG, 0, 0);
				next->loading = 1;
			}
		}

		/*
		 * A job that is not prefetched may be laid out elsewhere, over the buffers of the job
		 * before; one whose gate is shut may wait for that job to count.
		 */
		if (!cur.prefetched || !gate_open(&cur))
			pending_finish();

		if (!gate_wait(&cur))
			continue;
		run = job_prepare(&cur);
		/* the next job's program header may come over cur's */
		entry = program.entry;

		if (next) {
			if (run)
				prefetch(next, &cur);
			else
				prefetch_wait();
		}

		/* the job before counts now if its output is out, not only once this one returned */
		if (pending_set) {
			mfc_write_tag_mask(1 << slot_tag(pending.slot));
			if (mfc_read_tag_status_immediate())
				pending_finish();
		}

		/* a job that does not fit its LS fails unrun */
		env.error = run ? 0 : MARS_ERROR_LIMIT;
		if (run)
			jq_job_call(entry, &env, job_desc(cur.slot), (void *)stack_top);

		/* the output of the job before went out while this one ran */
		pending_finish();

		/* this job's goes out while the next runs: it counts once it is in main memory */
		pending = cur;
		pending.error = env.error;
		pending_set = 1;

		/* but not that of a job that runs alone */
		if (cur.exclusive)
			pending_finish();
	}
}
