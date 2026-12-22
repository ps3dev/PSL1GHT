/*
 * Plays through what audiomix does: one buffer on a voice, the same sound streamed in chunks
 * through a voice's callback, and a resampled mono tone beside it; a looped tone, faded by the
 * master volume; a voice paused, resumed and stopped; eight chimes at once, too loud, first
 * through the limiter and then clipped without it; the tone from PS-ADPCM, then from a VAG file
 * that loops it by its flags; the chime from stereo PS-ADPCM, from a Vita VAG and from a VAGi
 * re-interleaved; voices' positions against the clock, two voices started together under
 * audioMixHold(), a group faded out with its voices, marker callbacks, a voice's low-pass filter
 * swept, the reverb, the output tap, volume envelopes, sounds in 3D, and in 7.1 and 5.1, with
 * sounds placed round the listener.
 * Last it times the mix jobs on the SPU under loads from none to 16 voices at 144 kHz. The sounds
 * are made here: a chime of three notes in stereo, and a sine tone of a whole number of periods,
 * so that it loops smoothly, which is also encoded to PS-ADPCM.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>

#include <sys/systime.h>

#include <audiomix/audiomix.h>

#define CHUNK_BYTES		8192
#define TONE_FREQ		24000
#define TONE_HZ			440

#define CHIME_FRAMES	(AUDIOMIX_FREQ_48000 * 6 / 5)
#define CHIME_BYTES		((u32)(CHIME_FRAMES * 2 * sizeof(s16)))

static s16 chime[CHIME_FRAMES * 2] __attribute__((aligned(128)));	/* 1.2 s of stereo at 48 kHz */
static s16 tone[TONE_FREQ] __attribute__((aligned(128)));	/* 1 s of mono at TONE_FREQ */
static s8 tone8[TONE_FREQ] __attribute__((aligned(128)));	/* the same in 8 bits */

/* the tone in PS-ADPCM: whole blocks, the last few frames from the tone's start again */
#define ADPCM_BLOCKS	((TONE_FREQ + 27) / 28)
static u8 tone_adpcm[ADPCM_BLOCKS * 16] __attribute__((aligned(128)));

/* the same as a VAG file, its flags looping it whole */
static u8 tone_vag[48 + ADPCM_BLOCKS * 16] __attribute__((aligned(128)));

/* the chime as stereo PS-ADPCM interleaved by block, as a Vita VAG of it, and as a VAGi */
#define CHIME_UNITS		((CHIME_FRAMES + 27) / 28)
#define CHIME_ADPCM		(CHIME_UNITS * 32)
#define VAGI_CHUNK		0x800
#define VAGI_BYTES		(2048 + (CHIME_UNITS * 16 + VAGI_CHUNK - 1) / VAGI_CHUNK * VAGI_CHUNK * 2)
static u8 chime_adpcm[CHIME_ADPCM] __attribute__((aligned(128)));
static u8 chime_vag[48 + CHIME_ADPCM] __attribute__((aligned(128)));
static u8 chime_vagi[VAGI_BYTES] __attribute__((aligned(128)));
static u8 chime_conv[CHIME_ADPCM] __attribute__((aligned(128)));

/*
 * PS-ADPCM of frames samples of src, every src_step-th, into dst in blocks of 28, dst_step bytes
 * apart. Per block it tries every filter and shift and keeps the one with the least error, each
 * sample worked out as the decoder will, so that the errors do not add up.
 */
static void encode_adpcm(u8 *dst, u32 dst_step, const s16 *src, u32 src_step, u32 frames)
{
	static const s32 f0[5] = { 0, 60, 115, 98, 122 }, f1[5] = { 0, 0, -52, -55, -60 };
	s32 h1 = 0, h2 = 0;
	u32 b, i;

	for (b = 0; b * 28 < frames; b++, dst += dst_step) {
		s64 best_err = -1;
		u32 filter, shift;

		for (filter = 0; filter < 5; filter++) {
			for (shift = 0; shift <= 12; shift++) {
				u8 blk[16];
				s32 s1 = h1, s2 = h2;
				s64 err = 0;

				memset(blk, 0, sizeof(blk));
				blk[0] = (u8)(filter << 4 | shift);
				for (i = 0; i < 28; i++) {
					s32 x = src[(b * 28 + i) % frames * src_step];
					s32 pred = (s1 * f0[filter] + s2 * f1[filter] + 32) >> 6;
					/* the nibble whose step, 4096 >> shift, comes nearest x - pred */
					s32 nib = (s32)lrintf((float)(x - pred) * (float)(1 << shift) / 4096.0f);
					s32 v;

					nib = nib < -8 ? -8 : nib > 7 ? 7 : nib;
					v = ((nib << 12) >> shift) + pred;
					v = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
					err += (s64)(x - v) * (x - v);
					blk[2 + i / 2] |= (u8)((nib & 15) << ((i & 1) * 4));
					s2 = s1;
					s1 = v;
				}
				if (best_err < 0 || err < best_err) {
					best_err = err;
					memcpy(dst, blk, 16);
				}
			}
		}

		/* the decoder's last two samples after the block kept */
		filter = dst[0] >> 4;
		shift = dst[0] & 15;
		for (i = 0; i < 28; i++) {
			s32 nib = (s32)((u32)((dst[2 + i / 2] >> ((i & 1) * 4)) & 15) << 28) >> 28;
			s32 v = ((nib << 12) >> shift) + ((h1 * f0[filter] + h2 * f1[filter] + 32) >> 6);

			v = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
			h2 = h1;
			h1 = v;
		}
	}
}

/* a C major chord that dies away, its notes spread from left to right */
static void make_chime(void)
{
	static const float hz[3] = { 523.25f, 659.25f, 783.99f };
	static const float left[3] = { 1.0f, 0.6f, 0.3f };
	u32 i, n;

	for (i = 0; i < CHIME_FRAMES; i++) {
		float t = (float)i / AUDIOMIX_FREQ_48000;
		float env = expf(-3.0f * t) * (i < 240 ? (float)i / 240.0f : 1.0f);
		float l = 0.0f, r = 0.0f;

		for (n = 0; n < 3; n++) {
			float s = sinf(2.0f * (float)M_PI * hz[n] * t) * env;

			l += s * left[n];
			r += s * (1.3f - left[n]);
		}
		chime[2 * i] = (s16)(l * 9000.0f);
		chime[2 * i + 1] = (s16)(r * 9000.0f);
	}
}

static u32 stream_pos;
static u32 stream_chunks;

/* gives the streamed voice the next chunk of the sound, until it is all queued */
static void stream_cb(s32 voice)
{
	u32 left = CHIME_BYTES - stream_pos;
	u32 bytes = left < CHUNK_BYTES ? left : CHUNK_BYTES;

	if (!bytes)
		return;
	if (audioMixQueueBuffer(voice, (const u8 *)chime + stream_pos, bytes) == AUDIOMIX_OK) {
		stream_pos += bytes;
		stream_chunks++;
	}
}

/* waits until the voices of mask stopped playing, at most timeout_ms: how long it took */
static s32 wait_voices(u32 mask, u32 timeout_ms)
{
	u64 start = sysGetSystemTime();
	u32 v;

	for (;;) {
		u32 playing = 0;

		for (v = 0; v < AUDIOMIX_VOICES; v++)
			if ((mask & (1 << v)) && audioMixVoiceStatus(v) != AUDIOMIX_VOICE_UNUSED)
				playing = 1;

		if (!playing)
			return (s32)((sysGetSystemTime() - start) / 1000);
		if (sysGetSystemTime() - start > timeout_ms * 1000ULL)
			return -1;
		usleep(5000);
	}
}

static void report(const char *what, s32 ms, u32 expect_ms)
{
	if (ms < 0)
		printf("  FAIL %s: still playing after %u ms\n", what, expect_ms * 2 + 500);
	else
		printf("  ok   %s: %d ms, %u ms of sound\n", what, ms, expect_ms);
}

static void check(const char *what, int ok)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
}

/* frames of a voice at rate freq that us microseconds take */
static s32 frames_in(u64 us, s32 freq)
{
	return (s32)(us * (u64)freq / 1000000);
}

/*
 * A voice's position against the clock: between two reads it moves on as many frames as the time
 * between them takes, give or take the blocks it is counted in (256 frames at 48 kHz, of which
 * 128 at 24 kHz) and the scheduling of the reads.
 */
