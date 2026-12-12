#include "source/boss02.h"

#include "source/bosscam.h"
#include "source/bosseff.h"
#include "source/BreakMirror.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/effect2.h"
#include "source/eventarea.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/particle.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/skillparam.h"
#include "source/sndlib.h"
#include "source/world_man.h"

#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

#include "math.h"
#include "stdlib.h"
#include <iterator>

ccBoss02* ccBoss02::THIS;

#include <string.h>
// mmo-server (milestone 7f): a copy of the Innis the server runs (boss.cpp PC_BossFollows) makes
// no decisions; the server's actions come through ChangeAction, its place and facing through
// net_enemies.cpp, and what it decided through PC_Boss02Hint (kBossHint): its target, whether it
// is a target, and the moves this copy then shows (its magic square, skill attack, escape).
bool PC_BossFollows(ccBoss* b);
static int s_pcShow;    // the move shown: 2 the magic square, 4 the skill attack, 5 the escape
static int s_pcElement; // the magic square's element the server drew

static const char* boss02AnmTbl[15] = {
    "ANM_ex21nut0", "ANM_ex21dmg0", "ANM_ex21dmg0", "ANM_ex21nut0", "ANM_ex21nut0", 0, 0, "ANM_ex21dmg0", 0, 0, 0, 0, "ANM_ex2xnut0", 0, "ANM_ex2xdea0"
};

int Pattern[150] = { 6,   3,  25, 2,  11, 200, 7,  16,  26, 5,  1,  16, 3,  25, 27, 20, 0,  26, 13,  25, 27, 20, 0,  26, 1,  16, 8,  5,  25, 27,
                     20,  0,  26, 4,  25, 2,   11, 200, 7,  16, 26, 29, 1,  25, 27, 10, 28, 19, 26,  6,  3,  1,  16, 5,  25, 10, 17, 26, 6,  1,
                     16,  6,  25, 2,  11, 200, 7,  16,  26, 4,  25, 27, 20, 0,  26, 1,  25, 27, 10,  28, 19, 26, 6,  1,  5,  21, 13, 25, 2,  11,
                     200, 7,  16, 26, 3,  25,  27, 20,  0,  26, 1,  6,  29, 1,  16, 4,  1,  25, 27,  10, 28, 19, 26, 6,  1,  5,  25, 27, 20, 0,
                     26,  16, 3,  1,  16, 21,  3,  1,   25, 27, 10, 28, 19, 26, 6,  25, 2,  11, 400, 7,  26, 6,  5,  25, 10, 17, 26, 6,  29, 30 };

int EPITAPH_Pattern[53] = { 5,   1, 25, 27, 20, 0,  26, 5,  3, 2,  3, 16, 5, 4, 25, 27, 20, 0,   26, 3,  1,  16, 3, 1,  25, 2, 11,
                            200, 7, 16, 26, 3,  25, 27, 20, 0, 26, 2, 4,  5, 9, 25, 2,  11, 200, 7,  16, 26, 1,  4, 13, 16, 29 };

short Skill_VARIOUS_INIS[7] = { 156, 157, 158, 159, 160, 161, 162 };

short Skill_DOWNER_INIS[12] = { 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174 };

static inline void HideCommandTarget(ccBoss* bs)
{
    bs->EraseCmndTarget();
    if (ccMenu) {
        ccMenu->cursolOff = 1;
    }
}

static inline void ShowCommandTarget(ccBoss* bs)
{
    bs->EntryCmndTarget();
    if (ccMenu) {
        ccMenu->cursolOff = 0;
    }
}

inline void CopyPosOf(float* d, ccChar* c)
{
    sceVu0CopyVector(d, c->pos);
}

static void ccThBoss02Delete(void* bs)
{
    delete (ccBoss02*)bs;
}

void ccThBoss02(ccTscb* tscb)
{
    ccBoss02* bs;
    tscb->name = "BOSS02";

    bs = new ccBoss02;

    SetDeleteFunc(tscb, ccThBoss02Delete, bs);

    tscb->SetParam(1, bs);
    do {
        tscb->Breath(1);

        bs->Main();
    } while (!bs->CheckExit());

    for (tscb->param[0] = 1;;) {
        tscb->Breath(1);
    }
}

static inline void SetBlurAbgr(ccBossBlur* b, unsigned int c)
{
    b->m_abgr = c;
}

ccBoss02::ccBoss02()
{
    int i;
    int PAT_NUM;
    int Num;
    ccBoss02Slave* slv;
    ccDummyPosChunk* dmy;
    ActionStartFlg = 0.0f;
    m = 0.0f;
    PosB = 0.0f;
    PosA = 0.0f;
    cou = 0;
    DMGcou = 0;
    endFlg = 1;
    SubNO = 0;
    NO = 0;
    PFlg = 1;
    AFcou = 0;
    AFtiming = 3;
    MoveFlg = 0;
    MonsterID = 0;
    Alpha = 1.0f;
    ActionFlg = 0;
    EntryFlg = 0;
    bossCam = 0;
    EPITAPH_FLG = 0;
    ddFlg = 0;
    Escape = 0;
    PatEndFlg = 1;
    ExSpinBackFlg = 0;
    EscapeActCou = 0;

    DmgWait = 500;
    Dmgtime = 600;
    DmgCount = maxHP;
    BackStepDist = 0;
    NowMode = 0;
    LockTargetFlg = 2;

    ClearVector(InitVector);
    targetPOS = &InitVector;

    THIS = this;
    s_pcShow = 0;

    MAXRangeX = 2200.0f;
    MAXRangeY = 2200.0f;

    Num = 0;
    PAT_NUM = 150;

    PatEndMode[0] = -1;
    PatEndMode[1] = -1;
    PatEndMode[2] = -1;

    for (i = 0; i < PAT_NUM; i++) {
        if (Pattern[i] == 29) {
            PatEndMode[Num] = i;
            Num++;
        }
    }

    SetBaseParam(ccGetBossParam(1), &param);

    cheatHP = 1;

    actAnmTbl = boss02AnmTbl;

    OffExit();

    OnDraw();

    OnBodyHit();

    OnCheatHP();

    CopyPosOf(pos, (ccChar*)plw.pw);
    CopyDircOf(dirc, (ccChar*)plw.pw);
    pos[1] += 1500.0f;
    pos[2] += 20.0f;
    Hipos = pos[2];

    InitBossCamera(200.0f, 900.0f);

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(1);

    ccsc = ccStream::GetCCSAdrs("x21");

    anm = new ccAnm;
    anm->SetAnm(ccsc, "ANM_ex21nut0", 0);
    ChangeAction(0, 0, 4);

    t.color = 0x187500;

    t.colorAlpha = 30.0f;
    t.colorSpd = 0.0f;
    t.maxFrame = 80.0f;
    t.transparency = 0.5f;
    t.transSpd = -0.02f;

    InitBossEffect(30);

    InitAfterImage(anm, 40);

    InitStageEffect();

    DefaultARGB = 0x30808080;
    ExARGB = 0x60808080;

    bossBlur = &_g_bossEffManager->m_blur;
    bossBlur->Enable();
    SetBlurAbgr(bossBlur, DefaultARGB);
    bossBlur->SetScale(1.01f);
    bossBlur->SetRot(0.02f);

    ClearVector(QuakeVector);

    QuakeVector[0] = 5.0f;
    QuakeVector[1] = 5.0f;
    QuakeVector[2] = 5.0f;

    anmw = new ccAnm;
    anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);

    slaveNum[0] = 3;
    slaveCtrl[0] = new ccBoss02Slave[3];
    slv = (ccBoss02Slave*)slaveCtrl[0];

    for (i = 0; i < 3; i++) {
        slv->SetMaster(this, i);
        slv->MyNo = i;
        slv++;
    }

    dmy = (ccDummyPosChunk*)worldman->eventmap->ccs->GetChunkAdrsF("DMY_center01", 0);
    sceVu0CopyVector(vecCenter, dmy->pos);
    ccTransPosW2P(vecCenterP, vecCenter);

    bparam = BossParamOf(this);

    bdata = ccGetBossParam(1);

    ccEntryCmnd(this);
}

ccBoss02::~ccBoss02()
{
    delete clump;

    delete anm;
    delete anmw;
    delete[] (ccBoss02Slave*)slaveCtrl[0];
}

void ccBoss02::Move()
{
    float spd;
    float dt = PC_DtScale();
    sceVu0FVECTOR mv;
    if (PC_BossFollows(this)) { // (where it is comes from the server)
        moveSpd = 0.0f;
        ClearVector(moveVector);
    }
    ccTransPosW2P(posP, pos);

    if (moveSpd != 0.0f) {
        spd = moveSpd * dt;
        posP[0] += spd * sinf(moveDirc);
        posP[1] -= spd * cosf(moveDirc);
    }

    sceVu0ScaleVector(mv, moveVector, dt);
    sceVu0AddVector(posP, posP, mv);

    ccTransPosP2W(pos, posP);

    bodyHit.SetHitSW(bodyHitSW);
    if (bodyHitSW) {
        sceVu0CopyVector(bodyHit.pos, pos);
        if (bodyHit.CollisionDetection()) {
            sceVu0AddVector(pos, pos, bodyHit.offset);
            sceVu0AddVector(posP, posP, bodyHit.offset);
            sceVu0CopyVector(bodyHit.pos, pos);
            pos[2] = Hipos;
        }
    }
}

inline void SetSlaveTarget(ccBoss02Slave* s, float* p)
{
    sceVu0CopyVector(s->TargetPOS, p);
}

static inline int RandDir()
{
    return ccRand() % 4;
}

inline void SetSlaveCamera(ccBoss02Slave* s, ccBossCam* c)
{
    s->bcamera = c;
}

