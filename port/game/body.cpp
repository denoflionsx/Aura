// Kite in another cast member's body (docs/online.md: character creation, second step).
//
// Kite's model comes from his character record's file name (charTbl: ctu1body), read where the
// game loads, finds and frees character bodies (spc.cpp: PC_BodyName), and his moves from a
// table of animation names in that file (player.cpp: PC_PlayerAnim). Every cast body has the
// same basic moves under its own prefix (ANM_ctu1run0, ANM_chb1run0, ...), so Kite's names are
// rewritten to the chosen body's; the few he alone has fall back to a stand-in. The equipment
// menu's 3D model uses its own idle names (menu.cpp: PC_IdleAnim).
//
// The choice is latched on first use (imoq_body_set, from the overlay at start-up): the same name
// must be used to load the file and later to free it (ccFileListDeleteOne counts by name). The
// overlay can also change it mid-game (imoq_body_change): the current scene is entered again and
// the new body takes over between the old scene's end and the new one's file list
// (mother.cpp: PC_SceneSetup), when nothing holds the old body by name.
#include "randomizer.h"
#include "pc_memory.h"
#include "pc_loc.h"
#include "portability.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "string.h"
#include "stdlib.h"
#include <math.h>
#include <stdint.h>
#include "source/ccSaveData.h"
#include "source/mother.h"
#include "source/equiptbl.h"
#include "source/inventory.h"
#include "../net/presence.h"

extern "C" void ps2_log(const char* fmt, ...);
// Bodies mods add (port/assets/mod_bodies.cpp: bodies.json; none without the assets library:
// port/ps2/cdvd.cpp), numbered after the 18 built-in ones. The count is -1 before the mods are read.
extern "C" int imoq_mod_body_count(void);
extern "C" int imoq_mod_body(int i, char* file, int file_size, char* name, int name_size, int* base, int* cls);
extern "C" int imoq_look_portrait_copy(int id, unsigned char* indices, unsigned int* palette); // port/net/looks.cpp
extern "C" int imoq_mod_body_portrait(int i, const unsigned char** indices, const unsigned int** palette); // body_portrait.cpp

namespace {

// Body file of each cast member (charTbl, DEMO.PRG); 0 is Kite's own.
const char* const kBodies[18] = {
    "ctu1body", "cbu3body", "cbu4body", "cbu2body", "chb2body", "cla1body", "cbu1body", "ctu3body", "cha1body",
    "cwm3body", "cwm1body", "ctu2body", "cbu5body", "cla2body", "cha2body", "chb1body", "cwm4body", "cwm2body",
};

// A mod's body (id 18 + its place in the mods' list).
struct ModBody {
    char file[24], name[24];
    int base, cls; // the built-in body it stands in for, its class
};

ModBody g_mods[64];
volatile int g_mod_count = -1; // -1: not copied yet (the mods aren't read before start-up's end)

ModBody* mod_body(int id)
{
    int n = __atomic_load_n(&g_mod_count, __ATOMIC_ACQUIRE);
    if (n < 0) {
        // (boot's menus can ask before the mods are read: nothing then, and asked again later. The
        // game's threads take turns, and the overlay only asks once the mods are read.)
        int count = imoq_mod_body_count();
        if (count < 0) {
            return 0;
        }
        n = 0;
        for (int i = 0; i < count && n < 64; i++) {
            ModBody& m = g_mods[n];
            if (imoq_mod_body(i, m.file, sizeof(m.file), m.name, sizeof(m.name), &m.base, &m.cls)) {
                n++;
            }
        }
        __atomic_store_n(&g_mod_count, n, __ATOMIC_RELEASE);
    }
    return id >= 18 && id < 18 + n ? &g_mods[id - 18] : 0;
}

int body_count()
{
    mod_body(18);
    int n = 18;
    while (mod_body(n)) {
        n++;
    }
    return n;
}

bool body_valid(int id)
{
    return id >= 0 && (id < 18 || mod_body(id));
}

// The file of body id: "ctu1body", ..., a mod's own.
const char* file_of(int id)
{
    if (ModBody* m = mod_body(id)) {
        return m->file;
    }
    return kBodies[id >= 0 && id < 18 ? id : 0];
}

// The built-in body id stands in for (itself for the 18).
int base_of(int id)
{
    ModBody* m = mod_body(id);
    return m ? m->base : (id >= 0 && id < 18 ? id : 0);
}

int g_pending; // the overlay's choice
volatile int g_change = -1; // a mid-game change asked for (imoq_body_change), or -1
int g_changing; // its scene change has been asked for; applied at the scene's setup
int g_body = -1; // latched on first use: 0 Kite's own, else the cast member whose body he uses

// The character a save was created with (port/game/charcreate.cpp), kept in its spare bytes
// (ccSaveData::reserved, which the game never uses), so it travels with the save. Saves made
// before, or by the PS2, have none: then the overlay's choices (imoq_look.txt) apply.
struct CharData {
    char magic[4];       // "PC1"
    unsigned char body;  // whose body Kite uses (0 his own)
    unsigned char cls;   // his class (0-5), or 0xFF: the body's
    unsigned char growth; // the class whose growth his stats follow (PC_GrowthRebase; 0, Twin Blade, is Kite's own)
    unsigned char pad[1];
    short look[10];      // the look (port/game/appearance.cpp)
    short weapon[6];     // the weapon he last had in each class (PC_KiteClass)
}; /* size 0x28, at reserved[0] */
const unsigned char kModBody = 0xFF; // CharData::body for a mod's body: then CharDataMod says which

// A mod's body, after CharData: by file, so it survives mods added or removed before it (the list's
// order numbers them); the base stands in when the mod is gone.
struct CharDataMod {
    char file[24];
    unsigned char base, cls;
}; /* size 0x1A, at reserved[0x28] */

CharData* char_data()
{
    return saveData ? (CharData*)saveData->reserved : 0;
}

bool char_valid()
{
    CharData* c = char_data();
    return c && c->magic[0] == 'P' && c->magic[1] == 'C' && c->magic[2] == '1' && c->magic[3] == 0;
}

CharDataMod* char_mod()
{
    return saveData ? (CharDataMod*)(saveData->reserved + 0x28) : 0;
}

bool g_test_changed; // IMOQ_TEST_BODY=N,M,S: M's turn

// The save's body id (or the overlay's choice without the character's data).
int saved_body(bool log)
{
    // IMOQ_TEST_BODY=N (docs/testing.md): body N whatever the save says, for tests of a body.
    // N,M,S: M from S seconds into The World on, by the change F7 asks for (test_body_change)
    static const char* test = getenv("IMOQ_TEST_BODY");
    if (test && !g_test_changed && body_valid(atoi(test))) {
        return atoi(test);
    }
    if (!char_valid()) {
        return body_valid(g_pending) ? g_pending : 0;
    }
    int b = char_data()->body;
    if (b != kModBody) {
        return b < 18 ? b : 0;
    }
    CharDataMod* m = char_mod();
    char file[25];
    memcpy(file, m->file, 24);
    file[24] = 0;
    for (int id = 18; ModBody* mb = mod_body(id); id++) {
        if (strcmp(mb->file, file) == 0) {
            return id;
        }
    }
    if (log) {
        ps2_log("[body] the save's body %s isn't in the mods: %s's instead", file, kBodies[m->base < 18 ? m->base : 0]);
    }
    return m->base < 18 ? m->base : 0;
}

// Stores body id in the save's character (CharData::body, and CharDataMod for a mod's).
void store_body(int id)
{
    CharData* c = char_data();
    if (!c) {
        return;
    }
    if (ModBody* m = mod_body(id)) {
        c->body = kModBody;
        CharDataMod* x = char_mod();
        memset(x, 0, sizeof(*x));
        strncpy(x->file, m->file, sizeof(x->file));
        x->base = (unsigned char)m->base;
        x->cls = (unsigned char)m->cls;
    }
    else {
        c->body = (unsigned char)(id > 0 && id < 18 ? id : 0);
    }
}

// The body body() would latch, without latching it (for menus, which can come before a save).
int body_peek()
{
    return g_body >= 0 ? g_body : saved_body(false);
}

int body()
{
    if (g_body < 0) {
        g_body = saved_body(true);
        if (g_body) {
            ps2_log("[body] Kite uses %s", file_of(g_body));
        }
    }
    return g_body;
}

// A prefix's four letters ("ANM_" + them names a body's motions): its file's first four.
char* anim_name_of(char* buf, const char* file, const char* suffix)
{
    strcpy(buf, "ANM_");
    strncat(buf, file, 4);
    strcat(buf, suffix);
    return buf;
}

// "ANM_" + the body's four-letter prefix + suffix, in buf.
char* anim_name(char* buf, const char* suffix)
{
    return anim_name_of(buf, file_of(body()), suffix);
}

// Motion `name` in ccs, or null. Not GetChunkAdrsF for a mod's body: a file whose motions were
// taken out can keep their names in its name table, and those entries' chunks are junk (0x4).
ccAnmChunk* find_anim(ccStream* ccs, const char* name)
{
    for (unsigned int i = 0; ccs && i < ccs->chunkIndexNum; i++) {
        ccChunkIndex* x = &ccs->chunkIndex[i];
        if (x->path[0] == '#' || strcmp(x->name, name) != 0) {
            continue;
        }
        return x->ccstag == 0x700 ? static_cast<ccAnmChunk*>(x->chunk) : nullptr;
    }
    return 0;
}

} // namespace

