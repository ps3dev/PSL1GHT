#include <stddef.h>
#include <stdint.h>
#include <spu_mfcio.h>

#include <sys/spu_thread.h>
#include <sys/spu_event.h>

#include <dma/spu_dma.h>

#include <mars/error.h>

#include "callback_internal_types.h"
#include "kernel_internal_types.h"
#include "workload_internal_types.h"

#define MARS_KERNEL_STATUS_EXIT								0x1
#define MARS_KERNEL_STATUS_IDLE								0x2
#define MARS_KERNEL_STATUS_BUSY								0x4
#define MARS_KERNEL_STATUS_RETRY							0x8

#define MARS_KERNEL_UPDATE_HEADER_BITS_ACCESS				0x0
#define MARS_KERNEL_UPDATE_HEADER_BITS_STATE				0x1
#define MARS_KERNEL_UPDATE_HEADER_BITS_RESERVE				0x2

/* search_block: the waiting workloads, or the ready ones, waiting for a busy block or not */
#define MARS_KERNEL_SEARCH_WAITING					0x0
#define MARS_KERNEL_SEARCH_READY					0x1
#define MARS_KERNEL_SEARCH_READY_NOWAIT					0x2

/* kernel */
union mars_kernel_buffer kernel_buffer;
static struct mars_kernel_params kernel_params;
static uint64_t kernel_params_ea;

/* workload queue */
static struct mars_workload_queue_header queue_header;
static struct mars_workload_queue_block queue_block;

/* workload; workload_buf holds the context a schedule or unschedule begin hands to the module up
 * to its end, or the one get_workload_by_id read, up to the next syscall */
static struct mars_workload_context workload_buf;
static struct mars_workload_context workload;
static uint16_t workload_id;
static uint64_t workload_ea;
static uint8_t workload_state;
static uint8_t workload_is_cached;

/* workload module */
static struct mars_workload_module cached_workload_module;
static struct mars_workload_module *workload_module;
static uint8_t workload_module_is_cached;

/* workload module entry */
typedef void (*module_entry)(const struct mars_kernel_syscalls *kernel_syscalls);

/* defined in switch.S */
extern void workload_run(void);
extern void workload_exit(uint8_t state);

/* called by switch.S */
void __workload_run(void);
void __workload_exit(uint8_t state);

static void kernel_memcpy(void *dst, const void *src, int size)
{
	__vector const int *vptr_src = (__vector const int *)src;
	__vector int *vptr_dst = (__vector int *)dst;
	__vector int *vptr_end = (__vector int *)(dst + size);

	while (__builtin_expect(vptr_dst < vptr_end, 1))
		*vptr_dst++ = *vptr_src++;
}

/* Whether two 16-byte aligned buffers hold the same bytes (size a multiple of 16) */
static int __attribute__((noinline, optimize("no-unroll-loops", "no-modulo-sched"))) kernel_memeq(const void *s1, const void *s2, int size)
{
	__vector const unsigned int *vptr_1 = (__vector const unsigned int *)s1;
	__vector const unsigned int *vptr_2 = (__vector const unsigned int *)s2;
	__vector unsigned int diff = spu_splats(0u);

	for (; size > 0; size -= 16)
		diff = spu_or(diff, spu_xor(*vptr_1++, *vptr_2++));

	/* one bit for each word that is equal in all of them */
	return spu_extract(spu_gather(spu_cmpeq(diff, 0u)), 0) == 0xf;
}

/* Read a 128-byte line of the workload queue as one consistent snapshot, without locking it */
static void atomic_get(void *ls, uint64_t ea)
{
	mfc_getllar(ls, ea, 0, 0);
	mfc_read_atomic_status();
}

static uint32_t get_ticks()
{
	return kernel_params.kernel_ticks.offset - spu_read_decrementer();
}

static uint64_t get_mars_context_ea(void)
{
	return kernel_params.mars_context_ea;
}

static uint16_t get_kernel_id(void)
{
	return kernel_params.kernel_id;
}

static uint16_t get_workload_id(void)
{
	return workload_id;
}

static struct mars_workload_context *get_workload(void)
{
	return &workload;
}


static uint64_t get_workload_ea(uint16_t id)
{
	int context_index = id - (id / MARS_WORKLOAD_PER_BLOCK) - 1;

	return queue_header.context_ea +
			context_index * MARS_WORKLOAD_CONTEXT_SIZE;
				
}

static struct mars_workload_context *get_workload_by_id(uint16_t id)
{
	/* id is caller workload's id so return current workload */
	if (id == workload_id)
		return &workload;

	/* get the workload context from workload queue */
	dma_get(&workload_buf, get_workload_ea(id), MARS_WORKLOAD_CONTEXT_SIZE, MARS_KERNEL_DMA_TAG);
	dma_wait(MARS_KERNEL_DMA_TAG);

	return &workload_buf;
}

static uint64_t __attribute__((noinline)) get_block_ea(int block)
{
	/* the offset in one 32-bit value, for one 64-bit addition */
	return queue_header.queue_ea +
	       (uint32_t)(offsetof(struct mars_workload_queue, block) +
			  MARS_WORKLOAD_QUEUE_BLOCK_SIZE * block);
}

static uint64_t get_block_bits(uint16_t id)
{
	int block;
	int index;
	uint64_t block_ea;
	uint64_t block_bits;

	/* check function params */
	if (id > MARS_WORKLOAD_ID_MAX || !(id % MARS_WORKLOAD_PER_BLOCK))
		return 0;

	/* calculate block/index from id */
	block = id / MARS_WORKLOAD_PER_BLOCK;
	index = id % MARS_WORKLOAD_PER_BLOCK;
	
	/* calculate block ea */
	block_ea = get_block_ea(block);

	/* reading needs no lock: a snapshot of the block is enough */
	atomic_get(&kernel_buffer.workload_queue_block, block_ea);

	block_bits = kernel_buffer.workload_queue_block.bits[index];

	return block_bits;
}

