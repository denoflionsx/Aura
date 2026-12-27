#include "string.h"
#include "pc_language.h"
#include "source/personal.h"
#include "source/boss.h"
#include "source/calc.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/effect.h"
#include "source/enemy.h"
#include "source/entctrl.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/message.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/skillparam.h"
#include "source/sndlib.h"
#include "source/spcchar.h"
#include "source/uprollstr.h"
#include "source/world_man.h"
#include "system/font.h"
#include "system/sprite.h"
#include "system/system.h"
#include "system/thread.h"
#include "source/book.h"
#include "source/evmng.h"
#include "source/menumsg.h"
#include "imoq/text.h"
int PC_FieldNotice(const char* first, const char* second); // menu.cpp: online, a line in the chat instead of a box (1)
ccChar* PC_SortRoot(); // port/game/ui_state.cpp: the sorted target list, or null while out of date
void PC_NetFieldItem(int id, float* pos); // port/game/net_enemies.cpp: a field item used, for the rest of the party

// Each page holds up to three NUL-separated lines. Outbreak blanks the "p" pages and translates
// 02-04; some of those pages carry extra empty lines, which retail literal sizes require.
const char* epitaphStr00[2] = {
    "#RShunning the field broken by Wave,#W\0"
    "#RThe shadowed girl whispers, #W\0"
    "#R\"Surely, I will return.\"#W\0",
    "#RAlas, the truth unbeknownst,#W\0"
    "#RAwaiting her at journey's end;#W\0"
    "#REternal mourning for her land.#W\0",
};
const char* epitaphStr00p[2] = {
    "",
    "",
};
const char* epitaphStr01[1] = {
    "#RWhen the finger points to the\0"
    "#Ryonder moon,\0"
    "#RThe fool will not look at the fingertip.\0",
};
const char* epitaphStr01p[1] = {
    "",
};
const char* epitaphStr02[3] = {
    "#RThe whole cannot be changed.\0"
    "#RWe have already lost that chance.\0"
    "\0"
    "\0"
    "\0"
    "\0"
    "\0",
    "#RBecause the time left to us was short,\0"
    "#RWe were mistaken in our path.\0"
    "\0",
    "#RBut now do we realize,\0"
    "#RWe should change not the whole,\0"
    "#RBut the parts.\0",
};
const char* epitaphStr02p[3] = {
    "",
    "",
    "",
};
const char* epitaphStr03[2] = {
    "#RWave soars and shrouds the eyes.\0"
    "#RNo means to fight an omnipresent force,\0"
    "#RThe shadowless ones just grieve.\0"
    "\0"
    "\0"
    "\0"
    "\0"
    "\0"
    "\0"
    "\0"
    "\0",
    "#RWhy must it be a Wave?\0"
    "#RDivide, if it would just...\0"
    "#RThen retaliate, we may.\0"
    "\0"
    "\0"
    "\0"
    "\0"
    "\0"
    "\0"
    "\0",
};
const char* epitaphStr03p[2] = {
    "",
    "",
};
const char* epitaphStr04[3] = {
    "#ROver the Keel Mountains,\0"
    "#RMeets an ape with human speech.\0"
    "#RThe ape asks,\0",
    "#R\"What clings to you?\0"
    "#RBear it - you cannot.\0"
    "#RAccept it - you cannot.\0",
    "#RBut hidden - it is from you.\0"
    "#RRecite its name.\"\0"
    "\0"
    "\0"
    "\0"
    "\0"
    "\0",
};
const char* epitaphStr04p[3] = {
    "",
    "",
    "",
};
const char* epitaphStr10[3] = {
    "#RAnd so, I shall name her Aura.#W\0"
    "#RWithout you, she would not exist.#W\0"
    "#RThe shining girl, Aura.#W\0",
    "#RWe will entrust her with our will.#W\0"
    "\0"
    "\0",
    "#ROur future is in her hands.#W\0"
    "#RShe is our...#W\0"
    "\0",
};
const char* epitaphStr10p[3] = {
    "",
    "",
    "",
};
const char* epitaphStr11[4] = {
    "#RI must...\0"
    "#Rspeak with Morganna.\0"
    "\0",
    "#RTo go where she is...\0"
    "#Rthe living flesh poses a hindrance.\0"
    "\0",
    "#RBut I must...\0"
    "#RI must go. For our Aura.\0"
    "\0",
    "#REmma, please give me a little more\0"
    "#Rcourage.\0"
    "\0",
};
const char* epitaphStr11p[4] = {
    "",
    "",
    "",
    "",
};
const char* epitaphStrM0[3] = {
    "#RInstead of dwelling on the fact that\0"
    "#RI can't log out, just think that I\0"
    "#Rdon't have to.\0",
    "#RAfter all, now I don't have to\0"
    "#Rreturn to that ludicrous world.\0"
    "#R\0",
    "#RI like it this way... it's not so bad.\0"
    "\0"
    "\0",
};
const char* epitaphStrM1[3] = {
    "#RThe Key of the Twilight...\0"
    "#RYou want that, am I correct?\0"
    "\0",
    "#RI just want to find it before\0"
    "#Ranyone else.\0"
    "#RI have no interest in the item itself.\0",
    "#RSo, I'll give it to you.\0"
    "#RBut...\0"
    "\0",
};
const char* epitaphStrM2[3] = {
    "#R...We don't even have an idea of where\0"
    "#Rthis large flow is coming from or why.\0"
    "\0",
    "#RBut there are many who have noticed it...\0"
    "\0"
    "\0",
    "#RI'm afraid that the Descendants of Fianna -\0"
    "#RBalmung of the Azure Sky and\0"
    "#ROrca of the Azure Sea have...\0",
};
const char* epitaphStrM3[2] = {
    "#RThe key to overturning everything,\0"
    "#Ra god that tries to reset this world...\0"
    "\0",
    "#RI don't like it.\0"
    "#RI have no intention of being the right-hand\0"
    "#Rman for such a god!\0",
};