ccAnmChunk* PC_FindAnim(ccStream* ccs, const char* name)
{
    return find_anim(ccs, name);
}

void game_body_set(int id) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_body_set)
{
    g_pending = id;
}

extern "C" void imoq_appearance_dirty(); // port/game/appearance.cpp

// From any thread (the overlay): change Kite's body now, by entering the current scene again.
void game_body_change(int id) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_body_change)
{
    if (body_valid(id)) {
        __atomic_store_n(&g_change, id, __ATOMIC_RELEASE);
    }
}

// The change waiting for the game to be free (for the overlay), or -1.
int game_body_change_pending() // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_body_change_pending)
{
    return __atomic_load_n(&g_change, __ATOMIC_ACQUIRE);
}

// ---- A class change a server's script asks for (player:set_class; docs/server-scripting.md) ----
// In a town, by entering it again, as a body change. What the new class can't use comes off into
// the bag: the weapon always, armour over the class's weight (the equip menu's rule). The game has
// no empty slots (its sums read the tables by them), so something takes each one's place: the best
// such piece in the bag, else the game's first. Nothing changes unless all of it fits.

void PC_KiteClass();
int PC_NetTradeOffering(); // net_trade.cpp
void PC_KeepNow();         // net_saves.cpp
bool PC_NetItemsCarried(const int* items, int n); // net_presence.cpp: a change's cost
void PC_NetBagTake(ccItemList* bag, const int* items, int n);
void PC_NetItemLine(int category, int id, int n);

namespace {

const char* const kClassNames[6] = { "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster" };
const int kArmourMax[6] = { 2, 3, 3, 3, 2, 1 }; // the heaviest armour each wears (menu.cpp: EquipmentMenuDisp)

struct ClassChange {
    bool on;
    int server, cls, ticket;
    int cost[IMOQ_EXCHANGE_ITEMS * 3], ncost; // the items it takes with it (category, id, count each)
} g_class;
unsigned g_class_asked;  // when the randomizer's rules last asked for one
bool g_class_loading; // its area is being entered again
bool g_class_made;    // made: to be saved, then answered, once the area is in

// What the change does to what Kite wears and carries, worked out on a copy of his bag.
struct ClassSwap {
    ccItemList bag[40];
    int weapon;    // the new class's
    int armour[4]; // head, body, arm, leg: the piece going on, or -1 to keep what's there
    int need;      // bag slots short (0: it all fits)
};

// The best piece of category in the bag no heavier than max (by weight, then price), or -1.
int best_in_bag(const ccItemList* bag, int category, int max)
{
    int best = -1;
    ccEquipmentParam* b = 0;
    for (int i = 0; i < 40; i++) {
        ccEquipmentParam* e = bag[i].id >= 0 && bag[i].category == category ? ccGetEquipParam(category, bag[i].id) : 0;
        if (e && e->level <= max && (!b || e->level > b->level || (e->level == b->level && e->price > b->price))) {
            b = e;
            best = bag[i].id;
        }
    }
    return best;
}

void take_one(ccItemList* bag, int category, int id)
{
    for (int i = 0; i < 40; i++) {
        if (bag[i].id == id && bag[i].category == category) {
            if (--bag[i].num <= 0) {
                bag[i].id = -1;
                bag[i].category = -1;
                bag[i].num = 0;
            }
            return;
        }
    }
}

// Whether one went in (a free slot, or a stack under 99).
bool put_one(ccItemList* bag, int category, int id)
{
    bool room = false;
    for (int i = 0; i < 40; i++) {
        if (bag[i].id == id && bag[i].category == category) {
            if (bag[i].num >= 99) {
                return false;
            }
            room = true;
            break;
        }
        room = room || bag[i].id < 0;
    }
    if (room) {
        ccAddInventoryItem({ bag, 40 }, category, id, 1);
    }
    return room;
}

ClassSwap class_swap(int cls)
{
    ClassSwap s;
    memcpy(s.bag, saveData->GetItemList(0), sizeof s.bag);
    PC_NetBagTake(s.bag, g_class.cost, g_class.ncost);
    const ccSpcParam* d = &saveData->spcParam[0];
    const int worn[4] = { d->equipment.head, d->equipment.body, d->equipment.arm, d->equipment.leg };
    // the weapon he left with that class before bags kept them (it's in no bag), else one he carries
    int left = char_valid() ? char_data()->weapon[cls] : -1;
    s.weapon = ccGetJobWeaponParam(cls, left) ? left : best_in_bag(s.bag, cls, 0);
    if (s.weapon >= 0 && s.weapon != left) {
        take_one(s.bag, cls, s.weapon);
    }
    if (s.weapon < 0) {
        s.weapon = 0;
    }
    for (int k = 0; k < 4; k++) {
        ccEquipmentParam* e = ccGetEquipParam(6 + k, worn[k]);
        s.armour[k] = -1;
        if (e && e->level > kArmourMax[cls]) {
            s.armour[k] = best_in_bag(s.bag, 6 + k, kArmourMax[cls]);
            if (s.armour[k] >= 0) {
                take_one(s.bag, 6 + k, s.armour[k]);
            }
            else {
                s.armour[k] = 0;
            }
        }
    }
    s.need = 0;
    if (ccGetJobWeaponParam(d->job, d->equipment.weapon) && !put_one(s.bag, ccGetJobWeaponCategory(d->job), d->equipment.weapon)) {
        s.need++;
    }
    for (int k = 0; k < 4; k++) {
        if (s.armour[k] >= 0 && !put_one(s.bag, 6 + k, worn[k])) {
            s.need++;
        }
    }
    return s;
}

void class_answer(int result, int need)
{
    if (g_class.server < 0) { // (the randomizer's rules ask, not a server: tried again until it's done)
        g_class.on = false;
        g_class_asked = imoq_clock_ms();
        static int told = -1; // (once each time the bag is in the way)
        if (result == IMOQ_CLASS_BAG && told != g_class.cls) {
            imoq_randomizer_note(PC_LocFormat(TR("randomizer.class_bag", "Make room in your bag to become a {0}"), { kClassNames[g_class.cls] }).c_str(), 0);
        }
        told = result == IMOQ_CLASS_BAG ? g_class.cls : -1;
        ps2_log("[class] the randomizer's change to %s: %s", kClassNames[g_class.cls], result == IMOQ_CLASS_DONE ? "done" : "not yet");
        return;
    }
    ps2_log("[class] the server's change to %s: %s", kClassNames[g_class.cls],
        result == IMOQ_CLASS_DONE ? "done" : result == IMOQ_CLASS_BAG ? "no room in the bag" : result == IMOQ_CLASS_SAME ? "already that class"
            : result == IMOQ_CLASS_PLACE ? "not in a town" : result == IMOQ_CLASS_MISSING ? "the cost isn't carried" : "busy");
    imoq_class_answer(g_class.server, g_class.ticket, result, need);
    g_class.on = false;
}

void class_log(const char* when)
{
    const ccSpcParam* d = &saveData->spcParam[0];
    const ccEquipment& q = d->equipment;
    int kinds = 0, skills = 0;
    for (int i = 0; i < 40; i++) {
        kinds += saveData->GetItemList(0)[i].id >= 0;
    }
    for (short s : saveData->skillList[0]) {
        skills += s > 0;
    }
    const ccBattleAbility& a = d->elm.battleAbility;
    ps2_log("[class] %s: %s level %d, weapon %d, armour %d %d %d %d, HP %d SP %d, atk %d def %d matk %d mdef %d, %d skills, %d kinds in the bag", when,
        d->job >= 0 && d->job < 6 ? kClassNames[d->job] : "?", d->base.level, q.weapon, q.head, q.body, q.arm, q.leg, d->maxHP, d->maxSP, a.pAtk, a.pDef,
        a.mAtk, a.mDef, skills, kinds);
}

// Whether the change waiting can be made now; if not, the server is told why.
bool class_ok()
{
    if (game->area != 0) {
        class_answer(IMOQ_CLASS_PLACE, 0);
        return false;
    }
    if (PC_NetTradeOffering()) { // (what is offered must stay as it is)
        class_answer(IMOQ_CLASS_BUSY, 0);
        return false;
    }
    if (saveData->spcParam[0].job == g_class.cls) {
        class_answer(IMOQ_CLASS_SAME, 0);
        return false;
    }
    if (!PC_NetItemsCarried(g_class.cost, g_class.ncost)) {
        class_answer(IMOQ_CLASS_MISSING, 0);
        return false;
    }
    int need = class_swap(g_class.cls).need;
    if (need > 0) {
        class_answer(IMOQ_CLASS_BAG, need);
        return false;
    }
    return true;
}

} // namespace

void game_look_get(int* look); // appearance.cpp
extern "C" void imoq_char_create(int body_id, int cls, const int* look);