void ccBoss02::Action()
{
    unsigned char check = 0;
    int dirCou;
    ccBoss02Slave* slv;
    sceVu0FVECTOR tempPos;
    float Z;
    switch (actNum) {
    case 1:

        switch (actProccess) {
        case 0:
            dirCou = RandDir();
            ccSeOn3DNote(195, pos, dirCou + 63);
            actProccess++;
            break;
        }

        if (anmStatus) {
            if (EPITAPH_FLG == 0) {
                ChangeAction(0, 0, 4);
            }
            if (EPITAPH_FLG == 1) {
                ChangeAction(12, 0, 4);
            }
        }

        SpdDown(0.0f, 5.0f);
        return;
    case 2:

        switch (actProccess) {
        case 0:
            dirCou = RandDir();
            ccSeOn3DNote(195, pos, dirCou + 67);
            ++actProccess;
            break;
        }

        if (anmStatus) {
            if (EPITAPH_FLG == 0) {
                ChangeAction(0, 0, 4);
            }
            if (EPITAPH_FLG == 1) {
                ChangeAction(12, 0, 4);
            }
        }

        SpdDown(0.0f, 5.0f);
        return;
    case 7:

        switch (actProccess) {
        case 0:
            anm->frameSpd = 0xF00;
            actProccess++;
            SetBlurAbgr(bossBlur, ExARGB);
            return;
        case 1:

            if (actCount++ < 121) {
                if (anmStatus) {
                    {
                        const char* anmName = actAnmTbl[actNum];
                        anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmName, 0), 0);
                    }
                    dirCou = RandDir();
                    ccSeOn3DNote(195, pos, dirCou + 67);
                }

                break;
            }
            SetBlurAbgr(bossBlur, DefaultARGB);
            anm->frameSpd = 256;
            actProccess++;
            ChangeAction(0, 0, 4);

            return;
        }
        break;
    case 3:

        SpdDown(0.0f, 5.0f);

        switch (actProccess) {
        case 0:

            Rotate = 0.1f;
            Dircsub = dirc[2];
            SubHi = pos[2];

            flg = -1;
            temphi = 0;
            moveDirc = 0.0f;
            ccSetDirc(&dirc[2], targetDirc, 256);
            EraseCmndTarget();

            actProccess++;
            return;
        case 1:

            if (temphi < 25) {
                moveVector[2] = 50.0f;
                ++temphi;
                Rotate += 0.6f;
                dirc[2] = Dircsub + Rotate;

                if (Rotate > 3.14) {
                    flg = 1;
                    temphi++;
                    Rotate = -3.14f;
                    return;
                }
            }
            else {
                ccSeOn3D(224, pos);
                actProccess = 2;

                return;
            }
            break;
        case 2:
            AllAttack();

            return;
        }
        break;
    case 4:
        SetCameraEyes();
        switch (actProccess) {
        case 0:
            SpdDown(0.0f, 5.0f);
            LockPlayer(0);
            break;
        }

        break;
    case 5:

        SetCameraEyes();
        SpdDown(0.0f, 5.0f);

        switch (actProccess) {
        case 0:

            LockPlayer(0);
            SetForbid(1, ccMenu);

            slv = (ccBoss02Slave*)slaveCtrl[0];
            slv->EnemyAttackStream(MonsterID);

            actProccess = 1;
            return;
        case 1:

            if (ccMenu->CheckMenuType() == -1) {
                actProccess = 5;

                ClearVector(ZoomVec);
                ClearVector(tempPos);
                sceVu0UnitMatrix(CamMat);

                bossCam->SetMode(5, 0.0f, 0, 0);
                Z = ccGetDirc(targetPos, pos);
                sceVu0RotMatrixZ(CamMat, CamMat, Z);

                ZoomVec[1] += 1500.0f;
                ZoomVec[2] += 350.0f;
                sceVu0ApplyMatrix(tempPos, CamMat, ZoomVec);
                sceVu0AddVector(tempPos, targetPos, tempPos);
                bossCam->SetFreeCamPosView(tempPos, pos);

                return;
            }
            break;
        case 5:

            slv = (ccBoss02Slave*)slaveCtrl[0];

            for (int i = 0; i < 3; i++) {
                slv->EndFlg = 0;
                slv->SetMonster(MonsterID);
                SetSlaveTarget(slv, *targetPOS);
                SetSlaveCamera(slv, bossCam);
                EntrySlave(0, 1);
                ++slv;
            }

            ++actProccess;
            [[fallthrough]];
        case 6:

            slv = (ccBoss02Slave*)slaveCtrl[0];
            for (int i = 0; i < 3; i++) {
                if (!slv->GetEndFlg()) {
                    break;
                }
                if (i == 2 && slv->GetEndFlg() == 1) {
                    check = 1;
                }
                slv++;
            }

            if (check) {
                UnlockPlayer();
                bossCam->SetMode(6, 0.0f, 0, 0);

                actProccess = 0;
                cou = 0;
                endFlg = 0;
                ActionStartFlg = 1.0f;
                ExSpinBackFlg = 0;

                ++MonsterID;
                if (MonsterID == 3) {
                    MonsterID = 0;
                }

                ChangeAction(0, 1, 4);
                if (PC_BossFollows(this)) {
                    actProccess = 99; // (its next action is the server's: no second summoning)
                }
                if (_g_bossEffManager) {
                    _g_bossEffManager->OffCinemaMode();
                }
            }
        }
        break;
    case 6:
        SetCameraEyes();
        if (PC_BossFollows(this)) {
            break; // (its drain's scene and the drain come from the server: kBossDrain, affect 13)
        }
        switch (actProccess) {
        case 0:
            if (ccCheckTarget(targetChar)) {
                int pn = ccPartyManager.CheckMemberID(targetChar->base->id);
                ccMenu->RequestStreamMenu(42, 1 << pn);
                actProccess = 1;
                return;
            }

            actProccess = 5;

            return;
        case 1:

            if (ccMenu->CheckMenuType() == -1) {
                ExSpinBackFlg = 0;

                targetChar->EntryAffect(this, 13, 0, 0, 0);
                ChangeAction(0, 1, 4);
                UnlockPlayer();

                return;
            }
            break;
        case 5:
            ExSpinBackFlg = 0;
            UnlockPlayer();
            ChangeAction(0, 1, 4);

            return;
        }
        break;
    case 11:

        cheatHP = 0;

        anm->SetAnm(ccsc, "ANM_ex2xnut0", 0);

        ChangeAction(12, 3, 4);
        ResetData();
        NO = -1;
        return;
    case 13:

        SpdDown(0.0f, 5.0f);

        switch (actProccess) {
        case 0:

            Rotate = 0.1f;
            Dircsub = dirc[2];
            SubHi = pos[2];

            flg = -1;
            temphi = 0;
            moveDirc = 0.0f;
            ccSetDirc(&dirc[2], targetDirc, 256);
            EraseCmndTarget();

            actProccess++;
            return;
        case 1:

            if (temphi < 25) {
                moveVector[2] = 50.0f;
                temphi++;
                Rotate += 0.6f;
                dirc[2] = Dircsub + Rotate;

                if (Rotate > 3.14) {
                    flg = 1;
                    temphi++;
                    Rotate = -3.14f;
                    return;
                }
            }
            else {
                AllAttack();

                return;
            }
            break;
        }
        break;
    case 14:
        switch (actProccess) {
        case 0:
            OffBodyHit();

            ccDeleteCmnd(this);

            moveSpd = 0.0f;
            ClearVector(moveVector);

            Alpha = 1.0f;

            DeadEff = BeginDeadEffect(3500.0f, 100.0f);

            actProccess++;
            return;
        case 1:

            if (!DeadEff->m_bEnabled) {
                actProccess++;

                return;
            }
            break;
        case 2:

            if (actCount++ == 30) {
                OnExit();

                return;
            }
        }
        break;
    case 0:
    case 8:
    case 12:
        break;
    default:
        ChangeAction(0, 0, 4);
        break;
    }
}

void ccBoss02::Main()
{
    ccChar* ch;
    int i;
    if (exit) {
        return;
    }

    if (PC_IsFixedTick()) {
        PcFixedDtScope fixed;
        CalcReal(0);

        CalcTargetInfo();

        ccTransPosW2P(centerPosP, centerPos);
        centerDist = ccGetDist(posP, centerPosP);
        centerDirc = ccGetDirc(posP, centerPosP);

        if (stop) {
            stopCount++;
            if (stopCount > 60) {
                stopCount = 0;
                stop = 0;
            }
            moveSpd = 0.0f;
        }
        else {
            stopCount = 0;
        }

        Think();

        Action();
        PcLogBoss();

        Move();

        if (lockPlayer) {
            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch)) {
                    ch->EntryAffect(this, 5, 0x7FFF, 0, 0);
                }
            }

            if ((bReserveForbidMenu == 1 ? 1 : 0) && !ccMenu->forbid && ccMenu->CheckMenuType() == -1) {
                ccMenu->SetMenuForbid(1);
                if (bReserveForbidChatExcept) {
                    ccMenu->forbidChatExcept = 1;
                }
                bReserveForbidMenu = 0;
                bReserveForbidChatExcept = 0;
            }
        }

        else if ((bReserveForbidMenu == -1 ? 1 : 0) && ccMenu->CheckMenuType() == -1) {
            ccMenu->forbid = 0;
            ccMenu->forbidChatExcept = 0;
            bReserveForbidMenu = 0;
            bReserveForbidChatExcept = 0;
        }
    }
    else {
        PcRedrawThink();
    }

    if (bossCam && bossCamSW) {
        bossCam->CamMain();
    }
    if (stageSW) {
        DrawStageEffect();
    }

    if (drawSW) {
        anmStatus = anm->AnimateForward();

        setTransparency = transparency = Alpha;

        anm->SetMatrix_PosRotZYX(pos, dirc);
        Draw();

        DrawAfterImages();

        DrawBossEffect();
    }

    Slave();
    if (PC_IsFixedTick()) {
        condition.hold = 0;
    }
}

