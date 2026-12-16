/*
 * lv2-prx.ld - linker script for CellOS Lv-2 relocatable modules (PRX).
 *
 * Adapted from PS3DK's runtime/lv2/crt/lv2-prx.ld (MIT,
 * https://github.com/FirebirdTA01/PS3DK) for PSL1GHT's toolchain, which emits
 * standard 24-byte ELFv1 function descriptors.
 *
 * A module is linked as an ordinary ET_EXEC image at base 0 with -Wl,-q
 * (--emit-relocs) and then post-processed by prxgen into the module format
 * the Lv-2 loader accepts:
 *
 *   ppu-gcc -nostartfiles -Wl,-q -T lv2-prx.ld <objects> lv2-prx-crt.o -o mod.elf
 *   prxgen build mod.elf -o mod.prx
 *
 * Differences from lv2.ld (the executable script):
 *
 *   - No ENTRY.  The loader reaches module_start through the management
 *     export record emitted by lv2-prx-crt.o; prxgen writes e_entry = 0.
 *
 *   - Base address 0 and two PT_LOAD segments, the layout shipped modules use
 *     and the one retail Lv-2 needs:
 *
 *       hdr_load  0x00400005  PPU R+X, SPU R.  ELF and program headers, the
 *                 module-info block, code, import trampolines and every table
 *                 the loader only reads (.lib.ent/.lib.stub records and their
 *                 NID/name/address arrays).
 *       hdr_data  0x00600006  PPU R+W, SPU R+W.  Everything the module
 *                 addresses through r2 or writes: .rodata, .opd, TOC, the
 *                 import slots the loader patches (.data.sceFStub), .data and
 *                 .bss.
 *
 *     Retail Lv-2 refuses a segment without the SPU read bit (0x80010007) and
 *     freezes a module that stores to its own .data/.bss inside an executable
 *     segment.  The loader places each segment at its own base, so prxgen
 *     decides per relocation whether it survives; .rodata is in the data
 *     segment because the code reaches it TOC-relative.
 *
 *   - No hdr_param / hdr_prx / hdr_tls / hdr_rsx program headers.  The loader
 *     accepts only PT_LOAD and 0x700000A4.  A module has no
 *     .sys_proc_prx_param: the 52-byte module-info block
 *     (.rodata.sceModuleInfo) takes its role and is found through
 *     PHDR[0].p_paddr, which prxgen fills in.
 *
 *   - A reserved 0x700000A4 program header (hdr_rela) that prxgen fills with
 *     the module's relocation segment.  It must exist at link time: a signed
 *     .sprx stores the segments as the SELF payload, and a program header
 *     appended later would not survive the round trip.
 *
 *   - No .rel.dyn / .rela.dyn merging.  Under -q the linker keeps one
 *     .rela.<section> per output section; prxgen relies on their sh_info.
 *
 *   - .rodata.sceModuleInfo is the first section after the headers, so it lies
 *     inside PHDR[0].
 *
 * The import machinery (.sceStub.text, .rodata.sceResident/.sceFNID,
 * .lib.stub*, .data.sceFStub, .opd, .got/.toc) matches lv2.ld, so PSL1GHT's
 * lib*.a stub archives link into a module unchanged.
 *
 * TLS (.tdata/.tbss) is placed rather than discarded, so prxgen can refuse a
 * module that uses it.  Constructors and destructors (.preinit_array,
 * .init_array, .fini_array, .ctors, .dtors) are run by the crt's entry
 * wrappers (lv2-prx-init.c) around module_start / module_stop; the
 * __psl1ght_prx_ctors/dtors symbols mark the .ctors/.dtors contents, since
 * there is no crtbegin/crtend list head.
 */

OUTPUT_FORMAT("elf64-powerpc", "elf64-powerpc", "elf64-powerpc")
OUTPUT_ARCH(powerpc:common64)

PHDRS
{
	hdr_load	PT_LOAD FILEHDR PHDRS	FLAGS(0x00400000 | 0x04 | 0x01);
	hdr_data	PT_LOAD			FLAGS(0x00400000 | 0x00200000 | 0x04 | 0x02);
	hdr_rela	0x700000A4		FLAGS(0);
}

