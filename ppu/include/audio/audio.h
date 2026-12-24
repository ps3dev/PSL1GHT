/*! \file audio.h
\brief Audio library.

This library manages communications of the application with the system
audio server. It basically allows the application to play raw PCM audio
by filling a circular buffer.

To play audio, follow these steps:
 - Initialize the audio system for the application (\ref audioInit).
 - Open an audio port with \ref audioPortOpen, which returns a unique port number.
 - Allocate a \ref audioPortConfig object with \ref audioGetPortConfig.
 - Create a notify event queue (\ref audioCreateNotifyEventQueue).
 - Set the created event queue as the current event queue
   (\ref audioSetNotifyEventQueue).
 - Eventually drain the existing events in the queue (\ref sysEventQueueDrain).
 - Start the audio port (\ref audioPortStart).
 - As soon as you receive an event from the notify event queue
   (\ref sysEventQueueReceive), you can write
   the next block into the buffer. The first block number is 0, the following
   is 1, and so on until you reach the number of allocated blocks (specified
   in the audioPortParam::numBlocks value you provide when you call \ref
   audioPortOpen), then the block number returns to 0. The address of block 0
   is the \ref audioPortConfig::audioDataStart "audioDataStart" field of the
   \ref audioPortConfig structure. Then the address of block \c x is
   <code>audioDataStart + x * numChannels * AUDIO_BLOCK_SAMPLES *
   sizeof(float)</code>. The size of each block in bytes is
   <code>numChannels * AUDIO_BLOCK_SAMPLES * sizeof(float)</code>.

To stop playing audio, the steps are:
 - Stop the audio port (\ref audioPortStop).
 - Unset the current event queue (\ref audioRemoveNotifyEventQueue).
 - Close the audio port (\ref audioPortClose).
 - Destroy the event queue (\ref sysEventQueueDestroy).
 - Quit the audio system (\ref audioQuit).

The PCM audio sample format is 32-bit floating point where sample values vary
from -1 to 1. Samples are interlaced: for instance in stereo mode, even sample
positions correspond to the left channel, and odd ones correspond to the right
channel.
*/

#ifndef __LV2_AUDIO_H__
#define __LV2_AUDIO_H__

#include <sys/event_queue.h>

/*! \brief Number of samples in an audio block. */
#define AUDIO_BLOCK_SAMPLES				256

/*! \brief Audio port is ready to play. */
#define AUDIO_STATUS_READY				1
/*! \brief Audio port is playing. */
#define AUDIO_STATUS_RUN				2
/*! \brief Audio port has been closed. */
#define AUDIO_STATUS_CLOSE				0x1010

/*! \brief 2-channel (stereo) output. */
#define AUDIO_PORT_2CH					2
/*! \brief 8-channel output. */
#define AUDIO_PORT_8CH					8

/*! \brief Set initial output level. */
#define AUDIO_PORT_INITLEVEL			0x1000

/*! \brief 8 blocks are allocated in the audio buffer */
#define AUDIO_BLOCK_8					8
/*! \brief 16 blocks are allocated in the audio buffer */
#define AUDIO_BLOCK_16					16
/*! \brief 32 blocks are allocated in the audio buffer */
#define AUDIO_BLOCK_32					32

/*! \brief The event queue is for an SPU, for \ref audioCreateNotifyEventQueueEx. */
#define AUDIO_CREATEEVENTFLAG_SPU		0x00000001

/*! \brief Send an event every 2 blocks, for \ref audioSetNotifyEventQueueEx. */
#define AUDIO_EVENTFLAG_DECIMATE_2		0x08000000
/*! \brief Send an event every 4 blocks. */
#define AUDIO_EVENTFLAG_DECIMATE_4		0x10000000
/*! \brief Send events for the headphone output. */
#define AUDIO_EVENTFLAG_HEADPHONE		0x20000000
/*! \brief Send no mix events. */
#define AUDIO_EVENTFLAG_NOMIX			0x40000000
/*! \brief Send mix events before the mix, which waits for \ref audioSendAck. */
#define AUDIO_EVENTFLAG_BEFOREMIX		0x80000000

