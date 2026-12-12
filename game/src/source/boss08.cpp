#include "cchalt.h"
#include "libvu0.h"
#include "math.h"
#include "stdlib.h"
#include "source/eventarea.h"
#include "source/boss.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/menuwin.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/skillparam.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libhit.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "source/areab0.h"
#include "source/effect2.h"
#include "source/bosseff.h"
#include <iterator>

inline void SetForbidChatExcept(short f, ccMenuCtrl* m)
{
    m->forbidChatExcept = f;
}

inline void SetCursolOff(short f, ccMenuCtrl* m)
{
    m->cursolOff = f;
}

// Decrements *t; true when it hits zero
inline int TimeUp(int* t)
{
    if (*t && --*t <= 0) {
        *t = 0;
        return 1;
    }

    return 0;
}

inline void Bezier3(float* out, float* a, float* b, float* c, float* d, float t)
{
    float T = 1.0f - t;
    float b0 = T * (T * T);
    float b1 = t * (3.0f * T * T);
    float b2 = t * (3.0f * T * t);
    float b3 = t * (t * t);

    out[0] = a[0] * b0 + b[0] * b1 + c[0] * b2 + d[0] * b3;
    out[1] = a[1] * b0 + b[1] * b1 + c[1] * b2 + d[1] * b3;
    out[2] = a[2] * b0 + b[2] * b1 + c[2] * b2 + d[2] * b3;
    out[3] = 1.0f;
}

// mmo-server (milestone 7f): a copy of the Corbenik the server runs (boss.cpp PC_BossFollows)
// makes no decisions: the server's actions come through ChangeAction, its place through
// net_enemies.cpp, its target through kBossHint 1 and its seeds through kBossLeaf
// (PC_Boss08Leaf: launched as the server's, burst, broken). It casts nothing itself (the
// server's spells come as kBossSkill) and its and its seeds' hits here don't land (the
// server's do). Dying, it plays its scene and goes on to its second stage itself
// (boss08_b.cpp), taking no action from the server until then.
bool PC_BossFollows(ccBoss* b);
static int s_pcLaunch;   // a seed launched as the server's (PC_Boss08Leaf), its r[1], r[2]
static float s_pcR[2];
class ccBoss08;
static ccBoss08* s_stageA; // (the first stage's boss while it lives: the thread's param[1] then)
class ccJumpData {
public:
    /* 0x00 */ sceVu0FVECTOR sp;
    /* 0x10 */ sceVu0FVECTOR ep;
    /* 0x20 */ sceVu0FVECTOR cp;
    /* 0x30 */ float time;
}; /* size 0x40 */

class ccBoss08Seed : public ccBoss {
public:
    /* 0x29350 */ ccParticleGenerator* m_gpCharge;
    /* 0x29360 */ ENTRYAFTERIMAGE_T m_eai;
    /* 0x293B0 */ ccIBossEff* m_effFlush;
    /* 0x293B4 */ int m_expCount;
    /* 0x293B8 */ int m_blinkTime;
    /* 0x293BC */ unsigned short m_rotSpeed[4];
    /* 0x293C4 */ int m_rangeOutFlag;
    /* 0x293C8 */ int m_explodeFlag;

    ccBoss08Seed();
    inline void OnExit();
    void Affect();
    void Think();
    void Order(int on);
    void PreDrawAnm();
    void Main();
    void OnThinkFly();
    ~ccBoss08Seed();
    void OnThinkCountDown();
    void OnThinkFire();
    void OnThinkDead();
    void RedrawThinkEff()
    {
        if (PcThinkDrawn()) {
            DrawCountDown();
        }
    }
    // The seconds left, over the seed.
    void DrawCountDown()
    {
        sceVu0FVECTOR p;
        sceVu0FVECTOR offset;
        sceVu0IVECTOR fp;
        ZERO_VECTOR(offset);
        sceVu0CopyVector(p, pos);
        offset[2] += 100.0f;
        if (ccCalcTagPos(p, fp, offset)) {
            font->SetType(1);
            font->SetColor(7);
            font->SetPos(fp[0], fp[1]);
            font->ctrl |= 0x10;
            font->MakeSignedNum(2, (slong)((m_expCount + 29) / 30.0f));
        }
    }
}; /* size 0x293d0 */

class ccBoss08 : public ccBoss {
public:
    /* 0x29350 */ ccBoss08Seed m_seedTbl[8];
    /* 0x1731D0 */ ccIBossEff* m_effFlash;
    /* 0x1731D4 */ ccIBossEff* m_bossEff;
    /* 0x1731D8 */ int m_stageEff;
    /* 0x1731DC */ float m_scale;
    /* 0x1731E0 */ int m_vibeType;
    /* 0x1731E4 */ int m_dmgCount;
    /* 0x1731E8 */ int m_vibeChanged;
    /* 0x1731F0 */ sceVu0FVECTOR m_vibeOffset;
    /* 0x173200 */ int m_preFlash;
    /* 0x173204 */ unsigned int m_blendColor;
    /* 0x173208 */ float m_blinkTime;
    /* 0x17320C */ float m_baseBlend;
    /* 0x173210 */ float m_blendSpd;
    /* 0x173214 */ float m_blend;
    /* 0x173218 */ int m_blinkStatus;
    /* 0x17321C */ float m_blinkInterval;
    /* 0x173220 */ int m_blinkCount;
    /* 0x173230 */ sceVu0FVECTOR m_prevPressPos;
    /* 0x173240 */ sceVu0FVECTOR m_returnPos;
    /* 0x173250 */ int m_returnFlag;
    /* 0x173254 */ int m_returnIgnore;
    /* 0x173258 */ float m_splineTime;
    /* 0x173260 */ ccJumpData m_jumpData;
    /* 0x1732A0 */ int m_actPattern;
    /* 0x1732A4 */ int m_patCount;
    /* 0x1732A8 */ int m_patMode;
    /* 0x1732AC */ int m_deadFlag;
    /* 0x1732B0 */ int m_pauseCntDownFlag;
    /* 0x1732B4 */ int m_entrySeedNum;

