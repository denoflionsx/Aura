// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1061 after 193
#pragma name_counter 1152 after 257
#pragma name_counter 1699 after 711
#pragma name_counter 900193 after 726
#pragma name_counter 1714 after 727
#pragma name_counter 1880 after 865
#pragma name_counter 1975 after 933
#pragma name_counter 2016 after 968
#pragma name_counter 2388 after 1257
#pragma name_counter 900194 after 1317
#pragma name_counter 2448 after 1321
#include "libvu0.h"
#include "stdlib.h"
#include "string.h"
#include "source/gamectrl.h"
#include "source/skill.h"
#include "math.h"
#include "source/boss.h"
#include "source/calc.h"
#include "system/libccs.h"
#include "source/camera.h"
#include "source/bosscam.h"
#include "source/menu.h"
#include "source/particle.h"
#include "source/party.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "system/fade.h"
#include "source/world_man.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "system/font.h"
#include "system/syshelper.h"
#include "system/libcc3d.h"
#include "system/libccs2.h"
#include "source/common.h"
#include "source/bosseff.h"
#include "source/effect2.h"
#include "source/boss08.h"

class ccBoss08KillerEye : public ccBoss {
public:
    /* 0x29350 */ int m_pauseFlag;
    /* 0x29354 */ ccIBossEff* m_bossEff;
    /* 0x29360 */ ENTRYAFTERIMAGE_T m_eai;
    /* 0x293B0 */ unsigned short m_rotSpeed[4];

    ccBoss08KillerEye();
    void Affect();
    void Think();
    int ExecPatternIndex(int* _patTbl, int _index);
    void ChangeNextPattern();
    void Main();
    ~ccBoss08KillerEye();
    void Generate();
    void Attack();
    void OnThinkNeutral();
    void OnThinkGenerate();

    float GetTransparency() const
    {
        return transparency;
    }

    void OnThinkBodyPress();
    void OnThinkDead();
}; /* size 0x293c0 */
#ifdef __MWERKS__
typedef char check_size_ccBoss08KillerEye[sizeof(ccBoss08KillerEye) == 0x293c0 ? 1 : -1];
#endif

class ccBoss08Eye : public ccBoss {
public:
    /* 0x29350 */ sceVu0FVECTOR m_posB;
    /* 0x29360 */ sceVu0FVECTOR m_posBP;
    /* 0x29370 */ sceVu0FVECTOR m_moveVectorB;
    /* 0x29380 */ sceVu0FVECTOR m_rotDirc;
    /* 0x29390 */ float m_moveDircB;
    /* 0x29394 */ float m_moveSpdB;
    /* 0x29398 */ float m_colorBlend;

    ccBoss08Eye();
    void Think();
    void PreDrawAnm();
    void Move();
    void Order(int cmd);
    void Main();
    ~ccBoss08Eye();
    void OnThinkNeutral();
    void OnThinkTeraLaser();
    void OnThinkLaser();
    void CalcMasterCoord();

    float GetTransparency() const
    {
        return transparency;
    }
}; /* size 0x293a0 */
#ifdef __MWERKS__
typedef char check_size_ccBoss08Eye[sizeof(ccBoss08Eye) == 0x293a0 ? 1 : -1];
#endif

class ccBoss08_c : public ccBoss {
public:
    /* 0x29350 */ ccAnm* anmw;
    /* 0x29354 */ ccDummyPosChunk* dmyEye;
    /* 0x29358 */ ccIBossEff* m_effLaser[16];
    /* 0x29398 */ ccParticleGenerator* m_genEnergy;
    /* 0x293A0 */ ccBoss08KillerEye m_killerEyeTbl[3];
    /* 0xA4EE0 */ int m_stageEff;
    /* 0xA4EE4 */ int m_patMode;
    /* 0xA4EE8 */ ccIBossEff* m_bossEff;
    /* 0xA4EF0 */ sceVu0FVECTOR m_camSpeed;
    /* 0xA4F00 */ sceVu0FVECTOR m_eyeCenterOffset;
    /* 0xA4F10 */ sceVu0FVECTOR m_oldPos;
    /* 0xA4F20 */ int m_pauseSlaveFlag;
    /* 0xA4F24 */ int m_attackIndex;
    /* 0xA4F28 */ int m_attackSlave;
    /* 0xA4F2C */ int m_slvAtkMode;

    static ccBoss08_c* cmn_thisPtr;

    ccBoss08_c();
    void Affect();
    void Think();
    void Slave();
    void ChangeAction(short n, short forbid, int af);
    void PreDrawAnm();
    void OnExit();
    int IsValidArea(float* _posP);
    int ExecPatternIndex(int* _patTbl, int _index);
    void Main();
    ~ccBoss08_c();
    static int TeraLaserDamageCB(float* p);
    void SetPatternMode(int m);
    void OnMagicCamera(float* vp, float* d, float* offset, int id);
    void OnPauseSlave();
    void OffPauseSlave();
    void OnThinkNeutral();
    void OnThinkDmg();
    void OnThinkDataDrain();
    void OnThinkEntryEye();
    void OnThinkWave();
#ifdef PC_PORT
    void RedrawThinkEff()
    {
        if (actNum == 6 && actProccess == 1 && anm->frameNow >= 70) {
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            worldman->SetActiveLayer(3);
            anmw->Draw();
            worldman->SetActiveLayer(0);
        }
    }
#endif
    void OnThinkTeraLaser();
    void OnThinkSlaveAttack();

    int GetSlaveAttackMode() const
    {
        return m_slvAtkMode;
    }

    int GetAttackSlave() const
    {
        return m_attackSlave;
    }

    void OnThinkWander();
    void OnThinkLaser();
    void SetupSlave();
    void EntryKiller(int n);
    void CalcTeraLaserPos();
    void SetupRefrectLaserPos();
    void ResetRefrectLaserPos();
    void CalcLaserTurningPoints(ccChar** chTbl, int* ptNum);
    ccBoss08KillerEye* GetKillerEyeTbl();
    ccBoss08Eye* GetEyeTbl();
}; /* size 0xa4f30 */
#ifdef __MWERKS__
typedef char check_size_ccBoss08_c[sizeof(ccBoss08_c) == 0xa4f30 ? 1 : -1];
#endif

void _RefrectLaserCB(ccChar* ch);

// Sets cp 2.22 units from tpos along d
inline void DriftPos(float* cp, float* tpos, float d)
{
    float op[4];
    float mat[4][4];
    float tp[4];

    ZERO_VECTOR(op);
    op[0] = 2.2222223f;
    op[2] = 0.0f;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0RotMatrixZ(mat, mat, d);
    sceVu0ApplyMatrix(op, mat, op);
    ccTransPosW2P(tp, tpos);
    sceVu0AddVector(cp, tp, op);
    ccTransPosP2W(cp, cp);
}

// Along rotation r at speed v, with random spin
inline void LaunchEye(ccBoss08KillerEye* s, float* r, float v)
{
    int rnd = rand() >> 3;
    sceVu0FVECTOR d;
    sceVu0FMATRIX m;

    ZERO_VECTOR(d);
    d[0] = 1.0f;
    sceVu0UnitMatrix(m);
    sceVu0RotMatrixX(m, m, r[0]);
    sceVu0RotMatrixY(m, m, -r[1]);
    sceVu0RotMatrixZ(m, m, r[2]);
    sceVu0ApplyMatrix(d, m, d);
    sceVu0ScaleVector(s->moveVector, d, v);
    s->m_rotSpeed[0] = (rnd >> 4) & 0xF000;
    s->m_rotSpeed[2] = (rnd >> 8) & 0xF000;
}

ccBoss08_c* ccBoss08_c::cmn_thisPtr;

