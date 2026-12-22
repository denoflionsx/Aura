
#include "source/kyviaCore.h"
#include "source/kyviaGomora.h"
#include "source/calc.h"
#include "source/sndlib.h"
#include "stdlib.h"
#include "math.h"
#include "source/gamectrl.h"
#include "source/party.h"
#include "source/camera.h"
#include "system/system.h"
#include "source/menu.h"
#include "source/bosscam.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "source/world_man.h"
#include "source/eventarea.h"
#include "source/player.h"
#include "source/common.h"
#include "source/effect2.h"
#include "source/skill.h"
#include <iterator>
#include "source/event.h"
#include "source/areabk0.h"
extern "C" void ps2_log(const char* fmt, ...);

static const char* kyviaCoreAnmTbl[18] = {
    "ANM_ex0cnut0", "ANM_ex0cdmg0", "ANM_ex0cdmg0", "ANM_ex0cmag0", "ANM_ex0cmag0", 0, 0, 0, 0, 0, 0, 0, "ANM_ex0cnut0", 0, "ANM_ex0cdwn0", 0,
    "ANM_ex0cnut0", "ANM_ex0cnut0",
};

// The server chooses actions for remote cores and minions.
bool PC_Kyvia04Enter();
bool PC_BossFollows(ccBoss* b);
ccBoss* PC_KyviaBody;     // (kyvia01.cpp: Kyvia's body while it lives)
kyviaCore* PC_KyviaCore;  // (... and its core)
static bool s_kyNet;      // (applying the server's order)
static float s_kyTo[6][3];
static float s_kyAt[6][3];
static bool s_kyHas[6];
bool PC_KyviaFollows()
{
    return PC_KyviaBody && PC_KyviaCore && PC_BossFollows(PC_KyviaBody);
}

// Whether the core of its body's stop (from 1: one core each) is down. Offline the next core is out
// the tick the disc stops. A server's comes when it says: if later, the dead one is still the last
// stop's, and taking it for this one's would move the disc on again or end the fight here alone.
bool PC_KyviaCoreDown(kyviaCore* core, int stop)
{
    return core->DeadFlg && (!PC_KyviaFollows() || core->GetDeadCount() >= stop);
}

static void ccThkyviaCoreDelete(void* bs)
{
    delete (kyviaCore*)bs;
}

// Unlinked; retail's records name only its delete callback.
void ccThkyviaCore(ccTscb* tscb)
{
    kyviaCore* bs;

    bs = new kyviaCore;
    tscb->func = ccThkyviaCoreDelete;
    tscb->tmng = bs;
    tscb->SetParam(1, bs);
    do {
        tscb->Breath(1);
        bs->Main();
    } while (!bs->CheckExit());
}

void kyviaCore::InitData()
{
    int no;

    KyviaExFlg = 0;
    StFlg = 1;
    Alpha = 0.0f;
    endFlg = 1;
    NO = 0;
    time = 0.0f;
    timeCount = 0.005f;
    timeFlg = 1.0f;
    timeMode = 1;
    NowGomoraNum = -1;
    Gomorahold = 0;
    CoreState = 0;
    GomoraMeter = 0;
    GomoraLock = 1;
    ThinkProccess = 0;
    ImgFlg = 0;
    AFcou = 0;
    AFtiming = 10;

    NowDmgtime = 0;
    DmgCount = 0;
    DmgWait = 1000;
    Dmgtime = 3000;

    AtkMeter = 30;
    ThinkLock = 0;
    FadeFlg = 1;
    GomoraMode = 0;
    DeadFlg = 0;
    GsCount = 0;
    GsRimit = 30;
    GomoraCount = 0;
    GcuntRimit = 60;
    Aura = 0;
    Aura2 = 0;
    DeadCount = 0;

    Myattribute = 0;
    kAtkFlg = 0;
    kDmgFlg = 0;
    ConeVoiceCou = 0;
    for (no = 0; no < 5; GomoraFlg[no++] = 0) {
    }

    ZERO_VECTOR(SpVec1);
    ZERO_VECTOR(SpVec2);
    ZERO_VECTOR(SpVec3);
    ZERO_VECTOR(SpVec4);
}

void kyviaCore::ResetData()
{
    StFlg = 1;
    Alpha = 0.0f;
    endFlg = 1;
    NO = 0;
    time = 0.0f;
    timeCount = 0.005f;
    timeFlg = 1.0f;
    timeMode = 1;
    kAtkFlg = 0;
    kDmgFlg = 0;
    CoreState = 0;
    GomoraMeter = 0;
    GomoraLock = 0;

    Myattribute = 0;

    SetCoreBaseParam(KyviaLV, Myattribute);

    DmgCount = maxHP;
    ImgFlg = 0;
    AFcou = 0;
    AtkMeter = 30;
    ThinkLock = 0;
    FadeFlg = 1;

    kDmgFlg = 0;
    int no;
    for (no = 0; no < 5; GomoraFlg[no++] = 0) {
    }

    ZERO_VECTOR(SpVec1);
    ZERO_VECTOR(SpVec2);
    ZERO_VECTOR(SpVec3);
    ZERO_VECTOR(SpVec4);
}

// Loads the level-kLv core and its five slaves
void kyviaCore::CoreInit(signed short kLv)
{
    kyviaGomora* slv;
    int i;

    SetCoreBaseParam(kLv, Myattribute);

    switch (kLv) {
    case 1:

        actAnmTbl = kyviaCoreAnmTbl;

        ccsc = ccStream::GetCCSAdrs("x01");

        DmgCount = maxHP;

        anm = new ccAnm;
        anm->SetAnm(ccsc, "ANM_ex0cnut0", 0);
        ChangeAction(0, 0, 4);
        break;
    case 2:

        actAnmTbl = kyviaCoreAnmTbl;

        ccsc = ccStream::GetCCSAdrs("x02");

        DmgCount = maxHP;

        anm = new ccAnm;
        anm->SetAnm(ccsc, "ANM_ex0cnut0", 0);
        ChangeAction(0, 0, 4);
        break;
    case 3:

        actAnmTbl = kyviaCoreAnmTbl;

        ccsc = ccStream::GetCCSAdrs("x03");

        DmgCount = maxHP;

        anm = new ccAnm;
        anm->SetAnm(ccsc, "ANM_ex0cnut0", 0);
        ChangeAction(0, 0, 4);
        break;
    case 4:

        actAnmTbl = kyviaCoreAnmTbl;

        ccsc = ccStream::GetCCSAdrs("x04");

        DmgCount = maxHP;

        anm = new ccAnm;
        anm->SetAnm(ccsc, "ANM_ex0cnut0", 0);
        ChangeAction(0, 0, 4);
        break;
    }

    slaveNum[0] = 5;
    slaveCtrl[0] = new kyviaGomora[5];
    slv = (kyviaGomora*)slaveCtrl[0];
    for (i = 0; i < 5; i++) {
        slv->DammyBossCam = DammyBossCam;
        slv->GomoraInit(kLv);
        slv->SetMaster(this, i);
        slv->state = 2;
        slv->LifeFlg = 1;
        slv++;
    }

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);

    anmw = new ccAnm;
    anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);

    InitAfterImage(anm, 40);
}