/*
 * Update the queue header:
 * - MARS_KERNEL_UPDATE_HEADER_BITS_ACCESS: count an access, which wakes idle kernels
 * - MARS_KERNEL_UPDATE_HEADER_BITS_STATE: set the ready, waiting and priority bits of block from
 *   queue_block, which the caller holds locked
 * - MARS_KERNEL_UPDATE_HEADER_BITS_RESERVE: the same, after a workload of block was reserved; a
 *   block left with no ready workload keeps its ready bit, for the next kernel that finds the
 *   block empty to clear (in search_block)
 * The header is locked only if its bits change: every kernel locks it, so each lock spared is
 * one less wait for the others. The bits of a block change only under the block's lock, on the
 * host as here, so the header read while the caller holds the block shows them as they are.
 */
static void update_header_bits(int mode, int block)
{
	int index;
	uint16_t bits;
	uint8_t block_ready = MARS_WORKLOAD_BLOCK_READY_OFF;
	uint8_t block_waiting = MARS_WORKLOAD_BLOCK_WAITING_OFF;
	uint8_t block_priority = MARS_WORKLOAD_BLOCK_PRIORITY_MIN;

	if (mode != MARS_KERNEL_UPDATE_HEADER_BITS_ACCESS) {
		/* search through currently locked queue block workload bits */
		for (index = 1; index < MARS_WORKLOAD_PER_BLOCK; index++) {
			uint64_t *wl_bits = &queue_block.bits[index];
			uint8_t state = MARS_BITS_GET(wl_bits, WORKLOAD_STATE);

			/* workload state is ready so check priority */
			if (state & MARS_WORKLOAD_STATE_READY) {
				uint8_t priority =
					MARS_BITS_GET(wl_bits, WORKLOAD_PRIORITY);

				/* set block priority if higher then current */
				if (priority > block_priority)
					block_priority = priority;

				/* set block ready bit in header bits */
				block_ready = MARS_WORKLOAD_BLOCK_READY_ON;
			} else if (state & MARS_WORKLOAD_STATE_WAITING) {
				/* set block waiting bit in header bits */
				block_waiting = MARS_WORKLOAD_BLOCK_WAITING_ON;
			}
		}

		/* reserving runs no workload that waits, so with no ready one left nothing changes */
		if (mode == MARS_KERNEL_UPDATE_HEADER_BITS_RESERVE && !block_ready)
			return;

		/* leave the header alone if the bits of block stay the same */
		atomic_get(&kernel_buffer.workload_queue_header,
			   kernel_params.workload_queue_ea);
		bits = kernel_buffer.workload_queue_header.bits[block];
		MARS_BITS_SET(&bits, BLOCK_READY, block_ready);
		MARS_BITS_SET(&bits, BLOCK_WAITING, block_waiting);
		MARS_BITS_SET(&bits, BLOCK_PRIORITY, block_priority);
		if (bits == kernel_buffer.workload_queue_header.bits[block])
			return;
	}

	/* lock the queue header */
	mutex_lock_get(kernel_params.workload_queue_ea,
		       (struct mars_mutex *)&queue_header);

	/* set the info bits inside queue header for this queue block */
	if (mode != MARS_KERNEL_UPDATE_HEADER_BITS_ACCESS)
		queue_header.bits[block] = bits;

	/* increment the header access value */
	queue_header.access++;

	/* unlock the queue header */
	mutex_unlock_put(kernel_params.workload_queue_ea,
			 (struct mars_mutex *)&queue_header);
}

static int change_bits(uint16_t id,
		       int (*check_bits)(uint64_t bits, uint64_t param),
		       uint64_t check_bits_param,
		       uint64_t (*set_bits)(uint64_t bits, uint64_t param),
		       uint64_t set_bits_param,
		       void (*callback)(uint16_t id))
{
	int block;
	int index;
	uint64_t block_ea;
	uint64_t bits;

	/* check function params */
	if (id > MARS_WORKLOAD_ID_MAX || !(id % MARS_WORKLOAD_PER_BLOCK))
		return MARS_ERROR_PARAMS;

	/* calculate block/index from id */
	block = id / MARS_WORKLOAD_PER_BLOCK;
	index = id % MARS_WORKLOAD_PER_BLOCK;

	/* calculate block ea */
	block_ea = get_block_ea(block);

	/* lock the queue block */
	mutex_lock_get(block_ea, (struct mars_mutex *)&queue_block);

	/* check for valid state */
	if (check_bits &&
	    !(*check_bits)(queue_block.bits[index], check_bits_param)) {
		mutex_unlock_put(block_ea, (struct mars_mutex *)&queue_block);
		return MARS_ERROR_STATE;
	}

	/* reset workload queue bits and set state to new state */
	bits = (*set_bits)(queue_block.bits[index], set_bits_param);

	/* store new bits into queue block */
	queue_block.bits[index] = bits;

	/* if callback requested call it */
	if (callback)
		(*callback)(id);

	/* unlock the queue block */
	mutex_unlock_put(block_ea, (struct mars_mutex *)&queue_block);

	return MARS_SUCCESS;
}

static int check_state_bits(uint64_t bits, uint64_t state)
{
	return (MARS_BITS_GET(&bits, WORKLOAD_STATE) == state);
}

static int check_state_bits_not(uint64_t bits, uint64_t state)
{
	return !check_state_bits(bits, state);
}

static uint64_t set_state_bits(uint64_t bits, uint64_t state)
{
	MARS_BITS_SET(&bits, WORKLOAD_STATE, state);

	return bits;
}

