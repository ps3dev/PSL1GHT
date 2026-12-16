/*! \file trophy.h
 \brief Trophies (the sceNpTrophy library).

  Load the library first: sysModuleLoad(SYSMODULE_SYSUTIL_NP_TROPHY).  The
  usual order is sysTrophyInit, sysTrophyCreateContext (with the game's NP
  communication ID and signature), sysTrophyCreateHandle,
  sysTrophyRegisterContext (installs the trophy set the first time), then the
  queries and sysTrophyUnlockTrophy.

  Contexts and handles are small numbers; 0 is never a valid one.  Functions
  return 0 or a SYS_TROPHY_ERROR_* code.  Link with -lsystrophy.
*/

#ifndef __LV2_SYSUTIL_TROPHY_H__
#define __LV2_SYSUTIL_TROPHY_H__

#include <ppu-types.h>

#define SYS_TROPHY_TITLE_MAX_SIZE           128
#define SYS_TROPHY_GAME_DESCR_MAX_SIZE      1024
#define SYS_TROPHY_NAME_MAX_SIZE            128
#define SYS_TROPHY_DESCR_MAX_SIZE           1024
#define SYS_TROPHY_FLAG_SETSIZE             128
#define SYS_TROPHY_FLAG_BITS_SHIFT          5

#define SYS_TROPHY_INVALID_CONTEXT          0
#define SYS_TROPHY_INVALID_HANDLE           0
#define SYS_TROPHY_INVALID_TROPHY_ID        -1

/*! \brief sysTrophyCreateContext option: read only (no unlocking). */
#define SYS_TROPHY_OPTIONS_CREATE_CONTEXT_READ_ONLY       1
/*! \brief sysTrophyRegisterContext option: on errors the system shows a
    dialog and the game exits. */
#define SYS_TROPHY_OPTIONS_REGISTER_CONTEXT_SHOW_ERROR_EXIT 1

#define SYS_NP_COMMUNICATION_SIGNATURE_SIZE 160

/* Error codes */
#define SYS_TROPHY_ERROR_ALREADY_INITIALIZED            0x80022901
#define SYS_TROPHY_ERROR_NOT_INITIALIZED                0x80022902
#define SYS_TROPHY_ERROR_NOT_SUPPORTED                  0x80022903
#define SYS_TROPHY_ERROR_CONTEXT_NOT_REGISTERED         0x80022904
#define SYS_TROPHY_ERROR_OUT_OF_MEMORY                  0x80022905
#define SYS_TROPHY_ERROR_INVALID_ARGUMENT               0x80022906
#define SYS_TROPHY_ERROR_EXCEEDS_MAX                    0x80022907
#define SYS_TROPHY_ERROR_INSUFFICIENT                   0x80022909
#define SYS_TROPHY_ERROR_UNKNOWN_CONTEXT                0x8002290a
#define SYS_TROPHY_ERROR_INVALID_FORMAT                 0x8002290b
#define SYS_TROPHY_ERROR_BAD_RESPONSE                   0x8002290c
#define SYS_TROPHY_ERROR_INVALID_GRADE                  0x8002290d
#define SYS_TROPHY_ERROR_INVALID_CONTEXT                0x8002290e
#define SYS_TROPHY_ERROR_PROCESSING_ABORTED             0x8002290f
#define SYS_TROPHY_ERROR_ABORT                          0x80022910
#define SYS_TROPHY_ERROR_UNKNOWN_HANDLE                 0x80022911
#define SYS_TROPHY_ERROR_LOCKED                         0x80022912
#define SYS_TROPHY_ERROR_HIDDEN                         0x80022913
#define SYS_TROPHY_ERROR_CANNOT_UNLOCK_PLATINUM         0x80022914
#define SYS_TROPHY_ERROR_ALREADY_UNLOCKED               0x80022915
#define SYS_TROPHY_ERROR_INVALID_TYPE                   0x80022916
#define SYS_TROPHY_ERROR_INVALID_HANDLE                 0x80022917
#define SYS_TROPHY_ERROR_INVALID_NP_COMM_ID             0x80022918
#define SYS_TROPHY_ERROR_UNKNOWN_NP_COMM_ID             0x80022919
#define SYS_TROPHY_ERROR_DISC_IO                        0x8002291a
#define SYS_TROPHY_ERROR_CONF_DOES_NOT_EXIST            0x8002291b
#define SYS_TROPHY_ERROR_UNSUPPORTED_FORMAT             0x8002291c
#define SYS_TROPHY_ERROR_ALREADY_INSTALLED              0x8002291d
#define SYS_TROPHY_ERROR_BROKEN_DATA                    0x8002291e
#define SYS_TROPHY_ERROR_VERIFICATION_FAILURE           0x8002291f
#define SYS_TROPHY_ERROR_INVALID_TROPHY_ID              0x80022920
#define SYS_TROPHY_ERROR_UNKNOWN_TROPHY_ID              0x80022921
#define SYS_TROPHY_ERROR_UNKNOWN_TITLE                  0x80022922
#define SYS_TROPHY_ERROR_UNKNOWN_FILE                   0x80022923
#define SYS_TROPHY_ERROR_DISC_NOT_MOUNTED               0x80022924
#define SYS_TROPHY_ERROR_SHUTDOWN                       0x80022925
#define SYS_TROPHY_ERROR_TITLE_ICON_NOT_FOUND           0x80022926
#define SYS_TROPHY_ERROR_TROPHY_ICON_NOT_FOUND          0x80022927
#define SYS_TROPHY_ERROR_INSUFFICIENT_DISK_SPACE        0x80022928
#define SYS_TROPHY_ERROR_ILLEGAL_UPDATE                 0x8002292a
#define SYS_TROPHY_ERROR_SAVEDATA_USER_DOES_NOT_MATCH   0x8002292b
#define SYS_TROPHY_ERROR_TROPHY_ID_DOES_NOT_EXIST       0x8002292c
#define SYS_TROPHY_ERROR_SERVICE_UNAVAILABLE            0x8002292d
#define SYS_TROPHY_ERROR_UNKNOWN                        0x800229ff