// At the scene's setup, the old scene gone: what Kite carries may have changed since it was asked.
static void class_apply()
{
    g_class_loading = false;
    if (!g_class.on || !saveData || !class_ok()) {
        return;
    }
    class_log("before");
    ClassSwap s = class_swap(g_class.cls);
    ccSpcParam* d = &saveData->spcParam[0];
    int old = d->job;
    if (!char_valid()) { // (a save without the character's data is given it, as for a body)
        int look[10];
        game_look_get(look);
        imoq_char_create(saved_body(false), old, look);
        body();
    }
    memcpy(saveData->GetItemList(0), s.bag, sizeof s.bag); // (without the cost)
    for (int i = 0; i < g_class.ncost; i++) {
        const int* q = &g_class.cost[i * 3];
        if (q[0] == 15) { // (key items aren't in the bag)
            saveData->DelItem(0, 15, q[1], q[2]);
        }
    }
    for (int k = 0; k < 4; k++) {
        if (s.armour[k] >= 0) {
            saveData->ChangeEquipment(0, 6 + k, s.armour[k]); // (its skills too)
        }
    }
    CharData* c = char_data();
    c->cls = (unsigned char)g_class.cls;
    c->weapon[g_class.cls] = (short)s.weapon;
    PC_KiteClass(); // the class, its weapon and skills, the stats
    if (old >= 0 && old <= 5) {
        c->weapon[old] = -1; // (it's in the bag)
    }
    c->weapon[g_class.cls] = -1; // (it's in his hands)
    class_log("after");
    g_class_made = true;
}

static void test_body_change()
{
    static const char* test = getenv("IMOQ_TEST_BODY");
    static unsigned since;
    int from, to, seconds;
    if (!test || g_test_changed || sscanf(test, "%d,%d,%d", &from, &to, &seconds) != 3) {
        return;
    }
    if (!since) {
        since = imoq_clock_ms();
    }
    if (imoq_clock_ms() - since >= (unsigned)seconds * 1000) {
        g_test_changed = true;
        ps2_log("[body] IMOQ_TEST_BODY: body %d now", to);
        if (!char_valid()) {
            g_pending = from;
        }
        else {
            store_body(from);
        }
        game_body_change(to);
    }
}

// Each frame of the game control thread (PC_GameCtrlFrame; a scene change must be asked for
// from a game thread: it sleeps the caller's event handling): once Kite is free to move (a scene
// running, no change of scene waiting, not in battle), asks for the current scene again.
void PC_BodyFrame()
{
    if (g_changing) {
        return;
    }
    if (!g_class.on && imoq_class_order(&g_class.server, &g_class.cls, &g_class.ticket, g_class.cost, &g_class.ncost)) {
        g_class.on = true;
    }
    if (!g_class.on && !g_class_made && imoq_clock_ms() - g_class_asked >= 5000) {
        const int cls = saveData ? PC_RuleClass() : -1; // (what a randomizer says he is)
        if (cls >= 0 && cls <= 5 && saveData->spcParam[0].job != cls) {
            g_class = {};
            g_class.on = true;
            g_class.server = -1;
            g_class.cls = cls;
        }
    }
    if (g_class_made) { // (kept by the server before its script hears of it, and charges for it)
        if (!game || !saveData || game->area < 0 || game->request[0] || !game->enableReset) {
            return;
        }
        g_class_made = false;
        for (int i = 0; i < g_class.ncost; i++) {
            PC_NetItemLine(g_class.cost[i * 3], g_class.cost[i * 3 + 1], -g_class.cost[i * 3 + 2]);
        }
        PC_KeepNow();
        class_answer(IMOQ_CLASS_DONE, 0);
        return;
    }
    test_body_change();
    bool change = __atomic_load_n(&g_change, __ATOMIC_ACQUIRE) >= 0;
    if (!change && !g_class.on) {
        return;
    }
    if (!game || !saveData || game->area < 0 || game->area > 2 || game->request[0] || !game->enableReset || game->inBattle) {
        return;
    }
    if (g_class.on && class_ok()) {
        g_class_loading = true;
    }
    else if (!change) {
        return;
    }
    g_changing = 1;
    ps2_log("[body] reloading the area for the new %s", g_class_loading ? "class" : "body");
    game->ChangeScene(game->area, -2, -2, -2, -2, -2); // -2: each part as it is
}

// The scene loads again for a new body or class, and a field with it, as coming out of its dungeon
// builds it anew (world_man.cpp: WORLD_MAN::Quit).
int PC_SceneAgain()
{
    return g_changing;
}

// mother.cpp (ccSetupGameCtrl), first thing: for a body change, no previous scene, as when a save is
// loaded into the area (InitScene, then ChangeScene). Else the same scene counts as kept, and what
// lives for a whole scene (the Chaos Gate, a field's chests, ...) stays and is made again
// (entctrl.cpp: ccThEntryCtrlDelete). Done here, not when asking: the game sets the previous scene
// again in between. A dungeon does count as kept, as from room to room: the game places its chests
// and portals once (WORLD_MAN::EntryGimmick), so taken down they would be gone.
void PC_SceneTeardown()
{
    // The town Kite is in, loaded again (a story borrowed from another volume or given back:
    // net_story.cpp settle_town): as coming from another town, for the same reason.
    if (game->area == 0 && game->areaPrev == 0 && !game->CheckSceneReplace()) {
        ps2_log("[scene] town %d again: the old one taken down first", game->town);
        game->serverPrev = game->townPrev = -1;
    }
    if (!g_changing || game->area == 2) {
        return;
    }
    game->areaPrev = game->serverPrev = game->townPrev = game->fieldPrev = -1;
    game->dungeonPrev = game->floorPrev = game->blockPrev = -1;
}

// mother.cpp (ccSetupGameCtrl), after the old scene's threads are gone and before the new scene's
// files are listed: a waiting change takes effect. Only the body changes: Kite keeps his class
// and weapon (to look like the cast member a party needs, not to become them), so a character
// whose class followed its body has it fixed now, and a save without the character's data
// (made before character creation, or by the PS2) is given it with his class as it is.
static void body_apply(int id);

int g_scene_count; // scenes set up so far (PC_SceneCount)

// Scenes set up so far: what was made in one (its memory, its layers) is gone in the next.
int PC_SceneCount()
{
    return g_scene_count;
}

static int g_own_scene = -1; // the last scene loaded again for a new body or class

// Whether this scene is one: a reload of this player's own, which no party leader makes too.
int PC_SceneOwnReload()
{
    return g_own_scene == g_scene_count;
}

void PC_SceneSetup()
{
    g_scene_count++;
    if (!g_changing) {
        return;
    }
    g_changing = 0;
    g_own_scene = g_scene_count;
    int id = __atomic_exchange_n(&g_change, -1, __ATOMIC_ACQ_REL);
    if (id >= 0) {
        body_apply(id);
    }
    if (g_class_loading) {
        class_apply();
    }
}

static void body_apply(int id)
{
    g_pending = id;
    int job = saveData ? saveData->spcParam[0].job : -1;
    if (char_valid()) {
        store_body(id);
        if (char_data()->cls > 5 && job >= 0 && job <= 5) {
            char_data()->cls = (unsigned char)job;
        }
    }
    else if (saveData) {
        int look[10];
        game_look_get(look);
        imoq_char_create(id, job, look);
    }
    g_body = -1;
    body();
    imoq_appearance_dirty(); // the menu portrait follows
    ps2_log("[body] changed to %s", file_of(g_body));
}

// The save's character, for the creation screen and the look (port/game/appearance.cpp):
// 1 and its look and body if the save has one.
extern "C" int imoq_char_get(int* look, int* body_id)
{
    if (!char_valid()) {
        return 0;
    }
    for (int i = 0; i < 10; i++) {
        look[i] = char_data()->look[i];
    }
    // IMOQ_TEST_LOOK=N,N,... (docs/testing.md): these ten values whatever the save says.
    static const char* test = getenv("IMOQ_TEST_LOOK");
    int t[10];
    if (test && sscanf(test, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6], &t[7], &t[8], &t[9]) == 10) {
        memcpy(look, t, sizeof(t));
    }
    *body_id = saved_body(false);
    return 1;
}

// Creates the save's character (cls: 0-5, or -1 for the body's class; look: 10 values as
// imoq_look_set). Before Kite's first area, so his body is chosen afresh: the latch resets.
extern "C" void imoq_char_create(int body_id, int cls, const int* look)
{
    CharData* c = char_data();
    if (!c) {
        return;
    }
    memset(c, 0, sizeof(*c));
    c->magic[0] = 'P';
    c->magic[1] = 'C';
    c->magic[2] = '1';
    store_body(body_id);
    c->cls = (unsigned char)(cls >= 0 && cls <= 5 ? cls : 0xFF);
    for (int i = 0; i < 10; i++) {
        c->look[i] = (short)look[i];
    }
    for (int i = 0; i < 6; i++) {
        c->weapon[i] = -1;
    }
    g_body = -1;
    ps2_log("[body] character created: body %d, class %d", c->body, c->cls == 0xFF ? -1 : c->cls);
}

// The look changed (the overlay): the save's character keeps it too.
extern "C" void imoq_char_set_look(const int* look)
{
    if (!char_valid()) {
        return;
    }
    for (int i = 0; i < 10; i++) {
        char_data()->look[i] = (short)look[i];
    }
}

// The body actually in use this run (the overlay shows when a change waits for a restart).
int game_body_active() // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_body_active)
{
    return g_body < 0 ? -1 : g_body;
}

int PC_BodyActive()
{
    return body() != 0;
}

// sdmng.cpp (and quickstart.cpp), when a save has been loaded: Kite's body is chosen afresh from
// it (something can latch it during boot, before any save is loaded).
void PC_SaveLoaded()
{
    g_body = -1;
}