SECTIONS
{
	. = 0 + SIZEOF_HEADERS;

	/* --- module-info block: first thing inside PHDR[0] ------------------- */
	.rodata.sceModuleInfo : { KEEP (*(.rodata.sceModuleInfo)) } : hdr_load

	/* --- code ------------------------------------------------------------- */
	.init           : {
		KEEP (*(.init))
	} = 0x60000000
	.text           : {
		*(.text .stub .text.* .gnu.linkonce.t.*)
		KEEP (*(.text.*personality*))
		*(.gnu.warning)
		*(.sfpr .glink)
	} = 0x60000000
	.fini           : {
		KEEP (*(.fini))
	} = 0x60000000
	.sceStub.text   : {
		*(.sceStub.text)
		*(SORT(.sceStub.text.*))
	}
	PROVIDE (__etext = .);
	PROVIDE (_etext = .);
	PROVIDE (etext = .);

	.eh_frame_hdr : { *(.eh_frame_hdr) }
	.eh_frame       : ONLY_IF_RO { KEEP (*(.eh_frame)) }
	.gcc_except_table   : ONLY_IF_RO { *(.gcc_except_table .gcc_except_table.*) }

	/* --- import metadata (PSL1GHT stub archives) --------------------------- */
	/* Stub libraries from ppu/sprx/common/exports.S put each function in
	 * sections of its own, so --gc-sections keeps only the functions called,
	 * and a library's import record (.lib.stub.gc) only when one of its
	 * functions is: no KEEP for them.  Their FNIDs and import slots
	 * (.data.sceFStub) are sorted by name, which keeps each library's runs
	 * together and in the same order.  The unsuffixed sections come from
	 * stub objects built before this layout. */
	.rodata.sceResident : { *(.rodata.sceResident) }
	.rodata.sceFNID     : { KEEP (*(.rodata.sceFNID)) *(SORT(.rodata.sceFNID.*)) }
	.rodata.sceVNID     : { KEEP (*(.rodata.sceVNID .rodata.sceVNID.*)) }
	.rodata.sceTNID     : { KEEP (*(.rodata.sceTNID .rodata.sceTNID.*)) }
	.rodata.sceVStub    : { KEEP (*(.rodata.sceVStub)) KEEP (*(SORT(.rodata.sceVStub.*))) }

	/* --- export metadata (<sys/prx_module.h> and lv2-prx-crt.o) ------------ */
	.rodata.sceExportName : { KEEP (*(.rodata.sceExportName .rodata.sceExportName.*)) }
	. = ALIGN(4);
	.rodata.sceExportNID  : { KEEP (*(.rodata.sceExportNID .rodata.sceExportNID.*)) }
	.rodata.sceExportAddr : { KEEP (*(.rodata.sceExportAddr .rodata.sceExportAddr.*)) }

	. = ALIGN(4);
	PROVIDE (__libentstart = .);
	.lib.ent.top : { KEEP (*(.lib.ent.top)) }
	.lib.ent	 : { KEEP (*(.lib.ent)) }
	.lib.ent.btm : { KEEP (*(.lib.ent.btm)) }
	PROVIDE (__libentend = .);

	. = ALIGN(4);
	PROVIDE (__libstubstart = .);
	.lib.stub.top : { KEEP (*(.lib.stub.top)) }
	.lib.stub	  : { KEEP (*(.lib.stub)) *(.lib.stub.gc) }
	.lib.stub.btm : { KEEP (*(.lib.stub.btm)) }
	PROVIDE (__libstubend = .);

	/* --- data segment -------------------------------------------------------
	 * Everything from here on is in hdr_data.  Read-only data comes first: the
	 * code reaches it TOC-relative, so it must move with the TOC. */
	. = ALIGN(16);
	.ppu_rodata         : { *(.ppu_rodata .ppu_rodata.*) } : hdr_data

	.rodata         : { *(.rodata .rodata.* .gnu.linkonce.r.*) }
	.rodata1        : { *(.rodata1) }
	.spu_image      : { *(.spu_image .spu_image.*) }
	.sdata2         : { *(.sdata2 .sdata2.* .gnu.linkonce.s2.*) }
	.sbss2          : { *(.sbss2 .sbss2.* .gnu.linkonce.sb2.*) }

	. = ALIGN(16);
	.ppu_data           : { *(.ppu_data .ppu_data.*) }

	.eh_frame       : ONLY_IF_RW { KEEP (*(.eh_frame)) }
	.gcc_except_table   : ONLY_IF_RW { *(.gcc_except_table .gcc_except_table.*) }

	. = ALIGN(8);
	.preinit_array     : {
		PROVIDE_HIDDEN (__preinit_array_start = .);
		KEEP (*(.preinit_array))
		PROVIDE_HIDDEN (__preinit_array_end = .);
	}
	.init_array     : {
		PROVIDE_HIDDEN (__init_array_start = .);
		KEEP (*(SORT(.init_array.*)))
		KEEP (*(.init_array))
		PROVIDE_HIDDEN (__init_array_end = .);
	}
	.fini_array     : {
		PROVIDE_HIDDEN (__fini_array_start = .);
		KEEP (*(.fini_array))
		KEEP (*(SORT(.fini_array.*)))
		PROVIDE_HIDDEN (__fini_array_end = .);
	}
	.ctors          : {
		PROVIDE_HIDDEN (__psl1ght_prx_ctors_start = .);
		KEEP (*crtbegin.o(.ctors))
		KEEP (*crtbegin?.o(.ctors))
		KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .ctors))
		KEEP (*(SORT(.ctors.*)))
		KEEP (*(.ctors))
		PROVIDE_HIDDEN (__psl1ght_prx_ctors_end = .);
	}
	.dtors          : {
		PROVIDE_HIDDEN (__psl1ght_prx_dtors_start = .);
		KEEP (*crtbegin.o(.dtors))
		KEEP (*crtbegin?.o(.dtors))
		KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .dtors))
		KEEP (*(SORT(.dtors.*)))
		KEEP (*(.dtors))
		PROVIDE_HIDDEN (__psl1ght_prx_dtors_end = .);
	}
	.jcr            : { KEEP (*(.jcr)) }
	.data.rel.ro : { *(.data.rel.ro.local*) *(.data.rel.ro*) }
	.dynamic        : { *(.dynamic) }

	.data.sceFStub      : { KEEP (*(.data.sceFStub)) *(SORT(.data.sceFStub.*)) }

	.toc1		  : ALIGN(8) { *(.toc1) }
	/* 24-byte ELFv1 descriptors.  prxgen fills the third doubleword of each
	 * with the 32-bit {code, toc} pair the loader and import trampolines read
	 * (what sprxlinker does for executables) and relocates it. */
	.opd		  : ALIGN(8) { KEEP (*(.opd)) }
	.branch_lt	  : ALIGN(8) { *(.branch_lt) }
	/* The trailing word keeps .got even when no input has TOC entries: an
	 * empty .got is dropped and .TOC. would then be based on the first
	 * writable section, which can be in the code segment. */
	.got		  : ALIGN(8) { *(.got .toc) QUAD(0) }
	.toc.sceStub  : { KEEP (*(.toc.sceStub)) KEEP (*(SORT(.toc.sceStub.*))) }

	/* TLS: placed so prxgen can see and refuse it. */
	.tdata	  : { *(.tdata .tdata.* .gnu.linkonce.td.*) }
	.tbss		  : { *(.tbss .tbss.* .gnu.linkonce.tb.*) *(.tcommon) }

	.data           :
	{
		*(.data .data.* .gnu.linkonce.d.*)
		KEEP (*(.gnu.linkonce.d.*personality*))
		SORT(CONSTRUCTORS)
	}
	.data1          : { *(.data1) }
	.sdata          : {
		*(.sdata .sdata.* .gnu.linkonce.s.*)
	}
	_edata = .;
	PROVIDE (edata = .);

	__bss_start = .;
	.tocbss	  : ALIGN(8) { *(.tocbss)}
	.sbss           :
	{
		PROVIDE (__sbss_start = .);
		PROVIDE (___sbss_start = .);
		*(.dynsbss)
		*(.sbss .sbss.* .gnu.linkonce.sb.*)
		*(.scommon)
		PROVIDE (__sbss_end = .);
		PROVIDE (___sbss_end = .);
	}
	.plt            : { *(.plt) }
	.bss            :
	{
		*(.dynbss)
		*(.bss .bss.* .gnu.linkonce.b.*)
		*(COMMON)
		. = ALIGN(64 / 8);
	}
	_end = .;
	__end = .;
	PROVIDE (end = .);

	/* RSX-mapped memory (lv2.ld's hdr_rsx) has no equivalent in a module. */
	.rsx_image : { *(.rsx_*) }
	ASSERT(SIZEOF(.rsx_image) == 0, "lv2-prx.ld: .rsx_* sections (RSX-mapped memory) are not supported in a PRX module")

	/* Stabs debugging sections.  */
	.stab          0 : { *(.stab) }
	.stabstr       0 : { *(.stabstr) }
	.stab.excl     0 : { *(.stab.excl) }
	.stab.exclstr  0 : { *(.stab.exclstr) }
	.stab.index    0 : { *(.stab.index) }
	.stab.indexstr 0 : { *(.stab.indexstr) }
	.comment       0 : { *(.comment) }
	/* DWARF debug sections (addresses relative to section start). */
	.debug          0 : { *(.debug) }
	.line           0 : { *(.line) }
	.debug_srcinfo  0 : { *(.debug_srcinfo) }
	.debug_sfnames  0 : { *(.debug_sfnames) }
	.debug_aranges  0 : { *(.debug_aranges) }
	.debug_pubnames 0 : { *(.debug_pubnames) }
	.debug_info     0 : { *(.debug_info .gnu.linkonce.wi.*) }
	.debug_abbrev   0 : { *(.debug_abbrev) }
	.debug_line     0 : { *(.debug_line) }
	.debug_frame    0 : { *(.debug_frame) }
	.debug_str      0 : { *(.debug_str) }
	.debug_loc      0 : { *(.debug_loc) }
	.debug_macinfo  0 : { *(.debug_macinfo) }
	.debug_weaknames 0 : { *(.debug_weaknames) }
	.debug_funcnames 0 : { *(.debug_funcnames) }
	.debug_typenames 0 : { *(.debug_typenames) }
	.debug_varnames  0 : { *(.debug_varnames) }
	.debug_pubtypes 0 : { *(.debug_pubtypes) }
	.debug_ranges   0 : { *(.debug_ranges) }
	.gnu.attributes 0 : { KEEP (*(.gnu.attributes)) }
	/DISCARD/ : { *(.note.GNU-stack) *(.gnu_debuglink) }
}
