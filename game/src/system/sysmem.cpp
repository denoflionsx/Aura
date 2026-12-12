#include "system/sysmem.h"
#include "cchalt.h"
#include "ccinterrupt.h"
#include "stdlib.h"

#ifdef __EMSCRIPTEN__
// The web build: wasm has no absolute symbols, so the PS2 link's values as constants
// (port/ps2/runtime_symbols.cpp defines them as symbols elsewhere). The build renames _end ps2_end.
#undef _end
#define _end ((void**)0x100000)
#define _stack_size ((void**)0x8000)
#else
extern void* _end[];
extern void* _stack_size[];
#endif

ccHeap* ccHeap::heapTop;
ccHeap* ccHeap::heapEnd;
ccHeap* ccHeap::heapNow;
upointer ccHeap::useEnd;
upointer ccHeap::useEndB;
unsigned int ccHeap::useMax;
unsigned int ccHeap::useSize;
ccHeapFreeList2 ccHeapFree::freeTbl[257];
#ifdef PC_PORT
// A block's header: 0x10 on the PS2, 0x20 with native pointers. The smallest free fragment
// (0x20) still holds a ccHeapFree.
#define PC_HEAP_HEADER ((unsigned int)sizeof(ccHeap))
extern "C" unsigned int imoq_ee_ram_size(void); // port/ps2/game_hooks.h
int PC_HeapChecking(); // port/game/heap_debug.cpp: IMOQ_HEAP_CHECK
void PC_HeapBadFree(void* adrs); // ... a free of what isn't a block
void PC_HeapFill(void* adrs, unsigned int size); // ... IMOQ_HEAP_FILL: a new block's bytes
#endif

void ccHeap::InitFirst()
{
    s32 heap_size;
    ccHeap* ht;
    ccHeap* he;
    ccHeapFree* free;

    if (reinterpret_cast<upointer>(_stack_size) != 0x8000) {
        ccHalt();
    }

#ifdef PC_PORT
    // The rest of EE RAM, whatever its size (the PS2's 32 MiB, or the port's larger: memory.h).
    heap_size = static_cast<s32>(imoq_ee_ram_size()) - 0x2000
        - (static_cast<s32>(reinterpret_cast<upointer>(_end) + (reinterpret_cast<upointer>(_stack_size) + 0x1000)) + 0x1000);
#else
    heap_size = 0x1ffe000 - (static_cast<s32>(reinterpret_cast<upointer>(_end) + (reinterpret_cast<upointer>(_stack_size) + 0x1000)) + 0x1000);
#endif
    ht = static_cast<ccHeap*>(malloc(heap_size - 0x10));
    if (ht == 0) {
        ccHalt();
    }
    he = reinterpret_cast<ccHeap*>(reinterpret_cast<spointer>(ht) + heap_size - 0x10) - 1;

    ht = reinterpret_cast<ccHeap*>((reinterpret_cast<upointer>(ht) + 15) & ~15U);
    he = reinterpret_cast<ccHeap*>(reinterpret_cast<spointer>(he) & ~15);

    heapTop = ht;
    heapEnd = he;
    heapNow = ht;
    useEndB = reinterpret_cast<upointer>(he);
    useEnd = reinterpret_cast<upointer>(ht + 1);
    useMax = useSize = 0;

    ccHeapFree::InitTbl();

    ht->before = 0;
    ht->next = he;
#ifdef PC_PORT
    ht->size = PC_HEAP_HEADER;
#else
    ht->size = 0x10;
#endif

    he->before = ht;
    he->next = 0;
#ifdef PC_PORT
    he->size = PC_HEAP_HEADER;
#else
    he->size = 0x10;
#endif

    free = reinterpret_cast<ccHeapFree*>(ht + 1);
    free->heap = ht;
    free->AddTbl(reinterpret_cast<upointer>(he) - reinterpret_cast<upointer>(free));
}

// 16-byte buckets below 4 KB, then the size-sorted large list
ccHeapFree* ccHeapFree::SearchFree(unsigned int l_size)
{
    ccHeapFreeList2* lnow;
    ccHeapFreeList2* lend;

    if (l_size < 0x1000) {
        lnow = &freeTbl[l_size >> 4];
        lend = &freeTbl[256];
        for (; lnow < lend; lnow++) {
            if (lnow != lnow->next) {
#ifdef PC_PORT
                return (ccHeapFree*)(ccHeapFreeList2*)lnow->next;
#else
                return (ccHeapFree*)lnow->next;
#endif
            }
        }
    }

    lend = &freeTbl[256];
    for (lnow = lend->next; lnow != lend; lnow = lnow->next) {
        if (((ccHeapFree*)lnow)->size >= l_size) {
            return (ccHeapFree*)lnow;
        }
    }

    return 0;
}

