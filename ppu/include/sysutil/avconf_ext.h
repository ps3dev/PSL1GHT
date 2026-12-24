/*! \file avconf_ext.h
    \brief Extra audio and video settings (libsysutil_avconf_ext).

    Gamma and size of the screen, and the audio devices connected to the console, such as
    microphones and headsets. Load \ref SYSMODULE_AVCONF_EXT first. Functions return zero if no
    error and nonzero otherwise, except those that return a number.
*/

#ifndef __LV2_AVCONF_EXT_H__
#define __LV2_AVCONF_EXT_H__

#include <ppu-types.h>

#define VIDEO_ERROR_ILLEGAL_PARAMETER       0x8002b222
#define VIDEO_ERROR_PARAMETER_OUT_OF_RANGE  0x8002b223
#define VIDEO_ERROR_UNSUPPORTED_VIDEO_OUT   0x8002b225
#define VIDEO_ERROR_VALUE_IS_NOT_SET        0x8002b228

#define AUDIO_OUT_ERROR_ILLEGAL_PARAMETER   0x8002b242
#define AUDIO_OUT_ERROR_DEVICE_NOT_FOUND    0x8002b244

#define AUDIO_IN_ERROR_ILLEGAL_PARAMETER    0x8002b262
#define AUDIO_IN_ERROR_DEVICE_NOT_FOUND     0x8002b264

#define VIDEO_COPY_CONTROL_COPY_FREE        0
#define VIDEO_COPY_CONTROL_COPY_ONCE        1
#define VIDEO_COPY_CONTROL_COPY_NEVER       2

#define AUDIO_OUT_SINGLE_DEVICE_MODE        0
#define AUDIO_OUT_MULTI_DEVICE_MODE         1
#define AUDIO_OUT_MULTI_DEVICE_MODE_2       2

#define AUDIO_IN_SINGLE_DEVICE_MODE         0
#define AUDIO_IN_MULTI_DEVICE_MODE          1
#define AUDIO_IN_MULTI_DEVICE_MODE_2        2
#define AUDIO_IN_MULTI_DEVICE_MODE_10       10

#define AUDIO_IN_PORT_USB                   3
#define AUDIO_IN_PORT_BLUETOOTH             4

#define AUDIO_IN_DEVICE_STATE_UNAVAILABLE   0
#define AUDIO_IN_DEVICE_STATE_AVAILABLE     1

#define AUDIO_IN_CODING_TYPE_LPCM           0

#define AUDIO_IN_CHNUM_NONE                 0
#define AUDIO_IN_CHNUM_1                    1
#define AUDIO_IN_CHNUM_2                    2

#define AUDIO_IN_FS_UNDEFINED               0x00
#define AUDIO_IN_FS_8KHZ                    0x01
#define AUDIO_IN_FS_12KHZ                   0x02
#define AUDIO_IN_FS_16KHZ                   0x04
#define AUDIO_IN_FS_24KHZ                   0x08
#define AUDIO_IN_FS_32KHZ                   0x10
#define AUDIO_IN_FS_48KHZ                   0x20

/*! \brief Most devices \ref audioInGetAvailableDeviceInfo and \ref audioOutGetAvailableDeviceInfo take. */
#define AUDIO_DEVICES_MAX                   16

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief A kind of sound a device supports. */
typedef struct _audioDeviceSoundMode
{
    u8 type;                 /*!< \brief AUDIO_IN_CODING_TYPE or AUDIO_OUT_CODING_TYPE value */
    u8 channel;              /*!< \brief number of channels */
    u16 fs;                  /*!< \brief AUDIO_IN_FS or AUDIO_OUT_FS values: sampling rates */
    u8 reserved[4];
} audioDeviceSoundMode;

/*! \brief An audio device, input or output. */
typedef struct _audioDeviceInfo
{
    u8 portType;             /*!< \brief AUDIO_IN_PORT or AUDIO_OUT_PORT value */
    u8 availableModeCount;   /*!< \brief entries of availableModes in use */
    u8 state;                /*!< \brief AUDIO_IN_DEVICE_STATE or AUDIO_OUT_DEVICE_STATE value */
    u8 deviceNumber;
    u8 reserved[12];
    u64 deviceId;
    u64 type;
    char name[64];           /*!< \brief not terminated if it is 64 characters long */
    audioDeviceSoundMode availableModes[16];
} audioDeviceInfo;

