#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>

#include <sys/spu.h>
#include <sys/thread.h>
#include <sys/event_queue.h>

#include <mars/task.h>

#include "spu_bin.h"

#define NUM_TASKS		10

int main(int argc,char *argv[])
{
	marsTaskArgs task_args;
	marsContext *mars_ctx;
	marsTaskId task_id[NUM_TASKS];
	int i;
	u64 barrier_ea;
	
	printf("SPU MARS sample start\n");

	sysSpuInitialize(6,0);
	sysSpuPrintfInitialize(200, NULL);

	marsContextCreate(&mars_ctx, 6, 200, 100);
	marsTaskBarrierCreate(mars_ctx, &barrier_ea, NUM_TASKS);
	
	for(i=0;i < NUM_TASKS;i++) {
		char name[16];
		
		sprintf(name, "Task %d", i);
		
		marsTaskCreate(mars_ctx, &task_id[i], name, spu_bin, MARS_TASK_CONTEXT_SAVE_SIZE_MAX);
		
		task_args.type.u64[0] = barrier_ea;
		marsTaskSchedule(&task_id[i], &task_args, 0);
	}

	for(i=0;i < NUM_TASKS;i++) {
		marsTaskWait(&task_id[i], NULL);
		marsTaskDestroy(&task_id[i]);
	}
	
	marsTaskBarrierDestroy(barrier_ea);
	marsContextDestroy(mars_ctx);
	
	printf("SPU MARS sample end\n");

	return 0;
}