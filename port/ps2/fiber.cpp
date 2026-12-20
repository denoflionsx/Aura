#include "ps2/fiber.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <cstdint>
#include <cstdlib>
#include <vector>

#ifdef _WIN32
// Avoid conflicts between windows.h and the EE kernel headers.
extern "C" __declspec(dllimport) void* __stdcall ConvertThreadToFiberEx(void* param, unsigned long flags);
extern "C" __declspec(dllimport) void* __stdcall CreateFiberEx(size_t commit, size_t reserve, unsigned long flags, void(__stdcall* fn)(void*), void* param);
extern "C" __declspec(dllimport) void __stdcall SwitchToFiber(void* fiber);
extern "C" __declspec(dllimport) void __stdcall DeleteFiber(void* fiber);
#elif defined(__EMSCRIPTEN__)
#include <emscripten/fiber.h>
#else
#include <sys/mman.h>
#ifdef __ANDROID__
#include "ps2/fiber_switch.h"
#else
#include <ucontext.h>
#endif
#endif

namespace ps2 {

struct Fiber {
#ifdef _WIN32
    void* handle = nullptr;
#elif defined(__EMSCRIPTEN__)
    emscripten_fiber_t ctx;
#elif defined(__ANDROID__)
    void* sp = nullptr;
#else
    ucontext_t ctx;
#endif
#ifndef _WIN32
    void* stack = nullptr;
#endif
    void (*fn)(void*) = nullptr;
    void* arg = nullptr;
};

namespace {

Fiber* g_current;
constexpr size_t kStackSize = 1024 * 1024;

#ifndef _WIN32
std::vector<void*> g_free_stacks;
#ifdef __EMSCRIPTEN__
constexpr size_t kAsyncifySize = 512 * 1024;
void* g_main_asyncify;
#endif

void* take_stack()
{
    if (!g_free_stacks.empty()) {
        void* stack = g_free_stacks.back();
        g_free_stacks.pop_back();
        return stack;
    }
#ifdef __EMSCRIPTEN__
    // Asyncify needs a 16-byte aligned C stack and a separate unwind buffer.
    void* stack = std::aligned_alloc(16, kStackSize + kAsyncifySize);
    if (stack) {
        return stack;
    }
#else
    void* stack = mmap(nullptr, kStackSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (stack != MAP_FAILED) {
        return stack;
    }
#endif
    ps2_log("[kernel] could not allocate a game thread's stack");
    std::abort();
}
#endif

#ifdef _WIN32
void __stdcall trampoline(void*)
#elif defined(__EMSCRIPTEN__)
void trampoline(void*)
#else
void trampoline()
#endif
{
    g_current->fn(g_current->arg);
    ps2_log("[kernel] a fiber returned");
    std::abort();
}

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
#elif defined(__EMSCRIPTEN__)
    g_main_asyncify = std::malloc(kAsyncifySize);
    if (!g_main_asyncify) {
        std::abort();
    }
    emscripten_fiber_init_from_current_context(&f->ctx, g_main_asyncify, kAsyncifySize);
#endif
    g_current = f;
    return f;
}

Fiber* fiber_create(void (*fn)(void*), void* arg)
{
    HostAllocScope host;
    Fiber* f = new Fiber;
    f->fn = fn;
    f->arg = arg;
#ifdef _WIN32
    f->handle = CreateFiberEx(64 * 1024, kStackSize, 1 /* FIBER_FLAG_FLOAT_SWITCH */, trampoline, nullptr);
    if (!f->handle) {
        ps2_log("[kernel] could not make a fiber for a game thread");
        std::abort();
    }
#elif defined(__EMSCRIPTEN__)
    f->stack = take_stack();
    char* base = static_cast<char*>(f->stack);
    emscripten_fiber_init(&f->ctx, trampoline, nullptr, base, kStackSize, base + kStackSize, kAsyncifySize);
#elif defined(__ANDROID__)
    f->stack = take_stack();
    f->sp = imoq_fiber_first(f->stack, kStackSize, trampoline);
#else
    f->stack = take_stack();
    getcontext(&f->ctx);
    f->ctx.uc_stack.ss_sp = f->stack;
    f->ctx.uc_stack.ss_size = kStackSize;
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
#elif defined(__ANDROID__)
    imoq_fiber_switch(&from->sp, to->sp);
#else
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
#else
    g_free_stacks.push_back(f->stack);
#endif
    delete f;
}

} // namespace ps2
