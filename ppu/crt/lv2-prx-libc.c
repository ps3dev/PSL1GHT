/*
 * lv2-prx-libc.c - newlib support for PRX modules (lv2-prx-libc.o).
 *
 * newlib reaches the system through the __syscalls function table, which a
 * program's crt1.c fills in from librt.  A module has its own copy of newlib
 * and so its own, empty, table: without this object the first lock, write or
 * malloc in a module calls a null pointer.  ppu_rules links this object (and
 * librt) into a module only when the module uses newlib's system-call layer,
 * i.e. when the linked module defines __syscalls.
 *
 * Differences from a program:
 *
 *   - The heap.  librt's sbrk reserves 256 MB of address space for the whole
 *     process; a module must not compete with its host for that.  Here sbrk
 *     hands out one region of __psl1ght_prx_heap_size bytes (SYS_MODULE_HEAP_SIZE
 *     in <sys/moduleexport.h>, 256 KB by default), allocated with
 *     sysMemoryAllocate on the first malloc and freed when the module stops.
 *
 *   - At stop (after the module's destructors), stdout and stderr are flushed,
 *     the heap is freed, and the lwmutexes newlib created for its own locks
 *     (stdio, malloc, its lock table) are destroyed: newlib never destroys
 *     them, and without this every load/unload cycle would leave about six
 *     kernel objects behind.
 *
 *   - exit() from module code ends the process directly: librt's exit runs the
 *     program's _fini, which belongs to the program, not to the module.
 *
 * The table is filled by a priority-104 constructor, as in crt1.c: before
 * newlib's own constructors (init_metalock is 105).  lv2-prx-init.c runs the
 * module's constructors in priority order.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <ppu-types.h>
#include <sys/reent.h>
#include <sys/time.h>
#include <sys/dirent.h>
#include <sys/syscalls.h>
#include <sys/memory.h>
#include <sys/process.h>

extern int __librt_close_r(struct _reent *ptr,int fd);
extern int __librt_open_r(struct _reent *r,const char *file,int flags,int mode);
extern int __librt_fstat_r(struct _reent *r,int fd,struct stat *st);
extern int __librt_fstat64_r(struct _reent *r,int fd,struct stat *st);
extern int __librt_stat_r(struct _reent *r,const char *path,struct stat *st);
extern int __librt_stat64_r(struct _reent *r,const char *path,struct stat *st);
extern int __librt_ftruncate_r(struct _reent *r,int fd,off_t len);
extern int __librt_truncate_r(struct _reent *r,const char *path,off_t len);
extern int __librt_fsync_r(struct _reent *r,int fd);
extern _ssize_t __librt_read_r(struct _reent *r,int fd,void *ptr,size_t len);
extern _ssize_t __librt_write_r(struct _reent *r,int fd,const void *ptr,size_t len);
extern _off_t __librt_lseek_r(struct _reent *r,int fd,_off_t pos,int dir);
extern _off64_t __librt_lseek64_r(struct _reent *r,int fd,_off64_t pos,int dir);
extern int __librt_chmod_r(struct _reent *r,const char *path,mode_t mode);
extern int __librt_rename_r(struct _reent *r,const char *old,const char *new);
extern int __librt_isatty_r(struct _reent *r,int fd);

extern int __librt_chdir_r(struct _reent *r,const char *dirname);
extern char* __librt_getcwd_r(struct _reent *r,char *buf,size_t size);
extern int __librt_mkdir_r(struct _reent *r,const char *path,mode_t mode);
extern DIR* __librt_opendir_r(struct _reent *r,const char *path);
extern struct dirent* __librt_readdir_r(struct _reent *r,DIR *dirp);
extern int __librt_readdir_r_r(struct _reent *r,DIR *dirp,struct dirent *entry,struct dirent **result);
extern int __librt_closedir_r(struct _reent *r,DIR *dirp);
extern long int __librt_telldir_r(struct _reent *r,DIR *dirp);
extern void __librt_rewinddir_r(struct _reent *r,DIR *dirp);
extern void __librt_seekdir_r(struct _reent *r,DIR *dirp,long int loc);
extern int __librt_rmdir_r(struct _reent *r,const char *dirname);
extern int __librt_link_r(struct _reent *r,const char *old,const char *new);
extern int __librt_unlink_r(struct _reent *r,const char *path);
extern int __librt_utime_r(struct _reent *r,const char *path,const struct utimbuf *times);

extern int __librt_usleep_r(struct _reent *r,useconds_t usec);
extern unsigned int __librt_sleep_r(struct _reent *r,unsigned int seconds);
extern clock_t __librt_times_r(struct _reent *r,struct tms *buf);
extern int __librt_gettod_r(struct _reent *r,struct timeval *ptimeval,void *ptimezone);
extern int __librt_settod_r(struct _reent *r,const struct timeval *ptimeval,const struct timezone *ptimezone);
extern mode_t __librt_umask_r(struct _reent *r,mode_t cmask);

extern int __librt_sys_lwmutex_create_r(struct _reent *r,sys_lwmutex_t *lwmutex,const sys_lwmutex_attr_t *attr);
extern int __librt_sys_lwmutex_destroy_r(struct _reent *r,sys_lwmutex_t *lwmutex);
extern int __librt_sys_lwmutex_lock_r(struct _reent *r,sys_lwmutex_t *lwmutex,unsigned long long timeout);
extern int __librt_sys_lwmutex_trylock_r(struct _reent *r,sys_lwmutex_t *lwmutex);
extern int __librt_sys_lwmutex_unlock_r(struct _reent *r,sys_lwmutex_t *lwmutex);

/* ------------------------------------------------------------------------- */
/* Heap: one region, allocated on first use. */