    ccBoss08();
    void Affect();
    void Think();
    void PreDrawAnm();
    void Slave();
    void ChangeAction(short n, short forbid, int af);
    int ExecPatternIndex(int* _patTbl, int _index);
    void ChangeNextPattern();
    void SendMessage(ccBoss08Seed* seed, int msg);
    void Main();
    void SetPatternMode(int m);
    void SetEntrySeedNum(int n);
    void OnMagicCamera(float* vp, float* d, float* offset, int id);
    void OnThinkNeutral();
    ~ccBoss08();
    void OnThinkDmg();
    static void WaveFuncCB(ccAnm* anm, float* pos);
    void OnThinkWave();
    void OnThinkEscape();
    void OnThinkSeed();
    void OnThinkFlash();
    void OnThinkPollen();
    void OnThinkBodyPress();
    void OnThinkDie();
    void OnThinkMagic();
    void _ChangeVibeType(int type);
    void _BeginBlink(int count, unsigned int color);
    void _InitPress();

    void EntrySeedCmndTarget()
    {
        ccBoss08Seed* seed = m_seedTbl;
        int i;

        for (i = 0; i < 8; i++) {
            if (!seed->CheckExit()) {
                seed->EntryCmndTarget();
            }

            seed++;
        }
    }

    void EraseSeedCmndTarget()
    {
        ccBoss08Seed* seed = m_seedTbl;
        int i;

        for (i = 0; i < 8; i++) {
            if (!seed->CheckExit()) {
                seed->EraseCmndTarget();
            }

            seed++;
        }
    }

    void ShotSeed(int num)
    {
        ccBoss08Seed* tbl = m_seedTbl;
        int n;
        int i;

        for (n = 0; n < num; n++) {
            for (i = 0; i < 8; i++) {
                ccBoss08Seed* s = &tbl[i];

                if (s->CheckExit()) {
                    s->Order(3);
                    break;
                }
            }
        }
    }

    static ccBoss08* cmn_thisPtr;
    ccBoss08Seed* GetSeedTbl();
}; /* size 0x1732c0 */

// Along rotation r at speed v, with random spin
inline void LaunchSeed(ccBoss08Seed* s, float* r, float v)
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

// Jumps 1000 units along d, peaking 1000 up
inline void BeginJump(ccJumpData* j, float* pos, float d)
{
    sceVu0FVECTOR p;

    sceVu0CopyVector(j->sp, pos);
    ccTransPosW2P(p, pos);
    p[0] += 1000.0f * cosf(d);
    p[1] += 1000.0f * sinf(d);
    ccTransPosP2W(j->ep, p);
    ccTransPosW2P(p, pos);
    p[0] += 500.0f * cosf(d);
    p[1] += 500.0f * sinf(d);
    ccTransPosP2W(j->cp, p);
    j->cp[2] += 1000.0f;
    j->time = 0.0f;
}

inline void SwingCamera(float* cp, float r)
{
    sceVu0FVECTOR v;
    sceVu0FMATRIX m;
    sceVu0FVECTOR cpP;

    ZERO_VECTOR(v);
    v[0] = 10.0f;
    v[2] = 0.0f;
    sceVu0UnitMatrix(m);
    sceVu0RotMatrixZ(m, m, -1.5707964f);
    sceVu0RotMatrixZ(m, m, r);
    sceVu0ApplyMatrix(v, m, v);
    ccTransPosW2P(cpP, cp);
    sceVu0AddVector(cp, cpP, v);
    ccTransPosP2W(cp, cp);
}

// Command-target registration for the boss and its live seeds together
static inline void HideCommandTargets(ccBoss08* bs)
{
    bs->EraseCmndTarget();
    bs->EraseSeedCmndTarget();
    if (ccMenu) {
        ccMenu->cursolOff = 1;
    }
}

static inline void ShowCommandTargets(ccBoss08* bs)
{
    bs->EntryCmndTarget();
    bs->EntrySeedCmndTarget();
    if (ccMenu) {
        ccMenu->cursolOff = 0;
    }
}

ccBoss08* ccBoss08::cmn_thisPtr;

static const char* boss08AnmTbl[22] = { "ANM_ex8nut1", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "ANM_ex8aatc0" };

