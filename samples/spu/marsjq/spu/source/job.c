#include <stdint.h>
#include <spu_mfcio.h>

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

	runs++;
	seed++;

	for (i = 0; i < words; i++)
		out[i] = in[i] * ro->scale + params->add;

	if (!fresh)
		out[0] = JQTEST_NOT_FRESH;

	/* the module waits for this tag before the job counts as finished */
	mfc_put(out, params->out_ea, words * sizeof(uint32_t), env->dma_tag, 0, 0);
}