void ccBoss02::Affect()
{
    short hp, mhp, p0, skillID;
    int skillType;

    if (affectType != 21) {
        if (actForbid == 2) {
            return;
        }

        if (lockPlayer) {
            return;
        }
    }

    hp = HP;
    mhp = GetMaxHP();
    p0 = GetAffectParam(0);

    switch (affectType) {
    case 1:
    case 3:

        if (!checkPartyAnnihilation() && !compulsionGameOver) {
            ccEntryFlyFontNew(2, p0, pos, this);

            if (p0 >= 0) {
                ccHitMarkDisp(this, GetAffectPerson());

                if (cheatHP) {
                    hp -= p0 / 10;
                    if (hp < mhp / 2) {
                        hp = mhp / 2;
                    }
                }
                else {
                    hp -= p0;
                }
                if (hp <= 0) {
                    hp = 0;

                    ccClearSpcCondition();

                    ClearCondition();

                    ChangeAction(14, 2, 4);
                }
                else if (affectType == 1) {
                    ChangeAction((unsigned char)((ccSys->count & 1) ? 1 : 2), 0, 4);
                }

                HP = hp;
            }

            skillID = affectParam[1];
            skillType = ccSkillCheckType(skillID);

            if (skillType == 1) {
                effResistantShield(this, 1, -1);

                return;
            }
        }
        break;
    case 7:
    case 9:

        ccEntryFlyFontNew(20, p0, pos, this);

        hp += p0;
        if (hp > mhp) {
            hp = mhp;
        }

        HP = hp;
        break;
    case 13:

        ChangeAction(11, 2, 4);

        affectType = 0;
        break;
    case 21:

        HP = mhp / 10;
        maxHP = mhp / 10;
        ((ccBossParam*)personality)->SetPP(-1);
        ((ccBossParam*)personality)->PPcount = 0;

        break;
    case 5:

        stop = 1;
        break;
    case 6:

        stop = 0;
        break;
    case 2:
    case 4:
    case 8:
    case 10:
    case 20:
    case 0:
        break;
    }
}

// SwitchActionPattern's first ticks: the field's particles (the copy's too).
static void StartInisField(ccBoss02* bs)
{
    if (bs->ddFlg == 0 || bs->ddFlg == 1) {
        int first = bs->ddFlg == 0;
        ccParticleGenerator* gp;
        sceVu0FVECTOR tempoff;
        tempoff[0] = 0.0f;
        tempoff[1] = 0.0f;
        tempoff[2] = 200.0f;
        tempoff[3] = 1.0f;
        gp = new ccParticleGenerator(&InisFieldGenerator[first ? 2 : 0], &InisFieldForceField[0], &InisFieldForceField[1], 0, 0);
        sceVu0CopyVector(gp->pos, tempoff);
        startParticleGenerator(gp);
        gp = new ccParticleGenerator(&InisFieldGenerator[first ? 3 : 1], &InisFieldForceField[0], &InisFieldForceField[2], 0, 0);
        sceVu0CopyVector(gp->pos, tempoff);
        startParticleGenerator(gp);
        bs->ddFlg = first ? 1 : -1;
    }
}

void PC_Boss02Hint(ccTscb* t, int kind, int a)
{
    if (!t || !t->name || strcmp(t->name, "BOSS02") != 0 || t->param[0] || !t->param[1]) {
        return;
    }
    ccBoss02* bs = t->GetPointer<ccBoss02>(1);
    switch (kind) {
    case 1: // its target (net_enemies.cpp set targetChar)
        bs->targetPOS = bs->targetChar ? &bs->targetChar->pos : &bs->InitVector;
        break;
    case 2: // its magic square, with this element
        s_pcElement = a;
        bs->cou = 0;
        s_pcShow = 2;
        break;
    case 3: // the monster it summons next
        bs->MonsterID = a;
        break;
    case 4: // its skill attack, with this spell
        bs->SkillID = a;
        bs->cou = 0;
        s_pcShow = 4;
        break;
    case 5: // its escape
        bs->EscapeActCou = 0;
        bs->ExSpinBackFlg = a;
        s_pcShow = 5;
        break;
    case 6: // a target or not
        if (a) {
            bs->OnBodyHit();
            ShowCommandTarget(bs);
        }
        else {
            HideCommandTarget(bs);
        }
        break;
    }
}

void ccBoss02::Think()
{
    if (PC_BossFollows(this)) {
        if (actNum == 0 || actNum == 12) {
            StartInisField(this);
        }
        switch (s_pcShow) {
        case 2:
            MagicSquare();
            break;
        case 4:
            SkillAttack();
            break;
        case 5:
            Pattern10();
            if (EscapeActCou == 0) {
                s_pcShow = 0;
            }
            return;
        default:
            return;
        }
        if (cou == 0) {
            s_pcShow = 0;
        }
        return;
    }
    AFcou++;
    if (AFcou > AFtiming) {
        AFcou = 0;
    }

    DmgCheckCount();

    switch (actNum) {
    case 0:

        if (!ExSpinBackFlg) {
            if (endFlg == 0 && ActionStartFlg == 1.0f) {
                ActionEnd();
            }

            if (endFlg == 1 && ActionStartFlg == 0.0f) {
                ActionDecision();
            }
        }

        if (ccCheckTarget(targetChar)) {
            if (ActionStartFlg) {
                if (condition.hold == 0 || ExSpinBackFlg || Escape) {
                    SwitchActionPattern(MoveFlg);
                    return;
                }
                moveSpd = 0.0f;

                return;
            }
        }
        else {
            SetCameraEyes();
            targetChar = RndTarget();
            if (targetChar) {
                moveDirc = targetDirc;
            }
            if (targetChar) {
                PosA = targetDist;

                return;
            }
        }
        break;
    case 1:
        ParticularCount();
        return;

    case 2:
        ParticularCount();
        return;
    case 11:

        EPITAPH_FLG = 1;
        NowMode = 3;
        return;
    case 12:

        if (!ExSpinBackFlg) {
            if (endFlg == 0 && ActionStartFlg == 1.0f) {
                ActionEnd();
            }

            if (endFlg == 1 && ActionStartFlg == 0.0f) {
                ActionDecision();
            }
        }

        if (ccCheckTarget(targetChar)) {
            if (ActionStartFlg) {
                if (condition.hold == 0 || ExSpinBackFlg || Escape) {
                    SwitchActionPattern(MoveFlg);
                    return;
                }
                moveSpd = 0.0f;

                return;
            }
        }
        else {
            SetCameraEyes();
            targetChar = RndTarget();
            if (targetChar) {
                moveDirc = targetDirc;
            }
            if (targetChar) {
                PosA = targetDist;

                return;
            }
        }
        break;
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 13:
    case 14:
        break;
    default:

        ChangeAction(0, 0, 4);
        break;
    }
}

void ccBoss02::ResetData()
{
    if (!lockPlayer) {
        if (m_bEraseTarget) {
            OnBodyHit();
            ShowCommandTarget(this);
            EntryFlg = 0;
        }
    }

    ActionFlg = 0;
    ActionStartFlg = 1.0f;
    cou = 0;
    moveSpd = 0.0f;
    endFlg = 0;
    PFlg = 1;
    EnyFlg = 1;
    Enyint = 0;
    Enyfloat = 0.0f;
    BackStepDist = 0;
    SpdUp(0.0f, 5.0f);
    DmgCount = HP;
    ExSpinBackFlg = 0;
    EscapeActCou = 0;
}

void ccBoss02::ActionDecision()
{
    ExSpinBackFlg = 0;

    if (EPITAPH_FLG == 0) {
        if (bparam->PPcount == 0 && 0.2 * bdata->maxPP >= bparam->PP) {
            if (NowMode != 0) {
                NO = -1;
                NowMode = 0;
            }
        }

        else if (bparam->PPcount == 0 && 0.7 * bdata->maxPP >= bparam->PP) {
            if (NowMode != 1) {
                NO = PatEndMode[0] + 1;
                NowMode = 1;
            }
        }

        else if (NowMode != 2) {
            NO = PatEndMode[1] + 1;
            NowMode = 2;
        }
    }

    switch (EPITAPH_FLG) {
    case 0:
        if (MoveFlg == 0) {
            MoveFlg = Pattern[NO];
        }
        break;
    case 1:

        if (MoveFlg == 0) {
            MoveFlg = EPITAPH_Pattern[NO];
        }
        break;
    }

    if (MoveFlg == 7) {
        cou = 20;
    }

    if (LockTargetFlg == 2) {
        targetChar = RndTarget();
        if (targetChar) {
            moveDirc = targetDirc;
        }
        if (targetChar) {
            PosA = targetDist;
        }
    }

    else if (LockTargetFlg == 0) {
        targetChar = RndTarget();
        if (targetChar) {
            moveDirc = targetDirc;
        }
        if (targetChar) {
            PosA = targetDist;
        }
        LockTargetFlg = 1;
    }
    else if (LockTargetFlg == 1 || LockTargetFlg == 3) {
        if (!ccCheckTarget(targetChar)) {
            targetChar = RndTarget();
            if (targetChar) {
                moveDirc = targetDirc;
            }
            if (targetChar) {
                PosA = targetDist;
            }

            LockTargetFlg = 3;
        }
        else if (LockTargetFlg == 3) {
            LockTargetFlg = 1;
        }
    }

    cou = 0;
    SubNO = 0;
    ActionStartFlg = 1.0f;

    if (targetChar) {
        targetPOS = &targetChar->pos;
    }
    else {
        endFlg = 0;
        ActionStartFlg = 1.0f;
    }

    if (Escape) {
        Escape = 0;
    }
}

void ccBoss02::ActionEnd()
{
    if (targetChar) {
        NO++;
    }

    endFlg = 1;
    ActionStartFlg = 0.0f;
    if (SubNO == 0) {
        MoveFlg = 0;
    }
}

