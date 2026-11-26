// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1035 after 187
#pragma name_counter 1082 after 222
#pragma name_counter 1177 after 286
#pragma name_counter 1284 after 378
#pragma name_counter 1340 after 422
#pragma name_counter 1490 after 556
#pragma name_counter 1906 after 906
#include "cchalt.h"
#include "libvu0.h"
#include "stdlib.h"
#include "source/eventarea.h"
#include "source/boss.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/lattice.h"
#include "source/menu.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "source/areab0.h"
#include "source/effect2.h"
#include "source/bosseff.h"

static const float sPi = 3.1415927f;

inline void SetBlurFunc(ccBossBlur* b, void (*f)(float*, float*, unsigned int*))
{
    b->m_func = f;
}

class RANDDRIVEINFO {
public:
    /* 0x00 */ sceVu0FVECTOR tpos;
    /* 0x10 */ sceVu0FVECTOR tposP;
    /* 0x20 */ int proccessCnt;
    /* 0x24 */ float nextDirc;
    /* 0x28 */ int maxActCnt;
    /* 0x2C */ int afterImgCnt;
    /* 0x30 */ float speed;
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_RANDDRIVEINFO[sizeof(RANDDRIVEINFO) == 0x40 ? 1 : -1];
#endif

class ccBoss01 : public ccBoss {
public:
    /* 0x29350 */ ccClump* m_clumpx;
    /* 0x29354 */ ccClump* m_clumpw;
    /* 0x29358 */ ccAnm* m_anmw;
    /* 0x2935C */ ccLattice* m_lattice;
    /* 0x29360 */ ccDummyPosChunk* m_dmyW0;
    /* 0x29364 */ ccDummyPosChunk* m_dmyW1;
    /* 0x29368 */ ccObj* m_objDmyParent;
    /* 0x2936C */ ccEffect* m_effAfterDD;
    /* 0x29370 */ ccIBossEff* m_effForce;
    /* 0x29374 */ ccIBossEff* m_effIceBreak;
    /* 0x29378 */ ccIBossEff* m_effDead;
    /* 0x29380 */ ccAnimateObject m_animate;
    /* 0x294B0 */ ccAnimateObject m_animateDead;
    /* 0x295E0 */ ccLayer* m_revLayer;
    /* 0x295E4 */ ccBufferReverce* m_br;
    /* 0x295F0 */ ENTRYAFTERIMAGE_T m_eai;
    /* 0x29640 */ int m_stageEffId;
    /* 0x29644 */ int m_patMode;
    /* 0x29650 */ sceVu0FVECTOR m_actDirc;
    /* 0x29660 */ sceVu0FVECTOR m_actPos;
    /* 0x29670 */ RANDDRIVEINFO m_rdInfo;

    ccBoss01();
    void PreDrawAnm();
    void Action();
    void Think();
    void Affect();
    int IsValidArea(float* p);
    int ExecPatternIndex(int* _patTbl, int _index);
    void DrawCross();
    void Main();
    ~ccBoss01();
    void OnThinkNeutral();
    void OnThinkDamage();
    void OnThinkEpitaphNeutral();
    void OnThinkEpitaphWave();
    void OnThinkChase();
    void OnThinkEscape();
    void OnThinkRandDrive();
    void OnThinkReturn();
    void OnThinkWander();
    void OnThinkDash();
    void OnCrossAtk();
    void OnWaveAtk();
    void OnDataDrainAtk();
    void OnMagicAtk();

