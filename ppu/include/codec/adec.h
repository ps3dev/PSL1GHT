/*! \file adec.h
 \brief Audio decoder library (libadec).

 Decodes MP3, AC-3, ATRAC3, ATRAC3plus, AAC and other formats to PCM. Load the module of the codec
 first, for example \ref SYSMODULE_ADEC_MP3. Then:
 - Get the memory the decoder needs with \ref adecQueryAttr, and open it with \ref adecOpen.
 - Start a sequence with \ref adecStartSequence and the codec's parameters.
 - Pass one access unit (for MP3, one frame) at a time to \ref adecDecodeAu. The decoder calls the
   callback with \ref ADEC_CALLBACK_AUDONE when it has read it, and with \ref ADEC_CALLBACK_PCMOUT
   when there is output, which \ref adecGetPcmItem describes and \ref adecGetPcm copies.
 - End with \ref adecEndSequence, wait for \ref ADEC_CALLBACK_SEQDONE, and call \ref adecClose.

 Functions return zero if no error, nonzero otherwise.
*/

#ifndef __ADEC_H__
#define __ADEC_H__

#include <ppu-types.h>

#define ADEC_ERROR_FATAL				0x80610001
#define ADEC_ERROR_SEQ					0x80610002
#define ADEC_ERROR_ARG					0x80610003
#define ADEC_ERROR_BUSY					0x80610004
#define ADEC_ERROR_EMPTY				0x80610005

#define ADEC_TS_INVALID					0xffffffff

/* codecs */
#define ADEC_CODEC_TYPE_LPCM_PAMF		1
#define ADEC_CODEC_TYPE_AC3				2
#define ADEC_CODEC_TYPE_ATRACX			3
#define ADEC_CODEC_TYPE_MP3				4
#define ADEC_CODEC_TYPE_ATRAC3			5
#define ADEC_CODEC_TYPE_MPEG_L2			6
#define ADEC_CODEC_TYPE_M2AAC			7
#define ADEC_CODEC_TYPE_EAC3			8
#define ADEC_CODEC_TYPE_TRUEHD			9
#define ADEC_CODEC_TYPE_CELP			11
#define ADEC_CODEC_TYPE_LPCM_BLURAY		12
#define ADEC_CODEC_TYPE_ATRACX_2CH		13
#define ADEC_CODEC_TYPE_ATRACX_6CH		14
#define ADEC_CODEC_TYPE_ATRACX_8CH		15
#define ADEC_CODEC_TYPE_M4AAC			16
#define ADEC_CODEC_TYPE_LPCM_DVD		17
#define ADEC_CODEC_TYPE_WMA				18
#define ADEC_CODEC_TYPE_DTSLBR			19
#define ADEC_CODEC_TYPE_M4AAC_2CH		20
#define ADEC_CODEC_TYPE_DTSHD			21
#define ADEC_CODEC_TYPE_MPEG_L1			22
#define ADEC_CODEC_TYPE_MP3S			23
#define ADEC_CODEC_TYPE_CELP8			25
#define ADEC_CODEC_TYPE_ATRAC3MULTI		31

/* messages for the callback */
#define ADEC_CALLBACK_AUDONE			0
#define ADEC_CALLBACK_PCMOUT			1
#define ADEC_CALLBACK_ERROR				2
#define ADEC_CALLBACK_SEQDONE			3

/* channels of LPCM: front, surround and LFE */
#define ADEC_CH_MONO					1
#define ADEC_CH_STEREO					3
#define ADEC_CH_3_0						4
#define ADEC_CH_2_1						5
#define ADEC_CH_3_1						6
#define ADEC_CH_2_2						7
#define ADEC_CH_3_2						8
#define ADEC_CH_3_2_LFE					9
#define ADEC_CH_3_4						10
#define ADEC_CH_3_4_LFE					11

/* sampling rates of LPCM and CELP */
#define ADEC_FS_48KHZ					1
#define ADEC_FS_16KHZ					2
#define ADEC_FS_96KHZ					3
#define ADEC_FS_192KHZ					4
#define ADEC_FS_8KHZ					5