void ccPuccigusoStart(int num);
static void ccEpitaphMsg(const char** estr0, int mn);

int ccCheckItemUseful(int ca, int id)
{
    int ret;

    ret = 0;

    switch (ca) {
    case 10:
        ret = 1;
        break;
    case 11:
        ret = 1;
        break;
    case 12:
        ret = 2;
        break;
    case 13:
        switch (id) {
        case 0:
            ret = 1;
            break;
        default:
            ret = 2;
            break;
        }
        break;
    case 14:
        break;
    case 15:
        switch (id) {
        case 0x2A:
        case 0x2B:
        case 0x2C:
        case 0x2D:
        case 0x2E:
        case 0x2F:
        case 0x30:
        case 0x44:
        case 0x31:
        case 0x3C:
        case 0x3D:
        case 0x45:
        case 0x11F:
        case 0x120:
        case 0x121:
        case 0x122:
            ret = 2;
            break;

        case 0x111:
        case 0x112:
        case 0x113:
        case 0x114:
        case 0x115:
        case 0x116:
        case 0x117:
        case 0x118:
            ret = 2;
            break;
        }
        break;
    }
    return ret;
}

int ccCheckSkillUseful(int sid)
{
    int ret;
    ccSkillParam* sk;
    ccChar* cmnd;
    int i;
    sceVu0FVECTOR pos;
    ret = 0;
    if (sid > 0) {
        sk = ccGetSkillParam(sid);

        if (sk->targetType & 3) {
            for (i = 0; i < 3; i++) {
                if ((cmnd = ccPartyManager.GetMemberChar(i))) {
                    if (sid != 0xB4 || (cmnd->condition.dead != 0 && cmnd->condition.dead != 5)) {
                        ret = 1;
                        break;
                    }
                }
            }
        }
        else {
            cmnd = PC_SortRoot();
            while (cmnd) {
                if ((sk->targetType & cmnd->GetType()) && cmnd->GetCmndDist() <= sk->triggerRange + cmnd->base->width && cmnd->condition.dead == 0) {
                    sceVu0CopyVector(pos, cmnd->pos);
                    if (ccCheckCameraDeg(pos, 0x1400)) {
                        if (sid == 2 || sid == 3 || sid == 4 || sid == 5) {
                            if (saveData->eventStatus[40]) {
                                cmnd = cmnd->cmndSort;
                                continue;
                            }
                            if (cmnd->base->type & 0x60) {
                                ccEnemyParam* ep = (ccEnemyParam*)cmnd->personality;
                                if (ep->PPcount == 0) {
                                    cmnd = cmnd->cmndSort;
                                    continue;
                                }
                            }
                            else if (cmnd->base->type & 0x80) {
                                ccBossParam* ep = (ccBossParam*)cmnd->personality;
                                if (ep->PPcount == 0) {
                                    cmnd = cmnd->cmndSort;
                                    continue;
                                }
                            }
                        }
                        ret = 1;
                        break;
                    }
                }
                cmnd = cmnd->cmndSort;
            }
        }
    }
    return ret;
}

