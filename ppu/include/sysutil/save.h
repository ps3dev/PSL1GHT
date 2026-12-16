#ifndef __LV2_SYSUTIL_SAVE_H__
#define __LV2_SYSUTIL_SAVE_H__

#include <ppu-types.h>
#include <time.h>

/* Maximum string/array sizes */
#define SYS_SAVE_MAX_DIRECTORY_NAME		32
#define SYS_SAVE_MAX_FILE_NAME			13
#define SYS_SAVE_DIRECTORY_LIST_MAX		2048
#define SYS_SAVE_CUSTOM_ERROR_MESSAGE_MAX	256
#define SYS_SAVE_MAX_LIST_PARAMETER		8
#define SYS_SAVE_MAX_TITLE			128
#define SYS_SAVE_MAX_SUBTITLE			128
#define SYS_SAVE_MAX_DETAIL			1024
#define SYS_SAVE_MAX_PROTECTED_FILE_ID		16

/* Current version value for the save data */
#define SYS_SAVE_CURRENT_VERSION 0

/* Result values for the callback */
#define SYS_SAVE_CALLBACK_RESULT_DONE		1
#define SYS_SAVE_CALLBACK_RESULT_CONTINUE 	0
#define SYS_SAVE_CALLBACK_RESULT_NO_SPACE_LEFT	-1
#define SYS_SAVE_CALLBACK_RESULT_ERROR		-2
#define SYS_SAVE_CALLBACK_RESULT_CORRUPTED	-3
#define SYS_SAVE_CALLBACK_RESULT_NOT_FOUND	-4
#define SYS_SAVE_CALLBACK_RESULT_ERROR_CUSTOM	-5

/* Flags for the binding information */
#define SYS_SAVE_BIND_NO_ERROR		0x00
#define SYS_SAVE_BIND_ANOTHER_CONSOLE	0x01
#define SYS_SAVE_BIND_ANOTHER_DISC	0x02
#define SYS_SAVE_BIND_ANOTHER_APP	0x04
#define SYS_SAVE_BIND_NO_USER_INFO	0x08
#define SYS_SAVE_BIND_OTHER_USER	0x10

/* Return values from the API calls */
#define SYS_SAVE_RETURN_DONE			0
#define SYS_SAVE_RETURN_CANCELED		1
#define SYS_SAVE_RETURN_ERROR			0x8002b400

#define SYS_SAVE_RETURN_ERROR_CALLBACK		(SYS_SAVE_RETURN_ERROR | 1)
#define SYS_SAVE_RETURN_ERROR_HDD_ERROR		(SYS_SAVE_RETURN_ERROR | 2)
#define SYS_SAVE_RETURN_ERROR_INTERNAL		(SYS_SAVE_RETURN_ERROR | 3)
#define SYS_SAVE_RETURN_ERROR_INVALID_ARG	(SYS_SAVE_RETURN_ERROR | 4)
#define SYS_SAVE_RETURN_ERROR_NO_SPACE_LEFT	(SYS_SAVE_RETURN_ERROR | 5)
#define SYS_SAVE_RETURN_ERROR_CORRUPTED		(SYS_SAVE_RETURN_ERROR | 6)
#define SYS_SAVE_RETURN_ERROR_FAILED		(SYS_SAVE_RETURN_ERROR | 7)
#define SYS_SAVE_RETURN_ERROR_ALREADY_IN_USE	(SYS_SAVE_RETURN_ERROR | 8)

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  SYS_SAVE_SORT_TYPE_TIMESTAMP = 0,
  SYS_SAVE_SORT_TYPE_TITLE,
} sysSaveSortType;

typedef enum {
  SYS_SAVE_SORT_ORDER_DESCENDING = 0,
  SYS_SAVE_SORT_ORDER_ASCENDING,
} sysSaveSortOrder;

typedef enum {
  SYS_SAVE_FOCUS_POSITION_DIRECTORY_NAME = 0,
  SYS_SAVE_FOCUS_POSITION_LIST_HEAD,
  SYS_SAVE_FOCUS_POSITION_LIST_TAIL,
  SYS_SAVE_FOCUS_POSITION_LATEST,
  SYS_SAVE_FOCUS_POSITION_OLDEST,
  SYS_SAVE_FOCUS_POSITION_NEW_SAVE,
} sysSaveFocusPosition;

