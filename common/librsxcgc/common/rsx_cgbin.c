/*
 * rsx_cgbin.c
 *
 * rsxShaderProgram writer (see rsx_cgbin.h). Layout:
 *
 *   0x00  header: profile, binaryFormatRevision, totalSize, parameterCount, parameterArray,
 *         program, ucodeSize, ucode (8 words)
 *   0x20  parameter records, 12 words each: type, res, var, resIndex, name, defaultValue,
 *         embeddedConst, semantic, direction, paramno, isReferenced, isShared
 *         strings and default values, per parameter: semantic, then the default value (4 floats,
 *         16-byte aligned), then the embedded constant offsets (count, then byte offsets into the
 *         microcode; fragment programs only, 4-byte aligned), then the name
 *         profile program header (16-byte aligned)
 *         microcode (16-byte aligned)
 *
 * Offsets are from the start of the file; 0 means "none".
 */

#include <stdlib.h>
#include <string.h>

#include "rsx_cgbin.h"

/*
 * memory.h, when included by the compiler's other files, maps malloc to the current scope's pool;
 * this file is not compiled against it, so plain libc is used.
 */

typedef struct Buf { unsigned char *p; size_t len, cap; } Buf;

static void Reserve(Buf *b, size_t n)
{
	if(b->len + n > b->cap) {
		b->cap = (b->len + n) * 2 + 256;
		b->p = (unsigned char *) realloc(b->p, b->cap);
	}
}

static void PutBytes(Buf *b, const void *data, size_t n)
{
	Reserve(b, n);
	memcpy(b->p + b->len, data, n);
	b->len += n;
}

static void PutWord(Buf *b, unsigned int w)
{
	unsigned char be[4];

	be[0] = (unsigned char) (w >> 24);
	be[1] = (unsigned char) (w >> 16);
	be[2] = (unsigned char) (w >> 8);
	be[3] = (unsigned char) w;
	PutBytes(b, be, 4);
}

static void SetWord(Buf *b, size_t off, unsigned int w)
{
	b->p[off] = (unsigned char) (w >> 24);
	b->p[off + 1] = (unsigned char) (w >> 16);
	b->p[off + 2] = (unsigned char) (w >> 8);
	b->p[off + 3] = (unsigned char) w;
}

static void Align(Buf *b, size_t a)
{
	static const unsigned char zero[16];

	while(b->len % a)
		PutBytes(b, zero, 1);
}

static unsigned int FloatBits(float f)
{
	unsigned int u;

	memcpy(&u, &f, 4);
	return u;
}

void RsxCgInit(RsxCgBinary *bin)
{
	memset(bin, 0, sizeof(*bin));
}

void RsxCgFree(RsxCgBinary *bin)
{
	int i;

	for(i = 0; i < bin->nparams; i++) {
		free(bin->params[i].name);
		free(bin->params[i].semantic);
		free(bin->params[i].constOffsets);
	}
	free(bin->params);
	memset(bin, 0, sizeof(*bin));
}

static char *Dup(const char *s)
{
	char *d;

	if(!s)
		return NULL;
	d = (char *) malloc(strlen(s) + 1);
	strcpy(d, s);
	return d;
}

RsxCgParam *RsxCgAddParam(RsxCgBinary *bin, const char *name, const char *semantic, int type, int res,
						  int var, int resIndex, int direction, int paramno, int isReferenced)
{
	RsxCgParam *p;

	if(bin->nparams == bin->maxparams) {
		bin->maxparams = bin->maxparams ? bin->maxparams * 2 : 16;
		bin->params = (RsxCgParam *) realloc(bin->params, bin->maxparams * sizeof(RsxCgParam));
	}
	p = &bin->params[bin->nparams++];
	memset(p, 0, sizeof(*p));
	p->name = Dup(name);
	p->semantic = semantic && *semantic ? Dup(semantic) : NULL;
	p->type = type;
	p->res = res;
	p->var = var;
	p->resIndex = resIndex;
	p->direction = direction;
	p->paramno = paramno;
	p->isReferenced = isReferenced;
	return p;
}

void RsxCgAddConstOffset(RsxCgParam *p, int offset)
{
	if(p->nconst == p->maxconst) {
		p->maxconst = p->maxconst ? p->maxconst * 2 : 4;
		p->constOffsets = (int *) realloc(p->constOffsets, p->maxconst * sizeof(int));
	}
	p->constOffsets[p->nconst++] = offset;
}