void ccBoss02::SwitchActionPattern(int pattern)
{
    SetCameraEyes();

    if (ddFlg == 0) {
        ccParticleGenerator* gp;
        sceVu0FVECTOR tempoff;

        tempoff[0] = 0.0f;
        tempoff[1] = 0.0f;
        tempoff[2] = 200.0f;
        tempoff[3] = 1.0f;

        gp = new ccParticleGenerator(&InisFieldGenerator[2], &InisFieldForceField[0], &InisFieldForceField[1], 0, 0);

        sceVu0CopyVector(gp->pos, tempoff);

        startParticleGenerator(gp);

        gp = new ccParticleGenerator(&InisFieldGenerator[3], &InisFieldForceField[0], &InisFieldForceField[2], 0, 0);
        sceVu0CopyVector(gp->pos, tempoff);

        startParticleGenerator(gp);

        ddFlg = 1;
    }
    if (ddFlg == 1) {
        ccParticleGenerator* gp;
        sceVu0FVECTOR tempoff;

        tempoff[0] = 0.0f;
        tempoff[1] = 0.0f;
        tempoff[2] = 200.0f;
        tempoff[3] = 1.0f;

        gp = new ccParticleGenerator(&InisFieldGenerator[0], &InisFieldForceField[0], &InisFieldForceField[1], 0, 0);

        sceVu0CopyVector(gp->pos, tempoff);

        startParticleGenerator(gp);

        gp = new ccParticleGenerator(&InisFieldGenerator[1], &InisFieldForceField[0], &InisFieldForceField[2], 0, 0);
        sceVu0CopyVector(gp->pos, tempoff);

        startParticleGenerator(gp);

        ddFlg = -1;
    }

    switch (pattern) {
    case 1:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }

        if (AFcou == AFtiming) {
            EntryAfterImage(&t);
        }
        Pattern01();
        break;
    case 2:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }

        if (AFcou == AFtiming) {
            EntryAfterImage(&t);
        }
        Pattern06();
        break;
    case 3:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }

        if (AFcou == AFtiming) {
            EntryAfterImage(&t);
        }
        Pattern02();

        break;
    case 7:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }

        if (AFcou == AFtiming) {
            EntryAfterImage(&t);
        }

        Pattern07();
        break;
    case 13:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        if (AFcou == AFtiming) {
            EntryAfterImage(&t);
        }

        Pattern08();
        break;
    case 8:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        if (AFcou == 1) {
            EntryAfterImage(&t);
        }

        Pattern05(0x898);

        break;
    case 9:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }

        Pattern05(0x1F4);

        break;
    case 10:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        if (AFcou == 1) {
            EntryAfterImage(&t);
        }

        Pattern11(0x898);

        break;
    case 11:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        if (BackStepDist == 0) {
            NO += 1;
            BackStepDist = Pattern[NO];
            if (BackStepDist <= 0) {
                BackStepDist = 1;
            }
        }
        Pattern05(BackStepDist);
        break;
    case 4:

        Pattern03(0xC8);
        break;
    case 5:

        Pattern03(0x64);
        break;
    case 6:

        Pattern03(0x14);
        break;
    case 22:

        Checkstate();
        break;
    case 16:

        if (EPITAPH_FLG == 0) {
            ChangeAction(3, 1, 4);
        }
        if (EPITAPH_FLG == 1) {
            ChangeAction(0xD, 3, 4);
        }

        ccSeOn3D(0xDF, pos);
        ExSpinBackFlg = 0;
        endFlg = 0;
        ActionStartFlg = 1.0f;
        break;
    case 17:

        MirrorPros = 0;
        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        EnemyAttack();

        break;
    case 19:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        MagicSquare();
        break;
    case 20:

        SkillAttack();
        break;
    case 21:

        DataDrainAtk();
        break;
    case 25:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        Escape = 1;
        LockTarget();
        break;
    case 26:

        UnLockTarget();
        if (EntryFlg != -1) {
            EntryFlg = 1;
        }

        break;
    case 27:

        Escape = 1;
        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        bossBlur->SetAbgr(ExARGB);
        LockPlayer(0);
        ResetData();
        break;
    case 28:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        bossBlur->SetAbgr(DefaultARGB);
        ResetData();
        UnlockPlayer();
        break;
    case 29:

        switch (NowMode) {
        case 0:

            NO = -1;
            break;
        case 1:

            NO = PatEndMode[0] + 1;
            break;
        case 2:

            NO = PatEndMode[1] + 1;
            break;
        case 3:

            NO = -1;
            break;
        }

        endFlg = 0;
        ActionStartFlg = 1.0f;
        PatEndFlg = 1;
        ExSpinBackFlg = 0;
        break;
    case 14:

        Pattern10();
        break;
    case 15:

        ExSpinBackFlg = 1;

        Pattern10();

        break;
    default:

        if (EntryFlg != -1) {
            EntryFlg = 1;
        }
        endFlg = 0;
        ActionStartFlg = 1.0f;
        ExSpinBackFlg = 0;
        PatEndFlg = 1;
        break;
    }

    if (EntryFlg == 1) {
        EraseCmndTarget();
        EntryFlg = -1;
    }
}

void ccBoss02::Pattern01()
{
    moveDirc = targetDirc;
    PosB = (PosA - PosB) / 8.0f;
    SpdUp(PosB, 5.0f);

    if (targetDist <= 500.0f) {
        ResetData();
    }
}

void ccBoss02::Pattern02()
{
    sceVu0FVECTOR tp;
    unsigned char Rand;
    float dd;
    if (PFlg) {
        pDist = targetDist;

        PFlg = 0;

        Rand = ccRand() % 2 != 0;
        cameraGetRot(tp, camID);

        dd = tp[2];
        if (Rand == 1) {
            moveDirc = dd - 1.0471976f;
        }
        else {
            moveDirc = 1.0471976f + dd;
        }
    }

    SpdUp(150.0f, 5.0f);

    if (CheckRange(pos) == 1) {
        ResetData();

        SubNO = NO;
        MoveFlg = 14;
        Enyint = 0;

        return;
    }

    if (900.0f + pDist < targetDist) {
        ResetData();
    }
}

void ccBoss02::Pattern03(int time)
{
    cou++;
    if (m_bEraseTarget) {
        OnBodyHit();
        ShowCommandTarget(this);
        EntryFlg = 0;
    }

    if (cou > time) {
        ResetData();
    }
}

void ccBoss02::Pattern05(int dist)
{
    sceVu0FVECTOR tp;
    float dd;

    if (PFlg) {
        pDist = targetDist;

        PFlg = 0;

        cameraGetRot(tp, camID);

        dd = tp[2];
        if (ActionFlg == 0) {
            moveDirc = dd;
        }
        else {
            moveDirc = 3.1415927f + dd;
        }

        if (!(moveDirc <= 3.1415927f)) {
            moveDirc -= 6.2831855f;
        }
        if (moveDirc < -3.1415927f) {
            moveDirc += 6.2831855f;
        }
    }

    SpdUp(200.0f, 30.0f);

    if (CheckRange(pos) == 1) {
        ResetData();
        SubNO = NO;

        MoveFlg = 14;
        Enyint = 0;
        return;
    }

    if (pDist + dist < targetDist) {
        ResetData();
    }
}

void ccBoss02::Pattern06()
{
    moveDirc = targetDirc;
    if (targetDist <= 500.0f) {
        ResetData();
    }
    else if (Enyint < 20) {
        SpdUp(150.0f, 50.0f);
        Enyint++;
    }
    else if (targetDist < 900.0f) {
        SpdUp(100.0f, 50.0f);
        Enyint = 30;
    }
}

void ccBoss02::Pattern07()
{
    sceVu0FMATRIX Mat;
    sceVu0FVECTOR Test;
    sceVu0FVECTOR sub;
    float RotPoint;
    ClearVector(Test);
    ClearVector(sub);

    sceVu0UnitMatrix(Mat);

    RotPoint = 18.0f;

    if (EnyFlg) {
        moveSpd = 0.0f;
        moveDirc = 0.0f;
        Rot = 0.0f;
        SubRot = 0.0f;
        Enyint = ccRand() % 2;
        Enyint = abs(Enyint);
        EnyFlg = 0;

        ClearVector(SubVec);
        ClearVector(RotVec);
        sceVu0CopyVector(RotVec, pos);
        if (targetChar) {
            sceVu0CopyVector(SubVec, targetChar->pos);
        }
    }

    if (Enyint == 1) {
        Rot += static_cast<float>(3.1415927f / RotPoint);
    }
    else {
        Rot -= static_cast<float>(3.1415927f / RotPoint);
    }

    SubRot += static_cast<float>(3.1415927f / RotPoint);

    if (!(Rot <= 3.1415927f)) {
        Rot -= 6.2831855f;
    }
    if (Rot < -3.1415927f) {
        Rot += 6.2831855f;
    }

    if (6.2831855f - static_cast<float>(3.1415927f / RotPoint) < SubRot) {
        ResetData();
    }

    sceVu0SubVector(sub, RotVec, SubVec);
    sceVu0RotMatrixZ(Mat, Mat, Rot);
    sceVu0ApplyMatrix(Test, Mat, sub);
    sceVu0AddVector(pos, Test, SubVec);
}

void ccBoss02::Pattern08()
{
    sceVu0FVECTOR tp;
    int SwitchFlg;

    if (cou == 0) {
        if (CheckRange(pos) == 1) {
            ActionFlg = 1;
        }
    }

    SpdUp(150.0f, 150.0f);

    if (cou > 30) {
        ResetData();
        return;
    }

    if (cou % 10 == 0) {
        ccSeOn3DNote(57, pos, 55);

        cameraGetRot(tp, camID);

        if (EnyFlg) {
            moveDirc = 1.0471976f + tp[2];
            EnyFlg = 0;
        }
        else {
            moveDirc = tp[2] - 1.0471976f;
            EnyFlg = 1;
        }

        if (ActionFlg == 1) {
            moveDirc += 3.1415927f;
        }

        if (!(moveDirc <= 3.1415927f)) {
            moveDirc -= 6.2831855f;
        }
        if (moveDirc < -3.1415927f) {
            moveDirc += 6.2831855f;
        }
    }

    cou++;

    if (ActionFlg == 0 && CheckRange(pos) == 1) {
        ResetData();

        SwitchFlg = ccRandF(1.5f);
        if (SwitchFlg < 0) {
            SubNO = NO;
            MoveFlg = 14;
            Enyint = 0;
        }
    }
}

