/*
 * rsx_vp_hal.c
 *
 *  Created on: Jan 23, 2013
 *      Author: mike
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "slglobals.h"
#include "memory.h"
#include "rsx_vp_hal.h"
#include "rsx_codegen.h"

#define NUMELS(x) (sizeof(x) / sizeof((x)[0]))

// Semantics:
enum { AP2V_GROUP = 0, V2FR_GROUP = 1, };

static int samplers = 0;
static int const_reg = 0;
static unsigned char unitUsed[RSX_VP_MAX_TEXUNITS];
static unsigned char constUsed[RSX_VP_MAX_CONSTANTS];
static int reserved = 0;		/* the registers uniforms' semantics name are taken */

static int constReg_Atom = 0;

/* sampler types of this profile (sampler3D has no lookup in a vertex program, as in the
   reference compiler) */
static const struct { const char *name; int base; } samplerTypes[] = {
	{ "sampler1D", TYPE_BASE_SAMPLER1D }, { "sampler2D", TYPE_BASE_SAMPLER2D },
	{ "sampler3D", TYPE_BASE_SAMPLER3D }, { "samplerCUBE", TYPE_BASE_SAMPLERCUBE },
	{ "samplerRECT", TYPE_BASE_SAMPLERRECT }, { "sampler", TYPE_BASE_SAMPLER },
};

static ConnectorRegisters inputCRegs_rsx_vp[] = {
	{ "OPOS", 0, TYPE_BASE_FLOAT, REG_AP2V_POSITION, 4, REG_RESERVED | REG_INPUT },
	{ "WGHT", 0, TYPE_BASE_FLOAT, REG_AP2V_BLENDWEIGHT, 4, REG_RESERVED | REG_INPUT },
	{ "NRML", 0, TYPE_BASE_FLOAT, REG_AP2V_NORMAL, 4, REG_RESERVED | REG_INPUT },
	{ "COL0", 0, TYPE_BASE_FLOAT, REG_AP2V_COL0, 4, REG_RESERVED | REG_INPUT },
	{ "COL1", 0, TYPE_BASE_FLOAT, REG_AP2V_COL1, 4, REG_RESERVED | REG_INPUT },
	{ "FOGC", 0, TYPE_BASE_FLOAT, REG_AP2V_FOGCOORD, 4, REG_RESERVED | REG_INPUT },
	{ "PSIZ", 0, TYPE_BASE_FLOAT, REG_AP2V_PSIZE, 4, REG_RESERVED | REG_INPUT },
	{ "BIDX", 0, TYPE_BASE_FLOAT, REG_AP2V_BLENDINDICES, 4, REG_RESERVED | REG_INPUT },
	{ "TEX0", 0, TYPE_BASE_FLOAT, REG_AP2V_TEXCOORD0, 4, REG_ALLOC | REG_INPUT },
	{ "TEX1", 0, TYPE_BASE_FLOAT, REG_AP2V_TEXCOORD1, 4, REG_ALLOC | REG_INPUT },
	{ "TEX2", 0, TYPE_BASE_FLOAT, REG_AP2V_TEXCOORD2, 4, REG_ALLOC | REG_INPUT },
	{ "TEX3", 0, TYPE_BASE_FLOAT, REG_AP2V_TEXCOORD3, 4, REG_ALLOC | REG_INPUT },
	{ "TEX4", 0, TYPE_BASE_FLOAT, REG_AP2V_TEXCOORD4, 4, REG_ALLOC | REG_INPUT },
	{ "TEX5", 0, TYPE_BASE_FLOAT, REG_AP2V_TEXCOORD5, 4, REG_ALLOC | REG_INPUT },
	{ "TEX6", 0, TYPE_BASE_FLOAT, REG_AP2V_TEXCOORD6, 4, REG_ALLOC | REG_INPUT },
	{ "TEX7", 0, TYPE_BASE_FLOAT, REG_AP2V_TEXCOORD7, 4, REG_ALLOC | REG_INPUT },
};

