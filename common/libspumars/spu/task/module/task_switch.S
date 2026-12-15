#define NUM_REGS			48	/* number of registers to be saved/restored */

.section .bss

/* void *__module_stack */
.align	4
.globl	__module_stack
__module_stack:
.space 16

/* void *__task_stack */
.align	4
.globl	__task_stack
__task_stack:
.space 16

/* task_save's wait parameter */
.align	4
.global	__work_stack
__work_stack:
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


/* void task_exit(void) */
.global	task_exit
.type	task_exit, @function
task_exit:
	stqd	$LR, 16($SP)			/* save link register */
	stqd	$SP, -32($SP)			/* save back chain */
	ai	$SP, $SP, -32			/* push stack frame */

	lqa	$SP, __module_stack		/* restore module stack */
	br	mars_module_workload_finish	/* module finish (no return) */

.size	task_exit, .-task_exit


/*
 * The non-volatile registers $80 to $127 are saved on the task's stack, below task_save's frame
 * ($80 at the lowest address), one instruction each: the context DMA then saves and restores them
 * with the rest of the stack, and a task whose context is still in local storage needs no DMA. The
 * module itself never uses them (it is built with -mfixed-range=80-127).
 */

/* void task_save(void *task_heap, int wait) */
.global	task_save
.type	task_save, @function
task_save:
	stqd	$LR, 16($SP)			/* save link register */
	stqd	$SP, -32($SP)			/* save back chain */
	ai	$SP, $SP, -32			/* push stack frame */

.irp	reg, 80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127
	stqd	$\reg, (\reg - 80 - NUM_REGS) * 16($SP)
.endr
	il	$2, -NUM_REGS * 16
	a	$SP, $SP, $2			/* push saved registers */

	stqa	$4, __work_stack		/* save func param */
	stqa	$SP, __task_stack		/* save task stack */
	lqa	$SP, __module_stack		/* restore module stack */

	brsl	$LR, __task_save		/* call task save body */

	lqa	$2, __work_stack		/* restore func param */
	brz	$2, mars_module_workload_yield	/* module yield (no return) */
	br	mars_module_workload_wait	/* module wait (no return) */

.size	task_save, .-task_save


/* void task_restore(int task_cached) */
.global	task_restore
.type	task_restore, @function
task_restore:
	stqd	$LR, 16($SP)			/* save link register */
	stqd	$SP, -32($SP)			/* save back chain */
	ai	$SP, $SP, -32			/* push stack frame */

	brsl	$LR, __task_restore		/* call task restore body */

	lqa	$SP, __task_stack		/* restore task stack */

.irp	reg, 80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127
	lqd	$\reg, (\reg - 80) * 16($SP)
.endr
	il	$2, NUM_REGS * 16
	a	$SP, $SP, $2			/* pop saved registers */

	sync					/* sync before execution */

	ai	$SP, $SP, 32			/* pop task_save stack frame */
	lqd	$LR, 16($SP)			/* restore link register */
	bi	$LR				/* return from task_save call */

.size	task_restore, .-task_restore