static int change_state(uint16_t id,
			unsigned int old_state,
			unsigned int new_state,
			void (*callback)(uint16_t id))
{
	return change_bits(id,
			   check_state_bits, old_state,
			   set_state_bits, new_state,
		           callback);
}

static int workload_query(uint16_t id, int query)
{
	uint32_t bits;
	uint32_t state;

	/* these two are known here, without reading the queue */
	if (query == MARS_WORKLOAD_QUERY_IS_MODULE_CACHED)
		return workload_module_is_cached;
	if (query == MARS_WORKLOAD_QUERY_IS_CONTEXT_CACHED)
		return (id == workload_id && workload_is_cached);

	/* the state and the signal are in the upper word */
	bits = (uint32_t)(get_block_bits(id) >> 32);
	state = bits >> (MARS_BITS_SHIFT_WORKLOAD_STATE - 32);

	if (query == MARS_WORKLOAD_QUERY_IS_INITIALIZED)
		return state;
	if (query == MARS_WORKLOAD_QUERY_IS_SIGNAL_SET)
		return bits & (MARS_WORKLOAD_SIGNAL_ON << (MARS_BITS_SHIFT_WORKLOAD_SIGNAL - 32));

	/* ready, waiting, running and finished query the state bits in the same order */
	if ((unsigned int)(query - MARS_WORKLOAD_QUERY_IS_READY) >
	    MARS_WORKLOAD_QUERY_IS_FINISHED - MARS_WORKLOAD_QUERY_IS_READY)
		return 0;

	return state & (MARS_WORKLOAD_STATE_READY << (query - MARS_WORKLOAD_QUERY_IS_READY));
}

static uint64_t set_wait_id_bits(uint64_t bits, uint64_t id)
{
	MARS_BITS_SET(&bits, WORKLOAD_WAIT_ID, id);

	return bits;
}

static int workload_wait_set(uint16_t id)
{
	return change_bits(workload_id,
			   check_state_bits_not, MARS_WORKLOAD_STATE_NONE,
			   set_wait_id_bits, id,
			   NULL);
}

static int workload_wait_reset(void)
{
	return change_bits(workload_id,
			   NULL, 0,
			   set_wait_id_bits, MARS_WORKLOAD_ID_NONE,
			   NULL);
}

static uint64_t set_signal_bits(uint64_t bits, uint64_t signal)
{
	MARS_BITS_SET(&bits, WORKLOAD_SIGNAL, signal);

	return bits;
}

static int workload_signal_set(uint16_t id)
{
	int ret = change_bits(id,
			      check_state_bits_not, MARS_WORKLOAD_STATE_NONE,
			      set_signal_bits, MARS_WORKLOAD_SIGNAL_ON,
			      NULL);

	/* wake idle kernels to look for the signalled workload only now, with the signal stored and
	 * its block let go: woken before, one could read the block as it was, and sleep again */
	if (ret == MARS_SUCCESS)
		update_header_bits(MARS_KERNEL_UPDATE_HEADER_BITS_ACCESS, 0);

	return ret;
}

static int workload_signal_reset(void)
{
	return change_bits(workload_id,
			   NULL, 0,
			   set_signal_bits, MARS_WORKLOAD_SIGNAL_OFF,
			   NULL);
}

static void begin_callback(uint16_t id)
{
	/* get the workload context from workload queue */
	dma_get(&workload_buf, get_workload_ea(id),
		MARS_WORKLOAD_CONTEXT_SIZE, MARS_KERNEL_DMA_TAG);
	dma_wait(MARS_KERNEL_DMA_TAG);

	/* update queue header bits */
	update_header_bits(MARS_KERNEL_UPDATE_HEADER_BITS_STATE,
			   id / MARS_WORKLOAD_PER_BLOCK);
}

static void end_callback(uint16_t id)
{
	/* put the workload context into workload queue */
	dma_put((void *)&workload_buf, get_workload_ea(id),
		MARS_WORKLOAD_CONTEXT_SIZE, MARS_KERNEL_DMA_TAG);
	dma_wait(MARS_KERNEL_DMA_TAG);

	/* update queue header bits */
	update_header_bits(MARS_KERNEL_UPDATE_HEADER_BITS_STATE,
			   id / MARS_WORKLOAD_PER_BLOCK);
}

static uint64_t set_schedule_bits(uint64_t bits, uint64_t priority)
{
	/* set the info bits inside queue block for this workload */
	MARS_BITS_SET(&bits, WORKLOAD_STATE, MARS_WORKLOAD_STATE_SCHEDULING);
	MARS_BITS_SET(&bits, WORKLOAD_PRIORITY, priority);
	MARS_BITS_SET(&bits, WORKLOAD_COUNTER, MARS_WORKLOAD_COUNTER_MAX);
	MARS_BITS_SET(&bits, WORKLOAD_SIGNAL, MARS_WORKLOAD_SIGNAL_OFF);
	MARS_BITS_SET(&bits, WORKLOAD_WAIT_ID, MARS_WORKLOAD_ID_NONE);

	return bits;
}

static int workload_schedule_begin(uint16_t id, uint8_t priority,
				   struct mars_workload_context **workload)
{
	int ret;

	/* change bits necessary to begin scheduling */
	ret = change_bits(id,
			  check_state_bits, MARS_WORKLOAD_STATE_FINISHED,
			  set_schedule_bits, priority,
			  begin_callback);
	if (ret != MARS_SUCCESS)
		return ret;

	/* if requested set workload context pointer to return */
	if (workload)
		*workload = &workload_buf;

	return MARS_SUCCESS;
}

static int workload_schedule_end(uint16_t id, int cancel)
{
	return change_state(id,
			    MARS_WORKLOAD_STATE_SCHEDULING,
			    cancel ? MARS_WORKLOAD_STATE_FINISHED :
				     MARS_WORKLOAD_STATE_READY,
			    end_callback);
}

