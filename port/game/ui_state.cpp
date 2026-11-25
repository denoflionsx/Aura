// UI mods' snapshot of the game (port/ps2/ui_state.h, docs/ui-mods.md milestone 3), filled on the
// game's thread at a buffer swap, between its frames, from what the game itself shows: the party
// (Kite first), Kite's target and the enemies near him, the place, the battle, and Kite's items.
// Read as the menus read them (menu.cpp: GetHP, base->level, base->gold, saveData's item lists).
#include "portability.h" // decomp headers use its macros in inline code
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/sdmng.h"
#include "string.h"
#include "math.h"

#include "../ps2/ui_state.h"
#include "source/skilltbl.h"

int PC_MenuFaceRow(int num); // menu.cpp: the face panel's portrait for party slot num

namespace {

void copy_name(char* dst, const char* src)
{
    int i = 0;
    for (; src && src[i] && i < 39; i++) {
        unsigned char c = (unsigned char)src[i];
        dst[i] = c >= 0x20 && c < 0x7f ? (char)c : '?'; // (the game's text: printable ASCII here)
    }
    dst[i] = 0;
}

void fill_char(imoq_ui_char* o, ccChar* c, ccChar* kite)
{
    if (!c || !c->base) {
        return;
    }
    o->present = 1;
    o->face = -1;
    o->key = imoq_ui_key(c);
    // The skill it's acting out (skill.cpp: _ccSkillRequest sets skillID and skillStatus 1, or 9 for
    // an item; player.cpp turns 1 into 2 as the action starts; the skill's end clears both).
    o->acting_id = 0;
    if (c->skillID > 1 && c->skillID < 304 && (c->skillStatus & 3)) {
        o->acting_id = (short)c->skillID;
        o->acting_state = (c->skillStatus & 2) ? 2 : 1;
        o->acting_item = (c->skillStatus & 8) ? 1 : 0;
        copy_name(o->acting_name, skillTbl[c->skillID].name);
    }
    copy_name(o->name, c->base->name);
    o->id = c->base->id;
    o->type = c->base->type;
    o->level = c->base->level;
    o->job = -1;
    o->hp = c->GetHP();
    o->hp_max = c->GetMaxHP();
    o->sp = c->GetSP();
    o->sp_max = c->GetMaxSP();
    for (int k = 0; k < 3; k++) {
        o->pos[k] = c->pos[k];
        o->dir[k] = c->dirc[k];
    }
    if (kite && kite != c) {
        float dx = c->pos[0] - kite->pos[0], dy = c->pos[1] - kite->pos[1], dz = c->pos[2] - kite->pos[2];
        o->distance = sqrtf(dx * dx + dy * dy + dz * dz);
    }
    const signed short* cond = &c->condition.dead; // (ccCondition: sixteen shorts, then the speed's value)
    for (int k = 0; k < IMOQ_UI_CONDITIONS; k++) {
        o->cond[k] = cond[k];
    }
    o->speed_value = c->condition.speedValue;
    o->targeted = c == cmndTarget;
}

} // namespace

void game_ui_state(imoq_ui_state* s)
{
    if (!game || !saveData) {
        return;
    }
    s->valid = 1;
    s->status = game->status;
    s->area = game->area;
    s->server = game->server;
    s->town = game->town;
    s->field = game->field;
    s->dungeon = game->dungeon;
    s->floor = game->floor;
    s->block = game->block;
    s->area_level = game->areaLevel;
    s->paused = game->pauseFlag;
    s->in_battle = game->inBattle;
    const signed short* assign = &saveData->assignPADaction; // (eleven shorts in a row, to assignPADcamMode)
    for (int k = 0; k < IMOQ_UI_PAD_ACTIONS; k++) {
        s->pad_assign[k] = (unsigned short)assign[k];
    }
    ccChar* kite = ccPartyManager.memberChar[0];
    for (int i = 0; i < IMOQ_UI_PARTY; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        if (!c) {
            continue;
        }
        fill_char(&s->party[i], c, kite);
        int id = ccPartyManager.memberID[i];
        if (id >= 0 && id < 18) {
            s->party[i].id = id;
            s->party[i].job = saveData->spcParam[id].job;
        }
        s->party[i].face = PC_MenuFaceRow(i); // (players in a party too, online: their body's face)
    }
    if (kite) {
        copy_name(s->party[0].name, PlName()); // (the player's own name, not the cast's)
        s->party[0].gold = kite->base ? kite->base->gold : 0;
    }
    if (cmndTarget && ccCheckTarget(cmndTarget)) {
        fill_char(&s->target, cmndTarget, kite);
    }
    int n = 0;
    for (ccChar* e = cmndEneRoot; e && n < IMOQ_UI_ENEMIES; e = e->cmndLink) {
        if (e->base && e->GetMaxHP() > 0) {
            fill_char(&s->enemies[n++], e, kite);
        }
    }
    s->enemy_count = n;
    int items = 0;
    if (kite && kite->base) {
        ccItemList* il = saveData->GetItemList(kite->base->id);
        for (int i = 0; il && i < 40 && items < IMOQ_UI_ITEMS; il++, i++) {
            if (il->category >= 0 && il->id >= 0 && il->num > 0) {
                imoq_ui_item* it = &s->items[items++];
                it->category = il->category;
                it->id = il->id;
                it->count = il->num;
                copy_name(it->name, ccGetItemName(il));
            }
        }
    }
    s->item_count = items;
}
