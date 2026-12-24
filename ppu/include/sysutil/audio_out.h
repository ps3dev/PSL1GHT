/*! \file audio_out.h
    \brief Audio output mode management.

    What the console's audio outputs support and how they are set. Playing sound is in
    \ref audio.h. Functions return zero if no error and nonzero otherwise, except those that
    return a number.
*/

#ifndef __LV2_AUDIO_OUT_H__
#define __LV2_AUDIO_OUT_H__

#include <ppu-types.h>

#define AUDIO_OUT_PRIMARY                        0x00
#define AUDIO_OUT_SECONDARY                      0x01

#define AUDIO_OUT_PORT_HDMI                      0x00
#define AUDIO_OUT_PORT_SPDIF                     0x01
#define AUDIO_OUT_PORT_ANALOG                    0x02
#define AUDIO_OUT_PORT_USB                       0x03
#define AUDIO_OUT_PORT_BLUETOOTH                 0x04
#define AUDIO_OUT_PORT_NETWORK                   0x05

#define AUDIO_OUT_OUTPUT_STATE_ENABLED           0x00
#define AUDIO_OUT_OUTPUT_STATE_DISABLED          0x01
#define AUDIO_OUT_OUTPUT_STATE_BUSY              0x02

#define AUDIO_OUT_DEVICE_STATE_UNAVAILABLE       0x00
#define AUDIO_OUT_DEVICE_STATE_AVAILABLE         0x01

#define AUDIO_OUT_CODING_TYPE_LPCM               0x00
#define AUDIO_OUT_CODING_TYPE_AC3                0x01
#define AUDIO_OUT_CODING_TYPE_MPEG1              0x02
#define AUDIO_OUT_CODING_TYPE_MP3                0x03
#define AUDIO_OUT_CODING_TYPE_MPEG2              0x04
#define AUDIO_OUT_CODING_TYPE_AAC                0x05
#define AUDIO_OUT_CODING_TYPE_DTS                0x06
#define AUDIO_OUT_CODING_TYPE_ATRAC              0x07
#define AUDIO_OUT_CODING_TYPE_DOLBY_TRUE_HD      0x08
#define AUDIO_OUT_CODING_TYPE_DOLBY_DIGITAL_PLUS 0x09
#define AUDIO_OUT_CODING_TYPE_DTS_HD_HRA         0x0a
#define AUDIO_OUT_CODING_TYPE_DTS_HD_MA          0x0b
#define AUDIO_OUT_CODING_TYPE_BITSTREAM          0xff

#define AUDIO_OUT_FS_32KHZ                       0x01
#define AUDIO_OUT_FS_44KHZ                       0x02
#define AUDIO_OUT_FS_48KHZ                       0x04
#define AUDIO_OUT_FS_88KHZ                       0x08
#define AUDIO_OUT_FS_96KHZ                       0x10
#define AUDIO_OUT_FS_176KHZ                      0x20
#define AUDIO_OUT_FS_192KHZ                      0x40

#define AUDIO_OUT_CHNUM_2                        0x02
#define AUDIO_OUT_CHNUM_4                        0x04
#define AUDIO_OUT_CHNUM_6                        0x06
#define AUDIO_OUT_CHNUM_8                        0x08

#define AUDIO_OUT_SPEAKER_LAYOUT_DEFAULT         0x00000000
#define AUDIO_OUT_SPEAKER_LAYOUT_2CH             0x00000001
#define AUDIO_OUT_SPEAKER_LAYOUT_6CH_LREClr      0x00010000
#define AUDIO_OUT_SPEAKER_LAYOUT_8CH_LREClrxy    0x40000000

#define AUDIO_OUT_DOWNMIXER_NONE                 0x00
#define AUDIO_OUT_DOWNMIXER_TYPE_A               0x01
#define AUDIO_OUT_DOWNMIXER_TYPE_B               0x02

#define AUDIO_OUT_EVENT_DEVICE_CHANGED           0x00
#define AUDIO_OUT_EVENT_OUTPUT_DISABLED          0x01
#define AUDIO_OUT_EVENT_DEVICE_AUTHENTICATED     0x02
#define AUDIO_OUT_EVENT_OUTPUT_ENABLED           0x03

#define AUDIO_OUT_COPY_CONTROL_COPY_FREE         0x00
#define AUDIO_OUT_COPY_CONTROL_COPY_ONCE         0x01
#define AUDIO_OUT_COPY_CONTROL_COPY_NEVER        0x02

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief A kind of sound an output can play. */
typedef struct _audioOutSoundMode
{
    u8 type;                 /*!< \brief AUDIO_OUT_CODING_TYPE value */
    u8 channel;              /*!< \brief AUDIO_OUT_CHNUM value */
    u8 fs;                   /*!< \brief AUDIO_OUT_FS value: sampling rate */
    u8 reserved;
    u32 layout;              /*!< \brief AUDIO_OUT_SPEAKER_LAYOUT value */
} audioOutSoundMode;