static void check_position(const char *what, s32 voice, s32 freq, s32 frames)
{
	u64 t0, t1;
	s32 p0, p1, want;
	char line[96];

	t0 = sysGetSystemTime();
	p0 = audioMixVoicePosition(voice);
	usleep(300 * 1000);
	t1 = sysGetSystemTime();
	p1 = audioMixVoicePosition(voice);
	want = frames_in(t1 - t0, freq);
	snprintf(line, sizeof(line), "%s: on %d frames in %u ms, %d by the clock", what, p1 - p0,
		 (u32)((t1 - t0) / 1000), want);
	check(line, p0 > 0 && p1 < frames && p1 > p0 && abs(p1 - p0 - want) < freq / 100 + 256);
}

/* positions of a voice: one buffer, PS-ADPCM, a loop past its buffer's end, and streamed chunks */
static void test_position(void)
{
	s32 i, p, max = 0, moved = 0, last = -1, ok = 1;

	check("no position for a voice not playing", audioMixVoicePosition(6) ==
	      AUDIOMIX_ERROR_INVALID);

	audioMixSetVoice(6, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 64, 64, NULL);
	usleep(100 * 1000);
	check_position("position", 6, TONE_FREQ, TONE_FREQ);
	audioMixSetVoiceLoop(6, 0, 0);
	usleep(900 * 1000);
	check_position("position in a loop, past the buffer's end", 6, TONE_FREQ, TONE_FREQ);
	audioMixStopVoice(6);

	audioMixSetVoice(6, AUDIOMIX_FMT_ADPCM, TONE_FREQ, 0, tone_adpcm, sizeof(tone_adpcm), 64, 64,
			 NULL);
	usleep(100 * 1000);
	check_position("position of PS-ADPCM", 6, TONE_FREQ, ADPCM_BLOCKS * 28);
	audioMixStopVoice(6);
	wait_voices(1 << 6, 500);

	/* streamed: counted in the chunk it plays, each CHUNK_BYTES / 4 frames */
	stream_pos = CHUNK_BYTES;
	stream_chunks = 1;
	audioMixSetVoice(1, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
			 CHUNK_BYTES, 64, 64, stream_cb);
	for (i = 0; i < 100; i++) {
		p = audioMixVoicePosition(1);
		if (p < 0)
			break;
		if (p >= CHUNK_BYTES / 4)
			ok = 0;
		if (p != last)
			moved++;
		if (p > max)
			max = p;
		last = p;
		usleep(7 * 1000);
	}
	check("position in the chunk a voice streams", ok && moved > 50 && max > CHUNK_BYTES / 4 / 2);
	audioMixStopVoice(1);
	wait_voices(1 << 1, 500);
}

/*
 * Two voices set under audioMixHold(), 30 ms apart: they start together, so their positions are
 * the same. Without the hold the first would be 720 frames ahead.
 */
static void test_hold(void)
{
	s32 p6 = 0, p7 = 0, again, i;

	audioMixHold();
	audioMixSetVoice(6, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 64, 64, NULL);
	usleep(30 * 1000);
	check("held: set, not started", audioMixVoicePosition(6) == 0 &&
	      audioMixVoiceStatus(6) == AUDIOMIX_VOICE_PLAYING);
	audioMixSetVoice(7, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 64, 64, NULL);
	audioMixRelease();

	usleep(200 * 1000);
	/* both read between the same two blocks: the first read again, unchanged */
	for (i = 0; i < 10; i++) {
		p6 = audioMixVoicePosition(6);
		p7 = audioMixVoicePosition(7);
		again = audioMixVoicePosition(6);
		if (again == p6)
			break;
	}
	{
		char line[80];

		snprintf(line, sizeof(line), "two voices held, then started together: at %d and %d",
			 p6, p7);
		check(line, p6 > 0 && p6 == p7);
	}
	check("release without a hold refused", audioMixRelease() == AUDIOMIX_ERROR_INVALID);
	audioMixStopVoice(6);
	audioMixStopVoice(7);
	wait_voices((1 << 6) | (1 << 7), 500);
}

/*
 * The low-pass: the chime, filtered from its start at 400 Hz, then opened up to 16 kHz and closed
 * down again while it plays, and last taken off; a tone filtered while it plays.
 */
static void test_filter(void)
{
	s32 i, ok = 1;

	check("a cutoff out of range refused",
	      audioMixSetVoiceFilter(10, -1) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoiceFilter(10, 24001) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoiceFilter(AUDIOMIX_VOICES, 1000) == AUDIOMIX_ERROR_INVALID);

	printf("  ..   the chime muffled, opening up, closing, then unfiltered\n");
	audioMixSetVoice(10, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
			 CHIME_BYTES, 200, 200, NULL);
	ok = audioMixSetVoiceFilter(10, 400) == AUDIOMIX_OK;
	usleep(300 * 1000);
	for (i = 400; i <= 16000 && ok; i = i * 9 / 8) {
		ok = audioMixSetVoiceFilter(10, i) == AUDIOMIX_OK;
		usleep(12 * 1000);
	}
	for (i = 16000; i >= 400 && ok; i = i * 8 / 9) {
		ok = audioMixSetVoiceFilter(10, i) == AUDIOMIX_OK;
		usleep(12 * 1000);
	}
	ok = ok && audioMixSetVoiceFilter(10, 0) == AUDIOMIX_OK;
	check("a voice's cutoff set and slid", ok);
	wait_voices(1 << 10, 3000);
	check("the filtered chime played to its end", audioMixVoiceStatus(10) == AUDIOMIX_VOICE_UNUSED);

	printf("  ..   the tone, then filtered at 200 Hz\n");
	audioMixSetVoice(10, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 64, 64, NULL);
	audioMixSetVoiceLoop(10, 0, 0);
	usleep(500 * 1000);
	check("a playing voice filtered", audioMixSetVoiceFilter(10, 200) == AUDIOMIX_OK);
	usleep(500 * 1000);
	audioMixStopVoice(10);
	wait_voices(1 << 10, 500);
}

/*
 * The reverb: the chime dry, then in a large room, ringing on after it; the tone sent to it more
 * and more, then the room made small and bright, then the reverb turned off.
 */
static void test_reverb(void)
{
	u32 chime_ms = CHIME_BYTES / 4 * 1000 / AUDIOMIX_FREQ_48000;
	s32 i, ms, ok;

	check("reverb settings out of range refused",
	      audioMixSetReverb(256, 0, 0) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetReverb(0, -1, 0) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetReverb(0, 0, 256) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoiceReverb(AUDIOMIX_VOICES, 100) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoiceReverb(11, 256) == AUDIOMIX_ERROR_INVALID);

	printf("  ..   the chime dry, then in a large room\n");
	audioMixSetVoice(11, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
			 CHIME_BYTES, 160, 160, NULL);
	wait_voices(1 << 11, chime_ms * 2 + 500);
	usleep(300 * 1000);
	ok = audioMixSetReverb(160, 200, 80) == AUDIOMIX_OK;
	audioMixSetVoice(11, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
			 CHIME_BYTES, 160, 160, NULL);
	ok = ok && audioMixSetVoiceReverb(11, 255) == AUDIOMIX_OK;
	ms = wait_voices(1 << 11, chime_ms * 2 + 500);
	check("the reverb on, the chime sent to it, played to its end", ok && ms >= 0);
	printf("  ..   its tail rings on\n");
	usleep(2500 * 1000);

	printf("  ..   the tone sent more and more, then a small bright room, then the reverb off\n");
	audioMixSetVoice(11, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 64, 64, NULL);
	audioMixSetVoiceLoop(11, 0, 0);
	for (i = 0, ok = 1; i <= 255 && ok; i += 5) {
		ok = audioMixSetVoiceReverb(11, i) == AUDIOMIX_OK;
		usleep(20 * 1000);
	}
	ok = ok && audioMixSetReverb(160, 30, 0) == AUDIOMIX_OK;
	usleep(800 * 1000);
	ok = ok && audioMixSetReverb(0, 30, 0) == AUDIOMIX_OK;
	usleep(500 * 1000);
	check("a playing voice's send slid, the room changed, the reverb turned off", ok);
	audioMixStopVoice(11);
	wait_voices(1 << 11, 500);
}

