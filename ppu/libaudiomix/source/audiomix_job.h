#ifndef __AUDIOMIX_JOB_H__
#define __AUDIOMIX_JOB_H__

/*
 * What the PPU side of audiomix and the mix job share: the voice state in main memory and the
 * mix job's descriptor.
 *
 * One mix job makes one block of the audio port: MIX_BLOCK_SAMPLES stereo float samples. Its
 * inputs are the voice state, then for each playing voice the sample frames the block needs, in
 * up to two segments: the tail of the voice's current buffer and the head of its next one. The
 * host works out which frames those are, so the job does no DMA of its own. Its output is the
 * mixed block, put straight into the audio port's ring, and the voice state, advanced by one
 * block and put back where it came from.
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

/* mix_voice_state.format: as AUDIOMIX_FMT_* in audiomix.h */
#define MIX_FMT_STEREO			0x1
#define MIX_FMT_16BIT			0x2

/* bytes of one frame of a format */
#define MIX_FRAME_BYTES(fmt)	((((fmt) & MIX_FMT_16BIT) ? 2 : 1) * (((fmt) & MIX_FMT_STEREO) ? 2 : 1))

/* one voice, 64 bytes: addresses are effective addresses of the sample data */
struct mix_voice_state {
	uint32_t flags;			/* MIX_VS_* */
	uint32_t format;		/* MIX_FMT_* */
	uint32_t pos;			/* next frame of the current buffer */
	uint32_t end;			/* end of the current buffer */
	uint32_t next_start;	/* the buffer after it, 0 when there is none */
	uint32_t next_end;
	uint32_t frac;			/* place between the frame at pos and the next, of MIX_FRAC_ONE */
	uint32_t step;			/* frames a sample moves on, 16.16: freq * MIX_FRAC_ONE / MIX_RATE */
	uint32_t delay;			/* samples of silence before the voice starts */
	float vol_l;			/* 0 to 1 */
	float vol_r;
	uint32_t pad[5];
} __attribute__((aligned(16)));

#define MIX_STATE_BYTES			(MIX_VOICES * sizeof(struct mix_voice_state))

/*
 * Frames the job reads from one segment, at a byte offset into the job's input buffer. An
 * offset of 0 is never a segment, as the voice state comes first.
 */
struct mix_seg {
	uint16_t off;
	uint16_t frames;
};

/* the job's own data in its descriptor */
struct mix_params {
	uint32_t mix_ea;		/* the audio port block to fill, MIX_BLOCK_BYTES */
	uint32_t state_ea;		/* where the voice state goes back to, MIX_STATE_BYTES */
	struct mix_seg seg[MIX_VOICES][2];
} __attribute__((aligned(8)));

/*
 * Input entries: the voice state and up to two segments for each voice. A segment is a whole
 * number of 16-byte lines around the frames, so up to 16 bytes larger than they are. At
 * MIX_MAX_STEP a block reads 3 * 256 frames and one more to interpolate: 3080 bytes of 16-bit
 * stereo, and with a segment of each buffer at most two lines more.
 */
#define MIX_IN_MAX			(1 + 2 * MIX_VOICES)
#define MIX_MAX_STEP			(3 * MIX_FRAC_ONE)	/* 144 kHz */
#define MIX_SEG_BYTES_MAX		((3 * MIX_BLOCK_SAMPLES + 2) * 4 + 32)

/*
 * The job's scratch: a voice's frames as float pairs (L, R), and the head of its next buffer
 * before it joins them. A block reads at most 770 frames; converting 16 bytes at a time writes up
 * to 15 frames past them, and the resampler reads up to 5 past.
 */
#define MIX_FRAMES_MAX			800
#define MIX_SCRATCH_BYTES		(2 * MIX_FRAMES_MAX * 2 * sizeof(float))

/* 48 header bytes, 33 entries of 8 and the params: 448 bytes */
MARS_JOB_TYPE(mix_job, 512);

/* the input entries of a mix job in the making */
struct mix_inputs {
	struct mars_job_dma dma[MIX_IN_MAX];
	uint32_t num;
	uint32_t size;		/* bytes of the inputs together: the job's in_size */
};

/* frames from ea on as one more input entry, in whole 16-byte lines */
static inline struct mix_seg mix_add_seg(struct mix_inputs *in, uint32_t ea,
						 uint32_t frames, uint32_t frame_bytes)
{
	struct mix_seg seg = { 0, 0 };
	uint32_t bytes;

	if (!frames)
		return seg;

	bytes = ((ea & 15) + frames * frame_bytes + 15) & ~15u;
	seg.off = in->size + (ea & 15);
	seg.frames = frames;

	mars_job_dma_set(&in->dma[in->num++], bytes, ea & ~15u);
	in->size += bytes;
	return seg;
}

/*
 * The inputs of the mix job of the next block: the voice state at state_ea, then for each
 * playing voice the frames its resampler steps over in the block and one more to interpolate
 * with, from its current buffer and, past its end, its next one. Fills the segments of params.
 */
static inline void mix_plan(const struct mix_voice_state *state, uint32_t state_ea,
				struct mix_inputs *in, struct mix_params *params)
{
	uint32_t v;

	in->num = 0;
	in->size = 0;
	mars_job_dma_set(&in->dma[in->num++], MIX_STATE_BYTES, state_ea);
	in->size = MIX_STATE_BYTES;

	for (v = 0; v < MIX_VOICES; v++) {
		const struct mix_voice_state *vs = &state[v];
		uint32_t samples, need, fs, left, n0, n1;

		params->seg[v][0].off = params->seg[v][0].frames = 0;
		params->seg[v][1].off = params->seg[v][1].frames = 0;

		if ((vs->flags & (MIX_VS_ON | MIX_VS_PAUSED)) != MIX_VS_ON)
			continue;
		if (vs->delay >= MIX_BLOCK_SAMPLES)
			continue;

		samples = MIX_BLOCK_SAMPLES - vs->delay;
		need = ((vs->frac + vs->step * samples) >> MIX_FRAC_BITS) + 2;

		fs = MIX_FRAME_BYTES(vs->format);
		left = (vs->end - vs->pos) / fs;
		n0 = need < left ? need : left;
		params->seg[v][0] = mix_add_seg(in, vs->pos, n0, fs);

		if (need > n0 && vs->next_start) {
			n1 = (vs->next_end - vs->next_start) / fs;
			if (n1 > need - n0)
				n1 = need - n0;
			params->seg[v][1] = mix_add_seg(in, vs->next_start, n1, fs);
		}
	}
}

#endif
