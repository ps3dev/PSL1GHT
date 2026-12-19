/*
 * audiomix on the MARS job queue.
 *
 * A thread of audiomix's own wakes on every block the audio port plays and keeps the LEAD blocks
 * after it mixed: for each it submits one mix job (spu/source/mix.c), which puts the block straight
 * into the port's ring. Only one mix job is in flight at a time, as each takes the voice state the
 * one before left: the thread waits for it before it makes the next. Between two jobs the thread
 * owns the voice state: it applies what the user's calls asked for and runs the voices' callbacks.
 *
 * The user's calls never touch the state: they leave requests in host[], master and limiter,
 * under snd_lock, and read shadow[], the voice state as of the last block. While audioMixHold()
 * holds them, the thread mixes on but leaves the requests, so that those made in the meantime
 * take effect together, in the same block.
 *
 * Volumes slide over a block, so that no change of one clicks: a voice's to the volume its last
 * call set, and the master volume. Stopping or pausing a voice fades it out over one block first.
 */

#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/event_queue.h>
#include <sys/mutex.h>
#include <sys/spu.h>
#include <sys/systime.h>
#include <sys/thread.h>

#include <audio/audio.h>

#include <mars/context.h>
#include <mars/jq.h>

#include <audiomix/audiomix.h>
#include "audiomix_job.h"

#if AUDIOMIX_VOICES != MIX_VOICES || AUDIOMIX_GROUPS != MIX_GROUPS
#error "audiomix.h and audiomix_job.h count the voices or the groups differently"
#endif

/* the mix job's ELF, which the Makefile makes into audiomix_job.c */
extern const unsigned char audiomix_job_elf[];
extern const unsigned int audiomix_job_elf_size;

#define THREAD_PRIO			100
#define THREAD_STACKSIZE	16384

#define LEAD				2		/* blocks mixed ahead of the one the port plays */
#define WAKE_TIMEOUT		(20 * 1000)

/* requests of the user's calls, applied before the next block */
#define REQ_SET				0x01
#define REQ_QUEUE			0x02
#define REQ_STOP			0x04
#define REQ_PAUSE			0x08
#define REQ_VOLUME			0x10
#define REQ_FREQ			0x20
#define REQ_LOOP			0x40
#define REQ_GROUP			0x80
#define REQ_FILTER			0x100
#define REQ_SEND			0x200
#define REQ_PAN				0x400
#define REQ_ENVELOPE		0x800
#define REQ_RELEASE			0x1000

/*
 * A voice's volume envelope, per frame at 48 kHz: the attack's rise, 0 for none; the decay's
 * factor, which takes the level to the sustain's, 0 at once; the release's factor, 0 at once.
 * None: attack 0, sustain 1, release 0.
 */
struct envelope {
	float inc;
	float kd;
	float sus;
	float kr;
};

enum { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

/* below this level, -60 dB, a release or a decay to 0 has ended: the voice stops */
#define ENV_END				0.001f

struct voice_host {
	u32 req;					/* REQ_* */
	struct mix_voice_state set;	/* REQ_SET: the voice from its start */
	audioMixCallback set_cb;
	u32 queue_start;			/* REQ_QUEUE */
	u32 queue_end;
	u32 pause;					/* REQ_PAUSE */
	float vol_l;				/* REQ_VOLUME: the calls' volume, times the pan's in stereo */
	float vol_r;
	float user_l;				/* the volume of the calls, before the pan's */
	float user_r;
	float pan_l;				/* in stereo, the pan's volume of L and R, 1 for none */
	float pan_r;
	float pan[16];				/* REQ_PAN, in surround: the voice's mix_pan, gl and gr */
	u32 step;					/* REQ_FREQ */
	u32 loop_start;				/* REQ_LOOP: loop_end 0 ends the loop */
	u32 loop_end;
	u32 group;					/* the voice's group, kept from one audioMixSetVoice() to the next */
	float filt_k;				/* its low-pass's k, 0 for none: see audiomix_job.h */
	float dist_k;				/* the k of its muffling by distance, in 3D: the higher k is used */
	float send;					/* what of it goes to the reverb, 0 to 1 */
	u32 buf_start;				/* the buffer of audioMixSetVoice(), for its loop */
	u32 buf_end;
	audioMixCallback cb;		/* of the voice as it plays: audiomix's thread only */

	/* where the buffer the voice plays starts, for its position: the thread's, under snd_lock */
	u32 cur_start;				/* in the state */
	u32 next_start;				/* of the buffer queued after it in the state */
	u32 shadow_start;			/* cur_start as of shadow[] */

	s32 marker;					/* the frame its marker callback runs at, -1: none */
	audioMixMarkerCallback marker_cb;

	/* the envelope, kept from one audioMixSetVoice() to the next: the thread's, under snd_lock */
	struct envelope env_req;	/* REQ_ENVELOPE */
	struct envelope env;
	u32 env_phase;				/* ENV_*, of the sound playing */
	float env_level;			/* its level, 0 to 1, as of the end of the block in the state */