/* the output tap: the blocks it got, whether their numbers ran on, and their peaks */
static volatile u32 tap_count, tap_gaps, tap_bad, tap_channels;
static volatile u64 tap_last;
static volatile float tap_peak[8];
#define tap_peak_l tap_peak[0]
#define tap_peak_r tap_peak[1]
static u32 tap_tag;

/* while tap_rec: each block's peak on channel 0, and that of its last 64 frames, up to 1.37 s */
#define TAP_REC_MAX	256
static volatile u32 tap_rec, tap_rec_n;
static float tap_rec_peak[TAP_REC_MAX], tap_rec_tail[TAP_REC_MAX];

static void tap(const float *samples, u32 frames, u32 channels, u64 number, void *arg)
{
	u32 i;

	if (frames != 256 || arg != &tap_tag || channels != tap_channels)
		tap_bad++;
	if (tap_count && number != tap_last + 1)
		tap_gaps++;
	tap_last = number;
	for (i = 0; i < channels * frames; i++) {
		float x = samples[i], a = x < 0.0f ? -x : x;
		u32 c = i % channels;

		if (!(a <= 1.0f))
			tap_bad++;
		else if (c < 8 && a > tap_peak[c])
			tap_peak[c] = a;
	}
	if (tap_rec && tap_rec_n < TAP_REC_MAX) {
		float peak = 0.0f, tail = 0.0f;

		for (i = 0; i < frames; i++) {
			float x = samples[i * channels], a = x < 0.0f ? -x : x;

			if (a > peak)
				peak = a;
			if (i >= frames - 64 && a > tail)
				tail = a;
		}
		tap_rec_peak[tap_rec_n] = peak;
		tap_rec_tail[tap_rec_n] = tail;
		tap_rec_n++;
	}
	tap_count++;
}

static void clear_peaks(void)
{
	u32 c;

	for (c = 0; c < 8; c++)
		tap_peak[c] = 0.0f;
}

/*
 * The output tap: a block every 5.3 ms, numbered without a gap; silence with no voice playing;
 * the tone at full volume on L alone peaks at 8000 / 32768 there and is 0 on R; removed, it gets
 * no more.
 */
static void test_tap(void)
{
	char line[128];
	u32 n;
	s32 set;

	tap_count = tap_gaps = tap_bad = 0;
	tap_channels = 2;
	check("tap set", audioMixSetTap(tap, &tap_tag) == AUDIOMIX_OK);
	usleep(1000 * 1000);
	n = tap_count;
	snprintf(line, sizeof(line), "tap: %u blocks in 1 s, %u gaps in their numbers", n, tap_gaps);
	check(line, n >= 180 && n <= 195 && !tap_gaps && !tap_bad);

	tap_peak_l = tap_peak_r = 0.0f;
	usleep(200 * 1000);
	check("tap: silence with no voice playing", tap_peak_l == 0.0f && tap_peak_r == 0.0f);

	audioMixSetVoice(12, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 255, 0, NULL);
	audioMixSetVoiceLoop(12, 0, 0);
	usleep(100 * 1000);
	tap_peak_l = tap_peak_r = 0.0f;
	usleep(300 * 1000);
	snprintf(line, sizeof(line), "tap: the tone on L alone peaks at %.4f there, %.4f on R, of 0.2441",
		 tap_peak_l, tap_peak_r);
	check(line, tap_peak_l > 0.235f && tap_peak_l < 0.255f && tap_peak_r == 0.0f && !tap_bad);

	/*
	 * Stopped and set again at once, to the tone after 100 ms: the tone fades out over its last
	 * block, to a quarter or less in that block's last 64 frames, before the new sound starts.
	 */
	tap_rec_n = 0;
	tap_rec = 1;
	usleep(20 * 1000);
	audioMixStopVoice(12);
	set = audioMixSetVoice(12, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 100, tone, sizeof(tone) / 4,
				   255, 0, NULL);
	usleep(250 * 1000);
	tap_rec = 0;
	{
		u32 i, n = tap_rec_n, gap = 0, again = 0;

		for (i = 1; i < n && !gap; i++)
			if (tap_rec_peak[i] == 0.0f && tap_rec_peak[i - 1] > 0.0f)
				gap = i;
		for (i = gap; gap && i < n && !again; i++)
			if (tap_rec_peak[i] > 0.0f)
				again = i;
		snprintf(line, sizeof(line), "stopped and set again: the tone's last block from %.4f to %.4f, "
			 "%u ms of silence, then the new sound",
			 gap ? tap_rec_peak[gap - 1] : 0.0f, gap ? tap_rec_tail[gap - 1] : 0.0f,
			 again ? (again - gap) * 16 / 3 : 0);
		check(line, set == AUDIOMIX_OK && gap && again && tap_rec_peak[gap - 1] > 0.15f &&
		      tap_rec_tail[gap - 1] < 0.07f);
	}
	audioMixStopVoice(12);
	wait_voices(1 << 12, 500);

	check("tap removed", audioMixSetTap(NULL, NULL) == AUDIOMIX_OK);
	n = tap_count;
	usleep(100 * 1000);
	check("tap: no block after it was removed", tap_count == n);
}

/* marker callbacks: how often they ran, when, and the frame they gave */
static volatile u32 marks;
static volatile u64 mark_at[8];
static volatile s32 mark_frame;

static void mark_cb(s32 voice, s32 frame)
{
	if (marks < 8)
		mark_at[marks] = sysGetSystemTime();
	mark_frame = frame;
	marks++;
}

/*
 * Markers: at frame 12000 of the 1 s tone, half way, once; in its loop, each time round, 1 s
 * apart; at frame 1000 of each chunk of the streamed chime, which all but its last 256-frame
 * chunk reach.
 */
static void test_markers(void)
{
	char line[96];
	u64 t0;
	s32 ms, i, ok;

	check("no marker on a voice not playing", audioMixSetVoiceMarker(6, 100, mark_cb) ==
	      AUDIOMIX_ERROR_INVALID);

	marks = 0;
	t0 = sysGetSystemTime();
	audioMixSetVoice(6, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 64, 64, NULL);
	audioMixSetVoiceMarker(6, TONE_FREQ / 2, mark_cb);
	wait_voices(1 << 6, 1500);
	ms = marks ? (s32)((mark_at[0] - t0) / 1000) : -1;
	snprintf(line, sizeof(line), "a marker half way: %u time, at %d ms, frame %d", marks, ms,
		 mark_frame);
	check(line, marks == 1 && ms >= 480 && ms <= 520 && mark_frame == TONE_FREQ / 2);

	marks = 0;
	audioMixSetVoice(6, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 64, 64, NULL);
	audioMixSetVoiceLoop(6, 0, 0);
	audioMixSetVoiceMarker(6, TONE_FREQ / 2, mark_cb);
	usleep(2700 * 1000);
	audioMixStopVoice(6);
	wait_voices(1 << 6, 500);
	ok = marks == 3;
	for (i = 1; i < 3 && ok; i++) {
		ms = (s32)((mark_at[i] - mark_at[i - 1]) / 1000);
		ok = ms >= 980 && ms <= 1020;
	}
	snprintf(line, sizeof(line), "a marker in a loop, each time round: %u times in 2.7 s", marks);
	check(line, ok);

	marks = 0;
	stream_pos = CHUNK_BYTES;
	stream_chunks = 1;
	audioMixSetVoice(1, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
			 CHUNK_BYTES, 64, 64, stream_cb);
	audioMixSetVoiceMarker(1, 1000, mark_cb);
	wait_voices(1 << 1, 2000);
	snprintf(line, sizeof(line), "a marker in each streamed chunk: %u of %u chunks", marks,
		 stream_chunks);
	check(line, marks == CHIME_BYTES / CHUNK_BYTES && stream_chunks == CHIME_BYTES / CHUNK_BYTES + 1);

	marks = 0;
	audioMixSetVoice(6, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 64, 64, NULL);
	audioMixSetVoiceMarker(6, 100, mark_cb);
	audioMixSetVoiceMarker(6, -1, NULL);
	usleep(300 * 1000);
	audioMixStopVoice(6);
	wait_voices(1 << 6, 500);
	check("a marker removed does not run", marks == 0);
}

