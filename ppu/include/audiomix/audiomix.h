#ifndef __AUDIOMIX_H__
#define __AUDIOMIX_H__

#include <ppu-types.h>
#include <mars/context.h>

/*
 * audiomix: 16 voices mixed into the audio port, one MARS job per block of 256 samples.
 *
 * A voice plays a buffer of 8- or 16-bit PCM, mono or stereo, or of mono PS-ADPCM as in VAG
 * files, at any rate from AUDIOMIX_FREQ_MIN to AUDIOMIX_FREQ_MAX, resampled to 48 kHz by cubic
 * interpolation, or by linear interpolation when audioMixSetInterpolation() says so. 16-bit
 * samples are big-endian, as the PPU keeps them.
 * Sample data must lie in main memory and stay there, unchanged, until the voice has played it:
 * the mix job reads it by DMA as the voice gets to it.
 *
 * A voice with a callback plays one buffer after the other without a gap: the callback runs on
 * audiomix's thread as long as the voice has no next buffer, and gives it one with
 * audioMixQueueBuffer(). When it gives none, the voice ends with its current buffer. A voice
 * without one can loop a part of its buffer instead, with audioMixSetVoiceLoop().
 *
 * Changes of volume slide over one block of the audio port (5.3 ms) so that they do not click,
 * and stopping or pausing a voice fades it out over one block. The mix goes through a limiter
 * that keeps it below full scale without clipping: it turns the mix down where it gets too loud,
 * and bends the loudest samples softly.
 */

#define AUDIOMIX_VOICES				16

/*
 * The speakers audiomix mixes for: AUDIOMIX_SPEAKERS_STEREO, or 8 channels of the audio port,
 * L, R, C, LFE, Ls, Rs, Lb, Rb, of which 5.1 leaves Lb and Rb silent. Nothing goes to LFE.
 */
#define AUDIOMIX_SPEAKERS_STEREO	2
#define AUDIOMIX_SPEAKERS_5_1		6
#define AUDIOMIX_SPEAKERS_7_1		8
#define AUDIOMIX_GROUPS				4		/* of voices, each with a volume: audioMixSetGroupVolume() */

#define AUDIOMIX_FREQ_MIN			1
#define AUDIOMIX_FREQ_MAX			144000
#define AUDIOMIX_FREQ_44100			44100
#define AUDIOMIX_FREQ_48000			48000	/* the audio port's rate */

#define AUDIOMIX_ENV_TIME_MAX		60000		/* ms, of an envelope's attack, decay and release */
#define AUDIOMIX_3D_CUTOFF_MAX		20000		/* Hz, of audioMixSetVoice3DRange()'s far_cutoff */
#define AUDIOMIX_DELAY_MAX			86400000	/* ms, a day: longer delays are cut to it */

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

/*
 * Mono PS-ADPCM, the data of a VAG file after its 48-byte header: blocks of 16 bytes, 28 frames
 * each, decoded as the PS1 and PS2 do; the flags of a block are not read, loops are set with
 * audioMixSetVoiceLoop(). The data must be 16-byte aligned, a buffer whole blocks, and a loop must
 * start and end at a block's first frame, a multiple of 28.
 */
#define AUDIOMIX_FMT_ADPCM			4

/*
 * Stereo PS-ADPCM, interleaved by block: 32 bytes for 28 frames, a block of L, then one of R, as
 * in Vita and PS4 VAG files. Otherwise as AUDIOMIX_FMT_ADPCM: a buffer is whole 32-byte units.
 * audioMixVagInterleave() turns files interleaved in larger chunks into this.
 */
#define AUDIOMIX_FMT_ADPCM_STEREO	5

/* audioMixSetInterpolation() */
#define AUDIOMIX_INTERP_LINEAR		0
#define AUDIOMIX_INTERP_CUBIC		1

/* audioMixVoiceStatus() */
#define AUDIOMIX_VOICE_UNUSED		0
#define AUDIOMIX_VOICE_PLAYING		1
#define AUDIOMIX_VOICE_PAUSED		2

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*audioMixCallback)(s32 voice);

