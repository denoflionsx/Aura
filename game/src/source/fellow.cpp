#include "source/fellow.h"

#include "source/menu.h"
#include "source/mother.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/calc.h"
#include "source/skillparam.h"
#include "source/world_man.h"
#include "source/hit.h"
#include "source/event.h"
#include "source/effect.h"
#include "source/party.h"
#include "source/player.h"
#include "source/spc.h"
#include "source/evmng.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/personal.h"
#include "source/vector.h"

#include "system/libccs.h"
#include "system/libcc3d.h"
#include "system/libccs2.h"

#include "system/thread.h"
#include "system/thread_cleanup.h"

#include <iterator>
#include "math.h"
#include "stdio.h"
#include "portability.h"
#include "stdlib.h"
#include "imoq/text.h"
#include "source/constants.h"

// Status durations in frames for fellows restored with a condition.
constexpr short curseTime = 5400;
constexpr short sleepTime = 450;
constexpr short confusionTime = 300;
constexpr short charmTime = 300;
constexpr short poisonTime = 5400;
constexpr short paralysisTime = 450;
constexpr short speedTime = 900;

ccFellow* nowFellowPtr;

// Partial; see spc.cpp

typedef void (*ccNoteFunc)(ccAnmNote*);

inline ccNoteFunc& NoteFunc(ccAnm* a)
{
    return a->funcNoteProcess;
}

ccAnmChunk* PC_FellowAnim(ccChar* c, ccStream* ccsc, const char* name, int act); // port/game/body.cpp (issue #16)
int PC_FellowKite(int listNum); // port/game/net_members.cpp: online, another player with Kite's own body

inline void CopyVec(float* d, float* s)
{
    sceVu0CopyVector(d, s);
}

ccFellow::~ccFellow()
{
    delete anm;
    delete clump;
    for (usize index = 0; index < ccSpcManager.registry.size(); ++index) {
        auto& member = ccSpcManager.registry[index];
        if (member.charPtr == this) {
            member.charPtr = nullptr;
        }
    }
    for (auto& member : ccPartyManager.memberChar) {
        if (member == this) {
            member = nullptr;
        }
    }
}

void ccFellow::Initialize(char** mtbl)
{
    partyFlag = ccSpcManager.registry[SpcListNum].partyFlag;
    id = ccSpcManager.registry[SpcListNum].id;

    if (partyFlag == 1) { // (an alias id, another player's member online, restores nothing: common.cpp)
        ccRestoreSpcCondition(this);
    }
    speed = ((ccSpcParam*)personality)->velocity;

    followSW = 1;
    targetChar = 0;
    targetFlag = 0;
    dispWait = 0;
    atkDellay = (rand() >> 3) & 0x1F;

    if (!HP) {
        SP = 0;
        condition.dead = 4;
        ghostFlag = 1;
        cloak = 0.5f;
    }

    switch (condition.dead) {
    case 5:

        condition.dead = 0;
        ghostFlag = 0;
        break;
    case 2:
    case 3:
    case 4:

        condition.dead = 4;
        ghostFlag = 1;
        cloak = 0.5f;
        break;
    }

    skillID = 0;
    skillStatus = 0;

    ZeroVector(diskOffset);

    CopyVec(pos, StartPos[SpcListNum].pos);
    CopyVec(dirc, StartPos[SpcListNum].dirc);

    if (worldman->GetTransMode()) {
        worldman->GetTransCenter(diskOffset);
        sceVu0SubVector(diskOffset, pos, diskOffset);
        diskOffset[3] = 1.0f;
    }

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = ((ccSpcParam*)personality)->base.width;
    bodyHit.height = ((ccSpcParam*)personality)->base.height / 1.66f;
    bodyHit.type = 6;
    bodyHit.mask2 = 0x40000001;

    bodyHit.HitDisable();

    ccsc = ccSpcManager.registry[SpcListNum].body;

    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall", 0));

    anm = new ccAnm;

    anm->ApplyClump(clump, ccsc);

    if (worldman->GetFieldType() == 4 && !game->dungeon) {
        goto town;
    }
    switch (game->area) {
    case 1:
    town:

        if (!game->areaPrev) {
            if (ccCheckGtHack() && gateHackingOutID != -1) {
                dispSW = 0;

                dispWait = 0x41;

                SetActNum(2);

                EnableLivingBodyHit(this);
            }
            else {
                transferLag = rand() % 4 * 5;

                SetActNum(13);
            }
        }
        else if (game->areaPrev == 2) {
            SetActNum(2);

            EnableLivingBodyHit(this);
        }
        else {
            SetActNum(2);

            EnableLivingBodyHit(this);
        }
        break;
    case 0:

        transferLag = rand() % 4 * 5;
        SetActNum(13);
        break;
    case 2:

        if (worldman->warpFlag) {
            SetActNum(13);
        }
        else {
            SetActNum(2);

            EnableLivingBodyHit(this);
        }
        break;
    default:

        SetActNum(2);

        EnableLivingBodyHit(this);
        break;
    }

    motionTbl = mtbl;
    {
        char* name = motionTbl[actNum];
        anm->SetAnm(PC_FellowAnim(this, ccsc, name, actNum), 0); // (its class's moves: issue #16)
    }

    NoteFunc(anm) = ccFellowCheckNote;

    objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);

    if (((ccSpcParam*)personality)->job == 4) {
        objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_weaponr", 0, 0);
    }
    else {
        objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);
    }

    EquipWeapon();

    if (dispSW && !(CheckBootStatus() & 4)) {
        ccEntryCmnd(this);
    }

    if (CheckBootStatus() & 4) {
        ccCheckGtHack();
    }

    affectFunc = fellowsAffectFunc;

    SetBootStatus(CheckBootStatus());

    if (actNum != 2) {
        restraintSW = 1;
    }
}

