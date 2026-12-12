#include "source/kyviaGomora.h"
#include "source/kyviaCore.h"
#include "source/calc.h"
#include "stdlib.h"
#include "source/sndlib.h"
#include "source/particle.h"
#include "system/system.h"
#include "source/party.h"
#include "source/menu.h"
#include "source/gamectrl.h"
#include "source/bosscam.h"
#include "system/libccs2.h"
#include "system/libccs.h"
#include "source/player.h"
#include "math.h"
#include "source/common.h"
#include "source/effect.h"
#include "source/skill.h"
#include <iterator>

bool PC_KyviaFollows();
void PC_KyviaEase(ccBoss* boss);

static signed short GomoList1_1[5] = { 3, 3, 3, 2, 0 };
static signed short GomoList1_2[5] = { 0, 1, 1, 1, 2 };
static signed short GomoList1_3[5] = { 3, 3, 0, 1, 2 };
static signed short GomoList2_11[5] = { 3, 3, 3, 4, 4 };
static signed short GomoList2_12[5] = { 0, 3, 3, 3, 4 };
static signed short GomoList2_21[5] = { 1, 3, 3, 3, 4 };
static signed short GomoList2_22[5] = { 0, 3, 3, 3, 4 };
static signed short GomoList2_23[5] = { 0, 0, 3, 3, 1 };
static signed short GomoList3_11[5] = { 3, 3, 3, 4, 4 };
static signed short GomoList3_12[5] = { 1, 1, 3, 4, 4 };
static signed short GomoList3_21[5] = { 1, 3, 3, 3, 4 };
static signed short GomoList3_22[5] = { 0, 3, 3, 4, 4 };
static signed short GomoList3_31[5] = { 3, 3, 3, 3, 3 };
static signed short GomoList3_32[5] = { 0, 3, 3, 3, 4 };
static signed short GomoList3_33[5] = { 0, 3, 3, 1, 1 };
static signed short GomoList4_11[5] = { 3, 3, 3, 4, 4 };
static signed short GomoList4_12[5] = { 0, 3, 3, 4, 4 };
static signed short GomoList4_21[5] = { 1, 3, 3, 3, 4 };
static signed short GomoList4_22[5] = { 0, 3, 3, 3, 4 };
static signed short GomoList4_23[5] = { 0, 3, 3, 3, 1 };
static signed short GomoList4_EX_1[5] = { 3, 3, 3, 4, 4 };
static signed short GomoList4_EX_2[5] = { 1, 3, 3, 4, 4 };
static signed short* Gomora1[4] = { GomoList1_1, GomoList1_2, GomoList1_3, 0 };
static signed short* Gomora2_1[4] = { GomoList2_11, GomoList2_11, GomoList2_12, 0 };
static signed short* Gomora2_2[4] = { GomoList2_21, GomoList2_22, GomoList2_23, 0 };
static signed short* Gomora3_1[3] = { GomoList3_11, GomoList3_12, 0 };
static signed short* Gomora3_2[3] = { GomoList3_21, GomoList3_22, 0 };
static signed short* Gomora3_3[4] = { GomoList3_31, GomoList3_32, GomoList3_33, 0 };
static signed short* Gomora4_1[4] = { GomoList4_11, GomoList4_12, GomoList2_21, 0 };
static signed short* Gomora4_2[4] = { GomoList4_21, GomoList4_22, GomoList4_23, 0 };
static signed short* Gomora4_3[4] = { GomoList2_21, GomoList2_22, GomoList2_23, 0 };
static signed short* Gomora4_EX[4] = { GomoList4_EX_1, GomoList4_EX_2, GomoList4_EX_2, 0 };
static signed short** AllGomoraList_1[2] = { Gomora1, 0 };
static signed short** AllGomoraList_2[3] = { Gomora2_1, Gomora2_2, 0 };
static signed short** AllGomoraList_3[4] = { Gomora3_1, Gomora3_2, Gomora3_3, 0 };
static signed short** AllGomoraList_4[5] = { Gomora4_1, Gomora4_2, Gomora4_3, Gomora4_EX, 0 };
static signed short Skill_VARIOUS[7] = { 156, 157, 158, 159, 160, 161, 162 };
static signed short Skill_DOWNER[12] = { 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174 };

struct Vec4 {
    float v[4];
};

inline void CopyVec4(float* d, float* s)
{
    *(Vec4*)d = *(Vec4*)s;
}

static const char* kyviaGomoraAnmTbl[15] = {
    "ANM_ex0gnut0", "ANM_ex0gdmg0", "ANM_ex0gdmg0", "ANM_ex0gatc0", "ANM_ex0gmag0", 0, 0, 0, 0, 0, 0, "ANM_ex0gnut0", 0, 0, "ANM_ex0gmag0",
};

static void ccThkyviaGomoraDelete(void* bs)
{
    delete (kyviaGomora*)bs;
}

// Unlinked; retail's records name only its delete callback.
void ccThkyviaGomora(ccTscb* tscb)
{
    kyviaGomora* bs;

    bs = new kyviaGomora;
    tscb->func = ccThkyviaGomoraDelete;
    tscb->tmng = bs;
    tscb->SetParam(1, bs);
    do {
        tscb->Breath(1);
        bs->Main();
    } while (!bs->CheckExit());
}

