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
#include "source/message.h"
#include "source/event.h"
#include "source/sndlib.h"
#include "system/font.h"
#include "system/syslayer.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "string.h"
#include "stdio.h"
#include "../net/presence.h"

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
int PC_NetMemberPeer(int peer);
int PC_NetMemberIs(ccChar* c);
void PC_NetMembersLeaveAll();
ccChar* PC_NetMemberChar(int k, int* body, const char** name, int* peer);

namespace {

const int kSlots = 8;

// The event NPC whose entry builds each body's avatar (npcTbl: EVSPC..); Kite, Mia and Orca have
// none and borrow Aura's (136): the avatar is given the body file either way.
// The top of each body's model, hair and hats included (game units above its feet; from the rest
// pose of the decomp's glTF export, tools/look_server.py): the name goes just above it.
const float kBodyTop[18] = { 129, 181, 172, 182, 172, 193, 163, 139, 187, 182, 149, 135, 157, 158, 178, 156, 156, 214 };
const float kNameAbove = 20.0f;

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
    const char* file = PC_BodyFile(body); // "cbu5body"
    shared[0] = 0;
    if (imoq_look_body(peer, body, shared, 32)) {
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
    fl.category = 9;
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
    const char* file = PC_BodyFile(r.body);
    sprintf(s.anm[0], "ANM_%.4swal0", file);
    sprintf(s.anm[1], "ANM_%.4srun0", file);
    sprintf(s.anm[2], "ANM_%.4snut2", file);
    for (int k = 0; k < 3; k++) {
        s.anmTbl[k] = s.anm[k];
    }
    int id = kBodyNpc[r.body];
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
        return false;
    }
    ccDeleteCmnd(obj);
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
    s.param.base.height = (kBodyTop[r.body] + kNameAbove + 45.0f) / 0.9f;
    s.pc->base = &s.param.base;
    s.target = r.state;
    for (int k = 0; k < 10; k++) {
        s.look[k] = r.look[k];
    }
    s.job = r.job;
    s.weapon = r.weapon;
    hold_weapon(s.pc, r.job, r.weapon); // first: the weapon is coloured with the rest
    // (a mod's new body, shared as its base's look, keeps its colours as on its player's game)
    PC_AvatarLook((int)(&s - g_slots), s.pc->clump, imoq_look_own_colours(s.shared) ? -1 : r.body, s.look);
    gate_in(s);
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
    s.param.base.height = kBodyTop[s.body];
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
    sceVu0FVECTOR ofs = { 0.0f, 0.0f, kBodyTop[body] + kNameAbove, 0.0f }; // 16-byte aligned, as the vector maths wants
    int hv[4];
    if (ccCalcTagPosChar(c, hv, ofs, 1) != 1) {
        return;
    }
    if (!tag) {
        tag = ccInitKanji(32, 0);
    }
    tag->layer = g_names;
    tag->SetColor(imoq_party_has(peer) ? 20 : 7); // in Kite's party: the font's green (font.cpp, "G")
    tag->SetAlpha(0x80);
    tag->SetDrawPos(hv[0] - (int)strlen(name) * 5, hv[1] - 18); // about 10 pixels a character
    tag->Disp((char*)name);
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
    st->zone = game->area == 0 ? 0 : (int)(worldman->A * 1000000 + worldman->B * 1000 + worldman->C);
    st->floor = game->area == 2 ? game->floor : -1;
    st->block = game->area == 2 ? game->block : -1;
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
    imoq_presence_state(&st);
}

} // namespace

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
// menu, go to the other players too (only while a menu is open: Kite's own shouts, such as the
// battle orders as a fight starts, stay his). Another player's party member only says what that player
// types: the cast member's own lines (arrivals, treasure, battle cries) are dropped (1).
int PC_ChatOpened(ccChar* c, const char* m)
{
    if (!g_showing && m && *m && c && c == ccPartyManager.GetMemberChar(0) && imoq_online_active() && ccMenu && ccMenu->menu != -1) {
        imoq_chat_say(m);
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
void PC_PartyGateOut(int w0, int w1, int w2)
{
    if (imoq_online_active() && game && !member_leaves()) {
        imoq_party_gate(w0, w1, w2, game->GetServer());
    }
}

// menu.cpp (GateoutMenu, GtTownMenu): Kite goes back to a town from a field; a party he leads
// follows. Sent as a gate with no keywords (w0 -1, w1 the town).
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
            return;
        }
        if (to_town ? game->area == 0 : game->area != 0) {
            g_follow = 0;
            ps2_log(to_town ? "[party] already in town: not following the leader's gate" : "[party] not in town: not following the leader's gate");
            return;
        }
        if (!to_town && game->GetServer() != g_follow_w[3]) {
            ps2_log("[party] the leader gated out from another server (%d, here %d): following anyway", g_follow_w[3], game->GetServer());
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
        snprintf(line, sizeof line, "%s played a Sprite Ocarina: the party leaves the dungeon.", name[0] ? name : "A member");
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
        DUNGEON* d = worldman->dungeon[game->GetDungeon()];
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
    if (!g_floor_follow || !game || !worldman || game->request[0] || !game->enableReset || game->inBattle || in_scene()) {
        return;
    }
    g_floor_follow = 0;
    imoq_avatar_state here;
    where(&here);
    int area = g_floor_to[0], dungeon = g_floor_to[1], floor = g_floor_to[2];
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
        if (worldman->flag != 1 || (info && info->model == 1) || dungeon != 0) {
            ps2_log("[party] can't follow the leader into this dungeon (field %d, floor %d)", game->GetField(), floor);
            return;
        }
        ps2_log("[party] following the leader into the dungeon");
        worldman->eventAreaNumber = game->GetField();
        worldman->position[0] = 0.0f;
        worldman->position[1] = 0.0f;
        worldman->position[2] = 0.0f;
        worldman->position[3] = 0.0f;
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
    DUNGEON* d = worldman->dungeon[game->GetDungeon()];
    if (!d || dungeon != game->GetDungeon() || floor == d->level || floor < 0 || floor >= 10 || worldman->flag != 2) {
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
} // namespace

void PC_StoryLeavingWorld();

void PC_LeaveWorld()
{
    PC_StoryLeavingWorld();
    if (imoq_online_active()) {
        ps2_log("[presence] left The World");
        imoq_presence_away();
    }
}

// gamectrl.cpp (PC_GameCtrlFrame), each frame of the game control thread.
void net_frame();

void PC_NetFrame()
{
    if (!imoq_online_active()) {
        return;
    }
    init();
    net_frame();
    // Again last: this frame's own changes (another player's member knocked out, net_members.cpp)
    // may complete the wipe, and the game control checks for one right after (gamectrl.cpp).
    forced_gate_out();
}

void net_frame()
{
    g_frame++;
    forced_gate_out();
    follow_gate();
    take_party_out();
    lead_floors();
    follow_floor();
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
    int n = imoq_presence_remotes(r, kSlots);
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
            gate_out(s);
            continue;
        }
        char shared[32];
        if (!imoq_look_body(s.peer, s.body, shared, sizeof shared)) {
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
    draw_names();
    show_chat();
    for (int j = 0; j < n && !made; j++) { // at most one new avatar a frame (its file may load)
        const imoq_remote& rp = r[j];
        if (!rp.has_info || !rp.has_state || !game || !same_place(rp.state) || !g_entCtrl) {
            continue;
        }
        if (rp.body < 0 || rp.body >= 18 || PC_NetMemberPeer(rp.peer)) {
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
