/*
 * The mix job: one block of the audio port from the voices of audiomix.
 *
 * Its input buffer holds the state first, then the sample segments the host loaded for the
 * block (see audiomix_job.h). For each playing voice it
 *
 *   1. converts the voice's frames to float pairs (L, R) in its scratch, 16 bytes of samples at a
 *      time with one shuffle per output vector; a mono frame becomes a pair of equal values;
 *   2. joins the frames of the voice's next buffer to them, moved by one frame where the first
 *      segment had an odd number of frames, or the frames of its loop, as often as the block
 *      needs them;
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
	uint32_t fs = MIX_FRAME_BYTES(vs->format);
	uint32_t left = (mix_pass_end(vs) - vs->pos) / fs;

	if (k < left) {
		vs->pos += k * fs;
		return;
	}

	if (vs->flags & MIX_VS_LOOP) {
		uint32_t len = (vs->loop_end - vs->loop_start) / fs;

		vs->pos = vs->loop_start + ((k - left) % len) * fs;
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

/* (l, r, l, r) */
INLINE vec_float4 pair_of(float l, float r)
{
	return spu_insert(r, spu_insert(r, spu_splats(l), 1), 3);
}

static void mix_voice(struct mix_voice_state *vs, const struct mix_seg *seg, const uint8_t *in,
		      vec_float4 *f, vec_float4 *t, vec_float4 *out, uint32_t cubic)
{
	uint32_t n0 = seg[0].frames, n1 = seg[1].frames, avail = n0;
	uint32_t fade = vs->flags & (MIX_VS_STOPPING | MIX_VS_PAUSING);
	float tgt_l = fade ? 0.0f : vs->tgt_l, tgt_r = fade ? 0.0f : vs->tgt_r;
	uint32_t d, end;

	if (vs->delay >= MIX_BLOCK_SAMPLES) {
		vs->delay -= MIX_BLOCK_SAMPLES;
		goto done;
	}
	d = vs->delay;
	vs->delay = 0;

	end = vs->frac + vs->step * (MIX_BLOCK_SAMPLES - d);

	if (n0) {
		float *pad, *last;
		vec_float4 vol = pair_of(vs->vol_l, vs->vol_r);
		vec_float4 dvol = spu_sub(pair_of(tgt_l, tgt_r), vol);
		uint32_t k = end >> MIX_FRAC_BITS;

		/* the frame before the voice's first: frame -1, the upper half of f[-1] */
		((float *)f)[-2] = vs->prev_l;
		((float *)f)[-1] = vs->prev_r;

		convert(f, in + seg[0].off, n0, vs->format);
		if (n1) {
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

		resample(out, f, avail, d, vs->frac, vs->step, vol, dvol, cubic);

		/* the frame before where the voice goes on, if it does */
		if (k <= avail) {
			last = (float *)f + 2 * ((int32_t)k - 1);
			vs->prev_l = last[0];
			vs->prev_r = last[1];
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
	if (vs->flags & MIX_VS_STOPPING)
		vs->flags = (vs->flags & ~(MIX_VS_ON | MIX_VS_STOPPING)) | MIX_VS_ENDED;
	if (vs->flags & MIX_VS_PAUSING)
		vs->flags = (vs->flags & ~MIX_VS_PAUSING) | MIX_VS_PAUSED;
}

/*
 * Master volume and limit: every sample times the master volume, which slides over the block
 * from g->master to g->master_tgt. With MIX_G_LIMIT, times the limiter's gain as well, then bent
 * below 1 past MIX_LIMIT_KNEE: k / (1 + k) of what is left to 1, for k the part of the knee's
 * room above the knee. That is as steep as the samples below the knee where it starts, and never
 * gets to 1. Then clamped to -1..1, which is all there is to it without the limiter: its gain
 * slides back to 1 over the block where the limiter was turned off.
 */
static void finish(vec_float4 *out, struct mix_global *g)
{
	vec_uint4 abs_mask = spu_splats(0x7fffffffu), sign_mask = spu_splats(0x80000000u);
	vec_float4 one = spu_splats(1.0f), minus_one = spu_splats(-1.0f);
	vec_float4 knee = spu_splats(MIX_LIMIT_KNEE);
	vec_float4 room = spu_splats(1.0f - MIX_LIMIT_KNEE);
	vec_float4 per_room = spu_splats(1.0f / (1.0f - MIX_LIMIT_KNEE));
	vec_float4 k_step = spu_splats(RAMP_STEP), k = ramp_at(0);
	float m0 = g->master, m1 = g->master_tgt, g0 = g->gain, g1 = 1.0f;
	uint32_t limit = g->flags & MIX_G_LIMIT, attack = 0, m;
	vec_float4 m0v, dm, g0v, dg;

	if (limit) {
		vec_float4 peak = spu_splats(0.0f);
		float p, mx = m0 > m1 ? m0 : m1;

		for (m = 0; m < MIX_BLOCK_BYTES / 16; m++) {
			vec_float4 a = (vec_float4)spu_and((vec_uint4)out[m], abs_mask);

			peak = spu_sel(peak, a, spu_cmpgt(a, peak));
		}
		p = spu_extract(peak, 0);
		for (m = 1; m < 4; m++)
			if (spu_extract(peak, m) > p)
				p = spu_extract(peak, m);
		p *= mx;

		/* back up towards 1, but no higher than keeps the peak at the ceiling */
		g1 = g0 + (1.0f - g0) * MIX_LIMIT_RELEASE;
		if (p * g1 > MIX_LIMIT_CEIL)
			g1 = MIX_LIMIT_CEIL / p;
		attack = g1 < g0;
	}
	g->master = m1;
	g->gain = g1;

	m0v = spu_splats(m0);
	dm = spu_splats(m1 - m0);
	g0v = spu_splats(g0);
	dg = spu_splats(g1 - g0);

	for (m = 0; m < MIX_BLOCK_BYTES / 16; m++, k = spu_add(k, k_step)) {
		vec_float4 kg = k, s;

		if (attack) {
			/* the gain goes down within the first quarter of the block */
			kg = spu_mul(k, spu_splats(4.0f));
			kg = spu_sel(kg, one, spu_cmpgt(kg, one));
		}
		s = spu_mul(out[m], spu_mul(spu_madd(dm, k, m0v), spu_madd(dg, kg, g0v)));

		if (limit) {
			vec_float4 a = (vec_float4)spu_and((vec_uint4)s, abs_mask);
			vec_float4 over = spu_mul(spu_sub(spu_sel(knee, a, spu_cmpgt(a, knee)), knee),
						  per_room);
			vec_float4 den = spu_add(over, one);
			vec_float4 r = spu_re(den);
			vec_float4 bent;

			r = spu_madd(spu_nmsub(den, r, one), r, r);	/* one Newton step: 1 / den */
			bent = spu_madd(spu_mul(over, r), room, knee);
			a = spu_sel(a, bent, spu_cmpgt(a, knee));
			s = (vec_float4)spu_or((vec_uint4)a, spu_and((vec_uint4)s, sign_mask));
		}

		s = spu_sel(s, one, spu_cmpgt(s, one));
		s = spu_sel(s, minus_one, spu_cmpgt(minus_one, s));
		out[m] = s;
	}
}

void mars_job_main(const struct mars_job_env *env, const struct mars_job *job)
{
	const struct mix_params *params = MARS_JOB_USER_DATA(job);
	struct mix_state *state = env->in;
	vec_float4 *out = env->out;
	vec_float4 *f = (vec_float4 *)env->scratch + 1;	/* f[-1] for the frame before */
	vec_float4 *t = f + MIX_FRAMES_MAX / 2;
	uint32_t start = spu_read_decrementer(), v, m;

	for (m = 0; m < MIX_BLOCK_BYTES / 16; m++)
		out[m] = spu_splats(0.0f);

	for (v = 0; v < MIX_VOICES; v++) {
		struct mix_voice_state *vs = &state->voice[v];

		vs->flags &= ~(MIX_VS_SWAPPED | MIX_VS_ENDED);
		if ((vs->flags & (MIX_VS_ON | MIX_VS_PAUSED)) != MIX_VS_ON)
			continue;

		mix_voice(vs, params->seg[v], env->in, f, t, out,
			  !(state->global.flags & MIX_G_LINEAR));
	}

	finish(out, &state->global);

	/* the decrementer counts down */
	state->global.ticks = start - spu_read_decrementer();

	mfc_put(out, params->mix_ea, MIX_BLOCK_BYTES, env->dma_tag, 0, 0);
	mfc_put(state, params->state_ea, MIX_STATE_BYTES, env->dma_tag, 0, 0);
}
