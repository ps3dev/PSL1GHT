/*
 * VAG files: a header, big-endian, then PS-ADPCM.
 *
 *  "VAGp", mono, or stereo of version 0x20001 or 0x30000, after a 48-byte header:
 *   0  "VAGp"
 *   4  version
 *  12  bytes of PS-ADPCM after the header, of all channels
 *  16  sample rate
 *  24  0, and 28 0 but for byte 30: for those versions the channels, interleaved by block
 *  32  name, 16 bytes, not always terminated
 *
 *  "VAGi", stereo after a 2048-byte header, interleaved in chunks:
 *   0  "VAGi"
 *   8  bytes of a chunk, little-endian
 *  12  bytes of PS-ADPCM of each channel
 *  16  sample rate
 *  32  name
 *
 * Byte 1 of each 16-byte block holds flags that the PS1 and PS2 sound chips follow and the mix job
 * does not: bit 2 marks the start of a loop, bit 0 the block after which the voice leaves the
 * block, bit 1 with it that the voice goes back to the loop's start. Here they become the size to
 * play and the loop to set, from the blocks of L in stereo.
 */

#include <stdint.h>
#include <string.h>

#include <audiomix/audiomix.h>

#define VAG_HEADER		48
#define VAGI_HEADER		2048
#define VAG_BLOCK		16
#define VAG_FRAMES		28

#define FLAG_END		1
#define FLAG_REPEAT		2
#define FLAG_START		4

