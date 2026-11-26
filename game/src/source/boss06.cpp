// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1028 after 187
#pragma name_counter 1080 after 232
#pragma name_counter 1116 after 262
#pragma name_counter 1143 after 276
#pragma name_counter 1198 after 328
#pragma name_counter 1261 after 378
#pragma name_counter 1414 after 506
#pragma name_counter 1652 after 718
#pragma name_counter 1693 after 754
#pragma name_counter 1785 after 833
#pragma name_counter 1913 after 938
#include "libvu0.h"
#include "math.h"
#include "stdlib.h"
#include "source/eventarea.h"
#include "source/boss.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/effect.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/menuwin.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "source/areab0.h"
#include "source/effect2.h"
#include "source/bosseff.h"

inline void SetBlurFunc(ccBossBlur* b, ccBossBlurFunc f)
{
    b->m_func = f;
}

class ccBoss06 : public ccBoss {
public:
    /* 0x29350 */ ccAnm* anmw;
    /* 0x29354 */ ccAnm* anmBallCharge;
    /* 0x29358 */ ccAnm* anmBall;
    /* 0x2935C */ ccIBossEff* m_effLaser;
    /* 0x29360 */ ccIBossEff* m_effMagic;
    /* 0x29364 */ ccIBossEff* m_effDead;
    /* 0x29368 */ int m_prevActNum;
    /* 0x2936C */ int m_skillID;
    /* 0x29370 */ ccEffect* m_effStart;
    /* 0x29374 */ int m_patMode;
    /* 0x29378 */ ccOmniLight* m_light;
    /* 0x2937C */ float m_lightRot;
    /* 0x29380 */ int m_stageEff;
    /* 0x29390 */ sceVu0FVECTOR m_ballPos;
    /* 0x293A0 */ int m_bLaserEnd;
    /* 0x293B0 */ sceVu0FVECTOR m_transferPos;
    /* 0x293C0 */ float m_ballSpeed;
    /* 0x293C4 */ ccBossBlurFunc m_orgBlurParamFunc;

    ccBoss06();
    void Action();
    void SetPatternMode(int m);
    void Think();
    void Affect();
    void ChangeAction(short act, short anm, int flag);
    int ExecPatternIndex(int* _patTbl, int _index);
    void Main();
    ~ccBoss06();
    void OnThinkNeutral();
    void OnThinkDamage();
    void OnThinkChase();
    void OnThinkSkill();
    void OnThinkEscape();
    void OnThinkTransfer();
    void OnThinkBackDash();
    void OnThinkLightBall();
    void OnThinkWave();
    void OnThinkCharm();
    void OnThinkEyeLaser();
    void OnThinkDead();
    void OnThinkDrain();
    void OnThinkEpitaph();
    void OnThinkEpitaphWave();
    void OnThinkDataDrainAtk();
    void OnThinkMagic();
#ifdef PC_PORT
    void RedrawThinkEff()
    {
        if (actNum == 3) {
            worldman->SetActiveLayer(3);
            if (actProccess == 1 && anm->frameNow >= 20) {
                sceVu0FVECTOR p;
                sceVu0CopyVector(p, pos);
                p[2] = 550.0f;
                anmBallCharge->SetMatrix_PosRotZYX(p, dirc);
                anmBallCharge->Draw();
            }
            else if (actProccess == 2) {
                anmBall->SetMatrix_PosRotZYX(m_ballPos, dirc);
                anmBall->Draw();
            }

            worldman->SetActiveLayer(0);
        }
        else if (actNum == 13 && actProccess == 1 && anm->frameNow >= 35) {
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            anmw->Draw();
        }
    }
#endif
}; /* size 0x293d0 */
#ifndef PC_PORT
typedef char check_size_ccBoss06[sizeof(ccBoss06) == 0x293d0 ? 1 : -1];
#endif

static void SetEventCamera(int id, float* position, float* view);

// Event camera views vp from offset rotated by d
inline void MagicCamera(float* vp, float* d, float* offset)
{
    sceVu0FMATRIX mat;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR op;
    sceVu0FVECTOR vpP;
    sceVu0FVECTOR cpP;

    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0RotMatrixX(mat, mat, d[0]);
    sceVu0RotMatrixY(mat, mat, d[1]);
    sceVu0RotMatrixZ(mat, mat, d[2]);
    sceVu0ApplyMatrix(op, mat, offset);
    ccTransPosW2P(vpP, vp);
    sceVu0AddVector(cpP, op, vpP);
    ccTransPosP2W(cp, cpP);
    SetEventCamera(3, cp, vp);
}

