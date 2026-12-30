/*
 * rsx_fp_sched.c
 *
 * Instruction scheduling for RSX fragment programs (see rsx_fp_sched.h).
 *
 * The pass model. The fragment unit runs a program in passes. A pass has three stages in turn:
 * SCT (an ALU), TEX (lookups; SRB, a path some full-precision results and NRM take, is in this
 * stage too) and SCB (a second ALU). SCT and SCB each have two halves: half 0 computes x, y and
 * z, half 1 w or a scalar. Instructions issue in program order: each goes into the earliest pass
 * at or after the stage of the one before it where
 *   - the halves and units it takes are free,
 *   - its operands are there: a result can be read in a later stage of the same pass or in any
 *     later pass,
 *   - the register reads fit: SCB of one pass and SCT of the next read at most two registers
 *     from the register file between them (a value SCT, TEX or SRB of the same pass wrote reaches
 *     SCB without that, unless written under a condition: what it left is read from the file,
 *     "MULH H5(GT.w)" on SCT then "MADH H5(GT.x), ..., H5" on SCB); SCB on its own reads two, all its instructions together, and a third
 *     read of one instruction takes SCT's read in the same pass, or else SCB again in the next
 *     pass.
 * What each kind of instruction takes was measured against the passes the reference tools give
 * programs; the comments in UnitOptions say what.
 *
 * RsxFpRenamePasses orders each straight-line stretch with a list scheduler that asks the model
 * where each candidate would go, and moves values to other registers as it goes (see Renaming).
 */

#include <stdlib.h>
#include <stddef.h>
#include <string.h>

#include "rsx_fp_sched.h"
#include "rsx_arena.h"

/* what the scheduler allocates is its own, and comes and goes by the thousand */
#define malloc(n)		RsxArenaAlloc(n)
#define calloc(c, n)	RsxArenaCalloc(c, n)
#define realloc(p, n)	RsxArenaRealloc(p, n)
#define free(p)			RsxArenaFree(p)

enum { SCT, TEX, SCB, SRB, NUNITS };
static const int Stage[NUNITS] = { 0, 1, 2, 1 };

/* register parts: 16-bit unit u of R register r is key r * 8 + u (H2n is Rn units 0-3, H2n+1
   units 4-7); element c of the condition register is key CC_KEY + c */
#define NREGS		RSX_FP_SCHED_NREGS
#define RENREGS		RSX_FP_RENAME_NREGS
#define CC_KEY		(NREGS * 8)
#define NKEYS		(CC_KEY + 4)
#define KEY_WORDS	((NKEYS + 31) / 32)

typedef struct { unsigned w[KEY_WORDS]; } KeySet;

static void KeyAdd(KeySet *s, int k) { s->w[k >> 5] |= 1u << (k & 31); }

/* The first key of s from k on, -1 if none: loops over the few keys an instruction touches. */
static int NextKey(const KeySet *s, int k)
{
	int w = k >> 5;
	unsigned b;

	if(k >= NKEYS)
		return -1;
	b = s->w[w] & (~0u << (k & 31));
	while(!b) {
		if(++w >= KEY_WORDS)
			return -1;
		b = s->w[w];
	}
	return w * 32 + __builtin_ctz(b);
}

static int KeysMeet(const KeySet *a, const KeySet *b)
{
	int i;

	for(i = 0; i < KEY_WORDS; i++)
		if(a->w[i] & b->w[i])
			return 1;
	return 0;
}

static int BitCount(unsigned long long x)
{
	int n = 0;

	for(; x; x &= x - 1)
		n++;
	return n;
}

/* BitCount(x) <= 2, which the pass model asks for most */
static inline int AtMostTwo(unsigned long long x)
{
	x &= x - 1;
	return !(x & (x - 1));
}

/* (Small types here and in Info, Pass and Place: schedules are copied all the time, and the PPU's
   cache is small.) */
typedef struct Alt {
	unsigned char n;
	unsigned char unit[4], halves[4];
	unsigned char need[NUNITS];	/* the same as Pass.used has it */
	unsigned char out;		/* the unit the result comes from */
	unsigned char fwd;		/* a lookup taking its coordinates from SCT of the same pass */
	unsigned char beside;	/* a NRM beside a lookup before it, on SCT1 and SRB */
	signed char first, last;	/* the first and the last stage its units are in */
	unsigned char coordSct;	/* a lookup's coordinates from a register (or NRM's operand) go through SCT */
	unsigned avoid;			/* the Pass.flags it does not go with */
} Alt;

/* The elements of its constant an instruction reads: mask, their values' bits, and the uniform
   register the constant is (whose values the runtime sets), or -1. Of a literal of code generation,
   whose values can go to any element: how many different ones it reads (values), and these in val;
   values is 0 for any other constant. */
typedef struct ConstRead {
	unsigned char mask, values;
	int param;
	unsigned val[4];
} ConstRead;

#define COORD_XY	1		/* x and y */
#define COORD_ALL	2		/* and z and w, copied from an input */

typedef struct Info {
	unsigned char skip;		/* takes nothing (NOP) */
	KeySet reads, writes;
	unsigned long long regs;	/* R registers read (an H register counts as its R register) */
	unsigned long long srcReg[3];	/* the one each source reads, or 0 */
	unsigned char srcParts[3];	/* and the parts of it (AddParts) */
	unsigned char coordXY;	/* a lookup, not a TXP, reading its coordinates from x and y, in this order */
	unsigned char coordSrc;	/* a lookup may take coordinates from it on SCT in the same pass: COORD_XY, COORD_ALL */
	unsigned char coordNeed;	/* and as a lookup it needs that much */
	int dreg;				/* the R register it writes (an H register counts as its R register), or -1 */
	signed char upper;		/* it writes that register's w, or its upper half as H1, H3, ... */
	signed char onlyW;		/* it writes w alone */
	signed char adder;		/* it computes on the adder (LANE_WADD) */
	signed char full;		/* in full precision */
	unsigned char lane;		/* LANE_Z, LANE_W, LANE_WADD: what costs a cycle on SCT of the last pass (Cost) */
	unsigned char cc;		/* sets the condition register */
	unsigned char condWrite;	/* writes under a condition (its result does not reach SCB of the pass) */
	unsigned char dstHalf;	/* writes an H register */
	unsigned char besideNrm;	/* a lookup a NRM goes beside: not one with a z of an input for x or y */
	unsigned char grad;		/* TXD (FindGrad): GRAD_INPUT, coordinates from an input, or GRAD_REG */
	unsigned char txp;		/* TXP (RsxFpWalkShadows) */
	unsigned char kill;		/* KIL (Find: never after another instruction on SCB of its pass) */
	unsigned char scbFirst;	/* computes on SCB only as the first on SCB in its pass: an interpolated
							   input's ("MADR R1.xyz, f[TEX1], R1.z, R1.xyw" on SCB0 then "LG2R R2.x"
							   on SCB1, but "ADDR R2.x" on SCB0 has "MAXR R0.w, f[TEX5].z, c" wait for
							   the next pass) */
	unsigned char sctKind;	/* on SCT: SCT_ALU, SCT_COLOR or SCT_LOOKUP */
	unsigned char sctMix;	/* on SCT: SCT_HALF_ALU, SCT_FULL_LOOKUP or 0 */
	ConstRead konst;		/* the constant elements it reads (ConstClash) */
	ConstRead placed;		/* the same with a literal's values where they are now */
	unsigned char zAlone;	/* computes a z alone: in half 1, through half 0's lane z */
	unsigned char dot2;		/* a DP2: in half 1 too, whatever it writes, where half 0 leaves lane z free
							   ("DP2R R0.x" and "DP2R R0.y" share a unit, "MULR R1.xy" and "DP2R R0.xy";
							   not "MOVR R1.xz" or "DP3R R1.x" and a DP2), but not in half 0 behind a wAlone */
	unsigned char wAlone;	/* a w alone or a scalar function, not a DP2: in half 1 */
	unsigned char laneZ;	/* in half 0, takes lane z: writes or reads a z */
	unsigned char laneZInterp;	/* interpolates a z for SCB: takes lane z in half 0 of SCT */
	unsigned char sctDiv;	/* on SCT: SCT_DIV, SCT_INTERP, both (a DIV of an input), SCT_REG_LOOKUP or 0 */
	int interp;				/* with SCT_INTERP: the input it interpolates, plus one */
	int divisor;			/* a DIV or DIVSQ: what it divides by (its divisor element, plus one), or 0 */
	unsigned char nalts;
	Alt alt[4];
	/* reads and writes as lists, in key order, for the model's loops (at most 3 sources of 4
	   elements of two parts and 4 condition elements; 4 elements of two parts and 4) */
	unsigned short readKey[32], writeKey[16];
	int nReadKeys, nWriteKeys;
} Info;

/*
 * A colour input read on SCT shares the unit only with a lookup before it: the hardware's
 * schedules never put it with other work on SCT, and have it wait a pass. Not a projective lookup
 * (TXP): that divides on SCT, and counts as other work; so does one with a z of an input for x or
 * y ("TEXR R1, f[TEX1].zwww": SCT interpolates in lane z).
 */
#define SCT_ALU 0		/* anything else */
#define SCT_COLOR 1		/* reads a colour input */
#define SCT_LOOKUP 2	/* a lookup */

/*
 * A lookup with derivatives (TXD) goes round four times, preparing on SCB what TEX of the next
 * pass reads: GRAD_PASSES passes, in which nothing else issues but on SCT, TEX and SRB of the
 * first. Not there either where SCT interpolates the coordinates. (The hardware's schedules, 650
 * programs around one TXD.)
 */
#define GRAD_INPUT 1
#define GRAD_REG 2
#define GRAD_PASSES 8

/*
 * A lookup into an R register, or a DDX or DDY, waits a pass behind some ALU operations on SCT: one
 * that writes an H register or w alone (the condition register's too: "MULRC RC.w"), a DP2 or a
 * scalar function ("RCPR R4.y"), in whatever precision they compute: "MADX R2.w, R5.w, c, R0.w", then
 * "TEXR R1.w, R5". Not "MADX R2.z" or "MADR R2.zw", nor where SCT interpolates for SCB ("MAXR R0.w,
 * f[TEX5].z, c"). A lookup into an H register does not wait.
 */
#define SCT_HALF_ALU 3
#define SCT_FULL_LOOKUP 4

/*
 * A DIV, DIVSQ or RCP and the interpolation of an input share a unit of SCT: the hardware's schedules
 * never put them in the same pass ("MOVR R2.z, f[TEX0]" on half 1, "DIVR R1.xy" waiting a pass;
 * "DIVSQR R3.w" on half 1, a lookup on interpolated coordinates waiting), nor the
 * interpolations of two inputs ("MOVR R2.z, f[TEX0]; MOVR R3.xyz, f[TEX1]" take two). A DIV of an
 * input is both: it interpolates too, and with it the pass's SCB instructions read one constant
 * ("DIVSQR R0.xyz, g[TEX1], R0.x" has "MOVR R0.w, {0, 1}.y" wait for "DP3R R3.x, R0, c.xyz").
 */
#define SCT_DIV 1
#define SCT_INTERP 2

/*
 * Nor a lookup on coordinates in a register and the interpolation of an input: "TXPR R0.x, R0"
 * waits a pass for "MOVR R5.w, f[TEX5].w" on half 1, and no schedule of the hardware's has them
 * in one (lookups on interpolated coordinates do share it, as above).
 */
#define SCT_REG_LOOKUP 4

/*
 * The instructions on SCB read one constant: theirs must agree in the elements both read ("DIVR
 * R0.x" has "MOVH R0.w, c[2].w" wait for "MULH R0.xyz, R0.x, c[1].w"; "MULH H0.xyz, H0, c[0]"
 * with "MOVH H0.w, {1}.x" in a pass without a lookup puts the MOV a pass later). "MADR_sat R2.z,
 * -R1.z, {0, 0}.x, {0, 0}.y" and "ADDR R2.x, R2.x, -{0, 1, 2, 0}.y" after a lookup do not (y), and
 * the ADD waits a pass; "SLTR H3.xy, R1, {0.5, 0}.x" and "MULR R2.zw, R1, {0, 2}.y" do. A uniform's
 * elements, which the runtime sets, agree only with the same uniform's (the pass oracle compares
 * the values in the binary, a uniform's default too: one left 0 agrees with a literal 0 there,
 * not on the hardware). No schedule of the reference compiler's has two SCB constants that
 * disagree, nor a uniform beside another constant there.
 *
 * An instruction carries a copy of its constant, so a literal's values can go to the elements that
 * make two agree: "MADH H0.xyz, R0, {2, -1}.x, {2, -1}.y" and "MOVR R0.w, {0, 0, 1}.z" share a pass in
 * the reference compiler's code, "MOVR R0.xyz, c[0]" and "SGTRC RC.w, R0, {0, 0, 0, 0.5}" too. Two
 * literals clash only where they have more than four values between them, one and a uniform where
 * its values do not fit into the elements the uniform leaves. A unit takes two instructions, so
 * each has one other to agree with: RsxFpConstPairs says which, and code generation places them.
 *
 * SCT's instructions computing there read one constant in any pass: "MADR R3.xyz, R2.z, c[2].xyz,
 * R3" on SCT0 has "MOVR R3.w, c[10].x" go to SCB1 rather than SCT1.
 */
int RsxFpLiteralsPlaced;

static int ConstClash(const ConstRead *a, const ConstRead *b)
{
	int c, i, n, both = a->mask & b->mask;

	if(a->values && b->values) {
		for(n = a->values, c = 0; c < b->values; c++) {
			for(i = 0; i < a->values && a->val[i] != b->val[c]; i++)
				;
			n += i == a->values;
		}
		return n > 4;
	}
	if(!both)
		return 0;
	if(a->values || b->values) {
		const ConstRead *lit = a->values ? a : b, *u = a->values ? b : a;

		for(n = lit->values, c = 0; c < 4; c++)
			n += (u->mask >> c) & 1;
		return n > 4;
	}
	if(a->param >= 0 || b->param >= 0)
		return a->param != b->param;
	for(c = 0; c < 4; c++)
		if(((both >> c) & 1) && a->val[c] != b->val[c])
			return 1;
	return 0;
}

#define LANE_Z 1		/* computes a full-precision z */
#define LANE_W 2		/* reads the w of an interpolated input */
#define LANE_WADD 4		/* computes a w on the adder (ADD, MAD, MIN, MAX, the comparisons) */
#define LANE_COLOR 8	/* reads a colour input */
#define LANE_ZIN 16		/* reads the z of an interpolated input: costs where SCT interpolates it for another unit */

#define TAIL_BRANCH 2	/* Cost's tail: the code ends before a branch on the condition register */

static int IsLookup(int op)
{
	return op == RSX_FP_TEX || op == RSX_FP_TXP || op == RSX_FP_TXB || op == RSX_FP_TXL || op == RSX_FP_TXD;
}

static int IsScalarFn(int op)
{
	return op == RSX_FP_RCP || op == RSX_FP_RSQ || op == RSX_FP_EX2 || op == RSX_FP_LG2 || op == RSX_FP_SIN ||
		   op == RSX_FP_COS;
}

static int IsDot(int op)
{
	return op == RSX_FP_DP2 || op == RSX_FP_DP2A || op == RSX_FP_DP3 || op == RSX_FP_DP4;
}

static int IsPerComponent(int op)
{
	switch(op) {
	case RSX_FP_MOV: case RSX_FP_MUL: case RSX_FP_ADD: case RSX_FP_MAD: case RSX_FP_MIN: case RSX_FP_MAX:
	case RSX_FP_SLT: case RSX_FP_SGE: case RSX_FP_SLE: case RSX_FP_SGT: case RSX_FP_SNE: case RSX_FP_SEQ:
	case RSX_FP_SFL: case RSX_FP_STR: case RSX_FP_FRC: case RSX_FP_FLR: case RSX_FP_LRP:
		return 1;
	}
	return 0;
}

static int SctOnly(int op)
{
	return op == RSX_FP_RCP || op == RSX_FP_RSQ || op == RSX_FP_DIV || op == RSX_FP_DIVSQ;
}

static int ScbOnly(int op)
{
	switch(op) {
	case RSX_FP_COS: case RSX_FP_SIN: case RSX_FP_EX2: case RSX_FP_LG2: case RSX_FP_FLR: case RSX_FP_FRC:
	case RSX_FP_DST: case RSX_FP_PK4: case RSX_FP_PK2: case RSX_FP_PKB: case RSX_FP_PKG: case RSX_FP_PK16: case RSX_FP_KIL:
		return 1;
	}
	return 0;
}

/* The elements of source k an instruction with write mask mask reads (as a bit mask of the
   positions in its swizzle). */
static int ReadPositions(int op, int k, int mask)
{
	if(IsPerComponent(op) || ((op == RSX_FP_DIV || op == RSX_FP_DIVSQ) && k == 0))
		return mask ? mask : 1;
	if(IsScalarFn(op) || op == RSX_FP_DIV || op == RSX_FP_DIVSQ)
		return 1;
	if(op == RSX_FP_DP2 || (op == RSX_FP_DP2A && k < 2))
		return 3;
	if(op == RSX_FP_DP2A)
		return 1;
	if(op == RSX_FP_DP3 || op == RSX_FP_NRM)
		return 7;
	return 15;
}

/* The register parts element c of register reg (half: an H register) takes. */
static void AddParts(KeySet *s, int reg, int half, int c)
{
	if(half)
		KeyAdd(s, (reg >> 1) * 8 + (reg & 1) * 4 + c);
	else {
		KeyAdd(s, reg * 8 + 2 * c);
		KeyAdd(s, reg * 8 + 2 * c + 1);
	}
}

/* The halves of an ALU an operation takes: bit 0 half 0, bit 1 half 1. */
static int OpHalves(const RsxFpInsn *in, int mask)
{
	if(IsScalarFn(in->op))
		return 2;
	if(in->op == RSX_FP_DP4 || in->op == RSX_FP_PK4 || in->op == RSX_FP_PKB || in->op == RSX_FP_PKG)
		return 3;		/* the whole unit, whatever it writes (the hardware's schedules: "SCB0 DP4R R1.z; SCB1 nop",
						   "SCB0 PK4R R2.x; SCB1 nop") */
	if((in->op == RSX_FP_DIV || in->op == RSX_FP_DIVSQ) && (mask & 8))
		return mask & 3 ? 3 : 2;		/* a w in half 1 ("DIVR R2.w" on SCT1, "MOVR R2.z, c" on SCT0; "DIVSQR R1"
										   has "MOVRC RC.w" go to SCB1) */
	if(in->op == RSX_FP_DP3 || in->op == RSX_FP_DIV || in->op == RSX_FP_DIVSQ ||
	   in->op == RSX_FP_KIL)
		return 1;
	if(in->op == RSX_FP_DP2 || in->op == RSX_FP_DP2A)
		return (mask & 12) && !(mask & 3) ? 2 : 1;
	if(mask == 4 || mask == 8 || mask == 12)
		return 2;
	if(mask & 8)
		return 3;
	return 1;
}

/* What the instructions of a pass are, as far as others do not go with it (Pass.flags, Alt.avoid). */
#define PASS_KIND(k)	(1u << (k))				/* on SCT one of this sctKind or sctMix */
#define PASS_DIV(d)		((unsigned) (d) << 5)	/* the SCT instructions' sctDiv */
#define PASS_CLASH		(1u << 8)				/* the constants SCB reads clash: no lookup or interpolation (ConstClash) */
#define PASS_NRM		(1u << 9)				/* SCT has a lookup a NRM goes beside */
#define PASS_LANE_Z(u)	(1u << (10 + (u)))		/* half 0 of the unit takes lane z */
#define PASS_Z_HALF1(u)	(1u << (14 + (u)))		/* half 1 of the unit computes a z alone */
#define PASS_W_HALF1(u)	(1u << (18 + (u)))		/* or a w alone (Info.wAlone) */
#define PASS_SCT_COND	(1u << 22)				/* SCT writes conditionally */

static void AddAlt(Info *f, int out, int fwd, int n, const int *units, const int *halves)
{
	Alt *a = &f->alt[f->nalts++];
	int i;

	a->n = n;
	a->out = out;
	a->fwd = fwd;
	a->first = 9;
	a->last = -1;
	a->coordSct = 0;
	memset(a->need, 0, sizeof(a->need));
	for(i = 0; i < n; i++) {
		a->unit[i] = units[i];
		a->need[units[i]] |= halves[i];
		a->halves[i] = halves[i];
		if(Stage[units[i]] < a->first)
			a->first = Stage[units[i]];
		if(Stage[units[i]] > a->last)
			a->last = Stage[units[i]];
		a->coordSct |= units[i] == SCT && (out == TEX || out == SRB) && !fwd;
	}
}

#define ALT(f, out, fwd, ...) do { \
	int u_h_[] = { __VA_ARGS__ }, uu_[4], hh_[4], n_ = (int) (sizeof(u_h_) / sizeof(u_h_[0])) / 2, i_; \
	for(i_ = 0; i_ < n_; i_++) { uu_[i_] = u_h_[2 * i_]; hh_[i_] = u_h_[2 * i_ + 1]; } \
	AddAlt(f, out, fwd, n_, uu_, hh_); \
} while(0)

/*
 * Rules other than the hardware's, most of them stricter, for the search alone: some orders found
 * under them cost less by the real rules than those found under the real ones. RenamePasses tries
 * one order with all the strict ones; RsxFpStrict has a whole search use some (the cost of what it
 * finds is asked for without).
 *   RSX_FP_STRICT_DIV     a divide in half 0 keeps a z out of half 1, whatever it writes
 *   RSX_FP_STRICT_INTERP  a z interpolated for SCB takes half 1 of SCT, also with x and y
 *   RSX_FP_STRICT_TXP     a TXP keeps a z out of half 1 of SCT
 *   RSX_FP_LOOSE_COPY_W   a w copied from an input leaves the pass's lookup to another instruction (not
 *                         one of RenamePasses' order)
 */
int RsxFpStrict;
int RsxFpJoinedReads, RsxFpReadsDiffer;
/* May a DP2 of x or y go to half 1 (Info.dot2)? The hardware does so; the search of -O3 not until its
   walks (FpPipelineFp). */
int RsxFpDotHalf1 = 1;
static int strictOrder;
/* RsxFpRenamePasses does less for a stretch: one list schedule, renaming in QUICK_ORDERS alone, and single moves
   only from less than it ended at before (QUICK_MARGIN). For the many tries of ScalarLanesFp in long programs, each
   a small change to code scheduled already. */
int RsxFpQuick;
#define STRICT(rule)	((RsxFpStrict | strictOrder) & (rule))

