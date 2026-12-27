// Testing (IMOQ_TEST_WATCH, IMOQ_TEST_PLAYER: docs/testing.md): is the world left asleep, dark or
// with Kite held? And a player who tries every menu with the pad.
//
// Online the menus open over the running world (menu.cpp: PcMenuLive), so nothing wakes threads some
// other code put to sleep for a closing menu to wake. The watch looks each frame from the thread
// control's own loop, which nothing puts to sleep, and logs what stays wrong for two seconds.
#include "portability.h"
#include "source/book.h"
#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/entctrl.h"
#include "source/event.h"
#include "source/spc.h"
#include "source/spcchar.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/stream.h"
#include "source/message.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/player.h"
#include "source/testhook.h"
#include "system/fade.h"
#include "system/thread.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include <cmath>
#include <map>
#include <string>

extern "C" void ps2_log(const char* fmt, ...);
extern "C" void PC_PadPress(unsigned int bits); // port/ps2/libpad.cpp
extern "C" int PC_PadPressing(void);
extern int PC_BookUp; // book.cpp

#if IMOQ_TEST_SWITCHES
namespace {

int s_in_menu;   // frames the open menu has been open
int s_world_ran; // frames the game control thread ran: it sleeps with the world

struct Fault {
    const char* what;
    int frames;
    bool told;
};
// Logged once it has lasted `limit` frames, and again when it ends.
void fault(Fault& f, bool now, int limit, const char* detail)
{
    if (!now) {
        if (f.told) {
            ps2_log("[watch] over: %s, after %d frames", f.what, f.frames);
        }
        f.frames = 0;
        f.told = false;
        return;
    }
    if (++f.frames >= limit && !f.told) {
        f.told = true;
        ps2_log("[watch] FAULT: %s: %s", f.what, detail);
    }
}

bool covers(const ccScFade* fade) // a finished fade that hides the screen
{
    for (const ccScFadeElement& e : fade->elm) {
        if (e.status && e.cnt >= e.tcnt && ((e.col1 >> 24) & 0xFF) >= 0x40 && e.sx >= 500.0f && e.sy >= 380.0f) {
            return true;
        }
    }
    return false;
}

void watch()
{
    static Fault asleep{"the world is asleep and nothing will wake it"}, dark{"the screen is covered with no menu open"},
        dim{"the background is dimmed with no menu open"}, held{"Kite is held with no menu open"}, box{"a message box is left with no menu open"};
    static int menu = -1, opened, ran, slept;
    if (!ccMenu || !plw.pw || !game || !eventMng) {
        return;
    }
    int down = 0;
    std::string names;
    for (ccTscb* t = tscbCtrl; (t = t->GetLink()) != 0;) {
        if (t->sleep > 0 && !(t->mask & 2) && !t->del) {
            if (down++ < 6) {
                names += std::string(down > 1 ? ", " : "") + (t->name ? t->name : "?") + (t->sleep > 1 ? "*" + std::to_string(t->sleep) : "");
            }
        }
    }
    const int now = ccMenu->CheckMenuType();
    const bool scene = eventMng->puppetShow || ccGetStreamAdrs() /* a menu's own: a boss's Data Drain, Gate Hacking */ || PC_BookUp || (dtMenu && (dtMenu->still || dtMenu->CheckMenuType() != -1)) || game->request[0];
    char detail[400];
    snprintf(
        detail, sizeof detail, "area %d, menu %d step %d, still %d, %d asleep (%s), pause %d, background %d", game->area, now, ccMenu->proccess, ccMenu->still,
        down, names.c_str(), plw.pw->pauseSW, ccMenu->bgStatus
    );
    fault(asleep, down > 0 && !ccMenu->still && !scene, 120, detail);
    const bool idle = now == -1 && !scene && ccMenu->openReqNum < 0;
    fault(dark, idle && (covers(ccMenu->menuFade) || covers(scFadeDef)), 120, detail);
    fault(dim, idle && (ccMenu->bgStatus == 1 || ccMenu->bgStatus == 2), 120, detail);
    fault(held, idle && plw.pw->pauseSW, 180, detail);
    fault(box, idle && ccMsg && ccMsg->windowStatus != 0 && ccMsg->waitCloseCnt == 0 && ccMsg->windowAlpha > 0, 600, detail);

    static int shown;
    if ((eventMng->puppetShow != 0) != (shown != 0)) {
        shown = eventMng->puppetShow != 0;
        ps2_log("[watch] a scene %s (area %d), menu %d, still %d", shown ? "begins" : "is over", game->area, now, ccMenu->still);
    }

    // Each menu as it closes: how much of the time the world went on
    if (now != -1 && menu == -1) {
        opened = ran = slept = 0;
        s_world_ran = 0;
        ps2_log("[watch] menu %d open (area %d)", now, game->area);
    }
    if (now != -1) {
        s_in_menu = ++opened;
        slept += ccMenu->still != 0;
    }
    else if (menu != -1) {
        ps2_log("[watch] menus closed after %d frames: the world ran in %d, was held in %d", opened, s_world_ran, slept);
    }
    if (now == -1) {
        s_in_menu = 0;
    }
    menu = now;
}

// IMOQ_TEST_TWO_JOIN=A,B: two cast members join on the same frame, 300 frames into the town, each on a
// thread as the Party menu's Add: what an Add does as another player joins.
void add_thread(ccTscb* t)
{
    t->mask |= 0x12;
    t->name = "TEST TWO JOIN";
    int id = t->param[1];
    int place = ccPartyManager.AddMember(id);
    ps2_log("[watch] two join: cast %d in place %d, the party now %d, %d, %d", id, place, ccPartyManager.memberID[0], ccPartyManager.memberID[1], ccPartyManager.memberID[2]);
    for (;;) {
        t->Breath(1);
    }
}

void two_join()
{
    static int a = -1, b, frames;
    if (a < 0) {
        const char* e = getenv("IMOQ_TEST_TWO_JOIN");
        a = 0;
        if (e) {
            sscanf(e, "%d,%d", &a, &b);
        }
    }
    if (a > 0 && game && game->area == 0 && !game->request[0] && plw.pw && ++frames == 300) {
        for (int id : {a, b}) {
            ccTscb* t = ccStartThread(add_thread, 0x22, 0x1000);
            t->SetParam(1, id);
        }
    }
}

// IMOQ_TEST_SCENE_CUT=N: 300 frames into a field cutscene stream N plays over the running world, and
// Kite gates to town partway through it: what a party's gate or a lost server does to one.
void scene_cut()
{
    static const int scene = getenv("IMOQ_TEST_SCENE_CUT") ? atoi(getenv("IMOQ_TEST_SCENE_CUT")) : 0;
    static int frames;
    if (!scene || frames > 600 || !game || game->area != 1 || game->request[0] || !plw.pw) {
        return;
    }
    if (++frames == 300) {
        ccTscb* t = ccStartThread(ccThExecuteStream, 0x41, 0x1000);
        t->param[0] = scene;
        ps2_log("[watch] scene cut: scene %d plays", scene);
    }
    if (frames == 600) {
        ps2_log("[watch] scene cut: to town, the scene %s", ccGetStreamAdrs() ? "playing" : "not playing");
        frames++;
        game->ChangeArea(0, game->town < 0 ? 0 : game->town);
    }
}

// IMOQ_TEST_MEANWHILE=down|sleep|scene|gate|member|target[:EVERY]: what the running world can do behind an open
// menu, once in every EVERY menus (2), a little after it opened: Kite takes a hit of all his HP, falls
// asleep, a scene starts, the party's gate takes him to town, or a party member leaves.
// target: what a Data Drain is on goes while the drain's menu fades in.
void meanwhile()
{
    static int on = -1, every = 2, menus, at, scene;
    static char what[16];
    static bool was;
    if (on < 0) {
        const char* e = getenv("IMOQ_TEST_MEANWHILE");
        on = e && *e ? 1 : 0;
        if (on) {
            const char* c = strchr(e, ':');
            snprintf(what, sizeof what, "%.*s", c ? (int)(c - e) : 15, e);
            every = c ? atoi(c + 1) : 2;
        }
    }
    if (!on || !ccMenu || !plw.pw || !eventMng || game->request[0]) {
        return;
    }
    if (!strcmp(what, "target")) {
        static int fading;
        fading = ccMenu->CheckMenuType() == 66 && ccMenu->proccess == 0 ? fading + 1 : 0;
        if (fading == 10 && cmndTarget) {
            ps2_log("[watch] meanwhile: the drain's target goes");
            ccDeleteCmnd(cmndTarget);
        }
        return;
    }
    if (scene && --scene == 0) {
        eventMng->puppetShow = 0;
        ps2_log("[watch] meanwhile: the scene is over");
    }
    const bool open = s_in_menu > 0;
    if (open && !was) {
        at = ++menus % every == 0 ? 40 + rand() % 200 : 0;
    }
    was = open;
    if (!at || s_in_menu < at || ccMenu->still) {
        return;
    }
    at = 0;
    ps2_log("[watch] meanwhile: %s, behind menu %d step %d (area %d)", what, ccMenu->CheckMenuType(), ccMenu->proccess, game->area);
    if (!strcmp(what, "down") && game->area != 0 && !plw.pw->condition.dead) {
        plw.pw->EntryAffect(plw.pw, 1, plw.pw->HP, 1, 0);
    }
    else if (!strcmp(what, "sleep")) {
        plw.pw->condition.sleep = 300;
    }
    else if (!strcmp(what, "scene")) {
        eventMng->puppetShow = 1;
        scene = 400;
    }
    else if (!strcmp(what, "gate") && game->area != 0) {
        game->ChangeArea(0, game->town < 0 ? 0 : game->town);
    }
    else if (!strcmp(what, "member")) {
        for (int i = 2; i > 0; i--) {
            if (ccPartyManager.memberID[i] != -1) {
                ccPartyManager.DelMember(i);
                break;
            }
        }
    }
}

// IMOQ_TEST_OBJECTS=1[:MASK]: between menus, Kite is put beside the next thing here to use (boxes,
// symbols, statues, springs, food, party members; MASK: their type bits) and the action button pressed. =2: that alone, no menus of his own.
int s_at_object; // frames left to press it in
void objects()
{
    static int on = -1, mask = 0x0FFFFF06, wait;
    static std::map<void*, int> used;
    static std::map<int, int> kinds;
    static int where = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_TEST_OBJECTS");
        on = e && *e && *e != '0';
        const char* c = on ? strchr(e, ':') : 0;
        if (c) {
            mask = (int)strtol(c + 1, 0, 0);
        }
    }
    if (!on || !plw.pw || !g_entCtrl || !ccMenu || !eventMng || eventMng->puppetShow || game->request[0] || (game->area != 1 && game->area != 2)
        || !game->enableReset) {
        return;
    }
    if (game->area == 1 && getenv("IMOQ_TEST_INTO_DUNGEON")) {
        return; // (on the way there)
    }
    const int here = game->area * 100000 + game->GetField() * 10;
    if (here != where) {
        where = here;
        used.clear();
        wait = 240;
    }
    if (s_at_object > 0 && --s_at_object == 0 && ccMenu->CheckMenuType() == -1) {
        cmndTargetFix = 0;
        ps2_log("[player] nothing opened there");
    }
    if (s_in_menu || ccMenu->CheckMenuType() != -1 || plw.pw->condition.dead || --wait > 0) {
        return;
    }
    wait = 200;
    ccChar* next = 0;
    int kind = 0;
    auto offer = [&](ccChar* o) {
        int k = o && o->base ? o->base->type & mask : 0;
        if (game->area == 2 && k && (fabsf(o->pos[0] - plw.pw->pos[0]) > 6000.0f || fabsf(o->pos[1] - plw.pw->pos[1]) > 6000.0f)) {
            k = 0; // (another room's)
        }
        if (k && !used[o] && (!next || kinds[k] < kinds[kind])) {
            next = o;
            kind = k;
        }
    };
    ccEntryObj* o = g_entCtrl->gimHead;
    for (int i = 0; i < g_entCtrl->gimNum && o; i++, o = o->next) {
        static int told;
        if (o->base && (o->base->type & 0x300000) && told != g_entCtrl->floor + 1) {
            told = g_entCtrl->floor + 1;
            ps2_log("[player] a %s on floor %d, room %d", o->base->name ? o->base->name : "statue", o->entParam.floor, o->entParam.block);
        }
        offer(o);
    }
    for (int i = 1; i < 3; i++) {
        if (ccPartyManager.memberID[i] != -1) {
            offer(ccPartyManager.memberChar[i]);
        }
    }
    if (!next) {
        return;
    }
    used[next] = 1;
    kinds[kind]++;
    if (!(kind & 6)) {
        plw.pw->pos[0] = next->pos[0] + 150.0f;
        plw.pw->pos[1] = next->pos[1];
        plw.pw->pos[2] = next->pos[2];
    }
    else {
        next->pos[0] = plw.pw->pos[0] + 120.0f;
        next->pos[1] = plw.pw->pos[1];
        used[next] = 0; // (a member again and again, as they do different things)
        kinds[kind] += 2;
    }
    ccChangeCmndTarget(next);
    cmndTargetFix = 1; // (not the nearest one ahead instead)
    s_at_object = 100;
    ps2_log("[player] at a thing of type %#x (%s)", (unsigned)kind, next->base->name ? next->base->name : "?");
}

