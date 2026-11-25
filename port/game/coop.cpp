// Local co-op (--coop): pad port 2 drives a party member in place of its AI (the first one
// unless player 2 picks the other in their menu).
//
// ccAI::Brains (IMOQ_Decomp personal.cpp) asks PC_CoopControl each frame before running the
// AI's field or dungeon behaviour. While player 2 is active (any input in the last few
// seconds), this steers the party member the way ccPlayer::Move steers Kite (stick relative
// to the camera) and attacks with the game's own skill requests; otherwise, and whenever the
// member strays too far from Kite, the AI runs as usual. Events take precedence: they put
// the AI in manual mode, which Brains handles before asking here.
//
//   stick    move (push fully to run)
//   Cross    lock on to the nearest enemy, run to it and attack
//   Square   use a skill on the target (the AI's choice for this enemy)
//   Circle   stop attacking
//   Triangle hand control back to the AI now
//   Start    player 2's menu: with two party members, the game's member list (menu 3's last
//            page) picks which one player 2 controls; then that member's menu (menu 71:
//            Designate Skill, Change Equipment, ...) plus Use Item (Kite's items)
//
// While player 2's menu is open, libpad swaps the controllers (imoq_pad_swap): the menu
// reads port 1. Orders from it (a skill or a target) are carried out here, not by the AI.
#include "portability.h"
#include "math.h"
#include "stdlib.h"
#include "system/libccs.h"
#include "source/mother.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/party.h"
#include "source/player.h"
#include "source/fellow.h"
#include "source/personal.h"
#include "source/skill.h"
#include "source/menu.h"

int ccSkillCostCheck(ccChar* ch, int sid);
extern "C" void ps2_log(const char* fmt, ...);
extern "C" void imoq_pad_swap(int on); // port/ps2/libpad.cpp

namespace {

// Game pad bits (ccPad::push/direct): the DualShock's second byte in the low half.
const unsigned kPadSquare = 0x80;
const unsigned kPadCross = 0x40;
const unsigned kPadCircle = 0x20;
const unsigned kPadTriangle = 0x10;
const unsigned kPadStart = 0x800;

const int kIdleFrames = 150;      // player 2 inactive for ~5 s: the AI takes over
const float kLeashFar = 1500.0f;  // further than this from Kite: the AI brings them back
const float kLeashNear = 300.0f;  // ... until this close
const int kStickDeadzone = 64;    // as ccPlayer::PadLeverPower
const int kStickRun = 230;        // as ccPlayer::Move

enum Mode {
    FREE,   // the stick moves
    ATTACK, // normal attacks on target
    SKILL,  // a skill on target, then normal attacks
};

struct Coop {
    ccAI* ai; // the AI player 2 replaced last frame (0: the AI ran)
    int active;
    bool leash;
    Mode mode;
    ccChar* target;
    int skill;
    bool menu; // player 2's menu is open (the controllers are swapped)
    int slot;  // the party slot player 2 picked (0: the first party member)
};
Coop g; // zero: FREE, inactive

bool enabled()
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_COOP");
        on = e && *e && *e != '0';
    }
    return on != 0;
}

// Who controls the party member, for the host's on-screen label (imoq_coop_status): written
// on the game thread each frame the hook runs, read by the host's render thread.
volatile int g_status;              // a report() code: 0 hidden (town), 1-4 as below
volatile const char* g_status_name; // the party member's name
volatile unsigned g_status_seq;     // advances each frame the hook runs

// Logs why player 2 does or does not control the party member, when that changes.
void report(int why, const char* text, ccSpcChar* bp)
{
    static int last = -1;
    g_status_name = bp->base->name;
    g_status = why;
    g_status_seq = g_status_seq + 1;
    if (why != last) {
        last = why;
        ps2_log("[coop] %s", text);
    }
}

void stop(ccSpcChar* bp)
{
    bp->moveFlag = 0;
    bp->runFlag = 0;
    bp->speedRate = 1.0f;
}

bool alive(ccChar* t)
{
    return t && ccCheckTarget(t) && t->condition.dead == 0;
}

// A target the current order can still act on (skill 180 revives the dead).
bool valid(ccChar* t)
{
    if (g.mode == SKILL && g.skill == 180) {
        return t && ccCheckTarget(t) && t->condition.dead != 0;
    }
    return alive(t);
}

// The party member in slot n (1 or 2), or 0.
ccSpcChar* fellow(int n)
{
    ccSpcChar* bp = (ccSpcChar*)getPartyMenberChar(n);
    if (!bp || !(bp->base->type & 4) || bp->partyFlag != 1) {
        return 0;
    }
    return bp;
}