/* The ways an instruction may issue, for the halves h it takes in an ALU. */
static void UnitOptions(const RsxFpInsn *in, Info *f, int input, int mask, int h)
{
	int op = in->op, mods = in->sat;

	if(IsLookup(op)) {
		/* coordinates from a register: TEX alone, reading what SCT of the same pass computed, or
		   SCT and TEX. (Reading it in the same pass only a TEX, from an R register, in full precision,
		   overwriting all that SCT writes in the pass, and neither the lookup nor what SCT writes
		   conditional: behind "ADDR R2.xy", "TEXR R2.xy" or "TEXR H4", whatever z and w it names; behind
		   "ADDR R2.xyz" too "TEXR R2.xyz", not "TEXR R2.xy". The hardware's schedules have any other
		   wait for the next pass: "TEXH R2", "TEXR H4.xyz", "TEXR H5", "TEXR R3", a TXP, one behind a
		   dot product, a RCP or a DIV of an input; a TXB or TXL but behind a copy of an input's four
		   elements. Find looks at what SCT writes.) */
		const RsxFpSrc *c = &in->src[0];

		if(!input && op != RSX_FP_TXP && c->type == RSX_FP_SRC_TEMP && !c->half && in->dst != RSX_FP_NO_DST &&
		   !in->prec && in->cond == RSX_FP_COND_TR && (in->dstHalf ? in->dst >> 1 : in->dst) == c->index)
			ALT(f, TEX, 1, TEX, 1);
		ALT(f, TEX, 0, SCT, 1, TEX, 1);
		return;
	}
	if(op == RSX_FP_NRM) {
		/* all of SCT and SRB, and never in a pass with a lookup */
		ALT(f, SRB, 0, SCT, 3, SRB, 1, TEX, 1);
		/* but behind one on SCT1 and SRB, normalizing an input or an R register, not negated (an
		   R register only with the bits RsxFpEncode sets for it) */
		if(in->src[0].type != RSX_FP_SRC_CONST && !in->src[0].half && !in->src[0].neg && !in->src[0].abs) {
			ALT(f, SRB, 0, SCT, 2, SRB, 1);
			f->alt[f->nalts - 1].beside = 1;
		}
		return;
	}
	if(op == RSX_FP_LIF) {
		ALT(f, SCB, 0, SCB, 3);		/* all of SCB, whatever it writes */
		return;
	}
	if(op == RSX_FP_DDX || op == RSX_FP_DDY || op == RSX_FP_UP4 || op == RSX_FP_UP2 || op == RSX_FP_UPB || op == RSX_FP_UPG ||
	   op == RSX_FP_UP16) {
		ALT(f, TEX, 0, SCT, 1, TEX, 1);		/* like a lookup */
		return;
	}
	if(input == 'c') {
		/* a color: SCT half 1; a copy goes through SRB, anything else on to SCB, a copy
		   into other elements too ("MOVR R0.x, f[COL0].w") */
		int moved = 0, p;

		for(p = 0; p < 4; p++)
			moved |= ((mask >> p) & 1) && in->src[0].swz[p] != p;
		if(op == RSX_FP_MOV && !mods && !moved) {
			ALT(f, SRB, 0, SCT, 2, SRB, 1);
		} else {
			/* first on SCB in its pass, as an interpolated input's (Info.scbFirst): the hardware's
			   schedules never have SCT interpolate a colour for an instruction behind one on SCB
			   of the same pass ("MULR R0.w, f[COL0].w, R1.w" after "MADR R0.xyz" on SCB0 waits
			   for the next pass) */
			ALT(f, SCB, 0, SCT, 2, SRB, 1, SCB, h);
			f->scbFirst = 1;
		}
		return;
	}
	if(input == 'f') {
		/* an interpolated input: SCT interpolates in the halves its write mask takes ("MAXR
		   R0.w, f[TEX5].z" on half 1); where SCB computes, in its halves, first on SCB in the
		   pass (Info.scbFirst), SCT interpolates in the halves of the elements read ("ADDR R1.w,
		   R0.w, -f[TEX2].x" on SCT0, "MULR R3.zw, f[TEX2].xy, c" too): x and y in half 0, w in
		   half 1, a z with x or y in half 0 ("MULR R0.xyz, R0.w, f[TEX4]" leaves SCT1 to "MULR
		   R0.w, R0.w, R0.w"), a z alone in either, through half 0's lane z (Info.laneZInterp) */
		int interp = h, read = 0, k, p;

		for(k = 0; k < in->nsrc; k++)
			if(in->src[k].type == RSX_FP_SRC_INPUT)
				for(p = 0; p < 4; p++)
					if((RsxFpReadPositions(op, k, mask) >> p) & 1)
						read |= 1 << in->src[k].swz[p];

		if(op == RSX_FP_MOV && mask == 8 && !in->prec && !in->dstHalf && !(RsxFpStrict & RSX_FP_LOOSE_COPY_W))
			ALT(f, SCT, 0, SCT, h, TEX, 1);		/* takes the pass's lookup too, as another w (below) */
		else if(op == RSX_FP_MOV)
			ALT(f, SCT, 0, SCT, OpHalves(in, mask));
		else if((op == RSX_FP_ADD && in->src[0].type == RSX_FP_SRC_INPUT) || SctOnly(op))
			ALT(f, SCT, 0, SCT, interp);
		else
		{
			interp = (read & 3 ? 1 : 0) | (read & (STRICT(RSX_FP_STRICT_INTERP) ? 12 : 8) ? 2 : 0);
			f->laneZInterp = (read & 4) != 0;
			ALT(f, SCB, 0, SCT, interp ? interp : 2, SCB, h);
			if(!interp)
				ALT(f, SCB, 0, SCT, 1, SCB, h);
			f->scbFirst = 1;
		}
		return;
	}
	if(input == 'g' && !SctOnly(op) && op != RSX_FP_MOV) {
		/* SCT interpolates, SCB computes in the halves it takes; interpolating for SCB, SCT
		   takes both halves (in the hardware's schedules it does nothing else in that pass:
		   "MADR R2.xyz, g[TEX6], R0.x, R2" on SCB waits for SCT1's "MULR_sat R1.w") */
		ALT(f, SCT, 0, SCT, h);
		ALT(f, SCB, 0, SCT, 3, SCB, h);
		return;
	}
	if(input == 'g' || SctOnly(op)) {
		ALT(f, SCT, 0, SCT, h);
		return;
	}
	if(ScbOnly(op) || BitCount(f->regs) > 2) {
		ALT(f, SCB, 0, SCB, h);		/* SCT reads at most two registers */
		if(op == RSX_FP_DP2 && h == 1 && RsxFpDotHalf1)
			ALT(f, SCB, 0, SCB, 2);
		return;
	}
	ALT(f, SCT, 0, SCT, h);
	if(op == RSX_FP_DP2 && h == 1 && RsxFpDotHalf1)
		ALT(f, SCT, 0, SCT, 2);			/* (Info.dot2) */
	ALT(f, SCB, 0, SCB, h);
	if(op == RSX_FP_DP2 && h == 1 && RsxFpDotHalf1)
		ALT(f, SCB, 0, SCB, 2);
}

/* The Pass.flags alternative alt of f does not go with. */
static unsigned Avoids(const Info *f, const Alt *alt)
{
	unsigned no = 0;
	int i;

	for(i = 0; i < alt->n; i++) {
		int u = alt->unit[i], h = alt->halves[i];

		if(u == SCT) {
			/* (a lookup beside a colour only before it: "TEXR R0.xyz, f[TEX0]" after "MOVR R1, f[COL0]" waits) */
			no |= PASS_KIND(f->sctKind == SCT_COLOR ? SCT_ALU : SCT_COLOR);
			if(f->sctMix && (alt->out == SCT || f->sctMix == SCT_FULL_LOOKUP))
				no |= PASS_KIND(f->sctMix == SCT_HALF_ALU ? SCT_FULL_LOOKUP : SCT_HALF_ALU);
			if(f->sctDiv & (SCT_DIV | SCT_REG_LOOKUP))
				no |= PASS_DIV(SCT_INTERP);
			if(f->sctDiv & SCT_INTERP)
				no |= PASS_DIV(SCT_DIV | SCT_REG_LOOKUP);
		}
		if(u == SCT || u == SCB) {
			if((f->zAlone || f->dot2) && h == 2)
				no |= PASS_LANE_Z(u);
			if((f->laneZ || (f->laneZInterp && u == SCT)) && (h & 1))
				no |= PASS_Z_HALF1(u);
			if(f->dot2 && (h & 1))
				no |= PASS_W_HALF1(u);
		}
		if(u == TEX || (u == SCT && f->sctDiv))
			no |= PASS_CLASH;
	}
	return no;
}

static void Analyse(const RsxFpInsn *in, Info *f)
{
	int k, c, p, mask, input = 0, h;

	memset(f, 0, sizeof(*f));
	if(in->op == RSX_FP_NOP || in->op == RSX_FP_FENCT || in->op == RSX_FP_FENCB) {
		f->skip = 1;
		return;
	}
	f->cc = in->ccUpdate;
	f->condWrite = in->cond != RSX_FP_COND_TR;
	f->kill = in->op == RSX_FP_KIL;
	f->txp = in->op == RSX_FP_TXP;
	f->grad = in->op == RSX_FP_TXD ? GRAD_REG : 0;
	/* ("TEXR R1, R1.xyyy" goes with "MADR R1.xy" on SCT; "R1.yxxx", "R1.x" and a TXP wait a pass) */
	f->coordXY = IsLookup(in->op) && in->op != RSX_FP_TXP && in->src[0].swz[0] == 0 && in->src[0].swz[1] == 1;
	mask = in->op == RSX_FP_KIL ? 15 : in->mask;
	for(k = 0; k < in->nsrc; k++) {
		const RsxFpSrc *s = &in->src[k];

		if(s->type == RSX_FP_SRC_INPUT)
			input = in->input == RSX_FP_IN_COL0 || in->input == RSX_FP_IN_COL1 || in->input == RSX_FP_IN_FOGC ? 'c' : in->noPersp ? 'g' : 'f';
		else if(s->type == RSX_FP_SRC_TEMP) {
			int pos = ReadPositions(in->op, k, mask);

			f->srcReg[k] = 1ull << (s->half ? s->index >> 1 : s->index);
			f->regs |= f->srcReg[k];
			for(p = 0; p < 4; p++)
				if(pos & (1 << p))
					AddParts(&f->reads, s->index, s->half, s->swz[p]);
			for(p = 0; p < 4; p++)
				if(pos & (1 << p))
					f->srcParts[k] |= s->half ? 1 << ((s->index & 1) * 4 + s->swz[p]) : 3 << s->swz[p] * 2;
		}
	}
	if(in->cond != RSX_FP_COND_TR)		/* the elements it tests */
		for(c = 0; c < 4; c++)
			if(in->op == RSX_FP_KIL || (mask >> c) & 1)
				KeyAdd(&f->reads, CC_KEY + in->ccSwz[c]);
	if(f->grad && input)
		f->grad = GRAD_INPUT;
	if(in->op == RSX_FP_MOV && input == 'f' && mask == 15)
		f->coordSrc = COORD_ALL;
	else if(IsPerComponent(in->op) || (!input && (in->op == RSX_FP_DIV || in->op == RSX_FP_DIVSQ)))
		f->coordSrc = COORD_XY;
	f->coordNeed = in->op == RSX_FP_TEX ? COORD_XY : COORD_ALL;
	f->sctKind = input == 'c' ? SCT_COLOR : IsLookup(in->op) && in->op != RSX_FP_TXP &&
				 !(input && (in->src[0].swz[0] == 2 || in->src[0].swz[1] == 2)) ? SCT_LOOKUP : SCT_ALU;
	f->besideNrm = f->sctKind == SCT_LOOKUP || in->op == RSX_FP_TXP;
	if(IsLookup(in->op) || in->op == RSX_FP_DDX || in->op == RSX_FP_DDY)
		f->sctMix = in->dst != RSX_FP_NO_DST && !in->dstHalf ? SCT_FULL_LOOKUP : 0;
	else if(f->sctKind == SCT_ALU && (in->dstHalf || in->op == RSX_FP_DP2 || IsScalarFn(in->op) || in->mask == 8))
		f->sctMix = SCT_HALF_ALU;
	f->dstHalf = in->dstHalf != 0;
	f->dreg = in->op == RSX_FP_KIL || in->dst == RSX_FP_NO_DST ? -1 : in->dstHalf ? in->dst >> 1 : in->dst;
	f->upper = f->dreg >= 0 && (in->dstHalf ? in->dst & 1 : (in->mask & 8) != 0);
	f->onlyW = in->mask == 8;
	f->full = !in->dstHalf;
	if(in->op == RSX_FP_DIV || in->op == RSX_FP_DIVSQ || in->op == RSX_FP_RCP) {
		/* two share SCT only dividing by the same ("DIVSQR R4.xyz, R4, R1.x" and "DIVSQR R4.w,
		   |R1.x|, R1.x"; "DIVSQR R1.xyz, R1, R1.w" waits for "DIVSQR R0.w, |R4.x|, R4.x") */
		const RsxFpSrc *d = &in->src[in->op != RSX_FP_RCP];
		int pos = in->op == RSX_FP_RCP ? 1 : ReadPositions(in->op, 1, mask), e = 0;

		f->sctDiv = SCT_DIV;
		while(e < 3 && !((pos >> e) & 1))
			e++;
		f->divisor = 1 + ((d->type * 64 + d->index) * 2 + d->half) * 4 + d->swz[e];
	}
	if(IsLookup(in->op) && !input)
		f->sctDiv |= SCT_REG_LOOKUP;
	if(in->op == RSX_FP_TXP && input)		/* it divides: "MOVR R1.w, f[TEX4].z" waits for a TXP of f[TEX4], not
											   for a TEX */
		f->sctDiv |= SCT_DIV;
	if((input == 'f' || input == 'g') && in->input != RSX_FP_IN_WPOS && in->input != RSX_FP_IN_FACE) {
		f->sctDiv |= SCT_INTERP;
		f->interp = in->input + 1;
	}
	f->konst.param = in->constParam;
	for(k = 0; k < in->nsrc; k++) {
		const RsxFpSrc *s = &in->src[k];
		int pos = ReadPositions(in->op, k, mask);

		if(s->type != RSX_FP_SRC_CONST)
			continue;
		for(p = 0; p < 4; p++)
			if(pos & (1 << p))
				f->konst.mask |= 1 << s->swz[p];
	}
	f->placed = f->konst;
	for(c = 0; c < 4; c++) {
		unsigned v;

		memcpy(&v, &in->constVal[c], 4);
		f->placed.val[c] = v;
		if(!in->poolReg || RsxFpLiteralsPlaced)
			f->konst.val[c] = v;
		else if((f->konst.mask >> c) & 1) {
			for(k = 0; k < f->konst.values && f->konst.val[k] != v; k++)
				;
			if(k == f->konst.values)
				f->konst.val[f->konst.values++] = v;
		}
	}
	if(in->op == RSX_FP_NRM || ((IsPerComponent(in->op) || in->op == RSX_FP_DIV || in->op == RSX_FP_DIVSQ) &&
								(mask & 4) && f->dreg >= 0 && !in->dstHalf && input != 'c'))
		f->lane |= LANE_Z;
	f->adder = in->op == RSX_FP_ADD || in->op == RSX_FP_MAD || in->op == RSX_FP_MIN || in->op == RSX_FP_MAX ||
			   in->op == RSX_FP_SLT || in->op == RSX_FP_SGE || in->op == RSX_FP_SLE || in->op == RSX_FP_SGT ||
			   in->op == RSX_FP_SNE || in->op == RSX_FP_SEQ;
	if((mask & 8) && f->dreg >= 0 && input != 'c' &&
	   f->adder)
		f->lane |= LANE_WADD;
	if(input == 'c')
		f->lane |= LANE_COLOR;
	if(input == 'f' || input == 'g') {
		for(k = 0; k < in->nsrc; k++) {
			const RsxFpSrc *s = &in->src[k];
			int pos = IsLookup(in->op) ? (in->op == RSX_FP_TEX || in->op == RSX_FP_TXD ? 3 : 15)
									   : ReadPositions(in->op, k, mask);

			for(p = 0; p < 4 && s->type == RSX_FP_SRC_INPUT; p++)
				if((pos & (1 << p)) && s->swz[p] >= 2)
					f->lane |= s->swz[p] == 3 ? LANE_W : LANE_ZIN;
		}
	}
	if(in->op != RSX_FP_KIL) {
		if(in->ccUpdate)
			for(c = 0; c < 4; c++)
				if((mask >> c) & 1)
					KeyAdd(&f->writes, CC_KEY + c);
		if(in->dst != RSX_FP_NO_DST)
			for(c = 0; c < 4; c++)
				if(mask & (1 << c))
					AddParts(&f->writes, in->dst, in->dstHalf, c);
	}
	/* a z alone may go in either half: in half 1 only where half 0 leaves lane z free (the
	   hardware's schedules: "MOVR R0.xyz, f[TEX1]" or "DP3R R1.x" in half 0 have "MOVR R1.z, c"
	   wait for another unit or pass, "MOVR R0.xy, f[TEX1]" lets it in) */
	if(IsLookup(in->op))
		/* "MOVR R2.z, c" on SCT1 goes with TEX and TXP, whatever their coordinates */
		f->laneZ = in->op != RSX_FP_TEX && in->op != RSX_FP_TXD && (in->op != RSX_FP_TXP || STRICT(RSX_FP_STRICT_TXP));
	else if(in->op == RSX_FP_DIV || in->op == RSX_FP_DIVSQ)		/* only what it writes: "DIVR R2.xy, R0, R2.x" or
																   "DIVR R2.x, R0.z, R0.w" lets "MOVR R2.z, c" in */
		f->laneZ = (mask & 4) != 0 || (STRICT(RSX_FP_STRICT_DIV) && mask != 8);
	else {
		f->laneZ = (mask & 4) != 0;
		for(k = 0; k < in->nsrc && !f->laneZ; k++)
			f->laneZ = (ReadPositions(in->op, k, mask) & 4) != 0;
	}
	/* so do a z with a w in half 1 ("MOVR R3.zw, f[TEX0].yx" waits for "MOVR R5.xyz, f[TEX0]" in
	   half 0) and interpolating the z of an input there ("MAXR R0.w, f[TEX5].z" for "MOVR R0.yz"),
	   whatever half computes ("MULR R1.y, R5.y, f[TEX5].z" interpolates on SCT1 and waits for
	   "DP3R R5.x" on SCT0) */
	if((mask == 12 && !IsScalarFn(in->op) && !IsDot(in->op) && OpHalves(in, mask) == 2) ||
	   ((in->op == RSX_FP_DP2 || in->op == RSX_FP_DP2A) && OpHalves(in, mask) == 2))		/* ("DP2R R3.z" on SCB1:
																			   "DP3R R2.z" waits) */
		f->zAlone = 1;
	f->dot2 = in->op == RSX_FP_DP2;
	f->wAlone = !f->dot2 && (mask == 8 || IsScalarFn(in->op)) && OpHalves(in, mask) == 2;
	if((input == 'f' || input == 'g') && !IsLookup(in->op))
		for(k = 0; k < in->nsrc; k++)
			for(c = 0; c < 4; c++)
				if(in->src[k].type == RSX_FP_SRC_INPUT && ((ReadPositions(in->op, k, mask) >> c) & 1) &&
				   in->src[k].swz[c] == 2)
					f->zAlone = 1;
	if(mask == 4 && !IsScalarFn(in->op) && !IsDot(in->op)) {
		f->zAlone = 1;
		UnitOptions(in, f, input, mask, 2);
		UnitOptions(in, f, input, mask, 1);
	} else {
		h = OpHalves(in, mask);
		UnitOptions(in, f, input, mask, h);
	}
	for(k = 0; k < f->nalts; k++)
		f->alt[k].avoid = Avoids(f, &f->alt[k]) | (f->alt[k].fwd ? PASS_SCT_COND : 0);
	for(c = NextKey(&f->reads, 0); c >= 0 && f->nReadKeys < 32; c = NextKey(&f->reads, c + 1))
		f->readKey[f->nReadKeys++] = (unsigned short) c;
	for(c = NextKey(&f->writes, 0); c >= 0 && f->nWriteKeys < 16; c = NextKey(&f->writes, c + 1))
		f->writeKey[f->nWriteKeys++] = (unsigned short) c;
}

#define SCT_OTHER	0xff
#define PARTS_XY	0x0f		/* the parts of an R register's x and y */

/* The parts of its register an instruction writes (AddParts). */
static int WrittenParts(const Info *f)
{
	int i, parts = 0;

	for(i = 0; i < f->nWriteKeys && f->writeKey[i] < CC_KEY; i++)
		parts |= 1 << (f->writeKey[i] & 7);
	return parts;
}

/* The model's state as instructions are placed. */
typedef struct Pass {
	unsigned char used[NUNITS];
	unsigned flags;
	unsigned long long sctRead;		/* registers SCT ops read */
	unsigned char nSct;				/* instructions on SCT */
	unsigned char sctReg;			/* the R register they write, plus one; SCT_OTHER: another too, or none */
	unsigned char sctParts;			/* and the parts of it */
	unsigned char sctCoords;		/* one of them writes its x and y as a lookup takes them (Info.coordSrc) */
	unsigned long long scbFile;		/* registers SCB ops read from the register file */
	unsigned long long scbExtra;	/* and those they read there through SCT (Place.sctExtra) */
	struct {
		short reg;					/* a register, plus one */
		unsigned char parts;		/* and the parts of it an instruction on SCT, TEX or SRB wrote */
		unsigned char joins;		/* from SCT, full precision: with those of another (FileRegs) */
	} fwd[4];						/* (SCB reads them without the file) */
	unsigned long long written;		/* registers written (an H register as its R register): at most two */
	ConstRead scbConst[2];			/* the SCB instructions' constants */
	unsigned char nScbConst;
	ConstRead sctConst;				/* the constant an instruction computing on SCT reads */
	unsigned char nSctConst;
	int divisor;					/* their divisor (Info.divisor), 0 for none */
	int interp;						/* the input SCT interpolates, plus one, or 0 */
} Pass;

typedef struct Sched {
	Pass *pass;
	int npass, cap;
	int low;				/* a snapshot (SchedPack): pass[0] is pass low, those before are not there; else 0 */
	int curPass, curStage;
	int hi;					/* the register parts from hi on, up to the condition register, not written */
	unsigned short ready[NKEYS];		/* where each part is there: pass * 4 + stage + 1; 0: not written yet */
} Sched;

typedef struct Place {
	int pass;
	unsigned char last, out, n;
	unsigned char sctReads;	/* it reads registers on SCT */
	unsigned long long sctExtra;	/* the register its third read takes SCT for */
	unsigned char unit[5], halves[5];
	signed char dp[5];
} Place;

/*
 * Code just after a flow instruction (a branch, the start or end of a loop or an if) issues
 * nothing on SCT of its first pass: the hardware's schedules put the first instructions there
 * on SCB alone, an instruction that needs SCT waiting for the next pass.
 */
static int afterFlow;

static inline Pass *GetPass(Sched *s, int p);
static int beamLoose;

static void SchedInit(Sched *s)
{
	memset(s, 0, sizeof(*s));
	if(afterFlow)
		GetPass(s, 0)->used[SCT] = 3;
}

/* Pass arrays schedules are done with, for the next ones (GetPass empties a pass as it gives it out): a compile starts thousands of
   schedules, and on the PPU each allocation takes a lock. */