static ConnectorRegisters outputCRegs_rsx_vp[] = {
	{ "HPOS", 0, TYPE_BASE_FLOAT, REG_V2FR_HPOS, 4, REG_RESERVED | REG_OUTPUT | REG_WRITE_REQUIRED},
	{ "COL0", 0, TYPE_BASE_FLOAT, REG_V2FR_COL0, 4, REG_RESERVED | REG_OUTPUT },
	{ "COL1", 0, TYPE_BASE_FLOAT, REG_V2FR_COL1, 4, REG_RESERVED | REG_OUTPUT },
	{ "BFC0", 0, TYPE_BASE_FLOAT, REG_V2FR_BFC0, 4, REG_RESERVED | REG_OUTPUT },
	{ "BFC1", 0, TYPE_BASE_FLOAT, REG_V2FR_BFC1, 4, REG_RESERVED | REG_OUTPUT },
	{ "FOGC", 0, TYPE_BASE_FLOAT, REG_V2FR_FOGC, 1, REG_RESERVED | REG_OUTPUT },
	{ "PSIZ", 0, TYPE_BASE_FLOAT, REG_V2FR_PSIZ, 1, REG_RESERVED | REG_OUTPUT },
	{ "TEX0", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX0, 4, REG_ALLOC | REG_OUTPUT },
	{ "TEX1", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX1, 4, REG_ALLOC | REG_OUTPUT },
	{ "TEX2", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX2, 4, REG_ALLOC | REG_OUTPUT },
	{ "TEX3", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX3, 4, REG_ALLOC | REG_OUTPUT },
	{ "TEX4", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX4, 4, REG_ALLOC | REG_OUTPUT },
	{ "TEX5", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX5, 4, REG_ALLOC | REG_OUTPUT },
	{ "TEX6", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX6, 4, REG_ALLOC | REG_OUTPUT },
	{ "TEX7", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX7, 4, REG_ALLOC | REG_OUTPUT },
	{ "TEX8", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX8, 4, REG_ALLOC | REG_OUTPUT },
	{ "TEX9", 0, TYPE_BASE_FLOAT, REG_V2FR_TEX9, 4, REG_ALLOC | REG_OUTPUT },
	{ "CLP0", 0, TYPE_BASE_FLOAT, REG_V2FR_CLP0, 1, REG_RESERVED | REG_OUTPUT },
	{ "CLP1", 0, TYPE_BASE_FLOAT, REG_V2FR_CLP1, 1, REG_RESERVED | REG_OUTPUT },
	{ "CLP2", 0, TYPE_BASE_FLOAT, REG_V2FR_CLP2, 1, REG_RESERVED | REG_OUTPUT },
	{ "CLP3", 0, TYPE_BASE_FLOAT, REG_V2FR_CLP3, 1, REG_RESERVED | REG_OUTPUT },
	{ "CLP4", 0, TYPE_BASE_FLOAT, REG_V2FR_CLP4, 1, REG_RESERVED | REG_OUTPUT },
	{ "CLP5", 0, TYPE_BASE_FLOAT, REG_V2FR_CLP5, 1, REG_RESERVED | REG_OUTPUT },
};

/*
 * Every entry has numregs > 0, so a semantic is matched on its name with any numeric suffix
 * stripped ("COLOR1" -> "COLOR", index 1; "COLOR" -> index 0). size is the largest vector that
 * may be bound: 1 for the scalar outputs.
 */
