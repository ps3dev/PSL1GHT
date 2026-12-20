#include <ppu_intrinsics.h>
#include <unistd.h>

#include <sys/thread.h>

#include <mars/base.h>
#include <mars/error.h>
#include <mars/mutex.h>

#include "context_internal.h"
#include "kernel_internal_types.h"

union mars_mutex_header {
	marsMutexStatus status;
	uint32_t bits;
};

static void init_status(marsMutexStatus *status)
{
	status->lock = MARS_MUTEX_UNLOCKED;
	status->current_id = 0;
	status->next_id = 0;
}


int marsMutexCreate(uint64_t *mutex_ea_ret)
{
	marsMutex *mutex;
	uint64_t mutex_ea;

	if (!mutex_ea_ret)
		return MARS_ERROR_NULL;

	mutex_ea = marsEaMemalign(MARS_MUTEX_ALIGN, MARS_MUTEX_SIZE);
	if (!mutex_ea)
		return MARS_ERROR_MEMORY;

	mutex = marsEaToPtr(mutex_ea);

	init_status(&mutex->status);
	__lwsync();

	*mutex_ea_ret = mutex_ea;

	return MARS_SUCCESS;
}

int marsMutexDestroy(uint64_t mutex_ea)
{
	if (!mutex_ea)
		return MARS_ERROR_NULL;

	marsEaFree(mutex_ea);

	return MARS_SUCCESS;
}

int marsMutexReset(uint64_t mutex_ea)
{
	marsMutex *mutex = marsEaToPtr(mutex_ea);

	if (!mutex_ea)
		return MARS_ERROR_NULL;

	init_status(&mutex->status);
	__lwsync();

	return MARS_SUCCESS;
}

int marsMutexLock(uint64_t mutex_ea)
{
	marsMutex *mutex = marsEaToPtr(mutex_ea);
	union mars_mutex_header header;
	uint8_t id;
	int spins = 0;

	if (!mutex_ea)
		return MARS_ERROR_NULL;

	/* get my id: a failed stwcx only means the word changed meanwhile, so try again at once */
	do {
		header.bits = __lwarx(&mutex->status);
		id = header.status.next_id++;
	} while (!__stwcx(&mutex->status, header.bits));

	while (1) {
		/* wait until it is my turn and the mutex is released, watching with plain loads: a
		 * reservation would take the line from the SPUs each time */
		header.bits = *(volatile uint32_t *)&mutex->status;
		if (header.status.lock == MARS_MUTEX_LOCKED ||
		    header.status.current_id != id) {
			mars_spin_wait(&spins);
			continue;
		}

		/* get lock, again at once if the word changed meanwhile */
		header.bits = __lwarx(&mutex->status);
		if (header.status.lock == MARS_MUTEX_LOCKED ||
		    header.status.current_id != id)
			continue;

		header.status.lock = MARS_MUTEX_LOCKED;
		header.status.pad = MARS_MUTEX_HOLDER_HOST;
		header.status.current_id++;
		if (__stwcx(&mutex->status, header.bits))
			break;
	}

	__isync();

	return MARS_SUCCESS;
}

int marsMutexUnlock(uint64_t mutex_ea)
{
	marsMutex *mutex = marsEaToPtr(mutex_ea);
	union mars_mutex_header header;

	if (!mutex_ea)
		return MARS_ERROR_NULL;
	if (mutex->status.lock != MARS_MUTEX_LOCKED)
		return MARS_ERROR_STATE;

	__lwsync();

	do {
		header.bits = __lwarx(&mutex->status);
		header.status.lock = MARS_MUTEX_UNLOCKED;
	} while (!__stwcx(&mutex->status, header.bits));

	return MARS_SUCCESS;
}

int marsMutexLockGet(uint64_t mutex_ea, marsMutex *mutex)
{
#ifdef MARS_ENABLE_DISCRETE_SHARED_MEMORY
	int ret;
	ret = marsMutexLock(mutex_ea);
	if (ret != MARS_SUCCESS)
		return ret;
	marsEaGet(mutex_ea, mutex, MARS_MUTEX_SIZE);
	return MARS_SUCCESS;
#else /* !MARS_ENABLE_DISCRETE_SHARED_MEMORY */
	(void)mutex; /* ignored */
	return marsMutexLock(mutex_ea);
#endif /* !MARS_ENABLE_DISCRETE_SHARED_MEMORY */
}

int marsMutexUnlockPut(uint64_t mutex_ea, marsMutex *mutex)
{
#ifdef MARS_ENABLE_DISCRETE_SHARED_MEMORY
	int ret;
	marsEaPut(
		mutex_ea + offsetof(marsMutex, pad),
		mutex->pad, sizeof(mutex->pad));
	ret = marsMutexUnlock(mutex_ea);
	if (ret == MARS_SUCCESS)
		mutex->status.lock = MARS_MUTEX_UNLOCKED;
	return ret;
#else /* !MARS_ENABLE_DISCRETE_SHARED_MEMORY */
	(void)mutex; /* ignored */
	return marsMutexUnlock(mutex_ea);
#endif /* !MARS_ENABLE_DISCRETE_SHARED_MEMORY */
}
