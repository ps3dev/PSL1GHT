/*
 * The mix job: one block of the audio port from the voices of audiomix.
 *
 * Its input buffer holds the state first, then the sample segments the host loaded for the
 * block (see audiomix_job.h). For each playing voice it
 *
 *   1. converts the voice's frames to float pairs (L, R) in its scratch, 16 bytes of samples at a
 *      time with one shuffle per output vector; a mono frame becomes a pair of equal values.
 *      PS-ADPCM it decodes frame by frame, going on from the decoder's last two samples;
 *   2. joins the frames of the voice's next buffer to them, moved by one frame where the first
 *      segment had an odd number of frames, or the frames of its loop, as often as the block
 *      needs them; PS-ADPCM it decodes on after them, the loop once more each time round;
 *   3. resamples them into its output, by cubic (Catmull-Rom) or linear interpolation, two output
 *      frames per vector: the place of every output frame follows from the block's start, so no
 *      frame waits for the one before; at 48 kHz from a whole frame it adds the frames as they
 *      are, which both interpolations give there. Cubic interpolation needs the frame before the
 *      voice's first, which the voice state keeps from the block before. The volume slides
 *      over the block from where the last block left it to the voice's target, or to 0 where the
 *      voice stops or pauses.
 *
 * Then it applies the master volume, which slides the same way, and limits the mix to -1..1:
 * softly with the limiter (see audiomix_job.h), else by clamping it. It puts the mix into the
 * audio port's ring and the advanced state back to main memory, both on env->dma_tag: the module
 * waits for them, the job need not. With the state goes the time the job took, from its start to
 * its puts, in decrementer ticks: the time of the module's DMA before and after it is not in it.
 */

#include <stdint.h>
#include <spu_intrinsics.h>
#include <spu_mfcio.h>

#include <mars/job.h>

#include "audiomix_job.h"

#define Z	0x80	/* a shuffle control byte that makes 0x00 */

/* jobs build with -Os, which would call these for every pair of output frames */
#define INLINE	static inline __attribute__((always_inline))

/*
 * Per format, the shuffles that turn 16 bytes of samples into float pairs: each puts a sample
 * into the top of a 32-bit lane, as an int32 that spu_convtf(, 31) makes -1..1. Indexes are into
 * two quadwords, as the samples need not be aligned: the window's offset is added to them.
 */
static const vec_uchar16 conv_pat[4][8] = {
	{	/* 8-bit mono: 16 frames, 8 vectors */
		{ 0, Z, Z, Z, 0, Z, Z, Z, 1, Z, Z, Z, 1, Z, Z, Z },
		{ 2, Z, Z, Z, 2, Z, Z, Z, 3, Z, Z, Z, 3, Z, Z, Z },
		{ 4, Z, Z, Z, 4, Z, Z, Z, 5, Z, Z, Z, 5, Z, Z, Z },
		{ 6, Z, Z, Z, 6, Z, Z, Z, 7, Z, Z, Z, 7, Z, Z, Z },
		{ 8, Z, Z, Z, 8, Z, Z, Z, 9, Z, Z, Z, 9, Z, Z, Z },
		{ 10, Z, Z, Z, 10, Z, Z, Z, 11, Z, Z, Z, 11, Z, Z, Z },
		{ 12, Z, Z, Z, 12, Z, Z, Z, 13, Z, Z, Z, 13, Z, Z, Z },
		{ 14, Z, Z, Z, 14, Z, Z, Z, 15, Z, Z, Z, 15, Z, Z, Z },
	},
	{	/* 8-bit stereo: 8 frames, 4 vectors */
		{ 0, Z, Z, Z, 1, Z, Z, Z, 2, Z, Z, Z, 3, Z, Z, Z },
		{ 4, Z, Z, Z, 5, Z, Z, Z, 6, Z, Z, Z, 7, Z, Z, Z },
		{ 8, Z, Z, Z, 9, Z, Z, Z, 10, Z, Z, Z, 11, Z, Z, Z },
		{ 12, Z, Z, Z, 13, Z, Z, Z, 14, Z, Z, Z, 15, Z, Z, Z },
	},
	{	/* 16-bit mono: 8 frames, 4 vectors */
		{ 0, 1, Z, Z, 0, 1, Z, Z, 2, 3, Z, Z, 2, 3, Z, Z },
		{ 4, 5, Z, Z, 4, 5, Z, Z, 6, 7, Z, Z, 6, 7, Z, Z },
		{ 8, 9, Z, Z, 8, 9, Z, Z, 10, 11, Z, Z, 10, 11, Z, Z },
		{ 12, 13, Z, Z, 12, 13, Z, Z, 14, 15, Z, Z, 14, 15, Z, Z },
	},
	{	/* 16-bit stereo: 4 frames, 2 vectors */
		{ 0, 1, Z, Z, 2, 3, Z, Z, 4, 5, Z, Z, 6, 7, Z, Z },
		{ 8, 9, Z, Z, 10, 11, Z, Z, 12, 13, Z, Z, 14, 15, Z, Z },
	},
};

static const uint32_t conv_vecs[4] = { 8, 4, 4, 2 };

/* the 16 bytes from the start of the first quadword, or from its middle on */
static const vec_uchar16 pair_pat[2] = {
	{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 },
	{ 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23 },
};

/* the lower halves of two vectors, the upper halves, the upper of the first and lower of the second */
static const vec_uchar16 lo_lo = { 0, 1, 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23 };
static const vec_uchar16 hi_hi = { 8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 26, 27, 28, 29, 30, 31 };
static const vec_uchar16 hi_lo = { 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23 };

/* element 0 of the first vector twice, then element 0 of the second twice */
static const vec_uchar16 pos_pat = { 0, 1, 2, 3, 0, 1, 2, 3, 16, 17, 18, 19, 16, 17, 18, 19 };

/* the upper half of a vector: the second output frame of a pair alone */
static const vec_uchar16 upper_mask = { 0, 0, 0, 0, 0, 0, 0, 0,
					0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };

/*
 * How far a slide over the block has got at the pair of output frames m: (i + 1) / 256 for its
 * frames i = 2m and 2m + 1, so that the last frame has got all the way. The next pair's is
 * RAMP_STEP more.
 */
INLINE vec_float4 ramp_at(uint32_t m)
{
	float a = (float)(2 * m + 1) * (1.0f / MIX_BLOCK_SAMPLES);
	float b = (float)(2 * m + 2) * (1.0f / MIX_BLOCK_SAMPLES);

	return spu_insert(b, spu_insert(b, spu_splats(a), 2), 3);
}

#define RAMP_STEP	(2.0f / MIX_BLOCK_SAMPLES)

/*
 * frames of format fmt from src on, as float pairs into dst: writes up to 15 frames more. Each 16
 * bytes from src on are a window over two lines of the input; the last window takes its second
 * line only where the frames reach into it, as there may be none: past the job's inputs.
 */
