/*! \file np.h
 \brief NP (the sceNp library): initialisation and NPDRM.

  Load the library first: sysModuleLoad(SYSMODULE_SYSUTIL_NP), then
  sysNpInit with a pool of at least SYS_NP_MIN_POOL_SIZE bytes.  Link with
  -lnp.
*/

#ifndef __NP_NP_H__
#define __NP_NP_H__

#include <ppu-types.h>

#define SYS_NP_MIN_POOL_SIZE                (128*1024)

/*! \brief sysNpDrmProcessExitSpawn2 flag: exit without the finish screen. */
#define SYS_NP_EXITSPAWN2_NO_FINISH         0x4000000000000000ULL
/*! \brief *time_remain of sysNpDrmGetTimelimit for a license without a time limit. */
#define SYS_NP_TIME_INFO_ENDLESS            0x7FFFFFFFFFFFFFFFULL

#define SYS_NP_ERROR_NOT_INITIALIZED        0x8002aa01
#define SYS_NP_ERROR_ALREADY_INITIALIZED    0x8002aa02
#define SYS_NP_ERROR_INVALID_ARGUMENT       0x8002aa03
#define SYS_NP_ERROR_INSUFFICIENT_BUFFER    0x8002aa0f

#define SYS_NP_DRM_ERROR_OUT_OF_MEMORY      0x80029501
#define SYS_NP_DRM_ERROR_INVALID_PARAM      0x80029502
#define SYS_NP_DRM_ERROR_SERVER_RESPONSE    0x80029509
#define SYS_NP_DRM_ERROR_NO_ENTITLEMENT     0x80029513
#define SYS_NP_DRM_ERROR_BAD_ACT            0x80029514
#define SYS_NP_DRM_ERROR_BAD_FORMAT         0x80029515
#define SYS_NP_DRM_ERROR_NO_LOGIN           0x80029516
#define SYS_NP_DRM_ERROR_INTERNAL           0x80029517
#define SYS_NP_DRM_ERROR_BAD_PERM           0x80029519
#define SYS_NP_DRM_ERROR_UNKNOWN_VERSION    0x8002951a
#define SYS_NP_DRM_ERROR_TIME_LIMIT         0x8002951b
#define SYS_NP_DRM_ERROR_DIFFERENT_ACCOUNT_ID 0x8002951c
#define SYS_NP_DRM_ERROR_DIFFERENT_DRM_TYPE 0x8002951d
#define SYS_NP_DRM_ERROR_SERVICE_NOT_STARTED 0x8002951e
#define SYS_NP_DRM_ERROR_BUSY               0x80029520
#define SYS_NP_DRM_ERROR_LICENSE_NOT_FOUND  0x80029521
#define SYS_NP_DRM_ERROR_IO                 0x80029525
#define SYS_NP_DRM_ERROR_FORMAT             0x80029530
#define SYS_NP_DRM_ERROR_FILENAME           0x80029533
#define SYS_NP_DRM_ERROR_K_LICENSEE         0x80029534

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief The application's NPDRM key (k_licensee). */
typedef struct _sys_np_drm_key
{
	u8 keydata[16];
} sysNpDrmKey;

s32 sysNpInit(u32 poolsize, void *poolptr);
s32 sysNpTerm(void);

/*! \brief Can the NPDRM file at path be used (decrypting it if so)? */
s32 sysNpDrmIsAvailable(const sysNpDrmKey *k_licensee, const char *path);
/*! \brief The same, without the "please wait" dialog. */
s32 sysNpDrmIsAvailable2(const sysNpDrmKey *k_licensee, const char *path);
s32 sysNpDrmVerifyUpgradeLicense(const char *content_id);
s32 sysNpDrmVerifyUpgradeLicense2(const char *content_id);
s32 sysNpDrmExecuteGamePurchase(void);
/*! \brief Time left on the license of path, in microseconds (SYS_NP_TIME_INFO_ENDLESS: none). */
s32 sysNpDrmGetTimelimit(const char *path, u64 *time_remain);

/*! \brief Exit and start the NPDRM executable at path (argv, envp: NULL
    terminated, may be NULL).  Returns only on error. */
s32 sysNpDrmProcessExitSpawn(const sysNpDrmKey *k_licensee, const char *path,
                             const char *const argv[], const char *const envp[],
                             void *data, u32 data_size, s32 priority, u64 flags);
s32 sysNpDrmProcessExitSpawn2(const sysNpDrmKey *k_licensee, const char *path,
                              const char *const argv[], const char *const envp[],
                              void *data, u32 data_size, s32 priority, u64 flags);

#ifdef __cplusplus
	}
#endif

#endif
