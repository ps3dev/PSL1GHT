# libaudiomix

A mixer of 16 voices into the PS3's audio port, where the mixing runs on an SPU: one short
libspumars job per block of the audio port. It began as a port of the old ps3soundlib, which
ran a raw SPU that polled the audio port in an endless loop.

## How it works

The audio port plays a ring of 8 blocks of 256 frames of float samples, stereo or, for 5.1 and
7.1, 8 channels, 5.3 ms each. libaudiomix's
thread wakes on the port's notify event and keeps the 2 blocks after the one playing mixed. For
each it submits one **mix job** (`spu/source/mix.c`):

| Job input | What it is |
|---|---|
| entry 0 | the state of all 16 voices and the master volume and limiter, 2.1 KB, or 4.1 KB with the pans of a surround mix (`struct mix_state` in `source/audiomix_job.h`) |
| then, per playing voice | the sample frames the block steps over, and those to interpolate with: the tail of the voice's buffer and the head of its next one, or of its loop, as up to 2 entries; for PS-ADPCM the whole 16-byte blocks that hold them |

The host works out which frames those are (`mix_plan()`), so the job does no DMA of its own.
For each voice it converts the frames to float pairs in its scratch, with one SPU shuffle per
output vector for any format and alignment, then resamples them two output frames per vector,
by cubic (Catmull-Rom) interpolation or, if set, linear. Cubic interpolation needs the frame
before the voice's position, which the voice state keeps from the block before, as the buffer
it came from may already be refilled. The place of each output frame is worked out from the start of the block, so no frame waits for
the one before. At 48 kHz from a whole frame it adds the frames as they are. A loop shorter than
the block needs is loaded once and joined on after itself as often as it takes.

PS-ADPCM, as in VAG files, the job decodes in place of the conversion, frame by frame: each
sample depends on the two before it, so the voice state keeps the decoder's last two samples and
the voice's frame within its 28-frame block. The decoder goes on across a buffer's end into the
next buffer, and across a loop's end into its start, as the PS1 and PS2 do; a short loop is
decoded once more for each time round, as each time starts from other samples. Stereo PS-ADPCM
comes in units of 32 bytes, a block of L, then one of R: the job decodes L into one half of its
scratch and R into the other, each with its own two samples kept, then pairs them.

The reverb is a feedback delay network: 8 delay lines of 25 to 37 ms at 48 kHz, mixed into
each other through a Hadamard matrix, each with a gain from the decay time and a 2-tap filter
that damps the highs. Every delay is longer than a block, so a block reads only what earlier
blocks wrote, and nothing within a block waits for the sample before: it runs on 4 samples at a
time. The lines live in main memory, each written twice in a row so that the window a block
reads is one piece. The window of each line comes in as one more input entry, and the job puts
the 256 samples it wrote back into both copies. The voices' sends add into a stereo bus, whose L
feeds the even lines and R the odd ones; the even lines come out on L and the odd ones on R.

For 5.1 and 7.1 the job resamples a voice as for stereo, with its volume and low-pass, and takes
its send there, then pans its L and R into the 8 channels, L, R, C, LFE, Ls, Rs, Lb, Rb, with a
gain for each, 16 in all, that slides over the block as volumes do. The host works the gains out
from the angle and spread `audioMixSetVoicePan()` was given: each of the voice's two channels sits
between the two speakers nearest it on a ring, C at 0 degrees, R at 30, Rs at 110 (5.1) or 90
(7.1), Rb at 150 (7.1), and the left side mirrored, at constant power between them. The reverb's
lines come out on the front pair two each, and on the surround pair the other four, or in 7.1
two on the sides and two on the backs. Nothing goes to LFE. In stereo the same call pans by the
voice's volumes.

For every format, the job mixes into its 2 KB output, 8 KB for surround, which it puts straight into the port's ring
slot, and puts the state back, advanced by one block.

