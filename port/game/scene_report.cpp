// The overlay's performance report (Copy report, F3): where Kite is and what the scene holds, as
// text, so a report of a slow or broken spot says which spot. Read from the overlay's thread while
// the game runs: a snapshot of plain fields (pointers checked), good enough for a report.
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/spcchar.h"
#include "source/common.h"
#include "source/world_man.h"
#include "source/event.h"
#include "source/ccSaveData.h"
#include "system/libccs.h"
#include "string.h"
#include "stdio.h"
#include "stdarg.h"

extern ccStream* ccscRoot; // system/libccs.cpp
extern "C" unsigned char* imoq_ee_ram(void); // the runtime (game_hooks.h)
extern "C" unsigned int imoq_ee_ram_size(void);

namespace {

struct Out {
    char* buf;
    int size, n;
    void add(const char* fmt, ...)
    {
        if (n >= size - 1) {
            return;
        }
        va_list ap;
        va_start(ap, fmt);
        int k = vsnprintf(buf + n, size - n, fmt, ap);
        va_end(ap);
        n += k < 0 ? 0 : k;
        if (n > size - 1) {
            n = size - 1;
        }
    }
};

// Whether p (an object of the game's heap) lies in EE RAM.
bool in_game_memory(const void* p)
{
    const unsigned char* ram = imoq_ee_ram();
    const unsigned char* b = (const unsigned char*)p;
    return ram && b >= ram && b + sizeof(ccStream) <= ram + imoq_ee_ram_size();
}

const char* word(int id)
{
    if (!worldman || id < 0) {
        return "?";
    }
    WORDPARAM* w = worldman->GetWordParamPtr(id);
    return w && w->word ? w->word : "?";
}

} // namespace

int game_scene_report(char* buf, int size)
{
    if (!buf || size <= 0) {
        return 0;
    }
    Out o = { buf, size, 0 };
    buf[0] = 0;
    if (!game) {
        o.add("Scene: the game hasn't started a scene yet\n");
        return o.n;
    }
    static const char* const kArea[] = { "town", "field", "dungeon" };
    const char* area = game->area >= 0 && game->area <= 2 ? kArea[game->area] : "out of The World (title, desktop or a menu)";
    o.add("Scene: %s; server %d, town %d, field %d, dungeon %d, floor %d, room %d%s\n", area, game->server, game->town, game->field, game->dungeon,
        game->floor, game->block, game->inBattle ? "; in battle" : "");
    if (worldman && game->area >= 1 && game->area <= 2) {
        o.add("Field: keywords %s %s %s (%d %d %d), event area %d, field seed %u, field type %d\n", word(worldman->A), word(worldman->B),
            word(worldman->C), worldman->A, worldman->B, worldman->C, worldman->eventAreaNumber, worldman->fieldSeed, worldman->fieldtype);
    }
    if (eventMng && eventMng->puppetShow) {
        o.add("An event is playing (a cutscene or a scripted scene)\n");
    }
    int members = ccPartyManager.num;
    o.add("Party: %d\n", members);
    for (int i = 0; i < members && i < 3; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        int id = ccPartyManager.memberID[i];
        const char* name = c && c->base && c->base->name ? c->base->name : "?";
        if (c) {
            o.add("  %d. %s (id %d) HP %d/%d SP %d/%d at %.0f %.0f %.0f\n", i, name, id, c->HP, c->maxHP,
                c->SP, c->maxSP, c->pos[0], c->pos[1], c->pos[2]);
            if (c->ccsc) {
                o.add("     body file %s\n", c->ccsc->ccsName);
            }
        }
        else {
            o.add("  %d. id %d, no character in the scene\n", i, id);
        }
    }
    // The scene's loaded files: what's being drawn from (a heavy spot shows here).
    // (Walked from the overlay's thread as the game may load or free one: every link checked to be
    // in the game's memory, and the walk bounded.)
    int streams = 0, listed = 0;
    char names[80][32];
    for (ccStream* s = ccscRoot; s && in_game_memory(s) && streams < 4096; s = s->next) {
        if (listed < 80) {
            memcpy(names[listed], s->ccsName, 31);
            names[listed][31] = 0;
            listed++;
        }
        streams++;
    }
    o.add("Loaded files: %d:", streams);
    for (int i = 0; i < listed; i++) {
        o.add(" %s", names[i]);
    }
    o.add(streams > listed ? " ...\n" : "\n");
    return o.n;
}