static char* boss08cAnmTbl[23] = { "ANM_ex8lnut1", 0, 0, 0, 0, 0, "ANM_ex8tea1", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static char* boss08KillerEyeAnmTbl[20] = { "ANM_ex8nut7", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static int boss08CNormalActTbl[44] = {
    2, 90, 17, 7, 18, 45, 2, 150, 1, 2, 300, 18, 47, 7, 2, 150, 2, -3, 14, 2, 150, 1, 2, 150, 18, 45, 2, 150, 18, 46, 7, 2, 150, 2, -3, 16, 2, 150, 17, 7, 2, -3, 15, -1,
};

static void ccThBoss08cDelete(void* bs)
{

    delete (ccBoss08_c*)bs;
}

// Runs the third form; freed by the delete callback
void ccThBoss08c_Main(ccTscb* tscb)
{
    ccBoss08_c* bs_c = new ccBoss08_c;
    SetDeleteFunc(tscb, ccThBoss08cDelete, bs_c);

    tscb->param[1] = (spointer)bs_c;
    do {


        tscb->Breath(1);

        font->SetType(0);


        bs_c->Main();


    } while (!bs_c->CheckExit());
}

// Rings the hit eye with summoning circles and flashes it
void _RefrectLaserCB(ccChar* ch)
{
    sceVu0FVECTOR pos, d, param;
    int i, type;
    ccBoss08Eye* eye;
    sceVu0CopyVector(pos, ch->pos);







    for (i = 0; i < 3; i++) {
        ZERO_VECTOR(param);
        ZERO_VECTOR(d);
        d[0] = ccRandF(3.1415927f);
        d[2] = ccRandF(3.1415927f);


        type = abs(ccRand()) & 7;
        param[0] = 0.5f;
        param[1] = 1.0f;
        param[3] = 40.0f;
        ccBossEffAutoSamonRingCreate(pos, d, param, type + 190);
    }


    eye = (ccBoss08Eye*)ch;
    eye->Order(23);
}

inline ccBoss08Eye* ccBoss08_c::GetEyeTbl()
{
    return (ccBoss08Eye*)slaveCtrl[0];
}

inline ccBoss08KillerEye* ccBoss08_c::GetKillerEyeTbl()
{
    return m_killerEyeTbl;
}

ccBoss08_c::ccBoss08_c()
{
    ccBoss08KillerEye* eye;
    SetBaseParam(ccGetBossParam(9), &param);


    actAnmTbl = boss08cAnmTbl;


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


    ccsc = ccStream::GetCCSAdrs("x81");


    anm = new ccAnm;

    anm->SetAnm(ccsc, actAnmTbl[0], 0);
    dmyEye = (ccDummyPosChunk*)ccsc->GetChunkAdrsF("DMY_dummy1", 0);


    anmw = new ccAnm;
    anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);


    ccEntryCmnd(this);


    SetupSlave();

    InitCenterPos();
    InitStageEffect();


    ChangeAction(0, 0, 1);



    cheatHP = 0;


    SetPatternMode(0);


    m_bossEff = 0;
    ZERO_VECTOR(m_camSpeed);
    ZERO_VECTOR(m_eyeCenterOffset);
    OffPauseSlave();
    m_slvAtkMode = 1;
    m_attackIndex = 0;

    cmn_thisPtr = this;






    InitBossCamera(450.0f, 1000.0f);
    bossCam->Xrot = atan2f(350.0f, 1000.0f);


    bossBlur->Enable();
    bossBlur->SetAbgr(0x48808080);
    bossBlur->SetScale(1.01f);


    eye = GetKillerEyeTbl();
    for (int i = 0; i < 3; i++) {
        eye->SetMaster(this, i);
        eye++;
    }
}

ccBoss08_c::~ccBoss08_c()
{
    ccBoss08Eye* eyeTbl = GetEyeTbl();

    delete anm;
    delete[] eyeTbl;
    delete anmw;
}

int ccBoss08_c::TeraLaserDamageCB(float* p)
{
    ccBossSkillDamage(cmn_thisPtr, p, 56);
    return 1;
}

void ccBoss08_c::Affect()
{
    ccBoss::Affect();

    switch (affectType) {
    case 1:
    case 3:
        if (!CheckExit() && HP <= 0) {

            ccMenu->RequestStreamMenu(0x56, 0);
            ccDeleteCmnd(this);
            OffDraw();
            OnExit();
        }
        break;
    }
}

inline void ccBoss08_c::OnExit()
{
    ccBoss08KillerEye* eye;
    int i;
    eye = m_killerEyeTbl;
    for (i = 0; i < 3; i++) {
        eye->OnExit();
        ccDeleteCmnd(eye);
        eye++;
    }

    exit = 1;
}

void ccBoss08_c::Main()
{











    ccBoss::Main();
}

void ccBoss08_c::PreDrawAnm()
{
    ccBoss::PreDrawAnm();
    sceVu0FVECTOR p;


    sceVu0ApplyMatrix(p, anm->lwMatrix, dmyEye->pos);
    ccTransPosW2P(p, p);
    sceVu0SubVector(m_eyeCenterOffset, p, posP);
}

void ccBoss08_c::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;

    case 1:
    case 2:
        OnThinkDmg();
        break;
    case 14:
        break;


    case 3:
        OnThinkLaser();
        break;

    case 4:
        OnThinkDataDrain();
        break;

    case 5:
        OnThinkTeraLaser();
        break;

    case 6:
        OnThinkWave();
        break;

    case 20:
        OnThinkEntryEye();
        break;

    case 21:
        OnThinkSlaveAttack();
        break;

    case 8:
        OnThinkWander();
        break;
    }
}

void ccBoss08_c::SetPatternMode(int m)
{
    int* tbl;

    switch (m) {
    case 0:
        tbl = boss08CNormalActTbl;
        break;
    }







    SetPatternTbl(tbl);
    m_patMode = m;
    patIndex = ExecPatternIndex(tbl, 0);
}

int ccBoss08_c::ExecPatternIndex(int* _patTbl, int _index)
{
    int index;
    int pattern;
    int af;
    short an;
    int slave;
    ccBoss08KillerEye* eye;
    int i;
    an = 0; // UNUSED: for DWARF
    index = _index;
retry:




    pattern = _patTbl[index++];

    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);


    if (pattern == -1) {
        pattern = _patTbl[0];
        index = 1;
    }


    patNum = pattern;


    OffPauseSlave();
    // Otherwise unused
    af = 1;
    switch (pattern) {
    case 18:

        slave = _patTbl[index++];
        m_attackSlave = slave;
        ChangeAction(21, 3, 1);

        break;
    case 16:

        OnPauseSlave();
        ChangeAction(5, 3, 1);
        break;
    case 14:

        OnPauseSlave();
        ChangeAction(3, 3, 1);
        break;
    case 15:

        OnPauseSlave();
        ChangeAction(4, 3, 1);
        break;
    case 17:
        // No summon while a killer eye is alive



        eye = GetKillerEyeTbl();
        for (i = 0; i < 3; i++) {
            if (!eye[i].CheckExit()) {
                goto retry;
            }
        }



        ChangeAction(20, 3, 1);
        break;
    case 1:

        ChangeAction(6, 3, 1);
        break;
    default:

        index = ccBoss::ExecPatternIndex(_patTbl, _index);
        break;
    }

    return index;
}

void ccBoss08_c::OnMagicCamera(float* vp, float* d, float* offset, int id)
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

void ccBoss08_c::OnPauseSlave()
{
    m_pauseSlaveFlag = 1;
}

void ccBoss08_c::OffPauseSlave()
{
    m_pauseSlaveFlag = 0;
}

int ccBoss08_c::IsValidArea(float* p)
{
    sceVu0FVECTOR pp;
    sceVu0FVECTOR cp;

    ZERO_VECTOR(cp);
    ccTransPosW2P(pp, p);
    ccTransPosW2P(cp, cp);

    if (ccGetDist(cp, pp) >= 1000.0f) {
        return 0;
    }
    return 1;
}

void ccBoss08_c::OnThinkNeutral()
{
    ccBoss08KillerEye* eye;
    int i;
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
    else if (m_stopTime == -3) { // Wait while a living killer eye is acting
        eye = GetKillerEyeTbl();
        for (i = 0; i < 3; i++) {
            if (!eye->CheckExit() && eye->CheckActNum()) {
                return;
            }
            eye++;
        }
    }


    targetChar = SelectTarget(0, 999999.0f);
    if (!ccCheckTarget(targetChar)) {
        return;
    }


    CalcTargetInfo();




    ChangeNextPattern();








































    ccSetDirc(&dirc[2], targetDirc, 0x100);
}

