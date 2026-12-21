// UI mods' snapshot of the game (port/ps2/ui_state.h, docs/ui-mods.md milestone 3), filled on the
// game's thread at a buffer swap, between its frames, from what the game itself shows: the party
// (Kite first), Kite's target and the enemies near him, the place, the battle, and Kite's items.
// Read as the menus read them (menu.cpp: GetHP, base->level, base->gold, saveData's item lists).
#include "pc_language.h"
#include "pc_frames.h"
#include "portability.h" // decomp headers use its macros in inline code
#include "source/constants.h"
#include "source/itemtbl.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/menumsg.h"
#include "source/player.h"
#include "source/sdmng.h"
#include "string.h"
#include "math.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "../ps2/ui_state.h"
#include "pc_input.h"
#include "source/skilltbl.h"
#include "source/enemy.h"
#include "source/enetable.h"
#include "source/boss.h"

ccChar* PC_SortRoot(); // below: the sorted target list, or null while out of date
int PC_UiPersonalReady();     // ui_actions.cpp: the Personal menu could open now
const char* PC_UiGateOutCheck(int log_out); // menu.cpp: Gate Out (Log Out) could be done here
int PC_UiAreaBattleLevel(); // menu.cpp: the Area Info page's Battle Level
int PC_UiMemberListed(int id); // menu.cpp: on the Member Address list
int PC_UiMemberCallable(int id); // ... would come now
#include "source/calc.h"
#include "source/dtmenu.h"
#include "source/menu.h"
#include "source/useitem.h"
#include "source/world_man.h"
#include "source/stream.h"
#include "source/event.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/font.h"
#include "source/message.h"
#include "source/ccSaveData.h"

static_assert(IMOQ_UI_STORAGE == imoq::kSharedStorageSlots && IMOQ_UI_MEMBERS == imoq::kTotalCharacterCount);
void PC_QuestsPoll();       // quests.cpp: game.quests, while a mod reads it
int PC_MenuFaceRow(int num); // menu.cpp: the face panel's portrait for party slot num
int PC_UiBoxFind(int* code); // menu.cpp: a full bag at a box: the find, while the game asks
int PC_UiTradeFill(int* stage, ccChar** partner, int* codes, int* counts, int* worths, int (*needs)[3][2], int* fixed); // menu.cpp: game.trade
int PC_UiTradeWorth(int code); // menu.cpp: one of Kite's items' worth to the trade's partner
int PC_UiTraderOffers(int npc, int* codes, int* counts, int* worths, int (*needs)[3][2], int* affordable, int* fixed); // menu.cpp: what a town NPC offers now
int PC_UiTutorialStep(int* button, int* row, int* page); // port/game/ui_actions.cpp: the tutorial's step
extern "C" int imoq_mc_card_info(int port, int* free_kb); // port/ps2/libmc.cpp
int PC_UiGruntyFill(ccChar** who, short* growth, int* foods, int* counts, short (*effects)[6]); // menu.cpp: game.grunty
int PC_MenuParent(int t);    // menu.cpp: the menu menu t came from
int PC_ShopItems(int* out, int* kind); // menu.cpp: the open shop's items
void PC_UiMapFill(imoq_ui_state* s);   // port/game/ui_map.cpp: the minimap

namespace {

// The game's text: printable ASCII, and the language's own letters as UTF-8.
void copy_name(char* dst, const char* src, int size)
{
    int o = 0;
    for (int i = 0; src && src[i] && o < size - 1; i++) {
        unsigned char c = (unsigned char)src[i];
        char u[3];
        if (int n = PC_AccentUtf8(src + i, u)) {
            if (o + n >= size) {
                break;
            }
            memcpy(dst + o, u, n);
            o += n;
            continue;
        }
        dst[o++] = c >= 0x20 && c < 0x7f ? (char)c : '?';
    }
    dst[o] = 0;
}

void copy_name(char* dst, const char* src)
{
    copy_name(dst, src, 40);
}

} // namespace

void PC_UiCopyName(char* dst, const char* src, int size) { copy_name(dst, src, size); }

namespace {

// Each condition's length as applied (for conditions_total): its time left when it came on or
// was put on again (rose), kept per character while the snapshot runs. A few dozen characters.
struct CondTrack {
    unsigned key;
    short last[IMOQ_UI_CONDITIONS], total[IMOQ_UI_CONDITIONS];
    short stat_last[16], stat_total[16]; // (the same for stat changes)
    unsigned seen; // the snapshot it was last filled in
};
CondTrack g_cond_track[48];
unsigned g_cond_pass;

void cond_totals(ccChar* c, imoq_ui_char* o)
{
    unsigned key = imoq_ui_key(c);
    CondTrack* t = 0;
    CondTrack* oldest = &g_cond_track[0];
    for (int i = 0; i < 48 && !t; i++) {
        if (g_cond_track[i].key == key) {
            t = &g_cond_track[i];
        }
        else if (g_cond_track[i].seen < oldest->seen) {
            oldest = &g_cond_track[i];
        }
    }
    if (!t) {
        t = oldest;
        memset(t, 0, sizeof *t);
        t->key = key;
    }
    t->seen = g_cond_pass;
    for (int k = 0; k < IMOQ_UI_CONDITIONS; k++) {
        short now = o->cond[k];
        if (now <= 0) {
            t->total[k] = 0;
        }
        else if (now > t->last[k] || !t->total[k]) {
            t->total[k] = now; // (on, or on again: its length is what it has now)
        }
        t->last[k] = now;
        o->cond_total[k] = t->total[k];
    }
    for (int k = 0; k < 16; k++) {
        short now = o->stat_change[k] ? o->stat_time[k] : 0;
        if (now <= 0) {
            t->stat_total[k] = 0;
        }
        else if (now > t->stat_last[k] || !t->stat_total[k]) {
            t->stat_total[k] = now;
        }
        t->stat_last[k] = now;
        o->stat_total[k] = t->stat_total[k];
    }
}

// Its stat raises and lowerings (ccChar::ConditionTimeCount counts their time down; skill.cpp
// and the field's objects set them): the temp stats and their time left, by its kind.
void stat_changes(ccChar* c, imoq_ui_char* o)
{
    memset(o->stat_change, 0, sizeof o->stat_change);
    memset(o->stat_time, 0, sizeof o->stat_time);
    if (!c->personality || !c->base) {
        return;
    }
    unsigned t = c->base->type;
    ccCharParamElement* temp = 0;
    ccCharParamElement* time = 0;
    if (t & 7) {
        temp = &((ccSpcParam*)c->personality)->temp;
        time = &((ccSpcParam*)c->personality)->time;
    }
    else if (t & 0x60) {
        temp = &((ccEnemyParam*)c->personality)->temp;
        time = &((ccEnemyParam*)c->personality)->time;
    }
    else if (t & 0x80) {
        temp = &((ccBossParam*)c->personality)->temp;
        time = &((ccBossParam*)c->personality)->time;
    }
    else {
        return;
    }
    const signed short* v = &temp->battleAbility.pAtk; // (sixteen shorts: battleAbility, attribute, tolerance)
    const signed short* left = &time->battleAbility.pAtk;
    for (int k = 0; k < 16; k++) {
        if (v[k] && left[k] > 0) {
            o->stat_change[k] = v[k];
            o->stat_time[k] = left[k];
        }
    }
}

// An id as the snapshot gives one (fill_char; the party's are their cast member's).
short char_id(ccChar* c)
{
    for (int i = 0; i < 3; i++) {
        if (c == ccPartyManager.memberChar[i] && ccPartyManager.memberID[i] >= 0 && ccPartyManager.memberID[i] < imoq::kTotalCharacterCount) {
            return (short)ccPartyManager.memberID[i];
        }
    }
    return c && c->base ? (short)c->base->id : 0;
}

ccChar* g_crit; // the target of the last critical hit (its number is next)
ccChar* g_elem; // the target of the last Elemental Hit (its number is next), and the element
int g_elem_kind;

// A word's text (the Chaos Gate's), from its id.
void word_text(char* dst, int id)
{
    dst[0] = 0;
    if (id < 0 || id >= 480 || !(saveData->wordList[id / 32] & (1 << (id % 32)))) {
        return; // (only known words are looked up: GetWordParamPtr has no answer for others)
    }
    WORDPARAM* w = worldman->GetWordParamPtr(id);
    if (w && w->word) {
        char t[40];
        copy_name(t, w->word);
        memcpy(dst, t, 23);
        dst[23] = 0;
    }
}

void short_text(char* dst, const char* src)
{
    char t[40];
    copy_name(t, src);
    memcpy(dst, t, 23);
    dst[23] = 0;
}

void message_utf8(char* out, int cap, const char* m, int count); // below
constexpr int kGateNotes = 133; // gateWordListMsg's length (menumsg_text.inc): by event area

// The Chaos Gate's lists (menu.cpp GtNewMenu, GtRecordMenu, GtListMenu).
// A word's gate STATUS rows (bit n: Field Type, Dungeon, Weather, Ground Level, Structures, Area
// Level, Monsters, Items, Magic Portals: its parameter isn't 0xFF) and its priority.
unsigned short word_marks(int id, short* pri)
{
    WORDPARAM* w = worldman->GetWordParamPtr(id);
    int v[9] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    if (w) {
        v[0] = w->fieldType, v[1] = w->dungeonSize, v[2] = w->weather, v[3] = w->ground, v[4] = w->object;
        v[5] = w->areaLevel, v[6] = w->enemyOfs, v[7] = w->itemOfs, v[8] = w->circleOfs;
    }
    unsigned short marks = 0;
    for (int r = 0; r < 9; r++) {
        if (v[r] != 0xFF) {
            marks |= (unsigned short)(1u << r);
        }
    }
    *pri = (short)(w ? w->pri : 0);
    return marks;
}

void fill_gate(imoq_ui_state* s)
{
    int server = game->server;
    s->gate_server = (short)server;
    for (int id = 0; id < 480 && s->gate_word_count < 200; id++) {
        if (!(saveData->wordList[id / 32] & (1 << (id % 32)))) {
            continue;
        }
        WORDPARAM* w = worldman->GetWordParamPtr(id);
        if (!w || !w->word) {
            continue;
        }
        int k = s->gate_word_count++;
        s->gate_words[k].id = (short)id;
        s->gate_words[k].column = (short)worldman->GetWordParamPart(id);
        short_text(s->gate_words[k].text, w->word);
    }
    for (int id = 0; id < 480; id++) { // (the gate's STATUS: menu.cpp GtNewMenuDisp's marks)
        s->gate_word_marks[id] = word_marks(id, &s->gate_word_pri[id]);
    }
    s->gate_towns = 0;
    if (eventMng->CheckOperate(16, 0)) { // (Other Servers' list: menu.cpp GtTownMenu)
        s->gate_towns = (short)(saveData->townMoveFlag & 31 & ~(game->town >= 0 ? 1 << game->town : 0));
    }
    if (server < 0 || server >= 5) {
        return;
    }
    for (int k = 0; k < 20; k++) {
        int v = saveData->gateRecord[server][k];
        if (v < 0) {
            continue;
        }
        int n = s->gate_record_count++;
        word_text(s->gate_records[n][0], v / 1000000);
        word_text(s->gate_records[n][1], (v / 1000) % 1000);
        word_text(s->gate_records[n][2], v % 1000);
        s->gate_record_ids[n][0] = (short)(v / 1000000);
        s->gate_record_ids[n][1] = (short)((v / 1000) % 1000);
        s->gate_record_ids[n][2] = (short)(v % 1000);
    }
    for (int k = 0; k < 64; k++) {
        int a = saveData->gateOrderList[server][k];
        EVENTAREA_INFO* e = a >= 0 ? worldman->GetEventAreaInfo(a) : 0;
        if (!e) {
            continue;
        }
        int n = s->gate_event_count++;
        short_text(s->gate_events[n][0], e->wordA);
        short_text(s->gate_events[n][1], e->wordB);
        short_text(s->gate_events[n][2], e->wordC);
        s->gate_event_ids[n][0] = (short)worldman->GetWordParamID(e->wordA);
        s->gate_event_ids[n][1] = (short)worldman->GetWordParamID(e->wordB);
        s->gate_event_ids[n][2] = (short)worldman->GetWordParamID(e->wordC);
        // (its help, three lines in a row, as one sentence; the table's first 13 are place holders)
        char* note = s->gate_event_notes[n];
        note[0] = 0;
        const char* line = a >= 13 && a < kGateNotes ? gateWordListMsg[a] : 0;
        for (int l = 0, at = 0; line && l < 3 && *line; l++, line += strlen(line) + 1) {
            if (at && note[at - 1] != ' ' && at < (int)sizeof s->gate_event_notes[n] - 1) {
                note[at++] = ' ';
            }
            message_utf8(note + at, (int)sizeof s->gate_event_notes[n] - at, line, -1);
            at += (int)strlen(note + at);
        }
    }
}

// fill_gate through a copy kept while what it reads is unchanged: the word table's lookups are
// linear, 480 ids of them, about three quarters of the snapshot's cost each frame the gate is open.
void fill_gate_cached(imoq_ui_state* s)
{
    struct Key {
        const void* world;
        int server, operate, town;
        short town_move;
        int words[sizeof saveData->wordList / sizeof(int)];
        int records[20];
        short orders[64];
    };
    static Key last;
    static bool have;
    static std::vector<uint8_t> copy;
    Key k;
    std::memset(&k, 0, sizeof k); // (padding included: compared whole)
    k.world = worldman;
    k.server = game->server;
    k.operate = eventMng->CheckOperate(16, 0) ? 1 : 0;
    k.town = game->town;
    k.town_move = saveData->townMoveFlag;
    std::memcpy(k.words, saveData->wordList, sizeof k.words);
    if (k.server >= 0 && k.server < 5) {
        std::memcpy(k.records, saveData->gateRecord[k.server], sizeof k.records);
        std::memcpy(k.orders, saveData->gateOrderList[k.server], sizeof k.orders);
    }
    constexpr size_t from = offsetof(imoq_ui_state, gate_server);
    constexpr size_t to = offsetof(imoq_ui_state, gate_word_marks) + sizeof(imoq_ui_state::gate_word_marks);
    auto* bytes = reinterpret_cast<uint8_t*>(s);
    if (have && std::memcmp(&k, &last, sizeof k) == 0) {
        std::memcpy(bytes + from, copy.data(), to - from);
        return;
    }
    fill_gate(s);
    copy.assign(bytes + from, bytes + to);
    std::memcpy(&last, &k, sizeof k); // (with its padding)
    have = true;
}

} // namespace

