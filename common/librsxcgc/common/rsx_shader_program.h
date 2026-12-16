/*
 * rsx_shader_program.h
 *
 * Layout of the rsxShaderProgram container (.vpo / .fpo) that rsx_cgbin.c writes, as C structs
 * for code that loads one. Every field is big-endian in the file: on the PPU the structs map the
 * file directly; a little-endian host must byte-swap each field when reading.
 *
 * The file, in order (offsets are bytes from the start of the file; an offset of 0 means none):
 *
 *   0x00  rsxShaderProgram, with the vertex or fragment program's own header in it
 *   0x40  the microcode: 16 bytes per instruction; in a fragment program a literal constant fills
 *         the 16 bytes after the instruction that reads it
 *         rsxShaderParameter[parameterCount]
 *         rsxShaderConstant[constantCount] (vertex programs)
 *         the fragment program uniforms' microcode offsets (uint32_t each)
 *         the parameters' default values (float[4] each)
 *         the string table: NUL-terminated strings, the first of them empty
 */

#ifndef RSX_SHADER_PROGRAM_H_
#define RSX_SHADER_PROGRAM_H_

#include <stdint.h>

#define RSX_SHADER_MAGIC			0x52535853	/* "RSXS" */
#define RSX_SHADER_VERSION			1

/* rsxShaderProgram.profile */
#define RSX_SHADER_VERTEX			1
#define RSX_SHADER_FRAGMENT			2

/* rsxShaderParameter.type: the element type; rows and cols give the shape */
#define RSX_SHADER_TYPE_NONE		0			/* a struct or another type with no shape */
#define RSX_SHADER_TYPE_FLOAT		1			/* float, half and fixed */
#define RSX_SHADER_TYPE_INT			2
#define RSX_SHADER_TYPE_BOOL		3
#define RSX_SHADER_TYPE_SAMPLER1D	4
#define RSX_SHADER_TYPE_SAMPLER2D	5
#define RSX_SHADER_TYPE_SAMPLER3D	6
#define RSX_SHADER_TYPE_SAMPLERRECT	7
#define RSX_SHADER_TYPE_SAMPLERCUBE	8

/* rsxShaderParameter.res: where the parameter lives; resIndex numbers it within the kind */
#define RSX_SHADER_RES_NONE			0			/* the program doesn't use it */
#define RSX_SHADER_RES_CONST		1			/* vertex program constant register resIndex */
#define RSX_SHADER_RES_TEXUNIT		2			/* texture unit resIndex */
#define RSX_SHADER_RES_ATTR			3			/* vertex program input ATTRresIndex */
#define RSX_SHADER_RES_HPOS			4			/* vertex program output: the position */
#define RSX_SHADER_RES_COL			5			/* vertex program output COL0, COL1 */
#define RSX_SHADER_RES_BCOL			6			/* vertex program output BCOL0, BCOL1 */
#define RSX_SHADER_RES_FOG			7			/* vertex program output, fragment program input */
#define RSX_SHADER_RES_PSIZ			8			/* vertex program output: the point size */
#define RSX_SHADER_RES_CLP			9			/* vertex program output: clip distance 0-5 */
#define RSX_SHADER_RES_TEXCOORD		10			/* TEXCOORD0-9 */
#define RSX_SHADER_RES_WPOS			11			/* fragment program input: the window position */
#define RSX_SHADER_RES_FACE			12			/* fragment program input: the facing */
#define RSX_SHADER_RES_COLOR		13			/* fragment program input COLOR0-1, output COLOR0-3 */
#define RSX_SHADER_RES_DEPTH		14			/* fragment program output: the depth */

/* rsxShaderParameter.var */
#define RSX_SHADER_VARYING			1
#define RSX_SHADER_UNIFORM			2

/* rsxShaderParameter.flags */
#define RSX_SHADER_PARAM_OUTPUT		0x01		/* an output; otherwise an input */
#define RSX_SHADER_PARAM_REFERENCED	0x02		/* the program reads or writes it */

/* rsxShaderFragmentProgram.flags */
#define RSX_SHADER_FP_KILL			0x01		/* the program can discard the fragment */
#define RSX_SHADER_FP_DEPTH			0x02		/* the program writes the depth */
#define RSX_SHADER_FP_COLOR_H0		0x04		/* the colour is written in H0, not R0 */

