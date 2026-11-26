// EE kernel replacement: threads, semaphores, interrupt handlers, cache ops.
// See kernel.h for the scheduling model.
#include "ps2/kernel.h"
#include "ps2/clock.h"
#include "ps2/fiber.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/timestep.h"

#include "eekernel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <pthread.h>
#endif

namespace {

// ReferThreadStatus status bits: eekernel.h's THS_RUN, THS_READY, THS_WAIT, THS_SUSPEND, THS_DORMANT.

constexpr int kMaxThreads = 256;
constexpr int kMaxSemas = 256;

enum class State { Free, Dormant, Ready, Running, Waiting };
enum class Wait { None, Sleep, Sema, Timer };

struct Thread {
    State state = State::Free;
    Wait wait = Wait::None;
    int wait_id = 0;
    bool suspended = false;
    int priority = 0;
    int init_priority = 0;
    int wakeup_count = 0;
    void (*entry)(void*) = nullptr;
    void* arg = nullptr;
    ThreadParam param {};
    // Bumped by TerminateThread/StartThread, so a timed wait of an earlier run is dropped.
    unsigned generation = 0;
    ps2::Fiber* fiber = nullptr;
};

struct Sema {
    bool used = false;
    int count = 0;
    int max_count = 0;
    int init_count = 0;
    unsigned attr = 0;
    unsigned option = 0;
    std::deque<int> waiters;
};

// The scheduler's state belongs to the game's host thread; the mutex is for the host threads
// that look at it (kernel_dump, kernel_idle).
std::mutex g_mutex;
Thread g_threads[kMaxThreads];
Sema g_semas[kMaxSemas];
std::deque<int> g_ready;
std::atomic<int> g_running { -1 };
std::atomic<bool> g_exited { false };
std::atomic<int> g_exit_code { 0 };

thread_local int t_self = -1; // the running game thread on the game's host thread; -1 = the scheduler, interrupt context, other host threads

// IMOQ_TRACE_KERNEL=1 logs thread creation, starts, status queries and wakeups.
bool trace_kernel()
{
    static const bool on = std::getenv("IMOQ_TRACE_KERNEL") != nullptr;
    return on;
}

// Holding the kernel mutex also forces host-heap allocation: kernel containers must never
// allocate from the game heap, whose DIntr/EIntr would re-enter the kernel.
struct Lock : std::unique_lock<std::mutex> {
    explicit Lock(std::mutex& m)
        : std::unique_lock<std::mutex>(m)
    {
    }
    ps2::HostAllocScope host_alloc;
};

// ---- the game's host thread ----

std::atomic<bool> g_game_thread_started { false };
std::thread::id g_game_thread_id;
#ifndef _WIN32
pthread_t g_game_pthread;
#endif
ps2::Fiber* g_sched_fiber;              // the scheduler's own (the host thread's)
std::vector<ps2::Fiber*> g_dead_fibers; // deleted by the scheduler, once switched away from
long g_switches;

bool on_game_thread()
{
    return g_game_thread_started && std::this_thread::get_id() == g_game_thread_id;
}

// ---- posts: what other host threads hand the game's thread ----

// Interrupts raised by other host threads (the DMA thread's chain ends, the host loop's vblank)
// are counted here and delivered on the game's thread at its next delivery point: a kernel call
// that enables interrupts, a wait for the vblank or for DMA, or the scheduler when every game
// thread waits. A count, not a bit: each raise runs the handlers once, as each did when handlers
// ran on the raising thread.
std::mutex g_post_mutex;
std::condition_variable g_post_cv;
std::mutex g_frame_wait_m;
std::condition_variable g_frame_wait_cv;
int g_post_intc[16];
int g_post_dmac[16];
int g_post_vblanks;                    // vblanks posted, not yet taken (kernel_post_vblank)
void (*g_vblank_hook)();               // each one's effect on the GS, before its handlers
bool g_post_wake_timers;               // a deterministic run's field: timers due on the advanced clock
std::atomic<uint64_t> g_post_seq { 0 }; // bumped by every post
std::atomic<uint64_t> g_post_seen { 0 }; // what the idle scheduler has taken in (kernel_idle)
uint64_t g_post_taken;                    // the posts delivered so far (poll_posts)

// ---- scheduler ----

int pick_next()
{
    int best = -1;
    for (int id : g_ready) {
        const Thread& t = g_threads[id];
        if (t.suspended) {
            continue;
        }
        if (best < 0 || t.priority < g_threads[best].priority) {
            best = id;
        }
    }
    return best;
}

void remove_ready(int id)
{
    g_ready.erase(std::remove(g_ready.begin(), g_ready.end(), id), g_ready.end());
}

// Threads in kernel_block_for: woken when due, by the next dispatch, or by the scheduler when
// every thread waits.
struct TimedWait {
    std::chrono::steady_clock::time_point due;
    int id;
    unsigned gen;
};
std::vector<TimedWait> g_timed;

void make_ready(int id);

void wake_due_timers()
{
    if (g_timed.empty()) {
        return;
    }
    auto now = ps2::clock_now();
    for (size_t i = 0; i < g_timed.size();) {
        TimedWait& w = g_timed[i];
        if (w.due > now) {
            i++;
            continue;
        }
        Thread& t = g_threads[w.id];
        if (t.generation == w.gen && t.state == State::Waiting && t.wait == Wait::Timer) {
            make_ready(w.id);
        }
        g_timed[i] = g_timed.back();
        g_timed.pop_back();
    }
}

// The best ready thread holds the EE now (-1: none).
void choose_next()
{
    wake_due_timers();
    int next = pick_next();
    if (next < 0) {
        g_running = -1;
    }
    else {
        remove_ready(next);
        g_threads[next].state = State::Running;
        g_running = next;
    }
}

// The calling game thread gives up the host thread to the scheduler, which runs whichever holds
// the EE; it returns when this one does again. Each game thread keeps its own host-allocation
// scope depth.
void switch_to_scheduler(Lock& lk)
{
    int depth = ps2::host_alloc_exchange(0);
    int fixed_dt = ps2::timestep_fiber_exchange(0);
    lk.unlock();
    ps2::fiber_switch(g_sched_fiber);
    lk.lock();
    ps2::timestep_fiber_exchange(fixed_dt);
    ps2::host_alloc_exchange(depth);
}

// Hands the EE to the best ready thread. A game thread that no longer holds it switches away
// until it does again; in interrupt context and the scheduler it only chooses.
void dispatch(Lock& lk)
{
    choose_next();
    if (t_self >= 0 && g_running != t_self) {
        switch_to_scheduler(lk);
    }
}

// Called by an EE thread after it made another thread ready.
void preempt_if_needed(Lock& lk)
{
    if (t_self < 0) {
        // Interrupt context, the scheduler: only start something if the EE is idle.
        if (g_running < 0) {
            dispatch(lk);
        }
        return;
    }
    int next = pick_next();
    if (next >= 0 && g_threads[next].priority < g_threads[t_self].priority) {
        g_threads[t_self].state = State::Ready;
        g_ready.push_front(t_self); // a preempted thread keeps its place at the head
        dispatch(lk);
    }
}

void make_ready(int id)
{
    Thread& t = g_threads[id];
    t.state = State::Ready;
    t.wait = Wait::None;
    t.wait_id = 0;
    g_ready.push_back(id);
}

void block_current(Lock& lk, Wait why, int wait_id)
{
    if (t_self < 0) {
        ps2_log("[kernel] a wait outside a game thread (host thread or interrupt context)");
        std::abort();
    }
    Thread& me = g_threads[t_self];
    me.state = State::Waiting;
    me.wait = why;
    me.wait_id = wait_id;
    dispatch(lk);
}

bool valid_thread(int id)
{
    return id > 0 && id < kMaxThreads && g_threads[id].state != State::Free;
}

bool valid_sema(int id)
{
    return id > 0 && id < kMaxSemas && g_semas[id].used;
}

void fiber_main(void* p)
{
    int id = static_cast<int>(reinterpret_cast<intptr_t>(p));
    Thread& t = g_threads[id];
    t.entry(t.arg);
    Lock lk(g_mutex);
    t.state = State::Dormant;
    g_dead_fibers.push_back(t.fiber);
    t.fiber = nullptr;
    choose_next();
    switch_to_scheduler(lk); // never resumed
    std::abort();
}

void start_fiber(int id)
{
    Thread& t = g_threads[id];
    if (t.fiber) {
        g_dead_fibers.push_back(t.fiber);
    }
    t.fiber = ps2::fiber_create(0, fiber_main, reinterpret_cast<void*>(static_cast<intptr_t>(id)));
}

// ---- interrupts ----

struct Handler {
    int id;
    int (*func)(int);
};

// Interrupt enable is per EE thread, as the EE saves it with each thread's context: an
// interrupt is deliverable when the running EE thread has not disabled interrupts. Handlers run
// on the game's host thread only, so a handler never overlaps game code.
std::atomic<bool> g_intr_off[kMaxThreads];
bool g_sched_intr_off = false; // DIntr in the scheduler's context (no game thread)
bool g_in_handler = false;
// Fixed-size tables: the interrupt path must not allocate (on an EE thread that would go to
// the game heap, whose DIntr/EIntr re-enter this code).
constexpr int kMaxHandlers = 8;

struct HandlerTable {
    Handler h[kMaxHandlers];
    int count = 0;
};

HandlerTable g_intc_handlers[16];
HandlerTable g_dmac_handlers[16];
bool g_intc_enabled[16];
bool g_dmac_enabled[16];
int g_next_handler_id = 1;

int add_handler(HandlerTable* table, int cause, int (*func)(int), int next)
{
    if (cause < 0 || cause >= 16) {
        return -1;
    }
    Lock lk(g_mutex);
    HandlerTable& t = table[cause];
    if (t.count >= kMaxHandlers) {
        ps2_log("[kernel] too many handlers for cause %d", cause);
        return -1;
    }
    Handler h { g_next_handler_id++, func };
    if (next < 0) {
        for (int i = t.count; i > 0; i--) {
            t.h[i] = t.h[i - 1];
        }
        t.h[0] = h;
    }
    else {
        t.h[t.count] = h;
    }
    t.count++;
    return h.id;
}

int remove_handler(HandlerTable* table, int cause, int id)
{
    if (cause < 0 || cause >= 16) {
        return -1;
    }
    Lock lk(g_mutex);
    HandlerTable& t = table[cause];
    int out = 0;
    for (int i = 0; i < t.count; i++) {
        if (t.h[i].id != id) {
            t.h[out++] = t.h[i];
        }
    }
    t.count = out;
    return 0;
}

// Returns false when the cause is disabled: the interrupt then stays pending until enabled,
// as a latched status bit does on the EE.
bool run_handlers(HandlerTable* table, bool* enabled, int cause)
{
    Handler handlers[kMaxHandlers];
    int count;
    {
        Lock lk(g_mutex);
        if (!enabled[cause]) {
            return false;
        }
        count = table[cause].count;
        for (int i = 0; i < count; i++) {
            handlers[i] = table[cause].h[i];
        }
    }
    for (int i = 0; i < count; i++) {
        // On the EE a negative return stops the handler chain.
        if (handlers[i].func(cause) < 0) {
            break;
        }
    }
    return true;
}

// Runs pending interrupts in interrupt context (no game thread: t_self -1, the host heap), as
// they ran on the raising host thread before.
void drain_pending(int vblanks)
{
    int self = t_self;
    t_self = -1;
    int depth = ps2::host_alloc_exchange(0);
    int fixed_dt = ps2::timestep_fiber_exchange(0);
    for (;;) {
        int intc[16];
        int dmac[16];
        bool any = false;
        {
            std::lock_guard<std::mutex> pl(g_post_mutex);
            for (int i = 0; i < 16; i++) {
                intc[i] = g_post_intc[i];
                dmac[i] = g_post_dmac[i];
                g_post_intc[i] = g_post_dmac[i] = 0;
                any = any || intc[i] || dmac[i];
            }
        }
        if (!any && !vblanks) {
            break;
        }
        bool held_intc[16] = {};
        bool held_dmac[16] = {};
        bool held = false;
        for (int i = 0; i < 16; i++) {
            for (int n = 0; n < intc[i]; n++) {
                if (!run_handlers(g_intc_handlers, g_intc_enabled, i)) {
                    held = held_intc[i] = true;
                    break;
                }
            }
            for (int n = 0; n < dmac[i]; n++) {
                if (!run_handlers(g_dmac_handlers, g_dmac_enabled, i)) {
                    held = held_dmac[i] = true;
                    break;
                }
            }
        }
        for (; vblanks > 0; vblanks--) {
            if (g_vblank_hook) {
                g_vblank_hook();
            }
            for (int cause : { INTC_VBLANK_S, INTC_VBLANK_E }) {
                if (!held_intc[cause] && !run_handlers(g_intc_handlers, g_intc_enabled, cause)) {
                    held = held_intc[cause] = true;
                }
            }
        }
        if (held) {
            std::lock_guard<std::mutex> pl(g_post_mutex);
            for (int i = 0; i < 16; i++) {
                g_post_intc[i] |= held_intc[i] ? 1 : 0;
                g_post_dmac[i] |= held_dmac[i] ? 1 : 0;
            }
            break; // until the cause is enabled
        }
    }
    ps2::timestep_fiber_exchange(fixed_dt);
    ps2::host_alloc_exchange(depth);
    t_self = self;
}

bool deliverable()
{
    if (g_in_handler || !on_game_thread()) {
        return false; // nested: the running drain loop picks it up
    }
    int running = g_running;
    if (running > 0 && running < kMaxThreads && g_intr_off[running]) {
        return false;
    }
    if (t_self < 0 && g_sched_intr_off) {
        return false;
    }
    return true;
}

// On the game's host thread: a deterministic field's timers readied (ready, not running: the
// field's vblank handlers come first), then pending interrupts delivered, unless held off.
uint64_t deliver_now()
{
    uint64_t seq = g_post_seq;
    if (!on_game_thread() || g_in_handler) {
        return seq;
    }
    bool wake;
    int vblanks;
    {
        std::lock_guard<std::mutex> pl(g_post_mutex);
        seq = g_post_seq;
        wake = g_post_wake_timers;
        g_post_wake_timers = false;
        vblanks = g_post_vblanks;
        g_post_vblanks = 0;
    }
    if (wake) {
        Lock lk(g_mutex);
        wake_due_timers();
    }
    if (deliverable()) {
        g_post_taken = seq;
        g_in_handler = true;
        drain_pending(vblanks);
        g_in_handler = false;
    }
    else if (vblanks) {
        // Held off: the GS still sees each vblank now; its handlers wait.
        for (int i = 0; i < vblanks; i++) {
            if (g_vblank_hook) {
                g_vblank_hook();
            }
        }
        std::lock_guard<std::mutex> pl(g_post_mutex);
        g_post_intc[INTC_VBLANK_S] += vblanks;
        g_post_intc[INTC_VBLANK_E] += vblanks;
    }
    return seq;
}

// Each kernel call is a delivery point, as an interrupt would arrive on the EE whatever the thread
// does: a thread that only yields (RotateThreadReadyQueue, the movie decoder's loop) gets its
// vblank handler, which suspends it so lower threads run.
void poll_posts()
{
    if (g_post_seq != g_post_taken) {
        deliver_now();
    }
}

void raise(int* counts, int cause)
{
    {
        std::lock_guard<std::mutex> pl(g_post_mutex);
        counts[cause]++;
        g_post_seq++;
    }
    if (on_game_thread()) {
        deliver_now();
    }
    else {
        g_post_cv.notify_all();
    }
}

} // namespace