// The body file of body id (as kBodies, then the mods' bodies): "ctu1body", ...
const char* PC_BodyFile(int id)
{
    return file_of(id);
}

// How many bodies there are to choose from: the 18, then the mods'.
int PC_BodyCount()
{
    return body_count();
}

// Body id's name for lists (a mod's own; null for the 18, whose lists name their owners).
const char* PC_BodyLabel(int id)
{
    ModBody* m = mod_body(id);
    return m ? m->name : 0;
}

// The built-in body body id stands in for (whose voice, face, height and look tables).
int PC_BodyBase(int id)
{
    return base_of(id);
}

// A mod body's class (-1 for the 18: their cast members' records say).
int PC_BodyClassOf(int id)
{
    ModBody* m = mod_body(id);
    return m ? m->cls : -1;
}

// Whose body Kite uses as the cast goes (0 his own; else the cast member's id, as kBodies): a mod's
// body counts as the one it stands in for.
int PC_BodyId()
{
    return base_of(body_peek());
}

// The body Kite uses, mods' bodies counted (18 and up).
int PC_BodyIdFull()
{
    return body_peek();
}

// Kite uses a mod's body (its texture isn't a cast member's: their looks don't apply).
int PC_BodyIsMod()
{
    return mod_body(body_peek()) != 0;
}

// menu.cpp: the menu portrait row for character id (Kite in another body shows its owner's face).
int PC_NetPartyBody(int id); // port/game/net_party.cpp

int PC_FaceCastOf(int id); // port/game/net_members.cpp

int PC_FaceId(int id)
{
    if (id >= 100) { // another player (net_party.cpp): their body's face
        return PC_NetPartyBody(id);
    }
    if (id >= imoq::kTotalCharacterCount) { // another player's party member (an alias, net_members.cpp): its body's
        return PC_FaceCastOf(id);
    }
    return id == 0 && body_peek() ? base_of(body_peek()) : id;
}

namespace {
// A face's texture and palette with other pixels, at the same place in the GS. Faces share that
// place, so each is sent before it's drawn.
struct FaceCopy {
    ccTexChunk* tex;
    ccClutChunk* clut;
    ccBltData *texBlt, *clutBlt;
};

bool face_layout(const ccSprite* face)
{
    const ccTexChunk* t = face ? face->texChunk : 0;
    const ccClutChunk* c = face ? face->clutChunk : 0;
    return t && c && t->bltData && c->bltData && t->psm == 0x13 && t->mipmap == 0 && t->bltData->dataSize << 4 == 128 * 128 && c->cpsm == 0 && c->bltData->dataSize << 4 == 1024;
}

void face_copy(FaceCopy& k, const ccSprite* face, const unsigned char* indices, const unsigned int* palette)
{
    const ccTexChunk* t = face->texChunk;
    const ccClutChunk* c = face->clutChunk;
    unsigned char* texels;
    unsigned int* colours;
    if (!k.tex) {
        k.tex = (ccTexChunk*)imoq_guest_alloc(sizeof(ccTexChunk));
        k.clut = (ccClutChunk*)imoq_guest_alloc(sizeof(ccClutChunk));
        k.texBlt = (ccBltData*)imoq_guest_alloc(sizeof(ccBltData));
        k.clutBlt = (ccBltData*)imoq_guest_alloc(sizeof(ccBltData));
        texels = (unsigned char*)imoq_guest_alloc(128 * 128);
        colours = (unsigned int*)imoq_guest_alloc(1024);
    }
    else {
        texels = (unsigned char*)k.texBlt->dataAdrs;
        colours = (unsigned int*)k.clutBlt->dataAdrs;
    }
    memcpy((void*)k.tex, t, sizeof(ccTexChunk)); // the chunks as raw bytes
    memcpy((void*)k.clut, c, sizeof(ccClutChunk));
    memcpy((void*)k.texBlt, t->bltData, sizeof(ccBltData));
    memcpy((void*)k.clutBlt, c->bltData, sizeof(ccBltData));
    memcpy(texels, indices, 128 * 128);
    for (int n = 0; n < 256; n++) { // (a palette's stored order: CSM1)
        colours[(n & 0xE7) | ((n & 8) << 1) | ((n & 16) >> 1)] = palette[n];
    }
    k.texBlt->dataAdrs = (u_long128*)texels;
    k.clutBlt->dataAdrs = (u_long128*)colours;
    for (ccBltData* b : { k.texBlt, k.clutBlt }) {
        b->flag &= ~2; // always uploaded before use
        b->dupFlag = 0;
        b->next = 0;
    }
    k.tex->bltData = k.texBlt;
    k.clut->bltData = k.clutBlt;
    k.tex->dupBltData = 0;
    k.clut->dupBltData = 0;
    k.tex->dupGrpChunk = k.clut->dupGrpChunk = 0;
    k.tex->bltGrpChunk = k.clut->bltGrpChunk = 0;
    k.tex->next = 0;
    k.clut->next = 0;
}

// Other players' portraits (net/looks.h) on the menus' four face sprites: more places than sprites,
// the one longest unseen used again.
struct PeerFace {
    FaceCopy copy;
    int portrait; // its number
    unsigned seen;
};
PeerFace g_peer_faces[8];
unsigned g_peer_seen;

PeerFace* peer_face_on(const ccSprite* face)
{
    for (PeerFace& p : g_peer_faces) {
        if (p.portrait && face->texChunk == p.copy.tex) {
            return &p;
        }
    }
    return 0;
}

void peer_face(ccSprite* face, int portrait)
{
    PeerFace* to = &g_peer_faces[0];
    for (PeerFace& p : g_peer_faces) {
        if (p.portrait == portrait) {
            to = &p;
            break;
        }
        if (p.seen < to->seen) {
            to = &p;
        }
    }
    if (to->portrait != portrait) {
        static unsigned char indices[128 * 128];
        static unsigned int palette[256];
        if (!face_layout(face) || !imoq_look_portrait_copy(portrait, indices, palette)) {
            return;
        }
        face_copy(to->copy, face, indices, palette);
        to->portrait = portrait;
    }
    to->seen = ++g_peer_seen;
    face->texChunk = to->copy.tex;
    face->clutChunk = to->copy.clut;
}
} // namespace

// A mod body's own portrait (bodies.json: "portrait") on a menu's face sprite, which has just been
// given its base's.
void PC_BodyFaceOf(ccSprite* face, int body_id)
{
    static FaceCopy copies[64];
    const int i = body_id - 18;
    const unsigned char* indices;
    const unsigned int* palette;
    if (!face || !mod_body(body_id) || i < 0 || i >= 64 || !face_layout(face) || !imoq_mod_body_portrait(i, &indices, &palette)) {
        return;
    }
    if (!copies[i].tex) {
        face_copy(copies[i], face, indices, palette);
    }
    face->texChunk = copies[i].tex;
    face->clutChunk = copies[i].clut;
}

int PC_NetPortrait(int id);       // port/game/net_party.cpp: another player's (ids from 100), or 0
int PC_NetMemberPortrait(int id); // port/game/net_members.cpp: a party member's who is a player, or 0

static int portrait_of(int id)
{
    return id >= 100 ? PC_NetPortrait(id) : id >= imoq::kTotalCharacterCount ? PC_NetMemberPortrait(id) : 0;
}

// menu.cpp, once a face sprite has character id's portrait: Kite in a mod's body, or another player
// whose game shares the portrait of theirs.
void PC_BodyFace(ccSprite* face, int id)
{
    if (id == 0) {
        PC_BodyFaceOf(face, body_peek());
    }
    else if (const int portrait = face ? portrait_of(id) : 0) {
        peer_face(face, portrait);
    }
}

// menu.cpp, as a panel is drawn: whether character id's face has to be put on its sprite again (a
// shared portrait came in, changed or went).
int PC_BodyFaceChanged(ccSprite* face, int id)
{
    if (!face || !face_layout(face)) {
        return 0;
    }
    PeerFace* on = peer_face_on(face);
    if (on) {
        on->seen = ++g_peer_seen;
    }
    return portrait_of(id) != (on ? on->portrait : 0);
}

// menu.cpp (PC_MenuFaceRow), for UI mods: 100 + the mod body whose own portrait character id's
// face panel shows, 1000 + another player's portrait, or -1.
int PC_BodyFaceRow(int id)
{
    const unsigned char* indices;
    const unsigned int* palette;
    if (const int portrait = portrait_of(id)) {
        return 1000 + portrait;
    }
    const int body_id = id == 0 ? body_peek() : 0;
    return mod_body(body_id) && imoq_mod_body_portrait(body_id - 18, &indices, &palette) ? 100 + body_id - 18 : -1;
}

// sndlib.cpp: whose voice and sounds a character id uses. Kite (0) in another body uses its
// owner's: skill lines (ccWordsPlay: the voice tables follow the class; PC_SkillVoiceId below)
// and the shouts and cries his animations' notes play (ccSeSetParamSPC: those notes number the
// body owner's sounds). Story event voices go elsewhere and stay his.
int PC_VoiceId(int id)
{
    return id == 0 && body() ? base_of(body()) : id;
}