static void convert(vec_float4 *dst, const uint8_t *src, uint32_t frames, uint32_t fmt)
{
	const vec_uchar16 *q = (const vec_uchar16 *)((uintptr_t)src & ~(uintptr_t)15);
	uint32_t bytes = frames * MIX_FRAME_BYTES(fmt), skew = (uintptr_t)src & 15;
	vec_ushort8 off = spu_splats((unsigned short)(skew * 0x101));
	uint32_t n = conv_vecs[fmt], c, j;
	vec_uchar16 pat[8], q0, q1;

	if (!bytes)
		return;

	/* the window's offset, added to every byte: none carries, as none passes 0x8f */
	for (j = 0; j < n; j++)
		pat[j] = (vec_uchar16)spu_add((vec_ushort8)conv_pat[fmt][j], off);

	for (c = (bytes + 15) / 16 - 1; c; c--, q++) {
		q0 = q[0];
		q1 = q[1];
		for (j = 0; j < n; j++)
			*dst++ = spu_convtf((vec_int4)spu_shuffle(q0, q1, pat[j]), 31);
	}

	/* the last window: its frames end in its first line where skew + what is left fits */
	q0 = q[0];
	q1 = skew + ((bytes - 1) & 15) + 1 > 16 ? q[1] : q0;
	for (j = 0; j < n; j++)
		*dst++ = spu_convtf((vec_int4)spu_shuffle(q0, q1, pat[j]), 31);
}

/* PS-ADPCM's filters: a sample adds (f0 * the last + f1 * the one before) / 64 */
static const int32_t adpcm_f0[8] = { 0, 60, 115, 98, 122, 0, 0, 0 };
static const int32_t adpcm_f1[8] = { 0, 0, -52, -55, -60, 0, 0, 0 };

/*
 * Samples 4j to 4j + 3 of a PS-ADPCM block, each in the top nibble of a word: the lower nibble of
 * byte 2 + 2j first, from the block shifted left by 4 bits, then its upper nibble, from the
 * block. 0x80 fills with zeros.
 */
#define NIB_PAT(b)	{ 16 + b, 0x80, 0x80, 0x80, b, 0x80, 0x80, 0x80, \
			  17 + b, 0x80, 0x80, 0x80, b + 1, 0x80, 0x80, 0x80 }
static const vec_uchar16 nib_pat[7] = {
	NIB_PAT(2), NIB_PAT(4), NIB_PAT(6), NIB_PAT(8), NIB_PAT(10), NIB_PAT(12), NIB_PAT(14)
};

/*
 * frames samples of PS-ADPCM from sample sub of the block at src on into d from sample at on,
 * the blocks stride bytes apart, the decoder going on from *h1 and *h2, its last two samples,
 * which it leaves there. As the PS1
 * and PS2 decode it: filters 5 to 7 add nothing, shifts 13 to 15 work as 9, and every sample is
 * clamped to 16 bits.
 *
 * A sample is r + (f0 * s1 + f1 * s2 + 32) >> 6, r its nibble's value. That is
 * (f0 * s1 + f1 * s2 + 64 r + 32) >> 6, as 64 r is a multiple of 64: the nibbles of a block are
 * turned into 64 r + 32 four at a time first, and what is left in order for each sample is two
 * 16-bit multiplies, two adds, the shift and the clamp. Only word 0 of the vectors counts.
 */
/*
 * -O2: under the job's -Os, GCC jumps out of the loop over the samples and back again, two taken
 * branches per sample where the SPU's hint covers one.
 */
__attribute__((optimize("O2")))
static void decode(vec_int4 *d, uint32_t at, const uint8_t *src, uint32_t stride, uint32_t sub,
		   uint32_t frames, int32_t *h1, int32_t *h2)
{
	const vec_int4 hi = spu_splats(32767), lo = spu_splats(-32768);
	vec_int4 s1 = spu_splats(*h1), s2 = spu_splats(*h2);
	vec_int4 rv[MIX_ADPCM_BLOCK_FRAMES];

	while (frames) {
		vec_uchar16 q = *(const vec_uchar16 *)src, q4 = spu_slqw(q, 4);
		uint32_t head = spu_extract(q, 0), shift = head & 15, filter = (head >> 4) & 7;
		vec_short8 f0 = (vec_short8)spu_splats(adpcm_f0[filter]);
		vec_short8 f1 = (vec_short8)spu_splats(adpcm_f1[filter]);
		uint32_t i, n, j;

		if (shift > 12)
			shift = 9;
		for (j = 0; j < 7; j++) {
			/* the nibble at the top of the word, sign and all, then down to 64 r + 32 */
			vec_uint4 w = spu_and((vec_uint4)spu_shuffle(q, q4, nib_pat[j]), 0xf0000000u);
			vec_int4 r = spu_add(spu_sl(spu_rlmaska((vec_int4)w, -(int)(16 + shift)), 6), 32);

			/* each in word 0 of a vector of its own, so that the loop below just loads it */
			rv[4 * j] = r;
			rv[4 * j + 1] = spu_rlqwbyte(r, 4);
			rv[4 * j + 2] = spu_rlqwbyte(r, 8);
			rv[4 * j + 3] = spu_rlqwbyte(r, 12);
		}

		n = MIX_ADPCM_BLOCK_FRAMES - sub;
		if (n > frames)
			n = frames;
		/* at least one sample: a loop with one branch, at its end, which is hinted */
		i = sub;
		do {
			vec_int4 t = spu_add((vec_int4)spu_mulo((vec_short8)s2, f1), rv[i]);
			vec_int4 s = spu_rlmaska(spu_add((vec_int4)spu_mulo((vec_short8)s1, f0), t), -6);

			/* both compares on the unclamped sample, so that they do not wait for each other */
			s = spu_sel(spu_sel(s, hi, spu_cmpgt(s, hi)), lo, spu_cmpgt(lo, s));
			s2 = s1;
			s1 = s;
			d[at >> 2] = spu_insert(spu_extract(s, 0), d[at >> 2], at & 3);
			at++;
		} while (++i < sub + n);
		frames -= n;
		sub = 0;
		src += stride;
	}
	*h1 = spu_extract(s1, 0);
	*h2 = spu_extract(s2, 0);
}

/*
 * frames samples of dl and dr, L and R, as float pairs into f: writes up to 3 frames more. Mono
 * passes the same samples as both.
 */
static void int_pairs(vec_float4 *f, const vec_int4 *dl, const vec_int4 *dr, uint32_t frames)
{
	static const vec_uchar16 lo2 = { 0, 1, 2, 3, 16, 17, 18, 19, 4, 5, 6, 7, 20, 21, 22, 23 };
	static const vec_uchar16 hi2 = { 8, 9, 10, 11, 24, 25, 26, 27, 12, 13, 14, 15, 28, 29, 30, 31 };
	uint32_t j;

	for (j = 0; j < (frames + 3) >> 2; j++) {
		vec_float4 l = spu_convtf(dl[j], 15), r = spu_convtf(dr[j], 15);	/* / 32768 */

		f[2 * j] = spu_shuffle(l, r, lo2);
		f[2 * j + 1] = spu_shuffle(l, r, hi2);
	}
}