// Player 2's party member: the one they picked, else the first, or 0.
ccSpcChar* member()
{
    ccSpcChar* bp = g.slot ? fellow(g.slot) : 0;
    for (int n = 1; !bp && n < 3; n++) {
        bp = fellow(n);
    }
    return bp;
}

// Ends player 2's menu once the game has closed it.
void menu_poll()
{
    if (g.menu && ccMenu && ccMenu->CheckMenuType() == -1 && ccMenu->openReqNum < 0) {
        g.menu = false;
        imoq_pad_swap(0);
    }
}

// Runs at the target; true once it is within reach (distance from DistanceToTarget).
bool approach(ccAI* ai, ccSpcChar* bp, ccChar* t, float reach)
{
    if (ai->DistanceToTarget(t) <= reach) {
        stop(bp);
        return true;
    }
    bp->speedRate = 1.0f;
    ai->MoveP2P(bp->pos, t->pos, 1);
    return false;
}

void hand_back(ccAI* ai)
{
    ccSpcChar* bp = (ccSpcChar*)ai->bodyPtr;
    bp->speedRate = 1.0f;
    g.ai = 0;
    g.mode = FREE;
    g.target = 0;
}

} // namespace

// For the host's label: the status code (see report()), the party member's name, and a
// counter that stops advancing when the hook stops running (events, menus, loading).
int game_coop_status(const char** name, unsigned* seq) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_coop_status)
{
    *name = (const char*)g_status_name;
    *seq = g_status_seq;
    return enabled() ? g_status : 0;
}

// gamectrl.cpp, each frame Kite could open a menu: the menu to open when player 2 asks for
// theirs (Start), else 0. With two party members that is the member list (menu 3), else the
// member's own menu (71; chatMember from PC_CoopMemberIndex).
int PC_CoopMenuRequest()
{
    if (!enabled()) {
        return 0;
    }
    menu_poll();
    ccPad* pad = &ccSys->pad[1];
    if (g.menu || game->area == 0 || !member() || pad->connect != 0x40 || !(pad->push & kPadStart)) {
        return 0;
    }
    if (ccMenu->CheckMenuType() != -1 || ccMenu->openReqNum >= 0) {
        return 0;
    }
    g.menu = true;
    g.active = kIdleFrames;
    imoq_pad_swap(1);
    return fellow(1) && fellow(2) ? 3 : 71;
}

// menu.cpp's chatMember for player 2's party member: its place among the members present.
int PC_CoopMemberIndex()
{
    ccSpcChar* bp = member();
    int y = 0;
    for (int n = 1; n < 3; n++) {
        ccChar* cp = getPartyMenberChar(n);
        if (cp == bp) {
            return y;
        }
        if (cp) {
            y++;
        }
    }
    return 0;
}

// menu.cpp (ChatMenu): player 2 picked the party member they control.
void PC_CoopSetMember(ccChar* cp)
{
    for (int n = 1; n < 3; n++) {
        if (getPartyMenberChar(n) == cp && fellow(n)) {
            if (g.ai && (ccChar*)g.ai->bodyPtr != cp) {
                ccSpcChar* old = (ccSpcChar*)g.ai->bodyPtr;
                if (old->skillID == 1) {
                    g.ai->StopNormalAttack();
                }
                stop(old);
                hand_back(g.ai); // the old member's AI resumes next frame
            }
            if (g.slot != n) {
                ps2_log("[coop] player 2 picked %s", fellow(n)->base->name);
            }
            g.slot = n;
            g.active = kIdleFrames;
            return;
        }
    }
}

// menu.cpp: whether the open menu is player 2's.
int PC_CoopMenuActive()
{
    return g.menu;
}

// menu.cpp (TargetMenu): who uses an item chosen in the item menu.
ccChar* PC_CoopItemUser(ccChar* kite)
{
    ccSpcChar* bp = g.menu ? member() : 0;
    return bp ? bp : kite;
}

// menu.cpp (ChatMenu3): player 2 chose a target, for a skill (skill >= 0) or to attack.
void PC_CoopOrder(ccChar* target, int skill)
{
    if (!target) {
        return;
    }
    g.target = target;
    g.skill = skill;
    g.mode = skill >= 0 ? SKILL : ATTACK;
    g.active = kIdleFrames;
}

