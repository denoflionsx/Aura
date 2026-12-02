#ifndef SYSMEM_H
#define SYSMEM_H

#include "types.h"

class ccHeap {
public:
    /* 0x00 */ ccHeap* before;
    /* 0x04 */ ccHeap* next;
    /* 0x08 */ unsigned int size;

    static void InitFirst();

    static ccHeap* heapTop;
    static ccHeap* heapEnd;
    static ccHeap* heapNow;
    static upointer useEnd;
    static upointer useEndB;
    static unsigned int useMax;
    static unsigned int useSize;
} __attribute__((aligned(16))); /* sizeof = 0x10 (PC: 0x20) */

class ccHeapFreeList2 {
public:
    /* 0x00 */ ccHeapFreeList2* next;
    /* 0x04 */ ccHeapFreeList2* before;

    void Init()
    {
        before = this;
        next = this;
    }

    void Remove()
    {
        if (this != next) {
            next->before = before;
            before->next = next;
        }
    }

    void Insert_After(ccHeapFreeList2* entry)
    {
        next = entry->next;
        before = entry;
        entry->next->before = this;
        entry->next = this;
    }

    void Insert_Before(ccHeapFreeList2* entry)
    {
        next = entry;
        before = entry->before;
        entry->before->next = this;
        entry->before = this;
    }
}; /* sizeof = 0x08 (PC: 0x10) */

// freeTbl: 16-byte buckets below 4 KB, one sorted list above
class ccHeapFree {
public:
    /* 0x00 */ ccHeapFreeList2 list;
    /* 0x08 */ ccHeap* heap;
    /* 0x0C */ unsigned int size;

    static ccHeapFree* SearchFree(unsigned int l_size);
    void AddTbl(unsigned int l_size);

    static ccHeapFreeList2 freeTbl[257];

    static void InitTbl()
    {
        for (int i = 0; i < 257; i++) {
            freeTbl[i].Init();
        }
    }
}; /* sizeof = 0x10 (PC: 0x20) */

void* ccMalloc(unsigned int size);
#ifdef PC_PORT
void* ccMemalignTryTop(unsigned int align, unsigned int size);
#endif
void* ccMallocB(unsigned int size);
void* ccMemalign(unsigned int align, unsigned int size);
void* ccMemalignB(unsigned int align, unsigned int size);
void ccFree(void* adrs);
// Allocation with an explicit caller (for wrappers such as operator new[]), and observers a test
// harness can install to see every allocation and free
void* ccAllocateFrom(unsigned int align, unsigned int size, int flag, void* caller);
extern void (*ccAllocObserver)(void* adrs, unsigned int size, void* caller);
extern void (*ccFreeObserver)(void* adrs);
int ccMemReduce(void* adrs, unsigned int newsize);

void* operator new(usize size);
void operator delete(void* adrs);

#endif