#define NSPARE 32
static Pass *sparePass[NSPARE];
static int spareCap[NSPARE], nSpare;

/* Room in s for passes 0..p (what is past npass is not kept: GetPass empties it). */
static void PassRoom(Sched *s, int p)
{
	int cap;

	if(!s->pass && nSpare) {
		s->pass = sparePass[--nSpare];
		s->cap = spareCap[nSpare];
	}
	if(p < s->cap)
		return;
	cap = s->cap ? s->cap * 2 : 16;
	while(cap <= p)
		cap *= 2;
	s->pass = (Pass *) realloc(s->pass, cap * sizeof(Pass));
	s->cap = cap;
}

/* s is done with: its passes go back. */
static void SchedFree(Sched *s)
{
	if(!s->pass)
		return;
	if(nSpare < NSPARE) {
		sparePass[nSpare] = s->pass;
		spareCap[nSpare++] = s->cap;
	} else
		free(s->pass);
	s->pass = NULL;
	s->cap = s->npass = 0;
}

static void MorePasses(Sched *s, int p)
{
	if(p >= s->cap)
		PassRoom(s, p);
	memset(s->pass + s->npass, 0, (p + 1 - s->npass) * sizeof(Pass));	/* (emptied as given out) */
	s->npass = p + 1;
}

/* (asked for all the time, and there nearly always) */
static inline Pass *GetPass(Sched *s, int p)
{
	if(p >= s->npass)
		MorePasses(s, p);
	return &s->pass[p];
}

static unsigned long long SctReadOf(Sched *s, int p)
{
	return p >= 0 && p < s->npass ? s->pass[p].sctRead : 0;
}

static unsigned long long ScbFileOf(const Sched *s, int p)
{
	return p >= s->low && p < s->npass ? s->pass[p - s->low].scbFile : 0;
}

/* Did SCT, TEX or SRB of pass u write these parts of register reg where SCB reads them without the
   register file? One instruction all of them, or two on SCT, one the x and y, the other the z and
   w ("MOVR R4.xy" and "MOVR R4.zw", but not "MOVR R4.xyz" and "MOVR R4.w", nor behind a w alone);
   what a lookup or a colour wrote does not go with another's, nor what a DP2 in half 1 wrote:
   "DP2R R1.y" and "DP2R R1.z" have SCB read R1.yz from the file, "DP2R R1.y" and "MULR R1.z" not. */
static int Forwarded(const Pass *u, int reg, unsigned parts)
{
	int i, j;

	for(i = 0; i < 4 && u->fwd[i].reg; i++) {
		if(u->fwd[i].reg != reg + 1)
			continue;
		if(!(parts & ~(unsigned) u->fwd[i].parts))
			return 1;
		for(j = i + 1; j < 4 && u->fwd[i].joins; j++)
			if(u->fwd[j].reg == reg + 1 && u->fwd[j].joins && u->fwd[i].parts != 0xc0 &&
			   !(parts & ~(unsigned) (u->fwd[i].parts | u->fwd[j].parts)) &&
			   ((!(u->fwd[i].parts & 0xf0) && !(u->fwd[j].parts & 0x0f)) ||
				(!(u->fwd[i].parts & 0x0f) && !(u->fwd[j].parts & 0xf0))))
				return 1;
	}
	return 0;
}

/* The Pass.flags the third read of f does not go with in these halves of SCT: lane z, as its own
   there (see Avoids). */
static unsigned SctLanes(const Info *f, int halves)
{
	return (f->zAlone && halves == 2 ? PASS_LANE_Z(SCT) : 0) | (f->laneZ && (halves & 1) ? PASS_Z_HALF1(SCT) : 0);
}

/* The registers f reads from the register file in pass p: all but those Forwarded. */
static unsigned long long FileRegs(Sched *s, const Info *f, int p)
{
	unsigned long long r = f->regs;
	const Pass *u = &s->pass[p];
	int i, reg;

	for(i = 0; p < s->npass && i < 4 && (reg = u->fwd[i].reg - 1) >= 0; i++)
		if((r >> reg) & 1) {
			int k, all = Forwarded(u, reg, (f->reads.w[reg >> 2] >> (reg & 3) * 8) & 0xff);

			/* or each source from an instruction of its own: "ADDX H16.w, H15.x, H14" behind "SNER
			   H15.x" and "SNER H14.w" */
			if(!all && !RsxFpJoinedReads) {
				for(k = 0, all = 1; k < 3 && all; k++)
					if(f->srcReg[k] == 1ull << reg)
						all = Forwarded(u, reg, f->srcParts[k]);
				RsxFpReadsDiffer |= all;
			}
			if(all)
				r &= ~(1ull << reg);
		}
	return r;
}

/*
 * The earliest place for a TXD: from the first pass whose SCB is free and what it reads there (and
 * SCT, TEX and SRB for coordinates from an input). Reading three registers, SCT of that pass reads
 * the last source's where it is free and reads two at most with SCB of the pass before; else SCB
 * takes a pass more. The result is there after the last pass, as from SCB: dp[0] is the first.
 */
static int FindGrad(Sched *s, const Info *f, Place *best)
{
	int j, p = s->curPass, rs = Stage[SCB], lastReady = 0, passes = GRAD_PASSES, npass = s->npass;
	Pass *u;

	for(j = 0; j < f->nReadKeys; j++)
		if(s->ready[f->readKey[j]] > lastReady)
			lastReady = s->ready[f->readKey[j]];
	if(lastReady > p * 4 + rs)
		p = (lastReady - rs + 3) / 4;
	for(;; p++) {		/* (an empty one takes it) */
		u = GetPass(s, p);
		if(!u->used[SCB] && (f->grad == GRAD_REG || (!u->used[SCT] && !u->used[TEX] && !u->used[SRB])))
			break;
	}
	if(BitCount(f->regs) > 2 && (u->used[SCT] || !AtMostTwo(ScbFileOf(s, p - 1) | f->srcReg[2])))
		passes++;
	s->npass = npass;		/* (the passes looked at are empty) */
	best->pass = p + passes - 1;
	best->last = rs;
	best->out = SCB;
	best->sctReads = 0;
	best->sctExtra = 0;
	best->n = 1;
	best->unit[0] = SCB;
	best->halves[0] = 3;
	best->dp[0] = 1 - passes;
	return 1;
}

/* The earliest place for f. One that no pass takes, not even an empty one after an empty one (no
   later pass differs), is placed in such a pass by its first alternative: counted as a pass of its
   own, not as free, and the search ends. No instruction the compiler emits is known to need it. */
static int Find(Sched *s, const Info *f, Place *best)
{
	int a, i, j, k, found = 0, lastReady = 0, p0, never = -1, neverPass = 0;

	if(f->grad)
		return FindGrad(s, f, best);

	/* the latest any part it reads is there: no pass before the one that has it can take it,
	   but where it takes them forwarded (the loop below finds no other pass, and GetPass adds
	   none the pass found does not) */
	for(j = 0; j < f->nReadKeys; j++)
		if(s->ready[f->readKey[j]] > lastReady)
			lastReady = s->ready[f->readKey[j]];

	for(a = 0; a < f->nalts; a++) {
		const Alt *alt = &f->alt[a];
		int first = alt->first, last = alt->last, rs, p, ok = 0, rp = 0, extra = 0, twoPass = 0, key = Stage[alt->out];
		unsigned long long extraReg = 0;
		int sctReads = alt->out == SCT || (alt->coordSct && f->regs), npass = s->npass, end;
		unsigned used, need;		/* NUNITS bytes */

		rs = (alt->out == TEX || alt->out == SRB) && !alt->fwd ? first : Stage[alt->out];
		memcpy(&need, alt->need, sizeof(need));
		p0 = s->curPass;
		if(!alt->fwd && lastReady > p0 * 4 + rs)
			p0 = (lastReady - rs + 3) / 4;
		end = (p0 > npass ? p0 : npass) + 1;		/* empty, and the pass before it */
		for(p = p0; p <= end; p++) {
			Pass *u;
			unsigned long long file = 0;
			int fileDone = 0;

#define FILE_REGS() (fileDone ? file : (fileDone = 1, file = FileRegs(s, f, p)))
			if(found && (p > best->pass || (p == best->pass && last >= best->last))) {
				ok = 0;			/* no earlier than the place found */
				break;
			}
			if(p == s->curPass && key < s->curStage)
				continue;
			u = GetPass(s, p);
			memcpy(&used, u->used, sizeof(used));
			if((used & need) && !alt->beside) {		/* (nearly all passes looked at in vain) */
				ok = 0;
				if(alt->fwd && p > s->curPass + 1)
					break;
				continue;
			}
			if(alt->beside)
				ok = (u->flags & (PASS_NRM | PASS_CLASH)) == PASS_NRM && u->nSct == 1 && !(u->used[SCT] & 2) && !u->used[SRB];
			else
				ok = !(u->flags & alt->avoid) &&
					 (!alt->need[SCT] || (!(f->interp && u->interp && u->interp != f->interp) &&
										  !(f->divisor && u->divisor && u->divisor != f->divisor)));
			if(ok && alt->out == SCT && f->konst.mask && u->nSctConst)
				ok = !ConstClash(&u->sctConst, &f->placed);
			if(ok && alt->out == SCB && f->konst.mask)
				for(i = 0; i < u->nScbConst && ok; i++)
					ok = !ConstClash(&u->scbConst[i], &f->konst);
			/* (from p0 on every part is there in time, but where it is forwarded: then x and y come
			   from SCT of the pass, and z and w it names from there or from before) */
			for(j = 0; j < f->nReadKeys && ok && alt->fwd; j++) {
				k = f->readKey[j];
				ok = s->ready[k] == p * 4 + 1 || (s->ready[k] <= p * 4 && !(PARTS_XY >> (k & 7) & 1));
			}
			if(ok && f->dreg >= 0 && f->dreg < 64)		/* (the hardware's passes write two registers at most) */
				ok = beamLoose || AtMostTwo(GetPass(s, p)->written | 1ull << f->dreg);
			if(ok && sctReads)
				ok = AtMostTwo(SctReadOf(s, p) | ScbFileOf(s, p - 1) | f->regs);
			else if(ok && alt->out == SCB && SctReadOf(s, p + 1))
				ok = AtMostTwo(ScbFileOf(s, p) | FILE_REGS() | SctReadOf(s, p + 1));
			if(ok && alt->out == SCB && BitCount(FILE_REGS()) < 3)
				ok = AtMostTwo(ScbFileOf(s, p) | FILE_REGS());	/* SCB's two, between its instructions */
			/* three registers read: first on SCB in its pass, whether SCT wrote one of them or not
			   ("MADR R2.xyz, R3, R1.w, R0" waits behind "EX2R R3.w" on SCB1) */
			if(ok && alt->out == SCB && BitCount(f->regs) >= 3)
				ok = !GetPass(s, p)->used[SCB];
			/* a conditional write behind another of the same elements on SCB of the pass waits */
			for(j = 0; j < f->nWriteKeys && ok && f->condWrite; j++)
				ok = s->ready[f->writeKey[j]] <= p * 4 + Stage[alt->out];
			/* coordinates of the pass's own: from one instruction on SCT, all of SCT's results
			   overwritten */
			if(ok && alt->fwd) {
				const Pass *w = GetPass(s, p);

				ok = f->coordXY && w->sctCoords >= f->coordNeed && w->sctReg == f->dreg + 1 && !(w->sctParts & ~WrittenParts(f));
			}
			if(ok && alt->fwd) {
				int any = 0;

				for(j = 0; j < f->nReadKeys && !any; j++)
					any = s->ready[f->readKey[j]] == p * 4 + 1;
				ok = any;
			}
			for(i = 0; i < alt->n && ok && f->scbFirst; i++)
				if(alt->unit[i] == SCB)
					ok = !GetPass(s, p)->used[SCB];
			if(ok && f->kill)	/* the hardware's schedules have a KIL wait for the next pass rather than
								   follow another instruction on SCB ("ADDR R3.w" on SCB1, then "KILR" on
								   SCB0 a pass later), though one may follow it there ("SLTRC" on SCB1) */
				ok = !GetPass(s, p)->used[SCB];
			rp = p;
			extra = twoPass = 0;
			if(ok && alt->out == SCB && BitCount(f->regs) >= 3 && BitCount(FILE_REGS()) >= 3) {
				int hb = 0;

				for(i = 0; i < alt->n; i++)
					if(alt->unit[i] == SCB)
						hb |= alt->halves[i];
				u = GetPass(s, p);		/* GetPass may have moved the passes */
				extraReg = 0;
				if(!(u->used[SCT] & (RsxFpJoinedReads ? 3 : hb)) && !(u->flags & SctLanes(f, hb)) &&
				   !(u->used[TEX] && (u->used[SCT] & 1))) {		/* (nor beside a lookup) */
					/* the third read takes these halves of SCT, which with SCB of the pass before
					   reads two registers at most from the file, and leaves SCB the other two: the
					   first source's register that SCB read, else the last source's; the last's too
					   beside another instruction on SCT (measured: tests/timing.json) */
					unsigned long long was = ScbFileOf(s, p - 1);

					(void) FILE_REGS();
					for(j = 0; j < 3 && !extraReg && !u->used[SCT]; j++)
						extraReg = f->srcReg[RsxFpJoinedReads ? (j + 2) % 3 : j] & file & was;
					/* (the old rule: of those the last source's, then the first's) */
					RsxFpReadsDiffer |= u->used[SCT] || (extraReg && BitCount(file & was) > 1);
					if(!extraReg)
						extraReg = f->srcReg[2] & file;
					if(!AtMostTwo(SctReadOf(s, p) | was | extraReg) || !AtMostTwo(file & ~extraReg))
						extraReg = 0;
				}
				if(extraReg)
					extra = 1;
				else if(!(GetPass(s, p + 1)->used[SCB] & hb)) {
					twoPass = 1;		/* SCB again in the next pass, the result from there */
					rp = p + 1;
				} else
					ok = 0;
			}
			if(ok || (alt->fwd && p > s->curPass + 1))
				break;
#undef FILE_REGS
		}
		if(!ok) {
			if(p > end) {
				s->npass = npass;		/* (the passes looked at are empty) */
				if(never < 0) {
					never = a;
					neverPass = end;
				}
			}
			continue;
		}
		if(!found || rp < best->pass || (rp == best->pass && last < best->last)) {
			found = 1;
			best->pass = rp;
			best->last = last;
			best->out = alt->out;
			best->sctReads = sctReads;
			best->sctExtra = extra ? extraReg : 0;
			best->n = 0;
			for(i = 0; i < alt->n; i++) {
				best->unit[best->n] = alt->unit[i];
				best->halves[best->n] = alt->halves[i];
				best->dp[best->n++] = twoPass ? -1 : 0;
			}
			if(extra || twoPass) {
				int hb = 0;

				for(i = 0; i < alt->n; i++)
					if(alt->unit[i] == SCB)
						hb |= alt->halves[i];
				best->unit[best->n] = extra ? SCT : SCB;
				best->halves[best->n] = hb;
				best->dp[best->n++] = 0;
			}
		}
	}
	if(!found && never >= 0) {
		const Alt *alt = &f->alt[never];

		found = 1;
		best->pass = neverPass;
		best->last = 0;
		best->out = alt->out;
		best->sctReads = alt->out == SCT;
		best->sctExtra = 0;
		best->n = alt->n;
		for(i = 0; i < alt->n; i++) {
			best->unit[i] = alt->unit[i];
			best->halves[i] = alt->halves[i];
			best->dp[i] = 0;
			if(Stage[alt->unit[i]] > best->last)
				best->last = Stage[alt->unit[i]];
		}
	}
	return found;
}

static void Commit(Sched *s, const Info *f, const Place *pl)
{
	int i, k, p = pl->pass;
	Pass *u;

	for(i = f->grad ? p + pl->dp[0] : p + 1; i <= p; i++) {
		u = GetPass(s, i);
		u->used[SCT] = u->used[TEX] = u->used[SCB] = u->used[SRB] = 3;
	}
	for(i = 0; i < pl->n && !f->grad; i++) {
		int un = pl->unit[i], h = pl->halves[i];

		u = GetPass(s, p + pl->dp[i]);
		u->used[un] |= h;
		if(f->zAlone && h == 2)
			u->flags |= PASS_Z_HALF1(un);
		if(f->wAlone && h == 2)
			u->flags |= PASS_W_HALF1(un);
		if((f->laneZ || (f->laneZInterp && un == SCT)) && (h & 1))
			u->flags |= PASS_LANE_Z(un);
		if(un == SCT) {
			u->nSct++;
			if(pl->out != SCT || f->dreg < 0 || (u->sctReg && u->sctReg != f->dreg + 1))
				u->sctReg = SCT_OTHER;
			else {
				int parts = WrittenParts(f);

				u->sctReg = (unsigned char) (f->dreg + 1);
				u->sctParts |= parts;
				if((parts & PARTS_XY) == PARTS_XY && f->coordSrc > u->sctCoords)
					u->sctCoords = f->coordSrc;
			}
			u->flags |= PASS_KIND(f->sctKind) | PASS_DIV(f->sctDiv) | (f->besideNrm ? PASS_NRM : 0) | (f->condWrite ? PASS_SCT_COND : 0) |
				(f->sctMix && (pl->out == SCT || f->sctMix == SCT_FULL_LOOKUP) ? PASS_KIND(f->sctMix) : 0);
			if(f->divisor)
				u->divisor = f->divisor;
			if(f->interp)
				u->interp = f->interp;
		}
	}
	for(i = 0; i < f->nWriteKeys; i++) {
		s->ready[f->writeKey[i]] = p * 4 + Stage[pl->out] + 1;
		if(f->writeKey[i] < CC_KEY && f->writeKey[i] >= s->hi)
			s->hi = f->writeKey[i] + 1;
	}
	u = GetPass(s, p);
	if(pl->out == SCB && f->konst.mask) {
		for(i = 0; i < u->nScbConst; i++)
			if(ConstClash(&u->scbConst[i], &f->konst))
				u->flags |= PASS_CLASH;
		if(u->nScbConst < 2)
			u->scbConst[u->nScbConst++] = f->konst;
	}
	if(pl->out == SCT && f->konst.mask && !u->nSctConst) {
		u->sctConst = f->placed;
		u->nSctConst = 1;
	}
	if(f->dreg >= 0 && f->dreg < 64)
		u->written |= 1ull << f->dreg;
	u->sctRead |= pl->sctExtra;
	u->scbExtra |= pl->sctExtra;
	if(pl->sctReads)
		u->sctRead |= f->regs;
	else if(pl->out == SCB && !f->grad) {
		unsigned long long file = FileRegs(s, f, p) & ~pl->sctExtra;

		/* in two passes the last source's in the first of them */
		u->scbFile |= BitCount(file) > 2 ? file & ~f->srcReg[2] : file;
	}
	if((pl->out == SCT || pl->out == TEX || pl->out == SRB) && !f->condWrite) {
		int parts = WrittenParts(f);

		/* an H register both halves of SCT write is written x and y by one, z and w by the other:
		   SCB reads "H8.xwxw" behind "MULH H8" from the file */
		if(f->dstHalf && pl->out == SCT && pl->halves[0] == 3)
			k = 0x33;
		else
			k = 0xff;
		for(; parts; parts &= ~k, k = 0xff) {
			for(i = 0; i < 3 && u->fwd[i].reg; i++)
				;
			if(!(parts & k))
				continue;
			u->fwd[i].reg = (short) (f->dreg + 1);
			u->fwd[i].parts = (unsigned char) (parts & k);
			u->fwd[i].joins = pl->out == SCT && !f->dstHalf && !(f->dot2 && pl->halves[0] == 2);
		}
	}
	s->curPass = p;
	s->curStage = Stage[pl->out];
}

static int PassCount(const Sched *s)
{
	int n = s->npass;

	while(n > 0) {
		const Pass *u = &s->pass[n - 1];

		if(u->used[SCT] || u->used[TEX] || u->used[SCB] || u->used[SRB])
			break;
		n--;
	}
	return n;
}

static int CountInfo(const Info *f, const int *order, int n)
{
	Sched s;
	Place pl;
	int i, passes;

	SchedInit(&s);
	for(i = 0; i < n; i++) {
		const Info *g = &f[order ? order[i] : i];

		if(g->skip)
			continue;
		if(Find(&s, g, &pl))
			Commit(&s, g, &pl);
	}
	passes = PassCount(&s);
	SchedFree(&s);
	return passes;
}

/* Cost's placing, an instruction at a time: the state, each one's place (pass -1: none), the pass
   before the last placed (prevPass) and its index (lastI). Where the last instruction of a tail
   may go behind a FENCB (RunCost), the state before it: before, which beforeOf then points to
   (or to the same state kept elsewhere). */
typedef struct Run {
	Sched s, before;
	int fence;				/* RunCost: the last instruction goes behind a FENCB */
	const Sched *beforeOf;
	Place *at;
	int prevPass, lastI, n, tail;
	int alone;				/* the last instruction placed is the first: nothing before it */
	unsigned long long outputs;
} Run;

static void SchedCopy(Sched *to, const Sched *from);

static void RunInit(Run *r, int n, int tail, unsigned long long outputs)
{
	SchedInit(&r->s);
	memset(&r->before, 0, sizeof(r->before));
	r->beforeOf = NULL;
	r->at = (Place *) malloc((n ? n : 1) * sizeof(Place));
	r->prevPass = 0;
	r->lastI = -1;
	r->alone = 0;
	r->n = n;
	r->tail = tail;
	r->outputs = outputs;
}

static void RunPlace(Run *r, const Info *g, int i)
{
	Place pl;

	r->at[i].n = 0;
	r->at[i].pass = -1;
	if(i == r->n - 1)
		r->beforeOf = NULL;
	if(g->skip || !Find(&r->s, g, &pl))
		return;
	if(i == r->n - 1 && r->tail && r->tail != TAIL_BRANCH && pl.out == SCT &&
	   (pl.pass > r->s.curPass || r->lastI < 0 || (g->lane & (LANE_Z | LANE_WADD))) && g->dreg >= 0 && ((r->outputs >> g->dreg) & 1)) {
		SchedCopy(&r->before, &r->s);
		r->beforeOf = &r->before;
	}
	r->alone = r->lastI < 0;
	r->prevPass = r->s.curPass;
	r->lastI = i;
	r->at[i] = pl;
	Commit(&r->s, g, &pl);
}

static void RunFree(Run *r)
{
	SchedFree(&r->s);
	SchedFree(&r->before);
	free(r->at);
}

/* to becomes a copy of from (its passes its own). Passes from npass on are not kept (GetPass
   empties one as it gives it out); the register parts from hi on are empty: what neither has
   stays empty. Nor are those before pass low copied: what is there is not to be read. */
