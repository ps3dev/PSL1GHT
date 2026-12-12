/*! \file sys/prx_module.h
 \brief Authoring a CellOS Lv-2 relocatable module (PRX).

 Adapted from PS3DK's sdk/include/sys/prx_module.h (MIT,
 https://github.com/FirebirdTA01/PS3DK) for PSL1GHT's 24-byte function
 descriptors.

 A module's exports live in a small exports.S next to its C sources:

 \code
 #include <sys/prx_module.h>

 PRX_LIBRARY_BEGIN(mylib, "mylib")
     PRX_EXPORT_FUNC(mylib_add,   0x1234abcd)
     PRX_EXPORT_FUNC(mylib_hello, 0x9876fedc)
 PRX_LIBRARY_END(mylib)
 \endcode

 Each NID is the export's FNID.  The same name/NID pairs go into the
 importer's stub library (exports.h with EXPORT(name, nid), built with the
 ppu/sprx/common sources).

 Each library becomes one 28-byte export record (size 0x1c, version 1,
 attributes 0x0001): retail Lv-2 walks the export table in fixed 0x1c steps.
 num_func is computed by the assembler, so nothing is patched post-link on the
 export side.

 The nameless management record (module_start, module_stop and the
 module_info variable) is emitted by lv2-prx-crt.o, which also provides weak
 module_start / module_stop returning SYS_PRX_RESIDENT; define either in C to
 override, or use SYS_MODULE_START / SYS_MODULE_STOP from <sys/moduleexport.h>.

 Variable and TLS exports are not supported.
*/

#ifndef __SYS_PRX_MODULE_H__
#define __SYS_PRX_MODULE_H__

/* Management-record NIDs. */
#define SYS_PRX_NID_MODULE_START    0xBC9A0086
#define SYS_PRX_NID_MODULE_STOP     0xAB779874
#define SYS_PRX_NID_MODULE_EXIT     0x3AB9A95E
#define SYS_PRX_NID_MODULE_PROLOGUE 0x0D10FD3F
#define SYS_PRX_NID_MODULE_EPILOGUE 0x330F7005

/* Export-record attribute bits. */
#define SYS_PRX_LIBATTR_LIBRARY     0x0001
#define SYS_PRX_LIBATTR_MANAGEMENT  0x8000

#if defined(__ASSEMBLER__) || defined(__ASSEMBLY__)

/*
 * PRX_LIBRARY_BEGIN(tag, "name")
 *   tag  - an identifier unique within this .S file (used for labels)
 *   name - the library name an importer's stub library refers to
 *          (LIBRARY_NAME in its config.h)
 */
#define PRX_LIBRARY_BEGIN(tag, name)                                    \
	.section ".rodata.sceExportName","a";                           \
	.align 2;                                                       \
	.Lprx_name_##tag: .asciz name;                                  \
	.section ".rodata.sceExportNID","a";                            \
	.align 2;                                                       \
	.Lprx_nids_##tag:;                                              \
	.section ".rodata.sceExportAddr","a";                           \
	.align 2;                                                       \
	.Lprx_addrs_##tag:

/*
 * PRX_EXPORT_FUNC(symbol, nid)
 *   Appends one function export.  `symbol' must be a global C function of
 *   this module.  Its value is its 24-byte descriptor in .opd; the export
 *   address is descriptor + 16, the 32-bit {code, toc} pair that prxgen fills
 *   in and the importer's trampoline reads.
 */
#define PRX_EXPORT_FUNC(sym, nid)                                       \
	.section ".rodata.sceExportNID","a";                            \
	.long nid;                                                      \
	.section ".rodata.sceExportAddr","a";                           \
	.long sym + 16

/*
 * PRX_LIBRARY_END(tag)
 *   Closes the arrays and emits the 28-byte .lib.ent record.
 */
#define PRX_LIBRARY_END(tag)                                            \
	.section ".rodata.sceExportNID","a";                            \
	.Lprx_nids_end_##tag:;                                          \
	.section ".rodata.sceExportAddr","a";                           \
	.Lprx_addrs_end_##tag:;                                         \
	.section ".lib.ent","a";                                        \
	.align 2;                                                       \
	.Lprx_record_##tag:;                                            \
	.byte  0x1c;                            /* size         */      \
	.byte  0x00;                            /* unk0         */      \
	.short 0x0001;                          /* version      */      \
	.short SYS_PRX_LIBATTR_LIBRARY;         /* attributes   */      \
	.short (.Lprx_nids_end_##tag - .Lprx_nids_##tag) / 4; /* num_func */ \
	.short 0x0000;                          /* num_var      */      \
	.short 0x0000;                          /* num_tlsvar   */      \
	.byte  0x00;                            /* info_hash    */      \
	.byte  0x00;                            /* info_tlshash */      \
	.short 0x0000;                          /* unk1         */      \
	.long  .Lprx_name_##tag;                /* name         */      \
	.long  .Lprx_nids_##tag;                /* nids         */      \
	.long  .Lprx_addrs_##tag                /* addrs        */

#else /* C / C++ */

#include <stddef.h>
#include <sys/prx.h>	/* SYS_PRX_RESIDENT, SYS_PRX_NO_RESIDENT, SYS_PRX_STOP_OK, ... */

#ifdef __cplusplus
extern "C" {
#endif

/* Module entry points, called from sysPrxStartModule / sysPrxStopModule in
   the loading process.  module_start returns SYS_PRX_RESIDENT to stay loaded;
   any other value makes Lv-2 unload the module and is reported to the caller.
   module_stop returns SYS_PRX_STOP_OK or SYS_PRX_STOP_FAIL. */
int module_start(size_t args, void *argp);
int module_stop(size_t args, void *argp);

#ifdef __cplusplus
}
#endif

#endif /* __ASSEMBLER__ */

#endif /* __SYS_PRX_MODULE_H__ */
