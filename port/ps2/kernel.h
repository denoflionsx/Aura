// Host-side interface to the EE kernel replacement (port/ps2/kernel.cpp).
//
// EE threads run on host threads, but only one at a time: the scheduler
// passes a single "running" token by PS2 rules (lowest priority number wins,
// FIFO within a priority, switches only at kernel calls). Game code therefore
// sees the same single-core ordering it had on the EE.
//
// Interrupts are delivered on the host thread that raises them (the host main
// loop for VBLANK, the DMA code for DMAC). Like real interrupts they run
// concurrently with the current EE thread; DIntr()/EIntr() hold them off.
#pragma once

#include <chrono>

// Interrupt causes: the SDK's eekernel.h macros (the same values) where it is included.
#ifndef INTC_GS
#define INTC_GS 0
#define INTC_SBUS 1
#define INTC_VBLANK_S 2
#define INTC_VBLANK_E 3
#define INTC_VIF0 4
#define INTC_VIF1 5
#define INTC_VU0 6
#define INTC_VU1 7
#define INTC_IPU 8
#define INTC_TIM0 9
#endif

namespace ps2 {

// Creates the EE main thread (priority 1) running `entry` and returns immediately.
void kernel_boot(int (*entry)());

// Logs every EE thread's state and what it waits on (debugging).
void kernel_dump();

// EE thread id of the calling host thread, or -1 for host and interrupt context.
int kernel_current_thread();
// Deterministic runs (clock.h): the EE idle (every thread waits); timers due on the virtual clock
// woken (the host loop, after each field).
bool kernel_idle();
void kernel_wake_timers();   // before the field's vblank: due timers' threads made ready
void kernel_dispatch_idle(); // after it: an idle EE runs the next ready thread

// EE thread holding the EE (-1 when every thread waits). Unsynchronized; for profiling.
int kernel_running_thread();

#ifndef _WIN32
// Host thread running EE thread `id` (Linux), for the profiler.
bool kernel_host_thread(int id, unsigned long* out);
#endif

// True once the EE main thread has returned or Exit() was called.
bool kernel_exited();
int kernel_exit_code();

// Blocks the calling EE thread for `duration`, letting other EE threads run (a device the
// SDK call waits on: the disc drive delivering streamed sectors). From host context: sleeps.
void kernel_block_for(std::chrono::microseconds duration);

// Calls the INTC / DMAC handlers registered for `cause` / `channel`.
void raise_intc(int cause);
void raise_dmac(int channel);

} // namespace ps2