static const char* boss08SeedAnmTbl[19] = { "ANM_ex8aseed", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

static int boss08ActNormalTbl[15] = { 2, 60, 3, 15, 8, 2, 150, 14, 2, 150, 1, 15, 8, 3, -1 };

void ccThBoss08b_Main(ccTscb* tscb);
void ccThBoss08c_Main(ccTscb* tscb);

static void ccThBoss08Delete(void* bs)
{
    delete (ccBoss08*)bs;
}

void ccThBoss08(ccTscb* tscb)
{
    ccBoss08* bs;
    tscb->name = "Boss08";

    // Event status 55 resumes at the last stage.
    if (saveData->eventStatus[55] != 1) {
        bs = new ccBoss08;

        SetDeleteFunc(tscb, ccThBoss08Delete, bs);

        tscb->SetParam(1, bs);
        do {
            tscb->Breath(1);

            bs->Main();
        } while (!bs->CheckExit());

        ccMenu->SetMenuForbid(0);
        SetForbidChatExcept(0, ccMenu);
        SetCursolOff(0, ccMenu);

        scFadeDef->EntryFlash(30, 0x80E0FFFF);

        delete bs;
        // (no boss until the second stage's is made: its constructor's own ChangeAction mustn't
        // pass for the server's copy, which a new boss at the old one's address would)
        tscb->param[1] = 0;

        ccThBoss08b_Main(tscb);

        ccMenu->SetMenuForbid(0);
        ccMenu->forbidChatExcept = 0;
        ccMenu->cursolOff = 0;
    }
    else {
        ccThBoss08c_Main(tscb);
    }

    tscb->param[0] = 1;
    for (;;) {
        tscb->Breath(1);
    }
}

inline ccBoss08Seed* ccBoss08::GetSeedTbl()
{
    return m_seedTbl;
}

ccBoss08::ccBoss08()
{
    ccBoss08Seed* s;
    SetBaseParam(ccGetBossParam(7), &param);

    actAnmTbl = boss08AnmTbl;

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

    anm = new ccAnm;

    ChangeAction(0, 0, 4);

    ccEntryCmnd(this);

    InitCenterPos();
    InitAfterImage(anm, 30);
    InitBossEffect(128);
    InitStageEffect();

    m_scale = 1.0f;
    m_dmgCount = 0;
    m_preFlash = 0;
    m_effFlash = 0;
    ZERO_VECTOR(m_vibeOffset);
    _ChangeVibeType(0);
    m_blinkStatus = 0;
    m_pauseCntDownFlag = 0;
    m_deadFlag = 0;
    m_entrySeedNum = 1;
    cmn_thisPtr = this;
    s_stageA = this;

    SetPatternMode(0);

    s = GetSeedTbl();
    for (int i = 0; i < 8; i++) {
        s->SetMaster(this, i);
        s++;
    }
}

ccBoss08::~ccBoss08()
{
    if (s_stageA == this) {
        s_stageA = 0;
    }
    delete anm;
}

void ccBoss08::Main()
{
    ccBoss::Main();
    if (PC_IsFixedTick()) {
        condition.hold = 0;
    }
}

void ccBoss08::Slave()
{
    ccBoss08Seed* s = m_seedTbl;
    int num = 8;

    while (num--) {
        if (!s->CheckExit()) {
            s->Main();
        }
        s++;
    }
}

void ccBoss08::Affect()
{
    signed short hp;
    signed short mhp;
    signed short p0;
    ccBoss08Seed* s;
    int i;
    if (actForbid != 2) {
        if (!lockPlayer) {
            hp = HP;
            mhp = MaxHPOf(this);
            p0 = GetAffectParam(0);

            switch (affectType) {
            case 1:
            case 3:

                if (!checkPartyAnnihilation() && !compulsionGameOver) {
                    ccEntryFlyFontNew(2, p0, pos, this, 1.0f, 1.0f);

                    if (p0 >= 0) {
                        ccSeOn3D(195, pos);

                        ccHitMarkDisp(this, GetAffectPerson());

                        hp -= p0;

                        if (hp <= 0) {
                            hp = 0;

                            m_pauseCntDownFlag = 1;

                            s = m_seedTbl;
                            for (i = 0; i < 8; i++) {
                                if (!s->CheckExit()) {
                                    s->ChangeAction(14, 2, 4);
                                }
                                s++;
                            }

                            moveSpd = 0.0f;
                            ZERO_VECTOR(moveVector);

                            ChangeAction(14, 2, 4);
                        }
                        else {
                            if (!m_preFlash) {
                                m_dmgCount++;
                            }

                            if (affectType == 1) {
                                ChangeAction((ccSys->count & 1) ? (unsigned char)1 : (unsigned char)2, 0, 4);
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
}

void ccBoss08::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;
    case 1:
    case 2:

        OnThinkDmg();
        break;
    case 3:

        OnThinkFlash();
        break;
    case 4:

        OnThinkPollen();
        break;
    case 5:

        OnThinkBodyPress();
        break;
    case 6:

        OnThinkWave();
        break;
    case 14:

        OnThinkDie();
        break;
    case 20:

        OnThinkMagic();
        break;
    case 16:

        OnThinkEscape();
        break;
    case 21:

        OnThinkSeed();
        break;
    default:

        ChangeAction(0, 1, 4);
        break;
    }
}

void ccBoss08::PreDrawAnm()
{
    int blink, change;
    sceVu0FVECTOR p, s;
    float dt = PC_DtScale();
    float ms = 0.0f;
    anmStatus = anm->AnimateForward();

    blink = m_blinkStatus;
    if (blink) {
        ccDrawEnv::active->SetFogBlend(m_blend, m_blendColor);

        change = 0;

        m_blend += m_blendSpd * dt;
        if (m_blend > 100.0f) {
            change = 1;
            m_blend = 100.0f;
            m_blendSpd = -1.0f * (100.0f - m_baseBlend) / m_blinkInterval;
        }
        if (m_blend < m_baseBlend) {
            change = 1;
            m_blend = m_baseBlend;
            m_blendSpd = (100.0f - m_baseBlend) / m_blinkInterval;
        }

        if (change) {
            m_blinkInterval = 30.0f * m_blinkCount / m_blinkTime;
        }
        if (PC_IsFixedTick()) {
            blink = --m_blinkCount;
            if (blink < 0) {
                m_blinkCount = 0;
            }
        }
        m_baseBlend += (80.0f / m_blinkTime) * dt;
        if (m_baseBlend > 80.0f) {
            m_baseBlend = 80.0f;
            m_blinkStatus = 0;
        }
    }

    if (m_vibeChanged) {
        m_scale += 0.016666668f * dt;
        switch (m_vibeType) {
        case 0:
            ms = 1.0f;
            m_vibeChanged = 0;
            break;
        case 1:
            ms = 1.5f;
            break;
        case 2:
            ms = 2.0f;
            break;
        case 3:
            ms = 2.5f;
            break;
        default:
            ccHalt();
        }
        if (m_scale > ms) {
            m_scale = ms;
            m_vibeChanged = 0;
        }
    }

    sceVu0AddVector(p, m_vibeOffset, pos);
    if (m_scale > 1.0f) {
        p[2] -= 100.0f * m_scale;
    }

    s[0] = s[1] = s[2] = m_scale;
    s[3] = 1.0f;

    anm->SetMatrix_PosRotZYXScale(p, dirc, s);
}

void ccBoss08::SendMessage(ccBoss08Seed* seedPtr, int msg)
{
    ccBoss08Seed* s;
    sceVu0FVECTOR posP;
    sceVu0FVECTOR tposP;
    float targetRange;
    int i;
    switch (msg) {
    case 0:

        s = m_seedTbl;

        targetRange = ccGetBossSkillParam(31)->targetRange;

        sceVu0CopyVector(posP, seedPtr->posP);

        for (i = 0; i < 8; i++) {
            if (s != seedPtr) {
                sceVu0CopyVector(tposP, s->posP);

                if (ccGetDist(posP, tposP) <= targetRange && !s->m_explodeFlag) {
                    s->Order(5);
                }
            }
            s++;
        }
        break;
    }
}

inline void ccBoss08::SetEntrySeedNum(int n)
{
    m_entrySeedNum = n;
}

int ccBoss08::ExecPatternIndex(int* _patTbl, int _index)
{
    int index;
    int pattern;
    index = _index;
    pattern = _patTbl[index++]; // Otherwise unused

    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

    if (pattern == -1) {
        pattern = _patTbl[0];
        index = 1;
    }

    patNum = pattern;

    switch (pattern) {
    case 15:
        SetEntrySeedNum(_patTbl[index++]);
        ChangeAction(21, 3, 4);
        break;
    case 14:

        m_pauseCntDownFlag = 1;

        ChangeAction(20, 3, 4);
        break;
    case 1:

        ChangeAction(6, 3, 4);
        break;
    default:

        index = ccBoss::ExecPatternIndex(_patTbl, _index);
        break;
    }

    return index;
}

void ccBoss08::SetPatternMode(int mode)
{
    int* tbl = 0;

    switch (mode) {
    case 0:
        tbl = boss08ActNormalTbl;
        break;
    }

    SetPatternTbl(tbl);
    m_patMode = mode;

    patIndex = ExecPatternIndex(tbl, 0);
}

inline void ccBoss08::OnMagicCamera(float* vp, float* d, float* offset, int id)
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
        changeCamera(2);
        cameraSetPos(cp, 2);
        cameraSetView(vp, 2);
        activeCamPtr->type = 3;
    }
    else if (bossCam && id == 2) {
        bossCam->SetMode(5, 0.0f, 0, 0);
        bossCam->SetFreeCamPosView(cp, vp);
    }
}

void ccBoss08::OnThinkNeutral()
{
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

    if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
    targetChar = SelectTarget(0, 999999.0f);
    if (ccCheckTarget(targetChar)) {
        CalcTargetInfo();

        ChangeNextPattern();
    }
}

inline void ccBoss08::ChangeNextPattern()
{
    m_pauseCntDownFlag = 0;

    ccBoss::ChangeNextPattern();
}

void ccBoss08::OnThinkDmg()
{
    ChangeAction(0, 0, 0);
}

static void _calcJumpPos(float* pos, ccJumpData* d)
{
    float t;
    sceVu0FVECTOR b;
    float T;
    float TT;
    float tt;
    sceVu0FMATRIX m;
    t = d->time;

    T = 1.0f - t;
    TT = T * T;
    tt = t * t;

    b[0] = TT * T;
    b[1] = 3.0f * TT * t;
    b[2] = 3.0f * T * tt;
    b[3] = t * tt;

    ccTransPosW2P(m[0], d->sp);
    ccTransPosW2P(m[1], d->cp);
    ccTransPosW2P(m[2], d->cp);
    ccTransPosW2P(m[3], d->ep);

    sceVu0ApplyMatrix(pos, m, b);

    ccTransPosP2W(pos, pos);
    pos[3] = 1.0f;
}

void ccBoss08::WaveFuncCB(ccAnm* anm, float* pos)
{
    ccBossCam* cam;
    sceVu0FVECTOR v;
    if (anm->frameNow == 8) {
        ccBossSkillDamage(cmn_thisPtr, pos, 27);

        cam = ccIBossEff::cmn_bossCam;
        if (cam) {
            v[0] = 35.0f;
            v[1] = 25.0f;
            v[2] = 50.0f;
            v[3] = 1.0f;
            cam->QuakeCam(v);
        }
    }
}

void ccBoss08::OnThinkWave()
{
    ccParticleGenerator* gp;
    ccParticleGenerator* gp2;

    dirc[2] = moveDirc;

    switch (actProccess) {
    case 0:
        // A magic-square charge before the first jump
        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            return;
        }
        CalcTargetInfo();

        ccSeOn3D(228, pos);
        gp = new ccParticleGenerator(&MagicSquareGenerator[7], &MagicSquareForceField[10], &MagicSquareForceField[1], 0, 0);
        gp2 = new ccParticleGenerator(&MagicSquareGenerator[0], &MagicSquareForceField[0], &MagicSquareForceField[12], 0, 0);
        if (gp) {
            gp->distSW = 0;
            sceVu0CopyVector(gp->pos, pos);
            startParticleGenerator(gp);
        }
        if (gp2) {
            gp2->distSW = 0;
            sceVu0CopyVector(gp2->pos, pos);
            startParticleGenerator(gp2);
        }

        EraseCmndTarget();
        actCount = 0;
        actProccess++;
        break;
    case 1:
        if (actCount++ >= 60) {
            if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
            targetChar = SelectTarget(0, 999999.0f);
            if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
                ExecPattern(2, -1, 0, 0);
                return;
            }
            CalcTargetInfo();

            EraseCmndTarget();
            {
                float d = 2.0943952f + centerDirc;
                if (d > 3.1415927f) {
                    d -= 6.2831855f;
                }
                moveDirc = d;
                BeginJump(&m_jumpData, pos, d);
            }
            ccSeOn3D(223, pos);

            actCount = 0;
            actProccess++;
        }
        break;
    case 2:
    case 3:
    case 4:
        if (m_jumpData.time >= 0.48f && m_jumpData.time <= 0.52f) {
            ccSeOn3D(224, pos);
        }

        m_jumpData.time += 0.04f;
        if (m_jumpData.time >= 1.0f) {
            float d = 2.0943952f + moveDirc;
            if (d > 3.1415927f) {
                d -= 6.2831855f;
            }
            moveDirc = d;
            BeginJump(&m_jumpData, pos, d);

            ccBossEffWaveShockCreate(pos, dirc, 1.0f);
            ccBossEffWaveCreate(pos, WaveFuncCB);

            actProccess++;
        }

        _calcJumpPos(pos, &m_jumpData);
        break;
    case 5:
        EntryCmndTarget();
        ChangeNextPattern();
        break;
    }
}

void ccBoss08::OnThinkEscape()
{
    int cnt;
    float d;
    float md;
    cnt = actCount++;

    moveSpd = 20.0f;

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

        if (cnt == 90) {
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

void ccBoss08::OnThinkSeed()
{
    int count;
    ccParticleGenerator* gp;
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    sceVu0FVECTOR p;
    if (anm->frameNow == 25) {
        ccSeOn3DNote(51, pos, 55);
    }
    else if (anm->frameNow == 50) {
        ccSeOn3D(61, pos);
        ccSeOn3DNote(35, pos, 65);
        ccSeOn3D(256, pos);
    }

    if (anm->frameNow >= 50) {
        count = actCount++;

        if (count & 1) {
            if (!PC_BossFollows(this)) // (the server's seeds: PC_Boss08Leaf)
            ShotSeed(1);

            if (actProccess == 0) {
                gen = g_seedShotSmokeGen;
                ff = g_seedShotSmokeFF;

                sceVu0CopyVector(p, pos);
                p[2] += 500.0f;

                gp = new ccParticleGenerator(gen, &ff[0], &ff[1], 0, 0);
                if (gp) {
                    sceVu0CopyVector(gp->pos, p);
                    gp->distSW = 0;
                    startParticleGenerator(gp);
                }
            }

            actProccess++;
        }

        if (actProccess >= 3 && anmStatus) {
            ChangeNextPattern();
            return;
        }
    }
}

void ccBoss08::OnThinkFlash()
{
    sceVu0FVECTOR gp;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR p;
    sceVu0FVECTOR rp;
    sceVu0FVECTOR fp;
    int id;
    int i;
    ccChar* ch;
    sceVu0FVECTOR tposP;
    switch (actProccess) {
    case 0:

        if (stop || condition.hold) {
            return;
        }

        gp[0] = 5.0f;
        gp[1] = 1.0f;
        gp[2] = 500.0f;
        gp[3] = 0.0f;

        vp[0] = 10.0f;
        vp[1] = 0.5f;
        vp[2] = 100.0f;
        vp[3] = 1.0f;

        rp[0] = 100.0f;
        rp[1] = 20.0f;
        rp[2] = 500.0f;
        rp[3] = 0.5f;

        fp[0] = 15.0f;
        fp[1] = 30.0f;
        fp[2] = 15.0f;
        fp[3] = 1.0f;

        sceVu0CopyVector(p, pos);

        id = ccBossEffEnergyGrowCreate(p, gp, vp, rp, fp, -1, 139);
        m_effFlash = ccGetBossEffAdrs(id);

        LockPlayer(0);
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 30000);

        _BeginBlink(300, 0xFFFFFF);

        ccDeleteCmnd(this);

        actProccess++;

        break;
    case 1:

        if (!m_blinkStatus) {
            m_effFlash->m_bEnabled = 0;
            UnlockPlayer();
            EndStageEffect(m_stageEff, 0x64000000, 15);
            ccBossEffFinalPhotonFlashCreate(pos);
            scFadeDef->EntryFlash3(30, 15, 15, 0x80E0FFFF);

            for (i = 0; i < 3; i++) {
                ch = ccPartyManager.GetMemberChar(i);
                if (ch) {
                    sceVu0CopyVector(tposP, ch->posP);
                    if (ccGetDist(posP, tposP) < 500.0f) {
                        ch->EntryAffect(this, 1, 0, 0, 0);
                    }
                }
            }

            ShowCommandTargets(this);
            _ChangeVibeType(0);
            ChangeAction(0, 1, 4);
        }
        break;
    }
}

void ccBoss08::OnThinkPollen()
{
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR sp;

    sceVu0CopyVector(tpos, targetPos);

    switch (actProccess) {
    case 0:
        sceVu0CopyVector(sp, pos);

        sp[2] = 500.0f;

        ccBossEffPollenCreate(sp);

        actProccess++;

        break;
    case 1:

        if (actCount++ == 30) {
            if (ccCheckTarget(targetChar)) {
                ccSkillRequest(this, targetChar, 157);
            }
            ChangeAction(0, 1, 4);
        }
        break;
    }
}

void ccBoss08::OnThinkBodyPress()
{
    sceVu0FVECTOR tpos;
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR param;
    sceVu0FVECTOR p1;
    sceVu0FVECTOR p2;

    ZERO_VECTOR(offset);
    sceVu0UnitMatrix(mat);

    sceVu0CopyVector(tpos, targetPos);

    if (ccCheckTarget(targetChar)) {
        targetChar->EntryAffect(this, 5, 30000, 0, 0);
    }
    switch (actProccess) {
    case 0:
        if (anmStatus || anm->frameNow == 0) {
            _InitPress();

            moveSpd = 0.0f;
            ZERO_VECTOR(moveVector);

            actProccess++;
        }
        break;

    case 1:
        if (targetDist < 50.0f) {
            if (ccCheckTarget(targetChar)) {
                targetChar->EntryAffect(this, 1, 0, 0, 0);
            }
            sceVu0CopyVector(pos, tpos);

            param[0] = 1.0f;
            param[1] = 0.3f;
            param[2] = 20.0f;
            ccBossEffAutoSamonRingCreate(tpos, dirc, param, 203);

            break;
        }

        sceVu0CopyVector(p1, m_prevPressPos);
        sceVu0CopyVector(p2, tpos);
        p1[2] += 500.0f;
        p2[2] += 500.0f;
        Bezier3(pos, m_prevPressPos, p1, p2, tpos, m_splineTime);

        ccTransPosW2P(posP, pos);
        CalcTargetInfo();

        m_splineTime += 0.03f;
        break;
    }
}

void ccBoss08::OnThinkDie()
{
    sceVu0FVECTOR p;
    sceVu0FVECTOR d;
    sceVu0FVECTOR offset;
    int count;
    sceVu0FVECTOR cp;
    switch (actProccess) {
    case 0:

        HideCommandTargets(this);
        LockPlayer(0);

        m_bossEff = ccGetBossEffAdrs(ccBossEffDeadCreate(pos, 0, 0));

        dirc[2] = centerDirc;
        sceVu0CopyVector(p, pos);
        sceVu0CopyVector(d, dirc);
        ZERO_VECTOR(offset);
        offset[0] = 2000.0f;
        offset[2] = 50.0f;
        p[2] = 200.0f;
        OnMagicCamera(p, d, offset, 3);

        m_pauseCntDownFlag = 1;

        m_stageEff = -1;

        actProccess++;

        break;
    case 1:

        count = actCount++;

        if (count >= 60) {
            cameraGetPos(cp, camID);
            SwingCamera(cp, centerDirc);
            cameraSetPos(cp, camID);
        }

        if (count == 150) {
            m_stageEff = scFadeDef->EntryFlash3(100, 20, 1, 0x80FFFFFF);
            SetPanelStatus(3, ccMenu);
            ccDeleteCmnd(this);
        }

        if (m_bossEff && !m_bossEff->m_bEnabled) {
            m_bossEff = 0;
        }

        if (count >= 250) {
            ccMenu->RequestStreamMenu(106, 1 << 9);

            OffDraw();

            actProccess++;
        }

        break;
    case 2:

        if (ccMenu->CheckMenuType() == -1) {
            OnExit();

            ccDeleteCmnd(this);

            changeCamera(1);
        }
        break;
    }
}

void ccBoss08::OnThinkMagic()
{
    int count;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR tposP;
    float d;
    count = actCount++;

    switch (actProccess) {
    case 0:

        if (!PC_BossFollows(this)) // (the server's target: kBossHint 1)
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            return;
        }
        CalcTargetInfo();

        HideCommandTargets(this);
        LockPlayer(1);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaModeSkill(252);
        }

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 3000);

        ccTransPosW2P(tposP, targetPos);

        sceVu0CopyVector(vp, targetPos);
        vp[2] += 100.0f;

        d = ccGetDirc(tposP, centerPosP);

        Get_Offset_Position(cp, targetPos, d, 2500.0f, 500.0f);

        changeCamera(2);
        cameraSetPos(cp, camID);
        cameraSetView(vp, camID);

        actCount = 0;
        actProccess++;

        break;
    case 1:

        if (count == 60) {
            if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
            ccItemSkillRequest(this, targetChar, 252, 0);

            actCount = 0;
            actProccess++;
        }

        break;
    case 2:

        if (count == 160) {
            EndStageEffect(m_stageEff, 0x64000000, 15);

            actCount = 0;
            actProccess++;
        }

        if (count >= 95) {
            sceVu0FVECTOR cp;
            switch (count) {
            case 95:
            case 115:
            case 135:
            case 155:

                ZERO_VECTOR(actPos);
                actPos[2] = ccRandF(100.0f, 50.0f);
                break;
            }

            cameraGetView(cp, camID);
            sceVu0AddVector(cp, cp, actPos);
            cameraSetView(cp, camID);

            actPos[2] *= -0.9f;
            if (fabs(actPos[2]) < 10.0) {
                actPos[2] = 0.0f;
            }
        }

        break;
    case 3:

        if (count == 15) {
            UnlockPlayer();
            ShowCommandTargets(this);

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();

            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            changeCamera(1);

            ChangeNextPattern();

            actProccess++;
        }
        break;
    }
}

