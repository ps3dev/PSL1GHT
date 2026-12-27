/*
 * rsx_fp_ucode.c
 *
 * Encoder for RSX fragment program microcode (see rsx_fp_ucode.h).
 */

#include <string.h>

#include "rsx_fp_ucode.h"

void RsxFpInitInsn(RsxFpInsn *in)
{
	int i;

	memset(in, 0, sizeof(*in));
	in->mask = 15;
	in->cond = RSX_FP_COND_TR;
	for(i = 0; i < 4; i++)
		in->ccSwz[i] = i;
	for(i = 0; i < 3; i++) {
		in->src[i].swz[0] = 0;
		in->src[i].swz[1] = 1;
		in->src[i].swz[2] = 2;
		in->src[i].swz[3] = 3;
	}
	in->constParam = -1;
}

int RsxFpHasConst(const RsxFpInsn *in)
{
	int i;

	if(in->flow)
		return 0;
	for(i = 0; i < in->nsrc; i++) {
		if(in->src[i].type == RSX_FP_SRC_CONST)
			return 1;
	}
	return 0;
}

static unsigned int Swap(unsigned int w)
{
	return (w >> 16) | (w << 16);
}

static unsigned int SwzBits(const unsigned char *swz)
{
	return (swz[0] & 3) | (swz[1] & 3) << 2 | (swz[2] & 3) << 4 | (swz[3] & 3) << 6;
}

static unsigned int SrcBits(const RsxFpSrc *s)
{
	return (s->type & 3) | (s->type == RSX_FP_SRC_TEMP ? (s->index & 0x3f) << 2 | (s->half & 1) << 8 : 0) |
		   SwzBits(s->swz) << 9 | (s->neg & 1) << 17;
}

static unsigned int FloatBits(float f)
{
	unsigned int u;

	memcpy(&u, &f, 4);
	return u;
}

static int IsLookup(int op)
{
	return op == RSX_FP_TEX || op == RSX_FP_TXP || op == RSX_FP_TXB || op == RSX_FP_TXL || op == RSX_FP_TXD;
}

int RsxFpEncode(const RsxFpInsn *ins, int n, unsigned int *words, int *wordOffset, const char **err)
{
	int i, k, pos = 0, readsInput, badReg;
	unsigned int w[4];
	RsxFpSrc unused;

	memset(&unused, 0, sizeof(unused));
	unused.swz[1] = 1;
	unused.swz[2] = 2;
	unused.swz[3] = 3;
	for(i = 0; i < n; i++) {
		wordOffset[i] = pos;
		pos += 4 + (RsxFpHasConst(&ins[i]) ? 4 : 0);
	}
	wordOffset[n] = pos;

	pos = 0;
	for(i = 0; i < n; i++) {
		const RsxFpInsn *in = &ins[i];
		const RsxFpSrc *s[3];

		if(in->nsrc > 3 || in->op < 0 || in->op > 0x3f || in->texUnit < 0 || in->texUnit > 15) {
			*err = "fragment instruction field out of range";
			return -1;
		}
		readsInput = 0;
		badReg = !in->flow && in->op != RSX_FP_KIL && in->dst != RSX_FP_NO_DST && (in->dst < 0 || in->dst >= RSX_FP_NREGS);
		for(k = 0; k < 3; k++) {
			s[k] = k < in->nsrc ? &in->src[k] : &unused;
			if(k < in->nsrc && in->src[k].type == RSX_FP_SRC_INPUT)
				readsInput = 1;
			if(k < in->nsrc && !in->flow && in->src[k].type == RSX_FP_SRC_TEMP && (in->src[k].index < 0 || in->src[k].index >= RSX_FP_NREGS))
				badReg = 1;
		}
		if(badReg) {			/* R48, H48 and up do not exist; from 64 on they would name others */
			*err = "fragment instruction names a register the RSX does not have";
			return -1;
		}
		w[0] = (in->end & 1) | (in->dst & 0x3f) << 1 | (in->dstHalf & 1) << 7 | (in->ccUpdate & 1) << 8 |
			   (in->mask & 15) << 9 | (in->input & 15) << 13 | (in->texUnit & 15) << 17 | (in->bx2 & 1) << 21 |
			   (in->prec & 3) << 22 | (in->op & 0x3f) << 24 | (in->dst == RSX_FP_NO_DST) << 30 |
			   (unsigned int) (in->sat & 1) << 31;
		w[1] = SrcBits(s[0]) | (in->cond & 7) << 18 | SwzBits(in->ccSwz) << 21 | (s[0]->abs & 1) << 29;
		w[2] = SrcBits(s[1]) | (s[1]->abs & 1) << 18 | (in->scale & 7) << 28;
		/* how the operands are read, three bits each (19-21, 22-24, 25-27): 0 in the instruction's own
		   precision, cut to [-2, 2] in X and [-1, 1] in B; 5 as they are ("fixed f = 0.5 - 3 * k * 0.01"
		   with k = 2 read the 6 as 2 without). As the reference compiler: a NRM of an R register never
		   shares its pass with a lookup without them, and a copy's operand is its result. A lookup's
		   coordinate has none */
		if(in->op == RSX_FP_NRM || (in->prec >= 2 && !in->fixedSrc && !IsLookup(in->op) && (in->op != RSX_FP_MOV || in->scale)))
			for(k = 0; k < in->nsrc; k++)
				if(!in->src[k].cut)
					w[2] |= 5u << (19 + k * 3);
		for(k = 0; k < in->nsrc; k++)			/* 4: clamped to 0..1 */
			if(in->src[k].sat)
				w[2] = (w[2] & ~(7u << (19 + k * 3))) | 4u << (19 + k * 3);
		w[3] = SrcBits(s[2]) | (s[2]->abs & 1) << 18 | (readsInput ? 0x7fcu << 19 : 0) |
			   (unsigned int) (readsInput && in->noPersp) << 31;
		if(in->flow) {
			w[0] = (in->end & 1) | (in->prec & 3) << 22 | (in->op & 0x3f) << 24 | (in->dst & 0x3f) << 1 |
				   (in->mask & 15) << 9;
			w[1] = (in->cond & 7) << 18 | SwzBits(in->ccSwz) << 21;
			w[3] = 0;
			switch(in->op) {
			case RSX_FP_IFE:
				w[2] = (unsigned int) wordOffset[in->elseTarget] & 0x7fffffff;
				w[3] = (unsigned int) wordOffset[in->endTarget];
				break;
			case RSX_FP_LOOP: case RSX_FP_REP:
				w[2] = (in->loopCount & 0xff) << 2 | (in->loopStart & 0xff) << 10 | (in->loopStep & 0xff) << 19;
				w[3] = (unsigned int) wordOffset[in->endTarget];
				break;
			default:
				w[2] = 0;
				break;
			}
			w[2] |= 1u << 31;
		}
		for(k = 0; k < 4; k++)
			words[pos++] = Swap(w[k]);
		if(RsxFpHasConst(in)) {
			for(k = 0; k < 4; k++)
				words[pos++] = Swap(FloatBits(in->constVal[k]));
		}
	}
	return pos;
}
