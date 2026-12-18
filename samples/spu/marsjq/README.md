# MARS job queue sample

libspumars runs two kinds of work on the SPUs: tasks, which are programs with a life of their
own, and jobs. A job is a short SPU program run once on a set of inputs: the PPU describes it in
a job descriptor and submits it to a job queue, and the queue's modules, one per SPU, load its
program and inputs, run it and put its output back. While a job runs, a module loads the next
job's descriptor and inputs, and the output of the job before goes out.

This sample tests the job queue on the PPU and SPU side and times it. It prints one line per
check and `MARS job queue sample PASSED` at the end, with how long it took. A sample that
has not finished after 30 s hung, in a module most likely: a watchdog then prints a `FAIL` and
ends it, and the last check above is where it hung.

Build it with `make`, and `make run` sends it to the PS3 with `ps3load`. It builds against the
installed libspumars: after changing the library, `make install` in `common/libspumars`, then
`make clean && make` here.

## Writing a job

A job is an SPU program with `mars_job_main` as its entry, from `<mars/job.h>`:

```c
#include <spu_mfcio.h>
#include <mars/job.h>

struct my_params {
	uint64_t out_ea;
	uint32_t add;
	uint32_t pad;
};

void mars_job_main(const struct mars_job_env *env, const struct mars_job *job)
{
	const struct my_params *params = MARS_JOB_USER_DATA(job);
	const uint32_t *in = env->in;
	uint32_t *out = env->out, i, words = job->header.in_size / 4;

	for (i = 0; i < words; i++)
		out[i] = in[i] + params->add;

	/* the module waits for this tag: the output goes out while the next job runs */
	mfc_put(out, params->out_ea, job->header.in_size, env->dma_tag, 0, 0);
}
```

`env` says where the job's buffers are in local storage. They may lie elsewhere on each run, as
the module loads the next job beside the running one:

| Field | What it holds |
|---|---|
| `in` | the inputs, back to back in the order of the descriptor |
| `out` | room for the output, or `in` itself for a job with `MARS_JOB_FLAG_INOUT` |
| `scratch` | `scratch_size` bytes of the job's own, contents undefined |
| `ro[]`, `num_ro` | the read-only entries, each 128-byte aligned; cached for later jobs, so never written to |
| `dma_tag` | the tag to put the output on |
| `free`, `free_size` | for an exclusive job, the local storage between its scratch and its stack |
| `error` | 0 when the job starts; set it with `mars_job_fail()` |

A job that cannot do its work says so with `mars_job_fail(env, error)`, any error but 0, and
returns as it would. It counts as finished all the same, and its fence counts it as failed and
keeps the error of the first job that failed: `mars_jq_fence_failed(fence, &count, &error)` reads
both, once `mars_jq_fence_wait` returned. A job without a fence fails unseen. A job the module
cannot fit in local storage, as when its program changed after the submit, fails with
`MARS_ERROR_LIMIT` and does not run.

A job must keep to these rules:

- It puts its output on `env->dma_tag` and need not wait for it. DMA on any other tag must be done
  before it returns.
- It uses no DMA tag the module or kernel uses: tags 29 to 31, and of the output tags from
  `MARS_JOB_DMA_TAG` (1 and 2) only its own `env->dma_tag`. An exclusive job may use 1 and 2.
- It runs to its end without waiting for the host or for other jobs. A job that waits for a host
  thread, which waits on a fence that the job holds back, deadlocks.
- It keeps nothing in local storage from one run to the next. Its bss is zeroed and its data
  loaded again for each run; only its text and read-only data stay.

## Building a job

A job is linked from LS address 0, without start files, and keeps its relocations and symbols:
`mars_job_program_create` relocates it to where the modules run it. Any code works, libc and
addresses in initialized data included. `spu_rules` has what that takes: compile with
`$(JOB_CFLAGS)` and link the target `name.job`, which the `%.job` rule links with
`$(JOB_LDFLAGS)`. Do not strip a `.job` file: without its relocations it cannot be moved, and
`mars_job_program_create` refuses it with `MARS_ERROR_FORMAT`. `spu/Makefile` here does that and copies the result to
`data/job.bin`, which the PPU program embeds like any other binary.

`mars_job_program_create_at` makes the program to run further into the job's LS, at an offset
that is a multiple of 128; `mars_job_program_create` makes it at 0.

