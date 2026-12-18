/*
 * The mix job: one block of the audio port from the voices of audiomix.
 *
 * Its input buffer holds the voice state first, then the sample segments the host loaded for
 * the block (see audiomix_job.h). For each playing voice it
 *
 *   1. converts the voice's frames to float pairs (L, R) in its scratch, 16 bytes of samples at a
 *      time with one shuffle per output vector; a mono frame becomes a pair of equal values;
 *   2. joins the frames of the voice's next buffer to them, moved by one frame where the first
 *      segment had an odd number of frames;
 *   3. resamples them by linear interpolation into its output, two output frames per vector:
 *      the place of every output frame follows from the block's start, so no frame waits for the
 *      one before; at 48 kHz from a whole frame it adds the frames as they are.
 *
 * Then it clamps the mix to -1..1, and puts it into the audio port's ring and the advanced voice
 * state back to main memory, both on env->dma_tag: the module waits for them, the job need not.
 */

#include <stdint.h>
#include <spu_intrinsics.h>
#include <spu_mfcio.h>

#include <mars/job.h>

#include "audiomix_job.h"

#define Z	0x80	/* a shuffle control byte that makes 0x00 */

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

/* frames of format fmt from src on, as float pairs into dst: writes up to 15 frames more */
static void convert(vec_float4 *dst, const uint8_t *src, uint32_t frames, uint32_t fmt)
{
	const vec_uchar16 *q = (const vec_uchar16 *)((uintptr_t)src & ~(uintptr_t)15);
	vec_ushort8 off = spu_splats((unsigned short)(((uintptr_t)src & 15) * 0x101));
	uint32_t n = conv_vecs[fmt], c, j;
	vec_uchar16 pat[8];

	/* the window's offset, added to every byte: none carries, as none passes 0x8f */
	for (j = 0; j < n; j++)
		pat[j] = (vec_uchar16)spu_add((vec_ushort8)conv_pat[fmt][j], off);

	for (c = (frames * MIX_FRAME_BYTES(fmt) + 15) / 16; c; c--, q++) {
		vec_uchar16 q0 = q[0], q1 = q[1];

		for (j = 0; j < n; j++)
			*dst++ = spu_convtf((vec_int4)spu_shuffle(q0, q1, pat[j]), 31);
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
static inline void mix_pair(vec_float4 *o, const vec_float4 *f, uint32_t pa, uint32_t pb,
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
 * The frames of a voice in f, avail of them and zeros after, into out from output frame d on,
 * where the voice's resampler stands at frac.
 */
static void resample(vec_float4 *out, const vec_float4 *f, uint32_t avail, uint32_t d,
		     uint32_t frac, uint32_t step, vec_float4 vol)
{
	uint32_t i = d, p = frac;

	if (step == MIX_FRAC_ONE && frac == 0 && !(d & 1)) {
		/* frame for frame: frame d of the output is frame 0 of f, both at a pair's start */
		uint32_t m, frames = MIX_BLOCK_SAMPLES - d;
		const vec_float4 *src = f - (d >> 1);

		if (frames > avail)
			frames = avail;
		for (m = d >> 1; m < (d + frames + 1) >> 1; m++)
			out[m] = spu_madd(src[m], vol, out[m]);
		return;
	}

	if (i & 1) {
		/* the output starts in the middle of a pair: its first frame alone */
		vec_float4 upper = spu_sel(spu_splats(0.0f), vol, (vec_uint4)upper_mask);

		mix_pair(&out[i >> 1], f, p, p, upper);
		i++;
		p += step;
	}

	/* a frame past what was loaded adds zeros: f holds 4 of them after avail */
	for (; i < MIX_BLOCK_SAMPLES && (p >> MIX_FRAC_BITS) < avail; i += 2, p += 2 * step)
		mix_pair(&out[i >> 1], f, p, p + step, vol);
}

/* moves the voice on by k frames, to its next buffer if it passes the end of this one */
static void advance(struct mix_voice_state *vs, uint32_t k)
{
	uint32_t fs = MIX_FRAME_BYTES(vs->format);
	uint32_t left = (vs->end - vs->pos) / fs;

	if (k < left) {
		vs->pos += k * fs;
		return;
	}

	if (vs->next_start) {
		vs->pos = vs->next_start + (k - left) * fs;
		vs->end = vs->next_end;
		vs->next_start = vs->next_end = 0;
		vs->flags |= MIX_VS_SWAPPED;
		if (vs->pos < vs->end)
			return;
	}

	vs->flags = (vs->flags & ~MIX_VS_ON) | MIX_VS_ENDED;
}

static void mix_voice(struct mix_voice_state *vs, const struct mix_seg *seg,
		      const uint8_t *in, vec_float4 *f, vec_float4 *t, vec_float4 *out)
{
	uint32_t n0 = seg[0].frames, n1 = seg[1].frames, avail = n0 + n1;
	uint32_t d, end;

	if (vs->delay >= MIX_BLOCK_SAMPLES) {
		vs->delay -= MIX_BLOCK_SAMPLES;
		return;
	}
	d = vs->delay;
	vs->delay = 0;

	if (avail) {
		float *pad;
		vec_float4 vol = spu_splats(vs->vol_l);

		vol = spu_insert(vs->vol_r, vol, 1);
		vol = spu_insert(vs->vol_r, vol, 3);

		convert(f, in + seg[0].off, n0, vs->format);
		if (n1) {
			convert(t, in + seg[1].off, n1, vs->format);
			join(f, n0, t, n1);
		}
		pad = (float *)f + 2 * avail;
		pad[0] = pad[1] = pad[2] = pad[3] = pad[4] = pad[5] = pad[6] = pad[7] = 0.0f;

		resample(out, f, avail, d, vs->frac, vs->step, vol);
	}

	/*
	 * Where the voice stands after the block. Where it ran out of frames in it, the host loaded
	 * all it had: this is past them, and ends it.
	 */
	end = vs->frac + vs->step * (MIX_BLOCK_SAMPLES - d);
	vs->frac = end & MIX_FRAC_MASK;
	advance(vs, end >> MIX_FRAC_BITS);
}

void mars_job_main(const struct mars_job_env *env, const struct mars_job *job)
{
	const struct mix_params *params = MARS_JOB_USER_DATA(job);
	struct mix_voice_state *state = env->in;
	vec_float4 *out = env->out;
	vec_float4 *f = env->scratch;
	vec_float4 *t = f + MIX_FRAMES_MAX / 2;
	vec_float4 one = spu_splats(1.0f), minus_one = spu_splats(-1.0f);
	uint32_t v, m;

	for (m = 0; m < MIX_BLOCK_BYTES / 16; m++)
		out[m] = spu_splats(0.0f);

	for (v = 0; v < MIX_VOICES; v++) {
		struct mix_voice_state *vs = &state[v];

		vs->flags &= ~(MIX_VS_SWAPPED | MIX_VS_ENDED);
		if ((vs->flags & (MIX_VS_ON | MIX_VS_PAUSED)) != MIX_VS_ON)
			continue;

		mix_voice(vs, params->seg[v], env->in, f, t, out);
	}

	for (m = 0; m < MIX_BLOCK_BYTES / 16; m++) {
		vec_float4 s = out[m];

		s = spu_sel(s, one, spu_cmpgt(s, one));
		s = spu_sel(s, minus_one, spu_cmpgt(minus_one, s));
		out[m] = s;
	}

	mfc_put(out, params->mix_ea, MIX_BLOCK_BYTES, env->dma_tag, 0, 0);
	mfc_put(state, params->state_ea, MIX_STATE_BYTES, env->dma_tag, 0, 0);
}