    void SetPatMode(int m);
#ifdef PC_PORT
    void RedrawThinkEff()
    {
        // primed: Think has stepped the wave since SetAnm (until then it is in its rest pose).
        if (actNum == 13 && actProccess == 1 && anm->frameNow >= 29 && m_anmw->primed) {
            m_anmw->SetMatrix_PosRotZYX(pos, dirc);
            m_anmw->Draw();
        }
        else if (actNum == 4 && actProccess == 1 && m_anmw->primed) {
            // OnWaveAtk's wave.
            m_anmw->SetMatrix_PosRotZYX(pos, dirc);
            DrawParts(m_anmw, 0);
        }
        else if (actNum == 6 && actProccess == 4 && m_effIceBreak && m_effIceBreak->m_bEnabled) {
            // OnMagicAtk's inverted screen, on every rendered frame.
            ccLayer::active = m_revLayer;
            m_br->MakePacket();
        }
    }
#endif
}; /* size 0x296b0 */
#ifdef __MWERKS__
typedef char check_size_ccBoss01[sizeof(ccBoss01) == 0x296b0 ? 1 : -1];
#endif

inline void OpenDrainMenu(ccMenuCtrl* m, int n)
{
    m->streamNum = 20;
    m->streamFlag = 1 << n;
    m->openReqNum = 0x104A;
    m->mode = 0;
    m->firstTime = 1;
}

static int boss01NormalActTbl[23] = {
    2, 30, 4, 14, 4, 14, 2, 60, 3, 2, 30, 4, 1, 2, 60, 6, 1000, 2, 30, 16, 6, 500, -1,
};

static int boss01SuperActTbl[40] = {
    2, 30, 15, 2, 60, 4, 14, 4, 14, 2, 60, 6, 500, 6, 1000, 2, 30, 16, 2, 120, 4, 1, 2, 30, 6, 1000, 2, 30, 16, 2, 30, 3, 2, 120, 4, 14, 3, 2, 100, -1,
};

static int boss01EpitaphActTbl[25] = {
    3, 2, 30, 11, 150, 2, 30, 7, 4, 1, 2, 30, 6, 1500, 3, 2, 30, 10, 3, 7, 4, 1, 2, 30, -1,
};

inline void ccBoss01::SetPatMode(int m)
{
    int* tbl[3] = { boss01NormalActTbl, boss01SuperActTbl, boss01EpitaphActTbl };

    SetPatternTbl(tbl[m]);
    ExecPatternIndex(patTbl, 0);
    m_patMode = m;
}

static char* Boss01AnmTbl[22] = {
    "ANM_ex11nut0",
    "ANM_ex11dmg0",
    "ANM_ex11dmg1",
    "ANM_ex11atc0",
    "ANM_ex11atc1",
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    "ANM_ex1xnut0",
    "ANM_ex1xatc0",
    "ANM_ex1xdea0",
    0,
    0,
    0,
    0,
    0,
    0,
    0,
};

static void ccThBoss01Delete(void* bs)
{

    delete (ccBoss01*)bs;
}

void ccThBoss01(ccTscb* tscb)
{
    ccBoss01* bs;
    tscb->name = "BOSS01";


    bs = new ccBoss01;


    SetDeleteFunc(tscb, ccThBoss01Delete, bs);


    tscb->param[1] = (spointer)bs;
    do {






        tscb->Breath(1);

        bs->Main();

    } while (!bs->CheckExit());



    tscb->param[0] = 1;
    for (;;) {
        tscb->Breath(1);
    }
}

ccBoss01::ccBoss01()
{

    SetBaseParam(ccGetBossParam(0), &param);


    actAnmTbl = Boss01AnmTbl;


    OffExit();

    OnDraw();

    OnBodyHit();

    OnCheatHP();





    ((ccChar*)plw.pw)->GetPos(pos);
    CopyDircOf(dirc, (ccChar*)plw.pw);
    pos[1] -= 500.0f;



    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);


    ccsc = ccStream::GetCCSAdrs("x11");


    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall", 0));


    m_clumpx = 0;


    m_clumpw = 0;


    anm = new ccAnm;
    anm->ApplyClump(clump, ccsc);
    ChangeAction(0, 0, 4);


    m_anmw = new ccAnm;



    m_lattice = new ccLattice(2, 7);


    ccEntryCmnd(this);


    SetStopTime(0);

    SetPatMode(0);





    InitAfterImage(anm, 50);
    InitBossEffect(64);
    InitBossCamera(200.0f, 1000.0f);
    InitCenterPos();
    InitStageEffect();
    {
        ENTRYAFTERIMAGE_T* t = &m_eai;
        t->maxFrame = 20.0f;
        t->color = -1;
        t->colorAlpha = 100.0f;
        t->colorSpd = 0.0f;
        t->transparency = 1.0f;
        t->transSpd = -0.05f;
    }
    bossBlur->Enable();
    SetBlurFunc(bossBlur, ccBoss03BlurParamCB);
}

ccBoss01::~ccBoss01()
{
    delete m_lattice;
    delete anm;
    delete clump;
    delete m_anmw;
}

