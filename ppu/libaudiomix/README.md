# libaudiomix

A mixer of 16 voices into the PS3's audio port, where the mixing runs on an SPU: one short
libspumars job per block of the audio port. It began as a port of the old ps3soundlib
(`xp_data_save/ps3dev/source/ps3soundlib`), which ran a raw SPU that polled the audio port in an
endless loop.

## How it works

The audio port plays a ring of 8 blocks of 256 stereo float samples, 5.3 ms each. libaudiomix's
thread wakes on the port's notify event and keeps the 2 blocks after the one playing mixed. For
each it submits one **mix job** (`spu/source/mix.c`):

| Job input | What it is |
|---|---|
| entry 0 | the voice state of all 16 voices, 1 KB (`struct mix_voice_state` in `source/audiomix_job.h`) |
| then, per playing voice | the sample frames the block steps over, and one more to interpolate with: the tail of the voice's buffer and the head of its next one, as up to 2 entries |

The host works out which frames those are (`mix_plan()`), so the job does no DMA of its own.
For each voice it converts the frames to float pairs in its scratch, with one SPU shuffle per
output vector for any format and alignment, then resamples them two output frames per vector.
The place of each output frame is worked out from the start of the block, so no frame waits for
the one before. At 48 kHz from a whole frame it adds the frames as they are. It mixes into its
2 KB output, which it puts straight into the port's ring slot, and puts the voice state back,
advanced by one block.

Only one mix job is in flight: each takes the voice state the one before left. Between two jobs
the thread owns the voice state. It applies what the user's calls asked for, which they leave in
a request table under a mutex, and runs the voices' callbacks.

An SPU is busy for one job per 5.3 ms, and is free for other workloads of the MARS context in
between.

## API

`<audiomix/audiomix.h>`:

| Call | What it does |
|---|---|
| `audioMixInit()` | starts libaudiomix in a MARS context of its own, on one SPU |
| `audioMixInitMars(mars)` | starts it in the caller's MARS context, beside its tasks and job queues |
| `audioMixEnd()` | stops everything and frees it |
| `audioMixSetVoice(voice, format, freq, delay, data, size, vol_l, vol_r, cb)` | plays a buffer on a voice; with a callback the voice streams |
| `audioMixQueueBuffer(voice, data, size)` | the buffer a streaming voice plays after the current one, gapless; call it from the callback |
| `audioMixStopVoice`, `audioMixPauseVoice`, `audioMixSetVoiceVolume`, `audioMixSetVoiceFreq`, `audioMixVoiceStatus` | as named |
| `audioMixUnderruns()` | blocks the port played before libaudiomix had mixed them |

Formats are `AUDIOMIX_FMT_MONO_8BIT`, `AUDIOMIX_FMT_STEREO_8BIT`, `AUDIOMIX_FMT_MONO_16BIT` and
`AUDIOMIX_FMT_STEREO_16BIT`; rates from `AUDIOMIX_FREQ_MIN` to `AUDIOMIX_FREQ_MAX` (144 kHz);
volumes from 0 to 255. Calls return `AUDIOMIX_OK`, `AUDIOMIX_BUSY` or a negative `AUDIOMIX_ERROR_*`.

The callback runs on libaudiomix's thread before each block for as long as its voice has no next
buffer queued.

## Differences to ps3soundlib

- The names: `snd*` became `audioMix*`, `SND_*` and `VOICE_*` became `AUDIOMIX_*`, `soundlib.h`
  became `<audiomix/audiomix.h>`.
- Mixing is plain addition, clamped to -1..1. ps3soundlib mixed with a non-linear formula whose
  result depended on the order of the voices.
- Resampling is linear interpolation with a 16.16 step, the same at every rate. ps3soundlib
  interpolated only below 48 kHz, and in its own way.
- Voice 16 is refused: ps3soundlib checked `voice > MAX_SND_VOICES` and wrote past its array.

## Limits

- Sample data must lie below 4 GB (always, on the PS3), stay unchanged until it was played, and
  16-bit data must be 2-byte aligned. 16-bit samples are big-endian.
- A buffer of a streaming voice should hold at least one block's worth of frames: 256 at 48 kHz,
  768 at 144 kHz. A block reads from the current and the next buffer only, so a shorter buffer
  leaves silence where the one after it would go.

## Layout

| Path | What it holds |
|---|---|
| `../include/audiomix/audiomix.h` | the API, the one header a program needs (in `ppu/include`) |
| `source/` | the library: `audiomix.c`, and `audiomix_job.h`, which it shares with the mix job |
| `spu/` | the mix job; built into the library as `audiomix_job.bin` |
| `lib/libaudiomix.a` | the library, once built |

## Building and running

libaudiomix is part of PSL1GHT's build, in `ppu/libaudiomix`: `make` and `make install` at the top
of PSL1GHT build it with the other `ppu/` libraries, and install `libaudiomix.a` into
`$(PSL1GHT)/ppu/lib` and, with the other `ppu/include` headers, `audiomix/audiomix.h` into
`$(PSL1GHT)/ppu/include`. It builds from the headers of the PSL1GHT tree (libspumars' from
`common/`), so it needs no installed PSL1GHT, but it does need the `spu_rules` with the job
queue's `%.job` rule, which `make install-ctrl` installs. On its own:

```
make                    # lib/libaudiomix.a
make install            # libaudiomix.a into $(PSL1GHT)/ppu/lib
```

A program includes `<audiomix/audiomix.h>` and links

```
-laudiomix -lspumarsjq -lspumars -laudio -lrt -llv2 -lm
```

in that order. The mix job is inside the library, so a program has no SPU file of its own to
build.

The sample, `samples/audio/audiomixtest`, builds against the installed library like PSL1GHT's
other samples. It makes its own sounds: it plays a stereo chime of three notes, then the same
chime streamed in 8 KB chunks through a callback beside a 440 Hz tone at 24 kHz. It prints how
long each took and how many blocks underran.

## Not done yet

- Run on hardware.
- Looping voices (ps3soundlib's `VOICE_INFINITE`, which nothing set).
