/*
 * rsx_cgbin.c
 *
 * rsxShaderProgram writer (see rsx_cgbin.h; the layout is rsx_shader_program.h): the header with
 * the program's own, the microcode, the parameter table, the vertex program's literal constants,
 * the fragment program uniforms' microcode offsets, the default values and the string table.
 */

#include <stdlib.h>
#include <string.h>

#include "rsx_arena.h"
#include "rsx_cgbin.h"
#include "rsx_shader_program.h"

/* part of code generation: its memory (rsx_codegen.c) */
#define malloc(n)		RsxArenaAlloc(n)
#define realloc(p, n)	RsxArenaRealloc(p, n)
#define free(p)			RsxArenaFree(p)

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

/* The container's type and shape for a CGtype code. */
static void TypeShape(int cg, unsigned int *type, unsigned int *rows, unsigned int *cols)
{
	*rows = 0;
	*cols = 1;
	if(cg >= RSX_CG_FLOAT && cg < RSX_CG_FLOAT1x1) {
		*type = RSX_SHADER_TYPE_FLOAT;
		*cols = (unsigned int) (cg - RSX_CG_FLOAT + 1);
	} else if(cg >= RSX_CG_FLOAT1x1 && cg < RSX_CG_FLOAT1x1 + 16) {
		*type = RSX_SHADER_TYPE_FLOAT;
		*rows = (unsigned int) (cg - RSX_CG_FLOAT1x1) / 4 + 1;
		*cols = (unsigned int) (cg - RSX_CG_FLOAT1x1) % 4 + 1;
	} else if(cg == RSX_CG_FLOAT1) {
		*type = RSX_SHADER_TYPE_FLOAT;
	} else if(cg >= RSX_CG_INT && cg <= RSX_CG_INT + 4) {
		*type = RSX_SHADER_TYPE_INT;
		*cols = cg == RSX_CG_INT ? 1 : (unsigned int) (cg - RSX_CG_INT);
	} else if(cg >= RSX_CG_BOOL && cg <= RSX_CG_BOOL + 4) {
		*type = RSX_SHADER_TYPE_BOOL;
		*cols = cg == RSX_CG_BOOL ? 1 : (unsigned int) (cg - RSX_CG_BOOL);
	} else {
		*cols = 0;
		switch(cg) {
		case RSX_CG_SAMPLER1D: *type = RSX_SHADER_TYPE_SAMPLER1D; break;
		case RSX_CG_SAMPLER2D: *type = RSX_SHADER_TYPE_SAMPLER2D; break;
		case RSX_CG_SAMPLER3D: *type = RSX_SHADER_TYPE_SAMPLER3D; break;
		case RSX_CG_SAMPLERRECT: *type = RSX_SHADER_TYPE_SAMPLERRECT; break;
		case RSX_CG_SAMPLERCUBE: *type = RSX_SHADER_TYPE_SAMPLERCUBE; break;
		default: *type = RSX_SHADER_TYPE_NONE; break;
		}
	}
}