inline void OpenInfoMsg(const char* m0, const char* m1, const char* m2)
{
    ccMsg->OpenInfo(m0, m1, m2, 0, -1, -1);
}

inline void SetBgStatus(ccMenuCtrl* m, short st)
{
    m->bgStatus = st;
}

inline void SetWordsOffFlag(ccSound* snd, unsigned char flag)
{
    snd->wordsOffFlag = flag;
}

// Whether a field object (a box, a pot, a symbol) is still in the field.
static bool FieldObjectThere(const ccChar* object)
{
    const ccEntryObj* at = g_entCtrl->gimHead;
    for (int i = 0; i < g_entCtrl->gimNum && at; i++, at = at->next) {
        if (at == object) {
            return true;
        }
    }
    return false;
}

void ccUseItemRequest(ccChar* cp, ccChar* tp, int itemID, int pn)
{
    int category;
    int id;
    char str[129];
    char strNum[34];
    sceVu0FVECTOR pos;

    if (itemID >= 0) {
        if (cp == plw.pw) {
            plw.pw->pauseSW = 1;
        }

        category = itemID >> 16;
        id = itemID & 0xFFFF;
        sceVu0CopyVector(pos, tp->pos);
        switch (category) {
        case 10:
            if (ccCheckTarget(tp)) {
                switch (id) {
                case 21:
                case 22:
                    effHeal(tp, 1);
                    tp->EntryAffect(cp, 7, tp->GetMaxHP(), 0, 0);
                    tp->EntryAffect(cp, 8, tp->GetMaxSP(), 0, 0);
                    break;
                case 20:
                    tp->EntryAffect(cp, 8, tp->GetMaxSP(), 0, 0);
                    effHeal(tp, 1);
                    break;
                case 19:
                    tp->EntryAffect(cp, 8, 250, 0, 0);
                    effHeal(tp, 1);
                    break;
                case 18:
                    tp->EntryAffect(cp, 8, 100, 0, 0);
                    effHeal(tp, 1);
                    break;
                case 23:
                    ccItemSkillRequestParam(cp, tp, ccGetItemParam(itemID)->skillID, 800, 0);
                    break;
                default:
                    ccItemSkillRequest(cp, tp, ccGetItemParam(itemID)->skillID, 0);
                    break;
                }
            }
            break;
        case 11:
            ccItemSkillRequest(cp, tp, ccGetItemParam(itemID)->skillID, 1);
            break;
        case 12: {
            int i;
            ccBattleAbility* bta;
            ccAttribute* atr;
            ccSpcParam* spc;
            int sn;
            int un;

            if (cp == plw.pw && tp == plw.pw) {
                ccSeOn(0x5C);

                for (i = 0; i < 8; i += PC_IsFixedTick()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }
            }

            spc = (ccSpcParam*)tp->GetPersonality();
            bta = &spc->elm.battleAbility;
            atr = &spc->elm.attribute;
            sn = 0;
            un = 0;
            switch (id) {
            case 0:
                bta->pAtk += 10;
                if (bta->pAtk > imoq::kMaxStat) {
                    bta->pAtk = imoq::kMaxStat;
                }

                sn = 2;
                un = 1;
                break;
            case 1:
                bta->pDef += 10;
                if (bta->pDef > imoq::kMaxStat) {
                    bta->pDef = imoq::kMaxStat;
                }

                sn = 3;
                un = 1;
                break;
            case 2:
                bta->mAtk += 10;
                if (bta->mAtk > imoq::kMaxStat) {
                    bta->mAtk = imoq::kMaxStat;
                }

                sn = 6;
                un = 1;
                break;
            case 3:
                bta->mDef += 10;
                if (bta->mDef > imoq::kMaxStat) {
                    bta->mDef = imoq::kMaxStat;
                }

                sn = 7;
                un = 1;
                break;
            case 4:
                bta->pHit += 10;
                if (bta->pHit > imoq::kMaxStat) {
                    bta->pHit = imoq::kMaxStat;
                }

                sn = 4;
                un = 1;
                break;
            case 5:
                bta->pEva += 10;
                if (bta->pEva > imoq::kMaxStat) {
                    bta->pEva = imoq::kMaxStat;
                }

                sn = 5;
                un = 1;
                break;
            case 6:
                atr->soil += 10;
                if (atr->soil > imoq::kMaxStat) {
                    atr->soil = imoq::kMaxStat;
                }

                sn = 10;
                un = 1;
                break;
            case 7:
                atr->water += 10;
                if (atr->water > imoq::kMaxStat) {
                    atr->water = imoq::kMaxStat;
                }

                sn = 11;
                un = 1;
                break;
            case 8:
                atr->fire += 10;
                if (atr->fire > imoq::kMaxStat) {
                    atr->fire = imoq::kMaxStat;
                }

                sn = 12;
                un = 1;
                break;
            case 9:
                atr->wind += 10;
                if (atr->wind > imoq::kMaxStat) {
                    atr->wind = imoq::kMaxStat;
                }

                sn = 13;
                un = 1;
                break;
            case 10:
                atr->thunder += 10;
                if (atr->thunder > imoq::kMaxStat) {
                    atr->thunder = imoq::kMaxStat;
                }

                sn = 14;
                un = 1;
                break;
            case 11:
                atr->dark += 10;
                if (atr->dark > imoq::kMaxStat) {
                    atr->dark = imoq::kMaxStat;
                }

                sn = 15;
                un = 1;
                break;
            case 12:
                bta->pAtk += 20;
                if (bta->pAtk > imoq::kMaxStat) {
                    bta->pAtk = imoq::kMaxStat;
                }

                sn = 2;
                un = 2;
                break;
            case 13:
                bta->pDef += 20;
                if (bta->pDef > imoq::kMaxStat) {
                    bta->pDef = imoq::kMaxStat;
                }

                sn = 3;
                un = 2;
                break;
            case 14:
                bta->mAtk += 20;
                if (bta->mAtk > imoq::kMaxStat) {
                    bta->mAtk = imoq::kMaxStat;
                }

                sn = 6;
                un = 2;
                break;
            case 15:
                bta->mDef += 20;
                if (bta->mDef > imoq::kMaxStat) {
                    bta->mDef = imoq::kMaxStat;
                }

                sn = 7;
                un = 2;
                break;
            case 16:
                bta->pHit += 20;
                if (bta->pHit > imoq::kMaxStat) {
                    bta->pHit = imoq::kMaxStat;
                }

                sn = 4;
                un = 2;
                break;
            case 17:
                bta->pEva += 20;
                if (bta->pEva > imoq::kMaxStat) {
                    bta->pEva = imoq::kMaxStat;
                }

                sn = 5;
                un = 2;
                break;
            case 18:
                atr->soil += 20;
                if (atr->soil > imoq::kMaxStat) {
                    atr->soil = imoq::kMaxStat;
                }

                sn = 10;
                un = 2;
                break;
            case 19:
                atr->water += 20;
                if (atr->water > imoq::kMaxStat) {
                    atr->water = imoq::kMaxStat;
                }

                sn = 11;
                un = 2;
                break;
            case 20:
                atr->fire += 20;
                if (atr->fire > imoq::kMaxStat) {
                    atr->fire = imoq::kMaxStat;
                }

                sn = 12;
                un = 2;
                break;
            case 21:
                atr->wind += 20;
                if (atr->wind > imoq::kMaxStat) {
                    atr->wind = imoq::kMaxStat;
                }

                sn = 13;
                un = 2;
                break;
            case 22:
                atr->thunder += 20;
                if (atr->thunder > imoq::kMaxStat) {
                    atr->thunder = imoq::kMaxStat;
                }

                sn = 14;
                un = 2;
                break;
            case 23:
                atr->dark += 20;
                if (atr->dark > imoq::kMaxStat) {
                    atr->dark = imoq::kMaxStat;
                }

                sn = 15;
                un = 2;
                break;
            case 24:
                bta->mAtk -= 10;
                if (bta->mAtk < 0) {
                    bta->mAtk = 0;
                }

                sn = 6;
                un = -1;
                break;
            case 25:
                atr->water += 30;
                if (atr->water > imoq::kMaxStat) {
                    atr->water = imoq::kMaxStat;
                }

                sn = 11;
                un = 3;
                break;
            case 26:
                bta->mHit += 10;
                if (bta->mHit > imoq::kMaxStat) {
                    bta->mHit = imoq::kMaxStat;
                }

                sn = 8;
                un = 1;
                break;
            case 27:
                bta->mEva += 10;
                if (bta->mEva > imoq::kMaxStat) {
                    bta->mEva = imoq::kMaxStat;
                }

                sn = 9;
                un = 1;
                break;
            case 28:
                bta->mHit += 20;
                if (bta->mHit > imoq::kMaxStat) {
                    bta->mHit = imoq::kMaxStat;
                }

                sn = 8;
                un = 2;
                break;
            case 29:
                bta->mEva += 20;
                if (bta->mEva > imoq::kMaxStat) {
                    bta->mEva = imoq::kMaxStat;
                }

                sn = 9;
                un = 2;
                break;
            case 30:
                spc->maxHP += 30;
                if (spc->maxHP > imoq::kMaxHP) {
                    spc->maxHP = imoq::kMaxHP;
                }

                sn = tp->HP;
                sn += 30;
                if (sn > imoq::kMaxHP) {
                    sn = imoq::kMaxHP;
                }

                tp->HP = sn;
                sn = 16;
                un = 30;
                break;
            case 31:
                spc->maxSP += 15;
                if (spc->maxSP > imoq::kMaxSP) {
                    spc->maxSP = imoq::kMaxSP;
                }

                sn = tp->SP;
                sn += 15;
                if (sn > imoq::kMaxSP) {
                    sn = imoq::kMaxSP;
                }

                tp->SP = sn;
                sn = 17;
                un = 15;
                break;
            case 32:
                spc->maxHP += 10;
                if (spc->maxHP > imoq::kMaxHP) {
                    spc->maxHP = imoq::kMaxHP;
                }

                sn = tp->HP;
                sn += 10;
                if (sn > imoq::kMaxHP) {
                    sn = imoq::kMaxHP;
                }

                tp->HP = sn;
                sn = 16;
                un = 10;
                break;
            case 33:
                spc->maxSP += 5;
                if (spc->maxSP > imoq::kMaxSP) {
                    spc->maxSP = imoq::kMaxSP;
                }

                sn = tp->SP;
                sn += 5;
                if (sn > imoq::kMaxSP) {
                    sn = imoq::kMaxSP;
                }

                tp->SP = sn;
                sn = 17;
                un = 5;
                break;
            }

            if (cp == plw.pw && tp == plw.pw) {
                imoq::CopyText(str, ccKanjiStrSeparate(statusUpStr, sn));
                const bool raised = un < 0;
                if (un < 0) {
                    un = -un;
                    dec2sjis(un, strNum, 16, 0);
                    imoq::AppendText(str, ccKanjiStrSeparate(statusUpStr, 1));
                    imoq::AppendText(str, strNum);
                    imoq::AppendText(str, ".");
                }
                else {
                    dec2sjis(un, strNum, 16, 0);
                    imoq::AppendText(str, ccKanjiStrSeparate(statusUpStr, 0));
                    imoq::AppendText(str, strNum);
                    imoq::AppendText(str, ".");
                }

                if (const char* sentence = PC_Text(raised ? "ccUseItemRequest/0" : "ccUseItemRequest/2")) {
                    PC_Fill(str, sentence, ccKanjiStrSeparate(statusUpStr, sn), strNum);
                }
                if (PC_FieldNotice(str, 0)) {
                    break;
                }
                ccMsg->OpenInfo(str, 0, 0, 0, -1, -1);
                SetPanelStatus(ccMenu, 3);
                SetBgStatus(ccMenu, 1);
                while (!ccMsg->Check()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                ccMsg->Close();
            }
            break;
        }
        case 13:
            switch (id) {
            case 0: {
                int boxent;
                int i;

                ccChangeCmndTarget(0);
                ccSeOn(0xE4);
                effRemoveTrap(pos, -1, -1);
                ccMenu->CloseMenuDisp();
                boxent = ((ccEntryObj*)tp)->entParam.entRoot;
                ((ccEntryObj*)tp)->entParam.entRoot = -1;
                for (i = 0; i < 20; i += PC_IsFixedTick()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                if (!PC_FieldNotice(trapDischargeStr, 0)) {
                    OpenInfoMsg(trapDischargeStr, 0, 0);
                    SetPanelStatus(ccMenu, 3);
                    SetBgStatus(ccMenu, 1);
                    ccSleepAllThread();
                    ccMenu->StillOn();
                    while (!ccMsg->Check()) {
                        ccMenu->Disp();
                        ccBreathThread(1);
                    }

                    ccMsg->Close();
                }
                if (!FieldObjectThere(tp)) { // (another player opened or disarmed it meanwhile)
                    break;
                }
                ((ccEntryObj*)tp)->entParam.entRoot = boxent;
                PC_NetFieldItem(0, tp->pos); // every copy of the box is disarmed
                tp->EntryAffect(cp, 12, 0, 0, 0);
                break;
            }
            case 1: {
                int i;
                ccSpcChar* ch;

                ccSeOn(0x60);
                dneFlag = 1;
                ccDisableThEvent();
                if (cp == plw.pw && plw.pw->CheckControlMode() == 0) {
                    plw.pw->ManualModeAI(1);
                    ccAISysMsgSend(6, -1, plw.pw->CheckSysMsgID(), 0xFFFF, 0, 1);
                    ccAISysMsgSend(7, -1, plw.pw->CheckSysMsgID(), 0xFFFF, 0, 50);
                }

                for (i = 0; i < 3; i++) {
                    ch = (ccSpcChar*)ccPartyManager.GetMemberChar(i);
                    if (ch) {
                        ch->noDeathFlag = 1;
                    }
                }

                worldman->warpFlag = 0;
                ccMenu->ChangeMenu(kMenuTransField);
                break;
            }
            case 2: {
                int cnt;

                ccSeOn(0x61);
                for (cnt = 0; cnt < 7; cnt += PC_IsFixedTick()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                const bool toChat = PC_FieldNotice(showMapInfo, 0);
                if (!toChat) {
                    OpenInfoMsg(showMapInfo, 0, 0);
                }
                for (cnt = 0; cnt < 7; cnt += PC_IsFixedTick()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                cnt = 0;
                // A room per tick, then the rest of 20 ticks.
                while (!(PC_IsFixedTick() && worldman->ShowMap())) {
                    cnt += PC_IsFixedTick();
                    ccMenu->Disp();
                    ccBreathThread(1);
                }
                while (cnt < 20) {
                    cnt += PC_IsFixedTick();
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                if (!toChat) {
                    ccMsg->Close();
                }
                PC_NetFieldItem(2, pos); // everyone there sees the map
                break;
            }
            }
            break;
        case 14:
            break;
        case 15:
            switch (id) {
            case 0x31: {
                int ndf;
                int i;

                SetWordsOffFlag(ccSnd, 1);
                ndf = plw.pw->noDeathFlag;
                plw.pw->noDeathFlag = 1;
                ccMenu->CloseMenuDisp();
                SetPanelStatus(ccMenu, 3);
                ccWakeAllThread();
                ccMenu->Disp();
                ccBreathThread(1);
                ccMenu->StillOff();
                for (i = 0; i < 8; i += PC_IsFixedTick()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                ccMsg->CloseInstant();
                while (checkPartyAnnihilation() || compulsionGameOver) {
                    ccDamUprStr::CtrlAll();
                    ccChat->Disp(0);
                    ccMenu->menuIcon->Trans();
                    menuWin->Trans();
                    ccBreathThread(1);
                }

                ccSeOn(0x51);
                ccClearConditionAllEnemy();
                if (pn < 0 || pn > 8) {
                    pn = 0;
                }

                ccPuccigusoStart(pn);
                plw.pauseSW = 0;
                while (pgRideFlag) {
                    ccDamUprStr::CtrlAll();
                    ccChat->Disp(0);
                    ccMenu->menuIcon->Trans();
                    menuWin->Trans();
                    ccBreathThread(1);
                }

                plw.pw->noDeathFlag = ndf != 0;
                break;
            }
            case 0x2A:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStr00p, 2);
                }
                else {
                    ccEpitaphMsg(epitaphStr00, 2);
                }

                ccMsg->Close();
                break;
            case 0x2B:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStr01p, 1);
                }
                else {
                    ccEpitaphMsg(epitaphStr01, 1);
                }

                ccMsg->Close();
                break;
            case 0x2C:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStr02p, 3);
                }
                else {
                    ccEpitaphMsg(epitaphStr02, 3);
                }

                ccMsg->Close();
                break;
            case 0x2D:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStr03p, 2);
                }
                else {
                    ccEpitaphMsg(epitaphStr03, 2);
                }

                ccMsg->Close();
                break;
            case 0x2E:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStr04p, 3);
                }
                else {
                    ccEpitaphMsg(epitaphStr04, 3);
                }

                ccMsg->Close();
                break;
            case 0x2F: {
                int i;

                ccMsg->OpenInfo(ccKanjiStrSeparate(epitaphStr0X[0], 0), 0, 0, 0, -1, -1);
                for (i = 0; i < 8; i += PC_IsFixedTick()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                while (!ccMsg->Check()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                ccMsg->Close();
                break;
            }
            case 0x30:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStr10p, 3);
                }
                else {
                    ccEpitaphMsg(epitaphStr10, 3);
                }

                ccMsg->Close();
                break;
            case 0x44:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStr11p, 4);
                }
                else {
                    ccEpitaphMsg(epitaphStr11, 4);
                }

                ccMsg->Close();
                break;
            case 0x3C:
            case 0x3D:
            case 0x45: {
                OpenInfoMsg(ccKanjiStrSeparate(installWarnStr, 0), ccKanjiStrSeparate(installWarnStr, 1), ccKanjiStrSeparate(installWarnStr, 2));

                for (int i = 0; i < 8; i += PC_IsFixedTick()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                ccSeOnNote(0xC4, 0x34);
                for (int i = 0; i < 8; i += PC_IsFixedTick()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                while (!ccMsg->Check()) {
                    ccMenu->Disp();
                    ccBreathThread(1);
                }

                ccMsg->Close();
                break;
            }
            case 0x111:
            case 0x112:
            case 0x113:
            case 0x114:
            case 0x115:
            case 0x116:
            case 0x117:
            case 0x118: {
                ccTscb* booktsm;

                booktsm = ccStartThread(ccThBook, 0x23, 0x1000);
                booktsm->param[0] = id - 0x111;
                booktsm->param[1] = 1;
                ccChat->CloseChat();
                SetBgStatus(ccMenu, 3);
                ccMenu->Disp();
                ccBreathThread(1);
                while (booktsm->param[1]) {
                    if (booktsm->param[1] == 1) {
                        ccMenu->Disp();
                    }

                    ccBreathThread(1);
                }

                ccDeleteThread(booktsm);
                break;
            }
            case 0x11F:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStrM0, 3);
                }
                else {
                    ccEpitaphMsg(epitaphStrM0, 3);
                }

                ccMsg->Close();
                break;
            case 0x120:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStrM1, 3);
                }
                else {
                    ccEpitaphMsg(epitaphStrM1, 3);
                }

                ccMsg->Close();
                break;
            case 0x121:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStrM2, 3);
                }
                else {
                    ccEpitaphMsg(epitaphStrM2, 3);
                }

                ccMsg->Close();
                break;
            case 0x122:
                if (saveData->parodyFlag) {
                    ccEpitaphMsg(epitaphStrM3, 2);
                }
                else {
                    ccEpitaphMsg(epitaphStrM3, 2);
                }

                ccMsg->Close();
                break;
            }
            break;
        default:
            ccItemSkillRequest(cp, tp, ccGetItemParam(itemID)->skillID, 0);
            break;
        }

        if (cp == plw.pw) {
            plw.pw->pauseSW = 0;
        }
    }
}

