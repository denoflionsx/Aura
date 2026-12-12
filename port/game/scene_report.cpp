#include "pc_memory.h"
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
int PC_BodyId();           // body.cpp
int PC_NetMemberPeerOf(ccChar* c); // net_members.cpp
int PC_StoryProgress(unsigned long long* mask); // net_story.cpp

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
    if (saveData) {
        unsigned long long mask = 0;
        o.add("Story: main script group %d; body %d\n", PC_StoryProgress(&mask), PC_BodyId());
    }
    int members = ccPartyManager.num;
    o.add("Party: %d\n", members);
    for (int i = 0; i < members && i < 3; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        int id = ccPartyManager.memberID[i];
        const char* name = c && c->base && c->base->name ? c->base->name : "?";
        int peer = c ? PC_NetMemberPeerOf(c) : -1;
        if (c) {
            o.add("  %d. %s (id %d%s) HP %d/%d SP %d/%d at %.0f %.0f %.0f\n", i, name, id, peer >= 0 ? ", another player's" : "", c->HP, c->maxHP,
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
    for (ccStream* s = ccscRoot; s && streams < 4096 && PC_In_EE_RAM(s, sizeof(*s)); s = s->next) {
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