/*
 * Groups: the chime in group 1 and the tone in group 2. Group 1 fades out, the chime with it,
 * while the tone plays on; then the tone moves into group 1 and fades out too. A group at 0 does
 * not stop its voices.
 */
static void test_groups(void)
{
	s32 i;

	check("a group out of range refused",
	      audioMixSetGroupVolume(AUDIOMIX_GROUPS, 100) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoiceGroup(8, AUDIOMIX_GROUPS) == AUDIOMIX_ERROR_INVALID);
	check("voices put in groups", audioMixSetVoiceGroup(8, 1) == AUDIOMIX_OK &&
	      audioMixSetVoiceGroup(9, 2) == AUDIOMIX_OK);

	audioMixSetVoice(8, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
			 CHIME_BYTES, 200, 200, NULL);
	audioMixSetVoice(9, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 64, 64, NULL);
	audioMixSetVoiceLoop(9, 0, 0);
	printf("  ..   the chime fades out with its group, the tone plays on\n");
	usleep(200 * 1000);
	for (i = 255; i >= 0; i -= 5) {
		audioMixSetGroupVolume(1, i);
		usleep(16 * 1000);
	}
	check("a voice in a group at 0 plays on, silent",
	      audioMixVoiceStatus(8) == AUDIOMIX_VOICE_PLAYING);

	printf("  ..   the tone moves into the silent group and fades out\n");
	usleep(500 * 1000);
	check("a playing voice moved to another group", audioMixSetVoiceGroup(9, 1) == AUDIOMIX_OK);
	usleep(500 * 1000);
	check("and plays on in it", audioMixVoiceStatus(9) == AUDIOMIX_VOICE_PLAYING);

	audioMixStopVoice(8);
	audioMixStopVoice(9);
	wait_voices((1 << 8) | (1 << 9), 500);
	audioMixSetGroupVolume(1, AUDIOMIX_VOL_MAX);
	audioMixSetVoiceGroup(8, 0);
	audioMixSetVoiceGroup(9, 0);
}

/* tone_adpcm as a VAG file: its header, and flags that loop it from its first block to its last */
static void make_vag(void)
{
	u32 bytes = sizeof(tone_adpcm);

	memset(tone_vag, 0, 48);
	memcpy(tone_vag, "VAGp", 4);
	tone_vag[7] = 0x20;			/* version */
	tone_vag[12] = bytes >> 24; tone_vag[13] = bytes >> 16; tone_vag[14] = bytes >> 8; tone_vag[15] = bytes;
	tone_vag[17] = TONE_FREQ >> 16; tone_vag[18] = TONE_FREQ >> 8; tone_vag[19] = TONE_FREQ & 255;
	memcpy(tone_vag + 32, "tone", 4);
	memcpy(tone_vag + 48, tone_adpcm, bytes);
	tone_vag[48 + 1] = 4;							/* the loop's start */
	tone_vag[48 + bytes - 16 + 1] = 3;				/* its end, going back */
}

/* the tone as a VAG file: read, then played looping by its own flags for twice its length */
/*
 * chime_adpcm as a Vita VAG, interleaved by block (version 0x20001, 2 channels at byte 30, the
 * size of both), and as a VAGi interleaved in chunks of VAGI_CHUNK (the size of each)
 */
static void make_stereo_vags(void)
{
	u32 bytes = CHIME_ADPCM, ch = CHIME_UNITS * 16, b, c;

	memset(chime_vag, 0, 48);
	memcpy(chime_vag, "VAGp", 4);
	chime_vag[5] = 2; chime_vag[7] = 1;	/* 0x20001 */
	chime_vag[12] = bytes >> 24; chime_vag[13] = bytes >> 16; chime_vag[14] = bytes >> 8;
	chime_vag[15] = bytes;
	chime_vag[18] = AUDIOMIX_FREQ_48000 >> 8; chime_vag[19] = AUDIOMIX_FREQ_48000 & 255;
	chime_vag[30] = 2;
	memcpy(chime_vag + 32, "chime", 5);
	memcpy(chime_vag + 48, chime_adpcm, bytes);

	memset(chime_vagi, 0, sizeof(chime_vagi));
	memcpy(chime_vagi, "VAGi", 4);
	chime_vagi[8] = VAGI_CHUNK & 255; chime_vagi[9] = VAGI_CHUNK >> 8;	/* little-endian */
	chime_vagi[12] = ch >> 24; chime_vagi[13] = ch >> 16; chime_vagi[14] = ch >> 8; chime_vagi[15] = ch;
	chime_vagi[18] = AUDIOMIX_FREQ_48000 >> 8; chime_vagi[19] = AUDIOMIX_FREQ_48000 & 255;
	memcpy(chime_vagi + 32, "chime", 5);
	for (b = 0; b < CHIME_UNITS; b++)
		for (c = 0; c < 2; c++)
			memcpy(chime_vagi + 2048 + b * 16 / VAGI_CHUNK * VAGI_CHUNK * 2 + c * VAGI_CHUNK +
			       b * 16 % VAGI_CHUNK, chime_adpcm + 32 * b + 16 * c, 16);
}

/* the chime from stereo PS-ADPCM: as data, from a Vita VAG, from a VAGi re-interleaved */
static void test_adpcm_stereo(void)
{
	u32 sound_ms = CHIME_UNITS * 28 * 1000 / AUDIOMIX_FREQ_48000;
	audioMixVag info, conv;
	u64 t0;
	s32 ms;

	check("stereo PS-ADPCM of half a unit refused",
	      audioMixSetVoice(4, AUDIOMIX_FMT_ADPCM_STEREO, AUDIOMIX_FREQ_48000, 0, chime_adpcm, 16,
			       128, 128, NULL) == AUDIOMIX_ERROR_INVALID);
	t0 = sysGetSystemTime();
	audioMixSetVoice(4, AUDIOMIX_FMT_ADPCM_STEREO, AUDIOMIX_FREQ_48000, 0, chime_adpcm,
			 CHIME_ADPCM, 255, 255, NULL);
	usleep(100 * 1000);
	check_position("position of stereo PS-ADPCM", 4, AUDIOMIX_FREQ_48000, CHIME_UNITS * 28);
	/* from its start, the position check's time and all */
	ms = wait_voices(1 << 4, sound_ms * 2 + 500);
	if (ms >= 0)
		ms = (s32)((sysGetSystemTime() - t0) / 1000);
	report("the chime from stereo PS-ADPCM", ms, sound_ms);

	check("Vita VAG read: stereo, by block",
	      audioMixVagInfo(chime_vag, sizeof(chime_vag), &info) == AUDIOMIX_OK &&
	      info.channels == 2 && info.interleave == 16 &&
	      info.format == AUDIOMIX_FMT_ADPCM_STEREO && info.size == CHIME_ADPCM &&
	      info.freq == AUDIOMIX_FREQ_48000 && !strcmp(info.name, "chime") && info.loop_start < 0);
	check("Vita VAG played", audioMixSetVoiceVag(4, chime_vag, sizeof(chime_vag), 0, 255, 255) ==
	      AUDIOMIX_OK);
	ms = wait_voices(1 << 4, sound_ms * 2 + 500);
	report("the chime from a Vita VAG", ms, sound_ms);

	check("VAGi read: stereo, in chunks of 2 KB",
	      audioMixVagInfo(chime_vagi, sizeof(chime_vagi), &info) == AUDIOMIX_OK &&
	      info.channels == 2 && info.interleave == VAGI_CHUNK && info.size == CHIME_ADPCM);
	check("VAGi not played as it is",
	      audioMixSetVoiceVagInfo(4, &info, 0, 255, 255) == AUDIOMIX_ERROR_INVALID);
	check("VAGi re-interleaved by block, as the data",
	      audioMixVagInterleave(&info, chime_conv, sizeof(chime_conv), &conv) == AUDIOMIX_OK &&
	      conv.interleave == 16 && conv.size == CHIME_ADPCM &&
	      !memcmp(chime_conv, chime_adpcm, CHIME_ADPCM));
	check("VAGi played", audioMixSetVoiceVagInfo(4, &conv, 0, 255, 255) == AUDIOMIX_OK);
	ms = wait_voices(1 << 4, sound_ms * 2 + 500);
	report("the chime from a VAGi", ms, sound_ms);
}

