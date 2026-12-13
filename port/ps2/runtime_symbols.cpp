#include "include/pc_memory.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <cstddef>
#include <cstdint>
#include <mutex>

extern "C" {
void* _gp;
}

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
    if (n > ps2::ee_ram_size()) {
        return nullptr;
    }
    n = n ? (n + 15) & ~size_t{15} : 16;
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
