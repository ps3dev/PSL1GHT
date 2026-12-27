/*
 * rsx_codegen.h
 *
 * Interface between the RSX profiles (rsx_vp_hal.c, rsx_fp_hal.c) and their shared code
 * generator (rsx_codegen.c).
 */

#ifndef RSX_CODEGEN_H_
#define RSX_CODEGEN_H_

#include "slglobals.h"

#define RSX_VENDOR_STRING			"PSL1GHT"
#define RSX_VERSION_STRING			"1.0.0"

/*
 * Sampler types. rsx_vp has sampler2D only, rsx_fp all of them.
 */
#define TYPE_BASE_SAMPLER2D			TYPE_BASE_FIRST_USER
#define TYPE_BASE_SAMPLER1D			(TYPE_BASE_FIRST_USER + 1)
#define TYPE_BASE_SAMPLER3D			(TYPE_BASE_FIRST_USER + 2)
#define TYPE_BASE_SAMPLERCUBE		(TYPE_BASE_FIRST_USER + 3)
#define TYPE_BASE_SAMPLERRECT		(TYPE_BASE_FIRST_USER + 4)
#define TYPE_BASE_SAMPLER			(TYPE_BASE_FIRST_USER + 7)	/* "sampler": of the kind its lookups are */

/*
 * half and fixed (rsx_types.c): arithmetic types of both profiles.
 */
#define TYPE_BASE_HALF				(TYPE_BASE_FIRST_USER + 5)
#define TYPE_BASE_FIXED				(TYPE_BASE_FIRST_USER + 6)

extern Type *RsxHalfType, *RsxFixedType;
void RsxRegisterPrecisionTypes(void);
void RsxSetPrecisionHooks(slHAL *fHAL);
int RsxIsFloatBase(const Type *t);		/* float, half or fixed */
int RsxIsValidScalarCast(int toBase, int fromBase, int Explicit);

/*
 * Functions declared "__internal" in stdlib.cg for the RSX profiles. The profile gives each one
 * this index in CheckInternalFunction; the code generator maps it to instructions.
 * Group 0 is avoided: compile.c reserves group 0, index 0x444 for debug().
 */
#define RSX_BUILTIN_GROUP	1

enum RsxBuiltin {
	RSX_BI_NONE = 0,
	RSX_BI_DOT,			/* DP3 / DP4; float2: MUL+MAD (vp), DP2 (fp) */
	RSX_BI_RSQRT,		/* RSQ */
	RSX_BI_SQRT,		/* RSQ + RCP */
	RSX_BI_SIN,			/* SIN */
	RSX_BI_COS,			/* COS */
	RSX_BI_EXP2,		/* EX2 */
	RSX_BI_LOG2,		/* LG2 */
	RSX_BI_POW,			/* LG2, MUL, EX2 */
	RSX_BI_MAX,			/* MAX */
	RSX_BI_MIN,			/* MIN */
	RSX_BI_ABS,			/* MOV |x| */
	RSX_BI_FLOOR,		/* FLR */
	RSX_BI_FRAC,		/* FRC */
	RSX_BI_SATURATE,	/* MOV_SAT */
	RSX_BI_SIGN,		/* SSG (vp); SGT, SLT, ADD (fp) */
	RSX_BI_LIT,			/* LIT */
	RSX_BI_TEX,			/* tex1D/2D/3D/CUBE/RECT: TEX (vp: TXL with level 0) */
	RSX_BI_TEXLOD,		/* TXL: level of detail from the coordinate's w */
	RSX_BI_TEXBIAS,		/* TXB: bias from w (vp: same as TXL) */
	RSX_BI_TEXPROJ,		/* TXP: coordinate divided by its last element (fp) */
	RSX_BI_DDX,			/* DDX (fp) */
	RSX_BI_DDY,			/* DDY (fp) */
	RSX_BI_NORMALIZE,	/* NRMH: normalize(half3) (fp) */
	RSX_BI_PACK_2HALF,	/* PK2: two halves in one float (fp) */
	RSX_BI_PACK_2USHORT,	/* PK16: two 16-bit unsigned fractions (fp) */
	RSX_BI_PACK_4BYTE,	/* PK4: four signed 8-bit fractions (fp) */
	RSX_BI_PACK_4UBYTE,	/* PKB: four unsigned 8-bit fractions (fp) */
	RSX_BI_PACK_4UBYTEGAMMA,	/* PKG: the same, xyz gamma encoded (fp) */
	RSX_BI_UNPACK_2HALF,	/* UP2 (fp) */
	RSX_BI_UNPACK_2USHORT,	/* UP16 (fp) */
	RSX_BI_UNPACK_4BYTE,	/* UP4 (fp) */
	RSX_BI_UNPACK_4UBYTE,	/* UPB (fp) */
	RSX_BI_UNPACK_4UBYTEGAMMA,	/* UPG (fp) */
	RSX_BI_LAST
};

int RsxBuiltinIndex(const char *name);
int RsxFixedRegister(Symbol *fSymb, const char *prefix);
int RsxBindFixed(SourceLoc *loc, Symbol *fSymb, int fixed, int count, unsigned char *used, int max);

/* Generate the program's instructions and write bindings and code to Cg->options.outfd. */
int RsxVpGenerateCode(SourceLoc *loc, Scope *fScope, Symbol *program, int firstFreeConstReg);
int RsxFpGenerateCode(SourceLoc *loc, Scope *fScope, Symbol *program, int firstFreeConstReg);

/* Gives back the memory of a code generation that ended in the middle (out of memory), and sets
   what it left as at the start. */
void RsxCodegenReset(void);

#endif /* RSX_CODEGEN_H_ */
