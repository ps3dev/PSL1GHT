/*! \file sys/moduleexport.h
 \brief Module identity and entry-point macros for PRX modules written in C/C++.

 Adapted from PS3DK's sdk/include/sys/moduleexport.h (MIT,
 https://github.com/FirebirdTA01/PS3DK).

 \code
 #include <sys/moduleexport.h>

 SYS_MODULE_INFO(mylib, 0, 1, 0);
 SYS_MODULE_START(mylib_start);
 SYS_MODULE_STOP(mylib_stop);

 int mylib_start(size_t args, void *argp) { ... return SYS_PRX_RESIDENT; }
 int mylib_stop(size_t args, void *argp)  { ... return SYS_PRX_STOP_OK; }
 \endcode

 \par SYS_MODULE_INFO(name, attribute, major, minor)
 Records the module name, attributes word and version in the non-loaded
 section <tt>.psl1ght.module_identity</tt>. <tt>prxgen build</tt> copies them
 into the module-info block, so <tt>--name</tt>/<tt>--version</tt>/<tt>--attributes</tt>
 are not needed; if both are given they must agree. \c name is an identifier
 of at most SYS_MODULE_NAME_LEN characters. \c attribute, \c major and
 \c minor must be integer literals (they are emitted through the assembler).
 Use it once per module.

 \par SYS_MODULE_START(fn) / SYS_MODULE_STOP(fn)
 Make \c fn the module's module_start / module_stop: an alias overriding the
 crt's weak defaults. \c fn must be defined in the same translation unit and
 take <tt>(size_t args, void *argp)</tt>. In C++ declare it <tt>extern "C"</tt>.
 Defining module_start / module_stop directly is equivalent.

 \par SYS_MODULE_HEAP_SIZE(bytes)
 Size of the module's malloc heap when it uses newlib (default 256 KB,
 rounded up to 64 KB). It is allocated on the first malloc and freed when the
 module stops. Use it once per module, at file scope.

 \par SYS_MODULE_EXIT(fn), SYS_MODULE_STOP_LEVEL(level)
 Not supported: using them fails to compile rather than producing a module
 that silently ignores them.

 \sa \ref PRX.md "Building PRX modules"
*/

#ifndef __SYS_MODULEEXPORT_H__
#define __SYS_MODULEEXPORT_H__

#include <sys/prx_module.h>

/* Longest module name the module-info block holds (plus its NUL). */
#define SYS_MODULE_NAME_LEN 27

/* Module attributes word (SYS_MODULE_INFO's `attribute'). */
#define SYS_MODULE_ATTR_CANT_STOP       (0x0001)
#define SYS_MODULE_ATTR_EXCLUSIVE_LOAD  (0x0002)
#define SYS_MODULE_ATTR_EXCLUSIVE_START (0x0004)

/* Stop levels (SYS_MODULE_STOP_LEVEL's `level'). */
#define SYS_MODULE_STOP_LEVEL_USER      0x00000000
#define SYS_MODULE_STOP_LEVEL_SYSTEM    0x00004000

#if !defined(__ASSEMBLER__) && !defined(__ASSEMBLY__)

#define __PSL1GHT_MODEXP_STR(x)  #x
#define __PSL1GHT_MODEXP_XSTR(x) __PSL1GHT_MODEXP_STR(x)

#if defined(__cplusplus)
#define __PSL1GHT_MODEXP_ASSERT(cond, msg) static_assert(cond, msg)
#else
#define __PSL1GHT_MODEXP_ASSERT(cond, msg) _Static_assert(cond, msg)
#endif

/*
 * Identity record (36 bytes, big-endian), read by `prxgen build':
 *   0x00 "PMI\1"   magic and record version
 *   0x04 u16       attributes
 *   0x06 u8, u8    version major, minor
 *   0x08 char[28]  module name, NUL-terminated
 */
#define SYS_MODULE_INFO(name, attribute, major, minor)                         \
    __PSL1GHT_MODEXP_ASSERT(sizeof(#name) <= SYS_MODULE_NAME_LEN + 1,          \
                            "SYS_MODULE_INFO: module name is too long");       \
    __PSL1GHT_MODEXP_ASSERT(sizeof(#name) > 1,                                 \
                            "SYS_MODULE_INFO: module name is empty");          \
    __PSL1GHT_MODEXP_ASSERT((attribute) >= 0 && (attribute) <= 0xffff,         \
                            "SYS_MODULE_INFO: attributes must fit 16 bits");   \
    __PSL1GHT_MODEXP_ASSERT((major) >= 0 && (major) <= 0xff &&                 \
                            (minor) >= 0 && (minor) <= 0xff,                   \
                            "SYS_MODULE_INFO: version parts must fit 8 bits"); \
    __asm__(".pushsection .psl1ght.module_identity,\"\",@progbits\n\t"         \
            ".ascii \"PMI\\001\"\n\t"                                          \
            ".short " __PSL1GHT_MODEXP_XSTR(attribute) "\n\t"                  \
            ".byte " __PSL1GHT_MODEXP_XSTR(major) ", "                         \
                     __PSL1GHT_MODEXP_XSTR(minor) "\n\t"                       \
            "0:\n\t"                                                           \
            ".asciz \"" #name "\"\n\t"                                         \
            ".org 0b + 28\n\t"                                                 \
            ".popsection");                                                    \
    extern int __psl1ght_module_info_declared

/* A compiler-visible alias: GCC refuses it unless `fn' is defined in this
   translation unit, so a misspelled target cannot fall back to the crt's
   weak default. */
#define __PSL1GHT_MODEXP_BIND(entry, fn)                                       \
    int entry(size_t args, void *argp) __attribute__((alias(#fn)))

#define SYS_MODULE_START(fn) __PSL1GHT_MODEXP_BIND(module_start, fn)
#define SYS_MODULE_STOP(fn)  __PSL1GHT_MODEXP_BIND(module_stop, fn)

#if defined(__cplusplus)
#define __PSL1GHT_MODEXP_EXTERN extern "C"
#else
#define __PSL1GHT_MODEXP_EXTERN extern
#endif

#define SYS_MODULE_HEAP_SIZE(bytes)                                            \
    __PSL1GHT_MODEXP_EXTERN unsigned int __psl1ght_prx_heap_size;              \
    unsigned int __psl1ght_prx_heap_size = (bytes)

#define SYS_MODULE_EXIT(fn)                                                    \
    __PSL1GHT_MODEXP_ASSERT(0, "SYS_MODULE_EXIT is not supported: modules "    \
                            "carry module_start and module_stop only");        \
    extern int __psl1ght_module_exit_declared

#define SYS_MODULE_STOP_LEVEL(level)                                           \
    __PSL1GHT_MODEXP_ASSERT(0, "SYS_MODULE_STOP_LEVEL is not supported: "      \
                            "modules cannot export variables");                \
    extern int __psl1ght_module_stop_level_declared

#endif /* !__ASSEMBLER__ */

#endif /* __SYS_MODULEEXPORT_H__ */