void ccFellow::Main()
{
    int p;
    sceVu0FVECTOR dc;

    nowFellowPtr = this;
    switch (weaponChangeSW) {
    case 1:
        EquipWeapon();
        weaponChangeSW = -1;
        break;
    case -1:
        DeleteWeaponCCS();
        weaponChangeSW = 0;
        break;
    }

    if (base->id == 8 && eventMng->puppetShow == 1 && CheckControlMode() == 1 && (unsigned char)noDeathFlag == 1) {
        p = -1;
    }
    else {
        p = condition.dead;
    }

    CalcReal(p);
    if (CheckLevelUp() && actNum != 14) {
        effLevelUp(this);
    }

    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);
    ZERO_VECTOR(movePos);
    if (!ai->manualSW && worldman->GetTransMode()) {
        worldman->GetTransCenter(dc);
        ccTransPosW2P(dc, dc);
        sceVu0AddVector(posP, dc, diskOffset);
        posP[3] = 1.0f;
        ccTransPosP2W(pos, posP);
    }

    if (condition.dead == 2 && PC_IsFixedTick() && cnt-- < 0) {
        cnt = 0;
        anmFlag = 1;
        SetActNum(10);
        SetActNumOld(10);
        condition.dead = 3;
        effOpenBox(pos);
        effOpenBox(pos);
    }

    if (recallFlag && partyFlag < 0 && actNum == 14) {
        recallFlag = 0;
        partyFlag = 1;
        SetActNum(13);
        ai->Invite();
    }

    if (partyFlag == -2 && actNum == 14) {
        ai->SysMsgWithdrawal();
        ccDeleteCmnd(this);
        bodyHit.~ccCharHit();
        exitFlag = 1;
        return;
    }

    if (ai && !ccCheckGtHackAnm() && PC_IsFixedTick()) {
        PcFixedDtScope fixed;
        ai->Brains();
    }

    if (condition.hold || condition.sleep || condition.paralysis) {
        moveFlag = 0;
        nowSpeed = 0.0f;
    }
    else {
        Move();
    }

    HitCheck(movePos);
    pos[0] += movePos[0];
    pos[1] += movePos[1];
    pos[2] = ccLandHitCheck(pos, 0x20000001);
    hitAttribute = checkHitResultAttlibute();
    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);
    Action();
    anm->NoteProcess();
    anm->SetMatrix_PosRotZYX(pos, dirc);
    setTransparency = transparency = cloak;
    if (dispSW) {
        if (Draw()) {
            if ((condition.dead == 0 || (ghostFlag == 1 && condition.dead == 4)) && actNum != 12 && actNum != 13 && actNum != 14) {
                ArmsEffect();
            }
            else {
                ClearArmsEffect();
            }
        }
        else {
            ClearArmsEffect();
        }
    }

    if (PC_IsFixedTick() && dispWait && --dispWait <= 0) {
        dispWait = 0;
        dispSW = 1;
        ccEntryCmnd(this);
    }

    if (!ai->manualSW && worldman->GetTransMode()) {
        worldman->GetTransCenter(diskOffset);
        sceVu0SubVector(diskOffset, pos, diskOffset);
        diskOffset[3] = 1.0f;
    }
    if (PC_IsFixedTick()) {
        condition.hold = 0;
        Privately();
        if (moveFlag) {
            stopCnt = 0;
        }
        else if (stopCnt < 0x7FFF) {
            stopCnt++;
        }

        cycle++;
    }
}

void ccFellow::Move()
{
    float ff;
    float sp;
    float pow;

    ccTransPosW2P(posP, pos);

    if (condition.dead == 2 || condition.dead == 3) {
        return;
    }

    if (moveFlag) {
        if (skillStatus & 2) {
            ccSkillRequest(this, 0, 0);
        }

        pow = 1.0f;
    }
    else {
        pow = 0.0f;
    }

    ff = dirc[2];
    if (runFlag == 0) {
        sp = 3.0f;
    }
    else {
        sp = speed;
    }

    movePos[0] = pow * speedRate * (condition.speedValue * sp * sinf(ff)) * PC_DtScale();
    movePos[1] = pow * speedRate * (condition.speedValue * -sp * cosf(ff)) * PC_DtScale();

    nowSpeed = condition.speedValue * sp * (pow * speedRate);
}

