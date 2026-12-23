// Town presence (docs/online.md, milestone 2): other players in the same town appear as town
// avatars (ccRtownPC, rtownnpc.cpp) with their body, steered by the network.
//
// Each frame of the game control thread (gamectrl.cpp: PC_GameCtrlFrame) this sends Kite's look
// and where he is (port/net/online.cpp), and for every other player in the same town keeps one
// avatar: the cast member's event NPC entry (EVSPC.., which builds a town avatar from a body file),
// given the player's body file and its own copy of the name. rtownnpc.cpp asks here for the
// avatar's animations (PC_NetAvatarSetup: the body's idle, walk and run) and each frame whether it
// is a network avatar (PC_NetAvatarMain: placed from the network instead of its own AI).
#include "portability.h"
#include "pc_hud.h"
#include "pc_loc.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/spcchar.h"
#include "source/spc.h"
#include "source/common.h"
#include "source/entctrl.h"
#include "source/enetable.h"
#include "source/rtownnpc.h"
#include "source/filelib.h"
#include "source/gamectrl.h"
#include "source/effect.h"
#include "source/player.h"
#include "source/menu.h"
#include "source/world_man.h"
#include "source/dungeon.h"
#include "source/ccSaveData.h"
#include "source/sdmng.h"
#include "source/message.h"
#include "source/event.h"
#include "source/sndlib.h"
#include "system/font.h"
#include "system/syslayer.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "string.h"
#include "stdio.h"
#include "math.h"
#include "../net/presence.h"

extern "C" int imoq_owner_is_server(void); // port/net: the field's owner is a server
extern "C" void ps2_log(const char* fmt, ...);
extern "C" void imoq_look_get(int* look);
extern "C" int imoq_look_body(int peer, int body, char* out, int size); // port/net/looks.cpp
extern "C" void imoq_looks_self(int body, int english);
int PC_BodyId(); // port/game/body.cpp
int PC_BodyIdFull(); // port/game/body.cpp: a mod's new body counted (18 and up)
extern "C" int imoq_look_own_colours(const char* stream); // port/net/looks.cpp
int PC_AvatarLook(int slot, ccClump* clump, int body, const short* look); // port/game/appearance.cpp
void PC_AvatarRecolour(int slot, const short* look);
const char* PC_BodyFile(int id);
void PC_NetMembersFrame(); // port/game/net_members.cpp: other players in the party as party members
void PC_NetActionsFrame(); // port/game/net_actions.cpp: their actions and conditions on them
void PC_NetEnemiesFrame(); // port/game/net_enemies.cpp: the leader's enemies
void PC_NetTradeFrame();   // port/game/net_trade.cpp: trades
void PC_NetMoveFrame();    // port/game/net_move.cpp: an mmo server's staff moving Kite
void PC_NetMoveCancel();
int PC_NetMemberPeer(int peer);
int PC_NetMemberIs(ccChar* c);
void PC_NetMembersLeaveAll();
ccChar* PC_NetMemberChar(int k, int* body, const char** name, int* peer);

// filelib.cpp: an avatar's files may be ones Kite or a party member loaded, which changing weapons
// or leaving the party would free under it.
void PC_FileHold(ccStream* stream);

int PC_DungeonDoorInto(DUNGEON* d, int target, float* door); // dungeon.cpp

