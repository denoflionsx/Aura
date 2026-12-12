#include <cstdio>
#include "ps2/memory.h"

#include "ps2/ps2_log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#else
#include <sys/mman.h>
#endif

namespace ps2 {

namespace {

constexpr size_t kMiB = 1024 * 1024;
constexpr size_t kArenaExtra = 32 * kMiB; // past EE RAM: the scratchpad, thread stacks, guest_alloc
// The EE scratchpad: 16 KB of fast memory the game uses as a stack for temporaries
// (ccSpadAlloc). Retail sets its cursor to the PS2's address (0x70000000); the game asks for this
// buffer instead (PC_Scratchpad: docs/modernization.md, milestone 2). 16 KB-aligned, so an offset
// in it (DMA's scratchpad addresses: bit 31 and the offset) is its low 14 bits.
constexpr size_t kScratchpadSize = 16 * 1024;

uint8_t* g_arena;
size_t g_arena_size;
size_t g_ee_size;
size_t g_arena_used;
uint8_t* g_scratchpad;
std::mutex g_mutex;

// The game masks DMA addresses to 28 bits (DmaAddr's & 0x0FFFFFFF), so guest memory must
// end below 256 MiB. The first free range above the executable (on Windows its image takes up to
// about 100 MiB with debug information), in 1 MiB steps.
uint8_t* reserve_low(size_t size)
{
#ifdef __EMSCRIPTEN__
    // The web build: one linear memory from address 0, so the heap's first large block (this runs
    // before others: reserve_early) lies above the static data, well below 256 MiB.
    void* p = std::aligned_alloc(kScratchpadSize, size);
    if (p && reinterpret_cast<uintptr_t>(p) + size <= kDmaLimit) {
        std::memset(p, 0, size);
        return static_cast<uint8_t*>(p);
    }
    std::free(p);
    return nullptr;
#else
    const uintptr_t step = 0x00100000;
    for (uintptr_t hint = 0x01000000; hint + size <= kDmaLimit; hint += step) {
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
    return nullptr;
#endif
}

// The EE RAM asked for (IMOQ_EE_RAM_MB), in MiB.
size_t ee_ram_wanted()
{
    size_t mb = 128;
    if (const char* e = std::getenv("IMOQ_EE_RAM_MB")) { // EE RAM in MiB (default 128, 32 to 192): the game heap's room
        mb = static_cast<size_t>(std::strtoul(e, nullptr, 10));
    }
    return mb < 32 ? 32 : mb > 192 ? 192 : mb;
}

} // namespace

void memory_init()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_arena) {
        return;
    }
    // The size asked for, then less until the range below 256 MiB has room (the executable and,
    // on Windows, early DLLs and heaps take parts of it).
    size_t want = ee_ram_wanted();
    for (size_t mb = want; !g_arena && mb >= 32; mb -= 16) {
        g_ee_size = mb * kMiB;
        g_arena_size = g_ee_size + kArenaExtra;
        g_arena = reserve_low(g_arena_size);
    }
    if (!g_arena || !is_dma_addressable(g_arena + g_arena_size - 1)) {
        ps2_log("[ps2] could not reserve guest memory below 256 MiB (got %p)", static_cast<void*>(g_arena));
        std::abort();
    }
    if (g_ee_size != want * kMiB) {
        ps2_log("[ps2] EE RAM: %zu MiB at %p (%zu asked for: no room below 256 MiB)", g_ee_size / kMiB, static_cast<void*>(g_arena), want);
    }
    else {
        ps2_log("[ps2] EE RAM: %zu MiB at %p", g_ee_size / kMiB, static_cast<void*>(g_arena));
    }
    g_arena_used = (g_ee_size + kScratchpadSize - 1) & ~(kScratchpadSize - 1);
    g_scratchpad = g_arena + g_arena_used; // (just after EE RAM)
    g_arena_used += kScratchpadSize;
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

size_t ee_ram_size()
{
    return g_ee_size;
}

uint64_t process_memory()
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc {};
    pmc.cb = sizeof pmc;
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof pmc)) {
        return pmc.PrivateUsage;
    }
    return 0;
#else
    unsigned long pages = 0, resident = 0;
    if (std::FILE* f = std::fopen("/proc/self/statm", "r")) {
        if (std::fscanf(f, "%lu %lu", &pages, &resident) != 2) {
            resident = 0;
        }
        std::fclose(f);
    }
    return static_cast<uint64_t>(resident) * 4096;
#endif
}

uint8_t* scratchpad()
{
    return g_scratchpad;
}

void* guest_alloc(size_t size, size_t align)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    size_t start = (g_arena_used + align - 1) & ~(align - 1);
    if (start + size > g_arena_size) {
        ps2_log("[ps2] guest arena exhausted (%zu bytes requested)", size);
        std::abort();
    }
    g_arena_used = start + size;
    return g_arena + start;
}

} // namespace ps2

// For the port's game-side code (old C++, no <cstddef>): DMA-addressable memory that is
// never freed, from the same arena (e.g. recoloured CLUTs, port/game/appearance.cpp).
extern "C" void* imoq_guest_alloc(unsigned int size)
{
    return ps2::guest_alloc(size, 64);
}

// For the port's game-side code: reads up to size bytes of a file (next to the game); returns
// how many, or -1 if it can't be opened.
extern "C" int imoq_read_file(const char* name, void* data, unsigned int size)
{
    std::FILE* f = std::fopen(name, "rb");
    if (!f) {
        return -1;
    }
    int n = static_cast<int>(std::fread(data, 1, size, f));
    std::fclose(f);
    return n;
}

// For the port's game-side code: writes size bytes to a file (next to the game).
extern "C" void imoq_write_file(const char* name, const void* data, unsigned int size)
{
    if (std::FILE* f = std::fopen(name, "wb")) {
        std::fwrite(data, 1, size, f);
        std::fclose(f);
    }
}

namespace ps2 {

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

int host_alloc_exchange(int depth)
{
    int was = t_host_alloc_depth;
    t_host_alloc_depth = depth;
    return was;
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

// The game's scratchpad (system.cpp, mpeg.cpp: where retail used the PS2's address).
extern "C" void* PC_Scratchpad(void)
{
    ps2::memory_init();
    return ps2::scratchpad();
}