void ccBoss08_c::OnThinkDmg()
{
    ChangeAction(0, 1, 0);
}

inline void EraseEyeTargets(ccBoss08_c* b)
{
    ccBoss08KillerEye* eye;
    int i;

    eye = b->m_killerEyeTbl;
    for (i = 0; i < 3; i++) {
        if (!eye->CheckExit()) {
            eye->EraseCmndTarget();
        }

        eye++;
    }
}

inline void EntryEyeTargets(ccBoss08_c* b)
{
    ccBoss08KillerEye* eye;
    int i;

    eye = b->m_killerEyeTbl;
    for (i = 0; i < 3; i++) {
        if (!eye->CheckExit()) {
            eye->EntryCmndTarget();
        }

        eye++;
    }
}

// Data drain via the menu; eyes untargetable meanwhile
void ccBoss08_c::OnThinkDataDrain()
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
        EraseEyeTargets(this);
        EraseCmndTarget();


        OnPauseSlave();

        pn = ccPartyManager.CheckMemberID(targetChar->base->id);
        ccMenu->RequestStreamMenu(0x65, 1 << pn);

        actProccess++;

        break;
    case 1:

        if (ccMenu->CheckMenuType() == -1) {

            OffPauseSlave();

            if (ccCheckTarget(targetChar) && !targetChar->condition.dead) {
                targetChar->EntryAffect(this, 13, 0, 0, 0);
            }
            UnlockPlayer();
            EntryEyeTargets(this);
            EntryCmndTarget();

            ChangeNextPattern();
        }
        break;
    }
}

// Summons the killer eyes while the camera circles
void ccBoss08_c::OnThinkEntryEye()
{
    int count;
    count = actCount++;

    switch (actProccess) {
    case 0: {
        sceVu0FVECTOR cp;
        sceVu0FVECTOR vp;
        float d;
        sceVu0FVECTOR ep;




        LockPlayer(1);
        EraseEyeTargets(this);
        EraseCmndTarget();

        dirc[2] = centerDirc;





        d = dirc[2] - 0.7853982f;
        if (d < -3.1415927f) {
            d += 6.2831855f;
        }
        else if (d > 3.1415927f) {
            d -= 6.2831855f;
        }

        sceVu0ApplyMatrix(vp, anm->lwMatrix, dmyEye->pos);
        GetOffsetPos(cp, vp, d, 1500.0f, -100.0f);

        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cp, vp);



        sceVu0ApplyMatrix(ep, anm->lwMatrix, dmyEye->pos);
        ccBossEffGenerateEyeCreate(ep);
        EntryKiller(3);

        actCount = 0;
        actProccess++;

        break;
    }
    case 1: {
        sceVu0FVECTOR cp;
        sceVu0FVECTOR vp;
        float d;
        sceVu0FVECTOR v;
        if (count >= 90) {

            if (count == 90) {




                d = dirc[2] - 0.5235988f;
                if (d < -3.1415927f) {
                    d += 6.2831855f;
                }


                sceVu0CopyVector(vp, pos);
                vp[2] = 200.0f;
                GetOffsetPos(cp, pos, d, 2000.0f, 50.0f);
                bossCam->SetFreeCamPosView(cp, vp);
            }
            else if (count == 220) {
                actProccess++;
                actCount = 0;
                break;
            }



            sceVu0CopyVector(cp, bossCam->CamPos);
            ZERO_VECTOR(v);
            GetOffsetPos(v, v, dirc[2], 6.6666665f, 0.0f);
            sceVu0AddVector(cp, cp, v);
            if (bossCam->ResetFlg == 5) {
                sceVu0CopyVector(bossCam->CamPos, cp);
            }
        }
        break;
    }
    case 2:
        UnlockPlayer();
        EntryEyeTargets(this);
        EntryCmndTarget();

        bossCam->SetMode(6, 0.0f, 0, 0);

        ChangeNextPattern();
        break;
    }
}

void ccBoss08_c::OnThinkWave()
{
    sceVu0FVECTOR v;
    int aws;
    switch (actProccess) {

    case 0:
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        anmw->SetAnm(anmw->anmChunk, 0);
        anmw->frameSpd = 0x200;
        actProccess++;

        break;

    case 1:
        if (anm->frameNow >= 70) {
            if (anm->frameNow == 70) {

                scFadeDef->EntryFlash(15, 0x80E0FFFF);
                ccBossEffWaveShockCreate(pos, dirc, 1.0f);
            }

            else if (anm->frameNow == 85) {
                ccBossSkillDamage(this, pos, 59);
            }


            v[0] = v[1] = v[2] = 50.0f;
            v[3] = 1.0f;
            bossCam->QuakeCam(v);

            aws = anmw->AnimateForward();
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            worldman->SetActiveLayer(3);
            anmw->Draw();
            worldman->SetActiveLayer(0);

            if (aws && anmStatus) {
                ChangeNextPattern();
            }
        }
    }
}

// Fades out, then sweeps the laser while the eyes rain fire
static inline void SetKillerTransparency(ccBoss08_c* b, float t)
{
    ccBoss08KillerEye* killer;
    int i;

    killer = b->GetKillerEyeTbl();
    for (i = 0; i < 3; i++) {
        SetTransparencyOf(&killer[i], t);
    }
}

