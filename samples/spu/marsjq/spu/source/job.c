#include <stdint.h>
#include <spu_mfcio.h>
#include <spu_intrinsics.h>

#include <mars/job.h>

#include "jqtest.h"

/* every run must find runs 0 and seed 7: the module zeroes bss and loads data for each */
static uint32_t runs;
static uint32_t seed = 7;

void mars_job_main(const struct mars_job_env *env, const struct mars_job *job)
{
	const struct jqtest_params *params = MARS_JOB_USER_DATA(job);
	const struct jqtest_ro *ro = env->ro[0];
	const uint32_t *in = env->in;
	uint32_t *out = env->out;
	uint32_t i, words = job->header.in_size / sizeof(uint32_t);
	int fresh = runs == 0 && seed == 7;

	if (params->copy == JQTEST_COPY) {
		mfc_put(env->in, params->out_ea, job->header.in_size, env->dma_tag, 0, 0);
		return;
	}

	/*
	 * Runs alone: fills all of the LS it was given, and reads its input into it on every tag a
	 * job may use, while other jobs' buffers lie around it. Those jobs would see it if any of it
	 * were theirs.
	 */
	if (params->copy == JQTEST_FILL) {
		struct jqtest_fill *fill = env->out;
		vec_uint4 *p = env->free, *end = (vec_uint4 *)((uint8_t *)env->free + env->free_size);
		uint32_t tag, sp = (uint32_t)__builtin_frame_address(0);
		uint32_t bytes = job->header.in_size;

		while (p < end)
			*p++ = spu_splats(0xa5a5a5a5u);

		for (tag = 0; tag < 29 && (tag + 1) * bytes <= env->free_size; tag++)
			mfc_get((uint8_t *)env->free + tag * bytes, params->out_ea, 16, tag,
				0, 0);
		mfc_write_tag_mask((1u << 29) - 1);
		mfc_read_tag_status_all();

		fill->ok = env->free_size && (uint32_t)env->free >= (uint32_t)env->scratch &&
			   (uint32_t)env->free + env->free_size <= sp ? JQTEST_FILL_OK : 0;
		fill->free_size = env->free_size;
		mfc_put(fill, params->out_ea, sizeof(*fill), env->dma_tag, 0, 0);
		return;
	}

	/* keeps the SPU until the host let go: the jobs behind it are queued by then */
	if (params->copy == JQTEST_HOLD) {
		do {
			mfc_get(out, params->out_ea, 16, env->dma_tag, 0, 0);
			mfc_write_tag_mask(1 << env->dma_tag);
			mfc_read_tag_status_all();
		} while (!out[0]);
		return;
	}

	runs++;
	seed++;

	for (i = 0; i < words; i++)
		out[i] = in[i] * ro->scale + params->add;

	if (!fresh)
		out[0] = JQTEST_NOT_FRESH;

	/* the module waits for this tag before the job counts as finished */
	mfc_put(out, params->out_ea, words * sizeof(uint32_t), env->dma_tag, 0, 0);
}
