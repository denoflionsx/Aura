// Host-side interface to the EE kernel replacement (port/ps2/kernel.cpp).
//
// The game's threads are fibers on one host thread, the game's: the scheduler runs the one
// holding the EE by PS2 rules (lowest priority number wins, FIFO within a priority, switches only
// at kernel calls), so game code sees the single-core ordering it had on the EE.
//
// Interrupt handlers run on the game's host thread too, never beside game code. An interrupt
// raised there (a DMA the game started and ran on the spot) is delivered at once; one raised by
// another host thread (the DMA thread, the host loop's vblank) is posted and delivered at the
// game's next delivery point: a kernel call that enables interrupts (EIntr, EnableIntc), a wait
// for the vblank or for DMA (kernel_wait_until, kernel_poll), or the scheduler when every game
// thread waits. DIntr()/EIntr() hold them off.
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
// Deterministic runs (clock.h): the EE idle (every game thread waits, every post taken in).
bool kernel_idle();
// The host loop's wait for the game to end its frame (in sceGsSyncV again, idle, or exited). False when `limit` comes first.
void notify_frame_end();
bool wait_for_frame_end(int syncv_before, std::chrono::steady_clock::time_point limit);
int syncv_count();
double syncv_wait_ms();

// The host loop's vblank, posted. The game's thread takes each one at a delivery point: the hook
// (libgraph: the GS field flipped, the vblank count a thread waiting in sceGsSyncV sees), then
// the VBLANK_S and VBLANK_E handlers. The hook runs even while interrupts are held off (only the
// handlers wait), as the GS's registers change whatever the EE does. wake_timers (a deterministic
// run's field): threads whose timed waits are due on the advanced clock are made ready first.
void kernel_post_vblank(bool wake_timers);
void kernel_set_vblank_hook(void (*hook)());

// On the game's host thread: waits until done(arg), delivering posted interrupts meanwhile (the
// thread holding the EE keeps it, as in the SDK's busy waits). Elsewhere: polls done.
void kernel_wait_until(bool (*done)(void*), void* arg);
// On the game's host thread: delivers posted interrupts (a busy wait's step: sceGsSyncPath).
void kernel_poll();

// EE thread holding the EE (-1 when every thread waits). Unsynchronized; for profiling.
int kernel_running_thread();

#ifndef _WIN32
// The host thread running EE thread `id` (Linux: the game's, for every id), for the profiler.
bool kernel_host_thread(int id, unsigned long* out);
#endif

// True once the EE main thread has returned or Exit() was called.
bool kernel_exited();
int kernel_exit_code();

// Blocks the calling EE thread for `duration`, letting other EE threads run (a device the
// SDK call waits on: the disc drive delivering streamed sectors). From host context: sleeps.
void kernel_block_for(std::chrono::microseconds duration);
// Lets the other ready EE threads of the calling one's priority run first, then returns (no
// wait: RotateThreadReadyQueue on its own priority). From host context: nothing.
void kernel_yield();

// Calls the INTC / DMAC handlers registered for `cause` / `channel`.
void raise_intc(int cause);
void raise_dmac(int channel);

} // namespace ps2
