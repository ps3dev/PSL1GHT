#include <spu_mfcio.h>

#include <mars/task.h>
#include <mars/task_semaphore.h>

#define TAG			0	/* the task module uses tag 31 */

static volatile uint32_t counter[4] __attribute__((aligned(16)));

static void dma_wait(void)
{
	mfc_write_tag_mask(1 << TAG);
	mfc_read_tag_status_all();
}

/* increment the counter under the semaphore as often as asked, and return how often that was */
int mars_task_main(const struct mars_task_args *task_args)
{
	uint64_t semaphore = task_args->type.u64[0];
	uint64_t counter_ea = task_args->type.u64[1];
	uint32_t acquires = task_args->type.u32[4];
	uint32_t i;

	for (i = 0; i < acquires; i++) {
		if (mars_task_semaphore_acquire(semaphore))
			return -1;

		mfc_get((void *)counter, counter_ea, sizeof(counter), TAG, 0, 0);
		dma_wait();
		counter[0]++;
		mfc_put((void *)counter, counter_ea, sizeof(counter), TAG, 0, 0);
		dma_wait();

		if (mars_task_semaphore_release(semaphore))
			return -1;
	}

	return acquires;
}