static int unscheduling_state_bits(uint64_t bits, uint64_t param)
{
	(void)param;

	uint8_t state = MARS_BITS_GET(&bits, WORKLOAD_STATE);

	return (state & (MARS_WORKLOAD_STATE_READY |
			 MARS_WORKLOAD_STATE_RUNNING |
			 MARS_WORKLOAD_STATE_WAITING));
}

static int workload_unschedule_begin(uint16_t id,
				struct mars_workload_context **workload)
{
	int ret;

	/* change bits necessary to begin unscheduling */
	ret = change_bits(id,
			  unscheduling_state_bits, 0,
			  set_state_bits, MARS_WORKLOAD_STATE_UNSCHEDULING,
			  begin_callback);
	if (ret != MARS_SUCCESS)
		return ret;

	/* if requested set workload context pointer to return */
	if (workload)
		*workload = &workload_buf;

	return MARS_SUCCESS;
}

static void notify_host_bits(uint64_t block_ea, int index);

static int workload_unschedule_end(uint16_t id)
{
	int ret;
	int block;
	int index;
	uint64_t block_ea;

	ret = change_state(id,
			   MARS_WORKLOAD_STATE_UNSCHEDULING,
			   MARS_WORKLOAD_STATE_FINISHED,
			   end_callback);
	if (ret != MARS_SUCCESS)
		return ret;

	/* a workload may wait for this one: wake idle kernels to look again,
	 * as the header bits may not have changed */
	update_header_bits(MARS_KERNEL_UPDATE_HEADER_BITS_ACCESS, 0);

	/* calculate block/index from id */
	block = id / MARS_WORKLOAD_PER_BLOCK;
	index = id % MARS_WORKLOAD_PER_BLOCK;

	/* calculate block ea */
	block_ea = get_block_ea(block);

	/* notify host */
	notify_host_bits(block_ea, index);

	return MARS_SUCCESS;
}

/* lv2's answer to an event the host's event queue has no room for (CELL_EBUSY) */
#define MARS_KERNEL_EVENT_BUSY		0x8001000A

/* the time to let the host's handler thread drain its queue before sending again: about 10 us in
 * decrementer ticks (79.8 MHz) */
#define MARS_KERNEL_EVENT_RETRY_TICKS	800

static void __attribute__((optimize("no-unroll-loops", "no-modulo-sched")))
host_signal_send(uint64_t watch_point_ea)
{
	/* spu_thread_send_event, inline: the kernel's inbound mailbox is never used, so it needs no
	 * check that it is empty */
	uint32_t event = (MARS_KERNEL_SPU_EVENT_PORT << EVENT_PORT_SHIFT) |
			 ((uint32_t)(watch_point_ea >> 32) & EVENT_DATA0_MASK);

	/* the host's event queue fills up when its handler thread falls behind; an event it turned
	 * away would leave a host thread waiting for good, so send it again until it is taken */
	for (;;) {
		uint32_t start;

		spu_writech(SPU_WrOutMbox, (uint32_t)watch_point_ea);
		spu_writech(SPU_WrOutIntrMbox, event);
		if (spu_readch(SPU_RdInMbox) != MARS_KERNEL_EVENT_BUSY)
			return;

		/* the decrementer counts down */
		start = spu_read_decrementer();
		while (start - spu_read_decrementer() <
		       MARS_KERNEL_EVENT_RETRY_TICKS)
			;
	}
}

static int host_callback_queue_push(void)
{
	uint64_t queue_ea = kernel_params.callback_queue_ea;
	/* not kernel_buffer, which mutex_unlock_put reads the lock into */
	struct mars_callback_queue *queue = (struct mars_callback_queue *)&queue_block;

	/* lock the queue */
	mutex_lock_get(queue_ea, (struct mars_mutex *)queue);

	/* check if queue is full */
	if (queue->count == MARS_CALLBACK_QUEUE_MAX) {
		mutex_unlock_put(queue_ea, (struct mars_mutex *)queue);
		return MARS_ERROR_LIMIT;
	}

	/* set the push flag to signal host of new item */
	queue->flag = MARS_CALLBACK_QUEUE_FLAG_PUSH;

	/* put workload id at tail of queue */
	queue->workload_id[queue->tail] = workload_id;

	/* increment count */
	queue->count++;

	/* increment tail */
	queue->tail++;

	/* wrap tail to front of queue if necessary */
	if (queue->tail == MARS_CALLBACK_QUEUE_MAX)
		queue->tail = 0;

	/* unlock the queue */
	mutex_unlock_put(queue_ea, (struct mars_mutex *)queue);

	return MARS_SUCCESS;
}

static int host_callback_set(uint64_t callback_ea,
			     const struct mars_callback_args *in)
{
	int ret;
	struct mars_workload_callback *callback =
		(struct mars_workload_callback *)
			((void *)&workload + MARS_WORKLOAD_MODULE_SIZE);

	/* set the callback function pointer into workload callback area */
	callback->callback_ea = callback_ea;

	/* input args specified so copy into workload data area */
	if (in)
		kernel_memcpy(&callback->callback_args, in,
			      MARS_CALLBACK_ARGS_SIZE);

	/* push workload id to callback queue */
	ret = host_callback_queue_push();
	if (ret != MARS_SUCCESS)
		return ret;

	/* notify host to process callback */
	host_signal_send(kernel_params.callback_queue_ea +
			 offsetof(struct mars_callback_queue, flag));

	return MARS_SUCCESS;
}

static int host_callback_reset(struct mars_callback_args *out)
{
	struct mars_workload_callback *callback =
		(struct mars_workload_callback *)
			((void *)&workload + MARS_WORKLOAD_MODULE_SIZE);

	/* output requested so dma from workload data area */
	if (out)
		kernel_memcpy(out, &callback->callback_args,
			      MARS_CALLBACK_ARGS_SIZE);

	return callback->callback_ret;
}

