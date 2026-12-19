#ifndef __AUDIOMIX_JOB_H__
#define __AUDIOMIX_JOB_H__

/*
 * What the PPU side of audiomix and the mix job share: the voice state in main memory and the
 * mix job's descriptor.
 *
 * One mix job makes one block of the audio port: MIX_BLOCK_SAMPLES frames of float samples, stereo
 * or, with MIX_G_SURROUND, of 8 channels. Its
 * inputs are the voice state, then for each playing voice the sample frames the block needs, in
 * up to two segments: the tail of the voice's current buffer and the head of its next one, or of
 * its loop, which the job repeats for as long as the block needs. The host works out which frames
 * those are, so the job does no DMA of its own. Its output is the mixed block, put straight into
 * the audio port's ring, and the voice state, advanced by one block and put back where it came
 * from.
 *
 * The host touches the voice state only while no mix job runs: it waits for one job before it
 * makes the next.
 */

#include <stdint.h>

#include <mars/job_types.h>

#define MIX_VOICES				16
#define MIX_RATE				48000
#define MIX_BLOCK_SAMPLES		256		/* frames of one audio port block */
#define MIX_BLOCK_BYTES			(MIX_BLOCK_SAMPLES * 2 * sizeof(float))

/* resampling: positions and steps in 16.16 fixed point of source frames */
#define MIX_FRAC_BITS			16
#define MIX_FRAC_ONE			(1u << MIX_FRAC_BITS)
#define MIX_FRAC_MASK			(MIX_FRAC_ONE - 1)

/* mix_voice_state.flags */
#define MIX_VS_ON				0x0001	/* the voice plays */
#define MIX_VS_PAUSED			0x0002	/* the voice keeps its place and outputs nothing */
#define MIX_VS_DOUBLEBUFFER		0x0004	/* the voice asks for buffers through its callback */
#define MIX_VS_SWAPPED			0x0008	/* set by the job: the voice went on to its next buffer */
#define MIX_VS_ENDED			0x0010	/* set by the job: the voice ran out of samples */
#define MIX_VS_LOOP				0x0020	/* past loop_end the voice goes on from loop_start */
#define MIX_VS_STOPPING			0x0040	/* the voice fades out in the block, then stops */
#define MIX_VS_PAUSING			0x0080	/* the voice fades out in the block, then pauses */

/* mix_voice_state.format: as AUDIOMIX_FMT_* in audiomix.h */
#define MIX_FMT_STEREO			0x1
#define MIX_FMT_16BIT			0x2
#define MIX_FMT_ADPCM			0x4		/* PS-ADPCM, not 16-bit; with MIX_FMT_STEREO, stereo */

/* bytes of one frame of a PCM format */
#define MIX_FRAME_BYTES(fmt)	((((fmt) & MIX_FMT_16BIT) ? 2 : 1) * (((fmt) & MIX_FMT_STEREO) ? 2 : 1))

/*
 * PS-ADPCM, as in VAG files: blocks of 16 bytes, each of 28 frames. Byte 0 holds the block's
 * filter in its upper and its shift in its lower 4 bits, byte 1 flags this mixer does not read,
 * then two 4-bit samples a byte, the lower first. Each sample depends on the two before it, so a
 * voice decodes its frames in order, the decoder's last two samples kept in its state.
 */
#define MIX_ADPCM_BLOCK_BYTES	16
#define MIX_ADPCM_BLOCK_FRAMES	28
/* the bytes of 28 frames: a block, or in stereo a block of L, then one of R */
#define MIX_ADPCM_UNIT(fmt)		(MIX_ADPCM_BLOCK_BYTES << ((fmt) & MIX_FMT_STEREO))

/*
 * One voice, 128 bytes: addresses are effective addresses of the sample data. A looping voice has
 * no next buffer, and its pos stays before loop_end. The frame before pos is kept here as the
 * job converted it, as the cubic resampler needs it and its buffer may be gone. A PS-ADPCM voice
 * is at frame sub of the block at pos.
 */
