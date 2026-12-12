/*
 * lv2-prx-crt.S - crt object for CellOS Lv-2 relocatable modules (PRX).
 *
 * Adapted from PS3DK's runtime/lv2/crt/lv2-prx.S (MIT,
 * https://github.com/FirebirdTA01/PS3DK) for PSL1GHT's 24-byte ELFv1
 * function descriptors.
 *
 * Linked into every module built with lv2-prx.ld.  Emits everything a module
 * needs that is not per-module content:
 *
 *   1. The 52-byte module-info block in .rodata.sceModuleInfo.  Name, version
 *      and attributes are left zero; prxgen writes them post-link.  The five
 *      pointer fields are symbol references so that -Wl,-q keeps an
 *      R_PPC64_ADDR32 for each: the loader applies the relocation segment
 *      before it reads this block.
 *
 *   2. The 4-byte prefix words at the start of .lib.ent.top / .lib.stub.top
 *      (exports_start/imports_start = range start + 4, as in lv2-sprx.S) and a
 *      terminator word in .lib.ent.btm / .lib.stub.btm whose address is the
 *      range end.
 *
 *   3. Weak default module_start / module_stop returning SYS_PRX_RESIDENT (0),
 *      and the nameless management export record (attributes 0x8000), plus
 *      the module_info variable that shipped modules export from the same
 *      record.  Defining either function in C overrides the default.  The
 *      record's start/stop entries point at __psl1ght_prx_start/_stop
 *      (lv2-prx-init.c, linked into the same lv2-prx-crt.o), which run the
 *      module's constructors and destructors around module_start/module_stop.
 *
 * Function addresses in export records point at descriptor + 16: the third
 * doubleword of a 24-byte .opd entry, which prxgen fills with the 32-bit
 * {code, toc} pair the loader and import trampolines read, and relocates.
 * (sprxlinker does the same fill for executables; __get_opd32() is also +16.)
 *
 * Per-module exports (named libraries) come from <sys/prx_module.h> macros in
 * the module's own exports.S.
 *
 * NIDs: module_start 0xBC9A0086, module_stop 0xAB779874, module_info
 * (variable) 0xD7F43016.  module_exit 0x3AB9A95E, module_prologue 0x0D10FD3F
 * and module_epilogue 0x330F7005 are not emitted.
 */

	/* ------------------------------------------------------------------
	 * 1. Module-info block (52 bytes).
	 * ------------------------------------------------------------------ */
	.section ".rodata.sceModuleInfo","a"
	.align 2
	.globl __sys_prx_module_info
__sys_prx_module_info:
	.short 0x0000                     /* 0x00 attributes   (prxgen) */
	.byte  0x00, 0x00                 /* 0x02 version[2]   (prxgen) */
	.space 28, 0x00                   /* 0x04 name[28]     (prxgen) */
	.long  .TOC.                      /* 0x20 toc                   */
	.long  .Lprx_libent_top + 4       /* 0x24 exports_start         */
	.long  .Lprx_libent_btm           /* 0x28 exports_end           */
	.long  .Lprx_libstub_top + 4      /* 0x2c imports_start         */
	.long  .Lprx_libstub_btm          /* 0x30 imports_end           */
	.size  __sys_prx_module_info, . - __sys_prx_module_info

	/* ------------------------------------------------------------------
	 * 2. Range prefix and terminator words.
	 * ------------------------------------------------------------------ */
	.section ".lib.ent.top","a"
	.align 2
.Lprx_libent_top:
	.long 0

	.section ".lib.ent.btm","a"
	.align 2
.Lprx_libent_btm:
	.long 0

	.section ".lib.stub.top","a"
	.align 2
.Lprx_libstub_top:
	.long 0

	.section ".lib.stub.btm","a"
	.align 2
.Lprx_libstub_btm:
	.long 0

	/* ------------------------------------------------------------------
	 * 3a. Weak default entry points (ELFv1, 24-byte descriptors).
	 * ------------------------------------------------------------------ */
	.section ".text.module_start","ax",@progbits
	.align 2
	.weak module_start
	.section ".opd","aw"
	.align 3
module_start:
	.quad .L.module_start, .TOC.@tocbase, 0
	.previous
	.type module_start, @function
.L.module_start:
	li 3, 0                           /* SYS_PRX_RESIDENT */
	blr
	.size module_start, . - .L.module_start

	.section ".text.module_stop","ax",@progbits
	.align 2
	.weak module_stop
	.section ".opd","aw"
	.align 3
module_stop:
	.quad .L.module_stop, .TOC.@tocbase, 0
	.previous
	.type module_stop, @function
.L.module_stop:
	li 3, 0                           /* SYS_PRX_STOP_OK */
	blr
	.size module_stop, . - .L.module_stop

	/* ------------------------------------------------------------------
	 * 3b. Management export record: 28 bytes (size 0x1c), version 0,
	 *     attributes 0x8000 with 0x0001 clear.  Retail Lv-2 walks .lib.ent
	 *     in fixed 0x1c steps.  nids[] and addrs[] are parallel: the
	 *     functions, then the variables (module_info).
	 * ------------------------------------------------------------------ */
	.section ".rodata.sceExportNID","a"
	.align 2
.Lprx_mgmt_nids:
	.long 0xBC9A0086                  /* module_start */
	.long 0xAB779874                  /* module_stop  */
.Lprx_mgmt_nids_funcs_end:
	.long 0xD7F43016                  /* module_info (variable) */
.Lprx_mgmt_nids_end:

	.section ".rodata.sceExportAddr","a"
	.align 2
.Lprx_mgmt_addrs:
	.long __psl1ght_prx_start + 16    /* -> 32-bit {code, toc} in the descriptor; */
	.long __psl1ght_prx_stop + 16     /*    these call module_start / module_stop */
	.long __sys_prx_module_info       /* -> the block in section 1 */
.Lprx_mgmt_addrs_end:

	.section ".lib.ent","a"
	.align 2
.Lprx_mgmt_record:
	.byte  0x1c                       /* 0x00 size = 28              */
	.byte  0x00                       /* 0x01 unk0                   */
	.short 0x0000                     /* 0x02 version                */
	.short 0x8000                     /* 0x04 attributes: management */
	.short (.Lprx_mgmt_nids_funcs_end - .Lprx_mgmt_nids) / 4      /* 0x06 num_func */
	.short (.Lprx_mgmt_nids_end - .Lprx_mgmt_nids_funcs_end) / 4  /* 0x08 num_var  */
	.short 0x0000                     /* 0x0a num_tlsvar             */
	.byte  0x00                       /* 0x0c info_hash              */
	.byte  0x00                       /* 0x0d info_tlshash           */
	.short 0x0000                     /* 0x0e unk1                   */
	.long  0x00000000                 /* 0x10 name: none (nameless)  */
	.long  .Lprx_mgmt_nids            /* 0x14 nids                   */
	.long  .Lprx_mgmt_addrs           /* 0x18 addrs                  */
	.size .Lprx_mgmt_record, . - .Lprx_mgmt_record