#define HEAP_ALIGN		(64*1024)
#define DEFAULT_HEAP_SIZE	(256*1024)

/* SYS_MODULE_HEAP_SIZE(n) defines this; otherwise this weak default applies.
   Not const: GCC folds a const weak definition into its users, which would
   ignore the module's own value. */
unsigned int __psl1ght_prx_heap_size __attribute__((weak)) = DEFAULT_HEAP_SIZE;

static sys_mem_addr_t heap_base;
static size_t heap_size, heap_used;

static caddr_t prx_sbrk_r(struct _reent *r, ptrdiff_t incr)
{
	char *prev;

	if (!heap_base) {
		size_t want = __psl1ght_prx_heap_size;

		want = (want + HEAP_ALIGN - 1) & ~(size_t)(HEAP_ALIGN - 1);
		if (!want || sysMemoryAllocate(want, SYS_MEMORY_PAGE_SIZE_64K, &heap_base) != 0) {
			heap_base = 0;
			r->_errno = ENOMEM;
			return (caddr_t)-1;
		}
		heap_size = want;
		heap_used = 0;
	}
	if ((incr > 0 && (size_t)incr > heap_size - heap_used) ||
	    (incr < 0 && (size_t)-incr > heap_used)) {
		r->_errno = ENOMEM;
		return (caddr_t)-1;
	}
	prev = (char *)(uintptr_t)heap_base + heap_used;
	heap_used += incr;
	return (caddr_t)prev;
}

static void prx_exit(int rc)
{
	fflush(stdout);
	fflush(stderr);
	sysProcessExit(rc);
}

/* ------------------------------------------------------------------------- */
/* Locks: remember every lwmutex newlib creates, destroy the rest at stop. */

#define MAX_LOCKS 64

static sys_lwmutex_t *locks[MAX_LOCKS];

static int prx_lwmutex_create_r(struct _reent *r, sys_lwmutex_t *lwmutex, const sys_lwmutex_attr_t *attr)
{
	int i, res = __librt_sys_lwmutex_create_r(r, lwmutex, attr);

	if (res == 0)
		for (i = 0; i < MAX_LOCKS; i++)
			if (!locks[i]) {
				locks[i] = lwmutex;
				break;
			}
	return res;
}