struct mix_voice_state {
	uint16_t flags;			/* MIX_VS_* */
	uint16_t format;		/* MIX_FMT_* */
	uint32_t pos;			/* next frame of the current buffer */
	uint32_t end;			/* end of the current buffer */
	uint32_t next_start;	/* the buffer after it, 0 when there is none */
	uint32_t next_end;
	uint32_t frac;			/* place between the frame at pos and the next, of MIX_FRAC_ONE */
	uint32_t step;			/* frames a sample moves on, 16.16: freq * MIX_FRAC_ONE / MIX_RATE */
	uint32_t delay;			/* samples of silence before the voice starts */
	float vol_l;			/* 0 to 1, at the start of the block */
	float vol_r;
	float tgt_l;			/* the volume the block slides to, from vol_l and vol_r */
	float tgt_r;
	uint32_t loop_start;	/* MIX_VS_LOOP: the frames of the current buffer that repeat */
	uint32_t loop_end;
	float prev_l;			/* the frame before pos, 0 before the voice's first */
	float prev_r;
	uint32_t sub;			/* MIX_FMT_ADPCM: the frame of the block at pos, 0 to 27 */
	int32_t hist1;			/* MIX_FMT_ADPCM: the decoder's last sample before the voice's place */
	int32_t hist2;			/* and the one before it */
	uint16_t group;			/* its group, 0 to MIX_GROUPS - 1, whose volume it slides to */
	uint16_t group_from;	/* its group at the start of the block, whose volume it slides from */
	float filt_k;			/* its low-pass at the start of the block: k, 0 for none; see below */
	float filt_tgt;			/* the k the block slides to */
	float filt_y1[2];		/* the low-pass's two stages' last outputs, L and R */
	float filt_y2[2];
	int32_t hist1_r;		/* MIX_FMT_ADPCM in stereo: hist1 and hist2 of R; those above are L's */
	int32_t hist2_r;
	float send;				/* what of it goes to the reverb at the start of the block, 0 to 1 */
	float send_tgt;			/* what the block slides to */
	uint32_t pad[2];
} __attribute__((aligned(16)));

/*
 * The low-pass of a voice: two one-pole stages, y = (1 - k) x + k y, on its samples at 48 kHz,
 * with k = exp(-2 pi cutoff / 48000): -6 dB at the cutoff, then 12 dB less per octave. k slides
 * over the block from filt_k to filt_tgt; k 0 passes the samples as they are, so a voice with
 * both 0 is not filtered, and turning the filter on or off slides.
 */

/* mix_global.flags */
#define MIX_G_LIMIT				0x0001	/* limit the mix to -1..1 softly, not by clamping it */
#define MIX_G_LINEAR			0x0002	/* resample by linear interpolation, not cubic */
#define MIX_G_SURROUND			0x0004	/* 8 channels out, each voice through its mix_pan */
#define MIX_G_BACK				0x0008	/* MIX_G_SURROUND: 7.1, the reverb into the back pair too */

/*
 * The channels of a frame out: L, R, or with MIX_G_SURROUND, as the audio port's 8 channels are:
 * L, R, C, LFE, then the surround pair, and in 7.1 the back pair.
 */
#define MIX_CHANNELS(gflags)	(((gflags) & MIX_G_SURROUND) ? 8 : 2)
#define MIX_OUT_BYTES(gflags)	(MIX_BLOCK_SAMPLES * MIX_CHANNELS(gflags) * sizeof(float))

/* what is not of one voice: the master volume, the limiter, and what the job measured */
struct mix_global {
	float master;			/* the master volume at the start of the block, 0 to 1 */
	float master_tgt;		/* the master volume the block slides to */
	float gain;				/* the limiter's gain at the start of the block, up to 1 */
	uint32_t flags;			/* MIX_G_* */
	uint32_t ticks;			/* set by the job: its own time, in decrementer ticks */
	uint32_t pad[3];
} __attribute__((aligned(16)));

/*
 * The limiter: a gain from each block's peak, down within the first quarter of the block where
 * the peak needs it, back up by MIX_LIMIT_RELEASE of the way to 1 per block (about 50 ms), then a
 * curve that leaves samples up to MIX_LIMIT_KNEE as they are and bends the rest below 1.
 */
#define MIX_LIMIT_CEIL			1.0f
#define MIX_LIMIT_RELEASE		0.1f
#define MIX_LIMIT_KNEE			0.9f

/*
 * Groups of voices with a volume each, such as music, effects and speech: a voice's volume is its
 * own times its group's. A group's volume slides over a block from vol to tgt, as the master
 * volume does; a voice moved to another group slides from its volume in the one to the other.
 */
#define MIX_GROUPS				4

struct mix_groups {
	float vol[MIX_GROUPS];	/* at the start of the block, 0 to 1 */
	float tgt[MIX_GROUPS];	/* the volume the block slides to */
} __attribute__((aligned(16)));