static inline short Param1Of(ccChar* character)
{
    return character->affectParam[1];
}

void ccFellow::Influence()
{
    ccCondition* cd;
    signed short p0;
    signed short hp;
    signed short sp;

    hp = GetHP();
    sp = GetSP();
    cd = GetCondition();
    p0 = GetAffectParam(0);
    switch (affectType) {
    case 1:
    case 3:
        ccEntryFlyFontNew(2, p0, pos, this);
        if (p0 == -1) {
            break;
        }

        ccHitMarkDisp(this, GetAffectPerson());
        hp -= p0;
        if (hp < 0) {
            hp = 0;
        }

        ai->RecordDamage(p0);
        if (condition.dead) {
            break;
        }

        if (partyFlag && ccMenu) {
            ccMenu->SetPanelBure(checkPartyMenberNum(base->id), 10);
        }

        if (affectType == 1 && !targetFlag) {
            targetFlag = 1;
            followSW = 0;
            targetChar = affectPerson;
        }

        if (hp > 0 && affectType != 1) {
            break;
        }

        if (ccSkillCheck(this) == 1) {
            ccSkillRequest(this, 0, 0);
        }

        if (hp > 0 || (hp == 0 && base->exp >= imoq::kExpPerLevel)) {
        react:
            if (actNum < 7 && affectType == 1) {
                SetActNum(static_cast<short>(7 + ((rand() >> 3) & 1)));
                pauseSW = 1;
                stopFlag = 1;
                moveFlag = 0;
                trajectorySW = 0;
            }

            if (ai && (affectPerson->base->type & 0xE0)) {
                ai->ChatMessageDamage(p0);
            }
            break;
        }

        if (noDeathFlag) {
            goto react;
        }

        SetActNum(9);
        pauseSW = 1;
        stopFlag = 1;
        moveFlag = 0;
        skillStatus = 0;
        skillID = 0;
        restraintSW = 0;
        attack = 0;
        trajectorySW = 0;
        armsEffectSW = 0;
        cd->dead = 2;
        cnt = 90;
        bodyHit.HitDisable();
        ClearCondition((ccSpcParam*)personality);
        sp = 0;
        ClearConditionEffect();
        ai->ChatMessageResurrectPlz();
        ccAISysMsgSendP(0x1000C, -1, CheckSysMsgID(), 0xFFFF, 0, 30, -1, this);
        break;
    case 2:
    case 4:
        ccEntryFlyFontNew(3, p0, pos, this);
        if (p0 == -1) {
            break;
        }

        ccHitMarkDisp(this, GetAffectPerson());
        if (condition.dead) {
            break;
        }

        sp -= p0;
        if (sp < 0) {
            sp = 0;
        }
        break;
    case 7:
    case 9:
        if (condition.dead) {
            p0 = -1;
        }

        ccEntryFlyFontNew(20, p0, pos, this);
        if (p0 == -1) {
            break;
        }

        hp += p0;
        if (hp > GetMaxHP()) {
            hp = GetMaxHP();
        }

        if (affectPerson->base->id != CharacterIDOf(this)) {
            ai->AffectMessages(affectType, affectPerson, hp);
        }
        break;
    case 8:
    case 10:
        if (condition.dead) {
            p0 = -1;
        }

        ccEntryFlyFontNew(5, p0, pos, this);
        if (p0 == -1) {
            break;
        }

        sp += p0;
        if (sp > this->GetMaxSP()) {
            sp = maxSP;
        }
        break;
    case 20:
        if (condition.dead == 0 || condition.dead == 5) {
            break;
        }

        if (actNum == 9 || actNum == 10) {
            SetActNum(2);
        }

        skillID = 0;
        skillStatus = 0;
        cd->dead = 5;
        bodyHit.HitEnable();
        cnt = 0;
        cloak = 0.0f;
        if (ccCheckTarget(affectPerson) && affectPerson->base->id != CharacterIDOf(this)) {
            ai->AffectMessages(affectType, affectPerson, 0);
        }

        ccAISysMsgDeleteDelay(0x1000D, CheckSysMsgID(), CheckSysMsgID());
        break;
    case 16:
    case 17:
        if (ccCheckTarget(affectPerson) && affectPerson->base->id != CharacterIDOf(this)) {
            ai->AffectMessages(affectType, affectPerson, 0);
        }
        break;
    case 18:
        if (ccCheckTarget(affectPerson) && affectPerson->base->id != CharacterIDOf(this)) {
            ai->AffectMessages(affectType, affectPerson, Param1Of(this));
        }
        break;
    case 14:
        ai->Greeting(GetAffectPerson(), 0);
        break;
    case 15:
        ai->Greeting(GetAffectPerson(), 1);
        break;
    case 13:
        effAfterDrain(this, 0);
        effDrainCtrl(affectPerson, this, 0, 5, 3);
        effDrainCtrl(affectPerson, this, 1, 5, 3);
        cd->poison = poisonTime;
        cd->paralysis = paralysisTime;
        conditionNum = 1;
        cd->sleep = sleepTime;
        cd->confusion = confusionTime;
        cd->charm = charmTime;
        cd->speed = speedTime;
        cd->speedValue = 0.5f;
        cd->curse = curseTime;
        if (hp > GetMaxHP() / 2) {
            hp = GetMaxHP() / 2;
        }

        if (sp > this->GetMaxSP() / 2) {
            sp = this->GetMaxSP() / 2;
        }

        if (ccCheckTarget(affectPerson) && affectPerson->base->id != CharacterIDOf(this)) {
            ai->AffectMessages(affectType, affectPerson, Param1Of(this));
        }
        break;
    case 0:
        ai->InterruptTalk();
        break;
    }

    if (noDeathFlag) {
        if (hp > HP) {
            HP = hp;
        }

        if (sp > SP) {
            SP = sp;
        }
    }
    else {
        HP = hp;
        SP = sp;
    }
}

