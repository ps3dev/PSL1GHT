#include <errno.h>
#include <limits.h>

#include <sys/thread.h>

#include <sys/mutex.h>
#include <sys/cond.h>

#include <mars/base.h>
#include <mars/error.h>

/*
 * Threads waiting for a value in EA to change sleep on a condition variable chosen by the address
 * they watch, so a signal wakes only the threads of its bucket rather than every waiting thread.
 * All buckets share one mutex, which a waiting thread holds from testing its value until it
 * sleeps, and a signalling thread takes: no signal is lost in between.
 */
#define MARS_EA_COND_BUCKETS		16

static sys_cond_t eaCond[MARS_EA_COND_BUCKETS];
static sys_mutex_t eaCondMutex;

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
}

int mars_ea_cond_wait(uint64_t watch_point_ea,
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