inline void OpenDrainMenu(ccMenuCtrl* m, int n)
{
    m->streamNum = 92;
    m->streamFlag = 1 << n;
    m->openReqNum = 0x104A;
    m->mode = 0;
    m->firstTime = 1;
}

static char* BOSS06AnmTbl[25] = {
    "ANM_ex61nut0",
    "ANM_ex61dmg0",
    "ANM_ex61dmg1",
    "ANM_ex61atc0",
    "ANM_ex61atc1",
    "ANM_ex61mag0",
    0,
    0,
    0,
    0,
    0,
    0,
    "ANM_ex6xnut0",
    "ANM_ex6xatc0",
    "ANM_ex6xdea0",
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
};

static int boss06NormalActTbl[18] = { 2, 90, 4, 1, 3, 2, 60, 10, -1, 4, 1, 2, 120, 18, 2, 120, 14, -1 };

static int boss06SuperActTbl[1] = { -1 };

static int boss06ExpertActTbl[21] = { 2, 150, 17, 3, 10, -1, 2, 60, 4, 15, 3, 2, 120, 18, 3, 14, 2, 150, 4, 1, -1 };

static int boss6EpitaphActTbl[18] = { 2, 90, 4, 1, 3, 2, 60, 18, 1, 2, 60, 10, -1, 2, 60, 11, 151, -1 };

static float g_sinRot;

static void ccThBoss06Delete(void* bs)
{

    delete (ccBoss06*)bs;
}

static void ccBoss06BlurParamFuncCB(float* s, float*, unsigned int* abgr)
{
    float rot = g_sinRot;

    rot += 0.034906585f;
    if (rot > 3.1415927f) {
        rot -= 6.2831855f;
    }
    g_sinRot = rot;

    *s = 1.0f + 0.2f * sinf(rot);
    *abgr = 0x70808080;
}

// FAKEMATCH: the original camera helper signature is unknown.
static void SetEventCamera(int id, float* position, float* view)
{
    changeCamera(id);
    cameraSetPos(position, id);
    cameraSetView(view, id);
}

void ccThBoss06(ccTscb* tscb)
{
    ccBoss06* bs;
    tscb->name = "BOSS06";



    bs = new ccBoss06;

    SetDeleteFunc(tscb, ccThBoss06Delete, bs);


    tscb->param[1] = (spointer)bs;
    do {


        tscb->Breath(1);
        font->SetType(0);

        bs->Main();

    } while (!bs->CheckExit());



    tscb->param[0] = 1;
    for (;;) {
        tscb->Breath(1);
    }
}

ccBoss06::ccBoss06()
{

    SetBaseParam(ccGetBossParam(5), &param); // FAKEMATCH: the original expression that loads this before the table assignment is unknown.
    GetCondition();



    actAnmTbl = BOSS06AnmTbl;


    OffExit();

    OnDraw();

    OnBodyHit();

    OnCheatHP();





    ((ccChar*)plw.pw)->GetPos(pos);
    ((ccChar*)plw.pw)->GetDirc(dirc);
    pos[1] -= 500.0f;
    pos[2] += 50.0f;


    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);


    ccsc = ccStream::GetCCSAdrs("x61");









    anm = new ccAnm;

    ChangeAction(0, 0, 1);


    anmw = new ccAnm;



    anmBall = new ccAnm;
    anmBallCharge = new ccAnm;


    m_light = 0;



    ccEntryCmnd(this);


    m_effLaser = 0;
    m_effMagic = 0;
    m_effDead = 0;
    m_light = 0;
    m_lightRot = 0.0f;
    m_stageEff = -1;
    ClearVector(m_ballPos);
    m_bLaserEnd = 0;
    m_skillID = 0;
    m_effStart = 0;
    m_effDead = 0;
    m_prevActNum = 0;

    m_orgBlurParamFunc = 0;

    InitCenterPos();
    InitAfterImage(anm, 32);
    InitBossEffect(32);
    InitStageEffect();

    InitBossCamera(250.0f, 1000.0f);



    sceVu0CopyVector(m_transferPos, centerPos);

    bossBlur->Enable();
    SetBlurFunc(bossBlur, ccBoss03BlurParamCB);

    SetBlendTypeAfterImage(0);





    SetPatternMode(0);
}

ccBoss06::~ccBoss06()
{
    delete anm;
    delete anmw;
    delete anmBallCharge;
    delete anmBall;
}

void ccBoss06::SetPatternMode(int m)
{







    int* tbl[4] = { boss06NormalActTbl, boss06SuperActTbl, boss06ExpertActTbl, boss6EpitaphActTbl };

    SetPatternTbl(tbl[m]);
    m_patMode = m;


    patIndex = ExecPatternIndex(tbl[m], 0);
}