static void test_vag(void)
{
	u32 tone_ms = ADPCM_BLOCKS * 28 * 1000 / TONE_FREQ;
	audioMixVag info;
	s32 ms;

	check("VAG read: its rate, name, size and loop",
	      audioMixVagInfo(tone_vag, sizeof(tone_vag), &info) == AUDIOMIX_OK &&
	      info.freq == TONE_FREQ && !strcmp(info.name, "tone") &&
	      info.size == (s32)sizeof(tone_adpcm) && info.loop_start == 0 &&
	      info.loop_end == ADPCM_BLOCKS * 28);
	check("not a VAG refused", audioMixVagInfo(tone_adpcm, sizeof(tone_adpcm), &info) ==
	      AUDIOMIX_ERROR_INVALID);
	check("VAG played", audioMixSetVoiceVag(5, tone_vag, sizeof(tone_vag), 0, 128, 128) ==
	      AUDIOMIX_OK);
	usleep(tone_ms * 2 * 1000);
	check("VAG loops by its flags", audioMixVoiceStatus(5) == AUDIOMIX_VOICE_PLAYING);
	audioMixStopVoice(5);
	ms = wait_voices(1 << 5, 500);
	check("VAG stopped", ms >= 0);
}

/* the tone from PS-ADPCM, and what audiomix does not take of it */
static void test_adpcm(void)
{
	u32 tone_ms = ADPCM_BLOCKS * 28 * 1000 / TONE_FREQ;
	s32 ms;

	check("PS-ADPCM not 16-byte aligned refused",
	      audioMixSetVoice(4, AUDIOMIX_FMT_ADPCM, TONE_FREQ, 0, tone_adpcm + 8,
			       sizeof(tone_adpcm) - 16, 128, 128, NULL) == AUDIOMIX_ERROR_INVALID);
	audioMixSetVoice(4, AUDIOMIX_FMT_ADPCM, TONE_FREQ, 0, tone_adpcm, sizeof(tone_adpcm),
			 128, 128, NULL);
	check("PS-ADPCM loop off a block's start refused",
	      audioMixSetVoiceLoop(4, 10, 280) == AUDIOMIX_ERROR_INVALID);
	ms = wait_voices(1 << 4, tone_ms * 2 + 500);
	report("the tone from PS-ADPCM", ms, tone_ms);
}

/* the tone, looped, for 2 s, of which the last faded out by the master volume, then let go */
static void test_loop(void)
{
	s32 ms, i;

	audioMixSetVoice(3, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 128, 128, NULL);
	check("loop the whole buffer", audioMixSetVoiceLoop(3, 0, 0) == AUDIOMIX_OK);
	usleep(1000 * 1000);
	for (i = 255; i >= 0; i -= 5) {
		audioMixSetMasterVolume(i);
		usleep(20 * 1000);
	}
	check("still playing after twice its length",
	      audioMixVoiceStatus(3) == AUDIOMIX_VOICE_PLAYING);

	/* let go of the loop: it plays out what is left of its buffer, at most 1 s */
	audioMixSetMasterVolume(AUDIOMIX_VOL_MAX);
	check("end the loop", audioMixSetVoiceLoop(3, -1, 0) == AUDIOMIX_OK);
	ms = wait_voices(1 << 3, 1500);
	if (ms < 0)
		printf("  FAIL the loop's voice still plays 1500 ms after it ended\n");
	else
		printf("  ok   played out %d ms after the loop ended\n", ms);
}

/* a looped chord paused, resumed and stopped: each change fades over a block, without a click */
/* the highest of the recorded blocks' peaks from a to b */
static float rec_peak(u32 a, u32 b)
{
	float p = 0.0f;

	for (; a <= b && a < tap_rec_n; a++)
		if (tap_rec_peak[a] > p)
			p = tap_rec_peak[a];
	return p;
}

/*
 * Volume envelopes, measured through the tap block by block: the tone at full volume on L,
 * 0.2441, rises from silence in 100 ms, decays in 200 ms to half, holds, and once released falls
 * 10 times lower each 100 ms, then stops: its release of 300 ms is from full to -60 dB, so from
 * half, 6 dB down, it takes 270 ms. A pluck with a sustain of 0
 * stops by itself; a release without a release time stops at once.
 */
static void test_envelope(void)
{
	char line[160];
	u32 i, first = 0, last = 0, found = 0;
	float att, sus_lo = 1.0f, sus_hi = 0.0f, r1, r2;
	s32 ms;

	check("envelope settings out of range refused",
	      audioMixSetVoiceEnvelope(12, -1, 0, 255, 0) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoiceEnvelope(12, 0, AUDIOMIX_ENV_TIME_MAX + 1, 255, 0) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoiceEnvelope(12, 0, 0, 256, 0) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoiceEnvelope(AUDIOMIX_VOICES, 0, 0, 255, 0) == AUDIOMIX_ERROR_INVALID);

	tap_count = tap_gaps = tap_bad = 0;
	tap_channels = 2;
	audioMixSetTap(tap, &tap_tag);

	printf("  ..   the tone through an envelope: up in 100 ms, down to half in 200 ms, held, released\n");
	audioMixSetVoiceEnvelope(12, 100, 200, 128, 300);
	tap_rec_n = 0;
	tap_rec = 1;
	audioMixSetVoice(12, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 255, 0, NULL);
	audioMixSetVoiceLoop(12, 0, 0);
	usleep(700 * 1000);
	audioMixReleaseVoice(12);
	ms = wait_voices(1 << 12, 1000);
	usleep(50 * 1000);
	tap_rec = 0;

	for (i = 0; i < tap_rec_n; i++)
		if (tap_rec_peak[i] > 0.0f) {
			if (!found)
				first = i;
			found = 1;
			last = i;
		}
	att = rec_peak(first + 16, first + 19);
	for (i = first + 80; found && i <= first + 110; i++) {
		if (tap_rec_peak[i] < sus_lo)
			sus_lo = tap_rec_peak[i];
		if (tap_rec_peak[i] > sus_hi)
			sus_hi = tap_rec_peak[i];
	}
	snprintf(line, sizeof(line), "attack: from %.4f in its first block to %.4f after 100 ms", 
		 found ? tap_rec_peak[first] : 0.0f, att);
	check(line, found && tap_rec_peak[first] < 0.02f && att > 0.22f);
	snprintf(line, sizeof(line), "sustain: %.4f to %.4f, of 0.1225", sus_lo, sus_hi);
	check(line, found && sus_lo > 0.118f && sus_hi < 0.127f);
	r1 = found && last >= 38 ? tap_rec_peak[last - 38] : 0.0f;
	r2 = found && last >= 19 ? tap_rec_peak[last - 19] : 0.0f;
	snprintf(line, sizeof(line), "release: %.4f, 100 ms on %.4f, stopped %d ms after the call, "
		 "of 270, %u ms after the start", r1, r2, ms, (last - first) * 16 / 3);
	check(line, found && r2 > 0.0f && r1 / r2 > 5.0f && r1 / r2 < 20.0f && ms >= 250 && ms <= 310 &&
	      last - first >= 180 && last - first <= 198 && !tap_bad);

	printf("  ..   a chord of three plucks, each decaying to silence in 400 ms\n");
	for (i = 0; i < 3; i++) {
		static const s32 num[3] = { 4, 5, 6 };

		audioMixSetVoiceEnvelope(12 + i, 5, 400, 0, 0);
		audioMixSetVoice(12 + i, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ * num[i] / 4, 0, tone,
				 sizeof(tone), 160, 160, NULL);
		audioMixSetVoiceLoop(12 + i, 0, 0);
		usleep(150 * 1000);
	}
	ms = wait_voices(7 << 12, 1000);
	snprintf(line, sizeof(line), "plucks with a sustain of 0 stopped by themselves, the last %d ms "
		 "after its start", ms + 150);
	check(line, ms >= 0 && ms + 150 >= 380 && ms + 150 <= 480);

	audioMixSetVoiceEnvelope(12, 0, 0, 255, 0);
	audioMixSetVoice(12, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 128, 128, NULL);
	audioMixSetVoiceLoop(12, 0, 0);
	usleep(100 * 1000);
	audioMixReleaseVoice(12);
	ms = wait_voices(1 << 12, 500);
	snprintf(line, sizeof(line), "released without a release time: stopped in %d ms", ms);
	check(line, ms >= 0 && ms <= 30);

	for (i = 0; i < 3; i++)
		audioMixSetVoiceEnvelope(12 + i, 0, 0, 255, 0);
	audioMixSetTap(NULL, NULL);
}