void ccBoss08_c::OnThinkTeraLaser()
{















    switch (actProccess) {
    case 0: {
        sceVu0FVECTOR p;
        sceVu0FVECTOR d;
        sceVu0FVECTOR offset;

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            return;
        }
        CalcTargetInfo();



        sceVu0CopyVector(p, pos);
        sceVu0CopyVector(d, dirc);
        ZERO_VECTOR(offset);
        offset[0] = 3000.0f;
        offset[2] = 200.0f;


        OnMagicCamera(p, d, offset, 2);
        p[2] += 200.0f;

        LockPlayer(1);
        EraseEyeTargets(this);
        EraseCmndTarget();
        OffBodyHit();


        OnPauseSlave();


        sceVu0CopyVector(m_oldPos, pos);




        actProccess++;


        break;
    }
    case 1: {
        float t;
        ccBoss08Eye* eye;
        int i;


        t = GetTransparency();
        t -= 0.033333335f;
        if (t <= 0.0f) {
            t = 0.0f;
            eye = GetEyeTbl();
            for (i = 0; i < 16; i++) {
                SetTransparencyOf(eye, t);
                eye++;
            }
            {
                ccBoss08KillerEye* killer;
                int i;
                killer = GetKillerEyeTbl();
                for (i = 0; i < 3; i++) {
                    ccDeleteCmnd(&killer[i]);
                    killer[i].OnExit();
                }
            }
            SetKillerTransparency(this, t);
            transparency = t;
            setTransparency = t;
            actProccess++;
            break;
        }

        SetKillerTransparency(this, t);
        transparency = t;
        setTransparency = t;
        {
            int i;
            eye = GetEyeTbl();
            for (i = 0; i < 16; i++) {
                t = eye->transparency;
                t -= 0.033333335f;
                if (t <= 0.0f) {
                    t = 0.0f;
                }
                SetTransparencyOf(eye, t);
                eye++;
            }
        }
        break;
    }
    case 2: {
        sceVu0FVECTOR p;
        sceVu0FVECTOR d;
        sceVu0FVECTOR offset;





        CalcTeraLaserPos();



        sceVu0CopyVector(p, targetPos);
        sceVu0CopyVector(d, dirc);
        ZERO_VECTOR(offset);
        offset[0] = 1500.0f;
        offset[2] = 200.0f;
        p[2] += 100.0f;
        OnMagicCamera(p, d, offset, 2);

        actProccess++;

        break;
    }
    case 3: {
        float t;
        ccBoss08Eye* eye;
        int i;
        eye = GetEyeTbl();

        for (i = 0; i < 16; i++) {
            t = eye->GetSetTransparency();
            t += 0.033333335f;
            if (!(t < 1.0f)) {
                t = 1.0f;
            }
            SetTransparencyOf(eye, t);

            eye++;
        }

        if (actCount++ == 30) {
            ZERO_VECTOR(actDirc);
            actCount = 0;
            actProccess++;
        }

        break;
    }
    case 4: {
        sceVu0FVECTOR cp;
        sceVu0FVECTOR cpP;
        sceVu0FVECTOR vp;
        sceVu0FVECTOR offset;
        sceVu0FMATRIX m;
        sceVu0FVECTOR targetPosP;

        actDirc[2] += 0.044879895f;
        if (actDirc[2] > 3.1415927f) {
            actDirc[2] -= 6.2831855f;
        }





        ccTransPosW2P(targetPosP, targetPos);


        ZERO_VECTOR(offset);
        offset[0] = 1000.0f;
        offset[2] = 100.0f;
        sceVu0UnitMatrix(m);
        sceVu0RotMatrixZ(m, m, actDirc[2]);
        sceVu0ApplyMatrix(offset, m, offset);
        sceVu0AddVector(cpP, targetPosP, offset);
        ccTransPosP2W(cp, cpP);
        if (bossCam->ResetFlg == 5) {
            sceVu0CopyVector(bossCam->CamPos, cp);
        }



        sceVu0CopyVector(vp, targetPos);
        vp[2] += 100.0f;










        if (bossCam->ResetFlg == 5) {
            sceVu0CopyVector(bossCam->CamView, vp);
        }



        if (actCount++ == 90) {
            sceVu0FVECTOR cp;
            sceVu0FVECTOR vp;
            sceVu0FVECTOR rot;
            sceVu0CopyVector(cp, targetPos);
            cp[2] += 3000.0f;


            sceVu0CopyVector(vp, targetPos);



            bossCam->SetFreeCamPosView(cp, vp);


            cameraGetRot(rot, camID);
            rot[2] = 0.0f;
            cameraSetRot(rot, camID);

            actCount = 0;
            actProccess++;
        }

        break;
    }
    case 5: {
        sceVu0FVECTOR posTbl[16];
        ccBoss08Eye* eye;
        int i;
        int count;
        count = actCount++;
        if (count == 30) {

            eye = GetEyeTbl();

            for (i = 0; i < 16; i++) {
                sceVu0CopyVector(posTbl[i], eye[i].pos);
            }

            m_bossEff = ccBossEffLaserRainCreate2(targetPos, 500.0f, posTbl, 16);


            bossBlur->Enable();
            bossBlur->SetScale(1.05f);


            ZERO_VECTOR(m_camSpeed);
            m_camSpeed[2] = 500.0f;

            actCount = 0;
            actProccess++;
        }
        break;
    }
    case 6: {
        sceVu0FVECTOR cp;
        sceVu0FVECTOR cpP;
        sceVu0FVECTOR vpP;
        sceVu0FVECTOR offset;
        sceVu0FMATRIX mat;

        if (actCount++ >= 15) {


            sceVu0CopyVector(cp, bossCam->CamPos);
            sceVu0AddVector(cp, cp, m_camSpeed);
            if (bossCam->ResetFlg == 5) {
                sceVu0CopyVector(bossCam->CamPos, cp);
            }

            m_camSpeed[2] -= 10.0f;
            if (m_camSpeed[2] < 50.0f) {
                m_camSpeed[2] = 0.0f;

                bossBlur->Disable();



                sceVu0CopyVector(cpP, bossCam->CamPos);
                sceVu0CopyVector(vpP, bossCam->CamView);
                ccTransPosW2P(cpP, cpP);
                ccTransPosW2P(vpP, vpP);

                ZERO_VECTOR(dirc);
                dirc[1] = atan2f(cpP[2] - vpP[2], ccGetDist(cpP, vpP));
                dirc[2] = ccGetDirc(cpP, vpP);



























                cameraGetPos(pos, camID);
                ccTransPosW2P(posP, pos);
                posP[2] -= 2000.0f;

                sceVu0UnitMatrix(mat);
                sceVu0RotMatrixZ(mat, mat, dirc[2]);
                sceVu0RotMatrixY(mat, mat, dirc[1]);
                sceVu0RotMatrixX(mat, mat, dirc[0]);
                sceVu0ApplyMatrix(offset, mat, m_eyeCenterOffset);
                sceVu0SubVector(posP, posP, offset);
                ccTransPosP2W(pos, posP);


                sceVu0CopyVector(actPos, m_eyeCenterOffset);



                actCount = 0;
                actProccess++;
            }
        }

        break;
    }
    case 7: {
        float t;

        t = GetTransparency();

        t += 0.033333335f;
        if (!(t < 1.0f)) {
            sceVu0FVECTOR cp;
            sceVu0FVECTOR cpP;
            sceVu0FVECTOR ep;
            sceVu0FVECTOR epP;
            sceVu0FVECTOR vp;
            sceVu0FVECTOR vpP;
            t = 1.0f;
            actCount = 0;
            actProccess++;






            cameraGetPos(pos, camID);
            ccTransPosW2P(posP, pos);
            posP[2] -= 2000.0f;
            ccTransPosP2W(pos, posP);

            ZERO_VECTOR(dirc);


            sceVu0AddVector(epP, posP, actPos);
            ccTransPosP2W(ep, epP);


            sceVu0CopyVector(vpP, epP);
            vpP[1] += -1097.0f;
            vpP[2] += 313.0f;
            ccTransPosP2W(vp, vpP);


            sceVu0CopyVector(cpP, epP);
            cpP[1] += -1707.0f;
            cpP[2] += 600.0f;
            ccTransPosP2W(cp, cpP);

            bossCam->SetFreeCamPosView(cp, vp);
        }


        SetKillerTransparency(this, t);
        transparency = t;
        setTransparency = t;

        break;
    }
    case 8: {
        int count;
        sceVu0FVECTOR p;
        sceVu0FVECTOR s;
        ccBoss08Eye* eye;
        int i;
        count = actCount++;


        ZERO_VECTOR(dirc);

        if (count == 0) {

            m_stageEff = BeginStageEffect(0x64000000, 15, 15, 30000);
        }
        else if (count == 15) {


            m_bossEff->m_bEnabled = 0;





            sceVu0ApplyMatrix(p, anm->lwMatrix, dmyEye->pos);
            ccTransPosW2P(p, p);
            p[1] -= 200.0f;
            ccTransPosP2W(p, p);

            ZERO_VECTOR(s);
            s[1] = 5.0f;
            s[0] = 5.0f;
            s[2] = 1.5f;

            m_bossEff = ccBossEffTeraLaserCreate(p, dirc, s, targetPos, TeraLaserDamageCB);


            eye = GetEyeTbl();
            for (i = 0; i < 16; i++) {
                eye[i].OffDraw();
            }

            actCount = 0;
            actProccess++;
        }

        break;
    }
    case 9:


        if (m_bossEff && !m_bossEff->m_bEnabled) {
            ccBoss08Eye* eye;
            int i;
            eye = GetEyeTbl();
            for (i = 0; i < 16; i++) {
                eye[i].OnDraw();
            }

            pos[2] = 0.0f;
            sceVu0CopyVector(pos, m_oldPos);
            OnBodyHit();
            ZERO_VECTOR(dirc);
            if (bossCam) {
                bossCam->SetMode(6, 0.0f, 0, 0);
            }
            m_bossEff = 0;
            EndStageEffect(m_stageEff, 0x64000000, 15);

            UnlockPlayer();
            EntryEyeTargets(this);
            EntryCmndTarget();


            OffPauseSlave();

            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss08_c::OnThinkSlaveAttack()
{
    ccBoss08KillerEye* eye;
    int bFind;
    int slaveType;
    bFind = 0;
    slaveType = GetAttackSlave();

    switch (actProccess) {
    case 0:

        OnPauseSlave();

        if (GetSlaveAttackMode() == 1) {


            if (checkPartyAnnihilation() || compulsionGameOver) {
                ExecPattern(2, -1, 0, 0);
            }
            else {

                actProccess++;
            }
        }
        break;
    case 1:

        eye = m_killerEyeTbl;

        if (slaveType == -1) {
            int types[3] = { 45, 47, 46 };
            slaveType = types[abs(ccRand() % 3)];
        }

        for (int i = 0; i < 3; i++) {
            if (!eye->CheckExit()) {
                int id = eye->base->id;
                if (id == slaveType) {
                    eye->Attack();
                    bFind = 1;
                    break;
                }
            }
            eye++;
        }

        if (bFind) {
            actProccess++;
        }
        else {
            OffPauseSlave();
            ChangeNextPattern();
        }
        break;
    case 2:




        if (GetSlaveAttackMode() == 1) {
            OffPauseSlave();
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss08_c::OnThinkWander()
{
    int count = actCount++;

    if (count >= 150) {
        moveSpd = 0.0f;
        ChangeNextPattern();
    }
    else {
        if (!IsValidArea(pos)) {
            moveDirc = centerDirc;
        }
        else if (count % 80 == 0) {
            moveDirc = ccRandF(3.1415927f);
        }
        moveSpd = 30.0f;
    }

    dirc[2] = moveDirc;
}

// Fades the eyes out, charges, fires reflecting lasers
void ccBoss08_c::OnThinkLaser()
{
    int count;
    count = actCount++;

    switch (actProccess) {
    case 0:
        if (checkPartyAnnihilation() || compulsionGameOver) {
            ExecPattern(2, -1, 0, 0);
            return;
        }


        targetChar = SelectTarget(0, 999999.0f);
        CalcTargetInfo();

        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 3000);
        LockPlayer(0);

        EraseEyeTargets(this);
        EraseCmndTarget();


        OnPauseSlave();

        actCount = 0;
        actProccess++;

        break;
    case 1:


        if (count <= 60) {
            float t;
            ccBoss08Eye* eye;
            int i;
            eye = GetEyeTbl();
            for (i = 0; i < 16; i++) {
                t = eye[i].GetTransparency();
                t -= 0.016666668f;
                if (t < 0.0f) {
                    t = 0.0f;
                }
                eye[i].transparency = t;
                eye[i].setTransparency = t;
            }

            if (count == 60) {
                sceVu0FVECTOR cp;
                sceVu0FVECTOR vp;
                SetupRefrectLaserPos();




                sceVu0ApplyMatrix(vp, anm->lwMatrix, dmyEye->pos);
                GetOffsetPos(cp, targetPos, targetDirc, 3000.0f, 1500.0f);
                bossCam->SetMode(5, 0.0f, 0, 0);
                bossCam->SetFreeCamPosView(cp, vp);

                dirc[2] = targetDirc;


                actProccess++;
                actCount = 0;
            }
        }

        break;
    case 2:


        if (count <= 60) {
            float t;
            ccBoss08Eye* eye;
            int i;
            eye = GetEyeTbl();
            for (i = 0; i < 16; i++) {
                t = eye[i].GetTransparency();
                t += 0.016666668f;
                if (t > 1.0f) {
                    t = 1.0f;
                }
                eye[i].transparency = t;
                eye[i].setTransparency = t;
            }

            if (count == 60) {
                actProccess++;
                actCount = 0;
            }
        }

        break;
    case 3: {
        sceVu0FVECTOR genPos;
        ccParticleForceFieldParam* ff;


        sceVu0ApplyMatrix(genPos, anm->lwMatrix, dmyEye->pos);


        ff = g_energyChargeForceField;
        m_genEnergy = new ccParticleGenerator(&g_energyChargeGenerator[2], &ff[2], &ff[5], 0, 0);
        sceVu0CopyVector(m_genEnergy->pos, genPos);
        m_genEnergy->distSW = 0;
        startParticleGenerator(m_genEnergy);

        actCount = 0;
        actProccess++;

        break;
    }
#pragma stale_hascall(0, 0, 0, 0, 1, 0, 1)
    case 4:
        if (count == 60) {
            m_genEnergy->ParticleKill();
            scFadeDef->EntryFlash(10, 0x80E0FFFF, 0.0f, 0.0f, 512.0f, 384.0f);
            OffDraw();






            actProccess++;
        }
        break;
    case 5: {
        ccBossBlur* blur;
        int tpNum;
        ccChar* tpCharTbl[16];
        sceVu0FVECTOR sp;
        sceVu0FVECTOR ep;
        sceVu0FVECTOR eyeCenter;
        int id;
        ccChar* ch;
        ccIBossEff** effTbl;
        int aliveNum;
        int laserNum;
        blur = &_g_bossEffManager->m_blur; // UNUSED: for DWARF

        tpNum = 0;





        sceVu0ApplyMatrix(eyeCenter, anm->lwMatrix, dmyEye->pos);



        effTbl = m_effLaser;
        aliveNum = 0;
        {
            int i;
            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ch && !ch->condition.dead) {
                    aliveNum++;
                }
            }
        }




        laserNum = 16 / aliveNum;

        memset(effTbl, 0, sizeof(m_effLaser));

        sceVu0CopyVector(sp, eyeCenter);
        int i;
        int k;
        for (i = 0; i < 3; i++) {
            ch = ccPartyManager.GetMemberChar(i);
            if (ch && !ch->condition.dead) {
                for (k = 0; k < laserNum; k++) {

                    CalcLaserTurningPoints(tpCharTbl, &tpNum);

                    sceVu0CopyVector(ep, ch->pos);


                    id = ccBossEffRefrectionLaserCreate(sp, ep, tpCharTbl, tpNum, _RefrectLaserCB);
                    *effTbl = ccGetBossEffAdrs(id);
                    effTbl++;
                }
            }
        }















        actProccess++;










        break;
    }
    case 6: {
        int allEnd;
        ccIBossEff** tbl;
        int i;
        allEnd = 1;
        tbl = m_effLaser;
        for (i = 0; i < 16; i++) {
            if (*tbl && (*tbl)->m_bEnabled) {
                allEnd = 0;
            }
            else {
                *tbl = 0;
            }
            tbl++;
        }

        if (allEnd) {


            ccBossSkillDamage(this, targetPos, 58);


            ResetRefrectLaserPos();

            OnDraw();
            EndStageEffect(m_stageEff, 0x64000000, 15);
            UnlockPlayer();
            bossCam->SetMode(6, 0.0f, 0, 0);

            EntryEyeTargets(this);
            EntryCmndTarget();





            OffPauseSlave();

            ChangeAction(0, 1, 0);
        }
        break;
    }
    }
}

void ccBoss08_c::ChangeAction(short n, short forbid, int af)
{
    int chg;
    ccBoss08Eye* eye;
    int i;
    chg = 0;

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
        actNum = n;
        actProccess = 0;
        actCount = 0;

        eye = GetEyeTbl();
        for (i = 0; i < 16; i++) {
            eye->Order(n);
            eye++;
        }
        if (af && actAnmTbl[actNum]) {
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(actAnmTbl[actNum], 0), 0);
            if (!epitaph && actNum == 12) {
                epitaph = 1;
            }
        }
    }
}

