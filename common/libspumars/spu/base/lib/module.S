/* NOTE: Order of defines must be the same as the member order of
         struct mars_kernel_syscalls declaration in kernel_internal_types.h */
#define get_ticks						0
#define get_mars_context_ea				4
#define get_kernel_id					8
#define get_workload_id					12
#define get_workload					16
#define get_workload_by_id				20
#define workload_exit					24
#define workload_query					28
#define workload_wait_set				32
#define workload_wait_reset				36
#define workload_signal_set				40
#define workload_signal_reset			44
#define workload_schedule_begin			48
#define workload_schedule_end			52
#define workload_unschedule_begin		56
#define workload_unschedule_end			60
#define host_signal_send				64
#define host_callback_set				68
#define host_callback_reset				72
#define mutex_lock_get					76
#define mutex_unlock_put				80
#define dma_get							84
#define dma_put							88
#define dma_wait						92

/* NOTE: Value of defines must equal defines in workload_internal_types.h */
#define WORKLOAD_EXIT_STATE_READY		0x10 /* MARS_WORKLOAD_STATE_READY */
#define WORKLOAD_EXIT_STATE_WAITING		0x20 /* MARS_WORKLOAD_STATE_WAITING */
#define WORKLOAD_EXIT_STATE_FINISHED	0x80 /* MARS_WORKLOAD_STATE_FINISHED */

.section .bss

/* const struct mars_kernel_syscalls *kernel_syscalls */
.align	4
.globl	kernel_syscalls
kernel_syscalls:
.space	16

.section .interrupt, "ax", @progbits
	heq $LR, $LR, $LR
	
.section .text

/* void marsModuleEntry(const struct mars_kernel_syscalls *syscalls) */
.global	marsModuleEntry
.type	marsModuleEntry, @function
marsModuleEntry:
	ila	$SP, __stack			/* switch to module stack */
	il	$LR, 0				/* set link register to NULL */
	stqd	$LR, 0($SP)			/* init back chain to NULL */
	stqd	$SP, -32($SP)			/* init stack frame */
	ai	$SP, $SP, -32			/* push stack frame */

	stqr	$3, kernel_syscalls		/* save kernel syscalls ptr */
	brsl	$LR, marsModuleMain		/* call marsModuleMain() */
	br	marsModuleWorkloadFinish	/* return to kernel */
.size	marsModuleEntry, .-marsModuleEntry


/* uint32_t marsModuleGetTicks(void) */
.global	marsModuleGetTicks
.type	marsModuleGetTicks, @function
marsModuleGetTicks:
	il	$2, get_ticks
	br	call_kernel_syscall
.size	marsModuleGetTicks, .-marsModuleGetTicks


/* uint64_t marsModuleGetMarsContextEa(void) */
.global	marsModuleGetMarsContextEa
.type	marsModuleGetMarsContextEa, @function
marsModuleGetMarsContextEa:
	il	$2, get_mars_context_ea
	br	call_kernel_syscall
.size	marsModuleGetMarsContextEa, .-marsModuleGetMarsContextEa


/* uint16_t marsModuleGetKernelId(void) */
.global	marsModuleGetKernelId
.type	marsModuleGetKernelId, @function
marsModuleGetKernelId:
	il	$2, get_kernel_id
	br	call_kernel_syscall
.size	marsModuleGetKernelId, .-marsModuleGetKernelId

/* uint16_t marsModuleGetWorkloadId(void) */
.global	marsModuleGetWorkloadId
.type	marsModuleGetWorkloadId, @function
marsModuleGetWorkloadId:
	il	$2, get_workload_id
	br	call_kernel_syscall
.size	marsModuleGetWorkloadId, .-marsModuleGetWorkloadId


/* marsWorkloadContext *marsModuleGetWorkload(void) */
.global	marsModuleGetWorkload
.type	marsModuleGetWorkload, @function
marsModuleGetWorkload:
	il	$2, get_workload
	br	call_kernel_syscall
.size	marsModuleGetWorkload, .-marsModuleGetWorkload