An existing PSL1GHT install has the `spu_rules` from before the job queue: `make install` does not
replace it, `make install-ctrl` at the top of PSL1GHT does. With the old rules, which have other
`JOB_CFLAGS` and `JOB_LDFLAGS` and no `%.job` rule, building a job fails with
`creating run-time relocation for '...'`, which does not say why.

## Running jobs

On the PPU, from `<mars/jq.h>`:

```c
MARS_JOB_TYPE(my_job, 128);	/* a descriptor type of 128 bytes */

uint64_t program, fence;
struct mars_jq_id jq;
struct my_job job;
struct my_params *params;

mars_job_program_create(job_bin, job_bin_size, &program);	/* copies and relocates the job's program */
mars_jq_create(mars, &jq, "my queue", NULL);	/* a module on every SPU of the context */
mars_jq_fence_create(&fence);

memset(&job, 0, sizeof(job));
job.header.program_ea = program;
job.header.size = sizeof(job);
job.header.dma_ea_high = mars_ptr_to_ea(in) >> 32;
job.header.num_in = 1;
job.header.in_size = bytes;
job.header.out_size = bytes;
mars_job_dma_set(&MARS_JOB_DMA(&job)[0], bytes, mars_ptr_to_ea(in));

params = MARS_JOB_USER_DATA(&job);
params->out_ea = mars_ptr_to_ea(out);
params->add = 1;

mars_jq_submit(&jq, (struct mars_job *)&job, 0, fence, 0);	/* group 0, counted on fence */
mars_jq_fence_wait(fence);					/* every job of fence finished */

mars_jq_destroy(&jq);
mars_jq_fence_destroy(fence);
mars_job_program_destroy(program);
```

The descriptor holds a 48-byte header, then the DMA entries (inputs first, then read-only data),
then the job's own data, which `MARS_JOB_USER_DATA` finds. It must stay unchanged until the job
finished, unless it is submitted with `MARS_JQ_SUBMIT_COPY` to a queue with `copy_size`: then the
job runs from a copy, and the descriptor may be written anew for the next job once submit returned.
What it names, its program and buffers, must still stay.

Jobs belong to one of 16 groups. `mars_jq_barrier` orders the groups it names: their jobs
submitted after it start once those submitted before it finished. Jobs of other groups go on
meanwhile, and a module whose job waits at a barrier leaves its SPU to other work after a short
while, unless its modules busy-wait. A fence counts
the jobs submitted with it, and `mars_jq_fence_wait` returns once they all finished;
`mars_jq_fence_wait_timeout` gives up after a time, `mars_jq_fence_try_wait` at once.
`mars_jq_invalidate` drops the programs and read-only data the modules cached.

Options of a queue, in `struct mars_jq_params`:

| Field or flag | What it does |
|---|---|
| `depth` | commands the queue holds, a power of 2 from 16 to 16384; a submit waits for room |
| `num_spus` | modules, and so SPUs at once; 0 for every MPU of the context |
| `priority` | workload priority of the modules |
| `jobs_per_take` | jobs a module takes at once, and ahead while one runs (default 2) |
| `MARS_JQ_FLAG_BUSY_WAIT` | modules keep their SPUs while the queue is empty, yielding them only to other workloads |
| `MARS_JQ_FLAG_NO_PREFETCH` | a module loads a job only once the one before finished |
| `program_area` | LS bytes, a multiple of 128, kept for programs made side by side with `mars_job_program_create_at`: a module keeps up to 4 of them loaded (five or more whose jobs take turns load their text for every job), every job's buffers start after the area, and a job whose program does not lie within it is refused; 0 (the default) starts each job's buffers after its own program |
| `copy_size` | bytes of the largest descriptor `MARS_JQ_SUBMIT_COPY` copies, a multiple of 16 up to 512; the queue keeps a copy for every job it can have, about `depth` + 6 per module, each rounded up to 128 bytes; 0 (the default) for no copies |

Options of a submit: `MARS_JQ_SUBMIT_TRY` returns `MARS_ERROR_BUSY` at once when the queue is
full; `MARS_JQ_SUBMIT_EXCLUSIVE` runs the job alone on its SPU, with the local storage beyond its
buffers and the DMA tags of other jobs; `MARS_JQ_SUBMIT_COPY` runs it from a copy of its
descriptor.

`mars_jq_submit_list` submits several jobs of one group on one fence: it checks every descriptor
first and submits none when one is refused, then claims as many positions as the queue has room
for in one update, counts them on the fence at once and wakes idle modules once. On the PS3,
1024 jobs cost the host about 330 us as one list against 1100 to 1500 us one at a time. With
`MARS_JQ_SUBMIT_TRY` a list goes in whole or not at all.