static SemanticsDescriptor semantics_rsx_vp[] = {
	// input semantics: v[0..15]
	{ "POSITION", TYPE_BASE_FLOAT, 4, REG_AP2V_POSITION, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "BLENDWEIGHT", TYPE_BASE_FLOAT, 4, REG_AP2V_BLENDWEIGHT, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "NORMAL", TYPE_BASE_FLOAT, 4, REG_AP2V_NORMAL, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "COLOR", TYPE_BASE_FLOAT, 4, REG_AP2V_COL0, 2, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "DIFFUSE", TYPE_BASE_FLOAT, 4, REG_AP2V_COL0, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "SPECULAR", TYPE_BASE_FLOAT, 4, REG_AP2V_COL1, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "FOGCOORD", TYPE_BASE_FLOAT, 4, REG_AP2V_FOGCOORD, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "FOG", TYPE_BASE_FLOAT, 4, REG_AP2V_FOGCOORD, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "PSIZE", TYPE_BASE_FLOAT, 4, REG_AP2V_PSIZE, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "BLENDINDICES", TYPE_BASE_FLOAT, 4, REG_AP2V_BLENDINDICES, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "TEXCOORD", TYPE_BASE_FLOAT, 4, REG_AP2V_TEXCOORD0, 8, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "TANGENT", TYPE_BASE_FLOAT, 4, REG_AP2V_TEXCOORD6, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "BINORMAL", TYPE_BASE_FLOAT, 4, REG_AP2V_TEXCOORD7, 1, AP2V_GROUP, SEM_IN | SEM_VARYING },
	{ "ATTR", TYPE_BASE_FLOAT, 4, REG_AP2V_POSITION, RSX_VP_NUM_INPUTS, AP2V_GROUP, SEM_IN | SEM_VARYING },

	// output semantics: o[0..15], clip distances packed into FOGC/PSIZ, TEXCOORD9 in all of PSIZ
	{ "POSITION", TYPE_BASE_FLOAT, 4, REG_V2FR_HPOS, 1, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "HPOS", TYPE_BASE_FLOAT, 4, REG_V2FR_HPOS, 1, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "COLOR", TYPE_BASE_FLOAT, 4, REG_V2FR_COL0, 2, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "COL", TYPE_BASE_FLOAT, 4, REG_V2FR_COL0, 2, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "BCOL", TYPE_BASE_FLOAT, 4, REG_V2FR_BFC0, 2, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "FOG", TYPE_BASE_FLOAT, 1, REG_V2FR_FOGC, 1, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "FOGC", TYPE_BASE_FLOAT, 1, REG_V2FR_FOGC, 1, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "PSIZE", TYPE_BASE_FLOAT, 1, REG_V2FR_PSIZ, 1, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "PSIZ", TYPE_BASE_FLOAT, 1, REG_V2FR_PSIZ, 1, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "TEXCOORD", TYPE_BASE_FLOAT, 4, REG_V2FR_TEX0, 10, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "TEX", TYPE_BASE_FLOAT, 4, REG_V2FR_TEX0, 10, V2FR_GROUP, SEM_OUT | SEM_VARYING },
	{ "CLP", TYPE_BASE_FLOAT, 1, REG_V2FR_CLP0, 6, V2FR_GROUP, SEM_OUT | SEM_VARYING },
};

static ConnectorDescriptor connectors_rsx_vp[] = {
	{ CID_RSX_VP_IN_NAME, 0, CID_RSX_VP_IN_ID, CONNECTOR_IS_INPUT, NUMELS(inputCRegs_rsx_vp), inputCRegs_rsx_vp },
	{ CID_RSX_VP_OUT_NAME, 0, CID_RSX_VP_OUT_ID, CONNECTOR_IS_OUTPUT, NUMELS(outputCRegs_rsx_vp), outputCRegs_rsx_vp }
};

static int InitHAL_rsx_vp(slHAL *fHAL);
static int FreeHAL_rsx_vp(slHAL *fHAL);
static int IsTexobjBase_rsx_vp(int fBase);
static int GetCapBits_rsx_vp(int bitNumber);
static int RegisterNames_rsx_vp(slHAL *fHAL);
static int PrintCodeHeader_rsx_vp(FILE *out);
static int GetConnectorID_rsx_vp(int name);
static int GetConnectorAtom_rsx_vp(int name);
static int IsTexobjBase_rsx_vp(int fBase);
static int GetConnectorUses_rsx_vp(int cid, int pid);
static int CheckInternalFunction_rsx_vp(Symbol *fSymb, int *group);
static int GenerateCode_rsx_vp(SourceLoc *loc, Scope *fScope, Symbol *program);
static int BindUniformUnbound_rsx_vp(SourceLoc *loc, Symbol *fSymb, Binding *fBind);
static int GetConnectorRegister_rsx_vp(int cid, int ByIndex, int ratom, Binding *fBind);
static int ProfileRank_rsx_vp(const char *name);
static int BindVaryingSemantic_rsx_vp(SourceLoc *loc, Symbol *fSymb, int semantic, Binding *fBind, int IsOutVal);
static int DefaultVaryingSemantic_rsx_vp(SourceLoc *loc, Symbol *fSymb, int IsOutVal, Symbol **bound,
										 const int *boundOut, int nbound);
static int CheckDefinition_rsx_vp(SourceLoc *lock, int name, const Type *fType);


int RegisterProfile_rsx_vp(void)
{
	RegisterProfile(InitHAL_rsx_vp, PROFILE_RSX_VP_NAME, PROFILE_RSX_VP_ID);
	return 1;
}