int ccBoss06::ExecPatternIndex(int* _patTbl, int _index)
{
    int index;
    int pattern;
    int af;
    short an;
    int st;
    ccChar* target;
    int id;
    an = 0; // UNUSED: for DWARF
    index = _index;
    pattern = _patTbl[index++]; // Otherwise unused
    af = 1;



    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);


    if (pattern == -1) {
        pattern = _patTbl[0];
        index = 1;
    }


    patNum = pattern;

    switch (pattern) {
    case 2:


        st = patTbl[index++];
        if (st == -1 && checkPartyAnnihilation() == 0) {

            st = 30;
        }

        SetStopTime(st);

        if (CheckEpitaph()) {
            ChangeAction(12, 3, 1);
        }
        else {
            ChangeAction(0, 1, 1);
        }

        break;
    case 14:

        ChangeAction(3, 3, 1);
        break;
    case 15:

        ChangeAction(5, 3, 1);
        break;
    case 16:

        ChangeAction(6, 3, 1);
        break;
    case 1:

        if (CheckEpitaph()) {
            ChangeAction(13, 3, 1);
        }
        else {
            ChangeAction(4, 3, 1);
        }
        break;
    case 9:
    case 11:
    case 10:





        if (pattern == 9 || pattern == 10) {



            int target = patTbl[index++];
            if (target < 0) {
                int n = abs(ccRand());
                ccChar* ch;
                ccChar* chTbl[3];
                int chNum;
                int i;
                chNum = 0;


                for (i = 0; i < 3; i++) {
                    ch = ccPartyManager.GetMemberChar(i);
                    if (ccCheckTarget(ch) && ch->condition.dead == 0) {
                        chTbl[chNum++] = ch;
                    }
                }


                if (chNum == 0) {
                    ExecPattern(2, -1, 0, 0);
                    break;
                }


                targetChar = chTbl[abs(ccRand()) % chNum];
            }
            else {
                targetChar = SelectTarget(target, 999999.0f);
            }
        }



        if (!ccCheckTarget(targetChar) || targetChar->condition.dead != 0) {
            targetChar = SelectTarget(3, 999999.0f);

            if (!ccCheckTarget(targetChar) || targetChar->condition.dead != 0) {

                ExecPattern(2, 30, 0, 0);
                return _index;
            }
        }
        CalcTargetInfo();

        if (pattern == 10) {
            int s[3] = { 0x9D, 0x9E, 0xA0 }; // Random sound; its play call is compiled out
            s[abs(ccRand() % 3)];

            ChangeAction(22, 3, 1);
        }
        else {

            id = patTbl[index++];
            if (pattern == 9) {
                target = targetChar;
            }
            else {
                target = this;
            }



            ccItemSkillRequest(this, target, id, 1);


            ExecPattern(2, -2, 0, 0);
        }
        break;
    case 17:

        ChangeAction(23, 3, 1);
        break;
    case 18:

        ChangeAction(24, 3, 1);
        break;
    default:


        index = ccBoss::ExecPatternIndex(_patTbl, _index);
        break;
    }


    return index;
}

void ccBoss06::Main()
{
    ccBoss::Main();
    if (!PC_IsFixedTick()) {
        return;
    }

    condition.hold = 0;


    if ((lockPlayer || m_bEraseTarget) && !CheckEpitaph() && ((ccBossParam*)personality)->PPcount > 0) {
        ((ccBossParam*)personality)->PPcount++;
    }
}

void ccBoss06::Action()
{
}

void ccBoss06::Think()
{
    switch (actNum) {
    case 0:

        OnThinkNeutral();
        break;
    case 1:
    case 2:

        OnThinkDamage();
        break;
    case 3:

        OnThinkLightBall();
        break;
    case 4:

        OnThinkWave();
        break;
    case 5:

        OnThinkCharm();
        break;
    case 6:

        OnThinkEyeLaser();
        break;
    case 18:

        OnThinkChase();
        break;
    case 14:

        OnThinkDead();
        break;
    case 11:

        OnThinkDrain();
        break;
    case 12:

        OnThinkEpitaph();
        break;
    case 13:

        OnThinkEpitaphWave();
        break;
    case 20:

        OnThinkBackDash();
        break;
    case 21:
        OnThinkTransfer();
        break;
    case 16:

        OnThinkEscape();
        break;
    case 22:

        OnThinkSkill();
        break;
    case 23:

        OnThinkDataDrainAtk();
        break;
    case 24:

        OnThinkMagic();
        break;
    default:

        ChangeAction(0, 0, 1);
        break;
    }
}