// True when player 2 controlled this AI's body this frame (Brains then skips the AI).
int PC_CoopControl(ccAI* ai)
{
    if (!enabled()) {
        return 0;
    }
    menu_poll();
    ccSpcChar* bp = (ccSpcChar*)ai->bodyPtr;
    if (!(bp->base->type & 4) || bp->partyFlag != 1 || bp != member()) {
        return 0;
    }
    if (game->area == 0) {
        report(0, "in town: the AI controls the party", bp);
        return 0;
    }
    ccFellow* fp = (ccFellow*)bp;
    ccPad* pad = &ccSys->pad[1];
    bool connected = pad->connect == 0x40;
    // While player 2's menu is open the ports are swapped: port 2 is player 1's controller.
    bool input = connected && !g.menu;
    int pow = input ? pad->powL : 0;
    // push lasts one rendered frame and Brains runs on ticks: add the presses since the last tick.
    unsigned push = input ? (pad->push | PC_PadFixedPush(1)) : 0;

    if (push || pow >= kStickDeadzone) {
        g.active = kIdleFrames;
    }
    else if (g.active > 0 && !g.menu) {
        g.active--;
    }
    if (push & kPadTriangle) {
        g.active = 0;
    }
    if (ai->distPl > kLeashFar) {
        g.leash = true;
    }
    else if (ai->distPl < kLeashNear) {
        g.leash = false;
    }
    if (!connected) {
        report(1, "pad port 2 is not connected (the game sees no second controller)", bp);
    }
    else if (g.leash) {
        report(2, "party member far from Kite: the AI brings them back", bp);
    }
    else if (!g.active) {
        report(3, "player 2 idle: the AI controls the party member", bp);
    }
    else {
        report(4, "player 2 controls the party member", bp);
    }
    if (!g.active || g.leash) {
        if (g.ai == ai) {
            hand_back(ai);
        }
        return 0;
    }
    if (g.ai != ai) {
        // Taking over: drop what the AI was doing.
        if (bp->skillID == 1) {
            ai->StopNormalAttack();
        }
        ai->targetFlag = 0;
        ai->targetPtr = 0;
        ai->followSW = 0;
        stop(bp);
        g.ai = ai; // keeps an order just given in the menu
    }

    bool dead = bp->condition.dead != 0;
    if (!dead && (push & (kPadCross | kPadSquare))) {
        ccChar* t = alive(g.target) ? g.target : ai->SearchTargetNear(0xE0, 0);
        if (t) {
            g.target = t;
            g.mode = ATTACK;
            if (push & kPadSquare) {
                int r = ai->SelectAttackSkill(t);
                if (r >= 0 && r != 2 && SelectAttackSkillResult > 1) {
                    g.skill = SelectAttackSkillResult;
                    g.mode = SKILL;
                }
            }
        }
    }
    if ((push & kPadCircle) || pow >= kStickDeadzone || dead || (g.mode != FREE && !valid(g.target))) {
        if (g.mode != FREE && bp->skillID == 1) {
            ai->StopNormalAttack();
        }
        g.mode = FREE;
        g.target = 0;
    }

    switch (g.mode) {
    case FREE:
        if (pow >= kStickDeadzone) {
            // ccPlayer::Move: the stick's angle relative to the camera's heading.
            float rot[4];
            cameraGetRot(rot, camID);
            short deg = RAD2DEG(rot[2]) - RAD2DEG(3.1415927f + pad->dircL);
            if (bp->CheckAction(2)) {
                bp->dirc[2] = DEG2RAD(deg);
            }
            if (bp->moveFlag || bp->CheckAction(1)) {
                bp->moveFlag = 1;
                bp->runFlag = pow > kStickRun;
                bp->speedRate = bp->runFlag ? 1.0f : (pow / 140.0f > 1.3f ? 1.3f : pow / 140.0f);
            }
        }
        else if (bp->moveFlag) {
            stop(bp);
        }
        break;
    case ATTACK:
        ai->targetPtr = g.target;
        if (bp->skillID == 1) {
            break; // attacking: ccFellow::Action keeps it going while in reach
        }
        if (approach(ai, bp, g.target, ai->param->armsRange) && bp->CheckAction(3)) {
            bp->targetChar = g.target;
            ccSkillRequest(bp, g.target, 1);
        }
        break;
    case SKILL: {
        ai->targetPtr = g.target;
        int r = fp->UseSkill(g.skill, g.target);
        // Afterwards keep attacking an enemy; on a party member, stop.
        Mode after = (g.target->base->type & 0xE0) ? ATTACK : FREE;
        if (r == 1) {
            stop(bp);
            g.mode = after;
        }
        else if (r < 0) {
            if (!ccSkillCostCheck(bp, g.skill)) {
                g.mode = after; // not enough SP
            }
            else {
                approach(ai, bp, g.target, 0.0f);
            }
        }
        break;
    }
    }
    return 1;
}