/*
 * What audioMixSetTap() gets of each block mixed: frames frames of channels floats, 2 (L, R) or 8
 * as AUDIOMIX_SPEAKERS_* has them, -1 to 1, after the master volume and the limiter, as the audio
 * port plays them; number counts the blocks mixed since audioMixInit(), from 0.
 */
typedef void (*audioMixTapCallback)(const float *samples, u32 frames, u32 channels, u64 number,
				    void *arg);

/* what runs when a voice passes its marker: the voice, and the frame its marker is at */
typedef void (*audioMixMarkerCallback)(s32 voice, s32 frame);

/*
 * The time the SPU spends on the mix jobs: each job's own, from its start to its output, without
 * the DMA of its inputs before it. A block of the audio port lasts 5333 us.
 */
typedef struct _audiomix_stats {
	u32 jobs;				/* mix jobs run */
	u32 last_ns;			/* the last one's time */
	u32 avg_ns;
	u32 max_ns;
} audioMixStats;

/* what audioMixVagInfo() finds in a VAG file */
typedef struct _audiomix_vag {
	const void *data;		/* its PS-ADPCM, after the header */
	s32 size;				/* bytes of it to play, of all its channels: up to the block flagged as the end */
	s32 freq;				/* its sample rate */
	s32 loop_start;			/* the frames its flags loop, for audioMixSetVoiceLoop(), */
	s32 loop_end;			/* or loop_start -1 where it does not loop */
	s32 channels;			/* 1 or 2 */
	s32 interleave;			/* bytes of one channel before the next's: 16, or a larger chunk */
	s32 format;				/* AUDIOMIX_FMT_ADPCM or AUDIOMIX_FMT_ADPCM_STEREO */
	char name[17];			/* the name in its header, terminated */
} audioMixVag;

/*
 * The speakers to mix for, AUDIOMIX_SPEAKERS_*, from the next audioMixInit() on: stereo until
 * this is called. 5.1 and 7.1 open an 8-channel audio port, which the system folds down to what
 * the PS3's sound output has; voices play from the front L and R until audioMixSetVoicePan()
 * places them. A surround mix costs about 9 us more a block, and 1 us more a voice.
 */
s32 audioMixSetSpeakers(s32 speakers);

/*
 * Starts audiomix in a MARS context of its own, on one SPU. It calls sysSpuInitialize(6, 0)
 * first, which fails harmlessly if the program did already; a program that wants other values
 * calls it before audioMixInit(), as a call after fails.
 */
s32 audioMixInit(void);

/*
 * Starts audiomix in the caller's MARS context, which it shares with the caller's tasks and job
 * queues: its job queue's module is one more workload of the context. The context must outlive
 * audioMixEnd().
 */
s32 audioMixInitMars(marsContext *mars);

/* stops every voice and the audio port, and frees what audioMixInit() made */
s32 audioMixEnd(void);

/*
 * Plays data, size bytes in format AUDIOMIX_FMT_*, on voice from 0 to AUDIOMIX_VOICES - 1, after
 * delay ms of silence, up to AUDIOMIX_DELAY_MAX. AUDIOMIX_BUSY while the voice plays.
 */
s32 audioMixSetVoice(s32 voice, s32 format, s32 freq, s32 delay, const void *data, s32 size,
		   s32 volume_l, s32 volume_r, audioMixCallback cb);

/* gives a voice the buffer it plays after the current one: AUDIOMIX_BUSY if it has one already */
s32 audioMixQueueBuffer(s32 voice, const void *data, s32 size);

/*
 * Fades the voice out over one block, and frees it: audioMixSetVoice() may use it at once. Then
 * the new sound starts a block later, once the old one has faded out, and so do the other voices
 * set in the same block, so that those set under audioMixHold() still start together.
 */
s32 audioMixStopVoice(s32 voice);

/* fades the voice out over one block and holds it there, or with pause 0 fades it back in */
s32 audioMixPauseVoice(s32 voice, s32 pause);

s32 audioMixSetVoiceVolume(s32 voice, s32 volume_l, s32 volume_r);
s32 audioMixSetVoiceFreq(s32 voice, s32 freq);