void ccBoss08_c::Slave()
{
    ccBoss08Eye* tbl = GetEyeTbl();
    int m = 16;








    while (m--) {
        tbl->targetDirc = targetDirc;
        tbl->targetDist = targetDist;
        tbl->targetChar = targetChar;
        tbl->Main();
        tbl++;
    }

    m = 3;
    ccBoss08KillerEye* eye = m_killerEyeTbl;
    while (m--) {
        eye->Main();
        eye++;
    }
}

// Sixteen eyes at random points on a shell around the boss
void ccBoss08_c::SetupSlave()
{
    ccBoss08Eye* eye;
    int i;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR offset;
    float dircY;
    float len;

    ccTransPosW2P(posP, pos);


    eye = new ccBoss08Eye[16];
    slaveCtrl[0] = eye;
    slaveNum[0] = 16;


    for (i = 0; i < 16; i++) {
        eye->SetMaster(this, i);
        eye->OffExit();
        eye->Order(0);


        sceVu0UnitMatrix(mat);
        ZERO_VECTOR(offset);
        len = ccRandF(1000.0f);
        offset[0] = fabs(len) + 2000.0;

        dircY = ccRandF(3.1415927f);
        if (dircY < 0.5235988f) {
            dircY = 0.5235988f;
        }
        else if (dircY > 2.617994f) {
            dircY = 2.617994f;
        }

        sceVu0RotMatrixY(mat, mat, -dircY);
        sceVu0RotMatrixZ(mat, mat, ccRandF(3.1415927f));
        sceVu0ApplyMatrix(offset, mat, offset);

        sceVu0CopyVector(eye->m_posB, offset);
        ccTransPosW2P(eye->m_posBP, eye->m_posB);

        eye++;
    }
}

