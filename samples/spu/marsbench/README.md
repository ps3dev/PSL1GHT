# MARS benchmarks

Each folder is a sample of its own: a PPU program and the SPU task it runs. Each measures one
thing libspumars does, in a few configurations, and prints how long one operation took.

| Sample | Measures | Configurations |
|---|---|---|
| `schedule` | a task from `mars_task_schedule` until `mars_task_wait` returns: kernel scheduling, loading the task, signalling the PPU | 24 tasks that do nothing, on 1 and 6 SPUs |
| `yield` | a task context switch through `mars_task_yield` | 1 task on 1 SPU (its context stays in local storage), 4 tasks on 1 SPU, 6 and 24 tasks on 6 SPUs |
| `event_flag` | a round trip between two tasks: set an event flag bit, wait for the other's | 1 pair on 1 SPU (every wait switches tasks), 1 pair on 2 SPUs, 3 pairs on 6 SPUs |
| `host_queue` | a round trip from the PPU through a task and back over two task queues: signalling the PPU and waking it | 1 task on 1, 2, 3, 4 and 6 SPUs, 6 tasks on 6 SPUs |
| `semaphore` | an acquire and release of a contended semaphore, checked by a counter it guards | 2 tasks on 2 SPUs, 6 and 24 tasks on 6 SPUs |
| `host_wait` | PPU threads waiting on a task's event flag and pushing into a queue it keeps full: the host waits the others never reach. The task answers after a delay, so the threads sleep and only its signal wakes them; a watchdog ends the program with a `FAIL` if a signal is lost | event flag and full queue, each with 1 and 2 PPU threads and a delay of 0, 0 to 40 and 100 us, on 1 SPU |

Build them all with `make` here, or one with `make` in its folder; `make run` in a folder sends it
to the PS3 with `ps3load`. Each program builds against the installed libspumars.

## Output

```
MARS benchmark: yield
tasks call mars_task_yield over and over
best and mean of 5 runs

  1 SPU, 1 task                     x.xxx us/yield best      x.xxx mean       xxxxx yields/s
  ...
```

Each configuration runs once to warm up, then 5 times measured. The time is wall time divided by
the operations of all tasks, so with several SPUs it is the time per operation of the whole
system, not of one task. Compare the **best** values: they are the least disturbed by the rest of
the system.

## Comparing builds of libspumars

To see what a change to libspumars does, run the same benchmark against each build:

1. Check out the libspumars version, then `make install` in `common/libspumars`.
2. `make clean && make` in the benchmark's folder, so it links the installed library again.
3. Run it, and keep its output.

Both sides of libspumars come from one build, so always install it whole.