/* the n1 frames of t after the first n0 of f */
static void join(vec_float4 *f, uint32_t n0, const vec_float4 *t, uint32_t n1)
{
	vec_float4 *d = f + (n0 >> 1);
	uint32_t j, vecs = (n1 + 1) >> 1;

	if (!(n0 & 1)) {
		for (j = 0; j < vecs; j++)
			d[j] = t[j];
		return;
	}

	/* frame n0 is the upper half of d[0]: every frame of t moves by one */
	d[0] = spu_shuffle(d[0], t[0], lo_lo);
	for (j = 0; j < vecs; j++)
		d[j + 1] = spu_shuffle(t[j], t[j + 1], hi_lo);
}

/*
 * Adds output frames at places pa and pb of f, in 16.16 frames, to the pair *o: each the frame
 * at its place interpolated with the next, times vol.
 */
INLINE void mix_pair(vec_float4 *o, const vec_float4 *f, uint32_t pa, uint32_t pb,
			    vec_float4 vol)
{
	uint32_t ka = pa >> MIX_FRAC_BITS, kb = pb >> MIX_FRAC_BITS;
	vec_float4 qa = spu_shuffle(f[ka >> 1], f[(ka >> 1) + 1], pair_pat[ka & 1]);
	vec_float4 qb = spu_shuffle(f[kb >> 1], f[(kb >> 1) + 1], pair_pat[kb & 1]);
	vec_float4 a = spu_shuffle(qa, qb, lo_lo);
	vec_float4 b = spu_shuffle(qa, qb, hi_hi);
	vec_uint4 pos = spu_shuffle(spu_promote(pa, 0), spu_promote(pb, 0), pos_pat);
	vec_float4 frac = spu_convtf(spu_and(pos, (unsigned int)MIX_FRAC_MASK), MIX_FRAC_BITS);

	*o = spu_madd(spu_madd(spu_sub(b, a), frac, a), vol, *o);
}

/*
 * As mix_pair(), by Catmull-Rom interpolation of the frames at and after each place with the one
 * before and the one after them, p0 to p3, at t of the way from p1 to p2:
 *
 *   p1 + t/2 (p2 - p0 + t (2 p0 - 5 p1 + 4 p2 - p3 + t (3 (p1 - p2) + p3 - p0)))
 */
INLINE void mix_pair_cubic(vec_float4 *o, const vec_float4 *f, uint32_t pa, uint32_t pb,
			   vec_float4 vol)
{
	/* the 4 frames from the one before each place on lie in 3 vectors from frame k - 1's */
	int32_t ka = (int32_t)(pa >> MIX_FRAC_BITS) - 1, kb = (int32_t)(pb >> MIX_FRAC_BITS) - 1;
	const vec_float4 *va = f + (ka >> 1), *vb = f + (kb >> 1);
	vec_uchar16 sa = pair_pat[ka & 1], sb = pair_pat[kb & 1];
	vec_float4 qa0 = spu_shuffle(va[0], va[1], sa), qa1 = spu_shuffle(va[1], va[2], sa);
	vec_float4 qb0 = spu_shuffle(vb[0], vb[1], sb), qb1 = spu_shuffle(vb[1], vb[2], sb);
	vec_float4 p0 = spu_shuffle(qa0, qb0, lo_lo), p1 = spu_shuffle(qa0, qb0, hi_hi);
	vec_float4 p2 = spu_shuffle(qa1, qb1, lo_lo), p3 = spu_shuffle(qa1, qb1, hi_hi);
	vec_uint4 pos = spu_shuffle(spu_promote(pa, 0), spu_promote(pb, 0), pos_pat);
	vec_float4 t = spu_convtf(spu_and(pos, (unsigned int)MIX_FRAC_MASK), MIX_FRAC_BITS);
	vec_float4 a = spu_sub(p2, p0);
	vec_float4 b = spu_nmsub(spu_splats(5.0f), p1,
				 spu_madd(spu_splats(4.0f), p2, spu_sub(spu_add(p0, p0), p3)));
	vec_float4 c = spu_madd(spu_splats(3.0f), spu_sub(p1, p2), spu_sub(p3, p0));
	vec_float4 y = spu_madd(spu_madd(spu_madd(c, t, b), t, a), spu_mul(t, spu_splats(0.5f)), p1);

	*o = spu_madd(y, vol, *o);
}

/*
 * The frames of a voice in f, avail of them and zeros after, the one before them in front, into
 * out from output frame d on, where the voice's resampler stands at frac. The volume slides over
 * the block from vol by dvol, both as (L, R, L, R).
 */
static void resample(vec_float4 *out, const vec_float4 *f, uint32_t avail, uint32_t d,
		     uint32_t frac, uint32_t step, vec_float4 vol, vec_float4 dvol, uint32_t cubic)
{
	vec_float4 k_step = spu_splats(RAMP_STEP), k = ramp_at(d >> 1);
	uint32_t i = d, p = frac;

	if (step == MIX_FRAC_ONE && frac == 0 && !(d & 1)) {
		/* frame for frame: frame d of the output is frame 0 of f, both at a pair's start */
		uint32_t m, frames = MIX_BLOCK_SAMPLES - d;
		const vec_float4 *src = f - (d >> 1);

		if (frames > avail)
			frames = avail;
		for (m = d >> 1; m < (d + frames + 1) >> 1; m++, k = spu_add(k, k_step))
			out[m] = spu_madd(src[m], spu_madd(dvol, k, vol), out[m]);
		return;
	}

	if (i & 1) {
		/* the output starts in the middle of a pair: its first frame alone */
		vec_float4 upper = spu_sel(spu_splats(0.0f), spu_madd(dvol, k, vol),
					   (vec_uint4)upper_mask);

		if (cubic)
			mix_pair_cubic(&out[i >> 1], f, p, p, upper);
		else
			mix_pair(&out[i >> 1], f, p, p, upper);
		i++;
		p += step;
		k = spu_add(k, k_step);
	}

	/* a frame past what was loaded adds zeros: f holds 4 of them after avail */
	if (cubic) {
		for (; i < MIX_BLOCK_SAMPLES && ((p + step) >> MIX_FRAC_BITS) < avail;
		     i += 2, p += 2 * step, k = spu_add(k, k_step))
			mix_pair_cubic(&out[i >> 1], f, p, p + step, spu_madd(dvol, k, vol));

		/*
		 * Where the voice runs out between the frames of a pair, its second is past the end,
		 * but would still take some of the last frame, as the one before: its first alone.
		 */
		if (i < MIX_BLOCK_SAMPLES && (p >> MIX_FRAC_BITS) < avail) {
			vec_float4 lower = spu_sel(spu_madd(dvol, k, vol), spu_splats(0.0f),
						   (vec_uint4)upper_mask);

			mix_pair_cubic(&out[i >> 1], f, p, p, lower);
		}
	} else {
		for (; i < MIX_BLOCK_SAMPLES && (p >> MIX_FRAC_BITS) < avail;
		     i += 2, p += 2 * step, k = spu_add(k, k_step))
			mix_pair(&out[i >> 1], f, p, p + step, spu_madd(dvol, k, vol));
	}
}