// Retail has no out-of-line copy, and Action no longer calls it.
inline void ccFellow::SetTargetDirc()
{
    sceVu0FVECTOR tpos;

    if (ccCheckTarget(targetChar) && targetChar != this) {
        sceVu0CopyVector(tpos, targetChar->posP);
        dirc[2] = atan2f(tpos[0] - posP[0], -(tpos[1] - posP[1]));
        if (ai->manualSW == 1) {
            ai->SetDircZ(RAD2DEG(dirc[2]));
        }
    }
}

// Skill and attack phases, idle reactions, death fades, animation
void ccFellow::Action()
{
    if (skillID == 1 && targetChar && ccCheckTarget(targetChar)) {
        if (!condition.confusion && !condition.charm && !(targetChar->base->type & 0xE0)) {
            ccSkillRequest(this, 0, 0);
        }

        if (condition.charm && !(targetChar->base->type & 0x700000F)) {
            ccSkillRequest(this, 0, 0);
        }

        if (condition.confusion && !(targetChar->base->type & 0x70000EF)) {
            ccSkillRequest(this, 0, 0);
        }
    }

    if (skillStatus & 1) {
        if (skillID != 180 && (!targetChar || ccCheckTarget(targetChar) == 0 || targetChar->condition.dead)) {
            ccSkillRequest(this, 0, 0);
            attack = 0;
        }
        else {
            switch (skillID) {
            case 1:
                if (actNum < 7) {
                    skillStatus ^= 1;
                    skillStatus |= 2;

                    SetActNum(15);
                    anmFlag = 0;
                    anmFlagSkill = 0;
                    restraintSW = 1;
                    attack = 1;
                    atkAnmCnt = 0;
                    trajectorySW = 1;
                    moveFlag = 0;
                    stopFlag = 1;
                    runFlag = 0;
                    SetTargetDirc();

                    SetArmsEffectColor(skillID);

                    ccAISysMsgSendP(0x10008, -1, CheckSysMsgID(), CheckSysMsgID(), 0, 0, ccSkillDamageValue(this, targetChar, 1), targetChar);
                }

                break;
            default: {
                int mt = ccGetSkillParam(skillID)->type;
                if (mt & 0x100) {
                    SetActNum(17);
                }
                else if (mt & 0x200) {
                    SetActNum(18);
                }
                else if (mt & 0x400) {
                    SetActNum(19);
                }
                else if (mt & 0x800) {
                    SetActNum(20);
                }
                else if (mt & 0x1000) {
                    SetActNum(21);
                }
                else {
                    break;
                }
                skillStatus ^= 1;
                skillStatus |= 2;

                SetActNumOld(-1);
                anmFlag = 0;
                anmFlagSkill = 0;
                atkAnmCnt = 0;
                restraintSW = 1;
                trajectorySW = 1;
                moveFlag = 0;
                stopFlag = 1;
                runFlag = 0;
                SetTargetDirc();

                effSkillStart(this, skillID, (skillStatus & 8) ? 1 : 0, 0);

                SetArmsEffectColor(skillID);

                StartArmsEffect(skillID);

                if (!ai->manualSW && !condition.charm && !condition.confusion) {
                    int st = ccSkillCheckType(skillID);

                    if (st == 0 || st == 1) {
                        ccAISysMsgSendP(0x10008, -1, CheckSysMsgID(), CheckSysMsgID(), 0, 0, ccSkillDamageValue(this, targetChar, skillID), targetChar);
                    }
                }
                break;
            }
            }
        }
    }
    else if (skillStatus & 2) {
        switch (skillID) {
        case 1:

            if (condition.sleep || condition.paralysis) {
                break;
            }
            if (attack == 1 || attack == 2) {
                if (actNum == 15 && anmFlag) {
                    if (!targetChar || ccCheckTarget(targetChar) == 0 || targetChar->condition.dead) {
                        ccSkillRequest(this, 0, 0);
                        attack = 0;
                        break;
                    }

                    if (!ai->CheckArmsRange(DistanceToTarget(targetChar))) {
                        ccSkillRequest(this, 0, 0);
                        attack = 0;
                        break;
                    }

                    SetActNum(16);
                    SetActNumOld(-1);
                    atkAnmCnt = 0;
                    anmFlag = 0;
                    restraintSW = 1;
                    trajectorySW = 1;
                    attack = 3;
                    SetTargetDirc();
                    if (moveFlag) {
                        moveFlag = 0;
                    }

                    ccAISysMsgSendP(0x10008, -1, CheckSysMsgID(), CheckSysMsgID(), 0, 0, ccSkillDamageValue(this, targetChar, 1), targetChar);
                }
                else if (actNum < 7) {
                    attack = 3;
                }
            }
            else if (attack == 3) {
                if (actNum < 5 && atkAnmCnt >= consecutiveCnt) {
                    attack = 4;
                }
            }
            else if (attack == 4) {
                if (actNum < 7) {
                    if (!targetChar || ccCheckTarget(targetChar) == 0 || targetChar->condition.dead) {
                        ccSkillRequest(this, 0, 0);
                        attack = 0;
                        break;
                    }

                    if (!ai->CheckArmsRange(DistanceToTarget(targetChar))) {
                        ccSkillRequest(this, 0, 0);
                        attack = 0;
                        break;
                    }

                    SetActNum(15);
                    atkAnmCnt = 0;
                    anmFlag = 0;
                    restraintSW = 1;
                    trajectorySW = 1;
                    attack = 2;
                    SetTargetDirc();
                    if (moveFlag) {
                        moveFlag = 0;
                    }

                    ccAISysMsgSendP(0x10008, -1, CheckSysMsgID(), CheckSysMsgID(), 0, 0, ccSkillDamageValue(this, targetChar, 1), targetChar);
                }
            }
            break;
        }
    }
    else if (skillStatus == 0) {
        switch (skillID) {
        case 1:
            skillID = 0;
            restraintSW = 0;
            attack = 0;
            trajectorySW = 0;

            break;
        default:

            attack = 0;
            break;
        }
    }

    if ((skillStatus & 2) && skillID == 1 && PC_IsFixedTick()) {
        atkAnmCnt++;
    }
    // Idle reaction and chat
    if (!ai->manualSW && !condition.hold && !condition.sleep && !condition.paralysis && !condition.dead && actNum < 4 && game->inBattle != 1) {
        if (PC_IsFixedTick() && ++reactCnt > 450) {
            reactCnt = rand() % 60;

            switch (actNum) {
            case 0:
                SetActNum(1);

                if (ai && game->GetArea() != 0 && game->inBattle != 1 && ghostFlag == 0) {
                    ccAISysMsgDeleteDelay(0x10015, CheckSysMsgID(), CheckSysMsgID());

                    ccAISysMsgSendP(0x10015, -1, CheckSysMsgID(), CheckSysMsgID(), 0, (rand() >> 3) % 3 * 11, -1, this);
                }
                break;
            case 2:

                SetActNum(3);

                if (ai && game->GetArea() != 0 && game->inBattle != 1 && ghostFlag == 0) {
                    ccAISysMsgDeleteDelay(0x10015, CheckSysMsgID(), CheckSysMsgID());

                    ccAISysMsgSendP(0x10015, -1, CheckSysMsgID(), CheckSysMsgID(), 0, (rand() >> 3) % 3 * 11, -1, this);
                }
                break;
            }
        }
    }
    else {
        reactCnt = 0;
    }

    // Advance finished one-shot animations
    if (anmFlag) {
        switch (actNum) {
        case 17:
        case 18:
        case 19:
        case 20:
        case 21:

            if (moveFlag) {
                SetActNum(5);
            }
            if (stopFlag) {
                SetActNum(0);
            }
            armsEffectSW = 0;
            restraintSW = 0;
            trajectorySW = 0;

            pauseSW = 0;
            atkDellay = ((rand() >> 3) & 31) + 70;
            atkAnmCnt = 0;
            break;
        case 15:
        case 16:

            if (moveFlag) {
                SetActNum(5);
            }
            if (stopFlag) {
                SetActNum(0);
            }
            restraintSW = 0;
            trajectorySW = 0;

            pauseSW = 0;
            atkDellay = ((rand() >> 3) & 31) + 70;
            atkAnmCnt = 0;
            break;
        case 1:

            SetActNum(2);
            break;
        case 3:

            SetActNum(4);
            break;
        case 12:

            SetActNum(14);
            restraintSW = 1;
            moveFlag = 0;
            trajectorySW = 0;
            actCnt = 0;
            break;
        case 13:

            SetActNum(2);
            SetActNumOld(2);
            restraintSW = 0;
            actCnt = 0;

            if (!ai->manualSW) {
                ccEntryCmnd(this);
            }

            if (!condition.dead) {
                bodyHit.HitEnable();
            }
            break;
        case 0:
        case 2:
        case 5:
        case 9:
        case 10:
        case 11:
            break;
        default:
            SetActNum(0);
            pauseSW = 0;
            break;
        }
    }

    // Dead 3/4 fade out, then linger half-transparent
    if (condition.dead == 3 || condition.dead == 4) {
        switch (actNum) {
        case 10: {
            float t;

            int FO_TIME = 50;

            if (cnt < FO_TIME) {
                t = (FO_TIME - cnt) / 50.0f;
                if (PC_IsFixedTick()) {
                    cnt++;
                }
            }
            else {
                anmFlag = 0;
                SetActNum(2);
                SetActNumOld(-1);
                restraintSW = 1;
                moveFlag = 0;
                trajectorySW = 0;
                t = 0.0f;
                condition.dead = 4;
                cnt = 0;

                if (checkPartyAnnihilation()) {
                    dispSW = 0;
                }
            }

            cloak = t;

            break;
        }
        case 0:
        case 2:
        case 5:
        case 6:

            if (condition.dead == 4 && !ghostFlag) {
                float t;
                int FI_TIME = 30;

                if (cnt < FI_TIME) {
                    t = 0.5f * (cnt / 30.0f);
                    if (PC_IsFixedTick()) {
                        cnt++;
                    }
                }
                else {
                    t = 0.5f;

                    restraintSW = 0;
                    cnt = 0;
                    ghostFlag = 1;
                    ClearArmsEffect();
                }

                cloak = t;
            }
            else {
                cloak = 0.5f;
            }
            break;
        }
    }

    // Dead 5: revival fade-in
    if (condition.dead == 5) {
        float t;
        int FI_WAIT = 18;
        int FI_TIME = 60;

        if (cnt < FI_WAIT) {
            t = 0.0f;
            if (PC_IsFixedTick()) {
                cnt++;
            }
        }
        else if (cnt < FI_WAIT + FI_TIME) {
            t = cnt / 78.0f;
            if (PC_IsFixedTick()) {
                cnt++;
            }
        }
        else {
            t = 1.0f;
            restraintSW = 0;
            cnt = 0;
            ghostFlag = 0;

            condition.dead = 0;
            ClearArmsEffect();
        }

        cloak = t;
    }

    // Stand, walk, run switching

    if (stopFlag == 1 && moveFlag == 1) {
        stopFlag = 0;
        if (actNum < 5) {
            SetActNum(6);
        }
    }
    else if (stopFlag == 0 && !moveFlag) {
        stopFlag = 1;
        if (actNum == 5 || actNum == 6) {
            if (!game->area || (ai && ai->manualSW) || condition.dead == 4) {
                SetActNum(2);
            }
            else {
                SetActNum(0);
            }
        }
    }

    if (!stopFlag && moveFlag == 1) {
        if (runFlag == 1 && actNum == 6) {
            SetActNum(5);
        }
        else if (runFlag == 0 && actNum == 5) {
            SetActNum(6);
        }
    }

    if (moveFlag) {
        if (PC_IsFixedTick()) {
            walkRunCnt++;
        }
    }
    else {
        walkRunCnt = 0;
    }

    if (ai && ai->manualSW && actNum == 0) {
        SetActNum(1);
    }

    if (actNumOld != actNum) {
        anm->SetAnm(PC_FellowAnim(this, ccsc, motionTbl[actNum], actNum), 0);
    }

    // frameSpd is 8.8 fixed point
    if (actNum == 5) {
        anm->frameSpd = 256.0f * (1.375f * speedRate * condition.speedValue);
    }
    else if (actNum == 6) {
        anm->frameSpd = 256.0f * (speedRate * condition.speedValue);
    }
    else {
        anm->frameSpd = 256;
    }

    anmFlag = anm->AnimateForward();
    if (anmFlag) {
        anmFlagSkill = 1;
    }

    // 12 transfers in, 13 out
    switch (actNum) {
    case 12: {
        int waitTime = 1;
        int startTime = 21;
        int endTime = 41;
        int exitTime = 140;
        float t = 0.0f;

        if (actCnt == waitTime && PC_IsFixedTick()) {
            effTransfer(this);

            bodyHit.HitDisable();
        }
        else if (actCnt > exitTime) {
            anmFlag = 1;
        }
        else if (actCnt > startTime) {
            t = (endTime - actCnt) / 20.0f;
            if (t < 0.0f) {
                t = 0.0f;
            }
        }

        if (actCnt <= startTime) {
            if (ghostFlag) {
                cloak = 0.5f;
            }
            else {
                cloak = 1.0f;
            }
        }
        else {
            if (ghostFlag) {
                t *= 0.5f;
            }
            cloak = t;
        }

        break;
    }
    case 13: {
        int waitTime;
        int startTime;
        int endTime;
        float t = 0.0f;

        if (worldman->warpFlag) {
            waitTime = 0;
            startTime = 20;
            endTime = 40;
        }
        else {
            waitTime = 30;
            startTime = 50;
            endTime = 70;
        }

        if (actCnt == waitTime && PC_IsFixedTick()) {
            if (worldman->warpFlag) {
                effWarpTransfer(this);
            }
            else {
                effTransfer(this);
            }
        }
        else if (actCnt > endTime) {
            anmFlag = 1;

            if (ghostFlag) {
                t = 0.5f;
            }
            else {
                t = 1.0f;
            }
        }
        else if (actCnt > startTime) {
            t = (float)(actCnt - startTime) / (endTime - startTime);
            if (!(t <= 1.0f)) {
                t = 1.0f;
            }

            if (ghostFlag) {
                t *= 0.5f;
            }
        }

        if (actCnt < startTime) {
            cloak = 0.0f;
        }
        else {
            cloak = t;
        }
        break;
    }
    }

    SetActNumOld(actNum);
    if (PC_IsFixedTick()) {
        if (transferLag > 0) {
            transferLag--;
        }
        else {
            actCnt++;
        }
        if (atkDellay > 0) {
            atkDellay--;
        }
    }
}