void ccBoss02::Pattern10()
{
    ccParticleGenerator* gp;
    sceVu0FMATRIX Mat;
    sceVu0FVECTOR Test;
    sceVu0FVECTOR sub;
    int WaitCount;
    float RotPoint;
    float APoint;

    ClearVector(Test);
    ClearVector(sub);

    sceVu0UnitMatrix(Mat);

    WaitCount = 40;

    RotPoint = 8.0f;
    APoint = 0.02f;
    switch (EscapeActCou) {
    case 0:

        moveSpd = 0.0f;
        moveDirc = 0.0f;
        Rot = dirc[2];
        SubRot = 0.0f;
        EnyFlg = 0;
        Alpha = 1.0f;
        EscapeActCou = 1;

        ClearVector(SubVec);
        ClearVector(RotVec);
        sceVu0CopyVector(RotVec, pos);

        if (ExSpinBackFlg == 0) {
            OnBodyHit();

            ShowCommandTarget(this);
            cou = 0;
        }
        else {
            cou = WaitCount;
            HideCommandTarget(this);
        }
        break;
    case 1:

        cou++;

        if (cou >= WaitCount) {
            EscapeActCou = 2;

            gp = new ccParticleGenerator(&TornadoGenerator, &TornadoForceField[0], &TornadoForceField[1], &TornadoForceField[2], 0);
            sceVu0CopyVector(gp->pos, RotVec);
            if (gp) {
                gp->distSW = 0;
            }
            startParticleGenerator(gp);

            EraseCmndTarget();
        }

        SetCameraEyes();

        break;
    case 2:

        RotPoint = 3.1415927f / RotPoint;
        Rot += RotPoint;

        if (!(Rot <= 3.1415927f)) {
            Rot -= 6.2831855f;
            ccSeOn3DNote(169, pos, 52);
        }
        if (Rot < -3.1415927f) {
            Rot += 6.2831855f;
        }

        dirc[2] = Rot;

        Alpha -= APoint;

        if (!(0.0f <= Alpha)) {
            Alpha = 0.0f;
            EscapeActCou = 3;

            sub[0] = 1100.0f;
            sceVu0RotMatrixZ(Mat, Mat, ccRandF(3.1415927f));
            sceVu0ApplyMatrix(Test, Mat, sub);
            if (!PC_BossFollows(this)) // (where it comes back is the server's)
            {
                sceVu0AddVector(pos, Test, SubVec);
                pos[2] = Hipos;
            }
        }

        break;
    case 3:

        Alpha += APoint;
        RotPoint = 3.1415927f / RotPoint;
        Rot += RotPoint;

        if (!(Rot <= 3.1415927f)) {
            Rot -= 6.2831855f;
            ccSeOn3DNote(169, pos, 48);
        }
        if (Rot < -3.1415927f) {
            Rot += 6.2831855f;
        }

        dirc[2] = Rot;

        if (1.0 < (double)Alpha) {
            Alpha = 1.0f;
            EscapeActCou = 4;
            cou = WaitCount - 10;
            OnBodyHit();
            ShowCommandTarget(this);
        }
        break;
    case 4:

        cou++;
        SetCameraEyes();

        if (cou >= WaitCount) {
            EscapeActCou = 5;
        }
        break;
    case 5:

        if (ExSpinBackFlg == 0) {
            NO--;
        }

        ResetData();

        MoveFlg = 0;
        break;
    default:

        EscapeActCou = 0;
        break;
    }

    if (!(Alpha < 1.0f)) {
        Alpha = 1.0f;
    }
    if (Alpha <= 0.0f) {
        Alpha = 0.0f;
    }
}

void ccBoss02::Pattern11(int dist)
{
    sceVu0FVECTOR tp;
    float dd;

    if (cou == 0) {
        if (CheckRange(pos) == 1) {
            ActionFlg = 1;
            Enyint = 35;
        }
        cou++;

        if (dist < targetDist) {
            ResetData();
            return;
        }
    }

    if (PFlg) {
        pDist = targetDist;

        PFlg = 0;

        cameraGetRot(tp, camID);

        dd = tp[2];
        if (ActionFlg == 0) {
            moveDirc = dd;
        }
        else {
            moveDirc = 3.1415927f + dd;
        }

        if (!(moveDirc <= 3.1415927f)) {
            moveDirc -= 6.2831855f;
        }
        if (moveDirc < -3.1415927f) {
            moveDirc += 6.2831855f;
        }
    }

    CharALLHold();

    if (dist < targetDist) {
        if (!bossCam->CheckMoveCamera()) {
            ResetData();
            return;
        }
        moveSpd = 0.0f;
        return;
    }
    SpdUp(250.0f, 5.0f);
}

static inline float AddF(float a, float b)
{
    return a + b;
}

void ccBoss02::SkillAttack()
{
    int Skilltype;
    ccParticleGenerator* gp;
    sceVu0FVECTOR tempPos;
    sceVu0FVECTOR tempView;
    float Z;
    if (ccCheckTarget(targetChar) == 0) {
        UnlockPlayer();
        ResetData();
        ShowCommandTarget(this);
        return;
    }
    if (cou++ == 90) {
        if (_g_bossEffManager) {
            _g_bossEffManager->OffCinemaMode();
        }
        SetBlurAbgr(bossBlur, DefaultARGB);
        bossCam->SetMode(6, 0.0f, 0, 0);
        bossCam->Xrot = 0.0f;
        UnlockPlayer();
        ResetData();
        ShowCommandTarget(this);
    }
    else if (cou == 60) {
        if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
        ccItemSkillRequest(this, targetChar, SkillID, 0);
    }
    else if (cou == 30) {
        ClearVector(ZoomVec);

        ZoomVec[2] += 250.0f;
        sceVu0AddVector(ZoomVec, ZoomVec, targetPos);
        gp = new ccParticleGenerator(&InisFieldGenerator[4], &InisFieldForceField[3], &InisFieldForceField[1], 0, 0);
        sceVu0CopyVector(gp->pos, ZoomVec);
        if (gp) {
            gp->distSW = 0;
        }
        startParticleGenerator(gp);
        ccSeOn3D(225, targetPos);
        ccSeOn3D(225, targetPos);
        ccSeOn3D(257, targetPos);
    }
    else if (cou == 1) {
        LockPlayer(0);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(70);
        }

        ClearVector(ZoomVec);
        ClearVector(ZoomView);
        sceVu0UnitMatrix(CamMat);
        cameraGetPos(CamPos, 2);
        cameraGetView(CamView, 2);

        Z = ccGetDirc(targetPos, pos);
        sceVu0RotMatrixZ(CamMat, CamMat, Z);
        bossCam->SetMode(5, 0.0f, 0, 0);

        ZoomVec[1] += 800.0f;
        ZoomVec[2] += 50.0f;
        // Retail sets only the height

        tempView[2] = 250.0f;
        sceVu0AddVector(tempView, tempView, pos);
        sceVu0ApplyMatrix(tempPos, CamMat, ZoomVec);
        sceVu0AddVector(tempPos, targetPos, tempPos);
        bossCam->SetFreeCamPosView(tempPos, tempView);

        HideCommandTarget(this);

        if (PC_BossFollows(this)) {
            return; // (its spell is the server's: PC_Boss02Hint)
        }
        switch (EPITAPH_FLG) {
        case 0:
            NO++;
            Skilltype = Pattern[NO];
            SkillID = GetRndSkill_INIS(Skilltype);
            return;
        case 1:

            NO++;
            Skilltype = EPITAPH_Pattern[NO];
            SkillID = GetRndSkill_INIS(Skilltype);

            return;
        }
    }
    else {
        bossCam->Xrot = AddF(0.01f, bossCam->Xrot);
    }
}

void ccBoss02::DataDrainAtk()
{
    LockPlayer(0);
    ChangeAction(6, 0, 4);
    ResetData();
}

int ccBoss02::GetRndSkill_INIS(int atb)
{
    int NUM = 1;

    switch (atb) {
    case 0:
        NUM = Skill_VARIOUS_INIS[abs(ccRand() % 7)];
        break;

    case 1:
        NUM = Skill_DOWNER_INIS[abs(ccRand() % 12)];
        break;
    }

    return NUM;
}

void ccBoss02::Checkstate()
{
    if (!(targetDist <= 500.0f)) {
        NO -= 2;
    }
    ResetData();
}

unsigned char ccBoss02::CheckRange(float* pos)
{
    unsigned char PosFlg = 0;
    float PX, PY, MaxX, MaxY;

    PX = fabs((double)pos[0]);
    PY = fabs((double)pos[1]);

    MaxX = (double)MAXRangeX + fabs((double)vecCenter[0]);
    MaxY = (double)MAXRangeY + fabs((double)vecCenter[1]);

    if (!(PX <= MaxX) || !(PY <= MaxY)) {
        PosFlg = 1;
    }

    return PosFlg;
}

ccChar* ccBoss02::RndTarget()
{
    ccChar* target;
    int Retake;
    int num;
    int CharFlg;
    ccChar* pc;
    int n;
    Retake = 0;
    num = 0;

    pc = cmndPcRoot;
    while (pc) {
        num++;
        pc = pc->cmndLink;
    }

retry:
    CharFlg = abs(ccRand() % 15);
    target = SelectTarget(CharFlg, 999999.0f);

    if (Retake > 0 && !target) {
        Retake--;
        ccInitRand();
        goto retry;
    }

    if (Retake <= 0 && !target) {
        pc = cmndPcRoot;
        for (n = 0; n < num; n++) {
            if (pc->HP > 0) {
                target = pc;
                break;
            }
            pc = pc->GetCmndLink();
        }
    }

    return target;
}

void ccBoss02::ParticularCount()
{
    switch (MoveFlg) {
    case 4:
        cou += 2;

        return;

    case 5:
        cou++;

        return;
    case 14:
    case 15:
        cou++;
        break;
    }
}

void ccBoss02::SetCameraEyes()
{
    float Yrot;

    cameraGetRot(CamRot, camID);
    Yrot = CamRot[2];
    Yrot += 3.1415927f;
    if (!(Yrot <= 3.1415927f)) {
        Yrot -= 6.2831855f;
    }
    if (Yrot < -3.1415927f) {
        Yrot += 6.2831855f;
    }
    ccSetDirc(&dirc[2], Yrot, 256);
}

void ccBoss02::CharALLHold()
{
    ccChar* ch;
    for (int i = 0; i < 3; i++) {
        ch = ccPartyManager.GetMemberChar(i);

        if (ccCheckTarget(ch)) {
            ch->EntryAffect(this, 5, -1, 0, 0);
        }
    }
}

void ccBoss02::CharRangeHold()
{
    int range;
    int i;

    range = SkAtk->targetRange;
    for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
        ccChar* ch = ccPartyManager.memberChar[i];

        if (ccCheckTarget(ch)) {
            sceVu0FVECTOR ppos;

            sceVu0CopyVector(ppos, ch->pos);
            if (!(range < ccGetDist(pos, ppos))) {
                ch->EntryAffect(this, 5, -1, 0, 0);
            }
        }
    }
}

void ccBoss02::LockTarget()
{
    LockTargetFlg = 0;
    ResetData();
}

void ccBoss02::UnLockTarget()
{
    LockTargetFlg = 2;
    ResetData();
}

