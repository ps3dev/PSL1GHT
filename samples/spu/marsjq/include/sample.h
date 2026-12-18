#ifndef __SAMPLE_H__
#define __SAMPLE_H__

#include <stdint.h>

#include <mars/context.h>
#include <mars/jq.h>

#include "jqtest.h"

/* what the tests of main.c and paths.c share */

#define NUM_JOBS		64

/* the descriptors of the sample's jobs: 256 bytes, room for a few DMA entries and the params */
MARS_JOB_TYPE(jqtest_job, 256);

/* LS the sample's job program takes, image and bss: the tests that fill LS leave this for it */
#define PROGRAM_LS_MAX	0x1000

extern struct mars_context *mars;
extern uint64_t program, program2;	/* the same job, made twice: two programs to a module */
extern int failures;

/* fails the test and returns from it when call does not return MARS_SUCCESS */
#define CHECK(call)															\
	do {																	\
		int ret_ = (call);													\
		if (ret_ != MARS_SUCCESS) {											\
			printf("  FAIL %s:%d: %s returned %d\n", __FILE__, __LINE__,	\
			       #call, ret_);											\
			failures++;														\
			return;															\
		}																	\
	} while (0)

uint32_t *words_alloc(uint32_t jobs);
struct jqtest_job *jobs_alloc(uint32_t jobs);

/* a job of mode JQTEST_COMPUTE, one pass, on words words from in to out with ro */
void job_init_words(struct jqtest_job *job, const uint32_t *in, uint32_t *out,
		    const struct jqtest_ro *ro, uint32_t add, uint32_t words);
void job_init(struct jqtest_job *job, const uint32_t *in, uint32_t *out,
	      const struct jqtest_ro *ro, uint32_t add);

/* out of job j must be in * scale + add + j, done passes times over its own result */
void verify_passes(const char *what, const uint32_t *in, const uint32_t *out,
		   uint32_t jobs, uint32_t scale, uint32_t add, uint32_t words, uint32_t passes);
void verify_words(const char *what, const uint32_t *in, const uint32_t *out, uint32_t jobs,
		  uint32_t scale, uint32_t add, uint32_t words);
void verify(const char *what, const uint32_t *in, const uint32_t *out, uint32_t jobs,
	    uint32_t scale, uint32_t add);
void fill(uint32_t *words, uint32_t jobs, uint32_t base);
void expect(const char *what, int ret, int want);

/* the tests of paths.c: options the tests of main.c leave out */
void test_paths(void);
void test_queue_options(struct jqtest_ro *ro);

/* the tests of threads.c: several threads on a queue or fence, and destroy with work left */
void test_threads(void);

/* the tests of tasks.c: jobs submitted from MARS tasks */
void test_tasks(void);

/* a JQTEST_HOLD job on line, a 128-byte line of its own; let go; wait a second for it to start */
void hold_init(struct jqtest_job *job, const uint32_t *in, uint32_t *line,
	       const struct jqtest_ro *ro);
void hold_release(uint32_t *line);
int hold_started(const uint32_t *line);
int hold_wait_started(const uint32_t *line);

/* the tests of failed.c: jobs that fail, and what their fences say */
void test_failed(void);

/* the tests of reloc.c: programs relocated to where they run, and ones that cannot be */
void test_reloc(struct jqtest_ro *ro);

#endif /* __SAMPLE_H__ */