A MARS task submits jobs too, with `mars_task_jq_submit` from `<mars/task_jq.h>` in
`libspumarstask`. It builds the descriptor in its own local storage, and the job runs from a copy
of it, so the queue needs a `copy_size`. A task finding the queue full yields until there is room,
unless it gives `MARS_JQ_SUBMIT_TRY`; its submits wake idle modules and count on fences the host
waits for. `task/source/task.c` here is such a task:

```c
struct mars_jq_id id = { mars_context_ea, jq_ea };	/* passed in by the host */

job.header.program_ea = program_ea;
...
ret = mars_task_jq_submit(&id, (const struct mars_job *)&job, 0, fence_ea, 0);
```

## Limits

| What | Limit |
|---|---|
| job descriptor | 64 to 512 bytes (`MARS_JOB_SIZE_MIN`, `MARS_JOB_SIZE_MAX`), a multiple of 16 |
| input entry | at most 16 KB (`MARS_JOB_DMA_SIZE_MAX`), a multiple of 16 |
| read-only entries | at most 4 (`MARS_JOB_RO_MAX`), each a multiple of 16 |
| local storage | the program from its offset on, its bss, `in_size`, `out_size`, `scratch_size`, the stack and the read-only data together must fit in `MARS_JOB_LS_MAX` bytes; submit refuses a job that does not, with `MARS_ERROR_LIMIT` |
| stack | `stack_size`, or 8 KB (`MARS_JOB_STACK_SIZE_DEFAULT`) when 0 |

## What the tests cover

| File | Tests |
|---|---|
| `source/main.c` | jobs fanned out over every SPU; barriers; invalidation; two programs in turn; a job that leaves room for one buffer slot only; what submit refuses; a full queue; exclusive jobs; a queue waiting at a barrier beside another; speed on one SPU with and without prefetch; how bursts of jobs spread over the SPUs |
| `source/paths.c` | jobs computing in place; four inputs; read-only entries and their cache; a queue made where a destroyed one was; a stack of the job's own size; a queue on fewer SPUs than the context has; busy-waiting modules; more jobs of a group than its counters reach; jobs from copies of one descriptor written anew for each, and the copy sizes and descriptors refused; lists of jobs: refused ones leave nothing, longer than the queue, from copies, all or none with `MARS_JQ_SUBMIT_TRY`, a fence counting each job of a list, and the host's cost timed |
| `source/reloc.c` | jobs whose text and initialized data hold addresses, of two programs in turn; programs that cannot be relocated; a program made 4 KB into the job's LS, and offsets refused; two programs in a queue's program area, with buffers after it, and the areas and jobs refused; programs a module keeps loaded: one made where a destroyed one was, two that overlap, five in turn; two programs in turn with and without an area, timed |
| `source/threads.c` | several threads submitting to one queue, one job at a time and in lists, and asleep on one fence; fence waits that give up; a module that leaves its SPU at a barrier holding a full take, of descriptors and of copies; copies a module holds off its SPU while other jobs go through every other copy; destroying a queue that still has jobs queued, or waiting at a barrier |
| `source/failed.c` | jobs that fail: a fence counting them and keeping the first error, a job that takes its error back, jobs after them that do not fail, jobs failing on every SPU, a job the module cannot fit, and what `mars_jq_fence_failed` refuses |
| `source/tasks.c` | jobs submitted from MARS tasks: what a task's submit refuses; a task filling a queue of 16 from idle modules; two tasks and the host on one queue at once; `MARS_JQ_SUBMIT_TRY` from a task behind a hold, and the fence counting its jobs; copies a task took that a module holds off its SPU |
| `spu/source/job.c` | the job all of them run, in a mode each test picks |
| `task/source/task.c` | the MARS task that submits jobs for `source/tasks.c` |

Lines starting with `..` report timings, not checks:

```
  ..   compute, prefetch: 1024 jobs of 16 KB on 1 SPU in 7664 us, 7.48 us a job
  ..   2 per take, taking ahead: 1 job 107 us, 6 jobs 116 us, 12 jobs 178 us
```

The speed lines time 1024 jobs on one SPU, with prefetch and without: jobs that compute on their
16 KB, and jobs that only copy it. The spread lines time bursts of 1, 6 and 12 jobs of some 60 µs
on every SPU: spread evenly, 6 take about as long as 1, and 12 as long as 2.