// 0x8005 lands the attack; 1 and 2 are footsteps
void ccFellow::CheckNote(ccAnmNote* note)
{
    int dmg;

    switch (note->event) {
    case 0x8001:
    case 0x8002:
    case 0x8003:
    case 0x8004:
        break;
    case 0x8005:
        if (ccCheckTarget(targetChar) && !targetChar->condition.dead && targetChar->HP) {
            if (ai->CheckArmsRange(DistanceToTarget(targetChar))) {
                dmg = CalcBattleDamage(targetChar, skillID, 1.0f, -1);
                targetChar->EntryAffect(this, 1, dmg, skillID, 0);
                if (ai && (targetChar->base->type & 0xE0)) {
                    ai->ChatMessageAttack(targetChar, dmg, skillID);
                }
            }
            else {
                targetChar->EntryAffect(this, 1, -1, skillID, 0);
            }
        }
        break;
    case 1:
    case 2:
        Footstep(*this, note->param);
        break;
    case 3:
        break;
    }
}

void fellowsAffectFunc(ccChar* p)
{
    ccFellow* fw = (ccFellow*)p;

    fw->Influence();
}

void ccFellowCheckNote(ccAnmNote* note)
{
    nowFellowPtr->CheckNote(note);
}

int ccFellow::UseSkill(int sid, ccChar* tp)
{
    ccCondition* cp;

    cp = GetCondition();

    if (cp->sleep || cp->paralysis || cp->charm || cp->confusion) {
        return 0;
    }

    if (!CheckAction(6)) {
        return 0;
    }

    targetChar = tp;
    distTg = DistanceToTarget(targetChar);

    if (!ccSkillCostCheck(this, sid)) {
        return -1;
    }

    if (!ccSkillRangeCheck(sid, distTg)) {
        return -1;
    }

    ccSkillRequest(this, targetChar, sid);

    return 1;
}

