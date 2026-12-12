/*
 * qsort and bsearch for VSH plugins: the XMB's versions, with the callback
 * passed the way Sony's code calls function pointers.
 *
 * A PSL1GHT function pointer is the address of a 24-byte descriptor
 * {code64, toc64, {code32, toc32}}; the XMB's code reads a function pointer
 * as an 8-byte {code32, toc32} descriptor.  __get_opd32() is the address of
 * that third doubleword (filled in by sprxlinker for programs and by prxgen
 * for modules), as PSL1GHT's other callback wrappers pass it.
 */
#include <stddef.h>
#include <stdint.h>
#include <ppu-asm.h>

typedef int (*compare_fn)(const void *, const void *);

extern void __vsh_qsort(void *base, size_t n, size_t size, const void *cmp32);
extern void *__vsh_bsearch(const void *key, const void *base, size_t n, size_t size, const void *cmp32);

void qsort(void *base, size_t n, size_t size, compare_fn cmp)
{
	__vsh_qsort(base, n, size, (const void *)__get_opd32(cmp));
}

void *bsearch(const void *key, const void *base, size_t n, size_t size, compare_fn cmp)
{
	return __vsh_bsearch(key, base, n, size, (const void *)__get_opd32(cmp));
}