void ccBoss08::_ChangeVibeType(int n)
{
    m_vibeType = n;
    m_vibeChanged = 1;
    m_preFlash = 0;

    if (n == 4) {
        m_vibeChanged = 0;
        m_preFlash = 1;
        ChangeAction(3, 3, 4);
    }
}

void ccBoss08::_BeginBlink(int time, unsigned int color)
{
    m_blinkCount = time;
    m_blinkTime = time;
    m_baseBlend = 0.0f;
    m_blendColor = color;
    m_blendSpd = 2.6666667f;
    m_blinkInterval = 30.0f;
    m_blinkStatus = 1;
    m_blend = 0.0f;
}

void ccBoss08::_InitPress()
{
    sceVu0CopyVector(m_prevPressPos, pos);
    m_splineTime = 0.0f;
}

ccBoss08Seed::ccBoss08Seed()
{
    ENTRYAFTERIMAGE_T* eai;
    SetBaseParam(ccGetBossParam(44), &param);

    actAnmTbl = boss08SeedAnmTbl;

    ZERO_VECTOR(bodyHit.pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);

    ccsc = ccStream::GetCCSAdrs("x81");
    anm = new ccAnm;

    ChangeAction(0, 3, 4);

    ZERO_VECTOR(pos);
    ZERO_VECTOR(dirc);

    InitAfterImage(anm, 256);

    m_expCount = 150;

    m_blinkTime = 30;

    m_rangeOutFlag = 0;

    m_gpCharge = 0;

    eai = &m_eai;
    eai->color = 0x5050FF;
    eai->transparency = 1.0f;
    eai->transSpd = -0.033333335f;
    eai->colorAlpha = 100.0f;
    eai->ss[0] = eai->ss[1] = eai->ss[2] = 3.0f;
    eai->ss[3] = 1.0f;
    eai->es[0] = eai->es[1] = eai->es[2] = 9.0f;
    eai->es[3] = 1.0f;
    eai->scaleTime = 30.0f;
}

