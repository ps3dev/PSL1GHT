#include <stdlib.h>

#include <mars/base.h>

void *marsMalloc(size_t size)
{
	return malloc(size);
}

void *marsRealloc(void *ptr, size_t size)
{
	return realloc(ptr, size);
}

void marsFree(void *ptr)
{
	free(ptr);
}
