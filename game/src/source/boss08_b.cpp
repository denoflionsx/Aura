#include "source/eventarea.h"
#include "source/boss.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/effect.h"
#include "source/world_man.h"
#include "source/menu.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/camera.h"
#include "source/gamectrl.h"
#include "source/areab0.h"
#include "source/common.h"
#include "source/bosseff.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/fade.h"
#include "system/libccs2.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

#include "libvu0.h"
#include "math.h"
#include "stdlib.h"
#include <iterator>
#include <string.h>

// mmo-server (milestone 7f): a copy of Corbenik's second stage the server runs (boss.cpp
// PC_BossFollows) makes no decisions: the server's actions come through ChangeAction, its place
// through net_enemies.cpp and its target through kBossHint 1. It casts nothing itself (the
// server's spells come as kBossSkill) and its hits here don't land (the server's do). Its
// barrier and its crack's scene (94) are its own (the server's actions bring them).
bool PC_BossFollows(ccBoss* b);

class ccBoss08Root : public ccBoss {
public:
    /* 0x29350 */ int m_quakeTime;

    ccBoss08Root();
    void Think();

    float GetTransparency() const
    {
        return transparency;
    }

    void PreDrawAnm()
    {
        sceVu0FVECTOR s = { 1.5f, 1.5f, 1.5f, 1.0f };
        anmStatus = anm->AnimateForward();
        anm->SetMatrix_PosRotZYXScale(pos, dirc, s);
    }

    void Order(int order);
    ~ccBoss08Root();
}; /* size 0x29360 */

class ccBoss08_b : public ccBoss {
public:
    class BODYELEMENT_T {
    public:
        /* 0x00 */ sceVu0FVECTOR pos;
        /* 0x10 */ sceVu0FVECTOR sp;
        /* 0x20 */ sceVu0FVECTOR ep;
        /* 0x30 */ sceVu0FVECTOR v;
        /* 0x40 */ int status;
        /* 0x44 */ float transparency;
        /* 0x50 */ ccAnm anm;
        /* 0x160 */ int count;
        /* 0x164 */ float rot;
        /* 0x168 */ float rotFix;
        /* 0x170 */ sceVu0FVECTOR dirc;
    }; /* size 0x180 */

    class RDINFO_T {
    public:
        /* 0x00 */ sceVu0FVECTOR tpos;
        /* 0x10 */ float nextDirc;
        /* 0x14 */ float speed;
        /* 0x18 */ int aiCount;
        /* 0x1C */ int proccessCount;
    }; /* size 0x20 */

    /* 0x29350 */ ccAnm* anmw;
    /* 0x29354 */ ccAnm* m_anmBarrier;
    /* 0x29358 */ ccObj* m_cmpBarrier;
    /* 0x2935C */ int m_stageEff;
    /* 0x29360 */ ccIBossEff* m_effStar;
    /* 0x29364 */ ccIBossEff* m_bossEff;
    /* 0x29370 */ ENTRYAFTERIMAGE_T m_eai;
    /* 0x293C0 */ ENTRYAFTERIMAGE_T m_eaiRD;

    /* 0x29410 */ int m_bBarriar;
    /* 0x29414 */ int m_barriarAnmStatus;
    /* 0x29418 */ int m_patMode;
    /* 0x29420 */ sceVu0FVECTOR m_oldPos;
    /* 0x29430 */ float m_rootTransparency;
    /* 0x29434 */ int m_reserveSetupBarrier;
    /* 0x29438 */ int m_flashBarrierFlag;
    /* 0x2943C */ int m_lifeCounter;
    /* 0x29440 */ sceVu0FVECTOR m_camPos;
    /* 0x29450 */ sceVu0FVECTOR m_camView;
    /* 0x29460 */ ENTRYAFTERIMAGE_T m_eaiBodyPress;
    /* 0x294B0 */ int m_rootAnmStatus;
    // The weakened barrier breaks on its own once this timer runs out
    /* 0x294B4 */ int m_barrierTimer;
    /* 0x294B8 */ int m_barrierWeak;
    /* 0x294BC */ int m_barrierTimeUp;
    /* 0x294C0 */ ccBoss08Root m_rootTbl[5];
    /* 0xF75A0 */ ccAnm* m_anmRootL;
    /* 0xF75A4 */ int m_rootIndex;
    /* 0xF75B0 */ BODYELEMENT_T m_elementTbl[16];
    /* 0xF8DB0 */ BODYELEMENT_T m_aiElements[16];
    /* 0xFA5B0 */ int m_bDrawElementsFlag;
    /* 0xFA5C0 */ RDINFO_T m_rdInfo;

    ccBoss08_b();
    void Affect();
    void Think();
    void PreDrawAnm();
    int IsValidArea(float* _posP);
    void ChangeAction(short n, short forbid, int af);
    void Slave();
    void SetPatternMode(int m);
    int ExecPatternIndex(int* _patTbl, int _index);
    void ChangeNextPattern();
    void Main();
    ~ccBoss08_b();
    void OnMagicCamera(float* vp, float* d, float* offset, int id);
    void OnThinkNeutral();
    void OnThinkDmg();
    void OnThinkEscape();
    void OnThinkSybly();
    void OnThinkWave();
    void OnThinkStarDust();
    void OnThinkBodyPress();
    void OnThinkBarrierCrack();
    void OnThinkDie();
    void OnThinkMagic();
    void OnThinkSetupBarrier();
    void OnThinkDash();
    void OnThinkRandomDrive();
    void _EntryElement();
    int _DrawElement();
    void _InitElement();
    void OnThinkRootDrain();
    void SetupRoot();
    int EntryRoot();
    ccBoss08Root* GetRootTbl();

    void HitBarrier()
    {
        extern const char* boss08DmgBarriar;

        m_anmBarrier->SetAnm(ccsc, (char*)boss08DmgBarriar, 0);
        m_flashBarrierFlag = 1;
        ccSeOn3D(99, pos);
    }
    void RedrawThinkEff()
    {
        if (actNum == 3 && actProccess == 1 && anm->frameNow >= 105) {
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            worldman->SetActiveLayer(3);
            anmw->Draw();
            worldman->SetActiveLayer(0);
        }
        else if (actNum == 4) {
            if (actProccess == 2) {
                anm->SetMatrix_PosRotZYX(m_aiElements[0].pos, m_aiElements[0].dirc);
                anm->Draw();
            }
            else if (actProccess == 3) {
                for (int i = 0; i < 16; i++) {
                    BODYELEMENT_T* elm = &m_aiElements[i];
                    anm->SetMatrix_PosRotZYX(elm->pos, elm->dirc);
                    anm->localtp = elm->transparency;
                    anm->Draw();
                }
            }
            else if (actProccess == 4) {
                sceVu0FVECTOR tposP;
                sceVu0FVECTOR spP;
                sceVu0FVECTOR elmDirc;
                ccTransPosW2P(tposP, targetPos);
                worldman->SetActiveLayer(3);
                ccDrawEnv::active->shadowLength = 3.0f * base->height;
                ccDrawEnv::active->shadowAlpha = 0;
                for (int i = 0; i < 16; i++) {
                    BODYELEMENT_T* tbl = &m_elementTbl[i];
                    if (tbl->status == 0) {
                        continue;
                    }
                    ZERO_VECTOR(elmDirc);
                    ccTransPosW2P(spP, tbl->sp);
                    elmDirc[2] = ccGetDirc(spP, tposP);
                    elmDirc[0] = -1.5707964f;
                    tbl->anm.SetMatrix_PosRotXYZ(tbl->pos, elmDirc);
                    tbl->anm.localtp = tbl->transparency;
                    tbl->anm.Draw();
                }
                worldman->SetActiveLayer(0);
            }
        }
        else if (actNum == 22 && m_rootTransparency > 0.0f) {
            m_anmRootL->SetTransMatrix(targetPos);
            m_anmRootL->localtp = m_rootTransparency;
            m_anmRootL->Draw();
        }
    }
}; /* size 0xFA5E0 */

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

