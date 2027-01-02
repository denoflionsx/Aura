#include "source/player.h"
#include "pc_room.h"
#include "source/testhook.h"
#include "source/debugmode.h"

#include "source/calc.h"
#include "source/camera.h"
#include "source/ccnavi.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/effect.h"
#include "source/evmng.h"
#include "source/gamectrl.h"
#include "source/hit.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/personal.h"
#include "source/skill.h"
#include "source/skillparam.h"
#include "source/sndlib.h"
#include "source/spc.h"
#include "source/vector.h"
#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libhit.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

#include "math.h"
#include "stdlib.h"
#include "string.h"
#include "imoq/text.h"

// Debug mode (IMOQ_DEBUG_MODE): Kite's normal attack reaches its target from any distance, so a
// test runner can fight without walking up to enemies
#ifdef IMOQ_DEBUG_BUILD
static inline bool DebugMeleeAnyRange()
{
    return IMOQ_DEBUG_ON();
}
#else
static inline bool DebugMeleeAnyRange()
{
    return false;
}
#endif

static const short curseTime = 90.0f * 60;
static const short sleepTime = 7.5f * 60;
static const short confusionTime = 5.0f * 60;
static const short charmTime = 5.0f * 60;
static const short poisonTime = 90.0f * 60;
static const short paralysisTime = 7.5f * 60;
static const short speedDownTime = 15.0f * 60;

PLWORK plw;
ccPlayer* pcLivePlayer;
sceVu0FVECTOR spp;

int ghoFlag;
ccAnm* ghoCam;
ccObj* ghoCamPosM;
ccObj* ghoCamPosC;
ccObj* ghoCamPosV;
float ghoCamArmsT;
int dneFlag;
int pgRideFlag;
float tsp = 3.1f;
short daOAK;

extern int pgR;

static void Influence(ccChar* p);
// The port's character creation (port/game/appearance.cpp, port/game/body.cpp).
void PC_PlayerAppearance(ccAnm* anm, ccStream* ccsc);
void PC_PlayerAppearanceGone(); // port/game/appearance.cpp: his recolour slots forgotten
int PC_BodyActive();
ccAnmChunk* PC_PlayerAnim(ccStream* ccsc, const char* name);

static const char playerAnimTbl[26][21] = {
    "ANM_ctu1nut0", "ANM_ctu1nut1", "ANM_ctu1nut2", "ANM_ctu1nut3", "ANM_ctu1nut4", "ANM_ctu1run0", "ANM_ctu1wal0",  "ANM_ctu1dmg0", "ANM_ctu1dmg1",
    "ANM_ctu1dwn0", "ANM_ctu1dwn0", "ANM_ctu1nut2", "ANM_ctu1nut2", "ANM_ctu1nut2", "ANM_ctu1nut2", "ANM_ctu1atc0",  "ANM_ctu1atc1", "ANM_ctu1mag0",
    "ANM_ctu1mag1", "ANM_ctu1ski2", "ANM_ctu1ski3", "ANM_ctu1ski4", "ANM_ctu1nut2", "ANM_ctu1nut2", "ANM_ctu1hac4b", "ANM_ctu1atc0",
};

static inline int AffectTypeOf(ccChar* p)
{
    return p->affectType;
}

static inline int DeadStateOf(ccChar* p)
{
    return p->condition.dead;
}

static inline ccSpcParam* SpcParamOf(ccChar* p)
{
    return static_cast<ccSpcParam*>(p->personality);
}

static inline float* StartPosOf(int index)
{
    return StartPos[index].pos;
}

static inline float* StartDircOf(int index)
{
    return StartPos[index].dirc;
}

typedef void (*ccPlayerNoteFunc)(ccAnmNote*);

inline ccPlayerNoteFunc& NoteFunc(ccAnm* a)
{
    return a->funcNoteProcess;
}

void ccThPlayer(void* data)
{
    ccTscb* tsm;
    ccPlayer* pw;

    tsm = (ccTscb*)data;
    tsm->name = "PLAYER";
    SetDeleteFunc(tsm, ccThPlayerDelete, 0);

    pw = tsm->GetPointer<ccPlayer>(0);

    pgRideFlag = 0;
    pgR = 0;

    if (game->area == 0) {
        ccSetNaviMap();
    }

    pw->tptr = tsm;
    for (;;) {
        tsm->Breath(1);

        pw->Main();
    }
}

ccSpcChar* ccPlayerStart(int listNum, int cmd)
{
    ccTscb* fTscb;

    plw.pw = new ccPlayer(listNum);

    fTscb = ccStartThread(ccThPlayer, 0x31, 0x1000);
    fTscb->SetParam(0, plw.pw);
    fTscb->param[1] = cmd;

    return plw.pw;
}

void ccThPlayerDelete(void*)
{
    delete plw.pw;
    plw.pw = 0;
}