Volumes slide linearly over a block, from where the block before left them, so a change of
volume does not click. A voice belongs to one of 4 groups, each with a volume of its own: its
slide goes from its volume times its group's at the block's start to its target times its
group's target, so a change of group volume, or a move to another group, slides too. Stopping
and pausing a voice fade it out over its last block, and resuming fades it back in. A voice's
volume envelope is the thread's: before each job it moves each envelope on by the frames its
voice plays in the block and sets the volume the voice slides to, so an envelope costs the SPU
nothing, and its levels move once a block, 5.3 ms, sliding in between. A voice in 3D is
placed by the calls that move it or the listener: its direction becomes its pan, its distance a
gain on it and, if asked, the cutoff of its low-pass, so 3D too costs the SPU nothing but that
low-pass. After the voices, the job applies the master volume, which slides the same way, and
limits the mix:

- The **limiter** takes a gain from the block's peak. Where the peak needs a lower gain, the
  gain drops within the first quarter of the block; otherwise it recovers a tenth of the way
  to 1 per block, about 50 ms.
- Above 0.9 a soft knee bends the samples towards 1 without reaching it. It is as steep as the
  samples below 0.9 where it starts, so it does not clip what the gain let through.
- Below 0.9, with nothing too loud, the limiter leaves the mix exactly as it is.
- Without the limiter, the mix is clamped to -1..1.

Only one mix job is in flight: each takes the voice state the one before left. Between two jobs
the thread owns the voice state. It applies what the user's calls asked for, which they leave in
a request table under a mutex, and runs the voices' callbacks.

