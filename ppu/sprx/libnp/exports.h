#ifndef __EXPORTS_H__
#define __EXPORTS_H__

/* NP: the sceNp library (np/np.h).  NIDs from the sceNp* names.  The two
   ExitSpawn calls take arrays of 32-bit pointers: np_wrapper.c converts. */
EXPORT(sysNpInit, 0xbd28fdbf);                      /* sceNpInit */
EXPORT(sysNpTerm, 0x4885aa18);                      /* sceNpTerm */
EXPORT(sysNpDrmIsAvailable, 0xad218faf);            /* sceNpDrmIsAvailable */
EXPORT(sysNpDrmIsAvailable2, 0xf042b14f);           /* sceNpDrmIsAvailable2 */
EXPORT(sysNpDrmVerifyUpgradeLicense, 0x2ecd48ed);   /* sceNpDrmVerifyUpgradeLicense */
EXPORT(sysNpDrmVerifyUpgradeLicense2, 0xbe0e3ee2);  /* sceNpDrmVerifyUpgradeLicense2 */
EXPORT(sysNpDrmExecuteGamePurchase, 0xf283c143);    /* sceNpDrmExecuteGamePurchase */
EXPORT(sysNpDrmGetTimelimit, 0xcf51864b);           /* sceNpDrmGetTimelimit */
EXPORT(sysNpDrmProcessExitSpawnEx, 0xaa16695f);     /* sceNpDrmProcessExitSpawn */
EXPORT(sysNpDrmProcessExitSpawn2Ex, 0xe6c8f3f9);    /* sceNpDrmProcessExitSpawn2 */

#endif
