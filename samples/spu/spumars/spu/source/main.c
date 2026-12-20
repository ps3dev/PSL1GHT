#include <stdio.h>
#include <mars/task.h>
#include <sys/spu_printf.h>

#define ITERATIONS		3

int marsTaskMain(const marsTaskArgs *task_args)
{
	int i;
	uint64_t barrier_ea = task_args->type.u64[0];
	
	spu_printf("MPU(%d): %s - Hello!\n", marsTaskGetKernelId(), marsTaskGetName());
	
	for(i=0;i < ITERATIONS;i++) {
		spu_printf("MPU(%d): %s pre barrier work\n", marsTaskGetKernelId(), marsTaskGetName());
		marsTaskBarrierNotify(barrier_ea);
		marsTaskBarrierWait(barrier_ea);
		spu_printf("MPU(%d): %s post barrier work\n", marsTaskGetKernelId(), marsTaskGetName());
	}
	
	return 0;
}