void ccBoss01::Main()
{
    ccBoss::Main();
    const int fixed = PC_IsFixedTick(); // hold and the protect count are a tick's
    if (fixed) {
        condition.hold = 0;
    }
    DrawCross();
    if ((lockPlayer || m_bEraseTarget) && !CheckEpitaph() && fixed && ((ccBossParam*)personality)->PPcount > 0) {
        ((ccBossParam*)personality)->PPcount++;
    }
}

void ccBoss01::Affect()
{



    if (affectType != 21) {
        if (actForbid == 2) {
            return;
        }
        if (lockPlayer) {
            return;
        }
    }
    ccBoss::Affect();


    switch (affectType) {
    case 1:
    case 3:
        if (m_patMode == 0) {
            if (GetPP() >= GetMaxPP() >> 1) {
                SetPatMode(1);
            }
        }
        break;
    case 21:

        maxHP = 4500;
        HP = 4500;
        break;
    }
}

void ccBoss01::Action()
{





    switch (actNum) {
    case 11:



























        cheatHP = 0;





        SetPatMode(2);


        ChangeAction(12, 3, 4);
        moveSpd = 0.0f;

        break;
    case 14:











        switch (actProccess) {
        case 0:
            moveSpd = 0.0f;
            ClearVector(moveVector);


            ccDeleteCmnd(this);

            m_effDead = BeginDeadEffect(2000.0f, 2000.0f);
#pragma stale_hascall(0, 1)

            m_animateDead.SetFade(1.0f, 0.0f, 30.0f);

            actProccess++;
            break;
        case 1:


            if (m_effDead && !m_effDead->m_bEnabled) {
                m_effDead = 0;
            }
            if (anmStatus && !m_effDead) {
                actProccess++;
            }

            break;
        case 2:






            if (actCount++ >= 30) {
                OnExit();
            }
            break;
        }
        break;
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 12:
    case 13:
    case 15:
    case 16:
    case 17:
    case 18:
    case 20:
    case 21:
        break;
    case 9:
    case 10:
    case 19:
    default:
        ccHalt();
        ChangeAction(0, 0, 4);
        break;
    }
}

void ccBoss01::Think()
{


























































    switch (actNum) {
    case 0:


        OnThinkNeutral();
        break;
    case 1:


        OnThinkDamage();
        break;
    case 2:


        OnThinkDamage();
        break;
    case 3:


        OnCrossAtk();
        break;
    case 4:


        OnWaveAtk();
        break;
    case 5:


        OnDataDrainAtk();
        break;
    case 6:


        OnMagicAtk();
        break;
    case 12:







        OnThinkEpitaphNeutral();
        break;
    case 13:


        OnThinkEpitaphWave();
        break;
    case 18:





        OnThinkChase();
        break;
    case 16:

        OnThinkEscape();
        break;
    case 21:

        OnThinkRandDrive();
        break;
    case 17:

        OnThinkReturn();
        break;
    case 7:


        OnThinkDash();
        break;
    case 8:


        OnThinkWander();
        break;
    case 11:
    case 14:
        break;
    default:
        ChangeAction(0, 0, 4);
        break;
    }
}

void ccBoss01::PreDrawAnm()
{
    if (actNum == 4 || actNum == 13) {
        m_anmw->frameSpd = 0x200;
    }
    ccBoss::PreDrawAnm();
}

void ccBoss01::DrawCross()
{
    sceVu0FVECTOR posW01;
    sceVu0FVECTOR posW02;
    if (actNum == 3) {


        if (actProccess == 0) {
            actProccess++;

            m_dmyW0 = (ccDummyPosChunk*)ccsc->GetChunkAdrsF("DMY_xdummy_w01", 0);
            m_dmyW1 = (ccDummyPosChunk*)ccsc->GetChunkAdrsF("DMY_xdummy_w02", 0);

            m_objDmyParent = (ccObj*)clump->GetObjAdrsF("OBJ_ex11swd", 0, 0);
        }


        sceVu0ApplyMatrix(posW01, m_objDmyParent->lwMatrix, m_dmyW0->pos);
        sceVu0ApplyMatrix(posW02, m_objDmyParent->lwMatrix, m_dmyW1->pos);



        m_lattice->NextVertex();
        m_lattice->SetPos(posW01, 0);
        m_lattice->SetPos(posW02, 1);
    }

    m_lattice->Disp();
}