namespace {

const int kSlots = IMOQ_AVATAR_SLOTS;    // other players' avatars and a server's script NPCs (docs/server-scripting.md)
const int kPlayerSlots = IMOQ_MAX_REMOTES; // (the rest: script NPCs)

// The event NPC whose entry builds each body's avatar (npcTbl: EVSPC..); Kite, Mia and Orca have
// none and borrow Aura's (136): the avatar is given the body file either way.
// The top of each body's model, hair and hats included (game units above its feet; from the rest
// pose of the decomp's glTF export, tools/look_server.py): the name goes just above it.
const float kBodyTop[18] = { 129, 181, 172, 182, 172, 193, 163, 139, 187, 182, 149, 135, 157, 158, 178, 156, 156, 214 };
const float kNameAbove = 20.0f;

// A script NPC may also be one of the towns' shopkeepers (CTR1.CCS to CTR4.CCS; the first is the game's
// Administrator too): no player's body, so no look, weapon or walk of one.
const int kShopBody = IMOQ_NPC_SHOP_BODY;
const float kShopTop[IMOQ_NPC_SHOP_BODIES] = { 185, 185, 185, 185 };

bool body_known(int peer, int body)
{
    return body >= 0 && (body < 18 || (peer >= IMOQ_NPC_PEER_BASE && body >= kShopBody && body < kShopBody + IMOQ_NPC_SHOP_BODIES));
}

float body_top(int body)
{
    return body >= kShopBody ? kShopTop[body - kShopBody] : kBodyTop[body];
}

const int kBodyNpc[18] = { 136, 136, 136, 128, 129, 130, 131, 132, 168, 133, 134, 169, 170, 171, 172, 173, 135, 174 };

struct Slot {
    int peer;              // -1: free
    int body;
    ccRtownPC* pc;
    ccEntryCtrl* owner;    // the entry controller it was made in (a new scene drops them all)
    ccNpcParam param;      // its own copy, for the player's name
    char name[32];
    char anm[3][32];       // walk, run, idle (anmTbl order: [2] is the first one played)
    const char* anmTbl[3];
    int act;               // current animation (-1 none yet)
    imoq_avatar_state target;
    short look[10];        // the look it wears
    int warp;              // frames into gating in (> 0) or out (< 0); 0 neither
    bool leaving;          // gating out: removed when its warp ends
    int job, weapon;       // the weapon it holds (class, id; -1 none)
    char shared[32];       // the shared look its body is (port/net/looks.cpp: its stream's name), "" the game's own
    ccKanji* tag;          // the name over its head (kept between avatars)
};
Slot g_slots[kSlots];
bool g_init;
int g_creating = -1; // the slot being made (PC_NetAvatarSetup)
int g_frame;

void init()
{
    if (g_init) {
        return;
    }
    g_init = true;
    for (int i = 0; i < kSlots; i++) {
        g_slots[i].peer = -1;
        g_slots[i].pc = 0;
        g_slots[i].tag = 0;
    }
}

Slot* slot_of(ccRtownPC* pc)
{
    for (int i = 0; i < kSlots; i++) {
        if (g_slots[i].peer >= 0 && g_slots[i].pc == pc) {
            return &g_slots[i];
        }
    }
    return 0;
}

// Whether obj is still one of the entry controller's NPCs (events may delete NPCs).
bool alive(ccEntryObj* obj)
{
    if (!g_entCtrl) {
        return false;
    }
    ccEntryObj* o = g_entCtrl->npcHead;
    for (int i = 0; i < g_entCtrl->npcNum && o; i++, o = o->next) {
        if (o == obj) {
            return true;
        }
    }
    return false;
}

void drop(Slot& s)
{
    if (s.pc && s.owner == g_entCtrl && alive(s.pc)) {
        g_entCtrl->deleteNpc(s.pc);
    }
    s.pc = 0;
    s.peer = -1;
    s.warp = 0;
    s.leaving = false;
}

// The body's file, loading it into the scene if nothing has (as a party member joining does):
// the player's shared look of it when one is in (shared: its stream's name, else ""), else the
// game's own.
ccStream* body_stream(int peer, int body, char* shared)
{
    char shop[8];
    sprintf(shop, "ctr%d", (body - kShopBody + 1) & 7);
    const char* file = body >= kShopBody ? shop : PC_BodyFile(body); // "cbu5body"
    shared[0] = 0;
    if (body < kShopBody && imoq_look_body(peer, body, shared, 32)) {
        file = shared; // "n4cbu5body": a file of its own, made by this game from its own data
    }
    ccStream* ccs = ccStream::GetCCSAdrsNE(file);
    if (ccs) {
        return ccs;
    }
    static char name[32];
    static ccFileList fl;
    sprintf(name, "%s.CCS", file);
    for (char* c = name; *c; c++) {
        *c = (*c >= 'a' && *c <= 'z') ? (char)(*c - 32) : *c;
    }
    fl.category = body >= kShopBody ? 11 : 9;
    fl.name = name;
    ccLoadFLAddOne(&fl);
    return ccStream::GetCCSAdrsNE(file);
}

// Puts weapon (of class job) in the avatar's hands as the game does for party members (spc.cpp:
// the weapon setup in ccSpcChar): Twin Blade a model in each hand ("r", "l"), Heavy Axe the left
// hand, the rest the right. The weapon's file is loaded into the scene if nothing has. The
// avatar's destructor (rtownnpc.cpp: ccDestRtpc) frees the models.
void hold_weapon(ccRtownPC* pc, int job, int weapon)
{
    if (job < 0 || job > 5 || weapon < 0) {
        return;
    }
    ccEquipmentParam* ep = ccGetJobWeaponParam(job, weapon);
    if (!ep || !ep->ccsname || !ep->ccsname[0]) {
        return;
    }
    ccStream* ccs = ccStream::GetCCSAdrsNE(ep->ccsname);
    if (!ccs) {
        static ccFileList fl;
        fl.category = 7;
        fl.name = ep->ccsname;
        ccLoadFLAddOne(&fl);
        ccs = ccStream::GetCCSAdrsNE(ep->ccsname);
    }
    if (!ccs) {
        ps2_log("[presence] weapon %s did not load", ep->ccsname);
        return;
    }
    PC_FileHold(ccs);
    pc->objHandL = (ccObj*)pc->clump->GetObjAdrsF("OBJ_t0 l hand", 1, 0);
    pc->objHandR = (ccObj*)pc->clump->GetObjAdrsF("OBJ_t0 r hand", 1, 0);
    char name[64];
    ccModelChunk* c;
    switch (job) {
    case 0: // Twin Blade
        ccMakeModelName(name, ccs->ccsName, 1);
        if ((c = (ccModelChunk*)ccs->GetChunkAdrsF(name, 1)) && pc->objHandR) {
            pc->weaponR = new ccModel(c, 0, 0);
            pc->objHandR->SetModel(pc->weaponR);
        }
        ccMakeModelName(name, ccs->ccsName, 2);
        if ((c = (ccModelChunk*)ccs->GetChunkAdrsF(name, 1)) && pc->objHandL) {
            pc->weaponL = new ccModel(c, 0, 0);
            pc->objHandL->SetModel(pc->weaponL);
        }
        break;
    case 3: // Heavy Axe
        ccMakeModelName(name, ccs->ccsName, 0);
        if ((c = (ccModelChunk*)ccs->GetChunkAdrsF(name, 1)) && pc->objHandL) {
            pc->weaponL = new ccModel(c, 0, 0);
            pc->objHandL->SetModel(pc->weaponL);
        }
        break;
    default:
        ccMakeModelName(name, ccs->ccsName, 0);
        if ((c = (ccModelChunk*)ccs->GetChunkAdrsF(name, 1)) && pc->objHandR) {
            pc->weaponR = new ccModel(c, 0, 0);
            pc->objHandR->SetModel(pc->weaponR);
        }
        break;
    }
}

void gate_in(Slot& s); // the warp: below

bool create(Slot& s, const imoq_remote& r)
{
    ccStream* ccs = body_stream(r.peer, r.body, s.shared);
    if (!ccs) {
        ps2_log("[presence] %s: body %d's file did not load", r.name, r.body);
        return false;
    }
    PC_FileHold(ccs);
    const bool shop = r.body >= kShopBody;
    char shop_file[8];
    sprintf(shop_file, "ctr%d", (r.body - kShopBody + 1) & 7);
    const char* file = shop ? shop_file : PC_BodyFile(r.body);
    // (a shopkeeper only stands: it has no walk)
    sprintf(s.anm[0], shop ? "ANM_%.4snut0" : "ANM_%.4swal0", file);
    sprintf(s.anm[1], shop ? "ANM_%.4snut0" : "ANM_%.4srun0", file);
    sprintf(s.anm[2], shop ? "ANM_%.4snut0" : "ANM_%.4snut2", file);
    for (int k = 0; k < 3; k++) {
        s.anmTbl[k] = s.anm[k];
    }
    int id = shop ? 136 : kBodyNpc[r.body];
    ccEntry& e = npcTbl[id].entry;
    ccStream* saved = e.ccsc;
    e.ccsc = ccs;
    ccEntryParam ep;
    ep.type = 2;
    ep.id = id;
    ep.area = game->area;
    ep.areaNum = game->area == 0 ? game->town : game->area == 1 ? game->field : game->dungeon;
    ep.floor = game->floor;
    ep.block = game->block;
    ep.entRoot = -1;
    ep.param[0] = -1;
    ep.param[1] = 0; // (Super-ROM: not a story event NPC; -1 sent it down the TV NPCs' path)
    ep.param[2] = 0;
    for (int k = 0; k < 3; k++) {
        ep.pos[k] = r.state.pos[k];
        ep.dirc[k] = r.state.dir[k];
    }
    g_creating = (int)(&s - g_slots);
    ccEntryObj* obj = g_entCtrl->entryObject(&ep);
    g_creating = -1;
    e.ccsc = saved;
    if (!obj) {
        static int logged;
        if (logged++ < 8) {
            ps2_log("[presence] %s: the town couldn't make an avatar from NPC entry %d (body %d)", r.name, id, r.body);
        }
        return false;
    }
    if (r.peer < IMOQ_NPC_PEER_BASE) {
        ccDeleteCmnd(obj);
    }
    else {
        ccEntryCmnd(obj); // a script NPC is one the action button reaches (PC_ScriptNpcTalk); town NPCs' own code adds them, which avatars skip
    }
    // Others walk through each other in town, as players do online.
    obj->bodyHit.SetHitSW(0);
    s.pc = (ccRtownPC*)obj;
    s.owner = g_entCtrl;
    s.peer = r.peer;
    s.body = r.body;
    s.act = 2;
    snprintf(s.name, sizeof s.name, "%s", r.name);
    s.param = *ccGetNpcParam(id);
    s.param.base.name = s.name;
    // The game puts chat bubbles at 0.9 of a character's height (message.cpp: ccChatMsg::Disp):
    // put theirs over the name, which sits just above the model's top.
    s.param.base.height = (body_top(r.body) + kNameAbove + 45.0f) / 0.9f;
    s.pc->base = &s.param.base;
    s.target = r.state;
    for (int k = 0; k < 10; k++) {
        s.look[k] = r.look[k];
    }
    s.job = r.job;
    s.weapon = r.weapon;
    hold_weapon(s.pc, r.job, r.weapon); // first: the weapon is coloured with the rest
    // (a mod's new body, shared as its base's look, keeps its colours as on its player's game)
    PC_AvatarLook((int)(&s - g_slots), s.pc->clump, shop || imoq_look_own_colours(s.shared) ? -1 : r.body, s.look);
    if (r.peer < IMOQ_NPC_PEER_BASE) {
        gate_in(s); // (a script NPC is simply there: no warp)
    }
    ps2_log("[presence] %s appears in the %s as %s", r.name, game->area == 0 ? "town" : game->area == 1 ? "field" : "dungeon", s.shared[0] ? s.shared : file);
    return true;
}

// The game's gate warp on an avatar (fellow.cpp: a party member's actions 12 and 13): the
// effect and its sound at once, then the avatar fades over frames 20 to 40, in or out. The
// effect sizes itself from the character's height: the model's top here (the avatar carries a
// taller one for chat bubbles).
const int kWarpStart = 20, kWarpEnd = 40, kWarpDone = 46;

void warp_effect(Slot& s)
{
    float h = s.param.base.height;
    s.param.base.height = body_top(s.body);
    effTransfer(s.pc);
    s.param.base.height = h;
}

void gate_in(Slot& s)
{
    s.warp = 1;
    s.leaving = false;
    s.pc->transrate = 0.0f;
    warp_effect(s);
}

void gate_out(Slot& s)
{
    if (s.leaving) {
        return;
    }
    s.leaving = true;
    s.warp = 1;
    warp_effect(s);
    ps2_log("[presence] %s gates out", s.name);
}

// Each frame: the fade, and removing an avatar whose warp out has ended.
void step_warps()
{
    for (int i = 0; i < kSlots; i++) {
        Slot& s = g_slots[i];
        if (s.peer < 0 || !s.pc || !s.warp) {
            continue;
        }
        s.warp++;
        float t = s.warp <= kWarpStart ? 0.0f : s.warp >= kWarpEnd ? 1.0f : (float)(s.warp - kWarpStart) / (kWarpEnd - kWarpStart);
        s.pc->transrate = s.leaving ? 1.0f - t : t;
        if (s.warp >= kWarpDone) {
            if (s.leaving) {
                drop(s);
            }
            else {
                s.warp = 0;
                s.pc->transrate = 1.0f;
            }
        }
    }
}

// The player's name over each avatar, placed as the game's chat puts lines over characters
// (message.cpp: ccChatMsg::Disp): when on screen and near Kite.
ccLayer* g_names; // their own 2D layer: over the world, under the map (50) and menus

ccKanji* g_member_tags[2]; // party members' (port/game/net_members.cpp)

void draw_tag(ccKanji*& tag, ccChar* me, ccChar* c, int body, const char* name, int peer)
{
    float dx = c->pos[0] - me->pos[0], dy = c->pos[1] - me->pos[1];
    if (dx * dx + dy * dy > 1500.0f * 1500.0f) {
        return;
    }
    sceVu0FVECTOR ofs = { 0.0f, 0.0f, body_top(body) + kNameAbove, 0.0f };
    sceVu0IVECTOR hv;
    if (ccCalcTagPosChar(c, hv, ofs, 1) != 1) {
        return;
    }
    if (!tag) {
        tag = ccInitKanji(32, 0);
    }
    tag->layer = g_names;
    char shown[48];
    const char* staff = imoq_staff_tag(peer); // (an mmo server's: "[GM] " before the name, in yellow)
    snprintf(shown, sizeof shown, "%s%s", staff, name);
    tag->SetColor(*staff ? 6 : imoq_party_has(peer) ? 20 : 7); // in Kite's party: the font's green (font.cpp, "G")
    tag->SetAlpha(0x80);
    tag->SetDrawPos(hv[0] - (int)strlen(shown) * 5, hv[1] - 18); // about 10 pixels a character
    tag->Disp(shown);
}

void draw_names()
{
    ccChar* me = ccPartyManager.GetMemberChar(0);
    if (!me) {
        return;
    }
    if (!g_names) {
        g_names = new ccLayer(45, 0);
    }
    if (imoq_hud_hidden(PC_HUD_PLAYER_NAMES)) { // (a UI mod draws its own: request 63)
        return;
    }
    for (int i = 0; i < kSlots; i++) {
        Slot& s = g_slots[i];
        if (s.peer < 0 || !s.pc || s.pc->transrate < 0.5f) { // not while mostly warped away
            continue;
        }
        draw_tag(s.tag, me, s.pc, s.body, s.name, s.peer);
    }
    for (int k = 0; k < 2; k++) {
        int body, peer;
        const char* name;
        ccChar* c = PC_NetMemberChar(k, &body, &name, &peer);
        if (c && ((ccSpcChar*)c)->dispSW && ((ccSpcChar*)c)->cloak > 0.5f) {
            draw_tag(g_member_tags[k], me, c, body, name, peer);
        }
    }
}

// Where Kite is: the area, and which town, field (its keywords' seed) or dungeon room.
void where(imoq_avatar_state* st)
{
    st->area = game->area;
    st->town = game->area == 0 ? game->town : -1;
    // A field: its keywords' (A * 1000000 + B * 1000 + C); an event area's: its number, negative (a
    // story's way in, a special room's door, keeps the keywords of where it was taken from).
    st->zone = game->area == 0 ? 0 : game->GetField() != 0 ? -game->GetField() : (int)(worldman->A * 1000000 + worldman->B * 1000 + worldman->C);
    st->floor = game->area == 2 ? game->floor : -1;
    st->block = game->area == 2 ? game->block : -1;
    st->server = game->GetServer();
    st->event = game->area && game->GetField() != 0 ? 1 : 0; // an event area: the party's own story
    st->story = -1;
}

// Whether a remote player in state s is where Kite is.
bool same_place(const imoq_avatar_state& s)
{
    imoq_avatar_state here;
    where(&here);
    return here.area >= 0 && here.area <= 2 && s.area == here.area && s.town == here.town && s.zone == here.zone && s.floor == here.floor
        && s.block == here.block;
}

// Kite's state: where he is and whether he walks or runs (ccPlayer actNum 6 walk, 5 run).
void send_local()
{
    if (getenv("IMOQ_LOG_SCENES") && game && game->request[0]) {
        static int n;
        if (n++ % 300 == 0) {
            ps2_log("[online] a scene change pending: requests %d %d %d", game->request[0], game->request[1], game->request[2]);
        }
    }
    // Not while the scene changes, nor just after: the area changes at once (mother.cpp:
    // ChangeScene) but Kite's position only with the new scene, and the others would put him
    // where he stood in the old one (outside a town's map: NaN positions, a black world).
    static int settle;
    if (game && game->request[0]) {
        settle = 15; // sends, at 2 frames each: about half a second of the new scene
        return;
    }
    if (settle > 0) {
        settle--;
        return;
    }
    ccChar* me = ccPartyManager.GetMemberChar(0);
    if (!me || !game) {
        static int n;
        if (getenv("IMOQ_LOG_SCENES") && n++ % 300 == 0) {
            ps2_log("[online] no presence: no Kite");
        }
        return;
    }
    imoq_avatar_state st;
    where(&st);
    for (int k = 0; k < 3; k++) {
        st.pos[k] = me->pos[k];
        st.dir[k] = me->dirc[k];
    }
    int act = ((ccSpcChar*)me)->actNum;
    st.act = act == 6 ? 1 : act == 5 ? 2 : 0;
    st.hp = me->HP;
    st.sp = me->SP;
    static int logged_area = -9, logged_zone, logged_block;
    if (getenv("IMOQ_LOG_SCENES") && (st.area != logged_area || st.zone != logged_zone || st.block != logged_block)) {
        logged_area = st.area;
        logged_zone = st.zone;
        logged_block = st.block;
        ps2_log("[online] presence from area %d zone %d floor %d room %d", st.area, st.zone, st.floor, st.block);
    }
    imoq_presence_state(&st);
}

} // namespace

