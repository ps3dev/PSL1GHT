/*
 * VAG files: a 48-byte header, big-endian, then mono PS-ADPCM.
 *
 *   0  "VAGp"
 *   4  version
 *  12  bytes of PS-ADPCM after the header
 *  16  sample rate
 *  32  name, 16 bytes, not always terminated
 *
 * Byte 1 of each 16-byte block holds flags that the PS1 and PS2 sound chips follow and the mix job
 * does not: bit 2 marks the start of a loop, bit 0 the block after which the voice leaves the
 * block, bit 1 with it that the voice goes back to the loop's start. Here they become the size to
 * play and the loop to set.
 */

#include <string.h>

#include <audiomix/audiomix.h>

#define VAG_HEADER		48
#define VAG_BLOCK		16
#define VAG_FRAMES		28

#define FLAG_END		1
#define FLAG_REPEAT		2
#define FLAG_START		4

static u32 be32(const u8 *p)
{
	return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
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
	u32 bytes, blocks, b, end, loop_start = 0, freq;

	if (!p || !info || size < VAG_HEADER + VAG_BLOCK || memcmp(p, "VAGp", 4))
		return AUDIOMIX_ERROR_INVALID;

	freq = be32(p + 16);
	if (freq < AUDIOMIX_FREQ_MIN || freq > AUDIOMIX_FREQ_MAX)
		return AUDIOMIX_ERROR_INVALID;

	/* what the header says there is, as far as the file holds it, in whole blocks */
	data = p + VAG_HEADER;
	bytes = be32(p + 12);
	if (bytes > (u32)size - VAG_HEADER)
		bytes = (u32)size - VAG_HEADER;
	blocks = bytes / VAG_BLOCK;

	memset(info, 0, sizeof(*info));
	info->data = data;
	info->freq = (s32)freq;
	info->loop_start = -1;
	memcpy(info->name, p + 32, 16);

	/*
	 * Up to the first block that ends the sound. A loop goes back to the last block marked as
	 * its start before it, or to the sound's start, as a voice starts with its loop there. A
	 * silent block that loops onto itself is how encoders end a sound: the sound ends before it.
	 */
	end = blocks;
	for (b = 0; b < blocks; b++) {
		const u8 *blk = data + b * VAG_BLOCK;
		u32 flags = blk[1];

		if (flags & FLAG_START)
			loop_start = b;
		if (!(flags & FLAG_END))
			continue;

		end = b + 1;
		if (flags & FLAG_REPEAT) {
			if (loop_start == b && silent(blk)) {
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
	info->size = (s32)(end * VAG_BLOCK);
	return AUDIOMIX_OK;
}

s32 audioMixSetVoiceVag(s32 voice, const void *vag, s32 size, s32 delay, s32 volume_l,
			s32 volume_r)
{
	audioMixVag info;
	s32 ret;

	ret = audioMixVagInfo(vag, size, &info);
	if (ret != AUDIOMIX_OK)
		return ret;

	ret = audioMixSetVoice(voice, AUDIOMIX_FMT_ADPCM, info.freq, delay, info.data, info.size,
			       volume_l, volume_r, NULL);
	if (ret != AUDIOMIX_OK || info.loop_start < 0)
		return ret;
	return audioMixSetVoiceLoop(voice, info.loop_start, info.loop_end);
}