static struct mars_kernel_syscalls kernel_syscalls =
{
	get_ticks,
	get_mars_context_ea,
	get_kernel_id,
	get_workload_id,
	get_workload,
	get_workload_by_id,
	workload_exit,
	workload_query,
	workload_wait_set,
	workload_wait_reset,
	workload_signal_set,
	workload_signal_reset,
	workload_schedule_begin,
	workload_schedule_end,
	workload_unschedule_begin,
	workload_unschedule_end,
	host_signal_send,
	host_callback_set,
	host_callback_reset,
	mutex_lock_get,
	mutex_unlock_put,
	dma_get,
	dma_put,
	dma_wait
};

void __workload_run()
{
	/* call module entry function */
	((module_entry)workload_module->entry)(&kernel_syscalls);
}

void __workload_exit(uint8_t state)
{
	workload_state = state;
}

/*
 * Whether a waiting workload, with these bits in blk (block number block), can run again:
 * 1 when the workload it waits for has finished, 2 when it waits for a signal and has one,
 * 0 when it still has to wait.
 */
static int wait_is_over(int block, const struct mars_workload_queue_block *blk, uint64_t bits)
{
	uint16_t wait_id = MARS_BITS_GET(&bits, WORKLOAD_WAIT_ID);

	/* waiting for workload to finish so check its state */
	if (wait_id != MARS_WORKLOAD_ID_NONE) {
		const struct mars_workload_queue_block *wait_block = blk;
		int bl = wait_id / MARS_WORKLOAD_PER_BLOCK;
		int id = wait_id % MARS_WORKLOAD_PER_BLOCK;

		/* the workload is in another block, so fetch that one */
		if (block != bl) {
			wait_block = &kernel_buffer.workload_queue_block;
			atomic_get(&kernel_buffer.workload_queue_block, get_block_ea(bl));
		}

		return (MARS_BITS_GET(&wait_block->bits[id], WORKLOAD_STATE) &
			MARS_WORKLOAD_STATE_FINISHED) ? 1 : 0;
	}

	/* waiting for signal so check signal bit */
	return (MARS_BITS_GET(&bits, WORKLOAD_SIGNAL) &
		MARS_WORKLOAD_SIGNAL_ON) ? 2 : 0;
}

/*
 * Read the block at block_ea into queue_block, once no one holds it or waits to: what a holder
 * changes is written back only as it lets go, so a kernel that looked at it before would see it
 * as it was. A kernel woken with the others would otherwise queue up behind them all for the
 * one workload one of them takes; this one sleeps until the block changes, and takes no ticket.
 * With nowait it returns -1 for a busy block instead of sleeping, 0 once it read a free one.
 */
static inline int __attribute__((always_inline))
get_free_block(uint64_t block_ea, int nowait)
{
	spu_write_event_mask(MFC_LLR_LOST_EVENT);

	for (;;) {
		uint32_t status;

		/* drop an event left from before: one after the read below means the block changed */
		spu_write_event_ack(MFC_LLR_LOST_EVENT);

		atomic_get(&queue_block, block_ea);

		status = (uint32_t)(queue_block.bits[0] >> 32);
		if ((status >> 24) != MARS_MUTEX_LOCKED &&
		    ((status >> 8) & 0xff) == (status & 0xff))
			break;

		if (nowait)
			return -1;

		/* wait until the block is changed */
		spu_read_event_status();
	}

	spu_write_event_ack(MFC_LLR_LOST_EVENT);

	return 0;
}

/*
 * Lock the block at block_ea into queue_block at once, if no one holds it or waits for it: 0 if
 * it did, -1 if not. With queue it locks only a block the host holds with no one waiting for
 * it, by queuing for it, and -1 for any other: a free one is better looked at first. The
 * kernels woken together all find the same in a block; of them one takes it, and the others
 * look again later, rather than queue up for it one after another to find nothing left to do.
 * The lock is the mutex's own, released with mutex_unlock_put.
 */
typedef uint32_t kernel_mutex_word __attribute__((may_alias));

static int __attribute__((noinline)) block_try_lock(uint64_t block_ea, int queue)
{
	kernel_mutex_word *status = (kernel_mutex_word *)&queue_block;
	uint32_t bits;

	mfc_getllar(&queue_block, block_ea, 0, 0);
	mfc_read_atomic_status();

	/* the status as one word: lock, pad, current_id, next_id */
	bits = *status;
	if (((bits >> 8) & 0xff) != (bits & 0xff))
		return -1;
	if (queue)
		return (bits >> 16) == ((MARS_MUTEX_LOCKED << 8) | MARS_MUTEX_HOLDER_HOST) ?
		       mutex_lock_get(block_ea, (struct mars_mutex *)&queue_block) : -1;
	if ((bits >> 24) == MARS_MUTEX_LOCKED)
		return -1;

	/* lock it as a kernel, and take the next id, whose turn it is: both ids move past it, the
	 * carry of one that wraps undone */
	*status = (bits + ((MARS_MUTEX_LOCKED << 24) | 0x0101) -
		   ((bits & 0xff) == 0xff ? 0x10100 : 0)) | (MARS_MUTEX_HOLDER_KERNEL << 16);
	spu_dsync();

	mfc_putllc(&queue_block, block_ea, 0, 0);
	return (mfc_read_atomic_status() & MFC_PUTLLC_STATUS) ? -1 : 0;
}

/*
 * ready: reserve the workload in block to run next; if block has none, clear its ready bit.
 * !ready: make ready the waiting workloads in block whose wait is over.
 * Returns the index of a workload it reserved or made ready, -1 if none; with ready
 * MARS_KERNEL_SEARCH_READY_NOWAIT, -2 for a block busy or taken by another kernel first, without
 * waiting for it. A waiting workload another kernel took the block for first counts as made
 * ready, for a look again. With MARS_KERNEL_SEARCH_READY it queues for a block the host holds
 * with no one waiting for it, else waits until the block is free and looks.
 */