/* marsWorkloadContext *marsModuleGetWorkloadById(uint16_t id) */
.global	marsModuleGetWorkloadById
.type	marsModuleGetWorkloadById, @function
marsModuleGetWorkloadById:
	il	$2, get_workload_by_id
	br	call_kernel_syscall
.size	marsModuleGetWorkloadById, .-marsModuleGetWorkloadById


/* int marsModuleWorkloadQuery(uint16_t id, int query) */
.global	marsModuleWorkloadQuery
.type	marsModuleWorkloadQuery, @function
marsModuleWorkloadQuery:
	il	$2, workload_query
	br	call_kernel_syscall
.size	marsModuleWorkloadQuery, .-marsModuleWorkloadQuery


/* int marsModuleWorkloadWaitSet(uint16_t id) */
.global	marsModuleWorkloadWaitSet
.type	marsModuleWorkloadWaitSet, @function
marsModuleWorkloadWaitSet:
	il	$2, workload_wait_set
	br	call_kernel_syscall
.size	marsModuleWorkloadWaitSet, .-marsModuleWorkloadWaitSet

/* int marsModuleWorkloadWaitReset(void) */
.global	marsModuleWorkloadWaitReset
.type	marsModuleWorkloadWaitReset, @function
marsModuleWorkloadWaitReset:
	il	$2, workload_wait_reset
	br	call_kernel_syscall
.size	marsModuleWorkloadWaitReset, .-marsModuleWorkloadWaitReset


/* int marsModuleWorkloadSignalSet(uint16_t id) */
.global	marsModuleWorkloadSignalSet
.type	marsModuleWorkloadSignalSet, @function
marsModuleWorkloadSignalSet:
	il	$2, workload_signal_set
	br	call_kernel_syscall
.size	marsModuleWorkloadSignalSet, .-marsModuleWorkloadSignalSet


/* int marsModuleWorkloadSignalReset(void) */
.global	marsModuleWorkloadSignalReset
.type	marsModuleWorkloadSignalReset, @function
marsModuleWorkloadSignalReset:
	il	$2, workload_signal_reset
	br	call_kernel_syscall
.size	marsModuleWorkloadSignalReset, .-marsModuleWorkloadSignalReset


/* int marsModuleWorkloadScheduleBegin(uint16_t id, uint8_t priority,
				marsWorkloadContext **workload) */
.global	marsModuleWorkloadScheduleBegin
.type	marsModuleWorkloadScheduleBegin, @function
marsModuleWorkloadScheduleBegin:
	il	$2, workload_schedule_begin
	br	call_kernel_syscall
.size	marsModuleWorkloadScheduleBegin, .-marsModuleWorkloadScheduleBegin


/* int marsModuleWorkloadScheduleEnd(uint16_t id, int cancel) */
.global	marsModuleWorkloadScheduleEnd
.type	marsModuleWorkloadScheduleEnd, @function
marsModuleWorkloadScheduleEnd:
	il	$2, workload_schedule_end
	br	call_kernel_syscall
.size	marsModuleWorkloadScheduleEnd, .-marsModuleWorkloadScheduleEnd


/* int marsModuleWorkloadUnscheduleBegin(uint16_t id,
				marsWorkloadContext **workload) */
.global	marsModuleWorkloadUnscheduleBegin
.type	marsModuleWorkloadUnscheduleBegin, @function
marsModuleWorkloadUnscheduleBegin:
	il	$2, workload_unschedule_begin
	br	call_kernel_syscall
.size	marsModuleWorkloadUnscheduleBegin, .-marsModuleWorkloadUnscheduleBegin


/* int marsModuleWorkloadUnscheduleEnd(uint16_t id) */
.global	marsModuleWorkloadUnscheduleEnd
.type	marsModuleWorkloadUnscheduleEnd, @function
marsModuleWorkloadUnscheduleEnd:
	il	$2, workload_unschedule_end
	br	call_kernel_syscall
.size	marsModuleWorkloadUnscheduleEnd, .-marsModuleWorkloadUnscheduleEnd


/* void marsModuleWorkloadWait(void) */
.global	marsModuleWorkloadWait
.type	marsModuleWorkloadWait, @function
marsModuleWorkloadWait:
	il	$3, WORKLOAD_EXIT_STATE_WAITING
	il	$2, workload_exit
	br	call_kernel_syscall