/*
 * Loops frames loop_start to loop_end - 1 of the buffer the voice plays: once the voice gets to
 * loop_end it goes on from loop_start, until it is stopped or the loop ends. A loop_end of 0 is
 * the end of the buffer. A loop_start below 0 ends the loop: the voice plays on to the end of
 * its buffer. Only for a voice without a callback, and the loop must start before its end and
 * lie in the buffer; a voice past loop_end when the loop starts does not loop. Called right
 * after audioMixSetVoice(), the voice starts with its loop.
 */
s32 audioMixSetVoiceLoop(s32 voice, s32 loop_start, s32 loop_end);

/*
 * Reads a VAG file of size bytes in memory, at a rate audiomix plays:
 *  - "VAGp", mono PS-ADPCM after a 48-byte header; or, of version 0x20001 or 0x30000 (Vita,
 *    PS4), stereo where byte 30 says 2 channels, interleaved by block;
 *  - "VAGi", stereo after a 2048-byte header, interleaved in chunks of the size at byte 8.
 * The loop and end flags in its blocks (of L in stereo), which the mix job does not read, give
 * the size to play and the loop. A silent block that loops onto itself, as encoders end a sound,
 * ends it. Needs no audioMixInit(). AUDIOMIX_ERROR_INVALID for anything else.
 */
s32 audioMixVagInfo(const void *vag, s32 size, audioMixVag *info);

/*
 * Copies the stereo PS-ADPCM that info describes, interleaved in chunks larger than a block,
 * into buf interleaved by block, as AUDIOMIX_FMT_ADPCM_STEREO plays it, and describes that in
 * *out, which may be info. buf must be 16-byte aligned and hold info->size bytes.
 * AUDIOMIX_ERROR_INVALID where it is not stereo, or buf is too small.
 */
s32 audioMixVagInterleave(const audioMixVag *info, void *buf, s32 buf_size, audioMixVag *out);

/*
 * Plays what audioMixVagInfo() or audioMixVagInterleave() found on a voice, as
 * audioMixSetVoice() does, and loops it where its flags say. AUDIOMIX_ERROR_INVALID for stereo
 * interleaved in larger chunks than a block: audioMixVagInterleave() it first.
 */
s32 audioMixSetVoiceVagInfo(s32 voice, const audioMixVag *info, s32 delay, s32 volume_l,
			    s32 volume_r);

/*
 * Plays a VAG file on a voice: audioMixVagInfo(), then audioMixSetVoiceVagInfo(). The file must
 * be 16-byte aligned, and stay in memory while the voice plays it.
 */
s32 audioMixSetVoiceVag(s32 voice, const void *vag, s32 size, s32 delay, s32 volume_l,
			s32 volume_r);

/*
 * Groups of voices, such as music, effects and speech, each with a volume of its own, from
 * AUDIOMIX_VOL_MIN to AUDIOMIX_VOL_MAX, the start's. A voice is heard at its own volume times its
 * group's. A new group volume slides in over one block, as a voice's does.
 */
s32 audioMixSetGroupVolume(s32 group, s32 volume);

/*
 * Puts a voice in a group, 0 to AUDIOMIX_GROUPS - 1; every voice is in group 0 from the start. The
 * group belongs to the voice's number: the voices audioMixSetVoice() sets on it later are in it
 * too. A playing voice slides over one block to its volume in the new group.
 */
s32 audioMixSetVoiceGroup(s32 voice, s32 group);

/* the volume of the whole mix, from AUDIOMIX_VOL_MIN to AUDIOMIX_VOL_MAX, the start's */
s32 audioMixSetMasterVolume(s32 volume);

/*
 * With on 0, the mix is clamped to full scale instead of limited: what is too loud clips. The
 * limiter is on from the start.
 */
s32 audioMixSetLimiter(s32 on);

/*
 * How every voice is resampled: AUDIOMIX_INTERP_CUBIC (Catmull-Rom, from the start), cleaner
 * where a sound is played far from its own rate, or AUDIOMIX_INTERP_LINEAR, which takes the SPU
 * less time. At 48 kHz both play the samples as they are.
 */