// Buckets are address-ordered; the large list is size-ordered
void ccHeapFree::AddTbl(unsigned int l_size)
{
    ccHeapFreeList2* ltop;
    ccHeapFreeList2* lnow;

    if (l_size < 0x1000) {
        ltop = &freeTbl[l_size >> 4];

        size = l_size;

        if (&list <= ltop->next) {
            list.Insert_After(ltop);
            return;
        }
        for (lnow = ltop->before; lnow != ltop; lnow = lnow->next) {
            if (lnow < &list) {
                list.Insert_After(lnow);
                return;
            }
        }
        list.Insert_After(ltop);

        return;
    }
    ltop = &freeTbl[256];

    size = l_size;

    for (lnow = ltop->next; lnow != ltop; lnow = lnow->next) {
        if (&list < lnow) {
            list.Insert_Before(lnow);
            return;
        }
    }
    list.Insert_Before(ltop);
}

// flag & 2: top-down; flag & 1: null on exhaustion
static void* _ccMalloc(unsigned int align, unsigned int size, unsigned int, int flag)
{
    int dif;
    ccHeap* before;
    ccHeap* next;
    ccHeapFree* free;
    ccHeap* now;
    ccHeap* top;
    unsigned int fsize;
    unsigned int al;

    dif = DIntr();
#ifdef PC_PORT
    size = (align + PC_HEAP_HEADER + 0xF + size) & ~0xF;
#else
    size = (align + 0x1F + size) & ~0xF;
#endif
    if (!(flag & 2)) {
        if ((free = ccHeapFree::SearchFree(size)) == 0) {
            RestoreInterrupts(dif);

            if (flag & 1) {
                return 0;
            }

        halt:
            ccHalt();
        }

        before = free->heap;
        next = before->next;
        now = (ccHeap*)free;

        free->list.Remove();
    }
    else {
        top = ccHeap::heapTop;
        before = ccHeap::heapEnd;
        do {
            next = before;
            before = before->before;

            free = (ccHeapFree*)((char*)before + before->size);
            fsize = reinterpret_cast<upointer>(next) - reinterpret_cast<upointer>(free);
            if (fsize >= size) {
                break;
            }
        } while (before != top);

        if ((upointer)free < ccHeap::useEndB) {
            if (fsize >= 0x20) {
                free->list.Remove();
            }
        }

        now = (ccHeap*)((char*)next - size);

        if ((upointer)now < ccHeap::useEnd) {
            RestoreInterrupts(dif);

            if (flag & 1) {
                return 0;
            }

            goto halt;
        }
    }

    if (align) {
#ifdef PC_PORT
        al = ((upointer)now + PC_HEAP_HEADER) & (align - 1);
#else
        al = ((upointer)now + 0x10) & (align - 1);
#endif
        if (al) {
            now = (ccHeap*)((char*)now + align - al);
            size -= align - al;
        }
    }

    now->size = size;
    now->before = before;
    now->next = next;
    next->before = now;
    before->next = now;

    ccHeap::useSize += size;
    if (ccHeap::useMax < ccHeap::useSize) {
        ccHeap::useMax = ccHeap::useSize;
    }

    if (!(flag & 2)) {
        if (ccHeap::useEnd < (upointer)(free = (ccHeapFree*)((char*)now + size))) {
            ccHeap::useEnd = (upointer)free;
        }

        fsize = reinterpret_cast<upointer>(next) - reinterpret_cast<upointer>(free);

        if (fsize >= 0x20) {
            free->AddTbl(fsize);
            free->heap = now;
        }
        free = (ccHeapFree*)((char*)before + before->size);
        fsize = (char*)now - (char*)free;
        if (fsize >= 0x20) {
            free->AddTbl(fsize);
            free->heap = before;
        }
    }

    else if ((upointer)now < ccHeap::useEndB) {
        ccHeap::useEndB = (upointer)now;

        free = (ccHeapFree*)((char*)before + before->size);
        fsize = (char*)now - (char*)free;
        if (fsize >= 0x20) {
            free->AddTbl(fsize);
            free->heap = before;
        }
    }

#ifdef PC_PORT
    PC_HeapFill(now + 1, size - PC_HEAP_HEADER);
#endif

    RestoreInterrupts(dif);

    return now + 1;
}

