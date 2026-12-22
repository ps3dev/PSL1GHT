/*! \file audiomix.h
 * \brief 16 voices mixed into the audio port, one MARS job per block of 256 samples.
 *
 * A voice plays a buffer of 8- or 16-bit PCM, mono or stereo, or of mono PS-ADPCM as in VAG
 * files, at any rate from #AUDIOMIX_FREQ_MIN to #AUDIOMIX_FREQ_MAX, resampled to 48 kHz by cubic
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

#ifndef __AUDIOMIX_H__
#define __AUDIOMIX_H__

#include <ppu-types.h>
#include <mars/context.h>

/*! \brief The number of voices. */
#define AUDIOMIX_VOICES				16

/*! \name Speakers
 * What audioMixSetSpeakers() mixes for: #AUDIOMIX_SPEAKERS_STEREO, or 8 channels of the audio
 * port, L, R, C, LFE, Ls, Rs, Lb, Rb, of which 5.1 leaves Lb and Rb silent. Nothing goes to LFE.
 * @{ */
#define AUDIOMIX_SPEAKERS_STEREO	2		/*!< \brief L and R. */
#define AUDIOMIX_SPEAKERS_5_1		6		/*!< \brief 5.1, in 8 channels. */
#define AUDIOMIX_SPEAKERS_7_1		8		/*!< \brief 7.1, in 8 channels. */
/*! @} */

/*! \brief The number of groups of voices, each with a volume: audioMixSetGroupVolume(). */
#define AUDIOMIX_GROUPS				4

/*! \name Sample rates
 * In Hz.
 * @{ */
#define AUDIOMIX_FREQ_MIN			1		/*!< \brief The lowest rate a voice plays at. */
#define AUDIOMIX_FREQ_MAX			144000	/*!< \brief The highest rate a voice plays at. */
#define AUDIOMIX_FREQ_44100			44100	/*!< \brief 44.1 kHz. */
#define AUDIOMIX_FREQ_48000			48000	/*!< \brief 48 kHz, the audio port's rate. */
/*! @} */

#define AUDIOMIX_ENV_TIME_MAX		60000		/*!< \brief The longest attack, decay and release of an envelope, in ms. */
#define AUDIOMIX_3D_CUTOFF_MAX		20000		/*!< \brief The highest far_cutoff of audioMixSetVoice3DRange(), in Hz. */
#define AUDIOMIX_DELAY_MAX			86400000	/*!< \brief The longest delay, in ms: a day. Longer ones are cut to it. */

/*! \name Volumes
 * @{ */
#define AUDIOMIX_VOL_MIN			0		/*!< \brief Silence. */
#define AUDIOMIX_VOL_MID			127		/*!< \brief Half volume. */
#define AUDIOMIX_VOL_MAX			255		/*!< \brief Full volume. */
/*! @} */

/*! \name Return values
 * @{ */
#define AUDIOMIX_OK					0		/*!< \brief No error. */
#define AUDIOMIX_BUSY				1		/*!< \brief The voice plays, or has a next buffer already. */
#define AUDIOMIX_ERROR_INVALID		-1		/*!< \brief An argument out of range, or audiomix not started. */
#define AUDIOMIX_ERROR_NO_CALLBACK	-2		/*!< \brief A buffer queued on a voice without a callback. */
#define AUDIOMIX_ERROR				-3		/*!< \brief The audio port or MARS refused, or memory ran out. */
/*! @} */

/*! \name Sample formats
 * @{ */
#define AUDIOMIX_FMT_MONO_8BIT		0		/*!< \brief 8-bit PCM, mono. */
#define AUDIOMIX_FMT_STEREO_8BIT	1		/*!< \brief 8-bit PCM, stereo. */
#define AUDIOMIX_FMT_MONO_16BIT		2		/*!< \brief 16-bit big-endian PCM, mono. */
#define AUDIOMIX_FMT_STEREO_16BIT	3		/*!< \brief 16-bit big-endian PCM, stereo. */