An SPU is busy for one job per 5.3 ms, and is free for other workloads of the MARS context in
between. Measured on a PS3, a job takes about 4 us, plus per voice at 44.1 kHz about 7.0 us with
cubic interpolation and 5.8 us with linear: 16 voices at 44.1 kHz take 116 us with cubic, 2% of a
block, and 96 us with linear. At 144 kHz 16 voices take 211 us, 254 us at most, with cubic, and
192 us with linear. 16 voices of PS-ADPCM take 104 us at 22.05 kHz, 11 us more than 16-bit mono,
and 133 us at 44.1 kHz: decoding costs about 20 to 30 cycles a sample. 16 voices of stereo
PS-ADPCM take 188 us at 44.1 kHz, 72 us more than 16-bit stereo. A low-pass adds about 1.6 us a
voice: 16 filtered voices at 44.1 kHz take 141 us. The reverb takes 3.9 us a block, and each
voice that sends to it about 1.3 us more: 16 at 44.1 kHz take 140 us. A surround mix adds about
9 us a block and 1 us a voice: 16 voices at 44.1 kHz take 140 us, with a low-pass 173 us, with
reverb sends 165 us. That is the job's own time.
The DMA around it adds little: the module loads the inputs, 16 KB for 16 voices at 44.1 kHz, in
about 3 us, and 50 KB at 144 kHz in at most 8.5 us; small inputs cost about 0.1 us per entry of
the list. The put of the 2 KB block takes 0.2 us. (The loads were timed by a measuring build that
repeats the module's list once more in the job.)

## API

`<audiomix/audiomix.h>`:

| Call | What it does |
|---|---|
| `audioMixInit()` | starts libaudiomix in a MARS context of its own, on one SPU; calls `sysSpuInitialize(6, 0)` first, so a program that wants other values calls it before |
| `audioMixInitMars(mars)` | starts it in the caller's MARS context, beside its tasks and job queues |
| `audioMixSetSpeakers(speakers)` | mixes for `AUDIOMIX_SPEAKERS_STEREO`, `_5_1` or `_7_1` from the next init on; 5.1 and 7.1 open an 8-channel port |
| `audioMixEnd()` | stops everything and frees it |
| `audioMixSetVoice(voice, format, freq, delay, data, size, vol_l, vol_r, cb)` | plays a buffer on a voice after `delay` ms, up to a day; with a callback the voice streams |
| `audioMixQueueBuffer(voice, data, size)` | the buffer a streaming voice plays after the current one, gapless; call it from the callback |
| `audioMixVagInfo(vag, size, info)` | reads a VAG file in memory: its PS-ADPCM, rate and name, and the size and loop its blocks' flags give |
| `audioMixVagInterleave(info, buf, buf_size, out)` | copies a stereo VAG interleaved in chunks larger than a block, such as a "VAGi", into `buf` interleaved by block |
| `audioMixSetVoiceVagInfo(voice, info, delay, vol_l, vol_r)` | plays what `audioMixVagInfo()` or `audioMixVagInterleave()` found, looped where its flags say |
| `audioMixSetVoiceVag(voice, vag, size, delay, vol_l, vol_r)` | plays a VAG file on a voice, looped where its flags say |
| `audioMixSetVoiceLoop(voice, loop_start, loop_end)` | loops frames `loop_start` to `loop_end - 1` of a voice's buffer (`loop_end` 0: to its end); `loop_start` below 0 ends the loop, and the voice plays out the rest of its buffer |
| `audioMixStopVoice(voice)` | fades the voice out over one block; the voice is free at once, and a sound set on it starts once the fade is over, a block later |
| `audioMixPauseVoice(voice, pause)` | fades the voice out and holds it, or fades it back in |
| `audioMixSetVoiceVolume`, `audioMixSetVoiceFreq`, `audioMixVoiceStatus` | as named; a new volume slides in over one block |
| `audioMixVoicePosition(voice)` | the frame the voice has got to in the buffer it plays (a streaming voice's current one), as of the last block mixed, which is heard 11 to 16 ms later |
| `audioMixSetVoiceFilter(voice, cutoff)` | a low-pass at `cutoff` Hz (-6 dB there, 12 dB an octave above, no resonance), sliding as volumes do; 0 takes it off, as does `audioMixSetVoice()` |
| `audioMixSetReverb(level, room, damping)` | the reverb, each 0 to 255: how loud it comes back (0: off), how long it rings (0.3 to 8 s), how fast its highs die away; allocates its 128 KB on first use |
| `audioMixSetVoiceReverb(voice, send)` | how much of a voice goes to the reverb, 0 to 255, after its volume, group and low-pass; slides as volumes do; `audioMixSetVoice()` sets it to 0 |
| `audioMixSetVoicePan(voice, angle, spread)` | places a voice around the listener: angle in degrees, 0 ahead, 90 to the right, 180 behind; its L at `angle - spread / 2` and its R at `angle + spread / 2`; unplaced, or at 0 and 60, it plays from the front L and R; in stereo it pans by the side of the angle; slides as volumes do; `audioMixSetVoice()` resets it |
| `audioMixSetVoiceEnvelope(voice, attack, decay, sustain, release)` | a volume envelope: up from silence in `attack` ms, down to `sustain` (0 to 255) in `decay` ms, held until released, then down to silence in `release` ms and stopped; decay and release are exponential, their times from full to -60 dB, so a release from a lower level takes less; a sustain of 0 stops the voice once it decayed; kept for the sounds set on the voice later; 0, 0, 255, 0 is none |
| `audioMixSetListener(x, y, z, yaw)` | where the listener is for the voices in 3D: x to its right, y up, z ahead at yaw 0; yaw in degrees turns it to the right |
| `audioMixSetVoice3D(voice, x, y, z)` | puts a voice in 3D: placed round the listener by its direction in the horizontal, through the pan, and turned down by its distance; kept for the sounds set on the voice later; `audioMixSetVoicePan()` takes it out of 3D |
| `audioMixSetVoice3DRange(voice, near, far, far_cutoff)` | full volume within `near`, then `near / distance`, held from `far` on; with `far_cutoff` Hz, up to 20,000, muffled through the low-pass from 20 kHz at `near` down to it at `far`; at the start 1, 100, 0 |
| `audioMixReleaseVoice(voice)` | lets a voice's envelope go into its release, as a note's key is let go; without a release time, a stop |
| `audioMixSetTap(cb, arg)` | runs `cb(samples, frames, channels, number, arg)` with each block once it is mixed, 11 to 16 ms before it is heard: 256 float frames of 2 or 8 channels after the master volume and limiter, as the port plays them, valid during the call; for recording, metering or showing the output |
| `audioMixSetVoiceMarker(voice, frame, cb)` | runs `cb(voice, frame)` each time the voice passes a frame of its buffer: once, each time round a loop, in each streamed buffer; on audiomix's thread, 11 to 16 ms before the frame is heard |
| `audioMixHold()`, `audioMixRelease()` | hold back the calls between them, then apply them in the same block: voices set in between start together, to the sample |
| `audioMixSetGroupVolume(group, volume)` | the volume of one of 4 groups of voices, such as music, effects and speech; a voice is heard at its volume times its group's |
| `audioMixSetVoiceGroup(voice, group)` | puts a voice in a group (all start in group 0); kept for the voices set on that number later; a playing voice slides to its volume in the new group |
| `audioMixSetMasterVolume(volume)` | the volume of the whole mix, 0 to 255 |
| `audioMixSetLimiter(on)` | the limiter on (from the start) or off, when the mix is clamped |
| `audioMixSetInterpolation(mode)` | `AUDIOMIX_INTERP_CUBIC` (from the start) or `AUDIOMIX_INTERP_LINEAR`, for every voice |
| `audioMixUnderruns()` | blocks the port played before libaudiomix had mixed them |
| `audioMixGetStats(stats, reset)` | the mix jobs' own SPU time: count, last, average and longest, in ns |

Formats are `AUDIOMIX_FMT_MONO_8BIT`, `AUDIOMIX_FMT_STEREO_8BIT`, `AUDIOMIX_FMT_MONO_16BIT`,
`AUDIOMIX_FMT_STEREO_16BIT`, `AUDIOMIX_FMT_ADPCM`, mono PS-ADPCM (a VAG file's data after its
48-byte header), at about a quarter of the size of 16-bit mono, and `AUDIOMIX_FMT_ADPCM_STEREO`,
stereo PS-ADPCM interleaved by block, as Vita and PS4 VAG files hold it; rates from `AUDIOMIX_FREQ_MIN` to `AUDIOMIX_FREQ_MAX` (144 kHz);
volumes from 0 to 255. Calls return `AUDIOMIX_OK`, `AUDIOMIX_BUSY` or a negative `AUDIOMIX_ERROR_*`.

The callback runs on libaudiomix's thread before each block for as long as its voice has no next
buffer queued.

## Differences to ps3soundlib

- The names: `snd*` became `audioMix*`, `SND_*` and `VOICE_*` became `AUDIOMIX_*`, `soundlib.h`
  became `<audiomix/audiomix.h>`.
- Mixing is plain addition, then limited (or clamped) as a whole. ps3soundlib mixed with a
  non-linear formula whose result depended on the order of the voices.
- Volume changes, stops and pauses fade over a block. In ps3soundlib they were instant, and
  could click.
- Looping is set by `audioMixSetVoiceLoop()` on any part of a buffer. ps3soundlib had
  `VOICE_INFINITE`, which nothing set.
- Resampling is cubic (Catmull-Rom) or linear interpolation with a 16.16 step, the same at
  every rate. ps3soundlib interpolated only below 48 kHz, and in its own way.
- PS-ADPCM plays as it is, decoded on the SPU. ps3soundlib played PCM only.
- Voice 16 is refused: ps3soundlib checked `voice > MAX_SND_VOICES` and wrote past its array.

## Limits

- Sample data must lie below 4 GB (always, on the PS3), stay unchanged until it was played, and
  16-bit data must be 2-byte aligned. 16-bit samples are big-endian.
- A buffer of a streaming voice should hold at least one block's worth of frames: 256 at 48 kHz,
  768 at 144 kHz. A block reads from the current and the next buffer only, so a shorter buffer
  leaves silence where the one after it would go. A loop has no such limit: one frame is enough.
- While `audioMixHold()` holds the calls, a streaming voice's callback cannot queue its next
  buffer either: a hold should last less than what is left of the buffers it plays.
- Only a voice without a callback loops. Ending a loop takes effect from the next block on,
  at most 5.3 ms later.
- A voice stopped and then set again before its fade was mixed is cut, not faded.
- PS-ADPCM data must be 16-byte aligned, a buffer is cut to whole 16-byte blocks (32-byte units
  in stereo), and a loop starts and ends at a block's first frame, a multiple of 28. The flags in the
  blocks, for loops and ends, are not read by the mix job: `audioMixVagInfo()` and
  `audioMixSetVoiceVag()` turn them into the size to play and a loop. A block with the end flag
  ends the sound; with the repeat flag too it loops back to the last block flagged as a loop's
  start, or to the sound's start. A silent block that loops onto itself, as encoders end a sound,
  ends it before that block, in stereo where it is silent in both channels. `audioMixVagInfo()`
  reads mono "VAGp" files, stereo "VAGp" files of version 0x20001 or 0x30000 (Vita, PS4) with 2
  channels at byte 30, and "VAGi" files, stereo in chunks of the size at byte 8. Stereo
  interleaved in larger chunks than a block, as in "VAGi" files, plays only once
  `audioMixVagInterleave()` has copied it into a buffer interleaved by block. Other stereo VAG
  layouts, which games define each in their own way, are not recognised: their files read as mono.

## Layout

| Path | What it holds |
|---|---|
| `../include/audiomix/audiomix.h` | the API, the one header a program needs (in `ppu/include`) |
| `source/` | the library: `audiomix.c`, `vag.c`, and `audiomix_job.h`, which it shares with the mix job |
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
other samples. It makes its own sounds, a stereo chime of three notes and a 440 Hz tone at
24 kHz, and plays through:

- the chime, then the same chime streamed in 8 KB chunks through a callback beside the tone;
- the tone looped and faded out by the master volume, then let go to play out;
- a looped chord paused, resumed and stopped;
- eight chimes at once, far too loud: first through the limiter, then clipped without it, to
  hear the difference;
- the tone again, encoded to PS-ADPCM by the sample, with the data and the loops audiomix refuses
  for it, then from a VAG file whose flags loop it;
- the chime encoded to stereo PS-ADPCM, played as data, from a Vita VAG, and from a VAGi
  re-interleaved by block;
- voices' positions against the clock, in one buffer, a loop, PS-ADPCM and streamed chunks, and
  two voices set 30 ms apart under `audioMixHold()`, which start together;
- the chime and the tone in two groups: the chime's group fades out while the tone plays on, then
  the tone moves into the silent group;
- markers: half way through the tone, each time round its loop, and in each streamed chunk;
- the chime through a low-pass swept from 400 Hz to 16 kHz and back, and the tone filtered at
  200 Hz while it plays;
- the chime dry, then in a large room with its tail ringing on, and the tone sent to the reverb
  more and more, then in a small bright room, then with the reverb turned off;
- the output tap: its blocks counted against the clock, silence where nothing plays, and the
  tone on L alone measured by its peak on each side, then stopped and set again at once, fading
  out before the new sound starts;
- the tone through a volume envelope, measured block by block through the tap as it rises,
  decays, holds and is released, then a chord of three plucks that decay to silence and stop by
  themselves;
- the tone in 3D, to the right, then with the listener turned to face it, then far off and
  muffled, each measured through the tap, and flying past from left to right;
- with the speakers set to 7.1, then 5.1: the tone walked round the speakers, each named as it
  plays and measured on its channel alone, then turned round the listener in 4 s; the chime
  unplaced on the front pair alone, then placed behind in a large room, its tail on every
  speaker but C and LFE; the tone in 3D behind the listener, then ahead as the listener turns.

It prints ok or FAIL for each check, and how many blocks underran. Last it times the mix job
under loads from no voice to 16 voices at 144 kHz, and for surround under some of them.
