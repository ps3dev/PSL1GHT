#include <stdint.h>
#include <spu_mfcio.h>
#include <spu_intrinsics.h>

#include <mars/job.h>

#include "jqtest.h"

/* every run must find runs 0 and seed 7: the module zeroes bss and loads data for each */
static uint32_t runs;
static uint32_t seed = 7;

/*
 * Addresses in initialized data: the link puts them there for LS address 0, and they are right
 * only once the program was relocated to where it runs. Not static, so they stay in data.
 */
static uint32_t __attribute__((noinline)) reloc_one(uint32_t x) { return x + 1; }
static uint32_t __attribute__((noinline)) reloc_two(uint32_t x) { return x * 2; }
static uint32_t reloc_target = 5;
uint32_t (*reloc_calls[2])(uint32_t) = { reloc_one, reloc_two };
uint32_t *reloc_ptr = &reloc_target;

/*
 * Read-only data, in the program's text, which modules keep loaded: the host makes programs of
 * the same job that hold another value here, to tell which one a module ran. JQTEST_RELOC jobs
 * add 1 to it.
 */
const uint32_t job_mark = JQTEST_MARK;

/* the LS address of the instruction after the call */
static inline uint32_t pc_here(void)
{
	uint32_t pc;

	__asm__ volatile ("brsl %0, 1f\n1:" : "=r"(pc));

	return pc;
}

/*
 * out = in * scale + add over n quadwords; out may be in. Four quadwords a turn, all loaded
 * first: their multiplies overlap, where one at a time waits out each load and multiply.
 */
static void mul_add(vec_uint4 *out, const vec_uint4 *in, uint32_t n, vec_uint4 scale,
		    vec_uint4 add)
{
	uint32_t i;

	for (i = 0; i + 4 <= n; i += 4) {
		vec_uint4 a = in[i], b = in[i + 1], c = in[i + 2], d = in[i + 3];

		out[i] = a * scale + add;
		out[i + 1] = b * scale + add;
		out[i + 2] = c * scale + add;
		out[i + 3] = d * scale + add;
	}
	for (; i < n; i++)
		out[i] = in[i] * scale + add;
}

/* fills bytes of stack and reads them back: the stack must have room for them */
static uint32_t __attribute__((noinline)) stack_use(uint32_t bytes)
{
	vec_uint4 *p = __builtin_alloca(bytes), sum = spu_splats(0u);
	uint32_t i;

	for (i = 0; i < bytes / 16; i++)
		p[i] = spu_splats(0x37373737u);
	for (i = 0; i < bytes / 16; i++)
		sum = spu_add(sum, spu_and(p[i], spu_splats(1u)));

	return spu_extract(sum, 0) * 16;
}

/* whether n quadwords of p all hold pattern */
static int all_are(const vec_uint4 *p, uint32_t n, vec_uint4 pattern)
{
	uint32_t i;

	for (i = 0; i < n; i++) {
		if (spu_extract(spu_gather(spu_cmpeq(p[i], pattern)), 0) != 0xf)
			return 0;
	}

	return 1;
}