int ccBoss01::ExecPatternIndex(int* patTbl, int _index)
{
    int index;
    int action;
    int stopTime;
    ccChar* target;
    int id;
    index = _index;
    action = patTbl[index++];

    if (action == -1) {
        index = 1;
        _index = index;
        action = patTbl[0];
    }


    patNum = action;

    switch (action) {
    case 2:

        stopTime = patTbl[index++];


        SetStopTime(stopTime);


        if (stopTime == -1) {











            if (checkPartyAnnihilation() == 0) {

                SetStopTime(30);
            }
        }

        if (!CheckEpitaph()) {
            ChangeAction(0, 1, 4);
        }
        else {
            ChangeAction(12, 3, 4);
        }

        break;
    case 1:

        if (!CheckEpitaph()) {
            ChangeAction(4, 3, 4);
        }
        else {
            ChangeAction(13, 3, 4);
        }

        break;
    case 14:

        ChangeAction(3, 3, 4);
        break;
    case 15:

        ChangeAction(5, 3, 4);
        break;
    case 16:

        ChangeAction(6, 3, 4);
        break;
    case 9:
    case 11:
    case 10:





        if (action == 9 || action == 10) {
#pragma stale_hascall(1)
            targetChar = SelectTarget(*(&patTbl[index++]), 999999.0f);
        }

        if (!ccCheckTarget(targetChar) || targetChar->condition.dead != 0) {
            targetChar = SelectTarget(3, 999999.0f);

            if (!ccCheckTarget(targetChar) || targetChar->condition.dead != 0) {

                ExecPattern(2, 30, 0, 0);
                return _index;
            }
        }
        CalcTargetInfo();

        if (action == 10) {
            int s[3] = { 0x9D, 0x9E, 0xA0 };
            id = s[abs(ccRand() % 3)];
            target = targetChar;
        }
        else {
            id = patTbl[index++];
            if (action == 9) {
                target = targetChar;
            }
            else {
                target = this;
            }
        }


        ccItemSkillRequest(this, target, id, 0);


        ExecPattern(2, -2, 0, 0);

        break;
    default:

        index = ccBoss::ExecPatternIndex(patTbl, _index);
        break;
    }

    return index;
}

int ccBoss01::IsValidArea(float* _posP)
{
    if (ccGetDist(_posP, centerPosP) < 1500.0f) {


        return 1;
    }















    return 0;
}

void ccBoss01::OnThinkNeutral()
{

    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);


    ccSetDirc(&dirc[2], targetDirc, 0x100);





    if (m_stopTime > 0) {
        if (m_stopCounter++ <= m_stopTime) {
            return;
        }
        m_stopTime = 0;
    }
    else if (m_stopTime == -1) {
        return;
    }
    else if (m_stopTime == -2) {

        if (skillID) {
            return;
        }
        m_stopTime = 0;
    }








    targetChar = SelectTarget(0, 999999.0f);
    if (ccCheckTarget(targetChar)) {


        CalcTargetInfo();




        ChangeNextPattern();
    }
}

void ccBoss01::OnThinkDamage()
{


    OnThinkNeutral();

    if (anm->frameNow == 0) {
        ccSeOn3D(0xC3, pos);

        ChangeAction(0, 1, 0);
    }
}

void ccBoss01::OnThinkEpitaphNeutral()
{
    int count = actCount++;


    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);
    ccSetDirc(&dirc[2], moveDirc, 0x100);




    if (m_stopTime > 0) {
        if (m_stopCounter++ <= m_stopTime) {
            return;
        }
        m_stopTime = 0;
    }
    else if (m_stopTime == -1) {
        return;
    }
    else if (m_stopTime == -2) {

        if (skillID) {
            return;
        }
        m_stopTime = 0;
    }







    targetChar = SelectTarget(0, 999999.0f);
    if (ccCheckTarget(targetChar)) {


        CalcTargetInfo();




        if (patNum == 8) {
            if (count < 300) {
                if (targetDist > 900.0f) {
                    return;
                }
            }
        }



        ChangeNextPattern();
    }
}