static int search_block(int block, int ready)
{
	int i;
	int index = -1;
	uint8_t max_priority = 0;
	uint16_t max_counter = 0;
	uint64_t block_ea = get_block_ea(block);

	/* waiting for a busy block with a ready workload: queue for it if the host holds it and no
	 * one else waits yet, so as to come in right after the host while it schedules; else wait
	 * until it is free and look, which finds the workload taken after another kernel's turn,
	 * without locking, and reads the block only as it changes */
	if (ready == MARS_KERNEL_SEARCH_READY && !block_try_lock(block_ea, 1))
		goto locked;

	/* look without the lock first, as locking writes the block back and so disturbs every other
	 * kernel that reads it */
	if (get_free_block(block_ea, ready == MARS_KERNEL_SEARCH_READY_NOWAIT))
		return -2;

	if (ready) {
		for (i = 1; i < MARS_WORKLOAD_PER_BLOCK; i++)
			if (MARS_BITS_GET(&queue_block.bits[i], WORKLOAD_STATE) &
			    MARS_WORKLOAD_STATE_READY)
				break;

		/* none ready: the ready bit is stale, and needs the lock to clear, unless another
		 * kernel cleared it already */
		if (i == MARS_WORKLOAD_PER_BLOCK) {
			atomic_get(&kernel_buffer.workload_queue_header,
				   kernel_params.workload_queue_ea);
			if (!MARS_BITS_GET(&kernel_buffer.workload_queue_header.bits[block],
					   BLOCK_READY))
				return -1;
		}
	} else {
		/* most passes find no wait over */
		for (i = 1; i < MARS_WORKLOAD_PER_BLOCK; i++) {
			uint64_t bits = queue_block.bits[i];

			if ((MARS_BITS_GET(&bits, WORKLOAD_STATE) &
			     MARS_WORKLOAD_STATE_WAITING) &&
			    wait_is_over(block, &queue_block, bits))
				break;
		}

		if (i == MARS_WORKLOAD_PER_BLOCK)
			return -1;
	}

	/* lock the queue block unless another kernel took it first, which gives 0 for a wait over,
	 * -1 after waiting for a busy block and -2 for one passed over */
	if (block_try_lock(block_ea, 0))
		return -ready;

locked:
	/* search through all workloads in block */
	for (i = 1; i < MARS_WORKLOAD_PER_BLOCK; i++) {
		uint64_t *bits   = &queue_block.bits[i];
		uint8_t state    = MARS_BITS_GET(bits, WORKLOAD_STATE);
		uint8_t priority = MARS_BITS_GET(bits, WORKLOAD_PRIORITY);
		uint16_t counter = MARS_BITS_GET(bits, WORKLOAD_COUNTER);

		/* found workload in ready state */
		if (ready && (state & MARS_WORKLOAD_STATE_READY)) {
			/* compare priority and counter with previous ones */
			if (index < 0 || priority > max_priority ||
			  (priority == max_priority && counter > max_counter)) {
				index = i;
				max_counter = counter;
				max_priority = priority;
			}

			/* increment wait counter without overflowing */
			if (counter < MARS_WORKLOAD_COUNTER_MAX)
				MARS_BITS_SET(bits, WORKLOAD_COUNTER,
					      counter + 1);
		/* found workload in waiting state */
		} else if (!ready && (state & MARS_WORKLOAD_STATE_WAITING)) {
			int over = wait_is_over(block, &queue_block, *bits);

			/* wait is over so reset what it waited for */
			if (over == 1)
				MARS_BITS_SET(bits, WORKLOAD_WAIT_ID,
					      MARS_WORKLOAD_ID_NONE);
			else if (over == 2)
				MARS_BITS_SET(bits, WORKLOAD_SIGNAL,
					      MARS_WORKLOAD_SIGNAL_OFF);

			if (over) {
				MARS_BITS_SET(bits, WORKLOAD_STATE,
					      MARS_WORKLOAD_STATE_READY);

				index = i;
			}
		}
	}

	/* index is set so reserve the runnable workload */
	if (index >= 0 && ready) {
		/* update the current state of the workload */
		MARS_BITS_SET(&queue_block.bits[index],
			      WORKLOAD_STATE,
			      MARS_WORKLOAD_STATE_RUNNING);

		/* reset the counter for reserved workload */
		MARS_BITS_SET(&queue_block.bits[index],
			      WORKLOAD_COUNTER,
			      MARS_WORKLOAD_COUNTER_MIN);

		/* check if kernel ran this workload most recently */
		workload_is_cached =
			(workload_id ==
			 MARS_WORKLOAD_PER_BLOCK * block + index) &&
			(kernel_params.kernel_id ==
			 MARS_BITS_GET(&queue_block.bits[index],
				       WORKLOAD_KERNEL_ID));

		/* set the kernel id of this kernel into block bits */
		MARS_BITS_SET(&queue_block.bits[index],
			      WORKLOAD_KERNEL_ID,
			      kernel_params.kernel_id);
	}

	/* update queue header bits */
	update_header_bits(index >= 0 && ready ?
			   MARS_KERNEL_UPDATE_HEADER_BITS_RESERVE :
			   MARS_KERNEL_UPDATE_HEADER_BITS_STATE, block);

	/* unlock the queue block */
	mutex_unlock_put(block_ea, (struct mars_mutex *)&queue_block);

	/* returns -1 if no runnable workload found */
	return index;
}