void kyviaGomora::InitData()
{
    ripusNUM = 0;
    StFlg = 1;
    Alpha = 0.0f;
    endFlg = 1;
    NO = 0;
    time = 0.0f;
    timeCount = 0.005f;
    timeFlg = 0;
    timeMode = 1;
    state = 2;
    CorePos = 0;
    EnyFlg = 1;
    Enyint = 0;
    Enyfloat = 0.0f;
    AFcou = 0;
    AFtiming = 2;
    AtkWait = 0;
    AtkTime = 0;
    TmpAtkFlg = 0;
    AtkFlg = 0;
    DpCou = 0;
    NowListNum = 0;
    MyAuraGp = 0;
    AuraLv = 0;
    DeadVoiceFlg = 1;
    StopMoveCount = 0;
    KyviaLV = 0;
    KyviaStep = 1;
    KyviaExFlg = 0;

    ZERO_VECTOR(QuakeVector);

    ZERO_VECTOR(SpVec1);
    ZERO_VECTOR(SpVec2);
    ZERO_VECTOR(SpVec3);
    ZERO_VECTOR(SpVec4);

    ZERO_VECTOR(AtkVec1);
    ZERO_VECTOR(AtkVec2);
    ZERO_VECTOR(AtkVec3);
    ZERO_VECTOR(AtkVec4);
    ZERO_VECTOR(AtkVec5);
    ZERO_VECTOR(AtkVec6);
    ZERO_VECTOR(AtkVec7);
    ZERO_VECTOR(AtkVec8);
    ZERO_VECTOR(OffSet);

    t.color = 0x7B7B31;
    t.colorAlpha = 30.0f;
    t.colorSpd = 0.0f;
    t.maxFrame = 80.0f;
    t.transparency = 0.5f;
    t.transSpd = -0.02f;

    ZERO_VECTOR(HitOffSet);
    HitOffSet[2] = -200.0f;

    QuakeVector[0] = 10.0f;
    QuakeVector[1] = 10.0f;
    QuakeVector[2] = 20.0f;

    SetBaseParam(ccGetBossParam(0x10), &param);
}

void kyviaGomora::ResetData()
{
    StFlg = 1;
    Alpha = 0.0f;

    NO = 0;
    time = 0.0f;
    timeCount = 0.005f;
    timeFlg = 0;
    timeMode = 1;
    state = 2;

    endFlg = 0;
    EnyFlg = 1;
    Enyint = 0;
    Enyfloat = 0.0f;
    endFlg = 1;
    CorePos = 0;
    AFcou = 0;
    AFtiming = 3;
    AtkWait = 0;
    TmpAtkFlg = 0;
    AtkFlg = 0;
    DpCou = 0;
    MyAuraGp = 0;
    AuraLv = 0;
    StopMoveCount = 0;
    DeadVoiceFlg = 1;

    ZERO_VECTOR(SpVec1);
    ZERO_VECTOR(SpVec2);
    ZERO_VECTOR(SpVec3);
    ZERO_VECTOR(SpVec4);
}

void kyviaGomora::KyviaExModeOn_G()
{
    KyviaExFlg = 1;

    switch (MyAttribute) {
    case 0:
    case 1:
    case 2:
        break;

    case 3:
        AtkWait = 90;
        AtkTime = AtkWait;
        break;
    }
}

void kyviaGomora::GomoraInit(int kLv)
{
    switch (kLv) {
    case 1:
        actAnmTbl = kyviaGomoraAnmTbl;

        ccsc = ccStream::GetCCSAdrs("x01");

        MasterList = AllGomoraList_1[0];
        KyviaLV = kLv;
        break;
    case 2:
        actAnmTbl = kyviaGomoraAnmTbl;

        ccsc = ccStream::GetCCSAdrs("x02");

        MasterList = AllGomoraList_2[0];
        KyviaLV = kLv;
        break;
    case 3:
        actAnmTbl = kyviaGomoraAnmTbl;

        ccsc = ccStream::GetCCSAdrs("x03");

        MasterList = AllGomoraList_3[0];
        KyviaLV = kLv;
        break;
    case 4:
        actAnmTbl = kyviaGomoraAnmTbl;

        ccsc = ccStream::GetCCSAdrs("x04");

        MasterList = AllGomoraList_4[0];
        KyviaLV = kLv;
        break;
    }

    ZERO_VECTOR(pos);
    ZERO_VECTOR(dirc);

    dirc[0] = 1.5707964f;

    clump = 0;

    anm = new ccAnm;
    anm->SetAnm(ccsc, "ANM_ex0gnut0", 0);
    ChangeAction(0, 0, 4);

    anmw = new ccAnm;
    anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);

    bossCamSW = 0;
}

int kyviaGomora::GetAttribute()
{
    signed short* List;

    List = MasterList[NowListNum];
    if (!List) {
        NowListNum = 0;
        List = MasterList[NowListNum];
    }
    return List[slaveID];
}

