/*
 * rsx_vp_ucode.c
 *
 * Encoding, decoding and listing of RSX vertex program instructions (see rsx_vp_ucode.h).
 *
 * Field layout (w0..w3 = the four big-endian words of an instruction):
 *
 *   w0  30 vector unit writes the output register    29, 14 update condition register
 *       27 input indexed by A0 (not generated)       26 saturate
 *       25 condition register CC1                    24 address register A1
 *       23/22/21 |src2| |src1| |src0|                15-20 vector dest temp (0x3f: none)
 *       13 conditional write                         10-12 condition, 2-9 condition swizzle
 *       0-1 address register component
 *   w1  27-31 scalar opcode   22-26 vector opcode   12-21 constant register   8-11 input register
 *       0-7 src0 bits 9-16
 *   w2  23-31 src0 bits 0-8   6-22 src1   0-5 src2 bits 11-16
 *   w3  21-31 src2 bits 0-10  17-20 scalar write mask (x = bit 20)  13-16 vector write mask
 *       7-12 scalar dest temp (0x3f: none)  2-6 output register (0x1f: none)
 *       1 constant indexed by an address register   0 last instruction
 *
 *   source (17 bits): 16 negate, 8-15 swizzle (x = bits 14-15), 2-7 temp, 0-1 register file.
 *   Unused source slots hold an input read with the identity swizzle (0x01b02).
 *
 *   Branches (BRI, BRB, CAL) keep their target in src2's swizzle and negate bits (9 bits) and its
 *   highest bit in src2's absolute value bit (word 0, bit 23); BRB
 *   keeps the boolean register in src2's temp bits 2-6 and "branch if true" in bit 7.
 *   TXL keeps its texture unit in src1's temp bits.
 */

#include <stdio.h>
#include <string.h>

#include "rsx_vp_ucode.h"

#define NO_TEMP		0x3f
#define NO_OUT		0x1f
#define IDLE_SRC	0x01b02

static const char *const vecNames[] = {
	"NOP", "MOV", "MUL", "ADD", "MAD", "DP3", "DPH", "DP4", "DST", "MIN", "MAX", "SLT", "SGE",
	"ARL", "FRC", "FLR", "SEQ", "SFL", "SGT", "SLE", "SNE", "STR", "SSG", "ARR", "ARA", "TXL"
};

static const char *const scaNames[] = {
	"NOP", "MOV", "RCP", "RCC", "RSQ", "EXP", "LOG", "LIT", NULL, "BRI", NULL, "CAL", "RET",
	"LG2", "EX2", "SIN", "COS", "BRB", NULL, "PUSHA", "POPA"
};

static const char *const condNames[] = { "FL", "LT", "EQ", "LE", "GT", "NE", "GE", "TR" };

const char *RsxVpVecOpName(int op)
{
	return op >= 0 && op < (int) (sizeof(vecNames) / sizeof(vecNames[0])) ? vecNames[op] : NULL;
}

const char *RsxVpScaOpName(int op)
{
	return op >= 0 && op < (int) (sizeof(scaNames) / sizeof(scaNames[0])) ? scaNames[op] : NULL;
}

/* Source slots read by a vector op, as a bit mask. */
static int VecSlots(int op)
{
	switch(op) {
	case RSX_VEC_NOP:
		return 0;
	case RSX_VEC_MOV: case RSX_VEC_ARL: case RSX_VEC_FRC: case RSX_VEC_FLR: case RSX_VEC_SSG:
	case RSX_VEC_ARR: case RSX_VEC_ARA: case RSX_VEC_TXL:
		return 1;
	case RSX_VEC_ADD:
		return 1 | 4;
	case RSX_VEC_MAD:
		return 1 | 2 | 4;
	default:
		return 1 | 2;
	}
}

static int IsBranch(int op)
{
	return op == RSX_SCA_BRI || op == RSX_SCA_BRB || op == RSX_SCA_CAL;
}

/* Source slots read by a scalar op. */
static int ScaSlots(int op)
{
	switch(op) {
	case RSX_SCA_NOP: case RSX_SCA_BRI: case RSX_SCA_BRB: case RSX_SCA_CAL: case RSX_SCA_RET:
	case RSX_SCA_PUSHA: case RSX_SCA_POPA:
		return 0;
	default:
		return 4;
	}
}

int RsxVpSlots(const RsxVpInsn *in)
{
	return VecSlots(in->vecOp) | ScaSlots(in->scaOp);
}

static unsigned int SwzBits(const unsigned char *swz)
{
	return ((swz[0] & 3) << 6) | ((swz[1] & 3) << 4) | ((swz[2] & 3) << 2) | (swz[3] & 3);
}

static void SwzFromBits(unsigned int bits, unsigned char *swz)
{
	swz[0] = (bits >> 6) & 3;
	swz[1] = (bits >> 4) & 3;
	swz[2] = (bits >> 2) & 3;
	swz[3] = bits & 3;
}