/*
 * Moves the voice on by k frames: round its loop if it passes the loop's end, to its next buffer
 * if it passes the end of this one.
 */
static void advance(struct mix_voice_state *vs, uint32_t k)
{
	uint32_t fmt = vs->format;
	uint32_t left = mix_frames(fmt, vs->pos, vs->sub, mix_pass_end(vs));

	if (k < left) {
		mix_seek(vs, vs->pos, vs->sub + k);
		return;
	}

	if (vs->flags & MIX_VS_LOOP) {
		uint32_t len = mix_frames(fmt, vs->loop_start, 0, vs->loop_end);

		mix_seek(vs, vs->loop_start, (k - left) % len);
		return;
	}

	if (vs->next_start) {
		mix_seek(vs, vs->next_start, k - left);
		vs->end = vs->next_end;
		vs->next_start = vs->next_end = 0;
		vs->flags |= MIX_VS_SWAPPED;
		if (vs->pos < vs->end)
			return;
	}

	vs->flags = (vs->flags & ~MIX_VS_ON) | MIX_VS_ENDED;
}

/* (l, r, l, r) */
/*
 * The voice's block in v through its low-pass, added to the mix in o: frame m with k from filt_k
 * to filt_tgt, (m + 1) / 256 of the way. Each stage is y = a x + k y, a = 1 - k: only k y waits
 * for the sample before, and the two stages and L and R run side by side. Lanes 0 and 1 hold L
 * and R. At -O2, which unrolls the loop: -Os leaves each pair of frames a loop of its own.
 */
__attribute__((optimize("O2")))
static void lowpass(vec_float4 *o, vec_float4 *in, struct mix_voice_state *vs)
{
	vec_float4 one = spu_splats(1.0f), two = spu_splats(2.0f);
	vec_float4 k0 = spu_splats(vs->filt_k);
	vec_float4 dk = spu_splats((vs->filt_tgt - vs->filt_k) * (1.0f / MIX_BLOCK_SAMPLES));
	vec_float4 na = spu_splats(1.0f), nb = spu_splats(2.0f);
	vec_float4 y1, y2;
	uint32_t j;

	/* turned on from none: no samples before to go on from */
	if (vs->filt_k == 0.0f)
		vs->filt_y1[0] = vs->filt_y1[1] = vs->filt_y2[0] = vs->filt_y2[1] = 0.0f;
	y1 = spu_insert(vs->filt_y1[1], spu_promote(vs->filt_y1[0], 0), 1);
	y2 = spu_insert(vs->filt_y2[1], spu_promote(vs->filt_y2[0], 0), 1);

	for (j = 0; j < MIX_BLOCK_BYTES / 16; j++) {
		vec_float4 v = in[j], xb = spu_rlqwbyte(v, 8), ya;
		vec_float4 ka = spu_madd(dk, na, k0), kb = spu_madd(dk, nb, k0);
		vec_float4 aa = spu_sub(one, ka), ab = spu_sub(one, kb);

		y1 = spu_madd(ka, y1, spu_mul(aa, v));
		y2 = spu_madd(ka, y2, spu_mul(aa, y1));
		ya = y2;
		y1 = spu_madd(kb, y1, spu_mul(ab, xb));
		y2 = spu_madd(kb, y2, spu_mul(ab, y1));
		ya = spu_shuffle(ya, y2, lo_lo);
		o[j] = spu_add(o[j], ya);
		in[j] = ya;	/* for the reverb's send: a store, cheaper than a branch around it */

		na = spu_add(na, two);
		nb = spu_add(nb, two);
	}

	vs->filt_y1[0] = spu_extract(y1, 0);
	vs->filt_y1[1] = spu_extract(y1, 1);
	vs->filt_y2[0] = spu_extract(y2, 0);
	vs->filt_y2[1] = spu_extract(y2, 1);
}

/*
 * The voice's block in t into the reverb's bus, times its send from s0 to s1 over the block, and,
 * with dry, into the mix in o as it is.
 */
__attribute__((optimize("O2")))
static void add_send(vec_float4 *o, vec_float4 *bus, const vec_float4 *t, float s0, float s1,
		     uint32_t dry)
{
	vec_float4 k_step = spu_splats(RAMP_STEP), k = ramp_at(0);
	vec_float4 v0 = spu_splats(s0), dv = spu_splats(s1 - s0);
	uint32_t j;

	for (j = 0; j < MIX_BLOCK_BYTES / 16; j++) {
		vec_float4 x = t[j];

		if (dry)
			o[j] = spu_add(o[j], x);
		bus[j] = spu_madd(x, spu_madd(dv, k, v0), bus[j]);
		k = spu_add(k, k_step);
	}
}

/*
 * Surround: the voice's block in t, frame by frame (L, R), into the 8 channels in o, by its pan,
 * as audiomix_job.h describes it. Each frame takes two vectors of o, and its L and R spread over
 * all four lanes. With ramp 0 the gains stay as they are, and the loop leaves out sliding them.
 */
static const vec_uchar16 lane_pat[4] = {
	{ 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3 },
	{ 4, 5, 6, 7, 4, 5, 6, 7, 4, 5, 6, 7, 4, 5, 6, 7 },
	{ 8, 9, 10, 11, 8, 9, 10, 11, 8, 9, 10, 11, 8, 9, 10, 11 },
	{ 12, 13, 14, 15, 12, 13, 14, 15, 12, 13, 14, 15, 12, 13, 14, 15 },
};

/* one frame, (l, r) in all lanes, into its two vectors f by gains a (of L) and b (of R) */
INLINE void pan_frame(vec_float4 *f, vec_float4 l, vec_float4 r, vec_float4 a0, vec_float4 a1,
		      vec_float4 b0, vec_float4 b1)
{
	f[0] = spu_madd(b0, r, spu_madd(a0, l, f[0]));
	f[1] = spu_madd(b1, r, spu_madd(a1, l, f[1]));
}