// Set up by attribute; starts at the core or a departure path
int kyviaGomora::StartInit()
{
    int flg;
    int n;
    sceVu0FVECTOR DmyPos;

    GomoraList = MasterList[NowListNum];
    MyAttribute = GomoraList[slaveID];

    switch (MyAttribute) {
    case 0:
        if (KyviaLV == 1) {
            SetBaseParam(ccGetBossParam(0x10), &param);
            AtkWait = 270;
            ripusNUM = 200;
        }
        if (KyviaLV == 2) {
            SetBaseParam(ccGetBossParam(0x14), &param);
            AtkWait = 390;
            ripusNUM = 400;
        }
        if (KyviaLV == 3) {
            SetBaseParam(ccGetBossParam(0x18), &param);
            AtkWait = 360;
            ripusNUM = 600;
        }
        if (KyviaLV == 4) {
            SetBaseParam(ccGetBossParam(0x1C), &param);
            AtkWait = 360;
            ripusNUM = 600;
        }

        AtkTime = AtkWait;
        break;
    case 1:

        if (KyviaLV == 1) {
            SetBaseParam(ccGetBossParam(0x11), &param);
        }
        if (KyviaLV == 2) {
            SetBaseParam(ccGetBossParam(0x15), &param);
        }
        if (KyviaLV == 3) {
            SetBaseParam(ccGetBossParam(0x19), &param);
        }
        if (KyviaLV == 4) {
            SetBaseParam(ccGetBossParam(0x1D), &param);
        }
        AtkWait = 270;
        AtkTime = AtkWait;
        break;
    case 2:

        if (KyviaLV == 1) {
            SetBaseParam(ccGetBossParam(0x12), &param);
        }
        if (KyviaLV == 2) {
            SetBaseParam(ccGetBossParam(0x16), &param);
        }
        if (KyviaLV == 3) {
            SetBaseParam(ccGetBossParam(0x1A), &param);
        }
        if (KyviaLV == 4) {
            SetBaseParam(ccGetBossParam(0x1E), &param);
        }
        AtkWait = 600;
        AtkTime = AtkWait;
        break;
    case 3:

        if (KyviaLV == 1) {
            SetBaseParam(ccGetBossParam(0x13), &param);
        }
        if (KyviaLV == 2) {
            SetBaseParam(ccGetBossParam(0x17), &param);
        }
        if (KyviaLV == 3) {
            SetBaseParam(ccGetBossParam(0x1B), &param);
        }
        if (KyviaLV == 4) {
            SetBaseParam(ccGetBossParam(0x1F), &param);
        }
        AtkWait = 150;
        AtkTime = AtkWait;
        break;
    case 4:

        ResetData();

        OnExit();
        return 0;
    }

    OnDraw();
    n = 1;
    state = 1;

    targetChar = RndTarget();

    ChangeAction(0, 1, 4);

    ZERO_VECTOR(DmyPos);
    DmyPos[2] = 200.0f;
    sceVu0CopyVector(pos, *CorePos);

    sceVu0AddVector(DmyPos, pos, DmyPos);

    InitAfterImage(anm, 40);

    if (KyviaExFlg) {
        sceVu0FMATRIX mat;
        sceVu0FVECTOR OffSetPos;
        float Z;
        Z = ccRandF(1.5f);
        sceVu0UnitMatrix(mat);

        ZERO_VECTOR(OffSetPos);
        sceVu0RotMatrixZ(mat, mat, Z);

        OffSetPos[1] = 50.0 + fabs(ccRandF(100.0f));
        OffSetPos[0] = 0.0f;
        sceVu0ApplyMatrix(OffSetPos, mat, OffSetPos);
        sceVu0AddVector(pos, pos, OffSetPos);

        pos[2] += ccRandF(50.0f);

        sceVu0CopyVector(DiscPos, pos);
    }
    else {
        sceVu0FMATRIX mat;
        float Zrot;
        ccParticleGenerator* gp;
        flg = abs(ccRand() % 2);

        if (flg) {
            n = -n;
        }

        Zrot = ccRandF(1.5f);
        sceVu0UnitMatrix(mat);

        sceVu0CopyVector(DpVec1, *CorePos);

        ZERO_VECTOR(Departure);
        sceVu0RotMatrixZ(mat, mat, Zrot);

        Departure[2] = 50.0 + fabs(ccRandF(100.0f));
        Departure[0] = 0.0f;
        sceVu0ApplyMatrix(DpVec2, mat, Departure);
        sceVu0AddVector(DpVec2, DpVec2, *CorePos);

        Departure[2] = 100.0 + fabs(ccRandF(100.0f));
        Departure[0] = 0.0f;
        sceVu0ApplyMatrix(DpVec3, mat, Departure);
        sceVu0AddVector(DpVec3, DpVec3, *CorePos);

        Departure[2] = fabs(ccRandF(50.0f));
        Departure[0] = n * 200;
        sceVu0ApplyMatrix(DpVec4, mat, Departure);
        sceVu0AddVector(DpVec4, DpVec4, *CorePos);

        gp = new ccParticleGenerator(&GomoraGenerator[5], &GomoraGeneratorForceField[6], &GomoraGeneratorForceField[5], 0, 0);
        sceVu0CopyVector(gp->pos, DmyPos);

        startParticleGenerator(gp);
        gp = new ccParticleGenerator(&GomoraGenerator[6], &GomoraGeneratorForceField[7], &GomoraGeneratorForceField[5], 0, 0);
        sceVu0CopyVector(gp->pos, DmyPos);

        startParticleGenerator(gp);
    }

    timeMode = 1;
    return 1;
}

kyviaGomora::kyviaGomora()
{
    InitData();
}

kyviaGomora::~kyviaGomora()
{
    if (clump) {
        delete clump;
    }

    delete anm;
    delete anmw;
}

void kyviaGomora::SetGomoraState(int sta)
{
    switch (sta) {
    case 6:
        timeFlg = 0;
        tmpstate = state;
        FadeFlg = 0;
        EraseCmndTarget();
        break;

    case 5:
        FadeFlg = 0;
        break;
    }

    state = sta;
}

void kyviaGomora::Affect()
{
    signed short hp;
    signed short mhp;
    signed short p0;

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
}

static inline void ChangeActionAndSlow(ccBoss* boss, int action, int forbid, int anm)
{
    boss->ChangeAction(action, forbid, anm);
    boss->SpdDown(0.0f, 5.0f);
}