/*! \brief Mono PS-ADPCM, the data of a VAG file after its 48-byte header.
 *
 * Blocks of 16 bytes, 28 frames each, decoded as the PS1 and PS2 do; the flags of a block are not
 * read, loops are set with audioMixSetVoiceLoop(). The data must be 16-byte aligned, a buffer
 * whole blocks, and a loop must start and end at a block's first frame, a multiple of 28.
 */
#define AUDIOMIX_FMT_ADPCM			4

/*! \brief Stereo PS-ADPCM, interleaved by block.
 *
 * 32 bytes for 28 frames, a block of L, then one of R, as in Vita and PS4 VAG files. Otherwise as
 * #AUDIOMIX_FMT_ADPCM: a buffer is whole 32-byte units. audioMixVagInterleave() turns files
 * interleaved in larger chunks into this.
 */
#define AUDIOMIX_FMT_ADPCM_STEREO	5
/*! @} */

/*! \name Interpolation modes
 * For audioMixSetInterpolation().
 * @{ */
#define AUDIOMIX_INTERP_LINEAR		0		/*!< \brief Linear: less SPU time. */
#define AUDIOMIX_INTERP_CUBIC		1		/*!< \brief Cubic (Catmull-Rom), the default. */
/*! @} */

/*! \name Voice states
 * What audioMixVoiceStatus() returns.
 * @{ */
#define AUDIOMIX_VOICE_UNUSED		0		/*!< \brief The voice is free. */
#define AUDIOMIX_VOICE_PLAYING		1		/*!< \brief The voice plays, or is about to. */
#define AUDIOMIX_VOICE_PAUSED		2		/*!< \brief The voice is paused. */
/*! @} */

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief Runs on audiomix's thread as long as a voice has no next buffer, to give it one with
 * audioMixQueueBuffer(). When it gives none, the voice ends with its current buffer.
 *
 * \param voice The voice.
 */
typedef void (*audioMixCallback)(s32 voice);

/*! \brief What audioMixSetTap() runs for each block mixed.
 *
 * \param samples The block, \p frames frames of \p channels floats, -1 to 1, after the master
 * volume and the limiter, as the audio port plays them. Valid only during the call.
 * \param frames The number of frames.
 * \param channels 2 (L, R), or 8 as #AUDIOMIX_SPEAKERS_5_1 and #AUDIOMIX_SPEAKERS_7_1 have them.
 * \param number Counts the blocks mixed since audioMixInit(), from 0.
 * \param arg The \p arg given to audioMixSetTap().
 */
typedef void (*audioMixTapCallback)(const float *samples, u32 frames, u32 channels, u64 number,
				    void *arg);

/*! \brief What runs when a voice passes its marker: see audioMixSetVoiceMarker().
 *
 * \param voice The voice.
 * \param frame The frame its marker is at.
 */
typedef void (*audioMixMarkerCallback)(s32 voice, s32 frame);

/*! \brief The time the SPU spends on the mix jobs.
 *
 * Each job's own, from its start to its output, without the DMA of its inputs before it. A block
 * of the audio port lasts 5333 us.
 */
typedef struct _audiomix_stats {
	u32 jobs;				/*!< \brief Mix jobs run. */
	u32 last_ns;			/*!< \brief The last one's time, in ns. */
	u32 avg_ns;				/*!< \brief The average time, in ns. */
	u32 max_ns;				/*!< \brief The longest time, in ns. */
} audioMixStats;

/*! \brief What audioMixVagInfo() finds in a VAG file. */
typedef struct _audiomix_vag {
	const void *data;		/*!< \brief Its PS-ADPCM, after the header. */
	s32 size;				/*!< \brief Bytes of it to play, of all its channels: up to the block flagged as the end. */
	s32 freq;				/*!< \brief Its sample rate, in Hz. */
	s32 loop_start;			/*!< \brief First frame its flags loop, for audioMixSetVoiceLoop(), or -1 where it does not loop. */
	s32 loop_end;			/*!< \brief The frame after the last one of the loop. */
	s32 channels;			/*!< \brief 1 or 2. */
	s32 interleave;			/*!< \brief Bytes of one channel before the next's: 16, or a larger chunk. */
	s32 format;				/*!< \brief #AUDIOMIX_FMT_ADPCM or #AUDIOMIX_FMT_ADPCM_STEREO. */
	char name[17];			/*!< \brief The name in its header, terminated. */
} audioMixVag;

