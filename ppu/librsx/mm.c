#include <stdlib.h>

#include <gcm_sys.h>
#include <sys/heap.h>
#include <rsx/mm.h>

#define SAFE_AREA			4096

static gcmConfiguration __rsx_config;

static heap_cntrl __rsx_heap;
static u32 __rsxheap_initialized = 0;

s32 rsxHeapInit()
{
	if(!__rsxheap_initialized) {
		void *heapBuffer;
		u32 heapBufferSize;

		gcmGetConfiguration(&__rsx_config);
		
		heapBuffer = __rsx_config.localAddress;
		heapBufferSize = __rsx_config.localSize - SAFE_AREA;
		if(heapInit(&__rsx_heap,heapBuffer,heapBufferSize)==0)
			return -1;
		__rsxheap_initialized = 1;
	}

	return 0;
}

void* rsxMemalign(u32 alignment,u32 size)
{
	if(!__rsxheap_initialized) return NULL;
	return heapAllocateAligned(&__rsx_heap,size,alignment);
}

void* rsxMalloc(u32 size)
{
	if(!__rsxheap_initialized) return NULL;
	return heapAllocate(&__rsx_heap,size);
}

void rsxFree(void *ptr)
{
	if(!__rsxheap_initialized) return;
	heapFree(&__rsx_heap,ptr);
}
