#ifndef __SPUMIX_H__
#define __SPUMIX_H__

#include <ppu-types.h>

/*
 * spumix: 16 voices mixed into the audio port, one MARS job per block of 256 samples.
 *
 * A voice plays a buffer of 8- or 16-bit PCM, mono or stereo, at any rate from SPUMIX_FREQ_MIN
 * to SPUMIX_FREQ_MAX, resampled to 48 kHz. 16-bit samples are big-endian, as the PPU keeps them.
 * Sample data must lie in main memory and stay there, unchanged, until the voice has played it:
 * the mix job reads it by DMA as the voice gets to it.
 *
 * A voice with a callback plays one buffer after the other without a gap: the callback runs on
 * spumix's thread as long as the voice has no next buffer, and gives it one with
 * spuMixQueueBuffer(). When it gives none, the voice ends with its current buffer.
 */

#define SPUMIX_VOICES				16

#define SPUMIX_FREQ_MIN				1
#define SPUMIX_FREQ_MAX				144000
#define SPUMIX_FREQ_44100			44100
#define SPUMIX_FREQ_48000			48000		/* the audio port's rate */

#define SPUMIX_VOL_MIN				0
#define SPUMIX_VOL_MID				127
#define SPUMIX_VOL_MAX				255

/* return values */
#define SPUMIX_OK					0
#define SPUMIX_BUSY					1		/* the voice plays, or has a next buffer already */
#define SPUMIX_ERROR_INVALID		-1		/* an argument out of range, or spumix not started */
#define SPUMIX_ERROR_NO_CALLBACK	-2		/* a buffer queued on a voice without a callback */
#define SPUMIX_ERROR				-3		/* the audio port or MARS refused */

/* sample formats */
#define SPUMIX_FMT_MONO_8BIT		0
#define SPUMIX_FMT_STEREO_8BIT		1
#define SPUMIX_FMT_MONO_16BIT		2
#define SPUMIX_FMT_STEREO_16BIT		3

/* spuMixVoiceStatus() */
#define SPUMIX_VOICE_UNUSED			0
#define SPUMIX_VOICE_PLAYING		1
#define SPUMIX_VOICE_PAUSED			2

#ifdef __cplusplus
extern "C" {
#endif

struct mars_context;

typedef void (*spuMixCallback)(s32 voice);

/* starts spumix in a MARS context of its own, on one SPU */
s32 spuMixInit(void);

/*
 * Starts spumix in the caller's MARS context, which it shares with the caller's tasks and job
 * queues: its job queue's module is one more workload of the context. The context must outlive
 * spuMixEnd().
 */
s32 spuMixInitMars(struct mars_context *mars);

/* stops every voice and the audio port, and frees what spuMixInit() made */
s32 spuMixEnd(void);

/*
 * Plays data, size bytes in format SPUMIX_FMT_*, on voice from 0 to SPUMIX_VOICES - 1, after
 * delay ms of silence. SPUMIX_BUSY while the voice plays.
 */
s32 spuMixSetVoice(s32 voice, s32 format, s32 freq, s32 delay, const void *data, s32 size,
		   s32 volume_l, s32 volume_r, spuMixCallback cb);

/* gives a voice the buffer it plays after the current one: SPUMIX_BUSY if it has one already */
s32 spuMixQueueBuffer(s32 voice, const void *data, s32 size);

s32 spuMixStopVoice(s32 voice);
s32 spuMixPauseVoice(s32 voice, s32 pause);
s32 spuMixSetVoiceVolume(s32 voice, s32 volume_l, s32 volume_r);
s32 spuMixSetVoiceFreq(s32 voice, s32 freq);

/*
 * SPUMIX_VOICE_UNUSED, SPUMIX_VOICE_PLAYING or SPUMIX_VOICE_PAUSED, as of the last block mixed
 * and the calls since
 */
s32 spuMixVoiceStatus(s32 voice);

/* blocks the audio port played that spumix had not mixed in time */
u32 spuMixUnderruns(void);

#ifdef __cplusplus
	}
#endif

#endif