static int boss08BNormalActTbl[21] = { 2, 60, 4, 1, 2, 90, 17, 2, 120, 16, 3, 18, 2, 150, 4, 1, 3, 14, 2, 150, -1 };

static int boss08BSuperActTbl[18] = { 2, 60, 4, 1, 2, 90, 17, 3, 18, 2, 150, 4, 1, 3, 15, 2, 150, -1 };

// Slow scale and rotation wobble, fixed color
static void boss08BBlurParamCB(float* s, float* r, unsigned int* abgr)
{
    static float blurRad = 0.0f;
    blurRad += 0.10471976f;
    if (blurRad > 3.1415927f) {
        blurRad -= 6.2831855f;
    }

    *s = 1.0f + 0.01f * sinf(blurRad);
    *r = 3.1415927f * (sinf(blurRad) / 1800.0f);
    *abgr = 0x48808080;
}

static const char* boss08bAnmTbl[28] = {
    "ANM_ex8nut2", 0, "ANM_ex8bdmg0", "ANM_ex8act3", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static const char* boss08RootAnmTblA[19] = {
    "ANM_ex8nnut2", 0, 0, "ANM_ex8natc2", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static const char* boss08RootAnmTblB[19] = {
    "ANM_ex8nnut3", 0, 0, "ANM_ex8natc3", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};
const char* boss08DmgBarriar = "ANM_ex8bdmg0";


// What the server's second stage decided (boss.rs `hint`): 6 whether it is a target. Its moves
// hide it and show it again at their end, which a move the server cuts short never reaches.
static ccBoss08_b* s_stageB;
void PC_Boss08BHint(ccTscb* t, int kind, int a)
{
    if (!t || !t->name || strcmp(t->name, "Boss08") != 0 || t->param[0] || !s_stageB || t->GetPointer<ccBoss08_b>(1) != s_stageB || kind != 6) {
        return;
    }
    if (a) {
        ShowCommandTarget(s_stageB);
    }
    else {
        HideCommandTarget(s_stageB);
    }
}

static void ccThBoss08bDelete(void* bs)
{
    if (s_stageB == bs) {
        s_stageB = 0;
    }
    delete (ccBoss08_b*)bs;
}

// Runs the second form until it exits
void ccThBoss08b_Main(ccTscb* tscb)
{
    ccBoss08_b* bs_b;
    bs_b = new ccBoss08_b;
    SetDeleteFunc(tscb, ccThBoss08bDelete, bs_b);

    tscb->SetParam(1, bs_b);
    s_stageB = bs_b;
    do {
        tscb->Breath(1);

        bs_b->Main();
    } while (!bs_b->CheckExit());
    s_stageB = 0;
}

inline ccBoss08Root* ccBoss08_b::GetRootTbl()
{
    return m_rootTbl;
}

ccBoss08_b::ccBoss08_b()
{
    ENTRYAFTERIMAGE_T* t;
    SetBaseParam(ccGetBossParam(8), &param);

    actAnmTbl = boss08bAnmTbl;

    OffExit();

    OnDraw();

    OnBodyHit();

    OnCheatHP();

    ((ccChar*)plw.pw)->GetPos(pos);
    ((ccChar*)plw.pw)->GetDirc(dirc);
    pos[1] -= 500.0f;
    pos[2] += 10.0f;

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);

    ccsc = ccStream::GetCCSAdrs("x81");

    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall2", 0));

    anm = new ccAnm;
    anm->ApplyClump(clump, ccsc);

    anmw = new ccAnm;
    anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);

    m_anmRootL = new ccAnm;
    m_anmRootL->SetAnm(ccsc, "ANM_ex8natc4", 0);

    m_cmpBarrier = new ccObj;
    m_cmpBarrier->Init((ccObjChunk*)ccsc->GetChunkAdrsF("OBJ_ex8bria", 0), 0, 0);
    m_anmBarrier = new ccAnm;
    m_anmBarrier->SetAnm(ccsc, (char*)boss08DmgBarriar, 0);

    ChangeAction(0, 0, 4);

    ccEntryCmnd(this);

    InitCenterPos();
    InitAfterImage(anm, 30);

    InitStageEffect();
    InitBossCamera(200.0f, 1000.0f);
    bossBlur->Enable();

    _InitElement();
    m_bBarriar = 0;
    m_reserveSetupBarrier = 0;
    m_flashBarrierFlag = 0;
    m_barriarAnmStatus = 0;
    m_barrierTimer = 0;
    m_barrierWeak = 0;
    m_barrierTimeUp = 0;
    {
        ENTRYAFTERIMAGE_T& eai = m_eaiRD;
        eai.maxFrame = 20.0f;
        eai.color = 0x505000;
        eai.colorAlpha = 100.0f;
        eai.colorSpd = 0.0f;
        eai.transparency = 1.0f;
        eai.transSpd = -0.05f;
    }
    t = &m_eaiBodyPress;
    t->maxFrame = 60.0f;
    t->color = -1;
    t->colorSpd = 0.0f;
    t->colorAlpha = 0.0f;
    t->transparency = 0.0f;
    t->transSpd = 0.05f;

    SetPatternMode(0);

    ccBoss08Root* roots = GetRootTbl();
    for (int i = 0; i < 5; i++) {
        roots[i].SetMaster(this, i);
    }
}

ccBoss08_b::~ccBoss08_b()
{
    delete anm;
    delete anmw;
    delete m_anmBarrier;
    delete m_anmRootL;
    delete m_cmpBarrier;
    delete clump;
}

void ccBoss08_b::Main()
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

        if (CheckActNum() != 14 && m_bBarriar && !m_barrierTimeUp && m_barrierWeak && m_barrierTimer-- <= 0) {
            m_barrierTimeUp = 1;
        }

        Think();

        Action();
        PcLogBoss();

        if (lockPlayer) {
            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch)) {
                    ch->EntryAffect(this, 5, 0, 0, 0);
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

    Move();

    if (bossCam && bossCamSW) {
        bossCam->CamMain();
    }

    if (stageSW) {
        DrawStageEffect();
    }
    if (drawSW) {
        PreDrawAnm();
        Draw();
    }

    DrawAfterImages();

    Slave();
    if (PC_IsFixedTick()) {
        condition.hold = 0;
    }
}

// Runs the roots; quake timers shake the camera
inline void ccBoss08_b::Slave()
{
    ccBoss08Root* roots;
    int i;
    sceVu0FVECTOR v;
    roots = m_rootTbl;
    for (i = 0; i < 5; i++) {
        roots->Main();
        if (roots->m_quakeTime > 0 && PC_IsFixedTick()) {
            roots->m_quakeTime--;

            ZERO_VECTOR(v);
            v[0] = v[1] = 30.0f;
            bossCam->QuakeCam(v);
        }
        roots++;
    }
}

