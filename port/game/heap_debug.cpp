// Game heap report for crash diagnostics: walks ccHeap's block list (sysmem.cpp) and
// prints totals and the largest blocks. Called from the crash handler, so it only reads.
#include "portability.h"
#include "system/sysmem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <execinfo.h>
#endif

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

// libccs.cpp (ccStream::GetCCSAdrs): a file asked for by name isn't loaded; the game halts next.
// Logged with the scene's file list (filelib.cpp: what was asked for), the enemies there (entctrl.cpp:
// initEntryCCS asks for each one's) and the files loaded.
#include "system/libccs.h"
#include "source/entctrl.h"
#include "source/enetable.h"

class FILELIST { // filelib.cpp's
public:
    int category;
    char name[32];
    signed short deleteCnt;
    signed short addFlag;
};
extern int sceneFileListNum;
extern FILELIST sceneFileList[];
extern ccStream* ccscRoot;
extern "C" void ps2_log(const char* fmt, ...);

void PC_CcsMissing(const char* name)
{
    ps2_log("[ccs] %s is asked for but not loaded (the game halts)", name ? name : "?");
    ps2_log("[ccs] the scene's file list (%d):", sceneFileListNum);
    for (int i = 0; i < sceneFileListNum; i++) {
        ps2_log("[ccs]   %d %s (cat %d, add %d)", i, sceneFileList[i].name, sceneFileList[i].category, sceneFileList[i].addFlag);
    }
    for (int i = 0; i < 303; i++) { // the enemies there, for initEntryCCS (entctrl.cpp), which asks for each one's
        ccEntry* e = &enemyTbl[i].entry;
        if (e->exist) {
            ps2_log("[ccs] enemy %d (%s, type 0x%x, gold %d): file %s", i, enemyTbl[i].param.base.ccsname ? enemyTbl[i].param.base.ccsname : "?",
                enemyTbl[i].param.base.type, enemyTbl[i].param.base.gold, e->fileList.name ? e->fileList.name : "?");
        }
    }
    int n = 0;
    char line[200];
    int at = 0;
    for (ccStream* c = ccscRoot; c && n < 400; c = c->next, n++) {
        at += snprintf(line + at, sizeof line - at, "%s ", c->ccsName);
        if (at > 150) {
            ps2_log("[ccs] loaded: %s", line);
            at = 0;
        }
    }
    if (at) {
        ps2_log("[ccs] loaded: %s", line);
    }
}


// IMOQ_HEAP_CHECK=N (debugging): every N buffer swaps, the game heap is checked whole: each block
// links to its neighbours both ways and fits before the next, and each free gap (below useEnd, 32
// bytes or more) has its free entry pointing back at the block before it, linked both ways. The
// first fault is logged with the bytes around it (what overwrote it may show), then checking stops.
namespace {

bool fault(const char* what, const void* at, ccHeap* h, unsigned int swap)
{
    ps2_log("[heap] check at swap %u: %s at %p (block %p: before %p next %p size %u)", swap, what, at, (void*)h, h ? (void*)(ccHeap*)h->before : 0,
        h ? (void*)(ccHeap*)h->next : 0, h ? h->size : 0);
    const unsigned char* p = (const unsigned char*)at - 32;
    for (int row = 0; row < 6; row++) {
        char line[160];
        int n = snprintf(line, sizeof line, "[heap]   %p:", (const void*)(p + row * 16));
        for (int i = 0; i < 16; i++) {
            n += snprintf(line + n, sizeof line - n, " %02x", p[row * 16 + i]);
        }
        ps2_log("%s", line);
    }
    return false;
}

bool heap_ok(unsigned int swap)
{
    ccHeap* top = ccHeap::heapTop;
    ccHeap* end = ccHeap::heapEnd;
    if (!top || !end) {
        return true;
    }
    unsigned int count = 0;
    for (ccHeap* h = top; h != end; count++) {
        ccHeap* next = h->next;
        if (!next || next <= h || next > end || count > 2000000) {
            return fault("a block's next link is wrong", h, h, swap);
        }
        if ((ccHeap*)next->before != h) {
            return fault("the next block doesn't link back", next, h, swap);
        }
        unsigned int span = (unsigned int)((char*)next - (char*)h);
        if (h->size > span) {
            return fault("a block is bigger than its room", h, h, swap);
        }
        if ((upointer)h < ccHeap::useEnd && span - h->size >= 0x20 && h != top) {
            ccHeapFree* f = (ccHeapFree*)((char*)h + h->size);
            if ((ccHeap*)f->heap != h) {
                return fault("a free gap doesn't point back at its block", f, h, swap);
            }
            ccHeapFreeList2* l = &f->list;
            if (!l->next || !l->before || (ccHeapFreeList2*)l->next->before != l || (ccHeapFreeList2*)l->before->next != l) {
                return fault("a free gap's list links are wrong", f, h, swap);
            }
        }
        h = next;
    }
    return true;
}

} // namespace

