/*
 * rsx_fp_sched.h
 *
 * Instruction scheduling for RSX fragment programs: a model of how the hardware issues a
 * program into passes, and a list scheduler that orders straight-line code for fewer passes,
 * renaming registers as it goes.
 */

#ifndef RSX_FP_SCHED_H_
#define RSX_FP_SCHED_H_

#include "rsx_fp_ucode.h"

/* The passes the model gives n straight-line instructions (no flow control) in their order. */
int RsxFpCountPasses(const RsxFpInsn *code, int n);

/* The passes the model gives instructions a..b-1 of prog (straight-line code), counting what follows
   a flow instruction just before them. */
int RsxFpCountStretch(const RsxFpInsn *prog, int a, int b);

/* The same, in cycles: with what the end of the program or a branch after it costs (the pass
   model's last-pass rules); outputs: the R registers holding outputs. */
int RsxFpStretchCycles(const RsxFpInsn *prog, int n, int a, int b, unsigned long long outputs);

/* Set: literals count where they are, not as movable (RsxFpConstPairs). */
extern int RsxFpLiteralsPlaced;

/* Which instructions of the stretch read constants in one pass that have to agree in the elements both
   read: with[i], the one before prog[a + i] its constant is to agree with, or -1. The model counts a
   literal (RsxFpInsn.poolReg) as agreeing wherever its values fit; the caller places them. */
void RsxFpConstPairs(const RsxFpInsn *prog, int n, int a, int b, unsigned long long outputs, int *with);

/* The same for a stretch in many forms, each a few instructions different from the one kept: Open
   with the code as it is, which is kept; Cost what it takes as prog has it now, or any number above
   limit where that is more (only instructions from .. to of prog may differ from the form kept); Keep
   the form Cost was asked for last (first .. last grows to take in what that changes), or have prog go
   Back to the one kept. Shadows: the TXPs that would take longer than they need to if they looked up a
   shadow map (of the form kept). */
typedef struct RsxFpWalk RsxFpWalk;
RsxFpWalk *RsxFpWalkOpen(const RsxFpInsn *prog, int n, int a, int b, unsigned long long outputs);
int RsxFpWalkCost(RsxFpWalk *w, const RsxFpInsn *prog, int limit, int from, int to);
void RsxFpWalkKeep(RsxFpWalk *w, int *first, int *last);
int RsxFpWalkShadows(const RsxFpWalk *w);
void RsxFpWalkBack(RsxFpWalk *w, RsxFpInsn *prog);
void RsxFpWalkClose(RsxFpWalk *w);

/* An order of code[0..n) for the passes: each time, of the instructions whose predecessors
   (edge[j * n + i]: i waits for j) are placed, the one the pass model places earliest, the
   highest height on a tie. perm[k]: the k-th. Returns 0 (perm unset) for code it cannot model:
   flow, or registers beyond the model's. */
int RsxFpPassOrder(const RsxFpInsn *code, int n, const char *edge, const int *height, int *perm);
extern int RsxFpPassOrderMode;

/* Set: a lookup after a KIL in the code stays after it in every order given. The hardware reads no
   texture for a discarded fragment, and the pass model does not see what a lookup's memory costs. */
extern int RsxFpKillFirst;

/* Rules other than the hardware's that the search goes by (rsx_fp_sched.c), RSX_FP_STRICT_*. A
   change of it goes with RsxFpRenameForget: the results kept are for the rules they were found by. */
#define RSX_FP_STRICT_DIV		1
#define RSX_FP_STRICT_INTERP	4
#define RSX_FP_STRICT_TXP		8
#define RSX_FP_LOOSE_COPY_W		16
extern int RsxFpStrict;
extern int RsxFpDotHalf1;

/* Set: what SCB reads of a register reaches it past the register file only where one instruction on SCT
   wrote all of it, whichever sources read it, and of three registers read the last source's goes
   through SCT first (another rule for the search, as RsxFpStrict). Without it RsxFpReadsDiffer is set
   once that would make a difference. */
extern int RsxFpJoinedReads, RsxFpReadsDiffer;

/* Tries that take less time and find a little less (rsx_fp_sched.c); results are kept apart by it. */
extern int RsxFpQuick;

/* The positions of source k's swizzle an instruction with op and write mask mask reads (a bit
   mask; all four where it is not sure). */
int RsxFpReadPositions(int op, int k, int mask);

/* The halves of an ALU instruction in takes writing mask: bit 0 half 0 (xyz), bit 1 half 1 (w). */
int RsxFpHalves(const RsxFpInsn *in, int mask);

/*
 * Orders instructions a..b-1 of a program of n (a straight-line stretch) for fewer cycles: fewer
 * passes, and where the stretch ends the program, no extra cycle for the last pass. An
 * instruction stays after the earlier ones touching the same value in a register (each 16-bit part
 * of a register on its own) or the condition register, and a kill after the kills before it;
 * values move to other registers below nregs where that frees the order, but those live into or
 * out of the stretch, and any in a register of fixed (outputs), keep theirs. Returns 0 if the
 * stretch stays as it is (the model gives no order fewer cycles); 1 if perm gives a new order
 * (perm[i]: the instruction that goes i-th); 2 if the registers changed as well: the instructions
 * are renamed in place, in their old order, to go in the order perm gives, and
 * map[i * RSX_FP_RENAME_NREGS + r] is the register that R register r (H registers: the R register
 * they are half of) of instruction a + i became.
 */
#define RSX_FP_SCHED_NREGS 63		/* R0..R62: RSX_FP_WORK_TEMPS (rsx_codegen.c checks they agree);
									   at most 64, the scheduler's register masks being 64 bits */
#define RSX_FP_RENAME_NREGS 48		/* R0..R47: RSX_FP_MAX_TEMPS, code with others is not renamed */
#define RSX_FP_HALF_NREGS 24		/* those with halves, H0..H47: RSX_FP_MAX_HALF_TEMPS */
int RsxFpRenamePasses(RsxFpInsn *prog, int n, int a, int b, int nregs, unsigned long long fixed, int *perm,
					  unsigned char *map);

/*
 * Copies of registers onto themselves that save passes. SCB of a pass and SCT of the next read two
 * registers between them, but SCB takes what SCT of its own pass wrote without reading it: "MOVR
 * R4.w, R4" on a half of SCT that is free, and the SCB instructions of the pass read R4.w for nothing.
 * (On SCB one can help too: what follows then goes with other instructions.)
 * For instructions a..b-1 of prog, a straight-line stretch: at most max of them, each to go in front of
 * instruction at (in that order; as prog is numbered now). Returns how many. The model gives the
 * stretch fewer passes with them, but does not look at its end (RsxFpStretchCycles).
 */
typedef struct RsxFpSelfCopy {
	int at, reg, mask;
} RsxFpSelfCopy;
int RsxFpSelfCopies(const RsxFpInsn *prog, int a, int b, RsxFpSelfCopy *copy, int max);

/* Forgets the results RsxFpRenamePasses and RsxFpPassOrder keep for code they see again (at the
   end of a compilation: they are in the arena). */
void RsxFpRenameForget(void);

/* Everything as at the start, whatever a compilation left; before RsxArenaReset. */
void RsxFpSchedReset(void);

/*
 * Should a FENCB go before the last of n straight-line instructions? Where the last writes an
 * output register (outputs: one bit per R register) and would issue on SCT of the last pass, the
 * hardware adds a pass to hand the output over; on SCB of the same pass it does not.
 */
int RsxFpFinalFence(const RsxFpInsn *code, int n, unsigned long long outputs);

#endif /* RSX_FP_SCHED_H_ */