/* The container's resource kind and number for a CGresource code (resIndex: the register of C). */
static void Resource(int cg, int resIndex, unsigned int *res, unsigned int *index)
{
	static const struct { int first, count; unsigned int res; } ranges[] = {
		{ RSX_CG_TEXUNIT0, 16, RSX_SHADER_RES_TEXUNIT },
		{ RSX_CG_ATTR0, 16, RSX_SHADER_RES_ATTR },
		{ RSX_CG_HPOS, 1, RSX_SHADER_RES_HPOS },
		{ RSX_CG_COL0, 2, RSX_SHADER_RES_COL },
		{ RSX_CG_BCOL0, 2, RSX_SHADER_RES_BCOL },
		{ RSX_CG_FOGCOORD, 1, RSX_SHADER_RES_FOG },
		{ RSX_CG_PSIZ, 1, RSX_SHADER_RES_PSIZ },
		{ RSX_CG_CLP0, 6, RSX_SHADER_RES_CLP },
		{ RSX_CG_TEXCOORD0, 10, RSX_SHADER_RES_TEXCOORD },
		{ RSX_CG_WPOS, 1, RSX_SHADER_RES_WPOS },
		{ RSX_CG_FACE, 1, RSX_SHADER_RES_FACE },
		{ RSX_CG_COLOR0, 4, RSX_SHADER_RES_COLOR },
		{ RSX_CG_DEPTH0, 1, RSX_SHADER_RES_DEPTH },
	};
	size_t i;

	*res = RSX_SHADER_RES_NONE;
	*index = 0;
	if(cg == RSX_CG_C) {
		*res = RSX_SHADER_RES_CONST;
		*index = (unsigned int) resIndex;
		return;
	}
	for(i = 0; i < sizeof(ranges) / sizeof(ranges[0]); i++) {
		if(cg >= ranges[i].first && cg < ranges[i].first + ranges[i].count) {
			*res = ranges[i].res;
			*index = (unsigned int) (cg - ranges[i].first);
			return;
		}
	}
}

static unsigned int AddString(Buf *strings, const char *s)
{
	unsigned int off;

	if(!s || !*s)
		return 0;
	off = (unsigned int) strings->len;
	PutBytes(strings, s, strlen(s) + 1);
	return off;
}

#define HEADER_SIZE		64
#define PARAM_SIZE		28
#define CONST_SIZE		20

static int IsConstant(const RsxCgParam *p)
{
	return p->var == RSX_CG_CONSTANT;
}

static int Write(FILE *out, const RsxCgBinary *bin, unsigned int profile, const unsigned char *header,
				 const unsigned int *ucode, int nwords)
{
	Buf b = { NULL, 0, 0 }, strings = { NULL, 0, 0 };
	size_t params, consts, offsets, defaults, rec;
	unsigned int nparams = 0, nconsts = 0, noffsets = 0, ndefaults = 0, type, rows, cols, res, index;
	unsigned int offsetAt, defaultAt, constAt, var, flags;
	int i, k, ok;

	for(i = 0; i < bin->nparams; i++) {
		const RsxCgParam *p = &bin->params[i];

		if(IsConstant(p)) {
			nconsts++;
			continue;
		}
		nparams++;
		noffsets += (unsigned int) p->nconst;
		ndefaults += p->hasDefault ? 1 : 0;
	}

	PutBytes(&b, header, HEADER_SIZE);
	for(i = 0; i < nwords; i++)
		PutWord(&b, ucode[i]);
	params = b.len;
	consts = params + PARAM_SIZE * (size_t) nparams;
	offsets = consts + CONST_SIZE * (size_t) nconsts;
	defaults = offsets + 4 * (size_t) noffsets;
	Reserve(&b, defaults + 16 * (size_t) ndefaults - b.len);
	memset(b.p + b.len, 0, defaults + 16 * (size_t) ndefaults - b.len);
	b.len = defaults + 16 * (size_t) ndefaults;
	PutBytes(&strings, "", 1);

	rec = params;
	constAt = (unsigned int) consts;
	offsetAt = (unsigned int) offsets;
	defaultAt = (unsigned int) defaults;
	for(i = 0; i < bin->nparams; i++) {
		const RsxCgParam *p = &bin->params[i];

		if(IsConstant(p)) {
			SetWord(&b, constAt, (unsigned int) p->resIndex);
			for(k = 0; k < 4; k++)
				SetWord(&b, constAt + 4 + 4 * k, FloatBits(p->defaultValue[k]));
			constAt += CONST_SIZE;
			continue;
		}
		TypeShape(p->type, &type, &rows, &cols);
		Resource(p->res, p->resIndex, &res, &index);
		SetWord(&b, rec, AddString(&strings, p->name));
		SetWord(&b, rec + 4, AddString(&strings, p->semantic));
		if(p->hasDefault) {
			SetWord(&b, rec + 8, defaultAt);
			for(k = 0; k < 4; k++)
				SetWord(&b, defaultAt + 4 * k, FloatBits(p->defaultValue[k]));
			defaultAt += 16;
		}
		if(p->nconst) {
			SetWord(&b, rec + 12, offsetAt);
			for(k = 0; k < p->nconst; k++, offsetAt += 4)
				SetWord(&b, offsetAt, (unsigned int) p->constOffsets[k]);
		}
		SetWord(&b, rec + 16, (unsigned int) p->nconst << 16 | index);
		SetWord(&b, rec + 20, type << 24 | rows << 16 | cols << 8 | res);
		var = p->var == RSX_CG_VARYING ? RSX_SHADER_VARYING : RSX_SHADER_UNIFORM;
		flags = (p->direction == RSX_CG_OUT ? RSX_SHADER_PARAM_OUTPUT : 0) |
				(p->isReferenced ? RSX_SHADER_PARAM_REFERENCED : 0);
		SetWord(&b, rec + 24, var << 24 | flags << 16 | ((unsigned int) p->paramno & 0xffff));
		rec += PARAM_SIZE;
	}

	SetWord(&b, 0, RSX_SHADER_MAGIC);
	SetWord(&b, 4, RSX_SHADER_VERSION << 16 | profile);
	SetWord(&b, 12, HEADER_SIZE);
	SetWord(&b, 16, (unsigned int) nwords * 4);
	SetWord(&b, 20, nparams ? (unsigned int) params : 0);
	SetWord(&b, 24, nparams << 16 | nconsts);
	SetWord(&b, 28, nconsts ? (unsigned int) consts : 0);
	SetWord(&b, 32, (unsigned int) b.len);
	PutBytes(&b, strings.p, strings.len);
	SetWord(&b, 8, (unsigned int) b.len);

	ok = fwrite(b.p, 1, b.len, out) == b.len;
	free(b.p);
	free(strings.p);
	return ok;
}