static void SchedCopyFrom(Sched *to, const Sched *from, int low)
{
	Pass *pass;
	int cap, n = from->npass;

	if(n)
		PassRoom(to, n - 1);
	pass = to->pass;
	cap = to->cap;
	if(n > low)
		memcpy(pass + low, from->pass + low - from->low, (n - low) * sizeof(Pass));
	memcpy(to->ready, from->ready, from->hi * sizeof(to->ready[0]));
	if(to->hi > from->hi)
		memset(to->ready + from->hi, 0, (to->hi - from->hi) * sizeof(to->ready[0]));
	memcpy(to->ready + CC_KEY, from->ready + CC_KEY, 4 * sizeof(to->ready[0]));
	to->npass = from->npass;
	to->curPass = from->curPass;
	to->curStage = from->curStage;
	to->hi = from->hi;
	to->pass = pass;
	to->cap = cap;
}

/* A snapshot of from, to go on from with SchedCopy: it holds only the passes that copies (one with
   room for all of them before every instruction took hundreds of MB in a program of thousands).
   Nothing is placed in it. */
static void SchedPack(Sched *to, const Sched *from)
{
	int low = from->curPass > 0 ? from->curPass - 1 : 0, n = from->npass > low ? from->npass - low : 0;

	if(n > to->cap) {
		free(to->pass);
		to->cap = n + 2;
		to->pass = (Pass *) malloc(to->cap * sizeof(Pass));
	}
	if(n)
		memcpy(to->pass, from->pass + low, n * sizeof(Pass));
	memcpy(to->ready, from->ready, from->hi * sizeof(to->ready[0]));
	if(to->hi > from->hi)
		memset(to->ready + from->hi, 0, (to->hi - from->hi) * sizeof(to->ready[0]));
	memcpy(to->ready + CC_KEY, from->ready + CC_KEY, 4 * sizeof(to->ready[0]));
	to->low = low;
	to->npass = from->npass;
	to->curPass = from->curPass;
	to->curStage = from->curStage;
	to->hi = from->hi;
}

/* The passes a copy goes on with: nothing goes before the pass at hand, and of the one before it Find
   reads what SCB took. (The cost reads the last pass; BeamWaste all of them.) */
static void SchedCopy(Sched *to, const Sched *from)
{
	SchedCopyFrom(to, from, from->curPass > 0 ? from->curPass - 1 : 0);
}

/* Do a and b, b a snapshot, place whatever comes next the same? (Find reads the passes' contents, not how many
   there are; passes past npass are empty; of those before the pass at hand, as SchedLater.) */
static int SchedSame(const Sched *a, const Sched *b)
{
	static const Pass none;
	int p, n = a->npass > b->npass ? a->npass : b->npass;

	if(a->curPass != b->curPass || a->curStage != b->curStage ||
	   memcmp(a->ready, b->ready, (a->hi > b->hi ? a->hi : b->hi) * sizeof(a->ready[0])) ||
	   memcmp(a->ready + CC_KEY, b->ready + CC_KEY, 4 * sizeof(a->ready[0])))
		return 0;
	if(ScbFileOf(a, a->curPass - 1) != ScbFileOf(b, b->curPass - 1))
		return 0;
	for(p = a->curPass; p < n; p++)
		if(memcmp(p < a->npass ? &a->pass[p] : &none, p < b->npass ? &b->pass[p - b->low] : &none, sizeof(Pass)))
			return 0;
	return 1;
}

/* live, the parts read behind an instruction before they are written, becomes those before it. */
static void LiveBefore(KeySet *live, const Info *f)
{
	int j;

	if(f->skip)
		return;
	for(j = 0; j < f->nWriteKeys; j++)
		if(!f->condWrite)
			live->w[f->writeKey[j] >> 5] &= ~(1u << (f->writeKey[j] & 31));
		else
			KeyAdd(live, f->writeKey[j]);		/* (Find asks when it was written) */
	for(j = 0; j < f->nReadKeys; j++)
		KeyAdd(live, f->readKey[j]);
}

/* Does what comes next, which reads the parts live, go where it goes from t, a snapshot, or as many passes
   later as s is behind it? Nothing is placed before the pass at hand; of the one before it Find
   reads only what SCB took from the file, and which parts SCB had ready there: any before that
   are just there. */
static int SchedLater(const Sched *s, const Sched *t, const KeySet *live)
{
	static const Pass none;
	int k, d = s->curPass - t->curPass, p = t->curPass, old = p * 4 - 1;
	int np = s->npass - d > t->npass ? s->npass - d : t->npass;

	if(d < 0 || s->curStage != t->curStage || p >= t->npass || p + d >= s->npass ||	/* (nothing placed: no pass) */
	   memcmp(&s->pass[p + d], &t->pass[p - t->low], sizeof(Pass)))
		return 0;
	for(k = NextKey(live, 0); k >= 0; k = NextKey(live, k + 1)) {
		int was = s->ready[k] - d * 4;

		if(was != t->ready[k] && (was >= old || t->ready[k] >= old))
			return 0;
	}
	if(ScbFileOf(s, p + d - 1) != ScbFileOf(t, p - 1))
		return 0;
	for(p++; p < np; p++)
		if(memcmp(p + d < s->npass ? &s->pass[p + d] : &none, p < t->npass ? &t->pass[p - t->low] : &none, sizeof(Pass)))
			return 0;
	return 1;
}

static int RunCost(Run *r, const Info *f, const int *order, int n, int tail, unsigned long long outputs);

/*
 * The cycles code takes: its passes, and where it ends the program, one more where the last pass
 * computes a full-precision z on SCT, a w on SCT's adder (ADD, MAD, MIN, MAX or a comparison, of
 * either precision: "ADDR R1.xyw" costs it, "MULR R1.xyw" not), reads the w of an interpolated
 * input on SCT, copies a colour input through SRB into a temp beside a lookup ("MOVR R1, f[COL0]"
 * with "TEXR R0.xyz" in the pass; into the output, or with no lookup there, not; a w alone wherever
 * it goes, but only where both are full precision), writes two registers on SCT, the second one's w
 * or upper half ("MOVR R2.x; MOVR R0.w" or "MOVH H1.w"; not "MOVH H0.w", nor "MOVR R0.w; MOVR
 * R2.x"), or has SCB read more than two registers counting R0 (the output). Which register the z
 * goes to does not matter.
 * A last instruction that a FENCB would put on SCB counts there, unless that costs more: "MULR
 * R0.xy, R1, R2" has SCB read three registers, on SCT it ends the program at no cost.
 *
 * Where code ends before a branch on the condition register (tail TAIL_BRANCH), one more where the
 * last pass sets the condition register on SCT: the branch then waits a pass longer than for SCB.
 */
static int Cost(const Info *f, const int *order, int n, int tail, unsigned long long outputs)
{
	Run r;
	int i, c;

	RunInit(&r, n, tail, outputs);
	for(i = 0; i < n; i++)
		RunPlace(&r, &f[order ? order[i] : i], i);
	c = RunCost(&r, f, order, n, tail, outputs);
	RunFree(&r);
	return c;
}

/* Does the last pass p of the instructions placed at at, s their state, end the program a cycle later
   (Cost)? */
static int EndCost(const Sched *s, const Place *at, const Info *f, const int *order, int n, int p, unsigned long long outputs)
{
	int i, j, extra = 0, lookupLast = 0, fullLookup = 0, before = -1;

	for(i = 0; i < n; i++) {
		const Info *h = &f[order ? order[i] : i];

		if(at[i].pass != p)
			continue;
		for(j = 0; j < at[i].n; j++) {
			if(at[i].unit[j] == TEX) {
				lookupLast = 1;
				fullLookup |= h->full;
			}
			if(at[i].unit[j] != SCT || at[i].dp[j] || at[i].out == SCB || h->dreg < 0)
				continue;
			if(at[i].halves[j] == 3)
				continue;
			extra |= before >= 0 && before != h->dreg && h->upper;
			before = h->dreg;
		}
	}
	for(i = 0; i < n && !extra; i++) {
		const Info *h = &f[order ? order[i] : i];
		int sct = 0, sctW = 0;

		if(at[i].pass != p)
			continue;
		if(h->grad)
			extra = 1;
		for(j = 0; j < at[i].n; j++) {
			sct |= at[i].unit[j] == SCT && !at[i].dp[j];
			sctW |= at[i].unit[j] == SCT && (at[i].halves[j] & 2);
		}
		extra |= (sct && (((h->lane & (LANE_Z | LANE_WADD)) && (at[i].out == SCT || at[i].out == SRB)) ||
						 (h->lane & LANE_W) || ((h->lane & LANE_ZIN) && at[i].out != SCT))) ||
				(h->adder && at[i].out == SCT && sctW) ||
				(h->cc && at[i].out == SCT && sctW) ||
				((h->lane & LANE_COLOR) && at[i].out == SRB && h->dreg >= 0 && lookupLast &&
				 (h->onlyW ? h->full && fullLookup : !((outputs >> h->dreg) & 1)));
	}
	if(!extra)
		extra = BitCount((ScbFileOf(s, p) | s->pass[p].scbExtra) | 1) > 2;
	return extra;
}

/* Cost of the instructions r placed: its passes and the extra cycle. */
static int RunCost(Run *r, const Info *f, const int *order, int n, int tail, unsigned long long outputs)
{
	Sched *s = &r->s;
	Place pb, plainAt, *at = r->at;
	int i, passes, extra = 0, prevPass = r->prevPass, lastI = r->lastI;

	passes = PassCount(s);
	r->fence = 0;
	if(tail == TAIL_BRANCH) {
		for(i = n - 1; i >= 0 && !extra; i--) {
			const Info *h = &f[order ? order[i] : i];

			if(at[i].pass < 0 || !h->cc)
				continue;
			extra = at[i].pass == passes - 1 && at[i].out == SCT;
			break;
		}
	} else if(tail && passes && lastI == n - 1) {
		const Info *g = &f[order ? order[n - 1] : n - 1];
		int p = passes - 1, fenced = 0;

		if(at[n - 1].out == SCT && (at[n - 1].pass > prevPass || r->alone || (g->lane & (LANE_Z | LANE_WADD))) && g->dreg >= 0 &&
		   ((outputs >> g->dreg) & 1)) {
			/* placed again, behind a FENCB, from where it stood before */
			Info onScb = *g;
			int a;

			extra = EndCost(s, at, f, order, n, p, outputs);
			plainAt = at[n - 1];
			onScb.nalts = 0;
			for(a = 0; a < g->nalts; a++)
				if(g->alt[a].out == SCB)
					onScb.alt[onScb.nalts++] = g->alt[a];
			if(r->beforeOf)
				SchedCopy(s, r->beforeOf);		/* (what the commits below give) */
			else {
				SchedFree(s);
				SchedInit(s);
				for(i = 0; i < n - 1; i++)
					if(at[i].pass >= 0)
						Commit(s, &f[order ? order[i] : i], &at[i]);
			}
			if(onScb.nalts && Find(s, &onScb, &pb) && pb.pass == at[n - 1].pass) {
				at[n - 1] = pb;
				fenced = 1;
			}
			Commit(s, g, &at[n - 1]);
		}
		if(fenced) {
			int plain = extra;

			extra = EndCost(s, at, f, order, n, p, outputs);
			r->fence = extra <= plain;
			if(!r->fence) {
				extra = plain;
				at[n - 1] = plainAt;
			}
		} else
			extra = EndCost(s, at, f, order, n, p, outputs);
	}
	return passes + extra;
}

/*
 * The output. Where a program's last write of an output register goes on SCT of the last pass,
 * the hardware adds a pass to hand the output over (one cycle); on SCB it does not. A FENCB makes
 * the next instruction issue on SCB: before the last instruction, it saves that cycle where SCB
 * of the same pass can take it. Where SCB is full, the instruction would wait for SCB of the next
 * pass, which costs as much. Only for a last instruction that begins the last pass: where it
 * would share SCT with the one before, the hardware often puts both on SCB already (where the
 * model is out of step with it), and a FENCB before an instruction on SCB costs a cycle; but there
 * too for one whose z or w would cost the extra cycle on SCT (RunCost). Not where SCB
 * then reads more registers than a last pass can at no cost. Also the
 * only instruction of a program ("FENCB; MOVR R0, c[0]", as the reference compiler has it).
 */
int RsxFpFinalFence(const RsxFpInsn *code, int n, unsigned long long outputs)
{
	const RsxFpInsn *last = &code[n - 1];
	Info *f;
	Run r;
	int i, fence;

	if(n < 1 || last->flow || last->op == RSX_FP_KIL || last->dst == RSX_FP_NO_DST ||
	   !((outputs >> (last->dstHalf ? last->dst >> 1 : last->dst)) & 1))
		return 0;
	for(i = 0; i < n; i++)
		if(code[i].flow)
			return 0;
	f = (Info *) malloc(n * sizeof(Info));
	RunInit(&r, n, 1, outputs);
	for(i = 0; i < n; i++) {
		Analyse(&code[i], &f[i]);
		RunPlace(&r, &f[i], i);
	}
	RunCost(&r, f, NULL, n, 1, outputs);
	fence = r.fence;
	RunFree(&r);
	free(f);
	return fence;
}

int RsxFpCountPasses(const RsxFpInsn *code, int n)
{
	Info *f = (Info *) malloc((n ? n : 1) * sizeof(Info));
	int i, passes;

	for(i = 0; i < n; i++)
		Analyse(&code[i], &f[i]);
	passes = CountInfo(f, NULL, n);
	free(f);
	return passes;
}

int RsxFpCountStretch(const RsxFpInsn *prog, int a, int b)
{
	int passes;

	afterFlow = a > 0 && prog[a - 1].flow;
	passes = RsxFpCountPasses(prog + a, b - a);
	afterFlow = 0;
	return passes;
}

/* RsxFpPassOrder's search: a partial order, its schedule and what is left. */
typedef struct BeamState {
	Sched s;
	int *perm, *preds;
	int *ready, nready;		/* the instructions that can come next, by number in BeamReady's rank */
	int rank;				/* where the greedy choices put it among the states (lower first) */
} BeamState;

/* RsxFpPassOrder: 0 greedy; 1 greedy without the limit of two registers written in a pass (before
   allocation every value has its own register); 2 the beam, without the limit too, ranking the
   fewest passes first; 3 the beam ranking the fewest SCT and SCB halves left free in the passes
   closed first. Each finds orders the others miss. */
int RsxFpPassOrderMode;

int RsxFpKillFirst;

#define BEAM_WIDTH 16
#define BEAM_FAN 3			/* the ready instructions each order goes on with */

/* The instructions waiting for each (edge[i * n + j]: j waits for i): list[off[i] .. off[i + 1]]. */
typedef struct WaitLists { int *off, *list; } WaitLists;

static void WaitListsInit(WaitLists *w, int n, const char *edge)
{
	int i, j, k = 0, cap = 4 * n + 16;

	w->off = (int *) malloc((n + 1) * sizeof(int));
	w->list = (int *) malloc(cap * sizeof(int));
	for(i = 0; i < n; i++) {
		const char *row = edge + (size_t) i * n;

		w->off[i] = k;
		for(j = i + 1; j < n && (row = (const char *) memchr(edge + (size_t) i * n + j, 1, n - j)) != NULL; j++) {
			j = (int) (row - (edge + (size_t) i * n));
			if(k == cap)
				w->list = (int *) realloc(w->list, (cap *= 2) * sizeof(int));
			w->list[k++] = j;
		}
	}
	w->off[n] = k;
}

static void WaitListsFree(WaitLists *w)
{
	free(w->off);
	free(w->list);
}

/* What goes first of the instructions that go in one pass (rank; numOf: where each is there): one something
   waits for, then the longest chain, then the first. */
static void PassRank(int n, const char *waited, const int *height, int *rank, int *numOf)
{
	int i, j;

	for(i = 0; i < n; i++) {
		for(j = i; j > 0 && (waited[i] != waited[rank[j - 1]] ? waited[i] > waited[rank[j - 1]] :
							 height[i] > height[rank[j - 1]]); j--)
			rank[j] = rank[j - 1];
		rank[j] = i;
	}
	for(i = 0; i < n; i++)
		numOf[rank[i]] = i;
}

/* Instruction i of the ready ones has been placed: takes it off the list and puts on it what
   waited for nothing else, all by their numbers numOf, in order. The number that are ready now. */
static int ReadyNext(const WaitLists *w, int i, const int *numOf, int *preds, int *ready, int nready)
{
	int j, k, x;

	for(k = 0; ready[k] != numOf[i]; k++)
		;
	for(nready--; k < nready; k++)
		ready[k] = ready[k + 1];
	for(x = w->off[i]; x < w->off[i + 1]; x++) {
		j = w->list[x];
		if(--preds[j])
			continue;
		for(k = nready++; k > 0 && ready[k - 1] > numOf[j]; k--)
			ready[k] = ready[k - 1];
		ready[k] = numOf[j];
	}
	return nready;
}

/* The BEAM_FAN best of the ready instructions of state b, best first as the greedy order has it, into cand (their
   number back): an instruction something waits for before one nothing does, then the earliest
   pass, then the longest chain, then the first. rank has all in the order that makes in one pass: where the
   best cannot be beaten, none after it can either. */
static int BeamReady(Sched *s, const Info *f, const int *rank, const int *ready, int nready, const char *waited,
					 const int *height, int *cand, int *key, Place *place, char *found)
{
	int i, j, c, nc = 0, pass, kv, fd;

	for(c = 0; c < nready; c++) {
		i = rank[ready[c]];
		kv = (!waited[i]) * 1000000 + s->curPass * 1000 - height[i];
		if(nc == BEAM_FAN && key[nc - 1] <= kv) {		/* no better, even in the pass reached */
			if(key[nc - 1] < kv)
				break;
			if(cand[nc - 1] < i)
				continue;
		}
		fd = !f[i].skip && Find(s, (Info *) &f[i], &place[i]);
		pass = fd ? place[i].pass : s->curPass;
		kv = (!waited[i]) * 1000000 + pass * 1000 - height[i];
		found[i] = (char) fd;
		if(nc == BEAM_FAN) {
			if(key[nc - 1] < kv || (key[nc - 1] == kv && cand[nc - 1] < i))
				continue;
			nc--;
		}
		for(j = nc++; j > 0 && (key[j - 1] > kv || (key[j - 1] == kv && cand[j - 1] > i)); j--) {
			key[j] = key[j - 1];
			cand[j] = cand[j - 1];
		}
		key[j] = kv;
		cand[j] = i;
	}
	return nc;
}

/* The SCT and SCB halves left free in the passes of s before pass upto (those passes are closed:
   the order places nothing before the pass it reached). */
static int BeamWaste(const Sched *s, int upto)
{
	int p, w = 0, u;

	for(p = 0; p < upto; p++) {
		if(p >= s->npass) {
			w += 4;
			continue;
		}
		u = s->pass[p].used[SCT];
		w += 2 - (u & 1) - (u >> 1 & 1);
		u = s->pass[p].used[SCB];
		w += 2 - (u & 1) - (u >> 1 & 1);
	}
	return w;
}

/*
 * RsxFpPassOrder with a beam: at each step the width best partial orders (the fewest passes so
 * far, then the furthest pass reached, then the greedy order's preference) each go on with their
 * three best ready instructions. The greedy order fills each pass as it comes; a search finds
 * where taking a later instruction first leaves room (FXAA: the reference compiler keeps SCT
 * free for its input copies).
 */
static int BeamOrder(const Info *f, int n, const WaitLists *wait, const char *waited, const int *height, int width,
					 int waste, int *perm)
{
	int *rank = (int *) malloc((n + 1) * sizeof(int)), *numOf = (int *) malloc((n + 1) * sizeof(int));
	int fan = BEAM_FAN, cap = width * fan, nb = 1, nn, i, j, k, t, c, step, *cand, *key, *sc2, ok = 0, np, cp;
	long long *sc1;
	BeamState *cur = (BeamState *) calloc(cap, sizeof(BeamState));
	BeamState *nxt = (BeamState *) calloc(cap, sizeof(BeamState));
	BeamState *swap;
	Place *place = (Place *) malloc((n + 1) * sizeof(Place));
	char *found = (char *) malloc(n + 1);
	/* the children of a step: parent, instruction, its place (if found), greedy rank */
	int *chParent = (int *) malloc(cap * sizeof(int)), *chInsn = (int *) malloc(cap * sizeof(int));
	int *chRank = (int *) malloc(cap * sizeof(int));
	char *chFound = (char *) malloc(cap);
	Place *chPlace = (Place *) malloc(cap * sizeof(Place));

	cand = (int *) malloc(fan * sizeof(int));
	key = (int *) malloc(fan * sizeof(int));
	sc1 = (long long *) malloc(cap * sizeof(long long));
	sc2 = (int *) malloc(cap * sizeof(int));
	for(i = 0; i < cap; i++) {
		cur[i].perm = (int *) malloc((n + 1) * sizeof(int));
		cur[i].preds = (int *) malloc((n + 1) * sizeof(int));
		cur[i].ready = (int *) malloc((n + 1) * sizeof(int));
		nxt[i].perm = (int *) malloc((n + 1) * sizeof(int));
		nxt[i].preds = (int *) malloc((n + 1) * sizeof(int));
		nxt[i].ready = (int *) malloc((n + 1) * sizeof(int));
	}
	PassRank(n, waited, height, rank, numOf);
	SchedInit(&cur[0].s);
	memset(cur[0].preds, 0, (n + 1) * sizeof(int));
	for(i = 0; i < wait->off[n]; i++)
		cur[0].preds[wait->list[i]]++;
	for(i = cur[0].nready = 0; i < n; i++)
		if(!cur[0].preds[rank[i]])
			cur[0].ready[cur[0].nready++] = i;
	for(step = 0; step < n; step++) {
		nn = 0;
		for(t = 0; t < nb; t++) {
			BeamState *b = &cur[t];

			c = BeamReady(&b->s, f, rank, b->ready, b->nready, waited, height, cand, key, place, found);
			if(!c)
				goto out;
			for(k = 0; k < c; k++) {
				/* only an alternative as good as the first in its class (no sink before a non-sink) */
				if(k && key[k] / 1000000 != key[0] / 1000000)
					break;
				/* its passes and pass after the commit, without making it: Find adds no pass the
				   searches above did not, Commit those of its place */
				np = b->s.npass;
				if(found[cand[k]]) {
					if(place[cand[k]].pass + 1 > np)
						np = place[cand[k]].pass + 1;
					for(i = 0; i < place[cand[k]].n; i++)
						if(place[cand[k]].pass + place[cand[k]].dp[i] + 1 > np)
							np = place[cand[k]].pass + place[cand[k]].dp[i] + 1;
					cp = place[cand[k]].pass;
					chPlace[nn] = place[cand[k]];
				} else
					cp = b->s.curPass;
				if(waste)
					sc1[nn] = ((long long) BeamWaste(&b->s, cp) << 40) + ((long long) np << 20) + cp;
				else
					sc1[nn] = (long long) np * 64 + cp;
				chParent[nn] = t;
				chInsn[nn] = cand[k];
				chFound[nn] = found[cand[k]];
				chRank[nn] = t * fan + k;
				nn++;
			}
		}
		/* the width best of the nn into cur */
		for(i = 0; i < nn; i++)
			sc2[i] = i;
		for(i = 1; i < nn; i++)
			for(j = i; j > 0 && (sc1[sc2[j - 1]] > sc1[sc2[j]] ||
			     (sc1[sc2[j - 1]] == sc1[sc2[j]] && chRank[sc2[j - 1]] > chRank[sc2[j]])); j--) {
				k = sc2[j];
				sc2[j] = sc2[j - 1];
				sc2[j - 1] = k;
			}
		nb = nn < width ? nn : width;
		for(i = 0; i < nb; i++) {
			BeamState *b = &cur[chParent[sc2[i]]], *d = &nxt[i];
			int ii = chInsn[sc2[i]];

			SchedCopyFrom(&d->s, &b->s, waste || !b->s.curPass ? 0 : b->s.curPass - 1);
			memcpy(d->perm, b->perm, step * sizeof(int));
			memcpy(d->preds, b->preds, n * sizeof(int));
			memcpy(d->ready, b->ready, b->nready * sizeof(int));
			if(chFound[sc2[i]])
				Commit(&d->s, &f[ii], &chPlace[sc2[i]]);
			d->perm[step] = ii;
			d->nready = ReadyNext(wait, ii, numOf, d->preds, d->ready, b->nready);
			d->rank = chRank[sc2[i]];
		}
		swap = cur;
		cur = nxt;
		nxt = swap;
	}
	memcpy(perm, cur[0].perm, n * sizeof(int));
	ok = 1;
out:
	for(i = 0; i < cap; i++) {
		SchedFree(&cur[i].s);
		SchedFree(&nxt[i].s);
		free(cur[i].perm);
		free(cur[i].preds);
		free(cur[i].ready);
		free(nxt[i].perm);
		free(nxt[i].preds);
		free(nxt[i].ready);
	}
	free(rank);
	free(numOf);
	free(cur);
	free(nxt);
	free(cand);
	free(key);
	free(sc1);
	free(sc2);
	free(place);
	free(found);
	free(chParent);
	free(chInsn);
	free(chRank);
	free(chFound);
	free(chPlace);
	return ok;
}