/*! \brief Sets the speakers to mix for, from the next audioMixInit() on.
 *
 * Stereo until this is called. 5.1 and 7.1 open an 8-channel audio port, which the system folds
 * down to what the PS3's sound output has; voices play from the front L and R until
 * audioMixSetVoicePan() places them. A surround mix costs about 9 us more a block, and 1 us more a
 * voice.
 *
 * \param speakers #AUDIOMIX_SPEAKERS_STEREO, #AUDIOMIX_SPEAKERS_5_1 or #AUDIOMIX_SPEAKERS_7_1.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for any other value.
 */
s32 audioMixSetSpeakers(s32 speakers);

/*! \brief Starts audiomix in a MARS context of its own, on one SPU.
 *
 * It calls sysSpuInitialize(6, 0) first, which fails harmlessly if the program did already; a
 * program that wants other values calls it before audioMixInit(), as a call after fails.
 *
 * \return #AUDIOMIX_OK, also if audiomix was started already, or #AUDIOMIX_ERROR if the audio port
 * or MARS refused.
 */
s32 audioMixInit(void);

/*! \brief Starts audiomix in the caller's MARS context.
 *
 * It shares the context with the caller's tasks and job queues: its job queue's module is one more
 * workload of the context.
 *
 * \param mars The context, which must outlive audioMixEnd().
 * \return #AUDIOMIX_OK, also if audiomix was started already, #AUDIOMIX_ERROR_INVALID if \p mars
 * is NULL, or #AUDIOMIX_ERROR if the audio port or MARS refused.
 */
s32 audioMixInitMars(marsContext *mars);

/*! \brief Stops every voice and the audio port, and frees what audioMixInit() made.
 *
 * \return #AUDIOMIX_OK.
 */
s32 audioMixEnd(void);

/*! \brief Plays a buffer on a voice.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param format The format of \p data: one of the AUDIOMIX_FMT_ constants.
 * \param freq The rate to play it at, in Hz, from #AUDIOMIX_FREQ_MIN to #AUDIOMIX_FREQ_MAX.
 * \param delay Silence before it starts, in ms, up to #AUDIOMIX_DELAY_MAX.
 * \param data The samples, in main memory, unchanged until the voice has played them.
 * \param size The size of \p data in bytes.
 * \param volume_l The volume of the left, #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX.
 * \param volume_r The volume of the right, #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX.
 * \param cb Gives the voice its next buffers, or NULL to play this one only.
 * \return #AUDIOMIX_OK, #AUDIOMIX_BUSY while the voice plays, or #AUDIOMIX_ERROR_INVALID for a
 * voice, format or buffer that is not valid or if audiomix is not started.
 */
s32 audioMixSetVoice(s32 voice, s32 format, s32 freq, s32 delay, const void *data, s32 size,
		   s32 volume_l, s32 volume_r, audioMixCallback cb);

/*! \brief Gives a voice the buffer it plays after the current one.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param data The samples, in the voice's format.
 * \param size The size of \p data in bytes.
 * \return #AUDIOMIX_OK, #AUDIOMIX_BUSY if the voice has a next buffer already,
 * #AUDIOMIX_ERROR_NO_CALLBACK if it has no callback, or #AUDIOMIX_ERROR_INVALID for a voice or
 * buffer that is not valid or if audiomix is not started.
 */
s32 audioMixQueueBuffer(s32 voice, const void *data, s32 size);

/*! \brief Fades a voice out over one block, and frees it.
 *
 * audioMixSetVoice() may use it at once. Then the new sound starts a block later, once the old one
 * has faded out, and so do the other voices set in the same block, so that those set under
 * audioMixHold() still start together.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is
 * not started.
 */
s32 audioMixStopVoice(s32 voice);

/*! \brief Pauses a voice, or resumes it.
 *
 * Fades the voice out over one block and holds it there, or fades it back in.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param pause Not 0 to pause the voice, 0 to resume it.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is
 * not started.
 */
