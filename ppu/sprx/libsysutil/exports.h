#ifndef __EXPORTS_H__
#define __EXPORTS_H__

/* video support */
EXPORT(videoGetResolution, 0xe558748d);
EXPORT(videoConfigure, 0x0bae8772);
EXPORT(videoGetState, 0x887572d5);
EXPORT(videoGetDeviceInfo, 0x1e930eef);
EXPORT(videoGetConfiguration, 0x15b0b0cd);
EXPORT(videoGetResolutionAvailability, 0xa322db75);
EXPORT(videoDebugSetMonitorType, 0xcfdf24bb);
EXPORT(videoRegisterCallbackEx, 0x8e8bc444);
EXPORT(videoUnregisterCallback, 0x7871bed4);
EXPORT(videoGetNumberOfDevice, 0x75bbb672);
EXPORT(videoGetConvertCursorColorInfo, 0x55e425c3);

/* audio output support */
EXPORT(audioOutGetSoundAvailability, 0xc01b4e7c);
EXPORT(audioOutGetSoundAvailability2, 0x2beac488);
EXPORT(audioOutGetState, 0xf4e3caa0);
EXPORT(audioOutConfigure, 0x4692ab35);
EXPORT(audioOutGetConfiguration, 0xed5d96af);
EXPORT(audioOutGetNumberOfDevice, 0xe5e2b09d);
EXPORT(audioOutGetDeviceInfo, 0x7663e368);
EXPORT(audioOutSetCopyControl, 0xc96e89e9);
EXPORT(audioOutRegisterCallbackEx, 0x68bc4ff3);
EXPORT(audioOutUnregisterCallback, 0x9dfdad46);

/* cache utility support (sysutil/cache.h) */
EXPORT(sysCacheMount, 0x1e7bff94);
EXPORT(sysCacheClear, 0x744c1544);

/* message dialog support */
EXPORT(msgDialogClose, 0x20543730);
EXPORT(msgDialogOpenErrorCodeEx, 0x3e22cb4b);
EXPORT(msgDialogOpenEx, 0xf81eca25);
EXPORT(msgDialogProgressBarInc, 0x94862702);
EXPORT(msgDialogAbort, 0x62b0f803);
EXPORT(msgDialogOpen2Ex, 0x7603d3db);
EXPORT(msgDialogProgressBarReset, 0x7bc2c8a8);
EXPORT(msgDialogProgressBarSetMsg, 0x9d6af72a);

/* on-screen-keyboard support */
EXPORT(oskGetInputText, 0x1d99c3ee);
EXPORT(oskSetInitialInputDevice, 0xf3b4b43e);
EXPORT(oskGetSize, 0x35beade0);
EXPORT(oskUnloadAsync, 0x3d1e1931);
EXPORT(oskDisableDimmer, 0x41f20828);
EXPORT(oskSetKeyLayoutOption, 0xb53c54fa);
EXPORT(oskAbort, 0xb6d84526);
EXPORT(oskSetDeviceMask, 0xd3790a86);
EXPORT(oskSetSeparateWindowOption, 0x53e39df3);
EXPORT(oskAddSupportLanguage, 0x7f21c918);
EXPORT(oskLoadAsync, 0x7fcfc915);
EXPORT(oskSetInitialKeyLayout, 0xc427890c);
EXPORT(oskSetLayoutMode, 0xf0ec3ccc);

/* system utility support */
EXPORT(sysUtilRegisterCallbackEx, 0x9d98afa0);
EXPORT(sysUtilCheckCallback, 0x189a74da);
EXPORT(sysUtilUnregisterCallback, 0x02ff3c1b);
EXPORT(sysUtilGetSystemParamInt, 0x40e895d3);
EXPORT(sysUtilGetSystemParamString, 0x938013a0);

/* Save utility support */
/* (the cellSaveData library's calls: ../libsysutil_savedata) */
EXPORT(sysSaveListLoadEx, 0xef5a353d);               /* cellSaveDataListLoad */
EXPORT(sysSaveListSaveEx, 0x3dbd2314);               /* cellSaveDataListSave */
EXPORT(sysSaveFixedLoadEx, 0x50183b44);              /* cellSaveDataFixedLoad */
EXPORT(sysSaveFixedSaveEx, 0x41bc2ca1);              /* cellSaveDataFixedSave */
EXPORT(sysSaveAutoLoadEx, 0xc22c79b5);               /* cellSaveDataAutoLoad */
EXPORT(sysSaveAutoSaveEx, 0xf8a175ec);               /* cellSaveDataAutoSave */
EXPORT(sysSaveFixedDeleteEx, 0xced17573);            /* cellSaveDataFixedDelete */
EXPORT_VA(sysSaveUserListLoadEx, 0x39dd8425, 9);     /* cellSaveDataUserListLoad */
EXPORT_VA(sysSaveUserListSaveEx, 0x0f03cfb0, 9);     /* cellSaveDataUserListSave */
EXPORT_VA(sysSaveUserFixedLoadEx, 0x6e7264ed, 9);    /* cellSaveDataUserFixedLoad */
EXPORT_VA(sysSaveUserFixedSaveEx, 0x40b34847, 9);    /* cellSaveDataUserFixedSave */
EXPORT_VA(sysSaveUserListAutoLoadEx, 0x248bd1d8, 10); /* cellSaveDataUserListAutoLoad */
EXPORT_VA(sysSaveUserListAutoSaveEx, 0x0e091c36, 10); /* cellSaveDataUserListAutoSave */
EXPORT_VA(sysSaveUserAutoLoadEx, 0xcdc6aefd, 9);     /* cellSaveDataUserAutoLoad */
EXPORT_VA(sysSaveUserAutoSaveEx, 0x52aac4fa, 9);     /* cellSaveDataUserAutoSave */
EXPORT(sysSaveUserFixedDeleteEx, 0x8b8a2f48);        /* cellSaveDataUserFixedDelete */
EXPORT(sysSaveDelete, 0xa4ed7dfe);                  /* cellSaveDataDelete */
EXPORT(sysSaveEnableOverlay, 0xe7fa820b);           /* cellSaveDataEnableOverlay */
EXPORT(sysSaveGetEnableOverlay, 0xb96f2f5d);        /* cellSaveDataGetEnableOverlay */
EXPORT(sysSaveListLoad2Ex, 0x1dfbfdd6);
EXPORT(sysSaveListSave2Ex, 0x2de0d663);
EXPORT_VA(sysSaveListAutoLoadEx, 0x21425307, 9);                 /* 9 arguments: the last one on the stack */
EXPORT_VA(sysSaveListAutoSaveEx, 0x4dd03a4e, 9);                 /* 9 arguments: the last one on the stack */
EXPORT(sysSaveFixedLoad2Ex, 0x2a8eada2);
EXPORT(sysSaveFixedSave2Ex, 0x2aae9ef5);
EXPORT(sysSaveAutoLoad2Ex, 0xfbd5c856);
EXPORT(sysSaveAutoSave2Ex, 0x8b7ed64b);
EXPORT(sysSaveDelete2, 0xedadd797);

/* Game Content utility support: the rest is in the cellGame library (../libsysgame) */
EXPORT(sysGameRegisterDiscChangeCallbackEx, 0xf8115d69);
EXPORT(sysGameUnregisterDiscChangeCallback, 0x21fc0c71);

/* Disc utility support */
EXPORT(sysDiscRegisterDiscChangeCallbackEx, 0xdfdd302e);
EXPORT(sysDiscUnregisterDiscChangeCallback, 0xedc34e1a);

/* trophy utility support: the sceNpTrophy library (../libsystrophy) */

#endif