/* sample sizes of LPCM */
#define ADEC_BIT_LENGTH_16				1
#define ADEC_BIT_LENGTH_20				2
#define ADEC_BIT_LENGTH_24				3

/* output sample formats, different for each codec */
#define ADEC_MP3_WORD_SIZE_16BIT		3
#define ADEC_MP3_WORD_SIZE_FLOAT		4

#define ADEC_AC3_WORD_SIZE_16BIT		0
#define ADEC_AC3_WORD_SIZE_FLOAT		1

/* ATRAC3 and ATRAC3plus */
#define ADEC_ATRAC_WORD_SIZE_16BIT		0x02
#define ADEC_ATRAC_WORD_SIZE_24BIT		0x03
#define ADEC_ATRAC_WORD_SIZE_32BIT		0x04
#define ADEC_ATRAC_WORD_SIZE_FLOAT		0x84

/* output_mode of adecParamAc3: front and surround channels */
#define ADEC_AC3_OUTPUT_MODE_1_0		1
#define ADEC_AC3_OUTPUT_MODE_2_0		2
#define ADEC_AC3_OUTPUT_MODE_3_0		3
#define ADEC_AC3_OUTPUT_MODE_2_1		4
#define ADEC_AC3_OUTPUT_MODE_3_1		5
#define ADEC_AC3_OUTPUT_MODE_2_2		6
#define ADEC_AC3_OUTPUT_MODE_3_2		7

/* compression_mode of adecParamAc3 */
#define ADEC_AC3_COMPRESSION_CUSTOM_ANALOG		0
#define ADEC_AC3_COMPRESSION_CUSTOM_DIGITAL		1
#define ADEC_AC3_COMPRESSION_LINE_OUT			2
#define ADEC_AC3_COMPRESSION_RF_REMOD			3

/* config_number of adecParamM4Aac: what an access unit starts with */
#define ADEC_M4AAC_CONFIG_ADIF			0
#define ADEC_M4AAC_CONFIG_ADTS			1
#define ADEC_M4AAC_CONFIG_RAW			2

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _adec_type
{
	u32 codec_type;
} adecType;

typedef struct _adec_attr
{
	u32 mem_size;
	u32 ver_major;
	u32 ver_minor;
} adecAttr;

typedef struct _adec_config
{
	u32 mem_size;
	u32 mem_addr;
	u32 ppu_thread_prio;
	u32 spu_thread_prio;
	u32 ppu_thread_stack_size;
} adecConfig;

/*! \brief Configuration of a decoder that runs on a SPURS. */
typedef struct _adec_config_ex
{
	u32 mem_size;
	u32 mem_addr;
	u32 ppu_thread_prio;
	u32 ppu_thread_stack_size;
	u32 spurs_addr;
	u8 taskset_prio[8];
	u32 taskset_max_contention;
} adecConfigEx;

/*! \brief The callback: an \ref adecCallback's address from __get_opd32(), and its argument. */
typedef struct _adec_closure
{
	u32 fn;
	u32 arg;
} adecClosure;

/*! \brief Time stamp, in 90 kHz units. */
typedef struct _adec_ts
{
	u32 hi,low;
} adecTS;

/*! \brief An access unit. */
typedef struct _adec_au
{
	u32 start_addr;
	u32 size;
	adecTS pts;
	u64 userdata;
} adecAU;

/*! \brief Description of a block of output. */
typedef struct _adec_pcm_item
{
	u32 pcm_handle;
	u32 status;
	u32 start_addr;				/*!< \brief the decoder's own buffer: use \ref adecGetPcm */
	u32 size;					/*!< \brief size in bytes of what \ref adecGetPcm writes */
	u32 codec_specific_addr;	/*!< \brief address of the codec's info structure below */
	adecAU au;					/*!< \brief the access unit it comes from */
} adecPcmItem;

/* parameters for adecStartSequence(), and what the decoder reports for each block */

typedef struct _adec_param_lpcm
{
	u32 channel_number;
	u32 sample_rate;
	u32 size_of_word;
	u32 audio_payload_size;
} adecParamLpcm;