void ccBoss01::OnThinkEpitaphWave()
{
    int aws;
    sceVu0FVECTOR v;
    switch (actProccess) {
    case 0:
        m_anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);
        actProccess++;

        ccSeOn3D(0xDF, pos);

        break;
    case 1:

        if (anm->frameNow == 20) {
            ccSeOn3D(0xE0, pos);
        }
        else if (anm->frameNow >= 29) {
            if (anm->frameNow == 29) {
                scFadeDef->EntryFlash(15, 0x80E0FFFF);
                ccBossEffWaveShockCreate(pos, dirc, 1.0f);
            }

            aws = m_anmw->AnimateForward();
            m_anmw->frameSpd = 0x200;
            m_anmw->SetMatrix_PosRotZYX(pos, dirc);
            m_anmw->Draw();


            if (bossCam) {

                v[0] = v[1] = 35.0f;
                v[2] = 35.0f;
                v[3] = 1.0f;
                bossCam->QuakeCam(v);
            }

            if (anmStatus && aws) {
                ChangeAction(12, 3, 4);
            }
        }
        if (actCount++ == 30) {














            ccBossSkillDamage(this, pos, 1);
        }
        break;
    }
}

inline void FadeOutOf(ccAnimateObject* a, float s)
{
#pragma stale_hascall(0, 1)
    a->SetFade(s, 0.5f, 15.0f);
}

// Command-target registration with the menu cursor shown while the boss is targetable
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

void ccBoss01::OnThinkChase()
{
    int cnt = actCount++;















    switch (actProccess) {
    case 0:
        SpdUp(150.0f, 150.0f);



        HideCommandTarget(this);


        FadeOutOf(&m_animate, transparency);


        ccSeOn3D(0xE5, pos);


        targetChar = SelectTarget(0, 999999.0f);
        CalcTargetInfo();

        actProccess++;

        break;


    case 1:
        if ((cnt & 3) == 3) {
            EntryAfterImage(&m_eai);
            if (cnt == 3) {
                ccSeOn3D(0x39, pos);
            }
        }

        if (ccCheckTarget(targetChar)) {

            moveDirc = targetDirc;
            if (targetDist < 400.0f) {

                ChangeNextPattern();

                goto end;
            }
        }
        else {




            targetChar = SelectTarget(0, 999999.0f);


            if (!ccCheckTarget(targetChar)) {
                ExecPattern(2, -1, 0, 0);

                goto end;
            }
            CalcTargetInfo();
        }


        if (cnt >= 90) {
            actProccess++;
        }

        dirc[2] = moveDirc;

        m_animate.AnimateFade();
        setTransparency = m_animate.m_transparency;

        break;

    case 2:
    end:
        setTransparency = 1.0f;


        ShowCommandTarget(this);
        break;
    }
}

void ccBoss01::OnThinkEscape()
{
    int cnt = actCount++;


    if (cnt > 90) {
        ShowCommandTarget(this);
        ChangeNextPattern();

        return;
    }




    if (stop || condition.hold) {
        moveSpd = 0.0f;
        return;
    }


    if (cnt == 0) {
        moveDirc = centerDirc;
        m_actDirc[2] = centerDirc;
    }


    if (actProccess) {
        moveDirc = 0.5235988f + m_actDirc[2];
    }
    else {
        moveDirc = m_actDirc[2] - 0.5235988f;
    }

    if ((cnt & 0x1F) == 0) {
        actProccess ^= 1;
    }
    if (!(moveDirc <= 3.1415927f)) {
        moveDirc = moveDirc - 6.2831855f;
    }
    else if (moveDirc < 3.1415927f) {
        moveDirc += 6.2831855f;
    }

    moveSpd = 35.0f;




    if (!IsValidArea(posP)) {

        ChangeNextPattern();

        ShowCommandTarget(this);
    }
}

// Clear the random-drive state before the first leg
static inline void ClearRandDrive(RANDDRIVEINFO* rd)
{
    ClearVector(rd->tpos);
    ClearVector(rd->tposP);
    rd->proccessCnt = 0;
    rd->nextDirc = 0.0f;
    rd->maxActCnt = 0;
    rd->afterImgCnt = 0;
    rd->speed = 0.0f;
}