ccBoss08Seed::~ccBoss08Seed()
{
    delete anm;
    anm = 0;
}

void ccBoss08Seed::Affect()
{
    signed short hp;
    signed short mhp;
    signed short p0;
    ccEffectElement* eff;
    sceVu0FVECTOR s;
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

        if (ccSkillCheckType(affectParam[1]) == 1) {
            eff = effResistantShield(this, 1, -1);
            if (eff) {
                sceVu0CopyVector(s, eff->m_scale);
                s[0] *= 0.25f;
                sceVu0CopyVector(eff->m_scale, s);

                sceVu0CopyVector(s, eff->m_offset);
                s[2] -= 100.0f;
                sceVu0CopyVector(eff->m_offset, s);
            }
        }
        break;
    default:

        ccBoss::Affect();
        break;
    }
}

void ccBoss08Seed::Main()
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

void ccBoss08Seed::PreDrawAnm()
{
    sceVu0FVECTOR s;
    sceVu0FVECTOR p;

    ZERO_VECTOR(s);
    s[0] = s[1] = s[2] = 3.0f;

    sceVu0CopyVector(p, pos);
    p[2] += 50.0f;

    anmStatus = anm->AnimateForward();
    anm->SetMatrix_PosRotZYXScale(p, dirc, s);

    anm->Draw();
}