// Normal attack, or an AI-chosen skill or item
int ccFellow::Attack(ccChar* tp, int strategy)
{
    int n;
    int a;
    int result;
    int itemUse;
    float dist;

    result = 1;
    itemUse = 0;
    if (skillID > 1) {
        return 1;
    }

    if ((ai->firstTime || !(strategy == 6 ? cycle % 120 : cycle % 180)) && !condition.confusion && !condition.charm && (CheckAction(6) || CheckAction(7))
        && (ai->CheckSkillMask() & 3)) {
        result = ai->SelectAttackSkill(tp);
        if (result < 0) {
            result = 1;
        }
        else {
            if (result == 2) {
                itemUse = 1;
            }

            result = SelectAttackSkillResult;
        }
    }

    targetChar = tp;
    dist = DistanceToTarget(targetChar);
    if (result == 1) {
        if (!CheckAction(3)) {
            return 0;
        }

        if (skillID == 1) {
            if (tp->condition.dead == 1) {
                ccSkillRequest(this, targetChar, 0);
            }

            return 1;
        }

        if (tp->condition.dead == 1) {
            return 0;
        }

        if (moveFlag) {
            if (!(dist - nowSpeed < 30.0f)) {
                return -1;
            }
        }
        else {
            a = ai->CheckArmsRange(dist);
            if (a == 0) {
                return -1;
            }
        }
    }
    else if (itemUse) {
        if (!CheckAction(7)) {
            return 0;
        }

        if (!ccSkillRangeCheck(ccGetItemParam(result)->skillID, dist)) {
            return -1;
        }

        if (tp->condition.dead == 1) {
            return 0;
        }

        n = ai->UseItem(result, tp);
        if (n == 1 && ai->firstTime) {
            ai->firstTime = 0;
        }

        goto counted;
    }
    else {
        if (!CheckAction(6)) {
            return 0;
        }

        if (!ccSkillRangeCheck(result, dist)) {
            return -1;
        }

        if (tp->condition.dead == 1) {
            return 0;
        }

        if (ai->firstTime) {
            ai->firstTime = 0;
        }
    }

    ccSkillRequest(this, targetChar, result);
counted:
    ai->atkTargetCnt++;
    if (itemUse) {
        ccAISysMsgSendP(0x10008, -1, CheckSysMsgID(), CheckSysMsgID(), 0, 0, ccSkillDamageValue(this, targetChar, ccGetItemParam(result)->skillID), targetChar);
    }
    else if (result != 1) {
        ccAISysMsgSendP(0x10008, -1, CheckSysMsgID(), CheckSysMsgID(), 0, 0, ccSkillDamageValue(this, targetChar, result), targetChar);
    }

    return 1;
}