/* four frames a pass, whose chains of operations overlap */
INLINE void pan_frames(vec_float4 *o, const vec_float4 *t, const vec_float4 *g, uint32_t ramp)
{
	vec_float4 gl0 = g[0], gl1 = g[1], gr0 = g[2], gr1 = g[3];
	vec_float4 dl0 = spu_sub(g[4], gl0), dl1 = spu_sub(g[5], gl1);
	vec_float4 dr0 = spu_sub(g[6], gr0), dr1 = spu_sub(g[7], gr1);
	vec_float4 inc = spu_splats(4.0f / MIX_BLOCK_SAMPLES), k[4];
	uint32_t j, q;

	for (q = 0; q < 4; q++)
		k[q] = spu_splats((float)(q + 1) * (1.0f / MIX_BLOCK_SAMPLES));

	for (j = 0; j < MIX_BLOCK_BYTES / 16; j += 2) {
		vec_float4 x0 = t[j], x1 = t[j + 1];
		vec_float4 l0 = spu_shuffle(x0, x0, lane_pat[0]), r0 = spu_shuffle(x0, x0, lane_pat[1]);
		vec_float4 l1 = spu_shuffle(x0, x0, lane_pat[2]), r1 = spu_shuffle(x0, x0, lane_pat[3]);
		vec_float4 l2 = spu_shuffle(x1, x1, lane_pat[0]), r2 = spu_shuffle(x1, x1, lane_pat[1]);
		vec_float4 l3 = spu_shuffle(x1, x1, lane_pat[2]), r3 = spu_shuffle(x1, x1, lane_pat[3]);
		vec_float4 *f = &o[4 * j];

		if (ramp) {
			pan_frame(f, l0, r0, spu_madd(dl0, k[0], gl0), spu_madd(dl1, k[0], gl1),
				  spu_madd(dr0, k[0], gr0), spu_madd(dr1, k[0], gr1));
			pan_frame(f + 2, l1, r1, spu_madd(dl0, k[1], gl0), spu_madd(dl1, k[1], gl1),
				  spu_madd(dr0, k[1], gr0), spu_madd(dr1, k[1], gr1));
			pan_frame(f + 4, l2, r2, spu_madd(dl0, k[2], gl0), spu_madd(dl1, k[2], gl1),
				  spu_madd(dr0, k[2], gr0), spu_madd(dr1, k[2], gr1));
			pan_frame(f + 6, l3, r3, spu_madd(dl0, k[3], gl0), spu_madd(dl1, k[3], gl1),
				  spu_madd(dr0, k[3], gr0), spu_madd(dr1, k[3], gr1));
			for (q = 0; q < 4; q++)
				k[q] = spu_add(k[q], inc);
		} else {
			pan_frame(f, l0, r0, gl0, gl1, gr0, gr1);
			pan_frame(f + 2, l1, r1, gl0, gl1, gr0, gr1);
			pan_frame(f + 4, l2, r2, gl0, gl1, gr0, gr1);
			pan_frame(f + 6, l3, r3, gl0, gl1, gr0, gr1);
		}
	}
}

__attribute__((optimize("O2")))
static void pan(vec_float4 *o, const vec_float4 *t, struct mix_pan *p)
{
	const vec_float4 *g = (const vec_float4 *)p;
	vec_uint4 same = spu_and(spu_and(spu_cmpeq(g[0], g[4]), spu_cmpeq(g[1], g[5])),
				 spu_and(spu_cmpeq(g[2], g[6]), spu_cmpeq(g[3], g[7])));

	if (spu_extract(spu_gather(same), 0) == 15)
		pan_frames(o, t, g, 0);
	else
		pan_frames(o, t, g, 1);
}

/*
 * The reverb over the bus, into the mix in o, as audiomix_job.h describes it. win holds each
 * line's window, MIX_REV_WINDOW bytes apart: the 4 samples before the block's, then its 256.
 * Four samples at a time: their 256 new samples of each line go over the front of its window,
 * where they are done with, and from there back into both copies of the line.
 */