typedef enum {
  SYS_SAVE_NEW_SAVE_POSITION_TOP = 0,
  SYS_SAVE_NEW_SAVE_POSITION_BOTTOM,
} sysSaveNewSavePosition;


typedef enum {
  SYS_SAVE_FILETYPE_PROTECTED_FILE = 0,
  SYS_SAVE_FILETYPE_STANDARD_FILE,
  SYS_SAVE_FILETYPE_CONTENT_ICON0,
  SYS_SAVE_FILETYPE_CONTENT_ICON1,
  SYS_SAVE_FILETYPE_CONTENT_PIC1,
  SYS_SAVE_FILETYPE_CONTENT_SND0,
} sysSaveFileType;

typedef enum {
  SYS_SAVE_RECREATE_MODE_OVERWRITE_CORRUPTED = 0,
  SYS_SAVE_RECREATE_MODE_OVERWRITE_NOT_CORRUPTED,
  SYS_SAVE_RECREATE_MODE_DELETE
} sysSaveRecreateMode;

typedef enum {
  SYS_SAVE_FILE_OPERATION_READ = 0,
  SYS_SAVE_FILE_OPERATION_WRITE,
  SYS_SAVE_FILE_OPERATION_DELETE,
} sysSaveFileOperation;

typedef enum {
  SYS_SAVE_ERROR_DIALOG_NONE = 0,
  SYS_SAVE_ERROR_DIALOG_SHOW,
  SYS_SAVE_ERROR_DIALOG_SHOW_ONCE,
} sysSaveErrorDialogMode;

typedef struct {
  sysSaveSortType sortType;
  sysSaveSortOrder sortOrder;
  char *pathPrefix ATTRIBUTE_PRXPTR;
  void *reserved ATTRIBUTE_PRXPTR;
} sysSaveListSettings;

typedef struct {
  u32 maxDirectories;
  u32 maxFiles;
  u32 reserved[6];
  u32 bufferSize;
  void *buffer ATTRIBUTE_PRXPTR;
} sysSaveBufferSettings;


typedef struct {
  s32 result;
  u32 incrementProgress;
  s32 missingSpaceKB;
  char *customErrorMessage ATTRIBUTE_PRXPTR;
  void *user_data ATTRIBUTE_PRXPTR;
} sysSaveCallbackResult;

typedef struct {
  char directoryName[SYS_SAVE_MAX_DIRECTORY_NAME];
  char listParameter[SYS_SAVE_MAX_LIST_PARAMETER];
  u8 reserved[8];
} sysSaveDirectoryList;

typedef struct {
  char *title ATTRIBUTE_PRXPTR;
  u32 iconBufferSize;
  void *iconBuffer ATTRIBUTE_PRXPTR;
  void *reserved ATTRIBUTE_PRXPTR;
} sysSaveNewSaveGameIcon;

typedef struct {
  sysSaveNewSavePosition position;
  char *directoryName ATTRIBUTE_PRXPTR;
  sysSaveNewSaveGameIcon *icon ATTRIBUTE_PRXPTR;
  void *reserved ATTRIBUTE_PRXPTR;
} sysSaveNewSaveGame;

typedef struct {
  /* total directories found */
  u32 maxDirectories;
  /* number of directories in directoryList */
  u32 numDirectories;
  /* list of directories found */
  sysSaveDirectoryList *directoryList ATTRIBUTE_PRXPTR;
  u8 reserved[64];
} sysSaveListIn;

typedef struct {
  /* Where to put the focus of the cursor */
  sysSaveFocusPosition focus;
  /* The name of the directory to focus to */
  char *focusDirectoryName ATTRIBUTE_PRXPTR;
  u32 numDirectories;
  sysSaveDirectoryList *directoryList ATTRIBUTE_PRXPTR;
  sysSaveNewSaveGame *newSaveGame ATTRIBUTE_PRXPTR;
  void *reserved ATTRIBUTE_PRXPTR;
} sysSaveListOut;