s32 audioMixPauseVoice(s32 voice, s32 pause);

/*! \brief Sets the volume of a voice. It slides there over one block.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param volume_l The volume of the left, #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX.
 * \param volume_r The volume of the right, #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for a voice out of range or if audiomix is not
 * started.
 */
s32 audioMixSetVoiceVolume(s32 voice, s32 volume_l, s32 volume_r);

/*! \brief Sets the rate a voice plays at.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param freq The rate in Hz, from #AUDIOMIX_FREQ_MIN to #AUDIOMIX_FREQ_MAX.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for a voice out of range or if audiomix is not
 * started.
 */
s32 audioMixSetVoiceFreq(s32 voice, s32 freq);

/*! \brief Loops a part of the buffer a voice plays.
 *
 * Loops frames \p loop_start to \p loop_end - 1: once the voice gets to \p loop_end it goes on from
 * \p loop_start, until it is stopped or the loop ends. Only for a voice without a callback, and the
 * loop must start before its end and lie in the buffer; a voice past \p loop_end when the loop
 * starts does not loop. Called right after audioMixSetVoice(), the voice starts with its loop.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param loop_start The first frame of the loop. Below 0 ends the loop: the voice plays on to the
 * end of its buffer.
 * \param loop_end The frame after the loop's last, or 0 for the end of the buffer.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for a loop or voice that is not valid, a voice
 * that is not playing or has a callback, or if audiomix is not started.
 */
s32 audioMixSetVoiceLoop(s32 voice, s32 loop_start, s32 loop_end);

/*! \brief Reads a VAG file in memory, at a rate audiomix plays.
 *
 * It takes:
 *  - "VAGp", mono PS-ADPCM after a 48-byte header; or, of version 0x20001 or 0x30000 (Vita, PS4),
 *    stereo where byte 30 says 2 channels, interleaved by block;
 *  - "VAGi", stereo after a 2048-byte header, interleaved in chunks of the size at byte 8.
 *
 * The loop and end flags in its blocks (of L in stereo), which the mix job does not read, give the
 * size to play and the loop. A silent block that loops onto itself, as encoders end a sound, ends
 * it. Needs no audioMixInit().
 *
 * \param vag The file.
 * \param size The size of the file in bytes.
 * \param[out] info What the file holds.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for anything else.
 */
s32 audioMixVagInfo(const void *vag, s32 size, audioMixVag *info);

/*! \brief Interleaves stereo PS-ADPCM by block, as #AUDIOMIX_FMT_ADPCM_STEREO plays it.
 *
 * Copies what \p info describes, interleaved in chunks larger than a block, into \p buf.
 *
 * \param info The sound, from audioMixVagInfo().
 * \param buf Where to copy it: 16-byte aligned, and not the data of \p info itself.
 * \param buf_size The size of \p buf in bytes, at least \p info->size.
 * \param[out] out Describes the copy. It may be \p info.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID where it is not stereo, or \p buf is not valid
 * or too small.
 */
s32 audioMixVagInterleave(const audioMixVag *info, void *buf, s32 buf_size, audioMixVag *out);

/*! \brief Plays what audioMixVagInfo() or audioMixVagInterleave() found on a voice.
 *
 * As audioMixSetVoice() does, and loops it where its flags say.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param info The sound.
 * \param delay Silence before it starts, in ms, up to #AUDIOMIX_DELAY_MAX.
 * \param volume_l The volume of the left, #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX.
 * \param volume_r The volume of the right, #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX.
 * \return As audioMixSetVoice(), and #AUDIOMIX_ERROR_INVALID for stereo interleaved in larger
 * chunks than a block: audioMixVagInterleave() it first.
 */
s32 audioMixSetVoiceVagInfo(s32 voice, const audioMixVag *info, s32 delay, s32 volume_l,
			    s32 volume_r);

/*! \brief Plays a VAG file on a voice: audioMixVagInfo(), then audioMixSetVoiceVagInfo().
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param vag The file: 16-byte aligned, and in memory while the voice plays it.
 * \param size The size of the file in bytes.
 * \param delay Silence before it starts, in ms, up to #AUDIOMIX_DELAY_MAX.
 * \param volume_l The volume of the left, #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX.
 * \param volume_r The volume of the right, #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX.
 * \return As audioMixVagInfo() and audioMixSetVoiceVagInfo().
 */