// The Fortune Wire's targets (tool 13:0), nearest first, as the item menu lists them (menu.cpp:
// the sorted command list, within 7000, a treasure's type, on the screen): how many.
int PC_UiToolTargets(ccChar** out, int max)
{
    int n = 0;
    for (ccChar* c = PC_SortRoot(); c && n < max; c = c->GetCmndSort()) {
        if (c->base && c->cmndDist <= 7000.0f && (c->base->type & 0x28000)) {
            sceVu0FVECTOR pos;
            sceVu0CopyVector(pos, c->pos);
            if (ccCheckCameraDeg(pos, 0x1400)) {
                out[n++] = c;
            }
        }
    }
    return n;
}

// Why the Sprite Ocarina (tool 13:1) can't be used now, as the item menu greys it, or null.
const char* PC_UiOcarinaRefusal()
{
    if (!game || game->area != 2 || !worldman || worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9) {
        return "only in a dungeon";
    }
    if (game->inBattle) {
        return "not in battle";
    }
    if (!eventMng || !eventMng->CheckOperate(14, 1)) {
        return "not now";
    }
    return 0;
}

namespace {

bool listed(ccChar* c, ccChar* root)
{
    for (ccChar* t = root; t; t = t->GetCmndLink()) {
        if (t == c) {
            return true;
        }
    }
    return false;
}

} // namespace

// The game's sorted target list (cmndSortRoot), or null while it is out of date. The game control
// thread rebuilds it each game update from the party, enemy and object lists (gamectrl.cpp
// ccSortCmnd); a character deleted after that leaves those lists (ccDeleteCmnd, in ~ccChar) but
// stays in the sorted chain, freed, until the next rebuild. The game reads the chain only right
// after the rebuild; the port's readers (the UI mods' snapshot at every buffer swap, between game
// updates with the dynamic timestep) go through this, which checks each entry is still in one of
// those lists, comparing pointers only, before following it (issue #5: a Fortune Wire's disarmed
// Risky Treasure, then GetType on the freed box).
ccChar* PC_SortRoot()
{
    for (ccChar* c = cmndSortRoot; c; c = c->GetCmndSort()) {
        if (!listed(c, cmndPcRoot) && !listed(c, cmndEneRoot) && !listed(c, cmndObjRoot)) {
            return 0;
        }
    }
    return cmndSortRoot;
}

