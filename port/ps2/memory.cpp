#include "ps2/memory.h"
#include "include/pc_exec_assets.h"
#include "include/pc_memory.h"

#include "ps2/ps2_log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#else
#ifdef IMOQ_ANDROID_APP
#include <android/log.h>
#endif
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace ps2 {

namespace {

constexpr size_t kMiB = 1024 * 1024;
constexpr size_t kArenaExtra = 32 * kMiB;

uint8_t* g_arena;
size_t g_arena_size;
size_t g_ee_size;
size_t g_arena_used;
uint8_t* g_scratchpad;
std::mutex g_mutex;

// The lowest free block: a DMA tag's address has to reach it.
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
    uintptr_t first = 0x01000000;
    if (const char* at = std::getenv("IMOQ_TEST_EE_RAM_AT")) { // IMOQ_TEST_EE_RAM_AT=40000000: the memory's lowest address (hex), as where Android leaves room only higher up
        first = std::strtoul(at, nullptr, 16);
    }
    for (uintptr_t hint = first; hint + size <= kDmaLimit; hint += step) {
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

#ifdef IMOQ_ANDROID_APP
// What has the low addresses, for logcat: this is before the game's own log is open.
void log_low_memory()
{
    __android_log_print(ANDROID_LOG_FATAL, "Aura", "no room for the game's memory below 2 GiB; in use there:");
    if (std::FILE* f = std::fopen("/proc/self/maps", "r")) {
        char line[512];
        while (std::fgets(line, sizeof line, f) && std::strtoull(line, nullptr, 16) < kDmaLimit) {
            __android_log_print(ANDROID_LOG_FATAL, "Aura", "%s", line);
        }
        std::fclose(f);
    }
}
#endif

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
    size_t want = ee_ram_wanted();
    for (size_t mb = want; ; mb = mb > 48 ? mb - 16 : 32) {
        g_ee_size = mb * kMiB;
        g_arena_size = g_ee_size + kArenaExtra;
        g_arena = reserve_low(g_arena_size);
        if (g_arena || mb == 32) {
            break;
        }
    }
    if (!g_arena || !is_dma_addressable(g_arena + g_arena_size - 1)) {
        ps2_log("[ps2] could not reserve guest memory below 2 GiB (got %p)", static_cast<void*>(g_arena));
#ifdef IMOQ_ANDROID_APP
        log_low_memory();
#endif
        std::abort();
    }
    if (g_ee_size != want * kMiB) {
        ps2_log("[ps2] EE RAM: %zu MiB at %p (%zu asked for: no room below 2 GiB)", g_ee_size / kMiB, static_cast<void*>(g_arena), want);
    }
    else {
        ps2_log("[ps2] EE RAM: %zu MiB at %p", g_ee_size / kMiB, static_cast<void*>(g_arena));
    }
    g_arena_used = (g_ee_size + kScratchpadSize - 1) & ~(kScratchpadSize - 1);
    g_scratchpad = g_arena + g_arena_used; // (just after EE RAM)
    g_arena_used += kScratchpadSize;
}

// Reserve the DMA arena before graphics drivers allocate memory.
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
    long page_size = sysconf(_SC_PAGESIZE);
    return page_size > 0 ? static_cast<uint64_t>(resident) * page_size : 0;
#endif
}

uint8_t* scratchpad()
{
    return g_scratchpad;
}

void* guest_alloc(size_t size, size_t align)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!align || (align & (align - 1)) || align > kScratchpadSize) {
        ps2_log("[ps2] invalid guest alignment %zu", align);
        std::abort();
    }
    size_t start = (g_arena_used + align - 1) & ~(align - 1);
    if (start > g_arena_size || size > g_arena_size - start) {
        ps2_log("[ps2] guest arena exhausted (%zu bytes requested)", size);
        std::abort();
    }
    g_arena_used = start + size;
    return g_arena + start;
}

} // namespace ps2

ExecutableAssets& PC_Executable_Assets()
{
    static auto* assets = [] {
        auto* data = new (ps2::guest_alloc(sizeof(ExecutableAssets))) ExecutableAssets {};
        std::memset(data->DefaultColors, 0x80, sizeof(data->DefaultColors));
        return data;
    }();
    return *assets;
}

extern "C" void* imoq_guest_alloc(size_t size)
{
    return ps2::guest_alloc(size, 64);
}

extern "C" bool imoq_read_file(const char* name, void* data, size_t size)
{
    std::FILE* file = std::fopen(name, "rb");
    if (!file) {
        return false;
    }
    const auto bytes = std::fread(data, 1, size, file);
    std::fclose(file);
    return bytes == size;
}

extern "C" void imoq_write_file(const char* name, const void* data, size_t size)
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
    if (reinterpret_cast<uintptr_t>(g_arena) + g_arena_size <= kSegmentBits) {
        addr &= kSegmentBits - 1; // the EE's segment bits (0x20000000 uncached, 0x30000000 accelerated)
    }
    return reinterpret_cast<void*>(static_cast<uintptr_t>(addr));
}

} // namespace ps2

extern "C" unsigned char* imoq_ee_ram()
{
    return ps2::ee_ram();
}

extern "C" size_t imoq_ee_ram_size()
{
    return ps2::ee_ram_size();
}

extern "C" unsigned char* PC_Scratchpad()
{
    ps2::memory_init();
    return ps2::scratchpad();
}
