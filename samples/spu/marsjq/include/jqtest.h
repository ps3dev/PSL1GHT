#ifndef __JQTEST_H__
#define __JQTEST_H__

#include <stdint.h>

/* words of input and output per job */
#define JQTEST_WORDS			256

/* written to out[0] by a job that did not find its bss zeroed and its data loaded */
#define JQTEST_NOT_FRESH		0xdeadbeef

/* the job's read-only entry */
struct jqtest_ro {
	uint32_t scale;
	uint32_t pad[3];
} __attribute__((aligned(16)));

/* jqtest_params.copy */
#define JQTEST_COMPUTE			0
#define JQTEST_COPY				1	/* the input put to out_ea as it came */
#define JQTEST_HOLD				2	/* wait until the word at out_ea is not 0 */

/*
 * The job's own data in its descriptor: out[i] = in[i] * ro->scale + add, put to out_ea, or what
 * copy says.
 */
struct jqtest_params {
	uint64_t out_ea;
	uint32_t add;
	uint32_t copy;
};

#endif /* __JQTEST_H__ */