void kyviaGomora::Action()
{
    ccParticleGenerator* gp;
    sceVu0FVECTOR OffSet;
    sceVu0FVECTOR DeadVec;

    switch (actNum) {
    case 0:
        break;
    case 1:
        switch (actProccess) {
        case 0:
            ccSeOn3DNote(0xC2, pos, 0x3C);
            actProccess++;
            break;
        case 1:
            break;
        }

        if (anmStatus) {
            ChangeAction(0, 0, 4);
        }

        SpdDown(0.0f, 5.0f);
        break;
    case 2:
        switch (actProccess) {
        case 0:
            actProccess++;
            break;
        case 1:
            break;
        }

        if (anmStatus) {
            ChangeAction(0, 0, 4);
        }

        SpdDown(0.0f, 5.0f);
        break;
    case 3:
        if (actProccess) {
            dirc[1] -= 0.3f;
        }

        if (dirc[1] > 3.1415927f) {
            dirc[1] -= 6.2831855f;
        }

        if (dirc[1] < -3.1415927f) {
            dirc[1] += 6.2831855f;
        }

        if (actProccess >= 2 && ccCheckTarget(targetChar)) {
            targetChar->EntryAffect(this, 5, -1, 0, 0);
        }

        switch (actProccess) {
        case 0:
            actProccess = 1;
            Enyfloat = time;
            Enyint = 0;
            break;
        case 1:
            if (actCount++ == slaveID * 5) {
                targetChar = RndTarget();
                if (ccCheckTarget(targetChar)) {
                    bodyHit.HitDisable();
                    actProccess++;
                    AtkTmpFLg = 1;
                    actCount = 0;
                    sceVu0CopyVector(AtkTarPos, targetChar->pos);
                    AtkTarBase = targetChar->base;
                }
                else {
                    Enyint = 7;
                }
            }
            break;
        case 2:
            if (time > 1.0f) {
                time = 0.0f;
                Enyint++;
            }

            switch (Enyint) {
            case 0:
                time = 0.0f;
                Enyint++;
                EraseCmndTarget();
                if (ccCheckTarget(targetChar)) {
                    SetAtkPoint();
                    ccSeOn3DNote(0x40, pos, 0x37);
                }
                else {
                    Enyint = 7;
                }
                break;
            case 1:
                MoveSpline(AtkVec1, AtkVec1, AtkVec2, AtkVec3, 0.0f);
                break;
            case 2:
                MoveSpline(AtkVec1, AtkVec2, AtkVec3, AtkVec4, 0.0f);
                break;
            case 3:
                MoveSpline(AtkVec2, AtkVec3, AtkVec4, AtkVec4, 0.0f);
                if (AtkTmpFLg && time > 0.71999997f) {
                    sceVu0CopyVector(AtkVec5, pos);
                    sceVu0CopyVector(AtkVec6, pos);
                    ZERO_VECTOR(OffSet);
                    OffSet[2] = 60.0f;
                    AtkTmpFLg = 0;
                    sceVu0AddVector(OffSet, AtkVec4, OffSet);
                    gp = new ccParticleGenerator(&GomoraGenerator[0], &GomoraGeneratorForceField[10], &GomoraGeneratorForceField[9], 0, 0);
                    sceVu0CopyVector(gp->pos, OffSet);
                    startParticleGenerator(gp);
                    if (ccCheckTarget(targetChar)) {
                        switch (KyviaLV) {
                        case 1:
                            ccBossSkillDamage(this, targetChar, 0x23);
                            break;
                        case 2:
                            ccBossSkillDamage(this, targetChar, 0x27);
                            break;
                        case 3:
                            ccBossSkillDamage(this, targetChar, 0x36);
                            break;
                        case 4:
                            ccBossSkillDamage(this, targetChar, 0x23);
                            break;
                        }

                        ccSeOn3DNote(0x1F, pos, 0x39);
                    }
                }
                break;
            case 4:
                if (actCount++ < 21) {
                    DammyBossCam->QuakeCam(QuakeVector);
                }

                MoveSpline(AtkVec5, AtkVec5, AtkVec6, AtkVec7, 0.0f);
                break;
            case 5:
                MoveSpline(AtkVec5, AtkVec6, AtkVec7, AtkVec8, 0.0f);
                break;
            case 6:
                MoveSpline(AtkVec6, AtkVec7, AtkVec8, AtkVec8, 0.0f);
                break;
            case 7:
                ChangeAction(0, 0, 4);
                Enyint = 0;
                time = Enyfloat;
                AtkFlg = 0;
                TmpAtkFlg = 0;
                bodyHit.HitEnable();
                EntryCmndTarget();
                break;
            }

            if (Enyint) {
                time += 0.12f;
            }
            break;
        }
        break;
    case 4:
        SpdDown(0.0f, 5.0f);
        dirc[1] -= 0.16f;
        if (dirc[1] > 3.1415927f) {
            dirc[1] -= 6.2831855f;
        }

        if (dirc[1] < -3.1415927f) {
            dirc[1] += 6.2831855f;
        }

        if (anmStatus) {
            ChangeAction(0, 0, 4);
        }
        break;
    case 5:
        ChangeActionAndSlow(this, 0, 1, 4);
        break;
    case 11:
        ChangeAction(0, 1, 4);
        break;
    case 12:
    case 13:
        break;
    case 14:
        sceVu0CopyVector(DeadVec, pos);
        DeadVec[2] += 250.0f;
        switch (actProccess) {
        case 0:
            ccDeleteCmnd(this);
            bodyHit.HitDisable();
            if (MyAuraGp) {
                MyAuraGp->ParticleKill();
            }

            LifeFlg = 0;
            StFlg = 0;
            actProccess++;
            gp = new ccParticleGenerator(&GomoraGenerator[1], &GomoraGeneratorForceField[0], &GomoraGeneratorForceField[2], &GomoraGeneratorForceField[4], 0);
            sceVu0CopyVector(gp->pos, DeadVec);
            startParticleGenerator(gp);
            state = 3;
            if (DeadVoiceFlg) {
                ccSeOn3DNote(0xC2, pos, 0x30);
            }
            break;
        case 1:
            if (Alpha <= 0.0f) {
                Alpha = 1.0f;
                actProccess++;
                gp = new ccParticleGenerator(&GomoraGenerator[2], &GomoraGeneratorForceField[3], &GomoraGeneratorForceField[4], 0, 0);
                sceVu0CopyVector(gp->pos, DeadVec);
                startParticleGenerator(gp);
            }
            break;
        case 2:
            ResetData();
            OnExit();
            ZERO_VECTOR(pos);
            state = 3;
            break;
        }
        break;
    default:
        ChangeAction(0, 0, 4);
        break;
    }
}