/* BeamOrder's last results: the rounds of candidates (AllocateAndScheduleFp) order the same code
   again. */
#define BEAM_MEMO 4

typedef struct BeamMemo {
	RsxFpInsn *code;
	WaitLists wait;
	int *height, *perm;
	int n, afterFlow, mode, ok;
} BeamMemo;

static BeamMemo beamMemo[BEAM_MEMO];
static int beamMemoNext;

static BeamMemo *BeamMemoFind(const RsxFpInsn *code, int n, const WaitLists *wait, const int *height)
{
	int i;

	for(i = 0; i < BEAM_MEMO; i++) {
		BeamMemo *m = &beamMemo[i];

		if(m->code && m->n == n && m->afterFlow == afterFlow && m->mode == RsxFpPassOrderMode &&
		   !memcmp(m->code, code, n * sizeof(RsxFpInsn)) && !memcmp(m->height, height, n * sizeof(int)) &&
		   !memcmp(m->wait.off, wait->off, (n + 1) * sizeof(int)) &&
		   !memcmp(m->wait.list, wait->list, wait->off[n] * sizeof(int)))
			return m;
	}
	return NULL;
}

static void BeamMemoAdd(const RsxFpInsn *code, int n, const WaitLists *wait, const int *height, const int *perm, int ok)
{
	BeamMemo *m = &beamMemo[beamMemoNext];

	beamMemoNext = (beamMemoNext + 1) % BEAM_MEMO;
	free(m->code);
	WaitListsFree(&m->wait);
	free(m->height);
	free(m->perm);
	m->code = (RsxFpInsn *) malloc((n + 1) * sizeof(RsxFpInsn));
	m->wait.off = (int *) malloc((n + 1) * sizeof(int));
	m->wait.list = (int *) malloc((wait->off[n] + 1) * sizeof(int));
	m->height = (int *) malloc((n + 1) * sizeof(int));
	m->perm = (int *) malloc((n + 1) * sizeof(int));
	memcpy(m->code, code, n * sizeof(RsxFpInsn));
	memcpy(m->wait.off, wait->off, (n + 1) * sizeof(int));
	memcpy(m->wait.list, wait->list, wait->off[n] * sizeof(int));
	memcpy(m->height, height, n * sizeof(int));
	if(ok)
		memcpy(m->perm, perm, n * sizeof(int));
	m->n = n;
	m->afterFlow = afterFlow;
	m->mode = RsxFpPassOrderMode;
	m->ok = ok;
}

int RsxFpPassOrder(const RsxFpInsn *code, int n, const char *edge, const int *height, int *perm)
{
	Info *f;
	Sched s;
	Place pl, bestPl;
	WaitLists wait;
	int *preds, *ready, *rank, *numOf, nready = 0, i, j, k, best, bestPass, pass, bestFound = 0, fd;
	char *waited;

	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &code[i];

		if(in->flow)
			return 0;
		if(in->dst != RSX_FP_NO_DST && (in->dstHalf ? in->dst / 2 : in->dst) >= NREGS)
			return 0;
		for(k = 0; k < in->nsrc; k++)
			if(in->src[k].type == RSX_FP_SRC_TEMP && (in->src[k].half ? in->src[k].index / 2 : in->src[k].index) >= NREGS)
				return 0;
	}
	f = (Info *) malloc((n ? n : 1) * sizeof(Info));
	preds = (int *) calloc(n + 1, sizeof(int));
	ready = (int *) malloc((n + 1) * sizeof(int));
	waited = (char *) calloc(n + 1, 1);
	WaitListsInit(&wait, n, edge);
	for(i = 0; i < n; i++) {
		Analyse(&code[i], &f[i]);
		waited[i] = wait.off[i + 1] > wait.off[i];
		for(j = wait.off[i]; j < wait.off[i + 1]; j++)
			preds[wait.list[j]]++;
	}
	beamLoose = RsxFpPassOrderMode != 0;
	if(RsxFpPassOrderMode >= 2) {
		BeamMemo *m = BeamMemoFind(code, n, &wait, height);
		int ok;

		if(m)
			ok = m->ok;
		else {
			ok = BeamOrder(f, n, &wait, waited, height, BEAM_WIDTH, RsxFpPassOrderMode == 3, perm);
			BeamMemoAdd(code, n, &wait, height, perm, ok);
		}
		if(m && ok)
			memcpy(perm, m->perm, n * sizeof(int));
		if(!ok)
			goto greedy;
		k = n;
		goto done;
	}
greedy:
	/* what goes first of those in one pass: an instruction something waits for, then the longest
	   chain, then the first. An instruction nothing waits for goes only when nothing else is ready:
	   early, it fills a place at no gain and holds its result longer (an output's write takes the
	   output register from there) */
	SchedInit(&s);
	rank = (int *) malloc((n + 1) * sizeof(int));
	numOf = (int *) malloc((n + 1) * sizeof(int));
	PassRank(n, waited, height, rank, numOf);
	/* ready: those ready now, by number in rank */
	for(i = 0; i < n; i++)
		if(!preds[rank[i]])
			ready[nready++] = i;
	for(k = 0; k < n; k++) {
		best = -1;
		bestPass = 0;
		for(j = 0; j < nready; j++) {
			i = rank[ready[j]];
			if(best >= 0 && (waited[i] != waited[best] || bestPass == s.curPass))
				break;			/* none better, even in the pass reached */
			fd = !f[i].skip && Find(&s, &f[i], &pl);
			pass = fd ? pl.pass : s.curPass;
			if(best < 0 || pass < bestPass) {
				best = i;
				bestPass = pass;
				bestPl = pl;
				bestFound = fd;
			}
		}
		if(best < 0)
			break;
		if(bestFound)
			Commit(&s, &f[best], &bestPl);
		perm[k] = best;
		/* off the list, and on it what waited for nothing else */
		for(j = 0; ready[j] != numOf[best]; j++)
			;
		for(nready--; j < nready; j++)
			ready[j] = ready[j + 1];
		for(i = wait.off[best]; i < wait.off[best + 1]; i++) {
			if(--preds[wait.list[i]])
				continue;
			for(j = nready++; j > 0 && ready[j - 1] > numOf[wait.list[i]]; j--)
				ready[j] = ready[j - 1];
			ready[j] = numOf[wait.list[i]];
		}
	}
	free(rank);
	free(numOf);
	SchedFree(&s);
done:
	beamLoose = 0;
	WaitListsFree(&wait);
	free(f);
	free(preds);
	free(ready);
	free(waited);
	return k == n;
}

/* The passes behind (SELF_BACK instructions) in which a register read may be saved, and how far on a
   pass saved has to last. */
#define SELF_BACK 16
#define SELF_AHEAD 16

typedef struct SelfRun {
	const Info *f;
	int n;
	Sched s;						/* before instruction i */
	int i;
	Sched snap[SELF_BACK];			/* before those before it, each in front of its copies */
	int *pass;						/* where each went */
	unsigned char *out;
	RsxFpSelfCopy *copy;			/* in order of at */
	Info *copyInfo;
	int ncopy;
} SelfRun;

/* Places instruction i, its copies first; returns its pass. */
static int SelfPlace(const SelfRun *r, Sched *s, int i, Place *pl)
{
	int k;

	for(k = 0; k < r->ncopy; k++)
		if(r->copy[k].at == i && Find(s, &r->copyInfo[k], pl))
			Commit(s, &r->copyInfo[k], pl);
	if(!r->f[i].skip && Find(s, &r->f[i], pl))
		Commit(s, &r->f[i], pl);
	else
		pl->pass = -1;
	return pl->pass;
}

/* The elements f reads of register reg. */
static int SelfReads(const Info *f, int reg)
{
	int c, k, parts = 0, mask = 0;

	for(k = 0; k < 3; k++)
		if(f->srcReg[k] == 1ull << reg)
			parts |= f->srcParts[k];
	for(c = 0; c < 4; c++)
		if((parts >> 2 * c) & 3)
			mask |= 1 << c;
	return mask;
}

/* Instruction i began a pass. With copy c (g) for the pass before, do the instructions from i on get to
   SELF_AHEAD later a pass earlier? (Not always at once: a register SCB does not read there leaves SCT of
   the next pass one more, and that a half of SCT to those after.) */
static int SelfSaves(SelfRun *r, int i, const RsxFpSelfCopy *c, const Info *g, int *plain)
{
	Sched s;
	Place pl;
	int j, end = i + SELF_AHEAD < r->n ? i + SELF_AHEAD : r->n - 1, saves = 0;

	memset(&s, 0, sizeof(s));
	SchedCopy(&s, &r->snap[c->at % SELF_BACK]);
	for(j = 0; j < r->ncopy; j++)
		if(r->copy[j].at == c->at && Find(&s, &r->copyInfo[j], &pl))
			Commit(&s, &r->copyInfo[j], &pl);
	if(Find(&s, g, &pl)) {
		Commit(&s, g, &pl);
		if(!r->f[c->at].skip && Find(&s, &r->f[c->at], &pl))
			Commit(&s, &r->f[c->at], &pl);
		for(j = c->at + 1; j <= end; j++)
			SelfPlace(r, &s, j, &pl);
		if(*plain < 0) {			/* (the same without it, once for all copies tried) */
			Sched t;

			memset(&t, 0, sizeof(t));
			SchedCopy(&t, &r->s);
			for(j = i + 1; j <= end; j++)
				SelfPlace(r, &t, j, &pl);
			*plain = t.curPass;
			SchedFree(&t);
		}
		saves = s.curPass < *plain;
	}
	SchedFree(&s);
	return saves;
}

/* Instruction i began a pass (r->s: behind it). A copy for the pass before that saves this one. */
static int SelfFind(SelfRun *r, int i, RsxFpSelfCopy *found, Info *info)
{
	unsigned long long regs = r->f[i].regs;
	int p = -1, j, at, reg, t, k, tried[3], plain = -1, low = i - SELF_BACK + 1;

	for(j = i - 1; j >= 0 && j >= low && p < 0; j--)
		p = r->pass[j];
	if(p < 0)
		return 0;
	/* it goes before all of that pass but what is on SCT */
	for(at = i, j = i - 1; j >= 0 && j >= low && (r->pass[j] == p || r->pass[j] < 0); j--)
		if(r->pass[j] == p && r->out[j] != SCT)
			at = j;
	if(at == i || (j >= 0 && j < low))
		return 0;
	for(j = at; j < i; j++)
		if(r->pass[j] == p && r->out[j] == SCB)
			regs |= r->f[j].regs;
	for(reg = 0; regs >> reg; reg++) {
		int before = 0, all;

		if(!((regs >> reg) & 1))
			continue;
		for(j = at; j < i; j++) {
			if(r->pass[j] == p && r->out[j] == SCB)
				before |= SelfReads(&r->f[j], reg);
			if(r->f[j].dreg == reg)
				break;
		}
		all = before | (j == i ? SelfReads(&r->f[i], reg) : 0);
		tried[0] = before;
		tried[1] = all;
		tried[2] = j == i ? SelfReads(&r->f[i], reg) : 0;
		for(t = 0; t < 3; t++) {
			RsxFpInsn mov;

			for(k = 0; k < t && tried[k] != tried[t]; k++)
				;
			if(!tried[t] || k < t)
				continue;
			RsxFpInitInsn(&mov);
			mov.op = RSX_FP_MOV;
			mov.dst = reg;
			mov.mask = tried[t];
			mov.nsrc = 1;
			mov.src[0].type = RSX_FP_SRC_TEMP;
			mov.src[0].index = reg;
			for(k = 0; k < 4; k++)
				mov.src[0].swz[k] = (unsigned char) k;
			Analyse(&mov, info);
			found->at = at;
			found->reg = reg;
			found->mask = tried[t];
			if(SelfSaves(r, i, found, info, &plain))
				return 1;
		}
	}
	return 0;
}

int RsxFpSelfCopies(const RsxFpInsn *prog, int a, int b, RsxFpSelfCopy *copy, int max)
{
	SelfRun r;
	Info *f, info;
	RsxFpSelfCopy c;
	Place pl;
	int i, k, n = b - a;

	if(n < 2 || max < 1)
		return 0;
	memset(&r, 0, sizeof(r));
	afterFlow = a > 0 && prog[a - 1].flow;
	f = (Info *) malloc(n * sizeof(Info));
	r.f = f;
	r.n = n;
	r.pass = (int *) malloc(n * sizeof(int));
	r.out = (unsigned char *) malloc(n);
	r.copy = copy;
	r.copyInfo = (Info *) malloc(max * sizeof(Info));
	for(i = 0; i < n; i++)
		Analyse(&prog[a + i], &f[i]);
	SchedInit(&r.s);
	afterFlow = 0;
	for(i = 0; i < n; i++) {
		int was = r.s.curPass;

		SchedPack(&r.snap[i % SELF_BACK], &r.s);
		r.pass[i] = SelfPlace(&r, &r.s, i, &pl);
		r.out[i] = pl.out;
		if(r.pass[i] <= was || r.ncopy == max || !SelfFind(&r, i, &c, &info))
			continue;
		/* again from there, with it (behind the copies already there) */
		for(k = r.ncopy; k > 0 && copy[k - 1].at > c.at; k--) {
			copy[k] = copy[k - 1];
			r.copyInfo[k] = r.copyInfo[k - 1];
		}
		copy[k] = c;
		r.copyInfo[k] = info;
		r.ncopy++;
		SchedCopy(&r.s, &r.snap[c.at % SELF_BACK]);
		i = c.at - 1;
	}
	for(k = 0; k < r.ncopy; k++)
		copy[k].at += a;
	for(i = 0; i < SELF_BACK; i++)
		free(r.snap[i].pass);
	SchedFree(&r.s);
	free(r.copyInfo);
	free(r.out);
	free(r.pass);
	free(f);
	return r.ncopy;
}

/* What ends the stretch before prog[b]: 1 the program's end, TAIL_BRANCH a branch on the condition
   register, 0 anything else. */
static int StretchTail(const RsxFpInsn *prog, int n, int b)
{
	if(b < n && prog[b].flow && prog[b].cond != RSX_FP_COND_TR &&
	   (prog[b].op == RSX_FP_BRK || prog[b].op == RSX_FP_IFE || prog[b].op == RSX_FP_RET || prog[b].op == RSX_FP_CAL))
		return TAIL_BRANCH;
	return b == n;
}

/* RsxFpStretchCycles's last stretches, instruction by instruction: a pass trying changes one by one
   asks again and again for a stretch with one or two of them changed. The places before the first
   changed are as they were: from the snapshot before it on, all are placed again. */
#define STRETCH_MEMO 4
#define STRETCH_SNAP 4		/* instructions from one snapshot to the next */

typedef struct StretchMemo {
	RsxFpInsn *code;
	Info *info;
	int a, n, cap, placed, strict, dotHalf1;
	/* the stretch costed last: */
	int m, tail, afterFlow, cost;
	unsigned long long outputs;
	Place *at;
	struct { Sched s; int prevPass, lastI; } *snap;		/* before instructions 0, STRETCH_SNAP, ... */
} StretchMemo;

static StretchMemo stretchMemo[STRETCH_MEMO];
static int stretchMemoNext;

/* The analyses of a stretch; in *first the first instruction not as before, m for none. */
static StretchMemo *StretchInfo(const RsxFpInsn *code, int a, int m, int *first)
{
	StretchMemo *t = NULL;
	int i;

	for(i = 0; i < STRETCH_MEMO && !t; i++)
		if(stretchMemo[i].code && stretchMemo[i].a == a)
			t = &stretchMemo[i];
	if(!t) {
		t = &stretchMemo[stretchMemoNext];
		stretchMemoNext = (stretchMemoNext + 1) % STRETCH_MEMO;
		t->n = t->m = 0;
	}
	if(m > t->cap || !t->code) {
		int had = (t->cap + STRETCH_SNAP - 1) / STRETCH_SNAP, nsnap;

		t->cap = m + 16;
		nsnap = (t->cap + STRETCH_SNAP - 1) / STRETCH_SNAP;
		t->code = (RsxFpInsn *) realloc(t->code, t->cap * sizeof(RsxFpInsn));
		t->info = (Info *) realloc(t->info, t->cap * sizeof(Info));
		t->at = (Place *) realloc(t->at, t->cap * sizeof(Place));
		t->snap = realloc(t->snap, nsnap * sizeof(*t->snap));
		memset(t->snap + had, 0, (nsnap - had) * sizeof(*t->snap));
	}
	if(t->placed != RsxFpLiteralsPlaced || t->strict != (RsxFpStrict | strictOrder | RsxFpJoinedReads << 8) ||
	   t->dotHalf1 != RsxFpDotHalf1)
		t->n = 0;		/* (what Analyse goes by besides the instruction) */
	*first = m;
	for(i = 0; i < m; i++) {
		if(i < t->n && !memcmp(&t->code[i], &code[i], sizeof(RsxFpInsn)))
			continue;
		if(*first == m)
			*first = i;
		memcpy(&t->code[i], &code[i], sizeof(RsxFpInsn));
		Analyse(&code[i], &t->info[i]);
	}
	if(m > t->n)
		t->n = m;		/* (those after a shorter stretch's end are still good) */
	t->a = a;
	t->placed = RsxFpLiteralsPlaced;
	t->strict = RsxFpStrict | strictOrder | RsxFpJoinedReads << 8;
	t->dotHalf1 = RsxFpDotHalf1;
	return t;
}

/* Cost of the stretch, whose first instruction not as before is number first. */
static int StretchCost(StretchMemo *t, int m, int first, int tail, unsigned long long outputs)
{
	Run r;
	int i, from;

	if(t->afterFlow != afterFlow)
		t->m = 0;
	if(first == m && t->m == m && m && t->tail == tail && t->outputs == outputs)
		return t->cost;
	RunInit(&r, m, tail, outputs);
	/* (the last one's place depends on its being that) */
	from = first < t->m - 1 ? first : t->m - 1;
	if(from > m - 1)
		from = m - 1;
	if(from > 0) {
		from -= from % STRETCH_SNAP;
		SchedCopy(&r.s, &t->snap[from / STRETCH_SNAP].s);
		r.prevPass = t->snap[from / STRETCH_SNAP].prevPass;
		r.lastI = t->snap[from / STRETCH_SNAP].lastI;
		memcpy(r.at, t->at, from * sizeof(Place));
	} else
		from = 0;
	for(i = from; i < m; i++) {
		if(i % STRETCH_SNAP == 0 && (i > from || !i)) {
			SchedPack(&t->snap[i / STRETCH_SNAP].s, &r.s);
			t->snap[i / STRETCH_SNAP].prevPass = r.prevPass;
			t->snap[i / STRETCH_SNAP].lastI = r.lastI;
		}
		RunPlace(&r, &t->info[i], i);
	}
	memcpy(t->at + from, r.at + from, (m - from) * sizeof(Place));
	t->cost = RunCost(&r, t->info, NULL, m, tail, outputs);
	t->m = m;
	t->tail = tail;
	t->afterFlow = afterFlow;
	t->outputs = outputs;
	RunFree(&r);
	return t->cost;
}

int RsxFpStretchCycles(const RsxFpInsn *prog, int n, int a, int b, unsigned long long outputs)
{
	StretchMemo *t;
	int cycles, first;

	afterFlow = a > 0 && prog[a - 1].flow;
	t = StretchInfo(prog + a, a, b - a, &first);
	cycles = StretchCost(t, b - a, first, StretchTail(prog, n, b), outputs);
	afterFlow = 0;
	return cycles;
}

/* For each instruction of prog[a..b), a straight-line stretch as in RsxFpStretchCycles: the one before
   it (its index in prog) whose constant has to agree with its own, being on SCB or on SCT of the same
   pass, or -1. */
void RsxFpConstPairs(const RsxFpInsn *prog, int n, int a, int b, unsigned long long outputs, int *with)
{
	int m = b - a, i, j, tail = StretchTail(prog, n, b);
	Info *f = (Info *) malloc((m > 0 ? m : 1) * sizeof(Info));
	Run r;

	afterFlow = a > 0 && prog[a - 1].flow;
	RunInit(&r, m, tail, outputs);
	for(i = 0; i < m; i++) {
		Analyse(&prog[a + i], &f[i]);
		RunPlace(&r, &f[i], i);
	}
	RunCost(&r, f, NULL, m, tail, outputs);		/* (may place the last one again) */
	afterFlow = 0;
	for(i = 0; i < m; i++) {
		with[i] = -1;
		if(r.at[i].pass < 0 || !f[i].konst.mask || r.at[i].out != SCB)
			continue;
		for(j = i - 1; j >= 0 && with[i] < 0; j--)
			if(r.at[j].pass == r.at[i].pass && r.at[j].out == SCB && f[j].konst.mask)
				with[i] = a + j;
	}
	RunFree(&r);
	free(f);
}

/*
 * The cost of a stretch in one form after another, each a few instructions different from the one
 * kept (code generation's walk, WalkFp). Of the form kept (base) there are the analysis of each
 * instruction, its place, and the state before every WALK_SNAP-th. Another form goes on from the
 * last of these before its first change; behind its last change, where the instructions to come are
 * placed as in base (SchedLater), it takes what base does.
 */
