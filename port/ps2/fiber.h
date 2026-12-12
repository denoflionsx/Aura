// The kernel schedules game threads on one host thread.
#pragma once

namespace ps2 {

struct Fiber;

// Makes the calling host thread a fiber (the scheduler's), once.
Fiber* fiber_init_thread();
// The entry point must switch away before another fiber deletes it.
Fiber* fiber_create(void (*fn)(void*), void* arg);
void fiber_switch(Fiber* to);
void fiber_delete(Fiber* f); // not the running one

} // namespace ps2
