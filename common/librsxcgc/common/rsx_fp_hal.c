/*
 * rsx_fp_hal.c
 *
 * The rsx_fp profile: fragment programs for the RSX. Code generation is shared with rsx_vp
 * (rsx_codegen.c).
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "slglobals.h"
#include "memory.h"
#include "rsx_fp_hal.h"
#include "rsx_codegen.h"

#define NUMELS(x) (sizeof(x) / sizeof((x)[0]))

enum { V2FR_GROUP = 0, FRAG_OUT_GROUP = 1, };

static int samplers = 0;
static int const_reg = 0;
static unsigned char unitUsed[RSX_FP_MAX_TEXUNITS];
static int reserved = 0;		/* the registers uniforms' semantics name are taken */

static int constReg_Atom = 0;

static ConnectorRegisters inputCRegs_rsx_fp[] = {
	{ "WPOS", 0, TYPE_BASE_FLOAT, REG_FPIN_WPOS, 4, REG_RESERVED | REG_INPUT },
	{ "COL0", 0, TYPE_BASE_FLOAT, REG_FPIN_COL0, 4, REG_RESERVED | REG_INPUT },
	{ "COL1", 0, TYPE_BASE_FLOAT, REG_FPIN_COL1, 4, REG_RESERVED | REG_INPUT },
	{ "FOGC", 0, TYPE_BASE_FLOAT, REG_FPIN_FOGC, 4, REG_RESERVED | REG_INPUT },
	{ "TEX0", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX0, 4, REG_ALLOC | REG_INPUT },
	{ "TEX1", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX1, 4, REG_ALLOC | REG_INPUT },
	{ "TEX2", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX2, 4, REG_ALLOC | REG_INPUT },
	{ "TEX3", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX3, 4, REG_ALLOC | REG_INPUT },
	{ "TEX4", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX4, 4, REG_ALLOC | REG_INPUT },
	{ "TEX5", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX5, 4, REG_ALLOC | REG_INPUT },
	{ "TEX6", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX6, 4, REG_ALLOC | REG_INPUT },
	{ "TEX7", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX7, 4, REG_ALLOC | REG_INPUT },
	{ "TEX8", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX8, 4, REG_ALLOC | REG_INPUT },
	{ "TEX9", 0, TYPE_BASE_FLOAT, REG_FPIN_TEX9, 4, REG_ALLOC | REG_INPUT },
	{ "FACE", 0, TYPE_BASE_FLOAT, REG_FPIN_FACE, 1, REG_RESERVED | REG_INPUT },
};

static ConnectorRegisters outputCRegs_rsx_fp[] = {
	{ "COLR", 0, TYPE_BASE_FLOAT, REG_FPOUT_COLOR0, 4, REG_RESERVED | REG_OUTPUT | REG_WRITE_REQUIRED },
	{ "COL1", 0, TYPE_BASE_FLOAT, REG_FPOUT_COLOR1, 4, REG_RESERVED | REG_OUTPUT },
	{ "COL2", 0, TYPE_BASE_FLOAT, REG_FPOUT_COLOR2, 4, REG_RESERVED | REG_OUTPUT },
	{ "COL3", 0, TYPE_BASE_FLOAT, REG_FPOUT_COLOR3, 4, REG_RESERVED | REG_OUTPUT },
	{ "DEPR", 0, TYPE_BASE_FLOAT, REG_FPOUT_DEPTH, 1, REG_RESERVED | REG_OUTPUT },
};

/*
 * As in rsx_vp_hal.c: a semantic is matched on its name with any numeric suffix stripped, the
 * suffix being the index; size is the largest vector that may be bound.
 */
