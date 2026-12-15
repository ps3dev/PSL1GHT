/*
 * rsx_shader_program.h
 *
 * Layout of the rsxShaderProgram container (.vpo / .fpo) that rsx_cgbin.c writes, as C structs
 * for code that loads one. Every field is big-endian in the file: on the PPU the structs map the
 * file directly; a little-endian host must byte-swap each field when reading.
 *
 * The file, in order (offsets are bytes from the start of the file; an offset of 0 means none):
 *
 *   0x00  rsxShaderProgram
 *   0x20  rsxShaderParameter[parameterCount]
 *         per parameter, in table order: its semantic (NUL-terminated), its default value
 *         (4 floats, 16-byte aligned), its rsxShaderEmbeddedConstant (4-byte aligned), its name
 *         (NUL-terminated)
 *         rsxShaderVertexProgram or rsxShaderFragmentProgram (16-byte aligned)
 *         the microcode (16-byte aligned): 16 bytes per instruction; in a fragment program a
 *         literal constant fills the 16 bytes after the instruction that reads it
 *
 * The values of type, res, var and direction are the Cg runtime enumerants (CGtype, CGresource,
 * CGenum); rsx_cgbin.h names the ones the compiler writes.
 */

#ifndef RSX_SHADER_PROGRAM_H_
#define RSX_SHADER_PROGRAM_H_

#include <stdint.h>

typedef uint32_t rsxShaderOffset;	/* bytes from the start of the file; 0: none */

/* The container header, rsxShaderProgram, at offset 0 (32 bytes). */
typedef struct rsxShaderProgram {
	uint32_t profile;					/* 7003: vertex program, 7004: fragment program */
	uint32_t binaryFormatRevision;		/* 6 */
	uint32_t totalSize;					/* bytes, the whole file */
	uint32_t parameterCount;
	rsxShaderOffset parameterArray;		/* rsxShaderParameter[parameterCount] */
	rsxShaderOffset program;			/* rsxShaderVertexProgram or rsxShaderFragmentProgram */
	uint32_t ucodeSize;					/* bytes */
	rsxShaderOffset ucode;
} rsxShaderProgram;

/* One parameter of the program (48 bytes). */
typedef struct rsxShaderParameter {
	uint32_t type;						/* CGtype: CG_FLOAT4, CG_SAMPLER2D, ... */
	uint32_t res;						/* CGresource: CG_C, CG_TEXUNIT0, CG_ATTR0, CG_TEXCOORD0, ... */
	uint32_t var;						/* CGenum: CG_VARYING, CG_UNIFORM, CG_CONSTANT */
	int32_t resIndex;					/* vertex uniforms: the constant register; -1: none */
	rsxShaderOffset name;				/* NUL-terminated: "lightPos", "s.m[1]", ... */
	rsxShaderOffset defaultValue;		/* float[4] */
	rsxShaderOffset embeddedConst;		/* rsxShaderEmbeddedConstant: fragment uniforms */
	rsxShaderOffset semantic;			/* NUL-terminated; 0: none (declared without one) */
	uint32_t direction;					/* CGenum: CG_IN, CG_OUT */
	int32_t paramno;					/* parameter of main; -1: global, -2: constant */
	uint32_t isReferenced;				/* the program reads or writes it */
	uint32_t isShared;
} rsxShaderParameter;

/* Where a fragment program uniform's value goes: the microcode has no constant registers, so the
   runtime writes the value into each of these 16-byte slots of the microcode. */
typedef struct rsxShaderEmbeddedConstant {
	uint32_t ucodeCount;
	uint32_t ucodeOffset[];				/* ucodeCount byte offsets, from the start of the
										   microcode */
} rsxShaderEmbeddedConstant;

/* The vertex program header (24 bytes). */
typedef struct rsxShaderVertexProgram {
	uint32_t instructionCount;
	uint32_t instructionSlot;			/* first instruction slot to load the program at */
	uint32_t registerCount;				/* temporaries R0..R(n-1); at least 1 */
	uint32_t attributeInputMask;		/* bit n: input ATTRn read */
	uint32_t attributeOutputMask;		/* bits 0-3: COL0, COL1, BCOL0, BCOL1; 4: FOGC; 5: PSIZ;
										   6-11: clip distances 0-5; 12: TEXCOORD8;
										   13: TEXCOORD9; 14-21: TEXCOORD0-7 */
	uint32_t userClipMask;				/* 4 bits per clip plane n, from bit 4n: 2: enabled */
} rsxShaderVertexProgram;

/* The fragment program header (32 bytes). */
typedef struct rsxShaderFragmentProgram {
	uint32_t instructionCount;			/* 16-byte slots, embedded constants included */
	uint32_t attributeInputMask;		/* bits 0-3: COL0, COL1 and their back-face colours;
										   4: FOGC; 12-13: TEXCOORD8-9; 14-21: TEXCOORD0-7 */
	uint32_t partialTexType;
	uint16_t texCoordsInputMask;		/* bit n: TEXCOORDn read */
	uint16_t texCoords2D;				/* bit n: TEXCOORDn's .zw not read (2D) */
	uint16_t texCoordsCentroid;
	uint8_t registerCount;				/* full-precision temporaries R0..R(n-1) */
	uint8_t outputFromH0;				/* the colour is written in H0, not R0 */
	uint8_t depthReplace;				/* the program writes the depth */
	uint8_t pixelKill;					/* the program can discard the fragment */
	uint8_t reserved[10];				/* 0 */
} rsxShaderFragmentProgram;

#endif /* RSX_SHADER_PROGRAM_H_ */