void ccBoss08_b::Affect()
{
    signed short hp;
    signed short mhp;
    signed short p0;
    if (!(actNum == 22 && (affectType == 7 || affectType == 9))) {
        if (actForbid == 2) {
            return;
        }

        if (lockPlayer) {
            return;
        }
    }
    hp = HP;
    mhp = MaxHPOf(this);
    p0 = Param0Of(this);

    switch (affectType) {
    case 1:
    case 3:
        // The barrier absorbs the damage it shows as zero
        if (m_bBarriar) {
            signed short dmg = p0;
            if (dmg != -1) {
                dmg = 0;
            }
            ccEntryFlyFontNew(2, dmg, pos, this, 1.0f, 1.0f);
        }
        else {
            ccEntryFlyFontNew(2, p0, pos, this, 1.0f, 1.0f);
        }

        if (p0 >= 0) {
            if (m_bBarriar) {
                m_lifeCounter -= p0;
                if (m_lifeCounter <= 0) {
                    m_barrierTimer = -1;
                    ChangeAction(14, 2, 4);
                    break;
                }

                if (m_lifeCounter < 4000 && !m_barrierWeak) {
                    ChangeAction(24, 3, 4);
                    m_barrierWeak = 1;
                    m_barrierTimer = 3630;
                }

                HitBarrier();
            }
            else if (p0 >= 0) {
                ccHitMarkDisp(this, GetAffectPerson());

                hp -= p0;
                ccSeOn3DNote(195, pos, abs(ccRand() % 5) + 60);

                if (hp > 0) {
                    if (!m_patMode) {
                        if (hp <= mhp / 2) {
                            SetPatternMode(1);
                        }
                    }

                    if (hp <= mhp / 5 && !m_bBarriar) {
                        m_reserveSetupBarrier = 1;
                        m_lifeCounter = HP;
                    }
                }

                HP = hp;
            }
        }
        break;
    case 7:
    case 9:

        ccEntryFlyFontNum(20, p0, pos, 1.4f, 1.5f, -20);

        hp += p0;
        if (hp > mhp) {
            hp = mhp;
        }

        HP = hp;
        break;
    case 13:

        ChangeAction(11, 2, 4);

        affectType = 0;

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

void ccBoss08_b::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;

    case 1:
    case 2:
        OnThinkDmg();
        break;

    case 7:
        OnThinkDash();
        break;

    case 24:
        OnThinkBarrierCrack();
        break;

    case 3:
        OnThinkWave();
        break;

    case 4:
        OnThinkBodyPress();
        break;

    case 5:
        OnThinkStarDust();
        break;

    case 14:
        OnThinkDie();
        break;

    case 20:
        OnThinkRandomDrive();
        break;

    case 6:
        OnThinkMagic();
        break;

    case 21:
        OnThinkSybly();
        break;

    case 16:
        OnThinkEscape();
        break;

    case 22:
        OnThinkRootDrain();
        break;

    case 23:
        OnThinkSetupBarrier();
        break;

    default:
        ChangeAction(0, 1, 4);
        break;
    }
}

void ccBoss08_b::ChangeNextPattern()
{
    if (m_reserveSetupBarrier && !m_bBarriar) {
        m_reserveSetupBarrier = 0;
        ExecPattern(19, 0, 0, 0);
    }
    else if (m_bBarriar && m_barrierTimeUp) {
        // The barrier timed out
        m_barrierTimeUp = 0;
        ChangeAction(14, 2, 4);
    }
    else {
        ccBoss::ChangeNextPattern();
    }
}

void ccBoss08_b::SetPatternMode(int m)
{
    int* tbl = 0;

    switch (m) {
    case 0:
        tbl = boss08BNormalActTbl;
        break;
    case 1:
        tbl = boss08BSuperActTbl;
        break;
    }

    SetPatternTbl(tbl);
    m_patMode = m;

    patIndex = ExecPatternIndex(tbl, 0);
}

int ccBoss08_b::ExecPatternIndex(int* _patTbl, int _index)
{
    int index;
    int pattern;
    index = _index;
    pattern = _patTbl[index++];

    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

    if (pattern == -1) {
        pattern = _patTbl[0];
        index = 1;
    }

    patNum = pattern;

    switch (pattern) {
    case 19:
        ChangeAction(23, 3, 4);
        break;
    case 18:

        ChangeAction(22, 3, 4);
        break;
    case 17:

        ChangeAction(21, 3, 4);
        break;
    case 15:

        ChangeAction(5, 3, 4);
        break;
    case 16:

        ChangeAction(4, 3, 4);
        break;
    case 14:

        ChangeAction(6, 3, 4);
        break;
    case 1:

        ChangeAction(3, 3, 4);
        break;
    default:

        index = ccBoss::ExecPatternIndex(_patTbl, _index);
        break;
    }

    return index;
}

void ccBoss08_b::ChangeAction(short n, short forbid, int af)
{
    ccBoss::ChangeAction(n, forbid, af);
}

void ccBoss08_b::PreDrawAnm()
{
    unsigned char banm;
    banm = actNum == 4 && actProccess != 0;

    if (!(banm & 0xFF)) {
        anmStatus = anm->AnimateForward();
    }
    anm->SetMatrix_PosRotZYX(pos, dirc);

    if (!m_bBarriar) {
        return;
    }
    if (m_flashBarrierFlag) {
        m_barriarAnmStatus = m_anmBarrier->AnimateForward();
        if (!m_barriarAnmStatus) {
            ccObj* obj = (ccObj*)anm->GetSubstAdrsF("OBJ_ex8body2", 0);

            SetFrameMatrix(m_anmBarrier, obj->lwMatrix);
            m_anmBarrier->localtp = setTransparency;
            m_anmBarrier->Draw();

            return;
        }
        m_flashBarrierFlag = 0;
    }
    {
        ccObj* obj = (ccObj*)anm->GetSubstAdrsF("OBJ_ex8body2", 0);

        SetFrameMatrix(m_cmpBarrier, obj->lwMatrix);
        SetFrameTransparency(m_cmpBarrier, setTransparency);
        m_cmpBarrier->Draw(1.0f);
    }
}

int ccBoss08_b::IsValidArea(float* _posP)
{
    float left;
    float right;
    float top;
    float bottom;
    left = centerPosP[0] - 2000.0f;
    right = 2000.0f + centerPosP[0];
    top = centerPosP[1] - 2000.0f;
    bottom = 2000.0f + centerPosP[1];

    if (left <= _posP[0] && right >= _posP[0] && top <= _posP[1] && bottom >= _posP[1]) {
        return 1;
    }
    return 0;
}

// Event camera for id 3; boss camera free mode for id 2
inline void ccBoss08_b::OnMagicCamera(float* vp, float* d, float* offset, int id)
{
    sceVu0FMATRIX mat;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR op;
    sceVu0FVECTOR vpP;
    sceVu0FVECTOR cpP;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixX(mat, mat, d[0]);
    sceVu0RotMatrixY(mat, mat, d[1]);
    sceVu0RotMatrixZ(mat, mat, d[2]);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0ApplyMatrix(op, mat, offset);

    ccTransPosW2P(vpP, vp);
    sceVu0AddVector(cpP, op, vpP);
    ccTransPosP2W(cp, cpP);

    if (id == 3) {
        changeCamera(3);
        cameraSetPos(cp, 3);
        cameraSetView(vp, 3);
    }
    else if (id == 2) {
        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cp, vp);
    }
}

void ccBoss08_b::OnThinkNeutral()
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

    if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
    targetChar = SelectTarget(0, 999999.0f);
    if (ccCheckTarget(targetChar)) {
        CalcTargetInfo();

        ChangeNextPattern();
    }
}

void ccBoss08_b::OnThinkDmg()
{
    ChangeAction(0, 1, 0);
}

void ccBoss08_b::OnThinkEscape()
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

        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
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

