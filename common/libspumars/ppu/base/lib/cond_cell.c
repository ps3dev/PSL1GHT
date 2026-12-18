#include <errno.h>
#include <limits.h>
#include <stdint.h>

#include <sys/thread.h>

#include <sys/mutex.h>
#include <sys/cond.h>
#include <sys/systime.h>

#include <mars/base.h>
#include <mars/error.h>

#include "context_internal.h"

/*
 * Threads waiting for a value in EA to change sleep on a condition variable chosen by the address
 * they watch, so a signal wakes only the threads of its bucket rather than every waiting thread.
 * All buckets share one mutex, which a waiting thread holds from testing its value until it
 * sleeps, and a signalling thread takes: no signal is lost in between.
 */
#define MARS_EA_COND_BUCKETS		16

/*
 * How long a thread watches the value before it sleeps. Sleeping costs two thread wakeups when the
 * SPU signals, the event handler thread's and the waiting thread's, which take longer than most
 * waits for an SPU: watching for this long answers those without either.
 */
#define MARS_EA_COND_SPIN_USEC		20

static sys_cond_t eaCond[MARS_EA_COND_BUCKETS];
static sys_mutex_t eaCondMutex;
static uint64_t eaCondSpinTicks;	/* MARS_EA_COND_SPIN_USEC in timebase ticks */
static uint64_t eaCondTicksPerSec;	/* timebase frequency */

/* Watch points are workload queue bits 8 bytes apart in blocks of 128, and other 128-byte aligned
 * structures: mix the bits above the first 3 */
static inline sys_cond_t ea_cond(uint64_t watch_point_ea)
{
	uint32_t h = (uint32_t)(watch_point_ea >> 3);

	h ^= (h >> 4) ^ (h >> 8);
	return eaCond[h & (MARS_EA_COND_BUCKETS - 1)];
}

static void __mars_ea_cond_init() __attribute__((constructor(105)));
static void __mars_ea_cond_init()
{
	int i;
	sys_cond_attr_t cattr;
	sys_mutex_attr_t mattr;

	sysCondAttrInitialize(cattr);
	sysMutexAttrInitialize(mattr);

	sysMutexCreate(&eaCondMutex, &mattr);
	for (i = 0; i < MARS_EA_COND_BUCKETS; i++)
		sysCondCreate(&eaCond[i], eaCondMutex, &cattr);

	eaCondTicksPerSec = sysGetTimebaseFrequency();
	eaCondSpinTicks = eaCondTicksPerSec * MARS_EA_COND_SPIN_USEC / 1000000;
}

/* the timebase, read again when its low word reads 0, as __gettime in ppu-asm.h does on the Cell */
static inline uint64_t timebase(void)
{
	uint64_t tb;

	do
		__asm__ volatile ("mftb %0" : "=r" (tb));
	while (!(uint32_t)tb);
	return tb;
}

int mars_ea_cond_spin(uint64_t watch_point_ea,
		      int (*test_cond)(uint32_t , void *),
		      void *test_cond_param)
{
	uint64_t end = timebase() + eaCondSpinTicks;

	do {
		uint32_t val = *(volatile uint32_t *)mars_ea_to_ptr(watch_point_ea);
		int ret = (*test_cond)(val, test_cond_param);

		if (ret >= 0) {
			/* what the value announces is read after it */
			__asm__ volatile ("lwsync" : : : "memory");
			return ret;
		}

		__asm__ volatile ("or 31,31,31" : : : "memory");	/* __db16cyc */
	} while (timebase() < end);

	return -1;
}

int mars_ea_cond_wait(uint64_t watch_point_ea,
		      int (*test_cond)(uint32_t , void *),
		      void *test_cond_param)
{
	int ret = mars_ea_cond_spin(watch_point_ea, test_cond, test_cond_param);

	if (ret >= 0)
		return ret;

	return mars_ea_cond_sleep(watch_point_ea, test_cond, test_cond_param);
}

int mars_ea_cond_sleep(uint64_t watch_point_ea,
		       int (*test_cond)(uint32_t , void *),
		       void *test_cond_param)
{
	volatile int ret;
	sys_cond_t cond = ea_cond(watch_point_ea);

	sysMutexLock(eaCondMutex, 0);
	do {
		volatile uint32_t val = (volatile uint32_t)mars_ea_get_uint32(watch_point_ea);

		ret = (volatile int)(*test_cond)(val, test_cond_param);
		if (ret >= 0)
			break;

		sysCondWait(cond, 0);
	} while(ret < 0);
	sysMutexUnlock(eaCondMutex);

	return ret;
}

/* usec in timebase ticks, and back rounded up, split so that neither product overflows; a usec
 * with more ticks than fit, such as UINT64_MAX, is UINT64_MAX ticks: a wait without end */
static inline uint64_t usec_to_ticks(uint64_t usec)
{
	if (usec / 1000000 >= UINT64_MAX / eaCondTicksPerSec)
		return UINT64_MAX;
	return usec / 1000000 * eaCondTicksPerSec + usec % 1000000 * eaCondTicksPerSec / 1000000;
}

static inline uint64_t ticks_to_usec(uint64_t ticks)
{
	return ticks / eaCondTicksPerSec * 1000000 +
		(ticks % eaCondTicksPerSec * 1000000 + eaCondTicksPerSec - 1) / eaCondTicksPerSec;
}

/* sysCondWait's timeout counts from each wait, and a wakeup for another address in the bucket
 * starts another: so the end is kept in timebase ticks, and each wait gets what is left of it */
int mars_ea_cond_sleep_timeout(uint64_t watch_point_ea,
			       int (*test_cond)(uint32_t , void *),
			       void *test_cond_param, uint64_t usec)
{
	volatile int ret;
	sys_cond_t cond = ea_cond(watch_point_ea);
	uint64_t now = timebase(), ticks = usec_to_ticks(usec);
	uint64_t end = ticks > UINT64_MAX - now ? UINT64_MAX : now + ticks;

	sysMutexLock(eaCondMutex, 0);
	for (;;) {
		volatile uint32_t val = (volatile uint32_t)mars_ea_get_uint32(watch_point_ea);

		ret = (volatile int)(*test_cond)(val, test_cond_param);
		if (ret >= 0)
			break;

		now = timebase();
		if (now >= end)
			break;

		usec = ticks_to_usec(end - now);
		sysCondWait(cond, usec ? usec : 1);	/* a timeout of 0 waits without one */
	}
	sysMutexUnlock(eaCondMutex);

	return ret;
}

/* broadcast is ignored: threads watching other addresses can share the bucket, and waking only one
 * thread could wake the wrong one, so every thread in the bucket wakes and tests its value again */
int mars_ea_cond_signal(uint64_t watch_point_ea, int broadcast)
{
	(void)broadcast;

	sysMutexLock(eaCondMutex, 0);
	sysCondBroadcast(ea_cond(watch_point_ea));
	sysMutexUnlock(eaCondMutex);
	return MARS_SUCCESS;
}