void kyviaGomora::Main()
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

            FadeGomora();

            Think();

            Action();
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
    }
}

void kyviaGomora::Move()
{
    float spd;
    float dt = PC_DtScale();
    sceVu0FVECTOR mv;
    ccTransPosW2P(posP, pos);

    if (moveSpd != 0.0f) {
        spd = moveSpd * dt;
        posP[0] += spd * sinf(moveDirc);
        posP[1] -= spd * cosf(moveDirc);
    }

    sceVu0ScaleVector(mv, moveVector, dt);
    sceVu0AddVector(posP, posP, mv);
    ccTransPosP2W(pos, posP);
    sceVu0FVECTOR hitVec;

    sceVu0CopyVector(hitVec, pos);
    hitVec[2] -= 100.0f;

    CopyVec4(bodyHit.pos, hitVec);

    if (bodyHit.CollisionDetection()) {
        sceVu0AddVector(pos, pos, bodyHit.offset);
        sceVu0AddVector(posP, posP, bodyHit.offset);
        sceVu0CopyVector(bodyHit.pos, pos);
    }
}

// Returns 1 when the departure path is finished
int kyviaGomora::DepartureMove()
{
    if (KyviaExFlg) {
        if (Alpha >= 1.0f) {
            return 1;
        }
        return 0;
    }
    if (time > 1.0f) {
        time = 0.0f;
        timeMode++;
    }

    switch (timeMode) {
    case 1:
        MoveSpline(DpVec1, DpVec1, DpVec2, DpVec3, 0.0f);
        break;

    case 2:
        MoveSpline(DpVec1, DpVec2, DpVec3, DpVec4, 0.0f);
        break;

    case 3:
        MoveSpline(DpVec2, DpVec3, DpVec4, DpVec4, 0.0f);
        break;

    case 4:
        timeFlg = 1;
        return 1;
    }

    if (timeMode < 4) {
        time += 30.0f * timeCount;
    }

    return 0;
}

void kyviaGomora::NextGList()
{
    if (MasterList[NowListNum + 1]) {
        NowListNum++;
    }
    else {
        NowListNum = 0;
    }
}

void kyviaGomora::ListStepUp(int num)
{
    switch (KyviaLV) {
    case 1:
        if (AllGomoraList_1[num]) {
            MasterList = AllGomoraList_1[num];
        }
        break;

    case 2:
        if (AllGomoraList_2[num]) {
            MasterList = AllGomoraList_2[num];
        }
        break;

    case 3:
        if (AllGomoraList_3[num]) {
            MasterList = AllGomoraList_3[num];
        }
        break;

    case 4:
        if (AllGomoraList_4[num]) {
            MasterList = AllGomoraList_4[num];
        }
        break;
    }
}

