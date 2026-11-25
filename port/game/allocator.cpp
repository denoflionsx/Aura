// Global operator new/delete for the PC build.
//
// On the PS2 the game's sysmem.cpp replaces the global allocator with its own heap
// (ccHeap, carved out of EE RAM). On PC the same program also contains SDL, the C++
// runtime and the host loop, which allocate on other threads and before the game heap
// exists, so sysmem.cpp's versions are renamed under PC_PORT and this file routes:
//   - code running on an EE thread (the game) allocates from the game heap, keeping the
//     PS2's behaviour and keeping game objects DMA-addressable;
//   - everything else (host threads, static initialisers, interrupt context, and port
//     code inside a ps2::HostAllocScope) uses the host heap.
// delete goes by address: anything inside EE RAM belongs to the game heap.
//
// It replaces the whole program's allocator. Were the game a library of its own, it would keep
// this for its own code and the program would need a host-only one; what it asks of the runtime
// is already C (port/ps2/game_hooks.h).

#include <cstdio>
#include <cstdlib>
#include <new>

#ifdef __linux__
// IMOQ_HEAP_TRACK leak hunting (port/ps2/heap_track.cpp).
extern "C" __SIZE_TYPE__ imoq_heap_track_threshold();
extern "C" void imoq_heap_track_alloc(void* p, __SIZE_TYPE__ size);
extern "C" void imoq_heap_track_free(void* p);
#endif

void* ccGameOperatorNew(__SIZE_TYPE__ size);
void ccGameOperatorDelete(void* adrs);

extern "C" int imoq_ee_current_thread(void); // port/ps2/game_hooks.h
extern "C" unsigned char* imoq_ee_ram(void);
extern "C" unsigned int imoq_ee_ram_size(void);
extern "C" int imoq_host_alloc_forced(void);
void imoq_heap_note_host_free(void* p); // heap_debug.cpp: IMOQ_HEAP_CHECK logs who

#if __cplusplus >= 201103L
#define IMOQ_NEW_THROW
#define IMOQ_DELETE_NOTHROW noexcept
#else
#define IMOQ_NEW_THROW throw(std::bad_alloc)
#define IMOQ_DELETE_NOTHROW throw()
#endif

namespace {

bool in_game_heap(void* p)
{
    unsigned char* base = imoq_ee_ram();
    unsigned char* q = static_cast<unsigned char*>(p);
    return base && q >= base && q < base + imoq_ee_ram_size();
}


// Game-heap blocks a host thread freed (something an EE thread allocated, handed over): the game
// heap is only ever touched by EE threads, which run one at a time and keep its DIntr sections, so
// a host thread's free there would race theirs (it corrupted the heap once: the DMA thread's job
// queue). They wait in this list, linked through their own first bytes, until an EE thread frees
// them (game_heap_free_deferred, each buffer swap).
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

// Game thread, each buffer swap (debug_drain.cpp's poll): the game-heap blocks host threads freed.
void game_heap_free_deferred()
{
    void* p = __atomic_exchange_n(&g_deferred, (void*)0, __ATOMIC_ACQ_REL);
    while (p) {
        void* next = *static_cast<void**>(p);
        ccGameOperatorDelete(p);
        p = next;
    }
}

void* operator new(std::size_t size) IMOQ_NEW_THROW
{
    if (imoq_ee_current_thread() >= 0 && !imoq_host_alloc_forced()) {
        // As on the PS2: the game heap's own result, including its failure handling.
        return ccGameOperatorNew(size);
    }
    // Pre-main static initializers (e.g. `new WORLD_MAN`) expect PS2's zero-filled RAM.
    std::size_t n = size ? size : 1;
    void* p = imoq_ee_ram() ? std::malloc(n) : std::calloc(1, n);
    if (!p) {
        // (built with the game's flags, without exceptions: the readers of files from mods cap the
        // sizes those files declare instead, zip.cpp, png_read, gltf.cpp read_accessor)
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

void operator delete(void* p) IMOQ_DELETE_NOTHROW
{
    if (!p) {
        return;
    }
    if (in_game_heap(p)) {
        if (imoq_ee_current_thread() < 0) {
            defer_game_free(p); // a host thread: the game heap is the EE threads' (game_heap_free_deferred)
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

// The rest of the family, so every allocation and free comes here: the C++ runtime's own versions
// of these forward to the two above, but a sanitizer's runtime (IMOQ_SANITIZE) defines all of them
// itself, and its sized delete would free what came from the game heap or this malloc.
void* operator new[](std::size_t size) IMOQ_NEW_THROW
{
    return operator new(size);
}

void operator delete[](void* p) IMOQ_DELETE_NOTHROW
{
    operator delete(p);
}

void operator delete(void* p, std::size_t) IMOQ_DELETE_NOTHROW
{
    operator delete(p);
}

void operator delete[](void* p, std::size_t) IMOQ_DELETE_NOTHROW
{
    operator delete(p);
}
