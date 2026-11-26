// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1038 after 191
#pragma name_counter 1076 after 223
#pragma name_counter 1118 after 252
#pragma name_counter 900191 after 312
#pragma name_counter 1178 after 313
#pragma name_counter 1201 after 328
#pragma name_counter 1372 after 458
#pragma name_counter 1502 after 564
#pragma name_counter 900192 after 579
#pragma name_counter 1517 after 580
#pragma name_counter 1568 after 626
#pragma name_counter 1795 after 803
#include "source/eventarea.h"
#include "source/boss.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/menuwin.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "source/areab0.h"
#include "source/effect2.h"
#include "source/bosseff.h"
#include "source/effect.h"

#include "system/fade.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

#include "libvu0.h"
#include "math.h"
#include "stdlib.h"

static int SelectRandomSkill(const int (&choices)[3])
{
    return choices[abs(ccRand() % 3)];
}

inline void SetBlurFunc(ccBossBlur* b, void (*f)(float*, float*, unsigned int*))
{
    b->m_func = f;
}

class ccBoss07 : public ccBoss {
public:
    /* 0x29350 */ ccAnm* anmw;
    /* 0x29354 */ ccIBossEff* m_effAura;
    /* 0x29358 */ ccIBossEff* m_effSpike;
    /* 0x2935C */ ccIBossEff* m_effPoison;
    /* 0x29360 */ ccIBossEff* m_effDead;
    /* 0x29364 */ ccIBossEff* m_effPhantom;
    /* 0x29368 */ ccEffect* m_effStart;
    /* 0x2936C */ int m_skillID;
    /* 0x29370 */ int m_stageEff;
    /* 0x29374 */ ccChar* m_revengeChar;
    /* 0x29378 */ int m_modeID;
    /* 0x2937C */ int m_modeCount;
    /* 0x29380 */ int m_reserveRevenge;
    /* 0x29384 */ int m_reserveChangeMode;
    /* 0x29388 */ int m_revengeTime;
    /* 0x2938C */ int m_afterRevengeOff;
    /* 0x29390 */ int m_bPlayTearStream;
    /* 0x29394 */ int m_patternMode;
    /* 0x29398 */ int m_defMode;
    /* 0x2939C */ float m_blendRate;
    /* 0x293A0 */ unsigned int m_blendColor;

    ccBoss07();
    int ExecPatternIndex(int* _patTbl, int _index);
    void Think();
    void SetPatternMode(int m);
    void OnMagicCamera(float* vp, float* d, float* offset, int id);
    void SetDefMode(int d);
    void PreDrawAnm();
    void Main();
    void Affect();
    ~ccBoss07();
    void OnThinkNeutral();
    void OnThinkDrain();
    void OnThinkDead();
    void OnThinkSacrifice();
    void OnThinkWave();
    void OnThinkSkill();
    void OnThinkDashCenter();
    void OnThinkMagic();
    void OnThinkPhantom();
    void OnThinkDataDrainAtk();
    void OnThinkSpikeShot();
    static void _SpikeShotCB(ccChar* ch, float* pos, int index);
    void OnThinkWander();
    void OnThinkTransfer();
    void OnThinkChase();
    void OnThinkEscape();
    void OnThinkReturn();
    void OnThinkEpitaph();
    void OnThinkEpitaphWave();
    void OnThinkPoison();
#ifdef PC_PORT
    void RedrawThinkEff()
    {
        if (actNum == 4 && actProccess == 1 && anm->frameNow >= 40) {
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            worldman->SetActiveLayer(3);
            anmw->Draw();
            worldman->SetActiveLayer(0);
        }
    }
#endif

    static ccBoss07* cmn_thisPtr;
}; /* size 0x293b0 */
#ifndef PC_PORT
typedef char check_size_ccBoss07[sizeof(ccBoss07) == 0x293b0 ? 1 : -1];
#endif

ccBoss07* ccBoss07::cmn_thisPtr;