static int InitHAL_rsx_vp(slHAL *fHAL)
{
	fHAL->InitHAL = InitHAL_rsx_vp;
	fHAL->FreeHAL = FreeHAL_rsx_vp;
	fHAL->GetCapsBit = GetCapBits_rsx_vp;
	fHAL->IsTexobjBase = IsTexobjBase_rsx_vp;
	fHAL->GenerateCode = GenerateCode_rsx_vp;
	fHAL->RegisterNames = RegisterNames_rsx_vp;
	fHAL->GetConnectorID = GetConnectorID_rsx_vp;
	fHAL->PrintCodeHeader = PrintCodeHeader_rsx_vp;
	fHAL->GetConnectorAtom = GetConnectorAtom_rsx_vp;
	fHAL->GetConnectorUses = GetConnectorUses_rsx_vp;
	fHAL->BindUniformUnbound = BindUniformUnbound_rsx_vp;
	fHAL->BindVaryingSemantic = BindVaryingSemantic_rsx_vp;
	fHAL->DefaultVaryingSemantic = DefaultVaryingSemantic_rsx_vp;
	fHAL->GetConnectorRegister = GetConnectorRegister_rsx_vp;
	fHAL->ProfileRank = ProfileRank_rsx_vp;
	fHAL->CheckInternalFunction = CheckInternalFunction_rsx_vp;
	RsxSetPrecisionHooks(fHAL);
	fHAL->CheckDefinition = CheckDefinition_rsx_vp;

    /* Initialize data. */
    fHAL->vendor = RSX_VENDOR_STRING;
    fHAL->version = RSX_VERSION_STRING;

    fHAL->semantics = semantics_rsx_vp;
    fHAL->numSemantics = NUMELS(semantics_rsx_vp);

    fHAL->incid = CID_RSX_VP_IN_ID;
    fHAL->inputCRegs = inputCRegs_rsx_vp;
    fHAL->numInputCRegs = NUMELS(inputCRegs_rsx_vp);

    fHAL->outcid = CID_RSX_VP_OUT_ID;
    fHAL->outputCRegs = outputCRegs_rsx_vp;
    fHAL->numOutputCRegs = NUMELS(outputCRegs_rsx_vp);

    samplers = 0;
    const_reg = 0;
    reserved = 0;
    memset(unitUsed, 0, sizeof(unitUsed));
    memset(constUsed, 0, sizeof(constUsed));

    return 1;
}

static int FreeHAL_rsx_vp(slHAL *fHAL)
{
	return 1;
}

static int RegisterNames_rsx_vp(slHAL *fHAL)
{
	int i,j;
    SourceLoc dummyLoc = { 0, 0 };

	for(i=0;i < NUMELS(connectors_rsx_vp);i++) {
		ConnectorDescriptor *conn = &connectors_rsx_vp[i];
		conn->name = AddAtom(atable, conn->sname);
		for(j=0;j < conn->numregs;j++)
			conn->registers[j].name = AddAtom(atable, conn->registers[j].sname);
	}

	constReg_Atom = LookUpAddString(atable, "c");

	for(i = 0; i < NUMELS(samplerTypes); i++) {
		int atom = LookUpAddString(atable, samplerTypes[i].name);
		Type *t = NewType(samplerTypes[i].base | TYPE_CATEGORY_SCALAR, 1);

		char alias[32];

		AddSymbol(&dummyLoc, NULL, atom, t, TYPEDEF_S);
		SetScalarTypeName(samplerTypes[i].base, atom, t);
		if(!samplerTypes[i].name[7])
			continue;
		snprintf(alias, sizeof(alias), "texobj%s", samplerTypes[i].name + 7);	/* the older names: texobj2D */
		AddSymbol(&dummyLoc, NULL, LookUpAddString(atable, alias), t, TYPEDEF_S);
	}
	RsxRegisterPrecisionTypes();

	return 1;
}

/* "vp40 float f(...)": the names the reference compiler takes as this profile's, and our own. */
static int ProfileRank_rsx_vp(const char *name)
{
	return !strcmp(name, "rsx_vp") || !strcmp(name, "sce_vp_rsx") ? 2 : !strcmp(name, "vp40") ? 1 : 0;
}

static int GetConnectorID_rsx_vp(int name)
{
	int i;

	for(i=0;i < NUMELS(connectors_rsx_vp);i++) {
		if(name == connectors_rsx_vp[i].name)
			return connectors_rsx_vp[i].cid;
	}

	return 0;
}