void ccBoss06::Affect()
{
    signed short hp;
    signed short mhp;
    signed short p0;
    int stopCounter;
    int stopTime;
    hp = HP;
    mhp = GetMaxHP();
    p0 = GetAffectParam(0);


    switch (affectType) {
    case 1:
    case 3:








        if (checkPartyAnnihilation() || compulsionGameOver) {
            break;
        }


        ccEntryFlyFontNew(2, (int)p0, pos, this, 1.0f, 1.0f);


        if (p0 < 0) {
            break;
        }
        ccHitMarkDisp(this, GetAffectPerson());


        if (cheatHP) {
            hp -= (short)(p0 / 10);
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


            ChangeAction(14, 2, 1);
        }



        else if (affectType == 1 && !CheckActNum()) {



            stopCounter = m_stopCounter;
            stopTime = m_stopTime;

            ChangeAction((unsigned char)((ccSys->count & 1) ? 1 : 2), 0, 1);


            m_stopTime = stopTime;
            m_stopCounter = stopCounter;
        }



        HP = hp;



        if (GetPP() >= GetMaxPP() >> 1 && !m_patMode) {
            SetPatternMode(2);
        }
        break;
    default:

        ccBoss::Affect();
        break;
    }
}

void ccBoss06::ChangeAction(short n, short forbid, int af)
{
    int chg = 0;

    switch (forbid) {
    case 0:
        if (!actForbid) {
            chg = 1;
        }
        break;
    case 1:
        actForbid = 0;
        chg = 1;
        break;
    case 2:
        actForbid = forbid;
        chg = 1;
        break;
    case 3:
        actForbid = forbid;
        chg = 1;
        break;
    }

    if (chg) {
        m_prevActNum = actNum;
        actNum = n;
        actProccess = 0;
        actCount = 0;
        if (af && actAnmTbl[actNum]) {
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(actAnmTbl[actNum], 0), 0);
            if (!epitaph && actNum == 12) {
                epitaph = 1;
            }
        }
    }
}

void ccBoss06::OnThinkNeutral()
{

    ccSetDirc(&dirc[2], targetDirc, 0x100);

    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);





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

void ccBoss06::OnThinkDamage()
{
    int stopCounter;
    int stopTime;
    if (!actProccess) {
        actProccess++;

        if (ccSys->count & 1) {
            ccSeOn3DNote(0xC2, pos, 0x37);
        }
        else {
            ccSeOn3DNote(0xB3, pos, 0x32);
        }
    }


    stopCounter = m_stopCounter;
    stopTime = m_stopTime;

    if (stopTime > 0 && stopTime != stopCounter) {
        stopCounter++;
    }
    if (anmStatus) {
        ChangeAction(0, 0, 1);
    }
    m_stopTime = stopTime;
    m_stopCounter = stopCounter;
}

void ccBoss06::OnThinkChase()
{
    int cnt = actCount++;


    if ((cnt & 3) == 0) {
        SetBlendTypeAfterImage(1);
        EntryAfterImage(0);
        SetBlendTypeAfterImage(0);
        if (cnt == 1) {
            ccSeOn3D(0xE0, pos);
        }
    }


    switch (actProccess) {


    case 0:
        targetChar = SelectTarget(4, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            return;
        }
        CalcTargetInfo();


        EraseCmndTarget();


        moveDirc = targetDirc;
        moveSpd = 100.0f;

        actProccess++;

        break;


    case 1:
        if (targetDist < 300.0f || cnt > 300) {
            EntryCmndTarget();
            ChangeNextPattern();
            return;
        }
        break;
    }











    dirc[2] = moveDirc;
}

