#ifndef __EXPORTS_H__
#define __EXPORTS_H__

/* Game exec utility: the cellGameExec library (sysutil/gameexec.h).  NIDs
   from the cellGame* names. */
EXPORT(sysGameGetBootGameInfo, 0xf6acd0bc);         /* cellGameGetBootGameInfo */
EXPORT(sysGameSetExitParam, 0x38579ec9);            /* cellGameSetExitParam */
EXPORT(sysGameGetHomePath, 0x59bbebd4);             /* cellGameGetHomePath */
EXPORT(sysGameGetHomeDataExportPath, 0x59b1ede1);   /* cellGameGetHomeDataExportPath */
EXPORT(sysGameGetHomeDataImportPath, 0x72cc6cf7);   /* cellGameGetHomeDataImportPath */
EXPORT(sysGameGetHomeLaunchOptionPath, 0x94e9f81d); /* cellGameGetHomeLaunchOptionPath */

#endif