/* Called after the workload's finished state is stored, with its block unlocked */
static void notify_host_bits(uint64_t block_ea, int index)
{
	uint64_t bits_ea =
		block_ea +
		offsetof(struct mars_workload_queue_block, bits) +
		sizeof(uint64_t) * index;

	/* signalling the host waits for lv2, so do it only if a host thread waits for a workload.
	 * A host thread counts itself in the queue header before it reads the workload's state;
	 * this reads the count after the state was stored, so one of the two sees the other. */
	atomic_get(&kernel_buffer.workload_queue_header,
		   kernel_params.workload_queue_ea);
	if (!(kernel_buffer.workload_queue_header.flag &
	      MARS_WORKLOAD_QUEUE_FLAG_HOST_WAIT_MASK))
		return;

	host_signal_send(bits_ea);
}

/*
 * The number of blocks to scan in the queue header: up to the end of the last quadword with a
 * block bit set, as the host fills blocks from the first. A scan of all 50 would branch on every
 * one. The header is 8 quadwords of 8 halfwords, the block bits the last 50: quadword 1 holds
 * blocks 0 and 1, so these are always scanned, and quadword n ends with block 8n - 7.
 */
static inline int __attribute__((always_inline))
header_blocks(void)
{
	const vec_uint4 *qw = (const vec_uint4 *)&queue_header;
	vec_uint4 used = spu_splats((unsigned int)((MARS_BITS_MASK_BLOCK_READY |
						    MARS_BITS_MASK_BLOCK_WAITING) * 0x10001));
	int n = MARS_WORKLOAD_QUEUE_HEADER_SIZE / 16;

	/* the block bits of the 8 halfwords of a quadword, or'ed together */
	while (--n > 1 && !spu_extract(spu_orx(spu_and(qw[n], used)), 0))
		;

	return n * 8 - 6;
}

/* the block the next search for a ready block starts at */
static int first_block;

static int workload_reserve(void)
{	
	int i;
	int block;
	int limit;
	int busy = -1;
	int index;
	int retry = 0;
	uint8_t max_block_priority = 0;

	/* get the workload queue header */
	dma_get(&queue_header, kernel_params.workload_queue_ea,
		MARS_WORKLOAD_QUEUE_HEADER_SIZE, MARS_KERNEL_DMA_TAG);
	dma_wait(MARS_KERNEL_DMA_TAG);

	/* return exit status if exit flag is set from host */
	if (queue_header.flag & MARS_WORKLOAD_QUEUE_FLAG_EXIT)
		return MARS_KERNEL_STATUS_EXIT;

	/* search workload queue header for the highest priority ready block; of
	 * equal ones take the first from first_block on, which moves past each
	 * block served, so this kernel serves them in turn */
scan:
	/* the blocks in use: first_block may be past them after blocks were freed */
	block = -1;
	limit = header_blocks();
	i = first_block = first_block < limit ? first_block : 0;
	do {
		uint16_t *bits = &queue_header.bits[i];
		uint8_t block_ready    = MARS_BITS_GET(bits, BLOCK_READY);
		uint8_t block_waiting  = MARS_BITS_GET(bits, BLOCK_WAITING);
		uint8_t block_priority = MARS_BITS_GET(bits, BLOCK_PRIORITY);

		/* block is ready so check scheduling conditions */
		if (block_ready &&
		    (block < 0 || block_priority > max_block_priority)) {
			block = i;
			max_block_priority = block_priority;
		}

		/* block is waiting so check block */
		if (block_waiting)
			retry |= (search_block(i, MARS_KERNEL_SEARCH_WAITING) >= 0);

		if (++i == limit)
			i = 0;
	} while (i != first_block);

	if (block < 0) {
		/* every ready block was busy or had none: queue for the first busy one if the host
		 * holds it and no one else waits for it, else wait until it is free */
		if (busy >= 0) {
			block = busy;
			index = search_block(block, MARS_KERNEL_SEARCH_READY);
			goto found;
		}

		/* no runnable workload found */
		return retry ?
			MARS_KERNEL_STATUS_RETRY : MARS_KERNEL_STATUS_IDLE;
	}

	/* search block for workload index to run, passing over it if it is busy: another kernel is
	 * likely taking the workload in it, while another block may have one free to take */
	index = search_block(block, MARS_KERNEL_SEARCH_READY_NOWAIT);
	if (index < 0) {
		if (index < -1 && busy < 0)
			busy = block;

		/* scan the other ready blocks; the header is changed here, so idle_wait must not
		 * compare it: retry */
		MARS_BITS_SET(&queue_header.bits[block], BLOCK_READY,
			      MARS_WORKLOAD_BLOCK_READY_OFF);
		max_block_priority = 0;
		retry = 1;
		goto scan;
	}

found:
	/* start the next search past the block tried last, whether it gave a workload or not */
	first_block = block + 1 < MARS_WORKLOAD_NUM_BLOCKS ? block + 1 : 0;

	if (index < 0)
		return MARS_KERNEL_STATUS_RETRY;

	/* set global workload info based on workload_id */
	workload_id = MARS_WORKLOAD_PER_BLOCK * block + index;
	workload_ea = get_workload_ea(workload_id);
	workload_module = (struct mars_workload_module *)&workload;

	/* get the workload context code from workload queue */
	dma_get(&workload, workload_ea, 
		MARS_WORKLOAD_CONTEXT_SIZE, MARS_KERNEL_DMA_TAG);
	dma_wait(MARS_KERNEL_DMA_TAG);
	
	return MARS_KERNEL_STATUS_BUSY;
}

