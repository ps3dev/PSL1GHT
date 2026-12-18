.section .bss

/* the module's stack: mars_module_entry starts it at __stack, and it grows into the space below */
.align	4
.space	0x400					/* MARS_JQ_LS_MODULE_STACK_SIZE */
.globl	__stack
__stack:
.space	16

/* void *__module_stack */
.align	4
.globl	__module_stack
__module_stack:
.space 16

/* the module's stack while a job runs */
.align	4
__job_caller_stack:
.space 16

.text

/* void mars_module_main(void) */
.global mars_module_main
.type	mars_module_main, @function
mars_module_main:
	stqd	$LR, 16($SP)			/* save link register */
	stqd	$SP, -32($SP)			/* save back chain */
	ai	$SP, $SP, -32			/* push stack frame */

	stqa	$SP, __module_stack		/* save module stack */
	brsl	$LR, __module_main		/* call module main body */

	ai	$SP, $SP, 32			/* pop stack frame */
	lqd	$LR, 16($SP)			/* restore link register */
	bi	$LR				/* return */

.size	mars_module_main, .-mars_module_main

/*
 * The module leaves for the kernel from the stack mars_module_main left it with: it holds no
 * state across a wait or yield, and starts again from mars_module_main.
 */

/* void jq_exit(void) */
.global	jq_exit
.type	jq_exit, @function
jq_exit:
	lqa	$SP, __module_stack		/* restore module stack */
	br	mars_module_workload_finish	/* module finish (no return) */

.size	jq_exit, .-jq_exit

/* void jq_wait(void) */
.global	jq_wait
.type	jq_wait, @function
jq_wait:
	lqa	$SP, __module_stack		/* restore module stack */
	br	mars_module_workload_wait	/* module wait (no return) */

.size	jq_wait, .-jq_wait

/* void jq_yield(void) */
.global	jq_yield
.type	jq_yield, @function
jq_yield:
	lqa	$SP, __module_stack		/* restore module stack */
	br	mars_module_workload_yield	/* module yield (no return) */

.size	jq_yield, .-jq_yield

/*
 * void jq_job_call(uint32_t entry, const struct mars_job_env *env, const struct mars_job *job,
 *		    void *stack_top)
 *
 * Calls the job's entry with env and job, on the job's own stack below stack_top. The job keeps
 * the non-volatile registers as the ABI asks, so only the module's stack pointer is saved.
 */
.global	jq_job_call
.type	jq_job_call, @function
jq_job_call:
	stqd	$LR, 16($SP)			/* save link register */
	stqd	$SP, -32($SP)			/* save back chain */
	ai	$SP, $SP, -32			/* push stack frame */
	stqa	$SP, __job_caller_stack		/* save module stack */

	ori	$2, $3, 0			/* entry */
	ori	$3, $4, 0			/* env */
	ori	$4, $5, 0			/* job */
	il	$LR, 0
	stqd	$LR, -32($6)			/* job stack: back chain NULL */
	ai	$SP, $6, -32			/* job stack: first frame */

	bisl	$LR, $2				/* call the job */

	lqa	$SP, __job_caller_stack		/* restore module stack */
	ai	$SP, $SP, 32			/* pop stack frame */
	lqd	$LR, 16($SP)			/* restore link register */
	bi	$LR				/* return */

.size	jq_job_call, .-jq_job_call