// sndlib.cpp (ccWordsPlay): whose voice says Kite's skill lines, or -1 for none. A voice only
// has lines for its own class's skills (Kite's own: Twin Blade), so a class the body owner
// doesn't have stays silent.
int PC_SkillVoiceId(int id)
{
    if (id != 0 || !saveData) {
        return id;
    }
    int voice = base_of(body());
    int voice_class = voice ? saveData->spcParam[voice].job : 0;
    return saveData->spcParam[0].job == voice_class ? voice : -1;
}

char* PC_BodyName(int spcID, char* name)
{
    return spcID == 0 && body() ? (char*)file_of(body()) : name;
}

ccAnmChunk* PC_ClassAnimBySuffix(int cls, const char* body_file, const char* suffix, ccStream* own); // below
ccAnmChunk* PC_RetargetAnim(ccAnmChunk* src, ccStream* own, const char* own_file); // below
static ccAnmChunk* mod_fallback_anim(const char* suffix, ccStream* own); // below

// Kite's animation `name` (ANM_ctu1xxxx) on his current body.
ccAnmChunk* PC_PlayerAnim(ccStream* ccsc, const char* name)
{
    const char* suffix = strlen(name) > 8 ? name + 8 : "nut2";
    // His class's own attacks, spells and skills when the body's class isn't his (issue #16).
    if (saveData) {
        if (ccAnmChunk* a = PC_ClassAnimBySuffix(saveData->spcParam[0].job, file_of(body()), suffix, ccsc)) {
            return a;
        }
    }
    if (!body()) {
        return (ccAnmChunk*)ccsc->GetChunkAdrsF(name, 0);
    }
    // hac4b is Kite's alone: move 24, used by Data Drain, Gate Hacking and other skills without a
    // motion of their own. Their timing follows its length (move 24 ends into 23 when it does), so
    // play Kite's own from his body file, which stays loaded for scenes (gcmnFileList, mother.cpp).
    // Animations bind to objects by name and the cast share skeleton names (OBJ_t0 ...), as the
    // class skill animations shared between bodies show. A spell pose only if that is missing.
    if (strcmp(suffix, "hac4b") == 0) {
        ccStream* kite = ccStream::GetCCSAdrsNE("ctu1body"); // NE: no halt if absent
        ccAnmChunk* own = kite ? (ccAnmChunk*)kite->GetChunkAdrsF(name, 1) : 0;
        if (own) {
            return PC_RetargetAnim(own, ccsc, file_of(body()));
        }
        suffix = "mag0";
    }
    static char buf[32];
    ccAnmChunk* a = find_anim(ccsc, anim_name(buf, suffix));
    // Wavemaster bodies (Wiseman, Mistral, Helba) have spell moves where the others have skills.
    if (!a && strncmp(suffix, "ski", 3) == 0) {
        a = find_anim(ccsc, anim_name(buf, suffix[3] == '2' ? "mag2" : "mag3"));
    }
    // A mod's body needn't have motions of its own: its base's and its class's, made to fit it.
    if (!a && mod_body(body())) {
        a = mod_fallback_anim(suffix, ccsc);
    }
    if (!a) {
        static int warned;
        if (warned++ < 8) {
            ps2_log("[body] %s has no %s; standing instead", file_of(body()), buf);
        }
        a = find_anim(ccsc, anim_name(buf, "nut2"));
        if (!a) {
            a = mod_fallback_anim("nut2", ccsc);
        }
        if (!a) {
            a = (ccAnmChunk*)ccsc->GetChunkAdrsF(anim_name(buf, "nut2"), 0); // (halts, naming what's missing)
        }
    }
    return a;
}

// menu.cpp: the equipment menu's 3D model's idle move (Kite's on his body; a mod's body without
// one of its own: its base's, made to fit it).
ccAnmChunk* PC_IdleAnimChunk(ccStream* ccs, int spcID, const char* name)
{
    if (spcID != 0 || !body()) {
        return (ccAnmChunk*)ccs->GetChunkAdrsF(name, 0);
    }
    char buf[32];
    ccAnmChunk* a = find_anim(ccs, anim_name(buf, "nut2"));
    return a ? a : mod_fallback_anim("nut2", ccs);
}

// Kite's class: the one chosen at creation (or fixed when his body changes: PC_SceneSetup), else,
// on a save without the character's data, his body's: the cast member's, or his own (Twin Blade).
// Set in his save record (everything reads his class from there) the first time his files are
// listed for an area after a save loads (spc.cpp, before his weapon's files are named), through
// the game's equipment rules: the old weapon's skills go (ccChangeEquipment's own test), then
// the new class and weapon, whose skills ccChangeEquipment adds. The weapon is the one he last
// had in that class (the character's data, or imoq_class.txt next to the game: an index per
// class), else the class's first, the basic one a character starts the game with (Amateur
// Blades, Basic Sword, ...): not the cast member's, which is as strong as the story has made it.
// Weapons of other classes stay in his items for when he changes back.
#include "source/common.h"
#include "source/ccSaveData.h"
#include "source/sdmng.h"

// Growth by class (online branch): a created character levels up by his class's row, not Kite's
// (the body is only a look, and changes any time). Each class's battle stats, HP and SP per level
// are its cast members' (LvUpPar: Twin Blade Kite's own, Blademaster Orca's, Heavy Blade
// BlackRose's, Heavy Axeman Piros's, Long Arm Nuke Usagimaru's, Wavemaster Mistral's); elements
// and tolerances stay Kite's for every class (the cast's are lopsided: most grow none).
#include "source/spc.h"

namespace {

struct ClassGrowth {
    short hp, sp;
    short atk[8]; // pAtk, pDef, pHit, pEva, mAtk, mDef, mHit, mEva
};
const ClassGrowth kClassGrowth[6] = {
    { 18, 3, { 5, 4, 13, 13, 4, 4, 6, 6 } },  // Twin Blade (Kite)
    { 20, 3, { 6, 6, 11, 11, 3, 3, 6, 6 } },  // Blademaster
    { 20, 3, { 7, 5, 12, 10, 3, 3, 6, 6 } },  // Heavy Blade
    { 25, 3, { 8, 4, 13, 8, 2, 3, 6, 6 } },   // Heavy Axeman
    { 20, 3, { 7, 6, 13, 12, 2, 4, 6, 6 } },  // Long Arm
    { 15, 5, { 1, 4, 10, 11, 8, 3, 12, 8 } }, // Wavemaster
};

// Class c's row, on Kite's (his elements and tolerances; a mod's LvUpPar edits of them too).
ccLevelUpTbl class_row(int c)
{
    ccLevelUpTbl t = LevelUpParamTbl[0];
    const ClassGrowth& g = kClassGrowth[c];
    t.maxHP = g.hp;
    t.maxSP = g.sp;
    short* a = &t.battleAbility.pAtk;
    for (int i = 0; i < 8; i++) {
        a[i] = g.atk[i];
    }
    return t;
}

} // namespace

// common.cpp (CheckLevelUp, LevelDown, ccSetLevelParam): the growth of character id: a created
// Kite's his class's, else the game's own.
ccLevelUpTbl* PC_LevelUpTbl(int id)
{
    static ccLevelUpTbl row;
    if (id == 0 && char_valid() && char_data()->cls <= 5) {
        row = class_row(char_data()->cls);
        return &row;
    }
    return &LevelUpParamTbl[id];
}

// Once a save loads (PC_KiteClass), a created Kite's stats are put on his class's growth: what
// every level so far gave by the growth they followed (Kite's, on a character made before this)
// becomes what his class's gives, (class row - old row) x (level - 1), so what items and the
// story added stays. Then he follows his class's row.
static void PC_GrowthRebase()
{
    if (!char_valid() || char_data()->cls > 5) {
        return;
    }
    CharData* c = char_data();
    int from = c->growth <= 5 ? c->growth : 0, to = c->cls;
    if (from == to) {
        return;
    }
    ccSpcParam* d = &saveData->spcParam[0];
    int n = d->base.level - 1;
    if (n > 0) {
        ccLevelUpTbl a = class_row(from), b = class_row(to);
        short* e = &d->elm.battleAbility.pAtk;
        short* pa = &a.battleAbility.pAtk;
        short* pb = &b.battleAbility.pAtk;
        for (int i = 0; i < 8; i++) {
            int v = e[i] + (pb[i] - pa[i]) * n;
            e[i] = (short)(v < 0 ? 0 : v > 999 ? 999 : v);
        }
        int hp = d->maxHP + (b.maxHP - a.maxHP) * n, sp = d->maxSP + (b.maxSP - a.maxSP) * n;
        d->maxHP = (short)(hp < 1 ? 1 : hp > 9999 ? 9999 : hp);
        d->maxSP = (short)(sp < 1 ? 1 : sp > 999 ? 999 : sp);
    }
    c->growth = (unsigned char)to;
    ps2_log("[body] Kite's growth: class %d's from class %d's (%d levels): HP %d, SP %d", to, from, n < 0 ? 0 : n, d->maxHP, d->maxSP);
}