// mother.cpp (ccSetupGameCtrl): a field or dungeon room loaded, before anything in it starts. With
// a dedicated server's hub in the session (docs/server.md, milestone 5), the game waits here, the
// screen still black, until an instance runs the place (the hub sends one: imoq_heading), so its
// enemies are the only ones there from the start; after 15 seconds (every instance busy) it goes
// on without, as before. Event areas are the party leader's (unless the hub runs them too).
void PC_StoryStateSend(); // net_story.cpp

// mother.cpp (ccSetupGameCtrl): a scene starts loading, before its events' first phase. With a hub
// in the session, where it is goes to the hub now (an event area: with the party's story), so an
// instance is on its way while it loads, and its events reach this game's load (net_story.cpp).
void PC_NetSceneStart()
{
    if (getenv("IMOQ_LOG_SCENES") && game) {
        ps2_log("[online] scene: area %d town %d field %d dungeon %d floor %d block %d, requests %d %d", game->area, game->town, game->GetField(),
            game->area == 2 ? game->GetDungeon() : -1, game->floor, game->block, game->request[0], game->request[1]);
    }
    if (!game || !worldman || !imoq_online_active() || imoq_hub_flags() < 0 || (game->area != 1 && game->area != 2)) {
        return;
    }
    imoq_avatar_state st;
    where(&st);
    if (st.event) {
        PC_StoryStateSend(); // the party's story, for the instance (when we lead it: online.cpp)
    }
    imoq_heading(st.area, st.zone, st.floor, st.block, st.server, st.event);
}

// The waits for a dedicated server's instance on the way into a place (the story's holds for its
// phases, evmng.cpp: PC_StoryHold; this scene's hold, PC_NetSceneHold) share one budget per place:
// 15 s of the place not served, then nothing waits for it. Each had its own before, so a server
// whose instances never came (one with no save: they sat at the title) cost a minute a loading
// screen. True once it's spent.
bool PC_NetServerWaitOver()
{
    static int ka = -99, kz, kf, kb;
    static unsigned start;
    imoq_avatar_state st;
    where(&st);
    unsigned now = imoq_clock_ms();
    if (st.area != ka || st.zone != kz || st.floor != kf || st.block != kb) {
        ka = st.area;
        kz = st.zone;
        kf = st.floor;
        kb = st.block;
        start = now;
    }
    if (imoq_place_served()) {
        start = now; // (served: what waits now waits for the instance's own pace)
        return false;
    }
    if (imoq_place_unserved(st.area, st.zone, st.floor, st.block)) {
        static unsigned told;
        static bool said;
        if (!said || now - told > 15000) {
            said = true;
            told = now;
            ps2_log("[online] no instance of the server is free for this place: going on without one");
        }
        return true; // (the hub said none can run it now: N6)
    }
    return now - start >= 15000;
}

void PC_NetSceneHold()
{
    if (!game || !worldman || !imoq_online_active() || (game->area != 1 && game->area != 2)) {
        return;
    }
    int hub = imoq_hub_flags();
    if (hub < 0 || (game->GetField() != 0 && !(hub & 2))) {
        return;
    }
    imoq_avatar_state st;
    where(&st);
    imoq_heading(st.area, st.zone, st.floor, st.block, st.server, st.event);
    unsigned start = imoq_clock_ms(); // (the network's time, not the game's: an instance on its way)
    for (int f = 0; !PC_NetServerWaitOver(); f++) {
        if (imoq_place_served()) {
            if (f > 0) {
                ps2_log("[online] an instance runs this place: in after %.1f s", (imoq_clock_ms() - start) / 1000.0f);
            }
            return;
        }
        if (getenv("IMOQ_LOG_SCENES") && f % 120 == 0) {
            imoq_debug_places();
        }
        game->fade->SendPacket();
        ccBreathThread(1);
    }
    ps2_log("[online] no instance came for this place (waited %.1f s here): in without", (imoq_clock_ms() - start) / 1000.0f);
}

// net_members.cpp: where Kite is (area, town, zone, floor, block), for the party's NPCs he leads.
void PC_NetWhere(imoq_avatar_state* st)
{
    where(st);
}

// message.cpp (ccChatMsg::Disp): whether c is another player's avatar, whose chat bubbles show
// although it isn't a target.
int PC_NetAvatarChar(ccChar* c)
{
    if (!g_init || !c) {
        return 0;
    }
    for (int i = 0; i < kSlots; i++) {
        if (g_slots[i].peer >= 0 && g_slots[i].pc && (ccChar*)g_slots[i].pc == c) {
            return 1;
        }
    }
    return 0;
}

// ui_state.cpp (game.npcs, issue #25): other players' avatars, as their names show over them (not
// while mostly warped away), up to max; their peers in peers. They aren't on the command list
// game.npcs walks (create takes them off it, so Action doesn't reach them); a server's script
// NPCs are on it already and left out here.
int PC_NetAvatarList(ccChar** chars, int* peers, int max)
{
    if (!g_init) {
        return 0;
    }
    int n = 0;
    for (int i = 0; i < kSlots && n < max; i++) {
        const Slot& s = g_slots[i];
        if (s.peer < 0 || s.peer >= IMOQ_NPC_PEER_BASE || !s.pc || s.owner != g_entCtrl || s.pc->transrate < 0.5f) {
            continue;
        }
        chars[n] = (ccChar*)s.pc;
        peers[n] = s.peer;
        n++;
    }
    return n;
}

// message.cpp (ccChatMsg::Disp): how high over c its chat bubble goes. The game uses 0.9 of the
// character's height; Kite's is his own, so in another body his bubble goes just above that
// body's top instead (other players' avatars carry a height that puts theirs over the name).
float PC_ChatBubbleZ(ccChar* c)
{
    if (c && c == ccPartyManager.GetMemberChar(0)) {
        int b = PC_BodyId();
        return kBodyTop[b >= 0 && b < 18 ? b : 0] + 25.0f;
    }
    return 0.9f * c->base->height;
}