typedef struct {
  time_t atime;
  time_t mtime;
  time_t ctime;
  char directoryName[SYS_SAVE_MAX_DIRECTORY_NAME];
} sysSaveDirectoryStatus;

typedef struct {
  char title[SYS_SAVE_MAX_TITLE];
  char subtitle[SYS_SAVE_MAX_SUBTITLE];
  char detail[SYS_SAVE_MAX_DETAIL];
  u32 copyProtected;
  u32 parentalLevel;
  char listParameter[SYS_SAVE_MAX_LIST_PARAMETER];
  u8 reserved[256];
} sysSaveSystemFileParam;

typedef struct {
  sysSaveFileType fileType;
  u8 reserved1[4];
  u64 fileSize;
  time_t atime;
  time_t mtime;
  time_t ctime;
  char filename[SYS_SAVE_MAX_FILE_NAME];
  u8 reserved2[3];
} sysSaveFileStatus;

typedef struct {
  s32 freeSpaceKB;
  u32 isNew;
  sysSaveDirectoryStatus directoryStatus;
  sysSaveSystemFileParam getParam;
  u32 bindingInformation;
  /* Size of the save data */
  s32 sizeKB;
  /* Size of system file */
  s32 systemSizeKB;
  /* total files in the save data */
  u32 totalFiles;
  /* Number of files in the the file list */
  u32 numFiles;
  sysSaveFileStatus *fileList ATTRIBUTE_PRXPTR;
  u8 reserved[64];
} sysSaveStatusIn;

typedef struct {
  sysSaveSystemFileParam *setParam ATTRIBUTE_PRXPTR;
  sysSaveRecreateMode recreateMode;
  void *reserved ATTRIBUTE_PRXPTR;
} sysSaveStatusOut;

typedef struct {
  u32 previousOperationResultSize;
  u8 reserved[64];
} sysSaveFileIn;

typedef struct {
  sysSaveFileOperation fileOperation;
  void *reserved ATTRIBUTE_PRXPTR;
  sysSaveFileType fileType;
  u8 protectedFileID[SYS_SAVE_MAX_PROTECTED_FILE_ID];
  char *filename ATTRIBUTE_PRXPTR;
  u32 offset;
  u32 size;
  u32 bufferSize;
  void *buffer ATTRIBUTE_PRXPTR;
} sysSaveFileOut;

typedef struct {
  char *directoryName ATTRIBUTE_PRXPTR;
  sysSaveNewSaveGameIcon *icon ATTRIBUTE_PRXPTR;
  void *reserved ATTRIBUTE_PRXPTR;
} sysSaveFixedOut;

typedef void (* sysSaveListCallback) (sysSaveCallbackResult *result,
    sysSaveListIn *in, sysSaveListOut *out);

typedef void (* sysSaveStatusCallback) (sysSaveCallbackResult *result,
    sysSaveStatusIn *in, sysSaveStatusOut *out);

typedef void (* sysSaveFileCallback) (sysSaveCallbackResult *result,
    sysSaveFileIn *in, sysSaveFileOut *out);

typedef void (* sysSaveFixedCallback) (sysSaveCallbackResult *result,
    sysSaveListIn *in, sysSaveFixedOut *out);

/* Result of a delete, export or import (sysSaveDoneCallback) */
typedef struct {
  s32 result;                   /* the operation's result */
  char directoryName[SYS_SAVE_MAX_DIRECTORY_NAME];
  s32 sizeKB;
  s32 freeSpaceKB;
  u8 reserved[64];
} sysSaveDoneIn;

typedef void (* sysSaveDoneCallback) (sysSaveCallbackResult *result,
    sysSaveDoneIn *in);


s32 sysSaveListLoad2 (u32 version,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveListCallback listCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data);

s32 sysSaveListSave2 (u32 version,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveListCallback listCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data);

s32 sysSaveListAutoLoad (u32 version,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data);

s32 sysSaveListAutoSave (u32 version,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data);

s32 sysSaveFixedLoad2 (u32 version,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data);

s32 sysSaveFixedSave2 (u32 version,
    sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data);

s32 sysSaveAutoLoad2 (s32 version,
    const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveBufferSettings *bufferSettings,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data);