void ccBoss08_c::EntryKiller(int n)
{
    ccBoss08KillerEye* eye;
    int alivedNum;
    int i;
    alivedNum = 0; // UNUSED: for DWARF
    eye = m_killerEyeTbl;














    for (i = 0; i < 3; i++) {
        if (eye->CheckExit()) {
            eye->Generate();
        }
        eye++;
    }
}

static char* boss08EyeAnmTbl[15] = { "ANM_ex8nut6", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

// Rings of 3, 5 and 8 eyes around the target
void ccBoss08_c::CalcTeraLaserPos()
{
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR p;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;







    ccBoss08Eye* eye = GetEyeTbl();
    float RT[3] = { 1000.0f, 1500.0f, 2000.0f };
    float HD[4] = { 1000.0f, 750.0f, 500.0f, 250.0f };
    float rot;
    int i;
    sceVu0CopyVector(tpos, targetPos);
    ccTransPosW2P(tposP, tpos);


    rot = 0.0f;
    for (int i = 0; i < 3; i++) {
        ZERO_VECTOR(offset);
        sceVu0UnitMatrix(mat);
        offset[0] = RT[0];
        offset[2] = HD[1];
        sceVu0RotMatrixZ(mat, mat, rot);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(p, tposP, offset);

        ccTransPosP2W(p, p);
        sceVu0CopyVector(eye[i].pos, p);

        rot += 2.0943952f;
        if (rot > 3.1415927f) {
            rot -= 6.2831855f;
        }
    }


    rot = 0.0f;
    for (int i = 3; i < 8; i++) {
        ZERO_VECTOR(offset);
        sceVu0UnitMatrix(mat);
        offset[0] = RT[1];
        offset[2] = HD[2];
        sceVu0RotMatrixZ(mat, mat, rot);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(p, tposP, offset);

        ccTransPosP2W(p, p);
        sceVu0CopyVector(eye[i].pos, p);

        rot += 1.2566371f;
        if (rot > 3.1415927f) {
            rot -= 6.2831855f;
        }
    }


    sceVu0CopyVector(p, tpos);
    rot = 0.0f;
    for (i = 8; i < 16; i++) {
        ZERO_VECTOR(offset);
        sceVu0UnitMatrix(mat);
        offset[0] = RT[2];
        offset[2] = HD[3];
        sceVu0RotMatrixZ(mat, mat, rot);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(p, tposP, offset);

        ccTransPosP2W(p, p);
        sceVu0CopyVector(eye[i].pos, p);

        rot += 0.7853982f;
        if (rot > 3.1415927f) {
            rot -= 6.2831855f;
        }
    }
}

// Rings of 3, 5 and 8 facing away; actPos keeps old positions
void ccBoss08_c::SetupRefrectLaserPos()
{
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR p;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;







    ccBoss08Eye* eye = GetEyeTbl();
    float RT[3] = { 1000.0f, 1500.0f, 2000.0f };
    float HD[4] = { 1000.0f, 2000.0f, 1000.0f, 250.0f };
    float rot;
    float BR;
    int i;

    for (int i = 0; i < 16; i++) {
        sceVu0CopyVector(eye[i].actPos, eye[i].pos);
    }

    sceVu0CopyVector(tpos, targetPos);
    ccTransPosW2P(tposP, tpos);


    BR = targetDirc - 3.1415927f;
    if (BR < -3.1415927f) {
        BR += 6.2831855f;
    }


    rot = BR - 1.5707964f;
    if (rot < -3.1415927f) {
        rot += 6.2831855f;
    }
    for (int i = 0; i < 3; i++) {
        ZERO_VECTOR(offset);
        sceVu0UnitMatrix(mat);
        offset[0] = RT[0];
        offset[2] = HD[1];
        sceVu0RotMatrixZ(mat, mat, rot);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(p, tposP, offset);

        ccTransPosP2W(p, p);
        sceVu0CopyVector(eye[i].pos, p);

        rot += 1.5707964f;
        if (rot > 3.1415927f) {
            rot -= 6.2831855f;
        }
    }


    rot = BR - 1.5707964f;
    if (rot < -3.1415927f) {
        rot += 6.2831855f;
    }
    for (int i = 3; i < 8; i++) {
        ZERO_VECTOR(offset);
        sceVu0UnitMatrix(mat);
        offset[0] = RT[1];
        offset[2] = HD[2];
        sceVu0RotMatrixZ(mat, mat, rot);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(p, tposP, offset);

        ccTransPosP2W(p, p);
        sceVu0CopyVector(eye[i].pos, p);

        rot += 0.7853982f;
        if (rot > 3.1415927f) {
            rot -= 6.2831855f;
        }
    }


    sceVu0CopyVector(p, tpos);
    rot = BR - 1.5707964f;
    if (rot < -3.1415927f) {
        rot += 6.2831855f;
    }
    for (i = 8; i < 16; i++) {
        ZERO_VECTOR(offset);
        sceVu0UnitMatrix(mat);
        offset[0] = RT[2];
        offset[2] = HD[3];
        sceVu0RotMatrixZ(mat, mat, rot);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(p, tposP, offset);

        ccTransPosP2W(p, p);
        sceVu0CopyVector(eye[i].pos, p);

        rot += 0.44879895f;
        if (rot > 3.1415927f) {
            rot -= 6.2831855f;
        }
    }
}

// Retail bug: eye never advances, so only the first is reset
void ccBoss08_c::ResetRefrectLaserPos()
{
    ccBoss08Eye* eye = GetEyeTbl();
    int i;
    for (i = 0; i < 16; i++) {
        sceVu0CopyVector(eye->pos, eye->actPos);
    }
}

// Picks three to five distinct eyes as bounce points
void ccBoss08_c::CalcLaserTurningPoints(ccChar** chTbl, int* ptNum)
{
    int num;
    ccBoss08Eye* eye;
    int index;
    int indexTbl[16];
    eye = GetEyeTbl();





    num = abs(ccRand()) % 3 + 3;
    *ptNum = num;


    memset(indexTbl, 0, sizeof(indexTbl));

    while (num--) {
        index = abs(ccRand() % 16);
        if (indexTbl[index]) {
            for (index = 0; index < 16; index++) {
                if (!indexTbl[index]) {
                    break;
                }
            }
        }
        indexTbl[index] = 1;
        *chTbl = &eye[index];

        chTbl++;
    }
}

ccBoss08Eye::ccBoss08Eye()
{
    int i;
    SetBaseParam(ccGetBossParam(9), &param);


    actAnmTbl = boss08EyeAnmTbl;


    OffExit();

    OnDraw();






    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);


    ccsc = ccStream::GetCCSAdrs("x81");

    anm = new ccAnm;
    ChangeAction(0, 0, 4);


    ZERO_VECTOR(pos);
    ccTransPosW2P(posP, pos);
    ZERO_VECTOR(m_posB);
    ZERO_VECTOR(m_posBP);
    ZERO_VECTOR(m_moveVectorB);
    m_moveSpdB = 0.0f;
    m_moveDircB = 0.0f;


    ZERO_VECTOR(m_rotDirc);
    for (i = 0; i < 3; i++) {
        m_rotDirc[i] = ccRandF(0.017453292f);
    }
}

ccBoss08Eye::~ccBoss08Eye()
{
    delete anm;
}

void ccBoss08Eye::Main()
{
    targetChar = master->targetChar;

    ccBoss::Main();
}

void ccBoss08Eye::Move()
{
    float spd;
    float dt = PC_DtScale();
    sceVu0FVECTOR mv;

    if (!CheckActNum()) {
        CalcMasterCoord();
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
        }
    }
}