void game_heap_check()
{
    static int every = -2;
    static unsigned int swap;
    if (every == -2) {
        const char* e = getenv("IMOQ_HEAP_CHECK");
        every = e && *e ? atoi(e) : -1;
        if (every > 0) {
            ps2_log("[heap] checking the game heap every %d swap(s)", every);
        }
    }
    if (every <= 0 || ++swap % every) {
        return;
    }
    if (!heap_ok(swap)) {
        every = -1;
    }
}

// sysmem.cpp (_ccFree, with IMOQ_HEAP_CHECK): whether frees are checked, and one refused (what was
// freed isn't a block: freed already, or never from this heap). The first few are logged with the
// caller's stack.
int PC_HeapChecking()
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_HEAP_CHECK");
        on = e && *e && atoi(e) > 0 ? 1 : 0;
    }
    return on;
}

// sysmem.cpp (_ccMalloc): each new block is cleared, so code reading memory it never wrote (the
// game's heap didn't clear: a town NPC's first heading, from a nextPos not set yet) sees zeros
// whatever the heap's layout, as it did on a fresh PS2. IMOQ_HEAP_FILL=B fills with byte B
// instead, for finding such reads (a run that differs from the cleared one has one).
void PC_HeapFill(void* adrs, unsigned int size)
{
    static int fill = -1;
    if (fill < 0) {
        const char* e = getenv("IMOQ_HEAP_FILL");
        fill = e && *e ? (int)(strtol(e, 0, 0) & 0xff) : 0;
        if (fill) {
            ps2_log("[heap] new blocks filled with 0x%02x", fill);
        }
    }
    memset(adrs, fill, size);
}

void PC_HeapBadFree(void* adrs)
{
    static int logged;
    if (logged++ >= 8) {
        return;
    }
    ccHeap* h = (ccHeap*)adrs - 1;
    ps2_log("[heap] a free of %p refused: not a block (before %p next %p size %u)", adrs, (void*)(ccHeap*)h->before, (void*)(ccHeap*)h->next, h->size);
#ifndef _WIN32
    void* frames[24];
    int n = backtrace(frames, 24);
    backtrace_symbols_fd(frames, n, 2);
#endif
}

// system.cpp (DmacVIF1, with IMOQ_HEAP_CHECK): a display list's function tag about to run (on the
// thread that finished the DMA chain): its tag and packet should be in live heap blocks, or outside
// the heap. One in freed heap memory is logged (a few times): the list outlived what held it.
namespace {
int live(const void* p)
{
    ccHeap* top = ccHeap::heapTop;
    ccHeap* end = ccHeap::heapEnd;
    if (!top || !end || p < (void*)top || p >= (void*)end) {
        return 2; // not the heap's
    }
    unsigned int guard = 0;
    for (ccHeap* h = top; h && h != end && guard < 2000000; h = h->next, guard++) {
        ccHeap* next = h->next;
        if (!next || next <= h) {
            return 3; // (the walk broke: changing under us)
        }
        if (p >= (void*)h && p < (void*)next) {
            return p < (void*)((char*)h + h->size) ? 1 : 0;
        }
    }
    return 3;
}
} // namespace

void PC_HeapDmaCallback(void* tag, void* packet)
{
    if (!PC_HeapChecking()) {
        return;
    }
    int t = live(tag), p = live(packet);
    static int logged;
    if ((t == 0 || p == 0) && logged++ < 8) {
        ps2_log("[heap] a display list's function tag %p (packet %p) runs in freed heap memory (tag %s, packet %s)", tag, packet, t == 0 ? "freed" : "ok",
            p == 0 ? "freed" : "ok");
    }
}

// allocator.cpp (with IMOQ_HEAP_CHECK): a host thread freed a game-heap block (deferred to an EE
// thread); the first few are logged with the stack, to find what hands game memory over.
void imoq_heap_note_host_free(void* p)
{
    static int logged;
    if (!PC_HeapChecking() || logged++ >= 8) {
        return;
    }
    ps2_log("[heap] a host thread freed game-heap block %p (freed later, on the game's thread)", p);
#ifndef _WIN32
    void* frames[16];
    int n = backtrace(frames, 16);
    backtrace_symbols_fd(frames, n, 2);
#endif
}

// Game thread, each buffer swap (the runtime's drain_poll hook: game_hooks.cpp, or debug_drain.cpp's
// which calls this): the game-heap blocks host threads freed, then IMOQ_HEAP_CHECK.
void game_heap_free_deferred(); // allocator.cpp
void game_verify_frame(); // verify.cpp: IMOQ_TRACE
void game_swap_poll()
{
    game_heap_free_deferred();
    game_heap_check();
    game_verify_frame();
}