void ccBoss08_b::OnThinkSybly()
{
    sceVu0FVECTOR p, offset, d;
    ccChar* ch;
    int num, i;
    switch (actProccess) {
    case 0:

        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            return;
        }
        CalcTargetInfo();

        HideCommandTarget(this);
        LockPlayer(1);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaModeSkill(157);
        }

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 3000);

        sceVu0CopyVector(p, targetChar->pos);
        ZERO_VECTOR(d);
        d[2] = centerDirc;
        ZERO_VECTOR(offset);
        offset[0] = 1500.0f;
        offset[2] = 300.0f;
        p[2] += 100.0f;

        OnMagicCamera(p, d, offset, 2);

        actProccess++;

        break;
    case 1:

        if (actCount++ == 15) {
            num = 3;

            for (i = 0; i < num; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ccCheckTarget(ch) && !ch->condition.dead) {
                    if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
                    ccItemSkillCompel(this, ch, 0x9D, 0);
                }
            }

            actCount = 0;
            actProccess++;
        }

        break;
    case 2:

        actCount++;
        if (actCount == 45) {
            EndStageEffect(m_stageEff, 0x64000000, 15);
        }
        else if (actCount == 60) {
            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();

            ShowCommandTarget(this);
            UnlockPlayer();
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            bossCam->SetMode(6, 0.0f, 0, 0);

            ChangeNextPattern();
        }
    }
}

