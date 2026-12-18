// Debug: Data Drain without a protect break first (--drain-anything, IMOQ_DRAIN_ANY=1).
//
// Data Drain only accepts an enemy whose protect is broken: PPcount, the 300-frame window a
// protect break opens (common.cpp), above 0. The skill menu (ccCheckSkillUseful, useitem.cpp)
// and the target lists (menu.cpp) all test it, so rather than change each test this keeps
// every enemy and boss that can be protect broken (PP >= 0) inside that window, each frame.
#include "portability.h"
#include "system/syshelper.h" // ccChunkName, for entctrl.h
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/enemy.h"
#include "source/boss.h"
#include "stdlib.h"

namespace {

bool enabled()
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_DRAIN_ANY");
        on = e && *e && *e != '0';
    }
    return on != 0;
}

} // namespace

// Game thread, each buffer swap (port/ps2/libgraph.cpp).
void game_swap_poll(); // heap_debug.cpp: each swap's heap work (deferred frees, IMOQ_HEAP_CHECK)
void game_drain_poll() // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_drain_poll)
{
    game_swap_poll();
    if (!enabled()) {
        return;
    }
    int guard = 0;
    for (ccChar* c = cmndEneRoot; c && guard < 256; c = c->cmndLink, guard++) {
        if (!c->base || !c->personality || c->condition.dead) {
            continue;
        }
        if (c->base->type & 0x60) {
            ccEnemyParam* ep = (ccEnemyParam*)c->personality;
            if (ep->PP >= 0 && ep->PPcount < 2) {
                ep->PPcount = 2;
            }
        }
        else if (c->base->type & 0x80) {
            ccBossParam* bp = (ccBossParam*)c->personality;
            if (bp->PP >= 0 && bp->PPcount < 2) {
                bp->PPcount = 2;
            }
        }
    }
}