namespace {

// The skill menu's "something to use it on" (useitem.cpp ccCheckSkillUseful), which walks the
// sorted target list: on a frame where that list is out of date (PC_SortRoot), each skill keeps
// its last answer.
unsigned g_list_pass = ~0u;
bool g_list_ok;
unsigned char g_skill_useful[304];

bool skill_useful(int sid)
{
    if (sid <= 0 || sid >= 304) {
        return false;
    }
    if (g_list_pass != g_cond_pass) {
        g_list_pass = g_cond_pass;
        g_list_ok = !cmndSortRoot || PC_SortRoot();
    }
    if (g_list_ok) {
        g_skill_useful[sid] = ccCheckSkillUseful(sid) ? 1 : 0;
    }
    return g_skill_useful[sid] != 0;
}

// Whether the item menu would let Kite use this item now (menu.cpp ItemMenu's greying:
// ccCheckItemUseful, not in a town but for books, and a target for the ones that need one: the
// Fortune Wire a treasure in reach, the Sprite Ocarina a dungeon).
bool item_usable(int ca, int id)
{
    int u = ccCheckItemUseful(ca, id);
    if (!u || (!game->area && ca != 12)) {
        return false;
    }
    if (ca == 13 && id == 0) {
        ccChar* t[1];
        return PC_UiToolTargets(t, 1) > 0;
    }
    if (ca == 13 && id == 1) {
        return PC_UiOcarinaRefusal() == 0;
    }
    if (u == 1 && !(ca == 10 && id >= 18)) {
        ccItemParam* ip = ccGetItemParam((ca << 16) | (id & 0xFFFF));
        return ip && skill_useful(ip->skillID);
    }
    return true;
}

// The Key Items page's greying (menu.cpp ImportantItemMenuDisp): whether it would let Kite use one now.
bool key_item_usable(int ca, int id)
{
    int useful = ccCheckItemUseful(ca, id);
    if (!useful) {
        return false;
    }
    if (game->area == 0 && ca != 12 && (ca != 15 || !useful)) {
        return false;
    }
    if (useful == 2) {
        if (ca == 15 && id == 49) { // (Grunty Flute: a field, outside battle, not the two fields it can't be)
            if (game->inBattle || game->area != 1 || game->field == 13 || game->field == 67) {
                return false;
            }
        }
        if (ca == 15 && id >= 273 && id < 281 && game->area != 0) {
            return false;
        }
    }
    return true;
}

// Kite's key items, page by page as the Key Items page lists them (SetImportantItemList, by id on
// each page, without touching the menu's own list; the pages as ImportantItemMenu counts them).
void fill_key_items(imoq_ui_state* s)
{
    s->key_item_count = 0;
    if (!ccMenu || !saveData) {
        return;
    }
    std::span<char> keys = saveData->KeyItems();
    const int count = std::min(ccGetItemCount(15), static_cast<int>(keys.size()));
    int pages = !saveData->plcol ? 2 : saveData->parodyFlag ? 3 : 4;
    for (int p = 0; p < pages; p++) {
        for (int id = 0; id < count && s->key_item_count < 96; id++) {
            if (keys[id] <= 0 || ccGetKeyItemPage(id) != p) {
                continue;
            }
            int n = s->key_item_count++;
            s->key_items[n].id = (short)id;
            s->key_items[n].page = (short)p;
            s->key_items[n].count = keys[id];
            s->key_items[n].usable = key_item_usable(15, id) ? 1 : 0;
        }
    }
}

// A party character's status page (menu.cpp StatusMenuDisp, ParameterDisp, LevelDisp, BeffDisp):
// stats as shown (value / 10), added effects, EXP, equipment and skills.
void fill_party_menu(imoq_ui_char* o, ccChar* c, int id, bool kite)
{
    if (id < 0 || id >= imoq::kTotalCharacterCount || !c->personality) {
        return;
    }
    ccSpcParam* p = (ccSpcParam*)c->personality;
    const signed short* e = &p->real.battleAbility.pAtk; // (sixteen shorts: battleAbility, attribute, tolerance)
    for (int k = 0; k < 16; k++) {
        o->stats[k] = (short)(e[k] / 10);
    }
    const signed short* be = &c->condition.drainHP; // (drainHP, drainSP, critical, dying, invincible)
    for (int k = 0; k < 5; k++) {
        o->effects[k] = be[k];
    }
    o->exp = p->base.exp;
    o->equip[0] = p->equipment.weapon;
    o->equip[1] = p->equipment.head;
    o->equip[2] = p->equipment.body;
    o->equip[3] = p->equipment.arm;
    o->equip[4] = p->equipment.leg;
    o->skills_usable = 0;
    for (int k = 0; k < 20; k++) {
        short sid = saveData->skillList[id][k];
        o->skills[k] = sid;
        // The skill menu's greying (menu.cpp SkillMenuDisp): not in a town, the SP, a target to use it on.
        if (kite && sid > 0 && sid < 304 && game->area && skillTbl[sid].cost <= c->GetSP() && skill_useful(sid)) {
            o->skills_usable |= 1u << k;
        }
    }
}

// Protect Break's count left on an enemy (common.cpp: PPcount 300 when its PP fills, down one a
// game update; bosses keep their own), or 0.
short protect_break(ccChar* c)
{
    if (!c->base || !c->personality) {
        return 0;
    }
    if (c->base->type & 0x60) {
        return ((ccEnemyParam*)c->personality)->PPcount > 0 ? ((ccEnemyParam*)c->personality)->PPcount : 0;
    }
    if (c->base->type & 0x80) {
        return ((ccBossParam*)c->personality)->PPcount > 0 ? ((ccBossParam*)c->personality)->PPcount : 0;
    }
    return 0;
}

// Whether the target menu would list c for Data Drain now (menu.cpp: TargetMenu, skill 2): in its
// reach, a kind it takes, up, in view, and in Protect Break.
bool drain_target(ccChar* c)
{
    ccSkillParam* sp = &skillTbl[2];
    if (!c->base || c->condition.dead || (c->base->type & 3) || !(sp->targetType & c->base->type)) {
        return false;
    }
    if (c->cmndDist > sp->triggerRange + c->base->width || !protect_break(c)) {
        return false;
    }
    sceVu0FVECTOR pos;
    sceVu0CopyVector(pos, c->pos);
    return ccCheckCameraDeg(pos, 0x1400) != 0;
}

void fill_char(imoq_ui_char* o, ccChar* c, ccChar* kite)
{
    if (!c || !c->base) {
        return;
    }
    o->present = 1;
    o->face = -1;
    o->head = -1;
    for (int k = 0; k < 5; k++) {
        o->equip[k] = -1;
    }
    for (int k = 0; k < 20; k++) {
        o->skills[k] = -1;
    }
    o->key = imoq_ui_key(c);
    // The skill it's acting out (skill.cpp: _ccSkillRequest sets skillID and skillStatus 1, or 9 for
    // an item; player.cpp turns 1 into 2 as the action starts; the skill's end clears both).
    o->acting_id = 0;
    if (c->skillID > 1 && c->skillID < 304 && (c->skillStatus & 3)) {
        o->acting_id = (short)c->skillID;
        o->acting_state = (c->skillStatus & 2) ? 2 : 1;
        o->acting_item = (c->skillStatus & 8) ? 1 : 0;
        char nm[40];
        copy_name(nm, skillTbl[c->skillID].name);
        memcpy(o->acting_name, nm, sizeof o->acting_name - 1);
        o->acting_name[sizeof o->acting_name - 1] = 0;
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
    stat_changes(c, o);
    cond_totals(c, o);
    o->protect_break = protect_break(c);
    o->drainable = drain_target(c) ? 1 : 0;
    o->targeted = c == cmndTarget;
}

} // namespace

// common.cpp (CalcBattleDamage): a critical hit on t; gamectrl.cpp (ccEntryFlyFontNew): a number
// shown over ch, while its hit is handled (affectType, affectPerson and the skill still its).
// particle.cpp (ccParticleAttributeCritical): the game shows the Elemental Hit popup over t, whose
// element (CheckCharAttribute) the skill's matches; the hit's damage number comes next.
void PC_UiElementalHit(ccChar* t, int element)
{
    g_elem = t;
    g_elem_kind = element;
}

void PC_UiCritical(ccChar* t)
{
    g_crit = t;
}

ccMenuList* PC_MenuListOf(int t); // menu.cpp
int PC_HeadSlot(ccChar* c); // heads.cpp: the heads picture's slot c's head is in, or -1
int PC_MenuSkillRows(short* ids, signed char* pages, signed char* rows, int max); // ... Kite's skills, all pages (4, 81)

// message.cpp: the message window drawn this frame (game.dialog) and its words (request 37).
namespace {
int g_dialog_kind, g_dialog_when;
float g_dialog_box[4];
struct DialogWords {
    short lines, choices, select, waiting;
    char speaker[40];
    char full[4][160], text[4][160];
    char choice[2][80];
} g_dialog_words;
// font.cpp: the field menu's list text, the last made, and the menu it was made in (menu.options).
char g_menu_text[16 * 40];
int g_menu_text_menu = -1;
} // namespace

namespace {

// Puts one character in UTF-8 (cp a code point below 0x10000) if it fits.
void put_cp(char* out, int& n, int cap, unsigned cp)
{
    char b[3];
    int k = 0;
    if (cp < 0x80) {
        b[k++] = (char)cp;
    }
    else if (cp < 0x800) {
        b[k++] = (char)(0xC0 | cp >> 6);
        b[k++] = (char)(0x80 | (cp & 0x3F));
    }
    else {
        b[k++] = (char)(0xE0 | cp >> 12);
        b[k++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[k++] = (char)(0x80 | (cp & 0x3F));
    }
    if (n + k < cap) {
        memcpy(out + n, b, k);
        n += k;
    }
}

// A two-byte Shift-JIS character as the English text uses them (full-width letters, digits,
// punctuation and Greek); 0 for one this doesn't know.
unsigned sjis_cp(unsigned c)
{
    if (c >= 0x824F && c <= 0x8258) return '0' + (c - 0x824F);
    if (c >= 0x8260 && c <= 0x8279) return 'A' + (c - 0x8260);
    if (c >= 0x8281 && c <= 0x829A) return 'a' + (c - 0x8281);
    // Greek (the servers' symbols, Λ Δ Σ Θ Ω, request 47): 24 capitals, then 24 small letters, in
    // Unicode's order without its gap (U+03A2, and the small final sigma U+03C2).
    if (c >= 0x839F && c <= 0x83B6) return 0x0391 + (c - 0x839F) + (c - 0x839F >= 17 ? 1 : 0);
    if (c >= 0x83BF && c <= 0x83D6) return 0x03B1 + (c - 0x83BF) + (c - 0x83BF >= 17 ? 1 : 0);
    switch (c) {
    case 0x8140: return ' ';
    case 0x8141: return 0x3001;
    case 0x8142: return 0x3002;
    case 0x8143: return ',';
    case 0x8144: return '.';
    case 0x8145: return 0x30FB;
    case 0x8146: return ':';
    case 0x8147: return ';';
    case 0x8148: return '?';
    case 0x8149: return '!';
    case 0x815B: return 0x30FC;
    case 0x815C: case 0x815D: return 0x2015;
    case 0x815E: return '/';
    case 0x8160: return '~';
    case 0x8163: return 0x2026;
    case 0x8165: return 0x2018;
    case 0x8166: return 0x2019;
    case 0x8167: return 0x201C;
    case 0x8168: return 0x201D;
    case 0x8169: return '(';
    case 0x816A: return ')';
    case 0x816D: return '[';
    case 0x816E: return ']';
    case 0x8175: return 0x300C;
    case 0x8176: return 0x300D;
    case 0x817B: return '+';
    case 0x817C: return '-';
    case 0x817E: return 0x00D7;
    case 0x8181: return '=';
    case 0x8183: return '<';
    case 0x8184: return '>';
    case 0x8190: return '$';
    case 0x8193: return '%';
    case 0x8194: return '#';
    case 0x8195: return '&';
    case 0x8196: return '*';
    case 0x8197: return '@';
    case 0x819A: return 0x2605;
    case 0x819B: return 0x25CB;
    case 0x819C: return 0x25CF;
    case 0x81A0: return 0x25A1;
    case 0x81A1: return 0x25A0;
    case 0x81A2: return 0x25B3;
    case 0x81A3: return 0x25B2;
    case 0x81A8: return 0x2192;
    case 0x81A9: return 0x2190;
    case 0x81AA: return 0x2191;
    case 0x81AB: return 0x2193;
    case 0x81F4: return 0x266A;
    }
    return 0;
}

// The game's message text (font.cpp's codes: #0 Kite's name, #1 the player's own, #X a colour, %%
// and %# a % and a #, %X a mark) as UTF-8: its first count characters as the window counts them
// (ccKanjiStrlen), or all (count < 0).
void message_utf8(char* out, int cap, const char* m, int count)
{
    int n = 0, i = 0;
    while (m && *m && (count < 0 || i < count)) {
        unsigned char c = (unsigned char)*m;
        if (c == '#') {
            if (!m[1]) {
                break;
            }
            if (m[1] == '0' || m[1] == '1') {
                const char* name = m[1] == '0' ? PlName() : PlRealName();
                for (; name && *name && (count < 0 || i < count); name++, i++) {
                    unsigned char d = (unsigned char)*name;
                    put_cp(out, n, cap, d >= 0x20 && d < 0x7f ? d : '?');
                }
            }
            m += 2;
        }
        else if (c == '%') {
            if (!m[1]) {
                break;
            }
            if (m[1] == '%' || m[1] == '#') {
                put_cp(out, n, cap, (unsigned char)m[1]);
                i++;
            }
            m += 2;
        }
        else if (c >= 0x20 && c < 0x80) {
            put_cp(out, n, cap, c);
            m++;
            i++;
        }
        else if (PC_IsAccent(m)) {
            put_cp(out, n, cap, PC_AccentCodepoint(c));
            m++;
            i++;
        }
        else if (((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) && m[1]) {
            unsigned cp = sjis_cp(c << 8 | (unsigned char)m[1]);
            put_cp(out, n, cap, cp ? cp : '?');
            m += 2;
            i++;
        }
        else {
            m++;
        }
    }
    out[n] = 0;
}

unsigned g_bubble_serial[4], g_bubble_next;
float g_bubble_box[4][4];
int g_bubble_when[4];

} // namespace

void PC_UiBubbleOpened(int slot)
{
    if (slot >= 0 && slot < 4) {
        g_bubble_serial[slot] = ++g_bubble_next;
    }
}

// NameEntry.cpp: the registration screen, each frame it runs (game.name_entry, request 43).
namespace {
struct NameEntryShown {
    int when;
    short stage, waiting, field, selected, max_user, max_char, lines;
    char msg[3][64];
    char user[24], chr[24];
} g_name_entry;
} // namespace

void PC_UiNameEntryShown(int stage, int waiting, int field, int selected, int max_user, int max_char, const char* const* lines, int nlines,
    const char* user, int user_len, const char* chr, int chr_len)
{
    NameEntryShown& n = g_name_entry;
    n.when = gSwapCount.load() + 1;
    n.stage = (short)stage;
    n.waiting = (short)waiting;
    n.field = (short)field;
    n.selected = (short)selected;
    n.max_user = (short)max_user;
    n.max_char = (short)max_char;
    n.lines = 0;
    for (int i = 0; i < nlines && n.lines < 3; i++) {
        message_utf8(n.msg[n.lines], sizeof n.msg[0], lines[i], -1);
        if (n.msg[n.lines][0]) {
            n.lines++;
        }
    }
    message_utf8(n.user, sizeof n.user, user, user_len);
    message_utf8(n.chr, sizeof n.chr, chr, chr_len);
    char* names[2] = { n.user, n.chr };
    for (char* t : names) { // (the padding the screen fills a name with)
        for (int k = (int)strlen(t); k > 0 && t[k - 1] == '_'; k--) {
            t[k - 1] = 0;
        }
    }
}

void PC_UiBubbleBox(int slot, const float* box)
{
    if (slot >= 0 && slot < 4) {
        memcpy(g_bubble_box[slot], box, sizeof g_bubble_box[slot]);
        g_bubble_when[slot] = gSwapCount.load() + 1;
    }
}

void PC_UiDialogShown(ccMessage* m, const float* box, int narration)
{
    int question = m->cursol == 4 || (unsigned char)m->msg.emode == 3;
    g_dialog_kind = m->cursol == 4 ? 3 : narration ? 4 : m->type == 6 ? 2 : 1;
    g_dialog_when = gSwapCount.load() + 1;
    if (box) {
        memcpy(g_dialog_box, box, sizeof g_dialog_box);
    }
    else {
        memset(g_dialog_box, 0, sizeof g_dialog_box); // (game.dialog: no x/y/w/h)
    }
    DialogWords& w = g_dialog_words;
    memset(&w, 0, sizeof w);
    w.waiting = m->cursol != 0;
    if (m->type == 5) {
        // A character's message: line 0 the name (in its own box), 1-3 the text; a question's
        // choices on lines 2 and 3.
        if (m->msg.str[0]) {
            message_utf8(w.speaker, sizeof w.speaker, m->msg.str[0], -1);
        }
        int last = question ? 1 : 3;
        for (int i = 1; i <= last; i++) {
            if (!m->msg.str[i] || !m->sf[i]) {
                continue;
            }
            message_utf8(w.full[w.lines], sizeof w.full[0], m->msg.str[i], -1);
            int typed = m->strClm[i] < 0 ? -1 : m->strClm[i];
            message_utf8(w.text[w.lines], sizeof w.text[0], m->msg.str[i], typed);
            w.lines++;
        }
        if (question) {
            for (int i = 2; i <= 3; i++) {
                if (m->msg.str[i]) {
                    message_utf8(w.choice[w.choices++], sizeof w.choice[0], m->msg.str[i], -1);
                }
            }
            w.select = m->select;
        }
    }
    else {
        // A notice: its lines, all shown at once.
        for (int i = 0; i < m->ln && i < 4; i++) {
            if (m->msg.str[i] && m->sf[i]) {
                message_utf8(w.full[w.lines], sizeof w.full[0], m->msg.str[i], -1);
                memcpy(w.text[w.lines], w.full[w.lines], sizeof w.text[0]);
                w.lines++;
            }
        }
    }
}

// Online (port/game/net_party.cpp sets it): the question the party menu asks for another player
// and who asks: 1 a party invitation, 2 a trade offer; 0 none (request 61).
int (*g_pc_invite_question)(char* text, int size, char* from, int from_size) = nullptr;

void PC_KanjiExtracted(ccKanji* k, const char* str)
{
    if (!ccMenu || k != ccMenu->menuKanji || !str) {
        return;
    }
    strncpy(g_menu_text, str, sizeof g_menu_text - 1);
    g_menu_text[sizeof g_menu_text - 1] = 0;
    g_menu_text_menu = ccMenu->menu;
}

namespace {

// Row `row` of a list text (16 columns a row, as ccKanjiStrcat pads them: a colour code takes none,
// a special or Japanese character one), in printable ASCII, the padding off.
void list_row(const char* text, int row, char* out, int size)
{
    const char* p = text;
    for (int r = 0; r < row && *p; r++) {
        for (int col = 0; col < 16 && *p;) {
            if (p[0] == '#' && p[1]) {
                p += 2;
            }
            else if (((unsigned char)p[0] < 0x80 && p[0] != '%') || PC_IsAccent(p)) {
                p++, col++;
            }
            else {
                p += p[1] ? 2 : 1, col++;
            }
        }
    }
    int n = 0;
    for (int col = 0; col < 16 && *p && n < size - 1;) {
        if (p[0] == '#' && p[1]) {
            p += 2;
        }
        else if ((unsigned char)p[0] >= 0x20 && (unsigned char)p[0] < 0x7f && p[0] != '%') {
            out[n++] = *p++, col++;
        }
        else if (PC_IsAccent(p) && n < size - 3) {
            n += PC_AccentUtf8(p++, out + n);
            col++;
        }
        else {
            out[n++] = '?';
            p += p[1] ? 2 : 1, col++;
        }
    }
    while (n > 0 && out[n - 1] == ' ') {
        n--;
    }
    out[n] = 0;
}

// Whether menu t (open now) is a list of choices with its text (menu.options): the list kinds
// menu.cpp draws as rows with a cursor (6, 7, 8: its pages and the characters' menus; 11: a
// question). Its rows shown (n), the first one's index in the list, the greyed ones (bit n).
// The party chat's menu (menu.cpp ChatMenu, type 3): a tabbed list (disp 9) whose rows its own
// display draws (ChatMenuDisp): in a town Strategy and Members, elsewhere Skill Usage, Strategy and
// Members. Its rows, tabs and the strategy in use, as that draws them.
// (t: the chat menu, 3, or the tutorial's chat lesson, 83, request 49, laid out as the field's; at:
// a page to read other than the one shown, -1 none)
bool chat_rows(char (*rows)[40], int* n, int* page, int* pages, char (*tabs)[24], int* current, int t = 3, int at = -1)
{
    if (!ccMenu || ccMenu->menu != t || ccMenu->CheckMenuType() != t) {
        return false;
    }
    ccMenuList* ml = PC_MenuListOf(t);
    int town = ccMenu->exceptionDisp == 1, field = ccMenu->exceptionDisp == 2;
    if (ml->disp != 9 || !(town || field)) {
        return false;
    }
    *page = at >= 0 ? at : ml->page;
    *pages = ml->pageNum;
    for (int p = 0; p < *pages && p < 4; p++) {
        copy_name(tabs[p], ccKanjiStrSeparate(chatMenuTag, town ? p + 1 : p));
        for (int k = (int)strlen(tabs[p]); k > 0 && tabs[p][k - 1] == ' '; k--) {
            tabs[p][k - 1] = 0;
        }
    }
    *n = 0;
    *current = -1;
    int names = town ? *page == 1 : *page == 2;
    if (names) {
        for (int i = 1; i < 3; i++) {
            if (ccChar* c = ccPartyManager.GetMemberChar(i)) {
                copy_name(rows[(*n)++], c->base ? c->base->name : "");
            }
        }
    }
    else {
        int from = town ? 16 : *page == 0 ? 0 : 8;
        int count = town ? 2 : *page == 0 ? (ml->y >= 8 ? 8 : 7) : 4;
        for (int i = 0; i < count; i++) {
            copy_name(rows[(*n)++], ccKanjiStrSeparate(chatMenuStr, from + i));
            if (field && *page == 1 && saveData->GetTactics() == 7 + i) { // (btInChatAct[8..11]: tactics 7-10)
                *current = i;
            }
        }
    }
    for (int i = 0; i < *n; i++) {
        for (int k = (int)strlen(rows[i]); k > 0 && rows[i][k - 1] == ' '; k--) {
            rows[i][k - 1] = 0;
        }
    }
    return *n > 0;
}

// A list of several pages shown as one (requests 46, 48, 49): Kite's skill lists (the Personal menu's
// Skills, 4; the tutorial's, 81: by skill type) and the tutorial's chat lesson (83: its orders,
// tactics and members): every page's rows, each with its page and its row there, the pages'
// headings, the rows the game greys and the one the tutorial wants (-1 none); the count, or -1 when
// t isn't one of them now.
int whole_list(int t, char (*labels)[40], signed char* pages, signed char* rows, char (*types)[24], unsigned* disabled, int* want, int max)
{
    *disabled = 0;
    *want = -1;
    if (!ccMenu || ccMenu->menu != t) {
        return -1;
    }
    int n = 0;
    if (t == 4 || t == 81) {
        static const char* const kTypes[5] = { "Attack", "Magic", "Recovery", "Strengthen", "Weaken" };
        short ids[24];
        signed char pg[24], rw[24];
        int count = PC_MenuSkillRows(ids, pg, rw, max < 24 ? max : 24);
        for (int i = 0; i < 5; i++) {
            copy_name(types[i], kTypes[i]);
        }
        for (; n < count; n++) {
            copy_name(labels[n], skillTbl[ids[n]].name);
            pages[n] = pg[n];
            rows[n] = rw[n];
            if (t == 81) { // (SkillMenuT takes only page 3's first)
                if (pg[n] == 2 && rw[n] == 0) {
                    *want = n;
                }
                else {
                    *disabled |= 1u << n;
                }
            }
        }
        return n;
    }
    if (t == 83) {
        // ChatMenuT's list (step 20): the field chat's pages; it greys all but page 1's second order.
        char pr[16][40], tabs[4][24];
        int pn, page, pages_n, current;
        if (!chat_rows(pr, &pn, &page, &pages_n, tabs, &current, 83)) {
            return -1;
        }
        for (int p = 0; p < pages_n && p < 4; p++) {
            memcpy(types[p], tabs[p], sizeof types[p]);
            if (!chat_rows(pr, &pn, &page, &pages_n, tabs, &current, 83, p)) {
                continue;
            }
            for (int i = 0; i < pn && n < max; i++, n++) {
                memcpy(labels[n], pr[i], sizeof labels[n]);
                pages[n] = (signed char)p;
                rows[n] = (signed char)i;
                if (p == 0 && i == 1) {
                    *want = n;
                }
                else {
                    *disabled |= 1u << n;
                }
            }
        }
        return n;
    }
    return -1;
}

// The question menu t asks now (request 61), if it's one these know: its page name, words and who
// asks; false otherwise. Options' Reset (17, menu.cpp ResetMenu: its two questions, steps 1 and 3,
// Yes and No in its list text) and another player's invitation in the party menu (9, steps 50-51
// online: a list of the game's question kind already), or a loot roll there (step 80, --loot-native:
// request 62).
bool menu_question(int t, char* page, int page_size, char* text, int size, char* from, int from_size)
{
    page[0] = text[0] = from[0] = 0;
    if (!ccMenu || ccMenu->menu != t) {
        return false;
    }
    if (t == 17 && (ccMenu->proccess == 1 || ccMenu->proccess == 3)) {
        snprintf(page, page_size, "reset");
        if (ccMenu->proccess == 1) {
            copy_name(text, resetMenuInfo[0], size);
        }
        else {
            char a[80], b[80];
            copy_name(a, ccKanjiStrSeparate(resetMenuInfo[1], 0), sizeof a);
            copy_name(b, ccKanjiStrSeparate(resetMenuInfo[1], 1), sizeof b);
            snprintf(text, size, "%s\n%s", a, b);
        }
        return true;
    }
    int kind = t == 9 && (ccMenu->proccess == 50 || ccMenu->proccess == 51 || ccMenu->proccess == 80) && g_pc_invite_question
        ? g_pc_invite_question(text, size, from, from_size)
        : 0;
    if (kind) {
        snprintf(page, page_size, kind == 3 ? "loot_roll" : kind == 2 ? "trade_offer" : "invite");
        return true;
    }
    return false;
}

bool options_shape(int t, int* n, int* first, unsigned* disabled)
{
    if (t == 17 && ccMenu && ccMenu->menu == 17 && (ccMenu->proccess == 1 || ccMenu->proccess == 3)) {
        *n = 2; // (Options' Reset: Yes and No, request 61)
        *first = 0;
        *disabled = 0;
        return true;
    }
    if (t == 3 && ccMenu && PC_MenuListOf(3)->disp == 9) { // (the party chat's tabbed list)
        char rows[16][40], tabs[4][24];
        int page, pages, current;
        if (!chat_rows(rows, n, &page, &pages, tabs, &current)) {
            return false;
        }
        *first = 0;
        *disabled = (unsigned)ccMenu->reverseHead & ((1u << *n) - 1);
        return true;
    }
    if (!ccMenu || t < 0 || t >= kMenuIdle || t != ccMenu->menu || g_menu_text_menu != t) {
        return false;
    }
    ccMenuList* ml = PC_MenuListOf(t);
    if (ml->disp != 6 && ml->disp != 7 && ml->disp != 8 && ml->disp != 11) {
        return false;
    }
    *n = ml->y < 16 ? ml->y : 16;
    *first = ml->disp != 11 && ml->my > ml->y ? ml->dy : 0; // (a list longer than its window: the rows shown)
    *disabled = (unsigned)ccMenu->reverseHead & ((1u << *n) - 1);
    return *n > 0;
}

// The Springs of Myst's list (menu.cpp FountainMenu2: the equipment in Kite's bag, in its order, the
// rows its cursor counts): each piece as category << 16 | id and how many; the count.
int fountain_rows(int* codes, short* counts, int max)
{
    if (!saveData) {
        return 0;
    }
    ccItemList* il = saveData->GetItemList(0);
    int n = 0;
    for (int i = 0; i < 40 && n < max; il++, i++) {
        if (il->category >= 0 && il->category <= 9) { // (weapons 0-5, armour 6-9)
            codes[n] = (il->category << 16) | il->id;
            counts[n] = (short)il->num;
            n++;
        }
    }
    return n;
}

void fill_options(imoq_ui_state* s, int t)
{
    int n, first;
    unsigned disabled;
    s->opt_count = 0;
    s->opt_want = -1;
    memset(s->opt_row_page, -1, sizeof s->opt_row_page);
    memset(s->opt_item, -1, sizeof s->opt_item);
    memset(s->opt_item_count, 0, sizeof s->opt_item_count);
    if (t == 41 && ccMenu && t == ccMenu->menu) {
        // The Springs of Myst's list of the equipment to throw in (request 56): every piece, though
        // the window shows 8 at a time.
        ccMenuList* ml = PC_MenuListOf(t);
        n = fountain_rows(s->opt_item, s->opt_item_count, IMOQ_OPT_ROWS);
        for (int i = 0; i < n; i++) {
            copy_name(s->opt_label[i], ccGetItemName(s->opt_item[i] >> 16, s->opt_item[i] & 0xFFFF));
        }
        s->opt_count = (short)n;
        s->opt_selected = (short)(n > 0 ? ml->select : -1);
        s->opt_disabled = 0;
        s->opt_pages = 0;
        s->opt_current = -1;
        copy_name(s->opt_title, ml->element && ml->element->strT ? ml->element->strT : "");
        return;
    }
    {
        signed char rows[24];
        unsigned dis;
        int want;
        int count = whole_list(t, s->opt_label, s->opt_row_page, rows, s->opt_tabs, &dis, &want, 24);
        if (count >= 0) {
            ccMenuList* ml = PC_MenuListOf(t);
            s->opt_selected = -1;
            for (int i = 0; i < count; i++) {
                if (s->opt_row_page[i] == ml->page && rows[i] == ml->select) {
                    s->opt_selected = (short)i;
                }
            }
            s->opt_count = (short)count;
            s->opt_disabled = dis;
            s->opt_want = (short)want;
            s->opt_pages = 0;
            s->opt_page = ml->page;
            s->opt_current = -1;
            copy_name(s->opt_title, t == 83 ? "CHAT" : "Skills");
            return;
        }
        memset(s->opt_row_page, -1, sizeof s->opt_row_page);
    }
    if (!options_shape(t, &n, &first, &disabled)) {
        return;
    }
    ccMenuList* ml = PC_MenuListOf(t);
    s->opt_pages = 0;
    s->opt_current = -1;
    if (t == 3 && ml->disp == 9) { // (the party chat: its rows and tabs, request 36.6)
        char rows[16][40];
        int nn, page, pages, current;
        chat_rows(rows, &nn, &page, &pages, s->opt_tabs, &current);
        for (int i = 0; i < n; i++) {
            memcpy(s->opt_label[i], rows[i], sizeof s->opt_label[i]);
        }
        s->opt_page = (short)page;
        s->opt_pages = (short)(pages < 4 ? pages : 4);
        s->opt_current = (short)current;
    }
    else {
        for (int i = 0; i < n; i++) {
            list_row(g_menu_text, i, s->opt_label[i], sizeof s->opt_label[i]);
        }
    }
    s->opt_count = (short)n;
    s->opt_selected = (short)(ml->select - first);
    s->opt_disabled = disabled;
    if (s->opt_pages > 0) {
        memcpy(s->opt_title, s->opt_tabs[s->opt_page], sizeof s->opt_title);
    }
    else {
        copy_name(s->opt_title, ml->element && ml->element->strT ? ml->element->strT : "");
    }
    s->opt_title[sizeof s->opt_title - 1] = 0;
}

} // namespace

// menu.choose on a whole list (whole_list): row i's page and its row there; false when t isn't one or
// there's no row i.
bool PC_UiWholeRow(int t, int i, int* page, int* row)
{
    char labels[24][40], types[5][24];
    signed char pages[24], rows[24];
    unsigned dis;
    int want;
    int n = whole_list(t, labels, pages, rows, types, &dis, &want, 24);
    if (n < 0 || i < 0 || i >= n) {
        return false;
    }
    *page = pages[i];
    *row = rows[i];
    return true;
}

// The row the mod picks (menu.choose) as a menu row index (menu.cpp's select), or -1 when it can't be.
int PC_UiOptionRow(int t, int i)
{
    int n, first;
    unsigned disabled;
    if (t == 41) { // (the Springs of Myst's list: fill_options)
        int codes[IMOQ_OPT_ROWS];
        short counts[IMOQ_OPT_ROWS];
        return ccMenu && t == ccMenu->menu && i >= 0 && i < fountain_rows(codes, counts, IMOQ_OPT_ROWS) ? i : -1;
    }
    if (!options_shape(t, &n, &first, &disabled) || i < 0 || i >= n || (disabled >> i & 1u)) {
        return -1;
    }
    return first + i;
}

// skill.cpp: a healing skill (or an item that works as one) is about to heal target. Its affect
// carries only the amount (EntryAffect(creator, 7, recovery, 0, 0)), so the skill is kept here
// until the heal's number shows (PC_UiDamage), and named there.
namespace {
struct HealSkill {
    ccChar* who;
    short skill;
};
HealSkill g_heal_skill[8];
int g_heal_next;
} // namespace

void PC_UiHealSkill(ccChar* target, int skill)
{
    for (HealSkill& h : g_heal_skill) {
        if (h.who == target) {
            h.skill = (short)skill;
            return;
        }
    }
    g_heal_skill[g_heal_next].who = target;
    g_heal_skill[g_heal_next].skill = (short)skill;
    g_heal_next = (g_heal_next + 1) % 8;
}

void PC_UiDamage(int col, int num, ccChar* ch)
{
    if (!ch) {
        return;
    }
    imoq_ui_damage d;
    memset(&d, 0, sizeof d);
    d.target_key = imoq_ui_key(ch);
    d.target_id = char_id(ch);
    d.amount = num;
    d.color = (short)col;
    ccChar* by = ch->GetAffectPerson();
    // (poison and the like name the victim: no source; the last affect's source may since have
    // been deleted, e.g. an enemy whose hit lands after it died: only a listed one, by pointer)
    if (by && by != ch && (listed(by, cmndPcRoot) || listed(by, cmndEneRoot) || listed(by, cmndObjRoot)) && by->base) {
        d.source_key = imoq_ui_key(by);
        d.source_id = char_id(by);
    }
    int sid = ch->GetAffectParam(1);
    if (col == 20) { // a heal: its affect has no skill (PC_UiHealSkill)
        sid = 0;
        for (HealSkill& h : g_heal_skill) {
            if (h.who == ch) {
                sid = h.skill;
                h.who = 0;
            }
        }
    }
    d.skill = (short)(sid > 1 && sid < 304 ? sid : 0);
    if (d.skill) {
        char nm[40];
        copy_name(nm, skillTbl[d.skill].name);
        memcpy(d.skill_name, nm, sizeof d.skill_name - 1);
    }
    if (col == 2 && ch == g_elem) {
        d.elemental = 1;
        d.element = (short)g_elem_kind;
        g_elem = 0;
    }
    if (col == 2 && ch == g_crit) {
        d.crit = 1;
        g_crit = 0;
    }
    imoq_ui_damage_push(&d);
}

// Publish the pickup to UI mods.
void PC_UiPickup(int code, int source, int quick)
{
    imoq_ui_pickup p;
    memset(&p, 0, sizeof p);
    p.category = (short)(code >> 16);
    p.id = (short)(code & 0xFFFF);
    p.count = 1;
    p.source = (short)source;
    p.quick = (short)quick;
    char nm[48];
    copy_name(nm, ccGetItemName(p.category, p.id));
    memcpy(p.name, nm, sizeof p.name - 1);
    imoq_ui_pickup_push(&p);
}

// game.town_traders, while a mod reads it: whom the game drew for this visit (evmng.cpp
// ccRegisterRandomNpc), by number. Those walking about are on Action's lists only while Kite is near
// (rtownnpc.cpp normalMode: 4400), before that they have no place worth telling; those who stand
// talking in a group are on them at any distance.
static void traders_poll(ccChar* kite)
{
    static const bool log = getenv("IMOQ_LOG_TRADERS") != nullptr;
    static int wait;
    static imoq_ui_traders t, last;
    if (!log && !imoq_ui_traders_wanted()) {
        wait = 0;
        return;
    }
    if (--wait > 0) {
        return;
    }
    wait = 10;
    t = {};
    t.valid = saveData && game && eventMng && kite;
    for (int i = 0; t.valid && game->area == 0 && i < 16; i++) {
        int id = eventMng->registNpc[i];
        if (id < 0) {
            continue;
        }
        imoq_ui_trader& o = t.list[t.count++];
        o.id = (short)id;
        copy_name(o.name, ccGetNpcParam(id)->base.name);
        ccChar* roots[2] = { cmndPcRoot, cmndObjRoot };
        for (ccChar* root : roots) {
            for (ccChar* c = root; c && !o.key; c = c->GetCmndLink()) {
                if (c->base && c->base->id == id && (c->base->type & 0x02000018)) {
                    float dx = c->pos[0] - kite->pos[0], dy = c->pos[1] - kite->pos[1], dz = c->pos[2] - kite->pos[2];
                    o.key = imoq_ui_key(c);
                    memcpy(o.pos, c->pos, sizeof o.pos);
                    o.distance = sqrtf(dx * dx + dy * dy + dz * dz);
                    o.in_view = o.distance < 4400.0f;
                }
            }
        }
        int codes[16], counts[16], worths[16], needs[16][3][2], affordable[16], fixed = 0;
        o.offer_count = (short)PC_UiTraderOffers(id, codes, counts, worths, needs, affordable, &fixed);
        o.fixed = (short)fixed;
        for (int k = 0; k < o.offer_count; k++) {
            auto& f = o.offers[k];
            f.category = (short)(codes[k] >> 16);
            f.id = (short)(codes[k] & 0xFFFF);
            f.count = (short)counts[k];
            f.worth = worths[k];
            f.affordable = (short)affordable[k];
            copy_name(f.name, ccGetItemName(f.category, f.id));
            for (int n = 0; n < 3; n++) {
                bool want = needs[k][n][0] >= 0;
                f.need_category[n] = (short)(want ? needs[k][n][0] >> 16 : -1);
                f.need_id[n] = (short)(want ? needs[k][n][0] & 0xFFFF : -1);
                f.need_count[n] = (short)needs[k][n][1];
                if (want) {
                    copy_name(f.need_name[n], ccGetItemName(f.need_category[n], f.need_id[n]));
                }
            }
        }
    }
    if (memcmp(&t, &last, sizeof t) == 0) {
        return;
    }
    bool drawn = t.count != last.count;
    for (int i = 0; i < t.count && !drawn; i++) {
        drawn = t.list[i].id != last.list[i].id || t.list[i].in_view != last.list[i].in_view || t.list[i].offer_count != last.list[i].offer_count;
    }
    last = t;
    imoq_ui_traders_set(&t);
    if (log && drawn) {
        printf("[traders] %d in town\n", t.count);
        for (int i = 0; i < t.count; i++) {
            const imoq_ui_trader& o = t.list[i];
            printf("[traders]   %d %s%s%s:", o.id, o.name, o.in_view ? " (in view)" : "", o.fixed ? " (fixed)" : "");
            for (int k = 0; k < o.offer_count; k++) {
                printf(" %s x%d %d%s", o.offers[k].name, o.offers[k].count, o.offers[k].worth, o.offers[k].affordable ? "+" : "");
            }
            printf("\n");
        }
    }
}

void game_ui_state(imoq_ui_state* s)
{
    g_cond_pass++;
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
    s->erosion = saveData->erosion;
    if (sysLayer.view && ccSys) { // the camera, as ccCalcTagPos uses it
        memcpy(s->world_screen, sysLayer.view->world_screen, sizeof s->world_screen);
        s->screen_w = ccSys->screenW;
        s->screen_h = ccSys->screenH;
        s->have_camera = 1;
    }
    s->menu_type = s->menu_parent = s->menu_root = -1;
    bool menu_scene = false;
    if (ccMenu) {
        int t = ccMenu->CheckMenuType();
        if (t == kMenuIdle) { // (changing to another: the one it's changing to)
            t = ccMenu->menuNext;
        }
        if (t == 42 && ccMenu->menu == 42 && ccMenu->proccess >= 2 && ccMenu->proccess != 4) {
            // The Springs of Myst once the piece is thrown in (menu.cpp FountainMenu3, request 56):
            // Monsieur's scene, the menu's own steps but no menu of the player's, save his question
            // (step 4, its choices menu.options).
            t = -1;
            menu_scene = true;
        }
        if (t >= 0 && t < kMenuCount) {
            s->menu_type = (short)t;
            s->menu_parent = (short)PC_MenuParent(t);
            int r = t;
            for (int k = 0; k < 8 && PC_MenuParent(r) >= 0 && PC_MenuParent(r) < kMenuCount; k++) {
                r = PC_MenuParent(r);
            }
            s->menu_root = (short)r;
        }
    }
    s->opt_count = 0;
    s->opt_want = -1;
    memset(s->opt_row_page, -1, sizeof s->opt_row_page);
    if (ccMenu && s->menu_type >= 0) {
        fill_options(s, s->menu_type);
    }
    if (!(ccMenu && s->menu_type >= 0
            && menu_question(s->menu_type, s->opt_page_name, sizeof s->opt_page_name, s->opt_question, sizeof s->opt_question, s->opt_from, sizeof s->opt_from))) {
        s->opt_page_name[0] = s->opt_question[0] = s->opt_from[0] = 0;
    }
    // An event scene: the story's puppet shows, and any event that has the game's HUD off (MenuBan:
    // dneFlag; or a running event script, status, with the party panels off, as in the tutorial
    // dungeon's scene after the trapped box, whose script hides them itself: request 53), but not
    // while a menu is open in it (the tutorial's menus are the player's to play). In the world with
    // no menu object at all there are no panels either: the black-screen scenes in the cathedral
    // (the Book of Twilight) run that way, and so do the moments between rooms.
    s->hud_hidden = ccMenu ? (ccMenu->panelStatus == 0 || ccMenu->panelStatus == 3 ? 1 : 0) : (game && game->area >= 0 ? 1 : 0);
    // A stream scene (the game's recorded scenes: Aura chased by Skeith, Orca drained; request 53)
    // plays from strPtr's start to its end, its own camera and no HUD, whatever the event state says.
    s->cutscene = (menu_scene || strPtr || (eventMng && (eventMng->puppetShow || (eventMng->status && s->hud_hidden))) || dneFlag) && s->menu_type < 0 ? 1 : 0;
    s->dialog_kind = 0;
    if (g_dialog_when && gSwapCount.load() + 1 - g_dialog_when <= 2) {
        s->dialog_kind = (short)g_dialog_kind;
        memcpy(s->dialog_box, g_dialog_box, sizeof s->dialog_box);
        const DialogWords& w = g_dialog_words;
        s->dialog_lines = w.lines;
        s->dialog_choices = w.choices;
        s->dialog_select = w.select;
        s->dialog_waiting = w.waiting;
        memcpy(s->dialog_speaker, w.speaker, sizeof s->dialog_speaker);
        memcpy(s->dialog_full, w.full, sizeof s->dialog_full);
        memcpy(s->dialog_text, w.text, sizeof s->dialog_text);
        memcpy(s->dialog_choice, w.choice, sizeof s->dialog_choice);
    }
    // The speech bubbles (request 39): ccChat's open slots, oldest first (the fewest frames left).
    s->bubble_count = 0;
    if (ccChat) {
        int order[4], n = 0;
        for (int i = 0; i < 4; i++) {
            if (ccChat->cf[i] > 0 && ccCheckTarget(ccChat->chatChar[i])) {
                int j = n++;
                while (j > 0 && ccChat->cf[order[j - 1]] > ccChat->cf[i]) {
                    order[j] = order[j - 1];
                    j--;
                }
                order[j] = i;
            }
        }
        for (int k = 0; k < n; k++) {
            int i = order[k];
            ccChar* c = ccChat->chatChar[i];
            imoq_ui_bubble& b = s->bubbles[s->bubble_count++];
            b.key = imoq_ui_key(c);
            b.serial = g_bubble_serial[i];
            b.frames_left = ccChat->cf[i];
            b.on_screen = g_bubble_when[i] && gSwapCount.load() + 1 - g_bubble_when[i] <= 2 ? 1 : 0;
            memcpy(b.box, g_bubble_box[i], sizeof b.box);
            copy_name(b.name, c == static_cast<ccChar*>(pcLivePlayer) ? PlName() : (c->base ? c->base->name : ""));
            message_utf8(b.text, sizeof b.text, ccChat->data[i], -1);
        }
    }
    s->name_open = 0;
    if (g_name_entry.when && gSwapCount.load() + 1 - g_name_entry.when <= 2) { // (the registration screen: request 43)
        const NameEntryShown& n = g_name_entry;
        s->name_open = 1;
        s->name_stage = n.stage, s->name_waiting = n.waiting, s->name_field = n.field, s->name_selected = n.selected;
        s->name_max_user = n.max_user, s->name_max_char = n.max_char, s->name_lines = n.lines;
        memcpy(s->name_msg, n.msg, sizeof s->name_msg);
        memcpy(s->name_user, n.user, sizeof s->name_user);
        memcpy(s->name_char, n.chr, sizeof s->name_char);
    }
    PC_QuestsPoll();
    s->shop_count = s->gate_word_count = s->gate_record_count = s->gate_event_count = 0;
    if (s->menu_root == 24 || s->menu_type == 24) { // a shop (the vendor menu and its pages)
        int kind = 0;
        s->shop_count = (short)PC_ShopItems(s->shop_items, &kind);
        s->shop_kind = (short)kind;
    }
    if ((s->menu_root == 28 || s->menu_type == 28) && worldman) { // the Chaos Gate
        fill_gate_cached(s);
    }
    const signed short* assign = &saveData->assignPADaction; // (eleven shorts in a row, to assignPADcamMode)
    for (int k = 0; k < IMOQ_UI_PAD_ACTIONS; k++) {
        s->pad_assign[k] = (unsigned short)assign[k];
    }
    // Kite only while he exists (player.h, pcLivePlayer): at a log-in after a game over, the
    // setup puts the freed Kite in memberChar[0] until the new one is made (issue #3).
    ccChar* kite = ccPartyManager.memberChar[0];
    if (!pcLivePlayer || kite != static_cast<ccChar*>(pcLivePlayer)) {
        kite = 0;
    }
    traders_poll(kite);
    for (int i = 0; i < IMOQ_UI_PARTY; i++) {
        ccChar* c = i == 0 ? kite : ccPartyManager.memberChar[i];
        if (!c) {
            continue;
        }
        fill_char(&s->party[i], c, kite);
        int id = ccPartyManager.memberID[i];
        if (id >= 0 && id < imoq::kTotalCharacterCount) {
            s->party[i].id = id;
            s->party[i].job = saveData->GetSpcParam(id)->job;
            fill_party_menu(&s->party[i], c, id, i == 0);
        }
        s->party[i].face = PC_MenuFaceRow(i); // (players in a party too, online: their body's face)
        s->party[i].head = PC_HeadSlot(c);    // (their head, drawn for UI mods' portraits: heads.cpp)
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
    // The people (game.npcs, request 56): the party-and-players list and the objects' list, as
    // Action sorts them (gamectrl.cpp: each bit's menu), the party themselves left out.
    s->npc_count = 0;
    {
        static const int kKindBits[8] = { 0x6, 0x8, 0x10, 0xD00, 0x200, 0x1000, 0x8000000, 0x400000 };
        ccChar* found[64];
        int nf = 0;
        ccChar* roots[2] = { cmndPcRoot, cmndObjRoot };
        for (ccChar* root : roots) {
            for (ccChar* c = root; c && nf < 64; c = c->GetCmndLink()) {
                if (!c->base || c == kite || !c->base->name || !c->base->name[0]) {
                    continue;
                }
                bool party = false;
                for (int i = 0; i < 3; i++) {
                    party = party || ccPartyManager.GetMemberChar(i) == c;
                }
                int t = c->base->type;
                bool person = false;
                for (int b : kKindBits) {
                    person = person || (t & b);
                }
                if (!party && person && !(t & 0xE0)) {
                    found[nf++] = c;
                }
            }
        }
        auto dist2 = [kite](ccChar* c) {
            if (!kite) {
                return 0.0f;
            }
            float dx = c->pos[0] - kite->pos[0], dy = c->pos[1] - kite->pos[1], dz = c->pos[2] - kite->pos[2];
            return dx * dx + dy * dy + dz * dz;
        };
        std::sort(found, found + nf, [&](ccChar* a, ccChar* b) { return dist2(a) < dist2(b); });
        for (int i = 0; i < nf && s->npc_count < IMOQ_UI_NPCS; i++) {
            ccChar* c = found[i];
            auto& o = s->npcs[s->npc_count++];
            o.key = imoq_ui_key(c);
            copy_name(o.name, c->base->name);
            o.type = c->base->type;
            o.kind = 0;
            for (int k = 0; k < 8; k++) {
                if (o.type & kKindBits[k]) {
                    o.kind = (short)k;
                    break;
                }
            }
            o.targeted = c == cmndTarget;
            for (int k = 0; k < 3; k++) {
                o.pos[k] = c->pos[k];
            }
            o.height = c->base->height;
            o.distance = sqrtf(dist2(c));
        }
    }
    int items = 0;
    if (kite && kite->base) {
        ccItemList* il = saveData->GetItemList(kite->base->id);
        for (int i = 0; il && i < 40 && items < IMOQ_UI_ITEMS; il++, i++) {
            if (il->category >= 0 && il->id >= 0 && il->num > 0) {
                imoq_ui_item* it = &s->items[items++];
                it->category = il->category;
                it->id = il->id;
                it->count = il->num;
                it->usable = item_usable(il->category, il->id) ? 1 : 0;
                copy_name(it->name, ccGetItemName(il));
            }
        }
    }
    s->item_count = items;
    // Storage (request 36): its own list (saveData's "Pl" list; list 0 is Kite's), while its menu is
    // open (the keeper, its Deposit and Withdraw pages).
    s->storage_open = s->storage_count = 0;
    if (s->menu_type == 26 || s->menu_type == 54 || s->menu_type == 55) {
        s->storage_open = 1;
        for (ccItemList& slot : saveData->GetPlItemList()) {
            ccItemList* sl = &slot;
            if (s->storage_count >= (int)(sizeof s->storage / sizeof s->storage[0])) {
                break;
            }
            if (sl->category >= 0 && sl->id >= 0 && sl->num > 0) {
                imoq_ui_item* it = &s->storage[s->storage_count++];
                it->category = sl->category;
                it->id = sl->id;
                it->count = sl->num;
                it->usable = 0;
                copy_name(it->name, ccGetItemName(sl));
            }
        }
    }
    // The save screen's files (request 36), while its file list waits for a choice (RecordMenu's
    // step 5: the card read).
    s->saves_ready = 0;
    if (s->menu_type == 53 && saveSys && ccMenu && ccMenu->proccess == 5 && saveSys->result == 0x19) {
        s->saves_ready = 1;
        s->saves_card = (short)saveSys->port;
        for (int i = 0; i < 12; i++) {
            ccSaveDataInfo* inf = saveSys->GetInfo(i);
            s->saves[i].used = inf->status ? 1 : 0;
            s->saves[i].level = inf->level;
            s->saves[i].cleared = inf->clearFlag;
            s->saves[i].parody = inf->parodyFlag;
            s->saves[i].playtime = inf->playtime;
            char nm[40];
            copy_name(nm, inf->status ? inf->name : "");
            memcpy(s->saves[i].name, nm, sizeof s->saves[i].name - 1);
            s->saves[i].name[sizeof s->saves[i].name - 1] = 0;
        }
    }
    s->trade_stage = s->trade_offer_count = s->trade_value_count = 0;
    {
        int stage, codes[16], counts[16], worths[16], needs[16][3][2], fixed;
        ccChar* partner;
        int n = PC_UiTradeFill(&stage, &partner, codes, counts, worths, needs, &fixed);
        if (n > 0) {
            s->trade_stage = (short)stage;
            s->trade_fixed = (short)fixed;
            s->trade_partner_key = imoq_ui_key(partner);
            copy_name(s->trade_partner, partner->base ? partner->base->name : "");
            for (int k = 0; k < n && k < 16; k++) {
                auto& o = s->trade_offers[k];
                o.category = (short)(codes[k] >> 16);
                o.id = (short)(codes[k] & 0xFFFF);
                o.count = (short)counts[k];
                o.worth = worths[k];
                for (int i = 0; i < 3; i++) {
                    o.need_category[i] = (short)(needs[k][i][0] < 0 ? -1 : needs[k][i][0] >> 16);
                    o.need_id[i] = (short)(needs[k][i][0] < 0 ? -1 : needs[k][i][0] & 0xFFFF);
                    o.need_count[i] = (short)needs[k][i][1];
                }
                copy_name(o.name, ccGetItemName(o.category, o.id));
            }
            s->trade_offer_count = (short)(n < 16 ? n : 16);
            for (int i = 0; i < s->item_count && i < 40; i++) {
                s->trade_values[i].category = s->items[i].category;
                s->trade_values[i].id = s->items[i].id;
                s->trade_values[i].worth = PC_UiTradeWorth((s->items[i].category << 16) | (s->items[i].id & 0xFFFF));
            }
            s->trade_value_count = (short)(s->item_count < 40 ? s->item_count : 40);
        }
    }
    {
        int button, row, page;
        s->tutorial_step = (short)PC_UiTutorialStep(&button, &row, &page);
        s->tutorial_button = (short)button;
        s->tutorial_row = (short)row;
        s->tutorial_page = (short)page;
    }
    // The save screen's card choice (request 41): RecordMenu's step 2.
    s->save_cards_open = 0;
    if (s->menu_type == 53 && ccMenu && ccMenu->proccess == 2) {
        s->save_cards_open = 1;
        s->save_card_selected = PC_MenuListOf(53)->index;
        for (int i = 0; i < 2; i++) {
            int kb = 0;
            s->save_card_present[i] = (short)imoq_mc_card_info(i, &kb);
            s->save_card_free[i] = kb;
            char card[24], slot[24]; // (as the screen puts them together: "MEMORY CARD" "slot 1", 16-column rows)
            list_row(recordMenuStr, 4, card, sizeof card);
            list_row(recordMenuStr, i, slot, sizeof slot);
            strncpy(s->save_card_label[i], card, sizeof s->save_card_label[i] - 1);
            s->save_card_label[i][sizeof s->save_card_label[i] - 1] = 0;
            strncat(s->save_card_label[i], " ", sizeof s->save_card_label[i] - 1 - strlen(s->save_card_label[i]));
            strncat(s->save_card_label[i], slot, sizeof s->save_card_label[i] - 1 - strlen(s->save_card_label[i]));
        }
    }
    s->grunty_open = 0;
    {
        ccChar* who;
        int foods[16], counts[16];
        short effects[16][6];
        int n = PC_UiGruntyFill(&who, s->grunty_growth, foods, counts, effects);
        if (n >= 0) {
            s->grunty_open = 1;
            s->grunty_key = imoq_ui_key(who);
            copy_name(s->grunty_name, who->base ? who->base->name : "");
            s->grunty_food_count = (short)(n < 16 ? n : 16);
            for (int k = 0; k < s->grunty_food_count; k++) {
                s->grunty_foods[k].id = (short)foods[k];
                s->grunty_foods[k].count = (short)counts[k];
                memcpy(s->grunty_foods[k].effect, effects[k], sizeof s->grunty_foods[k].effect);
                copy_name(s->grunty_foods[k].name, ccGetItemName(15, foods[k]));
            }
        }
    }
    s->box_open = 0;
    {
        int code;
        if (PC_UiBoxFind(&code)) { // (menu.cpp: a full bag at a box, the game asking)
            s->box_open = 1;
            s->box_category = (short)(code >> 16);
            s->box_id = (short)(code & 0xFFFF);
            copy_name(s->box_name, ccGetItemName(code >> 16, code & 0xFFFF));
        }
    }
    fill_key_items(s);
    s->options_valid = 1;
    s->options[IMOQ_OPT_CONTROLLER] = saveData->camType;
    s->options[IMOQ_OPT_VIBRATION] = saveData->vibration ? 1 : 0;
    s->options[IMOQ_OPT_SCREEN_X] = saveData->screenX;
    s->options[IMOQ_OPT_SCREEN_Y] = saveData->screenY;
    s->options[IMOQ_OPT_MAIN_VOLUME] = (short)(saveData->mainVol * 32 / 256);
    s->options[IMOQ_OPT_BGM_VOLUME] = (short)(saveData->bgmVol * 32 / 256);
    s->options[IMOQ_OPT_SE_VOLUME] = (short)(saveData->seVol * 32 / 256);
    s->options[IMOQ_OPT_OUTPUT] = saveData->output ? 1 : 0;
    s->options[IMOQ_OPT_VOICE] = saveData->voice == 1 ? 0 : 1; // (the Voice screen's rows: English first)
    s->options[IMOQ_OPT_TEXT_WINDOW] = saveData->strWinMode ? 1 : 0;
    s->member_count = 0;
    for (int id = 1; id < imoq::kTotalCharacterCount; id++) { // (0: Kite)
        if (!PC_UiMemberListed(id)) {
            continue;
        }
        int n = s->member_count++;
        s->members[n].id = (short)id;
        s->members[n].job = saveData->GetSpcParam(id)->job;
        s->members[n].level = saveData->GetSpcParam(id)->base.level;
        s->members[n].in_party = ccPartyManager.CheckMemberID(id) != -1 ? 1 : 0;
        s->members[n].available = PC_UiMemberCallable(id) ? 1 : 0;
        char nm[40];
        copy_name(nm, saveData->GetSpcParam(id)->base.name);
        memcpy(s->members[n].name, nm, sizeof s->members[n].name - 1);
        s->members[n].name[sizeof s->members[n].name - 1] = 0;
    }
    s->personal_ready = (short)PC_UiPersonalReady();
    s->gate_out_ok = PC_UiGateOutCheck(0) ? 0 : 1;
    s->log_out_ok = PC_UiGateOutCheck(1) ? 0 : 1;
    s->area_info_valid = 0;
    // (the Area Info page, menu.cpp GtNewMenuDisp: in a field or a dungeon, Kite there: not while one loads)
    if ((game->area == 1 || game->area == 2) && worldman && worldman->wordparam && pcLivePlayer && plw.pw == pcLivePlayer) {
        s->area_info_valid = 1;
        s->area_battle_level = (short)PC_UiAreaBattleLevel();
        s->area_element = (short)worldman->GetFieldAttrb();
        const int ids[3] = { worldman->A, worldman->B, worldman->C };
        for (int k = 0; k < 3; k++) {
            s->area_word_ids[k] = (short)ids[k];
            s->area_words[k][0] = 0;
            s->area_word_marks[k] = 0;
            s->area_word_pri[k] = 0;
            if (ids[k] >= 0 && ids[k] < 480) {
                WORDPARAM* w = worldman->GetWordParamPtr(ids[k]);
                if (w && w->word) {
                    short_text(s->area_words[k], w->word);
                }
                s->area_word_marks[k] = word_marks(ids[k], &s->area_word_pri[k]);
            }
        }
    }
    PC_UiMapFill(s);
}