// attribute picks one of the paired tables
void kyviaCore::SetCoreBaseParam(int kLv, int attribute)
{
    ccBossParamData* BossParam;
    ccBossParamData* BossParam2;

    switch (kLv) {
    case 1:

        if (!attribute) {
            SetBaseParam(ccGetBossParam(0x20), &param);
        }
        else {
            SetBaseParam(ccGetBossParam(0x21), &param);
        }
        break;
    case 2:

        if (!attribute) {
            BossParam = ccGetBossParam(0x22);
            BossParam2 = ccGetBossParam(0x23);
        }
        else {
            BossParam = ccGetBossParam(0x23);
            BossParam2 = ccGetBossParam(0x22);
        }

        if (DeadFlg) {
            BossParam->maxHP += 3000;
            BossParam2->maxHP += 3000;
        }

        SetBaseParam(BossParam, &param);

        break;
    case 3:

        if (!attribute) {
            BossParam = ccGetBossParam(0x24);
            BossParam2 = ccGetBossParam(0x25);
        }
        else {
            BossParam = ccGetBossParam(0x25);
            BossParam2 = ccGetBossParam(0x24);
        }

        if (DeadFlg) {
            BossParam->maxHP += 1500;
            BossParam2->maxHP += 1500;
        }

        SetBaseParam(BossParam, &param);
        break;
    case 4:

        if (!attribute) {
            BossParam = ccGetBossParam(0x26);
            BossParam2 = ccGetBossParam(0x27);
        }
        else {
            BossParam = ccGetBossParam(0x27);
            BossParam2 = ccGetBossParam(0x26);
        }

        if (DeadFlg) {
            BossParam->maxHP += 1000;
            BossParam2->maxHP += 1000;
        }

        SetBaseParam(BossParam, &param);

        break;
    case 5:

        if (attribute == -1) {
            BossParam = ccGetBossParam(0xF);

            SetBaseParam(BossParam, &param);
        }
        break;
    }

    KyviaLV = kLv;
}

kyviaCore::kyviaCore()
    : ff(0)
{
    InitData();
    OffDraw();

    ((ccChar*)plw.pw)->GetPos(pos);

    ZERO_VECTOR(dirc);

    clump = 0;

    bossCamSW = 0;

    t.color = 0x187500;

    t.colorAlpha = 30.0f;
    t.colorSpd = 0.0f;
    t.maxFrame = 80.0f;
    t.transparency = 0.5f;
    t.transSpd = -0.02f;
}

kyviaCore::~kyviaCore()
{
    if (clump) {
        delete clump;
    }

    delete anm;
    delete anmw;

    delete[] (kyviaGomora*)slaveCtrl[0];
}

void kyviaCore::Action()
{
    unsigned char Gcheck;
    int i;
    ccChar* ch;
    int aws;
    ccParticleGenerator* gp;
    switch (actNum) {
    case 0:
        break;
    case 1:

        if (anmStatus) {
            ChangeAction(0, 0, 4);
        }

        SpdDown(0.0f, 5.0f);
        break;
    case 2:

        if (anmStatus) {
            ChangeAction(0, 0, 4);
        }
        SpdDown(0.0f, 5.0f);
        break;
    case 3:

        CharHoldON(DiscPos, 5000, 5000);

        switch (actProccess) {
        case 0:

            AtkGomora();
            actProccess++;
            break;
        case 1:

            Gcheck = GetGomoraState(0);

            if (Gcheck) {
                ChangeAction(0, 1, 4);
            }
            SpdDown(0.0f, 5.0f);
            break;
        }
        break;
    case 4:
    case 5:
        break;
    case 21:

        EntryGomora();
        ChangeAction(0, 1, 4);
        break;
    case 20:

        StartGomora();
        ChangeAction(21, 3, 4);
        break;
    case 11:

        cheatHP = 0;

        anm->ApplyClump(clumpx, ccsc);

        ChangeAction(12, 3, 4);
        moveSpd = 0.0f;
        break;
    case 12:
        break;
    case 13:

        switch (actProccess) {
        case 0:

            anmw->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_xx11wave", 0), 0);
            actProccess++;
            break;
        case 1:
            if (actCount++ == 25) {
                for (i = 0; i < std::ssize(ccPartyManager.memberChar); i++) {
                    ch = ccPartyManager.memberChar[i];
                    if (ch) {
                        ch->EntryAffect(this, 1, 10, 0, 0);
                    }
                }
            }

            aws = anmw->AnimateForward();
            anmw->SetMatrix_PosRotXYZ(pos, dirc);
            DrawParts(anmw, 0);

            if (aws) {
                ChangeAction(12, 3, 4);
            }
            break;
        }

        SpdDown(0.0f, 5.0f);
        break;
    case 14:

        switch (actProccess) {
        case 0:

            ccDeleteCmnd(this);
            if (Aura) {
                Aura->ParticleKill();
                Aura = 0;
            }

            if (Aura2) {
                Aura2->ParticleKill();
                Aura2 = 0;
            }

            sceVu0CopyVector(DeadPos, pos);
            ZERO_VECTOR(DeadRot);
            sceVu0UnitMatrix(Mat);
            ConeVoiceCou = 0;
            actProccess++;
            break;
        case 1:

            KillGomora();
            if (GetGomoraState(3)) {
                if (KyviaLV == 5 && DeadCount == 3) {
                    actProccess = 10;
                }
                else {
                    actProccess++;
                }
            }
            break;
        case 2:

            ZERO_VECTOR(OffSet);

            OffSet[2] = 200.0f;

            sceVu0AddVector(DeadPos, DeadPos, OffSet);
            gp = new ccParticleGenerator(&CoreGenerator[1], &CoreGeneratorForceField[1], 0, 0, 0);
            sceVu0CopyVector(gp->pos, DeadPos);

            startParticleGenerator(gp);

            actProccess++;
            OffSet[2] = 0.0f;
            [[fallthrough]];
        case 3:

            Alpha -= 0.02f;
            if (!KyviaExFlg) {
                CoreVoice(1);
            }
            cameraGetRot(DeadRot, camID);

            if (actCount++ == 30) {
                gp = new ccParticleGenerator(&CoreGenerator[2], &CoreGeneratorForceField[1], 0, 0, 0);
                sceVu0CopyVector(gp->pos, DeadPos);

                startParticleGenerator(gp);
            }
            if (Alpha <= 0.0f) {
                Alpha = 0.0f;

                DeadCount++;

                DeadFlg = 1;

                OnExit();
                ResetData();
                ZERO_VECTOR(DeadPos);

                StepAllGomoraList();

                ChangeAction(0, 1, 4);
            }
            break;
        case 10:
            Alpha = 0.0f;
            DeadCount++;
            DeadFlg = 1;
            OnExit();
            ResetData();
            ZERO_VECTOR(DeadPos);
            ChangeAction(0, 1, 4);
            break;
        }
        break;
    default:

        ChangeAction(0, 0, 4);
        break;
    }
}