static void _ccFree(void* adrs)
{
    int dif;
    ccHeap* now;
    ccHeap* before;
    ccHeap* next;
    if (adrs == 0) {
        return;
    }
    dif = DIntr();

    now = (ccHeap*)adrs - 1;
    before = now->before;
    next = now->next;
#ifdef PC_PORT
    // IMOQ_HEAP_CHECK: a block that isn't one (freed already, or not from here) is refused, and said.
    if (PC_HeapChecking() && (!before || !next || before->next != now || next->before != now)) {
        PC_HeapBadFree(adrs);
        if (dif) {
            EIntr();
        }
        return;
    }
#endif
    before->next = next;
    next->before = before;

    ccHeap::useSize -= now->size;

    if ((upointer)now < ccHeap::useEnd) {
        ccHeapFree* free;
        unsigned int size;

        if (ccHeap::useEnd == (upointer)now + now->size) {
            ccHeap::useEnd = (upointer)before + before->size;
        }

        free = (ccHeapFree*)((char*)now + now->size);
        size = reinterpret_cast<upointer>(next) - reinterpret_cast<upointer>(free);
        if (size >= 0x20) {
            free->list.Remove();
        }

        free = reinterpret_cast<ccHeapFree*>(reinterpret_cast<upointer>(before) + before->size);
        size = reinterpret_cast<upointer>(now) - reinterpret_cast<upointer>(free);
        if (size >= 0x20) {
            free->list.Remove();
        }

        size = reinterpret_cast<upointer>(next) - reinterpret_cast<upointer>(free);
        if (size >= 0x20) {
            free->AddTbl(size);
            free->heap = before;
        }
    }

    else if (ccHeap::useEndB == (upointer)now) {
        ccHeapFree* free;
        unsigned int size;

        free = reinterpret_cast<ccHeapFree*>(reinterpret_cast<upointer>(before) + before->size);

        if (reinterpret_cast<upointer>(now) - reinterpret_cast<upointer>(free) >= 0x20) {
            free->list.Remove();
        }

        free = reinterpret_cast<ccHeapFree*>(reinterpret_cast<upointer>(before) + before->size);
        size = reinterpret_cast<upointer>(next) - reinterpret_cast<upointer>(free);
        if (size >= 0x20) {
            free->AddTbl(size);
            free->heap = before;
        }

        ccHeap::useEndB = (upointer)next;
    }

    RestoreInterrupts(dif);
}

int ccMemReduce(void* adrs, unsigned int newsize)
{
    ccHeap* now;
    int dif;
    ccHeap* next;
    ccHeapFree* free;
    unsigned int size;
    now = (ccHeap*)adrs - 1;
#ifdef PC_PORT
    newsize = (newsize + PC_HEAP_HEADER + 0xF) & ~0xF;
#else
    newsize = (newsize + 0x1F) & ~0xF;
#endif
    if (newsize == now->size) {
        return 0;
    }

    dif = DIntr();

    next = now->next;

    ccHeap::useSize -= now->size - newsize;

    if ((upointer)now < ccHeap::useEnd) {
        if (ccHeap::useEnd == (upointer)now + now->size) {
            ccHeap::useEnd = (upointer)now + newsize;
        }

        free = (ccHeapFree*)((char*)now + now->size);
        size = reinterpret_cast<upointer>(next) - reinterpret_cast<upointer>(free);
        if (size >= 0x20) {
            free->list.Remove();
        }

        free = (ccHeapFree*)((char*)now + newsize);

        size = reinterpret_cast<upointer>(next) - reinterpret_cast<upointer>(free);
        if (size >= 0x20) {
            free->AddTbl(size);
            free->heap = now;
        }
    }

    else if (ccHeap::useEndB == (upointer)now) {
        ccHeap::useEndB = (upointer)next;
    }

    now->size = newsize;

    RestoreInterrupts(dif);

    return 1;
}

void (*ccAllocObserver)(void* adrs, unsigned int size, void* caller) = nullptr;
void (*ccFreeObserver)(void* adrs) = nullptr;

void* ccAllocateFrom(unsigned int align, unsigned int size, int flag, void* caller)
{
    void* adrs = _ccMalloc(align, size, 0, flag);
    if (ccAllocObserver && adrs) {
        ccAllocObserver(adrs, size, caller);
    }
    return adrs;
}

void* ccMalloc(unsigned int size)
{
    return ccAllocateFrom(0, size, 0, __builtin_return_address(0));
}

void* ccMallocB(unsigned int size)
{
    return ccAllocateFrom(0, size, 2, __builtin_return_address(0));
}

void* ccMemalign(unsigned int align, unsigned int size)
{
    return ccAllocateFrom(align, size, 0, __builtin_return_address(0));
}

void* ccMemalignB(unsigned int align, unsigned int size)
{
    return ccAllocateFrom(align, size, 2, __builtin_return_address(0));
}

#ifdef PC_PORT
// From the heap's top, null when there's no room (the fast scene load's buffer, filelib.cpp).
void* ccMemalignTryTop(unsigned int align, unsigned int size)
{
    return _ccMalloc(align, size, 0, 3);
}
#endif

void ccFree(void* adrs)
{
    if (ccFreeObserver && adrs) {
        ccFreeObserver(adrs);
    }
    _ccFree(adrs);
}

#ifdef PC_PORT
// PC ports route global new/delete between this heap (EE threads) and the host's.
void* ccGameOperatorNew(usize size)
#else
void* operator new(usize size)
#endif
{
    return ccAllocateFrom(0, size, 0, __builtin_return_address(0));
}

#ifdef PC_PORT
void ccGameOperatorDelete(void* adrs)
#else
void operator delete(void* adrs)
#endif
{
    ccFree(adrs);
}
