.section .interrupt, "ax", @progbits
	heq $LR, $LR, $LR
	
.section .text

.globl _start
.type  _start, @function
_start:
	il $LR, 0
	ila $SP, __stack
	
	stqd	$LR, 0($SP)			/* init back chain to NULL */
	stqd	$SP, -32($SP)			/* init stack frame */
	ai	$SP, $SP, -32			/* push stack frame */
	
	brsl $LR, main
	br exit
.size 	_start, .-_start
	