/* the peaks on L and R after 100 ms, over 300 ms */
static void measure(void)
{
	usleep(100 * 1000);
	tap_peak_l = tap_peak_r = 0.0f;
	usleep(300 * 1000);
}

/*
 * 3D in stereo, measured through the tap: the tone, 0.2441 at full volume, 10 to the right with
 * near 1 is at 0.1 of it, all on R by sqrt(2), L under -80 dB; with the listener turned to face it, on both at
 * 0.1. At 100, the far end, at 0.01, then muffled there to 1 kHz: an octave above, the tone is
 * through two one-pole stages at about a quarter. Then a tone flying past, for the ear.
 */
static void test_3d(void)
{
	char line[128];
	float l, r, open;
	s32 i;

	check("3D settings out of range refused",
	      audioMixSetVoice3DRange(12, 0.0f, 10.0f, 0) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoice3DRange(12, 5.0f, 5.0f, 0) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoice3DRange(12, 1.0f, 100.0f, AUDIOMIX_3D_CUTOFF_MAX + 1) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetListener(NAN, 0.0f, 0.0f, 0.0f) == AUDIOMIX_ERROR_INVALID &&
	      audioMixSetVoice3D(12, 0.0f, INFINITY, 0.0f) == AUDIOMIX_ERROR_INVALID);

	tap_count = tap_gaps = tap_bad = 0;
	tap_channels = 2;
	audioMixSetTap(tap, &tap_tag);

	/* placed before it is set: it starts there */
	audioMixSetVoice3D(12, 10.0f, 0.0f, 0.0f);
	audioMixSetVoice(12, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 255, 255, NULL);
	audioMixSetVoiceLoop(12, 0, 0);
	measure();
	snprintf(line, sizeof(line), "in 3D, 10 to the right: L %.4f R %.4f, of 0 and 0.0345",
		 tap_peak_l, tap_peak_r);
	check(line, tap_peak_l < 1.0e-4f && tap_peak_r > 0.0335f && tap_peak_r < 0.0355f);

	audioMixSetListener(0.0f, 0.0f, 0.0f, 90.0f);
	measure();
	snprintf(line, sizeof(line), "the listener turned to face it: L %.4f R %.4f, of 0.0244",
		 tap_peak_l, tap_peak_r);
	check(line, tap_peak_l > 0.0237f && tap_peak_l < 0.0251f && tap_peak_r > 0.0237f &&
	      tap_peak_r < 0.0251f);

	audioMixSetVoiceFreq(12, TONE_FREQ * 4);
	audioMixSetVoice3D(12, 100.0f, 0.0f, 0.0f);
	measure();
	open = tap_peak_l;
	audioMixSetVoice3DRange(12, 1.0f, 100.0f, 1000);
	measure();
	l = tap_peak_l;
	snprintf(line, sizeof(line), "at 100, the tone at 1760 Hz: %.5f of 0.00244, muffled to 1 kHz "
		 "%.5f, %.2f of it", open, l, open > 0.0f ? l / open : 0.0f);
	check(line, open > 0.0023f && open < 0.0026f && l / open > 0.2f && l / open < 0.3f);
	audioMixStopVoice(12);
	wait_voices(1 << 12, 500);

	printf("  ..   a tone flying past from left to right, 3 ahead, muffled when far\n");
	audioMixSetListener(0.0f, 0.0f, 0.0f, 0.0f);
	audioMixSetVoice3DRange(12, 2.0f, 40.0f, 2000);
	audioMixSetVoice3D(12, -40.0f, 0.0f, 3.0f);
	audioMixSetVoice(12, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 255, 255, NULL);
	audioMixSetVoiceLoop(12, 0, 0);
	l = r = 0.0f;
	for (i = 0; i <= 150; i++) {
		audioMixSetVoice3D(12, -40.0f + (float)i * 80.0f / 150.0f, 0.0f, 3.0f);
		if (i == 75) {
			tap_peak_l = tap_peak_r = 0.0f;
		}
		if (i == 80) {
			l = tap_peak_l;
			r = tap_peak_r;
		}
		usleep(20 * 1000);
	}
	snprintf(line, sizeof(line), "passing in front: L %.4f R %.4f, louder than far off", l, r);
	check(line, l > 0.1f && r > 0.1f && !tap_bad);
	audioMixStopVoice(12);
	wait_voices(1 << 12, 500);

	audioMixSetVoice3DRange(12, 1.0f, 100.0f, 0);
	audioMixSetVoicePan(12, 0, 60);
	audioMixSetTap(NULL, NULL);
}

static void test_pause_stop(void)
{
	audioMixSetVoice(4, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
					 CHIME_BYTES / 4, 255, 255, NULL);
	audioMixSetVoiceLoop(4, 1200, 0);
	usleep(500 * 1000);
	audioMixPauseVoice(4, 1);
	check("paused", audioMixVoiceStatus(4) == AUDIOMIX_VOICE_PAUSED);
	usleep(500 * 1000);
	audioMixPauseVoice(4, 0);
	check("playing again", audioMixVoiceStatus(4) == AUDIOMIX_VOICE_PLAYING);
	usleep(500 * 1000);
	audioMixStopVoice(4);
	check("stopped, and free at once", audioMixVoiceStatus(4) == AUDIOMIX_VOICE_UNUSED &&
	      audioMixSetVoice(4, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone) / 4,
			       96, 96, NULL) == AUDIOMIX_OK);
	wait_voices(1 << 4, 1000);
	check("a voice with a callback cannot loop",
	      audioMixSetVoice(5, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
			       CHUNK_BYTES, 0, 0, stream_cb) == AUDIOMIX_OK &&
	      audioMixSetVoiceLoop(5, 0, 0) == AUDIOMIX_ERROR_INVALID);
	audioMixStopVoice(5);
}

/* eight chimes at full volume, a little apart: far too loud, limited and then clipped */
static void test_loud(void)
{
	u32 v, pass;

	for (pass = 0; pass < 2; pass++) {
		printf("  ..   eight chimes at once, %s\n",
		       pass ? "clipped: listen for distortion" : "limited: loud, but clean");
		audioMixSetLimiter(!pass);
		for (v = 8; v < 16; v++)
			audioMixSetVoice(v, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000 + 300 * (v - 8),
					 (v - 8) * 15, (const u8 *)chime, CHIME_BYTES, 255, 255, NULL);
		wait_voices(0xff00, 3000);
	}
	audioMixSetLimiter(1);
}

/* a load for the SPU: voices playing in a loop, quietly */
struct load {
	const char *what;
	u32 voices;
	s32 format;
	s32 freq;
	s32 loop_end;			/* frames looped from the start, 0: the whole buffer */
	s32 limiter;
	s32 interp;				/* AUDIOMIX_INTERP_* */
	s32 cutoff;				/* each voice's low-pass, 0: none */
	s32 send;				/* each voice's send to the reverb, which is on: 0, off */
};

#define CUBIC	AUDIOMIX_INTERP_CUBIC
#define LINEAR	AUDIOMIX_INTERP_LINEAR

