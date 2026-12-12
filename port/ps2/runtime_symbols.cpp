// Symbols the PS2 linker script and Metrowerks runtime provided to the game.
//
// `_stack_size` and `_end` (named ps2_end here: the host linker owns _end) are absolute symbols, as in the PS2 link: only their
// addresses matter. ccHeap::InitFirst() checks _stack_size == 0x8000 and sizes
// the game heap as 0x1ffe000 - _end - _stack_size ("the rest of 32 MiB"; on PC, of EE RAM's size); the
// heap itself is a malloc() that port/include/stdlib.h routes to ps2_malloc.
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>

#ifndef __EMSCRIPTEN__ // (the web build: wasm has no absolute symbols; sysmem.cpp's constants instead)
__asm__(".globl ps2_end\n.set ps2_end, 0x100000\n"
        ".globl _stack_size\n.set _stack_size, 0x8000\n"
#ifdef _MSC_VER
        ".globl \"?ps2_end@@3PAPEAXA\"\n.set \"?ps2_end@@3PAPEAXA\", 0x100000\n"
        ".globl \"?_stack_size@@3PAPEAXA\"\n.set \"?_stack_size@@3PAPEAXA\", 0x8000\n"
#endif
);

// VU micro-memory addresses of microprogram entry points, which the game passes as
// `address >> 3` (the PS2 link defines them in its linker command file).
// Each name is its address (D_2078 = 0x2078); the list matches the PS2 link's xMAP.
__asm__(".globl D_0\n.set D_0, 0x0\n"
        ".globl D_F8\n.set D_F8, 0xF8\n"
        ".globl D_110\n.set D_110, 0x110\n"
        ".globl D_130\n.set D_130, 0x130\n"
        ".globl D_170\n.set D_170, 0x170\n"
        ".globl D_318\n.set D_318, 0x318\n"
        ".globl D_7F0\n.set D_7F0, 0x7F0\n"
        ".globl D_A08\n.set D_A08, 0xA08\n"
        ".globl D_A40\n.set D_A40, 0xA40\n"
        ".globl D_AA0\n.set D_AA0, 0xAA0\n"
        ".globl D_C08\n.set D_C08, 0xC08\n"
        ".globl D_2078\n.set D_2078, 0x2078\n"
        ".globl D_20C8\n.set D_20C8, 0x20C8\n"
        ".globl D_2198\n.set D_2198, 0x2198\n"
        ".globl D_26F0\n.set D_26F0, 0x26F0\n"
        ".globl D_27D0\n.set D_27D0, 0x27D0\n"
        ".globl D_2CA8\n.set D_2CA8, 0x2CA8\n"
        ".globl D_2E90\n.set D_2E90, 0x2E90\n"
        ".globl D_2F78\n.set D_2F78, 0x2F78\n"
        ".globl D_3208\n.set D_3208, 0x3208\n");
#endif

// ---- Metrowerks C++ runtime (mwUtils_PS2.h) ----

extern "C" {

struct ExceptionTableIndex;

// The host C++ runtime runs static constructors before main(), so the PS2
// tables are empty and mwInit()'s call into __initialize_cpp_rts does nothing.
void (*__static_init[1])(void) = { nullptr };
void (*__static_init_end[1])(void) = { nullptr };
ExceptionTableIndex* __exception_table_start__[1];
ExceptionTableIndex* __exception_table_end__[1];

void __initialize_cpp_rts(void (**)(void), void (**)(void), ExceptionTableIndex*, ExceptionTableIndex*)
{
}

// Only its address is used (ThreadParam.gpReg).
void* _gp;

} // extern "C"

// ---- overlays ----

// Overlay code is linked into the executable, but mwLoadOverlay() still reads
// each PRG to _overlay_group_addresses[n] (the linker script's table on the PS2). These buffers absorb those reads. They live in
// the executable's .bss, which is DMA-addressable (non-PIE on Linux, below
// 2 GiB on Windows). TODO: zero each overlay's own .bss when it is "loaded",
// as the PS2 load did; see docs/porting-plan.md.
namespace {
constexpr size_t kOverlayAreaSize = 4u * 1024 * 1024;
alignas(64) uint8_t g_overlay_area[2][kOverlayAreaSize];
} // namespace

void* _overlay_group_addresses[3] = { nullptr, g_overlay_area[0], g_overlay_area[1] };

// ---- guest heap (the game's malloc/free) ----

// First-fit allocator over EE RAM with boundary coalescing on free. The game
// makes one large allocation for its own heap, so this only needs to be correct.
namespace {

struct Block {
    size_t size; // payload bytes; low bit = in use
    Block* next;
    Block* prev;
    size_t pad; // keeps payloads 16-byte aligned for u_long128 data
};
static_assert(sizeof(Block) % 16 == 0, "payload alignment");

std::mutex g_heap_mutex;
Block* g_heap;

void heap_init()
{
    g_heap = reinterpret_cast<Block*>(ps2::ee_ram());
    g_heap->size = ps2::ee_ram_size() - sizeof(Block);
    g_heap->next = nullptr;
    g_heap->prev = nullptr;
}

} // namespace

extern "C" void* ps2_malloc(size_t n)
{
    std::lock_guard<std::mutex> lock(g_heap_mutex);
    if (!g_heap) {
        heap_init();
    }
    n = (n + 15) & ~static_cast<size_t>(15);
    for (Block* b = g_heap; b; b = b->next) {
        if ((b->size & 1) || b->size < n) {
            continue;
        }
        if (b->size >= n + sizeof(Block) + 16) {
            Block* rest = reinterpret_cast<Block*>(reinterpret_cast<uint8_t*>(b + 1) + n);
            rest->size = b->size - n - sizeof(Block);
            rest->next = b->next;
            rest->prev = b;
            if (b->next) {
                b->next->prev = rest;
            }
            b->next = rest;
            b->size = n;
        }
        b->size |= 1;
        return b + 1;
    }
    ps2_log("[ps2] ps2_malloc(%zu) failed: EE RAM exhausted", n);
    return nullptr;
}

extern "C" void ps2_free(void* p)
{
    if (!p) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_heap_mutex);
    Block* b = static_cast<Block*>(p) - 1;
    b->size &= ~static_cast<size_t>(1);
    if (b->next && !(b->next->size & 1)) {
        Block* n = b->next;
        b->size += sizeof(Block) + n->size;
        b->next = n->next;
        if (n->next) {
            n->next->prev = b;
        }
    }
    if (b->prev && !(b->prev->size & 1)) {
        Block* q = b->prev;
        q->size += sizeof(Block) + b->size;
        q->next = b->next;
        if (b->next) {
            b->next->prev = q;
        }
    }
}