void kyviaGomora::Think()
{
    int flg;
    int Dpflg;

    AFcou++;
    if (AFcou > AFtiming) {
        AFcou = 0;
    }
    if (StFlg == 1) {
        dirc[1] -= 0.3f;
        if (dirc[1] > 3.1415927f) {
            dirc[1] -= 6.2831855f;
        }
        if (dirc[1] < -3.1415927f) {
            dirc[1] += 6.2831855f;
        }
        switch (DpCou) {
        case 0:

            flg = StartInit();
            ccSeOn3DNote(0xC1, pos, 0x38);
            if (flg) {
                DpCou = 1;
            }
            break;
        case 1:

            Alpha += 0.02f;
            if (Alpha >= 1.0f) {
                Alpha = 1.0f;
            }
            Dpflg = DepartureMove();

            if (Dpflg) {
                DpCou = 2;
            }

            break;
        case 2:

            StFlg = 0;
            SetSpPoint();
            state = 0;
            Alpha = 1.0f;
            LifeFlg = 1;
            bodyHit.radius = base->width;
            bodyHit.height = base->height;
            bodyHit.type = 0x80;
            bodyHit.mask = 0x80;
            bodyHit.mask2 = 0;
            bodyHit.HitEnable();
            ccEntryCmnd(this);
            DpCou = 3;
            timeCount = 0.005f + fabs(ccRandF(0.005f));
            StFlg = 0;

            TmpAtkFlg = 0;
            break;
        }
        return;
    }

    if (!PC_KyviaFollows()) {
        CheckCountAtkTime();
    }

    dirc[1] -= 0.08f;
    if (dirc[1] > 3.1415927f) {
        dirc[1] -= 6.2831855f;
    }
    if (dirc[1] < -3.1415927f) {
        dirc[1] += 6.2831855f;
    }
    switch (actNum) {
    case 0:

        if (ccCheckTarget(targetChar) && !condition.hold && skillStatus <= 0) {
            if (!endFlg) {
                ActionEnd();
            }

            else if (endFlg == 1) {
                ActionDecision();
            }

            MoveGomora();

            SwitchActionPattern();
        }
        else {
            StopMoveCount++;
            TargetSetting();
        }
        break;
    case 1:
    case 2:
        break;
    case 3:

        if (AFcou == AFtiming) {
            EntryAfterImage(&t);
        }
        break;
    case 4:
    case 5:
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

void kyviaGomora::TargetSetting()
{
    if (StopMoveCount == 150) {
        targetChar = RndTarget();
    }

    if (!timeFlg) {
        timeFlg = 1;
    }
}

void kyviaGomora::ActionEnd()
{
    endFlg = 1;
    NO++;
}

void kyviaGomora::ActionDecision()
{
    targetChar = RndTarget();
    endFlg = 2;
}

// Aura strengthens as the attack wait runs down
void kyviaGomora::TimeAuraCount()
{
    if (0.3 * AtkTime > AtkWait && AuraLv == 2) {
        MyAuraGp->ParticleKill();

        MyAuraGp = new ccParticleGenerator(&GomoraAuraGenerator[MyAttribute], &GomoraAuraGeneratorForceField[2], 0, 0, 0);
        MyAuraGp->SyncPos(AuraPos);

        startParticleGenerator(MyAuraGp);
        AuraLv++;
    }

    else if (0.5 * AtkTime > AtkWait && AuraLv == 1) {
        MyAuraGp->ParticleKill();

        MyAuraGp = new ccParticleGenerator(&GomoraAuraGenerator[MyAttribute], &GomoraAuraGeneratorForceField[1], 0, 0, 0);
        MyAuraGp->SyncPos(AuraPos);

        startParticleGenerator(MyAuraGp);
        AuraLv++;
    }

    else if (0.8 * AtkTime > AtkWait && AuraLv == 0) {
        MyAuraGp = new ccParticleGenerator(&GomoraAuraGenerator[MyAttribute], &GomoraAuraGeneratorForceField[0], 0, 0, 0);
        MyAuraGp->SyncPos(AuraPos);

        startParticleGenerator(MyAuraGp);
        AuraLv++;
    }
}

// Attribute: 0 ripple skill, 1/2 random item skill, 3 charge
void kyviaGomora::CheckCountAtkTime()
{
    int id;
    ccChar* pc;
    int num;

    sceVu0CopyVector(AuraPos, pos);
    AuraPos[2] += 230.0f;
    if (LifeFlg) {
        switch (actNum) {
        default:
            return;
        case 0:
        case 1:
            TimeAuraCount();
            if (AtkWait-- != 0) {
                break;
            }

            if (((kyviaCore*)master)->CheckGomoraSkillAct(slaveID)) {
                AtkWait = 60;
                break;
            }

            num = 0;
            pc = cmndPcRoot;
            for (; pc; pc = pc->GetCmndLink()) {
                num++;
            }

            if (!num) {
                AtkWait = 2;
                break;
            }

            switch (MyAttribute) {
            case 0:
                MyAuraGp->ParticleKill();
                MyAuraGp = new ccParticleGenerator(&GomoraAuraGenerator[4], &GomoraAuraGeneratorForceField[0], 0, 0, 0);
                sceVu0CopyVector(MyAuraGp->pos, AuraPos);
                startParticleGenerator(MyAuraGp);
                AtkWait = AtkTime;
                AuraLv = 0;
                effSkillStart(this, 0x127, 0, 0);
                ccSkillRequestParam(this, master, 0x127, ripusNUM);
                ChangeAction(4, 0, 4);
                MyAuraGp = 0;
                break;
            case 1:
                targetChar = RndTarget();
                MyAuraGp->ParticleKill();
                AtkWait = AtkTime;
                AuraLv = 0;
                MyAuraGp = 0;
                MyAuraGp = new ccParticleGenerator(&GomoraAuraGenerator[5], &GomoraAuraGeneratorForceField[0], 0, 0, 0);
                sceVu0CopyVector(MyAuraGp->pos, AuraPos);
                startParticleGenerator(MyAuraGp);
                id = GetRndSkill(1);
                ccItemSkillRequest(this, targetChar, id, 0);
                ChangeAction(4, 0, 4);
                MyAuraGp = 0;
                break;
            case 2:
                targetChar = RndTarget();
                MyAuraGp->ParticleKill();
                AtkWait = AtkTime;
                AuraLv = 0;
                MyAuraGp = 0;
                MyAuraGp = new ccParticleGenerator(&GomoraAuraGenerator[6], &GomoraAuraGeneratorForceField[0], 0, 0, 0);
                sceVu0CopyVector(MyAuraGp->pos, AuraPos);
                startParticleGenerator(MyAuraGp);
                id = GetRndSkill(2);
                ccItemSkillRequest(this, targetChar, id, 0);
                ChangeAction(4, 0, 4);
                MyAuraGp = 0;
                break;
            case 3:
                MyAuraGp->ParticleKill();
                MyAuraGp = new ccParticleGenerator(&GomoraAuraGenerator[7], &GomoraAuraGeneratorForceField[0], 0, 0, 0);
                sceVu0CopyVector(MyAuraGp->pos, AuraPos);
                startParticleGenerator(MyAuraGp);
                ChangeAction(3, 0, 4);
                AtkWait = AtkTime;
                AuraLv = 0;
                MyAuraGp = 0;
                break;
            }
            break;
        }
    }
}

// Falls back to the first living player
ccChar* kyviaGomora::RndTarget()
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

// type: 1 support, 2 debuff
int kyviaGomora::GetRndSkill(int atb)
{
    int NUM = 1;

    switch (atb) {
    case 1:
        NUM = Skill_VARIOUS[abs(ccRand() % std::ssize(Skill_VARIOUS))];
        break;

    case 2:
        NUM = Skill_DOWNER[abs(ccRand() % std::ssize(Skill_DOWNER))];
        break;
    }

    return NUM;
}

void kyviaGomora::MoveGomora()
{
    if (!state && !timeFlg) {
        timeFlg = 1;
    }

    if (timeFlg) {
        if (time > 1.0f) {
            time = 0.0f;
            timeMode++;
        }

        switch (timeMode) {
        case 1:
            MoveSpline(SpVec1, SpVec1, SpVec2, SpVec3, 0.0f);
            break;

        case 2:
            MoveSpline(SpVec1, SpVec2, SpVec3, SpVec4, 0.0f);
            break;

        case 3:
            MoveSpline(SpVec2, SpVec3, SpVec4, SpVec4, 0.0f);
            break;

        case 4:
            SetSpPoint();
            timeMode = 1;
            break;

        default:
            timeMode = 1;
            SetSpPoint();
            break;
        }

        time += timeCount;
    }
}

void kyviaGomora::FadeGomora()
{
    if (!timeFlg) {
        switch (state) {
        case 1:
            Alpha += 0.05f;
            if (Alpha >= 1.0f) {
                Alpha = 1.0f;
            }
            break;

        case 5:
            Alpha += 0.05f;

            if (Alpha > 1.0f) {
                if (!tmpstate) {
                    timeFlg = 1;
                    state = 0;
                    FadeFlg = 1;
                    EntryCmndTarget();
                }
                else {
                    state = tmpstate;
                    FadeFlg = 1;
                }
                Alpha = 1.0f;
            }

            break;

        case 6:
            Alpha -= 0.05f;

            if (Alpha < 0.0f) {
                Alpha = 0.0f;
                state = 4;
                FadeFlg = 1;
            }
            break;
        }
    }

    else if (actNum == 14) {
        Alpha -= 0.05f;
        if (Alpha < 0.0f) {
            Alpha = 0.0f;
        }
    }
}

void kyviaGomora::SwitchActionPattern()
{
    if (!state) {
        if (TmpAtkFlg) {
            AtkFlg = TmpAtkFlg;
        }
        if (AtkFlg) {
            ChangeAction(3, 0, 4);
        }
    }
}

// Catmull-Rom at SetT, or at time when SetT is 0
void kyviaGomora::MoveSpline(float* point1, float* point2, float* point3, float* point4, float SetT)
{
    float b1;
    float b2;
    float b3;
    float b4;
    float T2;
    float T3;

    if (0.0f == SetT) {
        SetT = time;
    }
    T2 = SetT * SetT;
    T3 = T2 * SetT;

    b1 = -0.5f * T3 + T2 - 0.5f * SetT;
    b2 = 1.0f + (1.5f * T3 + -2.5f * T2);
    b3 = 0.5f * SetT + (-1.5f * T3 + 2.0f * T2);
    b4 = 0.5f * T3 - 0.5f * T2;

    pos[0] = point1[0] * b1 + point2[0] * b2 + point3[0] * b3 + point4[0] * b4;
    pos[1] = point1[1] * b1 + point2[1] * b2 + point3[1] * b3 + point4[1] * b4;
    pos[2] = point1[2] * b1 + point2[2] * b2 + point3[2] * b3 + point4[2] * b4;
    pos[3] = 1.0f;
}

// Random point near DiscPos, then one of four offset patterns
void kyviaGomora::SetSpPoint()
{
    sceVu0FVECTOR InitPos;
    sceVu0FVECTOR NewPos;
    sceVu0FVECTOR SetP;
    sceVu0FVECTOR RndVector;
    sceVu0FMATRIX InitMat;
    int Xmove;
    int Ymove;
    int Xmove2;
    int Ymove2;
    int Xmove3;
    int Ymove3;
    ZERO_VECTOR(RndVector);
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

    MovePattern = abs(ccRand() % 4);

    switch (MovePattern) {
    case 0:

        switch (KyviaLV) {
        case 4:
            if (KyviaStep == 1) {
                Xmove = 650;
                Ymove = 100;
                Xmove2 = 650;
                Ymove2 = 200;
                Xmove3 = 350;
                Ymove3 = 100;
            }
            else {
                Xmove = 450;
                Ymove = 500;
                Xmove2 = 450;
                Ymove2 = 650;
                Xmove3 = 300;
                Ymove3 = 350;
            }
            break;
        default:

            Xmove = 650;
            Ymove = 100;
            Xmove2 = 650;
            Ymove2 = 500;
            Xmove3 = 250;
            Ymove3 = 300;
            break;
        }

        SetP[0] = 100.0 + fabs(ccRandF(Xmove));
        SetP[1] = fabs(ccRandF(Ymove));
        SetP[2] = fabs(ccRandF(10.0f));
        sceVu0AddVector(SpVec2, SpVec2, SetP);

        SetP[0] = -100.0 + -1.0 * fabs(ccRandF(Xmove2));
        SetP[1] = -100.0 + -1.0 * fabs(ccRandF(Ymove2));
        SetP[2] = fabs(ccRandF(20.0f));
        sceVu0AddVector(SpVec3, SpVec3, SetP);

        SetP[0] = fabs(ccRandF(Xmove3));
        SetP[1] = fabs(ccRandF(Ymove3));
        SetP[2] = fabs(ccRandF(10.0f));
        sceVu0AddVector(SpVec4, SpVec4, SetP);
        break;
    case 1:

        switch (KyviaLV) {
        case 4:
            if (KyviaStep == 1) {
                Xmove = 250;
                Ymove = 400;
                Xmove2 = 450;
                Ymove2 = 200;
                Xmove3 = 650;
            }
            else {
                Xmove = 350;
                Ymove = 600;
                Xmove2 = 450;
                Ymove2 = 450;
                Xmove3 = 300;
            }
            break;
        default:

            Xmove = 650;
            Ymove = 500;
            Xmove2 = 650;
            Ymove2 = 100;
            Xmove3 = 650;
            break;
        }

        SetP[0] = -100.0 + -1.0 * fabs(ccRandF(Xmove));
        SetP[1] = -1.0 * fabs(ccRandF(Ymove)) - 100.0;
        SetP[2] = fabs(ccRandF(30.0f));
        sceVu0AddVector(SpVec2, SpVec2, SetP);

        SetP[0] = 100.0 + fabs(ccRandF(Xmove2));
        SetP[1] = 50.0 + fabs(ccRandF(Ymove2));
        SetP[2] = fabs(ccRandF(20.0f));
        sceVu0AddVector(SpVec3, SpVec3, SetP);

        SetP[0] = -100.0 + -1.0 * fabs(ccRandF(Xmove3));
        SetP[1] = -150.0 + -1.0 * fabs(ccRandF(Ymove2));
        SetP[2] = fabs(ccRandF(10.0f));
        sceVu0AddVector(SpVec4, SpVec4, SetP);
        break;
    case 2:

        switch (KyviaLV) {
        case 4:
            if (KyviaStep == 1) {
                Xmove = 550;
                Ymove = 400;
                Xmove2 = 350;
                Ymove2 = 200;
                Xmove3 = 750;
                Ymove3 = 500;
            }
            else {
                Xmove = 350;
                Ymove = 600;
                Xmove2 = 250;
                Ymove2 = 450;
                Xmove3 = 300;
                Ymove3 = 550;
            }
            break;
        default:

            Xmove = 300;
            Ymove = 700;
            Xmove2 = 350;
            Ymove2 = 230;
            Xmove3 = 350;
            Ymove3 = 300;
            break;
        }

        SetP[0] = -1.0 * fabs(ccRandF(Xmove));
        SetP[1] = -1.0 * fabs(ccRandF(Ymove));
        SetP[2] = fabs(ccRandF(20.0f));
        sceVu0AddVector(SpVec2, SpVec2, SetP);

        SetP[0] = fabs(ccRandF(Xmove2));
        SetP[1] = fabs(ccRandF(Ymove2));
        SetP[2] = fabs(ccRandF(10.0f));
        sceVu0AddVector(SpVec3, SpVec3, SetP);

        SetP[0] = -100.0 + -1.0 * fabs(ccRandF(Xmove3));
        SetP[1] = -250.0 + -1.0 * fabs(ccRandF(Ymove3));
        SetP[2] = fabs(ccRandF(30.0f));
        sceVu0AddVector(SpVec4, SpVec4, SetP);
        break;
    case 3:

        switch (KyviaLV) {
        case 4:
            if (KyviaStep == 1) {
                Xmove = 550;
                Ymove = 400;
                Xmove2 = 350;
                Ymove2 = 400;
                Xmove3 = 450;
                Ymove3 = 400;
            }
            else {
                Xmove = 450;
                Ymove = 600;
                Xmove2 = 250;
                Ymove2 = 450;
                Xmove3 = 100;
                Ymove3 = 550;
            }
            break;
        default:

            Xmove = 300;
            Ymove = 200;
            Xmove2 = 250;
            Ymove2 = 400;
            Xmove3 = 250;
            Ymove3 = 200;
            break;
        }

        SetP[0] = 100.0 + fabs(ccRandF(Xmove));
        SetP[1] = fabs(ccRandF(Ymove));
        SetP[2] = fabs(ccRandF(30.0f));
        sceVu0AddVector(SpVec2, SpVec2, SetP);

        SetP[0] = -100.0 + -1.0 * fabs(ccRandF(Xmove2));
        SetP[1] = -250.0 + -1.0 * fabs(ccRandF(Ymove2));
        SetP[2] = fabs(ccRandF(40.0f));
        sceVu0AddVector(SpVec3, SpVec3, SetP);

        SetP[0] = fabs(ccRandF(Xmove3));
        SetP[1] = fabs(ccRandF(Ymove3));
        SetP[2] = fabs(ccRandF(30.0f));
        sceVu0AddVector(SpVec4, SpVec4, SetP);
        break;
    }
}

// Attack path from the current position to AtkTarPos
void kyviaGomora::SetAtkPoint()
{
    sceVu0FVECTOR RndVec;

    ZERO_VECTOR(RndVec);

    sceVu0CopyVector(AtkVec1, pos);
    sceVu0CopyVector(AtkVec2, pos);
    sceVu0CopyVector(AtkVec3, pos);
    sceVu0CopyVector(AtkVec7, pos);
    sceVu0CopyVector(AtkVec8, pos);

    sceVu0CopyVector(AtkVec4, AtkTarPos);
    sceVu0CopyVector(AtkVec5, AtkTarPos);
    sceVu0CopyVector(AtkVec6, AtkTarPos);

    AtkVec3[0] += ccRand() % 4 * 15;
    AtkVec3[1] += ccRand() % 4 * 15;
    AtkVec3[2] += abs(ccRand() % 6) * 8;

    AtkVec4[2] -= AtkTarBase->height / 2.0f;

    sceVu0AddVector(AtkVec4, AtkVec4, RndVec);
    sceVu0CopyVector(AtkVec5, AtkVec4);
    sceVu0CopyVector(AtkVec6, AtkVec4);
}

void kyviaGomora::SetDiscPos(float* POS)
{
    sceVu0CopyVector(DiscPos, POS);
}

void kyviaGomora::SetMasterPos(sceVu0FVECTOR* POS)
{
    CorePos = POS;

    sceVu0CopyVector(pos, *CorePos);
    sceVu0AddVector(pos, pos, OffSet);
}

#include "pc_text.h"
#include "source/kyviaGomora_registry.inc"
