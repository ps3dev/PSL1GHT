/* util.c - errors, file I/O and big-endian helpers. */

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prxgen.h"

const char *prxgen_prog = "prxgen";

void die(const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "%s: error: ", prxgen_prog);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	exit(1);
}

void warnx(const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "%s: warning: ", prxgen_prog);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

void *xmalloc(size_t n)
{
	void *p = calloc(1, n ? n : 1);
	if (!p) die("out of memory");
	return p;
}

void *xrealloc(void *p, size_t n)
{
	p = realloc(p, n ? n : 1);
	if (!p) die("out of memory");
	return p;
}

uint8_t *read_file(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *buf;
	long len;

	if (!f) die("cannot open %s: %s", path, strerror(errno));
	if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0)
		die("cannot size %s: %s", path, strerror(errno));
	buf = xmalloc((size_t)len);
	if (len > 0 && fread(buf, 1, (size_t)len, f) != (size_t)len)
		die("cannot read %s: %s", path, strerror(errno));
	fclose(f);
	*size = (size_t)len;
	return buf;
}

void write_file(const char *path, const uint8_t *data, size_t size)
{
	FILE *f = fopen(path, "wb");
	if (!f) die("cannot create %s: %s", path, strerror(errno));
	if (size > 0 && fwrite(data, 1, size, f) != size)
		die("cannot write %s: %s", path, strerror(errno));
	if (fclose(f) != 0) die("cannot write %s: %s", path, strerror(errno));
}

uint16_t rd16(const uint8_t *b) { return (uint16_t)((b[0] << 8) | b[1]); }
uint32_t rd32(const uint8_t *b) { return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3]; }
uint64_t rd64(const uint8_t *b) { return ((uint64_t)rd32(b) << 32) | rd32(b + 4); }
void wr16(uint8_t *b, uint16_t v) { b[0] = (uint8_t)(v >> 8); b[1] = (uint8_t)v; }
void wr32(uint8_t *b, uint32_t v) { wr16(b, (uint16_t)(v >> 16)); wr16(b + 2, (uint16_t)v); }
void wr64(uint8_t *b, uint64_t v) { wr32(b, (uint32_t)(v >> 32)); wr32(b + 4, (uint32_t)v); }
