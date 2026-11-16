#include "ps2/memory.h"

#include "ps2/ps2_log.h"

#include <cstdlib>
#include <mutex>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>
#endif

namespace ps2 {

namespace {

constexpr size_t kArenaSize = 64u * 1024 * 1024; // EE RAM + stacks + scratchpad
constexpr size_t kScratchpadSize = 16 * 1024;
// The game uses the EE scratchpad by its absolute address (ccSys->spadAdrs = 0x70000000),
// so the port maps real memory there.
constexpr uintptr_t kScratchpadAddress = 0x70000000;
constexpr size_t kScratchpadMapping = 64 * 1024; // Windows allocation granularity

uint8_t* g_arena;
size_t g_arena_used;
uint8_t* g_scratchpad;
std::mutex g_mutex;

// The game masks DMA addresses to 28 bits (DmaAddr's & 0x0FFFFFFF), so guest memory must
// end below 256 MiB. Try a few fixed low addresses above the executable.
uint8_t* reserve_low(size_t size)
{
    // Prefer 160 MiB, then scan the rest of the low range in 16 MiB steps.
    const uintptr_t step = 0x01000000;
    uintptr_t candidates[16];
    int n = 0;
    candidates[n++] = 0x0A000000;
    for (uintptr_t a = 0x01000000; a + size <= kDmaLimit && n < 16; a += step) {
        if (a != 0x0A000000) {
            candidates[n++] = a;
        }
    }
    for (int i = 0; i < n; i++) {
        uintptr_t hint = candidates[i];
        if (hint + size > kDmaLimit) {
            continue;
        }
#ifdef _WIN32
        void* p = VirtualAlloc(reinterpret_cast<void*>(hint), size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (p) {
            return static_cast<uint8_t*>(p);
        }
#else
        void* p = mmap(reinterpret_cast<void*>(hint), size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (p != MAP_FAILED) {
            if (reinterpret_cast<uintptr_t>(p) == hint) {
                return static_cast<uint8_t*>(p);
            }
            munmap(p, size); // kernels without MAP_FIXED_NOREPLACE treat it as a hint
        }
#endif
    }
#ifdef _WIN32
    MEMORY_BASIC_INFORMATION mbi;
    VirtualQuery(reinterpret_cast<void*>(0x0A000000), &mbi, sizeof(mbi));
    ps2_log("[ps2] VirtualAlloc failed (error %lu); 0x0A000000 is in a region at %p, size 0x%zx, state 0x%lx",
        static_cast<unsigned long>(GetLastError()), mbi.BaseAddress, static_cast<size_t>(mbi.RegionSize), static_cast<unsigned long>(mbi.State));
#endif
    return nullptr;
}

uint8_t* map_scratchpad()
{
    void* want = reinterpret_cast<void*>(kScratchpadAddress);
#ifdef _WIN32
    void* p = VirtualAlloc(want, kScratchpadMapping, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    void* p = mmap(want, kScratchpadMapping, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == MAP_FAILED) {
        p = nullptr;
    }
#endif
    return p == want ? static_cast<uint8_t*>(p) : nullptr;
}

} // namespace

void memory_init()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_arena) {
        return;
    }
    g_arena = reserve_low(kArenaSize);
    if (!g_arena || !is_dma_addressable(g_arena + kArenaSize - 1)) {
        ps2_log("[ps2] could not reserve guest memory below 256 MiB (got %p)", static_cast<void*>(g_arena));
        std::abort();
    }
    g_arena_used = kEeRamSize;
    g_scratchpad = map_scratchpad();
    if (!g_scratchpad) {
        ps2_log("[ps2] could not map the scratchpad at 0x%X", static_cast<unsigned>(kScratchpadAddress));
        std::abort();
    }
}

// Reserve before anything else allocates: with large-address awareness off (Windows) the
// host heap, SDL and graphics drivers otherwise take the low range this needs.
__attribute__((constructor(102))) static void reserve_early()
{
    memory_init();
}

uint8_t* ee_ram()
{
    return g_arena;
}

void* guest_alloc(size_t size, size_t align)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    size_t start = (g_arena_used + align - 1) & ~(align - 1);
    if (start + size > kArenaSize) {
        ps2_log("[ps2] guest arena exhausted (%zu bytes requested)", size);
        std::abort();
    }
    g_arena_used = start + size;
    return g_arena + start;
}

static thread_local int t_host_alloc_depth;

HostAllocScope::HostAllocScope()
{
    t_host_alloc_depth++;
}

HostAllocScope::~HostAllocScope()
{
    t_host_alloc_depth--;
}

bool host_alloc_forced()
{
    return t_host_alloc_depth > 0;
}

void* dma_address_to_host(uint32_t addr)
{
    if (addr & 0x80000000u) {
        return g_scratchpad + (addr & (kScratchpadSize - 1));
    }
    // Drop the EE's segment bits (0x20000000 uncached, 0x30000000 accelerated).
    return reinterpret_cast<void*>(static_cast<uintptr_t>(addr & 0x0FFFFFFFu));
}

} // namespace ps2
