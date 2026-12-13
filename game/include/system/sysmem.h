#ifndef SYSMEM_H
#define SYSMEM_H

#include "types.h"

class alignas(16) ccHeap {
public:
    ccHeap* before;
    ccHeap* next;
    usize size;

    char* End()
    {
        return reinterpret_cast<char*>(this) + size;
    }

    usize Gap()
    {
        return reinterpret_cast<char*>(next) - End();
    }

    static void InitFirst();

    static ccHeap* heapTop;
    static ccHeap* heapEnd;
    static ccHeap* firstTop;
    static usize useMax;
    static usize useSize;
};

struct ccHeapFree {
    ccHeapFree* next;
    ccHeapFree* before;
    ccHeap* heap;
    usize size;

    static void Add_Gap(ccHeap* block);
    static void Remove_Gap(ccHeap* block);
    static ccHeap* Find(usize size);
};

void* ccMalloc(usize size);
void* ccMallocB(usize size);
void* ccMemalign(usize alignment, usize size);
void* ccMemalignB(usize alignment, usize size);
void* ccMemalignTryTop(usize alignment, usize size);
void ccFree(void* address);
int ccMemReduce(void* address, usize size);

extern void (*ccAllocObserver)(void* address, usize size, void* caller);
extern void (*ccFreeObserver)(void* address);

#endif