s32 audioMixSetVoiceVag(s32 voice, const void *vag, s32 size, s32 delay, s32 volume_l,
			s32 volume_r);

/*! \brief Sets the volume of a group of voices, such as music, effects or speech.
 *
 * A voice is heard at its own volume times its group's. A new group volume slides in over one
 * block, as a voice's does.
 *
 * \param group The group, 0 to #AUDIOMIX_GROUPS - 1.
 * \param volume From #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX, the start's.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for a group out of range or if audiomix is not
 * started.
 */
s32 audioMixSetGroupVolume(s32 group, s32 volume);

/*! \brief Puts a voice in a group; every voice is in group 0 from the start.
 *
 * The group belongs to the voice's number: the voices audioMixSetVoice() sets on it later are in it
 * too. A playing voice slides over one block to its volume in the new group.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param group The group, 0 to #AUDIOMIX_GROUPS - 1.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is
 * not started.
 */
s32 audioMixSetVoiceGroup(s32 voice, s32 group);

/*! \brief Sets the volume of the whole mix.
 *
 * \param volume From #AUDIOMIX_VOL_MIN to #AUDIOMIX_VOL_MAX, the start's.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID if audiomix is not started.
 */
s32 audioMixSetMasterVolume(s32 volume);

/*! \brief Turns the limiter on or off. It is on from the start.
 *
 * \param on Not 0 for the limiter; with 0, the mix is clamped to full scale instead of limited:
 * what is too loud clips.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID if audiomix is not started.
 */
s32 audioMixSetLimiter(s32 on);

/*! \brief Sets how every voice is resampled.
 *
 * At 48 kHz both modes play the samples as they are.
 *
 * \param mode #AUDIOMIX_INTERP_CUBIC (Catmull-Rom, from the start), cleaner where a sound is
 * played far from its own rate, or #AUDIOMIX_INTERP_LINEAR, which takes the SPU less time.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for any other mode or if audiomix is not
 * started.
 */
s32 audioMixSetInterpolation(s32 mode);

/*! \brief Tells whether a voice plays, as of the last block mixed and the calls since.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \return #AUDIOMIX_VOICE_UNUSED, #AUDIOMIX_VOICE_PLAYING or #AUDIOMIX_VOICE_PAUSED, or
 * #AUDIOMIX_ERROR_INVALID for a voice out of range or if audiomix is not started.
 */
s32 audioMixVoiceStatus(s32 voice);

/*! \brief Tells the frame a voice has got to in the buffer it plays.
 *
 * Of its audioMixSetVoice() buffer, or of the one a streaming voice plays now, counted from its
 * start; within its loop once it loops. As of the last block mixed, which is heard 2 to 3 blocks
 * (11 to 16 ms) later.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \return The frame, 0 before the voice starts, or #AUDIOMIX_ERROR_INVALID for a voice that is not
 * playing or paused.
 */
s32 audioMixVoicePosition(s32 voice);

/*! \brief Puts a voice through a low-pass filter.
 *
 * Changes slide over 5 ms, as volumes do. The filter belongs to the sound: audioMixSetVoice() takes
 * it off, and a call before the voice starts starts it filtered. A filtered voice costs about 2 us
 * more a block on the SPU.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param cutoff In Hz, up to 24000: -6 dB there and 12 dB less each octave above, without
 * resonance. 0 takes the filter off.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is
 * not started.
 */
s32 audioMixSetVoiceFilter(s32 voice, s32 cutoff);

/*! \brief Sets the reverb: an echoing room the voices send to.
 *
 * Its output is mixed in before the master volume. The first call with a level allocates its
 * 128 KB, kept until audioMixEnd().
 *
 * \param level How loud it comes back, 0 to 255: 0 turns it off, after fading its output out over
 * a block, and then it costs nothing.
 * \param room How long it rings, 0 to 255: down 60 dB in 0.3 s at 0 to 8 s at 255.
 * \param damping How much faster its highs die away, 0 to 255.
 * \return #AUDIOMIX_OK, #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is not
 * started, or #AUDIOMIX_ERROR where its memory cannot be allocated.
 */