void ccBoss02::DmgCheckCount()
{
    if (actNum == 11 && EPITAPH_FLG == 0) {
        DmgCount = HP;
        return;
    }
    switch (EPITAPH_FLG) {
    case 0:

        if ((DmgCount - HP) * 10 >= DmgWait * 2) {
            if (MoveFlg == 4 || MoveFlg == 5 || MoveFlg == 6) {
                DmgCount = HP;
                ChangeAction(0, 0, 4);
                MoveFlg = 15;
                Enyint = 0;
                ExSpinBackFlg = 1;
                EraseCmndTarget();
                return;
            }
            DmgCount = HP;
            ExSpinBackFlg = 1;

            if (actNum < 3) {
                ChangeAction(0, 0, 4);

                return;
            }
        }
        else if (DmgCount - HP < 0) {
            DmgCount = HP;
        }

        break;
    case 1:

        if (DmgCount - HP >= DmgWait) {
            if (MoveFlg == 4 || MoveFlg == 6) {
                DmgCount = HP;
                ChangeAction(12, 0, 4);
                ActionStartFlg = 1.0f;
                MoveFlg = 15;
                Enyint = 0;
                ExSpinBackFlg = 1;
                EraseCmndTarget();
                return;
            }
            DmgCount = HP;
            ExSpinBackFlg = 1;
            ChangeAction(12, 0, 4);
        }
        break;
    }
}

void ccBoss02::MagicSquare()
{
    sceVu0FVECTOR tempPos, tempView;
    sceVu0FVECTOR ansVec;
    float Z;
    int n;
    switch (cou) {
    case 0:
        LockPlayer(0);

        ClearVector(ZoomVec);
        ClearVector(ZoomView);
        sceVu0UnitMatrix(CamMat);
        cameraGetPos(CamPos, 2);
        cameraGetView(CamView, 2);
        sceVu0RotMatrixZ(CamMat, CamMat, dirc[2]);
        bossCam->SetMode(5, 0.0f, 0, 0);

        cou = 1;
        EnyFlg = 0;
        SetBlurAbgr(bossBlur, ExARGB);

        CamDist = ccGetDist(CamPos, pos);
        break;
    case 1:

        if (EnyFlg == 0) {
            sceVu0UnitMatrix(CamMat);
            sceVu0RotMatrixZ(CamMat, CamMat, dirc[2]);

            ZoomVec[1] = -1500.0f;
            ZoomVec[2] = 200.0f;
            ZoomView[1] = 1.0f + ZoomVec[1];
            sceVu0ApplyMatrix(tempPos, CamMat, ZoomVec);
            sceVu0ApplyMatrix(tempView, CamMat, ZoomView);

            sceVu0AddVector(tempPos, pos, tempPos);
            sceVu0AddVector(tempView, CamView, tempView);

            bossCam->SetFreeCamPosView(tempPos, tempView);
            sceVu0SubVector(ansVec, pos, tempView);

            cou++;
        }
        break;
    case 2:

        if (EnyFlg == 0) {
            SetBlurAbgr(bossBlur, DefaultARGB);
            HideCommandTarget(this);
            Enyint = abs(ccRand() % 3);
            if (PC_BossFollows(this)) {
                Enyint = s_pcElement;
            }
            switch (Enyint) {
            case 0:
                if (_g_bossEffManager) {
                    _g_bossEffManager->OnCinemaMode(5);
                }
                break;
            case 1:
                if (_g_bossEffManager) {
                    _g_bossEffManager->OnCinemaMode(6);
                }
                break;
            case 2:
                if (_g_bossEffManager) {
                    _g_bossEffManager->OnCinemaMode(7);
                }
                break;
            }

            ccBossEffMagicSquareCreate(pos, Enyint);
            THIS = this;
            Enyfloat = BeginStageEffect(0x64000000, 15, 15, 0x7E15);

            ClearVector(ZoomVec);
            ClearVector(ZoomView);
            sceVu0UnitMatrix(CamMat);
            cameraGetPos(CamPos, 2);
            cameraGetView(CamView, 2);

            Z = ccGetDirc(targetPos, pos);
            sceVu0RotMatrixZ(CamMat, CamMat, Z);

            ZoomVec[1] += 700.0f;
            ZoomVec[2] += 50.0f;
            sceVu0ApplyMatrix(tempPos, CamMat, ZoomVec);
            sceVu0AddVector(tempPos, CamPos, tempPos);
            bossCam->SetFreeCamPosView(tempPos, pos);

            cou++;
        }
        break;
    case 50:

        if (EnyFlg == 0) {
            ClearVector(ZoomVec);
            ZoomVec[1] = 1150.0f;
            ZoomVec[2] = 150.0f;
            sceVu0ApplyMatrix(tempPos, CamMat, ZoomVec);
            sceVu0AddVector(tempPos, targetPos, tempPos);
            bossCam->SetFreeCamPosView(tempPos, pos);

            ZoomVec[1] += 90.0f;
            ZoomView[1] = ZoomVec[1] - 1.0f;

            EnyFlg = 1;
            cou = 1;
        }

        break;
    default:

        if (EnyFlg == 0) {
            cou++;

            cameraGetPos(tempPos, 2);
            tempPos[2] += 10.0f;
            bossCam->SetFreeCamPosView(tempPos, pos);
        }
        break;
    }

    if (EnyFlg) {
        cou++;

        if (cou == 10) {
            if (!targetChar) {
                Enyint = -1; // (a copy told no target: no missile)
            }
            switch (Enyint) {
            case 0:
                IceAttack();
                break;
            case 1:

                ThunderAttack();
                break;
            case 2:

                BlazeAttack();
                break;
            }

            n = Enyfloat;

            EndStageEffect(n, 0x64000000, 35);
            ResetData();
            ChangeAction(4, 3, 4);
        }
    }
}

int ccBoss02::MagicDamage(float*, int mode)
{
    int flg;

    if (THIS->Enyint == 0) {
        ccBossSkillDamage(THIS, THIS->targetChar, mode);
    }

    THIS->Enyint++;

    if (THIS->Enyint < 21) {
        THIS->bossCam->QuakeCam(THIS->QuakeVector);
    }

    if (THIS->Enyint == 60) {
        if (_g_bossEffManager) {
            _g_bossEffManager->OffCinemaMode();
        }
        THIS->ChangeAction(0, 1, 4);
        THIS->UnlockPlayer();
        THIS->bossCam->SetMode(6, 0.0f, 0, 0);

        flg = 1;
        return flg;
    }
    flg = 0;
    return flg;
}

void ccBoss02::EnemyAttack()
{
    if (bdata->maxPP / 2 <= bparam->PP) {
        if ((float)fabs((double)(ccRand() % 101)) < 30.0f) {
        }
        else {
        }
    }
    else {
    }

    if (_g_bossEffManager) {
        _g_bossEffManager->OnCinemaMode(8);
    }
    ChangeAction(5, 3, 4);
}

void ccBoss02::AllAttack()
{
    ccEffSamonRing* Sub1;
    sceVu0FVECTOR Trot, Tsca;
    sceVu0FVECTOR Spoint;
    int ID;
    ccParticleGenerator* gp;
    int aws;
    switch (flg) {
    case 1:

        if (pos[2] <= -4.0f) {
            moveVector[2] = 0.0f;
            pos[2] = -4.0f;
            flg++;
            anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);

            QuakeVector[0] = 15.0f;
            QuakeVector[1] = 15.0f;
            QuakeVector[2] = 15.0f;

            SkAtk = ccGetBossSkillParam(4);
            return;
        }
        if (temphi) {
            moveVector[2] = -100.0f;
        }

        break;
    case 2: {
        CharRangeHold();

        actCount++;

        if (actCount < 51) {
            bossCam->QuakeCam(QuakeVector);
        }
        if (actCount == 3) {
            scFadeDef->EntryFlash(30, 0x80FFFFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
            ccBossEffWaveShockCreate(pos, dirc, 1.0f);
            EnyFlg = 0;
        }

        if (actCount == 30) {
            ClearVector(Trot);
            ClearVector(Tsca);

            Tsca[0] = Tsca[1] = Tsca[2] = Tsca[3] = 1.0f;

            Spoint[0] = Spoint[1] = Spoint[2] = Spoint[3] = 0.5f;

            ID = ccBossEffSamonRingCreate(pos, Trot, Tsca, 192);
            Sub1 = (ccEffSamonRing*)ccGetBossEffAdrs(ID);
            Sub1->BurstTransparency(0.02f);
            Sub1->BurstScale(Spoint);
            Sub1->EnyFlg = 1;

            gp = new ccParticleGenerator(&BurstGenerator[2], &BurstForceField[1], 0, 0, 0);
            sceVu0CopyVector(gp->pos, pos);
            if (gp) {
                gp->distSW = 0;
            }
            startParticleGenerator(gp);
        }

        if (actCount == 40) {
            ccBossSkillDamage(this, pos, 4);
        }

        if (!(Hipos < pos[2])) {
            pos[2] += 2.0f;
        }

        aws = anmw->AnimateForward();
        anmw->SetMatrix_PosRotZYX(pos, dirc);
        DrawParts(anmw, 0);
        PcKeepThinkParts(anmw, 0);

        if (aws) {
            pos[2] = Hipos;
            actProccess = 3;

            QuakeVector[0] = 5.0f;
            QuakeVector[1] = 5.0f;
            QuakeVector[2] = 5.0f;
            OnBodyHit();
            ShowCommandTarget(this);
            if (EPITAPH_FLG == 0) {
                ChangeAction(0, 0, 4);
            }
            if (EPITAPH_FLG == 1) {
                ChangeAction(12, 3, 4);
            }
        }
        break;
    }
    }
}