void ccBoss06::OnThinkSkill()
{
    sceVu0FVECTOR vp;
    sceVu0FVECTOR d;
    sceVu0FVECTOR offset;
    float height;
    ccSetDirc(&dirc[2], targetDirc, 0x100);

    switch (actProccess) {
    case 0:


        targetChar = SelectTarget(4, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();


        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 30000);



        height = 200.0f;

        sceVu0CopyVector(vp, targetPos);
        vp[2] = height;
        ClearVector(d);
        d[2] = targetDirc;

        ClearVector(offset);
        offset[0] = 1000.0f;


        MagicCamera(vp, d, offset);
        {

            int s[3] = { 0x9D, 0x9E, 0xA0 };

            m_skillID = 0xA1;
        }
        m_effStart = effSkillStart(this, m_skillID, 0, 0);

        EraseCmndTarget();
        LockPlayer(1);

        actProccess++;


        break;
    case 1:

        if (actCount++ >= 15 && m_effStart && m_effStart->endFlag) {


            EntryCmndTarget();

            ccItemSkillCompel(this, targetChar, m_skillID, 0);
            EraseCmndTarget();




            actCount = 0;
            actProccess++;
        }
        break;
    case 2:



        if (actCount++ == 50) {
            EndStageEffect(m_stageEff, 0x64000000, 15);
            actProccess++;
            actCount = 0;
        }

        break;
    case 3:


        if (actCount++ == 15) {
            UnlockPlayer();
            EntryCmndTarget();

            changeCamera(2);


            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();

            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss06::OnThinkEscape()
{
    int cnt;
    float d;
    float md;
    cnt = actCount++;

    moveSpd = 30.0f;



    if (!(cnt & 0x1F)) {




        d = fabs(targetDirc - centerDirc);
        if (d < 1.5707964f) {
            md = targetDirc - 1.5707964f;
        }
        else {
            md = 1.5707964f + targetDirc;
        }
        // The original corrects d, not md, above pi
        if (md > 3.1415927f) {
            d -= 6.2831855f;
        }
        else if (md < -3.1415927f) {
            md += 6.2831855f;
        }
        actDirc[2] = md;
    }


    ccSetDirc(&moveDirc, actDirc[2], 0x100);


    if (!IsValidArea(posP)) {
        actDirc[2] = centerDirc;
    }




    switch (actProccess) {
    case 0:



        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            return;
        }
        CalcTargetInfo();


        if (!IsValidArea(posP)) {
            moveDirc = centerDirc;
        }
        actProccess++;

        break;
    case 1:



        if (cnt == 300) {

            ChangeNextPattern();
            return;
        }


        if (stop || condition.hold) {
            moveSpd = 0.0f;
        }
        break;
    }

    dirc[2] = moveDirc;
}

void ccBoss06::OnThinkTransfer()
{
    float t;

    switch (actProccess) {

    case 0:
        EraseCmndTarget();


        if (bossBlur) {
            m_orgBlurParamFunc = bossBlur->m_func;
            SetBlurFunc(bossBlur, ccBoss06BlurParamFuncCB);
            g_sinRot = -1.5707964f;
        }

        actProccess++;

        break;


    case 1:
        t = GetSetTransparency();
        t -= 0.011111111f;
        if (t < 0.0f) {
            t = 0.0f;


            sceVu0CopyVector(pos, m_transferPos);

            actProccess++;
        }
        setTransparency = transparency = t;

        break;


    case 2:
        t = GetSetTransparency();
        t += 0.06666667f;
        if (t > 1.0f) {
            t = 1.0f;


            if (bossBlur) {
                bossBlur->Disable();
            }
            else {
                EntryCmndTarget();
                ChangeAction(0, 1, 0);
            }

            actProccess++;
        }
        setTransparency = transparency = t;

        break;

    case 3:
        if (bossBlur && bossBlur->m_exit) {
            EntryCmndTarget();
            ChangeAction(0, 1, 0);
            SetBlurFunc(bossBlur, m_orgBlurParamFunc);
            bossBlur->Enable();

            sceVu0CopyVector(m_transferPos, centerPos);
        }
        break;
    }
    ccSetDirc(&dirc[2], targetDirc, 0x100);
}

void ccBoss06::OnThinkBackDash()
{
    if (actCount++ == 0) {


        EraseCmndTarget();
        SpdUp(150.0f, 150.0f);


        if (!IsValidArea(posP)) {
            sceVu0FVECTOR cr;
            cameraGetRot(cr, camID);
            moveDirc = 3.1415927f + cr[2];
            if (moveDirc < -3.1415927f) {
                moveDirc += 6.2831855f;
            }
            else if (moveDirc > 3.1415927f) {
                moveDirc -= 6.2831855f;
            }
        }
    }
    else {

        if (!IsValidArea(posP)) {
            EntryCmndTarget();
            moveSpd = 0.0f;
            ClearVector(moveVector);
            ChangeAction(0, 1, 0);
            return;
        }


        if (actCount % 10 == 0) {
            sceVu0FVECTOR cr;
            sceVu0FVECTOR v;

            cameraGetRot(cr, camID);

            if (actProccess) {
                moveDirc = 1.0471976f + cr[2];
            }
            else {
                moveDirc = cr[2] - 1.0471976f;
            }
            actProccess ^= 1;

            if (moveDirc < -3.1415927f) {
                moveDirc += 6.2831855f;
            }
            else if (moveDirc > 3.1415927f) {
                moveDirc -= 6.2831855f;
            }



            ClearVector(v);
            v[0] = 3.0f * cosf(moveDirc);
            v[1] = 3.0f * sinf(moveDirc);
            effSmoke(pos, v, 8.0f, 60, 0x72, 0x200, 0x20);
        }



        if (actCount > 30) {
            EntryCmndTarget();
            moveSpd = 0.0f;
            ClearVector(moveVector);
            ChangeAction(0, 3, 0);
        }
    }

    dirc[2] = moveDirc;
}

void ccBoss06::OnThinkLightBall()
{


    worldman->SetActiveLayer(3);


    if (anm->frameNow <= 40 && (anm->frameNow & 3) == 0) {
        ENTRYAFTERIMAGE_T t;
        t.color = -1;
        t.transSpd = -0.033333335f;
        t.colorAlpha = 0.0f;
        t.colorSpd = 0.0f;
        t.transparency = 1.0f;
        EntryAfterImage(&t);
    }

    switch (actProccess) {
    case 0: {
        ccOmniLight* light;
        sceVu0FVECTOR vp;
        sceVu0FVECTOR d;
        sceVu0FVECTOR offset;
        m_ballSpeed = 100.0f;
        anmBallCharge->SetAnm(ccsc, "ANM_ex61efc0", 0);
        anmBall->SetAnm(ccsc, "ANM_ex61efc1", 0);

        sceVu0CopyVector(m_ballPos, pos);
        m_ballPos[2] = 550.0f;



        light = new ccOmniLight;
        ccSetColor(light->color, 0xFFFFFF, 1.0f);
        light->intensity = 1.0f;
        light->farDownStart = 0.0f;
        light->farDownEnd = 500.0f;
        light->farDownEnd2 = 250000.0f;


        cc3d->lightGrp.AddGrp(light);
        m_light = light;


        m_lightRot = ccRandF(3.1415927f);


        LockPlayer(1);
        EraseCmndTarget();


        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 30000);



        sceVu0CopyVector(vp, pos);
        sceVu0CopyVector(d, dirc);
        d[2] = targetDirc;
        ClearVector(offset);
        offset[0] = 2000.0f;
        vp[2] += 300.0f;
        MagicCamera(vp, d, offset);

        dirc[2] = targetDirc;

        actProccess++;

        break;
    }
    case 1:

        if (anm->frameNow >= 20) {
            int acs;
            sceVu0FVECTOR p;
            sceVu0FMATRIX mat;
            sceVu0FVECTOR offset;
            float rotZ;
            acs = anmBallCharge->AnimateForward();


            sceVu0CopyVector(p, pos);
            p[2] = 550.0f;

            anmBallCharge->SetMatrix_PosRotZYX(p, dirc);
            anmBallCharge->Draw();


            sceVu0CopyVector(p, pos);
            p[2] = 300.0f;



            rotZ = m_lightRot;
            rotZ += 0.20943952f;
            if (rotZ > 3.1415927f) {
                rotZ -= 6.2831855f;
            }
            m_lightRot = rotZ;
            ClearVector(offset);
            offset[0] = 200.0f;
            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, -1.5707964f);
            sceVu0RotMatrixZ(mat, mat, rotZ);
            sceVu0ApplyMatrix(offset, mat, offset);
            ccTransPosW2P(p, p);
            sceVu0AddVector(p, p, offset);
            ccTransPosP2W(p, p);
            m_light->SetTransMatrix(p);




            if (acs) {


                cc3d->DelLightGrp(m_light);
                delete m_light;
                m_light = 0;

                actProccess++;
            }
        }

        break;
    case 2: {
        sceVu0FVECTOR v;
        sceVu0FVECTOR p;
        sceVu0FMATRIX mat;
        float tan;
        tan = atan2f(550.0f, targetDist);

        ClearVector(v);
        sceVu0UnitMatrix(mat);

        if (tan < -3.1415927f) {
            tan += 6.2831855f;
        }
        if (tan > 3.1415927f) {
            tan -= 6.2831855f;
        }

        v[0] = m_ballSpeed;
        sceVu0RotMatrixY(mat, mat, tan);
        sceVu0RotMatrixZ(mat, mat, targetDirc);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(v, mat, v);

        ccTransPosW2P(p, m_ballPos);
        sceVu0AddVector(p, p, v);
        ccTransPosP2W(m_ballPos, p);

        anmBall->AnimateForward();
        anmBall->SetMatrix_PosRotZYX(m_ballPos, dirc);
        anmBall->Draw();



        if (anm->frameNow == 140) {
            sceVu0FVECTOR vp;
            sceVu0FVECTOR d;
            sceVu0FVECTOR offset;
            sceVu0CopyVector(vp, targetPos);
            sceVu0CopyVector(d, dirc);
            ClearVector(offset);
            offset[0] = 1500.0f;
            offset[2] = 100.0f;
            MagicCamera(vp, d, offset);
            vp[2] += 200.0f;
        }



        m_ballSpeed += 2.5f;
        if (m_ballSpeed > 500.0f) {
            m_ballSpeed = 500.0f;
        }
        if (m_ballPos[2] <= 0.0f) {




            actProccess++;



            ccBossSkillDamage(this, targetPos, 21);



            m_ballPos[2] = 0.0f;
            ccBossEffLightBallShockCreate(m_ballPos);

            actCount = 0;
        }
        break;
    }
    case 3:
        if (actCount++ >= 60 && anmStatus) {
            changeCamera(2);
            EndStageEffect(m_stageEff, 0x64000000, 15);
            actCount = 0;
            actProccess++;
        }
        break;
    case 4:


        if (actCount++ == 15) {


            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            EntryCmndTarget();
            UnlockPlayer();
            ChangeNextPattern();
        }
        break;
    }
    worldman->SetActiveLayer(0);
}