#define WALK_SNAP 2

typedef struct WalkSnap {
	Sched s;
	int prevPass, lastI, alone;
	KeySet live;			/* the parts base reads from here on, before it writes them */
} WalkSnap;

struct RsxFpWalk {
	int a, m, tail, afterFlow;
	unsigned long long outputs;
	RsxFpInsn *base, *form;		/* the form kept, the one asked for last */
	Info *info;					/* the analyses: base's, then what is new in form */
	int *order;					/* where in info form's are */
	int first, last;			/* the first and the last instruction form has different, m and -1 for none */
	int from, to;				/* form was placed from instruction from up to to */
	int cost, formCost;
	int lastPass;				/* base's last pass */
	Run r;						/* form's places */
	Place *at;					/* base's */
	WalkSnap *snap, *next;		/* before instructions 0, WALK_SNAP, ...: base's, form's */
};

/* What base reads from its snapshots on, those up to number k (what is behind them is as it was, and
   so are the instructions before number first). */
static void WalkLive(RsxFpWalk *w, int k, int first)
{
	KeySet live;
	int i, end = (k + 1) * WALK_SNAP;

	if(end >= w->m) {
		end = w->m;
		memset(&live, 0, sizeof(live));
	} else
		live = w->snap[k + 1].live;
	for(i = end - 1; i >= 0; i--) {
		LiveBefore(&live, &w->info[i]);
		if(i % WALK_SNAP)
			continue;
		if(i <= first && !memcmp(&w->snap[i / WALK_SNAP].live, &live, sizeof(live)))
			break;
		w->snap[i / WALK_SNAP].live = live;
	}
}

/* Places form's instructions from number from on; -1: as base from w->to on, or the cost, or
   where that is above limit any number above it. */
static int WalkPlace(RsxFpWalk *w, int from, int limit)
{
	Run *r = &w->r;
	const WalkSnap *n = &w->snap[from / WALK_SNAP];
	int i, m = w->m;

	w->from = from;
	SchedCopy(&r->s, &n->s);
	r->prevPass = n->prevPass;
	r->lastI = n->lastI;
	r->alone = n->alone;
	for(i = from; i < m; i++) {
		if(i % WALK_SNAP == 0 && i > from) {
			WalkSnap *x = &w->next[i / WALK_SNAP];

			if(i > w->last && w->snap[i / WALK_SNAP].s.curPass < w->lastPass &&
			   SchedLater(&r->s, &w->snap[i / WALK_SNAP].s, &w->snap[i / WALK_SNAP].live)) {
				int late = r->s.curPass - w->snap[i / WALK_SNAP].s.curPass;

				w->to = i;
				if(!late)
					return -1;
				if(w->cost + late > limit)
					return limit + 1;		/* all that comes as in base, but later */
			}
			SchedPack(&x->s, &r->s);
			x->prevPass = r->prevPass;
			x->lastI = r->lastI;
			x->alone = r->alone;
		}
		RunPlace(r, &w->info[w->order[i]], i);
		if(r->lastI >= 0 && r->s.curPass >= limit)		/* (nothing placed: no pass) */
			return limit + 1;
	}
	w->to = m;
	memcpy(r->at, w->at, from * sizeof(Place));
	return RunCost(r, w->info, w->order, m, w->tail, w->outputs);
}

RsxFpWalk *RsxFpWalkOpen(const RsxFpInsn *prog, int n, int a, int b, unsigned long long outputs)
{
	RsxFpWalk *w = (RsxFpWalk *) calloc(1, sizeof(RsxFpWalk));
	int i, m = b - a, nsnap = (m + WALK_SNAP - 1) / WALK_SNAP;

	w->a = a;
	w->m = m;
	w->tail = StretchTail(prog, n, b);
	w->afterFlow = a > 0 && prog[a - 1].flow;
	w->outputs = outputs;
	w->base = (RsxFpInsn *) malloc(2 * m * sizeof(RsxFpInsn));
	w->form = w->base + m;
	memcpy(w->base, prog + a, m * sizeof(RsxFpInsn));
	memcpy(w->form, prog + a, m * sizeof(RsxFpInsn));
	w->info = (Info *) malloc(2 * m * sizeof(Info));
	w->order = (int *) malloc(m * sizeof(int));
	for(i = 0; i < m; i++) {
		Analyse(&w->base[i], &w->info[i]);
		w->order[i] = i;
	}
	w->at = (Place *) calloc(m, sizeof(Place));
	w->snap = (WalkSnap *) calloc(nsnap, sizeof(WalkSnap));
	w->next = (WalkSnap *) calloc(nsnap, sizeof(WalkSnap));
	afterFlow = w->afterFlow;
	RunInit(&w->r, m, w->tail, outputs);
	afterFlow = 0;
	SchedPack(&w->snap[0].s, &w->r.s);
	w->snap[0].lastI = -1;
	/* base's own places: as a form all of which is new */
	w->first = 0;
	w->last = m - 1;
	w->formCost = WalkPlace(w, 0, 1 << 30);
	RsxFpWalkKeep(w, NULL, NULL);
	return w;
}

/* The cycles of the stretch as prog has it now (RsxFpStretchCycles), or any number above limit where
   they are more than that. Only instructions from .. to (numbers in prog) may differ from the form kept. */
int RsxFpWalkCost(RsxFpWalk *w, const RsxFpInsn *prog, int limit, int from, int to)
{
	int i, m = w->m;

	prog += w->a;
	w->first = m;
	w->last = -1;
	for(i = from - w->a; i <= to - w->a; i++) {
		if(!memcmp(&prog[i], &w->base[i], sizeof(RsxFpInsn)))
			continue;
		if(w->first == m)
			w->first = i;
		w->last = i;
		w->form[i] = prog[i];
		/* (one moved has those it passed a place further up or down) */
		if(i > 0 && !memcmp(&prog[i], &w->base[i - 1], sizeof(RsxFpInsn)))
			w->order[i] = i - 1;
		else if(i + 1 < m && !memcmp(&prog[i], &w->base[i + 1], sizeof(RsxFpInsn)))
			w->order[i] = i + 1;
		else {
			w->order[i] = m + i;
			Analyse(&prog[i], &w->info[m + i]);
		}
	}
	if(w->first == m) {
		w->from = w->to = 0;
		return w->formCost = w->cost;
	}
	afterFlow = w->afterFlow;
	w->formCost = WalkPlace(w, w->first / WALK_SNAP * WALK_SNAP, limit);
	afterFlow = 0;
	if(w->formCost < 0)
		w->formCost = w->cost;
	return w->formCost;
}

/* The form kept goes on from instruction w->to as base did (SchedLater), but parts nothing read there
   may have been ready at other times: the snapshots from there on get those of the form (its state at
   w->to is still in w->r), up to where each part is written again. A later form may read them. */
static void WalkReady(RsxFpWalk *w)
{
	const Sched *s = &w->r.s;
	KeySet differ;
	int i, k, key, any, hi;

	memset(&differ, 0, sizeof(differ));
	for(k = w->to / WALK_SNAP; k * WALK_SNAP < w->m; k++) {
		Sched *t = &w->snap[k].s;

		if(k * WALK_SNAP == w->to) {
			hi = s->hi > t->hi ? s->hi : t->hi;
			for(key = 0; key < hi; key++)
				if(s->ready[key] != t->ready[key])
					KeyAdd(&differ, key);
			for(key = CC_KEY; key < CC_KEY + 4; key++)
				if(s->ready[key] != t->ready[key])
					KeyAdd(&differ, key);
		} else {
			for(i = (k - 1) * WALK_SNAP; i < k * WALK_SNAP; i++)
				for(key = 0; w->at[i].pass >= 0 && key < w->info[i].nWriteKeys; key++)
					differ.w[w->info[i].writeKey[key] >> 5] &= ~(1u << (w->info[i].writeKey[key] & 31));
		}
		any = 0;
		for(key = NextKey(&differ, 0); key >= 0; key = NextKey(&differ, key + 1)) {
			t->ready[key] = s->ready[key];
			if(key < CC_KEY && key >= t->hi)
				t->hi = key + 1;
			any = 1;
		}
		if(!any)
			break;
	}
}

/* The form asked for last, no dearer than its limit, is the one kept from here on. first .. last
   (or NULL) grows to take in the instructions that changes. */
void RsxFpWalkKeep(RsxFpWalk *w, int *first, int *last)
{
	Info up, was;
	int i, k;

	if(first && w->first <= w->last) {
		if(w->a + w->first < *first)
			*first = w->a + w->first;
		if(w->a + w->last > *last)
			*last = w->a + w->last;
	}
	if(w->first > w->last)
		return;
	if(w->first > 0)
		up = w->info[w->first - 1];
	for(i = w->first; i <= w->last; i++) {
		was = w->info[i];
		if(w->order[i] == i - 1)
			w->info[i] = up;
		else if(w->order[i] != i)
			w->info[i] = w->info[w->order[i]];
		if(w->order[i] != i)
			w->base[i] = w->form[i];
		w->order[i] = i;
		up = was;
	}
	memcpy(w->at + w->from, w->r.at + w->from, (w->to - w->from) * sizeof(Place));
	for(k = w->from / WALK_SNAP + 1; k * WALK_SNAP < w->to; k++) {
		WalkSnap t = w->snap[k];

		w->snap[k] = w->next[k];
		w->snap[k].live = t.live;
		w->next[k] = t;
	}
	if(w->to < w->m)
		WalkReady(w);
	WalkLive(w, w->last / WALK_SNAP, w->first);
	w->cost = w->formCost;
	if(w->to == w->m)
		w->lastPass = w->r.s.curPass;
	w->first = w->m;
	w->last = -1;
}

/* Does what is placed at at take SCT1 in pass p? */
static int OnSct1(const Place *at, int p)
{
	int j;

	for(j = 0; j < at->n && at->pass >= 0; j++)
		if(at->unit[j] == SCT && (at->halves[j] & 2) && at->pass + at->dp[j] == p)
			return 1;
	return 0;
}

/* How many of the TXPs kept have another instruction on SCT1 of the pass they look up in. The passes
   are the same, but on the hardware one that compares with a depth map (one of a shadow map; code
   generation cannot tell) then takes a cycle more: measured, 2 instead of 1 above a colour
   texture's. What is on SCB beside it costs nothing. */
int RsxFpWalkShadows(const RsxFpWalk *w)
{
	int i, j, k, n, p, count = 0;

	for(i = 0; i < w->m; i++) {
		if(!w->info[i].txp || w->at[i].pass < 0)
			continue;
		for(j = 0; j < w->at[i].n && w->at[i].unit[j] != TEX; j++)
			;
		if(j == w->at[i].n)
			continue;
		p = w->at[i].pass + w->at[i].dp[j];
		/* (the passes only grow from one to the next, and what takes SCT ends in the pass it takes it in, or
		   the next) */
		for(k = i - 1, n = 0; k >= 0 && !n && (w->at[k].pass < 0 || w->at[k].pass >= p); k--)
			n = OnSct1(&w->at[k], p);
		for(k = i + 1; k < w->m && !n && w->at[k].pass <= p + 1; k++)
			n = OnSct1(&w->at[k], p);
		count += n;
	}
	return count;
}

/* prog back from the form asked for last to the one kept. */
void RsxFpWalkBack(RsxFpWalk *w, RsxFpInsn *prog)
{
	int i;

	for(i = w->first; i <= w->last; i++)
		if(w->order[i] != i) {
			prog[w->a + i] = w->base[i];
			w->order[i] = i;
		}
}

void RsxFpWalkClose(RsxFpWalk *w)
{
	int i;

	for(i = 0; i < (w->m + WALK_SNAP - 1) / WALK_SNAP; i++) {
		free(w->snap[i].s.pass);
		free(w->next[i].s.pass);
	}
	RunFree(&w->r);
	free(w->snap);
	free(w->next);
	free(w->at);
	free(w->order);
	free(w->info);
	free(w->base);
	free(w);
}

/* Does instruction j, after i in the code, wait for a KIL i: another KIL, and with RsxFpKillFirst a
   lookup? */
static int KillWaits(const RsxFpInsn *code, int i, int j)
{
	return code[i].op == RSX_FP_KIL && (code[j].op == RSX_FP_KIL || (RsxFpKillFirst && IsLookup(code[j].op)));
}

/* ListSchedule, ScheduleRenaming: of the instructions placed in the same pass, a lookup first (it
   takes SCT, where what it then pushes aside can often go on SCB of the same pass). */
static int lookupsFirst;

/*
 * ScheduleRenaming: of the instructions placed in the same pass (and as lookupsFirst has it),
 * ORDER_STAGE takes the one in the earliest stage, then the one with the longest chain after it;
 * ORDER_CHAIN the longest chain first, then the earliest stage; ORDER_CODE the first in the code.
 * Each wins somewhere: the chain where a value many wait for (a condition, a divider) would
 * otherwise start late, the code's order where it keeps a register's uses together.
 */
#define ORDER_STAGE 0
#define ORDER_CHAIN 1
#define ORDER_CODE 2

static int order;

/* What the instructions of a stretch wait for. Of the instructions one waits for, only those no other of
   them waits for are kept: when they have gone, so have the rest. */
typedef struct Deps {
	unsigned short *succ;		/* succ[i * n + t], t < nSucc[i]: those that wait for i, all after it */
	int *nSucc, *preds;			/* preds: how many each waits for */
	int *height;				/* the longest chain from each on */
	unsigned long long *before;	/* (DepsFind: a bit for each instruction that has to go before) */
	int words;
} Deps;

static void DepsAlloc(Deps *d, int n)
{
	d->succ = (unsigned short *) malloc((size_t) n * n * sizeof(unsigned short));
	d->nSucc = (int *) malloc(3 * n * sizeof(int));
	d->preds = d->nSucc + n;
	d->height = d->preds + n;
	d->words = (n + 63) >> 6;
	d->before = (unsigned long long *) malloc((size_t) n * d->words * sizeof(unsigned long long));
}

static void DepsFree(Deps *d)
{
	free(d->succ);
	free(d->nSucc);
	free(d->before);
}

/* A value held in a register from start to end (see Renaming below). */
typedef struct Segment {
	int reg;				/* the register it is in */
	int parts;				/* the parts of it it has (bit p: key reg * 8 + p) */
	int start, end;			/* its first and last access; -1 / n + 1: live where the stretch
							   begins / ends */
	int color;				/* the register it keeps; -1: it may move */
	int naccess;			/* the instructions naming it */
	int half;				/* named as H registers: it goes only where those are */
} Segment;

/* An instruction waits for the earlier ones touching a register part or the condition register it
   touches (one of the two writing it), and a kill for the kills before it; with segments (seg not
   NULL), at a register only where the two touch the same one or two that keep their registers. */
static void DepsFind(Deps *d, const RsxFpInsn *code, const Info *f, int n, const Segment *seg, const int *segOf)
{
	int i, j, k, w;

	memset(d->nSucc, 0, 2 * n * sizeof(int));
	memset(d->before, 0, (size_t) n * d->words * sizeof(unsigned long long));
	for(j = 1; j < n; j++) {
		unsigned long long *mine = d->before + (size_t) j * d->words;

		for(i = j - 1; i >= 0; i--) {
			const unsigned long long *his;
			int waits;
			KeySet meet;

			if((mine[i >> 6] >> (i & 63)) & 1) {
				if(mine[i >> 6] == ~0ull)
					i &= ~63;		/* all of these */
				continue;
			}
			waits = KillWaits(code, i, j) || f[i].skip || f[j].skip;
			if(!waits) {
				unsigned any = 0;

				/* the keys one writes and the other touches */
				for(w = 0; w < KEY_WORDS; w++)
					any |= meet.w[w] = (f[i].writes.w[w] & (f[j].reads.w[w] | f[j].writes.w[w])) |
									   (f[i].reads.w[w] & f[j].writes.w[w]);
				if(!any)
					continue;
				waits = !seg;
			}
			for(k = waits ? -1 : NextKey(&meet, 0); k >= 0 && !waits; k = NextKey(&meet, (k | 7) + 1)) {
				int r = k >> 3, si, sj;

				if(k >= CC_KEY) {
					waits = 1;
					break;
				}
				si = segOf[i * RENREGS + r];
				sj = segOf[j * RENREGS + r];
				waits = si == sj || si < 0 || sj < 0 || (seg[si].color >= 0 && seg[sj].color >= 0);
			}
			if(!waits)
				continue;
			d->succ[(size_t) i * n + d->nSucc[i]++] = (unsigned short) j;
			d->preds[j]++;
			his = d->before + (size_t) i * d->words;
			for(w = 0; w <= i >> 6; w++)
				mine[w] |= his[w];
			mine[i >> 6] |= 1ull << (i & 63);
		}
	}
	for(i = n - 1; i >= 0; i--) {
		d->height[i] = 1;
		for(j = 0; j < d->nSucc[i]; j++)
			if(d->height[d->succ[(size_t) i * n + j]] + 1 > d->height[i])
				d->height[i] = d->height[d->succ[(size_t) i * n + j]] + 1;
	}
}

/* Orders n analysed instructions into perm: each time, of the instructions whose predecessors
   have gone, the one the model places earliest (in the earliest stage; with lookupsFirst, a
   lookup first), then the one with the longest chain of waiting instructions after it, then the
   first. */
static void ListSchedule(const RsxFpInsn *code, const Info *f, int n, const Deps *deps, int *perm)
{
	const int *height = deps->height;
	int *preds, *done, i, j, step, first = 0;
	Sched s;
	Place pl;

	preds = (int *) malloc(n * sizeof(int));
	done = (int *) calloc(n, sizeof(int));
	memcpy(preds, deps->preds, n * sizeof(int));
	SchedInit(&s);
	for(step = 0; step < n; step++) {
		int bestI = -1, bestPass = 0, bestLast = 0;
		Place bestPl;

		while(done[first])
			first++;
		for(i = first; i < n; i++) {
			if(done[i] || preds[i])
				continue;
			if(f[i].skip || !Find(&s, &f[i], &pl)) {
				pl.pass = s.curPass;
				pl.last = 0;
				pl.n = 0;
			}
			if(bestI < 0 || pl.pass < bestPass ||
			   (pl.pass == bestPass && lookupsFirst && IsLookup(code[i].op) && !IsLookup(code[bestI].op)) ||
			   (pl.pass == bestPass && (!lookupsFirst || IsLookup(code[i].op) == IsLookup(code[bestI].op)) &&
				(pl.last < bestLast || (pl.last == bestLast && height[i] > height[bestI])))) {
				bestI = i;
				bestPass = pl.pass;
				bestLast = pl.last;
				bestPl = pl;
			}
		}
		perm[step] = bestI;
		done[bestI] = 1;
		if(!f[bestI].skip && bestPl.n)
			Commit(&s, &f[bestI], &bestPl);
		for(j = 0; j < deps->nSucc[bestI]; j++)
			preds[deps->succ[(size_t) bestI * n + j]]--;
	}
	SchedFree(&s);
	free(preds);
	free(done);
}

/*
 * Renaming. Reallocation reuses each register as soon as its value dies, which makes the next
 * value written to it wait for the last reader of the one before, and keeps the scheduler from
 * moving it up. Within a stretch, the accesses to a register that share live parts of it (each
 * element's two halves, as H registers name them) hold a value of their own (a segment): an
 * instruction's accesses to one register, and those to a part from where it is written to where
 * it dies. Values in other parts of the same register are segments apart (the reference
 * compiler keeps a light's scalars in the halves of registers that hold others' vectors). A
 * segment live where the stretch begins or ends, or in an output register, keeps its register;
 * any other may take any register below the program's register count whose parts it has are
 * free all along it, so the scheduler gives registers to segments as it orders the instructions
 * (ScheduleRenaming).
 */

/* The elements of source k an instruction reads, for liveness: ReadPositions, or all four where
   it is not sure. */
static int LiveReadPositions(int op, int k, int mask)
{
	if(op == RSX_FP_DP2A && k == 2)
		return 15;
	return ReadPositions(op, k, mask);
}

int RsxFpReadPositions(int op, int k, int mask)
{
	return LiveReadPositions(op, k, mask);
}

int RsxFpHalves(const RsxFpInsn *in, int mask)
{
	return OpHalves(in, mask);
}

/* The parts an instruction reads (a conditional write keeps what it does not overwrite: it reads
   what it writes) and those it overwrites. */
static void LiveSets(const RsxFpInsn *in, KeySet *use, KeySet *def)
{
	int k, p, c, mask = in->op == RSX_FP_KIL ? 15 : in->mask;

	memset(use, 0, sizeof(*use));
	memset(def, 0, sizeof(*def));
	if(in->flow)
		return;
	for(k = 0; k < in->nsrc; k++) {
		const RsxFpSrc *s = &in->src[k];
		int pos;

		if(s->type != RSX_FP_SRC_TEMP)
			continue;
		pos = LiveReadPositions(in->op, k, mask);
		for(p = 0; p < 4; p++)
			if(pos & (1 << p))
				AddParts(use, s->index, s->half, s->swz[p]);
	}
	if(in->op == RSX_FP_KIL || in->dst == RSX_FP_NO_DST)
		return;
	for(c = 0; c < 4; c++) {
		if(!(mask & (1 << c)))
			continue;
		AddParts(in->cond == RSX_FP_COND_TR ? def : use, in->dst, in->dstHalf, c);
	}
}

static int RegOf(int index, int half)
{
	return half ? index >> 1 : index;
}

/* The registers an instruction names. */
static unsigned long long NamedRegs(const RsxFpInsn *in)
{
	unsigned long long r = 0;
	int k;

	if(in->flow)
		return 0;
	for(k = 0; k < in->nsrc; k++)
		if(in->src[k].type == RSX_FP_SRC_TEMP)
			r |= 1ull << RegOf(in->src[k].index, in->src[k].half);
	if(in->op != RSX_FP_KIL && in->dst != RSX_FP_NO_DST)
		r |= 1ull << RegOf(in->dst, in->dstHalf);
	return r;
}

static int RegLive(const KeySet *s, int r)
{
	return ((s->w[(r * 8) >> 5] >> ((r * 8) & 31)) & 0xff) != 0;
}

/* The parts live after instructions a..b-1 of a program of n: with no flow control, those read
   before they are overwritten from b on, and the outputs (fixed); with flow control, any read
   outside the stretch, and any the stretch reads before it overwrites them (a loop may come
   back to it). */
static void LiveOut(const RsxFpInsn *prog, int n, int a, int b, unsigned long long fixed, KeySet *live)
{
	KeySet use, def;
	int i, k, flow = 0;

	memset(live, 0, sizeof(*live));
	for(i = 0; i < n; i++)
		flow |= prog[i].flow;
	if(!flow) {
		for(i = n - 1; i >= b; i--) {
			LiveSets(&prog[i], &use, &def);
			for(k = 0; k < KEY_WORDS; k++)
				live->w[k] = (live->w[k] & ~def.w[k]) | use.w[k];
		}
	} else {
		KeySet written;

		memset(&written, 0, sizeof(written));
		for(i = 0; i < n; i++) {
			LiveSets(&prog[i], &use, &def);
			for(k = 0; k < KEY_WORDS; k++) {
				if(i < a || i >= b)
					live->w[k] |= use.w[k];
				else {
					live->w[k] |= use.w[k] & ~written.w[k];
					written.w[k] |= def.w[k];
				}
			}
		}
	}
	for(i = 0; i < RENREGS; i++)
		if((fixed >> i) & 1)
			for(k = 0; k < 8; k++)
				KeyAdd(live, i * 8 + k);
}