s32 audioMixSetReverb(s32 level, s32 room, s32 damping);

/*! \brief Sets how much of a voice goes to the reverb.
 *
 * Changes slide over 5 ms. The send belongs to the sound: audioMixSetVoice() sets it to 0, and a
 * call before the voice starts starts it sending.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param send 0 to 255, after the voice's volume, group and low-pass.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is
 * not started.
 */
s32 audioMixSetVoiceReverb(s32 voice, s32 send);

/*! \brief Places a voice around the listener.
 *
 * Its L is at \p angle - \p spread / 2 and its R at \p angle + \p spread / 2, each between the two
 * speakers nearest it, at constant power. Without a call, or with angle 0 and spread 60, it plays
 * from the front L and R as in stereo. In stereo, a mono voice pans from left to right by the side
 * of the angle, a stereo one shifts its balance, and \p spread does nothing.
 *
 * Changes slide over 5 ms. The pan belongs to the sound: audioMixSetVoice() resets it, and a call
 * before the voice starts places it from its start.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param angle In degrees: 0 ahead, 90 to the right, -90 or 270 to the left, 180 behind.
 * \param spread In degrees, 0 to 360.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is
 * not started.
 */
s32 audioMixSetVoicePan(s32 voice, s32 angle, s32 spread);

/*! \brief Sets where the listener is, for the voices in 3D.
 *
 * Units are the caller's, as for audioMixSetVoice3DRange(). The listener starts at 0, 0, 0, facing
 * +z. Every voice in 3D is placed anew; changes slide over 5 ms, so calling it once a frame moves
 * them smoothly.
 *
 * \param x To the listener's right when \p yaw is 0.
 * \param y Up.
 * \param z Ahead when \p yaw is 0.
 * \param yaw In degrees, turns the listener to the right: 90 to face +x.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for a value that is not finite or if audiomix
 * is not started.
 */
s32 audioMixSetListener(float x, float y, float z, float yaw);

/*! \brief Puts a voice in 3D.
 *
 * It is placed round the listener by its direction in the horizontal, through the pan as
 * audioMixSetVoicePan() with spread 0 places it, and turned down by its distance. Within the near
 * of audioMixSetVoice3DRange(), its L and R spread apart, to the sides, or in stereo to the middle,
 * as it comes on top of the listener.
 *
 * The place belongs to the voice, not the sound: it is kept for the sounds set on it later, which
 * start there; audioMixSetVoicePan() takes the voice out of 3D. Changes slide over 5 ms. The mix
 * job is unchanged: 3D costs the SPU nothing, but for the low-pass of a voice muffled by distance.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param x Its place, on the axes of audioMixSetListener().
 * \param y Its height.
 * \param z Its place along z.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for a voice out of range, a value that is not
 * finite or if audiomix is not started.
 */
s32 audioMixSetVoice3D(s32 voice, float x, float y, float z);

/*! \brief Sets a voice's range in 3D.
 *
 * It is at full volume within \p near, near / distance past it, and from \p far on as at \p far.
 * Kept for the voice as its place is; at the start near 1, far 100, far_cutoff 0.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param near Above 0.
 * \param far Above \p near.
 * \param far_cutoff In Hz, also muffles the voice from \p near on, through its low-pass from 20
 * kHz down to \p far_cutoff at \p far, evenly in octaves over the distance in octaves; 0 for none,
 * up to #AUDIOMIX_3D_CUTOFF_MAX. The voice's own audioMixSetVoiceFilter() still applies where it
 * muffles more.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is
 * not started.
 */
s32 audioMixSetVoice3DRange(s32 voice, float near, float far, s32 far_cutoff);

