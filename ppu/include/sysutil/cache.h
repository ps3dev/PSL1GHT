/*! \file cache.h
 \brief The game's cache folder on the HDD (cellSysCache, in cellSysutil).

  sysCacheMount gives a folder (/dev_hdd1/...) the system keeps for this
  application until another cache ID is mounted; sysCacheClear empties it.
  Link with -lsysutil.
*/

#ifndef __LV2_SYSUTIL_CACHE_H__
#define __LV2_SYSUTIL_CACHE_H__

#include <ppu-types.h>

/* sysCacheMount return values (>= 0) */
#define SYS_CACHE_RET_OK_CLEARED            0   /*!< the cache was empty or emptied (new ID) */
#define SYS_CACHE_RET_OK_RELAYED            1   /*!< the previous contents are still there (same ID) */

#define SYS_CACHE_ID_SIZE                   32
#define SYS_CACHE_PATH_MAX                  1055

#define SYS_CACHE_ERROR_ACCESS_ERROR        0x8002bc01
#define SYS_CACHE_ERROR_INTERNAL            0x8002bc02
#define SYS_CACHE_ERROR_PARAM               0x8002bc03
#define SYS_CACHE_ERROR_NOTMOUNTED          0x8002bc04

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _sys_cache_param
{
	char cacheId[SYS_CACHE_ID_SIZE];            /*!< in: the cache's ID, e.g. the title ID */
	char getCachePath[SYS_CACHE_PATH_MAX];      /*!< out: the folder */
	void *reserved ATTRIBUTE_PRXPTR;
} sysCacheParam;

s32 sysCacheMount(sysCacheParam *param);
s32 sysCacheClear(void);

#ifdef __cplusplus
	}
#endif

#endif