void ccBoss06::OnThinkWave()
{
    int aws;
    sceVu0FVECTOR p;
    sceVu0FVECTOR s;
    sceVu0FVECTOR v;
    switch (actProccess) {
    case 0:

        anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);
        anmw->frameSpd = 0x200;
        actProccess++;

        break;
    case 1:

        if (anm->frameNow < 40) {
            break;
        }
        if (anm->frameNow == 40) {
            ccBossEffWaveShockCreate(pos, dirc, 1.0f);
            scFadeDef->EntryFlash(15, 0x00E0FFFF);
        }

        else if (actCount++ == 15) {


            condition.drainSP = 100;
            ccBossSkillDamage(this, pos, 22);
            condition.drainHP = 0;
            condition.drainSP = 0;
        }


        aws = anmw->AnimateForward();

        sceVu0CopyVector(p, pos);
        p[2] += 50.0f;
        s[0] = s[1] = s[2] = 2.0f;
        s[3] = 1.0f;
        anmw->SetMatrix_PosRotZYXScale(p, dirc, s);
        DrawParts(anmw, 0);
        PcKeepThinkParts(anmw, 0);
        if (aws && anmStatus) {
            ChangeNextPattern();
        }



        if (checkCameraShakeRange(pos)) {


            v[0] = 35.0f;
            v[1] = 35.0f;
            v[2] = 35.0f;
            v[3] = 1.0f;

            if (bossCam) {
                bossCam->QuakeCam(v);
            }
        }
        break;
    }
}

