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
#include "source/areab0.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "system/font.h"
#include "system/syshelper.h"
#include "system/libcc3d.h"
#include "system/libccs2.h"
#include "source/common.h"
#include "source/bosseff.h"
#include "source/effect2.h"
#include <iterator>
#include <string.h>

// mmo-server (milestone 7f): a copy of Corbenik's last stage the server runs (boss.cpp
// PC_BossFollows) makes no decisions: the server's actions come through ChangeAction, its place
// through net_enemies.cpp, its target through kBossHint 1. Its Seekers (the killer eyes) follow
// too: the server says when each comes out and on whom, what it does (PC_Boss08CLeaf) and where
// it is (PC_Boss08CPart); their casts come as kBossSkill from them. Its Data Drain's scene and
// its half's (88) come from the server too; its and its Seekers' hits here don't land.
bool PC_BossFollows(ccBoss* b);
bool PC_BossNetChange();
static ccBoss* s_stageC; // (the last stage's boss while it lives)
static bool pc_follows_c()
{
    return s_stageC && PC_BossFollows(s_stageC);
}

class ccBoss08KillerEye : public ccBoss {
public:
    /* 0x29350 */ int m_pauseFlag;
    /* 0x29354 */ ccIBossEff* m_bossEff;
    /* 0x29360 */ ENTRYAFTERIMAGE_T m_eai;
    /* 0x293B0 */ sceVu0FVECTOR m_rotSpeed;
    // The body press's return flight
    /* 0x293C0 */ float m_pressSpd;
    /* 0x293C4 */ float m_pressAccel;
    /* 0x293D0 */ sceVu0FVECTOR m_homePos;

    ccBoss08KillerEye();
    void Affect();
    void PreDrawAnm();
    void Think();
    int ExecPatternIndex(int* _patTbl, int _index);
    void ChangeNextPattern();
    void Main();
    ~ccBoss08KillerEye();
    void Generate();
    void Attack();
    void OnThinkNeutral();
    void OnThinkWander();
    void OnThinkGenerate();

    float GetTransparency() const
    {
        return transparency;
    }

    void OnThinkBodyPress();
    void OnThinkDead();
}; /* size 0x293e0 */

class ccBoss08Eye : public ccBoss {
public:
    /* 0x29350 */ sceVu0FVECTOR m_posB;
    /* 0x29360 */ sceVu0FVECTOR m_posBP;
    /* 0x29370 */ sceVu0FVECTOR m_moveVectorB;
    /* 0x29380 */ sceVu0FVECTOR m_rotDirc;
    /* 0x29390 */ float m_moveDircB;
    /* 0x29394 */ float m_moveSpdB;
    /* 0x29398 */ float m_unk29398;
    /* 0x293A0 */ sceVu0FVECTOR m_flyFrom;
    /* 0x293B0 */ float m_colorBlend;
    /* 0x293B4 */ float m_flySpd;
    /* 0x293B8 */ float m_flyAccel;
    /* 0x293C0 */ sceVu0FVECTOR m_flyTo;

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
}; /* size 0x293d0 */

class ccBoss08_c : public ccBoss {
public:
    /* 0x29350 */ ccAnm* anmw;
    /* 0x29354 */ ccDummyPosChunk* dmyEye;
    /* 0x29358 */ ccIBossEff* m_effLaser[16];
    /* 0x29398 */ ccParticleGenerator* m_genEnergy;
    /* 0x293A0 */ ccBoss08KillerEye m_killerEyeTbl[3];
    /* 0xA4F40 */ int m_unkA4F40;
    /* 0xA4F44 */ int m_stageEff;
    /* 0xA4F48 */ int m_patMode;
    /* 0xA4F4C */ ccIBossEff* m_bossEff;
    /* 0xA4F50 */ sceVu0FVECTOR m_camSpeed;
    /* 0xA4F60 */ sceVu0FVECTOR m_eyeCenterOffset;
    /* 0xA4F70 */ sceVu0FVECTOR m_oldPos;
    /* 0xA4F80 */ int m_pauseSlaveFlag;
    /* 0xA4F84 */ int m_attackIndex;
    /* 0xA4F88 */ int m_attackSlave;
    /* 0xA4F8C */ int m_slvAtkMode;
    // Set once HP falls to half, switching to the second pattern table
    /* 0xA4F90 */ int m_superMode;
    /* 0xA4FA0 */ sceVu0FVECTOR m_deadEffPos;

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
    void OnThinkDie();
    void OnThinkDmg();
    void OnThinkDataDrain();
    void OnThinkEntryEye();
    void OnThinkWave();
    void RedrawThinkEff()
    {
        if (actNum == 6 && actProccess == 1 && anm->frameNow >= 70) {
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            worldman->SetActiveLayer(3);
            anmw->Draw();
            worldman->SetActiveLayer(0);
        }
    }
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
    void SetupRefrectLaserPos(float spd, int time);
    void ResetRefrectLaserPos();
    void CalcLaserTurningPoints(ccChar** chTbl, int* ptNum);
    ccBoss08KillerEye* GetKillerEyeTbl();
    ccBoss08Eye* GetEyeTbl();
}; /* size 0xa4fb0 */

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
// The velocity is actPos and the spin a backward pitch in radians; rnd went unused.
inline void LaunchEye(ccBoss08KillerEye* s, float* r, float v)
{
    rand();
    sceVu0FVECTOR d;
    sceVu0FMATRIX m;

    ZERO_VECTOR(d);
    d[0] = 1.0f;
    sceVu0UnitMatrix(m);
    sceVu0RotMatrixX(m, m, r[0]);
    sceVu0RotMatrixY(m, m, -r[1]);
    sceVu0RotMatrixZ(m, m, r[2]);
    sceVu0ApplyMatrix(d, m, d);
    sceVu0ScaleVector(s->actPos, d, v);
    ZERO_VECTOR(s->m_rotSpeed);
    s->m_rotSpeed[0] = (1.5707964f + fabs(ccRandF(1.5707964f))) / -10.0;
}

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

ccBoss08_c* ccBoss08_c::cmn_thisPtr;

