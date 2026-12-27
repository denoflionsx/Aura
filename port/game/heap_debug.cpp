#include "portability.h"
#include "system/sysmem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <execinfo.h>
#endif

// Eight bytes that could be text: at least four in use, none a control character. A crash log is
// posted in public, so names and chat stay out of it. (A pointer into the game heap never matches:
// its top byte is below 0x10.)
static bool could_be_text(const unsigned char* word)
{
    int used = 0;
    for (int i = 0; i < 8; i++) {
        if (word[i] && word[i] < 0x20) {
            return false;
        }
        used += word[i] != 0;
    }
    return used >= 4;
}

// The game heap block `address` is in and the memory around it, for the crash report.
static void dump_block(int number, upointer address, const ccHeap* block)
{
    constexpr usize kBefore = 64, kAfter = 128;
    const upointer start = reinterpret_cast<upointer>(block + 1);
    const upointer used = reinterpret_cast<upointer>(block) + block->size;
    fprintf(stderr, "[heap] register %d: %p, %zd into a block of %zu%s\n", number, reinterpret_cast<void*>(address),
        static_cast<ssize_t>(address - start), used - start, address >= used ? " (past its end: free memory)" : "");
    upointer at = address & ~upointer(15);
    const upointer end = at + kAfter < reinterpret_cast<upointer>(block->next) ? at + kAfter : reinterpret_cast<upointer>(block->next);
    at = at >= start + kBefore ? at - kBefore : start;
    for (; at + 16 <= end; at += 16) {
        fprintf(stderr, "[heap]   %+5zd:", static_cast<ssize_t>(at - address));
        for (int i = 0; i < 2; i++) {
            const auto* word = reinterpret_cast<const unsigned char*>(at + 8 * i);
            unsigned long long value;
            memcpy(&value, word, sizeof value);
            if (could_be_text(word)) {
                fprintf(stderr, " (text or so)    ");
            }
            else {
                fprintf(stderr, " %016llx", value);
            }
        }
        fprintf(stderr, "\n");
    }
}

// Read-only crash report. `registers`: the crash's, numbered as port/crash.cpp lists them.
void game_heap_dump(const unsigned long long* registers, int register_count)
{
    ccHeap* top = ccHeap::heapTop;
    ccHeap* end = ccHeap::heapEnd;
    if (!top || !end) {
        return;
    }
    struct Big {
        ccHeap* at;
        usize span;
        usize size;
    } big[16] = {};
    unsigned int count = 0;
    usize used = 0;
    for (ccHeap* h = top; h && h != end && count < 1000000; h = h->next) {
        ccHeap* next = h->next;
        if (!next || next <= h || next > end) {
            break;
        }
        usize span = reinterpret_cast<char*>(next) - reinterpret_cast<char*>(h);
        for (int i = 0; i < register_count; i++) {
            if (registers[i] >= reinterpret_cast<upointer>(h + 1) && registers[i] < reinterpret_cast<upointer>(next)) {
                bool again = false;
                for (int j = 0; j < i; j++) {
                    again = again || registers[j] == registers[i];
                }
                if (!again) {
                    dump_block(i, static_cast<upointer>(registers[i]), h);
                }
            }
        }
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
    fprintf(
        stderr, "[heap] %p..%p (%zu KB): %u blocks spanning %zu KB, useSize %zu, useMax %zu\n",
        static_cast<void*>(top), static_cast<void*>(end), (reinterpret_cast<upointer>(end) - reinterpret_cast<upointer>(top)) >> 10,
        count, used >> 10, ccHeap::useSize, ccHeap::useMax
    );
    for (int i = 0; i < 16 && big[i].at; i++) {
        fprintf(stderr, "[heap]   %p span %8zu size %8zu\n", (void*)big[i].at, big[i].span, big[i].size);
    }
}

#include "system/libccs.h"
#include "source/entctrl.h"
#include "source/enetable.h"

void PC_SceneFileListLog(); // filelib.cpp
extern ccStream* ccscRoot;
extern "C" void ps2_log(const char* fmt, ...);

void PC_CcsMissing(const char* name)
{
    ps2_log("[ccs] %s is asked for but not loaded (the game halts)", name ? name : "?");
    PC_SceneFileListLog();
    for (int i = 0; i < ccGetEnemyCount(); i++) {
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


// Validate links and gaps every IMOQ_HEAP_CHECK swaps.
namespace {

bool fault(const char* what, const void* at, ccHeap* h, unsigned int swap)
{
    ps2_log(
        "[heap] check at swap %u: %s at %p (block %p: before %p next %p size %zu)",
        swap, what, at, static_cast<void*>(h), static_cast<void*>(h->before), static_cast<void*>(h->next), h->size
    );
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
        if (next->before != h) {
            return fault("the next block doesn't link back", next, h, swap);
        }
        usize span = reinterpret_cast<char*>(next) - reinterpret_cast<char*>(h);
        if (h->size > span) {
            return fault("a block is bigger than its room", h, h, swap);
        }
        if (h < ccHeap::firstTop && h->Gap() >= sizeof(ccHeapFree)) {
            auto* gap = reinterpret_cast<ccHeapFree*>(h->End());
            if (gap->heap != h || gap->size != h->Gap()) {
                return fault("free gap has the wrong owner or size", gap, h, swap);
            }
            if (!gap->next || !gap->before || gap->next->before != gap || gap->before->next != gap) {
                return fault("free gap links are broken", gap, h, swap);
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

int PC_HeapChecking()
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_HEAP_CHECK");
        on = e && *e && atoi(e) > 0 ? 1 : 0;
    }
    return on;
}

// Set IMOQ_HEAP_FILL to expose reads of uninitialized memory.
void PC_HeapFill(void* adrs, usize size)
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
    ps2_log("[heap] refused invalid free of %p", adrs);
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
    void* frames[24];
    int n = backtrace(frames, 24);
    backtrace_symbols_fd(frames, n, 2);
#endif
}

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

void imoq_heap_note_host_free(void* p)
{
    static int logged;
    if (!PC_HeapChecking() || logged++ >= 8) {
        return;
    }
    ps2_log("[heap] a host thread freed game-heap block %p (freed later, on the game's thread)", p);
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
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