void PC_FaceSay(ccChar* c, const char* m); // port/game/face.cpp
int g_showing; // a line from the network is being shown (PC_ChatOpened: not to be sent back)

// message.cpp (ccChatMsg::OpenChat): a line said over a character. Kite's, from the game's chat
// menu, are orders to his party ("First Aid!", "Everyone, Standby!"): the players in it get them as
// party chat, nobody else does (until 2026-12-18 they went to everyone on the server). Only while a
// menu is open: Kite's own shouts, such as the battle orders as a fight starts, stay his. Another player's party member only says what that player
// types: the cast member's own lines (arrivals, treasure, battle cries) are dropped (1).
int PC_ChatOpened(ccChar* c, const char* m)
{
    if (!g_showing && m && *m && c && c == ccPartyManager.GetMemberChar(0) && imoq_online_active() && ccMenu && ccMenu->menu != -1) {
        imoq_chat_order(m);
    }
    int dropped = !g_showing && c && PC_NetMemberIs(c) ? 1 : 0;
    if (!dropped) {
        PC_FaceSay(c, m); // face.cpp: its mouth moves while it talks
    }
    return dropped;
}

// net_enemies.cpp: a line over c from the network side (a loot result): shown, not sent on.
void PC_NetBubble(ccChar* c, const char* text)
{
    if (!c || !ccChat || !text) {
        return;
    }
    char line[72];
    snprintf(line, sizeof line, "%s", text); // the bubble holds 70 characters (ccChatMsg::data)
    g_showing = 1;
    ccChat->OpenChat(c, line);
    g_showing = 0;
}

// Lines from the network (and our own typed ones) as bubbles over who said them.
void show_chat()
{
    int peer;
    char text[96];
    while (imoq_chat_take(&peer, text, sizeof text)) {
        ccChar* who = 0;
        if (peer < 0) {
            who = ccPartyManager.GetMemberChar(0);
        }
        else {
            for (int i = 0; i < kSlots; i++) {
                if (g_slots[i].peer == peer && g_slots[i].pc) {
                    who = g_slots[i].pc;
                }
            }
            for (int k = 0; k < 2; k++) {
                int body, p;
                const char* name;
                ccChar* c = PC_NetMemberChar(k, &body, &name, &p);
                if (c && p == peer) {
                    who = c;
                }
            }
        }
        if (!who || !ccChat) {
            continue; // not here: it is in the chat log
        }
        text[70] = 0; // the bubble holds 70 characters (ccChatMsg::data)
        g_showing = 1;
        ccChat->OpenChat(who, text);
        g_showing = 0;
    }
}

// rtownnpc.cpp, in ccRtownPC's constructor: a network avatar's animations (1: it is one).
int PC_NetAvatarSetup(ccRtownPC* pc)
{
    if (g_creating < 0) {
        return 0;
    }
    pc->anmTbl = g_slots[g_creating].anmTbl;
    pc->ccsType = 31; // a cast body without a weapon
    return 1;
}

// rtownnpc.cpp, at the top of ccRtownPC::main: a network avatar is placed and animated from the
// network instead of thinking for itself (1: it is one).
void PC_CharacterFrame(); // net_saves.cpp
void PC_RandomizerKeep(); // randomizer.cpp
void PC_RandomizerFrame(); // randomizer.cpp

// ---- A server's items and shops (docs/server-scripting.md, milestone 4) ----

extern "C" int PC_NetItemValid(int category, int id); // net_valid.cpp
bool PC_AddedWeaponAt(int n, int* category, int* id); // weapons.cpp: the mods' weapons (weapons.json)
int PC_NetTradeOffering(); // net_trade.cpp

// "Received NAME xN." (n > 0) or "Handed over NAME xN." in the chat log.
void PC_NetItemLine(int category, int id, int n)
{
    const char* name = ccGetItemName(category, id);
    char line[96];
    if (n > 0) {
        snprintf(line, sizeof(line), TR("presence.received_x", "Received %s x%d."), name ? name : TR("presence.an_item", "an item"), n);
    }
    else {
        snprintf(line, sizeof(line), TR("presence.handed_over_x", "Handed over %s x%d."), name ? name : TR("presence.an_item", "an item"), -n);
    }
    imoq_party_notice(line);
}

// Items as (category, id, count) triples against Kite's bag: a script's exchange, or a class
// change's cost (body.cpp). Whether Kite carries all of them (what he wears isn't in the bag):
bool PC_NetItemsCarried(const int* items, int n)
{
    for (int i = 0; i < n; i++, items += 3) {
        if (!PC_NetItemValid(items[0], items[1]) || saveData->GetItemNum(0, items[0], items[1]) < items[2]) {
            return false;
        }
    }
    return true;
}

// ... taken out of a copy of the bag (40 slots; key items aren't in it):
void PC_NetBagTake(ccItemList* bag, const int* items, int n)
{
    for (int i = 0; i < n; i++, items += 3) {
        for (int k = 0; items[0] != 15 && k < 40; k++) {
            if (bag[k].id == items[1] && bag[k].category == items[0]) {
                bag[k].num -= items[2];
                if (bag[k].num <= 0) {
                    bag[k].id = -1;
                    bag[k].category = -1;
                    bag[k].num = 0;
                }
                break;
            }
        }
    }
}

// ... and put in: whether all of it fits; if not, need: how many more slots it takes (0: there'd be
// over 99 of something).
bool PC_NetBagGive(ccItemList* bag, const int* items, int n, int* need)
{
    *need = 0;
    bool fits = true;
    for (int i = 0; i < n; i++, items += 3) {
        if (!PC_NetItemValid(items[0], items[1])) {
            fits = false;
            continue;
        }
        if (items[0] == 15) {
            fits = fits && saveData->GetItemNum(0, 15, items[1]) + items[2] <= 99;
            continue;
        }
        int slot = -1, empty = -1;
        for (int k = 0; k < 40; k++) {
            if (bag[k].id < 0) {
                empty = empty < 0 ? k : empty;
            }
            else if (bag[k].id == items[1] && bag[k].category == items[0]) {
                slot = k;
            }
        }
        if (slot >= 0) {
            fits = fits && bag[slot].num + items[2] <= 99;
        }
        else if (empty >= 0) {
            bag[empty].id = items[1];
            bag[empty].category = items[0];
            bag[empty].num = items[2];
        }
        else {
            fits = false;
            ++*need;
        }
    }
    return fits;
}