void ccBoss08_b::OnThinkWave()
{
    sceVu0FVECTOR v;
    int aws;
    switch (actProccess) {
    case 0:
        if (anm->frameNow == 1) {
            if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
            targetChar = SelectTarget(0, 999999.0f);
            if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
                ExecPattern(2, -1, 0, 0);
                break;
            }
            CalcTargetInfo();

            anm->SetAnm(ccsc, "ANM_ex8act3", 0);

            anmw->SetAnm(anmw->anmChunk, 0);
            anmw->frameSpd = 0x200;
            actProccess++;
        }
        break;
    case 1:
        // Footstep and jump sounds
        switch (anm->frameNow) {
        case 7:
        case 21:
        case 31:
        case 37:
        case 42:
        case 46:
            ccSeOn3DNote(172, pos, 63);
            break;
        }

        if (anm->frameNow == 59) {
            ccSeOn3D(223, pos);
        }
        else if (anm->frameNow == 101) {
            ccSeOn3D(224, pos);
        }

        if (anm->frameNow >= 105) {
            if (anm->frameNow == 105) {
                scFadeDef->EntryFlash(15, 0x80E0FFFF);
                ccBossEffWaveShockCreate(pos, dirc, 1.0f);
            }

            else if (anm->frameNow == 110) {
                ccBossSkillDamage(this, pos, 28);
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

void ccBoss08_b::OnThinkStarDust()
{
    int id;
    sceVu0FVECTOR p;
    sceVu0FVECTOR d;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR tpos;

    switch (actProccess) {
    case 0:
        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(3, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            return;
        }
        CalcTargetInfo();

        sceVu0CopyVector(p, pos);
        p[2] = 200.0f;
        ZERO_VECTOR(d);
        d[2] = centerDirc;
        ZERO_VECTOR(offset);
        offset[0] = 2000.0f;
        offset[2] = 200.0f;
        OnMagicCamera(p, d, offset, 2);

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 3000);
        LockPlayer(1);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(30);
        }
        HideCommandTarget(this);

        actProccess++;

        _g_bossEffManager->m_blur.Disable();
        break;
    case 1:
        if (actCount++ == 15) {
            sceVu0CopyVector(tpos, targetPos);
            id = ccBossEffStarDustFlashCreate(pos, tpos);
            m_effStar = ccGetBossEffAdrs(id);
            actProccess++;
        }
        break;
    case 2:
        // Sound cues along the flash
        switch (actCount++) {
        case 20:
        case 32:
        case 36:
        case 40:
        case 45:
        case 50:
        case 55:
        case 59:
        case 64:
            // These frames play nothing
            break;
        case 27:
        case 33:
        case 38:
        case 47:
        case 52:
        case 58:
        case 63:
            ccSeOnNote(59, 65);
            break;
        case 156:
        case 163:
        case 168:
        case 178:
        case 185:
        case 190:
        case 197:
        case 203:
        case 210:
        case 223:
        case 229:
        case 240:
        case 249:
        case 256:
            ccSeOn(68);
            break;
        case 205:
            ccSeOnNote(246, 55);
            break;
        case 319:
            ccSeOn(1);
            break;
        case 340:
        case 350:
        case 359:
        case 365:
        case 372:
        case 382:
        case 388:
        case 393:
        case 399:
        case 405:
        case 410:
        case 420:
        case 432:
        case 440:
        case 447:
        case 456:
        case 467:
            ccSeOnNote(61, 72);
            break;
        case 351:
        case 358:
        case 369:
        case 386:
        case 396:
        case 416:
        case 430:
        case 441:
        case 452:
        case 468:
            ccSeOn(35);
            break;
        }

        if (!m_effStar->m_bEnabled) {
            EndStageEffect(m_stageEff, 0x64000000, 15);
            ccBossSkillDamage(this, targetPos, 30);
            actCount = 0;
            actProccess++;
        }
        break;
    case 3:
        if (actCount++ == 30) {
            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            bossCam->SetMode(6, 0.0f, 0, 0);
            ShowCommandTarget(this);
            UnlockPlayer();
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            _g_bossEffManager->m_blur.Enable();
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss08_b::OnThinkBodyPress()
{
    int count;

    count = actCount++;

    switch (actProccess) {
    case 0:
        if (count == 0) {
            float d;
            sceVu0FVECTOR tposP;
            if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
            targetChar = SelectTarget(0, 999999.0f);
            if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
                ExecPattern(2, -1, 0, 0);
                return;
            }
            CalcTargetInfo();

            LockPlayer(1);
            HideCommandTarget(this);
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(29);
            }

            ccTransPosW2P(tposP, targetPos);
            d = ccGetDirc(tposP, centerPosP);
            Get_Offset_Position(actPos, targetPos, d, 500.0f, 0.0f);

            actCount = 0;
            actProccess++;
        }
        break;
    case 1: {
        sceVu0FVECTOR tposP;

        ccTransPosW2P(tposP, actPos);
        moveDirc = ccGetDirc(posP, tposP);
        moveSpd = 100.0f;
        if (ccGetDist(posP, tposP) <= 130.0f) {
            BODYELEMENT_T* tbl;
            float d;
            float p2centerDirc;
            int half;
            sceVu0FVECTOR tposP;
            tbl = m_aiElements;

            half = 8;

            ccTransPosW2P(tposP, targetPos);
            p2centerDirc = ccGetDirc(tposP, centerPosP);

            for (int i = 0; i < half; i++) {
                d = p2centerDirc + 3.1415927f * i / half;
                if (d > 3.1415927f) {
                    d -= 6.2831855f;
                }

                sceVu0CopyVector(tbl->pos, pos);
                tbl->rotFix = d;
                tbl->rot = p2centerDirc;
                tbl->transparency = 1.0f;
                tbl->status = 0;
                tbl++;
            }
            for (int i = half; i < 16; i++) {
                d = p2centerDirc - 3.1415927f * (i - half + 1) / half;
                if (d < -3.1415927f) {
                    d += 6.2831855f;
                }

                sceVu0CopyVector(tbl->pos, pos);
                tbl->rotFix = d;
                tbl->rot = p2centerDirc;
                tbl->transparency = 1.0f;
                tbl->status = 0;
                tbl++;
            }

            m_aiElements[0].transparency = 1.0f;
            m_aiElements[0].status = 1;

            OffDraw();

            moveSpd = 0.0f;
            actCount = 0;
            actProccess++;
        }

        if (count & 1) {
            EntryAfterImage(0);
            if (count == 1) {
                ccSeOn3DNote(57, pos, 55);
            }
        }
        dirc[2] = moveDirc;

        break;
    }
    case 2: {
        if (count == 30) {
            sceVu0FVECTOR cp;
            sceVu0FVECTOR vp;
            sceVu0FVECTOR tposP;
            float d;

            ccTransPosW2P(tposP, targetPos);
            d = ccGetDirc(tposP, centerPosP);

            bossCam->SetMode(5, 0.0f, 0, 0);
            Get_Offset_Position(cp, targetPos, d, -700.0f, 70.0f);

            sceVu0CopyVector(vp, targetPos);
            vp[2] = 200.0f;
            bossCam->SetFreeCamPosView(cp, vp);

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            m_stageEff = BeginStageEffect(0x64000000, 15, 3000, 3000);
        }
        else if (count == 45) {
            bossBlur->SetFunc(boss08BBlurParamCB);
            ccSeOn(229);
            ccSeOn(1);

            actCount = 0;
            actProccess++;
        }

        dirc[2] = targetDirc;
        {
            float d;
            sceVu0FVECTOR tposP;

            BODYELEMENT_T& elm = m_aiElements[0];
            ccTransPosW2P(tposP, targetPos);
            d = ccGetDirc(tposP, centerPosP);
            ZERO_VECTOR(elm.dirc);
            elm.dirc[2] = ccGetDirc(centerPosP, tposP);
            Get_Offset_Position(elm.pos, targetPos, d, 500.0f, 0.0f);
            anm->AnimateForward();
            anm->SetMatrix_PosRotZYX(elm.pos, elm.dirc);
            anm->Draw();
        }

        break;
    }
    case 3: {
        if (count <= 60) {
            BODYELEMENT_T* elm;
            sceVu0FVECTOR tposP;
            sceVu0FVECTOR elmPosP;
            int i;

            ccTransPosW2P(tposP, targetPos);

            elm = m_aiElements;
            for (i = 0; i < 16; i++) {
                elm->rot += elm->rotFix / 60.0f;
                if (elm->rot > 3.1415927f) {
                    elm->rot -= 6.2831855f;
                }
                else if (elm->rot < -3.1415927f) {
                    elm->rot += 6.2831855f;
                }

                elm->transparency += 0.016666668f;
                if (elm->transparency > 1.0f) {
                    elm->transparency = 1.0f;
                }

                ccTransPosW2P(elmPosP, elm->pos);
                ZERO_VECTOR(elm->dirc);
                elm->dirc[2] = ccGetDirc(elmPosP, tposP);

                elm++;
            }

            if (count == 30) {
                sceVu0FVECTOR cp;
                sceVu0FVECTOR vp;

                sceVu0CopyVector(vp, targetPos);

                Get_Offset_Position(cp, targetPos, centerDirc, 2500.0f, 2500.0f);

                bossCam->SetFreeCamPosView(cp, vp);
            }
        }
        else if (count >= 90) {
            if (count == 90) {
                ccSeOn(59);
            }
            float t;
            BODYELEMENT_T* elm;
            int i;
            elm = m_aiElements;
            for (i = 0; i < 16; i++) {
                t = elm->transparency;
                t -= 0.033333335f;
                if (t < 0.0f) {
                    t = 0.0f;
                }
                elm->transparency = t;

                elm++;
            }

            if (count == 120) {
                sceVu0FVECTOR cp;
                float d;
                sceVu0FVECTOR tposP;
                ccTransPosW2P(tposP, targetPos);
                d = ccGetDirc(tposP, centerPosP);
                Get_Offset_Position(cp, targetPos, d, 2000.0f, 1000.0f);

                if (bossCam->ResetFlg == 5) {
                    sceVu0CopyVector(bossCam->CamPos, cp);
                }

                bossBlur->SetFunc(0);

                actCount = 0;
                actProccess++;
            }
        }
        {
            BODYELEMENT_T* elm;
            sceVu0FVECTOR elmPosP;
            sceVu0FVECTOR tposP;
            int i;
            elm = m_aiElements;

            ccTransPosW2P(tposP, targetPos);
            anm->AnimateForward();
            for (i = 0; i < 16; i++) {
                Get_Offset_Position(elm->pos, targetPos, elm->rot, 1000.0f, 0.0f);
                ccTransPosW2P(elmPosP, elm->pos);
                elm->dirc[2] = ccGetDirc(elmPosP, tposP);

                anm->SetMatrix_PosRotZYX(elm->pos, elm->dirc);
                anm->localtp = elm->transparency;
                anm->Draw();

                elm++;
            }
        }

        break;
    }
    case 4: {
        int bDraw;

        worldman->SetActiveLayer(3);
        bDraw = _DrawElement();
        worldman->SetActiveLayer(0);

        if (count < 90) {
            if (!(count & 7)) {
                _EntryElement();
                ccSeOn(253);
            }
        }
        else if (!bDraw) {
            actCount = 0;
            actProccess++;
        }

        break;
    }
    case 5:
        EndStageEffect(m_stageEff, 0x64000000, 15);
        actCount = 0;
        actProccess++;
        break;
    case 6:
        if (count == 15) {
            OnDraw();
            transparency = 1.0f;
            setTransparency = 1.0f;
            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            UnlockPlayer();
            ShowCommandTarget(this);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            bossCam->SetMode(6, 0.0f, 0, 0);
            ChangeNextPattern();
        }
        break;
    }
}

// The boss speaks when the barrier first weakens
void ccBoss08_b::OnThinkBarrierCrack()
{
    switch (actProccess) {
    case 0:
        if (checkPartyAnnihilation() || compulsionGameOver) {
            ExecPattern(2, -1, 0, 0);
            return;
        }

        LockPlayer(0);
        HideCommandTarget(this);
        ccMenu->RequestStreamMenu(94, 0);

        actProccess++;
        break;
    case 1:
        if (ccMenu->CheckMenuType() == -1) {
            UnlockPlayer();
            ShowCommandTarget(this);
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss08_b::OnThinkDie()
{
    sceVu0FVECTOR p, d, offset;
    switch (actProccess) {
    case 0:
        HideCommandTarget(this);
        LockPlayer(0);

        sceVu0CopyVector(p, pos);
        p[2] += 200.0f;
        ZERO_VECTOR(offset);
        offset[0] = 1500.0f;
        offset[2] = 200.0f;
        sceVu0CopyVector(d, dirc);
        OnMagicCamera(p, d, offset, 2);

        actCount = 0;
        actProccess++;
        break;
    case 1:
        // The second form leaves without a message
        actCount++;

        if (condition.hold || ccMenu->CheckMenuType() != -1) {
            break;
        }

        UnlockPlayer();
        OffDraw();
        bossCam->SetMode(6, 0.0f, 0, 0);
        OnExit();
        ccDeleteCmnd(this);
        break;
    }
}

void ccBoss08_b::OnThinkMagic()
{
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;
    switch (actProccess) {
    case 0:

        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            return;
        }
        CalcTargetInfo();

        HideCommandTarget(this);
        LockPlayer(1);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaModeSkill(244);
        }

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 3000);

        sceVu0CopyVector(vp, targetPos);

        Get_Offset_Position(cp, targetPos, targetDirc, 1500.0f, 500.0f);

        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cp, vp);

        actProccess++;

        break;
    case 1:

        if (actCount++ == 15) {
            if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
            ccItemSkillRequest(this, targetChar, 0xF4, 0);

            actCount = 0;
            actProccess++;
        }

        break;
    case 2:

        if (actCount++ == 150) {
            EndStageEffect(m_stageEff, 0x64000000, 15);

            actCount = 0;
            actProccess++;
        }

        break;
    case 3:

        if (actCount++ == 15) {
            UnlockPlayer();
            ShowCommandTarget(this);
            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }

            bossCam->SetMode(6, 0.0f, 0, 0);

            ChangeNextPattern();

            actProccess++;
        }
        break;
    }
}

