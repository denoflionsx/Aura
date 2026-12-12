// Game threads allocate DMA-visible blocks. Host threads use the host allocator.
#include "../ps2/game_hooks.h"
#include "pc_memory.h"
#include <cstdio>
#include <cstdlib>
#include <new>

#ifdef __linux__
// IMOQ_HEAP_TRACK leak hunting (port/ps2/heap_track.cpp).
extern "C" std::size_t imoq_heap_track_threshold();
extern "C" void imoq_heap_track_alloc(void* p, std::size_t size);
extern "C" void imoq_heap_track_free(void* p);
#endif

void* ccGameOperatorNew(std::size_t size);
void ccGameOperatorDelete(void* adrs);

void imoq_heap_note_host_free(void* p); // heap_debug.cpp: IMOQ_HEAP_CHECK logs who

namespace {

// Host threads queue frees in the blocks themselves. Only game threads touch the heap.
void* g_deferred; // the newest; its first pointer is the next

void defer_game_free(void* p)
{
    imoq_heap_note_host_free(p);
    void* head = __atomic_load_n(&g_deferred, __ATOMIC_ACQUIRE);
    do {
        *static_cast<void**>(p) = head;
    } while (!__atomic_compare_exchange_n(&g_deferred, &head, p, true, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
}

} // namespace

void game_heap_free_deferred()
{
    void* p = __atomic_exchange_n(&g_deferred, nullptr, __ATOMIC_ACQ_REL);
    while (p) {
        void* next = *static_cast<void**>(p);
        ccGameOperatorDelete(p);
        p = next;
    }
}

void* operator new(std::size_t size)
{
    if (imoq_ee_current_thread() >= 0 && !imoq_host_alloc_forced()) {
        return ccGameOperatorNew(size);
    }
    // Pre-main static initializers (e.g. `new WORLD_MAN`) expect PS2's zero-filled RAM.
    std::size_t n = size ? size : 1;
    void* p = imoq_ee_ram() ? std::malloc(n) : std::calloc(1, n);
    if (!p) {
        std::fprintf(stderr, "[host] out of memory allocating %zu bytes\n", size);
        std::abort();
    }
#ifdef __linux__
    if (imoq_heap_track_threshold() && size >= imoq_heap_track_threshold()) {
        imoq_heap_track_alloc(p, size);
    }
#endif
    return p;
}

void operator delete(void* p) noexcept
{
    if (!p) {
        return;
    }
    if (PC_In_EE_RAM(p, 1)) {
        if (imoq_ee_current_thread() < 0) {
            defer_game_free(p);
            return;
        }
        ccGameOperatorDelete(p);
    }
    else {
#ifdef __linux__
        if (imoq_heap_track_threshold()) {
            imoq_heap_track_free(p);
        }
#endif
        std::free(p);
    }
}

// Keep sized deletes and array allocations on the same heap under sanitizers.
void* operator new[](std::size_t size)
{
    return operator new(size);
}

void operator delete[](void* p) noexcept
{
    operator delete(p);
}

void operator delete(void* p, std::size_t) noexcept
{
    operator delete(p);
}

void operator delete[](void* p, std::size_t) noexcept
{
    operator delete(p);
}