/* Hardware write mask: x is the most significant of the four bits. */
static unsigned int MaskBits(int mask)
{
	return ((mask & 1) << 3) | ((mask & 2) << 1) | ((mask & 4) >> 1) | ((mask & 8) >> 3);
}

void RsxVpInitInsn(RsxVpInsn *insn)
{
	int i;

	memset(insn, 0, sizeof(*insn));
	insn->vec.temp = insn->vec.out = RSX_VP_NO_REG;
	insn->sca.temp = insn->sca.out = RSX_VP_NO_REG;
	insn->cond = RSX_COND_TR;
	for(i = 0; i < 4; i++)
		insn->ccSwz[i] = i;
}

RsxVpSrc RsxVpMakeSrc(int type, int index)
{
	RsxVpSrc s;
	int i;

	memset(&s, 0, sizeof(s));
	s.type = type;
	s.index = index;
	for(i = 0; i < 4; i++)
		s.swz[i] = i;
	return s;
}

const char *RsxVpEncode(const RsxVpInsn *in, unsigned int w[RSX_VP_UCODE_WORDS])
{
	unsigned int src[3];
	int slots, i, input = -1, cnst = -1, rel = -1, addrReg = 0, addrSwz = 0, out = NO_OUT;
	const RsxVpSrc *s;

	if(!RsxVpVecOpName(in->vecOp) || !RsxVpScaOpName(in->scaOp))
		return "undefined opcode";
	slots = VecSlots(in->vecOp) | ScaSlots(in->scaOp);
	if(IsBranch(in->scaOp) && (VecSlots(in->vecOp) & 4))
		return "a branch cannot be paired with an operation that reads src2";

	for(i = 0; i < 3; i++) {
		s = &in->src[i];
		src[i] = IDLE_SRC;
		if(!(slots & (1 << i)) || s->type == RSX_SRC_NONE)
			continue;
		switch(s->type) {
		case RSX_SRC_TEMP:
			if(s->index < 0 || s->index > 63)
				return "temp register out of range";
			break;
		case RSX_SRC_INPUT:
			if(s->index < 0 || s->index > 15)
				return "input register out of range";
			if(input >= 0 && input != s->index)
				return "more than one input register";
			input = s->index;
			break;
		case RSX_SRC_CONST:
			if(s->index < 0 || s->index > 1023)
				return "constant register out of range";
			if((cnst >= 0 && cnst != s->index) || (rel >= 0 && (rel != s->rel ||
					(s->rel && (addrReg != s->addrReg || addrSwz != s->addrSwz)))))
				return "more than one constant register";
			cnst = s->index;
			rel = s->rel;
			addrReg = s->addrReg;
			addrSwz = s->addrSwz;
			break;
		default:
			return "invalid source register file";
		}
		src[i] = (unsigned int) s->type | ((s->type == RSX_SRC_TEMP ? s->index : 0) << 2) |
				 (SwzBits(s->swz) << 8) | ((s->neg ? 1u : 0u) << 16);
	}
	if(in->vecOp == RSX_VEC_TXL)
		src[1] = (unsigned int) RSX_SRC_INPUT | ((in->texUnit & 0x3f) << 2) | (0x1bu << 8);
	if(IsBranch(in->scaOp)) {
		if(in->target < 0 || in->target > 0x3ff)
			return "branch target out of range";
		src[2] = (unsigned int) RSX_SRC_INPUT | ((unsigned int) (in->target & 0x1ff) << 8);
		if(in->scaOp == RSX_SCA_BRB)
			src[2] |= ((in->boolReg & 0x1f) << 2) | ((in->boolTrue ? 1u : 0u) << 7);
	}

	if(in->vec.out != RSX_VP_NO_REG && in->sca.out != RSX_VP_NO_REG)
		return "both units write an output register";
	if(in->vec.out != RSX_VP_NO_REG)
		out = in->vec.out;
	else if(in->sca.out != RSX_VP_NO_REG)
		out = in->sca.out;
	if(out < 0 || out > NO_OUT)
		return "output register out of range";
	if(in->vec.temp > 63 || in->sca.temp > 63)
		return "temp register out of range";

	w[0] = ((in->vec.out != RSX_VP_NO_REG) << 30) | ((in->ccUpdate ? 1u : 0u) << 29) |
		   ((in->ccUpdate ? 1u : 0u) << 14) | ((in->sat ? 1u : 0u) << 26) |
		   ((in->ccReg ? 1u : 0u) << 25) | ((addrReg & 1) << 24) |
		   ((IsBranch(in->scaOp) ? (unsigned int) in->target >> 9 : in->src[2].abs && (slots & 4) ? 1u : 0u) << 23) |
		   ((in->src[1].abs && (slots & 2) ? 1u : 0u) << 22) |
		   ((in->src[0].abs && (slots & 1) ? 1u : 0u) << 21) |
		   ((unsigned int) (in->vec.temp == RSX_VP_NO_REG ? NO_TEMP : in->vec.temp) << 15) |
		   ((in->ccTest ? 1u : 0u) << 13) | ((in->cond & 7) << 10) | (SwzBits(in->ccSwz) << 2) |
		   (addrSwz & 3);
	w[1] = ((unsigned int) in->scaOp << 27) | ((unsigned int) in->vecOp << 22) |
		   ((unsigned int) (cnst < 0 ? 0 : cnst) << 12) | ((unsigned int) (input < 0 ? 0 : input) << 8) |
		   (src[0] >> 9);
	w[2] = ((src[0] & 0x1ff) << 23) | (src[1] << 6) | (src[2] >> 11);
	w[3] = ((src[2] & 0x7ff) << 21) | (MaskBits(in->sca.mask) << 17) | (MaskBits(in->vec.mask) << 13) |
		   ((unsigned int) (in->sca.temp == RSX_VP_NO_REG ? NO_TEMP : in->sca.temp) << 7) |
		   ((unsigned int) out << 2) | ((rel > 0 ? 1u : 0u) << 1) | (in->last ? 1u : 0u);
	return NULL;
}