static SemanticsDescriptor semantics_rsx_fp[] = {
	// inputs: interpolated values from the vertex program, the fragment's position and facing
	{ "WPOS", TYPE_BASE_FLOAT, 4, REG_FPIN_WPOS, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "POSITION", TYPE_BASE_FLOAT, 4, REG_FPIN_WPOS, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "FOGP", TYPE_BASE_FLOAT, 4, REG_FPIN_WPOS, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "COLOR", TYPE_BASE_FLOAT, 4, REG_FPIN_COL0, 2, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "COL", TYPE_BASE_FLOAT, 4, REG_FPIN_COL0, 2, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "DIFFUSE", TYPE_BASE_FLOAT, 4, REG_FPIN_COL0, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "SPECULAR", TYPE_BASE_FLOAT, 4, REG_FPIN_COL1, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "FOG", TYPE_BASE_FLOAT, 4, REG_FPIN_FOGC, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "FOGC", TYPE_BASE_FLOAT, 4, REG_FPIN_FOGC, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "FOGCOORD", TYPE_BASE_FLOAT, 4, REG_FPIN_FOGC, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "FOGFRAC", TYPE_BASE_FLOAT, 4, REG_FPIN_FOGC, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "TEXCOORD", TYPE_BASE_FLOAT, 4, REG_FPIN_TEX0, 10, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "TEX", TYPE_BASE_FLOAT, 4, REG_FPIN_TEX0, 10, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "FACE", TYPE_BASE_FLOAT, 1, REG_FPIN_FACE, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	{ "VFACE", TYPE_BASE_FLOAT, 1, REG_FPIN_FACE, 1, V2FR_GROUP, SEM_IN | SEM_VARYING },
	/* vertex program outputs that do not reach the fragment program: a structure shared by both
	   programs may carry them, and only reading one is an error (C5119), as in the reference */
	{ "BCOL", TYPE_BASE_FLOAT, 4, -1, 2, V2FR_GROUP, SEM_IN | SEM_VARYING | SEM_HIDDEN },
	{ "PSIZE", TYPE_BASE_FLOAT, 4, -1, 1, V2FR_GROUP, SEM_IN | SEM_VARYING | SEM_HIDDEN },
	{ "PSIZ", TYPE_BASE_FLOAT, 4, -1, 1, V2FR_GROUP, SEM_IN | SEM_VARYING | SEM_HIDDEN },
	{ "CLP", TYPE_BASE_FLOAT, 4, -1, 6, V2FR_GROUP, SEM_IN | SEM_VARYING | SEM_HIDDEN },

	// outputs
	{ "COLOR", TYPE_BASE_FLOAT, 4, REG_FPOUT_COLOR0, 4, FRAG_OUT_GROUP, SEM_OUT | SEM_VARYING },
	{ "COL", TYPE_BASE_FLOAT, 4, REG_FPOUT_COLOR0, 4, FRAG_OUT_GROUP, SEM_OUT | SEM_VARYING },
	{ "DEPTH", TYPE_BASE_FLOAT, 1, REG_FPOUT_DEPTH, 1, FRAG_OUT_GROUP, SEM_OUT | SEM_VARYING },
	{ "DEPR", TYPE_BASE_FLOAT, 1, REG_FPOUT_DEPTH, 1, FRAG_OUT_GROUP, SEM_OUT | SEM_VARYING },
};

static ConnectorDescriptor connectors_rsx_fp[] = {
	{ CID_RSX_FP_IN_NAME, 0, CID_RSX_FP_IN_ID, CONNECTOR_IS_INPUT, NUMELS(inputCRegs_rsx_fp), inputCRegs_rsx_fp },
	{ CID_RSX_FP_OUT_NAME, 0, CID_RSX_FP_OUT_ID, CONNECTOR_IS_OUTPUT, NUMELS(outputCRegs_rsx_fp), outputCRegs_rsx_fp }
};

/* sampler types of this profile */
static const struct { const char *name; int base; } samplerTypes[] = {
	{ "sampler1D", TYPE_BASE_SAMPLER1D }, { "sampler2D", TYPE_BASE_SAMPLER2D },
	{ "sampler3D", TYPE_BASE_SAMPLER3D }, { "samplerCUBE", TYPE_BASE_SAMPLERCUBE },
	{ "samplerRECT", TYPE_BASE_SAMPLERRECT }, { "sampler", TYPE_BASE_SAMPLER },
};

static int InitHAL_rsx_fp(slHAL *fHAL);
static int FreeHAL_rsx_fp(slHAL *fHAL);
static int IsTexobjBase_rsx_fp(int fBase);
static int GetCapBits_rsx_fp(int bitNumber);
static int RegisterNames_rsx_fp(slHAL *fHAL);
static int PrintCodeHeader_rsx_fp(FILE *out);
static int GetConnectorID_rsx_fp(int name);
static int GetConnectorAtom_rsx_fp(int name);
static int GetConnectorUses_rsx_fp(int cid, int pid);
static int CheckInternalFunction_rsx_fp(Symbol *fSymb, int *group);
static int GenerateCode_rsx_fp(SourceLoc *loc, Scope *fScope, Symbol *program);
static int BindUniformUnbound_rsx_fp(SourceLoc *loc, Symbol *fSymb, Binding *fBind);
static int GetConnectorRegister_rsx_fp(int cid, int ByIndex, int ratom, Binding *fBind);
static int ProfileRank_rsx_fp(const char *name);
static int BindVaryingSemantic_rsx_fp(SourceLoc *loc, Symbol *fSymb, int semantic, Binding *fBind, int IsOutVal);
static int DefaultVaryingSemantic_rsx_fp(SourceLoc *loc, Symbol *fSymb, int IsOutVal, Symbol **bound,
										 const int *boundOut, int nbound);

int RegisterProfile_rsx_fp(void)
{
	RegisterProfile(InitHAL_rsx_fp, PROFILE_RSX_FP_NAME, PROFILE_RSX_FP_ID);
	return 1;
}

static int InitHAL_rsx_fp(slHAL *fHAL)
{
	fHAL->InitHAL = InitHAL_rsx_fp;
	fHAL->FreeHAL = FreeHAL_rsx_fp;
	fHAL->GetCapsBit = GetCapBits_rsx_fp;
	fHAL->IsTexobjBase = IsTexobjBase_rsx_fp;
	fHAL->GenerateCode = GenerateCode_rsx_fp;
	fHAL->RegisterNames = RegisterNames_rsx_fp;
	fHAL->GetConnectorID = GetConnectorID_rsx_fp;
	fHAL->PrintCodeHeader = PrintCodeHeader_rsx_fp;
	fHAL->GetConnectorAtom = GetConnectorAtom_rsx_fp;
	fHAL->GetConnectorUses = GetConnectorUses_rsx_fp;
	fHAL->BindUniformUnbound = BindUniformUnbound_rsx_fp;
	fHAL->BindVaryingSemantic = BindVaryingSemantic_rsx_fp;
	fHAL->DefaultVaryingSemantic = DefaultVaryingSemantic_rsx_fp;
	fHAL->GetConnectorRegister = GetConnectorRegister_rsx_fp;
	fHAL->ProfileRank = ProfileRank_rsx_fp;
	fHAL->CheckInternalFunction = CheckInternalFunction_rsx_fp;
	RsxSetPrecisionHooks(fHAL);

	fHAL->vendor = RSX_VENDOR_STRING;
	fHAL->version = RSX_VERSION_STRING;

	fHAL->semantics = semantics_rsx_fp;
	fHAL->numSemantics = NUMELS(semantics_rsx_fp);

	fHAL->incid = CID_RSX_FP_IN_ID;
	fHAL->inputCRegs = inputCRegs_rsx_fp;
	fHAL->numInputCRegs = NUMELS(inputCRegs_rsx_fp);

	fHAL->outcid = CID_RSX_FP_OUT_ID;
	fHAL->outputCRegs = outputCRegs_rsx_fp;
	fHAL->numOutputCRegs = NUMELS(outputCRegs_rsx_fp);

	samplers = 0;
	const_reg = 0;
	reserved = 0;
	memset(unitUsed, 0, sizeof(unitUsed));

	return 1;
}

static int FreeHAL_rsx_fp(slHAL *fHAL)
{
	return 1;
}

static int RegisterNames_rsx_fp(slHAL *fHAL)
{
	int i, j, atom;
	Type *t;
	char alias[32];
	SourceLoc dummyLoc = { 0, 0 };

	for(i = 0; i < NUMELS(connectors_rsx_fp); i++) {
		ConnectorDescriptor *conn = &connectors_rsx_fp[i];
		conn->name = AddAtom(atable, conn->sname);
		for(j = 0; j < conn->numregs; j++)
			conn->registers[j].name = AddAtom(atable, conn->registers[j].sname);
	}

	constReg_Atom = LookUpAddString(atable, "c");

	for(i = 0; i < NUMELS(samplerTypes); i++) {
		atom = LookUpAddString(atable, samplerTypes[i].name);
		t = NewType(samplerTypes[i].base | TYPE_CATEGORY_SCALAR, 1);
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

/* "fp40 float f(...)": the names the reference compiler takes as this profile's, and our own. */
static int ProfileRank_rsx_fp(const char *name)
{
	return !strcmp(name, "rsx_fp") || !strcmp(name, "sce_fp_rsx") ? 2 : !strcmp(name, "fp40") ? 1 : 0;
}

static int GetConnectorID_rsx_fp(int name)
{
	int i;

	for(i = 0; i < NUMELS(connectors_rsx_fp); i++) {
		if(name == connectors_rsx_fp[i].name)
			return connectors_rsx_fp[i].cid;
	}
	return 0;
}

static int GetConnectorAtom_rsx_fp(int name)
{
	const ConnectorDescriptor *conn = LookupConnectorHAL(connectors_rsx_fp, name, NUMELS(connectors_rsx_fp));
	return conn ? conn->name : 0;
}

static int GetConnectorUses_rsx_fp(int cid, int pid)
{
	const ConnectorDescriptor *conn = LookupConnectorHAL(connectors_rsx_fp, cid, NUMELS(connectors_rsx_fp));
	return conn ? conn->properties : 0;
}

static int GetConnectorRegister_rsx_fp(int cid, int ByIndex, int ratom, Binding *fBind)
{
	ConnectorDescriptor *conn;
	int i;

	conn = LookupConnectorHAL(connectors_rsx_fp, cid, NUMELS(connectors_rsx_fp));
	if(!conn || !conn->registers)
		return 0;
	for(i = 0; i < conn->numregs; i++) {
		if(ratom == conn->registers[i].name) {
			SetSymbolConnectorBindingHAL(fBind, &conn->registers[i]);
			return 1;
		}
	}
	return 0;
}

static int IsTexobjBase_rsx_fp(int fBase)
{
	int i;

	for(i = 0; i < NUMELS(samplerTypes); i++) {
		if(fBase == samplerTypes[i].base)
			return 1;
	}
	return 0;
}

static int GetCapBits_rsx_fp(int bitNumber)
{
	switch(bitNumber) {
	case CAPS_INLINE_ALL_FUNCTIONS:
	case CAPS_LATE_BINDINGS:
	case CAPS_INDEXED_ARRAYS:
	case CAPS_UNROLL_LOOPS:
	case CAPS_BRANCH_UNIFORM_IFS:
	case CAPS_UNROLL_BREAK_LOOPS:	/* uniform arrays have no index register: indices must be constant */
	case CAPS_NO_CONTINUE:			/* a loop branches only out of itself (BRK) */
		return 1;
	default:
		return 0;
	}
}

static int CheckInternalFunction_rsx_fp(Symbol *fSymb, int *group)
{
	const char *name = GetAtomString(atable, fSymb->name);

	*group = RSX_BUILTIN_GROUP;
	if(strchr("fhx", name[0]) && name[0] && name[1] >= '1' && name[1] <= '4' && !strncmp(name + 2, "tex", 3))
		name += 2;		/* f1tex2D ... x4texRECTproj: the lookup, its type given (TypedLookup) */
	return RsxBuiltinIndex(name);
}

static int IsConstantBase(const Type *fType)
{
	return RsxIsFloatBase(fType) || IsTypeBase(fType, TYPE_BASE_INT) ||
		   IsTypeBase(fType, TYPE_BASE_BOOLEAN);
}

/* Number of float4 values a uniform of this type needs (0: not possible) and their size. */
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

/* Takes the texture units uniforms' semantics name (TEXUNIT1, ": register(s1)"), before any
   other uniform is given the first free one; constant registers named (C10) are not this
   profile's: its constants are in the program. */
static void ReserveFixed(SymbolList *l)
{
	int r;

	for(; l; l = l->next) {
		if(l->symb && IsScalar(l->symb->type) && IsTexobjBase_rsx_fp(GetBase(l->symb->type)) &&
		   (r = RsxFixedRegister(l->symb, "TEXUNIT")) >= 0)
			RsxBindFixed(&l->symb->loc, l->symb, r, 1, unitUsed, RSX_FP_MAX_TEXUNITS);
	}
}

static int BindUniformUnbound_rsx_fp(SourceLoc *loc, Symbol *fSymb, Binding *fBind)
{
	int size, count;
	Type *lType = fSymb->type;
	const char *pname = GetAtomString(atable, fSymb->name);

	if(!reserved) {
		ReserveFixed(Cg->theHAL->uniformParam);
		ReserveFixed(Cg->theHAL->uniformGlobal);
		reserved = 1;
	}
	if(IsScalar(lType) && IsTexobjBase_rsx_fp(GetBase(lType))) {
		/* none left: unbound (-1), as the reference compiler leaves samplers the program does not
		   use; the code generator gives one it uses the unit of one it does not (RsxSamplerUnits) */
		fBind->texunit.kind = BK_TEXUNIT;
		fBind->texunit.unitno = RsxFixedRegister(fSymb, "TEXUNIT");
		if(fBind->texunit.unitno < 0)
			fBind->texunit.unitno = samplers < RSX_FP_MAX_TEXUNITS ? RsxBindFixed(loc, fSymb, -1, 1, unitUsed, RSX_FP_MAX_TEXUNITS) : -1;
		if(fBind->texunit.unitno >= 0)
			samplers++;
	} else if((lType->properties & TYPE_CATEGORY_MASK) == TYPE_CATEGORY_STRUCT) {
		SemanticError(loc, ERROR_S_STRUCT_PARAM_NOT_YET, pname);
		return 0;
	} else {
		count = GetConstantRegisters(lType, &size);
		if(count <= 0) {
			SemanticError(loc, ERROR_S_RSX_FP_UNIFORM_TYPE, pname);
			return 0;
		}
		if(const_reg + count > RSX_FP_MAX_UNIFORM_REGS) {
			SemanticError(loc, ERROR_S_RSX_FP_TOO_MANY_UNIFORMS, pname);
			return 0;
		}
		fBind->reg.kind = BK_REGARRAY;
		fBind->reg.regno = const_reg;
		fBind->reg.size = size;
		fBind->reg.count = count;
		fBind->reg.rname = constReg_Atom;
		const_reg += count;
	}
	fBind->none.properties |= (BIND_IS_BOUND | BIND_UNIFORM);
	return 1;
}

static ConnectorRegisters *FindRegister(int cid, int regno)
{
	ConnectorDescriptor *conn = LookupConnectorHAL(connectors_rsx_fp, cid, NUMELS(connectors_rsx_fp));
	int i;

	for(i = 0; conn && i < conn->numregs; i++) {
		if(conn->registers[i].regno == regno)
			return &conn->registers[i];
	}
	return NULL;
}

/* The register of a semantic's index, as BindVaryingSemantic_rsx_fp binds it. */
static int SemanticRegister_rsx_fp(const SemanticsDescriptor *sem, int index, int IsOutVal)
{
	return IsOutVal && sem->regno == REG_FPOUT_COLOR0 && index > 0 ? REG_FPOUT_COLOR1 + index - 1 :
		   sem->regno + index;
}

/* A varying without a semantic: an output the lowest free COLOR, an input the lowest free
   TEXCOORD, as the reference compiler does. */
static int DefaultVaryingSemantic_rsx_fp(SourceLoc *loc, Symbol *fSymb, int IsOutVal, Symbol **bound,
										 const int *boundOut, int nbound)
{
	return DefaultVaryingSemanticHAL(loc, fSymb, IsOutVal, bound, boundOut, nbound,
									 IsOutVal ? "COLOR" : "TEXCOORD", SemanticRegister_rsx_fp);
}

static int BindVaryingSemantic_rsx_fp(SourceLoc *loc, Symbol *fSymb, int semantic, Binding *fBind, int IsOutVal)
{
	Type *lType;
	char root[128];
	const char *pname;
	SemanticsDescriptor *sem;
	ConnectorRegisters *reg;
	int i, index, len, count, bindDir;

	pname = GetAtomString(atable, semantic);
	bindDir = IsOutVal ? SEM_OUT : SEM_IN;
	HasNumericSuffix(pname, root, 128, &index);
	for(i = 0, sem = Cg->theHAL->semantics; i < Cg->theHAL->numSemantics; i++, sem++) {
		if(!(sem->properties & bindDir) || strcmp(root, sem->sname))
			continue;
		if(index >= sem->numregs) {
			SemanticError(loc, ERROR_S_SEMANTICS_INDEX_TOO_BIG, pname);
			return 0;
		}
		lType = fSymb->type;
		count = 1;
		if(IsVaryingRows(lType)) {
			/* an array of scalars or vectors, a matrix (its rows) takes consecutive registers: TEXCOORD3, 4, ... */
			count = lType->arr.numels;
			if(index + count > sem->numregs) {
				SemanticError(loc, ERROR_S_SEMANTICS_INDEX_TOO_BIG, pname);
				return 0;
			}
			lType = lType->arr.eltype;
		}
		if(IsScalar(lType))
			len = 1;
		else if(!IsVector(lType, &len)) {
			SemanticError(loc, ERROR_S_SEM_VAR_NOT_SCALAR_VECTOR, GetAtomString(atable, fSymb->name));
			return 0;
		}
		if(!RsxIsFloatBase(lType))
			return 0;
		if(len > sem->size) {
			SemanticError(loc, ERROR_S_SEMANTIC_TYPE_CONFLICT, pname);
			return 0;
		}
		if(sem->properties & SEM_HIDDEN) {
			fBind->none.kind = BK_CONNECTOR;
			fBind->conn.rname = semantic;
			fBind->conn.regno = -1;
			fBind->none.properties |= BIND_IS_BOUND | BIND_VARYING | BIND_INPUT | BIND_HIDDEN;
			return 1;
		}
		/* COLOR1-3 are R2-R4: R1 holds the depth */
		reg = FindRegister(IsOutVal ? CID_RSX_FP_OUT_ID : CID_RSX_FP_IN_ID,
						   SemanticRegister_rsx_fp(sem, index, IsOutVal));
		if(!reg)
			return 0;
		SetSymbolConnectorBindingHAL(fBind, reg);
		fSymb->properties |= SYMB_IS_CONNECTOR_REGISTER | SYMB_CONNECTOR_CAN_READ | SYMB_CONNECTOR_CAN_WRITE;
		fBind->none.properties |= BIND_IS_BOUND | BIND_VARYING | (IsOutVal ? BIND_OUTPUT : BIND_INPUT);
		fBind->none.base = sem->base;
		fBind->none.size = sem->size;
		return 1;
	}
	return 0;
}

static int PrintCodeHeader_rsx_fp(FILE *out)
{
	fprintf(out, "!!ARBfp1.0\n");
	fprintf(out, "OPTION NV_fragment_program2;\n");
	fprintf(out, "# RSX fragment program output by Cg compiler\n");
	return 1;
}

static int GenerateCode_rsx_fp(SourceLoc *loc, Scope *fScope, Symbol *program)
{
	return RsxFpGenerateCode(loc, fScope, program, const_reg);
}
