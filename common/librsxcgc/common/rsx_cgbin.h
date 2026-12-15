/*
 * rsx_cgbin.h
 *
 * Writer for the rsxShaderProgram container that the PS3 runtime loads (.vpo / .fpo): a header,
 * the parameter table, its strings, default values and constant slot offsets, the profile's
 * program header and the microcode. All words are big-endian.
 *
 * Enumerant values are those of the public Cg runtime API (CGtype, CGresource, CGenum).
 */

#ifndef RSX_CGBIN_H_
#define RSX_CGBIN_H_

#include <stdio.h>

#define RSX_CGBIN_PROFILE_VP		7003
#define RSX_CGBIN_PROFILE_FP		7004
#define RSX_CGBIN_REVISION			6

/* CGtype */
#define RSX_CG_HALF					1025	/* HALF2..4 follow, then HALF1x1..HALF4x4 */
#define RSX_CG_FLOAT				1045	/* FLOAT2..4 follow */
#define RSX_CG_FLOAT1x1				1049	/* FLOATRxC = FLOAT1x1 + (R-1)*4 + (C-1) */
#define RSX_CG_SAMPLER1D			1065
#define RSX_CG_SAMPLER2D			1066
#define RSX_CG_SAMPLER3D			1067
#define RSX_CG_SAMPLERRECT			1068
#define RSX_CG_SAMPLERCUBE			1069
#define RSX_CG_FIXED				1070
#define RSX_CG_FLOAT1				1091
#define RSX_CG_INT					1093
#define RSX_CG_BOOL					1114

/* CGresource */
#define RSX_CG_TEXUNIT0				2048
#define RSX_CG_ATTR0				2113
#define RSX_CG_B					2177	/* boolean constant registers, resIndex = register */
#define RSX_CG_C					2178	/* float constant registers, resIndex = register */
#define RSX_CG_FACE					2199
#define RSX_CG_HPOS					2243
#define RSX_CG_COL0					2245
#define RSX_CG_COL1					2246
#define RSX_CG_BCOL0				2247
#define RSX_CG_BCOL1				2248
#define RSX_CG_PSIZ					2309
#define RSX_CG_CLP0					2310
#define RSX_CG_WPOS					2373
#define RSX_CG_COLOR0				2757	/* fragment COLOR0..3 (in and out) */
#define RSX_CG_DEPTH0				2933
#define RSX_CG_FOGCOORD				3156
#define RSX_CG_TEXCOORD0			3220
#define RSX_CG_UNDEFINED			3256

/* CGenum */
#define RSX_CG_IN					4097
#define RSX_CG_OUT					4098
#define RSX_CG_VARYING				4101
#define RSX_CG_UNIFORM				4102
#define RSX_CG_CONSTANT				4103

#define RSX_CG_PARAMNO_GLOBAL		(-1)
#define RSX_CG_PARAMNO_CONSTANT		(-2)

typedef struct RsxCgParam {
	int type, res, var, resIndex;
	char *name, *semantic;		/* owned copies; semantic may be NULL */
	int hasDefault;
	float defaultValue[4];
	int direction, paramno, isReferenced, isShared;
	int *constOffsets;			/* fragment programs: byte offsets of the uniform's constant slots */
	int nconst, maxconst;
} RsxCgParam;

typedef struct RsxCgBinary {
	RsxCgParam *params;
	int nparams, maxparams;
} RsxCgBinary;

void RsxCgInit(RsxCgBinary *bin);
void RsxCgFree(RsxCgBinary *bin);

/* Appends a parameter; name and semantic are copied. Returns the new record. */
RsxCgParam *RsxCgAddParam(RsxCgBinary *bin, const char *name, const char *semantic, int type, int res,
						  int var, int resIndex, int direction, int paramno, int isReferenced);

/* Records that the uniform's value goes into the constant slot at this ucode byte offset. */
void RsxCgAddConstOffset(RsxCgParam *p, int offset);

/* Vertex program header (CgBinaryVertexProgram). */
typedef struct RsxCgVpHeader {
	unsigned int instructionCount, instructionSlot, registerCount;
	unsigned int attributeInputMask, attributeOutputMask, userClipMask;
} RsxCgVpHeader;

/* Writes a vertex program container. Returns 0 on a write error. */
int RsxCgWriteVertexProgram(FILE *out, const RsxCgBinary *bin, const RsxCgVpHeader *header,
							const unsigned int *ucode, int nwords);

/* Fragment program header (CgBinaryFragmentProgram). */
typedef struct RsxCgFpHeader {
	unsigned int instructionCount;		/* in 16-byte units, constant slots included */
	unsigned int attributeInputMask;
	unsigned int partialTexType;
	unsigned int texCoords;				/* high 16 bits: texcoords read; low 16 bits: 2D-only mask */
	unsigned int registerCount;			/* bits 8-15: registers; bit 0: output from H0 */
	unsigned int flags;					/* bit 16: pixel kill; bit 24: depth replace */
} RsxCgFpHeader;

/* Writes a fragment program container. Returns 0 on a write error. */
int RsxCgWriteFragmentProgram(FILE *out, const RsxCgBinary *bin, const RsxCgFpHeader *header,
							  const unsigned int *ucode, int nwords);

#endif /* RSX_CGBIN_H_ */