void ccBoss06::OnThinkCharm()
{
    unsigned int col;
    col = 0x64FF7FFF;

    if ((anm->frameNow & 7) == 0) {
        ENTRYAFTERIMAGE_T t;
        t.color = -1;
        t.colorSpd = 0.0f;
        t.colorAlpha = 0.0f;
        t.transparency = 1.0f;
        t.transSpd = -0.033333335f;
        EntryAfterImage(&t);
    }

    switch (actProccess) {
    case 0: {
        ccChar* ch;



        int bAlived = 0;
        int i;
        sceVu0FVECTOR d;
        sceVu0FVECTOR offset;
        sceVu0FVECTOR vp;
        for (i = 0; i < 3; i++) {
            ch = ccPartyManager.GetMemberChar(i);
            if (ccCheckTarget(ch) && !ch->condition.dead) {
                bAlived = 1;
            }
        }
        if (!bAlived) {
            ExecPattern(2, -1, 0, 0);
            break;
        }

        LockPlayer(1);
        EraseCmndTarget();


        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(col, 15, 15, 30000);

        dirc[2] = targetDirc;




        sceVu0CopyVector(vp, pos);
        ClearVector(d);
        d[2] = targetDirc;
        ClearVector(offset);
        offset[0] = 1000.0f;
        offset[2] = 150.0f;
        vp[2] += 200.0f;
        MagicCamera(vp, d, offset);













        actProccess++;

        break;
    }
    case 1:

        if (anm->frameNow == 95) {
            ccChar* ch;
            int i;
            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch) && !ch->condition.dead) {
                    ccItemSkillCompel(this, ch, 0x9F, 0);
                }
            }
        }
        else if (anmStatus) {
            EndStageEffect(m_stageEff, col, 15);

            actCount = 0;
            actProccess++;
        }
        break;
    case 2:


        if (actCount++ == 15) {

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();


            changeCamera(2);

            UnlockPlayer();
            EntryCmndTarget();

            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss06::OnThinkEyeLaser()
{
    ccObj* eye0;
    ccObj* eye1;
    sceVu0FVECTOR eyePos[2];
    sceVu0FVECTOR tpos;
    int id;

    switch (actProccess) {
    case 0:

        sceVu0CopyVector(tpos, targetPos);


        eye0 = (ccObj*)anm->GetSubstAdrsF("OBJ_dummy_r_eye", 0);
        eye1 = (ccObj*)anm->GetSubstAdrsF("OBJ_dummy_l_eye", 0);

        eye0->GetWorldPos(eyePos[0]);
        eye1->GetWorldPos(eyePos[1]);


        id = ccBossEffLaserShotCreate(eyePos[0], tpos, 100.0f);
        ccBossEffLaserShotCreate(eyePos[1], tpos, 100.0f);
        m_effLaser = ccGetBossEffAdrs(id);

        actProccess++;

        break;
    case 1:

        if (!m_effLaser->m_bEnabled) {

            if (ccCheckTarget(targetChar)) {
                targetChar->EntryAffect(this, 1, 0, 0, 0);
            }
            ChangeAction(0, 1, 1);
        }
        break;
    }
}

void ccBoss06::OnThinkDead()
{
    switch (actProccess) {

    case 0:
        ccDeleteCmnd(this);
        m_effDead = BeginDeadEffect(2000.0f, 2000.0f);
        actProccess++;

        break;

    case 1:
        if (!IsBossEffEnabled(m_effDead)) {



            OnExit();
        }
        break;
    }
}

void ccBoss06::OnThinkDrain()
{

    cheatHP = 0;






    HP = 6000;
    maxHP = 6000;


    SetPatternMode(3);


    ChangeAction(12, 3, 1);
    moveSpd = 0.0f;
}

void ccBoss06::OnThinkEpitaph()
{

    int count = actCount++;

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

void ccBoss06::OnThinkEpitaphWave()
{
    int aws;
    sceVu0FVECTOR v;
    switch (actProccess) {
    case 0:
        anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);
        anmw->frameSpd = 0x200;
        actProccess++;

        break;
    case 1:

        if (anm->frameNow < 35) {
            break;
        }
        if (actCount++ == 0) {
            ccBossEffWaveShockCreate(pos, dirc, 2.0f);
            scFadeDef->EntryFlash(15, 0x80E0FFFF);
        }
        else if (actCount == 15) {


            condition.drainSP = 100;
            ccBossSkillDamage(this, pos, 22);
            condition.drainSP = condition.drainHP = 0;
        }


        aws = anmw->AnimateForward();
        anmw->SetMatrix_PosRotZYX(pos, dirc);
        anmw->Draw();
        if (anmStatus && aws) {
            ChangeAction(12, 3, 1);
        }

        if (checkCameraShakeRange(pos)) {


            v[0] = 35.0f;
            v[1] = 35.0f;
            v[2] = 35.0f;
            v[3] = 1.0f;

            if (bossCam) {
                bossCam->QuakeCam(v);
            }
        }
        break;
    }
}

void ccBoss06::OnThinkDataDrainAtk()
{
    int pn;
    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        LockPlayer(0);
        EraseCmndTarget();

        pn = ccPartyManager.CheckMemberID(targetChar->base->id);
        OpenDrainMenu(ccMenu, pn);

        actProccess++;

        break;
    case 1:


        if (ccMenu->CheckMenuType() == -1) {
            UnlockPlayer();
            EntryCmndTarget();

            if (ccCheckTarget(targetChar) && !targetChar->condition.dead) {
                targetChar->EntryAffect(this, 13, 0, 0, 0);
            }
            ChangeNextPattern();

            actProccess++;
        }
        break;
    }
}

