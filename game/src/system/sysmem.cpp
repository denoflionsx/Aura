#include "system/sysmem.h"
#include "cchalt.h"
#include "ccinterrupt.h"
#include "pc_memory.h"

#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#endif

int PC_HeapChecking();
void PC_HeapBadFree(void* address);
void PC_HeapFill(void* address, usize size);

ccHeap* ccHeap::heapTop;
ccHeap* ccHeap::heapEnd;
ccHeap* ccHeap::firstTop;
usize ccHeap::useMax;
usize ccHeap::useSize;
void (*ccAllocObserver)(void* address, usize size, void* caller);
void (*ccFreeObserver)(void* address);

namespace {

constexpr usize kHeapAlignment = alignof(ccHeap);
constexpr usize kHeapOverhead = sizeof(ccHeap) + kHeapAlignment - 1;
constexpr usize kLargeBucket = 4096 / kHeapAlignment;
ccHeapFree sFreeLists[kLargeBucket + 1];

enum class Allocation {
    Bottom,
    Top,
    TryTop
};

usize Block_Size(usize size, usize alignment = 0)
{
    return ((size ? size : 1) + alignment + kHeapOverhead) & ~(kHeapAlignment - 1);
}

// Only gaps below the first top-down allocation belong to the free lists.
ccHeapFree* Free_Gap(ccHeap* block)
{
    return block < ccHeap::firstTop && block->Gap() >= sizeof(ccHeapFree) ? reinterpret_cast<ccHeapFree*>(block->End()) : nullptr;
}

} // namespace

void ccHeap::InitFirst()
{
    // Reserve the original program, stack and guard pages.
    constexpr usize reserved = 0x100000 + 0x8000 + 0x4000 + 0x10;
    usize capacity = imoq_ee_ram_size();
    if (capacity <= reserved + 2 * sizeof(ccHeap)) {
        ccHalt();
    }
    usize size = (capacity - reserved) & ~(kHeapAlignment - 1);
    auto* start = static_cast<char*>(ps2_malloc(size));
    if (!start) {
        ccHalt();
    }
    heapTop = reinterpret_cast<ccHeap*>(start);
    heapEnd = reinterpret_cast<ccHeap*>(start + size) - 1;
    firstTop = heapEnd;
    *heapTop = { nullptr, heapEnd, sizeof(ccHeap) };
    *heapEnd = { heapTop, nullptr, sizeof(ccHeap) };
    useMax = useSize = 0;
#if __has_feature(address_sanitizer)
    __asan_poison_memory_region(heapTop->End(), heapTop->Gap());
#endif

    for (auto& head : sFreeLists) {
        head.before = head.next = &head;
    }
    ccHeapFree::Add_Gap(heapTop);
}

void ccHeapFree::Add_Gap(ccHeap* block)
{
    auto* gap = Free_Gap(block);
    if (!gap) {
        return;
    }
    usize size = block->Gap();
    usize bucket = size / kHeapAlignment;
    auto* head = &sFreeLists[bucket < kLargeBucket ? bucket : kLargeBucket];
    auto* next = head->next;
    while (next != head && next < gap) {
        next = next->next;
    }
#if __has_feature(address_sanitizer)
    __asan_unpoison_memory_region(gap, sizeof(*gap));
#endif
    *gap = { next, next->before, block, size };
    next->before->next = gap;
    next->before = gap;
}

void ccHeapFree::Remove_Gap(ccHeap* block)
{
    auto* gap = Free_Gap(block);
    if (!gap) {
        return;
    }
    gap->next->before = gap->before;
    gap->before->next = gap->next;
#if __has_feature(address_sanitizer)
    __asan_poison_memory_region(gap, sizeof(*gap));
#endif
}

ccHeap* ccHeapFree::Find(usize size)
{
    for (usize index = size / kHeapAlignment; index < kLargeBucket; ++index) {
        auto& head = sFreeLists[index];
        if (head.next != &head) {
            return head.next->heap;
        }
    }
    auto& head = sFreeLists[kLargeBucket];
    for (auto* gap = head.next; gap != &head; gap = gap->next) {
        if (gap->size >= size) {
            return gap->heap;
        }
    }
    return nullptr;
}

static ccHeap* Find_Top_Gap(usize size)
{
    for (auto* next = ccHeap::heapEnd; ; next = next->before) {
        if (next->before->Gap() >= size) {
            return next->before;
        }
        if (next == ccHeap::firstTop) {
            return nullptr;
        }
    }
}