void PC_KiteClass()
{
    if (!saveData) {
        return;
    }
    PC_GrowthRebase();
    ccSpcParam* d = &saveData->spcParam[0];
    ModBody* mod = mod_body(body());
    int want = mod ? mod->cls : body() ? saveData->spcParam[body()].job : 0; // (a mod's body: its bodies.json class)
    if (char_valid() && char_data()->cls <= 5) {
        want = char_data()->cls; // chosen at creation: any class on any body
    }
    static const char* test_class = getenv("IMOQ_TEST_CLASS"); // (docs/testing.md: a class on any body, for tests of class moves)
    if (test_class && test_class[0]) {
        want = atoi(test_class);
    }
    if (want < 0 || want > 5 || d->job == want || d->job < 0 || d->job > 5) {
        return;
    }
    short remembered[6];
    if (char_valid()) {
        memcpy(remembered, char_data()->weapon, sizeof(remembered));
    }
    else if (!imoq_read_file("imoq_class.txt", remembered, sizeof(remembered))) {
        for (auto& weapon : remembered) {
            weapon = -1;
        }
    }
    int old_job = d->job;
    int old_weapon = d->equipment.weapon;
    ccEquipmentParam* ep = ccGetJobWeaponParam(old_job, old_weapon);
    for (int i = 0; ep && i < 3; i++) {
        int sid = ep->skillID[i];
        if (sid != -1 && ccCheckSkillCount(&d->equipment, sid, d) < 2) {
            ccDelSkill(saveData->skillList[0], sid);
        }
    }
    remembered[old_job] = (short)old_weapon;
    // A weapon of that class: the one he last had in it, else the class's basic one.
    int weapon = remembered[want];
    if (weapon < 0) {
        weapon = 0;
    }
    d->job = want;
    d->equipment.weapon = weapon;
    ccChangeEquipment(&d->equipment, saveData->skillList[0], ccGetJobWeaponCategory(want), -1, d);
    if (char_valid()) {
        memcpy(char_data()->weapon, remembered, sizeof(remembered));
    }
    else {
        imoq_write_file("imoq_class.txt", remembered, sizeof(remembered));
    }
    ps2_log("[body] Kite's class %d -> %d, weapon %d -> %d", old_job, want, old_weapon, weapon);
}

// IMOQ_CCS_REFS=1: for each newly decoded CCS, the distinct index paths it uses (its own
// sections and '#' references into other files) with how many entries each, and how many of
// those references are still unresolved. To see what scenes (Data Drain, ...) take from Kite.
#include "system/syshelper.h"
#include "source/constants.h"

void PC_SceneKiteDecoded(ccStream* ccs); // port/game/appearance.cpp
void PC_FacesDecoded(ccStream* ccs);

static void stream_refs(ccStream* ccs);

// libccs.cpp, when a CCS has finished decoding.
void PC_StreamDecoded(ccStream* ccs)
{
    stream_refs(ccs);
    PC_SceneKiteDecoded(ccs);
    PC_FacesDecoded(ccs);
}

static void stream_refs(ccStream* ccs)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_CCS_REFS");
        on = e && *e && *e != '0';
    }
    if (!on) {
        return;
    }
    const int kMax = 24;
    const char* paths[kMax];
    int counts[kMax], unresolved[kMax];
    int n = 0;
    for (unsigned int i = 0; i < ccs->chunkIndexNum; i++) {
        ccChunkIndex* x = &ccs->chunkIndex[i];
        const char* p = x->path ? x->path : "(none)";
        int k = 0;
        while (k < n && strcmp(paths[k], p) != 0) {
            k++;
        }
        if (k == n) {
            if (n == kMax) {
                continue;
            }
            paths[n] = p;
            counts[n] = 0;
            unresolved[n] = 0;
            n++;
        }
        counts[k]++;
        unresolved[k] += x->Pending;
    }
    ps2_log("[refs] %s: %u entries", ccs->ccsName, ccs->chunkIndexNum);
    for (int k = 0; k < n; k++) {
        ps2_log("[refs]   %-24s %4d%s", paths[k], counts[k], unresolved[k] ? " (some unresolved)" : "");
    }
    // IMOQ_CCS_NAMES=a,b: also each chunk name whose path contains one of those strings.
    const char* names = getenv("IMOQ_CCS_NAMES");
    if (!names || !*names) {
        return;
    }
    for (unsigned int i = 0; i < ccs->chunkIndexNum; i++) {
        ccChunkIndex* x = &ccs->chunkIndex[i];
        if (!x->path) {
            continue;
        }
        for (const char* p = names; *p;) {
            const char* comma = strchr(p, ',');
            int len = comma ? (int)(comma - p) : (int)strlen(p);
            char want[32];
            if (len > 0 && len < 32) {
                memcpy(want, p, len);
                want[len] = 0;
                if (strstr(x->path, want)) {
                    ps2_log("[names] %s: %s : %s (tag %x)", ccs->ccsName, x->path, x->name, x->ccstag);
                    break;
                }
            }
            p += len + (comma ? 1 : 0);
        }
    }
}

#include "source/spcchar.h"

// The class's motions on any body (issue #16). A character created as one class in another
// class's body (a Natsume Blademaster) took its attacks, spells and skills from the body, so its
// skills ran to the body class's motions: a skill's hits and effects follow a track of its class's
// own timing (skill.cpp: the skill's file in xnote), while the character stays busy until the
// body's motion ends (player.cpp: moves 19-21), and attacks hit on the body's motion's notes.
// Those motions are taken from a body of the character's class instead (the cast share skeleton
// names, so a motion plays on any of them, as Kite's own Data Drain move does), and that body's
// file is loaded with the character's (spc.cpp: PC_ClassDonorLoad). The rest (standing, walking,
// running, being hit) stays the body's own.
namespace {

// A body of each class (Twin Blade ... Wavemaster: the classes' order) whose moves stand in.
const char* const kClassDonor[6] = { "ctu1body", "cbu1body", "chb1body", "cha1body", "cla1body", "cwm3body" };
const char* const kClassPrefix[6] = { "tu", "bu", "hb", "ha", "la", "wm" };

// The class of a body file ("cbu3body": Blademaster; a mod's as its bodies.json says), -1 not known.
// (another player's shared look, "n1chb1body", is a look of the body named after its number:
// port/assets/looks.cpp).
const char* look_base(const char* file)
{
    if (file && file[0] == 'n' && file[1] >= '0' && file[1] <= '9') {
        for (file++; *file >= '0' && *file <= '9'; file++) {
        }
    }
    return file;
}

int body_class(const char* file)
{
    file = look_base(file);
    for (int id = 18; file && mod_body(id); id++) {
        if (strcmp(mod_body(id)->file, file) == 0) {
            return mod_body(id)->cls;
        }
    }
    for (int c = 0; file && strlen(file) >= 3 && c < 6; c++) {
        if (file[1] == kClassPrefix[c][0] && file[2] == kClassPrefix[c][1]) {
            return c;
        }
    }
    return -1;
}

// The stand-in body file for class cls on body_file, or null when the body is of that class.
const char* donor_of(int cls, const char* body_file)
{
    int own = body_class(body_file);
    return cls >= 0 && cls < 6 && own >= 0 && own != cls ? kClassDonor[cls] : 0;
}

// The class motion of action number act (15-21: the two attacks, two spell poses, three skill
// moves), by class: a Wavemaster's skill moves are spell poses (fellow.cpp: casterMotions).
const char* class_suffix(int cls, int act)
{
    static const char* const kMelee[7] = { "atc0", "atc1", "mag0", "mag1", "ski2", "ski3", "ski4" };
    static const char* const kCaster[7] = { "atc0", "atc1", "mag0", "mag1", "mag2", "mag3", "mag3" };
    return act >= 15 && act <= 21 ? (cls == 5 ? kCaster : kMelee)[act - 15] : 0;
}

// Whether a mod's new body (or a shared look of one) has Kite's own attacks and skills: Studio
// makes a new body from his, whatever class it's for, and all his motions come along (a shared look
// must keep them: port/assets/looks.cpp, full_diff). A Heavy Blade then swung in a Twin Blade's 21
// frames, not 51. Told by their lengths, all five; his file stays loaded for every scene.
bool has_kites_moves(const char* file, ccStream* own)
{
    ccStream* kite = ccStream::GetCCSAdrsNE("ctu1body");
    if (!kite || !own || own == kite || !file) {
        return false;
    }
    for (const char* suffix : { "atc0", "atc1", "ski2", "ski3", "ski4" }) {
        char buf[32];
        ccAnmChunk* k = find_anim(kite, anim_name_of(buf, "ctu1body", suffix));
        ccAnmChunk* o = find_anim(own, anim_name_of(buf, look_base(file), suffix));
        if (!k || !o || k->frameMax != o->frameMax) {
            return false;
        }
    }
    return true;
}

} // namespace