void ccBoss06::OnThinkMagic()
{
    int cnt;
    sceVu0FVECTOR vp, d, offset;
    float height;
    cnt = actCount++;

    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();



        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 3000);
        LockPlayer(1);
        EraseCmndTarget();




        height = 200.0f;

        sceVu0CopyVector(vp, targetPos);
        vp[2] = height;
        ClearVector(d);
        d[2] = targetDirc;

        ClearVector(offset);
        offset[0] = 1000.0f;


        MagicCamera(vp, d, offset);

        actProccess++;

        break;
    case 1:


        if (cnt == 15) {
            int tbl[4] = { 0xE4, 0xDC, 0xCC, 0x104 };

            m_skillID = tbl[abs(ccSys->count % 4)];
            ccItemSkillRequest(this, targetChar, m_skillID, 1);

            actCount = 0;
            actProccess++;
        }
        break;
    case 2: {
        int wt;


        switch (m_skillID) {
        case 0xE4:
            wt = 90;
            break;
        case 0xDC:
            wt = 120;
            break;
        case 0xCC:
            wt = 150;
            break;
        case 0x104:
            wt = 120;
            break;
        }
        if (cnt == wt) {
            EndStageEffect(m_stageEff, 0x64000000, 15);
            actCount = 0;
            actProccess++;
        }

        break;
    }
    case 3:

        if (cnt == 15) {
            EntryCmndTarget();

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            UnlockPlayer();
            changeCamera(2);

            ChangeNextPattern();
        }
    }
}