/*! \brief Device number of the primary output for \ref audioSetPersonalDevice. */
#define AUDIO_PERSONAL_DEVICE_PRIMARY	0x8000

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief Audio port parameter data structure. */
typedef struct _audio_port_param
{
	/*! \brief Number of channels.

	Possible values are:
	- \ref AUDIO_PORT_2CH
	- \ref AUDIO_PORT_8CH
	*/
	u64 numChannels;
	/*! \brief Number of blocks in audio buffer.

	Possible values are:
	- \ref AUDIO_BLOCK_8
	- \ref AUDIO_BLOCK_16
	- \ref AUDIO_BLOCK_32
	*/
	u64 numBlocks;

	/*! \brief Special attributes.

	This value must be either 0 or \ref AUDIO_PORT_INITLEVEL.
	*/
	u64 attrib;

	/*! \brief Initial volume.

	Valid only if \ref attrib was set to \ref AUDIO_PORT_INITLEVEL.

	Possible values vary from 0 to 1.
	*/
	f32 level;
} audioPortParam;

/*! \brief Audio port config data structure. */
typedef struct _audio_port_config
{
	u32 readIndex;			/*!< \brief index of currently read block in audio port buffer */
	/*! \brief audio port status

	Possible values are:
	- \ref AUDIO_STATUS_READY
	- \ref AUDIO_STATUS_RUN
	- \ref AUDIO_STATUS_CLOSE
	*/
	u32 status;
	u64 channelCount;		/*!< \brief number of channels */
	/*! \brief number of blocks

	Possible values are:
	- \ref AUDIO_BLOCK_8
	- \ref AUDIO_BLOCK_16
	- \ref AUDIO_BLOCK_32
	*/
	u64 numBlocks;
	u32 portSize;			/*!< \brief port size */
	u32 audioDataStart;		/*!< \brief start address of audio port buffer */
} audioPortConfig;

/*! \brief Initialize audio subsystem.
\return zero if no error, nonzero otherwise.
*/
s32 audioInit();

/*! \brief Initialize audio subsystem.
\return zero if no error, nonzero otherwise.
*/
s32 audioQuit();

/*! \brief Open audio port.
\param param Pointer to and audio port parameter data structure.
\param portNum Pointer to storage for the returned port id.
\return zero if no error, nonzero otherwise.
*/
s32 audioPortOpen(audioPortParam *param,u32 *portNum);

/*! \brief Start playing on audio port.
\param portNum Port id as returned by \ref audioPortOpen.
\return zero if no error, nonzero otherwise.
*/
s32 audioPortStart(u32 portNum);

/*! \brief Stop playing on audio port.
\param portNum Port id as returned by \ref audioPortOpen.
\return zero if no error, nonzero otherwise.
*/
s32 audioPortStop(u32 portNum);

/*! \brief Get config of opened audio port.
\param portNum Port id as returned by \ref audioPortOpen.
\param config Pointer to the port config structure to be updated.
\return zero if no error, nonzero otherwise.
*/
s32 audioGetPortConfig(u32 portNum,audioPortConfig *config);

/*! \brief Close an opened audio port.
\param portNum Port id as returned by \ref audioPortOpen.
\return zero if no error, nonzero otherwise.
*/
s32 audioPortClose(u32 portNum);

/*! \brief Create a notify event queue for audio events.
\param eventQ Pointer to the event queue object to be updated.
\param queueKey Pointer to storage for the returned queue key.
\return zero if no error, nonzero otherwise.
*/
s32 audioCreateNotifyEventQueue(sys_event_queue_t *eventQ,sys_ipc_key_t *queueKey);

/*! \brief Set the current event queue for audio events.
\param queueKey The queue key value (musthave been created using
   \ref audioCreateNotifyEventQueue).
\return zero if no error, nonzero otherwise.
*/
s32 audioSetNotifyEventQueue(sys_ipc_key_t queueKey);

/*! \brief Disconnect the current event queue from the audio subsystem.
\param queueKey The queue key value (must have been created using
   \ref audioCreateNotifyEventQueue).
\return zero if no error, nonzero otherwise.
*/
s32 audioRemoveNotifyEventQueue(sys_ipc_key_t queueKey);

/*! \brief Create a notify event queue for audio events, with flags.
\param eventQ Pointer to the event queue object to be updated.
\param queueKey Pointer to storage for the returned queue key.
\param flags 0 or \ref AUDIO_CREATEEVENTFLAG_SPU.
\return zero if no error, nonzero otherwise.
*/
s32 audioCreateNotifyEventQueueEx(sys_event_queue_t *eventQ,sys_ipc_key_t *queueKey,u32 flags);

