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