void ccBoss01::OnThinkRandDrive()
{
    float next;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR offset;
    if (centerDist > 1000.0f) {
        ClearVector(moveVector);

        ExecPattern(5, 0, 0, 0);
        return;
    }

    switch (actProccess) {
    case 0:


        moveSpd = 0.0f;

        actProccess++;

        ClearRandDrive(&m_rdInfo);



        next = ccGetDirc(centerPosP, posP);
        m_rdInfo.nextDirc = next;
        m_rdInfo.speed = 10.0f;





        ClearVector(offset);
        offset[0] = 250.0f;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0RotMatrixZ(mat, mat, next);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(m_rdInfo.tposP, posP, offset);
        ccTransPosP2W(m_rdInfo.tpos, m_rdInfo.tpos);

        break;
    case 1:


        switch (m_rdInfo.proccessCnt) {
        case 0:





            if (actCount++ == 25) {
                float d;
                actCount = 0;

                d = m_rdInfo.nextDirc;
                d += 2.6179941f;
                if (d > 3.1415927f) {
                    d -= 6.2831855f;
                }
                if (d < -3.1415927f) {
                    d += 6.2831855f;
                }

                m_rdInfo.nextDirc = d;
                ++m_rdInfo.proccessCnt;
                m_rdInfo.speed = 50.0f;
            }

            break;
        case 1:
        case 2:
        case 3:




            if (actCount++ == 30) {
                float d;
                d = m_rdInfo.nextDirc;
                d += 2.0943952f;
                if (d > 3.1415927f) {
                    d -= 6.2831855f;
                }
                actCount = 0;
                m_rdInfo.nextDirc = d;
                ++m_rdInfo.proccessCnt;
            }

            break;
        case 4:


            ClearVector(moveVector);
            ++actProccess;
            return;
        }




        ClearVector(offset);
        offset[0] = m_rdInfo.speed;

        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0RotMatrixZ(mat, mat, m_rdInfo.nextDirc);
        sceVu0ApplyMatrix(moveVector, mat, offset);



        if ((m_rdInfo.afterImgCnt++ & 3) == 0) {
            EntryAfterImage(&m_eai);




            if (m_rdInfo.afterImgCnt == 3) {
                ccSeOn3D(0xE5, pos);
            }
        }

        break;
    case 2: {


        unsigned int rnd = ccRand() & 0xFF;

        if (rnd > 0x7F) {




            if (rnd < 0xF0) {
                SpdDown(0.0f, 5.0f);
                ChangeAction(4, 3, 4);
                actCount = 0;
            }
            else {
#pragma stale_hascall(0, 1)
                SpdDown(0.0f, 5.0f);
                ChangeAction(5, 3, 4);
                actCount = 0;
            }
        }
        UnlockPlayer();
        if (bossCam) {
            bossCam->lock = 0;
        }
        break;
    }
    }

    ccSetDirc(&dirc[2], moveDirc, 0x100);
}