namespace {

int g_shop_peer = -1;     // the script NPC whose shop waits to open, or is open
int g_shop_kind;          // 0 items, 1 equipment, 2 magic
int g_shop_items[25];     // its stock (category << 16 | id), -1 after the last
bool g_shop_open;         // its vendor menu was opened
bool g_shop_seen;         // ... and has been seen open (CheckMenuType), so its closing is
ccRtownPC* g_shop_pc;
unsigned short g_shop_type; // the NPC's own type, put back once the shop closes
unsigned int g_inv_hash;
int g_inv_frame;

// The exchanges a server's scripts ask for (player:exchange): all of one, or nothing.
void server_exchanges()
{
    int server, ticket, take[IMOQ_EXCHANGE_ITEMS * 3], give[IMOQ_EXCHANGE_ITEMS * 3], nt, ng;
    while (imoq_exchange_order(&server, &ticket, take, &nt, give, &ng)) {
        int need = 0, result = IMOQ_EXCHANGE_DONE;
        if (PC_NetTradeOffering()) { // (what is offered must stay as it is)
            result = IMOQ_EXCHANGE_BUSY;
        }
        else if (!PC_NetItemsCarried(take, nt)) {
            result = IMOQ_EXCHANGE_MISSING;
        }
        else {
            ccItemList bag[40];
            memcpy(bag, saveData->GetItemList(0), sizeof bag);
            PC_NetBagTake(bag, take, nt);
            if (!PC_NetBagGive(bag, give, ng, &need)) {
                result = IMOQ_EXCHANGE_BAG;
            }
        }
        if (result == IMOQ_EXCHANGE_DONE) {
            for (int i = 0; i < nt; i++) {
                saveData->DelItem(0, take[i * 3], take[i * 3 + 1], take[i * 3 + 2]);
                PC_NetItemLine(take[i * 3], take[i * 3 + 1], -take[i * 3 + 2]);
            }
            for (int i = 0; i < ng; i++) {
                saveData->AddItem(0, give[i * 3], give[i * 3 + 1], give[i * 3 + 2]);
                PC_NetItemLine(give[i * 3], give[i * 3 + 1], give[i * 3 + 2]);
            }
        }
        ps2_log("[items] a script's exchange (%d taken, %d given): %s", nt, ng,
            result == IMOQ_EXCHANGE_DONE ? "done" : result == IMOQ_EXCHANGE_MISSING ? "not carried" : result == IMOQ_EXCHANGE_BAG ? "no room in the bag" : "busy");
        imoq_exchange_answer(server, ticket, result, need);
    }
}

// Each frame: the server's item orders applied to the save, what Kite carries reported (when it
// changes, at most once a second), shops asked for.
void server_items()
{
    if (!saveData) {
        return;
    }
    int ca, iid, count;
    while (imoq_item_order(&ca, &iid, &count)) {
        if (!PC_NetItemValid(ca, iid) || count == 0) {
            continue;
        }
        if (count > 0) {
            saveData->AddItem(0, ca, iid, count);
        }
        else {
            int have = saveData->GetItemNum(0, ca, iid);
            int n = count < -have ? have : -count;
            if (n <= 0) {
                continue;
            }
            saveData->DelItem(0, ca, iid, n);
            count = -n;
        }
        PC_NetItemLine(ca, iid, count);
    }
    server_exchanges();
    // (every 10 frames: a server that judges items matches an item's use to the claim for it,
    // mmo-server 5e3)
    if (++g_inv_frame >= 10) {
        g_inv_frame = 0;
        // IMOQ_TEST_FAKEITEM=S (testing, mmo-server 5e): every S seconds in a field a server runs,
        // a Health Drink from nowhere, which that server should take back.
        static int fake = -1, fake_s;
        if (fake < 0) {
            const char* e = getenv("IMOQ_TEST_FAKEITEM");
            fake = e && *e ? atoi(e) : 0;
        }
        if (fake > 0 && game && game->area == 1 && imoq_owner_is_server() && ++fake_s >= fake * 6) {
            fake_s = 0;
            saveData->AddItem(0, 10, 0, 1);
            ps2_log("[items] IMOQ_TEST_FAKEITEM: a Health Drink from nowhere (now %d)", saveData->GetItemNum(0, 10, 0));
        }
        static int items[250 * 3];
        int n = 0;
        unsigned int h = 2166136261u;
        // (with what Kite wears, so changing equipment isn't a loss and a gain to a server that
        // judges gains: mmo-server 5e)
        int job = saveData->GetSpcParam(0)->job;
        int worn[10];
        for (int c = 0; c < 10; c++) {
            worn[c] = (c < 6 && c != job) ? -1 : saveData->GetEquipmentNum(0, c);
        }
        auto carried = [&](int c, int i) {
            int have = saveData->GetItemNum(0, c, i) + (c < 10 && worn[c] == i ? 1 : 0);
            if (have > 0 && n < 250) {
                items[n * 3] = c;
                items[n * 3 + 1] = i;
                items[n * 3 + 2] = have;
                n++;
                h = (h ^ (unsigned int)(c << 24 | i << 8 | have)) * 16777619u;
            }
        };
        for (int c = 0; c < 16; c++) {
            for (int i = 0; PC_NetItemValid(c, i); i++) {
                carried(c, i);
            }
        }
        for (int k = 0, c, i; PC_AddedWeaponAt(k, &c, &i); k++) { // (the mods' weapons)
            carried(c, i);
        }
        // (and every 5 seconds anyway: a field a server has just opened for us hasn't had it)
        static int resend;
        if (h != g_inv_hash || ++resend >= 30) {
            g_inv_hash = h;
            resend = 0;
            imoq_inventory(items, n);
        }
    }
    int peer, kind, list[24], nlist;
    if (imoq_shop_order(&peer, &kind, list, &nlist) && !g_shop_open) {
        g_shop_peer = peer;
        g_shop_kind = kind;
        for (int i = 0; i < nlist; i++) {
            g_shop_items[i] = list[i];
        }
        for (int i = nlist; i < 25; i++) {
            g_shop_items[i] = -1; // (as the game's lists: every slot past the stock -1, which its drawing reads)
        }
    }
    if (g_shop_open) {
        bool open = ccMenu && ccMenu->CheckMenuType() != -1;
        g_shop_seen = g_shop_seen || open;
        if (g_shop_seen && !open) { // closed: the NPC is itself again
            if (g_shop_pc && alive(g_shop_pc)) {
                g_shop_pc->base->type = g_shop_type;
            }
            g_shop_open = g_shop_seen = false;
            g_shop_peer = -1;
            g_shop_pc = 0;
        }
    }
}

} // namespace

// entctrl.cpp (~ccEntryObj): an avatar goes with its scene, or an event deletes it. Forgotten at
// once: while the next scene loads, no net_frame runs to notice, but UI mods still read game.npcs.
void PC_NetEntryObjGone(ccEntryObj* obj)
{
    if (g_shop_pc && static_cast<ccEntryObj*>(g_shop_pc) == obj) {
        g_shop_pc = 0;
    }
    for (Slot& s : g_slots) {
        if (s.pc && static_cast<ccEntryObj*>(s.pc) == obj) {
            s.pc = 0;
            s.peer = -1;
        }
    }
}

// menu.cpp (BuyMenu): a script NPC's shop's stock in place of the town's, while it is open.
int* PC_ShopList()
{
    return g_shop_open ? g_shop_items : 0;
}

// gamectrl.cpp, when the game would let Kite open a menu: a script NPC's shop waiting opens as the
// action button opens a vendor's (the vendor menu, 0x18), on that NPC, its type made the shop's
// for as long as it is open. The NPC, or 0.
ccChar* PC_ShopMenuRequest()
{
    if (g_shop_peer < 0 || g_shop_open || !game || game->area != 0 || !g_init) {
        return 0;
    }
    for (int i = 0; i < kSlots; i++) {
        Slot& s = g_slots[i];
        if (s.peer == g_shop_peer && s.pc && alive(s.pc)) {
            g_shop_pc = s.pc;
            g_shop_type = s.param.base.type;
            s.param.base.type = g_shop_kind == 1 ? 0x100 : g_shop_kind == 2 ? 0x800 : 0x400; // (BuyMenu: 0x100 equipment, 0x800 magic, else items)
            s.param.base.msg = 0;                                                            // (no vendor's greeting: the script has its say)
            g_shop_open = true;
            g_shop_seen = false;
            int n = 0;
            while (n < 24 && g_shop_items[n] >= 0) {
                n++;
            }
            ps2_log("[presence] %s's shop opens (%d items)", s.name, n);
            return (ccChar*)s.pc;
        }
    }
    g_shop_peer = -1; // (the NPC isn't here)
    return 0;
}

// gamectrl.cpp (the action button): Kite talks to c; when it's a server's script NPC the talk goes
// to the server (its script answers, port/game/net_dialogue.cpp shows it) and the game does nothing.
int PC_ScriptNpcTalk(ccChar* c)
{
    if (!g_init || !c) {
        return 0;
    }
    for (int i = 0; i < kSlots; i++) {
        if (g_slots[i].peer >= IMOQ_NPC_PEER_BASE && (ccChar*)g_slots[i].pc == c) {
            ps2_log("[presence] Kite talks to %s", g_slots[i].name);
            imoq_npc_talk(g_slots[i].peer);
            return 1;
        }
    }
    return 0;
}

int PC_NetAvatarMain(ccRtownPC* pc)
{
    Slot* s = g_init ? slot_of(pc) : 0;
    if (!s) {
        return 0;
    }
    for (int k = 0; k < 3; k++) {
        pc->pos[k] = s->target.pos[k];
        pc->dirc[k] = s->target.dir[k];
    }
    ccTransPosW2P(pc->posP, pc->pos);
    int want = s->target.act == 1 ? 0 : s->target.act == 2 ? 1 : 2; // anmTbl: walk, run, idle
    if (want != s->act) {
        s->act = want;
        ccAnmChunk* c = (ccAnmChunk*)pc->ccsc->GetChunkAdrsF(pc->anmTbl[want], 1); // 1: 0 if missing
        if (c) {
            pc->anm->SetAnm(c, 0);
        }
    }
    return 1;
}

namespace {
// A member who gates out on their own leaves the party as they go (online.cpp: "You left the
// party."); the others' games drop their party member (net_members.cpp).
bool member_leaves()
{
    if (!imoq_party_in() || imoq_party_leading()) {
        return false;
    }
    ps2_log("[party] gating out alone: leaving the party");
    imoq_party_leave();
    PC_NetMembersLeaveAll();
    return true;
}
} // namespace

// menu.cpp (the Chaos Gate's warp): Kite gates out with keywords (w0, w1, w2); a party he leads
// follows.
static bool g_gated_out; // Kite is leaving the town by the gate (lead_floors)

void PC_PartyGateOut(int w0, int w1, int w2)
{
    g_gated_out = true;
    if (imoq_online_active() && game && !member_leaves()) {
        imoq_party_gate(w0, w1, w2, game->GetServer());
    }
}

// menu.cpp (GateoutMenu, GtTownMenu): Kite goes back to a town from a field; a party he leads
// follows. Sent as a gate with no keywords (w0 -1, w1 the town).
// Town channels on the Chaos Gate's town page (menu.cpp GtTownMenu): an mmo server's.
int PC_GateChannelsAsk(int town)
{
    return imoq_channels_ask(town); // (0 outside a server-run session: it checks)
}
int PC_GateChannelsList(int town, int* players, int max, int* cap)
{
    return imoq_channels_listing(town, players, max, cap);
}
void PC_GateChannelWish(int town, int n)
{
    imoq_channel_wish(town, n);
}

void PC_PartyGateTown(int town)
{
    if (imoq_online_active() && game && !member_leaves()) {
        imoq_party_gate(-1, town, 0, game->GetServer());
    }
}

int PC_StoryReplaying(); // port/game/net_story.cpp: the leader's event plays here

