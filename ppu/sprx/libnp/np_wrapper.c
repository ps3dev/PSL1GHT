#include <stdlib.h>
#include <np/np.h>

/* sceNpDrmProcessExitSpawn(2) take argv and envp as arrays of 32-bit
   pointers; PSL1GHT's are 64-bit. */
typedef const char *ATTRIBUTE_PRXPTR str32;

extern s32 sysNpDrmProcessExitSpawnEx(const sysNpDrmKey *k_licensee, const char *path,
				      str32 *argv, str32 *envp, void *data, u32 data_size,
				      s32 priority, u64 flags);
extern s32 sysNpDrmProcessExitSpawn2Ex(const sysNpDrmKey *k_licensee, const char *path,
				       str32 *argv, str32 *envp, void *data, u32 data_size,
				       s32 priority, u64 flags);

/* A 32-bit copy of a NULL-terminated array (NULL for NULL).  Not freed: on
   success the process is replaced. */
static str32 *array32(const char *const *a)
{
	str32 *a32;
	int n = 0, i;

	if (!a)
		return NULL;
	while (a[n])
		n++;
	a32 = malloc(sizeof(u32) * (n + 1));
	if (!a32)
		return NULL;
	for (i = 0; i < n; i++)
		a32[i] = a[i];
	a32[n] = NULL;
	return a32;
}

s32 sysNpDrmProcessExitSpawn(const sysNpDrmKey *k_licensee, const char *path,
			     const char *const argv[], const char *const envp[],
			     void *data, u32 data_size, s32 priority, u64 flags)
{
	str32 *argv32 = array32(argv), *envp32 = array32(envp);
	s32 ret = sysNpDrmProcessExitSpawnEx(k_licensee, path, argv32, envp32, data, data_size, priority, flags);

	free(argv32);
	free(envp32);
	return ret;
}

s32 sysNpDrmProcessExitSpawn2(const sysNpDrmKey *k_licensee, const char *path,
			      const char *const argv[], const char *const envp[],
			      void *data, u32 data_size, s32 priority, u64 flags)
{
	str32 *argv32 = array32(argv), *envp32 = array32(envp);
	s32 ret = sysNpDrmProcessExitSpawn2Ex(k_licensee, path, argv32, envp32, data, data_size, priority, flags);

	free(argv32);
	free(envp32);
	return ret;
}
