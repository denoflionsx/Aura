#include "pc_hud.h"
#include "source/testhook.h"
#include <vector>
#include <algorithm>
#include "source/gamectrl.h"
#include "math.h"
#include "string.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/loaddisp.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/player.h"
#include "source/spcchar.h"
#include "source/uprollstr.h"
#include "source/ccSaveData.h"
#include "source/event.h"
#include "source/gameover.h"
#include "source/menu.h"
#include "source/message.h"
#include "source/personal.h"
#include "source/skill.h"
#include "source/world_man.h"
#include "source/entctrl.h"
#include "source/sndlib.h"
#include "system/fade.h"
#include "system/system.h"
#include "system/font.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include "system/thread.h"

#include <iterator>
#include "imoq/text.h"

namespace {

struct CmndSortScratch {
    float dist;
    float dirc;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR posPl;
};

struct NearPersonSearchScratch {
    float dist;
    float distm;
    sceVu0FVECTOR pos0;
    sceVu0FVECTOR pos1;
};

struct AreaCmndCheckScratch {
    float dist;
    sceVu0FVECTOR pos0;
    sceVu0FVECTOR pos1;
};

struct TagPosCharScratch {
    sceVu0FVECTOR pos;
    sceVu0IVECTOR hv;
};

struct FlyFontScratch {
    sceVu0IVECTOR hv;
};

} // namespace

class ccRecoveryReq {
public:
    /* 0x00 */ ccChar* cmnd;
    /* 0x04 */ int recovery;
    /* 0x08 */ int cnt;
}; /* size 0xc */

class ccFlyFont {
public:
    /* 0x00 */ int color;
    /* 0x04 */ int cnt;
    /* 0x08 */ int num;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ char str[16];
    /* 0x30 */ int xofs;
    /* 0x34 */ float sx;
    /* 0x38 */ float sy;
    float cntF;
}; /* size 0x40 */

ccChar* cmndPcRoot;
ccChar* cmndPcLast;
ccChar* cmndEneRoot;
ccChar* cmndEneLast;
ccChar* cmndObjRoot;
ccChar* cmndObjLast;
ccChar* cmndSortRoot;
ccChar* cmndTarget;
ccChar* cmndTargetPrev;
int cmndTargetFix;
int cmndTargetPriNum;
int compulsionGameOver;
int menuClrWait;

// The port's local co-op (port/game/coop.cpp).
int PC_CoopMenuRequest();
int PC_CoopMemberIndex();
int PC_NetMemberIs(ccChar* c); // port/game/net_members.cpp: another player's party member
int PC_LootMenuRequest(); // port/game/net_enemies.cpp: an item won in a loot roll (menu 29)
int PC_TradeMenuRequest(); // ... its menu (48) once their list has come
int PC_StoryHolding(); // port/game/net_story.cpp: a scene's load held for the server's story
ccChar* PC_TargetLock(); // port/game/targeting.cpp: a locked enemy, else 0
// Whether a locked target is within the distance ccCheckTargetRange takes one at (300 beyond
// both bodies, 150 in a battle; the facing it also asks isn't, as the attack turns Kite to it).
static int PcLockInReach(ccChar* pl, ccChar* t)
{
    if (!pl || !t) {
        return 0;
    }
    float ds = game->inBattle ? 150.0f : 300.0f;
    return t->cmndDist <= t->GetBaseParam()->width + ds + pl->GetBaseParam()->width;
}
int PC_DrainMenuRequest(); // port/game/actions.cpp: a Data Drain used without a menu (menu 66), else 0
int PC_InviteMenuRequest(); // port/game/net_party.cpp: the party menu for another player's invitation
int PC_ScriptNpcTalk(ccChar* c); // port/game/net_presence.cpp: Kite talks to a server's script NPC
ccChar* PC_ShopMenuRequest(); // ... and a shop it opens for him
extern "C" int imoq_owner_is_server(void); // port/net: the field's owner is a server
extern "C" int imoq_personal_claimed(void); // port/ps2/ui_state.cpp: a UI mod takes the Personal button (menu.claim)
extern "C" void imoq_personal_press(void);
int PC_UiPersonalBypass();                 // port/game/ui_actions.cpp: menu.open("personal") lets the claim go
extern "C" void ps2_log(const char* fmt, ...);
static int ccCheckTargetRange(ccChar* cmnd);
static int Int2StrFF(char* str, int r, int k);

static void ccSortCmnd(ccChar* cmnd);
ccChar* ccSelectTarget(int f);
static int ccCheckInAreaCmnd(ccChar* ch, int type, int dcon, float lim);

inline void ResetInBattle(ccGame* g)
{
    g->inBattle = 0;
    g->inBattleCnt = 0;
}

inline void OpenMenu(ccMenuCtrl* m, int n, int mode)
{
    m->openReqNum = n;
    m->mode = mode;
    m->firstTime = 1;
}

inline void SetSaveMapMode(ccSaveData* s, int n, char v)
{
    s->mapMode[n] = v;
}

static inline ccSpcChar* SpcChar(int n)
{
    return ccSpcManager.registry[n].charPtr;
}

static inline int ActDisable(ccCondition* c)
{
    return c->sleep | c->paralysis | c->confusion | c->charm;
}

void PC_GameCtrlFrame(); // port/game/debug_tools.cpp: each frame (the debug warp; online also a body change, other players)