__attribute__((optimize("O2")))
static void reverb(vec_float4 *o, const vec_float4 *bus, uint8_t *win, struct mix_reverb *rv,
		   uint32_t tag, uint32_t gflags)
{
	static const vec_uchar16 front_lo = { 0, 1, 2, 3, 4, 5, 6, 7,
					      0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 };
	static const vec_uchar16 front_hi = { 8, 9, 10, 11, 12, 13, 14, 15,
					      0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 };
	uint32_t surround = gflags & MIX_G_SURROUND, back = gflags & MIX_G_BACK;
	static const vec_uchar16 prev_pat = { 12, 13, 14, 15, 16, 17, 18, 19,
					      20, 21, 22, 23, 24, 25, 26, 27 };
	static const vec_uchar16 even = { 0, 1, 2, 3, 8, 9, 10, 11, 16, 17, 18, 19, 24, 25, 26, 27 };
	static const vec_uchar16 odd = { 4, 5, 6, 7, 12, 13, 14, 15, 20, 21, 22, 23, 28, 29, 30, 31 };
	static const vec_uchar16 lo_pairs = { 0, 1, 2, 3, 16, 17, 18, 19, 4, 5, 6, 7, 20, 21, 22, 23 };
	static const vec_uchar16 hi_pairs = { 8, 9, 10, 11, 24, 25, 26, 27,
					      12, 13, 14, 15, 28, 29, 30, 31 };
	vec_float4 *w[MIX_REV_LINES], g[MIX_REV_LINES];
	vec_float4 damp = spu_splats(rv->damp);
	/* the output's level, a quarter of wet, at samples 1 to 4 of 256 on */
	vec_float4 wet0 = spu_splats(rv->wet * 0.25f);
	vec_float4 dwet = spu_splats((rv->wet_tgt - rv->wet) * 0.25f);
	vec_float4 k_step = spu_splats(4.0f / 256);
	vec_float4 k = spu_insert(4.0f / 256, spu_insert(3.0f / 256, spu_insert(2.0f / 256,
				  spu_splats(1.0f / 256), 1), 2), 3);
	uint32_t i, j;

	for (i = 0; i < MIX_REV_LINES; i++) {
		w[i] = (vec_float4 *)(win + i * MIX_REV_WINDOW);
		g[i] = spu_splats(rv->g[i]);
	}

	for (j = 0; j < MIX_BLOCK_SAMPLES / 4; j++) {
		vec_float4 z[MIX_REV_LINES], a[MIX_REV_LINES], b[MIX_REV_LINES];
		vec_float4 l4 = spu_shuffle(bus[2 * j], bus[2 * j + 1], even);
		vec_float4 r4 = spu_shuffle(bus[2 * j], bus[2 * j + 1], odd);
		vec_float4 ol, or_, lvl;

		for (i = 0; i < MIX_REV_LINES; i++) {
			vec_float4 cur = w[i][j + 1], prev = spu_shuffle(w[i][j], cur, prev_pat);

			z[i] = spu_madd(damp, spu_sub(prev, cur), cur);
		}

		/* Hadamard: three rounds of sums and differences */
		for (i = 0; i < MIX_REV_LINES; i += 2) {
			a[i] = spu_add(z[i], z[i + 1]);
			a[i + 1] = spu_sub(z[i], z[i + 1]);
		}
		for (i = 0; i < MIX_REV_LINES; i += 4) {
			b[i] = spu_add(a[i], a[i + 2]);
			b[i + 1] = spu_add(a[i + 1], a[i + 3]);
			b[i + 2] = spu_sub(a[i], a[i + 2]);
			b[i + 3] = spu_sub(a[i + 1], a[i + 3]);
		}
		for (i = 0; i < MIX_REV_LINES / 2; i++) {
			a[i] = spu_add(b[i], b[i + 4]);
			a[i + 4] = spu_sub(b[i], b[i + 4]);
		}

		/* window vector j is done with: the line's new samples go there */
		for (i = 0; i < MIX_REV_LINES; i++)
			w[i][j] = spu_madd(g[i], a[i], (i & 1) ? r4 : l4);

		lvl = spu_madd(dwet, k, wet0);
		k = spu_add(k, k_step);
		if (!surround) {
			ol = spu_mul(spu_add(spu_add(z[0], z[2]), spu_add(z[4], z[6])), lvl);
			or_ = spu_mul(spu_add(spu_add(z[1], z[3]), spu_add(z[5], z[7])), lvl);
			o[2 * j] = spu_add(o[2 * j], spu_shuffle(ol, or_, lo_pairs));
			o[2 * j + 1] = spu_add(o[2 * j + 1], spu_shuffle(ol, or_, hi_pairs));
		} else {
			/*
			 * The front pair takes lines 0 and 2, 1 and 3; in 5.1 the surround pair 4 and 6,
			 * 5 and 7; in 7.1 the surround pair 4, 5 and the back pair 6, 7: each side as
			 * loud as in stereo. Frame by frame: the front into the first vector of each,
			 * the others into the second.
			 */
			vec_float4 fl = spu_mul(spu_add(z[0], z[2]), lvl);
			vec_float4 fr = spu_mul(spu_add(z[1], z[3]), lvl);
			vec_float4 sl, sr, bl, br, f0, f1, s0, s1, b0, b1;
			vec_float4 *q = &o[8 * j];

			if (back) {
				sl = spu_mul(z[4], lvl);
				sr = spu_mul(z[5], lvl);
				bl = spu_mul(z[6], lvl);
				br = spu_mul(z[7], lvl);
			} else {
				sl = spu_mul(spu_add(z[4], z[6]), lvl);
				sr = spu_mul(spu_add(z[5], z[7]), lvl);
				bl = br = spu_splats(0.0f);
			}
			f0 = spu_shuffle(fl, fr, lo_pairs);	/* L, R of frames 0 and 1 */
			f1 = spu_shuffle(fl, fr, hi_pairs);	/* of frames 2 and 3 */
			s0 = spu_shuffle(sl, sr, lo_pairs);
			s1 = spu_shuffle(sl, sr, hi_pairs);
			b0 = spu_shuffle(bl, br, lo_pairs);
			b1 = spu_shuffle(bl, br, hi_pairs);
			q[0] = spu_add(q[0], spu_shuffle(f0, f0, front_lo));
			q[1] = spu_add(q[1], spu_shuffle(s0, b0, lo_lo));
			q[2] = spu_add(q[2], spu_shuffle(f0, f0, front_hi));
			q[3] = spu_add(q[3], spu_shuffle(s0, b0, hi_hi));
			q[4] = spu_add(q[4], spu_shuffle(f1, f1, front_lo));
			q[5] = spu_add(q[5], spu_shuffle(s1, b1, lo_lo));
			q[6] = spu_add(q[6], spu_shuffle(f1, f1, front_hi));
			q[7] = spu_add(q[7], spu_shuffle(s1, b1, hi_hi));
		}
	}

	for (i = 0; i < MIX_REV_LINES; i++) {
		uint32_t ea = rv->ea + i * MIX_REV_LINE_BYTES + rv->pos * 4;

		mfc_put(w[i], ea, MIX_BLOCK_SAMPLES * 4, tag, 0, 0);
		mfc_put(w[i], ea + MIX_REV_RING * 4, MIX_BLOCK_SAMPLES * 4, tag, 0, 0);
	}
	rv->pos = (rv->pos + MIX_BLOCK_SAMPLES) & (MIX_REV_RING - 1);
	rv->wet = rv->wet_tgt;
}

INLINE vec_float4 pair_of(float l, float r)
{
	return spu_insert(r, spu_insert(r, spu_splats(l), 1), 3);
}