static const char* boss08cAnmTbl[23] = { "ANM_ex8lnut1", 0, 0, 0, 0, 0, "ANM_ex8tea1", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static const char* boss08KillerEyeAnmTbl[20] = { "ANM_ex8nut7", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static int boss08CNormalActTbl[44] = {
    2, 90, 17, 7, 18, 45, 2, 150, 1, 2, 300, 18, 47, 7, 2, 150, 2, -3, 14, 2, 150, 1, 2, 150, 18, 45, 2, 150, 18, 46, 7, 2, 150, 2, -3, 16, 2, 150, 17, 7, 2, -3, 15, -1,
};

// The pattern table from half HP
static int boss08CSuperActTbl[41] = {
    2, 60, 17, 7, 18, 45, 1, 2, 90, 18, 47, 7, 2, 150, 2, -3, 14, 2, 150, 1, 2, 150, 2, -3, 16, 2, 150, 17, 18, 45, 2, 150, 18, 46, 7, 2, 150, 2, -3, 15, -1,
};

static void ccThBoss08cDelete(void* bs)
{
    if (s_stageC == (ccBoss*)(ccBoss08_c*)bs) {
        s_stageC = 0;
    }
    delete (ccBoss08_c*)bs;
}

// Runs the third form; freed by the delete callback
void ccThBoss08c_Main(ccTscb* tscb)
{
    ccBoss08_c* bs_c = new ccBoss08_c;
    SetDeleteFunc(tscb, ccThBoss08cDelete, bs_c);

    tscb->SetParam(1, bs_c);
    s_stageC = bs_c;
    do {
        tscb->Breath(1);

        font->SetType(0);

        bs_c->Main();
    } while (!bs_c->CheckExit());
    s_stageC = 0;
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

        type = abs(ccRand() % 8);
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
    sceVu0FVECTOR plP;
    float rx;
    SetBaseParam(ccGetBossParam(9), &param);

    actAnmTbl = boss08cAnmTbl;

    OffExit();

    OnDraw();

    OnBodyHit();

    ((ccChar*)plw.pw)->GetPos(pos);
    ((ccChar*)plw.pw)->GetDirc(dirc);
    pos[1] -= 500.0f;
    // Faces the player
    ccTransPosW2P(posP, pos);
    sceVu0CopyVector(plP, ((ccChar*)plw.pw)->posP);
    dirc[2] = ccGetDirc(posP, plP);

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
    m_superMode = 0;
    m_unkA4F40 = 0;

    cmn_thisPtr = this;

    rx = atan2f(500.0f, 1000.0f);
    InitBossCamera(980.0f, 1500.0f);
    bossCam->Xrot = rx;
    bossCam->SetMaxRenge(1000.0f);
    bossCam->ZOffset = 1500.0f * tanf(rx);
    bossCam->SetRotXLimit(1.0f);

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
        // The second pattern table from half HP, and a death action
        if (!CheckExit() && !m_superMode) {
            if (HP <= MaxHPOf(this) / 2) {
                if (!PC_BossFollows(this)) // (the server's scene comes as kBossDrain)
                ccMenu->RequestStreamMenu(88, 0);
                m_superMode = 1;
                SetPatternMode(1);
            }
        }

        if (!CheckExit() && HP <= 0) {
            ChangeAction(14, 2, 1);
        }

        if (GetAffectParam(0) > 0) {
            ccSeOn3DNote(195, pos, abs(ccRand() % 5) + 60);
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
        OnThinkDie();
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
    int* tbl = nullptr;

    switch (m) {
    case 0:
        tbl = boss08CNormalActTbl;
        break;
    case 1:
        tbl = boss08CSuperActTbl;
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
    int slave;
    ccBoss08KillerEye* eye;
    int i;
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

inline void ccBoss08_c::OnMagicCamera(float* vp, float* d, float* offset, int id)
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

    // The target is chosen before the wait
    if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
    targetChar = SelectTarget(0, 999999.0f);
    CalcTargetInfo();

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
            if (!eye->CheckExit() && eye->CheckActNum() && eye->CheckActNum() != 8) {
                return;
            }
            eye++;
        }
    }
    ChangeNextPattern();
    ccSetDirc(&dirc[2], targetDirc, 0x100);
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

// The third form dies on its own action instead of from Affect
void ccBoss08_c::OnThinkDie()
{
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;
    ccParticleGenerator* gp;
    ccBoss08KillerEye* eye;
    int i;

    switch (actProccess) {
    case 0:
        LockPlayer(0);
        EraseEyeTargets(this);
        HideCommandTarget(this);
        ccDeleteCmnd(this);

        bossCam->SetMode(5, 0.0f, 0, 0);
        sceVu0CopyVector(vp, pos);
        vp[2] += 300.0f;
        Get_Offset_Position(cp, pos, dirc[2], 2000.0f, 300.0f);
        bossCam->SetFreeCamPosView(cp, vp);

        Get_Offset_Position(m_deadEffPos, pos, dirc[2], 50.0f, 0.0f);
        m_deadEffPos[2] += 300.0f;

        eye = GetKillerEyeTbl();
        for (i = 0; i < 3; i++) {
            ccDeleteCmnd(&eye[i]);
        }
        actProccess++;
        break;
    case 1:
        actProccess++;
        gp = new ccParticleGenerator(BossDeadGenerator, BossDeadForceField, &BossDeadForceField[1], 0, 0);
        m_deadEffPos[2] += 220.0f;
        gp->distSW = 0;
        sceVu0CopyVector(gp->pos, m_deadEffPos);
        gp->pTexMod = 105;
        startParticleGenerator(gp);
        ccSeOnNote(56, 56);
        break;
    case 2:
        if (actCount++ == 35) {
            actProccess++;
            gp = new ccParticleGenerator(&BossDeadGenerator[1], &BossDeadForceField[6], 0, 0, 0);
            m_deadEffPos[2] += 20.0f;
            gp->distSW = 0;
            sceVu0CopyVector(gp->pos, m_deadEffPos);
            gp->pTexMod = 31;
            startParticleGenerator(gp);
            actCount = 0;
            ccSeOnNote(104, 36);
        }
        break;
    case 3:
        if (actCount++ == 60) {
            actProccess++;
            gp = new ccParticleGenerator(&BossDeadGenerator[1], &BossDeadForceField[3], &BossDeadForceField[2], 0, 0);
            m_deadEffPos[2] += 20.0f;
            gp->distSW = 0;
            sceVu0CopyVector(gp->pos, m_deadEffPos);
            gp->pTexMod = 31;
            startParticleGenerator(gp);
            actCount = 0;
        }
        break;
    case 4:
        actCount++;
        if (actCount == 20) {
            scFadeDef->EntryFade(45, 0, 0x80000000, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
        }
        else if (actCount == 140) {
            m_unkA4F40 = 0;
            OnExit();
            bossCam->SetMode(6, 0.0f, 0, 0);
        }
        break;
    }
}

void ccBoss08_c::OnThinkDmg()
{
    ChangeAction(0, 1, 0);
}

// Data drain via the menu; eyes untargetable meanwhile
void ccBoss08_c::OnThinkDataDrain()
{
    int pn;
    int count;
    count = actCount++;
    switch (actProccess) {
    case 0:
        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();
        LockPlayer(0);
        EraseEyeTargets(this);
        HideCommandTarget(this);
        OnPauseSlave();
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(-1);
        }
        actCount = 0;
        actProccess++;
        break;
    case 1:
        // The drain message waits 45 frames
        if (count == 45) {
            pn = ccPartyManager.CheckMemberID(targetChar->base->id);
            if (!PC_BossFollows(this)) // (the server's scene comes as kBossDrain)
            ccMenu->RequestStreamMenu(107, 1 << pn);
            actCount = 0;
            actProccess++;
        }
        break;
    case 2:
        if (ccMenu->CheckMenuType() == -1) {
            OffPauseSlave();
            if (ccCheckTarget(targetChar) && !targetChar->condition.dead) {
                if (!PC_BossFollows(this)) // (the server's affect 13 comes to the player it drains)
                targetChar->EntryAffect(this, 13, 0, 0, 0);
            }
            UnlockPlayer();
            EntryEyeTargets(this);
            ShowCommandTarget(this);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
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
        HideCommandTarget(this);

        dirc[2] = centerDirc;

        d = dirc[2] - 0.7853982f;
        if (d < -3.1415927f) {
            d += 6.2831855f;
        }
        else if (d > 3.1415927f) {
            d -= 6.2831855f;
        }

        sceVu0ApplyMatrix(vp, anm->lwMatrix, dmyEye->pos);
        Get_Offset_Position(cp, vp, d, 1500.0f, -100.0f);

        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cp, vp);

        sceVu0ApplyMatrix(ep, anm->lwMatrix, dmyEye->pos);
        ccBossEffGenerateEyeCreate(ep);
        if (!PC_BossFollows(this)) // (the server's Seekers: PC_Boss08CLeaf)
        EntryKiller(3);
        ccSeOnNote(48, 48);

        actCount = 0;
        actProccess++;

        break;
    }
    case 1: {
        sceVu0FVECTOR cp;
        sceVu0FVECTOR vp;
        float d;
        sceVu0FVECTOR v;
        if (count == 120) {
            ccSeOnNote(57, 63);
        }
        if (count >= 90) {
            if (count == 90) {
                d = dirc[2] - 0.5235988f;
                if (d < -3.1415927f) {
                    d += 6.2831855f;
                }

                // The view centres off the boss along the arena axis
                sceVu0CopyVector(vp, pos);
                Get_Offset_Position(vp, vp, centerDirc, 1300.0f, 200.0f);
                Get_Offset_Position(cp, pos, d, 3000.0f, 300.0f);
                bossCam->SetFreeCamPosView(cp, vp);
            }
            else if (count == 220) {
                actProccess++;
                actCount = 0;
                break;
            }

            sceVu0CopyVector(cp, bossCam->CamPos);
            ZERO_VECTOR(v);
            Get_Offset_Position(v, v, dirc[2], 6.6666665f, 0.0f);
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
        ShowCommandTarget(this);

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
        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        anmw->SetAnm(anmw->anmChunk, 0);
        anmw->frameSpd = 0x200;
        actProccess++;
        ccSeOn3DNote(175, pos, 46);

        break;

    case 1:
        if (anm->frameNow == 61) {
            ccSeOn3D(255, pos);
        }

        if (anm->frameNow >= 70) {
            if (anm->frameNow == 73) {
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

// Rises out of the floor behind the target, then fires down from above the arena
void ccBoss08_c::OnThinkTeraLaser()
{
    int count;
    count = actCount++;

    switch (actProccess) {
    case 0: {
        sceVu0FVECTOR cp;
        sceVu0FVECTOR vp;
        float d;

        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        // Hides beyond the target, seen from the far side
        sceVu0CopyVector(m_oldPos, pos);
        Get_Offset_Position(pos, targetPos, ccGetDirc(targetPosP, centerPosP), 1500.0f, 0.0f);
        ccTransPosW2P(posP, pos);
        SetTransparencyOf(this, 0.0f);

        d = ccGetDirc(posP, targetPosP);
        sceVu0CopyVector(vp, pos);
        vp[2] = 300.0f;
        Get_Offset_Position(cp, targetPos, d, 1500.0f, 50.0f);
        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cp, vp);

        LockPlayer(1);
        EraseEyeTargets(this);
        HideCommandTarget(this);
        OffBodyHit();
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(56);
        }
        OnPauseSlave();

        ZERO_VECTOR(actPos);
        actPos[2] = 100.0f;
        actCount = 0;
        actProccess++;
        break;
    }
    case 1:
        if (count < 30) {
            break;
        }
        dirc[2] = targetDirc;
        if (count >= 60) {
            ccBoss08Eye* eye;
            ccBoss08KillerEye* killer;

            eye = GetEyeTbl();
            for (int i = 0; i < 16; i++) {
                SetTransparencyOf(eye, 0.0f);
                eye++;
            }
            killer = GetKillerEyeTbl();
            for (int i = 0; i < 3; i++) {
                ccDeleteCmnd(&killer[i]);
                killer[i].OnExit();
            }
            actCount = 0;
            actProccess++;
        }
        else {
            float t;
            ccBoss08Eye* eye;
            ccBoss08KillerEye* killer;

            // The boss fades in while every eye fades out
            t = GetTransparency();
            t += 0.033333335f;
            if (t > 1.0f) {
                t = 1.0f;
            }
            SetTransparencyOf(this, t);

            eye = GetEyeTbl();
            for (int i = 0; i < 16; i++) {
                t = eye->transparency;
                t -= 0.033333335f;
                if (t <= 0.0f) {
                    t = 0.0f;
                }
                SetTransparencyOf(eye, t);
                eye++;
            }
            killer = GetKillerEyeTbl();
            for (int i = 0; i < 3; i++) {
                t = killer[i].GetTransparency();
                t -= 0.033333335f;
                if (t < 0.0f) {
                    t = 0.0f;
                }
                killer[i].transparency = t;
                killer[i].setTransparency = t;
            }
        }
        break;
    case 2: {
        sceVu0FVECTOR vp;

        if (count < 30) {
            break;
        }
        if (count == 30) {
            ccSeOn(223);
        }

        // Rises, slowing, with the camera watching
        sceVu0AddVector(pos, pos, actPos);
        actPos[2] -= 2.0f;
        if (actPos[2] < 0.0f) {
            actCount = 0;
            actProccess++;
            break;
        }

        sceVu0CopyVector(vp, pos);
        vp[2] += 300.0f;
        if (bossCam->ResetFlg == 5) {
            sceVu0CopyVector(bossCam->CamView, vp);
        }
        break;
    }
    case 3:
        if (count == 29) {
            sceVu0FVECTOR cp;
            sceVu0FVECTOR vp;

            cp[0] = 580.0f;
            cp[1] = -1355.0f;
            cp[2] = 4635.0f;
            cp[3] = 1.0f;
            vp[0] = 402.0f;
            vp[1] = -1058.0f;
            vp[2] = 4279.0f;
            vp[3] = 1.0f;
            bossCam->SetFreeCamPosView(cp, vp);

            m_stageEff = BeginStageEffect(0x80000000, 15, 3000, 3000);
            ((EVENTAREAB0*)worldman->eventmap)->SetFloorSw(0);
        }
        else if (count == 30) {
            sceVu0FVECTOR p;
            sceVu0FVECTOR s;
            sceVu0FVECTOR d;

            // Fires straight down from high above the arena centre
            ZERO_VECTOR(pos);
            pos[2] = 3000.0f;
            ccTransPosW2P(posP, pos);
            sceVu0CopyVector(p, posP);
            p[2] += 500.0f;
            ccTransPosP2W(p, p);

            ZERO_VECTOR(s);
            s[0] = s[1] = 5.0f;
            s[2] = 1.5f;
            ZERO_VECTOR(d);
            m_bossEff = ccBossEffTeraLaserCreate(p, d, s, targetPos, TeraLaserDamageCB);
            ZERO_VECTOR(dirc);

            actCount = 0;
            actProccess++;
        }
        break;
    case 4:
        switch (count) {
        case 0:
            ccSeOnNote(61, 67);
            ccSeOnNote(246, 50);
            [[fallthrough]];
        case 27:
        case 42:
        case 58:
        case 82:
        case 89:
        case 104:
        case 110:
        case 120:
        case 131:
        case 137:
        case 142:
        case 148:
        case 155:
        case 167:
            ccSeOn(68);
            break;
        case 179:
            ccSeOn(254);
            break;
        case 220:
            ccSeOn(56);
            break;
        case 245:
        case 258:
        case 266:
        case 275:
        case 278:
        case 283:
        case 293:
            ccSeOnNote(35, 53);
            ccSeOnNote(56, 55);
            break;
        }

        if (m_bossEff && !m_bossEff->m_bEnabled) {
            ((EVENTAREAB0*)worldman->eventmap)->SetFloorSw(1);
            m_bossEff = 0;
            EndStageEffect(m_stageEff, 0x64000000, 15);
            actCount = 0;
            actProccess++;
        }
        break;
    case 5: {
        ccBoss08Eye* eye;
        int i;

        eye = GetEyeTbl();
        for (i = 0; i < 16; i++) {
            eye[i].OnDraw();
            eye[i].transparency = 1.0f;
            eye[i].setTransparency = 1.0f;
        }

        sceVu0CopyVector(pos, m_oldPos);
        OnBodyHit();
        ZERO_VECTOR(dirc);
        bossCam->SetMode(6, 0.0f, 0, 0);

        UnlockPlayer();
        EntryEyeTargets(this);
        ShowCommandTarget(this);
        if (_g_bossEffManager) {
            _g_bossEffManager->OffCinemaMode();
        }
        OffPauseSlave();

        ChangeNextPattern();
        break;
    }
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
            if (ccCheckTarget(eye) && !eye->condition.dead) {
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
    // Circles the arena center instead of wandering at random
    int count = actCount++;
    float d;

    moveSpd = 15.0f;
    if (stop || condition.hold) {
        moveSpd = 0.0f;
        ZERO_VECTOR(moveVector);
    }

    if (checkPartyAnnihilation() || compulsionGameOver) {
        ExecPattern(2, -1, 0, 0);
        return;
    }

    if (centerDist > 1000.0f) {
        d = 1.5707964f + centerDirc - 0.17453294f;
    }
    else if (centerDist < 500.0f) {
        d = 1.5707964f + centerDirc + 1.5707964f * (1.0f - centerDist / 1000.0f);
    }
    else {
        d = 1.5707964f + centerDirc;
    }

    // The wrap adjusts moveDirc, not d
    if (d > 3.1415927f) {
        moveDirc -= 6.2831855f;
    }
    else if (d < -3.1415927f) {
        moveDirc += 6.2831855f;
    }

    ccSetDirc(&dirc[2], d, 0x100);
    moveDirc = dirc[2];

    if (count >= 300) {
        ChangeNextPattern();
    }
}

// Hides behind the target while the laser eyes fly out, then charges and fires
void ccBoss08_c::OnThinkLaser()
{
    int count;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;
    count = actCount++;

    switch (actProccess) {
    case 0:
        if (checkPartyAnnihilation() || compulsionGameOver) {
            ExecPattern(2, -1, 0, 0);
            return;
        }

        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(0, 999999.0f);
        CalcTargetInfo();

        m_stageEff = BeginStageEffect(0x80000000, 15, 3000, 3000);
        LockPlayer(0);

        EraseEyeTargets(this);
        HideCommandTarget(this);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(58);
        }

        sceVu0CopyVector(actPos, pos);
        OnPauseSlave();

        {
            float d;

            d = ccGetDirc(targetPosP, centerPosP);
            sceVu0CopyVector(vp, targetPos);
            vp[2] += 200.0f;
            Get_Offset_Position(cp, targetPos, d, 1000.0f, 50.0f);
            bossCam->SetMode(5, 0.0f, 0, 0);
            bossCam->SetFreeCamPosView(cp, vp);
        }

        actCount = 0;
        actProccess++;

        break;
    case 1:
        if (count == 0) {
            ccBoss08Eye* eye;
            ccBoss08KillerEye* killer;

            // Vanishes with every eye and reappears beyond the target
            SetTransparencyOf(this, 0.0f);
            eye = GetEyeTbl();
            for (int i = 0; i < 16; i++) {
                eye[i].transparency = 0.0f;
                eye[i].setTransparency = 0.0f;
            }
            killer = GetKillerEyeTbl();
            for (int i = 0; i < 3; i++) {
                killer[i].OffDraw();
            }

            Get_Offset_Position(pos, targetPos, ccGetDirc(centerPosP, targetPosP), 1000.0f, 0.0f);
            ccTransPosW2P(posP, pos);
            CalcTargetInfo();
            SetupRefrectLaserPos(50.0f, 90);
        }
        else if (count <= 30) {
            float t;
            ccBoss08Eye* eye;
            int i;

            if (count == 15) {
                ((EVENTAREAB0*)worldman->eventmap)->SetFloorSw(0);
            }
            else if (count == 30) {
                ccSeOn(229);
            }

            eye = GetEyeTbl();
            for (i = 0; i < 16; i++) {
                t = eye[i].GetTransparency();
                t += 0.033333335f;
                if (t > 1.0f) {
                    t = 1.0f;
                }
                eye[i].transparency = t;
                eye[i].setTransparency = t;
            }
        }
        else if (count <= 120) {
            float t;

            if (count == 60) {
                sceVu0CopyVector(vp, targetPos);
                vp[2] += 300.0f;
                Get_Offset_Position(cp, targetPos, targetDirc, 3000.0f, 1000.0f);
                bossCam->SetFreeCamPosView(cp, vp);
            }

            CalcTeraLaserPos();
            if (count >= 90) {
                t = GetTransparency();
                t += 0.033333335f;
                if (t > 1.0f) {
                    t = 1.0f;
                }
                SetTransparencyOf(this, t);
                dirc[2] = targetDirc;
            }
        }
        else if (count == 121) {
            actCount = 0;
            actProccess++;
        }

        break;
    case 2: {
        sceVu0FVECTOR genPos;
        ccParticleForceFieldParam* ff;

        sceVu0ApplyMatrix(genPos, anm->lwMatrix, dmyEye->pos);

        ff = g_energyChargeForceField;
        m_genEnergy = new ccParticleGenerator(&g_energyChargeGenerator[2], &ff[2], &ff[5], 0, 0);
        sceVu0CopyVector(m_genEnergy->pos, genPos);
        m_genEnergy->distSW = 0;
        startParticleGenerator(m_genEnergy);
        ccSeOnNote(246, 65);

        actCount = 0;
        actProccess++;

        break;
    }
    case 3:
        if (count == 60) {
            m_genEnergy->ParticleKill();
            scFadeDef->EntryFlash(10, 0x80E0FFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
            OffDraw();

            actProccess++;
        }
        break;
    case 4: {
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

        tpNum = 0;

        sceVu0ApplyMatrix(eyeCenter, anm->lwMatrix, dmyEye->pos);
        ccSeOn(61);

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
    case 5: {
        int allEnd;
        ccIBossEff** tbl;
        int i;

        switch (count) {
        case 72:
        case 79:
        case 92:
        case 103:
        case 117:
            ccSeOnNote(61, 70);
            break;
        }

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
            EndStageEffect(m_stageEff, 0x64000000, 15);
            ((EVENTAREAB0*)worldman->eventmap)->SetFloorSw(1);

            actCount = 0;
            actProccess++;
        }
        break;
    }
    case 6:
        if (count == 15) {
            ccBoss08KillerEye* killer;
            int i;

            killer = GetKillerEyeTbl();
            for (i = 0; i < 3; i++) {
                killer[i].OnDraw();
            }

            ResetRefrectLaserPos();
            sceVu0CopyVector(pos, actPos);

            OnDraw();
            UnlockPlayer();
            bossCam->SetMode(6, 0.0f, 0, 0);

            EntryEyeTargets(this);
            ShowCommandTarget(this);

            OffPauseSlave();
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }

            ChangeAction(0, 1, 0);
        }
        break;
    }
}

void ccBoss08_c::ChangeAction(short n, short forbid, int af)
{
    int chg;
    ccBoss08Eye* eye;
    int i;
    chg = 0;
    if (PC_BossFollows(this) && !PC_BossNetChange()) {
        return;
    }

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
        offset[0] = fabs(len) + 4500.0;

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
    int i;
    eye = m_killerEyeTbl;

    for (i = 0; i < 3; i++) {
        if (eye->CheckExit()) {
            eye->Generate();
        }
        eye++;
    }
}

static const char* boss08EyeAnmTbl[15] = { "ANM_ex8nut6", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

// Rings of 3, 5 and 8 eyes around the target
void ccBoss08_c::CalcTeraLaserPos()
{
    // Each eye flies from m_flyFrom toward m_flyTo at a decaying speed
    sceVu0FVECTOR v;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR d;
    sceVu0FVECTOR fromP;
    sceVu0FVECTOR toP;
    ccBoss08Eye* eye = GetEyeTbl();
    int i;

    for (i = 0; i < 16; i++) {
        if (eye[i].m_flySpd > 0.0f) {
            eye[i].m_flySpd += eye[i].m_flyAccel;
            if (eye[i].m_flySpd < 0.0f) {
                eye[i].m_flySpd = 0.0f;
            }

            ccTransPosW2P(fromP, eye[i].m_flyFrom);
            ccTransPosW2P(toP, eye[i].m_flyTo);
            ZERO_VECTOR(d);
            d[0] = atan2f(fromP[2] - toP[2], ccGetDist(fromP, toP));
            d[2] = ccGetDirc(fromP, toP);

            ZERO_VECTOR(v);
            v[0] = eye[i].m_flySpd;
            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixY(mat, mat, d[0]);
            sceVu0RotMatrixZ(mat, mat, d[2]);
            sceVu0RotMatrixZ(mat, mat, -1.5707964f);
            sceVu0ApplyMatrix(v, mat, v);
            sceVu0AddVector(eye[i].posP, eye[i].posP, v);
            ccTransPosP2W(eye[i].pos, eye[i].posP);
        }
    }
}

// Rings of 3, 5 and 8 facing away; actPos keeps old positions
// The eyes gather behind the target and fly out to the rings in time frames, starting at spd
void ccBoss08_c::SetupRefrectLaserPos(float spd, int time)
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
        sceVu0CopyVector(eye[i].m_flyTo, p);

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
        sceVu0CopyVector(eye[i].m_flyTo, p);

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
        sceVu0CopyVector(eye[i].m_flyTo, p);

        rot += 0.44879895f;
        if (rot > 3.1415927f) {
            rot -= 6.2831855f;
        }
    }

    {
        sceVu0FVECTOR from;
        sceVu0FVECTOR toP;
        float t;
        float dist;

        Get_Offset_Position(from, targetPos, targetDirc, -1500.0f, 200.0f);
        for (int i = 0; i < 16; i++) {
            sceVu0CopyVector(eye[i].pos, from);
            ccTransPosW2P(eye[i].posP, from);
            sceVu0CopyVector(eye[i].m_flyFrom, from);
        }

        // Constant acceleration that covers the distance in time frames
        t = time;
        for (int i = 0; i < 16; i++) {
            ccTransPosW2P(toP, eye[i].m_flyTo);
            dist = ccGetDist3D(toP, eye[i].posP);
            eye[i].m_flySpd = spd;
            eye[i].m_flyAccel = 2.0f * ((dist - spd * t) / (t * t));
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

    num = abs(ccRand() % 3) + 3;
    *ptNum = num;

    memset(indexTbl, 0, sizeof(indexTbl));

    while (num--) {
        index = abs(ccRand() % std::ssize(indexTbl));
        if (indexTbl[index]) {
            for (index = 0; index < std::ssize(indexTbl); index++) {
                if (!indexTbl[index]) {
                    break;
                }
            }
            if (index >= std::ssize(indexTbl)) {
                break;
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
    m_colorBlend = 0.0f;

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

    sceVu0CopyVector(tposP, master->targetChar->posP);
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

// Each eye wanders (action 7) before attacking
static int boss08KillerEyeActTbl[6] = { 2, 30, 7, 240, 17, -1 };
static int boss08DownnerEyeActTbl[6] = { 2, 30, 7, 480, 17, -1 };
static int boss08RipsEyeActTbl[6] = { 2, 30, 7, 960, 17, -1 };

ccBoss08KillerEye::ccBoss08KillerEye()
{
    SetBaseParam(ccGetBossParam(9), &param);

    actAnmTbl = boss08KillerEyeAnmTbl;

    OnExit();

    ((ccChar*)plw.pw)->GetPos(pos);
    ((ccChar*)plw.pw)->GetDirc(dirc);
    pos[1] -= 500.0f;

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = 100.0f;
    bodyHit.height = 200.0f;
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
    ccEffectElement* eff;
    sceVu0FVECTOR o;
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
        if (p0 >= 0) {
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
                ccSeOn3DNote(175, pos, 48);
            }
            else {
                ccSeOn3DNote(175, pos, 52);
            }
            HP = hp;
        }
        // The resistance shield sits at the eye's height
        switch (p->Exdefense) {
        case 1:
            if (ccSkillCheckType(affectParam[1]) == 0) {
                eff = effResistantShield(this, 0, -1);
                if (eff) {
                    sceVu0CopyVector(o, eff->m_offset);
                    o[2] = 0.0f;
                    sceVu0CopyVector(eff->m_offset, o);
                }
            }
            break;
        case 2:
            if (ccSkillCheckType(affectParam[1]) == 1) {
                eff = effResistantShield(this, 1, -1);
                if (eff) {
                    sceVu0CopyVector(o, eff->m_offset);
                    o[2] = 0.0f;
                    sceVu0CopyVector(eff->m_offset, o);
                }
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
// The generate and body-press actions pose the model themselves
void ccBoss08KillerEye::PreDrawAnm()
{
    switch (CheckActNum()) {
    case 3:
        anm->SetMatrix_PosRotZYX(pos, dirc);
        break;
    case 4:
        if (actProccess == 0) {
            anm->AnimateForward();
        }
        anm->SetMatrix_PosRotZYX(pos, dirc);
        [[fallthrough]];
    default:
        ccBoss::PreDrawAnm();
        break;
    }
}

void ccBoss08KillerEye::Generate()
{
    ccBoss08_c* parent;
    targetChar = ccPartyManager.memberChar[slaveID % 3];
    if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
        targetChar = SelectTarget(0, 999999.0f);
    }
    CalcTargetInfo();

    parent = (ccBoss08_c*)master;
    sceVu0ApplyMatrix(pos, parent->anm->lwMatrix, parent->dmyEye->pos);
    sceVu0CopyVector(dirc, parent->dirc);

    SetBaseParam(ccGetBossParam(slaveID % 3 + 45), &param);

    OnDraw();
    OffExit();
    OffBodyHit();
    setTransparency = transparency = 0.0f;
    anm->SetAnm(anm->anmChunk, 0);
    anm->AnimateForward();
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

    ChangeAction(3, 3, 4);
}

void ccBoss08KillerEye::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;
    case 8:
        OnThinkWander();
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
    if (pc_follows_c()) { // (the server's cast comes as kBossSkill from it)
        return;
    }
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
    if (pc_follows_c()) { // (the server's next: PC_Boss08CLeaf)
        return;
    }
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
    index = _index;
    if (pc_follows_c()) {
        return index;
    }
    pattern = _patTbl[index++];

    moveSpd = 0.0f;
    ClearVector(moveVector);

    if (pattern == -1) {
        pattern = _patTbl[0];
        index = 1;
    }

    patNum = pattern;

    switch (pattern) {
    case 7:
        // Wander for the frame count in the next entry
        ChangeAction(8, 3, 4);
        actProccess = _patTbl[index++];
        break;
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
    ccBoss08_c* parent;
    // The eye only waits here; moving is the wander action
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);
    ccSetDirc(&dirc[2], targetDirc, 0x80);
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
    ChangeNextPattern();
}

// Circles the target for the frame count its pattern entry gives
void ccBoss08KillerEye::OnThinkWander()
{
    ccBoss08_c* parent;
    int count;
    float d;
    count = actCount++;
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);
    parent = (ccBoss08_c*)master;
    if (parent->m_pauseSlaveFlag) {
        moveSpd = 0.0f;
        return;
    }
    if (checkPartyAnnihilation() || compulsionGameOver) {
        ExecPattern(2, -1, 0, 0);
        return;
    }
    if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
        ChangeNextPattern();
        return;
    }
    if (stop || condition.hold) {
        return;
    }
    if (count >= actProccess) {
        ChangeNextPattern();
        return;
    }
    if (targetDist > 300.0f) {
        moveSpd = 15.0f;
        ccSetDirc(&dirc[2], targetDirc, 0x100);
        moveDirc = dirc[2];
        return;
    }
    d = 1.5707964f + targetDirc;
    if (d > 3.1415927f) {
        d -= 6.2831855f;
    }
    moveSpd = 10.0f;
    ccSetDirc(&dirc[2], targetDirc, 0x100);
    moveDirc = d;
}

static inline void BeginKillerEyePattern(ccBoss08KillerEye* eye)
{
    int* tbl = nullptr;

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

// Fades in beside the boss, is flung out and bounces to rest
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
            d = dirc[2] - 1.5707964f + 0.5235988f * odds;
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
    case 1: {
        int i;

        sceVu0AddVector(posP, posP, actPos);
        ccTransPosP2W(pos, posP);
        if (actPos[2] < -3.0) {
            if (pos[2] < 70.0f) {
                pos[2] = 70.0f;
                sceVu0ScaleVector(m_rotSpeed, m_rotSpeed, 0.8f);
                if (CheckSlaveID() == 0) {
                    ccSeOnNote(56, 85);
                }

                actPos[0] *= 0.8f;
                actPos[1] *= 0.8f;
                actPos[2] *= -0.7f;

                if (fabs(actPos[0]) < 4.0) {
                    actPos[0] = 0.0f;
                }
                if (fabs(actPos[1]) < 4.0) {
                    actPos[1] = 0.0f;
                }
                if (fabs(actPos[2]) < 16.0) {
                    ClearVector(moveVector);

                    actCount = 0;
                    actProccess++;

                    break;
                }
            }
        }
        actPos[2] -= 4.0f;
        sceVu0AddVector(dirc, dirc, m_rotSpeed);
        for (i = 0; i < 3; i++) {
            if (dirc[i] < -3.1415927f) {
                dirc[i] += 6.2831855f;
            }
            else if (dirc[i] > 3.1415927f) {
                dirc[i] -= 6.2831855f;
            }
        }

        break;
    }
    case 2:

        if (count >= 30) {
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

// Closes in, backs off, dives onto the target, then flies home decelerating
void ccBoss08KillerEye::OnThinkBodyPress()
{
    int count;
    count = actCount++;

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

        EraseCmndTarget();
        OffBodyHit();

        ccSeOn3D(63, pos);
        anm->SetAnm(anm->anmChunk, 0);
        anm->AnimateForward();

        actCount = 0;
        actProccess++;

        break;
    case 1:
        targetChar->EntryAffect(this, 5, 0, 0, 0);
        if (targetDist > 400.0f) {
            moveDirc = targetDirc;
            moveSpd = 200.0f;
            break;
        }

        sceVu0CopyVector(m_homePos, pos);
        moveSpd = 0.0f;
        m_pressSpd = 50.0f;
        actCount = 0;
        actProccess++;
        break;
    case 2: {
        sceVu0FMATRIX mat;
        sceVu0FVECTOR tposP;
        sceVu0FVECTOR v;

        targetChar->EntryAffect(this, 5, 0, 0, 0);
        if (count < 16) {
            // Backs away from the target, slowing down
            ccTransPosW2P(tposP, targetPos);
            ZERO_VECTOR(v);
            v[0] = m_pressSpd;
            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixY(mat, mat, atan2f(tposP[2] - posP[2], ccGetDist(tposP, posP)));
            sceVu0RotMatrixZ(mat, mat, ccGetDirc(tposP, posP));
            sceVu0RotMatrixZ(mat, mat, -1.5707964f);
            sceVu0ApplyMatrix(v, mat, v);

            m_pressSpd += -4.4444447f;
            if (m_pressSpd < 0.0f) {
                m_pressSpd = 0.0f;
            }

            sceVu0AddVector(posP, posP, v);
            ccTransPosP2W(pos, posP);
            ccSetDirc(&dirc[2], targetDirc, 0x200);
            break;
        }

        ccSeOn3D(63, pos);
        actCount = 0;
        actProccess++;
        break;
    }
    case 3: {
        sceVu0FMATRIX mat;
        sceVu0FVECTOR tposP;
        sceVu0FVECTOR v;
        sceVu0FVECTOR tpos;
        float rx;
        float rz;

        targetChar->EntryAffect(this, 5, 0, 0, 0);

        // Aims at the target's middle; actPos keeps the impact point
        sceVu0CopyVector(tpos, targetPos);
        if (targetChar) {
            tpos[2] += 0.5f * targetChar->base->height;
        }
        sceVu0CopyVector(actPos, tpos);
        ccTransPosW2P(tposP, tpos);

        ZERO_VECTOR(v);
        v[0] = 100.0f;
        rx = atan2f(posP[2] - tposP[2], ccGetDist(posP, tposP));
        rz = ccGetDirc(posP, tposP);
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, rx);
        sceVu0RotMatrixZ(mat, mat, rz);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(v, mat, v);
        sceVu0AddVector(posP, posP, v);
        ccTransPosP2W(pos, posP);

        if (pos[2] <= tpos[2]) {
            sceVu0CopyVector(pos, tpos);
            sceVu0CopyVector(posP, tposP);

            ccBossSkillDamage(this, targetChar, 60);
            ZERO_VECTOR(v);

            ccSeOn3D(170, pos);
            ccSetDirc(&dirc[2], targetDirc, 0x200);

            actCount = 0;
            actProccess++;
        }

        break;
    }
    case 4:
        if (count >= 15) {
            sceVu0FVECTOR homeP;
            sceVu0FVECTOR hitP;
            float dist;

            // Return speed falls linearly so the flight home takes 15 frames
            ccTransPosW2P(homeP, m_homePos);
            ccTransPosW2P(hitP, actPos);
            dist = ccGetDist3D(homeP, hitP);
            m_pressSpd = 50.0f;
            m_pressAccel = 2.0f * ((dist - 50.0f * 15.0f) / (15.0f * 15.0f));
            actCount = 0;
            actProccess++;
        }
        break;
    case 5: {
        sceVu0FVECTOR hitP;
        sceVu0FVECTOR homeP;
        sceVu0FMATRIX mat;
        sceVu0FVECTOR v;
        float rx;
        float rz;

        targetChar->EntryAffect(this, 5, 0, 0, 0);
        if (count & 1) {
            EntryAfterImage(&m_eai);
        }

        ccTransPosW2P(hitP, actPos);
        ccTransPosW2P(homeP, m_homePos);
        rx = atan2f(posP[2] - homeP[2], ccGetDist(posP, homeP));
        rz = ccGetDirc(posP, homeP);
        ZERO_VECTOR(v);
        v[0] = m_pressSpd;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixY(mat, mat, rx);
        sceVu0RotMatrixZ(mat, mat, rz);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0ApplyMatrix(v, mat, v);
        sceVu0AddVector(posP, posP, v);
        ccTransPosP2W(pos, posP);

        m_pressSpd += m_pressAccel;
        if (fabs(m_pressSpd) < 10.0) {
            sceVu0CopyVector(pos, m_homePos);
            ccTransPosW2P(posP, pos);

            EntryCmndTarget();
            OnBodyHit();

            ChangeNextPattern();
        }
        ccSetDirc(&dirc[2], targetDirc, 0x200);
        break;
    }
    }
}

void ccBoss08KillerEye::OnThinkDead()
{
    float t;
    switch (actProccess) {
    case 0:
        OffBodyHit();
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

static ccBoss08_c* pc_corbenik_c(ccTscb* t)
{
    if (!t || !t->name || strcmp(t->name, "Boss08") != 0 || t->param[0] || !s_stageC || t->GetPointer<ccBoss08_c>(1) != s_stageC) {
        return 0;
    }
    return t->GetPointer<ccBoss08_c>(1);
}

ccChar* PC_NetMemberCharOf(int peer);
extern "C" int imoq_self_id(void);

static ccChar* pc_player_char(int who)
{
    if (who <= 0) {
        return 0;
    }
    return who - 1 == imoq_self_id() ? ccPartyManager.GetMemberChar(0) : PC_NetMemberCharOf(who - 1);
}

// The server's order for Seeker n (boss.rs `killer_order`): 1 out of the eye, 2 an action
// (bits 4-11), 14 gone; its player's number plus one in bits 12 up.
void PC_Boss08CLeaf(ccTscb* t, int n, int what)
{
    ccBoss08_c* bs = pc_corbenik_c(t);
    if (!bs || n < 0 || n >= 3) {
        return;
    }
    ccBoss08KillerEye* eye = &bs->m_killerEyeTbl[n];
    ccChar* on = pc_player_char(what >> 12);
    switch (what & 15) {
    case 1:
        eye->Generate();
        if (on) {
            eye->targetChar = on;
            eye->CalcTargetInfo();
        }
        break;
    case 2:
        if (!eye->CheckExit() && eye->CheckActNum() != 14) {
            if (on) {
                eye->targetChar = on;
                eye->CalcTargetInfo();
            }
            eye->ChangeAction((short)((what >> 4) & 0xFF), 3, 4);
        }
        break;
    case 14:
        if (!eye->CheckExit() && eye->CheckActNum() != 14) {
            eye->HP = 0;
            eye->ClearCondition();
            eye->ChangeAction(14, 2, 4);
        }
        break;
    }
}

// Where the server's Seeker n is.
void PC_Boss08CPart(ccTscb* t, int n, float x, float y, float z)
{
    ccBoss08_c* bs = pc_corbenik_c(t);
    if (!bs || n < 0 || n >= 3) {
        return;
    }
    ccBoss08KillerEye* eye = &bs->m_killerEyeTbl[n];
    if (eye->CheckExit()) {
        return;
    }
    eye->pos[0] = x;
    eye->pos[1] = y;
    eye->pos[2] = z;
    ccTransPosW2P(eye->posP, eye->pos);
}

// What the server's last stage decided (boss.rs `hint`): 6 whether it is a target.
void PC_Boss08CHint(ccTscb* t, int kind, int a)
{
    ccBoss08_c* bs = pc_corbenik_c(t);
    if (!bs || kind != 6) {
        return;
    }
    if (a) {
        ShowCommandTarget(bs);
    }
    else {
        HideCommandTarget(bs);
    }
}

// Which of the last stage's Seekers c is (-1: none), and Seeker n.
int PC_Boss08CPartOf(ccTscb* t, ccChar* c)
{
    ccBoss08_c* bs = pc_corbenik_c(t);
    for (int i = 0; bs && c && i < 3; i++) {
        if ((ccChar*)&bs->m_killerEyeTbl[i] == c) {
            return i;
        }
    }
    return -1;
}

ccChar* PC_Boss08CPartChar(ccTscb* t, int n)
{
    ccBoss08_c* bs = pc_corbenik_c(t);
    return bs && n >= 0 && n < 3 ? (ccChar*)&bs->m_killerEyeTbl[n] : 0;
}

#include "pc_text.h"
#include "source/boss08_c_registry.inc"