typedef uint32_t rsxShaderOffset;		/* bytes from the start of the file; 0: none */

/* The vertex program's header (28 bytes). */
typedef struct rsxShaderVertexProgram {
	uint32_t inputMask;					/* bit n: input ATTRn read */
	uint32_t outputMask;				/* bits 0-3: COL0, COL1, BCOL0, BCOL1; 4: FOG; 5: PSIZ;
										   6-11: clip distances 0-5; 12: TEXCOORD8;
										   13: TEXCOORD9; 14-21: TEXCOORD0-7 */
	uint32_t userClipMask;				/* 4 bits per clip plane n, from bit 4n: 2: enabled */
	uint16_t instructionCount;
	uint16_t instructionSlot;			/* first instruction slot to load the program at */
	uint8_t registerCount;				/* temporaries R0..R(n-1); at least 1 */
	uint8_t reserved[11];				/* 0 */
} rsxShaderVertexProgram;

/* The fragment program's header (28 bytes). Its microcode has ucodeSize / 16 slots, embedded
   constants included. */
typedef struct rsxShaderFragmentProgram {
	uint32_t inputMask;					/* bits 0-3: COL0, COL1 and their back-face colours;
										   4: FOG; 12-13: TEXCOORD8-9; 14-21: TEXCOORD0-7 */
	uint16_t texCoordsInputMask;		/* bit n: TEXCOORDn read */
	uint16_t texCoords2D;				/* bit n: TEXCOORDn's .zw not read (2D) */
	uint16_t texCoordsCentroid;			/* bit n: TEXCOORDn sampled at the centroid */
	uint8_t registerCount;				/* full-precision temporaries R0..R(n-1) */
	uint8_t flags;						/* RSX_SHADER_FP_* */
	uint8_t reserved[16];				/* 0 */
} rsxShaderFragmentProgram;

/* The container header, at offset 0 (64 bytes). */
typedef struct rsxShaderProgram {
	uint32_t magic;						/* RSX_SHADER_MAGIC */
	uint16_t version;					/* RSX_SHADER_VERSION */
	uint16_t profile;					/* RSX_SHADER_VERTEX or RSX_SHADER_FRAGMENT */
	uint32_t size;						/* bytes, the whole file */
	rsxShaderOffset ucode;				/* 16-byte aligned */
	uint32_t ucodeSize;					/* bytes */
	rsxShaderOffset parameters;			/* rsxShaderParameter[parameterCount] */
	uint16_t parameterCount;
	uint16_t constantCount;
	rsxShaderOffset constants;			/* rsxShaderConstant[constantCount] */
	rsxShaderOffset strings;			/* the string table */
	union {
		rsxShaderVertexProgram vertex;
		rsxShaderFragmentProgram fragment;
	} program;
} rsxShaderProgram;

/* One parameter of the program (28 bytes). A matrix is followed by one entry per row, named
   "m[0]", "m[1]", ...; an array has one entry per element. */
typedef struct rsxShaderParameter {
	uint32_t name;						/* in the string table: "lightPos", "s.m[1]", ... */
	uint32_t semantic;					/* in the string table; 0 (""): declared without one */
	rsxShaderOffset defaultValue;		/* float[4] */
	rsxShaderOffset ucodeOffsets;		/* fragment program uniforms: uint32_t[ucodeOffsetCount] */
	uint16_t ucodeOffsetCount;
	uint16_t resIndex;					/* register, unit or number within res */
	uint8_t type;						/* RSX_SHADER_TYPE_* */
	uint8_t rows;						/* a matrix's rows; 0: a scalar or vector */
	uint8_t cols;						/* components, or a matrix's columns; 0: no shape */
	uint8_t res;						/* RSX_SHADER_RES_* */
	uint8_t var;						/* RSX_SHADER_VARYING or RSX_SHADER_UNIFORM */
	uint8_t flags;						/* RSX_SHADER_PARAM_* */
	int16_t paramno;					/* parameter of main; -1: global or main's result */
} rsxShaderParameter;

/* A literal constant a vertex program reads from a constant register; the runtime loads it with
   the program (20 bytes). A fragment program keeps its literals in the microcode. */
typedef struct rsxShaderConstant {
	uint32_t index;						/* the constant register */
	float value[4];
} rsxShaderConstant;

#endif /* RSX_SHADER_PROGRAM_H_ */
