// EE kernel replacement: threads, semaphores, interrupt handlers, cache ops.
// See kernel.h for the scheduling model.
#include "ps2/kernel.h"
#include "ps2/clock.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include "eekernel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
// windows.h would clash with the EE kernel names this file defines; declare only these. Win32's
// ExitThread shares its name with the EE's (eekernel.h), so it is looked up at run time.
extern "C" __declspec(dllimport) void* __stdcall GetModuleHandleA(const char* name);
extern "C" __declspec(dllimport) void* __stdcall GetProcAddress(void* module, const char* name);
extern "C" __declspec(dllimport) void* __stdcall VirtualAlloc(void* addr, size_t size, unsigned long type, unsigned long protect);
extern "C" __declspec(dllimport) int __stdcall VirtualFree(void* addr, size_t size, unsigned long type);
#else
#include <pthread.h>
#include <sys/mman.h>
#endif

namespace {

// ReferThreadStatus status bits: eekernel.h's THS_RUN, THS_READY, THS_WAIT, THS_SUSPEND, THS_DORMANT.

constexpr int kMaxThreads = 256;
constexpr int kMaxSemas = 256;
#ifndef _WIN32
// Game stack sizes (often 2-4 KiB) are far too small for host code.
constexpr size_t kHostStackSize = 1024 * 1024;
#endif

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
    // Bumped by TerminateThread/StartThread so an abandoned host thread never runs again.
    unsigned generation = 0;
    std::condition_variable cv;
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

std::mutex g_mutex;
Thread g_threads[kMaxThreads];
Sema g_semas[kMaxSemas];
std::deque<int> g_ready;
int g_running = -1;
std::atomic<bool> g_exited { false };
std::atomic<int> g_exit_code { 0 };

thread_local int t_self = -1; // EE thread id of this host thread; -1 = host/interrupt context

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

void start_host_thread(int id);

// Ends the calling host thread after its EE thread was terminated: it is parked inside
// the kernel, so nothing of the game is in flight on its stack.
[[noreturn]] void exit_host_thread(Lock& lk)
{
    t_self = -1;
    lk.unlock();
#ifdef _WIN32
    typedef void(__stdcall * Win32ExitThread)(unsigned long code);
    static Win32ExitThread exit_thread = (Win32ExitThread)GetProcAddress(GetModuleHandleA("kernel32.dll"), "ExitThread");
    exit_thread(0);
    for (;;) {
    }
#else
    pthread_exit(nullptr);
#endif
}

// Switch statistics (kernel_dump): how long a woken host thread takes to resume.
std::chrono::steady_clock::time_point g_handoff_time;
double g_handoff_total_us, g_handoff_max_us;
long g_handoffs;

void note_resume()
{
    double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - g_handoff_time).count();
    g_handoff_total_us += us;
    g_handoff_max_us = us > g_handoff_max_us ? us : g_handoff_max_us;
    g_handoffs++;
}

// Hands the token to the best ready thread. If the caller is an EE thread
// that is still runnable it blocks until it gets the token back.
// Threads in kernel_block_for: woken when due, by the next dispatch (a busy EE keeps the
// kernel lock too contended for a timer thread to get it soon) or by the timer thread.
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

void dispatch(Lock& lk)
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
        if (next != t_self) {
            g_handoff_time = std::chrono::steady_clock::now();
        }
        g_threads[next].cv.notify_all();
    }
    if (t_self >= 0) {
        Thread& me = g_threads[t_self];
        unsigned gen = me.generation;
        if (g_running != t_self) {
            me.cv.wait(lk, [&] { return (g_running == t_self && me.generation == gen) || me.generation != gen; });
            if (me.generation != gen) {
                exit_host_thread(lk); // TerminateThread
            }
            note_resume();
        }
    }
}