/* The most segments FindSegments finds in a stretch of n. */
#define MAX_SEGMENTS(n)	((n) + 8 * RENREGS)

/* The parts of register r in s. */
static int PartsOf(const KeySet *s, int r)
{
	return (int) ((s->w[(r * 8) >> 5] >> ((r * 8) & 31)) & 0xff);
}

static int SegRoot(int *up, int s)
{
	while(up[s] != s)
		s = up[s] = up[up[s]];
	return s;
}

/* The segments of code[0..n-1] (see above), by parts, or (!byParts) each of all of a register
   from where it is written to where none of it is live any more; segOf[i * RENREGS + r]: the
   segment register r of instruction i belongs to, -1 if it does not name r. Returns the number
   of segments. */
static int FindSegments(const RsxFpInsn *code, int n, int nregs, unsigned long long fixed, const KeySet *liveOut,
						int byParts, Segment *seg, int *segOf)
{
	KeySet *live = (KeySet *) malloc((n + 1) * sizeof(KeySet)), *acc = (KeySet *) malloc((n + 1) * sizeof(KeySet));
	unsigned long long *named = (unsigned long long *) malloc((n + 1) * sizeof(unsigned long long));
	/* provisional segments, joined (up) where one instruction or part shares them */
	int max = MAX_SEGMENTS(n), *up = (int *) malloc(max * sizeof(int)), *pStart = (int *) malloc(max * sizeof(int));
	int *pOut = (int *) calloc(max, sizeof(int)), *pParts = (int *) calloc(max, sizeof(int));
	int *final = (int *) malloc(max * sizeof(int));
	int nseg = 0, np, i, k, r, p, cur[8];
	KeySet use, def;

	live[n] = *liveOut;
	for(i = n - 1; i >= 0; i--) {
		LiveSets(&code[i], &use, &def);
		for(k = 0; k < KEY_WORDS; k++) {
			live[i].w[k] = (live[i + 1].w[k] & ~def.w[k]) | use.w[k];
			acc[i].w[k] = use.w[k] | def.w[k];
		}
		named[i] = NamedRegs(&code[i]);
	}
	for(i = 0; i < n * RENREGS; i++)
		segOf[i] = -1;
	for(r = 0; r < nregs; r++) {
		int in = PartsOf(&live[0], r), out = PartsOf(&live[n], r), first = -1;

		np = 0;
		/* each part live where the stretch begins: a value from before */
		for(p = 0; p < 8; p++) {
			cur[p] = -1;
			if((in >> p) & 1) {
				if(!byParts && p > 0 && np > 0) {
					cur[p] = np - 1;
					continue;
				}
				up[np] = np;
				pStart[np] = -1;
				pOut[np] = 0;
				pParts[np] = byParts ? 1 << p : 0xff;
				cur[p] = np++;
			}
		}
		for(i = 0; i < n; i++) {
			int lv = PartsOf(&live[i], r), P, root = -1;

			for(p = 0; p < 8; p++)
				if(!((lv >> p) & 1))
					cur[p] = -1;		/* dead here: what comes is a value of its own */
			if(!((named[i] >> r) & 1))
				continue;
			if(first < 0)
				first = i;
			P = byParts ? PartsOf(&acc[i], r) : 0xff;
			for(p = 0; p < 8; p++)
				if(((P >> p) & 1) && cur[p] >= 0) {
					int q = SegRoot(up, cur[p]);

					if(root < 0)
						root = q;
					else if(q != root) {
						up[q] = root;
						pStart[root] = pStart[root] < pStart[q] ? pStart[root] : pStart[q];
						pParts[root] |= pParts[q];
						pOut[root] |= pOut[q];
					}
				}
			if(root < 0) {
				up[np] = np;
				pStart[np] = i;
				pOut[np] = 0;
				pParts[np] = 0;
				root = np++;
			}
			pParts[root] |= P;
			segOf[i * RENREGS + r] = root;		/* (provisional: resolved below) */
			for(p = 0; p < 8; p++)
				if((P >> p) & 1)
					cur[p] = root;
		}
		for(p = 0; p < 8; p++)
			if(((out >> p) & 1) && cur[p] >= 0)
				pOut[SegRoot(up, cur[p])] = 1;
		/* number the segments: the provisional ones that stayed roots */
		for(k = 0; k < np; k++)
			final[k] = -1;
		for(k = 0; k < np; k++) {
			int q = SegRoot(up, k);

			if(final[q] < 0) {
				final[q] = nseg;
				seg[nseg].reg = r;
				seg[nseg].parts = pParts[q];
				seg[nseg].start = pStart[q];
				seg[nseg].end = pOut[q] ? n + 1 : pStart[q];
				seg[nseg].naccess = 0;
				nseg++;
			}
		}
		for(i = first < 0 ? n : first; i < n; i++) {
			int sg;

			if(segOf[i * RENREGS + r] < 0)
				continue;
			sg = final[SegRoot(up, segOf[i * RENREGS + r])];
			segOf[i * RENREGS + r] = sg;
			seg[sg].naccess++;
			if(seg[sg].end <= n)
				seg[sg].end = i;
		}
	}
	for(k = 0; k < nseg; k++)
		seg[k].half = 0;
	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &code[i];

		if(in->op != RSX_FP_KIL && in->dst != RSX_FP_NO_DST && in->dstHalf && (k = segOf[i * RENREGS + (in->dst >> 1)]) >= 0)
			seg[k].half = 1;
		for(p = 0; p < in->nsrc; p++)
			if(in->src[p].type == RSX_FP_SRC_TEMP && in->src[p].half && (k = segOf[i * RENREGS + (in->src[p].index >> 1)]) >= 0)
				seg[k].half = 1;
	}
	for(k = 0; k < nseg; k++)
		seg[k].color = (fixed >> seg[k].reg) & 1 || seg[k].start < 0 || seg[k].end > n ? seg[k].reg : -1;
	free(live);
	free(acc);
	free(named);
	free(up);
	free(pStart);
	free(pOut);
	free(pParts);
	free(final);
	return nseg;
}

/* map (see RsxFpRenamePasses) from the register each segment took. */
static void SegmentMap(int n, const int *segOf, const int *color, unsigned char *map)
{
	int i, r;

	for(i = 0; i < n; i++)
		for(r = 0; r < RENREGS; r++)
			map[i * RENREGS + r] = (unsigned char) (segOf[i * RENREGS + r] >= 0 ? color[segOf[i * RENREGS + r]] : r);
}

static void RenameInsn(RsxFpInsn *in, const unsigned char *map)
{
	int k;

	for(k = 0; k < in->nsrc; k++) {
		RsxFpSrc *s = &in->src[k];

		if(s->type != RSX_FP_SRC_TEMP)
			continue;
		s->index = s->half ? 2 * map[s->index >> 1] + (s->index & 1) : map[s->index];
	}
	if(in->op != RSX_FP_KIL && in->dst != RSX_FP_NO_DST)
		in->dst = in->dstHalf ? 2 * map[in->dst >> 1] + (in->dst & 1) : map[in->dst];
}

/* Scheduling with renaming: what stays the same, and the state as instructions go. */
typedef struct RenCtx {
	const RsxFpInsn *code;
	int n, nregs, nseg;
	const Segment *seg;
	const int *segOf;
	const unsigned short *succ;	/* succ[i * n + t], t < nSucc[i]: the instructions that wait for i */
	const int *nSucc;
	const unsigned char *regs;	/* regs[i * RENREGS + t], t < nRegs[i]: the registers instruction i
								   has a segment of (segOf), in order */
	const int *nRegs;
} RenCtx;

/* The state of each register's parts (index r * 8 + p): the open segments holding it (occ), fixed
   segments still to open in it (pendingFixed), the moved segment holding it (mover, -1: none)
   and the step it was last freed at (lastFree). held, pending, moved: a register's parts where
   the first three have any; freed: the last of its lastFree. */
typedef struct RenState {
	short *preds, *left;
	signed char *color;
	char *done, *isOpen;
	short pendingFixed[RENREGS * 8], occ[RENREGS * 8], mover[RENREGS * 8], lastFree[RENREGS * 8], freed[RENREGS];
	unsigned char held[RENREGS], pending[RENREGS], moved[RENREGS];
	int first;				/* no instruction before it is left */
} RenState;

/* (one block: the instructions' preds and done, the segments' left, color and isOpen) */
static size_t RenRoom(const RenCtx *x)
{
	return (size_t) (x->n + 1) * (sizeof(short) + 1) + (size_t) (x->nseg + 1) * (sizeof(short) + 2);
}

static void RenAlloc(const RenCtx *x, RenState *st)
{
	st->preds = (short *) calloc(RenRoom(x), 1);
	st->left = st->preds + x->n + 1;
	st->color = (signed char *) (st->left + x->nseg + 1);
	st->isOpen = (char *) st->color + x->nseg + 1;
	st->done = st->isOpen + x->nseg + 1;
}

static void RenCopy(const RenCtx *x, RenState *to, const RenState *from)
{
	memcpy(to->preds, from->preds, RenRoom(x));
	memcpy(to->pendingFixed, from->pendingFixed, x->nregs * 8 * sizeof(short));
	memcpy(to->occ, from->occ, x->nregs * 8 * sizeof(short));
	memcpy(to->mover, from->mover, x->nregs * 8 * sizeof(short));
	memcpy(to->lastFree, from->lastFree, x->nregs * 8 * sizeof(short));
	memcpy(to->freed, from->freed, x->nregs * sizeof(short));
	memcpy(to->held, from->held, x->nregs);
	memcpy(to->pending, from->pending, x->nregs);
	memcpy(to->moved, from->moved, x->nregs);
	to->first = from->first;
}

static void RenFree(RenState *st)
{
	free(st->preds);
}

/* Can instruction i, which waits for no other, go now? -2 if not; otherwise the segment it begins
   (-1: none), and in *reg the register that segment takes. */
static int RenOpening(const RenCtx *x, const RenState *st, int i, int *reg)
{
	const Segment *seg = x->seg;
	int r, p, opening = -1, c = -1, nfreeing = 0, freeingSeg[RENREGS];
	unsigned long long freeing = 0;		/* the registers they are in */

	/* segments this instruction ends free their parts for the one it begins */
	for(r = 0; r < x->nRegs[i]; r++) {
		int sg = x->segOf[i * RENREGS + x->regs[i * RENREGS + r]];

		if(!st->isOpen[sg])
			opening = sg;
		else if(st->left[sg] == 1 && seg[sg].end <= x->n)
			freeing |= 1ull << st->color[sg], freeingSeg[nfreeing++] = sg;
	}
	if(opening >= 0) {
		int parts = seg[opening].parts;

		if(seg[opening].color >= 0) {
			/* waits only for a moved segment holding its parts (fixed ones of one register keep
			   their order through what they touch) */
			c = seg[opening].color;
			for(p = 0; p < 8 && (st->moved[c] & parts); p++) {
				int mv = st->mover[c * 8 + p];

				if(((parts >> p) & 1) && mv >= 0 && !(st->left[mv] == 1 && x->segOf[i * RENREGS + seg[mv].reg] == mv))
					return -2;
			}
		} else {
			int cc, bestRank = 0, top = seg[opening].half && x->nregs > RSX_FP_HALF_NREGS ? RSX_FP_HALF_NREGS : x->nregs;

			for(cc = 0; cc < top; cc++) {
				int rank, pend = st->pending[cc] & parts, last = -2, f, held = 0, in = st->held[cc] & parts;

				if((in && !((freeing >> cc) & 1)) || (pend && c >= 0 && bestRank < (1 << 20) - 4))
					continue;
				for(p = 0; in >> p && !held; p++) {
					if(!((in >> p) & 1))
						continue;
					held = st->occ[cc * 8 + p];
					for(f = 0; f < nfreeing && held; f++)
						held -= st->color[freeingSeg[f]] == cc && ((seg[freeingSeg[f]].parts >> p) & 1);
				}
				if(held)
					continue;
				if(parts == 0xff)
					last = st->freed[cc];
				else
					for(p = 0; p < 8; p++)
						if(((parts >> p) & 1) && st->lastFree[cc * 8 + p] > last)
							last = st->lastFree[cc * 8 + p];
				/* the register whose parts are free longest; one a fixed segment still needs last */
				rank = (pend ? 1 << 20 : 0) + last * 2 + (cc != seg[opening].reg);
				if(c < 0 || rank < bestRank) {
					c = cc;
					bestRank = rank;
				}
			}
			if(c < 0)
				return -2;
		}
	}
	*reg = c;
	return opening;
}

/* Instruction i goes: its registers (RenRelease: those waiting for it). */
static void RenApply(const RenCtx *x, RenState *st, int i, int opening, int c, int step)
{
	const Segment *seg = x->seg;
	int k, p;

	st->done[i] = 1;
	if(opening >= 0) {
		for(p = 0; p < 8; p++) {
			if(!((seg[opening].parts >> p) & 1))
				continue;
			if(seg[opening].color >= 0) {
				if(--st->pendingFixed[c * 8 + p] == 0)
					st->pending[c] &= ~(1 << p);
			} else
				st->mover[c * 8 + p] = opening;
			st->occ[c * 8 + p]++;
		}
		if(seg[opening].color < 0)
			st->moved[c] |= seg[opening].parts;
		st->held[c] |= seg[opening].parts;
		st->color[opening] = c;
		st->isOpen[opening] = 1;
	}
	for(k = 0; k < x->nRegs[i]; k++) {
		int sg = x->segOf[i * RENREGS + x->regs[i * RENREGS + k]], cs;

		if(--st->left[sg] > 0 || seg[sg].end > x->n)
			continue;
		cs = st->color[sg];
		for(p = 0; p < 8; p++) {
			if(!((seg[sg].parts >> p) & 1))
				continue;
			if(st->mover[cs * 8 + p] == sg) {
				st->mover[cs * 8 + p] = -1;
				st->moved[cs] &= ~(1 << p);
			}
			if(--st->occ[cs * 8 + p] == 0) {
				st->lastFree[cs * 8 + p] = st->freed[cs] = step;
				st->held[cs] &= ~(1 << p);
			}
		}
	}
	while(st->first < x->n && st->done[st->first])
		st->first++;
}

static void RenRelease(const RenCtx *x, RenState *st, int i)
{
	int j;

	for(j = 0; j < x->nSucc[i]; j++)
		st->preds[x->succ[i * x->n + j]]--;
}

/* Can the instructions left all go, each time the first that can? The first one left waits for no
   other (only later ones wait for an instruction): those that went are taken from what the others wait
   for (gone, room for n) only where it finds no register. */
static int RenCompletes(const RenCtx *x, RenState *st, int step, int *gone)
{
	int i, c, o, ngone = 0;

	for(; step < x->n; step++) {
		i = st->first;
		if((o = RenOpening(x, st, i, &c)) == -2) {
			while(ngone)
				RenRelease(x, st, gone[--ngone]);
			for(i++; i < x->n; i++)
				if(!st->done[i] && !st->preds[i] && (o = RenOpening(x, st, i, &c)) > -2)
					break;
			if(i == x->n)
				return 0;
		}
		RenApply(x, st, i, o, c, step);
		gone[ngone++] = i;
	}
	return 1;
}

/* infoOf[i]: instruction i analysed, renamed as the registers of its segments have it (segment
   opening taking c); analysed again only where those changed (infoMap[i * RENREGS + t]: the register
   its t-th had; have[i]: analysed at all). map is r -> r for all r before and after. */
static void RenInfo(const RenCtx *x, const RsxFpInsn *code, int i, int opening, int c, const signed char *color,
					unsigned char *map, Info *infoOf, unsigned char *infoMap, char *have)
{
	int t, same = have[i];

	for(t = 0; t < x->nRegs[i]; t++) {
		int r = x->regs[i * RENREGS + t], sg = x->segOf[i * RENREGS + r];

		map[r] = (unsigned char) (sg == opening ? c : color[sg]);
		same &= infoMap[i * RENREGS + t] == map[r];
	}
	if(!same) {
		RsxFpInsn ren = code[i];

		RenameInsn(&ren, map);
		Analyse(&ren, &infoOf[i]);
		for(t = 0; t < x->nRegs[i]; t++)
			infoMap[i * RENREGS + t] = map[x->regs[i * RENREGS + t]];
		have[i] = 1;
	}
	for(t = 0; t < x->nRegs[i]; t++)
		map[x->regs[i * RENREGS + t]] = (unsigned char) x->regs[i * RENREGS + t];
}

/*
 * Schedules and renames at once: instructions wait only for those touching the same value
 * (segment) of a register, the condition register and kills as before, and an instruction that
 * begins a segment issues only when a register is free for it: a movable segment takes the
 * register free longest (one that no segment that keeps its register still needs first), a
 * fixed one its own. A register is free from the last access of the segment holding it. An
 * instruction beginning a segment goes only if the rest can then still go (taken in their
 * order), so registers cannot run out. Returns 0 if they do all the same.
 */
static int ScheduleRenaming(const RsxFpInsn *code, int n, int nregs, unsigned long long fixed, const Segment *seg,
							int nseg, const int *segOf, const Deps *deps, const unsigned char *regs, const int *nRegs, int *perm,
							int *color)
{
	struct { int i, opening, c; Place pl; } *cands = malloc(n * sizeof(*cands));
	const int *height = deps->height;
	int i, k, step, ok = 1, completes = 0;		/* completes: RenCompletes(st) known */
	int *gone = (int *) malloc(n * sizeof(int));
	unsigned char map[RENREGS];
	unsigned char *infoMap = (unsigned char *) malloc((size_t) n * RENREGS);
	Info *infoOf = (Info *) malloc(n * sizeof(Info));
	char *have = (char *) calloc(n, 1);
	RenCtx x;
	RenState st, tmp;
	Sched s;
	Place pl;

	for(k = 0; k < RENREGS; k++)
		map[k] = (unsigned char) k;
	x.code = code;
	x.n = n;
	x.nregs = nregs;
	x.nseg = nseg;
	x.seg = seg;
	x.segOf = segOf;
	x.succ = deps->succ;
	x.nSucc = deps->nSucc;
	x.regs = regs;
	x.nRegs = nRegs;
	RenAlloc(&x, &st);
	RenAlloc(&x, &tmp);
	for(i = 0; i < n; i++)
		st.preds[i] = (short) deps->preds[i];
	for(k = 0; k < RENREGS * 8; k++) {
		st.occ[k] = (int) ((fixed >> (k >> 3)) & 1);		/* an output is never free */
		st.mover[k] = -1;
		st.lastFree[k] = -2;
		st.pendingFixed[k] = 0;
	}
	for(k = 0; k < RENREGS; k++)
		st.freed[k] = -2;
	st.first = 0;
	for(i = 0; i < nseg; i++) {
		st.left[i] = seg[i].naccess;
		st.color[i] = seg[i].color;
		if(seg[i].color >= 0 && seg[i].start < 0)
			st.isOpen[i] = 1;
		for(k = 0; k < 8 && seg[i].color >= 0; k++)
			if((seg[i].parts >> k) & 1) {
				if(st.isOpen[i])
					st.occ[seg[i].color * 8 + k]++;
				else
					st.pendingFixed[seg[i].color * 8 + k]++;
			}
	}
	memset(st.held, 0, sizeof(st.held));
	memset(st.pending, 0, sizeof(st.pending));
	memset(st.moved, 0, sizeof(st.moved));
	for(k = 0; k < RENREGS * 8; k++) {
		st.held[k >> 3] |= (st.occ[k] != 0) << (k & 7);
		st.pending[k >> 3] |= (st.pendingFixed[k] != 0) << (k & 7);
	}
	SchedInit(&s);
	for(step = 0; step < n && ok; step++) {
		int bestI = -1, bestSeg = -1, bestC = -1, nc = 0, ci, first;
		Place bestPl;

		/* the instructions that can go, then the best of them that leaves the rest able to go:
		   the earliest pass, a lookup first (lookupsFirst), then as order has it, the first of
		   equals (whether the rest can go does not depend on which
		   is best: those that can't are passed over best first) */
		for(i = st.first; i < n; i++) {
			int opening, c;

			if(st.done[i] || st.preds[i] || (opening = RenOpening(&x, &st, i, &c)) == -2)
				continue;
			RenInfo(&x, code, i, opening, c, st.color, map, infoOf, infoMap, have);
			if(infoOf[i].skip || !Find(&s, &infoOf[i], &pl)) {
				pl.pass = s.curPass;
				pl.last = 0;
				pl.n = 0;
			}
			cands[nc].i = i;
			cands[nc].opening = opening;
			cands[nc].c = c;
			cands[nc].pl = pl;
			nc++;
		}
		first = nc ? cands[0].i : -1;		/* (RenCompletes' next step from here) */
		while(nc > 0 && bestI < 0) {
			int b = 0;

			for(ci = 1; ci < nc; ci++) {
				const Place *p = &cands[ci].pl, *q = &cands[b].pl;
				int li = IsLookup(code[cands[ci].i].op), lb = IsLookup(code[cands[b].i].op);

				if(p->pass < q->pass || (p->pass == q->pass && lookupsFirst && li && !lb))
					b = ci;
				else if(p->pass == q->pass && (!lookupsFirst || li == lb)) {
					int hc = height[cands[ci].i], hb = height[cands[b].i];

					if(order == ORDER_STAGE ? p->last < q->last || (p->last == q->last && hc > hb) :
					   order == ORDER_CHAIN ? hc > hb || (hc == hb && p->last < q->last) :
					   cands[ci].i < cands[b].i)
						b = ci;
				}
			}
			if(cands[b].opening >= 0 && !(completes && cands[b].i == first)) {
				RenCopy(&x, &tmp, &st);
				RenApply(&x, &tmp, cands[b].i, cands[b].opening, cands[b].c, step);
				RenRelease(&x, &tmp, cands[b].i);
				if(!RenCompletes(&x, &tmp, step + 1, gone)) {
					/* (in order: the first of equals wins) */
					memmove(&cands[b], &cands[b + 1], (nc - b - 1) * sizeof(*cands));
					nc--;
					continue;
				}
			}
			completes = cands[b].opening >= 0 || (completes && cands[b].i == first);
			bestI = cands[b].i;
			bestPl = cands[b].pl;
			bestSeg = cands[b].opening;
			bestC = cands[b].c;
		}
		if(bestI < 0) {
			ok = 0;
			break;
		}
		perm[step] = bestI;
		RenApply(&x, &st, bestI, bestSeg, bestC, step);
		RenRelease(&x, &st, bestI);
		if(bestPl.n) {
			RenInfo(&x, code, bestI, -1, 0, st.color, map, infoOf, infoMap, have);
			Commit(&s, &infoOf[bestI], &bestPl);
		}
	}
	for(i = 0; i < nseg; i++)
		color[i] = st.color[i];
	SchedFree(&s);
	free(cands);
	free(gone);
	free(infoMap);
	free(infoOf);
	free(have);
	RenFree(&st);
	RenFree(&tmp);
	return ok;
}

