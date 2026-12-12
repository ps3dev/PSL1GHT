/* A module that uses newlib (malloc, snprintf, errno): linked with
   lv2-prx-libc.o it builds; without it prxgen must refuse it. */
#include <sys/moduleexport.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

SYS_MODULE_INFO(libctest, 0, 1, 0);

int libc_format(int n)
{
	char *p = malloc(32);
	int r;

	if (!p) return -errno;
	r = snprintf(p, 32, "%d", n);
	free(p);
	return r;
}