s32 sysSaveAutoSave2 (s32 version,
    const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode,
    sysSaveBufferSettings *bufferSettings,
    sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb,
    sys_mem_container_t container,
    void *user_data);

s32 sysSaveDelete2(sys_mem_container_t container);

/* The versions without user_data (the callbacks' result->user_data is NULL) */
s32 sysSaveListLoad(u32 version, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container);

s32 sysSaveListSave(u32 version, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container);

s32 sysSaveFixedLoad(u32 version, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container);

s32 sysSaveFixedSave(u32 version, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container);

s32 sysSaveAutoLoad(u32 version, const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container);

s32 sysSaveAutoSave(u32 version, const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container);

s32 sysSaveDelete(sys_mem_container_t container);

s32 sysSaveFixedDelete(sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

/* The same for another user than the current one (userId: see the userinfo utility) */
s32 sysSaveUserListLoad(u32 version, u32 userId, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container, void *user_data);

s32 sysSaveUserListSave(u32 version, u32 userId, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container, void *user_data);

s32 sysSaveUserFixedLoad(u32 version, u32 userId, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container, void *user_data);

s32 sysSaveUserFixedSave(u32 version, u32 userId, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container, void *user_data);

s32 sysSaveUserListAutoLoad(u32 version, u32 userId, sysSaveErrorDialogMode errorDialogMode,
    sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb, sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data);

s32 sysSaveUserListAutoSave(u32 version, u32 userId, sysSaveErrorDialogMode errorDialogMode,
    sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings,
    sysSaveFixedCallback fixedCb, sysSaveStatusCallback statusCb,
    sysSaveFileCallback fileCb, sys_mem_container_t container, void *user_data);

s32 sysSaveUserAutoLoad(u32 version, u32 userId, const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container, void *user_data);

s32 sysSaveUserAutoSave(u32 version, u32 userId, const char *directoryName,
    sysSaveErrorDialogMode errorDialogMode, sysSaveBufferSettings *bufferSettings,
    sysSaveStatusCallback statusCb, sysSaveFileCallback fileCb,
    sys_mem_container_t container, void *user_data);

s32 sysSaveUserFixedDelete(u32 userId, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveFixedCallback fixedCb,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

/* The save data dialogs: draw over the game's screen (enable 1) or not */
void sysSaveEnableOverlay(s32 enable);
s32 sysSaveGetEnableOverlay(void);

/* The cellSaveData library (link with -lsysutil_savedata, load SYSMODULE_SAVEDATA):
   delete, export to and import from USB, and one directory's status */
s32 sysSaveListDelete(sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

s32 sysSaveUserListDelete(u32 userId, sysSaveListSettings *listSettings,
    sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

s32 sysSaveFixedExport(const char *directoryName, u32 maxSizeKB, sysSaveDoneCallback doneCb,
    sys_mem_container_t container, void *user_data);

s32 sysSaveFixedImport(const char *directoryName, u32 maxSizeKB, sysSaveDoneCallback doneCb,
    sys_mem_container_t container, void *user_data);

s32 sysSaveListExport(sysSaveListSettings *listSettings, u32 maxSizeKB,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

s32 sysSaveListImport(sysSaveListSettings *listSettings, u32 maxSizeKB,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

s32 sysSaveUserFixedExport(u32 userId, const char *directoryName, u32 maxSizeKB,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

s32 sysSaveUserFixedImport(u32 userId, const char *directoryName, u32 maxSizeKB,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

s32 sysSaveUserListExport(u32 userId, sysSaveListSettings *listSettings, u32 maxSizeKB,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

s32 sysSaveUserListImport(u32 userId, sysSaveListSettings *listSettings, u32 maxSizeKB,
    sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data);

s32 sysSaveGetListItem(const char *directoryName, sysSaveDirectoryStatus *dir,
    sysSaveSystemFileParam *sysFileParam, u32 *bind, s32 *sizeKB);

s32 sysSaveUserGetListItem(u32 userId, const char *directoryName,
    sysSaveDirectoryStatus *dir, sysSaveSystemFileParam *sysFileParam, u32 *bind,
    s32 *sizeKB);

#ifdef __cplusplus
	}
#endif

#endif