// Called by an EE thread after it made another thread ready.
void preempt_if_needed(Lock& lk)
{
    if (t_self < 0) {
        // Interrupt/host context: only start something if the EE is idle.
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

#ifdef _WIN32
void check_stack_is_low(const char* what)
{
    volatile char probe = 0;
    if (reinterpret_cast<uintptr_t>(&probe) >= 0x80000000u) {
        ps2_log("[kernel] %s stack at %p is above 2 GiB; game pointers into it would be truncated", what, const_cast<const char*>(&probe));
        std::abort();
    }
}
#endif

void thread_body(int id, unsigned gen)
{
    t_self = id;
    Thread& t = g_threads[id];
    {
        Lock lk(g_mutex);
        t.cv.wait(lk, [&] { return (g_running == id && t.generation == gen) || t.generation != gen; });
        if (t.generation != gen) {
            exit_host_thread(lk);
        }
    }
    t.entry(t.arg);
    Lock lk(g_mutex);
    if (t.generation != gen) {
        return;
    }
    t.state = State::Dormant;
    t_self = -1; // don't wait for the token again
    dispatch(lk);
}

#ifndef _WIN32
struct HostThreadStart {
    int id;
    unsigned gen;
};

pthread_t g_host_threads[kMaxThreads];

// Host stacks live below 2 GiB (pointers into them can end up in 32-bit fields). A stack is
// reused once the thread that ran on it has been joined.
struct LiveStack {
    pthread_t thread;
    void* stack;
};
std::vector<LiveStack> g_live_stacks;
std::vector<void*> g_free_stacks;

void* take_stack()
{
    for (size_t i = 0; i < g_live_stacks.size();) {
        if (pthread_tryjoin_np(g_live_stacks[i].thread, nullptr) == 0) {
            g_free_stacks.push_back(g_live_stacks[i].stack);
            g_live_stacks[i] = g_live_stacks.back();
            g_live_stacks.pop_back();
        }
        else {
            i++;
        }
    }
    if (!g_free_stacks.empty()) {
        void* st = g_free_stacks.back();
        g_free_stacks.pop_back();
        return st;
    }
    void* st = mmap(nullptr, kHostStackSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT | MAP_NORESERVE, -1, 0);
    if (st == MAP_FAILED) {
        ps2_log("[kernel] could not map a host stack below 2 GiB");
        std::abort();
    }
    return st;
}

void* host_thread_trampoline(void* p)
{
    HostThreadStart start = *static_cast<HostThreadStart*>(p);
    g_host_threads[start.id] = pthread_self();
    delete static_cast<HostThreadStart*>(p);
    thread_body(start.id, start.gen);
    return nullptr;
}
#endif

#ifdef _WIN32
// Game code keeps pointers to its locals in 32-bit fields, so EE thread stacks must lie below
// 2 GiB. The executable doesn't use ASLR, so Windows places thread stacks bottom-up, at the
// lowest free range. Other users of low address space (a Vulkan driver reserves a lot) could
// leave none, so holes are kept reserved below 2 GiB, from boot on: one is released just
// before each EE thread starts, and its stack lands there (or lower). The holes are topped up
// from low space that exited threads give back.
constexpr size_t kStackHole = 1024 * 1024; // the executable's stack reservation
constexpr size_t kStackHoles = 64;
std::vector<void*> g_stack_holes;

void reserve_stack_holes()
{
    while (g_stack_holes.size() < kStackHoles) {
        void* p = VirtualAlloc(nullptr, kStackHole, 0x2000 /* MEM_RESERVE */, 0x01 /* PAGE_NOACCESS */);
        if (!p) {
            break;
        }
        if (reinterpret_cast<uintptr_t>(p) + kStackHole > 0x80000000u) {
            VirtualFree(p, 0, 0x8000 /* MEM_RELEASE */);
            break;
        }
        g_stack_holes.push_back(p);
    }
}
#endif

void start_host_thread(int id)
{
    ps2::HostAllocScope host_alloc;
    unsigned gen = g_threads[id].generation;
#ifdef _WIN32
    if (!g_stack_holes.empty()) {
        VirtualFree(g_stack_holes.back(), 0, 0x8000 /* MEM_RELEASE */);
        g_stack_holes.pop_back();
    }
    std::thread([id, gen] {
        check_stack_is_low("EE thread");
        thread_body(id, gen);
    }).detach();
    reserve_stack_holes();
#else
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    void* stack = take_stack();
    pthread_attr_setstack(&attr, stack, kHostStackSize);
    pthread_t handle;
    if (pthread_create(&handle, &attr, host_thread_trampoline, new HostThreadStart { id, gen }) != 0) {
        ps2_log("[ps2] pthread_create failed for EE thread %d", id);
        std::abort();
    }
    pthread_attr_destroy(&attr);
    g_live_stacks.push_back({ handle, stack });
#endif
}

// ---- interrupts ----

struct Handler {
    int id;
    int (*func)(int);
};

// Interrupt enable is per EE thread, as the EE saves it with each thread's context: an
// interrupt is deliverable when the running EE thread has not disabled interrupts. Handlers
// run under g_handler_mutex, which DIntr also takes, so a handler never overlaps the start
// of a disabled section. Handlers run on the thread that raises the interrupt.
std::recursive_mutex g_handler_mutex;
std::atomic<bool> g_intr_off[kMaxThreads];
thread_local bool t_intr_disabled = false; // DIntr from host context (no EE thread)
thread_local bool t_in_handler = false;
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

// Interrupts raised while interrupts are disabled (inside DIntr, or by a handler that
// restarts DMA) stay pending, as on the EE, and are delivered when the current handlers
// finish or at EIntr.
std::atomic<uint32_t> g_pending_intc { 0 };
std::atomic<uint32_t> g_pending_dmac { 0 };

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

// Runs pending interrupts; the caller holds g_handler_mutex with t_in_handler set.
void drain_pending()
{
    uint32_t held_intc = 0;
    uint32_t held_dmac = 0;
    for (;;) {
        uint32_t intc = g_pending_intc.exchange(0);
        uint32_t dmac = g_pending_dmac.exchange(0);
        if (!intc && !dmac) {
            break;
        }
        for (int i = 0; i < 16; i++) {
            if ((intc & (1u << i)) && !run_handlers(g_intc_handlers, g_intc_enabled, i)) {
                held_intc |= 1u << i;
            }
            if ((dmac & (1u << i)) && !run_handlers(g_dmac_handlers, g_dmac_enabled, i)) {
                held_dmac |= 1u << i;
            }
        }
    }
    g_pending_intc.fetch_or(held_intc);
    g_pending_dmac.fetch_or(held_dmac);
}

// Delivers anything pending once a cause is enabled (unless interrupts are disabled here;
// EIntr delivers then).
bool deliverable()
{
    if (t_in_handler) {
        return false; // nested: the running drain loop picks it up
    }
    int running = g_running;
    if (running > 0 && running < kMaxThreads && g_intr_off[running]) {
        return false;
    }
    if (t_self < 0 && t_intr_disabled) {
        return false;
    }
    return true;
}

void deliver_now()
{
    if (t_in_handler) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(g_handler_mutex);
    if (deliverable()) {
        t_in_handler = true;
        drain_pending();
        t_in_handler = false;
    }
}

void raise(std::atomic<uint32_t>& pending, int cause)
{
    pending.fetch_or(1u << cause);
    deliver_now();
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
}

void kernel_boot(int (*entry)())
{
    g_main_entry = entry;
#ifdef _WIN32
    {
        ps2::HostAllocScope host_alloc;
        reserve_stack_holes();
    }
#endif
    Lock lk(g_mutex);
    Thread& t = g_threads[1];
    t.state = State::Dormant;
    t.priority = t.init_priority = 1;
    t.entry = main_thread_entry;
    start_host_thread(1);
    make_ready(1);
    dispatch(lk);
}

void kernel_dump()
{
    static const char* kState[] = { "free", "dormant", "ready", "running", "waiting" };
    Lock lk(g_mutex);
    ps2_log("[kernel] EE threads (running: %d); %ld switches, wake latency avg %.1f us, max %.0f us", g_running, g_handoffs,
        g_handoffs ? g_handoff_total_us / g_handoffs : 0.0, g_handoff_max_us);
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

// Deterministic runs (clock.h): whether the EE is idle (every thread waits), and the timers due on
// the virtual clock woken (the host loop, after each field).
bool kernel_idle()
{
    Lock lk(g_mutex);
    return g_running < 0;
}

void kernel_wake_timers()
{
    Lock lk(g_mutex);
    wake_due_timers(); // ready, not running yet: the field's vblank comes first
}

void kernel_dispatch_idle()
{
    Lock lk(g_mutex);
    if (g_running < 0) {
        reschedule(lk, true);
    }
}

int kernel_current_thread()
{
    return t_self;
}

#ifndef _WIN32
bool kernel_host_thread(int id, unsigned long* out)
{
    if (id <= 0 || id >= kMaxThreads || !g_host_threads[id]) {
        return false;
    }
    *out = g_host_threads[id];
    return true;
}
#endif

int kernel_running_thread()
{
    return g_running; // racy read; for sampling only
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
        raise(g_pending_intc, cause);
    }
}

void raise_dmac(int channel)
{
    if (channel >= 0 && channel < 16) {
        raise(g_pending_dmac, channel);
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
    start_host_thread(tid);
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
    // Its host thread is parked in the kernel; the new generation makes it exit.
    t.generation++;
    t.state = State::Dormant;
    t.wait = Wait::None;
    t.cv.notify_all();
    return tid;
}

int GetThreadId(void)
{
    return t_self;
}

int ReferThreadStatus(int tid, struct ThreadParam* info)
{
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
    if (from_interrupt || t_in_handler) {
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
    return wakeup(tid, false);
}

void ps2::kernel_block_for(std::chrono::microseconds duration)
{
    if (t_self < 0) {
        std::this_thread::sleep_for(duration);
        return;
    }
    Lock lk(g_mutex);
    int id = t_self;
    unsigned gen = g_threads[id].generation;
    if (trace_kernel()) {
        ps2_log("[kernel] t%d blocks for %lld us", id, static_cast<long long>(duration.count()));
    }
    {
        ps2::HostAllocScope host_alloc;
        g_timed.push_back({ ps2::clock_now() + duration, id, gen });
        // When every EE thread waits, nothing dispatches: this wakes it then. (In a deterministic
        // run the host loop wakes due timers itself after each field: kernel_wake_timers.)
        if (!ps2::deterministic()) {
            std::thread([duration] {
                std::this_thread::sleep_for(duration);
                Lock tlk(g_mutex);
                if (g_running < 0) {
                    wake_due_timers();
                    reschedule(tlk, true);
                }
            }).detach();
        }
    }
    block_current(lk, Wait::Timer, 0);
}

extern "C" int iWakeupThread(int tid)
{
    return wakeup(tid, true);
}

int SuspendThread(int tid)
{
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
    return signal_sema(sema, false);
}

extern "C" int iSignalSema(int sema)
{
    return signal_sema(sema, true);
}

int WaitSema(int sema)
{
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
    Lock lk(g_mutex);
    if (!valid_sema(sema) || g_semas[sema].count <= 0) {
        return -1;
    }
    g_semas[sema].count--;
    return sema;
}

int DIntr(void)
{
    if (t_in_handler) {
        return 0; // handlers already run with interrupts disabled
    }
    std::lock_guard<std::recursive_mutex> lock(g_handler_mutex);
    bool was_off;
    if (t_self > 0) {
        was_off = g_intr_off[t_self].exchange(true);
    }
    else {
        was_off = t_intr_disabled;
        t_intr_disabled = true;
    }
    return was_off ? 0 : 1;
}

int EIntr(void)
{
    if (t_in_handler) {
        return 0;
    }
    bool was_off;
    if (t_self > 0) {
        was_off = g_intr_off[t_self].exchange(false);
    }
    else {
        was_off = t_intr_disabled;
        t_intr_disabled = false;
    }
    deliver_now(); // interrupts that arrived while disabled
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