/* The cost of code[0..n-1] renamed by map in the order perm. */
static int CountRenamed(const RsxFpInsn *code, int n, const unsigned char *map, const int *perm, RsxFpInsn *renamed,
						Info *f, int tail, unsigned long long outputs)
{
	int i;

	for(i = 0; i < n; i++) {
		renamed[i] = code[i];
		RenameInsn(&renamed[i], map + i * RENREGS);
		Analyse(&renamed[i], &f[i]);
	}
	return Cost(f, perm, n, tail, outputs);
}

#define MOVE_UP 16		/* the most places MoveUp moves an instruction up */

/* Does j have to stay on the same side of i? */
static int Ordered(const RsxFpInsn *code, const Info *f, int i, int j)
{
	return KeysMeet(&f[i].writes, &f[j].reads) || KeysMeet(&f[i].writes, &f[j].writes) ||
		   KeysMeet(&f[i].reads, &f[j].writes) || KillWaits(code, i, j) ||
		   f[i].skip || f[j].skip;
}

/* Lowers the cost of the order perm by moving single instructions up (MOVE_UP places at most),
   the best move each time. Returns the cost.
   A move of perm[q] to p changes nothing before p: each order tried goes on from the state perm
   left there (snap[p]), and where, with perm[p..q] placed, the state is perm's again, the rest
   goes as in perm (Find depends on the state alone). */
static int MoveUp(const RsxFpInsn *code, const Info *f, int n, int *perm, int cost, int tail,
				  unsigned long long outputs)
{
	int *try_, round, q, p, k, *prevAt, *lastAt;
	Sched *snap = (Sched *) calloc(n + 1, sizeof(Sched));
	KeySet *live = (KeySet *) malloc((n + 1) * sizeof(KeySet));		/* what perm's instructions from k on read */
	int baseBefore = 0;
	Place *baseAt = (Place *) malloc(n * sizeof(Place));
	Run base, w;

	try_ = (int *) malloc(n * sizeof(int));
	prevAt = (int *) malloc((n + 1) * sizeof(int));
	lastAt = (int *) malloc((n + 1) * sizeof(int));
	RunInit(&w, n, tail, outputs);
	for(round = 0; round < 16; round++) {
		int bestQ = -1, bestP = -1, best = cost;

		RunInit(&base, n, tail, outputs);
		SchedPack(&snap[0], &base.s);
		prevAt[0] = base.prevPass;
		lastAt[0] = base.lastI;
		for(k = 0; k < n; k++) {
			RunPlace(&base, &f[perm[k]], k);
			SchedPack(&snap[k + 1], &base.s);
			prevAt[k + 1] = base.prevPass;
			lastAt[k + 1] = base.lastI;
		}
		memcpy(baseAt, base.at, n * sizeof(Place));
		baseBefore = base.beforeOf != NULL;
		RunFree(&base);
		memset(&live[n], 0, sizeof(KeySet));
		for(k = n - 1; k > 0; k--) {
			live[k] = live[k + 1];
			LiveBefore(&live[k], &f[perm[k]]);
		}
		memcpy(try_, perm, n * sizeof(int));		/* (each move put back, and the places) */
		memcpy(w.at, baseAt, n * sizeof(Place));
		for(q = 1; q < n; q++) {
			for(p = q - 1; p >= 0 && p >= q - MOVE_UP; p--) {
				int c, placed;

				if(Ordered(code, f, perm[p], perm[q]))
					break;
				for(k = p; k <= q; k++)
					try_[k] = k == p ? perm[q] : perm[k - 1];
				SchedCopy(&w.s, &snap[p]);
				w.prevPass = prevAt[p];
				w.lastI = lastAt[p];
				for(k = p; k <= q; k++)
					RunPlace(&w, &f[try_[k]], k);
				placed = q + 1;
				if(PassCount(&w.s) >= best)
					goto next;		/* (passes only grow as more are placed) */
				if(SchedSame(&w.s, &snap[q + 1])) {
					if(lastAt[n] > q) {
						w.prevPass = prevAt[n];
						w.lastI = lastAt[n];
					}
					if(q < n - 1)		/* (the last placed as in perm) */
						w.beforeOf = baseBefore ? &snap[n - 1] : NULL;
					SchedCopy(&w.s, &snap[n]);
				} else {
					/* (the rest as in perm, or later: no cheaper) */
					for(k = q + 1; k < n && PassCount(&w.s) < best; k++) {
						if(snap[k].curPass < snap[n].curPass && SchedLater(&w.s, &snap[k], &live[k]))
							break;
						RunPlace(&w, &f[try_[k]], k);
					}
					placed = k;
					if(k < n)
						goto next;
				}
				placed = placed > q + 1 ? placed : q + 1;
				c = RunCost(&w, f, try_, n, tail, outputs);
				if(c < best) {
					best = c;
					bestQ = q;
					bestP = p;
				}
				w.at[n - 1] = baseAt[n - 1];		/* (RunCost may have placed it again) */
next:
				memcpy(try_ + p, perm + p, (q + 1 - p) * sizeof(int));
				memcpy(w.at + p, baseAt + p, (placed - p) * sizeof(Place));
			}
		}
		if(bestQ < 0)
			break;
		k = perm[bestQ];
		memmove(perm + bestP + 1, perm + bestP, (bestQ - bestP) * sizeof(int));
		perm[bestP] = k;
		cost = best;
	}
	RunFree(&w);
	for(k = 0; k <= n; k++)
		free(snap[k].pass);
	free(snap);
	free(live);
	free(baseAt);
	free(prevAt);
	free(lastAt);
	free(try_);
	return cost;
}

/*
 * The code generator schedules the same stretch many times over (each register order, each
 * choice it tries, again in later rounds): RsxFpRenamePasses keeps its results. A result depends
 * on the stretch's instructions, how it ends (tail), whether a flow instruction goes before it
 * (afterFlow), what is live after it, nregs and fixed, and on what the stretch took at best before
 * (stretchBest: how far the first result went), on nothing else of the program.
 */
typedef struct RenMemo {
	unsigned hash;
	int m, tail, afterFlow, killFirst, quick, nregs, result;
	unsigned long long fixed;
	KeySet liveOut;
	RsxFpInsn *code;		/* the stretch as it came (tag not compared) */
	int *perm;
	unsigned char *map;
} RenMemo;

#define MAX_STRETCH 16384	/* (RenState counts in shorts) */
#define REN_MEMOS 4096		/* the most kept */

/* The fewest cycles a stretch with a tail ended at so far, by the flow instructions before it (one
   goes after each such stretch, so no two have the same number); 0: not scheduled yet. One that takes MOVE_MARGIN more than that before the single moves (MOVE_STRICT
   under RsxFpStrict's rules) goes without them: they take most of the time, and seldom save as
   much (over the corpus the search ends as cheap with them left out). */
#define MOVE_MARGIN 2
#define MOVE_STRICT 1
#define QUICK_MARGIN (-1)
#define MAX_STRETCHES 64
static int stretchBest[MAX_STRETCHES];

static RenMemo *renMemo;
static int nRenMemo;

static unsigned MemoHash(const RsxFpInsn *code, int m, int tail, int nregs, unsigned long long fixed,
						 const KeySet *liveOut)
{
	unsigned h = 2166136261u, v;
	size_t i, k;

	for(i = 0; i < (size_t) m; i++)
		for(k = 0; k + sizeof(v) <= offsetof(RsxFpInsn, tag); k += sizeof(v)) {
			memcpy(&v, (const char *) &code[i] + k, sizeof(v));
			h = (h ^ v) * 16777619u;
			h ^= h >> 15;
		}
	for(k = 0; k < KEY_WORDS; k++)
		h = (h ^ liveOut->w[k]) * 16777619u;
	return h ^ (unsigned) (m * 31 + tail * 7 + afterFlow * 3 + nregs) ^ (unsigned) (fixed * 2654435761u);
}

static RenMemo *MemoFind(unsigned h, const RsxFpInsn *code, int m, int tail, int nregs,
						 unsigned long long fixed, const KeySet *liveOut)
{
	int i, k;

	for(i = 0; i < nRenMemo; i++) {
		RenMemo *e = &renMemo[i];

		if(e->hash != h || e->m != m || e->tail != tail || e->afterFlow != afterFlow || e->killFirst != RsxFpKillFirst ||
		   e->quick != RsxFpQuick || e->nregs != nregs ||
		   e->fixed != fixed || memcmp(&e->liveOut, liveOut, sizeof(*liveOut)))
			continue;
		for(k = 0; k < m && !memcmp(&e->code[k], &code[k], offsetof(RsxFpInsn, tag)); k++)
			;
		if(k == m)
			return e;
	}
	return NULL;
}

/* A compilation that ended in the middle (out of memory) may have left any of these set, and memory
   noted that goes with the arena. */
void RsxFpSchedReset(void)
{
	nSpare = 0;
	renMemo = NULL;
	nRenMemo = 0;
	memset(stretchBest, 0, sizeof(stretchBest));
	memset(beamMemo, 0, sizeof(beamMemo));
	beamMemoNext = 0;
	memset(stretchMemo, 0, sizeof(stretchMemo));
	stretchMemoNext = 0;
	RsxFpLiteralsPlaced = 0;
	RsxFpStrict = strictOrder = RsxFpQuick = RsxFpJoinedReads = RsxFpReadsDiffer = 0;
	RsxFpDotHalf1 = 1;
	afterFlow = beamLoose = 0;
	lookupsFirst = 0;
	order = ORDER_STAGE;
}

void RsxFpRenameForget(void)
{
	int i;

	while(nSpare)
		free(sparePass[--nSpare]);
	for(i = 0; i < nRenMemo; i++) {
		free(renMemo[i].code);
		free(renMemo[i].perm);
		free(renMemo[i].map);
	}
	free(renMemo);
	renMemo = NULL;
	nRenMemo = 0;
	/* and BeamOrder's (in the arena too, which goes after this) */
	for(i = 0; i < BEAM_MEMO; i++) {
		free(beamMemo[i].code);
		WaitListsFree(&beamMemo[i].wait);
		free(beamMemo[i].height);
		free(beamMemo[i].perm);
	}
	memset(stretchBest, 0, sizeof(stretchBest));
	memset(beamMemo, 0, sizeof(beamMemo));
	for(i = 0; i < STRETCH_MEMO; i++) {
		int k, nsnap = (stretchMemo[i].cap + STRETCH_SNAP - 1) / STRETCH_SNAP;

		free(stretchMemo[i].code);
		free(stretchMemo[i].info);
		free(stretchMemo[i].at);
		for(k = 0; k < nsnap; k++)
			free(stretchMemo[i].snap[k].s.pass);
		free(stretchMemo[i].snap);
	}
	memset(stretchMemo, 0, sizeof(stretchMemo));
	stretchMemoNext = 0;
	beamMemoNext = 0;
}

static int RenamePasses(RsxFpInsn *prog, int n, int a, int b, int nregs, unsigned long long fixed, int *perm,
						unsigned char *map, const KeySet *liveOut, int tail);

int RsxFpRenamePasses(RsxFpInsn *prog, int n, int a, int b, int nregs, unsigned long long fixed, int *perm,
					  unsigned char *map)
{
	RsxFpInsn *code = prog + a;
	KeySet liveOut;
	RenMemo *e;
	unsigned h;
	int m = b - a, i, tail = b == n, result;

	if(b < n && prog[b].flow && prog[b].cond != RSX_FP_COND_TR &&
	   (prog[b].op == RSX_FP_BRK || prog[b].op == RSX_FP_IFE || prog[b].op == RSX_FP_RET || prog[b].op == RSX_FP_CAL))
		tail = TAIL_BRANCH;
	if(m < 3 || m > MAX_STRETCH || nregs > RENREGS)
		return 0;
	for(i = 0; i < m; i++) {
		unsigned long long named = NamedRegs(&code[i]);

		if(code[i].flow || (named >> nregs))
			return 0;
	}
	afterFlow = a > 0 && prog[a - 1].flow;
	LiveOut(prog, n, a, b, fixed, &liveOut);
	h = MemoHash(code, m, tail, nregs, fixed, &liveOut);
	if((e = MemoFind(h, code, m, tail, nregs, fixed, &liveOut)) != NULL) {
		memcpy(perm, e->perm, m * sizeof(int));
		memcpy(map, e->map, (size_t) m * RENREGS);
		if(e->result == 2)
			for(i = 0; i < m; i++)
				RenameInsn(&code[i], map + (size_t) i * RENREGS);
		afterFlow = 0;
		return e->result;
	}
	if(!renMemo)
		renMemo = (RenMemo *) malloc(REN_MEMOS * sizeof(RenMemo));
	e = renMemo && nRenMemo < REN_MEMOS ? &renMemo[nRenMemo] : NULL;
	if(e) {
		e->code = (RsxFpInsn *) malloc(m * sizeof(RsxFpInsn));
		e->perm = (int *) malloc(m * sizeof(int));
		e->map = (unsigned char *) malloc((size_t) m * RENREGS);
		if(!e->code || !e->perm || !e->map) {
			free(e->code);
			free(e->perm);
			free(e->map);
			e = NULL;
		} else
			memcpy(e->code, code, m * sizeof(RsxFpInsn));
	}
	result = RenamePasses(prog, n, a, b, nregs, fixed, perm, map, &liveOut, tail);
	if(e) {
		e->hash = h;
		e->m = m;
		e->tail = tail;
		e->afterFlow = a > 0 && prog[a - 1].flow;
		e->killFirst = RsxFpKillFirst;
		e->quick = RsxFpQuick;
		e->nregs = nregs;
		e->fixed = fixed;
		e->liveOut = liveOut;
		e->result = result;
		memcpy(e->perm, perm, m * sizeof(int));
		memcpy(e->map, map, (size_t) m * RENREGS);
		nRenMemo++;
	}
	return result;
}

#define WHOLE_ORDERS 6
#define QUICK_ORDERS (1 << 0 | 1 << 3)		/* the first and the code's own (orders) */

static int RenamePasses(RsxFpInsn *prog, int n, int a, int b, int nregs, unsigned long long fixed, int *perm,
						unsigned char *map, const KeySet *liveOutIn, int tail)
{
	RsxFpInsn *code = prog + a, *renamed, *orig;
	unsigned char *tryMap;		/* an order's renaming; map gets the one kept */
	Info *f;
	KeySet liveOut = *liveOutIn;
	Segment *seg;
	int m = b - a, i, v, base, renamedCost, result = 0, *perm2, *segOf, *color, nseg, *lsPerm, start;
	int stretch = 0, best = 0, c, ok, lookups = 0, ntried = 0;
	int *tried;					/* the orders and colors found, which cost nothing new */
	Info *fOrig;				/* code as it came, analysed */
	Deps deps;
	unsigned char *regs;		/* RenCtx's */
	int *nRegs;
	/* the renaming schedules tried: lookupsFirst, order, by the strict rules (STRICT); the first
	   WHOLE_ORDERS with segments of whole registers, the rest with segments of parts */
	static const int orders[][3] = {
		{ 0, ORDER_STAGE, 0 }, { 1, ORDER_STAGE, 0 }, { 0, ORDER_CHAIN, 0 }, { 0, ORDER_CODE, 0 },
		{ 1, ORDER_CODE, 0 }, { 1, ORDER_STAGE, 1 }, { 0, ORDER_STAGE, 0 }, { 0, ORDER_CHAIN, 0 }
	};

	for(i = 0; i < m; i++)
		perm[i] = i;
	f = (Info *) malloc(m * sizeof(Info));
	fOrig = (Info *) malloc(m * sizeof(Info));
	for(i = 0; i < m; i++) {
		Analyse(&code[i], &f[i]);
		lookups |= IsLookup(code[i].op);
	}
	memcpy(fOrig, f, m * sizeof(Info));
	base = Cost(f, NULL, m, tail, fixed);
	perm2 = (int *) malloc(m * sizeof(int));
	lsPerm = (int *) malloc(2 * m * sizeof(int));
	DepsAlloc(&deps, m);
	DepsFind(&deps, code, f, m, NULL, NULL);
	for(lookupsFirst = 0; lookupsFirst < 2; lookupsFirst++) {
		if(lookupsFirst && (!lookups || RsxFpQuick)) {
			memcpy(lsPerm + m, lsPerm, m * sizeof(int));		/* the same, or not tried */
			break;
		}
		ListSchedule(code, f, m, &deps, perm2);
		memcpy(lsPerm + lookupsFirst * m, perm2, m * sizeof(int));
		if((c = Cost(f, perm2, m, tail, fixed)) < base) {
			base = c;
			memcpy(perm, perm2, m * sizeof(int));
			result = 1;
		}
	}
	lookupsFirst = 0;
	/* segments begin at a write, or are live where the stretch begins (or all along it) */
	seg = (Segment *) malloc(MAX_SEGMENTS(m) * sizeof(Segment));
	segOf = (int *) malloc((size_t) m * RENREGS * sizeof(int));
	color = (int *) malloc(MAX_SEGMENTS(m) * sizeof(int));
	renamed = (RsxFpInsn *) malloc(m * sizeof(RsxFpInsn));
	/* renaming in each order (from the code as it was: the segments were found on it), with
	   segments of whole registers, then of parts in the orders that pay there (each finds
	   schedules the other misses: the register a segment takes is the one free longest, and
	   with parts free sooner that can be a worse choice for what follows) */
	orig = (RsxFpInsn *) malloc(m * sizeof(RsxFpInsn));
	memcpy(orig, code, m * sizeof(RsxFpInsn));
	tryMap = (unsigned char *) malloc((size_t) m * RENREGS);
	regs = (unsigned char *) malloc((size_t) m * RENREGS);
	nRegs = (int *) malloc(m * sizeof(int));
	tried = (int *) malloc(WHOLE_ORDERS * (size_t) (m + MAX_SEGMENTS(m)) * sizeof(int));
	for(v = 0; v < (int) (sizeof(orders) / sizeof(orders[0])); v++) {
		if(RsxFpQuick && !((QUICK_ORDERS >> v) & 1))
			continue;
		if(v == 0 || v == WHOLE_ORDERS) {
			ntried = 0;
			nseg = FindSegments(orig, m, nregs, fixed, &liveOut, v >= WHOLE_ORDERS, seg, segOf);
			DepsFind(&deps, orig, fOrig, m, seg, segOf);
			for(i = 0; i < m; i++)
				for(c = nRegs[i] = 0; c < RENREGS; c++)
					if(segOf[i * RENREGS + c] >= 0)
						regs[i * RENREGS + nRegs[i]++] = (unsigned char) c;
		}
		if(orders[v][0] && !orders[v][2] && !lookups)
			continue;			/* the same as without lookupsFirst */
		lookupsFirst = orders[v][0];
		order = orders[v][1];
		strictOrder = orders[v][2] ? RSX_FP_STRICT_DIV | RSX_FP_STRICT_INTERP | RSX_FP_STRICT_TXP : 0;
		ok = ScheduleRenaming(orig, m, nregs, fixed, seg, nseg, segOf, &deps, regs, nRegs, perm2, color);
		strictOrder = 0;
		for(i = 0; i < ntried && ok; i++)
			ok = memcmp(tried + i * (m + nseg), perm2, m * sizeof(int)) ||
				 memcmp(tried + i * (m + nseg) + m, color, nseg * sizeof(int));
		if(ok) {
			memcpy(tried + ntried * (m + nseg), perm2, m * sizeof(int));
			memcpy(tried + ntried++ * (m + nseg) + m, color, nseg * sizeof(int));
			SegmentMap(m, segOf, color, tryMap);
			if((c = CountRenamed(orig, m, tryMap, perm2, renamed, f, tail, fixed)) < base) {
				base = c;
				memcpy(code, renamed, m * sizeof(RsxFpInsn));
				memcpy(perm, perm2, m * sizeof(int));
				memcpy(map, tryMap, (size_t) m * RENREGS);
				result = 2;
			}
		}
	}
	DepsFree(&deps);
	free(regs);
	free(nRegs);
	free(tried);
	lookupsFirst = 0;
	order = ORDER_STAGE;
	/* where the stretch ends the program, single moves: for the last pass's extra cycle, and for
	   passes the order leaves (elsewhere they cost about as much as they save); from the order
	   kept, and where nothing was renamed, also from the list schedules' (one that costs as much
	   as the code's own order can be a move away from one that costs less). Not where the stretch
	   took much less before (stretchBest) */
	renamedCost = base;
	for(i = 0; i < a; i++)
		stretch += prog[i].flow != 0;
	if(stretch < MAX_STRETCHES)
		best = stretchBest[stretch];
	if(tail && (!best || base <= best + (RsxFpQuick ? QUICK_MARGIN : RsxFpStrict ? MOVE_STRICT : MOVE_MARGIN))) {
		for(i = 0; i < m; i++)
			Analyse(&code[i], &f[i]);
		for(start = 0; start < (result == 2 ? 1 : 3); start++) {
			int c, s2;

			memcpy(perm2, start ? lsPerm + (start - 1) * m : perm, m * sizeof(int));
			for(s2 = 0; s2 < start && memcmp(perm2, s2 ? lsPerm + (s2 - 1) * m : perm, m * sizeof(int)); s2++)
				;
			if(s2 < start)
				continue;		/* (an order tried already: MoveUp gives the same) */
			c = MoveUp(code, f, m, perm2, start ? Cost(f, perm2, m, tail, fixed) : base, tail, fixed);
			if(c < base) {
				base = c;
				memcpy(perm, perm2, m * sizeof(int));
				if(!result)
					result = 1;
			}
		}
		/* renamed: a list schedule of the code as it was, within a cycle of it before the moves,
		   can still end cheaper after them */
		for(start = 0; start < 2 && result == 2; start++) {
			int c;

			if(start && !memcmp(lsPerm, lsPerm + m, m * sizeof(int)))
				break;
			memcpy(f, fOrig, m * sizeof(Info));
			memcpy(perm2, lsPerm + start * m, m * sizeof(int));
			if((c = Cost(f, perm2, m, tail, fixed)) > renamedCost + 1)
				continue;
			c = MoveUp(orig, f, m, perm2, c, tail, fixed);
			if(c < base) {
				base = c;
				memcpy(perm, perm2, m * sizeof(int));
				memcpy(code, orig, m * sizeof(RsxFpInsn));
				result = 1;
			}
		}
	}
	if(tail && stretch < MAX_STRETCHES && (!best || base < best))
		stretchBest[stretch] = base;
	free(fOrig);
	free(orig);
	free(tryMap);
	free(lsPerm);
	afterFlow = 0;
	free(seg);
	free(segOf);
	free(color);
	free(renamed);
	free(perm2);
	free(f);
	return result;
}