void ccBoss08Eye::PreDrawAnm()
{
    if (m_colorBlend) {
        ccDrawEnv::active->SetFogBlend(m_colorBlend, 0xFFFFFF);
        anmStatus = anm->AnimateForward();
        anm->SetMatrix_PosRotXYZ(pos, dirc);
        m_colorBlend -= 3.3333333f * PC_DtScale();
        if (m_colorBlend < 0.0f) {
            m_colorBlend = 0.0f;
        }
    }
    else {
        anmStatus = anm->AnimateForward();
        anm->SetMatrix_PosRotXYZ(pos, dirc);
    }
}

void ccBoss08Eye::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;
    case 3:

        OnThinkLaser();
        break;
    case 5:

        OnThinkTeraLaser();
        break;
    default:

        ChangeAction(0, 1, 4);
        break;
    }
}

void ccBoss08Eye::OnThinkNeutral()
{
    sceVu0FVECTOR tposP;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR offset;
    sceVu0CopyVector(tposP, master->posP);
    ZERO_VECTOR(dirc);
    dirc[0] = atan2f(posP[2] - tposP[2], ccGetDist(posP, tposP));
    dirc[2] = ccGetDirc(posP, tposP);





    sceVu0CopyVector(offset, m_posB);
    sceVu0UnitMatrix(mat);
    sceVu0TransMatrix(mat, mat, offset);
    sceVu0RotMatrixX(mat, mat, m_rotDirc[0]);
    sceVu0RotMatrixY(mat, mat, m_rotDirc[1]);
    sceVu0RotMatrixZ(mat, mat, m_rotDirc[2]);
    ZERO_VECTOR(offset);
    sceVu0ApplyMatrix(m_posB, mat, offset);
}

void ccBoss08Eye::OnThinkTeraLaser()
{
    sceVu0FVECTOR tposP;

    ccTransPosW2P(tposP, targetPos);
    ZERO_VECTOR(dirc);
    dirc[0] = atan2f(posP[2] - tposP[2], ccGetDist(posP, tposP));
    dirc[2] = ccGetDirc(posP, tposP);
}

void ccBoss08Eye::OnThinkLaser()
{
    sceVu0FVECTOR tposP;




    sceVu0CopyVector(tposP, master->posP);
    ZERO_VECTOR(dirc);
    dirc[0] = atan2f(posP[2] - tposP[2], ccGetDist(posP, tposP));
    dirc[2] = ccGetDirc(posP, tposP);


    ZERO_VECTOR(m_moveVectorB);
    m_moveSpdB = 0.0f;
}

void ccBoss08Eye::Order(int cmd)
{
    if (cmd != 23) {
        ChangeAction(cmd, 3, 0);
    }
    else {
        m_colorBlend = 100.0f;
    }
}

// Follows the boss's eye point plus this eye's drift
void ccBoss08Eye::CalcMasterCoord()
{
    sceVu0FVECTOR mposP;
    ccBoss08_c* parent = (ccBoss08_c*)master;
    float spd;

    if (m_moveSpdB != 0.0f) {
        spd = m_moveSpdB;
        m_posB[0] += spd * sinf(m_moveDircB);
        m_posB[1] -= spd * cosf(m_moveDircB);
    }

    sceVu0AddVector(m_posB, m_posB, m_moveVectorB);

    sceVu0ApplyMatrix(mposP, parent->anm->lwMatrix, parent->dmyEye->pos);
    ccTransPosW2P(mposP, mposP);
    sceVu0AddVector(posP, mposP, m_posB);
    ccTransPosP2W(pos, posP);
}

static int boss08KillerEyeActTbl[4] = { 2, 240, 17, -1 };
static int boss08DownnerEyeActTbl[4] = { 2, 480, 17, -1 };
static int boss08RipsEyeActTbl[4] = { 2, 960, 17, -1 };

ccBoss08KillerEye::ccBoss08KillerEye()
{

    SetBaseParam(ccGetBossParam(9), &param);


    actAnmTbl = boss08KillerEyeAnmTbl;


    OnExit();





    ((ccChar*)plw.pw)->GetPos(pos);
    ((ccChar*)plw.pw)->GetDirc(dirc);
    pos[1] -= 500.0f;


    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);


    ccsc = ccStream::GetCCSAdrs("x81");


    anm = new ccAnm;

    anm->SetAnm(ccsc, actAnmTbl[0], 0);

    InitAfterImage(anm, 64);
    SetBlendTypeAfterImage(1);
    {
        ENTRYAFTERIMAGE_T& t = m_eai;
        t.color = -1;
    }
    m_pauseFlag = 0;
}

ccBoss08KillerEye::~ccBoss08KillerEye()
{
    if (anm) {
        delete anm;
    }
    anm = 0;
}

void ccBoss08KillerEye::Main()
{
    ccBoss::Main();
}

void ccBoss08KillerEye::Affect()
{
    signed short hp;
    signed short mhp;
    signed short p0;
    ccBossParamData* p;
    hp = HP;
    mhp = GetMaxHP();
    p0 = GetAffectParam(0);

    if (affectType != 21) {

        if (actForbid == 2) {
            return;
        }
        if (lockPlayer) {
            return;
        }
    }
    p = ccGetBossParam(base->id);
    switch (affectType) {
    case 1:
    case 3:






        if (checkPartyAnnihilation() || compulsionGameOver) {
            break;
        }

        ccEntryFlyFontNew(2, p0, pos, this, 1.0f, 1.0f);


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


            ClearCondition();


            ChangeAction(14, 2, 4);
        }


        HP = hp;

        switch (p->Exdefense) {
        case 1:
            if (ccSkillCheckType(affectParam[1]) == 0) {

                effResistantShield(this, 0, -1);
            }
            break;
        case 2:

            if (ccSkillCheckType(affectParam[1]) == 1) {

                effResistantShield(this, 0, -1);
            }
            break;
        }



        break;
    default:

        ccBoss::Affect();
        break;
    }
}

// Spawns at the boss's eye, aimed at its party member
void ccBoss08KillerEye::Generate()
{
    ccBoss08_c* parent;
    targetChar = ccPartyManager.memberChar[slaveID % 3];
    if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
        targetChar = SelectTarget(0, 999999.0f);
    }




















    parent = (ccBoss08_c*)master;
    sceVu0ApplyMatrix(pos, parent->anm->lwMatrix, parent->dmyEye->pos);
    sceVu0CopyVector(dirc, parent->dirc);


    SetBaseParam(ccGetBossParam(slaveID % 3 + 45), &param);

    OnDraw();
    OffExit();
    OffBodyHit();
    setTransparency = transparency = 0.0f;

    ChangeAction(3, 3, 4);
}

void ccBoss08KillerEye::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;
    case 4:

        OnThinkBodyPress();
        break;
    case 3:

        OnThinkGenerate();
        break;
    case 14:

        OnThinkDead();
        break;
    default:

        OnThinkNeutral();
        break;
    }
}

void ccBoss08KillerEye::Attack()
{
    switch (base->id) {
    case 45:
        ExecPattern(14, 0, 0, 0);
        break;

    case 47:
        ExecPattern(16, 0, 0, 0);
        break;

    case 46:
        ExecPattern(15, 0, 0, 0);
        break;
    }
}

void ccBoss08KillerEye::ChangeNextPattern()
{



    if (((ccBoss08_c*)master)->m_pauseSlaveFlag) {
        m_pauseFlag = 1;
        ExecPattern(2, -1, 0, 0);
    }
    else {
        m_pauseFlag = 0;
        ccBoss::ChangeNextPattern();
    }
}

int ccBoss08KillerEye::ExecPatternIndex(int* _patTbl, int _index)
{
    int index;
    int pattern;
    int af;
    short an;
    an = 0; // UNUSED: for DWARF
    index = _index;
    pattern = _patTbl[index++];
    af = 1;



    moveSpd = 0.0f;
    ClearVector(moveVector);


    if (pattern == -1) {
        pattern = _patTbl[0];
        index = 1;
    }


    patNum = pattern;

    switch (pattern) {
    case 14: {

        int tbl[13] = { 196, 228, 260, 276, 200, 212, 232, 244, 264, 216, 236, 248, 268 };


        int num = 13;

        ccItemSkillRequest(this, targetChar, tbl[abs(ccRand() % num)], 0);

        break;
    }
    case 16:
        ccItemSkillRequest(this, master, 0x9A, 0);
        break;
    case 15: {


        int tbl[3] = { 157, 160, 161 };
        int num = 3;

        ccItemSkillCompel(this, targetChar, tbl[abs(ccRand() % num)], 0);

        break;
    }
    case 17:
        ChangeAction(4, 3, 4);
        break;
    default:

        index = ccBoss::ExecPatternIndex(_patTbl, _index);
        break;
    }

    return index;
}

