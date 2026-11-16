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

namespace ps2 {
int kernel_current_thread();
unsigned char* ee_ram();
bool host_alloc_forced();
} // namespace ps2

#if __cplusplus >= 201103L
#define IMOQ_NEW_THROW
#define IMOQ_DELETE_NOTHROW noexcept
#else
#define IMOQ_NEW_THROW throw(std::bad_alloc)
#define IMOQ_DELETE_NOTHROW throw()
#endif

namespace {

const __SIZE_TYPE__ kEeRamSize = 32u * 1024 * 1024; // ps2::kEeRamSize

bool in_game_heap(void* p)
{
    unsigned char* base = ps2::ee_ram();
    unsigned char* q = static_cast<unsigned char*>(p);
    return base && q >= base && q < base + kEeRamSize;
}


} // namespace


void* operator new(std::size_t size) IMOQ_NEW_THROW
{
    if (ps2::kernel_current_thread() >= 0 && !ps2::host_alloc_forced()) {
        // As on the PS2: the game heap's own result, including its failure handling.
        return ccGameOperatorNew(size);
    }
    void* p = std::malloc(size ? size : 1);
    if (!p) {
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