/*! \brief Settings of a device to register. */
typedef struct _audioDeviceConfiguration
{
    u8 volume;               /*!< \brief for inputs, from 1 (soft) to 5 (loud) */
    u8 reserved[31];
} audioDeviceConfiguration;

/*! \brief Get the gamma of a video output.
    \param videoOut \ref VIDEO_PRIMARY.
    \param gamma Pointer to storage for the gamma.
*/
s32 videoGetGamma(u32 videoOut, f32 *gamma);

/*! \brief Set the gamma of a video output.
    \param videoOut \ref VIDEO_PRIMARY.
    \param gamma The gamma, from 0.8 to 1.2.
*/
s32 videoSetGamma(u32 videoOut, f32 gamma);

/*! \brief Get the size of the screen, which the user sets for 3D.
    \param videoOut \ref VIDEO_PRIMARY.
    \param screenSize Pointer to storage for the diagonal, in inches.
    \return zero if no error, \ref VIDEO_ERROR_VALUE_IS_NOT_SET if it isn't set.
*/
s32 videoGetScreenSize(u32 videoOut, f32 *screenSize);

/*! \brief Convert the colours of a cursor image to match those of the display buffer.
    \param videoOut \ref VIDEO_PRIMARY.
    \param displayFormat The display buffer's VIDEO_BUFFER_FORMAT value.
    \param gamma The gamma, from 0.8 to 1.2.
    \param sourceFormat The image's format: must be \ref VIDEO_BUFFER_FORMAT_XRGB.
    \param src The image.
    \param dest Where to store the converted image.
    \param num Number of pixels.
*/
s32 videoConvertCursorColor(u32 videoOut, s32 displayFormat, f32 gamma, s32 sourceFormat, const void *src, u32 *dest, s32 num);

/*! \brief Set whether the picture may be copied.
    \param videoOut \ref VIDEO_PRIMARY or \ref VIDEO_SECONDARY.
    \param control VIDEO_COPY_CONTROL value.
*/
s32 videoSetCopyControl(u32 videoOut, u32 control);

/*! \brief Get what an audio output device supports.
    \param deviceNumber The device.
    \param deviceIndex 0.
    \param info Pointer to the information to be updated.
*/
s32 audioOutGetDeviceInfo2(u32 deviceNumber, u32 deviceIndex, audioDeviceInfo *info);

/*! \brief List the audio output devices.
    \param count Entries in the list, at most \ref AUDIO_DEVICES_MAX. All of them are written.
    \param info The list.
    \return the number of devices, or a negative error.
*/
s32 audioOutGetAvailableDeviceInfo(u32 count, audioDeviceInfo *info);

/*! \brief Set whether several audio output devices are used: AUDIO_OUT_..._DEVICE_MODE value. */
s32 audioOutSetDeviceMode(u32 deviceMode);

/*! \brief Register an audio output device.
    \param deviceType The device's type, from its information.
    \param name The device's name, from its information.
    \param option NULL.
    \param config Pointer to the settings.
    \return the device number, or a negative error.
*/
s32 audioOutRegisterDevice(u64 deviceType, const char *name, void *option, audioDeviceConfiguration *config);
s32 audioOutUnregisterDevice(u32 deviceNumber);

/*! \brief Get what an audio input device supports.
    \param deviceNumber The device.
    \param deviceIndex 0.
    \param info Pointer to the information to be updated.
*/
s32 audioInGetDeviceInfo(u32 deviceNumber, u32 deviceIndex, audioDeviceInfo *info);

/*! \brief List the audio input devices.
    \param count Entries in the list, at most \ref AUDIO_DEVICES_MAX. All of them are written.
    \param info The list.
    \return the number of devices, or a negative error.
*/
s32 audioInGetAvailableDeviceInfo(u32 count, audioDeviceInfo *info);

/*! \brief Set whether several audio input devices are used: AUDIO_IN_..._DEVICE_MODE value. */
s32 audioInSetDeviceMode(u32 deviceMode);

/*! \brief Register an audio input device.
    \param deviceType The device's type, from its information.
    \param name The device's name, from its information.
    \param option NULL.
    \param config Pointer to the settings.
    \return the device number, or a negative error.
*/
s32 audioInRegisterDevice(u64 deviceType, const char *name, void *option, audioDeviceConfiguration *config);
s32 audioInUnregisterDevice(u32 deviceNumber);

#ifdef __cplusplus
	}
#endif

#endif