// Keeps close eyes inside the camera's view
void ccBoss08KillerEye::OnThinkNeutral()
{
    sceVu0FVECTOR rot;
    float dmin;
    float dmax;
    ccBoss08_c* parent;
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

    ccSetDirc(&dirc[2], targetDirc, 0x100);






    if (!stop && !condition.hold) {
        if (targetDist >= 100.0f) {
            moveSpd = 15.0f;
            moveDirc = targetDirc;
        }
        else {
            cameraGetRot(rot, camID);
            moveSpd = 3.0f;



            dmin = rot[2] - 1.5707964f;
            dmax = 1.5707964f + rot[2];
            if (dmin < -3.1415927f) {
                dmin += 6.2831855f;
            }
            if (dmax > 3.1415927f) {
                dmax -= 6.2831855f;
            }

            if (moveDirc > dmax) {
                ccSetDirc(&moveDirc, dmax, 0x100);
            }
            else if (moveDirc < dmin) {
                ccSetDirc(&moveDirc, dmin, 0x100);
            }
        }
    }




    parent = (ccBoss08_c*)master;
    if (parent->m_pauseSlaveFlag) {
        return;
    }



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

static inline void BeginKillerEyePattern(ccBoss08KillerEye* eye)
{
    int* tbl;

    switch (eye->slaveID % 3) {
    case 0:
        tbl = boss08KillerEyeActTbl;
        break;
    case 1:
        tbl = boss08DownnerEyeActTbl;
        break;
    case 2:
        tbl = boss08RipsEyeActTbl;
        break;
    }

    eye->SetPatternTbl(tbl);
    eye->patIndex = eye->ExecPatternIndex(tbl, 0);
}

void ccBoss08KillerEye::OnThinkGenerate()
{
    int count;
    float t;
    count = actCount++;


    switch (actProccess) {
    case 0:
        ClearVector(moveVector);
        if (count < 91) {

            t = GetTransparency();
            t += 0.011111111f;
            if (t >= 1.0f) {
                t = 1.0f;
            }


            ClearVector(moveVector);
            DriftPos(moveVector, moveVector, dirc[2]);

            setTransparency = transparency = t;
        }
        else if (count == 120) {


            float oddsTbl[3] = { -1.0f, 0.0f, 1.0f };
            float d;
            float odds;
            sceVu0FVECTOR r;
            odds = oddsTbl[slaveID % 3];
            d = dirc[2] - 1.5707964f + 0.7853982f * odds;
            if (d > 3.1415927f) {
                d -= 6.2831855f;
            }
            else if (d < -3.1415927f) {
                d += 6.2831855f;
            }


            ZERO_VECTOR(r);
            r[2] = d;
            LaunchEye(this, r, 30.0f);

            actProccess++;
            actCount = 0;
        }

        break;
    case 1:


        if (moveVector[2] < -7.0f) {
            if (pos[2] <= 50.0f) {
                pos[2] = 50.0f;
                m_rotSpeed[0] = 0.8f * m_rotSpeed[0];
                m_rotSpeed[2] = 0.8f * m_rotSpeed[2];
                if (abs(m_rotSpeed[0]) < 16) {
                    m_rotSpeed[0] = 0;
                }
                if (abs(m_rotSpeed[2]) < 16) {
                    m_rotSpeed[2] = 0;
                }


                moveVector[0] *= 0.8f;
                moveVector[1] *= 0.8f;
                moveVector[2] *= -0.5f;

                if (fabs(moveVector[0]) < 4.0) {
                    moveVector[0] = 0.0f;
                }
                if (fabs(moveVector[1]) < 4.0) {
                    moveVector[1] = 0.0f;
                }
                if (fabs(moveVector[2]) < 16.0) {

                    ClearVector(moveVector);


                    actCount = 0;
                    actProccess++;

                    break;
                }
            }
        }
        moveVector[2] -= 4.0f;
        dirc[0] = DEG2RAD(RAD2DEG(dirc[0]) + m_rotSpeed[0]);
        dirc[2] = DEG2RAD(RAD2DEG(dirc[2]) + m_rotSpeed[2]);

        break;
    case 2:

        if (count >= 60) {
            ccSetDirc(&dirc[2], targetDirc, 256);
            ccSetDirc(&dirc[0], atan2f(posP[2] - targetPosP[2], ccGetDist(posP, targetPosP)), 256);
            ccSetDist(&pos[2], 200.0f, 0.05f);
            if (count >= 90) {
                BeginKillerEyePattern(this);
                OnDraw();
                OffExit();
                OnBodyHit();
                ccEntryCmnd(this);
                HP = maxHP;
            }
        }
        break;
    }
}

// Dives onto the target from above, then returns
void ccBoss08KillerEye::OnThinkBodyPress()
{
    switch (actProccess) {
    case 0:

        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            targetChar = SelectTarget(0, 999999.0f);
            if (!targetChar) {
                ChangeNextPattern();
                break;
            }
            CalcTargetInfo();
        }


        sceVu0CopyVector(actPos, pos);

        EraseCmndTarget();


        ccSeOn(0x40);

        actProccess++;

        break;
    case 1: {
        sceVu0FMATRIX mat;
        sceVu0FVECTOR tposP;
        int count;

        targetChar->EntryAffect(this, 5, 0, 0, 0);






        ccTransPosW2P(tposP, targetPos);
        ZERO_VECTOR(moveVector);
        moveVector[0] = 50.0f;

        dirc[1] = atan2f(posP[2] - tposP[2], ccGetDist(posP, tposP));
        dirc[2] = ccGetDirc(posP, tposP);

        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, dirc[1]);
        sceVu0RotMatrixZ(mat, mat, dirc[2]);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(moveVector, mat, moveVector);

        count = actCount++;
        if (count & 1) {
            EntryAfterImage(&m_eai);
        }

        if (pos[2] <= targetPos[2]) {

            sceVu0CopyVector(pos, targetPos);
            sceVu0CopyVector(posP, tposP);


            ccBossSkillDamage(this, targetChar, 60);


            ccSeOn(0x3F);

            actCount = 0;
            actProccess++;
        }

        break;
    }
    case 2: {
        sceVu0FMATRIX mat;
        sceVu0FVECTOR tposP;
        int count;
        targetChar->EntryAffect(this, 5, 0, 0, 0);





        ccTransPosW2P(tposP, actPos);

        dirc[1] = atan2f(posP[2] - tposP[2], ccGetDist(posP, tposP));
        dirc[2] = ccGetDirc(posP, tposP);

        ZERO_VECTOR(moveVector);
        moveVector[0] = 50.0f;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, dirc[1]);
        sceVu0RotMatrixZ(mat, mat, dirc[2]);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(moveVector, mat, moveVector);

        count = actCount++;
        ccTransPosW2P(tposP, actPos);

        if (count & 1) {
            EntryAfterImage(&m_eai);
        }
        if (ccGetDist3D(posP, tposP) <= 60.0f) {
            sceVu0CopyVector(pos, actPos);
            sceVu0CopyVector(posP, tposP);

            EntryCmndTarget();

            ChangeNextPattern();
        }
        break;
    }
    }
}

void ccBoss08KillerEye::OnThinkDead()
{
    float t;
    switch (actProccess) {
    case 0:
        ZERO_VECTOR(moveVector);
        moveSpd = 0.0f;
        m_bossEff = ccBossEffRootDrainCreate(pos);
        ccDeleteCmnd(this);
        actProccess++;
        break;
    case 1:

        t = GetTransparency();
        t -= 0.016666668f;
        if (t <= 0.0f) {
            t = 0.0f;
        }
        SetTransparencyOf(this, t);

        if (!IsBossEffEnabled(m_bossEff)) {
            OnExit();
        }
    }
}
