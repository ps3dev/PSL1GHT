#ifndef __EXPORTS_H__
#define __EXPORTS_H__

/* trophy utility support: the sceNpTrophy library (sysutil/trophy.h).
   Built into libsysutil.a as an import record of its own; the game must load
   SYSMODULE_SYSUTIL_NP_TROPHY first.  NIDs from the sceNpTrophy* names. */
EXPORT(sysTrophyInit, 0x39567781);                  /* sceNpTrophyInit */
EXPORT(sysTrophyTerm, 0xa7fabf4d);                  /* sceNpTrophyTerm */
EXPORT(sysTrophyCreateContext, 0xe3bf9a28);         /* sceNpTrophyCreateContext */
EXPORT(sysTrophyDestroyContext, 0x3741ecc7);        /* sceNpTrophyDestroyContext */
EXPORT(sysTrophyCreateHandle, 0x1c25470d);          /* sceNpTrophyCreateHandle */
EXPORT(sysTrophyDestroyHandle, 0x623cd2dc);         /* sceNpTrophyDestroyHandle */
EXPORT(sysTrophyAbortHandle, 0x48bd97c7);           /* sceNpTrophyAbortHandle */
EXPORT(sysTrophyRegisterContextEx, 0x1197b52c);     /* sceNpTrophyRegisterContext (32-bit callback: see sysutil_wrapper.c) */
EXPORT(sysTrophyGetRequiredDiskSpace, 0x370136fe);  /* sceNpTrophyGetRequiredDiskSpace */
EXPORT(sysTrophySetSoundLevel, 0x27deda93);         /* sceNpTrophySetSoundLevel */
EXPORT(sysTrophyGetGameInfo, 0x49d18217);           /* sceNpTrophyGetGameInfo */
EXPORT(sysTrophyGetGameProgress, 0x079f0e87);       /* sceNpTrophyGetGameProgress */
EXPORT(sysTrophyGetGameIcon, 0xff299e03);           /* sceNpTrophyGetGameIcon */
EXPORT(sysTrophyGetTrophyInfo, 0xfce6d30a);         /* sceNpTrophyGetTrophyInfo */
EXPORT(sysTrophyGetTrophyUnlockState, 0xb3ac3478);  /* sceNpTrophyGetTrophyUnlockState */
EXPORT(sysTrophyGetTrophyIcon, 0xbaedf689);         /* sceNpTrophyGetTrophyIcon */
EXPORT(sysTrophyUnlockTrophy, 0x8ceedd21);          /* sceNpTrophyUnlockTrophy */

#endif