ccPlayer::ccPlayer(int listNum)
{
    dneFlag = 0;

    SetBaseParam(ccGetCharParam(0));

    SpcListNum = listNum;
    partyFlag = ccSpcManager.registry[SpcListNum].partyFlag;
    id = ccSpcManager.registry[SpcListNum].id;

    if (partyFlag == 1) {
        ccRestoreSpcCondition(this);
    }
    speed = SpcParamOf(this)->velocity;

    cameraFlag = 0;
    progCtrlFlag = 0;
    ctrlType = 0;
    angleL = 0.0f;
    targetCount = 0;
    actOneTwoCnt = 0;
    stressMeter = 0;
    ghoFlag = 0;

    if (HP == 0) {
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

    sceVu0CopyVector(posP, FZeroPosition);
    sceVu0CopyVector(pos, StartPosOf(SpcListNum));
    sceVu0CopyVector(dirc, StartDircOf(SpcListNum));
    worldman->SetCenter(pos[0], pos[1]);
    ZERO_VECTOR(angle);
    ZERO_VECTOR(movePos);

    if (worldman->GetTransMode()) {
        worldman->GetTransCenter(diskOffset);
        sceVu0SubVector(diskOffset, pos, diskOffset);
        diskOffset[3] = 1.0f;
    }

    sceVu0CopyVector(bodyHit.pos, pos);

    bodyHit.radius = SpcParamOf(this)->base.width;
    bodyHit.height = 95.0f;
    bodyHit.type = 7;
    bodyHit.mask2 = 0x40000001;

    bodyHit.HitDisable();

    ccsc = ccSpcManager.registry[SpcListNum].body;

    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall", 0));

    anm = new ccAnm;

    anm->ApplyClump(clump, ccsc);

    ghoCam = 0;

    if (worldman->GetFieldType() == 4 && game->dungeon == 0) {
        goto startTown;
    }
    switch (game->area) {
    case 1:
    startTown:

        if (game->areaPrev == 0) {
            if (ccCheckGtHack() && gateHackingOutID != -1) {
                ghoFlag = 1;
                SetActNum(24);

                EnableLivingBodyHit(this);
            }
            else {
                transferLag = 1;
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

        transferLag = 1;
        SetActNum(13);
        break;
    case 2:

        if (worldman->warpFlag) {
            SetActNum(13);

            cameraSoftResetParam(RAD2DEG(dirc[2]), 1512, -1.0f);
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

    anm->SetAnm(PC_PlayerAnim(ccsc, playerAnimTbl[actNum]), 0);
    NoteFunc(anm) = ccPlayerCheckNote;

    objHandL = (ccObj*)clump->GetObjAdrsF("OBJ_t0 l hand", 0, 0);
    objHandR = (ccObj*)clump->GetObjAdrsF("OBJ_t0 r hand", 0, 0);

    EquipWeapon();

    if (!(CheckBootStatus() & 4)) {
        ccEntryCmnd(this);
    }

    affectFunc = ::Influence;

    SetBootStatus(CheckBootStatus());

    if (actNum != 2) {
        restraintSW = 1;
    }

    installSW = saveData->plcol != 0;

    if (!installSW && !PC_BodyActive()) {
        auto* original_palette = static_cast<ccClutChunk*>(ccsc->GetChunkAdrsF("CLT_ctu1body", 0));
        auto* green_palette = static_cast<ccClutChunk*>(ccsc->GetChunkAdrsF("CLT_ctu1bodyc1", 0));

        // The green cutscene outfit also changes the texture indices.
        auto* green = static_cast<ccTexChunk*>(ccsc->GetChunkAdrsF("TEX_ckitbodh2", 1));
        auto* body = green ? static_cast<ccMaterialChunk*>(ccsc->GetChunkAdrsF("MAT_clut", 1)) : nullptr;
        for (auto* link = anm->clumpListRoot; link; link = link->next) {
            link->clump->Duplicate(0x3800);
            link->clump->ChangeClut(green_palette, original_palette);
            if (body) {
                link->clump->ChangeTex(green, body);
            }
        }
    }
    PC_PlayerAppearance(anm, ccsc);
    pcLivePlayer = this;
}

ccPlayer::~ccPlayer()
{
    int n;
    if (pcLivePlayer == this) {
        pcLivePlayer = 0;
        PC_PlayerAppearanceGone();
    }
    delete anm;
    delete clump;

    if (ghoCam) {
        delete ghoCam;
    }

    n = ccSpcManager.CheckSpc(base->id);
    if (n != -1) {
        ccSpcManager.registry[n].charPtr = 0;
    }

    n = ccPartyManager.CheckMemberID(base->id);
    if (n != -1) {
        ccPartyManager.memberChar[n] = 0;
    }
}

void ccPlayer::Main()
{
    sceVu0FVECTOR dc;
    float ff;
    float sp;
    float pow;
    int n;

    if (ai->sysMsg.id == -1) {
        ai->SysMsgEntry();
    }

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

    CalcReal(condition.dead);
    ResultOfConditions();
    if (CheckLevelUp() && actNum != 14) {
        effLevelUp(this);
    }

    if (ai) {
        ai->levelCheck();
    }

    ZERO_VECTOR(movePos);
    if (actNum == 24 || actNum == 23) {
        GateHackingOut();
    }
    else {
        if (!ai->manualSW && worldman->GetTransMode()) {
            worldman->GetTransCenter(dc);
            W2PPos(dc, dc);
            sceVu0AddVector(posP, dc, diskOffset);
            posP[3] = 1.0f;
            P2WPos(pos, posP);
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

        if (checkPartyAnnihilation()) {
            moveFlag = 0;
            runFlag = 0;
        }
        else if (ai->manualSW || condition.charm || condition.confusion) {
            if (PC_IsFixedTick()) {
                PcFixedDtScope fixed;

                ai->Brains();
            }

            if (condition.hold || condition.sleep || condition.paralysis) {
                moveFlag = 0;
            }

            if (moveFlag) {
                if (runFlag) {
                    pow = 100.0f;
                }
                else {
                    pow = 140.0f;
                }
            }
            else {
                pow = 0.0f;
            }

            ff = dirc[2];
            if (!runFlag) {
                speedRate = pow / 140.0f;
                sp = speedRate * (condition.speedValue * tsp);
            }
            else {
                speedRate = pow / 100.0f;
                sp = speedRate * (condition.speedValue * speed);
            }

            nowSpeed = sp;
            sp *= PC_DtScale();

            movePos[0] = sp * sinf(ff);
            movePos[1] = -sp * cosf(ff);
        }
        else {
            if (!progCtrlFlag && (condition.dead == 0 || condition.dead == 4 || condition.dead == 5)) {
                ControlMove();
            }

            ai->targetFlag = 0;
            if (PC_IsFixedTick()) {
                PcFixedDtScope fixed;

                ai->ReadSysMsg2();
            }
        }

        if (!progCtrlFlag) {
            n = HitCheck(movePos);
            if (PC_IsFixedTick()) {
                if ((n & 3) == 3) {
                    stressMeter += 2;
                    if (stressMeter > 100) {
                        stressMeter = 50;
                        ccAISysMsgSend(0x10004, -1, CheckSysMsgID(), 0xFFFF, 0, 0);
                    }
                }
                else {
                    stressMeter -= 8;
                    if (stressMeter < 0) {
                        stressMeter = 0;
                    }
                }
            }
        }

        pos[0] += movePos[0];
        pos[1] += movePos[1];
        CollisionTest();
        hitAttribute = checkHitResultAttlibute();
        MapLoopAdjustPos();
    }

    CameraPosCalc();
    CameraPosSet();
    AnimCtrl();
    anm->SetMatrix_PosRotZYX(pos, dirc);
    plw.attack = attack;
    plw.pauseSW = pauseSW;
    sceVu0CopyVector(plw.camPos, activeCamPtr->pos);
    if (lostHeadFlag) {
        transparency = 0.0f;
        setTransparency = 0.0f;
    }
    else {
        setTransparency = transparency = cloak;
    }

    if (actNum == 24 || actNum == 23) {
        SetFrameTransparency(objHandL, ghoCamArmsT);
        SetFrameTransparency(objHandR, ghoCamArmsT);
    }

    if (dispSW) {
        if (Draw()) {
            if ((condition.dead == 0 || (ghostFlag == 1 && condition.dead == 4)) && actNum != 12 && actNum != 13 && actNum != 14 && actNum != 24) {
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

    if (!ai->manualSW && worldman->GetTransMode()) {
        worldman->GetTransCenter(diskOffset);
        sceVu0SubVector(diskOffset, pos, diskOffset);
        diskOffset[3] = 1.0f;
    }
    if (!PC_IsFixedTick()) {
        return;
    }

    condition.hold = 0;
    if (moveFlag) {
        stopCnt = 0;
    }
    else if (stopCnt < 0x7FFF) {
        stopCnt++;
    }

    cycle++;
}

int ccPlayer::ControlMove()
{
    sceVu0FVECTOR tp;
    float rr;
    float ff;
    float sp;
    float dd;
    float pow;
    signed short jd;
    signed short cd;
    signed short deg;
    float dt;
    if (condition.hold || condition.sleep || condition.paralysis) {
        moveFlag = 0;
        return 0;
    }

    dd = 3.1415927f;
    deg = RAD2DEG(dd + dirc[2]) - 0x8000;
    pow = PadLeverPower(ccSys->pad[0].powL);
    if (inactiveSW == 1) {
        pow = 0.0f;
    }

    nowSpeed = 0.0f;
    switch (ctrlType) {
    case 0:
        speedRate = pow / 255.0f;
        if (skillID >= 2 || (skillID == 1 && attack == 1)) {
            break;
        }
        if (skillID == 0 && (pauseSW || restraintSW)) {
            break;
        }

        if (pow) {
            if (skillStatus & 2) {
                ccSkillRequest(this, 0, 0);
            }

            moveFlag = 1;
            Update_Stick_Gait(pow);

            rr = ccSys->pad[0].dircL;
            if (activeCamPtr->resetFlag) {
                cd = RAD2DEG(activeCamPtr->resetDirc) - RAD2DEG(rr);
                if (cd > -2048 && cd < 2048) {
                    rr = 3.1415927f;
                }
                else {
                    activeCamPtr->resetFlag = 0;
                }
            }

            jd = RAD2DEG(3.1415927f + rr);
            cameraGetRot(tp, camID);
            cd = RAD2DEG(tp[2]);
            deg = cd - jd;
            ff = DEG2RAD(deg);
            if (!runFlag) {
                speedRate = pow / 140.0f;
                if (speedRate > 1.3f) {
                    speedRate = 1.3f;
                }

                sp = speedRate * (condition.speedValue * tsp);
            }
            else {
                sp = speedRate * (condition.speedValue * speed);
            }

            nowSpeed = sp;
            sp *= PC_DtScale();

            movePos[0] = sp * sinf(ff);
            movePos[1] = -sp * cosf(ff);
        }
        else {
            moveFlag = 0;
        }
        break;
    case 1:
        if (skillID >= 2 || (skillID == 0 && (pauseSW || restraintSW))) {
            break;
        }

        if (pow) {
            sceVu0FVECTOR stick;

            if (skillStatus) {
                skillStatus = 0;
                ccSkillRequest(this, 0, 0);
            }

            moveFlag = 1;
            rr = ccSys->pad[0].dircL;
            stick[0] = sinf(rr);
            if (fabs(stick[0]) < 0.4f) {
                stick[0] = 0.0f;
            }
            else if (stick[0] < 0.0f) {
                stick[0] = 5.0f * (0.4f + stick[0]) * pow;
            }
            else {
                stick[0] = 5.0f * (stick[0] - 0.4f) * pow;
            }

            stick[1] = -cosf(rr);
            sp = pow * stick[1];
            speedRate = fabs(sp) / 255.0f;

            dt = PC_DtScale();
            deg += (short)(stick[0] * dt);
            ff = DEG2RAD(deg);

            movePos[0] = condition.speedValue * speed * dt * (sp / 255.0f * sinf(ff));
            movePos[1] = condition.speedValue * -speed * dt * (sp / 255.0f * cosf(ff));
            pos[0] += movePos[0];
            pos[1] += movePos[1];
        }
        else {
            moveFlag = 0;
        }
        break;
    default:

        dt = PC_DtScale();
        movePos[0] = condition.speedValue * -speed * dt * (pow * sinf(ccSys->pad[0].dircL));
        movePos[1] = condition.speedValue * -speed * dt * (pow * cosf(ccSys->pad[0].dircL));
        pos[0] += movePos[0];
        pos[1] += movePos[1];
        break;
    }

    if (checkCameraType() != 1 && pow) {
        dirc[2] = DEG2RAD(deg);
    }

    return 1;
}

float ccPlayer::PadLeverPower(float p)
{
    if (p == 0.0f) {
        targetCount = 0;
        return 0.0f;
    }
    if (targetCount < 4) {
        if (PC_IsFixedTick()) {
            targetCount++;
        }
        if (cmndTarget) {
            return 0.0f;
        }
    }
    return p;
}

void ccPlayer::AnimCtrl()
{
    SetTargetDist();
    if (skillID == 1 && targetChar && ccCheckTarget(targetChar)) {
        if (!condition.confusion && !condition.charm && !(targetChar->base->type & 0xE0)) {
            ccSkillRequest(this, 0, 0);
        }

        if (condition.charm && !(targetChar->base->type & 0x0700000F)) {
            ccSkillRequest(this, 0, 0);
        }

        if (condition.confusion && !(targetChar->base->type & 0x070000EF)) {
            ccSkillRequest(this, 0, 0);
        }
    }

    if (pauseSW) {
        switch (actNum) {
        case 5:
        case 6:
            if (game->area == 0) {
                SetActNum(2);
            }
            else {
                SetActNum(0);
            }

            restraintSW = 0;
            attack = 0;
            stopFlag = 1;
            moveFlag = 0;
            runFlag = 0;
            trajectorySW = 0;
            break;
        }
    }

    if (skillStatus & 1) {
        if (skillID != 180 && (!targetChar || ccCheckTarget(targetChar) == 0)) {
            ccSkillRequest(this, 0, 0);
            attack = 0;
        }
        else {
            switch (skillID) {
            case 1:
                if (actNum < 7) {
                    skillStatus ^= 1;
                    skillStatus |= 2;
                    if (attack == 1) {
                        SetActNum(16);
                        attack = 2;
                    }
                    else {
                        SetActNum(15);
                        attack = 1;
                    }

                    atkAnmCnt = 0;
                    anmFlag = 0;
                    anmFlagSkill = 0;
                    restraintSW = 1;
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
                    goto activateSkill;
                }

                if (mt & 0x200) {
                    SetActNum(18);
                    goto activateSkill;
                }

                if (mt & 0x400) {
                    SetActNum(19);
                    goto activateSkill;
                }

                if (mt & 0x800) {
                    SetActNum(20);
                    goto activateSkill;
                }

                if (mt & 0x1000) {
                    SetActNum(21);
                activateSkill:
                    skillStatus ^= 1;
                    skillStatus |= 2;
                    SetActNumOld(-1);
                    atkAnmCnt = 0;
                    anmFlag = 0;
                    anmFlagSkill = 0;
                    restraintSW = 1;
                    trajectorySW = 1;
                    moveFlag = 0;
                    stopFlag = 1;
                    runFlag = 0;
                    SetTargetDirc();
                    effSkillStart(this, skillID, (skillStatus & 8) ? 1 : 0, 0);
                    SetArmsEffectColor(skillID);
                    StartArmsEffect(skillID);
                    int st;

                    if (!ai->manualSW && !condition.charm && !condition.confusion && ((st = ccSkillCheckType(skillID)) == 0 || st == 1)) {
                        ccAISysMsgSendP(0x10008, -1, CheckSysMsgID(), CheckSysMsgID(), 0, 0, ccSkillDamageValue(this, targetChar, skillID), targetChar);
                    }
                }
                else if (actNumOld != 24) {
                    SetActNum(24);
                    anmFlag = 0;
                    anmFlagSkill = 0;
                    restraintSW = 1;
                    trajectorySW = 0;
                }
                break;
            }
            }
        }
    }
    else if (skillStatus & 2) {
        switch (skillID) {
        case 1:
            if (!condition.sleep && !condition.paralysis) {
                if (attack < 3) {
                    if (actNum == 0 || ((actNum == 15 || actNum == 16) && anmFlag)) {
                        ccSkillRequest(this, 0, 0);
                        actOneTwoCnt = 30;
                    }
                }
                else if (attack == 3) {
                    if (condition.dead) {
                        ccSkillRequest(this, 0, 0);
                        attack = 0;
                    }
                    else if (actNum < 5 && atkAnmCnt >= 50) {
                        attack = 4;
                    }
                }
                else if (attack == 4) {
                    if (actNum < 7) {
                        if (!DebugMeleeAnyRange() && !ai->CheckArmsRange(DistanceToTarget(targetChar))) {
                            ccSkillRequest(this, 0, 0);
                            attack = 0;
                        }
                        else {
                            SetActNum(15);
                            atkAnmCnt = 0;
                            anmFlag = 0;
                            restraintSW = 1;
                            trajectorySW = 1;
                            attack = 2;
                            SetTargetDirc();
                            ccAISysMsgSendP(0x10008, -1, CheckSysMsgID(), CheckSysMsgID(), 0, 0, ccSkillDamageValue(this, targetChar, 1), targetChar);
                        }
                    }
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
            trajectorySW = 0;
            break;
        }
    }

    if ((skillStatus & 2) && skillID == 1 && PC_IsFixedTick()) {
        atkAnmCnt++;
    }

    if (checkCameraType() != 1 && !ai->manualSW && !condition.hold && !condition.sleep && !condition.paralysis && !condition.dead && actNum < 4 && game->inBattle != 1) {
        if (PC_IsFixedTick() && ++reactCnt > 450) {
            reactCnt = rand() % 60;
            switch (actNum) {
            case 0:
                SetActNum(1);
                break;
            case 2:
                SetActNum(3);
                break;
            }
        }
    }
    else {
        reactCnt = 0;
    }

    if (anmFlag) {
        switch (actNum) {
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
            break;
        case 15:
        case 16:
        case 17:
        case 18:
            if (moveFlag) {
                SetActNum(5);
            }

            if (stopFlag) {
                SetActNum(0);
            }

            restraintSW = 0;
            trajectorySW = 0;
            break;
        case 24:
            SetActNum(23);
            break;
        case 25: // (a box's swing without a note of its blow)
            trajectorySW = 0;
            [[fallthrough]];
        default:
            SetActNum(0);
            restraintSW = 0;
            break;
        case 12:
            SetActNum(14);
            restraintSW = 1;
            moveFlag = 0;
            trajectorySW = 0;
            break;
        case 13:
            SetActNum(2);
            SetActNumOld(2);
            restraintSW = 0;
            if (!ai->manualSW) {
                ccEntryCmnd(this);
            }

            if (!condition.dead) {
                bodyHit.HitEnable();
            }
            break;
        case 1:
            SetActNum(2);
            restraintSW = 0;
            break;
        case 3:
            SetActNum(4);
            restraintSW = 0;
            break;
        case 0:
        case 2:
        case 5:
        case 9:
        case 10:
        case 11:
            break;
        }
    }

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

    if (stopFlag == 1 && moveFlag == 1) {
        stopFlag = 0;
        if (restraintSW) {
            SetActNum(5);
        }

        SetActNum(6);
    }
    else if (stopFlag == 0) {
        if (moveFlag == 0) {
            stopFlag = 1;
            runFlag = 0;
            if (actNum == 6 || actNum == 5) {
                if (game->area == 0 || (ai && ai->manualSW) || condition.dead == 4) {
                    SetActNum(2);
                }
                else {
                    SetActNum(0);
                }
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

    if (strikeTail && actNum >= 5) { // (he moved, or was hit, or strikes again)
        strikeTail = false;
        if (actNum < 15) {
            trajectorySW = 0;
        }
        SetActNumOld(-1);
    }

    if (actNumOld != actNum && !strikeTail) {
        anm->SetAnm(PC_PlayerAnim(ccsc, playerAnimTbl[actNum]), 0);
        PC_RoomCarryAnim(actNum, &anm->frameNow); // (port: his step carried on through a door)
    }

    if (actNum == 5) {
        anm->frameSpd = (unsigned int)(256.0f * (1.375f * speedRate * condition.speedValue));
    }
    else if (actNum == 6) {
        anm->frameSpd = (unsigned int)(256.0f * (1.1f * speedRate * condition.speedValue));
    }
    else {
        anm->frameSpd = 256;
    }

    anmFlag = anm->AnimateForward();
    if (anmFlag) {
        anmFlagSkill = 1;
    }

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
            cloak = 1.0f;
        }
        else {
            cloak = t;
        }
        break;
    }
    case 13: {
        int waitTime;
        int startTime;
        int endTime;
        int anmEndTime;
        float t = 0.0f;

        if (worldman->warpFlag) {
            waitTime = 0;
            startTime = 20;
            endTime = 50;
            anmEndTime = 60;
        }
        else {
            waitTime = 30;
            startTime = 50;
            endTime = 70;
            anmEndTime = 70;
        }

        if (actCnt == waitTime && PC_IsFixedTick()) {
            if (worldman->warpFlag) {
                effWarpTransfer(this);
            }
            else {
                effTransfer(this);
            }
        }
        else if (actCnt > anmEndTime) {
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
    if (strikeTail && anmFlag) { // the swing has ended: he stands again
        strikeTail = false;
        trajectorySW = 0;
        anmFlag = 0;
        SetActNumOld(-1);
    }
    anm->NoteProcess();
    if (!PC_IsFixedTick()) {
        return;
    }

    if (transferLag > 0) {
        transferLag--;
    }
    else {
        actCnt++;
    }

    if (actOneTwoCnt > 0) {
        if (--actOneTwoCnt <= 0) {
            actOneTwoCnt = 0;
            attack = 0;
        }
    }
}

static inline float Atan2(float y, float x)
{
    return atan2f(y, x);
}

void ccPlayer::SetTargetDirc()
{
    sceVu0FVECTOR tp;

    if (ccCheckTarget(targetChar)) {
        if (targetChar != this) {
            if (!targetChar->condition.dead) {
                sceVu0CopyVector(tp, targetChar->pos);

                dircTg = Atan2(tp[0] - pos[0], -1.0f * (tp[1] - pos[1]));
                if (checkCameraType() != 1) {
                    dirc[2] = dircTg;
                }

                if (ai->manualSW == 1) {
                    ai->SetDircZ(RAD2DEG(dirc[2]));
                }
            }
            else {
                targetChar = 0;
            }
        }
    }
}

void ccPlayer::SetTargetDist()
{
    ccChar* tp;
    sceVu0FVECTOR ap;
    sceVu0FVECTOR bp;

    tp = GetTargetChar();

    if (ccCheckTarget(tp)) {
        if (!tp->condition.dead) {
            sceVu0CopyVector(ap, pos);
            sceVu0CopyVector(bp, tp->pos);
            sceVu0SubVector(ap, bp, ap);
            ap[2] = 0.0f;
            ap[3] = 1.0f;

            distTg = sqrtf(sceVu0InnerProduct(ap, ap)) - tp->GetBaseParam()->width;
        }
        else {
            targetChar = 0;
        }
    }
}

static void Influence(ccChar* p)
{
    ccPlayer* pw = (ccPlayer*)p;
    ccCondition* cd;
    short hp = p->GetHP();
    short sp = p->GetSP();
    short p0;
    sceVu0FVECTOR pos;

    sceVu0CopyVector(pos, p->pos);
    cd = p->GetCondition();
    p0 = p->GetAffectParam(0);
    if (AffectTypeOf(p)) {
        switch (p->affectType) {
        case 1:
        case 3:
            ccEntryFlyFontNew(2, p0, pos, p);
            if (p0 == -1) {
                break;
            }

            ccHitMarkDisp(p, p->GetAffectPerson());
            pw->DamageActuate(p0);
            if (pw->partyFlag && pw->actNum != 14 && ccMenu) {
                ccMenu->SetPanelBure(0, 10);
            }

            if (p->condition.dead) {
                break;
            }

            hp -= p0;
            if (hp < 0) {
                hp = 0;
            }

            plw.pw->ai->RecordDamage(p0);
            if (hp > 0 && p->affectType != 1) {
                break;
            }

            if (ccSkillCheck(p) == 1) {
                ccSkillRequest(p, 0, 0);
            }

            if (hp > 0 || (hp == 0 && p->base->exp >= imoq::kExpPerLevel)) {
            react:
                if (pw->actNum < 7 && p->affectType == 1) {
                    pw->SetActNum((short)(((rand() >> 3) & 1) + 7));
                    pw->restraintSW = 1;
                    pw->stopFlag = 1;
                    pw->moveFlag = 0;
                    pw->trajectorySW = 0;
                }
                break;
            }

            if (pw->noDeathFlag) {
                goto react;
            }

            pw->SetActNum(9);
            pw->restraintSW = 1;
            pw->stopFlag = 1;
            pw->moveFlag = 0;
            p->skillStatus = 0;
            p->skillID = 0;
            pw->trajectorySW = 0;
            pw->armsEffectSW = 0;
            cd->dead = 2;
            pw->cnt = 90;
            pw->bodyHit.HitDisable();
            p->ClearCondition((ccSpcParam*)p->personality);
            sp = 0;
            p->ClearConditionEffect();
            ccAISysMsgSendP(0x1000C, -1, pw->CheckSysMsgID(), 0xFFFF, 0, 30, -1, p);
            break;
        case 2:
        case 4:
            ccEntryFlyFontNew(3, p0, pos, p);
            if (p0 != -1) {
                ccHitMarkDisp(p, p->GetAffectPerson());
                if (!p->condition.dead) {
                    sp -= p0;
                    if (sp < 0) {
                        sp = 0;
                    }
                }
            }
            break;
        case 7:
        case 9:
            if (p->condition.dead) {
                p0 = -1;
            }

            ccEntryFlyFontNew(20, p0, pos, p);
            if (p0 != -1) {
                hp += p0;
                if (hp > p->GetMaxHP()) {
                    hp = p->GetMaxHP();
                }
            }
            break;
        case 8:
        case 10:
            if (p->condition.dead) {
                p0 = -1;
            }

            ccEntryFlyFontNew(5, p0, pos, p);
            if (p0 != -1) {
                sp += p0;
                if (sp > p->GetMaxSP()) {
                    sp = p->maxSP;
                }
            }
            break;
        case 20:
            if (DeadStateOf(p) && p->condition.dead != 5) {
                if (pw->actNum == 9 || pw->actNum == 10) {
                    pw->SetActNum(2);
                }

                p->skillID = 0;
                p->skillStatus = 0;
                cd->dead = 5;
                pw->bodyHit.HitEnable();
                pw->cnt = 0;
                pw->cloak = 0;
            }
            break;
        case 13:
            effAfterDrain(p, 0);
            effDrainCtrl(p->GetAffectPerson(), p, 0, 5, 3);
            effDrainCtrl(p->GetAffectPerson(), p, 1, 5, 3);
            cd->poison = poisonTime;
            cd->paralysis = paralysisTime;
            p->conditionNum = 1;
            cd->sleep = sleepTime;
            cd->confusion = confusionTime;
            cd->charm = charmTime;
            cd->speed = speedDownTime;
            cd->speedValue = 0.5f;
            cd->curse = curseTime;
            if (hp > p->GetMaxHP() / 2) {
                hp = p->GetMaxHP() / 2;
            }

            if (sp > p->GetMaxSP() / 2) {
                sp = p->maxSP / 2;
            }
            break;
        }
    }

    if (pw->noDeathFlag) {
        if (hp > p->HP) {
            p->HP = hp;
        }

        if (sp > p->SP) {
            p->SP = sp;
        }
    }
    else {
        p->HP = hp;
        p->SP = sp;
    }
}

void ccPlayer::CollisionTest()
{
    posP[2] = pos[2] = ccLandHitCheck(pos, 0x20000001);
    if (ccTestTakeDoorEnter()) {
        worldman->Enter(pos); // the test hook stood the player on a door
        return;
    }
    if (!dneFlag && hitResultNum) {
        if (hitResultNearest.face.attlibute & 0x80000) {
            worldman->Enter(pos);
        }
    }
}

void ccPlayer::MapLoopAdjustPos()
{
    worldman->AddCenter(movePos[0], movePos[1]);

    if (W2MPos(pos, pos)) {
        CollisionTest();
    }
}

int ccPlayer::W2MPos(float* mp, float* wp)
{
    int result = 0;
    sceVu0FVECTOR tp;

    // Wrap the horizontal coordinates in a working copy of the world position.
    sceVu0CopyVector(tp, wp);

    if (tp[0] < worldman->minx) {
        tp[0] += worldman->maxx - worldman->minx;
        result = 1;
    }
    else if (tp[0] > worldman->maxx) {
        tp[0] += worldman->minx - worldman->maxx;
        result = 1;
    }

    if (tp[1] < worldman->miny) {
        tp[1] += worldman->maxy - worldman->miny;
        result = 1;
    }
    else if (tp[1] > worldman->maxy) {
        tp[1] += worldman->miny - worldman->maxy;
        result = 1;
    }

    tp[2] = wp[2];
    tp[3] = 1.0f;
    sceVu0CopyVector(mp, tp);

    return result;
}

int ccPlayer::W2PPos(float* pp, float* wp)
{
    int result = 0;
    float halfX;
    float halfY;
    sceVu0FVECTOR tp;

    sceVu0SubVector(tp, wp, pos);
    tp[3] = 1.0f;
    halfX = (worldman->minx + worldman->maxx) / 2.0f;
    halfY = (worldman->miny + worldman->maxy) / 2.0f;

    if (tp[0] < worldman->minx - halfX) {
        tp[0] += worldman->maxx - worldman->minx;
        result = 1;
    }
    else if (tp[0] > worldman->maxx - halfX) {
        tp[0] += worldman->minx - worldman->maxx;
        result = 1;
    }

    if (tp[1] < worldman->miny - halfY) {
        tp[1] += worldman->maxy - worldman->miny;
        result = 1;
    }
    else if (tp[1] > worldman->maxy - halfY) {
        tp[1] += worldman->miny - worldman->maxy;
        result = 1;
    }

    tp[2] = wp[2];
    sceVu0CopyVector(pp, tp);

    return result;
}

int ccPlayer::P2WPos(float* wp, float* pp)
{
    int result = 0;
    float halfX;
    float halfY;
    sceVu0FVECTOR tp;

    sceVu0AddVector(tp, pp, pos);
    tp[3] = 1.0f;
    halfX = (worldman->minx + worldman->maxx) / 2.0f;
    halfY = (worldman->miny + worldman->maxy) / 2.0f;

    if (pos[0] < halfX) {
        if (pp[0] > worldman->maxx - halfX) {
            tp[0] += worldman->minx - worldman->maxx;
            result = 1;
        }
    }

    else if (pp[0] < worldman->minx - halfX) {
        tp[0] += worldman->maxx - worldman->minx;
        result = 1;
    }

    if (pos[1] < halfY) {
        if (pp[1] > worldman->maxy - halfY) {
            tp[1] += worldman->miny - worldman->maxy;
            result = 1;
        }
    }

    else if (pp[1] < worldman->miny - halfY) {
        tp[1] += worldman->maxy - worldman->miny;
        result = 1;
    }

    tp[2] = pp[2];
    sceVu0CopyVector(wp, tp);

    return result;
}

float ccSetGroundHeight(float x, float y)
{
    return worldman->GetHeight(x, y);
}

int ccTransPosW2M(float* m, float* w)
{
    if (!plw.pw) {
        sceVu0CopyVector(m, w);
        return 0;
    }

    return plw.pw->W2MPos(m, w);
}

int ccTransPosW2P(float* p, float* w)
{
    if (!plw.pw) {
        sceVu0CopyVector(p, w);
        return 0;
    }

    return plw.pw->W2PPos(p, w);
}

int ccTransPosP2W(float* w, float* p)
{
    if (!plw.pw) {
        sceVu0CopyVector(w, p);
        return 0;
    }

    return plw.pw->P2WPos(w, p);
}

int ccTransPosFW2LW(float* lw, float* fw)
{
    if (!plw.pw) {
        sceVu0CopyVector(lw, fw);
        return 0;
    }

    plw.pw->W2PPos(lw, fw);
    return plw.pw->P2WPos(lw, lw);
}

void ccPlayer::CameraPosCalc()
{
    float playerCamOffset = 140.0f;

    if (!cameraFlag) {
        sceVu0CopyVector(posView, pos);
        posView[2] += playerCamOffset;
        posView[3] = 1.0f;

        sceVu0CopyVector(posEye, pos);
        posEye[2] += playerCamOffset;
        posEye[3] = 1.0f;

        angle[2] = dirc[2];
    }
}

void ccPlayer::CameraPosSet()
{
    if (!cameraFlag) {
        switch (activeCamPtr->type) {
        case 1:
            cameraSetEyeLevel(posEye, angle);

            if (checkCameraID() == 1) {
                lostHeadFlag = 1;
                dirc[2] = angle[2];
            }
            else {
                lostHeadFlag = 0;
            }

            break;

        case 2:
            cameraSetManual(posView);

            lostHeadFlag = 0;
            break;

        default:
        case 3:
            cameraSetManual(posView);

            lostHeadFlag = 0;
            break;
        }
    }

    cameraSet();
}

void ccPlayer::GateHackingOut()
{
    ccCoord* p;

    switch (progCtrlFlag) {
    case 0: {
        char tempName[20];
        ccStream* ccsp;
        sceVu0FVECTOR tt;

        ghoCam = new ccAnm;

        imoq::CopyText(tempName, "x");
        imoq::AppendText(tempName, ccGateHackOutCcsName());
        ccsp = ccStream::GetCCSAdrs(tempName);

        imoq::CopyText(tempName, "ANM_str");
        imoq::AppendText(tempName, ccGateHackOutCcsName());
        imoq::AppendText(tempName, "0");
        ghoCam->SetAnm((ccAnmChunk*)ccsp->GetChunkAdrsF(tempName, 0), 0);

        ghoCamPosC = (ccObj*)ghoCam->GetSubstAdrsF("OBJ_marker_cam1", false);
        ghoCamPosV = (ccObj*)ghoCam->GetSubstAdrsF("OBJ_marker_target0", false);
        ghoCamPosM = (ccObj*)ghoCam->GetSubstAdrsF("OBJ_marker_man0", false);

        changeCamera(3);

        ghoCam->AnimateForward();

        p = ghoCamPosC->parent;
        sceVu0ApplyMatrix(tt, p->matrix, ghoCamPosC->matrix[3]);
        cameraSetPos(tt, camID);
        sceVu0CopyVector(posCam, tt);

        p = ghoCamPosV->parent;
        sceVu0ApplyMatrix(tt, p->matrix, ghoCamPosV->matrix[3]);
        cameraSetView(tt, camID);
        sceVu0CopyVector(posView, tt);

        p = ghoCamPosM->parent;
        sceVu0ApplyMatrix(tt, p->matrix, ghoCamPosM->matrix[3]);
        sceVu0CopyVector(pos, tt);

        cameraParamChange(posCam, posView);

        ghoCamArmsT = 0.0f;

        cnt = 0;

        speedRate = 1.0f;
        cameraFlag = 1;
        camOfsZ = 100.0f;
        stopFlag = 1;
        moveFlag = 0;

        objHandL->dispSW = 0;
        objHandR->dispSW = 0;

        progCtrlFlag++;
        break;
    }
    case 1: {
        sceVu0FVECTOR tt;

        if (ghoCam->AnimateForward()) {
            progCtrlFlag = 7;
            objHandL->dispSW = 3;
            objHandR->dispSW = 3;
        }

        p = ghoCamPosC->parent;
        sceVu0ApplyMatrix(tt, p->matrix, ghoCamPosC->matrix[3]);
        cameraSetPos(tt, camID);
        sceVu0CopyVector(posCam, tt);

        p = ghoCamPosV->parent;
        sceVu0ApplyMatrix(tt, p->matrix, ghoCamPosV->matrix[3]);
        cameraSetView(tt, camID);
        sceVu0CopyVector(posView, tt);

        p = ghoCamPosM->parent;
        sceVu0ApplyMatrix(tt, p->matrix, ghoCamPosM->matrix[3]);
        sceVu0CopyVector(pos, tt);

        cameraParamChange(posCam, posView);

        break;
    }
    case 2:
        if (cnt > 40) {
            cnt = 0;
            progCtrlFlag++;
        }
        else {
            if (PC_IsFixedTick()) {
                cnt++;
            }
        }
        break;
    case 3:
        if (cnt > 110) {
            progCtrlFlag++;
        }
        else {
            if (PC_IsFixedTick()) {
                cnt++;
            }
        }
        break;
    case 4:
        if (speedRate == 1.0f) {
            progCtrlFlag++;
            cnt = 0;
        }
        else {
            // classic: retail's division
            speedRate += PC_DynamicTimestepActive() ? (1.0f - speedRate) * PC_DampFactor(1.0f / 7.5f, PC_DtScale()) : (1.0f - speedRate) / 7.5f;
            if (1.0f - speedRate < 0.029296875f) {
                speedRate = 1.0f;
            }
        }
        break;
    case 5:
        if (camOfsZ == 120.0f) {
            progCtrlFlag++;
            cnt = 0;
        }
        else {
            camOfsZ += 1.25f * (120.0f - camOfsZ);
            if (camOfsZ > 120.0f) {
                camOfsZ = 120.0f;
            }
        }
        break;
    case 6:
        progCtrlFlag++;
        cnt = 0;
        break;
    case 7:
        if (actNum == 23 && ghoCamArmsT >= 1.0f) {
            progCtrlFlag++;
            cnt = 0;
        }
        else {
            if (PC_IsFixedTick()) {
                cnt++;
            }
            ghoCamArmsT += 0.1f * PC_DtScale();
            if (ghoCamArmsT >= 1.0f) {
                ghoCamArmsT = 1.0f;
            }
        }
        break;
    case 8:
        changeCamera(1);
        cameraSetPos(posCam, camID);
        cameraSetView(posView, camID);
        cameraParamChange(posCam, posView);

        SetActNum(2);
        restraintSW = 0;
        cameraFlag = 0;
        progCtrlFlag = 0;
        ghoFlag = 0;

        delete ghoCam;
        ghoCam = 0;
        break;
    }
}

void ccPlayer::ResultOfConditions()
{
    if (condition.sleep || condition.paralysis || condition.hold || condition.dead == 2 || condition.dead == 3) {
        inactiveSW = 1;
    }
    else {
        inactiveSW = 0;
    }
}

void ccPlayer::CheckNote(ccAnmNote* note)
{
    switch (note->event) {
    case 0x8001:
    case 0x8002:
    case 0x8003:
    case 0x8004:
        break;

    case 0x8005:
        if (actNum == 25) {
            strikeLanded = true;
        }
        if (!strikeTail && ccCheckTarget(targetChar)) { // (the box's swing hits nothing else)
            if (!targetChar->condition.dead && targetChar->HP) {
                SetTargetDist();

                if (DebugMeleeAnyRange() || (float)distTg <= 450.0f) {
                    targetChar->EntryAffect(this, 1, CalcBattleDamage(targetChar, skillID, 1.0f, -1), skillID, 0);
                }
                else {
                    targetChar->EntryAffect(this, 1, -1, skillID, 0);
                }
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

void ccPlayerCheckNote(ccAnmNote* note)
{
    plw.pw->CheckNote(note);
}

int ccPlayer::Attack(ccChar* tp, int)
{
    int n;
    int result = 1;
    int itemUse = 0;
    float dist;

    if (skillID > 1) {
        return 1;
    }

    if (cycle % 180 == 0 && !condition.confusion && !condition.charm && (CheckAction(6) || CheckAction(7)) && (ai->CheckSkillMask() & 3)) {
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
            n = ai->CheckArmsRange(dist);
            if (n == 0) {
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

        ai->UseItem(result, tp);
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

short DamActuTbl[3] = { 0x40, 0x80, 0xFF };

void ccPlayer::DamageActuate(int dmg)
{
    int lv;

    if (actNum != 14 && dmg > 0) {
        if (dmg < 10) {
            lv = 0;
        }
        else if (dmg < 100) {
            lv = 1;
        }
        else {
            lv = 2;
        }

        ccSys->pad[0].SetActuater(1, DamActuTbl[lv], 100);
    }
}

// A swing at a box that isn't Kite's own with his twin blades
static bool LongStrike()
{
    return PC_BodyActive() || saveData->spcParam[0].job != 0;
}

// menu.cpp (ItemObjMenu, TrapObjMenu): the box breaks now, waited ticks into the swing. Kite's own
// takes 12; any other when its blow lands (its animation's note), or if it was cut short or has none.
bool ccPlayer::BoxBreaks(int waited)
{
    if (!LongStrike()) {
        return waited >= 12;
    }
    return strikeLanded || actNum != 25 || waited >= 120;
}

void ccPlayer::AttackCancel()
{
    if (actNum == 15 || actNum == 16 || actNum == 25) {
        // The box is broken: he is free, but another body's or class's swing is longer than Kite's
        // and its picture plays on until it ends or he does something.
        const bool playOn = actNum == 25 && LongStrike();
        if (actNum == 25) {
            restraintSW = 0;
        }
        else {
            restraintSW = 1;
        }

        SetActNum(0);
        SetActNumOld(playOn ? 0 : -1);
        strikeTail = playOn;
        armsEffectSW = 0;

        trajectorySW = playOn;
        moveFlag = 0;
        runFlag = 0;
    }
}

void ccPlayer::BreakSomething(ccChar* tp)
{
    SetActNum(25);
    SetActNumOld(-1);
    armsEffectSW = 0;
    restraintSW = 1;
    trajectorySW = 1;
    moveFlag = 0;
    runFlag = 0;

    strikeTail = false;
    strikeLanded = false;

    targetChar = tp;
    SetTargetDirc();

    SetArmsEffectColor(1);
}

int ccCheckGtHackAnm()
{
    return ghoFlag;
}

int ccPlayerMenuCheck()
{
    if (checkPartyAnnihilation()) {
        return 0;
    }

    if (ccSkillCheck(plw.pw) > 1) {
        return 0;
    }

    if (plw.pw->actNum == 12 || plw.pw->actNum == 13) {
        return 0;
    }

    return 1;
}
