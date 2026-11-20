// Fibers: the game's threads as stacks switched on one host thread (kernel.cpp's scheduler).
// Linux: ucontext on stacks mapped below 2 GiB. Windows: the system's fibers, whose stacks land
// in the low holes kernel.cpp keeps reserved (game code keeps pointers to its locals in 32-bit
// fields until milestone 5 of docs/modernization.md).
#pragma once

#include <cstddef>

namespace ps2 {

struct Fiber;

// Makes the calling host thread a fiber (the scheduler's), once.
Fiber* fiber_init_thread();
// A fiber that runs fn(arg) when first switched to. fn must never return: it switches away for
// good, and the fiber is deleted from another.
Fiber* fiber_create(size_t stack_size, void (*fn)(void*), void* arg);
void fiber_switch(Fiber* to);
void fiber_delete(Fiber* f); // not the running one

} // namespace ps2
