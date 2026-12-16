/*! \file gameexec.h
 \brief Game exec utility (the cellGameExec library).

  How the application was started, and the value it leaves for the next one.
  Load the library first: sysModuleLoad(SYSMODULE_SYSUTIL_GAME_EXEC).  Link
  with -lsysutil_gameexec.
*/

#ifndef __LV2_SYSUTIL_GAMEEXEC_H__
#define __LV2_SYSUTIL_GAMEEXEC_H__

#include <ppu-types.h>

/*! \brief Boot types (*type of sysGameGetBootGameInfo). */
#define SYS_GAME_GAMETYPE_SYS               0
#define SYS_GAME_GAMETYPE_DISC              1
#define SYS_GAME_GAMETYPE_HDD               2
#define SYS_GAME_GAMETYPE_GAMEDATA          3
#define SYS_GAME_GAMETYPE_HOME              4

#define SYS_GAME_EXEC_DIRNAME_SIZE          32
#define SYS_GAME_EXEC_PATH_MAX              128

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief How this application was started: *type (SYS_GAME_GAMETYPE_*), its
    directory name (SYS_GAME_EXEC_DIRNAME_SIZE bytes) and *execData (may be
    NULL), the value the previous application passed to sysGameSetExitParam. */
s32 sysGameGetBootGameInfo(u32 *type, char *dirName, u32 *execData);
/*! \brief A value for the application started after this one. */
s32 sysGameSetExitParam(u32 execData);

/* PlayStation Home (paths are SYS_GAME_EXEC_PATH_MAX bytes) */
s32 sysGameGetHomePath(char *homePath);
s32 sysGameGetHomeDataExportPath(char *exportPath);
s32 sysGameGetHomeDataImportPath(char *importPath);
s32 sysGameGetHomeLaunchOptionPath(char *commonPath, char *personalPath);

#ifdef __cplusplus
	}
#endif

#endif