void ccBoss08Seed::Think()
{
    switch (actNum) {
    case 3:
        OnThinkFly();
        break;

    case 4:
        OnThinkCountDown();
        break;

    case 5:
        OnThinkFire();
        break;

    case 14:
        OnThinkDead();
        break;
    }
}

void ccBoss08Seed::Order(int order)
{
    ccBoss08* p = (ccBoss08*)GetMaster();
    sceVu0FVECTOR r;
    float v;
    ccParticleForceFieldParam* ff;
    switch (order) {
    case 3:

        sceVu0CopyVector(pos, p->pos);
        pos[2] += 500.0f;

        v = 60.0f;

        ZERO_VECTOR(r);
        r[1] = 1.2566371f - ccRandF(0.31415927f);
        r[2] = ccRandF(3.1415927f);
        if (s_pcLaunch) { // (the server's launch)
            s_pcLaunch = 0;
            r[1] = s_pcR[0];
            r[2] = s_pcR[1];
        }
        LaunchSeed(this, r, v);

        OffExit();
        EraseCmndTarget();
        OnDraw();
        OnBodyHit();
        HP = maxHP;
        setTransparency = transparency = 1.0f;
        m_explodeFlag = 0;

        ChangeAction(3, 3, 4);

        break;
    case 4:

        ccEntryCmnd(this);

        m_expCount = 150;

        m_blinkTime = 30;

        ff = g_energyChargeForceField;
        m_gpCharge = new ccParticleGenerator(g_energyChargeGenerator, &ff[1], &ff[4], 0, 0);
        m_gpCharge->distSW = 0;
        sceVu0CopyVector(m_gpCharge->pos, pos);
        startParticleGenerator(m_gpCharge);

        EntryCmndTarget();

        ChangeAction(4, 3, 4);
        break;
    case 5:

        if (ccCheckParticleGenerator(m_gpCharge)) {
            m_gpCharge->ParticleDelete();
        }
        m_gpCharge = 0;

        if (!m_explodeFlag) {
            m_explodeFlag = 1;

            ChangeAction(5, 3, 4);
        }
        break;
    }
}