void kyviaCore::Main()
{
    ccChar* ch;
    int i;
    if (!exit) {
        if (PC_IsFixedTick()) {
            PcFixedDtScope fixed;
            CalcReal(0);

            CalcTargetInfo();

            ccTransPosW2P(centerPosP, centerPos);
            centerDist = ccGetDist(posP, centerPosP);
            centerDirc = ccGetDirc(posP, centerPosP);

            if (lockPlayer) {
                for (i = 0; i < 3; i++) {
                    ch = ccPartyManager.GetMemberChar(i);
                    if (ccCheckTarget(ch)) {
                        ch->EntryAffect(this, 5, 0x7FFF, 0, 0);
                    }
                }

                if ((bReserveForbidMenu == 1 ? 1 : 0) && !ccMenu->forbid && ccMenu->CheckMenuType() == -1) {
                    SetForbid(1, ccMenu);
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

            FadeCore();

            Think();

            Action();
            void PC_KyviaEase(ccBoss* b);
            PC_KyviaEase(this);
        }

        Move();

        if (bossCam) {
            bossCam->CamMain();
        }

        if (stageSW) {
            DrawStageEffect();
        }
        if (drawSW) {
            PreDrawAnm();
            setTransparency = transparency = Alpha;
            Draw();

            DrawAfterImages();
        }

        if (effSW) {
            DrawBossEffect();
        }

        Slave();
    }
}

void kyviaCore::Affect()
{
    signed short hp;
    signed short mhp;
    signed short p0;
    signed short skillID;
    int skillType;

    if (affectType == 21 || (actForbid != 2 && !lockPlayer)) {
        hp = HP;
        mhp = MaxHPOf(this);
        p0 = Param0Of(this);
        switch (affectType) {
        case 1:
        case 3:
            ccEntryFlyFontNew(2, p0, pos, this, 1.0f, 1.0f);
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
                    ClearCondition();
                    ChangeAction(14, 2, 4);
                }
                else if (affectType == 1) {
                    ChangeAction((unsigned char)((ccSys->count & 1) ? 1 : 2), 0, 4);
                }

                HP = hp;
            }

            if (!KyviaExFlg) {
                skillID = affectParam[1];
                skillType = ccSkillCheckType(skillID);
                if (!skillType && !Myattribute) {
                    effResistantShield(this, 0, -1);
                }
                else if (skillType == 1 && Myattribute == 1) {
                    effResistantShield(this, 1, -1);
                }
            }
            break;
        case 7:
        case 9:
            ccEntryFlyFontNew(20, (int)p0, pos, this, 1.0f, 1.0f);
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
            maxHP = HP = mhp / 10;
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
}

// Random angle around DiscPos; starts the aura
void kyviaCore::StartInit()
{
    sceVu0FVECTOR InitPos;
    sceVu0FMATRIX InitMat;
    ccParticleGenerator* gp;
    sceVu0UnitMatrix(InitMat);
    ZERO_VECTOR(InitPos);

    if (KyviaLV > 4) {
        InitPos[1] = 500.0f;
    }
    else {
        InitPos[1] = 5.0f;
    }

    sceVu0RotMatrixZ(InitMat, InitMat, ccRandF(3.1415927f));
    sceVu0ApplyMatrix(InitPos, InitMat, InitPos);
    sceVu0AddVector(pos, InitPos, DiscPos);

    OnDraw();

    gp = new ccParticleGenerator(CoreGenerator, CoreGeneratorForceField, 0, 0, 0);
    gp->SyncPos(pos);

    startParticleGenerator(gp);

    DeadFlg = 0;

    timeMode = 1;

    SetSpPoint();

    ConeVoiceCou = 0;
}

// Battle start: both auras, inactive paused; sets the damage threshold
void kyviaCore::ActionStart()
{
    sceVu0FVECTOR OffSet;

    ccEntryCmnd(this);

    if (!Aura) {
        ZERO_VECTOR(OffSet);
        OffSet[2] = 250.0f;
        Aura = new ccParticleGenerator(&CoreGenerator[7], &CoreGeneratorForceField[3], 0, 0, 0);
        Aura->SyncPos(pos);
        sceVu0CopyVector(Aura->offset, OffSet);

        startParticleGenerator(Aura);

        Aura2 = new ccParticleGenerator(&CoreGenerator[8], &CoreGeneratorForceField[3], 0, 0, 0);
        Aura2->SyncPos(pos);
        sceVu0CopyVector(Aura2->offset, OffSet);

        startParticleGenerator(Aura2);
    }

    if (!Myattribute) {
        if (Aura2) {
            Aura2->pauseFlag = 1;
        }
    }

    else if (Aura) {
        Aura->pauseFlag = 1;
    }

    switch (KyviaLV) {
    case 1:
        DmgWait = 800;
        break;
    case 2:
        if (DeadCount) {
            DmgWait = 0.2f * maxHP;
        }
        else {
            DmgWait = 0.25f * maxHP;
        }
        break;
    case 3:
        if (!DeadCount) {
            DmgWait = 0.3f * maxHP;
        }
        else if (DeadCount == 1) {
            DmgWait = 0.2f * maxHP;
        }
        else {
            DmgWait = 0.18f * maxHP;
        }
        break;
    case 4:
        if (!DeadCount) {
            DmgWait = 0.3f * maxHP;
        }
        else if (DeadCount == 1) {
            DmgWait = 0.25f * maxHP;
        }
        else {
            DmgWait = 0.22f * maxHP;
        }
        break;
    }
}

// Final-form start: damage threshold by level and lost cores
void kyviaCore::ActionStart_K()
{
    ccEntryCmnd(this);

    switch (KyviaLV) {
    case 1:
        DmgWait = 800;
        break;
    case 2:
        if (DeadCount) {
            DmgWait = 0.2f * maxHP;
        }
        else {
            DmgWait = 0.25f * maxHP;
        }
        break;
    case 3:
        if (!DeadCount) {
            DmgWait = 0.3f * maxHP;
        }
        else if (DeadCount == 1) {
            DmgWait = 0.2f * maxHP;
        }
        else {
            DmgWait = 0.18f * maxHP;
        }
        break;
    case 4:
        if (!DeadCount) {
            DmgWait = 0.3f * maxHP;
        }
        else if (DeadCount == 1) {
            DmgWait = 0.25f * maxHP;
        }
        else {
            DmgWait = 0.22f * maxHP;
        }
        break;
    case 5:
        DmgCount = maxHP;
        if (DeadCount == 3) {
            DmgWait = 0.3f * maxHP;
        }
        else if (DeadCount == 4) {
            DmgWait = 900;
        }
        break;
    }
}

// Final form at DMY_marker01; converts every slave
void kyviaCore::KyviaExModeOn()
{
    sceVu0FVECTOR OffSetPos;
    sceVu0FVECTOR dummypos;
    int i;
    kyviaGomora* slv;
    int sn;
    KyviaExFlg = 1;
    CoreState = 10;

    Alpha = 1.0f;
    OffDraw();
    ZERO_VECTOR(pos);

    ZERO_VECTOR(OffSetPos);
    ZERO_VECTOR(dummypos);
    OffSetPos[1] = -700.0f;
    OffSetPos[2] = 900.0f;

    sceVu0AddVector(dummypos, dummypos, OffSetPos);
    sceVu0CopyVector(pos, dummypos);
    ZERO_VECTOR(dirc);
    ChangeAction(0, 1, 4);

    GomoraKpos[0] = 190.0f;
    GomoraKpos[1] = -2154.0f;
    GomoraKpos[2] = 950.0f;
    GomoraKpos[3] = 1.0f;

    for (i = 0; i < std::ssize(slaveNum); i++) {
        if (slaveNum[i]) {
            slv = (kyviaGomora*)slaveCtrl[i];
            for (sn = 0; sn < slaveNum[i]; sn++) {
                slv->KyviaExModeOn_G();
                slv++;
            }
        }
    }
}

void kyviaCore::CoreVoice(int Mode)
{
    ConeVoiceCou++;

    if (Mode) {
        if (ConeVoiceCou == 1) {
            ccSeOn3DNote(0xC1, pos, 0x3A);
        }
        if (ConeVoiceCou == 5) {
            ccSeOn3DNote(0xC2, pos, 0x40);
        }
        if (ConeVoiceCou == 12) {
            ccSeOn3DNote(0xC1, pos, 0x39);
        }
    }
    else {
        if (ConeVoiceCou == 1) {
            ccSeOn3DNote(0xC1, pos, 0x38);
        }
        if (ConeVoiceCou == 5) {
            ccSeOn3DNote(0xC2, pos, 0x3C);
        }
        if (ConeVoiceCou == 12) {
            ccSeOn3DNote(0xC1, pos, 0x3A);
        }
    }
}

void kyviaCore::Think()
{
    if (!KyviaExFlg) {
        if (StFlg == 1) {
            CoreVoice(0);
            if (0.0f == Alpha) {
                StartInit();
            }
            Alpha += 0.02f;
            if (Alpha >= 1.0f) {
                StFlg = 0;
                Alpha = 1.0f;
                ActionStart();
            }
        }

        dirc[2] += 0.03f;
        if (dirc[2] > 3.1415927f) {
            dirc[2] -= 6.2831855f;
        }
        if (dirc[2] < -3.1415927f) {
            dirc[2] += 6.2831855f;
        }

        JudgmentDmgAnm();

        if (!PC_KyviaFollows()) // (the server's minions and escapes: PC_KyviaLeaf)
        {
            CheckCountGomora();

            CheckCountAtkTime();
        }
    }
    else {
        if (StFlg == 1) {
            DeadFlg = 0;
            timeMode = 0;
            ConeVoiceCou = 0;
            Dmgtime = 600;
            StFlg = 0;
            Alpha = 1.0f;
            ActionStart_K();
        }

        JudgmentDmgAnm();

        if (!PC_KyviaFollows()) // (the server's minions and escapes: PC_KyviaLeaf)
        {
            CheckCountGomoraEX();

            CheckCountAtkTimeEX();
        }
    }

    switch (actNum) {
    case 0:

        if (!endFlg) {
            ActionEnd();
        }

        if (endFlg == 1) {
            ActionDecision();
        }

        if (!condition.hold) {
            SwitchActionPattern();
        }
        break;
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 21:
    case 20:
    case 11:
    case 12:
    case 13:
    case 14:
        break;
    default:

        ChangeAction(0, 0, 4);
        break;
    }

    condition.hold = 0;
}

// Leaves, fades, returns with the other attribute
void kyviaCore::ThinkESCAPE()
{
    switch (ThinkProccess) {
    case 0:
        TempTimeMode = timeMode;
        ThinkProccess++;
        TempTime = timeCount;

        timeCount = 5.0f * timeCount;

        EraseCmndTarget();

        EscapeCou = 0;
        if (!Myattribute) {
            if (Aura) {
                Aura->pauseFlag = 1;
            }
        }

        else if (Aura2) {
            Aura2->pauseFlag = 1;
        }
        break;
    case 1:
        AFcou++;

        Alpha -= 0.015f;
        if (Alpha <= 0.0f) {
            Alpha = 0.0f;
        }
        if (AFcou > AFtiming) {
            AFcou = 0;
        }
        if (AFcou == 1) {
            t.transparency = Alpha;
            EntryAfterImage(&t);
        }
        if (PC_KyviaFollows()) { // (its return: the server's PC_KyviaLeaf 4)
            break;
        }
        if (0.0f == Alpha && EscapeCou == 2) {
            CoreState = 0;
            timeCount = TempTime;
            ThinkProccess = 0;
            ChangeAttribute();
            ChangeAction(0, 0, 4);
        }
        break;
    }
}

// Reloads parameters; keeps HP and death state
void kyviaCore::ChangeAttribute()
{
    int TempDead;
    if (!KyviaExFlg) {
        TempDead = 0;
        if (condition.dead == 1) {
            TempDead = 1;
        }

        if (!Myattribute) {
            Myattribute = 1;
        }
        else {
            Myattribute = 0;
        }

        SetCoreBaseParam(KyviaLV, Myattribute);

        HP = DmgCount;
        if (TempDead) {
            condition.dead = 1;
        }
    }
}

void kyviaCore::CharHoldON(float* Vec, int RangeX, int RangeY)
{
    ccChar* ch;
    float X;
    float Y;
    sceVu0FVECTOR pos;
    int i;

    for (i = 0; i < 3; i++) {
        ch = ccPartyManager.GetMemberChar(i);

        if (ccCheckTarget(ch)) {
            sceVu0CopyVector(pos, ch->pos);
            X = fabs(pos[0] - Vec[0]);
            Y = fabs(pos[1] - Vec[1]);
            if (X < RangeX && Y < RangeY) {
                ch->EntryAffect(this, 5, -1, 0, 0);
            }
        }
    }
}

void kyviaCore::FadeCore()
{
    if (0.0f == timeFlg) {
        switch (CoreState) {
        case 7:
            Alpha += 0.05f;

            if (Alpha > 1.0f) {
                timeFlg = 1.0f;
                CoreState = tempState;
                Alpha = 1.0f;
                FadeFlg = 1;

                EntryCmndTarget();
            }

            break;

        case 8:
            Alpha -= 0.05f;

            if (Alpha < 0.0f) {
                Alpha = 0.0f;
                FadeFlg = 1;
                CoreState = 6;
            }
            break;
        }
    }
}

void kyviaCore::EndFadeEX()
{
    timeFlg = 1.0f;
    CoreState = tempState;
    Alpha = 1.0f;
    FadeFlg = 1;
    EntryCmndTarget();
}

// 0 while a living slave is still fading
unsigned char kyviaCore::FadeCheck()
{
    int flg;
    kyviaGomora* slv;
    int i;

    slv = (kyviaGomora*)slaveCtrl[0];
    for (i = 0; i < slaveNum[0]; i++) {
        if (slv->state != 2 && slv->state != 3) {
            flg = slv->FadeFlg;
            if (!flg) {
                return 0;
            }
        }

        slv++;
    }

    return FadeFlg;
}

// CheckCase: 0 idle/dying, 1 or 3 exited, 2 exited or alive
unsigned char kyviaCore::GetGomoraState(int CheckCase)
{
    unsigned char Gomorastate;
    int GomoraActNum;
    kyviaGomora* slv;

    Gomorastate = 0;
    slv = (kyviaGomora*)slaveCtrl[0];
    if (CheckCase == 0) {
        int i;

        for (i = 0; i < slaveNum[0]; i++) {
            if (slv->actNum == 0 || slv->actNum == 14) {
                Gomorastate = 1;
            }
            else {
                return 0;
            }

            slv++;
        }
    }
    else if (CheckCase == 1) {
        int i;

        for (i = 0; i < slaveNum[0]; i++) {
            GomoraActNum = slv->CheckExit();
            if (CheckCase == GomoraActNum) {
                Gomorastate = 1;
            }
            else {
                return 0;
            }

            slv++;
        }
    }
    else if (CheckCase == 2) {
        int i;

        for (i = 0; i < slaveNum[0]; i++) {
            GomoraActNum = slv->CheckExit();
            if (GomoraActNum) {
                slv++;
                Gomorastate = 1;
            }
            else {
                if (slv->LifeFlg) {
                    Gomorastate = 1;
                }
                else {
                    return 0;
                }

                slv++;
            }
        }
    }
    else if (CheckCase == 3) {
        int i;

        for (i = 0; i < slaveNum[0]; i++) {
            GomoraActNum = slv->CheckExit();
            if (GomoraActNum) {
                slv++;
                Gomorastate = 1;
            }
            else {
                return 0;
            }
        }
    }

    return Gomorastate;
}

void kyviaCore::JudgmentDmgAnm()
{
    switch (actNum) {
    case 2:
        if (abs(ccRand() % 10) < 2) {
            kDmgFlg = 4;
        }
        break;
    }
}

// Slave phase: Dmgtime frames (kAtkFlg 2) or DmgWait damage (1)
void kyviaCore::CheckCountAtkTime()
{
    int KillFlg;
    KillFlg = 1;

    if (Gomorahold == KillFlg || CoreState == 4 || Alpha < 1.0f) {
        return;
    }

    if (NowDmgtime++ >= Dmgtime) {
        timeFlg = 0.0f;
        KillFlg = KillGomora();

        EraseCmndTarget();

        if (!KillFlg && !condition.hold && GetGomoraState(3)) {
            timeFlg = 1.0f;

            DmgCount = HP;
            NowDmgtime = 0;

            kDmgFlg = 0;

            tempState = CoreState;
            CoreState = 4;
            EraseCmndTarget();

            kAtkFlg = 2;

            StepGomoraList();
        }
    }
    else if (DmgCount - HP >= DmgWait) {
        timeFlg = 0.0f;
        KillFlg = KillGomora();

        EraseCmndTarget();

        if (!KillFlg && !condition.hold && GetGomoraState(3)) {
            timeFlg = 1.0f;

            DmgCount = HP;
            NowDmgtime = 0;

            kDmgFlg = 0;

            kAtkFlg = 1;

            StepGomoraList();

            tempState = CoreState;
            CoreState = 4;
        }
    }

    if (DmgCount < HP) {
        DmgCount = HP;
    }
}

void kyviaCore::CheckCountGomora()
{
    kyviaGomora* slv;
    int i;

    if (CoreState == 4 || Alpha < 1.0f) {
        return;
    }

    if (Gomorahold < 2 && GcuntRimit <= GomoraCount) {
        if (GomoraMeter < 5 && GsCount++ == GsRimit) {
            EntryGomora();
            StartGomora();
            GsCount = 0;
            GomoraMeter++;
            Gomorahold = 1;
        }
        else if (GomoraMeter >= 5) {
            Gomorahold = 2;
        }
    }
    else {
        GomoraCount++;
    }

    if (Gomorahold == 2 && GomoraMeter && GetGomoraState(1)) {
        GomoraMeter = 0;
        GomoraCount = 0;
        NowDmgtime += 1800;
        slv = (kyviaGomora*)slaveCtrl[0];
        for (i = 0; i < 5; i++) {
            slv->NextGList();
            slv++;
        }
    }
}

// Slave phase: Dmgtime frames (kAtkFlg 2) or DmgWait damage (1)
void kyviaCore::CheckCountAtkTimeEX()
{
    int KillFlg;
    KillFlg = 1;

    if (Gomorahold == KillFlg || CoreState == 4 || Alpha < 1.0f) {
        return;
    }

    if (NowDmgtime++ >= Dmgtime) {
        timeFlg = 0.0f;
        KillFlg = KillGomora();

        EraseCmndTarget();

        if (!KillFlg && !condition.hold && GetGomoraState(3)) {
            timeFlg = 1.0f;

            DmgCount = HP;
            NowDmgtime = 0;

            kDmgFlg = 0;

            tempState = CoreState;
            CoreState = 4;
            EraseCmndTarget();

            kAtkFlg = 2;

            StepGomoraList();
        }
    }
    else if (DmgCount - HP >= DmgWait) {
        timeFlg = 0.0f;
        KillFlg = KillGomora();

        EraseCmndTarget();

        if (!KillFlg && !condition.hold && GetGomoraState(3)) {
            timeFlg = 1.0f;

            DmgCount = HP;
            NowDmgtime = 0;

            kDmgFlg = 0;

            kAtkFlg = 1;

            StepGomoraList();

            tempState = CoreState;
            CoreState = 4;
        }
    }

    if (DmgCount < HP) {
        DmgCount = HP;
    }
}

void kyviaCore::CheckCountGomoraEX()
{
    kyviaGomora* slv;
    int i;

    if (CoreState == 4 || Alpha < 1.0f) {
        return;
    }

    if (Gomorahold < 2 && GcuntRimit <= GomoraCount) {
        if (GomoraMeter < 5 && GsCount++ == GsRimit) {
            EntryGomora();
            StartGomora();
            GsCount = 0;
            GomoraMeter++;
            Gomorahold = 1;
        }
        else if (GomoraMeter >= 5) {
            Gomorahold = 2;
        }
    }
    else {
        GomoraCount++;
    }

    if (Gomorahold == 2 && GomoraMeter && GetGomoraState(1)) {
        GomoraMeter = 0;
        GomoraCount = 0;
        NowDmgtime += 1200;
        slv = (kyviaGomora*)slaveCtrl[0];
        for (i = 0; i < 5; i++) {
            slv->NextGList();
            slv++;
        }
    }
}

void kyviaCore::SetCoreState(int ste)
{
    switch (ste) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
        break;
    case 7:

        if (CoreState != 7) {
            FadeInGomora();
            CoreState = 7;
            if (!Myattribute) {
                if (Aura) {
                    Aura->pauseFlag = 0;
                }
            }
            else if (Aura2) {
                Aura2->pauseFlag = 0;
            }
        }
        FadeFlg = 0;
        break;
    case 8:
        if (CoreState != 8 && CoreState != 6) {
            tempState = CoreState;
            timeFlg = 0.0f;
            EraseCmndTarget();
            CoreState = 8;
            FadeOutGomora();
        }
        FadeFlg = 0;
        break;
    }

    CoreState = ste;
}

int kyviaCore::GetActNum()
{
    int check = 0;

    unsigned char Gcheck = GetGomoraState(0);

    if (actNum == 0 || actNum == 14) {
        check = 1;
    }

    return check && Gcheck;
}

void kyviaCore::ActionEnd()
{
    endFlg = 1;
    NO++;
}

void kyviaCore::ActionDecision()
{
    int CharFlg;

    CharFlg = ccRand() % 15;
    targetChar = SelectTarget(CharFlg, 999999.0f);
}

// Spline path, one segment per timeMode
void kyviaCore::SwitchActionPattern()
{
    switch (CoreState) {
    case 0:
        break;
    case 4:

        ThinkESCAPE();
        break;
    case 6:
    case 7:
    case 8:

        return;
    case 10:
        break;
    }

    if (!KyviaExFlg) {
        if (time > 1.0f) {
            time = 0.0f;
            timeMode++;
            if (CoreState == 4) {
                EscapeCou++;
            }
            ThinkLock = 1;
        }

        switch (timeMode) {
        case 1:

            MoveSpline(SpVec1, SpVec1, SpVec2, SpVec3);
            break;
        case 2:

            MoveSpline(SpVec1, SpVec2, SpVec3, SpVec4);
            break;
        case 3:

            MoveSpline(SpVec2, SpVec3, SpVec4, SpVec4);
            break;
        case 4:

            SetSpPoint();
            timeMode = 1;
            break;
        }

        if (timeFlg) {
            time += timeCount;
        }
    }
    else {
        EscapeCou = 2;
    }
}

// Catmull-Rom through the four points at time
void kyviaCore::MoveSpline(float* point1, float* point2, float* point3, float* point4)
{
    sceVu0FVECTOR bVec;
    float T2;
    float T3;
    sceVu0FMATRIX mat;

    T2 = time * time;
    T3 = T2 * time;
    sceVu0UnitMatrix(mat);

    bVec[0] = -0.5f * T3 + T2 - 0.5f * time;
    bVec[1] = 1.0f + (1.5f * T3 + -2.5f * T2);
    bVec[2] = 0.5f * time + (-1.5f * T3 + 2.0f * T2);
    bVec[3] = 0.5f * T3 - 0.5f * T2;

    sceVu0CopyVector(mat[0], point1);
    sceVu0CopyVector(mat[1], point2);
    sceVu0CopyVector(mat[2], point3);
    sceVu0CopyVector(mat[3], point4);

    sceVu0ApplyMatrix(pos, mat, bVec);

    pos[3] = 1.0f;
}

void kyviaCore::SetEnterPos(float* Setpos)
{
    sceVu0CopyVector(DiscPos, Setpos);
}

// Random target near DiscPos, then one of three offset patterns
void kyviaCore::SetSpPoint()
{
    sceVu0FVECTOR InitPos;
    sceVu0FVECTOR NewPos;
    sceVu0FVECTOR SetP;
    sceVu0FMATRIX InitMat;

    sceVu0UnitMatrix(InitMat);
    ZERO_VECTOR(InitPos);
    ZERO_VECTOR(SetP);

    InitPos[1] = fabs(ccRandF(350.0f)) + fabs(ccRandF(150.0f));

    sceVu0ApplyMatrix(InitPos, InitMat, InitPos);
    sceVu0AddVector(NewPos, InitPos, DiscPos);

    sceVu0CopyVector(SpVec1, pos);
    sceVu0CopyVector(SpVec2, NewPos);
    sceVu0CopyVector(SpVec3, NewPos);
    sceVu0CopyVector(SpVec4, NewPos);

    MovePattern = abs(ccRand() % 3);

    switch (MovePattern) {
    case 0:
        SetP[0] = fabs(ccRandF(650.0f));
        SetP[1] = fabs(ccRandF(100.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec2, SpVec2, SetP);

        SetP[0] = -100.0 + fabs(ccRandF(650.0f));
        SetP[1] = -50.0 + -1.0 * fabs(ccRandF(300.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec3, SpVec3, SetP);

        SetP[0] = ccRandF(450.0f);
        SetP[1] = fabs(ccRandF(100.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec4, SpVec4, SetP);
        break;

    case 1:
        SetP[0] = ccRandF(650.0f);
        SetP[1] = -1.0 * fabs(ccRandF(700.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec2, SpVec2, SetP);

        SetP[0] = 100.0 + fabs(ccRandF(450.0f));
        SetP[1] = fabs(ccRandF(100.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec3, SpVec3, SetP);

        SetP[0] = -100.0 + fabs(ccRandF(450.0f));
        SetP[1] = -50.0 + -1.0 * fabs(ccRandF(500.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec4, SpVec4, SetP);

        break;

    case 2:
        SetP[0] = fabs(ccRandF(600.0f));
        SetP[1] = -1.0 * fabs(ccRandF(800.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec2, SpVec2, SetP);

        SetP[0] = ccRandF(650.0f);
        SetP[1] = fabs(ccRandF(100.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec3, SpVec3, SetP);

        SetP[0] = -100.0 + fabs(ccRandF(650.0f));
        SetP[1] = -50.0 + -1.0 * fabs(ccRandF(700.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec4, SpVec4, SetP);

        break;

    default:
        SetP[0] = ccRandF(650.0f);
        SetP[1] = -1.0 * fabs(ccRandF(500.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec2, SpVec2, SetP);

        SetP[0] = ccRandF(650.0f);
        SetP[1] = 50.0 + fabs(ccRandF(100.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec3, SpVec3, SetP);

        SetP[0] = -100.0 + fabs(ccRandF(450.0f));
        SetP[1] = -50.0 + -1.0 * fabs(ccRandF(600.0f));
        SetP[2] = fabs(ccRandF(100.0f));
        sceVu0AddVector(SpVec4, SpVec4, SetP);
        break;
    }
}

void kyviaCore::Slave()
{
    for (int i = 0; i < 4; i++) {
        if (slaveNum[i]) {
            kyviaGomora* slv = static_cast<kyviaGomora*>(slaveCtrl[i]);
            for (int sn = 0; sn < slaveNum[i]; sn++) {
                slv->Main();
                slv++;
            }
        }
    }
}

int kyviaCore::EntrySlave(int sn, int on)
{
    int ret;
    kyviaGomora* slv;
    int i;
    ret = -1;

    slv = (kyviaGomora*)slaveCtrl[sn];
    for (i = 0; i < slaveNum[sn]; i++) {
        if (slv->CheckExit()) {
            if (!KyviaExFlg) {
                slv->SetMasterPos(&pos);
            }
            else {
                slv->SetMasterPos(&GomoraKpos);
            }
            slv->OffExit();
            slv->Order(on);

            ret = slv->CheckSlaveID();
            break;
        }
        slv++;
    }

    return ret;
}

kyviaGomora* kyviaCore::GetGomoraTbl()
{
    return (kyviaGomora*)slaveCtrl[0];
}

void kyviaCore::StepGomoraList()
{
    kyviaGomora* slv = GetGomoraTbl();
    int i;

    for (i = 0; i < 5; i++) {
        slv->NextGList();
        slv++;
    }
}

void kyviaCore::StepAllGomoraList()
{
    kyviaGomora* slv;
    int i;
    slv = (kyviaGomora*)slaveCtrl[0];

    for (i = 0; i < 5; i++) {
        slv->ListStepUp(DeadCount);
        slv->KyviaStep++;
        slv++;
    }
}

// Returns how many slaves had not exited
int kyviaCore::KillGomora()
{
    int DeadCou;
    int i;
    int voiceFlg;
    kyviaGomora* slv;
    DeadCou = 0;
    voiceFlg = 1;

    GomoraCount = 0;
    Gomorahold = 0;
    GomoraMeter = 0;

    slv = (kyviaGomora*)slaveCtrl[0];
    for (i = 0; i < slaveNum[0]; i++) {
        if (!slv->CheckExit()) {
            if (slv->state != 2 && slv->state != 3) {
                slv->HP = 0;
                slv->ChangeAction(14, 2, 4);
                slv->DeadVoiceFlg = 0;
                if (voiceFlg) {
                    ccSeOn3DNote(0xC2, pos, 0x30);
                    voiceFlg = 0;
                }
            }

            DeadCou++;
        }
        slv++;
    }

    return DeadCou;
}

int kyviaCore::AtkGomora()
{
    int DeadCou;
    kyviaGomora* slv;
    int i;

    DeadCou = 0;
    slv = (kyviaGomora*)slaveCtrl[0];
    for (i = 0; i < slaveNum[0]; i++) {
        if (slv->state != 2 && slv->state != 3) {
            slv->TmpAtkFlg = 1;
        }

        slv++;
    }

    return DeadCou;
}

void kyviaCore::FadeOutGomora()
{
    kyviaGomora* slv;
    int i;
    slv = (kyviaGomora*)slaveCtrl[0];
    for (i = 0; i < slaveNum[0]; i++) {
        if (slv->state != 2 && slv->state != 3) {
            slv->SetGomoraState(6);
        }

        slv++;
    }
}

void kyviaCore::FadeInGomora()
{
    kyviaGomora* slv;
    int i;
    slv = (kyviaGomora*)slaveCtrl[0];
    for (i = 0; i < slaveNum[0]; i++) {
        if (slv->state != 2 && slv->state != 3) {
            slv->SetGomoraState(5);
        }

        slv++;
    }
}

// Revives the first dead slave; skips attribute 4
void kyviaCore::EntryGomora()
{
    kyviaGomora* slv;
    int i;

    slv = (kyviaGomora*)slaveCtrl[0];

    for (i = 0; i < slaveNum[0]; i++) {
        if (slv->GetAttribute() == 4) {
            slv++;

            continue;
        }

        if (slv->state == 2 || slv->state == 3) {
            slv->SetDiscPos(DiscPos);
            NowGomoraNum = EntrySlave(0, 1);

            return;
        }

        slv++;
    }
}

void kyviaCore::StartGomora()
{
    kyviaGomora* slv;
    slv = (kyviaGomora*)slaveCtrl[0];
    if (slv[NowGomoraNum].GetAttribute() != 4) {
        slv[NowGomoraNum].Start();
    }
}

int kyviaCore::CheckGomoraSkillAct(int ID)
{
    kyviaGomora* slv = (kyviaGomora*)slaveCtrl[0];
    int i;
    for (i = 0; i < slaveNum[0]; i++) {
        if (i != ID && slv->CheckActNum() == 4) {
            return 1;
        }

        slv++;
    }

    return 0;
}

static kyviaCore* pc_core(ccTscb* t)
{
    if (!t || !PC_KyviaBody || !PC_KyviaCore || t->GetPointer<ccBoss>(1) != PC_KyviaBody) {
        return 0;
    }
    return PC_KyviaCore;
}

// Which of Kyvia's parts c is (0 its core, 1-5 its minions; -1 none), and part n.
int PC_KyviaPartOf(ccTscb* t, ccChar* c)
{
    kyviaCore* core = pc_core(t);
    if (!core || !c) {
        return -1;
    }
    if (c == (ccChar*)core) {
        return 0;
    }
    kyviaGomora* g = core->GetGomoraTbl();
    for (int i = 0; g && i < core->slaveNum[0] && i < 5; i++) {
        if (c == (ccChar*)&g[i]) {
            return i + 1;
        }
    }
    return -1;
}

ccChar* PC_KyviaPartChar(ccTscb* t, int n)
{
    kyviaCore* core = pc_core(t);
    if (!core || n < 0 || n > 5) {
        return 0;
    }
    if (n == 0) {
        return core;
    }
    kyviaGomora* g = core->GetGomoraTbl();
    return g && n <= core->slaveNum[0] ? (ccChar*)&g[n - 1] : 0;
}

// boss.cpp ChangeAction: a part of the server's Kyvia changes only by the server's order (or
// back to its rest).
bool PC_KyviaPartBlocks(ccBoss* b, short n)
{
    if (n == 0 || s_kyNet || !PC_KyviaFollows()) {
        return false;
    }
    return eventMng && PC_KyviaPartOf(eventMng->bossTscb, b) >= 0;
}

// Its part b where the server's is (eased between its places, every other tick).
void PC_KyviaEase(ccBoss* b)
{
    if (!PC_KyviaFollows() || !eventMng) {
        return;
    }
    int n = PC_KyviaPartOf(eventMng->bossTscb, b);
    if (n == 0 && getenv("IMOQ_LOG_KYVIA")) { // (where its core, Kite and the disc are, every 300 ticks)
        static int tick;
        if (tick++ % 300 == 0) {
            ccChar* kite = ccPartyManager.GetMemberChar(0);
            EVENTAREAB8* map = (EVENTAREAB8*)worldman->eventmap;
            ps2_log("[combat] Kyvia's core at %.0f,%.0f,%.0f (server %.0f,%.0f,%.0f%s), exit %d state %d act %d; Kite at %.0f,%.0f,%.0f (P %.0f,%.0f); disc %.0f,%.0f,%.0f frame %d moving %d",
                b->pos[0], b->pos[1], b->pos[2], s_kyTo[0][0], s_kyTo[0][1], s_kyTo[0][2], s_kyHas[0] ? "" : ", none yet", b->CheckExit(), ((kyviaCore*)b)->CoreState,
                b->CheckActNum(), kite ? kite->pos[0] : 0.0f, kite ? kite->pos[1] : 0.0f, kite ? kite->pos[2] : 0.0f, kite ? kite->posP[0] : 0.0f, kite ? kite->posP[1] : 0.0f,
                map->discPrevPos[0], map->discPrevPos[1], map->discPrevPos[2], (int)map->discAnm->frameNow, map->IsMove());
        }
    }
    if (n < 0 || !s_kyHas[n]) {
        return;
    }
    for (int k = 0; k < 3; k++) {
        s_kyAt[n][k] += (s_kyTo[n][k] - s_kyAt[n][k]) * 0.5f;
        b->pos[k] = s_kyAt[n][k];
    }
    ccTransPosW2P(b->posP, b->pos);
}

void PC_KyviaPart(ccTscb* t, int n, float x, float y, float z)
{
    if (!pc_core(t) || n < 0 || n > 5) {
        return;
    }
    s_kyTo[n][0] = x;
    s_kyTo[n][1] = y;
    s_kyTo[n][2] = z;
    if (!s_kyHas[n]) {
        s_kyAt[n][0] = x;
        s_kyAt[n][1] = y;
        s_kyAt[n][2] = z;
        s_kyHas[n] = true;
    }
}

// The server's order for Kyvia's part n (boss_kyvia.rs `part_order`): 1 it comes out (a minion:
// its list in bits 4-7, its level's lists in 8-11), 2 an action (bits 4-11), 3 the core escapes
// (bits 4-7 the body's call), 4 it is back with its shield (bits 4-7).
void PC_KyviaLeaf(ccTscb* t, int n, int what)
{
    kyviaCore* core = pc_core(t);
    ccBoss* part = core ? (ccBoss*)PC_KyviaPartChar(t, n) : 0;
    if (!part) {
        return;
    }
    s_kyNet = true;
    switch (what & 15) {
    case 1:
        s_kyHas[n] = false;
        if (n == 0) {
            if (!PC_Kyvia04Enter() && core->CheckExit()) {
                core->OffExit();
                core->Order(1);
                core->SetEnterPos(((EVENTAREAB8*)worldman->eventmap)->discPrevPos);
            }
        }
        else {
            kyviaGomora* g = (kyviaGomora*)part;
            if (!g->CheckExit() && g->CheckActNum() == 14) {
                // (still fading from its death here: the server's is over)
                g->ResetData();
                g->OnExit();
            }
            if (g->CheckExit()) {
                g->ListStepUp((what >> 8) & 15);
                g->NowListNum = (short)((what >> 4) & 15);
                g->SetDiscPos(core->DiscPos);
                g->SetMasterPos(core->KyviaExFlg ? &core->GomoraKpos : &core->pos);
                g->OffExit();
                g->Order(1);
                core->NowGomoraNum = n - 1;
                if (g->GetAttribute() != 4) {
                    g->Start();
                }
            }
        }
        break;
    case 2:
        if (!part->CheckExit()) {
            int act = (what >> 4) & 0xFF;
            if (part->CheckActNum() == 14 && act != 14) {
                break; // (its death plays out here: the core's ends with the disc moving on)
            }
            if (act == 14) {
                part->HP = 0;
                part->ClearCondition();
            }
            part->ChangeAction((short)act, 3, 4);
        }
        break;
    case 3:
        if (n == 0) {
            core->timeFlg = 0.0f;
            core->KillGomora();
            core->EraseCmndTarget();
            core->timeFlg = 1.0f;
            core->DmgCount = core->HP;
            core->NowDmgtime = 0;
            core->kDmgFlg = 0;
            core->tempState = core->CoreState;
            core->CoreState = 4;
            core->kAtkFlg = (short)((what >> 4) & 15);
            core->StepGomoraList();
        }
        break;
    case 4:
        if (n == 0) {
            core->CoreState = 0;
            if (core->ThinkProccess) {
                core->timeCount = core->TempTime;
            }
            core->ThinkProccess = 0;
            core->Alpha = 0.0f;
            core->Myattribute = ((what >> 4) & 15) ? 0 : 1; // (ChangeAttribute turns it over)
            core->ChangeAttribute();
            core->ChangeAction(0, 0, 4);
        }
        break;
    }
    s_kyNet = false;
}

#include "pc_text.h"
#include "source/kyviaCore_registry.inc"
