// The verification harness's state trace (docs/modernization.md, milestone 0; tools/verify.py).
//
// IMOQ_TRACE=file: one line per buffer swap with the game's state as the game sees it, not as
// memory holds it, so a build that lays memory out differently (native pointers, another heap)
// still compares: the scene (status, area, town, field, dungeon, floor, room, a pending change),
// Kite (position, facing, HP, SP), the party (who, their HP), the enemies (how many, and a hash of
// their kinds, HP and positions), the gimmicks and NPCs (how many), the event flags (a hash), the
// menu, and a hash of the whole line. Positions are rounded to a hundredth of a unit, so the last
// bits of a float don't count. With IMOQ_DETERMINISTIC=1 two runs of one build give the same
// trace; two builds differing first at some swap differ in behaviour there.
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/common.h"
#include "source/entctrl.h"
#include "source/menu.h"
#include "source/ccSaveData.h"
#include "system/sysmem.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int g_swap_count; // port/ps2/libgraph.cpp
extern "C" long g_host_frame; // port/main.cpp: the vblank count

namespace {

struct Hash {
    unsigned long long h;
    Hash() : h(1469598103934665603ULL) {}
    void add(long long v)
    {
        for (int i = 0; i < 8; i++) {
            h ^= (unsigned char)(v >> (i * 8));
            h *= 1099511628211ULL;
        }
    }
};

long long fixed(float f) // a hundredth of a unit (NaN as a fixed value)
{
    if (f != f) {
        return -0x7FFFFFFFLL;
    }
    double d = f * 100.0;
    return (long long)(d < 0 ? d - 0.5 : d + 0.5);
}

FILE* trace_file()
{
    static int opened;
    static FILE* f;
    if (!opened) {
        opened = 1;
        const char* path = getenv("IMOQ_TRACE");
        if (path && *path) {
            f = fopen(path, "w");
            if (f) {
                setvbuf(f, 0, _IONBF, 0); // (the process ends without unwinding: every line out at once)
            }
            ps2_log(f ? "[verify] tracing the game's state to %s" : "[verify] cannot write %s", path);
        }
    }
    return f;
}

bool in_heap(const void* p) // (a list being rebuilt can hold a stale link)
{
    return ccHeap::heapTop && p >= (const void*)ccHeap::heapTop && p < (const void*)ccHeap::heapEnd;
}

// A live heap block starts at p: its header just before it is linked both ways in the heap's list
// (freeing unlinks it). A list rebuilt after a scene's load (loads finish within a frame now) can
// still hold a freed entry for a frame; the game doesn't walk it then, the trace mustn't either.
bool live_block(const void* p)
{
    const ccHeap* h = reinterpret_cast<const ccHeap*>(static_cast<const char*>(p) - sizeof(ccHeap));
    return in_heap(h) && in_heap(h->next) && in_heap(h->before) && h->next->before == h && h->before->next == h;
}

void list_hash(ccEntryObj* head, int num, Hash* hash, int* count)
{
    int n = 0;
    ccEntryObj* o = head;
    for (int i = 0; o && in_heap(o) && live_block(o) && i < num && i < 4096; i++, o = o->next) {
        ccChar* c = (ccChar*)o;
        ccCharBaseParam* bp = c->GetBaseParam();
        hash->add(bp ? bp->id : -1);
        hash->add(c->HP);
        hash->add(fixed(c->pos[0]));
        hash->add(fixed(c->pos[1]));
        hash->add(fixed(c->pos[2]));
        n++;
    }
    *count = n;
}

} // namespace

// Each buffer swap, on the game's thread (heap_debug.cpp: game_swap_poll).
void game_verify_frame()
{
    FILE* f = trace_file();
    if (!f) {
        return;
    }
    char line[512];
    int n = 0;
    Hash all;
    if (!game) {
        n = snprintf(line, sizeof line, "%d v%ld -", g_swap_count, g_host_frame);
    }
    else {
        n = snprintf(line, sizeof line, "%d v%ld s%d a%d t%d f%d d%d fl%d b%d r%d", g_swap_count, g_host_frame, game->status, game->area, game->town, game->field, game->dungeon,
            game->floor, game->block, game->request[0]);
        ccChar* kite = ccPartyManager.GetMemberChar(0);
        if (kite) {
            n += snprintf(line + n, sizeof line - n, " | k %lld %lld %lld %lld hp%d sp%d", fixed(kite->pos[0]), fixed(kite->pos[1]), fixed(kite->pos[2]),
                fixed(kite->dirc[2]), kite->HP, kite->SP);
        }
        n += snprintf(line + n, sizeof line - n, " | p");
        for (int i = 1; i < 3; i++) {
            ccChar* m = ccPartyManager.GetMemberChar(i);
            n += snprintf(line + n, sizeof line - n, " %d:%d", ccPartyManager.GetMemberID(i), m ? m->HP : -1);
        }
        if (g_entCtrl && !game->request[0]) { // (not while a scene changes: the lists are rebuilt)
            Hash en;
            int ne = 0, ng = 0, nn = 0;
            list_hash(g_entCtrl->enHead, g_entCtrl->enNum, &en, &ne);
            Hash other;
            list_hash(g_entCtrl->gimHead, g_entCtrl->gimNum, &other, &ng);
            list_hash(g_entCtrl->npcHead, g_entCtrl->npcNum, &other, &nn);
            n += snprintf(line + n, sizeof line - n, " | e%d %08llx g%d n%d %08llx", ne, en.h & 0xFFFFFFFFULL, ng, nn, other.h & 0xFFFFFFFFULL);
        }
        if (saveData) {
            Hash ev;
            for (int i = 0; i < 512; i++) {
                ev.add((long long)saveData->eventFlag[i]);
            }
            n += snprintf(line + n, sizeof line - n, " | ev %08llx", ev.h & 0xFFFFFFFFULL);
        }
        if (ccMenu) {
            n += snprintf(line + n, sizeof line - n, " | m%d", ccMenu->menu);
        }
    }
    for (int i = 0; i < n; i++) {
        all.add(line[i]);
    }
    fprintf(f, "%s | H %016llx\n", line, all.h);
}