static void mix_voice(struct mix_voice_state *vs, const struct mix_seg *seg, const uint8_t *in,
		      vec_float4 *f, vec_float4 *t, vec_float4 *out, vec_float4 *bus, uint32_t cubic,
		      const struct mix_groups *groups, struct mix_pan *pn)
{
	uint32_t n0 = seg[0].frames, n1 = seg[1].frames, avail = n0;
	uint32_t fade = vs->flags & (MIX_VS_STOPPING | MIX_VS_PAUSING);
	float tgt_l = fade ? 0.0f : vs->tgt_l, tgt_r = fade ? 0.0f : vs->tgt_r;
	/* its group's volume, from that of the group it was in to that of the one it is in */
	float g0 = groups->vol[vs->group_from & (MIX_GROUPS - 1)];
	float g1 = groups->tgt[vs->group & (MIX_GROUPS - 1)];
	uint32_t d, end, m;

	if (vs->delay >= MIX_BLOCK_SAMPLES) {
		vs->delay -= MIX_BLOCK_SAMPLES;
		goto done;
	}
	d = vs->delay;
	vs->delay = 0;

	end = vs->frac + vs->step * (MIX_BLOCK_SAMPLES - d);

	if (n0) {
		float *pad;
		vec_float4 vol = pair_of(vs->vol_l * g0, vs->vol_r * g0);
		vec_float4 dvol = spu_sub(pair_of(tgt_l * g1, tgt_r * g1), vol);
		uint32_t k = end >> MIX_FRAC_BITS;

		/*
		 * The frame before the voice's first, frame -1, the upper half of f[-1]; for PS-ADPCM
		 * the decoder's samples before that as frame -2, its lower half: in mono hist2 as both.
		 */
		f[-1] = spu_insert(vs->prev_r, spu_insert(vs->prev_l, spu_insert(
				   (float)((vs->format & MIX_FMT_STEREO) ? vs->hist2_r : vs->hist2) *
				   (1.0f / 32768.0f),
				   spu_splats((float)vs->hist2 * (1.0f / 32768.0f)), 1), 2), 3);

		if (vs->format & MIX_FMT_ADPCM) {
			int32_t h1 = vs->hist1, h2 = vs->hist2, h1r = vs->hist1_r, h2r = vs->hist2_r;
			uint32_t need = mix_need(vs, MIX_BLOCK_SAMPLES - d), m;
			uint32_t stereo = vs->format & MIX_FMT_STEREO, unit = MIX_ADPCM_UNIT(vs->format);

			/*
			 * Decoded into t, the scratch of the next buffer's frames, L into its first half
			 * and R into its second, then as pairs into f.
			 */
			vec_int4 *dl = (vec_int4 *)t, *dr = stereo ? dl + MIX_FRAMES_MAX / 4 : dl;

			decode(dl, 0, in + seg[0].off, unit, vs->sub, n0, &h1, &h2);
			if (stereo)
				decode(dr, 0, in + seg[0].off + MIX_ADPCM_BLOCK_BYTES, unit, vs->sub, n0,
				       &h1r, &h2r);
			while (n1) {
				m = need - avail < n1 ? need - avail : n1;
				decode(dl, avail, in + seg[1].off, unit, 0, m, &h1, &h2);
				if (stereo)
					decode(dr, avail, in + seg[1].off + MIX_ADPCM_BLOCK_BYTES, unit, 0, m,
					       &h1r, &h2r);
				avail += m;
				if (!(vs->flags & MIX_VS_LOOP) || avail >= need)
					break;
			}
			int_pairs(f, dl, dr, avail);
		} else {
			convert(f, in + seg[0].off, n0, vs->format);
		}
		if (n1 && !(vs->format & MIX_FMT_ADPCM)) {
			uint32_t need = mix_need(vs, MIX_BLOCK_SAMPLES - d), m;

			/* a loop shorter than the block needs goes on after itself again */
			convert(t, in + seg[1].off, n1, vs->format);
			do {
				m = need - avail < n1 ? need - avail : n1;
				join(f, avail, t, m);
				avail += m;
			} while ((vs->flags & MIX_VS_LOOP) && avail < need);
		}
		pad = (float *)f + 2 * avail;
		pad[0] = pad[1] = pad[2] = pad[3] = pad[4] = pad[5] = pad[6] = pad[7] = 0.0f;

		/*
		 * A filtered voice, one with a send to the reverb, or any in surround, on its own first,
		 * in t, which its frames are done with. In surround the low-pass leaves it there, and
		 * its pan takes it into the mix.
		 */
		uint32_t filtered = vs->filt_k != 0.0f || vs->filt_tgt != 0.0f;
		uint32_t sends = bus && (vs->send != 0.0f || vs->send_tgt != 0.0f);

		if (filtered || sends || pn) {
			vec_float4 zero = spu_splats(0.0f);

			for (m = 0; m < MIX_BLOCK_BYTES / 16; m += 4)
				t[m] = t[m + 1] = t[m + 2] = t[m + 3] = zero;
			resample(t, f, avail, d, vs->frac, vs->step, vol, dvol, cubic);
			if (filtered)
				lowpass(pn ? t : out, t, vs);
			/* a fade is in t already */
			if (sends)
				add_send(out, bus, t, vs->send, vs->send_tgt, !filtered && !pn);
			if (pn)
				pan(out, t, pn);
		} else {
			resample(out, f, avail, d, vs->frac, vs->step, vol, dvol, cubic);
		}

		/* the frame before where the voice goes on, if it does */
		if (k <= avail) {
			int32_t j = (int32_t)k - 1;
			vec_float4 last = f[j >> 1];

			vs->prev_l = spu_extract(last, (j & 1) * 2);
			vs->prev_r = spu_extract(last, (j & 1) * 2 + 1);
			/* the decoder's last two samples there: frames k - 1 and k - 2, as decoded */
			if (vs->format & MIX_FMT_ADPCM) {
				vec_float4 before = f[(j - 1) >> 1];

				vs->hist1 = (int32_t)(vs->prev_l * 32768.0f);
				vs->hist2 = (int32_t)(spu_extract(before, ((j - 1) & 1) * 2) * 32768.0f);
				vs->hist1_r = (int32_t)(vs->prev_r * 32768.0f);
				vs->hist2_r = (int32_t)(spu_extract(before, ((j - 1) & 1) * 2 + 1) * 32768.0f);
			}
		}
	}

	/*
	 * Where the voice stands after the block. Where it ran out of frames in it, the host loaded
	 * all it had: this is past them, and ends it.
	 */
	vs->frac = end & MIX_FRAC_MASK;
	advance(vs, end >> MIX_FRAC_BITS);

done:
	/* the next block starts where this one's volume got to; a fade ends the voice or pauses it */
	vs->vol_l = tgt_l;
	vs->vol_r = tgt_r;
	vs->group_from = vs->group;
	vs->filt_k = vs->filt_tgt;
	vs->send = vs->send_tgt;
	if (vs->flags & MIX_VS_STOPPING)
		vs->flags = (vs->flags & ~(MIX_VS_ON | MIX_VS_STOPPING)) | MIX_VS_ENDED;
	if (vs->flags & MIX_VS_PAUSING)
		vs->flags = (vs->flags & ~MIX_VS_PAUSING) | MIX_VS_PAUSED;
}

/* one vector of the mix through the master volume, the limiter's gain, and its curve above knee */
INLINE vec_float4 finish_vec(vec_float4 x, vec_float4 k, vec_float4 atk, vec_float4 m0v,
			     vec_float4 dm, vec_float4 g0v, vec_float4 dg, vec_float4 knee)
{
	vec_uint4 abs_mask = spu_splats(0x7fffffffu), sign_mask = spu_splats(0x80000000u);
	vec_float4 one = spu_splats(1.0f), minus_one = spu_splats(-1.0f);
	vec_float4 room = spu_splats(1.0f - MIX_LIMIT_KNEE);
	vec_float4 per_room = spu_splats(1.0f / (1.0f - MIX_LIMIT_KNEE));
	vec_float4 kg = spu_mul(k, atk), s, a, over, den, r, bent;
	vec_uint4 above;

	kg = spu_sel(kg, one, spu_cmpgt(kg, one));
	s = spu_mul(x, spu_mul(spu_madd(dm, k, m0v), spu_madd(dg, kg, g0v)));

	a = (vec_float4)spu_and((vec_uint4)s, abs_mask);
	above = spu_cmpgt(a, knee);
	over = spu_mul(spu_sub(spu_sel(knee, a, above), knee), per_room);
	den = spu_add(over, one);
	r = spu_re(den);
	r = spu_madd(spu_nmsub(den, r, one), r, r);	/* one Newton step: 1 / den */
	bent = spu_madd(spu_mul(over, r), room, knee);
	a = spu_sel(a, bent, above);
	s = (vec_float4)spu_or((vec_uint4)a, spu_and((vec_uint4)s, sign_mask));

	s = spu_sel(s, one, spu_cmpgt(s, one));
	return spu_sel(s, minus_one, spu_cmpgt(minus_one, s));
}

/*
 * Master volume and limit: every sample times the master volume, which slides over the block
 * from g->master to g->master_tgt. With MIX_G_LIMIT, times the limiter's gain as well, then bent
 * below 1 past MIX_LIMIT_KNEE: k / (1 + k) of what is left to 1, for k the part of the knee's
 * room above the knee. That is as steep as the samples below the knee where it starts, and never
 * gets to 1. Then clamped to -1..1, which is all there is to it without the limiter: its gain
 * slides back to 1 over the block where the limiter was turned off, and its knee is out of reach.
 * Four vectors at a time, whose long chains of operations overlap: at -O2.
 */
