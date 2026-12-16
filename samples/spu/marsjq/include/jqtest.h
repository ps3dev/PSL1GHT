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

/* the job's own data in its descriptor: out[i] = in[i] * ro->scale + add, put to out_ea */
struct jqtest_params {
	uint64_t out_ea;
	uint32_t add;
	uint32_t pad;
};

#endif /* __JQTEST_H__ */
