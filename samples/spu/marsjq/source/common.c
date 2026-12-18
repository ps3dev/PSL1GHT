#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#include <lv2/systime.h>

#include <mars/context.h>
#include <mars/jq.h>

#include "jqtest.h"
#include "sample.h"

struct mars_context *mars;
uint64_t program, program2;
int failures;

uint32_t *words_alloc(uint32_t jobs)
{
	return memalign(128, jobs * JQTEST_WORDS * sizeof(uint32_t));
}

struct jqtest_job *jobs_alloc(uint32_t jobs)
{
	return memalign(128, jobs * sizeof(struct jqtest_job));
}

void job_init_words(struct jqtest_job *job, const uint32_t *in, uint32_t *out,
		    const struct jqtest_ro *ro, uint32_t add, uint32_t words)
{
	struct jqtest_params *params;
	uint32_t bytes = words * sizeof(uint32_t);

	memset(job, 0, sizeof(*job));
	job->header.program_ea = program;
	job->header.size = sizeof(*job);
	job->header.dma_ea_high = (uint32_t)(mars_ptr_to_ea(in) >> 32);
	job->header.num_in = 1;
	job->header.num_ro = 1;
	job->header.in_size = bytes;
	job->header.out_size = bytes;

	mars_job_dma_set(&MARS_JOB_DMA(job)[0], bytes, mars_ptr_to_ea(in));
	mars_job_dma_set(&MARS_JOB_DMA(job)[1], sizeof(*ro), mars_ptr_to_ea(ro));

	params = MARS_JOB_USER_DATA(job);
	params->out_ea = mars_ptr_to_ea(out);
	params->add = add;
	params->passes = 1;
}

void job_init(struct jqtest_job *job, const uint32_t *in, uint32_t *out,
	      const struct jqtest_ro *ro, uint32_t add)
{
	job_init_words(job, in, out, ro, add, JQTEST_WORDS);
}

/* out of job j must be in * scale + add + j, done passes times over its own result */
void verify_passes(const char *what, const uint32_t *in, const uint32_t *out,
		   uint32_t jobs, uint32_t scale, uint32_t add, uint32_t words, uint32_t passes)
{
	uint32_t j, i, p, bad = 0;

	for (j = 0; j < jobs; j++) {
		for (i = 0; i < words; i++) {
			uint32_t k = j * words + i;
			uint32_t want = in[k];

			for (p = 0; p < passes; p++)
				want = want * scale + add + j;

			if (out[k] != want) {
				if (!bad)
					printf("  FAIL %s: job %u word %u is 0x%08x, not 0x%08x%s\n",
					       what, j, i, out[k], want,
					       out[k] == JQTEST_NOT_FRESH ?
					       " (bss or data not fresh)" : "");
				bad++;
			}
		}
	}

	if (bad) {
		printf("  FAIL %s: %u words wrong\n", what, bad);
		failures++;
	} else
		printf("  ok   %s\n", what);
}

void verify_words(const char *what, const uint32_t *in, const uint32_t *out, uint32_t jobs,
		  uint32_t scale, uint32_t add, uint32_t words)
{
	verify_passes(what, in, out, jobs, scale, add, words, 1);
}

void verify(const char *what, const uint32_t *in, const uint32_t *out, uint32_t jobs,
	    uint32_t scale, uint32_t add)
{
	verify_words(what, in, out, jobs, scale, add, JQTEST_WORDS);
}

void hold_init(struct jqtest_job *job, const uint32_t *in, uint32_t *line,
	       const struct jqtest_ro *ro)
{
	job_init(job, in, line, ro, 0);
	((struct jqtest_params *)MARS_JOB_USER_DATA(job))->copy = JQTEST_HOLD;
}

void hold_release(uint32_t *line)
{
	__atomic_store_n(&line[0], 1, __ATOMIC_SEQ_CST);
}

int hold_started(const uint32_t *line)
{
	return __atomic_load_n(&line[4], __ATOMIC_SEQ_CST) != 0;
}

int hold_wait_started(const uint32_t *line)
{
	s64 start = sysGetSystemTime();

	while (!hold_started(line)) {
		if (sysGetSystemTime() - start > 1000000)
			return 0;
	}
	return 1;
}

void fill(uint32_t *words, uint32_t jobs, uint32_t base)
{
	uint32_t k;

	for (k = 0; k < jobs * JQTEST_WORDS; k++)
		words[k] = base + k;
}

void expect(const char *what, int ret, int want)
{
	if (ret == want)
		printf("  ok   %s\n", what);
	else {
		printf("  FAIL %s: returned %d, not %d\n", what, ret, want);
		failures++;
	}
}
