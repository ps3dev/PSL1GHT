/*
 * Plays through what audiomix does: one buffer on a voice, the same sound streamed in chunks
 * through a voice's callback, and a resampled mono tone beside it; a looped tone, faded by the
 * master volume; a voice paused, resumed and stopped; and eight chimes at once, too loud, first
 * through the limiter and then clipped without it. The sounds are made here: a chime of three
 * notes in stereo, and a sine tone of a whole number of periods, so that it loops smoothly.
 */

#include <stdio.h>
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

int main(int argc, char *argv[])
{
	u32 sound_ms = CHIME_BYTES / 4 * 1000 / 48000;
	u32 i;
	s32 ms;

	printf("audiomix: start\n");

	make_chime();
	for (i = 0; i < TONE_FREQ; i++)
		tone[i] = (s16)(sinf(2.0f * (float)M_PI * TONE_HZ * i / TONE_FREQ) * 8000.0f);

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

	printf("  ..   %u blocks played before they were mixed\n", audioMixUnderruns());

	audioMixEnd();
	printf("audiomix: end\n");
	return 0;
}