namespace {
// A scene plays here (the game's, or the leader's event: evmng.cpp, MenuBan to MenuClr): a move
// waits for it to end (moving changes the scene from under it; alone Kite can't move then).
bool in_scene()
{
    return (eventMng && eventMng->puppetShow) || PC_StoryReplaying();
}

int g_follow = 0;    // a leader's gate to follow: 1 waiting for Kite to be free, 2 warping out
int g_follow_w[4];
int g_follow_wait;   // the warp's count, as the Chaos Gate's (menu.cpp: 2 a frame, out after 210)

// Online, the whole party knocked out isn't a game over (gamectrl.cpp: the title screen) but a
// forced gate out: this game's own characters get up (the game's revival, full HP, unable to fall
// again while they leave, as the Sprite Ocarina's do) and warp to the last town, as following a
// gate does. Other players' party members get up when their players do. It happens before the
// game control's own check that frame (PC_GameCtrlFrame runs first); scripted game overs
// (compulsionGameOver) stay theirs.
bool g_wiped; // gating out after everyone fell: noDeathFlag goes again in town
} // namespace
void PC_NetForceGateOut();
namespace {

// The story's boss fights (a Phase: evmng.cpp, bossTscb): losing one is the story's game over, as
// the game has it, not a gate out.
bool story_boss()
{
    return eventMng && eventMng->bossTscb && !eventMng->bossTscb->param[0];
}

void forced_gate_out()
{
    if (g_wiped && game && game->area == 0 && !game->request[0]) {
        g_wiped = false;
        for (int i = 0; i < 3; i++) {
            ccSpcChar* ch = (ccSpcChar*)ccPartyManager.GetMemberChar(i);
            if (ch && !PC_NetMemberIs(ch)) {
                ch->noDeathFlag = 0;
            }
        }
    }
    if (!game || game->area == 0 || g_follow || compulsionGameOver || story_boss() || !checkPartyAnnihilation()) {
        return;
    }
    // The party's wipe: everyone there gates out too (the first game to see it says so; another
    // may never see the last one fall, who gets up at once here).
    ccChar* kite = ccPartyManager.GetMemberChar(0);
    imoq_avatar_state st;
    where(&st);
    if (kite) {
        imoq_field_send(100, st.zone, st.floor, st.block, kite->pos);
    }
    PC_NetForceGateOut();
}

} // namespace

// net_enemies.cpp (a party member's wipe there, kField 100) and above: this game's characters get
// up and Kite warps to the last town.
void PC_NetForceGateOut()
{
    if (!game || game->area == 0 || g_follow || story_boss()) {
        return; // (a story boss: each game's own wipe is its game over)
    }
    g_wiped = true;
    ps2_log("[party] everyone is down: gating out to town instead of a game over");
    for (int i = 0; i < 3; i++) {
        ccSpcChar* ch = (ccSpcChar*)ccPartyManager.GetMemberChar(i);
        if (!ch || PC_NetMemberIs(ch)) {
            continue;
        }
        ch->noDeathFlag = 1;
        ch->HP = ch->maxHP > 0 ? ch->maxHP : 1;
        ch->EntryAffect(ch, 20, 0, 0, 0); // the revival (fellow.cpp, player.cpp: affect 20)
    }
    g_follow_w[0] = -1; // to a town (follow_gate)
    g_follow_w[1] = game->town >= 0 ? game->town : 0;
    g_follow_w[2] = 0;
    g_follow_w[3] = game->GetServer();
    g_follow = 2;
    g_follow_wait = -60; // the revival plays out first
}

namespace {

// A member: the leader gated out. Once Kite is free he warps out as the Chaos Gate's party does
// (each member's TransferOut, 30 counts apart: Kite can't move while his plays), then goes too:
// to the keywords' field from a town (the gate record, the area count, then the field), or to
// the town from a field.
void follow_gate()
{
    int w[4];
    if (imoq_party_take_gate(&w[0], &w[1], &w[2], &w[3])) {
        memcpy(g_follow_w, w, sizeof w);
        g_follow = 1;
    }
    if (!g_follow || !game || !saveData) {
        return;
    }
    bool to_town = g_follow_w[0] < 0;
    if (g_follow == 1) {
        if (game->request[0] || !game->enableReset || game->inBattle || in_scene()) {
            // (said every 10 s while it waits: a member that never follows says why)
            static int waited = 0;
            if (++waited % 600 == 0) {
                ps2_log("[party] waiting to follow the leader's gate: scene change %d, reset %s, battle %d, event scene %d, replaying %d", game->request[0],
                    game->enableReset ? "on" : "off", game->inBattle, eventMng && eventMng->puppetShow ? 1 : 0, PC_StoryReplaying());
            }
            return;
        }
        if (to_town ? game->area == 0 : game->area != 0) {
            g_follow = 0;
            ps2_log(to_town ? "[party] already in town: not following the leader's gate" : "[party] not in town: not following the leader's gate");
            return;
        }
        g_follow = 2;
        g_follow_wait = 0;
    }
    if (game->request[0]) { // the scene changed under the warp (a cutscene, say): stay
        g_follow = 0;
        return;
    }
    g_follow_wait++;
    for (int i = 0; i < 3; i++) {
        if (g_follow_wait == i * 30 + 5) {
            ccSpcChar* spc = (ccSpcChar*)ccPartyManager.memberChar[i];
            if (spc) {
                spc->TransferOut();
            }
        }
    }
    if (g_follow_wait++ <= 210) {
        return;
    }
    g_follow = 0;
    ccSpcManager.DeleteNoPartyMember();
    if (to_town) {
        ps2_log("[party] following the leader to town %d", g_follow_w[1]);
        game->ChangeArea(0, g_follow_w[1]);
        return;
    }
    ps2_log("[party] following the leader to %d %d %d", g_follow_w[0], g_follow_w[1], g_follow_w[2]);
    // The same keywords are another field on another server, and the server is the town Kite is in
    // (mother.cpp: ChangeScene): a leader who gated from another town takes him by that one, which
    // is also where he comes back to.
    int server = g_follow_w[3];
    if (server >= 0 && server <= 4 && server != game->GetServer()) {
        ps2_log("[party] the leader gated out from server %d's town (this is %d's): following by that one", server, game->GetServer());
        game->town = server;
        game->server = server;
        saveData->lastTown = server;
    }
    saveData->SetGateRecord(game->GetServer(), g_follow_w[0] * 1000000 + g_follow_w[1] * 1000 + g_follow_w[2]);
    saveData->areaCount = saveData->areaCount < 10000 ? saveData->areaCount + 1 : 10000;
    worldman->SetGenerateCode(g_follow_w[0], g_follow_w[1], g_follow_w[2]);
}

// The leader: its moves between a keyword field and the floors of its dungeon go to the members
// (the Chaos Gate's go by PC_PartyGateOut). game's scene changes at once (mother.cpp:
// ChangeScene), so a move shows as a new area, dungeon or floor from one frame to the next. In a
// special area's field (EVENTAREA_INFO::model 1: Hidden Forbidden Holy Ground's cathedral) its
// door changes the field's block (world_man.cpp: Enter), sent as the field's "floor" (outside: 0).
int g_led_area = -1, g_led_dungeon = -1, g_led_floor = -1, g_led_zone = -1;
const int kEventPoint = -255; // (a leader's move through an event point: lead_floors, follow_floor)
const int kStoryField = -254; // (a leader's move from a town to a field by a story scene: the same)
int g_room_to = -1;     // the room of this floor a member is called to (follow_room), since
unsigned g_room_at;
int g_point_field = -1; // a member's move through one: the field it goes to, until it's there (PC_PartyMovingTo)

int field_block() // the special area's block Kite is in (0 outside), else -1
{
    EVENTAREA_INFO* info = game->area == 1 && game->GetField() ? worldman->GetEventAreaInfo(game->GetField()) : 0;
    if (!info || info->model != 1) {
        return -1;
    }
    return game->GetBlock() > 0 ? game->GetBlock() : 0;
}

void lead_floors()
{
    if (!game || !worldman) {
        return;
    }
    imoq_avatar_state st;
    where(&st);
    int area = game->area, dungeon = area == 2 ? game->dungeon : -1, floor = area == 2 ? game->floor : field_block();
    bool moved = area != g_led_area || dungeon != g_led_dungeon || floor != g_led_floor || st.zone != g_led_zone;
    bool fields = (area == 1 || area == 2) && (g_led_area == 1 || g_led_area == 2) && st.zone == g_led_zone;
    if (moved && fields && imoq_party_leading()) {
        ps2_log("[party] leading to area %d dungeon %d floor %d", area, dungeon, floor);
        imoq_party_floor(area, dungeon, floor, st.zone);
    }
    // An event area's dungeon's event point (world_man.cpp: Enter, -255) takes the leader into
    // another event area's field, a boss's stage: the field goes as the "dungeon", floor kEventPoint,
    // with the zone the leader left (the members' still).
    else if (moved && area == 1 && g_led_area == 2 && game->GetField() > 0 && g_led_zone < 0 && imoq_party_leading()) {
        ps2_log("[party] leading through the event point to field %d", game->GetField());
        imoq_party_floor(1, game->GetField(), kEventPoint, g_led_zone);
    }
    // A story scene in a town takes the leader to a field, no gate used (G313.14: Lia Fail to the last
    // boss): the field goes as the "dungeon", floor kStoryField, and the town as the zone.
    else if (moved && area == 1 && g_led_area == 0 && game->GetField() > 0 && !g_gated_out && imoq_party_leading()) {
        ps2_log("[party] leading from town %d to the story's field %d", game->town, game->GetField());
        imoq_party_floor(1, game->GetField(), kStoryField, game->town);
    }
    if (area != g_led_area) {
        g_gated_out = false;
    }
    g_led_area = area;
    g_led_dungeon = dungeon;
    g_led_floor = floor;
    g_led_zone = st.zone;
}

} // namespace

// port/game/net_story.cpp: before the leader's story event goes to the party, from the event
// thread (a scene can start as the scene loads, before the game control thread's first frame
// there): where the leader is goes first, so members follow there to play it.
void PC_NetLeadFloors()
{
    if (imoq_online_active() && game && worldman) {
        lead_floors();
    }
}