static char* boss0xAnmTbl[28] = {
    "ANM_ex71nut0", 0, 0, 0, "ANM_ex71atc0", 0, 0, 0, 0, 0, 0, 0, "ANM_ex7xnut0", "ANM_ex7xatc0", "ANM_ex7xdea0", 0, 0, 0, 0, 0, 0, "ANM_ex71in0", 0, 0, 0, 0, 0, 0,
};
// Unused; retail's link dropped it
static char* boss07ShieldClutTbl[3];

static int boss07NormalActTbl[32] = {
    2, 90, 4, 1, 2, 150, 10, -1, 3, 17, 2, 90, 14, 2, 60, 4, 1, 3, 19, 2, 120, 10, -1, 2, 150, 4, 2, 60, 1, 3, 21, -1,
};

static int boss07SuperActTbl[35] = {
    2, 90, 20, 4, 1, 2, 90, 10, -1, 2, 150, 2, 60, 3, 19, 17, 2, 90, 14, 2, 60, 4, 1, 3, 15, 10, -1, 4, 2, 60, 1, 2, 150, 21, -1,
};

static int boss07EpitaphActTbl[22] = {
    2, 120, 4, 2, 60, 1, 3, 2, 90, 19, 3, 2, 120, 10, -1, 3, 11, 151, 2, 120, 21, -1,
};

static void ccThBoss07Delete(void* bs)
{

    delete (ccBoss07*)bs;
}

void ccThBoss07(ccTscb* tscb)
{
    ccBoss07* bs;
    tscb->name = "BOSS07";



    bs = new ccBoss07;

    SetDeleteFunc(tscb, ccThBoss07Delete, bs);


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

ccBoss07::ccBoss07()
{

    SetBaseParam(ccGetBossParam(6), &param);


    actAnmTbl = boss0xAnmTbl;


    OffExit();

    OnDraw();

    OnBodyHit();

    OnCheatHP();





    ((ccChar*)plw.pw)->GetPos(pos);
    ((ccChar*)plw.pw)->GetDirc(dirc);
    pos[1] -= 500.0f;



    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);


    ccsc = ccStream::GetCCSAdrs("x71");









    anm = new ccAnm;

    ChangeAction(0, 0, 4);


    anmw = new ccAnm;













    ccEntryCmnd(this);


    m_stageEff = -1;
    m_modeID = 0;
    m_modeCount = 0;
    m_effAura = 0;
    m_revengeTime = 0;
    m_revengeChar = 0;
    m_afterRevengeOff = 0;
    m_effDead = 0;
    m_reserveRevenge = 0;
    m_reserveChangeMode = -1;
    m_bPlayTearStream = 0;


    m_blendRate = 0.0f;
    m_blendColor = 0x404080;


    cmn_thisPtr = this;

    InitAfterImage(anm, 30);
    InitStageEffect();
    InitCenterPos();
    InitBossEffect(32);
    InitBossCamera(200.0f, 1000.0f);


    bossBlur->Enable();
    SetBlurFunc(bossBlur, ccBoss03BlurParamCB);


    SetPatternMode(0);


    SetDefMode(0);
}

ccBoss07::~ccBoss07()
{
    delete anmw;
    delete anm;
}

int ccBoss07::ExecPatternIndex(int* _patTbl, int _index)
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
    case 21:
        ChangeAction(6, 3, 4);
        break;
    case 17:

        ChangeAction(21, 3, 4);
        break;
    case 20:

        ChangeAction(25, 3, 4);
        break;
    case 14:

        ChangeAction(3, 3, 4);
        break;
    case 15:

        ChangeAction(5, 3, 4);
        break;
    case 2:



        st = patTbl[index++];
        if (st == -1 && checkPartyAnnihilation() == 0) {

            st = 30;
        }

        SetStopTime(st);

        if (CheckEpitaph()) {
            ChangeAction(12, 3, 4);
        }
        else {
            ChangeAction(0, 1, 4);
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
            int s[3] = { 0x9D, 0x9E, 0xA0 }; // The unused choice still advances the random sequence.
            SelectRandomSkill(s);

            ChangeAction(22, 3, 4);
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
    case 19:

        ChangeAction(23, 3, 4);
        break;
    default:

        index = ccBoss::ExecPatternIndex(_patTbl, _index);
        break;
    }


    return index;
}

