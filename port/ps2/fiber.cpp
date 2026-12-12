// Fibers (fiber.h).
#include "ps2/fiber.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <cstdint>
#include <cstdlib>
#include <vector>

#ifdef _WIN32
// windows.h clashes with the EE kernel's names (eekernel.h, through memory.h's users): declare
// only these.
extern "C" __declspec(dllimport) void* __stdcall ConvertThreadToFiberEx(void* param, unsigned long flags);
extern "C" __declspec(dllimport) void* __stdcall CreateFiberEx(size_t commit, size_t reserve, unsigned long flags, void(__stdcall* fn)(void*), void* param);
extern "C" __declspec(dllimport) void __stdcall SwitchToFiber(void* fiber);
extern "C" __declspec(dllimport) void __stdcall DeleteFiber(void* fiber);
extern "C" __declspec(dllimport) void* __stdcall VirtualAlloc(void* addr, size_t size, unsigned long type, unsigned long protect);
extern "C" __declspec(dllimport) int __stdcall VirtualFree(void* addr, size_t size, unsigned long type);
#elif defined(__EMSCRIPTEN__)
// The web build: Emscripten's fibers (Asyncify unwinds a fiber's wasm stack into its own buffer
// and rewinds the next one). wasm32 pointers are 32-bit, so every stack is below 4 GiB anyway.
#include <emscripten/fiber.h>
#else
#include <sys/mman.h>
#include <ucontext.h>
#endif