namespace {
// A member's Sprite Ocarina takes the whole party out (the leader's own does already: its move
// goes to the members as any other). The member's game leaves at once and tells the leader's,
// which leaves too, as the Ocarina does (menu.cpp: TransFieldMenu, GoField), so the members follow.
const int kOcarina = 14; // net_actions.cpp's party notes
int g_party_ocarina = -1; // leader: the member whose Ocarina takes the party out, once it can

void take_party_out()
{
    if (g_party_ocarina < 0) {
        return;
    }
    if (!imoq_party_in() || !imoq_party_leading() || !game || !worldman) {
        g_party_ocarina = -1;
        return;
    }
    if (game->request[0] || in_scene()) {
        return; // after the scene or the area change under way
    }
    if (game->area == 2 && worldman->flag == 2) {
        char name[32];
        imoq_player_name(g_party_ocarina, name, sizeof name);
        char line[80];
        snprintf(line, sizeof line, TR("presence.played_a_sprite_ocarina_the_party", "%s played a Sprite Ocarina: the party leaves the dungeon."), name[0] ? name : TR("presence.a_member", "A member"));
        imoq_party_notice(line);
        ps2_log("[party] %s", line);
        ccSeOn(0x60); // the Ocarina's (useitem.cpp)
        worldman->GoField();
    }
    g_party_ocarina = -1;
}
} // namespace

// net_actions.cpp: a member played a Sprite Ocarina.
void PC_NetOcarinaNote(int peer)
{
    if (imoq_party_leading()) {
        g_party_ocarina = peer;
    }
}

// menu.cpp (TransFieldMenu), as Kite leaves the dungeon by a Sprite Ocarina: a member's takes the
// party with it.
void PC_NetOcarinaUsed()
{
    if (imoq_online_active() && imoq_party_in() && !imoq_party_leading()) {
        ps2_log("[party] Sprite Ocarina: the leader takes the party out");
        char none = 0;
        imoq_member_send(kOcarina, &none, 1);
    }
}

// net_story.cpp: whether this game is on its way to that field (following the leader through an
// event point): the leader's story steps there wait for it rather than being taken as missed.
void PC_PartyToRoom(int room) // net_story.cpp: a scene waits there
{
    g_room_to = room;
    g_room_at = imoq_clock_ms();
}

int PC_PartyMovingTo(int area, int field)
{
    if (g_point_field < 0 || !game) {
        return 0;
    }
    if (game->area == 1 && game->GetField() == g_point_field && !game->request[0]) {
        g_point_field = -1; // there
        return 0;
    }
    return area == 1 && field == g_point_field;
}

namespace {
// A member: the leader took the stairs, entered the dungeon or left it; once Kite is free, he
// does the same in his copy of the field (the same keywords make the same dungeon), as
// world_man.cpp (WORLD_MAN::Enter) and dungeon.cpp (DUNGEON::GotoNextRoom) do for Kite's own steps.
int g_floor_follow = 0;
int g_floor_to[4]; // area, dungeon, floor, zone

int g_follow_check = -1; // the floor followed up to: where Kite arrived is logged once he's there

void follow_floor()
{
    if (g_follow_check >= 0 && game && worldman && game->area == 2 && !game->request[0] && game->enableReset && game->GetFloor() == g_follow_check) {
        DUNGEON* d = worldman->Current_Dungeon();
        if (d) {
            ccChar* me = ccPartyManager.GetMemberChar(0);
            int b = game->GetBlock();
            ps2_log("[party] arrived on floor %d in room %d (the way down's room %d, the way up's %d) at %.0f %.0f %.0f, the room at %.0f %.0f",
                g_follow_check, b, d->DownRoom[g_follow_check], d->UpRoom[g_follow_check], me ? me->pos[0] : 0.0f, me ? me->pos[1] : 0.0f,
                me ? me->pos[2] : 0.0f, b >= 0 && b < 16 ? d->pos[g_follow_check][b][0] : 0.0f, b >= 0 && b < 16 ? d->pos[g_follow_check][b][1] : 0.0f);
        }
        g_follow_check = -1;
    }
    int f[4];
    if (imoq_party_take_floor(&f[0], &f[1], &f[2], &f[3])) {
        memcpy(g_floor_to, f, sizeof f);
        g_floor_follow = 1;
        // Not this frame: the leader's story events sent with the move (net_story.cpp) are read
        // later in it (PC_NetActionsFrame), and the move ends this thread's frames until the new
        // scene has loaded, past the phase an event there may need.
        return;
    }
    // IMOQ_TEST_FOLLOW_IN_BATTLE=1 (testing, mmo-server 6b): follow even in a fight (a shared
    // field's enemies may be on a member from the start)
    static const bool follow_in_battle = getenv("IMOQ_TEST_FOLLOW_IN_BATTLE") && atoi(getenv("IMOQ_TEST_FOLLOW_IN_BATTLE")) > 0;
    if (!g_floor_follow || !game || !worldman || game->request[0] || !game->enableReset || (game->inBattle && !follow_in_battle) || in_scene()) {
        return;
    }
    g_floor_follow = 0;
    imoq_avatar_state here;
    where(&here);
    int area = g_floor_to[0], dungeon = g_floor_to[1], floor = g_floor_to[2];
    if (area == 1 && floor == kEventPoint) { // the leader through an event point to its stage
        if (game->area == 2 && here.zone == g_floor_to[3] && dungeon > 0) {
            ps2_log("[party] following the leader through the event point to field %d", dungeon);
            g_point_field = dungeon;
            worldman->specialRoom = -1;
            game->ChangeArea(1, dungeon);
        }
        else {
            ps2_log("[party] can't follow the leader through the event point to field %d (here area %d)", dungeon, game->area);
        }
        return;
    }
    if (area == 1 && floor == kStoryField) { // the leader from a town by a story scene
        if (game->area == 0 && dungeon > 0 && g_floor_to[3] >= 0 && g_floor_to[3] <= 5) {
            ps2_log("[party] following the leader from town %d to the story's field %d", g_floor_to[3], dungeon);
            g_point_field = dungeon;
            game->ChangeScene(1, g_floor_to[3], dungeon, -1, -1, -1); // as the event does (evmng.cpp)
        }
        else {
            ps2_log("[party] can't follow the leader to the story's field %d (here area %d)", dungeon, game->area);
        }
        return;
    }
    if ((game->area != 1 && game->area != 2) || here.zone != g_floor_to[3]) {
        ps2_log("[party] not in the leader's field: not following to floor %d", floor);
        return;
    }
    if (area == 1 && floor >= 0 && game->area == 1) { // a special area's door to another block of its field (world_man.cpp: Enter)
        int block = field_block();
        if (worldman->flag == 1 && block >= 0 && block != floor) {
            ps2_log("[party] following the leader through the door to block %d", floor);
            worldman->Enter(worldman->position);
        }
        else if (block < 0) {
            ps2_log("[party] can't follow the leader to block %d of the field", floor);
        }
        return;
    }
    if (area == 1) { // out to the field (dungeon.cpp: the first floor's way up, or the Sprite Ocarina)
        if (game->area == 2 && worldman->flag == 2) {
            ps2_log("[party] following the leader out to the field");
            worldman->GoField();
        }
        else if (game->area == 2) {
            ps2_log("[party] can't follow the leader out to the field (dungeon state %d)", worldman->flag);
        }
        return;
    }
    if (game->area == 1) { // into the dungeon (world_man.cpp: Enter, an entrance that isn't one of the special areas' doors)
        EVENTAREA_INFO* info = game->GetField() ? worldman->GetEventAreaInfo(game->GetField()) : 0;
        // (three special areas' entrances do lead into their dungeon, as Enter has them: field 16's airship,
        // where a member stayed outside and missed the scenes of side quest 62, then 91 and 66)
        const bool special = info && info->model == 1;
        const int at = game->GetField(), block = game->GetBlock();
        const bool leads_in = at == 66 || ((at == 16 || at == 91) && block <= 0);
        if (worldman->flag != 1 || (special && !leads_in) || dungeon != 0) {
            ps2_log("[party] can't follow the leader into this dungeon (field %d, floor %d)", game->GetField(), floor);
            return;
        }
        ps2_log("[party] following the leader into the dungeon");
        worldman->eventAreaNumber = game->GetField();
        if (!special) {
            worldman->position[0] = 0.0f;
            worldman->position[1] = 0.0f;
            worldman->position[2] = 0.0f;
            worldman->position[3] = 0.0f;
        }
        game->ChangeArea(2, 0);
        // The leader already went further down (its moves came while this game was busy, and only
        // the last is kept): on from the first floor once there.
        g_floor_follow = floor > 0 ? 1 : 0;
        return;
    }
    // Areas of two dungeons (fieldtype 4, no field): the first's way down leads to the second's
    // floor 0, and the second's way up from floor 0, or the Sprite Ocarina from any floor
    // (menu.cpp: TransFieldMenu, GoField), back to the first (world_man.cpp: Enter, GoField).
    if (worldman->fieldtype == 4 && worldman->flag == 2 && dungeon != game->GetDungeon() && floor == 0) {
        if (dungeon == 0 && game->GetDungeon() == 1) {
            ps2_log("[party] following the leader back to the first dungeon");
            worldman->GoField();
        }
        else if (dungeon == 1 && game->GetDungeon() == 0) {
            ps2_log("[party] following the leader into the second dungeon");
            worldman->entryFlag[1] = 0;
            worldman->lastRoom = game->GetBlock();
            game->ChangeScene(2, -2, -2, 1, 0, 0);
        }
        return;
    }
    DUNGEON* d = worldman->Current_Dungeon();
    if (!d || dungeon != game->GetDungeon() || floor == d->level || floor < 0 || floor >= std::ssize(d->DownRoom) /* (15 in G360) */ || worldman->flag != 2) {
        if (!d || dungeon != game->GetDungeon() || floor != d->level) {
            ps2_log("[party] can't follow the leader to dungeon %d floor %d (here %d floor %d)", dungeon, floor, game->GetDungeon(), d ? d->level : -1);
        }
        return;
    }
    // The stairs (GotoNextRoom): down arrives at the floor's way up, up at its way down.
    bool down = floor > d->level;
    ps2_log("[party] following the leader %s to floor %d", down ? "down" : "up", floor);
    g_follow_check = floor;
    worldman->specialRoom = -1;
    d->mapHideFlag = 1;
    SetMapStatus(3, ccMenu);
    d->ClearRoom();
    sceVu0CopyVector(worldman->position, d->startpos[floor][down ? 0 : 1]); // (floor first, as GotoNextRoom: issue #19)
    d->SetRoom(floor, down ? d->UpRoom[floor] : d->DownRoom[floor]);
    d->roomEnterFlag = 1;
    d->level = floor;
    game->ChangeScene(2, -2, -2, -2, floor, down ? 0 : d->DownRoom[floor]); // as WORLD_MAN::Enter
}

// A member whose leader's scene waits for it in another room of this floor (net_story.cpp): brought to
// that room as soon as it can move, through a door into it, a fight or not.
void follow_room()
{
    if (g_room_to < 0) {
        return;
    }
    if (imoq_clock_ms() - g_room_at > 15000 || !game || !worldman || !plw.pw || game->area != 2 || game->GetBlock() == g_room_to) {
        g_room_to = -1;
        return;
    }
    DUNGEON* d = worldman->Current_Dungeon();
    if (!d || game->request[0] || !game->enableReset || worldman->flag != 2 || g_floor_follow || in_scene()) {
        return;
    }
    int room = g_room_to, from = game->GetBlock();
    sceVu0FVECTOR door;
    g_room_to = -1;
    if (!PC_DungeonDoorInto(d, room, door)) {
        ps2_log("[party] can't come to the leader's room %d from room %d", room, from);
        return;
    }
    ps2_log("[party] to the leader's room %d for a scene (from room %d)", room, from);
    worldman->Enter(door);
}
} // namespace