typedef struct _adec_lpcm_info
{
	u32 channel_number;
	u32 sample_rate;
	u32 output_data_size;
} adecLpcmInfo;

typedef struct _adec_param_mp3
{
	s32 word_size;	/*!< \brief ADEC_MP3_WORD_SIZE value */
} adecParamMp3;

typedef struct _adec_mp3_info
{
	u32 header;
	u32 main_data_begin;
	u32 main_data_remain_size;
	u32 main_data_now_size;
	u8 crc;
	u8 mode;
	u8 mode_extension;
	u8 copyright;
	u8 original;
	u8 emphasis;
	u8 crc_error_flag;
	u32 error_code;
} adecMp3Info;

typedef struct _adec_param_ac3
{
	s8 word_size;	/*!< \brief ADEC_AC3_WORD_SIZE value */
	s8 output_mode;
	s8 out_lfe_on;
	f32 drc_cut_scale_factor;
	f32 drc_boost_scale_factor;
	s8 compression_mode;
	s8 number_of_channels;
	s8 stereo_mode;
	s8 dualmono_mode;
	s8 karaoke_capable_mode;
	f32 pcm_scale_factor;
	s32 channel_pointer0;
	s32 channel_pointer1;
	s32 channel_pointer2;
	s32 channel_pointer3;
	s32 channel_pointer4;
	s32 channel_pointer5;
} adecParamAc3;

typedef struct _adec_bsi_ac3
{
	u32 codec_type;
	u32 version_info;
	u32 total_call_carry_run;
	u32 total_call_num;
	u32 bitrate_value;
	u32 pcm_size;
	u32 es_size_bit;
	s32 error_code;
	u8 lib_info_flag;
	u8 validity;
	u8 channel_value;
	u8 fs_index;
	u8 output_quantization;
	u8 output_channel;
	u8 mono_flag;
	u32 bsi[2];
	u16 frm_size_cod;
	u8 acmod;
	u8 lfe_on;
	u8 karaoke_mode;
	u8 cmixlev;
	u8 surmixlev;
	u8 dsurmod;
	u8 copyright;
	u8 original;
	u8 bsmod;
	u8 bsid;
	u8 xbsi1e;
	u8 dmixmod;
	u8 xbsi2e;
	u8 dsurexmod;
	u8 dheadphonmod;
	u8 adconvtyp;
	u8 crc_error_flag;
	u8 exec_dmix_type;
} adecAc3Info;

typedef struct _adec_param_atrac3
{
	s32 nch;
	s32 is_joint;
	s32 nbytes;
	s32 word_size;	/*!< \brief ADEC_ATRAC_WORD_SIZE value */
} adecParamAtrac3;

typedef struct _adec_atrac3_info
{
	s32 nch;
	s32 is_joint;
	s32 nbytes;
} adecAtrac3Info;

typedef struct _adec_param_atracx
{
	s32 sampling_freq;
	s32 ch_config_idx;
	s32 nch_out;
	s32 nbytes;
	u8 extra_config_data[4];
	s32 word_size;	/*!< \brief ADEC_ATRAC_WORD_SIZE value */
	u8 downmix_flag;
	u8 au_includes_ats_hdr_flg;
} adecParamAtracX;

typedef struct _adec_atracx_info
{
	u32 sampling_freq;
	u32 channel_config_index;
	u32 nbytes;
} adecAtracXInfo;

typedef struct _adec_param_m4aac
{
	u32 config_number;
	union
	{
		struct
		{
			u32 program_number;
		} adif;
		struct
		{
			u32 sampling_freq_index;
			u32 profile;
		} raw;
	} config;
	u32 enable_downmix;
} adecParamM4Aac;