static int GetConnectorAtom_rsx_vp(int name)
{
	const ConnectorDescriptor *conn = LookupConnectorHAL(connectors_rsx_vp, name, NUMELS(connectors_rsx_vp));
	return conn ? conn->name : 0;
}

static int GetConnectorUses_rsx_vp(int cid, int pid)
{
	const ConnectorDescriptor *conn = LookupConnectorHAL(connectors_rsx_vp, cid, NUMELS(connectors_rsx_vp));
	return conn ? conn->properties : 0;
}

static int GetConnectorRegister_rsx_vp(int cid, int ByIndex, int ratom, Binding *fBind)
{
    int i;
    ConnectorDescriptor *conn;
    ConnectorRegisters *regs;

    conn = LookupConnectorHAL(connectors_rsx_vp, cid, NUMELS(connectors_rsx_vp));
    if (! conn)
        return 0;

    regs = conn->registers;
    if (! regs)
        return 0;

    for (i = 0; i < conn->numregs; i++) {
        if (ratom == regs[i].name) {
            SetSymbolConnectorBindingHAL(fBind, &regs[i]);
            return 1;
        }
    }

    return 0;
}

static int IsTexobjBase_rsx_vp(int fBase)
{
	int i;

	for(i = 0; i < NUMELS(samplerTypes); i++) {
		if(fBase == samplerTypes[i].base)
			return 1;
	}
	return 0;
}

static int GetCapBits_rsx_vp(int bitNumber)
{
    switch (bitNumber) {
    case CAPS_INLINE_ALL_FUNCTIONS:	// no subroutine calls until branches are supported
    case CAPS_LATE_BINDINGS:
    case CAPS_INDEXED_ARRAYS:
    case CAPS_UNROLL_LOOPS:
    case CAPS_BRANCH_NESTED_IFS:
    case CAPS_BRANCH_SELECTS:	// flattened, each select would also have to test the if's condition
        return 1;
    // CAPS_DONT_FLATTEN_IF_STATEMENTS is left off: if statements become conditional writes
    // until the code generator supports branches.
    default:
        return 0;
    }
}

static int CheckInternalFunction_rsx_vp(Symbol *fSymb, int *group)
{
	*group = RSX_BUILTIN_GROUP;
	return RsxBuiltinIndex(GetAtomString(atable, fSymb->name));
}

int RsxVpGetUsedConstRegs(void)
{
	return const_reg;
}

/*
 * IsConstantBase() - Can a value of this base type live in a float4 constant register?
 * The VPE has no integer registers, so ints and bools are stored as floats (0 is false). Uniform bools
 * use a float constant too, not the static branch bits b0-b31: a condition then reads them like any
 * other value.
 */
static int IsConstantBase(const Type *fType)
{
	return RsxIsFloatBase(fType) || IsTypeBase(fType, TYPE_BASE_INT) ||
		   IsTypeBase(fType, TYPE_BASE_BOOLEAN);
}

/*
 * GetConstantRegisters() - Number of float4 constant registers needed for a uniform of this type,
 * and the number of components used in each. Matrices take one register per row, arrays one
 * slot per element. Returns 0 if the type cannot be placed in constant registers.
 */
static int GetConstantRegisters(const Type *fType, int *size)
{
	int len, len2, count;

	if(IsScalar(fType)) {
		*size = 1;
		return IsConstantBase(fType) ? 1 : 0;
	} else if(IsVector(fType, &len)) {
		*size = len;
		return IsConstantBase(fType->arr.eltype) ? 1 : 0;
	} else if(IsMatrix(fType, &len, &len2)) {
		*size = len;
		return IsConstantBase(fType->arr.eltype->arr.eltype) ? len2 : 0;
	} else if(IsArray(fType)) {
		count = GetConstantRegisters(fType->arr.eltype, size);
		return count * fType->arr.numels;
	}
	return 0;
}

/* Takes the texture units and constant registers uniforms' semantics name (TEXUNIT1, C10, ":
   register(c10)"), before any other uniform is given the first free ones. */
