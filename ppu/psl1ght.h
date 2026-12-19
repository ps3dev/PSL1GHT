/*! \file psl1ght.h
 \brief Pages and groups for the Doxygen documentation; not a header to include.

\mainpage PSL1GHT API reference

PSL1GHT is an open-source PlayStation 3 homebrew SDK. It provides libraries for
GameOS homebrew applications built with the PS3 toolchain. This reference is
generated from the SDK's public headers, which remain the authority.

\section main_topics Guides

 - \ref page_install "Installing PSL1GHT"
 - \ref spu_man
 - \ref rsxqk
 - \ref PRX.md "Building PRX modules and VSH plugins"
 - \ref page_mars "MARS: tasks and job queues on the SPUs"

\section main_headers Where the API lives

Headers are included as <tt>&lt;dir/name.h&gt;</tt>:

 - <tt>sys/</tt>, <tt>lv2/</tt>: LV2 system calls and the system library
   (threads, memory, SPUs, PRX modules, events, timers).
 - <tt>sysutil/</tt>, <tt>sysmodule/</tt>: system utilities (video, save data,
   messages, the on-screen keyboard, ...) and loading their modules.
 - <tt>rsx/</tt>: the RSX graphics chip: command buffer, GCM and shader
   programs. <tt>rsx/rsxcgc.h</tt> compiles Cg shaders at run time
   (<tt>-lrsxcgc</tt>).
 - <tt>io/</tt>, <tt>audio/</tt>, <tt>usb/</tt>: pads, keyboard, mouse, camera,
   Move, audio output and USB devices.
 - <tt>audiomix/</tt>: a 16-voice mixer that runs on the SPUs through MARS.
 - <tt>pngdec/</tt>, <tt>pngenc/</tt>, <tt>jpgdec/</tt>, <tt>font/</tt>,
   <tt>http/</tt>, <tt>ssl/</tt>, <tt>np/</tt>: decoders, fonts and network
   services.
 - <tt>vsh/</tt>: functions for VSH (XMB) plugins.
 - <tt>mars/</tt>: the MARS SPU runtime (\ref page_mars).
 - SPU side: <tt>sys/</tt> and <tt>dma/</tt> under <tt>spu/include</tt>.

\section main_links Links

 - <a href="https://github.com/ps3dev/PSL1GHT">PSL1GHT repository</a>
 - <a href="https://github.com/ps3dev/ps3dev">ps3dev</a>: the toolchain,
   libraries and PSL1GHT in one environment
 - <a href="https://github.com/ps3dev/ps3toolchain">ps3toolchain</a>
 - <a href="https://github.com/ps3dev/ps3libraries">ps3libraries</a>: SDL,
   zlib and other ported libraries
 - <a href="https://deepwiki.com/ps3dev/PSL1GHT">DeepWiki</a>
*/


/*! \page page_install Installing PSL1GHT

Most users should start from <a href="https://github.com/ps3dev/ps3dev">ps3dev</a>,
which builds the toolchain, PSL1GHT and the common libraries together.

To build PSL1GHT on its own, first install
<a href="https://github.com/ps3dev/ps3toolchain">ps3toolchain</a> and set
the environment it uses:

\code
export PS3DEV=/usr/local/ps3dev
export PSL1GHT=$PS3DEV
export PATH=$PATH:$PS3DEV/bin:$PS3DEV/ppu/bin:$PS3DEV/spu/bin
\endcode

Then, from the PSL1GHT directory:

\code
make install-ctrl
make
make install
\endcode

<tt>make install-ctrl</tt> installs the build rules the SDK build itself
needs; <tt>make install</tt> installs the headers, libraries, rules and host
tools into <tt>$PSL1GHT</tt> and <tt>$PS3DEV</tt>.

Each sample builds with \c make in its directory, giving an <tt>.elf</tt>
and a <tt>.self</tt>; <tt>make pkg</tt> packages the samples that define a
package. <tt>make doc</tt> regenerates this reference into <tt>docs/</tt>.
*/


/*! \page page_mars MARS

MARS (Multicore Application Runtime System) schedules workloads on the SPUs
(called MPUs in its API) from a kernel that stays loaded on each of them.
Programs link <tt>-lspumarstask -lspumars</tt>, adding <tt>-lspumarsjq</tt>
on the PPU for job queues; the PPU (host) and SPU builds of each library share
its name. Calls marked <b>[host]</b> run on the PPU, <b>[MPU]</b> on an SPU.
The \c spumars and \c marsjq samples show both sides.

 - \ref group_mars_context "Context": create the MARS context, the MPUs and
   kernels every other call works with.
 - \ref group_mars_task "Tasks", and the synchronization objects tasks share:
   \ref group_mars_task_barrier "barriers",
   \ref group_mars_task_event_flag "event flags",
   \ref group_mars_task_queue "queues",
   \ref group_mars_task_semaphore "semaphores" and
   \ref group_mars_task_signal "signals".
 - Job queues (<tt>mars/jq.h</tt> on the host, <tt>mars/job.h</tt> and
   <tt>mars/task_jq.h</tt> on the MPU): short jobs run by long-lived modules.
 - \ref group_mars_workload_queue "Workload queue" and
   \ref group_mars_workload_module "workload modules": the layer tasks and
   job queues are built on.
 - \ref group_mars_base "Base" and \ref group_mars_mutex "mutexes": memory,
   DMA and locking helpers.

\section sec_7_5 Task switch calls

A <b>task switch call</b> can put the calling task into the waiting state: the
kernel saves the task's context to its context save area in main memory and
runs another workload on the MPU, and restores the task (possibly on another
MPU) once it can go on. So:

 - Only a task created with a context save area can make one: a run-complete
   task (\c context_save_size 0) gets \c MARS_ERROR_FORMAT.
 - Only what the context save area covers survives: with a size below
   \c MARS_TASK_CONTEXT_SAVE_SIZE_MAX, the task's text, data, heap, stack and
   registers 80-127 must fit in it.
 - DMA transfers the task started must be complete before the call.

The calls that can switch are marked <b>(Task Switch Call)</b>; most have a
<tt>try</tt> variant that returns \c MARS_ERROR_BUSY instead of waiting.
*/

/*! \defgroup group_mars_base MARS base
 \brief Memory, DMA and atomic helpers shared by the MARS host and MPU code.
 See \ref page_mars. */
/*! \defgroup group_mars_context MARS context
 \brief Creating and destroying the MARS context. See \ref page_mars. */
/*! \defgroup group_mars_mutex MARS mutex
 \brief Mutexes in main memory, usable from the host and the MPUs. */
/*! \defgroup group_mars_task MARS task
 \brief Creating, scheduling and running MARS tasks. See \ref page_mars. */
/*! \defgroup group_mars_task_barrier MARS task barrier
 \brief Barriers that a set of tasks wait on together. */
/*! \defgroup group_mars_task_event_flag MARS task event flag
 \brief Event flags between tasks and the host. */
/*! \defgroup group_mars_task_queue MARS task queue
 \brief Fixed-size message queues between tasks and the host. */
/*! \defgroup group_mars_task_semaphore MARS task semaphore
 \brief Counting semaphores between tasks. */
/*! \defgroup group_mars_task_signal MARS task signal
 \brief Waking a waiting task. */
/*! \defgroup group_mars_workload_module MARS workload module
 \brief The MPU-side interface of a workload module. */
/*! \defgroup group_mars_workload_queue MARS workload queue
 \brief The host-side workload queue that tasks and job queues are built on. */