void ccBoss02::IceAttack()
{
    sceVu0FMATRIX Mat;
    sceVu0FVECTOR Vec[4];
    float Y, Z;
    float Rot, Rot2;
    int n;
    sceVu0UnitMatrix(Mat);

    ClearVector(Vec[0]);
    ClearVector(Vec[1]);
    ClearVector(Vec[2]);
    ClearVector(Vec[3]);

    Rot = dirc[2] + ccRandF(0.2f);

    if (!(Rot <= 3.1415927f)) {
        Rot -= 6.2831855f;
    }
    if (Rot < -3.1415927f) {
        Rot += 6.2831855f;
    }

    sceVu0CopyVector(Vec[0], pos);

    for (n = 0; n < 3; n++) {
        sceVu0UnitMatrix(Mat);

        Vec[1][0] = abs((float)((ccRand() % 5) * 100 + 1200));

        Vec[2][0] = abs((float)((ccRand() % 6) * 100));

        Y = (ccRand() % 5) * 100;
        Y = abs(Y);
        Vec[1][2] = 500.0f + Y;

        Z = (ccRand() % 5) * 100;
        Z = abs(Z);
        Vec[2][2] = 800.0f + Z;

        sceVu0CopyVector(Vec[3], targetChar->pos);
        Vec[3][2] = 10.0f;

        switch (n) {
        case 0:
            Vec[1][0] = Vec[1][0];
            Vec[2][0] = abs(ccRand() % 5) * 100 + 900;
            break;
        case 1:
            Vec[1][0] = -Vec[1][0];
            Vec[2][0] = -abs(ccRand() % 5) * 100 - 900;

            break;
        case 2:

            Vec[1][0] = Vec[1][0] * (0.5 + ccRandF(1.0f));
            Vec[2][0] *= ccRandF(0.3f);

            Y = abs(ccRand() % 5) * 100 + 1200;

            Vec[1][2] = 50.0f + Y;

            Z = abs(ccRand() % 5) * 100;
            Vec[2][2] = 100.0f + Z;
            break;
        }

        Rot = dirc[2];

        sceVu0RotMatrixZ(Mat, Mat, Rot);

        sceVu0ApplyMatrix(Vec[1], Mat, Vec[1]);

        Rot2 = -3.1415927f;
        sceVu0RotMatrixZ(Mat, Mat, Rot2);
        sceVu0ApplyMatrix(Vec[2], Mat, Vec[2]);

        sceVu0AddVector(Vec[1], Vec[1], pos);
        sceVu0AddVector(Vec[2], Vec[2], Vec[3]);
        if (n != 0) {
            ccBossEffIceMissileCreate(Vec, 0, 0, 0);
        }
        else {
            ccBossEffIceMissileCreate(Vec, 1, MagicDamage, bossCam);
        }
    }
}

void ccBoss02::ThunderAttack()
{
    sceVu0FMATRIX Mat;
    sceVu0FVECTOR Vec[4];
    float Y, Z;
    float Rot;
    int n;
    sceVu0UnitMatrix(Mat);

    ClearVector(Vec[0]);
    ClearVector(Vec[1]);
    ClearVector(Vec[2]);
    ClearVector(Vec[3]);

    Rot = dirc[2] + ccRandF(0.2f);

    if (!(Rot <= 3.1415927f)) {
        Rot -= 6.2831855f;
    }
    if (Rot < -3.1415927f) {
        Rot += 6.2831855f;
    }

    sceVu0CopyVector(Vec[0], pos);

    for (n = 0; n < 3; n++) {
        sceVu0UnitMatrix(Mat);

        Vec[1][0] = abs((float)((ccRand() % 5) * 100 + 1200));

        Vec[2][0] = abs((float)((ccRand() % 6) * 100));

        Y = (ccRand() % 5) * 100;
        Y = abs(Y);
        Vec[1][2] = 500.0f + Y;

        Z = (ccRand() % 5) * 100;
        Z = abs(Z);
        Vec[2][2] = 800.0f + Z;

        sceVu0CopyVector(Vec[3], targetChar->pos);
        Vec[3][2] = 10.0f;

        switch (n) {
        case 0:
            Vec[1][0] = Vec[1][0];
            Vec[2][0] = (ccRand() % 5) * 100 + 200;
            break;
        case 1:
            Vec[1][0] = -Vec[1][0];
            Vec[2][0] = -(ccRand() % 5) * 100 + 200;

            break;
        case 2:

            Vec[1][0] = Vec[1][0] * (0.5 + ccRandF(1.0f));
            Vec[2][0] *= ccRandF(0.3f);
            Rot = dirc[2];

            Y = (ccRand() % 5) * 100 + 800;
            Y = abs(Y);
            Vec[1][2] = 50.0f + Y;

            Z = abs(ccRand() % 5) * 100;
            Vec[2][2] = 100.0f + Z;
            break;
        }

        sceVu0RotMatrixZ(Mat, Mat, Rot);

        sceVu0ApplyMatrix(Vec[1], Mat, Vec[1]);
        sceVu0ApplyMatrix(Vec[2], Mat, Vec[2]);

        sceVu0AddVector(Vec[1], Vec[1], pos);
        sceVu0AddVector(Vec[2], Vec[2], Vec[3]);
        if (n != 0) {
            ccBossEffLightningMissileCreate(Vec, 0, 0, 0);
        }
        else {
            ccBossEffLightningMissileCreate(Vec, 1, MagicDamage, bossCam);
        }
    }
}

void ccBoss02::BlazeAttack()
{
    sceVu0FMATRIX Mat;
    sceVu0FVECTOR Vec[4];
    float Y, Z;
    float Rot;
    int n;

    sceVu0UnitMatrix(Mat);

    ClearVector(Vec[0]);
    ClearVector(Vec[1]);
    ClearVector(Vec[2]);
    ClearVector(Vec[3]);

    Rot = dirc[2] + ccRandF(0.2f);

    if (!(Rot <= 3.1415927f)) {
        Rot -= 6.2831855f;
    }
    if (Rot < -3.1415927f) {
        Rot += 6.2831855f;
    }

    sceVu0CopyVector(Vec[0], pos);

    for (n = 0; n < 3; n++) {
        sceVu0UnitMatrix(Mat);

        Vec[1][0] = abs((float)((ccRand() % 5) * 100 + 1200));

        Vec[2][0] = abs((float)((ccRand() % 6) * 100));

        Y = (ccRand() % 5) * 100;
        Y = abs(Y);
        Vec[1][2] = 500.0f + Y;

        Z = (ccRand() % 5) * 100;
        Z = abs(Z);
        Vec[2][2] = 800.0f + Z;

        sceVu0CopyVector(Vec[3], targetChar->pos);
        Vec[3][2] = 10.0f;

        switch (n) {
        case 0:
            Vec[1][0] = Vec[1][0];
            Vec[2][0] = abs(ccRand() % 5) * 100 + 400;
            break;
        case 1:
            Vec[1][0] = -Vec[1][0];
            Vec[2][0] = -abs(ccRand() % 5) * 100 - 400;

            break;
        case 2:

            Vec[1][0] = Vec[1][0] * (0.5 + ccRandF(1.0f));
            Vec[2][0] *= ccRandF(0.3f);
            Rot = dirc[2];

            Y = (ccRand() % 5) * 100 + 800;
            Y = abs(Y);
            Vec[1][2] = 50.0f + Y;

            Z = abs(ccRand() % 5) * 100;
            Vec[2][2] = 100.0f + Z;
            break;
        }

        sceVu0RotMatrixZ(Mat, Mat, Rot);

        sceVu0ApplyMatrix(Vec[1], Mat, Vec[1]);
        sceVu0ApplyMatrix(Vec[2], Mat, Vec[2]);

        sceVu0AddVector(Vec[1], Vec[1], pos);
        sceVu0AddVector(Vec[2], Vec[2], Vec[3]);
        if (n != 0) {
            ccBossEffBlazeMissileCreate(Vec, 0, 0, 0);
        }
        else {
            ccBossEffBlazeMissileCreate(Vec, 1, MagicDamage, bossCam);
        }
    }
}

void ccBoss02::Slave()
{
    for (int i = 0; i < 4; i++) {
        if (slaveNum[i]) {
            ccBoss02Slave* slv = static_cast<ccBoss02Slave*>(slaveCtrl[i]);
            for (int sn = 0; sn < slaveNum[i]; sn++) {
                slv->Main();
                slv++;
            }
        }
    }
}

int ccBoss02::EntrySlave(int sn, int on)
{
    int ret = -1;

    ccBoss02Slave* slv = (ccBoss02Slave*)slaveCtrl[sn];
    for (int i = 0; i < slaveNum[sn]; i++) {
        if (slv->CheckExit()) {
            slv->OffExit();
            slv->Order(on);
            ret = slv->CheckSlaveID();
            break;
        }
        slv++;
    }

    return ret;
}

static const char* Mon1[15] = { "ANM_ex21mon1" };
static const char* Mon2[15] = { "ANM_ex21mon2" };
static const char* Mon3[15] = { "ANM_ex21mon3" };

ccBoss02Slave::ccBoss02Slave()
{
    int n;
    const char* CMPSTR;
    ccBoss02Slave* setP;

    samon = 0;
    flg = 0;
    EndFlg = 0;
    EffCmp = 0;
    EffAnm = 0;
    EnyFlg = 1;
    Dist = 0.0f;
    Dirc = 0.0f;
    Transparency = 1.0f;

    setP = this;

    n = 10;
    SetBaseParam(ccGetBossParam(n), &param);

    OffDraw();

    CMPSTR = "x21";
    ccsc = ccStream::GetCCSAdrs(CMPSTR);

    anm = new ccAnm;
    anm->SetAnm(ccsc, "ANM_ex21mon1", 0);

    Mirror = new BreakMirror;

    Mirror->SlaveMaster = setP;

    QuakeVector[0] = 20.0f;
    QuakeVector[1] = 16.0f;
    QuakeVector[2] = 14.0f;
}

void ccBoss02Slave::SetMonster(int ID)
{
    switch (ID) {
    case 0:
        actAnmTbl = Mon1;
        anm->SetAnm(ccsc, Mon1[0], 0);

        Mirror->SetStream(ccsc, ID);

        break;

    case 1:
        actAnmTbl = Mon2;
        anm->SetAnm(ccsc, Mon2[0], 0);

        Mirror->SetStream(ccsc, ID);

        break;

    case 2:
        actAnmTbl = Mon3;
        anm->SetAnm(ccsc, Mon3[0], 0);

        Mirror->SetStream(ccsc, ID);
        break;
    }

    samonID = ID;
}

void ccBoss02Slave::EnemyAttackStream(int index)
{
    if (index >= 0 && index < 3) {
        ccMenu->RequestStreamMenu(39 + index, 0);
    }
}

ccBoss02Slave::~ccBoss02Slave()
{
    delete Mirror;
    delete clump;
    delete anm;
    if (EffAnm) {
        delete EffAnm;
    }
    if (EffCmp) {
        delete EffCmp;
    }
}