void RsxVpDecode(const unsigned int w[RSX_VP_UCODE_WORDS], RsxVpInsn *in)
{
	unsigned int src[3];
	int slots, i, temp, out;

	RsxVpInitInsn(in);
	in->vecOp = (w[1] >> 22) & 0x1f;
	in->scaOp = (w[1] >> 27) & 0x1f;
	in->sat = (w[0] >> 26) & 1;
	in->ccUpdate = (w[0] >> 29) & 1;
	in->ccReg = (w[0] >> 25) & 1;
	in->ccTest = (w[0] >> 13) & 1;
	in->cond = (w[0] >> 10) & 7;
	SwzFromBits((w[0] >> 2) & 0xff, in->ccSwz);
	in->last = w[3] & 1;

	src[0] = ((w[1] & 0xff) << 9) | (w[2] >> 23);
	src[1] = (w[2] >> 6) & 0x1ffff;
	src[2] = ((w[2] & 0x3f) << 11) | (w[3] >> 21);
	slots = VecSlots(in->vecOp) | ScaSlots(in->scaOp);
	for(i = 0; i < 3; i++) {
		RsxVpSrc *s = &in->src[i];

		if(!(slots & (1 << i)))
			continue;
		s->type = src[i] & 3;
		switch(s->type) {
		case RSX_SRC_TEMP: s->index = (src[i] >> 2) & 0x3f; break;
		case RSX_SRC_INPUT: s->index = (w[1] >> 8) & 0xf; break;
		case RSX_SRC_CONST:
			s->index = (w[1] >> 12) & 0x3ff;
			s->rel = (w[3] >> 1) & 1;
			s->addrReg = (w[0] >> 24) & 1;
			s->addrSwz = w[0] & 3;
			break;
		}
		SwzFromBits((src[i] >> 8) & 0xff, s->swz);
		s->neg = (src[i] >> 16) & 1;
		s->abs = (w[0] >> (21 + i)) & 1;
	}
	if(in->vecOp == RSX_VEC_TXL)
		in->texUnit = (src[1] >> 2) & 0x3f;
	if(IsBranch(in->scaOp)) {
		in->target = ((src[2] >> 8) & 0x1ff) | (((w[0] >> 23) & 1) << 9);
		in->boolReg = (src[2] >> 2) & 0x1f;
		in->boolTrue = (src[2] >> 7) & 1;
	}

	out = (w[3] >> 2) & 0x1f;
	temp = (w[0] >> 15) & 0x3f;
	if(in->vecOp != RSX_VEC_NOP) {
		in->vec.temp = temp == NO_TEMP ? RSX_VP_NO_REG : temp;
		in->vec.mask = MaskBits((w[3] >> 13) & 0xf);
	}
	if((w[0] >> 30) & 1)
		in->vec.out = out;
	temp = (w[3] >> 7) & 0x3f;
	if(in->scaOp != RSX_SCA_NOP && !IsBranch(in->scaOp)) {
		in->sca.temp = temp == NO_TEMP ? RSX_VP_NO_REG : temp;
		in->sca.mask = MaskBits((w[3] >> 17) & 0xf);
		if(!((w[0] >> 30) & 1) && out != NO_OUT)
			in->sca.out = out;
	}
}

/********************************************* Listing *********************************************/