static void* Allocate(usize size, usize alignment, Allocation mode, void* caller)
{
    if ((alignment & (alignment - 1)) || size > SIZE_MAX - alignment - kHeapOverhead) {
        if (mode == Allocation::TryTop) {
            return nullptr;
        }
        ccHalt();
    }
    usize total = Block_Size(size, alignment);
    int enabled = DIntr();
    bool top = mode != Allocation::Bottom;
    ccHeap* before = top ? Find_Top_Gap(total) : ccHeapFree::Find(total);
    if (!before) {
        RestoreInterrupts(enabled);
        if (mode == Allocation::TryTop) {
            return nullptr;
        }
        ccHalt();
    }

    ccHeapFree::Remove_Gap(before);
    ccHeap* next = before->next;
    char* start = top ? reinterpret_cast<char*>(next) - total : before->End();
    if (alignment) {
        usize padding = -reinterpret_cast<upointer>(start + sizeof(ccHeap)) & (alignment - 1);
        start += padding;
        total -= padding;
    }

    auto* block = reinterpret_cast<ccHeap*>(start);
#if __has_feature(address_sanitizer)
    __asan_unpoison_memory_region(block, total);
#endif
    *block = { before, next, total };
    before->next = next->before = block;
    if (top && block < ccHeap::firstTop) {
        ccHeap::firstTop = block;
    }
    ccHeapFree::Add_Gap(before);
    ccHeapFree::Add_Gap(block);

    ccHeap::useSize += total;
    if (ccHeap::useMax < ccHeap::useSize) {
        ccHeap::useMax = ccHeap::useSize;
    }
    void* address = block + 1;
    PC_HeapFill(address, total - sizeof(ccHeap));
#if __has_feature(address_sanitizer)
    __asan_poison_memory_region(static_cast<char*>(address) + size, total - sizeof(ccHeap) - size);
#endif
    RestoreInterrupts(enabled);
    if (ccAllocObserver) {
        ccAllocObserver(address, size, caller);
    }
    return address;
}

static bool Valid_Block(const ccHeap* block)
{
    if (block <= ccHeap::heapTop || block >= ccHeap::heapEnd || reinterpret_cast<upointer>(block) % kHeapAlignment) {
        return false;
    }
    const auto* before = block->before;
    const auto* next = block->next;
    return before >= ccHeap::heapTop && before < block && next > block && next <= ccHeap::heapEnd
        && !(reinterpret_cast<upointer>(before) % kHeapAlignment) && !(reinterpret_cast<upointer>(next) % kHeapAlignment)
        && before->next == block && next->before == block;
}

void ccFree(void* address)
{
    if (!address) {
        return;
    }
    int enabled = DIntr();
    auto* block = static_cast<ccHeap*>(address) - 1;
    if (PC_HeapChecking() && !Valid_Block(block)) {
        PC_HeapBadFree(address);
        RestoreInterrupts(enabled);
        return;
    }
    if (ccFreeObserver) {
        ccFreeObserver(address);
    }
    auto* before = block->before;
    auto* next = block->next;
    ccHeapFree::Remove_Gap(before);
    ccHeapFree::Remove_Gap(block);
    ccHeap::useSize -= block->size;
    before->next = next;
    next->before = before;
    if (ccHeap::firstTop == block) {
        ccHeap::firstTop = next;
    }
#if __has_feature(address_sanitizer)
    __asan_poison_memory_region(block, block->size);
#endif
    ccHeapFree::Add_Gap(before);
    RestoreInterrupts(enabled);
}

int ccMemReduce(void* address, usize size)
{
    if (!address) {
        return 0;
    }
    auto* block = static_cast<ccHeap*>(address) - 1;
    if (size >= block->size - sizeof(ccHeap)) {
        return 0;
    }
    const usize total = Block_Size(size);
    if (total == block->size) {
        return 0;
    }
    int enabled = DIntr();
    ccHeapFree::Remove_Gap(block);
    ccHeap::useSize -= block->size - total;
#if __has_feature(address_sanitizer)
    __asan_poison_memory_region(static_cast<char*>(address) + size, block->size - sizeof(ccHeap) - size);
#endif
    block->size = total;
    ccHeapFree::Add_Gap(block);
    RestoreInterrupts(enabled);
    return 1;
}

#ifdef __EMSCRIPTEN__
// Web builds omit the return address converter.
#define HEAP_CALLER nullptr
#else
#define HEAP_CALLER __builtin_return_address(0)
#endif

void* ccMalloc(usize size)
{
    return Allocate(size, 0, Allocation::Bottom, HEAP_CALLER);
}

void* ccMallocB(usize size)
{
    return Allocate(size, 0, Allocation::Top, HEAP_CALLER);
}

void* ccMemalign(usize alignment, usize size)
{
    return Allocate(size, alignment, Allocation::Bottom, HEAP_CALLER);
}

void* ccMemalignB(usize alignment, usize size)
{
    return Allocate(size, alignment, Allocation::Top, HEAP_CALLER);
}

void* ccMemalignTryTop(usize alignment, usize size)
{
    return Allocate(size, alignment, Allocation::TryTop, HEAP_CALLER);
}

void* ccGameOperatorNew(usize size)
{
    return Allocate(size, 0, Allocation::Bottom, HEAP_CALLER);
}

#undef HEAP_CALLER

void ccGameOperatorDelete(void* address)
{
    ccFree(address);
}