/*
 * The reverb: a feedback delay network of MIX_REV_LINES lines at 48 kHz, of MIX_REV_DELAYS
 * samples, all longer than a block, so that a block reads only what blocks before it wrote. For
 * each sample n of the block, of each line i:
 *
 *   d_i = what line i holds from D_i samples back
 *   z_i = d_i + damp (d_i[n - 1] - d_i), damping the highs, with damp 0 to 0.45
 *   line i takes in_i + g_i h_i, h the Hadamard transform of z, in_i the reverb bus, L into the
 *   even lines and R into the odd ones; g_i its feedback gain over sqrt(8), from the decay time
 *   L gets wet / 4 times the even z_i, R the odd ones, wet sliding over the block
 *
 * The bus is the voices after their volumes, groups and low-pass, each times its send. A line is
 * MIX_REV_RING samples, held twice in a row, so that the 4 samples before and 256 samples from
 * D_i back are one piece: an input entry of MIX_REV_WINDOW bytes. The job puts back the 256
 * samples it wrote into each line, into both copies, from the front of the line's window, which
 * it writes them over as it goes: results go back from the job's inputs, as its scratch may be
 * the next job's before the DMA is done.
 */
#define MIX_REV_LINES			8
#define MIX_REV_RING			2048
#define MIX_REV_LINE_BYTES		(2 * MIX_REV_RING * 4)
#define MIX_REV_BYTES			(MIX_REV_LINES * MIX_REV_LINE_BYTES)
#define MIX_REV_WINDOW			((4 + MIX_BLOCK_SAMPLES) * 4)
#define MIX_REV_DELAYS			{ 1228, 1324, 1388, 1468, 1556, 1636, 1684, 1756 }

struct mix_reverb {
	uint32_t ea;			/* the lines, MIX_REV_BYTES: 0 while the reverb is off */
	uint32_t pos;			/* where in each line the block writes: a multiple of 256 */
	float wet;				/* its level at the start of the block */
	float wet_tgt;			/* the level the block slides to */
	float g[MIX_REV_LINES];	/* each line's feedback gain, over sqrt(8) */
	float damp;
	uint32_t pad[3];
} __attribute__((aligned(16)));

/* where line i's window for the block that writes at pos starts */
static inline uint32_t mix_rev_window(const struct mix_reverb *rv, uint32_t i)
{
	static const uint16_t delay[MIX_REV_LINES] = MIX_REV_DELAYS;

	return rv->ea + i * MIX_REV_LINE_BYTES + (rv->pos + MIX_REV_RING - delay[i] - 4) * 4;
}

/*
 * In surround, where each voice goes: its block, after its volumes and low-pass, (L, R) frame by
 * frame, adds L times gl and R times gr to the 8 channels out. Each slides over the block, frame
 * m with (m + 1) / 256 of the way from its value to its target. The reverb's send takes the voice
 * as it was before.
 */
struct mix_pan {
	float gl[8];
	float gr[8];
	float gl_tgt[8];
	float gr_tgt[8];
} __attribute__((aligned(16)));

/*
 * The state of all voices: the job's first input, which it puts back. The voices' pans come last,
 * and only in surround: MIX_STATE_BYTES_OF the state's flags.
 */
struct mix_state {
	struct mix_voice_state voice[MIX_VOICES];
	struct mix_global global;
	struct mix_groups groups;
	struct mix_reverb reverb;
	struct mix_pan pan[MIX_VOICES];
} __attribute__((aligned(16)));

#define MIX_STATE_BYTES			(sizeof(struct mix_state))
#define MIX_STATE_BYTES_OF(gflags) \
	(((gflags) & MIX_G_SURROUND) ? MIX_STATE_BYTES : __builtin_offsetof(struct mix_state, pan))

/*
 * Frames the job reads from one segment, at a byte offset into the job's input buffer. An
 * offset of 0 is never a segment, as the voice state comes first.
 */
struct mix_seg {
	uint16_t off;
	uint16_t frames;
};

/* frames from frame sub of what lies at ea up to end, of format fmt */
static inline uint32_t mix_frames(uint32_t fmt, uint32_t ea, uint32_t sub, uint32_t end)
{
	if (fmt & MIX_FMT_ADPCM)
		return (end - ea) / MIX_ADPCM_UNIT(fmt) * MIX_ADPCM_BLOCK_FRAMES - sub;
	return (end - ea) / MIX_FRAME_BYTES(fmt);
}

/* bytes from what lies at ea on that hold frames frames from frame sub of it */
static inline uint32_t mix_bytes(uint32_t fmt, uint32_t sub, uint32_t frames)
{
	if (fmt & MIX_FMT_ADPCM)
		return (sub + frames + MIX_ADPCM_BLOCK_FRAMES - 1) / MIX_ADPCM_BLOCK_FRAMES *
		       MIX_ADPCM_UNIT(fmt);
	return frames * MIX_FRAME_BYTES(fmt);
}