static const struct load loads[] = {
	{ "no voice", 0, 0, 0, 0, 1, CUBIC },
	{ "1 voice, stereo 16-bit, 48 kHz", 1, AUDIOMIX_FMT_STEREO_16BIT, 48000, 0, 1, CUBIC },
	{ "1 voice, stereo 16-bit, 44.1 kHz", 1, AUDIOMIX_FMT_STEREO_16BIT, 44100, 0, 1, CUBIC },
	{ "16 voices, stereo 16-bit, 44.1 kHz", 16, AUDIOMIX_FMT_STEREO_16BIT, 44100, 0, 1, CUBIC },
	{ "16 voices, stereo 16-bit, 44.1 kHz, linear", 16, AUDIOMIX_FMT_STEREO_16BIT, 44100, 0, 1,
	  LINEAR },
	{ "16 voices, stereo 16-bit, 44.1 kHz, no limiter", 16, AUDIOMIX_FMT_STEREO_16BIT, 44100, 0, 0,
	  CUBIC },
	{ "16 voices, mono 16-bit, 22.05 kHz", 16, AUDIOMIX_FMT_MONO_16BIT, 22050, 0, 1, CUBIC },
	{ "16 voices, mono 8-bit, 22.05 kHz", 16, AUDIOMIX_FMT_MONO_8BIT, 22050, 0, 1, CUBIC },
	{ "16 voices, PS-ADPCM, 22.05 kHz", 16, AUDIOMIX_FMT_ADPCM, 22050, 0, 1, CUBIC },
	{ "16 voices, PS-ADPCM, 44.1 kHz", 16, AUDIOMIX_FMT_ADPCM, 44100, 0, 1, CUBIC },
	{ "16 voices, stereo PS-ADPCM, 44.1 kHz", 16, AUDIOMIX_FMT_ADPCM_STEREO, 44100, 0, 1, CUBIC },
	{ "16 voices, stereo 16-bit, 44.1 kHz, low-pass", 16, AUDIOMIX_FMT_STEREO_16BIT, 44100, 0, 1,
	  CUBIC, 2000 },
	{ "no voice, reverb on", 0, 0, 0, 0, 1, CUBIC, 0, 255 },
	{ "16 voices, stereo 16-bit, 44.1 kHz, reverb sends", 16, AUDIOMIX_FMT_STEREO_16BIT, 44100, 0,
	  1, CUBIC, 0, 128 },
	{ "16 voices, stereo 16-bit, 144 kHz", 16, AUDIOMIX_FMT_STEREO_16BIT, 144000, 0, 1, CUBIC },
	{ "16 voices, stereo 16-bit, 144 kHz, linear", 16, AUDIOMIX_FMT_STEREO_16BIT, 144000, 0, 1,
	  LINEAR },
	{ "16 voices, mono 16-bit, 44.1 kHz, loops of 37 frames", 16, AUDIOMIX_FMT_MONO_16BIT,
	  44100, 37, 1, CUBIC },
};

static const struct load loads_surround[] = {
	{ "no voice", 0, 0, 0, 0, 1, CUBIC },
	{ "16 voices, stereo 16-bit, 44.1 kHz", 16, AUDIOMIX_FMT_STEREO_16BIT, 44100, 0, 1, CUBIC },
	{ "16 voices, mono 16-bit, 22.05 kHz", 16, AUDIOMIX_FMT_MONO_16BIT, 22050, 0, 1, CUBIC },
	{ "16 voices, stereo 16-bit, 44.1 kHz, low-pass", 16, AUDIOMIX_FMT_STEREO_16BIT, 44100, 0, 1,
	  CUBIC, 2000 },
	{ "16 voices, stereo 16-bit, 44.1 kHz, reverb sends", 16, AUDIOMIX_FMT_STEREO_16BIT, 44100, 0,
	  1, CUBIC, 0, 128 },
};

/* each load for 600 ms: the mix job's time on the SPU, against the 5333 us of a block */
static void time_jobs(const struct load *loads, u32 n, s32 pan)
{
	audioMixStats st;
	u32 i, v;

	printf("  ..   SPU time of a mix job, average and longest:\n");
	for (i = 0; i < n; i++) {
		const struct load *l = &loads[i];

		audioMixSetLimiter(l->limiter);
		audioMixSetInterpolation(l->interp);
		audioMixSetReverb(l->send ? 128 : 0, 128, 64);
		for (v = 0; v < l->voices; v++) {
			const void *data = l->format == AUDIOMIX_FMT_STEREO_16BIT ? (const void *)chime :
					   l->format == AUDIOMIX_FMT_MONO_16BIT ? (const void *)tone :
					   l->format == AUDIOMIX_FMT_ADPCM ? (const void *)tone_adpcm :
					   l->format == AUDIOMIX_FMT_ADPCM_STEREO ? (const void *)chime_adpcm :
					   (const void *)tone8;
			s32 size = l->format == AUDIOMIX_FMT_STEREO_16BIT ? (s32)CHIME_BYTES :
				   l->format == AUDIOMIX_FMT_MONO_16BIT ? (s32)sizeof(tone) :
				   l->format == AUDIOMIX_FMT_ADPCM ? (s32)sizeof(tone_adpcm) :
				   l->format == AUDIOMIX_FMT_ADPCM_STEREO ? (s32)CHIME_ADPCM :
				   (s32)sizeof(tone8);

			/* apart in rate, so that the voices do not all step alike */
			audioMixSetVoice(v, l->format, l->freq - 7 * v, 0, data, size, 12, 12, NULL);
			audioMixSetVoiceLoop(v, 0, l->loop_end);
			if (l->cutoff)
				audioMixSetVoiceFilter(v, l->cutoff);
			if (l->send)
				audioMixSetVoiceReverb(v, l->send);
			if (pan)
				audioMixSetVoicePan(v, (s32)v * 360 / 16, 60);
		}
		usleep(50 * 1000);
		audioMixGetStats(&st, 1);
		usleep(600 * 1000);
		audioMixGetStats(&st, 0);
		printf("       %-52s %5u.%u us %5u.%u us  %4.1f%% of a block\n", l->what,
		       st.avg_ns / 1000, st.avg_ns / 100 % 10, st.max_ns / 1000, st.max_ns / 100 % 10,
		       st.max_ns / 53333.3f);
		for (v = 0; v < l->voices; v++)
			audioMixStopVoice(v);
		wait_voices(0xffff, 1000);
	}
	audioMixSetLimiter(1);
	audioMixSetInterpolation(AUDIOMIX_INTERP_CUBIC);
	audioMixSetReverb(0, 0, 0);
}

/*
 * Surround, audiomix started anew for speakers: the tone walked round them, one speaker at a
 * time, each checked through the tap to be on its channel alone; then turned round the listener
 * in 4 s; the chime unplaced on the front L and R alone; the chime in the reverb, which rings on
 * every channel but C and LFE (in 5.1, and the back pair).
 */
struct spot {
	s32 angle;
	u32 ch;
	const char *name;
};

static const struct spot spots_7_1[] = {
	{ 0, 2, "centre" }, { 30, 1, "front right" }, { 90, 5, "right side" },
	{ 150, 7, "right back" }, { 210, 6, "left back" }, { 270, 4, "left side" },
	{ 330, 0, "front left" },
};

static const struct spot spots_5_1[] = {
	{ 0, 2, "centre" }, { 30, 1, "front right" }, { 110, 5, "right surround" },
	{ 250, 4, "left surround" }, { 330, 0, "front left" },
};

