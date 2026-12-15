/*
 * rsx_vp_ucode.h
 *
 * RSX vertex program microcode: one instruction as fields, its 128-bit encoding, and its text
 * form (one line per active unit).
 *
 * An instruction drives two units that run in parallel: the vector unit (MOV MUL ADD MAD DP3 ...)
 * and the scalar unit (RCP RSQ EX2 LG2 SIN COS ..., and the branches). Each unit writes a temp,
 * an output register, or both; the units share the source operands, the single input register
 * index and the single constant register index of the instruction.
 */

#ifndef RSX_VP_UCODE_H_
#define RSX_VP_UCODE_H_

/* Vector unit opcodes (word 1, bits 22-26). */
enum RsxVpVecOp {
	RSX_VEC_NOP = 0x00, RSX_VEC_MOV = 0x01, RSX_VEC_MUL = 0x02, RSX_VEC_ADD = 0x03,
	RSX_VEC_MAD = 0x04, RSX_VEC_DP3 = 0x05, RSX_VEC_DPH = 0x06, RSX_VEC_DP4 = 0x07,
	RSX_VEC_DST = 0x08, RSX_VEC_MIN = 0x09, RSX_VEC_MAX = 0x0a, RSX_VEC_SLT = 0x0b,
	RSX_VEC_SGE = 0x0c, RSX_VEC_ARL = 0x0d, RSX_VEC_FRC = 0x0e, RSX_VEC_FLR = 0x0f,
	RSX_VEC_SEQ = 0x10, RSX_VEC_SFL = 0x11, RSX_VEC_SGT = 0x12, RSX_VEC_SLE = 0x13,
	RSX_VEC_SNE = 0x14, RSX_VEC_STR = 0x15, RSX_VEC_SSG = 0x16, RSX_VEC_ARR = 0x17,
	RSX_VEC_ARA = 0x18, RSX_VEC_TXL = 0x19
};

/* Scalar unit opcodes (word 1, bits 27-31). */
enum RsxVpScaOp {
	RSX_SCA_NOP = 0x00, RSX_SCA_MOV = 0x01, RSX_SCA_RCP = 0x02, RSX_SCA_RCC = 0x03,
	RSX_SCA_RSQ = 0x04, RSX_SCA_EXP = 0x05, RSX_SCA_LOG = 0x06, RSX_SCA_LIT = 0x07,
	RSX_SCA_BRI = 0x09, RSX_SCA_CAL = 0x0b, RSX_SCA_RET = 0x0c, RSX_SCA_LG2 = 0x0d,
	RSX_SCA_EX2 = 0x0e, RSX_SCA_SIN = 0x0f, RSX_SCA_COS = 0x10, RSX_SCA_BRB = 0x11,
	RSX_SCA_PUSHA = 0x13, RSX_SCA_POPA = 0x14
};

/* Condition codes, as encoded. */
enum RsxVpCond {
	RSX_COND_FL, RSX_COND_LT, RSX_COND_EQ, RSX_COND_LE, RSX_COND_GT, RSX_COND_NE, RSX_COND_GE,
	RSX_COND_TR
};

/* Source register files, as encoded. */
enum RsxVpSrcType { RSX_SRC_NONE = 0, RSX_SRC_TEMP = 1, RSX_SRC_INPUT = 2, RSX_SRC_CONST = 3 };

#define RSX_VP_NO_REG		(-1)

typedef struct RsxVpSrc {
	int type;					/* RsxVpSrcType */
	int index;					/* temp, input or constant register */
	unsigned char swz[4];		/* component read for x, y, z, w */
	int neg, abs;
	int rel;					/* constant indexed by an address register: c[A<addrReg>.<addrSwz>+index] */
	int addrReg, addrSwz;
} RsxVpSrc;

/* What one unit writes: a temp, an output register, both, or neither (only the condition codes). */
typedef struct RsxVpDst {
	int temp;					/* R0..R31, or RSX_VP_NO_REG; A0/A1 for ARL, ARR and ARA */
	int out;					/* o[0]..o[15], or RSX_VP_NO_REG */
	int mask;					/* bit 0 = x ... bit 3 = w */
} RsxVpDst;

typedef struct RsxVpInsn {
	int vecOp, scaOp;
	RsxVpDst vec, sca;
	RsxVpSrc src[3];			/* slots: vector ops read 0..2 (ADD reads 0 and 2), scalar ops read 2 */
	int sat;
	int ccUpdate;				/* the written values also update the condition register */
	int ccReg;					/* 0: CC0, 1: CC1 (tested and updated) */
	int ccTest;					/* write only where the condition holds */
	int cond;					/* RsxVpCond; also the branch condition of BRI and CAL */
	unsigned char ccSwz[4];
	int target;					/* BRI, BRB, CAL: instruction index */
	int boolReg, boolTrue;		/* BRB: branch if b<boolReg> == boolTrue */
	int texUnit;				/* TXL */
	int last;
} RsxVpInsn;

#define RSX_VP_UCODE_WORDS	4

/* An instruction that writes nothing and reads nothing, with every field at its idle value. */
void RsxVpInitInsn(RsxVpInsn *insn);

/* A source reading register <index> of file <type> with the identity swizzle. */
RsxVpSrc RsxVpMakeSrc(int type, int index);

/*
 * Encodes one instruction. Returns NULL on success, else a description of the field that does not
 * fit (for example two different input registers in one instruction).
 */
const char *RsxVpEncode(const RsxVpInsn *insn, unsigned int words[RSX_VP_UCODE_WORDS]);

/* Decodes the words of one instruction (inverse of RsxVpEncode for every encodable instruction). */
void RsxVpDecode(const unsigned int words[RSX_VP_UCODE_WORDS], RsxVpInsn *insn);

/* Names, NULL when the opcode is not defined. */
/* Source slots the instruction reads, as a bit mask (bit 0 = src0). */
int RsxVpSlots(const RsxVpInsn *insn);

const char *RsxVpVecOpName(int op);
const char *RsxVpScaOpName(int op);

/*
 * Text of an instruction, one line per active unit: the scalar
 * unit's first. Returns the number of lines (1 or 2) written to line0/line1 (each at least
 * RSX_VP_TEXT_MAX bytes). Branch targets print as L<target>.
 */
#define RSX_VP_TEXT_MAX		128
int RsxVpFormat(const RsxVpInsn *insn, char *line0, char *line1);

#endif /* RSX_VP_UCODE_H_ */