// Party members other than the player share ccFellow's behavior and differ only by data.
// ccFellowStart(id) spawns fellowDefs[id - 1]; character ID 0 is the player.
namespace {

constexpr const char* meleeMotions[] = {
    "nut0", "nut1", "nut2", "nut3", "nut4", "run0", "wal0", "dmg0", "dmg1", "dwn0", "dwn0",
    "nut2", "nut2", "nut2", "nut2", "atc0", "atc1", "mag0", "mag1", "ski2", "ski3", "ski4",
};

constexpr const char* casterMotions[] = {
    "nut0", "nut1", "nut2", "nut3", "nut4", "run0", "wal0", "dmg0", "dmg1", "dwn0", "dwn0",
    "nut2", "nut2", "nut2", "nut2", "atc0", "atc1", "mag0", "mag1", "mag2", "mag3", "mag3",
};

// Motion slots indexed by ccFellow's action number.
constexpr int motionCount = std::size(meleeMotions);
static_assert(std::size(casterMotions) == motionCount);

struct FellowDef {
    const char* model; // ANM_<model><motion> chunk prefix
    const char* const* motions;
    int consecutiveCnt; // 0 keeps the ccSpcChar default
};

constexpr FellowDef fellowDefs[] = {
    { "cbu3", meleeMotions },  { "cbu4", meleeMotions },  { "cbu2", meleeMotions }, { "chb2", meleeMotions },  { "cla1", meleeMotions },
    { "cbu1", meleeMotions },  { "ctu3", meleeMotions },  { "cha1", meleeMotions }, { "cwm3", casterMotions }, { "cwm1", meleeMotions },
    { "ctu2", meleeMotions },  { "cbu5", meleeMotions },  { "cla2", meleeMotions }, { "cha2", meleeMotions },  { "chb1", meleeMotions, 100 },
    { "cwm4", casterMotions }, { "cwm2", casterMotions }, { "cwm5", meleeMotions }, { "cha3", meleeMotions },  { "ctu4", meleeMotions },
};

// Adding a party member also needs a row in each table sized by these constants.
static_assert(std::size(fellowDefs) == imoq::kPartyMemberCount);
static_assert(imoq::kTotalCharacterCount == imoq::kPartyMemberCount + 1);

// Thread and chunk names are built once per fellow; the engine keeps the pointers.
struct FellowNames {
    char thread[12];
    char motion[motionCount][16];
    char* motionTbl[motionCount];
};

FellowNames fellowNames[std::size(fellowDefs)];

// Online: another player with Kite's own body, made from a cast member's record (port/game/net_members.cpp).
constexpr FellowDef kiteDef = { "ctu1", meleeMotions };
FellowNames kiteNames;

FellowNames& GetFellowNames(int index, bool kite)
{
    FellowNames& names = kite ? kiteNames : fellowNames[index];
    if (!names.thread[0]) {
        const FellowDef& def = kite ? kiteDef : fellowDefs[index];
        imoq::FormatText(names.thread, "SPC_%02d", index + 1);
        for (int i = 0; i < motionCount; i++) {
            imoq::FormatText(names.motion[i], "ANM_%s%s", def.model, def.motions[i]);
            names.motionTbl[i] = names.motion[i];
        }
    }
    return names;
}

void FellowThreadDelete(void* data)
{
    ccFellow* fellow = static_cast<ccFellow*>(data);
    int num = fellow->SpcListNum;
    int pf = fellow->partyFlag;
    bool recall = fellow->recallFlag;

    delete fellow;

    if (pf != 1 && !recall) {
        ccSpcManager.DelSpc(num);
    }
}

void FellowThread(void* data)
{
    ccTscb* tsm = static_cast<ccTscb*>(data);
    ccFellow* fellow = static_cast<ccFellow*>(tsm->tmng);

    for (;;) {
        tsm->Breath(1);

        if (fellow->exitFlag) {
            break;
        }
        fellow->Main();
    }

    expulsionSpc(fellow->SpcListNum);

    ccDeleteThread(tsm);
}

} // namespace

int ccFellowCount()
{
    return std::size(fellowDefs);
}

ccSpcChar* ccFellowStart(int id, int listNum, int cmd)
{
    int index = id - 1;
    if (index < 0 || index >= ccFellowCount()) {
        return 0;
    }

    FellowNames& names = GetFellowNames(index, PC_FellowKite(listNum));
    ccFellow* fellow = new ccFellow;
    fellow->SetBaseParam(ccGetCharParam(PC_FellowRecordId(listNum, id))); // a second one's own record
    fellow->SpcListNum = listNum;
    fellow->Initialize(names.motionTbl);
    if (fellowDefs[index].consecutiveCnt) {
        fellow->consecutiveCnt = fellowDefs[index].consecutiveCnt;
    }

    ccTscb* tsm = ccStartThread(FellowThread, 50, 0x1000);
    tsm->param[0] = cmd;
    tsm->name = names.thread;
    fellow->tptr = tsm;
    SetDeleteFunc(tsm, FellowThreadDelete, fellow);

    return fellow;
}
