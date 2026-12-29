/*
 * rsx_fp_ucode.h
 *
 * Microcode of the RSX fragment program unit (NV40 family layout).
 *
 * An instruction is four 32-bit words. Each word is stored with its two halfwords swapped. An
 * instruction that reads a constant is followed by a four-word constant slot holding the value
 * (float32, halfword-swapped like the instruction words). For a uniform the slot holds zeros and
 * the runtime patches the value in, at the offsets the container lists for the parameter.
 *
 *   word 0: 0 END, 1-6 destination register, 7 destination is a half register, 8 update the
 *           condition register, 9-12 write mask, 13-16 input register, 17-20 texture unit,
 *           21 expand texture result (2x - 1), 22-23 precision (R/H/X), 24-29 opcode,
 *           30 no destination (condition register only), 31 saturate
 *   word 1: 0-17 source 0, 18-20 condition, 21-28 condition swizzle, 29 source 0 absolute
 *   word 2: 0-17 source 1, 18 source 1 absolute, 28-30 scale, 31 flow control instruction
 *   word 3: 0-17 source 2, 18 source 2 absolute, 19-29 index displacement (0x7fc when an input
 *           is read), 31 perspective correction off for the input
 *   source: 0-1 type (temp, input, constant), 2-7 register, 8 half register, 9-16 swizzle,
 *           17 negate
 *
 * Flow control instructions (word 2 bit 31): opcode BRK 0, CAL 1, IFE 2, LOOP 3, REP 4, RET 5.
 * IFE has the else target in word 2 bits 0-30 and the end target in word 3; LOOP and REP have
 * count, start and step in word 2 bits 2-9, 10-17, 19-26 and the end target in word 3. Targets
 * are word offsets from the start of the program, constant slots included.
 */

#ifndef RSX_FP_UCODE_H_
#define RSX_FP_UCODE_H_

enum {
	RSX_FP_NOP = 0x00, RSX_FP_MOV = 0x01, RSX_FP_MUL = 0x02, RSX_FP_ADD = 0x03, RSX_FP_MAD = 0x04,
	RSX_FP_DP3 = 0x05, RSX_FP_DP4 = 0x06, RSX_FP_DST = 0x07, RSX_FP_MIN = 0x08, RSX_FP_MAX = 0x09,
	RSX_FP_SLT = 0x0a, RSX_FP_SGE = 0x0b, RSX_FP_SLE = 0x0c, RSX_FP_SGT = 0x0d, RSX_FP_SNE = 0x0e,
	RSX_FP_SEQ = 0x0f, RSX_FP_FRC = 0x10, RSX_FP_FLR = 0x11, RSX_FP_KIL = 0x12, RSX_FP_PK4 = 0x13,
	RSX_FP_UP4 = 0x14, RSX_FP_DDX = 0x15,
	RSX_FP_DDY = 0x16, RSX_FP_TEX = 0x17, RSX_FP_TXP = 0x18, RSX_FP_TXD = 0x19, RSX_FP_RCP = 0x1a,
	RSX_FP_RSQ = 0x1b, RSX_FP_EX2 = 0x1c, RSX_FP_LG2 = 0x1d, RSX_FP_LIT = 0x1e, RSX_FP_LRP = 0x1f,
	RSX_FP_STR = 0x20, RSX_FP_SFL = 0x21, RSX_FP_COS = 0x22, RSX_FP_SIN = 0x23, RSX_FP_PK2 = 0x24,
	RSX_FP_UP2 = 0x25, RSX_FP_POW = 0x26, RSX_FP_PKB = 0x27, RSX_FP_UPB = 0x28, RSX_FP_PK16 = 0x29,
	RSX_FP_UP16 = 0x2a, RSX_FP_PKG = 0x2c, RSX_FP_UPG = 0x2d,
	RSX_FP_DP2A = 0x2e, RSX_FP_TXL = 0x2f, RSX_FP_TXB = 0x31, RSX_FP_DP2 = 0x38, RSX_FP_NRM = 0x39,
	RSX_FP_DIV = 0x3a, RSX_FP_DIVSQ = 0x3b, RSX_FP_LIF = 0x3c, RSX_FP_FENCT = 0x3d, RSX_FP_FENCB = 0x3e
};