// Another body's motion made to move this body (issue #16). A motion names the parts it moves by
// its own file's entries, and SetAnm binds them to a model's parts only through those entries;
// parts it can't bind it builds anew from the motion's file. So a motion from another body's file,
// played as it is, moved a whole copy of that body (its bones and its mesh) in the character's
// place. The copy here names this body's parts instead, matched by name (the cast share skeleton
// names: "OBJ_t0 pelvis" ...; the body's own mesh, "OBJ_cbu1body", as this body's), and parts this
// body hasn't got (another's cape bones, wings) become empty entries that nothing is built for
// and nothing moves. Kept per motion and body, built once.
namespace {

// A made motion: the chunk, then which entries keep this body's bone offsets (PC_AnmRetargetTrans).
struct RetargetChunk {
    ccAnmChunk c;
    unsigned char* keep;
    // The hips' height (issue #16: the feet sank in a taller donor's moves, floated in a shorter's).
    // The root OBJ_t0 carries where the hips are, as the donor stands; it's scaled by this body's
    // leg length over the donor's, the legs being the calf and foot offsets (thigh to knee, knee to
    // ankle) each side, the donor's as its motion gives them, this body's as its own moves left
    // them. Both are read as the parts are set: until a frame has, the hips go as the donor's.
    int root;     // the OBJ_t0 entry, or -1
    int leg[4];   // l calf, l foot, r calf, r foot entries, or -1
    float donorLeg[4], ownLeg[4];
};
const unsigned short kRetargetFlag = 0x8000; // (ccAnmChunk::flag: nothing else sets it)

struct Retarget {
    ccAnmChunk* src;
    ccAnmIndexTbl* srcTbl; // (to tell a reloaded motion at the same address)
    ccStream* own;
    ccChunkIndex* ownIndex; // (... and a reloaded body)
    ccAnmChunk* clone;
};
Retarget g_retargets[48];
int g_retarget_next;

// The entry in own named name (of tag tag, after external references), or null.
// A body's mesh name ("ckitbody" for Kite's ctu1body: not always its file's), in buf: X where one
// of its clump's parts is OBJ_X and the file has a model MDL_X, one ending in "body" first. Empty
// if none.
const char* mesh_name(ccStream* ccs, char* buf, size_t size)
{
    buf[0] = 0;
    ccClumpChunk* clump = ccs ? (ccClumpChunk*)ccs->GetChunkAdrsF("CMP_trall", 1) : 0;
    if (!clump || !clump->objIndexTbl) {
        return buf;
    }
    for (int pass = 0; pass < 2 && !buf[0]; pass++) {
        for (unsigned int i = 0; i < ccs->chunkIndexNum && !buf[0]; i++) {
            ccChunkIndex* x = &ccs->chunkIndex[i];
            const char* n = x->name;
            if (strncmp(n, "OBJ_", 4) != 0 || strncmp(n + 4, "t0", 2) == 0 || strncmp(n + 4, "dummy", 5) == 0) {
                continue;
            }
            size_t len = strlen(n);
            if (pass == 0 && (len < 8 || strcmp(n + len - 4, "body") != 0)) {
                continue;
            }
            bool part = false;
            for (unsigned int k = 0; k < clump->objNum && !part; k++) {
                part = clump->objIndexTbl[k] == x;
            }
            char mdl[sizeof(x->name) + 4];
            snprintf(mdl, sizeof(mdl), "MDL_%s", n + 4);
            if (part && ccs->GetChunkAdrsF(mdl, 1)) {
                snprintf(buf, size, "%s", n + 4);
            }
        }
    }
    return buf;
}

// A file holds a set of parts per source file (its model's, each motion's: "c\\bu3\\max\\cbu3bod1.max",
// "c\\bu3\\anm\\cbu3atc0.max") under the same names. The body's model, its clump (CMP_trall), is
// made of its model file's: those first, or the motion moves a motion file's copy that nothing
// draws (a body whose own motions were taken out, where nothing else has bound its parts yet).
ccChunkIndex* find_index(ccStream* own, const char* name, unsigned short tag)
{
    const char* model_path = 0;
    ccClumpChunk* clump = (ccClumpChunk*)own->GetChunkAdrsF("CMP_trall", 1);
    if (clump && clump->objNum && clump->objIndexTbl && clump->objIndexTbl[0]) {
        model_path = clump->objIndexTbl[0]->path;
    }
    for (int pass = model_path ? 0 : 1; pass < 2; pass++) {
        for (unsigned int i = 0; i < own->chunkIndexNum; i++) {
            ccChunkIndex* x = &own->chunkIndex[i];
            if (strcmp(x->name, name) != 0 || (pass == 0 && (!x->path || strcmp(x->path, model_path) != 0))) {
                continue;
            }
            ccChunkIndex* r = ccGetExternalIndex(x);
            if (r && r->ccstag == tag) {
                return x;
            }
        }
    }
    return 0;
}

} // namespace

// A part's place (tr, as the motion gives it) in a made motion as this body takes it, own being
// where the body's own moves left it: a bone keeps its own offset (RetargetChunk::keep), the hips'
// root goes as high as this body's legs reach (RetargetChunk::root). Returns whether tr changed.
int PC_AnmRetargetTrans(const ccAnmChunk* chunk, unsigned int i, float* tr, const float* own)
{
    if (!chunk || !(chunk->flag & kRetargetFlag) || i >= chunk->indexNum) {
        return 0;
    }
    RetargetChunk* rc = (RetargetChunk*)chunk;
    if (rc->keep[i]) {
        for (int k = 0; k < 4; k++) {
            if (rc->leg[k] == (int)i) {
                rc->donorLeg[k] = sqrtf(tr[0] * tr[0] + tr[1] * tr[1] + tr[2] * tr[2]);
                rc->ownLeg[k] = sqrtf(own[0] * own[0] + own[1] * own[1] + own[2] * own[2]);
            }
        }
        tr[0] = own[0];
        tr[1] = own[1];
        tr[2] = own[2];
        return 1;
    }
    if ((int)i != rc->root) {
        return 0;
    }
    float d = 0, o = 0;
    for (int k = 0; k < 4; k++) {
        d += rc->donorLeg[k];
        o += rc->ownLeg[k];
    }
    if (d <= 0.001f || o <= 0.001f) {
        return 0;
    }
    float scale = o / d;
    if (scale < 0.5f || scale > 2.0f) {
        return 0; // (not legs as a body has them: left as the donor's)
    }
    static int logged;
    if (logged < 8 && fabsf(scale - 1.0f) > 0.01f) {
        logged++;
        ps2_log("[body] %s's hips at %.3f of its height on %s (legs %.2f, its %.2f)", chunk->stream ? chunk->stream->ccsName : "?", scale,
            chunk->index ? chunk->index->name : "?", o, d);
    }
    tr[0] *= scale;
    tr[1] *= scale;
    tr[2] *= scale;
    return 1;
}