.size	marsModuleWorkloadWait, .-marsModuleWorkloadWait


/* void marsModuleWorkloadYield(void) */
.global	marsModuleWorkloadYield
.type	marsModuleWorkloadYield, @function
marsModuleWorkloadYield:
	il	$3, WORKLOAD_EXIT_STATE_READY
	il	$2, workload_exit
	br	call_kernel_syscall
.size	marsModuleWorkloadYield, .-marsModuleWorkloadYield


/* void marsModuleWorkloadFinish(void) */
.global	marsModuleWorkloadFinish
.type	marsModuleWorkloadFinish, @function
marsModuleWorkloadFinish:
	il	$3, WORKLOAD_EXIT_STATE_FINISHED
	il	$2, workload_exit
	br	call_kernel_syscall
.size	marsModuleWorkloadFinish, .-marsModuleWorkloadFinish

/* int marsModuleHostSignalSend(uint64_t watch_point_ea) */
.global	marsModuleHostSignalSend
.type	marsModuleHostSignalSend, @function
marsModuleHostSignalSend:
	il	$2, host_signal_send
	br	call_kernel_syscall
.size	marsModuleHostSignalSend, .-marsModuleHostSignalSend


/* int marsModuleHostCallbackSet(uint64_t callback_ea,
				     const marsCallbackArgs *in) */
.global	marsModuleHostCallbackSet
.type	marsModuleHostCallbackSet, @function
marsModuleHostCallbackSet:
	il	$2, host_callback_set
	br	call_kernel_syscall
.size	marsModuleHostCallbackSet, .-marsModuleHostCallbackSet


/* int marsModuleHostCallbackReset(marsCallbackArgs *out) */
.global	marsModuleHostCallbackReset
.type	marsModuleHostCallbackReset, @function
marsModuleHostCallbackReset:
	il	$2, host_callback_reset
	br	call_kernel_syscall
.size	marsModuleHostCallbackReset, .-marsModuleHostCallbackReset


/* int marsModuleMutexLockGet(uint64_t mutex_ea,
				  marsMutex *mutex) */
.global	marsModuleMutexLockGet
.type	marsModuleMutexLockGet, @function
marsModuleMutexLockGet:
	il	$2, mutex_lock_get
	br	call_kernel_syscall
.size	marsModuleMutexLockGet, .-marsModuleMutexLockGet


/* int marsModuleMutexUnlockPut(uint64_t mutex_ea,
				    marsMutex *mutex)  */
.global	marsModuleMutexUnlockPut
.type	marsModuleMutexUnlockPut, @function
marsModuleMutexUnlockPut:
	il	$2, mutex_unlock_put
	br	call_kernel_syscall
.size	marsModuleMutexUnlockPut, .-marsModuleMutexUnlockPut


/* int marsModuleDmaGet(void *ls, uint64_t ea, uint32_t size,
			   uint32_t tag)  */
.global	marsModuleDmaGet
.type	marsModuleDmaGet, @function
marsModuleDmaGet:
	il	$2, dma_get
	br	call_kernel_syscall
.size	marsModuleDmaGet, .-marsModuleDmaGet


/* int marsModuleDmaPut(const void *ls, uint64_t ea, uint32_t size,
			   uint32_t tag) */
.global	marsModuleDmaPut
.type	marsModuleDmaPut, @function
marsModuleDmaPut:
	il	$2, dma_put
	br	call_kernel_syscall
.size	marsModuleDmaPut, .-marsModuleDmaGet


/* int marsModuleDmaWait(uint32_t tag) */
.global	marsModuleDmaWait
.type	marsModuleDmaWait, @function
marsModuleDmaWait:
	il	$2, dma_wait
	br	call_kernel_syscall
.size	marsModuleDmaWait, .-marsModuleDmaWait


call_kernel_syscall:
	lqr	$76, kernel_syscalls
	lqx	$77, $76, $2
	a	$78, $76, $2
	rotqby  $79, $77, $78
	bi	$79