typedef struct _adec_m4aac_info
{
	u32 sampling_freq;
	u32 number_of_channels;
	u32 number_of_front_channels;
	u32 number_of_front_mono_channels;
	u32 number_of_side_channels;
	u32 number_of_back_channels;
	u32 number_of_lfe_channels;
	u32 enable_sbr;
	u32 sbr_upsampling_factor;
	u32 is_bsi_valid;
	u32 config_number;
	union
	{
		struct
		{
			u32 copyright_id_present;
			char copyright_id[9];
			u32 original_copy;
			u32 home;
			u32 bitstream_type;
			u32 bitrate;
			u32 number_of_program_config_elements;
			u32 buffer_fullness;
		} adif;
		struct
		{
			u32 id;
			u32 layer;
			u32 protection_absent;
			u32 profile;
			u32 sampling_freq_index;
			u32 private_bit;
			u32 channel_configuration;
			u32 original_copy;
			u32 home;
			u32 copyright_id_bit;
			u32 copyright_id_start;
			u32 frame_length;
			u32 buffer_fullness;
			u32 number_of_raw_data_blocks;
			u32 crc_check;
		} adts;
	} bsi;
	struct
	{
		u32 is_matrix_mixdown_present;
		u32 mixdown_index;
		u32 pseudo_surround_enable;
	} matrix_mixdown;
	u32 reserved;
} adecM4AacInfo;

/*! \brief MPEG layer 2. */
typedef struct _adec_param_mpmc
{
	u32 channel_number;
	u32 downmix;
	u32 lfe_up_sample;
} adecParamMpmc;

typedef struct _adec_mpmc_info
{
	u32 channel_number;
	u32 sample_freq;
	u32 error_protection;
	u32 bitrate_index;
	u32 stereo_mode;
	u32 stereo_mode_extension;
	u32 emphasis;
	u32 copyright;
	u32 original;
	u32 surround_mode;
	u32 center_mode;
	u32 audio_mix;
	u32 output_frame_size;
	u32 multi_codec_mode;
	u32 lfe_present;
	u32 channel_configuration;
} adecMpmcInfo;

/*! \brief CELP and CELP8. */
typedef struct _adec_param_celp
{
	u32 excitation_mode;
	u32 sample_rate;
	u32 configuration;
	u32 word_size;
} adecParamCelp;

typedef struct _adec_celp_info
{
	u32 excitation_mode;
	u32 sample_rate;
	u32 configuration;
	u32 word_size;
} adecCelpInfo;

/*! \brief Called by the decoder, on a thread of its own.
\param handle The decoder.
\param msgtype ADEC_CALLBACK value.
\param msgdata For \ref ADEC_CALLBACK_ERROR, the error.
\param arg The closure's argument.
*/
typedef u32 (*adecCallback)(u32 handle,u32 msgtype,u32 msgdata,u32 arg);

s32 adecQueryAttr(const adecType *type,adecAttr *attr);
s32 adecOpen(const adecType *type,const adecConfig *config,const adecClosure *c,u32 *handleptr);
/*! \brief \ref adecOpen on a SPURS. */
s32 adecOpenEx(const adecType *type,const adecConfigEx *config,const adecClosure *c,u32 *handleptr);
s32 adecClose(u32 handle);

/*! \brief Start a sequence.
\param handle The decoder.
\param param Pointer to the codec's parameters, for example an \ref adecParamMp3.
*/
s32 adecStartSequence(u32 handle,const void *param);
s32 adecEndSequence(u32 handle);

/*! \brief Decode an access unit. The decoder reads it until \ref ADEC_CALLBACK_AUDONE.
\param handle The decoder.
\param auInfo The access unit.
\return zero if no error, \ref ADEC_ERROR_BUSY if there is too much output waiting to be taken.
*/
s32 adecDecodeAu(u32 handle,const adecAU *auInfo);

/*! \brief Copy the next block of output, and free the decoder's buffer.
\param handle The decoder.
\param buffer Where to, 128-byte aligned; \ref adecPcmItem::size bytes.
\return zero if no error, \ref ADEC_ERROR_EMPTY if there is none.
*/
s32 adecGetPcm(u32 handle,void *buffer);

/*! \brief Get the description of the next block of output. Call it before \ref adecGetPcm.
\param handle The decoder.
\param pcm_item_addr_p Pointer to storage for the address of an \ref adecPcmItem.
\return zero if no error, \ref ADEC_ERROR_EMPTY if there is none.
*/
s32 adecGetPcmItem(u32 handle,u32 *pcm_item_addr_p);

#ifdef __cplusplus
	}
#endif

#endif