#ifdef __cplusplus
extern "C" {
#endif

typedef u32 sysTrophyContext;
typedef u32 sysTrophyHandle;
typedef s32 sysTrophyId;

typedef enum
{
	SYS_TROPHY_GRADE_UNKNOWN = 0,
	SYS_TROPHY_GRADE_PLATINUM,
	SYS_TROPHY_GRADE_GOLD,
	SYS_TROPHY_GRADE_SILVER,
	SYS_TROPHY_GRADE_BRONZE
} sysTrophyGrade;

/*! \brief Status passed to the sysTrophyRegisterContext callback. */
typedef enum
{
	SYS_TROPHY_STATUS_UNKNOWN = 0,
	SYS_TROPHY_STATUS_NOT_INSTALLED,
	SYS_TROPHY_STATUS_DATA_CORRUPT,
	SYS_TROPHY_STATUS_INSTALLED,
	SYS_TROPHY_STATUS_REQUIRES_UPDATE,
	SYS_TROPHY_STATUS_PROCESSING_SETUP,
	SYS_TROPHY_STATUS_PROCESSING_PROGRESS,
	SYS_TROPHY_STATUS_PROCESSING_FINALIZE,
	SYS_TROPHY_STATUS_PROCESSING_COMPLETE,
	SYS_TROPHY_STATUS_CHANGES_DETECTED
} sysTrophyStatus;

/*! \brief The game's NP communication ID, e.g. "NPWR00001" and num 0. */
typedef struct _sys_np_communication_id
{
	char data[9];
	char term;
	u8 num;
	char dummy;
} sysNpCommunicationId;

typedef struct _sys_np_communication_signature
{
	u8 data[SYS_NP_COMMUNICATION_SIGNATURE_SIZE];
} sysNpCommunicationSignature;

/*! \brief The trophy set (sysTrophyGetGameInfo). */
typedef struct _sys_trophy_game_details
{
	u32 numTrophies;
	u32 numPlatinum;
	u32 numGold;
	u32 numSilver;
	u32 numBronze;
	char title[SYS_TROPHY_TITLE_MAX_SIZE];
	char description[SYS_TROPHY_GAME_DESCR_MAX_SIZE];
	u8 reserved[4];
} sysTrophyGameDetails;

/*! \brief The user's progress on it (sysTrophyGetGameInfo). */
typedef struct _sys_trophy_game_data
{
	u32 unlockedTrophies;
	u32 unlockedPlatinum;
	u32 unlockedGold;
	u32 unlockedSilver;
	u32 unlockedBronze;
} sysTrophyGameData;

/*! \brief One trophy (sysTrophyGetTrophyInfo). */
typedef struct _sys_trophy_details
{
	sysTrophyId trophyId;
	u32 trophyGrade;                /*!< sysTrophyGrade */
	char name[SYS_TROPHY_NAME_MAX_SIZE];
	char description[SYS_TROPHY_DESCR_MAX_SIZE];
	u8 hidden;
	u8 reserved[3];
} sysTrophyDetails;

/*! \brief The user's state of one trophy (sysTrophyGetTrophyInfo). */
typedef struct _sys_trophy_data
{
	u64 timestamp;                  /*!< unlock time (CellRtcTick, microseconds) */
	sysTrophyId trophyId;
	u8 unlocked;
	u8 reserved[3];
} sysTrophyData;

/*! \brief A bit per trophy ID, set if unlocked: bit (id & 31) of flag_bits[id >> 5] (bit 0 = least significant). */
typedef struct _sys_trophy_flag_array
{
	u32 flag_bits[SYS_TROPHY_FLAG_SETSIZE >> SYS_TROPHY_FLAG_BITS_SHIFT];
} sysTrophyFlagArray;

#define SYS_TROPHY_FLAG_ISSET(id, a) \
	(((a)->flag_bits[(id) >> SYS_TROPHY_FLAG_BITS_SHIFT] >> ((id) & 31)) & 1)

/*! \brief sysTrophyRegisterContext progress callback; return < 0 to abort. */
typedef s32 (*sysTrophyStatusCallback)(sysTrophyContext context, sysTrophyStatus status,
                                       s32 completed, s32 total, void *arg);

s32 sysTrophyInit(void *pool, u32 poolSize, u32 containerId, u64 options);
s32 sysTrophyTerm(void);

s32 sysTrophyCreateContext(sysTrophyContext *context, const sysNpCommunicationId *commId,
                           const sysNpCommunicationSignature *commSign, u64 options);
s32 sysTrophyDestroyContext(sysTrophyContext context);

s32 sysTrophyCreateHandle(sysTrophyHandle *handle);
s32 sysTrophyDestroyHandle(sysTrophyHandle handle);
s32 sysTrophyAbortHandle(sysTrophyHandle handle);

s32 sysTrophyRegisterContext(sysTrophyContext context, sysTrophyHandle handle,
                             sysTrophyStatusCallback cb, void *arg, u64 options);
s32 sysTrophyGetRequiredDiskSpace(sysTrophyContext context, sysTrophyHandle handle,
                                  u64 *reqspace, u64 options);
s32 sysTrophySetSoundLevel(sysTrophyContext context, sysTrophyHandle handle, u32 level, u64 options);

s32 sysTrophyGetGameInfo(sysTrophyContext context, sysTrophyHandle handle,
                         sysTrophyGameDetails *details, sysTrophyGameData *data);
s32 sysTrophyGetGameProgress(sysTrophyContext context, sysTrophyHandle handle, s32 *percentage);
/*! \brief buffer NULL: *size gets the icon's size (PNG). */
s32 sysTrophyGetGameIcon(sysTrophyContext context, sysTrophyHandle handle, void *buffer, u32 *size);

s32 sysTrophyGetTrophyInfo(sysTrophyContext context, sysTrophyHandle handle, sysTrophyId trophyId,
                           sysTrophyDetails *details, sysTrophyData *data);
s32 sysTrophyGetTrophyUnlockState(sysTrophyContext context, sysTrophyHandle handle,
                                  sysTrophyFlagArray *flags, u32 *count);
/*! \brief buffer NULL: *size gets the icon's size (PNG). */
s32 sysTrophyGetTrophyIcon(sysTrophyContext context, sysTrophyHandle handle, sysTrophyId trophyId,
                           void *buffer, u32 *size);

/*! \brief Unlock a trophy; *platinumId (may be NULL) gets the platinum's ID if
    that unlocked it too, else SYS_TROPHY_INVALID_TROPHY_ID.  The platinum
    itself can't be unlocked (SYS_TROPHY_ERROR_CANNOT_UNLOCK_PLATINUM). */
s32 sysTrophyUnlockTrophy(sysTrophyContext context, sysTrophyHandle handle, sysTrophyId trophyId,
                          sysTrophyId *platinumId);

#ifdef __cplusplus
	}
#endif

#endif