static void ReserveFixed(SymbolList *l)
{
	int r, size, count;

	for(; l; l = l->next) {
		if(!l->symb)
			continue;
		if(IsScalar(l->symb->type) && IsTexobjBase_rsx_vp(GetBase(l->symb->type))) {
			if((r = RsxFixedRegister(l->symb, "TEXUNIT")) >= 0)
				RsxBindFixed(&l->symb->loc, l->symb, r, 1, unitUsed, RSX_VP_MAX_TEXUNITS);
		} else if((r = RsxFixedRegister(l->symb, "C")) >= 0 && (count = GetConstantRegisters(l->symb->type, &size)) > 0) {
			if(RsxBindFixed(&l->symb->loc, l->symb, r, count, constUsed, RSX_VP_MAX_CONSTANTS) >= 0 && r + count > const_reg)
				const_reg = r + count;
		}
	}
}

static int BindUniformUnbound_rsx_vp(SourceLoc *loc, Symbol *fSymb, Binding *fBind)
{
	int size, count, r;
	Type *lType = fSymb->type;
	const char *pname = GetAtomString(atable, fSymb->name);

	if(!reserved) {
		ReserveFixed(Cg->theHAL->uniformParam);
		ReserveFixed(Cg->theHAL->uniformGlobal);
		reserved = 1;
	}
	if(IsScalar(lType) && IsTexobjBase_rsx_vp(GetBase(lType))) {
		/* none left: unbound (-1), as the reference compiler leaves samplers the program does not
		   use; the code generator gives one it uses the unit of one it does not (RsxSamplerUnits) */
		fBind->texunit.kind = BK_TEXUNIT;
		fBind->texunit.unitno = RsxFixedRegister(fSymb, "TEXUNIT");
		if(fBind->texunit.unitno < 0)
			fBind->texunit.unitno = samplers < RSX_VP_MAX_TEXUNITS ? RsxBindFixed(loc, fSymb, -1, 1, unitUsed, RSX_VP_MAX_TEXUNITS) : -1;
		if(fBind->texunit.unitno >= 0)
			samplers++;
	} else if((lType->properties & TYPE_CATEGORY_MASK) == TYPE_CATEGORY_STRUCT) {
		SemanticError(loc, ERROR_S_STRUCT_PARAM_NOT_YET, pname);
		return 0;
	} else {
		count = GetConstantRegisters(lType, &size);
		if(count <= 0) {
			SemanticError(loc, ERROR_S_RSX_VP_UNIFORM_TYPE, pname);
			return 0;
		}
		if((r = RsxFixedRegister(fSymb, "C")) < 0 &&
		   (r = RsxBindFixed(loc, fSymb, -1, count, constUsed, RSX_VP_MAX_CONSTANTS)) < 0) {
			SemanticError(loc, ERROR_SDD_RSX_VP_CONSTANTS_EXHAUSTED, pname, count,
						  RSX_VP_MAX_CONSTANTS - const_reg);
			return 0;
		}
		fBind->reg.kind = BK_REGARRAY;
		fBind->reg.regno = r;
		fBind->reg.size = size;
		fBind->reg.count = count;
		fBind->reg.rname = constReg_Atom;
		if(r + count > const_reg)
			const_reg = r + count;		/* the program's own constants go after all */
	}

	fBind->none.properties |= (BIND_IS_BOUND | BIND_UNIFORM);
	return 1;
}

static int SemanticRegister_rsx_vp(const SemanticsDescriptor *sem, int index, int IsOutVal)
{
	return sem->regno + index;
}

/* A varying without a semantic: an input the lowest free ATTR (POSITION is ATTR0), an output
   the lowest free TEXCOORD, as the reference compiler does. */
static int DefaultVaryingSemantic_rsx_vp(SourceLoc *loc, Symbol *fSymb, int IsOutVal, Symbol **bound,
										 const int *boundOut, int nbound)
{
	return DefaultVaryingSemanticHAL(loc, fSymb, IsOutVal, bound, boundOut, nbound,
									 IsOutVal ? "TEXCOORD" : "ATTR", SemanticRegister_rsx_vp);
}