void ccBoss01::OnThinkReturn()
{


    switch (actProccess) {
    case 0:
        HideCommandTarget(this);


        SpdUp(100.0f, 100.0f);

        moveDirc = centerDirc;

        actProccess++;

        break;


    case 1:
        if (centerDist < 400.0f) {

            moveSpd = 0.0f;
            ZERO_VECTOR(moveVector);

            ShowCommandTarget(this);

            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss01::OnThinkWander()
{
    if (stop || condition.hold) {
        moveSpd = 0.0f;
        return;
    }
    moveSpd = 45.0f;


    if (actCount++ > 60 || !IsValidArea(posP)) {
        ChangeNextPattern();
        return;
    }

    switch (actProccess) {

    case 0:
        moveDirc = sPi + targetDirc;

        if (!ccCheckTarget(targetChar) || targetChar->condition.dead != 0) {
            targetChar = SelectTarget(0, 999999.0f);

            if (!ccCheckTarget(targetChar) || targetChar->condition.dead != 0) {
                moveDirc = centerDirc;
            }
            else {
                CalcTargetInfo();

                moveDirc = centerDirc + 3.1415927f;
            }
        }

        if (moveDirc < 3.1415927f) {
            moveDirc += 6.2831855f;
        }
        else if (!(moveDirc <= 3.1415927f)) {
            moveDirc = moveDirc - 6.2831855f;
        }

        actProccess++;
        break;
    }
}

void ccBoss01::OnThinkDash()
{
    sceVu0FVECTOR tpP;
    SpdUp(50.0f, 50.0f);

    switch (actProccess) {
    case 0:
        m_animate.SetFade(GetTransparency(), 0.5f, 15.0f);

        HideCommandTarget(this);

        actProccess++;

        ccSeOn3D(0xE5, pos);
    case 1:





        if ((actCount & 3) == 3) {
            EntryAfterImage(&m_eai);
            if (actCount == 3) {
                ccSeOn3D(0x39, pos);
            }
        }

        if (actCount > 120) {
            actProccess++;
            break;
        }


        sceVu0CopyVector(tpP, dashPos);
        ccTransPosW2P(tpP, tpP);
        moveDirc = ccGetDirc(posP, tpP);


        if (ccGetDist(posP, tpP) < 200.0f) {
            actProccess++;
        }
        dirc[2] = moveDirc;

        m_animate.AnimateFade();
        setTransparency = m_animate.m_transparency;

        actCount++;

        break;
    case 2:

        ShowCommandTarget(this);
        ChangeNextPattern();
        setTransparency = 1.0f;
        break;
    }
}

void ccBoss01::OnCrossAtk()
{



























    if (anm->frameNow == 15) {
        ccSeOn3D(0xA9, pos);
    }
    else if (anm->frameNow == 35) {
        ccSeOn3D(0xA9, pos);
    }

    if (ccCheckTarget(targetChar) && targetChar->condition.dead == 0) {

        targetChar->EntryAffect(this, 5, 0x7FFF, 0, 0);


        if (anm->frameNow == 40) {



            ccBossSkillDamage(this, targetChar, 0);
            targetChar->EntryAffect(this, 6, 0, 0, 0);


            ccSeOn3D(0xAB, pos);
        }
    }



    if (anmStatus) {
        ChangeNextPattern();
    }
    else {


        SpdDown(0.0f, 5.0f);





        ccSetDirc(&dirc[2], targetDirc, 0x100);
    }
}

void ccBoss01::OnWaveAtk()
{
    sceVu0FVECTOR v;
    int aws;
    switch (actProccess) {
    case 0:
        if (72 < actCount++) {

            m_anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);
            actCount = 0;
            actProccess++;
            scFadeDef->EntryFlash(15, 0x80E0FFFF);

            ccBossEffWaveShockCreate(pos, dirc, 1.0f);
        }


        if (anm->frameNow == 10) {
            ccSeOn3D(0xDF, pos);
        }
        else if (anm->frameNow == 65) {
            ccSeOn3D(0xE0, pos);
        }
        break;
    case 1:

        if (actCount++ == 25) {


            ccBossSkillDamage(this, pos, 1);
        }





















        if (bossCam) {

            v[0] = v[1] = 35.0f;
            v[2] = 35.0f;
            v[3] = 1.0f;
            bossCam->QuakeCam(v);
        }


        aws = m_anmw->AnimateForward();
        m_anmw->SetMatrix_PosRotZYX(pos, dirc);
        DrawParts(m_anmw, 0);


        if (anmStatus && aws) {
            ChangeNextPattern();
        }
        break;
    }
#pragma stale_hascall(0, 1)
    SpdDown(0.0f, 5.0f);
}

void ccBoss01::OnDataDrainAtk()
{
    int count = actCount++;

    switch (actProccess) {
    case 0:





        targetChar = SelectTarget(0, 999999.0f);

        if (!ccCheckTarget(targetChar)) {
            targetChar = SelectTarget(0, 999999.0f);

            if (!targetChar) {
                ChangeNextPattern();
                return;
            }
        }
        CalcTargetInfo();

        LockPlayer(0);

        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(-1);
        }

        actCount = 0;
        actProccess++;
    case 1:

        if (count == 45) {

            int pn = ccPartyManager.CheckMemberID(targetChar->base->id);
            OpenDrainMenu(ccMenu, pn);

            actCount = 0;
            actProccess++;
        }
        break;
    case 2:


        if (ccMenu->CheckMenuType() == -1) {
            if (actCount++ >= 2) {


                if (ccCheckTarget(targetChar)) {
                    targetChar->EntryAffect(this, 13, 0, 0, 0);
                }
                UnlockPlayer();

                if (_g_bossEffManager) {
                    _g_bossEffManager->OffCinemaMode();
                }


                ChangeNextPattern();
            }
        }
        break;
    }

    SpdDown(0.0f, 5.0f);
}

void ccBoss01::OnMagicAtk()
{
    switch (actProccess) {
    case 0:

        if (!ccCheckTarget(targetChar)) {
            targetChar = SelectTarget(0, 999999.0f);
            if (!ccCheckTarget(targetChar)) {
                ChangeNextPattern();
                break;
            }
            CalcTargetInfo();
        }


        LockPlayer(1);
        if (CheckStageEffect(m_stageEffId)) {
            EndStageEffect(m_stageEffId, 0, -1);
        }

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEffId = BeginStageEffect(0x64000000, 15, 15, 0x7FFF);



        HideCommandTarget(this);

        anm->SetAnm(ccsc, "ANM_ex11mag0", 0);

        ccBossEffMagicSquareCreate(pos, 0);


        ccSeOn3D(0xE1, pos);

        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(2);
        }

        ++actProccess;

        break;
    case 1:

        if (actCount++ == 30) {
            sceVu0FVECTOR d;
            sceVu0FVECTOR tpos;
            float v;
            float genR;
            float outR;
            int num;
            int life;
            int id;
            int i;
            ccChar* ch;
            sceVu0CopyVector(tpos, targetPos);
            tpos[2] = 1000.0f;
            ClearVector(d);
            d[0] = 1.5707964f;
            d[3] = 1.0f;
            v = 10.0f;
            genR = 200.0f;
            outR = 200.0f;
            num = 8;
            life = 100;



            for (i = 0; i < 3; i++) {

                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch) && !ch->condition.dead) {
                    sceVu0CopyVector(tpos, ch->pos);
                    tpos[2] = 1000.0f;
                    id = ccBossEffForceGeneratorCreate(tpos, d, v, genR, outR, num, life, 8);
                    m_effForce = ccGetBossEffAdrs(id);


                    ccSeOn3D(0xE2, pos);
                }
            }

            ++actProccess;
        }

        break;
    case 2:

        if (actCount++ == 130) {

            ccSeOn3D(0xE3, pos);
        }


        if (!m_effForce->m_bEnabled) {
            sceVu0FVECTOR tdirc;
            sceVu0FVECTOR param;
            sceVu0FVECTOR tpos;
            int id;

            sceVu0CopyVector(tpos, targetPos);
            ClearVector(tdirc);
            tdirc[2] = targetDirc;

            param[0] = 0.0f;
            param[1] = 0.33333334f;
            param[2] = 10.0f;

            id = ccBossEffAutoSamonRingCreate(tpos, tdirc, param, 35);
            m_effForce = ccGetBossEffAdrs(id);

            actCount = 0;
            ++actProccess;
        }

        break;
    case 3:

        if (!m_effForce->m_bEnabled) {
            int id;
            ccChar* ch;
            int allDead;
            int i;
            allDead = 1;

            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch) && !ch->condition.dead) {
                    sceVu0FVECTOR tpos;
                    sceVu0CopyVector(tpos, ch->pos);
                    id = ccBossEffIceBreakCreate(tpos, 2.0f);

                    m_effIceBreak = ccGetBossEffAdrs(id);

                    allDead = 0;
                }
            }



            if (allDead) {
                id = ccBossEffIceBreakCreate(targetPos, 2.0f);

                m_effIceBreak = ccGetBossEffAdrs(id);
            }



            ccLayer* revLayer = new ccLayer(1, sysLayer.view);
            revLayer->view->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 1.0f);
            m_revLayer = revLayer;


            m_br = new ccBufferReverce;


            OffDraw();


            EndStageEffect(m_stageEffId, 0x64000000, 15);


            ccSeOn(0xE4);

            actProccess++;
        }

        break;
    case 4:

        if (actCount++ == 15) {
            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        }

        if (!m_effIceBreak->m_bEnabled) {

            OnDraw();

            ShowCommandTarget(this);
            UnlockPlayer();
            EndStageEffect(m_stageEffId, 0x64000000, 15);
            m_effIceBreak = 0;


            ccBossSkillDamage(this, targetPos, 2);

            delete m_br;
            delete m_revLayer;


            ccSeOn3DNote(0x42, pos, 0x34);
            ccSeOn3D(0x41, pos);
            ccSeOn3D(0x38, pos);

            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }


            ChangeNextPattern();
        }
        else {
            ccLayer::active = m_revLayer;
            m_br->MakePacket();
        }
        break;
    }
}