void ccBoss07::SetPatternMode(int m)
{







    int* tbl[3] = { boss07NormalActTbl, boss07SuperActTbl, boss07EpitaphActTbl };

    m_patternMode = m;

    SetPatternTbl(tbl[m]);
    patIndex = ExecPatternIndex(tbl[m], 0);
}

void ccBoss07::OnMagicCamera(float* vp, float* d, float* offset, int id)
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

    if (id == 3) {
        changeCamera(3);
        cameraSetPos(cp, 3);
        cameraSetView(vp, 3);
    }
    else if (bossCam && id == 2) {
        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cp, vp);
    }
}

void ccBoss07::SetDefMode(int d)
{
    ccBossParamData* b;









    m_defMode = d;


    if (d == 0) {
        b = ccGetBossParam(42);

        base = &b->base;
        param.real = b->elm;
    }
    else if (d == 1) {
        b = ccGetBossParam(43);

        base = &b->base;
        param.real = b->elm;
    }
    else if (d == 2) {

        SetBaseParam(ccGetBossParam(6), &param);
    }
}

void ccBoss07::Main()
{
    ccBoss::Main();
    if (!PC_IsFixedTick()) {
        return;
    }

    condition.hold = 0;


    if (lockPlayer && !CheckEpitaph() && ((ccBossParam*)personality)->PPcount > 0) {
        ((ccBossParam*)personality)->PPcount++;
    }
}

void ccBoss07::Affect()
{
    short p0;
    short hp;
    short mhp;
    short affectType; // Unused
    mhp = GetMaxHP();
    hp = HP;
    p0 = GetAffectParam(0);
    if (lockPlayer) {
        return;
    }
    if (this->affectType != 21) {
        if (actForbid == 2 || lockPlayer) {
            return;
        }
    }




    switch (this->affectType) {
    case 13:


        this->affectType = 0;
        break;
    case 21:

        OnThinkDrain();

        ((ccBossParam*)personality)->SetPP(-1);
        ((ccBossParam*)personality)->PPcount = 0;

        break;
    default:





































































        ccBoss::Affect();
        break;
    }
    affectType = GetAffectType();


    if (CheckEpitaph()) {
        return;
    }
    switch (affectType) {
    case 1:
    case 3:



        if (m_patternMode == 0) {
            if (GetPP() >= GetMaxPP() >> 1) {
                SetPatternMode(1);
            }
        }

        if (CheckEpitaph()) {
            return;
        }
        switch (m_defMode) {
        case 0:
            if (ccSkillCheckType(affectParam[1]) == 0) {

                effResistantShield(this, 0, -1);
            }
            break;
        case 1:

            if (ccSkillCheckType(affectParam[1]) == 1) {

                effResistantShield(this, 1, -1);
            }
            break;
        }
        break;
    }
}

void ccBoss07::PreDrawAnm()
{
    if (actNum != 21 || actProccess != 2) {
        ccBoss::PreDrawAnm();
    }

    if (actNum == 21 && m_blendRate > 0.0f) {

        ccDrawEnv::active->SetFogBlend(m_blendRate, m_blendColor);
    }
}

void ccBoss07::Think()
{















    switch (actNum) {


    case 0:
        OnThinkNeutral();
        break;


    case 1:
    case 2:
        ChangeAction(0, 1, 0);
        break;


    case 3:
        OnThinkSpikeShot();
        break;


    case 4:
        OnThinkWave();
        break;


    case 5:
        OnThinkSacrifice();
        break;

    case 26:
        OnThinkPoison();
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


    case 14:
        OnThinkDead();
        break;



    case 20:
        OnThinkWander();
        break;


    case 17:
        OnThinkReturn();
        break;

    case 7:
        OnThinkDashCenter();
        break;


    case 18:
        OnThinkChase();
        break;

    case 21:
        OnThinkTransfer();
        break;

    case 22:
        OnThinkSkill();
        break;

    case 6:
        OnThinkPhantom();
        break;

    case 16:
        OnThinkEscape();
        break;

    case 23:
        OnThinkMagic();
        break;

    case 25:
        OnThinkDataDrainAtk();
        break;


    default:
        ChangeAction(0, 0, 4);
        break;
    }
}