static void PutHeaderWord(unsigned char *h, size_t off, unsigned int w)
{
	h[off] = (unsigned char) (w >> 24);
	h[off + 1] = (unsigned char) (w >> 16);
	h[off + 2] = (unsigned char) (w >> 8);
	h[off + 3] = (unsigned char) w;
}

/* The program's own header sits at offset 36 of the container header. */
int RsxCgWriteVertexProgram(FILE *out, const RsxCgBinary *bin, const RsxCgVpHeader *h,
							const unsigned int *ucode, int nwords)
{
	unsigned char header[HEADER_SIZE];

	memset(header, 0, sizeof(header));
	PutHeaderWord(header, 36, h->attributeInputMask);
	PutHeaderWord(header, 40, h->attributeOutputMask);
	PutHeaderWord(header, 44, h->userClipMask);
	PutHeaderWord(header, 48, h->instructionCount << 16 | (h->instructionSlot & 0xffff));
	header[52] = (unsigned char) h->registerCount;
	return Write(out, bin, RSX_SHADER_VERTEX, header, ucode, nwords);
}

int RsxCgWriteFragmentProgram(FILE *out, const RsxCgBinary *bin, const RsxCgFpHeader *h,
							  const unsigned int *ucode, int nwords)
{
	unsigned char header[HEADER_SIZE];

	memset(header, 0, sizeof(header));
	PutHeaderWord(header, 36, h->attributeInputMask);
	PutHeaderWord(header, 40, h->texCoordsInputMask << 16 | (h->texCoords2D & 0xffff));
	PutHeaderWord(header, 44, h->texCoordsCentroid << 16 | (h->registerCount & 0xff) << 8 |
				  (h->flags & 0xff));
	return Write(out, bin, RSX_SHADER_FRAGMENT, header, ucode, nwords);
}
