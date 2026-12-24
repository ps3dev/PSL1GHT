/*! \file lv2/rsxaudio.h
 \brief Direct access to the audio hardware (system calls 650 to 659).

 The interface libaudio itself is built on; programs normally use \ref audio.h. Functions return
 zero if no error, nonzero otherwise.
*/

#ifndef __LV2_RSXAUDIO_H__
#define __LV2_RSXAUDIO_H__

#include <ppu-types.h>

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief Create an rsxaudio object.
\param handle Pointer to storage for its handle, which the other functions take.
*/
s32 sysRsxAudioInitialize(u32 *handle);
s32 sysRsxAudioFinalize(u32 handle);

/*! \brief Map the object's shared memory.
\param handle The object's handle.
\param addr Pointer to storage for its address.
*/
s32 sysRsxAudioImportSharedMemory(u32 handle,u64 *addr);
s32 sysRsxAudioUnimportSharedMemory(u32 handle,u64 *addr);

s32 sysRsxAudioCreateConnection(u32 handle);
s32 sysRsxAudioCloseConnection(u32 handle);

s32 sysRsxAudioPrepareProcess(u32 handle);
s32 sysRsxAudioStartProcess(u32 handle);
s32 sysRsxAudioStopProcess(u32 handle);

s32 sysRsxAudioGetDmaParam(u32 handle,u32 flag,u64 *param);

#ifdef __cplusplus
	}
#endif

#endif