/* flow control opcodes */
enum { RSX_FP_BRK = 0, RSX_FP_CAL = 1, RSX_FP_IFE = 2, RSX_FP_LOOP = 3, RSX_FP_REP = 4, RSX_FP_RET = 5 };

enum { RSX_FP_SRC_TEMP = 0, RSX_FP_SRC_INPUT = 1, RSX_FP_SRC_CONST = 2 };

/* condition codes, as for the vertex program unit */
enum { RSX_FP_COND_FL, RSX_FP_COND_LT, RSX_FP_COND_EQ, RSX_FP_COND_LE, RSX_FP_COND_GT, RSX_FP_COND_NE,
	   RSX_FP_COND_GE, RSX_FP_COND_TR };

/* input registers */
enum { RSX_FP_IN_WPOS = 0, RSX_FP_IN_COL0 = 1, RSX_FP_IN_COL1 = 2, RSX_FP_IN_FOGC = 3, RSX_FP_IN_TEX0 = 4,
	   RSX_FP_IN_FACE = 14 };

#define RSX_FP_UCODE_WORDS		4
#define RSX_FP_NO_DST			0x3f
#define RSX_FP_NREGS			48			/* R0..R47, H0..H47 */

typedef struct RsxFpSrc {
	int type;					/* RSX_FP_SRC_* */
	int index;					/* temp register; inputs and constants use the instruction's fields */
	int half;
	unsigned char swz[4];
	int neg, abs;
	int cut;					/* X: cut to its range as it is read (with fixedSrc all are) */
	int sat;					/* clamped to 0..1 as it is read, before neg and abs (NaN: 0) */
} RsxFpSrc;

typedef struct RsxFpInsn {
	int op;
	int flow;					/* op is a flow control opcode */
	int prec;					/* 0 R, 1 H, 2 X, 3 B */
	int fixedSrc;				/* X: all the operands are fixed values (cut to its range where they are not) */
	int sat, ccUpdate, scale, bx2;
	int dst, dstHalf, mask;		/* dst RSX_FP_NO_DST: writes only the condition register */
	int cond;
	unsigned char ccSwz[4];
	int input;					/* input register read by an RSX_FP_SRC_INPUT source */
	int noPersp;				/* the input read without perspective correction (g[]) */
	int texUnit;
	int halfOut;				/* a lookup or unpack whose result may be rounded to half: it may write an H
								   register (its precision stays R) */
	int nsrc;
	RsxFpSrc src[3];
	int end;
	/* flow control: targets as instruction indices, turned into word offsets by RsxFpEncode */
	int elseTarget, endTarget;
	int loopCount, loopStart, loopStep;
	/* the value of an RSX_FP_SRC_CONST source; constParam >= 0: the uniform register it belongs to
	   (constVal is then its default value, which the runtime overwrites) */
	float constVal[4];
	int constParam;
	int poolReg;				/* 1 + the literal pool register constVal is a copy of (0: none) */
	int halfCmp;				/* compares two half values: both have to be rounded to half, or neither */
	int kept;					/* computes a value kept for copies of it (ShareInFlowFp): as exact as they are */
	int tag;					/* free for the code generator's passes */
} RsxFpInsn;

void RsxFpInitInsn(RsxFpInsn *in);

/* Does the instruction carry a constant slot? */
int RsxFpHasConst(const RsxFpInsn *in);

/*
 * Encodes n instructions into words (4 per instruction, 4 more for each constant slot; at most
 * 8 * n words). wordOffset[i] receives the word offset of instruction i (n + 1 entries; the last
 * is the program's length). Returns the number of words, or -1 with *err set.
 */
int RsxFpEncode(const RsxFpInsn *in, int n, unsigned int *words, int *wordOffset, const char **err);

#endif /* RSX_FP_UCODE_H_ */