/*! \brief Set the current event queue for audio events, with flags.
\param queueKey The queue key value.
\param flags 0 or a combination of the AUDIO_EVENTFLAG values.
\return zero if no error, nonzero otherwise.
*/
s32 audioSetNotifyEventQueueEx(sys_ipc_key_t queueKey,u32 flags);

/*! \brief Disconnect an event queue set with \ref audioSetNotifyEventQueueEx.
\param queueKey The queue key value.
\param flags The flags it was set with.
\return zero if no error, nonzero otherwise.
*/
s32 audioRemoveNotifyEventQueueEx(sys_ipc_key_t queueKey,u32 flags);

/*! \brief Say that the data for a mix is ready, on a queue set with \ref AUDIO_EVENTFLAG_BEFOREMIX.
\param data3 The third data value of the event received.
\return zero if no error, nonzero otherwise.
*/
s32 audioSendAck(u64 data3);

/*! \brief Get the tag of a block of an audio port.
\param portNum Port id as returned by \ref audioPortOpen.
\param blockNo Index of the block in the port's buffer.
\param tag Pointer to storage for the tag.
\return zero if no error, nonzero otherwise.
*/
s32 audioGetPortBlockTag(u32 portNum,u64 blockNo,u64 *tag);

/*! \brief Get the time a block is played at.
\param portNum Port id as returned by \ref audioPortOpen.
\param tag The block's tag, from \ref audioGetPortBlockTag.
\param stamp Pointer to storage for the system time, in microseconds.
\return zero if no error, nonzero otherwise.
*/
s32 audioGetPortTimestamp(u32 portNum,u64 tag,u64 *stamp);

/*! \brief Set the volume of an audio port.
\param portNum Port id as returned by \ref audioPortOpen.
\param level The volume, from 0 to 1.
\return zero if no error, nonzero otherwise.
*/
s32 audioSetPortLevel(u32 portNum,f32 level);

/*! \brief Add one block of samples to what an audio port plays next.
\param portNum Port id as returned by \ref audioPortOpen.
\param src Samples for as many channels as the port has, interleaved.
\param samples Samples per channel: must be \ref AUDIO_BLOCK_SAMPLES.
\param volume Factor for the samples.
\return zero if no error, nonzero otherwise.
*/
s32 audioAddData(u32 portNum,f32 *src,u32 samples,f32 volume);

/*! \brief Add one block of stereo samples to what an audio port plays next, whatever channels it has.
\param portNum Port id as returned by \ref audioPortOpen.
\param src Stereo samples, interleaved.
\param samples Samples per channel: must be \ref AUDIO_BLOCK_SAMPLES.
\param volume Factor for the samples.
\return zero if no error, nonzero otherwise.
*/
s32 audioAdd2chData(u32 portNum,f32 *src,u32 samples,f32 volume);

/*! \brief Add one block of 5.1 samples to what an audio port of 8 channels plays next.
\param portNum Port id as returned by \ref audioPortOpen.
\param src Samples for 6 channels, interleaved: \ref AUDIO_BLOCK_SAMPLES of each, in the order
   front left, centre, front right, surround left, surround right, LFE.
\param volume Factor for the samples.
\return zero if no error, nonzero otherwise.
*/
s32 audioAdd6chData(u32 portNum,f32 *src,f32 volume);

/*! \brief Set the volume of an accessory's speaker.
\param devNum The accessory's number.
\param volume The volume, from 0 to 1.
\return zero if no error, nonzero otherwise.
*/
s32 audioMiscSetAccessoryVolume(u32 devNum,f32 volume);

/*! \brief Send a personal audio stream to a device.
\param stream The stream, from 0 to 3.
\param device The device, from 0 to 4, or \ref AUDIO_PERSONAL_DEVICE_PRIMARY.
\return zero if no error, nonzero otherwise.
*/
s32 audioSetPersonalDevice(s32 stream,s32 device);

/*! \brief Undo \ref audioSetPersonalDevice.
\param stream The stream, from 0 to 3.
\return zero if no error, nonzero otherwise.
*/
s32 audioUnsetPersonalDevice(s32 stream);

#ifdef __cplusplus
	}
#endif

#endif