/* puts the voice at frame k of what lies at ea */
static inline void mix_seek(struct mix_voice_state *vs, uint32_t ea, uint32_t k)
{
	if (vs->format & MIX_FMT_ADPCM) {
		vs->pos = ea + k / MIX_ADPCM_BLOCK_FRAMES * MIX_ADPCM_UNIT(vs->format);
		vs->sub = k % MIX_ADPCM_BLOCK_FRAMES;
	} else {
		vs->pos = ea + k * MIX_FRAME_BYTES(vs->format);
		vs->sub = 0;
	}
}

/* the job's own data in its descriptor */
struct mix_params {
	uint32_t mix_ea;		/* the audio port block to fill, MIX_BLOCK_BYTES */
	uint32_t state_ea;		/* where the state goes back to, MIX_STATE_BYTES */
	struct mix_seg seg[MIX_VOICES][2];
} __attribute__((aligned(8)));

/*
 * Input entries: the voice state, the reverb's windows while it is on, right after it, and up to
 * two segments for each voice. A segment is a whole number of 16-byte lines around the frames:
 * of 4-byte frames, up to 24 bytes more than they are, 12 before them and 12 after. At
 * MIX_MAX_STEP a block reads 3 * 256 frames and 3 more (mix_need): 3084 bytes of 16-bit
 * stereo, and with a segment of each buffer at most 48 more.
 */
#define MIX_IN_MAX			(1 + MIX_REV_LINES + 2 * MIX_VOICES)
#define MIX_MAX_STEP			(3 * MIX_FRAC_ONE)	/* 144 kHz */
#define MIX_SEG_BYTES_MAX		((3 * MIX_BLOCK_SAMPLES + 3) * 4 + 48)

/*
 * The job's scratch: one vector whose upper half is the frame before a voice's frames (its lower
 * half, for PS-ADPCM, the decoder's sample before that), then its frames as float pairs (L, R),
 * and the head of its next buffer or its loop before it joins them.
 * A block reads at most 771 frames; converting 16 bytes at a time writes up to 15 frames past
 * them, and the resampler reads up to 5 past.
 */
#define MIX_FRAMES_MAX			800
#define MIX_SCRATCH_BYTES		(16 + 2 * MIX_FRAMES_MAX * 2 * sizeof(float) + MIX_REV_SCRATCH)

/* after them, the reverb's bus: a block of stereo */
#define MIX_REV_SCRATCH			MIX_BLOCK_BYTES

/* 48 header bytes, 41 entries of 8 and the params: 512 bytes */
MARS_JOB_TYPE(mix_job, 512);

/* the descriptor holds them all, and a segment's 16-bit offset reaches the end of the inputs */
typedef char mix_job_fits[(MARS_JOB_HEADER_SIZE + MIX_IN_MAX * 8 + sizeof(struct mix_params) <=
			   sizeof(struct mix_job)) ? 1 : -1];
typedef char mix_inputs_fit[(MIX_STATE_BYTES + MIX_REV_LINES * MIX_REV_WINDOW +
			     MIX_VOICES * MIX_SEG_BYTES_MAX <= 0x10000) ? 1 : -1];

/* the input entries of a mix job in the making */
struct mix_inputs {
	struct mars_job_dma dma[MIX_IN_MAX];
	uint32_t num;
	uint32_t size;		/* bytes of the inputs together: the job's in_size */
};

/* frames frames in bytes bytes from ea on as one more input entry, in whole 16-byte lines */
static inline struct mix_seg mix_add_seg(struct mix_inputs *in, uint32_t ea, uint32_t bytes,
					 uint32_t frames)
{
	struct mix_seg seg = { 0, 0 };

	if (!frames)
		return seg;

	bytes = ((ea & 15) + bytes + 15) & ~15u;
	seg.off = in->size + (ea & 15);
	seg.frames = frames;

	mars_job_dma_set(&in->dma[in->num++], bytes, ea & ~15u);
	in->size += bytes;
	return seg;
}

/*
 * The frames a voice needs in a block of which it plays the last samples: those its resampler
 * steps over, two more to interpolate with, and one more, as frac rounds down. The frame before
 * the first is in the voice state.
 */
static inline uint32_t mix_need(const struct mix_voice_state *vs, uint32_t samples)
{
	return ((vs->frac + vs->step * samples) >> MIX_FRAC_BITS) + 3;
}

/* where the frames of the current buffer end that the voice plays before it goes on */
static inline uint32_t mix_pass_end(const struct mix_voice_state *vs)
{
	return (vs->flags & MIX_VS_LOOP) ? vs->loop_end : vs->end;
}