	/* in 3D: its place, kept from one audioMixSetVoice() to the next, and its range */
	u32 is3d;
	float pos[3];
	float near;
	float far;
	float far_cutoff;			/* Hz at far, 0: not muffled */
};

/* where the listener is, and where it faces: yaw in degrees, 0 facing +z, 90 facing +x */
static float listener[4];

static struct mix_state state __attribute__((aligned(128)));
static struct mix_voice_state shadow[MIX_VOICES];
static struct voice_host host[MIX_VOICES];
static float master;			/* the master volume of the calls */
static void *rev_mem;			/* the reverb's lines, MIX_REV_BYTES, from its first use on */
static float rev_wet;			/* the reverb's level of the calls, 0: off */
static float rev_g[MIX_REV_LINES];
static float rev_damp;
static float group_vol[MIX_GROUPS];	/* the groups' volumes of the calls */
static u32 limiter;
static u32 speakers = AUDIOMIX_SPEAKERS_STEREO;	/* of audioMixSetSpeakers(), for the next init */
static u32 out_flags;			/* MIX_G_SURROUND and MIX_G_BACK, from the speakers at init */
static u32 linear;				/* AUDIOMIX_INTERP_LINEAR */
static struct mix_job job;

static audioPortConfig config __attribute__((aligned(128)));
static u32 port_num;
static sys_event_queue_t snd_queue;
static sys_ipc_key_t snd_key;

static struct mars_context *mars;
/* the context of audioMixInit(), destroyed by audioMixEnd() */
static struct mars_context *mars_own;
static struct mars_jq_id jq;
static u64 program;
static u64 fence;

static sys_mutex_t snd_lock;
static sys_ppu_thread_t thread_id;
static volatile u32 running;
static u32 inited;
static u32 in_flight;
static u32 in_flight_slot;		/* the port's block the job in flight mixes */
static u32 next_slot;
static volatile u32 underruns;
static u32 held;				/* audioMixHold() calls not released: requests wait */
static u32 markers_passed;		/* voices whose marker the last job passed: their callbacks run */
static s32 marker_frame[MIX_VOICES];
static audioMixMarkerCallback marker_cb[MIX_VOICES];

/* the output tap: the calls set it under snd_lock, the thread takes it under the lock */
static audioMixTapCallback tap_cb;
static void *tap_arg;
static u64 tap_blocks;			/* blocks mixed since audioMixInit() */
static volatile u32 tap_busy;	/* the thread runs a tap it took */
static audioMixTapCallback tap_now;
static void *tap_now_arg;
static u32 tap_slot;

/* the mix jobs' own times, in decrementer ticks: under snd_lock */
static u32 stat_jobs;
static u32 stat_last;
static u32 stat_max;
static u64 stat_sum;

static inline u32 ea32(const void *p)
{
	return (u32)(u64)p;
}

static void lock(void)
{
	sysMutexLock(snd_lock, 0);
}

static void unlock(void)
{
	sysMutexUnlock(snd_lock);
}

/* the voice fades out in its next block, then stops; paused, it stops at once */
static void stop_voice(struct voice_host *h, struct mix_voice_state *vs)
{
	if ((vs->flags & (MIX_VS_ON | MIX_VS_PAUSED)) == MIX_VS_ON)
		vs->flags = (vs->flags & ~(MIX_VS_DOUBLEBUFFER | MIX_VS_PAUSING)) | MIX_VS_STOPPING;
	else
		vs->flags = 0;
	vs->next_start = vs->next_end = 0;
	h->cb = NULL;
}

static inline int env_none(const struct envelope *e)
{
	return e->inc == 0.0f && e->sus == 1.0f && e->kr == 0.0f;
}

/* the envelope's level n frames on */
static float env_advance(struct voice_host *h, u32 n)
{
	const struct envelope *e = &h->env;
	float lv = h->env_level;

	if (h->env_phase == ENV_ATTACK) {
		float need = e->inc > 0.0f ? (1.0f - lv) / e->inc : 0.0f;

		/* need is a whole number of frames but for rounding */
		if ((float)n + 0.5f < need) {
			lv += (float)n * e->inc;
			n = 0;
		} else {
			n -= (u32)(need + 0.5f) < n ? (u32)(need + 0.5f) : n;
			lv = 1.0f;
			h->env_phase = ENV_DECAY;
		}
	}
	if (h->env_phase == ENV_DECAY && n) {
		lv = e->sus + (lv - e->sus) * powf(e->kd, (float)n);
		if (fabsf(lv - e->sus) < 1.0e-4f) {
			lv = e->sus;
			h->env_phase = ENV_SUSTAIN;
		}
	}
	if (h->env_phase == ENV_RELEASE)
		lv *= powf(e->kr, (float)n);
	h->env_level = lv;
	return lv;
}

/*
 * The envelopes into the volumes the job slides to over the next block, each moved on by the
 * frames its voice plays in it: audiomix's thread, snd_lock held. A voice that has released, or
 * decayed to a sustain of 0, stops.
 */
static void run_envelopes(void)
{
	u32 v;

	for (v = 0; v < MIX_VOICES; v++) {
		struct voice_host *h = &host[v];
		struct mix_voice_state *vs = &state.voice[v];
		float lv = h->env_level;

		if (h->env_phase == ENV_OFF || (vs->flags & (MIX_VS_ON | MIX_VS_STOPPING)) != MIX_VS_ON)
			continue;
		if (!(vs->flags & (MIX_VS_PAUSED | MIX_VS_PAUSING)) && vs->delay < MIX_BLOCK_SAMPLES) {
			lv = env_advance(h, MIX_BLOCK_SAMPLES - vs->delay);
			if (lv < ENV_END && h->env_phase != ENV_ATTACK &&
			    (h->env_phase == ENV_RELEASE || h->env.sus == 0.0f)) {
				stop_voice(h, vs);
				continue;
			}
		}
		vs->tgt_l = h->user_l * h->pan_l * lv;
		vs->tgt_r = h->user_r * h->pan_r * lv;
	}
}

/* the requests of the user's calls, into the voice state: audiomix's thread, snd_lock held */
static void apply_requests(void)
{
	u32 v, wait = 0;

	/*
	 * A voice set while its sound still plays, after audioMixStopVoice(), fades that sound out
	 * in this block, and starts the new one in the next. The other voices set now wait with
	 * it, so that those set under audioMixHold() still start together.
	 */
	for (v = 0; v < MIX_VOICES; v++)
		if ((host[v].req & REQ_SET) && (state.voice[v].flags & (MIX_VS_ON | MIX_VS_PAUSED)) == MIX_VS_ON)
			wait = 1;

	for (v = 0; v < MIX_VOICES; v++) {
		struct voice_host *h = &host[v];
		struct mix_voice_state *vs = &state.voice[v];
		u32 req = h->req;

		if (wait && (req & REQ_SET)) {
			/* the requests stay for the next block; the sound playing stops, as asked */
			if ((vs->flags & (MIX_VS_ON | MIX_VS_PAUSED | MIX_VS_STOPPING)) == MIX_VS_ON)
				stop_voice(h, vs);
			h->cb = NULL;
			continue;
		}

		h->req = 0;

		/* the envelope's new times, for the sound set now, or from here on of the one playing */
		if (req & REQ_ENVELOPE) {
			h->env = h->env_req;
			if (!(req & REQ_SET) && (vs->flags & MIX_VS_ON) && h->env_phase != ENV_RELEASE) {
				if (env_none(&h->env)) {
					h->env_phase = ENV_OFF;
					vs->tgt_l = h->user_l * h->pan_l;
					vs->tgt_r = h->user_r * h->pan_r;
				} else if (h->env_phase == ENV_OFF || h->env_phase == ENV_SUSTAIN) {
					if (h->env_phase == ENV_OFF)
						h->env_level = 1.0f;
					h->env_phase = ENV_DECAY;
				}
			}
		}

		/* one more block, in which it fades out: without a callback or a next buffer */
		if (req & REQ_STOP)
			stop_voice(h, vs);

		if (req & REQ_SET) {
			*vs = h->set;
			h->cb = h->set_cb;
			h->cur_start = vs->pos;
			/* it starts where it is placed */
			memcpy(state.pan[v].gl, h->pan, sizeof(h->pan));
			memcpy(state.pan[v].gl_tgt, h->pan, sizeof(h->pan));
			/* with an attack it starts from silence */
			h->env_phase = env_none(&h->env) ? ENV_OFF : ENV_ATTACK;
			h->env_level = h->env.inc > 0.0f ? 0.0f : 1.0f;
			if (h->env.inc > 0.0f)
				vs->vol_l = vs->vol_r = vs->tgt_l = vs->tgt_r = 0.0f;
		}

		if (req & REQ_QUEUE) {
			if (vs->flags & MIX_VS_ON) {
				vs->next_start = h->queue_start;
				vs->next_end = h->queue_end;
				h->next_start = h->queue_start;
			} else if (vs->flags & MIX_VS_DOUBLEBUFFER) {
				/* it ran out before the buffer came: it goes on from the new one */
				vs->flags = MIX_VS_ON | MIX_VS_DOUBLEBUFFER;
				vs->pos = h->queue_start;
				h->cur_start = h->queue_start;
				vs->end = h->queue_end;
				vs->next_start = vs->next_end = 0;
				vs->frac = 0;
				vs->delay = 0;
				vs->prev_l = vs->prev_r = 0.0f;
				vs->sub = 0;
				vs->hist1 = vs->hist2 = vs->hist1_r = vs->hist2_r = 0;
			}
		}

		if (req & REQ_PAUSE) {
			if (!h->pause) {
				/* from the volume the pause faded it to: 0, or where it was if it had no block */
				vs->flags &= ~(MIX_VS_PAUSED | MIX_VS_PAUSING);
			} else if (req & REQ_SET) {
				/* not heard yet: paused at once, to fade in when it goes on */
				vs->flags |= MIX_VS_PAUSED;
				vs->vol_l = vs->vol_r = 0.0f;
			} else if ((vs->flags & (MIX_VS_ON | MIX_VS_PAUSED | MIX_VS_STOPPING)) == MIX_VS_ON) {
				vs->flags |= MIX_VS_PAUSING;
			}
		}

		if (req & REQ_VOLUME) {
			vs->tgt_l = h->vol_l;
			vs->tgt_r = h->vol_r;
		}

		if (req & REQ_FREQ)
			vs->step = h->step;

		/* the job slides it from its volume in the group it was in to that in this one */
		if (req & REQ_GROUP)
			vs->group = h->group;

		/* the job slides the low-pass to it over the block */
		if (req & REQ_FILTER)
			vs->filt_tgt = h->filt_k > h->dist_k ? h->filt_k : h->dist_k;

		if (req & REQ_SEND)
			vs->send_tgt = h->send;

		/* the job slides the pan to it over the block */
		if (req & REQ_PAN)
			memcpy(state.pan[v].gl_tgt, h->pan, sizeof(h->pan));

		if ((req & REQ_LOOP) && (vs->flags & MIX_VS_ON) && !(vs->flags & MIX_VS_DOUBLEBUFFER)) {
			/* a voice already past the loop's end plays on to its end */
			if (h->loop_end && vs->pos < h->loop_end) {
				vs->flags |= MIX_VS_LOOP;
				vs->loop_start = h->loop_start;
				vs->loop_end = h->loop_end;
			} else {
				vs->flags &= ~MIX_VS_LOOP;
			}
		}

		/* the release from its level, or without one a stop */
		if ((req & REQ_RELEASE) && (vs->flags & (MIX_VS_ON | MIX_VS_STOPPING)) == MIX_VS_ON) {
			if (h->env.kr == 0.0f) {
				stop_voice(h, vs);
			} else {
				if (h->env_phase == ENV_OFF)
					h->env_level = 1.0f;
				h->env_phase = ENV_RELEASE;
			}
		}
	}
}

/* asks the voices that play on without a next buffer for one: audiomix's thread, no lock */
static void run_callbacks(void)
{
	u32 v;

	for (v = 0; v < MIX_VOICES; v++) {
		const struct mix_voice_state *vs = &state.voice[v];

		if ((vs->flags & (MIX_VS_ON | MIX_VS_DOUBLEBUFFER)) == (MIX_VS_ON | MIX_VS_DOUBLEBUFFER) &&
		    !vs->next_start && !(host[v].req & REQ_QUEUE) && host[v].cb)
			host[v].cb(v);
	}
}

/* the callbacks of the markers the last block passed: audiomix's thread, no lock */
static void run_markers(void)
{
	u32 passed = markers_passed, v;

	markers_passed = 0;
	for (v = 0; passed; v++, passed >>= 1)
		if (passed & 1)
			marker_cb[v]((s32)v, marker_frame[v]);
}

/* the mix job for one block of the port: audiomix's thread, snd_lock held */
static void build_job(u32 slot)
{
	struct mix_inputs in;
	struct mix_params params;

	state.global.master_tgt = master;
	memcpy(state.groups.tgt, group_vol, sizeof(group_vol));
	state.global.flags = (limiter ? MIX_G_LIMIT : 0) | (linear ? MIX_G_LINEAR : 0) | out_flags;

	/*
	 * The reverb runs while it is on, and for one block more after it was turned off, to slide
	 * its level to 0. Turned on from off, its lines start silent.
	 */
	if (rev_wet > 0.0f || state.reverb.wet > 0.0f) {
		struct mix_reverb *rv = &state.reverb;

		if (!rv->ea) {
			memset(rev_mem, 0, MIX_REV_BYTES);
			rv->ea = ea32(rev_mem);
			rv->pos = 0;
			rv->wet = 0.0f;
		}
		rv->wet_tgt = rev_wet;
		memcpy(rv->g, rev_g, sizeof(rev_g));
		rv->damp = rev_damp;
	} else {
		state.reverb.ea = 0;
	}

	mix_plan(&state, ea32(&state), &in, &params);
	params.mix_ea = config.audioDataStart + slot * MIX_OUT_BYTES(out_flags);
	params.state_ea = ea32(&state);

	memset(&job, 0, sizeof(job));
	job.header.program_ea = program;
	job.header.size = sizeof(job);
	job.header.dma_ea_high = 0;
	job.header.num_in = in.num;
	job.header.in_size = in.size;
	job.header.out_size = MIX_OUT_BYTES(out_flags);
	job.header.scratch_size = MIX_SCRATCH_BYTES;

	memcpy(MARS_JOB_DMA(&job), in.dma, in.num * sizeof(in.dma[0]));
	memcpy(MARS_JOB_USER_DATA(&job), &params, sizeof(params));
}

/* waits for the job in flight: the voice state is the thread's again */
static void finish_job(void)
{
	u32 v;

	if (!in_flight)
		return;

	mars_jq_fence_wait(fence);
	in_flight = 0;

	lock();
	/*
	 * The markers the block passed, from the state its job started from, shadow[]: their
	 * callbacks run after, without the lock. Then a voice that went on to its next buffer in the
	 * block plays that one now.
	 */
	for (v = 0; v < MIX_VOICES; v++) {
		struct voice_host *h = &host[v];

		/* not for a sound set that waits for the one before to fade out */
		if (h->marker >= 0 && h->marker_cb && !(h->req & REQ_SET) &&
		    mix_passes(&shadow[v], h->shadow_start, (u32)h->marker)) {
			markers_passed |= 1u << v;
			marker_frame[v] = h->marker;
			marker_cb[v] = h->marker_cb;
		}
		if (state.voice[v].flags & MIX_VS_SWAPPED)
			h->cur_start = h->next_start;
	}

	/* the block the job mixed, for the tap, which runs after, without the lock */
	tap_now = tap_cb;
	tap_now_arg = tap_arg;
	tap_slot = in_flight_slot;
	tap_busy = tap_now != NULL;

	stat_jobs++;
	stat_last = state.global.ticks;
	stat_sum += stat_last;
	if (stat_last > stat_max)
		stat_max = stat_last;
	unlock();
}

/* the tap that finish_job() took, with the block the job mixed: audiomix's thread, no lock */
static void run_tap(void)
{
	if (tap_now) {
		const float *block = (const float *)(u64)(config.audioDataStart +
							  tap_slot * MIX_OUT_BYTES(out_flags));

		tap_now(block, MIX_BLOCK_SAMPLES, MIX_CHANNELS(out_flags), tap_blocks, tap_now_arg);
		tap_now = NULL;
	}
	tap_blocks++;
	tap_busy = 0;
}

static void mix_block(u32 slot)
{
	int ret;
	u32 v;

	if (in_flight) {
		finish_job();
		run_tap();
	}
	run_markers();

	lock();
	if (!held)
		apply_requests();
	unlock();

	run_callbacks();

	lock();
	if (!held)
		apply_requests();
	run_envelopes();
	memcpy(shadow, state.voice, sizeof(shadow));
	for (v = 0; v < MIX_VOICES; v++)
		host[v].shadow_start = host[v].cur_start;
	build_job(slot);
	ret = mars_jq_submit(&jq, (const struct mars_job *)&job, 0, fence, 0);
	if (ret == MARS_SUCCESS) {
		in_flight = 1;
		in_flight_slot = slot;
	}
	else
		printf("audiomix: mars_jq_submit returned %d\n", ret);
	unlock();
}

/* mixes the blocks up to LEAD after the one the port plays */
static void fill_ahead(void)
{
	u32 n = (u32)config.numBlocks;
	u32 read = (u32)*(volatile u64 *)(u64)config.readIndex;
	u32 ahead = (next_slot + n - read) % n;

	if (ahead == 0 || ahead > LEAD + 1) {
		/* the port got to a block not mixed yet */
		underruns++;
		next_slot = (read + 1) % n;
		ahead = 1;
	}

	while (ahead <= LEAD) {
		mix_block(next_slot);
		next_slot = (next_slot + 1) % n;
		ahead++;
	}
}

static void audio_thread(void *arg)
{
	sys_event_t event;

	while (running) {
		sysEventQueueReceive(snd_queue, &event, WAKE_TIMEOUT);
		if (running)
			fill_ahead();
	}

	finish_job();
	tap_now = NULL;
	tap_busy = 0;
	sysThreadExit(0);
}

static s32 audio_open(void)
{
	audioPortParam params;

	if (audioInit() < 0)
		return AUDIOMIX_ERROR;

	params.numChannels = (out_flags & MIX_G_SURROUND) ? AUDIO_PORT_8CH : AUDIO_PORT_2CH;
	params.numBlocks = AUDIO_BLOCK_8;
	params.attrib = AUDIO_PORT_INITLEVEL;
	params.level = 1.0f;

	if (audioPortOpen(&params, &port_num) < 0)
		goto quit;

	if (audioCreateNotifyEventQueue(&snd_queue, &snd_key) < 0)
		goto close;
	if (audioSetNotifyEventQueue(snd_key) < 0)
		goto destroy;
	sysEventQueueDrain(snd_queue);

	if (audioGetPortConfig(port_num, &config) < 0 ||
	    config.channelCount != MIX_CHANNELS(out_flags))
		goto remove;

	return AUDIOMIX_OK;

remove:
	audioRemoveNotifyEventQueue(snd_key);
destroy:
	sysEventQueueDestroy(snd_queue, 0);
close:
	audioPortClose(port_num);
quit:
	audioQuit();
	return AUDIOMIX_ERROR;
}

static void audio_close(void)
{
	audioPortStop(port_num);
	audioRemoveNotifyEventQueue(snd_key);
	audioPortClose(port_num);
	sysEventQueueDestroy(snd_queue, 0);
	audioQuit();
}

s32 audioMixInitMars(struct mars_context *ctx)
{
	struct mars_jq_params params = { 0, 1, 255, 1, MARS_JQ_FLAG_NONE, 0 };
	sys_mutex_attr_t attr;
	int ret;
	u32 i;

	if (inited)
		return AUDIOMIX_OK;
	if (!ctx)
		return AUDIOMIX_ERROR_INVALID;

	mars = ctx;
	memset(&state, 0, sizeof(state));
	memset(shadow, 0, sizeof(shadow));
	memset(host, 0, sizeof(host));
	for (i = 0; i < MIX_VOICES; i++) {
		host[i].marker = -1;
		host[i].env.sus = host[i].env_req.sus = 1.0f;
		host[i].near = 1.0f;
		host[i].far = 100.0f;
	}
	memset(listener, 0, sizeof(listener));
	held = 0;
	markers_passed = 0;
	tap_cb = tap_now = NULL;
	tap_busy = 0;
	tap_blocks = 0;
	out_flags = speakers == AUDIOMIX_SPEAKERS_7_1 ? MIX_G_SURROUND | MIX_G_BACK :
		    speakers == AUDIOMIX_SPEAKERS_5_1 ? MIX_G_SURROUND : 0;
	master = 1.0f;
	limiter = 1;
	linear = 0;
	state.global.master = state.global.master_tgt = master;
	state.global.gain = 1.0f;
	for (i = 0; i < MIX_GROUPS; i++)
		group_vol[i] = state.groups.vol[i] = state.groups.tgt[i] = 1.0f;
	in_flight = 0;
	underruns = 0;
	stat_jobs = stat_last = stat_max = 0;
	stat_sum = 0;

	sysMutexAttrInitialize(attr);
	if (sysMutexCreate(&snd_lock, &attr) != 0)
		return AUDIOMIX_ERROR;

	ret = mars_job_program_create(audiomix_job_elf, audiomix_job_elf_size, &program);
	if (ret != MARS_SUCCESS) {
		printf("audiomix: mars_job_program_create returned %d\n", ret);
		goto mutex;
	}
	ret = mars_jq_create(mars, &jq, "audiomix", &params);
	if (ret != MARS_SUCCESS) {
		printf("audiomix: mars_jq_create returned %d\n", ret);
		goto program;
	}
	ret = mars_jq_fence_create(&fence);
	if (ret != MARS_SUCCESS)
		goto queue;

	if (audio_open() != AUDIOMIX_OK)
		goto fence;

	if (audioPortStart(port_num) < 0)
		goto audio;
	next_slot = ((u32)*(volatile u64 *)(u64)config.readIndex + 1) % (u32)config.numBlocks;

	running = 1;
	if (sysThreadCreate(&thread_id, audio_thread, NULL, THREAD_PRIO, THREAD_STACKSIZE,
			    THREAD_JOINABLE, "audiomix") != 0) {
		running = 0;
		goto audio;
	}

	inited = 1;
	return AUDIOMIX_OK;

audio:
	audio_close();
fence:
	mars_jq_fence_destroy(fence);
queue:
	mars_jq_destroy(&jq);
program:
	mars_job_program_destroy(program);
mutex:
	sysMutexDestroy(snd_lock);
	return AUDIOMIX_ERROR;
}

s32 audioMixInit(void)
{
	s32 ret;

	if (inited)
		return AUDIOMIX_OK;

	/* fails harmlessly when the program initialized the SPUs already */
	sysSpuInitialize(6, 0);

	if (mars_context_create(&mars_own, 1, 200, 100) != MARS_SUCCESS)
		return AUDIOMIX_ERROR;

	ret = audioMixInitMars(mars_own);
	if (ret != AUDIOMIX_OK) {
		mars_context_destroy(mars_own);
		mars_own = NULL;
	}
	return ret;
}

s32 audioMixEnd(void)
{
	u64 retval;

	if (!inited)
		return AUDIOMIX_OK;

	running = 0;
	sysThreadJoin(thread_id, &retval);

	audio_close();
	mars_jq_destroy(&jq);
	mars_jq_fence_destroy(fence);
	mars_job_program_destroy(program);
	sysMutexDestroy(snd_lock);

	if (mars_own) {
		mars_context_destroy(mars_own);
		mars_own = NULL;
	}
	mars = NULL;
	free(rev_mem);
	rev_mem = NULL;
	rev_wet = 0.0f;
	inited = 0;
	return AUDIOMIX_OK;
}

static inline u32 freq_step(s32 freq)
{
	if (freq < AUDIOMIX_FREQ_MIN)
		freq = AUDIOMIX_FREQ_MIN;
	if (freq > AUDIOMIX_FREQ_MAX)
		freq = AUDIOMIX_FREQ_MAX;
	return (u32)(((u64)freq << MIX_FRAC_BITS) / MIX_RATE);
}

static inline float volume(s32 vol)
{
	if (vol < AUDIOMIX_VOL_MIN)
		vol = AUDIOMIX_VOL_MIN;
	if (vol > AUDIOMIX_VOL_MAX)
		vol = AUDIOMIX_VOL_MAX;
	return (float)vol / (float)AUDIOMIX_VOL_MAX;
}

/* whether the voice plays, or will once the requests are applied: snd_lock held */
static inline int voice_active(s32 voice)
{
	u32 req = host[voice].req;

	if (req & REQ_SET)
		return 1;
	if (req & REQ_STOP)
		return 0;
	return (shadow[voice].flags & (MIX_VS_ON | MIX_VS_STOPPING)) == MIX_VS_ON;
}

/* whether data of size bytes can be a buffer of a voice of format fmt */
static inline int buffer_valid(const void *data, s32 size, u32 fmt)
{
	u64 ea = (u64)data;

	if (!data || size <= 0)
		return 0;
	if ((ea >> 32) || ((ea + size) >> 32))
		return 0;
	if (fmt & MIX_FMT_ADPCM)
		return !(ea & 15) && (u32)size >= MIX_ADPCM_UNIT(fmt);
	if ((fmt & MIX_FMT_16BIT) && (ea & 1))
		return 0;
	return (u32)size >= MIX_FRAME_BYTES(fmt);
}

/* the bytes of whole frames, or of PS-ADPCM whole blocks, of size bytes */
static inline u32 whole_bytes(u32 fmt, s32 size)
{
	if (fmt & MIX_FMT_ADPCM)
		return (u32)size / MIX_ADPCM_UNIT(fmt) * MIX_ADPCM_UNIT(fmt);
	return (u32)size / MIX_FRAME_BYTES(fmt) * MIX_FRAME_BYTES(fmt);
}

/* where frame k of a buffer at ea starts: for PS-ADPCM only at a block's first frame */
static inline u32 frame_ea(u32 fmt, u32 ea, u32 k)
{
	if (fmt & MIX_FMT_ADPCM)
		return ea + k / MIX_ADPCM_BLOCK_FRAMES * MIX_ADPCM_UNIT(fmt);
	return ea + k * MIX_FRAME_BYTES(fmt);
}

/*
 * The speakers round the listener, by angle, and their channels: in 5.1 the surround pair at
 * 110 degrees, in 7.1 at the sides, with the back pair at 150.
 */
struct speaker {
	float angle;
	u32 ch;
};

static const struct speaker ring_5_1[] = { { 0, 2 }, { 30, 1 }, { 110, 5 }, { 250, 4 }, { 330, 0 } };
static const struct speaker ring_7_1[] = {
	{ 0, 2 }, { 30, 1 }, { 90, 5 }, { 150, 7 }, { 210, 6 }, { 270, 4 }, { 330, 0 }
};

/* gains for a sound at angle into g, 8 channels: between the two speakers on either side of it */
static void place(float *g, float angle)
{
	const struct speaker *ring = (out_flags & MIX_G_BACK) ? ring_7_1 : ring_5_1;
	u32 n = (out_flags & MIX_G_BACK) ? 7 : 5, i;
	float a = fmodf(angle, 360.0f);

	if (a < 0.0f)
		a += 360.0f;
	for (i = 0; i < n; i++) {
		const struct speaker *s1 = &ring[i], *s2 = &ring[(i + 1) % n];
		float a2 = i + 1 < n ? s2->angle : 360.0f;

		if (a >= s1->angle && a < a2) {
			float t = (a - s1->angle) / (a2 - s1->angle) * (float)M_PI_2;

			g[s1->ch] = cosf(t);
			g[s2->ch] = sinf(t);
			return;
		}
	}
}

/*
 * The gains of a voice's L at angle - spread / 2 and its R at angle + spread / 2: in surround
 * the 8 channels of each into pan, and pl, pr 1; in stereo pan 0, and the volumes of L and R.
 */
static void pan_gains(float angle, float spread, float *pan, float *pl, float *pr)
{
	memset(pan, 0, 16 * sizeof(float));
	*pl = *pr = 1.0f;
	if (out_flags & MIX_G_SURROUND) {
		place(pan, angle - 0.5f * spread);
		place(pan + 8, angle + 0.5f * spread);
	} else {
		/* the side it is on: behind is as in front, -90 to 90 from left to right */
		float a = fmodf(angle, 360.0f), phi;

		if (a >= 180.0f)
			a -= 360.0f;
		else if (a < -180.0f)
			a += 360.0f;
		if (a > 90.0f)
			a = 180.0f - a;
		else if (a < -90.0f)
			a = -180.0f - a;
		phi = (a / 90.0f + 1.0f) * (float)M_PI_4;
		*pl = (float)M_SQRT2 * cosf(phi);
		*pr = (float)M_SQRT2 * sinf(phi);
	}
}

/* a pan into the voice, sliding to it, or for a voice not started from its start: snd_lock held */
static void set_pan(struct voice_host *h, const float *pan, float pl, float pr)
{
	memcpy(h->pan, pan, sizeof(h->pan));
	h->pan_l = pl;
	h->pan_r = pr;
	h->vol_l = h->user_l * pl;
	h->vol_r = h->user_r * pr;
	if (h->req & REQ_SET) {
		h->set.vol_l = h->set.tgt_l = h->vol_l;
		h->set.vol_r = h->set.tgt_r = h->vol_r;
	} else {
		h->req |= REQ_VOLUME | REQ_PAN;
	}
}

/* the low-pass, the voice's own or its muffling, the higher k: snd_lock held */
static void set_filter(struct voice_host *h)
{
	float k = h->filt_k > h->dist_k ? h->filt_k : h->dist_k;

	if (h->req & REQ_SET)
		h->set.filt_k = h->set.filt_tgt = k;	/* not started: it starts filtered */
	else
		h->req |= REQ_FILTER;
}

/*
 * A voice in 3D placed for the listener: its angle round the listener, in the horizontal; its
 * volume near / distance past near, held from far on; muffled from near to far_cutoff at far.
 * Within near of the listener, its L and R spread apart, to 180 degrees, or in stereo to the
 * middle, at it, so that it does not swing round as it passes.
 */
static void place3d(struct voice_host *h)
{
	float dx = h->pos[0] - listener[0], dy = h->pos[1] - listener[1];
	float dz = h->pos[2] - listener[2];
	float dh = sqrtf(dx * dx + dz * dz), d = sqrtf(dh * dh + dy * dy);
	float a = dh > 0.0f ? atan2f(dx, dz) * (float)(180.0 / M_PI) - listener[3] : 0.0f;
	float in = dh < h->near ? 1.0f - dh / h->near : 0.0f;
	float g = d <= h->near ? 1.0f : h->near / (d < h->far ? d : h->far);
	float pan[16], pl, pr;
	u32 i;

	pan_gains(a, 180.0f * in, pan, &pl, &pr);
	if (out_flags & MIX_G_SURROUND) {
		for (i = 0; i < 16; i++)
			pan[i] *= g;
	} else {
		pl = (pl + (1.0f - pl) * in) * g;
		pr = (pr + (1.0f - pr) * in) * g;
	}
	set_pan(h, pan, pl, pr);

	h->dist_k = 0.0f;
	if (h->far_cutoff > 0.0f && d > h->near) {
		float t = logf(d / h->near) / logf(h->far / h->near);
		float fc = 20000.0f * powf(h->far_cutoff / 20000.0f, t < 1.0f ? t : 1.0f);

		h->dist_k = expf(-2.0f * (float)M_PI * fc / (float)AUDIOMIX_FREQ_48000);
	}
	set_filter(h);
}

/* a voice's pan undone: L to L and R to R */
static void unpanned(struct voice_host *h)
{
	memset(h->pan, 0, sizeof(h->pan));
	h->pan[0] = 1.0f;
	h->pan[8 + 1] = 1.0f;
	h->pan_l = h->pan_r = 1.0f;
	h->req &= ~REQ_PAN;
}

s32 audioMixSetVoice(s32 voice, s32 format, s32 freq, s32 delay, const void *data, s32 size,
		s32 volume_l, s32 volume_r, audioMixCallback cb)
{
	struct mix_voice_state *set;
	u32 fmt = (u32)format;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;
	if (format < AUDIOMIX_FMT_MONO_8BIT || format > AUDIOMIX_FMT_ADPCM_STEREO)
		return AUDIOMIX_ERROR_INVALID;
	if (!buffer_valid(data, size, fmt))
		return AUDIOMIX_ERROR_INVALID;
	if (delay < 0)
		delay = 0;
	if (delay > AUDIOMIX_DELAY_MAX)
		delay = AUDIOMIX_DELAY_MAX;

	lock();
	if (voice_active(voice)) {
		unlock();
		return AUDIOMIX_BUSY;
	}

	set = &host[voice].set;
	memset(set, 0, sizeof(*set));
	set->flags = MIX_VS_ON | (cb ? MIX_VS_DOUBLEBUFFER : 0);
	set->format = fmt;
	set->pos = ea32(data);
	set->end = set->pos + whole_bytes(fmt, size);
	set->step = freq_step(freq);
	set->delay = (u32)delay * (MIX_RATE / 1000);
	set->vol_l = set->tgt_l = host[voice].user_l = volume(volume_l);
	set->vol_r = set->tgt_r = host[voice].user_r = volume(volume_r);
	set->group = set->group_from = host[voice].group;
	if (!host[voice].is3d)
		unpanned(&host[voice]);
	host[voice].set_cb = cb;
	host[voice].marker = -1;
	host[voice].filt_k = 0.0f;
	host[voice].send = 0.0f;
	host[voice].req &= ~(REQ_FILTER | REQ_SEND);
	host[voice].buf_start = set->pos;
	host[voice].buf_end = set->end;

	host[voice].req = REQ_SET | (host[voice].req & REQ_ENVELOPE);
	/* a voice in 3D starts where it is */
	if (host[voice].is3d)
		place3d(&host[voice]);
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixQueueBuffer(s32 voice, const void *data, s32 size)
{
	struct voice_host *h;
	const struct mix_voice_state *vs;
	u32 fmt;
	s32 ret = AUDIOMIX_OK;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	h = &host[voice];
	/* the voice as it will be once the requests are applied */
	vs = (h->req & REQ_SET) ? &h->set : &shadow[voice];
	fmt = vs->format;

	if (!buffer_valid(data, size, fmt))
		ret = AUDIOMIX_ERROR_INVALID;
	else if ((h->req & REQ_STOP) || !(vs->flags & MIX_VS_DOUBLEBUFFER))
		ret = AUDIOMIX_ERROR_NO_CALLBACK;
	else if ((h->req & REQ_QUEUE) || vs->next_start)
		ret = AUDIOMIX_BUSY;
	else {
		h->queue_start = ea32(data);
		h->queue_end = h->queue_start + whole_bytes(fmt, size);
		h->req |= REQ_QUEUE;
	}
	unlock();
	return ret;
}

s32 audioMixStopVoice(s32 voice)
{
	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	host[voice].req = REQ_STOP | (host[voice].req & REQ_ENVELOPE);
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixPauseVoice(s32 voice, s32 pause)
{
	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	host[voice].pause = pause != 0;
	host[voice].req |= REQ_PAUSE;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetVoiceVolume(s32 voice, s32 volume_l, s32 volume_r)
{
	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	host[voice].user_l = volume(volume_l);
	host[voice].user_r = volume(volume_r);
	host[voice].vol_l = host[voice].user_l * host[voice].pan_l;
	host[voice].vol_r = host[voice].user_r * host[voice].pan_r;
	host[voice].req |= REQ_VOLUME;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetVoiceFreq(s32 voice, s32 freq)
{
	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	host[voice].step = freq_step(freq);
	host[voice].req |= REQ_FREQ;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetVoiceLoop(s32 voice, s32 loop_start, s32 loop_end)
{
	struct voice_host *h;
	struct mix_voice_state *vs;
	u32 fmt, frames, start = 0, end = 0;
	s32 ret = AUDIOMIX_OK;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	h = &host[voice];
	vs = (h->req & REQ_SET) ? &h->set : &shadow[voice];
	fmt = vs->format;
	frames = mix_frames(fmt, h->buf_start, 0, h->buf_end);
	if (loop_start >= 0 && loop_end <= 0)
		loop_end = (s32)frames;

	if (!voice_active(voice) || (vs->flags & MIX_VS_DOUBLEBUFFER))
		ret = AUDIOMIX_ERROR_INVALID;
	else if (loop_start >= 0 && (loop_start >= loop_end || (u32)loop_end > frames))
		ret = AUDIOMIX_ERROR_INVALID;
	else if (loop_start >= 0 && (fmt & MIX_FMT_ADPCM) &&
		 ((u32)loop_start % MIX_ADPCM_BLOCK_FRAMES || (u32)loop_end % MIX_ADPCM_BLOCK_FRAMES))
		ret = AUDIOMIX_ERROR_INVALID;
	else {
		if (loop_start >= 0) {
			start = frame_ea(fmt, h->buf_start, (u32)loop_start);
			end = frame_ea(fmt, h->buf_start, (u32)loop_end);
		}
		if (h->req & REQ_SET) {
			/* it has not started: it starts with the loop */
			h->set.flags = end ? (h->set.flags | MIX_VS_LOOP) : (h->set.flags & ~MIX_VS_LOOP);
			h->set.loop_start = start;
			h->set.loop_end = end;
		} else {
			h->loop_start = start;
			h->loop_end = end;
			h->req |= REQ_LOOP;
		}
	}
	unlock();
	return ret;
}

s32 audioMixSetVoiceFilter(s32 voice, s32 cutoff)
{
	struct voice_host *h;
	float k;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES || cutoff < 0 ||
	    cutoff > AUDIOMIX_FREQ_48000 / 2)
		return AUDIOMIX_ERROR_INVALID;

	/* y = (1 - k) x + k y, at 48 kHz: k 0 for none */
	k = cutoff ? expf(-2.0f * (float)M_PI * (float)cutoff / (float)AUDIOMIX_FREQ_48000) : 0.0f;

	lock();
	h = &host[voice];
	h->filt_k = k;
	set_filter(h);
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetVoiceMarker(s32 voice, s32 frame, audioMixMarkerCallback cb)
{
	s32 ret = AUDIOMIX_OK;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	if (!voice_active(voice)) {
		ret = AUDIOMIX_ERROR_INVALID;
	} else if (frame < 0 || !cb) {
		host[voice].marker = -1;
		host[voice].marker_cb = NULL;
	} else {
		host[voice].marker = frame;
		host[voice].marker_cb = cb;
	}
	unlock();
	return ret;
}

s32 audioMixSetGroupVolume(s32 group, s32 vol)
{
	if (!inited || group < 0 || group >= AUDIOMIX_GROUPS)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	group_vol[group] = volume(vol);
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetVoiceGroup(s32 voice, s32 group)
{
	struct voice_host *h;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES || group < 0 || group >= AUDIOMIX_GROUPS)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	h = &host[voice];
	h->group = (u32)group;
	if (h->req & REQ_SET)
		h->set.group = h->set.group_from = (u16)group;	/* not started: it starts in it */
	else if (voice_active(voice))
		h->req |= REQ_GROUP;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetReverb(s32 level, s32 room, s32 damping)
{
	static const u16 delay[MIX_REV_LINES] = MIX_REV_DELAYS;
	float t60;
	void *mem = NULL;
	u32 i;

	if (!inited || level < 0 || level > 255 || room < 0 || room > 255 || damping < 0 ||
	    damping > 255)
		return AUDIOMIX_ERROR_INVALID;

	/* the lines, once: kept until audioMixEnd() */
	if (level && !rev_mem) {
		mem = memalign(128, MIX_REV_BYTES);
		if (!mem)
			return AUDIOMIX_ERROR;
	}

	/* decay to -60 dB in 0.3 s at room 0, 8 s at 255, evenly on a log scale */
	t60 = 0.3f * powf(8.0f / 0.3f, (float)room / 255.0f);

	lock();
	if (mem) {
		if (rev_mem)
			free(mem);
		else
			rev_mem = mem;
	}
	rev_wet = volume(level);
	for (i = 0; i < MIX_REV_LINES; i++)
		rev_g[i] = powf(10.0f, -3.0f * delay[i] / (t60 * MIX_RATE)) / sqrtf(MIX_REV_LINES);
	rev_damp = 0.45f * (float)damping / 255.0f;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetVoicePan(s32 voice, s32 angle, s32 spread)
{
	struct voice_host *h;
	float pan[16], pl, pr;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES || spread < 0 || spread > 360)
		return AUDIOMIX_ERROR_INVALID;

	pan_gains((float)angle, (float)spread, pan, &pl, &pr);

	lock();
	h = &host[voice];
	/* out of 3D, and its muffling off */
	if (h->is3d) {
		h->is3d = 0;
		h->dist_k = 0.0f;
		set_filter(h);
	}
	set_pan(h, pan, pl, pr);
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetListener(float x, float y, float z, float yaw)
{
	u32 v;

	if (!inited || !isfinite(x) || !isfinite(y) || !isfinite(z) || !isfinite(yaw))
		return AUDIOMIX_ERROR_INVALID;

	lock();
	listener[0] = x;
	listener[1] = y;
	listener[2] = z;
	listener[3] = yaw;
	for (v = 0; v < MIX_VOICES; v++)
		if (host[v].is3d)
			place3d(&host[v]);
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetVoice3D(s32 voice, float x, float y, float z)
{
	struct voice_host *h;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES || !isfinite(x) || !isfinite(y) ||
	    !isfinite(z))
		return AUDIOMIX_ERROR_INVALID;

	lock();
	h = &host[voice];
	h->is3d = 1;
	h->pos[0] = x;
	h->pos[1] = y;
	h->pos[2] = z;
	place3d(h);
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetVoice3DRange(s32 voice, float near, float far, s32 far_cutoff)
{
	struct voice_host *h;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES || !(near > 0.0f) || !(far > near) ||
	    !isfinite(far) || far_cutoff < 0 || far_cutoff > AUDIOMIX_FREQ_48000 / 2)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	h = &host[voice];
	h->near = near;
	h->far = far;
	h->far_cutoff = (float)far_cutoff;
	if (h->is3d)
		place3d(h);
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetSpeakers(s32 n)
{
	if (n != AUDIOMIX_SPEAKERS_STEREO && n != AUDIOMIX_SPEAKERS_5_1 && n != AUDIOMIX_SPEAKERS_7_1)
		return AUDIOMIX_ERROR_INVALID;
	speakers = (u32)n;
	return AUDIOMIX_OK;
}

/* the factor per frame at 48 kHz that takes a level to -60 dB in ms */
static float env_factor(s32 ms)
{
	return ms ? powf(ENV_END, 1.0f / (float)(ms * (MIX_RATE / 1000))) : 0.0f;
}

s32 audioMixSetVoiceEnvelope(s32 voice, s32 attack, s32 decay, s32 sustain, s32 release)
{
	struct envelope e;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;
	if (attack < 0 || attack > AUDIOMIX_ENV_TIME_MAX || decay < 0 || decay > AUDIOMIX_ENV_TIME_MAX ||
	    release < 0 || release > AUDIOMIX_ENV_TIME_MAX || sustain < AUDIOMIX_VOL_MIN ||
	    sustain > AUDIOMIX_VOL_MAX)
		return AUDIOMIX_ERROR_INVALID;

	e.inc = attack ? 1.0f / (float)(attack * (MIX_RATE / 1000)) : 0.0f;
	e.kd = env_factor(decay);
	e.sus = volume(sustain);
	e.kr = env_factor(release);

	lock();
	host[voice].env_req = e;
	host[voice].req |= REQ_ENVELOPE;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixReleaseVoice(s32 voice)
{
	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	host[voice].req |= REQ_RELEASE;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetVoiceReverb(s32 voice, s32 send)
{
	struct voice_host *h;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES || send < 0 || send > 255)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	h = &host[voice];
	h->send = volume(send);
	if (h->req & REQ_SET)
		h->set.send = h->set.send_tgt = h->send;	/* not started: it starts sending */
	else
		h->req |= REQ_SEND;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetTap(audioMixTapCallback cb, void *arg)
{
	sys_ppu_thread_t self;

	if (!inited)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	tap_cb = cb;
	tap_arg = arg;
	unlock();

	/* a tap the thread took before is done with once this returns, but from within a tap */
	sysThreadGetId(&self);
	if (self != thread_id)
		while (tap_busy)
			usleep(1000);
	return AUDIOMIX_OK;
}

s32 audioMixSetMasterVolume(s32 vol)
{
	if (!inited)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	master = volume(vol);
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetLimiter(s32 on)
{
	if (!inited)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	limiter = on != 0;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixSetInterpolation(s32 mode)
{
	if (!inited || (mode != AUDIOMIX_INTERP_LINEAR && mode != AUDIOMIX_INTERP_CUBIC))
		return AUDIOMIX_ERROR_INVALID;

	lock();
	linear = mode == AUDIOMIX_INTERP_LINEAR;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixVoiceStatus(s32 voice)
{
	s32 ret;
	u32 flags;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	if (!voice_active(voice))
		ret = AUDIOMIX_VOICE_UNUSED;
	else {
		flags = (host[voice].req & REQ_SET) ? host[voice].set.flags : shadow[voice].flags;
		if (host[voice].req & REQ_PAUSE)
			ret = host[voice].pause ? AUDIOMIX_VOICE_PAUSED : AUDIOMIX_VOICE_PLAYING;
		else if (flags & (MIX_VS_PAUSED | MIX_VS_PAUSING))
			ret = AUDIOMIX_VOICE_PAUSED;
		else
			ret = AUDIOMIX_VOICE_PLAYING;
	}
	unlock();
	return ret;
}

static inline u32 ticks_ns(u64 ticks)
{
	return (u32)(ticks * 1000000000ULL / sysGetTimebaseFrequency());
}

s32 audioMixGetStats(audioMixStats *stats, s32 reset)
{
	if (!inited || !stats)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	stats->jobs = stat_jobs;
	stats->last_ns = ticks_ns(stat_last);
	stats->avg_ns = stat_jobs ? ticks_ns(stat_sum / stat_jobs) : 0;
	stats->max_ns = ticks_ns(stat_max);
	if (reset) {
		stat_jobs = stat_last = stat_max = 0;
		stat_sum = 0;
	}
	unlock();
	return AUDIOMIX_OK;
}

u32 audioMixUnderruns(void)
{
	return underruns;
}

s32 audioMixVoicePosition(s32 voice)
{
	const struct mix_voice_state *vs;
	u32 start;
	s32 ret;

	if (!inited || voice < 0 || voice >= AUDIOMIX_VOICES)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	vs = &shadow[voice];
	start = host[voice].shadow_start;
	if (!voice_active(voice))
		ret = AUDIOMIX_ERROR_INVALID;
	else if ((host[voice].req & REQ_SET) || vs->pos < start)
		ret = 0;		/* not started, or gone on from a buffer the shadow does not show yet */
	else
		ret = (s32)mix_frame_of(vs, start);
	unlock();
	return ret;
}

s32 audioMixHold(void)
{
	if (!inited)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	held++;
	unlock();
	return AUDIOMIX_OK;
}

s32 audioMixRelease(void)
{
	s32 ret = AUDIOMIX_OK;

	if (!inited)
		return AUDIOMIX_ERROR_INVALID;

	lock();
	if (held)
		held--;
	else
		ret = AUDIOMIX_ERROR_INVALID;
	unlock();
	return ret;
}