void PC_StoryLeavingWorld();

void PC_LeaveWorld()
{
    PC_StoryLeavingWorld();
    if (imoq_online_active()) {
        ps2_log("[presence] left The World");
        PC_NetMoveCancel();
        imoq_presence_away();
    }
}

// gamectrl.cpp (PC_GameCtrlFrame), each frame of the game control thread.
void net_frame();

extern "C" void imoq_test_p4_frame(int frame); // port/net/online.cpp: IMOQ_TEST_P4 (a test aid)

void PC_HostPlace(); // net_saves.cpp

void PC_NetFrame()
{
    PC_HostPlace();
    // IMOQ_TEST_HOST_AT=N (testing): "Host a game" pressed in the F4 window, N frames in.
    static const char* host_at = getenv("IMOQ_TEST_HOST_AT");
    static int host_frame;
    if (host_at && ++host_frame == atoi(host_at)) {
        ps2_log("[test] host a game: %s", imoq_host_session() ? "started" : "no");
    }
    PC_RandomizerKeep(); // (the randomizer's rules hold offline too)
    if (!imoq_online_active()) {
        return;
    }
    init();
    net_frame();
    server_items();
    PC_CharacterFrame();
    PC_RandomizerFrame();
    // Again last: this frame's own changes (another player's member knocked out, net_members.cpp)
    // may complete the wipe, and the game control checks for one right after (gamectrl.cpp).
    forced_gate_out();
}

void net_frame()
{
    g_frame++;
    imoq_test_p4_frame(g_frame);
    forced_gate_out();
    follow_gate();
    PC_NetMoveFrame();
    take_party_out();
    lead_floors();
    follow_floor();
    follow_room();
    if (g_frame % 30 == 0) { // the look: sent when it changes (online.cpp compares)
        // The shared looks our mods give our body (port/net/looks.cpp: worked out when the body
        // changes), and the voices' language, for the others' voice lines.
        imoq_looks_self(PC_BodyIdFull(), saveData ? (saveData->voice ? 1 : 0) : -1);
        int look[10];
        short l[10];
        imoq_look_get(look);
        for (int i = 0; i < 10; i++) {
            l[i] = (short)look[i];
        }
        ccSpcParam* kite = ccGetCharParam(0);
        short equip[4] = { 0, 0, 0, 0 };
        if (kite) {
            equip[0] = kite->equipment.head;
            equip[1] = kite->equipment.body;
            equip[2] = kite->equipment.arm;
            equip[3] = kite->equipment.leg;
        }
        imoq_presence_info(PC_BodyId(), l, kite ? kite->job : 0, kite ? kite->equipment.weapon : -1, kite ? kite->base.level : 1, kite ? kite->maxHP : 0,
            kite ? kite->maxSP : 0, kite && kite->base.name ? kite->base.name : "", kite ? (const void*)&kite->elm : 0, equip);
    }
    if (imoq_net_pace(IMOQ_PACE_PRESENCE)) { // (20 a second by the clock, whatever the frame rate)
        send_local();
    }

    PC_NetMembersFrame();
    PC_NetActionsFrame();
    PC_NetEnemiesFrame();
    PC_NetTradeFrame();

    // Avatars made in another scene went with it.
    for (int i = 0; i < kSlots; i++) {
        Slot& s = g_slots[i];
        if (s.peer >= 0 && (s.owner != g_entCtrl || !alive(s.pc))) {
            s.pc = 0;
            s.peer = -1;
        }
    }
    imoq_remote r[kSlots];
    int n = imoq_presence_remotes(r, kPlayerSlots);
    n += imoq_script_npcs(r + n, kSlots - n); // (peers from IMOQ_NPC_PEER_BASE: a server's characters, drawn as avatars)
    bool made = false;
    for (int i = 0; i < kSlots; i++) {
        Slot& s = g_slots[i];
        if (s.peer < 0) {
            continue;
        }
        const imoq_remote* rp = 0;
        for (int j = 0; j < n; j++) {
            if (r[j].peer == s.peer) {
                rp = &r[j];
            }
        }
        if (s.leaving) { // gating out: stays where it was until its warp ends
            continue;
        }
        if (PC_NetMemberPeer(s.peer)) { // now a party member: its body takes over
            drop(s);
            continue;
        }
        bool here = rp && rp->has_state && same_place(rp->state);
        if (!here || rp->body != s.body || rp->job != s.job || rp->weapon != s.weapon) { // gone (made again if it changed)
            if (s.peer >= IMOQ_NPC_PEER_BASE) {
                drop(s); // (a script NPC removed or gone elsewhere: no warp)
            }
            else {
                gate_out(s);
            }
            continue;
        }
        char shared[32];
        if (s.body >= kShopBody || !imoq_look_body(s.peer, s.body, shared, sizeof shared)) {
            shared[0] = 0;
        }
        if (strcmp(shared, s.shared) != 0) { // their shared look came in: made again with it
            ps2_log("[presence] %s's look %s", s.name, shared[0] ? "came in" : "is the game's again");
            drop(s);
            continue;
        }
        s.target = rp->state;
        if (memcmp(s.look, rp->look, sizeof s.look) != 0) { // their look changed
            memcpy(s.look, rp->look, sizeof s.look);
            PC_AvatarRecolour(i, s.look);
        }
    }
    step_warps();
    if (getenv("IMOQ_LOG_NPC")) { // debugging: whether script NPCs can be talked to
        static int t;
        if (t++ % 60 == 0) {
            extern ccChar* cmndTarget; // gamectrl.cpp
            ccChar* me = ccPartyManager.GetMemberChar(0);
            for (int i = 0; i < kSlots; i++) {
                Slot& q = g_slots[i];
                if (q.peer >= IMOQ_NPC_PEER_BASE && q.pc && me) {
                    float dx = q.pc->pos[0] - me->pos[0], dy = q.pc->pos[1] - me->pos[1];
                    ps2_log("[npc] %s: listed %d, target %d, type 0x%x, %.0f away (Kite at %.0f %.0f, facing %.2f)", q.name, ccCheckTarget(q.pc), cmndTarget == (ccChar*)q.pc,
                        q.pc->base ? q.pc->base->type : -1, sqrtf(dx * dx + dy * dy), me->pos[0], me->pos[1], me->dirc[2]);
                }
            }
        }
    }
    draw_names();
    show_chat();
    for (int j = 0; j < n && !made; j++) { // at most one new avatar a frame (its file may load)
        const imoq_remote& rp = r[j];
        if (!rp.has_info || !rp.has_state || !game || !same_place(rp.state) || !g_entCtrl) {
            continue;
        }
        if (!body_known(rp.peer, rp.body) || PC_NetMemberPeer(rp.peer)) {
            continue;
        }
        bool have = false;
        for (int i = 0; i < kSlots; i++) {
            have = have || g_slots[i].peer == rp.peer;
        }
        if (have) {
            continue;
        }
        for (int i = 0; i < kSlots; i++) {
            if (g_slots[i].peer < 0) {
                create(g_slots[i], rp);
                made = true;
                break;
            }
        }
    }
}