void ccBoss08_b::OnThinkSetupBarrier()
{
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR p;
    ccBossParamData* b;
    int count;

    count = actCount++;

    switch (actProccess) {
    case 0:
        // The camera settles for 30 frames before the transform
        if (count == 0) {
            LockPlayer(1);
            HideCommandTarget(this);

            Get_Offset_Position(cp, pos, dirc[2], 2000.0f, 70.0f);
            sceVu0CopyVector(vp, pos);
            vp[2] += 400.0f;
            bossCam->SetMode(5, 0.0f, 0, 0);
            bossCam->SetFreeCamPosView(cp, vp);

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            m_stageEff = BeginStageEffect(0x64000000, 15, 15, 30000);
            break;
        }

        if (count >= 30) {
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(-1);
            }

            sceVu0CopyVector(p, pos);
            p[2] += 450.0f;
            m_bossEff = ccBossEffTransformCreate(p);

            b = ccGetBossParam(48);
            b->Exdefense = 256;
            base = &b->base;
            param.real = b->elm;

            actCount = 0;
            actProccess++;
        }
        break;
    case 1:
        if (m_bossEff && !m_bossEff->m_bEnabled) {
            m_bossEff = 0;
            m_bBarriar = 1;
            ccSeOn(229);
            EndStageEffect(m_stageEff, 0x64000000, 30);
            actCount = 0;
            actProccess++;
        }
        break;
    case 2:
        if (count >= 30) {
            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            bossCam->SetMode(6, 0.0f, 0, 0);
            UnlockPlayer();
            ShowCommandTarget(this);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            ChangeNextPattern();
        }
        break;
    }
}