static u32 be32(const u8 *p)
{
	return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

static u32 le32(const u8 *p)
{
	return (u32)p[3] << 24 | (u32)p[2] << 16 | (u32)p[1] << 8 | p[0];
}

/* where block b of channel c lies in data interleaved in chunks of il bytes */
static u32 block_at(u32 b, u32 c, u32 channels, u32 il)
{
	u32 at = b * VAG_BLOCK;

	return at / il * il * channels + c * il + at % il;
}

/* the blocks of each channel that bytes of data interleaved in chunks of il hold whole */
static u32 whole_blocks(u32 bytes, u32 channels, u32 il)
{
	u32 group = il * channels, rest = bytes % group, last = (channels - 1) * il, n;

	n = bytes / group * (il / VAG_BLOCK);
	if (rest > last)	/* into the last channel's chunk, less than a chunk */
		n += (rest - last) / VAG_BLOCK;
	return n;
}

/* whether the 28 samples of a block are all 0: an encoder's silent block to end on */
static int silent(const u8 *blk)
{
	u32 i;

	for (i = 2; i < VAG_BLOCK; i++)
		if (blk[i])
			return 0;
	return 1;
}

s32 audioMixVagInfo(const void *vag, s32 size, audioMixVag *info)
{
	const u8 *p = vag, *data;
	u32 header, bytes, blocks, b, c, end, loop_start = 0, freq, channels = 1, il = VAG_BLOCK;

	if (!p || !info || size < VAG_HEADER + VAG_BLOCK)
		return AUDIOMIX_ERROR_INVALID;

	if (!memcmp(p, "VAGp", 4)) {
		u32 version = be32(p + 4);

		header = VAG_HEADER;
		bytes = be32(p + 12);
		if ((version == 0x20001 || version == 0x30000) && !be32(p + 24) &&
		    !(be32(p + 28) & 0xffff00ff) && p[30] > 1) {
			channels = p[30];
			bytes /= channels;
		}
	} else if (!memcmp(p, "VAGi", 4)) {
		header = VAGI_HEADER;
		channels = 2;
		il = le32(p + 8);
		bytes = be32(p + 12);
		if (!il || il % VAG_BLOCK || il > 0x1000000)
			return AUDIOMIX_ERROR_INVALID;
	} else {
		return AUDIOMIX_ERROR_INVALID;
	}
	if (channels > 2 || (u32)size < header + VAG_BLOCK * channels)
		return AUDIOMIX_ERROR_INVALID;

	freq = be32(p + 16);
	if (freq < AUDIOMIX_FREQ_MIN || freq > AUDIOMIX_FREQ_MAX)
		return AUDIOMIX_ERROR_INVALID;

	/* what the header says there is of each channel, as far as the file holds it */
	data = p + header;
	blocks = bytes / VAG_BLOCK;
	b = whole_blocks((u32)size - header, channels, il);
	if (blocks > b)
		blocks = b;

	memset(info, 0, sizeof(*info));
	info->data = data;
	info->freq = (s32)freq;
	info->loop_start = -1;
	info->channels = (s32)channels;
	info->interleave = (s32)il;
	info->format = channels == 2 ? AUDIOMIX_FMT_ADPCM_STEREO : AUDIOMIX_FMT_ADPCM;
	memcpy(info->name, p + 32, 16);

	/*
	 * Up to the first block that ends the sound. A loop goes back to the last block marked as
	 * its start before it, or to the sound's start, as a voice starts with its loop there. A
	 * silent block that loops onto itself is how encoders end a sound: the sound ends before it.
	 */
	end = blocks;
	for (b = 0; b < blocks; b++) {
		const u8 *blk = data + block_at(b, 0, channels, il);
		u32 flags = blk[1], quiet;

		if (flags & FLAG_START)
			loop_start = b;
		if (!(flags & FLAG_END))
			continue;

		end = b + 1;
		if (flags & FLAG_REPEAT) {
			for (c = 0, quiet = 1; c < channels; c++)
				quiet &= silent(data + block_at(b, c, channels, il));
			if (loop_start == b && quiet) {
				end = b;
			} else {
				info->loop_start = (s32)(loop_start * VAG_FRAMES);
				info->loop_end = (s32)(end * VAG_FRAMES);
			}
		}
		break;
	}

	if (!end)
		return AUDIOMIX_ERROR_INVALID;
	info->size = (s32)(end * VAG_BLOCK * channels);
	return AUDIOMIX_OK;
}

s32 audioMixVagInterleave(const audioMixVag *info, void *buf, s32 buf_size, audioMixVag *out)
{
	const u8 *src;
	u8 *dst = buf;
	u32 blocks, il, b;

	if (!info || !buf || !out || info->channels != 2 || !info->data || info->size <= 0 ||
	    info->interleave <= 0 || info->interleave % VAG_BLOCK || ((uintptr_t)buf & 15) ||
	    buf_size < info->size)
		return AUDIOMIX_ERROR_INVALID;

	src = info->data;
	il = (u32)info->interleave;
	blocks = (u32)info->size / (2 * VAG_BLOCK);
	if (src == dst && il != VAG_BLOCK)
		return AUDIOMIX_ERROR_INVALID;		/* not in place */

	if (src != dst)
		for (b = 0; b < blocks; b++) {
			memcpy(dst + 2 * b * VAG_BLOCK, src + block_at(b, 0, 2, il), VAG_BLOCK);
			memcpy(dst + (2 * b + 1) * VAG_BLOCK, src + block_at(b, 1, 2, il), VAG_BLOCK);
		}

	if (out != info)
		*out = *info;
	out->data = buf;
	out->size = (s32)(blocks * 2 * VAG_BLOCK);
	out->interleave = VAG_BLOCK;
	return AUDIOMIX_OK;
}

s32 audioMixSetVoiceVagInfo(s32 voice, const audioMixVag *info, s32 delay, s32 volume_l,
			    s32 volume_r)
{
	s32 ret;

	if (!info || info->interleave != VAG_BLOCK)
		return AUDIOMIX_ERROR_INVALID;

	ret = audioMixSetVoice(voice, info->format, info->freq, delay, info->data, info->size,
			       volume_l, volume_r, NULL);
	if (ret != AUDIOMIX_OK || info->loop_start < 0)
		return ret;
	return audioMixSetVoiceLoop(voice, info->loop_start, info->loop_end);
}

s32 audioMixSetVoiceVag(s32 voice, const void *vag, s32 size, s32 delay, s32 volume_l,
			s32 volume_r)
{
	audioMixVag info;
	s32 ret;

	ret = audioMixVagInfo(vag, size, &info);
	if (ret != AUDIOMIX_OK)
		return ret;
	return audioMixSetVoiceVagInfo(voice, &info, delay, volume_l, volume_r);
}