static void workload_release(void)
{
	int unscheduled;
	int block = workload_id / MARS_WORKLOAD_PER_BLOCK;
	int index = workload_id % MARS_WORKLOAD_PER_BLOCK;
	uint64_t block_ea = get_block_ea(block);
	uint8_t state;

	/* lock the queue block */
	mutex_lock_get(block_ea, (struct mars_mutex *)&queue_block);

	/* get current state */
	state = MARS_BITS_GET(&queue_block.bits[index], WORKLOAD_STATE);

	/* if state is unscheduling or finished, it (was/will be) aborted */
	unscheduled = state & (MARS_WORKLOAD_STATE_UNSCHEDULING |
			       MARS_WORKLOAD_STATE_FINISHED);

	if (!unscheduled) {
		/* put the workload context into workload queue */
		dma_put(&workload, workload_ea,
			MARS_WORKLOAD_CONTEXT_SIZE, MARS_KERNEL_DMA_TAG);
		dma_wait(MARS_KERNEL_DMA_TAG);

		/* update current workload state in workload queue block */
		MARS_BITS_SET(&queue_block.bits[index], WORKLOAD_STATE,
			      workload_state);

		/* update queue header bits */
		update_header_bits(MARS_KERNEL_UPDATE_HEADER_BITS_STATE, block);
	}

	/* unlock the queue block */
	mutex_unlock_put(block_ea, (struct mars_mutex *)&queue_block);

	/* workload state is finished so notify host */
	if (!unscheduled && (workload_state & MARS_WORKLOAD_STATE_FINISHED))
		notify_host_bits(block_ea, index);
}

static void workload_module_load(void)
{
	__vector unsigned char *bss_ptr, *bss_end;

	workload_module_is_cached =
		kernel_memeq(&cached_workload_module, workload_module,
			     MARS_WORKLOAD_MODULE_SIZE);

	/* only reload the readonly text segment if different from cached */
	if (!workload_module_is_cached) {
		/* store the current cached workload module ea */
		kernel_memcpy(&cached_workload_module, workload_module,
			      MARS_WORKLOAD_MODULE_SIZE);

		/* load the text into mpu storage from host storage */
		dma_get((void *)workload_module->text_vaddr,
			workload_module->text_ea,
			workload_module->text_size,
			MARS_KERNEL_DMA_TAG);
	}

	/* load the read-write data segment */
	dma_get((void *)workload_module->data_vaddr,
		workload_module->data_ea,
		workload_module->data_size,
		MARS_KERNEL_DMA_TAG);

	/* 0 the bss segment */
	bss_ptr = (__vector unsigned char *)(workload_module->data_vaddr +
					     workload_module->data_size);
	bss_end = (__vector unsigned char *)((void *)bss_ptr +
					     workload_module->bss_size);

	while (__builtin_expect(bss_ptr < bss_end, 1))
		*bss_ptr++ = spu_splats((unsigned char)0);

	dma_wait(MARS_KERNEL_DMA_TAG);

	/* sync before executing loaded code */
	spu_sync();
}

static void idle_wait(void)
{
	struct mars_workload_queue_header *cur_queue_header =
		&kernel_buffer.workload_queue_header;

	/* set event mask for the lost event */
	spu_write_event_mask(MFC_LLR_LOST_EVENT);

	/* drop an event left by an earlier reservation (atomic_get leaves one): a change made since
	 * the queue header was last read is caught by the compare below instead */
	spu_write_event_ack(MFC_LLR_LOST_EVENT);

	/* get current atomic state of queue header */
	mfc_getllar(cur_queue_header, kernel_params.workload_queue_ea, 0, 0);
	mfc_read_atomic_status();

	/* check if queue header has been modified since we last fetched it */
	if (kernel_memeq(&queue_header, cur_queue_header,
			 MARS_WORKLOAD_QUEUE_HEADER_SIZE)) {
		/* wait until queue header is modified */
		spu_read_event_status();
	}

	/* clear the lost event */
	spu_write_event_ack(MFC_LLR_LOST_EVENT);
}

static void get_params(void)
{
	/* set event mask for the lost event */
	spu_write_event_mask(MFC_LLR_LOST_EVENT);

	/* set sync begin flag so host knows to begin sync process */
	do {
		mfc_getllar(&kernel_params, kernel_params_ea, 0, 0);
		mfc_read_atomic_status();

		/* set the flag */
		kernel_params.kernel_ticks.flag =
			MARS_KERNEL_TICKS_FLAG_SYNC_BEGIN;
		spu_dsync();

		mfc_putllc(&kernel_params, kernel_params_ea, 0, 0);
	} while (mfc_read_atomic_status() & MFC_PUTLLC_STATUS);

	/* get the tick offset from host and check if sync end flag is set */
	do {
		spu_write_event_ack(MFC_LLR_LOST_EVENT);

		mfc_getllar(&kernel_params, kernel_params_ea, 0, 0);
		mfc_read_atomic_status();

		/* host set the sync end flag so finish */
		if (kernel_params.kernel_ticks.flag &
		    MARS_KERNEL_TICKS_FLAG_SYNC_END)
			break;

		spu_read_event_status();
	} while (1);

	/* now, kernel parameters, including offset of tick counters,
	 * are stored in 'kernel_params'.
	 */

	/* start decrementer */
	spu_write_decrementer(0);

	/* clear any remnant lost event */
	spu_write_event_ack(MFC_LLR_LOST_EVENT);
}

int main(uint64_t params_ea)
{
	kernel_params_ea = params_ea;

	get_params();

	do {
		int status = workload_reserve();

		if (status & MARS_KERNEL_STATUS_BUSY) {
			workload_module_load();
			workload_run();
			workload_release();
		} else if (status & MARS_KERNEL_STATUS_IDLE) {
			idle_wait();
		} else if (status & MARS_KERNEL_STATUS_EXIT) {
			break;
		}
	} while (1);

	host_signal_send(MARS_HOST_SIGNAL_EXIT);

	return MARS_SUCCESS;
}


void exit(int rc)
{
	spu_thread_exit(rc);
	for(;;)
		;
}