/*! \brief Gives a voice a volume envelope, which multiplies its volume.
 *
 * From silence it rises in \p attack ms to full, falls in \p decay ms to \p sustain, and holds there
 * until audioMixReleaseVoice(), from which it falls in \p release ms to silence and the voice stops.
 * The rise is linear; decay and release fall exponentially: the decay time is that from full to
 * within -60 dB of the sustain, the release time that from full to -60 dB, so a release from a lower
 * level takes less, from half 270 ms of 300. The levels move once a block, 5.3 ms, and slide in
 * between, so an attack shorter than that takes a block. attack 0, sustain 255 and release 0, as at
 * the start, is none.
 *
 * The envelope belongs to the voice, not the sound: it is kept for the sounds set on that voice
 * later, each from its attack. A call while a sound plays changes its decay, sustain and release
 * from there on.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param attack In ms, 0 to #AUDIOMIX_ENV_TIME_MAX.
 * \param decay In ms, 0 to #AUDIOMIX_ENV_TIME_MAX.
 * \param sustain The level it holds, 0 to 255: 0 stops the voice once it decayed.
 * \param release In ms, 0 to #AUDIOMIX_ENV_TIME_MAX.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is
 * not started.
 */
s32 audioMixSetVoiceEnvelope(s32 voice, s32 attack, s32 decay, s32 sustain, s32 release);

/*! \brief Releases a voice, as a note's key is let go.
 *
 * Its envelope falls from where it is to silence in its release time, and the voice stops. It plays
 * on meanwhile, its loop included. Without a release time it stops as audioMixStopVoice() does. Not
 * to be confused with audioMixRelease().
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for an argument out of range or if audiomix is
 * not started.
 */
s32 audioMixReleaseVoice(s32 voice);

/*! \brief Runs a callback each time a voice passes a frame of the buffer it plays.
 *
 * Once for one buffer, each time round for a frame in its loop, in each buffer for a streaming
 * voice. One marker a voice: a new one replaces it, and audioMixSetVoice() clears it. \p cb runs on
 * audiomix's thread once the block that passes the frame is mixed, 11 to 16 ms before it is heard,
 * and may call audiomix.
 *
 * \param voice The voice, 0 to #AUDIOMIX_VOICES - 1.
 * \param frame The frame, or below 0 to remove the marker.
 * \param cb What to run, or NULL to remove the marker.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID for a voice not playing or paused or if
 * audiomix is not started.
 */
s32 audioMixSetVoiceMarker(s32 voice, s32 frame, audioMixMarkerCallback cb);

/*! \brief Taps the output, for recording, metering or showing it.
 *
 * \p cb gets each block once it is mixed, 11 to 16 ms before it is heard. It runs on audiomix's
 * thread, without its lock, so it may call audiomix, and should return within a block, 5.3 ms. Its
 * samples lie in the port's ring and are valid only during the call: copy what is kept. Once this
 * returns, a tap replaced is no longer running, unless it is called from within that tap.
 *
 * \param cb The tap, or NULL to remove it.
 * \param arg Passed to \p cb.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID if audiomix is not started.
 */
s32 audioMixSetTap(audioMixTapCallback cb, void *arg);

/*! \brief Holds back what the calls ask for until audioMixRelease().
 *
 * It all takes effect in the same block then: voices set between the two start together, to the
 * sample, with the same delay. Mixing goes on meanwhile; the calls return at once. Hold briefly:
 * what a streaming voice's callback queues waits too. Holds nest: each audioMixHold() needs its
 * audioMixRelease().
 *
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID if audiomix is not started.
 */
s32 audioMixHold(void);

/*! \brief Ends an audioMixHold(). Not to be confused with audioMixReleaseVoice().
 *
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID without a hold to end or if audiomix is not
 * started.
 */
s32 audioMixRelease(void);

/*! \brief Counts the blocks the audio port played that audiomix had not mixed in time.
 *
 * \return The number of blocks.
 */
u32 audioMixUnderruns(void);

/*! \brief Gets the mix jobs' times, since the start or the last reset.
 *
 * \param[out] stats The times.
 * \param reset Not 0 to start anew after this call.
 * \return #AUDIOMIX_OK, or #AUDIOMIX_ERROR_INVALID if \p stats is NULL or audiomix is not started.
 */
s32 audioMixGetStats(audioMixStats *stats, s32 reset);

#ifdef __cplusplus
	}
#endif

#endif
