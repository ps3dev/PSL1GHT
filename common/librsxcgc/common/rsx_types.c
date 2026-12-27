/*
 * rsx_types.c
 *
 * The half and fixed types of the RSX profiles (Cg 2.0). They are profile base types, so
 * expressions keep their precision: an operation on half values is a half-precision
 * instruction in a fragment program (MULH, NRMH) and a full-precision one in a vertex
 * program. Mixed operations take the more precise type: float > half > fixed; literals take
 * the type of the other operand.
 */

#include <stdio.h>

#include "slglobals.h"
#include "constfold.h"
#include "rsx_codegen.h"

Type *RsxHalfType, *RsxFixedType;

static int IsFloatLike(int base)
{
	return base == TYPE_BASE_FLOAT || base == TYPE_BASE_HALF || base == TYPE_BASE_FIXED ||
		   base == TYPE_BASE_CFLOAT;
}

static int Rank(int base)
{
	switch(base) {
	case TYPE_BASE_FLOAT: return 4;
	case TYPE_BASE_HALF: return 3;
	case TYPE_BASE_FIXED: return 2;
	default: return 0;
	}
}

/* Adds half, half1..half4 (fixed, fixed1..fixed4) as types of the profile. The matrix types are
   typedefs in the standard library. */
static Type *RegisterType(int base, const char *name)
{
	static const char *suffix[] = { "1", "2", "3", "4" };
	SourceLoc loc = { 0, 0 };
	char buf[32];
	Type *t, *v;
	int atom, i;

	t = NewType(base | TYPE_CATEGORY_SCALAR, 1);
	atom = LookUpAddString(atable, name);
	AddSymbol(&loc, NULL, atom, t, TYPEDEF_S);
	SetScalarTypeName(base, atom, t);
	for(i = 0; i < 4; i++) {
		v = NewPackedArrayType(t, i + 1, 0);
		snprintf(buf, sizeof(buf), "%s%s", name, suffix[i]);
		AddSymbol(&loc, NULL, LookUpAddString(atable, buf), v, TYPEDEF_S);
	}
	return t;
}

void RsxRegisterPrecisionTypes(void)
{
	RsxHalfType = RegisterType(TYPE_BASE_HALF, "half");
	RsxFixedType = RegisterType(TYPE_BASE_FIXED, "fixed");
	HAL_SetupHalfFixedTypes(TYPE_BASE_HALF, TYPE_BASE_FIXED);	/* constant folding rounds */
}

int RsxGetFloatSuffixBase(SourceLoc *loc, int suffix)
{
	switch(suffix) {
	case ' ': return TYPE_BASE_CFLOAT;
	case 'f': return TYPE_BASE_FLOAT;
	case 'h': return TYPE_BASE_HALF;
	case 'x': return TYPE_BASE_FIXED;
	default:
		SemanticError(loc, ERROR_C_UNSUPPORTED_FP_SUFFIX, suffix);
		return TYPE_BASE_UNDEFINED_TYPE;
	}
}

int RsxIsNumericBase(int base)
{
	switch(base) {
	case TYPE_BASE_CFLOAT: case TYPE_BASE_CINT: case TYPE_BASE_FLOAT: case TYPE_BASE_INT:
	case TYPE_BASE_HALF: case TYPE_BASE_FIXED:
		return 1;
	default:
		return 0;
	}
}

int RsxIsValidRuntimeBase(int base)
{
	return base == TYPE_BASE_FLOAT || base == TYPE_BASE_HALF || base == TYPE_BASE_FIXED;
}

int RsxIsValidScalarCast(int toBase, int fromBase, int Explicit)
{
	switch(toBase) {
	case TYPE_BASE_BOOLEAN: case TYPE_BASE_FLOAT: case TYPE_BASE_INT:
	case TYPE_BASE_HALF: case TYPE_BASE_FIXED:
		if(RsxIsNumericBase(fromBase))
			return 1;
		return fromBase == TYPE_BASE_BOOLEAN;	/* 0 or 1 */
	case TYPE_BASE_SAMPLER:
		return Cg->theHAL->IsTexobjBase(fromBase);
	default:
		return fromBase == TYPE_BASE_SAMPLER && Cg->theHAL->IsTexobjBase(toBase);
	}
}

int RsxGetBinOpBase(int lop, int lbase, int rbase, int llen, int rlen)
{
	switch(lop) {
	case VECTOR_V_OP: case MUL_OP: case DIV_OP: case MOD_OP: case ADD_OP: case SUB_OP:
	case SHL_OP: case SHR_OP: case LT_OP: case GT_OP: case LE_OP: case GE_OP: case EQ_OP:
	case NE_OP: case AND_OP: case XOR_OP: case OR_OP: case COND_OP:
		break;
	default:
		return TYPE_BASE_NO_TYPE;
	}
	if(lbase == rbase)
		return lbase;
	if(lbase == TYPE_BASE_SAMPLER || rbase == TYPE_BASE_SAMPLER)	/* overloads: a "sampler" is a 2D one first */
		return lbase == TYPE_BASE_SAMPLER2D ? lbase : rbase;
	if(Rank(lbase) || Rank(rbase))		/* float, half or fixed involved: the most precise */
		return Rank(lbase) >= Rank(rbase) ? lbase : rbase;
	if(lbase == TYPE_BASE_CFLOAT || rbase == TYPE_BASE_CFLOAT)
		return lbase == TYPE_BASE_INT || rbase == TYPE_BASE_INT ? TYPE_BASE_FLOAT : TYPE_BASE_CFLOAT;
	return TYPE_BASE_INT;
}

int RsxConvertConstant(const scalar_constant *fval, int fbase, int tbase, expr **fexpr)
{
	float f;

	if(IsFloatLike(fbase))
		f = fval->f;
	else if(fbase == TYPE_BASE_CINT || fbase == TYPE_BASE_INT)
		f = (float) fval->i;
	else
		return 0;
	if(IsFloatLike(tbase))
		*fexpr = (expr *) NewFConstNode(FCONST_OP, f, tbase);
	else if(tbase == TYPE_BASE_CINT || tbase == TYPE_BASE_INT)
		*fexpr = (expr *) NewIConstNode(ICONST_OP, (int) f, tbase);
	else
		return 0;
	return 1;
}

int RsxIsFloatBase(const Type *t)
{
	return IsTypeBase(t, TYPE_BASE_FLOAT) || IsTypeBase(t, TYPE_BASE_HALF) || IsTypeBase(t, TYPE_BASE_FIXED);
}

/* Installs the hooks above in a profile's HAL; RegisterNames must call RsxRegisterPrecisionTypes. */
void RsxSetPrecisionHooks(slHAL *fHAL)
{
	fHAL->GetFloatSuffixBase = RsxGetFloatSuffixBase;
	fHAL->IsNumericBase = RsxIsNumericBase;
	fHAL->IsValidRuntimeBase = RsxIsValidRuntimeBase;
	fHAL->IsValidScalarCast = RsxIsValidScalarCast;
	fHAL->GetBinOpBase = RsxGetBinOpBase;
	fHAL->ConvertConstant = RsxConvertConstant;
}