s32 audioMixSetInterpolation(s32 mode);

/*
 * AUDIOMIX_VOICE_UNUSED, AUDIOMIX_VOICE_PLAYING or AUDIOMIX_VOICE_PAUSED, as of the last block
 * mixed and the calls since
 */
s32 audioMixVoiceStatus(s32 voice);

/*
 * The frame a voice has got to in the buffer it plays: of its audioMixSetVoice() buffer, or of
 * the one a streaming voice plays now, counted from its start; within its loop once it loops. 0
 * before it starts. As of the last block mixed, which is heard 2 to 3 blocks (11 to 16 ms)
 * later. AUDIOMIX_ERROR_INVALID for a voice that is not playing or paused.
 */
s32 audioMixVoicePosition(s32 voice);

/*
 * Puts the voice through a low-pass filter: cutoff in Hz, -6 dB there and 12 dB less each octave
 * above, without resonance; 0 takes it off. Changes slide over 5 ms, as volumes do. The filter
 * belongs to the sound: audioMixSetVoice() takes it off, and a call before the voice starts
 * starts it filtered. A filtered voice costs about 2 us more a block on the SPU.
 * AUDIOMIX_ERROR_INVALID for a cutoff below 0 or above 24000.
 */
s32 audioMixSetVoiceFilter(s32 voice, s32 cutoff);

/*
 * The reverb: an echoing room the voices send to, its output mixed in before the master volume.
 * level, 0 to 255, is how loud it comes back: 0 turns it off, after fading its output out over a
 * block, and then it costs nothing. room, 0 to 255, is how long it rings: down 60 dB in 0.3 s at
 * 0 to 8 s at 255. damping, 0 to 255, is how much faster its highs die away. The first call with
 * a level allocates its 128 KB, kept until audioMixEnd(): AUDIOMIX_ERROR where that fails.
 */
s32 audioMixSetReverb(s32 level, s32 room, s32 damping);

/*
 * How much of a voice goes to the reverb, 0 to 255, after its volume, group and low-pass;
 * changes slide over 5 ms. The send belongs to the sound: audioMixSetVoice() sets it to 0, and a
 * call before the voice starts starts it sending.
 */
s32 audioMixSetVoiceReverb(s32 voice, s32 send);

/*
 * Places a voice around the listener: angle in degrees, 0 ahead, 90 to the right, -90 or 270 to
 * the left, 180 behind; its L at angle - spread / 2 and its R at angle + spread / 2, spread 0 to
 * 360, each between the two speakers nearest it, at constant power. Without a call, or with
 * angle 0 and spread 60, it plays from the front L and R as in stereo. In stereo, a mono voice
 * pans from left to right by the side of the angle, a stereo one shifts its balance, and spread
 * does nothing. Changes slide over 5 ms. The pan belongs to the sound: audioMixSetVoice() resets
 * it, and a call before the voice starts places it from its start.
 */
s32 audioMixSetVoicePan(s32 voice, s32 angle, s32 spread);

/*
 * Where the listener is, for the voices in 3D: x to its right, y up and z ahead when yaw is 0;
 * yaw in degrees turns it to the right, 90 to face +x. Units are the caller's, as for
 * audioMixSetVoice3DRange(). The listener starts at 0, 0, 0, facing +z. Every voice in 3D is
 * placed anew; changes slide over 5 ms, so calling it once a frame moves them smoothly.
 */
s32 audioMixSetListener(float x, float y, float z, float yaw);

/*
 * Puts a voice in 3D, at x, y, z: placed round the listener by its direction in the horizontal,
 * through the pan as audioMixSetVoicePan() with spread 0 places it, and turned down by its
 * distance. Within near of the listener, its L and R spread apart, to the sides, or in stereo to
 * the middle, as it comes on top of it. The place belongs to the voice, not the sound: it is
 * kept for the sounds set on it later, which start there; audioMixSetVoicePan() takes the voice
 * out of 3D. Changes slide over 5 ms. The mix job is unchanged: 3D costs the SPU nothing, but for
 * the low-pass of a voice muffled by distance.
 */