void mars_job_main(const struct mars_job_env *env, const struct mars_job *job)
{
	const struct jqtest_params *params = MARS_JOB_USER_DATA(job);
	const struct jqtest_ro *ro = env->ro[0];
	const vec_uint4 *in = env->in;
	vec_uint4 *out = env->out, scale, add;
	uint32_t p, words = job->header.in_size / sizeof(uint32_t);
	int fresh = runs == 0 && seed == 7;

	/*
	 * Nothing is called through an address before it was checked: an address of LS 0 would
	 * jump into the kernel.
	 */
	if (params->copy == JQTEST_RELOC) {
		struct jqtest_reloc *report = env->out;
		uint32_t pc = pc_here(), main = (uint32_t)mars_job_main;

		report->pc = pc;
		report->in = (uint32_t)env->in;
		report->mark = *(const volatile uint32_t *)&job_mark;
		/*
		 * A job must not write its text: this one does, to count the jobs that found the
		 * text a module kept. One that finds it loaded again reads the mark as made.
		 */
		*(volatile uint32_t *)&job_mark = report->mark + 1;
		report->text_ok = pc - main < 0x1000;
		report->data_ok = report->text_ok && reloc_calls[0] == reloc_one &&
				  reloc_calls[1] == reloc_two && reloc_ptr == &reloc_target &&
				  *reloc_ptr == 5 && (uint32_t)reloc_one - main + 0x1000 < 0x2000;
		report->calls = report->data_ok ?
				reloc_calls[0](params->arg) + reloc_calls[1](params->arg) : 0;
		mfc_put(report, params->out_ea, sizeof(*report), env->dma_tag, 0, 0);
		return;
	}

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

	if (params->copy == JQTEST_RO_CHECK) {
		struct jqtest_ro_report *report = env->out;
		const struct mars_job_dma *dma = MARS_JOB_DMA(job) + job->header.num_in;

		report->num_ro = env->num_ro;
		report->aligned = 1;
		for (p = 0; p < env->num_ro; p++) {
			const uint32_t *w = env->ro[p];
			uint32_t n = dma[p].size / sizeof(uint32_t);

			if ((uint32_t)w & 127)
				report->aligned = 0;
			report->entry[p].addr = (uint32_t)w;
			report->entry[p].first = w[0];
			report->entry[p].last = w[n - 1];
			report->entry[p].sum = jqtest_ro_sum(w, n);
		}
		mfc_put(report, params->out_ea, sizeof(*report), env->dma_tag, 0, 0);
		return;
	}

	/*
	 * Scratch lies right below the stack when it takes all the LS the job has: a stack smaller
	 * than stack_size, or placed too low, runs into it, and one placed too high into ro.
	 */
	if (params->copy == JQTEST_STACK) {
		struct jqtest_stack *report = env->out;
		const vec_uint4 *ro0 = env->ro[0];
		vec_uint4 ro_was = ro0[0], pattern = spu_splats(0x5c5c5c5cu);
		vec_uint4 *scratch = env->scratch;
		uint32_t n = job->header.scratch_size / 16;

		for (p = 0; p < n; p++)
			scratch[p] = pattern;
		/* the stack pointer itself: GCC's frame address lies 32 bytes above it */
		__asm__ volatile ("ori %0, $1, 0" : "=r" (report->sp));
		report->chain = *(const uint32_t *)report->sp;
		report->used = stack_use(params->arg);
		report->scratch_ok = all_are(scratch, n, pattern);
		report->ro_ok = all_are(ro0, 1, ro_was);
		/* ro_was is read once the job's own frame is written: the host knows what ro[0] held */
		*(vec_uint4 *)report->ro_word = ro0[0];
		report->scratch_end = (uint32_t)env->scratch + job->header.scratch_size;
		report->ro_low = (uint32_t)env->ro[0];
		mfc_put(report, params->out_ea, sizeof(*report), env->dma_tag, 0, 0);
		return;
	}

	/*
	 * Keeps the SPU until the host let go: the jobs behind it are queued by then. Says it started
	 * first, in the 16 bytes after the word it watches. It waits for the host, which jobs must
	 * not: the tests let it go without waiting for anything the queue does first.
	 */
	if (params->copy == JQTEST_HOLD) {
		out[1] = spu_splats(1u);
		mfc_put(&out[1], params->out_ea + 16, 16, env->dma_tag, 0, 0);
		do {
			mfc_get(out, params->out_ea, 16, env->dma_tag, 0, 0);
			mfc_write_tag_mask(1 << env->dma_tag);
			mfc_read_tag_status_all();
		} while (!spu_extract(out[0], 0));
		return;
	}

	/* a job may set its error and take it back: only the last counts */
	if (params->copy == JQTEST_FAIL) {
		mars_job_fail(env, params->arg ? (int32_t)params->arg : 1);
		if (!params->arg)
			mars_job_fail(env, 0);
	}

	runs++;
	seed++;

	/* in registers: out may lie anywhere, ro and params too as far as the compiler knows */
	scale = spu_splats(ro->scale);
	add = spu_splats(params->add);
	mul_add(out, in, words / 4, scale, add);
	for (p = 1; p < params->passes; p++)
		mul_add(out, out, words / 4, scale, add);

	if (!fresh)
		out[0] = spu_insert(JQTEST_NOT_FRESH, out[0], 0);

	/* the module waits for this tag before the job counts as finished */
	mfc_put(out, params->out_ea, words * sizeof(uint32_t), env->dma_tag, 0, 0);
}