// ---- host interface ----

static void reschedule(Lock& lk, bool from_interrupt); // (below: the kernel's own)

namespace ps2 {

static int (*g_main_entry)();

static void main_thread_entry(void*)
{
    int code = g_main_entry();
    g_exit_code = code;
    g_exited = true;
    notify_frame_end();
}

// The game's host thread: the scheduler runs the game thread holding the EE until it gives the
// EE up, and between them delivers what other host threads posted; when every game thread
// waits, it waits for a post or the next timed wait.
static void game_thread_main()
{
    g_sched_fiber = fiber_init_thread();
    {
        Lock lk(g_mutex);
        start_fiber(1);
    }
    for (;;) {
        {
            Lock lk(g_mutex);
            for (Fiber* f : g_dead_fibers) {
                fiber_delete(f);
            }
            g_dead_fibers.clear();
        }
        uint64_t seq = deliver_now();
        Lock lk(g_mutex);
        if (g_running < 0) {
            choose_next();
        }
        int id = g_running;
        if (id >= 0) {
            t_self = id;
            int depth = host_alloc_exchange(0);
            int fixed_dt = timestep_fiber_exchange(0);
            lk.unlock();
            fiber_switch(g_threads[id].fiber);
            lk.lock();
            timestep_fiber_exchange(fixed_dt);
            host_alloc_exchange(depth);
            t_self = -1;
            g_switches++;
            continue;
        }
        bool timed = !g_timed.empty() && !deterministic();
        auto due = timed ? g_timed.front().due : std::chrono::steady_clock::time_point();
        for (const TimedWait& w : g_timed) {
            due = std::min(due, w.due);
        }
        lk.unlock();
        std::unique_lock<std::mutex> pl(g_post_mutex);
        g_post_seen = seq;
        if (g_post_seq != seq) {
            continue;
        }
        pl.unlock();
        notify_frame_end();
        pl.lock();
        if (g_post_seq != seq) {
            continue;
        }
        if (timed) {
            g_post_cv.wait_for(pl, due - clock_now(), [&] { return g_post_seq != seq; });
        }
        else {
            g_post_cv.wait(pl, [&] { return g_post_seq != seq; });
        }
    }
}

void kernel_boot(int (*entry)())
{
    g_main_entry = entry;
    {
        Lock lk(g_mutex);
        Thread& t = g_threads[1];
        t.state = State::Dormant;
        t.priority = t.init_priority = 1;
        t.entry = main_thread_entry;
        make_ready(1);
    }
    HostAllocScope host_alloc;
    std::thread game([] {
        g_game_thread_id = std::this_thread::get_id();
#ifndef _WIN32
        g_game_pthread = pthread_self();
#endif
        g_game_thread_started = true;
        game_thread_main();
    });
    game.detach();
}

void kernel_dump()
{
    static const char* kState[] = { "free", "dormant", "ready", "running", "waiting" };
    Lock lk(g_mutex);
    ps2_log("[kernel] EE threads (running: %d); %ld switches", g_running.load(), g_switches);
    for (int id = 1; id < kMaxThreads; id++) {
        const Thread& t = g_threads[id];
        if (t.state == State::Free) {
            continue;
        }
        const char* wait = t.wait == Wait::Sleep ? "sleep" : t.wait == Wait::Sema ? "sema" : t.wait == Wait::Timer ? "timer" : "-";
        ps2_log("[kernel]   %3d prio %3d %-8s wait %-5s id %d entry %p", id, t.priority, kState[static_cast<int>(t.state)], wait, t.wait_id,
            reinterpret_cast<void*>(t.entry));
    }
}

// Deterministic runs (clock.h): the EE idle, every game thread waiting, with every post taken in.
bool kernel_idle()
{
    return g_running < 0 && g_post_seen == g_post_seq;
}

void notify_frame_end()
{
    {
        std::lock_guard<std::mutex> lk(g_frame_wait_m);
    }
    g_frame_wait_cv.notify_all();
}

bool wait_for_frame_end(int syncv_before, std::chrono::steady_clock::time_point limit)
{
    auto ready = [&] {
        if (kernel_exited()) {
            return true;
        }
        bool waits = game_waits_for_vblank();
        return waits ? syncv_count() != syncv_before : kernel_idle();
    };
    if (ready()) {
        return true;
    }
    std::unique_lock<std::mutex> lk(g_frame_wait_m);
    return g_frame_wait_cv.wait_until(lk, limit, ready);
}

void kernel_post_vblank(bool wake_timers)
{
    {
        std::lock_guard<std::mutex> pl(g_post_mutex);
        g_post_wake_timers = g_post_wake_timers || wake_timers;
        g_post_vblanks++;
        g_post_seq++;
    }
    g_post_cv.notify_all();
}

void kernel_set_vblank_hook(void (*hook)())
{
    g_vblank_hook = hook;
}

void kernel_wait_until(bool (*done)(void*), void* arg)
{
    if (!on_game_thread() || g_in_handler) {
        while (!done(arg)) {
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        return;
    }
    for (;;) {
        uint64_t seq = deliver_now();
        if (done(arg)) {
            return;
        }
        std::unique_lock<std::mutex> pl(g_post_mutex);
        g_post_cv.wait_for(pl, std::chrono::milliseconds(100), [&] { return g_post_seq != seq; });
    }
}

void kernel_poll()
{
    deliver_now();
}

} // namespace ps2

// The game's waits for an interrupt with no SDK call in them (decomp patches: mpeg.cpp's
// videoDecMain), ported as delivery points.
extern "C" void PC_InterruptPoll(void)
{
    ps2::kernel_poll();
}

namespace ps2 {

int kernel_current_thread()
{
    return t_self;
}

#ifndef _WIN32
bool kernel_host_thread(int id, unsigned long* out)
{
    if (id <= 0 || id >= kMaxThreads || !g_game_thread_started) {
        return false;
    }
    *out = g_game_pthread; // every game thread runs on it
    return true;
}
#endif

int kernel_running_thread()
{
    return g_running; // for sampling
}

bool kernel_exited()
{
    return g_exited;
}

int kernel_exit_code()
{
    return g_exit_code;
}

void raise_intc(int cause)
{
    if (cause >= 0 && cause < 16) {
        raise(g_post_intc, cause);
    }
}

void raise_dmac(int channel)
{
    if (channel >= 0 && channel < 16) {
        raise(g_post_dmac, channel);
    }
}

} // namespace ps2

// ---- SDK entry points (eekernel.h) ----

int CreateThread(struct ThreadParam* param)
{
    Lock lk(g_mutex);
    for (int id = 2; id < kMaxThreads; id++) {
        Thread& t = g_threads[id];
        if (t.state != State::Free) {
            continue;
        }
        t.state = State::Dormant;
        t.param = *param;
        t.entry = reinterpret_cast<void (*)(void*)>(param->entry);
        t.priority = t.init_priority = param->initPriority;
        t.wakeup_count = 0;
        t.suspended = false;
        if (trace_kernel()) {
            ps2_log("[kernel] t%d CreateThread -> %d (prio %d, entry %p)", t_self, id, t.priority, param->entry ? reinterpret_cast<void*>(param->entry) : nullptr);
        }
        return id;
    }
    return -1;
}

int DeleteThread(int tid)
{
    Lock lk(g_mutex);
    if (!valid_thread(tid) || g_threads[tid].state != State::Dormant) {
        return -1;
    }
    g_threads[tid].state = State::Free;
    return tid;
}

int StartThread(int tid, void* arg)
{
    poll_posts();
    Lock lk(g_mutex);
    if (!valid_thread(tid) || g_threads[tid].state != State::Dormant) {
        return -1;
    }
    Thread& t = g_threads[tid];
    if (trace_kernel()) {
        ps2_log("[kernel] t%d StartThread(%d)", t_self, tid);
    }
    t.generation++;
    t.arg = arg;
    t.priority = t.init_priority;
    t.wakeup_count = 0;
    t.suspended = false; // (a start is a fresh thread: a suspension from its last run doesn't carry over)
    start_fiber(tid);
    make_ready(tid);
    preempt_if_needed(lk);
    return tid;
}

int TerminateThread(int tid)
{
    Lock lk(g_mutex);
    if (!valid_thread(tid) || tid == t_self) {
        return -1;
    }
    Thread& t = g_threads[tid];
    remove_ready(tid);
    for (Sema& s : g_semas) {
        s.waiters.erase(std::remove(s.waiters.begin(), s.waiters.end(), tid), s.waiters.end());
    }
    // Its fiber is parked in the kernel (nothing of the game in flight on it): dropped.
    t.generation++;
    t.state = State::Dormant;
    t.wait = Wait::None;
    t.suspended = false; // (dormant, as the kernel leaves a terminated thread: not suspended too)
    t.wakeup_count = 0;
    if (t.fiber) {
        g_dead_fibers.push_back(t.fiber);
        t.fiber = nullptr;
    }
    return tid;
}

int GetThreadId(void)
{
    return t_self;
}

int ReferThreadStatus(int tid, struct ThreadParam* info)
{
    poll_posts();
    Lock lk(g_mutex);
    if (tid == 0) {
        tid = t_self;
    }
    if (!valid_thread(tid)) {
        if (trace_kernel()) {
            ps2_log("[kernel] t%d ReferThreadStatus(%d) invalid", t_self, tid);
        }
        return -1;
    }
    const Thread& t = g_threads[tid];
    if (trace_kernel()) {
        ps2_log("[kernel] t%d ReferThreadStatus(%d) prio %d", t_self, tid, t.priority);
    }
    int status = 0;
    switch (t.state) {
    case State::Running:
        status = THS_RUN;
        break;
    case State::Ready:
        status = THS_READY;
        break;
    case State::Waiting:
        status = THS_WAIT;
        break;
    default:
        status = THS_DORMANT;
        break;
    }
    if (t.suspended) {
        status |= THS_SUSPEND;
    }
    if (info) {
        *info = t.param;
        info->status = status;
        info->initPriority = t.init_priority;
        info->currentPriority = t.priority;
        info->waitType = t.wait == Wait::Sleep ? 1 : t.wait == Wait::Sema ? 2 : 0;
        info->waitId = t.wait_id;
        info->wakeupCount = t.wakeup_count;
    }
    return status;
}

int SleepThread(void)
{
    poll_posts();
    Lock lk(g_mutex);
    Thread& me = g_threads[t_self];
    if (trace_kernel()) {
        ps2_log("[kernel] t%d SleepThread (pending wakeups %d)", t_self, me.wakeup_count);
    }
    if (me.wakeup_count > 0) {
        me.wakeup_count--;
        return t_self;
    }
    block_current(lk, Wait::Sleep, 0);
    return t_self;
}

// After a kernel call: switch to a higher-priority ready thread (which may have been
// readied by an interrupt meanwhile), as the EE kernel does on return. Interrupt context
// never switches; it only starts a thread when the EE is idle.
static void reschedule(Lock& lk, bool from_interrupt)
{
    if (from_interrupt || g_in_handler) {
        if (g_running < 0) {
            int saved = t_self;
            t_self = -1;
            dispatch(lk);
            t_self = saved;
        }
        return;
    }
    preempt_if_needed(lk);
}

static int wakeup(int tid, bool from_interrupt)
{
    Lock lk(g_mutex);
    if (!valid_thread(tid)) {
        return -1;
    }
    Thread& t = g_threads[tid];
    if (trace_kernel()) {
        ps2_log("[kernel] t%d %sWakeupThread(%d) state %d", t_self, from_interrupt ? "i" : "", tid, static_cast<int>(t.state));
    }
    if (t.state == State::Waiting && t.wait == Wait::Sleep) {
        make_ready(tid);
    }
    else {
        t.wakeup_count++;
    }
    reschedule(lk, from_interrupt);
    return tid;
}

int WakeupThread(int tid)
{
    poll_posts();
    return wakeup(tid, false);
}

void ps2::kernel_yield()
{
    poll_posts();
    Lock lk(g_mutex);
    if (t_self < 0) {
        return;
    }
    g_threads[t_self].state = State::Ready;
    g_ready.push_back(t_self);
    dispatch(lk);
}

void ps2::kernel_block_for(std::chrono::microseconds duration)
{
    if (t_self < 0) {
        std::this_thread::sleep_for(duration);
        return;
    }
    Lock lk(g_mutex);
    int id = t_self;
    if (trace_kernel()) {
        ps2_log("[kernel] t%d blocks for %lld us", id, static_cast<long long>(duration.count()));
    }
    // Woken by a dispatch once due, or by the scheduler when every thread waits (in a
    // deterministic run, by the host loop's next field: the virtual clock).
    g_timed.push_back({ ps2::clock_now() + duration, id, g_threads[id].generation });
    block_current(lk, Wait::Timer, 0);
}

extern "C" int iWakeupThread(int tid)
{
    return wakeup(tid, true);
}

int SuspendThread(int tid)
{
    poll_posts();
    Lock lk(g_mutex);
    if (!valid_thread(tid)) {
        return -1;
    }
    g_threads[tid].suspended = true;
    if (tid == t_self) {
        g_threads[tid].state = State::Ready;
        g_ready.push_front(tid);
        dispatch(lk);
    }
    return tid;
}

int iSuspendThread(int tid)
{
    Lock lk(g_mutex);
    if (!valid_thread(tid)) {
        return -1;
    }
    g_threads[tid].suspended = true;
    return tid;
}

int ResumeThread(int tid)
{
    poll_posts();
    Lock lk(g_mutex);
    if (!valid_thread(tid)) {
        return -1;
    }
    g_threads[tid].suspended = false;
    preempt_if_needed(lk);
    return tid;
}

int RotateThreadReadyQueue(int prio)
{
    poll_posts();
    Lock lk(g_mutex);
    if (t_self >= 0 && g_threads[t_self].priority == prio) {
        g_threads[t_self].state = State::Ready;
        g_ready.push_back(t_self);
        dispatch(lk);
        return prio;
    }
    for (auto it = g_ready.begin(); it != g_ready.end(); ++it) {
        if (g_threads[*it].priority == prio) {
            int id = *it;
            g_ready.erase(it);
            g_ready.push_back(id);
            break;
        }
    }
    return prio;
}

int CreateSema(struct SemaParam* param)
{
    Lock lk(g_mutex);
    for (int id = 1; id < kMaxSemas; id++) {
        Sema& s = g_semas[id];
        if (s.used) {
            continue;
        }
        s.used = true;
        s.count = param->initCount;
        s.init_count = param->initCount;
        s.max_count = param->maxCount;
        s.attr = param->attr;
        s.option = param->option;
        s.waiters.clear();
        return id;
    }
    return -1;
}

int DeleteSema(int sema)
{
    Lock lk(g_mutex);
    if (!valid_sema(sema)) {
        return -1;
    }
    Sema& s = g_semas[sema];
    for (int tid : s.waiters) {
        make_ready(tid);
    }
    s.waiters.clear();
    s.used = false;
    preempt_if_needed(lk);
    return sema;
}

static int signal_sema(int sema, bool from_interrupt)
{
    Lock lk(g_mutex);
    if (!valid_sema(sema)) {
        return -1;
    }
    Sema& s = g_semas[sema];
    if (!s.waiters.empty()) {
        int tid = s.waiters.front();
        s.waiters.pop_front();
        make_ready(tid);
    }
    else {
        s.count++;
    }
    reschedule(lk, from_interrupt);
    return sema;
}

int SignalSema(int sema)
{
    poll_posts();
    return signal_sema(sema, false);
}

extern "C" int iSignalSema(int sema)
{
    return signal_sema(sema, true);
}

int WaitSema(int sema)
{
    poll_posts();
    Lock lk(g_mutex);
    if (!valid_sema(sema)) {
        return -1;
    }
    Sema& s = g_semas[sema];
    if (s.count > 0) {
        s.count--;
        return sema;
    }
    s.waiters.push_back(t_self);
    block_current(lk, Wait::Sema, sema);
    return valid_sema(sema) ? sema : -1;
}

extern "C" int PollSema(int sema)
{
    poll_posts();
    Lock lk(g_mutex);
    if (!valid_sema(sema) || g_semas[sema].count <= 0) {
        return -1;
    }
    g_semas[sema].count--;
    return sema;
}

int DIntr(void)
{
    if (g_in_handler || !on_game_thread()) {
        return 0; // handlers already run with interrupts disabled
    }
    bool was_off;
    if (t_self > 0) {
        was_off = g_intr_off[t_self].exchange(true);
    }
    else {
        was_off = g_sched_intr_off;
        g_sched_intr_off = true;
    }
    return was_off ? 0 : 1;
}

int EIntr(void)
{
    if (g_in_handler || !on_game_thread()) {
        return 0;
    }
    bool was_off;
    if (t_self > 0) {
        was_off = g_intr_off[t_self].exchange(false);
    }
    else {
        was_off = g_sched_intr_off;
        g_sched_intr_off = false;
    }
    deliver_now(); // interrupts that arrived while disabled, and any posted meanwhile
    return was_off ? 0 : 1;
}

int AddIntcHandler(int cause, int (*handler)(int), int next)
{
    return add_handler(g_intc_handlers, cause, handler, next);
}

int RemoveIntcHandler(int cause, int id)
{
    return remove_handler(g_intc_handlers, cause, id);
}

int EnableIntc(int cause)
{
    bool was;
    {
        Lock lk(g_mutex);
        if (cause < 0 || cause >= 16) {
            return -1;
        }
        was = g_intc_enabled[cause];
        g_intc_enabled[cause] = true;
    }
    deliver_now();
    return was ? 0 : 1;
}

int DisableIntc(int cause)
{
    Lock lk(g_mutex);
    if (cause < 0 || cause >= 16) {
        return -1;
    }
    bool was = g_intc_enabled[cause];
    g_intc_enabled[cause] = false;
    return was ? 1 : 0;
}

int AddDmacHandler(int channel, int (*handler)(int), int next)
{
    return add_handler(g_dmac_handlers, channel, handler, next);
}

int RemoveDmacHandler(int channel, int hid)
{
    return remove_handler(g_dmac_handlers, channel, hid);
}

static int set_dmac(int channel, bool on)
{
    bool was;
    {
        Lock lk(g_mutex);
        if (channel < 0 || channel >= 16) {
            return -1;
        }
        was = g_dmac_enabled[channel];
        g_dmac_enabled[channel] = on;
    }
    if (on) {
        deliver_now();
    }
    return was != on ? 1 : 0;
}

int EnableDmac(int channel)
{
    return set_dmac(channel, true);
}

int DisableDmac(int channel)
{
    return set_dmac(channel, false);
}

int iEnableDmac(int channel)
{
    return set_dmac(channel, true);
}

int iDisableDmac(int channel)
{
    return set_dmac(channel, false);
}

// Host caches are coherent with everything the port emulates.
void SyncDCache(void*, void*)
{
}

void iSyncDCache(void*, void*)
{
}

void InvalidDCache(void*, void*)
{
}

void iInvalidDCache(void*, void*)
{
}

void FlushCache(int)
{
}

void iFlushCache(int)
{
}

void InitTLB(void)
{
}

void TerminateLibrary(void)
{
}

void Exit(int status)
{
    ps2_log("[ps2] Exit(%d)", status);
    std::exit(status);
}

int ExecPS2(void*, void*, int, char**)
{
    ps2_log("[ps2] ExecPS2 is not supported; exiting");
    std::exit(0);
}

void LoadExecPS2(const char* filename, int, char**)
{
    ps2_log("[ps2] LoadExecPS2(%s) is not supported; exiting", filename ? filename : "");
    std::exit(0);
}

void ExecOSD(int, char**)
{
    ps2_log("[ps2] ExecOSD; exiting");
    std::exit(0);
}
