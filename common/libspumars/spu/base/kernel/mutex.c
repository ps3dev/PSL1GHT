#include <stdint.h>
#include <spu_mfcio.h>

#include <mars/error.h>
#include <mars/mutex_types.h>

#include "kernel_internal_types.h"

#define MARS_MUTEX_STATE_NONE			0	/* no id yet */
#define MARS_MUTEX_STATE_ID				1	/* have an id, waiting for its turn */
#define MARS_MUTEX_STATE_DONE			2	/* have the lock */

/* the line mutex_unlock_put reads the lock into: no mutex it unlocks is kernel_buffer, and no
 * caller needs what kernel_buffer holds past an unlock */
extern union mars_kernel_buffer kernel_buffer;
#define mutex_buffer kernel_buffer.mutex

/* the 4 bytes of struct mars_mutex_status as one word, which is cheaper to work on than its bytes */
typedef uint32_t mars_mutex_status_word __attribute__((may_alias));

int mutex_lock_get(uint64_t mutex_ea, struct mars_mutex *mutex)
{
	int state = MARS_MUTEX_STATE_NONE;
	int next;
	uint8_t id = 0;

	/* check function params */
	if (!mutex_ea)
		return MARS_ERROR_NULL;
	if (!mutex)
		return MARS_ERROR_NULL;
	if (mutex_ea & MARS_MUTEX_ALIGN_MASK)
		return MARS_ERROR_ALIGN;
	if ((uintptr_t)mutex & MARS_MUTEX_ALIGN_MASK)
		return MARS_ERROR_ALIGN;

	/* set event mask for the lost event */
	spu_write_event_mask(MFC_LLR_LOST_EVENT);

	/* update waiting state */
	while (state != MARS_MUTEX_STATE_DONE) {
		uint32_t bits, lock, current_id, next_id;

		mfc_getllar(mutex, mutex_ea, 0, 0);
		mfc_read_atomic_status();

		/* the status as one word: lock, pad, current_id, next_id */
		bits = *(mars_mutex_status_word *)&mutex->status;
		lock = bits >> 24;
		current_id = (bits >> 8) & 0xff;
		next_id = bits & 0xff;

		if (state == MARS_MUTEX_STATE_NONE) {
			/* get my id */
			id = next_id;
			bits = (bits & 0xffffff00) | ((next_id + 1) & 0xff);
			next = MARS_MUTEX_STATE_ID;

			/* if the mutex is released and no one holds an earlier
			 * id, it is my turn already: get the lock with the same
			 * update (current_id is my id, so it becomes the next) */
			if (lock != MARS_MUTEX_LOCKED && current_id == id) {
				bits = (MARS_MUTEX_LOCKED << 24) |
				       (MARS_MUTEX_HOLDER_KERNEL << 16) |
				       (bits & 0xff) * 0x0101;
				next = MARS_MUTEX_STATE_DONE;
			}
		}
		else if (lock == MARS_MUTEX_LOCKED || current_id != id) {
			/* wait until mutex is released */
			spu_read_event_status();
			spu_write_event_ack(MFC_LLR_LOST_EVENT);
			continue;
		}
		else {
			/* get lock */
			bits = (MARS_MUTEX_LOCKED << 24) | (MARS_MUTEX_HOLDER_KERNEL << 16) |
			       (bits & 0xff) | (((current_id + 1) & 0xff) << 8);
			next = MARS_MUTEX_STATE_DONE;
		}

		*(mars_mutex_status_word *)&mutex->status = bits;

		spu_dsync();
		mfc_putllc(mutex, mutex_ea, 0, 0);
		if (!(mfc_read_atomic_status() & MFC_PUTLLC_STATUS))
			state = next;
	}

	/* clear any remnant lost event */
	spu_write_event_ack(MFC_LLR_LOST_EVENT);

	return MARS_SUCCESS;
}

int mutex_unlock_put(uint64_t mutex_ea, struct mars_mutex *mutex)
{
	int status;

	/* check function params */
	if (!mutex_ea)
		return MARS_ERROR_NULL;
	if (!mutex)
		return MARS_ERROR_NULL;
	if (mutex_ea & MARS_MUTEX_ALIGN_MASK)
		return MARS_ERROR_ALIGN;
	if ((uintptr_t)mutex & MARS_MUTEX_ALIGN_MASK)
		return MARS_ERROR_ALIGN;
	if (mutex->status.lock != MARS_MUTEX_LOCKED)
		return MARS_ERROR_STATE;

	mfc_sync(0);

	/* set event mask for the lost event */
	spu_write_event_mask(MFC_LLR_LOST_EVENT);

	do {
		mfc_getllar(&mutex_buffer, mutex_ea, 0, 0);
		mfc_read_atomic_status();

		mutex->status = mutex_buffer.status;
		mutex->status.lock = MARS_MUTEX_UNLOCKED;

		spu_dsync();
		mfc_putllc(mutex, mutex_ea, 0, 0);
		status = mfc_read_atomic_status() & MFC_PUTLLC_STATUS;
	} while (status);

	/* clear any remnant lost event */
	spu_write_event_ack(MFC_LLR_LOST_EVENT);

	return MARS_SUCCESS;
}
