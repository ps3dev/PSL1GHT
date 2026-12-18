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
#define JQTEST_HOLD				2	/* put 1 to out_ea + 16, then wait until the word at out_ea
					   is not 0: out_ea is a 128-byte line of its own */
#define JQTEST_FILL				3	/* exclusive: fill env->free, DMA on every job tag, report */
#define JQTEST_RO_CHECK			4	/* report what each read-only entry holds */
#define JQTEST_STACK			5	/* use arg bytes of stack, report whether scratch and ro survived */
#define JQTEST_RELOC			6	/* report whether the addresses in its text and data are where
					   it runs, and call through a table of them with arg */
#define JQTEST_FAIL				7	/* compute, and fail with arg: 0 sets 1, then unsets it */

/* what a JQTEST_FILL job puts to out_ea: 16 bytes */
#define JQTEST_FILL_OK			0x600df111

struct jqtest_fill {
	uint32_t ok;			/* JQTEST_FILL_OK when free lay between scratch and stack */
	uint32_t free_size;
	uint32_t pad[2];
};

/*
 * The job's own data in its descriptor: out[i] = in[i] * ro->scale + add, done passes times over
 * its own result, put to out_ea, or what copy says.
 */
struct jqtest_params {
	uint64_t out_ea;
	uint32_t add;
	uint32_t copy;
	uint32_t passes;		/* at least 1 */
	uint32_t arg;			/* JQTEST_STACK: stack bytes to use */
	uint32_t pad[2];
};

/* what a JQTEST_RO_CHECK job puts to out_ea */
struct jqtest_ro_entry {
	uint32_t addr;			/* LS address */
	uint32_t first;			/* first word */
	uint32_t last;			/* last word */
	uint32_t sum;			/* jqtest_ro_sum() of its words */
};

struct jqtest_ro_report {
	uint32_t num_ro;
	uint32_t aligned;		/* 1 when every entry was 128-byte aligned */
	uint32_t pad[2];
	struct jqtest_ro_entry entry[4];
} __attribute__((aligned(16)));

/* a sum that tells words apart by their place */
static inline uint32_t jqtest_ro_sum(const uint32_t *words, uint32_t n)
{
	uint32_t k, sum = 0;

	for (k = 0; k < n; k++)
		sum = sum * 31 + words[k];

	return sum;
}

/* what a JQTEST_STACK job puts to out_ea */
struct jqtest_stack {
	uint32_t scratch_ok;	/* 1 when scratch kept the pattern the job filled it with */
	uint32_t ro_ok;			/* 1 when ro[0] stayed as it was */
	uint32_t sp;			/* the job's stack pointer on entry */
	uint32_t used;			/* the stack bytes the job used, as it counted them */
	uint32_t scratch_end;	/* LS address past scratch */
	uint32_t ro_low;		/* LS address of ro[0], the lowest entry */
	uint32_t chain;			/* the back chain of its frame: the stack pointer it was called with */
	uint32_t pad;
	uint32_t ro_word[4];	/* ro[0]'s first 16 bytes once the job used its stack */
} __attribute__((aligned(16)));

/* job_mark as linked: the host makes programs that hold another value in its place */
#define JQTEST_MARK				0x6d61726b

/* what a JQTEST_RELOC job puts to out_ea */
struct jqtest_reloc {
	uint32_t text_ok;		/* 1 when an address its code built lay where it ran */
	uint32_t data_ok;		/* 1 when the addresses in its initialized data were those too */
	uint32_t calls;			/* arg + 1 + arg * 2, through the table, when both were */
	uint32_t pc;			/* LS address it ran at */
	uint32_t in;			/* LS address of its input */
	uint32_t mark;			/* job_mark as the job found it: read-only data in the
					   program's text, to which it adds 1 */
	uint32_t pad[2];
} __attribute__((aligned(16)));

/*
 * What the sample's MARS task does, read from main memory, 128-byte aligned. JQTEST_TASK_RUN:
 * submit jobs jobs, numbered from first, each as job_init() makes job number j on the host:
 * in and out at j's place, add j, one pass. JQTEST_TASK_REFUSED: submit four jobs that are
 * refused, and say how in codes.
 */
#define JQTEST_TASK_RUN			0
#define JQTEST_TASK_REFUSED		1

struct jqtest_task_plan {
	uint64_t mars_context_ea;	/* the queue's id */
	uint64_t jq_ea;
	uint64_t nocopy_jq_ea;		/* REFUSED: a queue of the context without copies */
	uint64_t fence_ea;
	uint64_t program_ea;
	uint64_t in_ea;
	uint64_t out_ea;
	uint64_t ro_ea;
	uint32_t mode;
	uint32_t jobs;
	uint32_t first;
	uint32_t group;
	uint32_t flags;				/* for mars_task_jq_submit() */
	/* written by the task */
	int32_t ret;				/* the first submit that failed, but with BUSY, or 0 */
	uint32_t submitted;
	uint32_t busy;				/* submits that returned MARS_ERROR_BUSY */
	int32_t codes[4];			/* REFUSED: group 16, size 0, larger than copy_size, no copies */
	uint32_t pad[8];
} __attribute__((aligned(128)));

#endif /* __JQTEST_H__ */