__attribute__((optimize("O2")))
static void finish(vec_float4 *out, struct mix_global *g)
{
	uint32_t n = MIX_OUT_BYTES(g->flags) / 16, surround = g->flags & MIX_G_SURROUND;
	vec_uint4 abs_mask = spu_splats(0x7fffffffu);
	float m0 = g->master, m1 = g->master_tgt, g0 = g->gain, g1 = 1.0f;
	uint32_t limit = g->flags & MIX_G_LIMIT, m;
	vec_float4 m0v, dm, g0v, dg, knee, atk, ka, kb, kc, kd, inc;

	if (limit) {
		vec_float4 p0 = spu_splats(0.0f), p1 = p0, p2 = p0, p3 = p0;
		float p, mx = m0 > m1 ? m0 : m1;

		for (m = 0; m < n; m += 4) {
			vec_float4 a0 = (vec_float4)spu_and((vec_uint4)out[m], abs_mask);
			vec_float4 a1 = (vec_float4)spu_and((vec_uint4)out[m + 1], abs_mask);
			vec_float4 a2 = (vec_float4)spu_and((vec_uint4)out[m + 2], abs_mask);
			vec_float4 a3 = (vec_float4)spu_and((vec_uint4)out[m + 3], abs_mask);

			p0 = spu_sel(p0, a0, spu_cmpgt(a0, p0));
			p1 = spu_sel(p1, a1, spu_cmpgt(a1, p1));
			p2 = spu_sel(p2, a2, spu_cmpgt(a2, p2));
			p3 = spu_sel(p3, a3, spu_cmpgt(a3, p3));
		}
		p0 = spu_sel(p0, p1, spu_cmpgt(p1, p0));
		p2 = spu_sel(p2, p3, spu_cmpgt(p3, p2));
		p0 = spu_sel(p0, p2, spu_cmpgt(p2, p0));
		p = spu_extract(p0, 0);
		for (m = 1; m < 4; m++)
			if (spu_extract(p0, m) > p)
				p = spu_extract(p0, m);
		p *= mx;

		/* back up towards 1, but no higher than keeps the peak at the ceiling */
		g1 = g0 + (1.0f - g0) * MIX_LIMIT_RELEASE;
		if (p * g1 > MIX_LIMIT_CEIL)
			g1 = MIX_LIMIT_CEIL / p;
	}
	g->master = m1;
	g->gain = g1;

	m0v = spu_splats(m0);
	dm = spu_splats(m1 - m0);
	g0v = spu_splats(g0);
	dg = spu_splats(g1 - g0);
	/* the gain goes down within the first quarter of the block */
	atk = spu_splats(g1 < g0 ? 4.0f : 1.0f);
	knee = spu_splats(limit ? MIX_LIMIT_KNEE : 3.0e38f);

	if (surround) {
		/* a frame is two vectors, at the same step of the slides */
		ka = kb = spu_splats(1.0f / MIX_BLOCK_SAMPLES);
		kc = kd = spu_splats(2.0f / MIX_BLOCK_SAMPLES);
		inc = spu_splats(2.0f / MIX_BLOCK_SAMPLES);
	} else {
		ka = ramp_at(0);
		kb = ramp_at(1);
		kc = ramp_at(2);
		kd = ramp_at(3);
		inc = spu_splats(4 * RAMP_STEP);
	}

	for (m = 0; m < n; m += 4) {
		vec_float4 s0 = finish_vec(out[m], ka, atk, m0v, dm, g0v, dg, knee);
		vec_float4 s1 = finish_vec(out[m + 1], kb, atk, m0v, dm, g0v, dg, knee);
		vec_float4 s2 = finish_vec(out[m + 2], kc, atk, m0v, dm, g0v, dg, knee);
		vec_float4 s3 = finish_vec(out[m + 3], kd, atk, m0v, dm, g0v, dg, knee);

		out[m] = s0;
		out[m + 1] = s1;
		out[m + 2] = s2;
		out[m + 3] = s3;
		ka = spu_add(ka, inc);
		kb = spu_add(kb, inc);
		kc = spu_add(kc, inc);
		kd = spu_add(kd, inc);
	}
}

void mars_job_main(const struct mars_job_env *env, const struct mars_job *job)
{
	const struct mix_params *params = MARS_JOB_USER_DATA(job);
	struct mix_state *state = env->in;
	vec_float4 *out = env->out;
	vec_float4 *f = (vec_float4 *)env->scratch + 1;	/* f[-1] for the frame before */
	vec_float4 *t = f + MIX_FRAMES_MAX / 2;
	vec_float4 *bus = state->reverb.ea ? t + MIX_FRAMES_MAX / 2 : 0;
	uint32_t start = spu_read_decrementer(), v, m;
	uint32_t gflags = state->global.flags, surround = gflags & MIX_G_SURROUND;
	uint32_t state_bytes = MIX_STATE_BYTES_OF(gflags);

	for (m = 0; m < MIX_OUT_BYTES(gflags) / 16; m++)
		out[m] = spu_splats(0.0f);
	if (bus)
		for (m = 0; m < MIX_BLOCK_BYTES / 16; m++)
			bus[m] = spu_splats(0.0f);

	for (v = 0; v < MIX_VOICES; v++) {
		struct mix_voice_state *vs = &state->voice[v];

		vs->flags &= ~(MIX_VS_SWAPPED | MIX_VS_ENDED);
		if ((vs->flags & (MIX_VS_ON | MIX_VS_PAUSED)) != MIX_VS_ON)
			continue;

		mix_voice(vs, params->seg[v], env->in, f, t, out, bus, !(gflags & MIX_G_LINEAR),
			  &state->groups, surround ? &state->pan[v] : 0);
	}

	/* the reverb's windows follow the state */
	if (bus)
		reverb(out, bus, (uint8_t *)env->in + state_bytes, &state->reverb, env->dma_tag,
		       gflags);

	/* the next block starts where the pans got to */
	if (surround)
		for (v = 0; v < MIX_VOICES; v++) {
			vec_float4 *g = (vec_float4 *)&state->pan[v];

			g[0] = g[4];
			g[1] = g[5];
			g[2] = g[6];
			g[3] = g[7];
		}

	/* the next block starts where the groups' volumes got to */
	for (m = 0; m < MIX_GROUPS; m++)
		state->groups.vol[m] = state->groups.tgt[m];

	finish(out, &state->global);

	/* the decrementer counts down */
	state->global.ticks = start - spu_read_decrementer();

	mfc_put(out, params->mix_ea, MIX_OUT_BYTES(gflags), env->dma_tag, 0, 0);
	mfc_put(state, params->state_ea, state_bytes, env->dma_tag, 0, 0);
}