ccAnmChunk* PC_RetargetAnim(ccAnmChunk* src, ccStream* own, const char* own_file)
{
    if (!src || !own || src->stream == own || !own->chunkIndex) {
        return src;
    }
    for (Retarget& r : g_retargets) {
        if (r.clone && r.src == src && r.srcTbl == src->indexTbl && r.own == own && r.ownIndex == own->chunkIndex) {
            return r.clone;
        }
    }
    const char* src_file = src->stream->ccsName; // "cbu1body" (the stream's name: the file's)
    unsigned int n = src->indexNum;
    // One block: the table, the parent numbers, then the empty entries (16-byte aligned).
    size_t tbl = (n * sizeof(ccAnmIndexTbl) + 15) & ~(size_t)15;
    size_t par = (n * sizeof(int) + 15) & ~(size_t)15;
    char* block = (char*)ps2_malloc(tbl + par + n * sizeof(ccChunkIndex) + n); // (not the game's heap, which areas reset; 16-byte aligned on x64)
    if (!block) {
        return src;
    }
    memset(block, 0, tbl + par + n * sizeof(ccChunkIndex) + n);
    ccAnmIndexTbl* t = (ccAnmIndexTbl*)block;
    int* parents = (int*)(block + tbl);
    ccChunkIndex* dummies = (ccChunkIndex*)(block + tbl + par);
    unsigned char* keep = (unsigned char*)(dummies + n);
    static char kEmpty[1] = "";
    int matched = 0;
    int root = -1, leg[4] = { -1, -1, -1, -1 };
    char src_mesh[32], own_mesh[32];
    mesh_name(src->stream, src_mesh, sizeof(src_mesh));
    mesh_name(own, own_mesh, sizeof(own_mesh));
    // A body's bone lengths are only in its own motions (its file has no rest pose: a part's
    // matrix is whatever a motion last set, identity until then). Its own stand (nut2), the first
    // move it plays, sets them; a body without one (a mod's) takes the motion's lengths, its
    // base's: else every bone would sit at its parent's place.
    char idle[40];
    bool own_pose = own_file && find_anim(own, anim_name_of(idle, look_base(own_file), "nut2"));
    for (unsigned int i = 0; i < n; i++) {
        ccChunkIndex* si = src->indexTbl[i].index;
        ccChunkIndex* sr = ccGetExternalIndex(si);
        ccChunkIndex* hit = 0;
        if (sr) {
            char name[sizeof(si->name) + 8];
            strncpy(name, si->name, sizeof(si->name));
            name[sizeof(si->name)] = 0;
            // The body's own parts are named after its mesh (Kite's "ckitbody") or its file: the
            // other body's name for this one's.
            const char* from[2] = { src_mesh, src_file };
            const char* to[2] = { own_mesh, own_file };
            for (int k = 0; k < 2; k++) {
                char* at = from[k][0] && to[k] && to[k][0] ? strstr(name, from[k]) : 0;
                size_t sl = at ? strlen(from[k]) : 0, ol = at ? strlen(to[k]) : 0;
                if (at && strlen(name) - sl + ol < sizeof(si->name)) {
                    memmove(at + ol, at + sl, strlen(at + sl) + 1);
                    memcpy(at, to[k], ol);
                    break;
                }
            }
            hit = find_index(own, name, sr->ccstag);
            if (!hit && strncmp(name, "EXT_", 4) == 0) { // (a body with no motions has no EXT_ entries for its mesh)
                memcpy(name, "OBJ_", 4);
                hit = find_index(own, name, sr->ccstag);
            }
        }
        if (hit) {
            t[i].index = hit;
            t[i].ctrl = src->indexTbl[i].ctrl;
            matched++;
            // Bones turn as the motion says but keep this body's lengths. Not the roots: they
            // carry where the whole body goes (OBJ_t0: the hips' place; trall, footsteps).
            // (Named OBJ_ or, in a motion file, EXT_: the part's name is after the prefix. Matching
            // only OBJ_ kept the motion files' roots too, the hips held where the body's own stand
            // left them while the legs bent: issue #16's floating and sinking feet.)
            const char* part = si->name + 4;
            keep[i] = own_pose && sr->ccstag == 0x100 && strcmp(part, "trall") != 0 && strcmp(part, "t0") != 0 && strcmp(part, "t0 footsteps") != 0;
            if (own_pose && sr->ccstag == 0x100 && strcmp(part, "t0") == 0) {
                root = (int)i;
            }
            static const char* const kLeg[4] = { " l calf", " l foot", " r calf", " r foot" };
            size_t nl = strnlen(si->name, sizeof(si->name));
            for (int k = 0; k < 4 && keep[i]; k++) {
                size_t kl = strlen(kLeg[k]);
                if (nl > kl && memcmp(si->name + nl - kl, kLeg[k], kl) == 0) {
                    leg[k] = (int)i;
                }
            }
        }
        else {
            dummies[i].path = kEmpty;
            memcpy(dummies[i].name, si->name, sizeof(si->name));
            dummies[i].ccstag = 0; // (no part: SetAnm builds nothing, no control moves it)
            t[i].index = &dummies[i];
            t[i].ctrl = 0;
        }
        parents[i] = -1;
    }
    // Parents as this body's file gives them (ccStream::MakeAnimeIndex does the same for its own).
    for (unsigned int i = 0; i < n; i++) {
        switch (t[i].index->ccstag) {
        case 0x100:
        case 0xA00:
        case 0xE00:
        case 0xD00: {
            ccCoordChunk* coord = (ccCoordChunk*)t[i].index->chunk;
            ccChunkIndex* p = coord ? coord->parentIndex : 0;
            for (unsigned int j = 0; p && j < n; j++) {
                if (t[j].index == p) {
                    parents[i] = (int)j;
                    break;
                }
            }
            break;
        }
        }
    }
    RetargetChunk* rc = (RetargetChunk*)ps2_malloc(sizeof(RetargetChunk));
    if (!rc) {
        ps2_free(block);
        return src;
    }
    ccAnmChunk* c = &rc->c;
    memcpy((void*)c, (void*)src, sizeof(ccAnmChunk));
    c->flag |= kRetargetFlag;
    rc->keep = keep;
    rc->root = root;
    for (int k = 0; k < 4; k++) {
        rc->leg[k] = leg[k];
        rc->donorLeg[k] = rc->ownLeg[k] = 0;
    }
    c->next = 0;
    c->indexTbl = t;
    c->parentTbl = parents;
    Retarget& slot = g_retargets[g_retarget_next];
    g_retarget_next = (g_retarget_next + 1) % (int)(sizeof(g_retargets) / sizeof(g_retargets[0]));
    // (a clone pushed out may still be playing: kept, not freed; 48 motions cover a party's)
    slot = { src, src->indexTbl, own, own->chunkIndex, c };
    static int logged;
    if (logged++ < 16) {
        ps2_log("[body] %s's %s moves %s: %d of %u parts (hips %d, legs %d %d %d %d)", src_file, src->index ? src->index->name : "?", own_file, matched, n,
            root, leg[0], leg[1], leg[2], leg[3]);
    }
    return c;
}

// Class cls's motion for action number act on a body from body_file, or null where the body's own
// stays (its own class, not a class motion, the stand-in's file not loaded).
ccAnmChunk* PC_ClassAnim(int cls, const char* body_file, int act, ccStream* own)
{
    const char* donor = donor_of(cls, body_file);
    const char* suffix = class_suffix(cls, act);
    if (!suffix) {
        return 0;
    }
    if (!donor) {
        if (cls < 1 || cls > 5 || !has_kites_moves(body_file, own)) {
            return 0;
        }
        donor = kClassDonor[cls];
    }
    ccStream* d = ccStream::GetCCSAdrsNE(donor);
    char name[24];
    strcpy(name, "ANM_");
    strncat(name, donor, 4);
    strcat(name, suffix);
    ccAnmChunk* a = d ? (ccAnmChunk*)d->GetChunkAdrsF(name, 1) : 0;
    if (!a) {
        static int warned;
        if (warned++ < 8) {
            ps2_log("[body] no %s for a %s body (%s %s); its own move instead", name, body_file, donor, d ? "has none" : "not loaded");
        }
        return 0;
    }
    return PC_RetargetAnim(a, own, body_file);
}

// The same by Kite's animation names (player.cpp's table: ANM_ctu1atc0 ...).
ccAnmChunk* PC_ClassAnimBySuffix(int cls, const char* body_file, const char* suffix, ccStream* own)
{
    static const char* const kSuffix[7] = { "atc0", "atc1", "mag0", "mag1", "ski2", "ski3", "ski4" };
    for (int i = 0; i < 7; i++) {
        if (strcmp(suffix, kSuffix[i]) == 0) {
            return PC_ClassAnim(cls, body_file, 15 + i, own);
        }
    }
    return 0;
}

// fellow.cpp: a party member's motion for action number act, its record's class on its body (a
// player's member in another class's body: issue #16), else its own name's.
ccAnmChunk* PC_FellowAnim(ccChar* c, ccStream* ccsc, const char* name, int act)
{
    if (c && c->base && c->base->ccsname) {
        if (ccAnmChunk* a = PC_ClassAnim(((ccSpcParam*)c->base)->job, c->base->ccsname, act, ccsc)) {
            return a;
        }
    }
    return (ccAnmChunk*)ccsc->GetChunkAdrsF(name, 0);
}

// A move a mod's body lacks: its class's stand-in's for attacks, spells and skills, else its
// base's (Kite's for most), made to fit it; null if neither file has it (or isn't loaded).
static ccAnmChunk* mod_fallback_anim(const char* suffix, ccStream* own)
{
    ModBody* m = mod_body(body());
    if (!m) {
        return 0;
    }
    int cls = saveData && saveData->spcParam[0].job <= 5 ? saveData->spcParam[0].job : m->cls;
    bool class_move = strncmp(suffix, "atc", 3) == 0 || strncmp(suffix, "mag", 3) == 0 || strncmp(suffix, "ski", 3) == 0;
    const char* order[2] = { kBodies[m->base], kClassDonor[cls] };
    if (class_move) {
        order[0] = kClassDonor[cls];
        order[1] = kBodies[m->base];
    }
    for (const char* file : order) {
        ccStream* src = ccStream::GetCCSAdrsNE(file);
        if (!src) {
            continue;
        }
        char buf[32];
        ccAnmChunk* a = (ccAnmChunk*)src->GetChunkAdrsF(anim_name_of(buf, file, suffix), 1);
        if (!a && strncmp(suffix, "ski", 3) == 0) { // (Wavemaster bodies: spell moves for skills)
            a = (ccAnmChunk*)src->GetChunkAdrsF(anim_name_of(buf, file, suffix[3] == '2' ? "mag2" : "mag3"), 1);
        }
        if (a) {
            return PC_RetargetAnim(a, own, m->file);
        }
    }
    return 0;
}

// spc.cpp: the other body files character spcID needs loaded with its own, the k-th (from 0), null
// past the last: the stand-in for its class when that isn't its body's (issue #16), and for a mod's
// body its base and its class's stand-in (what moves it lacks come from: mod_fallback_anim). Kite's
// own file stays loaded for every scene (mother.cpp's common list), so it's never named. The file
// lists count references, so these are added and deleted wherever the body is (ccAddFileListOne,
// LoadBodyCcs, DelBodyCcs), and one shared by two members stays while either needs it.
const char* PC_BodyExtraFile(int spcID, int k)
{
    if (spcID < 0 || k < 0) {
        return 0;
    }
    ccSpcParam* p = ccGetCharParam((unsigned short)spcID);
    if (!p) {
        return 0;
    }
    const char* files[2] = { 0, 0 };
    int n = 0;
    ModBody* m = spcID == 0 ? mod_body(body()) : 0;
    if (m) {
        int cls = p->job <= 5 ? p->job : m->cls;
        const char* base = kBodies[m->base];
        if (strcmp(base, kBodies[0]) != 0) {
            files[n++] = base;
        }
        if (strcmp(kClassDonor[cls], kBodies[0]) != 0 && strcmp(kClassDonor[cls], base) != 0) {
            files[n++] = kClassDonor[cls];
        }
    }
    else {
        const char* file = PC_BodyName(spcID, const_cast<char*>(p->base.ccsname));
        const char* d = donor_of(p->job, file);
        if (!d && look_base(file) != file && p->job >= 0 && p->job < 6) {
            d = kClassDonor[p->job]; // (a shared look may have Kite's moves: has_kites_moves)
        }
        if (d && strcmp(d, kBodies[0]) != 0) {
            files[n++] = d;
        }
    }
    return k < n ? files[k] : 0;
}