static int Write(FILE *out, const RsxCgBinary *bin, unsigned int profile, const unsigned int *header,
				 int nheader, const unsigned int *ucode, int nwords)
{
	Buf b = { NULL, 0, 0 };
	size_t paramArray = 32, rec, program, code;
	int i, k, ok;

	for(i = 0; i < 8; i++)
		PutWord(&b, 0);
	for(i = 0; i < bin->nparams * 12; i++)
		PutWord(&b, 0);

	for(i = 0; i < bin->nparams; i++) {
		const RsxCgParam *p = &bin->params[i];
		unsigned int semOff = 0, defOff = 0, embOff = 0, nameOff;

		if(p->semantic) {
			semOff = (unsigned int) b.len;
			PutBytes(&b, p->semantic, strlen(p->semantic) + 1);
		}
		if(p->hasDefault) {
			Align(&b, 16);
			defOff = (unsigned int) b.len;
			for(k = 0; k < 4; k++)
				PutWord(&b, FloatBits(p->defaultValue[k]));
		}
		if(p->nconst) {
			Align(&b, 4);
			embOff = (unsigned int) b.len;
			PutWord(&b, (unsigned int) p->nconst);
			for(k = 0; k < p->nconst; k++)
				PutWord(&b, (unsigned int) p->constOffsets[k]);
		}
		nameOff = (unsigned int) b.len;
		PutBytes(&b, p->name, strlen(p->name) + 1);

		rec = paramArray + 48 * (size_t) i;
		SetWord(&b, rec, (unsigned int) p->type);
		SetWord(&b, rec + 4, (unsigned int) p->res);
		SetWord(&b, rec + 8, (unsigned int) p->var);
		SetWord(&b, rec + 12, (unsigned int) p->resIndex);
		SetWord(&b, rec + 16, nameOff);
		SetWord(&b, rec + 20, defOff);
		SetWord(&b, rec + 24, embOff);
		SetWord(&b, rec + 28, semOff);
		SetWord(&b, rec + 32, (unsigned int) p->direction);
		SetWord(&b, rec + 36, (unsigned int) p->paramno);
		SetWord(&b, rec + 40, (unsigned int) p->isReferenced);
		SetWord(&b, rec + 44, (unsigned int) p->isShared);
	}

	Align(&b, 16);
	program = b.len;
	for(i = 0; i < nheader; i++)
		PutWord(&b, header[i]);
	Align(&b, 16);
	code = b.len;
	for(i = 0; i < nwords; i++)
		PutWord(&b, ucode[i]);

	SetWord(&b, 0, profile);
	SetWord(&b, 4, RSX_CGBIN_REVISION);
	SetWord(&b, 8, (unsigned int) b.len);
	SetWord(&b, 12, (unsigned int) bin->nparams);
	SetWord(&b, 16, (unsigned int) paramArray);
	SetWord(&b, 20, (unsigned int) program);
	SetWord(&b, 24, (unsigned int) nwords * 4);
	SetWord(&b, 28, (unsigned int) code);

	ok = fwrite(b.p, 1, b.len, out) == b.len;
	free(b.p);
	return ok;
}

int RsxCgWriteVertexProgram(FILE *out, const RsxCgBinary *bin, const RsxCgVpHeader *h,
							const unsigned int *ucode, int nwords)
{
	unsigned int w[6];

	w[0] = h->instructionCount;
	w[1] = h->instructionSlot;
	w[2] = h->registerCount;
	w[3] = h->attributeInputMask;
	w[4] = h->attributeOutputMask;
	w[5] = h->userClipMask;
	return Write(out, bin, RSX_CGBIN_PROFILE_VP, w, 6, ucode, nwords);
}

int RsxCgWriteFragmentProgram(FILE *out, const RsxCgBinary *bin, const RsxCgFpHeader *h,
							  const unsigned int *ucode, int nwords)
{
	unsigned int w[8];

	w[0] = h->instructionCount;
	w[1] = h->attributeInputMask;
	w[2] = h->partialTexType;
	w[3] = h->texCoords;
	w[4] = h->registerCount;
	w[5] = h->flags;
	w[6] = 0;
	w[7] = 0;
	return Write(out, bin, RSX_CGBIN_PROFILE_FP, w, 8, ucode, nwords);
}