void ccBoss07::OnThinkNeutral()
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

void ccBoss07::OnThinkDrain()
{

    cheatHP = 0;


    ChangeAction(12, 3, 4);


    SetDefMode(2);






    HP = 7000;
    maxHP = 7000;


    SetPatternMode(2);

    moveSpd = 0.0f;


    if (m_effAura) {
        m_effAura->m_bEnabled = 0;
    }
    m_effAura = 0;
}

void ccBoss07::OnThinkDead()
{
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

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

void ccBoss07::OnThinkSacrifice()
{
    sceVu0FVECTOR tp;
    sceVu0FVECTOR offset;
    int pn;
    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(2, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        LockPlayer(1);
        EraseCmndTarget();





        ZERO_VECTOR(offset);
        sceVu0CopyVector(tp, targetChar->pos);

        offset[0] = 1000.0f;
        offset[2] = 200.0f;
        tp[2] = 50.0f;
        dirc[2] = targetDirc;
        OnMagicCamera(tp, dirc, offset, 2);




        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 30, 15, 30000);

        actProccess++;

        break;
    case 1:

        if (actCount++ == 30) {

            pn = ccPartyManager.CheckMemberID(targetChar->base->id);
            ccMenu->RequestStreamMenu(97, 1 << pn);

            actCount = 0;
            actProccess++;
        }

        break;
    case 2:

        if (ccMenu->CheckMenuType() == -1) {

            EndStageEffect(m_stageEff, 0x64000000, 30);


            if (ccCheckTarget(targetChar) && !targetChar->condition.dead) {
                targetChar->EntryAffect(this, 1, 9999, 0, 0);
            }
            actProccess++;
        }

        break;
    case 3:

        if (actCount++ == 60) {


            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();


            if (bossCam) {
                bossCam->SetMode(6, 0.0f, 0, 0);
            }

            UnlockPlayer();
            EntryCmndTarget();
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss07::OnThinkWave()
{
    unsigned int frameNow;
    sceVu0FVECTOR v;
    int aws;
    switch (actProccess) {
    case 0:
        anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);
        anmw->frameSpd = 0x200;

        actProccess++;

        break;
    case 1:

        frameNow = anm->frameNow;
        if (frameNow >= 40) {
            if (frameNow == 40) {
                ccBossEffWaveShockCreate(pos, dirc, 1.0f);
            }

            if (actCount++ == 15) {

                ccBossSkillDamage(this, pos, 23);
            }






            v[0] = 35.0f;
            v[1] = 15.0f;
            v[2] = 35.0f;
            v[3] = 1.0f;

            if (bossCam) {
                bossCam->QuakeCam(v);
            }
            aws = anmw->AnimateForward();
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            worldman->SetActiveLayer(3);
            anmw->Draw();
            worldman->SetActiveLayer(0);

            if (anmw && anmStatus) {
                ChangeNextPattern();
            }
        }
        break;
    }
}

inline void MagicCamPos(float* cp, float* tpos, float d)
{
    float op[4];
    float mat[4][4];
    float tp[4];

    ZERO_VECTOR(op);
    op[0] = 1500.0f;
    op[2] = 50.0f;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0RotMatrixZ(mat, mat, d);
    sceVu0ApplyMatrix(op, mat, op);
    ccTransPosW2P(tp, tpos);
    sceVu0AddVector(cp, tp, op);
    ccTransPosP2W(cp, cp);
}

void ccBoss07::OnThinkSkill()
{
    int cnt;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR cp;
    cnt = actCount++;

    ccSetDirc(&dirc[2], targetDirc, 0x100);

    switch (actProccess) {
    case 0:


        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar)) {
            ExecPattern(2, -1, 0, 0);
            break;
        }



        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 30000);



        sceVu0CopyVector(vp, targetPos);
        vp[2] = 200.0f;
        MagicCamPos(cp, targetPos, targetDirc);
        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cp, vp);

        EraseCmndTarget();
        LockPlayer(1);

        m_effStart = 0;

        actCount = 0;
        actProccess++;


        break;
    case 1:

        if (cnt == 60) {

            int s[3] = { 0x9D, 0x9E, 0xA0 };
            m_skillID = SelectRandomSkill(s);
            m_effStart = effSkillStart(this, m_skillID, 0, 0);
        }

        if (m_effStart && m_effStart->endFlag) {
            m_effStart = 0;

            EntryCmndTarget();

            ccItemSkillCompel(this, targetChar, m_skillID, 0);
            EraseCmndTarget();




            actCount = 0;
            actProccess++;
        }
        break;
    case 2:



        if (cnt == 50) {
            EndStageEffect(m_stageEff, 0x64000000, 15);

            actProccess++;
            actCount = 0;
        }


        break;
    case 3:


        if (cnt == 15) {
            bossCam->SetMode(6, 0.0f, 0, 0);


            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();

            UnlockPlayer();
            EntryCmndTarget();

            changeCamera(2);
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss07::OnThinkDashCenter()
{
    sceVu0FVECTOR tpP;
    SpdUp(50.0f, 50.0f);

    switch (actProccess) {
    case 0:
        EraseCmndTarget();

        actProccess++;

        ccSeOn3D(0xE5, pos);

        break;
    case 1:





        if ((actCount & 3) == 3) {
            EntryAfterImage(0);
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

        actCount++;

        break;
    case 2:

        EntryCmndTarget();
        ChangeNextPattern();
        break;
    }
}

void ccBoss07::OnThinkMagic()
{
    int cnt;
    sceVu0FVECTOR vp, cp;
    cnt = actCount++;

    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead != 0) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();


        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 3000);
        LockPlayer(1);
        EraseCmndTarget();




        sceVu0CopyVector(vp, targetPos);
        vp[2] = 200.0f;
        MagicCamPos(cp, targetPos, targetDirc);
        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cp, vp);

        actProccess++;

        break;
    case 1:



        if (cnt == 75) {
            int tbl[2] = { 0x114, 0x11C };

            m_skillID = tbl[1];
            ccItemSkillRequest(this, targetChar, m_skillID, 1);

            actCount = 0;
            actProccess++;
        }
        break;
    case 2: {
        int wt;


        switch (m_skillID) {
        case 0x114:
        case 0x10C:
            wt = 120;
            break;
        default:
            wt = 240;
            break;
        }

        if (bossCam && cnt >= 100 && cnt <= 160) {
            sceVu0FVECTOR v;
            v[0] = 35.0f;
            v[1] = 35.0f;
            v[2] = 35.0f;
            v[3] = 1.0f;
            bossCam->QuakeCam(v);

            if ((cnt - 100) % 20 == 0) {

                ccMenu->menuNoiz->SetNoizBs(20);
            }
        }

        if (cnt == wt) {
            EndStageEffect(m_stageEff, 0x64000000, 15);

            actProccess++;
            actCount = 0;
        }
        break;
    }
    case 3:

        if (cnt == 15) {

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();

            EntryCmndTarget();
            UnlockPlayer();
            if (bossCam) {
                bossCam->SetMode(6, 0.0f, 0, 0);
            }

            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss07::OnThinkPhantom()
{
    sceVu0FVECTOR tPos;
    ccChar* ch;
    int id;

    switch (actProccess) {





    case 0:
        ch = plw.pw;
        if (!ccCheckTarget(ch) || ch->condition.dead) {
            ch = SelectTarget(0, 999999.0f);
            if (!ccCheckTarget(ch) || ch->condition.dead) {
                ExecPattern(2, -1, 0, 0);
                break;
            }
        }
        sceVu0CopyVector(tPos, ch->pos);


        LockPlayer(1);


        EraseCmndTarget();




        id = ccBossEffPhantomCreate(tPos, centerDirc);
        m_effPhantom = ccGetBossEffAdrs(id);

        actProccess++;

        break;


    case 1:
        if (m_effPhantom && !m_effPhantom->m_bEnabled) {



            ccBossSkillDamage(this, pos, 25);



            UnlockPlayer();


            EntryCmndTarget();


            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss07::OnThinkDataDrainAtk()
{
    int pn;
    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(3, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        LockPlayer(0);
        EraseCmndTarget();


        pn = ccPartyManager.CheckMemberID(targetChar->base->id);
        ccMenu->RequestStreamMenu(98, 1 << pn);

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
        }
        break;
    }
}

void ccBoss07::OnThinkSpikeShot()
{

    switch (actProccess) {


    case 0:
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        m_effSpike = ccGetBossEffAdrs(ccBossEffSpikeRainCreate(targetChar, this, _SpikeShotCB));

        actProccess++;

        break;

    case 1:
        if (ccCheckTarget(targetChar) && !targetChar->condition.dead) {
            targetChar->EntryAffect(this, 5, 0, 0, 0);
        }








        if (IsBossEffEnabled(m_effSpike) == 0) {
            ChangeNextPattern();
        }
        break;
    }
}

static inline void SpikeHit(ccBoss07* bs, ccChar* ch, float* pos, int index)
{
    if (bs && ccCheckTarget(ch) && ch->condition.dead == 0) {
        ccBossSkillDamage(bs, ch, 24);
        if ((index & 7) == 0) {
            ccSeOn3D(0xAB, pos);
            ccBossEffEruptionCreate(pos, 0x66, 100.0f, 10.0f);
        }
    }
}

inline void ccBoss07::_SpikeShotCB(ccChar* ch, float* pos, int index)
{
    SpikeHit(cmn_thisPtr, ch, pos, index);
}

void ccBoss07::OnThinkWander()
{
    moveSpd = 5.0f;

    if (stop || condition.hold) {
        moveSpd = 0.0f;
        return;
    }

    if (!IsValidArea(posP)) {
        SetStopTime(30);
        ChangeAction(15, 3, 4);
    }

    switch (actProccess) {
    case 0:

        moveDirc = ccRandF(3.1415927f);
        actCount = ccRand() % 30 + 60;
        actProccess++;

        break;
    case 1:

        if (actCount-- == 0) {
            ChangeAction(15, 3, 4);
        }
        break;
    }

    ccSetDirc(&dirc[2], moveDirc, 0x100);
}

inline void OpenTransferMenu(ccMenuCtrl* m)
{
    m->streamNum = 0x60;
    m->streamFlag = 0;
    m->openReqNum = 0x104A;
    m->mode = 0;
    m->firstTime = 1;
}

void ccBoss07::OnThinkTransfer()
{

    switch (actProccess) {
    case 0:


        EraseCmndTarget();



        m_blendRate = 0.0f;





        actProccess++;

        break;
    case 1:



        if (anm->frameNow >= 90) {
            OpenTransferMenu(ccMenu);
            actProccess++;
        }
        break;
    case 2:


        if (ccMenu->CheckMenuType() == -1) {


            UnlockPlayer();









            ccBossEffTransEffectCreate(pos);

            actProccess++;
        }

        break;
    case 3:


        if (actProccess != 0) {
            sceVu0FVECTOR v;
            v[0] = 35.0f;
            v[1] = 15.0f;
            v[2] = 35.0f;
            v[3] = 1.0f;
            if (bossCam) {
                bossCam->QuakeCam(v);
            }
        }


        m_blendRate += 1.0f;
        if (m_blendRate > 70.0f) {
            m_blendRate = 70.0f;
        }
        if (anmStatus) {
            sceVu0FVECTOR offset;
            sceVu0FMATRIX mat;
            ZERO_VECTOR(offset);
            offset[0] = ccRandF(2000.0f);


            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
            sceVu0ApplyMatrix(offset, mat, offset);
            sceVu0AddVector(posP, centerPosP, offset);

            ccTransPosP2W(pos, posP);

            anm->SetAnm(ccsc, "ANM_ex71out0", 0);


            ccBossEffTransEffectCreate(pos);

            actCount = 0;
            actProccess++;
        }
        break;
    case 4:

        if (actCount++ == 45) {
            ccBossEffTransEffectCreate(pos);
        }
        if (actCount > 45) {

            if (actProccess != 0) {
                sceVu0FVECTOR v;
                v[0] = 35.0f;
                v[1] = 15.0f;
                v[2] = 35.0f;
                v[3] = 1.0f;
                if (bossCam) {
                    bossCam->QuakeCam(v);
                }
            }
        }

        if (anm->frameNow >= 80 && anm->frameNow <= 100) {
            m_blendRate -= 3.5f;
        }
        if (m_blendRate < 0.0f) {
            m_blendRate = 0.0f;
        }
        if (anmStatus) {





            if (m_defMode == 0) {
                SetDefMode(1);
            }
            else {
                SetDefMode(0);
            }


            EntryCmndTarget();

            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss07::OnThinkChase()
{
    int cnt;
    int targetDead;
    switch (actProccess) {
    case 0:


        targetChar = SelectTarget(3, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        moveDirc = targetDirc;
        moveSpd = 100.0f;

        EraseCmndTarget();

        actProccess++;

        break;
    case 1:


        cnt = actCount++;


        if ((cnt & 3) == 0) {
            EntryAfterImage(0);
            if (cnt == 0) {
                ccSeOn3D(0x39, pos);
            }
        }


        targetDead = 0;
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            targetDead = 1;
        }

        if (targetDist <= 150.0f || cnt >= 150 || !IsValidArea(posP) || targetDead) {
            actProccess++;
            EntryCmndTarget();
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss07::OnThinkEscape()
{
    int cnt;
    float d;
    float md;
    cnt = actCount++;

    moveSpd = 30.0f;



    if ((cnt & 31) == 0) {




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

void ccBoss07::OnThinkReturn()
{
    moveSpd = 5.0f;
    moveDirc = centerDirc;
    dirc[2] = moveDirc;

    if (stop || condition.hold) {
        moveSpd = 0.0f;
        return;
    }

    switch (actProccess) {
    case 0:

        actCount = ccRand() % 30 + 90;
        actProccess++;

        break;
    case 1:

        if (actCount-- == 0) {
            SetStopTime(30);
            ChangeAction(15, 3, 4);
        }
        break;
    }
}

void ccBoss07::OnThinkEpitaph()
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

void ccBoss07::OnThinkEpitaphWave()
{
    sceVu0FVECTOR v;
    int aws;
    switch (actProccess) {
    case 0:


        anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);
        anmw->frameSpd = 0x200;




        actProccess++;

        break;
    case 1:

        if (actCount++ >= 29) {
            if (actCount == 30) {
                ccBossEffWaveShockCreate(pos, dirc, 1.0f);
                scFadeDef->EntryFlash(15, 0x80E0FFFF);
            }
            else if (actCount == 45) {


                ccBossSkillDamage(this, pos, 23);
            }






            v[0] = 35.0f;
            v[1] = 15.0f;
            v[2] = 35.0f;
            v[3] = 1.0f;

            if (bossCam) {
                bossCam->QuakeCam(v);
            }

            aws = anmw->AnimateForward();
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            DrawParts(anmw, 1);
            PcKeepThinkParts(anmw, 1);
            if (anmStatus && aws) {


                ChangeNextPattern();
            }
        }
        break;
    }
}

void ccBoss07::OnThinkPoison()
{
}
