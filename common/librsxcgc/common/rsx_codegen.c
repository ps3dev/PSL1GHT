/*
 * rsx_codegen.c
 *
 * Code generator for the rsx_vp and rsx_fp profiles.
 *
 * Input is the program's final statement list, after CompileProgram has inlined all calls,
 * unrolled loops with a known trip count (unroll.c) and flattened if statements into conditional
 * assignments where it could. Output is either assembly in the dialect of cgcomp's assembler
 * ("!!ARBvp1.0" + "OPTION NV_vertex_program3", or "!!ARBfp1.0" + "OPTION NV_fragment_program2")
 * or, with -bin, the RSX microcode itself in the rsxShaderProgram container the PS3 runtime loads
 * (rsx_vp_ucode.c and rsx_fp_ucode.c encode the instructions, rsx_cgbin.c writes the container).
 *
 * The two units share the instruction set closely enough for one code generator: both allow one
 * constant and one input register per instruction, and both have a condition register. A
 * fragment program differs in that
 *   - its results are left in temporary registers (COLOR0 in R0, COLOR1-3 in R2-R4, depth in
 *     R1.z), which are kept out of register allocation,
 *   - a constant is a value stored after the instruction that reads it, uniforms included (the
 *     runtime patches those), so there is no constant register file and no indexing into one,
 *   - flow control is structured: IFE/ELSE/ENDIF, and LOOP/ENDLOOP with BRK instead of
 *     branches to labels; a loop of unknown length runs at most 255 times,
 *   - it can discard the fragment (KIL), and has texture lookups of all kinds and derivatives.
 *
 * Passes:
 *   0. Local arrays indexed by a run-time value are lowered to selects and conditional writes
 *      (LowerDynStmt); local arrays then become one variable per element. Loops and if
 *      statements that are left become labels and branches (CollectLoop, CollectIf), break and
 *      continue branches to the loop's end and continue point.
 *   1. Collect the variables each statement defines and uses.
 *   2. Copy propagation: "x = y;" where x is defined only there and y is not redefined later
 *      makes x an alias of y. This removes the parameter copies left by inlining.
 *   3. Dead code: assignments to locals that are never read, and writes of components nobody
 *      reads, are dropped.
 *   4. Output forwarding: a local whose only read is "$vout.M = x;" lives in the output register.
 *   5. Linear-scan allocation of R0..R31 over statement-granular live ranges.
 *   6. Instruction selection per statement. Expression temporaries come from the registers not
 *      holding a live variable. Every instruction is legalised for the VPE's rule of one constant
 *      register and one input register per instruction; a copy made for that is reused while
 *      it lasts. A dynamic index into a uniform array or const table is loaded into a component
 *      of A0 (ARL) and read as c[A0.c + first]; a component keeps its index for later statements
 *      as long as that index cannot change. dot(float4(p, 1), r) is DPH, comparisons that decide
 *      a branch or a select update the condition register directly.
 *
 * Not handled yet: calls to functions that are not inlined, local arrays of matrices or structs
 * indexed at run time.
 */

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "slglobals.h"
#include "compile.h"
#include "constfold.h"
#include "rsx_vp_hal.h"
#include "rsx_fp_hal.h"
#include "rsx_codegen.h"
#include "rsx_vp_ucode.h"
#include "rsx_fp_ucode.h"
#include "rsx_fp_sched.h"
#include "rsx_arena.h"
#include "rsx_cgbin.h"
#include "rsx_shader_program.h"

/*
 * memory.h maps these to the current scope's pool, where free() does nothing. This file owns
 * its working memory: it comes from the arena, which goes at the end of code generation, also
 * where that ends early (out of memory).
 */
#undef malloc
#undef calloc
#undef realloc
#undef free
#undef strdup
#define malloc(n)		RsxArenaAlloc(n)
#define calloc(c, n)	RsxArenaCalloc(c, n)
#define realloc(p, n)	RsxArenaRealloc(p, n)
#define free(p)			RsxArenaFree(p)
#define strdup(s)		RsxArenaStrdup(s)

#define MAX_ELEMS		16		/* elements of a float4x4 */

typedef enum { RK_NONE, RK_TEMP, RK_INPUT, RK_CONST, RK_OUTPUT, RK_ADDR } RegKind;

/* Condition tests, numbered like the hardware's (RSX_COND_*, RSX_FP_COND_*). */
enum { CC_FL, CC_LT, CC_EQ, CC_LE, CC_GT, CC_NE, CC_GE, CC_TR };

/* A value of 1..4 elements read from one register: element i is component swz[i]. */
typedef struct Operand {
	RegKind kind;
	int index;
	int len;
	unsigned char swz[4];
	int neg, abs;
	int owned;					/* expression temporary, released by the consumer */
	int rel, addrComp;			/* RK_CONST only: c[A0.<addrComp> + index] */
	int noPersp;				/* RK_INPUT, fragment programs: g[], read without perspective
								   correction (see GenDivSq) */
} Operand;

/* Where an instruction writes: element i goes to component comp[i] of one register (-1: skipped). */
typedef struct Dest {
	RegKind kind;
	int index;
	int len;
	signed char comp[4];
	int ccTest;					/* write only where CC0 passes the test ccCond, component chosen by ccSwz */
	int ccCond;					/* CC_LT .. CC_GE (CC_NE for a boolean in CC) */
	unsigned char ccSwz[4];		/* indexed by hardware component */
	expr *cond;					/* scalar condition still to be set: EmitInsn sets CC from it and
								   writes only where it is true (GenCondAssign) */
	int condVec;				/* cond is a vector, element condSwz[c] for hardware component c
								   (set before the destination is split: a constructor's parts) */
	unsigned char condSwz[4];
	int sat;					/* fragment programs: clamp the result to [0, 1] (saturate) */
	int scale;					/* fragment programs, binary output: multiply the result by 2, 4, 8
								   (1, 2, 3) or divide it by 2, 4, 8 (5, 6, 7) */
	int prec;					/* fragment programs: the precision the destination variable stores
								   (its type): instructions writing it are at least that coarse */
} Dest;

/* An assignable value of up to 16 elements, possibly spread over several registers (matrices). */
typedef struct Elem { RegKind kind; int index; int comp; } Elem;
typedef struct LVal { int len; Elem el[MAX_ELEMS]; } LVal;

/* First register of a value that spans several registers (matrix, array). */
typedef struct Loc { RegKind kind; int index; Type *type; int rel, addrComp; } Loc;

/* What a collected statement is: an ordinary statement, or a label or branch made from a loop. */
enum { SK_STMT, SK_LABEL, SK_BRANCH };

typedef struct StmtInfo {
	int kind;
	int label;					/* SK_LABEL: its number; SK_BRANCH: the target */
	int ifTrue;					/* SK_BRANCH: BR_IF_FALSE, BR_IF_TRUE or BR_ALWAYS */
	int depth;					/* number of loops and branching ifs around the statement */
	int loopDepth;				/* number of loops around it */
	int flow;					/* fragment programs: the structured instruction it stands for */
	int loopCount;				/* FL_LOOP: the number of iterations at most */
	int deadComps;				/* components of the assigned local overwritten before any read */
} StmtInfo;

/*
 * A fragment program's loops and ifs are labels and branches like a vertex program's, so the
 * passes see the same thing, but each is tagged with the structured instruction it becomes:
 *   loop:  LOOP label (FL_LOOP), BRK branches (FL_BRK), ENDLOOP branch back (FL_ENDLOOP)
 *   if:    IFE branch to else (FL_IF), [ELSE branch to end + label (FL_ELSE),] end label (FL_ENDIF)
 */
enum { FL_NONE, FL_LOOP, FL_ENDLOOP, FL_BRK, FL_IF, FL_ELSE, FL_ENDIF };

/* A structured instruction whose targets are set when its end is reached. */
typedef struct FlowOpen { int insn, isLoop; } FlowOpen;

enum { BR_IF_FALSE, BR_IF_TRUE, BR_ALWAYS };

/* A loop: its top label and its backward branch, as statement indices; whether it holds a break
   or continue. */
typedef struct LoopInfo { int top, bottom, hasJump; } LoopInfo;

/* Where break and continue go inside the loop being collected. */
typedef struct JumpTarget { int brk, cont; } JumpTarget;

/* A branch instruction whose target is filled in once all labels are placed. */
typedef struct BranchFix { int insn, label; } BranchFix;

/* Constant registers of an array that is indexed through the address register. */
typedef struct RelRange { int first, count; } RelRange;

#define ADDR_KEY_SIZE	192

typedef enum { VC_LOCAL, VC_UNIFORM, VC_INPUT, VC_OUTPUT, VC_SAMPLER, VC_UNSUPPORTED } VarClass;

typedef struct VarInfo {
	struct VarInfo *next;
	struct VarInfo *hnext;		/* the next one in its list of G.varHash (GetVar) */
	Symbol *sym, *member;		/* member set for "$vin.X", "$vout.X" and fields of local structs */
	Type *type;
	VarClass cls;
	int nregs;
	int defs, uses;
	int first, last, lastDef;	/* statement indices */
	struct VarInfo *alias;
	struct VarInfo *base;		/* set for a version made by RenameVersions: the variable it versions */
	struct VarInfo *curVer;		/* RenameVersions: version live at the statement being walked */
	int noRename;				/* a reference node is shared between versions: keep one register */
	expr *subst;			/* defined once by a cheap pure expression: uses regenerate it */
	SourceLoc *substLoc;	/* where that definition was (for errors in it) */
	int sunk;				/* subst: computed where it is read once (SinkSingleUses) */
	int inLoop;				/* referenced by a statement inside a loop or a branching if */
	int inRealLoop;			/* referenced by a statement inside a loop */
	int selfReads;			/* RemoveDeadStores: reads by statements that write it ("x += e") */
	int kmask;				/* code generation: components known to hold kval (set by "x.w = 1") */
	float kval[4];
	int readMask;			/* RemoveDeadStores: the components some statement reads */
	int allReads;			/* FindOverwrittenComps: the components any statement reads */
	int hasHome;
	RegKind homeKind;
	int homeIndex, homeComp;
	int pointSize;			/* "$vout.PSIZE": written through GenPointSize */
	int homeLen;			/* forwarded into a shorter output: only its first homeLen components
							   are written (0: all) */
	int homPoint;			/* "x = float4(a, b, c, 1)" read only by dot: DPH x.xyz, w not written
							   (2: "float4(a, b, c, 0)", DP3 x.xyz) */
	int wgen;				/* code generation: statements so far that assigned it (IndexKey) */
	int samplerKind;		/* a sampler: the base type its lookups so far take, 0 if none */
	int oneElem;			/* a vector fog, point size or clip distance: 1 + the element written
							   (into homeComp; the others are dropped), 0 otherwise */
} VarInfo;

typedef struct PoolReg { float v[4]; int n; } PoolReg;

/* A vertex program before and after TidyCodeVp. */
#define VP_TIDIED	4
typedef struct VpTidied {
	RsxVpInsn *code, *newCode;
	int *lines, *newLines, n, newN, npool;
	PoolReg *pool, *newPool;
} VpTidied;

/* Vertex programs: a stretch ReallocateTemps had, and the order it kept (-1: none fitted). */
#define VP_ORDERS_KEPT	8
typedef struct VpOrderKept {
	RsxVpInsn *code;
	int n, whole, order;
	unsigned long long reserved;
} VpOrderKept;

/* Reference node -> the version of its variable it reads or writes (see RenameVersions). */
typedef struct NodeVer { expr *node; VarInfo *v; } NodeVer;

enum { SL_DEST, SL_NATURAL, SL_SCALAR };	/* how a source's swizzle is laid out */

/* A set of temps, bit r for Rr: fragment programs have up to 48 (63 before their registers are
   allocated again: ReallocateTemps), vertex programs 32. */
typedef unsigned long long TempMask;
#define TBIT(r)		(1ull << (r))
#define MAX_TEMPS	(RSX_FP_WORK_TEMPS > RSX_VP_MAX_TEMPS ? RSX_FP_WORK_TEMPS : RSX_VP_MAX_TEMPS)

static struct {
	SourceLoc *loc;
	stmt **stmts;
	StmtInfo *info;					/* parallel to stmts */
	char *removed;
	int nstmts, maxstmts;
	int depth;						/* CollectStatements: loops around the current statement */
	LoopInfo *loops;
	int nloops, maxloops;
	int nlabels;
	int *labelInsn;					/* microcode index of each label, -1 until placed */
	JumpTarget *jumps;				/* CollectStatements: enclosing loops, innermost last */
	int njumps, maxjumps;
	BranchFix *fixes;
	int nfixes, maxfixes;
	int renameInLoop;				/* RenameVersions: the statement walked is inside a loop */
	int cur;						/* statement being generated */
	VarInfo *vars;
	VarInfo *varHash[1024];			/* the variables themselves, without the versions of them */
	NodeVer *nodeVer;				/* open-addressing hash table, nodeVerCap entries */
	int nodeVerCap, nodeVerCount;
	int renameConflict;
	TempMask busyMask;				/* temps holding variables live at the current statement */
	TempMask tempMask;				/* temps used by expressions of the current statement */
	int maxTemp;
	VpTidied tidied[VP_TIDIED];
	int nextTidied;
	VpOrderKept orderKept[VP_ORDERS_KEPT];
	int nextOrderKept;
	int tex9;						/* vertex programs: o[6] holds TEXCOORD9 */
	char **lines;
	int nlines, maxlines;
	int ninsns;
	RsxVpInsn *ucode;				/* the instructions of G.lines, as microcode fields */
	int nucode, maxucode;
	PoolReg *pool;
	int npool, maxpool;
	SourceLoc poolFullLoc;	/* statement that needed the first literal register that does not fit */
	int poolFull;
	SourceLoc insnsFullLoc;	/* statement whose code crossed the instruction limit */
	int insnsFull;
	int firstConst;
	int failed;
	SourceLoc *crowdedLoc;			/* fragment programs: where first more temps than the RSX has were taken */
	int cAtom;
	/* A0: what each component holds (an index that cannot change while the program runs, or
	   "" if unknown), when it was last used, and the components the current statement needs */
	char addrKey[4][ADDR_KEY_SIZE];
	int addrAge[4], addrClock;
	unsigned int addrStmtMask;
	int usedAddr;
	RelRange *rel;
	int nrel, maxrel;
	/* Legalize: temp t holds a full copy of c[copyIndex[t]] or v[copyIndex[t]] (copyKind[t]) as
	   long as no instruction writes t and no label is passed */
	RegKind copyKind[MAX_TEMPS];
	int copyIndex[MAX_TEMPS];
	TempMask copyValid;
	TempMask copyOut;				/* fragment programs: copies held by the temp of an output */
	TempMask copyHalf;				/* of those, rounded to half (read only by a half copy) */
	int halfCmp;					/* the instruction emitted compares two half values */
	TempMask copyNoPersp;			/* copies of an input without perspective correction (g[]) */
	/* fragment programs */
	int fp;
	TempMask reserved;				/* temps holding outputs, never allocated */
	int colorH0;					/* COLOR0 is half and the only colour: may be written in H0 (ColorToH0Fp) */
	RsxFpInsn *fucode;
	int nfucode, maxfucode;
	int *fline;						/* listing line of each fragment instruction, -1 if none */
	int *uline;						/* listing line of each vertex instruction, -1 if none */
	int tablesPlaced;				/* const tables have their registers (PlaceTables) */
	int ccBase;						/* the CC component a scalar condition was set in */
	int ccOpBase;					/* ccBase when ccOp was put in CC */
	FlowOpen *open;					/* structured instructions not yet closed, innermost last */
	int nopen, maxopen;
	int hasFlow;					/* fragment programs: a flow instruction was emitted */
	int texTarget[RSX_FP_MAX_TEXUNITS];	/* sampler type base of each texture unit read */
	int kill;						/* the program has a KIL */
	int *paramReg;					/* binary output: the uniform register of each record, or -1 */
	int nparamReg;
	/* CC0 holds a copy of ccOp (SetCC), as long as no instruction writes CC or ccOp's register
	   and no label or flow instruction is passed */
	int ccValid;
	/* CC0 holds the result of the compare node ccCmp (SxxC of ccCmpA and ccCmpB, plain register
	   reads), as long as neither register is written, CC is not updated and no label or branch is
	   passed */
	int ccCmpValid, ccCmpN;
	expr *ccCmp;
	Operand ccCmpA, ccCmpB;
	Operand ccOp;
	int ccCond;						/* GenCC: the test that is true where the condition holds */
	int lastLine, lastFp;			/* fragment programs: line and instruction of the last EmitInsn */
	int copyFirst;					/* Legalize: of two registers of one file, copy the first */
	int prec;						/* fragment programs: precision of the value being computed,
									   0 float (R), 1 half (H), 2 fixed (X); from the node's type */
	int fixedSrc;					/* and all it is computed from is fixed */
} G;

/* The temps the current profile has. Fragment programs may take more at first: variables get theirs
   in the order of the source, and ReallocateTemps mostly finds places for all in fewer. */
static int TempLimit(void)
{
	return G.fp ? RSX_FP_WORK_TEMPS : RSX_VP_MAX_TEMPS;
}

static const struct { const char *name; int index; } builtinNames[] = {
	{ "dot", RSX_BI_DOT }, { "rsqrt", RSX_BI_RSQRT }, { "sqrt", RSX_BI_SQRT }, { "sin", RSX_BI_SIN },
	{ "cos", RSX_BI_COS }, { "exp2", RSX_BI_EXP2 }, { "log2", RSX_BI_LOG2 }, { "pow", RSX_BI_POW },
	{ "max", RSX_BI_MAX }, { "min", RSX_BI_MIN }, { "abs", RSX_BI_ABS }, { "floor", RSX_BI_FLOOR },
	{ "frac", RSX_BI_FRAC }, { "saturate", RSX_BI_SATURATE }, { "sign", RSX_BI_SIGN }, { "lit", RSX_BI_LIT },
	{ "tex1D", RSX_BI_TEX }, { "tex2D", RSX_BI_TEX }, { "tex3D", RSX_BI_TEX }, { "texCUBE", RSX_BI_TEX },
	{ "texRECT", RSX_BI_TEX },
	{ "tex1Dlod", RSX_BI_TEXLOD }, { "tex2Dlod", RSX_BI_TEXLOD }, { "tex3Dlod", RSX_BI_TEXLOD },
	{ "texCUBElod", RSX_BI_TEXLOD }, { "texRECTlod", RSX_BI_TEXLOD },
	{ "tex1Dbias", RSX_BI_TEXBIAS }, { "tex2Dbias", RSX_BI_TEXBIAS }, { "tex3Dbias", RSX_BI_TEXBIAS },
	{ "texCUBEbias", RSX_BI_TEXBIAS }, { "texRECTbias", RSX_BI_TEXBIAS },
	{ "tex1Dproj", RSX_BI_TEXPROJ }, { "tex2Dproj", RSX_BI_TEXPROJ }, { "tex3Dproj", RSX_BI_TEXPROJ },
	{ "texCUBEproj", RSX_BI_TEXPROJ }, { "texRECTproj", RSX_BI_TEXPROJ },
	{ "ddx", RSX_BI_DDX }, { "ddy", RSX_BI_DDY }, { "normalize", RSX_BI_NORMALIZE },
	{ "pack_2half", RSX_BI_PACK_2HALF }, { "pack_2ushort", RSX_BI_PACK_2USHORT },
	{ "pack_4byte", RSX_BI_PACK_4BYTE }, { "pack_4ubyte", RSX_BI_PACK_4UBYTE },
	{ "unpack_2half", RSX_BI_UNPACK_2HALF }, { "unpack_2ushort", RSX_BI_UNPACK_2USHORT },
	{ "unpack_4byte", RSX_BI_UNPACK_4BYTE }, { "unpack_4ubyte", RSX_BI_UNPACK_4UBYTE },
	{ "pack_4ubytegamma", RSX_BI_PACK_4UBYTEGAMMA }, { "unpack_4ubytegamma", RSX_BI_UNPACK_4UBYTEGAMMA },
};

/* The register a uniform's semantic names: "C10" (prefix "C"), "TEXUNIT1" ("TEXUNIT"); else -1. */
int RsxFixedRegister(Symbol *fSymb, const char *prefix)
{
	const char *str = fSymb->details.var.semantics ? GetAtomString(atable, fSymb->details.var.semantics) : "";
	size_t n = strlen(prefix);
	char *end;
	long r;

	if(strncmp(str, prefix, n) || str[n] < '0' || str[n] > '9')
		return -1;
	r = strtol(str + n, &end, 10);
	return *end || r > 65535 ? -1 : (int) r;
}

/*
 * Registers for a uniform of count registers out of max, used[] marking those taken: those its
 * semantic names (fixed >= 0), else the first free ones. The first one, -1 if none (an error
 * if named).
 */
int RsxBindFixed(SourceLoc *loc, Symbol *fSymb, int fixed, int count, unsigned char *used, int max)
{
	int r = fixed, i;

	if(r < 0) {
		for(r = 0; r + count <= max; r++) {
			for(i = 0; i < count && !used[r + i]; i++)
				;
			if(i == count)
				break;
		}
	}
	if(r + count > max) {
		if(fixed >= 0)		/* else the caller's: no registers left */
			SemanticError(loc, ERROR_S_INVALID_REGISTER, GetAtomString(atable, fSymb->details.var.semantics));
		return -1;
	}
	memset(used + r, 1, count);
	return r;
}

int RsxBuiltinIndex(const char *name)
{
	int i;

	for(i = 0; i < (int) (sizeof(builtinNames) / sizeof(builtinNames[0])); i++) {
		if(!strcmp(name, builtinNames[i].name))
			return builtinNames[i].index;
	}
	return 0;
}

/*************************************** Diagnostics ****************************************/

static SourceLoc *CurLoc(void)
{
	return G.loc ? G.loc : Cg->tokenLoc;
}

static void NotYet(const char *what)
{
	SemanticError(CurLoc(), ERROR_S_RSX_VP_NOT_YET, what);
	G.failed = 1;
}

static void Internal(const char *what)
{
	InternalError(CurLoc(), ERROR_S_RSX_VP_INTERNAL, what);
	G.failed = 1;
}

static void NotYetOp(const char *what, int op)
{
	char buf[128];

	snprintf(buf, sizeof(buf), "%s \"%s\"", what, opcode_name[op]);
	NotYet(buf);
}

/***************************************** Types ********************************************/

/* Number of elements of a scalar or vector type, 0 for anything else. */
static int TypeLen(const Type *t)
{
	int len;

	if(IsScalar(t))
		return 1;
	if(IsVector(t, &len))
		return len;
	return 0;
}

/* float, half and fixed: all computed in float registers */
static int IsFloatLikeBase(int base)
{
	return base == TYPE_BASE_FLOAT || base == TYPE_BASE_CFLOAT || base == TYPE_BASE_HALF ||
		   base == TYPE_BASE_FIXED;
}

/* Number of float4 registers a value of this type occupies. */
static int RegsForType(const Type *t)
{
	int len, len2;

	if(IsScalar(t) || IsVector(t, &len))
		return 1;
	if(IsMatrix(t, &len, &len2))
		return len2;
	if(IsArray(t))
		return t->arr.numels * RegsForType(t->arr.eltype);
	return 0;
}

/************************************** Variables *******************************************/

static int ConstValues(expr *e, float *val);

/* Places a const table (a const array initialized with constants) in literal registers, one
   element per register so it can be indexed through A0. Returns its first register. */
static int PlaceTable(expr *list)
{
	PoolReg *p;
	int first = G.npool, i, n;
	float val[4];

	for(; list; list = list->bin.right) {
		if(G.npool == G.maxpool) {
			G.maxpool = G.maxpool ? G.maxpool * 2 : 16;
			G.pool = (PoolReg *) realloc(G.pool, G.maxpool * sizeof(PoolReg));
		}
		p = &G.pool[G.npool++];
		memset(p, 0, sizeof(*p));
		n = ConstValues(list->bin.left, val);
		for(i = 0; i < n; i++)
			p->v[i] = val[i];
		p->n = n;	/* literals may share the free components */
		if(!G.fp && !G.poolFull && G.firstConst + G.npool > RSX_VP_MAX_CONSTANTS && G.loc) {
			G.poolFullLoc = *G.loc;
			G.poolFull = 1;
		}
	}
	return G.firstConst + first;
}

/* The first register of v's table: another variable's, if that is the same table (each call of a
   function inlined has its own variable). */
static int TableHome(VarInfo *v)
{
	VarInfo *w;

	for(w = G.vars; w; w = w->next)
		if(w != v && w->sym->kind == VARIABLE_S && w->homeIndex >= 0 && w->homeKind == RK_CONST && w->hasHome &&
		   w->sym->details.var.consttable == v->sym->details.var.consttable)
			return w->homeIndex;
	return PlaceTable(v->sym->details.var.consttable);
}

static void ClassifyVar(VarInfo *v)
{
	slHAL *hal = Cg->theHAL;
	Binding *b;
	int regno;

	v->cls = VC_LOCAL;
	if(v->member) {
		v->type = v->member->type;
		b = v->member->details.var.bind;
		if(v->sym == hal->varyingIn || v->sym == hal->varyingOut) {
			if(!b || b->none.kind != BK_CONNECTOR) {
				v->cls = VC_UNSUPPORTED;
			} else if(v->sym == hal->varyingIn) {
				v->cls = VC_INPUT;
				v->hasHome = 1;
				v->homeKind = RK_INPUT;
				v->homeIndex = b->conn.regno;
				/* FOGFRAC: the fog fraction, f[FOGC].y (the reference compiler's binding) */
				if(G.fp && b->conn.regno == REG_FPIN_FOGC && !strcmp(GetAtomString(atable, b->none.lname), "FOGFRAC"))
					v->homeComp = 1;
			} else {
				v->cls = VC_OUTPUT;
				v->hasHome = 1;
				v->homeKind = RK_OUTPUT;
				regno = b->conn.regno;
				if(G.fp) {
					v->homeIndex = regno;
					v->homeComp = regno == REG_FPOUT_DEPTH ? RSX_FP_DEPTH_COMPONENT : 0;
				} else if(regno >= REG_V2FR_CLP0) {
					v->homeIndex = RSX_VP_CLP_HWREG(regno - REG_V2FR_CLP0);
					v->homeComp = RSX_VP_CLP_COMPONENT(regno - REG_V2FR_CLP0);
				} else if(regno == REG_V2FR_TEX9) {
					v->homeIndex = RSX_VP_TEX9_HWREG;
				} else {
					v->homeIndex = regno;
					v->pointSize = regno == REG_V2FR_PSIZ;
				}
				/* a vector on a one-component output lies over the register from x: the element
				   in that component is written, element 0 if the vector is shorter (as the
				   reference compiler does) */
				if(!G.fp && TypeLen(v->type) > 1 &&
				   (regno >= REG_V2FR_CLP0 || regno == REG_V2FR_FOGC || regno == REG_V2FR_PSIZ))
					v->oneElem = (v->homeComp < TypeLen(v->type) ? v->homeComp : 0) + 1;
			}
		}
	} else {
		v->type = v->sym->type;
		b = v->sym->details.var.bind;
		if(v->sym->kind == VARIABLE_S && v->sym->details.var.consttable) {
			v->cls = VC_UNIFORM;	/* read-only constant registers, like a uniform array */
			v->hasHome = 1;
			v->homeKind = RK_CONST;
			v->homeIndex = G.tablesPlaced ? TableHome(v) : -1;	/* (PlaceTables) */
		} else if(b && (b->none.properties & BIND_UNIFORM)) {
			if(b->none.kind == BK_TEXUNIT) {
				v->cls = VC_SAMPLER;
				v->homeIndex = b->texunit.unitno;
			} else if(b->none.kind == BK_REGARRAY && b->reg.rname == G.cAtom) {
				v->cls = VC_UNIFORM;
				v->hasHome = 1;
				v->homeKind = RK_CONST;
				v->homeIndex = b->reg.regno;
			} else {
				v->cls = VC_UNSUPPORTED;
			}
		}
	}
	v->nregs = RegsForType(v->type);
}

static VarInfo *GetVar(Symbol *sym, Symbol *member)
{
	VarInfo *v, **list;

	list = &G.varHash[(((size_t) sym >> 4) ^ ((size_t) sym >> 12) ^ ((size_t) member >> 5)) & 1023];
	for(v = *list; v; v = v->hnext) {
		if(v->sym == sym && v->member == member)
			return v;
	}
	v = (VarInfo *) calloc(1, sizeof(VarInfo));
	v->sym = sym;
	v->member = member;
	v->first = v->last = v->lastDef = -1;
	ClassifyVar(v);
	v->next = G.vars;
	G.vars = v;
	v->hnext = *list;
	*list = v;
	return v;
}

static VarInfo *Resolve(VarInfo *v)
{
	while(v && v->alias)
		v = v->alias;
	return v;
}

static VarInfo *NodeVersion(expr *e);

/* The variable named by a plain reference "x" or "s.m", or NULL. Ignores versions. */
static VarInfo *PlainRefBase(expr *e)
{
	expr *l, *r;

	if(!e)
		return NULL;
	if(e->common.kind == SYMB_N && e->sym.op == VARIABLE_OP && e->sym.symbol->kind == VARIABLE_S)
		return GetVar(e->sym.symbol, NULL);
	if(e->common.kind == BINARY_N && e->bin.op == MEMBER_SELECTOR_OP) {
		l = e->bin.left;
		r = e->bin.right;
		if(l->common.kind == SYMB_N && l->sym.op == VARIABLE_OP &&
		   r->common.kind == SYMB_N && r->sym.op == MEMBER_OP)
			return GetVar(l->sym.symbol, r->sym.symbol);
	}
	return NULL;
}

/* The variable, or the version of it, that a plain reference "x" or "s.m" names, or NULL. */
static VarInfo *PlainRef(expr *e)
{
	VarInfo *v;

	if(!e)
		return NULL;
	if(G.nodeVerCount && (v = NodeVersion(e)) != NULL)
		return v;
	return PlainRefBase(e);
}

/* The variable an lvalue writes to: strips swizzles, write masks and constant indexing. */
static VarInfo *LValueBase(expr *e)
{
	while(e) {
		if(e->common.kind == UNARY_N && (e->un.op == SWIZZLE_Z_OP || e->un.op == SWIZMAT_Z_OP))
			e = e->un.arg;
		else if(e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP)
			e = e->bin.left;
		else
			return PlainRef(e);
	}
	return NULL;
}

static int IsAssignOp(int op)
{
	return op == ASSIGN_OP || op == ASSIGN_V_OP || op == ASSIGN_GEN_OP || op == ASSIGN_MASKED_KV_OP;
}

static int IsCondAssignOp(int op)
{
	return op == ASSIGN_COND_OP || op == ASSIGN_COND_V_OP || op == ASSIGN_COND_SV_OP ||
		   op == ASSIGN_COND_GEN_OP;
}

static void NoteRef(VarInfo *v, int s, int isDef)
{
	v = Resolve(v);
	if(isDef) {
		v->defs++;
		v->lastDef = s;
	} else {
		v->uses++;
	}
	if(G.info[s].depth > 0)
		v->inLoop = 1;
	if(G.info[s].loopDepth > 0)
		v->inRealLoop = 1;
	if(v->first < 0)
		v->first = s;
	v->last = s;
}

static void ScanExpr(expr *e, int s);

static void ScanLValue(expr *e, int s)
{
	VarInfo *v;

	if(!e)
		return;
	if((v = PlainRef(e)) != NULL) {
		NoteRef(v, s, 1);
	} else if(e->common.kind == UNARY_N && (e->un.op == SWIZZLE_Z_OP || e->un.op == SWIZMAT_Z_OP)) {
		ScanLValue(e->un.arg, s);
	} else if(e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP) {
		ScanLValue(e->bin.left, s);
		ScanExpr(e->bin.right, s);
	} else {
		ScanExpr(e, s);
	}
}

static void ScanExpr(expr *e, int s)
{
	VarInfo *v;

	if(!e)
		return;
	if((v = PlainRef(e)) != NULL) {
		NoteRef(v, s, 0);
		v = Resolve(v);
		if(v->subst)
			ScanExpr(v->subst, s);
		return;
	}
	switch(e->common.kind) {
	case UNARY_N:
		ScanExpr(e->un.arg, s);
		break;
	case BINARY_N:
		if(IsAssignOp(e->bin.op)) {
			ScanLValue(e->bin.left, s);
			ScanExpr(e->bin.right, s);
		} else if(e->bin.op == FUN_BUILTIN_OP || e->bin.op == FUN_CALL_OP) {
			ScanExpr(e->bin.right, s);
		} else {
			ScanExpr(e->bin.left, s);
			ScanExpr(e->bin.right, s);
		}
		break;
	case TRINARY_N:
		if(IsCondAssignOp(e->tri.op))
			ScanLValue(e->tri.arg1, s);
		else
			ScanExpr(e->tri.arg1, s);
		ScanExpr(e->tri.arg2, s);
		ScanExpr(e->tri.arg3, s);
		break;
	default:
		break;
	}
}

/**************************************** Versions ********************************************/

/*
 * The code is straight-line, so every assignment of a whole local ("x = e;") starts a new value
 * that does not depend on the old one. RenameVersions gives each such value its own VarInfo, so
 * the allocator can put it in a different register and "x = f(x)" needs no copy. Writes to part
 * of a local ("x.y = e;", conditional writes) continue the current version.
 */

static unsigned int NodeHash(expr *e)
{
	return (unsigned int) (((size_t) e >> 3) * 2654435761u);
}

static VarInfo *NodeVersion(expr *e)
{
	unsigned int h;

	if(!G.nodeVerCap)
		return NULL;
	for(h = NodeHash(e) & (G.nodeVerCap - 1); G.nodeVer[h].node; h = (h + 1) & (G.nodeVerCap - 1)) {
		if(G.nodeVer[h].node == e)
			return G.nodeVer[h].v;
	}
	return NULL;
}

static void SetNodeVersion(expr *e, VarInfo *v)
{
	NodeVer *old;
	unsigned int h;
	int i, cap;

	if(2 * (G.nodeVerCount + 1) > G.nodeVerCap) {
		old = G.nodeVer;
		cap = G.nodeVerCap;
		G.nodeVerCap = cap ? cap * 2 : 256;
		G.nodeVer = (NodeVer *) calloc(G.nodeVerCap, sizeof(NodeVer));
		G.nodeVerCount = 0;
		for(i = 0; i < cap; i++) {
			if(old[i].node)
				SetNodeVersion(old[i].node, old[i].v);
		}
		free(old);
	}
	for(h = NodeHash(e) & (G.nodeVerCap - 1); G.nodeVer[h].node; h = (h + 1) & (G.nodeVerCap - 1)) {
		if(G.nodeVer[h].node == e) {
			if(G.nodeVer[h].v != v) {		/* node shared between versions */
				(v->base ? v->base : v)->noRename = 1;
				G.renameConflict = 1;
			}
			return;
		}
	}
	G.nodeVer[h].node = e;
	G.nodeVer[h].v = v;
	G.nodeVerCount++;
}

static void RenameRef(expr *e, VarInfo *b, int fullDef)
{
	VarInfo *ver;
	int len, len2;

	if(b->cls != VC_LOCAL || b->noRename)
		return;
	if((b->nregs != 1 || TypeLen(b->type) == 0) && !IsMatrix(b->type, &len, &len2))
		return;						/* arrays and structs keep one register range */
	/* inside a loop a definition updates the version live at the loop, which the next iteration
	   and the code after the loop read */
	if(fullDef && !G.renameInLoop) {
		ver = (VarInfo *) calloc(1, sizeof(VarInfo));
		*ver = *b;
		ver->base = b;
		ver->curVer = NULL;
		ver->next = G.vars;
		G.vars = ver;
		b->curVer = ver;
	}
	SetNodeVersion(e, b->curVer ? b->curVer : b);
}

static void RenameExpr(expr *e);

static void RenameLValue(expr *e, int fullDef)
{
	VarInfo *b;

	if(!e)
		return;
	if((b = PlainRefBase(e)) != NULL) {
		RenameRef(e, b, fullDef);
	} else if(e->common.kind == UNARY_N && (e->un.op == SWIZZLE_Z_OP || e->un.op == SWIZMAT_Z_OP)) {
		RenameLValue(e->un.arg, 0);
	} else if(e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP) {
		RenameLValue(e->bin.left, 0);
		RenameExpr(e->bin.right);
	} else {
		RenameExpr(e);
	}
}

static void RenameExpr(expr *e)
{
	VarInfo *b;
	int op;

	if(!e)
		return;
	if((b = PlainRefBase(e)) != NULL) {
		RenameRef(e, b, 0);
		return;
	}
	switch(e->common.kind) {
	case UNARY_N:
		RenameExpr(e->un.arg);
		break;
	case BINARY_N:
		op = e->bin.op;
		if(IsAssignOp(op)) {
			RenameExpr(e->bin.right);		/* reads the old version */
			RenameLValue(e->bin.left, op != ASSIGN_MASKED_KV_OP);
		} else if(op == FUN_BUILTIN_OP || op == FUN_CALL_OP) {
			RenameExpr(e->bin.right);
		} else {
			RenameExpr(e->bin.left);
			RenameExpr(e->bin.right);
		}
		break;
	case TRINARY_N:
		RenameExpr(e->tri.arg2);
		RenameExpr(e->tri.arg3);
		if(IsCondAssignOp(e->tri.op))
			RenameLValue(e->tri.arg1, 0);
		else
			RenameExpr(e->tri.arg1);
		break;
	default:
		break;
	}
}

static void RenameVersions(void)
{
	VarInfo *v, **link;
	int s;

	do {
		/* drop the versions of an earlier attempt */
		for(link = &G.vars; *link; ) {
			v = *link;
			if(v->base) {
				*link = v->next;
				free(v);
			} else {
				v->curVer = NULL;
				link = &v->next;
			}
		}
		free(G.nodeVer);
		G.nodeVer = NULL;
		G.nodeVerCap = G.nodeVerCount = 0;
		G.renameConflict = 0;
		for(s = 0; s < G.nstmts; s++) {
			G.renameInLoop = G.info[s].depth > 0;
			if(!G.removed[s] && G.stmts[s]->commonst.kind == EXPR_STMT)
				RenameExpr(G.stmts[s]->exprst.exp);
		}
		G.renameInLoop = 0;
	} while(G.renameConflict);
}

static int ReadsVar(expr *e, VarInfo *v);
static expr *StmtExpr(int s);

/* The flattened-if condition "c" or "!c" with c a plain variable: sets *v and *neg. */
static int CondVar(expr *e, VarInfo **v, int *neg)
{
	*neg = 0;
	if(e && e->common.kind == UNARY_N && e->un.op == BNOT_OP) {
		*neg = 1;
		e = e->un.arg;
	}
	*v = PlainRefBase(e);
	return *v != NULL;
}

/* Does statement expression e read v (a partial write reads the rest of it)? */
static int StmtReads(expr *e, VarInfo *v)
{
	if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op)) {
		if(ReadsVar(e->bin.right, v))
			return 1;
		if(PlainRefBase(e->bin.left) == v)
			return e->bin.op == ASSIGN_MASKED_KV_OP;
		return ReadsVar(e->bin.left, v);
	}
	return ReadsVar(e, v);			/* conditional writes read the old value */
}

/*
 * A flattened if turns "x = e" into "x@@(c) = e" even where x is a local of the if's body, so
 * the old value of x is kept for nothing. Making the write unconditional changes x only where c
 * is false; that is seen if some later statement reads x before x is assigned as a whole again,
 * unless the statement runs only where x does not hold that value: it is a conditional write
 * under c, or under the condition c' of a later conditional write of x (where c' is true, that
 * write replaced the value). Conditions are plain variables or their negation, valid until the
 * variable is assigned again. The write may read x itself ("x@@(c) = x + t": where c is false
 * it computes a value nothing reads); for such a write, once writes under c and under !c have
 * both replaced x, nothing later sees it (for others that only adds copies). Runs before RenameVersions, so a write made unconditional starts a new
 * version, and "x = 0; x@@(c) = x + t0; ...; x@@(!c) = e" becomes "x = t0; ...; x@@(!c) = e".
 */
#define MAX_GUARDS 8

static int ConstEval(expr *e, float *val);
static int ConstBools(expr *e, float *val);
static int ConstIndex(expr *e, int *idx);

/* Is the value of c at statement s a constant ("$if1_1 = b" with "b = false" before)? Such a
   condition is folded later: writes under it that read their variable are left as they are,
   or a branch that folds away would be computed. */
static int ConstAt(VarInfo *c, int s)
{
	expr *f, *r;
	float val[4];
	VarInfo *v;
	int t, depth = 0;

	while(c && c->cls == VC_LOCAL && depth++ < 8) {
		for(t = s - 1; t >= 0; t--) {
			f = G.removed[t] || G.info[t].kind != SK_STMT ? NULL : StmtExpr(t);
			if(f && f->common.kind == TRINARY_N && IsCondAssignOp(f->tri.op) && LValueBase(f->tri.arg1) == c)
				return 0;
			if(f && f->common.kind == BINARY_N && IsAssignOp(f->bin.op) && LValueBase(f->bin.left) == c)
				break;
		}
		if(t < 0 || PlainRefBase(f->bin.left) != c || f->bin.op == ASSIGN_MASKED_KV_OP)
			return 0;
		r = f->bin.right;
		if(r->common.kind == CONST_N || ConstEval(r, val) > 0)
			return 1;
		v = PlainRefBase(r);
		if(!v)
			return 0;
		c = v;
		s = t;
	}
	return 0;
}

static int Assigns(expr *e, VarInfo *v);

/* Is statement s inside a loop? */
static int InLoop(int s)
{
	int i;

	for(i = 0; i < G.nloops; i++) {
		if(G.loops[i].top <= s && s <= G.loops[i].bottom)
			return 1;
	}
	return 0;
}

/* Is v read or written at or after statement t (branch conditions, discards and returns too)? */
static int MentionedFrom(int t, VarInfo *v)
{
	stmt *st;
	expr *e;

	for(; t < G.nstmts; t++) {
		if(G.removed[t])
			continue;
		st = G.stmts[t];
		if(st->commonst.kind == EXPR_STMT) {
			e = st->exprst.exp;
			if(e && (ReadsVar(e, v) || Assigns(e, v)))
				return 1;
		} else if(st->commonst.kind == DISCARD_STMT) {
			if(ReadsVar(st->discardst.cond, v))
				return 1;
		} else if(st->commonst.kind == RETURN_STMT) {
			if(st->returnst.exp && ReadsVar(st->returnst.exp, v))
				return 1;
		} else if(st->commonst.kind != COMMENT_STMT) {
			return 1;
		}
	}
	return 0;
}

/* UncondLocalWrites: the first and the last statement naming a symbol (its tempptr: 1 + the index here). */
typedef struct Mention { int first, last; } Mention;
static Mention *mentions;
static int nmentions, maxmentions;

/* Notes statement s in the symbols e names (s -1: forgets what is noted there). */
static void NoteMentions(expr *e, int s)
{
	Mention *m;

	if(!e)
		return;
	switch(e->common.kind) {
	case SYMB_N:
		if(s < 0) {
			e->sym.symbol->tempptr = NULL;
			break;
		}
		if(!e->sym.symbol->tempptr) {
			if(nmentions == maxmentions) {
				maxmentions = maxmentions ? maxmentions * 2 : 256;
				mentions = (Mention *) realloc(mentions, maxmentions * sizeof(*mentions));
			}
			mentions[nmentions++].first = s;
			e->sym.symbol->tempptr = (void *) (size_t) nmentions;
		}
		m = &mentions[(size_t) e->sym.symbol->tempptr - 1];
		m->last = s;
		break;
	case UNARY_N:
		NoteMentions(e->un.arg, s);
		break;
	case BINARY_N:
		NoteMentions(e->bin.left, s);
		NoteMentions(e->bin.right, s);
		break;
	case TRINARY_N:
		NoteMentions(e->tri.arg1, s);
		NoteMentions(e->tri.arg2, s);
		NoteMentions(e->tri.arg3, s);
		break;
	default:
		break;
	}
}

static int IsStraightStmt(int s)
{
	return G.info[s].kind == SK_STMT && G.stmts[s]->commonst.kind == EXPR_STMT;
}

/* What becomes of a value x holds only where the conditions gv[0..ng) (negated: gneg) do not: */
enum { UNCOND_SEEN, UNCOND_REPLACED, UNCOND_THERE };	/* something reads it; x is written anew; neither, up to the end */

/* in statements t to end, or up to control flow (*at: where it stopped). both: replaced also once x is
   written both under gv[0] and under its negation. */
static int UncondFate(VarInfo *x, int t, int end, VarInfo **gv, int *gneg, int ng, int both, int *at)
{
	int last = mentions[(size_t) x->sym->tempptr - 1].last, i, neg, guarded;
	VarInfo *w, *c;
	expr *f;

	for(; t < end; t++) {
		if(G.removed[t])
			continue;
		if(!IsStraightStmt(t))
			break;
		f = G.stmts[t]->exprst.exp;
		if(!f || t > last)
			continue;		/* (past the last statement naming x only control flow counts) */
		w = NULL;
		if(f->common.kind == BINARY_N && IsAssignOp(f->bin.op))
			w = LValueBase(f->bin.left);
		else if(f->common.kind == TRINARY_N && IsCondAssignOp(f->tri.op))
			w = LValueBase(f->tri.arg1);
		guarded = 0;
		if(f->common.kind == TRINARY_N && IsCondAssignOp(f->tri.op) && CondVar(f->tri.arg2, &c, &neg)) {
			for(i = 0; i < ng; i++) {
				if(gv[i] == c && gneg[i] == neg)
					guarded = 1;
			}
			if(!guarded && w == x && PlainRefBase(f->tri.arg1) == x && !ReadsVar(f->tri.arg3, x) &&
			   c != x && ng < MAX_GUARDS) {
				gv[ng] = c;		/* where c holds, x no longer has the value */
				gneg[ng++] = neg;
				guarded = 1;
			}
		}
		if(!guarded) {
			if(StmtReads(f, x))
				return UNCOND_SEEN;
			if(w == x && f->common.kind == BINARY_N && f->bin.op != ASSIGN_MASKED_KV_OP &&
			   PlainRefBase(f->bin.left) == x)
				return UNCOND_REPLACED;		/* assigned as a whole */
		}
		if(w) {
			for(i = 0; i < ng; i++) {
				if(gv[i] == w)
					gv[i] = NULL;	/* the condition changes */
			}
		}
		for(i = 1; both && i < ng && !(gv[i] && gv[i] == gv[0] && gneg[i] != gneg[0]); i++)
			;
		if(both && i < ng)
			return UNCOND_REPLACED;		/* replaced where c holds and where it does not */
	}
	*at = t;
	return UNCOND_THERE;
}

static void UncondLocalWrites(void)
{
	VarInfo *x, *c, *gv[MAX_GUARDS];
	expr *e;
	int s, t, neg, gneg[MAX_GUARDS], i, len, selfRead, fate, top = 0;

	mentions = NULL;
	nmentions = maxmentions = 0;
	for(t = 0; t < 2; t++) {
		for(s = 0; s < G.nstmts; s++) {
			stmt *st = G.stmts[s];

			if(G.removed[s])
				continue;
			NoteMentions(st->commonst.kind == EXPR_STMT ? st->exprst.exp :
						 st->commonst.kind == DISCARD_STMT ? st->discardst.cond :
						 st->commonst.kind == RETURN_STMT ? st->returnst.exp : NULL, t ? s : -1);
		}
	}
	for(s = 0; s < G.nstmts; s++) {		/* top: where the straight run s is in begins */
		e = StmtExpr(s);
		if(!G.removed[s] && !IsStraightStmt(s))
			top = s + 1;
		if(!e || G.info[s].kind != SK_STMT || e->common.kind != TRINARY_N ||
		   (e->tri.op != ASSIGN_COND_OP && e->tri.op != ASSIGN_COND_SV_OP && e->tri.op != ASSIGN_COND_GEN_OP))
			continue;
		x = PlainRefBase(e->tri.arg1);
		if(x && x->nregs == 1 && e->tri.op != ASSIGN_COND_GEN_OP) {
			if((len = TypeLen(x->type)) < 1 || len > 4)
				continue;
		} else if(x && e->tri.op == ASSIGN_COND_GEN_OP) {
			if(!IsMatrix(x->type, &len, &i))
				continue;		/* a matrix copied as a whole */
		} else if(e->tri.op != ASSIGN_COND_GEN_OP && e->tri.arg1->common.kind == BINARY_N &&
				  e->tri.arg1->bin.op == ARRAY_INDEX_OP && ConstIndex(e->tri.arg1->bin.right, &i) &&
				  (x = PlainRefBase(e->tri.arg1->bin.left)) != NULL && IsMatrix(x->type, &len, &i)) {
			/* a row of a matrix ("m[1]@@(c) = r"): only that row changes where c is false */
		} else {
			continue;
		}
		if(!x || x->cls != VC_LOCAL || !CondVar(e->tri.arg2, &c, &neg) || c == x || ReadsVar(e->tri.arg2, x) ||
		   (ReadsVar(e->tri.arg3, x) && ConstAt(c, s)))
			continue;
		gv[0] = c;
		gneg[0] = neg;
		selfRead = ReadsVar(e->tri.arg3, x);
		fate = UncondFate(x, s + 1, G.nstmts, gv, gneg, 1, selfRead, &t);
		if(fate == UNCOND_THERE && t < G.nstmts) {
			/* control flow */
			const Mention *m = &mentions[(size_t) x->sym->tempptr - 1];

			if(m->last < t && m->first >= top) {
				/* x is mentioned in this straight run alone: in a loop, the next to come to x is the
				   run from its top again, up to this write (which does not read it either) */
				if(InLoop(s))
					fate = UncondFate(x, top, s, gv, gneg, 0, 0, &t);
				if(fate == UNCOND_THERE && InLoop(s) && selfRead)
					fate = UNCOND_SEEN;
			} else if(InLoop(s) || MentionedFrom(t, x)) {
				/* outside loops: unless x is not mentioned from here on (the copies of a flattened if
				   before a branch or inside one) */
				fate = UNCOND_SEEN;
			}
		}
		if(fate == UNCOND_SEEN)
			continue;
		G.stmts[s]->exprst.exp = (expr *) NewBinopSubNode(e->tri.op == ASSIGN_COND_OP ? ASSIGN_OP :
														   e->tri.op == ASSIGN_COND_GEN_OP ? ASSIGN_GEN_OP : ASSIGN_V_OP,
														   e->tri.subop, e->tri.arg1, e->tri.arg3);
		G.stmts[s]->exprst.exp->bin.type = e->tri.type;
	}
	free(mentions);
	mentions = NULL;
}

/*
 * Fragment programs: "if(a) x = p; else if(b) x = q; else x = r;" flattened computes conditions of its own
 * for the inner branches: "x@@(a) = p; t = !a && b; x@@(t) = q; t = !a && !b; x@@(t) = r". With the write
 * under a last, b and !b do for the others: what they write where a holds is replaced. So also for an if
 * in the first branch ("t = a && b"), whose x the other branch writes after it anyway. Every variable
 * written under t has to be written so under the other condition, or be named nowhere else.
 */
enum { MAX_CHAIN_VARS = 16, MAX_CHAIN_CONDS = 32 };

/* Is v a condition the flattening of ifs made? */
static int IsIfCond(const VarInfo *v)
{
	return v && v->cls == VC_LOCAL && !strncmp(GetAtomString(atable, v->sym->name), "$if", 3);
}

/* "t = g && q", g and q conditions or their negations: t; else NULL. */
static VarInfo *ChainCond(int s, VarInfo **g, int *gneg, expr **q)
{
	expr *e = G.removed[s] || !IsStraightStmt(s) ? NULL : G.stmts[s]->exprst.exp;
	VarInfo *t, *v;
	int neg;

	if(!e || e->common.kind != BINARY_N || e->bin.op != ASSIGN_OP || e->bin.right->common.kind != BINARY_N ||
	   e->bin.right->bin.op != BAND_OP || !IsIfCond(t = PlainRefBase(e->bin.left)))
		return NULL;
	e = e->bin.right;
	if(!CondVar(e->bin.left, g, gneg) || !CondVar(e->bin.right, &v, &neg) ||
	   !IsIfCond(*g) || !IsIfCond(v) || *g == t || v == t || *g == v)
		return NULL;
	*q = e->bin.right;
	return t;
}

/* Puts q for every read of t in *pe. */
static void PutCond(expr **pe, VarInfo *t, expr *q)
{
	expr *e = *pe;

	if(!e)
		return;
	if(PlainRefBase(e) == t) {
		*pe = DupExpr(q);
		return;
	}
	switch(e->common.kind) {
	case UNARY_N:
		PutCond(&e->un.arg, t, q);
		if(e->un.op == BNOT_OP && e->un.arg->common.kind == UNARY_N && e->un.arg->un.op == BNOT_OP)
			*pe = e->un.arg->un.arg;
		break;
	case BINARY_N:
		if(!IsAssignOp(e->bin.op))
			PutCond(&e->bin.left, t, q);
		PutCond(&e->bin.right, t, q);
		break;
	case TRINARY_N:
		if(!IsCondAssignOp(e->tri.op))
			PutCond(&e->tri.arg1, t, q);
		PutCond(&e->tri.arg2, t, q);
		PutCond(&e->tri.arg3, t, q);
		break;
	default:
		break;
	}
}

/* Is statement s "x@@(c) = e" for all of x, c (negated: neg) the condition, e not reading x? */
static int WritesUnder(int s, VarInfo *x, VarInfo *c, int neg)
{
	expr *e = StmtExpr(s);
	VarInfo *v;
	int n;

	return e && e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op) && e->tri.op != ASSIGN_COND_V_OP &&
		   PlainRefBase(e->tri.arg1) == x && CondVar(e->tri.arg2, &v, &n) && v == c && n == neg && !ReadsVar(e->tri.arg3, x);
}

/* Is anything e reads assigned in statements a to b? */
static int ReadsAssigned(expr *e, int a, int b)
{
	expr *f;
	VarInfo *v;

	for(; a <= b; a++)
		if((f = StmtExpr(a)) != NULL) {
			v = f->common.kind == TRINARY_N && IsCondAssignOp(f->tri.op) ? LValueBase(f->tri.arg1) :
				f->common.kind == BINARY_N && IsAssignOp(f->bin.op) ? LValueBase(f->bin.left) : NULL;
			if(!v || ReadsVar(e, v))
				return 1;
		}
	return 0;
}

static int ReadsAnyCond(expr *e, VarInfo **conds, int n)
{
	while(n-- > 0)
		if(ReadsVar(e, conds[n]))
			return 1;
	return 0;
}

/* The chain whose first "t = g && q" is statement s. Returns whether it was rewritten. */
static int ChainedIf(int s)
{
	VarInfo *g, *g2, *t, *v, *w, *own, *vars[MAX_CHAIN_VARS], *conds[MAX_CHAIN_CONDS], *in[MAX_CHAIN_CONDS];
	expr *q, *e;
	int gneg, neg, i, k, n, nvars = 0, nconds = 1, nin = 1, end = s, stop, defs = 1, move[MAX_CHAIN_VARS];

	if(!(t = ChainCond(s, &g, &gneg, &q)))
		return 0;
	CondVar(q, &w, &neg);
	own = w && !strncmp(GetAtomString(atable, w->sym->name), "$iflocal", 8) ? w : NULL;	/* (a bool of the source may be read elsewhere) */
	conds[0] = in[0] = t;
	/* What runs only where g holds, up to end: writes under t or conditions made from it (in), or under g.
	   conds: every condition set there. */
	for(i = s + 1; i < G.nstmts; i++) {
		if(G.removed[i])
			continue;
		if(!IsStraightStmt(i))
			break;
		if(!(e = G.stmts[i]->exprst.exp))
			continue;
		if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op)) {
			v = PlainRefBase(e->bin.left);
			if(!IsIfCond(v) || v == g)
				break;
			if(v == t) {
				if(ChainCond(i, &g2, &neg, &q) != t || g2 != g || neg != gneg)
					break;
				CondVar(q, &w, &neg);
				end = i;
				defs++;
				continue;
			}
			if(ReadsVar(e->bin.right, t) && !w)
				return 0;
			if(strncmp(GetAtomString(atable, v->sym->name), "$iflocal", 8)) {
				expr *b = e->bin.right;

				if(b->common.kind != BINARY_N || b->bin.op != BAND_OP || !CondVar(b->bin.left, &g2, &neg))
					break;
				for(k = 0; k < nin && (in[k] != g2 || neg); k++)
					;
				if(k == nin && (g2 != g || neg != gneg))
					break;			/* another if */
				for(k = 0; k < nin && in[k] != v; k++)
					;
				if(k == MAX_CHAIN_CONDS)
					return 0;
				if(k == nin)
					in[nin++] = v;
			}
			if(ReadsAnyCond(e->bin.right, conds, nconds))
				end = i;
			for(k = 0; k < nconds && conds[k] != v; k++)
				;
			if(k == MAX_CHAIN_CONDS)
				return 0;
			if(k == nconds)
				conds[nconds++] = v;
			if(v == w)
				w = NULL;		/* q's own condition changes: t is not q from here on */
			continue;
		}
		if(e->common.kind != TRINARY_N || !IsCondAssignOp(e->tri.op) || !(v = LValueBase(e->tri.arg1)) || IsIfCond(v) ||
		   ReadsVar(e->tri.arg1, t) || ReadsVar(e->tri.arg3, t))
			break;
		if(CondVar(e->tri.arg2, &g2, &neg) && g2 == g) {
			if(neg != gneg)
				break;			/* the other branch */
			continue;
		}
		if(!ReadsAnyCond(e->tri.arg2, in, nin))
			break;				/* behind the if */
		if(ReadsVar(e->tri.arg2, t) && !w)
			return 0;
		for(k = 0; k < nvars && vars[k] != v; k++)
			;
		if(k == MAX_CHAIN_VARS)
			return 0;
		if(k == nvars)
			vars[nvars++] = v;
		end = i;
	}
	if(!nvars)
		return 0;
	/* one inner branch, and g tested just before for a write of its own: g && q comes from that test */
	for(i = s - 1; defs == 1 && i >= 0 && (G.removed[i] || IsStraightStmt(i)); i--) {
		if(!(e = StmtExpr(i)))
			continue;
		if(Assigns(e, g))
			break;
		if(e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op) && CondVar(e->tri.arg2, &g2, &neg) && g2 == g && neg == gneg)
			return 0;
	}
	/* none of the conditions is read after, before it is set again */
	for(stop = end + 1; stop < G.nstmts && nconds; stop++) {
		if(G.removed[stop])
			continue;
		if(G.stmts[stop]->commonst.kind == DISCARD_STMT) {
			if(ReadsAnyCond(G.stmts[stop]->discardst.cond, conds, nconds))
				return 0;
			continue;
		}
		if(!IsStraightStmt(stop))
			return 0;
		if(!(e = StmtExpr(stop)))
			continue;
		if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op) && (v = PlainRefBase(e->bin.left)) != NULL) {
			if(ReadsAnyCond(e->bin.right, conds, nconds))
				return 0;
			for(k = 0; k < nconds; k++)
				if(conds[k] == v) {
					conds[k] = conds[--nconds];
					break;
				}
		} else if(ReadsAnyCond(e, conds, nconds))
			return 0;
	}
	for(k = 0; k < nvars; k++) {
		v = vars[k];
		move[k] = -1;
		/* written under the other condition after them, with no read before that */
		for(i = end + 1; i < G.nstmts && (G.removed[i] || IsStraightStmt(i)); i++) {
			if(G.removed[i] || !(e = StmtExpr(i)))
				continue;
			if(WritesUnder(i, v, g, !gneg))
				break;
			if(ReadsVar(e, v) || Assigns(e, v) || Assigns(e, g)) {
				i = G.nstmts;
				break;
			}
		}
		if(i < G.nstmts && IsStraightStmt(i) && !G.removed[i])
			continue;
		/* or before them, to go after them (this if's own condition, read under g only, may read v) */
		for(n = 0, i = s - 1; i >= 0 && (G.removed[i] || IsStraightStmt(i)); i--) {
			if(G.removed[i] || !(e = StmtExpr(i)))
				continue;
			if(WritesUnder(i, v, g, !gneg)) {
				move[k] = i;
				break;
			}
			if(!n && own && Assigns(e, own))
				n = 1;
			else if(ReadsVar(e, v))
				break;
			if(Assigns(e, v) || Assigns(e, g))
				break;
		}
		if(move[k] >= 0) {
			e = StmtExpr(move[k]);
			if(ReadsAssigned(e->tri.arg3, move[k] + 1, end) || ReadsAssigned(e->tri.arg2, move[k] + 1, end))
				return 0;
			continue;
		}
		/* or named only here */
		if(InLoop(s))
			return 0;
		for(i = 0; i < G.nstmts; i++) {
			if(i == s)
				i = end + 1;
			if(i >= G.nstmts)
				break;
			if(G.removed[i])
				continue;
			if(G.stmts[i]->commonst.kind == DISCARD_STMT ? ReadsVar(G.stmts[i]->discardst.cond, v) : !IsStraightStmt(i))
				return 0;
			if((e = StmtExpr(i)) != NULL && (ReadsVar(e, v) || Assigns(e, v)))
				return 0;
		}
	}
	/* q for t */
	for(i = s; i <= end; i++) {
		expr *next;

		if(G.removed[i])
			continue;
		if(ChainCond(i, &g2, &neg, &next) == t) {
			q = next;
			G.stmts[i]->exprst.exp->bin.right = DupExpr(q);
		} else {
			PutCond(&G.stmts[i]->exprst.exp, t, q);
		}
	}
	/* the writes under the other condition, behind them in their order */
	for(;;) {
		stmt *st;
		StmtInfo info;

		for(n = -1, k = 0; k < nvars; k++)
			if(move[k] >= 0 && (n < 0 || move[k] < move[n]))
				n = k;
		if(n < 0)
			break;
		i = move[n];
		st = G.stmts[i];
		info = G.info[i];
		memmove(G.stmts + i, G.stmts + i + 1, (end - i) * sizeof(stmt *));
		memmove(G.info + i, G.info + i + 1, (end - i) * sizeof(StmtInfo));
		memmove(G.removed + i, G.removed + i + 1, end - i);
		G.stmts[end] = st;
		G.info[end] = info;
		G.removed[end] = 0;
		for(move[n] = -1, k = 0; k < nvars; k++)
			if(move[k] > i)
				move[k]--;
	}
	return 1;
}

static void ChainedIfs(void)
{
	int s;

	for(s = 1; s < G.nstmts; s++)
		ChainedIf(s);
}

/*
 * A local matrix x written whole or row by row and read only by a conditional copy "m@@(c) = x"
 * is written into m there instead: "x[k] = e" becomes "m[k]@@(c) = e", and the copy goes. An
 * inlined function's result reaches a matrix assigned in both branches of a flattened if so
 * ("m = w * B[i]" in one branch: the function's local, then its return value, then m), where
 * PropagateCopies cannot alias m, which has two writes. Only straight-line statements outside
 * loops from x's first write to the copy, none of which reads or writes m or changes c. (A plain
 * copy "m = x" starts a version of m that PropagateCopies aliases to x; written row by row, m
 * would continue the version before it.)
 */
static int Assigns(expr *e, VarInfo *v);

static int SameValueType(Type *a, Type *b);
static int StmtMentions(int u, VarInfo *v)
{
	stmt *st = G.stmts[u];
	expr *e;

	if(G.removed[u])
		return 0;
	if((e = StmtExpr(u)) != NULL)
		return ReadsVar(e, v) || Assigns(e, v);
	if(st->commonst.kind == DISCARD_STMT)
		return ReadsVar(st->discardst.cond, v);
	if(st->commonst.kind == RETURN_STMT)
		return st->returnst.exp && ReadsVar(st->returnst.exp, v);
	return st->commonst.kind != COMMENT_STMT;
}

/* "x = e" or "x[k] = e" with k constant: the statement's lvalue, row index -1 for the whole. */
static int MatrixWriteOf(expr *e, VarInfo *x, int *row)
{
	expr *l;

	if(!e || e->common.kind != BINARY_N || !IsAssignOp(e->bin.op) || e->bin.op == ASSIGN_MASKED_KV_OP)
		return 0;
	l = e->bin.left;
	if(e->bin.op == ASSIGN_GEN_OP && PlainRefBase(l) == x) {
		*row = -1;
		return 1;
	}
	return e->bin.op != ASSIGN_GEN_OP && l->common.kind == BINARY_N && l->bin.op == ARRAY_INDEX_OP &&
		   PlainRefBase(l->bin.left) == x && ConstIndex(l->bin.right, row);
}

/* After statement t, before m is assigned whole and unconditionally at t's depth again, is m
   written under a condition or at another depth (in a branch)? (Plain writes of its rows at t's
   depth do not count.) */
static int LaterCondWrite(int t, VarInfo *m)
{
	expr *f;
	int u, row;

	for(u = t + 1; u < G.nstmts; u++) {
		if(G.removed[u] || !(f = StmtExpr(u)) || !Assigns(f, m))
			continue;
		if(G.info[u].depth != G.info[t].depth || !MatrixWriteOf(f, m, &row))
			return 1;
		if(row < 0 && !ReadsVar(f->bin.right, m))
			return 0;
	}
	return 0;
}

static void CoalesceMatrixCopies(void)
{
	VarInfo *x, *m, *c;
	expr *e, *f, *lhs, *rhs, *cond, *mref;
	int t, u, first, row, neg, len, len2, mlen, mlen2, ok, plain, again = 1;

	while(again)
	for(again = 0, t = 0; t < G.nstmts; t++) {
		e = StmtExpr(t);
		if(!e || G.info[t].kind != SK_STMT)
			continue;
		if(e->common.kind == BINARY_N && e->bin.op == ASSIGN_GEN_OP) {
			/* a plain copy "m = x" where m is written again later under a condition or in a
			   branch (its version then has several writes: PropagateCopies cannot alias it) */
			lhs = e->bin.left;
			rhs = e->bin.right;
			cond = NULL;
			c = NULL;
			plain = 1;
		} else if(e->common.kind != TRINARY_N || e->tri.op != ASSIGN_COND_GEN_OP || !CondVar(e->tri.arg2, &c, &neg)) {
			continue;
		} else {
			lhs = e->tri.arg1;
			rhs = e->tri.arg3;
			cond = e->tri.arg2;
			plain = 0;
		}
		m = PlainRefBase(lhs);
		x = PlainRefBase(rhs);
		if(!m || !x || m == x || c == x || c == m || m->cls != VC_LOCAL || x->cls != VC_LOCAL ||
		   !IsMatrix(m->type, &mlen, &mlen2) || !IsMatrix(x->type, &len, &len2) || len != mlen || len2 != mlen2 ||
		   (plain && !LaterCondWrite(t, m)))
			continue;
		/* x: no mention after the copy, written only by whole or row writes before it, read nowhere */
		ok = 1;
		for(u = t + 1; u < G.nstmts && ok; u++)
			ok = !StmtMentions(u, x);
		first = -1;
		for(u = 0; u < t && ok; u++) {
			if(!StmtMentions(u, x))
				continue;
			f = StmtExpr(u);
			if(G.info[u].kind != SK_STMT || G.info[u].depth != G.info[t].depth || !MatrixWriteOf(f, x, &row) ||
			   ReadsVar(f->bin.right, x) || (row >= 0 && ReadsVar(f->bin.left->bin.right, x))) {
				ok = 0;
				break;
			}
			if(first < 0)
				first = u;
		}
		if(!ok || first < 0)
			continue;
		/* from the first write to the copy: straight line, m untouched, c unchanged */
		for(u = first; u < t && ok; u++) {
			if(G.removed[u])
				continue;
			if(G.info[u].kind != SK_STMT || G.info[u].depth != G.info[t].depth || !StmtExpr(u) || StmtMentions(u, m) ||
			   (c && Assigns(StmtExpr(u), c)))
				ok = 0;
		}
		if(!ok)
			continue;
		mref = PlainRefBase(lhs) == m ? lhs : NULL;
		for(u = first; u < t; u++) {
			f = StmtExpr(u);
			if(!f || !MatrixWriteOf(f, x, &row))
				continue;
			if(row < 0) {
				f->bin.left = DupNode(mref);
			} else {
				f->bin.left = DupNode(f->bin.left);		/* lvalue nodes may be shared */
				f->bin.left->bin.left = DupNode(mref);
			}
			if(cond) {
				int op = f->bin.op == ASSIGN_GEN_OP ? ASSIGN_COND_GEN_OP :
						 f->bin.op == ASSIGN_V_OP ? ASSIGN_COND_SV_OP : ASSIGN_COND_OP;
				expr *n = (expr *) NewTriopSubNode(op, f->bin.subop, f->bin.left, DupExpr(cond), f->bin.right);

				n->tri.type = f->bin.type;
				G.stmts[u]->exprst.exp = n;
			}
		}
		G.removed[t] = 1;
		again = 1;			/* x's whole write may be such a copy in its turn */
	}
}

/*
 * "x = e; ...; m[k]@@(c) = x" with x a local written and read only there (one register) and m a
 * local matrix: e is written into the row where it is computed, "m[k]@@(c) = e", and the copy
 * goes (after CoalesceMatrixCopies, the rows of an inlined function's matrix result). Only
 * straight-line statements outside loops between them, none of which mentions m or changes c.
 * (A plain "m[k] = x" is left to ForwardMatrixRows, which reads a constant row where it is used.)
 */
static void CoalesceRowCopies(void)
{
	VarInfo *x, *m, *c;
	expr *e, *f, *lhs, **rhsp;
	int s, t, u, k, neg, len, len2, ok, plain, again = 1;

	while(again)
	for(again = 0, u = 0; u < G.nstmts; u++) {
		e = StmtExpr(u);
		if(!e || G.info[u].kind != SK_STMT)
			continue;
		if(e->common.kind == BINARY_N && (e->bin.op == ASSIGN_OP || e->bin.op == ASSIGN_V_OP)) {
			/* a plain "m[k] = x" where m is written again later under a condition or in a branch */
			lhs = e->bin.left;
			rhsp = &e->bin.right;
			c = NULL;
			plain = 1;
		} else if(e->common.kind != TRINARY_N || (e->tri.op != ASSIGN_COND_OP && e->tri.op != ASSIGN_COND_SV_OP) ||
		   !CondVar(e->tri.arg2, &c, &neg)) {
			continue;
		} else {
			lhs = e->tri.arg1;
			rhsp = &e->tri.arg3;
			plain = 0;
		}
		if(lhs->common.kind != BINARY_N || lhs->bin.op != ARRAY_INDEX_OP || !ConstIndex(lhs->bin.right, &k) ||
		   !(m = PlainRefBase(lhs->bin.left)) || m->cls != VC_LOCAL || !IsMatrix(m->type, &len, &len2) ||
		   !(x = PlainRefBase(*rhsp)) || x == m || x == c || x->cls != VC_LOCAL || x->nregs != 1 ||
		   !SameValueType(x->type, (*rhsp)->common.type) || TypeLen(x->type) != len || (plain && !LaterCondWrite(u, m)))
			continue;
		ok = 1;
		s = -1;
		for(t = 0; t < G.nstmts && ok; t++) {
			if(t == u || !StmtMentions(t, x))
				continue;
			f = StmtExpr(t);
			if(s >= 0 || t > u || !f || f->common.kind != BINARY_N || (f->bin.op != ASSIGN_OP && f->bin.op != ASSIGN_V_OP) ||
			   PlainRefBase(f->bin.left) != x || ReadsVar(f->bin.right, x) || !SameValueType(x->type, f->bin.right->common.type))
				ok = 0;
			else
				s = t;
		}
		if(!ok || s < 0 || G.info[s].kind != SK_STMT || G.info[s].depth != G.info[u].depth)
			continue;
		for(t = s + 1; t < u && ok; t++) {
			if(G.removed[t])
				continue;
			if(G.info[t].kind != SK_STMT || G.info[t].depth != G.info[u].depth || !StmtExpr(t) || StmtMentions(t, m) ||
			   (c && Assigns(StmtExpr(t), c)))
				ok = 0;
		}
		if(!ok || (c && Assigns(StmtExpr(s), c)))
			continue;
		*rhsp = StmtExpr(s)->bin.right;
		G.stmts[s]->exprst.exp = e;
		G.removed[u] = 1;
		again = 1;			/* x's value may be such a copy in its turn */
	}
}

/*
 * Vertex programs: "x = y; ... x.w = 1" with y a variable (vs_skinmesh's "localPosition.w = 1.0f",
 * a copy of an input, before mul) as "x = float4(y.xyz, 1)": the dots of a mul applied to x
 * become DPH y.xyz (HomogeneousPart, MarkHomogeneousPoints), with no copy of y and no write of
 * w. Only straight-line statements outside loops between the two, none of which mentions x.
 */
static VarInfo *WrittenComps(expr *e, int *mask);
static expr *SwizzleOf(expr *x, int mask, int n);

/* Are a and b the same expression? */
static int SameExpr(expr *a, expr *b)
{
	float va[4], vb[4];
	int n;

	if(!a || !b)
		return a == b;
	if(a->common.kind != b->common.kind)
		return 0;
	switch(a->common.kind) {
	case SYMB_N:
		return a->sym.op == b->sym.op && a->sym.symbol == b->sym.symbol;
	case CONST_N:
		return (n = ConstValues(a, va)) >= 1 && ConstValues(b, vb) == n && !memcmp(va, vb, n * sizeof(float)) &&
			   GetBase(a->common.type) == GetBase(b->common.type);
	case UNARY_N:
		return a->un.op == b->un.op && a->un.subop == b->un.subop && SameExpr(a->un.arg, b->un.arg);
	case BINARY_N:
		return a->bin.op == b->bin.op && a->bin.subop == b->bin.subop && SameExpr(a->bin.left, b->bin.left) &&
			   SameExpr(a->bin.right, b->bin.right);
	case TRINARY_N:
		return a->tri.op == b->tri.op && a->tri.subop == b->tri.subop && SameExpr(a->tri.arg1, b->tri.arg1) &&
			   SameExpr(a->tri.arg2, b->tri.arg2) && SameExpr(a->tri.arg3, b->tri.arg3);
	default:
		return 0;
	}
}

/*
 * The k scalar expressions e[0..k-1], alike but for the element of a vector each reads
 * ("p.x * s", "p.y * s", "p.z * s"), as one expression of k elements ("p.xyz * s"); a part the
 * same in all stays a scalar (s), read broadcast. NULL if they are not alike so.
 */
static expr *ElementsAsVector(expr **e, int k)
{
	expr *l[4], *r[4], *a, *b, *v;
	int i, mask = 0, la, lb, base = TYPE_BASE_FLOAT, op, vop, vsop, svop;

	for(i = 1; i < k && SameExpr(e[0], e[i]); i++)
		;
	if(i == k)
		return e[0];
	for(i = 0; i < k; i++)
		if(e[i]->common.kind != e[0]->common.kind || TypeLen(e[i]->common.type) != 1 ||
		   GetBase(e[i]->common.type) != TYPE_BASE_FLOAT)
			return NULL;
	if(e[0]->common.kind == UNARY_N && e[0]->un.op == SWIZZLE_Z_OP) {
		/* one element of one vector variable each */
		for(i = 0; i < k; i++) {
			if(e[i]->un.op != SWIZZLE_Z_OP || SUBOP_GET_S2(e[i]->un.subop) > 1 || !PlainRefBase(e[i]->un.arg) ||
			   !SameExpr(e[i]->un.arg, e[0]->un.arg))
				return NULL;
			mask |= (SUBOP_GET_MASK(e[i]->un.subop) & 3) << (i * 2);
		}
		return SwizzleOf(e[0]->un.arg, mask, k);
	}
	if(e[0]->common.kind == UNARY_N && e[0]->un.op == NEG_OP) {
		for(i = 0; i < k; i++) {
			if(e[i]->un.op != NEG_OP)
				return NULL;
			l[i] = e[i]->un.arg;
		}
		if(!(a = ElementsAsVector(l, k)) || TypeLen(a->common.type) != k)
			return NULL;
		v = (expr *) NewUnopSubNode(NEG_V_OP, SUBOP_V(k, base), a);
		v->un.type = GetStandardType(base, k, 0);
		return v;
	}
	if(e[0]->common.kind != BINARY_N)
		return NULL;
	op = e[0]->bin.op;
	switch(op) {
	case ADD_OP: vop = ADD_V_OP; vsop = ADD_VS_OP; svop = ADD_SV_OP; break;
	case SUB_OP: vop = SUB_V_OP; vsop = SUB_VS_OP; svop = SUB_SV_OP; break;
	case MUL_OP: vop = MUL_V_OP; vsop = MUL_VS_OP; svop = MUL_SV_OP; break;
	default: return NULL;
	}
	for(i = 0; i < k; i++) {
		if(e[i]->bin.op != op)
			return NULL;
		l[i] = e[i]->bin.left;
		r[i] = e[i]->bin.right;
	}
	if(!(a = ElementsAsVector(l, k)) || !(b = ElementsAsVector(r, k)))
		return NULL;
	la = TypeLen(a->common.type);
	lb = TypeLen(b->common.type);
	if(la == 1 && lb == 1)
		return NULL;
	if(la == k && lb == k)
		v = (expr *) NewBinopSubNode(vop, SUBOP_V(k, base), a, b);
	else if(la == k)
		v = (expr *) NewBinopSubNode(vsop, SUBOP_VS(k, base), a, b);
	else
		v = (expr *) NewBinopSubNode(svop, SUBOP_SV(k, base), a, b);
	v->bin.type = GetStandardType(base, k, 0);
	return v;
}

/*
 * Vertex programs: "t.x = p.x * s; t.y = p.y * s; t.z = p.z * s", consecutive writes of single
 * elements computed alike from the same elements of vectors, as "t.xyz = p.xyz * s": one
 * instruction, as the reference compiler (FoldPointW then folds a following "t.w = 1").
 */
static void MergeElementWrites(void)
{
	VarInfo *x, *y;
	expr *e, *f, *rhs[4], *v, *lv;
	int s, t, k, mask, m, last, comps, stmts[4], i;

	for(s = 0; !G.fp && s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(!e || G.info[s].kind != SK_STMT || G.info[s].depth > 0 || e->common.kind != BINARY_N ||
		   e->bin.op != ASSIGN_OP || !(x = WrittenComps(e, &mask)) || (mask & (mask - 1)) ||
		   e->bin.left->common.kind != UNARY_N || TypeLen(e->bin.right->common.type) != 1 ||
		   GetBase(e->bin.right->common.type) != TYPE_BASE_FLOAT || ReadsVar(e->bin.right, x))
			continue;
		k = 0;
		comps = 0;
		last = -1;
		for(t = s; t < G.nstmts && k < 4; t++) {
			if(G.removed[t])
				continue;
			f = StmtExpr(t);
			if(!f || G.info[t].kind != SK_STMT || G.info[t].depth > 0 || f->common.kind != BINARY_N ||
			   f->bin.op != ASSIGN_OP || (y = WrittenComps(f, &m)) != x || (m & (m - 1)) || m <= last ||
			   f->bin.left->common.kind != UNARY_N || !SameExpr(f->bin.left->un.arg, e->bin.left->un.arg) ||
			   TypeLen(f->bin.right->common.type) != 1 || GetBase(f->bin.right->common.type) != TYPE_BASE_FLOAT ||
			   ReadsVar(f->bin.right, x))
				break;
			last = m;
			for(i = 0; m >> (i + 1); i++)
				;
			comps |= i << (k * 2);
			rhs[k] = f->bin.right;
			stmts[k++] = t;
		}
		/* the longest run from s alike ("t.w = 1" after it is not) */
		for(v = NULL; k >= 2; k--) {
			comps &= (1 << (k * 2)) - 1;
			if((v = ElementsAsVector(rhs, k)) != NULL && TypeLen(v->common.type) == k)
				break;
		}
		if(k < 2)
			continue;
		lv = SwizzleOf(e->bin.left->un.arg, comps, k);
		G.stmts[s]->exprst.exp = (expr *) NewBinopSubNode(ASSIGN_V_OP, SUBOP_V(k, TYPE_BASE_FLOAT), lv, v);
		G.stmts[s]->exprst.exp->bin.type = v->common.type;
		for(i = 1; i < k; i++)
			G.removed[stmts[i]] = 1;
		s = stmts[k - 1];
	}
}

/* Is e a scalar made a vector ("float3(s)", "s.xxx")? */
static int ScalarWidened(expr *e)
{
	return e->common.kind == UNARY_N && (e->un.op == CAST_CV_OP || e->un.op == SWIZZLE_Z_OP) && e->un.arg &&
		   TypeLen(e->un.arg->common.type) == 1;
}

static void FoldPointW(void)
{
	VarInfo *x, *w;
	expr *e, *f, *y = NULL, *list, *one, *ctor, *xyz;
	float val[4];
	int s, t, mask, n;

	for(s = 0; !G.fp && s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(!e || G.info[s].kind != SK_STMT || G.info[s].depth > 0 || e->common.kind != BINARY_N ||
		   (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP))
			continue;
		/* "x.xyz = e; x.w = 1" (MergeElementWrites made it of "x.x = ...; x.y = ...; x.z = ..."):
		   x = float4(e, 1), the dots of a mul DPH e (MarkHomogeneousPoints). Not for a scalar
		   written to x.xyz, which is better computed into all of them */
		xyz = NULL;
		if(e->bin.left->common.kind == UNARY_N && e->bin.left->un.op == SWIZZLE_Z_OP &&
		   SUBOP_GET_S2(e->bin.left->un.subop) == 3 &&
		   (SUBOP_GET_MASK(e->bin.left->un.subop) & 0x3f) == (0 | (1 << 2) | (2 << 4)) &&
		   (x = PlainRefBase(e->bin.left->un.arg)) != NULL && x->cls == VC_LOCAL && x->nregs == 1 &&
		   TypeLen(x->type) == 4 && GetBase(x->type) == TYPE_BASE_FLOAT &&
		   TypeLen(e->bin.right->common.type) == 3 && GetBase(e->bin.right->common.type) == TYPE_BASE_FLOAT &&
		   !ReadsVar(e->bin.right, x) && !ScalarWidened(e->bin.right))
			xyz = e->bin.right;
		else if(!(x = PlainRefBase(e->bin.left)) ||
		   x->cls != VC_LOCAL || x->nregs != 1 || TypeLen(x->type) != 4 || GetBase(x->type) != TYPE_BASE_FLOAT ||
		   TypeLen((y = e->bin.right)->common.type) != 4 || GetBase(y->common.type) != TYPE_BASE_FLOAT ||
		   !PlainRefBase(y) || PlainRefBase(y) == x)
			continue;			/* a value computed into x is better left: its w is not computed */
		for(t = s + 1; t < G.nstmts; t++) {
			if(G.removed[t])
				continue;
			if(G.info[t].kind != SK_STMT || G.info[t].depth > 0 || !(f = StmtExpr(t)))
				break;
			if(f->common.kind == BINARY_N && (w = WrittenComps(f, &mask)) == x && mask == 8 &&
			   !ReadsVar(f->bin.right, x) && (n = ConstEval(f->bin.right, val)) >= 1 &&
			   val[n == 4 ? 3 : 0] == 1.0f && (n == 1 || n == 4))
				break;
			if(StmtMentions(t, x)) {
				t = G.nstmts;
				break;
			}
		}
		if(t >= G.nstmts || G.removed[t] || G.info[t].kind != SK_STMT || !(f = StmtExpr(t)) ||
		   f->common.kind != BINARY_N || WrittenComps(f, &mask) != x || mask != 8)
			continue;
		one = (expr *) NewFConstNode(FCONST_OP, 1.0f, TYPE_BASE_FLOAT);
		list = GenExprList(NULL, xyz ? xyz : SwizzleOf(y, 0 | (1 << 2) | (2 << 4), 3),
						   GetStandardType(TYPE_BASE_FLOAT, 3, 0));
		list = GenExprList(list, one, one->common.type);
		ctor = (expr *) NewUnopSubNode(VECTOR_V_OP, SUBOP_V(4, TYPE_BASE_FLOAT), list);
		ctor->un.type = GetStandardType(TYPE_BASE_FLOAT, 4, 0);
		if(xyz) {
			G.stmts[s]->exprst.exp = (expr *) NewBinopSubNode(ASSIGN_V_OP, SUBOP_V(4, TYPE_BASE_FLOAT),
															   e->bin.left->un.arg, ctor);
			G.stmts[s]->exprst.exp->bin.type = ctor->un.type;
		} else {
			e->bin.right = ctor;			/* the same type: the assignment stays as it is */
		}
		G.removed[t] = 1;
	}
}

/* The variables e reads are read up to statement last. */
static void ReadUpTo(expr *e, int last)
{
	VarInfo *v;

	if(!e)
		return;
	if((v = PlainRef(e)) != NULL) {
		if((v = Resolve(v))->last < last)
			v->last = last;
		return;
	}
	switch(e->common.kind) {
	case UNARY_N:
		ReadUpTo(e->un.arg, last);
		break;
	case BINARY_N:
		ReadUpTo(e->bin.left, last);
		ReadUpTo(e->bin.right, last);
		break;
	case TRINARY_N:
		ReadUpTo(e->tri.arg1, last);
		ReadUpTo(e->tri.arg2, last);
		ReadUpTo(e->tri.arg3, last);
		break;
	default:
		break;
	}
}

static void CountRefs(void)
{
	VarInfo *v;
	expr *e;
	int s;

	for(v = G.vars; v; v = v->next) {
		v->defs = v->uses = v->inLoop = v->inRealLoop = 0;
		v->first = v->last = v->lastDef = -1;
	}
	for(s = 0; s < G.nstmts; s++) {
		if(!G.removed[s] && G.stmts[s]->commonst.kind == EXPR_STMT)
			ScanExpr(G.stmts[s]->exprst.exp, s);
	}
	/* what an expression standing for a variable reads ("c = r <= x", c tested later) is read
	   where the variable is; from the last on, as such an expression may read another's */
	for(s = G.nstmts - 1; s >= 0; s--) {
		e = G.removed[s] && G.stmts[s]->commonst.kind == EXPR_STMT ? G.stmts[s]->exprst.exp : NULL;
		if(e && e->common.kind == BINARY_N && (v = PlainRef(e->bin.left)) != NULL && v->subst && v->subst == e->bin.right)
			ReadUpTo(v->subst, v->last);
	}
}

static expr *StmtExpr(int s)
{
	stmt *st = G.stmts[s];

	if(G.removed[s] || st->commonst.kind != EXPR_STMT)
		return NULL;
	return st->exprst.exp;
}

/*
 * Can "x = e;" at statement s be replaced by e at every use of x? True for literal constants and
 * for swizzles, members and constant indexing of variables that keep their value from s on.
 */
static int ConstIndex(expr *e, int *idx);
static int IsFixedCut(expr *e);
static int CastNeedsCode(expr *e);
static int AssignedIn(VarInfo *v, int from, int to);

/* PropagateCopies, for a copy inside a loop or branch (InnerCopyRegion): the copy's last read. A
   local written later in the loop ("i++") keeps its value up to there if nothing between writes it. */
static int pureUntil = -1;
/* PropagateCopies: the copy's last read, outside loops and branches (the next definition) */
static int pureLastRead = -1;
static int Assigns(expr *e, VarInfo *v);
static int LastReadWrites(int s, int u, VarInfo *y);

static int IsPureLeaf(expr *e, int s);

/* Does every variable e reads keep its value as IsPureLeaf wants it? */
static int LeavesKept(expr *e, int s)
{
	if(!e)
		return 1;
	if(PlainRef(e))
		return Resolve(PlainRef(e))->cls != VC_LOCAL || IsPureLeaf(e, s);
	switch(e->common.kind) {
	case UNARY_N:
		return LeavesKept(e->un.arg, s);
	case BINARY_N:
		return LeavesKept(e->bin.left, s) && LeavesKept(e->bin.right, s);
	case TRINARY_N:
		return LeavesKept(e->tri.arg1, s) && LeavesKept(e->tri.arg2, s) && LeavesKept(e->tri.arg3, s);
	default:
		return 1;
	}
}

static int IsPureLeaf(expr *e, int s)
{
	VarInfo *y;
	expr *li;
	int idx;

	if(!e)
		return 0;
	if((y = PlainRef(e)) != NULL) {
		y = Resolve(y);
		switch(y->cls) {
		case VC_INPUT:
		case VC_UNIFORM:
			return 1;
		case VC_LOCAL:
			if(y->defs > 0 && y->lastDef >= s && pureUntil > s && y->first < s && !AssignedIn(y, s, pureUntil))
				return 1;
			/* "a = pos.y; pos.y = a + t * (b - a)" (an inlined lerp's argument): y written by the
			   statement making the copy's last read, which reads it first */
			if(y->defs > 0 && y->lastDef >= s && pureLastRead > s && y->first < s &&
			   !AssignedIn(y, s, pureLastRead - 1) && LastReadWrites(s, pureLastRead, y))
				return 1;
			/* (a variable another expression stands for, "b = a.zwwy", keeps its value only while
			   what that reads does) */
			return y->lastDef < s && y->defs > 0 && (!y->subst || LeavesKept(y->subst, s));
		default:
			return 0;
		}
	}
	switch(e->common.kind) {
	case CONST_N:
		return 1;
	case UNARY_N:
		if(e->un.op == SWIZZLE_Z_OP || e->un.op == NEG_OP || e->un.op == NEG_V_OP)
			return IsPureLeaf(e->un.arg, s);
		if(e->un.op == CAST_CS_OP || e->un.op == CAST_CV_OP)		/* conversions that are free */
			return !CastNeedsCode(e) && IsPureLeaf(e->un.arg, s);
		if(e->un.op == CAST_CM_OP)		/* (float3x3) m: the leading rows and columns of m */
			return IsPureLeaf(e->un.arg, s);
		if(e->un.op == VECTOR_V_OP) {
			for(li = e->un.arg; li; li = li->bin.right) {
				if(!li->bin.left || li->bin.left->common.kind != CONST_N)
					return 0;
			}
			return 1;
		}
		return 0;
	case BINARY_N:
		if(e->bin.op == ARRAY_INDEX_OP) {	/* a dynamic index is reloaded into A0 at each use */
			li = e->bin.right;
			while(li->common.kind == UNARY_N && li->un.op == CAST_CS_OP)
				li = li->un.arg;			/* ARL rounds the index itself (see GenAddress) */
			return (ConstIndex(li, &idx) || IsPureLeaf(li, s)) && IsPureLeaf(e->bin.left, s);
		}
		return 0;
	default:
		return 0;
	}
}

/* The kind of sampler the lookup e takes: its own parameter's, the one passed may be a "sampler". */
static int LookupKind(expr *e)
{
	return GetBase(e->bin.left->sym.symbol->type->fun.paramtypes->type);
}

/* Is e a call of the dot builtin? */
static int IsDotCall(expr *e)
{
	Symbol *f;

	if(!e || e->common.kind != BINARY_N || e->bin.op != FUN_BUILTIN_OP || e->bin.left->common.kind != SYMB_N)
		return 0;
	f = e->bin.left->sym.symbol;
	return f && f->details.fun.group == RSX_BUILTIN_GROUP && f->details.fun.index == RSX_BI_DOT;
}

/* Counts the reads of x in e that are not a direct argument of dot. */
static int NonDotUses(expr *e, VarInfo *x)
{
	expr *l;
	int n = 0;

	if(!e)
		return 0;
	if(PlainRef(e) && Resolve(PlainRef(e)) == x)
		return 1;
	switch(e->common.kind) {
	case UNARY_N:
		return NonDotUses(e->un.arg, x);
	case BINARY_N:
		if(IsDotCall(e)) {
			for(l = e->bin.right; l; l = l->bin.right) {
				if(!(PlainRef(l->bin.left) && Resolve(PlainRef(l->bin.left)) == x))
					n += NonDotUses(l->bin.left, x);
			}
			return n;
		}
		return NonDotUses(e->bin.left, x) + NonDotUses(e->bin.right, x);
	case TRINARY_N:
		return NonDotUses(e->tri.arg1, x) + NonDotUses(e->tri.arg2, x) + NonDotUses(e->tri.arg3, x);
	default:
		return 0;
	}
}

static expr *HomogeneousPart(expr *e);

/* Counts the reads of x in e that are not an array index (x or a swizzle of it as the subscript). */
static int NonIndexUses(expr *e, VarInfo *x)
{
	expr *i;

	if(!e)
		return 0;
	if(PlainRef(e) && Resolve(PlainRef(e)) == x)
		return 1;
	switch(e->common.kind) {
	case UNARY_N:
		return NonIndexUses(e->un.arg, x);
	case BINARY_N:
		if(e->bin.op == ARRAY_INDEX_OP) {
			for(i = e->bin.right; i->common.kind == UNARY_N &&
				(i->un.op == SWIZZLE_Z_OP || i->un.op == CAST_CS_OP || i->un.op == POS_OP); i = i->un.arg)
				;
			return NonIndexUses(e->bin.left, x) +
				   (PlainRef(i) && Resolve(PlainRef(i)) == x ? 0 : NonIndexUses(e->bin.right, x));
		}
		return NonIndexUses(e->bin.left, x) + NonIndexUses(e->bin.right, x);
	case TRINARY_N:
		return NonIndexUses(e->tri.arg1, x) + NonIndexUses(e->tri.arg2, x) + NonIndexUses(e->tri.arg3, x);
	default:
		return 0;
	}
}

/* What a conversion converts: "int4(v)" holds v in a constructor of one element. */
static expr *CastSource(expr *c)
{
	expr *a = c->un.arg;

	if(a->common.kind == UNARY_N && a->un.op == VECTOR_V_OP && a->un.arg && !a->un.arg->bin.right &&
	   TypeLen(a->un.arg->bin.left->common.type) == TypeLen(a->common.type))
		return a->un.arg->bin.left;
	return a;
}

/*
 * Vertex programs: "i = int4(v)" with v a pure leaf and i read only as array indices: uses of i
 * see the conversion, which GenAddress leaves to ARL's rounding down (a floor, not the
 * truncation: they differ only for negative indices, outside any array).
 */
static int IsIndexCast(VarInfo *x, expr *rhs, int s)
{
	int t;

	if(G.fp || rhs->common.kind != UNARY_N || (rhs->un.op != CAST_CS_OP && rhs->un.op != CAST_CV_OP) ||
	   !CastNeedsCode(rhs) || !IsPureLeaf(CastSource(rhs), s))
		return 0;
	for(t = 0; t < G.nstmts; t++) {
		if(t != s && !G.removed[t] && NonIndexUses(StmtExpr(t), x))
			return 0;
	}
	return 1;
}

/*
 * "x = float4(p, 1);" (the point of mul(M, float4(p, 1))) where p is a pure leaf and x is read
 * only by dot: uses of x see the constructor, and dot makes it DPH p, row ("float4(p, 0)": DP3).
 */
static expr *DirectionPart(expr *e);
static expr *Unsubst(expr *e);

/* Is x read after statement s only by dot, also through plain copies of it into locals written
   only there ("v = x" of an inlined mul's parameter)? */
static int OnlyDotUsesFrom(VarInfo *x, int s, int depth)
{
	expr *e;
	VarInfo *y;
	int t;

	for(t = s + 1; t < G.nstmts; t++) {
		if(!(e = StmtExpr(t)) || !NonDotUses(e, x))
			continue;
		if(depth < 4 && e->common.kind == BINARY_N && (e->bin.op == ASSIGN_OP || e->bin.op == ASSIGN_V_OP) &&
		   (y = PlainRef(e->bin.left)) != NULL && y != x && y->cls == VC_LOCAL && y->defs == 1 && !y->alias &&
		   !y->subst && PlainRef(e->bin.right) && Resolve(PlainRef(e->bin.right)) == x &&
		   SameValueType(x->type, y->type) && OnlyDotUsesFrom(y, t, depth + 1))
			continue;
		return 0;
	}
	return 1;
}

static int IsHomogeneousSubst(VarInfo *x, expr *rhs, int s)
{
	expr *p = HomogeneousPart(rhs), *b;

	/* a direction too, unless it is a select computed where it is read (once for every row) */
	if(!p && (p = DirectionPart(rhs)) != NULL && Unsubst(p)->common.kind == TRINARY_N)
		return 0;
	if(!p || !IsPureLeaf(p, s))
		return 0;
	/* a literal point is better built once (a uniform one is copied once, see the DPH in
	   GenBuiltin) */
	for(b = p; (b->common.kind == UNARY_N && b->un.op == SWIZZLE_Z_OP) ||
			   (b->common.kind == BINARY_N && b->bin.op == ARRAY_INDEX_OP);)
		b = b->common.kind == UNARY_N ? b->un.arg : b->bin.left;
	if(b->common.kind == CONST_N)
		return 0;
	return OnlyDotUsesFrom(x, s, 0);
}

/*
 * "x = y;" with x defined only here and y unchanged while x is read: x becomes an alias of y.
 * "x = <pure leaf>;" (see IsPureLeaf): uses of x read the leaf itself.
 * Both remove the parameter copies left by inlining.
 */
static int IsZeroConst(expr *e);

/* e without additions of zero ("acc = 0; acc += x" unrolled starts with "acc1 = acc0 + x"). */
static expr *SkipAddZero(expr *e)
{
	int n = TypeLen(e->common.type);

	while(e->common.kind == BINARY_N &&
		  (e->bin.op == ADD_OP || e->bin.op == ADD_V_OP || e->bin.op == SUB_OP || e->bin.op == SUB_V_OP)) {
		if(IsZeroConst(e->bin.right) && TypeLen(e->bin.left->common.type) == n)
			e = e->bin.left;
		else if((e->bin.op == ADD_OP || e->bin.op == ADD_V_OP) && IsZeroConst(e->bin.left) &&
				TypeLen(e->bin.right->common.type) == n)
			e = e->bin.right;
		else
			break;
	}
	return e;
}

static const char *CompareOp(expr *e);

/* References to x in e. */
static int RefsTo(expr *e, VarInfo *x)
{
	VarInfo *v;

	if(!e)
		return 0;
	if((v = PlainRef(e)) != NULL)
		return Resolve(v) == x;
	switch(e->common.kind) {
	case UNARY_N:
		return RefsTo(e->un.arg, x);
	case BINARY_N:
		return RefsTo(e->bin.left, x) + RefsTo(e->bin.right, x);
	case TRINARY_N:
		return RefsTo(e->tri.arg1, x) + RefsTo(e->tri.arg2, x) + RefsTo(e->tri.arg3, x);
	default:
		return 0;
	}
}

/* Is e x or !x (a test of x)? */
static int IsTestOf(expr *e, VarInfo *x)
{
	while(e && e->common.kind == UNARY_N && (e->un.op == BNOT_OP || e->un.op == BNOT_V_OP))
		e = e->un.arg;
	return e && RefsTo(e, x) == 1 && PlainRef(e) && Resolve(PlainRef(e)) == x;
}

/* Is every use of x a condition: of a conditional write, a branch, a kill or "?:"? */
static int OnlyTested(VarInfo *x)
{
	expr *e;
	int s, all = 0, tests = 0;

	for(s = 0; s < G.nstmts; s++) {
		if(G.removed[s] || G.stmts[s]->commonst.kind != EXPR_STMT || !(e = G.stmts[s]->exprst.exp))
			continue;
		all += RefsTo(e, x);
		if(G.info[s].kind == SK_BRANCH)
			tests += IsTestOf(e, x);
		else if(e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op))
			tests += IsTestOf(e->tri.arg2, x);
		else if(e->common.kind == UNARY_N && e->un.op == KILL_OP)
			tests += IsTestOf(e->un.arg, x);
		else if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op) && e->bin.right->common.kind == TRINARY_N &&
				(e->bin.right->tri.op == COND_OP || e->bin.right->tri.op == COND_V_OP ||
				 e->bin.right->tri.op == COND_SV_OP || e->bin.right->tri.op == COND_GEN_OP) &&
				!ReadsVar(e->bin.right->tri.arg2, x) && !ReadsVar(e->bin.right->tri.arg3, x))
			tests += IsTestOf(e->bin.right->tri.arg1, x);		/* "r = c ? a : b" */
	}
	all -= x->defs;				/* the definitions name x too */
	return tests > 0 && all == tests;
}

/* Same value shape: float, half and fixed values all live in full-precision registers. */
static int SameValueType(Type *a, Type *b)
{
	int n = TypeLen(a);

	if(IsSameUnqualifiedType(a, b))
		return 1;
	if(IsScalar(a) && IsScalar(b) && (GetBase(a) == TYPE_BASE_SAMPLER || GetBase(b) == TYPE_BASE_SAMPLER))
		return RsxIsValidScalarCast(GetBase(a), GetBase(b), 0);		/* a "sampler" and one of a kind */
	return n > 0 && n == TypeLen(b) && IsScalar(a) == IsScalar(b) && RsxIsFloatBase(a) && RsxIsFloatBase(b);
}

static int IsOpNode(expr *e);

/* Is x a direct element of a vector constructor in e? */
static int IsCtorElement(expr *e, VarInfo *x)
{
	expr *l;
	VarInfo *v;

	if(!e)
		return 0;
	switch(e->common.kind) {
	case UNARY_N:
		if(e->un.op == VECTOR_V_OP) {
			for(l = e->un.arg; l; l = l->bin.right) {
				if((v = PlainRef(l->bin.left)) != NULL && Resolve(v) == x)
					return 1;
			}
		}
		return IsCtorElement(e->un.arg, x);
	case BINARY_N:
		return IsCtorElement(e->bin.left, x) || IsCtorElement(e->bin.right, x);
	case TRINARY_N:
		return IsCtorElement(e->tri.arg1, x) || IsCtorElement(e->tri.arg2, x) ||
			   IsCtorElement(e->tri.arg3, x);
	default:
		return 0;
	}
}

/* Do the variables e reads keep the value they have at statement s (no write from s on)? */
static int ReadsStable(expr *e, int s)
{
	VarInfo *v;

	if(!e)
		return 1;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		switch(v->cls) {
		case VC_INPUT: case VC_UNIFORM: case VC_SAMPLER:
			return 1;
		case VC_LOCAL:
			return v->lastDef < s && (!v->subst || ReadsStable(v->subst, s));
		default:
			return 0;
		}
	}
	switch(e->common.kind) {
	case CONST_N: case SYMB_N:
		return 1;
	case UNARY_N:
		return ReadsStable(e->un.arg, s);
	case BINARY_N:
		return ReadsStable(e->bin.left, s) && ReadsStable(e->bin.right, s);
	case TRINARY_N:
		return ReadsStable(e->tri.arg1, s) && ReadsStable(e->tri.arg2, s) && ReadsStable(e->tri.arg3, s);
	default:
		return 0;
	}
}

/*
 * "x = a*b + c; ... float4(x, w)": x read once, as a constructor element, with nothing between
 * that changes what a*b + c reads. The constructor computes the expression straight into its
 * components instead of copying x there.
 */
/* Does e read only inputs, uniforms and constants (no local, looking through substitutes)? */
static int ReadsNoLocals(expr *e)
{
	VarInfo *v;

	if(!e)
		return 1;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v->cls != VC_LOCAL)
			return 1;
		return v->subst && ReadsNoLocals(v->subst);
	}
	switch(e->common.kind) {
	case UNARY_N:
		return ReadsNoLocals(e->un.arg);
	case BINARY_N:
		return ReadsNoLocals(e->bin.left) && ReadsNoLocals(e->bin.right);
	case TRINARY_N:
		return ReadsNoLocals(e->tri.arg1) && ReadsNoLocals(e->tri.arg2) && ReadsNoLocals(e->tri.arg3);
	default:
		return 1;
	}
}

/* The reads of x in e: their number; *run: the most consecutive elements of one constructor. */
static int CtorReads(expr *e, VarInfo *x, int *run)
{
	expr *l;
	VarInfo *v;
	int n, k;

	if(!e)
		return 0;
	if((v = PlainRef(e)) != NULL)
		return Resolve(v) == x;
	switch(e->common.kind) {
	case UNARY_N:
		if(e->un.op == VECTOR_V_OP) {
			for(l = e->un.arg, n = k = 0; l; l = l->bin.right) {
				if((v = PlainRef(l->bin.left)) != NULL && Resolve(v) == x) {
					n++;
					if(++k > *run)
						*run = k;
				} else {
					n += CtorReads(l->bin.left, x, run);
					k = 0;
				}
			}
			return n;
		}
		return CtorReads(e->un.arg, x, run);
	case BINARY_N:
		return CtorReads(e->bin.left, x, run) + CtorReads(e->bin.right, x, run);
	case TRINARY_N:
		return CtorReads(e->tri.arg1, x, run) + CtorReads(e->tri.arg2, x, run) + CtorReads(e->tri.arg3, x, run);
	default:
		return 0;
	}
}

static int ForwardIntoCtor(VarInfo *x, expr *rhs, int s)
{
	int t, u = x->last, run = 0;

	/* "float4(l, l, l, 1)": a scalar read only as consecutive elements of one constructor is
	   computed once into all of them */
	if(x->uses > 1 && !(TypeLen(x->type) == 1 && u > s && CtorReads(StmtExpr(u), x, &run) == x->uses &&
						run == x->uses))
		return 0;
	if(x->uses < 1 || x->inLoop || u <= s || !IsOpNode(rhs) || TypeLen(rhs->common.type) < 1 ||
	   G.info[u].depth > 0 || !IsCtorElement(StmtExpr(u), x) || !ReadsStable(rhs, s))
		return 0;
	for(t = s + 1; t < u; t++) {
		if(G.info[t].kind != SK_STMT || G.info[t].depth > 0)
			return 0;
	}
	return 1;
}

/*
 * A value read once, by a statement that is generated, is computed there if it reads no local
 * (so nothing else lives longer): 16 texture lookups summed need not all be held at once. Runs
 * after the copies are resolved, so "read once" counts the reads through them.
 */
static int IsBuiltinCall(expr *e, int index, expr **a0, expr **a1);

/* A texture lookup: its instruction is the same whatever precision its value is kept in. */
static int IsTexLookup(expr *e)
{
	expr *a0, *a1;

	return e->common.kind == BINARY_N &&
		   (IsBuiltinCall(e, RSX_BI_TEX, &a0, &a1) || IsBuiltinCall(e, RSX_BI_TEXPROJ, &a0, &a1) ||
			IsBuiltinCall(e, RSX_BI_TEXLOD, &a0, &a1) || IsBuiltinCall(e, RSX_BI_TEXBIAS, &a0, &a1));
}

static int ScaleCode(float k);
static int SatFoldable(expr *e);
static int ConstEval(expr *e, float *val);

/* Is k the product of two output scales (16: 2 and 8)? The first in *first (when not NULL). */
static int SplitScale2(float k, float *first)
{
	static const float parts[] = { 2.0f, 4.0f, 8.0f, 0.5f, 0.25f, 0.125f };
	int p;

	for(p = 0; p < 6; p++)
		if(ScaleCode(k / parts[p])) {
			if(first)
				*first = parts[p];
			return 1;
		}
	return 0;
}

static int SplitScale(float k)
{
	return SplitScale2(k, NULL);
}

/* Is e a constant, all its elements the same (into v[0])? */
static int SameConstElems(expr *e, float *v)
{
	int n = ConstEval(e, v), i;

	for(i = 1; i < n && v[i] == v[0]; i++)
		;
	return n >= 1 && i == n;
}

/* Does e contain "k * x", "x * k" or "x / k" with k a power of two an output scale gives (1), or
   two do (2: for a product, one on each factor)? */
static int ScaledUse(expr *e, VarInfo *x)
{
	float v[4];
	int i, isDiv;

	if(!e)
		return 0;
	if(PlainRef(e))
		return Resolve(PlainRef(e))->subst ? ScaledUse(Resolve(PlainRef(e))->subst, x) : 0;
	switch(e->common.kind) {
	case UNARY_N:
		return ScaledUse(e->un.arg, x);
	case BINARY_N:
		isDiv = e->bin.op == DIV_OP || e->bin.op == DIV_V_OP || e->bin.op == DIV_SV_OP || e->bin.op == DIV_VS_OP;
		if(isDiv || e->bin.op == MUL_OP || e->bin.op == MUL_V_OP || e->bin.op == MUL_SV_OP || e->bin.op == MUL_VS_OP) {
			for(i = 0; i < (isDiv ? 1 : 2); i++) {
				expr *a = i ? e->bin.right : e->bin.left, *k = i ? e->bin.left : e->bin.right;
				VarInfo *v1 = PlainRef(a);

				if(!v1 || Resolve(v1) != x || !SameConstElems(k, v) || v[0] == 0.0f)
					continue;
				if(ScaleCode(isDiv ? 1.0f / v[0] : v[0]))
					return 1;
				if(SplitScale(isDiv ? 1.0f / v[0] : v[0]))
					return 2;
			}
		}
		return (i = ScaledUse(e->bin.left, x)) ? i : ScaledUse(e->bin.right, x);
	case TRINARY_N:
		return (i = ScaledUse(e->tri.arg1, x)) ? i : (i = ScaledUse(e->tri.arg2, x)) ? i : ScaledUse(e->tri.arg3, x);
	default:
		return 0;
	}
}

/* Does e contain "x + y", "y + x", "x - y" or "y - x" (with x a product, one MAD)? */
static int AddendUse(expr *e, VarInfo *x)
{
	VarInfo *v1;
	int i;

	if(!e)
		return 0;
	if(PlainRef(e))
		return Resolve(PlainRef(e))->subst ? AddendUse(Resolve(PlainRef(e))->subst, x) : 0;
	switch(e->common.kind) {
	case UNARY_N:
		return AddendUse(e->un.arg, x);
	case BINARY_N:
		if(e->bin.op == ADD_OP || e->bin.op == ADD_V_OP || e->bin.op == ADD_SV_OP || e->bin.op == ADD_VS_OP ||
		   e->bin.op == SUB_OP || e->bin.op == SUB_V_OP || e->bin.op == SUB_SV_OP || e->bin.op == SUB_VS_OP) {
			for(i = 0; i < 2; i++) {
				v1 = PlainRef(i ? e->bin.right : e->bin.left);
				if(v1 && Resolve(v1) == x &&
				   TypeLen((i ? e->bin.right : e->bin.left)->common.type) == TypeLen(e->common.type))
					return 1;
			}
		}
		return AddendUse(e->bin.left, x) || AddendUse(e->bin.right, x);
	case TRINARY_N:
		return AddendUse(e->tri.arg1, x) || AddendUse(e->tri.arg2, x) || AddendUse(e->tri.arg3, x);
	default:
		return 0;
	}
}

static int IsMulNode(expr *e);
static expr *UnsubstOnce(expr *e);

/* Is statement e "y = x.xxxx", scalar x broadcast to all of y (an operation writes its scalar
   result to every component it is asked for: "DP3 o[7], ...")? */
static int BroadcastUse(expr *e, VarInfo *x)
{
	expr *r;
	int mask, n, i;

	if(!e || e->common.kind != BINARY_N || (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP) ||
	   TypeLen(x->type) != 1)
		return 0;
	r = UnsubstOnce(e->bin.right);		/* also through copies: "$vout.M = o" with "o = x.xxxx" */
	if(!r || r->common.kind != UNARY_N || r->un.op != SWIZZLE_Z_OP || Resolve(PlainRef(r->un.arg)) != x)
		return 0;
	mask = SUBOP_GET_MASK(r->un.subop);
	n = TypeLen(r->common.type);
	for(i = 0; i < n && ((mask >> (2 * i)) & 3) == 0; i++)
		;
	return n > 1 && i == n;
}

static expr *FreeCastArg(expr *e);

/* Is e, stored in a half, a lookup, perhaps converted without code and some of its components
   ("half3 n = tex2D(s, t).xyz")? Read where it is used instead, the instruction reading it at
   half precision converts it ("TEX R0; MADH H0, R0, ...", as the reference compiler), with no
   MOVH to store it. (Not an operation: computed where it is read, it would lose the precision
   of the half it is stored in, and its H register.) */
static int HalfOfLookup(VarInfo *x, expr *e)
{
	expr *a;

	if(!IsTypeBase(x->type, TYPE_BASE_HALF))
		return 0;
	for(;;) {
		if(e->common.kind == UNARY_N && e->un.op == SWIZZLE_Z_OP)
			e = e->un.arg;
		else if((a = FreeCastArg(e)) != e)
			e = a;
		else
			break;
	}
	return IsTexLookup(e);
}

/*
 * Vertex programs: a local "x = sqrt(y)" read once, as a divisor ("0.5 / length(f)", the inlined
 * length's result): "x = rsqrt(y)" and a product there. The square root is RSQ and RCP, and the
 * division one RCP more; the reference compiler has RSQ and MUL. Also inside loops and branches:
 * x is assigned once and read once, by that statement.
 */
static int recipReads;
static expr *recipDiv;

/* Counts the reads of x in e (through what variables stand for); recipDiv: a division by x. */
static void CountRecipReads(expr *e, VarInfo *x)
{
	VarInfo *v;

	if(!e)
		return;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v == x)
			recipReads++;
		else if(v->subst)
			CountRecipReads(v->subst, x);
		return;
	}
	switch(e->common.kind) {
	case UNARY_N:
		CountRecipReads(e->un.arg, x);
		return;
	case BINARY_N:
		if((e->bin.op == DIV_OP || e->bin.op == DIV_VS_OP) && PlainRef(e->bin.right) &&
		   Resolve(PlainRef(e->bin.right)) == x)
			recipDiv = e;
		CountRecipReads(e->bin.left, x);
		CountRecipReads(e->bin.right, x);
		return;
	case TRINARY_N:
		CountRecipReads(e->tri.arg1, x);
		CountRecipReads(e->tri.arg2, x);
		CountRecipReads(e->tri.arg3, x);
		return;
	default:
		return;
	}
}

static void RecipSqrtVp(void)
{
	VarInfo *x;
	expr *e, *rhs, *y, *y2, *div = NULL;
	int s, t;

	for(s = 0; s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(!e || G.info[s].kind != SK_STMT || e->common.kind != BINARY_N || e->bin.op != ASSIGN_OP)
			continue;
		x = PlainRef(e->bin.left);
		rhs = e->bin.right;
		if(!x || (x = Resolve(x)) != PlainRef(e->bin.left) || x->alias || x->subst || x->cls != VC_LOCAL ||
		   x->defs != 1 || TypeLen(x->type) != 1 || rhs->common.kind != BINARY_N ||
		   rhs->bin.op != FUN_BUILTIN_OP || !IsBuiltinCall(rhs, RSX_BI_SQRT, &y, &y2) ||
		   TypeLen(rhs->common.type) != 1)
			continue;
		recipReads = 0;
		for(t = 0; t < G.nstmts && recipReads <= 1; t++) {
			if(t == s || G.removed[t] || !StmtExpr(t))
				continue;
			recipDiv = NULL;
			CountRecipReads(StmtExpr(t), x);
			if(recipDiv)
				div = recipDiv;
		}
		/* (the assignment's own left side is not counted: t skips s, and rhs does not read x) */
		if(recipReads != 1 || !div)
			continue;
		{
			Symbol *f = rhs->bin.left->sym.symbol, *g = (Symbol *) RsxArenaAlloc(sizeof(Symbol));
			expr *call = (expr *) RsxArenaAlloc(sizeof(expr)), *name = (expr *) RsxArenaAlloc(sizeof(expr));

			*g = *f;
			g->details.fun.index = RSX_BI_RSQRT;
			*name = *rhs->bin.left;
			name->sym.symbol = g;
			*call = *rhs;
			call->bin.left = name;
			e->bin.right = call;
		}
		div->bin.op = div->bin.op == DIV_OP ? MUL_OP : MUL_VS_OP;
		div = NULL;
	}
}

/* Is e "y = c ? x : y", x read as the side a self-select writes (GenAssign: computed straight
   into y under the condition)? y must not be read by x's value. */
static int SelectUse(expr *e, VarInfo *x, expr *val)
{
	VarInfo *y;
	expr *r;

	if(!e || e->common.kind != BINARY_N || (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP) ||
	   !(y = PlainRef(e->bin.left)))
		return 0;
	y = Resolve(y);
	r = e->bin.right;
	return r->common.kind == TRINARY_N && (r->tri.op == COND_OP || r->tri.op == COND_V_OP || r->tri.op == COND_SV_OP) &&
		   PlainRef(r->tri.arg2) && Resolve(PlainRef(r->tri.arg2)) == x && PlainRef(r->tri.arg3) &&
		   Resolve(PlainRef(r->tri.arg3)) == y && y != x && !ReadsVar(r->tri.arg1, x) && !ReadsVar(val, y) &&
		   SameValueType(x->type, y->type);
}

/* x if e is min(max(x, 0), 1) or max(min(x, 1), 0) (clamp(x, 0, 1)), any order of the
   arguments, of x's length; else NULL. */
static expr *UnitClampArg(expr *e)
{
	expr *p, *q, *x0, *x1, *outer[2];
	float cv[MAX_ELEMS];
	int op, k, j, i, nc;

	if(!e || e->common.kind != BINARY_N)
		return NULL;
	if(IsBuiltinCall(e, RSX_BI_MIN, &p, &q))
		op = RSX_BI_MIN;
	else if(IsBuiltinCall(e, RSX_BI_MAX, &p, &q))
		op = RSX_BI_MAX;
	else
		return NULL;
	if(!p || !q)
		return NULL;
	outer[0] = p;
	outer[1] = q;
	for(k = 0; k < 2; k++) {
		if(!IsBuiltinCall(outer[k], op == RSX_BI_MIN ? RSX_BI_MAX : RSX_BI_MIN, &x0, &x1) || !x0 || !x1 ||
		   !(nc = ConstEval(outer[1 - k], cv)))
			continue;
		for(i = 0; i < nc && cv[i] == (op == RSX_BI_MIN ? 1.0f : 0.0f); i++)
			;
		if(i < nc)
			continue;
		for(j = 0; j < 2; j++) {
			if(!(nc = ConstEval(j ? x0 : x1, cv)))
				continue;
			for(i = 0; i < nc && cv[i] == (op == RSX_BI_MIN ? 0.0f : 1.0f); i++)
				;
			if(i == nc && TypeLen((j ? x1 : x0)->common.type) == TypeLen(e->common.type))
				return j ? x1 : x0;
		}
	}
	return NULL;
}

/* Does e read x as the value a clamp to [0, 1] takes (UnitClampArg)? */
static int ClampUse(expr *e, VarInfo *x)
{
	expr *a;
	VarInfo *v;

	if(!e)
		return 0;
	if((a = UnitClampArg(e)) != NULL && (v = PlainRef(a)) != NULL && Resolve(v) == x)
		return 1;
	switch(e->common.kind) {
	case UNARY_N:
		return ClampUse(e->un.arg, x);
	case BINARY_N:
		return ClampUse(e->bin.left, x) || ClampUse(e->bin.right, x);
	case TRINARY_N:
		return ClampUse(e->tri.arg1, x) || ClampUse(e->tri.arg2, x) || ClampUse(e->tri.arg3, x);
	default:
		return 0;
	}
}

static int OnlyTested(VarInfo *x);

/* Vertex programs: "c = e != 0" (a compare with zero) with c read once, as a condition: the test
   then sets CC from e itself ("MULC RC.x, R0.x, R0.w" for all(), GenCCNode). */
static int ZeroTestUse(expr *rhs, VarInfo *x)
{
	const char *op = CompareOp(rhs);

	return !G.fp && op && (IsZeroConst(rhs->bin.right) || IsZeroConst(rhs->bin.left)) && x->uses == 1 &&
		   OnlyTested(x);
}

static void SinkSingleUses(void)
{
	VarInfo *x;
	expr *e, *rhs;
	int s, t, u, halfMad, zt;

	for(s = 0; s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(!e || G.removed[s] || e->common.kind != BINARY_N || (G.info[s].depth > 0 && G.fp) ||
		   (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP && e->bin.op != ASSIGN_GEN_OP))
			continue;
		x = PlainRef(e->bin.left);
		rhs = e->bin.right;
		if(!x || x->alias || x->subst || x->cls != VC_LOCAL || x->defs != 1 || x->uses != 1 ||
		   (x->inLoop && (G.fp || G.info[s].depth == 0 || G.info[x->first].depth != G.info[s].depth ||
						  G.info[x->last].depth != G.info[s].depth)))
			continue;		/* (in a vertex program, read and written in one stretch inside a branch) */
		u = x->last;
		zt = ZeroTestUse(rhs, x);
		if(!G.fp && !zt && !BroadcastUse(StmtExpr(x->last), x) && !SelectUse(StmtExpr(x->last), x, rhs) &&
		   !(IsMulNode(rhs) && StmtExpr(x->last) && AddendUse(StmtExpr(x->last), x)) &&
		   !(SatFoldable(rhs) && ClampUse(StmtExpr(x->last), x)) &&
		   (rhs->common.kind != UNARY_N || rhs->un.op != VECTOR_V_OP || !StmtExpr(x->last) ||
			(StmtExpr(x->last)->common.kind == BINARY_N && IsAssignOp(StmtExpr(x->last)->bin.op) &&
			 PlainRef(StmtExpr(x->last)->bin.right))))
			continue;			/* vertex programs: only vectors built where they are read, not
								   copied (built in place, ForwardOutputs); a scalar computed
								   into all of what it is broadcast to */
		/* vertex programs: also inside a loop or branch, read in the same stretch (no label or
		   branch between: the texgen selects of an if kept as a branch) */
		if(u <= s || G.removed[u] || G.info[u].depth != G.info[s].depth || TypeLen(rhs->common.type) < 1)
			continue;
		/* a product stored in a half, read once as an addend ("half4 c = 0.2 * s; c = 1 - c"):
		   one MAD there, at the precision of the instruction reading it ("MADH -s, 0.2, 1", as
		   the reference compiler) */
		halfMad = G.fp && IsTypeBase(x->type, TYPE_BASE_HALF) && IsMulNode(rhs) &&
				  SameValueType(x->type, rhs->common.type) && AddendUse(StmtExpr(u), x);
		if(!zt && !(IsOpNode(rhs) && (IsSameUnqualifiedType(x->type, rhs->common.type) || halfMad ||
							   (SameValueType(x->type, rhs->common.type) && IsTexLookup(rhs)))) &&
		   !(G.fp && HalfOfLookup(x, rhs) && SameValueType(x->type, rhs->common.type)))
			continue;
		if(!ReadsNoLocals(rhs)) {
			/* "r = reflect(i, n); d = 0.25 * r": computed there, with an output scale; "p = a * b;
			   d = c + p": a MAD there; a vertex program's vector built where it is read (perhaps
			   not at all, GenSparseOperand). Only if no statement on the way writes what it
			   reads. */
			expr *eu = StmtExpr(u), *et;
			VarInfo *w;

			if(!eu || G.info[u].kind != SK_STMT ||
			   (!zt && ((!IsSameUnqualifiedType(x->type, rhs->common.type) && !halfMad) ||
			   eu->common.kind != BINARY_N || !IsAssignOp(eu->bin.op) ||
			   !((SatFoldable(rhs) && (ScaledUse(eu, x) == 1 || (ScaledUse(eu, x) == 2 && IsMulNode(rhs)))) ||
				 (IsMulNode(rhs) && AddendUse(eu, x)) ||
				 (!G.fp && BroadcastUse(eu, x)) || (!G.fp && SelectUse(eu, x, rhs)) ||
				 (!G.fp && rhs->common.kind == UNARY_N && rhs->un.op == VECTOR_V_OP)))))
				continue;
			for(t = s + 1; t <= u; t++) {
				if(G.removed[t] || (zt && t == u))
					continue;		/* (the test: it reads before it writes) */
				et = StmtExpr(t);
				if(!et || G.info[t].kind != SK_STMT || G.info[t].depth != G.info[s].depth || et->common.kind != BINARY_N ||
				   !IsAssignOp(et->bin.op) || !(w = Resolve(LValueBase(et->bin.left))) || ReadsVar(rhs, w))
					break;
			}
			if(t <= u)
				continue;
		}
		for(t = s + 1; t < u && G.info[t].kind == SK_STMT && G.info[t].depth == G.info[s].depth; t++)
			;
		if(t < u)
			continue;
		x->subst = rhs;
		x->substLoc = &G.stmts[s]->commonst.loc;
		x->sunk = 1;
		G.removed[s] = 1;
	}
}

static int ConstEval(expr *e, float *val);

static VarInfo *WrittenComps(expr *e, int *mask);
static void NoteReads(expr *e, int comps);

/* The components of x that statement e writes unconditionally (0: none, or not only x). */
static int AssignedComps(expr *e, VarInfo *x)
{
	VarInfo *v;
	int mask;

	if(!e || e->common.kind != BINARY_N || !IsAssignOp(e->bin.op) || e->bin.op == ASSIGN_COND_OP)
		return 0;
	if((v = PlainRef(e->bin.left)) != NULL)
		return Resolve(v) == x && e->bin.op != ASSIGN_MASKED_KV_OP ? (1 << TypeLen(x->type)) - 1 :
			   Resolve(v) == x ? SUBOP_GET_MASK(e->bin.subop) : 0;
	return (v = WrittenComps(e, &mask)) != NULL && v == x ? mask : 0;
}

/*
 * Vertex programs: "x = float4(a, b, c, 1)" with x assigned only there and read only by dot (the
 * point of mul(M, x)): the dots become DPH x.xyz (GenBuiltin), and x.w is not written. The same
 * for "float4(a, b, c, 0)" (a direction): DP3 x.xyz.
 */
static expr *Unsubst(expr *e);

static void MarkHomogeneousPoints(void)
{
	VarInfo *x;
	expr *e, *c, *l, *last;
	float val[4];
	int s, t, n;

	for(s = 0; !G.fp && s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(!e || G.removed[s] || G.info[s].kind != SK_STMT || e->common.kind != BINARY_N ||
		   (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP) || !(x = PlainRef(e->bin.left)))
			continue;
		x = Resolve(x);
		if(x->cls != VC_LOCAL || x->subst || x->alias || x->defs != 1 || TypeLen(x->type) != 4)
			continue;
		c = Unsubst(e->bin.right);
		if(c->common.kind != UNARY_N || c->un.op != VECTOR_V_OP)
			continue;
		for(l = c->un.arg, n = 0, last = NULL; l; l = l->bin.right) {
			last = l->bin.left;
			n += TypeLen(last->common.type);
		}
		if(n != 4 || !last || TypeLen(last->common.type) != 1 || ConstEval(last, val) != 1 ||
		   (val[0] != 1.0f && val[0] != 0.0f))
			continue;
		for(t = 0; t < G.nstmts; t++) {
			if(t != s && !G.removed[t] && NonDotUses(StmtExpr(t), x))
				break;
		}
		x->homPoint = t == G.nstmts ? (val[0] == 1.0f ? 1 : 2) : 0;
	}
}

/*
 * "c = a * b + d; c.a = 1.0": the first statement's w is overwritten before anything reads it,
 * so it need not be computed. Records, per assignment to a local, the components a later
 * unconditional write replaces before any read (a straight run of statements only).
 */
static void FindOverwrittenComps(void)
{
	VarInfo *x, *v;
	expr *e, *et;
	int s, t, pending, dead, r, w;

	MarkHomogeneousPoints();
	for(v = G.vars; v; v = v->next)
		v->readMask = 0;
	for(s = 0; s < G.nstmts; s++) {
		if(!G.removed[s])
			NoteReads(StmtExpr(s), 0xf);
	}
	for(v = G.vars; v; v = v->next)
		v->allReads = v->readMask;
	for(s = 0; s < G.nstmts; s++) {
		G.info[s].deadComps = 0;
		e = StmtExpr(s);
		if(!e || G.removed[s] || G.info[s].kind != SK_STMT || e->common.kind != BINARY_N ||
		   !IsAssignOp(e->bin.op) || !(x = Resolve(LValueBase(e->bin.left))) || x->cls != VC_LOCAL ||
		   TypeLen(x->type) < 2 || !(pending = AssignedComps(e, x)))
			continue;
		/* components nothing reads ("half4 c = ...; ... c.rgb" only) */
		dead = pending & ~x->allReads;
		pending &= x->allReads;
		if(G.info[s].depth > 0)
			pending = 0;
		for(t = s + 1; t < G.nstmts && pending; t++) {
			if(G.removed[t])
				continue;
			if(G.info[t].kind != SK_STMT || G.info[t].depth > 0)
				break;
			et = StmtExpr(t);
			for(v = G.vars; v; v = v->next)
				v->readMask = 0;
			NoteReads(et, 0xf);
			r = x->readMask;
			pending &= ~r;
			w = AssignedComps(et, x);
			dead |= pending & w;
			pending &= ~w;
		}
		if(dead == AssignedComps(e, x))
			continue;			/* all of it: RemoveDeadStores' business */
		G.info[s].deadComps = dead;
	}
}

/* Replaces "v * x" and "x * v" in e by "v / y" (y itself: a copy would lose the version
   RenameVersions gave the reference). */
static void MulToDiv(expr *e, VarInfo *x, expr *y)
{
	VarInfo *v;
	expr *t;
	int i;

	if(!e)
		return;
	switch(e->common.kind) {
	case UNARY_N:
		MulToDiv(e->un.arg, x, y);
		return;
	case BINARY_N:
		if(e->bin.op == MUL_OP || e->bin.op == MUL_VS_OP || e->bin.op == MUL_SV_OP) {
			for(i = 0; i < 2; i++) {
				v = PlainRef(i ? e->bin.right : e->bin.left);
				if(!v || Resolve(v) != x || (e->bin.op == MUL_VS_OP && !i) || (e->bin.op == MUL_SV_OP && i))
					continue;
				if(i == 0) {			/* x * v: v / y */
					t = e->bin.left;
					e->bin.left = e->bin.right;
					e->bin.right = t;
				}
				e->bin.op = e->bin.op == MUL_OP ? DIV_OP : DIV_VS_OP;
				e->bin.right = y;
				MulToDiv(e->bin.left, x, y);
				return;
			}
		}
		MulToDiv(e->bin.left, x, y);
		MulToDiv(e->bin.right, x, y);
		return;
	case TRINARY_N:
		MulToDiv(e->tri.arg1, x, y);
		MulToDiv(e->tri.arg2, x, y);
		MulToDiv(e->tri.arg3, x, y);
		return;
	default:
		return;
	}
}

/*
 * "r = 1.0 / s; c = v * r; w = r" (fragment programs): "c = v / s" is one DIV, and r is read
 * once less, maybe only where it can be computed into its destination.
 */
static void RcpToDiv(void)
{
	VarInfo *x, *y;
	expr *e, *rhs;
	float val[4];
	int s, t, n, i;

	CountRefs();
	for(s = 0; s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(!e || G.removed[s] || G.info[s].kind != SK_STMT || e->common.kind != BINARY_N ||
		   (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP))
			continue;
		x = PlainRef(e->bin.left);
		rhs = e->bin.right;
		if(!x || x->alias || x->subst || x->cls != VC_LOCAL || x->defs != 1 || x->inLoop ||
		   TypeLen(x->type) != 1 || rhs->common.kind != BINARY_N || rhs->bin.op != DIV_OP ||
		   (n = ConstEval(rhs->bin.left, val)) < 1 || !(y = PlainRef(rhs->bin.right)) ||
		   !ReadsStable(rhs->bin.right, s))
			continue;
		for(i = 0; i < n && val[i] == 1.0f; i++)
			;
		if(i < n || Resolve(y)->cls == VC_LOCAL && Resolve(y)->inLoop)
			continue;
		for(t = s + 1; t < G.nstmts; t++) {
			if(!G.removed[t])
				MulToDiv(StmtExpr(t), x, rhs->bin.right);
		}
	}
}

/* Does e assign to v anywhere, also inside its operands? */
static int Assigns(expr *e, VarInfo *v)
{
	if(!e)
		return 0;
	switch(e->common.kind) {
	case UNARY_N:
		return Assigns(e->un.arg, v);
	case BINARY_N:
		if(IsAssignOp(e->bin.op) && Resolve(LValueBase(e->bin.left)) == v)
			return 1;
		return Assigns(e->bin.left, v) || Assigns(e->bin.right, v);
	case TRINARY_N:
		if(IsCondAssignOp(e->tri.op) && Resolve(LValueBase(e->tri.arg1)) == v)
			return 1;
		return Assigns(e->tri.arg1, v) || Assigns(e->tri.arg2, v) || Assigns(e->tri.arg3, v);
	default:
		return 0;
	}
}

/* Is v assigned by a statement from..to? */
static int AssignedIn(VarInfo *v, int from, int to)
{
	int s;

	for(s = from; s <= to; s++) {
		if(Assigns(StmtExpr(s), v))
			return 1;
	}
	return 0;
}

/*
 * Inside a loop or a branch, values change from one pass to the next: a copy there is forwarded
 * only where all its reads follow it in one pass through the same part of the code. From the
 * copy s (the variable's first mention) to its last read every statement lies at s's depth or
 * deeper, with no label or branch at s's own depth (a join, or the loop's way back); deeper ones
 * enclose whole ifs and loops that the reads may sit in. (The inlined light structure of a loop
 * over lights, "Light l = light[i]", then reads the uniforms where it is read.)
 */
static int InnerCopyRegion(int s, VarInfo *x)
{
	int d = G.info[s].depth, t;

	if(x->first == s && x->last > s) {
		for(t = s + 1; t <= x->last; t++)
			if(G.info[t].depth < d || (G.info[t].depth == d && G.info[t].kind != SK_STMT))
				return 0;
		return 1;
	}
	return 0;
}

/* Up to where the value of a copy at s is needed whose last read is at last: a loop the copy is not in
   reads it again in each round ("l = a; for(...) { c += l; a = c; }"). */
static int CopyNeededTo(int s, int last)
{
	int i, more;

	do {
		for(i = more = 0; i < G.nloops; i++)
			if(G.loops[i].top > s && G.loops[i].top <= last && last < G.loops[i].bottom) {
				last = G.loops[i].bottom;
				more = 1;
			}
	} while(more);
	return last;
}

static int SameVector(expr *a, expr *b);

/* Vertex programs: "float3(f, f, f)" or "float3(f)" with f a scalar pure leaf: read where it is
   read, broadcast from f's register, no code (GenNode). */
static int BroadcastCtor(expr *e, int s)
{
	expr *li;

	if(G.fp || e->common.kind != UNARY_N || e->un.op != VECTOR_V_OP || !(li = e->un.arg) || !li->bin.left ||
	   TypeLen(li->bin.left->common.type) != 1 || !PlainRef(li->bin.left) || !IsPureLeaf(li->bin.left, s))
		return 0;
	for(; li; li = li->bin.right)
		if(!li->bin.left || !SameVector(li->bin.left, e->un.arg->bin.left))
			return 0;
	return 1;
}

/* Gives the const tables still read their registers, once the elements at known indices have
   become constants (ConstEval). */
static void PlaceTables(void)
{
	VarInfo *v;
	stmt *st;
	int s;

	G.tablesPlaced = 1;
	for(v = G.vars; v; v = v->next) {
		if(v->sym->kind != VARIABLE_S || !v->sym->details.var.consttable)
			continue;
		for(s = 0; s < G.nstmts; s++) {
			st = G.stmts[s];
			if(!G.removed[s] && G.info[s].kind != SK_LABEL &&
			   (st->commonst.kind != EXPR_STMT || ReadsVar(st->exprst.exp, v))) {
				v->homeIndex = TableHome(v);
				break;
			}
		}
	}
}

static expr *WholeOfElements(expr *e);
static expr *ConstNodeOf(expr *e, float *val, int n);

static expr *ConstGiven(Type *t, expr *e);

static void PropagateCopies(void)
{
	VarInfo *x, *y;
	expr *e, *given;
	int s;

	for(s = 0; s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(!e || e->common.kind != BINARY_N || G.info[s].kind != SK_STMT)
			continue;
		if(e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP && e->bin.op != ASSIGN_GEN_OP)
			continue;
		x = PlainRef(e->bin.left);
		if(!x || x->alias || x->subst || x->cls != VC_LOCAL || x->defs != 1)
			continue;
		if(G.info[s].depth > 0 && !InnerCopyRegion(s, x))
			continue;		/* values change per pass */
		pureUntil = G.info[s].depth > 0 ? CopyNeededTo(s, x->last) : -1;
		pureLastRead = G.info[s].depth == 0 ? x->last : -1;
		if(e->bin.right->common.kind == UNARY_N && e->bin.right->un.op == VECTOR_V_OP) {
			expr *whole = WholeOfElements(e->bin.right);

			if(whole)
				e->bin.right = whole;		/* "t = float2(u.x, u.y)": a copy of u */
		}
		/* "half h = 48.0 * w" of floats: rounded once more; "k = k + k" of fixed: cut */
		if((IsTypeBase(x->type, TYPE_BASE_HALF) || IsTypeBase(x->type, TYPE_BASE_FIXED)) &&
		   (GetBase(e->bin.right->common.type) != GetBase(x->type) || IsOpNode(e->bin.right)) &&
		   (given = ConstGiven(x->type, e->bin.right)) != NULL)
			e->bin.right = given;
		y = Resolve(PlainRef(SkipAddZero(e->bin.right)));
		if(!y && CompareOp(e->bin.right) && IsPureLeaf(e->bin.right->bin.left, s) &&
		   IsPureLeaf(e->bin.right->bin.right, s) && OnlyTested(x)) {
			/* "c = a > b" only tested: each test compares again, "a > 0" as MOVC a with GT */
			x->subst = e->bin.right;
			x->substLoc = &G.stmts[s]->commonst.loc;
			G.removed[s] = 1;
			continue;
		}
		if(!y) {
			float kv[4];

			if(TypeLen(x->type) >= 1 && e->bin.right->common.kind != CONST_N &&
			   ConstBools(e->bin.right, kv) == TypeLen(x->type))
				e->bin.right = ConstNodeOf(e->bin.right, kv, TypeLen(x->type));		/* "b = 1 < 2": true */
			if((IsPureLeaf(e->bin.right, s) || IsHomogeneousSubst(x, e->bin.right, s) || IsIndexCast(x, e->bin.right, s) ||
				(TypeLen(x->type) >= 1 && ConstEval(e->bin.right, kv) == TypeLen(e->bin.right->common.type)) ||
				ForwardIntoCtor(x, e->bin.right, s) || BroadcastCtor(e->bin.right, s)) &&
			   SameValueType(x->type, e->bin.right->common.type)) {
				x->subst = e->bin.right;
				x->substLoc = &G.stmts[s]->commonst.loc;
				G.removed[s] = 1;
			}
			continue;
		}
		if(x == y || y->cls == VC_OUTPUT || y->cls == VC_UNSUPPORTED)
			continue;
		if(!SameValueType(x->type, y->type))
			continue;
		/* y must keep the value while x is read: written again only after x's last read (a loop
		   unrolled into copies of its body reuses its locals) */
		if(y->cls == VC_LOCAL && y->lastDef > s && (x->last < 0 || AssignedIn(y, s + 1, CopyNeededTo(s, x->last))))
			continue;
		if(y->subst && !LeavesKept(y->subst, s))
			continue;		/* and so must what an expression standing for y reads */
		x->alias = y;
		G.removed[s] = 1;
	}
	pureUntil = -1;
	pureLastRead = -1;
}

static int WritesDestTwice(expr *e);

/* Statements s + 1 .. u in the straight stretch from s (no label or branch, s's depth); u, if it
   assigns y, a plain assignment computed in one write, so that it reads before it writes. */
static int LastReadWrites(int s, int u, VarInfo *y)
{
	expr *e = StmtExpr(u);
	VarInfo *b;
	int t;

	for(t = s + 1; t <= u; t++)
		if(G.info[t].kind != SK_STMT || G.info[t].depth != G.info[s].depth)
			return 0;
	if(!Assigns(e, y))
		return 1;
	return e && e->common.kind == BINARY_N && (e->bin.op == ASSIGN_OP || e->bin.op == ASSIGN_V_OP) &&
		   (b = LValueBase(e->bin.left)) != NULL && Resolve(b) == y && !WritesDestTwice(e->bin.right);
}

/*
 * A local matrix (or array) written only row by row, "m[0] = a; m[1] = b; ...", each row once by
 * a value that keeps from there on (a uniform's element, a variable not written again: see
 * IsPureLeaf), and read only as rows with a constant index after they are written: each read
 * "m[k]" becomes the row's value. The copies go; "float4x3 P = { a, b, c, d }; mul(t, P)" with
 * a..d uniforms reads the uniforms, as the reference compiler does, instead of a register each
 * one is copied to. (PropagateCopies forwards whole variables only.)
 */
#define MAX_FWD_ROWS 16

static void RoundConst(int base, float *val, int n, int cut);

static int fwdBad;
static expr *SwizzleOf(expr *x, int mask, int n);

/* e with the reads of x's rows replaced (replace) or checked: fwdBad set where x is read whole,
   by a dynamic index, before its row is written or after nothing wrote it. */
static expr *ForwardRowsIn(expr *e, VarInfo *x, expr **rows, const int *rowStmt, int s, int replace)
{
	VarInfo *v;
	expr *r;
	int k;

	if(!e || fwdBad)
		return e;
	if((v = PlainRef(e)) != NULL) {
		if(Resolve(v) == x)
			fwdBad = 1;
		return e;			/* (one that stands for a row of x is replaced itself) */
	}
	switch(e->common.kind) {
	case UNARY_N:
		/* "m._m10_m11_m12_m13" (mul(m, v) reads its rows so): elements of one row, that row's value */
		if(e->un.op == SWIZMAT_Z_OP && (v = PlainRef(e->un.arg)) != NULL && Resolve(v) == x) {
			int mask = SUBOP_GET_MASK16(e->un.subop), n = SUBOP_GET_T2(e->un.subop), i, row, m = 0, len;

			row = (mask >> 2) & 3;
			if(n < 2 || row >= MAX_FWD_ROWS || !rows[row] || rowStmt[row] >= s) {
				fwdBad = 1;
				return e;
			}
			for(i = 0; i < n; i++) {
				if(((mask >> (i * 4 + 2)) & 3) != row) {
					fwdBad = 1;
					return e;
				}
				m |= ((mask >> (i * 4)) & 3) << (i * 2);
			}
			if(!replace)
				return e;
			len = TypeLen(rows[row]->common.type);
			for(i = 0; i < n && ((m >> (i * 2)) & 3) == i; i++)
				;
			return i == n && n == len ? rows[row] : SwizzleOf(rows[row], m, n);
		}
		r = ForwardRowsIn(e->un.arg, x, rows, rowStmt, s, replace);
		if(replace)
			e->un.arg = r;
		return e;
	case BINARY_N:
		if(e->bin.op == ARRAY_INDEX_OP && (v = PlainRef(e->bin.left)) != NULL && Resolve(v) == x) {
			if(!ConstIndex(e->bin.right, &k) || k < 0 || k >= MAX_FWD_ROWS || !rows[k] || rowStmt[k] >= s) {
				fwdBad = 1;
				return e;
			}
			return replace ? rows[k] : e;
		}
		r = ForwardRowsIn(e->bin.left, x, rows, rowStmt, s, replace);
		if(replace)
			e->bin.left = r;
		r = ForwardRowsIn(e->bin.right, x, rows, rowStmt, s, replace);
		if(replace)
			e->bin.right = r;
		return e;
	case TRINARY_N:
		r = ForwardRowsIn(e->tri.arg1, x, rows, rowStmt, s, replace);
		if(replace)
			e->tri.arg1 = r;
		r = ForwardRowsIn(e->tri.arg2, x, rows, rowStmt, s, replace);
		if(replace)
			e->tri.arg2 = r;
		r = ForwardRowsIn(e->tri.arg3, x, rows, rowStmt, s, replace);
		if(replace)
			e->tri.arg3 = r;
		return e;
	default:
		return e;
	}
}

/* The statement, removed, whose right side v stands for (PropagateCopies), or -1. */
static int SubstStmt(VarInfo *v)
{
	expr *e;
	int s;

	for(s = 0; s < G.nstmts; s++) {
		e = G.stmts[s]->commonst.kind == EXPR_STMT ? G.stmts[s]->exprst.exp : NULL;
		if(G.removed[s] && e && e->common.kind == BINARY_N && IsAssignOp(e->bin.op) && e->bin.right == v->subst &&
		   Resolve(PlainRef(e->bin.left)) == v)
			return s;
	}
	return -1;
}

/* The constant e a variable (or a matrix's row) of type t is given: its node, rounded where t is half
   or fixed and e not, cut where t is fixed; NULL if e is not constant. */
static expr *ConstGiven(Type *t, expr *e)
{
	float val[4];
	int n = TypeLen(e->common.type), base = GetBase(t);

	if(n < 1 || n > 4 || TypeLen(t) != n || !IsFloatLikeBase(base) || !IsFloatLikeBase(GetBase(e->common.type)) ||
	   ConstEval(e, val) != n)
		return NULL;
	if((base == GetBase(e->common.type) && !(base == TYPE_BASE_FIXED && IsOpNode(e))) ||
	   (base != TYPE_BASE_HALF && base != TYPE_BASE_FIXED))
		return e->common.kind == CONST_N ? e : ConstNodeOf(e, val, n);
	RoundConst(base, val, n, 1);
	if(n == 1 && IsScalar(t))
		return (expr *) NewFConstNode(FCONST_OP, val[0], base);
	return (expr *) NewFConstNodeV(FCONST_V_OP, val, n, base);
}

static int ForwardMatrixRows(void)
{
	VarInfo *x, *y;
	expr *e, *l, *rows[MAX_FWD_ROWS];
	int s, t, k, n, rowStmt[MAX_FWD_ROWS], any = 0;

	for(s = 0; s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(!e || e->common.kind != BINARY_N || G.info[s].kind != SK_STMT ||
		   (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP && e->bin.op != ASSIGN_GEN_OP))
			continue;
		l = e->bin.left;
		if(l->common.kind != BINARY_N || l->bin.op != ARRAY_INDEX_OP || !(x = PlainRef(l->bin.left)))
			continue;
		x = Resolve(x);
		if(x->cls != VC_LOCAL || x->alias || x->subst || x->inLoop || !IsArray(x->type) ||
		   x->type->arr.numels > MAX_FWD_ROWS || x->defs != x->type->arr.numels)
			continue;
		/* its row writes: x->defs of them from s on, each "x[k] = value that keeps" */
		n = x->type->arr.numels;
		for(k = 0; k < n; k++) {
			rows[k] = NULL;
			rowStmt[k] = G.nstmts;
		}
		for(t = s, k = 0; t < G.nstmts && k < x->defs; t++) {
			expr *f = StmtExpr(t), *fl, *given;
			int idx;

			if(!f || f->common.kind != BINARY_N || !IsAssignOp(f->bin.op) || Resolve(LValueBase(f->bin.left)) != x)
				continue;
			fl = f->bin.left;
			if(G.info[t].kind != SK_STMT || G.info[t].depth > 0 || f->bin.op == ASSIGN_MASKED_KV_OP ||
			   fl->common.kind != BINARY_N || fl->bin.op != ARRAY_INDEX_OP || PlainRef(fl->bin.left) == NULL ||
			   !ConstIndex(fl->bin.right, &idx) || idx < 0 || idx >= n || rows[idx] ||
			   !((given = ConstGiven(x->type->arr.eltype, f->bin.right)) != NULL || IsPureLeaf(f->bin.right, t)) ||
			   !SameValueType(x->type->arr.eltype, f->bin.right->common.type))
				break;
			if(given)
				f->bin.right = given;		/* "n[0] = 48 * m[0]" of constants, m's row forwarded before */
			rows[idx] = f->bin.right;
			rowStmt[idx] = t;
			k++;
		}
		if(k < x->defs)
			continue;
		/* every other mention of x reads a written row */
		fwdBad = 0;
		for(t = 0; t < G.nstmts && !fwdBad; t++) {
			if(G.removed[t] || G.info[t].kind == SK_LABEL)
				continue;
			if(G.stmts[t]->commonst.kind != EXPR_STMT ||
			   (G.info[t].kind == SK_BRANCH && G.stmts[t]->exprst.exp && ReadsVar(G.stmts[t]->exprst.exp, x))) {
				fwdBad = 1;		/* (not expected: the passes see expression statements) */
				break;
			}
			if(!(e = StmtExpr(t)))
				continue;
			for(k = 0; k < n && rowStmt[k] != t; k++)
				;
			if(k < n) {
				ForwardRowsIn(e->bin.right, x, rows, rowStmt, t, 0);
				continue;
			}
			ForwardRowsIn(e, x, rows, rowStmt, t, 0);
		}
		/* a variable that stands for a row ("p = m[0]", a function's parameter): replaced in what it
		   stands for, the right side of its one assignment (removed) */
		for(y = G.vars; y && !fwdBad; y = y->next)
			if(y->subst && ReadsVar(y->subst, x)) {
				if((t = SubstStmt(y)) < 0)
					fwdBad = 1;
				else
					ForwardRowsIn(y->subst, x, rows, rowStmt, t, 0);
			}
		if(fwdBad)
			continue;
		for(y = G.vars; y; y = y->next)
			if(y->subst && ReadsVar(y->subst, x)) {
				t = SubstStmt(y);
				y->subst = ForwardRowsIn(y->subst, x, rows, rowStmt, t, 1);
				G.stmts[t]->exprst.exp->bin.right = y->subst;
			}
		for(t = 0; t < G.nstmts; t++) {
			if(!(e = StmtExpr(t)))
				continue;
			for(k = 0; k < n && rowStmt[k] != t; k++)
				;
			if(k < n)
				G.removed[t] = 1;
			else
				G.stmts[t]->exprst.exp = ForwardRowsIn(e, x, rows, rowStmt, t, 1);
		}
		any = 1;
	}
	return any;
}

static int ConstValues(expr *e, float *val);

/* The value of a scalar condition made of literals, substituted variables, !, &&, || and
   comparisons; 0 if it is not constant. */
static int ConstCond(expr *e, float *val)
{
	VarInfo *v;
	float a, b;

	if(!e || TypeLen(e->common.type) != 1)
		return 0;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		return v->subst && ConstCond(v->subst, val);
	}
	if(ConstBools(e, val) == 1 || ConstEval(e, val) == 1)
		return 1;
	switch(e->common.kind) {
	case CONST_N:
		return ConstValues(e, val) == 1;
	case UNARY_N:
		if(e->un.op != BNOT_OP || !ConstCond(e->un.arg, &a))
			return 0;
		*val = a == 0.0f;
		return 1;
	case BINARY_N:
		if(!ConstCond(e->bin.left, &a) || !ConstCond(e->bin.right, &b))
			return 0;
		switch(e->bin.op) {
		case BAND_OP: *val = a != 0.0f && b != 0.0f; return 1;
		case BOR_OP: *val = a != 0.0f || b != 0.0f; return 1;
		case EQ_OP: *val = a == b; return 1;
		case NE_OP: *val = a != b; return 1;
		case LT_OP: *val = a < b; return 1;
		case GT_OP: *val = a > b; return 1;
		case LE_OP: *val = a <= b; return 1;
		case GE_OP: *val = a >= b; return 1;
		default: return 0;
		}
	default:
		return 0;
	}
}

/* Conditional writes under a constant condition: dropped, or made plain writes. */
/* "b ? x : y" with b known (a constant, or a local only assigned one) becomes x or y. */
static void FoldCondExprs(expr **pe)
{
	expr *e = *pe;
	float c;

	if(!e)
		return;
	switch(e->common.kind) {
	case UNARY_N:
		FoldCondExprs(&e->un.arg);
		return;
	case BINARY_N:
		FoldCondExprs(&e->bin.left);
		FoldCondExprs(&e->bin.right);
		return;
	case TRINARY_N:
		if((e->tri.op == COND_OP || e->tri.op == COND_SV_OP) && ConstCond(e->tri.arg1, &c)) {
			*pe = c != 0.0f ? e->tri.arg2 : e->tri.arg3;
			FoldCondExprs(pe);
			return;
		}
		FoldCondExprs(&e->tri.arg1);
		FoldCondExprs(&e->tri.arg2);
		FoldCondExprs(&e->tri.arg3);
		return;
	default:
		return;
	}
}

static int IsBuiltinCall(expr *e, int index, expr **a0, expr **a1);
static int foldedZero;			/* FoldConstExprs folded a product with 0 */

/* Does e evaluate to a constant whose components are all 0 (see ConstEval)? */
static int IsZeroValue(expr *e)
{
	float v[4];
	int n, i;

	if((n = ConstEval(e, v)) < 1)
		return 0;
	for(i = 0; i < n && v[i] == 0.0f; i++)
		;
	return i == n;
}

/* A constant node holding val (n components) in e's type. */
static expr *ConstNodeOf(expr *e, float *val, int n)
{
	int base = GetBase(e->common.type);

	if(n == 1 && IsScalar(e->common.type))
		return (expr *) NewFConstNode(FCONST_OP, val[0], base);
	return (expr *) NewFConstNodeV(FCONST_V_OP, val, n, base);
}

static int IsAddSub(expr *e, int *sub)
{
	if(e->common.kind != BINARY_N)
		return 0;
	switch(e->bin.op) {
	case ADD_OP: case ADD_V_OP: case ADD_SV_OP: case ADD_VS_OP:
		*sub = 0;
		return 1;
	case SUB_OP: case SUB_V_OP: case SUB_SV_OP: case SUB_VS_OP:
		*sub = 1;
		return 1;
	default:
		return 0;
	}
}

static int IsMul(expr *e)
{
	return e->common.kind == BINARY_N &&
		   (e->bin.op == MUL_OP || e->bin.op == MUL_V_OP || e->bin.op == MUL_SV_OP || e->bin.op == MUL_VS_OP);
}

static int PrecOf(expr *e);
static int CutsFixed(expr *e);

/*
 * One side of e (+, -, *) a constant k, the other x: *x, k (n components, a scalar repeated) and
 * the sign of x (-1 for "k - x"). 0 if neither side is constant, or both are.
 */
static int SplitConstSide(expr *e, int n, expr **x, float *k, int *sx)
{
	float v[4];
	int nv, i, sub = 0;

	if(!IsAddSub(e, &sub) && !IsMul(e))
		return 0;
	if((nv = ConstEval(e->bin.right, v)) > 0 && !ConstEval(e->bin.left, k)) {
		*x = e->bin.left;
		*sx = 1;
		for(i = 0; i < n; i++)
			k[i] = sub ? -v[nv == 1 ? 0 : i] : v[nv == 1 ? 0 : i];
	} else if((nv = ConstEval(e->bin.left, v)) > 0 && !ConstEval(e->bin.right, k)) {
		*x = e->bin.right;
		*sx = sub ? -1 : 1;
		for(i = 0; i < n; i++)
			k[i] = v[nv == 1 ? 0 : i];
	} else {
		return 0;
	}
	if(nv != 1 && nv != n)
		return 0;
	return 1;
}

/* The value a vector constructor rebuilds from its elements in order, "half2(uv.x, uv.y)" is uv
   (of the constructor's type); NULL if it builds anything else. */
static expr *WholeOfElements(expr *e)
{
	expr *li, *a, *v = NULL;
	int n = TypeLen(e->common.type), i = 0, mask, len, k;

	for(li = e->un.arg; li; li = li->bin.right) {
		if(li->common.kind != BINARY_N || li->bin.op != EXPR_LIST_OP)
			return NULL;
		a = li->bin.left;
		if(!a || a->common.kind != UNARY_N || a->un.op != SWIZZLE_Z_OP)
			return NULL;
		mask = SUBOP_GET_MASK(a->un.subop);
		len = TypeLen(a->common.type);
		for(k = 0; k < len; k++)
			if(((mask >> (2 * k)) & 3) != i + k)
				return NULL;
		i += len;
		if(!v) {
			v = a->un.arg;
			if(!PlainRefBase(v))
				return NULL;
		} else if(PlainRefBase(a->un.arg) != PlainRefBase(v) || PlainRef(a->un.arg) != PlainRef(v))
			return NULL;
	}
	if(!v || i != n || TypeLen(v->common.type) != n || GetBase(v->common.type) != GetBase(e->common.type) ||
	   !IsVector(v->common.type, &k))
		return NULL;
	return v;
}

/*
 * "(1 - f) * a" (or "a * (1 - f)"), a a variable, as "a - f * a": one MAD ("MAD -f, a, a") where
 * the sum it is in adds another product, a lerp written out ("(1 - f) * a + f * b"), as the
 * reference compiler computes it. (Not otherwise: scaled again or added to a sum, the subtraction
 * would not join the instruction after it.)
 */
static void OneMinusTimes(expr **pe, int n)
{
	expr *e = *pe, *a, *y, *f, *m;
	float one[4], k[4];
	int i, j, sub, nk, nf, base = GetBase(e->common.type);

	if(!IsMul(e) || TypeLen(e->common.type) != n)
		return;
	for(i = 0; i < 2; i++) {
		a = i ? e->bin.left : e->bin.right;
		y = i ? e->bin.right : e->bin.left;
		if(!IsAddSub(y, &sub) || !sub || CutsFixed(y) || TypeLen(a->common.type) != n ||
		   !(PlainRef(a) || (a->common.kind == UNARY_N && a->un.op == SWIZZLE_Z_OP && PlainRef(a->un.arg))) ||
		   (nk = ConstEval(y->bin.left, one)) < 1 || ConstEval(y->bin.right, k))
			continue;
		for(j = 0; j < nk && one[j] == 1.0f; j++)
			;
		f = y->bin.right;
		nf = TypeLen(f->common.type);
		if(j < nk || (nf != n && nf != 1))
			continue;
		m = (expr *) NewBinopSubNode(n == 1 ? MUL_OP : nf == 1 ? MUL_SV_OP : MUL_V_OP,
									 n == 1 ? SUBOP_S(base) : SUBOP_V(n, base), f, a);
		m->bin.type = e->common.type;
		*pe = (expr *) NewBinopSubNode(n == 1 ? SUB_OP : SUB_V_OP, n == 1 ? SUBOP_S(base) : SUBOP_V(n, base), a, m);
		(*pe)->bin.type = e->common.type;
		return;
	}
}

static int foldStmt = -1, foldDef;		/* FoldConstExprs: the statement folded; one it read through */

/* Does e compute the same at statement t as at statement s < t: reads only inputs, uniforms,
   samplers and locals written once, before s, and assigns nothing? */
static int SameValueLater(expr *e, int s)
{
	VarInfo *y;
	expr *li;

	if(!e)
		return 1;
	if((y = PlainRef(e)) != NULL) {
		y = Resolve(y);
		return y->cls == VC_INPUT || y->cls == VC_UNIFORM || y->cls == VC_SAMPLER ||
			   (y->cls == VC_LOCAL && y->defs == 1 && y->lastDef < s);
	}
	switch(e->common.kind) {
	case CONST_N:
		return 1;
	case UNARY_N:
		return SameValueLater(e->un.arg, s);
	case BINARY_N:
		if(IsAssignOp(e->bin.op) || e->bin.op == ARRAY_INDEX_OP || e->bin.op == MEMBER_SELECTOR_OP)
			return 0;
		if(e->bin.op == FUN_CALL_OP || e->bin.op == FUN_BUILTIN_OP) {
			for(li = e->bin.right; li; li = li->bin.right)
				if(li->common.kind != BINARY_N || (li->bin.op != EXPR_LIST_OP && li->bin.op != FUN_ARG_OP) ||
				   !SameValueLater(li->bin.left, s))
					return 0;
			return 1;
		}
		return SameValueLater(e->bin.left, s) && SameValueLater(e->bin.right, s);
	case TRINARY_N:
		return !IsCondAssignOp(e->tri.op) && SameValueLater(e->tri.arg1, s) && SameValueLater(e->tri.arg2, s) &&
			SameValueLater(e->tri.arg3, s);
	default:
		return 0;
	}
}

/* The expression a reference to a local read once stands for, where folding may see through it
   ("v = a * 32; ... 0.5 * v"): copy propagation substituted it, or the local is assigned once by
   an earlier statement of the straight run of foldStmt (foldDef then names it). */
static int ConstScalar(expr *e, float *val);
static int SameVector(expr *a, expr *b);

/* A scalar for every element of a vector: a cast of a scalar, or a swizzle of one (".xxxx"). */
static int IsBroadcast(expr *e)
{
	return e->common.kind == UNARY_N && (e->un.op == CAST_CS_OP || e->un.op == SWIZZLE_Z_OP) &&
		   TypeLen(e->un.arg->common.type) == 1 && TypeLen(e->common.type) > 1;
}

static expr *SubstOnce(expr *e)
{
	VarInfo *v = PlainRef(e);
	expr *d;
	int k;

	foldDef = -1;
	if(v && v->alias && v->uses == 1)
		v = Resolve(v);		/* through a copy read once (its reads count those of the copy) */
	if(!v || v->uses != 1 || v->defs != 1 || v->inLoop || v->alias || v->cls != VC_LOCAL)
		return e;
	if(v->subst)
		return TypeLen(v->subst->common.type) == TypeLen(e->common.type) ? v->subst : e;
	if(foldStmt < 0 || v->lastDef < 0 || v->lastDef >= foldStmt || G.removed[v->lastDef])
		return e;
	for(k = v->lastDef; k <= foldStmt; k++)
		if(G.info[k].kind != SK_STMT || G.info[k].depth != 0)
			return e;
	d = StmtExpr(v->lastDef);
	if(!d || d->common.kind != BINARY_N || (d->bin.op != ASSIGN_OP && d->bin.op != ASSIGN_V_OP) ||
	   !PlainRef(d->bin.left) || Resolve(PlainRef(d->bin.left)) != v || TypeLen(d->bin.right->common.type) != TypeLen(e->common.type) ||
	   !SameValueLater(d->bin.right, v->lastDef))
		return e;
	foldDef = v->lastDef;
	return d->bin.right;
}

/*
 * Folds the constant parts of e: an operation on constants (literals, and locals copy
 * propagation found to hold one, "z * two") becomes its value, and a constant added to a sum
 * with a constant ("(x + 4) + 2"), or a product scaled again ("(x * 3) * 2"), combines the two,
 * as the reference compiler does.
 */
/* The v e normalizes, written "rsqrt(dot(v, v)) * v" (the library's normalize) or normalize(v)
   (the half one), or NULL. */
static expr *NormalizedOf(expr *e)
{
	expr *r, *v, *dt, *x, *u0, *u1;
	VarInfo *p0, *p1, *pv;
	int k;

	if(e->common.kind != BINARY_N)
		return NULL;
	if(IsBuiltinCall(e, RSX_BI_NORMALIZE, &v, &x))
		return v && !x ? v : NULL;
	if(!IsMul(e))
		return NULL;
	for(k = 0; k < 2; k++) {
		r = k ? e->bin.left : e->bin.right;
		v = k ? e->bin.right : e->bin.left;
		if(TypeLen(r->common.type) != 1 || !IsBuiltinCall(r, RSX_BI_RSQRT, &dt, &x) || x ||
		   !IsBuiltinCall(dt, RSX_BI_DOT, &u0, &u1) || !u0 || !u1)
			continue;
		p0 = PlainRef(u0);
		p1 = PlainRef(u1);
		pv = PlainRef(v);
		if(p0 && p1 && pv && Resolve(p0) == Resolve(p1) && Resolve(p0) == Resolve(pv) &&
		   TypeLen(u0->common.type) == TypeLen(v->common.type))
			return v;
	}
	return NULL;
}

/* The factors of the product tree e (its own multiplication nodes): constants into k, folded
   (scalars repeated over n elements; 0 if one has another length), the others in f (at most 8).
   *nk counts the constants. 0 if a factor does not fit. */
static int ProductFactors(expr *e, int n, float *k, int *nk, expr **f, int *nf, int nested)
{
	float v[4];
	int m, i;

	if(IsMul(e) && !(nested && CutsFixed(e)))
		return ProductFactors(e->bin.left, n, k, nk, f, nf, 1) && ProductFactors(e->bin.right, n, k, nk, f, nf, 1);
	if((m = ConstEval(e, v)) >= 1) {
		if(m != 1 && m != n)
			return 0;
		for(i = 0; i < n; i++)
			k[i] *= v[m == 1 ? 0 : i];
		(*nk)++;
		return 1;
	}
	if(*nf >= 8 || !IsFloatLikeBase(GetBase(e->common.type)) ||
	   (TypeLen(e->common.type) != 1 && TypeLen(e->common.type) != n))
		return 0;
	f[(*nf)++] = e;
	return 1;
}

/* Is e a uniform read, directly, swizzled or repeated ("float3(m)": m.xxx, a conversion or a
   constructor)? */
static int UniformRead(expr *e)
{
	VarInfo *v;
	expr *l;

	e = Unsubst(e);
	if((v = PlainRef(e)) != NULL)
		return Resolve(v)->cls == VC_UNIFORM;
	if(e->common.kind == UNARY_N && (e->un.op == SWIZZLE_Z_OP ||
	   ((e->un.op == CAST_CV_OP || e->un.op == CAST_CS_OP) && TypeLen(e->un.arg->common.type) == 1)))
		return (v = PlainRef(Unsubst(e->un.arg))) != NULL && Resolve(v)->cls == VC_UNIFORM;
	if(e->common.kind != UNARY_N || e->un.op != VECTOR_V_OP || !e->un.arg)
		return 0;
	for(l = e->un.arg; l; l = l->bin.right)
		if(!l->bin.left || !(v = PlainRef(Unsubst(l->bin.left))) || Resolve(v)->cls != VC_UNIFORM)
			return 0;
	return 1;
}

/* A factor "u - x" with u a uniform and x computed (not a uniform or a constant): "x - u", its
   sign then on the product's constant, so that "(m - t) * k" and "t * (t - m)" compute t - m
   once, as the reference compiler does. */
static expr *FlippedSub(expr *e)
{
	expr *f;
	float v[4];
	int n = TypeLen(e->common.type), base = GetBase(e->common.type);

	if(G.fp || e->common.kind != BINARY_N || (e->bin.op != SUB_OP && e->bin.op != SUB_V_OP) ||
	   TypeLen(e->bin.left->common.type) != n || TypeLen(e->bin.right->common.type) != n ||
	   !UniformRead(e->bin.left) || UniformRead(e->bin.right) || ConstEval(e->bin.right, v))
		return NULL;
	f = (expr *) NewBinopSubNode(e->bin.op, n == 1 ? SUBOP_S(base) : SUBOP_V(n, base), e->bin.right, e->bin.left);
	f->bin.type = e->common.type;
	return f;
}

/* a * b, a and b each of one element or of n (b's type when it has more). */
static expr *MulNode(expr *a, expr *b)
{
	int la = TypeLen(a->common.type), lb = TypeLen(b->common.type), base = GetBase(a->common.type);
	expr *m;

	if(la == 1 && lb == 1)
		m = (expr *) NewBinopSubNode(MUL_OP, SUBOP_S(base), a, b);
	else if(la == 1)
		m = (expr *) NewBinopSubNode(MUL_SV_OP, SUBOP_SV(lb, base), a, b);
	else if(lb == 1)
		m = (expr *) NewBinopSubNode(MUL_VS_OP, SUBOP_VS(la, base), a, b);
	else
		m = (expr *) NewBinopSubNode(MUL_V_OP, SUBOP_V(la, base), a, b);
	m->bin.type = lb > la ? b->common.type : a->common.type;
	return m;
}

/*
 * A product of several constants among other factors ("2 * (m - t) * (1 - t) * 0.2",
 * "4 * t * (1 - t) * float3(1, 0.375, 0)"): the other factors multiplied in their order, then
 * by the constants' product, one constant ("... * 0.4", a MAD once added), as the reference
 * compiler does. A factor "u - x" becomes "x - u" there (FlippedSub). NULL if there are fewer
 * than two constants and nothing to flip.
 */
static expr *FoldProductConsts(expr *e, int n)
{
	expr *f[8], *acc, *kn, *flip;
	float k[4];
	int nk = 0, nf = 0, i, j, uni, flips = 0;

	for(i = 0; i < 4; i++)
		k[i] = 1.0f;
	if(!IsMul(e) || !ProductFactors(e, n, k, &nk, f, &nf, 0) || nk < 1 || nf < 1)
		return NULL;
	for(i = 0; i < nf; i++) {
		if((flip = FlippedSub(f[i])) != NULL) {
			f[i] = flip;
			flips++;
			for(j = 0; j < 4; j++)
				k[j] = -k[j];
		}
	}
	if(nk < 2 && !flips)
		return NULL;
	acc = f[0];
	for(i = 1; i < nf; i++)
		acc = MulNode(acc, f[i]);
	for(i = 1; i < n && k[i] == k[0]; i++)
		;
	uni = i == n;
	if(uni && k[0] == 1.0f && TypeLen(acc->common.type) == n)
		return acc;
	if(uni)
		kn = (expr *) NewFConstNode(FCONST_OP, k[0], GetBase(e->common.type));
	else
		kn = ConstNodeOf(e, k, n);
	acc = MulNode(acc, kn);
	if(TypeLen(acc->common.type) != n)
		return NULL;
	acc->bin.type = e->common.type;
	return acc;
}

static void FoldConstExprs(expr **pe)
{
	expr *e = *pe, *x, *y, *k;
	float val[4], k1[4], k2[4];
	int n, i, s1, s2, sub, add;

	if(!e)
		return;
	switch(e->common.kind) {
	case UNARY_N:
		FoldConstExprs(&e->un.arg);
		if(e->un.op == VECTOR_V_OP && (x = WholeOfElements(e)) != NULL) {
			*pe = x;
			return;
		}
		break;
	case BINARY_N:
		if(IsAssignOp(e->bin.op)) {
			FoldConstExprs(&e->bin.right);
			return;
		}
		if(e->bin.op == ARRAY_INDEX_OP && (n = TypeLen(e->common.type)) >= 1 && n <= 4 &&
		   IsFloatLikeBase(GetBase(e->common.type)) && ConstEval(e, val) == n)
			*pe = ConstNodeOf(e, val, n);
		if(e->bin.op == ARRAY_INDEX_OP || e->bin.op == MEMBER_SELECTOR_OP)
			return;
		if(e->bin.op == FUN_CALL_OP) {
			for(y = e->bin.right; y && y->common.kind == BINARY_N && y->bin.op == EXPR_LIST_OP; y = y->bin.right)
				FoldConstExprs(&y->bin.left);
			break;
		}
		FoldConstExprs(&e->bin.left);
		FoldConstExprs(&e->bin.right);
		break;
	case TRINARY_N:
		if(IsCondAssignOp(e->tri.op)) {
			FoldConstExprs(&e->tri.arg2);
			FoldConstExprs(&e->tri.arg3);
			return;
		}
		FoldConstExprs(&e->tri.arg1);
		FoldConstExprs(&e->tri.arg2);
		FoldConstExprs(&e->tri.arg3);
		break;
	default:
		return;
	}
	n = TypeLen(e->common.type);
	if(n < 1 || n > 4 || !IsFloatLikeBase(GetBase(e->common.type)))
		return;
	if((e->common.kind == BINARY_N || e->common.kind == TRINARY_N) && ConstEval(e, val) == n) {
		*pe = ConstNodeOf(e, val, n);
		return;
	}
	if(e->common.kind == TRINARY_N)
		return;
	/* x * 0, dot(x, 0): 0, and saturate() of a constant (the reference compiler does not keep
	   x * 0 for an x that is not a number) */
	if(e->common.kind == BINARY_N && (IsMul(e) || IsBuiltinCall(e, RSX_BI_DOT, &x, &y))) {
		if(IsMul(e)) {
			x = e->bin.left;
			y = e->bin.right;
		}
		if(x && y && (IsZeroValue(x) || IsZeroValue(y))) {
			for(i = 0; i < n; i++)
				val[i] = 0.0f;
			foldedZero = 1;
			*pe = ConstNodeOf(e, val, n);
			return;
		}
	}
	if(IsMul(e) && (x = FoldProductConsts(e, n)) != NULL) {
		*pe = x;
		return;
	}
	/* vertex programs, dot(v, k) with one element c of the constant k not 0: v.c * k.c (v.c for
	   1), as the reference compiler ("dot(mul(M, p), float4(0, 0, 1, 0))": one row of the
	   product). Fragment programs keep the dot: the pass schedule came out a cycle longer */
	if(!G.fp && n == 1 && e->common.kind == BINARY_N && IsBuiltinCall(e, RSX_BI_DOT, &x, &y) && x && y) {
		expr *v = NULL, *sw;
		int m, c = -1, nz = 0, base;

		for(i = 0; i < 2 && !v; i++) {
			if((m = ConstEval(i ? x : y, val)) < 2 || m != TypeLen((i ? y : x)->common.type))
				continue;
			for(s1 = 0, nz = 0; s1 < m; s1++)
				if(val[s1] != 0.0f) {
					nz++;
					c = s1;
				}
			if(nz == 1 && !ConstEval(i ? y : x, k1))
				v = i ? y : x;
		}
		if(v && IsFloatLikeBase(GetBase(v->common.type))) {
			base = GetBase(v->common.type);
			sw = (expr *) NewUnopSubNode(SWIZZLE_Z_OP, SUBOP_Z(c, 0, TypeLen(v->common.type), base), v);
			sw->un.type = e->common.type;
			if(val[c] == 1.0f) {
				*pe = sw;
			} else {
				*pe = (expr *) NewBinopSubNode(MUL_OP, SUBOP_S(base), sw, ConstNodeOf(e, &val[c], 1));
				(*pe)->bin.type = e->common.type;
			}
			return;
		}
	}
	/* x + 0, 0 + x, x - 0, x * 1, 1 * x: x (of the same length) */
	if(IsAddSub(e, &sub) || IsMul(e)) {
		add = !IsMul(e);
		for(i = 0; i < 2; i++) {
			x = i ? e->bin.right : e->bin.left;
			y = i ? e->bin.left : e->bin.right;
			if(TypeLen(x->common.type) != n || (i && add && sub) || (s1 = ConstEval(y, val)) < 1)
				continue;
			for(s2 = 0; s2 < s1 && val[s2] == (add ? 0.0f : 1.0f); s2++)
				;
			if(s2 == s1) {
				*pe = x;
				return;
			}
		}
	}
	/* k * a + k * b, k * a - k * b (k the same constant): k * (a + b), the sum of products a sum
	   scaled once, as the reference compiler computes it ("0.2 * t0 + ... + 0.2 * t4": four ADDs
	   and one MUL, the MUL then free to join a subtraction from it, "1 - 0.2 * s" one MAD) */
	if(IsAddSub(e, &sub) && TypeLen(e->bin.left->common.type) == n && TypeLen(e->bin.right->common.type) == n &&
	   IsMul(e->bin.left) && IsMul(e->bin.right) && SplitConstSide(e->bin.left, n, &x, k1, &s1) &&
	   SplitConstSide(e->bin.right, n, &y, k2, &s2) && TypeLen(x->common.type) == n &&
	   TypeLen(y->common.type) == n && !memcmp(k1, k2, n * sizeof(float)) && PrecOf(e) != 2) {
		int base = GetBase(e->common.type);
		expr *sum, *m;

		sum = (expr *) NewBinopSubNode(n == 1 ? (sub ? SUB_OP : ADD_OP) : (sub ? SUB_V_OP : ADD_V_OP),
									   n == 1 ? SUBOP_S(base) : SUBOP_V(n, base), x, y);
		sum->bin.type = e->common.type;
		m = (expr *) NewBinopSubNode(n == 1 ? MUL_OP : MUL_V_OP, n == 1 ? SUBOP_S(base) : SUBOP_V(n, base),
									 ConstNodeOf(e, k1, n), sum);
		m->bin.type = e->common.type;
		*pe = m;
		return;
	}
	/* texCUBE(s, normalize(v)): texCUBE(s, v), the cube face and the place on it depending only
	   on the direction, as the reference compiler drops the normalize (also through a variable
	   read only here) */
	if(e->common.kind == BINARY_N) {
		expr *a, *b, **pc, *c, *nv;
		VarInfo *sv;

		if(IsBuiltinCall(e, RSX_BI_TEX, &a, &b) && a && b && e->bin.right->bin.right &&
		   !e->bin.right->bin.right->bin.right && (sv = PlainRef(a)) != NULL &&
		   LookupKind(e) == TYPE_BASE_SAMPLERCUBE) {
			pc = &e->bin.right->bin.right->bin.left;
			c = SubstOnce(*pc);
			if((nv = NormalizedOf(c)) != NULL && Unsubst(c) == c &&
			   TypeLen(nv->common.type) == TypeLen((*pc)->common.type) &&
			   (foldDef < 0 || SameValueLater(nv, foldDef))) {
				if(foldDef >= 0)
					G.removed[foldDef] = 1;		/* read only here: computed here now */
				*pc = nv;
				return;
			}
		}
	}
	/* dot(x, C) * k, k * dot(x, C), dot(x, C) / k: dot(x, C * k), "dot(t.rgb, float3(65536, 256,
	   1)) / 65793" one DP3, as the reference compiler folds it (also through a variable read only
	   here) */
	if(n == 1 && e->common.kind == BINARY_N && (IsMul(e) || e->bin.op == DIV_OP)) {
		for(i = 0; i < 2; i++) {
			expr *d = i ? e->bin.right : e->bin.left, *other = i ? e->bin.left : e->bin.right, **pc, *a, *b;
			float c[4];
			int nc, j;

			if((i && e->bin.op == DIV_OP) || ConstEval(other, val) != 1)
				continue;
			d = SubstOnce(d);
			if(!IsBuiltinCall(d, RSX_BI_DOT, &a, &b) || !a || !b || Unsubst(d) != d || CutsFixed(d) ||
			   (foldDef >= 0 && (!SameValueLater(a, foldDef) || !SameValueLater(b, foldDef))))
				continue;
			pc = ConstEval(b, c) > 0 ? &d->bin.right->bin.right->bin.left : ConstEval(a, c) > 0 ? &d->bin.right->bin.left : NULL;
			if(!pc || (e->bin.op == DIV_OP && val[0] == 0.0f))
				continue;
			nc = ConstEval(*pc, c);
			if(nc < 1 || nc != TypeLen((*pc)->common.type))
				continue;
			for(j = 0; j < nc; j++)
				c[j] = e->bin.op == DIV_OP ? c[j] / val[0] : c[j] * val[0];
			*pc = ConstNodeOf(*pc, c, nc);
			if(foldDef >= 0)
				G.removed[foldDef] = 1;		/* read only here: computed here now */
			*pe = d;
			return;
		}
	}
	/* 1 / exp2(x): exp2(-x); 1 / pow(c, x) with a constant c > 0: pow(c, -x) ("1.0h / dist" of
	   "dist = pow(4096.0h, t)" one EX2, no RCP, as the reference compiler; also through a variable
	   read only here) */
	if(G.fp && n == 1 && e->common.kind == BINARY_N && e->bin.op == DIV_OP && ConstEval(e->bin.left, val) == 1 &&
	   val[0] == 1.0f) {
		expr *d = SubstOnce(e->bin.right), *cast = NULL, *a, *b, **px;
		float base;

		while(d->common.kind == UNARY_N && d->un.op == CAST_CS_OP) {
			cast = d;
			d = d->un.arg;
		}
		px = NULL;
		if(IsBuiltinCall(d, RSX_BI_EXP2, &a, &b) && a && !b && Unsubst(d) == d && TypeLen(a->common.type) == 1)
			px = &d->bin.right->bin.left;
		else if(IsBuiltinCall(d, RSX_BI_POW, &a, &b) && a && b && Unsubst(d) == d && ConstScalar(a, &base) &&
				base > 0.0f && TypeLen(b->common.type) == 1)
			px = &d->bin.right->bin.right->bin.left;
		if(px && (foldDef < 0 || SameValueLater(*px, foldDef))) {
			*px = (expr *) NewUnopSubNode(NEG_OP, SUBOP_S(GetBase((*px)->common.type)), *px);
			(*px)->un.type = (*px)->un.arg->common.type;
			if(foldDef >= 0)
				G.removed[foldDef] = 1;		/* read only here: computed here now */
			*pe = cast ? cast : d;
			return;
		}
	}
	/* (k - y) - y: k - y * 2, one MAD ("lerp(r, 1 - r, t)" computes 1 - 2r for its b - a, as the
	   reference compiler; also through a variable read only here) */
	if(IsAddSub(e, &sub) && sub && n == TypeLen(e->bin.right->common.type) && n == TypeLen(e->bin.left->common.type)) {
		expr *l = SubstOnce(e->bin.left);
		int sub2, nk = 0, j;
		float kv[4];

		if(IsAddSub(l, &sub2) && sub2 && ((nk = ConstEval(l->bin.left, kv)) == n || nk == 1) &&
		   n == TypeLen(l->bin.right->common.type) &&
		   SameVector(l->bin.right, e->bin.right) && PlainRef(e->bin.right) &&
		   (foldDef < 0 || SameValueLater(l->bin.right, foldDef))) {
			float two[4] = { 2.0f, 2.0f, 2.0f, 2.0f };

			for(j = nk; j < n; j++)
				kv[j] = kv[0];		/* a scalar for every element */
			int base = GetBase(e->common.type);
			expr *m = (expr *) NewBinopSubNode(n == 1 ? MUL_OP : MUL_V_OP, n == 1 ? SUBOP_S(base) : SUBOP_V(n, base),
											   e->bin.right, ConstNodeOf(e, two, n));

			m->bin.type = e->common.type;
			if(foldDef >= 0)
				G.removed[foldDef] = 1;		/* read only here: computed here now */
			*pe = (expr *) NewBinopSubNode(n == 1 ? SUB_OP : SUB_V_OP, n == 1 ? SUBOP_S(base) : SUBOP_V(n, base),
										   ConstNodeOf(e, kv, n), m);
			(*pe)->bin.type = e->common.type;
			return;
		}
	}
	/* the same with one scalar for every element: (k - y).xxxx - y.xxxx, (k - y * 2).xxxx (also
	   casts; "lerp(r, 1 - r, t)" for a vector t) */
	if(IsAddSub(e, &sub) && sub && n > 1) {
		expr *l = SubstOnce(e->bin.left), *r = e->bin.right, *li, *m, *c;
		VarInfo *rv = PlainRef(r);
		float kv[4], two[1] = { 2.0f };
		int sub2, base;

		if(rv && Resolve(rv)->subst)
			r = Resolve(rv)->subst;
		if(IsBroadcast(l) && IsBroadcast(r) && IsAddSub(li = l->un.arg, &sub2) && sub2 &&
		   ConstEval(li->bin.left, kv) == 1 && TypeLen(li->bin.right->common.type) == 1 &&
		   SameVector(li->bin.right, r->un.arg) && PlainRef(r->un.arg) &&
		   (foldDef < 0 || SameValueLater(li->bin.right, foldDef))) {
			base = GetBase(li->common.type);
			m = (expr *) NewBinopSubNode(MUL_OP, SUBOP_S(base), li->bin.right, ConstNodeOf(li, two, 1));
			m->common.type = li->common.type;
			m = (expr *) NewBinopSubNode(SUB_OP, SUBOP_S(base), ConstNodeOf(li, kv, 1), m);
			m->common.type = li->common.type;
			c = (expr *) NewUnopSubNode(l->un.op, l->un.subop, m);
			c->common.type = l->common.type;
			if(foldDef >= 0)
				G.removed[foldDef] = 1;		/* read only here: computed here now */
			*pe = c;
			return;
		}
	}
	/* (1 - f) * a + g * b: a - f * a + g * b (OneMinusTimes) */
	if(IsAddSub(e, &sub) && !sub && TypeLen(e->bin.left->common.type) == n && TypeLen(e->bin.right->common.type) == n) {
		if(IsMul(e->bin.right))
			OneMinusTimes(&e->bin.left, n);
		if(IsMul(e->bin.left))
			OneMinusTimes(&e->bin.right, n);
	}
	if(e->common.kind == BINARY_N && IsBuiltinCall(e, RSX_BI_SATURATE, &x, &y) && x && ConstEval(x, val) == n) {
		for(i = 0; i < n; i++)
			val[i] = val[i] < 0.0f ? 0.0f : val[i] > 1.0f ? 1.0f : val[i];
		*pe = ConstNodeOf(e, val, n);
		return;
	}
	/* (x op k1) op k2, k2 op (x op k1): x op k (also through a variable read only here) */
	if(!SplitConstSide(e, n, &y, k2, &s2) || TypeLen(y->common.type) != n)
		return;
	y = SubstOnce(y);
	if(!SplitConstSide(y, n, &x, k1, &s1) || TypeLen(x->common.type) != n || CutsFixed(y))
		return;
	if(foldDef >= 0 && !SameValueLater(x, foldDef))
		return;
	add = IsAddSub(e, &sub);
	if(add != IsAddSub(y, &sub))
		return;
	if(add) {
		/* e = s2 * (s1 * x + k1) + k2 */
		for(i = 0; i < n; i++)
			val[i] = s2 * k1[i] + k2[i];
		s1 *= s2;
	} else {
		if(s1 < 0 || s2 < 0)
			return;
		for(i = 0; i < n; i++)
			val[i] = k1[i] * k2[i];
	}
	if(foldDef >= 0)
		G.removed[foldDef] = 1;		/* read only here: computed here now */
	for(i = 0; i < n && val[i] == (add ? 0.0f : 1.0f); i++)
		;
	if(i == n && (!add || s1 > 0)) {	/* "(x + 1) - 1", "(x * 2) * 0.5": x */
		*pe = x;
		return;
	}
	k = ConstNodeOf(e, val, n);
	if(!add) {
		*pe = (expr *) NewBinopSubNode(n == 1 ? MUL_OP : MUL_V_OP, n == 1 ? SUBOP_S(GetBase(e->common.type))
									   : SUBOP_V(n, GetBase(e->common.type)), x, k);
	} else {
		*pe = (expr *) NewBinopSubNode(n == 1 ? (s1 > 0 ? ADD_OP : SUB_OP) : (s1 > 0 ? ADD_V_OP : SUB_V_OP),
									   n == 1 ? SUBOP_S(GetBase(e->common.type)) : SUBOP_V(n, GetBase(e->common.type)),
									   s1 > 0 ? x : k, s1 > 0 ? k : x);
	}
	(*pe)->bin.type = e->common.type;
}

/* Returns whether a value folded to a constant only once its parts did ("x * 0"). */
static int FoldConstConds(void)
{
	expr *e;
	float c;
	int s;

	foldedZero = 0;
	/* the expressions uses regenerate first: a statement may then fold through one */
	for(s = 0; s < G.nstmts; s++) {
		VarInfo *x;

		e = G.stmts[s]->commonst.kind == EXPR_STMT ? G.stmts[s]->exprst.exp : NULL;
		if(G.removed[s] && e && e->common.kind == BINARY_N && IsAssignOp(e->bin.op) &&
		   (x = PlainRef(e->bin.left)) != NULL && x->subst && x->subst == e->bin.right) {
			foldStmt = s;
			FoldConstExprs(&e->bin.right);
			x->subst = e->bin.right;
		}
	}
	for(s = 0; s < G.nstmts; s++) {
		foldStmt = s;
		if(!G.removed[s] && G.info[s].kind == SK_STMT && G.stmts[s]->commonst.kind == EXPR_STMT)
			FoldConstExprs(&G.stmts[s]->exprst.exp);
	}
	foldStmt = -1;

	for(s = 0; s < G.nstmts; s++) {
		if(!G.removed[s] && G.info[s].kind == SK_STMT && G.stmts[s]->commonst.kind == EXPR_STMT)
			FoldCondExprs(&G.stmts[s]->exprst.exp);
	}
	for(s = 0; s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(!e || e->common.kind != TRINARY_N || !IsCondAssignOp(e->tri.op) || e->tri.op == ASSIGN_COND_V_OP ||
		   e->tri.op == ASSIGN_COND_GEN_OP || !ConstCond(e->tri.arg2, &c))
			continue;
		if(c == 0.0f) {
			G.removed[s] = 1;
		} else {
			G.stmts[s]->exprst.exp = (expr *) NewBinopSubNode(e->tri.op == ASSIGN_COND_OP ? ASSIGN_OP : ASSIGN_V_OP,
															   e->tri.subop, e->tri.arg1, e->tri.arg3);
			G.stmts[s]->exprst.exp->bin.type = e->tri.type;
		}
	}
	return foldedZero;
}

/* Adds the components of the variables e reads to their readMask; comps: the components of e's
   value that are used. */
static void NoteReads(expr *e, int comps)
{
	VarInfo *v;
	int mask, n, i, m, idx;

	if(!e)
		return;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		v->readMask |= comps;
		if(v->subst)
			NoteReads(v->subst, 0xf);
		return;
	}
	switch(e->common.kind) {
	case UNARY_N:
		if(e->un.op == SWIZZLE_Z_OP && TypeLen(e->un.arg->common.type) > 0) {
			mask = SUBOP_GET_MASK(e->un.subop);
			n = SUBOP_GET_S2(e->un.subop);
			if(n == 0)
				n = 1;
			for(i = m = 0; i < n; i++) {
				if(comps & (1 << i))
					m |= 1 << ((mask >> (i * 2)) & 3);
			}
			NoteReads(e->un.arg, m);
			return;
		}
		NoteReads(e->un.arg, 0xf);
		return;
	case BINARY_N:
		if(e->bin.op == ARRAY_INDEX_OP && TypeLen(e->bin.left->common.type) > 0 &&
		   ConstIndex(e->bin.right, &idx)) {
			NoteReads(e->bin.left, 1 << (idx & 3));
			return;
		}
		if(IsDotCall(e)) {
			expr *l;

			for(l = e->bin.right; l; l = l->bin.right) {
				v = PlainRef(l->bin.left) ? Resolve(PlainRef(l->bin.left)) : NULL;
				NoteReads(l->bin.left, v && v->homPoint ? 0x7 : 0xf);
			}
			return;
		}
		if(IsAssignOp(e->bin.op)) {
			NoteReads(e->bin.right, 0xf);
			e = e->bin.left;		/* the indices along the lvalue are read */
			while(e && (e->common.kind == UNARY_N || e->common.kind == BINARY_N)) {
				if(e->common.kind == BINARY_N) {
					if(e->bin.op == ARRAY_INDEX_OP)
						NoteReads(e->bin.right, 0xf);
					e = e->bin.left;
				} else {
					e = e->un.arg;
				}
			}
			return;
		}
		NoteReads(e->bin.left, 0xf);
		NoteReads(e->bin.right, 0xf);
		return;
	case TRINARY_N:
		NoteReads(e->tri.arg1, 0xf);
		NoteReads(e->tri.arg2, 0xf);
		NoteReads(e->tri.arg3, 0xf);
		return;
	default:
		return;
	}
}

/* The variable an assignment writes some components of ("v.xy = e", or masked), and those
   components; NULL for other assignments. */
static VarInfo *WrittenComps(expr *e, int *mask)
{
	expr *l = e->bin.left;
	int sw, n, i;

	if(e->bin.op == ASSIGN_MASKED_KV_OP) {
		*mask = SUBOP_GET_MASK(e->bin.subop);
		return Resolve(PlainRef(l));
	}
	if((e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP) || l->common.kind != UNARY_N ||
	   l->un.op != SWIZZLE_Z_OP || TypeLen(l->un.arg->common.type) < 1)
		return NULL;
	sw = SUBOP_GET_MASK(l->un.subop);
	n = SUBOP_GET_S2(l->un.subop);
	if(n == 0)
		n = 1;
	for(i = 0, *mask = 0; i < n; i++)
		*mask |= 1 << ((sw >> (i * 2)) & 3);
	return Resolve(PlainRef(l->un.arg));
}

/*
 * Assignments to locals that are never read are dropped, and so are writes ("v.w = ...") of
 * components of a local vector that nothing reads (the w row of a mul whose result is used as
 * .xyz).
 */
static void RemoveDeadStores(void)
{
	VarInfo *v;
	expr *e;
	int s, changed, len, mask;

	do {
		changed = 0;
		CountRefs();
		for(v = G.vars; v; v = v->next)
			v->readMask = 0;
		for(s = 0; s < G.nstmts; s++)
			NoteReads(StmtExpr(s), 0xf);
		for(s = 0; s < G.nstmts; s++) {
			e = StmtExpr(s);
			if(e && e->common.kind == BINARY_N && (v = WrittenComps(e, &mask)) != NULL &&
			   v->cls == VC_LOCAL && (len = TypeLen(v->type)) >= 1 && len <= 4 && !(mask & v->readMask)) {
				G.removed[s] = 1;
				changed = 1;
			}
		}
		if(changed)
			CountRefs();
		/* a local only read by its own updates ("s += e" with s never used) is dead too */
		for(v = G.vars; v; v = v->next)
			v->selfReads = 0;
		for(s = 0; s < G.nstmts; s++) {
			e = StmtExpr(s);
			if(e && e->common.kind == BINARY_N && IsAssignOp(e->bin.op) &&
			   (v = Resolve(LValueBase(e->bin.left))) != NULL)
				v->selfReads += RefsTo(e->bin.right, v);
			else if(e && e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op) &&
					(v = Resolve(LValueBase(e->tri.arg1))) != NULL)
				v->selfReads += RefsTo(e->tri.arg2, v) + RefsTo(e->tri.arg3, v);
		}
		for(s = 0; s < G.nstmts; s++) {
			e = StmtExpr(s);
			if(!e)
				continue;
			if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op))
				v = Resolve(LValueBase(e->bin.left));
			else if(e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op))
				v = Resolve(LValueBase(e->tri.arg1));
			else
				continue;
			if(v && v->cls == VC_LOCAL && v->uses == v->selfReads) {
				G.removed[s] = 1;
				changed = 1;
			}
		}
	} while(changed);
}

/* e, through substituted copies that are each read once; NULL if one is read more often. */
static expr *UnsubstOnce(expr *e)
{
	VarInfo *v;

	while((v = PlainRef(e)) != NULL && (v = Resolve(v))->subst) {
		if(v->uses != 1)
			return NULL;
		e = v->subst;
	}
	return e;
}

/* The components of its register an output variable takes. */
static int OutputComps(VarInfo *v)
{
	int n = TypeLen(v->type);

	if(v->oneElem)
		return 1 << v->homeComp;
	return n < 1 || n > 4 ? 15 : (((1 << n) - 1) << v->homeComp) & 15;
}

/* Does w write v, or anything else already placed in v's components of its output register (fog
   and the clip distances share one)? */
static int SameTarget(VarInfo *w, VarInfo *v)
{
	w = Resolve(w);
	if(w == v)
		return 1;
	return w && w->hasHome && w->homeKind == RK_OUTPUT && !w->subst && w->homeIndex == v->homeIndex &&
		   (OutputComps(w) & OutputComps(v));
}

/* Is v's output register written by a statement in (from, to)? */
static int WrittenBetween(VarInfo *v, int from, int to)
{
	expr *e;
	int s;

	for(s = from + 1; s < to; s++) {
		e = StmtExpr(s);
		if(!e)
			continue;
		if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op) && SameTarget(LValueBase(e->bin.left), v))
			return 1;
		if(e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op) &&
		   SameTarget(LValueBase(e->tri.arg1), v))
			return 1;
	}
	return 0;
}

/*
 * Gives x the output register o, starting at component comp, if x is a local whose only read is
 * statement s, which writes o, and nothing else writes o while x is live. Statement s reads the
 * first len components of x; the others are not written.
 */
static int ForwardInto(VarInfo *x, VarInfo *o, int comp, int s, int len)
{
	/* branching ifs are fine: without a back edge, statement order is execution order */
	if(!x || x->cls != VC_LOCAL || x->hasHome || x->subst || x->alias || x->inRealLoop)
		return 0;
	if(x->uses != 1 || x->lastDef >= s || x->nregs != 1)
		return 0;
	if(comp + len > TypeLen(o->type) || WrittenBetween(o, x->first, s))
		return 0;
	x->homeLen = len < TypeLen(x->type) ? len : 0;
	x->hasHome = 1;
	x->homeKind = RK_OUTPUT;
	x->homeIndex = o->homeIndex;
	x->homeComp = o->homeComp + comp;
	return 1;
}

/*
 * A local only read by "$vout.M = x;" is computed straight into the output register; so is one
 * that is a whole element of "$vout.M = floatN(..., x, ...);". Statements are visited last to
 * first, so a local that already lives in an output register (an out parameter) passes its
 * register on in the same way.
 */
static void ForwardOutputs(void)
{
	VarInfo *o, *x;
	expr *e, *l, *el, *lhs;
	int s, pos, n, i, mask, first;

	for(s = G.nstmts - 1; s >= 0; s--) {
		e = StmtExpr(s);
		if(!e || e->common.kind != BINARY_N || (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP))
			continue;
		lhs = e->bin.left;
		first = 0;
		if(lhs->common.kind == UNARY_N && lhs->un.op == SWIZZLE_Z_OP) {	/* "o.yzw = x": contiguous only */
			mask = SUBOP_GET_MASK(lhs->un.subop);
			n = SUBOP_GET_S2(lhs->un.subop);
			if(n == 0)
				n = 1;
			first = mask & 3;
			for(i = 1; i < n; i++) {
				if(((mask >> (2 * i)) & 3) != first + i)
					break;
			}
			if(i < n)
				continue;
			lhs = lhs->un.arg;
		}
		o = Resolve(PlainRef(lhs));
		if(!o || !o->hasHome || o->subst || o->homeKind != RK_OUTPUT || o->pointSize || o->oneElem ||
		   (o->cls != VC_OUTPUT && o->cls != VC_LOCAL))
			continue;
		el = UnsubstOnce(e->bin.right);
		if(el && el->common.kind == UNARY_N && el->un.op == SWIZZLE_Z_OP && lhs == e->bin.left &&
		   (l = UnsubstOnce(el->un.arg)) != NULL && (x = PlainRef(l)) != NULL) {
			/* "o = x.xyz" (also through copies): x computed in place, its other components
			   not written */
			x = Resolve(x);
			mask = SUBOP_GET_MASK(el->un.subop);
			n = TypeLen(el->common.type);
			for(i = 0; i < n && ((mask >> (2 * i)) & 3) == i; i++)
				;
			if(i == n && n == TypeLen(o->type) && ForwardInto(x, o, 0, s, n))
				G.removed[s] = 1;
			continue;
		}
		x = Resolve(PlainRef(e->bin.right));
		if(x) {
			if((first > 0 || TypeLen(x->type) == TypeLen(o->type) || lhs != e->bin.left) &&
			   ForwardInto(x, o, first, s, TypeLen(x->type)))
				G.removed[s] = 1;
			continue;
		}
		el = e->bin.right;
		if(lhs != e->bin.left)
			continue;
		el = e->bin.right;
		if(el->common.kind != UNARY_N || el->un.op != VECTOR_V_OP)
			continue;
		pos = 0;
		for(l = el->un.arg; l; l = l->bin.right) {
			n = TypeLen(l->bin.left->common.type);
			if(n < 1)
				break;
			x = Resolve(PlainRef(l->bin.left));
			if(x)
				ForwardInto(x, o, pos, s, TypeLen(x->type));
			pos += n;
		}
	}
}

static int ReadsVar(expr *e, VarInfo *v);

/* Is statement expression e a definition of all of v that does not read v? */
static int IsFullDef(expr *e, VarInfo *v)
{
	if(e->common.kind != BINARY_N ||
	   (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP && e->bin.op != ASSIGN_GEN_OP))
		return 0;
	return Resolve(PlainRef(e->bin.left)) == v && !ReadsVar(e->bin.right, v);
}

/*
 * The allocator sees statement-granular live ranges of straight-line code. Across a loop's back
 * edge a variable stays live if it was live on entering the loop, or if an iteration can read the
 * value of the previous one: its first reference in the loop is not a definition of all of it.
 * Such a variable keeps its register through the whole loop.
 */
static void ExtendLoopRanges(void)
{
	VarInfo *v;
	expr *e;
	int i, s, changed, carried;

	do {
		changed = 0;
		for(i = 0; i < G.nloops; i++) {
			const LoopInfo *L = &G.loops[i];

			for(v = G.vars; v; v = v->next) {
				if(v->cls != VC_LOCAL || v->alias || v->subst || v->first < 0 ||
				   v->last < L->top || v->first > L->bottom)
					continue;
				if(v->first < L->top || L->hasJump) {
					/* live into the loop; or a break or continue skips code in between */
					carried = 1;
				} else {
					carried = 1;
					for(s = L->top; s <= L->bottom; s++) {
						e = StmtExpr(s);
						if(e && ReadsVar(e, v)) {
							carried = !IsFullDef(e, v);
							break;
						}
					}
				}
				if(!carried)
					continue;
				if(v->first > L->top) {
					v->first = L->top;
					changed = 1;
				}
				if(v->last < L->bottom) {
					v->last = L->bottom;
					changed = 1;
				}
			}
		}
	} while(changed);
}

static void TooManyTemps(void)
{
	if(!G.failed) {
		if(G.fp)
			SemanticError(CurLoc(), ERROR_D_RSX_FP_TOO_MANY_TEMPS, RSX_FP_MAX_TEMPS);
		else
			SemanticError(CurLoc(), ERROR_D_RSX_VP_TOO_MANY_TEMPS, RSX_VP_MAX_TEMPS);
	}
	G.failed = 1;
}

/* Temps up to r (not including it) are taken, for something at loc. */
static void TempsTaken(int r, SourceLoc *loc)
{
	if(r > G.maxTemp)
		G.maxTemp = r;
	if(G.fp && r > RSX_FP_MAX_TEMPS && !G.crowdedLoc)
		G.crowdedLoc = loc;
}

/* Fragment programs: the temps that hold outputs are kept out of allocation. */
static void ReserveOutputs(void)
{
	VarInfo *v;
	int others = 0;

	G.reserved = 0;
	if(!G.fp)
		return;
	G.reserved = TBIT(REG_FPOUT_COLOR0);	/* written even if the program does not */
	G.colorH0 = 0;
	for(v = G.vars; v; v = v->next) {
		if(v->cls == VC_OUTPUT && v->hasHome)
			G.reserved |= TBIT(v->homeIndex);
		if(v->cls == VC_OUTPUT && v->hasHome && v->homeIndex == REG_FPOUT_COLOR0 &&
		   IsTypeBase(v->type, TYPE_BASE_HALF))
			G.colorH0 = 1;
		if(v->cls == VC_OUTPUT && v->hasHome && v->homeIndex >= REG_FPOUT_COLOR1)
			others = 1;
	}
	if(others)		/* with COLOR0 in H0 the hardware takes them from H4, H6 and H8, not R2 to R4 */
		G.colorH0 = 0;
	while(G.maxTemp < MAX_TEMPS && (G.reserved >> G.maxTemp))
		G.maxTemp++;
}

/*
 * Component positions a local of len components may start at: scalars anywhere, pairs in xy or
 * zw, wider values in x (NRM, TEX and LIT write their results in place).
 */
static int StartOk(int len, int c)
{
	return len == 1 || (len == 2 && (c == 0 || c == 2)) || c == 0;
}

static int IsTexLookup(expr *e);
static expr *Unsubst(expr *e);
static int IsZeroConst(expr *e);

/* The component a texture lookup writes a scalar local from ("v = tex2D(s, uv).x": x, where
   the lookup can write it in place), or -1. Any version of the variable counts: "s = 0;
   s += tex2D(...).x; ...; s@@(c) = tex2D(...).x" keeps them all in x. */
static int TexComp(VarInfo *v)
{
	expr *e, *r;
	VarInfo *w;
	int s;

	for(s = 0; s < G.nstmts; s++) {
		e = G.removed[s] || G.info[s].kind != SK_STMT ? NULL : StmtExpr(s);
		if(!e)
			continue;
		if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op) && e->bin.op != ASSIGN_MASKED_KV_OP)
			w = PlainRef(e->bin.left), r = e->bin.right;
		else if(e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op))
			w = PlainRef(e->tri.arg1), r = e->tri.arg3;
		else
			continue;
		if(!w || (w = Resolve(w))->sym != v->sym || w->member != v->member)
			continue;
		r = Unsubst(r);
		if(r->common.kind == BINARY_N && (r->bin.op == ADD_OP) && IsZeroConst(r->bin.left))
			r = Unsubst(r->bin.right);		/* "s = 0; s += t" */
		if(r->common.kind == UNARY_N && r->un.op == SWIZZLE_Z_OP && IsTexLookup(r->un.arg) &&
		   SUBOP_GET_S2(r->un.subop) <= 1)
			return SUBOP_GET_MASK(r->un.subop) & 3;
	}
	return -1;
}

static void AllocateVariables(void)
{
	VarInfo *v, **order;
	int i, j, n, r, k, c, len, ok;
	int freeAfter[MAX_TEMPS], limit = TempLimit();
	int compFree[MAX_TEMPS][4];	/* per component: the last statement it is busy */

	n = 0;
	for(v = G.vars; v; v = v->next)
		n++;
	order = (VarInfo **) malloc((n + 1) * sizeof(VarInfo *));
	n = 0;
	for(v = G.vars; v; v = v->next) {
		if(v->cls == VC_LOCAL && !v->alias && !v->subst && !v->hasHome && v->first >= 0 && v->nregs > 0)
			order[n++] = v;
	}
	for(i = 1; i < n; i++) {		/* sort by start of live range */
		v = order[i];
		for(j = i; j > 0 && order[j - 1]->first > v->first; j--)
			order[j] = order[j - 1];
		order[j] = v;
	}
	for(r = 0; r < MAX_TEMPS; r++) {
		freeAfter[r] = (G.reserved >> r) & 1 ? G.nstmts : -1;
		for(c = 0; c < 4; c++)
			compFree[r][c] = freeAfter[r];
	}
	for(i = 0; i < n; i++) {
		v = order[i];
		len = TypeLen(v->type);
		if(v->nregs == 1 && len >= 1 && (len == 1 || (G.fp && len <= 3))) {
			int tc = len == 1 ? TexComp(v) : -1;

			/* share a register with other short values (vertex programs: scalars) */
			for(r = 0; tc >= 0 && r < limit && compFree[r][tc] >= v->first; r++)
				;
			if(tc >= 0 && r < limit) {
				c = tc;			/* where the lookup that writes it puts it */
				j = 0;
			} else for(r = 0; r < limit; r++) {
				for(j = 0; j < 4; j++) {
					/* fragment scalars from w down: an xyz instruction and a w instruction
					   issue together */
					c = G.fp && len == 1 ? 3 - j : j;
					if(c + len > 4 || !StartOk(len, c))
						continue;
					for(k = 0; k < len && compFree[r][c + k] < v->first; k++)
						;
					if(k == len)
						break;
				}
				if(j < 4)
					break;
			}
			if(r == limit) {
				G.loc = &G.stmts[v->first]->commonst.loc;
				TooManyTemps();
				break;
			}
			for(k = 0; k < len; k++)
				compFree[r][c + k] = v->last;
			freeAfter[r] = -1;
			for(k = 0; k < 4; k++) {
				if(compFree[r][k] > freeAfter[r])
					freeAfter[r] = compFree[r][k];
			}
			v->hasHome = 1;
			v->homeKind = RK_TEMP;
			v->homeIndex = r;
			v->homeComp = c;
			TempsTaken(r + 1, &G.stmts[v->first]->commonst.loc);
			continue;
		}
		for(r = 0; r + v->nregs <= limit; r++) {
			ok = 1;
			for(k = 0; k < v->nregs; k++) {
				if(freeAfter[r + k] >= v->first)
					ok = 0;
			}
			if(ok)
				break;
		}
		if(r + v->nregs > limit) {
			G.loc = &G.stmts[v->first]->commonst.loc;
			TooManyTemps();
			break;
		}
		for(k = 0; k < v->nregs; k++) {
			freeAfter[r + k] = v->last;
			for(c = 0; c < 4; c++)
				compFree[r + k][c] = v->last;
		}
		v->hasHome = 1;
		v->homeKind = RK_TEMP;
		v->homeIndex = r;
		v->homeComp = 0;
		TempsTaken(r + v->nregs, &G.stmts[v->first]->commonst.loc);
	}
	free(order);
}

static TempMask BusyTemps(int s)
{
	TempMask mask = G.reserved;
	VarInfo *v;
	int k;

	for(v = G.vars; v; v = v->next) {
		if(!v->alias && !v->subst && v->hasHome && v->homeKind == RK_TEMP && v->first <= s && s <= v->last) {
			for(k = 0; k < v->nregs; k++)
				mask |= TBIT(v->homeIndex + k);
		}
	}
	return mask;
}

/************************************ Register helpers ****************************************/

static int IsLiteral(const Operand *o);

static int NewTemp(void)
{
	int r;

	/* vertex programs: not a temp holding a copy of a literal register while another is free, so
	   the copy serves the literal's next reads too (each "g == 2", "g == 3" of a texgen block
	   compares a uniform with a literal: CopySource) */
	if(!G.fp) {
		for(r = 0; r < TempLimit(); r++) {
			if(!((G.busyMask | G.tempMask) & TBIT(r)) &&
			   !((G.copyValid & TBIT(r)) && G.copyKind[r] == RK_CONST && G.copyIndex[r] >= G.firstConst &&
				 G.copyIndex[r] < G.firstConst + G.npool)) {
				G.tempMask |= TBIT(r);
				if(r + 1 > G.maxTemp)
					G.maxTemp = r + 1;
				return r;
			}
		}
	}
	for(r = 0; r < TempLimit(); r++) {
		if(!((G.busyMask | G.tempMask) & TBIT(r))) {
			G.tempMask |= TBIT(r);
			TempsTaken(r + 1, CurLoc());
			return r;
		}
	}
	TooManyTemps();
	return 0;
}

static void Release(Operand *o)
{
	if(o->owned && o->kind == RK_TEMP)
		G.tempMask &= ~TBIT(o->index);
	o->owned = 0;
}

static Operand OpTemp(int t, int len)
{
	Operand o;
	int i;

	memset(&o, 0, sizeof(o));
	o.kind = RK_TEMP;
	o.index = t;
	o.len = len;
	for(i = 0; i < 4; i++)
		o.swz[i] = i;
	o.owned = 1;
	return o;
}

static Dest DestTemp(int t, int len)
{
	Dest d;
	int i;

	memset(&d, 0, sizeof(d));
	d.kind = RK_TEMP;
	d.index = t;
	d.len = len;
	for(i = 0; i < 4; i++)
		d.comp[i] = i < len ? i : -1;
	return d;
}

/* Element i of an operand, as a scalar operand that does not own the register. */
static Operand Elem1(Operand o, int i)
{
	o.swz[0] = o.swz[o.len == 1 ? 0 : i];
	o.len = 1;
	o.owned = 0;
	return o;
}

/************************************ Literal constants ***************************************/

/* Places the values in the literal pool, sharing registers and components where possible. */
static Operand OpConst(const float *val, int n)
{
	Operand o;
	PoolReg *p;
	int i, j, r, need, slot[4];

	memset(&o, 0, sizeof(o));
	o.kind = RK_CONST;
	o.len = n;
	for(r = 0; r <= G.npool; r++) {
		if(r == G.npool) {
			if(G.npool == G.maxpool) {
				G.maxpool = G.maxpool ? G.maxpool * 2 : 16;
				G.pool = (PoolReg *) realloc(G.pool, G.maxpool * sizeof(PoolReg));
			}
			memset(&G.pool[G.npool], 0, sizeof(G.pool[G.npool]));
			G.npool++;
			if(!G.fp && !G.poolFull && G.firstConst + G.npool > RSX_VP_MAX_CONSTANTS && G.loc) {
				G.poolFullLoc = *G.loc;
				G.poolFull = 1;
			}
		}
		p = &G.pool[r];
		need = 0;
		for(i = 0; i < n; i++) {
			slot[i] = -1;
			for(j = 0; j < p->n; j++) {
				if(!memcmp(&p->v[j], &val[i], sizeof(float)))
					slot[i] = j;
			}
			for(j = 0; j < i && slot[i] < 0; j++) {
				if(!memcmp(&val[j], &val[i], sizeof(float)) && slot[j] < 0)
					slot[i] = -2 - j;	/* same as a new value placed for element j */
			}
			if(slot[i] == -1)
				need++;
		}
		if(p->n + need <= 4)
			break;
	}
	for(i = 0; i < n; i++) {
		if(slot[i] == -1) {
			p->v[p->n] = val[i];
			slot[i] = p->n++;
			need = -1;
		}
	}
	if(G.fp && need < 0) {
		/* a fragment instruction carries a copy of its constant: those already emitted that
		   read this register get the values it now has too ("MOV R0, c[7]" emitted when c[7]
		   held 3 only, then 5 added for another instruction: R0.y read 0) */
		for(i = 0; i < G.nfucode; i++) {
			if(G.fucode[i].poolReg == r + 1)
				memcpy(G.fucode[i].constVal, p->v, sizeof(G.fucode[i].constVal));
		}
	}
	for(i = 0; i < n; i++) {
		if(slot[i] <= -2)
			slot[i] = slot[-2 - slot[i]];
		o.swz[i] = slot[i];
	}
	o.index = G.firstConst + r;
	return o;
}

static int ConstValues(expr *e, float *val)
{
	int i, n;

	n = TypeLen(e->common.type);
	if(n < 1 || n > 4)
		return 0;
	for(i = 0; i < n; i++) {
		switch(e->co.op) {
		case ICONST_OP: case ICONST_V_OP: case BCONST_OP: case BCONST_V_OP:
			val[i] = (float) e->co.val[i].i;
			break;
		default:
			val[i] = e->co.val[i].f;
			break;
		}
	}
	return n;
}

/****************************************** Output ********************************************/

static void Line(const char *fmt, ...)
{
	char buf[256];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if(G.nlines == G.maxlines) {
		G.maxlines = G.maxlines ? G.maxlines * 2 : 256;
		G.lines = (char **) realloc(G.lines, G.maxlines * sizeof(char *));
	}
	G.lines[G.nlines++] = strdup(buf);
}

static const char *OutputName(int index, char *buf)
{
	switch(index) {
	case REG_V2FR_HPOS: return "result.position";
	case REG_V2FR_COL0: return "result.color.primary";
	case REG_V2FR_COL1: return "result.color.secondary";
	case REG_V2FR_BFC0: return "result.color.back.primary";
	case REG_V2FR_BFC1: return "result.color.back.secondary";
	case REG_V2FR_FOGC: return "result.fogcoord";
	case REG_V2FR_PSIZ: return "result.pointsize";
	default:
		sprintf(buf, "result.texcoord[%d]", index - REG_V2FR_TEX0);
		return buf;
	}
}

/* cgcomp's names for a fragment program's outputs (result.color[0] would be misread there). */
static const char *FpOutputName(int index, char *buf)
{
	switch(index) {
	case REG_FPOUT_COLOR0: return "o[COLR]";
	case REG_FPOUT_DEPTH: return "o[DEPR]";
	default:
		sprintf(buf, "result.color[%d]", index - REG_FPOUT_COLOR1 + 1);
		return buf;
	}
}

static const char *FpInputName(int index)
{
	/* TEX8, TEX9 and FACE have no name in the text form: f[12], f[13], f[14] */
	static const char *names[] = { "WPOS", "COL0", "COL1", "FOGC", "TEX0", "TEX1", "TEX2", "TEX3", "TEX4",
								   "TEX5", "TEX6", "TEX7", "12", "13", "14" };

	return index >= 0 && index < (int) (sizeof(names) / sizeof(names[0])) ? names[index] : "?";
}

static void SwizzleText(char *out, const unsigned char *pos)
{
	static const char xyzw[] = "xyzw";

	if(pos[0] == 0 && pos[1] == 1 && pos[2] == 2 && pos[3] == 3) {
		out[0] = '\0';
	} else if(pos[0] == pos[1] && pos[1] == pos[2] && pos[2] == pos[3]) {
		sprintf(out, ".%c", xyzw[pos[0]]);
	} else {
		sprintf(out, ".%c%c%c%c", xyzw[pos[0]], xyzw[pos[1]], xyzw[pos[2]], xyzw[pos[3]]);
	}
}

/*
 * Swizzle positions of components that are not written do not matter; repeat a neighbouring
 * written one so the text stays short and valid.
 */
static void FillUnwritten(unsigned char *pos, const int *have)
{
	int c, first = -1;
	unsigned char last;

	for(c = 0; c < 4 && first < 0; c++) {
		if(have[c])
			first = c;
	}
	if(first < 0) {
		for(c = 0; c < 4; c++)
			pos[c] = c;
		return;
	}
	last = pos[first];
	for(c = 0; c < 4; c++) {
		if(have[c])
			last = pos[c];
		else
			pos[c] = last;
	}
}

static int WritesSomething(const Dest *d)
{
	int i;

	for(i = 0; i < d->len; i++) {
		if(d->comp[i] >= 0)
			return 1;
	}
	return 0;
}

static const char *CondName(int cond)
{
	static const char *names[] = { "FL", "LT", "EQ", "LE", "GT", "NE", "GE", "TR" };

	return names[cond & 7];
}

/* The test that is true where cond is false (NaN aside). */
static int InverseCond(int cond)
{
	static const int inv[] = { CC_TR, CC_GE, CC_NE, CC_GT, CC_LE, CC_EQ, CC_LT, CC_FL };

	return inv[cond & 7];
}

static void DestText(char *out, const Dest *d)
{
	static const char xyzw[] = "xyzw";
	char name[32], mask[8], cond[16], *m = mask;
	unsigned char ccpos[4];
	int have[4], written = 0, i, c;

	for(i = 0; i < d->len; i++) {
		if(d->comp[i] >= 0)
			written |= 1 << d->comp[i];
	}
	switch(d->kind) {
	case RK_TEMP: sprintf(name, "R%d", d->index); break;
	case RK_OUTPUT: {	/* the name is written into name, or a constant string comes back */
		const char *o = G.fp ? FpOutputName(d->index, name) : OutputName(d->index, name);

		if(o != name)
			strcpy(name, o);
		break;
	}
	case RK_ADDR: sprintf(name, "A%d", d->index); break;
	default: strcpy(name, "RC"); break;
	}
	if(written != 15) {
		*m++ = '.';
		for(c = 0; c < 4; c++) {
			if(written & (1 << c))
				*m++ = xyzw[c];
		}
	}
	*m = '\0';
	cond[0] = '\0';
	if(d->ccTest) {
		for(c = 0; c < 4; c++) {
			have[c] = (written >> c) & 1;
			ccpos[c] = d->ccSwz[c];
		}
		FillUnwritten(ccpos, have);
		snprintf(cond, sizeof(cond), "(%s", CondName(d->ccCond));
		SwizzleText(cond + 3, ccpos);
		strcat(cond, ")");
	}
	sprintf(out, "%s%s%s", name, mask, cond);
}

/* The component of the operand each hardware component of the instruction reads. */
static void SrcPositions(unsigned char *pos, const Operand *o, const Dest *d, int layout)
{
	int have[4] = { 0, 0, 0, 0 };
	int i, c;

	if(layout == SL_SCALAR) {
		pos[0] = pos[1] = pos[2] = pos[3] = o->swz[0];
	} else if(layout == SL_NATURAL) {
		for(c = 0; c < 4; c++)
			pos[c] = o->swz[c < o->len ? c : o->len - 1];
	} else {
		for(i = 0; i < d->len; i++) {
			if(d->comp[i] >= 0) {
				pos[(int) d->comp[i]] = o->swz[o->len == 1 ? 0 : i];
				have[(int) d->comp[i]] = 1;
			}
		}
		FillUnwritten(pos, have);
	}
}

static void SrcText(char *out, const Operand *o, const Dest *d, int layout)
{
	char name[32], swz[8];
	unsigned char pos[4];

	switch(o->kind) {
	case RK_TEMP: sprintf(name, "R%d", o->index); break;
	case RK_INPUT:
		if(G.fp)
			sprintf(name, "%c[%s]", o->noPersp ? 'g' : 'f', FpInputName(o->index));
		else
			sprintf(name, "v[%d]", o->index);
		break;
	case RK_CONST:
		if(o->rel)
			sprintf(name, "c[A0.%c%+d]", "xyzw"[o->addrComp & 3], o->index);
		else
			sprintf(name, "c[%d]", o->index);
		break;
	default: strcpy(name, "<invalid>"); Internal("register cannot be read"); break;
	}
	SrcPositions(pos, o, d, layout);
	SwizzleText(swz, pos);
	if(o->abs)
		sprintf(out, "%s|%s%s|", o->neg ? "-" : "", name, swz);
	else
		sprintf(out, "%s%s%s", o->neg ? "-" : "", name, swz);
}

static void EmitInsn(const char *opname, const Dest *d, int nsrc, Operand *src, int layout,
					 int texUnit);
static int GenCC(expr *e);
static Dest CondDest(Dest d, int condLen);
static expr *Unsubst(expr *e);
static int IsZeroConst(expr *e);

static Operand OpConst(const float *val, int n);

static int IsLiteral(const Operand *o)
{
	return o->kind == RK_CONST && !o->rel && o->index >= G.firstConst && o->index < G.firstConst + G.npool;
}

/* Sources reading different literal registers: one literal register holding all their values,
   if they fit ("MAD d, a, 8, 0.5" needs no copy). */
static void MergeLiterals(int nsrc, Operand *src)
{
	float val[4];
	int i, k, n = 0, idx = -1, many = 0, used;
	Operand m;

	for(i = 0; i < nsrc; i++) {
		if(!IsLiteral(&src[i]))
			continue;
		if(idx >= 0 && src[i].index != idx)
			many = 1;
		idx = src[i].index;
		for(k = 0; k < src[i].len; k++) {
			float v = G.pool[src[i].index - G.firstConst].v[src[i].swz[k]];

			for(used = 0; used < n && memcmp(&val[used], &v, sizeof(float)); used++)
				;
			if(used == n) {
				if(n == 4)
					return;
				val[n++] = v;
			}
		}
	}
	if(!many)
		return;
	m = OpConst(val, n);
	for(i = 0; i < nsrc; i++) {
		if(!IsLiteral(&src[i]) || src[i].index == m.index)
			continue;
		for(k = 0; k < src[i].len; k++) {
			float v = G.pool[src[i].index - G.firstConst].v[src[i].swz[k]];

			for(used = 0; used < n && memcmp(&val[used], &v, sizeof(float)); used++)
				;
			src[i].swz[k] = m.swz[used];
		}
		src[i].index = m.index;
	}
}

/*
 * May source k of a fragment instruction read an input register directly? Not TXD's derivatives,
 * nor a texture coordinate DDX or DDY reads: the reference compiler always copies those to a
 * temp first (colors, fog and the window position it reads directly).
 */
static int FpSourceMayReadInput(int op, int k, int input)
{
	if(op == RSX_FP_TXD && k > 0)
		return 0;
	return !((op == RSX_FP_DDX || op == RSX_FP_DDY) && input >= REG_FPIN_TEX0 && input <= REG_FPIN_TEX9);
}

/* Copies a source into a temporary so that an instruction reads at most one c[] and one v[]. */
/* Reads o from a temp holding a copy of its register: one made before if still valid, else a new
   one, which is added to copies. */
static int copyHalfOk;		/* CopySource may take a copy rounded to half (a half copy of it) */

/* The temp holding a copy of o that CopySource may take, or MAX_TEMPS; one rounded to half only
   if half is set. */
static int HeldCopyPrec(const Operand *o, int half)
{
	int t;

	for(t = 0; t < MAX_TEMPS && !o->rel; t++) {
		if((G.copyValid & TBIT(t)) && G.copyKind[t] == o->kind && G.copyIndex[t] == o->index &&
		   (o->kind != RK_INPUT || !(G.copyNoPersp & TBIT(t)) == !o->noPersp) &&
		   (half || !(G.copyHalf & TBIT(t))) &&
		   !(G.tempMask & TBIT(t)) && (!(G.busyMask & TBIT(t)) || (G.copyOut & TBIT(t))))
			return t;
	}
	return MAX_TEMPS;
}

static int HeldCopy(const Operand *o)
{
	return HeldCopyPrec(o, 0);
}

static void CopySource(Operand *o, Operand *copies, int *ncopies)
{
	Operand full;
	Dest d;
	int j, t;

	/* copied before? Its temp, released after the instructions reading it then, is taken again
	   while o is read (else a later temp of the reader could be the same register); one held for
	   something else since may be overwritten any time: copy again */
	t = HeldCopyPrec(o, copyHalfOk);
	if(t < MAX_TEMPS && !o->rel) {
		G.tempMask |= TBIT(t);
		o->kind = RK_TEMP;
		o->index = t;
		copies[(*ncopies)++] = OpTemp(t, 4);
		return;
	}
	t = NewTemp();
	d = DestTemp(t, 4);
	full = *o;
	full.neg = full.abs = 0;
	full.len = 4;
	for(j = 0; j < 4; j++)
		full.swz[j] = j;
	EmitInsn("MOV", &d, 1, &full, SL_DEST, -1);
	if(!o->rel) {
		G.copyKind[t] = o->kind;
		G.copyIndex[t] = o->index;
		G.copyValid |= TBIT(t);
		G.copyOut &= ~TBIT(t);
		G.copyHalf &= ~TBIT(t);
		if(o->kind == RK_INPUT && o->noPersp)		/* (a g[] copy serves g[] reads only) */
			G.copyNoPersp |= TBIT(t);
		else
			G.copyNoPersp &= ~TBIT(t);
	}
	o->kind = RK_TEMP;
	o->index = t;
	copies[(*ncopies)++] = OpTemp(t, 4);
}

static int ConstIndex(expr *e, int *idx);

/* Reads of constant register reg in e: of a uniform there (through the values substituted for
   variables), an array element only by a constant index. */
static int ConstRegReads(expr *e, int reg)
{
	VarInfo *v;
	int idx, n;

	if(!e)
		return 0;
	if(e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP && (v = PlainRef(e->bin.left)) != NULL &&
	   (v = Resolve(v))->cls == VC_UNIFORM && IsArray(v->type) && !IsVector(v->type, &n) &&
	   !IsMatrix(v->type, &n, &idx)) {
		if(!v->hasHome || v->homeKind != RK_CONST || !ConstIndex(e->bin.right, &idx))
			return ConstRegReads(e->bin.right, reg);
		n = RegsForType(v->type->arr.eltype);
		return v->homeIndex + idx * n <= reg && reg < v->homeIndex + (idx + 1) * n;
	}
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v->subst)
			return ConstRegReads(v->subst, reg);
		return v->cls == VC_UNIFORM && v->hasHome && v->homeKind == RK_CONST && v->homeIndex <= reg &&
			   reg < v->homeIndex + RegsForType(v->type);
	}
	switch(e->common.kind) {
	case UNARY_N:
		return ConstRegReads(e->un.arg, reg);
	case BINARY_N:
		return ConstRegReads(e->bin.left, reg) + ConstRegReads(e->bin.right, reg);
	case TRINARY_N:
		return ConstRegReads(e->tri.arg1, reg) + ConstRegReads(e->tri.arg2, reg) +
			   ConstRegReads(e->tri.arg3, reg);
	default:
		return 0;
	}
}

/* Reads of uniform register reg in the statement being generated (all of it) and those after it,
   stopping at limit. */
static int ConstRegReadsAhead(int reg, int limit)
{
	int s, n = 0;

	for(s = G.cur; s < G.nstmts && n < limit; s++)
		n += ConstRegReads(StmtExpr(s), reg);
	return n;
}

static int FpOutputCopy(const char *opname, const Dest *d, int nsrc, const Operand *s);

/* shared: the source that may read the same input as source 0 (TXL and TXB's level or bias,
   "TXLR R0, f[TEX0], f[TEX0].w" as the reference compiler has it), else -1 */
static void Legalize(int nsrc, Operand *src, Operand *copies, int *ncopies, int shared)
{
	int i, j, k = 0, clash;

	*ncopies = 0;
	MergeLiterals(nsrc, src);
	if(G.copyFirst && nsrc == 2 && src[0].kind == src[1].kind &&
	   (src[0].kind == RK_CONST || src[0].kind == RK_INPUT) && !src[0].rel && !src[1].rel &&
	   src[0].index != src[1].index)
		CopySource(&src[0], copies, ncopies);
	for(i = 1; i < nsrc; i++) {
		if(src[i].kind != RK_CONST && src[i].kind != RK_INPUT)
			continue;
		clash = 0;
		for(j = 0; j < i; j++) {
			/* fragment programs read an input in one source at most, also the same one (as the
			   reference compiler does: "MOVR R0, f[TEX0]; MULR R0, R0, R0" for p * p), unless
			   without perspective correction ("DP3R R0.x, g[TEX0], g[TEX0]") */
			if(src[j].kind == src[i].kind && (src[j].index != src[i].index || src[j].rel != src[i].rel ||
											   (src[i].rel && src[j].addrComp != src[i].addrComp) ||
											   (G.fp && src[i].kind == RK_INPUT && !(i == shared && j == 0) &&
												!(src[i].noPersp && src[j].noPersp)))) {
				clash++;
				k = j;
			}
		}
		/* of two constants, the one whose copy is held already, else a literal register rather
		   than a uniform read once or twice more: the literals of neighbouring instructions share
		   a register ("MOV R0.xyz, c[463].yxzy" for K[i].w * W[i], i = 0..2, as the reference
		   compiler has it), while a uniform read by many is better copied once (the saturation
		   matrix of the eyetoy sample, K in each element) */
		if(clash == 1 && !G.fp && src[i].kind == RK_CONST && !src[i].rel && !src[k].rel &&
		   (HeldCopy(&src[i]) < MAX_TEMPS ? 0 : HeldCopy(&src[k]) < MAX_TEMPS ? 1 :
			IsLiteral(&src[k]) && !IsLiteral(&src[i]) && ConstRegReadsAhead(src[i].index, 3) < 3))
			CopySource(&src[k], copies, ncopies);
		else if(clash)
			CopySource(&src[i], copies, ncopies);
	}
}

/*
 * Records an instruction as microcode fields. opname is the assembly mnemonic, with "_SAT" for
 * saturation and a trailing "C" for a condition register update (MOVC).
 */
static void AddUcode(const char *opname, const Dest *d, int nsrc, const Operand *s, int layout,
					 int texUnit)
{
	static const unsigned char vecSlots[3][3] = { { 0 }, { 0, 1 }, { 0, 1, 2 } };
	char name[32];
	RsxVpInsn *in;
	RsxVpDst *dst;
	unsigned char ccpos[4];
	int have[4], vec = -1, sca = -1, sat = 0, cc = 0, i, len, op;
	const unsigned char *slots;

	snprintf(name, sizeof(name), "%s", opname);
	len = (int) strlen(name);
	if(len > 4 && !strcmp(name + len - 4, "_SAT")) {
		sat = 1;
		name[len -= 4] = '\0';
	}
	if(!strcmp(name, "TEX")) {
		vec = RSX_VEC_TXL;
	} else {
		for(i = 0; i < 2 && vec < 0 && sca < 0; i++) {
			if(i == 1) {		/* "SLTC": SLT that also updates the condition register */
				if(len < 2 || name[len - 1] != 'C')
					break;
				name[len - 1] = '\0';
				cc = 1;
			}
			for(op = 0; op < 32; op++) {
				if(RsxVpVecOpName(op) && !strcmp(RsxVpVecOpName(op), name))
					vec = op;
				if(RsxVpScaOpName(op) && !strcmp(RsxVpScaOpName(op), name))
					sca = op;
			}
		}
		if(vec >= 0)
			sca = -1;			/* MOV runs on the vector unit */
	}
	if(vec < 0 && sca < 0) {
		Internal("instruction without an encoding");
		return;
	}

	if(G.nucode == G.maxucode) {
		G.maxucode = G.maxucode ? G.maxucode * 2 : 256;
		G.ucode = (RsxVpInsn *) realloc(G.ucode, G.maxucode * sizeof(RsxVpInsn));
		G.uline = (int *) realloc(G.uline, G.maxucode * sizeof(int));
	}
	G.uline[G.nucode] = -1;
	in = &G.ucode[G.nucode++];
	RsxVpInitInsn(in);
	in->vecOp = vec >= 0 ? vec : RSX_VEC_NOP;
	in->scaOp = sca >= 0 ? sca : RSX_SCA_NOP;
	in->sat = sat;
	in->ccUpdate = cc;
	in->texUnit = texUnit >= 0 ? texUnit : 0;

	dst = sca >= 0 ? &in->sca : &in->vec;
	if(d->kind == RK_TEMP || d->kind == RK_ADDR)
		dst->temp = d->index;			/* ARL: the address register */
	else if(d->kind == RK_OUTPUT)
		dst->out = d->index;
	for(i = 0; i < d->len; i++) {
		if(d->comp[i] >= 0)
			dst->mask |= 1 << d->comp[i];
	}
	if(d->ccTest) {
		for(i = 0; i < 4; i++) {
			have[i] = (dst->mask >> i) & 1;
			ccpos[i] = d->ccSwz[i];
		}
		FillUnwritten(ccpos, have);
		in->ccTest = 1;
		in->cond = d->ccCond;
		memcpy(in->ccSwz, ccpos, 4);
	}

	/* the scalar unit reads src2; ADD reads src0 and src2 */
	slots = vecSlots[nsrc - 1 < 0 ? 0 : nsrc - 1];
	for(i = 0; i < nsrc; i++) {
		RsxVpSrc *r;
		int slot = sca >= 0 ? 2 : (vec == RSX_VEC_ADD && i == 1) ? 2 : slots[i];

		r = &in->src[slot];
		*r = RsxVpMakeSrc(s[i].kind == RK_TEMP ? RSX_SRC_TEMP : s[i].kind == RK_INPUT ? RSX_SRC_INPUT :
						  RSX_SRC_CONST, s[i].index);
		SrcPositions(r->swz, &s[i], d, layout);
		r->neg = s[i].neg;
		r->abs = s[i].abs;
		r->rel = s[i].rel;
		r->addrReg = 0;
		r->addrSwz = s[i].rel ? s[i].addrComp : 0;
	}
}

/* Fragment program instruction names (the assembly mnemonics without suffixes). */
static const struct { const char *name; int op; } fpOps[] = {
	{ "NOP", RSX_FP_NOP }, { "MOV", RSX_FP_MOV }, { "MUL", RSX_FP_MUL }, { "ADD", RSX_FP_ADD },
	{ "MAD", RSX_FP_MAD }, { "DP3", RSX_FP_DP3 }, { "DP4", RSX_FP_DP4 }, { "DST", RSX_FP_DST },
	{ "MIN", RSX_FP_MIN }, { "MAX", RSX_FP_MAX }, { "SLT", RSX_FP_SLT }, { "SGE", RSX_FP_SGE },
	{ "SLE", RSX_FP_SLE }, { "SGT", RSX_FP_SGT }, { "SNE", RSX_FP_SNE }, { "SEQ", RSX_FP_SEQ },
	{ "FRC", RSX_FP_FRC }, { "FLR", RSX_FP_FLR }, { "DDX", RSX_FP_DDX }, { "DDY", RSX_FP_DDY },
	{ "TEX", RSX_FP_TEX }, { "TXP", RSX_FP_TXP }, { "TXD", RSX_FP_TXD }, { "RCP", RSX_FP_RCP },
	{ "RSQ", RSX_FP_RSQ }, { "EX2", RSX_FP_EX2 }, { "LG2", RSX_FP_LG2 }, { "LIT", RSX_FP_LIT },
	{ "LRP", RSX_FP_LRP }, { "STR", RSX_FP_STR }, { "SFL", RSX_FP_SFL }, { "COS", RSX_FP_COS },
	{ "SIN", RSX_FP_SIN }, { "POW", RSX_FP_POW }, { "TXL", RSX_FP_TXL }, { "TXB", RSX_FP_TXB },
	{ "DP2", RSX_FP_DP2 }, { "DIV", RSX_FP_DIV }, { "DIVSQ", RSX_FP_DIVSQ }, { "NRM", RSX_FP_NRM },
	{ "LIF", RSX_FP_LIF },
	{ "PK2", RSX_FP_PK2 }, { "PK16", RSX_FP_PK16 }, { "PK4", RSX_FP_PK4 }, { "PKB", RSX_FP_PKB }, { "PKG", RSX_FP_PKG },
	{ "UP2", RSX_FP_UP2 }, { "UP16", RSX_FP_UP16 }, { "UP4", RSX_FP_UP4 }, { "UPB", RSX_FP_UPB }, { "UPG", RSX_FP_UPG },
};

static int FpPackOp(int op);
static int FpOpcode(const char *name)
{
	int i;

	for(i = 0; i < (int) (sizeof(fpOps) / sizeof(fpOps[0])); i++) {
		if(!strcmp(fpOps[i].name, name))
			return fpOps[i].op;
	}
	return -1;
}

static RsxFpInsn *NewFpInsn(void)
{
	RsxFpInsn *in;

	if(G.nfucode == G.maxfucode) {
		G.maxfucode = G.maxfucode ? G.maxfucode * 2 : 256;
		G.fucode = (RsxFpInsn *) realloc(G.fucode, G.maxfucode * sizeof(RsxFpInsn));
	}
	G.fline = (int *) realloc(G.fline, G.maxfucode * sizeof(int));
	G.fline[G.nfucode] = -1;
	in = &G.fucode[G.nfucode++];
	RsxFpInitInsn(in);
	return in;
}

/* Records a fragment program instruction (see AddUcode for the name's suffixes). */
static int FpSetOp(int op);

static void AddFpUcode(const char *opname, const Dest *d, int nsrc, const Operand *s, int layout,
					   int texUnit)
{
	char name[32];
	RsxFpInsn *in;
	unsigned char ccpos[4];
	int have[4], sat = 0, cc = 0, scale = 0, prec = 0, i, len, op;

	snprintf(name, sizeof(name), "%s", opname);
	len = (int) strlen(name);
	if(len > 3 && name[len - 3] == '_' && (name[len - 2] == 'M' || name[len - 2] == 'D')) {
		scale = (name[len - 1] == '2' ? 1 : name[len - 1] == '4' ? 2 : 3) + (name[len - 2] == 'D' ? 4 : 0);
		name[len -= 3] = '\0';
	}
	if(len > 4 && !strcmp(name + len - 4, "_SAT")) {
		sat = 1;
		name[len -= 4] = '\0';
	}
	op = FpOpcode(name);
	if(op < 0 && len >= 2 && name[len - 1] == 'C') {
		name[--len] = '\0';
		cc = 1;
		op = FpOpcode(name);
	}
	if(op < 0 && len >= 2 && (name[len - 1] == 'H' || name[len - 1] == 'X' || name[len - 1] == 'B')) {
		prec = name[len - 1] == 'H' ? 1 : name[len - 1] == 'X' ? 2 : 3;	/* MULH, MULX, MULB */
		name[--len] = '\0';
		op = FpOpcode(name);
	}
	if(op < 0) {
		Internal("instruction without an encoding");
		return;
	}
	in = NewFpInsn();
	in->op = op;
	in->sat = sat;
	in->scale = scale;
	in->prec = prec;
	in->fixedSrc = prec == 2 && G.prec == 2 && G.fixedSrc;
	in->ccUpdate = cc;
	in->halfCmp = nsrc == 2 && FpSetOp(op) && (G.halfCmp || prec == 1);
	in->texUnit = texUnit >= 0 ? texUnit : 0;
	in->mask = 0;
	for(i = 0; i < d->len; i++) {
		if(d->comp[i] >= 0)
			in->mask |= 1 << d->comp[i];
	}
	in->dst = d->kind == RK_TEMP || d->kind == RK_OUTPUT ? d->index : RSX_FP_NO_DST;
	if(d->ccTest) {
		for(i = 0; i < 4; i++) {
			have[i] = (in->mask >> i) & 1;
			ccpos[i] = d->ccSwz[i];
		}
		FillUnwritten(ccpos, have);
		in->cond = d->ccCond;
		memcpy(in->ccSwz, ccpos, 4);
	}
	in->nsrc = nsrc;
	for(i = 0; i < nsrc; i++) {
		RsxFpSrc *r = &in->src[i];

		switch(s[i].kind) {
		case RK_TEMP:
			r->type = RSX_FP_SRC_TEMP;
			r->index = s[i].index;
			break;
		case RK_INPUT:
			r->type = RSX_FP_SRC_INPUT;
			in->input = s[i].index;
			in->noPersp = s[i].noPersp;
			break;
		case RK_CONST:
			r->type = RSX_FP_SRC_CONST;
			if(s[i].index >= G.firstConst && s[i].index - G.firstConst < G.npool) {
				memcpy(in->constVal, G.pool[s[i].index - G.firstConst].v, sizeof(in->constVal));
				in->poolReg = s[i].index - G.firstConst + 1;
			} else {
				in->constParam = s[i].index;	/* value filled in from the uniform's default */
			}
			break;
		default:
			Internal("register cannot be read");
			break;
		}
		SrcPositions(r->swz, &s[i], d, layout);
		r->neg = s[i].neg;
		r->abs = s[i].abs;
	}
}

static const char *TexTargetName(int unit)
{
	switch(unit >= 0 && unit < RSX_FP_MAX_TEXUNITS ? G.texTarget[unit] : TYPE_BASE_SAMPLER2D) {
	case TYPE_BASE_SAMPLER1D: return "1D";
	case TYPE_BASE_SAMPLER3D: return "3D";
	case TYPE_BASE_SAMPLERCUBE: return "CUBE";
	case TYPE_BASE_SAMPLERRECT: return "RECT";
	default: return "2D";
	}
}

static void CountInsn(void)
{
	G.ninsns++;
	if(G.ninsns > (G.fp ? RSX_FP_MAX_INSTRUCTIONS : RSX_VP_MAX_INSTRUCTIONS) && !G.insnsFull && G.loc) {
		G.insnsFullLoc = *G.loc;		/* report the statement that crossed the limit */
		G.insnsFull = 1;
	}
}

static Operand InputInTemp(Operand a, int inPrec);

/* Is the input register that of a varying of this base type? */
static int IsInputOf(int index, int base)
{
	VarInfo *v;

	for(v = G.vars; v; v = v->next)
		if(v->cls == VC_INPUT && v->homeIndex == index && IsTypeBase(v->type, base))
			return 1;
	return 0;
}

/* Is the input register that of a varying declared fixed, or a color (in range)? */
static int IsFixedInput(int index)
{
	return index == REG_FPIN_COL0 || index == REG_FPIN_COL1 || IsInputOf(index, TYPE_BASE_FIXED);
}

/* Does MOV d, o leave every component as it is? */
static int IsSelfCopy(const Dest *d, const Operand *o)
{
	int i;

	if(d->ccTest || d->cond || d->sat || d->scale || o->neg || o->abs || o->rel || o->kind != d->kind ||
	   o->index != d->index || (d->kind != RK_TEMP && d->kind != RK_OUTPUT))
		return 0;
	for(i = 0; i < d->len; i++) {
		if(d->comp[i] >= 0 && o->swz[o->len == 1 ? 0 : i] != d->comp[i])
			return 0;
	}
	return 1;
}

static void EmitInsn(const char *opname, const Dest *d, int nsrc, Operand *src, int layout,
					 int texUnit)
{
	char text[256], dtext[64], stext[64], precName[16], satName[24], scaleName[32];
	Operand s[3], copies[6];
	Dest dc;
	int i, ncopies, cc, len, prec = G.prec > d->prec ? G.prec : d->prec, packHalf = 0, outer = G.prec;

	if(!WritesSomething(d))
		return;
	/* a packed value's bits are often no number (a NaN, a denormal): packs and unpacks compute at full
	   precision, or half precision changes them (seen on the PS3). What is unpacked may be stored as half
	   (as the reference compiler: "UPBR H0, R0") */
	if(G.fp && prec && FpPackOp(FpOpcode(opname))) {
		packHalf = FpPackOp(FpOpcode(opname)) < 0;
		prec = G.prec = 0;		/* (the copies of what it reads, too) */
	}
	if(!strcmp(opname, "MOV") && nsrc == 1 && IsSelfCopy(d, &src[0]) && (prec == 0 || (d->prec == 1 && prec < 2)))
		return;			/* "x = x * 1": the value is in place already (not a MOVX: it clamps) */
	/* a copy to fixed cuts what it reads from a register, not an input (one of a varying declared
	   fixed is left so, as the reference compiler has it); arithmetic cuts neither the inputs it
	   reads nor, if it reads one, its result */
	if(G.fp && prec == 2 && nsrc == 1 && !strcmp(opname, "MOV") && !d->scale && src[0].kind == RK_INPUT &&
	   (src[0].abs || !IsFixedInput(src[0].index)))
		src[0] = InputInTemp(src[0], 0);
	if(G.fp && prec == 2 && texUnit < 0 && strcmp(opname, "KIL") && (strcmp(opname, "MOV") || d->scale))
		for(i = 0; i < nsrc; i++)
			if(src[i].kind == RK_INPUT)
				src[i] = InputInTemp(src[i], G.prec == 2 && G.fixedSrc ? 2 : 0);
	if(G.fp && prec && texUnit < 0 && strcmp(opname, "KIL")) {
		/* MULH, DP3HC: the precision goes before the condition code flag */
		char p = prec == 1 ? 'H' : prec == 2 ? 'X' : 'B';

		len = (int) strlen(opname);
		if(FpOpcode(opname) >= 0) {
			snprintf(precName, sizeof(precName), "%s%c", opname, p);
			opname = precName;
		} else if(len > 1 && len < (int) sizeof(precName) - 1 && opname[len - 1] == 'C') {
			memcpy(precName, opname, len - 1);
			precName[len - 1] = '\0';
			if(FpOpcode(precName) >= 0) {
				precName[len - 1] = p;
				precName[len] = 'C';
				precName[len + 1] = '\0';
				opname = precName;
			}
		}
	}
	if(d->sat) {
		snprintf(satName, sizeof(satName), "%s_SAT", opname);
		opname = satName;
	}
	if(d->scale) {
		static const char *scales[] = { "", "_M2", "_M4", "_M8", "", "_D2", "_D4", "_D8" };

		snprintf(scaleName, sizeof(scaleName), "%s%s", opname, scales[d->scale & 7]);
		opname = scaleName;
	}
	if(d->cond) {
		dc = *d;
		dc.cond = NULL;
		dc = CondDest(dc, GenCC(d->cond));
		if(d->condVec) {
			for(i = 0; i < dc.len; i++)
				if(dc.comp[i] >= 0)
					dc.ccSwz[(int) dc.comp[i]] = d->condSwz[(int) dc.comp[i]];
		}
		d = &dc;
	}
	for(i = 0; i < nsrc; i++)
		s[i] = src[i];
	ncopies = 0;
	if(G.fp && texUnit < 0 && strncmp(opname, "MOV", 3) != 0) {
		/* arithmetic reads an input with perspective correction (f[]) from a copy: each
		   instruction reading f[] takes SCT's interpolation in its shader pass. The copy is
		   made once and reused; one read by a single instruction goes back to reading the
		   input (ReallocateTemps) */
		for(i = 0; i < nsrc; i++) {
			if(s[i].kind == RK_INPUT && !s[i].noPersp && !s[i].rel)
				CopySource(&s[i], copies, &ncopies);
		}
	} else if(G.fp && texUnit < 0 && nsrc == 1 && s[0].kind == RK_INPUT && !s[0].noPersp && !s[0].rel &&
			  !s[0].neg && !s[0].abs && !d->cond && !d->ccTest &&
			  HeldCopyPrec(&s[0], prec == 1) < MAX_TEMPS && !(d->kind == RK_TEMP && G.copyValid & TBIT(d->index) &&
											   G.copyKind[d->index] == s[0].kind && G.copyIndex[d->index] == s[0].index)) {
		/* a copy of an input reads one made before (an output color written with it: "MOVR R0,
		   f[TEX0]; MOVR R2, R0"), so SCT's interpolation is taken once; one rounded to half by a
		   half copy */
		copyHalfOk = prec == 1;
		CopySource(&s[0], copies, &ncopies);
		copyHalfOk = 0;
	}
	Legalize(nsrc, s, copies + ncopies, &i, G.fp && texUnit >= 0 && nsrc == 2 ? 1 : -1);
	ncopies += i;
	DestText(dtext, d);
	snprintf(text, sizeof(text), "%-7s %s", opname, dtext);
	for(i = 0; i < nsrc; i++) {
		if(G.fp && texUnit >= 0 && i > 0 && nsrc == 2)
			break;			/* cgcomp reads TXB/TXL's lod or bias from the coordinate's w */
		SrcText(stext, &s[i], d, layout);
		strcat(text, ", ");
		strcat(text, stext);
	}
	if(texUnit >= 0)
		sprintf(text + strlen(text), ", texture[%d], %s", texUnit, G.fp ? TexTargetName(texUnit) : "2D");
	strcat(text, ";");
	Line("%s", text);
	if((d->kind == RK_TEMP || (G.fp && d->kind == RK_OUTPUT)) && d->index < MAX_TEMPS)
		G.copyValid &= ~TBIT(d->index);		/* no longer a copy (see Legalize) */
	if(G.fp && prec <= 1 && FpOutputCopy(opname, d, nsrc, s)) {
		/* "MOV o[COL1], f[TEX0]": R2 holds a copy of the input, which an instruction reading
		   it with another input may read instead of copying it again (as the reference
		   compiler: "MOVR R2, f[TEX0]; ... MULR R3, R0, R2") */
		G.copyKind[d->index] = RK_INPUT;
		G.copyIndex[d->index] = s[0].index;
		G.copyValid |= TBIT(d->index);
		G.copyOut |= TBIT(d->index);
		G.copyNoPersp &= ~TBIT(d->index);		/* (FpOutputCopy: f[] only) */
		if(prec)
			G.copyHalf |= TBIT(d->index);
		else
			G.copyHalf &= ~TBIT(d->index);
	}
	if(G.fp)
		AddFpUcode(opname, d, nsrc, s, layout, texUnit);
	if(packHalf && G.nfucode)
		G.fucode[G.nfucode - 1].halfOut = 1;
	if(!G.fp)
		AddUcode(opname, d, nsrc, s, layout, texUnit);
	cc = G.fp ? G.nfucode && G.fucode[G.nfucode - 1].ccUpdate : G.nucode && G.ucode[G.nucode - 1].ccUpdate;
	G.lastLine = G.nlines - 1;
	G.lastFp = G.fp ? G.nfucode - 1 : -1;
	if(G.fp && G.nfucode)
		G.fline[G.nfucode - 1] = G.nlines - 1;
	if(!G.fp && G.nucode)
		G.uline[G.nucode - 1] = G.nlines - 1;
	if(cc || (G.ccOp.kind == d->kind && G.ccOp.index == d->index))
		G.ccValid = 0;
	if(cc || (G.ccCmpA.kind == d->kind && G.ccCmpA.index == d->index) ||
	   (G.ccCmpB.kind == d->kind && G.ccCmpB.index == d->index))
		G.ccCmpValid = 0;
	CountInsn();
	for(i = 0; i < ncopies; i++)
		Release(&copies[i]);
	G.prec = outer;
}

/* Does a fragment instruction copy an input whole into the temp an output color lives in,
   without changing it? */
static int FpOutputCopy(const char *opname, const Dest *d, int nsrc, const Operand *s)
{
	int i;

	if((strcmp(opname, "MOV") && strcmp(opname, "MOVH")) || nsrc != 1 || d->kind != RK_OUTPUT || d->index == REG_FPOUT_DEPTH ||
	   d->index >= MAX_TEMPS || d->len != 4 || d->ccTest || d->cond || d->sat || d->scale ||
	   s[0].kind != RK_INPUT || s[0].rel || s[0].neg || s[0].abs || s[0].noPersp || s[0].len != 4)
		return 0;
	for(i = 0; i < 4; i++) {
		if(d->comp[i] != i || s[0].swz[i] != i)
			return 0;
	}
	return 1;
}

static void Emit1(const char *op, const Dest *d, Operand a, int layout)
{
	EmitInsn(op, d, 1, &a, layout, -1);
}

static void Emit2(const char *op, const Dest *d, Operand a, Operand b, int layout)
{
	Operand s[2];

	s[0] = a;
	s[1] = b;
	EmitInsn(op, d, 2, s, layout, -1);
}

static void Emit3(const char *op, const Dest *d, Operand a, Operand b, Operand c)
{
	Operand s[3];

	s[0] = a;
	s[1] = b;
	s[2] = c;
	EmitInsn(op, d, 3, s, SL_DEST, -1);
}

/* The compare instruction for a comparison node, or NULL. */
static const char *CompareOp(expr *e)
{
	if(e->common.kind != BINARY_N)
		return NULL;
	switch(e->bin.op) {
	case LT_OP: case LT_V_OP: case LT_SV_OP: case LT_VS_OP: return "SLT";
	case GT_OP: case GT_V_OP: case GT_SV_OP: case GT_VS_OP: return "SGT";
	case LE_OP: case LE_V_OP: case LE_SV_OP: case LE_VS_OP: return "SLE";
	case GE_OP: case GE_V_OP: case GE_SV_OP: case GE_VS_OP: return "SGE";
	case EQ_OP: case EQ_V_OP: case EQ_SV_OP: case EQ_VS_OP: return "SEQ";
	case NE_OP: case NE_V_OP: case NE_SV_OP: case NE_VS_OP: return "SNE";
	default: return NULL;
	}
}

static void SetCC(Operand c);
static Operand Gen(expr *e);

/*
 * Sets CC0 from the condition e. A comparison is computed straight into the
 * condition register ("SLTC RC.x, a, b") instead of into a register that MOVC then copies.
 * Returns the length of the condition.
 */
static int CompareCond(const char *op)
{
	switch(op[1]) {
	case 'L': return op[2] == 'T' ? CC_LT : CC_LE;
	case 'G': return op[2] == 'T' ? CC_GT : CC_GE;
	case 'E': return CC_EQ;
	default: return CC_NE;
	}
}

/* The test of b OP a for the test of a OP b. */
static int MirrorCond(int cond)
{
	switch(cond) {
	case CC_LT: return CC_GT;
	case CC_GT: return CC_LT;
	case CC_LE: return CC_GE;
	case CC_GE: return CC_LE;
	default: return cond;
	}
}

static int GenCCNode(expr *e);

/* Are both sides of a comparison half values? */
static int ComparesHalves(expr *e)
{
	return PrecOf(e->bin.left) == 1 && PrecOf(e->bin.right) == 1;
}

/* Conditions are computed at full precision: a half MOVC would flush small values to zero. */
static int GenCC(expr *e)
{
	int prec = G.prec, n;

	G.prec = 0;
	G.ccBase = 0;
	n = GenCCNode(e);
	G.prec = prec;
	return n;
}

static int GenCCNode(expr *e)
{
	const char *op = CompareOp(e);
	char name[8];
	Operand a, b, c;
	Dest d;
	int i, zr, n = TypeLen(e->common.type);

	G.ccCond = CC_NE;
	e = Unsubst(e);
	op = CompareOp(e);
	n = TypeLen(e->common.type);
	if(e->common.kind == UNARY_N && (e->un.op == BNOT_OP || e->un.op == BNOT_V_OP)) {
		n = GenCC(e->un.arg);					/* !c: the opposite test */
		G.ccCond = InverseCond(G.ccCond);
		return n;
	}
	if(op && n >= 1 && n <= 4 && ((zr = IsZeroConst(e->bin.right)) || IsZeroConst(e->bin.left))) {
		c = Gen(zr ? e->bin.left : e->bin.right);	/* x > 0: CC from x, tested GT */
		if(c.len == n) {
			SetCC(c);
			Release(&c);
			G.ccCond = zr ? CompareCond(op) : MirrorCond(CompareCond(op));
			return n;
		}
		Release(&c);
	}
	if(op && n >= 1 && n <= 4) {
		if(G.ccCmpValid && G.ccCmp == e && G.ccCmpN == n) {	/* tested again: CC still holds it */
			G.ccBase = 0;
			G.ccCond = CC_NE;
			return n;
		}
		a = Gen(e->bin.left);
		b = Gen(e->bin.right);
		memset(&d, 0, sizeof(d));
		d.kind = RK_NONE;
		d.len = n;
		for(i = 0; i < 4; i++)
			d.comp[i] = i < n ? i : -1;
		snprintf(name, sizeof(name), "%sC", op);
		G.halfCmp = ComparesHalves(e);
		Emit2(name, &d, a, b, SL_DEST);
		G.halfCmp = 0;
		G.ccBase = 0;		/* (a or b may hold a "?:", which tested its condition elsewhere) */
		if(!a.owned && !b.owned && a.kind != RK_ADDR && b.kind != RK_ADDR && !a.rel && !b.rel) {
			G.ccCmp = e;
			G.ccCmpN = n;
			G.ccCmpA = a;
			G.ccCmpB = b;
			G.ccCmpValid = 1;
		}
		Release(&a);
		Release(&b);
		G.ccCond = CC_NE;
		return n;
	}
	c = Gen(e);
	SetCC(c);
	n = c.len;
	Release(&c);
	G.ccCond = CC_NE;
	return n;
}

static int SameOperand(const Operand *a, const Operand *b)
{
	return a->kind == b->kind && a->index == b->index && a->len == b->len && a->neg == b->neg &&
		   a->abs == b->abs && a->rel == b->rel && (!a->rel || a->addrComp == b->addrComp) &&
		   !memcmp(a->swz, b->swz, a->len);
}

/* Fragment programs: makes the instruction of a listing line one that sets CC as well ("DP3" to
   "DP3C", "MUL_SAT" to "MULC_SAT"). Returns 0 where the line has no opcode to change. */
static int SetLineCC(int l)
{
	char *line = G.lines[l], *sp, buf[256];
	int n;

	if(!(sp = strchr(line, ' ')) || sp - line > 16)
		return 0;
	if(sp - line > 4 && !strncmp(sp - 4, "_SAT", 4))
		sp -= 4;
	n = (int) (sp - line);
	sp += strspn(sp, "_SAT");		/* past the opcode */
	snprintf(buf, sizeof(buf), "%.*sC%.*s%s", n, line, (int) (sp - line - n), line + n,
			 sp[0] == ' ' && sp[1] == ' ' ? sp + 1 : sp);	/* the operands stay in their column */
	free(G.lines[l]);
	G.lines[l] = strdup(buf);
	return 1;
}

/*
 * If the instruction just emitted wrote c (element i in component i), it sets CC as well ("DP3C
 * R1.x" instead of "DP3 R1.x; MOVC RC.x, R1.x"). Vertex programs: one of the vector unit alone
 * ("MULC R2.w" for an early return's flag, as the reference compiler's "MULC RC.y, R1.x, R1.y").
 */
static int SetCCAtProducerVp(const Operand *c)
{
	RsxVpInsn *in;
	int i, need = 0;

	if(c->kind != RK_TEMP || c->neg || c->abs || c->rel || !G.nucode || G.lastLine != G.nlines - 1 ||
	   G.uline[G.nucode - 1] != G.lastLine)
		return 0;
	in = &G.ucode[G.nucode - 1];
	if(in->ccUpdate || in->ccTest || in->scaOp != RSX_SCA_NOP || in->vecOp == RSX_VEC_NOP ||
	   in->vecOp == RSX_VEC_ARL || in->vecOp == RSX_VEC_ARR || in->vecOp == RSX_VEC_ARA ||
	   in->vecOp == RSX_VEC_TXL || in->vec.temp != c->index || in->vec.out != RSX_VP_NO_REG)
		return 0;
	if(c->len == 1) {
		need = 1 << c->swz[0];
	} else {
		for(i = 0; i < c->len; i++) {
			if(c->swz[i] != i)
				return 0;
			need |= 1 << i;
		}
	}
	if((in->vec.mask & need) != need)
		return 0;
	if(!SetLineCC(G.lastLine))
		return 0;
	in->ccUpdate = 1;
	in->ccReg = 0;
	G.ccOp = *c;
	G.ccOp.owned = 0;
	G.ccValid = 1;
	G.ccBase = G.ccOpBase = c->len == 1 ? c->swz[0] : 0;
	return 1;
}

static int SetCCAtProducer(const Operand *c)
{
	RsxFpInsn *in;
	int i, need = 0;

	if(!G.fp)
		return SetCCAtProducerVp(c);
	if(c->kind != RK_TEMP || c->neg || c->abs || G.lastFp < 0 || G.lastFp != G.nfucode - 1 ||
	   G.lastLine != G.nlines - 1)
		return 0;
	in = &G.fucode[G.lastFp];
	if(in->flow || in->ccUpdate || in->cond != RSX_FP_COND_TR || in->dst != c->index || in->dstHalf ||
	   in->op == RSX_FP_KIL || in->op == RSX_FP_TEX || in->op == RSX_FP_TXP || in->op == RSX_FP_TXL ||
	   in->op == RSX_FP_TXB || in->op == RSX_FP_TXD)
		return 0;
	if(c->len == 1) {
		need = 1 << c->swz[0];		/* a scalar is tested where it was written */
	} else {
		for(i = 0; i < c->len; i++) {
			if(c->swz[i] != i)
				return 0;
			need |= 1 << i;
		}
	}
	if((in->mask & need) != need)
		return 0;
	if(!SetLineCC(G.lastLine))
		return 0;
	in->ccUpdate = 1;
	G.ccOp = *c;
	G.ccOp.owned = 0;
	G.ccValid = 1;
	G.ccBase = G.ccOpBase = c->len == 1 ? c->swz[0] : 0;
	return 1;
}

/* Sets CC0 element i from element i of the operand, unless it holds that already. */
static void SetCCNode(Operand c);

static void SetCC(Operand c)
{
	int prec = G.prec;

	G.prec = 0;
	SetCCNode(c);
	G.prec = prec;
}

static void SetCCNode(Operand c)
{
	Dest d;
	int i;

	if(G.ccValid && SameOperand(&G.ccOp, &c)) {
		G.ccBase = G.ccOpBase;
		return;
	}
	if(SetCCAtProducer(&c))
		return;
	memset(&d, 0, sizeof(d));
	d.kind = RK_NONE;
	d.len = c.len;
	for(i = 0; i < 4; i++)
		d.comp[i] = i < c.len ? i : -1;
	Emit1("MOVC", &d, c, SL_DEST);
	G.ccBase = 0;
	if(c.kind != RK_ADDR && !c.rel) {
		G.ccOp = c;
		G.ccOp.owned = 0;
		G.ccValid = 1;
		G.ccOpBase = 0;
	}
}

/* The destination, written only where the condition element of each written element is true. */
static Dest CondDest(Dest d, int condLen)
{
	int i;

	d.ccTest = 1;
	d.ccCond = G.ccCond;
	for(i = 0; i < d.len; i++) {
		if(d.comp[i] >= 0)
			d.ccSwz[(int) d.comp[i]] = condLen == 1 ? G.ccBase : i;
	}
	return d;
}

/****************************************** Values ********************************************/

static Operand Gen(expr *e);
static void GenInto(expr *e, Dest *d);
static void EmitBranch(int label, int when);

static Operand OpNone(void)
{
	Operand o;

	memset(&o, 0, sizeof(o));
	o.kind = RK_CONST;
	o.index = G.firstConst;
	o.len = 1;
	return o;
}

static Operand OpVar(VarInfo *v)
{
	Operand o;
	int i, len;

	v = Resolve(v);
	memset(&o, 0, sizeof(o));
	len = TypeLen(v->type);
	if(len == 0) {
		Internal("matrix, array or struct used as a value");
		return OpNone();
	}
	switch(v->cls) {
	case VC_LOCAL:
	case VC_UNIFORM:
	case VC_INPUT:
		if(!v->hasHome || v->homeKind == RK_OUTPUT) {
			Internal("variable without readable register");
			return OpNone();
		}
		break;
	case VC_OUTPUT:
		Internal("read of an output register");
		return OpNone();
	case VC_SAMPLER:
		NotYet("sampler used outside a texture lookup");
		return OpNone();
	default:
		NotYet("uniform of this type in expressions");
		return OpNone();
	}
	o.kind = v->homeKind;
	o.index = v->homeIndex;
	o.len = len;
	o.noPersp = G.fp && Cg->noPerspective && o.kind == RK_INPUT && o.index >= RSX_FP_IN_TEX0 && o.index < RSX_FP_IN_FACE;
	for(i = 0; i < 4; i++)
		o.swz[i] = v->homeComp + (i < len ? i : len - 1);
	return o;
}

static int ConstIndex(expr *e, int *idx)
{
	float val[4];

	if(!e || e->common.kind != CONST_N || ConstValues(e, val) != 1)
		return 0;
	*idx = (int) val[0];
	return 1;
}

/* Appends s to the key being built in buf; 0 if it does not fit. */
static int KeyAppend(char *buf, const char *s)
{
	size_t n = strlen(buf), m = strlen(s);

	if(n + m + 1 > ADDR_KEY_SIZE)
		return 0;
	memcpy(buf + n, s, m + 1);
	return 1;
}

/* Appends a description of the scalar index expression e to buf, if its value cannot change once
   computed (literals, uniforms, varying inputs, locals assigned once, operations on them); 0 otherwise.
   The generated code has no loops, so a local assigned once keeps its value after the assignment. */
static expr *IndexCastOf(expr *e);

static int IndexKey(expr *e, char *buf)
{
	char part[48];
	float val[4];
	VarInfo *v;

	if(!e)
		return 0;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v->subst)
			return IndexKey(IndexCastOf(e) ? IndexCastOf(e) : v->subst, buf);
		if(v->cls == VC_LOCAL && !(v->defs == 1 && !v->inLoop)) {
			/* a variable assigned more than once (a loop's counter): the same value until it is
			   assigned again ("light[i].pos ... light[i].col" in a loop's body; a label, where a
			   loop goes back to, forgets every address) */
			snprintf(part, sizeof(part), "v%p#%d", (void *) v, v->wgen);
			return KeyAppend(buf, part);
		}
		if(v->cls != VC_INPUT && v->cls != VC_UNIFORM && v->cls != VC_LOCAL)
			return 0;
		snprintf(part, sizeof(part), "v%p", (void *) v);
		return KeyAppend(buf, part);
	}
	switch(e->common.kind) {
	case CONST_N:
		if(ConstValues(e, val) != 1)
			return 0;
		snprintf(part, sizeof(part), "k%.9g", val[0]);
		return KeyAppend(buf, part);
	case UNARY_N:
		snprintf(part, sizeof(part), "(u%d.%d ", e->un.op, e->un.subop);
		return KeyAppend(buf, part) && IndexKey(e->un.arg, buf) && KeyAppend(buf, ")");
	case BINARY_N:
		if(e->bin.op == FUN_CALL_OP || IsAssignOp(e->bin.op))
			return 0;
		snprintf(part, sizeof(part), "(b%d.%d ", e->bin.op, e->bin.subop);
		return KeyAppend(buf, part) && IndexKey(e->bin.left, buf) && KeyAppend(buf, " ") &&
			   IndexKey(e->bin.right, buf) && KeyAppend(buf, ")");
	default:
		return 0;
	}
}

/* Does e hold a whole number (a truncation to int, an int constant, sums and products of them)? */
static int IsIntegralValue(expr *e, int depth)
{
	VarInfo *v;
	expr *d, *l;
	float val[4];
	int i, n;

	if(!e || depth > 8)
		return 0;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v->subst)
			return IsIntegralValue(v->subst, depth + 1);
		/* an int variable or uniform (a loop's counter): a whole number, as the reference
		   compiler takes it */
		if((v->cls == VC_LOCAL || v->cls == VC_UNIFORM) && v->type && (IsScalar(v->type) || IsVector(v->type, &n)) &&
		   (GetBase(v->type) == TYPE_BASE_INT || GetBase(v->type) == TYPE_BASE_CINT))
			return 1;
		if(v->cls != VC_LOCAL || v->defs != 1 || v->lastDef < 0 || !(d = StmtExpr(v->lastDef)) ||
		   d->common.kind != BINARY_N || (d->bin.op != ASSIGN_OP && d->bin.op != ASSIGN_V_OP))
			return 0;
		return IsIntegralValue(d->bin.right, depth + 1);
	}
	switch(e->common.kind) {
	case CONST_N:
		n = ConstValues(e, val);
		for(i = 0; i < n; i++) {
			if(val[i] != (float) (int) val[i])
				return 0;
		}
		return n > 0;
	case UNARY_N:
		switch(e->un.op) {
		case CAST_CS_OP: case CAST_CV_OP:
			if(CastNeedsCode(e) && (SUBOP_GET_T2(e->un.subop) == TYPE_BASE_INT ||
									SUBOP_GET_T2(e->un.subop) == TYPE_BASE_CINT))
				return 1;		/* truncated */
			return IsIntegralValue(e->un.arg, depth + 1);
		case SWIZZLE_Z_OP: case NEG_OP: case NEG_V_OP: case POS_OP:
			return IsIntegralValue(e->un.arg, depth + 1);
		case VECTOR_V_OP:
			for(l = e->un.arg; l; l = l->bin.right) {
				if(!IsIntegralValue(l->bin.left, depth + 1))
					return 0;
			}
			return 1;
		default:
			return 0;
		}
	case BINARY_N:
		switch(e->bin.op) {
		case ADD_OP: case ADD_V_OP: case SUB_OP: case SUB_V_OP: case MUL_OP: case MUL_V_OP:
			return IsIntegralValue(e->bin.left, depth + 1) && IsIntegralValue(e->bin.right, depth + 1);
		case MOD_OP: case MOD_V_OP:
			return 1;
		case FUN_BUILTIN_OP: {
			expr *a0, *a1;

			if(IsBuiltinCall(e, RSX_BI_FLOOR, &a0, &a1) ||		/* "int s = floor(x * 5)" */
			   IsBuiltinCall(e, RSX_BI_SIGN, &a0, &a1))
				return 1;
			return (IsBuiltinCall(e, RSX_BI_MIN, &a0, &a1) || IsBuiltinCall(e, RSX_BI_MAX, &a0, &a1)) &&
				   IsIntegralValue(a0, depth + 1) && IsIntegralValue(a1, depth + 1);
		}
		default:
			return 0;
		}
	default:
		return 0;
	}
}

/*
 * Loads floor(index) * scale into a component of A0 and returns the component. Constant terms
 * added to the index go to *offset instead (scaled), to become part of the relative constant
 * address. A component that already holds the same index, from an earlier statement, is reused.
 * An index "V.k" loads every component of the vector V at once (see below).
 */
/* The value converted, for a variable standing for "int(v)" (IsIndexCast); NULL otherwise. */
static expr *IndexCastOf(expr *e)
{
	VarInfo *v = PlainRef(e) ? Resolve(PlainRef(e)) : NULL;

	if(!v || !v->subst || v->subst->common.kind != UNARY_N ||
	   (v->subst->un.op != CAST_CS_OP && v->subst->un.op != CAST_CV_OP))
		return NULL;
	return CastSource(v->subst);
}

static int GenAddress(expr *index, int scale, int *offset)
{
	char key[ADDR_KEY_SIZE], keys[4][ADDR_KEY_SIZE];
	expr *vec;
	Operand a, t1;
	Dest d, td;
	float fscale = (float) scale;
	int k, c, best, keyed, t, n;

	*offset = 0;
	for(;;) {
		/* (int) x truncates and ARL rounds down: they differ only for negative x, which is out of
		   the array anyway. Not once a constant was added ("(int) y + 2": y in (-2, 0) is element
		   2, not 1): then x is truncated first, as the reference compiler does */
		while(index->common.kind == UNARY_N && (index->un.op == POS_OP ||
				(index->un.op == CAST_CS_OP && (!*offset || IsIntegralValue(index->un.arg, 0)))))
			index = index->un.arg;
		if(PlainRef(index) && IndexCastOf(index) && (!*offset || IsIntegralValue(IndexCastOf(index), 0)))
			index = IndexCastOf(index);
		if(index->common.kind != BINARY_N)
			break;
		if(index->bin.op == ADD_OP && ConstIndex(index->bin.right, &k)) {
			*offset += k * scale;
			index = index->bin.left;
		} else if(index->bin.op == ADD_OP && ConstIndex(index->bin.left, &k)) {
			*offset += k * scale;
			index = index->bin.right;
		} else if(index->bin.op == SUB_OP && ConstIndex(index->bin.right, &k)) {
			*offset -= k * scale;
			index = index->bin.left;
		} else {
			break;
		}
	}

	/* "V[k]" with V a vector and k constant, as "V.k" (vs_skinmesh's "boneIndex[0]"): the bone
	   indices then share one MUL and one ARL (below) */
	if(index->common.kind == BINARY_N && index->bin.op == ARRAY_INDEX_OP && ConstIndex(index->bin.right, &k) &&
	   (n = TypeLen(index->bin.left->common.type)) >= 2 && n <= 4 && k >= 0 && k < n) {
		expr *sw = (expr *) NewUnopSubNode(SWIZZLE_Z_OP, SUBOP_Z(k, 0, n, GetBase(index->bin.left->common.type)),
										   index->bin.left);

		sw->un.type = index->bin.type;
		index = sw;
	}
	snprintf(key, sizeof(key), "s%d:", scale);
	keyed = IndexKey(index, key);
	if(keyed) {
		for(c = 0; c < 4; c++) {
			if(G.addrKey[c][0] && !strcmp(G.addrKey[c], key)) {
				G.addrStmtMask |= 1u << c;
				G.addrAge[c] = ++G.addrClock;
				return c;
			}
		}
	}
	best = -1;
	for(c = 0; c < 4; c++) {
		if(G.addrStmtMask & (1u << c))
			continue;
		if(best < 0 || (G.addrKey[best][0] && (!G.addrKey[c][0] || G.addrAge[c] < G.addrAge[best])))
			best = c;
	}
	if(best < 0) {
		NotYet("more than four dynamic array indices in one statement");
		return 0;
	}
	c = best;

	memset(&d, 0, sizeof(d));
	d.kind = RK_ADDR;
	d.index = 0;

	/* "V.k" with V a vector: A0.xyzw = V * scale. V.x, V.y, ... (the bone indices of skinning)
	   then share one MUL and one ARL; component k of A0 holds V.k. */
	if(keyed && !G.addrStmtMask && index->common.kind == UNARY_N && index->un.op == SWIZZLE_Z_OP &&
	   SUBOP_GET_S2(index->un.subop) <= 1 && (n = TypeLen(index->un.arg->common.type)) >= 2 && n <= 4) {
		for(k = 0; k < n && keyed; k++) {
			snprintf(keys[k], sizeof(keys[k]), "s%d:(u%d.%d ", scale, SWIZZLE_Z_OP,
					 (index->un.subop & ~(0xff << 16)) | (k << 16));
			keyed = IndexKey(index->un.arg, keys[k]) && KeyAppend(keys[k], ")");
		}
		if(keyed) {
			c = SUBOP_GET_MASK(index->un.subop) & 3;
			d.len = n;
			for(k = 0; k < 4; k++)
				d.comp[k] = (signed char) (k < n ? k : -1);
			vec = IndexCastOf(index->un.arg) ? IndexCastOf(index->un.arg) : index->un.arg;
			a = Gen(vec);
			if(scale > 1) {
				t = NewTemp();
				td = DestTemp(t, n);
				if(!IsIntegralValue(vec, 0)) {
					Emit1("FLR", &td, a, SL_DEST);
					Release(&a);
					a = OpTemp(t, n);
				}
				Emit2("MUL", &td, a, OpConst(&fscale, 1), SL_DEST);
				Release(&a);
				a = OpTemp(t, n);
			}
			Emit1("ARL", &d, a, SL_DEST);
			Release(&a);
			for(k = 0; k < n; k++) {
				strcpy(G.addrKey[k], keys[k]);
				G.addrAge[k] = ++G.addrClock;
			}
			G.addrStmtMask |= 1u << c;
			G.usedAddr = 1;
			return c;
		}
		keyed = 1;
	}

	d.len = 1;
	d.comp[0] = (signed char) c;
	d.comp[1] = d.comp[2] = d.comp[3] = -1;
	if(index->common.kind == UNARY_N && index->un.op == SWIZZLE_Z_OP && SUBOP_GET_S2(index->un.subop) <= 1 &&
	   (vec = IndexCastOf(index->un.arg)) != NULL) {
		a = Gen(vec);				/* "i.y" of "i = int4(v)": v.y, rounded by ARL */
		a = Elem1(a, SUBOP_GET_MASK(index->un.subop) & 3);
		index = vec;
	} else {
		a = Gen(index);
	}
	if(scale > 1 && IsIntegralValue(index, 0)) {
		t = NewTemp();
		td = DestTemp(t, 1);
		Emit2("MUL", &td, Elem1(a, 0), OpConst(&fscale, 1), SL_DEST);
		Release(&a);
		t1 = OpTemp(t, 1);
		Emit1("ARL", &d, t1, SL_DEST);
		Release(&t1);
	} else if(scale > 1) {
		t = NewTemp();
		td = DestTemp(t, 1);
		Emit1("FLR", &td, Elem1(a, 0), SL_DEST);
		Release(&a);
		t1 = OpTemp(t, 1);
		Emit2("MUL", &td, t1, OpConst(&fscale, 1), SL_DEST);
		Emit1("ARL", &d, t1, SL_DEST);
		Release(&t1);
	} else {
		Emit1("ARL", &d, Elem1(a, 0), SL_DEST);
		Release(&a);
	}
	strcpy(G.addrKey[c], keyed ? key : "");
	G.addrAge[c] = ++G.addrClock;
	G.addrStmtMask |= 1u << c;
	G.usedAddr = 1;
	return c;
}

static void AddRelRange(int first, int count)
{
	int i;

	for(i = 0; i < G.nrel; i++) {
		if(G.rel[i].first == first && G.rel[i].count == count)
			return;
	}
	if(G.nrel == G.maxrel) {
		G.maxrel = G.maxrel ? G.maxrel * 2 : 8;
		G.rel = (RelRange *) realloc(G.rel, G.maxrel * sizeof(RelRange));
	}
	G.rel[G.nrel].first = first;
	G.rel[G.nrel].count = count;
	G.nrel++;
}

/* First register of a matrix or array valued expression. */
static int GenLoc(expr *e, Loc *l)
{
	VarInfo *v;
	int idx, n, off;

	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v->subst)
			return GenLoc(v->subst, l);
		l->type = v->type;
		l->rel = l->addrComp = 0;
		if(v->hasHome && (v->homeKind == RK_TEMP || v->homeKind == RK_CONST)) {
			l->kind = v->homeKind;
			l->index = v->homeIndex;
			return 1;
		}
		NotYet("matrix or array in this kind of variable");
		return 0;
	}
	if(e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP) {
		if(!GenLoc(e->bin.left, l))
			return 0;
		n = RegsForType(l->type->arr.eltype);
		if(ConstIndex(e->bin.right, &idx)) {
			l->type = l->type->arr.eltype;
			l->index += idx * n;
			return 1;
		}
		/* c[A0.c + first]: only constant registers can be addressed relative to A0 */
		if(G.fp) {
			SemanticError(CurLoc(), ERROR___RSX_FP_INDEX);	/* as the reference compiler: the hardware has none */
			G.failed = 1;
			return 0;
		}
		if(l->kind != RK_CONST || l->rel || !IsArray(l->type)) {
			NotYet("dynamic indexing of an array that is not uniform");
			return 0;
		}
		AddRelRange(l->index, l->type->arr.numels * n);
		l->addrComp = GenAddress(e->bin.right, n, &off);
		l->rel = 1;
		l->index += off;
		l->type = l->type->arr.eltype;
		return 1;
	}
	if(e->common.kind == UNARY_N && e->un.op == CAST_CM_OP) {
		/* (float3x3) m: the leading rows and columns of m, which keep their registers; a base
		   change is free here */
		if(!GenLoc(e->un.arg, l))
			return 0;
		l->type = e->common.type;
		return 1;
	}
	NotYetOp("matrix valued expression", e->common.kind == BINARY_N ? e->bin.op : VARIABLE_OP);
	return 0;
}

/* Reads "m._m00_m11..." element by element, gathering into a temporary if rows differ. */
static Operand GenSwizMat(expr *e)
{
	Operand o, row;
	Dest d;
	Loc l;
	int n, i, j, r, mask, rows[4], cols[4], t;

	if(!GenLoc(e->un.arg, &l))
		return OpNone();
	mask = SUBOP_GET_MASK16(e->un.subop);
	n = SUBOP_GET_T2(e->un.subop);
	if(n == 0)
		n = 1;
	for(i = 0; i < n; i++) {
		rows[i] = (mask >> (i * 4 + 2)) & 3;
		cols[i] = (mask >> (i * 4)) & 3;
	}
	memset(&o, 0, sizeof(o));
	o.kind = l.kind;
	o.rel = l.rel;
	o.addrComp = l.addrComp;
	o.len = n;
	for(i = 1; i < n && rows[i] == rows[0]; i++)
		;
	if(i == n) {
		o.index = l.index + rows[0];
		for(i = 0; i < 4; i++)
			o.swz[i] = cols[i < n ? i : n - 1];
		return o;
	}
	t = NewTemp();
	for(r = 0; r < 4; r++) {
		d = DestTemp(t, n);
		row = o;
		row.index = l.index + r;
		j = 0;
		for(i = 0; i < n; i++) {
			if(rows[i] == r) {
				row.swz[i] = cols[i];
				j = 1;
			} else {
				d.comp[i] = -1;
			}
		}
		if(j)
			Emit1("MOV", &d, row, SL_DEST);
	}
	return OpTemp(t, n);
}

/* The n values of a constant expression of type base as the reference compiler keeps them: every step
   of half or fixed type rounded to that (not one too large for a half). Only what a variable is given
   or a conversion makes (cut) is also cut to fixed's range: "lerp(-1, 1, x)" multiplies by 2. */
static void RoundConst(int base, float *val, int n, int cut)
{
	int i;

	for(i = 0; i < n; i++)
		if(base == TYPE_BASE_HALF && fabsf(val[i]) < 65520.0f)
			val[i] = round_half(val[i]);
		else if(base == TYPE_BASE_FIXED && (cut || (val[i] >= -2.0f && val[i] < 2.0f)))
			val[i] = round_fixed(val[i]);
}

static int IsBuiltinCall(expr *e, int index, expr **a0, expr **a1);

/*
 * A call of a math builtin on constants (ConstEval): its value, n elements, as the reference
 * compiler folds "normalize(float3(0.56, 0.56, 0.56))". 0 if it is not one, or the value is not
 * a number.
 */
static int ConstEvalBuiltin(expr *e, int n, float *val)
{
	static const int one[] = { RSX_BI_RSQRT, RSX_BI_SQRT, RSX_BI_ABS, RSX_BI_FLOOR, RSX_BI_FRAC, RSX_BI_SATURATE,
							   RSX_BI_EXP2, RSX_BI_LOG2, RSX_BI_SIN, RSX_BI_COS, RSX_BI_NORMALIZE,
							   RSX_BI_SIGN };
	static const int two[] = { RSX_BI_DOT, RSX_BI_MAX, RSX_BI_MIN, RSX_BI_POW };
	expr *x, *y;
	float a[4], b[4], d = 0.0f;
	int na, nb = 0, i, k, op = RSX_BI_NONE;

	for(k = 0; k < (int) (sizeof(one) / sizeof(one[0])) && op == RSX_BI_NONE; k++)
		if(IsBuiltinCall(e, one[k], &x, &y) && x && !y)
			op = one[k];
	for(k = 0; k < (int) (sizeof(two) / sizeof(two[0])) && op == RSX_BI_NONE; k++)
		if(IsBuiltinCall(e, two[k], &x, &y) && x && y)
			op = two[k];
	if(op == RSX_BI_NONE || !IsFloatLikeBase(GetBase(e->common.type)) || (na = ConstEval(x, a)) == 0)
		return 0;
	if(y && (nb = ConstEval(y, b)) == 0)
		return 0;
	if(op == RSX_BI_DOT) {
		if(n != 1 || na != nb)
			return 0;
		for(i = 0; i < na; i++)
			d += a[i] * b[i];
		val[0] = d;
	} else if(op == RSX_BI_NORMALIZE) {
		if(na != n)
			return 0;
		for(i = 0; i < n; i++)
			d += a[i] * a[i];
		if(!(d > 0.0f))
			return 0;
		for(i = 0; i < n; i++)
			val[i] = a[i] / sqrtf(d);
	} else {
		if((na != n && na != 1) || (y && nb != n && nb != 1))
			return 0;
		for(i = 0; i < n; i++) {
			float p = a[na == 1 ? 0 : i], q = y ? b[nb == 1 ? 0 : i] : 0.0f;

			switch(op) {
			case RSX_BI_RSQRT: val[i] = 1.0f / sqrtf(p); break;
			case RSX_BI_SQRT: val[i] = sqrtf(p); break;
			case RSX_BI_ABS: val[i] = fabsf(p); break;
			case RSX_BI_FLOOR: val[i] = floorf(p); break;
			case RSX_BI_FRAC: val[i] = p - floorf(p); break;
			case RSX_BI_SATURATE: val[i] = p < 0.0f ? 0.0f : p > 1.0f ? 1.0f : p; break;
			case RSX_BI_EXP2: val[i] = exp2f(p); break;
			case RSX_BI_LOG2: val[i] = log2f(p); break;
			case RSX_BI_SIN: val[i] = sinf(p); break;
			case RSX_BI_COS: val[i] = cosf(p); break;
			case RSX_BI_SIGN: val[i] = (float) ((p > 0.0f) - (p < 0.0f)); break;
			case RSX_BI_MAX: val[i] = p > q ? p : q; break;
			case RSX_BI_MIN: val[i] = p < q ? p : q; break;
			default: val[i] = powf(p, q); break;
			}
		}
	}
	for(i = 0; i < n; i++)
		if(val[i] != val[i] || val[i] - val[i] != 0.0f)
			return 0;			/* NaN or infinite: left to the hardware */
	RoundConst(GetBase(e->common.type), val, n, 0);
	return n;
}

/* A comparison of any shape: its scalar operator, 0 for others. */
static int CompareKind(int op)
{
	switch(op) {
	case LT_OP: case LT_V_OP: case LT_SV_OP: case LT_VS_OP: return LT_OP;
	case GT_OP: case GT_V_OP: case GT_SV_OP: case GT_VS_OP: return GT_OP;
	case LE_OP: case LE_V_OP: case LE_SV_OP: case LE_VS_OP: return LE_OP;
	case GE_OP: case GE_V_OP: case GE_SV_OP: case GE_VS_OP: return GE_OP;
	case EQ_OP: case EQ_V_OP: case EQ_SV_OP: case EQ_VS_OP: return EQ_OP;
	case NE_OP: case NE_V_OP: case NE_SV_OP: case NE_VS_OP: return NE_OP;
	case BAND_OP: case BAND_V_OP: case BAND_SV_OP: case BAND_VS_OP: return BAND_OP;
	case BOR_OP: case BOR_V_OP: case BOR_SV_OP: case BOR_VS_OP: return BOR_OP;
	default: return 0;
	}
}

/*
 * The value of a boolean e (0 or 1 for each element) if it is made of comparisons of constants
 * (ConstEval), !, &&, ||, constructors, swizzles and conversions, as "(float)(x < 0)" of acos()
 * needs for a constant x; else 0. Returns the length.
 */
static int ConstBools(expr *e, float *val)
{
	VarInfo *v;
	expr *l;
	float a[4], b[4];
	int n, na, nb, i, c, op, mask;

	if(!e)
		return 0;
	n = TypeLen(e->common.type);
	if(n < 1 || n > 4 || GetBase(e->common.type) != TYPE_BASE_BOOLEAN)
		return 0;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		return v->subst && ConstBools(v->subst, val) == n ? n : 0;
	}
	switch(e->common.kind) {
	case CONST_N:
		return ConstValues(e, val);
	case UNARY_N:
		switch(e->un.op) {
		case VECTOR_V_OP:
			na = 0;
			for(l = e->un.arg; l; l = l->bin.right) {
				if(na >= 4 || (nb = ConstBools(l->bin.left, a)) == 0 || na + nb > 4)
					return 0;
				for(i = 0; i < nb; i++)
					val[na++] = a[i];
			}
			return na == n ? n : 0;
		case SWIZZLE_Z_OP:
			mask = SUBOP_GET_MASK(e->un.subop);
			if((na = ConstBools(e->un.arg, a)) == 0)
				return 0;
			for(i = 0; i < n; i++) {
				c = na == 1 ? 0 : (mask >> (2 * i)) & 3;
				if(c >= na)
					return 0;
				val[i] = a[c];
			}
			return n;
		case BNOT_OP: case BNOT_V_OP:
			if(ConstBools(e->un.arg, val) != n)
				return 0;
			for(i = 0; i < n; i++)
				val[i] = val[i] == 0.0f;
			return n;
		case CAST_CS_OP: case CAST_CV_OP:
			if(ConstBools(e->un.arg, val) != n && ConstEval(e->un.arg, val) != n)
				return 0;
			for(i = 0; i < n; i++)
				val[i] = val[i] != 0.0f;
			return n;
		default:
			return 0;
		}
	case BINARY_N:
		if((op = CompareKind(e->bin.op)) == 0)
			return 0;
		if((na = ConstBools(e->bin.left, a)) == 0 && (na = ConstEval(e->bin.left, a)) == 0)
			return 0;
		if((nb = ConstBools(e->bin.right, b)) == 0 && (nb = ConstEval(e->bin.right, b)) == 0)
			return 0;
		if((na != n && na != 1) || (nb != n && nb != 1))
			return 0;
		for(i = 0; i < n; i++) {
			float x = a[na == 1 ? 0 : i], y = b[nb == 1 ? 0 : i];

			switch(op) {
			case LT_OP: val[i] = x < y; break;
			case GT_OP: val[i] = x > y; break;
			case LE_OP: val[i] = x <= y; break;
			case GE_OP: val[i] = x >= y; break;
			case EQ_OP: val[i] = x == y; break;
			case NE_OP: val[i] = x != y; break;
			case BAND_OP: val[i] = x != 0.0f && y != 0.0f; break;
			default: val[i] = x != 0.0f || y != 0.0f; break;
			}
		}
		return n;
	default:
		return 0;
	}
}

/*
 * The value of e if it is made of literals, variables that stand for constant expressions,
 * vector constructors, swizzles, negation, + - * / %, conversions, math builtins and selections
 * by a constant condition (above); else 0. Returns the length.
 */
static int ConstEval(expr *e, float *val)
{
	VarInfo *v;
	expr *l;
	float a[4], b[4];
	int n, na, nb, i, mask, isInt;

	if(!e)
		return 0;
	n = TypeLen(e->common.type);
	if(n < 1 || n > 4 || GetBase(e->common.type) == TYPE_BASE_BOOLEAN)
		return 0;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v->subst)
			return ConstEval(v->subst, val) == n ? n : 0;
		/* a vector all of whose components a constant was written to (see NoteConstComps), as
		   a copy an inlined inout parameter starts with ("b = 0" before "f(b)") */
		if(TypeLen(v->type) == n && n > 1 && (v->kmask & ((1 << n) - 1)) == (1 << n) - 1) {
			for(i = 0; i < n; i++)
				val[i] = v->kval[i];
			return n;
		}
		return 0;
	}
	switch(e->common.kind) {
	case CONST_N:
		return ConstValues(e, val);
	case UNARY_N:
		switch(e->un.op) {
		case VECTOR_V_OP:
			na = 0;
			for(l = e->un.arg; l; l = l->bin.right) {
				if(na >= 4 || (nb = ConstEval(l->bin.left, a)) == 0 || na + nb > 4)
					return 0;
				for(i = 0; i < nb; i++)
					val[na++] = a[i];
			}
			return na == n ? n : 0;
		case SWIZZLE_Z_OP:
			mask = SUBOP_GET_MASK(e->un.subop);
			if((v = PlainRef(e->un.arg)) != NULL && (v = Resolve(v))->kmask && !v->subst &&
			   TypeLen(v->type) > 1) {
				/* components a constant was written to (see NoteConstComps) */
				for(i = 0; i < n && (v->kmask >> ((mask >> (2 * i)) & 3)) & 1; i++)
					val[i] = v->kval[(mask >> (2 * i)) & 3];
				if(i == n)
					return n;
			}
			if((na = ConstEval(e->un.arg, a)) == 0)
				return 0;
			for(i = 0; i < n; i++) {
				int c = (mask >> (2 * i)) & 3;

				if(na == 1)
					c = 0;
				else if(c >= na)
					return 0;
				val[i] = a[c];
			}
			return n;
		case NEG_OP: case NEG_V_OP:
			if(ConstEval(e->un.arg, val) != n)
				return 0;
			for(i = 0; i < n; i++)
				val[i] = -val[i];
			return n;
		case CAST_CS_OP: case CAST_CV_OP:
			isInt = GetBase(e->common.type) == TYPE_BASE_INT;
			if((!isInt && !IsFloatLikeBase(GetBase(e->common.type))) ||
			   (ConstEval(e->un.arg, val) != n && ConstBools(e->un.arg, val) != n))
				return 0;
			/* to int, a division of ints too (TruncateIntDivisions): toward zero */
			for(i = 0; i < n && isInt; i++) {
				if(!(fabsf(val[i]) <= 16777216.0f))
					return 0;
				val[i] = truncf(val[i]) + 0.0f;		/* (no -0) */
			}
			RoundConst(GetBase(e->common.type), val, n, 1);
			return n;
		default:
			return 0;
		}
	case BINARY_N:
		switch(e->bin.op) {
		case ADD_OP: case ADD_V_OP: case ADD_SV_OP: case ADD_VS_OP:
		case SUB_OP: case SUB_V_OP: case SUB_SV_OP: case SUB_VS_OP:
		case MUL_OP: case MUL_V_OP: case MUL_SV_OP: case MUL_VS_OP:
		case DIV_OP: case DIV_V_OP: case DIV_SV_OP: case DIV_VS_OP:
		case MOD_OP: case MOD_V_OP: case MOD_SV_OP: case MOD_VS_OP:
			break;
		case FUN_BUILTIN_OP:
			return ConstEvalBuiltin(e, n, val);
		case ARRAY_INDEX_OP:		/* an element of a const table */
			l = e->bin.left;
			if(l->common.kind != SYMB_N || l->sym.op != VARIABLE_OP || l->sym.symbol->kind != VARIABLE_S ||
			   (l = l->sym.symbol->details.var.consttable) == NULL || ConstEval(e->bin.right, a) != 1 || a[0] < 0.0f)
				return 0;
			for(i = (int) a[0]; l && i > 0; i--)
				l = l->bin.right;
			return l && ConstValues(l->bin.left, val) == n ? n : 0;
		default:
			return 0;
		}
		isInt = !IsFloatLikeBase(GetBase(e->common.type));
		if(isInt && (e->bin.op == DIV_OP || e->bin.op == DIV_V_OP || e->bin.op == DIV_SV_OP || e->bin.op == DIV_VS_OP))
			return 0;				/* (truncated: TruncateIntDivisions) */
		na = ConstEval(e->bin.left, a);
		nb = ConstEval(e->bin.right, b);
		if(na == 0 || nb == 0) {
			/* 0 * x, x * 0, 0 / x: 0 whatever x is, as the reference compiler (which does not
			   keep it for an x that is not a number, or 0 / 0) */
			if(!IsMul(e) && (na == 0 || (e->bin.op != DIV_OP && e->bin.op != DIV_V_OP && e->bin.op != DIV_SV_OP &&
										 e->bin.op != DIV_VS_OP)))
				return 0;
			for(i = 0; i < na + nb; i++)
				if((na ? a : b)[i] != 0.0f)
					return 0;
			if(na + nb == 0)
				return 0;
			for(i = 0; i < n; i++)
				val[i] = 0.0f;
			return n;
		}
		if((na != n && na != 1) || (nb != n && nb != 1))
			return 0;
		for(i = 0; i < n; i++) {
			float x = a[na == 1 ? 0 : i], y = b[nb == 1 ? 0 : i];

			switch(e->bin.op) {
			case ADD_OP: case ADD_V_OP: case ADD_SV_OP: case ADD_VS_OP: val[i] = x + y; break;
			case SUB_OP: case SUB_V_OP: case SUB_SV_OP: case SUB_VS_OP: val[i] = x - y; break;
			case MUL_OP: case MUL_V_OP: case MUL_SV_OP: case MUL_VS_OP: val[i] = x * y; break;
			case MOD_OP: case MOD_V_OP: case MOD_SV_OP: case MOD_VS_OP:	/* the sign of x, as in C */
				if(!isInt || y == 0.0f)
					return 0;
				val[i] = fmodf(x, y) + 0.0f;		/* (no -0) */
				break;
			default:
				if(y == 0.0f)
					return 0;
				val[i] = x / y;
				break;
			}
			/* integers ("size + 1" of "int size = 4"): whole numbers a float holds exactly */
			if(isInt && (x != floorf(x) || y != floorf(y) || !(fabsf(val[i]) <= 16777216.0f)))
				return 0;
		}
		RoundConst(GetBase(e->common.type), val, n, 0);
		return n;
	case TRINARY_N:
		if(e->tri.op != COND_OP && e->tri.op != COND_V_OP && e->tri.op != COND_SV_OP)
			return 0;
		if(((nb = ConstBools(e->tri.arg1, b)) != n && nb != 1) || ConstEval(e->tri.arg2, a) != n ||
		   ConstEval(e->tri.arg3, val) != n)
			return 0;
		for(i = 0; i < n; i++)
			if(b[nb == 1 ? 0 : i] != 0.0f)
				val[i] = a[i];
		return n;
	default:
		return 0;
	}
}

static int IsVectorConstructorConst(expr *e)
{
	expr *l;

	for(l = e->un.arg; l; l = l->bin.right) {
		if(l->bin.left->common.kind != CONST_N)
			return 0;
	}
	return 1;
}

/* A conversion to fixed that StripPrecCast kept: it cuts its operand to the range. */
static int IsFixedCut(expr *e)
{
	return G.fp && e->common.kind == UNARY_N && (e->un.op == CAST_CS_OP || e->un.op == CAST_CV_OP) &&
		   SUBOP_GET_T2(e->un.subop) == TYPE_BASE_FIXED && SUBOP_GET_T1(e->un.subop) != TYPE_BASE_FIXED &&
		   IsFloatLikeBase(SUBOP_GET_T1(e->un.subop));
}

static int CastNeedsCode(expr *e)
{
	int from = SUBOP_GET_T1(e->un.subop), to = SUBOP_GET_T2(e->un.subop);

	if(to == TYPE_BASE_BOOLEAN)
		return from != TYPE_BASE_BOOLEAN;
	if(to == TYPE_BASE_INT || to == TYPE_BASE_CINT)		/* a whole number already: as it is */
		return IsFloatLikeBase(from) && !IsIntegralValue(e->un.arg, 0);
	return IsFixedCut(e);
}

/* Expressions that need instructions and can write their result into a given destination. */
static int IsOpNode(expr *e)
{
	switch(e->common.kind) {
	case UNARY_N:
		switch(e->un.op) {
		case VECTOR_V_OP:
			return !IsVectorConstructorConst(e);
		case CAST_CS_OP: case CAST_CV_OP:
			return CastNeedsCode(e);
		case BNOT_OP: case BNOT_V_OP: case NOT_OP: case NOT_V_OP: case KILL_OP: case CAST_CM_OP:
		case PREDEC_OP: case PREINC_OP: case POSTDEC_OP: case POSTINC_OP:
			return 1;
		default:
			return 0;
		}
	case BINARY_N:
		switch(e->bin.op) {
		case MEMBER_SELECTOR_OP: case ARRAY_INDEX_OP:
			return 0;
		default:
			return 1;
		}
	case TRINARY_N:
		return 1;
	default:
		return 0;
	}
}

static int IsZeroConst(expr *e);
static int IsZeroValue(expr *e);

/* x of "x + 0", "0 + x" and "x - 0", which are computed as x alone: the first iteration of an
   unrolled "acc = 0; acc += ...", also of elements known to hold 0 ("r = 0; r.x += a; r.y += b");
   else NULL. */
static expr *WithoutZero(expr *e)
{
	int n = TypeLen(e->common.type), sub;

	if(!IsAddSub(e, &sub))
		return NULL;
	if((IsZeroConst(e->bin.right) || IsZeroValue(e->bin.right)) && TypeLen(e->bin.left->common.type) == n)
		return e->bin.left;
	if(!sub && (IsZeroConst(e->bin.left) || IsZeroValue(e->bin.left)) && TypeLen(e->bin.right->common.type) == n)
		return e->bin.right;
	return NULL;
}

/* Expressions that write their destination more than once (so it must not be one of their inputs). */
static int WritesDestTwice(expr *e)
{
	expr *x;

	if((x = WithoutZero(e)) != NULL)
		return WritesDestTwice(Unsubst(x));
	if(e->common.kind == UNARY_N && e->un.op == VECTOR_V_OP)
		return IsOpNode(e);
	if(e->common.kind == TRINARY_N)
		return 1;
	if(IsFixedCut(e))				/* its operand computed straight into the destination */
		return WritesDestTwice(Unsubst(e->un.arg));
	return 0;
}

static int ReadsVar(expr *e, VarInfo *v)
{
	VarInfo *r;

	if(!e)
		return 0;
	if((r = PlainRef(e)) != NULL) {
		r = Resolve(r);
		return r == v || (r->subst && ReadsVar(r->subst, v));
	}
	switch(e->common.kind) {
	case UNARY_N:
		return ReadsVar(e->un.arg, v);
	case BINARY_N:
		return ReadsVar(e->bin.left, v) || ReadsVar(e->bin.right, v);
	case TRINARY_N:
		return ReadsVar(e->tri.arg1, v) || ReadsVar(e->tri.arg2, v) || ReadsVar(e->tri.arg3, v);
	default:
		return 0;
	}
}

static Operand GenLeaf(expr *e)
{
	Operand o, a;
	VarInfo *v;
	Loc l;
	float val[4];
	expr *li;
	int i, n, idx, mask;

	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v->subst) {
			SourceLoc *loc = G.loc;
			Operand o;

			if(v->substLoc)
				G.loc = v->substLoc;	/* errors in it where it was written */
			o = Gen(v->subst);
			G.loc = loc;
			return o;
		}
		return OpVar(v);
	}
	switch(e->common.kind) {
	case CONST_N:
		n = ConstValues(e, val);
		if(!n) {
			Internal("constant of unexpected type");
			return OpNone();
		}
		return OpConst(val, n);
	case UNARY_N:
		switch(e->un.op) {
		case SWIZZLE_Z_OP:
			mask = SUBOP_GET_MASK(e->un.subop);
			n = SUBOP_GET_S2(e->un.subop);
			if(n == 0)
				n = 1;
			if((v = PlainRef(e->un.arg)) != NULL && (v = Resolve(v))->kmask && !v->subst &&
			   TypeLen(v->type) > 1) {
				/* only components a constant was written to: that constant */
				for(i = 0; i < n && (v->kmask >> ((mask >> (i * 2)) & 3)) & 1; i++)
					val[i] = v->kval[(mask >> (i * 2)) & 3];
				if(i == n)
					return OpConst(val, n);
			}
			a = Gen(e->un.arg);
			o = a;
			o.len = n;
			for(i = 0; i < 4; i++)
				o.swz[i] = a.swz[a.len == 1 ? 0 : (mask >> ((i < n ? i : n - 1) * 2)) & 3];
			return o;
		case SWIZMAT_Z_OP:
			return GenSwizMat(e);
		case NEG_OP: case NEG_V_OP:
			o = Gen(e->un.arg);
			o.neg = !o.neg;
			return o;
		case POS_OP: case POS_V_OP:
		case CAST_CS_OP: case CAST_CV_OP:
			return Gen(e->un.arg);
		case VECTOR_V_OP:
			n = 0;
			for(li = e->un.arg; li; li = li->bin.right) {
				i = ConstValues(li->bin.left, val + n);
				n += i;
				if(!i || n > 4)
					break;
			}
			if(li || n < 1) {
				Internal("vector constructor");
				return OpNone();
			}
			return OpConst(val, n);
		default:
			break;
		}
		break;
	case BINARY_N:
		if(e->bin.op == ARRAY_INDEX_OP) {
			if(TypeLen(e->bin.left->common.type) > 0) {		/* vector[i] */
				if(!ConstIndex(e->bin.right, &idx)) {
					NotYet("dynamic indexing of a vector component");
					return OpNone();
				}
				a = Gen(e->bin.left);
				o = a;
				o.len = 1;
				o.swz[0] = o.swz[1] = o.swz[2] = o.swz[3] = a.swz[idx & 3];
				return o;
			}
			if(!GenLoc(e, &l))
				return OpNone();
			n = TypeLen(e->common.type);
			if(n == 0) {
				NotYet("array of matrices used as a value");
				return OpNone();
			}
			memset(&o, 0, sizeof(o));
			o.kind = l.kind;
			o.index = l.index;
			o.rel = l.rel;
			o.addrComp = l.addrComp;
			o.len = n;
			for(i = 0; i < 4; i++)
				o.swz[i] = i < n ? i : n - 1;
			return o;
		}
		if(e->bin.op == MEMBER_SELECTOR_OP) {
			NotYet("nested struct members");
			return OpNone();
		}
		break;
	default:
		break;
	}
	Internal("unexpected expression");
	return OpNone();
}

static Operand GenNode(expr *e);
static int IsBuiltinCall(expr *e, int index, expr **a0, expr **a1);

/* The precision a node's value is computed in: that of its type (Cg 2.0 rules, as the reference compiler). */
static int PrecOf(expr *e)
{
	if(!G.fp || !e)
		return 0;
	if(IsTypeBase(e->common.type, TYPE_BASE_HALF))
		return 1;
	if(IsTypeBase(e->common.type, TYPE_BASE_FIXED))
		return 2;
	return 0;
}

/* Is all a fixed value is computed from fixed too (constants: in its range)? Down to the leaves, as one
   instruction may do several nodes. */
static int FixedOperands(expr *e)
{
	float val[MAX_ELEMS];
	Symbol *f;
	expr *x;
	int n, i;

	if(!e)
		return 1;
	if((n = ConstEval(e, val)) > 0) {
		for(i = 0; i < n; i++)
			if(!(val[i] >= -2.0f && val[i] < 2.0f))
				return 0;
		return 1;
	}
	if(PrecOf(e) != 2)
		return 0;
	if(IsFixedCut(e))
		return 1;
	switch(e->common.kind) {
	case SYMB_N:
		x = Unsubst(e);
		return x == e || FixedOperands(x);
	case UNARY_N:
		return FixedOperands(e->un.arg);
	case BINARY_N:
		if(e->bin.op == MEMBER_SELECTOR_OP || e->bin.op == ARRAY_INDEX_OP)
			return 1;
		if(e->bin.op == FUN_BUILTIN_OP) {		/* one instruction */
			f = e->bin.left->sym.symbol;
			return f->details.fun.group == RSX_BUILTIN_GROUP && e->bin.right && e->bin.right->bin.right &&
				   (f->details.fun.index == RSX_BI_MIN || f->details.fun.index == RSX_BI_MAX) &&
				   FixedOperands(e->bin.right->bin.left) && FixedOperands(e->bin.right->bin.right->bin.left);
		}
		return e->bin.op != FUN_CALL_OP && e->bin.op != EXPR_LIST_OP &&
			   FixedOperands(e->bin.left) && FixedOperands(e->bin.right);
	default:
		return 0;
	}
}

static Operand Gen(expr *e)
{
	int prec = G.prec, fixedSrc = G.fixedSrc;
	Operand o;

	G.prec = PrecOf(e);
	G.fixedSrc = G.prec == 2 && FixedOperands(e);
	o = GenNode(e);
	G.prec = prec;
	G.fixedSrc = fixedSrc;
	return o;
}

static int IsMulNode(expr *e);
static expr *ByOne(expr *e, int *sign);

/*
 * Vertex programs: does every element of e hold the same value? A constant with equal elements,
 * a swizzle repeating one element ("v.xxx"), a constructor of one scalar repeated ("float3(f, f,
 * f)", "float3(m)"), and per-element arithmetic of those (an inlined function's broadcast
 * arguments: "2 * (m - t) * (one - t)" with t = float3(field)). Such a value is computed as a
 * scalar and read broadcast (GenNode), as the reference compiler does.
 */
static int UniformValued(expr *e, int depth)
{
	VarInfo *v;
	expr *a0, *a1, *li;
	float val[4];
	int n = TypeLen(e->common.type), i, m;

	if(n <= 1)
		return n == 1;
	if(depth > 24)
		return 0;
	if((v = PlainRef(e)) != NULL) {
		expr *d;

		v = Resolve(v);
		if(v->subst)
			return UniformValued(v->subst, depth + 1);
		/* a local assigned once, all of it */
		if(v->cls != VC_LOCAL || v->defs != 1 || v->alias || v->lastDef < 0 || v->lastDef >= G.nstmts ||
		   !(d = StmtExpr(v->lastDef)) || d->common.kind != BINARY_N ||
		   (d->bin.op != ASSIGN_OP && d->bin.op != ASSIGN_V_OP) || !PlainRef(d->bin.left) ||
		   Resolve(PlainRef(d->bin.left)) != v)
			return 0;
		return UniformValued(d->bin.right, depth + 1);
	}
	switch(e->common.kind) {
	case CONST_N:
		return SameConstElems(e, val);
	case UNARY_N:
		switch(e->un.op) {
		case SWIZZLE_Z_OP:
			m = SUBOP_GET_MASK(e->un.subop);
			for(i = 1; i < n && ((m >> (2 * i)) & 3) == (m & 3); i++)
				;
			return i == n || UniformValued(e->un.arg, depth + 1);
		case VECTOR_V_OP:
			li = e->un.arg;
			if(!li || !li->bin.left || TypeLen(li->bin.left->common.type) != 1)
				return 0;
			if(!li->bin.right)
				return 1;			/* float3(m) */
			for(; li; li = li->bin.right)
				if(!li->bin.left || TypeLen(li->bin.left->common.type) != 1 ||
				   !SameVector(li->bin.left, e->un.arg->bin.left))
					return 0;
			return PlainRef(e->un.arg->bin.left) != NULL;
		case NEG_OP: case NEG_V_OP: case POS_OP: case POS_V_OP: case CAST_CV_OP:
			return UniformValued(e->un.arg, depth + 1);
		default:
			return 0;
		}
	case BINARY_N:
		switch(e->bin.op) {
		case ADD_OP: case ADD_V_OP: case ADD_SV_OP: case ADD_VS_OP:
		case SUB_OP: case SUB_V_OP: case SUB_SV_OP: case SUB_VS_OP:
		case MUL_OP: case MUL_V_OP: case MUL_SV_OP: case MUL_VS_OP:
		case DIV_OP: case DIV_V_OP: case DIV_SV_OP: case DIV_VS_OP:
			return UniformValued(e->bin.left, depth + 1) && UniformValued(e->bin.right, depth + 1);
		case FUN_BUILTIN_OP:
			if(IsBuiltinCall(e, RSX_BI_SATURATE, &a0, &a1) || IsBuiltinCall(e, RSX_BI_ABS, &a0, &a1))
				return UniformValued(a0, depth + 1);
			if(IsBuiltinCall(e, RSX_BI_MIN, &a0, &a1) || IsBuiltinCall(e, RSX_BI_MAX, &a0, &a1))
				return UniformValued(a0, depth + 1) && a1 && UniformValued(a1, depth + 1);
			return 0;
		default:
			return 0;
		}
	default:
		return 0;
	}
}

/* An operand of n elements reading element 0 of o in each. */
static Operand Broadcast(Operand o, int n)
{
	int i;

	for(i = 1; i < 4; i++)
		o.swz[i] = o.swz[0];
	o.len = n;
	return o;
}

static Operand GenNode(expr *e)
{
	int t, n;
	Dest d;

	/* a constructor of one element of its own length ("int4(v)", a free conversion) is that
	   element */
	while(e->common.kind == UNARY_N && e->un.op == VECTOR_V_OP && e->un.arg && !e->un.arg->bin.right &&
		  e->un.arg->bin.left && TypeLen(e->un.arg->bin.left->common.type) == TypeLen(e->common.type))
		e = e->un.arg->bin.left;
	if(!IsOpNode(e))
		return GenLeaf(e);
	{
		expr *a0, *a1;

		int sign;

		if((a0 = ByOne(e, &sign)) != NULL) {
			Operand o = Gen(a0);		/* x * 1, x * -1: x, -x */

			if(sign < 0)
				o.neg = !o.neg;
			return o;
		}
		if(e->common.kind == BINARY_N && IsBuiltinCall(e, RSX_BI_ABS, &a0, &a1)) {
			Operand o = Gen(a0);		/* |x| is a source modifier */

			o.abs = 1;
			o.neg = 0;
			return o;
		}
	}
	{
		float val[4];

		if((n = ConstEval(e, val)) > 0)
			return OpConst(val, n);
	}
	n = TypeLen(e->common.type);
	if(n < 1 || n > 4) {
		NotYetOp("operation on matrices", e->common.kind == BINARY_N ? e->bin.op : VARIABLE_OP);
		return OpNone();
	}
	if(!G.fp && n > 1 && UniformValued(e, 0)) {
		/* every element the same: one element computed, read broadcast */
		if(e->common.kind == UNARY_N && e->un.op == VECTOR_V_OP)
			return Broadcast(Gen(e->un.arg->bin.left), n);
		t = NewTemp();
		d = DestTemp(t, 1);
		GenInto(e, &d);
		return Broadcast(OpTemp(t, 1), n);
	}
	t = NewTemp();
	d = DestTemp(t, n);
	GenInto(e, &d);
	return OpTemp(t, n);
}

static int IsMulNode(expr *e)
{
	return e->common.kind == BINARY_N &&
		   (e->bin.op == MUL_OP || e->bin.op == MUL_V_OP || e->bin.op == MUL_SV_OP ||
		    e->bin.op == MUL_VS_OP);
}

/* Is e, looking through substituted variables, a constant of zeros? */
static int IsZeroConst(expr *e)
{
	VarInfo *v;
	float val[4];
	int i, n;

	while(e && (v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(!v->subst)
			return 0;
		e = v->subst;
	}
	if(!e || e->common.kind != CONST_N || (n = ConstValues(e, val)) < 1)
		return 0;
	for(i = 0; i < n; i++) {
		if(val[i] != 0.0f)
			return 0;
	}
	return 1;
}

static int ConstScalar(expr *e, float *val);

/* pow(x, 2) : x (a square that can be part of a MAD); else NULL. */
static expr *Squared(expr *e)
{
	expr *a0, *a1;
	float fval;

	if(e->common.kind == BINARY_N && IsBuiltinCall(e, RSX_BI_POW, &a0, &a1) && a0 && a1 &&
	   ConstScalar(a1, &fval) && fval == 2.0f && TypeLen(a0->common.type) == TypeLen(e->common.type))
		return a0;
	return NULL;
}

/* The factors of a product through regenerated values: constant scalars (and vectors of one
   value) multiplied into *k, the others in f (at most 4). 0 if there are more. */
static int MulFactors(expr *e, float *k, expr **f, int *n, int nested)
{
	float v[4];

	e = Unsubst(e);
	if(IsMulNode(e) && !(nested && CutsFixed(e)))
		return MulFactors(e->bin.left, k, f, n, 1) && MulFactors(e->bin.right, k, f, n, 1);
	if(SameConstElems(e, v)) {
		*k *= v[0];
		return 1;
	}
	if(*n >= 4)
		return 0;
	f[(*n)++] = e;
	return 1;
}

/* e with an output scale: computed into a temporary by its last instruction ("MAX_M4"). */
static Operand GenWithScale(expr *e, int code)
{
	Dest td;
	int t = NewTemp(), n = TypeLen(e->common.type);

	td = DestTemp(t, n);
	td.scale = code;
	GenInto(e, &td);
	return OpTemp(t, n);
}

/*
 * "z + 0.5 * ((a * b) * 8)": the constants together are 4, put on the instruction that computes
 * a or b ("MAX_M4"), and one MAD remains. Fragment programs.
 */
static int ProductReadsInput(expr *e);
static int GenOneMinusMul(expr *e, Dest *d);
static int GenScaledMad(expr *m, expr *z, Dest *d, int isSub, int mulFirst)
{
	expr *f[4];
	float k = 1.0f, kv[4];
	int n = 0, code, i;
	Operand a, b, c;

	if(!G.fp || !MulFactors(m, &k, f, &n, 0) || n != 2 || k == 1.0f ||
	   TypeLen(f[0]->common.type) != TypeLen(f[1]->common.type))
		return 0;
	if(!(code = ScaleCode(k))) {
		/* too large for one ("sign(v) * max(0, |v| - 0.01) * 16"): split over both factors,
		   "ADDR_M2 ...; MAXR_M8 ...", as the reference compiler does */
		float k1;
		int c1;

		for(i = 0; i < 2; i++)
			if(!(IsOpNode(f[i]) && SatFoldable(f[i]) && !ConstEval(f[i], kv)))
				return 0;
		if(!SplitScale2(k, &k1))
			return 0;
		c1 = ScaleCode(k1);
		code = ScaleCode(k / k1);
		if(!mulFirst)
			c = Gen(z);
		a = GenWithScale(f[0], c1);
		b = GenWithScale(f[1], code);
		if(mulFirst)
			c = Gen(z);
		if(isSub) {
			if(mulFirst)
				c.neg = !c.neg;
			else
				a.neg = !a.neg;
		}
		Emit3("MAD", d, a, b, c);
		Release(&a);
		Release(&b);
		Release(&c);
		return 1;
	}
	for(i = 0; i < 2 && !(IsOpNode(f[i]) && SatFoldable(f[i]) && !ConstEval(f[i], kv)); i++)
		;
	if(i == 2)
		return 0;
	if(!mulFirst)
		c = Gen(z);
	a = GenWithScale(f[i], code);
	b = Gen(f[1 - i]);
	if(mulFirst)
		c = Gen(z);
	if(isSub) {
		if(mulFirst)
			c.neg = !c.neg;
		else
			a.neg = !a.neg;
	}
	Emit3("MAD", d, a, b, c);
	Release(&a);
	Release(&b);
	Release(&c);
	return 1;
}

static int SameRegister(const Operand *a, const Operand *b);

/* A scalar element "k * s" or "-s" of a constructor: s, a value read from a register, with its
   constant in *k; NULL otherwise. */
static expr *ScaledElem(expr *e, float *k)
{
	expr *f[4];
	float cv[4];
	int n = 0;

	e = Unsubst(e);
	while(e->common.kind == UNARY_N && (e->un.op == NEG_OP || e->un.op == NEG_V_OP)) {
		*k = -*k;
		e = Unsubst(e->un.arg);
	}
	if(!MulFactors(e, k, f, &n, 0) || n != 1 || TypeLen(f[0]->common.type) != 1 || IsOpNode(f[0]) ||
	   ConstEval(f[0], cv))
		return NULL;
	return f[0];
}

/*
 * "z + float2(-3 * a, b)" with a and b in one register: MAD z, R.xy, {-3, 1} (or ADD R.xy when
 * every constant is 1, ADD -R.xy when every one is -1), no vector built. isSub: 1 "ctor - z", -1 "z - ctor".
 */
static int GenScaledCtorAdd(expr *ctor, expr *z, Dest *d, int isSub)
{
	expr *x = Unsubst(ctor), *l, *el[4];
	Operand o[4], a, c;
	float k[4];
	int n = 0, i, ones = 1, negOnes = 1;

	if(x->common.kind != UNARY_N || x->un.op != VECTOR_V_OP || TypeLen(z->common.type) != TypeLen(x->common.type))
		return 0;
	for(l = x->un.arg; l; l = l->bin.right) {
		if(n == 4 || TypeLen(l->bin.left->common.type) != 1)
			return 0;
		k[n] = isSub < 0 ? -1.0f : 1.0f;
		if(!(el[n] = ScaledElem(l->bin.left, &k[n])))
			return 0;
		ones &= k[n] == 1.0f;
		negOnes &= k[n] == -1.0f;
		n++;
	}
	for(i = 0; i < n; i++) {
		o[i] = Gen(el[i]);
		if(o[i].owned || o[i].kind == RK_NONE || o[i].neg || o[i].abs || !SameRegister(&o[0], &o[i]))
			break;
	}
	if(i < n) {
		for(; i >= 0; i--) {
			if(i < n)
				Release(&o[i]);
		}
		return 0;
	}
	a = o[0];
	a.len = n;
	for(i = 0; i < n; i++)
		a.swz[i] = o[i].swz[0];
	c = Gen(z);
	if(isSub > 0)
		c.neg = !c.neg;
	if(negOnes)
		a.neg = 1;		/* "m - float3(f, f, f)": ADD m, -f */
	if(ones || negOnes)
		Emit2("ADD", d, c, a, SL_DEST);
	else
		Emit3("MAD", d, a, OpConst(k, n), c);
	Release(&c);
	return 1;
}

static int IsDivNode(expr *e);
static Operand Smear(Operand b);

/* Has product m a factor rsqrt(dot(..)) (a normalize: DIVSQ)? */
static int RsqrtDotFactor(expr *m)
{
	expr *x, *y, *a, *b;
	int k;

	for(k = 0; k < 2; k++) {
		x = Unsubst(k ? m->bin.right : m->bin.left);
		if(x->common.kind == BINARY_N && IsBuiltinCall(x, RSX_BI_RSQRT, &a, &y) && a &&
		   (a = Unsubst(a))->common.kind == BINARY_N && IsBuiltinCall(a, RSX_BI_DOT, &b, &y))
			return 1;
	}
	return 0;
}

static Operand GenSparseOperand(expr *e, int skip);

/* An operand of an instruction computing element by element into d: a four-element constructor
   without the elements d does not write ("a * b + float4(k.xyz, 0)" into .xyz: c[k] itself, as the
   reference compiler, not a copy with its w). */
static Operand GenElemwiseOperand(expr *e, const Dest *d)
{
	int skip = 0, i;

	if(!G.fp || d->len != 4 || TypeLen(e->common.type) != 4)
		return Gen(e);
	for(i = 0; i < 4; i++)
		if(d->comp[i] < 0)
			skip |= 1 << i;
	return skip && skip != 15 ? GenSparseOperand(e, skip) : Gen(e);
}

static int IsMergedMul(expr *m, expr *e);

static void GenAddSub(expr *e, Dest *d, int isSub)
{
	Operand a, b, c;
	expr *l = e->bin.left, *r = e->bin.right, *x;
	int n = TypeLen(e->common.type);

	if((x = WithoutZero(e)) != NULL) {
		GenInto(x, d);
		return;
	}
	if(isSub && (IsZeroConst(l) || IsZeroValue(l)) && TypeLen(r->common.type) == n) {
		a = Gen(r);		/* 0 - x: -x ("r = 0; r.x -= a") */
		a.neg = !a.neg;
		Emit1("MOV", d, a, SL_DEST);
		Release(&a);
		return;
	}
	if((x = Squared(r)) != NULL || (!isSub && (x = Squared(l)) != NULL)) {
		c = Gen(x == Squared(r) ? l : r);		/* z +- pow(x, 2): MAD +-x, x, z */
		a = Gen(x);
		b = a;
		if(isSub)
			a.neg = !a.neg;
		Emit3("MAD", d, a, b, c);
		Release(&a);
		Release(&c);
		return;
	}
	{
		float kv[4];
		int k, i;
		expr *q, *z;

		/* z + x / k: MAD x, 1/k, z */
		for(k = 0; k < 2; k++) {
			q = k ? r : l;
			z = k ? l : r;
			if(!IsDivNode(q) || TypeLen(q->common.type) != n || TypeLen(q->bin.left->common.type) != n ||
			   ConstEval(q->bin.right, kv) != 1 || kv[0] == 0.0f ||
			   ConstEval(q->bin.left, kv + 1) || (PrecOf(e) == 2 && fabsf(kv[0]) <= 0.5f))	/* (X would cut 1/k) */
				continue;
			kv[0] = 1.0f / kv[0];
			c = Gen(z);
			a = Gen(q->bin.left);
			b = OpConst(kv, 1);
			if(isSub) {
				if(k)
					a.neg = !a.neg;
				else
					c.neg = !c.neg;
			}
			Emit3("MAD", d, a, b, c);
			Release(&a);
			Release(&c);
			return;
		}
		/* vertex programs, z + x / y with y a scalar: RCP r, y; MAD x, r, z (RSQ r for
		   sqrt(y)), as the reference compiler ("p / scale + offset"), not RCP, MUL and ADD */
		for(k = 0; !G.fp && k < 2; k++) {
			expr *y, *y2, *sq = NULL;
			Operand rb, rr;
			Dest td;
			int t;

			q = k ? r : l;
			z = k ? l : r;
			if(!IsDivNode(q) && PlainRef(q) && Resolve(PlainRef(q))->sunk && IsDivNode(Unsubst(q)))
				q = Unsubst(q);
			if(!IsDivNode(q) || TypeLen(q->common.type) != n || TypeLen(q->bin.left->common.type) != n ||
			   TypeLen(q->bin.right->common.type) != 1 || ConstEval(q->bin.right, kv) ||
			   ConstEval(q->bin.left, kv))
				continue;
			if(IsBuiltinCall(Unsubst(q->bin.right), RSX_BI_SQRT, &y, &y2))
				sq = y;
			c = Gen(z);
			a = Gen(q->bin.left);
			rb = Gen(sq ? sq : q->bin.right);
			t = NewTemp();
			td = DestTemp(t, 1);
			Emit1(sq ? "RSQ" : "RCP", &td, Elem1(rb, 0), SL_SCALAR);
			Release(&rb);
			rr = OpTemp(t, 1);
			if(isSub) {
				if(k)
					a.neg = !a.neg;
				else
					c.neg = !c.neg;
			}
			Emit3("MAD", d, a, Smear(rr), c);
			Release(&a);
			Release(&rr);
			Release(&c);
			return;
		}
		/* z + (1 - a) * b: t = MAD -a, b, b; ADD z, t (no constant) */
		for(k = 0; G.fp && !isSub && k < 2; k++) {
			expr *m = Unsubst(k ? r : l), *one, *f;

			z = k ? l : r;
			if(!IsMergedMul(m, e) || TypeLen(m->common.type) != n)
				continue;
			for(i = 0; i < 2; i++) {
				one = Unsubst(i ? m->bin.right : m->bin.left);
				f = i ? m->bin.left : m->bin.right;
				if(!CutsFixed(one) && one->common.kind == BINARY_N && (one->bin.op == SUB_OP || one->bin.op == SUB_V_OP ||
					one->bin.op == SUB_SV_OP) && TypeLen(one->bin.right->common.type) == n &&
				   (TypeLen(f->common.type) == n || TypeLen(f->common.type) == 1) &&
				   ConstEval(one->bin.left, kv) >= 1 && kv[0] == 1.0f &&
				   (ConstEval(one->bin.left, kv) == 1 || (kv[1] == 1.0f && (n < 3 || kv[2] == 1.0f) && (n < 4 || kv[3] == 1.0f))))
					break;
			}
			if(i == 2)
				continue;
			{
				Dest td;
				Operand t1;
				int t = NewTemp();

				c = Gen(z);
				a = Gen(one->bin.right);
				b = Gen(f);
				if(TypeLen(f->common.type) == 1)
					b = Smear(b);
				a.neg = !a.neg;
				td = DestTemp(t, n);
				Emit3("MAD", &td, a, b, b);
				Release(&a);
				Release(&b);
				t1 = OpTemp(t, n);
				Emit2("ADD", d, c, t1, SL_DEST);
				Release(&c);
				Release(&t1);
				return;
			}
		}
	}
	if(GenScaledCtorAdd(l, r, d, isSub) || GenScaledCtorAdd(r, l, d, isSub ? -1 : 0))
		return;
	/* a product through a variable read only here that stands for it ("floor(x + 0.5)" of
	   round(v * 255), x computed where it is read): a MAD too. Not a normalize, a DIVSQ
	   (GenDivSq). */
	if(!IsMergedMul(l, e) && !IsMergedMul(r, e) && PlainRef(l) && Resolve(PlainRef(l))->sunk && IsMulNode(Unsubst(l)) &&
	   !RsqrtDotFactor(Unsubst(l)) && TypeLen(Unsubst(l)->common.type) == TypeLen(l->common.type))
		l = Unsubst(l);
	else if(!IsMergedMul(l, e) && !IsMergedMul(r, e) && PlainRef(r) && Resolve(PlainRef(r))->sunk && IsMulNode(Unsubst(r)) &&
			!RsqrtDotFactor(Unsubst(r)) && TypeLen(Unsubst(r)->common.type) == TypeLen(r->common.type))
		r = Unsubst(r);
	if((IsMergedMul(l, e) && TypeLen(l->common.type) == n && GenScaledMad(l, r, d, isSub, 1)) ||
	   (IsMergedMul(r, e) && TypeLen(r->common.type) == n && GenScaledMad(r, l, d, isSub, 0)))
		return;
	/* a sum of two products written to an output: the MAD takes the one reading an input, as
	   the reference compiler has it ("albedo.rgb * diffuse + materialSpecular.rgb * specular":
	   "MULR R4.xyz, R4, R3; MADR R0.xyz, f[COL1], R0, R4"). The last instruction then reads
	   its input through SCT half 1 and a result of SCT, where the other way it reads the MUL's
	   result from SCB of the pass before, which the hardware hands over through SCT: a pass
	   more for the output */
	if(G.fp && !isSub && d->kind == RK_OUTPUT && IsMergedMul(l, e) && IsMergedMul(r, e) &&
	   !ProductReadsInput(l) && ProductReadsInput(r)) {
		expr *x = l;

		l = r;
		r = x;
	}
	if(IsMergedMul(l, e)) {								/* x*y + z, x*y - z */
		a = Gen(l->bin.left);
		b = Gen(l->bin.right);
		c = GenElemwiseOperand(r, d);
		if(isSub)
			c.neg = !c.neg;
		Emit3("MAD", d, a, b, c);
	} else if(IsMergedMul(r, e)) {						/* z + x*y, z - x*y */
		c = GenElemwiseOperand(l, d);
		a = Gen(r->bin.left);
		b = Gen(r->bin.right);
		if(isSub)
			a.neg = !a.neg;
		Emit3("MAD", d, a, b, c);
	} else {
		a = GenElemwiseOperand(l, d);
		b = GenElemwiseOperand(r, d);
		if(isSub)
			b.neg = !b.neg;
		Emit2("ADD", d, a, b, SL_DEST);
		Release(&a);
		Release(&b);
		return;
	}
	Release(&a);
	Release(&b);
	Release(&c);
}

/* A scalar operand read with the same component in every position (the scalar operand of DIV). */
static Operand Smear(Operand b)
{
	b.len = 4;
	b.swz[1] = b.swz[2] = b.swz[3] = b.swz[0];
	return b;
}

/* e, or the expression a variable that uses regenerate (subst) stands for. */
static expr *Unsubst(expr *e)
{
	VarInfo *v = PlainRef(e);

	if(v && (v = Resolve(v))->subst)
		return Unsubst(v->subst);
	return e;
}

/* Is e a call of the builtin with that index? Sets its first two arguments. */
static int IsBuiltinCall(expr *e, int index, expr **a0, expr **a1)
{
	Symbol *f;

	e = Unsubst(e);
	if(e->common.kind != BINARY_N || e->bin.op != FUN_BUILTIN_OP)
		return 0;
	f = e->bin.left->sym.symbol;
	if(f->details.fun.group != RSX_BUILTIN_GROUP || f->details.fun.index != index || !e->bin.right)
		return 0;
	*a0 = e->bin.right->bin.left;
	*a1 = e->bin.right->bin.right ? e->bin.right->bin.right->bin.left : NULL;
	return 1;
}

/*
 * "v * rsqrt(dot(u, u))" (normalize) as DIVSQ v, dot(u, u): v / sqrt(dot). Fragment programs,
 * text and binary output alike. Normalizing an input, both the dot product and the division read
 * it without perspective correction (g[]), as the reference compiler does: that value is the
 * input times one positive factor per fragment, which the normalization cancels, and an
 * instruction may read it in two sources, so it needs no copy ("DP3R R0.x, g[TEX0], g[TEX0];
 * DIVSQR R0.xyz, g[TEX0], R0.x").
 */
/* The input variable e reads (through swizzles and the variables uses regenerate), or NULL. */
static VarInfo *InputRoot(expr *e)
{
	VarInfo *v;
	int depth;

	for(depth = 0; e && depth < 8; depth++) {
		e = Unsubst(e);
		if(e->common.kind == UNARY_N && e->un.op == SWIZZLE_Z_OP) {
			e = e->un.arg;
			continue;
		}
		v = PlainRef(e);
		return v && (v = Resolve(v))->cls == VC_INPUT ? v : NULL;
	}
	return NULL;
}

/* Is one factor of the product e an input read as it is ("materialSpecular.rgb * specular")? */
static int ProductReadsInput(expr *e)
{
	e = Unsubst(e);
	return InputRoot(e->bin.left) || InputRoot(e->bin.right);
}

/* Does e have a dot product of x with itself other than in rsqrt(dot) (normalize)? */
static int DotOfInputIn(expr *e, VarInfo *x, int inRsqrt, int depth)
{
	expr *a0, *a1;
	VarInfo *v;

	if(!e || depth > 64)
		return depth > 64;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		return v->subst ? DotOfInputIn(v->subst, x, inRsqrt, depth + 1) : 0;
	}
	if(e->common.kind == BINARY_N && IsBuiltinCall(e, RSX_BI_DOT, &a0, &a1) && !inRsqrt && a1 &&
	   InputRoot(a0) == x && InputRoot(a1) == x)
		return 1;
	if(e->common.kind == BINARY_N && IsBuiltinCall(e, RSX_BI_RSQRT, &a0, &a1)) {
		inRsqrt = 1;
		return DotOfInputIn(a0, x, 1, depth + 1);
	}
	switch(e->common.kind) {
	case UNARY_N:
		return DotOfInputIn(e->un.arg, x, 0, depth + 1);
	case BINARY_N:
		return DotOfInputIn(e->bin.left, x, 0, depth + 1) || DotOfInputIn(e->bin.right, x, 0, depth + 1);
	case TRINARY_N:
		return DotOfInputIn(e->tri.arg1, x, 0, depth + 1) || DotOfInputIn(e->tri.arg2, x, 0, depth + 1) ||
			   DotOfInputIn(e->tri.arg3, x, 0, depth + 1);
	default:
		return 0;
	}
}

/* Is a dot product of input x with itself used for its value somewhere? Its instruction then
   computes the one normalize needs too (FpSameInsn), unless normalize reads x as g[]. */
static int DotOfInputUsed(VarInfo *x)
{
	int s;

	for(s = 0; s < G.nstmts; s++) {
		if(!G.removed[s] && DotOfInputIn(StmtExpr(s), x, 0, 0))
			return 1;
	}
	return 0;
}

static int GenDivSq(expr *e, Dest *d)
{
	expr *r, *dt, *u0, *u1, *x, *v;
	VarInfo *p0, *p1;
	Operand a, b;
	int k;

	if(!G.fp)
		return 0;
	for(k = 0; k < 2; k++) {
		r = k ? e->bin.left : e->bin.right;
		v = k ? e->bin.right : e->bin.left;
		if(TypeLen(r->common.type) != 1 || !IsBuiltinCall(r, RSX_BI_RSQRT, &dt, &x) ||
		   !IsBuiltinCall(dt, RSX_BI_DOT, &u0, &u1) || !u1)
			continue;
		p0 = PlainRef(u0);
		p1 = PlainRef(u1);
		if(!(p0 && p1 && Resolve(p0) == Resolve(p1)) && u0 != u1)
			continue;				/* the square root must be of a sum of squares */
		a = Gen(v);
		/* (not a colour: DIVSQ reading g[COL0] takes SCT in two passes, the colour's in the first;
		   one copy, read by the dot product and the divide, as the reference compiler has it) */
		if(a.kind == RK_INPUT && !a.rel && TypeLen(u0->common.type) >= 2 && TypeLen(u0->common.type) <= 4 &&
		   !(a.index >= REG_FPIN_COL0 && a.index <= REG_FPIN_FOGC) &&
		   InputRoot(u0) && !DotOfInputUsed(InputRoot(u0))) {
			Operand c0 = Gen(u0), c1 = Gen(u1);
			Dest td;
			int t;

			if(c0.kind == RK_INPUT && c1.kind == RK_INPUT && c0.index == a.index && c1.index == a.index) {
				static const char *dp[] = { "DP2", "DP3", "DP4" };

				c0.noPersp = c1.noPersp = a.noPersp = 1;
				t = NewTemp();
				td = DestTemp(t, 1);
				Emit2(dp[TypeLen(u0->common.type) - 2], &td, c0, c1, SL_NATURAL);
				b = OpTemp(t, 1);
				Emit2("DIVSQ", d, a, Smear(b), SL_DEST);
				Release(&a);
				Release(&b);
				return 1;
			}
			Release(&c0);
			Release(&c1);
		}
		b = Gen(Unsubst(dt));
		Emit2("DIVSQ", d, a, Smear(b), SL_DEST);
		Release(&a);
		Release(&b);
		return 1;
	}
	return 0;
}

static int SatFoldable(expr *e);

/* The output scale that multiplies by k, or 0. */
static int ScaleCode(float k)
{
	if(k == 2.0f) return 1;
	if(k == 4.0f) return 2;
	if(k == 8.0f) return 3;
	if(k == 0.5f) return 5;
	if(k == 0.25f) return 6;
	if(k == 0.125f) return 7;
	return 0;
}

/*
 * Fragment programs: "(1 - a) * b" as one MAD, b - a * b ("MADR R1.xy, -|R2.yx|, R0.zw, R0.zw",
 * as the reference compiler has the octahedral normal encoding's (1 - abs(p.yx)) * s), not
 * an ADD and a MUL after it: one instruction less on the way, and on SCB as well as SCT.
 */
static int GenOneMinusMul(expr *e, Dest *d)
{
	int n = TypeLen(e->common.type), i;
	float kv[MAX_ELEMS], kf[MAX_ELEMS];
	expr *one = NULL, *f = NULL;
	Operand a, b;

	if(!G.fp)
		return 0;
	for(i = 0; i < 2; i++) {
		one = Unsubst(i ? e->bin.right : e->bin.left);
		f = i ? e->bin.left : e->bin.right;
		if(!CutsFixed(one) && one->common.kind == BINARY_N && (one->bin.op == SUB_OP || one->bin.op == SUB_V_OP ||
			one->bin.op == SUB_SV_OP) && TypeLen(one->bin.right->common.type) == n &&
		   (TypeLen(f->common.type) == n || TypeLen(f->common.type) == 1) &&
		   ConstEval(one->bin.left, kv) >= 1 && kv[0] == 1.0f &&
		   (ConstEval(one->bin.left, kv) == 1 || (kv[1] == 1.0f && (n < 3 || kv[2] == 1.0f) && (n < 4 || kv[3] == 1.0f))) &&
		   ConstEval(f, kf) <= 0)
			break;
	}
	if(i == 2)
		return 0;
	a = Gen(one->bin.right);
	b = Gen(f);
	if(TypeLen(f->common.type) == 1)
		b = Smear(b);
	a.neg = !a.neg;
	Emit3("MAD", d, a, b, b);
	Release(&a);
	Release(&b);
	return 1;
}

/* For "x * 1", "1 * x", "x / 1" (sign 1) or the same with -1 (sign -1): x; else NULL. The 1
   may be a component known to hold it. */
static expr *ByOne(expr *e, int *sign)
{
	float v[4];
	int i, k, n, isDiv = e->bin.op == DIV_OP || e->bin.op == DIV_V_OP || e->bin.op == DIV_SV_OP ||
					   e->bin.op == DIV_VS_OP;

	if(e->common.kind != BINARY_N || !(isDiv || IsMulNode(e)))
		return NULL;
	for(i = 0; i < (isDiv ? 1 : 2); i++) {
		expr *x = i ? e->bin.right : e->bin.left, *one = i ? e->bin.left : e->bin.right;

		if(TypeLen(x->common.type) != TypeLen(e->common.type) || (n = ConstEval(one, v)) < 1 ||
		   (v[0] != 1.0f && v[0] != -1.0f))
			continue;
		for(k = 1; k < n && v[k] == v[0]; k++)
			;
		if(k < n)
			continue;
		*sign = v[0] > 0.0f ? 1 : -1;
		return x;
	}
	return NULL;
}

static int GenByOne(expr *e, Dest *d)
{
	expr *x;
	Operand o;
	int sign;

	if(!(x = ByOne(e, &sign)))
		return 0;
	if(sign > 0) {
		GenInto(x, d);
		return 1;
	}
	o = Gen(x);					/* -x: a source modifier */
	o.neg = !o.neg;
	Emit1("MOV", d, o, SL_DEST);
	Release(&o);
	return 1;
}

/*
 * "x * 4", "4 * x", "x / 2" with x computed by one instruction: that instruction with an output
 * scale ("MAD_M4"). Fragment programs. Also saturated: the scale applies before the clamp
 * ("saturate(dot(a, b) * 2)": DP3_M2_SAT, as the reference compiler writes it).
 */
static int GenScaled(expr *e, Dest *d)
{
	expr *x, *k;
	Dest sd;
	float v[4];
	int i, code, isDiv = e->bin.op == DIV_OP || e->bin.op == DIV_V_OP || e->bin.op == DIV_SV_OP ||
					   e->bin.op == DIV_VS_OP;

	if(!G.fp || d->scale)
		return 0;
	for(i = 0; i < (isDiv ? 1 : 2); i++) {
		x = i ? e->bin.right : e->bin.left;
		k = i ? e->bin.left : e->bin.right;
		if(TypeLen(x->common.type) != TypeLen(e->common.type) || ConstEval(k, v) != 1 || v[0] == 0.0f)
			continue;
		code = ScaleCode(isDiv ? 1.0f / v[0] : v[0]);
		x = Unsubst(x);			/* "0.25 * reflect(i, n)": the inlined result */
		if(!code || ConstEval(x, v))
			continue;
		sd = *d;
		sd.scale = code;
		if(!IsOpNode(x)) {		/* "0.5 * v": MOV_D2, no constant */
			Operand o = Gen(x);

			Emit1("MOV", &sd, o, SL_DEST);
			Release(&o);
			return 1;
		}
		if(!SatFoldable(x))
			continue;
		GenInto(x, &sd);
		return 1;
	}
	return 0;
}

static int IsDivNode(expr *e)
{
	return e->common.kind == BINARY_N && (e->bin.op == DIV_OP || e->bin.op == DIV_V_OP ||
										  e->bin.op == DIV_SV_OP || e->bin.op == DIV_VS_OP);
}

/* "x * (1 / y)" with y a scalar: DIV x, y (fragment programs). */
static int GenMulRcp(expr *e, Dest *d)
{
	expr *r, *x;
	Operand a, b;
	float one[4];
	int k, n;

	if(!G.fp)
		return 0;
	for(k = 0; k < 2; k++) {
		r = Unsubst(k ? e->bin.left : e->bin.right);
		x = k ? e->bin.right : e->bin.left;
		if(!IsDivNode(r) || TypeLen(r->bin.right->common.type) != 1 ||
		   (n = ConstEval(r->bin.left, one)) < 1 || one[0] != 1.0f || TypeLen(r->common.type) != 1)
			continue;
		a = Gen(x);
		b = Gen(r->bin.right);
		Emit2("DIV", d, a, Smear(b), SL_DEST);
		Release(&a);
		Release(&b);
		return 1;
	}
	return 0;
}

static void GenDiv(expr *e, Dest *d)
{
	Operand a, b, rcp;
	Dest td;
	float val[4];
	int i, n, t, prec = G.prec, ones = 0, direct;

	if(!G.fp && TypeLen(e->bin.right->common.type) == 1) {
		expr *y, *y2;

		if(IsBuiltinCall(Unsubst(e->bin.right), RSX_BI_SQRT, &y, &y2)) {
			/* x / sqrt(y): x * RSQ(y), as the reference compiler ("0.5 / length(f)"), not the
			   square root (RSQ, RCP) and its reciprocal; 1 / sqrt(y) the RSQ alone */
			Operand r;

			for(i = 0, n = ConstEval(e->bin.left, val); i < n && val[i] == 1.0f; i++)
				;
			b = Gen(y);
			if(n >= 1 && i == n) {
				Emit1("RSQ", d, Elem1(b, 0), SL_SCALAR);
				Release(&b);
				return;
			}
			a = Gen(e->bin.left);
			t = NewTemp();
			td = DestTemp(t, 1);
			Emit1("RSQ", &td, Elem1(b, 0), SL_SCALAR);
			Release(&b);
			r = OpTemp(t, 1);
			Emit2("MUL", d, a, Smear(r), SL_DEST);
			Release(&a);
			Release(&r);
			return;
		}
	}
	if((n = ConstEval(e->bin.left, val)) >= 1 && TypeLen(e->bin.right->common.type) == 1) {
		for(i = 0; i < n && val[i] == 1.0f; i++)
			;
		if(i == n) {			/* 1 / y: RCP, no constant */
			b = Gen(e->bin.right);
			Emit1("RCP", d, Elem1(b, 0), SL_SCALAR);
			Release(&b);
			return;
		}
		for(i = 0; i < n && val[i] == -1.0f; i++)
			;
		if(i == n && !G.fp) {	/* -1 / y: RCP of -y */
			b = Gen(e->bin.right);
			a = Elem1(b, 0);
			a.neg = !a.neg;
			Emit1("RCP", d, a, SL_SCALAR);
			Release(&b);
			return;
		}
	}
	if(G.fp && TypeLen(e->bin.right->common.type) == 1) {
		expr *y, *y2;

		if(IsBuiltinCall(Unsubst(e->bin.right), RSX_BI_SQRT, &y, &y2)) {
			/* x / sqrt(y): DIVSQ x, y, one instruction (DIVSQ divides by the square root of |y|,
			   as sqrt reads |y|), not the square root ("DIVSQ s, |y|, y") and a DIV by it; the
			   reference compiler has RSQ and MUL */
			a = Gen(e->bin.left);
			b = Gen(y);
			Emit2("DIVSQ", d, a, Smear(Elem1(b, 0)), SL_DEST);
			Release(&a);
			Release(&b);
			return;
		}
	}
	a = Gen(e->bin.left);
	if((e->bin.right->common.kind == CONST_N && (n = ConstValues(e->bin.right, val)) > 0) ||
	   ((n = ConstEval(e->bin.right, val)) > 0 && n == TypeLen(e->bin.right->common.type))) {
		/* by a constant, a variable holding one too ("c / conv256"): times its reciprocal */
		for(i = 0; i < n && val[i] != 0.0f; i++)
			;
		if(i == n) {
			for(i = 0; i < n; i++)
				val[i] = 1.0f / val[i];
			/* a fixed value by one in half precision, as the reference compiler: X precision would
			   cut the reciprocal too ("a / 0.3": 3.33) */
			if(G.prec == 2 && G.fixedSrc)
				G.prec = 1;
			Emit2("MUL", d, a, OpConst(val, n), SL_DEST);
			G.prec = prec;
			Release(&a);
			return;
		}
	}
	b = Gen(e->bin.right);
	for(i = 1; i < b.len && b.swz[i] == b.swz[0]; i++)
		;
	if(i == b.len)
		b.len = 1;				/* the same element everywhere ("x / 1.1" made a vector) */
	if(G.fp && b.len == 1) {
		/* DIV x, y.x: x / y.x. Both elements of one input ("p.xy / p.w"): read without
		   perspective correction, which the division cancels (see GenDivSq) */
		if(a.kind == RK_INPUT && b.kind == RK_INPUT && a.index == b.index && !a.rel && !b.rel)
			a.noPersp = b.noPersp = 1;
		Emit2("DIV", d, a, Smear(b), SL_DEST);
		Release(&a);
		Release(&b);
		return;
	}
	if(!G.fp && b.len > 1 && (n = ConstEval(e->bin.left, val)) >= 1) {
		/* "1.0 / v": the reciprocals alone, of -v.x for a -1 */
		for(i = 0; i < b.len && fabs(val[n == 1 ? 0 : i]) == 1.0; i++)
			;
		ones = i == b.len && (n == 1 || n >= b.len);
	}
	/* where the value goes, unless that is what is divided by */
	direct = ones && d->kind == RK_TEMP && !d->cond && !d->ccTest && d->len == b.len &&
			 !(b.kind == RK_TEMP && b.index == d->index);
	t = direct ? -1 : NewTemp();
	for(i = 0; i < b.len; i++) {
		Operand y = Elem1(b, i);

		if(direct) {
			if(d->comp[i] < 0)
				continue;
			td = *d;
			td.len = 1;
			td.comp[0] = d->comp[i];
			td.comp[1] = td.comp[2] = td.comp[3] = -1;
		} else {
			td = DestTemp(t, 1);
			td.comp[0] = i;
		}
		if(ones && val[n == 1 ? 0 : i] < 0)
			y.neg = !y.neg;
		Emit1("RCP", &td, y, SL_SCALAR);
	}
	if(direct) {
		Release(&a);
		Release(&b);
		return;
	}
	rcp = OpTemp(t, b.len);
	if(ones)
		Emit1("MOV", d, rcp, SL_DEST);
	else
		Emit2("MUL", d, a, rcp, SL_DEST);
	Release(&a);
	Release(&b);
	Release(&rcp);
}

/* "half4(l, l, l, 1) * t" written to .xyz: the constructor's elements there are all the scalar l,
   which is then read as l.xxx. */
static expr *CtorSameScalar(expr *e, Dest *d)
{
	expr *l, *el[4], *x = NULL;
	VarInfo *v, *xv = NULL;
	int n = 0, i;

	if(e->common.kind != UNARY_N || e->un.op != VECTOR_V_OP || TypeLen(e->common.type) != d->len)
		return NULL;
	for(l = e->un.arg; l; l = l->bin.right) {
		if(n >= 4 || TypeLen(l->bin.left->common.type) != 1)
			return NULL;
		el[n++] = l->bin.left;
	}
	for(i = 0; i < d->len && i < n; i++) {
		if(d->comp[i] < 0)
			continue;
		if(!(v = PlainRef(el[i])) || (xv && Resolve(v) != xv))
			return NULL;
		xv = Resolve(v);
		x = el[i];
	}
	return x;
}

static void GenCompare(expr *e, Dest *d, const char *op)
{
	expr *xa = CtorSameScalar(e->bin.left, d), *xb = CtorSameScalar(e->bin.right, d);
	Operand a = xa ? Smear(Gen(xa)) : Gen(e->bin.left), b = xb ? Smear(Gen(xb)) : Gen(e->bin.right), r;
	char name[8];
	int i, n = 0, comp = -1;

	for(i = 0; i < d->len; i++) {
		if(d->comp[i] >= 0) {
			n++;
			comp = d->comp[i];
		}
	}
	G.halfCmp = op[0] == 'S' && ComparesHalves(e);
	if(op[0] == 'S' && n == 1 && (comp == 0 || G.fp) && d->kind == RK_TEMP && !d->ccTest && !d->cond) {
		/* "SGTC R1.x, a, b": the condition is usually tested next (flattened if); CC.x then
		   holds what SetCC(R1.x) would put there (fragment programs test any component) */
		snprintf(name, sizeof(name), "%sC", op);
		Emit2(name, d, a, b, SL_DEST);
		r = OpTemp(d->index, 1);
		r.owned = 0;
		r.swz[0] = (unsigned char) comp;
		G.ccOp = r;
		G.ccValid = 1;
		G.ccOpBase = comp;
	} else {
		Emit2(op, d, a, b, SL_DEST);
		/* (a && b, a || b: AndNotFp) */
		if(G.fp && !G.failed && (e->bin.op == BAND_OP || e->bin.op == BOR_OP))
			G.fucode[G.nfucode - 1].tag = 1;
	}
	G.halfCmp = 0;
	Release(&a);
	Release(&b);
}

/* The variable e reads, through swizzles, conversions and the variables standing for it
   ("m-0002.m_00_01_02_03" with "m-0002 = (float4x4) M": M); NULL for anything else. */
static VarInfo *BaseVar(expr *e)
{
	VarInfo *v;

	while(e) {
		if((v = PlainRef(e)) != NULL) {
			v = Resolve(v);
			if(!v->subst)
				return v;
			e = v->subst;
		} else if(e->common.kind == UNARY_N) {
			e = e->un.arg;
		} else {
			return NULL;
		}
	}
	return NULL;
}

/* The statements still to be generated that read v. */
static int StmtsReading(VarInfo *v)
{
	expr *e;
	int s, n = 0;

	for(s = 0; s < G.nstmts; s++) {
		if(!G.removed[s] && (e = StmtExpr(s)) != NULL && ReadsVar(e, v))
			n++;
	}
	return n;
}

static expr *HomogeneousPartW(expr *e, float wv);

/* x if e, looking through substituted variables, is float4(x, 1) with x a 3-vector; else NULL.
   dot(float4(x, 1), r) is DPH x, r: the w row of a matrix applied to a point. */
static expr *HomogeneousPart(expr *e)
{
	return HomogeneousPartW(e, 1.0f);
}

/* The same for float4(x, 0), a direction: dot(float4(x, 0), r) is DP3 x, r. */
static expr *DirectionPart(expr *e)
{
	return HomogeneousPartW(e, 0.0f);
}

static expr *HomogeneousPartW(expr *e, float wv)
{
	VarInfo *v;
	expr *l, *x, *w;
	float val[4];

	while(e && (v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(!v->subst)
			return NULL;
		e = v->subst;
	}
	if(!e || e->common.kind != UNARY_N || e->un.op != VECTOR_V_OP || TypeLen(e->common.type) != 4)
		return NULL;
	l = e->un.arg;
	if(!l || !(x = l->bin.left) || TypeLen(x->common.type) != 3 || !l->bin.right)
		return NULL;
	w = l->bin.right->bin.left;
	if(l->bin.right->bin.right || !w || w->common.kind != CONST_N || ConstValues(w, val) != 1 ||
	   val[0] != wv)
		return NULL;
	return x;
}

/* The value of a scalar literal, looking through variables that stand for one. */
static int ConstScalar(expr *e, float *val)
{
	VarInfo *v;
	float vals[4];

	while((v = Resolve(PlainRef(e))) != NULL && v->subst)
		e = v->subst;
	if(e->common.kind != CONST_N || ConstValues(e, vals) != 1)
		return 0;
	*val = vals[0];
	return 1;
}

/* x^n for n = 0..4 */
/* The exponent of a pow, if it is known: a constant, an element of a constant vector. */
static int ConstExponent(expr *e, float *val)
{
	float v[4];

	if(ConstScalar(e, val))
		return 1;
	if(TypeLen(e->common.type) != 1 || !SameConstElems(e, v))
		return 0;
	*val = v[0];
	return 1;
}

static void GenSmallPow(expr *x, int n, Dest *d)
{
	float one = 1.0f;
	Operand a, t1;
	Dest td;
	int t;

	if(n == 0) {
		Emit1("MOV", d, OpConst(&one, 1), SL_DEST);
		return;
	}
	a = Gen(x);
	if(n == 1) {
		Emit1("MOV", d, a, SL_DEST);
	} else if(n == 2) {
		Emit2("MUL", d, a, a, SL_DEST);
	} else {
		t = NewTemp();
		td = DestTemp(t, 1);
		Emit2("MUL", &td, a, a, SL_DEST);
		t1 = OpTemp(t, 1);
		Emit2("MUL", d, t1, n == 3 ? a : t1, SL_DEST);
		Release(&t1);
	}
	Release(&a);
}

/* Does e end in one instruction that writes the destination once, so that saturate(e) can be
   that instruction with _SAT? */
static int SatFoldable(expr *e)
{
	Symbol *f;

	if(e->common.kind != BINARY_N)
		return 0;
	switch(e->bin.op) {
	case MUL_OP: case MUL_V_OP: case MUL_SV_OP: case MUL_VS_OP:
	case ADD_OP: case ADD_V_OP: case ADD_SV_OP: case ADD_VS_OP:
	case SUB_OP: case SUB_V_OP: case SUB_SV_OP: case SUB_VS_OP:
	case DIV_OP: case DIV_V_OP: case DIV_SV_OP: case DIV_VS_OP:
		return 1;
	case FUN_BUILTIN_OP:
		f = e->bin.left->sym.symbol;
		if(f->details.fun.group != RSX_BUILTIN_GROUP)
			return 0;
		switch(f->details.fun.index) {
		case RSX_BI_DOT: case RSX_BI_MAX: case RSX_BI_MIN:
			return 1;
		case RSX_BI_SIGN:			/* ends in the ADD that writes it */
			return G.fp;
		default:
			return 0;
		}
	default:
		return 0;
	}
}

static Operand GenSparseOperand(expr *e, int skip);
static expr *LastScalarElement(expr *e);

/* Is e a constant whose every element is v (lim 0), below v (lim -1) or above it (lim 1)? */
static int ConstAll(expr *e, float v, int lim)
{
	float val[MAX_ELEMS];
	int n = ConstEval(e, val), i;

	for(i = 0; i < n; i++)
		if(lim == 0 ? val[i] != v : lim < 0 ? !(val[i] < v) : !(val[i] > v))
			return 0;
	return n > 0;
}

/* e, a max or a min, as an X precision instruction into d (see GenBuiltin's RSX_BI_MAX)? */
static int FixedClamp(expr *e, Dest *d)
{
	expr *outer[2], *inner[2], *x, *lo, *hi;
	float kv[MAX_ELEMS];
	int io, ii, outerMax, loEnd, hiEnd, loIn, hiIn, r;
	float lim;
	Dest td;
	Operand a, b;

	outerMax = IsBuiltinCall(e, RSX_BI_MAX, &outer[0], &outer[1]);
	if(!outerMax && !IsBuiltinCall(e, RSX_BI_MIN, &outer[0], &outer[1]))
		return 0;
	if(!outer[0] || !outer[1])
		return 0;
	for(io = 0; io < 2; io++) {
		/* max(lo, min(x, hi)) or min(max(x, lo), hi), the bounds constants */
		if(!IsBuiltinCall(outer[1 - io], outerMax ? RSX_BI_MIN : RSX_BI_MAX, &inner[0], &inner[1]) ||
		   !inner[0] || !inner[1] || ConstEval(outer[io], kv) <= 0)
			continue;
		for(ii = 0; ii < 2; ii++) {
			x = Unsubst(inner[1 - ii]);
			if(ConstEval(inner[ii], kv) <= 0 || ConstEval(x, kv) > 0 ||
			   TypeLen(x->common.type) != TypeLen(e->common.type))
				continue;
			lo = outerMax ? outer[io] : inner[ii];
			hi = outerMax ? inner[ii] : outer[io];
			for(r = 0; r < 2; r++) {
				/* X, [-2, 2), or B, [-1, 1] */
				lim = r ? 1.0f : 2.0f;
				loEnd = ConstAll(lo, -lim, 0);
				hiEnd = ConstAll(hi, lim, 0);
				/* (clamp(x, k, 1) with k at least 0 MAX_SAT, as the reference compiler) */
				loIn = ConstAll(lo, -lim, 1) && ConstAll(lo, r ? 0.0f : lim, -1);
				hiIn = ConstAll(hi, -lim, 1) && ConstAll(hi, lim, -1);
				td = *d;
				td.prec = r ? 3 : 2;
				if(loEnd && hiEnd) {
					/* x itself in X (B) */
					if(IsOpNode(x) && SatFoldable(x))
						GenInto(x, &td);
					else {
						a = Gen(x);
						Emit1("MOV", &td, a, SL_DEST);
						Release(&a);
					}
					return 1;
				}
				if((loEnd && hiIn) || (hiEnd && loIn)) {
					/* MINX x, hi or MAXX x, lo (MINB, MAXB) */
					a = Gen(x);
					b = Gen(loEnd ? hi : lo);
					Emit2(loEnd ? "MIN" : "MAX", &td, a, b, SL_DEST);
					Release(&a);
					Release(&b);
					return 1;
				}
			}
		}
	}
	return 0;
}

/* A scalar "[saturate](a * b + c)", "a * b" or "a + c" with plain operands: its form (1 MAD, 2
   MUL, 3 ADD; +4 saturated) and operands; 0 otherwise. */
static int PairForm(expr *e, expr **f)
{
	expr *a0, *a1, *m, *z;
	int sat = 0, k;

	e = Unsubst(e);
	if(IsBuiltinCall(e, RSX_BI_SATURATE, &a0, &a1) && a0) {
		sat = 4;
		e = Unsubst(a0);
	}
	if(TypeLen(e->common.type) != 1 || e->common.kind != BINARY_N)
		return 0;
	if(IsMulNode(e)) {
		f[0] = e->bin.left;
		f[1] = e->bin.right;
		k = 2;
	} else if(e->bin.op == ADD_OP) {
		m = Unsubst(e->bin.left);
		z = e->bin.right;
		if(!IsMulNode(m)) {
			m = Unsubst(e->bin.right);
			z = e->bin.left;
		}
		if(IsMulNode(m) && TypeLen(m->common.type) == 1) {
			f[0] = m->bin.left;
			f[1] = m->bin.right;
			f[2] = z;
			k = 1;
		} else {
			f[0] = e->bin.left;
			f[1] = e->bin.right;
			k = 3;
		}
	} else {
		return 0;
	}
	for(a0 = NULL, sat += k, k = 0; k < (sat % 4 == 1 ? 3 : 2); k++) {
		if(TypeLen(f[k]->common.type) != 1 || IsOpNode(Unsubst(f[k])))
			return 0;
	}
	return sat;
}

/*
 * Vertex programs: two scalars computed alike from operands that pair up in registers
 * ("saturate(c.x * v.x + c.y)" and "saturate(c.z * v.y + c.w)") as one vector instruction into a
 * temp's x and y ("MAD_SAT R0.xy, c.xzzz, v.xyyy, c.ywww").
 */
static int GenScalarPair(expr *e0, expr *e1, Operand *r)
{
	expr *f0[3], *f1[3];
	Operand o[3], p, q;
	float kv[2];
	Dest td;
	int form = PairForm(e0, f0), n, i, j, t;

	if(G.fp || !form || PairForm(e1, f1) != form)
		return 0;
	n = form % 4 == 1 ? 3 : 2;
	for(i = 0; i < n; i++) {
		if(ConstEval(f0[i], kv) == 1 && ConstEval(f1[i], kv + 1) == 1) {
			o[i] = OpConst(kv, 2);
			continue;
		}
		p = Gen(f0[i]);
		q = Gen(f1[i]);
		if(p.owned || q.owned || p.kind == RK_NONE || p.neg != q.neg || p.abs != q.abs ||
		   !SameRegister(&p, &q)) {
			Release(&p);
			Release(&q);
			for(j = 0; j < i; j++)
				Release(&o[j]);
			return 0;
		}
		o[i] = p;
		o[i].len = 2;
		o[i].swz[1] = q.swz[0];
	}
	t = NewTemp();
	td = DestTemp(t, 2);
	if(form & 4)
		td.sat = 1;
	if(form % 4 == 1)
		Emit3("MAD", &td, o[0], o[1], o[2]);
	else
		Emit2(form % 4 == 2 ? "MUL" : "ADD", &td, o[0], o[1], SL_DEST);
	for(i = 0; i < n; i++)
		Release(&o[i]);
	*r = OpTemp(t, 2);
	return 1;
}

/*
 * DDX or DDY of a: the hardware computes the x and y components of the result only (the
 * reference compiler never writes z or w with them). Elements going to x or y take one
 * instruction; those going to z or w are computed in x and y of a temp and moved there, after
 * both instructions have read a (d may be a's register). A conditional destination gets the
 * whole value through a temp.
 */
static void GenDerivative(const char *name, const Dest *d, Operand a)
{
	Operand b, o, copies[1];
	Dest dd, td;
	int i, n = 0, t = -1, high[2], ncopies = 0;

	if(a.kind == RK_INPUT && !FpSourceMayReadInput(RSX_FP_DDX, 0, a.index)) {
		CopySource(&a, copies, &ncopies);
		GenDerivative(name, d, a);
		Release(&copies[0]);
		return;
	}

	for(i = 0; i < d->len; i++) {
		if(d->comp[i] >= 2)
			high[n++] = i;
	}
	if(!n) {
		Emit1(name, d, a, SL_DEST);
		return;
	}
	if(d->cond || d->ccTest) {
		t = NewTemp();
		td = DestTemp(t, d->len);
		GenDerivative(name, &td, a);
		o = OpTemp(t, d->len);
		Emit1("MOV", d, o, SL_DEST);
		Release(&o);
		return;
	}
	t = NewTemp();
	td = DestTemp(t, n);
	b = a;
	b.len = n;
	for(i = 0; i < n; i++)
		b.swz[i] = a.swz[a.len == 1 ? 0 : high[i]];
	Emit1(name, &td, b, SL_DEST);
	dd = *d;
	for(i = 0; i < n; i++)
		dd.comp[high[i]] = -1;
	Emit1(name, &dd, a, SL_DEST);	/* nothing if all elements go to z and w */
	dd = *d;
	o = OpTemp(t, d->len);
	for(i = 0; i < d->len; i++) {
		if(d->comp[i] < 2)
			dd.comp[i] = -1;
		o.swz[i] = 0;
	}
	for(i = 0; i < n; i++)
		o.swz[high[i]] = i;
	Emit1("MOV", &dd, o, SL_DEST);
	Release(&o);
}

/*
 * tex1D/2D/3D/CUBE/RECT(s, t, dx, dy) in a fragment program: TXD with the screen derivatives of
 * the coordinate as its second and third source (like any instruction, it reads one input and
 * one constant register at most: Legalize copies the others). The derivatives are never read
 * from an input.
 */
static void GenGradLookup(VarInfo *v, expr *coord, expr *ex, expr *ey, Dest *d, const char *name)
{
	Operand s[3];
	int k;

	Operand copies[2];
	int ncopies = 0;

	s[0] = Gen(coord);
	s[1] = Gen(ex);
	s[2] = Gen(ey);
	for(k = 1; k < 3; k++) {
		if(s[k].kind == RK_INPUT)
			CopySource(&s[k], copies, &ncopies);	/* as the reference compiler: from a temp */
	}
	EmitInsn(name, d, 3, s, SL_NATURAL, v->homeIndex);
	for(k = 0; k < 3; k++)
		Release(&s[k]);
	for(k = 0; k < ncopies; k++)
		Release(&copies[k]);
}

/*
 * A texture lookup in a vertex program: the microcode only has TXL, which reads the coordinate
 * from x (1D), xy (2D, RECT) or xyz (CUBE), a depth compare value from the element after it and
 * the level of detail from w. *lod and *bias (no bias in a vertex program) give the level in the
 * coordinate's w: the components the lookup does not read repeat x ("TXL R0, v[0].xxxw").
 * Otherwise the coordinate goes to a temp with level 0 (SFL) after it, divided by its last
 * element first for *proj (its reciprocal kept where the level goes), and TXL reads that temp
 * with a swizzle putting each value in place: float2 for 2D is "TXL t.xyxz", float for 1D
 * "TXL t.xxxy". The text form of a plain 2D lookup stays TEX, which cgcomp assembles the same
 * way. TXL only writes temps (on the RSX an output it writes keeps its default value): a lookup
 * for an output goes through one, as in the reference compiler's programs.
 */
static void GenVpLookup(int op, VarInfo *v, int kind, expr *coord, Dest *d)
{
	Operand a, s;
	Dest td;
	int dim, m, t, i;

	if(d->kind == RK_OUTPUT) {
		s = OpTemp(NewTemp(), d->len);
		s.owned = 1;
		td = *d;
		td.kind = RK_TEMP;
		td.index = s.index;
		td.ccTest = 0;
		GenVpLookup(op, v, kind, coord, &td);
		for(i = 0; i < d->len; i++)
			s.swz[i] = d->comp[i] >= 0 ? d->comp[i] : 0;
		Emit1("MOV", d, s, SL_DEST);
		Release(&s);
		return;
	}
	switch(kind) {
	case TYPE_BASE_SAMPLER1D: dim = 1; break;
	case TYPE_BASE_SAMPLER3D: case TYPE_BASE_SAMPLERCUBE: dim = 3; break;
	default: dim = 2; break;
	}
	if(v->homeIndex >= 0 && v->homeIndex < RSX_FP_MAX_TEXUNITS)
		G.texTarget[v->homeIndex] = kind;	/* for the listing */
	if(op == RSX_BI_TEXLOD || op == RSX_BI_TEXBIAS) {
		/* 1D does not read y and z, 2D not z */
		int skip = dim == 1 ? 6 : dim == 2 ? 4 : 0;

		a = skip ? GenSparseOperand(coord, skip) : Gen(coord);
		if(a.len == 4) {
			for(i = 1; i < 3; i++) {
				if((skip >> i) & 1)
					a.swz[i] = a.swz[0];
			}
		}
		EmitInsn("TXL", d, 1, &a, SL_NATURAL, v->homeIndex);
		Release(&a);
		return;
	}
	a = Gen(coord);
	if(op == RSX_BI_TEX && dim == 2 && !Cg->options.BinaryOutput) {
		EmitInsn("TEX", d, 1, &a, SL_NATURAL, v->homeIndex);
		Release(&a);
		return;
	}
	/* m: the elements the lookup reads besides the level (coordinate and compare value) */
	m = op == RSX_BI_TEXPROJ ? a.len - 1 : a.len;
	if(m > 3)
		m = 3;
	for(i = 0; i < m && a.swz[i] == i; i++)
		;
	if(op == RSX_BI_TEX && a.kind == RK_TEMP && a.owned && i == m && !a.neg && !a.abs) {
		t = a.index;			/* computed for this lookup: the level goes beside it */
		a.owned = 0;
	} else {
		t = NewTemp();
	}
	if(op == RSX_BI_TEXPROJ) {
		td = DestTemp(t, 1);
		td.comp[0] = m;
		Emit1("RCP", &td, Elem1(a, a.len - 1), SL_NATURAL);
		td = DestTemp(t, m);
		s = OpTemp(t, 1);
		s.swz[0] = m;
		Emit2("MUL", &td, a, s, SL_NATURAL);
	} else if(a.kind != RK_TEMP || a.index != t) {
		td = DestTemp(t, m);
		Emit1("MOV", &td, a, SL_NATURAL);
	}
	td = DestTemp(t, 1);
	td.comp[0] = m;
	Emit2("SFL", &td, Elem1(a, 0), Elem1(a, 0), SL_NATURAL);
	Release(&a);
	a = OpTemp(t, 4);
	a.swz[0] = 0;
	a.swz[1] = dim >= 2 ? 1 : 0;
	a.swz[2] = m > dim || dim == 3 ? m - 1 : 0;
	a.swz[3] = m;
	EmitInsn("TXL", d, 1, &a, SL_NATURAL, v->homeIndex);
	Release(&a);
}

static void GenBuiltin(expr *e, Dest *d)
{
	Symbol *f = e->bin.left->sym.symbol;
	expr *args[4] = { NULL, NULL, NULL, NULL };
	expr *l;
	Operand a, b, t1;
	Dest td;
	VarInfo *v;
	int kind;
	float fval;
	int i, n, t, op, fixedName, prec;

	for(i = 0, l = e->bin.right; l && i < 4; l = l->bin.right)
		args[i++] = l->bin.left;
	op = f->details.fun.group == RSX_BUILTIN_GROUP ? f->details.fun.index : 0;
	if(op == RSX_BI_TEX || op == RSX_BI_TEXLOD || op == RSX_BI_TEXBIAS || op == RSX_BI_TEXPROJ ||
	   op == RSX_BI_LIT || (op >= RSX_BI_UNPACK_2HALF && op <= RSX_BI_UNPACK_4UBYTEGAMMA)) {
		/* these write each result component in its own position: a destination elsewhere
		   (a packed local) gets the result through a temp */
		for(i = 0; i < d->len && (d->comp[i] < 0 || d->comp[i] == i); i++)
			;
		if(i < d->len) {
			t = NewTemp();
			td = DestTemp(t, d->len);
			GenBuiltin(e, &td);
			a = OpTemp(t, d->len);
			Emit1("MOV", d, a, SL_DEST);
			Release(&a);
			return;
		}
	}
	switch(op) {
	case RSX_BI_DOT:
		n = TypeLen(args[0]->common.type);
		for(i = 0; i < 2; i++) {		/* dot(x, (0, 0, 0, k)): x.w * k */
			float cv[4];
			int j, k = -1;

			if(ConstEval(args[i], cv) != n)
				continue;
			for(j = 0; j < n; j++) {
				if(cv[j] != 0.0f)
					k = k < 0 ? j : 4;
			}
			if(k < 0 || k == 4)
				continue;
			a = Gen(args[1 - i]);
			if(cv[k] == 1.0f || cv[k] == -1.0f) {
				b = Elem1(a, k);
				if(cv[k] < 0.0f)
					b.neg = !b.neg;
				Emit1("MOV", d, b, SL_DEST);
			} else {
				Emit2("MUL", d, Elem1(a, k), OpConst(&cv[k], 1), SL_DEST);
			}
			Release(&a);
			return;
		}
		for(i = 0; !G.fp && n == 4 && i < 2; i++) {
			v = PlainRef(args[i]) ? Resolve(PlainRef(args[i])) : NULL;
			if(!v || !v->homPoint)
				continue;
			a = Gen(args[i]);			/* MarkHomogeneousPoints */
			a.len = 3;
			b = Gen(args[1 - i]);
			if(v->homPoint == 2)
				b.len = 3;
			Emit2(v->homPoint == 2 ? "DP3" : "DPH", d, a, b, SL_NATURAL);
			Release(&a);
			Release(&b);
			return;
		}
		if(!G.fp && n == 4 && ((l = HomogeneousPart(args[1])) != NULL || (l = HomogeneousPart(args[0])) != NULL)) {
			expr *pt = l == HomogeneousPart(args[1]) ? args[1] : args[0], *row = pt == args[1] ? args[0] : args[1];
			VarInfo *pv = PlainRef(pt) ? Resolve(PlainRef(pt)) : NULL, *mv = BaseVar(row);
			int np = pv ? StmtsReading(pv) : 1;

			a = Gen(l);
			b = Gen(row);
			/* a point and a matrix row in constants: one is copied. A copy of the point serves
			   the rows that read it, copies of the rows every point the matrix is applied to:
			   the rows if there are more points than rows (as the reference compiler does for
			   lights transformed by one matrix in an unrolled loop) */
			G.copyFirst = !(mv && mv->cls == VC_UNIFORM && StmtsReading(mv) > np * np);
			Emit2("DPH", d, a, b, SL_NATURAL);
			G.copyFirst = 0;
			Release(&a);
			Release(&b);
			return;
		}
		if(!G.fp && n == 4 && ((l = DirectionPart(args[1])) != NULL || (l = DirectionPart(args[0])) != NULL) &&
		   Unsubst(l)->common.kind != TRINARY_N) {
			/* dot(float4(x, 0), r): DP3 x, r, no vector built with its 0. Not for a select
			   computed where it is read, which would be computed for every row */
			expr *row = l == DirectionPart(args[1]) ? args[0] : args[1];

			a = Gen(l);
			b = Gen(row);
			b.len = 3;
			Emit2("DP3", d, a, b, SL_NATURAL);
			Release(&a);
			Release(&b);
			return;
		}
		a = Gen(args[0]);
		b = Gen(args[1]);
		if(n == 4 || n == 3) {
			Emit2(n == 4 ? "DP4" : "DP3", d, a, b, SL_NATURAL);
		} else if(n == 2 && G.fp) {
			Emit2("DP2", d, a, b, SL_NATURAL);
		} else if(n == 2) {
			t = NewTemp();
			td = DestTemp(t, 1);
			Emit2("MUL", &td, Elem1(a, 0), Elem1(b, 0), SL_DEST);
			t1 = OpTemp(t, 1);
			Emit3("MAD", d, Elem1(a, 1), Elem1(b, 1), t1);
			Release(&t1);
		} else {
			Emit2("MUL", d, a, b, SL_DEST);
		}
		Release(&a);
		Release(&b);
		return;
	case RSX_BI_RSQRT: case RSX_BI_SIN: case RSX_BI_COS:
	case RSX_BI_EXP2: case RSX_BI_LOG2:
		a = Gen(args[0]);
		if(G.fp && op == RSX_BI_RSQRT) {		/* the fragment unit's RSQ does not take |x| itself */
			a.abs = 1;
			a.neg = 0;
		}
		Emit1(op == RSX_BI_RSQRT ? "RSQ" : op == RSX_BI_SIN ? "SIN" : op == RSX_BI_COS ? "COS" :
			  op == RSX_BI_EXP2 ? "EX2" : "LG2", d, a, SL_SCALAR);
		Release(&a);
		return;
	case RSX_BI_SQRT:
		a = Gen(args[0]);
		if(G.fp && a.len == 1) {
			/* |x| / sqrt(|x|), as the reference compiler: one instruction */
			b = a;
			a.abs = 1;
			a.neg = 0;
			Emit2("DIVSQ", d, a, Smear(b), SL_DEST);
			Release(&a);
			return;
		}
		if(G.fp) {
			a.abs = 1;
			a.neg = 0;
		}
		t = NewTemp();
		td = DestTemp(t, 1);
		Emit1("RSQ", &td, a, SL_SCALAR);
		t1 = OpTemp(t, 1);
		Emit1("RCP", d, t1, SL_SCALAR);
		Release(&a);
		Release(&t1);
		return;
	case RSX_BI_POW:			/* x^y = 2^(y * log2(x)) */
		if(ConstExponent(args[1], &fval) && fval == (float) (int) fval && fval >= 0.0f && fval <= 4.0f) {
			/* a small whole exponent: multiplications, which also hold for x < 0 */
			GenSmallPow(args[0], (int) fval, d);
			return;
		}
		if(G.fp && ConstExponent(args[1], &fval) && (fval == 0.5f || fval == -1.0f)) {
			/* the square root of |x|, 1 / x: as the reference compiler */
			a = b = Gen(args[0]);
			a.abs = 1;
			a.neg = 0;
			if(fval == 0.5f)
				Emit2("DIVSQ", d, a, Smear(b), SL_DEST);
			else
				Emit1("RCP", d, b, SL_SCALAR);
			Release(&a);
			return;
		}
		if(G.fp && ConstExponent(args[1], &fval) && ScaleCode(fval)) {
			a = Gen(args[0]);			/* pow(x, 8): LG2_M8 t, x; EX2 d, t */
			t = NewTemp();
			td = DestTemp(t, 1);
			td.scale = ScaleCode(fval);
			Emit1("LG2", &td, a, SL_SCALAR);
			t1 = OpTemp(t, 1);
			Emit1("EX2", d, t1, SL_SCALAR);
			Release(&a);
			Release(&t1);
			return;
		}
		if(ConstScalar(args[0], &fval) && fval > 0.0f) {
			/* a constant base: its logarithm folded, "pow(4096, x)" is EX2 of x * 12 */
			float l = (float) (log((double) fval) / log(2.0));
			Operand k;

			b = Gen(args[1]);
			k = OpConst(&l, 1);
			t = NewTemp();
			td = DestTemp(t, 1);
			Emit2("MUL", &td, Elem1(b, 0), k, SL_DEST);
			t1 = OpTemp(t, 1);
			Emit1("EX2", d, t1, SL_SCALAR);
			Release(&b);
			Release(&t1);
			return;
		}
		a = Gen(args[0]);
		b = Gen(args[1]);
		t = NewTemp();
		td = DestTemp(t, 1);
		Emit1("LG2", &td, a, SL_SCALAR);
		t1 = OpTemp(t, 1);
		Emit2("MUL", &td, t1, Elem1(b, 0), SL_DEST);
		Emit1("EX2", d, t1, SL_SCALAR);
		Release(&a);
		Release(&b);
		Release(&t1);
		return;
	case RSX_BI_MAX: case RSX_BI_MIN:
		/* vertex programs, clamp(x, 0, 1), min(max(x, 0), 1), max(min(x, 1), 0): saturate(x),
		   the instruction computing x with _SAT ("MUL_SAT"), as the reference compiler */
		if(!G.fp && !d->sat) {
			expr *x = UnitClampArg(e);

			if(x) {
				VarInfo *xv = PlainRef(x) ? Resolve(PlainRef(x)) : NULL;

				if(xv && xv->subst && TypeLen(Unsubst(x)->common.type) == TypeLen(x->common.type))
					x = Unsubst(x);		/* clamp()'s parameter: the value it stands for */
				td = *d;
				td.sat = 1;
				if(SatFoldable(x)) {
					GenInto(x, &td);
				} else {
					a = Gen(x);
					Emit1("MOV", &td, a, SL_DEST);
					Release(&a);
				}
				return;
			}
		}
		/* clamp(x, -2, 2): x computed in fixed point (X), which keeps a result in [-2, 2); clamp(x,
		   -2, k) with every element of k below 2 MINX x, k, clamp(x, k, 2) with every element of k
		   above -2 MAXX x, k (the reference compiler: "DIVX R1.xy, R0, R0.z", "MINX R1, R1, 1.5").
		   The same for [-1, 1] at B precision ("MULB", "MINB R1, R1, 0.5") */
		if(G.fp && !d->sat && !d->scale && FixedClamp(e, d))
			return;
		/* clamp(x, a, 1), max(a, min(x, 1)) with every element of a in [0, 1]: MAX_SAT d, x, a
		   (the reference compiler) */
		if(G.fp && op == RSX_BI_MAX && !d->sat && !d->scale) {
			int k, j, ok, nl, nh;
			float lv[MAX_ELEMS], hv[MAX_ELEMS];
			expr *x0, *x1, *x = NULL;

			for(k = 0; k < 2 && !x; k++) {
				if(!IsBuiltinCall(args[1 - k], RSX_BI_MIN, &x0, &x1) || !x0 || !x1 ||
				   !(nl = ConstEval(args[k], lv)))
					continue;
				for(ok = 1, j = 0; j < nl; j++)
					if(!(lv[j] >= 0.0f && lv[j] <= 1.0f))
						ok = 0;
				for(j = 0; j < 2 && ok && !x; j++)
					if((nh = ConstEval(j ? x0 : x1, hv)) != 0) {
						int i2;

						for(i2 = 0; i2 < nh && hv[i2] == 1.0f; i2++)
							;
						if(i2 == nh)
							x = j ? x1 : x0;
					}
				if(x) {
					td = *d;
					td.sat = 1;
					a = Gen(x);
					b = Gen(args[k]);
					Emit2("MAX", &td, a, b, SL_DEST);
					Release(&a);
					Release(&b);
					return;
				}
			}
		}
		if(GenScalarPair(args[0], args[1], &a)) {	/* both in one temp: t.x, t.y */
			b = Elem1(a, 1);
			a = Elem1(a, 0);
			Emit2(op == RSX_BI_MAX ? "MAX" : "MIN", d, a, b, SL_DEST);
			Release(&a);
			return;
		}
		a = Gen(args[0]);
		b = Gen(args[1]);
		Emit2(op == RSX_BI_MAX ? "MAX" : "MIN", d, a, b, SL_DEST);
		Release(&a);
		Release(&b);
		return;
	case RSX_BI_SIGN:
		if(!G.fp)
			goto unary;
		{	/* no SSG: sign(x) = (x > -x) - (x < -x), (x > 0) - (x < 0) without a constant */
			Operand z, t2;
			int u;

			a = Gen(args[0]);
			n = a.len;
			z = a;
			z.neg = !z.neg;
			t = NewTemp();
			td = DestTemp(t, n);
			Emit2("SGT", &td, a, z, SL_DEST);
			u = NewTemp();
			td = DestTemp(u, n);
			Emit2("SLT", &td, a, z, SL_DEST);
			t1 = OpTemp(t, n);
			t2 = OpTemp(u, n);
			t2.neg = 1;
			Emit2("ADD", d, t1, t2, SL_DEST);
			Release(&a);
			Release(&t1);
			Release(&t2);
		}
		return;
	case RSX_BI_NORMALIZE:
		/* NRM normalizes the xyz it reads, in its own positions: the result must land in xyz */
		a = Gen(args[0]);
		for(i = 0; i < d->len && (d->comp[i] < 0 || d->comp[i] == i); i++)
			;
		if(i == d->len && (d->kind == RK_TEMP || d->kind == RK_OUTPUT)) {
			Emit1("NRMH", d, a, SL_NATURAL);
		} else {
			t = NewTemp();
			td = DestTemp(t, 3);
			Emit1("NRMH", &td, a, SL_NATURAL);
			Release(&a);
			a = OpTemp(t, 3);
			Emit1("MOV", d, a, SL_DEST);
		}
		Release(&a);
		return;
	case RSX_BI_PACK_2HALF: case RSX_BI_PACK_2USHORT: case RSX_BI_PACK_4BYTE: case RSX_BI_PACK_4UBYTE:
	case RSX_BI_PACK_4UBYTEGAMMA: case RSX_BI_UNPACK_4UBYTEGAMMA:
	case RSX_BI_UNPACK_2HALF: case RSX_BI_UNPACK_2USHORT: case RSX_BI_UNPACK_4BYTE:
	case RSX_BI_UNPACK_4UBYTE: {
		/* a pack reads its vector and writes the packed float to every component; an unpack
		   reads x and writes each element in its own position (x, y, x, y for two) */
		static const char *names[] = { "PK2", "PK16", "PK4", "PKB", "PKG", "UP2", "UP16", "UP4", "UPB", "UPG" };

		a = Gen(args[0]);
		Emit1(names[op - RSX_BI_PACK_2HALF], d, a, SL_NATURAL);
		Release(&a);
		return;
	}
	case RSX_BI_DDX: case RSX_BI_DDY:
		a = Gen(args[0]);
		GenDerivative(op == RSX_BI_DDX ? "DDX" : "DDY", d, a);
		Release(&a);
		return;
	case RSX_BI_ABS: case RSX_BI_FLOOR: case RSX_BI_FRAC:
	case RSX_BI_SATURATE:
		if(op == RSX_BI_SATURATE && !d->sat && SatFoldable(args[0])) {	/* others fall through */
			td = *d;
			td.sat = 1;
			GenInto(args[0], &td);
			return;
		}
	unary:
		a = Gen(args[0]);
		if(op == RSX_BI_ABS) {
			a.abs = 1;
			a.neg = 0;
		}
		Emit1(op == RSX_BI_ABS ? "MOV" : op == RSX_BI_FLOOR ? "FLR" : op == RSX_BI_FRAC ? "FRC" :
			  op == RSX_BI_SATURATE ? "MOV_SAT" : "SSG", d, a, SL_DEST);
		Release(&a);
		return;
	case RSX_BI_LIT:
		if(G.fp) {
			/* the fragment LIT gave wrong results on the hardware, and the reference compiler never
			   uses it: MAX, LG2 and MUL make (x, x, p, p), x = max(n.l, 0) and p = m * log2(max(n.h, 0)),
			   and LIF writes (1, x, x > 0 ? 2^p : 0, 1) from it (taking x from x, 2^p from w) */
			static const float zero = 0.0f;
			expr *w = LastScalarElement(args[0]);
			Operand m;

			/* the exponent read where it is, not copied next to x and y */
			a = GenSparseOperand(args[0], w ? 3 << 2 : 1 << 2);
			m = w ? Gen(w) : a;
			t = NewTemp();
			td = DestTemp(t, 2);
			b = a;
			b.len = 2;
			b.owned = 0;
			Emit2("MAX", &td, b, OpConst(&zero, 1), SL_DEST);
			t1 = OpTemp(t, 1);
			t1.swz[0] = 1;
			td = DestTemp(t, 1);
			td.comp[0] = 1;
			Emit1("LG2", &td, t1, SL_SCALAR);
			Emit2("MUL", &td, t1, Elem1(m, w ? 0 : 3), SL_DEST);
			if(w)
				Release(&m);
			Release(&a);
			t1 = OpTemp(t, 4);
			t1.swz[1] = 0;
			t1.swz[2] = t1.swz[3] = 1;
			Emit1("LIF", d, t1, SL_NATURAL);
			Release(&t1);
			return;
		}
		a = GenSparseOperand(args[0], 1 << 2);	/* LIT does not read z */
		Emit1("LIT", d, a, SL_NATURAL);
		Release(&a);
		return;
	case RSX_BI_TEX:
	case RSX_BI_TEXLOD:
	case RSX_BI_TEXBIAS:
	case RSX_BI_TEXPROJ:
		v = Resolve(PlainRef(args[0]));
		while(v && v->subst)
			v = Resolve(PlainRef(v->subst));
		if(!v || v->cls != VC_SAMPLER) {
			NotYet("texture lookup with a sampler that is not a uniform parameter");
			return;
		}
		kind = LookupKind(e);
		if(!v->samplerKind)
			v->samplerKind = GetBase(v->type) == TYPE_BASE_SAMPLER ? kind : GetBase(v->type);
		if(v->samplerKind != kind) {
			SemanticError(CurLoc(), ERROR_SSS_SAMPLER_TWO_KINDS, GetAtomString(atable, (v->member ? v->member : v->sym)->name),
						  GetBaseTypeNameString(v->samplerKind), GetBaseTypeNameString(kind));
			G.failed = 1;
			return;
		}
		if(!G.fp) {
			GenVpLookup(op, v, kind, args[1], d);
			return;
		}
		if(v->homeIndex >= 0 && v->homeIndex < RSX_FP_MAX_TEXUNITS)
			G.texTarget[v->homeIndex] = kind;
		n = TypeLen(e->common.type);
		if(n < 4) {
			/* f1tex2D .. f3tex2D (TypedLookup): n elements, the lookup's first n components,
			   computed where they go or into a temp moved there ("TEXR R0.x; MOVR R0, R0.x") */
			for(i = 0; i < d->len && d->len <= n && (d->comp[i] < 0 || d->comp[i] == i); i++)
				;
			if(i < d->len) {
				t = NewTemp();
				td = DestTemp(t, n);
				GenBuiltin(e, &td);
				a = OpTemp(t, d->len);
				for(i = 0; i < d->len; i++)
					a.swz[i] = n == 1 ? 0 : i;
				Emit1("MOV", d, a, SL_DEST);
				Release(&a);
				return;
			}
		}
		fixedName = IsTypeBase(e->common.type, TYPE_BASE_FIXED);	/* x4tex2D: TEXX */
		prec = G.prec;
		G.prec = 0;		/* coordinates copied (Legalize) keep their precision, whatever the value's */
		if(op == RSX_BI_TEX && args[3]) {
			GenGradLookup(v, args[1], args[2], args[3], d, fixedName ? "TXDX" : "TXD");
			G.prec = prec;
			return;
		}
		a = Gen(args[1]);
		{
			/* The coordinate is read as it comes: TXP divides by its last element (SL_NATURAL
			   repeats that into w), TXB and TXL also read the bias or level as a second source,
			   the coordinate's w. */
			Operand s2[2];

			s2[0] = a;
			s2[1] = Elem1(a, a.len - 1);
			static const char *names[2][4] = { { "TEX", "TXP", "TXL", "TXB" }, { "TEXX", "TXPX", "TXLX", "TXBX" } };

			EmitInsn(names[fixedName][op == RSX_BI_TEX ? 0 : op == RSX_BI_TEXPROJ ? 1 : op == RSX_BI_TEXLOD ? 2 : 3],
					 d, op == RSX_BI_TEXLOD || op == RSX_BI_TEXBIAS ? 2 : 1, s2, SL_NATURAL, v->homeIndex);
		}
		Release(&a);
		G.prec = prec;
		return;
	default:
		NotYet(GetAtomString(atable, f->name));
		return;
	}
}

/* Was el (a variable forwarded by ForwardOutputs) already computed into exactly d? */
static int InPlace(expr *el, const Dest *d)
{
	VarInfo *v = Resolve(PlainRef(el));
	int i;

	if(!v || v->subst || !v->hasHome || v->homeKind != RK_OUTPUT)
		return 0;
	if(d->kind != RK_OUTPUT || d->index != v->homeIndex || d->ccTest || d->cond)
		return 0;
	for(i = 0; i < d->len; i++) {
		if(d->comp[i] != v->homeComp + i)
			return 0;
	}
	return 1;
}

static int SameRegister(const Operand *a, const Operand *b)
{
	return a->kind == b->kind && a->index == b->index && a->neg == b->neg && a->abs == b->abs &&
		   a->rel == b->rel && (!a->rel || a->addrComp == b->addrComp);
}

/* e without conversions that need no code ("(float3) (a > b)": the comparison), else e. */
static expr *FreeCastArg(expr *e)
{
	while(e->common.kind == UNARY_N && (e->un.op == CAST_CS_OP || e->un.op == CAST_CV_OP) && !CastNeedsCode(e) &&
		  TypeLen(e->un.arg->common.type) == TypeLen(e->common.type))
		e = e->un.arg;
	return e;
}

static void GenIntoUnsubst(expr *e, Dest *d);

/*
 * Fragment programs: a vector of like choices between constants, "float2(x >= 0 ? 1 : -1,
 * y >= 0 ? 1 : -1)", is one choice of vectors, "float2(x, y) >= 0 ? float2(1, 1) :
 * float2(-1, -1)": one MOVC sets an element of CC for each ("MOVC RC.xy, R1.yz", as the
 * reference compiler), where one element of CC each would be set and tested in turn. Returns 0
 * where e is not such a vector.
 */
static int GenCondCtor(expr *e, Dest *d)
{
	expr *l, *el, *c, *x[4];
	float a[4], b[4], v[4];
	int m = 0, i, cond = -1, ci, zr;
	Operand o[4], xo;
	Dest dc;

	if(!G.fp || d->cond || d->ccTest || d->sat || d->scale)
		return 0;
	for(l = e->un.arg; l; l = l->bin.right) {
		el = Unsubst(l->bin.left);
		if(m == 4 || TypeLen(el->common.type) != 1 || el->common.kind != TRINARY_N ||
		   (el->tri.op != COND_OP && el->tri.op != COND_SV_OP) || ConstEval(el->tri.arg2, v) != 1)
			return 0;
		a[m] = v[0];
		if(ConstEval(el->tri.arg3, v) != 1)
			return 0;
		b[m] = v[0];
		c = Unsubst(el->tri.arg1);
		if(!CompareOp(c) || TypeLen(c->common.type) != 1)
			return 0;
		if((zr = IsZeroConst(c->bin.right)) != 0)
			ci = CompareCond(CompareOp(c));
		else if(IsZeroConst(c->bin.left))
			ci = MirrorCond(CompareCond(CompareOp(c)));
		else
			return 0;
		if(cond >= 0 && ci != cond)
			return 0;
		cond = ci;
		x[m++] = zr ? c->bin.left : c->bin.right;
	}
	if(m < 2 || m != d->len)
		return 0;
	/* the tested values: one operand where they are elements of one register, else a temp */
	for(i = 0; i < m; i++) {
		o[i] = Gen(x[i]);
		if(o[i].len != 1) {
			Internal("conditional constructor element");
			return 1;
		}
	}
	for(i = 1; i < m && !o[i].owned && !o[0].owned && o[i].kind != RK_NONE && SameRegister(&o[0], &o[i]); i++)
		;
	if(i == m && !o[0].owned && o[0].kind != RK_NONE && o[0].kind != RK_ADDR && !o[0].rel) {
		xo = o[0];
		for(i = 1; i < m; i++)
			xo.swz[i] = o[i].swz[0];
		xo.len = m;
	} else {
		int t = NewTemp();

		for(i = 0; i < m; i++) {
			Dest td = DestTemp(t, 1);

			td.comp[0] = i;
			Emit1("MOV", &td, o[i], SL_DEST);
			Release(&o[i]);
		}
		xo = OpTemp(t, m);
	}
	SetCC(xo);
	Release(&xo);
	G.ccCond = cond;
	Emit1("MOV", d, OpConst(b, m), SL_DEST);
	dc = CondDest(*d, m);
	Emit1("MOV", &dc, OpConst(a, m), SL_DEST);
	return 1;
}

static void GenVectorConstructor(expr *e, Dest *d)
{
	expr *l, *el;
	Dest sub, pd[4], cd;
	Operand o, po[4];
	float val[4], cv[4], cval[4];
	int pos = 0, n, i, j, cstart = -1, cn = 0, np = 0;

	if(GenCondCtor(e, d))
		return;
	/* the constant elements, all written by one MOV at the end ("float4(0, h, 0, 0)": MOV
	   R1.xzw, 0, as the reference compiler) */
	cd = *d;
	cd.len = 0;

	for(l = e->un.arg; ; l = l->bin.right) {
		el = l ? l->bin.left : NULL;
		if(el && cn < 4 && (n = ConstEval(el, cv)) > 0 && cn + n <= 4 &&
		   TypeLen(el->common.type) == n) {	/* collect runs of constant elements */
			for(i = 0; i < n; i++)
				val[cn + i] = cv[i];
			if(cstart < 0)
				cstart = pos;
			cn += n;
			pos += n;
			continue;
		}
		if(cn > 0) {
			for(i = 0; i < cn; i++) {		/* skipped components are not written */
				if(d->comp[cstart + i] >= 0) {
					cval[cd.len] = val[i];
					cd.comp[cd.len++] = d->comp[cstart + i];
				}
			}
			cn = 0;
			cstart = -1;
		}
		if(!el)
			break;
		n = TypeLen(el->common.type);
		if(n < 1 || pos + n > 4) {
			Internal("vector constructor element");
			return;
		}
		sub = *d;
		sub.len = n;
		for(i = 0; i < 4; i++)
			sub.comp[i] = i < n ? d->comp[pos + i] : -1;
		pos += n;
		if(InPlace(el, &sub))
			continue;
		if(IsOpNode(FreeCastArg(el))) {
			GenInto(el, &sub);
			continue;
		}
		if(PlainRef(el) && IsOpNode(FreeCastArg(Unsubst(el)))) {		/* forwarded (ForwardIntoCtor) */
			VarInfo *x = Resolve(PlainRef(el)), *v;

			while(n == 1 && pos < 4 && l->bin.right && (v = PlainRef(l->bin.right->bin.left)) != NULL &&
				  Resolve(v) == x) {
				sub.comp[sub.len++] = d->comp[pos++];	/* the same value: one write */
				l = l->bin.right;
			}
			GenIntoUnsubst(el, &sub);
			continue;
		}
		/* elements read from one register become one MOV ("float4(v.x, v.x, v.y, w)") */
		o = Gen(el);
		if(o.owned || o.kind == RK_NONE) {
			Emit1("MOV", &sub, o, SL_DEST);
			Release(&o);
			continue;
		}
		for(j = 0; j < np && !SameRegister(&po[j], &o); j++)
			;
		if(j == np) {
			po[np] = o;
			po[np].len = 0;
			pd[np] = sub;
			pd[np].len = 0;
			np++;
		}
		for(i = 0; i < n; i++) {
			pd[j].comp[pd[j].len++] = sub.comp[i];
			po[j].swz[po[j].len++] = o.swz[i];
		}
	}
	if(cd.len > 0) {
		for(i = cd.len; i < 4; i++)
			cd.comp[i] = -1;
		Emit1("MOV", &cd, OpConst(cval, cd.len), SL_DEST);
	}
	for(j = 0; j < np; j++)
		Emit1("MOV", &pd[j], po[j], SL_DEST);
}

/*
 * The operand of an instruction that does not read the components in skip, for a vector
 * constructor ("float4(x, y, 0, w)" for LIT, which ignores z; the coordinate and level of a 2D
 * TXL, which ignores z): elements read from one register need no code ("LIT R0, v[8].xyxz"),
 * otherwise the vector is built in a temp without them. Skipped components read as another.
 */
/* The components of temp t that variables live at the current statement take. */
static int TempCompsTaken(int t)
{
	VarInfo *v;
	int mask = 0, len;

	for(v = G.vars; v; v = v->next) {
		if(v->alias || v->subst || !v->hasHome || v->homeKind != RK_TEMP || v->first > G.cur || G.cur > v->last ||
		   t < v->homeIndex || t >= v->homeIndex + (v->nregs > 0 ? v->nregs : 1))
			continue;
		len = v->homeLen ? v->homeLen : TypeLen(v->type);
		if(v->nregs > 1 || len < 1 || len > 4)
			return 15;
		mask |= ((1 << len) - 1) << v->homeComp;
	}
	return mask & 15;
}

/*
 * "float4(uv, 0, 0)" for a lookup, with uv a variable in a temp: the constants written to
 * components of uv's register no live variable takes ("MOV R0.z, 0; TXL R1, R0.xyxz", as the
 * reference compiler), instead of uv copied to another temp with them. NONE if they do not fit.
 */
static Operand SparseInPlace(expr **el, const int *at, int n, int skip)
{
	Operand o, r, none;
	Dest cd;
	float cv[4], val[4];
	int i, j, k, c, len, var = -1, free, nval = 0, valComp[4];

	none.kind = RK_NONE;
	for(i = 0; i < n; i++) {
		len = TypeLen(el[i]->common.type);
		if(!((((1 << len) - 1) << at[i]) & ~skip & 15))
			continue;
		if(ConstEval(el[i], cv) == len)
			continue;
		if(var >= 0)
			return none;
		var = i;
	}
	if(var < 0 || !PlainRef(Unsubst(el[var])))
		return none;
	o = Gen(el[var]);
	if(o.kind != RK_TEMP || o.owned || o.neg || o.abs || o.rel) {
		Release(&o);
		return none;
	}
	free = ~TempCompsTaken(o.index) & 15;
	r = o;
	r.len = 4;
	for(i = 0; i < n; i++) {
		len = TypeLen(el[i]->common.type);
		if(i == var) {
			for(k = 0; k < len; k++)
				r.swz[at[i] + k] = o.swz[o.len == 1 ? 0 : k];
			continue;
		}
		ConstEval(el[i], cv);
		for(k = 0; k < len; k++) {
			c = at[i] + k;
			if((skip >> c) & 1)
				continue;
			for(j = 0; j < nval && val[j] != cv[k]; j++)
				;
			if(j == nval) {				/* a new value: the next free component */
				int f;

				for(f = 0; f < 4 && !((free >> f) & 1); f++)
					;
				if(f == 4)
					return none;
				free &= ~(1 << f);
				val[nval] = cv[k];
				valComp[nval++] = f;
			}
			r.swz[c] = valComp[j];
		}
	}
	for(i = 0; i < nval; i++) {
		cd = DestTemp(o.index, 1);
		cd.comp[0] = valComp[i];
		Emit1("MOV", &cd, OpConst(&val[i], 1), SL_DEST);
	}
	for(c = 0; c < 4; c++) {
		if((skip >> c) & 1)
			r.swz[c] = r.swz[0];
	}
	return r;
}

/* The scalar last element of a four-element constructor ("float4(x, y, 0, w)"), or NULL. */
static expr *LastScalarElement(expr *e)
{
	expr *x = Unsubst(e), *l;

	if(x->common.kind != UNARY_N || x->un.op != VECTOR_V_OP || TypeLen(x->common.type) != 4)
		return NULL;
	for(l = x->un.arg; l && l->bin.right; l = l->bin.right)
		;
	return l && TypeLen(l->bin.left->common.type) == 1 ? l->bin.left : NULL;
}

static Operand GenSparseOperand(expr *e, int skip)
{
	expr *x = Unsubst(e), *l, *el[4];
	Operand o[4], r;
	Dest td;
	int n = 0, pos = 0, i, k, len, t, at[4], ok = 1, first = -1;

	if(x->common.kind != UNARY_N || x->un.op != VECTOR_V_OP || TypeLen(x->common.type) != 4)
		return Gen(e);
	for(l = x->un.arg; l; l = l->bin.right) {
		len = TypeLen(l->bin.left->common.type);
		if(n == 4 || len < 1 || pos + len > 4)
			return Gen(e);
		at[n] = pos;
		el[n++] = l->bin.left;
		pos += len;
	}
	/* elements read from one register, none computed: a swizzle of it */
	for(i = 0; i < n; i++) {
		o[i].kind = RK_NONE;
		len = TypeLen(el[i]->common.type);
		if((((1 << len) - 1) << at[i]) & ~skip & 15 && IsOpNode(Unsubst(el[i])))
			ok = 0;
	}
	r.kind = RK_NONE;
	for(i = 0; ok && i < n; i++) {
		len = TypeLen(el[i]->common.type);
		if(!((((1 << len) - 1) << at[i]) & ~skip & 15))
			continue;
		o[i] = Gen(el[i]);
		if(o[i].owned || o[i].kind == RK_NONE || o[i].neg || o[i].abs ||
		   (r.kind != RK_NONE && !SameRegister(&r, &o[i]))) {
			ok = 0;
			break;
		}
		if(r.kind == RK_NONE)
			r = o[i];
		for(k = 0; k < len; k++) {
			if(!((skip >> (at[i] + k)) & 1)) {
				r.swz[at[i] + k] = o[i].swz[o[i].len == 1 ? 0 : k];
				if(first < 0)
					first = r.swz[at[i] + k];
			}
		}
	}
	if(ok && r.kind != RK_NONE) {
		r.len = 4;
		for(i = 0; i < 4; i++) {
			if((skip >> i) & 1)
				r.swz[i] = first;
		}
		return r;
	}
	for(i = 0; i < n; i++) {
		if(o[i].kind != RK_NONE)
			Release(&o[i]);
	}
	r = SparseInPlace(el, at, n, skip);
	if(r.kind != RK_NONE)
		return r;
	t = NewTemp();
	td = DestTemp(t, 4);
	for(i = 0; i < 4; i++) {
		if((skip >> i) & 1)
			td.comp[i] = -1;
	}
	GenVectorConstructor(x, &td);
	r = OpTemp(t, 4);
	for(i = 0; i < 4; i++) {
		if((skip >> i) & 1)
			r.swz[i] = 0;
	}
	return r;
}

/* c ? a : b, as CC-conditional moves. */
static void GenCond(expr *e, Dest *d)
{
	Operand a, b;
	Dest dc;
	int n;

	if(d->cond) {				/* two conditions: compute into a temp first */
		a = Gen(e);
		Emit1("MOV", d, a, SL_DEST);
		Release(&a);
		return;
	}
	if(!d->ccTest && !d->sat && !d->scale && (IsOpNode(e->tri.arg3) || IsOpNode(e->tri.arg2))) {
		/* "c ? a : b * 2": one side computed straight into d, the other moved over it where the
		   condition says so (d is none of e's inputs: WritesDestTwice). The condition is set
		   after that side's code, which may use CC itself. */
		int k = IsOpNode(e->tri.arg3) ? 3 : 2;

		a = Gen(k == 3 ? e->tri.arg2 : e->tri.arg3);
		GenInto(k == 3 ? e->tri.arg3 : e->tri.arg2, d);
		n = GenCC(e->tri.arg1);
		if(k == 2)
			G.ccCond = InverseCond(G.ccCond);
		dc = CondDest(*d, n);
		Emit1("MOV", &dc, a, SL_DEST);
		Release(&a);
		return;
	}
	a = Gen(e->tri.arg2);
	b = Gen(e->tri.arg3);
	n = GenCC(e->tri.arg1);
	Emit1("MOV", d, b, SL_DEST);
	dc = CondDest(*d, n);
	Emit1("MOV", &dc, a, SL_DEST);
	Release(&a);
	Release(&b);
}

/* The input operand a copied to a temporary: X precision cuts what it reads from a register, not
   what is interpolated, a copy ("MOVX H0, f[TEX0]", as the console showed) no more than arithmetic. */
static Operand InputInTemp(Operand a, int inPrec)
{
	int t = NewTemp(), i, prec = G.prec;
	Dest td = DestTemp(t, a.len);
	Operand o = a;

	o.neg = o.abs = 0;
	G.prec = inPrec;
	Emit1("MOV", &td, o, SL_DEST);
	G.prec = prec;
	Release(&a);
	o = OpTemp(t, a.len);
	o.neg = a.neg;
	o.abs = a.abs;
	for(i = a.len; i < 4; i++)
		o.swz[i] = o.swz[a.len - 1];
	return o;
}

static void GenCast(expr *e, Dest *d)
{
	Operand a, f, s;
	Dest td;
	float zero = 0.0f;
	int to = SUBOP_GET_T2(e->un.subop), t1, t2, n, own = 0;

	if(IsFixedCut(e)) {		/* what computes the operand does it in X precision, else a MOVX */
		td = *d;
		if(td.prec < 2)
			td.prec = 2;
		if(IsOpNode(Unsubst(e->un.arg)) && !IsTexLookup(Unsubst(e->un.arg)) && !d->ccTest) {
			GenIntoUnsubst(e->un.arg, &td);
			return;
		}
		if(IsTexLookup(Unsubst(e->un.arg)) && d->kind == RK_TEMP && !d->ccTest && !d->cond && !d->sat && !d->scale) {
			/* in place: the lookup's result stays for the instructions reading it, which may do
			   the cutting (ForwardMovesFp) */
			td.prec = 0;
			GenIntoUnsubst(e->un.arg, &td);
			a = OpTemp(d->index, d->len);
			own = 1;
			for(t1 = 0; t1 < 4; t1++)
				a.swz[t1] = (unsigned char) (t1 < d->len && d->comp[t1] >= 0 ? d->comp[t1] : 0);
			td.prec = 2;
		} else {
			a = Gen(e->un.arg);
		}
		t2 = G.fixedSrc;
		G.fixedSrc = 0;
		Emit1("MOV", &td, a, SL_DEST);
		G.fixedSrc = t2;
		if(!own)		/* (the destination is not ours to free) */
			Release(&a);
		return;
	}
	a = Gen(e->un.arg);
	if(to == TYPE_BASE_BOOLEAN) {
		Emit2("SNE", d, a, OpConst(&zero, 1), SL_DEST);
		Release(&a);
		return;
	}
	n = a.len;										/* float to int: sign(x) * floor(|x|) */
	if(G.fp) {			/* no SSG: floor(|x|), negated where x < 0 */
		t1 = NewTemp();
		f = a;
		f.abs = 1;
		f.neg = 0;
		td = DestTemp(t1, n);
		Emit1("FLR", &td, f, SL_DEST);
		f = OpTemp(t1, n);
		if(d->cond || d->ccTest) {		/* two writes: the second must not be conditional twice */
			t2 = NewTemp();
			td = DestTemp(t2, n);
		} else {
			t2 = -1;
			td = *d;
		}
		SetCC(a);
		Emit1("MOV", &td, f, SL_DEST);
		G.ccCond = CC_LT;
		td = CondDest(td, n);
		f.neg = 1;
		Emit1("MOV", &td, f, SL_DEST);
		Release(&a);
		Release(&f);
		if(t2 >= 0) {
			s = OpTemp(t2, n);
			Emit1("MOV", d, s, SL_DEST);
			Release(&s);
		}
		return;
	}
	t1 = NewTemp();
	t2 = NewTemp();
	f = a;
	f.abs = 1;
	f.neg = 0;
	td = DestTemp(t1, n);
	Emit1("FLR", &td, f, SL_DEST);
	td = DestTemp(t2, n);
	Emit1("SSG", &td, a, SL_DEST);
	f = OpTemp(t1, n);
	s = OpTemp(t2, n);
	Emit2("MUL", d, f, s, SL_DEST);
	Release(&a);
	Release(&f);
	Release(&s);
}

/*
 * "a % b", b a literal (see ModuloConstant), ints: |a| % |b| with the sign of a, a read once.
 * |b| a power of two: |b| * frac(|a| / |b|), exact; otherwise |a| - |b| * floor(|a| * r), r the
 * reciprocal rounded up one ulp (see IntDivisionByConstant), vertex programs always. The sign:
 * fragment programs negate where a < 0 (the CC set from a), as the conversion to int does;
 * vertex programs multiply by SSG a. The reference compiler's b * frac(a / b) is right only for a >= 0 and a power of two.
 */
static int ModuloConstant(expr *b, float *val);

static void GenModulo(expr *e, Dest *d)
{
	Operand a, f, t, s;
	Dest td;
	float bv[4], k[4], m[4], nm[4];
	int i, n, nb, pow2 = 1, t1, t2, e2;

	nb = ModuloConstant(e->bin.right, bv);
	a = Gen(e->bin.left);
	n = a.len;
	for(i = 0; i < n; i++) {
		m[i] = fabsf(bv[nb == 1 ? 0 : i]);
		nm[i] = -m[i];
		k[i] = 1.0f / m[i];
		if(frexpf(m[i], &e2) != 0.5f)
			pow2 = 0;
	}
	if(!G.fp)
		pow2 = 0;	/* SSG for the sign: the floor form is an instruction shorter, exact as well */
	if(!pow2)
		for(i = 0; i < n; i++)
			k[i] = nextafterf(k[i], INFINITY);
	t1 = NewTemp();
	f = a;
	f.abs = 1;
	f.neg = 0;
	td = DestTemp(t1, n);
	Emit2("MUL", &td, f, OpConst(k, n), SL_DEST);		/* |a| / |b| */
	t = OpTemp(t1, n);
	t.owned = 0;
	if(pow2) {
		Emit1("FRC", &td, t, SL_DEST);
	} else {
		Emit1("FLR", &td, t, SL_DEST);
		t.neg = 1;
		Emit3("MAD", &td, t, OpConst(m, n), f);			/* |a| - |b| * floor */
		t.neg = 0;
		for(i = 0; i < n; i++) {
			m[i] = 1.0f;
			nm[i] = -1.0f;
		}
	}
	if(!G.fp) {
		t2 = NewTemp();
		td = DestTemp(t2, n);
		Emit1("SSG", &td, a, SL_DEST);
		s = OpTemp(t2, n);
		Emit2("MUL", d, t, s, SL_DEST);
		Release(&s);
	} else {
		if(d->cond || d->ccTest) {		/* two writes: the second must not be conditional twice */
			t2 = NewTemp();
			td = DestTemp(t2, n);
		} else {
			t2 = -1;
			td = *d;
		}
		SetCC(a);
		if(pow2)
			Emit2("MUL", &td, t, OpConst(m, n), SL_DEST);
		else
			Emit1("MOV", &td, t, SL_DEST);
		G.ccCond = CC_LT;
		td = CondDest(td, n);
		if(pow2) {
			Emit2("MUL", &td, t, OpConst(nm, n), SL_DEST);
		} else {
			t.neg = 1;
			Emit1("MOV", &td, t, SL_DEST);
			t.neg = 0;
		}
		if(t2 >= 0) {
			s = OpTemp(t2, n);
			Emit1("MOV", d, s, SL_DEST);
			Release(&s);
		}
	}
	t.owned = 1;
	Release(&t);
	Release(&a);
}

/* Evaluates an instruction-producing expression with its final result written to d. */
static void GenOp(expr *e, Dest *d)
{
	Operand a;
	float zero = 0.0f;

	switch(e->common.kind) {
	case UNARY_N:
		switch(e->un.op) {
		case VECTOR_V_OP:
			GenVectorConstructor(e, d);
			return;
		case CAST_CS_OP: case CAST_CV_OP:
			GenCast(e, d);
			return;
		case BNOT_OP: case BNOT_V_OP:
			a = Gen(e->un.arg);
			Emit2("SEQ", d, a, OpConst(&zero, 1), SL_DEST);
			Release(&a);
			return;
		default:
			NotYetOp("operator", e->un.op);
			return;
		}
	case BINARY_N:
		switch(e->bin.op) {
		case MUL_OP: case MUL_V_OP: case MUL_SV_OP: case MUL_VS_OP:
			if(GenByOne(e, d) || GenScaled(e, d) || GenDivSq(e, d) || GenMulRcp(e, d) ||
			   GenOneMinusMul(e, d))
				return;
			GenCompare(e, d, "MUL");
			return;
		case BAND_OP: case BAND_V_OP: case BAND_SV_OP: case BAND_VS_OP:
			GenCompare(e, d, "MUL");
			return;
		case BOR_OP: case BOR_V_OP: case BOR_SV_OP: case BOR_VS_OP:
			GenCompare(e, d, "MAX");
			return;
		case ADD_OP: case ADD_V_OP: case ADD_SV_OP: case ADD_VS_OP:
			GenAddSub(e, d, 0);
			return;
		case SUB_OP: case SUB_V_OP: case SUB_SV_OP: case SUB_VS_OP:
			GenAddSub(e, d, 1);
			return;
		case DIV_OP: case DIV_V_OP: case DIV_SV_OP: case DIV_VS_OP:
			if(GenByOne(e, d) || GenScaled(e, d))
				return;
			GenDiv(e, d);
			return;
		case MOD_OP: case MOD_V_OP:		/* by a literal: the others are expanded (ExpandModulo) */
			GenModulo(e, d);
			return;
		case LT_OP: case LT_V_OP: case LT_SV_OP: case LT_VS_OP:
			GenCompare(e, d, "SLT");
			return;
		case GT_OP: case GT_V_OP: case GT_SV_OP: case GT_VS_OP:
			GenCompare(e, d, "SGT");
			return;
		case LE_OP: case LE_V_OP: case LE_SV_OP: case LE_VS_OP:
			GenCompare(e, d, "SLE");
			return;
		case GE_OP: case GE_V_OP: case GE_SV_OP: case GE_VS_OP:
			GenCompare(e, d, "SGE");
			return;
		case EQ_OP: case EQ_V_OP: case EQ_SV_OP: case EQ_VS_OP:
			GenCompare(e, d, "SEQ");
			return;
		case NE_OP: case NE_V_OP: case NE_SV_OP: case NE_VS_OP:
			GenCompare(e, d, "SNE");
			return;
		case FUN_BUILTIN_OP:
			GenBuiltin(e, d);
			return;
		case FUN_CALL_OP:
			NotYet("call of a function that is not inlined");
			return;
		default:
			NotYetOp("operator", e->bin.op);
			return;
		}
	case TRINARY_N:
		if(e->tri.op == COND_OP || e->tri.op == COND_V_OP || e->tri.op == COND_SV_OP) {
			GenCond(e, d);
			return;
		}
		NotYetOp("operator", e->tri.op);
		return;
	default:
		Internal("unexpected expression kind");
		return;
	}
}

static int SatFoldable(expr *e);
static int ScaleCode(float k);

static void GenIntoNode(expr *e, Dest *d);

static void GenInto(expr *e, Dest *d)
{
	int prec = G.prec, fixedSrc = G.fixedSrc;

	G.prec = PrecOf(e);
	G.fixedSrc = G.prec == 2 && FixedOperands(e);
	GenIntoNode(e, d);
	G.prec = prec;
	G.fixedSrc = fixedSrc;
}

/* GenInto(Unsubst(e), d), errors in what a variable stands for where it was written. */
static void GenIntoUnsubst(expr *e, Dest *d)
{
	SourceLoc *loc = G.loc;
	VarInfo *v;

	for(; (v = PlainRef(e)) != NULL && (v = Resolve(v))->subst; e = v->subst)
		if(v->substLoc)
			G.loc = v->substLoc;
	GenInto(e, d);
	G.loc = loc;
}

static int IsTexLookup(expr *e);

static expr *FreeCastArg(expr *e);

static void GenIntoNode(expr *e, Dest *d)
{
	Operand o;
	float val[4];
	int n;

	if(IsOpNode(e) && (n = ConstEval(e, val)) > 0) {
		Emit1("MOV", d, OpConst(val, n), SL_DEST);
		return;
	}
	if(e->common.kind == UNARY_N && e->un.op == SWIZZLE_Z_OP && IsTexLookup(e->un.arg) && !d->ccTest && !d->prec &&
	   ((n = SUBOP_GET_S2(e->un.subop)) == 0 ? 1 : n) == d->len) {
		/* "tex2D(s, uv).rgb": the lookup written to those components, no copy (not into a half:
		   the MOVH lets it live in an H register) */
		Dest td = *d;
		int i, sw = SUBOP_GET_MASK(e->un.subop);

		if(n == 0)
			n = 1;			/* ".x": a scalar */
		for(i = 0; i < n && ((sw >> (2 * i)) & 3) == i; i++)
			;
		if(i == n) {
			td.len = TypeLen(e->un.arg->common.type);
			for(i = n; i < 4; i++)
				td.comp[i] = -1;
			GenInto(e->un.arg, &td);
			return;
		}
	}
	if(PlainRef(e) && Unsubst(e) != e)
		e = Unsubst(e);		/* "o = d.xxxx; $vout.M = o", "d = a * b + c; $vout.DEPTH = d":
							   what the variable stands for, computed into d */
	if(e->common.kind == UNARY_N && e->un.op == SWIZZLE_Z_OP && SUBOP_GET_MASK(e->un.subop) == 0 &&
	   TypeLen(e->un.arg->common.type) == 1 && IsOpNode(Unsubst(e->un.arg)) && !d->ccTest) {
		/* "dot(a, b).xxxx": the scalar computed into every component, no copy (also a local
		   standing for it: "float d = dot(a, b); return d;", an inlined function's result) */
		GenIntoUnsubst(e->un.arg, d);
		return;
	}
	if(FreeCastArg(e) != e && IsOpNode(FreeCastArg(e))) {
		GenInto(FreeCastArg(e), d);		/* "(float4) (a > b)": SGT into d, no copy */
		return;
	}
	if((d->sat || d->scale) && !(IsOpNode(e) && SatFoldable(e))) {
		o = Gen(e);
		Emit1("MOV", d, o, SL_DEST);	/* MOV_SAT, MOV_D2 */
		Release(&o);
		return;
	}
	if(!d->ccTest && IsOpNode(e)) {
		GenOp(e, d);		/* with d->cond, every write to d is conditional */
	} else {
		o = Gen(e);
		Emit1("MOV", d, o, SL_DEST);
		Release(&o);
	}
}

/***************************************** Assignment ****************************************/

/* The registers and components each element of an lvalue lives in. */
static int GenLValue(expr *e, LVal *lv)
{
	VarInfo *v;
	LVal in;
	Loc l;
	int i, n, idx, mask, len, len2;

	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v->cls != VC_LOCAL && v->cls != VC_OUTPUT) {
			NotYet("assignment to a uniform or varying input");
			return 0;
		}
		if(!v->hasHome) {
			Internal("assigned variable without register");
			return 0;
		}
		n = TypeLen(v->type);
		if(n > 0) {
			lv->len = n;
			for(i = 0; i < n; i++) {
				lv->el[i].kind = v->homeKind;
				lv->el[i].index = v->homeIndex;
				lv->el[i].comp = v->oneElem ? (i == v->oneElem - 1 ? v->homeComp : -1) :
								 v->homeLen && i >= v->homeLen ? -1 : v->homeComp + i;
			}
			return 1;
		}
		if(IsMatrix(v->type, &len, &len2) && v->homeKind == RK_TEMP) {
			lv->len = len * len2;
			for(i = 0; i < lv->len; i++) {
				lv->el[i].kind = RK_TEMP;
				lv->el[i].index = v->homeIndex + i / len;
				lv->el[i].comp = i % len;
			}
			return 1;
		}
		NotYet("assignment to an array or struct as a whole");
		return 0;
	}
	if(e->common.kind == UNARY_N && e->un.op == SWIZZLE_Z_OP) {
		if(!GenLValue(e->un.arg, &in))
			return 0;
		mask = SUBOP_GET_MASK(e->un.subop);
		n = SUBOP_GET_S2(e->un.subop);
		if(n == 0)
			n = 1;
		lv->len = n;
		for(i = 0; i < n; i++)
			lv->el[i] = in.el[in.len == 1 ? 0 : (mask >> (i * 2)) & 3];
		return 1;
	}
	if(e->common.kind == UNARY_N && e->un.op == SWIZMAT_Z_OP) {
		if(!GenLValue(e->un.arg, &in) || !IsMatrix(e->un.arg->common.type, &len, &len2))
			return 0;
		mask = SUBOP_GET_MASK16(e->un.subop);
		n = SUBOP_GET_T2(e->un.subop);
		if(n == 0)
			n = 1;
		lv->len = n;
		for(i = 0; i < n; i++)
			lv->el[i] = in.el[((mask >> (i * 4 + 2)) & 3) * len + ((mask >> (i * 4)) & 3)];
		return 1;
	}
	if(e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP) {
		if(!ConstIndex(e->bin.right, &idx)) {
			NotYet("dynamic array indexing");
			return 0;
		}
		if(TypeLen(e->bin.left->common.type) > 0) {		/* vector[i] */
			if(!GenLValue(e->bin.left, &in))
				return 0;
			lv->len = 1;
			lv->el[0] = in.el[idx & 3];
			return 1;
		}
		if(!GenLoc(e->bin.left, &l))
			return 0;
		if(l.kind != RK_TEMP) {
			NotYet("assignment to a uniform");
			return 0;
		}
		n = TypeLen(e->common.type);
		if(n == 0) {
			NotYet("assignment to a matrix inside an array");
			return 0;
		}
		lv->len = n;
		for(i = 0; i < n; i++) {
			lv->el[i].kind = RK_TEMP;
			lv->el[i].index = l.index + idx * RegsForType(e->common.type);
			lv->el[i].comp = i;
		}
		return 1;
	}
	NotYet("this kind of assignment target");
	return 0;
}

/*
 * The part of an lvalue that lives in one register, as a destination. Elements in other registers
 * are skipped (-1). Returns 0 when there is nothing left; *done tracks handled elements.
 */
static int NextGroup(const LVal *lv, int *done, Dest *d)
{
	int i, first = -1;

	for(i = 0; i < lv->len; i++) {
		if(!(done[i]) && lv->el[i].comp >= 0) {
			first = i;
			break;
		}
	}
	if(first < 0)
		return 0;
	memset(d, 0, sizeof(*d));
	d->kind = lv->el[first].kind;
	d->index = lv->el[first].index;
	d->len = lv->len;
	for(i = 0; i < 4; i++)
		d->comp[i] = -1;
	for(i = 0; i < lv->len && i < 4; i++) {
		if(!done[i] && lv->el[i].comp >= 0 && lv->el[i].kind == d->kind && lv->el[i].index == d->index) {
			d->comp[i] = lv->el[i].comp;
			done[i] = 1;
		}
	}
	return 1;
}

/* lhs = rhs for matrices, row by row; under cond if not NULL ("m@@(c) = X": "mul(X, v)" in an
   IF converted to conditional writes, its parameter copy) */
static void GenMatrixCopy(expr *lhs, expr *rhs, expr *cond)
{
	LVal lv;
	Loc src;
	Operand row;
	Dest d;
	int r, i, len, len2, n = 0;

	if(!GenLValue(lhs, &lv) || !GenLoc(rhs, &src) || !IsMatrix(src.type, &len, &len2))
		return;
	if(cond)
		n = GenCC(cond);
	for(r = 0; r < len2; r++) {
		memset(&row, 0, sizeof(row));
		row.kind = src.kind;
		row.index = src.index + r;
		row.rel = src.rel;
		row.addrComp = src.addrComp;
		row.len = len;
		memset(&d, 0, sizeof(d));
		d.kind = lv.el[r * len].kind;
		d.index = lv.el[r * len].index;
		d.len = len;
		for(i = 0; i < 4; i++) {
			row.swz[i] = i < len ? i : len - 1;
			d.comp[i] = i < len ? lv.el[r * len + i].comp : -1;
		}
		if(cond)
			d = CondDest(d, n);
		Emit1("MOV", &d, row, SL_DEST);
	}
}

/*
 * "$vout.PSIZE = x" as MAX o[6].x, x, 0.125, folded for a constant: point size is kept at least
 * 1/8, as the reference compiler does.
 */
static void GenPointSize(expr *rhs, LVal *lv)
{
	static const float minSize = 0.125f;
	int done[MAX_ELEMS], el;
	Operand o;
	float val;
	Dest d;

	memset(done, 0, sizeof(done));
	if(!NextGroup(lv, done, &d))
		return;
	for(el = 0; el < lv->len && lv->el[el].comp < 0; el++)		/* the element written */
		;
	if(ConstScalar(rhs, &val)) {
		if(!(val >= minSize))
			val = minSize;
		Emit1("MOV", &d, OpConst(&val, 1), SL_DEST);
		return;
	}
	o = Gen(rhs);
	Emit2("MAX", &d, Elem1(o, TypeLen(rhs->common.type) > 1 ? el : 0), OpConst(&minSize, 1), SL_DEST);
	Release(&o);
}

static void GenAssign(expr *e)
{
	expr *lhs = e->bin.left, *rhs = e->bin.right;
	VarInfo *base;
	LVal lv;
	Dest d;
	Operand o;
	int done[MAX_ELEMS], i, mask, groups;

	if(TypeLen(lhs->common.type) == 0) {
		if(IsMatrix(lhs->common.type, &i, &mask))
			GenMatrixCopy(lhs, rhs, NULL);
		else
			NotYet("assignment of arrays or structs as a whole");
		return;
	}
	if(!GenLValue(lhs, &lv))
		return;
	for(; WithoutZero(rhs); rhs = WithoutZero(rhs))
		;
	base = Resolve(LValueBase(lhs));
	if(base && base->pointSize) {
		GenPointSize(rhs, &lv);
		return;
	}
	if(e->bin.op == ASSIGN_MASKED_KV_OP) {
		mask = SUBOP_GET_MASK(e->bin.subop);
		for(i = 0; i < lv.len; i++) {
			if(!(mask & (1 << i)))
				lv.el[i].comp = -1;
		}
	}
	if(G.info[G.cur].deadComps && (base = Resolve(LValueBase(lhs))) != NULL && base->hasHome) {
		/* components overwritten before they are read (FindOverwrittenComps) */
		for(i = 0; i < lv.len; i++) {
			int c = lv.el[i].comp - base->homeComp;

			if(lv.el[i].comp >= 0 && lv.el[i].kind == base->homeKind && lv.el[i].index == base->homeIndex &&
			   c >= 0 && c < 4 && (G.info[G.cur].deadComps >> c) & 1)
				lv.el[i].comp = -1;
		}
	}
	memset(done, 0, sizeof(done));
	groups = 0;
	{
		int tmp[MAX_ELEMS];
		Dest dd;

		memset(tmp, 0, sizeof(tmp));
		while(NextGroup(&lv, tmp, &dd))
			groups++;
	}
	base = Resolve(LValueBase(lhs));
	if(groups == 1 && base && rhs->common.kind == TRINARY_N &&
	   (rhs->tri.op == COND_OP || rhs->tri.op == COND_V_OP || rhs->tri.op == COND_SV_OP) && PlainRef(lhs) &&
	   Resolve(PlainRef(lhs)) == base) {
		/* "x = c ? a : x" (or "c ? x : b"): only the other side written, where the condition says
		   so; x keeps its value elsewhere (a select inside an if kept as a branch) */
		int k = PlainRef(rhs->tri.arg3) && Resolve(PlainRef(rhs->tri.arg3)) == base ? 3 :
				PlainRef(rhs->tri.arg2) && Resolve(PlainRef(rhs->tri.arg2)) == base ? 2 : 0;

		if(k && SameValueType(base->type, rhs->common.type)) {
			Operand a;
			Dest dc;
			int n;

			NextGroup(&lv, done, &d);
			d.prec = PrecOf(lhs);
			if(k == 3 && !d.cond && !d.ccTest && !d.sat && !d.scale &&
			   !(WritesDestTwice(rhs->tri.arg2) && ReadsVar(rhs->tri.arg2, base))) {
				/* computed straight into x, each write under the condition ("SEQC RC, g, 2;
				   MAD R1(NE), ...", as the reference compiler), no temp and MOV */
				d.cond = rhs->tri.arg1;
				if(TypeLen(rhs->tri.arg1->common.type) > 1) {
					d.condVec = 1;
					for(i = 0; i < d.len; i++)
						if(d.comp[i] >= 0)
							d.condSwz[(int) d.comp[i]] = (unsigned char) i;
				}
				GenInto(rhs->tri.arg2, &d);
				return;
			}
			if(!d.cond && !d.ccTest && !d.sat && !d.scale) {
				a = Gen(k == 3 ? rhs->tri.arg2 : rhs->tri.arg3);
				n = GenCC(rhs->tri.arg1);
				if(k == 2)
					G.ccCond = InverseCond(G.ccCond);
				dc = CondDest(d, n);
				Emit1("MOV", &dc, a, SL_DEST);
				Release(&a);
				return;
			}
			memset(done, 0, sizeof(done));
		}
	}
	if(groups == 1 && !(WritesDestTwice(rhs) && base && ReadsVar(rhs, base))) {
		NextGroup(&lv, done, &d);
		d.prec = PrecOf(lhs);
		GenInto(rhs, &d);
		return;
	}
	o = Gen(rhs);
	while(NextGroup(&lv, done, &d)) {
		d.prec = PrecOf(lhs);
		Emit1("MOV", &d, o, SL_DEST);
	}
	Release(&o);
}

static void GenCondAssign(expr *e)
{
	LVal lv;
	Dest d, dc;
	Operand v;
	int done[MAX_ELEMS], n;

	if(e->tri.op == ASSIGN_COND_GEN_OP) {
		if(IsMatrix(e->tri.arg1->common.type, &n, &n) && IsMatrix(e->tri.arg3->common.type, &n, &n))
			GenMatrixCopy(e->tri.arg1, e->tri.arg3, e->tri.arg2);
		else
			NotYet("conditional assignment of structs or matrices");
		return;
	}
	if(!GenLValue(e->tri.arg1, &lv))
		return;
	while(WithoutZero(e->tri.arg3))
		e->tri.arg3 = WithoutZero(e->tri.arg3);
	if(e->tri.op != ASSIGN_COND_V_OP) {
		int tmp[MAX_ELEMS], groups = 0;
		VarInfo *base;

		memset(tmp, 0, sizeof(tmp));
		while(NextGroup(&lv, tmp, &d))
			groups++;
		base = Resolve(LValueBase(e->tri.arg1));
		if(groups == 1 && !(WritesDestTwice(e->tri.arg3) && base && ReadsVar(e->tri.arg3, base))) {
			/* compute the value straight into the variable, each write under the condition */
			memset(done, 0, sizeof(done));
			NextGroup(&lv, done, &d);
			d.cond = e->tri.arg2;
			d.prec = PrecOf(e->tri.arg1);
			GenInto(e->tri.arg3, &d);
			return;
		}
	}
	v = Gen(e->tri.arg3);
	n = GenCC(e->tri.arg2);
	memset(done, 0, sizeof(done));
	while(NextGroup(&lv, done, &d)) {
		d.prec = PrecOf(e->tri.arg1);
		dc = CondDest(d, n);
		Emit1("MOV", &dc, v, SL_DEST);
	}
	Release(&v);
}

/* Sets the condition and swizzle of a fragment instruction that tests CC element 0 (or all n). */
static void FpCond(RsxFpInsn *in, int cond, int n)
{
	int i;

	in->cond = cond;
	for(i = 0; i < 4; i++)
		in->ccSwz[i] = n > 1 ? (i < n ? i : n - 1) : G.ccBase;
}

static const char *CondText(int cond)
{
	static const char *names[] = { "FL", "LT", "EQ", "LE", "GT", "NE", "GE", "TR" };

	return names[cond & 7];
}

/* KIL where CC0 holds G.ccCond (any of the n elements); always if n is 0. */
static void EmitKill(int n)
{
	static const char xyzw[] = "xyzw";
	RsxFpInsn *in;
	char swz[8];
	int i;

	in = NewFpInsn();
	in->op = RSX_FP_KIL;
	in->dst = RSX_FP_NO_DST;
	in->mask = 3;
	FpCond(in, n ? G.ccCond : RSX_FP_COND_TR, n);
	if(n) {
		for(i = 0; i < 4; i++)
			swz[i] = xyzw[in->ccSwz[i]];
		swz[4] = '\0';
		Line("KIL     %s.%s;", CondName(in->cond), n == 1 ? swz + 3 : swz);
	} else {
		Line("KIL     TR;");
	}
	G.fline[G.nfucode - 1] = G.nlines - 1;
	G.kill = 1;
	CountInsn();
}

/* A comparison of an element of a vector with a constant, "v.y > 0.6" (or "0.6 < v.y"). */
typedef struct KillTest_Rec {
	expr *test, *vec;			/* the comparison; the vector */
	int op, comp, done;			/* its operator (vector form, the vector on the left), element */
	float k;
} KillTest;

static int VectorCompareOp(int op, int mirror)
{
	switch(op) {
	case LT_OP: return mirror ? GT_V_OP : LT_V_OP;
	case GT_OP: return mirror ? LT_V_OP : GT_V_OP;
	case LE_OP: return mirror ? GE_V_OP : LE_V_OP;
	case GE_OP: return mirror ? LE_V_OP : GE_V_OP;
	case EQ_OP: return EQ_V_OP;
	case NE_OP: return NE_V_OP;
	default: return 0;
	}
}

static int KillTestOf(expr *e, KillTest *t)
{
	expr *x;
	float k[4];
	int mirror;

	t->test = e;
	t->vec = NULL;
	t->done = 0;
	if(e->common.kind != BINARY_N || !CompareOp(e) || TypeLen(e->common.type) != 1)
		return 0;
	if(ConstEval(e->bin.right, k) == 1) {
		x = Unsubst(e->bin.left);
		mirror = 0;
	} else if(ConstEval(e->bin.left, k) == 1) {
		x = Unsubst(e->bin.right);
		mirror = 1;
	} else {
		return 0;
	}
	if(!(t->op = VectorCompareOp(e->bin.op, mirror)))
		return 0;
	if(x->common.kind == UNARY_N && x->un.op == SWIZZLE_Z_OP && SUBOP_GET_S2(x->un.subop) <= 1) {
		t->vec = x->un.arg;
		t->comp = SUBOP_GET_MASK(x->un.subop) & 3;
	} else if(x->common.kind == BINARY_N && x->bin.op == ARRAY_INDEX_OP && IsVector(x->bin.left->common.type, &mirror) &&
			  ConstIndex(x->bin.right, &t->comp) && t->comp >= 0 && t->comp < mirror) {
		t->vec = x->bin.left;			/* "t[1]" of a vector t */
	} else {
		return 0;
	}
	if(TypeLen(t->vec->common.type) < 2 || !IsFloatLikeBase(GetBase(t->vec->common.type))) {
		t->vec = NULL;
		return 0;
	}
	t->k = k[0];
	return 1;
}

static int SameVector(expr *a, expr *b)
{
	VarInfo *u = PlainRef(a), *v = PlainRef(b);

	if(u && v)
		return Resolve(u) == Resolve(v);
	return a == b;
}

/* The tests of c joined by ||, at most 16. */
static int KillTests(expr *c, KillTest *t, int n)
{
	c = Unsubst(c);
	if(c->common.kind == BINARY_N && c->bin.op == BOR_OP) {
		n = KillTests(c->bin.left, t, n);
		return KillTests(c->bin.right, t, n);
	}
	if(n < 0 || n >= 16)
		return -1;
	KillTestOf(c, &t[n]);
	return n + 1;
}

/*
 * discard: KIL, where the condition holds if it has one (any element of a vector condition).
 * Tests joined by || are killed on one by one; those of elements of one vector against one
 * constant with one operator ("t.x > 0.6 || t.y > 0.6", clip(v) and consecutive discards: see
 * MergeKills) by one vector comparison, "SGTC RC.xy, t, 0.6; KIL NE.xyxx", as the reference
 * compiler does.
 */
static void GenKill(expr *e)
{
	KillTest t[16];
	expr *v, *k, *c;
	float kv[4];
	int nt, i, j, n, mask, used, base;

	if(!e->un.arg) {
		EmitKill(0);
		return;
	}
	if((nt = KillTests(e->un.arg, t, 0)) < 2) {
		EmitKill(GenCC(e->un.arg));
		return;
	}
	for(i = 0; i < nt; i++) {
		if(t[i].done)
			continue;
		t[i].done = 1;
		if(!t[i].vec) {
			EmitKill(GenCC(t[i].test));
			continue;
		}
		n = 1;
		mask = t[i].comp;
		used = 1 << t[i].comp;
		for(j = i + 1; j < nt && n < 4; j++) {
			if(t[j].done || !t[j].vec || t[j].op != t[i].op || t[j].k != t[i].k ||
			   (used >> t[j].comp) & 1 || !SameVector(t[j].vec, t[i].vec))
				continue;
			t[j].done = 1;
			mask |= t[j].comp << (2 * n);
			used |= 1 << t[j].comp;
			n++;
		}
		if(n == 1) {
			EmitKill(GenCC(t[i].test));
			continue;
		}
		base = GetBase(t[i].vec->common.type);
		v = (expr *) NewUnopSubNode(SWIZZLE_Z_OP, SUBOP_Z(mask, n, TypeLen(t[i].vec->common.type), base), t[i].vec);
		v->un.type = GetStandardType(base, n, 0);
		for(j = 0; j < n; j++)
			kv[j] = t[i].k;
		k = (expr *) NewFConstNodeV(FCONST_V_OP, kv, n, base);
		c = (expr *) NewBinopSubNode(t[i].op, SUBOP_V(n, base), v, k);
		c->bin.type = GetStandardType(TYPE_BASE_BOOLEAN, n, 0);
		EmitKill(GenCC(c));
	}
}

/* Does e read x, looking through the variables uses regenerate (subst)? */
static int ReadsDeep(expr *e, VarInfo *x, int depth)
{
	VarInfo *v;

	if(!e)
		return 0;
	if(depth > 16)
		return 1;
	if((v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		return v == x || (v->subst && ReadsDeep(v->subst, x, depth + 1));
	}
	switch(e->common.kind) {
	case UNARY_N:
		return ReadsDeep(e->un.arg, x, depth + 1);
	case BINARY_N:
		return ReadsDeep(e->bin.left, x, depth + 1) || ReadsDeep(e->bin.right, x, depth + 1);
	case TRINARY_N:
		return ReadsDeep(e->tri.arg1, x, depth + 1) || ReadsDeep(e->tri.arg2, x, depth + 1) ||
			   ReadsDeep(e->tri.arg3, x, depth + 1);
	default:
		return 0;
	}
}

/* The variable an assignment statement writes, or NULL. */
static VarInfo *WrittenVar(expr *e)
{
	expr *l;

	if(!e)
		return NULL;
	if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op))
		l = e->bin.left;
	else if(e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op))
		l = e->tri.arg1;
	else
		return NULL;
	for(;;) {
		if(PlainRef(l))
			return Resolve(PlainRef(l));
		if(l->common.kind == UNARY_N && (l->un.op == SWIZZLE_Z_OP || l->un.op == SWIZMAT_Z_OP))
			l = l->un.arg;
		else if(l->common.kind == BINARY_N && l->bin.op == ARRAY_INDEX_OP)
			l = l->bin.left;
		else
			return NULL;
	}
}

/*
 * Consecutive discards become one, on their conditions joined by ||, for GenKill to test
 * elements of a vector together ("if (t[i] > 0.6) discard;" in an unrolled loop): a discard
 * moves up past assignments to variables its condition does not read. The condition of an if,
 * a local computed just before the discard and read only there, goes into it first.
 */
static void MergeKills(void)
{
	expr *e, *f, *d;
	VarInfo *v;
	int s, t, p;

	for(s = 0; s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(G.removed[s] || G.info[s].kind != SK_STMT || !e || e->common.kind != UNARY_N ||
		   e->un.op != KILL_OP || !e->un.arg || !(v = PlainRef(e->un.arg)))
			continue;
		v = Resolve(v);
		for(p = s - 1; p >= 0 && G.removed[p]; p--)
			;
		if(v->subst || v->alias || v->cls != VC_LOCAL || v->defs != 1 || v->uses != 1 || p < 0 ||
		   v->lastDef != p || G.info[p].kind != SK_STMT || G.info[p].depth != G.info[s].depth ||
		   !(d = StmtExpr(p)) || d->common.kind != BINARY_N || d->bin.op != ASSIGN_OP ||
		   PlainRef(d->bin.left) == NULL || Resolve(PlainRef(d->bin.left)) != v)
			continue;
		e->un.arg = d->bin.right;
		G.removed[p] = 1;
	}
	for(s = 0; s < G.nstmts; s++) {
		e = StmtExpr(s);
		if(G.removed[s] || G.info[s].kind != SK_STMT || !e || e->common.kind != UNARY_N ||
		   e->un.op != KILL_OP || !e->un.arg)
			continue;
		for(t = s + 1; t < G.nstmts; t++) {
			if(G.removed[t])
				continue;
			f = StmtExpr(t);
			if(G.info[t].kind != SK_STMT || G.info[t].depth != G.info[s].depth || !f ||
			   G.stmts[t]->commonst.kind != EXPR_STMT)
				break;
			if(f->common.kind != UNARY_N || f->un.op != KILL_OP) {
				if(!WrittenVar(f))
					break;
				continue;			/* an assignment: the next discard may move up past it */
			}
			if(!f->un.arg)
				break;
			for(p = s + 1; p < t; p++) {
				if(!G.removed[p] && ReadsDeep(f->un.arg, WrittenVar(StmtExpr(p)), 0))
					break;
			}
			if(p < t)
				break;
			e->un.arg = (expr *) NewBinopSubNode(BOR_OP, SUBOP_S(TYPE_BASE_BOOLEAN), e->un.arg, f->un.arg);
			e->un.arg->bin.type = GetStandardType(TYPE_BASE_BOOLEAN, 1, 0);
			G.removed[t] = 1;
		}
	}
}

static RsxFpInsn *EmitFlow(int op)
{
	RsxFpInsn *in = NewFpInsn();

	in->flow = 1;
	G.hasFlow = 1;
	in->op = op;
	in->prec = 1;
	in->mask = 0;
	in->dst = 0;
	CountInsn();
	return in;
}

static void OpenFlow(int isLoop)
{
	if(G.nopen == G.maxopen) {
		G.maxopen = G.maxopen ? G.maxopen * 2 : 8;
		G.open = (FlowOpen *) realloc(G.open, G.maxopen * sizeof(FlowOpen));
	}
	G.open[G.nopen].insn = G.nfucode - 1;
	G.open[G.nopen].isLoop = isLoop;
	G.nopen++;
}

static RsxFpInsn *InnerFlow(int isLoop)
{
	if(!G.nopen || G.open[G.nopen - 1].isLoop != isLoop) {
		Internal("unbalanced flow control");
		return NULL;
	}
	return &G.fucode[G.open[G.nopen - 1].insn];
}

/* A literal pool register of its own holding {count, 0, 1}, the operand of LOOP in the text form */
static int LoopConst(int count)
{
	int r;

	for(r = 0; r < G.npool; r++) {
		if(G.pool[r].n >= 3 && G.pool[r].v[0] == (float) count && G.pool[r].v[1] == 0.0f &&
		   G.pool[r].v[2] == 1.0f)
			return r;
	}
	if(G.npool == G.maxpool) {
		G.maxpool = G.maxpool ? G.maxpool * 2 : 16;
		G.pool = (PoolReg *) realloc(G.pool, G.maxpool * sizeof(PoolReg));
	}
	memset(&G.pool[G.npool], 0, sizeof(G.pool[G.npool]));
	G.pool[G.npool].v[0] = (float) count;
	G.pool[G.npool].v[2] = 1.0f;
	G.pool[G.npool].n = 3;
	return G.npool++;
}

/* A fragment program's loop or if statement part (see FL_*). */
static void GenFlow(int s)
{
	stmt *st = G.stmts[s];
	RsxFpInsn *in;
	int n = 0;

	G.copyValid = 0;
	switch(G.info[s].flow) {
	case FL_LOOP:
		/* the text form names a constant register holding {count, start, step} */
		Line("LOOP    c[%d];", G.firstConst + LoopConst(G.info[s].loopCount));
		in = EmitFlow(RSX_FP_LOOP);
		in->loopCount = G.info[s].loopCount;
		in->loopStep = 1;
		OpenFlow(1);
		break;
	case FL_ENDLOOP:
		Line("ENDLOOP;");
		if((in = InnerFlow(1)) != NULL) {
			in->endTarget = G.nfucode;
			G.nopen--;
		}
		break;
	case FL_BRK:
		if(st->exprst.exp)
			n = GenCC(st->exprst.exp);
		in = EmitFlow(RSX_FP_BRK);
		FpCond(in, !n ? RSX_FP_COND_TR : G.info[s].ifTrue == BR_IF_TRUE ? G.ccCond : InverseCond(G.ccCond), 1);
		if(n)
			Line("BRK     (%s.%c);", CondText(in->cond), "xyzw"[G.ccBase]);
		else
			Line("BRK     (%s);", CondText(in->cond));
		G.fline[G.nfucode - 1] = G.nlines - 1;	/* (its test changes with the condition element) */
		break;
	case FL_IF:
		GenCC(st->exprst.exp);
		Line("IF      %s.%c;", CondName(G.ccCond), "xyzw"[G.ccBase]);
		in = EmitFlow(RSX_FP_IFE);
		G.fline[G.nfucode - 1] = G.nlines - 1;
		FpCond(in, G.ccCond, 1);
		in->elseTarget = -1;
		OpenFlow(0);
		break;
	case FL_ELSE:
		Line("ELSE;");
		if((in = InnerFlow(0)) != NULL)
			in->elseTarget = G.nfucode;
		break;
	case FL_ENDIF:
		Line("ENDIF;");
		if((in = InnerFlow(0)) != NULL) {
			in->endTarget = G.nfucode;
			if(in->elseTarget < 0)
				in->elseTarget = G.nfucode;
			G.nopen--;
		}
		break;
	default:
		break;
	}
}

/* Known constant components: forgotten where control flow joins, set by "x.c = constant". */
static void ForgetConstComps(void)
{
	VarInfo *v;

	for(v = G.vars; v; v = v->next)
		v->kmask = 0;
}

static void NoteConstComps(expr *e)
{
	VarInfo *x;
	LVal lv;
	float val[4];
	int i, n, c, cnd;

	if(!e)
		return;
	cnd = e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op);
	if(!cnd && !(e->common.kind == BINARY_N && IsAssignOp(e->bin.op)))
		return;
	x = Resolve(LValueBase(cnd ? e->tri.arg1 : e->bin.left));
	if(!x)
		return;
	if(x->cls != VC_LOCAL || !x->hasHome || x->homeKind != RK_TEMP || x->nregs != 1 ||
	   !GenLValue(cnd ? e->tri.arg1 : e->bin.left, &lv)) {
		x->kmask = 0;
		return;
	}
	if(cnd || (n = ConstEval(e->bin.right, val)) < 1) {
		/* a value not known: the elements written are no longer known ("r.x += a") */
		for(i = 0; i < lv.len; i++) {
			c = lv.el[i].comp - x->homeComp;
			if(lv.el[i].kind != RK_TEMP || lv.el[i].index != x->homeIndex || c < 0 || c > 3) {
				x->kmask = 0;
				return;
			}
			x->kmask &= ~(1 << c);
		}
		return;
	}
	for(i = 0; i < lv.len; i++) {
		c = lv.el[i].comp - x->homeComp;
		if(lv.el[i].kind != RK_TEMP || lv.el[i].index != x->homeIndex || c < 0 || c > 3) {
			x->kmask = 0;
			return;
		}
		x->kmask |= 1 << c;
		x->kval[c] = val[n == 1 ? 0 : i < n ? i : n - 1];
	}
}

/* Each local e assigns: one more write (wgen), so an address computed from it is not reused. */
static void CountWrites(expr *e)
{
	VarInfo *v;

	if(!e)
		return;
	switch(e->common.kind) {
	case UNARY_N:
		CountWrites(e->un.arg);
		return;
	case BINARY_N:
		if(IsAssignOp(e->bin.op) && (v = LValueBase(e->bin.left)) != NULL)
			Resolve(v)->wgen++;
		CountWrites(e->bin.left);
		CountWrites(e->bin.right);
		return;
	case TRINARY_N:
		if(IsCondAssignOp(e->tri.op) && (v = LValueBase(e->tri.arg1)) != NULL)
			Resolve(v)->wgen++;
		CountWrites(e->tri.arg1);
		CountWrites(e->tri.arg2);
		CountWrites(e->tri.arg3);
		return;
	default:
		return;
	}
}

static void GenStatement(int s)
{
	stmt *st = G.stmts[s];
	expr *e;
	Operand c;

	G.loc = &st->commonst.loc;
	if(G.info[s].kind != SK_STMT || G.info[s].depth > 0)
		ForgetConstComps();
	if(G.info[s].kind == SK_LABEL || (G.fp && G.info[s].kind == SK_BRANCH))
		G.ccValid = G.ccCmpValid = 0;	/* reached from elsewhere, or CC used by the branch */
	if(G.fp && (G.info[s].kind == SK_LABEL || G.info[s].kind == SK_BRANCH)) {
		GenFlow(s);
		return;
	}
	if(G.info[s].kind == SK_LABEL) {
		Line("L%d:", G.info[s].label);
		G.labelInsn[G.info[s].label] = G.nucode;
		memset(G.addrKey, 0, sizeof(G.addrKey));	/* reached from more than one place */
		G.copyValid = 0;
		return;
	}
	if(G.info[s].kind == SK_BRANCH) {
		/* the condition a statement just set may still be in CC ("SGTC R1.x, d, 0" for an if
		   on "any(g)"): tested as it is; after the branch, CC is the branch's */
		G.ccCond = CC_NE;
		if(st->exprst.exp)
			GenCC(st->exprst.exp);
		EmitBranch(G.info[s].label, G.info[s].ifTrue);
		G.ccValid = G.ccCmpValid = 0;
		return;
	}
	switch(st->commonst.kind) {
	case EXPR_STMT:
		e = st->exprst.exp;
		if(!e)
			return;
		if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op))
			GenAssign(e);
		else if(G.fp && e->common.kind == UNARY_N && e->un.op == KILL_OP)
			GenKill(e);
		else if(e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op))
			GenCondAssign(e);
		CountWrites(e);
		if(G.info[s].depth == 0)
			NoteConstComps(e);
		else if(e->common.kind == BINARY_N && e->bin.op == FUN_CALL_OP)
			NotYet("call of a function that is not inlined");
		/* other expression statements have no effect */
		return;
	case WHILE_STMT: case DO_STMT: case FOR_STMT:
		NotYet("loops without a condition");
		return;
	case DISCARD_STMT:
		SemanticError(CurLoc(), ERROR_RSX_VP_DISCARD);
		G.failed = 1;
		return;
	case RETURN_STMT:
		if(st->returnst.exp)
			NotYet("return with a value");
		return;
	default:
		return;
	}
}

/************************************** Driver ************************************************/

static int AddCollected(stmt *st, int kind, int label, int ifTrue)
{
	StmtInfo *in;

	if(G.nstmts == G.maxstmts) {
		G.maxstmts = G.maxstmts ? G.maxstmts * 2 : 256;
		G.stmts = (stmt **) realloc(G.stmts, G.maxstmts * sizeof(stmt *));
		G.info = (StmtInfo *) realloc(G.info, G.maxstmts * sizeof(StmtInfo));
	}
	in = &G.info[G.nstmts];
	in->kind = kind;
	in->label = label;
	in->ifTrue = ifTrue;
	in->depth = G.depth;
	in->loopDepth = G.njumps;
	in->flow = FL_NONE;
	G.stmts[G.nstmts] = st;
	return G.nstmts++;
}

static void CollectStatements(stmt *st);

static int AddLabel(SourceLoc *loc, int label)
{
	return AddCollected((stmt *) NewCommentStmt(loc, ""), SK_LABEL, label, 0);
}

/* A branch; cond is NULL for BR_ALWAYS. */
static int AddBranch(SourceLoc *loc, expr *cond, int label, int when)
{
	return AddCollected((stmt *) NewExprStmt(loc, cond), SK_BRANCH, label, when);
}

/* Does the body of a loop hold a statement of this kind for that loop (not for a loop inside)? */
static int HasJumpKind(stmt *st, int kind)
{
	for(; st; st = st->commonst.next) {
		if(st->commonst.kind == kind)
			return 1;
		if(st->commonst.kind == IF_STMT &&
		   (HasJumpKind(st->ifst.thenstmt, kind) || HasJumpKind(st->ifst.elsestmt, kind)))
			return 1;
		if(st->commonst.kind == BLOCK_STMT && HasJumpKind(st->blockst.body, kind))
			return 1;
	}
	return 0;
}

/* The only statement of st, looking through blocks, if it is a break or continue; else NULL. */
static stmt *LoneJump(stmt *st)
{
	while(st && !st->commonst.next && st->commonst.kind == BLOCK_STMT)
		st = st->blockst.body;
	if(st && !st->commonst.next && (st->commonst.kind == BREAK_STMT || st->commonst.kind == CONTINUE_STMT))
		return st;
	return NULL;
}

/*
 * An if statement that was not flattened (it holds a loop, break or continue) becomes
 *
 *     if(!cond) goto else; then; goto end; else: else-part; end:
 *
 * and "if(cond) break;" (or continue) a single branch to the loop's end (or continue point).
 */
static void CollectIfFp(stmt *st);

static void CollectIf(stmt *st)
{
	SourceLoc *loc = &st->commonst.loc;
	stmt *jump = LoneJump(st->ifst.thenstmt);
	int lelse, lend;

	if(G.fp) {
		CollectIfFp(st);
		return;
	}
	if(jump && !st->ifst.elsestmt && G.njumps) {
		AddBranch(loc, st->ifst.cond, jump->commonst.kind == BREAK_STMT ? G.jumps[G.njumps - 1].brk :
				  G.jumps[G.njumps - 1].cont, BR_IF_TRUE);
		return;
	}
	lelse = G.nlabels++;
	lend = st->ifst.elsestmt ? G.nlabels++ : lelse;
	AddBranch(loc, st->ifst.cond, lelse, BR_IF_FALSE);
	G.depth++;
	CollectStatements(st->ifst.thenstmt);
	if(st->ifst.elsestmt) {
		AddBranch(loc, NULL, lend, BR_ALWAYS);
		AddLabel(loc, lelse);
		CollectStatements(st->ifst.elsestmt);
	}
	G.depth--;
	AddLabel(loc, lend);
}

typedef struct InitValue { Symbol *sym; expr *val; } InitValue;

static expr *SubstInitValue(expr *e, void *arg1, int arg2)
{
	InitValue *iv = (InitValue *) arg1;

	if(e->common.kind == SYMB_N && e->sym.op == VARIABLE_OP && e->sym.symbol == iv->sym)
		return DupExpr(iv->val);
	return e;
}

/* Is cond a constant true, or true once the loop's init ("i = 0;") has run? */
static int ConstFalse(expr *cond)
{
	expr *c = FoldConstants(DupExpr(cond));
	float val[4];

	return c && c->common.kind == CONST_N && ConstValues(c, val) == 1 && val[0] == 0.0f;
}

static int ConstTrue(expr *cond, stmt *init)
{
	InitValue iv;
	expr *c, *e;
	float val[4];

	iv.sym = NULL;
	iv.val = NULL;
	for(; init; init = init->commonst.next) {
		e = init->commonst.kind == EXPR_STMT ? init->exprst.exp : NULL;
		if(!e || e->common.kind != BINARY_N || !IsAssignOp(e->bin.op))
			continue;
		if(e->bin.op == ASSIGN_OP && e->bin.left->common.kind == SYMB_N &&
		   e->bin.right->common.kind == CONST_N) {
			iv.sym = e->bin.left->sym.symbol;
			iv.val = e->bin.right;
		} else if(iv.sym && LValueBase(e->bin.left) && LValueBase(e->bin.left)->sym == iv.sym) {
			iv.sym = NULL;		/* assigned again, from something else */
		}
	}
	c = DupExpr(cond);
	if(iv.sym)
		c = PostApplyToNodes(SubstInitValue, c, &iv, 0);
	c = FoldConstants(c);
	return c && c->common.kind == CONST_N && ConstValues(c, val) == 1 && val[0] != 0.0f;
}

/*
 * A loop that was not unrolled becomes labels and branches on its condition:
 *
 *     init; if(!cond) goto end; top: body; cont: step; if(cond) goto top; end:
 *
 * (a do-while loop: top: body; cont: if(cond) goto top; end:). break goes to end, continue to
 * cont; those labels are placed only when used. The condition is a statement of its own that
 * GenStatement turns into a condition code update and BRI.
 */
/*
 * Fragment programs: "if(cond) break;" is BRK (NE.x), other if statements IFE:
 *
 *     IFE (NE.x) [else, end]; then; [ELSE:] else-part; ENDIF:
 */
static void CollectIfFp(stmt *st)
{
	SourceLoc *loc = &st->commonst.loc;
	stmt *jump = LoneJump(st->ifst.thenstmt);
	int lelse, lend;

	if(jump && !st->ifst.elsestmt && G.njumps) {
		if(jump->commonst.kind == CONTINUE_STMT) {
			G.loc = loc;
			NotYet("continue in a fragment program loop");
			G.failed = 1;
			return;
		}
		G.info[AddBranch(loc, st->ifst.cond, G.jumps[G.njumps - 1].brk, BR_IF_TRUE)].flow = FL_BRK;
		return;
	}
	if(!st->ifst.thenstmt && st->ifst.elsestmt) {
		/* "if (c) { } else s" (a loop's continue removed): "if (!c) s", tested the other way
		   round (GenCC); no IF with nothing in its then part, as the reference compiler */
		unary *u = NewUnopNode(BNOT_OP, st->ifst.cond);

		u->type = st->ifst.cond->common.type;
		st->ifst.cond = (expr *) u;
		st->ifst.thenstmt = st->ifst.elsestmt;
		st->ifst.elsestmt = NULL;
	}
	lelse = G.nlabels++;
	lend = st->ifst.elsestmt ? G.nlabels++ : lelse;
	G.info[AddBranch(loc, st->ifst.cond, lelse, BR_IF_FALSE)].flow = FL_IF;
	G.depth++;
	CollectStatements(st->ifst.thenstmt);
	if(st->ifst.elsestmt) {
		G.info[AddBranch(loc, NULL, lend, BR_ALWAYS)].flow = FL_ELSE;
		AddLabel(loc, lelse);
		CollectStatements(st->ifst.elsestmt);
	}
	G.depth--;
	G.info[AddLabel(loc, lend)].flow = FL_ENDIF;
}

/*
 * Fragment programs: a loop that was not unrolled becomes
 *
 *     init; LOOP {255, 0, 1}; BRK (!cond); body; step; ENDLOOP
 *
 * (a do-while loop tests at the end). break is BRK; continue is not supported. The loop runs
 * at most 255 times.
 */
static void CollectLoopFp(stmt *st, stmt *init, expr *cond, stmt *step, stmt *body)
{
	SourceLoc *loc = &st->commonst.loc;
	int kind = st->commonst.kind, top, end, l;

	if(HasJumpKind(body, CONTINUE_STMT)) {
		G.loc = loc;
		NotYet("continue in a fragment program loop");
		G.failed = 1;
		return;
	}
	CollectStatements(init);
	top = G.nlabels++;
	end = G.nlabels++;
	if(G.nloops == G.maxloops) {
		G.maxloops = G.maxloops ? G.maxloops * 2 : 8;
		G.loops = (LoopInfo *) realloc(G.loops, G.maxloops * sizeof(LoopInfo));
	}
	l = G.nloops++;
	if(G.njumps == G.maxjumps) {
		G.maxjumps = G.maxjumps ? G.maxjumps * 2 : 8;
		G.jumps = (JumpTarget *) realloc(G.jumps, G.maxjumps * sizeof(JumpTarget));
	}
	G.jumps[G.njumps].brk = end;
	G.jumps[G.njumps].cont = -1;
	G.njumps++;
	G.depth++;
	top = AddLabel(loc, top);
	G.info[top].flow = FL_LOOP;
	G.info[top].loopCount = RSX_FP_MAX_LOOP_COUNT;
	if(kind != DO_STMT && !ConstTrue(cond, NULL))
		G.info[AddBranch(loc, DupExpr(cond), end, BR_IF_FALSE)].flow = FL_BRK;
	CollectStatements(body);
	CollectStatements(step);
	if(kind == DO_STMT && ConstFalse(cond))
		G.info[top].loopCount = 1;		/* "do { } while(false)", from unrolling a loop with break */
	else if(kind == DO_STMT && !ConstTrue(cond, NULL))
		G.info[AddBranch(loc, DupExpr(cond), end, BR_IF_FALSE)].flow = FL_BRK;
	G.loops[l].top = top;
	G.loops[l].hasJump = 1;		/* leaves from the middle */
	G.loops[l].bottom = AddBranch(loc, NULL, G.info[top].label, BR_ALWAYS);
	G.info[G.loops[l].bottom].flow = FL_ENDLOOP;
	G.depth--;
	G.njumps--;
	AddLabel(loc, end);
}

static void CollectLoop(stmt *st)
{
	SourceLoc *loc = &st->commonst.loc;
	stmt *init = NULL, *step = NULL, *body;
	expr *cond;
	LoopInfo *L;
	int top, end, cont, kind = st->commonst.kind, l, hasBreak, hasCont;

	if(kind == FOR_STMT) {
		init = st->forst.init;
		cond = st->forst.cond;
		step = st->forst.step;
		body = st->forst.body;
	} else {
		cond = st->whilest.cond;
		body = st->whilest.body;
	}
	if(!cond) {
		AddCollected(st, SK_STMT, 0, 0);		/* reported by GenStatement */
		return;
	}
	if(G.fp) {
		CollectLoopFp(st, init, cond, step, body);
		return;
	}
	hasBreak = HasJumpKind(body, BREAK_STMT);
	hasCont = HasJumpKind(body, CONTINUE_STMT);
	CollectStatements(init);
	top = G.nlabels++;
	end = G.nlabels++;
	cont = hasCont ? G.nlabels++ : -1;
	if(kind != DO_STMT && !ConstTrue(cond, init))	/* no guard when the first test holds */
		AddBranch(loc, DupExpr(cond), end, BR_IF_FALSE);
	if(G.nloops == G.maxloops) {
		G.maxloops = G.maxloops ? G.maxloops * 2 : 8;
		G.loops = (LoopInfo *) realloc(G.loops, G.maxloops * sizeof(LoopInfo));
	}
	l = G.nloops++;
	if(G.njumps == G.maxjumps) {
		G.maxjumps = G.maxjumps ? G.maxjumps * 2 : 8;
		G.jumps = (JumpTarget *) realloc(G.jumps, G.maxjumps * sizeof(JumpTarget));
	}
	G.jumps[G.njumps].brk = end;
	G.jumps[G.njumps].cont = cont;
	G.njumps++;
	G.depth++;
	top = AddLabel(loc, top);
	CollectStatements(body);
	if(hasCont)
		AddLabel(loc, cont);
	CollectStatements(step);
	L = &G.loops[l];
	L->top = top;
	L->hasJump = hasBreak || hasCont;
	L->bottom = ConstTrue(cond, NULL) ? AddBranch(loc, NULL, G.info[top].label, BR_ALWAYS) :
				AddBranch(loc, cond, G.info[top].label, BR_IF_TRUE);
	G.depth--;
	G.njumps--;
	if(kind != DO_STMT || hasBreak)
		AddLabel(loc, end);
}

/****************************** Dynamic indexing of local arrays ******************************/

/*
 * Temporary registers cannot be indexed through A0, so a local array (an initialized array, or a
 * varying array copied element by element from its input registers) indexed by a value only
 * known at run time is lowered before the passes, and so is a const table in a fragment program,
 * whose constants are part of the instructions:
 *
 *     a[i]        ->  i < 1 ? a[0] : i < 2 ? a[1] : ... : a[n - 1]
 *     a[i] = v;   ->  t = v; a[0]@@(i == 0) = t; ... a[n - 1]@@(i == n - 1) = t;
 */

#define RSX_VP_MAX_DYN_LOCAL	64		/* larger local arrays are not lowered */

static Scope *dynScope;
static int dynTemps;

/* Is e "a[i]" with a a local one-dimensional array of scalars or vectors and i not constant? */
static int IsDynLocalIndex(expr *e)
{
	Symbol *s;
	Binding *b;
	Type *t, *el;
	int len;

	if(!e || e->common.kind != BINARY_N || e->bin.op != ARRAY_INDEX_OP)
		return 0;
	if(e->bin.right->common.kind == CONST_N || e->bin.left->common.kind != SYMB_N)
		return 0;
	s = e->bin.left->sym.symbol;
	t = e->bin.left->common.type;
	if(!s || s->kind != VARIABLE_S || (s->details.var.consttable && !G.fp) || !IsArray(t) || IsVector(t, &len))
		return 0;		/* (a vertex program indexes a const table in the constant registers) */
	b = s->details.var.bind;
	if(b && (b->none.properties & BIND_UNIFORM))
		return 0;
	if(s == Cg->theHAL->varyingIn || s == Cg->theHAL->varyingOut)
		return 0;
	el = t->arr.eltype;
	if(!(IsScalar(el) || (IsVector(el, &len) && len <= 4)))
		return 0;
	return t->arr.numels >= 1 && t->arr.numels <= RSX_VP_MAX_DYN_LOCAL;
}

/* a[k]; of a const table the value itself. */
static expr *ElementRef(expr *a, int k)
{
	expr *l;
	int i;

	if(a->common.kind == SYMB_N && a->sym.symbol->kind == VARIABLE_S &&
	   (l = a->sym.symbol->details.var.consttable) != NULL) {
		for(i = 0; l && i < k; i++)
			l = l->bin.right;
		if(l)
			return DupExpr(l->bin.left);
	}
	return NewIndexOperator(Cg->tokenLoc, DupExpr(a), (expr *) NewIConstNode(ICONST_OP, k, TYPE_BASE_INT));
}

static expr *IndexTest(int op, expr *idx, int k)
{
	return NewBinaryComparisonOperator(Cg->tokenLoc, op, 0, DupExpr(idx),
									   (expr *) NewIConstNode(ICONST_OP, k, TYPE_BASE_INT));
}

static expr *LowerDynRead(expr *e, void *arg1, int arg2)
{
	expr *a, *idx, *r;
	int k, n;

	if(!IsDynLocalIndex(e))
		return e;
	a = e->bin.left;
	idx = e->bin.right;
	n = a->common.type->arr.numels;
	r = ElementRef(a, n - 1);
	for(k = n - 2; k >= 0; k--)
		r = NewConditionalOperator(Cg->tokenLoc, IndexTest(LT_OP, idx, k + 1), ElementRef(a, k), r);
	return r;
}

/* Lowers the reads in the indices along an lvalue, not the variable it writes. */
static expr *LowerLValueReads(expr *e)
{
	if(!e)
		return e;
	if(e->common.kind == UNARY_N) {
		e->un.arg = LowerLValueReads(e->un.arg);
	} else if(e->common.kind == BINARY_N) {
		e->bin.left = LowerLValueReads(e->bin.left);
		if(e->bin.op == ARRAY_INDEX_OP)
			e->bin.right = PostApplyToNodes(LowerDynRead, e->bin.right, NULL, 0);
	}
	return e;
}

/* The dynamic local index along an lvalue, or NULL. */
static expr *DynLValueIndex(expr *e)
{
	while(e) {
		if(IsDynLocalIndex(e))
			return e;
		if(e->common.kind == UNARY_N)
			e = e->un.arg;
		else if(e->common.kind == BINARY_N)
			e = e->bin.left;
		else
			return NULL;
	}
	return NULL;
}

/* "lhs = rhs" made conditional on cond, as if statements are (see FlattenIfStatements). */
static expr *MakeConditional(expr *e, expr *cond)
{
	expr *mask, *t;
	int op, subop, m, len, i;

	if(e->common.kind == TRINARY_N) {
		if(e->tri.op == ASSIGN_COND_V_OP) {
			len = SUBOP_GET_S(e->tri.subop);
			e->tri.arg2 = GenBoolAndVec(e->tri.arg2, GenBoolSmear(cond, len), len);
		} else {
			e->tri.arg2 = GenBoolAnd(e->tri.arg2, cond);
		}
		return e;
	}
	subop = e->bin.subop;
	switch(e->bin.op) {
	case ASSIGN_OP:
		op = ASSIGN_COND_OP;
		break;
	case ASSIGN_V_OP:
		op = ASSIGN_COND_SV_OP;
		break;
	case ASSIGN_MASKED_KV_OP:
		m = SUBOP_GET_MASK(subop);
		len = SUBOP_GET_S(subop);
		mask = NULL;
		for(i = 0; i < len; i++, m >>= 1)
			mask = GenExprList(mask, (m & 1) ? DupExpr(cond) : GenBoolConst(0), BooleanType);
		cond = (expr *) NewUnopSubNode(VECTOR_V_OP, SUBOP_V(len, TYPE_BASE_BOOLEAN), mask);
		cond->un.type = GetStandardType(TYPE_BASE_BOOLEAN, len, 0);
		op = ASSIGN_COND_V_OP;
		subop = SUBOP_V(len, SUBOP_GET_T(subop));
		break;
	default:
		return NULL;
	}
	t = (expr *) NewTriopSubNode(op, subop, e->bin.left, cond, e->bin.right);
	t->tri.type = e->bin.type;
	return t;
}

static stmt *LowerDynStmt(stmt *st, void *arg1, int arg2)
{
	StmtList list;
	expr *e, *ix, *idx, *rhs, **prhs, *one, *c;
	Symbol *tmp;
	int k, n, isTri;

	switch(st->commonst.kind) {
	case IF_STMT:
		st->ifst.cond = PostApplyToNodes(LowerDynRead, st->ifst.cond, NULL, 0);
		return st;
	case WHILE_STMT: case DO_STMT:
		st->whilest.cond = PostApplyToNodes(LowerDynRead, st->whilest.cond, NULL, 0);
		return st;
	case FOR_STMT:
		st->forst.cond = PostApplyToNodes(LowerDynRead, st->forst.cond, NULL, 0);
		return st;
	case RETURN_STMT:
		st->returnst.exp = PostApplyToNodes(LowerDynRead, st->returnst.exp, NULL, 0);
		return st;
	case EXPR_STMT:
		break;
	default:
		return st;
	}
	e = st->exprst.exp;
	if(!e)
		return st;
	isTri = e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op);
	if(!isTri && !(e->common.kind == BINARY_N && IsAssignOp(e->bin.op))) {
		st->exprst.exp = PostApplyToNodes(LowerDynRead, e, NULL, 0);
		return st;
	}
	if(isTri) {
		e->tri.arg1 = LowerLValueReads(e->tri.arg1);
		e->tri.arg2 = PostApplyToNodes(LowerDynRead, e->tri.arg2, NULL, 0);
		prhs = &e->tri.arg3;
	} else {
		e->bin.left = LowerLValueReads(e->bin.left);
		prhs = &e->bin.right;
	}
	*prhs = PostApplyToNodes(LowerDynRead, *prhs, NULL, 0);
	ix = DynLValueIndex(isTri ? e->tri.arg1 : e->bin.left);
	if(!ix || (!isTri && e->bin.op == ASSIGN_GEN_OP))
		return st;		/* GenLValue reports what is left */

	/* t = rhs; then one conditional assignment per element */
	list.first = list.last = NULL;
	rhs = *prhs;
	if(rhs->common.kind != CONST_N && rhs->common.kind != SYMB_N) {
		tmp = DefineVar(&st->commonst.loc, dynScope, GetNumberedAtom("$dynval", ++dynTemps, 4, '\0'),
						rhs->common.type);
		AppendStatements(&list, NewSimpleAssignmentStmt(&st->commonst.loc, GenSymb(tmp), rhs, 0));
		rhs = GenSymb(tmp);
	}
	idx = ix->bin.right;
	if(idx->common.kind != SYMB_N || !IsScalar(idx->common.type) ||
	   (GetBase(idx->common.type) != TYPE_BASE_INT && GetBase(idx->common.type) != TYPE_BASE_CINT)) {
		/* the index once, truncated to an integer as Cg indices are */
		tmp = DefineVar(&st->commonst.loc, dynScope, GetNumberedAtom("$dynidx", ++dynTemps, 4, '\0'),
						IntType);
		if(!IsScalar(idx->common.type) || GetBase(idx->common.type) != TYPE_BASE_INT)
			idx = NewCastOperator(Cg->tokenLoc, idx, IntType);
		AppendStatements(&list, NewSimpleAssignmentStmt(&st->commonst.loc, GenSymb(tmp), idx, 0));
		idx = GenSymb(tmp);
	}
	n = ix->bin.left->common.type->arr.numels;
	for(k = 0; k < n; k++) {
		ix->bin.right = (expr *) NewIConstNode(ICONST_OP, k, TYPE_BASE_INT);
		one = DupExpr(e);
		if(isTri)
			one->tri.arg3 = DupExpr(rhs);
		else
			one->bin.right = DupExpr(rhs);
		c = MakeConditional(one, IndexTest(EQ_OP, idx, k));
		if(!c) {
			ix->bin.right = idx;
			return st;
		}
		AppendStatements(&list, (stmt *) NewExprStmt(&st->commonst.loc, c));
	}
	return list.first;
}

/*
 * After that every element of a local array is named by a constant index; an array that is never
 * used as a whole then becomes one variable per element ("a[2]" -> "a$2"). Copies and dead
 * elements are then removed like those of any variable: a varying array is read straight from
 * its input registers.
 */
typedef struct LocalArray {
	struct LocalArray *next;
	Symbol *sym;
	Symbol *member;				/* "s.m" with m an array member of the local struct s, or NULL */
	Type *type;
	int whole;					/* used as a whole, or with an index that is not constant */
	Symbol **elem;
} LocalArray;

static LocalArray *localArrays;
static int splitNested;			/* the arrays of matrices or arrays are looked for, not those of scalars or vectors */

static LocalArray *FindLocalArray(Symbol *s, Symbol *member)
{
	LocalArray *a;
	Type *t;
	Binding *b;
	int len;

	for(a = localArrays; a; a = a->next) {
		if(a->sym == s && a->member == member)
			return a;
	}
	if(!s || s->kind != VARIABLE_S || s->details.var.consttable)
		return NULL;
	t = member ? member->type : s->type;
	if(member && (!IsStruct(s->type) || IsArray(s->type)))
		return NULL;
	if(!IsArray(t) || IsVector(t, &len) || (IsScalar(t->arr.eltype) || IsVector(t->arr.eltype, &len)) == splitNested ||
	   (splitNested && !IsArray(t->arr.eltype)) || t->arr.numels < 1 || t->arr.numels > RSX_VP_MAX_DYN_LOCAL)
		return NULL;
	b = s->details.var.bind;
	if((b && (b->none.properties & BIND_UNIFORM)) || s == Cg->theHAL->varyingIn ||
	   s == Cg->theHAL->varyingOut)
		return NULL;
	a = (LocalArray *) calloc(1, sizeof(LocalArray));
	a->sym = s;
	a->member = member;
	a->type = t;
	a->next = localArrays;
	localArrays = a;
	return a;
}

/* Structs used as a whole: their array members stay arrays. */
typedef struct WholeStruct { struct WholeStruct *next; Symbol *sym; } WholeStruct;
static WholeStruct *wholeStructs;

static int UsedWhole(Symbol *s)
{
	WholeStruct *w;

	for(w = wholeStructs; w; w = w->next) {
		if(w->sym == s)
			return 1;
	}
	return 0;
}

/* The local array that "a" or "s.m" names, or NULL. */
static LocalArray *ArrayOf(expr *e)
{
	expr *l, *r;

	if(e->common.kind == SYMB_N)
		return FindLocalArray(e->sym.symbol, NULL);
	if(e->common.kind == BINARY_N && e->bin.op == MEMBER_SELECTOR_OP) {
		l = e->bin.left;
		r = e->bin.right;
		if(l->common.kind == SYMB_N && r->common.kind == SYMB_N && r->sym.op == MEMBER_OP)
			return FindLocalArray(l->sym.symbol, r->sym.symbol);
	}
	return NULL;
}

static void NoteArrayUses(expr *e)
{
	LocalArray *a;
	WholeStruct *w;
	int k;

	if(!e)
		return;
	switch(e->common.kind) {
	case SYMB_N:
		if((a = FindLocalArray(e->sym.symbol, NULL)) != NULL)
			a->whole = 1;
		if(e->sym.symbol && IsStruct(e->sym.symbol->type) && !UsedWhole(e->sym.symbol)) {
			w = (WholeStruct *) calloc(1, sizeof(WholeStruct));
			w->sym = e->sym.symbol;
			w->next = wholeStructs;
			wholeStructs = w;
		}
		return;
	case UNARY_N:
		NoteArrayUses(e->un.arg);
		return;
	case BINARY_N:
		if(e->bin.op == ARRAY_INDEX_OP && (a = ArrayOf(e->bin.left)) != NULL) {
			if(!ConstIndex(e->bin.right, &k) || k < 0 || k >= a->type->arr.numels)
				a->whole = 1;
			NoteArrayUses(e->bin.right);
			return;
		}
		if(e->bin.op == MEMBER_SELECTOR_OP && e->bin.left->common.kind == SYMB_N) {
			if((a = ArrayOf(e)) != NULL)
				a->whole = 1;		/* the member array as a whole */
			return;					/* "s.m" does not use s as a whole */
		}
		NoteArrayUses(e->bin.left);
		NoteArrayUses(e->bin.right);
		return;
	case TRINARY_N:
		NoteArrayUses(e->tri.arg1);
		NoteArrayUses(e->tri.arg2);
		NoteArrayUses(e->tri.arg3);
		return;
	default:
		return;
	}
}

static expr *NoteArrayUsesTop(expr *e, void *arg1, int arg2)
{
	NoteArrayUses(e);
	return e;
}

static expr *ScalarizeElement(expr *e, void *arg1, int arg2)
{
	LocalArray *a;
	int k, n;

	if(e->common.kind != BINARY_N || e->bin.op != ARRAY_INDEX_OP || (a = ArrayOf(e->bin.left)) == NULL ||
	   a->whole || (a->member && UsedWhole(a->sym)) || !ConstIndex(e->bin.right, &k))
		return e;
	n = a->type->arr.numels;
	if(!a->elem)
		a->elem = (Symbol **) calloc(n, sizeof(Symbol *));
	if(!a->elem[k])
		a->elem[k] = DefineVar(&a->sym->loc, dynScope, GetNumberedAtom("$elem", ++dynTemps, 4, '\0'),
							   a->type->arr.eltype);
	return GenSymb(a->elem[k]);
}

static expr *ScalarizeTop(expr *e, void *arg1, int arg2)
{
	return e ? PostApplyToNodes(ScalarizeElement, e, NULL, 0) : e;
}

/* The interval all elements of e are in, where its operations tell it: a fixed value is within its
   range, a uniform is taken to be too (as the reference compiler, which never cuts one). With vars,
   also through variables (once CountRefs has run); at depth -1 without e's own type. */
typedef struct { float lo, hi; } Range;

static Range ValueRange(expr *e, int vars, int depth)
{
	Range r = { -INFINITY, INFINITY }, x, y;
	float val[MAX_ELEMS], p[4];
	expr *l, *d, *a0, *a1;
	VarInfo *v;
	Binding *b;
	int i, n;

	if(!e || depth > 12)
		return r;
	if(depth >= 0 && IsTypeBase(e->common.type, TYPE_BASE_FIXED) && !(e->common.kind == UNARY_N && e->un.op == VECTOR_V_OP)) {
		r.lo = -2.0f;
		r.hi = 2.0f;
	}
	if(e->common.kind == CONST_N) {
		n = ConstValues(e, val);
		if(n > 0)
			r.lo = r.hi = val[0];
		for(i = 1; i < n; i++) {
			r.lo = val[i] < r.lo ? val[i] : r.lo;
			r.hi = val[i] > r.hi ? val[i] : r.hi;
		}
		return r;
	}
	if(vars && (v = PlainRef(e)) != NULL) {
		v = Resolve(v);
		if(v->subst)
			x = ValueRange(v->subst, vars, depth + 1);
		else if(v->cls == VC_INPUT && (v->homeIndex == REG_FPIN_COL0 || v->homeIndex == REG_FPIN_COL1))
			x.lo = 0.0f, x.hi = 1.0f;
		else if(v->cls == VC_LOCAL && v->defs == 1 && v->lastDef >= 0 && (d = StmtExpr(v->lastDef)) != NULL &&
				d->common.kind == BINARY_N && (d->bin.op == ASSIGN_OP || d->bin.op == ASSIGN_V_OP) && PlainRef(d->bin.left))
			x = ValueRange(d->bin.right, vars, depth + 1);
		else
			return r;
		r.lo = x.lo > r.lo ? x.lo : r.lo;
		r.hi = x.hi < r.hi ? x.hi : r.hi;
		return r;
	}
	x = y = r;
	switch(e->common.kind) {
	case SYMB_N:
		b = e->sym.op == VARIABLE_OP && e->sym.symbol->kind == VARIABLE_S ? e->sym.symbol->details.var.bind : NULL;
		if(b && (b->none.properties & BIND_UNIFORM))
			r.lo = -2.0f, r.hi = 2.0f;
		return r;
	case UNARY_N:
		switch(e->un.op) {
		case SWIZZLE_Z_OP: case POS_OP: case POS_V_OP:
			x = ValueRange(e->un.arg, vars, depth + 1);
			break;
		case CAST_CS_OP: case CAST_CV_OP:
			if(SUBOP_GET_T1(e->un.subop) == TYPE_BASE_BOOLEAN)
				x.lo = 0.0f, x.hi = 1.0f;
			else
				x = ValueRange(e->un.arg, vars, depth + 1);
			break;
		case NEG_OP: case NEG_V_OP:
			y = ValueRange(e->un.arg, vars, depth + 1);
			x.lo = -y.hi, x.hi = -y.lo;
			break;
		case VECTOR_V_OP:
			x.lo = INFINITY, x.hi = -INFINITY;
			for(l = e->un.arg; l; l = l->bin.right) {
				y = ValueRange(l->bin.left, vars, depth + 1);
				x.lo = y.lo < x.lo ? y.lo : x.lo;
				x.hi = y.hi > x.hi ? y.hi : x.hi;
			}
			break;
		default:
			break;
		}
		break;
	case BINARY_N:
		switch(e->bin.op) {
		case ARRAY_INDEX_OP:
			return ValueRange(e->bin.left, vars, depth + 1);
		case MEMBER_SELECTOR_OP:
			l = e->bin.left;
			b = e->bin.right->common.kind == SYMB_N ? e->bin.right->sym.symbol->details.var.bind : NULL;
			if(l->common.kind == SYMB_N && l->sym.symbol == Cg->theHAL->varyingIn && b && b->none.kind == BK_CONNECTOR &&
			   (b->conn.regno == REG_FPIN_COL0 || b->conn.regno == REG_FPIN_COL1))
				x.lo = 0.0f, x.hi = 1.0f;
			break;
		case MUL_OP: case MUL_V_OP: case MUL_SV_OP: case MUL_VS_OP:
			x = ValueRange(e->bin.left, vars, depth + 1);
			y = ValueRange(e->bin.right, vars, depth + 1);
			if(!isfinite(x.lo) || !isfinite(x.hi) || !isfinite(y.lo) || !isfinite(y.hi)) {
				x = r;
				break;
			}
			p[0] = x.lo * y.lo, p[1] = x.lo * y.hi, p[2] = x.hi * y.lo, p[3] = x.hi * y.hi;
			x.lo = x.hi = p[0];
			for(i = 1; i < 4; i++) {
				x.lo = p[i] < x.lo ? p[i] : x.lo;
				x.hi = p[i] > x.hi ? p[i] : x.hi;
			}
			break;
		case ADD_OP: case ADD_V_OP: case ADD_SV_OP: case ADD_VS_OP:
		case SUB_OP: case SUB_V_OP: case SUB_SV_OP: case SUB_VS_OP:
			x = ValueRange(e->bin.left, vars, depth + 1);
			y = ValueRange(e->bin.right, vars, depth + 1);
			if(e->bin.op == SUB_OP || e->bin.op == SUB_V_OP || e->bin.op == SUB_SV_OP || e->bin.op == SUB_VS_OP) {
				x.lo -= y.hi;
				x.hi -= y.lo;
			} else {
				x.lo += y.lo;
				x.hi += y.hi;
			}
			break;
		case FUN_BUILTIN_OP:
			if(e->bin.left->sym.symbol->details.fun.group != RSX_BUILTIN_GROUP || !e->bin.right)
				break;
			a0 = e->bin.right->bin.left;
			a1 = e->bin.right->bin.right ? e->bin.right->bin.right->bin.left : NULL;
			switch(e->bin.left->sym.symbol->details.fun.index) {
			case RSX_BI_SATURATE: case RSX_BI_FRAC:
				x.lo = 0.0f, x.hi = 1.0f;
				break;
			case RSX_BI_SIN: case RSX_BI_COS: case RSX_BI_NORMALIZE: case RSX_BI_SIGN:
				x.lo = -1.0f, x.hi = 1.0f;
				break;
			case RSX_BI_MAX: case RSX_BI_MIN:
				x = ValueRange(a0, vars, depth + 1);
				y = ValueRange(a1, vars, depth + 1);
				if(e->bin.left->sym.symbol->details.fun.index == RSX_BI_MAX) {
					x.lo = y.lo > x.lo ? y.lo : x.lo;
					x.hi = y.hi > x.hi ? y.hi : x.hi;
				} else {
					x.lo = y.lo < x.lo ? y.lo : x.lo;
					x.hi = y.hi < x.hi ? y.hi : x.hi;
				}
				break;
			default:
				break;
			}
			break;
		default:
			break;
		}
		break;
	case TRINARY_N:
		if(e->tri.op == COND_OP || e->tri.op == COND_V_OP || e->tri.op == COND_SV_OP) {
			x = ValueRange(e->tri.arg2, vars, depth + 1);
			y = ValueRange(e->tri.arg3, vars, depth + 1);
			x.lo = y.lo < x.lo ? y.lo : x.lo;
			x.hi = y.hi > x.hi ? y.hi : x.hi;
		}
		break;
	default:
		break;
	}
	r.lo = x.lo > r.lo ? x.lo : r.lo;
	r.hi = x.hi < r.hi ? x.hi : r.hi;
	return r;
}

/* Is e fixed arithmetic whose result may leave the range, which cuts it? */
static int CutsResult(expr *e)
{
	Range r;

	if(!G.fp || PrecOf(e) != 2)
		return 0;
	r = ValueRange(e, 1, -1);
	return !(r.lo >= -2.0f && r.hi <= 2.0f);
}

static int ReadsUncutVarying(expr *e);

/* Does the fixed operation e cut its result, or a varying it reads? It is not to be folded into the
   operation that reads it then ("(v * 2) * 0.2" is not v * 0.4). */
static int CutsFixed(expr *e)
{
	return PrecOf(e) == 2 && (ReadsUncutVarying(e) || CutsResult(e));
}

static int InFixedRange(expr *e, int vars)
{
	Range r = ValueRange(e, vars, 0);

	return r.lo >= -2.0f && r.hi <= 2.0f;
}

static int IsFixedVarying(expr *e);

/* Is a varying declared fixed computed with in e (its copy is not cut, see PlaceFixedCuts)? */
static int ReadsUncutVarying(expr *e)
{
	expr *l;

	if(!e)
		return 0;
	if(IsFixedVarying(e))
		return 1;
	if(IsFixedCut(e))
		return IsFixedVarying(e->un.arg);
	if(PlainRef(e))
		return Unsubst(e) != e && ReadsUncutVarying(Unsubst(e));
	switch(e->common.kind) {
	case UNARY_N:
		if(e->un.op == VECTOR_V_OP) {
			for(l = e->un.arg; l; l = l->bin.right)
				if(ReadsUncutVarying(l->bin.left))
					return 1;
			return 0;
		}
		return ReadsUncutVarying(e->un.arg);
	case BINARY_N:
		if(e->bin.op == MEMBER_SELECTOR_OP || e->bin.op == FUN_CALL_OP || e->bin.op == FUN_BUILTIN_OP)
			return 0;
		return ReadsUncutVarying(e->bin.left) || ReadsUncutVarying(e->bin.right);
	default:
		return 0;
	}
}

/* Is the product m a MAD's in the sum e? Not a fixed one in a sum more precise, unless it is known
   to be in range: it is cut before the addition. */
static int IsMergedMul(expr *m, expr *e)
{
	Range x, y;
	float a, b;

	if(!IsMulNode(m))
		return 0;
	if(!G.fp || PrecOf(m) != 2 || PrecOf(e) == 2)
		return 1;
	if(ReadsUncutVarying(m))		/* (the fixed product cuts it) */
		return 0;
	x = ValueRange(m->bin.left, 1, 0);
	y = ValueRange(m->bin.right, 1, 0);
	a = fmaxf(fabsf(x.lo), fabsf(x.hi));
	b = fmaxf(fabsf(y.lo), fabsf(y.hi));
	return a * b <= 2.0f;		/* (not where one is infinite and the other 0: NaN) */
}

static int IsPrecCast(expr *e)
{
	return e && e->common.kind == UNARY_N && (e->un.op == CAST_CS_OP || e->un.op == CAST_CV_OP) &&
		   IsFloatLikeBase(SUBOP_GET_T1(e->un.subop)) && IsFloatLikeBase(SUBOP_GET_T2(e->un.subop));
}

static int usesFixedCuts, fixedCutsMoved;

/* e converted from float to fixed. */
static expr *FixedCut(expr *e)
{
	int n = TypeLen(e->common.type);
	expr *c = (expr *) NewUnopSubNode(n > 1 ? CAST_CV_OP : CAST_CS_OP,
									  n > 1 ? SUBOP_CV(TYPE_BASE_FIXED, n, TYPE_BASE_FLOAT) : SUBOP_CS(TYPE_BASE_FIXED, TYPE_BASE_FLOAT),
									  e);

	usesFixedCuts = 1;
	c->un.type = GetStandardType(TYPE_BASE_FIXED, IsScalar(e->common.type) ? 0 : n, 0);
	return c;
}

/* Conversions between float, half and fixed need no code: they only get in the way of copy
   propagation and of writing results straight into their destination. But one to fixed cuts the
   value to [-2, 2): kept (GenCast) where the value may be outside. */
static expr *StripPrecCast(expr *e, void *arg1, int arg2)
{
	expr *x;

	if(!e)
		return e;
	if(!G.fp) {
		while(IsPrecCast(e))
			e = e->un.arg;
		return e;
	}
	if(IsPrecCast(e)) {
		x = e->un.arg;		/* (its own conversions are done: at most one is left, to fixed) */
		if(SUBOP_GET_T2(e->un.subop) != TYPE_BASE_FIXED || IsPrecCast(x) || InFixedRange(x, 0) || TypeLen(x->common.type) < 1)
			return x;
		return FixedCut(x);
	}
	return e;
}

/* Is e a varying declared fixed whose value may be outside its range (not a color), or elements of
   one, also through a variable that stands for it ("fmod(x, IN.size.x)": its parameter)? */
static int IsFixedVarying(expr *e)
{
	VarInfo *v;

	if(TypeLen(e->common.type) < 1)
		return 0;
	for(e = Unsubst(e); e->common.kind == UNARY_N && e->un.op == SWIZZLE_Z_OP; e = Unsubst(e->un.arg))
		;
	v = PlainRef(e);
	return v && (v = Resolve(v))->cls == VC_INPUT && IsTypeBase(v->type, TYPE_BASE_FIXED) &&
		   v->homeIndex != REG_FPIN_COL0 && v->homeIndex != REG_FPIN_COL1;
}

/* e with the varyings declared fixed it reads cut to the range, and without the cuts of values known
   by now to be in it. Not cut: a lookup's coordinate, a constructor's element (as the reference
   compiler). The cut of a varying is a copy, "MOVX H0, f[TEX1]", which leaves it as it is: what
   fixed arithmetic reads of it is cut then, what float arithmetic reads is not (as the reference). */
static expr *PlaceFixedCuts(expr *e, int cut)
{
	expr *l;
	int inner;

	if(!e)
		return e;
	if(PlainRef(e)) {
		if(!cut || !IsFixedVarying(e))
			return e;
		fixedCutsMoved = 1;
		return FixedCut(e);
	}
	switch(e->common.kind) {
	case UNARY_N:
		if(IsFixedCut(e)) {
			if(InFixedRange(e->un.arg, 1)) {
				fixedCutsMoved = 1;
				return PlaceFixedCuts(e->un.arg, cut);
			}
			e->un.arg = PlaceFixedCuts(e->un.arg, 0);
			return e;
		}
		if(e->un.op == VECTOR_V_OP) {
			for(l = e->un.arg; l; l = l->bin.right)
				l->bin.left = PlaceFixedCuts(l->bin.left, 0);
			return e;
		}
		e->un.arg = PlaceFixedCuts(e->un.arg, cut);
		return e;
	case BINARY_N:
		if(e->bin.op == MEMBER_SELECTOR_OP)
			return e;
		if(IsAssignOp(e->bin.op)) {		/* (one to a fixed variable cuts what it copies) */
			e->bin.right = PlaceFixedCuts(e->bin.right, !IsTypeBase(e->bin.left->common.type, TYPE_BASE_FIXED));
			return e;
		}
		if(e->bin.op == FUN_BUILTIN_OP || e->bin.op == FUN_CALL_OP) {
			inner = !IsTexLookup(e);
			for(l = e->bin.right; l; l = l->bin.right)
				l->bin.left = PlaceFixedCuts(l->bin.left, inner);
			return e;
		}
		e->bin.left = PlaceFixedCuts(e->bin.left, 1);
		e->bin.right = PlaceFixedCuts(e->bin.right, 1);
		return e;
	case TRINARY_N:
		if(!IsCondAssignOp(e->tri.op))
			e->tri.arg1 = PlaceFixedCuts(e->tri.arg1, 1);
		e->tri.arg2 = PlaceFixedCuts(e->tri.arg2, 1);
		e->tri.arg3 = PlaceFixedCuts(e->tri.arg3, 1);
		return e;
	default:
		return e;
	}
}

/* PlaceFixedCuts for the program, once copies are propagated (and again after). */
static void PlaceFixedCutsFp(void)
{
	VarInfo *v;
	int s, any = usesFixedCuts;

	for(v = G.vars; v && !any; v = v->next)
		any = v->cls == VC_INPUT && IsTypeBase(v->type, TYPE_BASE_FIXED);
	if(!any)
		return;
	CountRefs();
	fixedCutsMoved = 0;
	for(s = 0; s < G.nstmts; s++)
		if(!G.removed[s] && G.stmts[s]->commonst.kind == EXPR_STMT)
			G.stmts[s]->exprst.exp = PlaceFixedCuts(G.stmts[s]->exprst.exp, 0);
	if(fixedCutsMoved) {
		CountRefs();
		PropagateCopies();
	}
}

/* Those of a constructor's elements: "uv + fixed2(v.z, v.w)", where they are read as they are, no
   conversions, only what is computed for them (as the reference compiler); assigned to a fixed
   variable each is one, or the whole vector where all are plain values. */
static expr *CtorPrecCasts(expr *e, void *arg1, int arg2)
{
	expr *c, *l, *x;
	float val[MAX_ELEMS];
	int plain = 1, n = 0;

	if(!G.fp || !e)
		return e;
	if(e->common.kind == UNARY_N && e->un.op == VECTOR_V_OP) {
		for(l = e->un.arg; l; l = l->bin.right)
			if(IsFixedCut(l->bin.left) && !IsOpNode(l->bin.left->un.arg))
				l->bin.left = l->bin.left->un.arg;
		return e;
	}
	if(e->common.kind != BINARY_N || (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_V_OP) ||
	   !IsTypeBase(e->bin.left->common.type, TYPE_BASE_FIXED))
		return e;
	c = e->bin.right;
	if(c->common.kind != UNARY_N || c->un.op != VECTOR_V_OP)
		return e;
	for(l = c->un.arg; l; l = l->bin.right) {
		x = l->bin.left;
		if(ConstEval(x, val) > 0 || IsOpNode(x) || InFixedRange(x, 0))
			plain = 0;
		else
			n++;
	}
	if(plain && n > 1) {
		c->un.type = GetStandardType(TYPE_BASE_FLOAT, TypeLen(c->common.type), 0);
		e->bin.right = FixedCut(c);
		return e;
	}
	for(l = c->un.arg; l; l = l->bin.right) {
		x = l->bin.left;
		if(!IsOpNode(x) && ConstEval(x, val) <= 0 && !InFixedRange(x, 0))
			l->bin.left = FixedCut(x);
	}
	return e;
}

/* +x: x, so that nothing after it has to look through the plus. */
static expr *StripPlus(expr *e, void *arg1, int arg2)
{
	return e && e->common.kind == UNARY_N && (e->un.op == POS_OP || e->un.op == POS_V_OP) ? e->un.arg : e;
}

static expr *StripPrecCasts(expr *e, void *arg1, int arg2)
{
	e = PostApplyToNodes(StripPlus, e, NULL, 0);
	return PostApplyToNodes(CtorPrecCasts, PostApplyToNodes(StripPrecCast, e, NULL, 0), NULL, 0);
}

/* "float4(i, j)" of ints: the ints themselves, held in float registers, so that what computes them
   can write into the vector. (After the divisions are truncated, which go by the types.) */
static expr *CtorIntCast(expr *e, void *arg1, int arg2)
{
	expr *l, *x;

	if(!e || e->common.kind != UNARY_N || e->un.op != VECTOR_V_OP)
		return e;
	for(l = e->un.arg; l; l = l->bin.right) {
		x = l->bin.left;
		if(x->common.kind == UNARY_N && (x->un.op == CAST_CS_OP || x->un.op == CAST_CV_OP) &&
		   SUBOP_GET_T1(x->un.subop) == TYPE_BASE_INT && IsFloatLikeBase(SUBOP_GET_T2(x->un.subop)))
			l->bin.left = x->un.arg;
	}
	return e;
}

static expr *CtorIntCasts(expr *e, void *arg1, int arg2)
{
	return PostApplyToNodes(CtorIntCast, e, NULL, 0);
}

/*
 * An int division by a constant: times its reciprocal rounded up one float ulp. The nearest float
 * to 1/41 is below it, and 41 * that is 0.99999994, which truncates to 0; rounded up, a * r is
 * never short of the integer quotient, and stays under the next one for |a| < 2^16 and divisors
 * to 1024 (checked exhaustively). The reference compiler multiplies by the nearest reciprocal.
 */
static expr *IntDivisionByConstant(expr *e)
{
	expr *d = e->bin.right;
	float r[4];
	int i, n;

	if(d->common.kind != CONST_N || (d->co.op != ICONST_OP && d->co.op != ICONST_V_OP && d->co.op != FCONST_OP &&
	   d->co.op != FCONST_V_OP))
		return NULL;
	n = d->co.op == ICONST_OP || d->co.op == FCONST_OP ? 1 : TypeLen(d->common.type);
	for(i = 0; i < n; i++) {
		float v = d->co.op == ICONST_OP || d->co.op == ICONST_V_OP ? (float) d->co.val[i].i : d->co.val[i].f;

		if(v == 0.0f || v != v)
			return NULL;
		r[i] = 1.0f / v;
		r[i] = nextafterf(r[i], r[i] > 0.0f ? INFINITY : -INFINITY);
	}
	d = n == 1 ? (expr *) NewFConstNode(FCONST_OP, r[0], TYPE_BASE_FLOAT) :
				 (expr *) NewFConstNodeV(FCONST_V_OP, r, n, TYPE_BASE_FLOAT);
	return (expr *) NewBinopSubNode(MUL_OP + (e->bin.op - DIV_OP), e->bin.subop, e->bin.left, d);
}

/*
 * An int division ("i / 2", ints held in float registers): the float quotient converted to int,
 * truncated toward zero as Cg says (-1 / 2 is 0), as the reference compiler computes it.
 */
static expr *TruncateIntDivision(expr *e, void *arg1, int arg2)
{
	expr *q;
	int n;

	if(e->common.kind != BINARY_N || (e->bin.op != DIV_OP && e->bin.op != DIV_V_OP && e->bin.op != DIV_SV_OP &&
	   e->bin.op != DIV_VS_OP) || GetBase(e->common.type) != TYPE_BASE_INT)
		return e;
	n = TypeLen(e->common.type);
	if(!(q = IntDivisionByConstant(e)))
		q = (expr *) NewBinopSubNode(e->bin.op, e->bin.subop, e->bin.left, e->bin.right);
	SUBOP_SET_T(q->bin.subop, TYPE_BASE_FLOAT);
	q->bin.type = GetStandardType(TYPE_BASE_FLOAT, n > 1 ? n : 0, 0);
	q = (expr *) NewUnopSubNode(n > 1 ? CAST_CV_OP : CAST_CS_OP, n > 1 ? SUBOP_CV(TYPE_BASE_INT, n, TYPE_BASE_FLOAT) :
								SUBOP_CS(TYPE_BASE_INT, TYPE_BASE_FLOAT), q);
	q->un.type = e->common.type;
	return q;
}

static expr *TruncateIntDivisions(expr *e, void *arg1, int arg2)
{
	return e ? PostApplyToNodes(TruncateIntDivision, e, NULL, 0) : e;
}

/* The divisor of "a % b" when it is a literal (a scalar or vector constant, negated or cast): its
   values, n of them, or 0. GenModulo computes those; ExpandModulo the others. */
static int ModuloConstant(expr *b, float *val)
{
	int i, n, neg = 0;

	while(b->common.kind == UNARY_N && (b->un.op == NEG_OP || b->un.op == NEG_V_OP || b->un.op == CAST_CS_OP ||
										b->un.op == CAST_CV_OP)) {
		neg ^= b->un.op == NEG_OP || b->un.op == NEG_V_OP;
		b = b->un.arg;
	}
	if(b->common.kind != CONST_N || (b->co.op != ICONST_OP && b->co.op != ICONST_V_OP && b->co.op != FCONST_OP &&
	   b->co.op != FCONST_V_OP))
		return 0;
	n = b->co.op == ICONST_OP || b->co.op == FCONST_OP ? 1 : TypeLen(b->common.type);
	for(i = 0; i < n; i++) {
		val[i] = b->co.op == ICONST_OP || b->co.op == ICONST_V_OP ? (float) b->co.val[i].i : b->co.val[i].f;
		if(neg)
			val[i] = -val[i];
		if(val[i] == 0.0f || val[i] != val[i])
			return 0;
	}
	return n;
}

/*
 * "a % b" (ints only, as in the reference compiler): a - b * (a / b), the int division truncating,
 * so the remainder has the sign of a, as in C. The reference compiler computes b * frac(a / b),
 * truncated: for a negative it is the floored remainder, and frac's rounding loses whole units
 * (its 14 % 5 is 3). A constant divisor is left to GenModulo, which reads a once.
 */
static expr *ExpandModulo(expr *e, void *arg1, int arg2)
{
	int k, n, base;
	expr *q, *p;
	float val[4];

	if(e->common.kind != BINARY_N || e->bin.op < MOD_OP || e->bin.op > MOD_VS_OP || ModuloConstant(e->bin.right, val))
		return e;
	k = e->bin.op - MOD_OP;			/* 0 s % s, 1 v % v, 2 s % v, 3 v % s */
	n = TypeLen(e->common.type);
	base = GetBase(e->common.type);
	q = (expr *) NewBinopSubNode(DIV_OP + k, e->bin.subop, DupExpr(e->bin.left), DupExpr(e->bin.right));
	q->bin.type = GetStandardType(TYPE_BASE_INT, n > 1 ? n : 0, 0);	/* truncated by TruncateIntDivisions */
	p = (expr *) NewBinopSubNode(k == 0 ? MUL_OP : k == 3 ? MUL_VS_OP : MUL_V_OP, SUBOP_V(n > 1 ? n : 0, base), q,
								 e->bin.right);
	p->bin.type = e->common.type;
	q = (expr *) NewBinopSubNode(SUB_OP + k, e->bin.subop, e->bin.left, p);
	q->bin.type = e->common.type;
	return q;
}

static expr *ExpandModulos(expr *e, void *arg1, int arg2)
{
	return e ? PostApplyToNodes(ExpandModulo, e, NULL, 0) : e;
}

/* x.<mask>, n components; a swizzle of a swizzle made one. */
static expr *SwizzleOf(expr *x, int mask, int n)
{
	int base = GetBase(x->common.type), m = 0, i;
	expr *s;

	if(x->common.kind == UNARY_N && x->un.op == SWIZZLE_Z_OP && SUBOP_GET_S2(x->un.subop) >= 1) {
		for(i = 0; i < n; i++)
			m |= ((SUBOP_GET_MASK(x->un.subop) >> (((mask >> (i * 2)) & 3) * 2)) & 3) << (i * 2);
		mask = m;
		x = x->un.arg;
	}
	s = (expr *) NewUnopSubNode(SWIZZLE_Z_OP, SUBOP_Z(mask, n, TypeLen(x->common.type), base), x);
	s->un.type = GetStandardType(base, n, 0);
	return s;
}

/*
 * "(a - b).xyz", "float3(p - q)": a.xyz - b.xyz, the operation on the components read, computed
 * straight into its destination (a 3-component output) instead of a whole temp copied from.
 */
static expr *NarrowSwizzledOp(expr *e, void *arg1, int arg2)
{
	expr *a, *l, *r;
	int n, m, mask, base;

	if(e->common.kind != UNARY_N || e->un.op != SWIZZLE_Z_OP || (n = SUBOP_GET_S2(e->un.subop)) < 2)
		return e;
	a = e->un.arg;
	if(a->common.kind != BINARY_N || (a->bin.op != ADD_V_OP && a->bin.op != SUB_V_OP && a->bin.op != MUL_V_OP) ||
	   (m = TypeLen(a->common.type)) <= n || TypeLen(a->bin.left->common.type) != m ||
	   TypeLen(a->bin.right->common.type) != m)
		return e;
	mask = SUBOP_GET_MASK(e->un.subop);
	base = SUBOP_GET_T(a->bin.subop);
	l = NarrowSwizzledOp(SwizzleOf(a->bin.left, mask, n), NULL, 0);
	r = NarrowSwizzledOp(SwizzleOf(a->bin.right, mask, n), NULL, 0);
	a = (expr *) NewBinopSubNode(a->bin.op, SUBOP_V(n, base), l, r);
	a->bin.type = GetStandardType(GetBase(e->common.type), n, 0);
	return a;
}

static expr *NarrowSwizzledOps(expr *e, void *arg1, int arg2)
{
	return PostApplyToNodes(NarrowSwizzledOp, e, NULL, 0);
}

/*
 * A uniform the program writes ("ModelMatrix = transpose(ModelMatrix)", "B[0] = p0" on a global
 * array): a local copy of it takes its place, read from the uniform at the start (one copy per
 * element of an array), as the reference compiler accepts it. Copies the program overwrites
 * before reading are dead stores.
 */
typedef struct WrittenUniform { Symbol *sym, *copy; struct WrittenUniform *next; } WrittenUniform;
static WrittenUniform *writtenUniforms;

/* An array of values, not a vector or a matrix (which the types make arrays too). */
static int IsValueArray(Type *t)
{
	int len, len2;

	return IsCategory(t, TYPE_CATEGORY_ARRAY) && !IsVector(t, &len) && !IsMatrix(t, &len, &len2);
}

static int IsCopyableUniform(Symbol *s)
{
	Binding *b;
	Type *t;

	if(!s || s->kind != VARIABLE_S || s->details.var.consttable || !(b = s->details.var.bind) ||
	   !(b->none.properties & BIND_UNIFORM) || b->none.kind != BK_REGARRAY)
		return 0;
	t = s->type;
	if(IsValueArray(t))
		t = t->arr.eltype;
	return !IsStruct(t) && !IsValueArray(t);
}

static void NoteWrittenUniform(expr *e)
{
	WrittenUniform *w;
	Symbol *s;

	while(e && ((e->common.kind == UNARY_N && (e->un.op == SWIZZLE_Z_OP || e->un.op == SWIZMAT_Z_OP)) ||
				(e->common.kind == BINARY_N && e->bin.op == ARRAY_INDEX_OP)))
		e = e->common.kind == UNARY_N ? e->un.arg : e->bin.left;
	if(!e || e->common.kind != SYMB_N || !IsCopyableUniform(s = e->sym.symbol))
		return;
	for(w = writtenUniforms; w; w = w->next) {
		if(w->sym == s)
			return;
	}
	w = (WrittenUniform *) calloc(1, sizeof(WrittenUniform));
	w->sym = s;
	w->next = writtenUniforms;
	writtenUniforms = w;
}

static expr *FindWrittenUniforms(expr *e, void *arg1, int arg2)
{
	if(e->common.kind == BINARY_N && IsAssignOp(e->bin.op))
		NoteWrittenUniform(e->bin.left);
	else if(e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op))
		NoteWrittenUniform(e->tri.arg1);
	return e;
}

static expr *FindWrittenUniformsTop(expr *e, void *arg1, int arg2)
{
	return e ? PostApplyToNodes(FindWrittenUniforms, e, NULL, 0) : e;
}

static expr *UseUniformCopy(expr *e, void *arg1, int arg2)
{
	WrittenUniform *w;

	if(e->common.kind == SYMB_N) {
		for(w = writtenUniforms; w; w = w->next) {
			if(w->sym == e->sym.symbol)
				return GenSymb(w->copy);
		}
	}
	return e;
}

static expr *UseUniformCopiesTop(expr *e, void *arg1, int arg2)
{
	return e ? PostApplyToNodes(UseUniformCopy, e, NULL, 0) : e;
}

static stmt *CopyStmt(SourceLoc *loc, expr *dst, expr *src)
{
	Type *t = dst->common.type;
	int base = GetBase(t), len;
	expr *a;

	dst->common.IsLValue = 1;
	if(IsScalar(t))
		a = (expr *) NewBinopSubNode(ASSIGN_OP, SUBOP__(base), dst, src);
	else if(IsVector(t, &len))
		a = (expr *) NewBinopSubNode(ASSIGN_V_OP, SUBOP_V(len, base), dst, src);
	else
		a = (expr *) NewBinopSubNode(ASSIGN_GEN_OP, SUBOP__(base), dst, src);
	a->common.type = t;
	return (stmt *) NewExprStmt(loc, a);
}

static void CopyWrittenUniforms(Scope *scope, Symbol *program)
{
	WrittenUniform *w;
	stmt *first = NULL, **tail = &first, *st;
	SourceLoc *loc;
	int n = 0, i;

	writtenUniforms = NULL;
	ApplyToTopExpressions(FindWrittenUniformsTop, program->details.fun.statements, NULL, 0);
	if(!writtenUniforms)
		return;
	for(w = writtenUniforms; w; w = w->next)
		w->copy = DefineVar(&w->sym->loc, scope, GetNumberedAtom("$ucopy", ++n, 4, '\0'), w->sym->type);
	ApplyToTopExpressions(UseUniformCopiesTop, program->details.fun.statements, NULL, 0);
	for(w = writtenUniforms; w; w = w->next) {
		loc = &w->sym->loc;
		if(IsValueArray(w->sym->type)) {
			for(i = 0; i < w->sym->type->arr.numels; i++) {
				st = CopyStmt(loc, NewIndexOperator(loc, GenSymb(w->copy),
													(expr *) NewIConstNode(ICONST_OP, i, TYPE_BASE_INT)),
							  NewIndexOperator(loc, GenSymb(w->sym), (expr *) NewIConstNode(ICONST_OP, i, TYPE_BASE_INT)));
				*tail = st;
				tail = &st->commonst.next;
			}
		} else {
			st = CopyStmt(loc, GenSymb(w->copy), GenSymb(w->sym));
			*tail = st;
			tail = &st->commonst.next;
		}
	}
	*tail = program->details.fun.statements;
	program->details.fun.statements = first;
	while(writtenUniforms) {
		w = writtenUniforms->next;
		free(writtenUniforms);
		writtenUniforms = w;
	}
}

/*
 * Samplers left without a texture unit (more declared than the units: unbound, -1) that the
 * program reads take the unit of one it does not read, as the reference compiler binds only the
 * samplers a program uses. One read with no unit left to take is an error.
 */
static Symbol *usedSamplers[64];
static int nUsedSamplers;

static int IsSamplerSymbol(Symbol *s)
{
	Binding *b;

	return s && s->kind == VARIABLE_S && (b = s->details.var.bind) && b->none.kind == BK_TEXUNIT;
}

static expr *NoteSampler(expr *e, void *arg1, int arg2)
{
	int i;

	if(e->common.kind == SYMB_N && IsSamplerSymbol(e->sym.symbol)) {
		for(i = 0; i < nUsedSamplers && usedSamplers[i] != e->sym.symbol; i++)
			;
		if(i == nUsedSamplers && nUsedSamplers < 64)
			usedSamplers[nUsedSamplers++] = e->sym.symbol;
	}
	return e;
}

static expr *NoteSamplersTop(expr *e, void *arg1, int arg2)
{
	return e ? PostApplyToNodes(NoteSampler, e, NULL, 0) : e;
}

static Symbol *UnusedSamplerWithUnit(SymbolList *l)
{
	int i;

	for(; l; l = l->next) {
		if(!IsSamplerSymbol(l->symb) || l->symb->details.var.bind->texunit.unitno < 0 ||
		   RsxFixedRegister(l->symb, "TEXUNIT") >= 0)
			continue;
		for(i = 0; i < nUsedSamplers && usedSamplers[i] != l->symb; i++)
			;
		if(i == nUsedSamplers)
			return l->symb;
	}
	return NULL;
}

static void RsxSamplerUnits(Symbol *program)
{
	Symbol *s, *from;
	int i;

	nUsedSamplers = 0;
	ApplyToTopExpressions(NoteSamplersTop, program->details.fun.statements, NULL, 0);
	for(i = 0; i < nUsedSamplers; i++) {
		s = usedSamplers[i];
		if(s->details.var.bind->texunit.unitno >= 0)
			continue;
		if(!(from = UnusedSamplerWithUnit(Cg->theHAL->uniformParam)) &&
		   !(from = UnusedSamplerWithUnit(Cg->theHAL->uniformGlobal))) {
			SemanticError(&s->loc, ERROR_S_NO_TEXUNITS_AVAILABLE, GetAtomString(atable, s->name));
			G.failed = 1;
			continue;
		}
		s->details.var.bind->texunit.unitno = from->details.var.bind->texunit.unitno;
		from->details.var.bind->texunit.unitno = -1;
	}
}

/* The statements writing part of each variable: an element, a row ("x[1] = ...", "x[0].yz = ...")
   (SplitWholeCopy) */
typedef struct WriteCount { Symbol *sym; int n; } WriteCount;
static WriteCount *writeCounts;
static int nwriteCounts, maxwriteCounts;

static int WritesOf(Symbol *sym)
{
	int i;

	for(i = 0; i < nwriteCounts; i++) {
		if(writeCounts[i].sym == sym)
			return writeCounts[i].n;
	}
	return 0;
}

static expr *CountWritesTop(expr *e, void *arg1, int arg2)
{
	expr *l;
	int i, op;

	if(e->common.kind == BINARY_N && (IsAssignOp(op = e->bin.op) || op == ASSIGNMINUS_OP ||
		op == ASSIGNMOD_OP || op == ASSIGNPLUS_OP || op == ASSIGNSLASH_OP || op == ASSIGNSTAR_OP))
		l = e->bin.left;
	else if(e->common.kind == TRINARY_N && IsCondAssignOp(e->tri.op))
		l = e->tri.arg1;
	else
		return e;
	if(l->common.kind == SYMB_N)
		return e;		/* written whole */
	for(;;) {		/* the variable written: "x[k].yz", "s.m[1]" */
		if(l->common.kind == UNARY_N && (l->un.op == SWIZZLE_Z_OP || l->un.op == SWIZMAT_Z_OP))
			l = l->un.arg;
		else if(l->common.kind == BINARY_N && (l->bin.op == ARRAY_INDEX_OP || l->bin.op == MEMBER_SELECTOR_OP))
			l = l->bin.left;
		else
			break;
	}
	if(l->common.kind != SYMB_N || l->sym.op != VARIABLE_OP)
		return e;
	for(i = 0; i < nwriteCounts && writeCounts[i].sym != l->sym.symbol; i++)
		;
	if(i == nwriteCounts) {
		if(nwriteCounts == maxwriteCounts) {
			maxwriteCounts = maxwriteCounts ? maxwriteCounts * 2 : 32;
			writeCounts = (WriteCount *) realloc(writeCounts, maxwriteCounts * sizeof(WriteCount));
		}
		writeCounts[nwriteCounts].sym = l->sym.symbol;
		writeCounts[nwriteCounts++].n = 0;
	}
	writeCounts[i].n++;
	return e;
}

/* "L = M" with L a local matrix or array of vectors and M a variable of its type: one assignment
   a row ("L[k] = M[k]"), so that L, used as a whole no more, becomes a variable a row and each row
   is a copy of its own (forwarded where it keeps its value: "float4x4 L = M; L[1] += a;" reads
   M's other rows as the reference compiler does). Where part of L is written, or of M (a local
   split in its turn: mul's copy of L); a copy that is only ever written whole is left whole:
   PropagateCopies forwards it. */
static stmt *SplitWholeCopy(stmt *st, void *arg1, int arg2)
{
	StmtList list;
	expr *e, *l, *r;
	Type *t;
	int k, len;

	if(!st || st->commonst.kind != EXPR_STMT || !(e = st->exprst.exp) || e->common.kind != BINARY_N ||
	   (e->bin.op != ASSIGN_OP && e->bin.op != ASSIGN_GEN_OP))
		return st;
	l = e->bin.left;
	r = e->bin.right;
	t = l->common.type;
	if(l->common.kind != SYMB_N || l->sym.op != VARIABLE_OP || r->common.kind != SYMB_N ||
	   r->sym.op != VARIABLE_OP || !t || !IsArray(t) || IsVector(t, &len) || t->arr.numels > 16 ||
	   !(IsVector(t->arr.eltype, &len) || IsScalar(t->arr.eltype)) ||
	   GetDomain(l->sym.symbol->type) == TYPE_DOMAIN_UNIFORM || !IsSameUnqualifiedType(t, r->common.type) ||
	   (!WritesOf(l->sym.symbol) && !WritesOf(r->sym.symbol)))
		return st;
	list.first = list.last = NULL;
	for(k = 0; k < t->arr.numels; k++)
		AppendStatements(&list, NewSimpleAssignmentStmt(&st->commonst.loc, ElementRef(l, k), ElementRef(r, k), 0));
	return list.first;
}

/* The local arrays only used by elements with constant indices: a variable for each element. */
static void SplitLocalArrays(Symbol *program, int nested)
{
	LocalArray *a, *n;

	splitNested = nested;
	localArrays = NULL;
	ApplyToTopExpressions(NoteArrayUsesTop, program->details.fun.statements, NULL, 0);
	ApplyToTopExpressions(ScalarizeTop, program->details.fun.statements, NULL, 0);
	for(a = localArrays; a; a = n) {
		n = a->next;
		free(a->elem);
		free(a);
	}
	localArrays = NULL;
	while(wholeStructs) {
		WholeStruct *w = wholeStructs->next;

		free(wholeStructs);
		wholeStructs = w;
	}
}

static void LowerDynamicLocalIndexing(Scope *scope, Symbol *program)
{
	dynScope = scope;
	dynTemps = 0;
	SplitLocalArrays(program, 1);		/* "w[1][0]" of matrices: those below see a matrix's row */
	nwriteCounts = 0;
	ApplyToTopExpressions(CountWritesTop, program->details.fun.statements, NULL, 0);
	program->details.fun.statements =
		PreApplyToStatements(SplitWholeCopy, program->details.fun.statements, NULL, 0);
	free(writeCounts);
	writeCounts = NULL;
	nwriteCounts = maxwriteCounts = 0;
	program->details.fun.statements =
		PreApplyToStatements(LowerDynStmt, program->details.fun.statements, NULL, 0);
	SplitLocalArrays(program, 0);
}

static void CollectStatements(stmt *st)
{
	int i;

	for(; st; st = st->commonst.next) {
		switch(st->commonst.kind) {
		case BLOCK_STMT:
			CollectStatements(st->blockst.body);
			break;
		case COMMENT_STMT:
			break;
		case FOR_STMT: case WHILE_STMT: case DO_STMT:
			CollectLoop(st);
			break;
		case IF_STMT:
			CollectIf(st);
			break;
		case BREAK_STMT: case CONTINUE_STMT:		/* outside loops: reported by CheckJumps */
			if(G.njumps && G.fp && st->commonst.kind == CONTINUE_STMT) {
				G.loc = &st->commonst.loc;
				NotYet("continue in a fragment program loop");
				G.failed = 1;
			} else if(G.njumps) {
				i = AddBranch(&st->commonst.loc, NULL, st->commonst.kind == BREAK_STMT ?
							  G.jumps[G.njumps - 1].brk : G.jumps[G.njumps - 1].cont, BR_ALWAYS);
				if(G.fp)
					G.info[i].flow = FL_BRK;
			}
			break;
		case DISCARD_STMT:		/* a statement the passes see like any other: KILL_OP(cond) */
			if(G.fp)
				AddCollected((stmt *) NewExprStmt(&st->commonst.loc, st->discardst.cond), SK_STMT, 0, 0);
			else
				AddCollected(st, SK_STMT, 0, 0);
			break;
		case EXPR_STMT:		/* the value of a comma expression, left over from "i++" */
			if(st->exprst.exp && st->exprst.exp->common.kind == SYMB_N)
				break;
			AddCollected(st, SK_STMT, 0, 0);
			break;
		default:
			AddCollected(st, SK_STMT, 0, 0);
			break;
		}
	}
}

/* Emits "BRI(<test>.x) L" on the condition code set just before: the test GenCC left in G.ccCond
   (BR_IF_TRUE) or its inverse (BR_IF_FALSE), of the element the condition was set in (G.ccBase); or
   "BRI(TR) L" (BR_ALWAYS). */
static void EmitBranch(int label, int when)
{
	RsxVpInsn *in;

	if(when == BR_ALWAYS)
		Line("BRA     L%d (TR);", label);
	else
		Line("BRA     L%d (%s.%c);", label, CondName(when == BR_IF_TRUE ? G.ccCond : InverseCond(G.ccCond)),
			 "xyzw"[G.ccBase]);
	if(G.nucode == G.maxucode) {
		G.maxucode = G.maxucode ? G.maxucode * 2 : 256;
		G.ucode = (RsxVpInsn *) realloc(G.ucode, G.maxucode * sizeof(RsxVpInsn));
		G.uline = (int *) realloc(G.uline, G.maxucode * sizeof(int));
	}
	G.uline[G.nucode] = -1;
	in = &G.ucode[G.nucode];
	RsxVpInitInsn(in);
	in->scaOp = RSX_SCA_BRI;
	in->cond = when == BR_ALWAYS ? RSX_COND_TR : when == BR_IF_TRUE ? G.ccCond : InverseCond(G.ccCond);
	if(when != BR_ALWAYS)
		memset(in->ccSwz, G.ccBase, sizeof(in->ccSwz));
	if(G.nfixes == G.maxfixes) {
		G.maxfixes = G.maxfixes ? G.maxfixes * 2 : 8;
		G.fixes = (BranchFix *) realloc(G.fixes, G.maxfixes * sizeof(BranchFix));
	}
	G.fixes[G.nfixes].insn = G.nucode;
	G.fixes[G.nfixes].label = label;
	G.nfixes++;
	G.nucode++;
	G.ninsns++;
}

/* Places the labels' targets; a label at the very end gets a NOP to point at. */
static void ResolveBranches(void)
{
	int i, atEnd = 0;

	for(i = 0; i < G.nfixes; i++) {
		if(G.labelInsn[G.fixes[i].label] == G.nucode)
			atEnd = 1;
	}
	if(atEnd) {
		Line("NOP;");
		if(G.nucode == G.maxucode) {
			G.maxucode = G.maxucode ? G.maxucode * 2 : 256;
			G.ucode = (RsxVpInsn *) realloc(G.ucode, G.maxucode * sizeof(RsxVpInsn));
			G.uline = (int *) realloc(G.uline, G.maxucode * sizeof(int));
		}
		G.uline[G.nucode] = -1;
		RsxVpInitInsn(&G.ucode[G.nucode++]);
		G.ninsns++;
	}
	for(i = 0; i < G.nfixes; i++)
		G.ucode[G.fixes[i].insn].target = G.labelInsn[G.fixes[i].label];
}

static void FreeState(void)
{
	memset(&G, 0, sizeof(G));
	RsxFpSchedReset();
	RsxArenaReset();
}

/************************************** Binary output *****************************************/

/*
 * The rsxShaderProgram container (rsx_cgbin.c) with the microcode and the parameter table the PS3
 * runtime looks parameters up in. The table lists main's parameters,
 * then global uniforms, then the members of the returned struct ("main.member"). Matrices get a
 * record for the whole matrix and one per row, arrays one per element. A uniform the code does not
 * read is listed with resource UNDEFINED. A vertex program's literal constants
 * ("internal-constant-N", var CONSTANT here) go to the container's constant table, which the
 * runtime loads with the program.
 */

/* CGtype of a float/int/bool scalar, vector or matrix, or of a sampler; 0 if there is none. */
static int CgTypeOf(const Type *t)
{
	const Type *el = t;
	int len = 1, len2 = 0, vec = 0;

	if(IsScalar(t)) {
		switch(GetBase(t)) {
		case TYPE_BASE_SAMPLER1D: return RSX_CG_SAMPLER1D;
		case TYPE_BASE_SAMPLER2D: case TYPE_BASE_SAMPLER: return RSX_CG_SAMPLER2D;
		case TYPE_BASE_SAMPLER3D: return RSX_CG_SAMPLER3D;
		case TYPE_BASE_SAMPLERCUBE: return RSX_CG_SAMPLERCUBE;
		case TYPE_BASE_SAMPLERRECT: return RSX_CG_SAMPLERRECT;
		default: break;
		}
	}
	if(IsVector(t, &len)) {
		el = t->arr.eltype;
		vec = 1;
	} else if(IsMatrix(t, &len, &len2)) {
		el = t->arr.eltype->arr.eltype;
	} else if(!IsScalar(t)) {
		return 0;
	}
	if(RsxIsFloatBase(el)) {			/* half and fixed are recorded as float (as the reference compiler) */
		if(len2)
			return RSX_CG_FLOAT1x1 + (len2 - 1) * 4 + (len - 1);
		return vec && len == 1 ? RSX_CG_FLOAT1 : RSX_CG_FLOAT + len - 1;
	}
	if(len2)
		return 0;
	if(IsTypeBase(el, TYPE_BASE_INT))
		return RSX_CG_INT + (vec ? len : 0);		/* INT, then INT1 INT2 INT3 INT4 */
	if(IsTypeBase(el, TYPE_BASE_BOOLEAN))
		return RSX_CG_BOOL + (vec ? len : 0);
	return 0;
}

/* The type recorded for a uniform in constant registers: ints and bools are floats there. */
static int CgUniformTypeOf(const Type *t)
{
	const Type *el = t;
	int len = 1, len2;

	if(IsVector(t, &len))
		el = t->arr.eltype;
	else if(IsMatrix(t, &len, &len2) || !IsScalar(t))
		return CgTypeOf(t);
	if(!IsTypeBase(el, TYPE_BASE_INT) && !IsTypeBase(el, TYPE_BASE_BOOLEAN))
		return CgTypeOf(t);
	if(el == t)
		return RSX_CG_FLOAT;
	return len == 1 ? RSX_CG_FLOAT1 : RSX_CG_FLOAT + len - 1;
}

/* Vector of n floats (float1 for n = 1): the type of one matrix row. */
static int CgFloatVector(int n)
{
	return n == 1 ? RSX_CG_FLOAT1 : RSX_CG_FLOAT + n - 1;
}

static int ConstReferenced(int first, int count)
{
	int i, k;

	if(G.fp) {
		for(i = 0; i < G.nfucode; i++) {
			if(RsxFpHasConst(&G.fucode[i]) && G.fucode[i].constParam >= first &&
			   G.fucode[i].constParam < first + count)
				return 1;
		}
		return 0;
	}
	for(i = 0; i < G.nucode; i++) {
		for(k = 0; k < 3; k++) {
			const RsxVpSrc *s = &G.ucode[i].src[k];

			if(s->type == RSX_SRC_CONST && !s->rel && s->index >= first && s->index < first + count)
				return 1;
		}
	}
	for(i = 0; i < G.nrel; i++) {
		if(G.rel[i].first < first + count && first < G.rel[i].first + G.rel[i].count)
			return 1;
	}
	return 0;
}

static int InputReferenced(int attr)
{
	int i, k;

	if(G.fp) {
		for(i = 0; i < G.nfucode; i++) {
			for(k = 0; k < G.fucode[i].nsrc && !G.fucode[i].flow; k++) {
				if(G.fucode[i].src[k].type == RSX_FP_SRC_INPUT && G.fucode[i].input == attr)
					return 1;
			}
		}
		return 0;
	}
	for(i = 0; i < G.nucode; i++) {
		for(k = 0; k < 3; k++) {
			if(G.ucode[i].src[k].type == RSX_SRC_INPUT && G.ucode[i].src[k].index == attr)
				return 1;
		}
	}
	return 0;
}

/* Is output register reg written in any of the components of mask? */
static int OutputWritten(int reg, int mask)
{
	int i;

	if(G.fp) {
		for(i = 0; i < G.nfucode; i++) {
			if(!G.fucode[i].flow && G.fucode[i].dst == reg && (G.fucode[i].mask & mask))
				return 1;
		}
		return 0;
	}
	for(i = 0; i < G.nucode; i++) {
		if((G.ucode[i].vec.out == reg && (G.ucode[i].vec.mask & mask)) ||
		   (G.ucode[i].sca.out == reg && (G.ucode[i].sca.mask & mask)))
			return 1;
	}
	return 0;
}

static int IsFpTexOp(int op)
{
	return op == RSX_FP_TEX || op == RSX_FP_TXP || op == RSX_FP_TXB || op == RSX_FP_TXL || op == RSX_FP_TXD;
}

static int TexUnitReferenced(int unit)
{
	int i;

	if(G.fp) {
		for(i = 0; i < G.nfucode; i++) {
			if(!G.fucode[i].flow && IsFpTexOp(G.fucode[i].op) && G.fucode[i].texUnit == unit)
				return 1;
		}
		return 0;
	}
	for(i = 0; i < G.nucode; i++) {
		if(G.ucode[i].vecOp == RSX_VEC_TXL && G.ucode[i].texUnit == unit)
			return 1;
	}
	return 0;
}

static const Binding *DefaultBinding(int name)
{
	BindingList *l;

	for(l = Cg->theHAL->defaultBindings; l; l = l->next) {
		if(l->binding->none.kind == BK_DEFAULT && l->binding->constdef.lname == name)
			return l->binding;
	}
	return NULL;
}

/* Fragment programs: G.paramReg covers every record so far, -1 for records not noted. */
static void SyncParamReg(RsxCgBinary *bin)
{
	if(G.nparamReg < bin->nparams) {
		G.paramReg = (int *) realloc(G.paramReg, bin->nparams * sizeof(int));
		while(G.nparamReg < bin->nparams)
			G.paramReg[G.nparamReg++] = -1;
	}
}

/* Records that the record just added holds the value of uniform register reg. */
static void NoteParamReg(RsxCgBinary *bin, int reg)
{
	SyncParamReg(bin);
	if(bin->nparams)
		G.paramReg[bin->nparams - 1] = reg;
}

/* Sets the default value of record p from dv (4 floats), if there is one. */
static void SetDefault(RsxCgParam *p, const float *dv)
{
	if(dv) {
		p->hasDefault = 1;
		memcpy(p->defaultValue, dv, sizeof(p->defaultValue));
	}
}

/* dv: the default value, 4 floats a register (NULL: none), ndv registers of it. */
static void AddUniformDef(RsxCgBinary *bin, const char *name, const Type *t, const Binding *b, int reg,
						  int paramno, const char *semantic, const float *dv, int ndv)
{
	char sub[512];
	RsxCgParam *p;
	int len, len2, i, n, ref;

	if(b && b->none.kind == BK_TEXUNIT && b->texunit.unitno < 0) {
		RsxCgAddParam(bin, name, semantic, CgTypeOf(t), RSX_CG_UNDEFINED, RSX_CG_UNIFORM, -1, RSX_CG_IN,
					  paramno, 0);		/* unbound: not read */
		return;
	}
	if(b && b->none.kind == BK_TEXUNIT) {
		RsxCgAddParam(bin, name, semantic, CgTypeOf(t), RSX_CG_TEXUNIT0 + b->texunit.unitno, RSX_CG_UNIFORM,
					  -1, RSX_CG_IN, paramno, TexUnitReferenced(b->texunit.unitno));
		return;
	}
	if(!b || b->none.kind != BK_REGARRAY || b->reg.rname != G.cAtom) {
		/* not in a float constant register */
		RsxCgAddParam(bin, name, semantic, CgTypeOf(t), RSX_CG_UNDEFINED, RSX_CG_UNIFORM, -1, RSX_CG_IN,
					  paramno, 0);
		return;
	}
	if(IsArray(t) && !IsVector(t, &len) && !IsMatrix(t, &len, &len2)) {
		n = RegsForType(t->arr.eltype);
		for(i = 0; i < t->arr.numels; i++) {
			snprintf(sub, sizeof(sub), "%s[%d]", name, i);
			AddUniformDef(bin, sub, t->arr.eltype, b, reg + i * n, paramno, NULL,
						  dv && (i + 1) * n <= ndv ? dv + i * n * 4 : NULL, n);
		}
		return;
	}
	n = RegsForType(t);
	ref = ConstReferenced(reg, n);
	if(G.fp) {		/* no constant registers: the value goes into each instruction that reads it */
		p = RsxCgAddParam(bin, name, semantic, CgUniformTypeOf(t), RSX_CG_UNDEFINED, RSX_CG_UNIFORM, -1,
						  RSX_CG_IN, paramno, ref);
		NoteParamReg(bin, IsMatrix(t, &len, &len2) ? -1 : reg);
	} else {
		p = RsxCgAddParam(bin, name, semantic, CgUniformTypeOf(t), ref ? RSX_CG_C : RSX_CG_UNDEFINED,
						  RSX_CG_UNIFORM, ref ? reg : -1, RSX_CG_IN, paramno, ref);
	}
	if(!IsMatrix(t, &len, &len2))
		SetDefault(p, dv);
	if(IsMatrix(t, &len, &len2)) {
		for(i = 0; i < len2; i++) {
			snprintf(sub, sizeof(sub), "%s[%d]", name, i);
			ref = ConstReferenced(reg + i, 1);
			if(G.fp) {
				p = RsxCgAddParam(bin, sub, NULL, CgFloatVector(len), RSX_CG_UNDEFINED, RSX_CG_UNIFORM, -1,
								  RSX_CG_IN, paramno, ref);
				NoteParamReg(bin, reg + i);
			} else {
				p = RsxCgAddParam(bin, sub, NULL, CgFloatVector(len), ref ? RSX_CG_C : RSX_CG_UNDEFINED,
								  RSX_CG_UNIFORM, ref ? reg + i : -1, RSX_CG_IN, paramno, ref);
			}
			SetDefault(p, dv && i < ndv ? dv + i * 4 : NULL);
		}
	}
}

static void AddUniform(RsxCgBinary *bin, const char *name, const Type *t, const Binding *b, int reg,
					   int paramno, const char *semantic, int defaultName)
{
	const Binding *def = defaultName ? DefaultBinding(defaultName) : NULL;
	float one[4];
	int i;

	if(def && !def->constdef.all) {		/* (one register's worth) */
		for(i = 0; i < 4; i++)
			one[i] = i < def->constdef.size ? def->constdef.val[i] : 0.0f;
		AddUniformDef(bin, name, t, b, reg, paramno, semantic, one, 1);
	} else {
		AddUniformDef(bin, name, t, b, reg, paramno, semantic, def ? def->constdef.all : NULL,
					  def ? def->constdef.nall : 0);
	}
}

/* CGresource of a vertex program output register (REG_V2FR_*), and the components it occupies. */
static int OutputResource(int regno, int *reg, int *mask)
{
	if(regno >= REG_V2FR_CLP0) {
		*reg = RSX_VP_CLP_HWREG(regno - REG_V2FR_CLP0);
		*mask = 1 << RSX_VP_CLP_COMPONENT(regno - REG_V2FR_CLP0);
		return RSX_CG_CLP0 + regno - REG_V2FR_CLP0;
	}
	if(regno == REG_V2FR_TEX9) {
		*reg = RSX_VP_TEX9_HWREG;
		*mask = 15;
		return RSX_CG_TEXCOORD0 + 9;
	}
	*reg = regno;
	*mask = regno == REG_V2FR_FOGC || regno == REG_V2FR_PSIZ ? 1 : 15;
	switch(regno) {
	case REG_V2FR_HPOS: return RSX_CG_HPOS;
	case REG_V2FR_COL0: return RSX_CG_COL0;
	case REG_V2FR_COL1: return RSX_CG_COL1;
	case REG_V2FR_BFC0: return RSX_CG_BCOL0;
	case REG_V2FR_BFC1: return RSX_CG_BCOL1;
	case REG_V2FR_FOGC: return RSX_CG_FOGCOORD;
	case REG_V2FR_PSIZ: return RSX_CG_PSIZ;
	default: return RSX_CG_TEXCOORD0 + regno - REG_V2FR_TEX0;
	}
}

/* A varying's semantic for the parameter list: none for one the profile chose (declared without
   one), which the reference compiler lists as undefined. */
static const char *VaryingSemanticName(Symbol *s)
{
	if(!s->details.var.semantics || (s->properties & SYMB_DEFAULT_SEMANTIC))
		return NULL;
	return GetAtomString(atable, s->details.var.semantics);
}

/* CGresource of a fragment program input or output register. */
static int FpVaryingResource(int regno, int input)
{
	if(!input) {
		switch(regno) {
		case REG_FPOUT_DEPTH: return RSX_CG_DEPTH0;
		case REG_FPOUT_COLOR0: return RSX_CG_COLOR0;
		default: return RSX_CG_COLOR0 + 1 + regno - REG_FPOUT_COLOR1;
		}
	}
	switch(regno) {
	case REG_FPIN_WPOS: return RSX_CG_WPOS;
	case REG_FPIN_COL0: return RSX_CG_COLOR0;
	case REG_FPIN_COL1: return RSX_CG_COLOR0 + 1;
	case REG_FPIN_FOGC: return RSX_CG_FOGCOORD;
	case REG_FPIN_FACE: return RSX_CG_FACE;
	default: return RSX_CG_TEXCOORD0 + regno - REG_FPIN_TEX0;
	}
}

static void AddVarying(RsxCgBinary *bin, const char *name, Symbol *s, int paramno)
{
	char sub[512];
	const Binding *b;
	Symbol *m;
	int reg, mask, res;

	if(GetCategory(s->type) == TYPE_CATEGORY_STRUCT) {
		for(m = s->type->str.members->symbols; m; m = m->next) {
			snprintf(sub, sizeof(sub), "%s.%s", name, GetAtomString(atable, m->name));
			AddVarying(bin, sub, m, paramno);
		}
		return;
	}
	b = s->details.var.bind;
	if(!b || b->none.kind != BK_CONNECTOR || (b->none.properties & BIND_HIDDEN))
		return;
	if(IsVaryingRows(s->type) && s->details.var.semantics) {
		/* one record per element, with the array's semantic and the element's register; a matrix also
		   has its own before, as the reference compiler writes it, and all are referenced if a row is */
		Symbol *conn = (b->none.properties & BIND_INPUT) ? Cg->theHAL->varyingIn : Cg->theHAL->varyingOut;
		Symbol elem;
		RsxCgParam *p;
		int k, len, whole = -1, referenced = 0;

		if(IsMatrix(s->type, &len, NULL)) {
			whole = bin->nparams;
			RsxCgAddParam(bin, name, VaryingSemanticName(s), CgTypeOf(VaryingType(s->type)), 0, RSX_CG_VARYING, -1,
						  (b->none.properties & BIND_INPUT) ? RSX_CG_IN : RSX_CG_OUT, paramno, 0);
		}
		for(k = 0; k < s->type->arr.numels; k++) {
			m = LookUpLocalSymbol(conn->type->str.members, ArrayElementSemantic(s->details.var.semantics, k));
			if(!m)
				continue;
			elem = *m;
			elem.details.var.semantics = s->details.var.semantics;
			elem.properties |= s->properties & SYMB_DEFAULT_SEMANTIC;
			snprintf(sub, sizeof(sub), "%s[%d]", name, k);
			AddVarying(bin, sub, &elem, paramno);
		}
		if(whole >= 0 && whole + 1 < bin->nparams) {
			for(p = bin->params + whole, k = whole; k < bin->nparams; k++)
				referenced |= bin->params[k].isReferenced;
			p->res = p[1].res;
			for(k = whole; k < bin->nparams; k++)
				bin->params[k].isReferenced = referenced;
		}
		return;
	}
	if(G.fp) {
		RsxCgAddParam(bin, name, VaryingSemanticName(s),
					  CgTypeOf(VaryingType(s->type)), FpVaryingResource(b->conn.regno, (b->none.properties & BIND_INPUT) != 0),
					  RSX_CG_VARYING, -1, (b->none.properties & BIND_INPUT) ? RSX_CG_IN : RSX_CG_OUT, paramno,
					  (b->none.properties & BIND_INPUT) ? InputReferenced(b->conn.regno) :
					  OutputWritten(b->conn.regno, b->conn.regno == REG_FPOUT_DEPTH ? 1 << RSX_FP_DEPTH_COMPONENT : 15));
	} else if(b->none.properties & BIND_INPUT) {
		RsxCgAddParam(bin, name, VaryingSemanticName(s),
					  CgTypeOf(VaryingType(s->type)), RSX_CG_ATTR0 + b->conn.regno, RSX_CG_VARYING, -1, RSX_CG_IN,
					  paramno, InputReferenced(b->conn.regno));
	} else {
		res = OutputResource(b->conn.regno, &reg, &mask);
		/* a scalar clip distance is typed by the components up to its own (CLP0, in y: float2), as
		   the reference compiler does */
		RsxCgAddParam(bin, name, VaryingSemanticName(s),
					  b->conn.regno >= REG_V2FR_CLP0 && TypeLen(s->type) == 1 ? CgFloatVector(RSX_VP_CLP_COMPONENT(b->conn.regno - REG_V2FR_CLP0) + 1) :
					  CgTypeOf(VaryingType(s->type)), res, RSX_CG_VARYING, -1, RSX_CG_OUT, paramno,
					  OutputWritten(reg, mask));
	}
}

static void CollectParameters(RsxCgBinary *bin, Symbol *program)
{
	char name[64];
	SymbolList *g;
	Symbol *s;
	Type *ret;
	int paramno = 0, i;

	for(s = program->details.fun.params; s; s = s->next, paramno++) {
		if(s->details.var.leaves) {
			SymbolList *l;	/* a uniform struct: its members, each a uniform of its own (of a varying
							   one, its samplers) */

			if(!(GetDomain(s->type) & TYPE_DOMAIN_UNIFORM) && !(s->properties & SYMB_SPLIT_VARYING))
				AddVarying(bin, GetAtomString(atable, s->name), s, paramno);
			for(l = s->details.var.leaves; l; l = l->next) {
				if(GetDomain(l->symb->type) != TYPE_DOMAIN_UNIFORM) {	/* a variable of the program's */
					if(s->properties & SYMB_SPLIT_VARYING)
						AddVarying(bin, GetAtomString(atable, l->symb->name), l->symb, paramno);
					continue;
				}
				AddUniform(bin, GetAtomString(atable, l->symb->name), l->symb->type, l->symb->details.var.bind,
						   l->symb->details.var.bind ? l->symb->details.var.bind->reg.regno : 0, paramno,
						   l->symb->details.var.semantics ? GetAtomString(atable, l->symb->details.var.semantics) : NULL,
						   l->symb->name);
			}
		} else if(GetDomain(s->type) & TYPE_DOMAIN_UNIFORM) {
			AddUniform(bin, GetAtomString(atable, s->name), s->type, s->details.var.bind,
					   s->details.var.bind ? s->details.var.bind->reg.regno : 0, paramno,
					   s->details.var.semantics ? GetAtomString(atable, s->details.var.semantics) : NULL, s->name);
		} else {
			AddVarying(bin, GetAtomString(atable, s->name), s, paramno);
		}
	}
	for(g = Cg->theHAL->uniformGlobal; g; g = g->next) {
		s = g->symb;
		if(s)
			AddUniform(bin, GetAtomString(atable, s->name), s->type, s->details.var.bind,
					   s->details.var.bind ? s->details.var.bind->reg.regno : 0, RSX_CG_PARAMNO_GLOBAL,
					   s->details.var.semantics ? GetAtomString(atable, s->details.var.semantics) : NULL, s->name);
	}
	ret = program->type->fun.rettype;
	if(GetCategory(ret) == TYPE_CATEGORY_STRUCT) {
		for(s = ret->str.members->symbols; s; s = s->next) {
			char member[512];

			snprintf(member, sizeof(member), "%s.%s", GetAtomString(atable, program->name),
					 GetAtomString(atable, s->name));
			AddVarying(bin, member, s, RSX_CG_PARAMNO_GLOBAL);
		}
	} else if(program->details.fun.retVar) {		/* "float4 main(...) : COLOR" */
		AddVarying(bin, GetAtomString(atable, program->name), program->details.fun.retVar, RSX_CG_PARAMNO_GLOBAL);
	}
	if(G.fp) {
		/* literals are stored in the instructions */
		SyncParamReg(bin);
		return;
	}
	for(i = 0; i < G.npool; i++) {
		RsxCgParam *p;
		int k;

		snprintf(name, sizeof(name), "internal-constant-%d", i);
		p = RsxCgAddParam(bin, name, NULL, CgFloatVector(G.pool[i].n), RSX_CG_C, RSX_CG_CONSTANT,
						  G.firstConst + i, RSX_CG_IN, RSX_CG_PARAMNO_CONSTANT, 1);
		p->hasDefault = 1;
		for(k = 0; k < 4; k++)
			p->defaultValue[k] = k < G.pool[i].n ? G.pool[i].v[k] : 0.0f;
	}
}

/* The program header's masks, from the registers the microcode reads and writes. */
static void ProgramHeader(RsxCgVpHeader *h)
{
	int i, k, c, out, mask;

	memset(h, 0, sizeof(*h));
	h->instructionCount = G.nucode;
	h->registerCount = 1;
	for(i = 0; i < G.nucode; i++) {
		const RsxVpInsn *in = &G.ucode[i];
		const RsxVpDst *d[2];

		d[0] = &in->vec;
		d[1] = &in->sca;
		for(k = 0; k < 3; k++) {
			if(in->src[k].type == RSX_SRC_INPUT)
				h->attributeInputMask |= 1u << in->src[k].index;
			if(in->src[k].type == RSX_SRC_TEMP && in->src[k].index + 1 > (int) h->registerCount)
				h->registerCount = in->src[k].index + 1;
		}
		for(k = 0; k < 2; k++) {
			if(d[k]->temp != RSX_VP_NO_REG && d[k]->temp + 1 > (int) h->registerCount &&
			   !(k == 0 && (in->vecOp == RSX_VEC_ARL || in->vecOp == RSX_VEC_ARR || in->vecOp == RSX_VEC_ARA)))
				h->registerCount = d[k]->temp + 1;
			out = d[k]->out;
			mask = d[k]->mask;
			if(out == RSX_VP_NO_REG)
				continue;
			if(out >= REG_V2FR_COL0 && out <= REG_V2FR_BFC1) {
				h->attributeOutputMask |= 1u << (out - REG_V2FR_COL0);
			} else if(out == RSX_VP_TEX9_HWREG && G.tex9) {
				h->attributeOutputMask |= 1u << 13;
			} else if(out == REG_V2FR_FOGC || out == REG_V2FR_PSIZ) {
				if(mask & 1)		/* fog: bit 4, point size: bit 5 */
					h->attributeOutputMask |= 1u << (out == REG_V2FR_FOGC ? 4 : 5);
				for(c = 1; c < 4; c++) {		/* clip distances in .yzw: UC0-2 / UC3-5 */
					if(mask & (1 << c)) {
						int plane = (out == REG_V2FR_FOGC ? 0 : 3) + c - 1;

						h->attributeOutputMask |= 1u << (6 + plane);
						h->userClipMask |= 2u << (4 * plane);	/* enabled, distance >= 0 */
					}
				}
			} else if(out >= REG_V2FR_TEX0 && out <= REG_V2FR_TEX7) {
				h->attributeOutputMask |= 1u << (14 + out - REG_V2FR_TEX0);
			} else if(out == REG_V2FR_TEX8) {
				h->attributeOutputMask |= 1u << 12;
			}
		}
	}
}

/*
 * Pairing the two units. An instruction word drives the vector unit and the scalar unit at once;
 * the code generator gives each instruction one unit. Before encoding, a scalar-only instruction
 * joins a nearby vector-only one when
 *   - the vector operation leaves source slot 2 to the scalar one (not ADD or MAD), neither
 *     touches the condition register or the address register, and both saturate or neither does;
 *   - the word encodes: one input register, one constant register, at most one output write;
 *   - they share no register component except by both reading it (the reference compiler never
 *     pairs a unit with one reading or writing what it writes, so neither do we), and one of them
 *     can move to the other across the instructions in between on the same terms.
 *   - both are in one block: branches, calls, returns and address pushes and pops end blocks,
 *     branch targets start them, and the targets follow the instructions that remain.
 * The listing keeps one instruction per line.
 */

/* Register components an instruction reads or writes: temps (4 per word of t), outputs, and in m
   A0/A1 (bits 0-7) and CC0/CC1 (bits 8-15). */
typedef struct VpUse { unsigned long long t[4], o; unsigned int m; } VpUse;

static void UseTemp(VpUse *u, int r, int mask)
{
	if(r >= 0 && r < 64)
		u->t[r >> 4] |= (unsigned long long) (mask & 15) << ((r & 15) * 4);
}

static void VpUses(const RsxVpInsn *in, VpUse *rd, VpUse *wr)
{
	const RsxVpSrc *s;
	const RsxVpDst *d;
	int slots = RsxVpSlots(in), i, k, mask;

	memset(rd, 0, sizeof(*rd));
	memset(wr, 0, sizeof(*wr));
	for(i = 0; i < 3; i++) {
		s = &in->src[i];
		if(!(slots & (1 << i)))
			continue;
		if(s->type == RSX_SRC_TEMP) {
			for(mask = 0, k = 0; k < 4; k++)
				mask |= 1 << (s->swz[k] & 3);
			UseTemp(rd, s->index, mask);
		} else if(s->type == RSX_SRC_CONST && s->rel) {
			rd->m |= 1u << ((s->addrReg & 1) * 4 + (s->addrSwz & 3));
		}
	}
	if(in->ccTest)
		rd->m |= 0xfu << (in->ccReg ? 12 : 8);
	if(in->ccUpdate)
		wr->m |= 0xfu << (in->ccReg ? 12 : 8);
	for(i = 0; i < 2; i++) {
		d = i ? &in->sca : &in->vec;
		if(i ? in->scaOp == RSX_SCA_NOP : in->vecOp == RSX_VEC_NOP)
			continue;
		if(!i && (in->vecOp == RSX_VEC_ARL || in->vecOp == RSX_VEC_ARR || in->vecOp == RSX_VEC_ARA)) {
			wr->m |= (unsigned int) (d->mask & 15) << ((d->temp & 1) * 4);
			continue;
		}
		UseTemp(wr, d->temp, d->mask);
		if(d->out >= 16)
			wr->o = ~0ull;
		else if(d->out >= 0)
			wr->o |= (unsigned long long) (d->mask & 15) << (d->out * 4);
	}
}

static int UsesMeet(const VpUse *a, const VpUse *b)
{
	return (a->t[0] & b->t[0]) || (a->t[1] & b->t[1]) || (a->t[2] & b->t[2]) || (a->t[3] & b->t[3]) ||
		   (a->o & b->o) || (a->m & b->m);
}

/* Do instructions a and b depend on each other (a value read or written by both, not only read)? */
static int VpDepends(const VpUse *ra, const VpUse *wa, const VpUse *rb, const VpUse *wb)
{
	return UsesMeet(wa, rb) || UsesMeet(ra, wb) || UsesMeet(wa, wb);
}

static int VecOnly(const RsxVpInsn *in)
{
	return in->vecOp != RSX_VEC_NOP && in->scaOp == RSX_SCA_NOP && in->vecOp != RSX_VEC_ARL &&
		   in->vecOp != RSX_VEC_ARR && in->vecOp != RSX_VEC_ARA && in->vecOp != RSX_VEC_TXL &&
		   !(RsxVpSlots(in) & 4) && !in->ccUpdate && !in->ccTest;
}

static int ScaOnly(const RsxVpInsn *in)
{
	return in->scaOp != RSX_SCA_NOP && in->vecOp == RSX_VEC_NOP && in->scaOp != RSX_SCA_BRI &&
		   in->scaOp != RSX_SCA_BRB && in->scaOp != RSX_SCA_CAL && in->scaOp != RSX_SCA_RET &&
		   in->scaOp != RSX_SCA_PUSHA && in->scaOp != RSX_SCA_POPA && !in->ccUpdate && !in->ccTest;
}

/* Would vector-only v and scalar-only s, co-issued, share a temp that one of them writes? The
   hardware loses every output written after such a pair: a DP3 R1.y with an RSQ R1.x reading
   R1.x left all later outputs unwritten. The register counts, not the components: the reference
   compiler never pairs ops where one unit writes a temp the other reads or writes, only ones that
   read a common temp. */
static int PairSharesTemp(const RsxVpInsn *v, const RsxVpInsn *s)
{
	int slots = RsxVpSlots(v), i;

	if(v->vec.temp != RSX_VP_NO_REG &&
	   (v->vec.temp == s->sca.temp || (s->src[2].type == RSX_SRC_TEMP && s->src[2].index == v->vec.temp)))
		return 1;
	if(s->sca.temp != RSX_VP_NO_REG) {
		for(i = 0; i < 2; i++) {
			if((slots & (1 << i)) && v->src[i].type == RSX_SRC_TEMP && v->src[i].index == s->sca.temp)
				return 1;
		}
	}
	return 0;
}

/* Can instruction x move across the live instructions strictly between from and to? */
static int VpMovable(int x, int from, int to, const VpUse *rd, const VpUse *wr, const char *dead)
{
	int k;

	for(k = from + 1; k < to; k++) {
		if(!dead[k] && VpDepends(&rd[x], &wr[x], &rd[k], &wr[k]))
			return 0;
	}
	return 1;
}

static void PairUnits(void)
{
	RsxVpInsn *c = G.ucode, m;
	VpUse *rd, *wr;
	unsigned int w[RSX_VP_UCODE_WORDS];
	char *dead;
	int n = G.nucode, i, j, k, e, l, dist, dir, at, lo = 0, hi = 0, *blk, *live;

	/* blocks: pairs form within one; a branch, call, return or push/pop is a block of its own,
	   and a branch target starts one */
	blk = (int *) calloc(n + 1, sizeof(int));
	live = (int *) calloc(n + 1, sizeof(int));
	for(i = 0; i < n; i++) {
		if(c[i].scaOp == RSX_SCA_BRI || c[i].scaOp == RSX_SCA_BRB || c[i].scaOp == RSX_SCA_CAL ||
		   c[i].scaOp == RSX_SCA_RET || c[i].scaOp == RSX_SCA_PUSHA || c[i].scaOp == RSX_SCA_POPA) {
			live[i] = live[i + 1] = 1;	/* starts of blocks */
			if((c[i].scaOp == RSX_SCA_BRI || c[i].scaOp == RSX_SCA_BRB || c[i].scaOp == RSX_SCA_CAL) &&
			   c[i].target >= 0 && c[i].target <= n)
				live[c[i].target] = 1;
		}
	}
	for(i = 1; i < n; i++)
		blk[i] = blk[i - 1] + live[i];
	rd = (VpUse *) malloc(n * sizeof(VpUse));
	wr = (VpUse *) malloc(n * sizeof(VpUse));
	dead = (char *) calloc(n, 1);
	for(i = 0; i < n; i++)
		VpUses(&c[i], &rd[i], &wr[i]);
	for(j = 0; j < n; j++) {
		if(j >= hi)						/* j's block: from lo up to hi */
			for(lo = j, hi = j + 1; hi < n && blk[hi] == blk[j]; hi++)
				;
		if(dead[j] || !ScaOnly(&c[j]))
			continue;
		for(dist = 1; j - dist >= lo || j + dist < hi; dist++) {
			for(dir = -1; dir <= 1; dir += 2) {
				i = j + dir * dist;
				if(i < lo || i >= hi || dead[i] || !VecOnly(&c[i]) || c[i].sat != c[j].sat)
					continue;
				e = i < j ? i : j;
				l = i < j ? j : i;
				if(VpDepends(&rd[e], &wr[e], &rd[l], &wr[l]) || PairSharesTemp(&c[i], &c[j]))
					continue;
				if(VpMovable(l, e, l, rd, wr, dead))
					at = e;					/* the later one moves up */
				else if(VpMovable(e, e, l, rd, wr, dead))
					at = l;					/* the earlier one moves down */
				else
					continue;
				m = c[i];
				m.scaOp = c[j].scaOp;
				m.sca = c[j].sca;
				m.src[2] = c[j].src[2];
				if(RsxVpEncode(&m, w))
					continue;
				c[at] = m;
				for(k = 0; k < 4; k++) {
					rd[at].t[k] = rd[i].t[k] | rd[j].t[k];
					wr[at].t[k] = wr[i].t[k] | wr[j].t[k];
				}
				rd[at].o = rd[i].o | rd[j].o;
				wr[at].o = wr[i].o | wr[j].o;
				rd[at].m = rd[i].m | rd[j].m;
				wr[at].m = wr[i].m | wr[j].m;
				dead[at == e ? l : e] = 1;
				goto paired;
			}
		}
	paired:
		;
	}
	for(i = k = 0; i <= n; i++) {		/* live[i]: the new index of the first live one from i */
		live[i] = k;
		if(i < n && !dead[i]) {
			c[k] = c[i];
			G.uline[k++] = G.uline[i];
		}
	}
	G.nucode = k;
	for(i = 0; i < k; i++) {
		if((c[i].scaOp == RSX_SCA_BRI || c[i].scaOp == RSX_SCA_BRB || c[i].scaOp == RSX_SCA_CAL) &&
		   c[i].target >= 0 && c[i].target <= n)
			c[i].target = live[c[i].target];
	}
	free(rd);
	free(wr);
	free(dead);
	free(blk);
	free(live);
}

static int VpFind(int *parent, int x)
{
	while(parent[x] != x)
		x = parent[x] = parent[parent[x]];
	return x;
}

/*
 * Renames the temps of a program without branches for pairing: each value (a write and the reads
 * it reaches; a conditional write joins the value it updates; one operand's components are one
 * value) goes, in its components, to one of the first pool registers, the one idle longest, so
 * that unrelated values stop sharing registers. 0 if the values do not fit.
 */
static int VpRename(int pool)
{
	RsxVpInsn *c = G.ucode;
	int n = G.nucode, i, k, j, r, q, best, nv = 0, cap = 64, ok = 1;
	int cur[32][4], *parent, *start, *end, *reg, *comps, *pin, *srcV, *dstV, *order, busyEnd, idle;
	const RsxVpDst *d;

	if(pool > 32)
		return 0;
	parent = (int *) malloc(cap * sizeof(int));
	srcV = (int *) malloc((n * 3 + 1) * sizeof(int));
	dstV = (int *) malloc((n * 2 + 1) * sizeof(int));
	for(r = 0; r < 32; r++)
		for(k = 0; k < 4; k++)
			cur[r][k] = -1;
#define VP_NEWV(x) do { if(nv == cap) parent = (int *) realloc(parent, (cap *= 2) * sizeof(int)); \
		parent[nv] = nv; (x) = nv++; } while(0)
#define VP_FIND(x) VpFind(parent, (x))
	start = end = reg = comps = pin = order = NULL;
	for(i = 0; i < n && ok; i++) {
		int slots = RsxVpSlots(&c[i]);

		for(k = 0; k < 3; k++) {
			srcV[i * 3 + k] = -1;
			if(!(slots & (1 << k)) || c[i].src[k].type != RSX_SRC_TEMP)
				continue;
			r = c[i].src[k].index;
			for(j = 0; j < 4; j++) {
				int x = cur[r][c[i].src[k].swz[j] & 3];

				if(x < 0) {				/* read before any write: stays where it is */
					VP_NEWV(x);
					cur[r][c[i].src[k].swz[j] & 3] = x;
				}
				if(srcV[i * 3 + k] < 0)
					srcV[i * 3 + k] = x;
				else
					parent[VP_FIND(x)] = VP_FIND(srcV[i * 3 + k]);
			}
		}
		for(k = 0; k < 2; k++) {
			d = k ? &c[i].sca : &c[i].vec;
			dstV[i * 2 + k] = -1;
			if((k ? c[i].scaOp == RSX_SCA_NOP : c[i].vecOp == RSX_VEC_NOP) || d->temp == RSX_VP_NO_REG ||
			   (!k && (c[i].vecOp == RSX_VEC_ARL || c[i].vecOp == RSX_VEC_ARR || c[i].vecOp == RSX_VEC_ARA)))
				continue;
			if(d->temp < 0 || d->temp >= 32) {
				ok = 0;
				break;
			}
			VP_NEWV(dstV[i * 2 + k]);
			for(j = 0; j < 4; j++) {
				if(!(d->mask & (1 << j)))
					continue;
				if(c[i].ccTest && cur[d->temp][j] >= 0)	/* updates the value */
					parent[VP_FIND(cur[d->temp][j])] = VP_FIND(dstV[i * 2 + k]);
				cur[d->temp][j] = dstV[i * 2 + k];
			}
		}
	}
	if(ok) {
		start = (int *) malloc(nv * sizeof(int));
		end = (int *) malloc(nv * sizeof(int));
		reg = (int *) malloc(nv * sizeof(int));
		comps = (int *) calloc(nv, sizeof(int));
		pin = (int *) calloc(nv, sizeof(int));
		order = (int *) malloc(nv * sizeof(int));
		for(k = 0; k < nv; k++) {
			start[k] = n;
			end[k] = -1;
			reg[k] = -1;
		}
		/* lifetimes, components and the register each value has now */
		for(i = 0; i < n; i++) {
			for(k = 0; k < 3; k++) {
				int x = srcV[i * 3 + k], m = 0;

				if(x < 0)
					continue;
				x = VP_FIND(x);
				for(j = 0; j < 4; j++)
					m |= 1 << (c[i].src[k].swz[j] & 3);
				comps[x] |= m;
				if(reg[x] < 0) {		/* a read before the first write */
					reg[x] = c[i].src[k].index;
					if(start[x] > i) {
						start[x] = 0;
						pin[x] = 1;
					}
				}
				if(i > end[x])
					end[x] = i;
			}
			for(k = 0; k < 2; k++) {
				int x = dstV[i * 2 + k];

				if(x < 0)
					continue;
				x = VP_FIND(x);
				d = k ? &c[i].sca : &c[i].vec;
				comps[x] |= d->mask;
				reg[x] = d->temp;
				if(i < start[x] && !pin[x])
					start[x] = i;
				if(i > end[x])
					end[x] = i;
			}
		}
		/* pinned values first, then by start */
		for(k = j = 0; k < nv; k++) {
			if(VP_FIND(k) == k)
				order[j++] = k;
		}
		nv = j;
		for(i = 1; i < nv; i++) {
			int x = order[i];

			for(k = i; k > 0 && (pin[order[k - 1]] < pin[x] ||
				(pin[order[k - 1]] == pin[x] && start[order[k - 1]] > start[x])); k--)
				order[k] = order[k - 1];
			order[k] = x;
		}
		for(i = 0; i < nv && ok; i++) {
			int x = order[i];

			if(pin[x]) {
				if(reg[x] >= pool)
					ok = 0;
				continue;
			}
			best = -1;
			idle = 0;
			for(q = 0; q < pool; q++) {
				busyEnd = -1;
				for(k = 0; k < i; k++) {
					int y = order[k];

					if(reg[y] != q || !(comps[y] & comps[x]))
						continue;
					if((start[y] < end[x] && start[x] < end[y]) || start[x] == start[y])
						break;
					if(end[y] <= start[x] && end[y] > busyEnd)
						busyEnd = end[y];
				}
				if(k < i)
					continue;
				if(best < 0 || busyEnd < idle) {
					best = q;
					idle = busyEnd;
				}
			}
			if(best < 0)
				ok = 0;
			else
				reg[x] = best;
		}
	}
	if(ok) {
		for(i = 0; i < n; i++) {
			for(k = 0; k < 3; k++) {
				if(srcV[i * 3 + k] >= 0)
					c[i].src[k].index = reg[VP_FIND(srcV[i * 3 + k])];
			}
			for(k = 0; k < 2; k++) {
				if(dstV[i * 2 + k] >= 0)
					(k ? &c[i].sca : &c[i].vec)->temp = reg[VP_FIND(dstV[i * 2 + k])];
			}
		}
	}
#undef VP_NEWV
#undef VP_FIND
	free(parent);
	free(srcV);
	free(dstV);
	free(start);
	free(end);
	free(reg);
	free(comps);
	free(pin);
	free(order);
	return ok;
}

/* Do a and b read the same sources in the same way (the slots op reads)? */
static int SameVpSources(const RsxVpInsn *a, const RsxVpInsn *b)
{
	int slots = RsxVpSlots(a), i;

	for(i = 0; i < 3; i++) {
		const RsxVpSrc *x = &a->src[i], *y = &b->src[i];

		if(!(slots & (1 << i)))
			continue;
		if(x->type != y->type || x->index != y->index || memcmp(x->swz, y->swz, 4) || x->neg != y->neg ||
		   x->abs != y->abs || x->rel != y->rel || (x->rel && (x->addrReg != y->addrReg || x->addrSwz != y->addrSwz)))
			return 0;
	}
	return 1;
}

/* A vector op alone that writes one register, a temp or an output, and no condition. */
static int VpSingleWrite(const RsxVpInsn *in)
{
	return in->vecOp != RSX_VEC_NOP && in->scaOp == RSX_SCA_NOP && in->vecOp != RSX_VEC_ARL &&
		   in->vecOp != RSX_VEC_ARR && in->vecOp != RSX_VEC_ARA && in->vecOp != RSX_VEC_TXL && !in->ccUpdate &&
		   !in->ccTest && (in->vec.temp == RSX_VP_NO_REG) != (in->vec.out == RSX_VP_NO_REG) && in->vec.out < 16;
}

/*
 * A value written to a temp and to an output by two instructions, written by one with both
 * destinations ("MOV o[0].xy R1.xy, v[0]", as the reference compiler does): the same operation
 * of the same sources into a temp and into an output, or an output's MOV of a temp right as it
 * was computed ("MUL R0, ...; MOV o[1], R0"), in the same components. A MOV_SAT of a temp read
 * nowhere else: the instruction computing it writes the output alone, with _SAT. Programs without
 * branches.
 */
static void JoinOutputWritesVp(void)
{
	RsxVpInsn *c = G.ucode;
	VpUse *rd, *wr, wo;
	int n = G.nucode, i, j, k, ok, any = 1;

	for(i = 0; i < n; i++)
		if(c[i].scaOp == RSX_SCA_BRI || c[i].scaOp == RSX_SCA_BRB || c[i].scaOp == RSX_SCA_CAL ||
		   c[i].scaOp == RSX_SCA_RET || c[i].scaOp == RSX_SCA_PUSHA || c[i].scaOp == RSX_SCA_POPA)
			return;
	rd = (VpUse *) malloc((n + 1) * sizeof(VpUse));
	wr = (VpUse *) malloc((n + 1) * sizeof(VpUse));
	while(any) {
		any = 0;
		n = G.nucode;
		for(i = 0; i < n; i++)
			VpUses(&c[i], &rd[i], &wr[i]);
		for(i = 0; i < n && !any; i++) {
			if(!VpSingleWrite(&c[i]))
				continue;
			for(j = i + 1; j < n && !any; j++) {
				int iTemp = c[i].vec.temp != RSX_VP_NO_REG, same, copy = 0, sat = 0, dot = 0;

				if(!VpSingleWrite(&c[j]) || (c[j].vec.temp != RSX_VP_NO_REG) == iTemp)
					continue;
				if(c[j].vec.mask != c[i].vec.mask) {
					/* "DPH R0.z, ...; MOV o[5].y, R0.z": a dot's value is in every element, so
					   it can be written where the copy goes (the temp read nowhere else) */
					int cm = c[i].vec.mask;

					if(!iTemp || (c[i].vecOp != RSX_VEC_DP3 && c[i].vecOp != RSX_VEC_DP4 &&
								  c[i].vecOp != RSX_VEC_DPH) || (cm & (cm - 1)) || c[j].vecOp != RSX_VEC_MOV ||
					   c[j].src[0].type != RSX_SRC_TEMP || c[j].src[0].index != c[i].vec.temp ||
					   c[j].src[0].neg || c[j].src[0].abs || c[i].sat)
						continue;
					for(k = 0; k < 4; k++)
						if(((c[j].vec.mask >> k) & 1) && (1 << c[j].src[0].swz[k]) != cm)
							break;
					if(k < 4)
						continue;
					dot = sat = 1;		/* the temp's other reads checked as for a MOV_SAT */
				}
				if(!dot && c[j].sat != c[i].sat) {
					/* "MUL R0.x, ...; MOV_SAT o[1].x, R0.x" with R0.x read nowhere else:
					   "MUL_SAT o[1].x, ...", as the reference compiler */
					if(!c[j].sat || !iTemp)
						continue;
					sat = 1;
				}
				same = !sat && c[j].vecOp == c[i].vecOp && SameVpSources(&c[i], &c[j]) && !UsesMeet(&wr[i], &rd[j]);
				if(dot)
					copy = 1;
				else if(!same && iTemp && c[j].vecOp == RSX_VEC_MOV && c[j].src[0].type == RSX_SRC_TEMP &&
				   c[j].src[0].index == c[i].vec.temp && !c[j].src[0].neg && !c[j].src[0].abs) {
					copy = 1;
					for(k = 0; k < 4; k++)
						if(((c[j].vec.mask >> k) & 1) && c[j].src[0].swz[k] != k)
							copy = 0;
				}
				if(!same && !copy)
					continue;
				if(sat) {
					/* the temp read by j alone, up to where it is written again */
					for(k = i + 1; k < n; k++) {
						if(k == j)
							continue;
						if(UsesMeet(&rd[k], &wr[i]))
							break;
						if(!c[k].ccTest && (wr[k].t[0] & wr[i].t[0]) == wr[i].t[0] &&
						   (wr[k].t[1] & wr[i].t[1]) == wr[i].t[1] && (wr[k].t[2] & wr[i].t[2]) == wr[i].t[2] &&
						   (wr[k].t[3] & wr[i].t[3]) == wr[i].t[3]) {
							k = n;
							break;
						}
					}
					if(k < n)
						continue;
				}
				/* between them: the sources of j kept, the components written kept (the temp's also
				   unread where its write moves earlier) */
				memset(&wo, 0, sizeof(wo));
				wo.o = iTemp ? wr[j].o : wr[i].o;
				ok = 1;
				for(k = i + 1; k < j && ok; k++) {
					if(UsesMeet(&wr[k], &wo) || (!copy && UsesMeet(&wr[k], &rd[j])) ||
					   (copy && UsesMeet(&wr[k], &wr[i])) ||
					   (!iTemp && (UsesMeet(&wr[k], &wr[j]) || UsesMeet(&rd[k], &wr[j]))))
						ok = 0;
				}
				if(!ok)
					continue;
				if(sat) {
					c[i].vec.out = c[j].vec.out;
					c[i].vec.temp = RSX_VP_NO_REG;
					c[i].vec.mask = c[j].vec.mask;
					c[i].sat = c[j].sat;
				} else if(iTemp)
					c[i].vec.out = c[j].vec.out;
				else
					c[i].vec.temp = c[j].vec.temp;
				memmove(&c[j], &c[j + 1], (n - j - 1) * sizeof(RsxVpInsn));
				memmove(&G.uline[j], &G.uline[j + 1], (n - j - 1) * sizeof(int));
				G.nucode--;
				any = 1;
			}
		}
	}
	free(rd);
	free(wr);
}

static int VpBranchInsn(const RsxVpInsn *in);
static int VpWritesTemp(const RsxVpInsn *in, int r, int c);
static int VpReadsTemp(const RsxVpInsn *in, int r, int c);
static int VpSrcComps(const RsxVpInsn *in, int slot);
static int VpPerElementOp(int op);
static int VpTempLiveness(unsigned long long *live, int resolved);

/*
 * "DP4 R0.x, ...; DP4 R0.y, ...; ...; MAD R0.y, R0.y, ...; MOV o[0], R0": the instruction that
 * last writes each element of a temp an output copies writes that element of the output too, and
 * the copy goes (as the reference compiler, "DP4 o[0].x, ..."). Each such instruction a vector op
 * alone writing only elements the copy takes, unconditionally, its temp write kept; none of the
 * output elements written between it and the copy. Programs without branches.
 */
static void SplitOutputCopiesVp(void)
{
	RsxVpInsn *c = G.ucode;
	int n = G.nucode, i, j, k, e, w[4], ok, any = 1;

	for(i = 0; i < n; i++)
		if(VpBranchInsn(&c[i]))
			return;
	while(any) {
		any = 0;
		n = G.nucode;
		for(j = 0; j < n && !any; j++) {
			RsxVpInsn *m = &c[j];
			int r, M, o;

			if(m->vecOp != RSX_VEC_MOV || m->scaOp != RSX_SCA_NOP || m->ccTest || m->ccUpdate || m->sat ||
			   m->vec.out == RSX_VP_NO_REG || m->vec.out >= 16 || m->vec.temp != RSX_VP_NO_REG ||
			   m->src[0].type != RSX_SRC_TEMP || m->src[0].neg || m->src[0].abs)
				continue;
			r = m->src[0].index;
			M = m->vec.mask;
			o = m->vec.out;
			for(e = 0, ok = 1; e < 4; e++)
				if((M >> e) & 1 && m->src[0].swz[e] != e)
					ok = 0;
			if(!ok)
				continue;
			/* the last writer of each element */
			for(e = 0; e < 4; e++) {
				w[e] = -1;
				if(!((M >> e) & 1))
					continue;
				for(k = j - 1; k >= 0 && !VpWritesTemp(&c[k], r, e); k--)
					;
				w[e] = k;
				if(k < 0)
					ok = 0;
			}
			for(e = 0; e < 4 && ok; e++) {
				const RsxVpInsn *x;
				int t;

				if(w[e] < 0)
					continue;
				x = &c[w[e]];
				if(x->vecOp == RSX_VEC_NOP || x->scaOp != RSX_SCA_NOP || x->vecOp == RSX_VEC_ARL ||
				   x->vecOp == RSX_VEC_ARR || x->vecOp == RSX_VEC_ARA || x->vecOp == RSX_VEC_TXL || x->ccTest || x->ccUpdate ||
				   x->vec.temp != r || x->vec.out != RSX_VP_NO_REG || (x->vec.mask & ~M))
					ok = 0;
				/* it is the last writer of all it writes */
				for(t = 0; t < 4 && ok; t++)
					if((x->vec.mask >> t) & 1 && w[t] != w[e])
						ok = 0;
				/* no write of those output elements between it and the copy */
				for(t = w[e] + 1; t < j && ok; t++) {
					const RsxVpDst *d[2];
					int q;

					d[0] = c[t].vecOp != RSX_VEC_NOP ? &c[t].vec : NULL;
					d[1] = c[t].scaOp != RSX_SCA_NOP ? &c[t].sca : NULL;
					for(q = 0; q < 2; q++)
						if(d[q] && (d[q]->out >= 16 || (d[q]->out == o && (d[q]->mask & x->vec.mask))))
							ok = 0;
				}
			}
			if(!ok)
				continue;
			for(e = 0; e < 4; e++)
				if(w[e] >= 0)
					c[w[e]].vec.out = o;
			memmove(&c[j], &c[j + 1], (n - j - 1) * sizeof(RsxVpInsn));
			memmove(&G.uline[j], &G.uline[j + 1], (n - j - 1) * sizeof(int));
			G.nucode--;
			any = 1;
		}
	}
}

/*
 * "DPH o[0].x, v[0], c[0]; ...; DPH o[8].x, v[0], c[0]; ...": instructions computing again what
 * earlier ones wrote into another output, each writing elements of one output o, go; the earlier
 * ones also write those elements of a free temp, and one MOV writes o from it where the last of
 * them was (the reference compiler computes the value once and copies it to both). Only where at
 * least two go, their elements apart; what each reads unchanged since the earlier one, o's
 * elements written by nothing else between the first and the last. Programs without branches.
 */
static void SharedOutputValuesVp(void)
{
	RsxVpInsn *c = G.ucode;
	VpUse *rd, *wr;
	int n = G.nucode, i, j, k, o, r, *src, nm, last, first, mask, ok, used, e;

	for(i = 0; i < n; i++)
		if(VpBranchInsn(&c[i]) || G.uline[i] < 0)
			return;
	rd = (VpUse *) malloc((n + 1) * sizeof(VpUse));
	wr = (VpUse *) malloc((n + 1) * sizeof(VpUse));
	src = (int *) malloc((n + 1) * sizeof(int));
	for(o = 0; o < 16; o++) {
		n = G.nucode;
		for(i = 0; i < n; i++)
			VpUses(&c[i], &rd[i], &wr[i]);
		/* each instruction writing o alone: the earlier one it repeats */
		nm = 0;
		mask = 0;
		first = last = -1;
		ok = 1;
		for(j = 0; j < n; j++) {
			src[j] = -1;
			if(!VpSingleWrite(&c[j]) || c[j].vec.out != o || c[j].vec.temp != RSX_VP_NO_REG)
				continue;
			for(i = j - 1; i >= 0; i--) {
				if(VpSingleWrite(&c[i]) && c[i].vec.out != RSX_VP_NO_REG && c[i].vec.out != o &&
				   c[i].vec.temp == RSX_VP_NO_REG && c[i].vecOp == c[j].vecOp && c[i].sat == c[j].sat &&
				   c[i].vec.mask == c[j].vec.mask && SameVpSources(&c[i], &c[j]))
					break;
				if(UsesMeet(&wr[i], &rd[j]))
					i = 0;		/* what j reads changes: no earlier one */
			}
			if(i < 0)
				continue;
			if(mask & c[j].vec.mask) {
				ok = 0;
				break;
			}
			src[j] = i;
			mask |= c[j].vec.mask;
			nm++;
			if(first < 0)
				first = j;
			last = j;
		}
		if(!ok || nm < 2)
			continue;
		/* o's elements: no other write between the first and the last */
		for(k = first; k < last && ok; k++)
			if(src[k] < 0 && ((wr[k].o >> (o * 4)) & mask))
				ok = 0;
		/* a temp nothing mentions from the first earlier one to the last */
		for(i = first, k = first; k <= last; k++)
			if(src[k] >= 0 && src[k] < i)
				i = src[k];
		for(r = 0; r < 32 && ok; r++) {
			for(k = i, used = 0; k <= last && !used; k++)
				for(e = 0; e < 4; e++)
					if(VpReadsTemp(&c[k], r, e) || VpWritesTemp(&c[k], r, e))
						used = 1;
			/* (nor an element written before and read after: until it is written again, whatever a
			   condition says) */
			for(e = 0; e < 4 && !used; e++)
				for(k = last + 1; k < n && !used; k++) {
					if(VpReadsTemp(&c[k], r, e))
						used = 1;
					else if(VpWritesTemp(&c[k], r, e) && !c[k].ccTest)
						break;
				}
			if(!used)
				break;
		}
		if(!ok || r >= 32)
			continue;
		for(k = first; k <= last; k++)
			if(src[k] >= 0)
				c[src[k]].vec.temp = r;
		/* the last becomes the copy; the others go */
		c[last].vecOp = RSX_VEC_MOV;
		c[last].sat = 0;
		c[last].vec.mask = mask;
		memset(&c[last].src[0], 0, sizeof(c[last].src[0]));
		c[last].src[0].type = RSX_SRC_TEMP;
		c[last].src[0].index = r;
		for(e = 0; e < 4; e++)
			c[last].src[0].swz[e] = (unsigned char) e;
		c[last].src[1] = c[last].src[2] = RsxVpMakeSrc(RSX_SRC_TEMP, 0);
		for(k = last - 1, j = n; k >= first; k--) {
			if(src[k] < 0)
				continue;
			memmove(&c[k], &c[k + 1], (G.nucode - k - 1) * sizeof(RsxVpInsn));
			memmove(&G.uline[k], &G.uline[k + 1], (G.nucode - k - 1) * sizeof(int));
			G.nucode--;
		}
	}
	free(rd);
	free(wr);
	free(src);
}

/* Pairs the units (PairUnits), in a program without branches also after renaming the temps with a
   few more registers (VpRename), and keeps the program with fewest instructions. */
static void PairRenamed(void)
{
	RsxVpInsn *orig, *best = NULL;
	int *origLines, *bestLines = NULL, n = G.nucode, i, k, regs = 0, pool, bestN;

	if(n <= 0)				/* WriteBinary has checked; this tells the compiler the sizes are small */
		return;
	for(i = 0; i < n; i++) {
		if(G.ucode[i].scaOp == RSX_SCA_BRI || G.ucode[i].scaOp == RSX_SCA_BRB ||
		   G.ucode[i].scaOp == RSX_SCA_CAL || G.ucode[i].scaOp == RSX_SCA_RET) {
			PairUnits();		/* no renaming with branches */
			return;
		}
		for(k = 0; k < 3; k++) {
			if(G.ucode[i].src[k].type == RSX_SRC_TEMP && G.ucode[i].src[k].index + 1 > regs)
				regs = G.ucode[i].src[k].index + 1;
		}
		if(G.ucode[i].vec.temp != RSX_VP_NO_REG && G.ucode[i].vec.temp + 1 > regs)
			regs = G.ucode[i].vec.temp + 1;
		if(G.ucode[i].sca.temp != RSX_VP_NO_REG && G.ucode[i].sca.temp + 1 > regs)
			regs = G.ucode[i].sca.temp + 1;
	}
	orig = (RsxVpInsn *) malloc(n * sizeof(RsxVpInsn));
	origLines = (int *) malloc((n + 1) * sizeof(int));
	memcpy(orig, G.ucode, n * sizeof(RsxVpInsn));
	memcpy(origLines, G.uline, n * sizeof(int));
	PairUnits();
	bestN = G.nucode;
	for(pool = regs; pool <= regs + 4 && pool <= 32; pool++) {
		memcpy(G.ucode, orig, n * sizeof(RsxVpInsn));
		memcpy(G.uline, origLines, n * sizeof(int));
		G.nucode = n;
		if(!VpRename(pool))
			continue;
		PairUnits();
		if(G.nucode < bestN) {
			bestN = G.nucode;
			if(!best) {
				best = (RsxVpInsn *) malloc(n * sizeof(RsxVpInsn));
				bestLines = (int *) malloc((n + 1) * sizeof(int));
			}
			memcpy(best, G.ucode, bestN * sizeof(RsxVpInsn));
			memcpy(bestLines, G.uline, bestN * sizeof(int));
		}
	}
	if(best) {
		memcpy(G.ucode, best, bestN * sizeof(RsxVpInsn));
		memcpy(G.uline, bestLines, bestN * sizeof(int));
		G.nucode = bestN;
	} else {				/* the plain pairing again */
		memcpy(G.ucode, orig, n * sizeof(RsxVpInsn));
		memcpy(G.uline, origLines, n * sizeof(int));
		G.nucode = n;
		PairUnits();
	}
	free(orig);
	free(origLines);
	free(best);
	free(bestLines);
}

/*
 * What a vertex program can still do in fewer instructions, once its registers are settled (TidyVp):
 * the instructions have their branch targets, and one unit each. Every step works in one straight
 * stretch, from an instruction to where the next one starts (VpStretches).
 */

/* start[i]: instruction i starts a stretch: a branch is one of its own, a branch target starts one. */
static char *VpStretches(void)
{
	const RsxVpInsn *c = G.ucode;
	int n = G.nucode, i;
	char *start = (char *) calloc(n + 2, 1);

	start[0] = start[n] = 1;
	for(i = 0; i < n; i++)
		if(VpBranchInsn(&c[i])) {
			start[i] = start[i + 1] = 1;
			if(c[i].scaOp != RSX_SCA_RET && c[i].target >= 0 && c[i].target <= n)
				start[c[i].target] = 1;
		}
	return start;
}

static void VpDropInsn(int j)
{
	int i;

	memmove(&G.ucode[j], &G.ucode[j + 1], (G.nucode - j - 1) * sizeof(RsxVpInsn));
	memmove(&G.uline[j], &G.uline[j + 1], (G.nucode - j - 1) * sizeof(int));
	G.nucode--;
	for(i = 0; i < G.nucode; i++)
		if(VpBranchInsn(&G.ucode[i]) && G.ucode[i].target > j)
			G.ucode[i].target--;
}

/* Puts in before instruction j, in its stretch. */
static void VpPutInsn(int j, const RsxVpInsn *in)
{
	int i;

	if(G.nucode == G.maxucode) {
		G.maxucode *= 2;
		G.ucode = (RsxVpInsn *) realloc(G.ucode, G.maxucode * sizeof(RsxVpInsn));
		G.uline = (int *) realloc(G.uline, G.maxucode * sizeof(int));
	}
	memmove(&G.ucode[j + 1], &G.ucode[j], (G.nucode - j) * sizeof(RsxVpInsn));
	memmove(&G.uline[j + 1], &G.uline[j], (G.nucode - j) * sizeof(int));
	G.ucode[j] = *in;
	G.nucode++;
	for(i = 0; i < G.nucode; i++)
		if(VpBranchInsn(&G.ucode[i]) && G.ucode[i].target > j)
			G.ucode[i].target++;
}

/* A temp the program does not mention, -1 without one. */
static int VpUnusedTemp(void)
{
	TempMask used = 0;
	int i, k;

	for(i = 0; i < G.nucode; i++) {
		const RsxVpInsn *in = &G.ucode[i];

		for(k = 0; k < 3; k++)
			if(in->src[k].type == RSX_SRC_TEMP)
				used |= TBIT(in->src[k].index);
		if(in->vec.temp != RSX_VP_NO_REG)
			used |= TBIT(in->vec.temp);
		if(in->sca.temp != RSX_VP_NO_REG)
			used |= TBIT(in->sca.temp);
	}
	for(i = 0; i < 32; i++)
		if(!(used & TBIT(i)))
			return i;
	return -1;
}

/* An operation of the vector unit (lookups too) that writes a temp, an output or both, always. */
static int VpPlainWrite(const RsxVpInsn *in)
{
	return VpSingleWrite(in) || (in->vecOp == RSX_VEC_TXL && in->scaOp == RSX_SCA_NOP && !in->ccTest && !in->ccUpdate);
}

/* Is element e of temp r, written before instruction t, still read from t on? live: VpTempLiveness's. */
static int VpReadLater(int t, int r, int e, const char *start, const unsigned long long *live)
{
	for(; !start[t]; t++) {
		if(VpReadsTemp(&G.ucode[t], r, e))
			return 1;
		if(VpWritesTemp(&G.ucode[t], r, e) && !G.ucode[t].ccTest)
			return 0;
	}
	return (int) ((live[t * 4 + e] >> r) & 1);
}

/* Does an instruction from a up to b (not b) write one of what x reads? */
static int VpSourcesWritten(const RsxVpInsn *x, int a, int b)
{
	VpUse rd, wr, r, w;

	VpUses(x, &rd, &wr);
	for(; a < b; a++) {
		VpUses(&G.ucode[a], &r, &w);
		if(UsesMeet(&w, &rd))
			return 1;
	}
	return 0;
}

/*
 * "MOV R0.xy, c[7]; MOV o[0], R0.xyxy": the readers of a copy read what it copied, where all of
 * them can, and the copy goes.
 */
static int VpForwardCopy(int i, const char *start, const unsigned long long *live)
{
	RsxVpInsn *c = G.ucode, x[8];
	const RsxVpSrc *s = &c[i].src[0];
	int r = c[i].vec.temp, left = c[i].vec.mask, lost = 0, at[8], nx = 0, t, k, e, m;

	if(!VpSingleWrite(&c[i]) || c[i].vecOp != RSX_VEC_MOV || c[i].sat || r == RSX_VP_NO_REG ||
	   c[i].vec.out != RSX_VP_NO_REG || s->rel || (s->type == RSX_SRC_TEMP && s->index == r))
		return 0;
	for(t = i + 1; !start[t] && left; t++) {
		int changed = 0;

		if(nx == 8)
			return 0;
		x[nx] = c[t];
		for(k = 0; k < 3; k++) {
			RsxVpSrc *o = &x[nx].src[k];

			if(o->type != RSX_SRC_TEMP || o->index != r || !((m = VpSrcComps(&c[t], k)) & left))
				continue;
			if((m & ~left) || (m & lost))
				return 0;
			for(e = 0; e < 4; e++)
				o->swz[e] = s->swz[o->swz[e] & 3];
			if(!o->abs) {
				o->neg ^= s->neg;
				o->abs = s->abs;
			}
			o->type = s->type;
			o->index = s->index;
			changed = 1;
		}
		if(changed) {
			unsigned int w[RSX_VP_UCODE_WORDS];

			if(RsxVpEncode(&x[nx], w))
				return 0;
			at[nx++] = t;
		}
		for(e = 0; e < 4; e++) {
			if((left >> e) & 1 && VpWritesTemp(&c[t], r, e)) {
				if(c[t].ccTest)
					return 0;
				left &= ~(1 << e);
			}
			if(s->type == RSX_SRC_TEMP && VpWritesTemp(&c[t], s->index, s->swz[e] & 3))
				lost |= 1 << e;
		}
	}
	for(e = 0; e < 4; e++)
		if((left >> e) & 1 && (live[t * 4 + e] >> r) & 1)
			return 0;
	for(k = 0; k < nx; k++)
		c[at[k]] = x[k];
	VpDropInsn(i);
	return 1;
}

/*
 * "MOV o[0], v[0]; MOV o[0](NE.x), v[8]; MUL o[0](EQ.x), ...": of two writes of the same elements
 * where a condition holds and where not, the first can always write: the second still wins where
 * it writes. And a write of what is written again before anything reads it goes.
 */
static int VpWrittenAgain(int i, const char *start)
{
	RsxVpInsn *c = G.ucode;
	const RsxVpDst *d = c[i].vecOp != RSX_VEC_NOP ? &c[i].vec : &c[i].sca;
	int t, e, left = d->mask, both = c[i].ccTest && (c[i].cond == RSX_COND_NE || c[i].cond == RSX_COND_EQ);

	if(VpBranchInsn(&c[i]) || (c[i].vecOp != RSX_VEC_NOP) == (c[i].scaOp != RSX_SCA_NOP) || c[i].ccUpdate ||
	   c[i].vecOp == RSX_VEC_ARL || c[i].vecOp == RSX_VEC_ARR || c[i].vecOp == RSX_VEC_ARA || d->out >= 16 ||
	   (d->temp == RSX_VP_NO_REG) == (d->out == RSX_VP_NO_REG))
		return 0;
	for(t = i + 1; !start[t]; t++) {
		const RsxVpDst *w = c[t].vecOp != RSX_VEC_NOP ? &c[t].vec : &c[t].sca;
		int same = w->temp == d->temp && w->out == d->out && c[t].vecOp != RSX_VEC_ARL && c[t].vecOp != RSX_VEC_ARR &&
				   c[t].vecOp != RSX_VEC_ARA && (c[t].vecOp == RSX_VEC_NOP || c[t].scaOp == RSX_SCA_NOP);

		if(d->temp != RSX_VP_NO_REG)
			for(e = 0; e < 4; e++)
				if((d->mask >> e) & 1 && VpReadsTemp(&c[t], d->temp, e))
					return 0;
		if(both && same && c[t].ccTest && c[t].ccReg == c[i].ccReg && w->mask == d->mask &&
		   c[t].cond == (c[i].cond == RSX_COND_NE ? RSX_COND_EQ : RSX_COND_NE)) {
			for(e = 0; e < 4; e++)
				if((d->mask >> e) & 1 && c[t].ccSwz[e] != c[i].ccSwz[e])
					break;
			if(e == 4) {
				c[i].ccTest = 0;
				c[i].cond = RSX_COND_TR;
				for(e = 0; e < 4; e++)
					c[i].ccSwz[e] = (unsigned char) e;
				return 1;
			}
		}
		if(c[t].ccUpdate && c[t].ccReg == c[i].ccReg)
			both = 0;
		if(same && (w->mask & d->mask)) {
			both = 0;
			if(!c[t].ccTest)
				left &= ~w->mask;
			if(!left) {
				VpDropInsn(i);
				return 1;
			}
		}
	}
	return 0;
}

/* A write of a temp that nothing reads goes. */
static int VpDeadWrite(int i, const char *start, const unsigned long long *live)
{
	const RsxVpInsn *in = &G.ucode[i];
	const RsxVpDst *d = in->vecOp != RSX_VEC_NOP ? &in->vec : &in->sca;
	int e;

	if(VpBranchInsn(in) || (in->vecOp != RSX_VEC_NOP) == (in->scaOp != RSX_SCA_NOP) || in->ccUpdate ||
	   in->vecOp == RSX_VEC_ARL || in->vecOp == RSX_VEC_ARR || in->vecOp == RSX_VEC_ARA ||
	   d->temp == RSX_VP_NO_REG || d->out != RSX_VP_NO_REG)
		return 0;
	for(e = 0; e < 4; e++)
		if((d->mask >> e) & 1 && VpReadLater(i + 1, d->temp, e, start, live))
			return 0;
	VpDropInsn(i);
	return 1;
}

/* Where element e of the coordinate of the lookup at t comes from, through copies in its stretch:
   an input or constant element, 0 (RSX_SRC_NONE), or a temp's, by the instruction that wrote it
   (-1: before the stretch). */
typedef struct VpLeaf { int type, index, comp, at; } VpLeaf;

static VpLeaf VpCoordLeaf(int t, int e, const char *start)
{
	const RsxVpInsn *in = &G.ucode[t];
	VpLeaf l;

	for(;;) {
		l.type = in->src[0].type;
		l.index = in->src[0].index;
		l.comp = in->src[0].swz[e] & 3;
		l.at = -1;
		if(l.type != RSX_SRC_TEMP)
			return l;
		while(!start[t]) {
			t--;
			if(VpWritesTemp(&G.ucode[t], l.index, l.comp)) {
				l.at = t;
				break;
			}
		}
		if(l.at < 0)
			return l;
		in = &G.ucode[t];
		if(!VpSingleWrite(in))
			return l;
		if(in->vecOp == RSX_VEC_SFL) {
			memset(&l, 0, sizeof(l));
			return l;
		}
		if(in->vecOp != RSX_VEC_MOV || in->sat || in->src[0].neg || in->src[0].abs || in->src[0].rel)
			return l;
		e = l.comp;
	}
}

/*
 * Lookups at the same coordinate: a second one in the same texture copies what the first reads,
 * and one in another reads the coordinate the first does, put together once.
 */
static int VpSameCoordinate(int i, int j, const char *start, const unsigned long long *live)
{
	RsxVpInsn *c = G.ucode, x;
	int e, t, f, r, w[4];

	if(c[i].ccUpdate || c[j].ccUpdate || c[i].src[0].rel || c[j].src[0].rel || c[i].src[0].neg != c[j].src[0].neg ||
	   c[i].src[0].abs != c[j].src[0].abs)
		return 0;
	for(e = 0; e < 4; e++) {
		VpLeaf a = VpCoordLeaf(i, e, start), b = VpCoordLeaf(j, e, start);

		if(memcmp(&a, &b, sizeof(a)))
			return 0;
	}
	if((f = VpUnusedTemp()) < 0)
		return 0;
	if(c[i].texUnit == c[j].texUnit) {
		x = c[i];
		x.ccTest = x.sat = 0;
		x.cond = RSX_COND_TR;
		for(e = 0; e < 4; e++)
			x.ccSwz[e] = (unsigned char) e;
		x.vec.temp = f;
		x.vec.out = RSX_VP_NO_REG;
		x.vec.mask = 15;
		for(t = i; t <= j; t += j - i) {
			c[t].vecOp = RSX_VEC_MOV;
			c[t].texUnit = 0;
			c[t].src[0] = RsxVpMakeSrc(RSX_SRC_TEMP, f);
			c[t].src[1] = c[t].src[2] = RsxVpMakeSrc(RSX_SRC_TEMP, 0);
		}
		VpPutInsn(i, &x);
		return 1;
	}
	if(c[i].src[0].type != RSX_SRC_TEMP)
		return 0;
	/* the instructions that put it together, for the first alone: into a temp that stays */
	r = c[i].src[0].index;
	for(e = 0; e < 4; e++) {
		int k = c[i].src[0].swz[e] & 3, q;

		for(w[e] = -1, t = i; !start[t] && w[e] < 0; )
			if(VpWritesTemp(&c[--t], r, k))
				w[e] = t;
		if(w[e] < 0 || !VpPlainWrite(&c[w[e]]) || c[w[e]].vec.out != RSX_VP_NO_REG)
			return 0;
		for(q = 0; q < 4; q++) {
			if(!((c[w[e]].vec.mask >> q) & 1))
				continue;
			for(t = w[e] + 1; t < i; t++)
				if(VpReadsTemp(&c[t], r, q) || VpWritesTemp(&c[t], r, q))
					return 0;
			if(!(VpWritesTemp(&c[i], r, q) && !c[i].ccTest) && VpReadLater(i + 1, r, q, start, live))
				return 0;
		}
	}
	for(e = 0; e < 4; e++)
		c[w[e]].vec.temp = f;
	c[i].src[0].index = f;
	c[j].src[0] = c[i].src[0];
	return 1;
}

/* A literal register that holds v[0..n-1], or has room for what it lacks (0 without); their elements. */
static int VpLiteral(const float *v, int n, int only, int *elem)
{
	int r, i, k, need;

	for(r = only >= 0 ? only : 0; r < (only >= 0 ? only + 1 : G.npool); r++) {
		PoolReg *p = &G.pool[r];

		for(i = need = 0; i < n; i++) {
			for(k = 0; k < p->n && memcmp(&p->v[k], &v[i], sizeof(float)); k++)
				;
			elem[i] = k < p->n ? k : p->n + need++;
		}
		if(p->n + need > 4)
			continue;
		for(i = 0; i < n; i++)
			p->v[elem[i]] = v[i];
		p->n += need;
		return G.firstConst + r + 1;
	}
	return 0;
}

/* The literal in element e of constant source s; 0 if it is none. */
static int VpLiteralValue(const RsxVpSrc *s, int e, float *v)
{
	int r = s->index - G.firstConst;

	if(s->type != RSX_SRC_CONST || s->rel || r < 0 || r >= G.npool || (s->swz[e] & 3) >= G.pool[r].n)
		return 0;
	*v = G.pool[r].v[s->swz[e] & 3];
	if(s->abs)
		*v = *v < 0 ? -*v : *v;
	if(s->neg)
		*v = -*v;
	return 1;
}

/* Can instructions i and j (i first) be one where j is (at = j) or where i is? -1 if neither. */
static int VpMeetingPlace(int i, int j)
{
	VpUse ri, wi, rj, wj, r, w;
	int t, up = 1, down = 1;

	VpUses(&G.ucode[i], &ri, &wi);
	VpUses(&G.ucode[j], &rj, &wj);
	if(VpDepends(&ri, &wi, &rj, &wj))
		return -1;
	for(t = i + 1; t < j; t++) {
		VpUses(&G.ucode[t], &r, &w);
		if(VpDepends(&ri, &wi, &r, &w))
			down = 0;
		if(VpDepends(&r, &w, &rj, &wj))
			up = 0;
	}
	return up ? i : down ? j : -1;
}

/*
 * "ADD o[7].y, R0.y, -c[3].x; MOV o[7].x, R0.x": a sum with a literal in some elements and a copy
 * in others, "float2(t.x, t.y - 1)". One ADD, of 0 where it copied.
 */
static int VpSumAndCopy(int i, int j)
{
	RsxVpInsn *c = G.ucode, x;
	int a = c[i].vecOp == RSX_VEC_ADD ? i : j, m = i + j - a, k, e, at, reg, el[5], same = 1;
	const RsxVpSrc *s = &c[m].src[0], *t;
	unsigned int w[RSX_VP_UCODE_WORDS];
	float v[4];

	if(c[a].vecOp != RSX_VEC_ADD || c[m].vecOp != RSX_VEC_MOV || !VpSingleWrite(&c[a]) || !VpSingleWrite(&c[m]) ||
	   c[a].sat != c[m].sat || c[a].vec.temp != c[m].vec.temp || c[a].vec.out != c[m].vec.out || (c[a].vec.mask & c[m].vec.mask))
		return 0;
	k = c[a].src[0].type == RSX_SRC_CONST ? 0 : 2;
	t = &c[a].src[2 - k];
	if(s->type == RSX_SRC_CONST || s->rel || t->type != s->type || t->index != s->index || t->neg != s->neg || t->abs != s->abs)
		return 0;
	x = c[a];
	for(e = 0; e < 4; e++) {
		v[e] = 0;
		if((c[a].vec.mask >> e) & 1 && !VpLiteralValue(&c[a].src[k], e, &v[e]))
			return 0;
		if((c[m].vec.mask >> e) & 1)
			x.src[2 - k].swz[e] = s->swz[e];
	}
	if((at = VpMeetingPlace(i, j)) < 0)
		return 0;
	for(e = 0; e < 4 && same; e++)		/* its own register, a sign for all, if that has a 0 or room */
		same = !x.src[k].abs;
	reg = 0;
	if(same) {
		for(e = 0; e < 4; e++)
			v[e] = v[e] == 0 ? 0.0f : x.src[k].neg ? -v[e] : v[e];
		reg = VpLiteral(v, 4, x.src[k].index - G.firstConst, el);
		if(!reg)
			for(e = 0; e < 4; e++)
				v[e] = v[e] == 0 ? 0.0f : x.src[k].neg ? -v[e] : v[e];
	}
	if(!reg) {
		x.src[k].neg = x.src[k].abs = 0;
		if(!(reg = VpLiteral(v, 4, -1, el)))
			return 0;
	}
	x.src[k].index = reg - 1;
	for(e = 0; e < 4; e++)
		x.src[k].swz[e] = (unsigned char) el[e];
	x.vec.mask |= c[m].vec.mask;
	if(RsxVpEncode(&x, w))
		return 0;
	c[at] = x;
	VpDropInsn(i + j - at);
	return 1;
}

/* "ADD R2.x, p, q; MUL d.x, R2.x, l" with R2.x read there alone and l a power of two: the ADD's
   index, -1 if the MUL at i is none. *lit: l. */
static int VpHalfSum(int i, const char *start, const unsigned long long *live, float *lit)
{
	const RsxVpInsn *c = G.ucode, *m = &c[i], *a;
	int k, e, r, el, t;
	float v;

	if(m->vecOp != RSX_VEC_MUL || !VpSingleWrite(m) || m->sat || (m->vec.mask & (m->vec.mask - 1)))
		return -1;
	for(e = 0; !((m->vec.mask >> e) & 1); e++)
		;
	k = m->src[0].type == RSX_SRC_CONST;
	if(m->src[k].type != RSX_SRC_TEMP || m->src[k].neg || m->src[k].abs || !VpLiteralValue(&m->src[1 - k], e, &v))
		return -1;
	for(*lit = v; v != 0 && v < 1 && v > 1e-6f; v *= 2)
		;
	for(; v > 1 && v < 1e6f; v /= 2)
		;
	if(v != 1)
		return -1;
	r = m->src[k].index;
	el = m->src[k].swz[e] & 3;
	for(t = i; !start[t]; ) {
		a = &c[--t];
		if(VpWritesTemp(a, r, el))
			break;
		if(VpReadsTemp(a, r, el))
			return -1;
	}
	a = &c[t];
	if(t == i || !VpWritesTemp(a, r, el) || a->vecOp != RSX_VEC_ADD || !VpSingleWrite(a) || a->sat || a->vec.mask != 1 << el ||
	   a->vec.out != RSX_VP_NO_REG || a->src[0].type == RSX_SRC_CONST || a->src[2].type == RSX_SRC_CONST ||
	   a->src[0].abs || a->src[2].abs || (!(m->vec.temp == r && m->vec.mask == 1 << el) && VpReadLater(i + 1, r, el, start, live)))
		return -1;
	return t;
}

/*
 * "ADD R2.x, R1.w, R1.x; MUL o[9].x, R2.x, 0.5; ADD R2.x, R1.w, -R1.y; MUL o[9].y, R2.x, 0.5", a
 * position on the screen: "MUL R2.xy, R1, (0.5, -0.5); MAD o[9].xy, R1.w, 0.5, R2". The same
 * numbers: a power of two rounds nothing.
 */
static int VpHalfSums(int i, int j, const char *start, const unsigned long long *live)
{
	RsxVpInsn *c = G.ucode, mul, mad;
	int s[2], at[2], k, q, e[2], f, reg, el[2], t, p, el1;
	float l[2], v[2];
	const RsxVpSrc *x[2], *y[2];
	unsigned int w[RSX_VP_UCODE_WORDS];
	VpUse rd, wr, r, u;

	at[0] = i;
	at[1] = j;
	if(c[i].vecOp != RSX_VEC_MUL || c[j].vecOp != RSX_VEC_MUL || c[i].vec.temp != c[j].vec.temp || c[i].vec.out != c[j].vec.out ||
	   (c[i].vec.mask & c[j].vec.mask))
		return 0;
	for(k = 0; k < 2; k++) {
		if((s[k] = VpHalfSum(at[k], start, live, &l[k])) < 0)
			return 0;
		for(e[k] = 0; !((c[at[k]].vec.mask >> e[k]) & 1); e[k]++)
			;
	}
	if(l[0] != l[1] || s[0] == s[1])
		return 0;
	/* p: which of the first ADD's sources goes to the MAD; q: the second's */
	for(p = 0; p < 4; p++) {
		q = p >> 1;
		x[0] = &c[s[0]].src[(p & 1) * 2];
		y[0] = &c[s[0]].src[2 - (p & 1) * 2];
		x[1] = &c[s[1]].src[q * 2];
		y[1] = &c[s[1]].src[2 - q * 2];
		if(x[0]->type == x[1]->type && x[0]->index == x[1]->index && x[0]->neg == x[1]->neg &&
		   y[0]->type == y[1]->type && y[0]->index == y[1]->index)
			break;
	}
	if(p == 4 || (f = VpUnusedTemp()) < 0)
		return 0;
	/* what the sums read stays up to the second MUL, what the first MUL writes is not touched */
	if(VpSourcesWritten(&c[s[0]], s[0], j) || VpSourcesWritten(&c[s[1]], s[1], j))
		return 0;
	VpUses(&c[i], &rd, &wr);
	for(t = i + 1; t < j; t++) {
		VpUses(&c[t], &r, &u);
		if(UsesMeet(&wr, &r) || UsesMeet(&wr, &u))
			return 0;
	}
	v[0] = y[0]->neg ? -l[0] : l[0];
	v[1] = y[1]->neg ? -l[1] : l[1];
	RsxVpInitInsn(&mul);
	mul.src[0] = mul.src[1] = mul.src[2] = RsxVpMakeSrc(RSX_SRC_TEMP, 0);
	mad = mul;
	mul.vecOp = RSX_VEC_MUL;
	mul.vec.temp = f;
	mul.vec.mask = c[i].vec.mask | c[j].vec.mask;
	mul.src[0] = *y[0];
	mul.src[0].neg = 0;
	mad.vecOp = RSX_VEC_MAD;
	mad.vec = c[i].vec;
	mad.vec.mask = mul.vec.mask;
	mad.src[0] = *x[0];
	mad.src[2] = RsxVpMakeSrc(RSX_SRC_TEMP, f);
	if(!(reg = VpLiteral(v, 2, -1, el)))
		return 0;
	mul.src[1] = RsxVpMakeSrc(RSX_SRC_CONST, reg - 1);
	memset(mul.src[1].swz, el[0], 4);
	memset(mul.src[0].swz, y[0]->swz[0], 4);
	if(!(reg = VpLiteral(l, 1, -1, &el1)))
		return 0;
	mad.src[1] = RsxVpMakeSrc(RSX_SRC_CONST, reg - 1);
	memset(mad.src[1].swz, el1, 4);
	for(k = 0; k < 2; k++) {
		int b;			/* the element the ADD computed */

		for(b = 0; !((c[s[k]].vec.mask >> b) & 1); b++)
			;
		mul.src[0].swz[e[k]] = y[k]->swz[b];
		mul.src[1].swz[e[k]] = (unsigned char) el[k];
		mad.src[0].swz[e[k]] = x[k]->swz[b];
	}
	if(RsxVpEncode(&mul, w) || RsxVpEncode(&mad, w))
		return 0;
	c[j] = mad;
	VpPutInsn(j, &mul);
	VpDropInsn(i);
	for(k = 0; k < 2; k++)
		s[k] -= s[k] > i;
	t = s[0] > s[1] ? s[0] : s[1];
	VpDropInsn(t);
	VpDropInsn(s[0] + s[1] - t);
	return 1;
}

/* The scalar operations with one result, the same in every element. */
static int VpOneResult(int op)
{
	return op == RSX_SCA_MOV || op == RSX_SCA_RCP || op == RSX_SCA_RCC || op == RSX_SCA_RSQ || op == RSX_SCA_LG2 ||
		   op == RSX_SCA_EX2 || op == RSX_SCA_SIN || op == RSX_SCA_COS;
}

/* Is source k of an instruction read in the elements the instruction writes? */
static int VpSlotElement(const RsxVpInsn *in, int e)
{
	return in->vecOp == RSX_VEC_NOP || !VpPerElementOp(in->vecOp) || ((in->vec.mask >> e) & 1);
}

/*
 * The instruction before i, in its stretch, that computes what copy i takes into its elements d of
 * temp r (swizzle swz): all it writes, and it could write the copy's destination instead: nothing
 * in between uses that or writes r's elements. -1: there is none.
 */
static int VpCopyProducer(int i, int d, const char *start)
{
	const RsxVpInsn *c = G.ucode, *copy = &c[i], *p;
	int r = copy->src[0].index, q = copy->vec.temp, m = 0, e, t = i, wr;

	for(e = 0; e < 4; e++)
		if((d >> e) & 1)
			m |= 1 << (copy->src[0].swz[e] & 3);
	while(!start[t]) {
		p = &c[--t];
		for(e = wr = 0; e < 4; e++)
			if((m >> e) & 1 && VpWritesTemp(p, r, e))
				wr |= 1 << e;
		if(wr) {
			if(wr != m || p->ccTest || p->ccUpdate || (p->vecOp != RSX_VEC_NOP) == (p->scaOp != RSX_SCA_NOP))
				return -1;
			if(p->vecOp != RSX_VEC_NOP)
				return VpSingleWrite(p) && p->vec.mask == m ? t : -1;
			return VpOneResult(p->scaOp) && p->sca.out == RSX_VP_NO_REG && p->sca.mask == m ? t : -1;
		}
		for(e = 0; e < 4; e++) {
			if(!((d >> e) & 1))
				continue;
			if(q != RSX_VP_NO_REG ? VpReadsTemp(p, q, e) || VpWritesTemp(p, q, e) :
			   ((p->vecOp != RSX_VEC_NOP && p->vec.out == copy->vec.out && (p->vec.mask >> e) & 1) ||
				(p->scaOp != RSX_SCA_NOP && p->sca.out == copy->vec.out && (p->sca.mask >> e) & 1)))
				return -1;
		}
	}
	return -1;
}

/* Lets the instruction at p write elements d of copy i's destination, and what reads its value read that. */
static int VpWriteCopied(int p, int i, int d, const char *start, const unsigned long long *live)
{
	RsxVpInsn *c = G.ucode, x = c[p];
	const RsxVpInsn copy = c[i];
	int r = copy.src[0].index, q = copy.vec.temp, map[4] = {-1, -1, -1, -1}, left = 0, lost = 0, e, k, t, m, any;
	unsigned int w[RSX_VP_UCODE_WORDS];
	RsxVpDst *to = x.vecOp != RSX_VEC_NOP ? &x.vec : &x.sca;

	for(e = 0; e < 4; e++)
		if((d >> e) & 1) {
			map[copy.src[0].swz[e] & 3] = e;
			left |= 1 << (copy.src[0].swz[e] & 3);
		}
	to->temp = q;
	to->out = copy.vec.out;
	to->mask = d;
	if(x.vecOp != RSX_VEC_NOP && VpPerElementOp(x.vecOp))
		for(k = 0; k < 3; k++)
			for(e = 0; e < 4; e++)
				if((d >> e) & 1)
					x.src[k].swz[e] = c[p].src[k].swz[copy.src[0].swz[e] & 3];
	if(RsxVpEncode(&x, w))
		return 0;
	c[p] = x;
	for(t = p + 1; !start[t] && left; t++) {
		if(t == i)
			continue;
		for(k = any = 0; k < 3; k++) {
			RsxVpSrc *s = &c[t].src[k];

			if(s->type != RSX_SRC_TEMP || s->index != r || !((m = VpSrcComps(&c[t], k)) & left))
				continue;
			if((m & ~left) || q == RSX_VP_NO_REG)
				return 0;
			for(e = 0; e < 4; e++)
				if(VpSlotElement(&c[t], e) && (m >> (s->swz[e] & 3)) & 1 && (lost >> map[s->swz[e] & 3]) & 1)
					return 0;
			for(e = 0; e < 4; e++)
				s->swz[e] = (unsigned char) (map[s->swz[e] & 3] >= 0 ? map[s->swz[e] & 3] : map[__builtin_ctz(m)]);
			s->index = q;
			any = 1;
		}
		if(any && RsxVpEncode(&c[t], w))
			return 0;
		for(e = 0; e < 4; e++) {
			if((left >> e) & 1 && VpWritesTemp(&c[t], r, e)) {
				if(c[t].ccTest)
					return 0;
				left &= ~(1 << e);
			}
			if(q != RSX_VP_NO_REG && (d >> e) & 1 && VpWritesTemp(&c[t], q, e))
				lost |= 1 << e;
		}
	}
	for(e = 0; e < 4; e++)
		if((left >> e) & 1 && (live[t * 4 + e] >> r) & 1)
			return 0;
	return 1;
}

/* The value copy i writes an element of, begun after the last read of its register, moves to a temp of its own. only: just whether it can. */
static int VpOwnTemp(int i, const char *start, const unsigned long long *live, int only)
{
	RsxVpInsn *c = G.ucode;
	int q = c[i].vec.temp, f, a, b, e, k, t, has = 0, read = 0, wr;

	for(a = i; !start[a] && !VpReadsTemp(&c[a - 1], q, 0) && !VpReadsTemp(&c[a - 1], q, 1) &&
		!VpReadsTemp(&c[a - 1], q, 2) && !VpReadsTemp(&c[a - 1], q, 3); a--)
		;
	/* b: where it ends, at the first write after its reads */
	for(b = a; b == a || !start[b]; b++) {
		for(e = wr = 0; e < 4; e++) {
			if(VpWritesTemp(&c[b], q, e))
				wr |= 1 << e;
			if(VpReadsTemp(&c[b], q, e)) {
				if(!((has >> e) & 1))
					return 0;
				read = 1;
			}
		}
		if(wr && read && b > i)
			break;
		if(wr && c[b].ccTest)
			return 0;
		has |= wr;
	}
	for(e = 0; e < 4; e++) {
		if(!((has >> e) & 1))
			continue;
		if(start[b] ? (live[b * 4 + e] >> q) & 1 :
		   (!VpWritesTemp(&c[b], q, e) || c[b].ccTest) && VpReadLater(b + 1, q, e, start, live))
			return 0;
	}
	if((f = VpUnusedTemp()) < 0)
		return 0;
	if(only)
		return 1;
	for(t = a; t <= b && (t < b || !start[b]); t++) {
		for(k = 0; k < 3; k++)
			if(c[t].src[k].type == RSX_SRC_TEMP && c[t].src[k].index == q)
				c[t].src[k].index = f;
		if(t < b && c[t].vecOp != RSX_VEC_NOP && c[t].vec.temp == q)
			c[t].vec.temp = f;
		if(t < b && c[t].scaOp != RSX_SCA_NOP && c[t].sca.temp == q)
			c[t].sca.temp = f;
	}
	return 1;
}

/*
 * "RCP R0.y, c[1].y; MOV R1.y, -R0.y; MOV R1.w, R0.y": the RCP writes R1.w itself, and the last MOV
 * goes. Also into an output, and what several instructions computed.
 */
static int VpCopyBack(int i, const char *start, const unsigned long long *live)
{
	RsxVpInsn *c = G.ucode, *kept;
	const RsxVpSrc *s = &c[i].src[0];
	int at[4], d[4], n = 0, a, b, e, k, m, left = c[i].vec.mask, ok = 1, own = 0;

	if(!VpSingleWrite(&c[i]) || c[i].vecOp != RSX_VEC_MOV || c[i].sat || s->rel || s->type != RSX_SRC_TEMP || s->neg ||
	   s->abs || s->index == c[i].vec.temp || start[i])
		return 0;
	while(left) {
		/* the elements the last instruction computed that wrote one of them */
		for(a = i, m = 0; !m; ) {
			if(start[a])
				return 0;
			a--;
			for(e = 0; e < 4; e++)
				if((left >> e) & 1 && VpWritesTemp(&c[a], s->index, s->swz[e] & 3))
					m |= 1 << e;
		}
		if(VpBranchInsn(&c[a]))
			return 0;
		own |= VpCopyProducer(i, m, start) != a;
		at[n] = a;
		d[n++] = m;
		left &= ~m;
	}
	if(own && (c[i].vec.temp == RSX_VP_NO_REG || !VpOwnTemp(i, start, live, 1)))
		return 0;
	for(a = i; !start[a]; a--)
		;
	for(b = i + 1; !start[b]; b++)
		;
	kept = (RsxVpInsn *) malloc((b - a) * sizeof(RsxVpInsn));
	memcpy(kept, &c[a], (b - a) * sizeof(RsxVpInsn));
	if(own)
		ok = VpOwnTemp(i, start, live, 0);
	for(k = 0; k < n && ok; k++)
		ok = (!own || VpCopyProducer(i, d[k], start) == at[k]) && VpWriteCopied(at[k], i, d[k], start, live);
	if(ok)
		VpDropInsn(i);
	else
		memcpy(&c[a], kept, (b - a) * sizeof(RsxVpInsn));
	free(kept);
	return ok;
}

/* The copy of an input or a constant that source k of instruction i alone reads, -1 without one. */
static int VpOnlyCopy(int i, int k, const char *start, const unsigned long long *live)
{
	const RsxVpInsn *c = G.ucode, *in = &c[i];
	int r = in->src[k].index, m = VpSrcComps(in, k), t = i, e, o;

	if(in->src[k].type != RSX_SRC_TEMP || in->src[k].rel)
		return -1;
	for(o = 0; o < 3; o++)
		if(o != k && in->src[o].type == RSX_SRC_TEMP && in->src[o].index == r && VpSrcComps(in, o) & m)
			return -1;
	while(!start[t]) {
		t--;
		for(e = 0; e < 4; e++)
			if((m >> e) & 1 && VpWritesTemp(&c[t], r, e))
				break;
		if(e < 4)
			break;
		for(e = 0; e < 4; e++)
			if(VpReadsTemp(&c[t], r, e) && (m >> e) & 1)
				return -1;
	}
	if(t == i || !VpSingleWrite(&c[t]) || c[t].vecOp != RSX_VEC_MOV || c[t].sat || c[t].vec.temp != r || (m & ~c[t].vec.mask) ||
	   (c[t].src[0].type != RSX_SRC_CONST && c[t].src[0].type != RSX_SRC_INPUT) || c[t].src[0].rel)
		return -1;
	/* the whole copy goes: nobody reads another element of it either */
	for(e = 0; e < 4; e++) {
		if(!((c[t].vec.mask >> e) & 1))
			continue;
		for(o = t + 1; o < i; o++) {
			if(VpReadsTemp(&c[o], r, e))
				return -1;
			if(VpWritesTemp(&c[o], r, e))
				break;
		}
		if(o == i && !(in->vec.temp == r && (in->vec.mask >> e) & 1) && VpReadLater(i + 1, r, e, start, live))
			return -1;
	}
	return t;
}

/* The copy at t as source s reads it into the elements d, into temp f. */
static RsxVpInsn VpCopyFor(int t, const RsxVpSrc *s, int d, int f)
{
	RsxVpInsn x = G.ucode[t];
	int e, first = __builtin_ctz(d);

	x.vec.temp = f;
	x.vec.mask = d;
	for(e = 0; e < 4; e++)
		x.src[0].swz[e] = G.ucode[t].src[0].swz[s->swz[(d >> e) & 1 ? e : first] & 3];
	if(s->abs) {
		x.src[0].abs = 1;
		x.src[0].neg = 0;
	}
	x.src[0].neg ^= s->neg;
	return x;
}

/*
 * "MOV R0, c[5]; MUL R1.xy, c[4].x, R0; MOV R0, c[6]; MUL R1.zw, c[4].x, R0.xxxy": the two copies
 * into one register, and one MUL.
 */
static int VpJoinCopied(int i, int j, const char *start, const unsigned long long *live)
{
	RsxVpInsn *c = G.ucode, x = c[j], copy[2];
	int k, e, t, other = -1, at[2], f;
	unsigned int w[RSX_VP_UCODE_WORDS];
	VpUse rd, wr, r, u;

	if(c[i].vecOp != c[j].vecOp || !VpSingleWrite(&c[i]) || !VpSingleWrite(&c[j]) || c[i].sat != c[j].sat ||
	   c[i].vec.temp != c[j].vec.temp || c[i].vec.out != c[j].vec.out || (c[i].vec.mask & c[j].vec.mask))
		return 0;
	for(k = 0; k < 3; k++) {
		const RsxVpSrc *a = &c[i].src[k], *b = &c[j].src[k];

		if(!(RsxVpSlots(&c[i]) & (1 << k)))
			continue;
		if(a->type == RSX_SRC_TEMP && b->type == RSX_SRC_TEMP && other < 0 && VpOnlyCopy(j, k, start, live) >= 0) {
			other = k;
			continue;
		}
		if(a->type != b->type || a->index != b->index || a->neg != b->neg || a->abs != b->abs || a->rel || b->rel)
			return 0;
		for(e = 0; e < 4; e++)
			if((c[i].vec.mask >> e) & 1)
				x.src[k].swz[e] = a->swz[e];
	}
	if(other < 0 || (at[0] = VpOnlyCopy(i, other, start, live)) < 0 || (at[1] = VpOnlyCopy(j, other, start, live)) < 0 ||
	   at[0] == at[1])
		return 0;
	/* the first one moves down to the second */
	VpUses(&c[i], &rd, &wr);
	for(t = i + 1; t < j; t++) {
		VpUses(&c[t], &r, &u);
		if(UsesMeet(&wr, &r) || UsesMeet(&wr, &u))
			return 0;
		for(k = 0; k < 3; k++)
			for(e = 0; e < 4; e++)
				if(k != other && c[i].src[k].type == RSX_SRC_TEMP && (VpSrcComps(&c[i], k) >> e) & 1 &&
				   VpWritesTemp(&c[t], c[i].src[k].index, e))
					return 0;
	}
	if((f = VpUnusedTemp()) < 0)
		return 0;
	copy[0] = VpCopyFor(at[0], &c[i].src[other], c[i].vec.mask, f);
	copy[1] = VpCopyFor(at[1], &c[j].src[other], c[j].vec.mask, f);
	x.vec.mask |= c[i].vec.mask;
	x.src[other] = RsxVpMakeSrc(RSX_SRC_TEMP, f);
	if(RsxVpEncode(&x, w) || RsxVpEncode(&copy[0], w) || RsxVpEncode(&copy[1], w))
		return 0;
	c[at[0]] = copy[0];
	c[at[1]] = copy[1];
	c[j] = x;
	VpDropInsn(i);
	return 1;
}

/* The first instruction after i, in its stretch, that reads what i writes to its temp, if it alone does and through source
   *slot of those from set only; -1 without one. */
static int VpOnlyReader(int i, int slots, int *slot, const char *start, const unsigned long long *live)
{
	const RsxVpInsn *c = G.ucode;
	int r = c[i].vec.temp, m = c[i].vec.mask, j, k, e, any = 0;

	for(j = i + 1; !start[j]; j++) {
		for(e = 0; e < 4; e++)
			if((m >> e) & 1 && VpReadsTemp(&c[j], r, e))
				any = 1;
		if(any)
			break;
		for(e = 0; e < 4; e++)
			if((m >> e) & 1 && VpWritesTemp(&c[j], r, e))
				return -1;
	}
	if(!any)
		return -1;
	for(k = 0, *slot = -1; k < 3; k++) {
		if(!((RsxVpSlots(&c[j]) >> k) & 1) || c[j].src[k].type != RSX_SRC_TEMP || c[j].src[k].index != r ||
		   !(VpSrcComps(&c[j], k) & m))
			continue;
		if(*slot >= 0 || !((slots >> k) & 1) || (VpSrcComps(&c[j], k) & ~m))
			return -1;
		*slot = k;
	}
	if(*slot < 0 || !VpSingleWrite(&c[j]))
		return -1;
	for(e = 0; e < 4; e++)
		if((m >> e) & 1 && !VpWritesTemp(&c[j], r, e) && VpReadLater(j + 1, r, e, start, live))
			return -1;
	return j;
}

/* Source s of the instruction that computes what source by of another reads, as that one reads it into elements d. */
static RsxVpSrc VpSourceThrough(RsxVpSrc s, const RsxVpSrc *by, int d)
{
	unsigned char old[4];
	int e, first = __builtin_ctz(d);

	memcpy(old, s.swz, 4);
	for(e = 0; e < 4; e++)
		s.swz[e] = old[by->swz[(d >> e) & 1 ? e : first] & 3];
	return s;
}

/* "MUL R0.xy, R0, R1; ADD R0.xy, R0, -c[10].x": a MAD, where the one or the other is. */
static int VpProductSum(int i, const char *start, const unsigned long long *live)
{
	RsxVpInsn *c = G.ucode, x;
	int j, k, t, at;
	unsigned int w[RSX_VP_UCODE_WORDS];
	VpUse rd, wr, r, u;

	if(c[i].vecOp != RSX_VEC_MUL || !VpSingleWrite(&c[i]) || c[i].sat || c[i].vec.temp == RSX_VP_NO_REG ||
	   (j = VpOnlyReader(i, 5, &k, start, live)) < 0 || c[j].vecOp != RSX_VEC_ADD || c[j].src[k].abs)
		return 0;
	x = c[j];
	x.vecOp = RSX_VEC_MAD;
	x.src[2] = c[j].src[2 - k];
	x.src[0] = VpSourceThrough(c[i].src[0], &c[j].src[k], c[j].vec.mask);
	x.src[1] = VpSourceThrough(c[i].src[1], &c[j].src[k], c[j].vec.mask);
	x.src[0].neg ^= c[j].src[k].neg;
	if(RsxVpEncode(&x, w))
		return 0;
	at = j;
	if(VpSourcesWritten(&c[i], i, j)) {
		at = i;
		VpUses(&x, &rd, &wr);
		if(x.src[2].type == RSX_SRC_TEMP)
			for(k = 0; k < 4; k++)
				if((VpSrcComps(&x, 2) >> k) & 1 && VpWritesTemp(&c[i], x.src[2].index, k))
					return 0;
		for(t = i + 1; t < j; t++) {
			VpUses(&c[t], &r, &u);
			if(UsesMeet(&wr, &r) || UsesMeet(&wr, &u) ||
			   (x.src[2].type == RSX_SRC_TEMP && (VpWritesTemp(&c[t], x.src[2].index, x.src[2].swz[0] & 3) ||
				VpWritesTemp(&c[t], x.src[2].index, x.src[2].swz[1] & 3) ||
				VpWritesTemp(&c[t], x.src[2].index, x.src[2].swz[2] & 3) ||
				VpWritesTemp(&c[t], x.src[2].index, x.src[2].swz[3] & 3))))
				return 0;
		}
	}
	c[at] = x;
	VpDropInsn(i + j - at);
	return 1;
}

/*
 * "MOV R0, c[13]; MUL R0.xy, R0.x, c[0]; MUL R0.xy, R0, R1", 0.5 * size / texture_size: the literal
 * last, "MUL R0.xy, c[0], R1; MUL R0.xy, R0, c[13].x", needs no copy. The same numbers: a power of two.
 */
static int VpScaleLast(int i, const char *start, const unsigned long long *live)
{
	RsxVpInsn *c = G.ucode, x, y;
	RsxVpSrc lit;
	int k, t = -1, e, j, p, f;
	unsigned int w[RSX_VP_UCODE_WORDS];
	float v;

	if(c[i].vecOp != RSX_VEC_MUL || !VpSingleWrite(&c[i]) || c[i].sat || c[i].vec.temp == RSX_VP_NO_REG)
		return 0;
	for(k = 0; k < 2; k++)
		if(c[i].src[k].type == RSX_SRC_TEMP && c[i].src[1 - k].type == RSX_SRC_CONST &&
		   (t = VpOnlyCopy(i, k, start, live)) >= 0)
			break;
	if(k == 2 || (j = VpOnlyReader(i, 3, &p, start, live)) < 0 || (c[j].vecOp != RSX_VEC_MUL && c[j].vecOp != RSX_VEC_MAD) ||
	   c[j].src[p].abs)
		return 0;
	lit = VpCopyFor(t, &c[i].src[k], c[i].vec.mask, 0).src[0];
	for(e = 0; e < 4; e++) {
		if(!((c[i].vec.mask >> e) & 1))
			continue;
		if(!VpLiteralValue(&lit, e, &v))
			return 0;
		for(v = v < 0 ? -v : v; v != 0 && v < 1 && v > 1e-6f; v *= 2)
			;
		for(; v > 1 && v < 1e6f; v /= 2)
			;
		if(v != 1)
			return 0;
	}
	if((f = VpUnusedTemp()) < 0)
		return 0;
	RsxVpInitInsn(&x);
	x.src[0] = x.src[1] = x.src[2] = RsxVpMakeSrc(RSX_SRC_TEMP, 0);
	x.vecOp = RSX_VEC_MUL;
	x.vec.temp = f;
	x.vec.mask = c[j].vec.mask;
	x.src[0] = VpSourceThrough(c[i].src[1 - k], &c[j].src[p], c[j].vec.mask);
	x.src[0].neg ^= c[j].src[p].neg;
	x.src[1] = c[j].src[1 - p];
	y = c[j];
	y.src[p] = RsxVpMakeSrc(RSX_SRC_TEMP, f);
	y.src[1 - p] = VpSourceThrough(lit, &c[j].src[p], c[j].vec.mask);
	if(RsxVpEncode(&x, w) || RsxVpEncode(&y, w))
		return 0;
	c[j] = y;
	VpPutInsn(j, &x);
	VpDropInsn(i);
	VpDropInsn(t);
	return 1;
}

/* One step at instruction i: whether something changed. */
static int VpTidyStep(int i, const char *start, const unsigned long long *live)
{
	const RsxVpInsn *c = G.ucode;
	int j;

	if(VpBranchInsn(&c[i]))
		return 0;
	if(VpDeadWrite(i, start, live) || VpWrittenAgain(i, start) || VpForwardCopy(i, start, live) || VpCopyBack(i, start, live) ||
	   VpProductSum(i, start, live) || VpScaleLast(i, start, live))
		return 1;
	if(c[i].vecOp != RSX_VEC_TXL && c[i].vecOp != RSX_VEC_ADD && c[i].vecOp != RSX_VEC_MOV && c[i].vecOp != RSX_VEC_MUL)
		return 0;
	for(j = i + 1; !start[j]; j++) {
		if(c[i].vecOp == RSX_VEC_TXL) {
			if(c[j].vecOp == RSX_VEC_TXL && VpSameCoordinate(i, j, start, live))
				return 1;
			continue;
		}
		/* all of these join two writes of different elements of one register */
		if(c[j].vecOp == RSX_VEC_NOP || c[i].vec.temp != c[j].vec.temp || c[i].vec.out != c[j].vec.out ||
		   (c[i].vec.mask & c[j].vec.mask))
			continue;
		if(c[i].vecOp == RSX_VEC_MUL ? c[j].vecOp == RSX_VEC_MUL &&
		   (VpHalfSums(i, j, start, live) || VpJoinCopied(i, j, start, live)) :
		   VpSumAndCopy(i, j) || (c[i].vecOp == RSX_VEC_ADD && c[j].vecOp == RSX_VEC_ADD && VpJoinCopied(i, j, start, live)))
			return 1;
	}
	return 0;
}

/* The final instructions: joined outputs and paired units. */
static void SettleVp(void)
{
	SharedOutputValuesVp();
	JoinOutputWritesVp();
	SplitOutputCopiesVp();
	PairRenamed();
}

/* What a step can depend on outside its stretch besides the values that live after it: free temps and the literals. */
static int VpTidyShared(void)
{
	int i, n = G.npool;

	for(i = 0; i < G.npool; i++)
		n += G.pool[i].n;			/* (literals are only ever added) */
	return VpUnusedTemp() < 0 ? -1 : n;
}

/*
 * The steps above, always the first there is in the program, until there is none. After one the search goes
 * on in its stretch, a, or in an earlier one that it reaches.
 */
static int VpTidySteps(void)
{
	unsigned long long *live, *was = NULL;
	int k = 0, a = 0, i, shared, changed = 0, n;
	char *start;

	for(;;) {
		live = (unsigned long long *) malloc((G.nucode + 1) * 4 * sizeof(unsigned long long));
		start = VpStretches();
		if(!VpTempLiveness(live, 1))
			break;
		if(was) {
			/* the stretches before a stay searched where the same values live after them */
			for(i = 1; i <= a; i++)
				if(start[i] && memcmp(&live[i * 4], &was[i * 4], 4 * sizeof(live[0]))) {
					for(a = i - 1; !start[a]; a--)
						;
					break;
				}
			free(was);
			was = NULL;
			k = a;
		}
		shared = VpTidyShared();
		n = G.nucode;
		while(k < n && !VpTidyStep(k, start, live))
			k++;
		if(k == n)
			break;
		changed = 1;
		for(a = k; !start[a]; a--)
			;
		if(shared < 0 || VpTidyShared() != shared)
			a = 0;
		was = live;
		free(start);
	}
	free(live);
	free(start);
	return changed;
}

/* The steps above as long as they find something, and SettleVp; without them where that is as short. */
static void TidyCodeVp(void)
{
	int n = G.nucode, npool = G.npool, i, k, changed = 0, branches = 0, *lines, *lines2 = NULL, plain;
	RsxVpInsn *code, *code2 = NULL;
	PoolReg *pool;

	if(n <= 0)
		return;
	code = (RsxVpInsn *) malloc(n * sizeof(RsxVpInsn));
	lines = (int *) malloc(n * sizeof(int));
	pool = (PoolReg *) malloc((npool + 1) * sizeof(PoolReg));
	memcpy(code, G.ucode, n * sizeof(RsxVpInsn));
	memcpy(lines, G.uline, n * sizeof(int));
	if(npool)
		memcpy(pool, G.pool, npool * sizeof(PoolReg));
	for(i = 0; i < n && ((G.ucode[i].vecOp == RSX_VEC_NOP) != (G.ucode[i].scaOp == RSX_SCA_NOP)); i++)
		;
	if(i == n)
		changed = VpTidySteps();
	if(changed) {
		/* the temps the steps took: back into the registers there were, where they fit */
		for(i = plain = 0; i < n; i++) {
			for(k = 0; k < 3; k++)
				if(code[i].src[k].type == RSX_SRC_TEMP && code[i].src[k].index >= plain)
					plain = code[i].src[k].index + 1;
			if(VpBranchInsn(&code[i]))
				branches = 1;
		}
		for(k = 1; k <= plain && !branches && !VpRename(k); k++)
			;
		SettleVp();
		plain = G.nucode;
		code2 = (RsxVpInsn *) malloc((plain + 1) * sizeof(RsxVpInsn));
		lines2 = (int *) malloc((plain + 1) * sizeof(int));
		pool = (PoolReg *) realloc(pool, (npool + 1) * 2 * sizeof(PoolReg));
		memcpy(code2, G.ucode, plain * sizeof(RsxVpInsn));
		memcpy(lines2, G.uline, plain * sizeof(int));
		if(npool) {
			memcpy(pool + npool + 1, G.pool, npool * sizeof(PoolReg));
			memcpy(G.pool, pool, npool * sizeof(PoolReg));
		}
		memcpy(G.ucode, code, n * sizeof(RsxVpInsn));
		memcpy(G.uline, lines, n * sizeof(int));
		G.nucode = n;
		SettleVp();
		if(plain < G.nucode) {
			memcpy(G.ucode, code2, plain * sizeof(RsxVpInsn));
			memcpy(G.uline, lines2, plain * sizeof(int));
			G.nucode = plain;
			if(npool)
				memcpy(G.pool, pool + npool + 1, npool * sizeof(PoolReg));
		}
	} else {
		SettleVp();
	}
	free(code);
	free(lines);
	free(code2);
	free(lines2);
	free(pool);
}

/* Is this what code (n instructions), its lines and literals were? */
static int VpSameCode(const RsxVpInsn *code, const int *lines, const PoolReg *pool, int n, int npool)
{
	return n == G.nucode && npool == G.npool && !memcmp(code, G.ucode, n * sizeof(RsxVpInsn)) &&
		   !memcmp(lines, G.uline, n * sizeof(int)) && (!npool || !memcmp(pool, G.pool, npool * sizeof(PoolReg)));
}

/* TidyCodeVp, or what it made of the same program before (VpFinalCount counts the programs FinishVp chooses from). */
static void TidyVp(void)
{
	VpTidied *t;
	int i, n = G.nucode, npool = G.npool;

	if(n <= 0)
		return;
	for(i = 0; i < VP_TIDIED; i++) {
		t = &G.tidied[i];
		if(t->code && VpSameCode(t->code, t->lines, t->pool, t->n, t->npool)) {
			memcpy(G.ucode, t->newCode, t->newN * sizeof(RsxVpInsn));
			memcpy(G.uline, t->newLines, t->newN * sizeof(int));
			if(npool)
				memcpy(G.pool, t->newPool, npool * sizeof(PoolReg));
			G.nucode = t->newN;
			return;
		}
	}
	t = &G.tidied[G.nextTidied++ % VP_TIDIED];
	free(t->code); free(t->lines); free(t->pool); free(t->newCode); free(t->newLines); free(t->newPool);
	memset(t, 0, sizeof(*t));
	t->n = n;
	t->npool = npool;
	t->lines = (int *) malloc(n * sizeof(int));
	t->pool = (PoolReg *) malloc((npool + 1) * sizeof(PoolReg));
	t->code = (RsxVpInsn *) malloc(n * sizeof(RsxVpInsn));
	memcpy(t->lines, G.uline, n * sizeof(int));
	memcpy(t->code, G.ucode, n * sizeof(RsxVpInsn));
	if(npool)
		memcpy(t->pool, G.pool, npool * sizeof(PoolReg));
	TidyCodeVp();
	t->newN = G.nucode;
	t->newCode = (RsxVpInsn *) malloc((G.nucode + 1) * sizeof(RsxVpInsn));
	t->newLines = (int *) malloc((G.nucode + 1) * sizeof(int));
	t->newPool = (PoolReg *) malloc((npool + 1) * sizeof(PoolReg));
	memcpy(t->newCode, G.ucode, G.nucode * sizeof(RsxVpInsn));
	memcpy(t->newLines, G.uline, G.nucode * sizeof(int));
	if(npool)
		memcpy(t->newPool, G.pool, npool * sizeof(PoolReg));
}

static int WriteBinary(FILE *out, Symbol *program)
{
	RsxCgBinary bin;
	RsxCgVpHeader header;
	unsigned int *words;
	const char *err;
	int i, ok;

	if(!G.nucode) {
		Internal("program without instructions");
		return 0;
	}
	TidyVp();
	G.ucode[G.nucode - 1].last = 1;
	words = (unsigned int *) malloc((unsigned) G.nucode * RSX_VP_UCODE_WORDS * sizeof(unsigned int));
	for(i = 0; i < G.nucode; i++) {
		err = RsxVpEncode(&G.ucode[i], words + i * RSX_VP_UCODE_WORDS);
		if(err) {
			Internal(err);
			free(words);
			return 0;
		}
	}
	RsxCgInit(&bin);
	CollectParameters(&bin, program);
	ProgramHeader(&header);
	ok = RsxCgWriteVertexProgram(out, &bin, &header, words, G.nucode * RSX_VP_UCODE_WORDS);
	RsxCgFree(&bin);
	free(words);
	if(!ok)
		FatalError("Error writing output file.");
	return ok;
}

static int FpPoolRegister(const float *v, int mask, const char *left, int nleft);

/* Components of an input that a fragment instruction's source k reads. */
static int FpInputComps(const RsxFpInsn *in, int k)
{
	int n, pos = 0, c, comps = 0;

	switch(in->op) {
	case RSX_FP_DP2: case RSX_FP_DP2A: n = 2; break;
	case RSX_FP_DP3: n = 3; break;
	case RSX_FP_DP4: n = 4; break;
	case RSX_FP_RCP: case RSX_FP_RSQ: case RSX_FP_EX2: case RSX_FP_LG2: case RSX_FP_COS: case RSX_FP_SIN:
	case RSX_FP_UP2: case RSX_FP_UP16: case RSX_FP_UP4: case RSX_FP_UPB: case RSX_FP_UPG:
		n = 1;
		break;
	case RSX_FP_PK2: case RSX_FP_PK16: n = 2; break;
	case RSX_FP_PK4: case RSX_FP_PKB: case RSX_FP_PKG: n = 4; break;
	case RSX_FP_TEX: case RSX_FP_TXP: case RSX_FP_TXB: case RSX_FP_TXL: case RSX_FP_TXD:
		if(k > 0 && in->op != RSX_FP_TXD) {
			n = 1;
			break;
		}
		switch(G.texTarget[in->texUnit]) {
		case TYPE_BASE_SAMPLER1D: n = 1; break;
		case TYPE_BASE_SAMPLER3D: case TYPE_BASE_SAMPLERCUBE: n = 3; break;
		default: n = 2; break;
		}
		if(in->op == RSX_FP_TXP)
			pos = 1 << 3;
		break;
	default:
		n = 0;
		pos = in->mask;
		break;
	}
	pos |= (1 << n) - 1;
	for(c = 0; c < 4; c++) {
		if(pos & (1 << c))
			comps |= 1 << in->src[k].swz[c];
	}
	return comps;
}

/* The R registers the fragment microcode reads or writes: one past the highest (Hn is half of
   R(n/2)). The header has it, and the listing's TEMP declarations: G.maxTemp is from before the
   registers were allocated again, which may take one more. */
static int FpTempsUsed(void)
{
	int i, k, regs = 0;

	for(i = 0; i < G.nfucode; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(in->flow)
			continue;
		if(in->dst != RSX_FP_NO_DST && (in->dstHalf ? in->dst / 2 : in->dst) + 1 > regs)
			regs = (in->dstHalf ? in->dst / 2 : in->dst) + 1;
		for(k = 0; k < in->nsrc; k++) {
			if(in->src[k].type == RSX_FP_SRC_TEMP &&
			   (in->src[k].half ? in->src[k].index / 2 : in->src[k].index) + 1 > regs)
				regs = (in->src[k].half ? in->src[k].index / 2 : in->src[k].index) + 1;
		}
	}
	return regs;
}

/* The fragment program header, from the registers the microcode reads and writes. */
static void FpProgramHeader(RsxCgFpHeader *h)
{
	unsigned int notOnly2D = 0;
	int i, k, regs, tex;

	memset(h, 0, sizeof(*h));
	regs = FpTempsUsed();
	if(regs < 2)
		regs = 2;
	for(i = 0; i < G.nfucode; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(in->flow)
			continue;
		for(k = 0; k < in->nsrc; k++) {
			if(in->src[k].type != RSX_FP_SRC_INPUT)
				continue;
			switch(in->input) {
			case REG_FPIN_COL0: h->attributeInputMask |= 1u << 0 | 1u << 2; break;	/* front and back */
			case REG_FPIN_COL1: h->attributeInputMask |= 1u << 1 | 1u << 3; break;
			case REG_FPIN_FOGC: h->attributeInputMask |= 1u << 4; break;
			default:
				if(in->input >= REG_FPIN_TEX0 && in->input <= REG_FPIN_TEX9) {
					tex = in->input - REG_FPIN_TEX0;
					h->attributeInputMask |= 1u << (tex < 8 ? 14 + tex : 12 + tex - 8);
					h->texCoordsInputMask |= 1u << tex;
					if(FpInputComps(in, k) & 0xc)		/* z or w */
						notOnly2D |= 1u << tex;
				}
				break;
			}
		}
	}
	h->texCoords2D = 0xffff & ~notOnly2D;
	if(regs < Cg->options.MinRegisterCount)		/* -regcount: for several render targets */
		regs = Cg->options.MinRegisterCount;
	h->registerCount = (unsigned int) regs;
	if(G.kill)
		h->flags |= RSX_SHADER_FP_KILL;
	for(k = 0; k < G.nfucode && G.colorH0; k++)
		if(G.fline[k] >= 0 && strstr(G.lines[G.fline[k]], "o[COLH]")) {
			h->flags |= RSX_SHADER_FP_COLOR_H0;		/* written there by ColorToH0Fp */
			break;
		}
	if((G.reserved & TBIT(REG_FPOUT_DEPTH)) && OutputWritten(REG_FPOUT_DEPTH, 1 << RSX_FP_DEPTH_COMPONENT))
		h->flags |= RSX_SHADER_FP_DEPTH;
}

static int WriteFpBinary(FILE *out, Symbol *program)
{
	RsxCgBinary bin;
	RsxCgFpHeader header;
	unsigned int *words;
	int *offset;
	const char *err = NULL;
	int i, j, n, ok;

	RsxCgInit(&bin);
	CollectParameters(&bin, program);
	for(i = 0; i < G.nfucode; i++) {		/* a uniform's slot starts out with its default value */
		RsxFpInsn *in = &G.fucode[i];

		if(in->constParam < 0)
			continue;
		for(j = 0; j < bin.nparams; j++) {
			if(G.paramReg[j] == in->constParam && bin.params[j].hasDefault)
				memcpy(in->constVal, bin.params[j].defaultValue, sizeof(in->constVal));
		}
	}
	G.fucode[G.nfucode - 1].end = 1;
	words = (unsigned int *) malloc(G.nfucode * 8 * sizeof(unsigned int));
	offset = (int *) malloc((G.nfucode + 1) * sizeof(int));
	n = RsxFpEncode(G.fucode, G.nfucode, words, offset, &err);
	if(n < 0) {
		Internal(err);
		RsxCgFree(&bin);
		free(words);
		free(offset);
		return 0;
	}
	for(i = 0; i < G.nfucode; i++) {
		if(G.fucode[i].constParam < 0 || !RsxFpHasConst(&G.fucode[i]))
			continue;
		for(j = 0; j < bin.nparams; j++) {
			if(G.paramReg[j] == G.fucode[i].constParam)
				RsxCgAddConstOffset(&bin.params[j], (offset[i] + 4) * 4);
		}
	}
	FpProgramHeader(&header);
	ok = RsxCgWriteFragmentProgram(out, &bin, &header, words, n);
	RsxCgFree(&bin);
	free(words);
	free(offset);
	if(!ok)
		FatalError("Error writing output file.");
	return ok;
}

/* Fragment programs: closes the code. A flow instruction's target must be an instruction, and
   the program needs one at all; MOV R0, R0 serves (COLOR0 is always in R0). */
/*
 * Fragment programs: register reallocation on the finished code. Each register component's
 * lifetime splits into values (a write and the reads up to the next write); the values one
 * operand names move together, and the groups are packed into as few registers as their
 * lifetimes allow, components unchanged. The code generator holds a register per level of a
 * nested expression and a register per variable; this gives back what they do not need.
 *
 * A group that only H or X precision instructions write holds values fp16 represents exactly:
 * it may live in an H register, half of an R register (H2n is Rn.xy, H2n+1 is Rn.zw; H0 to H47
 * and R0 to R47 exist).
 *
 * Without a flow graph, a write starts a new value only outside IF and loop bodies and when it
 * is unconditional; any other write continues the value there (so a value written in one
 * branch and read after ENDIF stays one value). A group that overlaps a loop body is live
 * through all of it.
 *
 * An instruction outside IF and loop bodies computing what an earlier one computed, from the
 * same values, goes: its readers read the earlier result ("b * p.x" written out in several
 * statements). Vertex programs run this too (VpReallocate).
 */
/* AllocateAndScheduleFp: output registers hold nothing else, also before they are written (a
   lookup into one then need not wait for temps there) */
static int FpOutputsWhole;
static int VpViewBase;				/* VpReallocateRange: the vertex instruction the view's first stands for */
static int FpReallocKept;			/* ReallocateTemps: the new order and registers were kept */

typedef struct FpWeb { int parent, start, end, startDef, fresh, comps, color, hBad, exact, hsel, units, reg, pref, shared, joined, coloured;
					   int perm[4], permuted, partner;
					   int es[4], ee[4], edef[4];	/* each element's lifetime (FpElementLives) */ } FpWeb;

/* The 16-bit units of an R register a value of the given components takes, as R or as H half
   hsel. */
static int WebUnits(int comps, int hsel)
{
	int c, u = 0;

	for(c = 0; c < 4; c++) {
		if(comps & (1 << c))
			u |= hsel < 0 ? 3 << (2 * c) : 1 << (4 * hsel + c);
	}
	return u;
}

static int WebFind(FpWeb *w, int i)
{
	while(w[i].parent != i)
		i = w[i].parent = w[w[i].parent].parent;
	return i;
}

static void WebUnion(FpWeb *w, int a, int b)
{
	a = WebFind(w, a);
	b = WebFind(w, b);
	if(a != b)
		w[b].parent = a;
}

static int NewWeb(FpWeb *w, int *n, int i, int def, int comp, int reg)
{
	w[*n].reg = reg;
	w[*n].parent = *n;
	w[*n].start = w[*n].end = i;
	w[*n].startDef = w[*n].fresh = def;
	w[*n].comps = 1 << comp;
	w[*n].color = -1;
	w[*n].hBad = w[*n].exact = 0;
	w[*n].hsel = -1;
	w[*n].units = 0;
	w[*n].pref = -1;
	w[*n].shared = w[*n].joined = 0;
	w[*n].perm[0] = 0;
	w[*n].perm[1] = 1;
	w[*n].perm[2] = 2;
	w[*n].perm[3] = 3;
	w[*n].permuted = 0;
	w[*n].partner = -1;
	return (*n)++;
}

/*
 * Schedules each straight-line stretch of fragment code (between flow instructions and their
 * targets) for register pressure: of the instructions whose operands are ready, the one that
 * frees the most register units for the fewest new ones goes first ("TEX a; TEX b; ADD;
 * TEX c; ADD" rather than all lookups before the sum); when each would add a value, the one
 * that comes first in the original order goes. Groups are the values ReallocateTemps
 * found; an instruction only waits for others that touch the same group in the same
 * component with a write between them, and for the instructions before it that set or test
 * the condition register. A stretch keeps its order unless the new one lowers its peak.
 */
static int GroupUnits(FpWeb *w, int g)
{
	int c, u = 0;

	if((G.reserved >> w[g].reg) & 1)
		return 8;
	for(c = 0; c < 4; c++) {
		if(w[g].comps & (1 << c))
			u += w[g].hBad ? 2 : 1;
	}
	return u;
}

/* The groups instruction i names (at most 4: three sources and the destination). */
static int InsnGroups(FpWeb *w, const int *dstWeb, const int *srcWeb, int i, int *gs)
{
	int k, j, g, n = 0;

	for(k = 0; k < 4; k++) {
		int web = k < 3 ? srcWeb[i * 3 + k] : dstWeb[i];

		if(web < 0)
			continue;
		g = WebFind(w, web);
		for(j = 0; j < n && gs[j] != g; j++)
			;
		if(j == n)
			gs[n++] = g;
	}
	return n;
}

/* The groups instruction a + i names, as ScheduleSegment found them (InsnGroups). */
static int SegGroups(const int *grp, int i, int *gs)
{
	memcpy(gs, grp + i * 5 + 1, 4 * sizeof(int));
	return grp[i * 5];
}

/* Fragment programs: does instruction d run whenever instruction j (after it) runs? Not if d
   is in a branch or loop body j is not in. */
static int FpDominates(int d, int j)
{
	int f;

	for(f = 0; f < G.nfucode; f++) {
		RsxFpInsn *in = &G.fucode[f];
		int e;

		if(!in->flow || f > d)
			continue;
		if(in->op == RSX_FP_IFE) {
			e = in->elseTarget >= 0 && in->elseTarget < in->endTarget ? in->elseTarget : in->endTarget;
			if(d > f && d < e && !(j > f && j < e))
				return 0;
			if(d >= e && d < in->endTarget && !(j >= e && j < in->endTarget))
				return 0;
		} else if(in->op == RSX_FP_LOOP || in->op == RSX_FP_REP) {
			if(d > f && d < in->endTarget && !(j > f && j < in->endTarget))
				return 0;
		}
	}
	return 1;
}

/* Fragment programs: are instructions d and j in one loop body? */
static int FpInLoopWith(int d, int j)
{
	int f;

	for(f = 0; f < G.nfucode; f++) {
		RsxFpInsn *in = &G.fucode[f];

		if(in->flow && (in->op == RSX_FP_LOOP || in->op == RSX_FP_REP) && d > f && d < in->endTarget &&
		   j > f && j < in->endTarget)
			return 1;
	}
	return 0;
}

/* Does an instruction read component c of temp r? */
static int FpReadsElement(const RsxFpInsn *in, int r, int c)
{
	int k;

	for(k = 0; k < in->nsrc && !in->flow; k++)
		if(in->src[k].type == RSX_FP_SRC_TEMP && in->src[k].index == r && !in->src[k].half &&
		   (in->src[k].swz[0] == c || in->src[k].swz[1] == c || in->src[k].swz[2] == c || in->src[k].swz[3] == c))
			return 1;
	return 0;
}

/* May the next round of a loop around instruction i read what i writes to component c of temp r?
   Where something before i reads it that no write of the same round always comes before. */
static int FpReadNextRound(int i, int r, int c)
{
	int f, j, d;

	for(f = 0; f < i; f++) {
		const RsxFpInsn *l = &G.fucode[f];

		if(!l->flow || (l->op != RSX_FP_LOOP && l->op != RSX_FP_REP) || i >= l->endTarget)
			continue;
		for(j = f + 1; j <= i; j++) {
			if(!FpReadsElement(&G.fucode[j], r, c))
				continue;
			for(d = j - 1; d > f; d--) {
				const RsxFpInsn *in = &G.fucode[d];

				if(!in->flow && in->dst == r && !in->dstHalf && (in->mask & (1 << c)) && in->cond == RSX_FP_COND_TR &&
				   FpDominates(d, j))
					break;
			}
			if(d == f)
				return 1;
		}
	}
	return 0;
}

/* Fragment programs: is the value of register r component c that instruction i (in an if or a
   loop) overwrites read nowhere later, other than after i on every path? A write in a branch then
   starts a new value, as one outside does. */
static int FpOldValueDead(int i, int r, int c)
{
	int j, f;

	if((G.reserved >> r) & 1 || FpReadNextRound(i, r, c))
		return 0;
	for(j = i + 1; j < G.nfucode; j++) {
		RsxFpInsn *in = &G.fucode[j];
		int depth = 0;

		if(in->flow)
			continue;
		if(FpReadsElement(in, r, c) && !FpDominates(i, j))
			return 0;
		if(in->dst == r && !in->dstHalf && (in->mask & (1 << c)) && in->cond == RSX_FP_COND_TR) {
			for(f = 0; f < G.nfucode; f++) {
				RsxFpInsn *fl = &G.fucode[f];

				if(fl->flow && (fl->op == RSX_FP_IFE || fl->op == RSX_FP_LOOP || fl->op == RSX_FP_REP) &&
				   j > f && j < fl->endTarget)
					depth++;
			}
			if(!depth)
				return 1;		/* overwritten on every path */
		}
	}
	return 1;
}

/* Fragment program scheduling rules, which ReallocateTemps tries in turn: FP_SCHED_PARTIAL also
   works towards instructions that only take values closer to their last reads when that beats
   freeing one far ahead; FP_SCHED_NET counts what a target frees less the value it starts;
   FP_SCHED_PASS orders for the passes instead: the ready instruction with the longest chain of
   instructions still waiting on it first (a lookup counting two), the order kept whatever its
   registers (the reference compiler's FXAA starts the long chain through the direction and its
   lookups early, and leaves the centre's lookup and the contrast test for the passes after);
   FP_SCHED_UP builds the order from its end (ScheduleUpwards), with FP_SCHED_UP_LAST by the value
   read last more than by what is live */
enum { FP_SCHED_PARTIAL = 1, FP_SCHED_NET = 2, FP_SCHED_PASS = 4, FP_SCHED_UP = 8, FP_SCHED_UP_LAST = 16 };
static int IsFpLookup(int op);
static int FpSchedRule;

/* Fragment programs: a full copy of an input register ("MOV R1, f[TEX2]"), unconditional and
   unchanged, into a temp of its own (web dw)? */
/* Can instruction i's result stand in for a later instruction computing the same? Arithmetic
   writing a temp unconditionally, nothing else; vertex programs: what VpReallocate keeps in
   order does not count. */
static int FpPureInsn(int i)
{
	const RsxFpInsn *in = &G.fucode[i];
	int k;

	if(in->flow || in->dst == RSX_FP_NO_DST || in->dstHalf || in->cond != RSX_FP_COND_TR || in->ccUpdate ||
	   (G.reserved >> in->dst) & 1 || (in->tag & 1))
		return 0;
	if(G.fp && (in->op == RSX_FP_KIL || in->op == RSX_FP_TEX || in->op == RSX_FP_TXP || in->op == RSX_FP_TXD ||
				in->op == RSX_FP_TXB || in->op == RSX_FP_TXL || in->op == RSX_FP_DDX || in->op == RSX_FP_DDY))
		return 0;
	if(!G.fp && G.ucode[VpViewBase + (in->tag >> 1)].vecOp == RSX_VEC_TXL)
		return 0;
	for(k = 0; k < in->nsrc; k++) {
		if(in->src[k].half)
			return 0;
	}
	return 1;
}

/* Do instructions i and j compute the same, given that their temp sources read the same values
   (vn: the web of each component each source reads; a web a write keeping the old value has
   joined holds more than one value)? */
static int FpSameInsn(int i, int j, const int *vn, const FpWeb *w)
{
	const RsxFpInsn *a = &G.fucode[i], *b = &G.fucode[j];
	int k, c;

	if(a->mask != b->mask || a->nsrc != b->nsrc)
		return 0;
	for(k = 0; k < a->nsrc; k++) {
		if(a->src[k].type != b->src[k].type)
			return 0;
		if(a->src[k].type == RSX_FP_SRC_TEMP) {
			for(c = 0; c < 4; c++) {
				if(vn[i * 12 + k * 4 + c] != vn[j * 12 + k * 4 + c] ||
				   (vn[i * 12 + k * 4 + c] >= 0 && w[vn[i * 12 + k * 4 + c]].joined))
					return 0;
			}
		}
	}
	if(!G.fp) {
		/* the vertex instructions themselves, temp registers aside */
		RsxVpInsn x = G.ucode[VpViewBase + (a->tag >> 1)], y = G.ucode[VpViewBase + (b->tag >> 1)];

		for(k = 0; k < 3; k++) {
			if(x.src[k].type == RSX_SRC_TEMP)
				x.src[k].index = 0;
			if(y.src[k].type == RSX_SRC_TEMP)
				y.src[k].index = 0;
			if(x.src[k].rel || y.src[k].rel)
				return 0;
		}
		x.vec.temp = x.vec.temp == RSX_VP_NO_REG ? RSX_VP_NO_REG : 0;
		x.sca.temp = x.sca.temp == RSX_VP_NO_REG ? RSX_VP_NO_REG : 0;
		y.vec.temp = y.vec.temp == RSX_VP_NO_REG ? RSX_VP_NO_REG : 0;
		y.sca.temp = y.sca.temp == RSX_VP_NO_REG ? RSX_VP_NO_REG : 0;
		x.last = y.last = 0;
		return x.vecOp == y.vecOp && x.scaOp == y.scaOp && x.sat == y.sat && x.vec.out == y.vec.out &&
			   x.sca.out == y.sca.out && x.vec.mask == y.vec.mask && x.sca.mask == y.sca.mask &&
			   x.vec.temp == y.vec.temp && x.sca.temp == y.sca.temp && !memcmp(x.src, y.src, sizeof(x.src));
	}
	if(a->op != b->op || a->prec != b->prec || a->fixedSrc != b->fixedSrc || a->sat != b->sat || a->scale != b->scale || a->bx2 != b->bx2 ||
	   a->halfOut != b->halfOut)
		return 0;
	for(k = 0; k < a->nsrc; k++) {
		if(memcmp(a->src[k].swz, b->src[k].swz, 4) || a->src[k].neg != b->src[k].neg || a->src[k].cut != b->src[k].cut ||
		   a->src[k].abs != b->src[k].abs)
			return 0;
		if(a->src[k].type == RSX_FP_SRC_INPUT && (a->input != b->input || a->noPersp != b->noPersp))
			return 0;
		if(a->src[k].type == RSX_FP_SRC_CONST &&
		   (a->constParam != b->constParam || memcmp(a->constVal, b->constVal, sizeof(a->constVal))))
			return 0;
	}
	return 1;
}

/* The X instruction's source k, read from a copy to fixed, takes what the copy reads: it cuts it. */
static void FpCutSource(RsxFpInsn *in, int k)
{
	in->src[k].cut = 1;
	if(in->op == RSX_FP_MOV)
		in->fixedSrc = 0;		/* a copy of a fixed value no more */
}

static int InputCopy(const RsxFpInsn *in, int dw)
{
	return !in->flow && in->op == RSX_FP_MOV && in->nsrc == 1 && dw >= 0 && in->mask == 0xf &&
		   in->cond == RSX_FP_COND_TR && !in->sat && !in->scale && !in->bx2 && !in->ccUpdate &&
		   in->dst != RSX_FP_NO_DST && !((G.reserved >> in->dst) & 1) &&
		   in->src[0].type == RSX_FP_SRC_INPUT && !in->src[0].neg && !in->src[0].abs &&
		   in->src[0].swz[0] == 0 && in->src[0].swz[1] == 1 && in->src[0].swz[2] == 2 && in->src[0].swz[3] == 3;
}

/* Does instruction i add to the value of group g it reads, "MAD g, x, y, g" or "ADD g, g, x",
   with x and y not reading g? Such additions may run in any order: the sum is reassociated. */
static int AccumGroup(FpWeb *w, const int *dstWeb, const int *srcWeb, int i)
{
	RsxFpInsn *in = &G.fucode[i];
	int g, k, acc, c;

	if(in->flow || dstWeb[i] < 0 || in->cond != RSX_FP_COND_TR || in->ccUpdate || in->sat || in->scale ||
	   in->bx2 || (in->op != RSX_FP_MAD && in->op != RSX_FP_ADD))
		return -1;
	g = WebFind(w, dstWeb[i]);
	acc = -1;
	for(k = 0; k < in->nsrc; k++) {
		if(srcWeb[i * 3 + k] < 0 || WebFind(w, srcWeb[i * 3 + k]) != g)
			continue;
		if(acc >= 0 || (in->op == RSX_FP_MAD && k != 2))
			return -1;
		acc = k;
	}
	if(acc < 0 || in->src[acc].neg || in->src[acc].abs || in->src[acc].half != in->dstHalf)
		return -1;
	for(c = 0; c < 4; c++) {
		if((in->mask & (1 << c)) && in->src[acc].swz[c] != c)
			return -1;
	}
	return g;
}

/* The elements (group * 4 + element) instruction i reads and writes, each once; how many. */
static int InsnElements(FpWeb *w, const int *dstWeb, const int *srcWeb, int i, int *el)
{
	const RsxFpInsn *in = &G.fucode[i];
	int k, c, x, n = 0, e, pos;

	for(k = 0; k <= in->nsrc; k++) {
		int web = k < in->nsrc ? srcWeb[i * 3 + k] : dstWeb[i];

		if(web < 0)
			continue;
		web = WebFind(w, web);
		pos = k == in->nsrc ? in->mask : RsxFpReadPositions(in->op, k, in->op == RSX_FP_KIL ? 15 : in->mask);
		for(c = 0; c < 4; c++) {
			if(!((pos >> c) & 1))
				continue;
			e = web * 4 + (k < in->nsrc ? in->src[k].swz[c] : c);
			for(x = 0; x < n && el[x] != e; x++)
				;
			if(x == n)
				el[n++] = e;
		}
	}
	return n;
}

/*
 * The condition register's values in the stretch of m instructions from a on: of[i] = the number
 * of the one instruction a + i sets or tests, in the order they come, -1 if none. A value starts
 * where nothing set before is still needed; its instructions keep their order, but whole values
 * may change places ("MOVC RC, R1; MOV R2(LT), -R2;" twice). *in, *out: the first may hold what
 * came before the stretch, the last may be needed after it. Returns how many there are.
 */
static int CondValues(int a, int m, int *of, int *in, int *out)
{
	int i, c, live, n = 0, *need = (int *) malloc((m + 1) * sizeof(int));

	live = *out = a + m < G.nfucode ? 15 : 0;
	for(i = m - 1; i >= 0; i--) {
		const RsxFpInsn *x = &G.fucode[a + i];

		if(x->ccUpdate && x->cond == RSX_FP_COND_TR)
			live &= ~x->mask;
		if(x->cond != RSX_FP_COND_TR || x->op == RSX_FP_KIL)
			for(c = 0; c < 4; c++)
				if(x->op == RSX_FP_KIL || ((x->mask >> c) & 1))
					live |= 1 << x->ccSwz[c];
		need[i] = live;
	}
	*in = live;
	for(i = 0; i < m; i++) {
		const RsxFpInsn *x = &G.fucode[a + i];

		of[i] = -1;
		if(!x->ccUpdate && x->cond == RSX_FP_COND_TR && x->op != RSX_FP_KIL)
			continue;
		if(!n || !need[i])
			n++;
		of[i] = n - 1;
	}
	free(need);
	return n;
}

/*
 * ScheduleSegment's order built from its end: of the instructions nothing left waits for, the
 * one that leaves the fewest units live before it goes next, and of those the one computing the
 * value whose reader was placed last, so that a value is computed just before it is read and one
 * expression is finished before the next is begun (upwards). Going forwards, the lookups all
 * look alike: which one an expression needs first is seen from its end. The condition register
 * holds one of its values (CondValues) at a time: one is begun only when no other is, and when
 * every one that waits for it, directly or not, is placed. before, later: the groups live
 * before and after the stretch; anc: what each instruction waits for.
 */
static int ScheduleUpwards(FpWeb *w, int nw, const int *dstWeb, const int *srcWeb, int a, int m, const char *edge,
							const unsigned *anc, int words, const int *gu, const int *before, const int *later, int *perm)
{
	int *el = (int *) malloc((size_t) m * 17 * sizeof(int)), *left = (int *) calloc((size_t) nw * 4, sizeof(int));
	int *opened = (int *) calloc((size_t) nw * 4, sizeof(int)), *succs = (int *) calloc(m, sizeof(int));
	char *done = (char *) calloc(m, 1), *wait;
	int *cv = (int *) malloc(m * sizeof(int)), *cvLeft, *cvWait, ncv, cvIn, cvOut, cvOpen = -1;
	int i, j, k, best;

	ncv = CondValues(a, m, cv, &cvIn, &cvOut);
	cvLeft = (int *) calloc(ncv + 1, sizeof(int));
	cvWait = (int *) calloc(ncv + 1, sizeof(int));		/* the values to place before each */
	wait = (char *) calloc((size_t) ncv * ncv + 1, 1);
	for(i = 0; i < m; i++) {
		if(cv[i] < 0)
			continue;
		cvLeft[cv[i]]++;
		for(j = 0; j < i; j++)
			if(cv[j] >= 0 && cv[j] != cv[i] && ((anc[i * words + j / 32] >> (j % 32)) & 1))
				wait[cv[j] * ncv + cv[i]] = 1;
	}
	for(i = 1; i < ncv && cvIn; i++)
		wait[i] = 1;			/* the first one stays the first */
	for(i = 0; i < ncv - 1 && cvOut; i++)
		wait[i * ncv + ncv - 1] = 1;
	for(i = 0; i < ncv * ncv; i++)
		cvWait[i / ncv] += wait[i];
	for(i = 0; i < m; i++) {
		el[i * 17] = InsnElements(w, dstWeb, srcWeb, a + i, el + i * 17 + 1);
		for(k = 1; k <= el[i * 17]; k++)
			left[el[i * 17 + k]]++;
		for(j = 0; j < m; j++)
			succs[i] += edge[i * m + j];
	}
	for(j = m - 1; j >= 0; j--) {
		int bestAdd = 0, bestAge = 0;

		best = -1;
		for(i = m - 1; i >= 0; i--) {
			int add = 0, age = 0;

			if(done[i] || succs[i])
				continue;
			if(cv[i] >= 0 && cv[i] != cvOpen && (cvOpen >= 0 || cvWait[cv[i]]))
				continue;
			for(k = 1; k <= el[i * 17]; k++) {
				int e = el[i * 17 + k], g = e >> 2;

				if(!opened[e] && !later[g])
					add += gu[g];
				if(left[e] == 1 && !before[g])
					add -= gu[g];
				if(opened[e] > age && dstWeb[a + i] >= 0 && WebFind(w, dstWeb[a + i]) == g)
					age = opened[e];
			}
			if((FpSchedRule & FP_SCHED_UP_LAST) && add > 0)
				add = 1;
			if(best < 0 || add < bestAdd || (add == bestAdd && age > bestAge)) {
				best = i;
				bestAdd = add;
				bestAge = age;
			}
		}
		if(best < 0)
			break;			/* cannot happen: the original order is a schedule */
		perm[j] = best;
		done[best] = 1;
		if(cv[best] >= 0) {
			cvOpen = --cvLeft[cv[best]] ? cv[best] : -1;
			for(i = 0; i < ncv && cvOpen < 0; i++)
				cvWait[i] -= wait[i * ncv + cv[best]];
		}
		for(i = 0; i < m; i++)
			succs[i] -= edge[i * m + best];
		for(k = 1; k <= el[best * 17]; k++) {
			left[el[best * 17 + k]]--;
			if(!opened[el[best * 17 + k]])
				opened[el[best * 17 + k]] = m - j;
		}
	}
	free(el); free(left); free(opened); free(succs); free(done); free(cv); free(cvLeft); free(cvWait); free(wait);
	return j < 0;
}

static void ScheduleSegment(FpWeb *w, int nw, int *dstWeb, int *srcWeb, int *killAt, int a, int b)
{
	int m = b - a, i, j, k, c, r, g, ng, best, bestScore, peak, origPeak, live, area = 0, origArea = 0;
	char *edge, *done;
	int *preds, *perm, *refs, *later, *isLive, gs[4], *height = NULL;
	RsxFpInsn *in, *code;
	int *lineSlot, *tmp;
	unsigned *anc = NULL;
	char **lines;
	struct Ev { int i, g, write, prev; } *ev;
	int nev, *grp, *evHead, *evComp, words = (m + 31) / 32, *gu, *uOff, *uList, *dstG, *potOf, *last;
	unsigned *doneBits;

	if(m < 3)
		return;
	for(i = a; i + 1 < b; i++) {
		if(G.fline[i + 1] != G.fline[i] + 1)
			return;			/* lines not in step with the code: leave it */
	}
	edge = (char *) calloc((size_t) m * m, 1);
	preds = (int *) calloc(m, sizeof(int));
	done = (char *) calloc(m, 1);
	perm = (int *) malloc(m * sizeof(int));
	refs = (int *) calloc(nw, sizeof(int));
	later = (int *) calloc(nw, sizeof(int));
	isLive = (int *) calloc(nw, sizeof(int));
	ev = (struct Ev *) malloc((size_t) m * 16 * sizeof(*ev));
	/* the groups each instruction names (grp[i * 5]: how many), the same all along */
	grp = (int *) calloc((size_t) m * 5, sizeof(int));
	for(i = 0; i < m; i++)
		grp[i * 5] = InsnGroups(w, dstWeb, srcWeb, a + i, grp + i * 5 + 1);
	/* for the list scheduling: each group's units; the instructions naming it, in order
	   (uList[uOff[g] .. uOff[g + 1]]); the group each instruction writes; which have run */
	gu = (int *) malloc(nw * sizeof(int));
	uOff = (int *) calloc(nw + 1, sizeof(int));
	uList = (int *) malloc((size_t) m * 4 * sizeof(int));
	dstG = (int *) malloc(m * sizeof(int));
	potOf = (int *) calloc(m, sizeof(int));
	last = (int *) malloc(m * sizeof(int));
	doneBits = (unsigned *) calloc(words, sizeof(unsigned));
	for(g = 0; g < nw; g++)
		gu[g] = GroupUnits(w, g);
	for(i = 0; i < m; i++) {
		for(k = 0; k < grp[i * 5]; k++)
			uOff[grp[i * 5 + 1 + k] + 1]++;
		dstG[i] = dstWeb[a + i] >= 0 ? WebFind(w, dstWeb[a + i]) : -1;
	}
	for(g = 0; g < nw; g++)
		uOff[g + 1] += uOff[g];
	{
		int *fill = (int *) malloc(nw * sizeof(int));

		memcpy(fill, uOff, nw * sizeof(int));
		for(i = 0; i < m; i++)
			for(k = 0; k < grp[i * 5]; k++)
				uList[fill[grp[i * 5 + 1 + k]]++] = i;
		free(fill);
	}
	/* dependences: per component, events of one group with a write between them. Per group, not
	   per register the code names: a group may span several of them (a copy joined with its
	   source, a sum with what it adds to), all one register in the end ("MOV R3, c[3]; MOV R4.w,
	   R3.x; MOV R7.x, R0.w" with R7 joined to R3: R7.x is written after R3.x is read) */
	/* evHead[g]: the last event of group g in component evComp[g]; ev[].prev: the one before */
	evHead = (int *) malloc(nw * sizeof(int));
	evComp = (int *) malloc(nw * sizeof(int));
	for(g = 0; g < nw; g++)
		evComp[g] = -1;
	nev = 0;
	for(c = 0; c < 4; c++) {
		int first = nev;

		for(i = a; i < b; i++) {
			in = &G.fucode[i];
			for(k = 0; k <= in->nsrc; k++) {
				int write = k == in->nsrc, web, used = 0;

				if(write) {
					if(in->dst == RSX_FP_NO_DST || !(in->mask & (1 << c)) || dstWeb[i] < 0)
						continue;
					web = dstWeb[i];
				} else {
					if(in->src[k].type != RSX_FP_SRC_TEMP || srcWeb[i * 3 + k] < 0)
						continue;
					for(j = 0; j < 4; j++)
						used |= in->src[k].swz[j] == c;
					if(!used)
						continue;
					web = srcWeb[i * 3 + k];
				}
				g = WebFind(w, web);
				for(j = evComp[g] == c ? evHead[g] : -1; j >= first; j = ev[j].prev) {
					if((ev[j].write || write) && ev[j].i != i)
						edge[(ev[j].i - a) * m + (i - a)] = 1;
				}
				if(nev < m * 16) {
					ev[nev].i = i;
					ev[nev].g = g;
					ev[nev].write = write;
					ev[nev].prev = evComp[g] == c ? evHead[g] : -1;
					evHead[g] = nev;
					evComp[g] = c;
					nev++;
				}
			}
		}
		nev = first;		/* events of one component only */
	}
	/* a shared input copy, and a result standing in for a later same computation (see
	   ReallocateTemps), come before every reader, also those naming the register of the
	   instruction that went */
	for(i = a; i < b; i++) {
		int n2, gs2[4], x;

		if(!InputCopy(&G.fucode[i], dstWeb[i]) && !(dstWeb[i] >= 0 && w[WebFind(w, dstWeb[i])].shared))
			continue;
		g = WebFind(w, dstWeb[i]);
		for(j = i + 1; j < b; j++) {
			n2 = SegGroups(grp, j - a, gs2);
			for(x = 0; x < n2 && gs2[x] != g; x++)
				;
			if(x < n2)
				edge[(i - a) * m + (j - a)] = 1;
		}
	}
	/* additions to one sum ("s += x * y" each time) may run in any order among themselves; every
	   other instruction touching the sum keeps its place relative to each of them. The sum's
	   values may lie in several registers, so these edges are set here, not per register. */
	{
		int *accG = (int *) malloc(m * sizeof(int)), n2, gs2[4], x;

		for(i = 0; i < m; i++)
			accG[i] = AccumGroup(w, dstWeb, srcWeb, a + i);
		for(i = 0; i < m; i++) {
			if(accG[i] < 0)
				continue;
			for(j = 0; j < m; j++) {
				if(j == i)
					continue;
				if(accG[j] == accG[i]) {
					edge[i * m + j] = 0;
					continue;
				}
				n2 = SegGroups(grp, j, gs2);
				for(x = 0; x < n2 && gs2[x] != accG[i]; x++)
					;
				if(x < n2) {
					if(j < i)
						edge[j * m + i] = 1;
					else
						edge[i * m + j] = 1;
				}
			}
		}
		free(accG);
	}
	/* the condition register, and what tag bit 0 marks (VpReallocate: outputs, A0): kept in order */
	{
	int *cv = (int *) malloc(m * sizeof(int)), x;

	if(FpSchedRule & FP_SCHED_UP)
		CondValues(a, m, cv, &x, &g);
	for(i = a, j = -1; i < b; i++) {
		in = &G.fucode[i];
		if((FpSchedRule & FP_SCHED_UP) && j >= 0 && cv[i - a] != cv[j - a] && cv[i - a] >= 0)
			j = -1;				/* (ScheduleUpwards keeps the values apart) */
		if(in->ccUpdate || in->cond != RSX_FP_COND_TR || in->op == RSX_FP_KIL || (in->tag & 1)) {
			if(j >= 0)
				edge[(j - a) * m + (i - a)] = 1;
			j = i;
		}
	}
	free(cv);
	}
	/* a lookup after a KIL stays after it, where asked */
	for(i = 0; i < m && G.fp && RsxFpKillFirst; i++) {
		if(G.fucode[a + i].op != RSX_FP_KIL)
			continue;
		for(j = i + 1; j < m; j++)
			if(IsFpLookup(G.fucode[a + j].op))
				edge[i * m + j] = 1;
	}
	for(i = 0; i < m; i++)
		for(j = 0; j < m; j++)
			preds[j] += edge[i * m + j];
	/* references in the stretch, and liveness around it */
	for(i = 0; i < G.nfucode; i++) {
		if(G.fucode[i].flow)
			continue;
		ng = InsnGroups(w, dstWeb, srcWeb, i, gs);
		for(k = 0; k < ng; k++) {
			if(i >= a && i < b)
				refs[gs[k]]++;
			else if(i >= b || ((G.reserved >> w[gs[k]].reg) & 1))
				later[gs[k]] = 1;
			else
				isLive[gs[k]] = 1;
		}
	}
	for(g = 0; g < nw; g++) {
		if((G.reserved >> w[g].reg) & 1)
			later[g] = 1;
		if(!refs[g])
			isLive[g] = 0;		/* not touched here: the same either way */
	}
	/* the original order's peak */
	{
		int *rem = (int *) malloc(nw * sizeof(int)), *lv = (int *) malloc(nw * sizeof(int));

		memcpy(rem, refs, nw * sizeof(int));
		memcpy(lv, isLive, nw * sizeof(int));
		live = 0;
		for(g = 0; g < nw; g++)
			if(lv[g])
				live += GroupUnits(w, g);
		origPeak = live;
		for(i = a; i < b; i++) {
			ng = SegGroups(grp, i - a, gs);
			for(k = 0; k < ng; k++) {
				if(!lv[gs[k]]) {
					lv[gs[k]] = 1;
					live += GroupUnits(w, gs[k]);
				}
			}
			if(live > origPeak)
				origPeak = live;
			origArea += live;
			for(k = 0; k < ng; k++) {
				if(--rem[gs[k]] == 0 && !later[gs[k]]) {
					lv[gs[k]] = 0;
					live -= GroupUnits(w, gs[k]);
				}
			}
		}
		free(rem);
		free(lv);
	}
	/* list scheduling */
	live = 0;
	for(g = 0; g < nw; g++)
		if(isLive[g])
			live += GroupUnits(w, g);
	peak = live;
	/* anc[t]: the instructions t waits for, directly or not (the original order is a schedule) */
	anc = (unsigned *) calloc((size_t) m * words, sizeof(unsigned));
	for(j = 0; j < m; j++) {
		const char *row = edge + (size_t) j * m, *at;

		for(i = j + 1; i < m && (at = (const char *) memchr(row + i, 1, m - i)) != NULL; i++) {
			i = (int) (at - row);
			for(k = 0; k <= j / 32; k++)
				anc[i * words + k] |= anc[j * words + k];
			anc[i * words + j / 32] |= 1u << (j % 32);
		}
	}
	if(FpSchedRule & FP_SCHED_PASS) {
		height = (int *) calloc(m + 1, sizeof(int));
		for(i = m - 1; i >= 0; i--) {
			const char *row = edge + (size_t) i * m, *at;

			for(k = i + 1; k < m && (at = (const char *) memchr(row + k, 1, m - k)) != NULL; k++) {
				k = (int) (at - row);
				if(height[k] > height[i])
					height[i] = height[k];
			}
			height[i] += IsFpLookup(G.fucode[a + i].op) ? 2 : 1;
		}
	}
	if(FpSchedRule & FP_SCHED_UP) {
		int *each = (int *) calloc(nw, sizeof(int));	/* the units of one element */

		for(g = 0; g < nw; g++)
			each[g] = w[g].hBad && !w[g].exact ? 2 : 1;
		j = ScheduleUpwards(w, nw, dstWeb, srcWeb, a, m, edge, anc, words, each, isLive, later, perm) ? m : 0;
		free(each);
	} else if(height && RsxFpPassOrder(G.fucode + a, m, edge, height, perm))
		j = m;		/* (the pass model's order; else the heights alone) */
	else
		j = 0;
	for(; j < m; j++) {
		int first = -1;

		best = -1;
		bestScore = 0;
		if(height) {
			for(i = 0; i < m; i++)
				if(!done[i] && !preds[i] && (best < 0 || height[i] > bestScore)) {
					best = i;
					bestScore = height[i];
				}
			if(best < 0)
				break;
			goto chosen;
		}
		for(i = 0; i < m; i++) {
			int score = 0;

			if(done[i] || preds[i])
				continue;
			ng = SegGroups(grp, i, gs);
			for(k = 0; k < ng; k++) {
				g = gs[k];
				if(!isLive[g])
					score -= gu[g];
				if(refs[g] == 1 && !later[g])
					score += gu[g];
			}
			if(best < 0 || score > bestScore) {
				best = i;
				bestScore = score;
			}
			if(first < 0)
				first = i;
		}
		if(best < 0)
			break;			/* cannot happen: the original order is a schedule */
		if(bestScore < 0 && m <= 1024) {
			/* everything adds a value: work towards the instruction that frees the most for the
			   fewest instructions still to run before it ("s += v3 * v7" once v3 and v7 are
			   there), and run the first of those that is ready */
			int t, bestT = -1, q, partT = -1;
			double bestRatio = 0.0, partRatio = 0.0;

			for(t = 0; t < m; t++) {
				const unsigned *at = anc + t * words;
				int cost = 0, pot = 0, ngt, gt[4], u;
				double part = 0.0;

				if(done[t])
					continue;
				for(k = 0; k < words; k++)
					cost += __builtin_popcount(at[k] & ~doneBits[k]);
				ngt = SegGroups(grp, t, gt);
				for(k = 0; k < ngt; k++) {
					int in2 = 0;

					if(later[gt[k]] || refs[gt[k]] <= 0)
						continue;
					/* every remaining reference of the group is t or comes before it */
					for(u = uOff[gt[k]]; u < uOff[gt[k] + 1]; u++) {
						q = uList[u];
						if(!done[q] && (q == t || (at[q / 32] >> (q % 32)) & 1))
							in2++;
					}
					if(in2 == refs[gt[k]])
						pot += gu[gt[k]];
					part += (double) gu[gt[k]] * in2 / refs[gt[k]];
				}
				/* less the value t starts: "MUL R1, c[0], R0" frees R0 for an R1 as large; not if
				   an instruction before it writes the group */
				if((FpSchedRule & FP_SCHED_NET) && dstG[t] >= 0) {
					g = dstG[t];
					for(u = uOff[g]; u < uOff[g + 1]; u++) {
						q = uList[u];
						if(!done[q] && q != t && (at[q / 32] >> (q % 32)) & 1 && dstG[q] == g)
							break;
					}
					if(!isLive[g] && u == uOff[g + 1] && (later[g] || refs[g] > 1))
						pot -= gu[g];
				}
				potOf[t] = pot;
				if(pot > 0 && (bestT < 0 || (double) pot / (cost + 1) > bestRatio)) {
					bestRatio = (double) pot / (cost + 1);
					bestT = t;
				}
				if(cost > 0 && part > 0.0 && (partT < 0 || part / (cost + 1) > partRatio)) {
					partRatio = part / (cost + 1);
					partT = t;
				}
			}
			/* nothing can be freed (or, with FP_SCHED_PARTIAL, only by far: the sum at the end of the
			   program) while "s += v3 * v7" would take v3 and v7 towards their last reads: work
			   towards the instruction that does that most for the fewest instructions */
			if(partT >= 0 && (bestT < 0 || ((FpSchedRule & FP_SCHED_PARTIAL) && partRatio > bestRatio)))
				bestT = partT;
			if(bestT >= 0) {
				/* of its ready predecessors, the one that adds the least; of those, one others wait
				   for before one only the target reads (a lone lookup last: its value then lives
				   the shortest), then the one leading to an instruction that frees the most on the
				   way; the first one on a tie */
				int bestAdd = 0, bestDesc = 0, bestWay = 0;

				best = -1;
				for(i = 0; i < m; i++) {
					int add = 0, desc = 0, way = 0;

					if(done[i] || preds[i] || !(i == bestT || (anc[bestT * words + i / 32] >> (i % 32)) & 1))
						continue;
					ng = SegGroups(grp, i, gs);
					for(k = 0; k < ng; k++) {
						if(!isLive[gs[k]])
							add += gu[gs[k]];
						if(refs[gs[k]] == 1 && !later[gs[k]])
							add -= gu[gs[k]];
					}
					/* the instructions still to run before the target that wait for i */
					for(k = 0; k < words; k++) {
						unsigned bits = anc[bestT * words + k] & ~doneBits[k];

						while(bits) {
							q = k * 32 + __builtin_ctz(bits);
							bits &= bits - 1;
							if((anc[q * words + i / 32] >> (i % 32)) & 1) {
								desc = 1;
								if(potOf[q] > way)
									way = potOf[q];
							}
						}
					}
					if(best < 0 || add < bestAdd || (add == bestAdd && (desc > bestDesc ||
																		(desc == bestDesc && way > bestWay)))) {
						bestAdd = add;
						bestDesc = desc;
						bestWay = way;
						best = i;
					}
				}
				if(best >= 0)
					bestScore = 0;
			}
		}
		if(bestScore < 0) {
			/* everything adds a value: the one that lets an instruction free the most next, or
			   else the one that comes first */
			int bestGain = 0, nlast = 0;

			/* (last: those that wait for one more) */
			for(i = 0; i < m; i++)
				if(!done[i] && preds[i] == 1)
					last[nlast++] = i;
			best = first;
			for(i = 0; i < m; i++) {
				int t, x, gain;

				if(done[i] || preds[i])
					continue;
				for(x = 0; x < nlast; x++) {
					int ngt, gt[4], q;

					t = last[x];
					if(!edge[i * m + t])
						continue;
					ngt = SegGroups(grp, t, gt);
					gain = 0;
					for(k = 0; k < ngt; k++) {
						if(refs[gt[k]] == 1 && !later[gt[k]])
							gain += GroupUnits(w, gt[k]);
						else if(refs[gt[k]] == 2 && !later[gt[k]]) {
							/* read by i and t only */
							ng = SegGroups(grp, i, gs);
							for(q = 0; q < ng && gs[q] != gt[k]; q++)
								;
							if(q < ng)
								gain += GroupUnits(w, gt[k]);
						}
					}
					if(gain > bestGain) {
						bestGain = gain;
						best = i;
					}
				}
			}
		}
	chosen:
		perm[j] = best;
		done[best] = 1;
		doneBits[best / 32] |= 1u << (best % 32);
		for(i = 0; i < m; i++)
			preds[i] -= edge[best * m + i];
		ng = SegGroups(grp, best, gs);
		for(k = 0; k < ng; k++) {
			if(!isLive[gs[k]]) {
				isLive[gs[k]] = 1;
				live += GroupUnits(w, gs[k]);
			}
		}
		if(live > peak)
			peak = live;
		area += live;
		for(k = 0; k < ng; k++) {
			if(--refs[gs[k]] == 0 && !later[gs[k]]) {
				isLive[gs[k]] = 0;
				live -= GroupUnits(w, gs[k]);
			}
		}
	}
	/* kept if its peak is lower, or as high but clearly less (a tenth) is live over the stretch:
	   the units only estimate the colouring, so a small gain may be none */
	if(j == m && (height || (FpSchedRule & FP_SCHED_UP) || peak < origPeak || (peak == origPeak && area * 10 <= origArea * 9))) {
		code = (RsxFpInsn *) malloc(m * sizeof(RsxFpInsn));
		lineSlot = (int *) malloc(m * sizeof(int));
		tmp = (int *) malloc(m * 5 * sizeof(int));
		lines = (char **) malloc(m * sizeof(char *));

		for(i = 0; i < m; i++) {
			code[i] = G.fucode[a + perm[i]];
			lineSlot[i] = G.fline[a];		/* contiguous: slot a + i */
			lines[i] = G.lines[G.fline[a + perm[i]]];
			tmp[i * 5] = dstWeb[a + perm[i]];
			tmp[i * 5 + 1] = srcWeb[(a + perm[i]) * 3];
			tmp[i * 5 + 2] = srcWeb[(a + perm[i]) * 3 + 1];
			tmp[i * 5 + 3] = srcWeb[(a + perm[i]) * 3 + 2];
			tmp[i * 5 + 4] = killAt[a + perm[i]];
		}
		for(i = 0; i < m; i++) {
			G.fucode[a + i] = code[i];
			G.lines[lineSlot[i] + i] = lines[i];
			dstWeb[a + i] = tmp[i * 5];
			srcWeb[(a + i) * 3] = tmp[i * 5 + 1];
			srcWeb[(a + i) * 3 + 1] = tmp[i * 5 + 2];
			srcWeb[(a + i) * 3 + 2] = tmp[i * 5 + 3];
			killAt[a + i] = tmp[i * 5 + 4];
		}
		free(code);
		free(lineSlot);
		free(tmp);
		free(lines);
	}
	free(edge); free(anc); free(preds); free(done); free(perm); free(refs); free(later); free(isLive);
	free(height);
	free(ev);
	free(evHead);
	free(evComp);
	free(grp);
	free(gu); free(uOff); free(uList); free(dstG); free(potOf); free(last); free(doneBits);
}

static void ScheduleFp(FpWeb *w, int nw, int *dstWeb, int *srcWeb, int *killAt)
{
	char *boundary = (char *) calloc(G.nfucode + 1, 1);
	int i, a;

	for(i = 0; i < G.nfucode; i++) {
		RsxFpInsn *in = &G.fucode[i];

		if(in->flow || G.fline[i] < 0) {
			boundary[i] = 1;
			boundary[i + 1] = 1;
			if(in->flow) {
				if(in->elseTarget >= 0 && in->elseTarget <= G.nfucode)
					boundary[in->elseTarget] = 1;
				if(in->endTarget >= 0 && in->endTarget <= G.nfucode)
					boundary[in->endTarget] = 1;
			}
		}
	}
	for(a = 0; a < G.nfucode; a = i) {
		if(G.fucode[a].flow || G.fline[a] < 0) {
			i = a + 1;
			continue;
		}
		for(i = a + 1; i < G.nfucode && !boundary[i]; i++)
			;
		ScheduleSegment(w, nw, dstWeb, srcWeb, killAt, a, i);
	}
	free(boundary);
}

/* ColourGroups: a value tries first the registers of the values an instruction reads beside it.
   An instruction reading three registers takes a second read slot in its pass; with a value in
   a free part of another's register it reads two ("MADR R4.zw, -R3.xyxy, R3.zwzw, R4.xyxy", the
   direction written over the step sizes read up to then, as the reference compiler has FXAA's
   lookup coordinates) */
static int FpCoRead;
static int FpCoWindow;		/* FpCoRead: also the registers instructions this near its readers read */
static int FpCoHalves;		/* FpCoRead: values moved to other elements in H halves too */

static int FpMovesElement(const RsxFpInsn *in, int c, int e);
static void FpSetLineSwz(int i, int k);
static void FpSetLineDst(int i);

/* FpCoRead: can every write of group g put its elements where perm says (element c to perm[c]),
   its sources following (a per-element operation, a dot product or a scalar one), the readers'
   swizzles then following the value? Not an output's group, nor written with a condition, nor
   updating the condition register. */
static int FpGroupMovesTo(FpWeb *w, int g, const int *dstWeb, const int *perm)
{
	int i, c, any = 0;

	if((G.reserved >> w[g].reg) & 1 || w[g].pref >= 0)
		return 0;
	for(i = 0; i < G.nfucode; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(dstWeb[i] < 0 || WebFind(w, dstWeb[i]) != g || in->flow)
			continue;
		if(in->ccUpdate || in->cond != RSX_FP_COND_TR || in->halfOut || G.fline[i] < 0)
			return 0;
		switch(in->op) {
		case RSX_FP_MOV: case RSX_FP_MUL: case RSX_FP_ADD: case RSX_FP_MAD: case RSX_FP_MIN: case RSX_FP_MAX:
		case RSX_FP_SLT: case RSX_FP_SGE: case RSX_FP_SLE: case RSX_FP_SGT: case RSX_FP_SNE: case RSX_FP_SEQ:
		case RSX_FP_FRC: case RSX_FP_FLR: case RSX_FP_LRP: case RSX_FP_DIV: case RSX_FP_DIVSQ:
		case RSX_FP_DP2: case RSX_FP_DP3: case RSX_FP_DP4: case RSX_FP_DP2A:
		case RSX_FP_RCP: case RSX_FP_RSQ: case RSX_FP_EX2: case RSX_FP_LG2: case RSX_FP_SIN: case RSX_FP_COS:
			break;
		default:
			return 0;
		}
		for(c = 0; c < 4; c++)
			if(((in->mask >> c) & 1) && !FpMovesElement(in, c, perm[c]))
				return 0;
		any = 1;
	}
	return any;
}

static int BitCount(int m)
{
	int c = 0;

	for(; m; m &= m - 1)
		c++;
	return c;
}

/* Do groups a and b live at once (one's last read the instruction whose write starts the other's
   life does not count)? */
static int FpGroupsMeet(const FpWeb *a, const FpWeb *b)
{
	return a->end >= b->start && b->end >= a->start && !(a->end == b->start && b->startDef) &&
		   !(b->end == a->start && a->startDef);
}

/* FpElementLives (the FpCoRead round): lifetimes per element, an element counting as read only
   where an instruction's result needs it (a source's other swizzle positions name it in vain). */
static int FpElementLives;

/* The element of group a (its elements' map perm, as R or H half hsel) in 16-bit unit u. */
static int FpElementAt(const FpWeb *a, const int *perm, int hsel, int u)
{
	int t = hsel < 0 ? u >> 1 : u & 3, c;

	for(c = 0; c < 4; c++)
		if(((a->comps >> c) & 1) && perm[c] == t)
			return c;
	return -1;
}

/* Do group o (coloured) and group g, in units gunits as R or H half ghsel, elements where gperm
   says, live at once in a unit they share? */
static int FpGroupsClash(const FpWeb *o, const FpWeb *g, int gunits, int ghsel, const int *gperm)
{
	int u, a, b;

	if(!(o->units & gunits))
		return 0;
	if(!FpElementLives || !FpGroupsMeet(o, g))
		return FpGroupsMeet(o, g);
	for(u = 0; u < 16; u++) {
		if(!(((o->units & gunits) >> u) & 1))
			continue;
		a = FpElementAt(o, o->perm, o->hsel, u);
		b = FpElementAt(g, gperm, ghsel, u);
		if(a < 0 || b < 0)
			return 1;
		if(o->es[a] > o->ee[a] || g->es[b] > g->ee[b])
			continue;		/* an element nothing reads or writes */
		if(o->ee[a] >= g->es[b] && g->ee[b] >= o->es[a] && !(o->ee[a] == g->es[b] && g->edef[b]) &&
		   !(g->ee[b] == o->es[a] && o->edef[a]))
			return 1;
	}
	return 0;
}

/* The ways to put the elements comps, each one of its own, into those of a register: to[e] where the e-th
   goes. Each to itself first. */
typedef struct FpMap { unsigned char used, moved, to[4]; } FpMap;

static const FpMap *FpElementMaps(int comps, int *n)
{
	static FpMap map[16][24];
	static unsigned char count[16];
	int cs[4], nc = 0, c, e, m;

	for(c = 0; c < 4; c++)
		if((comps >> c) & 1)
			cs[nc++] = c;
	for(m = 0; !count[comps] || m; m++) {
		FpMap *x = &map[comps][count[comps]];

		if(m >> (2 * nc))
			break;
		x->used = x->moved = 0;
		for(e = 0; e < nc; e++) {
			int to = (cs[e] + ((m >> (2 * e)) & 3)) & 3;

			if((x->used >> to) & 1)
				break;
			x->to[e] = (unsigned char) to;
			x->used |= 1 << to;
			x->moved |= to != cs[e];
		}
		if(e == nc)
			count[comps]++;
	}
	*n = count[comps];
	return map[comps];
}

/* FpCoRead: group g in R register rr, among the first ncol groups of order coloured, and away from
   the units avoid of group other (-1: none): its elements where they are, else (its writes able to
   compute elsewhere, FpGroupMovesTo) in other free ones. Returns whether it fits; *perm, *units:
   where. */
static int FpPlaceR(FpWeb *w, const int *order, int ncol, int g, int rr, const int *dstWeb, int other,
					int *perm, int *units)
{
	int m, e, c, j, nmaps;
	const FpMap *map = FpElementMaps(w[g].comps, &nmaps);

	for(m = 0; m < nmaps; m++) {
		int moved = map[m].moved;

		for(c = 0, e = 0; c < 4; c++)
			perm[c] = (w[g].comps >> c) & 1 ? map[m].to[e++] : c;
		*units = WebUnits(map[m].used, -1);
		if(other >= 0 && FpGroupsClash(&w[other], &w[g], *units, -1, perm))
			continue;
		for(j = 0; j < ncol; j++) {
			const FpWeb *o = &w[order[j]];

			if(o->color == rr && FpGroupsClash(o, &w[g], *units, -1, perm))
				break;
		}
		if(j < ncol || (moved && !FpGroupMovesTo(w, g, dstWeb, perm)))
			continue;
		return 1;
	}
	return 0;
}

#define TIGHT_REGS 8		/* more registers than this are too many: they are worth work to avoid */
static int FpNoTight, FpTightUsed;	/* not to be used; it was, instead of so many registers */
static int FpTight;			/* ColourGroupsOnce: into as few registers as it can */

static int *FpTightLive, FpTightLives, FpTightSeen;	/* the groups coloured that may still be in the way, of the first Seen */

/* FpTight: the register below nreg group g (the first ncol of order coloured) goes to: the one
   with the most units taken when g starts, so that whole registers stay free for vectors; where
   g's elements are, else in others (FpGroupMovesTo). -1: none has room. *half, *units, perm:
   where in it. */
static int FpTightPlace(FpWeb *w, const int *order, int ncol, int g, int nreg, const int *dstWeb,
						int *half, int *units, int *perm)
{
	/* of each register: the units taken while g lives, and those each element of g cannot use */
	static unsigned char taken[RSX_FP_WORK_TEMPS], blocked[RSX_FP_WORK_TEMPS][4];
	const FpWeb *v = &w[g];
	int cs[4], nc = 0, a, c, e, m, h, j, rr, best = -1, bestFull = -1, u;
	signed char movable[24];
	int nmaps;
	const FpMap *map = FpElementMaps(w[g].comps, &nmaps);

	for(c = 0; c < 4; c++)
		if((v->comps >> c) & 1)
			cs[nc++] = c;
	memset(movable, -1, sizeof(movable));
	memset(taken, 0, nreg);
	memset(blocked, 0, nreg * sizeof(blocked[0]));
	/* the groups come in the order they start: one that ended before g starts is no more in the way */
	for(; FpTightSeen < ncol; FpTightSeen++)
		FpTightLive[FpTightLives++] = order[FpTightSeen];
	for(j = 0, m = 0; j < FpTightLives; j++) {
		const FpWeb *o = &w[FpTightLive[j]];

		if(o->end < v->start)
			continue;
		FpTightLive[m++] = FpTightLive[j];
		if(o->color >= nreg || !FpGroupsMeet(o, v))
			continue;
		taken[o->color] |= o->units;
		for(a = 0, u = o->units; a < 5 && u; a++) {
			/* its elements, each with the units it is in, last those of none of them */
			int in = u;

			if(a < 4) {
				if(!((o->comps >> a) & 1))
					continue;
				in &= o->hsel < 0 ? 3 << (2 * o->perm[a]) : 0x11 << o->perm[a];
				if(o->es[a] > o->ee[a]) {		/* (as FpGroupsClash has it) */
					u &= ~in;
					continue;
				}
			}
			u &= ~in;
			for(e = 0; e < nc; e++) {
				c = cs[e];
				if(a < 4 && (v->es[c] > v->ee[c] || o->ee[a] < v->es[c] || v->ee[c] < o->es[a] ||
							 (o->ee[a] == v->es[c] && v->edef[c]) || (v->ee[c] == o->es[a] && o->edef[a])))
					continue;
				blocked[o->color][e] |= in;
			}
		}
	}
	FpTightLives = m;
	for(rr = 0; rr < nreg; rr++) {
		int full = BitCount(taken[rr]);

		if(((G.reserved >> rr) & 1) || full <= bestFull)
			continue;
		for(h = v->hBad && !(FpTight > 1 && v->exact) ? -1 : 1; h >= -1; h--) {
			int can[4];				/* the elements of the register each of g's could be */

			if(h >= 0 && 2 * rr + h >= RSX_FP_MAX_HALF_TEMPS)
				continue;
			for(e = 0; e < nc; e++) {
				int no = blocked[rr][e];

				if(h < 0) {				/* (an element is two units) */
					no = (no | no >> 1) & 0x55;
					no = (no | no >> 1) & 0x33;
					no |= no >> 2;
				} else
					no >>= 4 * h;
				can[e] = ~no & 15;
				if(!can[e])
					break;
			}
			if(e < nc)
				continue;
			for(m = 0; m < nmaps; m++) {
				int pm[4], moved = map[m].moved;

				for(e = 0; e < nc && ((can[e] >> map[m].to[e]) & 1); e++)
					;
				if(e < nc)
					continue;
				for(c = 0, e = 0; c < 4; c++)
					pm[c] = (v->comps >> c) & 1 ? map[m].to[e++] : c;
				if(moved && movable[m] < 0)
					movable[m] = FpGroupMovesTo(w, g, dstWeb, pm);
				if(moved && !movable[m])
					continue;
				best = rr;
				bestFull = full;
				*half = h;
				*units = WebUnits(map[m].used, h);
				memcpy(perm, pm, sizeof(pm));
				break;
			}
			if(best == rr)
				break;
		}
	}
	return best;
}

static int ColourLimit = RSX_FP_MAX_TEMPS;	/* the registers ColourGroupsOnce may take */

/* Fragment programs: lifetimes of the groups in the code's current order, then a register (or
   half register) for each. Returns the registers used, or -1 if they do not fit. */
static int ColourGroupsOnce(FpWeb *w, int nw, const int *dstWeb, const int *srcWeb, const int *killAt, int *order)
{
	const int nreg = ColourLimit;
	RsxFpInsn *in;
	int n = G.nfucode, i, j, k, c, r, a, b, changed, g, ng, maxTemp, x0;

	FpTightLives = FpTightSeen = 0;
	/* lifetimes, in the scheduled order: a group starting with an unconditional write that does
	   not also read it may share a register with one whose last read is that instruction */
	for(i = 0; i < nw; i++) {
		w[i].start = n + 1;
		w[i].end = -1;
		w[i].startDef = 0;
		for(c = 0; c < 4; c++) {
			w[i].es[c] = n + 1;
			w[i].ee[c] = -1;
			w[i].edef[c] = 0;
		}
	}
	for(i = 0; i < n; i++) {
		in = &G.fucode[i];
		if(in->flow)
			continue;
		for(k = 0; k < in->nsrc; k++) {
			int pos;

			if(srcWeb[i * 3 + k] < 0)
				continue;
			g = WebFind(w, srcWeb[i * 3 + k]);
			if(i < w[g].start) {
				w[g].start = i;
				w[g].startDef = 0;
			}
			if(i > w[g].end)
				w[g].end = i;
			pos = in->src[k].half ? 15 : RsxFpReadPositions(in->op, k, in->op == RSX_FP_KIL ? 15 : in->mask);
			for(a = 0; a < 4; a++) {
				if(!((pos >> a) & 1))
					continue;
				c = in->src[k].swz[a];
				if(i < w[g].es[c]) {
					w[g].es[c] = i;
					w[g].edef[c] = 0;
				}
				if(i > w[g].ee[c])
					w[g].ee[c] = i;
			}
		}
		if(dstWeb[i] >= 0) {
			g = WebFind(w, dstWeb[i]);
			if(i < w[g].start) {
				w[g].start = i;
				w[g].startDef = killAt[i];
			}
			if(i > w[g].end)
				w[g].end = i;
			for(c = 0; c < 4; c++) {
				if(!((in->mask >> c) & 1))
					continue;
				if(i < w[g].es[c]) {
					w[g].es[c] = i;
					w[g].edef[c] = killAt[i];
				}
				if(i > w[g].ee[c])
					w[g].ee[c] = i;
			}
		}
	}
	for(i = 0; i < nw; i++) {
		if(WebFind(w, i) != i || !((G.reserved >> w[i].reg) & 1))
			continue;
		if(w[i].start > n || FpOutputsWhole) {
			w[i].start = 0;		/* (FpOutputsWhole: no temps in it before its first write) */
			w[i].startDef = 0;
		}
		w[i].end = n;		/* an output lives to the end */
	}
	/* an output's elements live as it does */
	for(i = 0; i < nw; i++) {
		if(WebFind(w, i) != i || !((G.reserved >> w[i].reg) & 1))
			continue;
		for(c = 0; c < 4; c++) {
			w[i].es[c] = w[i].start;
			w[i].ee[c] = w[i].end;
			w[i].edef[c] = w[i].startDef;
		}
	}
	/* a loop's next round: what is there before it stays to its end; not what each round
	   writes anew (FpOldValueDead) and reads last */
	for(i = 0; i < nw; i++)
		if(!w[i].fresh)
			w[WebFind(w, i)].fresh = 0;
	do {
		changed = 0;
		for(i = 0; i < n; i++) {
			in = &G.fucode[i];
			if(!in->flow || (in->op != RSX_FP_LOOP && in->op != RSX_FP_REP))
				continue;
			a = i;
			b = in->endTarget;
			for(j = 0; j < nw; j++) {
				if(WebFind(w, j) != j || w[j].end < a || w[j].start > b)
					continue;
				if(w[j].fresh && w[j].start > a && w[j].end < b)
					continue;
				if(w[j].start > a) {
					w[j].start = a;
					w[j].startDef = 0;
					changed = 1;
				}
				if(w[j].end < b) {
					w[j].end = b;
					changed = 1;
				}
				for(c = 0; c < 4; c++) {		/* (every element the loop's: simpler) */
					w[j].es[c] = w[j].start;
					w[j].ee[c] = w[j].end;
					w[j].edef[c] = w[j].startDef;
				}
			}
		}
	} while(changed);
	/* colour the groups in order of their start */
	ng = 0;
	for(i = 0; i < nw; i++) {
		if(WebFind(w, i) == i)
			order[ng++] = i;
	}
	for(i = 1; i < ng; i++) {
		g = order[i];
		for(j = i; j > 0 && w[order[j - 1]].start > w[g].start; j--)
			order[j] = order[j - 1];
		order[j] = g;
	}
	/* output groups first, in their registers; then the groups copied unchanged into an output
	   ("MOV o[COLR], R1"), which try that register first: the copy then goes */
	maxTemp = 0;
	for(i = 0, k = 0; i < ng; i++) {
		g = order[i];
		if(!((G.reserved >> w[g].reg) & 1))
			continue;
		memmove(order + k + 1, order + k, (i - k) * sizeof(int));
		order[k++] = g;
		w[g].color = w[g].reg;
		w[g].hsel = -1;
		w[g].units = 0xff;
		if(w[g].reg + 1 > maxTemp)
			maxTemp = w[g].reg + 1;
	}
	for(i = 0; i < n; i++) {
		in = &G.fucode[i];
		if(in->flow || in->op != RSX_FP_MOV || in->dst == RSX_FP_NO_DST || !((G.reserved >> in->dst) & 1) ||
		   in->cond != RSX_FP_COND_TR || in->sat || in->scale || in->bx2 || in->ccUpdate ||
		   in->src[0].type != RSX_FP_SRC_TEMP || in->src[0].neg || in->src[0].abs || srcWeb[i * 3] < 0)
			continue;
		g = WebFind(w, srcWeb[i * 3]);
		if((G.reserved >> w[g].reg) & 1)
			continue;		/* a MOVH's rounding may go: the output is then only more exact */
		for(c = 0; c < 4 && (!(in->mask & (1 << c)) || in->src[0].swz[c] == c); c++)
			;
		if(c == 4 && !(w[g].comps & ~in->mask))
			w[g].pref = in->dst;
	}
	for(i = k, j = k; i < ng; i++) {
		g = order[i];
		if(w[g].pref < 0)
			continue;
		memmove(order + j + 1, order + j, (i - j) * sizeof(int));
		order[j++] = g;
	}
	for(i = 0; i < nw; i++) {
		w[i].coloured = 0;
		w[i].permuted = 0;
		for(c = 0; c < 4; c++)
			w[i].perm[c] = c;
	}
	for(i = 0; i < k; i++)
		w[order[i]].coloured = 1;
	/* FpCoRead: partners, two of the three values an instruction reads that fit in one register
	   together; the first coloured takes a register the other fits in too, and both go there */
	for(i = 0; i < nw; i++)
		w[i].partner = -1;
	if(FpCoRead && G.fp) {
		for(x0 = 0; x0 < n; x0++) {
			int s[3], p, q;

			if(G.fucode[x0].flow)
				continue;
			for(p = 0; p < 3; p++) {
				s[p] = srcWeb[x0 * 3 + p] >= 0 ? WebFind(w, srcWeb[x0 * 3 + p]) : -1;
				if(s[p] < 0 || ((G.reserved >> w[s[p]].reg) & 1))
					break;
			}
			if(p < 3 || s[0] == s[1] || s[0] == s[2] || s[1] == s[2])
				continue;
			for(p = 0; p < 3; p++)
				for(q = p + 1; q < 3; q++)
					if(w[s[p]].partner < 0 && w[s[q]].partner < 0 &&
					   BitCount(w[s[p]].comps) + BitCount(w[s[q]].comps) <= 4) {
						w[s[p]].partner = s[q];
						w[s[q]].partner = s[p];
					}
		}
	}
	for(i = k; i < ng; i++) {
		static const int tryR[] = { -1, 2 }, tryH[] = { 0, 1, -1, 2 };
		const int *try = w[g = order[i]].hBad ? tryR : tryH;
		int h = -1, t, units = 0, co[8], nco = 0, x, y;

		if(w[g].coloured)
			continue;		/* placed with its partner */
		if(FpTight && w[g].pref < 0 && (r = FpTightPlace(w, order, i, g, maxTemp, dstWeb, &h, &units, w[g].perm)) >= 0) {
			w[g].color = r;
			w[g].hsel = h;
			w[g].units = units;
			w[g].coloured = 1;
			for(c = 0; c < 4; c++)
				w[g].permuted |= w[g].perm[c] != c;
			continue;
		}
		if(FpCoRead && G.fp && w[g].partner >= 0 && !w[w[g].partner].coloured) {
			int p = w[g].partner, pg[4], pp[4], ug, up, rr;

			for(rr = 0; rr < nreg; rr++) {
				if((G.reserved >> rr) & 1)
					continue;
				if(!FpPlaceR(w, order, i, g, rr, dstWeb, -1, pg, &ug))
					continue;
				w[g].units = ug;		/* (for the partner's test) */
				w[g].hsel = -1;
				memcpy(w[g].perm, pg, sizeof(pg));
				if(FpPlaceR(w, order, i, p, rr, dstWeb, g, pp, &up))
					break;
				for(c = 0; c < 4; c++)
					w[g].perm[c] = c;
			}
			if(rr < nreg) {
				for(j = i + 1; order[j] != p; j++)
					;
				memmove(order + i + 2, order + i + 1, (j - i - 1) * sizeof(int));
				order[i + 1] = p;
				w[g].color = w[p].color = rr;
				w[g].hsel = w[p].hsel = -1;
				w[g].units = ug;
				w[p].units = up;
				memcpy(w[g].perm, pg, sizeof(pg));
				memcpy(w[p].perm, pp, sizeof(pp));
				for(c = 0; c < 4; c++) {
					w[g].permuted |= pg[c] != c;
					w[p].permuted |= pp[c] != c;
				}
				w[g].coloured = w[p].coloured = 1;
				if(rr + 1 > maxTemp)
					maxTemp = rr + 1;
				i++;		/* the partner is placed */
				continue;
			}
		}

		/* FpCoRead: first the registers of values an instruction reads beside this one (the
		   output registers hold nothing else) */
		for(x = 0; FpCoRead && x < n && nco < 8; x++) {
			if(G.fucode[x].flow)
				continue;
			for(y = 0; y < 3 && (srcWeb[x * 3 + y] < 0 || WebFind(w, srcWeb[x * 3 + y]) != g); y++)
				;
			if(y == 3)
				continue;
			for(y = 0; y < 3 && nco < 8; y++) {
				int o = srcWeb[x * 3 + y] >= 0 ? WebFind(w, srcWeb[x * 3 + y]) : -1, z;

				if(o < 0 || o == g || !w[o].coloured || ((G.reserved >> w[o].color) & 1))
					continue;
				for(z = 0; z < nco && co[z] != w[o].color; z++)
					;
				if(z == nco)
					co[nco++] = w[o].color;
			}
		}
		/* then those of values the instructions next to its readers read (FpCoWindow): those
		   share its readers' passes, and the read budget of SCB and the SCT after it */
		for(x = 0; FpCoRead && FpCoWindow && x < n && nco < 8; x++) {
			int x2;

			if(G.fucode[x].flow)
				continue;
			for(y = 0; y < 3 && (srcWeb[x * 3 + y] < 0 || WebFind(w, srcWeb[x * 3 + y]) != g); y++)
				;
			if(y == 3)
				continue;
			for(x2 = x - FpCoWindow; x2 <= x + FpCoWindow && nco < 8; x2++) {
				if(x2 < 0 || x2 >= n || x2 == x || G.fucode[x2].flow)
					continue;
				for(y = 0; y < 3 && nco < 8; y++) {
					int o = srcWeb[x2 * 3 + y] >= 0 ? WebFind(w, srcWeb[x2 * 3 + y]) : -1, z;

					if(o < 0 || o == g || !w[o].coloured || ((G.reserved >> w[o].color) & 1))
						continue;
					for(z = 0; z < nco && co[z] != w[o].color; z++)
						;
					if(z == nco)
						co[nco++] = w[o].color;
				}
			}
		}
		for(r = -1 - nco; r < nreg; r++) {
			int rr = r < -1 ? co[-2 - r] : r < 0 ? w[g].pref : r;

			if(r == -1 && w[g].pref < 0)
				continue;

			for(t = 0; (h = try[t]) != 2; t++) {
				if(h >= 0 && (r < 0 || 2 * rr + h >= RSX_FP_MAX_HALF_TEMPS))
					continue;		/* the output register is an R register */
				units = WebUnits(w[g].comps, h);
				for(j = 0; j < i; j++) {
					FpWeb *o = &w[order[j]];

					/* overlapping lifetimes, unless one's last read is the instruction whose
					   write starts the other */
					if(o->color == rr && FpGroupsClash(o, &w[g], units, h, w[g].perm))
						break;
				}
				if(j == i)
					break;
			}
			if(h < 2) {
				r = rr;
				break;
			}
			/* a register read beside it, the value not fitting where its elements are: in
			   other free elements of it, where its writes can compute there */
			if(r < -1 && G.fp && !w[g].hBad) {
				int perm[4], m, e, cs[4], nc = 0, used, pc;

				for(c = 0; c < 4; c++)
					if((w[g].comps >> c) & 1)
						cs[nc++] = c;
				for(m = 0; m < 256 * 3 && h == 2; m++) {
					int hh = m / 256 - 1;		/* R, then each H half (FpCoHalves) */

					if((m & 255) >> (2 * nc)) {
						m |= 255;
						continue;
					}
					if(hh >= 0 && (!FpCoHalves || 2 * rr + hh >= RSX_FP_MAX_HALF_TEMPS))
						continue;
					for(c = 0; c < 4; c++)
						perm[c] = c;
					for(e = 0, used = 0, pc = 0; e < nc; e++) {
						perm[cs[e]] = ((m & 255) >> (2 * e)) & 3;
						if((used >> perm[cs[e]]) & 1)
							break;
						used |= 1 << perm[cs[e]];
						pc |= perm[cs[e]] != cs[e];
					}
					if(e < nc || !pc)
						continue;
					units = WebUnits(used, hh);
					for(j = 0; j < i; j++) {
						FpWeb *o = &w[order[j]];

						if(o->color == rr && FpGroupsClash(o, &w[g], units, hh, perm))
							break;
					}
					if(j < i || !FpGroupMovesTo(w, g, dstWeb, perm))
						continue;
					h = hh;
					memcpy(w[g].perm, perm, sizeof(perm));
					w[g].permuted = 1;
				}
				if(h < 2) {
					r = rr;
					break;
				}
			}
		}
		if(r == nreg)
			return -1;			/* too many values live at once */
		w[g].color = r;
		w[g].hsel = h;
		w[g].units = units;
		w[g].coloured = 1;
		if(r + 1 > maxTemp)
			maxTemp = r + 1;
	}
	return maxTemp;
}

/* ColourGroupsOnce, and where a fragment program takes many registers, which slow it, again as
   tight as it goes (FpTight): kept if that takes fewer. */
static int ColourGroups(FpWeb *w, int nw, const int *dstWeb, const int *srcWeb, const int *killAt, int *order)
{
	int regs = ColourGroupsOnce(w, nw, dstWeb, srcWeb, killAt, order), best = 0, i, k, t, lives = FpElementLives, last = 0;

	if(!G.fp || (regs >= 0 && (regs <= TIGHT_REGS || FpNoTight)))
		return regs;
	i = regs;
	FpTightLive = (int *) malloc((nw + 1) * sizeof(int));
	/* 1: tight, 2: also values fp16 holds exactly in H registers; that may cost passes: for a
	   single register less only in a program that takes many */
	FpElementLives = 1;
	for(k = 1; k <= 2 && (regs < 0 || regs > TIGHT_REGS); k++) {
		FpTight = k;
		last = k;
		t = ColourGroupsOnce(w, nw, dstWeb, srcWeb, killAt, order);
		if(t >= 0 && (regs < 0 || t < regs - (k == 2 && regs <= 12))) {
			regs = t;
			best = k;
		}
	}
	if(best && i > 0 && (!FpTightUsed || i < FpTightUsed))
		FpTightUsed = i;
	FpTight = best;
	FpElementLives = best ? 1 : lives;
	if(best != last)				/* (the last one tried is in place) */
		regs = ColourGroupsOnce(w, nw, dstWeb, srcWeb, killAt, order);
	FpTight = 0;
	FpElementLives = lives;
	free(FpTightLive);
	return regs;
}

/* A plain copy of a temp: it holds what its source holds (a value fp16 represents exactly, where
   the source does). */
static int FpTempCopy(const RsxFpInsn *in)
{
	return G.fp && !in->flow && in->op == RSX_FP_MOV && in->nsrc == 1 && in->src[0].type == RSX_FP_SRC_TEMP &&
		   !in->src[0].half && !in->scale && !in->bx2;
}

/* Fragment programs: does another path join the code before instruction t (an else branch's start,
   or where an if, else or loop ends: a loop's body runs again from its start, and a BRK lands
   there)? A straight run of instructions ends there as at a flow instruction. */
static int FpJoins(int t)
{
	int i;

	for(i = 0; G.hasFlow && i < G.nfucode; i++)
		if(G.fucode[i].flow && (G.fucode[i].endTarget == t || G.fucode[i].elseTarget == t))
			return 1;
	return 0;
}

/* Does group g hold a value ShareInFlowFp keeps for copies of it? */
static int FpKeptGroup(FpWeb *w, const int *dstWeb, int g)
{
	int i;

	for(i = 0; i < G.nfucode; i++)
		if(G.fucode[i].kept && dstWeb[i] >= 0 && WebFind(w, dstWeb[i]) == g)
			return 1;
	return 0;
}

/* The groups copies (FpTempCopy) write need an R register where their sources do, through chains of
   copies. A copy whose source no write reaches keeps one. The other way round only for values
   ShareInFlowFp keeps: written where the copies are, "float x = dot(half4, half4)" is not cut to half. */
static void CopyPrecision(FpWeb *w, const int *dstWeb, const int *srcWeb)
{
	int i, changed;

	do {
		changed = 0;
		for(i = 0; i < G.nfucode; i++) {
			int d, sg;

			if(dstWeb[i] < 0 || !FpTempCopy(&G.fucode[i]) || G.fucode[i].prec)
				continue;
			d = WebFind(w, dstWeb[i]);
			sg = srcWeb[i * 3] >= 0 ? WebFind(w, srcWeb[i * 3]) : -1;
			if(!w[d].hBad && (sg < 0 || w[sg].hBad)) {
				w[d].hBad = 1;
				changed = 1;
			} else if(w[d].hBad && sg >= 0 && !w[sg].hBad && FpKeptGroup(w, dstWeb, sg)) {
				w[sg].hBad = 1;
				changed = 1;
			}
		}
	} while(changed);
}

static int IsFpLookup(int op);

/* What is known of the constant source k of an instruction in the elements it reads: 2: each 0 or
   1, 1: each a value fp16 holds exactly, 0: neither. */
static int FpConstExact(const RsxFpInsn *in, int k)
{
	int c, pos = RsxFpReadPositions(in->op, k, in->mask), known = 2;
	union { float f; unsigned u; } v;

	if(in->constParam >= 0)
		return 0;
	for(c = 0; c < 4; c++) {
		if(!((pos >> c) & 1))
			continue;
		v.f = in->constVal[in->src[k].swz[c]];
		if(v.f == 0.0f || (v.f == 1.0f && !in->src[k].neg))
			continue;
		if((v.u & 0x1fff) || !(fabsf(v.f) >= 6.103515625e-05f && fabsf(v.f) <= 65504.0f))
			return 0;
		known = 1;
	}
	return known;
}

/* The groups whose every value fp16 holds exactly (exact): conditions (0 or 1), their products,
   the larger or smaller of two, copies of these and of such constants. In an H register they take
   half the room, whatever precision writes and reads them. */
static void FpExactGroups(FpWeb *w, int nw, const int *dstWeb, const int *srcWeb)
{
	unsigned char *known = (unsigned char *) malloc(nw + 1), *def = (unsigned char *) calloc(nw + 1, 1);
	int i, k, g, v, x, changed;

	memset(known, 2, nw + 1);
	do {
		changed = 0;
		for(i = 0; i < G.nfucode; i++) {
			const RsxFpInsn *in = &G.fucode[i];

			if(in->flow || dstWeb[i] < 0)
				continue;
			g = WebFind(w, dstWeb[i]);
			def[g] = 1;
			switch(in->op) {
			case RSX_FP_SLT: case RSX_FP_SGE: case RSX_FP_SLE: case RSX_FP_SGT: case RSX_FP_SNE: case RSX_FP_SEQ:
				v = 2;
				break;
			case RSX_FP_MOV: case RSX_FP_MUL: case RSX_FP_MIN: case RSX_FP_MAX:
				for(k = 0, v = 2; k < in->nsrc; k++) {
					x = in->src[k].type == RSX_FP_SRC_CONST ? FpConstExact(in, k) :
						in->src[k].type == RSX_FP_SRC_TEMP && srcWeb[i * 3 + k] >= 0 ? known[WebFind(w, srcWeb[i * 3 + k])] : 0;
					if(x == 2 && in->src[k].neg)
						x = 1;
					v = x < v ? x : v;
				}
				if(in->op == RSX_FP_MUL && v < 2)
					v = 0;
				break;
			default:
				v = 0;
			}
			if(in->scale || in->bx2 || in->halfOut)
				v = 0;
			if(v < known[g]) {
				known[g] = v;
				changed = 1;
			}
		}
	} while(changed);
	for(i = 0; i < nw; i++)
		if((G.reserved >> w[i].reg) & 1)
			known[WebFind(w, i)] = 0;
	for(i = 0; i < nw; i++)
		w[i].exact = WebFind(w, i) == i && def[i] && known[i] > 0;
	free(known);
	free(def);
}

/* 1: a pack instruction, -1: an unpack one, 0: neither. */
static int FpPackOp(int op)
{
	switch(op) {
	case RSX_FP_PK4: case RSX_FP_PK2: case RSX_FP_PKB: case RSX_FP_PKG: case RSX_FP_PK16:
		return 1;
	case RSX_FP_UP4: case RSX_FP_UP2: case RSX_FP_UPB: case RSX_FP_UPG: case RSX_FP_UP16:
		return -1;
	}
	return 0;
}

/* A group only H precision arithmetic reads (no lookup, KIL or X precision instruction) may be
   H whatever precision writes it: rounded to fp16 where it is stored, it reads as those
   instructions round it anyway ("DVSQR H2.xyz" read by ADDH and DP3H, as the reference
   compiler). Not where a write sets the condition register (that tests the value before
   rounding), nor in an output register, nor for a packed value (its bits are not a number). */
static int FpHalfReadsMoved;		/* HalfReadValues: any value it let be H */

static void HalfReadValues(FpWeb *w, int nw, int n, const int *dstWeb, const int *srcWeb)
{
	unsigned char *ok = (unsigned char *) malloc(nw ? nw : 1), *read = (unsigned char *) calloc(nw ? nw : 1, 1);
	int i, k, g;

	memset(ok, 1, nw ? nw : 1);
	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(in->flow)
			continue;
		for(k = 0; k < 3; k++) {
			if(srcWeb[i * 3 + k] < 0)
				continue;
			g = WebFind(w, srcWeb[i * 3 + k]);
			read[g] = 1;
			if(in->prec != 1 || IsFpLookup(in->op) || in->op == RSX_FP_KIL || FpPackOp(in->op) < 0)
				ok[g] = 0;
		}
		if(dstWeb[i] >= 0 && (in->ccUpdate || FpPackOp(in->op) > 0))
			ok[WebFind(w, dstWeb[i])] = 0;
	}
	for(i = 0; i < nw; i++) {
		g = WebFind(w, i);
		if(ok[g] && read[g] && !((G.reserved >> w[i].reg) & 1) && w[i].hBad) {
			w[i].hBad = 0;
			FpHalfReadsMoved = 1;
		}
	}
	free(ok);
	free(read);
}

/* Is what instruction i reads of group g (elements used) written anew in each round of every loop around i? A
   value from before the loop is read again in the next round: nothing may take its register there. */
static int FpRenewedInLoops(FpWeb *w, const int *dstWeb, int i, int g, int used)
{
	int f, d, k, m;

	for(f = 0; f < i; f++) {
		const RsxFpInsn *l = &G.fucode[f];

		if(!l->flow || (l->op != RSX_FP_LOOP && l->op != RSX_FP_REP) || i >= l->endTarget)
			continue;
		for(d = f + 1, m = 0; d < l->endTarget; d++) {
			if(d == i || G.fucode[d].flow || dstWeb[d] < 0 || WebFind(w, dstWeb[d]) != g ||
			   G.fucode[d].cond != RSX_FP_COND_TR)
				continue;
			if(d < i && !FpDominates(d, i))
				continue;
			for(k = f + 1; d > i && k < d; k++)		/* after i: in no if or loop of its own */
				if(G.fucode[k].flow && d < G.fucode[k].endTarget && G.fucode[k].op != RSX_FP_BRK)
					break;
			if(d < i || k == d)
				m |= G.fucode[d].mask;
		}
		if(used & ~m)
			return 0;
	}
	return 1;
}

static int FpHalfReads;				/* ReallocateTemps: H for values only H precision reads (HalfReadValues) */
static int FpOrderOnly = -1;		/* ReallocateTemps: the one order to colour (-1: each, fewest registers) */
static int FpOrderKept;				/* ReallocateTemps: the order it kept (-1: none), */
static int FpOrderRegs;				/* and the registers its colouring takes; */
#define FP_ORDERS 11
static int FpOrderCandRegs[FP_ORDERS];		/* those of each order (-1: not coloured, or as an earlier one) */

/* Marks the instructions whose results cannot stand in for a later same computation: those a write keeping
   the old value elsewhere (a condition, a branch) later changes, which hold more than one value; and those
   an instruction reads together with other values of the register (its other components), which would make
   one group of values that may live at once. */
static void FpMixedValues(char *dirty)
{
	enum { NREG = RSX_FP_WORK_TEMPS };
	int cur[NREG][4], n = G.nfucode, i, j, k, c, r, kill, *depth = (int *) calloc(n + 1, sizeof(int));
	RsxFpInsn *in;

	for(i = 0; i < n; i++) {
		in = &G.fucode[i];
		if(in->flow && (in->op == RSX_FP_IFE || in->op == RSX_FP_LOOP || in->op == RSX_FP_REP)) {
			for(j = i + 1; j < in->endTarget && j < n; j++)
				depth[j]++;
		}
	}
	for(r = 0; r < NREG; r++)
		for(c = 0; c < 4; c++)
			cur[r][c] = -1;
	for(i = 0; i < n; i++) {
		in = &G.fucode[i];
		if(in->flow)
			continue;
		for(k = 0; k < in->nsrc; k++) {
			int d = -2, mixed = 0, x;

			if(in->src[k].type != RSX_FP_SRC_TEMP)
				continue;
			r = in->src[k].index;
			for(j = 0; j < in->nsrc; j++) {
				if(in->src[j].type != RSX_FP_SRC_TEMP || in->src[j].index != r)
					continue;
				for(c = 0; c < 4; c++) {
					x = cur[r][in->src[j].swz[c]];
					if(d == -2)
						d = x;
					else if(x != d)
						mixed = 1;
				}
			}
			if(mixed || d < 0) {
				for(j = 0; j < in->nsrc; j++) {
					if(in->src[j].type != RSX_FP_SRC_TEMP || in->src[j].index != r)
						continue;
					for(c = 0; c < 4; c++) {
						if(cur[r][in->src[j].swz[c]] >= 0)
							dirty[cur[r][in->src[j].swz[c]]] = 1;
					}
				}
			}
		}
		if(in->dst == RSX_FP_NO_DST)
			continue;
		r = in->dst;
		kill = in->cond == RSX_FP_COND_TR && depth[i] == 0;
		if(!kill && in->cond == RSX_FP_COND_TR) {
			for(c = 0; c < 4 && (!(in->mask & (1 << c)) || FpOldValueDead(i, r, c)); c++)
				;
			kill = c == 4;
		}
		for(c = 0; c < 4; c++) {
			if(!(in->mask & (1 << c)))
				continue;
			if(!kill && cur[r][c] >= 0)
				dirty[cur[r][c]] = 1;
			if(kill)
				cur[r][c] = i;
		}
	}
	free(depth);
}

static void ReallocateTemps(void)
{
	enum { NREG = RSX_FP_WORK_TEMPS };
	FpWeb *w;
	RsxFpInsn *in;
	int cur[NREG][4], *dstWeb, *srcWeb, *depth, *order, *killAt, savedMaxTemp = G.maxTemp;
	RsxFpInsn *saved, *orig;
	char **savedLines, **origLines;
	int nw = 0, n = G.nfucode, i, j, k, c, r, a, b, kill, changed, g, ng, *vn, *defWeb;
	int endWeb[12], endWas[12], nends;
	char buf[512], *l, *q, *same, *dirty;

	/* the hardware's registers, unless the code has more now: then what does not fit is reported in the end */
	ColourLimit = G.fp && FpTempsUsed() > RSX_FP_MAX_TEMPS ? RSX_FP_WORK_TEMPS : RSX_FP_MAX_TEMPS;
	for(i = 0; i < n; i++) {
		in = &G.fucode[i];
		if(in->flow)
			continue;
		if(in->dstHalf || (in->dst != RSX_FP_NO_DST && in->dst >= NREG))
			return;
		for(k = 0; k < in->nsrc; k++) {
			if(in->src[k].type == RSX_FP_SRC_TEMP && (in->src[k].half || in->src[k].index >= NREG))
				return;
		}
		if(G.fline[i] < 0 && (in->dst != RSX_FP_NO_DST || in->nsrc))
			return;
	}
	w = (FpWeb *) malloc((n * 8 + NREG + 1) * sizeof(FpWeb));
	dstWeb = (int *) malloc((n + 1) * sizeof(int));
	srcWeb = (int *) malloc((n * 3 + 1) * sizeof(int));
	depth = (int *) calloc(n + 1, sizeof(int));
	order = (int *) malloc((n * 8 + NREG + 1) * sizeof(int));
	killAt = (int *) calloc(n + 1, sizeof(int));
	vn = (int *) malloc((n * 12 + 1) * sizeof(int));
	defWeb = (int *) malloc((n * 4 + 1) * sizeof(int));
	same = (char *) calloc(n + 1, 1);
	dirty = (char *) calloc(n + 1, 1);
	/* IF and loop bodies */
	for(i = 0; i < n; i++) {
		in = &G.fucode[i];
		if(in->flow && (in->op == RSX_FP_IFE || in->op == RSX_FP_LOOP || in->op == RSX_FP_REP)) {
			for(j = i + 1; j < in->endTarget && j < n; j++)
				depth[j]++;
		}
	}
	FpMixedValues(dirty);
	for(r = 0; r < NREG; r++)
		for(c = 0; c < 4; c++)
			cur[r][c] = -1;
	for(i = 0; i < n; i++) {
		in = &G.fucode[i];
		dstWeb[i] = -1;
		for(k = 0; k < 3; k++)
			srcWeb[i * 3 + k] = -1;
		if(in->flow)
			continue;
		/* reads: every component the swizzle names (the ends they move kept, for a computation
		   found the same as an earlier one below: it goes, and its reads with it) */
		nends = 0;
		for(k = 0; k < in->nsrc; k++) {
			if(in->src[k].type != RSX_FP_SRC_TEMP)
				continue;
			r = in->src[k].index;
			for(j = 0; j < 4; j++) {
				c = in->src[k].swz[j];
				if(cur[r][c] < 0)
					cur[r][c] = NewWeb(w, &nw, i, 0, c, r);
				endWeb[nends] = cur[r][c];
				endWas[nends++] = w[cur[r][c]].end;
				w[cur[r][c]].end = i;
				if(srcWeb[i * 3 + k] < 0)
					srcWeb[i * 3 + k] = cur[r][c];
				else
					WebUnion(w, srcWeb[i * 3 + k], cur[r][c]);
			}
			for(j = 0; j < k; j++) {	/* one register name per instruction */
				if(srcWeb[i * 3 + j] >= 0 && in->src[j].type == RSX_FP_SRC_TEMP && in->src[j].index == r)
					WebUnion(w, srcWeb[i * 3 + j], srcWeb[i * 3 + k]);
			}
		}
		for(k = 0; k < 12; k++)
			vn[i * 12 + k] = -1;
		for(k = 0; k < in->nsrc; k++) {
			if(in->src[k].type == RSX_FP_SRC_TEMP) {
				for(j = 0; j < 4; j++)
					vn[i * 12 + k * 4 + j] = cur[in->src[k].index][in->src[k].swz[j]];
			}
		}
		for(c = 0; c < 4; c++)
			defWeb[i * 4 + c] = -1;
		if(in->dst == RSX_FP_NO_DST)
			continue;
		r = in->dst;
		/* the same computation as an earlier one, from the same values: its readers read that
		   one's result (one group), and it becomes a copy onto itself (below) */
		if(depth[i] == 0 && !dirty[i] && FpPureInsn(i)) {
			for(j = i - 1; j >= 0; j--) {
				if(!same[j] && !dirty[j] && depth[j] == 0 && killAt[j] && FpPureInsn(j) &&
				   FpSameInsn(j, i, vn, w))
					break;
			}
			if(j >= 0) {
				for(c = 0; c < 4; c++) {
					if(in->mask & (1 << c)) {
						cur[r][c] = defWeb[j * 4 + c];
						w[cur[r][c]].shared = 1;
					}
				}
				same[i] = 1;
				for(k = 0; k < in->nsrc; k++)
					srcWeb[i * 3 + k] = -1;
				while(nends > 0) {
					nends--;
					if(w[endWeb[nends]].start < i)		/* (one it made itself stays) */
						w[endWeb[nends]].end = endWas[nends];
				}
				continue;
			}
		}
		kill = in->cond == RSX_FP_COND_TR && depth[i] == 0;
		if(!kill && in->cond == RSX_FP_COND_TR) {
			/* in a branch: as good as unconditional if nothing later reads what it overwrites */
			for(c = 0; c < 4 && (!(in->mask & (1 << c)) || FpOldValueDead(i, r, c)); c++)
				;
			kill = c == 4;
		}
		killAt[i] = kill;
		for(c = 0; c < 4; c++) {
			if(!(in->mask & (1 << c)))
				continue;
			if(!kill && cur[r][c] >= 0)
				w[cur[r][c]].joined = 1;
			if(kill || cur[r][c] < 0)
				cur[r][c] = NewWeb(w, &nw, i, kill, c, r);
			w[cur[r][c]].end = i;
			if(kill)
				defWeb[i * 4 + c] = cur[r][c];
			if(in->prec == 0 && !in->halfOut && !FpTempCopy(in))
				w[cur[r][c]].hBad = 1;		/* a copy: as its source (CopyPrecision) */
			if(dstWeb[i] < 0)
				dstWeb[i] = cur[r][c];
			else
				WebUnion(w, dstWeb[i], cur[r][c]);
		}
	}
	CopyPrecision(w, dstWeb, srcWeb);
	if(FpHalfReads)
		HalfReadValues(w, nw, n, dstWeb, srcWeb);
	/* an output register holds one group, from its first write to the end of the program; a
	   reserved register the program never writes is kept for all of it */
	for(r = 0; r < NREG; r++) {
		if(!((G.reserved >> r) & 1))
			continue;
		for(i = 0, g = -1; i < nw; i++) {
			if(w[i].reg != r)
				continue;
			if(g < 0)
				g = i;
			else
				WebUnion(w, g, i);
		}
		if(g < 0)
			g = NewWeb(w, &nw, 0, 0, 0, r);
		w[g].end = n;
	}
	/* the code as it was, in case the groups do not fit */
	orig = (RsxFpInsn *) malloc((n + 1) * sizeof(RsxFpInsn));
	origLines = (char **) malloc((G.nlines + 1) * sizeof(char *));
	memcpy(orig, G.fucode, n * sizeof(RsxFpInsn));
	memcpy(origLines, G.lines, G.nlines * sizeof(char *));
	for(i = 0; i < n; i++) {
		if(!same[i])
			continue;
		in = &G.fucode[i];
		in->op = RSX_FP_MOV;
		in->nsrc = 1;
		in->prec = in->sat = in->scale = in->bx2 = 0;
		memset(&in->src[0], 0, sizeof(in->src[0]));
		in->src[0].type = RSX_FP_SRC_TEMP;
		in->src[0].index = in->dst;
		for(c = 0; c < 4; c++)
			in->src[0].swz[c] = c;
	}
	/* full copies of one input hold the same value: with nothing branching in between and the
	   first always run before the later (ELSE is no instruction of its own), a later copy's
	   readers read the first one (one group), and the later copy becomes a copy of its register
	   onto itself, which RemoveSelfMoves drops */
	{
		int *defs = (int *) calloc(nw + 1, sizeof(int));

		for(i = 0; i < n; i++) {
			if(dstWeb[i] >= 0)
				defs[WebFind(w, dstWeb[i])]++;
		}
		for(i = 0; i < n; i++) {
			RsxFpInsn *ci = &G.fucode[i];

			if(!InputCopy(ci, dstWeb[i]) || defs[WebFind(w, dstWeb[i])] != 1)
				continue;
			for(j = i + 1; j < n && !G.fucode[j].flow && G.fline[j] >= 0 && !FpJoins(j); j++) {
				RsxFpInsn *cj = &G.fucode[j];

				if(!InputCopy(cj, dstWeb[j]) || cj->input != ci->input || cj->noPersp != ci->noPersp || cj->prec != ci->prec ||
				   defs[WebFind(w, dstWeb[j])] != 1 || WebFind(w, dstWeb[j]) == WebFind(w, dstWeb[i]) ||
				   !FpDominates(i, j))
					continue;		/* not one in each arm of an IF (no flow instruction between) */
				defs[WebFind(w, dstWeb[j])] = 0;
				WebUnion(w, WebFind(w, dstWeb[i]), WebFind(w, dstWeb[j]));
				defs[WebFind(w, dstWeb[i])] = 1;
				dstWeb[j] = -1;
				killAt[j] = 0;
				cj->src[0].type = RSX_FP_SRC_TEMP;
				cj->src[0].index = cj->dst;
				cj->src[0].half = cj->dstHalf;
				cj->prec = 0;			/* the first copy has done any rounding */
			}
		}
		free(defs);
	}
	/* an instruction reading no other input reads an input copy's input itself, unless another
	   write to the copy's register may come first; a copy left without readers goes
	   (RemoveSelfMoves). Writes in a branch join the copy's group: a reader such a write
	   always comes before reads that write's value, not the copy. An input with perspective
	   correction (f[]) stays copied when two or more instructions read the copy: each
	   instruction reading f[] takes SCT's interpolation in its shader pass, so the reads
	   would cost passes (the reference compiler reads only g[] in several instructions). */
	{
		for(i = 0; i < n; i++) {
			RsxFpInsn *ci = &G.fucode[i];
			int left = 0, nreaders = 0;

			if(!InputCopy(ci, dstWeb[i]))
				continue;
			g = WebFind(w, dstWeb[i]);
			for(j = 0; j < n && !ci->noPersp && nreaders < 2; j++) {
				if(G.fucode[j].flow)
					continue;
				for(k = 0; k < G.fucode[j].nsrc; k++) {
					if(G.fucode[j].src[k].type == RSX_FP_SRC_TEMP && srcWeb[j * 3 + k] >= 0 &&
					   WebFind(w, srcWeb[j * 3 + k]) == g) {
						nreaders++;
						break;
					}
				}
			}
			if(nreaders > 1)
				continue;
			for(j = 0; j < n; j++) {
				RsxFpInsn *rj = &G.fucode[j];
				int other = 0, cover = 0, unsure = 0, x, d, used, readers;

				if(rj->flow)
					continue;
				for(k = 0, used = 0, readers = 0; k < rj->nsrc; k++) {
					if(rj->src[k].type == RSX_FP_SRC_TEMP && srcWeb[j * 3 + k] >= 0 &&
					   WebFind(w, srcWeb[j * 3 + k]) == g) {
						for(c = 0; c < 4; c++)
							used |= 1 << rj->src[k].swz[c];
						readers++;
						if(!FpSourceMayReadInput(rj->op, k, ci->input))
							other = 1;
					}
					/* any input read already, or the copy read in two sources: the input may be
					   read in one source only (Legalize) */
					other |= rj->src[k].type == RSX_FP_SRC_INPUT;
				}
				other |= readers > 1;
				if(!used)
					continue;
				/* the group's other writes: one always before j writing all it reads hides the copy;
				   any other before j, or after j in a loop around both, may reach it */
				for(d = 0; d < n; d++) {
					if(d == i || dstWeb[d] < 0 || WebFind(w, dstWeb[d]) != g)
						continue;
					if(d < j && G.fucode[d].cond == RSX_FP_COND_TR && !(used & ~G.fucode[d].mask) &&
					   FpDominates(d, j))
						cover = 1;
					else if(d < j || d < i || FpInLoopWith(d, j))
						unsure = 1;
				}
				if(cover && !unsure)
					continue;
				for(k = 0; k < rj->nsrc; k++) {
					if(rj->src[k].type != RSX_FP_SRC_TEMP || srcWeb[j * 3 + k] < 0 ||
					   WebFind(w, srcWeb[j * 3 + k]) != g)
						continue;
					/* a divide keeps its copy of an input with perspective correction: one reading
					   f[] itself takes SCT in two passes, the interpolation in the first (the
					   reference compiler copies there too) */
					if(!ci->noPersp && (rj->op == RSX_FP_DIV || rj->op == RSX_FP_DIVSQ)) {
						left++;
						continue;
					}
					/* a half precision copy only for a reader as coarse, reading it as the same
					   register */
					if(other || unsure || cover || rj->src[k].half != ci->dstHalf || j < i ||
					   (ci->prec && rj->prec < ci->prec) ||
					   /* (X precision cuts a register, not an input) */
					   (rj->prec == 2 && !IsFpLookup(rj->op) && rj->op != RSX_FP_KIL)) {
						left++;
						continue;
					}
					rj->src[k].type = RSX_FP_SRC_INPUT;
					rj->input = ci->input;
					rj->noPersp = ci->noPersp;
					srcWeb[j * 3 + k] = -1;
				}
				(void) x;
			}
			if(!left && !((G.reserved >> w[g].reg) & 1)) {
				dstWeb[i] = -1;
				killAt[i] = 0;
				ci->src[0].type = RSX_FP_SRC_TEMP;
				ci->src[0].index = ci->dst;
				ci->src[0].half = ci->dstHalf;
				ci->prec = 0;			/* nothing reads it: no rounding to keep */
			}
		}
	}
	/* a sum ("MAD s1, x, y, s0" each time, s0 read only there) is one group, so the scheduler
	   may reorder its additions (AccumGroup). The groups are joined after all are checked, so
	   every check sees the groups as they were. */
	{
		int *readers = (int *) calloc(nw + 1, sizeof(int)), *join = (int *) malloc((2 * n + 1) * sizeof(int));
		int njoin = 0, *joinMask = (int *) malloc((n + 1) * sizeof(int));

		for(i = 0; i < n * 3; i++) {
			if(srcWeb[i] >= 0)
				readers[WebFind(w, srcWeb[i])]++;
		}
		for(i = 0; i < n; i++) {
			RsxFpInsn *ai = &G.fucode[i];
			int acc = ai->op == RSX_FP_MAD ? 2 : ai->op == RSX_FP_ADD ? 1 : -1, sw;

			if(acc == 1 && srcWeb[i * 3] >= 0 && readers[WebFind(w, srcWeb[i * 3])] == 1 &&
			   !(srcWeb[i * 3 + 1] >= 0 && readers[WebFind(w, srcWeb[i * 3 + 1])] == 1 &&
				 ai->src[1].index == ai->dst))
				acc = 0;
			if(acc < 0 || ai->flow || dstWeb[i] < 0 || srcWeb[i * 3 + acc] < 0 ||
			   readers[WebFind(w, srcWeb[i * 3 + acc])] != 1 ||
			   ai->cond != RSX_FP_COND_TR || ai->ccUpdate || ai->sat || ai->scale || ai->bx2 ||
			   ai->src[acc].type != RSX_FP_SRC_TEMP || ai->src[acc].half != ai->dstHalf || ai->src[acc].neg ||
			   ai->src[acc].abs || (G.reserved >> ai->dst) & 1 || (G.reserved >> ai->src[acc].index) & 1)
				continue;
			for(c = 0; c < 4 && (!(ai->mask & (1 << c)) || ai->src[acc].swz[c] == c); c++)
				;
			for(k = 0; c == 4 && k < ai->nsrc; k++) {
				if(k != acc && ai->src[k].type == RSX_FP_SRC_TEMP && srcWeb[i * 3 + k] >= 0 &&
				   WebFind(w, srcWeb[i * 3 + k]) == WebFind(w, srcWeb[i * 3 + acc]))
					c = 0;			/* reads the sum twice */
			}
			for(k = 0; c == 4 && k < ai->nsrc; k++) {
				if(srcWeb[i * 3 + k] >= 0 && WebFind(w, srcWeb[i * 3 + k]) == WebFind(w, dstWeb[i]))
					c = 0;			/* already one group with an operand (a loop's sum): that is the
									   sum, and the other operand must stay apart */
			}
			sw = srcWeb[i * 3 + acc];
			if(c == 4 && depth[i] && !FpRenewedInLoops(w, dstWeb, i, WebFind(w, sw), ai->mask))
				c = 0;
			/* the operand written again after, where a condition holds, while the sum is needed (nothing
			   reads that: "d = t + U[0]; if(b > 0) U = T;" with only U[2] read after) */
			for(j = i + 1; c == 4 && j < n; j++) {
				if(dstWeb[j] < 0 || WebFind(w, dstWeb[j]) != WebFind(w, sw) ||
				   (srcWeb[j * 3] >= 0 && FpTempCopy(&G.fucode[j]) && WebFind(w, srcWeb[j * 3]) == WebFind(w, dstWeb[i])))
					continue;		/* (the sum itself, for a loop's next round) */
				for(k = 0; k < nw; k++)
					if(w[k].end > j && WebFind(w, k) == WebFind(w, dstWeb[i]))
						c = 0;
			}
			if(c == 4 && !(w[WebFind(w, sw)].comps & ~ai->mask) &&
			   w[WebFind(w, sw)].hBad == w[WebFind(w, dstWeb[i])].hBad) {	/* not an R value into an H sum */
				joinMask[njoin / 2] = ai->mask;
				join[njoin++] = dstWeb[i];
				join[njoin++] = sw;
			}
		}
		for(i = 0; i < njoin; i += 2) {
			int sum = WebFind(w, join[i]), acc = WebFind(w, join[i + 1]), sumComps = 0, x, y, clash = 0;

			if(sum == acc)
				continue;
			/* the operand's group must not come where the sum's holds other values: in elements the sum
			   does not write (written unread, "MOV R2, v[0]" with R2.xy added; "b.xy = t.xy * a.xy +
			   p.xy" with b.zw kept), or in those it does ("d.x = a.x + (b.x + d.x)": b.x joined to
			   the inner sum, and that to d, which it reads) */
			for(x = 0; x < nw; x++)
				if(WebFind(w, x) == sum)
					sumComps |= w[x].comps;
			for(x = 0; x < nw && !clash; x++) {
				if(!(w[x].comps & sumComps) || WebFind(w, x) != acc)
					continue;
				for(y = 0; y < nw && !clash; y++)
					clash = (w[x].comps & w[y].comps) && w[x].start < w[y].end &&
							w[y].start < w[x].end + ((w[x].comps & w[y].comps & ~joinMask[i / 2]) != 0) &&
							WebFind(w, y) == sum;
			}
			if(!clash)
				WebUnion(w, sum, acc);
		}
		free(readers);
		free(join);
		free(joinMask);
	}
	/* a plain copy of a temp in the same components ("MOV R0.xyz, R1.xyz"): the copy and its
	   source become one group when no component of the two groups holds two values at once,
	   and the copy becomes a copy of its register onto itself (dropped) */
	for(i = 0; i < n; i++) {
		RsxFpInsn *mi = &G.fucode[i];
		int sg, dg, x, y, conflict = 0;

		if(mi->flow || mi->op != RSX_FP_MOV || mi->nsrc != 1 || mi->cond != RSX_FP_COND_TR || depth[i] ||
		   mi->sat || mi->scale || mi->bx2 || mi->ccUpdate || mi->prec || same[i] || !killAt[i] ||
		   mi->dst == RSX_FP_NO_DST || dstWeb[i] < 0 || srcWeb[i * 3] < 0 ||
		   mi->src[0].type != RSX_FP_SRC_TEMP || mi->src[0].neg || mi->src[0].abs || mi->src[0].half ||
		   (G.reserved >> mi->dst) & 1 || (G.reserved >> mi->src[0].index) & 1)
			continue;
		for(c = 0; c < 4 && (!(mi->mask & (1 << c)) || mi->src[0].swz[c] == c); c++)
			;
		sg = WebFind(w, srcWeb[i * 3]);
		dg = WebFind(w, dstWeb[i]);
		if(c < 4 || sg == dg || w[sg].hBad != w[dg].hBad)
			continue;
		for(x = 0; x < nw && !conflict; x++) {
			if(WebFind(w, x) != sg)
				continue;
			for(y = 0; y < nw && !conflict; y++) {
				if(WebFind(w, y) == dg && (w[x].comps & w[y].comps) &&
				   w[x].start < w[y].end && w[y].start < w[x].end)
					conflict = 1;
			}
		}
		if(!conflict)
			WebUnion(w, sg, dg);
	}
	/* groups: components and precision */
	for(i = 0; i < nw; i++) {
		g = WebFind(w, i);
		if(g == i)
			continue;
		w[g].comps |= w[i].comps;
		w[g].hBad |= w[i].hBad;
		w[g].shared |= w[i].shared;
	}
	CopyPrecision(w, dstWeb, srcWeb);		/* the groups now joined */
	if(G.fp)
		FpExactGroups(w, nw, dstWeb, srcWeb);
	/* the order before scheduling, in case the groups then do not fit */
	saved = (RsxFpInsn *) malloc((n + 1) * sizeof(RsxFpInsn));
	savedLines = (char **) malloc((G.nlines + 1) * sizeof(char *));
	memcpy(saved, G.fucode, n * sizeof(RsxFpInsn));
	memcpy(savedLines, G.lines, G.nlines * sizeof(char *));
	/* schedule with each set of rules (FpSchedRule) and colour the results and the order before
	   scheduling: the units the scheduler counts only estimate the colouring (half registers
	   pair up, a scalar takes one component of a register), so the order needing fewest
	   registers is kept; the plain rules' on a tie, the others only if fewer */
	{
		int *oDst = (int *) malloc((n + 1) * sizeof(int)), *oSrc = (int *) malloc((n * 3 + 1) * sizeof(int));
		int *oKill = (int *) malloc((n + 1) * sizeof(int)), *bDst = (int *) malloc((n + 1) * sizeof(int));
		int *bSrc = (int *) malloc((n * 3 + 1) * sizeof(int)), *bKill = (int *) malloc((n + 1) * sizeof(int));
		RsxFpInsn *bCode = (RsxFpInsn *) malloc((n + 1) * sizeof(RsxFpInsn));
		char **bLines = (char **) malloc((G.nlines + 1) * sizeof(char *));
		int cand, regs, bestRegs = -1, fewest = 1, only = FpOrderOnly;
		VpOrderKept *had = NULL;

		for(r = 0; r < NREG; r++)
			if((G.reserved >> r) & 1)
				fewest = r + 1;
		/* the same stretch again (another version of the program): the order it kept */
		for(i = 0; i < VP_ORDERS_KEPT && !G.fp && !had; i++) {
			VpOrderKept *h = &G.orderKept[i];

			if(h->code && h->n == n && h->reserved == (unsigned long long) G.reserved && h->whole == FpOutputsWhole &&
			   !memcmp(h->code, G.ucode + VpViewBase, n * sizeof(RsxVpInsn)))
				had = h;
		}
		if(had)
			only = had->order < 0 ? FP_ORDERS : had->order;
		memcpy(oDst, dstWeb, n * sizeof(int));
		memcpy(oSrc, srcWeb, n * 3 * sizeof(int));
		memcpy(oKill, killAt, n * sizeof(int));
		FpOrderKept = -1;
		for(cand = 0; cand < FP_ORDERS; cand++)
			FpOrderCandRegs[cand] = -1;
		for(cand = 0; cand < FP_ORDERS; cand++) {
			/* 0: the plain rules, 1: the order before scheduling, 2..4: rules 1..3, 5: the passes'
			   order (FP_SCHED_PASS), 6..8: that as RsxFpPassOrderMode 1..3 has it, 9, 10: from the
			   end (FP_SCHED_UP), in fragment programs that take many registers */
			if(only >= 0 && cand != only)
				continue;
			if(!G.fp && bestRegs >= 0 && bestRegs <= fewest)
				break;				/* no order takes fewer */
			if(cand >= 6 && !G.fp && only < 0 && bestRegs >= 0 && bestRegs <= 32)
				break;				/* the passes' searches: slow, and a vertex program's registers
									   cost nothing as long as they fit */
			if(cand >= 9 && FpOrderOnly < 0 && (!G.fp || (bestRegs >= 0 && bestRegs <= TIGHT_REGS)))
				continue;
			memcpy(G.fucode, saved, n * sizeof(RsxFpInsn));
			memcpy(G.lines, savedLines, G.nlines * sizeof(char *));
			memcpy(dstWeb, oDst, n * sizeof(int));
			memcpy(srcWeb, oSrc, n * 3 * sizeof(int));
			memcpy(killAt, oKill, n * sizeof(int));
			if(cand != 1) {
				FpSchedRule = cand == 9 ? FP_SCHED_UP : cand == 10 ? FP_SCHED_UP | FP_SCHED_UP_LAST : cand >= 5 ? FP_SCHED_PASS : cand ? cand - 1 : 0;
				RsxFpPassOrderMode = cand > 5 && cand < 9 ? cand - 5 : 0;
				ScheduleFp(w, nw, dstWeb, srcWeb, killAt);
				FpSchedRule = 0;
				RsxFpPassOrderMode = 0;
				if(cand >= 2 && FpOrderOnly < 0 && !memcmp(G.fucode, bCode, n * sizeof(RsxFpInsn)))
					continue;		/* the same order as the best so far */
			}
			regs = ColourGroups(w, nw, dstWeb, srcWeb, killAt, order);
			FpOrderCandRegs[cand] = regs;
			if(regs >= 0 && (bestRegs < 0 || regs < bestRegs)) {
				FpOrderKept = cand;
				FpOrderRegs = regs;
				bestRegs = regs;
				memcpy(bCode, G.fucode, n * sizeof(RsxFpInsn));
				memcpy(bLines, G.lines, G.nlines * sizeof(char *));
				memcpy(bDst, dstWeb, n * sizeof(int));
				memcpy(bSrc, srcWeb, n * 3 * sizeof(int));
				memcpy(bKill, killAt, n * sizeof(int));
			}
		}
		if(bestRegs >= 0) {
			memcpy(G.fucode, bCode, n * sizeof(RsxFpInsn));
			memcpy(G.lines, bLines, G.nlines * sizeof(char *));
			memcpy(dstWeb, bDst, n * sizeof(int));
			memcpy(srcWeb, bSrc, n * 3 * sizeof(int));
			memcpy(killAt, bKill, n * sizeof(int));
			bestRegs = ColourGroups(w, nw, dstWeb, srcWeb, killAt, order);
		}
		if(!G.fp && !had) {
			had = &G.orderKept[G.nextOrderKept++ % VP_ORDERS_KEPT];
			free(had->code);
			had->code = (RsxVpInsn *) malloc((n + 1) * sizeof(RsxVpInsn));
			memcpy(had->code, G.ucode + VpViewBase, n * sizeof(RsxVpInsn));
			had->n = n;
			had->whole = FpOutputsWhole;
			had->reserved = (unsigned long long) G.reserved;
			had->order = bestRegs >= 0 ? FpOrderKept : -1;
		}
		free(oDst); free(oSrc); free(oKill); free(bDst); free(bSrc); free(bKill); free(bCode); free(bLines);
		FpReallocKept = bestRegs >= 0;
		if(bestRegs < 0) {			/* too many values live at once: keep the code as it was */
			memcpy(G.fucode, orig, n * sizeof(RsxFpInsn));
			memcpy(G.lines, origLines, G.nlines * sizeof(char *));
			G.maxTemp = savedMaxTemp;
			free(w); free(dstWeb); free(srcWeb); free(depth); free(order); free(killAt);
			free(saved); free(savedLines); free(orig); free(origLines);
			free(vn); free(defWeb); free(same); free(dirty);
			return;
		}
		G.maxTemp = bestRegs;
	}
	/* rewrite the code and the listing */
	for(i = 0; i < n; i++) {
		int newDst = -1, dstH = 0, map[NREG], mapH[NREG];

		in = &G.fucode[i];
		if(in->flow || G.fline[i] < 0)
			continue;
		for(r = 0; r < NREG; r++) {
			map[r] = r;
			mapH[r] = 0;
		}
		for(k = 0; k < in->nsrc; k++) {
			if(srcWeb[i * 3 + k] >= 0) {
				FpWeb *o = &w[WebFind(w, srcWeb[i * 3 + k])];

				r = in->src[k].index;
				map[r] = o->hsel < 0 ? o->color : 2 * o->color + o->hsel;
				mapH[r] = o->hsel >= 0;
				in->src[k].index = map[r];
				in->src[k].half = mapH[r];
			}
		}
		if(dstWeb[i] >= 0) {
			FpWeb *o = &w[WebFind(w, dstWeb[i])];

			newDst = o->hsel < 0 ? o->color : 2 * o->color + o->hsel;
			dstH = o->hsel >= 0;
		}
		l = G.lines[G.fline[i]];
		q = buf;
		/* the destination is the first operand */
		while(*l && *l != ' ')
			*q++ = *l++;
		while(*l == ' ')
			*q++ = *l++;
		if(newDst >= 0 && l[0] == 'R' && l[1] >= '0' && l[1] <= '9') {
			strtol(l + 1, &l, 10);
			q += sprintf(q, "%c%d", dstH ? 'H' : 'R', newDst);
		}
		while(*l && q < buf + sizeof(buf) - 8) {
			if(l[0] == 'R' && l[1] >= '0' && l[1] <= '9' && !(isalnum((unsigned char) l[-1]) || l[-1] == '_')) {
				r = (int) strtol(l + 1, &l, 10);
				q += sprintf(q, "%c%d", r < NREG && mapH[r] ? 'H' : 'R', r < NREG ? map[r] : r);
			} else {
				*q++ = *l++;
			}
		}
		*q = '\0';
		for(k = 0; k < in->nsrc; k++) {
			char *op = buf, tail[512];
			int field = 0;

			if(in->src[k].type != RSX_FP_SRC_INPUT)
				continue;
			/* source k is the text's operand k + 1: where it still names a register (a source now
			   reading the input a copy held; the scheduler has moved the instructions since), that
			   becomes f[name] */
			while(*op && field < k + 1) {
				if(*op++ == ',')
					field++;
			}
			while(*op && !(op[0] == 'R' || op[0] == 'H') && *op != ',')
				op++;
			if(!(op[0] == 'R' || op[0] == 'H') || !isdigit((unsigned char) op[1]))
				continue;
			l = op + 1;
			while(isdigit((unsigned char) *l))
				l++;
			snprintf(tail, sizeof(tail), "%s", l);
			if(G.fp)
				snprintf(op, buf + sizeof(buf) - op, "%c[%s]%s", in->noPersp ? 'g' : 'f', FpInputName(in->input), tail);
			else
				snprintf(op, buf + sizeof(buf) - op, "v[%d]%s", in->input, tail);
		}
		free(G.lines[G.fline[i]]);
		G.lines[G.fline[i]] = strdup(buf);
		if(newDst >= 0) {
			in->dst = newDst;
			in->dstHalf = dstH;
		}
		/* values in other elements (ColourGroups, FpCoRead): the write's elements and the sources
		   computing them follow, and every read of the value */
		if(dstWeb[i] >= 0 && w[WebFind(w, dstWeb[i])].permuted) {
			const int *perm = w[WebFind(w, dstWeb[i])].perm;
			RsxFpSrc old[3];
			int newMask = 0;

			memcpy(old, in->src, sizeof(old));
			for(c = 0; c < 4; c++) {
				if(!((in->mask >> c) & 1))
					continue;
				newMask |= 1 << perm[c];
				for(k = 0; k < in->nsrc; k++)
					if(RsxFpReadPositions(in->op, k, 1 << c) == 1 << c)
						in->src[k].swz[perm[c]] = old[k].swz[c];
			}
			in->mask = newMask;
			for(k = 0; k < in->nsrc; k++)
				if(memcmp(old[k].swz, in->src[k].swz, 4))
					FpSetLineSwz(i, k);
			FpSetLineDst(i);
		}
		for(k = 0; k < in->nsrc; k++) {
			FpWeb *o;

			if(srcWeb[i * 3 + k] < 0 || !(o = &w[WebFind(w, srcWeb[i * 3 + k])])->permuted)
				continue;
			for(c = 0; c < 4; c++)
				if((o->comps >> in->src[k].swz[c]) & 1)
					in->src[k].swz[c] = (unsigned char) o->perm[in->src[k].swz[c]];
			FpSetLineSwz(i, k);
		}
		if(in->op == RSX_FP_MOV && in->prec && (in->prec == 1 || in->fixedSrc) && srcWeb[i * 3] >= 0 && !in->dstHalf && !in->src[0].half &&
		   in->src[0].index == in->dst &&
		   (!w[WebFind(w, srcWeb[i * 3])].hBad || ((G.reserved >> in->dst) & 1)))
			in->prec = 0;		/* copies a value fp16 holds exactly onto itself, or a result onto
								   itself in the output register (rounding it is not needed):
								   RemoveSelfMoves */
	}
	free(w); free(dstWeb); free(srcWeb); free(depth); free(order); free(killAt);
	free(saved); free(savedLines); free(orig); free(origLines);
	free(vn); free(defWeb); free(same); free(dirty);
}

/*
 * Vertex programs: the reordering and register choice of ReallocateTemps, run on a fragment
 * view of the code (each vertex instruction uses one unit: one op, one destination). Programs
 * with branches, and instructions using both units, are left as they are. Writes of outputs
 * and of A0, and reads through A0, keep their order (tag bit 0); the tag's other bits name the
 * vertex instruction. Copies the pass turned into "MOV R1, R1" go: they include computations
 * an earlier same one stands in for.
 */
static void VpReallocateRange(int a, int b)
{
	int n = b - a, i, k, c, slot, nk, *slotOf, saveN, saveMax, *saveLine, kept, *lineGone, *newIdx;
	char *drop;
	RsxFpInsn *view, *saveCode;
	RsxVpInsn *old;

	if(n < 2)
		return;
	for(i = 0; i < n; i++) {
		RsxVpInsn *in = &G.ucode[a + i];

		if(G.uline[a + i] < 0 || (in->vecOp != RSX_VEC_NOP) == (in->scaOp != RSX_SCA_NOP) ||
		   in->scaOp == RSX_SCA_BRI || in->scaOp == RSX_SCA_BRB || in->scaOp == RSX_SCA_CAL ||
		   in->scaOp == RSX_SCA_RET || in->scaOp == RSX_SCA_PUSHA || in->scaOp == RSX_SCA_POPA)
			return;
	}
	view = (RsxFpInsn *) calloc(n + 1, sizeof(RsxFpInsn));
	slotOf = (int *) malloc((n * 3 + 1) * sizeof(int));
	for(i = 0; i < n; i++) {
		RsxVpInsn *in = &G.ucode[a + i];
		RsxFpInsn *f = &view[i];
		const RsxVpDst *d = in->vecOp != RSX_VEC_NOP ? &in->vec : &in->sca;
		int slots = RsxVpSlots(in), keep = 0, addr = in->vecOp == RSX_VEC_ARL || in->vecOp == RSX_VEC_ARR ||
																in->vecOp == RSX_VEC_ARA;

		RsxFpInitInsn(f);
		f->op = in->vecOp == RSX_VEC_MOV ? RSX_FP_MOV : in->vecOp == RSX_VEC_MAD ? RSX_FP_MAD :
				in->vecOp == RSX_VEC_ADD ? RSX_FP_ADD : RSX_FP_MUL;
		f->sat = in->sat;
		f->ccUpdate = in->ccUpdate;
		f->cond = in->ccTest ? RSX_FP_COND_NE : RSX_FP_COND_TR;
		memcpy(f->ccSwz, in->ccSwz, 4);
		f->mask = d->mask;
		f->dst = !addr && d->temp != RSX_VP_NO_REG ? d->temp : RSX_FP_NO_DST;
		f->input = -1;
		keep = addr || d->out != RSX_VP_NO_REG;
		for(slot = 0, nk = 0; slot < 3; slot++) {
			const RsxVpSrc *vs = &in->src[slot];
			RsxFpSrc *fs;

			if(!(slots & (1 << slot)))
				continue;
			fs = &f->src[nk];
			slotOf[i * 3 + nk++] = slot;
			fs->type = vs->type == RSX_SRC_TEMP ? RSX_FP_SRC_TEMP : vs->type == RSX_SRC_INPUT ? RSX_FP_SRC_INPUT :
					   RSX_FP_SRC_CONST;
			fs->index = vs->type == RSX_SRC_TEMP ? vs->index : 0;
			memcpy(fs->swz, vs->swz, 4);
			fs->neg = vs->neg;
			fs->abs = vs->abs;
			if(vs->type == RSX_SRC_INPUT)
				f->input = vs->index;
			if(vs->type == RSX_SRC_CONST && vs->rel)
				keep = 1;
		}
		f->nsrc = nk;
		f->tag = (i << 1) | keep;
	}
	/* run the pass on the view */
	saveCode = G.fucode;
	saveN = G.nfucode;
	saveMax = G.maxfucode;
	saveLine = G.fline;
	G.fucode = view;
	G.nfucode = n;
	G.maxfucode = n + 1;
	G.fline = (int *) malloc((n + 1) * sizeof(int));
	memcpy(G.fline, G.uline + a, n * sizeof(int));
	VpViewBase = a;
	ReallocateTemps();
	VpViewBase = 0;
	/* back to vertex instructions, in the new order and registers */
	old = (RsxVpInsn *) malloc(n * sizeof(RsxVpInsn));
	memcpy(old, G.ucode + a, n * sizeof(RsxVpInsn));
	drop = (char *) calloc(n + 1, 1);
	for(i = 0; i < n; i++) {
		RsxFpInsn *f = &G.fucode[i];
		int o = f->tag >> 1;
		RsxVpInsn *in = &G.ucode[a + i];
		RsxVpDst *d;

		*in = old[o];
		/* a copy onto itself: an input copy another one stands in for, or a computation an
		   earlier one's result stands in for */
		if(f->op == RSX_FP_MOV && f->nsrc == 1 && f->dst != RSX_FP_NO_DST && f->src[0].type == RSX_FP_SRC_TEMP &&
		   f->src[0].index == f->dst && !f->src[0].neg && !f->src[0].abs && !(f->tag & 1) && !f->sat &&
		   !f->ccUpdate && f->cond == RSX_FP_COND_TR) {
			for(c = 0; c < 4 && (!(f->mask & (1 << c)) || f->src[0].swz[c] == c); c++)
				;
			if(c == 4) {
				drop[i] = 1;
				continue;
			}
		}
		d = in->vecOp != RSX_VEC_NOP ? &in->vec : &in->sca;
		if(f->dst != RSX_FP_NO_DST && d->temp != RSX_VP_NO_REG)
			d->temp = f->dst;
		for(k = 0; k < f->nsrc; k++) {
			RsxVpSrc *vs = &in->src[slotOf[o * 3 + k]];

			if(f->src[k].type == RSX_FP_SRC_TEMP) {
				vs->type = RSX_SRC_TEMP;
				vs->index = f->src[k].index;
			} else if(f->src[k].type == RSX_FP_SRC_INPUT && vs->type == RSX_SRC_TEMP) {
				vs->type = RSX_SRC_INPUT;
				vs->index = f->input;
			}
		}
	}
	free(G.fline);
	G.fucode = saveCode;
	G.nfucode = saveN;
	G.maxfucode = saveMax;
	G.fline = saveLine;
	/* the copies onto themselves go */
	lineGone = (int *) calloc(G.nlines + 1, sizeof(int));
	newIdx = (int *) malloc((G.nucode + 1) * sizeof(int));
	for(i = 0, kept = 0; i < G.nucode; i++) {
		newIdx[i] = kept;
		if(i >= a && i < b && drop[i - a]) {
			lineGone[G.uline[i]] = 1;
			G.ninsns--;
			continue;
		}
		G.uline[kept] = G.uline[i];
		G.ucode[kept++] = G.ucode[i];
	}
	newIdx[G.nucode] = kept;
	/* labels and branches past dropped copies */
	for(i = 0; i < G.nlabels; i++)
		if(G.labelInsn[i] >= 0)
			G.labelInsn[i] = newIdx[G.labelInsn[i]];
	for(i = 0; i < G.nfixes; i++)
		G.fixes[i].insn = newIdx[G.fixes[i].insn];
	free(newIdx);
	G.nucode = kept;
	{
		int l, nl = 0, *newLine = (int *) malloc((G.nlines + 1) * sizeof(int));

		for(l = 0; l < G.nlines; l++) {
			newLine[l] = nl;
			if(lineGone[l])
				free(G.lines[l]);
			else
				G.lines[nl++] = G.lines[l];
		}
		for(i = 0; i < G.nucode; i++)
			if(G.uline[i] >= 0)			/* (a branch has none) */
				G.uline[i] = newLine[G.uline[i]];
		G.nlines = nl;
		free(newLine);
	}
	free(lineGone);
	free(drop);
	free(old);
	free(view);
	free(slotOf);
}

/* The temps instructions outside [a, b) mention (read or write). */
static TempMask VpTempsOutside(int a, int b)
{
	TempMask m = 0;
	int i, k;

	for(i = 0; i < G.nucode; i++) {
		const RsxVpInsn *in = &G.ucode[i];

		if(i >= a && i < b)
			continue;
		if(in->vecOp != RSX_VEC_NOP && in->vec.temp != RSX_VP_NO_REG && in->vec.temp >= 0 && in->vec.temp < 64)
			m |= TBIT(in->vec.temp);
		if(in->scaOp != RSX_SCA_NOP && in->sca.temp != RSX_VP_NO_REG && in->sca.temp >= 0 && in->sca.temp < 64)
			m |= TBIT(in->sca.temp);
		for(k = 0; k < 3; k++)
			if((RsxVpSlots(in) >> k) & 1 && in->src[k].type == RSX_SRC_TEMP)
				m |= TBIT(in->src[k].index);
	}
	return m;
}

static int VpBranchInsn(const RsxVpInsn *in)
{
	return in->scaOp == RSX_SCA_BRI || in->scaOp == RSX_SCA_BRB || in->scaOp == RSX_SCA_CAL ||
		   in->scaOp == RSX_SCA_RET || in->scaOp == RSX_SCA_PUSHA || in->scaOp == RSX_SCA_POPA;
}


static int VpLineOperand(int i, int k, char **a, char **b);
static void VpLineReplace(int i, const char *a, const char *b, const char *text);
static void VpSetLineSrc(int i, int slot);

/* Rewrites the register of instruction i's temp destination in its listing line. */
static void VpSetLineDstReg(int i, int r)
{
	char *a, *b, *p, text[16];

	if(!VpLineOperand(i, 0, &a, &b) || a[0] != 'R')
		return;
	for(p = a + 1; p < b && *p >= '0' && *p <= '9'; p++)
		;
	snprintf(text, sizeof(text), "R%d", r);
	VpLineReplace(i, a, p, text);
}

static int VpSrcComps(const RsxVpInsn *in, int slot);

/* The elements of temp r instruction in writes (vector or scalar unit). */
static int VpTempWriteMask(const RsxVpInsn *in, int r)
{
	int m = 0;

	if(in->vecOp != RSX_VEC_NOP && in->vecOp != RSX_VEC_ARL && in->vecOp != RSX_VEC_ARR && in->vecOp != RSX_VEC_ARA &&
	   in->vec.temp == r)
		m |= in->vec.mask;
	if(in->scaOp != RSX_SCA_NOP && in->sca.temp == r)
		m |= in->sca.mask;
	return m;
}

/* The elements of temp r instruction in reads. */
static int VpTempReadMask(const RsxVpInsn *in, int r)
{
	int slot, m = 0;

	for(slot = 0; slot < 3; slot++)
		if((RsxVpSlots(in) >> slot) & 1 && in->src[slot].type == RSX_SRC_TEMP && in->src[slot].index == r)
			m |= VpSrcComps(in, slot);
	return m;
}

/*
 * In the stretch [a, b), a value of a temp r that other code mentions which lives only there
 * moves to a temp of its own, from *fresh up, so that only r's values that come in or go out
 * stay reserved ("MOV R7, c[20]; MUL R6, R7.y, ...; MUL R7, ..." with R7 a matrix row read
 * after a branch). Such a value starts with an unconditional write of r; the writes after it
 * (unconditional ones, or conditional ones of elements it has) add elements, reads read only
 * elements it has, until an unconditional write of all of them, which ends it (its reads are
 * the value's last). Returns the values it moved.
 */
static int VpSplitStretchValues(int a, int b, TempMask outside, const unsigned long long *liveOut, int *fresh)
{
	int r, i, j, k, f, S, m, moved = 0;

	for(r = 0; r < 48; r++) {
		if(!((outside >> r) & 1))
			continue;
		for(i = a; i < b; i++) {
			const RsxVpInsn *in = &G.ucode[i];

			if(!(S = VpTempWriteMask(in, r)) || in->ccTest)
				continue;
			for(j = i + 1; j < b; j++) {
				const RsxVpInsn *x = &G.ucode[j];

				if(VpTempReadMask(x, r) & ~S)
					break;			/* reads an older value */
				if(!(m = VpTempWriteMask(x, r)))
					continue;
				if(!x->ccTest && (m & S) == S)
					break;			/* the end */
				if(x->ccTest ? (m & ~S) != 0 : 0)
					break;			/* a conditional write of an element it has not */
				if(!x->ccTest)
					S |= m;
			}
			if(j >= b) {
				/* the last value: it stays unless none of its elements is live after the stretch */
				for(m = 0; m < 4; m++)
					if((S >> m) & 1 && (liveOut[m] >> r) & 1)
						break;
				if(m < 4)
					break;
			} else if((VpTempReadMask(&G.ucode[j], r) & ~S) || (VpTempWriteMask(&G.ucode[j], r) & S) != S ||
					  G.ucode[j].ccTest) {
				continue;			/* not ended cleanly: leave it */
			}
			if(*fresh >= 48)
				return moved;
			f = (*fresh)++;
			moved++;
			for(k = i; k <= j && k < b; k++) {	/* (not the instruction after the stretch) */
				RsxVpInsn *in = &G.ucode[k];
				int slot;

				if(k > i) {
					for(slot = 0; slot < 3; slot++)
						if((RsxVpSlots(in) >> slot) & 1 && in->src[slot].type == RSX_SRC_TEMP && in->src[slot].index == r) {
							in->src[slot].index = f;
							VpSetLineSrc(k, slot);
						}
				}
				if(k < j) {
					if(in->vecOp != RSX_VEC_NOP && in->vecOp != RSX_VEC_ARL && in->vecOp != RSX_VEC_ARR &&
					   in->vecOp != RSX_VEC_ARA && in->vec.temp == r) {
						in->vec.temp = f;
						VpSetLineDstReg(k, f);
					}
					if(in->scaOp != RSX_SCA_NOP && in->sca.temp == r) {
						in->sca.temp = f;
						VpSetLineDstReg(k, f);
					}
				}
			}
			if(j >= b)
				break;
			i = j - 1;
		}
	}
	return moved;
}

/* The highest temp the code uses, plus one. */
static int VpTempsUsed(void)
{
	int i, k, m = 0;

	for(i = 0; i < G.nucode; i++) {
		const RsxVpInsn *in = &G.ucode[i];

		if(in->vecOp != RSX_VEC_NOP && in->vecOp != RSX_VEC_ARL && in->vecOp != RSX_VEC_ARR && in->vecOp != RSX_VEC_ARA &&
		   in->vec.temp != RSX_VP_NO_REG && in->vec.temp >= m)
			m = in->vec.temp + 1;
		if(in->scaOp != RSX_SCA_NOP && in->sca.temp != RSX_VP_NO_REG && in->sca.temp >= m)
			m = in->sca.temp + 1;
		for(k = 0; k < 3; k++)
			if((RsxVpSlots(in) >> k) & 1 && in->src[k].type == RSX_SRC_TEMP && in->src[k].index >= m)
				m = in->src[k].index + 1;
	}
	return m;
}

/* live, what is live after instruction in, to what is live before it: bit r of live[c] for element c of temp r. */
static void VpLiveBefore(const RsxVpInsn *in, unsigned long long *live)
{
	int c, k, m;

	if(!in->ccTest) {
		if(in->vecOp != RSX_VEC_NOP && in->vecOp != RSX_VEC_ARL && in->vecOp != RSX_VEC_ARR && in->vecOp != RSX_VEC_ARA &&
		   in->vec.temp >= 0 && in->vec.temp < 48)
			for(c = 0; c < 4; c++)
				if((in->vec.mask >> c) & 1)
					live[c] &= ~(1ULL << in->vec.temp);
		if(in->scaOp != RSX_SCA_NOP && in->sca.temp >= 0 && in->sca.temp < 48)
			for(c = 0; c < 4; c++)
				if((in->sca.mask >> c) & 1)
					live[c] &= ~(1ULL << in->sca.temp);
	}
	for(k = 0; k < 3; k++) {
		if(in->src[k].type != RSX_SRC_TEMP || in->src[k].index < 0 || in->src[k].index >= 48 || !(m = VpSrcComps(in, k)))
			continue;
		for(c = 0; c < 4; c++)
			if((m >> c) & 1)
				live[c] |= 1ULL << in->src[k].index;
	}
}

/*
 * The temp elements live before each instruction of a program with branches: live[i * 4 + c]
 * has bit r when element c of temp r may be read from instruction i on before it is written
 * (unconditionally) again; live[n * 4 ..] is the end, where nothing is. A branch goes to its
 * label's instruction, and also on unless it always branches. Returns 0 for code this does not
 * follow (calls, returns, boolean branches).
 */
static int VpTempLiveness(unsigned long long *live, int resolved)
{
	int n = G.nucode, i, k, c, changed, back = 0, *target;

	target = (int *) malloc((n + 1) * sizeof(int));
	for(i = 0; i < n; i++) {
		const RsxVpInsn *in = &G.ucode[i];

		target[i] = -1;
		if(in->scaOp == RSX_SCA_BRB || in->scaOp == RSX_SCA_CAL || in->scaOp == RSX_SCA_RET ||
		   in->scaOp == RSX_SCA_PUSHA || in->scaOp == RSX_SCA_POPA) {
			free(target);
			return 0;
		}
	}
	for(i = 0; i < n && resolved; i++)
		target[i] = G.ucode[i].target;
	for(k = 0; k < G.nfixes && !resolved; k++) {
		i = G.fixes[k].insn;
		if(i >= 0 && i < n)
			target[i] = G.labelInsn[G.fixes[k].label];
	}
	for(i = 0; i < n; i++)
		if(G.ucode[i].scaOp == RSX_SCA_BRI && (target[i] < 0 || target[i] > n)) {
			free(target);
			return 0;
		}
	memset(live, 0, (n + 1) * 4 * sizeof(unsigned long long));
	do {
		changed = 0;
		for(i = n - 1; i >= 0; i--) {
			const RsxVpInsn *in = &G.ucode[i];
			unsigned long long out[4];

			for(c = 0; c < 4; c++) {
				out[c] = 0;
				if(in->scaOp != RSX_SCA_BRI || in->cond != RSX_COND_TR)
					out[c] |= live[(i + 1) * 4 + c];
				if(in->scaOp == RSX_SCA_BRI) {
					out[c] |= live[target[i] * 4 + c];
					back |= target[i] <= i;
				}
			}
			VpLiveBefore(in, out);
			for(c = 0; c < 4; c++)
				if(out[c] != live[i * 4 + c]) {
					live[i * 4 + c] = out[c];
					changed = 1;
				}
		}
	} while(changed && back);		/* (once is all without a branch back) */
	free(target);
	return 1;
}

/* The code's state, to go back to (VpReallocate with branches). */
typedef struct VpSnapshot { RsxVpInsn *code; int *uline, nucode, ninsns, nlines, *labelInsn, *fixInsn; char **lines; } VpSnapshot;

static void VpTakeSnapshot(VpSnapshot *sn)
{
	int i;

	sn->nucode = G.nucode;
	sn->ninsns = G.ninsns;
	sn->nlines = G.nlines;
	sn->code = (RsxVpInsn *) malloc((G.nucode + 1) * sizeof(RsxVpInsn));
	memcpy(sn->code, G.ucode, G.nucode * sizeof(RsxVpInsn));
	sn->uline = (int *) malloc((G.nucode + 1) * sizeof(int));
	memcpy(sn->uline, G.uline, G.nucode * sizeof(int));
	sn->lines = (char **) malloc((G.nlines + 1) * sizeof(char *));
	for(i = 0; i < G.nlines; i++)
		sn->lines[i] = strdup(G.lines[i]);
	sn->labelInsn = (int *) malloc((G.nlabels + 1) * sizeof(int));
	memcpy(sn->labelInsn, G.labelInsn, G.nlabels * sizeof(int));
	sn->fixInsn = (int *) malloc((G.nfixes + 1) * sizeof(int));
	for(i = 0; i < G.nfixes; i++)
		sn->fixInsn[i] = G.fixes[i].insn;
}

/* Back to the snapshot (restore), or just let it go; frees it. */
static void VpEndSnapshot(VpSnapshot *sn, int restore)
{
	int i;

	if(restore) {
		memcpy(G.ucode, sn->code, sn->nucode * sizeof(RsxVpInsn));
		memcpy(G.uline, sn->uline, sn->nucode * sizeof(int));
		G.nucode = sn->nucode;
		G.ninsns = sn->ninsns;
		for(i = 0; i < G.nlines; i++)
			free(G.lines[i]);
		memcpy(G.lines, sn->lines, sn->nlines * sizeof(char *));
		G.nlines = sn->nlines;
		memcpy(G.labelInsn, sn->labelInsn, G.nlabels * sizeof(int));
		for(i = 0; i < G.nfixes; i++)
			G.fixes[i].insn = sn->fixInsn[i];
	} else {
		for(i = 0; i < sn->nlines; i++)
			free(sn->lines[i]);
	}
	free(sn->code);
	free(sn->uline);
	free(sn->lines);
	free(sn->labelInsn);
	free(sn->fixInsn);
}

/* The instructions the code takes once PairUnits has paired the units (on a copy). */
static int VpPairedCount(void)
{
	RsxVpInsn *code = (RsxVpInsn *) malloc((G.nucode + 1) * sizeof(RsxVpInsn));
	int *uline = (int *) malloc((G.nucode + 1) * sizeof(int)), n = G.nucode, k, count;

	memcpy(code, G.ucode, n * sizeof(RsxVpInsn));
	memcpy(uline, G.uline, n * sizeof(int));
	for(k = 0; k < G.nfixes; k++)
		if(G.fixes[k].insn >= 0 && G.fixes[k].insn < n)
			G.ucode[G.fixes[k].insn].target = G.labelInsn[G.fixes[k].label];
	PairUnits();
	count = G.nucode;
	memcpy(G.ucode, code, n * sizeof(RsxVpInsn));
	memcpy(G.uline, uline, n * sizeof(int));
	G.nucode = n;
	free(code);
	free(uline);
	return count;
}

/* The instructions the block around the stretch [a, b) takes once PairUnits has paired its units: units
   pair within a block, so that is all that differs between two versions of the stretch. */
static int VpPairedBlock(int a, int b)
{
	RsxVpInsn *code = G.ucode;
	int *uline = G.uline, n = G.nucode, k, count;
	char *target = (char *) calloc(n + 1, 1);

	for(k = 0; k < G.nfixes; k++)
		if(G.fixes[k].insn >= 0 && G.fixes[k].insn < n && G.labelInsn[G.fixes[k].label] >= 0 &&
		   G.labelInsn[G.fixes[k].label] <= n)
			target[G.labelInsn[G.fixes[k].label]] = 1;
	for(; a > 0 && !target[a] && !VpBranchInsn(&code[a - 1]); a--)
		;
	for(; b < n && !target[b] && !VpBranchInsn(&code[b]); b++)
		;
	free(target);
	if(b <= a)
		return 0;
	G.nucode = b - a;
	G.ucode = (RsxVpInsn *) malloc((b - a) * sizeof(RsxVpInsn));
	G.uline = (int *) malloc((b - a + 1) * sizeof(int));
	memcpy(G.ucode, code + a, (b - a) * sizeof(RsxVpInsn));
	memcpy(G.uline, uline + a, (b - a) * sizeof(int));
	PairUnits();
	count = G.nucode;
	free(G.ucode);
	free(G.uline);
	G.ucode = code;
	G.uline = uline;
	G.nucode = n;
	return count;
}

/* Temps from limit up that only the stretch [a, b) uses (moved there by VpSplitStretchValues and
   left by the colouring) go to the lowest temp the stretch does not mention and that is not
   reserved (live into or out of it). */
static void VpLowerStretchTemps(int a, int b, TempMask reserved, int limit)
{
	TempMask used = 0;
	int i, k, f, x;

	for(i = a; i < b; i++) {
		const RsxVpInsn *in = &G.ucode[i];

		for(f = 0; f < 48; f++)
			if(VpTempWriteMask(in, f))
				used |= TBIT(f);
		for(k = 0; k < 3; k++)
			if((RsxVpSlots(in) >> k) & 1 && in->src[k].type == RSX_SRC_TEMP)
				used |= TBIT(in->src[k].index);
	}
	for(f = limit; f < 48; f++) {
		if(!((used >> f) & 1))
			continue;
		for(x = 0; x < limit && (((used | reserved) >> x) & 1); x++)
			;
		if(x >= limit)
			break;
		used |= TBIT(x);
		for(i = a; i < b; i++) {
			RsxVpInsn *in = &G.ucode[i];

			for(k = 0; k < 3; k++)
				if((RsxVpSlots(in) >> k) & 1 && in->src[k].type == RSX_SRC_TEMP && in->src[k].index == f) {
					in->src[k].index = x;
					VpSetLineSrc(i, k);
				}
			if(in->vecOp != RSX_VEC_NOP && in->vecOp != RSX_VEC_ARL && in->vecOp != RSX_VEC_ARR &&
			   in->vecOp != RSX_VEC_ARA && in->vec.temp == f) {
				in->vec.temp = x;
				VpSetLineDstReg(i, x);
			}
			if(in->scaOp != RSX_SCA_NOP && in->sca.temp == f) {
				in->sca.temp = x;
				VpSetLineDstReg(i, x);
			}
		}
	}
}

/* Reallocates the stretch [a, b) with the given temps reserved (their values that do not
   live outside moved away first, by live, the elements live before each instruction); sn
   holds the code before. Returns the instructions its block then takes paired, -1 if not reallocated. */
static int VpTryStretch(int a, int b, TempMask reserved, const unsigned long long *live, TempMask base, TempMask liveMask,
						VpSnapshot *sn)
{
	static const unsigned long long all[4] = { ~0ULL, ~0ULL, ~0ULL, ~0ULL };
	int fresh = VpTempsUsed(), limit = fresh, n0 = G.nucode;

	VpTakeSnapshot(sn);
	VpSplitStretchValues(a, b, reserved, live ? live + b * 4 : all, &fresh);
	G.reserved = base | reserved;
	FpReallocKept = 0;
	VpReallocateRange(a, b);
	G.reserved = base;
	if(FpReallocKept)
		VpLowerStretchTemps(a, b - (n0 - G.nucode), liveMask, limit);
	return FpReallocKept ? VpPairedBlock(a, b - (n0 - G.nucode)) : -1;
}

/*
 * VpReallocateRange on the whole program; with branches, on each straight stretch between them
 * and their labels, from the last stretch back so that earlier ones keep their places. The temps
 * whose values may live into or out of a stretch (VpTempLiveness) stay where they are (reserved),
 * or else every temp other code mentions (fewer moves, which can leave the units pairing better);
 * a stretch takes whichever pairs into fewer instructions (VpPairedBlock), within 32 temps or as
 * many as the program had, and stays as it was unless that is fewer than before (or as many in
 * fewer temps). Values of reserved temps that live only in the stretch move to temps of their own
 * first (VpSplitStretchValues), and back down after (VpLowerStretchTemps).
 */
static void VpReallocate(void)
{
	TempMask savedReserved = G.reserved;
	int i, l, any = 0, nseg = 0, start, *segA, *segB;
	char *label;

	for(i = 0; i < G.nucode; i++)
		any |= VpBranchInsn(&G.ucode[i]);
	if(!any) {
		VpReallocateRange(0, G.nucode);
		return;
	}
	label = (char *) calloc(G.nucode + 1, 1);
	for(l = 0; l < G.nlabels; l++)
		if(G.labelInsn[l] >= 0 && G.labelInsn[l] <= G.nucode)
			label[G.labelInsn[l]] = 1;
	segA = (int *) malloc((G.nucode + 1) * sizeof(int));
	segB = (int *) malloc((G.nucode + 1) * sizeof(int));
	for(i = 0, start = 0; i <= G.nucode; i++) {
		if(i == G.nucode || VpBranchInsn(&G.ucode[i]) || label[i]) {
			if(i - start >= 2) {
				segA[nseg] = start;
				segB[nseg++] = i;
			}
			start = i < G.nucode && VpBranchInsn(&G.ucode[i]) ? i + 1 : i;
		}
	}
	FpOutputsWhole = 1;
	while(nseg-- > 0) {
		int sa = segA[nseg], sb = segB[nseg], c, best, mode, bestMode = -1, cnt, bestRegs, regLimit, regs;
		VpSnapshot kept;
		unsigned long long *live = (unsigned long long *) malloc((G.nucode + 1) * 4 * sizeof(unsigned long long));
		TempMask liveMask = 0;

		if(!VpTempLiveness(live, 0)) {
			free(live);
			break;
		}
		for(c = 0; c < 4; c++)
			liveMask |= live[sa * 4 + c] | live[sb * 4 + c];
		best = VpPairedBlock(sa, sb);
		bestRegs = VpTempsUsed();
		regLimit = bestRegs > 32 ? bestRegs : 32;
		/* reserved: 0 the temps live into or out of the stretch, 1 every temp other code mentions
		   (fewer moves, which may pair better); the one the units pair best in, if better than
		   the code as it is (on a tie the first) */
		for(mode = 0; mode < 2; mode++) {
			VpSnapshot sn;
			int better;

			better = (cnt = VpTryStretch(sa, sb, mode ? VpTempsOutside(sa, sb) : liveMask, mode ? NULL : live, savedReserved, liveMask, &sn)) >= 0 &&
			   (regs = VpTempsUsed()) <= regLimit && (cnt < best || (cnt == best && regs < bestRegs));
			if(better) {
				best = cnt;
				bestRegs = regs;
				if(bestMode >= 0)
					VpEndSnapshot(&kept, 0);
				VpTakeSnapshot(&kept);
				bestMode = mode;
			}
			VpEndSnapshot(&sn, 1);
		}
		if(bestMode >= 0)
			VpEndSnapshot(&kept, 1);
		free(live);
	}
	FpOutputsWhole = 0;
	G.reserved = savedReserved;
	free(label);
	free(segA);
	free(segB);
	G.maxTemp = VpTempsUsed();
}

/*
 * Vertex programs: scalars computed the same way joined into one instruction. "MUL R3.x, v[0].x,
 * v[0].x; ... MUL R4.x, v[0].x, v[0].y" becomes "MUL R3.xy, v[0].x, v[0].xy" where the second's
 * value goes to a free element of the first's register, and what read it reads it there (as the
 * reference compiler computes a Bezier patch's weights, "MUL R13.xyz, v[0].yxxy, v[0].yxyy"). Code
 * generation computes one scalar at a time, each in a temp of its own. Two instructions of one
 * straight-line program, both of the vector unit alone, an operation done per element, writing
 * a temp only and not the condition register; the second writes one element, reads what the
 * first reads in each source (the same register, sign and absolute value; another element of it
 * may be read), and nothing from the first to it writes what it reads. Every instruction reading
 * its value reads only that element of its register in that source. The element taken in the
 * first's register holds nothing from the first to the last reader, nor a value read after it.
 */
static int VpPerElementOp(int op)
{
	switch(op) {
	case RSX_VEC_MOV: case RSX_VEC_MUL: case RSX_VEC_ADD: case RSX_VEC_MAD: case RSX_VEC_MIN: case RSX_VEC_MAX:
	case RSX_VEC_SLT: case RSX_VEC_SGE: case RSX_VEC_SEQ: case RSX_VEC_SGT: case RSX_VEC_SLE: case RSX_VEC_SNE:
	case RSX_VEC_FRC: case RSX_VEC_FLR: case RSX_VEC_SSG:
		return 1;
	default:
		return 0;
	}
}

/* The elements of its register source slot reads (vector unit alone, or scalar unit alone). */
static int VpSrcComps(const RsxVpInsn *in, int slot)
{
	int pos = 15, c, m = 0;

	if(!(RsxVpSlots(in) & (1 << slot)))
		return 0;
	if(in->scaOp == RSX_SCA_NOP) {
		if(VpPerElementOp(in->vecOp))
			pos = in->vec.mask;
		else if(in->vecOp == RSX_VEC_DP3 || (in->vecOp == RSX_VEC_DPH && slot == 0))
			pos = 7;
	}
	for(c = 0; c < 4; c++)
		if((pos >> c) & 1)
			m |= 1 << (in->src[slot].swz[c] & 3);
	return m;
}

/* Does instruction t read element c of temp r (in any slot)? */
static int VpReadsTemp(const RsxVpInsn *in, int r, int c)
{
	int k;

	for(k = 0; k < 3; k++)
		if(in->src[k].type == RSX_SRC_TEMP && in->src[k].index == r && ((VpSrcComps(in, k) >> c) & 1))
			return 1;
	return 0;
}

static int VpWritesTemp(const RsxVpInsn *in, int r, int c)
{
	if(in->vecOp != RSX_VEC_NOP && in->vecOp != RSX_VEC_ARL && in->vecOp != RSX_VEC_ARR && in->vecOp != RSX_VEC_ARA &&
	   in->vec.temp == r && ((in->vec.mask >> c) & 1))
		return 1;
	return in->scaOp != RSX_SCA_NOP && in->sca.temp == r && ((in->sca.mask >> c) & 1);
}

/* The listing operand k (0 the destination) of instruction i's line: start and end. */
static int VpLineOperand(int i, int k, char **a, char **b)
{
	char *line = G.lines[G.uline[i]], *p;
	int t;

	if(!(p = strchr(line, ' ')))
		return 0;
	while(*p == ' ')
		p++;
	for(t = 0; t < k; t++) {
		if(!(p = strstr(p, ", ")))
			return 0;
		p += 2;
	}
	*a = p;
	for(*b = p; **b && **b != ',' && **b != ';' && (k || **b != '('); (*b)++)
		;
	return 1;
}

static void VpLineReplace(int i, const char *a, const char *b, const char *text)
{
	char *line = G.lines[G.uline[i]], buf[256];

	snprintf(buf, sizeof(buf), "%.*s%s%s", (int) (a - line), line, text, b);
	free(G.lines[G.uline[i]]);
	G.lines[G.uline[i]] = strdup(buf);
}

/* Rewrites the text of source slot of instruction i: a temp's register, any source's swizzle. */
static void VpSetLineSrc(int i, int slot)
{
	const RsxVpInsn *in = &G.ucode[i];
	const RsxVpSrc *s = &in->src[slot];
	char *a, *b, *p, *q, name[64], swz[8], text[96];
	int k, t, slots = RsxVpSlots(in);

	for(k = 1, t = 0; t < slot; t++)
		if((slots >> t) & 1)
			k++;
	if(!VpLineOperand(i, k, &a, &b))
		return;
	p = a;
	while(*p == '-' || *p == '|')
		p++;
	if(s->type == RSX_SRC_TEMP) {
		snprintf(name, sizeof(name), "R%d", s->index);
	} else {
		q = strchr(p, ']');
		if(!q || q >= b)
			return;
		snprintf(name, sizeof(name), "%.*s", (int) (q + 1 - p), p);
	}
	SwizzleText(swz, s->swz);
	if(s->abs)
		snprintf(text, sizeof(text), "%s|%s%s|", s->neg ? "-" : "", name, swz);
	else
		snprintf(text, sizeof(text), "%s%s%s", s->neg ? "-" : "", name, swz);
	VpLineReplace(i, a, b, text);
}

static void VpSetLineTempDst(int i)
{
	const RsxVpInsn *in = &G.ucode[i];
	char *a, *b, text[16];
	int c, k;

	if(!VpLineOperand(i, 0, &a, &b))
		return;
	k = snprintf(text, sizeof(text), "R%d", in->vec.temp);
	if(in->vec.mask != 15) {
		text[k++] = '.';
		for(c = 0; c < 4; c++)
			if((in->vec.mask >> c) & 1)
				text[k++] = "xyzw"[c];
		text[k] = '\0';
	}
	VpLineReplace(i, a, b, text);
}

/* Removes instruction j and its listing line. */
static void VpRemoveInsn(int j)
{
	int i, l = G.uline[j];

	free(G.lines[l]);
	memmove(&G.lines[l], &G.lines[l + 1], (G.nlines - l - 1) * sizeof(char *));
	G.nlines--;
	memmove(&G.ucode[j], &G.ucode[j + 1], (G.nucode - j - 1) * sizeof(RsxVpInsn));
	memmove(&G.uline[j], &G.uline[j + 1], (G.nucode - j - 1) * sizeof(int));
	G.nucode--;
	G.ninsns--;
	for(i = 0; i < G.nucode; i++)
		if(G.uline[i] > l)
			G.uline[i]--;
	for(i = 0; i < G.nlabels; i++)
		if(G.labelInsn[i] > j)
			G.labelInsn[i]--;
	for(i = 0; i < G.nfixes; i++)
		if(G.fixes[i].insn > j)
			G.fixes[i].insn--;
}

static int VpJoinCandidate(const RsxVpInsn *in)
{
	return in->scaOp == RSX_SCA_NOP && VpPerElementOp(in->vecOp) && in->vec.temp >= 0 && in->vec.temp < 32 &&
		   in->vec.out == RSX_VP_NO_REG && !in->ccTest && !in->ccUpdate && in->vec.mask;
}

/*
 * "MUL R1.y, c[7].y, R0.x; MUL R1.z, c[7].z, R0.x;": j computes other elements of the register i
 * writes, from the same registers. One instruction where i is, or where j is; the elements stay
 * where they are, so nothing else changes.
 */
static int VpJoinInPlace(int i, int j)
{
	RsxVpInsn *c = G.ucode, *x = &c[i], *y = &c[j], m;
	int slots = RsxVpSlots(x), k, t, e, swap, at, have[4];
	VpUse rx, wx, ry, wy, r, w;

	if(!VpJoinCandidate(y) || y->vecOp != x->vecOp || y->sat != x->sat || y->vec.temp != x->vec.temp ||
	   (y->vec.mask & x->vec.mask) || RsxVpSlots(y) != slots)
		return 0;
	for(swap = 0; swap < (x->vecOp == RSX_VEC_MUL || x->vecOp == RSX_VEC_ADD ? 2 : 1); swap++) {
		int other = x->vecOp == RSX_VEC_ADD ? 2 : 1;	/* (ADD reads the slots 0 and 2) */

		m = *y;
		if(swap) {
			m.src[0] = y->src[other];
			m.src[other] = y->src[0];
		}
		for(k = 0; k < 3; k++) {
			const RsxVpSrc *a = &x->src[k], *b = &m.src[k];

			if(((slots >> k) & 1) &&
			   (a->type != b->type || a->index != b->index || a->neg != b->neg || a->abs != b->abs || a->rel != b->rel ||
				(a->rel && (a->addrReg != b->addrReg || a->addrSwz != b->addrSwz))))
				break;
		}
		if(k == 3)
			break;
	}
	if(swap == (x->vecOp == RSX_VEC_MUL || x->vecOp == RSX_VEC_ADD ? 2 : 1))
		return 0;
	VpUses(x, &rx, &wx);
	VpUses(y, &ry, &wy);
	if(UsesMeet(&wx, &ry))
		return 0;				/* j reads what i computes */
	/* where i is: j's sources and elements are the same there; where j is: i's */
	for(at = i, t = i + 1; t < j && at == i; t++) {
		VpUses(&c[t], &r, &w);
		if(VpDepends(&r, &w, &ry, &wy))
			at = j;
	}
	for(t = i + 1; t < j && at == j; t++) {
		VpUses(&c[t], &r, &w);
		if(VpDepends(&rx, &wx, &r, &w))
			return 0;
	}
	for(e = 0; e < 4; e++) {
		if((y->vec.mask >> e) & 1) {
			for(k = 0; k < 3; k++)
				x->src[k].swz[e] = m.src[k].swz[e];
		}
		have[e] = ((x->vec.mask | y->vec.mask) >> e) & 1;
	}
	x->vec.mask |= y->vec.mask;
	for(k = 0; k < 3; k++)
		if((slots >> k) & 1)
			FillUnwritten(x->src[k].swz, have);
	if(at == j)
		*y = *x;
	VpSetLineTempDst(at);
	for(k = 0; k < 3; k++)
		if((slots >> k) & 1)
			VpSetLineSrc(at, k);
	VpRemoveInsn(at == j ? i : j);
	return 1;
}

static int VpJoinInto(int i, int j, int n, const unsigned long long *liveEnd)
{
	RsxVpInsn *c = G.ucode, *x = &c[i], *y = &c[j];
	int slots = RsxVpSlots(x), k, t, cy, ry = y->vec.temp, rx = x->vec.temp, cn, last = -1, end = n;
	int *rdT = NULL, *rdK = NULL, nrd = 0;
	VpUse ry_rd, w, dummy;

	if(!VpJoinCandidate(y) || y->vecOp != x->vecOp || y->sat != x->sat || RsxVpSlots(y) != slots ||
	   (y->vec.mask & (y->vec.mask - 1)))
		return 0;
	for(cy = 0; !((y->vec.mask >> cy) & 1); cy++)
		;
	for(k = 0; k < 3; k++) {
		const RsxVpSrc *a = &x->src[k], *b = &y->src[k];

		if(!((slots >> k) & 1))
			continue;
		if(a->type != b->type || a->index != b->index || a->neg != b->neg || a->abs != b->abs || a->rel != b->rel ||
		   (a->rel && (a->addrReg != b->addrReg || a->addrSwz != b->addrSwz)))
			return 0;
	}
	/* what y reads holds the same from i to j */
	memset(&ry_rd, 0, sizeof(ry_rd));
	for(k = 0; k < 3; k++)
		if(y->src[k].type == RSX_SRC_TEMP)
			UseTemp(&ry_rd, y->src[k].index, VpSrcComps(y, k));
		else if(((slots >> k) & 1) && y->src[k].type == RSX_SRC_CONST && y->src[k].rel)
			ry_rd.m |= 1u << ((y->src[k].addrReg & 1) * 4 + (y->src[k].addrSwz & 3));
	for(t = i; t < j; t++) {
		VpUses(&c[t], &dummy, &w);
		if(UsesMeet(&w, &ry_rd))
			return 0;
	}
	/* y's readers: up to the next write of its element */
	rdT = (int *) malloc((size_t) (n + 1) * 3 * sizeof(int));
	rdK = (int *) malloc((size_t) (n + 1) * 3 * sizeof(int));
	for(t = j + 1; t < n; t++) {
		for(k = 0; k < 3; k++) {
			int m;

			if(c[t].src[k].type != RSX_SRC_TEMP || c[t].src[k].index != ry || !(((m = VpSrcComps(&c[t], k)) >> cy) & 1))
				continue;
			if(m != (1 << cy)) {		/* another element of its register read beside it */
				free(rdT);
				free(rdK);
				return 0;
			}
			rdT[nrd] = t;
			rdK[nrd++] = k;
			last = t;
		}
		if(VpWritesTemp(&c[t], ry, cy)) {
			if(c[t].ccTest) {
				nrd = 0;		/* written where a condition holds: the value lives on elsewhere */
				break;
			}
			end = t;
			break;
		}
	}
	if(!nrd || (end == n && liveEnd && ((liveEnd[cy] >> ry) & 1))) {
		free(rdT);
		free(rdK);
		return 0;			/* (or y's value may be read past the stretch) */
	}
	/* an element of x's register free from i to the last reader */
	for(cn = 0; cn < 4; cn++) {
		int ok = 1, r;

		if((x->vec.mask >> cn) & 1)
			continue;
		for(t = i + 1; t < n && ok; t++) {
			if(t == j)
				continue;
			r = VpReadsTemp(&c[t], rx, cn);
			if(r && rx == ry && cn == cy && t > j && t <= end)
				r = 0;			/* y's own value read there: one of its readers */
			if(t <= last) {
				if(r || (VpWritesTemp(&c[t], rx, cn) && !(rx == ry && cn == cy && t == end)))
					ok = 0;
			} else {
				if(r)
					ok = 0;		/* a value written before i, read after: it lives across */
				if(VpWritesTemp(&c[t], rx, cn) && !c[t].ccTest)
					break;		/* (a conditional write leaves it where the condition fails) */
			}
		}
		if(ok && t >= n && liveEnd && ((liveEnd[cn] >> rx) & 1))
			ok = 0;			/* a value of that element may be read past the stretch */
		if(ok)
			break;
	}
	if(cn == 4) {
		free(rdT);
		free(rdK);
		return 0;
	}
	/* join */
	x->vec.mask |= 1 << cn;
	for(k = 0; k < 3; k++)
		if((slots >> k) & 1)
			x->src[k].swz[cn] = y->src[k].swz[cy];
	VpSetLineTempDst(i);
	for(k = 0; k < 3; k++)
		if((slots >> k) & 1)
			VpSetLineSrc(i, k);
	for(t = 0; t < nrd; t++) {
		RsxVpSrc *s = &c[rdT[t]].src[rdK[t]];
		int e;

		s->index = rx;
		for(e = 0; e < 4; e++)
			s->swz[e] = (unsigned char) cn;
		VpSetLineSrc(rdT[t], rdK[t]);
	}
	free(rdT);
	free(rdK);
	VpRemoveInsn(j);
	return 1;
}

static void CombineScalarsVp(void)
{
	int i, j, any = 1, branches = 0, n, nseg = 0, start, l, a, b;
	unsigned long long *live, liveEnd[4];
	int *segA, *segB;
	char *label;

	for(i = 0; i < G.nucode; i++) {
		const RsxVpInsn *in = &G.ucode[i];

		if(VpBranchInsn(in)) {
			branches = 1;
			continue;
		}
		if(G.uline[i] < 0 || (in->vecOp != RSX_VEC_NOP && in->scaOp != RSX_SCA_NOP))
			return;
	}
	if(!branches) {
		while(any) {
			any = 0;
			for(i = 0; i < G.nucode; i++) {
				for(j = i + 1; j < G.nucode && VpJoinCandidate(&G.ucode[i]); j++)
					if(VpJoinInPlace(i, j) || VpJoinInto(i, j, G.nucode, NULL)) {
						any = 1;
						j--;			/* the next instruction is now at j */
					}
			}
		}
		return;
	}
	/* with branches: in each straight stretch, values that do not live past it */
	n = G.nucode;
	live = (unsigned long long *) malloc((n + 1) * 4 * sizeof(unsigned long long));
	if(!VpTempLiveness(live, 0)) {
		free(live);
		return;
	}
	label = (char *) calloc(n + 1, 1);
	for(l = 0; l < G.nlabels; l++)
		if(G.labelInsn[l] >= 0 && G.labelInsn[l] <= n)
			label[G.labelInsn[l]] = 1;
	segA = (int *) malloc((n + 1) * sizeof(int));
	segB = (int *) malloc((n + 1) * sizeof(int));
	for(i = 0, start = 0; i <= n; i++) {
		if(i == n || VpBranchInsn(&G.ucode[i]) || label[i]) {
			if(i - start >= 2) {
				segA[nseg] = start;
				segB[nseg++] = i;
			}
			start = i < n && VpBranchInsn(&G.ucode[i]) ? i + 1 : i;
		}
	}
	while(nseg-- > 0) {
		a = segA[nseg];
		b = segB[nseg];
		memcpy(liveEnd, live + b * 4, sizeof(liveEnd));
		for(any = 1; any; ) {
			any = 0;
			for(i = a; i < b; i++) {
				for(j = i + 1; j < b && VpJoinCandidate(&G.ucode[i]); j++)
					if(VpJoinInPlace(i, j) || VpJoinInto(i, j, b, liveEnd)) {
						any = 1;
						b--;
						j--;
					}
			}
		}
	}
	free(live);
	free(label);
	free(segA);
	free(segB);
}

/*
 * "MOV R2.x, c[0].x; MOV R2.y, c[1].x; MOV R2.z, c[2].x; MOV R2.w, c[3].x; DP4 R1.x, R2, v[8];"
 * and the same of the elements y, z and w: mul(transpose(M), v) with the rows put together
 * element by element. The dots' results are the sum of M's rows, each times an element of v:
 * "MUL R1, v[8].x, c[0]; MAD R1, v[8].y, c[1], R1; ...", and the MOVs nothing else reads go.
 * The front end does this where a variable holds the transposed matrix and only products use it
 * (RewriteTransposedMul); here also with a row of it read, the variable assigned again, or the
 * matrix written after (the elements are followed through copies to where they still are).
 *
 * The dots, of one stretch without branches and labels, write different elements of one temp,
 * which nothing reads or writes between them, with the same v, unchanged up to the last of them,
 * where the products go. Element k of the other source is for each dot from the same register.
 * A program keeps the change where it gets shorter.
 */
typedef struct VpElement { int type, index, comp, at; } VpElement;	/* read by the MOV at */

#define VP_MAX_COPIES	6

/* Is temp r's element c, as read at instruction from, the same at instruction to? */
static int VpElementKept(int r, int c, int from, int to)
{
	int t;

	for(t = from; t < to; t++)
		if(VpWritesTemp(&G.ucode[t], r, c))
			return 0;
	return 1;
}

/* Where element c of temp r, as read by instruction at, was copied from: up to VP_MAX_COPIES places
   back through MOVs from instruction a on. */
static int VpCopiedFrom(int r, int c, int at, int a, VpElement *from)
{
	int n = 0, t;

	while(n < VP_MAX_COPIES) {
		const RsxVpInsn *in;

		for(t = at - 1; t >= a && !VpWritesTemp(&G.ucode[t], r, c); t--)
			;
		if(t < a)
			break;
		in = &G.ucode[t];
		if(!VpSingleWrite(in) || in->vecOp != RSX_VEC_MOV || in->sat || in->vec.temp != r || in->src[0].neg ||
		   in->src[0].abs || in->src[0].rel)
			break;
		from[n].type = in->src[0].type;
		from[n].index = in->src[0].index;
		from[n].comp = in->src[0].swz[c] & 3;
		from[n].at = t;
		n++;
		if(in->src[0].type != RSX_SRC_TEMP)
			break;
		r = in->src[0].index;
		c = in->src[0].swz[c] & 3;
		at = t;
	}
	return n;
}

static int VpDotOp(const RsxVpInsn *in)
{
	return (in->vecOp == RSX_VEC_DP4 || in->vecOp == RSX_VEC_DP3 || in->vecOp == RSX_VEC_DPH) && VpSingleWrite(in) &&
		   !in->sat && in->vec.temp != RSX_VP_NO_REG && !(in->vec.mask & (in->vec.mask - 1));
}

/* Puts instruction in, with its listing line, after instruction j. */
static void VpInsertInsn(int j, const RsxVpInsn *in, const char *line)
{
	int i, l = G.uline[j] + 1;

	if(G.nucode == G.maxucode) {
		G.maxucode *= 2;
		G.ucode = (RsxVpInsn *) realloc(G.ucode, G.maxucode * sizeof(RsxVpInsn));
		G.uline = (int *) realloc(G.uline, G.maxucode * sizeof(int));
	}
	if(G.nlines == G.maxlines) {
		G.maxlines *= 2;
		G.lines = (char **) realloc(G.lines, G.maxlines * sizeof(char *));
	}
	memmove(&G.lines[l + 1], &G.lines[l], (G.nlines - l) * sizeof(char *));
	G.lines[l] = strdup(line);
	G.nlines++;
	for(i = 0; i < G.nucode; i++)
		if(G.uline[i] >= l)
			G.uline[i]++;
	memmove(&G.ucode[j + 2], &G.ucode[j + 1], (G.nucode - j - 1) * sizeof(RsxVpInsn));
	memmove(&G.uline[j + 2], &G.uline[j + 1], (G.nucode - j - 1) * sizeof(int));
	G.ucode[j + 1] = *in;
	G.uline[j + 1] = l;
	G.nucode++;
	G.ninsns++;
	for(i = 0; i < G.nlabels; i++)
		if(G.labelInsn[i] > j)
			G.labelInsn[i]++;
	for(i = 0; i < G.nfixes; i++)
		if(G.fixes[i].insn > j)
			G.fixes[i].insn++;
}

/*
 * Instruction i, of one unit, writes only the elements in mask from now on: "MUL R0.xy, c[4].xyyy,
 * R0.xyyy" with R0.x not read after is "MUL R0.y, c[4].y, R0.y", and the RCP that computed R0.x
 * has no reader left.
 */
static void VpNarrowWrite(int i, int mask)
{
	RsxVpInsn *in = &G.ucode[i];
	int k, c, have[4];

	in->vec.mask = mask;
	VpSetLineTempDst(i);
	if(!VpPerElementOp(in->vecOp))
		return;
	for(c = 0; c < 4; c++)
		have[c] = (mask >> c) & 1;
	for(k = 0; k < 3; k++)
		if((RsxVpSlots(in) >> k) & 1) {
			FillUnwritten(in->src[k].swz, have);
			VpSetLineSrc(i, k);
		}
}

/* Removes instructions of one unit that only write a temp, elements nothing reads after (also
   where a condition holds: "MOV R4(GT.x), R8"); narrow: single such elements of a vector operation,
   too. Returns the instructions removed. */
static int VpRemoveDead(int narrow)
{
	unsigned long long *live, cur[4];
	int i, c, mask, any = 1, branches, n = G.nucode;

	while(any) {
		any = branches = 0;
		live = (unsigned long long *) malloc((G.nucode + 1) * 4 * sizeof(unsigned long long));
		if(VpTempLiveness(live, 0)) {
			memcpy(cur, live + G.nucode * 4, sizeof(cur));	/* what is live after instruction i */
			for(i = G.nucode - 1; i >= 0; i--) {
				const RsxVpInsn *in = &G.ucode[i];
				const RsxVpDst *d = in->vecOp != RSX_VEC_NOP ? &in->vec : &in->sca;

				if(VpBranchInsn(in)) {
					branches = 1;
					memcpy(cur, live + i * 4, sizeof(cur));
					continue;
				}
				if(G.uline[i] >= 0 && (in->vecOp != RSX_VEC_NOP) != (in->scaOp != RSX_SCA_NOP) && !in->ccUpdate &&
				   in->vecOp != RSX_VEC_ARL && in->vecOp != RSX_VEC_ARR && in->vecOp != RSX_VEC_ARA &&
				   d->temp != RSX_VP_NO_REG && d->temp < 48 && d->out == RSX_VP_NO_REG) {
					for(c = mask = 0; c < 4; c++)
						if((d->mask >> c) & 1 && (cur[c] >> d->temp) & 1)
							mask |= 1 << c;
					if(!mask) {
						VpRemoveInsn(i);
						any = 1;
						continue;
					}
					if(narrow && mask != d->mask && d == &in->vec && in->vecOp != RSX_VEC_TXL) {
						VpNarrowWrite(i, mask);
						any = 1;
					}
				}
				VpLiveBefore(&G.ucode[i], cur);
			}
		}
		free(live);
		any &= branches;			/* (without branches cur is exact: nothing is left) */
	}
	return n - G.nucode;
}

/* The dots from instruction i on, in the stretch [a, b), as products, if that is shorter: source
   slot vs is the vector. The first time, *first is the code before, and *changed set. */
static int VpTransposedDots(int i, int a, int b, int vs, VpSnapshot *first, int *changed)
{
	RsxVpInsn *c = G.ucode, add[4];
	const RsxVpSrc *v = &c[i].src[vs];
	int op = c[i].vecOp, r = c[i].vec.temp, ts = 1 - vs, dots = op == RSX_VEC_DP3 ? 3 : 4, terms = 3 + (op == RSX_VEC_DP4);
	int at[4], M = 0, n = 0, last = i, t, e, k, q, nadd = 0, l;
	VpElement from[4][VP_MAX_COPIES];
	int nfrom[4], one;
	VpSnapshot sn;
	char lines[4][256], vText[64], sText[64], *p, *end;

	if((op == RSX_VEC_DPH && vs) || v->rel || (v->type == RSX_SRC_TEMP && v->index == r))
		return 0;
	at[0] = at[1] = at[2] = at[3] = -1;
	for(t = i; t < b; t++) {
		const RsxVpInsn *in = &c[t];
		const RsxVpSrc *w = &in->src[vs], *s = &in->src[ts];
		int same = VpDotOp(in) && in->vecOp == op && in->vec.temp == r && !(in->vec.mask & M) && s->type == RSX_SRC_TEMP &&
				   !s->neg && !s->abs && w->type == v->type && w->index == v->index && w->neg == v->neg && w->abs == v->abs && !w->rel;

		for(k = 0; k < terms && same; k++)
			if(w->swz[k] != v->swz[k] ||
			   (v->type == RSX_SRC_TEMP && !VpElementKept(v->index, v->swz[k], i, t)))
				same = 0;
		/* the elements the dots before it wrote: nothing reads or writes them up to the last dot */
		for(e = 0, q = 0; e < 4; e++)
			if((M >> e) & 1 && (VpReadsTemp(in, r, e) || VpWritesTemp(in, r, e)))
				q = 1;
		if(q)
			break;
		if(same) {
			for(e = 0; !((in->vec.mask >> e) & 1); e++)
				;
			at[e] = last = t;
			M |= in->vec.mask;
			n++;
		}
	}
	if(n < 2)
		return 0;
	for(k = 0; k < dots; k++) {
		RsxVpSrc s;
		int found = 0;

		one = -1;
		for(e = 0; e < 4; e++) {
			const RsxVpSrc *x;

			if(at[e] < 0)
				continue;
			x = &c[at[e]].src[ts];
			nfrom[e] = VpCopiedFrom(x->index, x->swz[k] & 3, at[e], a, from[e]);
			if(!nfrom[e])
				return 0;
			if(one < 0)
				one = e;
		}
		/* a register each dot's element k comes from, still the same at the last dot: the last found,
		   a constant or an input where they lead to one */
		for(q = nfrom[one] - 1; q >= 0 && !found; q--) {
			const VpElement *f = &from[one][q];

			if((f->type == RSX_SRC_TEMP && f->index == r) || (f->type != RSX_SRC_TEMP && f->type == v->type && f->index != v->index))
				continue;
			s = RsxVpMakeSrc(f->type, f->index);
			for(e = 0, found = 1; e < 4 && found; e++) {
				if(at[e] < 0)
					continue;
				for(l = nfrom[e] - 1; l >= 0; l--)
					if(from[e][l].type == f->type && from[e][l].index == f->index &&
					   (f->type != RSX_SRC_TEMP || VpElementKept(f->index, from[e][l].comp, from[e][l].at, last)))
						break;
				if(l < 0)
					found = 0;
				else
					s.swz[e] = (unsigned char) from[e][l].comp;
			}
			if(found) {
				if(!VpLineOperand(f->at, 1, &p, &end) || end - p >= (int) sizeof(sText))
					return 0;
				snprintf(sText, sizeof(sText), "%.*s", (int) (end - p), p);
			}
		}
		if(!found)
			return 0;
		for(e = 0, l = one; e < 4; e++) {
			if(at[e] >= 0)
				l = e;
			else
				s.swz[e] = s.swz[l];
		}
		if(!VpLineOperand(i, vs + 1, &p, &end) || end - p >= (int) sizeof(vText))
			return 0;
		snprintf(vText, sizeof(vText), "%.*s", (int) (end - p), p);
		RsxVpInitInsn(&add[nadd]);
		add[nadd].vec.temp = r;
		add[nadd].vec.mask = M;
		if(k < terms) {
			add[nadd].vecOp = k ? RSX_VEC_MAD : RSX_VEC_MUL;
			add[nadd].src[0] = *v;
			memset(add[nadd].src[0].swz, v->swz[k], 4);
			add[nadd].src[1] = s;
			snprintf(lines[nadd], sizeof(lines[0]), "%s     R%d, %s, %s%s;", k ? "MAD" : "MUL", r, vText, sText, k ? ", R0" : "");
		} else {				/* DPH: the fourth times 1 */
			add[nadd].vecOp = RSX_VEC_ADD;
			add[nadd].src[0] = s;
			snprintf(lines[nadd], sizeof(lines[0]), "ADD     R%d, %s, R0;", r, sText);
		}
		if(k) {
			add[nadd].src[2] = RsxVpMakeSrc(RSX_SRC_TEMP, r);
			for(e = 0, l = one; e < 4; e++) {
				if(at[e] >= 0)
					l = e;
				add[nadd].src[2].swz[e] = (unsigned char) l;
			}
		}
		nadd++;
	}
	VpTakeSnapshot(&sn);
	for(k = nadd - 1; k >= 0; k--) {
		VpInsertInsn(last, &add[k], lines[k]);
		VpSetLineTempDst(last + 1);
		for(q = 0; q < 3; q++)
			if((RsxVpSlots(&add[k]) >> q) & 1)
				VpSetLineSrc(last + 1, q);
	}
	for(t = last; t >= i; t--)
		if(t == at[0] || t == at[1] || t == at[2] || t == at[3])
			VpRemoveInsn(t);
	VpRemoveDead(0);
	k = G.nucode < sn.nucode;
	if(k && !*changed) {
		*first = sn;
		*changed = 1;
	} else {
		VpEndSnapshot(&sn, !k);
	}
	return k;
}

/* Returns whether it changed the code, which *first then has as it was. */
static int TransposedDotsVp(VpSnapshot *first)
{
	int i, l, a, b, n, vs, any = 1, changed = 0;

	for(i = 0; i < G.nucode; i++)
		if(G.uline[i] < 0 || G.ucode[i].scaOp == RSX_SCA_CAL || G.ucode[i].scaOp == RSX_SCA_RET || G.ucode[i].scaOp == RSX_SCA_BRB)
			return 0;
	while(any) {
		any = 0;
		for(i = 0; i < G.nucode && !any; i++) {
			if(!VpDotOp(&G.ucode[i]))
				continue;
			/* its stretch */
			for(a = i, b = G.nucode, l = 0; l < G.nlabels; l++)
				if(G.labelInsn[l] > i && G.labelInsn[l] < b)
					b = G.labelInsn[l];
			for(n = i + 1; n < b; n++)
				if(VpBranchInsn(&G.ucode[n]))
					b = n;
			for(; a > 0 && !VpBranchInsn(&G.ucode[a - 1]); a--) {
				for(l = 0; l < G.nlabels && G.labelInsn[l] != a; l++)
					;
				if(l < G.nlabels)
					break;
			}
			for(vs = 0; vs < 2 && !any; vs++)
				any = G.ucode[i].src[1 - vs].type == RSX_SRC_TEMP && VpTransposedDots(i, a, b, vs, first, &changed);
		}
	}
	return changed;
}

/*
 * Vertex programs: values computed again. In a straight stretch each element an instruction writes
 * to a temp gets a number, the same for the same operation on elements of the same numbers (the two
 * factors or summands either way round, a sign kept beside the number; what is written where a
 * condition holds: by the condition, the old and the new value). A source whose elements are all in
 * another register already, one that holds them until then, reads them there; what nothing reads
 * then goes. "RCP R1.x, c[0].x; ... RCP R4.y, c[0].x; MUL R5, R4.y, ..." thus reads R1.x, although
 * the elements differ (ReallocateTemps shares equal instructions only), and a selection by the same
 * comparison of the same values is made once. A comparison setting only the condition register goes
 * where the register holds its result; elements of it the program does not use keep others.
 *
 * For the registers a value is reused in not to be written in between, every group of values
 * that have to be in one register gets a register of its own, up to VP_SHARE_TEMPS: the
 * reallocation after it packs them (VpReallocate).
 */
enum { VP_SHARE_TEMPS = 48 };

typedef struct VpValue {
	int id, neg;				/* its number, and whether it is the negative of that */
	int at;						/* the instruction writing it (a - 1: from before the stretch) */
	int next;					/* the value written over it in the same register element, or -1 */
	int older;					/* an earlier value with the same number, or -1 */
	int newer;					/* the next one with it */
	int web;					/* values that have to be in one register (parent) */
	int used, last;				/* read by an instruction that stays; the last one reading it */
	unsigned char reg, comp;
	char pinned;				/* other code writes or reads it: its group keeps its register (at the group's first) */
} VpValue;

typedef struct VpShare {
	int a, b;					/* the stretch */
	int nv, nkeys, maxKeys, nid, *hash, hashSize;
	VpValue *v;
	int *def;					/* [i * 4 + c]: the value instruction i writes to element c */
	int *old;					/* and the one it writes over, where a condition holds */
	int *src;					/* [i * 12 + slot * 4 + p]: the value position p of a source reads, or -1 */
	int *orig;					/* src as it was */
	char *flip;					/* [i * 3 + slot]: the source reads the negative */
	int (*key)[14];				/* 13 words and the number */
	int *first, *lastOf;		/* [number]: the first and the last value with it */
} VpShare;

/* The positions of source slot that instruction in (one unit) reads. */
static int VpReadPositions(const RsxVpInsn *in, int slot)
{
	if(!((RsxVpSlots(in) >> slot) & 1))
		return 0;
	if(in->scaOp != RSX_SCA_NOP)
		return in->scaOp == RSX_SCA_LIT ? 15 : 1;
	if(VpPerElementOp(in->vecOp))
		return in->vec.mask;
	return in->vecOp == RSX_VEC_DP3 || (in->vecOp == RSX_VEC_DPH && slot == 0) ? 7 : 15;
}

static int VpWebOf(VpShare *s, int x)
{
	while(s->v[x].web != x)
		x = s->v[x].web = s->v[s->v[x].web].web;
	return x;
}

static void VpWebJoin(VpShare *s, int x, int y)
{
	x = VpWebOf(s, x);
	y = VpWebOf(s, y);
	if(x < y)
		s->v[y].web = x;
	else
		s->v[x].web = y;
}

/* The number of what key says. */
static int VpNumber(VpShare *s, const int *key)
{
	unsigned int h = 2166136261u;
	int k;

	for(k = 0; k < 13; k++)
		h = (h ^ (unsigned int) key[k]) * 16777619u;
	for(h &= s->hashSize - 1; s->hash[h] >= 0; h = (h + 1) & (s->hashSize - 1))
		if(!memcmp(s->key[s->hash[h]], key, 13 * sizeof(int)))
			return s->key[s->hash[h]][13];
	if(s->nkeys == s->maxKeys)
		return s->nid++;		/* (as if new: not met, the table is large enough) */
	memcpy(s->key[s->nkeys], key, 13 * sizeof(int));
	s->hash[h] = s->nkeys;
	return s->key[s->nkeys++][13] = s->nid++;
}

/* The number of element comp of a constant or an input; of a literal by its value. */
static int VpRegisterNumber(VpShare *s, const RsxVpSrc *src, int comp, int *neg)
{
	int key[13] = { 0 }, p = src->index - G.firstConst;

	*neg = 0;
	if(src->type == RSX_SRC_CONST && src->rel)
		return s->nid++;
	key[0] = src->type == RSX_SRC_CONST ? -1 : -2;
	key[1] = src->index;
	key[2] = comp;
	if(src->type == RSX_SRC_CONST && p >= 0 && p < G.npool && comp < G.pool[p].n) {
		float f = G.pool[p].v[comp];

		if(f < 0) {
			f = -f;
			*neg = 1;
		}
		key[0] = -3;
		key[2] = 0;
		memcpy(&key[1], &f, sizeof(float));
	}
	return VpNumber(s, key);
}

static void VpSetNumber(VpShare *s, int x, int id, int neg)
{
	VpValue *v = &s->v[x];

	v->id = id;
	v->neg = neg;
	v->older = v->newer = -1;
}

/* The number of element c of what instruction in computes, from the numbers of its sources. */
static int VpComputedNumber(VpShare *s, const RsxVpInsn *in, int c, int (*id)[4], int (*neg)[4], int *sign)
{
	int key[13] = { 0 }, slots = RsxVpSlots(in), k, p, n = 1, each = in->scaOp == RSX_SCA_NOP && VpPerElementOp(in->vecOp), t;

	*sign = 0;
	if(in->vecOp == RSX_VEC_MOV && !in->sat && in->scaOp == RSX_SCA_NOP && !in->src[0].abs) {
		*sign = neg[0][c];
		return id[0][c];
	}
	key[0] = in->vecOp | in->scaOp << 8 | (in->sat ? 1 << 16 : 0);
	/* what does not give the same in all elements it writes */
	if(!each && !(in->scaOp != RSX_SCA_NOP ? in->scaOp != RSX_SCA_LIT && in->scaOp != RSX_SCA_EXP && in->scaOp != RSX_SCA_LOG :
				  in->vecOp == RSX_VEC_DP3 || in->vecOp == RSX_VEC_DP4 || in->vecOp == RSX_VEC_DPH))
		key[0] |= (c + 1) << 20;
	for(k = 0; k < 3; k++) {
		if(!((slots >> k) & 1))
			continue;
		for(p = 0; p < 4; p++) {
			if(each ? p != c : !((VpReadPositions(in, k) >> p) & 1))
				continue;
			key[n++] = id[k][p] * 4 + (in->src[k].abs ? 2 : 0) + neg[k][p];
		}
	}
	if(each && (in->vecOp == RSX_VEC_MUL || in->vecOp == RSX_VEC_MAD)) {
		/* a product: its sign apart, the factors in order */
		t = (key[1] ^ key[2]) & 1;
		key[1] &= ~1;
		key[2] &= ~1;
		if(in->vecOp == RSX_VEC_MUL && !in->sat)
			*sign = t;
		else
			key[4] = t;
	}
	if(each && key[1] > key[2] && (in->vecOp == RSX_VEC_MUL || in->vecOp == RSX_VEC_MAD || in->vecOp == RSX_VEC_ADD ||
								   in->vecOp == RSX_VEC_MIN || in->vecOp == RSX_VEC_MAX || in->vecOp == RSX_VEC_SEQ || in->vecOp == RSX_VEC_SNE)) {
		t = key[1];
		key[1] = key[2];
		key[2] = t;
	}
	return VpNumber(s, key);
}

/* Does value x still stand in its register when instruction j reads? */
static int VpStillThere(VpShare *s, int x, int j)
{
	int web = VpWebOf(s, x), y;

	if(s->v[x].at >= j)
		return 0;
	for(y = s->v[x].next; y >= 0 && s->v[y].at < j; y = s->v[y].next)
		if(VpWebOf(s, y) == web)
			return 0;
	return 1;
}

/* A register that holds what source slot of instruction j reads: its first element there, the others in to. */
static int VpFindHeld(VpShare *s, int j, int slot, int reach, int *to, char *flip)
{
	const int *from = &s->src[j * 12 + slot * 4];
	int p, q, x, y, web, own, f, abs = G.ucode[s->a + j].src[slot].abs;

	for(p = 0; p < 4 && from[p] < 0; p++)
		;
	if(p == 4)
		return 0;
	own = VpWebOf(s, from[p]);
	for(x = s->first[s->v[from[p]].id]; x >= 0; x = s->v[x].newer) {
		web = VpWebOf(s, x);
		if(web == own || s->v[x].at >= j)
			break;				/* the first there is */
		if(j - s->v[x].at > reach || !VpStillThere(s, x, j))
			continue;
		f = s->v[x].neg ^ s->v[from[p]].neg;
		for(q = 0; q < 4; q++) {
			to[q] = -1;
			if(from[q] < 0)
				continue;
			for(y = s->first[s->v[from[q]].id]; y >= 0 && s->v[y].at < j; y = s->v[y].newer)
				if(VpWebOf(s, y) == web && (abs || (s->v[y].neg ^ s->v[from[q]].neg) == f) && VpStillThere(s, y, j))
					break;
			if(y < 0 || s->v[y].at >= j)
				break;
			to[q] = y;
		}
		if(q == 4) {
			*flip = abs ? 0 : f;
			return 1;
		}
	}
	return 0;
}

/* Marks what has to stay (keep), and the values it reads. */
static void VpShareKeep(VpShare *s, char *keep, const unsigned long long *liveOut)
{
	int n = s->b - s->a, i, c, k, x;

	for(x = 0; x < s->nv; x++) {
		s->v[x].used = 0;
		s->v[x].last = s->v[x].at;
		if(s->v[x].next < 0 && (liveOut[s->v[x].comp] >> s->v[x].reg) & 1) {
			s->v[x].used = 1;
			s->v[x].last = n;
		}
	}
	for(i = n - 1; i >= 0; i--) {
		const RsxVpInsn *in = &G.ucode[s->a + i];

		keep[i] = in->vecOp == RSX_VEC_ARL || in->vecOp == RSX_VEC_ARR || in->vecOp == RSX_VEC_ARA || in->ccUpdate ||
				  (in->scaOp != RSX_SCA_NOP ? in->sca.out : in->vec.out) != RSX_VP_NO_REG;
		for(c = 0; c < 4; c++)
			if(s->def[i * 4 + c] >= 0 && s->v[s->def[i * 4 + c]].used)
				keep[i] = 1;
		if(!keep[i])
			continue;
		for(k = 0; k < 16; k++) {
			x = k < 12 ? s->src[i * 12 + k] : s->old[i * 4 + k - 12];
			if(x < 0)
				continue;
			s->v[x].used = 1;
			if(s->v[x].last < i)
				s->v[x].last = i;
		}
	}
}

/*
 * Comparisons setting only the condition register, again: held[e] is the number of what element e
 * has. The text of a line names an element of it after "RC." or in "(NE.x)".
 */
static void VpSetLineCond(int i)
{
	const RsxVpInsn *in = &G.ucode[i];
	const RsxVpDst *d = in->vecOp != RSX_VEC_NOP ? &in->vec : &in->sca;
	char *line = G.lines[G.uline[i]], *p, *q, text[8];
	int c;

	if(in->ccTest && (p = strchr(line, '(')) && (q = strchr(p, ')')) && (p = strchr(p, '.')) && p < q) {
		SwizzleText(text, in->ccSwz);
		VpLineReplace(i, p, q, text);
	} else if(in->ccUpdate && d->temp == RSX_VP_NO_REG && (p = strstr(line, "RC."))) {
		for(c = 0; !((d->mask >> c) & 1); c++)
			;
		text[0] = "xyzw"[c];
		text[1] = '\0';
		VpLineReplace(i, p + 3, p + 4, text);
	}
}

static int VpShareConds(VpShare *s, const int *ccNumber, char *gone)
{
	int n = s->b - s->a, i, j, c, e, k, spare = 15, held[4], until[4], map[4], uses, changed = 0, id, lastWrite[4], best, bestAt;

	for(i = 0; i < G.nucode; i++) {
		const RsxVpInsn *in = &G.ucode[i];

		if((in->ccUpdate || in->ccTest) && in->ccReg)
			return 0;
		if(in->ccUpdate)
			spare &= ~(in->vecOp != RSX_VEC_NOP ? in->vec.mask : in->sca.mask);
		if(in->ccTest || in->scaOp == RSX_SCA_BRI)
			for(c = 0; c < 4; c++)
				if(in->scaOp == RSX_SCA_BRI || ((in->vecOp != RSX_VEC_NOP ? in->vec.mask : in->sca.mask) >> c) & 1)
					spare &= ~(1 << in->ccSwz[c]);
	}
	for(e = 0; e < 4; e++) {
		held[e] = -1;
		until[e] = -1;			/* read that far as it is */
		map[e] = e;
		lastWrite[e] = -1;
	}
	for(i = 0; i < n; i++) {
		const RsxVpInsn *in = &G.ucode[s->a + i];

		for(c = 0; c < 4 && in->ccUpdate; c++)
			if((in->vecOp != RSX_VEC_NOP ? in->vec.mask : in->sca.mask) >> c & 1)
				lastWrite[c] = i;
	}
	for(i = 0; i < n; i++) {
		RsxVpInsn *in = &G.ucode[s->a + i];
		RsxVpDst *d = in->vecOp != RSX_VEC_NOP ? &in->vec : &in->sca;

		if(in->ccTest) {
			for(c = 0, k = 0; c < 4; c++) {
				k |= map[in->ccSwz[c]] != in->ccSwz[c];
				in->ccSwz[c] = (unsigned char) map[in->ccSwz[c]];
			}
			if(k)
				VpSetLineCond(s->a + i);
		}
		if(!in->ccUpdate)
			continue;
		for(c = 0; c < 4 && !((d->mask >> c) & 1); c++)
			;
		id = ccNumber[i * 4 + c];
		if(in->ccTest || d->mask != 1 << c || d->temp != RSX_VP_NO_REG || d->out != RSX_VP_NO_REG ||
		   (lastWrite[c] == i && s->b < G.nucode)) {
			/* stays where it is */
			for(c = 0; c < 4; c++)
				if((d->mask >> c) & 1) {
					held[c] = in->ccTest ? -1 : ccNumber[i * 4 + c];
					map[c] = c;
				}
			continue;
		}
		/* how far its readers go */
		for(uses = i, j = i + 1; j < n; j++) {
			const RsxVpInsn *x = &G.ucode[s->a + j];

			if(x->ccTest)
				for(e = 0; e < 4; e++)
					if(((x->vecOp != RSX_VEC_NOP ? x->vec.mask : x->sca.mask) >> e) & 1 && x->ccSwz[e] == c)
						uses = j;
			if(x->ccUpdate && ((x->vecOp != RSX_VEC_NOP ? x->vec.mask : x->sca.mask) >> c) & 1)
				break;
		}
		for(e = 0; e < 4 && (held[e] != id || !(e == c || (spare >> e) & 1)); e++)
			;
		if(e < 4) {
			map[c] = e;
			if(uses > until[e])
				until[e] = uses;
			gone[i] = 1;
			changed = 1;
			continue;
		}
		/* the element whose result is needed again last, if at all */
		for(e = 0, best = c, bestAt = -1; e < 4; e++) {
			if((e != c && !((spare >> e) & 1)) || until[e] > i)
				continue;
			for(j = i + 1; j < n && held[e] >= 0; j++) {
				const RsxVpInsn *x = &G.ucode[s->a + j];

				if(x->ccUpdate && ((ccNumber[j * 4] == held[e]) || (ccNumber[j * 4 + 1] == held[e]) ||
								   (ccNumber[j * 4 + 2] == held[e]) || (ccNumber[j * 4 + 3] == held[e])))
					break;
			}
			if(held[e] < 0)
				j = n + 1;
			if(j > bestAt) {
				bestAt = j;
				best = e;
			}
		}
		held[best] = id;
		until[best] = uses;
		map[c] = best;
		if(best != c) {
			d->mask = 1 << best;
			for(k = 0; k < 3 && VpPerElementOp(in->vecOp); k++)		/* (what the element reads, for all of them) */
				if((RsxVpSlots(in) >> k) & 1 && in->src[k].swz[best] != in->src[k].swz[c]) {
					memset(in->src[k].swz, in->src[k].swz[c], 4);
					VpSetLineSrc(s->a + i, k);
				}
			VpSetLineCond(s->a + i);
		}
	}
	return changed;
}

/* The registers of the groups of values: s->v[web].used is then the register. Returns 0 if there are too few. */
static int VpShareRegisters(VpShare *s, const char *keep)
{
	int *next = (int *) malloc((s->nv + 1) * sizeof(int)), *tail = (int *) malloc((s->nv + 1) * sizeof(int));
	int *reg = (int *) malloc((s->nv + 1) * sizeof(int)), *inReg[VP_SHARE_TEMPS], nIn[VP_SHARE_TEMPS] = { 0 }, r, k, t, x, y, ok = 1, n = 0, turn;

	for(r = 0; r < VP_SHARE_TEMPS; r++)
		inReg[r] = NULL;
	for(x = 0; x < s->nv; x++) {
		next[x] = -1;
		tail[x] = x;
		reg[x] = -1;
	}
	for(x = 0; x < s->nv; x++) {			/* (a web's first value is its parent) */
		int w = VpWebOf(s, x);

		if(w != x) {
			next[tail[w]] = x;
			tail[w] = x;
		}
	}
	/* first what other code reads or has written: it stays where it is */
	for(turn = 0; turn < 2; turn++) for(x = 0; x < s->nv && ok; x++) {
		int any = 0;

		if(VpWebOf(s, x) != x || s->v[x].pinned != !turn)
			continue;
		for(y = x; y >= 0; y = next[y])
			any |= s->v[y].at < 0 || keep[s->v[y].at];
		if(!any)
			continue;
		for(t = -1; t < VP_SHARE_TEMPS; t++) {		/* the one it has, first */
			r = t < 0 ? s->v[x].reg : t;
			if(!turn)
				break;
			for(k = 0; k < nIn[r]; k++) {
				const VpValue *u = &s->v[inReg[r][k]];

				for(y = x; y >= 0; y = next[y])
					if(s->v[y].comp == u->comp && s->v[y].at < u->last && u->at < s->v[y].last)
						break;
				if(y >= 0)
					break;
			}
			if(k == nIn[r])
				break;
		}
		if(t == VP_SHARE_TEMPS) {
			ok = 0;
			break;
		}
		reg[x] = r;
		for(y = x, n = nIn[r]; y >= 0; y = next[y])
			n++;
		inReg[r] = (int *) realloc(inReg[r], (n + 1) * sizeof(int));
		for(y = x; y >= 0; y = next[y])
			if(s->v[y].at < 0 || keep[s->v[y].at])
				inReg[r][nIn[r]++] = y;
	}
	if(ok)
		for(x = 0; x < s->nv; x++)
			s->v[x].used = reg[VpWebOf(s, x)];
	for(r = 0; r < VP_SHARE_TEMPS; r++)
		free(inReg[r]);
	free(next);
	free(tail);
	free(reg);
	return ok;
}

/* The stretch [a, b), values up to reach instructions back; live: before each instruction. Returns whether it changed. */
static int VpShareStretch(int a, int b, int reach, const unsigned long long *live)
{
	VpShare s;
	int n = b - a, i, c, k, p, x, r, any = 0, changed = 0, cur[VP_SHARE_TEMPS][4], cc[4], ccNeg[4], *ccNumber, id[3][4], neg[3][4], to[4];
	const unsigned long long *liveIn = live + a * 4, *liveOut = live + b * 4;
	char *keep, *gone, f;

	for(i = a; i < b; i++) {
		const RsxVpInsn *in = &G.ucode[i];
		const RsxVpDst *d = in->vecOp != RSX_VEC_NOP ? &in->vec : &in->sca;

		if(G.uline[i] < 0 || (in->vecOp != RSX_VEC_NOP) == (in->scaOp != RSX_SCA_NOP) || (in->ccReg && (in->ccTest || in->ccUpdate)))
			return 0;
		if(in->vecOp != RSX_VEC_ARL && in->vecOp != RSX_VEC_ARR && in->vecOp != RSX_VEC_ARA && d->temp != RSX_VP_NO_REG &&
		   d->temp >= VP_SHARE_TEMPS)
			return 0;
		for(k = 0; k < 3; k++)
			if((RsxVpSlots(in) >> k) & 1 && in->src[k].type == RSX_SRC_TEMP && in->src[k].index >= VP_SHARE_TEMPS)
				return 0;
	}
	memset(&s, 0, sizeof(s));
	s.a = a;
	s.b = b;
	s.maxKeys = n * 20 + 16;
	for(s.hashSize = 64; s.hashSize < s.maxKeys * 2; s.hashSize *= 2)
		;
	s.v = (VpValue *) malloc((n * 4 + VP_SHARE_TEMPS * 4 + 1) * sizeof(VpValue));
	s.def = (int *) malloc((n * 4 + 1) * sizeof(int));
	s.old = (int *) malloc((n * 4 + 1) * sizeof(int));
	s.src = (int *) malloc((n * 12 + 1) * sizeof(int));
	s.orig = (int *) malloc((n * 12 + 1) * sizeof(int));
	s.flip = (char *) calloc(n * 3 + 1, 1);
	s.key = (int (*)[14]) malloc(s.maxKeys * sizeof(s.key[0]));
	s.hash = (int *) malloc(s.hashSize * sizeof(int));
	ccNumber = (int *) malloc((n * 4 + 1) * sizeof(int));
	keep = (char *) malloc(n + 1);
	gone = (char *) calloc(n + 1, 1);
	memset(s.hash, -1, s.hashSize * sizeof(int));
	memset(cur, -1, sizeof(cur));
	memset(s.def, -1, (n * 4 + 1) * sizeof(int));
	memset(s.old, -1, (n * 4 + 1) * sizeof(int));
	memset(s.src, -1, (n * 12 + 1) * sizeof(int));
	memset(ccNumber, -1, (n * 4 + 1) * sizeof(int));
	for(c = 0; c < 4; c++) {
		cc[c] = s.nid++;
		ccNeg[c] = 0;
	}
	/* what comes in, read here or only passing through */
	for(r = 0; r < VP_SHARE_TEMPS; r++)
		for(c = 0; c < 4; c++) {
			if(!((liveIn[c] >> r) & 1))
				continue;
			x = cur[r][c] = s.nv++;
			memset(&s.v[x], 0, sizeof(s.v[x]));
			s.v[x].at = s.v[x].next = -1;
			s.v[x].web = x;
			s.v[x].reg = (unsigned char) r;
			s.v[x].comp = (unsigned char) c;
			s.v[x].pinned = 1;
			VpSetNumber(&s, x, s.nid++, 0);
		}
	/* the values, their numbers, and which have to be in one register */
	for(i = 0; i < n; i++) {
		const RsxVpInsn *in = &G.ucode[a + i];
		const RsxVpDst *d = in->vecOp != RSX_VEC_NOP ? &in->vec : &in->sca;
		int addr = in->vecOp == RSX_VEC_ARL || in->vecOp == RSX_VEC_ARR || in->vecOp == RSX_VEC_ARA, number[4], sign[4];

		memset(id, -1, sizeof(id));
		memset(neg, 0, sizeof(neg));
		for(k = 0; k < 3; k++) {
			int pos = VpReadPositions(in, k), one = -1;

			for(p = 0; p < 4; p++) {
				if(!((pos >> p) & 1))
					continue;
				c = in->src[k].swz[p] & 3;
				if(in->src[k].type != RSX_SRC_TEMP) {
					id[k][p] = VpRegisterNumber(&s, &in->src[k], c, &neg[k][p]);
				} else {
					r = in->src[k].index;
					if(cur[r][c] < 0) {		/* from before */
						x = cur[r][c] = s.nv++;
						memset(&s.v[x], 0, sizeof(s.v[x]));
						s.v[x].at = -1;
						s.v[x].next = -1;
						s.v[x].web = x;
						s.v[x].reg = (unsigned char) r;
						s.v[x].comp = (unsigned char) c;
						VpSetNumber(&s, x, s.nid++, 0);
					}
					x = cur[r][c];
					s.src[i * 12 + k * 4 + p] = x;
					id[k][p] = s.v[x].id;
					neg[k][p] = s.v[x].neg;
					if(one >= 0)
						VpWebJoin(&s, one, x);
					one = x;
				}
				if(in->src[k].abs)
					neg[k][p] = 0;
				neg[k][p] ^= in->src[k].neg ? 1 : 0;
			}
		}
		if(addr)
			continue;
		for(c = 0, x = -1; c < 4; c++) {
			int was;

			if(!((d->mask >> c) & 1))
				continue;
			if(in->vecOp == RSX_VEC_TXL) {
				number[c] = s.nid++;
				sign[c] = 0;
			} else {
				number[c] = VpComputedNumber(&s, in, c, id, neg, &sign[c]);
			}
			if(d->temp == RSX_VP_NO_REG)
				continue;
			r = d->temp;
			was = cur[r][c];
			if(in->ccTest && was < 0) {
				was = cur[r][c] = s.nv++;
				memset(&s.v[was], 0, sizeof(s.v[was]));
				s.v[was].at = s.v[was].next = -1;
				s.v[was].web = was;
				s.v[was].reg = (unsigned char) r;
				s.v[was].comp = (unsigned char) c;
				VpSetNumber(&s, was, s.nid++, 0);
			}
			k = s.nv++;
			memset(&s.v[k], 0, sizeof(s.v[k]));
			s.v[k].at = i;
			s.v[k].next = -1;
			s.v[k].web = k;
			s.v[k].reg = (unsigned char) r;
			s.v[k].comp = (unsigned char) c;
			if(was >= 0)
				s.v[was].next = k;
			if(in->ccTest) {
				int key[13] = { -4 }, e = in->ccSwz[c];

				key[1] = in->cond;
				key[2] = cc[e] * 2 + ccNeg[e];
				key[3] = s.v[was].id * 2 + s.v[was].neg;
				key[4] = number[c] * 2 + sign[c];
				if(key[3] == key[4]) {
					VpSetNumber(&s, k, number[c], sign[c]);
				} else {
					VpSetNumber(&s, k, VpNumber(&s, key), 0);
				}
				s.old[i * 4 + c] = was;
				VpWebJoin(&s, was, k);
			} else {
				VpSetNumber(&s, k, number[c], sign[c]);
			}
			cur[r][c] = s.def[i * 4 + c] = k;
			if(x >= 0)
				VpWebJoin(&s, x, k);
			x = k;
		}
		if(in->ccUpdate)
			for(c = 0; c < 4; c++)
				if((d->mask >> c) & 1) {
					cc[c] = in->ccTest ? s.nid++ : number[c];
					ccNeg[c] = in->ccTest ? 0 : sign[c];
					ccNumber[i * 4 + c] = cc[c] * 2 + ccNeg[c];
				}
	}
	/* what other code has written or reads: one group for each register */
	for(x = 0; x < s.nv; x++)
		if(s.v[x].next < 0 && (liveOut[s.v[x].comp] >> s.v[x].reg) & 1)
			s.v[x].pinned = 1;
	for(x = 0; x < s.nv; x++)
		if(s.v[x].pinned)
			s.v[VpWebOf(&s, x)].pinned = 1;
	for(r = 0; r < VP_SHARE_TEMPS; r++)
		for(x = 0, k = -1; x < s.nv; x++)
			if(s.v[x].reg == r && s.v[x].pinned) {
				if(k >= 0)
					VpWebJoin(&s, k, x);
				k = x;
			}
	for(x = 0; x < s.nv; x++)
		if(s.v[x].pinned)
			s.v[VpWebOf(&s, x)].pinned = 1;
	s.first = (int *) malloc((s.nid + 1) * sizeof(int));
	s.lastOf = (int *) malloc((s.nid + 1) * sizeof(int));
	memset(s.first, -1, (s.nid + 1) * sizeof(int));
	for(x = 0; x < s.nv; x++) {
		k = s.v[x].id;
		if(s.first[k] < 0)
			s.first[k] = x;
		else
			s.v[s.lastOf[k]].newer = x;
		s.lastOf[k] = x;
	}
	memcpy(s.orig, s.src, (n * 12 + 1) * sizeof(int));
	for(i = 0; i < n; i++)
		for(k = 0; k < 3; k++)
			if(VpFindHeld(&s, i, k, reach, to, &f)) {
				memcpy(&s.src[i * 12 + k * 4], to, sizeof(to));
				s.flip[i * 3 + k] = f;
				any = 1;
			}
	if(any) {
		VpShareKeep(&s, keep, liveOut);
		/* read elsewhere for nothing: what it read is computed all the same */
		for(i = 0, any = 0; i < n; i++)
			for(k = 0; k < 3; k++) {
				int *now = &s.src[i * 12 + k * 4], *was = &s.orig[i * 12 + k * 4];

				if(!keep[i] || !memcmp(now, was, 4 * sizeof(int)))
					continue;
				for(p = 0; p < 4 && (was[p] < 0 || s.v[was[p]].at < 0 || keep[s.v[was[p]].at]); p++)
					;
				if(p == 4) {
					memcpy(now, was, 4 * sizeof(int));
					s.flip[i * 3 + k] = 0;
				} else {
					any = 1;
				}
			}
		VpShareKeep(&s, keep, liveOut);
	}
	if(any && VpShareRegisters(&s, keep)) {
		for(i = 0; i < n; i++) {
			RsxVpInsn *in = &G.ucode[a + i];
			RsxVpDst *d = in->vecOp != RSX_VEC_NOP ? &in->vec : &in->sca;

			if(!keep[i]) {
				gone[i] = 1;
				continue;
			}
			for(k = 0; k < 3; k++) {
				int *now = &s.src[i * 12 + k * 4], l = -1;

				for(p = 0; p < 4; p++)
					if(now[p] >= 0)
						l = l < 0 ? p : l;
				if(l < 0)
					continue;
				in->src[k].index = s.v[now[l]].used;
				for(p = 0; p < 4; p++) {
					if(now[p] >= 0)
						l = p;
					in->src[k].swz[p] = s.v[now[l]].comp;
				}
				in->src[k].neg ^= s.flip[i * 3 + k];
				VpSetLineSrc(a + i, k);
			}
			for(c = 0; c < 4 && s.def[i * 4 + c] < 0; c++)
				;
			if(c < 4) {
				d->temp = s.v[s.def[i * 4 + c]].used;
				VpSetLineDstReg(a + i, d->temp);
			}
		}
		changed = 1;
	}
	changed |= VpShareConds(&s, ccNumber, gone);
	for(i = n - 1; i >= 0; i--)
		if(gone[i])
			VpRemoveInsn(a + i);
	free(s.v);
	free(s.def);
	free(s.old);
	free(s.src);
	free(s.orig);
	free(s.flip);
	free(s.key);
	free(s.hash);
	free(s.first);
	free(s.lastOf);
	free(ccNumber);
	free(keep);
	free(gone);
	return changed;
}

/* Returns whether it changed the program. */
static int ShareValuesVp(int reach)
{
	int b, a, l, changed = 0;
	char *start = (char *) calloc(G.nucode + 2, 1);

	for(l = 0; l < G.nlabels; l++)
		if(G.labelInsn[l] >= 0 && G.labelInsn[l] <= G.nucode)
			start[G.labelInsn[l]] = 1;
	for(b = G.nucode; b > 0; b = a) {
		unsigned long long *live;

		if(VpBranchInsn(&G.ucode[b - 1])) {
			a = b - 1;
			continue;
		}
		for(a = b - 1; a > 0 && !start[a] && !VpBranchInsn(&G.ucode[a - 1]); a--)
			;
		if(b - a < 2)
			continue;
		live = (unsigned long long *) malloc((G.nucode + 1) * 4 * sizeof(unsigned long long));
		l = VpTempLiveness(live, 0);
		if(l)
			changed |= VpShareStretch(a, b, reach, live);
		free(live);
		if(!l)
			break;
	}
	free(start);
	return changed;
}

/* Registers and joined scalars of a vertex program; one TransposedDotsVp changed also as it was before,
   which other passes may make shorter. */
static void VpRegisters(void)
{
	VpSnapshot before, with;
	int changed, count, maxTemp = G.maxTemp, withTemp;

	VpRemoveDead(0);
	changed = TransposedDotsVp(&before);
	VpReallocate();
	CombineScalarsVp();
	if(!changed)
		return;
	count = VpPairedCount();
	withTemp = G.maxTemp;
	VpTakeSnapshot(&with);
	VpEndSnapshot(&before, 1);
	G.maxTemp = maxTemp;
	VpReallocate();
	CombineScalarsVp();
	changed = VpPairedCount() >= count;
	VpEndSnapshot(&with, changed);
	if(changed)
		G.maxTemp = withTemp;
}

/* The instructions a vertex program takes in the end, its units paired. */
static int VpFinalCount(void)
{
	VpSnapshot sn;
	PoolReg *pool = (PoolReg *) malloc((G.npool + 1) * sizeof(PoolReg));
	int count, k, npool = G.npool, maxTemp = G.maxTemp;

	if(npool)
		memcpy(pool, G.pool, npool * sizeof(PoolReg));
	VpTakeSnapshot(&sn);
	for(k = 0; k < G.nfixes; k++)
		if(G.fixes[k].insn >= 0 && G.fixes[k].insn < G.nucode)
			G.ucode[G.fixes[k].insn].target = G.labelInsn[G.fixes[k].label];
	TidyVp();
	count = G.nucode;
	VpEndSnapshot(&sn, 1);
	if(npool)
		memcpy(G.pool, pool, npool * sizeof(PoolReg));
	G.npool = npool;
	G.maxTemp = maxTemp;
	free(pool);
	return count;
}

/* VpRegisters, with what is computed again read from where it is (ShareValuesVp) if that makes the
   program shorter: from anywhere before, or if that takes too many registers, from close by. */
static void SharedRegistersVp(void)
{
	static const int reaches[2] = { 1 << 30, 48 };
	VpSnapshot start, plain;
	int maxTemp = G.maxTemp, plainTemp = 0, plainCount = 0, plainInsns = 0, have = 0, k, count, better, fits;

	for(k = 0; k < 2; k++) {
		VpTakeSnapshot(&start);
		if(!ShareValuesVp(reaches[k])) {
			VpEndSnapshot(&start, 0);
			break;
		}
		VpRegisters();
		count = VpFinalCount();
		if(!have) {
			VpSnapshot shared;
			int sharedTemp = G.maxTemp;

			/* the program without */
			VpTakeSnapshot(&shared);
			VpEndSnapshot(&start, 1);
			VpTakeSnapshot(&start);
			G.maxTemp = maxTemp;
			VpRegisters();
			VpTakeSnapshot(&plain);
			plainTemp = G.maxTemp;
			plainCount = VpFinalCount();
			plainInsns = G.nucode;
			have = 1;
			VpEndSnapshot(&shared, 1);
			G.maxTemp = sharedTemp;
		}
		fits = VpTempsUsed() <= (plainTemp > 32 ? plainTemp : 32);
		better = fits && (count < plainCount || (count == plainCount && (G.nucode < plainInsns ||
																		 (G.nucode == plainInsns && G.maxTemp < plainTemp))));
		if(better || fits) {
			VpEndSnapshot(&start, 0);
			VpEndSnapshot(&plain, !better);
			if(!better)
				G.maxTemp = plainTemp;
			return;
		}
		VpEndSnapshot(&start, 1);
		G.maxTemp = maxTemp;
	}
	if(have) {
		VpEndSnapshot(&plain, 1);
		G.maxTemp = plainTemp;
	} else {
		VpRegisters();
	}
}

/* Makes instruction i, the reciprocal of a literal 1 or -1 ("x / float4(v, 1, 1)"), a copy of it. */
static int VpPlainReciprocal(int i, const char *start)
{
	RsxVpInsn *c = G.ucode, x = c[i];
	int t = i, e = c[i].src[2].swz[0] & 3, r = c[i].src[2].index;
	char *a, *b, text[64];
	RsxVpSrc s;
	float v;

	if(x.scaOp != RSX_SCA_RCP || x.vecOp != RSX_VEC_NOP || x.sat || x.ccTest || x.ccUpdate || x.sca.temp == RSX_VP_NO_REG ||
	   x.sca.out != RSX_VP_NO_REG || x.src[2].type != RSX_SRC_TEMP)
		return 0;
	do {
		if(start[t])
			return 0;
		t--;
	} while(!VpWritesTemp(&c[t], r, e));
	if(!VpSingleWrite(&c[t]) || c[t].vecOp != RSX_VEC_MOV || c[t].sat || !VpLiteralValue(&c[t].src[0], e, &v) ||
	   (v != 1 && v != -1) || !VpLineOperand(t, 1, &a, &b) || b - a >= (int) sizeof(text))
		return 0;
	snprintf(text, sizeof(text), "%.*s", (int) (b - a), a);
	if(!VpLineOperand(i, 1, &a, &b))
		return 0;
	VpLineReplace(i, a, b, text);
	memcpy(G.lines[G.uline[i]], "MOV", 3);
	s = c[t].src[0];
	memset(s.swz, s.swz[e], 4);
	if(x.src[2].abs)
		s.neg = v < 0 ? !s.neg : s.neg;
	s.neg ^= x.src[2].neg;
	x.vecOp = RSX_VEC_MOV;
	x.scaOp = RSX_SCA_NOP;
	x.vec = x.sca;
	x.sca.temp = RSX_VP_NO_REG;
	x.sca.mask = 0;
	x.src[2] = x.src[1];
	x.src[0] = s;
	c[i] = x;
	VpSetLineSrc(i, 0);
	return 1;
}

/* "MOV R1.x(NE.x), R2.y; MOV R1.x(EQ.x), R2.x": the first writes always, so that the value there was before does not matter. */
static int VpPlainChoice(int i, const char *start)
{
	RsxVpInsn *c = G.ucode;
	int j, e, r = c[i].vec.temp;
	char *line, *p, *q;

	if(!c[i].ccTest || (c[i].cond != RSX_COND_NE && c[i].cond != RSX_COND_EQ) || c[i].ccUpdate || c[i].vecOp == RSX_VEC_NOP ||
	   c[i].scaOp != RSX_SCA_NOP || c[i].vecOp == RSX_VEC_ARL || c[i].vecOp == RSX_VEC_ARR || c[i].vecOp == RSX_VEC_ARA ||
	   r == RSX_VP_NO_REG || c[i].vec.out != RSX_VP_NO_REG)
		return 0;
	for(j = i + 1; !start[j] && j <= i + 8; j++) {
		for(e = 0; e < 4; e++)
			if((c[i].vec.mask >> e) & 1 && VpReadsTemp(&c[j], r, e))
				return 0;
		for(e = 0; e < 4 && !((c[i].vec.mask >> e) & 1 && VpWritesTemp(&c[j], r, e)); e++)
			;
		if(e < 4)
			break;
		if(c[j].ccUpdate)
			return 0;
	}
	if(start[j] || j > i + 8 || c[j].scaOp != RSX_SCA_NOP || !c[j].ccTest || c[j].ccReg != c[i].ccReg ||
	   c[j].vec.mask != c[i].vec.mask || c[j].cond != (c[i].cond == RSX_COND_NE ? RSX_COND_EQ : RSX_COND_NE))
		return 0;
	for(e = 0; e < 4; e++)
		if((c[i].vec.mask >> e) & 1 && c[j].ccSwz[e] != c[i].ccSwz[e])
			return 0;
	line = G.lines[G.uline[i]];
	if(!(p = strchr(line, '(')) || !(q = strchr(p, ')')))
		return 0;
	VpLineReplace(i, p, q + 1, "");
	c[i].ccTest = 0;
	c[i].cond = RSX_COND_TR;
	for(e = 0; e < 4; e++)
		c[i].ccSwz[e] = (unsigned char) e;
	return 1;
}

/* What hides values from ShareValuesVp and VpRemoveDead. */
static void PlainVp(void)
{
	char *start = (char *) calloc(G.nucode + 2, 1);
	int i;

	start[0] = start[G.nucode] = 1;
	for(i = 0; i < G.nlabels; i++)
		if(G.labelInsn[i] >= 0 && G.labelInsn[i] <= G.nucode)
			start[G.labelInsn[i]] = 1;
	for(i = 0; i < G.nucode; i++)
		if(VpBranchInsn(&G.ucode[i]))
			start[i] = start[i + 1] = 1;
	for(i = 0; i < G.nucode; i++)
		if(!VpBranchInsn(&G.ucode[i]) && G.uline[i] >= 0 && !VpPlainChoice(i, start))
			VpPlainReciprocal(i, start);
	free(start);
}

/* SharedRegistersVp, without the elements nothing reads if computations go with them ("(a / b).y":
   the RCP of b.x) and the program does not get longer: narrower writes share registers otherwise,
   which can cost pairs. */
static void FinishVp(void)
{
	VpSnapshot start, narrow;
	int maxTemp = G.maxTemp, narrowTemp, count, keep;

	PlainVp();
	VpTakeSnapshot(&start);
	if(!VpRemoveDead(1)) {
		VpEndSnapshot(&start, 1);
		SharedRegistersVp();
		return;
	}
	SharedRegistersVp();
	count = VpFinalCount();
	narrowTemp = G.maxTemp;
	VpTakeSnapshot(&narrow);
	VpEndSnapshot(&start, 1);
	G.maxTemp = maxTemp;
	SharedRegistersVp();
	keep = VpFinalCount() < count || narrowTemp > (G.maxTemp > 32 ? G.maxTemp : 32);
	VpEndSnapshot(&narrow, !keep);
	if(!keep)
		G.maxTemp = narrowTemp;
}

/* Fragment programs: drops the MOVs reallocation left copying a register onto itself (the
   final "MOV o[COLR], R1" once the result is computed in R0). */
/* The register a destination or temp source is in: H registers are halves of R ones. */
static int FpRegOf(int index, int half)
{
	return half ? index >> 1 : index;
}

/*
 * Is instruction j the same dot product as i (the one before it) into other elements of the
 * same register, "DP2 R1.x, a, b; DP2 R1.y, a, b" (mul() of a matrix with equal rows)? i then
 * writes them all.
 */
static int FpDotTwin(int i, int j)
{
	RsxFpInsn *a = &G.fucode[i], *b = &G.fucode[j];
	int k, c;

	if(a->flow || b->flow || a->op != b->op || (a->op != RSX_FP_DP2 && a->op != RSX_FP_DP3 && a->op != RSX_FP_DP4) ||
	   a->dst == RSX_FP_NO_DST || a->dst != b->dst || a->dstHalf != b->dstHalf || (a->mask & b->mask) ||
	   a->cond != RSX_FP_COND_TR || b->cond != RSX_FP_COND_TR || a->ccUpdate || b->ccUpdate ||
	   a->prec != b->prec || a->fixedSrc != b->fixedSrc || a->sat != b->sat || a->scale != b->scale || a->bx2 != b->bx2 ||
	   a->nsrc != b->nsrc || G.fline[i] < 0 || G.fline[j] < 0)
		return 0;
	for(k = 0; k < a->nsrc; k++) {
		const RsxFpSrc *s = &a->src[k], *t = &b->src[k];

		if(s->type != t->type || s->neg != t->neg || s->abs != t->abs || s->cut != t->cut || memcmp(s->swz, t->swz, 4))
			return 0;
		if(s->type == RSX_FP_SRC_TEMP && (s->index != t->index || s->half != t->half ||
										  FpRegOf(t->index, t->half) == FpRegOf(a->dst, a->dstHalf)))
			return 0;			/* i writes what j reads */
		if(s->type == RSX_FP_SRC_INPUT && (a->input != b->input || a->noPersp != b->noPersp))
			return 0;
		if(s->type == RSX_FP_SRC_CONST && (a->constParam != b->constParam ||
										   memcmp(a->constVal, b->constVal, sizeof(a->constVal))))
			return 0;
	}
	for(c = 0; c < G.nfucode; c++) {
		if(G.fucode[c].flow && (G.fucode[c].elseTarget == j || G.fucode[c].endTarget == j))
			return 0;			/* a branch lands on j */
	}
	return 1;
}

/* The listing line of instruction i, its destination now writing mask. */
static void FpSetLineMask(int i, int mask)
{
	char *line = G.lines[G.fline[i]], *comma, *dot, buf[256];
	int c, n;

	if(!(comma = strchr(line, ',')))
		return;
	for(dot = comma; dot > line && dot[-1] != '.' && dot[-1] != ' ' && dot[-1] != ']'; dot--)
		;
	if(dot == line || dot[-1] != '.')
		dot = comma;			/* no mask written: all elements */
	else
		dot--;
	n = snprintf(buf, sizeof(buf), "%.*s", (int) (dot - line), line);
	if(mask != 15) {
		buf[n++] = '.';
		for(c = 0; c < 4; c++) {
			if(mask & (1 << c))
				buf[n++] = "xyzw"[c];
		}
	}
	snprintf(buf + n, sizeof(buf) - n, "%s", comma);
	free(G.lines[G.fline[i]]);
	G.lines[G.fline[i]] = strdup(buf);
}

/*
 * Is instruction i a MOV of literal zeros to components of a temp that nothing before it wrote,
 * outside a loop? Temps start out zero: the reference compiler leaves such writes out ("float n
 * = 0" before a loop counting in n), and so do we.
 */
static int FpZeroInit(int i, const int *written, const char *inLoop)
{
	const RsxFpInsn *in = &G.fucode[i];
	int c;

	if(in->flow || in->op != RSX_FP_MOV || in->nsrc != 1 || in->ccUpdate || in->dst == RSX_FP_NO_DST ||
	   inLoop[i] || G.fline[i] < 0 || in->src[0].type != RSX_FP_SRC_CONST || in->constParam >= 0 ||
	   (written[FpRegOf(in->dst, in->dstHalf)] & (in->dstHalf ? 15 | in->mask << (in->dst & 1 ? 8 : 4) :
												  in->mask | 0xff0)))
		return 0;			/* H2n is Rn.xy, H2n+1 Rn.zw: for a half, all of Rn as a full one */
	for(c = 0; c < 4; c++) {
		if((in->mask & (1 << c)) && in->constVal[in->src[0].swz[c]] != 0.0f)
			return 0;
	}
	return 1;
}

static void RemoveFpInsns(const char *gone);

static void RemoveSelfMoves(void)
{
	RsxFpInsn *in;
	int i, j, c, n = G.nfucode, kept = 0;
	int written[MAX_TEMPS];
	char *gone, *inLoop;

	gone = (char *) calloc(n + 1, 1);
	inLoop = (char *) calloc(n + 1, 1);
	memset(written, 0, sizeof(written));
	for(i = 0; i < n; i++) {
		in = &G.fucode[i];
		if(in->flow && (in->op == RSX_FP_LOOP || in->op == RSX_FP_REP)) {
			for(j = i + 1; j < in->endTarget && j < n; j++)
				inLoop[j] = 1;
		}
	}
	for(i = 0; i < n; i++) {
		in = &G.fucode[i];
		if(gone[i])
			continue;
		if(FpZeroInit(i, written, inLoop)) {
			gone[i] = 1;
			continue;
		}
		if(!in->flow && in->dst != RSX_FP_NO_DST && FpRegOf(in->dst, in->dstHalf) < MAX_TEMPS)
			/* bits 0-3 the full register's elements, 4-7 the even half's, 8-11 the odd one's */
			written[FpRegOf(in->dst, in->dstHalf)] |= in->dstHalf ? in->mask << (in->dst & 1 ? 8 : 4) : in->mask;
		/* "DP2 R1.x, a, b; DP2 R1.y, a, b": "DP2 R1.xy, a, b" */
		for(j = i + 1; j < n && FpDotTwin(i, j); j++) {
			in->mask |= G.fucode[j].mask;
			FpSetLineMask(i, in->mask);
			gone[j] = 1;
		}
		if(!in->flow && in->op == RSX_FP_MOV && in->nsrc == 1 && !in->sat && !in->scale && !in->bx2 &&
		   !in->ccUpdate && in->cond == RSX_FP_COND_TR && in->dst != RSX_FP_NO_DST && G.fline[i] >= 0 &&
		   in->src[0].type == RSX_FP_SRC_TEMP && in->src[0].index == in->dst &&
		   in->src[0].half == in->dstHalf && !in->src[0].neg && !in->src[0].abs &&
		   (in->prec == 0 || (in->dstHalf && (in->prec == 1 || in->fixedSrc)))) {	/* (not one that cuts) */
			for(c = 0; c < 4 && (!(in->mask & (1 << c)) || in->src[0].swz[c] == c); c++)
				;
			if(c == 4) {
				gone[i] = 1;
				continue;
			}
		}
		kept++;
	}
	free(inLoop);
	if(kept < n)
		RemoveFpInsns(gone);
	free(gone);
}

/* Fragment programs: does instruction i read element c of R register r (or an H register in it)? */
static int FpReadsReg(int i, int r, int c)
{
	const RsxFpInsn *in = &G.fucode[i];
	int k, p;

	if(in->flow)
		return 0;
	for(k = 0; k < in->nsrc; k++) {
		const RsxFpSrc *s = &in->src[k];

		if(s->type != RSX_FP_SRC_TEMP)
			continue;
		if(s->half && s->index >> 1 == r)
			return 1;
		for(p = 0; p < 4 && !s->half && s->index == r; p++)
			if(s->swz[p] == c)
				return 1;
	}
	return 0;
}

/* Fragment programs: does instruction i write element c of R register r (or an H register in it:
   the R element's halves, H3.zw being R1.w and not R1.xyz)? */
static int FpWritesReg(int i, int r, int c)
{
	const RsxFpInsn *in = &G.fucode[i];

	return !in->flow && in->op != RSX_FP_KIL && in->dst != RSX_FP_NO_DST && FpRegOf(in->dst, in->dstHalf) == r &&
		   (in->dstHalf ? (in->dst & 1) == (c >> 1) && ((in->mask >> ((c & 1) * 2)) & 3) : (in->mask >> c) & 1);
}

/* Fragment programs: does instruction i test the condition register (and with all it tests,
   element c alone, NE or EQ)? 1: so; 2: it tests something else; 0: it tests nothing. */
static int FpTestsCC(int i, int c)
{
	const RsxFpInsn *in = &G.fucode[i];
	int k;

	if(in->cond == RSX_FP_COND_TR)
		return 0;
	if(in->cond != RSX_FP_COND_NE && in->cond != RSX_FP_COND_EQ)
		return 2;
	for(k = 0; k < 4; k++)
		if((in->flow || in->op == RSX_FP_KIL || (in->mask >> k) & 1) && in->ccSwz[k] != c)
			return 2;
	return 1;
}

/* Fragment programs: replaces the condition test of instruction i's listing line ("NE.x") by
   cond on element c. Returns 0 where the line has no such test. */
static int FpSetLineCond(int i, int cond, int c, int dry)
{
	char *line = G.lines[G.fline[i]], *t, buf[256];
	const char *old = CondName(G.fucode[i].cond);
	int n;

	for(t = line; (t = strstr(t, old)); t++) {
		if(t[2] != '.' || !strchr("xyzw", t[3]) || (t > line && isalnum((unsigned char) t[-1])))
			continue;
		for(n = 3; t[n] && strchr("xyzw", t[n]); n++)
			;
		if(dry)
			return 1;
		snprintf(buf, sizeof(buf), "%.*s%s.%c%s", (int) (t - line), line, CondName(cond), "xyzw"[c], t + n);
		free(G.lines[G.fline[i]]);
		G.lines[G.fline[i]] = strdup(buf);
		return 1;
	}
	return 0;
}

/* Fragment programs: is element c of R register r, as it stands after instruction from - 1, read
   nowhere after (skip aside) before it is written again? Not where it is read on another path. */
static int FpDeadAfter(int from, int r, int c, int skip, const char *gone, const int *loopEnd)
{
	int t, k;

	for(t = from; t < G.nfucode; t++) {
		const RsxFpInsn *q = &G.fucode[t];

		if(gone[t] || t == skip)
			continue;
		if(t == loopEnd[from - 1] || FpReadsReg(t, r, c) || (q->flow && (q->op == RSX_FP_RET || q->op == RSX_FP_CAL)))
			return 0;
		if(FpWritesReg(t, r, c) && !q->dstHalf && q->cond == RSX_FP_COND_TR) {
			for(k = from; k < t && !G.fucode[k].flow && !FpJoins(k + 1); k++)
				;
			if(k == t && !FpJoins(from))
				return 1;		/* overwritten in the same straight run */
		}
	}
	return !((G.reserved >> r) & 1);
}

/* Fragment programs: may the instruction before from set element k of the condition register
   for the tests test[0..ntest-1]? Nothing else after it, on any path out of its flow but a
   loop's way back, reads that element before it is set again. */
static int FpCCFree(int from, int k, int skip, const int *test, int ntest, const char *gone, const int *loopEnd)
{
	int t, i, depth = 0, joined = 0, ends[64];

	for(t = from; t < G.nfucode; t++) {
		const RsxFpInsn *q = &G.fucode[t];

		while(depth && ends[depth - 1] <= t)
			depth--;
		joined |= FpJoins(t);		/* set after that (in the else part): not on every path */
		if(t == loopEnd[from - 1] || (q->flow && (q->op == RSX_FP_RET || q->op == RSX_FP_CAL || q->op == RSX_FP_BRK)))
			return 0;
		if(gone[t] || t == skip)
			continue;
		for(i = 0; i < ntest && test[i] != t; i++)
			;
		if(i == ntest && q->cond != RSX_FP_COND_TR) {
			for(i = 0; i < 4; i++)
				if((q->flow || q->op == RSX_FP_KIL || (q->mask >> i) & 1) && q->ccSwz[i] == k)
					return 0;
		}
		if(q->flow && q->op == RSX_FP_IFE && depth < 64)
			ends[depth++] = q->endTarget;
		if(!q->flow && q->op != RSX_FP_KIL && q->ccUpdate && (q->mask >> k) & 1 && q->cond == RSX_FP_COND_TR && !depth && !joined)
			return 1;
	}
	return 1;
}

/* Fragment programs: makes the instruction of a listing line write the condition register
   elements mask alone ("DP2C R4.x, ..." to "DP2C RC.y, ..."), keeping a condition test. */
static void FpSetLineCCMask(int l, int mask)
{
	char *line = G.lines[l], *a, *b, *paren, buf[256], m[6];
	int c, k = 0;

	if(!(a = strchr(line, ' ')))
		return;
	while(*a == ' ')
		a++;
	if(!(b = strchr(a, ',')))
		return;
	if((paren = strchr(a, '(')) && paren < b)
		b = paren;
	m[k++] = '.';
	for(c = 0; c < 4; c++)
		if((mask >> c) & 1)
			m[k++] = "xyzw"[c];
	m[k] = '\0';
	snprintf(buf, sizeof(buf), "%.*sRC%s%s", (int) (a - line), line, mask == 15 ? "" : m, b);
	free(G.lines[l]);
	G.lines[l] = strdup(buf);
}

static void FpSetLineCCDst(int l, int c)
{
	FpSetLineCCMask(l, 1 << c);
}

/* Fragment programs: makes the instruction of a listing line one that leaves the condition
   register alone ("SGEC" to "SGE"). */
static void FpClearLineCC(int l)
{
	char *line = G.lines[l], *sp, buf[256];

	if(!(sp = strchr(line, ' ')))
		return;
	if(sp - line > 5 && !strncmp(sp - 4, "_SAT", 4))
		sp -= 4;
	if(sp[-1] != 'C')
		return;
	snprintf(buf, sizeof(buf), "%.*s%s", (int) (sp - 1 - line), line, sp);
	if((sp = strchr(buf, ' ')) && sp - buf < 8 && strlen(buf) < sizeof(buf) - 1)
		memmove(sp + 1, sp, strlen(sp) + 1);		/* the operands stay in their column */
	free(G.lines[l]);
	G.lines[l] = strdup(buf);
}

/* Instruction i computes in half precision, or in full, from now on ("MOVH" for "MOV"). */
static void FpSetPrec(int i, int half)
{
	char *line = G.lines[G.fline[i]], buf[256];
	int n = (int) strcspn(line, " _"), cc = G.fucode[i].ccUpdate && n && line[n - 1] == 'C';

	if(G.fucode[i].prec == half)
		return;
	n -= cc;
	snprintf(buf, sizeof(buf), "%.*s%s%s%s", half ? n : n - 1, line, half ? "H" : "", cc ? "C" : "", line + n + cc);
	G.fucode[i].prec = half;
	free(line);
	G.lines[G.fline[i]] = strdup(buf);
}

/* Is instruction i a copy of an input, whole ("MOV R1, f[TEX0]")? */
static int FpWholeInput(int i)
{
	const RsxFpInsn *m = &G.fucode[i];

	return !m->flow && m->op == RSX_FP_MOV && m->src[0].type == RSX_FP_SRC_INPUT && m->mask == 15 && m->prec <= 1 &&
		   m->dst != RSX_FP_NO_DST && m->cond == RSX_FP_COND_TR && !m->sat && !m->scale && !m->ccUpdate &&
		   !m->src[0].neg && !m->src[0].abs && G.fline[i] >= 0;
}

/*
 * Fragment programs, as generated: the precision of the copies of inputs. One is made in that of its
 * first reader, but
 * - one of a varying declared float is full where an instruction computing in full precision reads it.
 * - a comparison of two half values reads what it reads as it is, "SLTH" too (seen on the PS3), so it
 *   may not find a value rounded to half differ from the same one that is not. Where it reads a
 *   computed value, or another it compares with that one, the copies are half ones; where it compares
 *   inputs only, all are full (it may then read one of them itself: "SGT RC, f[TEX0], R1"). It
 *   computes in full precision, as do those of step(): the result is the same.
 */
static void InputPrecisionFp(void)
{
	int n = G.nfucode, i, j, k, changed, *def = (int *) malloc((n + 1) * 2 * sizeof(int)), last[MAX_TEMPS];
	char *full = (char *) calloc(n + 1, 1), *half = (char *) calloc(n + 1, 1);

	for(i = 0; i < MAX_TEMPS; i++)
		last[i] = -1;
	for(j = 0; j < n; j++) {
		const RsxFpInsn *q = &G.fucode[j];

		def[j * 2] = def[j * 2 + 1] = -1;
		if(q->flow)
			continue;
		for(k = 0; k < q->nsrc; k++) {
			if(q->src[k].type != RSX_FP_SRC_TEMP || q->src[k].index >= MAX_TEMPS || (i = last[q->src[k].index]) < 0)
				continue;
			if(q->halfCmp)
				def[j * 2 + k] = i;
			else if(q->prec == 0 && FpWholeInput(i) && !IsInputOf(G.fucode[i].input, TYPE_BASE_HALF))
				full[i] = 1;
		}
		if(q->dst != RSX_FP_NO_DST && q->dst < MAX_TEMPS)
			last[q->dst] = j;
	}
	/* the values compared with a computed one, and those compared with them */
	do {
		changed = 0;
		for(j = 0; j < n; j++) {
			int a = def[j * 2], b = def[j * 2 + 1];

			if(a < 0 || b < 0)
				continue;
			for(k = 0; k < 2; k++, i = a, a = b, b = i)
				if((half[a] || !FpWholeInput(a)) && !half[b]) {
					half[b] = 1;
					changed = 1;
				}
		}
	} while(changed);
	for(j = 0; j < n; j++)
		for(k = 0; k < 2; k++) {
			i = def[j * 2 + k];
			if(i < 0)
				continue;
			if(FpWholeInput(i))
				full[i] |= !half[i];
			else if(half[i] && G.fucode[i].prec == 0 && !G.fucode[i].halfOut && !IsFpLookup(G.fucode[i].op) &&
					!FpPackOp(G.fucode[i].op) && G.fucode[i].dst != RSX_FP_NO_DST && G.fline[i] >= 0)
				FpSetPrec(i, 1);
		}
	for(i = 0; i < n; i++) {
		if(FpWholeInput(i) && (full[i] || half[i]))
			FpSetPrec(i, !full[i]);
		if(G.fucode[i].halfCmp && G.fucode[i].prec == 1 && G.fline[i] >= 0)
			FpSetPrec(i, 0);		/* step(): what reads in half precision may be given a rounded copy */
	}
	free(def);
	free(full);
	free(half);
}

/*
 * Fragment programs: "DP2 R4.x, a, b; SLTC R0.x, 0, R4.x; ADD R1(NE.x), ..." becomes
 * "DP2C R4.x, a, b; ADD R1(GT.x), ...", as the reference compiler writes it. An if statement
 * made into conditional writes keeps its condition in a temporary (FlattenIfStatements), which
 * the condition register then takes from the comparison; where the comparison is with zero and
 * only the condition register used its result, the instruction computing the other side sets
 * the condition register instead, tested the way the comparison tested it. That instruction
 * writes that element alone, and nothing in between touches the condition register or the
 * value; the tests that follow, up to where the element is set again, test it alone.
 */
static void FoldZeroComparesFp(void)
{
	static const int condOf[] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
								  RSX_FP_COND_LT, RSX_FP_COND_GE, RSX_FP_COND_LE, RSX_FP_COND_GT,
								  RSX_FP_COND_NE, RSX_FP_COND_EQ };
	int n = G.nfucode, i, j, t, k, e, c, x, z, cond, depth, ok, any = 0, cc, lastCC = -1;
	int *loopEnd, *bound, *ifEnd, *test, ntest;
	char *gone;

	gone = (char *) calloc(n + 1, 1);
	loopEnd = (int *) malloc((n + 1) * sizeof(int));	/* the end of the innermost loop around i, or n */
	bound = (int *) malloc((n + 1) * sizeof(int));	/* where the flow around i first joins other paths */
	ifEnd = (int *) malloc((n + 1) * sizeof(int));
	test = (int *) malloc((n + 1) * sizeof(int));
	for(i = 0; i < n; i++)
		loopEnd[i] = bound[i] = n;
	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(in->flow && (in->op == RSX_FP_LOOP || in->op == RSX_FP_REP)) {
			for(j = i + 1; j < in->endTarget && j < n; j++) {
				loopEnd[j] = in->endTarget;
				if(in->endTarget < bound[j])
					bound[j] = in->endTarget;
			}
		}
		if(in->flow && in->op == RSX_FP_IFE) {
			int mid = in->elseTarget >= 0 && in->elseTarget < in->endTarget ? in->elseTarget : in->endTarget;

			for(j = i + 1; j < in->endTarget && j < n; j++) {
				int b = j < mid ? mid : in->endTarget;

				if(b < bound[j])
					bound[j] = b;
			}
		}
	}
	for(i = 1; i < n; i++) {
		RsxFpInsn *s = &G.fucode[i], *p;

		if(s->flow || s->op < RSX_FP_SLT || s->op > RSX_FP_SEQ || !s->ccUpdate || s->cond != RSX_FP_COND_TR ||
		   s->dst == RSX_FP_NO_DST || s->dstHalf || s->sat || s->scale || s->prec || s->nsrc != 2 ||
		   G.fline[i] < 0 || (s->mask & (s->mask - 1)))
			continue;
		for(e = 0; !((s->mask >> e) & 1); e++)
			;
		/* one side the literal zero, the other an element of an R register */
		for(z = 0; z < 2; z++) {
			const RsxFpSrc *a = &s->src[z], *b = &s->src[1 - z];

			if(a->type == RSX_FP_SRC_CONST && s->constParam < 0 && s->constVal[a->swz[e]] == 0.0f &&
			   b->type == RSX_FP_SRC_TEMP && !b->half && !b->neg && !b->abs)
				break;
		}
		if(z == 2)
			continue;
		x = s->src[1 - z].index;
		c = s->src[1 - z].swz[e];
		cond = condOf[s->op];
		if(!z)
			cond = cond == RSX_FP_COND_LT ? RSX_FP_COND_GT : cond == RSX_FP_COND_GT ? RSX_FP_COND_LT :
				   cond == RSX_FP_COND_LE ? RSX_FP_COND_GE : cond == RSX_FP_COND_GE ? RSX_FP_COND_LE : cond;
		/* the instruction that computed it, just before as far as the value and CC go */
		for(j = i - 1; j >= 0; j--) {
			const RsxFpInsn *q = &G.fucode[j];

			if(FpJoins(j + 1)) {
				j = -1;
				break;
			}
			if(gone[j])
				continue;
			if(q->flow || G.fline[j] < 0 || q->cond != RSX_FP_COND_TR || q->ccUpdate || FpWritesReg(j, x, c))
				break;
		}
		if(j < 0 || !FpWritesReg(j, x, c))
			continue;
		p = &G.fucode[j];
		if(p->dstHalf || p->dst != x || p->mask != 1 << c || p->ccUpdate || p->cond != RSX_FP_COND_TR ||
		   p->op == RSX_FP_KIL || p->op == RSX_FP_TEX || p->op == RSX_FP_TXP || p->op == RSX_FP_TXL ||
		   p->op == RSX_FP_TXB || p->op == RSX_FP_TXD || loopEnd[j] != loopEnd[i])
			continue;
		/* the tests of element e that follow, up to where it is set again */
		ok = 1;
		ntest = 0;
		depth = 0;
		for(t = i + 1; t < n && ok; t++) {
			const RsxFpInsn *q = &G.fucode[t];

			while(depth && ifEnd[depth - 1] <= t)
				depth--;
			if(t >= bound[i] || (q->flow && (q->op == RSX_FP_RET || q->op == RSX_FP_CAL || q->op == RSX_FP_BRK))) {
				ok = 0;
				break;
			}
			if(gone[t])
				continue;
			k = FpTestsCC(t, e);
			if(k == 2 || (k == 1 && (G.fline[t] < 0 || !FpSetLineCond(t, 0, 0, 1))))
				ok = 0;
			else if(k == 1)
				test[ntest++] = t;
			if(q->flow && q->op == RSX_FP_IFE)
				ifEnd[depth++] = q->endTarget;
			if(!q->flow && q->ccUpdate && (q->mask >> e) & 1 && q->cond == RSX_FP_COND_TR && !depth)
				break;
		}
		if(!ok)
			continue;
		/* the comparison's own result: unused */
		if(!FpDeadAfter(i + 1, s->dst, e, -1, gone, loopEnd))
			continue;
		/* the element of the condition register: where the computed value is not needed but for
		   the comparison, the instruction sets the condition register alone, in an element the
		   last fold did not take (iterations of a loop then overlap, as the reference compiler
		   has them), else in the element it writes */
		cc = -1;
		if(FpDeadAfter(j + 1, x, c, i, gone, loopEnd)) {
			for(k = 0; k < 5 && cc < 0; k++) {
				int kk = k < 4 ? k : lastCC;

				if(kk >= 0 && (k == 4 || kk != lastCC) && FpCCFree(j + 1, kk, i, test, ntest, gone, loopEnd))
					cc = kk;
			}
		}
		if(cc >= 0) {
			p->dst = RSX_FP_NO_DST;
			p->mask = 1 << cc;
			FpSetLineCCDst(G.fline[j], cc);
		} else if(FpCCFree(j + 1, c, i, test, ntest, gone, loopEnd)) {
			cc = c;
		} else {
			continue;
		}
		/* fold */
		lastCC = cc;
		SetLineCC(G.fline[j]);
		p->ccUpdate = 1;
		for(k = 0; k < ntest; k++) {
			RsxFpInsn *q = &G.fucode[test[k]];
			int nc = q->cond == RSX_FP_COND_NE ? cond : InverseCond(cond);

			FpSetLineCond(test[k], nc, cc, 0);
			q->cond = nc;
			for(t = 0; t < 4; t++)
				q->ccSwz[t] = (unsigned char) cc;
		}
		gone[i] = 1;
		any = 1;
	}
	if(any)
		RemoveFpInsns(gone);
	free(gone);
	free(loopEnd);
	free(bound);
	free(ifEnd);
	free(test);
}

/*
 * Fragment program liveness, per element of each R register (bit r * 4 + c of FP_LIVE_WORDS words;
 * an H register counts as the elements of the R register it is half of) and of the condition
 * register (bits FP_LIVE_CC + c). live[i * FP_LIVE_WORDS ..] receives what is live where
 * instruction i begins. Flow is structured: an IFE's then part runs from it to its
 * elseTarget and then on at its endTarget, a loop's body goes back to its start, a BRK leaves the
 * loop around it, a RET the program; the output registers are live where it ends.
 */
#define FP_LIVE_REGS	RSX_FP_WORK_TEMPS
#define FP_LIVE_CC		(FP_LIVE_REGS * 4)
#define FP_LIVE_WORDS	((FP_LIVE_CC + 4 + 63) / 64)

/* the scheduler's register count is the compiler's, and fits its 64-bit register masks */
typedef char FpSchedNregsCheck[RSX_FP_SCHED_NREGS == RSX_FP_WORK_TEMPS && RSX_FP_RENAME_NREGS == RSX_FP_MAX_TEMPS &&
							   RSX_FP_HALF_NREGS * 2 == RSX_FP_MAX_HALF_TEMPS &&
							   RSX_FP_WORK_TEMPS <= RSX_FP_NO_DST ? 1 : -1];
#define FP_LIVE_BIT(set, b)	(((set)[(b) >> 6] >> ((b) & 63)) & 1)
#define FP_LIVE_ADD(set, b)	((set)[(b) >> 6] |= 1ull << ((b) & 63))

/* FpUsefulLiveness: the elements of each instruction's result (bits of its write mask) found
   needed so far; its reads count for those alone (NULL: all of them). */
static const int *fpUseful;

static void FpLiveSets(int i, unsigned long long *use, unsigned long long *def)
{
	const RsxFpInsn *in = &G.fucode[i];
	int k, p, c, r, m = in->mask;

	memset(use, 0, FP_LIVE_WORDS * sizeof(*use));
	memset(def, 0, FP_LIVE_WORDS * sizeof(*def));
	if(fpUseful && !in->flow && !in->ccUpdate && in->op != RSX_FP_KIL)
		m &= fpUseful[i];
	if(in->cond != RSX_FP_COND_TR)		/* the condition register elements it tests */
		for(c = 0; c < 4; c++)
			if(in->flow || in->op == RSX_FP_KIL || (m >> c) & 1)
				FP_LIVE_ADD(use, FP_LIVE_CC + in->ccSwz[c]);
	if(in->flow)
		return;
	if(in->ccUpdate && in->op != RSX_FP_KIL)
		for(c = 0; c < 4; c++)
			if((in->mask >> c) & 1) {
				if(in->cond != RSX_FP_COND_TR)
					FP_LIVE_ADD(use, FP_LIVE_CC + c);
				else
					FP_LIVE_ADD(def, FP_LIVE_CC + c);
			}
	for(k = 0; k < in->nsrc; k++) {
		const RsxFpSrc *s = &in->src[k];
		int pos = m ? RsxFpReadPositions(in->op, k, in->op == RSX_FP_KIL ? 15 : m) : 0;

		if(s->type != RSX_FP_SRC_TEMP)
			continue;
		r = FpRegOf(s->index, s->half);
		for(p = 0; p < 4 && r < FP_LIVE_REGS; p++) {
			if(!((pos >> p) & 1))
				continue;
			c = s->half ? (s->index & 1) * 2 + (s->swz[p] >> 1) : s->swz[p];
			FP_LIVE_ADD(use, r * 4 + c);
		}
	}
	if(in->op == RSX_FP_KIL || in->dst == RSX_FP_NO_DST || (r = FpRegOf(in->dst, in->dstHalf)) >= FP_LIVE_REGS)
		return;
	for(c = 0; c < 4; c++) {
		int e = in->dstHalf ? (in->dst & 1) * 2 + (c >> 1) : c;

		if(!((in->mask >> c) & 1))
			continue;
		/* an H write keeps the other half of the R element, unless it writes both halves */
		if(in->cond != RSX_FP_COND_TR || (in->dstHalf && ((in->mask >> (c & 2)) & 3) != 3)) {
			if((m >> c) & 1)
				FP_LIVE_ADD(use, r * 4 + e);	/* keeps what it does not write */
		} else
			FP_LIVE_ADD(def, r * 4 + e);
	}
}

/* Where the program goes on. Instructions that have other successors than the one after them
   (first[i] < first[i + 1]) have theirs in succ from first[i] on. */
typedef struct FpFlow { int *first, *succ, nsucc, maxsucc; const int *flow; int nflow; } FpFlow;

static void FpAddSucc(FpFlow *F, int t)
{
	if(F->nsucc == F->maxsucc) {
		F->maxsucc = F->maxsucc ? F->maxsucc * 2 : 64;
		F->succ = (int *) realloc(F->succ, F->maxsucc * sizeof(int));
	}
	F->succ[F->nsucc++] = t;
}

/* Adds where the program is after reaching t from i, with last the last flow instruction (of
   F->flow) that can be around i. Where t ends the body of a loop around i, that is the body's start
   too; where it ends a then part, it is not the else part that begins at t but the end of both. From
   the inside out: a loop can end a then part, that one a loop. */
static void FpGoesTo(FpFlow *F, int i, int t, int last)
{
	for(; last >= 0; last--) {
		int f = F->flow[last];
		const RsxFpInsn *in = &G.fucode[f];

		if(in->op == RSX_FP_IFE) {
			if(in->elseTarget == t && in->elseTarget < in->endTarget && i < t)
				t = in->endTarget;
		} else if(in->endTarget == t && i < t)
			FpAddSucc(F, f + 1);
	}
	FpAddSucc(F, t);
}

static void FpFlowOf(FpFlow *F)
{
	int n = G.nfucode, i, k, a;
	int *flow = (int *) malloc((n + 1) * sizeof(int));	/* the IFE, LOOP and REP instructions */

	memset(F, 0, sizeof(*F));
	F->first = (int *) malloc((n + 1) * sizeof(int));
	F->flow = flow;
	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &G.fucode[i];
		int opens = in->flow && (in->op == RSX_FP_IFE || in->op == RSX_FP_LOOP || in->op == RSX_FP_REP);

		F->first[i] = F->nsucc;
		if(opens)
			flow[F->nflow++] = i;
		if(!F->nflow && !in->flow)
			continue;
		if(in->flow && in->op == RSX_FP_BRK) {
			for(a = F->nflow - 1; a >= 0; a--)
				if(G.fucode[flow[a]].op != RSX_FP_IFE && i < G.fucode[flow[a]].endTarget)
					break;
			if(a >= 0)
				FpGoesTo(F, flow[a], G.fucode[flow[a]].endTarget, a - 1);
		} else if(in->flow && in->op == RSX_FP_RET)
			FpAddSucc(F, n);
		else if(opens)
			FpGoesTo(F, i, in->op == RSX_FP_IFE ? in->elseTarget : in->endTarget, F->nflow - 2);
		if(!in->flow || in->cond != RSX_FP_COND_TR || (in->op != RSX_FP_BRK && in->op != RSX_FP_RET))
			FpGoesTo(F, i, i + 1, F->nflow - 1);
		k = F->first[i];
		if(F->nsucc == k + 1 && F->succ[k] == i + 1)
			F->nsucc = k;
	}
	F->first[n] = F->nsucc;
	free(flow);
	F->flow = NULL;
}

static void FpLiveness(unsigned long long *live, unsigned long long *liveOut)
{
	int n = G.nfucode, i, j, w, changed;
	unsigned long long use[FP_LIVE_WORDS], def[FP_LIVE_WORDS], out[FP_LIVE_WORDS], exitLive[FP_LIVE_WORDS];
	FpFlow F;

	memset(exitLive, 0, sizeof(exitLive));
	for(i = 0; i < FP_LIVE_REGS && i < 32; i++)
		if((G.reserved >> i) & 1)
			exitLive[(i * 4) >> 6] |= 15ull << ((i * 4) & 63);	/* (never across a word) */
	FpFlowOf(&F);
	memset(live, 0, (size_t) n * FP_LIVE_WORDS * sizeof(*live));
	do {
		changed = 0;
		for(i = n - 1; i >= 0; i--) {
			if(F.first[i] == F.first[i + 1])
				memcpy(out, i + 1 >= n ? exitLive : live + (i + 1) * FP_LIVE_WORDS, sizeof(out));
			else {
				memset(out, 0, sizeof(out));
				for(j = F.first[i]; j < F.first[i + 1]; j++)
					for(w = 0; w < FP_LIVE_WORDS; w++)
						out[w] |= F.succ[j] >= n || F.succ[j] < 0 ? exitLive[w] : live[F.succ[j] * FP_LIVE_WORDS + w];
			}
			FpLiveSets(i, use, def);
			if(liveOut)
				memcpy(liveOut + i * FP_LIVE_WORDS, out, sizeof(out));
			for(w = 0; w < FP_LIVE_WORDS; w++) {
				unsigned long long v = use[w] | (out[w] & ~def[w]);

				if(v != live[i * FP_LIVE_WORDS + w]) {
					live[i * FP_LIVE_WORDS + w] = v;
					changed = 1;
				}
			}
		}
	} while(changed);
	free(F.first);
	free(F.succ);
}

/*
 * FpLiveness without the values only their own computation reads ("s = s * 1.5 + 0.25" in a loop
 * whose s.w nothing else reads): an instruction's reads count only for the elements of its result
 * something counted reads, starting from none (outputs, kills, flow and the condition register
 * count from the start), until that settles. needed, if any: by instruction the elements that count from
 * the start too.
 */
static void FpUsefulLiveness(unsigned long long *live, unsigned long long *liveOut, const int *needed)
{
	int n = G.nfucode, i, c, r, changed;
	int *useful = (int *) calloc(n + 1, sizeof(int));

	if(needed)
		memcpy(useful, needed, n * sizeof(int));
	fpUseful = useful;
	do {
		changed = 0;
		FpLiveness(live, liveOut);
		for(i = 0; i < n; i++) {
			const RsxFpInsn *in = &G.fucode[i];
			const unsigned long long *out = liveOut + (size_t) i * FP_LIVE_WORDS;
			int u = 0;

			if(in->flow || in->dst == RSX_FP_NO_DST || (r = FpRegOf(in->dst, in->dstHalf)) >= FP_LIVE_REGS)
				continue;
			for(c = 0; c < 4; c++)
				if(((in->mask >> c) & 1) && FP_LIVE_BIT(out, r * 4 + (in->dstHalf ? (in->dst & 1) * 2 + (c >> 1) : c)))
					u |= 1 << c;
			if(u & ~useful[i]) {
				useful[i] |= u;
				changed = 1;
			}
		}
	} while(changed);
	fpUseful = NULL;
	free(useful);
}

/* Fragment programs: replaces source k of instruction i's listing line. */
static void FpSetLineSrc(int i, int k)
{
	const RsxFpSrc *s = &G.fucode[i].src[k];
	char *line = G.lines[G.fline[i]], *a, *b, buf[256], name[16], swz[8];
	int t;

	if(!(a = strchr(line, ' ')))
		return;
	while(*a == ' ')
		a++;
	for(t = 0; t <= k; t++) {		/* past the destination and the sources before */
		if(!(a = strstr(a, ", ")))
			return;
		a += 2;
	}
	for(b = a; *b && *b != ',' && *b != ';'; b++)
		;
	snprintf(name, sizeof(name), "%c%d", s->half ? 'H' : 'R', s->index);
	SwizzleText(swz, s->swz);
	if(s->abs)
		snprintf(buf, sizeof(buf), "%.*s%s|%s%s|%s", (int) (a - line), line, s->neg ? "-" : "", name, swz, b);
	else
		snprintf(buf, sizeof(buf), "%.*s%s%s%s%s", (int) (a - line), line, s->neg ? "-" : "", name, swz, b);
	free(G.lines[G.fline[i]]);
	G.lines[G.fline[i]] = strdup(buf);
}

/*
 * Fragment programs: "ADD t, a, -b; SGT u, t, -t" (code generation's sign(a - b) compares t with
 * zero that way) becomes "SGT u, a, b": the comparison need not wait for the subtraction, which
 * stays where something else reads it (DropDeadResultsFp drops it otherwise), as the reference
 * compiler has it. A comparison of t with -t (or -t with t) whose elements the one unconditional
 * ADD before it in its straight run wrote, its operands written by nothing in between; the
 * comparison then reads at most the one input and the one constant the ADD read.
 */
/*
 * Fragment programs: writes on a condition the other branch's write covers. An if/else assigning
 * the same register comes out as writes on "NE.c" and then on "EQ.c" (or the other way round):
 * where the later write covers every element the earlier one writes, in the same straight run,
 * with nothing reading those elements (the later write included) or setting the condition
 * register in between, the earlier
 * one may write unconditionally (the later overwrites it wherever its own condition fails). It
 * then needs not wait for the comparison, as the reference compiler computes "ADDR/4 R1.xyz"
 * beside the "SLTHC" and then has the one "MOVR R1(EQ.w)".
 */
static void UncondThenFp(void)
{
	int n = G.nfucode, i, j, c, e, r, tested, covered;

	for(i = 0; i < n; i++) {
		RsxFpInsn *d = &G.fucode[i];

		if(d->flow || G.fline[i] < 0 || d->op == RSX_FP_KIL || d->dst == RSX_FP_NO_DST || d->ccUpdate ||
		   (d->cond != RSX_FP_COND_NE && d->cond != RSX_FP_COND_EQ))
			continue;
		for(c = 0; c < 4 && !((d->mask >> c) & 1); c++)
			;
		tested = d->ccSwz[c];
		if(FpTestsCC(i, tested) != 1)
			continue;
		r = FpRegOf(d->dst, d->dstHalf);
		covered = 0;
		for(j = i + 1; j < n; j++) {
			const RsxFpInsn *q = &G.fucode[j];
			int reads = 0;

			if(q->flow || G.fline[j] < 0 || FpJoins(j) || q->ccUpdate)
				break;
			for(e = 0; e < 4; e++)
				if(d->dstHalf ? 1 : (d->mask >> e) & 1)
					reads |= FpReadsReg(j, r, e);
			if(reads)
				break;			/* (the other branch's write too: it reads what it covers) */
			if(q->op != RSX_FP_KIL && q->dst == d->dst && q->dstHalf == d->dstHalf && (q->mask & d->mask) == d->mask &&
			   q->cond == (d->cond == RSX_FP_COND_NE ? RSX_FP_COND_EQ : RSX_FP_COND_NE) && FpTestsCC(j, tested) == 1) {
				covered = 1;	/* the other branch's write */
				break;
			}
		}
		if(!covered)
			continue;
		{
			char *line = G.lines[G.fline[i]], *a = strchr(line, '('), *b, buf[256];

			if(!a || !(b = strchr(a, ')')) || (a[1] != 'N' && a[1] != 'E'))
				continue;
			snprintf(buf, sizeof(buf), "%.*s%s", (int) (a - line), line, b + 1);
			free(G.lines[G.fline[i]]);
			G.lines[G.fline[i]] = strdup(buf);
		}
		d->cond = RSX_FP_COND_TR;
		for(e = 0; e < 4; e++)
			d->ccSwz[e] = (unsigned char) e;
	}
}

static void FpSetLineAnySrc(int i, int k);
static void FpSetLineDst(int i);

/* A temp register no instruction names (ReallocateTemps colours them all again later); -1: none. */
static int FpUnusedTemp(void)
{
	int i, k, top = -1;

	for(i = 0; i < G.nfucode; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(in->flow)
			continue;
		if(in->dst != RSX_FP_NO_DST && in->op != RSX_FP_KIL && FpRegOf(in->dst, in->dstHalf) > top)
			top = FpRegOf(in->dst, in->dstHalf);
		for(k = 0; k < in->nsrc; k++)
			if(in->src[k].type == RSX_FP_SRC_TEMP && FpRegOf(in->src[k].index, in->src[k].half) > top)
				top = FpRegOf(in->src[k].index, in->src[k].half);
	}
	for(k = 0; k < FP_LIVE_REGS && k < 64; k++)
		if(((G.reserved >> k) & 1) && k > top)
			top = k;
	return top + 1 < RSX_FP_MAX_TEMPS ? top + 1 : -1;
}

/* Moves the value instruction i writes (all of R register r it writes, not in place) to register
   f, with its readers up to where its run ends or each element is written again: where every
   reader reads only those elements of r, and none is live past the run. Returns whether it did. */
static int FpMoveValue(int i, int r, int f, int dry)
{
	int n = G.nfucode, m = G.fucode[i].mask, left = m, t, k, p, c, ok = 1;
	unsigned long long *lv;

	for(t = i + 1; t < n && left && ok; t++) {
		RsxFpInsn *q = &G.fucode[t];

		if(q->flow || G.fline[t] < 0 || FpJoins(t))
			break;
		for(k = 0; k < q->nsrc; k++) {
			RsxFpSrc *x = &q->src[k];
			int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask), rd = 0;

			if(x->type != RSX_FP_SRC_TEMP || FpRegOf(x->index, x->half) != r)
				continue;
			if(x->half) {
				ok = 0;
				break;
			}
			for(p = 0; p < 4; p++)
				if((pos >> p) & 1)
					rd |= 1 << x->swz[p];
			if(!(rd & left))
				continue;
			if(rd & ~left) {
				ok = 0;
				break;
			}
			if(!dry) {
				x->index = f;
				FpSetLineSrc(t, k);
			}
		}
		for(c = 0; c < 4; c++)
			if(((left >> c) & 1) && FpWritesReg(t, r, c)) {
				if(q->dstHalf || q->cond != RSX_FP_COND_TR)
					ok = 0;			/* may leave some of it, read later */
				left &= ~(1 << c);
			}
	}
	if(ok && left && t <= n) {
		lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long) * 2);
		FpLiveness(lv, lv + ((size_t) n + 1) * FP_LIVE_WORDS);
		for(c = 0; c < 4; c++)
			if(((left >> c) & 1) && FP_LIVE_BIT(lv + (size_t) (n + t) * FP_LIVE_WORDS, r * 4 + c))
				ok = 0;
		free(lv);
	}
	if(ok && !dry) {
		G.fucode[i].dst = f;
		FpSetLineDst(i);
	}
	return ok;
}

static void CompareOperandsFp(void)
{
	int n = G.nfucode, i, j, k, p, c, e, r, ok, f, nmv, mv[4], mvr[4];

	for(j = 1; j < n; j++) {
		RsxFpInsn *q = &G.fucode[j], *a;
		RsxFpSrc s0, s1, P, Q;

		if(q->flow || q->op < RSX_FP_SLT || q->op > RSX_FP_SEQ || q->nsrc != 2 || G.fline[j] < 0 ||
		   q->src[0].type != RSX_FP_SRC_TEMP || q->src[1].type != RSX_FP_SRC_TEMP || q->src[0].half ||
		   q->src[1].half || q->src[0].index != q->src[1].index || q->src[0].abs || q->src[1].abs ||
		   q->src[0].neg == q->src[1].neg)
			continue;
		r = q->src[0].index;
		for(p = 0; p < 4 && (!((q->mask >> p) & 1) || q->src[0].swz[p] == q->src[1].swz[p]); p++)
			;
		if(p < 4)
			continue;
		/* the ADD that wrote the elements read */
		for(i = j - 1; i >= 0; i--) {
			const RsxFpInsn *w = &G.fucode[i];

			if(w->flow || G.fline[i] < 0 || FpJoins(i + 1))
				break;
			for(p = 0; p < 4 && !(((q->mask >> p) & 1) && FpWritesReg(i, r, q->src[0].swz[p])); p++)
				;
			if(p < 4)
				break;
		}
		if(i < 0 || G.fucode[i].flow || G.fline[i] < 0 || FpJoins(i + 1))
			continue;
		a = &G.fucode[i];
		if(a->op != RSX_FP_ADD || a->dstHalf || a->dst != r || a->cond != RSX_FP_COND_TR || a->sat || a->scale ||
		   a->ccUpdate || a->nsrc != 2)
			continue;
		ok = 1;
		for(p = 0; p < 4 && ok; p++)
			if((q->mask >> p) & 1)
				ok = (a->mask >> q->src[0].swz[p]) & 1;
		/* its operands unchanged up to the comparison: where something in between writes one, its
		   value moves to a register of its own */
		nmv = 0;
		for(k = 0; k < 2 && ok; k++) {
			const RsxFpSrc *x = &a->src[k];
			int t, xr;

			if(x->type != RSX_FP_SRC_TEMP)
				continue;
			xr = FpRegOf(x->index, x->half);
			for(t = i + 1; t < j && ok; t++)
				for(c = 0; c < 4 && ok; c++)
					if(FpWritesReg(t, xr, c)) {
						const RsxFpInsn *w = &G.fucode[t];

						/* (reading xr itself is fine: it reads before it writes) */
						ok = !w->dstHalf && w->dst == xr && !x->half && w->cond == RSX_FP_COND_TR &&
							 !((G.reserved >> xr) & 1) && nmv < 4 && FpMoveValue(t, xr, 0, 1);
						if(ok) {
							mv[nmv] = t;
							mvr[nmv++] = xr;
						}
						break;
					}
		}
		if(!ok)
			continue;
		for(k = 0; k < nmv; k++)
			if((f = FpUnusedTemp()) >= 0)
				FpMoveValue(mv[k], mvr[k], f, 0);
		/* an ADD overwriting its own operand: its result moves to a register of its own */
		if((a->src[0].type == RSX_FP_SRC_TEMP && FpRegOf(a->src[0].index, a->src[0].half) == r) ||
		   (a->src[1].type == RSX_FP_SRC_TEMP && FpRegOf(a->src[1].index, a->src[1].half) == r)) {
			if((G.reserved >> r) & 1 || (f = FpUnusedTemp()) < 0 || !FpMoveValue(i, r, f, 1))
				continue;
			FpMoveValue(i, r, f, 0);
		}
		/* t = P + Q: t OP -t is P OP -Q; -t OP t is -Q OP P */
		P = a->src[0];
		Q = a->src[1];
		Q.neg = !Q.neg;
		s0 = q->src[0].neg ? Q : P;
		s1 = q->src[0].neg ? P : Q;
		for(p = 0; p < 4; p++) {
			e = q->src[0].swz[(q->mask >> p) & 1 ? p : 0];
			s0.swz[p] = (q->src[0].neg ? Q : P).swz[e];
			s1.swz[p] = (q->src[0].neg ? P : Q).swz[e];
		}
		q->src[0] = s0;
		q->src[1] = s1;
		q->input = a->input;
		q->noPersp = a->noPersp;
		memcpy(q->constVal, a->constVal, sizeof(q->constVal));
		q->constParam = a->constParam;
		q->poolReg = a->poolReg;
		FpSetLineAnySrc(j, 0);
		FpSetLineAnySrc(j, 1);
	}
}

/*
 * Fragment programs: "MOV R6, R5.z; MUL R8, R7.x, R6" becomes "MUL R8, R7.x, R5.z". A plain copy
 * of a temp (to a temp of the same precision) is read in its place by the instructions of the
 * same straight run that read it, where the copy holds all they read and its source is still
 * as it was; the copy goes where nothing reads it after that. Code generation copies a value
 * into a variable's register each time a loop unrolled into copies of its body assigns it
 * (PropagateCopies leaves loops alone).
 */
/* Do the elements source s of instruction i reads hold values rounded to half already: written
   last, in i's straight run, by unconditional half-precision instructions? (A copy rounding them
   to half changes nothing then.) */
static int FpReadMask(int i, int r);
static int FpWriteMask(int i, int r);
static int IsFpLookup(int op);
static int FpSetOp(int op);

static int FpHalfValue(int i, const RsxFpSrc *s)
{
	int r = FpRegOf(s->index, s->half), need = FpReadMask(i, r), t, w;

	for(t = i - 1; t >= 0 && need; t--) {
		const RsxFpInsn *q = &G.fucode[t];

		if(q->flow || G.fline[t] < 0 || FpJoins(t + 1))
			return 0;
		if(!(w = FpWriteMask(t, r) & need))
			continue;
		if(q->prec != 1 || q->cond != RSX_FP_COND_TR || IsFpLookup(q->op))
			return 0;
		need &= ~w;
	}
	return !need;
}

/* Can the instruction cut what it reads to the range of fixed? (A copy cuts its result.) */
static int FpCutsOperands(const RsxFpInsn *q)
{
	return q->prec == 2 && q->op != RSX_FP_KIL && !IsFpLookup(q->op);
}

/* (A copy to fixed, "MOVX H0, R1": where all its readers cut their operands to the range.) */
static void ForwardMovesFp(int inPlaceOnly)
{
	int n = G.nfucode, i, t, k, p, live, condOver, srcGone, ok, any = 0, nuse;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *useT = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = useT + (n + 1) * 3;
	char *gone = (char *) calloc(n + 1, 1);

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *m = &G.fucode[i];
		const RsxFpSrc *ms = &m->src[0];
		int d, sr, readMask = 0;

		if(gone[i] || m->flow || m->op != RSX_FP_MOV || m->nsrc != 1 || m->sat || m->scale || m->bx2 ||
		   m->ccUpdate || m->cond != RSX_FP_COND_TR || m->dst == RSX_FP_NO_DST || G.fline[i] < 0 ||
		   ms->type != RSX_FP_SRC_TEMP || ms->half != m->dstHalf || m->prec > 2 ||
		   (m->prec == 1 && !m->dstHalf && !FpHalfValue(i, ms)) ||
		   FpRegOf(m->dst, m->dstHalf) >= FP_LIVE_REGS)
			continue;
		if(inPlaceOnly && FpRegOf(ms->index, ms->half) != FpRegOf(m->dst, m->dstHalf))
			continue;
		if(FpRegOf(ms->index, ms->half) == FpRegOf(m->dst, m->dstHalf)) {
			/* in place, "MOVH H0.xyz, |H0|": its readers may take |H0| themselves (also in an
			   output register: the elements must be dead after the readers, see below) */
			if(ms->index != m->dst || !(ms->abs || ms->neg || m->prec == 2))
				continue;
			for(k = 0; k < 4 && (!((m->mask >> k) & 1) || ms->swz[k] == k); k++)
				;
			if(k < 4)
				continue;
		}
		d = m->dst;
		sr = ms->index;
		for(k = 0; k < 4; k++)
			if((m->mask >> k) & 1)
				readMask |= 1 << ms->swz[k];
		live = m->mask;		/* the elements of d still holding the copy */
		condOver = 0;		/* of those, written under a condition since: read no more */
		srcGone = 0;
		ok = 1;
		nuse = 0;
		for(t = i + 1; t < n && live && ok; t++) {
			RsxFpInsn *q = &G.fucode[t];

			if(FpJoins(t))
				break;
			if(gone[t])
				continue;
			if(q->flow)
				break;
			for(k = 0; k < q->nsrc && ok; k++) {
				const RsxFpSrc *s = &q->src[k];
				int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask);

				if(s->type != RSX_FP_SRC_TEMP || FpRegOf(s->index, s->half) != FpRegOf(d, m->dstHalf))
					continue;
				{
					/* an operand reading none of what is left of the copy reads another value
					   (elements of the R register both name) */
					int rr = 0, rc = 0, c;

					for(p = 0; p < 4; p++)
						if((pos >> p) & 1)
							rr |= 1 << (s->half ? (s->index & 1) * 2 + (s->swz[p] >> 1) : s->swz[p]);
					for(c = 0; c < 4; c++)
						if(((live | condOver) >> c) & 1)
							rc |= 1 << (m->dstHalf ? (d & 1) * 2 + (c >> 1) : c);
					if(!(rr & rc))
						continue;
				}
				if(sr == d && s->half == m->dstHalf && s->index == d) {
					/* in place: an operand reading none of the copy's elements reads what was
					   there all along */
					int hits = 0;

					for(p = 0; p < 4; p++)
						if(((pos >> p) & 1) && ((live >> s->swz[p]) & 1))
							hits = 1;
					if(!hits)
						continue;
				}
				if(s->half != m->dstHalf || (s->half && s->index != d) || G.fline[t] < 0) {
					ok = 0;
					break;
				}
				for(p = 0; p < 4; p++)
					if(((pos >> p) & 1) && (!((live >> s->swz[p]) & 1) || ((condOver >> s->swz[p]) & 1) ||
											 ((srcGone >> ms->swz[s->swz[p]]) & 1)))
						ok = 0;
				if(m->prec == 2 && !FpCutsOperands(q))
					ok = 0;
				useT[nuse] = t;
				useK[nuse++] = k;
			}
			if(!ok)
				break;
			if(!q->flow && q->op != RSX_FP_KIL && q->dst != RSX_FP_NO_DST) {
				if(FpRegOf(q->dst, q->dstHalf) == FpRegOf(d, m->dstHalf)) {
					int over = q->mask, c;

					if(q->dstHalf != m->dstHalf) {
						/* the other precision: the elements of the copy it overlaps */
						int rw = FpWriteMask(t, FpRegOf(d, m->dstHalf));

						if(q->dstHalf) {
							ok = 0;		/* an H register written over an R copy */
							break;
						}
						over = 0;
						for(c = 0; c < 4; c++)
							if((rw >> ((d & 1) * 2 + (c >> 1))) & 1)
								over |= 1 << c;
					} else if(q->dstHalf && q->dst != d)
						over = 0;
					if(q->cond != RSX_FP_COND_TR) {
						condOver |= over & live;	/* the copy or the new value: not read after */
						over = 0;
					}
					live &= ~over;
				}
				if(FpRegOf(q->dst, q->dstHalf) == FpRegOf(sr, ms->half)) {
					/* the source's elements written: reads of them after this cannot take it */
					int rw = FpWriteMask(t, FpRegOf(sr, ms->half)), c;

					if(q->dstHalf == ms->half && (!q->dstHalf || q->dst == sr))
						srcGone |= q->mask & readMask;
					else
						for(c = 0; c < 4; c++)
							if((rw >> (ms->half ? (sr & 1) * 2 + (c >> 1) : c)) & 1)
								srcGone |= (1 << c) & readMask;
				}
			}
		}
		if(!ok || !nuse)
			continue;
		/* a copy into an output register: only where all of it is written over before the end
		   (else the copy may be what the program outputs) */
		if(FpRegOf(m->dst, m->dstHalf) != FpRegOf(ms->index, ms->half) &&
		   ((G.reserved >> FpRegOf(m->dst, m->dstHalf)) & 1) && (live || condOver))
			continue;
		if(live) {
			/* what is left of the copy: read nowhere after (nor put out, "MOV R0, |R0|" in the
			   output register with R0.yz not written again) */
			int r = FpRegOf(d, m->dstHalf), c;

			if(t == n && ((G.reserved >> r) & 1))
				continue;

			for(c = 0; c < 4 && ok; c++) {
				int e = m->dstHalf ? (d & 1) * 2 + (c >> 1) : c;

				if(((live >> c) & 1) && FP_LIVE_BIT(lo + (t - 1) * FP_LIVE_WORDS, r * 4 + e))
					ok = 0;
			}
			if(!ok)
				continue;
		}
		for(k = 0; k < nuse; k++) {
			RsxFpSrc *s = &G.fucode[useT[k]].src[useK[k]];

			if(m->prec == 2)
				FpCutSource(&G.fucode[useT[k]], useK[k]);
			s->index = sr;
			for(p = 0; p < 4; p++)
				s->swz[p] = ms->swz[s->swz[p]];
			if(s->abs) {
				/* |x| of the copy: |source| */
			} else {
				s->abs = ms->abs;
				s->neg ^= ms->neg;
			}
			FpSetLineSrc(useT[k], useK[k]);
		}
		gone[i] = 1;
		any = 1;
		FpLiveness(lv, lo);
	}
	if(any)
		RemoveFpInsns(gone);
	free(lv);
	free(lo);
	free(useT);
	free(gone);
}

static int IsFpLookup(int op)
{
	return op == RSX_FP_TEX || op == RSX_FP_TXP || op == RSX_FP_TXB || op == RSX_FP_TXL || op == RSX_FP_TXD;
}

/* Fragment programs: rewrites the destination of instruction i's listing line from its register
   and mask. */
static void FpSetLineDstName(int i, const char *name);

static void FpSetLineDst(int i)
{
	char name[16];

	snprintf(name, sizeof(name), "%c%d", G.fucode[i].dstHalf ? 'H' : 'R', G.fucode[i].dst);
	FpSetLineDstName(i, name);
}

/* The same with name for the register's ("o[COLR]"). */
static void FpSetLineDstName(int i, const char *name)
{
	const RsxFpInsn *in = &G.fucode[i];
	char *line = G.lines[G.fline[i]], *a, *b, buf[256], m[8];
	int c, k = 0;

	if(!(a = strchr(line, ' ')))
		return;
	while(*a == ' ')
		a++;
	for(b = a; *b && *b != ',' && *b != '(' && *b != ';'; b++)
		;
	if(in->mask != 15) {
		m[k++] = '.';
		for(c = 0; c < 4; c++)
			if((in->mask >> c) & 1)
				m[k++] = "xyzw"[c];
	}
	m[k] = '\0';
	snprintf(buf, sizeof(buf), "%.*s%s%s%s", (int) (a - line), line, name, m, b);
	free(G.lines[G.fline[i]]);
	G.lines[G.fline[i]] = strdup(buf);
}

/*
 * Fragment programs: a scalar lookup whose result only half-precision instructions read, all in
 * its straight run, may write an H register (halfOut): they compute with half values anyway.
 * Two such lookups then share an R register as H2n.x and H2n+1.x, as the reference compiler
 * keeps them, and fewer registers hide more of the lookups' latency. (Not lookups of vectors:
 * their H registers measured as many cycles worse as better.)
 */
static int FpReadMask(int i, int r);

static void HalfReadLookupsFp(void)
{
	int n = G.nfucode, i, j, c;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *x = &G.fucode[i];
		int r, left, ok = 1, readers = 0;

		if(x->flow || !IsFpLookup(x->op) || x->dst == RSX_FP_NO_DST || x->dstHalf || x->cond != RSX_FP_COND_TR ||
		   x->ccUpdate || x->sat || x->scale || x->bx2 || x->halfOut || G.fline[i] < 0 ||
		   x->dst >= FP_LIVE_REGS || ((G.reserved >> x->dst) & 1) || (x->mask & (x->mask - 1)))
			continue;
		r = x->dst;
		left = x->mask;		/* the elements still holding its result */
		for(j = i + 1; j < n && left && ok; j++) {
			const RsxFpInsn *q = &G.fucode[j];

			if(q->flow || FpJoins(j)) {
				ok = 0;
				break;
			}
			if(FpReadMask(j, r) & left) {
				readers++;
				if(q->prec != 1 || IsFpLookup(q->op) || q->op == RSX_FP_KIL)
					ok = 0;
			}
			for(c = 0; c < 4; c++)
				if(((left >> c) & 1) && FpWritesReg(j, r, c) && q->cond == RSX_FP_COND_TR && !q->dstHalf)
					left &= ~(1 << c);
		}
		if(ok && left)		/* still holding it where the run ends: read there? */
			for(c = 0; c < 4; c++)
				if(((left >> c) & 1) && FP_LIVE_BIT(lo + (j - 1) * FP_LIVE_WORDS, r * 4 + c))
					ok = 0;
		if(ok && readers)
			x->halfOut = 1;
	}
	free(lv);
	free(lo);
}

/*
 * Fragment programs: "TEX R1.xyz, ...; MOVH R2.xyz, R1" (a half vector of lookups: "half3x3 m =
 * half3x3(h3tex2D(...).rgb, ...)") becomes "TEX R2.xyz, ..." where nothing else reads the lookup:
 * the lookup may then write an H register (halfOut), as the reference compiler's "TEXR H0.xyz",
 * which rounds as the copy did. Where register allocation keeps it in an R register, it is only
 * more exact.
 */
static void LookupsIntoHalvesFp(void)
{
	int n = G.nfucode, i, j, t, k, c, p, any = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	char *gone = (char *) calloc(n + 1, 1);

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *x = &G.fucode[i];
		int r, ok = 1;

		if(x->flow || !IsFpLookup(x->op) || x->dst == RSX_FP_NO_DST || x->dstHalf || x->cond != RSX_FP_COND_TR ||
		   x->ccUpdate || x->sat || x->scale || x->bx2 || x->halfOut || G.fline[i] < 0 ||
		   x->dst >= FP_LIVE_REGS || ((G.reserved >> x->dst) & 1))
			continue;
		r = x->dst;
		/* its one reader, in the same straight run */
		for(j = i + 1; j < n && ok; j++) {
			const RsxFpInsn *q = &G.fucode[j];
			int reads = 0;

			if(q->flow || gone[j] || FpJoins(j)) {
				ok = !q->flow && !FpJoins(j);
				continue;
			}
			for(k = 0; k < q->nsrc; k++) {
				int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask);

				if(q->src[k].type == RSX_FP_SRC_TEMP && FpRegOf(q->src[k].index, q->src[k].half) == r)
					for(p = 0; p < 4; p++)
						if((pos >> p) & 1)
							reads |= 1 << (q->src[k].half ? (q->src[k].index & 1) * 2 + (q->src[k].swz[p] >> 1) : q->src[k].swz[p]);
			}
			if(reads & x->mask)
				break;
			for(c = 0; c < 4; c++)
				if(((x->mask >> c) & 1) && FpWritesReg(j, r, c))
					ok = 0;
		}
		if(!ok || j == n)
			continue;
		{
			RsxFpInsn *m = &G.fucode[j];
			const RsxFpSrc *s = &m->src[0];
			int d = m->dst;

			if(m->op != RSX_FP_MOV || m->nsrc != 1 || m->prec != 1 || m->dstHalf || m->cond != RSX_FP_COND_TR ||
			   m->ccUpdate || m->sat || m->scale || m->bx2 || d == RSX_FP_NO_DST || d == r || d >= FP_LIVE_REGS ||
			   ((G.reserved >> d) & 1) || s->type != RSX_FP_SRC_TEMP || s->half || s->index != r || s->neg ||
			   s->abs || (m->mask & ~x->mask) || G.fline[j] < 0)
				continue;
			for(c = 0; c < 4; c++)
				if(((m->mask >> c) & 1) && s->swz[c] != c)
					break;
			if(c < 4)
				continue;
			/* the lookup's other elements and the copy read nothing after; nothing reads or writes
			   the copy's elements between the two */
			for(c = 0; c < 4; c++)
				if(((x->mask >> c) & 1) && FP_LIVE_BIT(lo + j * FP_LIVE_WORDS, r * 4 + c))
					ok = 0;
			for(c = 0; c < 4; c++)
				if(((x->mask & ~m->mask) >> c) & 1 && FP_LIVE_BIT(lo + i * FP_LIVE_WORDS, r * 4 + c))
					ok = 0;
			for(t = i + 1; t < j && ok; t++) {
				const RsxFpInsn *q = &G.fucode[t];

				if(gone[t])
					continue;
				for(c = 0; c < 4; c++)
					if(((m->mask >> c) & 1) && (FpWritesReg(t, d, c) || FpReadsReg(t, d, c)))
						ok = 0;
				if(q->flow)
					ok = 0;
			}
			if(!ok)
				continue;
			x->dst = d;
			x->mask = m->mask;
			x->halfOut = 1;
			FpSetLineDst(i);
			gone[j] = 1;
			any = 1;
			FpLiveness(lv, lo);
		}
	}
	if(any)
		RemoveFpInsns(gone);
	free(lv);
	free(lo);
	free(gone);
}

/* Fragment programs: rewrites the text of source k of instruction i from the instruction (a
   temp, an input or a constant register). */
static void FpSetLineAnySrc(int i, int k)
{
	const RsxFpInsn *in = &G.fucode[i];
	const RsxFpSrc *s = &in->src[k];
	char *line = G.lines[G.fline[i]], *a, *b, buf[256], name[32], swz[8];
	int t;

	if(s->type == RSX_FP_SRC_TEMP) {
		FpSetLineSrc(i, k);
		return;
	}
	if(!(a = strchr(line, ' ')))
		return;
	while(*a == ' ')
		a++;
	for(t = 0; t <= k; t++) {
		if(!(a = strstr(a, ", ")))
			return;
		a += 2;
	}
	for(b = a; *b && *b != ',' && *b != ';'; b++)
		;
	if(s->type == RSX_FP_SRC_INPUT)
		snprintf(name, sizeof(name), "%c[%s]", in->noPersp ? 'g' : 'f', FpInputName(in->input));
	else
		snprintf(name, sizeof(name), "c[%d]", in->poolReg ? G.firstConst + in->poolReg - 1 : in->constParam);
	SwizzleText(swz, s->swz);
	if(s->abs)
		snprintf(buf, sizeof(buf), "%.*s%s|%s%s|%s", (int) (a - line), line, s->neg ? "-" : "", name, swz, b);
	else
		snprintf(buf, sizeof(buf), "%.*s%s%s%s%s", (int) (a - line), line, s->neg ? "-" : "", name, swz, b);
	free(G.lines[G.fline[i]]);
	G.lines[G.fline[i]] = strdup(buf);
}

/* Does the instruction compute each element it writes from the same element of each source
   (where its sources are read)? */
static int FpPerElement(const RsxFpInsn *in, int mask)
{
	int k, c;

	if(in->flow || in->op == RSX_FP_KIL || IsFpLookup(in->op))
		return 0;
	for(k = 0; k < in->nsrc; k++) {
		if(RsxFpReadPositions(in->op, k, mask) != mask)
			return 0;
		/* a normalize or dot product of .xyz reads .xyz too, for each of them */
		for(c = 0; c < 4; c++)
			if(((mask >> c) & 1) && RsxFpReadPositions(in->op, k, 1 << c) != 1 << c)
				return 0;
	}
	return 1;
}

/* The elements of register r instruction i reads. */
static int FpReadMask(int i, int r)
{
	const RsxFpInsn *q = &G.fucode[i];
	int k, p, reads = 0;

	if(q->flow)
		return 0;
	for(k = 0; k < q->nsrc; k++) {
		int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask);

		if(q->src[k].type != RSX_FP_SRC_TEMP || FpRegOf(q->src[k].index, q->src[k].half) != r)
			continue;
		for(p = 0; p < 4; p++)
			if((pos >> p) & 1)
				reads |= 1 << (q->src[k].half ? (q->src[k].index & 1) * 2 + (q->src[k].swz[p] >> 1) : q->src[k].swz[p]);
	}
	return reads;
}

/* The elements of register r instruction i writes. */
static int FpWriteMask(int i, int r)
{
	const RsxFpInsn *q = &G.fucode[i];
	int c, m = 0;

	if(q->flow || q->op == RSX_FP_KIL || q->dst == RSX_FP_NO_DST || FpRegOf(q->dst, q->dstHalf) != r)
		return 0;
	for(c = 0; c < 4; c++)
		if((q->mask >> c) & 1)
			m |= q->dstHalf ? 1 << ((q->dst & 1) * 2 + (c >> 1)) : 1 << c;
	return m;
}

/* A copy m as the add of a literal 0 shaped like a, an add of a literal: "MOV R2.y, R1.y" as "ADD
   R2.y, R1.y, 0", the register in the operand where a has its register. 0 where m or a is not
   such. */
static int FpCopyAsAdd(const RsxFpInsn *m, const RsxFpInsn *a, RsxFpInsn *out)
{
	int kc;

	if(m->op != RSX_FP_MOV || a->op != RSX_FP_ADD || a->nsrc != 2 || !a->poolReg || m->nsrc != 1 ||
	   m->src[0].type == RSX_FP_SRC_CONST)
		return 0;
	kc = a->src[0].type == RSX_FP_SRC_CONST ? 0 : 1;
	if(a->src[1 - kc].type == RSX_FP_SRC_CONST)
		return 0;
	*out = *m;
	out->op = RSX_FP_ADD;
	out->nsrc = 2;
	out->src[1 - kc] = m->src[0];
	memset(&out->src[kc], 0, sizeof(out->src[kc]));
	out->src[kc].type = RSX_FP_SRC_CONST;
	memset(out->constVal, 0, sizeof(out->constVal));
	out->poolReg = a->poolReg;		/* (a literal; the joined instruction gets its own) */
	return 1;
}

/* The listing line of instruction i, a copy made an add (FpCopyAsAdd), as an add: "MOV_SAT R2.x,
   R1.x;" becomes "ADD_SAT R2.x, R1.x, 0;" (or "0, R1.x"), the operands then rewritten. */
static void FpLineCopyToAdd(int i)
{
	const RsxFpInsn *in = &G.fucode[i];
	char *line = G.lines[G.fline[i]], *op, *a, *e, buf[256];

	for(op = line; *op == ' ' || *op == '\t'; op++)
		;
	if(strncmp(op, "MOV", 3) || !(a = strstr(op, ", ")) || !(e = strchr(a, ';')))
		return;
	if(in->src[0].type == RSX_FP_SRC_CONST)
		snprintf(buf, sizeof(buf), "%.*sADD%.*s, 0, %.*s%s", (int) (op - line), line, (int) (a - op - 3), op + 3,
				 (int) (e - a - 2), a + 2, e);
	else
		snprintf(buf, sizeof(buf), "%.*sADD%.*s, 0%s", (int) (op - line), line, (int) (e - op - 3), op + 3, e);
	free(G.lines[G.fline[i]]);
	G.lines[G.fline[i]] = strdup(buf);
}

/* Where in (instruction i or j of a straight run, or a copy of it) reads an input as operand k
   and other reads a temp there, reads instead the R register a "MOV Rn, f[...]" ahead of i copied
   all of that input into, if nothing up to j writes it again: the two then read the same. (A
   copy rounded to half, "MOVH", serves an instruction computing in half precision.) */
static void FpInputAsCopy(int i, int j, RsxFpInsn *in, const RsxFpInsn *other)
{
	int k, t, c, r;

	for(k = 0; k < in->nsrc; k++) {
		RsxFpSrc *s = &in->src[k];

		if(s->type != RSX_FP_SRC_INPUT || other->src[k].type != RSX_FP_SRC_TEMP || other->src[k].half)
			continue;
		r = FpRegOf(other->src[k].index, 0);
		for(t = i - 1; t >= 0; t--) {
			const RsxFpInsn *m = &G.fucode[t];

			if(m->flow || FpJoins(t + 1)) {
				t = -1;
				break;
			}
			if(!FpWriteMask(t, r))
				continue;
			if(m->op == RSX_FP_MOV && m->dst == r && !m->dstHalf && !m->halfOut && (m->prec == 0 || (m->prec == 1 && in->prec >= 1)) &&
			   m->mask == 15 && m->cond == RSX_FP_COND_TR && !m->sat && !m->scale &&
			   m->src[0].type == RSX_FP_SRC_INPUT && m->input == in->input && m->noPersp == in->noPersp &&
			   !m->src[0].neg && !m->src[0].abs) {
				for(c = 0; c < 4 && m->src[0].swz[c] == c; c++)
					;
				if(c == 4)
					break;
			}
			t = -1;
			break;
		}
		if(t < 0)
			continue;
		for(c = t + 1; c <= j; c++)
			if(c != i && c != j && FpWriteMask(c, r))
				break;
		if(c <= j)
			continue;
		s->type = RSX_FP_SRC_TEMP;
		s->index = r;
		s->half = 0;
	}
}

/* Joins instruction j (as y) into instruction i (as x; either may be a copy made an add, see
   CombineScalarsFp); 0 if it may not join. */
static int JoinScalars(int i, int j, const RsxFpInsn *x, const RsxFpInsn *y, char *gone)
{
	int d = x->dst, k, c, t, both, ok = 1, nconst = 0, copyWas, dr, ym = 0;
	RsxFpInsn *z;

	if(y->op != x->op || y->dst != d || y->dstHalf != x->dstHalf || (y->mask & x->mask) || y->prec != x->prec || y->fixedSrc != x->fixedSrc ||
	   y->sat != x->sat || y->scale != x->scale || y->bx2 != x->bx2 || y->cond != RSX_FP_COND_TR ||
	   y->ccUpdate || y->nsrc != x->nsrc || G.fline[j] < 0 || y->halfOut != x->halfOut)
		return 0;
	both = x->mask | y->mask;
	if(!FpPerElement(y, y->mask) || !FpPerElement(x, both))
		return 0;
	for(k = 0; k < x->nsrc && ok; k++) {
		const RsxFpSrc *a = &x->src[k], *b = &y->src[k];

		if(a->type != b->type || a->cut != b->cut)
			ok = 0;
		else if(a->type == RSX_FP_SRC_CONST) {
			nconst++;
			if((x->poolReg != 0) != (y->poolReg != 0) ||
			   (!x->poolReg && (x->constParam != y->constParam || a->neg != b->neg || a->abs != b->abs)))
				ok = 0;
		} else if(a->neg != b->neg || a->abs != b->abs || a->half != b->half ||
				  (a->type == RSX_FP_SRC_TEMP && a->index != b->index) ||
				  (a->type == RSX_FP_SRC_INPUT && (x->input != y->input || x->noPersp != y->noPersp)))
			ok = 0;
	}
	if(!ok || nconst > 1)
		return 0;
	/* the second moves up to the first (an H register is half of an R register: its elements) */
	dr = FpRegOf(d, y->dstHalf);
	for(c = 0; c < 4; c++)
		if((y->mask >> c) & 1)
			ym |= y->dstHalf ? 1 << ((d & 1) * 2 + (c >> 1)) : 1 << c;
	for(t = i + 1; t < j && ok; t++) {
		int r;

		if(gone[t])
			continue;
		if(G.fucode[t].flow || (FpReadMask(t, dr) | FpWriteMask(t, dr)) & ym)
			ok = 0;
		for(k = 0; k < y->nsrc && ok; k++)
			if(y->src[k].type == RSX_FP_SRC_TEMP) {
				r = FpRegOf(y->src[k].index, y->src[k].half);
				if(FpWriteMask(t, r) & FpReadMask(j, r))
					ok = 0;
			}
	}
	if(!ok)
		return 0;
	/* one instruction */
	z = &G.fucode[i];
	copyWas = z->op == RSX_FP_MOV && x->op == RSX_FP_ADD;
	*z = *x;
	for(k = 0; k < z->nsrc; k++) {
		RsxFpSrc *a = &z->src[k];
		const RsxFpSrc *b = &y->src[k];

		if(a->type == RSX_FP_SRC_CONST && z->poolReg) {
			float val[4], v;
			int el[4], m = 0;
			Operand o;

			for(c = 0; c < 4; c++) {
				const RsxFpInsn *from = (z->mask >> c) & 1 ? z : (y->mask >> c) & 1 ? y : NULL;
				const RsxFpSrc *fs;

				if(!from)
					continue;
				fs = &from->src[k];
				v = from->constVal[fs->swz[c]];
				if(fs->abs && v < 0)
					v = -v;
				if(fs->neg)
					v = -v;
				val[m] = v;
				el[m++] = c;
			}
			o = OpConst(val, m);
			for(c = 0; c < m; c++)
				a->swz[el[c]] = (unsigned char) o.swz[c];
			a->neg = a->abs = 0;
			z->poolReg = o.index - G.firstConst + 1;
			memcpy(z->constVal, G.pool[o.index - G.firstConst].v, sizeof(z->constVal));
		} else {
			for(c = 0; c < 4; c++)
				if((y->mask >> c) & 1)
					a->swz[c] = b->swz[c];
		}
	}
	z->mask = both;
	if(copyWas)
		FpLineCopyToAdd(i);
	for(k = 0; k < z->nsrc; k++) {
		int last = -1;

		/* the positions it does not write repeat the last one it does ("R1.xyyy") */
		for(c = 0; c < 4; c++)
			if((both >> c) & 1)
				last = z->src[k].swz[c];
			else if(last >= 0)
				z->src[k].swz[c] = (unsigned char) last;
		FpSetLineAnySrc(i, k);
	}
	FpSetLineDst(i);
	gone[j] = 1;
	return 1;
}

/*
 * Fragment programs: "ADDH R2.x, R1.x, -c[3].y; ADDH R2.y, R1.y, c[3].y" becomes "ADDH R2.xy, R1,
 * c[3].zy" (c[3].z now -1). Two instructions of a straight run computing other elements of one
 * register the same way (one operation, the same modifiers, each source the same register or
 * input with the same sign, or a constant) become one: the second's elements join the first,
 * where nothing between writes what the second reads, nor reads or writes what it writes, and
 * the second does not read the first's result. A copy joins an add of a literal as the add of 0
 * ("MOV R2.x, R1.x; ADD R2.y, R1.y, -1" becomes "ADD R2.xy, R1, {0, -1}"). Code generation
 * computes a vector constructor ("half2(uv.x - 1, uv.y + 1)") an element at a time; the reference
 * compiler computes it at once, in one ALU slot.
 */
static void CombineScalarsFp(void)
{
	int n = G.nfucode, i, j, any = 0;
	char *gone = (char *) calloc(n + 1, 1);

	for(i = 0; i < n; i++) {
		RsxFpInsn *x = &G.fucode[i];
		int d, xm;

		if(gone[i] || x->flow || x->dst == RSX_FP_NO_DST || x->cond != RSX_FP_COND_TR || x->ccUpdate ||
		   G.fline[i] < 0 || !FpPerElement(x, x->mask))
			continue;
		d = FpRegOf(x->dst, x->dstHalf);		/* (an H register: half of an R register) */
		if(d >= FP_LIVE_REGS || ((G.reserved >> d) & 1))
			continue;
		xm = FpWriteMask(i, d);
		for(j = i + 1; j < n; j++) {
			RsxFpInsn *y = &G.fucode[j], xc, yc;

			if(FpJoins(j))
				break;
			if(gone[j])
				continue;
			if(y->flow)
				break;
			if(!FpWriteMask(j, d)) {
				if(FpReadMask(j, d) & xm)
					break;		/* reads the first one's result: no later one may join */
				continue;
			}
			/* a write to the register: it joins, or nothing later may */
			if(FpReadMask(j, d) & xm)
				break;
			/* (on copies: JoinScalars changes the program only where they join) */
			xc = *x;
			yc = *y;
			if(xc.op != yc.op && !FpCopyAsAdd(&xc, &yc, &xc))
				FpCopyAsAdd(&yc, &xc, &yc);
			FpInputAsCopy(i, j, &xc, &yc);
			FpInputAsCopy(i, j, &yc, &xc);
			if(!JoinScalars(i, j, &xc, &yc, gone))
				break;
			any = 1;
		}
	}
	if(any)
		RemoveFpInsns(gone);
	free(gone);
}

/*
 * Fragment programs: a lookup repeated ("tex2D(t, uv).rgb" and later "tex2D(t, uv).a"), the same
 * unit read with the same coordinates in one straight run: the first writes the elements the
 * second does too, where those of its register hold nothing in between, and the second reads
 * them from it ("TEXR R0; MOVR R0.w, R0", as the reference compiler does), or goes when it
 * writes them to the same register. Not for halves, nor widening a lookup into an output.
 */
static int SameFpSrc(const RsxFpInsn *a, const RsxFpInsn *b, int k)
{
	const RsxFpSrc *x = &a->src[k], *y = &b->src[k];

	if(x->type != y->type || x->neg != y->neg || x->abs != y->abs || memcmp(x->swz, y->swz, 4))
		return 0;
	if(x->type == RSX_FP_SRC_TEMP)
		return x->index == y->index && x->half == y->half;
	if(x->type == RSX_FP_SRC_INPUT)
		return a->input == b->input && a->noPersp == b->noPersp;
	if(x->type == RSX_FP_SRC_CONST)
		return a->constParam == b->constParam && !memcmp(a->constVal, b->constVal, sizeof(a->constVal));
	return 0;
}

/* MergeLookupsFp: lookup i writes R register r2 that lookup j (the same, later) writes, also its
   elements need there; i's readers, each reading only i's elements of i's register, up to where
   those are written again or dead, read them in r2. Where r2's elements hold nothing else
   meanwhile; returns whether so (j then goes). */
static int LookupIntoOther(int i, int j, int need, const unsigned long long *lv, const unsigned long long *lo)
{
	RsxFpInsn *a = &G.fucode[i];
	int n = G.nfucode, r1 = a->dst, r2 = G.fucode[j].dst, m1 = a->mask, t, k, p, c, last = i, stop, inRun, nuse = 0;
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;

	for(t = i + 1; t < n && !G.fucode[t].flow && G.fline[t] >= 0 && !FpJoins(t); t++) {
		const RsxFpInsn *q = &G.fucode[t];

		for(k = 0; k < q->nsrc; k++) {
			const RsxFpSrc *s = &q->src[k];
			int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask), reads = 0;

			if(s->type != RSX_FP_SRC_TEMP || FpRegOf(s->index, s->half) != r1)
				continue;
			for(p = 0; p < 4; p++)
				if((pos >> p) & 1)
					reads |= 1 << (s->half ? (s->index & 1) * 2 + (s->swz[p] >> 1) : s->swz[p]);
			if(!(reads & m1))
				continue;
			if(s->half || (reads & ~m1)) {
				free(use);
				return 0;		/* read with other elements of its register */
			}
			use[nuse] = t;
			useK[nuse++] = k;
			last = t;
		}
		if(FpWriteMask(t, r1) & m1)
			break;
	}
	stop = t;
	inRun = stop < n && !G.fucode[stop].flow && G.fline[stop] >= 0 && !FpJoins(stop);
	/* what is left of the value at the stop: dead */
	for(c = 0; c < 4; c++) {
		if(!((m1 >> c) & 1) || (inRun && FpWritesReg(stop, r1, c)))
			continue;
		if(inRun ? FP_LIVE_BIT(lo + (size_t) stop * FP_LIVE_WORDS, r1 * 4 + c) :
			FP_LIVE_BIT(lo + (size_t) (stop - 1) * FP_LIVE_WORDS, r1 * 4 + c)) {
			free(use);
			return 0;
		}
	}
	if(!nuse) {
		free(use);
		return 0;
	}
	/* r2: i's elements free from i up to the last reader, j's up to j (from there on they hold the value) */
	for(c = 0; c < 4; c++) {
		int both = (m1 >> c) & (need >> c) & 1;
		int end = (m1 >> c) & 1 ? (both && j > last ? j : last) : (need >> c) & 1 ? j : -1;

		if(end < 0)
			continue;
		if(FP_LIVE_BIT(lo + (size_t) i * FP_LIVE_WORDS, r2 * 4 + c)) {
			free(use);
			return 0;
		}
		for(t = i + 1; t <= end; t++)
			if(((!both || t <= j) && FP_LIVE_BIT(lv + (size_t) t * FP_LIVE_WORDS, r2 * 4 + c)) ||
			   (t < end && !(both && t == j) && FpWritesReg(t, r2, c))) {
				free(use);
				return 0;
			}
	}
	a->dst = r2;
	a->mask = m1 | need;
	FpSetLineDst(i);
	for(k = 0; k < nuse; k++) {
		G.fucode[use[k]].src[useK[k]].index = r2;
		FpSetLineSrc(use[k], useK[k]);
	}
	free(use);
	return 1;
}

static void MergeLookupsFp(void)
{
	int n = G.nfucode, i, j, k, t, c, r1, r2, add, need, ok, any = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	char *gone = (char *) calloc(n + 1, 1);

	FpLiveness(lv, lo);
	for(j = 0; j < n; j++) {
		RsxFpInsn *b = &G.fucode[j];

		if(!IsFpLookup(b->op) || b->flow || G.fline[j] < 0 || b->dst == RSX_FP_NO_DST || b->dstHalf ||
		   b->cond != RSX_FP_COND_TR || b->ccUpdate || b->sat || b->scale || (r2 = b->dst) >= FP_LIVE_REGS)
			continue;
		/* the elements read after it (dead ones go later: DropDeadResultsFp) */
		for(need = 0, c = 0; c < 4; c++)
			if(((b->mask >> c) & 1) && FP_LIVE_BIT(lo + (size_t) j * FP_LIVE_WORDS, r2 * 4 + c))
				need |= 1 << c;
		if(!need)
			continue;
		for(i = j - 1; i >= 0 && !G.fucode[i].flow && G.fline[i] >= 0 && !FpJoins(i + 1); i--) {
			RsxFpInsn *a = &G.fucode[i];

			if(gone[i] || a->op != b->op || a->texUnit != b->texUnit || a->prec != b->prec || a->fixedSrc != b->fixedSrc || a->halfOut != b->halfOut ||
			   a->nsrc != b->nsrc || a->dst == RSX_FP_NO_DST || a->dstHalf || a->cond != RSX_FP_COND_TR ||
			   a->ccUpdate || a->sat || a->scale || (r1 = a->dst) >= FP_LIVE_REGS || ((G.reserved >> r1) & 1))
				continue;
			for(k = 0; k < a->nsrc && SameFpSrc(a, b, k); k++)
				;
			if(k < a->nsrc)
				continue;
			/* the coordinates as they were, the first's elements kept, the new ones free */
			add = need & ~a->mask;
			ok = 1;
			for(t = i; t < j && ok; t++)
				for(k = 0; k < a->nsrc; k++) {
					const RsxFpSrc *s = &a->src[k];
					int pos = RsxFpReadPositions(a->op, k, a->mask | b->mask), reads = 0, p;

					if(s->type != RSX_FP_SRC_TEMP)
						continue;
					for(p = 0; p < 4; p++)
						if((pos >> p) & 1)
							reads |= 1 << (s->half ? (s->index & 1) * 2 + (s->swz[p] >> 1) : s->swz[p]);
					if(FpWriteMask(t, FpRegOf(s->index, s->half)) & reads)
						ok = 0;
				}
			if(!ok)
				break;			/* another place looked up */
			for(t = i + 1; t < j && ok; t++) {
				if(FpWriteMask(t, r1) & (need & a->mask))
					ok = 0;
				for(c = 0; c < 4; c++)
					if(((add >> c) & 1) && (FpWritesReg(t, r1, c) || FP_LIVE_BIT(lv + (size_t) t * FP_LIVE_WORDS, r1 * 4 + c)))
						ok = 0;
			}
			for(c = 0; c < 4 && ok; c++)
				if(((add >> c) & 1) && FP_LIVE_BIT(lo + (size_t) i * FP_LIVE_WORDS, r1 * 4 + c))
					ok = 0;
			if(!ok) {
				/* or the first writes the second's register, its own readers reading it there */
				if(r1 != r2 && !((G.reserved >> r2) & 1) && !((G.reserved >> r1) & 1) &&
				   LookupIntoOther(i, j, need, lv, lo)) {
					gone[j] = 1;
					any = 1;
					FpLiveness(lv, lo);
				}
				break;
			}
			a->mask |= need;
			FpSetLineDst(i);
			b->mask = need;
			if(r1 == r2) {
				gone[j] = 1;
			} else {
				char *line = G.lines[G.fline[j]], *o, *dt, *de, buf[256];

				b->op = RSX_FP_MOV;
				b->texUnit = 0;	/* as every instruction that is not a lookup: the encoder takes 0-15 */
				b->halfOut = 0;
				b->nsrc = 1;
				b->src[0].type = RSX_FP_SRC_TEMP;
				b->src[0].index = r1;
				b->src[0].half = 0;
				b->src[0].neg = b->src[0].abs = 0;
				for(c = 0; c < 4; c++)
					b->src[0].swz[c] = (unsigned char) c;
				/* its destination as it was written (an output's name), reading R r1 */
				for(o = line; *o == ' ' || *o == '\t'; o++)
					;
				for(dt = o; *dt && *dt != ' '; dt++)
					;
				while(*dt == ' ')
					dt++;
				if(!(de = strstr(dt, ", ")))
					de = dt;
				snprintf(buf, sizeof(buf), "%.*s%-7s %.*s, R%d;", (int) (o - line), line,
						 b->prec == 1 ? "MOVH" : b->prec == 2 ? "MOVX" : b->prec == 3 ? "MOVB" : "MOV", (int) (de - dt), dt, r1);
				free(G.lines[G.fline[j]]);
				G.lines[G.fline[j]] = strdup(buf);
			}
			any = 1;
			FpLiveness(lv, lo);
			break;
		}
	}
	if(any)
		RemoveFpInsns(gone);
	free(lv);
	free(lo);
	free(gone);
}

/*
 * Fragment programs: results nothing reads (FpUsefulLiveness: nor only their own computation). An
 * instruction that sets the condition register and
 * whose register result is dead writes the condition register alone ("MAXC R5.x" to "MAXC
 * RC.x"), as the reference compiler writes it: the register no longer ties it to the other
 * values of that register. One whose condition register elements are overwritten before any
 * test leaves the condition register alone; one with neither result goes.
 */
static void DropDeadResultsFp(void)
{
	int n, i, c, changed;
	unsigned long long *lv, *lo;
	char *gone, *inLoop;

	do {
		n = G.nfucode;
		changed = 0;
		lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
		lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
		gone = (char *) calloc(n + 1, 1);
		inLoop = (char *) calloc(n + 1, 1);
		for(i = 0; i < n; i++) {
			const RsxFpInsn *in = &G.fucode[i];

			if(in->flow && (in->op == RSX_FP_LOOP || in->op == RSX_FP_REP))
				for(c = i; c < n && c <= in->endTarget; c++)
					inLoop[c] = 1;
		}
		FpUsefulLiveness(lv, lo, NULL);
		for(i = 0; i < n; i++) {
			RsxFpInsn *in = &G.fucode[i];
			const unsigned long long *out = lo + i * FP_LIVE_WORDS;
			int regLive = 0, ccLive = 0, r;

			if(in->flow || in->op == RSX_FP_KIL || G.fline[i] < 0)
				continue;
			if(in->dst != RSX_FP_NO_DST) {
				r = FpRegOf(in->dst, in->dstHalf);
				if(r >= FP_LIVE_REGS)
					continue;
				for(c = 0; c < 4; c++)
					if((in->mask >> c) & 1)
						regLive |= (int) FP_LIVE_BIT(out, r * 4 + (in->dstHalf ? (in->dst & 1) * 2 + (c >> 1) : c));
			}
			if(in->ccUpdate)
				for(c = 0; c < 4; c++)
					if((in->mask >> c) & 1)
						ccLive |= (int) FP_LIVE_BIT(out, FP_LIVE_CC + c);
			if(!regLive && !ccLive) {
				gone[i] = 1;
				changed = 1;
			} else if(regLive && !in->ccUpdate && !in->dstHalf && in->cond == RSX_FP_COND_TR &&
					  IsFpLookup(in->op) && !inLoop[i]) {
				/* elements nothing reads: not written ("TEX R1.z" for a lookup read in z), as the
				   reference compiler writes them. (Not in a loop: the elements freed take other
				   values there, which measured as tying the lookups down.) */
				int live = 0;

				r = FpRegOf(in->dst, 0);
				for(c = 0; c < 4; c++)
					if(((in->mask >> c) & 1) && FP_LIVE_BIT(out, r * 4 + c))
						live |= 1 << c;
				if(live != in->mask && !((G.reserved >> r) & 1)) {
					in->mask = live;
					FpSetLineDst(i);
					changed = 1;
				}
			} else if(regLive && !in->ccUpdate && !in->dstHalf && in->cond == RSX_FP_COND_TR &&
					  !IsFpLookup(in->op) && inLoop[i]) {
				/* elements of a computation nothing needs, in a loop: not written ("MAD R2.xyz"
				   for a value whose w only its own computation reads), which frees the other half
				   of its pass. (Out of loops what is computed there already fits; narrowing more
				   measured as more passes.) */
				int live = 0;

				r = FpRegOf(in->dst, 0);
				for(c = 0; c < 4; c++)
					if(((in->mask >> c) & 1) && FP_LIVE_BIT(out, r * 4 + c))
						live |= 1 << c;
				if(live != in->mask && !((G.reserved >> r) & 1)) {
					in->mask = live;
					FpSetLineDst(i);
					changed = 1;
				}
			} else if(in->ccUpdate && !ccLive) {
				in->ccUpdate = 0;
				FpClearLineCC(G.fline[i]);
				changed = 1;
			} else if(in->dst != RSX_FP_NO_DST && !regLive && in->ccUpdate && !in->dstHalf) {
				in->dst = RSX_FP_NO_DST;
				FpSetLineCCMask(G.fline[i], in->mask);
				changed = 1;
			}
		}
		if(changed)
			RemoveFpInsns(gone);
		free(lv);
		free(lo);
		free(gone);
		free(inLoop);
	} while(changed);
}

/* Fragment programs: rewrites the swizzle of source k in instruction i's listing line from the
   instruction. */
static void FpSetLineSwz(int i, int k)
{
	const RsxFpSrc *s = &G.fucode[i].src[k];
	char *line = G.lines[G.fline[i]], *a, *b, *e, buf[256], swz[8];
	int t;

	if(!(a = strchr(line, ' ')))
		return;
	while(*a == ' ')
		a++;
	for(t = 0; t <= k; t++) {
		if(!(a = strstr(a, ", ")))
			return;
		a += 2;
	}
	for(b = a; *b && *b != ',' && *b != ';'; b++)
		;
	e = b;
	if(e > a && e[-1] == '|')
		e--;
	/* the end of the register's name: past a closing bracket, or the letters and digits */
	{
		char *d = e;

		while(d > a && strchr("xyzw", d[-1]))
			d--;
		if(d > a && d[-1] == '.')
			e = d - 1;
	}
	SwizzleText(swz, s->swz);
	snprintf(buf, sizeof(buf), "%.*s%s%s", (int) (e - line), line, swz, e + (b > e && *e == '.' ? (int) strspn(e + 1, "xyzw") + 1 : 0));
	free(G.lines[G.fline[i]]);
	G.lines[G.fline[i]] = strdup(buf);
}

/* Does an instruction computing element c alone compute it in element e, each source read where
   the result goes (a per-element operation) or where it was (a dot product, a scalar
   operation)? */
static int FpMovesElement(const RsxFpInsn *in, int c, int e)
{
	int k, a, b;

	for(k = 0; k < in->nsrc; k++) {
		a = RsxFpReadPositions(in->op, k, 1 << c);
		b = RsxFpReadPositions(in->op, k, 1 << e);
		if(!(a == 1 << c && b == 1 << e) && a != b)
			return 0;
	}
	return 1;
}

/* Can instruction i write its one element to another element of its register, its sources
   following? */
static int FpMovableDef(const RsxFpInsn *in)
{
	if(in->flow || in->ccUpdate || in->cond != RSX_FP_COND_TR || in->dstHalf || in->dst == RSX_FP_NO_DST ||
	   (in->mask & (in->mask - 1)) || !in->mask)
		return 0;
	switch(in->op) {
	case RSX_FP_MOV: case RSX_FP_MUL: case RSX_FP_ADD: case RSX_FP_MAD: case RSX_FP_MIN: case RSX_FP_MAX:
	case RSX_FP_SLT: case RSX_FP_SGE: case RSX_FP_SLE: case RSX_FP_SGT: case RSX_FP_SNE: case RSX_FP_SEQ:
	case RSX_FP_FRC: case RSX_FP_FLR: case RSX_FP_LRP: case RSX_FP_DIV: case RSX_FP_DIVSQ:
	case RSX_FP_DP2: case RSX_FP_DP3: case RSX_FP_DP4: case RSX_FP_DP2A:
	case RSX_FP_RCP: case RSX_FP_RSQ: case RSX_FP_EX2: case RSX_FP_LG2: case RSX_FP_SIN: case RSX_FP_COS:
		return 1;
	}
	return 0;
}

/* The instruction that wrote what instruction i reads at position p of its source k, in i's straight
   run, unconditional; -1 where there is none such. */
static int FpValueWriter(int i, int k, int p)
{
	const RsxFpSrc *s = &G.fucode[i].src[k];
	int r, parts, t;

	if(s->type != RSX_FP_SRC_TEMP || s->neg || s->abs)
		return -1;
	r = FpRegOf(s->index, s->half);
	parts = 1 << (s->half ? (s->index & 1) * 2 + (s->swz[p] >> 1) : s->swz[p]);
	for(t = i - 1; t >= 0 && !FpJoins(t + 1); t--) {
		const RsxFpInsn *q = &G.fucode[t];

		if(q->flow || G.fline[t] < 0)
			return -1;
		if(!(FpWriteMask(t, r) & parts))
			continue;
		if(q->cond != RSX_FP_COND_TR || q->dstHalf != s->half || q->dst != s->index || !((q->mask >> s->swz[p]) & 1))
			return -1;
		return t;
	}
	return -1;
}

/* Is what instruction i reads at position p of its source k 0 or 1: a comparison's result, or a
   product or the larger of two such? */
static int FpIsBool(int i, int k, int p, int depth)
{
	int t = FpValueWriter(i, k, p), c;

	if(t < 0)
		return 0;
	if(FpSetOp(G.fucode[t].op))
		return !G.fucode[t].scale;
	if((G.fucode[t].op != RSX_FP_MUL && G.fucode[t].op != RSX_FP_MAX) || G.fucode[t].scale || depth > 8)
		return 0;
	c = G.fucode[i].src[k].swz[p];
	return FpIsBool(t, 0, c, depth + 1) && FpIsBool(t, 1, c, depth + 1);
}

/* Is the left operand of the && or || instruction i 0 or 1 where it counts? It is a bool: all of its
   writes are looked at, conditional ones too, up to one that is not. Where none of them ran, what
   is there is of no use (the condition is one of an if around all this that is not taken) and the
   result may be either, but no other number. A uniform is what the application makes it. */
static int FpLeftBool(int i, int p)
{
	const RsxFpSrc *s = &G.fucode[i].src[0];
	int r, parts, t, k, c, any = 0;

	if(s->type != RSX_FP_SRC_TEMP || s->half || s->neg || s->abs)
		return 0;
	r = s->index;
	c = s->swz[p];
	parts = 1 << c;
	for(t = i - 1; t >= 0 && !FpJoins(t + 1); t--) {
		const RsxFpInsn *q = &G.fucode[t];

		if(q->flow || G.fline[t] < 0)
			return 0;
		if(!(FpWriteMask(t, r) & parts))
			continue;
		if(q->dstHalf || q->scale)
			return 0;
		if(q->op == RSX_FP_MOV && q->src[0].type == RSX_FP_SRC_CONST && q->constParam < 0) {
			float v = q->constVal[q->src[0].swz[c]];

			if(v != 0.0f && (v != 1.0f || q->src[0].neg))
				return 0;
		} else if(!FpSetOp(q->op) && !((q->op == RSX_FP_MUL || q->op == RSX_FP_MAX) && q->tag)) {
			return 0;
		} else if(!FpSetOp(q->op)) {
			for(k = 0; k < 2; k++)
				if(q->src[k].type != RSX_FP_SRC_TEMP)
					return 0;
		}
		any = 1;
		if(q->cond == RSX_FP_COND_TR)
			return 1;
	}
	return any && t < 0;
}

/*
 * Fragment programs: "a && !b" as one comparison. Conditions in registers are 0 or 1, and "SEQ
 * R1.y, R1.z, 0; MUL R5.z, R3.w, R1.y" is "SGT R5.z, R3.w, R1.z"; "a || !b", with MAX, is SGE. The
 * instruction does not wait for the SEQ, which often has no other reader. (Comparing what b
 * compared the other way round would be another value for a NaN.) An if in an else, or behind a
 * return or a break made into conditional writes, has such conditions.
 */
static void AndNotFp(void)
{
	int i, k, p, t, u, r;

	for(i = 1; i < G.nfucode; i++) {
		RsxFpInsn *q = &G.fucode[i];

		if(q->flow || (q->op != RSX_FP_MUL && q->op != RSX_FP_MAX) || G.fline[i] < 0 || q->nsrc != 2 || q->scale ||
		   !q->mask || (q->mask & (q->mask - 1)))
			continue;
		for(p = 0; !((q->mask >> p) & 1); p++)
			;
		for(k = 0; k < 2; k++) {
			const RsxFpInsn *n;
			RsxFpSrc b, a;
			int c = q->src[k].swz[p], z, e;

			if((t = FpValueWriter(i, k, p)) < 0)
				continue;
			n = &G.fucode[t];
			if(n->op != RSX_FP_SEQ || n->scale || n->nsrc != 2)
				continue;
			for(z = 0; z < 2; z++)
				if(n->src[z].type == RSX_FP_SRC_CONST && n->constParam < 0 && n->constVal[n->src[z].swz[c]] == 0.0f)
					break;
			if(z == 2 || !FpIsBool(t, 1 - z, c, 0) ||
			   !(FpIsBool(i, 1 - k, p, 0) || (k == 1 && q->tag && FpLeftBool(i, p))))
				continue;
			/* b still as the SEQ read it */
			b = n->src[1 - z];
			e = b.swz[c];
			r = FpRegOf(b.index, b.half);
			for(u = t; u < i && !(FpWriteMask(u, r) & 1 << (b.half ? (b.index & 1) * 2 + (e >> 1) : e)); u++)
				;
			if(u < i)
				continue;
			memset(b.swz, e, sizeof(b.swz));
			a = q->src[1 - k];
			q->src[0] = a;
			q->src[1] = b;
			memcpy(G.lines[G.fline[i]], q->op == RSX_FP_MUL ? "SGT" : "SGE", 3);
			q->op = q->op == RSX_FP_MUL ? RSX_FP_SGT : RSX_FP_SGE;
			FpSetLineAnySrc(i, 0);
			FpSetLineAnySrc(i, 1);
			break;
		}
	}
	for(i = 0; i < G.nfucode; i++)
		G.fucode[i].tag = 0;
}

/*
 * Fragment programs: values read together in one register. SCB of a pass and SCT of the next
 * read at most two registers together, so an instruction reading two registers costs more
 * than one reading two elements of one (the reference compiler keeps a loop's scalars in the
 * elements of one register). A scalar value written and read within one straight run moves to
 * a free element of a register its readers read anyway, where that element holds nothing all
 * along the value's life, within the registers the program has. Its write moves to that element
 * (a per-element operation's sources follow); its readers read only it of its register.
 */
/*
 * The readers of the one element c that instruction i writes to R register r, in its straight
 * run, up to where the element is written again or dead (use[k], reading it as source useK[k]),
 * each reading that element alone of r; their number, -1 if the value cannot move (read some
 * other way, or past the run). *last: the last reader.
 */
static int FpScalarReaders(int i, int r, int c, const unsigned long long *lv, const unsigned long long *lo,
						   int *use, int *useK, int *last)
{
	int n = G.nfucode, t, k, p, ok = 1, nuse = 0;

	*last = -1;
	for(t = i + 1; t < n && ok; t++) {
			const RsxFpInsn *q = &G.fucode[t];

			if(q->flow || FpJoins(t)) {
				ok = !FP_LIVE_BIT(lo + (t - 1) * FP_LIVE_WORDS, r * 4 + c);
				break;
			}
			for(k = 0; k < q->nsrc; k++) {
				const RsxFpSrc *s = &q->src[k];
				int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask), reads = 0;

				if(s->type != RSX_FP_SRC_TEMP || FpRegOf(s->index, s->half) != r)
					continue;
				for(p = 0; p < 4; p++)
					if((pos >> p) & 1)
						reads |= 1 << (s->half ? (s->index & 1) * 2 + (s->swz[p] >> 1) : s->swz[p]);
				if(!(reads & (1 << c)))
					continue;
				if(s->half || reads != 1 << c || G.fline[t] < 0) {
					ok = 0;			/* read with other elements of its register */
					break;
				}
				use[nuse] = t;
				useK[nuse++] = k;
				*last = t;
			}
			if(FpWritesReg(t, r, c) || !FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + c))
				break;
	}
	if(!ok || t == n || !nuse || G.fucode[t].flow)
		return -1;
	if(FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + c) &&
	   (!FpWritesReg(t, r, c) || G.fucode[t].cond != RSX_FP_COND_TR || G.fucode[t].dstHalf))
		return -1;			/* a write keeping it where it does not run: read later */
	return nuse;
}

/* Is element e of R register rr free from instruction i's write to its reader last: nothing live
   in it, nothing writing it? */
static int FpElementFree(int i, int last, int rr, int e, const unsigned long long *lv, const unsigned long long *lo)
{
	int t;

	for(t = i; t <= last; t++) {
		if(t > i && FP_LIVE_BIT(lv + t * FP_LIVE_WORDS, rr * 4 + e))
			return 0;
		if(t > i && t < last && FpWritesReg(t, rr, e))
			return 0;
		if(FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, rr * 4 + e) && t < last)
			return 0;
	}
	return 1;
}

/* Moves the one element c instruction i writes to element e of R register rr, and its readers
   use[0..nuse-1] (source useK[k]) along (in code, and in the listing where lines). */
static void FpMoveScalar(RsxFpInsn *code, int i, int c, int rr, int e, const int *use, const int *useK, int nuse,
						 int lines)
{
	RsxFpInsn *d = &code[i];
	int k, p;

	if(e != c) {
		for(k = 0; k < d->nsrc; k++)
			if(RsxFpReadPositions(d->op, k, 1 << c) == 1 << c) {
				d->src[k].swz[e] = d->src[k].swz[c];		/* follows the result */
				if(lines && (d->src[k].type == RSX_FP_SRC_TEMP || d->src[k].type == RSX_FP_SRC_INPUT ||
							 d->src[k].type == RSX_FP_SRC_CONST))
					FpSetLineSwz(i, k);
			}
		d->mask = 1 << e;
	}
	d->dst = rr;
	if(lines) {
		char *l = G.lines[G.fline[i]], *a = strchr(l, ' '), *b, buf[256];

		if(a) {
			while(*a == ' ')
				a++;
			for(b = a; *b && *b != ',' && *b != '('; b++)
				;
			snprintf(buf, sizeof(buf), "%.*sR%d.%c%s", (int) (a - l), l, rr, "xyzw"[e], b);
			free(G.lines[G.fline[i]]);
			G.lines[G.fline[i]] = strdup(buf);
		}
	}
	for(k = 0; k < nuse; k++) {
		RsxFpSrc *s = &code[use[k]].src[useK[k]];

		s->index = rr;
		for(p = 0; p < 4; p++)
			s->swz[p] = (unsigned char) e;
		if(lines)
			FpSetLineSrc(use[k], useK[k]);
	}
}

/* The packing passes: the program's highest register, where it has more than six and lookups
   (each register past six slows its lookups): a value there moves to free elements of any lower
   register, emptying it. -1: none. */
static int FpPackTopReg(void)
{
	int i, n = G.nfucode, top = FpUnusedTemp() - 1, lookups = 0;

	if(top < 6 || ((G.reserved >> top) & 1))
		return -1;
	for(i = 0; i < n; i++)
		if(!G.fucode[i].flow && IsFpLookup(G.fucode[i].op))
			lookups = 1;
	return lookups ? top : -1;
}

static void PackScalarsFp(void)
{
	int n = G.nfucode, i, t, k, c, any = 0, moved;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3, nuse;

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *d = &G.fucode[i];
		int r, last = -1, best = -1, bestC = -1, bestScore, score, rr, cc, cur;

		if(!FpMovableDef(d) || G.fline[i] < 0 || d->dst >= FP_LIVE_REGS || ((G.reserved >> d->dst) & 1))
			continue;
		r = d->dst;
		for(c = 0; !((d->mask >> c) & 1); c++)
			;
		nuse = FpScalarReaders(i, r, c, lv, lo, use, useK, &last);
		if(nuse < 0)
			continue;
		/* the registers its readers read besides it */
		cur = 0;
		for(k = 0; k < nuse; k++) {
			const RsxFpInsn *q = &G.fucode[use[k]];
			int j;

			for(j = 0; j < q->nsrc; j++)
				if(j != useK[k] && q->src[j].type == RSX_FP_SRC_TEMP && FpRegOf(q->src[j].index, q->src[j].half) == r)
					cur++;
		}
		bestScore = r == FpPackTopReg() ? -1 : cur;
		for(rr = 0; rr < G.maxTemp && rr < FP_LIVE_REGS; rr++) {
			if(rr == r || (bestScore < 0 && rr > r))
				continue;
			score = 0;
			for(k = 0; k < nuse; k++) {
				const RsxFpInsn *q = &G.fucode[use[k]];
				int j;

				for(j = 0; j < q->nsrc; j++)
					if(j != useK[k] && q->src[j].type == RSX_FP_SRC_TEMP && FpRegOf(q->src[j].index, q->src[j].half) == rr) {
						score++;
						break;
					}
			}
			if(score <= bestScore)
				continue;
			for(cc = 0; cc < 4; cc++) {
				int e = (c + cc) & 3;

				if(e != c && !FpMovesElement(d, c, e))
					continue;
				if(FpElementFree(i, last, rr, e, lv, lo)) {
					best = rr;
					bestC = e;
					bestScore = score;
					break;
				}
			}
		}
		if(best < 0)
			continue;
		FpMoveScalar(G.fucode, i, c, best, bestC, use, useK, nuse, 1);
		any = 1;
		FpLiveness(lv, lo);
	}
	(void) moved;
	(void) any;
	free(lv);
	free(lo);
	free(use);
}

/*
 * Fragment programs: vectors read together in one register, as PackScalarsFp does for scalars.
 * A value of two or three elements that a per-element operation writes and that is read within
 * one straight run moves to free elements of a register its readers read anyway, so a reader
 * that read three registers reads two (a third read takes SCT in its pass): the reference
 * compiler's normal mapping "MADR R0.xyw, R0.x, f[TEX6].xyzz, R2.xyzz; MADR R0.xyz, R2, R0.z,
 * R0.xywz" keeps a partial sum in the elements of the texel it has used. Each element goes to
 * one of the new register's elements that is free all along the value's life (its own where
 * it can); the write's sources follow its elements, and the readers' swizzles follow the value.
 */
/* Can instruction in, writing elements mask, write them elsewhere with its sources following? */
static int FpMovableVecDef(const RsxFpInsn *in)
{
	if(in->flow || in->ccUpdate || in->cond != RSX_FP_COND_TR || in->dstHalf || in->dst == RSX_FP_NO_DST ||
	   in->halfOut || !in->mask || in->mask == 15 || !(in->mask & (in->mask - 1)))
		return 0;
	switch(in->op) {
	case RSX_FP_MOV: case RSX_FP_MUL: case RSX_FP_ADD: case RSX_FP_MAD: case RSX_FP_MIN: case RSX_FP_MAX:
	case RSX_FP_SLT: case RSX_FP_SGE: case RSX_FP_SLE: case RSX_FP_SGT: case RSX_FP_SNE: case RSX_FP_SEQ:
	case RSX_FP_FRC: case RSX_FP_FLR: case RSX_FP_LRP: case RSX_FP_DIV: case RSX_FP_DIVSQ:
		return 1;
	}
	return 0;
}

/* Can instruction in, written to an H register, write its elements elsewhere with its sources
   following (PackHalvesFp)? */
static int FpHalfMovable(const RsxFpInsn *in)
{
	if(in->flow || in->ccUpdate || in->cond != RSX_FP_COND_TR || in->dst == RSX_FP_NO_DST || in->halfOut ||
	   !in->mask)
		return 0;
	switch(in->op) {
	case RSX_FP_MOV: case RSX_FP_MUL: case RSX_FP_ADD: case RSX_FP_MAD: case RSX_FP_MIN: case RSX_FP_MAX:
	case RSX_FP_SLT: case RSX_FP_SGE: case RSX_FP_SLE: case RSX_FP_SGT: case RSX_FP_SNE: case RSX_FP_SEQ:
	case RSX_FP_FRC: case RSX_FP_FLR: case RSX_FP_LRP: case RSX_FP_DIV: case RSX_FP_DIVSQ:
	case RSX_FP_DP2: case RSX_FP_DP3: case RSX_FP_DP4: case RSX_FP_DP2A:
	case RSX_FP_RCP: case RSX_FP_RSQ: case RSX_FP_EX2: case RSX_FP_LG2: case RSX_FP_SIN: case RSX_FP_COS:
		return 1;
	}
	return 0;
}

/* The readers of the elements mask instruction i writes to R register r, in its straight run,
   up to where they are all dead or written again (use[k], source useK[k]: room for three of every
   instruction, that is its sources), each reading only
   elements of the value from r; their number, -1 if the value cannot move. *last: the last. */
static int FpVectorReaders(int i, int r, int mask, const unsigned long long *lv, const unsigned long long *lo,
						   int *use, int *useK, int *last)
{
	int n = G.nfucode, t, k, p, c, ok = 1, nuse = 0, live;

	*last = -1;
	for(t = i + 1; t < n && ok; t++) {
		const RsxFpInsn *q = &G.fucode[t];

		if(q->flow || FpJoins(t)) {
			for(c = 0; c < 4; c++)
				if(((mask >> c) & 1) && FP_LIVE_BIT(lo + (t - 1) * FP_LIVE_WORDS, r * 4 + c))
					ok = 0;
			break;
		}
		for(k = 0; k < q->nsrc; k++) {
			const RsxFpSrc *s = &q->src[k];
			int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask), reads = 0;

			if(s->type != RSX_FP_SRC_TEMP || FpRegOf(s->index, s->half) != r)
				continue;
			for(p = 0; p < 4; p++)
				if((pos >> p) & 1)
					reads |= 1 << (s->half ? (s->index & 1) * 2 + (s->swz[p] >> 1) : s->swz[p]);
			if(!(reads & mask))
				continue;
			if(s->half || (reads & ~mask) || G.fline[t] < 0) {
				ok = 0;			/* read with other elements of its register */
				break;
			}
			use[nuse] = t;
			useK[nuse++] = k;
			*last = t;
		}
		live = 0;
		for(c = 0; c < 4; c++)
			if(((mask >> c) & 1) && FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + c))
				live = 1;
		for(c = 0; c < 4 && ok; c++)
			if(((mask >> c) & 1) && FpWritesReg(t, r, c))
				break;
		if(c < 4 || !live)
			break;
	}
	if(!ok || t == n || !nuse || G.fucode[t].flow)
		return -1;
	for(c = 0; c < 4; c++)
		if(((mask >> c) & 1) && FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + c) &&
		   (!FpWritesReg(t, r, c) || G.fucode[t].cond != RSX_FP_COND_TR || G.fucode[t].dstHalf))
			return -1;			/* partly written again, the rest still read: not one value */
	return nuse;
}

/* Moves the value instruction i writes to register dst (H where it writes H), each element c to
   to[c]: the write's sources follow its elements, and its nuse readers (use, useK) read it there
   (in the listing too where lines). */
static void FpMoveVector(int i, int dst, const int *to, const int *use, const int *useK, int nuse, int lines)
{
	RsxFpInsn *d = &G.fucode[i];
	RsxFpSrc old[3];
	int newMask = 0, c, k, p;

	memcpy(old, d->src, sizeof(old));
	for(c = 0; c < 4; c++)
		if((d->mask >> c) & 1)
			newMask |= 1 << to[c];
	for(k = 0; k < d->nsrc; k++) {
		int moved = 0;

		for(c = 0; c < 4; c++)
			if(((d->mask >> c) & 1) && RsxFpReadPositions(d->op, k, 1 << c) == 1 << c) {
				d->src[k].swz[to[c]] = old[k].swz[c];		/* follows the result */
				moved = 1;
			}
		if(lines && moved && (d->src[k].type == RSX_FP_SRC_TEMP || d->src[k].type == RSX_FP_SRC_INPUT ||
					 d->src[k].type == RSX_FP_SRC_CONST))
			FpSetLineSwz(i, k);
	}
	d->mask = newMask;
	d->dst = dst;
	if(lines)
		FpSetLineDst(i);
	for(k = 0; k < nuse; k++) {
		RsxFpInsn *q = &G.fucode[use[k]];
		RsxFpSrc *s = &q->src[useK[k]];
		int pos = RsxFpReadPositions(q->op, useK[k], q->op == RSX_FP_KIL ? 15 : q->mask);

		s->index = dst;
		for(p = 0; p < 4; p++)
			if((pos >> p) & 1)
				s->swz[p] = (unsigned char) to[s->swz[p]];
		if(lines)
			FpSetLineSrc(use[k], useK[k]);
	}
}

static void PackVectorsFp(void)
{
	int n = G.nfucode, i, k, c, e, p;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3, nuse;

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *d = &G.fucode[i];
		int r, last, cur, rr, score, best = -1, bestScore, bestMap[4], map[4], elems[4], ne, m, a, ok, same,
			bestSame = -1, top;

		if(!FpMovableVecDef(d) || G.fline[i] < 0 || d->dst >= FP_LIVE_REGS || ((G.reserved >> d->dst) & 1))
			continue;
		r = d->dst;
		nuse = FpVectorReaders(i, r, d->mask, lv, lo, use, useK, &last);
		if(nuse < 0)
			continue;
		for(ne = 0, c = 0; c < 4; c++)
			if((d->mask >> c) & 1)
				elems[ne++] = c;
		/* the registers its readers read besides it */
		cur = 0;
		for(k = 0; k < nuse; k++) {
			const RsxFpInsn *q = &G.fucode[use[k]];
			int j;

			for(j = 0; j < q->nsrc; j++)
				if(j != useK[k] && q->src[j].type == RSX_FP_SRC_TEMP && FpRegOf(q->src[j].index, q->src[j].half) == r)
					cur++;
		}
		top = r == FpPackTopReg();
		bestScore = top ? -1 : cur;
		for(rr = 0; rr < G.maxTemp && rr < FP_LIVE_REGS; rr++) {
			int freeE = 0;

			if(rr == r || (top && rr > r))
				continue;		/* (an output register too: its elements are free while nothing is in them) */
			score = 0;
			for(k = 0; k < nuse; k++) {
				const RsxFpInsn *q = &G.fucode[use[k]];
				int j;

				for(j = 0; j < q->nsrc; j++)
					if(j != useK[k] && q->src[j].type == RSX_FP_SRC_TEMP && FpRegOf(q->src[j].index, q->src[j].half) == rr) {
						score++;
						break;
					}
			}
			if(score < bestScore || (score == bestScore && best >= 0) || (score == cur && !top))
				continue;
			for(e = 0; e < 4; e++)
				if(FpElementFree(i, last, rr, e, lv, lo))
					freeE |= 1 << e;
			/* every way to give the elements distinct free elements, its own where it can */
			for(m = 0; m < 256; m++) {
				int used = 0;

				for(a = 0, ok = 1, same = 0; a < ne && ok; a++) {
					map[a] = (m >> (2 * a)) & 3;
					ok = ((freeE >> map[a]) & 1) && !((used >> map[a]) & 1) && FpMovesElement(d, elems[a], map[a]);
					used |= 1 << map[a];
					same += map[a] == elems[a];
				}
				if(!ok || (m >> (2 * ne)))
					continue;
				if(best != rr || score > bestScore || same > bestSame) {
					best = rr;
					bestScore = score;
					bestSame = same;
					memcpy(bestMap, map, sizeof(map));
				}
			}
		}
		if(best < 0)
			continue;
		{
			int to[4] = { 0, 1, 2, 3 };

			for(a = 0; a < ne; a++)
				to[elems[a]] = bestMap[a];
			FpMoveVector(i, best, to, use, useK, nuse, 1);
		}
		FpLiveness(lv, lo);
	}
	free(lv);
	free(lo);
	free(use);
}

/*
 * Fragment programs: values in H registers moved as PackScalarsFp and PackVectorsFp move those in
 * R registers. An H register is half of an R one (H2n its x and y, H2n+1 its z and w, two
 * elements of H in each of R), so a value of one to three elements written to an H register and
 * read within one straight run, as that H register alone, moves to free elements of another H
 * register whose R register its readers read anyway ("MOVH H1.w, H0.y" in the reference
 * compiler's transposes, read as "DP3H H4.x, H4.wxyw"). An element is free where the R element
 * it is half of holds nothing all along the value's life.
 */
/* The readers of the elements mask instruction i writes to H register h, in its straight run, up
   to where they are dead (use[k], source useK[k]), each reading only elements of the value from
   h, as h; their number, -1 if the value cannot move. *last: the last. */
static int FpHalfReaders(int i, int h, int mask, const unsigned long long *lv, const unsigned long long *lo,
						 int *use, int *useK, int *last)
{
	int n = G.nfucode, t, k, p, c, ok = 1, nuse = 0, live, r = h >> 1, rmask = 0;

	for(c = 0; c < 4; c++)
		if((mask >> c) & 1)
			rmask |= 1 << ((h & 1) * 2 + (c >> 1));
	*last = -1;
	for(t = i + 1; t < n && ok; t++) {
		const RsxFpInsn *q = &G.fucode[t];

		if(q->flow || FpJoins(t)) {
			for(c = 0; c < 4; c++)
				if(((rmask >> c) & 1) && FP_LIVE_BIT(lo + (t - 1) * FP_LIVE_WORDS, r * 4 + c))
					ok = 0;
			break;
		}
		for(k = 0; k < q->nsrc; k++) {
			const RsxFpSrc *s = &q->src[k];
			int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask), reads = 0, rreads = 0;

			if(s->type != RSX_FP_SRC_TEMP || FpRegOf(s->index, s->half) != r)
				continue;
			for(p = 0; p < 4; p++)
				if((pos >> p) & 1) {
					reads |= 1 << s->swz[p];
					rreads |= 1 << (s->half ? (s->index & 1) * 2 + (s->swz[p] >> 1) : s->swz[p]);
				}
			if(!(rreads & rmask))
				continue;
			if(!s->half || s->index != h || (reads & ~mask) || G.fline[t] < 0) {
				ok = 0;			/* read otherwise, or with other elements */
				break;
			}
			use[nuse] = t;
			useK[nuse++] = k;
			*last = t;
		}
		live = 0;
		for(c = 0; c < 4; c++)
			if(((rmask >> c) & 1) && FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + c))
				live = 1;
		if(!q->flow && q->op != RSX_FP_KIL && q->dstHalf && q->dst == h && (q->mask & mask))
			break;			/* written again */
		if(!live)
			break;
	}
	if(!ok || t == n || !nuse || G.fucode[t].flow)
		return -1;
	if(G.fucode[t].dstHalf && G.fucode[t].dst == h && (G.fucode[t].mask & mask))
		return (G.fucode[t].mask & mask) == mask && G.fucode[t].cond == RSX_FP_COND_TR ? nuse : -1;
	for(c = 0; c < 4; c++)
		if(((rmask >> c) & 1) && FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + c))
			return -1;			/* something of its R elements still read after: not one value alone */
	return nuse;
}

static void PackHalvesFp(void)
{
	int n = G.nfucode, i, k, c, e, p;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3, nuse;
	int top = FpUnusedTemp();		/* the registers the program has: no more */

	if(top < 0)
		top = FP_LIVE_REGS;
	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *d = &G.fucode[i];
		int h, r, last, cur, hh, rr, atTop, score, best = -1, bestScore, bestMap[4], map[4], elems[4], ne, m, a, ok, same,
			bestSame = -1;

		if(!d->dstHalf || d->mask == 15 || !FpHalfMovable(d) || G.fline[i] < 0 ||
		   (r = d->dst >> 1) >= FP_LIVE_REGS || ((G.reserved >> r) & 1))
			continue;
		h = d->dst;
		nuse = FpHalfReaders(i, h, d->mask, lv, lo, use, useK, &last);
		if(nuse < 0)
			continue;
		for(ne = 0, c = 0; c < 4; c++)
			if((d->mask >> c) & 1)
				elems[ne++] = c;
		/* the registers its readers read besides it */
		cur = 0;
		for(k = 0; k < nuse; k++) {
			const RsxFpInsn *q = &G.fucode[use[k]];
			int j;

			for(j = 0; j < q->nsrc; j++)
				if(j != useK[k] && q->src[j].type == RSX_FP_SRC_TEMP && FpRegOf(q->src[j].index, q->src[j].half) == r)
					cur++;
		}
		atTop = r == FpPackTopReg();
		bestScore = atTop ? -1 : cur;
		for(hh = 0; (hh >> 1) < top && hh < RSX_FP_MAX_HALF_TEMPS; hh++) {
			int freeE = 0;

			rr = hh >> 1;
			if(rr == r || ((G.reserved >> rr) & 1) || (atTop && rr > r))
				continue;
			score = 0;
			for(k = 0; k < nuse; k++) {
				const RsxFpInsn *q = &G.fucode[use[k]];
				int j;

				for(j = 0; j < q->nsrc; j++)
					if(j != useK[k] && q->src[j].type == RSX_FP_SRC_TEMP && FpRegOf(q->src[j].index, q->src[j].half) == rr) {
						score++;
						break;
					}
			}
			if(score < bestScore || (score == bestScore && best >= 0) || (score == cur && !atTop))
				continue;
			for(e = 0; e < 4; e++)
				if(FpElementFree(i, last, rr, (hh & 1) * 2 + (e >> 1), lv, lo))
					freeE |= 1 << e;
			/* every way to give the elements distinct free elements, its own where it can */
			for(m = 0; m < 256; m++) {
				int used = 0;

				for(a = 0, ok = 1, same = 0; a < ne && ok; a++) {
					map[a] = (m >> (2 * a)) & 3;
					ok = ((freeE >> map[a]) & 1) && !((used >> map[a]) & 1) && FpMovesElement(d, elems[a], map[a]);
					used |= 1 << map[a];
					same += map[a] == elems[a];
				}
				if(!ok || (m >> (2 * ne)))
					continue;
				if(best != hh || score > bestScore || same > bestSame) {
					best = hh;
					bestScore = score;
					bestSame = same;
					memcpy(bestMap, map, sizeof(map));
				}
			}
		}
		if(best < 0)
			continue;
		{
			int to[4] = { 0, 1, 2, 3 };

			for(a = 0; a < ne; a++)
				to[elems[a]] = bestMap[a];
			FpMoveVector(i, best, to, use, useK, nuse, 1);
		}
		FpLiveness(lv, lo);
	}
	free(lv);
	free(lo);
	free(use);
}

/*
 * Fragment programs: scalars in the other half. A pass runs one instruction on half 0 (xyz) and
 * one on half 1 (w) of each unit together, so two scalars of x, y or z computed side by side
 * take two passes where one in w would share one (the reference compiler puts a loop's
 * comparison results in x and w). A scalar value written and read within one straight run moves
 * to w (or from w to x) of its register where that element holds nothing all along its life, if
 * the pass model gives its run fewer passes that way.
 */
/* The pass model's cycles for instructions a..b-1 of run, a copy of the program (RsxFpStretchCycles). */
static int FpRunCost(const RsxFpInsn *run, int a, int b)
{
	return RsxFpStretchCycles(run, G.nfucode, a, b, (unsigned long long) G.reserved);
}

static int FpStretchCost(int a, int b)
{
	return FpRunCost(G.fucode, a, b);
}

static void SplitHalvesFp(void)
{
	int n = G.nfucode, i, a, b, c, e, k, nuse, last, before, best;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;
	RsxFpInsn *run = (RsxFpInsn *) malloc((n + 1) * sizeof(RsxFpInsn));
	char *inLoop = (char *) calloc(n + 1, 1);

	for(i = 0; i < n; i++)
		if(G.fucode[i].flow && (G.fucode[i].op == RSX_FP_LOOP || G.fucode[i].op == RSX_FP_REP))
			for(a = i; a < n && a <= G.fucode[i].endTarget; a++)
				inLoop[a] = 1;
	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *d = &G.fucode[i];

		if(!FpMovableDef(d) || G.fline[i] < 0 || d->dst >= FP_LIVE_REGS)
			continue;
		for(c = 0; !((d->mask >> c) & 1); c++)
			;
		nuse = FpScalarReaders(i, d->dst, c, lv, lo, use, useK, &last);
		if(nuse < 0)
			continue;
		/* its straight run, and a copy of the program to try the moves in */
		for(a = i; a > 0 && !G.fucode[a - 1].flow && G.fline[a - 1] >= 0 && !FpJoins(a); a--)
			;
		for(b = i + 1; b < n && !G.fucode[b].flow && G.fline[b] >= 0 && !FpJoins(b); b++)
			;
		before = FpStretchCost(a, b);
		best = -1;
		for(e = 0; e < 4; e++) {
			if(e == c || (inLoop[i] && e != (c == 3 ? 0 : 3)) || !FpMovesElement(d, c, e) ||
			   !FpElementFree(i, last, d->dst, e, lv, lo))
				continue;
			memcpy(run, G.fucode, n * sizeof(RsxFpInsn));
			FpMoveScalar(run, i, c, d->dst, e, use, useK, nuse, 0);
			if((k = FpRunCost(run, a, b)) < before) {
				before = k;
				best = e;
			}
		}
		if(best < 0)
			continue;
		FpMoveScalar(G.fucode, i, c, d->dst, best, use, useK, nuse, 1);
		FpLiveness(lv, lo);
	}
	free(lv);
	free(lo);
	free(use);
	free(run);
	free(inLoop);
}

/*
 * Fragment programs: elements of vectors in the other half. SplitHalvesFp moves scalars that
 * R registers hold and their readers read alone; a vector built an element at a time ("MOVH
 * H4.x, H1.x; MOVH H4.y, H2.x; MOVH H4.z, H3.x; DP3H ..., H4.xyzz", a transpose) has each
 * element read with the others. One element written alone may move to another element of its
 * register (R or H), its readers' swizzles following, where that element is free all along its
 * life: two such writes then share a pass, one in each half (the reference compiler's "MOVH
 * H1.w, H0.y" and "DP3H H4.x, H4.wxyw"). Where the pass model gives its run fewer passes.
 */
/* The 16-bit parts of R register FpRegOf(index, half) that the elements m of R or H register
   index take. */
static int FpPartsOf(int half, int index, int m)
{
	int c, p = 0;

	for(c = 0; c < 4; c++)
		if((m >> c) & 1)
			p |= half ? 1 << ((index & 1) * 4 + c) : 3 << (2 * c);
	return p;
}

/* The parts of its register source k of instruction q reads. */
static int FpSrcParts(const RsxFpInsn *q, int k)
{
	const RsxFpSrc *s = &q->src[k];
	int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask), m = 0, p;

	for(p = 0; p < 4; p++)
		if((pos >> p) & 1)
			m |= 1 << s->swz[p];
	return FpPartsOf(s->half, s->index, m);
}

/* The parts of R register r instruction q writes. */
static int FpDstParts(const RsxFpInsn *q, int r)
{
	if(q->flow || q->op == RSX_FP_KIL || q->dst == RSX_FP_NO_DST || FpRegOf(q->dst, q->dstHalf) != r)
		return 0;
	return FpPartsOf(q->dstHalf, q->dst, q->mask);
}

/* Is any R element of r holding parts P live after instruction t? */
static int FpPartsLiveOut(const unsigned long long *lo, int t, int r, int P)
{
	int c;

	for(c = 0; c < 4; c++)
		if(((P >> (2 * c)) & 3) && FP_LIVE_BIT(lo + (size_t) t * FP_LIVE_WORDS, r * 4 + c))
			return 1;
	return 0;
}

/* Moves element c that instruction i writes alone to element e of its register, and its readers
   use[0..nuse-1] (source useK[k]) along (in code, and in the listing where lines). */
static void FpMoveElement(RsxFpInsn *code, int i, int c, int e, const int *use, const int *useK, int nuse, int lines)
{
	RsxFpInsn *d = &code[i];
	int k, p;

	for(k = 0; k < d->nsrc; k++)
		if(RsxFpReadPositions(d->op, k, 1 << c) == 1 << c) {
			d->src[k].swz[e] = d->src[k].swz[c];		/* follows the result */
			if(lines && (d->src[k].type == RSX_FP_SRC_TEMP || d->src[k].type == RSX_FP_SRC_INPUT ||
						 d->src[k].type == RSX_FP_SRC_CONST))
				FpSetLineSwz(i, k);
		}
	d->mask = 1 << e;
	if(lines)
		FpSetLineDst(i);
	for(k = 0; k < nuse; k++) {
		RsxFpInsn *q = &code[use[k]];
		RsxFpSrc *s = &q->src[useK[k]];
		int pos = RsxFpReadPositions(q->op, useK[k], q->op == RSX_FP_KIL ? 15 : q->mask);

		for(p = 0; p < 4; p++)
			if(((pos >> p) & 1) && s->swz[p] == c)
				s->swz[p] = (unsigned char) e;
		if(lines)
			FpSetLineSwz(use[k], useK[k]);
	}
}

static void SplitElementsFp(void)
{
	int n = G.nfucode, i, a, b, c, e, k, t, nuse, last, before, best, r, Pc, Pe, ok, end;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;
	RsxFpInsn *run = (RsxFpInsn *) malloc((n + 1) * sizeof(RsxFpInsn));
	char *inLoop = (char *) calloc(n + 1, 1);

	for(i = 0; i < n; i++)
		if(G.fucode[i].flow && (G.fucode[i].op == RSX_FP_LOOP || G.fucode[i].op == RSX_FP_REP))
			for(a = i; a < n && a <= G.fucode[i].endTarget; a++)
				inLoop[a] = 1;
	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *d = &G.fucode[i];

		if(d->flow || d->ccUpdate || d->cond != RSX_FP_COND_TR || d->dst == RSX_FP_NO_DST || G.fline[i] < 0 ||
		   !d->mask || (d->mask & (d->mask - 1)) || (r = FpRegOf(d->dst, d->dstHalf)) >= FP_LIVE_REGS ||
		   ((G.reserved >> r) & 1))
			continue;
		{
			RsxFpInsn probe = *d;

			probe.dstHalf = 0;		/* (FpMovableDef: the operations; the register is checked here) */
			if(!FpMovableDef(&probe))
				continue;
		}
		for(c = 0; !((d->mask >> c) & 1); c++)
			;
		Pc = FpPartsOf(d->dstHalf, d->dst, 1 << c);
		for(a = i; a > 0 && !G.fucode[a - 1].flow && G.fline[a - 1] >= 0 && !FpJoins(a); a--)
			;
		for(b = i + 1; b < n && !G.fucode[b].flow && G.fline[b] >= 0 && !FpJoins(b); b++)
			;
		/* its readers, each naming it as it was written, up to where it is written again */
		nuse = 0;
		last = -1;
		ok = 1;
		end = 0;
		for(t = i + 1; t < b && ok && !end; t++) {
			const RsxFpInsn *q = &G.fucode[t];
			int w = FpDstParts(q, r);

			for(k = 0; k < q->nsrc && ok; k++) {
				const RsxFpSrc *s = &q->src[k];

				if(s->type != RSX_FP_SRC_TEMP || FpRegOf(s->index, s->half) != r || !(FpSrcParts(q, k) & Pc))
					continue;
				if(s->half != d->dstHalf || s->index != d->dst) {
					ok = 0;
					break;
				}
				use[nuse] = t;
				useK[nuse++] = k;
				last = t;
			}
			if(w & Pc) {
				if((w & Pc) != Pc || q->cond != RSX_FP_COND_TR)
					ok = 0;		/* a write keeping part of it */
				end = 1;
			}
		}
		if(!ok || !nuse || (!end && FpPartsLiveOut(lo, b - 1, r, Pc)))
			continue;
		before = FpStretchCost(a, b);
		best = -1;
		for(e = 0; e < 4; e++) {
			int killed = 0;

			if(e == c || (inLoop[i] && e != (c == 3 ? 0 : 3)) || !FpMovesElement(d, c, e))
				continue;
			Pe = FpPartsOf(d->dstHalf, d->dst, 1 << e);
			/* element e free from i to its last reader: nothing reads what it holds after i
			   before something writes it again, nothing writes it before the last reader */
			ok = 1;
			for(t = i + 1; t < b && ok && !killed; t++) {
				const RsxFpInsn *q = &G.fucode[t];
				int w = FpDstParts(q, r);

				for(k = 0; k < q->nsrc && ok; k++)
					if(q->src[k].type == RSX_FP_SRC_TEMP && FpRegOf(q->src[k].index, q->src[k].half) == r &&
					   (FpSrcParts(q, k) & Pe))
						ok = 0;
				if(ok && (w & Pe) && t < last)
					ok = 0;
				if(ok && t >= last && (w & Pe) == Pe && q->cond == RSX_FP_COND_TR)
					killed = 1;
			}
			if(!ok || (!killed && FpPartsLiveOut(lo, b - 1, r, Pe)))
				continue;
			memcpy(run, G.fucode, n * sizeof(RsxFpInsn));
			FpMoveElement(run, i, c, e, use, useK, nuse, 0);
			if((k = FpRunCost(run, a, b)) < before) {
				before = k;
				best = e;
			}
		}
		if(best < 0)
			continue;
		FpMoveElement(G.fucode, i, c, best, use, useK, nuse, 1);
		FpLiveness(lv, lo);
	}
	free(lv);
	free(lo);
	free(use);
	free(run);
	free(inLoop);
}

/*
 * Fragment programs: results written into the output, not copied there. A copy into an output
 * register ("MOVH o[COLR].xyz, R1.xyzz") whose elements each come from one write nothing else
 * reads, in its straight run ("ADDH R1.x, R1.x, R2.x" and the like, each the last of a sum),
 * takes that write into the output element itself (where nothing else uses that element in
 * between), as the reference compiler writes its last additions into h0; the copy, and its
 * pass, go. All its elements or none: a copy left keeps the output from the earliest such write
 * on (what reallocation coalesces into the output whole measured as better kept so). Before register allocation: the output is the only register fixed then. A copy
 * rounding to half leaves a full-precision write more exact, as reallocation's coalescing does.
 */
static void WriteOutputsDirectFp(void)
{
	int n = G.nfucode, m, e, c, t, u, rs, od, any = 0, writer[4];
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	char *gone = (char *) calloc(n + 1, 1), *inLoop = (char *) calloc(n + 1, 1), name[32];

	for(m = 0; m < n; m++)
		if(G.fucode[m].flow && (G.fucode[m].op == RSX_FP_LOOP || G.fucode[m].op == RSX_FP_REP))
			for(t = m; t < n && t <= G.fucode[m].endTarget; t++)
				inLoop[t] = 1;
	FpLiveness(lv, lo);
	for(m = 0; m < n; m++) {
		RsxFpInsn *mv = &G.fucode[m];
		const RsxFpSrc *ms = &mv->src[0];

		if(mv->flow || mv->op != RSX_FP_MOV || mv->nsrc != 1 || mv->sat || mv->scale || mv->bx2 || mv->ccUpdate ||
		   mv->cond != RSX_FP_COND_TR || mv->dst == RSX_FP_NO_DST || mv->dstHalf || mv->prec >= 2 ||
		   G.fline[m] < 0 || inLoop[m] || (od = mv->dst) >= FP_LIVE_REGS || !((G.reserved >> od) & 1) ||
		   ms->type != RSX_FP_SRC_TEMP || ms->half || ms->neg || ms->abs || (rs = ms->index) >= FP_LIVE_REGS ||
		   ((G.reserved >> rs) & 1))
			continue;
		for(e = 0; e < 4; e++) {
			RsxFpInsn *w;

			writer[e] = -1;
			if(!((mv->mask >> e) & 1))
				continue;
			c = ms->swz[e];
			for(t = m - 1; t >= 0 && !G.fucode[t].flow && !FpJoins(t + 1) && !(FpWriteMask(t, rs) & (1 << c)); t--)
				;
			if(t < 0 || G.fucode[t].flow || FpJoins(t + 1) || G.fline[t] < 0)
				continue;
			w = &G.fucode[t];
			if(!FpMovableDef(w) || w->dst != rs || (c != e && !FpMovesElement(w, c, e)) ||
			   FP_LIVE_BIT(lo + (size_t) m * FP_LIVE_WORDS, rs * 4 + c))
				continue;
			/* its value read by the copy alone (in this element: an element read twice is not
			   one the copy reads once), the output element unused from the write to the copy */
			for(u = 0; u < 4; u++)
				if(u != e && ((mv->mask >> u) & 1) && ms->swz[u] == c)
					break;
			if(u < 4)
				continue;
			for(u = t; u < m; u++)
				if((u > t && (FpReadMask(u, rs) & (1 << c))) || ((FpReadMask(u, od) | FpWriteMask(u, od)) & (1 << e)))
					break;
			if(u < m)
				continue;
			writer[e] = t;
		}
		for(e = 0; e < 4 && (!((mv->mask >> e) & 1) || writer[e] >= 0); e++)
			;
		if(e < 4)
			continue;
		for(e = 0; e < 4; e++)
			if(writer[e] >= 0) {
				t = writer[e];
				c = ms->swz[e];
				if(c != e)
					FpMoveElement(G.fucode, t, c, e, NULL, NULL, 0, 1);
				G.fucode[t].dst = od;
				FpSetLineDstName(t, FpOutputName(od, name));
			}
		gone[m] = 1;
		any = 1;
		FpLiveness(lv, lo);
	}
	if(any)
		RemoveFpInsns(gone);
	free(lo);
	free(lv);
	free(gone);
	free(inLoop);
}

/* The readers of the elements m instruction i writes to R register r, in its straight run, up to
   where each is written again or dead (use[k], reading it as source useK[k]), each reading only
   elements of m of r; their number, -1 if the value cannot move. *last: the last reader. */
static int FpValueReaders(int i, int r, int m, const unsigned long long *lv, const unsigned long long *lo,
						  int *use, int *useK, int *last)
{
	int n = G.nfucode, t, k, p, c, left = m, nuse = 0;

	*last = -1;
	for(t = i + 1; t < n; t++) {
		const RsxFpInsn *q = &G.fucode[t];

		if(q->flow || G.fline[t] < 0 || FpJoins(t)) {
			for(c = 0; c < 4; c++)
				if(((left >> c) & 1) && FP_LIVE_BIT(lo + (t - 1) * FP_LIVE_WORDS, r * 4 + c))
					return -1;
			break;
		}
		for(k = 0; k < q->nsrc; k++) {
			const RsxFpSrc *s = &q->src[k];
			int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask), reads = 0;

			if(s->type != RSX_FP_SRC_TEMP || FpRegOf(s->index, s->half) != r)
				continue;
			for(p = 0; p < 4; p++)
				if((pos >> p) & 1)
					reads |= 1 << (s->half ? (s->index & 1) * 2 + (s->swz[p] >> 1) : s->swz[p]);
			if(!(reads & left))
				continue;
			if(s->half || (reads & ~left))
				return -1;			/* read with other elements of its register */
			use[nuse] = t;
			useK[nuse++] = k;
			*last = t;
		}
		for(c = 0; c < 4; c++)
			if(((left >> c) & 1) && (FpWritesReg(t, r, c) || !FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + c))) {
				if(FpWritesReg(t, r, c) && (G.fucode[t].cond != RSX_FP_COND_TR || G.fucode[t].dstHalf) &&
				   FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + c))
					return -1;		/* a write keeping it where it does not run, or half of it */
				left &= ~(1 << c);
			}
		if(!left)
			break;
	}
	if(t == n && left)
		return -1;
	return nuse ? nuse : -1;
}

/* Moves the elements instruction i writes by map (element c to map[c]) into R register rr, with
   its readers. */
static void FpMovePair(RsxFpInsn *code, int i, const int *map, int rr, const int *use, const int *useK, int nuse,
					   int lines)
{
	RsxFpInsn *d = &code[i];
	unsigned char sw[4];
	int k, p, c, m = 0;

	for(k = 0; k < d->nsrc; k++) {
		memcpy(sw, d->src[k].swz, 4);
		for(c = 0; c < 4; c++)
			if((d->mask >> c) & 1)
				d->src[k].swz[map[c]] = sw[c];		/* follows the result */
		if(lines && (d->src[k].type == RSX_FP_SRC_TEMP || d->src[k].type == RSX_FP_SRC_INPUT ||
					 d->src[k].type == RSX_FP_SRC_CONST))
			FpSetLineSwz(i, k);
	}
	for(c = 0; c < 4; c++)
		if((d->mask >> c) & 1)
			m |= 1 << map[c];
	d->mask = m;
	d->dst = rr;
	if(lines)
		FpSetLineDst(i);
	for(k = 0; k < nuse; k++) {
		RsxFpInsn *q = &code[use[k]];
		RsxFpSrc *s = &q->src[useK[k]];
		int pos = RsxFpReadPositions(q->op, useK[k], q->op == RSX_FP_KIL ? 15 : q->mask);

		for(p = 0; p < 4; p++)
			if((pos >> p) & 1)
				s->swz[p] = (unsigned char) map[s->swz[p]];
		s->index = rr;
		if(lines)
			FpSetLineAnySrc(use[k], useK[k]);
	}
}

/*
 * Fragment programs: values in the other half. As SplitHalvesFp for scalars: a value of two
 * elements x and y a per-element instruction writes moves to z and w of its register, or the z of
 * a value without w moves to w (of its register, or of an unused one where its own w is taken),
 * where those hold nothing all along its life and its readers read only it of the register, if the
 * pass model gives its run fewer cycles that way. A full-precision z and w go on half 1: two such
 * values side by side share a pass, as the reference compiler has "SGT H2.xy" and "SLT H2.zw"; and
 * a full-precision z on SCT costs the last pass a cycle, where w does not ("MULR R1.xyw"). Not in
 * loops; from the last instruction back.
 */
static void SplitPairsFp(void)
{
	static const int toZW[4] = { 2, 3, 0, 1 }, zToW[4] = { 0, 1, 3, 2 };
	int n = G.nfucode, i, a, b, k, c, nuse, last, ok, rr;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;
	RsxFpInsn *run = (RsxFpInsn *) malloc((n + 1) * sizeof(RsxFpInsn));
	char *inLoop = (char *) calloc(n + 1, 1);
	const int *map;

	for(i = 0; i < n; i++)
		if(G.fucode[i].flow && (G.fucode[i].op == RSX_FP_LOOP || G.fucode[i].op == RSX_FP_REP))
			for(a = i; a < n && a <= G.fucode[i].endTarget; a++)
				inLoop[a] = 1;
	FpLiveness(lv, lo);
	for(i = n - 1; i >= 0; i--) {
		RsxFpInsn *d = &G.fucode[i];

		if(inLoop[i] || d->flow || G.fline[i] < 0 || d->ccUpdate || d->cond != RSX_FP_COND_TR || d->dstHalf ||
		   d->dst == RSX_FP_NO_DST || d->dst >= FP_LIVE_REGS || !FpPerElement(d, d->mask) || d->op == RSX_FP_KIL)
			continue;
		if(d->mask == 3)
			map = toZW;
		else if((d->mask & 12) == 4 && d->prec == 0)
			map = zToW;
		else
			continue;
		nuse = FpValueReaders(i, d->dst, d->mask, lv, lo, use, useK, &last);
		if(nuse < 0)
			continue;
		rr = d->dst;
		ok = 1;
		for(c = 0; c < 4 && ok; c++)
			if(((d->mask >> c) & 1) && map[c] != c)
				ok = FpElementFree(i, last, rr, map[c], lv, lo);
		if(!ok && map == zToW && !((G.reserved >> rr) & 1) && (rr = FpUnusedTemp()) >= 0)
			ok = 1;
		if(!ok)
			continue;
		for(a = i; a > 0 && !G.fucode[a - 1].flow && G.fline[a - 1] >= 0 && !FpJoins(a); a--)
			;
		for(b = i + 1; b < n && !G.fucode[b].flow && G.fline[b] >= 0 && !FpJoins(b); b++)
			;
		memcpy(run, G.fucode, n * sizeof(RsxFpInsn));
		FpMovePair(run, i, map, rr, use, useK, nuse, 0);
		if(FpRunCost(run, a, b) >= FpStretchCost(a, b))
			continue;
		FpMovePair(G.fucode, i, map, rr, use, useK, nuse, 1);
		if(rr + 1 > G.maxTemp)
			G.maxTemp = rr + 1;
		FpLiveness(lv, lo);
	}
	free(lv);
	free(lo);
	free(use);
	free(run);
	free(inLoop);
}

/* The condition register elements instruction i tests (0: none). */
static int FpTestedCC(int i)
{
	const RsxFpInsn *in = &G.fucode[i];
	int k, m = 0;

	if(in->cond == RSX_FP_COND_TR)
		return 0;
	for(k = 0; k < 4; k++)
		if(in->flow || in->op == RSX_FP_KIL || (in->mask >> k) & 1)
			m |= 1 << in->ccSwz[k];
	return m;
}

/* The condition register elements instruction i sets. */
static int FpSetCC(int i)
{
	const RsxFpInsn *in = &G.fucode[i];

	return !in->flow && in->ccUpdate ? in->mask : 0;
}

/*
 * Fragment programs: the elements of the condition register, spread. Code generation and
 * FoldZeroComparesFp set a condition in the element their result is written to; where each of
 * several unrolled "if(d > 0)" does that in one element ("DP3HC H1.w" four times), each waits for
 * the tests of the one before, and the scheduler cannot overlap them (the reference compiler
 * uses RC.x, RC.y, RC.z and RC.w). An instruction setting one element whose tests, in the same
 * straight run, test that element alone moves to the element used longest ago, where that is
 * free from it to its last test. Its register result moves to that element of an R register
 * free all along the value's life (a register within the program's count; an H-precision reader
 * reading the R register reads the same value). With otherHalves, also to an element on other
 * ALU halves (a full-precision z or w beside an x: on half 1, beside half 0), which takes other
 * places and pays only sometimes: the caller schedules both. Returns the number of such moves.
 */
static int SpreadCCFp(int otherHalves)
{
	int n = G.nfucode, i, t, k, p, c, e, last[4] = { -1, -1, -1, -1 }, moved = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *rd = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *rk = rd + (n + 1) * 3;

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *w = &G.fucode[i];
		int ok = 1, lastTest = -1, nrd = 0, lastVal = i, r = -1, rbit = -1, best = -1, rr = -1, order[4];

		if(w->flow || !w->ccUpdate || w->cond != RSX_FP_COND_TR || !w->mask || (w->mask & (w->mask - 1)) ||
		   G.fline[i] < 0)
			goto next;
		for(c = 0; !((w->mask >> c) & 1); c++)
			;
		/* its tests */
		for(t = i + 1; t < n && ok; t++) {
			int tm = FpTestedCC(t);

			if(FpJoins(t)) {
				ok = !FP_LIVE_BIT(lo + (t - 1) * FP_LIVE_WORDS, FP_LIVE_CC + c);
				break;
			}
			if(tm & (1 << c)) {
				if(tm != 1 << c || (G.fucode[t].flow && FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, FP_LIVE_CC + c)))
					ok = 0;
				lastTest = t;
			} else if(G.fucode[t].flow) {
				ok = !FP_LIVE_BIT(lo + (t - 1) * FP_LIVE_WORDS, FP_LIVE_CC + c);
				break;
			}
			if(G.fucode[t].flow || (FpSetCC(t) & (1 << c)) || !FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, FP_LIVE_CC + c))
				break;
		}
		if(!ok || lastTest < 0)
			goto next;
		/* its register result's readers, reading that element alone */
		if(w->dst != RSX_FP_NO_DST) {
			r = FpRegOf(w->dst, w->dstHalf);
			if(r >= FP_LIVE_REGS || w->cond != RSX_FP_COND_TR)
				goto next;
			rbit = w->dstHalf ? (w->dst & 1) * 2 + (c >> 1) : c;
			for(t = i + 1; t < n && ok; t++) {
				const RsxFpInsn *q = &G.fucode[t];

				if(q->flow || FpJoins(t)) {
					ok = !FP_LIVE_BIT(lo + (t - 1) * FP_LIVE_WORDS, r * 4 + rbit);
					break;
				}
				for(k = 0; k < q->nsrc; k++) {
					const RsxFpSrc *sk = &q->src[k];
					int pos = RsxFpReadPositions(q->op, k, q->op == RSX_FP_KIL ? 15 : q->mask), hit = 0, other = 0;

					if(sk->type != RSX_FP_SRC_TEMP || sk->half != w->dstHalf || sk->index != w->dst)
						continue;
					for(p = 0; p < 4; p++)
						if((pos >> p) & 1) {
							if(sk->swz[p] == c)
								hit = 1;
							else
								other = 1;
						}
					if(!hit)
						continue;
					if(other || G.fline[t] < 0)
						ok = 0;
					rd[nrd] = t;
					rk[nrd++] = k;
					lastVal = t;
				}
				if(FpWritesReg(t, r, rbit) && (w->dstHalf ? (q->dstHalf && q->dst == w->dst && ((q->mask >> c) & 1)) : 1)) {
					/* an H register: the R element's halves it writes (H7 is R3.zw: not R3.y);
					   one of them leaves the value read on */
					int hm = !w->dstHalf && q->dstHalf ? ((q->dst & 1) == (rbit >> 1) ? (q->mask >> ((rbit & 1) * 2)) & 3 : 0) : 3;

					if(hm) {
						if(q->cond != RSX_FP_COND_TR || hm != 3)
							ok = 0;
						break;
					}
				}
				if(!w->dstHalf && !FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + rbit))
					break;		/* (an H element shares its R element with another: no end there) */
			}
			if(!ok || (t == n && ((G.reserved >> r) & 1)))
				goto next;		/* (in the output register: written again before the end) */
		}
		/* the element used longest ago, free from the write to the last test */
		for(e = 0; e < 4; e++)
			order[e] = e;
		for(e = 1; e < 4; e++)
			for(k = e; k > 0 && last[order[k]] < last[order[k - 1]]; k--) {
				p = order[k];
				order[k] = order[k - 1];
				order[k - 1] = p;
			}
		for(p = 0; p < 4 && best < 0; p++) {
			int ce = order[p], free_ = 1;

			if(ce == c || (last[ce] >= last[c] && !(otherHalves && ce == 3)))
				continue;		/* (and with otherHalves, w beside x, y or z: once alone) */
			if(!FpMovesElement(w, c, ce) ||
			   (RsxFpHalves(w, 1 << ce) != RsxFpHalves(w, 1 << c) && !otherHalves))
				continue;		/* (on other ALU halves it takes other places: tried apart) */

			for(t = i; t <= lastTest && free_; t++) {
				if(t > i && (FP_LIVE_BIT(lv + t * FP_LIVE_WORDS, FP_LIVE_CC + ce) || (FpSetCC(t) & (1 << ce))))
					free_ = 0;
				if(t < lastTest && FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, FP_LIVE_CC + ce))
					free_ = 0;
			}
			if(!free_)
				continue;
			if(w->dst == RSX_FP_NO_DST) {
				best = ce;
				break;
			}
			/* an R register whose element ce is free all along the value */
			for(rr = 0; rr < G.maxTemp && rr < FP_LIVE_REGS && best < 0; rr++) {
				int fr = !((G.reserved >> rr) & 1);

				for(t = i; t <= lastVal && fr; t++) {
					if(t > i && FP_LIVE_BIT(lv + t * FP_LIVE_WORDS, rr * 4 + ce))
						fr = 0;
					if(t > i && t < lastVal && FpWritesReg(t, rr, ce))
						fr = 0;
					if(t < lastVal && FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, rr * 4 + ce))
						fr = 0;
				}
				if(fr)
					best = ce;
			}
			rr--;
		}
		if(best < 0)
			goto next;
		moved += RsxFpHalves(w, 1 << best) != RsxFpHalves(w, 1 << c);
		/* move: the write (its sources follow, as PackScalarsFp), the tests, the readers */
		for(k = 0; k < w->nsrc; k++)
			if(RsxFpReadPositions(w->op, k, 1 << c) == 1 << c) {
				w->src[k].swz[best] = w->src[k].swz[c];
				if(w->src[k].type == RSX_FP_SRC_TEMP || w->src[k].type == RSX_FP_SRC_INPUT ||
				   w->src[k].type == RSX_FP_SRC_CONST)
					FpSetLineAnySrc(i, k);
			}
		w->mask = 1 << best;
		if(w->dst == RSX_FP_NO_DST)
			FpSetLineCCMask(G.fline[i], w->mask);
		else {
			w->dst = rr;
			w->dstHalf = 0;
			FpSetLineDst(i);
			for(k = 0; k < nrd; k++) {
				RsxFpSrc *sk = &G.fucode[rd[k]].src[rk[k]];

				sk->index = rr;
				sk->half = 0;
				for(p = 0; p < 4; p++)
					sk->swz[p] = (unsigned char) best;
				FpSetLineSrc(rd[k], rk[k]);
			}
		}
		for(t = i + 1; t <= lastTest; t++)
			if(FpTestedCC(t) == 1 << c) {
				for(k = 0; k < 4; k++)
					G.fucode[t].ccSwz[k] = (unsigned char) best;
				if(G.fline[t] >= 0)
					FpSetLineCond(t, G.fucode[t].cond, best, 0);
			}
		FpLiveness(lv, lo);
next:
		for(e = 0; e < 4; e++)
			if(((FpTestedCC(i) | FpSetCC(i)) >> e) & 1)
				last[e] = i;
	}
	free(lv);
	free(lo);
	free(rd);
	return moved;
}

/* A set instruction's result is 0 or 1 at any precision: the condition it sets is the one its
   value gives. */
static int FpSetOp(int op)
{
	return op == RSX_FP_SLT || op == RSX_FP_SGE || op == RSX_FP_SLE || op == RSX_FP_SGT || op == RSX_FP_SNE ||
		   op == RSX_FP_SEQ || op == RSX_FP_SFL || op == RSX_FP_STR;
}

/*
 * Fragment programs: a condition loaded again where it still is. An if whose condition an inner
 * one's test overwrote in the condition register has its value tested again by "MOVC RC.x, R2.y"
 * (code generation keeps the condition in a register for that). Where the instruction that wrote
 * R2.y set the condition register's y from that value, and nothing has set that element since,
 * the tests after the load test y, up to where they end, and the load goes: it took a pass and
 * held the tests after it back (the reference compiler keeps the two conditions in two
 * elements). The value itself may then go too (DropDeadResultsFp, after).
 */
static int ReuseSavedCCFp(void)
{
	int n = G.nfucode, m, t, u, c, sc, r, last, any = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	char *gone = (char *) calloc(n + 1, 1);

	FpLiveness(lv, lo);
	for(m = 0; m < n; m++) {
		const RsxFpInsn *mv = &G.fucode[m];
		const RsxFpSrc *ms = &mv->src[0];
		const RsxFpInsn *w;
		int ok = 1;

		if(mv->flow || mv->op != RSX_FP_MOV || mv->nsrc != 1 || !mv->ccUpdate || mv->dst != RSX_FP_NO_DST ||
		   mv->cond != RSX_FP_COND_TR || mv->sat || mv->scale || mv->bx2 || !mv->mask || (mv->mask & (mv->mask - 1)) ||
		   G.fline[m] < 0 || ms->type != RSX_FP_SRC_TEMP || ms->half || ms->neg || ms->abs ||
		   (r = ms->index) >= FP_LIVE_REGS)
			continue;
		for(c = 0; !((mv->mask >> c) & 1); c++)
			;
		sc = ms->swz[c];
		/* the write of the value, in the straight run, which set the condition's element sc from it */
		for(t = m - 1; t >= 0 && !G.fucode[t].flow && !FpJoins(t + 1) && !(FpWriteMask(t, r) & (1 << sc)); t--)
			if(FpSetCC(t) & (1 << sc))
				break;
		if(t < 0 || G.fucode[t].flow || FpJoins(t + 1))
			continue;
		w = &G.fucode[t];
		if(!w->ccUpdate || w->cond != RSX_FP_COND_TR || w->dstHalf || w->dst != r || !((w->mask >> sc) & 1) ||
		   !(FpSetOp(w->op) || (w->prec == 0 && mv->prec == 0 && !w->sat)))
			continue;
		/* the tests of element c after the load, each testing it alone, up to where it ends; the
		   element sc unchanged until the last of them */
		last = -1;
		for(u = m + 1; u < n && ok; u++) {
			int tm;

			if(FpJoins(u) || G.fucode[u].flow) {
				ok = !FP_LIVE_BIT(lo + (size_t) (u - 1) * FP_LIVE_WORDS, FP_LIVE_CC + c);
				break;
			}
			tm = FpTestedCC(u);
			if(tm & (1 << c)) {
				if(tm != 1 << c || G.fline[u] < 0 || !FpSetLineCond(u, G.fucode[u].cond, sc, 1))
					ok = 0;
				last = u;
			}
			if((FpSetCC(u) & (1 << c)) || !FP_LIVE_BIT(lo + (size_t) u * FP_LIVE_WORDS, FP_LIVE_CC + c))
				break;
			if(FpSetCC(u) & (1 << sc))
				ok = 0;		/* (a test of c after it: sc would no longer hold the condition) */
		}
		if(u == n)
			ok = ok && !FP_LIVE_BIT(lo + (size_t) (n - 1) * FP_LIVE_WORDS, FP_LIVE_CC + c);
		for(u = t + 1; u < m && ok; u++)
			if(FpSetCC(u) & (1 << sc))
				ok = 0;
		if(!ok || last < 0)
			continue;
		for(u = m + 1; u <= last; u++)
			if(FpTestedCC(u) == 1 << c) {
				for(t = 0; t < 4; t++)
					G.fucode[u].ccSwz[t] = (unsigned char) sc;
				FpSetLineCond(u, G.fucode[u].cond, sc, 0);
			}
		gone[m] = 1;
		any = 1;
	}
	if(any)
		RemoveFpInsns(gone);
	free(lv);
	free(lo);
	free(gone);
	return any;
}

/* Fragment programs: removes the instructions gone marks, with their listing lines. */
static void RemoveFpInsns(const char *gone)
{
	RsxFpInsn *in;
	int *newIndex, i, j, c, n = G.nfucode, kept = 0, line;

	newIndex = (int *) malloc((n + 1) * sizeof(int));
	for(i = 0; i < n; i++) {
		newIndex[i] = kept;
		kept += !gone[i];
	}
	newIndex[n] = kept;
	/* newIndex[i] of a removed instruction is that of the next one kept */
	for(i = 0, j = 0; i < n; i++) {
		in = &G.fucode[i];
		if(gone[i]) {
			/* removed: drop its listing line */
			line = G.fline[i];
			free(G.lines[line]);
			memmove(G.lines + line, G.lines + line + 1, (G.nlines - line - 1) * sizeof(char *));
			G.nlines--;
			for(c = 0; c < n; c++) {
				if(G.fline[c] > line)
					G.fline[c]--;
			}
			G.ninsns--;
			continue;
		}
		if(in->flow) {
			in->elseTarget = in->elseTarget >= 0 && in->elseTarget <= n ? newIndex[in->elseTarget] : in->elseTarget;
			in->endTarget = in->endTarget >= 0 && in->endTarget <= n ? newIndex[in->endTarget] : in->endTarget;
		}
		G.fline[j] = G.fline[i];
		G.fucode[j++] = *in;
	}
	G.nfucode = j;
	free(newIndex);
}

/* Fragment programs: renames the registers of a listing line (map: rsx_fp_sched.h). */
static void RenameLineRegs(int line, const unsigned char *map)
{
	char buf[512], *l = G.lines[line], *q = buf;
	int r;

	while(*l && q < buf + sizeof(buf) - 8) {
		if((l[0] == 'R' || l[0] == 'H') && l[1] >= '0' && l[1] <= '9' && l > G.lines[line] &&
		   !(isalnum((unsigned char) l[-1]) || l[-1] == '_')) {
			char kind = l[0];

			r = (int) strtol(l + 1, &l, 10);
			if(kind == 'H' && r / 2 < RSX_FP_SCHED_NREGS)
				r = 2 * map[r / 2] + (r & 1);
			else if(kind == 'R' && r < RSX_FP_SCHED_NREGS)
				r = map[r];
			q += sprintf(q, "%c%d", kind, r);
		} else {
			*q++ = *l++;
		}
	}
	*q = '\0';
	free(G.lines[line]);
	G.lines[line] = strdup(buf);
}

/*
 * Fragment programs: "MOVR_sat R1, R0; PKBR R2, R1", which only the pack reads, as one: a pack can
 * clamp what it reads. PKB, PK16 and PKG clamp by themselves, but a NaN to 1, where a saturate gives 0
 * (seen on the PS3). The clamp comes before a minus sign or |x| of the operand, so not with those; nor
 * for an input, which the reference compiler copies. After all else: no pass has to know of it.
 */
static void ClampedPacksFp(void)
{
	unsigned long long *lv, *lo;
	char *gone, *text;
	int i, j, k, c, t, n = G.nfucode, any = 0;

	for(i = 0; i < n && FpPackOp(G.fucode[i].op) <= 0; i++)
		;
	if(i == n)
		return;
	gone = (char *) calloc(n + 1, 1);
	lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	FpLiveness(lv, lo);
	for(; i < n; i++) {
		RsxFpInsn *q = &G.fucode[i];
		RsxFpSrc *s = &q->src[0], from;
		const RsxFpInsn *m;
		int pos, r, reads = 0, elems = 0, ok = 1;

		if((q->op != RSX_FP_PKB && q->op != RSX_FP_PK16 && q->op != RSX_FP_PKG) || G.fline[i] < 0 ||
		   s->type != RSX_FP_SRC_TEMP || s->neg || s->abs || (r = FpRegOf(s->index, s->half)) >= FP_LIVE_REGS)
			continue;
		pos = RsxFpReadPositions(q->op, 0, q->mask);
		for(k = 0; k < 4; k++)
			if((pos >> k) & 1) {
				reads |= 1 << s->swz[k];
				elems |= 1 << (s->half ? (s->index & 1) * 2 + (s->swz[k] >> 1) : s->swz[k]);
			}
		/* the instruction before that writes what it reads, in the same stretch */
		for(j = i - 1; j >= 0 && !G.fucode[j].flow; j--) {
			for(c = 0; c < 4 && !(((elems >> c) & 1) && FpWritesReg(j, r, c)); c++)
				;
			if(c < 4)
				break;
		}
		if(j < 0 || G.fucode[j].flow || gone[j] || G.fline[j] < 0)
			continue;
		m = &G.fucode[j];
		from = m->src[0];
		if(m->op != RSX_FP_MOV || !m->sat || m->nsrc != 1 || m->prec > 1 || m->cond != RSX_FP_COND_TR || m->ccUpdate ||
		   m->scale || m->bx2 || m->dst != s->index || m->dstHalf != s->half || (reads & ~m->mask) || from.neg ||
		   from.abs || from.cut || from.sat || (from.type == RSX_FP_SRC_TEMP ? (m->prec || m->dstHalf) && !from.half :
												from.type != RSX_FP_SRC_CONST || m->poolReg || m->prec || m->dstHalf))
			continue;
		for(t = 0; t < n && ok; t++)
			if(G.fucode[t].flow && ((G.fucode[t].elseTarget > j && G.fucode[t].elseTarget <= i) ||
									(G.fucode[t].endTarget > j && G.fucode[t].endTarget <= i)))
				ok = 0;
		/* nobody else reads the copy; its source is still there */
		for(c = 0; c < 4 && ok; c++) {
			int e = m->dstHalf ? (m->dst & 1) * 2 + (c >> 1) : c;

			if(!((m->mask >> c) & 1))
				continue;
			for(t = j + 1; t < i && ok; t++)
				if(FpReadsReg(t, r, e))
					ok = 0;
			if(FP_LIVE_BIT(lo + i * FP_LIVE_WORDS, r * 4 + e) &&
			   !(q->dst == r && !q->dstHalf && q->cond == RSX_FP_COND_TR && ((q->mask >> e) & 1)))
				ok = 0;
			if(from.type == RSX_FP_SRC_TEMP)
				for(t = j + 1; t < i && ok; t++)
					if(FpWritesReg(t, FpRegOf(from.index, from.half),
								   from.half ? (from.index & 1) * 2 + (from.swz[c] >> 1) : from.swz[c]))
						ok = 0;
		}
		if(!ok)
			continue;
		for(k = 0, c = -1; k < 4; k++)			/* (positions not read: as one that is) */
			if(((pos >> k) & 1) && c < 0)
				c = s->swz[k];
		for(k = 0; k < 4; k++)
			from.swz[k] = m->src[0].swz[(pos >> k) & 1 ? s->swz[k] : c];
		from.sat = 1;
		if(from.type == RSX_FP_SRC_CONST) {
			memcpy(q->constVal, m->constVal, sizeof(q->constVal));
			q->constParam = m->constParam;
			q->poolReg = m->poolReg;
		}
		*s = from;
		FpSetLineAnySrc(i, 0);
		text = (char *) malloc(strlen(G.lines[G.fline[i]]) + 32);
		sprintf(text, "%s\t# source clamped to 0..1", G.lines[G.fline[i]]);
		free(G.lines[G.fline[i]]);
		G.lines[G.fline[i]] = text;
		gone[j] = 1;
		any = 1;
	}
	if(any)
		RemoveFpInsns(gone);
	free(lv);
	free(lo);
	free(gone);
}

/*
 * Fragment programs: orders each straight-line stretch of the finished code for fewer passes
 * (rsx_fp_sched.c), moving values to other registers where that helps, within the registers
 * reallocation gave the program. A stretch ends at flow instructions and their targets, as for
 * ScheduleFp; one whose listing lines are not in step with the code keeps its order.
 */
/*
 * Fragment programs: a half colour (COLOR0 declared half) written in H0, not R0, as the reference
 * compiler does: the instructions writing it write H0 (rounding to half there, which the output
 * does anyway), so a full-precision result there is no full-precision z on SCT of the last pass
 * (RsxFpFinalFence, the pass model's lanes). Only where nothing reads R0 back.
 */
static int FpNoColorH0;		/* ColorToH0Fp leaves the colour in R0 (the other choice tried) */
static int FpColorH0Done;		/* SchedulePassesFp's ColorToH0Fp moved the colour to H0 */

static int ColorToH0Fp(void)
{
	int n = G.nfucode, i, k, from = 0, early = 0, cover = 0;

	if(!G.colorH0 || FpNoColorH0)
		return 0;
	/* the colour's writes: those after the last read of R0, with no flow from there */
	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(in->flow) {
			from = i + 1;
			continue;
		}
		for(k = 0; k < in->nsrc; k++)
			if(in->src[k].type == RSX_FP_SRC_TEMP && FpRegOf(in->src[k].index, in->src[k].half) == REG_FPOUT_COLOR0)
				from = in->dst == REG_FPOUT_COLOR0 && !in->dstHalf && in->op != RSX_FP_KIL ? i : i + 1;
	}		/* (an instruction reads before it writes: the last read may be by a write of the colour) */
	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(in->flow || in->dst == RSX_FP_NO_DST || in->op == RSX_FP_KIL || FpRegOf(in->dst, in->dstHalf) != REG_FPOUT_COLOR0)
			continue;
		if(i < from) {
			/* a temp there before, or an element written early: the elements of R0 */
			int c;

			for(c = 0; c < 4; c++)
				if((in->mask >> c) & 1)
					early |= in->dstHalf ? 1 << ((in->dst & 1) * 2 + (c >> 1)) : 1 << c;
			continue;
		}
		if(in->dstHalf || G.fline[i] < 0)
			return 0;		/* (H0 or H1 already: as it is) */
		if(in->cond == RSX_FP_COND_TR)
			cover |= in->mask;
	}
	if(early & ~cover)
		return 0;		/* an element the colour does not write again after: R0 it stays */
	for(i = 0; i < 4; i++)
		if(!((cover >> i) & 1) && ((early >> (i >> 1)) & 1))
			return 0;		/* an element of H0 left as it is, in an R0 element written early (H0.w is
							   R0.y's upper half): it would read what is there, not R0.w's 0 */
	for(i = from; i < n; i++) {
		RsxFpInsn *in = &G.fucode[i];
		char *line, *a, *b, buf[256], m[8];
		int c, j = 0;

		if(in->dst != REG_FPOUT_COLOR0 || in->op == RSX_FP_KIL || in->dstHalf)
			continue;
		in->dstHalf = 1;
		line = G.lines[G.fline[i]];
		if(!(a = strchr(line, ' ')))
			continue;
		while(*a == ' ')
			a++;
		for(b = a; *b && *b != ',' && *b != '(' && *b != ';'; b++)
			;
		if(in->mask != 15) {
			m[j++] = '.';
			for(c = 0; c < 4; c++)
				if((in->mask >> c) & 1)
					m[j++] = "xyzw"[c];
		}
		m[j] = '\0';
		snprintf(buf, sizeof(buf), "%.*so[COLH]%s%s", (int) (a - line), line, m, b);
		free(G.lines[G.fline[i]]);
		G.lines[G.fline[i]] = strdup(buf);
	}
	return 1;
}

static int FpExtraRegs;		/* registers the pass scheduler may rename into beyond those the code uses */

static void SchedulePassesFp(void)
{
	char *boundary;
	int i, a, b, k, m, nregs = 0;

	FpColorH0Done = ColorToH0Fp();
	boundary = (char *) calloc(G.nfucode + 1, 1);

	for(i = 0; i < G.nfucode; i++) {
		RsxFpInsn *in = &G.fucode[i];

		if(in->flow || G.fline[i] < 0) {
			boundary[i] = boundary[i + 1] = 1;
			if(in->flow) {
				if(in->elseTarget >= 0 && in->elseTarget <= G.nfucode)
					boundary[in->elseTarget] = 1;
				if(in->endTarget >= 0 && in->endTarget <= G.nfucode)
					boundary[in->endTarget] = 1;
			}
			continue;
		}
		if(in->dst != RSX_FP_NO_DST && in->op != RSX_FP_KIL && (in->dstHalf ? in->dst / 2 : in->dst) + 1 > nregs)
			nregs = (in->dstHalf ? in->dst / 2 : in->dst) + 1;
		for(k = 0; k < in->nsrc; k++) {
			if(in->src[k].type == RSX_FP_SRC_TEMP &&
			   (in->src[k].half ? in->src[k].index / 2 : in->src[k].index) + 1 > nregs)
				nregs = (in->src[k].half ? in->src[k].index / 2 : in->src[k].index) + 1;
		}
	}
	for(a = 0; a < G.nfucode; a = b) {
		int *perm, contiguous = 1, how;
		unsigned char *map;
		RsxFpInsn *code;
		char **lines;

		if(G.fucode[a].flow || G.fline[a] < 0) {
			b = a + 1;
			continue;
		}
		for(b = a + 1; b < G.nfucode && !boundary[b]; b++)
			;
		m = b - a;
		for(i = a; i + 1 < b; i++)
			contiguous &= G.fline[i + 1] == G.fline[i] + 1;
		if(m < 3 || !contiguous)
			continue;
		perm = (int *) malloc(m * sizeof(int));
		map = (unsigned char *) malloc((size_t) m * RSX_FP_RENAME_NREGS);
		how = RsxFpRenamePasses(G.fucode, G.nfucode, a, b,
								nregs + FpExtraRegs <= RSX_FP_MAX_TEMPS ? nregs + FpExtraRegs : RSX_FP_MAX_TEMPS,
								(unsigned long long) G.reserved, perm, map);
		if(how == 2) {
			for(k = 0; k < m; k++)
				RenameLineRegs(G.fline[a + k], map + (size_t) k * RSX_FP_RENAME_NREGS);
		}
		if(how) {
			code = (RsxFpInsn *) malloc(m * sizeof(RsxFpInsn));
			lines = (char **) malloc(m * sizeof(char *));
			for(k = 0; k < m; k++) {
				code[k] = G.fucode[a + perm[k]];
				lines[k] = G.lines[G.fline[a + perm[k]]];
			}
			for(k = 0; k < m; k++) {
				G.fucode[a + k] = code[k];
				G.lines[G.fline[a] + k] = lines[k];
			}
			free(code);
			free(lines);
		}
		free(map);
		free(perm);
	}
	free(boundary);
}

/* The fragment program's code and listing, for AllocateAndScheduleFp to go back to (kept in the
   arena: it saves and drops them by the hundred). */
typedef struct FpState {
	RsxFpInsn *code;
	int *fline;
	char **lines;
	int ncode, nlines, ninsns, maxTemp;
} FpState;

static void FpSaveState(FpState *st)
{
	int i;

	st->ncode = G.nfucode;
	st->nlines = G.nlines;
	st->ninsns = G.ninsns;
	st->maxTemp = G.maxTemp;
	st->code = (RsxFpInsn *) RsxArenaAlloc((st->ncode + 1) * sizeof(RsxFpInsn));
	st->fline = (int *) RsxArenaAlloc((st->ncode + 1) * sizeof(int));
	st->lines = (char **) RsxArenaAlloc((st->nlines + 1) * sizeof(char *));
	memcpy(st->code, G.fucode, st->ncode * sizeof(RsxFpInsn));
	memcpy(st->fline, G.fline, st->ncode * sizeof(int));
	for(i = 0; i < st->nlines; i++)
		st->lines[i] = G.lines[i] ? RsxArenaStrdup(G.lines[i]) : NULL;
}

/* Back to st (which stays as it is). */
static void FpLoadState(const FpState *st)
{
	int i;

	for(i = 0; i < G.nlines; i++)
		free(G.lines[i]);
	while(G.maxfucode < st->ncode)
		NewFpInsn();
	memcpy(G.fucode, st->code, st->ncode * sizeof(RsxFpInsn));
	memcpy(G.fline, st->fline, st->ncode * sizeof(int));
	G.nfucode = st->ncode;
	for(i = 0; i < st->nlines; i++)
		G.lines[i] = st->lines[i] ? strdup(st->lines[i]) : NULL;
	G.nlines = st->nlines;
	G.ninsns = st->ninsns;
	G.maxTemp = st->maxTemp;
}

static void FpFreeState(FpState *st)
{
	int i;

	for(i = 0; i < st->nlines; i++)
		RsxArenaFree(st->lines[i]);
	RsxArenaFree(st->code);
	RsxArenaFree(st->fline);
	RsxArenaFree(st->lines);
}

/* Registers cost nothing for now (FpPipelineFp's first search). */
static int FpRegsFree;

/* How many thousandths longer a long program runs in regs registers than in six, whatever its
   lookups: measured on the PS3, the same code with more and more registers declared. Little up to
   15, a twentieth for each one past 18. */
static int FpRegsPerMille(int regs)
{
	static const short more[] = {0, 2, 4, 6, 9, 13, 17, 26, 35, 46, 60, 76, 92, 136, 182, 240, 305, 342, 378};	/* 6 to 24 */

	return regs <= 6 ? 0 : regs <= 24 ? more[regs - 6] : 378 + (regs - 24) * 55;
}

/* What the pass model gives the code, in sixths of a cycle: the cycles of each straight stretch
   (its passes, and what ending the program or a branch costs), those in a loop counted eight
   times, and one for each flow instruction; and a sixth for each register past six and each lookup
   at interpolated coordinates, of which it counts five at most. More registers leave fewer
   fragments in flight to hide a lookup's latency: measured on the hardware with compressed
   textures larger than the cache (with one that stays in it, twelve registers cost nothing).
   Lookups at computed coordinates cost little more there. */
static int FpCodeCost(void)
{
	int n = G.nfucode, i, a, cost = 0, lookups = 0, inner = 0, regs = FpUnusedTemp();
	char *inLoop = (char *) calloc(n + 1, 1);

	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(in->flow && (in->op == RSX_FP_LOOP || in->op == RSX_FP_REP))
			for(a = i; a < n && a < in->endTarget; a++)
				inLoop[a] = 1;
	}
	for(a = 0; a < n; a = i) {
		if(G.fucode[a].flow) {
			cost += inLoop[a] ? 8 : 1;
			i = a + 1;
			continue;
		}
		for(i = a + 1; i < n && !G.fucode[i].flow && !FpJoins(i); i++)
			;
		cost += RsxFpStretchCycles(G.fucode, n, a, i, (unsigned long long) G.reserved) * (inLoop[a] ? 8 : 1);
	}
	for(i = 0; i < n; i++)
		if(!G.fucode[i].flow && IsFpLookup(G.fucode[i].op) && G.fucode[i].src[0].type == RSX_FP_SRC_INPUT) {
			if(inLoop[i])
				inner++;
			else
				lookups++;
		}
	lookups = (lookups < 5 ? lookups : 5) + (inner < 5 ? inner : 5) * 8;
	if(regs < 0)
		regs = FP_LIVE_REGS;
	free(inLoop);
	cost *= 6;
	if(regs <= 6 || FpRegsFree)
		return cost;
	a = (int) (cost * (long long) FpRegsPerMille(regs) / 1000);
	lookups *= regs - 6;
	return cost + (a > lookups ? a : lookups);
}

/*
 * Fragment programs: registers, then the order of each stretch for the hardware's passes. The
 * registers come from one of the instruction orders ReallocateTemps tries; it keeps the one
 * needing fewest registers, which is not always the one the pass scheduler can do most with:
 * each order goes through to the scheduled code, and the one the pass model gives fewest
 * passes is kept (the fewest registers' on a tie). Registers cost too, which the pass model does
 * not see (more of them hide less of a lookup's latency; very many slow any program): an order
 * may take at most two more than the fewest, and more than eight only where that one does.
 */
/*
 * Fragment programs: elements of computations nothing needs (FpUsefulLiveness) not written,
 * outside loops and in output registers too ("MAD R0.xyz" for an R0 whose w is written again
 * before anything reads it). A narrower instruction may leave the other half of its pass free; it
 * may also tie the scheduler down, so AllocateAndScheduleFp keeps it only where the pass model
 * gives fewer passes. Not lookups (DropDeadResultsFp), packs or half results; a conditional write
 * too ("MUL R0(NE.x), R0, R1" for "if(k) c *= t; c.w = 1": an element dead after it is dead
 * whether it writes or not).
 * Returns whether any changed.
 */
static int FpNarrowInputCopies;	/* NarrowDeadFp: only copies of inputs ("MOV R3, f[TEX0]") */

static int NarrowDeadFp(void)
{
	int n = G.nfucode, i, c, r, live, any = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));

	FpUsefulLiveness(lv, lo, NULL);
	for(i = 0; i < n; i++) {
		RsxFpInsn *in = &G.fucode[i];
		const unsigned long long *out = lo + (size_t) i * FP_LIVE_WORDS;

		if(in->flow || in->op == RSX_FP_KIL || IsFpLookup(in->op) || G.fline[i] < 0 || in->dst == RSX_FP_NO_DST ||
		   in->dstHalf || in->ccUpdate || in->halfOut ||
		   in->op == RSX_FP_PK4 || in->op == RSX_FP_UP4 || in->op == RSX_FP_PK2 || in->op == RSX_FP_UP2 ||
		   FpPackOp(in->op) || in->op == RSX_FP_PK16 || in->op == RSX_FP_UP16 || (r = FpRegOf(in->dst, 0)) >= FP_LIVE_REGS)
			continue;
		if(FpNarrowInputCopies && (in->op != RSX_FP_MOV || in->src[0].type != RSX_FP_SRC_INPUT))
			continue;
		live = 0;
		for(c = 0; c < 4; c++)
			if(((in->mask >> c) & 1) && FP_LIVE_BIT(out, r * 4 + c))
				live |= 1 << c;
		if(live && live != in->mask) {
			in->mask = live;
			FpSetLineDst(i);
			any = 1;
		}
	}
	free(lv);
	free(lo);
	return any;
}

/* Schedules the code as it is and keeps it in *best if cheaper; with a half colour moved to H0
   (ColorToH0Fp), as the reference compiler has it, also left in R0, kept where the pass model
   finds that cheaper. */
static int FpVariantRegCap;	/* > 0: a candidate taking more registers is not kept (InputReadCopiesFp) */
static void ScheduleCandidateFp(FpState *best, int *bestCost)
{
	FpState pre;
	int cost, h0;

	FpSaveState(&pre);
	SchedulePassesFp();
	h0 = FpColorH0Done;
	cost = FpCodeCost();
	if(FpVariantRegCap > 0 && FpUnusedTemp() > FpVariantRegCap)
		cost = 1 << 30;
	if(*bestCost < 0 || cost < *bestCost) {
		if(*bestCost >= 0)
			FpFreeState(best);
		FpSaveState(best);
		*bestCost = cost;
	}
	if(h0 && Cg->options.OptLevel >= 3) {
		FpLoadState(&pre);
		FpNoColorH0 = 1;
		SchedulePassesFp();
		FpNoColorH0 = 0;
		cost = FpCodeCost();
		if(FpVariantRegCap > 0 && FpUnusedTemp() > FpVariantRegCap)
			cost = 1 << 30;
		if(cost < *bestCost) {
			FpFreeState(best);
			FpSaveState(best);
			*bestCost = cost;
		}
	}
	/* again with a register more to move values into: a value the allocation left where it ties
	   the order down (a result written over a register still read) finds a free one; kept where
	   the model finds it cheaper, the register it adds counted */
	{
		FpLoadState(&pre);
		FpExtraRegs = 1;
		SchedulePassesFp();
		FpExtraRegs = 0;
		cost = FpCodeCost();
		if(FpVariantRegCap > 0 && FpUnusedTemp() > FpVariantRegCap)
			cost = 1 << 30;
		if(cost < *bestCost) {
			FpFreeState(best);
			FpSaveState(best);
			*bestCost = cost;
		}
	}
	FpFreeState(&pre);
}

#define LONG_SWEEP 100

/*
 * Fragment programs: a value of one element moved to the other half of the ALUs (x, y or z to w,
 * w to x, y or z), in a free element of a register below the seventh, where the pass model finds
 * the code then cheaper. x, y and z go to SCT0 and SCB0, w to SCT1 and SCB1: a scalar beside a
 * vector operation of xyz shares its pass on the other half (as the reference compiler keeps a
 * scalar in w: "MULR_sat R0.w" beside "DIVSQR R0.xyz"). On the cheapest schedule found (*best):
 * each value once, in the first free element of the other half; the moved code scheduled again
 * where, in the order it has, it is no dearer; an improvement kept for the next value.
 *
 * Also a value the output register holds for a while ("MADR R0.w" read before the output's w is
 * written): out of it, the output's element is free for its write earlier. Two moves may gain
 * only together (a scale out of R0.w, then a scalar into it, beside a DIVSQR R0.xyz): a move the
 * model finds as cheap is kept too where it takes no new register, and the values are tried once
 * more after one was; where none of it ends cheaper, the code stays as it was. With intoOutputs,
 * the second sweep also moves values into a free element of an output register.
 *
 * One sweep (again: the second); returns whether to try the values once more.
 */
static int ScalarSweepFp(FpState *best, int *bestCost, int again, int intoOutputs)
{
	int i, n, c, e, rr, nuse, last, cost, ties = 0;
	unsigned long long *lv, *lo;
	int *use, *useK;

	FpLoadState(best);
	n = G.nfucode;
	lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int));
	useK = use + (n + 1) * 3;
	for(i = 0; i < n && !G.failed; i++) {
		int one = 0, top = 0, q;

		FpLoadState(best);
		if(G.nfucode != n)
			break;
		for(q = 0; q < n; q++)		/* the registers the code takes */
			if(G.fucode[q].dst != RSX_FP_NO_DST && !G.fucode[q].flow &&
			   FpRegOf(G.fucode[q].dst, G.fucode[q].dstHalf) >= top)
				top = FpRegOf(G.fucode[q].dst, G.fucode[q].dstHalf) + 1;
		FpLiveness(lv, lo);
		{
			RsxFpInsn *d = &G.fucode[i];
			int r;

			if(!FpMovableDef(d) || G.fline[i] < 0 || d->dst >= FP_LIVE_REGS)
				continue;		/* (out of a reserved register too: FpScalarReaders keeps an output's value) */
			r = d->dst;
			for(c = 0; !((d->mask >> c) & 1); c++)
				;
			nuse = FpScalarReaders(i, r, c, lv, lo, use, useK, &last);
			if(nuse < 0)
				continue;
			/* (or a new register, up to six: more slow its lookups) */
			for(rr = 0; rr <= G.maxTemp && rr < 6 && rr < FP_LIVE_REGS && !one; rr++) {
				if(((G.reserved >> rr) & 1) && !(intoOutputs && again))
					continue;		/* (an output register: in the second sweep, where asked) */
				for(e = 0; e < 4 && !one; e++) {
					if((e == 3) == (c == 3) || !FpMovesElement(&G.fucode[i], c, e) ||
					   !FpElementFree(i, last, rr, e, lv, lo))
						continue;
					FpLoadState(best);
					FpLiveness(lv, lo);
					nuse = FpScalarReaders(i, r, c, lv, lo, use, useK, &last);
					FpMoveScalar(G.fucode, i, c, rr, e, use, useK, nuse, 1);
					one = 1;		/* the first free element only (each try schedules the program) */
					if(FpCodeCost() > *bestCost) {
						FpLoadState(best);
						FpLiveness(lv, lo);
						continue;		/* worse in the order it has: not scheduled again */
					}
					FpNoColorH0 = 1;
					RsxFpQuick = n > LONG_SWEEP;
					SchedulePassesFp();
					RsxFpQuick = 0;
					FpNoColorH0 = 0;
					cost = FpCodeCost();
					if(cost < *bestCost || (cost == *bestCost && rr < top)) {
						ties += cost == *bestCost;
						FpFreeState(best);
						FpSaveState(best);
						*bestCost = cost;
					}
					FpLoadState(best);
					FpLiveness(lv, lo);
				}
			}
		}
	}
	ties = ties && !G.failed && G.nfucode == n;
	FpLoadState(best);
	free(lv);
	free(lo);
	free(use);
	return ties;
}

/*
 * The moves of a sweep, made one after the other, depend on which comes first: a value
 * moved into the output register (held there before the output's element is written) gains
 * where other moves have made room for it ("MULR_sat R0.w" beside "DIVSQR R0.xyz" once the scale
 * left R0.w, in gbuffer_alpha), and a move there taken early keeps a better one from its place.
 * So two second sweeps from the first one's code, the other moving into the output registers;
 * the cheaper kept, the first where they cost the same.
 *
 * In programs over LONG_SWEEP instructions, where the sweeps take most of -O3's time: only for the cheapest of
 * the rounds' (last), and each try scheduled in fewer ways (RsxFpQuick). Over 280 long shaders that takes
 * 43% off the time for 0.4% more cycles.
 */
static void ScalarLanesFp(FpState *best, int *bestCost, int last)
{
	FpState init, alt;
	int cost, initCost = *bestCost;

	if(Cg->options.OptLevel < 3 || last != (best->ncode > LONG_SWEEP))
		return;
	FpLoadState(best);
	FpSaveState(&init);
	if(ScalarSweepFp(best, bestCost, 0, 0)) {
		FpLoadState(best);
		FpSaveState(&alt);
		cost = *bestCost;
		ScalarSweepFp(best, bestCost, 1, 0);
		if(!G.failed) {
			ScalarSweepFp(&alt, &cost, 1, 1);
			if(!G.failed && cost < *bestCost) {
				FpFreeState(best);
				FpLoadState(&alt);
				FpSaveState(best);
				*bestCost = cost;
			}
		}
		FpFreeState(&alt);
	}
	if(*bestCost == initCost) {
		FpFreeState(best);			/* nothing cheaper: as it was */
		FpLoadState(&init);
		FpSaveState(best);
	}
	FpFreeState(&init);
	FpLoadState(best);
}

/*
 * Fragment programs: a copy of elements of an input ("MOV R0.xyz, -f[TEX0].z", a constructor
 * "float3(d, d, d)" of d = -viewPos.z) reads them from a plain copy of that input instead
 * ("MOV R2.xyz, f[TEX0]", for viewPos itself), which then comes first: moved up where nothing in
 * between touches its elements. ForwardMovesFp then forwards the copy into its readers ("SGE R0.xyz,
 * -R2.z, c"), as the reference compiler has it: an instruction reading f[] takes SCT's
 * interpolation in its pass, and the input is interpolated once. On the registers allocated:
 * AllocateAndScheduleFp schedules the code both ways. Returns whether any copy changed.
 */
static int InputElementsFromCopyFp(void)
{
	int n = G.nfucode, i, c, t, k, a, b, any = 0;

	for(i = 0; i < n; i++) {
		RsxFpInsn *p = &G.fucode[i];
		const RsxFpSrc *ps = &p->src[0];
		int need = 0, r = -1, rm = 0, cp;

		if(p->flow || p->op != RSX_FP_MOV || p->nsrc != 1 || p->sat || p->scale || p->bx2 || p->ccUpdate ||
		   p->cond != RSX_FP_COND_TR || p->dst == RSX_FP_NO_DST || G.fline[i] < 0 ||
		   ps->type != RSX_FP_SRC_INPUT)
			continue;
		for(k = 0; k < 4; k++)
			if((p->mask >> k) & 1)
				need |= 1 << ps->swz[k];
		/* a plain copy of the same input holding those elements, in the same straight run */
		for(c = 0; c < n; c++) {
			const RsxFpInsn *f = &G.fucode[c];

			if(c == i || f->flow || f->op != RSX_FP_MOV || f->nsrc != 1 || f->sat || f->scale || f->bx2 ||
			   f->ccUpdate || f->cond != RSX_FP_COND_TR || f->dst == RSX_FP_NO_DST || f->halfOut ||
			   G.fline[c] < 0 || f->src[0].type != RSX_FP_SRC_INPUT || f->src[0].neg || f->src[0].abs ||
			   f->input != p->input || f->noPersp != p->noPersp || (f->mask & need) != need ||
			   (f->prec && f->prec > p->prec) || ((G.reserved >> f->dst) & 1) ||
			   FpRegOf(f->dst, f->dstHalf) >= FP_LIVE_REGS)
				continue;
			for(k = 0; k < 4 && (!((f->mask >> k) & 1) || f->src[0].swz[k] == k); k++)
				;
			if(k < 4)
				continue;
			a = c < i ? c : i;
			b = c < i ? i : c;
			r = FpRegOf(f->dst, f->dstHalf);
			/* the copy's elements as elements of its R register (an H copy, "MOVH H2, f[TEX1]",
			   holds half of R1) */
			rm = 0;
			for(k = 0; k < 4; k++)
				if((f->mask >> k) & 1)
					rm |= 1 << (f->dstHalf ? (f->dst & 1) * 2 + (k >> 1) : k);
			for(t = a + 1; t <= b; t++)
				if(G.fucode[t].flow || FpJoins(t) || G.fline[t] < 0)
					break;
			if(t <= b) {
				r = -1;
				continue;
			}
			/* nothing in between writes the elements (nor, where the copy moves up, reads them) */
			for(t = a + 1; t < b; t++)
				if((FpWriteMask(t, r) & rm) || (c > i && (FpReadMask(t, r) & rm)))
					break;
			if(t < b || (c > i && ((FpReadMask(i, r) | FpWriteMask(i, r)) & rm))) {
				r = -1;
				continue;
			}
			break;
		}
		if(r < 0 || c >= n)
			continue;
		cp = c > i ? i : c;		/* where the copy is after the move */
		if(c > i) {
			/* the copy moves up to i, the code and its listing lines between one down */
			RsxFpInsn mv = G.fucode[c];
			char *text = G.lines[G.fline[c]];
			int *ln = (int *) malloc((size_t) (c - i + 1) * sizeof(int)), m, x, y;
			char **tx = (char **) malloc((size_t) (c - i + 1) * sizeof(char *));

			for(t = i; t <= c; t++) {
				ln[t - i] = G.fline[t];
				tx[t - i] = G.lines[G.fline[t]];
			}
			/* the lines in ascending order, then given out again in the new code order */
			m = c - i + 1;
			for(x = 1; x < m; x++)
				for(y = x; y > 0 && ln[y] < ln[y - 1]; y--) {
					int tl = ln[y];

					ln[y] = ln[y - 1];
					ln[y - 1] = tl;
				}
			memmove(&G.fucode[i + 1], &G.fucode[i], (size_t) (c - i) * sizeof(RsxFpInsn));
			G.fucode[i] = mv;
			memmove(&tx[1], &tx[0], (size_t) (c - i) * sizeof(char *));
			tx[0] = text;
			for(t = i; t <= c; t++) {
				G.fline[t] = ln[t - i];
				G.lines[ln[t - i]] = tx[t - i];
			}
			free(ln);
			free(tx);
			i++;		/* (the element copy, one down) */
			p = &G.fucode[i];
		}
		p->src[0].type = RSX_FP_SRC_TEMP;
		p->src[0].index = G.fucode[cp].dst;
		p->src[0].half = G.fucode[cp].dstHalf;
		FpSetLineAnySrc(i, 0);
		any = 1;
	}
	return any;
}

/*
 * Fragment programs: an element of an input with perspective correction an instruction reads
 * itself ("MUL R1.y, R1.y, f[TEX5].z", the shininess in lit()'s chain) gets a copy of its own,
 * "MOV R3.w, f[TEX5].z", in the element of a register (of those the program has) free from the
 * earliest point before the reader, and the reader reads the copy. An instruction reading f[]
 * takes SCT's interpolation in its pass: the copy may go to an earlier pass that has room, the
 * reader then sharing its pass (the reference compiler copies such inputs early). Not in
 * programs that branch. On the registers allocated: AllocateAndScheduleFp schedules the code both
 * ways. Returns whether any read changed.
 */
static int InputReadCopiesFp(void)
{
	int n = G.nfucode, i, k, p, t, r, e, any = 0, nregs = FpUnusedTemp();
	unsigned long long *lv, *lo;

	for(i = 0; i < n; i++)
		if(G.fucode[i].flow || G.fline[i] < 0)
			return 0;
	if(nregs < 0)
		nregs = G.maxTemp;
	lv = (unsigned long long *) malloc(((size_t) n + 2) * FP_LIVE_WORDS * sizeof(unsigned long long));
	lo = (unsigned long long *) malloc(((size_t) n + 2) * FP_LIVE_WORDS * sizeof(unsigned long long));
	FpLiveness(lv, lo);
	for(i = 0; i < G.nfucode; i++) {
		RsxFpInsn *in = &G.fucode[i];
		int ce = -1, bestR = -1, bestE = -1, bestFrom = 1 << 30;

		if(in->op == RSX_FP_MOV || in->op == RSX_FP_KIL || IsFpLookup(in->op) || in->noPersp)
			continue;
		for(k = 0; k < in->nsrc; k++)
			if(in->src[k].type == RSX_FP_SRC_INPUT)
				break;
		if(k == in->nsrc)
			continue;
		{
			int pos = RsxFpReadPositions(in->op, k, in->mask);

			for(p = 0; p < 4; p++)
				if((pos >> p) & 1) {
					if(ce >= 0 && in->src[k].swz[p] != ce)
						break;
					ce = in->src[k].swz[p];
				}
			if(p < 4 || ce < 0)
				continue;		/* (one element only) */
		}
		/* the element free from the earliest point up to i */
		for(r = 0; r < nregs && r < FP_LIVE_REGS; r++) {
			if((G.reserved >> r) & 1)
				continue;
			for(e = 0; e < 4; e++) {
				int from = 0;

				if(FP_LIVE_BIT(lv + i * FP_LIVE_WORDS, r * 4 + e))
					continue;
				for(t = i - 1; t >= 0; t--)
					if(FP_LIVE_BIT(lv + t * FP_LIVE_WORDS, r * 4 + e) || FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + e) ||
					   ((FpWriteMask(t, r) | FpReadMask(t, r)) >> e & 1)) {
						from = t + 1;
						break;
					}
				if(from < bestFrom) {
					bestFrom = from;
					bestR = r;
					bestE = e;
				}
			}
		}
		if(bestR < 0)
			continue;
		{
			/* the copy goes in at bestFrom, with a listing line before that instruction's */
			RsxFpInsn cp, *nw;
			int line = G.fline[bestFrom], c;
			char buf[96], *text;
			static const char xyzw[] = "xyzw";

			RsxFpInitInsn(&cp);
			cp.op = RSX_FP_MOV;
			cp.dst = bestR;
			cp.mask = 1 << bestE;
			cp.nsrc = 1;
			cp.src[0].type = RSX_FP_SRC_INPUT;
			for(c = 0; c < 4; c++)
				cp.src[0].swz[c] = (unsigned char) ce;
			cp.input = in->input;
			cp.noPersp = 0;
			nw = NewFpInsn();		/* (may move the code: in is stale after this) */
			(void) nw;
			memmove(&G.fucode[bestFrom + 1], &G.fucode[bestFrom], (size_t) (G.nfucode - 1 - bestFrom) * sizeof(RsxFpInsn));
			memmove(&G.fline[bestFrom + 1], &G.fline[bestFrom], (size_t) (G.nfucode - 1 - bestFrom) * sizeof(int));
			G.fucode[bestFrom] = cp;
			snprintf(buf, sizeof(buf), "MOV     R%d.%c, f[%s].%c;", bestR, xyzw[bestE], FpInputName(cp.input), xyzw[ce]);
			Line(buf);
			text = G.lines[G.nlines - 1];
			memmove(G.lines + line + 1, G.lines + line, (G.nlines - 1 - line) * sizeof(char *));
			G.lines[line] = text;
			for(t = 0; t < G.nfucode; t++)
				if(t != bestFrom && G.fline[t] >= line)
					G.fline[t]++;
			G.fline[bestFrom] = line;
			CountInsn();
			i++;
			in = &G.fucode[i];
			in->src[k].type = RSX_FP_SRC_TEMP;
			in->src[k].index = bestR;
			in->src[k].half = 0;
			for(c = 0; c < 4; c++)
				in->src[k].swz[c] = (unsigned char) bestE;
			FpSetLineSrc(i, k);
			any = 1;
			n = G.nfucode;
			free(lv);
			free(lo);
			lv = (unsigned long long *) malloc(((size_t) n + 2) * FP_LIVE_WORDS * sizeof(unsigned long long));
			lo = (unsigned long long *) malloc(((size_t) n + 2) * FP_LIVE_WORDS * sizeof(unsigned long long));
			FpLiveness(lv, lo);
		}
	}
	free(lv);
	free(lo);
	return any;
}

/*
 * Fragment programs: "spec * COL1 + albedo * diffuse", the sum of two products one of which reads
 * a colour, the other way round: "MUL R4.xyz, f[COL1], R3.z; MAD R4.xyz, R0, R3.y, R4" becomes
 * "MOV R5.xyz, f[COL1]; MUL R4.xyz, R0, R3.y; MAD R4.xyz, R5, R3.z, R4". An instruction reading a
 * colour takes SCT1, SRB and SCB, and no arithmetic goes on SCT0 beside it: the copy can go in an
 * earlier pass that has SCT free (the one of a LIF, say), and MUL and MAD then share one. Of the
 * two products the MAD takes the colour's, as in the reference compiler's code. Before the
 * allocation, in new registers. Returns whether any changed: FpPipelineFp schedules both.
 */
static int ColorProductsFp(void)
{
	int i, j, k, o, p, t, c, e, last, any = 0, nr;
	unsigned long long *lv, *lo;
	int *use, *useK;

	for(i = 0; i < G.nfucode; i++) {
		RsxFpInsn mul, mad, cp, *x = &G.fucode[i];
		int line, ok, lines[2];
		char buf[96], *text;
		static const char xyzw[] = "xyzw";

		if(x->flow || x->op != RSX_FP_MUL || x->noPersp || G.fline[i] < 0 || (x->input != RSX_FP_IN_COL0 && x->input != RSX_FP_IN_COL1) ||
		   x->sat || x->scale || x->bx2 || x->ccUpdate || x->cond != RSX_FP_COND_TR || x->prec || x->dst == RSX_FP_NO_DST ||
		   x->dstHalf || x->dst >= FP_LIVE_REGS || ((G.reserved >> x->dst) & 1))
			continue;
		k = x->src[0].type == RSX_FP_SRC_INPUT ? 0 : 1;
		o = 1 - k;
		if(x->src[k].type != RSX_FP_SRC_INPUT || x->src[o].type != RSX_FP_SRC_TEMP)
			continue;
		nr = FpUnusedTemp();
		if(nr < 0 || nr + 1 >= RSX_FP_MAX_TEMPS)
			break;
		lv = (unsigned long long *) malloc(((size_t) G.nfucode + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
		lo = (unsigned long long *) malloc(((size_t) G.nfucode + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
		use = (int *) malloc((size_t) (G.nfucode + 1) * 6 * sizeof(int));
		useK = use + (G.nfucode + 1) * 3;
		FpLiveness(lv, lo);
		ok = FpVectorReaders(i, x->dst, x->mask, lv, lo, use, useK, &last) == 1 && useK[0] == 2;
		j = ok ? use[0] : 0;
		free(lv);
		free(lo);
		free(use);
		if(!ok)
			continue;
		mul = *x;
		mad = G.fucode[j];
		if(mad.op != RSX_FP_MAD || mad.prec || mad.src[2].abs || mad.src[2].half || G.fline[j] < 0 ||
		   mad.src[0].type != RSX_FP_SRC_TEMP || mad.src[1].type != RSX_FP_SRC_TEMP)
			continue;
		/* the colour product's other factor still there at the MAD */
		for(t = i + 1; t < j && ok; t++) {
			if(G.fucode[t].flow || G.fline[t] < 0)
				ok = 0;
			for(e = 0; e < 4 && ok; e++)
				if((RsxFpReadPositions(RSX_FP_MUL, o, mul.mask) >> e) & 1) {
					int r = mul.src[o].index, el = mul.src[o].swz[e];

					ok = !(mul.src[o].half ? FpWritesReg(t, r >> 1, (r & 1) * 2 + (el >> 1)) : FpWritesReg(t, r, el));
				}
		}
		if(!ok)
			continue;

		RsxFpInitInsn(&cp);
		cp.op = RSX_FP_MOV;
		cp.dst = nr;
		cp.nsrc = 1;
		cp.input = mul.input;
		cp.src[0].type = RSX_FP_SRC_INPUT;
		for(c = 0; c < 4; c++)
			cp.src[0].swz[c] = (unsigned char) c;
		for(p = 0; p < 4; p++)
			if((mad.mask >> p) & 1)
				cp.mask |= 1 << mul.src[k].swz[mad.src[2].swz[p]];

		/* the instructions between move up; at j - 1 the other product, at j the MAD */
		lines[0] = G.fline[i];
		text = G.lines[lines[0]];
		for(t = i; t < j - 1; t++)
			G.fucode[t] = G.fucode[t + 1];
		{
			int *ln = (int *) malloc((size_t) (j - i) * sizeof(int));
			char **tx = (char **) malloc((size_t) (j - i) * sizeof(char *));

			for(t = i; t < j; t++) {
				ln[t - i] = G.fline[t];
				tx[t - i] = G.lines[G.fline[t]];
			}
			for(t = i; t < j - 1; t++)
				G.lines[ln[t - i]] = tx[t + 1 - i];
			G.lines[ln[j - 1 - i]] = text;
			free(ln);
			free(tx);
		}
		x = &G.fucode[j - 1];
		*x = mul;
		x->input = 0;
		x->dst = nr + 1;
		x->mask = mad.mask;
		x->src[0] = mad.src[0];
		x->src[1] = mad.src[1];
		x = &G.fucode[j];
		for(p = 0; p < 4; p++) {
			e = mad.src[2].swz[p];
			x->src[0].swz[p] = mul.src[k].swz[e];
			x->src[1].swz[p] = mul.src[o].swz[e];
			x->src[2].swz[p] = (unsigned char) p;
		}
		x->src[0].type = RSX_FP_SRC_TEMP;
		x->src[0].index = nr;
		x->src[0].half = 0;
		x->src[0].abs = mul.src[k].abs;
		x->src[0].neg = mul.src[k].neg ^ mad.src[2].neg;
		x->src[1].type = RSX_FP_SRC_TEMP;
		x->src[1].index = mul.src[o].index;
		x->src[1].half = mul.src[o].half;
		x->src[1].abs = mul.src[o].abs;
		x->src[1].neg = mul.src[o].neg;
		x->src[2].index = nr + 1;
		x->src[2].half = 0;
		x->src[2].neg = 0;
		for(e = -1, p = 0; p < 4; p++)		/* the unread positions as the listing has them */
			if((mad.mask >> p) & 1)
				e = p;
			else if(e >= 0)
				for(c = 0; c < 3; c++)
					x->src[c].swz[p] = x->src[c].swz[e];
		FpSetLineDst(j - 1);
		FpSetLineAnySrc(j - 1, 0);
		FpSetLineAnySrc(j - 1, 1);
		for(c = 0; c < 3; c++)
			FpSetLineAnySrc(j, c);

		/* the copy, before the MUL */
		line = G.fline[j - 1];
		NewFpInsn();
		memmove(&G.fucode[j], &G.fucode[j - 1], (size_t) (G.nfucode - j) * sizeof(RsxFpInsn));
		memmove(&G.fline[j], &G.fline[j - 1], (size_t) (G.nfucode - j) * sizeof(int));
		G.fucode[j - 1] = cp;
		for(e = 0, p = 0; p < 4; p++)
			if((cp.mask >> p) & 1)
				buf[e++] = xyzw[p];
		buf[e] = 0;
		{
			char mov[96];

			snprintf(mov, sizeof(mov), e == 4 ? "MOV     R%d, f[%s];" : "MOV     R%d.%s, f[%s];", nr,
					 e == 4 ? FpInputName(cp.input) : buf, FpInputName(cp.input));
			Line(mov);
		}
		text = G.lines[G.nlines - 1];
		memmove(G.lines + line + 1, G.lines + line, (G.nlines - 1 - line) * sizeof(char *));
		G.lines[line] = text;
		for(t = 0; t < G.nfucode; t++)
			if(t != j - 1 && G.fline[t] >= line)
				G.fline[t]++;
		G.fline[j - 1] = line;
		CountInsn();
		if(G.maxTemp < nr + 2)
			G.maxTemp = nr + 2;
		any = 1;
	}
	return any;
}

static void RetargetValuesFp(FpState *best, int *bestCost);

/* Returns the model's cost of the code it keeps (FpCodeCost), or -1 for none. */
/*
 * Fragment programs: a value of two elements moved to the other half of the ALUs: x and y to z and
 * w, or z and w to x and y, of its own register or of another below the seventh. An operation on
 * xy takes half 0 of its unit and one on zw half 1, so two coordinates computed for two lookups
 * share a pass ("ADDR R0.xy, R1.zwzz, c; ADDR R0.zw, R1, c" in the reference compiler's filters),
 * where two on xy take two. On the cheapest schedule found (*best), after the scalars
 * (ScalarLanesFp), values in R and in H registers: each with every register that has the two
 * elements free, until the pass model finds one cheaper; else the first it finds as cheap
 * without a new register is kept for the next values, and the values are tried once more. Where
 * nothing ends cheaper the code stays as it was. With lookupsOnly, just the values a lookup reads:
 * each try schedules the program again, so all the others only in short programs.
 */
#define FP_VECTOR_LANES_ALL 32		/* the instructions of a program whose every value is tried */

static void VectorLanesFp(FpState *best, int *bestCost, int lookupsOnly)
{
	int i, n, c, rr, last, cost, ties = 0, again, initCost = *bestCost;
	FpState init;
	unsigned long long *lv, *lo;
	int *use, *useK;

	FpLoadState(best);
	FpSaveState(&init);
	n = G.nfucode;
	lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int));
	useK = use + (n + 1) * 3;
	for(again = 0; again < 2 && (!again || ties); again++) {
		for(i = 0; i < n && !G.failed; i++) {
			int top = 0, tied = 0, cheaper = 0, q;
			FpState tie;

			FpLoadState(best);
			if(G.nfucode != n)
				break;
			for(q = 0; q < n; q++)		/* the registers the code takes */
				if(G.fucode[q].dst != RSX_FP_NO_DST && !G.fucode[q].flow &&
				   FpRegOf(G.fucode[q].dst, G.fucode[q].dstHalf) >= top)
					top = FpRegOf(G.fucode[q].dst, G.fucode[q].dstHalf) + 1;
			for(rr = 0; rr <= top * 2 && rr < 12 && !cheaper; rr++) {
				RsxFpInsn *d = &G.fucode[i];
				int half = d->dstHalf, dst = half ? rr : rr >> 1, to[4] = { 2, 3, 0, 1 }, r, nuse, ok = 1;

				if((d->mask != 3 && d->mask != 12) || G.fline[i] < 0 ||
				   !(half ? FpHalfMovable(d) : FpMovableVecDef(d)))
					break;
				r = FpRegOf(d->dst, half);
				if(r >= FP_LIVE_REGS || ((G.reserved >> r) & 1))
					break;
				if((!half && (rr & 1)) || FpRegOf(dst, half) >= FP_LIVE_REGS || FpRegOf(dst, half) > top ||
				   ((G.reserved >> FpRegOf(dst, half)) & 1))
					continue;
				FpLiveness(lv, lo);
				nuse = half ? FpHalfReaders(i, d->dst, d->mask, lv, lo, use, useK, &last) :
							  FpVectorReaders(i, r, d->mask, lv, lo, use, useK, &last);
				if(nuse < 0)
					break;
				for(ok = !lookupsOnly, c = 0; c < nuse; c++)
					ok |= IsFpLookup(G.fucode[use[c]].op);
				if(!ok)
					break;
				for(c = 0; c < 4 && ok; c++)
					if((d->mask >> c) & 1)
						ok = FpMovesElement(d, c, to[c]) &&
							 FpElementFree(i, last, FpRegOf(dst, half), half ? (dst & 1) * 2 + (to[c] >> 1) : to[c], lv, lo);
				if(!ok)
					continue;
				FpMoveVector(i, dst, to, use, useK, nuse, 1);
				if(FpCodeCost() <= *bestCost) {		/* (worse in the order it has: not scheduled again) */
					FpNoColorH0 = 1;
					SchedulePassesFp();
					FpNoColorH0 = 0;
					cost = FpCodeCost();
					if(cost < *bestCost) {
						FpFreeState(best);
						FpSaveState(best);
						*bestCost = cost;
						cheaper = 1;
					} else if(cost == *bestCost && !tied && FpRegOf(dst, half) < top) {
						FpSaveState(&tie);
						tied = 1;
					}
				}
				FpLoadState(best);
			}
			if(tied) {
				if(cheaper)
					FpFreeState(&tie);
				else {
					FpFreeState(best);
					*best = tie;
					ties++;
				}
			}
		}
	}
	if(*bestCost == initCost) {
		FpFreeState(best);			/* nothing cheaper: as it was */
		FpLoadState(&init);
		FpSaveState(best);
	}
	FpFreeState(&init);
	FpLoadState(best);
	free(lv);
	free(lo);
	free(use);
}

/*
 * What each level does for fewer cycles (Cg->options.OptLevel; times and cycles compared with -O3,
 * for the whole compilation and over 506 programs):
 * -O3 (the command line's default): everything, and what -O2 does where that ends cheaper.
 * -O2: leaves out what takes long for what it finds: the search by stricter rules, all orders here but
 *      the first, three of the rounds, the variants with instructions of an input copied, the scalar
 *      lanes, half of the walks, and some of the rewrites (SeldomRewrite). Of short programs, where they
 *      take little time, two of these rounds more and all orders in the first. The rewrites get the
 *      first round as it is (FpPlainSearch). A sixth of the time, 2% more cycles.
 * -O1 (the library's default): as -O2, but a round fewer, the variants in the first alone, and one walk,
 *      which moves elements too. Half of -O2's time. The walk is what pays most. Nor does it move
 *      the values lookups read (VectorLanesFp) in long programs, where that takes a third of the time
 *      for 1% of the cycles.
 */
#define SHORT_PROGRAM 20
#define LONG_PROGRAM 200
static int FpPlainSearch;		/* the first round alone, as it is */
#define LOOSE_REGS (Cg->options.OptLevel > 2 ? 18 : 12)

static int AllocateAndScheduleFp(void)
{
	int level = Cg->options.OptLevel;
	FpState start, best, bestCR, bestEL, bestPK, bestCL, *bp = &best;
	int order, cost, bestCost = -1, bestCostCR = -1, bestCostEL = -1, bestCostPK = -1, bestCostCL = -1, *bc = &bestCost, regs, minRegs = 0, baseRegs = 0, kept = -1, last = FP_ORDERS - 1, ntried = 0, t, round;
	RsxFpInsn *tried[6 * (FP_ORDERS + 1)];
	int ntriedCode[6 * (FP_ORDERS + 1)], candRegs[FP_ORDERS], nstart = G.nfucode;

	FpSaveState(&start);
	/* rounds: as it is; output registers whole; values only H precision reads in H; that and
	   values into registers read beside them (FpCoRead), its cheapest kept apart (bestCR); that
	   with each element's own lifetime (FpElementLives), kept apart too (bestEL); that with the
	   registers read next to a value's readers too, values moved within H halves as well
	   (FpCoWindow, FpCoHalves), kept apart too (bestPK): each the scalar lanes (ScalarLanesFp) of
	   its cheapest, then the cheapest of all. (The search by stricter rules, RsxFpStrict: the first
	   round alone, as it is and with both copies (variant), which find nearly all it finds) */
	for(round = 0; round < (RsxFpStrict || FpPlainSearch ? 1 : 6) && !G.failed; round++) {
	if(level < 3 && round != 0 && round != 2 && (level < 2 || round != 5) &&
	   (nstart > SHORT_PROGRAM || (round != 1 && round != 4)))
		continue;
	FpOutputsWhole = round == 1;
	FpHalfReads = round >= 2;
	FpCoRead = round >= 3;
	FpElementLives = round >= 4;
	FpCoWindow = round == 5 ? 1 : 0;
	FpCoHalves = round == 5;
	if(FpCoRead) {
		bp = round == 5 ? &bestPK : FpElementLives ? &bestEL : &bestCR;
		bc = round == 5 ? &bestCostPK : FpElementLives ? &bestCostEL : &bestCostCR;
	}
	if(round)
		last = FP_ORDERS - 1;
	for(order = -1; order <= (level > 2 || (!round && !FpPlainSearch && nstart <= SHORT_PROGRAM) ? last : -1) &&
					!G.failed; order++) {
		if(order >= 0 && (order == kept || candRegs[order] < 0 || candRegs[order] > minRegs + 2 ||
						  (candRegs[order] > 8 && candRegs[order] > minRegs)))
			continue;		/* the one the first round kept, or one not coloured or taking too many */
		if(order >= 0 || round)
			FpLoadState(&start);
		FpOrderOnly = order;
		FpOrderKept = -1;
		FpHalfReadsMoved = 0;
		if(FpCoRead) {
			/* input copies only as wide as they are read before the colouring: their groups then
			   leave room beside them for values read with them */
			FpNarrowInputCopies = 1;
			NarrowDeadFp();
			FpNarrowInputCopies = 0;
		}
		ReallocateTemps();
		FpOrderOnly = -1;
		if(G.failed)
			break;
		if(FpHalfReads && !FpHalfReadsMoved)
			break;		/* no value H precision alone reads (in any order: the groups come before it) */
		regs = FpOrderRegs;		/* (renaming in the pass scheduler adds none) */
		if(round && regs > baseRegs && regs > 6)
			continue;		/* not into the registers that slow the program, for this */
		if(order < 0) {
			minRegs = regs;
			if(!FpOutputsWhole)
				baseRegs = regs;
			kept = FpOrderKept;
			memcpy(candRegs, FpOrderCandRegs, sizeof(candRegs));
			if(kept < 0)
				last = -1;		/* it chose no order (none fitted, or none to choose): just this */
		} else if(FpOrderKept != order || regs > minRegs + 2 || (regs > 8 && regs > minRegs))
			continue;
		/* registers as an order tried already gave: the same from here on */
		for(t = 0; t < ntried; t++)
			if(ntriedCode[t] == G.nfucode && !memcmp(tried[t], G.fucode, G.nfucode * sizeof(RsxFpInsn)))
				break;
		if(t < ntried)
			continue;
		tried[ntried] = (RsxFpInsn *) malloc((G.nfucode + 1) * sizeof(RsxFpInsn));
		memcpy(tried[ntried], G.fucode, G.nfucode * sizeof(RsxFpInsn));
		ntriedCode[ntried++] = G.nfucode;
		RemoveSelfMoves();
		ForwardMovesFp(1);		/* copies in place the registers made ("MOVH H0, |H0|") */
		/* copies of inputs only of the elements read ("MOVR R4.xy, f[TEX0]"), so that the packing
		   finds the others free */
		FpNarrowInputCopies = 1;
		NarrowDeadFp();
		FpNarrowInputCopies = 0;
		{
		FpState asIs;
		int variant;

		/* as it is, then with input elements read from a copy of the input (InputElementsFromCopyFp),
		   then with an input element read by an instruction copied for it (InputReadCopiesFp), then
		   with both, then with sums of a colour's product and another the other way round
		   (ColorProductsFp), its cheapest kept apart (bestCL) */
		FpSaveState(&asIs);
		for(variant = 0; variant < (FpPlainSearch || (level < 2 && round) ? 1 : 5) && !G.failed; variant++) {
		if(level < 3 && (variant == 2 || variant == 3))
			continue;
		if(RsxFpStrict && (variant == 1 || variant == 2))
			continue;
		if(variant == 4) {
			if(round)
				break;
			FpLoadState(&asIs);
			if(!ColorProductsFp())
				break;
		} else if(variant) {
			if((variant & 2) && round)
				break;		/* (the copies only in the first round: compile time) */
			FpLoadState(&asIs);
			if(variant & 1) {
				if(!InputElementsFromCopyFp())
					continue;
				ForwardMovesFp(0);
			}
			if((variant & 2) && !InputReadCopiesFp())
				continue;
		}
		/* (the copies' candidates not into more registers than the fewest an order took, or six:
		   the model misses what more registers cost there, nucleus_lit_spot_nm) */
		FpVariantRegCap = variant & 2 ? (minRegs > 6 ? minRegs : 6) : 0;
		PackScalarsFp();
		PackVectorsFp();
		PackHalvesFp();
		SplitHalvesFp();
		SplitElementsFp();
		SplitPairsFp();
		{
			FpState pre;
			int halves;

			/* the conditions spread over elements on the same ALU halves, then also on others */
			FpSaveState(&pre);
			for(halves = 0; halves < (FpPlainSearch || (level < 2 && round) ? 1 : 2); halves++) {
				FpState wide;

				if(halves) {
					FpLoadState(&pre);
					if(!SpreadCCFp(1))
						break;
				} else
					SpreadCCFp(0);

				FpSaveState(&wide);
				ScheduleCandidateFp(variant == 4 ? &bestCL : bp, variant == 4 ? &bestCostCL : bc);
				/* again with the elements nothing needs not written (NarrowDeadFp) */
				FpLoadState(&wide);
				FpFreeState(&wide);
				if(NarrowDeadFp())
					ScheduleCandidateFp(variant == 4 ? &bestCL : bp, variant == 4 ? &bestCostCL : bc);
		}
			FpFreeState(&pre);
		}
		}
		FpVariantRegCap = 0;
		FpFreeState(&asIs);
		}
	}
	}
	FpOutputsWhole = 0;
	FpHalfReads = 0;
	FpCoRead = FpElementLives = FpCoWindow = FpCoHalves = 0;
	if(bestCost >= 0 && !G.failed)
		ScalarLanesFp(&best, &bestCost, 0);
	if(bestCostCL >= 0 && !G.failed) {
		ScalarLanesFp(&bestCL, &bestCostCL, 0);
		RetargetValuesFp(&bestCL, &bestCostCL);
		if(bestCost < 0 || bestCostCL < bestCost) {
			if(bestCost >= 0)
				FpFreeState(&best);
			best = bestCL;
			bestCost = bestCostCL;
		} else
			FpFreeState(&bestCL);
	} else if(bestCostCL >= 0)
		FpFreeState(&bestCL);
	if(bestCostCR >= 0 && !G.failed) {
		ScalarLanesFp(&bestCR, &bestCostCR, 0);
		if(bestCost < 0 || bestCostCR < bestCost) {
			if(bestCost >= 0)
				FpFreeState(&best);
			best = bestCR;
			bestCost = bestCostCR;
		} else
			FpFreeState(&bestCR);
	} else if(bestCostCR >= 0)
		FpFreeState(&bestCR);
	if(bestCostEL >= 0 && !G.failed) {
		ScalarLanesFp(&bestEL, &bestCostEL, 0);
		if(bestCost < 0 || bestCostEL < bestCost) {
			if(bestCost >= 0)
				FpFreeState(&best);
			best = bestEL;
			bestCost = bestCostEL;
		} else
			FpFreeState(&bestEL);
	} else if(bestCostEL >= 0)
		FpFreeState(&bestEL);
	if(bestCostPK >= 0 && !G.failed) {
		ScalarLanesFp(&bestPK, &bestCostPK, 0);
		if(bestCost < 0 || bestCostPK < bestCost) {
			if(bestCost >= 0)
				FpFreeState(&best);
			best = bestPK;
			bestCost = bestCostPK;
		} else
			FpFreeState(&bestPK);
	} else if(bestCostPK >= 0)
		FpFreeState(&bestPK);
	if(bestCost >= 0 && !G.failed)
		ScalarLanesFp(&best, &bestCost, 1);
	if(bestCost >= 0 && !G.failed && (level > 1 || nstart <= LONG_PROGRAM))
		VectorLanesFp(&best, &bestCost, 1);
	if(bestCost >= 0 && !G.failed && best.ncode <= FP_VECTOR_LANES_ALL)
		VectorLanesFp(&best, &bestCost, 0);
	if(bestCost >= 0 && !G.failed)
		FpLoadState(&best);
	if(bestCost >= 0)
		FpFreeState(&best);
	FpFreeState(&start);
	for(t = 0; t < ntried; t++)
		free(tried[t]);
	return bestCost;
}

/*
 * Fragment programs: a FENCB before the last instruction when it writes an output and would
 * otherwise issue on SCT of the last pass, where it costs the hardware a pass to hand the output
 * over (RsxFpFinalFence). The reference compiler does the same.
 */
static void FenceOutputFp(void)
{
	int n = G.nfucode, line, i;
	RsxFpInsn *in;
	char *text;

	if(n < 1 || G.fline[n - 1] < 0 || !RsxFpFinalFence(G.fucode, n, (unsigned long long) G.reserved))
		return;
	line = G.fline[n - 1];
	in = NewFpInsn();				/* room for one more; the last moves up */
	*in = G.fucode[n - 1];
	G.fline[n] = line + 1;
	in = &G.fucode[n - 1];
	RsxFpInitInsn(in);
	in->op = RSX_FP_FENCB;
	in->dst = RSX_FP_NO_DST;
	G.fline[n - 1] = line;
	Line("FENCB;");					/* appended: moved to before the last instruction's line */
	text = G.lines[G.nlines - 1];
	memmove(G.lines + line + 1, G.lines + line, (G.nlines - 1 - line) * sizeof(char *));
	G.lines[line] = text;
	for(i = 0; i < n - 1; i++) {
		if(G.fline[i] >= line)
			G.fline[i]++;
	}
	CountInsn();
}

static void FinishFp(void)
{
	RsxFpInsn *in;
	int i, need = G.nfucode == 0;

	if(G.nopen)
		Internal("unbalanced flow control");
	for(i = 0; i < G.nfucode; i++) {
		if(G.fucode[i].flow && (G.fucode[i].endTarget == G.nfucode || G.fucode[i].elseTarget == G.nfucode))
			need = 1;
	}
	if(need) {
		Line("MOV     R0, R0;");
		in = NewFpInsn();
		in->op = RSX_FP_MOV;
		in->dst = 0;
		in->nsrc = 1;
		CountInsn();
	}
}

/* Vertex programs: TEXCOORD9 takes all of o[6], where the point size and clip planes 3-5 go
   otherwise. Notes whether the program has it (G.tex9); 0 if it also has one of those. */
static int CheckTex9(SourceLoc *loc)
{
	Symbol *out = Cg->theHAL->varyingOut, *m;
	int psize = 0, clip = 0, regno;

	if(!out || !out->type || !out->type->str.members)
		return 1;
	for(m = out->type->str.members->symbols; m; m = m->next) {
		if(!m->details.var.bind || m->details.var.bind->none.kind != BK_CONNECTOR)
			continue;
		regno = m->details.var.bind->conn.regno;
		if(regno == REG_V2FR_TEX9)
			G.tex9 = 1;
		else if(regno == REG_V2FR_PSIZ)
			psize = 1;
		else if(regno >= REG_V2FR_CLP0 && RSX_VP_CLP_HWREG(regno - REG_V2FR_CLP0) == REG_V2FR_PSIZ)
			clip = 1;
	}
	if(G.tex9 && psize)
		SemanticError(loc, ERROR_RSX_VP_TEX9_PSIZE);
	if(G.tex9 && clip)
		SemanticError(loc, ERROR_RSX_VP_TEX9_CLP);
	return !(G.tex9 && (psize || clip));
}

/*
 * A normalized sum of inputs, each times something else ("normalize(tangent * m.x + bitangent * m.y
 * + normal * m.z)"), reads its inputs without perspective correction (g[]), as the reference
 * compiler does: each such read is the input times one positive factor, the same for every input
 * of the fragment, so the sum is too, which the normalization cancels (see GenDivSq). An
 * instruction reading g[] computes on SCT without its interpolation.
 *
 * The normalization is "DP3 s.x, t, t; DIVSQ d, t, s.x" or "NRM d, t"; t is linear in inputs:
 * a texture coordinate input (or its copy), a sum (ADD) of linear values, a product (MUL) of one
 * with something that reads no linear value, or "MAD a, b, c" with one of a and b linear, the
 * other not, and c linear. Each value in it is read only where it is used in it.
 */
#define SUM_MAX 32

static int TexCoordInput(int index)
{
	return index >= 4 && index <= 13;		/* TEX0 to TEX9 */
}

/* The instruction before i that writes R register r last, or -1 (a flow instruction between). */
static int SumWriter(int i, int r)
{
	int j;

	for(j = i - 1; j >= 0; j--) {
		const RsxFpInsn *J = &G.fucode[j];

		if(J->flow || FpJoins(j + 1))
			return -1;
		if(J->dst != RSX_FP_NO_DST && FpRegOf(J->dst, J->dstHalf) == r)
			return j;
	}
	return -1;
}

/* Is the value instruction w writes read by instruction u alone (and only through its sources
   in readers, a bit per source; also by instruction v before u, through its sources in vReaders,
   without writing it), and dead after u but where u writes it? */
static int SumOnlyReader(int w, int u, int readers, int v, int vReaders, const unsigned long long *lo)
{
	const RsxFpInsn *W = &G.fucode[w], *U = &G.fucode[u];
	int r = W->dst, j, k, c;

	if(FpJoins(u))
		return 0;
	for(j = w + 1; j < u; j++) {
		const RsxFpInsn *J = &G.fucode[j];

		if(J->flow || FpJoins(j) || (J->dst != RSX_FP_NO_DST && FpRegOf(J->dst, J->dstHalf) == r))
			return 0;
		for(k = 0; k < J->nsrc; k++)
			if(J->src[k].type == RSX_FP_SRC_TEMP && FpRegOf(J->src[k].index, J->src[k].half) == r &&
			   !(j == v && ((vReaders >> k) & 1)))
				return 0;
	}
	for(k = 0; k < U->nsrc; k++)
		if(!((readers >> k) & 1) && U->src[k].type == RSX_FP_SRC_TEMP &&
		   FpRegOf(U->src[k].index, U->src[k].half) == r)
			return 0;
	for(c = 0; c < 4; c++)
		if(((W->mask >> c) & 1) && !(U->dst == r && !U->dstHalf && ((U->mask >> c) & 1)) &&
		   FP_LIVE_BIT(lo + (size_t) u * FP_LIVE_WORDS, r * 4 + c))
			return 0;
	return 1;
}

static int SumLinear(int u, int k, const unsigned long long *lo, int *flip, int *nflip, int depth);

/* Is source k of instruction u linear in inputs (see above)? Its input reads go to flip. */
static int SumLinearSrc(int u, int k, const unsigned long long *lo, int *flip, int *nflip, int depth)
{
	const RsxFpInsn *U = &G.fucode[u];
	const RsxFpSrc *s = &U->src[k];
	int w, m, c;

	if(s->abs || depth > 16 || *nflip >= SUM_MAX)
		return 0;
	if(s->type == RSX_FP_SRC_INPUT) {
		if(!TexCoordInput(U->input))
			return 0;
		flip[(*nflip)++] = u;
		return 1;
	}
	if(s->type != RSX_FP_SRC_TEMP || s->half)
		return 0;
	if((w = SumWriter(u, s->index)) < 0)
		return 0;
	/* the writer computes every element read */
	m = 0;
	for(c = 0; c < 4; c++)
		if((RsxFpReadPositions(U->op, k, U->mask) >> c) & 1)
			m |= 1 << s->swz[c];
	{
		const RsxFpInsn *W = &G.fucode[w];

		if(W->dstHalf || (m & ~W->mask) || W->cond != RSX_FP_COND_TR || W->ccUpdate || W->sat || W->scale ||
		   W->bx2 || !SumOnlyReader(w, u, 1 << k, -1, 0, lo))
			return 0;
	}
	return SumLinear(w, -1, lo, flip, nflip, depth + 1);
}

/* Is the value instruction w writes linear in inputs? */
static int SumLinear(int w, int unused, const unsigned long long *lo, int *flip, int *nflip, int depth)
{
	const RsxFpInsn *W = &G.fucode[w];
	int a, b;

	(void) unused;
	switch(W->op) {
	case RSX_FP_MOV:
		return SumLinearSrc(w, 0, lo, flip, nflip, depth);
	case RSX_FP_ADD:
		return SumLinearSrc(w, 0, lo, flip, nflip, depth) && SumLinearSrc(w, 1, lo, flip, nflip, depth);
	case RSX_FP_MUL: case RSX_FP_MAD: {
		int save = *nflip, other, lin;

		for(a = 0; a < 2; a++) {
			b = 1 - a;
			*nflip = save;
			lin = SumLinearSrc(w, a, lo, flip, nflip, depth);
			if(!lin)
				continue;
			/* the other factor: no input (one read is the instruction's g[] too), nothing linear */
			other = W->src[b].type != RSX_FP_SRC_INPUT;
			if(other && W->op == RSX_FP_MAD)
				other = SumLinearSrc(w, 2, lo, flip, nflip, depth);
			if(other)
				return 1;
		}
		*nflip = save;
		return 0;
	}
	default:
		return 0;
	}
}

static void NormalizedSumsFp(void)
{
	int n = G.nfucode, q, k, c, flip[SUM_MAX], nflip;
	unsigned long long *lv, *lo;

	if(!n)
		return;
	lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	FpUsefulLiveness(lv, lo, NULL);
	for(q = 0; q < n; q++) {
		const RsxFpInsn *Q = &G.fucode[q];
		const RsxFpSrc *ts = &Q->src[0];
		int p, w, r;

		if(Q->flow || Q->cond != RSX_FP_COND_TR || Q->ccUpdate || (Q->op != RSX_FP_DIVSQ && Q->op != RSX_FP_NRM) ||
		   ts->type != RSX_FP_SRC_TEMP || ts->abs || ts->half)
			continue;
		r = ts->index;
		if((w = SumWriter(q, r)) < 0)
			continue;
		if(Q->op == RSX_FP_DIVSQ) {
			/* the dot product of t with itself it divides by, between t's writer and it */
			const RsxFpSrc *ds = &Q->src[1];
			const RsxFpInsn *P;

			if(ds->type != RSX_FP_SRC_TEMP || ds->neg || ds->abs || ds->half || (p = SumWriter(q, ds->index)) <= w)
				continue;
			P = &G.fucode[p];
			if(P->op != RSX_FP_DP3 || P->cond != RSX_FP_COND_TR || P->ccUpdate || P->sat || P->scale ||
			   P->dstHalf || P->mask != 1 << ds->swz[0])
				continue;
			for(k = 0; k < 2; k++)
				if(P->src[k].type != RSX_FP_SRC_TEMP || P->src[k].index != r || P->src[k].half ||
				   P->src[k].abs || P->src[k].neg != ts->neg || memcmp(P->src[k].swz, ts->swz, 3))
					break;
			if(k < 2)
				continue;
			/* t read by the dot product and the division alone */
			if(!SumOnlyReader(w, q, 1, p, 3, lo))
				continue;
		} else if(!SumOnlyReader(w, q, 1, -1, 0, lo))
			continue;
		{
			const RsxFpInsn *W = &G.fucode[w];

			if(W->dstHalf || W->cond != RSX_FP_COND_TR || W->ccUpdate || W->sat || W->scale || W->bx2)
				continue;
		}
		nflip = 0;
		if(!SumLinear(w, -1, lo, flip, &nflip, 0))
			continue;
		/* only inputs nothing else reads with perspective correction: one read elsewhere keeps
		   its copy, which the sum's g[] read could not share (measured: a pass more) */
		{
			int j, bad = 0;

			for(j = 0; j < n && !bad; j++) {
				const RsxFpInsn *J = &G.fucode[j];

				if(J->noPersp || J->flow)
					continue;
				for(k = 0; k < J->nsrc && !bad; k++)
					if(J->src[k].type == RSX_FP_SRC_INPUT) {
						for(c = 0; c < nflip && !(flip[c] == j || G.fucode[flip[c]].input == J->input); c++)
							;
						bad = c < nflip && flip[c] != j;
					}
			}
			if(bad)
				continue;
		}
		for(k = 0; k < nflip; k++) {
			RsxFpInsn *J = &G.fucode[flip[k]];

			if(J->noPersp)
				continue;
			J->noPersp = 1;
			for(c = 0; c < J->nsrc; c++)
				if(J->src[c].type == RSX_FP_SRC_INPUT && G.fline[flip[k]] >= 0)
					FpSetLineAnySrc(flip[k], c);
		}
	}
	free(lv);
	free(lo);
}

/*
 * Fragment programs: vectors sharing elements computed by one instruction. The coordinates of a
 * filter's lookups ("uv + half2(-1, -1)", "uv + half2(0, -1)", ...) are a few sums, each in
 * several of them: "ADDH H3.xy, H2, {-1, -1}; ADDH H4.xy, H2, {0, -1}" becomes "ADDH H3.xyz, H2.xyxy,
 * {-1, -1, 0}" with the second's lookup reading H3.zyyy (the reference compiler's "ADDH H5.xzw"
 * holds two coordinates too). An ADD, MUL or MAD of two or three elements takes in later ones of
 * its straight run that are the same operation on the same registers and share an element with
 * it, while the elements it computes are at most maxEls, where nothing between writes what they
 * read (copies of one input count as one register) and each one's readers read it alone. The value goes to a register of its own, which
 * the allocation places anew. It then lives up to the last of the readers, so FpPipelineFp
 * schedules the code both ways. Returns whether any joined.
 */
/* The value element c of instruction in reads from source k, a literal. */
static float FpConstElement(const RsxFpInsn *in, int k, int c)
{
	float v = in->constVal[in->src[k].swz[c]];

	if(in->src[k].abs && v < 0)
		v = -v;
	return in->src[k].neg ? -v : v;
}

/* Element cy of instruction y: the same computation as element cx of x, an instruction
   FpSharedShape finds the same but for the elements? */
static int FpSameElement(const RsxFpInsn *x, int cx, const RsxFpInsn *y, int cy)
{
	int k;

	for(k = 0; k < x->nsrc; k++) {
		if(x->src[k].type == RSX_FP_SRC_CONST && x->poolReg) {
			float a = FpConstElement(x, k, cx), b = FpConstElement(y, k, cy);

			if(memcmp(&a, &b, sizeof(a)))
				return 0;
		} else if(x->src[k].swz[cx] != y->src[k].swz[cy])
			return 0;
	}
	return 1;
}

/* The copy of a whole input ("MOV R4, f[TEX0]") source k of instruction i reads, made in its
   straight run; -1: it reads something else. */
static int FpInputCopyRead(int i, int k)
{
	const RsxFpSrc *s = &G.fucode[i].src[k];
	int t, c, r, m;

	if(s->type != RSX_FP_SRC_TEMP)
		return -1;
	r = FpRegOf(s->index, s->half);
	for(t = i - 1; t >= 0 && !FpJoins(t + 1); t--) {
		const RsxFpInsn *q = &G.fucode[t];

		if(q->flow)
			return -1;
		if(!(m = FpWriteMask(t, r)))
			continue;
		if(q->op != RSX_FP_MOV || q->src[0].type != RSX_FP_SRC_INPUT || q->src[0].neg || q->src[0].abs || q->sat ||
		   q->scale || q->bx2 || q->ccUpdate || q->cond != RSX_FP_COND_TR || q->mask != 15 || q->dst != s->index ||
		   q->dstHalf != s->half)
			return -1;
		for(c = 0; c < 4; c++)
			if(q->src[0].swz[c] != c)
				return -1;
		return t;
	}
	return -1;
}

/* Do source k of instructions i and j read copies of the same input, of the same precision? */
static int FpSameInputCopy(int i, int j, int k)
{
	int a = FpInputCopyRead(i, k), b = a < 0 ? -1 : FpInputCopyRead(j, k);

	return b >= 0 && G.fucode[a].input == G.fucode[b].input && G.fucode[a].noPersp == G.fucode[b].noPersp &&
		   G.fucode[a].prec == G.fucode[b].prec && G.fucode[a].dstHalf == G.fucode[b].dstHalf;
}

/* Are instructions i and j the same operation on the same registers, whatever the elements? */
static int FpSharedShape(int i, int j)
{
	const RsxFpInsn *x = &G.fucode[i], *y = &G.fucode[j];
	int k, nconst = 0;

	if(y->flow || y->op != x->op || y->dst == RSX_FP_NO_DST || y->dstHalf != x->dstHalf || y->prec != x->prec || y->fixedSrc != x->fixedSrc ||
	   y->sat != x->sat || y->scale != x->scale || y->bx2 != x->bx2 || y->cond != RSX_FP_COND_TR || y->ccUpdate ||
	   y->nsrc != x->nsrc || y->halfOut != x->halfOut || !FpPerElement(y, y->mask))
		return 0;
	for(k = 0; k < x->nsrc; k++) {
		const RsxFpSrc *a = &x->src[k], *b = &y->src[k];

		if(a->type != b->type || a->cut != b->cut)
			return 0;
		if(a->type == RSX_FP_SRC_CONST) {
			if(nconst++ || (x->poolReg != 0) != (y->poolReg != 0) ||
			   (!x->poolReg && (x->constParam < 0 || x->constParam != y->constParam || a->neg != b->neg || a->abs != b->abs)))
				return 0;
		} else if(a->neg != b->neg || a->abs != b->abs || a->half != b->half ||
				  (a->type == RSX_FP_SRC_TEMP && a->index != b->index && !FpSameInputCopy(i, j, k)) ||
				  (a->type == RSX_FP_SRC_INPUT && (x->input != y->input || x->noPersp != y->noPersp)))
			return 0;
	}
	return 1;
}

static int ShareElementsFp(int maxEls)
{
	int i, j, k, c, e, any = 0, max = G.nfucode;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) max + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) max + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (max + 1) * 6 * sizeof(int)), *useK = use + (max + 1) * 3;
	char *gone = (char *) calloc(max + 1, 1);

	FpLiveness(lv, lo);
	for(i = 0; i < G.nfucode; i++) {
		RsxFpInsn *x = &G.fucode[i];
		int own = 0;				/* x's value has the register of its own */

		if((x->op != RSX_FP_ADD && x->op != RSX_FP_MUL && x->op != RSX_FP_MAD) || !FpSharedShape(i, i) ||
		   G.fline[i] < 0 || FpRegOf(x->dst, x->dstHalf) >= FP_LIVE_REGS || ((G.reserved >> FpRegOf(x->dst, x->dstHalf)) & 1))
			continue;
		for(j = i + 1; j < G.nfucode; j++) {
			RsxFpInsn *y = &G.fucode[j];
			int to[4] = { 0, 1, 2, 3 }, from[4], nx = 0, ny = 0, shared = 0, ok = 1, nuse, last, t, r;

			if(y->flow || FpJoins(j))
				break;
			if(!FpSharedShape(i, j) || G.fline[j] < 0 || (r = FpRegOf(y->dst, y->dstHalf)) >= FP_LIVE_REGS ||
			   ((G.reserved >> r) & 1))
				continue;
			for(k = 0; k < y->nsrc && ok; k++) {
				if(y->src[k].type != RSX_FP_SRC_TEMP || FpSameInputCopy(i, j, k))
					continue;
				r = FpRegOf(y->src[k].index, y->src[k].half);
				for(t = i; t < j && ok; t++)
					ok = !(FpWriteMask(t, r) & FpReadMask(j, r));
			}
			if(!ok)
				continue;
			for(c = 0; c < 4; c++)
				if((x->mask >> c) & 1)
					from[nx++] = c;
			for(c = 0; c < 4; c++) {
				if(!((y->mask >> c) & 1))
					continue;
				ny++;
				for(e = 0; e < nx && !FpSameElement(x, from[e], y, c); e++)
					;
				if(e < nx) {
					to[c] = e;
					shared++;
				} else
					to[c] = -1;
			}
			if(!shared || nx < 2 || ny < 2 || nx + ny - shared > maxEls)
				continue;
			nuse = y->dstHalf ? FpHalfReaders(j, y->dst, y->mask, lv, lo, use, useK, &last) :
								FpVectorReaders(j, y->dst, y->mask, lv, lo, use, useK, &last);
			if(nuse < 0)
				continue;
			if(!own) {
				int first[4] = { 0, 1, 2, 3 };

				nuse = x->dstHalf ? FpHalfReaders(i, x->dst, x->mask, lv, lo, use, useK, &last) :
									FpVectorReaders(i, x->dst, x->mask, lv, lo, use, useK, &last);
				if(nuse < 0 || (t = FpUnusedTemp()) < 0 || (x->dstHalf && t * 2 >= RSX_FP_MAX_HALF_TEMPS))
					break;
				for(e = 0; e < nx; e++)
					first[from[e]] = e;
				FpMoveVector(i, x->dstHalf ? t * 2 : t, first, use, useK, nuse, 1);
				own = 1;
				FpLiveness(lv, lo);
				nuse = y->dstHalf ? FpHalfReaders(j, y->dst, y->mask, lv, lo, use, useK, &last) :
									FpVectorReaders(j, y->dst, y->mask, lv, lo, use, useK, &last);
				if(nuse < 0)
					break;
			}
			/* (x's elements are now its first nx) */
			for(c = 0; c < 4; c++) {
				if(!((y->mask >> c) & 1) || to[c] >= 0)
					continue;
				for(e = 0; e < nx; e++)		/* (one it has just taken in: "uv.xx + 1") */
					if(FpSameElement(x, e, y, c))
						break;
				to[c] = e;
				if(e < nx)
					continue;
				for(k = 0; k < x->nsrc; k++) {
					if(x->src[k].type == RSX_FP_SRC_CONST && x->poolReg) {
						float val[4];
						Operand o;

						for(t = 0; t < nx; t++)
							val[t] = FpConstElement(x, k, t);
						val[nx] = FpConstElement(y, k, c);
						o = OpConst(val, nx + 1);
						for(t = 0; t <= nx; t++)
							x->src[k].swz[t] = (unsigned char) o.swz[t];
						x->src[k].neg = x->src[k].abs = 0;
						x->poolReg = o.index - G.firstConst + 1;
						memcpy(x->constVal, G.pool[o.index - G.firstConst].v, sizeof(x->constVal));
					} else
						x->src[k].swz[nx] = y->src[k].swz[c];
				}
				x->mask |= 1 << nx++;
			}
			for(k = 0; k < x->nsrc; k++) {
				for(c = nx; c < 4; c++)
					x->src[k].swz[c] = x->src[k].swz[nx - 1];
				FpSetLineAnySrc(i, k);
			}
			FpSetLineDst(i);
			for(c = 0; c < 4; c++)
				if(to[c] < 0)
					to[c] = 0;
			FpMoveVector(j, x->dst, to, use, useK, nuse, 1);
			memset(gone, 0, G.nfucode + 1);
			gone[j] = 1;
			RemoveFpInsns(gone);
			FpLiveness(lv, lo);
			any = 1;
			j--;
		}
	}
	free(lv);
	free(lo);
	free(use);
	free(gone);
	return any;
}

/*
 * Fragment programs: a product with 2, 4, 8 or one half, quarter or eighth in a sum, "MAD R1, R0,
 * 0.5, R2", as the scale of the result that computes the other factor: "MAD_D2 R0, ..." and "ADD
 * R1, R0, R2", as the reference compiler ends the sums it scales. The scale costs nothing and the
 * sum reads no constant. The factor is a value only the sum reads, all of it; one an H register
 * holds or H precision computes is only scaled down, and for a sum of H precision (a larger one may not
 * fit, a smaller one lose bits). Returns whether any changed: FpPipelineFp schedules both.
 */
static int ScaleFactorsFp(void)
{
	static const char *suffix[] = { "", "_M2", "_M4", "_M8", "", "_D2", "_D4", "_D8" };
	int n = G.nfucode, i, j, k, c, any = 0, last;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *x = &G.fucode[i], *y;
		int r, nuse, code = -1, half;
		char buf[256], *line, *a, *b;

		if(x->flow || (x->op != RSX_FP_ADD && x->op != RSX_FP_MUL && x->op != RSX_FP_MAD) || x->scale || x->sat ||
		   x->bx2 || x->ccUpdate || x->cond != RSX_FP_COND_TR || x->dst == RSX_FP_NO_DST || x->prec > 1 ||
		   G.fline[i] < 0 || (r = FpRegOf(x->dst, x->dstHalf)) >= FP_LIVE_REGS || ((G.reserved >> r) & 1))
			continue;
		nuse = x->dstHalf ? FpHalfReaders(i, x->dst, x->mask, lv, lo, use, useK, &last) :
							FpVectorReaders(i, r, x->mask, lv, lo, use, useK, &last);
		if(nuse != 1)
			continue;
		j = use[0];
		k = useK[0];
		y = &G.fucode[j];
		if(y->op != RSX_FP_MAD || k > 1 || y->src[1 - k].type != RSX_FP_SRC_CONST || !y->poolReg || G.fline[j] < 0 ||
		   y->prec > 1)
			continue;
		for(c = 0; c < 4; c++) {
			int e = (y->mask >> c) & 1 ? ScaleCode(FpConstElement(y, 1 - k, c)) : code;

			if((y->mask >> c) & 1) {
				if(e <= 0 || (code >= 0 && e != code))
					break;
				code = e;
			}
		}
		half = x->dstHalf || x->prec == 1;
		if(c < 4 || code <= 0 || (half && (code < 5 || y->prec != 1)))
			continue;
		/* the listing: the scale after the first's name, the second an ADD without the constant */
		line = G.lines[G.fline[i]];
		if(!(a = strchr(line, ' ')))
			continue;
		for(b = a; *b == ' '; b++)
			;
		snprintf(buf, sizeof(buf), "%.*s%s", (int) (a - line), line, suffix[code]);
		snprintf(buf + strlen(buf), sizeof(buf) - strlen(buf), "%*s%s", strlen(buf) < 8 ? (int) (8 - strlen(buf)) : 1, "", b);
		line = G.lines[G.fline[j]];
		if(strncmp(line, "MAD", 3) || !(a = strstr(line, ", ")) || (!k && !(a = strstr(a + 2, ", "))) ||
		   !(b = strstr(a + 2, ", ")))
			continue;
		free(G.lines[G.fline[i]]);
		G.lines[G.fline[i]] = strdup(buf);
		snprintf(buf, sizeof(buf), "ADD%.*s%s", (int) (a - line - 3), line + 3, b);
		free(line);
		G.lines[G.fline[j]] = strdup(buf);
		x->scale = code;
		y->op = RSX_FP_ADD;
		y->src[0] = y->src[k];
		y->src[1] = y->src[2];
		y->nsrc = 2;
		memset(&y->src[2], 0, sizeof(y->src[2]));
		if(y->src[1].type != RSX_FP_SRC_CONST) {
			y->poolReg = 0;
			y->constParam = -1;
			memset(y->constVal, 0, sizeof(y->constVal));
		}
		any = 1;
		FpLiveness(lv, lo);
	}
	free(lv);
	free(lo);
	free(use);
	return any;
}

/*
 * Fragment programs: a value times 2, 4, 8 or a half, quarter or eighth, "FRC R1, |R0|; MUL R1, R1, 2",
 * as the scale of the result that computes it: "FRC_M2 R1, |R0|", as the reference compiler has fmod().
 * What else reads the value takes only its sign ("MOVC RC, R0", which fmod(x, 2) tests besides x / 2).
 */
static void ScaledResultsFp(void)
{
	static const char *suffix[] = { "", "_M2", "_M4", "_M8", "", "_D2", "_D4", "_D8" };
	int n = G.nfucode, i, j, k, m, c, t, last, any = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *x = &G.fucode[i], *y = NULL;
		char buf[256], *line, *a, *b;
		int r, code = 0, nuse;

		if(x->flow || (x->op != RSX_FP_FRC && x->op != RSX_FP_ADD && x->op != RSX_FP_MUL && x->op != RSX_FP_MAD &&
					   x->op != RSX_FP_DP2 && x->op != RSX_FP_DP3 && x->op != RSX_FP_DP4) || x->scale || x->sat || x->bx2 ||
		   x->ccUpdate || x->cond != RSX_FP_COND_TR || x->dst == RSX_FP_NO_DST || x->dstHalf || x->prec || G.fline[i] < 0 ||
		   (r = x->dst) >= FP_LIVE_REGS || ((G.reserved >> r) & 1))
			continue;
		if((nuse = FpVectorReaders(i, r, x->mask, lv, lo, use, useK, &last)) < 1)
			continue;
		for(t = 0, j = -1, k = 0; t < nuse; t++) {
			const RsxFpInsn *u = &G.fucode[use[t]];

			if(u->op == RSX_FP_MOV && u->ccUpdate && u->dst == RSX_FP_NO_DST && u->cond == RSX_FP_COND_TR && !u->sat && !u->prec)
				continue;
			if(j >= 0 || u->op != RSX_FP_MUL || useK[t] > 1)
				break;
			j = use[t];
			k = useK[t];
		}
		if(t < nuse || j < 0)
			continue;
		y = &G.fucode[j];
		if(y->prec || y->scale || y->sat || y->bx2 || y->fixedSrc || !y->poolReg || G.fline[j] < 0 || y->src[k].cut ||
		   y->src[1 - k].type != RSX_FP_SRC_CONST || y->src[1 - k].neg || y->src[1 - k].abs)
			continue;
		for(c = 0; c < 4; c++) {
			int e = (y->mask >> c) & 1 ? ScaleCode(FpConstElement(y, 1 - k, c)) : code;

			if(!((y->mask >> c) & 1))
				continue;
			if(!e || (code && e != code))
				break;
			code = e;
		}
		if(c < 4)
			continue;
		/* the listing: the scale after the first's name, the second a MOV without the constant */
		line = G.lines[G.fline[j]];
		if(strncmp(line, "MUL", 3) || !(a = strstr(line, ", ")) || !(b = strstr(a + 2, ", ")))
			continue;
		if(k)
			snprintf(buf, sizeof(buf), "MOV%.*s%s", (int) (a - line - 3), line + 3, b);
		else
			snprintf(buf, sizeof(buf), "MOV%.*s;", (int) (b - line - 3), line + 3);
		line = G.lines[G.fline[i]];
		if(!(a = strchr(line, ' ')))
			continue;
		free(G.lines[G.fline[j]]);
		G.lines[G.fline[j]] = strdup(buf);
		for(b = a; *b == ' '; b++)
			;
		m = snprintf(buf, sizeof(buf), "%.*s%s", (int) (a - line), line, suffix[code]);
		snprintf(buf + m, sizeof(buf) - m, "%*s%s", m < 8 ? 8 - m : 1, "", b);
		free(line);
		G.lines[G.fline[i]] = strdup(buf);
		x->scale = code;
		y->op = RSX_FP_MOV;
		y->src[0] = y->src[k];
		y->nsrc = 1;
		memset(&y->src[1], 0, sizeof(y->src[1]));
		y->poolReg = 0;
		y->constParam = -1;
		memset(y->constVal, 0, sizeof(y->constVal));
		any = 1;
		FpLiveness(lv, lo);
	}
	if(any) {
		ForwardMovesFp(0);
		DropDeadResultsFp();
	}
	free(lv);
	free(lo);
	free(use);
}

/*
 * Fragment programs: a product taken times two (four, eight, a half ...) off a literal, "MUL R2, R0, R1;
 * MAD R3, -R2, 2, 0.5", as one instruction with that as its result's scale: "MAD_M2 R3, -R0, R1, 0.25", as
 * the reference compiler has "(0.5 - c * uv) - c * uv". The product is a value only the MAD reads, in full
 * precision.
 */
static void ScaledProductsFp(void)
{
	static const char *suffix[] = { "", "_M2", "_M4", "_M8", "", "_D2", "_D4", "_D8" };
	int n = G.nfucode, i, j, k, m, c, p, t, last, any = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;
	char *gone = (char *) calloc(n + 1, 1);

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *x = &G.fucode[i], *y;
		RsxFpSrc s[2];
		char buf[256], *line;
		float v[4] = { 0, 0, 0, 0 }, factor = 0;
		int r, code, mask = 0;

		if(x->flow || x->op != RSX_FP_MUL || x->scale || x->sat || x->bx2 || x->ccUpdate || x->cond != RSX_FP_COND_TR ||
		   x->dst == RSX_FP_NO_DST || x->dstHalf || x->prec || G.fline[i] < 0 || (r = x->dst) >= FP_LIVE_REGS ||
		   ((G.reserved >> r) & 1) || x->src[0].type == RSX_FP_SRC_CONST || x->src[1].type == RSX_FP_SRC_CONST)
			continue;
		if(FpVectorReaders(i, r, x->mask, lv, lo, use, useK, &last) != 1)
			continue;
		j = use[0];
		k = useK[0];
		y = &G.fucode[j];
		if(y->op != RSX_FP_MAD || k > 1 || y->prec || y->scale || y->bx2 || !y->poolReg || G.fline[j] < 0 || y->src[k].abs ||
		   y->src[1 - k].type != RSX_FP_SRC_CONST || y->src[2].type != RSX_FP_SRC_CONST)
			continue;
		/* one factor, and the addends over it where they are now */
		for(c = 0; c < 4; c++) {
			float f;

			if(!((y->mask >> c) & 1))
				continue;
			f = FpConstElement(y, 1 - k, c);
			if(factor && f != factor)
				break;
			factor = f;
		}
		if(c < 4 || !(code = ScaleCode(fabsf(factor))))
			continue;
		for(c = 0; c < 4; c++)
			if((y->mask >> c) & 1) {
				int e = y->src[2].swz[c];

				v[e] = y->constVal[e] / fabsf(factor);
				mask |= 1 << e;
			}
		/* the factors as they were at the product */
		for(m = 0; m < 2; m++) {
			s[m] = x->src[m];
			for(p = 0; p < 4; p++)
				s[m].swz[p] = x->src[m].swz[y->src[k].swz[p]];
			if(s[m].type != RSX_FP_SRC_TEMP)
				continue;
			for(p = 0, c = 0; p < 4; p++)
				if((y->mask >> p) & 1)
					c |= 1 << (s[m].half ? (s[m].index & 1) * 2 + (s[m].swz[p] >> 1) : s[m].swz[p]);
			for(t = i + 1; t < j && !(FpWriteMask(t, FpRegOf(s[m].index, s[m].half)) & c); t++)
				;
			if(t < j)
				break;
		}
		if(m < 2)
			continue;
		if((factor < 0) != (y->src[k].neg != 0))
			s[0].neg = !s[0].neg;
		y->src[0] = s[0];
		y->src[1] = s[1];
		y->input = x->input;
		y->noPersp = x->noPersp;
		y->scale = code;
		y->poolReg = FpPoolRegister(v, mask, NULL, 0) + 1;
		memcpy(y->constVal, G.pool[y->poolReg - 1].v, sizeof(y->constVal));
		line = G.lines[G.fline[j]];
		for(t = 0; line[t] && line[t] != ' '; t++)
			;
		for(m = t; line[m] == ' '; m++)
			;
		snprintf(buf, sizeof(buf), "%.*s%s%*s%s", t, line, suffix[code], t + 3 < 8 ? 5 - t : 1, "", line + m);
		free(line);
		G.lines[G.fline[j]] = strdup(buf);
		for(m = 0; m < 3; m++)
			FpSetLineAnySrc(j, m);
		gone[i] = 1;
		any = 1;
		FpLiveness(lv, lo);
	}
	if(any)
		RemoveFpInsns(gone);
	free(lv);
	free(lo);
	free(use);
	free(gone);
}

/*
 * Fragment programs: the other of two constants copied. An instruction reads one constant: of the
 * two of "deferredParams.z + 1" code generation copies the literal ("MOV R0.y, 1", "ADD R0.x, c0.z,
 * R0.y"). The other way round, "MOV R0.y, c0.z" and "ADD R0.x, R0.y, 1", the sum can be in the pass
 * of others reading that literal, and the uniform in one that reads no other constant, as the
 * reference compiler has it. The copy is read once, by an instruction with one constant; it holds no
 * more elements than before. Returns whether any changed: FpPipelineFp schedules both.
 */
static int SwapConstCopiesFp(void)
{
	int n = G.nfucode, i, k, q, p, c, e, any = 0, last;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *x = &G.fucode[i], *y, was;
		int at[4] = { -1, -1, -1, -1 }, pos, m, prev;		/* the copy's element holding each of the constant's */
		unsigned char sw[4];

		if(x->flow || x->op != RSX_FP_MOV || x->src[0].type != RSX_FP_SRC_CONST || x->src[0].neg || x->src[0].abs ||
		   x->sat || x->scale || x->bx2 || x->ccUpdate || x->cond != RSX_FP_COND_TR || x->dst == RSX_FP_NO_DST ||
		   x->dstHalf || x->prec || x->dst >= FP_LIVE_REGS || ((G.reserved >> x->dst) & 1) || G.fline[i] < 0)
			continue;
		if(FpVectorReaders(i, x->dst, x->mask, lv, lo, use, useK, &last) != 1)
			continue;
		y = &G.fucode[use[0]];
		k = useK[0];
		if(y->flow || y->src[k].half || G.fline[use[0]] < 0)
			continue;
		for(q = -1, p = 0; p < y->nsrc; p++)
			if(y->src[p].type == RSX_FP_SRC_CONST)
				q = q < 0 ? p : y->nsrc;
		if(q < 0 || q == y->nsrc || (x->poolReg != 0) == (y->poolReg != 0))
			continue;
		/* the elements y reads of its constant, in those of the copy */
		pos = RsxFpReadPositions(y->op, q, y->op == RSX_FP_KIL ? 15 : y->mask);
		for(m = 0, p = 0; p < 4; p++)
			if(((pos >> p) & 1) && ((x->mask >> (c = y->src[q].swz[p])) & 1)) {
				at[c] = c;			/* where it is in the constant, if the copy has that element */
				m |= 1 << c;
			}
		for(e = 0, p = 0; p < 4; p++) {
			if(!((pos >> p) & 1) || at[y->src[q].swz[p]] >= 0)
				continue;
			while(e < 4 && !(((x->mask & ~m) >> e) & 1))
				e++;
			if(e == 4)
				break;
			at[y->src[q].swz[p]] = e;
			m |= 1 << e++;
		}
		if(p < 4 || !m)
			continue;
		was = *x;
		/* y: the copy where its constant was, the copy's constant where the copy was */
		for(p = 0; p < 4; p++)
			y->src[k].swz[p] = was.src[0].swz[y->src[k].swz[p]];
		y->src[k].type = RSX_FP_SRC_CONST;
		y->src[k].index = was.src[0].index;
		memcpy(sw, y->src[q].swz, 4);
		for(prev = -1, p = 0; p < 4; p++)
			if((pos >> p) & 1) {
				y->src[q].swz[p] = (unsigned char) at[sw[p]];
				if(prev < 0)
					for(c = 0; c < p; c++)
						y->src[q].swz[c] = (unsigned char) at[sw[p]];
				prev = at[sw[p]];
			} else if(prev >= 0)
				y->src[q].swz[p] = (unsigned char) prev;
		x->src[0].index = y->src[q].index;
		y->src[q].type = RSX_FP_SRC_TEMP;
		y->src[q].index = x->dst;
		y->src[q].half = 0;
		/* the copy */
		x->mask = m;
		for(c = 0; c < 4; c++)
			if(at[c] >= 0)
				x->src[0].swz[at[c]] = (unsigned char) c;
		for(prev = -1, c = 0; c < 4; c++)
			if((m >> c) & 1) {
				if(prev < 0)
					for(e = 0; e < c; e++)
						x->src[0].swz[e] = x->src[0].swz[c];
				prev = x->src[0].swz[c];
			} else if(prev >= 0)
				x->src[0].swz[c] = (unsigned char) prev;
		memcpy(x->constVal, y->constVal, sizeof(x->constVal));
		x->constParam = y->constParam;
		x->poolReg = y->poolReg;
		memcpy(y->constVal, was.constVal, sizeof(y->constVal));
		y->constParam = was.constParam;
		y->poolReg = was.poolReg;
		FpSetLineDst(i);
		FpSetLineAnySrc(i, 0);
		FpSetLineAnySrc(use[0], k);
		FpSetLineAnySrc(use[0], q);
		any = 1;
		FpLiveness(lv, lo);
	}
	free(lv);
	free(lo);
	free(use);
	return any;
}

/*
 * Fragment programs: the dot product of a normalized vector nothing else reads, "DIVSQ R1.xyz, R1,
 * R0.x" and "DP3 R2.x, R1, R3", as the dot product of the vector, divided: "DP3 R4.x, R1, R3" and
 * "DIVSQ R2.x, R4.x, R0.x", as the reference compiler has it. The dot product no longer waits for
 * the division, which computes one element and not three. Full precision only: half may not hold the
 * dot product of a vector of any length. Returns whether any changed: FpPipelineFp schedules both.
 */
static int NormalizedDotsFp(void)
{
	int n = G.nfucode, i, j, k, t, c, any = 0, last, tmp;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *x = &G.fucode[i], *y, dot, div;
		const RsxFpSrc *v = &x->src[0], *s;
		char buf[256], *line, *dotLine, *divLine, *a;
		int r, len;

		if(x->flow || x->op != RSX_FP_DIVSQ || (x->mask & 7) != 7 || x->sat || x->scale || x->bx2 || x->ccUpdate ||
		   x->cond != RSX_FP_COND_TR || x->dst == RSX_FP_NO_DST || x->dstHalf || x->halfOut || x->prec || G.fline[i] < 0 ||
		   (r = x->dst) >= FP_LIVE_REGS || ((G.reserved >> r) & 1) || v->type == RSX_FP_SRC_CONST ||
		   x->src[1].type != RSX_FP_SRC_TEMP || FpVectorReaders(i, r, x->mask, lv, lo, use, useK, &last) != 1)
			continue;
		j = use[0];
		k = useK[0];
		y = &G.fucode[j];
		s = &y->src[k];
		if(y->op != RSX_FP_DP3 || y->scale || y->bx2 || y->ccUpdate || y->cond != RSX_FP_COND_TR ||
		   y->dst == RSX_FP_NO_DST || y->dstHalf || y->halfOut || y->prec || y->dst >= FP_LIVE_REGS ||
		   ((G.reserved >> y->dst) & 1) || s->abs)
			continue;
		if(v->type == RSX_FP_SRC_INPUT && y->src[1 - k].type == RSX_FP_SRC_INPUT &&
		   (x->input != y->input || x->noPersp != y->noPersp))
			continue;			/* an instruction reads one input */
		for(t = i + 1; t < j; t++)		/* what the division reads is there at the dot product too */
			if(G.fline[t] < 0 || FpWriteMask(t, FpRegOf(x->src[1].index, x->src[1].half)) ||
			   (v->type == RSX_FP_SRC_TEMP && FpWriteMask(t, FpRegOf(v->index, v->half))))
				break;
		if(t < j || (tmp = FpUnusedTemp()) < 0)
			continue;
		dot = *y;
		dot.src[k] = *v;
		for(c = 0; c < 4; c++)
			dot.src[k].swz[c] = v->swz[s->swz[c]];
		dot.src[k].neg = v->neg ^ s->neg;
		if(v->type == RSX_FP_SRC_INPUT) {
			dot.input = x->input;
			dot.noPersp = x->noPersp;
		}
		dot.dst = tmp;
		dot.mask = 1;
		dot.sat = 0;
		div = *x;
		div.dst = y->dst;
		div.mask = y->mask;
		div.sat = y->sat;
		memset(&div.src[0], 0, sizeof(div.src[0]));
		div.src[0].type = RSX_FP_SRC_TEMP;
		div.src[0].index = tmp;
		/* those between go before both */
		divLine = G.lines[G.fline[i]];
		dotLine = G.lines[G.fline[j]];
		for(t = i; t < j - 1; t++) {
			G.fucode[t] = G.fucode[t + 1];
			G.lines[G.fline[t]] = G.lines[G.fline[t + 1]];
		}
		G.fucode[j - 1] = dot;
		G.fucode[j] = div;
		line = dotLine;
		if(dot.sat != div.sat && (a = strstr(line, "_SAT"))) {	/* the saturation goes with the result */
			len = (int) (a - line);
			for(a += 4; *a == ' '; a++)
				;
			snprintf(buf, sizeof(buf), "%.*s%*s%s", len, line, len < 8 ? 8 - len : 1, "", a);
			free(line);
			dotLine = strdup(buf);
			line = divLine;
			len = (int) strcspn(line, " ");
			for(a = line + len; *a == ' '; a++)
				;
			snprintf(buf, sizeof(buf), "%.*s_SAT %s", len, line, a);
			free(line);
			divLine = strdup(buf);
		}
		G.lines[G.fline[j - 1]] = dotLine;
		G.lines[G.fline[j]] = divLine;
		FpSetLineDst(j - 1);
		FpSetLineAnySrc(j - 1, k);
		FpSetLineDst(j);
		FpSetLineAnySrc(j, 0);
		FpLiveness(lv, lo);
		any = 1;
		i--;
	}
	free(lv);
	free(lo);
	free(use);
	return any;
}

/*
 * Fragment programs: a value moved to another register, in the elements it has, where the pass
 * model gives its run fewer cycles that way. The pass scheduler renames values as it goes, but
 * never into an output register, where a value can be until the output is written: "MUL R4.xyz,
 * f[TEX4], R4.w" then "MUL R0.xyz, R4, R1.y; MUL R0.w, R1.x, R1.z" ends with SCB reading three
 * registers, counting the output's, and costs a cycle that "MUL R0.xyz, f[TEX4], R4.w" does not.
 */
static void RetargetValuesFp(FpState *best, int *bestCost)
{
	int n, a, b, i, k, r, rr, c, nuse, last, top, cost, ok, any = 0;
	unsigned long long *lv, *lo;
	int *use, *useK;

	FpLoadState(best);
	n = G.nfucode;
	lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int));
	useK = use + (n + 1) * 3;
	FpLiveness(lv, lo);
	top = FpUnusedTemp();
	for(a = 0; a < n; a = b) {
		b = a + 1;
		if(G.fucode[a].flow || G.fline[a] < 0)
			continue;
		while(b < n && !G.fucode[b].flow && G.fline[b] >= 0 && !FpJoins(b))
			b++;
		cost = FpStretchCost(a, b);
		for(i = a; i < b; i++) {
			RsxFpInsn *d = &G.fucode[i];

			if(d->dst == RSX_FP_NO_DST || d->op == RSX_FP_KIL || d->dstHalf || d->halfOut || d->dst >= FP_LIVE_REGS ||
			   d->cond != RSX_FP_COND_TR || !d->mask)
				continue;
			r = d->dst;
			nuse = FpVectorReaders(i, r, d->mask, lv, lo, use, useK, &last);
			for(rr = 0; rr < top && nuse > 0; rr++) {
				int now;

				for(ok = rr != r, c = 0; c < 4 && ok; c++)
					if((d->mask >> c) & 1)
						ok = FpElementFree(i, last, rr, c, lv, lo);
				if(!ok)
					continue;
				d->dst = rr;
				for(k = 0; k < nuse; k++)
					G.fucode[use[k]].src[useK[k]].index = rr;
				now = FpStretchCost(a, b);
				if(now < cost) {
					FpSetLineDst(i);
					for(k = 0; k < nuse; k++)
						FpSetLineSrc(use[k], useK[k]);
					cost = now;
					any = 1;
					FpLiveness(lv, lo);
					break;
				}
				d->dst = r;
				for(k = 0; k < nuse; k++)
					G.fucode[use[k]].src[useK[k]].index = r;
			}
		}
	}
	free(lv);
	free(lo);
	free(use);
	if(any && (cost = FpCodeCost()) < *bestCost) {
		FpFreeState(best);
		FpSaveState(best);
		*bestCost = cost;
	}
}

/*
 * Fragment programs: a walk from the cheapest code found (*best) through its neighbours. The steps
 * before it take a change only where it gains by itself; some gain only together (deferred_light:
 * a square computed a pass later, in another register, a product before a LIF rather than after it,
 * the LIF into the register the output is in: 16 passes to 15, none of them alone). So each step
 * moves one instruction up or down past others that do not depend on it (WalkMove), or one value to
 * another register or element (WalkValue), at random, and is kept where the pass model finds the
 * code no dearer; the cheapest seen is the result. WALK_RUNS walks, each from the cheapest so far,
 * and WALK_ELEMENT_RUNS that move single elements of vectors too.
 * No register is added past the sixth, from where on they cost (FpCodeCost). The walks run1 ..
 * run1 + runs - 1, by their numbers. The numbers come from
 * a generator started the same way for every stretch: the same program gives the same code.
 */
#define WALK_RUNS 4
#define WALK_LITERAL_RUNS 1		/* and more with literals movable (PlaceLiteralsFp) */
#define WALK_ELEMENT_RUNS 2		/* more, that move elements of vectors too (WalkValue) */
#define WALK_STEPS 400			/* for each instruction of the stretch, */
#define WALK_MAX_STEPS 20000	/* up to this many a walk */

static unsigned WalkState;

/* a number from 0 to n - 1 */
static int WalkRandom(int n)
{
	WalkState ^= WalkState << 13;
	WalkState ^= WalkState >> 17;
	WalkState ^= WalkState << 5;
	return (int) (WalkState % (unsigned) n);
}

/* Must instructions i and i + 1 stay in this order? */
static int WalkTied(int i)
{
	const RsxFpInsn *x = &G.fucode[i], *y = &G.fucode[i + 1];
	int c, r;

	if((x->ccUpdate && (y->ccUpdate || y->cond != RSX_FP_COND_TR)) || (y->ccUpdate && x->cond != RSX_FP_COND_TR))
		return 1;
	/* (lookups stay on their side of a KIL: FpPipelineFp chose it) */
	if((x->op == RSX_FP_KIL && (y->op == RSX_FP_KIL || IsFpLookup(y->op))) ||
	   (y->op == RSX_FP_KIL && IsFpLookup(x->op)))
		return 1;
	if(x->op != RSX_FP_KIL && x->dst != RSX_FP_NO_DST)
		for(r = FpRegOf(x->dst, x->dstHalf), c = 0; c < 4; c++)
			if(FpWritesReg(i, r, c) && (FpReadsReg(i + 1, r, c) || FpWritesReg(i + 1, r, c)))
				return 1;
	if(y->op != RSX_FP_KIL && y->dst != RSX_FP_NO_DST)
		for(r = FpRegOf(y->dst, y->dstHalf), c = 0; c < 4; c++)
			if(FpWritesReg(i + 1, r, c) && FpReadsReg(i, r, c))
				return 1;
	return 0;
}

/* One of the instructions a .. b - 1 up to ten places up or down, as far as it goes; its line's
   number goes with it. */
static int WalkFrom, WalkTo;		/* what WalkMove or WalkValue changed */

static int WalkMove(int a, int b)
{
	int i = a + WalkRandom(b - a), up = WalkRandom(2), far = 1 + WalkRandom(10), moved = 0;

	WalkFrom = WalkTo = i;
	for(; far > 0; far--) {
		int j = up ? i - 1 : i, l;		/* j and j + 1 change places */
		RsxFpInsn t;

		if(j < a || j + 1 >= b || WalkTied(j))
			break;
		t = G.fucode[j];
		G.fucode[j] = G.fucode[j + 1];
		G.fucode[j + 1] = t;
		l = G.fline[j];
		G.fline[j] = G.fline[j + 1];
		G.fline[j + 1] = l;
		i = up ? i - 1 : i + 1;
		moved = 1;
	}
	if(i < WalkFrom)
		WalkFrom = i;
	else
		WalkTo = i;
	return moved;
}

/* One of the values computed in a .. b - 1 to another register below top, one of a single element
   to any element, or with elements one element of a vector to another, where that is free as long
   as it is read. */
static int WalkValue(int a, int b, int top, int elements, const unsigned long long *lv, const unsigned long long *lo, int *use,
					 int *useK)
{
	int i = a + WalkRandom(b - a), rr = WalkRandom(top), to[4] = { 0, 1, 2, 3 }, r, c, e, nuse, last;
	RsxFpInsn *d = &G.fucode[i];

	if(d->op == RSX_FP_KIL || d->dst == RSX_FP_NO_DST || d->dstHalf || d->halfOut || d->dst >= FP_LIVE_REGS ||
	   d->cond != RSX_FP_COND_TR || !d->mask)
		return 0;
	r = d->dst;
	if(FpMovableDef(d)) {
		for(c = 0; !((d->mask >> c) & 1); c++)
			;
		e = WalkRandom(4);
		if((rr == r && e == c) || (e != c && !FpMovesElement(d, c, e)) ||
		   (nuse = FpScalarReaders(i, r, c, lv, lo, use, useK, &last)) <= 0 || !FpElementFree(i, last, rr, e, lv, lo))
			return 0;
		FpMoveScalar(G.fucode, i, c, rr, e, use, useK, nuse, 0);
	WalkFrom = i;
	for(WalkTo = i, c = 0; c < nuse; c++)
		if(use[c] > WalkTo)
			WalkTo = use[c];
		return 1;
	}
	/* one of its elements to another too, half the time: "MULR R1.xyw" on SCT ends a program a cycle
	   sooner than "MULR R1.xyz" (RunCost), and a z or w may be free where a pair is needed */
	if(elements && FpMovableVecDef(d) && WalkRandom(2)) {
		do
			c = WalkRandom(4);
		while(!((d->mask >> c) & 1));
		do
			e = WalkRandom(4);
		while((d->mask >> e) & 1);
		if(!FpMovesElement(d, c, e))
			return 0;
		to[c] = e;
		if(WalkRandom(2))
			rr = r;
	} else if(rr == r)
		return 0;
	if((nuse = FpVectorReaders(i, r, d->mask, lv, lo, use, useK, &last)) <= 0)
		return 0;
	for(c = 0; c < 4; c++)
		if(((d->mask >> c) & 1) && (rr != r || to[c] != c) && !FpElementFree(i, last, rr, to[c], lv, lo))
			return 0;
	FpMoveVector(i, rr, to, use, useK, nuse, 0);
	WalkFrom = i;
	for(WalkTo = i, c = 0; c < nuse; c++)
		if(use[c] > WalkTo)
			WalkTo = use[c];
	return 1;
}

/* The lines of instructions a .. b - 1, whose numbers (G.fline) went with them, in their order, with
   the registers and elements they have now; was: the instructions as their lines have them, line the
   numbers they had. */
static void WalkLines(int a, int b, const RsxFpInsn *was, const int *line)
{
	char **text = (char **) malloc((size_t) (b - a) * sizeof(char *));
	int i, j, k;

	for(i = a; i < b; i++)
		text[i - a] = G.lines[G.fline[i]];
	for(i = a; i < b; i++) {
		for(j = 0; line[j] != G.fline[i]; j++)
			;
		G.lines[line[i - a]] = text[i - a];
		G.fline[i] = j;			/* which of was it is, until its line is set */
	}
	for(i = a; i < b; i++) {
		const RsxFpInsn *in = &G.fucode[i], *w = &was[G.fline[i]];

		G.fline[i] = line[i - a];
		if(in->dst != w->dst || in->mask != w->mask)
			FpSetLineDst(i);
		for(k = 0; k < in->nsrc; k++)
			if(in->src[k].index != w->src[k].index || memcmp(in->src[k].swz, w->src[k].swz, 4))
				FpSetLineAnySrc(i, k);
	}
	free(text);
}

/* FpLiveness of instructions a .. b - 1, which nothing jumps into or out of, where from .. to have
   changed since: what is live behind to stays as it is. */
static void WalkLiveness(int a, int b, int from, int to, unsigned long long *lv, unsigned long long *lo)
{
	unsigned long long use[FP_LIVE_WORDS], def[FP_LIVE_WORDS], v;
	int i, w, same;

	for(i = to; i >= a; i--) {
		if(i < b - 1)
			memcpy(lo + i * FP_LIVE_WORDS, lv + (i + 1) * FP_LIVE_WORDS, FP_LIVE_WORDS * sizeof(*lo));
		FpLiveSets(i, use, def);
		for(same = 1, w = 0; w < FP_LIVE_WORDS; w++) {
			v = use[w] | (lo[i * FP_LIVE_WORDS + w] & ~def[w]);
			same &= v == lv[i * FP_LIVE_WORDS + w];
			lv[i * FP_LIVE_WORDS + w] = v;
		}
		if(same && i <= from)
			break;
	}
}

static void WalkFp(FpState *best, int *bestCost, int run1, int runs)
{
	int n, a, b, m, i, run, step, steps, top, cost, now, least, any = 0, from, to;
	unsigned long long *lv, *lo;
	int *use, *line, *bestLine, *lastLine, *tieLine;
	int txps, fewest, tied, anyTied = 0;
	RsxFpInsn *was, *bestCode, *tieCode;
	RsxFpWalk *w;

	FpLoadState(best);
	n = G.nfucode;
	lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	use = (int *) malloc(((size_t) n + 1) * 10 * sizeof(int));		/* readers and their sources, then the lines */
	line = use + (n + 1) * 6;
	bestLine = line + (n + 1);
	lastLine = bestLine + (n + 1);
	tieLine = lastLine + (n + 1);
	was = (RsxFpInsn *) malloc(((size_t) n + 1) * 3 * sizeof(RsxFpInsn));
	bestCode = was + (n + 1);
	tieCode = bestCode + (n + 1);
	top = FpUnusedTemp();
	if(top >= 0 && top < 6)
		top = 6;
	for(a = 0; a < n && top > 0; a = b) {
		b = a + 1;
		if(G.fucode[a].flow || G.fline[a] < 0)
			continue;
		while(b < n && !G.fucode[b].flow && G.fline[b] >= 0 && !FpJoins(b))
			b++;
		m = b - a;
		if(m < 3)
			continue;
		FpLiveness(lv, lo);
		memcpy(was, &G.fucode[a], m * sizeof(RsxFpInsn));
		memcpy(line, &G.fline[a], m * sizeof(int));
		memcpy(bestCode, was, m * sizeof(RsxFpInsn));
		memcpy(bestLine, line, m * sizeof(int));
		cost = least = FpStretchCost(a, b);
		for(txps = 0, i = a; i < b; i++)
			txps += G.fucode[i].op == RSX_FP_TXP;
		fewest = -1;			/* (not counted yet) */
		tied = 0;
		steps = m * WALK_STEPS < WALK_MAX_STEPS ? m * WALK_STEPS : WALK_MAX_STEPS;
		if(!RsxFpLiteralsPlaced)
			steps /= 2;			/* (the walks before did most of it: all of them find one more of 500 programs) */
		for(run = run1; run < run1 + runs; run++) {
			WalkState = run * 2654435761u;
			memcpy(&G.fucode[a], bestCode, m * sizeof(RsxFpInsn));
			memcpy(&G.fline[a], bestLine, m * sizeof(int));
			memcpy(lastLine, bestLine, m * sizeof(int));
			now = least;
			from = a;
			to = b - 1;
			w = RsxFpWalkOpen(G.fucode, n, a, b, (unsigned long long) G.reserved);
			if(txps && fewest < 0)
				fewest = RsxFpWalkShadows(w);
			for(step = 0; step < steps; step++) {
				if(WalkRandom(2))
					i = WalkMove(a, b);
				else {
					if(from <= to)
						WalkLiveness(a, b, from, to, lv, lo);
					from = b;
					to = -1;
					i = WalkValue(a, b, top, run > WALK_RUNS, lv, lo, use, use + 3 * (n + 1));
				}
				if(!i)
					continue;
				i = RsxFpWalkCost(w, G.fucode, now, WalkFrom, WalkTo);
				if(i > now) {
					RsxFpWalkBack(w, G.fucode);
					memcpy(&G.fline[WalkFrom], lastLine + WalkFrom - a, (WalkTo + 1 - WalkFrom) * sizeof(int));
					continue;
				}
				RsxFpWalkKeep(w, &from, &to);
				memcpy(lastLine + WalkFrom - a, &G.fline[WalkFrom], (WalkTo + 1 - WalkFrom) * sizeof(int));
				now = i;
				if(now < least) {
					least = now;
					memcpy(bestCode, &G.fucode[a], m * sizeof(RsxFpInsn));
					memcpy(bestLine, &G.fline[a], m * sizeof(int));
					tied = 0;
					if(txps)
						fewest = RsxFpWalkShadows(w);
				} else if(now == least && fewest > 0 && (i = RsxFpWalkShadows(w)) < fewest) {
					/* as cheap, and better should a TXP look up a shadow map: the result, if nothing
					   cheaper comes, but not where the next walk starts */
					fewest = i;
					memcpy(tieCode, &G.fucode[a], m * sizeof(RsxFpInsn));
					memcpy(tieLine, &G.fline[a], m * sizeof(int));
					tied = 1;
				}
			}
			RsxFpWalkClose(w);
		}
		if(least < cost || tied) {
			memcpy(&G.fucode[a], tied ? tieCode : bestCode, m * sizeof(RsxFpInsn));
			memcpy(&G.fline[a], tied ? tieLine : bestLine, m * sizeof(int));
			WalkLines(a, b, was, line);
			any = 1;
			anyTied |= tied;
		} else {
			memcpy(&G.fucode[a], was, m * sizeof(RsxFpInsn));
			memcpy(&G.fline[a], line, m * sizeof(int));
		}
	}
	free(lv);
	free(lo);
	free(use);
	free(was);
	if(any && ((cost = FpCodeCost()) < *bestCost || (anyTied && cost == *bestCost))) {
		if((i = FpUnusedTemp()) > G.maxTemp)
			G.maxTemp = i;
		FpFreeState(best);
		FpSaveState(best);
		*bestCost = cost;
	}
}

/* Is instruction i an ADD of an input and something else; first: the input its first operand? */
static int FpInputAdd(int i, int first)
{
	const RsxFpInsn *in = &G.fucode[i];

	return !in->flow && in->op == RSX_FP_ADD && in->nsrc == 2 && G.fline[i] >= 0 &&
		   in->src[!first].type == RSX_FP_SRC_INPUT && in->src[first].type != RSX_FP_SRC_INPUT;
}

static void FpSwapOperands(int i)
{
	RsxFpSrc t = G.fucode[i].src[0];

	G.fucode[i].src[0] = G.fucode[i].src[1];
	G.fucode[i].src[1] = t;
	FpSetLineAnySrc(i, 0);
	FpSetLineAnySrc(i, 1);
}

/*
 * Fragment programs: "ADD R0.y, f[TEX1].z, R2.x" computes on SCT, which interpolates the input;
 * with the operands the other way round SCT interpolates for SCB, and both are taken; SCB then has
 * what SCT computed in the same pass. In the order found, each the way that is cheaper.
 */
static void InputAddsFp(FpState *best, int *bestCost)
{
	int i, cost, any = 0;

	FpLoadState(best);
	for(i = 0; i < G.nfucode; i++) {
		if(!FpInputAdd(i, 0) && !FpInputAdd(i, 1))
			continue;
		FpSwapOperands(i);
		if((cost = FpCodeCost()) < *bestCost) {
			*bestCost = cost;
			any = 1;
		} else
			FpSwapOperands(i);
	}
	if(any) {
		FpFreeState(best);
		FpSaveState(best);
	}
}

/*
 * Fragment programs: an input read near the end through a copy. "ADD R0.xyz, R1, f[TEX2]" in the last
 * pass has SCT interpolate a z for SCB, which ends the program a cycle later (the pass model's
 * Cost); "MOV R2.xyw, f[TEX2].xyzz; ADD R0.xyz, R1, R2.xyww" does not: the copy writes no z. For the
 * last instructions, in a register free there, kept where that is cheaper.
 */
#define INPUT_COPY_ENDS 4

static void EndInputCopiesFp(FpState *best, int *bestCost)
{
	static const int to[5][4] = { { 0 }, { 0 }, { 0, 1 }, { 0, 1, 3 }, { 0, 1, 2, 3 } };
	unsigned long long *lv, *lo;
	int back;

	for(back = 1; back <= INPUT_COPY_ENDS && !G.failed; back++) {
		int n, i, k, p, r, c, e, cost, pos, reads = 0, count = 0, mask = 0, line, at[4], from[4] = { 0, 0, 0, 0 };
		RsxFpInsn cp;
		RsxFpSrc *src;
		char buf[96], elems[8], *text;

		FpLoadState(best);
		n = G.nfucode;
		i = n - back;
		if(i < 1 || G.fucode[i].flow || G.fline[i] < 0 || FpJoins(i) || G.fucode[i].op == RSX_FP_MOV ||
		   G.fucode[i].op == RSX_FP_KIL || IsFpLookup(G.fucode[i].op))
			continue;
		for(k = 0; k < G.fucode[i].nsrc && G.fucode[i].src[k].type != RSX_FP_SRC_INPUT; k++)
			;
		if(k == G.fucode[i].nsrc || G.fucode[i].input < 4 || G.fucode[i].input > 13)	/* (TEX0 .. TEX9 only) */
			continue;
		for(c = k + 1; c < G.fucode[i].nsrc && G.fucode[i].src[c].type != RSX_FP_SRC_INPUT; c++)
			;
		if(c < G.fucode[i].nsrc)
			continue;
		/* the elements read, and where the copy has each */
		pos = RsxFpReadPositions(G.fucode[i].op, k, G.fucode[i].mask);
		for(p = 0; p < 4; p++)
			if((pos >> p) & 1)
				reads |= 1 << G.fucode[i].src[k].swz[p];
		for(e = 0; e < 4; e++)
			count += (reads >> e) & 1;
		if(!count)
			continue;
		for(e = 0, c = 0; e < 4; e++)
			if((reads >> e) & 1) {
				at[e] = to[count][c++];
				from[at[e]] = e;
				mask |= 1 << at[e];
			} else
				at[e] = -1;
		lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
		lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
		FpLiveness(lv, lo);
		for(r = 0; r < RSX_FP_MAX_TEMPS; r++) {
			if((G.reserved >> r) & 1)
				continue;
			for(c = 0; c < 4 && !(((mask >> c) & 1) && FP_LIVE_BIT(lv + i * FP_LIVE_WORDS, r * 4 + c)); c++)
				;
			if(c == 4)
				break;
		}
		free(lv);
		free(lo);
		if(r == RSX_FP_MAX_TEMPS)
			continue;
		RsxFpInitInsn(&cp);
		cp.op = RSX_FP_MOV;
		cp.dst = r;
		cp.mask = mask;
		cp.nsrc = 1;
		cp.src[0].type = RSX_FP_SRC_INPUT;
		for(c = 0, e = 0; c < 4; c++) {
			if((mask >> c) & 1)
				e = from[c];
			cp.src[0].swz[c] = (unsigned char) e;
		}
		cp.input = G.fucode[i].input;
		cp.noPersp = G.fucode[i].noPersp;
		(void) NewFpInsn();
		memmove(&G.fucode[i + 1], &G.fucode[i], (size_t) (n - i) * sizeof(RsxFpInsn));
		line = G.fline[i];
		memmove(&G.fline[i + 1], &G.fline[i], (size_t) (n - i) * sizeof(int));
		G.fucode[i] = cp;
		for(c = 0, p = 0; c < 4; c++)
			if((mask >> c) & 1)
				elems[p++] = "xyzw"[c];
		elems[p] = 0;
		snprintf(buf, sizeof(buf), "MOV     R%d.%s, %c[%s];", r, elems, cp.noPersp ? 'g' : 'f', FpInputName(cp.input));
		Line(buf);
		text = G.lines[G.nlines - 1];
		memmove(G.lines + line + 1, G.lines + line, (G.nlines - 1 - line) * sizeof(char *));
		G.lines[line] = text;
		for(c = 0; c < G.nfucode; c++)
			if(c != i && G.fline[c] >= line)
				G.fline[c]++;
		G.fline[i] = line;
		FpSetLineAnySrc(i, 0);
		CountInsn();
		src = &G.fucode[i + 1].src[k];
		src->type = RSX_FP_SRC_TEMP;
		src->index = r;
		src->half = 0;
		for(p = 0, e = -1; p < 4; p++)			/* (positions not read: as one that is) */
			if(at[src->swz[p]] >= 0 && e < 0)
				e = at[src->swz[p]];
		for(p = 0; p < 4; p++)
			src->swz[p] = (unsigned char) (at[src->swz[p]] >= 0 ? at[src->swz[p]] : e);
		FpSetLineAnySrc(i + 1, k);
		if(r > G.maxTemp)
			G.maxTemp = r;
		for(c = 0; c < G.nfucode; c++) {		/* flow control goes to instructions by number */
			if(G.fucode[c].flow && G.fucode[c].elseTarget > i)
				G.fucode[c].elseTarget++;
			if(G.fucode[c].flow && G.fucode[c].endTarget > i)
				G.fucode[c].endTarget++;
		}
		if((cost = FpCodeCost()) < *bestCost) {
			*bestCost = cost;
			FpFreeState(best);
			FpSaveState(best);
			break;
		}
	}
	FpLoadState(best);
}

/* Is w of the register instruction i writes (the H register's upper pair, for one) free from there to
   last, but for what i writes? */
static int FpWFree(int i, int dst, int half, int last, const unsigned long long *lv, const unsigned long long *lo)
{
	int r = FpRegOf(dst, half), u = half ? (dst & 1) * 2 + 1 : 3, t;

	(void) lv;
	for(t = i; t < last; t++)
		if(FP_LIVE_BIT(lo + t * FP_LIVE_WORDS, r * 4 + u) || (t > i && (FpWriteMask(t, r) & (1 << u))))
			return 0;
	return 1;
}

/*
 * Fragment programs: constants copied to registers ("MOV R0, c[4]" for an instruction that reads
 * another), only the elements read, and one alone to w: "MOV R0.w, c[4].x" for "MAD R0.xyz, R1, c[3].x,
 * R0.w" takes half 1 of a unit, beside what computes a vector, as the reference compiler has it.
 * Copies of inputs only the elements read too (NarrowDeadFp does not see to H registers). Returns
 * whether any changed: FpPipelineFp schedules both.
 */
static int NarrowCopiesFp(void)
{
	int n = G.nfucode, i, j, c, p, any = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;

	FpLiveness(lv, lo);
	for(i = 0; i < n; i++) {
		RsxFpInsn *x = &G.fucode[i];
		int nuse, need = 0, last, r, to[4] = { 0, 1, 2, 3 };

		if(x->flow || x->op != RSX_FP_MOV || (x->src[0].type != RSX_FP_SRC_CONST && x->src[0].type != RSX_FP_SRC_INPUT) || x->sat || x->scale || x->bx2 ||
		   x->ccUpdate || x->cond != RSX_FP_COND_TR || x->dst == RSX_FP_NO_DST || G.fline[i] < 0 ||
		   (r = FpRegOf(x->dst, x->dstHalf)) >= FP_LIVE_REGS || ((G.reserved >> r) & 1))
			continue;
		nuse = x->dstHalf ? FpHalfReaders(i, x->dst, x->mask, lv, lo, use, useK, &last) :
							FpVectorReaders(i, r, x->mask, lv, lo, use, useK, &last);
		if(nuse <= 0)
			continue;
		for(j = 0; j < nuse; j++) {
			const RsxFpInsn *q = &G.fucode[use[j]];
			int pos = RsxFpReadPositions(q->op, useK[j], q->op == RSX_FP_KIL ? 15 : q->mask);

			if(IsFpLookup(q->op))		/* (coordinates: from x on) */
				break;
			for(p = 0; p < 4; p++)
				if((pos >> p) & 1)
					need |= 1 << q->src[useK[j]].swz[p];
		}
		if(j < nuse || !need)
			continue;
		if(need != x->mask) {
			x->mask = need;
			FpSetLineMask(i, need);
			any = 1;
		}
		if(x->src[0].type == RSX_FP_SRC_CONST && !(need & (need - 1)) && need != 8 && FpWFree(i, x->dst, x->dstHalf, last, lv, lo)) {
			for(c = 0; c < 4; c++)
				to[c] = 3;
			FpMoveVector(i, x->dst, to, use, useK, nuse, 1);
			any = 1;
		}
		FpLiveness(lv, lo);
	}
	free(lv);
	free(lo);
	free(use);
	return any;
}

/* Does the program compute a dot product? */
static int FpHasDot(void)
{
	int i;

	for(i = 0; i < G.nfucode; i++)
		if(!G.fucode[i].flow && (G.fucode[i].op == RSX_FP_DP2 || G.fucode[i].op == RSX_FP_DP2A ||
								 G.fucode[i].op == RSX_FP_DP3 || G.fucode[i].op == RSX_FP_DP4))
			return 1;
	return 0;
}

/* The pairs of a KIL and a lookup after it in the code. */
static int FpLookupsAfterKill(void)
{
	int i, kill = 0, n = 0;

	for(i = 0; i < G.nfucode; i++) {
		if(G.fucode[i].flow)
			continue;
		if(G.fucode[i].op == RSX_FP_KIL)
			kill++;
		else if(IsFpLookup(G.fucode[i].op))
			n += kill;
	}
	return n;
}

/* Is instruction i a plain copy of R elements ("MOV R2.xy, R1.yx")? */
static int FpPlainCopy(int i)
{
	const RsxFpInsn *m = &G.fucode[i];

	return !m->flow && m->op == RSX_FP_MOV && m->nsrc == 1 && !m->sat && !m->scale && !m->bx2 && !m->ccUpdate &&
		   m->cond == RSX_FP_COND_TR && m->dst != RSX_FP_NO_DST && !m->dstHalf && !m->halfOut && m->prec < 2 && m->mask &&
		   !m->src[0].half && m->dst < FP_LIVE_REGS && G.fline[i] >= 0;
}

/*
 * Fragment programs: a value computed into the register it is copied to. "t = s; s += a; t.xy += b"
 * copies s, both being changed later: "MAD R1, ...; MOV R2, R1; MAD R3.xy, ..., R1; MAD R2.xy, ...,
 * R2". Where s is read for the last time before the copy is written again, the two are never apart:
 * s goes to the copy's register from the start and the copy goes. (Reallocation keeps values apart
 * whose lives overlap; ForwardMovesFp forwards only copies not written again while read.) Not always
 * better: the copy also lets both be changed at a time. Returns whether any changed, as below.
 * signs: only the copy a "x < 0 ? -s : s" begins with, "MOV R0, R1; MOV R0(LT), -R1": one instruction
 * always does.
 */
static int JoinCopiesFp(int signs)
{
	static const int same[4] = { 0, 1, 2, 3 };
	int n = G.nfucode, i, d, t, c, r, s, nuse, last, any = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	int *use = (int *) malloc((size_t) (n + 1) * 6 * sizeof(int)), *useK = use + (n + 1) * 3;
	char *gone = (char *) calloc(n + 1, 1);

	FpLiveness(lv, lo);
	for(i = 1; i < n; i++) {
		const RsxFpInsn *m = &G.fucode[i], *x;

		if(!FpPlainCopy(i) || m->src[0].type != RSX_FP_SRC_TEMP || m->src[0].neg || m->src[0].abs ||
		   (r = m->dst) == (s = m->src[0].index) || s >= FP_LIVE_REGS || (((G.reserved >> r) | (G.reserved >> s)) & 1))
			continue;
		for(c = 0; c < 4 && (!((m->mask >> c) & 1) || m->src[0].swz[c] == c); c++)
			;
		if(c < 4)
			continue;
		/* the instruction that computes all of it, r not used from there to the copy */
		for(d = i - 1; d >= 0 && !gone[d] && !G.fucode[d].flow && !FpJoins(d + 1) && !(FpWriteMask(d, s) & m->mask) &&
			!((FpReadMask(d, r) | FpWriteMask(d, r)) & m->mask); d--)
			;
		if(d < 0 || gone[d] || G.fucode[d].flow || FpJoins(d + 1))
			continue;
		x = &G.fucode[d];
		if(FpWriteMask(d, s) != m->mask || x->dstHalf || x->mask != m->mask || x->cond != RSX_FP_COND_TR || x->halfOut ||
		   (m->prec && x->prec != 1) || G.fline[d] < 0)
			continue;
		if((nuse = FpVectorReaders(d, s, m->mask, lv, lo, use, useK, &last)) < 0)
			continue;
		for(t = i + 1; t < last && !(FpWriteMask(t, r) & m->mask); t++)
			;
		if(t < last)
			continue;			/* s is still read when the copy is something else */
		if(signs) {
			const RsxFpInsn *y = &G.fucode[last];

			if(y->op != RSX_FP_MOV || y->flow || y->cond == RSX_FP_COND_TR || y->dstHalf || y->dst != r || y->mask != m->mask ||
			   y->ccUpdate || y->src[0].type != RSX_FP_SRC_TEMP || y->src[0].half || y->src[0].index != s)
				continue;
			for(c = 0; c < 4 && (!((y->mask >> c) & 1) || y->src[0].swz[c] == c); c++)
				;
			if(c < 4)
				continue;
		}
		FpMoveVector(d, r, same, use, useK, nuse, 1);
		gone[i] = 1;			/* a copy onto itself */
		any = 1;
		FpLiveness(lv, lo);
	}
	if(any)
		RemoveFpInsns(gone);
	free(lv);
	free(lo);
	free(use);
	free(gone);
	return any;
}

enum { SEARCH_LONG = 80 };		/* programs of more instructions: the search leaves out what seldom helps */
static int ShareScalar(int op);

/*
 * Fragment programs: an instruction reading a vector of which some elements are a copy, in two:
 * "MOV R3.zw, R2.xxxy; MAD R0, R2, c, R3" as "MAD R0.xy, R2, c, R3; MAD R0.zw, R2, c, R2.xxxy". As
 * many instructions, but each half reads its value where it is, a pass sooner, and the two share a
 * pass, one in each half of the ALUs. Returns whether any changed: FpPipelineFp schedules both.
 */
static int SplitCopyReadersFp(void)
{
	int n = G.nfucode, i, t, q, k, p, r, any = 0;
	unsigned long long *lv = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));
	unsigned long long *lo = (unsigned long long *) malloc(((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long));

	FpLiveness(lv, lo);
	for(i = 0; i < n - 1; i++) {
		RsxFpInsn copy = G.fucode[i], part[2];
		const RsxFpSrc *ms = &copy.src[0];
		int at = -1, from = 0, rest, dir, ok;
		char name[32], *a, *b, *line;

		if(!FpPlainCopy(i) || (ms->type != RSX_FP_SRC_TEMP && ms->type != RSX_FP_SRC_INPUT) ||
		   (r = copy.dst) == (ms->type == RSX_FP_SRC_TEMP ? ms->index : -1) || ((G.reserved >> r) & 1) ||
		   (ms->type == RSX_FP_SRC_TEMP && ms->index >= FP_LIVE_REGS))
			continue;
		/* -O1, longer programs: not a reciprocal ShareInFlowFp left for others too. That is rarely cheaper,
		   and with nothing to split the search has one round less */
		if(Cg->options.OptLevel < 2 && n > SEARCH_LONG && ms->type == RSX_FP_SRC_TEMP) {
			for(t = i - 1; t >= 0 && !G.fucode[t].flow && !FpWriteMask(t, ms->index); t--)
				;
			if(t >= 0 && !G.fucode[t].flow && ShareScalar(G.fucode[t].op))
				continue;
		}
		for(q = i + 1; q < n && !G.fucode[q].flow && !FpJoins(q) && !(FpReadMask(q, r) & copy.mask) &&
			!(FpWriteMask(q, r) & copy.mask); q++)
			if(ms->type == RSX_FP_SRC_TEMP && FpWriteMask(q, ms->index))
				break;
		if(q == n || G.fucode[q].flow || FpJoins(q) || !(FpReadMask(q, r) & copy.mask) || G.fline[q] < 0)
			continue;
		part[0] = G.fucode[q];
		if(!FpPerElement(&part[0], part[0].mask) || part[0].ccUpdate || part[0].cond != RSX_FP_COND_TR || part[0].dstHalf ||
		   part[0].dst == RSX_FP_NO_DST || part[0].halfOut || part[0].prec >= 2 || (copy.prec && ms->type == RSX_FP_SRC_TEMP && !FpHalfValue(i, ms)) ||
		   (copy.prec && ms->type == RSX_FP_SRC_INPUT && part[0].prec != 1))
			continue;
		for(p = 0, ok = 1; p < 4; p++)		/* read by this one alone */
			if(((copy.mask >> p) & 1) && FP_LIVE_BIT(lo + q * FP_LIVE_WORDS, r * 4 + p) && !((FpWriteMask(q, r) >> p) & 1))
				ok = 0;
		for(k = 0; k < part[0].nsrc && ok; k++) {
			const RsxFpSrc *s = &part[0].src[k];
			int reads = 0;

			if(s->type == RSX_FP_SRC_INPUT && ms->type == RSX_FP_SRC_INPUT)
				ok = 0;
			if(s->type != RSX_FP_SRC_TEMP || s->half || s->index != r)
				continue;
			for(p = 0; p < 4; p++)
				if(((part[0].mask >> p) & 1) && ((copy.mask >> s->swz[p]) & 1))
					reads |= 1 << p;
			if(!reads)
				continue;
			if(at >= 0)
				ok = 0;
			at = k;
			from = reads;
		}
		rest = part[0].mask & ~from;
		if(!ok || at < 0 || !rest)
			continue;
		part[1] = part[0];
		part[0].mask = rest;
		part[1].mask = from;
		{
			RsxFpSrc *s = &part[1].src[at];

			for(p = 0; p < 4; p++)
				s->swz[p] = ms->swz[((from >> p) & 1) ? s->swz[p] : copy.mask & 1 ? 0 : copy.mask & 2 ? 1 : copy.mask & 4 ? 2 : 3];
			s->type = ms->type;
			s->index = ms->index;
			if(!s->abs) {
				s->abs = ms->abs;
				s->neg ^= ms->neg;
			}
			if(ms->type == RSX_FP_SRC_INPUT) {
				part[1].input = copy.input;
				part[1].noPersp = copy.noPersp;
			}
		}
		/* the first of the two must not write what the second reads */
		for(dir = 0; dir < 2; dir++) {
			const RsxFpInsn *x = &part[dir], *y = &part[1 - dir];

			for(k = 0, ok = 1; k < y->nsrc; k++)
				for(p = 0; p < 4; p++)
					if(((y->mask >> p) & 1) && y->src[k].type == RSX_FP_SRC_TEMP && !y->src[k].half &&
					   y->src[k].index == x->dst && ((x->mask >> y->src[k].swz[p]) & 1))
						ok = 0;
			if(ok)
				break;
		}
		if(dir == 2)
			continue;
		/* the copy's place goes to the first: those between move up one */
		line = G.lines[G.fline[q]];
		for(a = strchr(line, ' '); a && *a == ' '; a++)
			;
		if(!a)
			continue;
		for(b = a; *b && *b != '.' && *b != ',' && *b != '('; b++)
			;
		snprintf(name, sizeof(name), "%.*s", (int) (b - a), a);
		free(G.lines[G.fline[i]]);
		for(t = i; t < q - 1; t++) {
			G.fucode[t] = G.fucode[t + 1];
			G.lines[G.fline[t]] = G.lines[G.fline[t + 1]];
		}
		G.lines[G.fline[q - 1]] = strdup(line);
		G.fucode[q - 1] = part[dir];
		G.fucode[q] = part[1 - dir];
		for(t = q - 1; t <= q; t++) {
			FpSetLineDstName(t, name);
			for(k = 0; k < G.fucode[t].nsrc; k++)
				FpSetLineAnySrc(t, k);
		}
		any = 1;
		FpLiveness(lv, lo);
		i--;
	}
	free(lv);
	free(lo);
	return any;
}

static int FpSecondSearch;		/* -O3's search as -O2 does (SearchLevelsFp) */

/* Do -O1 and -O2 try rewrite m of FpPipelineFp for a program of n instructions? Those of copies always (-O1 joins
   them, 9, only where that is not long: seldom cheaper in others); vectors sharing elements and normalized dot
   products where that is not long: they change few programs. What NarrowCopiesFp changes is many, so for shorter
   ones. */
static int SeldomRewrite(int m, int n)
{
	return m == 8 || (m == 9 && Cg->options.OptLevel > 1) || ((m == 3 || m == 4 || m == 7 || m == 9) && n <= SEARCH_LONG) ||
		   (m == 10 && n <= 40);
}

/* The last steps on code the search found, of that cost: what may be computed or read elsewhere, then the
   walks (WalkFp). Returns what it costs then. */
static int FinishSearchFp(FpState *best, int cost)
{
	int m, level = Cg->options.OptLevel;

	RsxFpLiteralsPlaced = 1;
	RetargetValuesFp(best, &cost);
	InputAddsFp(best, &cost);
	EndInputCopiesFp(best, &cost);
	if(!RsxFpDotHalf1) {
		RsxFpDotHalf1 = 1;
		RsxFpRenameForget();
		FpLoadState(best);
		cost = FpCodeCost();
	}
	if(level < 2)
		WalkFp(best, &cost, WALK_RUNS + 1, 1);
	else if(level < 3)
		WalkFp(best, &cost, WALK_RUNS, 1 + WALK_ELEMENT_RUNS);
	else
		WalkFp(best, &cost, 1, WALK_RUNS + WALK_ELEMENT_RUNS);
	/* from here on literals count as movable (PlaceLiteralsFp). Not from the start: the search
	   then takes other turns, and as many programs end dearer as cheaper */
	RsxFpLiteralsPlaced = 0;
	FpLoadState(best);
	cost = FpCodeCost();
	for(m = 0; m < G.nfucode && !G.fucode[m].poolReg; m++)
		;
	if(m < G.nfucode && level >= 3)
		WalkFp(best, &cost, WALK_RUNS + WALK_ELEMENT_RUNS + 1, WALK_LITERAL_RUNS);
	InputAddsFp(best, &cost);
	return cost;
}

/* Fragment programs: the passes from UncondThenFp to the schedule. Returns the model's cost
   of the code (AllocateAndScheduleFp), or -1. */
static int FpPipelineFp(void)
{
	UncondThenFp();
	ForwardMovesFp(0);
	MergeLookupsFp();
	DropDeadResultsFp();
	NormalizedSumsFp();
	LookupsIntoHalvesFp();
	HalfReadLookupsFp();
	CombineScalarsFp();
	WriteOutputsDirectFp();
	{
		FpState pre, best, loose;
		int cost, bestCost = -1, looseCost = -1, loosePool = 0, m, like, bestLike = 0, npool = G.npool, bestPool = npool, tie = 0, regsCost = 0, npre = G.nfucode;
		int behind = FpLookupsAfterKill(), level = Cg->options.OptLevel;

		/* as it is, searched as if registers were free (a step that takes one more can lead to the
		   cheapest code), and by their cost too where what that finds pays for them; then with
		   vectors sharing elements computed together (ShareElementsFp), in up to three elements
		   (half 0 of an ALU) and in up to four, then with constant factors as scales
		   (ScaleFactorsFp), with the other of two constants copied (SwapConstCopiesFp), with
		   the dot products of normalized vectors divided (NormalizedDotsFp), with the readers of
		   partial copies in two (SplitCopyReadersFp), and with that and values in the registers they
		   are copied to (JoinCopiesFp). Last, where values were packed tight into fewer registers
		   (FpTight) but up to LOOSE_REGS would do without, the cheapest of these as they lie; at
		   -O3 the walks take both, and get further with what lies loose. At -O1, -O2 and in -O3's second search (SearchLevelsFp)
		   with copies of what is read alone too (NarrowCopiesFp): in -O3's first the walks then as
		   often end dearer. Where the order kept has lookups ahead of a KIL they came after, all again with those kept
		   behind it (RsxFpKillFirst), taken where that costs no more: a discarded fragment then
		   reads no texture for them (on the hardware rarely worth a cycle of every fragment) */
		FpSaveState(&pre);
		FpTightUsed = 0;
		RsxFpKillFirst = 0;
		/* the two DP2s of a 2x2 matrix product in one unit from the start only where little else is
		   tried: with all of it, the walks get further from code found without that */
		RsxFpDotHalf1 = level < 3;
		for(m = 1; !G.failed; m++) {
			if(m > 11) {
				if(RsxFpKillFirst || !behind || bestCost < 0)
					break;
				FpLoadState(&best);
				if(FpLookupsAfterKill() >= behind)
					break;
				RsxFpKillFirst = 1;
				tie = 1;
				m = 1;
				FpLoadState(&pre);
			}
			if(m == 11) {
				if(!FpTightUsed || FpTightUsed > LOOSE_REGS)
					continue;
			} else if(level > 2 ? m == 10 : m > 1 && !SeldomRewrite(m, npre) && !(m == 10 && FpSecondSearch))
				continue;
			if(m == 2) {
				if(!regsCost)
					continue;
				FpLoadState(&pre);
			}
			like = m < 11 ? m : level > 2 ? bestLike : 0;
			if(m == 11)
				FpLoadState(&pre);
			if(like > 2) {
				int changed;

				FpLoadState(&pre);
				changed = like <= 4 ? ShareElementsFp(like) : like == 5 ? ScaleFactorsFp() :
						  like == 6 ? SwapConstCopiesFp() : like == 7 ? NormalizedDotsFp() :
						  like == 8 ? SplitCopyReadersFp() : like == 9 ? JoinCopiesFp(0) :
						  NarrowCopiesFp();
				if(like == 9 && changed)
					SplitCopyReadersFp();
				if(!changed)
					continue;
				DropDeadResultsFp();		/* the copies of inputs the joined ones read */
			}
			FpRegsFree = m == 1;
			FpNoTight = m == 11;
			FpPlainSearch = level < 3 && m > 1 && !(m == 10 && FpSecondSearch);
			cost = AllocateAndScheduleFp();
			FpPlainSearch = 0;
			FpRegsFree = FpNoTight = 0;
			if(m == 1 && cost >= 0 && !G.failed) {
				regsCost = FpCodeCost() - cost;
				cost += regsCost;
			}
			if(m == 11 && level > 2 && !G.failed && cost >= 0) {
				if(looseCost >= 0)
					FpFreeState(&loose);
				FpSaveState(&loose);
				looseCost = cost;
				loosePool = G.npool;
				continue;
			}
			if(G.failed || cost < 0 || (bestCost >= 0 && cost >= bestCost + tie))
				continue;
			tie = 0;
			if(bestCost >= 0)
				FpFreeState(&best);
			FpSaveState(&best);
			bestCost = cost;
			bestLike = like;
			bestPool = G.npool;
		}
		RsxFpKillFirst = 0;
		if(bestCost >= 0) {
			if(!G.failed) {
				/* once more, searched by other rules than the hardware's (for a dot product's w, beside a
				   TXP, for a w copied from an input): it takes other turns, and what it finds is kept
				   where that costs less by the real ones */
				FpLoadState(&pre);
				if(FpHasDot() && level >= 3) {
					RsxFpRenameForget();
					RsxFpStrict = RSX_FP_STRICT_TXP | RSX_FP_LOOSE_COPY_W;
					cost = AllocateAndScheduleFp();
					RsxFpStrict = 0;
					RsxFpRenameForget();
					if(!G.failed && cost >= 0 && (cost = FpCodeCost()) < bestCost) {
						FpFreeState(&best);
						FpSaveState(&best);
						bestCost = cost;
						bestPool = npool;
					}
				}
			}
			if(!G.failed) {
				bestCost = FinishSearchFp(&best, bestCost);
				if(looseCost >= 0 && !G.failed) {
					looseCost = FinishSearchFp(&loose, looseCost);
					if(!G.failed && looseCost < bestCost) {
						FpState t = best;

						best = loose;
						loose = t;
						bestCost = looseCost;
						bestPool = loosePool;
					}
				}
				FpLoadState(&best);
				G.npool = bestPool;
			}
			FpFreeState(&best);
		} else if(!G.failed)
			FpLoadState(&pre);
		if(looseCost >= 0)
			FpFreeState(&loose);
		FpFreeState(&pre);
		RsxFpDotHalf1 = 1;
		return bestCost;
	}
}

/*
 * Fragment programs: values computed again inside ifs and loops, and values a loop computes anew
 * each time round though they stay the same. Outside both, only what ReallocateTemps does not find
 * computed twice: read from a register with other values in it ("float3(17 + m, 20, 3 - m)"), with the
 * factors or terms swapped, with the other sign ("b - a" after "a - b"), or written on a condition
 * ("x < 0 ? -s : s", as in fmod()). Each element of each register gets the number of the value it
 * holds; the same operation on the same values gives the same number, and so does the same condition
 * over the same value before. An instruction in an if or a loop whose value one that ran before it
 * computed becomes a copy of that; one in a loop that reads only what was there before the loop goes
 * in front of it. Such values get a register of their own; ForwardMovesFp has their readers read it.
 */
enum { MAX_SHARE_LOOPS = 64 };
enum { SHARE_REGS = RSX_FP_WORK_TEMPS };		/* those registers end here (ReallocateTemps needs fewer after) */

enum { SHARE_STEPS = 2 };	/* outside ifs and loops a copy has to save so many instructions: a short value is as good
								   computed again in the vector instruction that needs it */
enum { SHARE_NEG = 1 << 29 };		/* a number with this: the value with the other sign */
enum { SHARE_CC = FP_LIVE_REGS };	/* the condition register, among the registers */

typedef struct ShareVal {
	int insn;			/* the instruction computing it */
	int level;			/* the loops around the place it is known from */
	int before;			/* moved in front of this loop instruction (-1: not) */
	int keep;			/* has a register of its own, */
	int start, end;		/* which holds it from start to end: */
	int reg, mask;		/* that and its elements (-1: none yet) */
	int with;			/* another read in one operand with it in front of a loop, so in the same register (itself: none) */
	int lazy;			/* a copy of a constant or an input: moved only with a reader */
	int num[4];			/* the numbers of its elements */
} ShareVal;

typedef struct ShareFrom {
	int type;				/* what an operand of an instruction moved in front of a loop reads there: RSX_FP_SRC_TEMP
							   or _INPUT, or -1: as it is, or the register of a value that goes there, too */
	int index, noPersp;
	unsigned char swz[4];
} ShareFrom;

typedef struct Share {
	int (*vn)[4];			/* the number of what each element holds, the condition register's as SHARE_CC */
	int next;				/* the next number */
	int *ofNum, *level;		/* by number: the ShareVal (-1: none), the loops around its place */
	int maxnum;
	ShareVal *val;
	int nval;
	int *copyOf;			/* by instruction: the ShareVal it copies (-1: none) */
	char *copyNeg;			/* with the other sign */
	int (*def)[4];			/* the instruction that computed what each element holds (of those ReallocateTemps
							   finds the same: the first; -1: none, or several) */
	int (*read)[3][4];		/* by instruction: those its sources read */
	int (*when)[4];			/* by instruction that writes on a condition: the numbers of what that tests, */
	int (*old)[4];			/* and of what the elements it writes held before */
	int *steps;				/* by instruction: how many go with it if it copies an earlier value */
	int *first;				/* by instruction: itself, or the first ReallocateTemps finds the same */
	char *mixed;			/* by instruction: ReallocateTemps leaves it (FpMixedValues) */
	int *valOf;				/* and the one it computes */
	ShareFrom (*from)[3];	/* by instruction moved in front of a loop */
	int loops[MAX_SHARE_LOOPS], nloops;	/* the loops around, */
	int ifs[MAX_SHARE_LOOPS];			/* and how many ifs are inside each */
	int nif;
	int straight;			/* outside ifs and loops too */
} Share;

static int ShareNumber(Share *S, int level)
{
	if(S->next == S->maxnum) {
		S->maxnum = S->maxnum * 2;
		S->ofNum = (int *) realloc(S->ofNum, S->maxnum * sizeof(int));
		S->level = (int *) realloc(S->level, S->maxnum * sizeof(int));
	}
	S->ofNum[S->next] = -1;
	S->level[S->next] = level;
	return S->next++;
}

/* The elements written from a to b hold values not known. */
static void ShareForget(Share *S, int a, int b)
{
	int i, c;

	for(i = a; i < b; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if(in->flow || in->op == RSX_FP_KIL)
			continue;
		for(c = 0; c < 4; c++) {
			if(((in->mask >> c) & 1) && in->ccUpdate)
				S->vn[SHARE_CC][c] = ShareNumber(S, S->nloops);
			if(((in->mask >> c) & 1) && in->dst != RSX_FP_NO_DST)
				S->vn[in->dst][c] = ShareNumber(S, S->nloops);
		}
	}
}

/* The instructions computing what instruction i reads, and that it now holds the value of from (itself, or
   the one ReallocateTemps finds the same). */
static void ShareDefs(Share *S, int i, int from)
{
	const RsxFpInsn *in = &G.fucode[i];
	int c;

	for(c = 0; c < 4; c++)
		if((in->mask >> c) & 1)
			S->def[in->dst][c] = from;
}

static void ShareReads(Share *S, int i)
{
	const RsxFpInsn *in = &G.fucode[i];
	int k, p;

	for(k = 0; k < 3; k++)
		for(p = 0; p < 4; p++)
			S->read[i][k][p] = k < in->nsrc && in->src[k].type == RSX_FP_SRC_TEMP ? S->def[in->src[k].index][in->src[k].swz[p]] : -1;
}

/* Operations giving one value: computed again they never go with another element of a vector instruction. */
static int ShareScalar(int op)
{
	return op == RSX_FP_RCP || op == RSX_FP_RSQ || op == RSX_FP_EX2 || op == RSX_FP_LG2 || op == RSX_FP_SIN || op == RSX_FP_COS;
}

/*
 * Instruction i computes what the earlier one j did (sign -1: with the other sign). How many instructions
 * go when it copies that (at most SHARE_STEPS): itself and those before it only it needed, not counting
 * what ReallocateTemps shares anyway (0: all of it).
 */
static int ShareSteps(Share *S, int i, int j, int sign)
{
	const RsxFpInsn *a = &G.fucode[j], *b = &G.fucode[i];
	int k, p, q, n, from[12], nfrom = 0;

	if(sign > 0 && a->mask == b->mask && !S->mixed[i] && !S->mixed[j] && FpPureInsn(i) && FpPureInsn(j) &&
	   !memcmp(S->read[i], S->read[j], sizeof(S->read[i]))) {
		for(k = 0; k < b->nsrc && !memcmp(a->src[k].swz, b->src[k].swz, 4) && a->src[k].neg == b->src[k].neg; k++)
			;
		if(k == b->nsrc) {
			ShareDefs(S, i, S->first[j]);
			S->first[i] = S->first[j];
			return 0;
		}
	}
	n = ShareScalar(b->op) ? SHARE_STEPS : !(b->op == RSX_FP_MOV && b->src[0].type != RSX_FP_SRC_TEMP);
	for(k = 0; k < b->nsrc; k++)
		for(p = 0; p < 4; p++) {
			int d = S->read[i][k][p];

			if(d < 0 || !((RsxFpReadPositions(b->op, k, b->mask) >> p) & 1))
				continue;
			for(q = 0; q < nfrom && from[q] != d; q++)
				;
			if(q == nfrom) {
				from[nfrom++] = d;
				n += S->steps[d];
			}
		}
	return n < SHARE_STEPS ? n : SHARE_STEPS;		/* (all that matters) */
}

/* Arithmetic whose result depends on nothing but what it reads (and, written on a condition, on what that
   tests and on what was there). */
static int SharePure(const RsxFpInsn *in)
{
	return !in->flow && in->mask &&
		   in->op != RSX_FP_KIL && !IsFpLookup(in->op) && in->op != RSX_FP_DDX && in->op != RSX_FP_DDY;
}

/* What position p of instruction in's source k reads, as a number: a value's (num, of a temporary), its sign
   in *neg. Constants and inputs: as they are, no number (-1). */
static int ShareRead(const RsxFpSrc *s, int num, int *neg)
{
	*neg = s->neg;
	if(s->type != RSX_FP_SRC_TEMP)
		return -1;
	if(!s->abs && (num & SHARE_NEG))
		*neg = !*neg;
	return num & ~SHARE_NEG;
}

/*
 * Does source k of a read what source t of b does, signs aside? sign[]: for each element read, in order,
 * whether the signs differ (-1 after the last).
 */
static int ShareSameSource(const Share *S, const RsxFpInsn *a, const int (*num)[4], int k, const RsxFpInsn *b, int t, int *sign)
{
	const RsxFpSrc *x = &a->src[k], *y = &b->src[t];
	int pa = RsxFpReadPositions(a->op, k, a->mask), pb = RsxFpReadPositions(b->op, t, b->mask), p, q, e = 0, na, nb;

	if(x->type != y->type || x->abs != y->abs || x->cut != y->cut)
		return 0;
	if(x->type == RSX_FP_SRC_INPUT && (a->input != b->input || a->noPersp != b->noPersp))
		return 0;
	if(x->type == RSX_FP_SRC_CONST && a->constParam != b->constParam)
		return 0;
	for(p = q = 0; p < 4; p++) {
		if(!((pa >> p) & 1))
			continue;
		while(q < 4 && !((pb >> q) & 1))
			q++;
		if(q == 4)
			return 0;
		if(ShareRead(x, num[k][p], &na) != ShareRead(y, y->type == RSX_FP_SRC_TEMP ? S->vn[y->index][y->swz[q]] : -1, &nb))
			return 0;
		if(x->type == RSX_FP_SRC_CONST && a->constParam < 0) {
			if(memcmp(&a->constVal[x->swz[p]], &b->constVal[y->swz[q]], sizeof(float)))
				return 0;
		} else if(x->type != RSX_FP_SRC_TEMP && x->swz[p] != y->swz[q])
			return 0;
		sign[e++] = na != nb;
		q++;
	}
	while(e < 4)
		sign[e++] = -1;
	return 1;
}

/* Can instruction in compute its one element in another (FpMovableDef; also what it writes on a condition,
   which is copied there, and tests)? */
static int ShareMovable(const RsxFpInsn *in)
{
	RsxFpInsn t = *in;

	t.cond = RSX_FP_COND_TR;
	if(t.ccUpdate)
		t.ccUpdate = t.dst = 0;
	return FpMovableDef(&t);
}

/*
 * Does b compute what a did (1), or that with the other sign (-1)? The factors of a product and the terms
 * of a sum in either order; "x - y" is -(y - x), and "dot(x - y, x - y)" the same both ways.
 */
static int ShareSame(const Share *S, const RsxFpInsn *a, const int (*num)[4], const RsxFpInsn *b)
{
	int k, e, ea = 0, eb = 0, swap, flips, add = a->op == RSX_FP_ADD, mad = a->op == RSX_FP_MAD;
	int prod = a->op == RSX_FP_MUL || a->op == RSX_FP_DP2 || a->op == RSX_FP_DP3 || a->op == RSX_FP_DP4;

	if(a->op != b->op || a->nsrc != b->nsrc || a->prec != b->prec || a->fixedSrc != b->fixedSrc || a->sat != b->sat ||
	   a->scale != b->scale || a->bx2 != b->bx2 || a->halfOut != b->halfOut)
		return 0;
	if(a->mask != b->mask) {		/* one element, also elsewhere */
		if((a->mask & (a->mask - 1)) || (b->mask & (b->mask - 1)))
			return 0;
		while(!((a->mask >> ea) & 1))
			ea++;
		while(!((b->mask >> eb) & 1))
			eb++;
		if(!ShareMovable(a) || !ShareMovable(b) || !FpMovesElement(a, ea, eb))
			return 0;
	}
	flips = !a->prec && !a->fixedSrc && !a->bx2 && !a->src[0].cut && !a->src[1].cut && !a->src[2].cut;
	for(swap = 0; swap <= (add || mad || prod); swap++) {
		int sign[3][4], flip = -1;

		for(k = 0; k < a->nsrc; k++)
			if(!ShareSameSource(S, a, num, k, b, swap && k < 2 ? 1 - k : k, sign[k]))
				break;
		if(k < a->nsrc)
			continue;
		for(e = 0; e < 4 && sign[0][e] >= 0; e++) {
			int f = sign[0][e], other = add ? sign[1][e] : mad ? sign[2][e] : f;

			if(prod || mad)
				f ^= sign[1][e];
			if(prod)
				other = f;
			if(!(add || mad || prod))
				for(k = 1; k < a->nsrc; k++)
					other |= sign[k][e] > 0;
			if(f != other || (flip >= 0 && f != flip))
				break;
			flip = f;
		}
		for(k = 1; k < a->nsrc && !(add || mad || prod); k++)
			for(e = 0; e < 4; e++)
				if(sign[k][e] > 0)
					flip = 2;
		if(e < 4 && sign[0][e] >= 0)
			continue;
		if(flip == 1 && ((!add && !mad && !prod) || !flips || a->sat))
			continue;
		if(flip > 1)
			continue;
		return flip == 1 ? -1 : 1;
	}
	return 0;
}

/* Does b, which ShareSame finds the same as instruction a, also write where the same holds, over the same? */
static int ShareSameWhen(const Share *S, int a, const RsxFpInsn *b)
{
	const RsxFpInsn *x = &G.fucode[a];
	int c, e = 0;

	if(x->cond != b->cond)
		return 0;
	for(c = 0; c < 4 && b->cond != RSX_FP_COND_TR; c++) {
		if(!((b->mask >> c) & 1))
			continue;
		while(!((x->mask >> e) & 1))
			e++;
		if(S->when[a][e] != S->vn[SHARE_CC][b->ccSwz[c]] || S->old[a][e] != S->vn[b->dst][c])
			return 0;
		e++;
	}
	return 1;
}

/* Is element c of register r written from a to b? */
static int ShareWritten(int a, int b, int r, int c)
{
	for(; a < b; a++)
		if((FpWriteMask(a, r) >> c) & 1)
			return 1;
	return 0;
}

/*
 * Can source k of instruction in read its value in front of the loop at a, though the loop writes the
 * register it reads: where it was computed before ("MOV R1, f[TEX0]", copied again to R5 in the loop), if
 * that still holds it, or, a copy of an input, the input? Where, in *f.
 */
static int ShareElsewhere(const Share *S, const RsxFpInsn *in, int k, int a, ShareFrom *f)
{
	int pos = RsxFpReadPositions(in->op, k, in->mask), p, c, t, end, home = 1, input = 1, any = -1;
	ShareFrom o;

	f->type = o.type = -1;
	for(p = 0; p < 4; p++) {
		const RsxFpInsn *q;
		const ShareVal *x;
		int n;

		if(!((pos >> p) & 1))
			continue;
		n = S->vn[in->src[k].index][in->src[k].swz[p]];
		if((n & SHARE_NEG) || S->ofNum[n] < 0)
			return 0;
		x = &S->val[S->ofNum[n]];
		q = &G.fucode[x->insn];
		if(x->before >= 0 || x->insn >= a || q->ccUpdate || q->dst == RSX_FP_NO_DST)
			return 0;
		for(c = 0; c < 4 && (!((q->mask >> c) & 1) || x->num[c] != n); c++)
			;
		if(c == 4)
			return 0;
		/* (written behind a, in a loop around that began after the value was computed: gone the next time round) */
		end = a;
		for(t = 0; t < S->nloops && end == a; t++)
			if(S->loops[t] > x->insn && S->loops[t] < a)
				end = G.fucode[S->loops[t]].endTarget;
		if((any >= 0 && f->index != q->dst) || ShareWritten(x->insn + 1, end, q->dst, c))
			home = 0;
		f->index = q->dst;
		f->swz[p] = (unsigned char) c;
		if(!x->lazy || q->src[0].type != RSX_FP_SRC_INPUT || q->prec || q->sat || q->scale || q->bx2 ||
		   q->src[0].neg || q->src[0].abs || (any >= 0 && (o.index != q->input || o.noPersp != q->noPersp)))
			input = 0;
		o.index = q->input;
		o.noPersp = q->noPersp;
		o.swz[p] = q->src[0].swz[c];
		any = p;
	}
	if(any < 0)
		return 0;
	if(!home) {
		if(!input || in->op == RSX_FP_DIV || in->op == RSX_FP_DIVSQ || in->prec == 2 || !FpSourceMayReadInput(in->op, k, o.index))
			return 0;
		for(t = 0; t < in->nsrc; t++)
			if(in->src[t].type == RSX_FP_SRC_INPUT && (in->input != o.index || in->noPersp != o.noPersp))
				return 0;
		*f = o;
	}
	f->type = home ? RSX_FP_SRC_TEMP : RSX_FP_SRC_INPUT;
	for(p = 0; p < 4; p++)
		if(!((pos >> p) & 1))
			f->swz[p] = f->swz[any];
	return 1;
}

/* The outermost loop instruction i can go in front of (index in S->loops, -1: none). What it reads is there before the loop, or goes there too. */
static int ShareLoop(Share *S, int i)
{
	const RsxFpInsn *in = &G.fucode[i];
	const ShareVal *x;
	int l, k, p, n;

	for(l = 0; l < S->nloops; l++) {
		int a = S->loops[l], b = G.fucode[a].endTarget;

		for(k = l; k < S->nloops && !S->ifs[k]; k++)
			;
		if(k < S->nloops)
			continue;			/* only where some condition holds */
		for(k = 0; k < in->nsrc; k++) {
			int pos = RsxFpReadPositions(in->op, k, in->mask), with = 0, without = 0;

			S->from[i][k].type = -1;
			if(in->src[k].type != RSX_FP_SRC_TEMP)
				continue;
			for(p = 0; p < 4; p++) {
				if(!((pos >> p) & 1))
					continue;
				n = S->vn[in->src[k].index][in->src[k].swz[p]];
				if(n & SHARE_NEG)
					break;
				x = S->ofNum[n] >= 0 ? &S->val[S->ofNum[n]] : NULL;
				if(x && x->before >= 0) {		/* in front of a loop itself */
					if(x->before > a)
						break;
					with = 1;
				} else if(x && x->insn >= a) {	/* (computed in the loop) */
					if(!x->lazy)
						break;
					with = 1;
				} else if((!x && S->level[n] > l) || ShareWritten(a, b, in->src[k].index, in->src[k].swz[p]))
					break;
				else
					without = 1;
			}
			/* (one operand cannot read the register of a value that goes there and another one: planned
			   and given up later, what it reads would stay in the loop with it) */
			if(p == 4 && with && without)
				break;
			if(p < 4) {
				int t;

				if(!ShareElsewhere(S, in, k, a, &S->from[i][k]))
					break;
				/* (an instruction reads one input) */
				for(t = 0; t < k && S->from[i][k].type == RSX_FP_SRC_INPUT; t++)
					if(S->from[i][t].type == RSX_FP_SRC_INPUT &&
					   (S->from[i][t].index != S->from[i][k].index || S->from[i][t].noPersp != S->from[i][k].noPersp))
						break;
				if(t < k && S->from[i][k].type == RSX_FP_SRC_INPUT)
					break;
			}
		}
		if(k == in->nsrc)
			return l;
	}
	return -1;
}

/* Instructions a to b, one after the other, with what the ifs and loops in them hold. avail: the values
   computed on every way to here. num: the numbers each instruction reads. */
static void ShareBlock(Share *S, int a, int b, int (*num)[3][4], int *avail, int navail)
{
	int i, j, k, c, p, v, is = 0, when, to;

	for(i = a; i < b; i++) {
		RsxFpInsn *in = &G.fucode[i];

		if(in->flow) {
			if(in->op == RSX_FP_IFE || in->op == RSX_FP_LOOP || in->op == RSX_FP_REP) {
				int (*was)[4] = (int (*)[4]) malloc((FP_LIVE_REGS + 1) * sizeof(*was));
				int end = in->endTarget, mid = in->elseTarget >= 0 && in->elseTarget < end ? in->elseTarget : end;

				if(S->nloops == MAX_SHARE_LOOPS) {
					;			/* (no deeper: what is in there stays as it is) */
				} else if(in->op != RSX_FP_IFE) {
					S->loops[S->nloops] = i;
					S->ifs[S->nloops++] = 0;
					ShareForget(S, i + 1, end);
					ShareBlock(S, i + 1, end, num, avail, navail);
					S->nloops--;
				} else {
					if(S->nloops)
						S->ifs[S->nloops - 1]++;
					S->nif++;
					memcpy(was, S->vn, (FP_LIVE_REGS + 1) * sizeof(*was));
					ShareBlock(S, i + 1, mid, num, avail, navail);
					memcpy(S->vn, was, (FP_LIVE_REGS + 1) * sizeof(*was));
					ShareBlock(S, mid, end, num, avail, navail);
					memcpy(S->vn, was, (FP_LIVE_REGS + 1) * sizeof(*was));
					S->nif--;
					if(S->nloops)
						S->ifs[S->nloops - 1]--;
				}
				ShareForget(S, i + 1, end);
				free(was);
				i = end - 1;
			}
			continue;
		}
		if(in->op == RSX_FP_KIL)
			continue;
		ShareReads(S, i);
		when = in->cond != RSX_FP_COND_TR;
		if(in->dst != RSX_FP_NO_DST)
			ShareDefs(S, i, i);
		if(!SharePure(in) || (when && in->ccUpdate) || (in->ccUpdate && in->dst != RSX_FP_NO_DST)) {
			ShareForget(S, i, i + 1);
			continue;
		}
		to = in->ccUpdate ? SHARE_CC : in->dst;
		/* a plain copy: the value itself */
		if(in->op == RSX_FP_MOV && in->src[0].type == RSX_FP_SRC_TEMP && !in->prec && !in->sat && !in->scale &&
		   !in->bx2 && !in->src[0].neg && !in->src[0].abs && !in->src[0].cut && !when) {
			int n[4];

			for(c = 0; c < 4; c++)
				n[c] = S->vn[in->src[0].index][in->src[0].swz[c]];
			for(c = 0; c < 4; c++)
				if((in->mask >> c) & 1) {
					S->vn[to][c] = n[c];
					if(to != SHARE_CC)
						S->def[to][c] = S->read[i][0][c];
				}
			continue;
		}
		for(j = navail - 1; j >= 0; j--)
			if((in->ccUpdate || !G.fucode[S->val[avail[j]].insn].ccUpdate) &&
			   (is = ShareSame(S, &G.fucode[S->val[avail[j]].insn], (const int (*)[4]) num[S->val[avail[j]].insn], in)) &&
			   (is > 0 || !when) && ShareSameWhen(S, S->val[avail[j]].insn, in))
				break;
		if(j >= 0) {
			ShareVal *x = &S->val[v = avail[j]];
			int e = 0;

			for(c = 0; c < 4; c++) {
				if(!((in->mask >> c) & 1))
					continue;
				while(!((G.fucode[x->insn].mask >> e) & 1))
					e++;
				S->vn[to][c] = x->num[e++] ^ (is < 0 ? SHARE_NEG : 0);
			}
			if(in->ccUpdate)
				continue;
			/* (with one written on a condition goes at least what was there before) */
			S->steps[i] = when ? SHARE_STEPS : ShareSteps(S, i, x->insn, is);
			if(S->nloops || S->nif ? !x->lazy || x->before >= 0 : S->straight && !x->lazy && S->steps[i] >= SHARE_STEPS) {
				S->copyOf[i] = v;
				S->copyNeg[i] = is < 0;
			}
			continue;
		}
		v = S->nval++;
		{
			ShareVal *x = &S->val[v];
			int l = -1;

			memset(x, 0, sizeof(*x));
			x->insn = x->start = x->end = i;
			x->before = -1;
			x->lazy = in->op == RSX_FP_MOV && in->src[0].type != RSX_FP_SRC_TEMP && !when;
			x->level = S->nloops;
			for(k = 0; k < in->nsrc; k++)
				for(p = 0; p < 4; p++)
					num[i][k][p] = in->src[k].type == RSX_FP_SRC_TEMP ? S->vn[in->src[k].index][in->src[k].swz[p]] : -1;
			for(c = 0; c < 4 && when; c++)
				if((in->mask >> c) & 1) {
					S->when[i][c] = S->vn[SHARE_CC][in->ccSwz[c]];
					S->old[i][c] = S->vn[to][c];
				}
			if(S->nloops && !x->lazy && !when && to != SHARE_CC && !((G.reserved >> to) & 1))
				l = ShareLoop(S, i);
			if(l >= 0) {
				x->before = S->loops[l];
				x->start = S->loops[l];
				x->level = l;
				S->copyOf[i] = v;
				/* what it reads: copies of constants and inputs go with it */
				for(k = 0; k < in->nsrc; k++) {
					int pos = RsxFpReadPositions(in->op, k, in->mask);

					for(p = 0; p < 4; p++) {
						ShareVal *y;

						if(!((pos >> p) & 1) || num[i][k][p] < 0 || S->ofNum[num[i][k][p] & ~SHARE_NEG] < 0)
							continue;
						y = &S->val[S->ofNum[num[i][k][p] & ~SHARE_NEG]];
						if(y->lazy && y->before < 0 && y->insn >= x->before) {
							y->before = y->start = x->before;
							S->copyOf[y->insn] = S->ofNum[num[i][k][p] & ~SHARE_NEG];
						}
					}
				}
			}
			if(to != SHARE_CC)
				S->valOf[i] = v;
			for(c = 0; c < 4; c++)
				if((in->mask >> c) & 1) {
					x->num[c] = S->vn[to][c] = ShareNumber(S, x->level);
					S->ofNum[x->num[c]] = v;
				}
			if(!when || !((G.reserved >> to) & 1))
				avail[navail++] = v;
		}
	}
}

/* The listing line of loop instruction at: flow instructions do not know theirs. From the first one after it
   that does, back over as many loops as begin before that. */
static int LoopLine(int at)
{
	int i, line, loops = 0;

	for(i = at; i < G.nfucode && G.fline[i] < 0; i++)
		loops += G.fucode[i].op == RSX_FP_LOOP || G.fucode[i].op == RSX_FP_REP;
	if(i == G.nfucode)
		return -1;
	for(line = G.fline[i] - 1; line >= 0; line--)
		if((!strncmp(G.lines[line], "LOOP", 4) || !strncmp(G.lines[line], "REP", 3)) && !--loops)
			break;
	return line;
}

/* Puts instruction in, with its listing line, before instruction at (after: behind the one before
   it, in the same if or loop). */
static void InsertFpInsn(int at, RsxFpInsn in, const char *text, int after)
{
	int t, line = after ? G.fline[at - 1] + 1 : LoopLine(at);
	char *l;

	NewFpInsn();
	memmove(&G.fucode[at + 1], &G.fucode[at], (size_t) (G.nfucode - 1 - at) * sizeof(RsxFpInsn));
	memmove(&G.fline[at + 1], &G.fline[at], (size_t) (G.nfucode - 1 - at) * sizeof(int));
	G.fucode[at] = in;
	Line(text);
	l = G.lines[G.nlines - 1];
	memmove(G.lines + line + 1, G.lines + line, (G.nlines - 1 - line) * sizeof(char *));
	G.lines[line] = l;
	for(t = 0; t < G.nfucode; t++) {
		if(t != at && G.fline[t] >= line)
			G.fline[t]++;
		if(G.fucode[t].flow) {
			G.fucode[t].elseTarget += G.fucode[t].elseTarget > at || (after && G.fucode[t].elseTarget == at);
			G.fucode[t].endTarget += G.fucode[t].endTarget > at || (after && G.fucode[t].endTarget == at);
		}
	}
	G.fline[at] = line;
	CountInsn();
}

/* "MOV dst.mask, reg", with the elements of reg in order (neg: "-reg"). */
static void ShareCopy(RsxFpInsn *cp, char *text, int dst, int mask, int reg, int from, int neg)
{
	int c, e = 0, last = 0;
	char m[8], swz[8];
	int k = 0;

	RsxFpInitInsn(cp);
	cp->op = RSX_FP_MOV;
	cp->dst = dst;
	cp->mask = mask;
	cp->nsrc = 1;
	cp->src[0].type = RSX_FP_SRC_TEMP;
	cp->src[0].index = reg;
	cp->src[0].neg = neg;
	while(!((from >> last) & 1))
		last++;
	for(c = 0; c < 4; c++) {
		if((mask >> c) & 1) {
			while(!((from >> e) & 1))
				e++;
			last = e++;
			m[k++] = "xyzw"[c];
		}
		cp->src[0].swz[c] = (unsigned char) last;
	}
	m[k] = '\0';
	SwizzleText(swz, cp->src[0].swz);
	sprintf(text, "MOV     R%d%s%s, %sR%d%s;", dst, k < 4 ? "." : "", k < 4 ? m : "", neg ? "-" : "", reg, swz);
}

static int FpFirstElement(int mask)
{
	int c = 0;

	while(!((mask >> c) & 1))
		c++;
	return c;
}

/* Has instruction in compute x where that is kept: in its register, one element also in another. */
static void ShareInto(RsxFpInsn *in, const ShareVal *x)
{
	int k, c = FpFirstElement(in->mask);

	for(k = 0; k < in->nsrc && in->mask != x->mask; k++)
		if(RsxFpReadPositions(in->op, k, 1 << c) == 1 << c)
			memset(in->src[k].swz, in->src[k].swz[c], sizeof(in->src[k].swz));
	in->mask = x->mask;
	in->dst = x->reg;
	in->kept = 1;
}

/* Value x is read at instruction i: it is kept up to there, or to the end of a loop around that it was there before. */
static void ShareReadAt(ShareVal *x, int i)
{
	int f;

	if(i > x->end)
		x->end = i;
	for(f = x->start; f < i; f++)
		if((G.fucode[f].op == RSX_FP_LOOP || G.fucode[f].op == RSX_FP_REP) && G.fucode[f].flow &&
		   G.fucode[f].endTarget > x->end && i < G.fucode[f].endTarget)
			x->end = G.fucode[f].endTarget;
}

/* Does anything read an element instruction i writes (lo: what is live behind each instruction)? */
static int ShareLive(const unsigned long long *lo, int i)
{
	const RsxFpInsn *in = &G.fucode[i];
	int c;

	for(c = 0; c < 4; c++)
		if(((in->mask >> c) & 1) && FP_LIVE_BIT(lo + (size_t) i * FP_LIVE_WORDS, in->dst * 4 + c))
			return 1;
	return 0;
}

/*
 * Which values need their register, and how long: of a chain of steps computed twice only the last
 * copy is read, the others go. Those stay as they are (DropDeadResultsFp drops them), so that they are
 * right whatever else keeps its place. A value with copies is needed where it is computed even if nothing
 * reads it there (of an unrolled loop's rounds, each computing it, only the last one's is read).
 */
static void ShareNeeded(Share *S, int (*num)[3][4])
{
	int n = G.nfucode, i, k, p, u, v, more;
	size_t size = ((size_t) n + 1) * FP_LIVE_WORDS * sizeof(unsigned long long);
	unsigned long long *lv = (unsigned long long *) malloc(size), *lo = (unsigned long long *) malloc(size);
	int *nsrc = (int *) malloc((n + 1) * 3 * sizeof(int)), *cond = nsrc + n + 1, *needed = cond + n + 1;

	for(i = 0; i < n; i++) {
		nsrc[i] = G.fucode[i].nsrc;
		cond[i] = G.fucode[i].cond;
		needed[i] = 0;
		if(S->copyOf[i] >= 0) {
			G.fucode[i].nsrc = 0;		/* reads its value, nothing else */
			G.fucode[i].cond = RSX_FP_COND_TR;
		}
	}
	do {
		FpUsefulLiveness(lv, lo, needed);
		for(i = more = 0; i < n; i++) {
			if((v = S->copyOf[i]) < 0 || S->val[v].before >= 0 || needed[u = S->val[v].insn] || !ShareLive(lo, i))
				continue;
			needed[u] = G.fucode[u].mask;
			more |= !ShareLive(lo, u);
		}
	} while(more);
	for(i = 0; i < n; i++) {
		G.fucode[i].nsrc = nsrc[i];
		G.fucode[i].cond = cond[i];
	}
	for(v = 0; v < S->nval; v++) {
		S->val[v].keep = 0;
		S->val[v].end = S->val[v].start;
	}
	for(i = 0; i < n; i++) {
		ShareVal *x;

		if((v = S->copyOf[i]) < 0)
			continue;
		if(!ShareLive(lo, i)) {
			S->copyOf[i] = -1;
			continue;
		}
		x = &S->val[v];
		x->keep = 1;
		ShareReadAt(x, i);
	}
	/* what is computed in front of a loop reads others there */
	for(v = S->nval - 1; v >= 0; v--) {
		const ShareVal *x = &S->val[v];
		const RsxFpInsn *in = &G.fucode[x->insn];

		if(!x->keep || x->before < 0)
			continue;
		for(k = 0; k < in->nsrc; k++)
			for(p = 0; p < 4; p++) {
				u = num[x->insn][k][p] >= 0 ? S->ofNum[num[x->insn][k][p] & ~SHARE_NEG] : -1;
				if(u < 0 || !((RsxFpReadPositions(in->op, k, in->mask) >> p) & 1) || S->val[u].before < 0)
					continue;
				S->val[u].keep = 1;
				ShareReadAt(&S->val[u], x->before);
			}
	}
	free(lv);
	free(lo);
	free(nsrc);
}

/* The one that stands for all read together with v. */
static int ShareGroup(const Share *S, int v)
{
	while(S->val[v].with != v)
		v = S->val[v].with;
	return v;
}

/* The value position p of source k of x reads that goes in front of a loop too (-1: none, or it does not). */
static int ShareMoved(const Share *S, const ShareVal *x, int (*num)[3][4], int k, int p)
{
	const RsxFpInsn *in = &G.fucode[x->insn];
	int u;

	if(in->src[k].type != RSX_FP_SRC_TEMP || !((RsxFpReadPositions(in->op, k, in->mask) >> p) & 1) || num[x->insn][k][p] < 0)
		return -1;
	u = S->ofNum[num[x->insn][k][p] & ~SHARE_NEG];
	return u >= 0 && S->val[u].before >= 0 ? u : -1;
}

/* The elements of register r other values hold while x needs its own. */
static int ShareHeld(const Share *S, const ShareVal *x, int r)
{
	int u, held = 0;

	for(u = 0; u < S->nval; u++) {
		const ShareVal *y = &S->val[u];

		if(y != x && y->keep && y->reg == r && y->start <= x->end && x->start <= y->end)
			held |= y->mask;
	}
	return held;
}

/* Values that are computed one by one, but read as one vector in front of a loop ("RCP R1.x, R0.x; RCP R1.y,
   R0.y; MUL R2, R3, R1"): a register with room for all of them (those of group g), from first on. */
static void ShareGroupRegister(Share *S, int g, int first)
{
	int r, u;

	for(r = first; r < SHARE_REGS; r++) {
		for(u = 0; u < S->nval; u++) {
			ShareVal *x = &S->val[u];

			if(!x->keep || ShareGroup(S, u) != g)
				continue;
			x->mask = G.fucode[x->insn].mask;
			if(ShareHeld(S, x, r) & x->mask)
				break;
			x->reg = r;
		}
		if(u == S->nval)
			return;
		for(u = 0; u < S->nval; u++)
			if(ShareGroup(S, u) == g)
				S->val[u].reg = -1;
	}
}

/* The pass, for code just generated: nothing in H registers yet. */
static void ShareInFlowFp(int straight)
{
	Share S;
	int n = G.nfucode, i, k, p, c, r, v, regs, first, *avail, *at;
	int (*num)[3][4];
	char text[96];

	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &G.fucode[i];

		if((G.fline[i] < 0 && !in->flow) || (!in->flow && in->dst != RSX_FP_NO_DST && (in->dstHalf || in->dst >= FP_LIVE_REGS)))
			return;
		for(k = 0; k < in->nsrc && !in->flow; k++)
			if(in->src[k].type == RSX_FP_SRC_TEMP && (in->src[k].half || in->src[k].index >= FP_LIVE_REGS))
				return;
	}
	memset(&S, 0, sizeof(S));
	S.straight = straight;
	S.maxnum = 4 * (FP_LIVE_REGS + 1) + 4 * n + 64;
	S.vn = (int (*)[4]) malloc((FP_LIVE_REGS + 1) * sizeof(*S.vn));
	S.ofNum = (int *) malloc(S.maxnum * sizeof(int));
	S.level = (int *) malloc(S.maxnum * sizeof(int));
	S.val = (ShareVal *) malloc((n + 1) * sizeof(ShareVal));
	S.copyOf = (int *) malloc((n + 1) * sizeof(int));
	S.copyNeg = (char *) calloc(n + 1, 1);
	S.def = (int (*)[4]) malloc(FP_LIVE_REGS * sizeof(*S.def));
	S.read = (int (*)[3][4]) malloc((n + 1) * sizeof(*S.read));
	S.when = (int (*)[4]) malloc((n + 1) * 2 * sizeof(*S.when));
	S.old = S.when + n + 1;
	S.steps = (int *) calloc(n + 1, sizeof(int));
	S.first = (int *) malloc((n + 1) * sizeof(int));
	S.mixed = (char *) calloc(n + 1, 1);
	FpMixedValues(S.mixed);
	S.valOf = (int *) malloc((n + 1) * sizeof(int));
	S.from = (ShareFrom (*)[3]) malloc((n + 1) * sizeof(*S.from));
	num = (int (*)[3][4]) malloc((n + 1) * sizeof(*num));
	avail = (int *) malloc((n + 1) * sizeof(int));
	at = (int *) malloc((n + 1) * sizeof(int));
	for(r = 0; r <= SHARE_CC; r++)
		for(c = 0; c < 4; c++)
			S.vn[r][c] = ShareNumber(&S, 0);
	for(r = 0; r < FP_LIVE_REGS; r++)
		for(c = 0; c < 4; c++)
			S.def[r][c] = -1;
	for(i = 0; i < n; i++) {
		S.copyOf[i] = S.valOf[i] = -1;
		S.first[i] = i;
	}
	ShareBlock(&S, 0, n, num, avail, 0);
	ShareNeeded(&S, num);
	/* registers for them: elements as computed, where no other value is held in that stretch */
	first = regs = FpTempsUsed();
	for(v = 0; v < S.nval; v++) {
		S.val[v].reg = -1;
		S.val[v].with = v;
	}
	for(v = 0; v < S.nval; v++)
		for(k = 0; k < G.fucode[S.val[v].insn].nsrc && S.val[v].keep && S.val[v].before >= 0; k++)
			for(p = 0, c = -1; p < 4; p++) {
				int u = ShareMoved(&S, &S.val[v], num, k, p);

				if(u >= 0 && c >= 0 && ShareGroup(&S, u) != ShareGroup(&S, c))
					S.val[ShareGroup(&S, u)].with = ShareGroup(&S, c);
				c = u >= 0 ? u : c;
			}
	for(v = 0; v < S.nval; v++) {
		ShareVal *x = &S.val[v];
		const RsxFpInsn *in = &G.fucode[x->insn];
		int m = in->mask, t, u, held, from = FpFirstElement(m);

		if(!x->keep)
			continue;
		for(u = 0; u < S.nval && (u == v || !S.val[u].keep || ShareGroup(&S, u) != ShareGroup(&S, v)); u++)
			;
		if(u < S.nval) {
			if(x->reg < 0)
				ShareGroupRegister(&S, ShareGroup(&S, v), first);
			r = x->reg < 0 ? SHARE_REGS : x->reg;
		} else
			/* its own element where that is free in one of them, else one alone in any */
			for(t = 0, r = first; t < 2; r++) {
				if(r >= SHARE_REGS) {
					if(t++ || !ShareMovable(in))
						break;
					r = first;
				}
				held = ShareHeld(&S, x, r);
				x->mask = m;
				for(c = 0; c < 4 && t && (x->mask & held); c++)
					if(!((held >> c) & 1) && FpMovesElement(in, from, c))
						x->mask = 1 << c;
				if(!(x->mask & held))
					break;
			}
		if(x->before >= 0)		/* not without what it reads: of one operand all, and from one register */
			for(k = 0; k < in->nsrc; k++) {
				int with = 0, without = 0, reg = -1;

				for(p = 0; p < 4; p++) {
					if(in->src[k].type != RSX_FP_SRC_TEMP || !((RsxFpReadPositions(in->op, k, m) >> p) & 1))
						continue;
					if((u = ShareMoved(&S, x, num, k, p)) < 0) {
						without = 1;
						continue;
					}
					if(!S.val[u].keep || (with && S.val[u].reg != reg))
						r = SHARE_REGS;
					reg = S.val[u].reg;
					with = 1;
				}
				if(with && without)
					r = SHARE_REGS;
			}
		if(r >= SHARE_REGS) {
			x->keep = 0;
			continue;
		}
		x->reg = r;
		if(r >= regs)
			regs = r + 1;
	}
	if(regs > first) {
		if(G.maxTemp < regs)
			G.maxTemp = regs;
		for(i = 0; i <= n; i++)
			at[i] = i;
		/* in front of the loops, in order */
		for(v = 0; v < S.nval; v++) {
			ShareVal *x = &S.val[v];
			RsxFpInsn in = G.fucode[at[x->insn]];
			int where;

			if(!x->keep || x->before < 0)
				continue;
			where = at[x->before];
			for(k = 0; k < in.nsrc; k++) {
				int pos = RsxFpReadPositions(in.op, k, in.mask), one = -1;

				if(in.src[k].type != RSX_FP_SRC_TEMP)
					continue;
				if(S.from[x->insn][k].type >= 0) {
					const ShareFrom *f = &S.from[x->insn][k];

					in.src[k].type = f->type;
					memcpy(in.src[k].swz, f->swz, 4);
					if(f->type == RSX_FP_SRC_TEMP) {
						in.src[k].index = f->index;
					} else {
						in.input = f->index;
						in.noPersp = f->noPersp;
					}
					continue;
				}
				for(p = 0; p < 4; p++) {
					int u = num[x->insn][k][p] >= 0 ? S.ofNum[num[x->insn][k][p] & ~SHARE_NEG] : -1;

					if(!((pos >> p) & 1) || u < 0 || !S.val[u].keep)
						continue;
					for(c = 0; c < 4 && (!((G.fucode[at[S.val[u].insn]].mask >> c) & 1) || S.val[u].num[c] != num[x->insn][k][p]); c++)
						;
					if(c < 4 && S.val[u].before >= 0) {
						in.src[k].index = S.val[u].reg;
						one = S.val[u].mask & (S.val[u].mask - 1) ? c : FpFirstElement(S.val[u].mask);
						in.src[k].swz[p] = (unsigned char) one;
					}
				}
				for(p = 0; p < 4 && one >= 0; p++)
					if(!((pos >> p) & 1))
						in.src[k].swz[p] = (unsigned char) one;
			}
			ShareInto(&in, x);
			InsertFpInsn(where, in, G.lines[G.fline[at[x->insn]]], 0);
			FpSetLineDst(where);
			for(k = 0; k < in.nsrc; k++)
				FpSetLineAnySrc(where, k);
			for(i = 0; i <= n; i++)
				at[i] += at[i] >= where;
		}
		for(i = 0; i < n; i++) {
			ShareVal *x;
			RsxFpInsn cp, *in = &G.fucode[at[i]];

			if(S.copyOf[i] >= 0 && S.val[S.copyOf[i]].keep) {		/* a copy of the value */
				x = &S.val[S.copyOf[i]];
				ShareCopy(&cp, text, in->dst, in->mask, x->reg, x->mask, S.copyNeg[i]);
				*in = cp;
				free(G.lines[G.fline[at[i]]]);
				G.lines[G.fline[at[i]]] = strdup(text);
			} else if(S.valOf[i] >= 0 && (x = &S.val[S.valOf[i]])->keep && x->before < 0) {	/* computed here */
				if(in->cond != RSX_FP_COND_TR) {		/* in part: copied from there */
					ShareCopy(&cp, text, x->reg, x->mask, in->dst, in->mask, 0);
				} else {
					ShareCopy(&cp, text, in->dst, in->mask, x->reg, x->mask, 0);
					ShareInto(in, x);
				}
				FpSetLineDst(at[i]);
				for(k = 0; k < in->nsrc; k++)
					FpSetLineAnySrc(at[i], k);
				InsertFpInsn(at[i] + 1, cp, text, 1);
				for(k = i + 1; k <= n; k++)
					at[k]++;
			}
		}
		ForwardMovesFp(0);
		DropDeadResultsFp();
	}
	free(S.vn); free(S.ofNum); free(S.level); free(S.val); free(S.copyOf); free(S.copyNeg); free(S.def); free(S.read); free(S.when); free(S.steps); free(S.first); free(S.mixed); free(S.valOf); free(S.from);
	free(num); free(avail); free(at);
}

/* The elements of its constant instruction in reads. */
static int FpConstMask(const RsxFpInsn *in)
{
	int k, p, m = 0;

	for(k = 0; k < in->nsrc; k++)
		for(p = 0; p < 4 && in->src[k].type == RSX_FP_SRC_CONST; p++)
			if((RsxFpReadPositions(in->op, k, in->op == RSX_FP_KIL ? 15 : in->mask) >> p) & 1)
				m |= 1 << in->src[k].swz[p];
	return m;
}

/* A register of the literal pool holding v in the elements mask: one that has them there, one no
   instruction reads any more (left[r]), or a new one. */
static int FpPoolRegister(const float *v, int mask, const char *left, int nleft)
{
	int r, c, n;

	for(r = 0; r < G.npool; r++) {
		for(c = 0; c < 4; c++)
			if(((mask >> c) & 1) && (c >= G.pool[r].n || memcmp(&G.pool[r].v[c], &v[c], sizeof(float))))
				break;
		if(c == 4)
			return r;
	}
	for(r = 0; r < nleft; r++) {
		if(!left[r])
			continue;
		for(n = 0; n < G.nfucode && G.fucode[n].poolReg != r + 1; n++)
			;
		if(n == G.nfucode)
			break;
	}
	if(r >= nleft) {
		if(G.npool == G.maxpool) {
			G.maxpool = G.maxpool ? G.maxpool * 2 : 16;
			G.pool = (PoolReg *) realloc(G.pool, G.maxpool * sizeof(PoolReg));
		}
		r = G.npool++;
	}
	memset(&G.pool[r], 0, sizeof(G.pool[r]));
	for(c = 0; c < 4; c++)
		if((mask >> c) & 1) {
			G.pool[r].v[c] = v[c];
			G.pool[r].n = c + 1;
		}
	return r;
}

/* Has instruction i read its literal from pool register r, which holds v: the elements it reads now
   to those with the same value of mask. */
static void FpMoveLiteral(int i, const float *v, int mask, int r)
{
	RsxFpInsn *in = &G.fucode[i];
	int k, p, c, was = FpConstMask(in);

	for(k = 0; k < in->nsrc; k++) {
		int any = -1;

		if(in->src[k].type != RSX_FP_SRC_CONST)
			continue;
		for(p = 0; p < 4; p++) {
			int e = in->src[k].swz[p];

			for(c = 0; c < 4 && !(((was >> e) & 1) && ((mask >> c) & 1) &&
								  !memcmp(&v[c], &in->constVal[e], sizeof(float))); c++)
				;
			in->src[k].swz[p] = (unsigned char) (c < 4 ? c : 255);
			if(c < 4)
				any = c;
		}
		for(p = 0; p < 4; p++)		/* (positions the operation does not read) */
			if(in->src[k].swz[p] == 255)
				in->src[k].swz[p] = (unsigned char) (any < 0 ? 0 : any);
	}
	in->poolReg = r + 1;
	memcpy(in->constVal, G.pool[r].v, sizeof(in->constVal));
	for(k = 0; k < in->nsrc; k++)
		if(in->src[k].type == RSX_FP_SRC_CONST && G.fline[i] >= 0)
			FpSetLineAnySrc(i, k);
}

/*
 * Fragment programs: the elements of literals read in one pass. The instructions on SCB of a pass read
 * one constant, those on SCT too: "MAD R0.xyz, R0, {2, 1}.x, -{2, 1}.y" and "MOV R0.w, {0.5}.x" do not go
 * together, "MOV R0.w, {0, 0, 0.5}.z" does. The pass model counts on the second wherever the values fit
 * (ConstClash), and here, in the final order, those it pairs (RsxFpConstPairs) get them so: two
 * literals one vector with the values of both, a literal beside a uniform the elements the uniform
 * does not read.
 */
static void PlaceLiteralsFp(void)
{
	int n = G.nfucode, a, b, i, j, c, e, m, npool = G.npool, *with = (int *) malloc((n + 1) * sizeof(int));
	char *left = (char *) calloc(npool + 1, 1);

	for(a = 0; a < n; a = b) {
		b = a + 1;
		if(G.fucode[a].flow)
			continue;
		for(; b < n && !G.fucode[b].flow && !FpJoins(b); b++)
			;
		RsxFpConstPairs(G.fucode, n, a, b, (unsigned long long) G.reserved, with);
		for(i = a; i < b; i++) {
			RsxFpInsn *x = &G.fucode[i], *y;
			float v[4];
			int mask, mx, my, r;

			if((j = with[i - a]) < 0)
				continue;
			y = &G.fucode[j];
			if(!x->poolReg) {			/* x: the literal, or one of two */
				RsxFpInsn *t = x;

				x = y;
				y = t;
			}
			if(!x->poolReg)
				continue;
			mx = FpConstMask(x);
			mask = my = FpConstMask(y);
			for(c = 0; c < 4; c++)		/* do they agree as they are? */
				if(((mx & my) >> c) & 1 && (!y->poolReg || memcmp(&x->constVal[c], &y->constVal[c], sizeof(float))))
					break;
			if(c == 4)
				continue;
			memcpy(v, y->constVal, sizeof(v));
			for(e = 0; e < 4; e++) {
				if(!((mx >> e) & 1))
					continue;
				for(c = 0; c < 4; c++)
					if(((mask >> c) & 1) && (y->poolReg || !((my >> c) & 1)) &&
					   !memcmp(&v[c], &x->constVal[e], sizeof(float)))
						break;
				if(c < 4)
					continue;
				for(c = 0; c < 4 && ((mask >> c) & 1); c++)
					;
				if(c == 4)
					break;
				v[c] = x->constVal[e];
				mask |= 1 << c;
			}
			if(e < 4)
				continue;				/* (no room: the model does not pair them) */
			if(!y->poolReg)
				mask &= ~my;
			for(m = 0; m < 2; m++)
				if((m ? y : x)->poolReg && (m ? y : x)->poolReg <= npool)
					left[(m ? y : x)->poolReg - 1] = 1;
			r = FpPoolRegister(v, mask, left, npool);
			FpMoveLiteral((int) (x - G.fucode), v, mask, r);
			if(y->poolReg)
				FpMoveLiteral((int) (y - G.fucode), v, mask, r);
		}
	}
	free(with);
	free(left);
}

/* Fragment programs: the pipeline at Cg->options.OptLevel, with the conditions loaded again where they
   still are and without: the reloads that go let the tests after them run sooner, but the condition
   register then holds the condition longer, which may keep the scheduler from an order it finds
   otherwise (the FXAA shaders: their conditional writes then wait for the end). The cheaper by the
   pass model. Returns its cost, or -1. */
static int SearchFp(void)
{
	FpState pre, with;
	int reused, cost, costWith;

	FpSaveState(&pre);
	reused = ReuseSavedCCFp();
	RsxFpLiteralsPlaced = 1;
	costWith = FpPipelineFp();
	if(reused && costWith >= 0 && !G.failed) {
		FpSaveState(&with);
		FpLoadState(&pre);
		RsxFpLiteralsPlaced = 1;
		cost = FpPipelineFp();
		if(G.failed || cost < 0 || costWith < cost)
			FpLoadState(&with);
		else
			costWith = cost;
		FpFreeState(&with);
	}
	FpFreeState(&pre);
	return costWith;
}

/* SearchFp, at -O3 then also as at -O2, taken where that is cheaper: the longer search takes other
   turns early, and now and then ends dearer. For the same reason then from other code for the same, plain,
   if any (PlainCodeFp). */
static void SearchLevelsFp(const FpState *plain)
{
	FpState start, best;
	PoolReg *pool = NULL;
	int level = Cg->options.OptLevel, cost, bestCost, npool = G.npool, nbest, t;

	if(level < 3) {
		SearchFp();
		return;
	}
	FpSaveState(&start);
	bestCost = SearchFp();
	for(t = 0; t < (plain ? 2 : 1) && bestCost >= 0 && !G.failed; t++) {
		FpSaveState(&best);
		nbest = G.npool;
		if(nbest > npool) {				/* literals the search added */
			pool = (PoolReg *) malloc((nbest - npool) * sizeof(PoolReg));
			memcpy(pool, G.pool + npool, (nbest - npool) * sizeof(PoolReg));
		}
		FpLoadState(t ? plain : &start);
		G.npool = npool;
		RsxFpRenameForget();
		if(!t) {
			Cg->options.OptLevel = 2;
			FpSecondSearch = 1;
		}
		cost = SearchFp();
		FpSecondSearch = 0;
		Cg->options.OptLevel = level;
		if(G.failed || cost < 0 || cost >= bestCost) {
			FpLoadState(&best);
			if(nbest > npool)			/* (the pool never shrinks: there is room) */
				memcpy(G.pool + npool, pool, (nbest - npool) * sizeof(PoolReg));
			G.npool = nbest;
			G.failed = 0;
		} else
			bestCost = cost;
		free(pool);
		pool = NULL;
		FpFreeState(&best);
	}
	FpFreeState(&start);
}

/*
 * "uv + float2(0, k * d.y)" and "uv - float2(0, k * d.y)": the constructor both read is computed
 * once, into a variable, as the reference compiler does. (ReallocateTemps finds an instruction
 * computed before, but not where its result lies in other elements, or in one register with
 * another element, here the 0.) The same for a constructor of quotients ("float2(1 / size.x,
 * 1 / size.y)" written out in a macro) and for a value computed from a lookup ("dot(tex2D(s,
 * uv + d).rgb, w)"), the largest expression first: what is read twice only inside it stays there.
 * Straight-line code only, outside branches and loops. Not a constructor whose elements are all
 * products: the readers' ADDs take those in as MADs.
 */
typedef struct CtorUse { expr **pe; int s, done, last;	/* last: the last use inside this one's expression */ } CtorUse;
enum { MAX_CTOR_USES = 1024 };

/* Do a and b compute the same value (from the same versions of variables)? */
static int SameValueExpr(expr *a, expr *b)
{
	VarInfo *u, *v;
	float va[MAX_ELEMS], vb[MAX_ELEMS];
	int n;

	if(!a || !b)
		return a == b;
	a = Unsubst(a);				/* two calls' parameters may stand for one value */
	b = Unsubst(b);
	u = PlainRef(a);
	v = PlainRef(b);
	if(u || v)
		return u && v && Resolve(u) == Resolve(v);
	/* constants by value: "d[1]" and "d[0] + 2 * d[1]" */
	if(a->common.type && b->common.type && GetBase(a->common.type) == GetBase(b->common.type) &&
	   TypeLen(a->common.type) == TypeLen(b->common.type) && (n = ConstEval(a, va)) > 0)
		return ConstEval(b, vb) == n && !memcmp(va, vb, n * sizeof(float));
	if(a->common.kind != b->common.kind || GetBase(a->common.type) != GetBase(b->common.type))
		return 0;
	switch(a->common.kind) {
	case UNARY_N:
		return a->un.op == b->un.op && a->un.subop == b->un.subop && SameValueExpr(a->un.arg, b->un.arg);
	case BINARY_N:
		return a->bin.op == b->bin.op && a->bin.subop == b->bin.subop && SameValueExpr(a->bin.left, b->bin.left) &&
			   SameValueExpr(a->bin.right, b->bin.right);
	case TRINARY_N:
		return a->tri.op == b->tri.op && a->tri.subop == b->tri.subop && SameValueExpr(a->tri.arg1, b->tri.arg1) &&
			   SameValueExpr(a->tri.arg2, b->tri.arg2) && SameValueExpr(a->tri.arg3, b->tri.arg3);
	default:
		return SameExpr(a, b);
	}
}

/* SameValueLater, also of the values variables in e stand for, and of locals written more than once
   (in an if and its else), all before s. Outside loops only. */
static int SameSubstLater(expr *e, int s)
{
	expr *x, *l;
	VarInfo *y;
	float val[MAX_ELEMS];

	if(!e)
		return 1;
	x = Unsubst(e);
	if(x != e)
		return SameSubstLater(x, s);
	if(e->common.type && ConstEval(e, val) > 0)
		return 1;
	if((y = PlainRef(e)) != NULL && (y = Resolve(y))->cls == VC_LOCAL && y->defs > 1 && y->lastDef < s)
		return 1;
	if(PlainRef(e) || e->common.kind == CONST_N)
		return SameValueLater(e, s);
	switch(e->common.kind) {
	case UNARY_N:
		return SameSubstLater(e->un.arg, s);
	case BINARY_N:
		if(e->bin.op == FUN_CALL_OP || e->bin.op == FUN_BUILTIN_OP) {
			for(l = e->bin.right; l; l = l->bin.right)
				if(l->common.kind != BINARY_N || !SameSubstLater(l->bin.left, s))
					return 0;
			return 1;
		}
		if(IsAssignOp(e->bin.op) || e->bin.op == ARRAY_INDEX_OP || e->bin.op == MEMBER_SELECTOR_OP)
			return 0;
		return SameSubstLater(e->bin.left, s) && SameSubstLater(e->bin.right, s);
	case TRINARY_N:
		return !IsCondAssignOp(e->tri.op) && SameSubstLater(e->tri.arg1, s) && SameSubstLater(e->tri.arg2, s) &&
			   SameSubstLater(e->tri.arg3, s);
	default:
		return 0;
	}
}

/* Is e a constructor worth a variable where it is read twice: elements to be brought together,
   with something computed or a constant among them? */
static int CtorToShare(expr *e)
{
	expr *l, *x;
	float val[MAX_ELEMS];
	int n = 0, consts = 0, ops = 0, muls = 0;

	if(e->common.kind != UNARY_N || e->un.op != VECTOR_V_OP || TypeLen(e->common.type) < 2 ||
	   TypeLen(e->common.type) > 4 || !IsFloatLikeBase(GetBase(e->common.type)))
		return 0;
	for(l = e->un.arg; l; l = l->bin.right) {
		x = l->bin.left;
		n++;
		if(ConstEval(x, val) > 0) {
			consts++;
		} else if(IsOpNode(IsFixedCut(x) ? x->un.arg : x)) {
			ops++;
			muls += IsMul(x);
		}
	}
	return consts < n && (ops || consts) && muls < n;
}

/* Is e a constructor with a quotient among its elements ("float2(1 / size.x, 1 / size.y)")?
   Worth a variable wherever it is read: divided again, the results lie in other elements, and
   nothing computed from them is found to be the same. */
static int CtorOfQuotients(expr *e)
{
	expr *l, *x;

	if(e->common.kind != UNARY_N || e->un.op != VECTOR_V_OP || TypeLen(e->common.type) < 2 ||
	   TypeLen(e->common.type) > 4 || !IsFloatLikeBase(GetBase(e->common.type)))
		return 0;
	for(l = e->un.arg; l; l = l->bin.right) {
		x = Unsubst(l->bin.left);
		if(x->common.kind == BINARY_N && (x->bin.op == DIV_OP || x->bin.op == DIV_SV_OP || x->bin.op == DIV_V_OP))
			return 1;
	}
	return 0;
}

/* Does e hold a texture lookup? */
static int HoldsLookup(expr *e)
{
	if(!e)
		return 0;
	switch(e->common.kind) {
	case UNARY_N:
		return HoldsLookup(e->un.arg);
	case BINARY_N:
		return IsTexLookup(e) || HoldsLookup(e->bin.left) || HoldsLookup(e->bin.right);
	case TRINARY_N:
		return HoldsLookup(e->tri.arg1) || HoldsLookup(e->tri.arg2) || HoldsLookup(e->tri.arg3);
	default:
		return 0;
	}
}

/* Is e a value computed from a lookup, or one? Computed again it costs the lookup again. */
static int LookupValue(expr *e)
{
	return e->common.kind == BINARY_N && !IsAssignOp(e->bin.op) && e->bin.op != FUN_ARG_OP && e->bin.op != EXPR_LIST_OP &&
		   e->common.type && IsFloatLikeBase(GetBase(e->common.type)) && TypeLen(e->common.type) <= 4 && HoldsLookup(e);
}

/* The values of *pe that may be shared, each before those inside it. Constructors: terms of a sum,
   lookups' coordinates and what a variable is assigned (term: *pe is one). Read otherwise, by
   elements or as a factor, they often join what reads them. */
static void FindCtors(expr **pe, int s, int term, CtorUse *use, int *n)
{
	expr *e = *pe;
	int sub, me = -1;

	if(!e || PlainRef(e))
		return;
	if(*n < MAX_CTOR_USES && ((term && CtorToShare(e)) || CtorOfQuotients(e) || LookupValue(e))) {
		me = (*n)++;
		use[me].pe = pe;
		use[me].s = s;
		use[me].done = 0;
	}
	switch(e->common.kind) {
	case UNARY_N:
		FindCtors(&e->un.arg, s, 0, use, n);
		break;
	case BINARY_N:
		if(e->bin.op == MEMBER_SELECTOR_OP)
			break;
		if(e->bin.op == FUN_BUILTIN_OP || e->bin.op == FUN_CALL_OP) {
			sub = IsTexLookup(e);
			for(e = e->bin.right; e; e = e->bin.right)
				FindCtors(&e->bin.left, s, sub, use, n);
			break;
		}
		if(!IsAssignOp(e->bin.op))
			FindCtors(&e->bin.left, s, IsAddSub(e, &sub), use, n);
		FindCtors(&e->bin.right, s, IsAddSub(e, &sub) || (e->bin.op == ASSIGN_V_OP && PlainRef(e->bin.left) &&
				  Resolve(PlainRef(e->bin.left))->cls == VC_LOCAL), use, n);
		break;
	case TRINARY_N:
		if(!IsCondAssignOp(e->tri.op))
			FindCtors(&e->tri.arg1, s, 0, use, n);
		FindCtors(&e->tri.arg2, s, 0, use, n);
		FindCtors(&e->tri.arg3, s, 0, use, n);
		break;
	default:
		break;
	}
	if(me >= 0)
		use[me].last = *n - 1;
}

/* Puts st before statement s. */
static void InsertStatement(stmt *st, int s)
{
	int i, n = G.nstmts;

	G.removed = (char *) realloc(G.removed, n + 2);
	AddCollected(st, SK_STMT, 0, 0);
	memmove(G.stmts + s + 1, G.stmts + s, (n - s) * sizeof(stmt *));
	memmove(G.info + s + 1, G.info + s, (n - s) * sizeof(StmtInfo));
	memmove(G.removed + s + 1, G.removed + s, n - s);
	G.stmts[s] = st;
	memset(&G.info[s], 0, sizeof(StmtInfo));
	G.info[s].kind = SK_STMT;
	G.info[s].flow = FL_NONE;
	G.removed[s] = G.removed[n + 1] = 0;
	for(i = 0; i < G.nloops; i++) {
		G.loops[i].top += G.loops[i].top >= s;
		G.loops[i].bottom += G.loops[i].bottom >= s;
	}
}

static void ShareCtorsFp(Scope *scope)
{
	CtorUse *use = (CtorUse *) malloc(MAX_CTOR_USES * sizeof(CtorUse));
	Symbol *sym;
	expr *e;
	int n = 0, i, j, k, s, nvars = 0;

	for(s = 0; s < G.nstmts; s++)
		if(!G.removed[s] && G.info[s].kind == SK_STMT && G.info[s].depth == 0 && G.stmts[s]->commonst.kind == EXPR_STMT)
			FindCtors(&G.stmts[s]->exprst.exp, s, 0, use, &n);
	if(n > 1)
		CountRefs();
	for(i = 0; i < n; i++) {
		if(use[i].done)
			continue;
		e = *use[i].pe;
		sym = NULL;
		s = use[i].s;
		for(j = i + 1; j < n; j++) {
			if(use[j].done || *use[j].pe == e || !SameValueExpr(e, *use[j].pe))
				continue;
			if(!sym) {
				if(!SameSubstLater(e, s))
					break;
				sym = DefineVar(G.loc, scope, GetNumberedAtom("$ctor", ++nvars, 4, '\0'), e->common.type);
			}
			*use[j].pe = GenSymb(sym);
			for(k = j; k <= use[j].last; k++)
				use[k].done = 1;
		}
		if(!sym)
			continue;
		*use[i].pe = GenSymb(sym);
		InsertStatement(CopyStmt(&G.stmts[s]->commonst.loc, GenSymb(sym), e), s);
		for(k = 0; k < n; k++)
			use[k].s += use[k].s >= s && (k < i || k > use[i].last);
		CountRefs();
	}
	free(use);
}

void RsxCodegenReset(void)
{
	pureUntil = pureLastRead = -1;
	recipReads = fwdBad = foldedZero = foldDef = 0;
	recipDiv = NULL;
	foldStmt = -1;
	copyHalfOk = 0;
	dynScope = NULL;
	dynTemps = 0;
	localArrays = NULL;
	splitNested = 0;
	wholeStructs = NULL;
	usesFixedCuts = fixedCutsMoved = 0;
	writtenUniforms = NULL;
	nUsedSamplers = 0;
	writeCounts = NULL;
	nwriteCounts = maxwriteCounts = 0;
	FpOutputsWhole = VpViewBase = FpReallocKept = FpSchedRule = 0;
	FpCoRead = FpCoWindow = FpCoHalves = FpElementLives = 0;
	FpNoTight = FpTightUsed = FpTight = 0;
	FpTightLive = NULL;
	FpTightLives = FpTightSeen = 0;
	FpHalfReadsMoved = FpHalfReads = 0;
	FpOrderOnly = FpOrderKept = -1;
	fpUseful = NULL;
	FpNoColorH0 = FpColorH0Done = FpExtraRegs = FpRegsFree = 0;
	FpNarrowInputCopies = FpVariantRegCap = FpPlainSearch = FpSecondSearch = 0;
	RsxFpKillFirst = RsxFpPassOrderMode = 0;
	FreeState();
}

/*
 * The rewrites that leave fewer instructions: ScaledResultsFp, ShareInFlowFp, JoinCopiesFp. Where they
 * save few (up to PLAIN_PERCENT), the search now and then ends dearer from there: at -O3 *plain is then
 * the code without them, for a search of its own (SearchLevelsFp). Returns whether it is. (With 3 percent
 * two of 110 programs less end as cheap, with 10 none more, and that takes a quarter longer.)
 */
enum { PLAIN_PERCENT = 4 };

static int PlainCodeFp(FpState *plain)
{
	int n;

	if(Cg->options.OptLevel >= 3)
		FpSaveState(plain);
	ScaledResultsFp();
	ShareInFlowFp(1);
	JoinCopiesFp(1);
	if(Cg->options.OptLevel >= 3) {
		FpState less;

		n = G.nfucode;
		FpSaveState(&less);
		FpLoadState(plain);
		FpFreeState(plain);
		ShareInFlowFp(0);
		if(n < G.nfucode && (G.nfucode - n) * 100 <= G.nfucode * PLAIN_PERCENT) {
			FpSaveState(plain);
			FpLoadState(&less);
			FpFreeState(&less);
			return 1;
		}
		FpLoadState(&less);
		FpFreeState(&less);
	}
	return 0;
}

static int GenerateCode(SourceLoc *loc, Scope *fScope, Symbol *program, int firstFreeConstReg, int fp)
{
	FILE *out = Cg->options.outfd;
	slHAL *hal = Cg->theHAL;
	Binding *b;
	int s, i, maxInsns, count;

	memset(&G, 0, sizeof(G));
	G.loc = loc;
	G.fp = fp;
	G.firstConst = firstFreeConstReg;
	G.cAtom = LookUpAddString(atable, "c");
	for(i = 0; i < RSX_FP_MAX_TEXUNITS; i++)
		G.texTarget[i] = TYPE_BASE_SAMPLER2D;
	if(!fp && !CheckTex9(loc)) {
		G.failed = 1;
		return 0;
	}

	usesFixedCuts = 0;
	ApplyToTopExpressions(StripPrecCasts, program->details.fun.statements, NULL, 0);
	ApplyToTopExpressions(ExpandModulos, program->details.fun.statements, NULL, 0);	/* first: its divisions */
	ApplyToTopExpressions(TruncateIntDivisions, program->details.fun.statements, NULL, 0);
	ApplyToTopExpressions(CtorIntCasts, program->details.fun.statements, NULL, 0);
	RsxSamplerUnits(program);
	if(G.failed)
		return 0;
	ApplyToTopExpressions(NarrowSwizzledOps, program->details.fun.statements, NULL, 0);
	CopyWrittenUniforms(fScope, program);
	LowerDynamicLocalIndexing(fScope, program);
	/* loops that CompileProgram did not unroll become real loops (CollectLoop) */
	CollectStatements(program->details.fun.statements);
	G.labelInsn = (int *) malloc((G.nlabels + 1) * sizeof(int));
	for(i = 0; i < G.nlabels; i++)
		G.labelInsn[i] = -1;
	G.removed = (char *) calloc(G.nstmts + 1, 1);

	if(fp)
		ChainedIfs();
	UncondLocalWrites();
	CoalesceMatrixCopies();
	CoalesceRowCopies();
	MergeElementWrites();
	FoldPointW();
	RenameVersions();
	CountRefs();
	PropagateCopies();
	if(FoldConstConds()) {
		/* a value folded to a constant ("x * 0") can be propagated in its turn */
		CountRefs();
		PropagateCopies();
		FoldConstConds();
	}
	PlaceTables();
	if(ForwardMatrixRows()) {
		CountRefs();
		PropagateCopies();
	}
	if(fp)
		PlaceFixedCutsFp();
	if(fp)
		MergeKills();
	if(fp)
		RcpToDiv();
	else
		RecipSqrtVp();
	if(fp)
		ShareCtorsFp(fScope);
	RemoveDeadStores();
	FindOverwrittenComps();
	SinkSingleUses();
	ForwardOutputs();
	CountRefs();
	ExtendLoopRanges();
	ReserveOutputs();
	AllocateVariables();

	for(s = 0; s < G.nstmts && !G.failed; s++) {
		if(G.removed[s])
			continue;
		G.cur = s;
		G.busyMask = BusyTemps(s);
		G.tempMask = 0;
		G.addrStmtMask = 0;
		GenStatement(s);
	}
	G.loc = loc;
	RsxFpLiteralsPlaced = 0;
	RsxFpDotHalf1 = 1;
	if(!G.failed && fp) {
		InputPrecisionFp();
		FoldZeroComparesFp();
		CompareOperandsFp();
		AndNotFp();
		ScaledProductsFp();
		FpState plain;
		int other = PlainCodeFp(&plain);

		SearchLevelsFp(other ? &plain : NULL);
		if(other)
			FpFreeState(&plain);
		ClampedPacksFp();
		FenceOutputFp();
		RsxFpLiteralsPlaced = 0;
		PlaceLiteralsFp();
	}
	if(!G.failed && !fp) {
		FinishVp();
	}
	if(!G.failed)
		fp ? FinishFp() : ResolveBranches();
	if(!G.failed && fp && FpTempsUsed() > RSX_FP_MAX_TEMPS) {	/* (TempLimit) */
		if(G.crowdedLoc)
			G.loc = G.crowdedLoc;
		TooManyTemps();
	}

	if(!G.failed && !fp && G.firstConst + G.npool > RSX_VP_MAX_CONSTANTS) {
		SemanticError(G.poolFull ? &G.poolFullLoc : loc, ERROR_D_RSX_VP_LITERALS_EXHAUSTED, RSX_VP_MAX_CONSTANTS);
		G.failed = 1;
	}
	maxInsns = fp ? RSX_FP_MAX_INSTRUCTIONS : RSX_VP_MAX_INSTRUCTIONS;
	count = G.ninsns;
	if(!G.failed && !fp && count > maxInsns)
		count = VpFinalCount();
	if(!G.failed && count > maxInsns) {
		if(fp)
			SemanticError(G.insnsFull ? &G.insnsFullLoc : loc, ERROR_DD_RSX_FP_TOO_MANY_INSNS, count, maxInsns);
		else
			SemanticError(G.insnsFull ? &G.insnsFullLoc : loc, ERROR_DD_RSX_VP_TOO_MANY_INSNS, count, maxInsns);
		G.failed = 1;
	}
	if(G.failed || GetErrorCount()) {
		FreeState();
		return 0;
	}

	for(i = 0; i < G.npool; i++) {
		b = NewConstDefaultBinding(0, 0, G.pool[i].n, G.cAtom, G.firstConst + i, G.pool[i].v);
		AddConstantBinding(b);
	}
	if(Cg->options.BinaryOutput) {
		i = fp ? WriteFpBinary(out, program) : WriteBinary(out, program);
		FreeState();
		return i;
	}
	OutputBindings(out, hal, program);
	if(fp && (FpTempsUsed() > G.maxTemp || G.maxTemp > RSX_FP_MAX_TEMPS))
		G.maxTemp = FpTempsUsed();
	for(i = 0; i < G.maxTemp || (fp && i < Cg->options.MinRegisterCount); i++)
		fprintf(out, "TEMP R%d;\n", i);
	if(!fp)
		fprintf(out, "TEMP RC;\n");
	if(G.usedAddr)
		fprintf(out, "ADDRESS A0;\n");
	for(i = 0; i < G.nlines; i++)
		fprintf(out, "%s\n", G.lines[i]);
	fprintf(out, "END\n");
	fprintf(out, "# %d instructions, %d R-regs\n", G.ninsns, G.maxTemp);
	FreeState();
	return 1;
}

int RsxVpGenerateCode(SourceLoc *loc, Scope *fScope, Symbol *program, int firstFreeConstReg)
{
	return GenerateCode(loc, fScope, program, firstFreeConstReg, 0);
}

int RsxFpGenerateCode(SourceLoc *loc, Scope *fScope, Symbol *program, int firstFreeConstReg)
{
	return GenerateCode(loc, fScope, program, firstFreeConstReg, 1);
}
