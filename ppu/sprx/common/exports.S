/*
 * Import stub library for one PRX library: an import record (.lib.stub)
 * and, for each EXPORT(name, fnid) in exports.h, a call stub `name', its
 * FNID and the slot the loader patches with the function's descriptor.
 *
 * Every piece is in a section of its own, so that `-Wl,--gc-sections'
 * drops the functions a program never calls, and the import record of a
 * library none of whose functions is called:
 *
 *   .opd                              descriptor `name' (the linker drops the
 *                                     descriptors of discarded code itself)
 *   .sceStub.text.<SYM>.<name>        stub code `__name'
 *   .data.sceFStub.<SYM>.<name>       slot `name_stub', read by the stub
 *   .rodata.sceFNID.<SYM>.<name>      `name_fnid'
 *   .data.sceFStub.<SYM>.             start of the library's slots
 *   .rodata.sceFNID.<SYM>.            start of the library's FNIDs (<SYM>)
 *   .lib.stub.gc                      the import record
 *   .rodata.sceResident               the library name
 *
 * <SYM> is LIBRARY_SYMBOL.  The chain the linker follows is: caller ->
 * descriptor -> stub code -> slot -> FNID and import record (the last two
 * through R_PPC64_NONE relocations, which only keep sections) -> library
 * name and the start of the FNID and slot runs.
 *
 * The import record gives only where the library's FNIDs and slots start;
 * how many functions it has is counted from the FNIDs when the program is
 * finished (sprxlinker, prxgen).  So the FNIDs of a library, and its slots,
 * must stay together and in the same order: lv2.ld and lv2-prx.ld sort
 * .rodata.sceFNID.* and .data.sceFStub.* by name, which puts the start
 * label first and then the functions by name in both.  (Symbols are C
 * identifiers, so no other library's sections can sort between them.)
 */
#include "config.h"
#include <ppc-asm.h>

#define GP_ARG_MIN_REG 3
#define GP_ARG_MAX_REG 10
#define GP_ARG_NUM_REG (GP_ARG_MAX_REG - GP_ARG_MIN_REG + 1)

	.macro	__stub_library sym, libname, header1, header2
	.section .rodata.sceResident,"a",@progbits
	.align	2
	.long	0
.L__stub_name:
	.asciz	"\libname"

	.section .rodata.sceFNID.\sym\().,"a",@progbits
	.align	2
	.globl	\sym
\sym\():

	.section .data.sceFStub.\sym\().,"aw",@progbits
	.align	2
.L__stub_fstub:

	.section .lib.stub.gc,"aw",@progbits
	.align	2
.L__stub_header:
	.long	\header1
	.short	\header2, 0			/* function count: filled in later */
	.long	0, 0
	.long	.L__stub_name, \sym, .L__stub_fstub
	.long	0, 0, 0, 0
	.endm

/* Everything of a function except its stub code. */
	.macro	__stub_function sym, name, fnid
	.section .rodata.sceFNID.\sym\().\name,"a",@progbits
	.align	2
	.globl	\name\()_fnid
\name\()_fnid:
	.long	\fnid

	.section .data.sceFStub.\sym\().\name,"aw",@progbits
	.align	2
	.globl	\name\()_stub
\name\()_stub:
	.reloc	., R_PPC64_NONE, \name\()_fnid
	.reloc	., R_PPC64_NONE, .L__stub_header
	.long	__\name

	.section .opd,"aw",@progbits
	.align	3
	.globl	\name
\name:
	.quad	__\name, .TOC.@tocbase, 0

	.section .sceStub.text.\sym\().\name,"ax",@progbits
	.align	2
	.globl	__\name
__\name:
	.endm

	__stub_library LIBRARY_SYMBOL, LIBRARY_NAME, LIBRARY_HEADER_1, LIBRARY_HEADER_2

#define EXPORT(name,fnid)				\
	__stub_function LIBRARY_SYMBOL, name, fnid;	\
	mflr	r0;							\
	std		r0,16(r1);					\
	std		r2,40(r1);					\
	stdu	r1,-128(r1);				\
	lis		r12,name##_stub@ha;			\
	lwz		r12,name##_stub@l(r12);		\
	lwz		r0,0(r12);					\
	lwz		r2,4(r12);					\
	mtctr	r0;							\
	bctrl;								\
	addi	r1,r1,128;					\
	ld		r2,40(r1);					\
	ld		r0,16(r1);					\
	mtlr	r0;							\
	blr

#define EXPORT_VA(name,fnid,argc)			\
	__stub_function LIBRARY_SYMBOL, name, fnid;	\
	mflr	r0;								\
	std		r0,16(r1);						\
	std		r2,40(r1);						\
	std		r30,-16(r1);					\
	std		r31,-8(r1);						\
	stdu	r1,-160(r1);					\
	li		r12,(argc - GP_ARG_NUM_REG); 	\
	extsh.	r12,r12;						\
	ble		1f;								\
	li		r31,276;						\
	li		r30,112;						\
	mtctr	r12;							\
2:											\
	lwzx	r12,r31,r1;						\
	clrldi	r12,r12,32;						\
	stdx	r12,r30,r1;						\
	addi	r31,r31,8;						\
	addi	r30,r30,8;						\
	bdnz	2b;								\
1:											\
	lis		r12,name##_stub@ha;				\
	lwz		r12,name##_stub@l(r12);			\
	lwz		r0,0(r12);						\
	lwz		r2,4(r12);						\
	mtctr	r0;								\
	bctrl;									\
	addi	r1,r1,160;						\
	ld		r30,-16(r1);					\
	ld		r31,-8(r1);						\
	ld		r2,40(r1);						\
	ld		r0,16(r1);						\
	mtlr	r0;								\
	blr

#include "exports.h"