namespace ps2 {

struct Fiber {
#ifdef _WIN32
    void* handle = nullptr;
#elif defined(__EMSCRIPTEN__)
    emscripten_fiber_t ctx;
    void* stack = nullptr; // the C stack (locals whose address is taken), then the Asyncify buffer
    size_t stack_size = 0;
#else
    ucontext_t ctx;
    void* stack = nullptr;
    size_t stack_size = 0;
#endif
    void (*fn)(void*) = nullptr;
    void* arg = nullptr;
};

namespace {

Fiber* g_current;

#ifdef _WIN32
// The executable doesn't use ASLR, so Windows places a new stack bottom-up, at the lowest free
// range. Other users of low address space (a Vulkan driver reserves a lot) could leave none, so
// holes are kept reserved below 2 GiB from boot on: one is released just before each fiber is
// made, and its stack lands there (or lower). The holes are topped up from low space that deleted
// fibers give back.
constexpr size_t kStackHole = 1024 * 1024;
constexpr size_t kStackHoles = 64;
std::vector<void*> g_stack_holes;

void reserve_stack_holes()
{
    HostAllocScope host;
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

void __stdcall trampoline(void* p)
{
    Fiber* f = static_cast<Fiber*>(p);
    volatile char probe = 0;
    if (reinterpret_cast<uintptr_t>(&probe) >= 0x80000000u) {
        ps2_log("[kernel] a game thread's stack at %p is above 2 GiB; game pointers into it would be truncated", const_cast<const char*>(&probe));
        std::abort();
    }
    f->fn(f->arg);
    ps2_log("[kernel] a fiber returned");
    std::abort();
}
#elif defined(__EMSCRIPTEN__)
constexpr size_t kStackSize = 1024 * 1024; // the C stack of each fiber
constexpr size_t kAsyncifySize = 512 * 1024; // its unwound wasm frames while switched out
std::vector<void*> g_free_stacks;
void* g_main_asyncify; // the scheduler's own Asyncify buffer

void* take_stack()
{
    if (!g_free_stacks.empty()) {
        void* st = g_free_stacks.back();
        g_free_stacks.pop_back();
        return st;
    }
    // 16-byte aligned: the compiler takes the stack's alignment for granted (it addresses a frame's
    // members with an or where an add would do), and malloc only promises 8 on wasm32, which put
    // a stack frame's writes over its neighbours (a texture's descriptor zeroed as it was decoded)
    void* st = std::aligned_alloc(16, kStackSize + kAsyncifySize);
    if (!st) {
        ps2_log("[kernel] could not allocate a game thread's stack");
        std::abort();
    }
    return st;
}

void trampoline(void* p)
{
    Fiber* f = static_cast<Fiber*>(p);
    f->fn(f->arg);
    ps2_log("[kernel] a fiber returned");
    std::abort();
}
#else
// Stacks below 2 GiB (MAP_32BIT, or by address where there's none), reused once their fiber is deleted.
std::vector<void*> g_free_stacks;
constexpr size_t kStackSize = 1024 * 1024; // game stack sizes (often 2-4 KiB) are far too small for host code

void* take_stack()
{
    if (!g_free_stacks.empty()) {
        void* st = g_free_stacks.back();
        g_free_stacks.pop_back();
        return st;
    }
#if defined(MAP_32BIT)
    void* st = mmap(nullptr, kStackSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT | MAP_NORESERVE, -1, 0);
#else
    // (no MAP_32BIT: a free place below 2 GiB asked for by address, from 1 GiB up past the
    // guest arena; kernels without MAP_FIXED_NOREPLACE take it as a hint, checked)
    void* st = MAP_FAILED;
    static uintptr_t next = 0x40000000;
    for (; next + kStackSize <= 0x80000000u && st == MAP_FAILED; next += kStackSize) {
        void* p = mmap(reinterpret_cast<void*>(next), kStackSize, PROT_READ | PROT_WRITE,
            MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
        if (p == MAP_FAILED) {
            continue;
        }
        if (reinterpret_cast<uintptr_t>(p) != next) {
            munmap(p, kStackSize);
            continue;
        }
        st = p;
    }
#endif
    if (st == MAP_FAILED) {
        ps2_log("[kernel] could not map a game thread's stack below 2 GiB");
        std::abort();
    }
    return st;
}

Fiber* g_starting; // makecontext passes ints only: the fiber being started

void trampoline()
{
    Fiber* f = g_starting;
    f->fn(f->arg);
    ps2_log("[kernel] a fiber returned");
    std::abort();
}
#endif

} // namespace

Fiber* fiber_init_thread()
{
    HostAllocScope host;
    Fiber* f = new Fiber;
#ifdef _WIN32
    f->handle = ConvertThreadToFiberEx(nullptr, 1 /* FIBER_FLAG_FLOAT_SWITCH */);
    if (!f->handle) {
        ps2_log("[kernel] could not make the game's host thread a fiber");
        std::abort();
    }
    reserve_stack_holes();
#elif defined(__EMSCRIPTEN__)
    g_main_asyncify = std::malloc(kAsyncifySize);
    emscripten_fiber_init_from_current_context(&f->ctx, g_main_asyncify, kAsyncifySize);
#endif
    g_current = f;
    return f;
}

Fiber* fiber_create(size_t stack_size, void (*fn)(void*), void* arg)
{
    HostAllocScope host;
    Fiber* f = new Fiber;
    f->fn = fn;
    f->arg = arg;
#ifdef _WIN32
    (void)stack_size;
    if (!g_stack_holes.empty()) {
        VirtualFree(g_stack_holes.back(), 0, 0x8000 /* MEM_RELEASE */);
        g_stack_holes.pop_back();
    }
    f->handle = CreateFiberEx(64 * 1024, kStackHole, 1 /* FIBER_FLAG_FLOAT_SWITCH */, trampoline, f);
    if (!f->handle) {
        ps2_log("[kernel] could not make a fiber for a game thread");
        std::abort();
    }
    reserve_stack_holes();
#elif defined(__EMSCRIPTEN__)
    (void)stack_size;
    f->stack = take_stack();
    f->stack_size = kStackSize;
    char* base = static_cast<char*>(f->stack);
    emscripten_fiber_init(&f->ctx, trampoline, f, base, kStackSize, base + kStackSize, kAsyncifySize);
#else
    (void)stack_size;
    f->stack = take_stack();
    f->stack_size = kStackSize;
    getcontext(&f->ctx);
    f->ctx.uc_stack.ss_sp = f->stack;
    f->ctx.uc_stack.ss_size = f->stack_size;
    f->ctx.uc_link = nullptr;
    makecontext(&f->ctx, trampoline, 0);
#endif
    return f;
}

void fiber_switch(Fiber* to)
{
    Fiber* from = g_current;
    if (to == from) {
        return;
    }
    g_current = to;
#ifdef _WIN32
    (void)from;
    SwitchToFiber(to->handle);
#elif defined(__EMSCRIPTEN__)
    emscripten_fiber_swap(&from->ctx, &to->ctx);
#else
    g_starting = to;
    swapcontext(&from->ctx, &to->ctx);
#endif
}

void fiber_delete(Fiber* f)
{
    if (!f || f == g_current) {
        return;
    }
    HostAllocScope host;
#ifdef _WIN32
    DeleteFiber(f->handle);
    reserve_stack_holes();
#else
    g_free_stacks.push_back(f->stack);
#endif
    delete f;
}

} // namespace ps2