// A dash toward dashPos
void ccBoss08_b::OnThinkDash()
{
    sceVu0FVECTOR tpP;

    SpdUp(50.0f, 50.0f);

    switch (actProccess) {
    case 0:
        HideCommandTarget(this);
        actProccess++;
        ccSeOn3D(0xE5, pos);
        break;
    case 1:
        if ((actCount & 3) == 3) {
            EntryAfterImage(0);
            if (actCount == 3) {
                ccSeOn3DNote(0x39, pos, 55);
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
        ShowCommandTarget(this);
        ChangeNextPattern();
        break;
    }
}

// Star pattern: one 150-degree turn, then three 120-degree turns
void ccBoss08_b::OnThinkRandomDrive()
{
    float next;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR tposP;
    if (stop || condition.hold) {
        moveSpd = 0.0f;
        ZERO_VECTOR(moveVector);
        return;
    }

    switch (actProccess) {
    case 0:

        if (bossCam) {
            bossCam->lock = 1;
        }
        LockPlayer(1);

        moveSpd = 0.0f;

        actProccess++;

        ZERO_VECTOR(m_rdInfo.tpos);
        m_rdInfo.nextDirc = 0.0f;
        m_rdInfo.speed = 0.0f;
        m_rdInfo.proccessCount = 0;
        m_rdInfo.aiCount = 0;

        next = ccGetDirc(centerPosP, posP);
        m_rdInfo.nextDirc = next;
        m_rdInfo.speed = 10.0f;

        ZERO_VECTOR(offset);
        offset[0] = 250.0f;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0RotMatrixZ(mat, mat, next);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(m_rdInfo.tpos, posP, offset);
        ccTransPosP2W(m_rdInfo.tpos, m_rdInfo.tpos);

        break;
    case 1:

        switch (m_rdInfo.proccessCount) {
        case 0:

            ccTransPosW2P(tposP, m_rdInfo.tpos);

            if (actCount++ == 25) {
                float d;
                actCount = 0;

                d = m_rdInfo.nextDirc;
                d += 2.617994f;
                if (d > 3.1415927f) {
                    d -= 6.2831855f;
                }
                if (d < -3.1415927f) {
                    d += 6.2831855f;
                }

                m_rdInfo.nextDirc = d;
                m_rdInfo.proccessCount++;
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
                m_rdInfo.proccessCount++;
            }

            break;
        case 4:

            ZERO_VECTOR(moveVector);
            actProccess++;
            return;
        }

        ZERO_VECTOR(offset);
        offset[0] = m_rdInfo.speed;

        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0RotMatrixZ(mat, mat, m_rdInfo.nextDirc);
        sceVu0ApplyMatrix(moveVector, mat, offset);

        if (m_rdInfo.aiCount++ == 2) {
            m_rdInfo.aiCount = 0;
            EntryAfterImage(&m_eaiRD);
        }

        break;
    case 2: {
        unsigned int rnd;

        rnd = ccRand() & 0xFF;

        if (rnd < 0x80) {
            ChangeAction(0, 1, 0);
        }
        else if (rnd < 0xF0) {
            SpdDown(0.0f, 5.0f);
            ChangeAction(4, 3, 4);
            actCount = 0;
        }
        else {
            SpdDown(0.0f, 5.0f);
            ChangeAction(5, 3, 4);
            actCount = 0;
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

// Spawns one body element at a random angle from the target
void ccBoss08_b::_EntryElement()
{
    sceVu0FVECTOR tposP;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR ep;
    sceVu0FVECTOR v;
    int i;
    BODYELEMENT_T* tbl;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    float d;
    tbl = m_elementTbl;

    d = ccRandF(3.1415927f);

    ccTransPosW2P(tposP, targetPos);

    for (i = 0; i < 16; i++) {
        if (tbl->status == 0) {
            tbl->status = 1;

            ZERO_VECTOR(offset);
            sceVu0UnitMatrix(mat);

            offset[0] = 1000.0f;
            sceVu0RotMatrixZ(mat, mat, d);
            sceVu0ApplyMatrix(offset, mat, offset);

            sceVu0AddVector(sp, tposP, offset);

            sceVu0SubVector(ep, tposP, offset);

            ZERO_VECTOR(offset);
            sceVu0UnitMatrix(mat);
            offset[0] = 133.33333f;
            sceVu0RotMatrixZ(mat, mat, ccGetDirc(sp, ep));
            sceVu0RotMatrixZ(mat, mat, -1.5707964f);
            sceVu0ApplyMatrix(v, mat, offset);

            ccTransPosP2W(tbl->sp, sp);
            ccTransPosP2W(tbl->ep, ep);
            sceVu0CopyVector(tbl->pos, tbl->sp);
            sceVu0CopyVector(tbl->v, v);
            tbl->pos[2] += 100.0f;

            tbl->transparency = 0.0f;
            tbl->count = 0;

            break;
        }
        tbl++;
    }
}

// Also advances them; returns whether any were drawn
int ccBoss08_b::_DrawElement()
{
    BODYELEMENT_T* tbl;
    int i;
    float dist;
    sceVu0FVECTOR elmP, tpos, tposP, spP, epP;
    float t;
    sceVu0FVECTOR elmDirc;
    int bDraw;
    ccAnm* elmAnm;
    int count;
    sceVu0FVECTOR d, param;
    sceVu0FVECTOR v;
    tbl = m_elementTbl;

    bDraw = 0;

    sceVu0CopyVector(tpos, targetPos);
    ccTransPosW2P(tposP, tpos);

    ccDrawEnv::active->SetShadowPacket(worldman->shadow);
    ccDrawEnv::active->shadowLength = 3.0f * base->height;
    ccDrawEnv::active->shadowAlpha = 0;

    for (i = 0; i < 16; i++) {
        if (tbl->status) {
            bDraw = 1;

            ZERO_VECTOR(elmDirc);
            ccTransPosW2P(spP, tbl->sp);
            elmDirc[2] = ccGetDirc(spP, tposP);
            elmDirc[0] = -1.5707964f;

            elmAnm = &tbl->anm;
            elmAnm->SetMatrix_PosRotXYZ(tbl->pos, elmDirc);
            elmAnm->localtp = tbl->transparency;
            elmAnm->Draw();

            ccTransPosW2P(elmP, tbl->pos);

            switch (tbl->status) {
            case 1:
                ccTransPosW2P(spP, tbl->sp);
                dist = ccGetDist(spP, elmP);
                t = dist / 1000.0f;
                if (!(t < 1.0f)) {
                    t = 1.0f;
                    tbl->status++;

                    ccBossSkillDamage(this, targetChar, 29);

                    // A summoning ring on the target
                    ZERO_VECTOR(param);
                    ZERO_VECTOR(d);
                    d[0] = ccRandF(3.1415927f);
                    d[2] = ccRandF(3.1415927f);
                    param[0] = 0.5f;
                    param[1] = 1.0f;
                    param[3] = 40.0f;
                    ccBossEffAutoSamonRingCreate(targetPos, d, param, 0xC3);
                    ccSeOnNote(171, 60);
                }

                tbl->transparency = t;
                break;

            case 2:
                ccTransPosW2P(epP, tbl->ep);
                dist = ccGetDist(tposP, elmP);

                t = 1.0f - dist / 1000.0f;
                if (t <= 0.0f) {
                    t = 0.0f;
                    tbl->status = 0;
                }
                tbl->transparency = t;
                break;
            }

            count = tbl->count++;
            if (!(count & 3)) {
                sceVu0ScaleVector(v, tbl->v, 0.1f);
                effSmoke(tbl->pos, v, 8.0f, 60, 0x72, 0x200, 0x20);
            }

            sceVu0AddVector(elmP, elmP, tbl->v);
            ccTransPosP2W(tbl->pos, elmP);
        }
        tbl++;
    }

    return bDraw;
}

void ccBoss08_b::_InitElement()
{
    BODYELEMENT_T* tbl;
    int i;
    ccAnm* a;
    tbl = m_elementTbl;

    for (i = 0; i < 16; i++) {
        a = &tbl->anm;
        a->SetAnm(anm->anmChunk, 0);
        a->AnimateForward();

        tbl->status = 0;

        tbl++;
    }
}

void ccBoss08_b::OnThinkRootDrain()
{
    const char* anmTbl[3] = { "ANM_ex8natc0", "ANM_ex8nnut0", "ANM_ex8nend0" };
    int count;

    count = actCount++;

    switch (actProccess) {
    case 0: {
        float d;
        sceVu0FVECTOR tposP;
        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(1, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            return;
        }
        CalcTargetInfo();

        LockPlayer(1);
        HideCommandTarget(this);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(57);
        }

        m_anmRootL->SetAnm(ccsc, "ANM_ex8natc4", 0);
        m_rootTransparency = 0.0f;
        m_rootAnmStatus = 0;

        sceVu0CopyVector(m_oldPos, pos);

        ccTransPosW2P(tposP, targetPos);
        d = ccGetDirc(tposP, centerPosP);
        Get_Offset_Position(actPos, targetPos, d, 1500.0f, 0.0f);

        actCount = 0;
        actProccess++;

        break;
    }
    case 1: {
        sceVu0FVECTOR tposP;

        moveSpd = 100.0f;
        ccTransPosW2P(tposP, actPos);
        moveDirc = ccGetDirc(posP, tposP);
        dirc[2] = moveDirc;
        if (ccGetDist(posP, tposP) <= 120.0f) {
            moveSpd = 0.0f;
            actCount = 0;
            actProccess++;
        }

        if (!(count & 1)) {
            EntryAfterImage(0);
            if (count == 0) {
                ccSeOn3DNote(57, pos, 55);
            }
        }

        break;
    }
    case 2:
        if (count >= 60) {
            sceVu0FVECTOR tposP;
            float d;
            sceVu0FVECTOR cp;
            sceVu0FVECTOR vp;
            sceVu0CopyVector(pos, actPos);
            ccTransPosW2P(posP, pos);

            ccTransPosW2P(tposP, targetPos);

            d = ccGetDirc(posP, tposP);

            Get_Offset_Position(cp, pos, d, 1000.0f, 50.0f);

            Get_Offset_Position(vp, cp, d, -100.0f, 0.0f);

            bossCam->SetMode(5, 0.0f, 0, 0);

            bossCam->SetFreeCamPosView(cp, vp);

            moveSpd = 0.0f;
            dirc[2] = centerDirc;

            actCount = 0;
            actProccess++;
        }

        break;
    case 3:

        dirc[2] = centerDirc;

        if (anm->frameNow == 1) {
            anm->SetAnm(ccsc, anmTbl[0], 0);
            actProccess++;
        }
        break;
    case 4:

        if (anm->frameNow == 29) {
            ccSeOn(36);
            ccSeOn(56);
            sceVu0FVECTOR d;
            sceVu0FVECTOR v;
            int i;
            ZERO_VECTOR(d);
            d[1] = DEG2RAD(-0x4000);
            effRadiateSomething(pos, d, 45.0f, 4, 4);

            for (i = 0; i < 4; i++) {
                ZERO_VECTOR(v);
                v[2] = 7.853982f * i;
                effSmoke(pos, v, 8.0f, 60, 0x72, 0x200, 0x20);
            }

            ZERO_VECTOR(v);
            v[0] = v[1] = 30.0f;
            v[2] = 50.0f;
            bossCam->QuakeCam(v);
        }
        else if (anm->frameNow == 35) {
            ccSeOnNote(63, 52);
        }

        if (anmStatus) {
            anm->SetAnm(ccsc, anmTbl[1], 0);

            SetupRoot();

            cameraGetPos(m_camPos, camID);
            cameraGetView(m_camView, camID);

            actCount = 0;
            actProccess++;
        }
        break;
    case 5:

        if (!(count & 7)) {
            int index;

            index = EntryRoot();
            if (index != -1) {
                ccSeOn(206);
            }

            if (index == -1) {
                m_rootTransparency = 1.0f;
            }
        }

        if (count >= 15 && count <= 40) {
            sceVu0FVECTOR v;
            sceVu0FVECTOR cp;
            sceVu0FVECTOR vp;
            if (count == 15) {
                bossBlur->SetFunc(boss08BBlurParamCB);
            }
            else if (count == 40) {
                bossBlur->SetFunc(0);

                actCount = 0;
                actProccess++;

                break;
            }

            ZERO_VECTOR(v);
            Get_Offset_Position(v, v, targetDirc, 50.0f, 0.0f);

            sceVu0CopyVector(vp, bossCam->CamView);
            ccTransPosW2P(vp, vp);
            sceVu0AddVector(vp, vp, v);
            ccTransPosP2W(vp, vp);

            sceVu0CopyVector(cp, bossCam->CamPos);
            ccTransPosW2P(cp, cp);
            sceVu0AddVector(cp, cp, v);
            ccTransPosP2W(cp, cp);

            ZERO_VECTOR(actDirc);

            bossCam->SetFreeCamPosView(cp, vp);
        }

        break;
    case 6:
        sceVu0FVECTOR cp;
        sceVu0FVECTOR vp;
        sceVu0FVECTOR v;
        sceVu0FVECTOR cpP;
        sceVu0FVECTOR vpP;
        float d;
        if (count >= 60) {
            if (count == 60) {
                sceVu0CopyVector(cp, bossCam->CamPos);
                Get_Offset_Position(actPos, pos, targetDirc, 800.0f, cp[2]);
                actDirc[2] = targetDirc;

                ccTransPosW2P(cpP, cp);
                ccTransPosW2P(vpP, actPos);
                actDirc[0] = ccGetDist(cpP, vpP);
            }

            sceVu0CopyVector(vp, actPos);

            d = actDirc[2] + 0.017453292f;
            if (d > 3.1415927f) {
                d -= 6.2831855f;
            }
            actDirc[2] = d;
            ZERO_VECTOR(v);
            actDirc[0] += 23.333334f;
            Get_Offset_Position(cp, actPos, d, actDirc[0], 0.0f);

            bossCam->SetFreeCamPosView(cp, vp);
        }

        if (m_rootAnmStatus && count == 90) {
            m_bossEff = ccBossEffRootDrainCreate(targetPos);

            sceVu0CopyVector(m_camPos, bossCam->CamPos);
            sceVu0CopyVector(m_camView, bossCam->CamView);

            actCount = 0;
            actProccess++;
        }

        break;
    case 7: {
        ccBoss08Root* roots;
        int i;
        sceVu0FVECTOR oldcpP;
        sceVu0FVECTOR oldvpP;
        sceVu0FVECTOR v;
        sceVu0FVECTOR cp;
        if (m_bossEff) {
            if (!m_bossEff->m_bEnabled) {
                m_bossEff = 0;
            }

            else if (count >= 45 && count < 96 && count % 5 == 0) {
                if (count == 45) {
                    ccSeOnNote(61, 36);
                }
                condition.drainHP = 100;
                condition.drainSP = 100;
                ccBossSkillDamage(this, targetChar, 57);
                condition.drainHP = 0;
                condition.drainSP = 0;

                if (checkPartyAnnihilation() || compulsionGameOver) {
                    roots = GetRootTbl();

                    for (i = 0; i < 5; i++) {
                        roots[i].OnExit();
                    }
                    goto finish;
                }
            }
        }

        ccTransPosW2P(oldcpP, m_camPos);
        ccTransPosW2P(oldvpP, m_camView);
        d = ccGetDirc(oldvpP, oldcpP);
        ZERO_VECTOR(v);
        Get_Offset_Position(v, v, d, 3.3333333f, 0.0f);
        sceVu0CopyVector(cp, bossCam->CamPos);
        ccTransPosW2P(cp, cp);

        cp[2] += 1.6666666f;
        ccTransPosP2W(cp, cp);
        if (bossCam->ResetFlg == 5) {
            sceVu0CopyVector(bossCam->CamPos, cp);
        }

        if (!m_bossEff) {
            ccBoss08Root* roots;
            float t;
            int i;
            sceVu0FVECTOR cp;
            sceVu0FVECTOR vp;
            roots = GetRootTbl();

            for (i = 0; i < 5; i++) {
                t = roots[i].GetTransparency();
                t -= 0.033333335f;
                if (t <= 0.0f) {
                    t = 0.0f;
                    roots[i].OnExit();
                }
                roots[i].transparency = t;
                roots[i].setTransparency = t;
            }

            t = m_rootTransparency;
            t -= 0.033333335f;
            if (t <= 0.0f) {
                t = 0.0f;
            }
            if (t > 0.0f) {
                actCount = 0;
            }

            if (t == 0.0f && count == 45) {
                actCount = 0;
                actProccess++;

                Get_Offset_Position(cp, pos, targetDirc, 1200.0f, 70.0f);
                Get_Offset_Position(vp, pos, targetDirc, 0.0f, 200.0f);

                bossCam->SetFreeCamPosView(cp, vp);
            }
            m_rootTransparency = t;
        }
        break;
    }
    case 8:
        if (count == 30) {
            anm->SetAnm(ccsc, anmTbl[2], 0);
            ccSeOnNote(63, 52);
        }

        if (anmStatus) {
        finish:

            UnlockPlayer();
            ShowCommandTarget(this);
            bossCam->SetMode(6, 0.0f, 0, 0);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }

            ChangeNextPattern();
        }
        break;
    }

    if (m_rootTransparency > 0.0f) {
        m_rootAnmStatus = m_anmRootL->AnimateForward();
        m_anmRootL->SetTransMatrix(targetPos);
        m_anmRootL->localtp = m_rootTransparency;
        m_anmRootL->Draw();
        if (m_anmRootL->frameNow == 2) {
            ccSeOn(206);
        }
    }
}

// Spaces the roots toward the target with random side offsets
void ccBoss08_b::SetupRoot()
{
    sceVu0FVECTOR tposP;
    float dist;
    sceVu0FMATRIX mat;
    sceVu0FMATRIX mat2;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR rndOffset;
    sceVu0FVECTOR rp;
    ccBoss08Root* roots;
    int i;
    ccTransPosW2P(tposP, targetPos);
    dist = ccGetDist(posP, tposP);

    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0RotMatrixZ(mat, mat, targetDirc);

    sceVu0RotMatrixZ(mat2, mat, -1.5707964f);

    roots = GetRootTbl();
    for (i = 0; i < 5; i++) {
        ZERO_VECTOR(offset);
        offset[0] = dist * (i + 1) / 6.0f;
        sceVu0ApplyMatrix(offset, mat, offset);

        ZERO_VECTOR(rndOffset);
        rndOffset[0] = ccRandF(100.0f);
        sceVu0ApplyMatrix(rndOffset, mat2, rndOffset);
        sceVu0AddVector(offset, offset, rndOffset);

        sceVu0AddVector(rp, posP, offset);
        ccTransPosP2W(rp, rp);

        sceVu0CopyVector(roots[i].pos, rp);
        sceVu0CopyVector(roots[i].dirc, dirc);
    }
}

// Revives the first exited root; returns its index or -1
int ccBoss08_b::EntryRoot()
{
    ccBoss08Root* roots = GetRootTbl();
    int index = -1;

    for (int i = 0; i < 5; i++) {
        if (roots[i].CheckExit()) {
            index = i;
            break;
        }
    }

    if (index == -1) {
        return -1;
    }

    roots[index].Order(3);

    return index;
}

ccBoss08Root::ccBoss08Root()
{
    SetBaseParam(ccGetBossParam(8), &param);

    if (ccRand() & 1) {
        actAnmTbl = boss08RootAnmTblA;
    }
    else {
        actAnmTbl = boss08RootAnmTblB;
    }

    ccsc = ccStream::GetCCSAdrs("x81");
    anm = new ccAnm;
    anm->frameSpd = 0x200;

    OffBodyHit();
    OnDraw();
    OnExit();
    m_quakeTime = 0;
}

ccBoss08Root::~ccBoss08Root()
{
    delete anm;
    anm = 0;
}

void ccBoss08Root::Order(int order)
{
    setTransparency = transparency = 1.0f;
    OffExit();
    ChangeAction(order, 3, 4);
}

void ccBoss08Root::Think()
{
    switch (actNum) {
    case 3:
        if (anmStatus) {
            sceVu0FVECTOR d;
            m_quakeTime = 30;

            ClearVector(d);
            d[1] = DEG2RAD(-0x4000);
            effRadiateSomething(pos, d, 45.0f, 4, 4);

            ChangeAction(0, 3, 4);
        }

        break;
    case 14: {
        float t;

        t = GetTransparency();
        t -= 0.06666667f;
        if (t <= 0.0f) {
            t = 0.0f;
            OnExit();
        }
        SetTransparencyOf(this, t);
        break;
    }
    }
}

#include "pc_text.h"
#include "source/boss08_b_registry.inc"
