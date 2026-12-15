#ifndef __MARS_CONTEXT_INTERNAL_H__
#define __MARS_CONTEXT_INTERNAL_H__

#include <ppu-types.h>
#include <sys/mutex.h>
#include <sys/thread.h>
#include <sys/spu.h>
#include <sys/event_queue.h>

#define MARS_SHARED_CONTEXT_MAX				16

/* How often a thread checks something the SPUs will soon change before it gives up its time slice */
#define MARS_SPIN_MAX						256

/*
 * One step of waiting for the SPUs (or another thread): mostly a short pause, which lets the other
 * hardware thread of the PPU run, and every MARS_SPIN_MAX steps a yield, so that a thread this
 * one waits for gets to run. spins starts at 0.
 */
static inline void mars_spin_wait(int *spins)
{
	if (++*spins < MARS_SPIN_MAX) {
		__asm__ volatile ("or 31,31,31" : : : "memory");	/* __db16cyc */
	} else {
		*spins = 0;
		sysThreadYield();
	}
}

/*
 * mars_ea_cond_wait in two steps: mars_ea_cond_spin watches the value for a short time and returns
 * <0 if test_cond still fails, mars_ea_cond_sleep sleeps until a signal makes test_cond pass.
 */
int mars_ea_cond_spin(uint64_t watch_point_ea,
		      int (*test_cond)(uint32_t , void *),
		      void *test_cond_param);
int mars_ea_cond_sleep(uint64_t watch_point_ea,
		       int (*test_cond)(uint32_t , void *),
		       void *test_cond_param);

typedef struct {
	uint32_t num_spu;
	uint32_t spu_prio;
	uint32_t ppu_prio;
	sys_event_queue_t spu_ppu_event_queue;
	sys_ppu_thread_t ppu_handler_thread;
	sys_spu_group_t spu_thread_group;
	sys_spu_thread_t *spu_threads;
	sysSpuImage spu_image;
} mars_mpu_context_t;

typedef sys_mutex_t mars_host_mutex_t;
typedef sys_ppu_thread_t mars_callback_t;

struct mars_context {
	/* parameters for the MARS kernel */
	uint64_t kernel_params_ea;
	/* workload queue where workloads are added */
	uint64_t workload_queue_ea;
	/* callback queue where host callback requests are added */
	uint64_t callback_queue_ea;
	/* reference count */
	uint32_t reference_count;
	/* num of mpu context threads */
	uint32_t mpu_context_count;
	/* the block, of the first mpu_context_count ones, the next workload added is put in first;
	 * only a hint, so it needs no lock */
	uint32_t next_block;
	/* array of mpu contexts */
	mars_mpu_context_t *mpu_context;
	/* callback handler */
	mars_callback_t callback_handler;
};

int mars_mpu_max(uint32_t *num);
int mars_mpu_run(mars_mpu_context_t *mpu);
int mars_mpu_initialize(mars_mpu_context_t *mpu, uint64_t params_ea, uint32_t idx);
int mars_mpu_create(mars_mpu_context_t *mpu, uint32_t num_mpus, uint32_t spu_prio, uint32_t ppu_prio);
int mars_mpu_wait_all(mars_mpu_context_t *mpu);

int mars_workload_queue_create(struct mars_context *mars);
int mars_workload_queue_destroy(struct mars_context *mars);
int mars_workload_queue_exit(struct mars_context *mars);

int mars_callback_queue_create(struct mars_context *mars, uint32_t ppu_prio);
int mars_callback_queue_destroy(struct mars_context *mars);
int mars_callback_queue_exit(struct mars_context *mars);

int mars_host_mutex_lock(mars_host_mutex_t *mutex);
int mars_host_mutex_unlock(mars_host_mutex_t *mutex);

extern mars_host_mutex_t mars_shared_context_lock;

#endif