static char *SwzText(char *p, const unsigned char *swz)
{
	static const char xyzw[] = "xyzw";
	int i;

	if(swz[0] == 0 && swz[1] == 1 && swz[2] == 2 && swz[3] == 3)
		return p;
	*p++ = '.';
	if(swz[0] == swz[1] && swz[1] == swz[2] && swz[2] == swz[3]) {
		*p++ = xyzw[swz[0] & 3];
	} else {
		for(i = 0; i < 4; i++)
			*p++ = xyzw[swz[i] & 3];
	}
	*p = '\0';
	return p;
}

static char *MaskText(char *p, int mask)
{
	static const char xyzw[] = "xyzw";
	int i;

	if((mask & 15) != 15) {
		*p++ = '.';
		for(i = 0; i < 4; i++) {
			if(mask & (1 << i))
				*p++ = xyzw[i];
		}
	}
	*p = '\0';
	return p;
}

static char *CondText(char *p, const RsxVpInsn *in, int always)
{
	if(!in->ccTest && !always)
		return p;
	p += sprintf(p, "(%s%s", condNames[in->cond & 7], in->ccReg ? "1" : "");
	if(in->cond != RSX_COND_TR && in->cond != RSX_COND_FL)
		p = SwzText(p, in->ccSwz);
	*p++ = ')';
	*p = '\0';
	return p;
}

static char *SrcText(char *p, const RsxVpSrc *s)
{
	static const char xyzw[] = "xyzw";

	if(s->neg)
		*p++ = '-';
	if(s->abs)
		*p++ = '|';
	switch(s->type) {
	case RSX_SRC_TEMP: p += sprintf(p, "R%d", s->index); break;
	case RSX_SRC_INPUT: p += sprintf(p, "v[%d]", s->index); break;
	case RSX_SRC_CONST:
		if(s->rel)
			p += sprintf(p, "c[A%d.%c+%d]", s->addrReg, xyzw[s->addrSwz & 3], s->index);
		else
			p += sprintf(p, "c[%d]", s->index);
		break;
	default: p += sprintf(p, "?src"); break;
	}
	p = SwzText(p, s->swz);
	if(s->abs)
		*p++ = '|';
	*p = '\0';
	return p;
}

static char *DstText(char *p, const RsxVpDst *d, int addr)
{
	if(addr)
		p += sprintf(p, "A%d", d->temp);
	else if(d->out != RSX_VP_NO_REG && d->temp != RSX_VP_NO_REG)
		p += sprintf(p, "o[%d] R%d", d->out, d->temp);
	else if(d->out != RSX_VP_NO_REG)
		p += sprintf(p, "o[%d]", d->out);
	else if(d->temp != RSX_VP_NO_REG)
		p += sprintf(p, "R%d", d->temp);
	else
		p += sprintf(p, "RC");
	return MaskText(p, d->mask);
}

static void OpText(char *p, const char *name, const RsxVpInsn *in, const RsxVpDst *d, int addr,
				   int slots)
{
	int i;

	p += sprintf(p, "%s%s%s ", name, in->ccUpdate ? (in->ccReg ? "C1" : "C") : "", in->sat ? "_sat" : "");
	p = DstText(p, d, addr);
	p = CondText(p, in, 0);
	for(i = 0; i < 3; i++) {
		if(slots & (1 << i)) {
			*p++ = ',';
			*p++ = ' ';
			p = SrcText(p, &in->src[i]);
		}
	}
	if(in->vecOp == RSX_VEC_TXL && d == &in->vec)
		sprintf(p, ", TEX%d", in->texUnit);
}

int RsxVpFormat(const RsxVpInsn *in, char *line0, char *line1)
{
	char *line = line0, *p;
	int n = 0;

	if(in->scaOp != RSX_SCA_NOP) {
		p = line;
		switch(in->scaOp) {
		case RSX_SCA_BRI:
		case RSX_SCA_CAL:
			p += sprintf(p, "%s", scaNames[in->scaOp]);
			p = CondText(p, in, 1);
			sprintf(p, " L%d", in->target);
			break;
		case RSX_SCA_BRB:
			sprintf(p, "BRB %sb%d, L%d", in->boolTrue ? "" : "!", in->boolReg, in->target);
			break;
		default:
			OpText(p, RsxVpScaOpName(in->scaOp) ? RsxVpScaOpName(in->scaOp) : "SCA?", in, &in->sca, 0,
				   ScaSlots(in->scaOp));
			break;
		}
		n++;
		line = line1;
	}
	if(in->vecOp != RSX_VEC_NOP) {
		OpText(line, RsxVpVecOpName(in->vecOp) ? RsxVpVecOpName(in->vecOp) : "VEC?", in, &in->vec,
			   in->vecOp == RSX_VEC_ARL || in->vecOp == RSX_VEC_ARR || in->vecOp == RSX_VEC_ARA,
			   VecSlots(in->vecOp));
		n++;
	} else if(!n) {
		strcpy(line, in->last ? "END" : "NOP");
		n++;
	}
	return n;
}
