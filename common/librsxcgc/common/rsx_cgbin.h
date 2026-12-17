/*
 * rsx_cgbin.h
 *
 * Writer for the rsxShaderProgram container that the PS3 runtime loads (.vpo / .fpo); its layout
 * is rsx_shader_program.h. All words are big-endian.
 *
 * The code generator describes parameters with the codes below, the enumerants of the public Cg
 * runtime API (CGtype, CGresource, CGenum); the writer turns them into the container's own.
 */

#ifndef RSX_CGBIN_H_
#define RSX_CGBIN_H_

#include <stdio.h>

/* CGtype */
#define RSX_CG_FLOAT				1045	/* FLOAT2..4 follow */
#define RSX_CG_FLOAT1x1				1049	/* FLOATRxC = FLOAT1x1 + (R-1)*4 + (C-1) */
#define RSX_CG_SAMPLER1D			1065
#define RSX_CG_SAMPLER2D			1066
#define RSX_CG_SAMPLER3D			1067
#define RSX_CG_SAMPLERRECT			1068
#define RSX_CG_SAMPLERCUBE			1069
#define RSX_CG_FLOAT1				1091
#define RSX_CG_INT					1093	/* INT1..4 follow */
#define RSX_CG_BOOL					1114	/* BOOL1..4 follow */

/* CGresource */
#define RSX_CG_TEXUNIT0				2048
#define RSX_CG_ATTR0				2113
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
	int direction, paramno, isReferenced;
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

/* Vertex program header (rsxShaderVertexProgram). */
typedef struct RsxCgVpHeader {
	unsigned int instructionCount, instructionSlot, registerCount;
	unsigned int attributeInputMask, attributeOutputMask, userClipMask;
} RsxCgVpHeader;

/* Writes a vertex program container. Returns 0 on a write error. */
int RsxCgWriteVertexProgram(FILE *out, const RsxCgBinary *bin, const RsxCgVpHeader *header,
							const unsigned int *ucode, int nwords);

/* Fragment program header (rsxShaderFragmentProgram). */
typedef struct RsxCgFpHeader {
	unsigned int attributeInputMask;
	unsigned int texCoordsInputMask, texCoords2D, texCoordsCentroid;
	unsigned int registerCount;
	unsigned int flags;					/* RSX_SHADER_FP_* */
} RsxCgFpHeader;

/* Writes a fragment program container. Returns 0 on a write error. */
int RsxCgWriteFragmentProgram(FILE *out, const RsxCgBinary *bin, const RsxCgFpHeader *header,
							  const unsigned int *ucode, int nwords);

#endif /* RSX_CGBIN_H_ */
