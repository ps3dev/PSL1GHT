#ifndef __AUDIOMIX_H__
#define __AUDIOMIX_H__

#include <ppu-types.h>

/*
 * audiomix: 16 voices mixed into the audio port, one MARS job per block of 256 samples.
 *
 * A voice plays a buffer of 8- or 16-bit PCM, mono or stereo, at any rate from AUDIOMIX_FREQ_MIN
 * to AUDIOMIX_FREQ_MAX, resampled to 48 kHz. 16-bit samples are big-endian, as the PPU keeps them.
 * Sample data must lie in main memory and stay there, unchanged, until the voice has played it:
 * the mix job reads it by DMA as the voice gets to it.
 *
 * A voice with a callback plays one buffer after the other without a gap: the callback runs on
 * audiomix's thread as long as the voice has no next buffer, and gives it one with
 * audioMixQueueBuffer(). When it gives none, the voice ends with its current buffer.
 */

#define AUDIOMIX_VOICES				16

#define AUDIOMIX_FREQ_MIN			1
#define AUDIOMIX_FREQ_MAX			144000
#define AUDIOMIX_FREQ_44100			44100
#define AUDIOMIX_FREQ_48000			48000	/* the audio port's rate */

#define AUDIOMIX_VOL_MIN			0
#define AUDIOMIX_VOL_MID			127
#define AUDIOMIX_VOL_MAX			255

/* return values */
#define AUDIOMIX_OK					0
#define AUDIOMIX_BUSY				1		/* the voice plays, or has a next buffer already */
#define AUDIOMIX_ERROR_INVALID		-1		/* an argument out of range, or audiomix not started */
#define AUDIOMIX_ERROR_NO_CALLBACK	-2		/* a buffer queued on a voice without a callback */
#define AUDIOMIX_ERROR				-3		/* the audio port or MARS refused */

/* sample formats */
#define AUDIOMIX_FMT_MONO_8BIT		0
#define AUDIOMIX_FMT_STEREO_8BIT	1
#define AUDIOMIX_FMT_MONO_16BIT		2
#define AUDIOMIX_FMT_STEREO_16BIT	3

/* audioMixVoiceStatus() */
#define AUDIOMIX_VOICE_UNUSED		0
#define AUDIOMIX_VOICE_PLAYING		1
#define AUDIOMIX_VOICE_PAUSED		2

#ifdef __cplusplus
extern "C" {
#endif

struct mars_context;

typedef void (*audioMixCallback)(s32 voice);

/* starts audiomix in a MARS context of its own, on one SPU */
s32 audioMixInit(void);

/*
 * Starts audiomix in the caller's MARS context, which it shares with the caller's tasks and job
 * queues: its job queue's module is one more workload of the context. The context must outlive
 * audioMixEnd().
 */
s32 audioMixInitMars(struct mars_context *mars);

/* stops every voice and the audio port, and frees what audioMixInit() made */
s32 audioMixEnd(void);

/*
 * Plays data, size bytes in format AUDIOMIX_FMT_*, on voice from 0 to AUDIOMIX_VOICES - 1, after
 * delay ms of silence. AUDIOMIX_BUSY while the voice plays.
 */
s32 audioMixSetVoice(s32 voice, s32 format, s32 freq, s32 delay, const void *data, s32 size,
		   s32 volume_l, s32 volume_r, audioMixCallback cb);

/* gives a voice the buffer it plays after the current one: AUDIOMIX_BUSY if it has one already */
s32 audioMixQueueBuffer(s32 voice, const void *data, s32 size);

s32 audioMixStopVoice(s32 voice);
s32 audioMixPauseVoice(s32 voice, s32 pause);
s32 audioMixSetVoiceVolume(s32 voice, s32 volume_l, s32 volume_r);
s32 audioMixSetVoiceFreq(s32 voice, s32 freq);

/*
 * AUDIOMIX_VOICE_UNUSED, AUDIOMIX_VOICE_PLAYING or AUDIOMIX_VOICE_PAUSED, as of the last block
 * mixed and the calls since
 */
s32 audioMixVoiceStatus(s32 voice);

/* blocks the audio port played that audiomix had not mixed in time */
u32 audioMixUnderruns(void);

#ifdef __cplusplus
	}
#endif

#endif