/* the frame of its current buffer, which starts at start, that the voice is at */
static inline uint32_t mix_frame_of(const struct mix_voice_state *vs, uint32_t start)
{
	if (vs->format & MIX_FMT_ADPCM)
		return (vs->pos - start) / MIX_ADPCM_UNIT(vs->format) * MIX_ADPCM_BLOCK_FRAMES + vs->sub;
	return (vs->pos - start) / MIX_FRAME_BYTES(vs->format);
}

/*
 * Whether the block whose job starts from this state moves the voice past frame marker of a
 * buffer: of its current one, which starts at start, or, where it goes on into its next one, of
 * that. The block moves it on as many frames as the job does, from where it is: up to the end of
 * its frames, then round its loop, as often as it goes round, or on into its next buffer.
 */
static inline int mix_passes(const struct mix_voice_state *vs, uint32_t start, uint32_t marker)
{
	uint32_t fmt = vs->format, k, p0, pe, r, ls, n;

	if ((vs->flags & (MIX_VS_ON | MIX_VS_PAUSED)) != MIX_VS_ON || vs->delay >= MIX_BLOCK_SAMPLES)
		return 0;

	k = (vs->frac + vs->step * (MIX_BLOCK_SAMPLES - vs->delay)) >> MIX_FRAC_BITS;
	p0 = mix_frame_of(vs, start);
	pe = p0 + mix_frames(fmt, vs->pos, vs->sub, mix_pass_end(vs));
	if (p0 + k <= pe)
		return marker >= p0 && marker < p0 + k;
	if (marker >= p0 && marker < pe)
		return 1;

	r = p0 + k - pe;		/* the frames it moves on past pe */
	if (vs->flags & MIX_VS_LOOP) {
		/* the first r frames of the loop, or all of it where it goes round once or more */
		ls = mix_frames(fmt, start, 0, vs->loop_start);
		return marker >= ls && marker < pe && marker - ls < r;
	}
	if (vs->next_start) {
		n = mix_frames(fmt, vs->next_start, 0, vs->next_end);
		return marker < r && marker < n;
	}
	return 0;
}

/*
 * The inputs of the mix job of the next block: the state at state_ea, then for each playing
 * voice the frames it needs (mix_need) from its current buffer and, past its end, its next one,
 * or past its loop's end, as much of the loop as the block needs, or all of it, which the job
 * repeats. Fills the segments of params.
 */
static inline void mix_plan(const struct mix_state *state, uint32_t state_ea,
				struct mix_inputs *in, struct mix_params *params)
{
	uint32_t v;

	in->num = 0;
	in->size = 0;
	in->size = MIX_STATE_BYTES_OF(state->global.flags);
	mars_job_dma_set(&in->dma[in->num++], in->size, state_ea);

	if (state->reverb.ea)
		for (v = 0; v < MIX_REV_LINES; v++) {
			mars_job_dma_set(&in->dma[in->num++], MIX_REV_WINDOW,
					 mix_rev_window(&state->reverb, v));
			in->size += MIX_REV_WINDOW;
		}

	for (v = 0; v < MIX_VOICES; v++) {
		const struct mix_voice_state *vs = &state->voice[v];
		uint32_t need, fmt, left, n0, n1;

		params->seg[v][0].off = params->seg[v][0].frames = 0;
		params->seg[v][1].off = params->seg[v][1].frames = 0;

		if ((vs->flags & (MIX_VS_ON | MIX_VS_PAUSED)) != MIX_VS_ON)
			continue;
		if (vs->delay >= MIX_BLOCK_SAMPLES)
			continue;

		need = mix_need(vs, MIX_BLOCK_SAMPLES - vs->delay);

		fmt = vs->format;
		left = mix_frames(fmt, vs->pos, vs->sub, mix_pass_end(vs));
		n0 = need < left ? need : left;
		params->seg[v][0] = mix_add_seg(in, vs->pos, mix_bytes(fmt, vs->sub, n0), n0);

		if (need > n0 && (vs->flags & MIX_VS_LOOP)) {
			n1 = mix_frames(fmt, vs->loop_start, 0, vs->loop_end);
			if (n1 > need - n0)
				n1 = need - n0;
			params->seg[v][1] = mix_add_seg(in, vs->loop_start, mix_bytes(fmt, 0, n1), n1);
		} else if (need > n0 && vs->next_start) {
			n1 = mix_frames(fmt, vs->next_start, 0, vs->next_end);
			if (n1 > need - n0)
				n1 = need - n0;
			params->seg[v][1] = mix_add_seg(in, vs->next_start, mix_bytes(fmt, 0, n1), n1);
		}
	}
}

#endif