static void test_surround(s32 speakers)
{
	const char *name = speakers == AUDIOMIX_SPEAKERS_7_1 ? "7.1" : "5.1";
	const struct spot *spots = speakers == AUDIOMIX_SPEAKERS_7_1 ? spots_7_1 : spots_5_1;
	u32 n = speakers == AUDIOMIX_SPEAKERS_7_1 ? 7 : 5;
	u32 chime_ms = CHIME_BYTES / 4 * 1000 / AUDIOMIX_FREQ_48000;
	char line[128];
	u32 i, c, ok;

	printf("  ..   audiomix again, in %s\n", name);
	ok = audioMixSetSpeakers(speakers) == AUDIOMIX_OK && audioMixInit() == AUDIOMIX_OK;
	snprintf(line, sizeof(line), "started in %s", name);
	check(line, ok);
	if (!ok)
		return;
	tap_count = tap_gaps = tap_bad = 0;
	tap_channels = 8;
	check("tap set, 8 channels", audioMixSetTap(tap, &tap_tag) == AUDIOMIX_OK);

	/* the tone at full volume, both its channels at one speaker: 2 * 8000 / 32768 there */
	audioMixSetVoice(0, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 255, 255, NULL);
	audioMixSetVoiceLoop(0, 0, 0);
	for (i = 0; i < n; i++) {
		float other = 0.0f;

		audioMixSetVoicePan(0, spots[i].angle, 0);
		usleep(100 * 1000);
		clear_peaks();
		usleep(800 * 1000);
		for (c = 0; c < 8; c++)
			if (c != spots[i].ch && tap_peak[c] > other)
				other = tap_peak[c];
		snprintf(line, sizeof(line), "the tone at %d degrees, %s: channel %u peaks at %.4f of "
			 "0.4883, the others at %.4f", spots[i].angle, spots[i].name, spots[i].ch,
			 tap_peak[spots[i].ch], other);
		check(line, tap_peak[spots[i].ch] > 0.48f && tap_peak[spots[i].ch] < 0.50f &&
		      other == 0.0f);
	}

	printf("  ..   the tone turned round the listener in 4 s, from the centre to the right\n");
	clear_peaks();
	for (i = 0; i <= 72; i++) {
		audioMixSetVoicePan(0, (s32)i * 5, 0);
		usleep(55 * 1000);
	}
	for (c = 0, ok = 1; c < 8; c++)
		ok = ok && (c == 3 || (speakers == AUDIOMIX_SPEAKERS_5_1 && c >= 6) ?
			    tap_peak[c] == 0.0f : tap_peak[c] > 0.3f);
	check("it went through every speaker, and nothing to LFE", ok);
	audioMixStopVoice(0);
	wait_voices(1 << 0, 500);
	/* the tap of the block the tone faded out in runs after the voice is seen to end */
	usleep(50 * 1000);

	printf("  ..   the chime, not placed: front left and right\n");
	clear_peaks();
	audioMixSetVoice(0, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
			 CHIME_BYTES, 255, 255, NULL);
	wait_voices(1 << 0, chime_ms * 2 + 500);
	for (c = 2, ok = tap_peak[0] > 0.1f && tap_peak[1] > 0.1f; c < 8; c++)
		ok = ok && tap_peak[c] == 0.0f;
	snprintf(line, sizeof(line), "on channels 0 and 1 alone: L %.4f R %.4f C %.4f LFE %.4f "
		 "Ls %.4f Rs %.4f Lb %.4f Rb %.4f", tap_peak[0], tap_peak[1], tap_peak[2], tap_peak[3],
		 tap_peak[4], tap_peak[5], tap_peak[6], tap_peak[7]);
	check(line, ok);

	printf("  ..   the chime behind, in a large room\n");
	audioMixSetReverb(160, 200, 80);
	usleep(100 * 1000);
	audioMixSetVoice(0, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
			 CHIME_BYTES, 255, 255, NULL);
	audioMixSetVoicePan(0, 180, 90);
	audioMixSetVoiceReverb(0, 255);
	wait_voices(1 << 0, chime_ms * 2 + 500);
	clear_peaks();
	usleep(1000 * 1000);
	for (c = 0, ok = 1; c < 8; c++)
		ok = ok && ((c == 2 || c == 3 || (speakers == AUDIOMIX_SPEAKERS_5_1 && c >= 6)) ?
			    tap_peak[c] == 0.0f : tap_peak[c] > 0.0005f);
	snprintf(line, sizeof(line), "its tail on L %.4f R %.4f Ls %.4f Rs %.4f Lb %.4f Rb %.4f, "
		 "none on C or LFE", tap_peak[0], tap_peak[1], tap_peak[4], tap_peak[5], tap_peak[6],
		 tap_peak[7]);
	check(line, ok);
	audioMixSetReverb(0, 0, 0);
	usleep(100 * 1000);

	/*
	 * In 3D, 10 behind the listener, near 1: the tone's two channels between the back pair, or
	 * in 5.1 the surround pair, each at 2 * 0.2441 * 0.7071 * 0.1; then the listener turned
	 * round, the tone ahead, on C at 2 * 0.2441 * 0.1. The others under -80 dB: a direction
	 * from a place is a little off in float, which leaves about 1e-7 on a speaker beside.
	 */
	printf("  ..   the tone in 3D, behind the listener, then ahead as it turns round\n");
	audioMixSetVoice3D(0, 0.0f, 0.0f, -10.0f);
	audioMixSetVoice(0, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 0, tone, sizeof(tone), 255, 255, NULL);
	audioMixSetVoiceLoop(0, 0, 0);
	for (i = 0; i < 2; i++) {
		u32 a = i ? 2 : speakers == AUDIOMIX_SPEAKERS_7_1 ? 6 : 4, b = i ? 2 : a + 1;
		float want = i ? 0.0488f : 0.0345f, other = 0.0f;

		if (i)
			audioMixSetListener(0.0f, 0.0f, 0.0f, 180.0f);
		usleep(100 * 1000);
		clear_peaks();
		usleep(300 * 1000);
		for (c = 0; c < 8; c++)
			if (c != a && c != b && tap_peak[c] > other)
				other = tap_peak[c];
		if (i)
			snprintf(line, sizeof(line), "turned round, ahead: channel %u at %.4f of %.4f, the "
				 "others at %.4f", a, tap_peak[a], want, other);
		else
			snprintf(line, sizeof(line), "10 behind: channels %u and %u at %.4f and %.4f of %.4f, "
				 "the others at %.4f", a, b, tap_peak[a], tap_peak[b], want, other);
		check(line, tap_peak[a] > want * 0.97f && tap_peak[a] < want * 1.03f &&
		      tap_peak[b] > want * 0.97f && tap_peak[b] < want * 1.03f && other < 1.0e-4f);
	}
	audioMixStopVoice(0);
	wait_voices(1 << 0, 500);
	usleep(50 * 1000);

	check("tap: blocks without a gap, 8 channels each", !tap_gaps && !tap_bad && tap_count > 500);
	audioMixSetTap(NULL, NULL);

	time_jobs(loads_surround, sizeof(loads_surround) / sizeof(loads_surround[0]), 1);
	printf("  ..   %u blocks played before they were mixed\n", audioMixUnderruns());
	audioMixEnd();
	audioMixSetSpeakers(AUDIOMIX_SPEAKERS_STEREO);
}

int main(int argc, char *argv[])
{
	u32 sound_ms = CHIME_BYTES / 4 * 1000 / 48000;
	u32 i;
	s32 ms;

	printf("audiomix: start\n");

	make_chime();
	for (i = 0; i < TONE_FREQ; i++) {
		tone[i] = (s16)(sinf(2.0f * (float)M_PI * TONE_HZ * i / TONE_FREQ) * 8000.0f);
		tone8[i] = (s8)(tone[i] >> 8);
	}
	encode_adpcm(tone_adpcm, 16, tone, 1, TONE_FREQ);
	make_vag();
	encode_adpcm(chime_adpcm, 32, chime, 2, CHIME_FRAMES);
	encode_adpcm(chime_adpcm + 16, 32, chime + 1, 2, CHIME_FRAMES);
	make_stereo_vags();

	if (audioMixInit() != AUDIOMIX_OK) {
		printf("  FAIL audioMixInit\n");
		return 1;
	}

	/* one buffer */
	audioMixSetVoice(0, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
		    CHIME_BYTES, 255, 255, NULL);
	ms = wait_voices(1 << 0, sound_ms * 2 + 500);
	report("one buffer", ms, sound_ms);

	/* the same sound in chunks through the callback, and a tone at half the rate */
	stream_pos = CHUNK_BYTES;
	stream_chunks = 1;
	audioMixSetVoice(1, AUDIOMIX_FMT_STEREO_16BIT, AUDIOMIX_FREQ_48000, 0, (const u8 *)chime,
					 CHUNK_BYTES, 255, 255, stream_cb);
	audioMixSetVoice(2, AUDIOMIX_FMT_MONO_16BIT, TONE_FREQ, 250, tone, sizeof(tone), 96, 96, NULL);
	ms = wait_voices((1 << 1) | (1 << 2), sound_ms * 2 + 500);
	report("streamed in chunks, with a tone", ms, sound_ms);
	if (stream_pos != CHIME_BYTES)
		printf("  FAIL streamed %u of %u bytes\n", stream_pos, CHIME_BYTES);
	else
		printf("  ok   streamed %u chunks\n", stream_chunks);

	test_loop();
	test_pause_stop();
	test_loud();
	test_adpcm();
	test_vag();
	test_adpcm_stereo();
	test_position();
	test_hold();
	test_groups();
	test_markers();
	test_filter();
	test_reverb();
	test_tap();
	test_envelope();
	test_3d();
	time_jobs(loads, sizeof(loads) / sizeof(loads[0]), 0);

	printf("  ..   %u blocks played before they were mixed\n", audioMixUnderruns());

	audioMixEnd();

	check("speakers out of range refused", audioMixSetSpeakers(4) == AUDIOMIX_ERROR_INVALID);
	test_surround(AUDIOMIX_SPEAKERS_7_1);
	test_surround(AUDIOMIX_SPEAKERS_5_1);
	printf("audiomix: end\n");
	return 0;
}