static int BindVaryingSemantic_rsx_vp(SourceLoc *loc, Symbol *fSymb, int semantic, Binding *fBind, int IsOutVal)
{
    Type *lType;
	char root[128];
	const char *pname,*match;
    SemanticsDescriptor *semantics;
	int i,index,len,count,base,bindDir,hasSuffix = 0;

	pname = GetAtomString(atable, semantic);
	bindDir = IsOutVal ? SEM_OUT : SEM_IN;
	hasSuffix = HasNumericSuffix(pname, root, 128, &index);
	for(i=0, semantics=Cg->theHAL->semantics;i < Cg->theHAL->numSemantics;i++,semantics++) {
		match = semantics->numregs > 0 ? root : pname;
		if(semantics->properties&bindDir && !strcmp(match,semantics->sname)) {
			if(semantics->numregs > 0) {
				if(index >= semantics->numregs) {
					SemanticError(loc, ERROR_S_SEMANTICS_INDEX_TOO_BIG, pname);
					return 0;
				}
			} else
				index = 0;

			lType = fSymb->type;
			count = 1;
			if(IsVaryingRows(lType) &&
			   semantics->numregs > 0 && (semantics->properties & SEM_VARYING)) {
				/* an array of scalars or vectors, a matrix (its rows) takes consecutive registers: TEXCOORD3, 4, ... */
				count = lType->arr.numels;
				if(index + count > semantics->numregs) {
					SemanticError(loc, ERROR_S_SEMANTICS_INDEX_TOO_BIG, pname);
					return 0;
				}
				lType = lType->arr.eltype;
			}
			if(IsScalar(lType))
				len = 1;
			else if(IsVector(lType, &len)) {}
			else {
                SemanticError(loc, ERROR_S_SEM_VAR_NOT_SCALAR_VECTOR,
                              GetAtomString(atable, fSymb->name));
                return 0;
			}

			if(!RsxIsFloatBase(lType)) return 0;

			// Fog, point size and clip distances take vectors too: only one component is written.
			if(len > semantics->size && semantics->size != 1) {
				SemanticError(loc, ERROR_S_SEMANTIC_TYPE_CONFLICT, pname);
				return 0;
			}

			if(semantics->properties&SEM_VARYING) {
				fBind->none.kind = BK_CONNECTOR;
				fBind->conn.rname = semantic;
				fBind->conn.regno = semantics->regno + index;
				fSymb->properties |= SYMB_IS_CONNECTOR_REGISTER;
			} else {
				fBind->none.kind = BK_SEMANTIC;
				fBind->sem.sname = semantic;
				fBind->sem.sregno = 0;
			}

			fBind->none.properties |= (BIND_IS_BOUND | BIND_VARYING);
			if(semantics->properties&SEM_HIDDEN)
				fBind->conn.properties |= BIND_HIDDEN;
			fSymb->properties |= SYMB_CONNECTOR_CAN_READ; // Obsolete
			fSymb->properties |= SYMB_CONNECTOR_CAN_WRITE; // Obsolete
			if(semantics->properties&SEM_IN) {
				char attr[16];

				// The binding column reads "ATTRn": cgcomp maps it to v[n] for every semantic.
				snprintf(attr, sizeof(attr), "ATTR%d", semantics->regno + index);
				fBind->conn.rname = LookUpAddString(atable, attr);
				fBind->conn.regno = semantics->regno + index;
				fBind->none.properties |= BIND_INPUT;
			}
			if(semantics->properties&SEM_OUT) {
				int i;
				int regno = semantics->regno + index;
				ConnectorDescriptor *conn = LookupConnectorHAL(connectors_rsx_vp, CID_RSX_VP_OUT_ID, NUMELS(connectors_rsx_vp));

				for(i=0;i < conn->numregs;i++) {
					if(regno == conn->registers[i].regno) break;
				}
				if(i == conn->numregs)
					return 0;	// semantic table names a register the connector lacks
				SetSymbolConnectorBindingHAL(fBind,&conn->registers[i]);
				fBind->none.properties |= BIND_OUTPUT;
			}
			if(semantics->properties&SEM_REQUIRED)
				fBind->none.properties |= BIND_WRITE_REQUIRED;
			// fBind->none,gname set elsewhere
			// fBind->none.lname set elsewhere
			fBind->none.base = semantics->base;
			fBind->none.size = semantics->size;
			return 1;
		}
	}
	return 0;
}

static int CheckDefinition_rsx_vp(SourceLoc *loc, int name, const Type *fType)
{
	const char *pname = GetAtomString(atable, name);
	return 1;
}

static int PrintCodeHeader_rsx_vp(FILE *out)
{
    fprintf(out, "!!ARBvp1.0\n");
    fprintf(out, "OPTION NV_vertex_program3;\n");
    fprintf(out, "# RSX vertex program output by Cg compiler\n");
	return 1;
}

static int GenerateCode_rsx_vp(SourceLoc *loc, Scope *fScope, Symbol *program)
{
	return RsxVpGenerateCode(loc, fScope, program, const_reg);
}