static int prx_lwmutex_destroy_r(struct _reent *r, sys_lwmutex_t *lwmutex)
{
	int i;

	for (i = 0; i < MAX_LOCKS; i++)
		if (locks[i] == lwmutex)
			locks[i] = NULL;
	return __librt_sys_lwmutex_destroy_r(r, lwmutex);
}

/* ------------------------------------------------------------------------- */

static void prx_syscalls_init(void) __attribute__((constructor(104)));
static void prx_syscalls_init(void)
{
	__syscalls.sbrk_r = prx_sbrk_r;
	__syscalls.exit = prx_exit;
	__syscalls.open_r = __librt_open_r;
	__syscalls.close_r = __librt_close_r;
	__syscalls.lseek_r = __librt_lseek_r;
	__syscalls.lseek64_r = __librt_lseek64_r;
	__syscalls.read_r = __librt_read_r;
	__syscalls.write_r = __librt_write_r;
	__syscalls.fstat_r = __librt_fstat_r;
	__syscalls.fstat64_r = __librt_fstat64_r;
	__syscalls.stat_r = __librt_stat_r;
	__syscalls.stat64_r = __librt_stat64_r;
	__syscalls.ftruncate_r = __librt_ftruncate_r;
	__syscalls.truncate_r = __librt_truncate_r;
	__syscalls.fsync_r = __librt_fsync_r;
	__syscalls.chmod_r = __librt_chmod_r;
	__syscalls.rename_r = __librt_rename_r;
	__syscalls.isatty_r = __librt_isatty_r;

	__syscalls.chdir_r = __librt_chdir_r;
	__syscalls.getcwd_r = __librt_getcwd_r;
	__syscalls.mkdir_r = __librt_mkdir_r;
	__syscalls.opendir_r = __librt_opendir_r;
	__syscalls.readdir_r = __librt_readdir_r;
	__syscalls.readdir_r_r = __librt_readdir_r_r;
	__syscalls.closedir_r = __librt_closedir_r;
	__syscalls.telldir_r = __librt_telldir_r;
	__syscalls.rewinddir_r = __librt_rewinddir_r;
	__syscalls.seekdir_r = __librt_seekdir_r;
	__syscalls.rmdir_r = __librt_rmdir_r;
	__syscalls.link_r = __librt_link_r;
	__syscalls.unlink_r = __librt_unlink_r;
	__syscalls.utime_r = __librt_utime_r;

	__syscalls.sleep_r = __librt_sleep_r;
	__syscalls.usleep_r = __librt_usleep_r;
	__syscalls.gettod_r = __librt_gettod_r;
	__syscalls.settod_r = __librt_settod_r;
	__syscalls.times_r = __librt_times_r;
	__syscalls.umask_r = __librt_umask_r;

	__syscalls.sys_lwmutex_create_r = prx_lwmutex_create_r;
	__syscalls.sys_lwmutex_destroy_r = prx_lwmutex_destroy_r;
	__syscalls.sys_lwmutex_lock_r = __librt_sys_lwmutex_lock_r;
	__syscalls.sys_lwmutex_trylock_r = __librt_sys_lwmutex_trylock_r;
	__syscalls.sys_lwmutex_unlock_r = __librt_sys_lwmutex_unlock_r;
}

/* Called by lv2-prx-init.c after the module's destructors. */
void __psl1ght_prx_libc_fini(void)
{
	int i;

	fflush(stdout);
	fflush(stderr);
	for (i = 0; i < MAX_LOCKS; i++)
		if (locks[i]) {
			__librt_sys_lwmutex_destroy_r(_REENT, locks[i]);
			locks[i] = NULL;
		}
	if (heap_base) {
		sysMemoryFree(heap_base);
		heap_base = 0;
		heap_size = heap_used = 0;
	}
}