void ccThGameCtrl(ccTscb* tsm)
{
    int cmndNum;
    ccChar* cmnd;
    ccPlayer* pl;
    int startCnt;
    int pow;
    int powOld;
    cmndNum = 0;

    startCnt = 0;
    pow = 0;

    tsm->name = "GAME CTRL";

    ccInitFlyFont();

    ccInitRecoveryReq();

    worldman->townMapMode = saveData->GetMapMode(0);
    worldman->fieldMapMode = saveData->GetMapMode(1);
    worldman->dungeonMapMode = saveData->GetMapMode(2);

    cmndPcRoot = 0;
    cmndPcLast = 0;
    cmndEneRoot = 0;
    cmndEneLast = 0;
    cmndObjRoot = 0;
    cmndObjLast = 0;

    cmndTarget = 0;
    cmndTargetPrev = 0;
    cmndTargetFix = 0;
    cmndTargetPriNum = 0;

    cmndSortRoot = 0;

    compulsionGameOver = 0;
    do {
        tsm->Breath(1);
    } while (!(cmnd = ccPartyManager.GetMemberChar(0)));
    pl = (ccPlayer*)cmnd;
    for (;;) {
        tsm->Breath(1);
        ccTestHook.playerReady = 0;

        PC_GameCtrlFrame();
        if (checkPartyAnnihilation() || compulsionGameOver) {
            compulsionGameOver = 1;

            SetPauseFlag(1, game);

            ccMenu->SetMenuForbid(1);
            SetPanelStatus(3, ccMenu);
            SetMapStatus(3, ccMenu);

            ccMenu->CloseMenu();
            ccMsg->Close();
            {
                int i;
                ccSpcChar* ch;
                int df;
                for (i = 0; i < 5; i++) {
                    ch = SpcChar(i);
                    if (ch) {
                        df = ch->condition.dead;

                        if (df == 0 || df == 5) {
                            ch->ManualModeAI(1);
                            ch->ai->SetRemoteCmd(0);
                        }

                        ccDeleteCmnd(ch);
                    }
                }
            }

            ccClearConditionAllEnemy();

            tsm->Breath(1);
            ccChat->CloseChat();
            ccChangeCmndTarget(0);

            ccSndGameOver();
            {
                ccTscb* tscbG;
                int cnt;
                int i;
                ccSpcChar* ch;
                int df;
                tscbG = ccStartThread(ccThGameOver, 0x21, 0x800);
                tscbG->param[0] = 0;

                SetStatus(6, game);

                cnt = 0;
                while (tscbG->param[0] <= 0) {
                    if (PC_IsFixedTick() && cnt++ == 20) {
                        compulsionGameOver = 2;
                    }
                    for (i = 0; i < 5; i++) {
                        ch = SpcChar(i);
                        if (ch && ccCheckTarget(ch)) {
                            df = ch->condition.dead;

                            if (df == 0 || df == 5) {
                                ch->ManualModeAI(1);
                                ch->ai->SetRemoteCmd(0);
                            }

                            ccDeleteCmnd(ch);
                        }
                    }

                    ccMenu->SetMenuForbid(1);
                    SetPanelStatus(3, ccMenu);
                    SetMapStatus(3, ccMenu);

                    tsm->Breath(1);
                }
                compulsionGameOver = 2;
                game->InitScene();
                tsm->mask |= 1;
                ccDeleteAllThread();
                tsm->mask &= ~1;

                ccSys->SetClearColor(0);
                tsm->Breath(2);

                ccAddRequestFileListGameOver();

                tscbG->param[0] = 2;

                ccDeleteThread(tsm);
                for (;;) {
                    tsm->Breath(1);
                }
            }
        }

        ccCtrlRecoveryReq();

        cmndSortRoot = 0;

        ccSortCmnd(cmndPcRoot);
        ccSortCmnd(cmndEneRoot);
        ccSortCmnd(cmndObjRoot);

        if (ccMenu->menu != kMenuDataDrain) {
            ccCharBaseParam* b;
            int ib;
            int i;
            b = cmnd->base;
            if (ccCheckTargetTypeId(b->type, b->id)) {
                ib = 0;

                if (game->inBattleDist < 0.0f && game->field > 0 && game->field <= 12) {
                    ib = 1;
                }
                else if (game->inBattleDist == -2.0f) {
                    ib = 1;
                }
                else {
                    for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
                        if (ccPartyManager.memberChar[i]) {
                            if (ccCheckInAreaCmnd(ccPartyManager.memberChar[i], 0xE0, 6, game->GetInBattleDist())) {
                                ib = 1;
                                break;
                            }
                        }
                    }
                }
                game->SetInBattle(ib);
            }
            else {
                ResetInBattle(game);
            }
        }

        if (ccCheckGtHackAnm()) {
            continue;
        }

        if (menuClrWait > 0) {
            if (PC_IsFixedTick()) {
                menuClrWait--;
            }
            continue;
        }
        ccTestHook.playerReady = !ccMenu->forbid && !((ccSpcChar*)plw.pw)->CheckControlMode();
        if (PC_StoryHolding()) {
            ccTestHook.playerReady = 0; // (the load isn't done: the server's step may start a scene)
        }
        int an;

        if (ccSys->pad[0].push & saveData->assignPADmap) {
            if (eventMng->CheckOperate(13, 0)) {
                worldman->ChangeMapMode();

                an = game->GetArea();
                switch (an) {
                case 0:
                    SetSaveMapMode(saveData, 0, worldman->townMapMode);
                    break;
                case 1:
                    SetSaveMapMode(saveData, 1, worldman->fieldMapMode);
                    break;
                case 2:
                    SetSaveMapMode(saveData, 2, worldman->dungeonMapMode);
                    break;
                }
            }
        }

        if (!ccPlayerMenuCheck()) {
            continue;
        }

        if (ccLoadDispCheck()) {
            continue;
        }

        if (startCnt < 5) {
            if (PC_IsFixedTick()) {
                startCnt++;
            }
            continue;
        }

        switch (cmndNum) {
        case 0:
            if (ccMenu->CheckMenuType() != -1) {
                break;
            }
            if ((ccMenu->openReqNum & ~kMenuOpenNoWindow) != kMenuStream) {
                int f;
                ccCondition* con;
                int i;
                int fn;
                powOld = pow;
                pow = ccSys->pad[0].powL;
                if (!cmndTargetFix) {
                    if (ccCheckTarget(plw.pw) && ccSkillCheck(cmnd) < 2) {
                        f = 0;
                        if (!cmndTarget) {
                            cmndTargetPriNum = 0;
                        }
                        else if (pow >= 0x40 && powOld < 0x40) {
                            f = 2;
                        }
                        else {
                            f = 1;
                        }

                        ccChar* lock = PC_TargetLock(); // a locked enemy (Tab: port/game/targeting.cpp)

                        ccChangeCmndTarget(lock ? lock : ccSelectTarget(f));
                    }
                }
                else if (cmndTarget) {
                    cmndTargetPriNum = 0;
                    if (!ccCheckTarget(cmndTarget)) {
                        ccChangeCmndTarget(0);
                    }
                }

                if (!((ccSpcChar*)plw.pw)->CheckControlMode()) {
                    // Local co-op: player 2's Start opens their menu (the member list or the member's menu).
                    // Only asks whether menus are allowed (flag 1): a claim (0) each frame would take the frame's
                    // operation from Kite's own, so examining event targets (the Chaos Gate) would never register.
                    int coopMenu = 0;
                    int drainMenu = 0;

                    ccChar* shopNpc = 0;

                    if (!ccMenu->forbid && eventMng->CheckOperate(10, 1) && (shopNpc = PC_ShopMenuRequest()) != 0) {
                        // A server's script NPC's shop (port/game/net_presence.cpp): as the action
                        // button opens a vendor's, on that NPC.
                        ccChangeCmndTarget(shopNpc);
                        cmndTargetFix = 1;
                        pl->pauseSW = 1;
                        cmndNum = 5;
                        OpenMenu(ccMenu, 0x18, 1);
                    }
                    else if (!ccMenu->forbid && eventMng->CheckOperate(11, 1) && (drainMenu = PC_DrainMenuRequest()) != 0) {
                        // As the skill menu goes on to it (the personal menu: cmndNum 1), keeping
                        // the drained enemy as the target.
                        cmndNum = 1;
                        cmndTargetFix = 1;
                        OpenMenu(ccMenu, drainMenu, 0);
                    }
                    else if (!ccMenu->forbid && eventMng->CheckOperate(10, 1)
                             && ((coopMenu = PC_CoopMenuRequest()) != 0 || (coopMenu = PC_InviteMenuRequest()) != 0 || (coopMenu = PC_LootMenuRequest()) != 0
                                 || (coopMenu = PC_TradeMenuRequest()) != 0)) {
                        // As Kite's chat menu (ChatMenu): drop his target, so its prompt does not cover the menu.
                        cmndNum = 2;
                        cmndTargetFix = 1;
                        ccChangeCmndTarget(0);
                        ccMenu->chatMember = PC_CoopMemberIndex();
                        OpenMenu(ccMenu, coopMenu, 0);
                    }
                    else
                        if (ccMenu->forbid) {
                        if (ccMenu->forbidChatExcept) {
                            if (ccSys->pad[0].push & saveData->assignPADchat) {
                                if (eventMng->CheckOperate(10, 0)) {
                                    cmndNum = 2;
                                    OpenMenu(ccMenu, kMenuChat, 0);
                                }
                            }
                        }
                        break;
                    }

                    if (ccSys->pad[0].push & saveData->assignPADchat) {
                        if (eventMng->CheckOperate(10, 0)) {
                            cmndNum = 2;
                            OpenMenu(ccMenu, kMenuChat, 0);
                            break;
                        }
                    }

                    if (ccSys->pad[0].push & saveData->assignPADoption) {
                        if (eventMng->CheckOperate(12, 0)) {
                            cmndNum = 3;
                            OpenMenu(ccMenu, kMenuOption, 0);
                            break;
                        }
                    }

                    con = cmnd->GetCondition();
                    if (ActDisable(con)) {
                        if (ccMenu->plAttack) {
                            ccMenu->plAttack = 0;
                            cmndTargetFix = 0;
                        }
                        break;
                    }

                    if (ccSys->pad[0].push & saveData->assignPADpersonal) {
                        if (eventMng->CheckOperate(11, 0)) {
                            if (game->area != 0 && imoq_owner_is_server() && imoq_personal_claimed() && !PC_UiPersonalBypass()) {
                                // a field a server runs, where the menu would stop this game while the
                                // world goes on: a UI mod's window instead (menu.claim, mmo-server 5b)
                                imoq_personal_press();
                                static int logged;
                                if (logged++ < 20) {
                                    ps2_log("[menu] the Personal button: a UI mod's window, not the game's menu (menu.claim)");
                                }
                                break;
                            }
                            cmndNum = 1;

                            switch (game->area) {
                            case 0:
                                i = 0;
                                break;
                            case 1:
                                an = game->GetField();
                                if ((an > 0 && an <= 12) || an == 0x43 || (an == 13 && !eventMng->CheckOperate(14, 0))) {
                                    i = 2;
                                }
                                else {
                                    i = 1;
                                }
                                break;
                            case 2:
                                if (worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9) {
                                    i = 1;
                                }
                                else {
                                    i = 2;
                                }
                                break;
                            }
                            OpenMenu(ccMenu, i, 0);
                            break;
                        }
                    }

                    if (con->dead) {
                        if (ccMenu->plAttack) {
                            ccMenu->plAttack = 0;
                            cmndTargetFix = 0;
                        }
                        break;
                    }

                    if (ccSys->pad[0].push & saveData->assignPADaction) {
                        if (eventMng->CheckOperate(9, 0)) {
                            if (!cmndTarget) {
                                cmndNum = 0;
                                pl->pauseSW = 0;
                                break;
                            }
                            fn = cmndTarget->base->type;
                            if ((fn & 0x6) && PC_NetMemberIs(cmndTarget)) { // another player: no orders (trades: the Party menu)
                                cmndNum = 0;
                                pl->pauseSW = 0;
                                break;
                            }
                            if (PC_ScriptNpcTalk(cmndTarget)) { // a server's script NPC: the server answers (port/game/net_presence.cpp)
                                cmndNum = 0;
                                pl->pauseSW = 0;
                                break;
                            }
                            if (fn & 0x6) {
                                if (game->area == 0) {
                                    OpenMenu(ccMenu, kMenuSpc, 1);
                                }
                                else {
                                    OpenMenu(ccMenu, kMenuSpc, 0);
                                }
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x8) {
                                OpenMenu(ccMenu, kMenuPc, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x10) {
                                OpenMenu(ccMenu, kMenuNpc, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0xD00) {
                                OpenMenu(ccMenu, kMenuVender, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x200) {
                                OpenMenu(ccMenu, kMenuFairyshop, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x1000) {
                                OpenMenu(ccMenu, kMenuRecorder, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x8000000) {
                                OpenMenu(ccMenu, kMenuBreeder, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x2000) {
                                OpenMenu(ccMenu, kMenuGate, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x4000) {
                                OpenMenu(ccMenu, kMenuOpenNoWindow | kMenuItemBox, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x8000) {
                                OpenMenu(ccMenu, kMenuOpenNoWindow | kMenuTrapBox, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x10000) {
                                OpenMenu(ccMenu, kMenuOpenNoWindow | kMenuItemObj, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x20000) {
                                OpenMenu(ccMenu, kMenuOpenNoWindow | kMenuTrapObj, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x40000) {
                                OpenMenu(ccMenu, kMenuOpenNoWindow | kMenuSymbol, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x80000) {
                                OpenMenu(ccMenu, kMenuOpenNoWindow | kMenuVirus, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x100000) {
                                OpenMenu(ccMenu, kMenuOpenNoWindow | kMenuItemIdol, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x200000) {
                                OpenMenu(ccMenu, kMenuOpenNoWindow | kMenuTimeIdol, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x400000) {
                                OpenMenu(ccMenu, kMenuFountain, 0);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x800000) {
                                OpenMenu(ccMenu, kMenuOpenNoWindow | kMenuFood, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x4000000) {
                                OpenMenu(ccMenu, kMenuNorainu, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x2000000) {
                                OpenMenu(ccMenu, kMenuOtonainu, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0x1000000) {
                                OpenMenu(ccMenu, kMenuInu, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }
                            else if (fn & 0x10000000) {
                                OpenMenu(ccMenu, kMenuRegistNpc, 1);
                                pl->pauseSW = 1;
                                cmndNum = 5;
                            }

                            else if (fn & 0xE0) {
#ifdef PC_PORT
                                // A Tab-locked enemy (port/game/targeting.cpp: held to 3000 away) beyond
                                // the reach the game's own pick has (ccCheckTargetRange): no swing at the
                                // air, as the original, which never targets one that far.
                                if (cmndTarget == PC_TargetLock() && !PcLockInReach(cmnd, cmndTarget)) {
                                }
                                else
#endif
                                if (!ccSkillCheck(cmnd)) {
                                    ccSkillRequest(cmnd, cmndTarget, 1);
                                    SetPlAttack(1, ccMenu);
                                    cmndTargetFix = 1;
                                }
                                cmndNum = 0;
                            }
                        }
                    }

                    if (ccMenu->plAttack) {
                        if (ccSkillCheck(cmnd) != 1) {
                            ccMenu->plAttack = 0;
                            cmndTargetFix = 0;
                        }
                    }
                }
            }
            break;
        case 1:
        case 2:
        case 3:

        case 4:

            cmndNum = 5;
            [[fallthrough]];

        case 5: {
            int ct;
            switch (ct = ccMenu->CheckMenuType()) {
            case -1:
                cmndNum = 0;
                pl->pauseSW = 0;
                break;
            }
            break;
        }
        }
    }
}

inline void SetCmndDist(ccChar* c, float dist, float dirc)
{
    c->cmndDist = dist;
    c->cmndDirc = dirc;
}

// Sorted by distance from the leader; in range only
static void ccSortCmnd(ccChar* cmnd)
{
    ccPlayer* pl;
    CmndSortScratch* s;
    ccChar* cmnds;
    ccChar* cmndn;
    if ((pl = (ccPlayer*)ccPartyManager.GetMemberChar(0)) != 0) {
        s = static_cast<CmndSortScratch*>(ccSpadAlloc(sizeof(CmndSortScratch)));

        sceVu0CopyVector(s->posPl, pl->posP);
        while (cmnd) {
            if (cmnd != pl) {
                sceVu0CopyVector(s->pos, cmnd->posP);
                s->pos[0] -= s->posPl[0];
                s->pos[1] -= s->posPl[1];
                s->pos[2] = 0.0f;
                s->pos[3] = 1.0f;
                s->dist = sqrtf(sceVu0InnerProduct(s->pos, s->pos));
                s->dirc = atan2f(s->pos[1], s->pos[0]);
                SetCmndDist(cmnd, s->dist, s->dirc);

                if (s->dist <= 3000.0f) {
                    cmnds = cmndSortRoot;
                    if (!cmnds) {
                        cmndSortRoot = cmnd;
                        cmnd->cmndSort = 0;
                    }
                    else if (cmnds->cmndDist > s->dist) {
                        cmnd->cmndSort = cmnds;
                        cmndSortRoot = cmnd;
                    }
                    else {
                        while (1) {
                            cmndn = cmnds->GetCmndSort();
                            if (!cmndn) {
                                cmnds->cmndSort = cmnd;
                                cmnd->cmndSort = 0;
                                break;
                            }
                            else if (cmndn->cmndDist > s->dist) {
                                cmnds->cmndSort = cmnd;
                                cmnd->cmndSort = cmndn;
                                break;
                            }
                            cmnds = cmndn;
                        }
                    }
                }
            }
            cmnd = cmnd->cmndLink;
        }

        ccSpadFree(s);
    }
}

inline ccSpcChar* SpcCharOf(ccChar* c)
{
    return (ccSpcChar*)c;
}

// Enemies, objects, then party; f widens the arc; 2 cycles
ccChar* ccSelectTarget(int f)
{
    ccCondition* con;
    ccChar* ct1[8];
    ccChar* ct2[8];
    int i;
    ccChar* cmnd;
    int ci1;
    int ci2;
    int tr;
    int cset;
    ccSpcChar* spc;
    int cia;
    if (ccCheckTarget(plw.pw)) {
        con = plw.pw->GetCondition();
        if (!con->dead && !con->sleep && !con->confusion && !con->charm && !con->paralysis) {
            for (i = 0; i < std::ssize(ct1); i++) {
                ct1[i] = 0;
                ct2[i] = 0;
            }
            cmnd = cmndSortRoot;
            ci1 = 0;
            ci2 = 0;
            while (cmnd) {
                if (!cmnd->condition.dead) {
                    tr = ccCheckTargetRange(cmnd);
                    if (tr) {
                        cset = 1;
                        if (cmnd->base->type & 0x700000F) {
                            if (InBattle(game) != 0) {
                                cset = 0;
                            }

                            if (game->field > 0 && game->field < 13) {
                                cset = 0;
                            }

                            if (cmnd->condition.confusion || cmnd->condition.charm || cmnd->condition.sleep || cmnd->condition.paralysis) {
                                cset = 0;
                            }

                            if (cmnd->base->type & 4) {
                                spc = SpcCharOf(cmnd);

                                if (spc->actNum == 12 || spc->actNum == 13 || spc->actNum == 14) {
                                    cset = 0;
                                }
                            }
                        }
                        else if (cmnd->base->type & 0xE0) {
                            cset = 1;
                        }
                        else if (cmnd->base->type) {
                            if (!game->inBattle || f < 2) {
                                cset = 1;
                            }
                        }
                        if (cset) {
                            if (tr == 1) {
                                ct1[ci1] = cmnd;
                                ci1++;
                            }
                            else if (tr == 2) {
                                ct2[ci2] = cmnd;
                                ci2++;
                            }
                        }
                    }
                }
                cmnd = cmnd->cmndSort;
            }

            {
                int sum = ci1 + ci2;
                if (f == 2 && sum) {
                    cmndTargetPriNum++;
                    if (cmndTargetPriNum >= sum) {
                        cmndTargetPriNum = 0;
                    }
                }
            }

            cia = 0;
            {
                int i;
                for (i = 0; i < ci1; i++) {
                    if (ct1[i] && (ct1[i]->base->type & 0xE0)) {
                        if (cia >= cmndTargetPriNum) {
                            return ct1[i];
                        }
                        cia++;
                    }
                }
            }
            {
                int i;
                if (f) {
                    for (i = 0; i < ci2; i++) {
                        if (ct2[i] && (ct2[i]->base->type & 0xE0)) {
                            if (cia >= cmndTargetPriNum) {
                                return ct2[i];
                            }
                            cia++;
                        }
                    }
                }
            }
            {
                int i;
                for (i = 0; i < ci1; i++) {
                    if (ct1[i] && !(TypeOf(ct1[i]) & 0x70000EF)) {
                        if (cia >= cmndTargetPriNum) {
                            return ct1[i];
                        }
                        cia++;
                    }
                }
            }
            {
                int i;
                if (f) {
                    for (i = 0; i < ci2; i++) {
                        if (ct2[i] && !(TypeOf(ct2[i]) & 0x70000EF)) {
                            if (cia >= cmndTargetPriNum) {
                                return ct2[i];
                            }
                            cia++;
                        }
                    }
                }
            }
            {
                int i;
                for (i = 0; i < ci1; i++) {
                    if (ct1[i] && (TypeOf(ct1[i]) & 0x700000F)) {
                        if (cia >= cmndTargetPriNum) {
                            return ct1[i];
                        }
                        cia++;
                    }
                }
            }
            {
                int i;
                if (f) {
                    for (i = 0; i < ci2; i++) {
                        if (ct2[i] && (TypeOf(ct2[i]) & 0x700000F)) {
                            if (cia >= cmndTargetPriNum) {
                                return ct2[i];
                            }
                            cia++;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

// Returns 1 in range and arc, 2 in the wider battle arc
static int ccCheckTargetRange(ccChar* cmnd)
{
    int ret;
    ccPlayer* pl;
    ccCharBaseParam* plbase;
    ccCharBaseParam* base;
    ret = 0;

    if (plw.pw && cmnd) {
        pl = plw.pw;
        plbase = pl->GetBaseParam();
        base = cmnd->GetBaseParam();

        if (checkCameraType() != 1) {
            float ds;
            sceVu0FVECTOR dircPl;
            float dirc;
            ds = 300.0f;
            if (game->inBattle) {
                if (cmnd->base->type & 0x8000) {
                    return 0;
                }
                if (!(cmnd->base->type & 0x78400EF)) {
                    ds = 60.0f;
                }
                else {
                    ds = 150.0f;
                }
            }

            if (cmnd->cmndDist <= 60.0f + plbase->width + base->width) {
                ret = 1;
            }
            else if (cmnd->cmndDist <= base->width + (ds + plbase->width)) {
                sceVu0CopyVector(dircPl, pl->dirc);
                dirc = 1.5707964f + (cmnd->cmndDirc - dircPl[2]);
                if (dirc > 3.1415927f) {
                    dirc -= 6.2831855f;
                }
                else if (dirc < -3.1415927f) {
                    dirc += 6.2831855f;
                }

                ds = 1.2f;

                if (dirc <= ds && dirc >= -ds) {
                    ret = 1;
                }
                else if (game->inBattle) {
                    ds = 2.0f;
                    if (dirc <= ds && dirc >= -ds) {
                        ret = 2;
                    }
                }
            }
        }
        else {
            float ds;
            sceVu0FVECTOR dircPl;
            float dirc;
            float rd;
            ds = 500.0f;
            if (game->inBattle) {
                if (cmnd->base->type & 0x8000) {
                    return 0;
                }
                if (!(cmnd->base->type & 0x78400EF)) {
                    ds = 60.0f;
                }
                else {
                    ds = 400.0f;
                }
            }
            else if (cmnd->base->type & 0x18001F00) {
                ds = 300.0f;
            }

            if ((rd = cmnd->GetCmndDist()) <= base->width + (ds + plbase->width)) {
                sceVu0CopyVector(dircPl, pl->dirc);
                dirc = 1.5707964f + (cmnd->cmndDirc - dircPl[2]);
                if (dirc > 3.1415927f) {
                    dirc -= 6.2831855f;
                }
                else if (dirc < -3.1415927f) {
                    dirc += 6.2831855f;
                }

                ds = 0.49f;

                if (dirc <= ds && dirc >= -ds) {
                    ret = 1;
                }
            }
        }
    }

    return ret;
}

void ccEntryCmnd(ccChar* cmnd)
{
    int ct;
    if (!ccCheckTarget(cmnd)) {
        ct = cmnd->GetType();
        if (ct & 7) {
            if (!cmndPcLast) {
                cmndPcRoot = cmnd;
            }
            else {
                cmndPcLast->cmndLink = cmnd;
            }
            cmndPcLast = cmnd;
        }
        else if (ct & 0xE0) {
            if (!cmndEneLast) {
                cmndEneRoot = cmnd;
            }
            else {
                cmndEneLast->cmndLink = cmnd;
            }
            cmndEneLast = cmnd;
        }
        else {
            if (!cmndObjLast) {
                cmndObjRoot = cmnd;
            }
            else {
                cmndObjLast->cmndLink = cmnd;
            }
            cmndObjLast = cmnd;
        }
        cmnd->cmndLink = 0;
    }
}

inline void SetCmndLink(ccChar* c, ccChar* link)
{
    c->cmndLink = link;
}

void ccDeleteCmnd(ccChar* cmnd)
{
    ccChar* cmndt;
    int ct;

    if (ccCheckTarget(cmnd)) {
        ct = cmnd->GetType();
        if (ct & 7) {
            if ((cmndt = cmndPcRoot) == cmnd) {
                if (!(cmndPcRoot = cmnd->cmndLink)) {
                    cmndPcRoot = 0;
                    cmndPcLast = 0;
                }
            }
            else {
                while (cmndt) {
                    if (cmndt->cmndLink == cmnd) {
                        SetCmndLink(cmndt, cmnd->cmndLink);
                        if (!cmndt->GetCmndLink()) {
                            cmndPcLast = cmndt;
                        }
                        break;
                    }
                    cmndt = cmndt->cmndLink;
                }
            }
        }
        else if (ct & 0xE0) {
            if ((cmndt = cmndEneRoot) == cmnd) {
                if (!(cmndEneRoot = cmnd->cmndLink)) {
                    cmndEneRoot = 0;
                    cmndEneLast = 0;
                }
            }
            else {
                while (cmndt) {
                    if (cmndt->cmndLink == cmnd) {
                        SetCmndLink(cmndt, cmnd->cmndLink);
                        if (!cmndt->GetCmndLink()) {
                            cmndEneLast = cmndt;
                        }
                        break;
                    }
                    cmndt = cmndt->cmndLink;
                }
            }
        }
        else {
            if ((cmndt = cmndObjRoot) == cmnd) {
                if (!(cmndObjRoot = cmnd->cmndLink)) {
                    cmndObjRoot = 0;
                    cmndObjLast = 0;
                }
            }
            else {
                while (cmndt) {
                    if (cmndt->cmndLink == cmnd) {
                        SetCmndLink(cmndt, cmnd->cmndLink);
                        if (!cmndt->GetCmndLink()) {
                            cmndObjLast = cmndt;
                        }
                        break;
                    }
                    cmndt = cmndt->cmndLink;
                }
            }
        }
        if (cmnd == cmndTarget) {
            ccChangeCmndTarget(0);
        }
    }
}

void ccChangeCmndTarget(ccChar* cmnd)
{
    if (cmnd != cmndTarget) {
        cmndTargetPrev = cmndTarget;
        if (ccCheckTarget(cmnd)) {
            cmndTarget = cmnd;
        }
        else {
            cmndTarget = 0;
        }
    }
}

// Whether cmnd is in a command list
unsigned char ccCheckTarget(ccChar* cmnd)
{
    ccChar* cmndt;

    if (!cmnd) {
        return 0;
    }

    cmndt = cmndPcRoot;
    while (cmndt) {
        if (cmndt == cmnd) {
            return 1;
        }
        cmndt = cmndt->cmndLink;
    }

    cmndt = cmndEneRoot;
    while (cmndt) {
        if (cmndt == cmnd) {
            return 1;
        }
        cmndt = cmndt->cmndLink;
    }

    cmndt = cmndObjRoot;
    while (cmndt) {
        if (cmndt == cmnd) {
            return 1;
        }
        cmndt = cmndt->cmndLink;
    }

    return 0;
}

ccChar* ccCheckTargetTypeId(int type, int id)
{
    ccChar* cmnd;

    if (type & 7) {
        cmnd = cmndPcRoot;
        while (cmnd) {
            ccCharBaseParam* base;
            if (type & (base = cmnd->GetBaseParam())->type) {
                if (base->id == id) {
                    return cmnd;
                }
            }
            cmnd = cmnd->cmndLink;
        }
    }

    if (type & 0xE0) {
        cmnd = cmndEneRoot;
        while (cmnd) {
            ccCharBaseParam* base;
            if (type & (base = cmnd->GetBaseParam())->type) {
                if (base->id == id) {
                    return cmnd;
                }
            }
            cmnd = cmnd->cmndLink;
        }
    }

    if (type & ~0xE7) {
        cmnd = cmndObjRoot;
        while (cmnd) {
            ccCharBaseParam* base;
            if (type & (base = cmnd->GetBaseParam())->type) {
                if (base->id == id) {
                    return cmnd;
                }
            }
            cmnd = cmnd->cmndLink;
        }
    }

    return 0;
}

// Nearest of type within lim; dcon is the required death state
ccChar* ccSearchNearPerson(ccChar* ch, int type, int dcon, float lim)
{
    NearPersonSearchScratch* s;
    ccChar* cmnd;
    ccChar* ret;
    ccPlayer* pl;
    ccCharBaseParam* b;
    ccCondition* con;
    s = static_cast<NearPersonSearchScratch*>(ccSpadAlloc(sizeof(NearPersonSearchScratch)));

    ret = 0;

    sceVu0CopyVector(s->pos0, ch->posP);

    s->distm = -1.0f;

    if (type & 1) {
        if ((pl = (ccPlayer*)ccPartyManager.GetMemberChar(0)) != 0) {
            b = pl->base;
            if (ccCheckTargetTypeId(b->type, b->id)) {
                if (dcon == 6 || (dcon == 0 && pl->condition.dead == 0) || (dcon == 2 && pl->condition.dead == 2)) {
                    sceVu0CopyVector(s->pos1, pl->posP);
                    sceVu0SubVector(s->pos1, s->pos1, s->pos0);
                    s->pos1[2] = 0.0f;
                    s->pos1[3] = 1.0f;
                    s->dist = sqrtf(sceVu0InnerProduct(s->pos1, s->pos1));
                    if (s->dist < lim && (s->distm >= s->dist || s->distm < 0.0f)) {
                        ret = pl;
                        s->distm = s->dist;
                    }
                }
            }
        }
    }

    if (type & 6) {
        if (cmndPcRoot) {
            cmnd = cmndPcRoot;

            while (cmnd) {
                if ((type & (b = cmnd->base)->type) && cmnd != ch) {
                    if (dcon == 6 || (dcon == 0 && cmnd->condition.dead == 0) || (dcon == 2 && cmnd->condition.dead == 2)) {
                        sceVu0CopyVector(s->pos1, cmnd->posP);
                        sceVu0SubVector(s->pos1, s->pos1, s->pos0);
                        s->pos1[2] = 0.0f;
                        s->pos1[3] = 1.0f;
                        s->dist = sqrtf(sceVu0InnerProduct(s->pos1, s->pos1));
                        if (s->dist < lim && (s->distm >= s->dist || s->distm < 0.0f)) {
                            ret = cmnd;
                            s->distm = s->dist;
                        }
                    }
                }
                cmnd = cmnd->cmndLink;
            }
        }
    }

    if (type & 0xE0) {
        cmnd = cmndEneRoot;
        while (cmnd) {
            if ((type & (b = cmnd->base)->type) && cmnd != ch) {
                if (dcon == 6 || (dcon == 0 && cmnd->condition.dead == 0) || (dcon == 2 && cmnd->condition.dead == 2)) {
                    sceVu0CopyVector(s->pos1, cmnd->posP);
                    sceVu0SubVector(s->pos1, s->pos1, s->pos0);
                    s->pos1[2] = 0.0f;
                    s->pos1[3] = 1.0f;
                    s->dist = sqrtf(sceVu0InnerProduct(s->pos1, s->pos1));
                    if (s->dist < lim && (s->distm >= s->dist || s->distm < 0.0f)) {
                        ret = cmnd;
                        s->distm = s->dist;
                    }
                }
            }
            cmnd = cmnd->cmndLink;
        }
    }

    if (type & ~0xE7) {
        cmnd = cmndObjRoot;
        while (cmnd) {
            if ((type & (b = cmnd->base)->type) && cmnd != ch) {
                if (dcon == 6 || (dcon == 0 && cmnd->condition.dead == 0) || (dcon == 2 && cmnd->condition.dead == 2)) {
                    sceVu0CopyVector(s->pos1, cmnd->posP);
                    sceVu0SubVector(s->pos1, s->pos1, s->pos0);
                    s->pos1[2] = 0.0f;
                    s->pos1[3] = 1.0f;
                    s->dist = sqrtf(sceVu0InnerProduct(s->pos1, s->pos1));
                    if (s->dist < lim && (s->distm >= s->dist || s->distm < 0.0f)) {
                        ret = cmnd;
                        s->distm = s->dist;
                    }
                }
            }
            cmnd = cmnd->cmndLink;
        }
    }

    if (!ret) {
        con = ch->GetCondition();
        if (con->charm || con->confusion) {
            ret = ch;
        }
    }

    ccSpadFree(s);

    return ret;
}

// lim < 0 accepts any distance
static int ccCheckInAreaCmnd(ccChar* ch, int type, int dcon, float lim)
{
    AreaCmndCheckScratch* s;
    ccChar* cmnd;
    ccCharBaseParam* b;
    s = static_cast<AreaCmndCheckScratch*>(ccSpadAlloc(sizeof(AreaCmndCheckScratch)));

    sceVu0CopyVector(s->pos0, ch->posP);

    if (type & 1) {
        if ((cmnd = ccPartyManager.GetMemberChar(0)) != 0) {
            b = cmnd->base;
            if (ccCheckTargetTypeId(b->type, b->id)) {
                if (dcon == 6 || (dcon == 0 && cmnd->condition.dead == 0) || (dcon == 2 && cmnd->condition.dead == 2)) {
                    sceVu0CopyVector(s->pos1, cmnd->posP);
                    s->pos1[0] -= s->pos0[0];
                    s->pos1[1] -= s->pos0[1];
                    s->pos1[2] = 0.0f;
                    s->pos1[3] = 1.0f;
                    s->dist = sqrtf(sceVu0InnerProduct(s->pos1, s->pos1));
                    if (lim < 0.0f || s->dist < lim) {
                        ccSpadFree(s);
                        return 1;
                    }
                }
            }
        }
    }

    if (type & 6) {
        if (cmndPcRoot) {
            cmnd = cmndPcRoot->cmndLink;
            while (cmnd) {
                if ((type & (b = cmnd->base)->type) && cmnd != ch) {
                    if (dcon == 6 || (dcon == 0 && cmnd->condition.dead == 0) || (dcon == 2 && cmnd->condition.dead == 2)) {
                        sceVu0CopyVector(s->pos1, cmnd->posP);
                        s->pos1[0] -= s->pos0[0];
                        s->pos1[1] -= s->pos0[1];
                        s->pos1[2] = 0.0f;
                        s->pos1[3] = 1.0f;
                        s->dist = sqrtf(sceVu0InnerProduct(s->pos1, s->pos1));
                        if (lim < 0.0f || s->dist < lim) {
                            ccSpadFree(s);
                            return 1;
                        }
                    }
                }
                cmnd = cmnd->cmndLink;
            }
        }
    }

    if (type & 0xE0) {
        cmnd = cmndEneRoot;
        while (cmnd) {
            if ((type & (b = cmnd->base)->type) && cmnd != ch) {
                if (dcon == 6 || (dcon == 0 && cmnd->condition.dead == 0) || (dcon == 2 && cmnd->condition.dead == 2)) {
                    sceVu0CopyVector(s->pos1, cmnd->posP);
                    s->pos1[0] -= s->pos0[0];
                    s->pos1[1] -= s->pos0[1];
                    s->pos1[2] = 0.0f;
                    s->pos1[3] = 1.0f;
                    s->dist = sqrtf(sceVu0InnerProduct(s->pos1, s->pos1));
                    if (lim < 0.0f || s->dist < lim) {
                        ccSpadFree(s);
                        return 1;
                    }
                }
            }
            cmnd = cmnd->cmndLink;
        }
    }

    if (type & ~0xE7) {
        cmnd = cmndObjRoot;
        while (cmnd) {
            if ((type & (b = cmnd->base)->type) && cmnd != ch) {
                if (dcon == 6 || (dcon == 0 && cmnd->condition.dead == 0) || (dcon == 2 && cmnd->condition.dead == 2)) {
                    sceVu0CopyVector(s->pos1, cmnd->posP);
                    s->pos1[0] -= s->pos0[0];
                    s->pos1[1] -= s->pos0[1];
                    s->pos1[2] = 0.0f;
                    s->pos1[3] = 1.0f;
                    s->dist = sqrtf(sceVu0InnerProduct(s->pos1, s->pos1));
                    if (lim < 0.0f || s->dist < lim) {
                        ccSpadFree(s);
                        return 1;
                    }
                }
            }
            cmnd = cmnd->cmndLink;
        }
    }

    ccSpadFree(s);
    return 0;
}

// Returns 1 on screen; with fl, 2 outside the inner margin
int ccCalcTagPosChar(ccChar* cmnd, sceVu0IVECTOR& hv, float* ofs, int fl)
{
    TagPosCharScratch* s;
    int ret;

    s = static_cast<TagPosCharScratch*>(ccSpadAlloc(sizeof(TagPosCharScratch)));
    ret = 0;

    sceVu0CopyVector(s->pos, cmnd->pos);
    if (ccCalcTagPos(s->pos, s->hv, ofs)) {
        hv[0] = s->hv[0];
        hv[1] = s->hv[1];
        if (!fl) {
            if (s->hv[0] > -128 && s->hv[0] < 640 && s->hv[1] > -32 && s->hv[1] < 480) {
                ret = 1;
            }
        }
        else if (s->hv[0] > -20 && s->hv[0] < 532 && s->hv[1] > -16 && s->hv[1] < 464) {
            ret = 1;
        }
        else {
            ret = 2;
        }
    }

    ccSpadFree(s);
    return ret;
}

// Tag screen position; returns 0 behind the camera
extern "C" float PC_Widescreen2DScale(void); // port/ps2/display_opts.cpp: 2D compression (1: none)
int ccCalcTagPos(sceVu0FVECTOR& pos, sceVu0IVECTOR& hv, float* ofs)
{
    int ret;
    ret = 0;

    sceVu0AddVector(pos, pos, ofs);
    pos[3] = 1.0f;
    sceVu0RotTransPers(hv, sysLayer.view->world_screen, pos, 0);

    if ((unsigned int)hv[2] < 0xFFFFFFF && hv[2] > 0) {
        hv[0] -= (2048.0f - SCREEN_W / 2.0f) * 16.0f;
        hv[0] /= 16;
        {
            // World-to-screen already has widescreen X compression; undo 2D layer compression so
            // 3D-projected reticles, HP bars, and speech bubbles stay aligned across any aspect!
            float wide = PC_Widescreen2DScale();
            if (wide != 1.0f && wide > 0.01f) {
                hv[0] = (int)(256.0f + ((float)hv[0] - 256.0f) / wide);
            }
        }
        hv[1] -= 0x8000;
        hv[1] += 0xE00;
        hv[1] /= 16;
        ret = 1;
    }
    return ret;
}

// Pending delayed heals; the list grows when every entry is in use.
static std::vector<ccRecoveryReq> recoveryReq;

void ccInitRecoveryReq()
{
    recoveryReq.clear();
}

void ccEntryRecoveryReq(ccChar* c, int r)
{
    auto rr = std::find_if(recoveryReq.begin(), recoveryReq.end(), [](const ccRecoveryReq& req) { return !req.cmnd; });
    if (rr == recoveryReq.end()) {
        recoveryReq.emplace_back();
        rr = recoveryReq.end() - 1;
    }
    rr->cmnd = c;
    rr->recovery = r;
    rr->cnt = 10;
}

void ccCtrlRecoveryReq()
{
    // Indexed: applying a heal can queue another request and grow the list
    for (int i = 0; i < std::ssize(recoveryReq); i++) {
        ccRecoveryReq& rr = recoveryReq[i];
        if (!rr.cmnd) {
            continue;
        }
        if (!ccCheckTarget(rr.cmnd) || rr.cmnd->condition.dead) {
            rr.cmnd = 0;
        }
        else if ((PC_IsFixedTick() ? --rr.cnt : rr.cnt) <= 0) { // (the count steps on ticks)
            ccChar* target = rr.cmnd;
            const int recovery = rr.recovery;
            rr.cmnd = 0;
            target->EntryAffect(target, 7, recovery, 0, 0);
        }
    }
}

// Floating damage numbers; the list grows when every entry is showing.
static std::vector<ccFlyFont> flyFontCtrl;

void ccReleaseGcmnHeap()
{
    std::vector<ccRecoveryReq>().swap(recoveryReq);
    std::vector<ccFlyFont>().swap(flyFontCtrl);
    ccEntctrlReleaseTables();
    ccSpcManager.registry.Release();
}

void ccInitFlyFont()
{
    flyFontCtrl.clear();
}

static char ffMissStr[5] = "MISS";

void ccEntryFlyFontNum(int col, int num, float* pos, float x, float y, int xofs)
{
    auto ff = std::find_if(flyFontCtrl.begin(), flyFontCtrl.end(), [](const ccFlyFont& f) { return !f.cnt; });
    if (ff == flyFontCtrl.end()) {
        flyFontCtrl.emplace_back();
        ff = flyFontCtrl.end() - 1;
    }
    ff->cnt = 40;
    ff->cntF = 40.0f;
    ff->color = col;
    if (num == -1) {
        imoq::CopyText(ff->str, ffMissStr);
    }
    else {
        ff->num = num;
        ff->str[0] = 0;
    }
    sceVu0CopyVector(ff->pos, pos);
    ff->pos[2] += 140.0f;
    ff->sx = x;
    ff->sy = y;

    ff->xofs = xofs;
}

inline void ScaleOf(ccSprite* sp, float x, float y)
{
    sp->sx *= x;
    sp->sy *= y;
    sp->cx *= x;
    sp->cy *= y;
}

// Floating damage numbers; t pauses their countdown
void ccCtrlFlyFont(int t)
{
    FlyFontScratch* s;
    int sn;
    s = static_cast<FlyFontScratch*>(ccSpadAlloc(sizeof(FlyFontScratch)));
    for (auto& entry : flyFontCtrl) {
        if (!entry.cnt) {
            continue;
        }
        if (!t) {
            if (PC_DynamicTimestepActive()) {
                entry.cntF -= PC_DtScale();
                if (entry.cntF <= 0.0f) {
                    entry.cntF = 0.0f;
                    entry.cnt = 0;
                }
                else {
                    entry.cnt = (int)(entry.cntF + 0.9999f);
                }
            }
            else {
                entry.cnt--;
                entry.cntF = (float)entry.cnt;
            }
        }

        if (!ccCalcTagPos(entry.pos, s->hv, FZeroVector)) {
            continue;
        }
        s->hv[0] += entry.xofs;
        s->hv[1] += (int)(-(40.0f - entry.cntF) * 1.5f);
        if (imoq_hud_hidden(PC_HUD_DAMAGE)) {
            continue; // (a UI mod hides damage numbers: still counted down, not drawn)
        }
        if (s->hv[0] > -64 && s->hv[0] < 576) {
            font->SetType(2);
            ScaleOf(font, entry.sx, entry.sy);
            font->SetColor(entry.color);
            font->SetPos(s->hv[0], s->hv[1]);
            font->SetAlpha(entry.cntF < 20.0f ? (int)(entry.cntF * 128.0f / 20.0f) : 0x80);

            font->ctrl |= 0x10;
            if (!entry.str[0]) {
                sn = 4;
                if (entry.num < 10) {
                    sn = 1;
                }
                else if (entry.num < 100) {
                    sn = 2;
                }
                else if (entry.num < 1000) {
                    sn = 3;
                }
                font->MakeSignedNum(sn, entry.num);
            }
            else {
                font->MakePacketStr((char*)entry.str, 0);
            }
        }
    }
    ccSpadFree(s);
}

// Fly-font digit glyphs, k wide; returns the length
static int Int2StrFF(char* str, int r, int k)
{
    int i = 0;
    int f = 0;
    int digTbl[9] = { 0, 1, 10, 100, 1000, 10000, 100000, 1000000, 10000000 };
    int kk;
    int rr;
    if (r < 0) {
        r = -r;
        str[i++] = 0x37;
    }
    while (k) {
        kk = digTbl[k];
        rr = r / kk;
        if (f || rr || k == 1) {
            str[i++] = rr + 0x21;
            f = 1;
        }
        r -= rr * kk;
        k--;
    }
    str[i] = 0;
    return i;
}

// Fly-font glyph indices; no terminator
// They are read as strings (AddStr, strcat): the PS2's layout happened to follow each with a zero,
// a host's doesn't, and MISS showed garbage glyphs after it. Sized one more: zero-terminated
static const char ffstrLEVELDOWN[11] = { '1', '.', '2', '.', '1', ' ', '3', '4', '5', '6' };
static const char ffstrMISS[5] = { '+', ',', '-', '-' };
static const char ffstrEXP[4] = { '.', '/', '0' };

ccDamUprStr* ccEntryFlyFontNewExp(int col, int exp, float*, ccChar* ch)
{
    char str[16];
    int i;
    i = Int2StrFF(str, exp, 5);
    strcat(&str[i], ffstrEXP);
    return ccDamUprStr::AddStr(str, col, 3, ch, 1.0f, 1.0f);
}

ccDamUprStr* ccEntryFlyFontNewLevelDown(int col, float*, ccChar* ch)
{
    return ccDamUprStr::AddStr(ffstrLEVELDOWN, col, 3, ch, 1.0f, 1.0f);
}

ccDamUprStr* ccEntryFlyFontNewMiss(float*, ccChar* ch)
{
    return ccDamUprStr::AddStr(ffstrMISS, 0, 3, ch, 1.0f, 1.0f);
}

void PC_UiDamage(int col, int num, ccChar* ch); // port/game/ui_state.cpp: UI mods' on("damage")
ccDamUprStr* ccEntryFlyFontNew(int col, int num, float*, ccChar* ch, float sx, float sy)
{
    char str[16];
    PC_UiDamage(col, num, ch);

    if (num == -1) {
        return ccDamUprStr::AddStr(ffstrMISS, 0, 3, ch, 1.0f, 1.0f);
    }
    Int2StrFF(str, num, 5);
    if (num >= 1000) {
        sx = 1.6f;
        sy = 1.6f;
    }
    else if (num >= 100) {
        sx = 1.3f;
        sy = 1.3f;
    }
    else {
        sx = 1.0f;
        sy = 1.0f;
    }
    return ccDamUprStr::AddStr(str, col, 3, ch, sx, sy);
}

#include "source/uprollstr.cpp"