void ccBoss02Slave::SetStartPosition()
{
    sceVu0FMATRIX Mat;
    sceVu0FVECTOR spd;
    sceVu0FVECTOR CamRot;
    float Yrot;

    cameraGetRot(CamRot, camID);
    Yrot = 3.1415927f + CamRot[2];
    if (!(Yrot <= 3.1415927f)) {
        Yrot -= 6.2831855f;
    }
    if (Yrot < -3.1415927f) {
        Yrot += 6.2831855f;
    }

    dirc[2] = Yrot;
    sceVu0UnitMatrix(Mat);
    ClearVector(spd);

    switch (slaveID) {
    case 0:
        spd[2] += 500.0f;

        sceVu0RotMatrixZ(Mat, Mat, Yrot);
        sceVu0ApplyMatrix(spd, Mat, spd);
        sceVu0AddVector(pos, pos, spd);

        StartCount = 0;

        spin[0] = ccRandF(0.04f);
        spin[1] = ccRandF(0.1f);
        spin[2] = ccRandF(0.01f);

        scale[0] = 5.0f;
        scale[1] = 5.0f;
        scale[2] = 5.0f;

        sceVu0CopyVector(Pos, pos);
        Pos[2] += 150.0f;

        return;

    case 1:
        moveDirc = dirc[2];

        spd[0] += 500.0f;
        spd[2] += 500.0f;

        sceVu0RotMatrixZ(Mat, Mat, -3.1415927f);
        sceVu0RotMatrixZ(Mat, Mat, Yrot);
        sceVu0ApplyMatrix(spd, Mat, spd);
        sceVu0AddVector(pos, spd, pos);

        StartCount = 30;

        spin[0] = ccRandF(0.01f);
        spin[1] = ccRandF(0.2f);
        spin[2] = ccRandF(0.3f);

        scale[0] = 5.0f;
        scale[1] = 5.0f;
        scale[2] = 5.0f;

        sceVu0CopyVector(Pos, pos);
        Pos[2] += 150.0f;
        return;

    case 2:
        spd[0] -= 500.0f;
        spd[2] = 500.0f;

        sceVu0RotMatrixZ(Mat, Mat, -3.1415927f);
        sceVu0RotMatrixZ(Mat, Mat, Yrot);
        sceVu0ApplyMatrix(spd, Mat, spd);
        sceVu0AddVector(pos, spd, pos);

        StartCount = 60;

        spin[0] = ccRandF(0.03f);
        spin[1] = ccRandF(0.09f);
        spin[2] = ccRandF(0.3f);

        scale[0] = 5.0f;
        scale[1] = 5.0f;
        scale[2] = 5.0f;

        sceVu0CopyVector(Pos, pos);
        Pos[2] += 150.0f;
        break;
    }
}

void ccBoss02Slave::Think()
{
    sceVu0FVECTOR Test;
    sceVu0FVECTOR sub;
    ClearVector(Test);

    switch (actNum) {
    case 0:

        if (orderNum) {
            Transparency = 1.0f;
            EnyFlg = 1;
            sceVu0CopyVector(pos, master->pos);
            sceVu0CopyVector(dirc, master->dirc);

            dirc[2] -= 3.1415927f;

            if (!(dirc[2] <= 3.1415927f)) {
                dirc[2] -= 6.2831855f;
            }
            if (dirc[2] < -3.1415927f) {
                dirc[2] += 6.2831855f;
            }

            ccTransPosW2P(posP, pos);

            OnDraw();
            ChangeAction(7, 0, 4);

            ClearVector(sub);
            ClearVector(Rot);
            ClearVector(scale);
            ClearVector(moveVector);
        }

        GetMasterTarget();

        SetStartPosition();
        return;
    case 7:

        if (0 < StartCount) {
            StartCount--;
        }

        targetDirc = ccGetDirc(pos, TargetPOS);
        targetDist = ccGetDist(pos, TargetPOS);
        Dist = targetDist;
        Dirc = targetDirc;

        if (StartCount == 1) {
            ccSeOn3DNote(61, pos, 53);
        }

        if (StartCount <= 0 && flg == 0) {
            SetLotate();

            SetTan();

            if (samon) {
                samon->SetPosRot(Pos, dirc);
            }
        }

        if (flg == 0 && targetDist < 70.0f) {
            flg = 1;

            OffDraw();

            EnemyBurst();

            QuakeTime = 40;
            QuakeVector[0] = 30.0f;
            QuakeVector[1] = 34.0f;
            QuakeVector[2] = 40.0f;

            ccBossSkillDamage(master, pos, 8);
        }

        if (flg) {
            Mirror->MainMirror();

            if (QuakeTime == 20) {
                QuakeVector[0] = 10.0f;
                QuakeVector[1] = 8.0f;
                QuakeVector[2] = 7.0f;
            }

            if (QuakeTime-- >= 0) {
                bcamera->QuakeCam(QuakeVector);
            }

            if (Mirror->CheckAnmEnd()) {
                ChangeAction(0, 0, 4);

                flg = 0;
                EndFlg = 1;
                actNum = 0;

                OnExit();

                actAnmTbl = 0;
            }
        }
        break;
    }
}
void ccBoss02Slave::RedrawThinkEff()
{
    if (actNum == 7 && flg && Mirror) {
        Mirror->PcRedraw();
    }
}

void ccBoss02Slave::EnemyBurst()
{
    sceVu0FVECTOR offset;
    sceVu0FVECTOR Tpos;
    sceVu0FVECTOR Trot;
    sceVu0FVECTOR Tsca;
    sceVu0FVECTOR Spoint;
    sceVu0FVECTOR Vcam;
    int ID;
    ccParticleGenerator* gp;
    ccEffSamonRing* Sub1;
    ccEffSamonRing* Sub2;

    gp = new ccParticleGenerator(&BurstGenerator[3], &BurstForceField[4], &BurstForceField[3], 0, 0);
    sceVu0CopyVector(gp->pos, TargetPOS);

    startParticleGenerator(gp);

    ClearVector(offset);
    offset[2] = 50.0f;
    sceVu0AddVector(offset, offset, TargetPOS);

    gp = new ccParticleGenerator(&BurstGenerator[4], &BurstForceField[5], 0, 0, 0);
    sceVu0CopyVector(gp->pos, offset);

    startParticleGenerator(gp);

    if (samon) {
        samon->BurstTransparency(0.1f);
    }

    if (samon) {
        samon->EnyFlg = 1;
    }

    cameraGetRot(Vcam, camID);
    ClearVector(Trot);

    Trot[1] = 3.1415927f / 4.0 + ccRandF(0.2f);
    Trot[2] = 3.1415927f / 5.0 + Vcam[2];

    if (!(Trot[2] <= 3.1415927f)) {
        Trot[2] -= 6.2831855f;
    }
    if (Trot[2] < -3.1415927f) {
        Trot[2] += 6.2831855f;
    }

    sceVu0CopyVector(Tpos, Pos);
    sceVu0CopyVector(Tsca, scale);

    Tsca[0] = Tsca[1] = Tsca[2] = Tsca[3] = 1.5f;

    Spoint[0] = Spoint[1] = Spoint[2] = Spoint[3] = 0.5f;

    int IDlist[3] = { 191, 193, 191 };
    int ringID;
    ringID = IDlist[samonID];

    ID = ccBossEffSamonRingCreate(Tpos, Trot, Tsca, ringID);

    Sub2 = (ccEffSamonRing*)ccGetBossEffAdrs(ID);
    Sub2->BurstTransparency(0.04f);
    Sub2->BurstScale(Spoint);
    Sub2->EnyFlg = 1;

    Trot[0] = -Trot[0];

    Trot[2] += 1.5707964f;

    if (!(Trot[2] <= 3.1415927f)) {
        Trot[2] -= 6.2831855f;
    }
    if (Trot[2] < -3.1415927f) {
        Trot[2] += 6.2831855f;
    }

    ID = ccBossEffSamonRingCreate(Tpos, Trot, Tsca, ringID);

    Sub1 = (ccEffSamonRing*)ccGetBossEffAdrs(ID);
    Sub1->BurstTransparency(0.04f);
    Sub1->BurstScale(Spoint);
    Sub1->EnyFlg = 1;

    ccSeOn3DNote(56, pos, 72);
    ccSeOn3DNote(66, pos, 45);
}

void ccBoss02Slave::GetPosRot(sceVu0FVECTOR* Getpos, sceVu0FVECTOR* Getrot)
{
    ARRAY_ASSIGN(*Getpos, pos);
    ARRAY_ASSIGN(*Getrot, dirc);
}

void ccBoss02Slave::GetMasterTarget()
{
    targetChar = master->targetChar;
}

void ccBoss02Slave::SetTan()
{
    float tan;
    sceVu0FVECTOR Spd;
    sceVu0FMATRIX mtx;

    tan = atan2f(posP[2], Dist);

    if (!(tan <= 3.1415927f)) {
        tan -= 6.2831855f;
    }
    if (tan < -3.1415927f) {
        tan += 6.2831855f;
    }

    sceVu0UnitMatrix(mtx);
    ClearVector(Spd);
    ClearVector(moveVector);

    sceVu0RotMatrixY(mtx, mtx, tan);
    sceVu0RotMatrixZ(mtx, mtx, Dirc);

    sceVu0RotMatrixZ(mtx, mtx, -1.5707964f);

    if (!(Dist <= 100.0f)) {
        Spd[0] = 150.0f;
    }
    else {
        Spd[0] = 100.0f;
    }

    sceVu0ApplyMatrix(moveVector, mtx, Spd);
}

void ccBoss02Slave::SetLotate()
{
    dirc[0] += spin[0];

    dirc[2] += spin[2];

    if (!(dirc[0] <= 3.1415927f)) {
        dirc[0] -= 6.2831855f;
    }
    if (!(dirc[1] <= 3.1415927f)) {
        dirc[1] -= 6.2831855f;
    }
    if (!(dirc[2] <= 3.1415927f)) {
        dirc[2] -= 6.2831855f;
    }

    if (dirc[0] < -3.1415927f) {
        dirc[0] += 6.2831855f;
    }
    if (dirc[1] < -3.1415927f) {
        dirc[1] += 6.2831855f;
    }
    if (dirc[2] < -3.1415927f) {
        dirc[2] += 6.2831855f;
    }

    sceVu0CopyVector(Pos, pos);
    Pos[2] += 150.0f;
}

#include "pc_text.h"
#include "source/boss02_registry.inc"