s32 audioMixSetVoice3D(s32 voice, float x, float y, float z);

/*
 * A voice's range in 3D: at full volume within near, near / distance past it, and from far on
 * as at far; with far_cutoff, in Hz, also muffled from near on, through the voice's low-pass
 * from 20 kHz down to far_cutoff at far, evenly in octaves over the distance in octaves; 0 for
 * none, up to AUDIOMIX_3D_CUTOFF_MAX. The voice's own audioMixSetVoiceFilter() still applies
 * where it muffles more. Kept for the voice as its place is; at the start near 1, far 100,
 * far_cutoff 0.
 */
s32 audioMixSetVoice3DRange(s32 voice, float near, float far, s32 far_cutoff);

/*
 * Gives a voice a volume envelope, which multiplies its volume: from silence it rises in attack
 * ms to full, falls in decay ms to sustain, 0 to 255, and holds there until
 * audioMixReleaseVoice(), from which it falls in release ms to silence and the voice stops. The
 * rise is linear; decay and release fall exponentially: the decay time is that from full to
 * within -60 dB of the sustain, the release time that from full to -60 dB, so a release from a
 * lower level takes less, from half 270 ms of 300. A sustain of 0
 * stops the voice once it decayed. Times are 0 to AUDIOMIX_ENV_TIME_MAX ms; the levels move
 * once a block, 5.3 ms, and slide in between, so an attack shorter than that takes a block.
 * attack 0, sustain 255 and release 0, as at the start, is none.
 *
 * The envelope belongs to the voice, not the sound: it is kept for the sounds set on that voice
 * later, each from its attack. A call while a sound plays changes its decay, sustain and release
 * from there on.
 */
s32 audioMixSetVoiceEnvelope(s32 voice, s32 attack, s32 decay, s32 sustain, s32 release);

/*
 * Releases a voice, as a note's key is let go: its envelope falls from where it is to silence
 * in its release time, and the voice stops. It plays on meanwhile, its loop included. Without a
 * release time it stops as audioMixStopVoice() does. Not to be confused with audioMixRelease().
 */
s32 audioMixReleaseVoice(s32 voice);

/*
 * Runs cb each time the voice passes frame of the buffer it plays: once for one buffer, each
 * time round for a frame in its loop, in each buffer for a streaming voice. One marker a voice;
 * a new one replaces it, a frame below 0 or no cb removes it, and audioMixSetVoice() clears it.
 * cb runs on audiomix's thread once the block that passes the frame is mixed, 11 to 16 ms before
 * it is heard, and may call audiomix. AUDIOMIX_ERROR_INVALID for a voice not playing or paused.
 */
s32 audioMixSetVoiceMarker(s32 voice, s32 frame, audioMixMarkerCallback cb);

/*
 * Taps the output: cb gets each block once it is mixed, 11 to 16 ms before it is heard, for
 * recording, metering or showing it. It runs on audiomix's thread, without its lock, so it may
 * call audiomix, and should return within a block, 5.3 ms. samples lie in the port's ring and
 * are valid only during the call: copy what is kept. NULL removes it. Once this returns, a tap
 * replaced is no longer running, unless it is called from within that tap.
 */
s32 audioMixSetTap(audioMixTapCallback cb, void *arg);

/*
 * Holds back what the calls ask for until audioMixRelease(), so that it all takes effect in the
 * same block: voices set between the two start together, to the sample, with the same delay.
 * Mixing goes on meanwhile; the calls return at once. Hold briefly: what a streaming voice's
 * callback queues waits too. Holds nest: each audioMixHold() needs its audioMixRelease().
 */
s32 audioMixHold(void);
s32 audioMixRelease(void);

/* blocks the audio port played that audiomix had not mixed in time */
u32 audioMixUnderruns(void);

/* the jobs' times since the start, or since the last call with reset not 0, which starts anew */
s32 audioMixGetStats(audioMixStats *stats, s32 reset);

#ifdef __cplusplus
	}
#endif

#endif