void ccBoss08Seed::OnThinkFly()
{
    sceVu0FVECTOR sp;
    sceVu0FVECTOR ep;
    float t;
    actCount++;

    if (!m_rangeOutFlag && moveVector[2] < -7.0f) {
        if (pos[2] <= 75.0f) {
            pos[2] = 50.0f;
            ccSeOn3DNote(65, pos, 65);

            sceVu0CopyVector(sp, pos);
            sp[2] += 100.0f;
            sceVu0CopyVector(ep, pos);
            ep[2] -= 100.0f;

            if (ccHitCheckLM(sp, ep, 0x20000000) == -1.0f) {
                m_rangeOutFlag = 1;
                return;
            }

            m_rotSpeed[0] = 0.8f * m_rotSpeed[0];
            m_rotSpeed[2] = 0.8f * m_rotSpeed[2];
            if (m_rotSpeed[0] < 16) {
                m_rotSpeed[0] = 0;
            }
            if (m_rotSpeed[2] < 16) {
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
                ZERO_VECTOR(moveVector);

                dirc[0] = 0.0f;
                dirc[1] = 1.5707964f;

                Order(4);
                return;
            }
        }
    }

    else if (m_rangeOutFlag) {
        t = GetTransparency();
        t -= 0.06666667f;
        if (t <= 0.0f) {
            t = 0.0f;
            OnExit();
        }
        SetTransparencyOf(this, t);
    }

    moveVector[2] -= 4.0f;
    dirc[0] = DEG2RAD(m_rotSpeed[0] + RAD2DEG(dirc[0]));
    dirc[2] = DEG2RAD(m_rotSpeed[2] + RAD2DEG(dirc[2]));
}

