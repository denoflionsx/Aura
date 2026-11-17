// Game heap report for crash diagnostics: walks ccHeap's block list (sysmem.cpp) and
// prints totals and the largest blocks. Called from the crash handler, so it only reads.
#include "portability.h"
#include "system/sysmem.h"

#include <stdio.h>

void game_heap_dump() // the game's hook (game_hooks.cpp registers it; the crash handler calls imoq_game_heap_dump)
{
    ccHeap* top = ccHeap::heapTop;
    ccHeap* end = ccHeap::heapEnd;
    if (!top || !end) {
        return;
    }
    struct Big {
        ccHeap* at;
        unsigned int span;
        unsigned int size;
    } big[16] = {};
    unsigned int count = 0;
    unsigned long long used = 0;
    for (ccHeap* h = top; h && h != end && count < 1000000; h = h->next) {
        ccHeap* next = h->next;
        if (!next) {
            break;
        }
        unsigned int span = (unsigned int)((char*)(ccHeap*)next - (char*)h);
        used += span;
        count++;
        for (int i = 0; i < 16; i++) {
            if (span > big[i].span) {
                for (int j = 15; j > i; j--) {
                    big[j] = big[j - 1];
                }
                big[i].at = h;
                big[i].span = span;
                big[i].size = h->size;
                break;
            }
        }
    }
    fprintf(stderr, "[heap] %p..%p (%u KB): %u blocks spanning %llu KB, useSize %u, useMax %u\n", (void*)top, (void*)end,
        (unsigned int)(((char*)end - (char*)top) >> 10), count, used >> 10, ccHeap::useSize, ccHeap::useMax);
    for (int i = 0; i < 16 && big[i].at; i++) {
        fprintf(stderr, "[heap]   %p span %8u size %8u\n", (void*)big[i].at, big[i].span, big[i].size);
    }
}