// Null when the line is empty
inline const char* ccStrSeparateOrNull(const char* str, int n)
{
    const char* s;

    s = ccKanjiStrSeparate(str, n);
    if (!*s) {
        s = 0;
    }

    return s;
}

inline void ccMessage::ChangeEpitaph(const char* m0, const char* m1, const char* m2)
{
    ChangeInfo(m0, m1, m2, 0, -1, -1);
    windowStatus = 0;
    windowAlpha = 0;
}

inline void ccEpitaphPage(const char** str)
{
    const char* m0;
    const char* m1;
    const char* m2;

    m0 = ccStrSeparateOrNull(*str, 0);
    m1 = ccStrSeparateOrNull(*str, 1);
    m2 = ccStrSeparateOrNull(*str, 2);
    ccMsg->ChangeEpitaph(m0, m1, m2);
}

static void ccEpitaphMsg(const char** estr0, int mn)
{
    int i;

    for (int i = 0; i < 8; i += PC_IsFixedTick()) {
        ccMenu->Disp();
        ccBreathThread(1);
    }

    int j;

    for (int i = 0; i < mn; i++) {
        ccEpitaphPage(estr0 + i);
        for (j = 0; j < 5; j += PC_IsFixedTick()) {
            ccMenu->Disp();
            ccBreathThread(1);
        }

        do {
            ccMenu->Disp();
            ccBreathThread(1);
        } while (!(ccSys->pad[0].push & saveData->assignPADok));
    }

    ccMsg->Close();
    for (i = 0; i < 8; i += PC_IsFixedTick()) {
        ccMenu->Disp();
        ccBreathThread(1);
    }
}

#include "pc_text.h"
#include "source/useitem_registry.inc"