inline void ccBoss08Seed::OnExit()
{
    ccBoss::OnExit();
    OffDraw();
    OffBodyHit();
    m_rangeOutFlag = 0;
    ccDeleteCmnd(this);

    if (ccCheckParticleGenerator(m_gpCharge)) {
        m_gpCharge->ParticleDelete();
    }
    m_gpCharge = 0;
}

void ccBoss08Seed::OnThinkCountDown()
{
    ccBoss08* boss = (ccBoss08*)GetMaster();
    DrawCountDown();
    PcMarkThinkDraw();

    if (!boss->m_pauseCntDownFlag) {
        if (m_expCount-- <= 0) {
            if (PC_BossFollows(boss)) { // (the server's burst: PC_Boss08Leaf)
                m_expCount = 0;
                return;
            }
            Order(5);
            return;
        }

        if (TimeUp(&m_blinkTime)) {
            sceVu0FVECTOR p;
            int blinkInterval;
            sceVu0CopyVector(p, pos);
            p[2] += 50.0f;
            EntryAfterImageAnm(anm, p, dirc, &m_eai);

            blinkInterval = m_expCount * 30 / 150;

            if (blinkInterval < 10) {
                blinkInterval = 10;
            }
            m_blinkTime = blinkInterval;
        }
    }
}

void ccBoss08Seed::OnThinkFire()
{
    ccEffectElement* eff;
    ccBoss08* p;
    switch (actProccess) {
    case 0:
        m_effFlush = ccGetBossEffAdrs(ccBossEffFlushCreate(pos, 1000.0f, 0.0f));

        actProccess++;

        break;
    case 1:

        if (!m_effFlush->m_bEnabled) {
            m_effFlush = 0;

            eff = effExplode3(pos, moveVector, 1.0f, 0);
            ccSeOn3DNote(35, pos, 53);
            if (eff != 0) {
                eff->SetScaleAnm(1.0f, 4.0f, 15.0f);
            }

            p = (ccBoss08*)master;
            if (!PC_BossFollows(p)) // (the server sets off the others: PC_Boss08Leaf)
            p->SendMessage(this, 0);

            actProccess++;

            EraseCmndTarget();
            OffBodyHit();
        }

        break;
    case 2:

        if (actCount++ == 15) {
            ccBossSkillDamage(this, pos, 31);
            OnExit();
        }
        break;
    }
}

void ccBoss08Seed::OnThinkDead()
{
    float t;
    switch (actProccess) {
    case 0:
        ccDeleteCmnd(this);
        OffBodyHit();

        actProccess++;

        break;
    case 1:

        t = GetTransparency();

        t -= 0.033333335f;
        if (t < 0.0f) {
            t = 0.0f;
            OnExit();
        }
        SetTransparencyOf(this, t);
        break;
    }
}

#include <string.h>

// A dying copy plays its death and scene itself and goes on to its second stage: the server's
// actions for that stage wait for it.
void ccBoss08::ChangeAction(short n, short forbid, int af)
{
    if (PC_BossFollows(this) && actNum == 14) {
        return;
    }
    ccBoss::ChangeAction(n, forbid, af);
}

static ccBoss08* pc_corbenik(ccTscb* t)
{
    if (!t || !t->name || strcmp(t->name, "Boss08") != 0 || t->param[0] || !t->param[1] || t->GetPointer<ccBoss08>(1) != s_stageA) {
        return 0;
    }
    return s_stageA;
}

// The server's order for seed n (boss.rs `seed_order`): 3 launched (its rise and way round in
// what's upper bits, thousandths), 5 burst, 14 broken.
void PC_Boss08Leaf(ccTscb* t, int n, int what)
{
    ccBoss08* bs = pc_corbenik(t);
    if (!bs || n < 0 || n >= 8) {
        return;
    }
    ccBoss08Seed* seed = &bs->m_seedTbl[n];
    switch (what & 15) {
    case 3:
        s_pcLaunch = 1;
        s_pcR[0] = ((what >> 4) & 0x7FF) / 1000.0f;
        s_pcR[1] = ((what >> 15) & 0x1FFF) / 1000.0f - 3.1415927f;
        seed->Order(3);
        s_pcLaunch = 0;
        break;
    case 5:
        if (!seed->CheckExit()) {
            seed->Order(5);
        }
        break;
    case 14:
        if (!seed->CheckExit() && seed->CheckActNum() != 14) {
            seed->HP = 0;
            seed->ClearCondition();
            seed->ChangeAction(14, 2, 4);
        }
        break;
    }
}

// What the server's Corbenik decided (boss.rs `hint`): 6 whether it is a target.
void PC_Boss08Hint(ccTscb* t, int kind, int a)
{
    ccBoss08* bs = pc_corbenik(t);
    if (!bs || kind != 6) {
        return;
    }
    if (a) {
        bs->EntryCmndTarget();
    }
    else {
        bs->EraseCmndTarget();
    }
}

// Which of the story's Corbenik's seeds c is (-1: none), and seed n.
int PC_Boss08PartOf(ccTscb* t, ccChar* c)
{
    ccBoss08* bs = pc_corbenik(t);
    for (int i = 0; bs && c && i < 8; i++) {
        if ((ccChar*)&bs->m_seedTbl[i] == c) {
            return i;
        }
    }
    return -1;
}

ccChar* PC_Boss08PartChar(ccTscb* t, int n)
{
    ccBoss08* bs = pc_corbenik(t);
    return bs && n >= 0 && n < 8 ? (ccChar*)&bs->m_seedTbl[n] : 0;
}

#include "pc_text.h"
#include "source/boss08_registry.inc"
