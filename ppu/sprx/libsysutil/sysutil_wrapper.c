#include <stdio.h>
#include <stdlib.h>
#include <ppu-asm.h>

#include <sysutil/msg.h>
#include <sysutil/sysutil.h>
#include <sysutil/save.h>
#include <sysutil/game.h>
#include <sysutil/disc.h>
#include <sysutil/video.h>
#include <sysutil/trophy.h>

/* sysUtil functions */
extern s32 sysUtilRegisterCallbackEx(s32 slot,opd32 *opd,void *usrdata);

/* msgDialog functions */
extern s32 msgDialogOpenEx(msgType type,const char *msg,opd32 *func,void *usrData,void *unused);
extern s32 msgDialogOpen2Ex(msgType type,const char *msg,opd32 *func,void *usrData,void *unused);
extern s32 msgDialogOpenErrorCodeEx(u32 errorCode,opd32 *func,void *usrData,void *unused);

/* sysSave functions */
extern s32 sysSaveListLoad2Ex (u32 version, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, opd32 *listCb, opd32 *statusCb,
    opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveListSave2Ex (u32 version, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, opd32 *listCb, opd32 *statusCb,
    opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveListAutoLoadEx (u32 version, sysSaveErrorDialogMode errorDialogMode,
    sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings,
    opd32 *fixedCb, opd32 *statusCb, opd32 *fileCb,
    sys_mem_container_t container,  void *user_data);
extern s32 sysSaveListAutoSaveEx (u32 version, sysSaveErrorDialogMode errorDialogMode,
    sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings,
    opd32 *fixedCb, opd32 *statusCb, opd32 *fileCb,
    sys_mem_container_t container, void *user_data);
extern s32 sysSaveFixedLoad2Ex (u32 version, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *statusCb,
    opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveFixedSave2Ex (u32 version, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *statusCb,
    opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveAutoLoad2Ex (s32 version, const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveBufferSettings *bufferSettings, opd32 *statusCb, opd32 *fileCb,
    sys_mem_container_t container, void *user_data);
extern s32 sysSaveAutoSave2Ex (s32 version, const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveBufferSettings *bufferSettings,
    opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveListLoadEx(u32 version, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *listCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container);
extern s32 sysSaveListSaveEx(u32 version, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *listCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container);
extern s32 sysSaveFixedLoadEx(u32 version, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container);
extern s32 sysSaveFixedSaveEx(u32 version, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container);
extern s32 sysSaveAutoLoadEx(u32 version, const char *directoryName, sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container);
extern s32 sysSaveAutoSaveEx(u32 version, const char *directoryName, sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container);
extern s32 sysSaveFixedDeleteEx(sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserListLoadEx(u32 version, u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *listCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserListSaveEx(u32 version, u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *listCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserFixedLoadEx(u32 version, u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserFixedSaveEx(u32 version, u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserListAutoLoadEx(u32 version, u32 userId, sysSaveErrorDialogMode errorDialogMode, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserListAutoSaveEx(u32 version, u32 userId, sysSaveErrorDialogMode errorDialogMode, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserAutoLoadEx(u32 version, u32 userId, const char *directoryName, sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserAutoSaveEx(u32 version, u32 userId, const char *directoryName, sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings, opd32 *statusCb, opd32 *fileCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserFixedDeleteEx(u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *fixedCb, opd32 *doneCb, sys_mem_container_t container, void *user_data);


/* sysGame functions */
extern s32 sysGameThemeInstallFromBufferEx(u32 fileSize, u32 bufSize, void *buf, opd32 *themeCb, u32 option);
extern s32 sysGameDiscRegisterDiscChangeCallbackEx(sysGameDiscEjectCallback cbEject,sysGameDiscInsertCallback cbInsert);

/* Disc utility support */
extern s32 sysDiscRegisterDiscChangeCallbackEx(opd32 *cbEject,opd32 *cbInsert);

/* video system function */
extern s32 videoRegisterCallbackEx(u32 slot, opd32 *cbVideo, void *userData);

/* trophy functions */
extern s32 sysTrophyRegisterContextEx(sysTrophyContext context, sysTrophyHandle handle,
                                      opd32 *cb, void *arg, u64 options);

/* sysUtil wrapper functions */
s32 sysUtilRegisterCallback(s32 slot,sysutilCallback cb,void *usrdata)
{
	return sysUtilRegisterCallbackEx(slot, (opd32*)__get_opd32(cb),usrdata);
}

/* msgDialog wraper functions */
s32 msgDialogOpen(msgType type,const char *msg,msgDialogCallback cb,void *usrData,void *unused)
{
	return msgDialogOpenEx(type,msg,(opd32*)__get_opd32(cb),usrData,unused);
}

s32 msgDialogOpen2(msgType type,const char *msg,msgDialogCallback cb,void *usrData,void *unused)
{
	return msgDialogOpen2Ex(type,msg,(opd32*)__get_opd32(cb),usrData,unused);
}

s32 msgDialogOpenErrorCode(u32 errorCode,msgDialogCallback cb,void *usrData,void *unused)
{
	return msgDialogOpenErrorCodeEx(errorCode,(opd32*)__get_opd32(cb),usrData,unused);
}

/* sysSave wrapper functions */
s32 sysSaveListLoad2 (u32 version,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveListCallback listCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data)
{
  return sysSaveListLoad2Ex(version,
      listSettings, bufferSettings,
      (opd32*) __get_opd32(listCb),
      (opd32*) __get_opd32(statusCb),
      (opd32*) __get_opd32(fileCb),
      container, user_data);
}

s32 sysSaveListSave2 (u32 version,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveListCallback listCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data)
{
  return sysSaveListSave2Ex (version,
      listSettings, bufferSettings,
      (opd32*) __get_opd32(listCb),
      (opd32*) __get_opd32(statusCb),
      (opd32*) __get_opd32(fileCb),
      container, user_data);
}

s32 sysSaveListAutoLoad (u32 version,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data)
{
  return sysSaveListAutoLoadEx (version,
      errorDialogMode,listSettings, bufferSettings,
      (opd32*) __get_opd32(fixedCb),
      (opd32*) __get_opd32(statusCb),
      (opd32*) __get_opd32(fileCb),
      container, user_data);
}

s32 sysSaveListAutoSave (u32 version,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data)
{
  return sysSaveListAutoSaveEx (version,
      errorDialogMode, listSettings, bufferSettings,
      (opd32*) __get_opd32(fixedCb),
      (opd32*) __get_opd32(statusCb),
      (opd32*) __get_opd32(fileCb),
      container, user_data);
}

s32 sysSaveFixedLoad2 (u32 version,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data)
{
  return sysSaveFixedLoad2Ex (version,
      listSettings, bufferSettings,
      (opd32*) __get_opd32(fixedCb),
      (opd32*) __get_opd32(statusCb),
      (opd32*) __get_opd32(fileCb),
      container, user_data);
}

s32 sysSaveFixedSave2 (u32 version,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data)
{
  return sysSaveFixedSave2Ex (version,
      listSettings, bufferSettings,
      (opd32*) __get_opd32(fixedCb),
      (opd32*) __get_opd32(statusCb),
      (opd32*) __get_opd32(fileCb),
      container, user_data);
}

s32 sysSaveAutoLoad2 (s32 version,
    const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveBufferSettings *bufferSettings,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data)
{
  return sysSaveAutoLoad2Ex (version,
      directoryName, errorDialogMode, bufferSettings,
      (opd32*) __get_opd32(statusCb),
      (opd32*) __get_opd32(fileCb),
      container, user_data);
}

s32 sysSaveAutoSave2 (s32 version,
    const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveBufferSettings *bufferSettings,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data)
{
  return sysSaveAutoSave2Ex (version,
      directoryName, errorDialogMode, bufferSettings,
      (opd32*) __get_opd32(statusCb),
      (opd32*) __get_opd32(fileCb),
      container, user_data);
}

s32 sysSaveListLoad(u32 version, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container)
{
	return sysSaveListLoadEx(version, listSettings, bufferSettings, (opd32*)__get_opd32(listCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container);
}

s32 sysSaveListSave(u32 version, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container)
{
	return sysSaveListSaveEx(version, listSettings, bufferSettings, (opd32*)__get_opd32(listCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container);
}

s32 sysSaveFixedLoad(u32 version, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container)
{
	return sysSaveFixedLoadEx(version, listSettings, bufferSettings, (opd32*)__get_opd32(fixedCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container);
}

s32 sysSaveFixedSave(u32 version, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container)
{
	return sysSaveFixedSaveEx(version, listSettings, bufferSettings, (opd32*)__get_opd32(fixedCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container);
}

s32 sysSaveAutoLoad(u32 version, const char *directoryName, sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container)
{
	return sysSaveAutoLoadEx(version, directoryName, errorDialogMode, bufferSettings, (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container);
}

s32 sysSaveAutoSave(u32 version, const char *directoryName, sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container)
{
	return sysSaveAutoSaveEx(version, directoryName, errorDialogMode, bufferSettings, (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container);
}

s32 sysSaveFixedDelete(sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveFixedDeleteEx(listSettings, bufferSettings, (opd32*)__get_opd32(fixedCb), (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveUserListLoad(u32 version, u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserListLoadEx(version, userId, listSettings, bufferSettings, (opd32*)__get_opd32(listCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container, user_data);
}

s32 sysSaveUserListSave(u32 version, u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserListSaveEx(version, userId, listSettings, bufferSettings, (opd32*)__get_opd32(listCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container, user_data);
}

s32 sysSaveUserFixedLoad(u32 version, u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserFixedLoadEx(version, userId, listSettings, bufferSettings, (opd32*)__get_opd32(fixedCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container, user_data);
}

s32 sysSaveUserFixedSave(u32 version, u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserFixedSaveEx(version, userId, listSettings, bufferSettings, (opd32*)__get_opd32(fixedCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container, user_data);
}

s32 sysSaveUserListAutoLoad(u32 version, u32 userId, sysSaveErrorDialogMode errorDialogMode, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserListAutoLoadEx(version, userId, errorDialogMode, listSettings, bufferSettings, (opd32*)__get_opd32(fixedCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container, user_data);
}

s32 sysSaveUserListAutoSave(u32 version, u32 userId, sysSaveErrorDialogMode errorDialogMode, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserListAutoSaveEx(version, userId, errorDialogMode, listSettings, bufferSettings, (opd32*)__get_opd32(fixedCb), (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container, user_data);
}

s32 sysSaveUserAutoLoad(u32 version, u32 userId, const char *directoryName, sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserAutoLoadEx(version, userId, directoryName, errorDialogMode, bufferSettings, (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container, user_data);
}

s32 sysSaveUserAutoSave(u32 version, u32 userId, const char *directoryName, sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings, sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserAutoSaveEx(version, userId, directoryName, errorDialogMode, bufferSettings, (opd32*)__get_opd32(statusCb), (opd32*)__get_opd32(fileCb), container, user_data);
}

s32 sysSaveUserFixedDelete(u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserFixedDeleteEx(userId, listSettings, bufferSettings, (opd32*)__get_opd32(fixedCb), (opd32*)__get_opd32(doneCb), container, user_data);
}


/* game utility support */
s32 sysGameThemeInstallFromBuffer(u32 fileSize, u32 bufSize, void *buf, sysGameThemeInstallCallback themeCb, u32 option)
{
	return sysGameThemeInstallFromBufferEx(fileSize,bufSize,buf,(opd32*)__get_opd32(themeCb),option);
}

s32 sysGameDiscRegisterDiscChangeCallback(sysDiscEjectCallback cbEject,sysDiscInsertCallback cbInsert)
{
        return sysDiscRegisterDiscChangeCallbackEx((opd32*)__get_opd32(cbEject),(opd32*)__get_opd32(cbInsert));
}

/* Disc utility support */
s32 sysDiscRegisterDiscChangeCallback(sysDiscEjectCallback cbEject,sysDiscInsertCallback cbInsert)
{
	return sysDiscRegisterDiscChangeCallbackEx((opd32*)__get_opd32(cbEject),(opd32*)__get_opd32(cbInsert));
}

/* video system functions */
s32 videoRegisterCallback(u32 slot, videoCallback cbVideo, void *userData)
{
    return videoRegisterCallbackEx(slot, (opd32*)__get_opd32(cbVideo), userData);
}

/* trophy wrapper functions */
s32 sysTrophyRegisterContext(sysTrophyContext context, sysTrophyHandle handle,
                             sysTrophyStatusCallback cb, void *arg, u64 options)
{
	return sysTrophyRegisterContextEx(context, handle, (opd32*)__get_opd32(cb), arg, options);
}