/*! \brief State of an audio output. */
typedef struct _audioOutState
{
    u8 state;                /*!< \brief AUDIO_OUT_OUTPUT_STATE value */
    u8 encoder;              /*!< \brief AUDIO_OUT_CODING_TYPE value */
    u8 reserved[6];
    u32 downMixer;           /*!< \brief AUDIO_OUT_DOWNMIXER value */
    audioOutSoundMode soundMode;
} audioOutState;

/*! \brief A device connected to an audio output. */
typedef struct _audioOutDeviceInfo
{
    u8 portType;             /*!< \brief AUDIO_OUT_PORT value */
    u8 availableModeCount;   /*!< \brief entries of availableModes in use */
    u8 state;                /*!< \brief AUDIO_OUT_DEVICE_STATE value */
    u8 reserved[3];
    u16 latency;
    audioOutSoundMode availableModes[16];
} audioOutDeviceInfo;

/*! \brief Configuration of an audio output. */
typedef struct _audioOutConfiguration
{
    u8 channel;              /*!< \brief AUDIO_OUT_CHNUM value */
    u8 encoder;              /*!< \brief AUDIO_OUT_CODING_TYPE value */
    u8 reserved[10];
    u32 downMixer;           /*!< \brief AUDIO_OUT_DOWNMIXER value */
} audioOutConfiguration;

/*! \brief Options for the configuration: none are known. */
typedef struct _audioOutOption
{
    u32 reserved;
} audioOutOption;

/*! \brief Called on a change to an output, with an AUDIO_OUT_EVENT value. */
typedef s32 (*audioOutCallback)(u32 slot, u32 audioOut, u32 deviceIndex, u32 event, audioOutDeviceInfo *info, void *userData);

/*! \brief Get the state of an audio output.
    \param audioOut \ref AUDIO_OUT_PRIMARY or \ref AUDIO_OUT_SECONDARY.
    \param deviceIndex Device index, 0 for the first.
    \param state Pointer to the state to be updated.
*/
s32 audioOutGetState(u32 audioOut, u32 deviceIndex, audioOutState *state);

/*! \brief Set the configuration of an audio output.
    \param audioOut \ref AUDIO_OUT_PRIMARY or \ref AUDIO_OUT_SECONDARY.
    \param config Pointer to the new configuration.
    \param option NULL, or a pointer to options.
    \param waitForEvent nonzero to return when the change is done, 0 to return at once.
*/
s32 audioOutConfigure(u32 audioOut, audioOutConfiguration *config, audioOutOption *option, u32 waitForEvent);

/*! \brief Get the configuration of an audio output.
    \param audioOut \ref AUDIO_OUT_PRIMARY or \ref AUDIO_OUT_SECONDARY.
    \param config Pointer to the configuration to be updated.
    \param option NULL, or a pointer to the options to be updated.
*/
s32 audioOutGetConfiguration(u32 audioOut, audioOutConfiguration *config, audioOutOption *option);

/*! \brief Get how many devices an audio output has.
    \return the number of devices, or a negative error.
*/
s32 audioOutGetNumberOfDevice(u32 audioOut);

/*! \brief Get what a device connected to an audio output supports. */
s32 audioOutGetDeviceInfo(u32 audioOut, u32 deviceIndex, audioOutDeviceInfo *info);

/*! \brief Get how many channels an audio output can play.
    \param audioOut \ref AUDIO_OUT_PRIMARY or \ref AUDIO_OUT_SECONDARY.
    \param type AUDIO_OUT_CODING_TYPE value.
    \param fs AUDIO_OUT_FS value.
    \param option 0.
    \return the largest number of channels, 0 if it can't play that type at that rate.
*/
s32 audioOutGetSoundAvailability(u32 audioOut, u32 type, u32 fs, u32 option);

/*! \brief Tell whether an audio output can play a number of channels.
    \param audioOut \ref AUDIO_OUT_PRIMARY or \ref AUDIO_OUT_SECONDARY.
    \param type AUDIO_OUT_CODING_TYPE value.
    \param fs AUDIO_OUT_FS value.
    \param ch AUDIO_OUT_CHNUM value.
    \param option 0.
    \return the number of channels, 0 if it can't.
*/
s32 audioOutGetSoundAvailability2(u32 audioOut, u32 type, u32 fs, u32 ch, u32 option);

/*! \brief Set whether the sound may be copied: AUDIO_OUT_COPY_CONTROL value. */
s32 audioOutSetCopyControl(u32 audioOut, u32 control);

/*! \brief Set the function called on changes, from \ref sysUtilCheckCallback.
    \param slot Callback slot.
    \param cbAudio The function.
    \param userData Passed to it.
*/
s32 audioOutRegisterCallback(u32 slot, audioOutCallback cbAudio, void *userData);
s32 audioOutUnregisterCallback(u32 slot);

#ifdef __cplusplus
	}
#endif

#endif