// ---- the player ----
//
// Each press goes to what was tried least in this place: menu, step, row and button. Buttons that
// leave count for more, so the pages are gone through first. IMOQ_TEST_PLAYER=SEED; SEED:1 opens the
// next menu at once, into whatever begins then.
struct Player {
    int on = -1, wait, idle, pages, presses, leave;
    unsigned seed;
    std::map<std::string, int> tried;
};
Player s_player;

unsigned roll()
{
    s_player.seed = s_player.seed * 1103515245u + 12345u;
    return (s_player.seed >> 16) & 0x7FFF;
}

void play()
{
    Player& p = s_player;
    if (p.on < 0) {
        const char* e = getenv("IMOQ_TEST_PLAYER");
        p.on = e && *e ? 1 : 0;
        p.seed = e ? (unsigned)atoi(e) : 0;
        if (p.on) {
            ps2_log("[player] IMOQ_TEST_PLAYER: seed %u", p.seed);
        }
    }
    if (!p.on || !ccMenu || !saveData || !game || !plw.pw || !eventMng || game->area < 0 || game->area > 2 || game->request[0]) {
        return;
    }
    if (dtMenu && dtMenu->CheckMenuType() != -1) {
        return;
    }
    if (PC_PadPressing() || --p.wait > 0) {
        return;
    }
    const int menu = ccMenu->CheckMenuType();
    const int ok = saveData->assignPADok, cancel = saveData->assignPADcancel;
    struct Choice {
        int bits, cost;
        const char* name;
    };
    Choice list[8];
    int n = 0;
    p.wait = 7 + (int)(roll() % 10);
    if (menu == -1) {
        if (s_at_object > 0) {
            p.presses = 0;
            p.leave = 6 + (int)(roll() % 24);
            p.idle = 0;
            p.wait = 12;
            if (cmndTarget) {
                PC_PadPress(saveData->assignPADaction);
            }
            return;
        }
        static const bool only = getenv("IMOQ_TEST_OBJECTS") && *getenv("IMOQ_TEST_OBJECTS") == '2';
        if (only) {
            return;
        }
        static const bool eager = getenv("IMOQ_TEST_PLAYER") && strchr(getenv("IMOQ_TEST_PLAYER"), ':');
        if (!eager && ++p.idle < 3) { // (time to look for what stays wrong once it's closed)
            p.wait = 70;
            return;
        }
        p.idle = p.presses = 0;
        p.leave = 8 + (int)(roll() % 30);
        list[n++] = {saveData->assignPADpersonal, 1, "personal"};
        list[n++] = {saveData->assignPADchat, 2, "party"};
        list[n++] = {saveData->assignPADoption, 3, "option"};
        if (cmndTarget) {
            list[n++] = {saveData->assignPADaction, 1, "action"};
        }
    }
    else {
        // Nothing that ends the run: Log Out's and Reset's own questions, and Aura Settings
        if (menu == kMenuLogout || menu == kMenuReset || menu == kMenuAura) {
            p.wait = 40;
            PC_PadPress(cancel);
            return;
        }
        if (++p.presses > p.leave) { // (enough: out, as a player does: back, or OK where only that goes on)
            if (p.presses == p.leave + 90) {
                ps2_log("[watch] FAULT: the menu can't be left: menu %d step %d, still %d, message %d", menu, ccMenu->proccess, ccMenu->still, ccMsg ? ccMsg->windowStatus : -1);
            }
            PC_PadPress(p.presses % 4 == 0 ? ok : cancel);
            return;
        }
        list[n++] = {ok, 2, "ok"};
        list[n++] = {SCE_PADLdown, 2, "down"};
        list[n++] = {SCE_PADLup, 5, "up"};
        list[n++] = {SCE_PADLright, 4, "right"};
        list[n++] = {SCE_PADLleft, 7, "left"};
        list[n++] = {cancel, 5, "cancel"};
        list[n++] = {SCE_PADR1, 9, "R1"};
    }
    char place[64];
    snprintf(place, sizeof place, "%d.%d.%d", menu, menu == -1 ? game->area : ccMenu->proccess, menu == -1 ? 0 : (int)ccTestHook.menuSelect);
    if (menu != -1 && p.tried.find(std::string(place) + ".seen") == p.tried.end()) {
        p.tried[std::string(place) + ".seen"] = 1;
        p.pages++;
        ps2_log("[player] new: menu %d, step %d, row %d (%d so far)", menu, ccMenu->proccess, (int)ccTestHook.menuSelect, p.pages);
    }
    int best = 0, least = 1 << 30;
    for (int i = 0; i < n; i++) {
        const int cost = (p.tried[std::string(place) + "." + list[i].name] + 1) * list[i].cost * 16 + (int)(roll() % 24);
        if (cost < least) {
            least = cost;
            best = i;
        }
    }
    p.tried[std::string(place) + "." + list[best].name]++;
    PC_PadPress(list[best].bits);
}

} // namespace

// gamectrl's frame (debug_tools.cpp): it runs only while the world does.
void PC_WorldRan()
{
    s_world_ran++;
    objects();
    two_join();
    scene_cut();
    meanwhile(); // (a scene change ends the thread there and then)
}

// thread.cpp's control loop, each frame (ccTestTick).
void PC_WorldWatch()
{
    static const bool on = getenv("IMOQ_TEST_WATCH") && *getenv("IMOQ_TEST_WATCH") != '0';
    if (on) {
        watch();
    }
    play();
}
#else
void PC_WorldRan() {}
void PC_WorldWatch() {}
#endif
