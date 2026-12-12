// Debug: Kite carries items that change enemies' conditions (--debug-items, IMOQ_DEBUG_ITEMS=1),
// for testing conditions online without the skills: the tarot cards (The Death: poison, The
// Hanged Man: paralysis, The Lovers: charm, The Moon: sleep, The Fool: confusion, The Devil:
// curse) and the Banes (lower stats), items 36-47 of the "D" table (category 11); and Speed Charms
// (item 56: on Kite, usable anywhere in a field or dungeon, a test item for UI mods' input.use_item);
// and the tools (category 13: the Fortune Wire, the Sprite Ocarina, the Fairy's Orb), for tools in
// game.actions and input.use_item (issue 2, request 58).
// Topped up to kCount each once The World is loaded. (--debug-strong: port/game/debug_tools.cpp.)
#include "portability.h"
#include "source/mother.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/world_man.h"
#include "source/spcchar.h"
#include "source/party.h"
#include "source/enemy.h"
#include "source/enetable.h"
#include "stdlib.h"

extern "C" void ps2_log(const char* fmt, ...);

namespace {

const int kCategory = 11;
const int kFirst = 36, kLast = 47;
const int kSpeedCharm = 56;
const int kCount = 5;

bool enabled()
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_DEBUG_ITEMS");
        on = e && *e && *e != '0';
    }
    return on != 0;
}

} // namespace

// Game thread, each buffer swap (port/ps2/libgraph.cpp).
void game_debug_items_poll() // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_debug_items_poll)
{
    static bool given;
    if (given || !enabled() || !saveData || !game || game->area < 0 || game->area > 2 || !ccGetCharParam(0)) {
        return;
    }
    given = true;
    for (int id = kFirst; id <= kLast + 1; id++) {
        int item = id <= kLast ? id : kSpeedCharm;
        int have = saveData->GetItemNum(0, kCategory, item);
        if (have < kCount) {
            saveData->AddItem(0, kCategory, item, kCount - have);
        }
    }
    for (int tool = 0; tool <= 2; tool++) {
        int have = saveData->GetItemNum(0, 13, tool);
        if (have < kCount) {
            saveData->AddItem(0, 13, tool, kCount - have);
        }
    }
    ps2_log("[debug] --debug-items: Kite carries %d of each condition card and Bane, Speed Charms and tools", kCount);
}
