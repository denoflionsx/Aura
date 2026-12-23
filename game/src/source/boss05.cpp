#include "source/areab0.h"
#include "source/boss.h"
#include "source/bosscam.h"
#include "source/bosseff.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/effect.h"
#include "source/effect2.h"
#include "source/eventarea.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/menuwin.h"
#include "source/mother.h"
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
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

#include "cchalt.h"
#include "libvu0.h"
#include "math.h"
#include "stdlib.h"
#include "string.h"

static const float sAreaSize = 3000.0f;

class ccBoss05Brother;
// mmo-server (milestone 7f): a copy of the Gorre the server runs (boss.cpp PC_BossFollows) makes
// no decisions: the server's actions come through ChangeAction (its brothers take their orders
// from those only), its place through net_enemies.cpp, and what it chose through PC_Boss05Hint
// (kBossHint: its skill attack's or magic's spell, whether the brothers are targets). It casts
// nothing (the server's spells come as kBossSkill) and plays neither its talk's scene nor its
// drain (kBossDrain). Kite's hits on a brother go to the server (PC_Boss05PartOf).
bool PC_BossFollows(ccBoss* b);
bool PC_BossNetChange();

class ccBoss05 : public ccBoss {
public:
    /* 0x29350 */ ccBoss05Brother* m_brotherP;
    /* 0x29354 */ ccBoss05Brother* m_brotherM;
    /* 0x29358 */ ccClump* clumpx;
    /* 0x2935C */ ccClump* clumpw;
    /* 0x29360 */ ccAnm* anmw;
    /* 0x29364 */ ccIBossEff* m_effDead;
    /* 0x29368 */ ccEffect* m_effStart;
    /* 0x2936C */ int m_skillID;
    /* 0x29370 */ sceVu0FMATRIX m_bwMatrix;
    /* 0x293B0 */ ccIBossEff* m_effAdrs;
    /* 0x293B4 */ int m_stageEff;
    /* 0x293B8 */ int m_slaveHold;
    /* 0x293C0 */ sceVu0FVECTOR m_prevPos;
    /* 0x293D0 */ float m_transparency;
    /* 0x293E0 */ sceVu0FVECTOR m_talkPos;
    /* 0x293F0 */ sceVu0FVECTOR m_talkDirc;
    /* 0x29400 */ int m_actSubCount;
    /* 0x29404 */ int m_actSubProccess;
    /* 0x29408 */ int m_patMode;

    ccBoss05();
    void Think();
    void CalcRealEx(int flag);
    void TransPosB2W(float* o, float* i);
    void ChangeAction(short act, short forbid, int af);
    void Slave();
    void SetPatternMode(int m);
    int IsValidArea(float* _posP);
    int ExecPatternIndex(int* patTbl, int index);
    void PreDrawAnm();
    void Main();
    void Move();
    void Affect();
    void OnThinkNeutral();
    void OnThinkDrain();
    void OnThinkDead();
    void OnThinkEscape();
    void OnThinkDmg();
    void OnThinkKerse();
    void OnThinkWander();
    void OnThinkMagic();
    void OnThinkDataDrainAtk();
    void OnThinkDashCenter();
    void OnThinkTornade();
    void OnThinkSkill();
    void OnThinkTalk();
    void OnThinkWave();
    void OnThinkChase();
    void OnThinkEpitaph();
    void OnThinkEpitaphWave();
    ~ccBoss05();
    int EntrySlave(int sn, int on);
    void SendMessage(ccBoss05Brother* br, int msg);
}; /* size 0x29410 */

class ccBoss05Brother : public ccBoss {
public:
    /* 0x29350 */ ccBoss05* m_parent;
    /* 0x29354 */ ccIBossEff* m_effDead;
    /* 0x29358 */ ccBossParamData m_originalParam;
    /* 0x293C0 */ float m_moveSpdB;
    /* 0x293D0 */ sceVu0FVECTOR m_moveVectorB;
    /* 0x293E0 */ float m_moveDircB;
    /* 0x293F0 */ sceVu0FVECTOR m_dircB;
    /* 0x29400 */ sceVu0FVECTOR m_posB;
    /* 0x29410 */ sceVu0FVECTOR m_invOffset;
    /* 0x29420 */ sceVu0FVECTOR m_tornadeStartPos;
    /* 0x29430 */ sceVu0FVECTOR m_prevPosB;
    /* 0x29440 */ int m_bTornadeGenFlag;
    /* 0x29444 */ int m_sendMsgFlag[8];
    /* 0x29464 */ float m_fRadAccel;
    /* 0x29468 */ float m_fRadSpd;
    /* 0x2946C */ float m_fRad;
    /* 0x29470 */ float m_fRadius;
    /* 0x29474 */ ccAnm* anmw;
    /* 0x29480 */ ENTRYAFTERIMAGE_T m_ai;
    /* 0x294D0 */ int m_bWaveEnd;
    /* 0x294D4 */ int m_bTransInvOffset;

    ccBoss05Brother();
    void Move();
    void Init(ccBoss05* _master, float* offset, int id);
    void Affect();
    void Think();
    void OnExit();
    void OnThinkNeutral();
    void OnThinkEpitaph();
    void OnThinkEpitaphWave();
    void OnThinkTornade();
    void OnThinkWave();
    void OnThinkDead();
    void Main();
    void Order(int on);
    ~ccBoss05Brother();

    int GetSendMsgFlag(int m)
    {
        return m_sendMsgFlag[m];
    }
}; /* size 0x294E0 */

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

// For party member n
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
    changeCamera(3);
    cameraSetPos(cp, 3);
    cameraSetView(vp, 3);
}

static const char* Boss05AnmTbl[25] = {
    0, 0, 0, "ANM_ex51act1", 0, 0, 0, 0, 0, 0, 0, 0, "ANM_ex5xnut", "ANM_ex5xact", "ANM_ex5xdea0", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static const char* boss05SlaveAnmTbl1[25] = {
    "ANM_ex51nut", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "ANM_ex5xnut", 0, "ANM_ex5xdea0", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static const char* boss05SlaveAnmTbl2[25] = {
    "ANM_ex52nut", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "ANM_ex5xnut", 0, "ANM_ex5xdea0", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static int boss05NormalActTbl[39] = {
    2, 90, 4, 2, 60, 1, 2, 150, 10, -1, 2, 60, 3, 2, 150, 15, 2, 60, 4, 2, 90, 1, 3, 17, 2, 120, 10, -1, 2, 150, 4, 2, 60, 1, 3, 2, 150, 16, -1,
};

static int boss05SuperActTbl[51] = {
    2, 90, 18, 2, 120, 3,  4, 2,  60, 1, 3,  10, -1, 4, 1,  2,  120, 17, 2,  150, 4, 2,   90, 1, 3,  15,
    3, 10, -1, 2, 45,  17, 2, 60, 4,  2, 60, 1,  3,  2, 60, 10, -1,  2,  45, 16,  2, 150, 4,  1, -1,
};

static int boss05EpitaphActTbl[26] = {
    2, 90, 4, 2, 60, 1, 3, 10, -1, 2, 60, 3, 11, 151, 2, 150, 3, 19, 2, 60, 4, 2, 60, 1, 19, -1,
};

static void ccThBoss05Delete(void* bs)
{
    delete (ccBoss05*)bs;
}

void ccThBoss05(ccTscb* tscb)
{
    ccBoss05* bs;

    tscb->name = "BOSS05";

    bs = new ccBoss05;

    SetDeleteFunc(tscb, ccThBoss05Delete, bs);

    tscb->SetParam(1, bs);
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

ccBoss05::ccBoss05()
{
    ccBoss05Brother* slv;
    sceVu0FVECTOR tr;
    SetBaseParam(ccGetBossParam(4), &param);

    actAnmTbl = Boss05AnmTbl;

    OffExit();

    OnDraw();

    OnCheatHP();

    ((ccChar*)plw.pw)->GetPos(pos);
    ((ccChar*)plw.pw)->GetDirc(dirc);
    pos[1] -= 500.0f;

    OffBodyHit();
    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);

    ccsc = ccStream::GetCCSAdrs("x51");

    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall", 0));

    clumpx = 0;

    clumpw = 0;

    anm = new ccAnm;

    anmw = new ccAnm;

    m_effDead = 0;

    slaveNum[0] = 2;
    slaveCtrl[0] = new ccBoss05Brother[2];
    slv = (ccBoss05Brother*)slaveCtrl[0];

    ZERO_VECTOR(tr);
    tr[0] = 300.0f;
    slv->Init(this, tr, 0);
    ((ccBoss05*)slv->master)->TransPosB2W(slv->pos, tr);
    sceVu0CopyVector(slv->m_posB, tr);
    sceVu0CopyVector(slv->dirc, dirc);
    m_brotherP = slv;
    slv++;

    tr[0] = -300.0f;
    slv->Init(this, tr, 1);
    ((ccBoss05*)slv->master)->TransPosB2W(slv->pos, tr);
    sceVu0CopyVector(slv->m_posB, tr);
    sceVu0CopyVector(slv->dirc, dirc);
    m_brotherM = slv;

    m_effStart = 0;
    m_skillID = 0;

    EntrySlave(0, 0);
    EntrySlave(0, 0);

    InitCenterPos();

    InitStageEffect();
    InitBossCamera(200.0f, 1500.0f);

    ChangeAction(0, 0, 4);

    SetPatternMode(0);
}

ccBoss05::~ccBoss05()
{
    delete anm;
    delete anmw;
    delete clump;

    delete[] (ccBoss05Brother*)slaveCtrl[0];
}

// PPcount expired: PP refills, brothers protected
void ccBoss05::CalcRealEx(int flag)
{
    ccBossParamData* dt;
    ccBossParam* b;
    int siz;
    dt = ccGetBossParam(base->id);
    b = BossParamOf(this);

    b->real = dt->elm;

    if (!flag) {
        ConditionTimeCount();
    }
    ConditionBattleEffect();

    ccAddParamElement(&b->real, &b->temp, 0x7FFF, 0);

    if (!flag) {
        if (b->PPcount && b->PP >= 0) {
            b->PPcount--;
            if (b->PPcount <= 0) {
                b->PPcount = 0;
                b->PPrestore++;
                if (b->PPrestore >= 2) {
                    b->PPrestore = 2;
                    b->PP = dt->maxPP * 3 / 4;
                }
                else {
                    b->PP = dt->maxPP / 2;
                }

                siz = 2;
                if (!base->id) {
                    siz = 1;
                }
                effProtect(m_brotherP, 1, siz);
                ccMenu->SetProtect(1, m_brotherP);

                effProtect(m_brotherM, 1, siz);
                ccMenu->SetProtect(1, m_brotherM);
            }
        }
    }

    if (!flag) {
        if (game->area) {
            DispConditionEffect();
        }
    }
}

// Boss-local to world
void ccBoss05::TransPosB2W(float* o, float* i)
{
    ccBoss05* p;
    sceVu0FVECTOR pvec;
    sceVu0FMATRIX mat;

    sceVu0UnitMatrix(mat);
    p = this;
    sceVu0CopyVector(pvec, p->pos);

    sceVu0TransMatrix(mat, mat, pvec);
    sceVu0ApplyMatrix(o, mat, i);
}

void ccBoss05::PreDrawAnm()
{
    anmStatus = anm->AnimateForward();
    anm->SetMatrix_PosRotZYX(pos, dirc);
}

int ccBoss05::ExecPatternIndex(int* patTbl, int index)
{
    int _index;
    int pattern;
    ccChar* target;
    int id;

    _index = index;
    pattern = patTbl[index++];

    // Otherwise unused
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);
    if (pattern == -1) {
        pattern = patTbl[0];
        index = 1;
    }

    patNum = pattern;
    switch (pattern) {
    case 1:
        if (CheckEpitaph()) {
            ChangeAction(13, 3, 4);
        }
        else {
            ChangeAction(4, 3, 4);
        }
        break;
    case 15:
        ChangeAction(3, 3, 4);
        break;
    case 16:
        ChangeAction(5, 3, 4);
        break;
    case 10:
        index++;
        ChangeAction(20, 3, 4);
        break;
    case 9:
    case 11:
        if (pattern == 9 || pattern == 10) {
            int target = patTbl[index++];

            if (target < 0) {
                ccRand();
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

                targetChar = chTbl[abs(ccRand() % chNum)];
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
            ccRand(); // Keep the unused sound choice in the RNG sequence.
        ChangeAction(20, 3, 4);
        }
        else {
            id = patTbl[index++];
            target = pattern == 9 ? targetChar : this;

            if (pattern == 11) {
                ccItemSkillRequest(m_brotherM, m_brotherP, id, 0);
                ccItemSkillRequest(m_brotherM, m_brotherM, id, 0);
            }
            else {
                ccItemSkillRequest(m_brotherM, target, id, 0);
            }

            ExecPattern(2, 60, 0, 0);
        }
        break;
    case 17:
        ChangeAction(21, 3, 4);
        break;
    case 18:
        ChangeAction(6, 3, 4);
        break;
    case 19:
        ChangeAction(22, 3, 4);
        break;
    default:
        index = ccBoss::ExecPatternIndex(patTbl, _index);
        break;
    }

    return index;
}

void ccBoss05::SetPatternMode(int m)
{
    int* tbl = 0;

    switch (m) {
    case 0:
        tbl = boss05NormalActTbl;
        break;
    case 1:
        tbl = boss05SuperActTbl;
        break;
    case 2:
        tbl = boss05EpitaphActTbl;
        break;
    }

    SetPatternTbl(tbl);

    m_patMode = m;

    patIndex = ExecPatternIndex(tbl, 0);
}

int ccBoss05::IsValidArea(float* _posP)
{
    float mx, my;
    float x, y;
    sceVu0FVECTOR _pos;

    ccTransPosP2W(_pos, _posP);

    mx = sAreaSize + centerPos[0] - 500.0f;
    my = sAreaSize + centerPos[1] - 500.0f;

    x = fabs(_pos[0]);
    y = fabs(_pos[1]);

    if (x < mx && y < my) {
        return 1;
    }
    return 0;
}

void ccBoss05::Affect()
{
}

// Like ccBoss::Main, plus the brothers' shared hold and PP
void ccBoss05::Main()
{
    ccChar* ch;
    int i;
    if (!exit) {
        if (PC_IsFixedTick()) {
            PcFixedDtScope fixed;
            CalcRealEx(0);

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

            if (m_brotherP->condition.hold || m_brotherM->condition.hold) {
                condition.hold = 1;
            }
            else {
                condition.hold = 0;
            }

            Think();
            Action();
            PcLogBoss();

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

                {
                    if (((ccBossParam*)personality)->PPcount > 0) {
                        ((ccBossParam*)personality)->PPcount++;
                    }
                }
            }

            else if ((bReserveForbidMenu == -1 ? 1 : 0) && ccMenu->CheckMenuType() == -1) {
                ccMenu->forbid = 0;
                ccMenu->forbidChatExcept = 0;
                bReserveForbidMenu = 0;
                bReserveForbidChatExcept = 0;
            }
        }

        Move();

        if (bossCam && bossCamSW) {
            bossCam->CamMain();
        }

        BossParamOf(m_brotherP)->PPcount = BossParamOf(this)->PPcount;
        BossParamOf(m_brotherM)->PPcount = BossParamOf(this)->PPcount;

        Slave();
        if (PC_IsFixedTick()) {
            m_slaveHold = 0;
        }

        if (effSW) {
            DrawBossEffect();
        }
        if (stageSW) {
            DrawStageEffect();
        }

        if (PC_IsFixedTick()) {
            condition.hold = 0;
        }
    }
}

void ccBoss05::Move()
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
}

void ccBoss05::ChangeAction(short act, short forbid, int af)
{
    if (PC_BossFollows(this) && !PC_BossNetChange()) {
        return; // (nor its brothers' orders: the server's actions give them)
    }
    ccBoss::ChangeAction(act, forbid, af);

    m_brotherP->Order(act);
    m_brotherM->Order(act);

    m_actSubCount = 0;
    m_actSubProccess = 0;
}

void ccBoss05::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;

    case 1:
        OnThinkDmg();
        break;

    case 2:
        OnThinkDmg();
        break;

    case 3:
        OnThinkKerse();
        break;

    case 4:
        OnThinkWave();
        break;

    case 5:
        OnThinkTalk();
        break;

    case 6:
        if (PC_BossFollows(this)) {
            break; // (its drain's scene and the drain come from the server: kBossDrain, affect 13)
        }
        OnThinkDataDrainAtk();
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

    case 15:
        OnThinkNeutral();
        break;

    case 18:
        OnThinkChase();
        break;

    case 16:
        OnThinkEscape();
        break;

    case 20:
        OnThinkSkill();
        break;

    case 21:
        OnThinkTornade();
        break;

    case 7:
        OnThinkDashCenter();
        break;

    case 8:
        OnThinkWander();
        break;

    case 22:
        OnThinkMagic();
        break;

    default:
        ccHalt();
        break;
    }
}

void ccBoss05::OnThinkNeutral()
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

void ccBoss05::OnThinkDrain()
{
    ChangeAction(12, 3, 4);

    SetPatternMode(2);
}

// Boss-local posB
inline void SetBrotherPos(ccBoss05Brother* br, float* posB)
{
    ((ccBoss05*)br->master)->TransPosB2W(br->pos, posB);
    sceVu0CopyVector(br->m_posB, posB);
}

// Brothers flank the boss; event camera frames the death
void ccBoss05::OnThinkDead()
{
    sceVu0FVECTOR posB;
    float d;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR dirc;
    switch (actProccess) {
    case 0:

        OffBodyHit();

        m_brotherP->Order(14);
        m_brotherM->Order(14);

        d = centerDirc;

        d = (float)(d + 1.5707964f);
        if (d > 3.1415927f) {
            d -= 6.2831855f;
        }
        ClearVector(posB);
        posB[0] = 300.0f;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, 1.5707964f);
        sceVu0RotMatrixZ(mat, mat, d);
        sceVu0ApplyMatrix(posB, mat, posB);
        SetBrotherPos(m_brotherP, posB);

        d = centerDirc - 1.5707964f;
        if (d < -3.1415927f) {
            d += 6.2831855f;
        }
        ClearVector(posB);
        posB[0] = 300.0f;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, 1.5707964f);
        sceVu0RotMatrixZ(mat, mat, d);
        sceVu0ApplyMatrix(posB, mat, posB);
        SetBrotherPos(m_brotherM, posB);

        ClearVector(dirc);
        ClearVector(offset);
        sceVu0CopyVector(vp, pos);
        offset[0] = 3000.0f;
        offset[2] = 100.0f;
        vp[2] += 500.0f;
        dirc[2] = centerDirc;
        MagicCamera(vp, dirc, offset);
        moveSpd = 0.0f;
        ClearVector(moveVector);

        actProccess++;
        break;
    case 1:
        break;
    }
}

// Runs sideways from the target; turns back at the edge
void ccBoss05::OnThinkEscape()
{
    int cnt;
    float d;
    float md;
    cnt = actCount++;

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

    if (!IsValidArea(posP)) {
        actDirc[2] = centerDirc;
    }

    ccSetDirc(&moveDirc, actDirc[2], 0x100);

    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        if (!IsValidArea(posP)) {
            moveDirc = centerDirc;
        }

        moveSpd = 100.0f;

        actProccess++;

        break;
    case 1:

        if (cnt >= 60) {
            moveSpd = 30.0f;
        }

        if (cnt == 300) {
            ChangeNextPattern();
            break;
        }

        if (stop || condition.hold) {
            moveSpd = 0.0f;
        }
        break;
    }
}

void ccBoss05::OnThinkDmg()
{
    if (CheckEpitaph()) {
        ChangeAction(12, 1, 4);
    }
    else {
        ChangeAction(0, 1, 4);
    }
    SpdDown(0.0f, 5.0f);
}

// Brothers fade out while the boss curses the target
void ccBoss05::OnThinkKerse()
{
    sceVu0FVECTOR camPos;
    sceVu0FVECTOR camView;
    sceVu0FVECTOR camPosP;
    sceVu0FVECTOR talkPosP;

    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(11, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        LockPlayer(1);

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 30000);
        m_transparency = 1.0f;
        SetTransparencyOf(this, 1.0f);

        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(0x13);
        }

        CalcEffectCameraPos(targetPos, 1500.0f, camPos);
        camPos[2] = 50.0f;

        sceVu0CopyVector(camView, targetPos);
        camView[2] = 200.0f;
        changeCamera(3);
        cameraSetPos(camPos, 3);
        cameraSetView(camView, 3);

        CalcEffectCameraPos(targetPos, -500.0f, m_talkPos);
        ccTransPosW2P(talkPosP, m_talkPos);
        ccTransPosW2P(camPosP, camPos);
        ClearVector(m_talkDirc);
        m_talkDirc[2] = ccGetDirc(talkPosP, camPosP);

        actProccess++;

        break;
    case 1: {
        float t;

        t = m_transparency;
        SetTransparencyOf(m_brotherP, t);
        SetTransparencyOf(m_brotherM, t);

        t -= 0.06666667f;
        if (t < 0.0f) {
            m_brotherP->OffDraw();
            m_brotherM->OffDraw();

            m_transparency = 1.0f;
            actProccess++;
        }
        else {
            m_transparency = t;
        }

        break;
    }
    case 2:

        if (anm->frameNow == 75) {
            ccSeOn(0xEA);
        }
        else if (anm->frameNow == 0) {
            ccSeOnNote(0xBF, 50);
            ccSeOn(0xBF);
        }

        else if (anm->frameNow >= 80) {
            float t;
            sceVu0FVECTOR tpos;
            t = m_transparency;
            t -= 0.033333335f;

            if (t < 0.0f) {
                t = 0.0f;

                sceVu0CopyVector(tpos, targetPos);

                m_effAdrs = ccGetBossEffAdrs(ccBossEffFinalPhotonFlashCreate(tpos));

                actCount = 0;
                actProccess++;
                m_transparency = 0.0f;
            }

            SetTransparencyOf(this, t);
            m_transparency = t;
        }

        anmStatus = anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(m_talkPos, m_talkDirc);
        Draw();

        break;
    case 3:

        if (actCount++ == 15) {
            ccBossSkillDamage(m_brotherM, targetPos, 19);
        }

        if (!m_effAdrs->m_bEnabled) {
            m_brotherP->OnDraw();
            m_brotherM->OnDraw();
            actCount = 0;
            actProccess++;
        }
        break;
    case 4: {
        float t;

        t = m_transparency;
        t += 0.06666667f;
        if (t > 1.0f) {
            t = 1.0f;
            actProccess++;
        }
        m_transparency = t;

        SetTransparencyOf(m_brotherP, t);
        SetTransparencyOf(m_brotherM, t);

        break;
    }
    case 5:

        if (actCount++ == 15) {
            EndStageEffect(m_stageEff, 0x80000000, 15);
            actCount = 0;
            actProccess++;
        }

        break;
    case 6:

        if (actCount++ == 15) {
            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();

            changeCamera(2);

            UnlockPlayer();
            OffDraw();
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            ChangeAction(0, 3, 4);
        }
        break;
    }
}

void ccBoss05::OnThinkWander()
{
    switch (actProccess) {
    case 0:
        actDirc[2] = ccRandF(3.1415927f);
        actProccess++;
        break;

    case 1:
        moveSpd = 30.0f;

        if (!IsValidArea(posP)) {
            ExecPattern(6, 500, 0, 0);
            break;
        }

        if (stop || condition.hold) {
            moveSpd = 0.0f;
        }
        else {
            ccSetDirc(&moveDirc, actDirc[2], 0x100);
            dirc[2] = moveDirc;
        }

        if (actCount++ == 120) {
            ChangeNextPattern();
        }
        break;
    }
}

// Minus brother casts a random item skill at the target
void ccBoss05::OnThinkMagic()
{
    sceVu0FVECTOR vp;
    sceVu0FVECTOR d;
    sceVu0FVECTOR offset;
    switch (actProccess) {
    case 0:
        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 30000);

        LockPlayer(1);
        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);

        actProccess++;

        sceVu0CopyVector(vp, targetPos);
        ClearVector(d);
        ClearVector(offset);

        d[2] = targetDirc;
        offset[0] = 1500.0f;
        offset[2] = 100.0f;
        vp[2] += 200.0f;
        MagicCamera(vp, d, offset);
        {
            int tbl[4] = { 0xC8, 0xD4, 0xE8, 0x108 };
            if (!PC_BossFollows(this)) // (the server's: PC_Boss05Hint)
            m_skillID = tbl[abs(ccRand() % 4)];
        }
        ccBossCinemaSkill(m_skillID);
        break;
    case 1:

        if (actCount++ == 15) {
            if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
            ccItemSkillRequest(m_brotherM, targetChar, m_skillID, 0);

            actCount = 0;
            actProccess++;
        }

        break;
    case 2:

        if (actCount++ == 60) {
            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);
            actCount = 0;
            actProccess++;
        }

        break;
    case 3:

        if (actCount++ == 15) {
            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            changeCamera(2);
            EndStageEffect(m_stageEff, 0x64000000, 15);
            UnlockPlayer();
            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss05::OnThinkDataDrainAtk()
{
    int pn;
    int cnt;
    cnt = actCount++;
    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        LockPlayer(0);
        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(-1);
        }

        actCount = 0;
        actProccess++;

        break;
    case 1:
        if (cnt == 45) {
            pn = ccPartyManager.CheckMemberID(targetChar->base->id);
            ccMenu->RequestStreamMenu(72, 1 << pn);
            actProccess++;
        }
        break;
    case 2:

        if (ccMenu->CheckMenuType() == -1) {
            if (ccCheckTarget(targetChar)) {
                targetChar->EntryAffect(this, 13, 0, 0, 0);
            }
            UnlockPlayer();
            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }

            ChangeNextPattern();
        }
        break;
    }
}

// Dashes to dashPos; the brothers leave afterimages
void ccBoss05::OnThinkDashCenter()
{
    sceVu0FVECTOR tpP;
    SpdUp(50.0f, 50.0f);

    switch (actProccess) {
    case 0:
        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);

        actProccess++;

        ccSeOn3D(0xE5, pos);

        break;
    case 1:

        if ((actCount & 3) == 3) {
            m_brotherM->EntryAfterImage(0);
            m_brotherP->EntryAfterImage(0);
            if (actCount == 3) {
                ccSeOn3D(0x39, pos);
            }
        }

        if (actCount > 120) {
            actProccess++;
            break;
        }

        m_brotherP->EntryAffect(this, 5, 0, 0, 0);
        m_brotherM->EntryAffect(this, 5, 0, 0, 0);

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

        m_brotherP->EntryCmndTarget();
        ShowCommandTarget(m_brotherM);
        ChangeNextPattern();
        break;
    }
}

void ccBoss05::OnThinkTornade()
{
    sceVu0FVECTOR vp;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR d;
    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(3, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        LockPlayer(1);

        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(0x44);
        }

        ClearVector(d);
        ClearVector(offset);
        sceVu0CopyVector(vp, targetPos);
        vp[2] += 200.0f;
        d[2] = targetDirc;
        offset[0] = 1500.0f;
        MagicCamera(vp, d, offset);

        actCount = 0;
        actProccess++;
        break;
    }
}

// A brother charges a random skill, fired when the start effect ends
void ccBoss05::OnThinkSkill()
{
    ccSetDirc(&dirc[2], targetDirc, 0x100);

    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();
        m_stageEff = BeginStageEffect(0x64000000, 15, 15, 30000);
        {
            int s[4] = { 0x9D, 0x9E, 0x9F, 0xA0 };
            int id;
            ccBoss* creator;
            sceVu0FVECTOR vp;
            sceVu0FVECTOR d;
            sceVu0FVECTOR offset;
            float height;
            id = abs(ccRand() & 3);
            if (!PC_BossFollows(this)) // (the server's: PC_Boss05Hint)
            m_skillID = s[id];

            if (id < 2) {
                creator = m_brotherP;
            }
            else {
                creator = m_brotherM;
            }
            m_effStart = effSkillStart(creator, m_skillID, 0, 0);

            height = 200.0f;

            sceVu0CopyVector(vp, targetPos);
            vp[2] = height;
            ClearVector(d);
            d[2] = targetDirc;

            ClearVector(offset);
            offset[0] = 1000.0f;

            MagicCamera(vp, d, offset);
        }

        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);
        LockPlayer(1);
        ccBossCinemaSkill(m_skillID);

        actProccess++;

        break;
    case 1:

        if (m_effStart && m_effStart->endFlag) {
            m_effStart = 0;
        }
        if (!m_effStart) {
            ccBoss* creator;
            int id;

            id = m_skillID;
            if (id == 0x9D || id == 0x9E) {
                creator = m_brotherP;
            }
            else {
                creator = m_brotherM;
            }

            creator->EntryCmndTarget();

            if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
            ccItemSkillCompel(creator, targetChar, id, 0);
            creator->EraseCmndTarget();

            m_effStart = 0;
            actCount = 0;
            actProccess++;
        }
        break;
    case 2:

        if (actCount++ == 50) {
            EndStageEffect(m_stageEff, 0x64000000, 15);
            actCount = 0;
            actProccess++;
        }

        break;
    case 3:

        if (actCount++ == 15) {
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            UnlockPlayer();

            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);

            ((EVENTAREAB0*)worldman->eventmap)->SwitchLayer();

            changeCamera(2);
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss05::OnThinkTalk()
{
    int pn;
    int cnt;
    cnt = actCount++;
    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(2, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        LockPlayer(0);
        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);
        if (_g_bossEffManager) {
            _g_bossEffManager->OnCinemaMode(-1);
        }

        actCount = 0;
        actProccess++;

        break;
    case 1:
        if (cnt == 45) {
            pn = ccPartyManager.CheckMemberID(targetChar->base->id);
            if (!PC_BossFollows(this)) // (its scene comes from the server: kBossDrain)
            ccMenu->RequestStreamMenu(71, 1 << pn);
            actProccess++;
            actCount = 0;
        }
        break;
    case 2:

        if (ccMenu->CheckMenuType() == -1) {
            ccBossSkillDamage(m_brotherM, targetChar, 20);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }

            scFadeDef->EntryFlash(15, 0x80E0FFFF);
            UnlockPlayer();
            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);

            ChangeNextPattern();
        }
        break;
    }
}

static inline void CopyBrotherDirc(float* destination, ccBoss05Brother* brother)
{
    sceVu0CopyVector(destination, brother->m_dircB);
}

void ccBoss05::OnThinkWave()
{
    int cnt;
    sceVu0FVECTOR v;
    sceVu0FVECTOR bpos0;
    sceVu0FVECTOR bpos1;
    sceVu0FVECTOR bdirc0;
    sceVu0FVECTOR bdirc1;
    cnt = actCount++;
    {
        if (((ccBossParam*)personality)->PPcount > 0) {
            ((ccBossParam*)personality)->PPcount++;
        }
    }
    switch (actProccess) {
    case 0:

        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);

        m_brotherP->OffBodyHit();
        m_brotherM->OffBodyHit();

        actProccess++;

        break;
    case 1:

        if (cnt < 115) {
            break;
        }
        if (checkCameraShakeRange(pos)) {
            v[0] = 15.0f;
            v[1] = 15.0f;
            v[2] = 15.0f;
            v[3] = 1.0f;

            if (bossCam) {
                bossCam->QuakeCam(v);
            }
        }

        if (cnt == 115) {
            scFadeDef->EntryFlash(15, 0x80E0FFFF);

            sceVu0CopyVector(bpos0, m_brotherP->pos);
            sceVu0CopyVector(bpos1, m_brotherM->pos);
            CopyBrotherDirc(bdirc0, m_brotherP);
            CopyBrotherDirc(bdirc1, m_brotherM);

            ccBossEffWaveShockCreate(bpos0, dirc, 1.0f);
            ccBossEffWaveShockCreate(bpos1, dirc, 1.0f);
        }
        break;
    }
}

// Charges the target; brothers face the same way
void ccBoss05::OnThinkChase()
{
    switch (actProccess) {
    case 0:
        targetChar = SelectTarget(7, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ExecPattern(2, -1, 0, 0);
            break;
        }
        CalcTargetInfo();

        moveSpd = 100.0f;

        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);

        actProccess++;

        break;

    case 1:
        moveDirc = targetDirc;
        dirc[2] = moveDirc;
        sceVu0CopyVector(m_brotherP->dirc, dirc);
        sceVu0CopyVector(m_brotherM->dirc, dirc);

        if (actCount++ == 60 || targetDist < 300.0f) {
            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);
            ChangeNextPattern();
        }

        else if (!IsValidArea(posP)) {
            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);
            ExecPattern(6, 500, 0, 0);
            return;
        }
        break;
    }
}

void ccBoss05::OnThinkEpitaph()
{
    actCount++;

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

void ccBoss05::OnThinkEpitaphWave()
{
    int cnt;
    sceVu0FVECTOR v;
    sceVu0FVECTOR bpos0;
    sceVu0FVECTOR bpos1;
    sceVu0FVECTOR bdirc0;
    sceVu0FVECTOR bdirc1;
    cnt = actCount++;

    switch (actProccess) {
    case 0:

        m_brotherP->EraseCmndTarget();
        HideCommandTarget(m_brotherM);

        m_brotherP->OffBodyHit();
        m_brotherM->OffBodyHit();

        actProccess++;

        break;
    case 1:

        if (cnt < 115) {
            break;
        }
        if (checkCameraShakeRange(pos)) {
            v[0] = 15.0f;
            v[1] = 15.0f;
            v[2] = 15.0f;
            v[3] = 1.0f;

            if (bossCam) {
                bossCam->QuakeCam(v);
            }
        }
        if (cnt == 115) {
            scFadeDef->EntryFlash(15, 0x80E0FFFF);

            sceVu0CopyVector(bpos0, m_brotherP->pos);
            sceVu0CopyVector(bpos1, m_brotherM->pos);
            CopyBrotherDirc(bdirc0, m_brotherP);
            CopyBrotherDirc(bdirc1, m_brotherM);

            ccBossEffWaveShockCreate(bpos0, dirc, 1.0f);
            ccBossEffWaveShockCreate(bpos1, dirc, 1.0f);
        }
        break;
    }
}

// Runs both brothers, facing the boss
void ccBoss05::Slave()
{
    sceVu0FVECTOR p0;
    sceVu0FVECTOR p1;
    ccBoss05Brother* br0;
    ccBoss05Brother* br1;
    br0 = m_brotherP;
    br1 = m_brotherM;

    sceVu0CopyVector(p0, br0->posP);
    sceVu0CopyVector(p1, br1->posP);

    br0->m_dircB[2] = ccGetDirc(p0, posP);
    br1->m_dircB[2] = ccGetDirc(p1, posP);

    br0->Main();
    br1->Main();
}

// Revives group sn's first exited slave; returns its ID or -1
int ccBoss05::EntrySlave(int sn, int on)
{
    int ret = -1;

    ccBoss05Brother* slv = (ccBoss05Brother*)slaveCtrl[sn];
    for (int i = 0; i < slaveNum[sn]; i++) {
        if (slv->CheckExit()) {
            slv->OffExit();
            slv->OnDraw();
            slv->Order(on);
            ret = slv->CheckSlaveID();
            break;
        }
        slv++;
    }

    return ret;
}

// Shares damage, healing and state changes with the brothers
void ccBoss05::SendMessage(ccBoss05Brother* br, int msg)
{
    short hp;
    short mhp;
    short p0;
    short atype;

    hp = br->HP;
    mhp = br->GetMaxHP();
    p0 = br->GetAffectParam(0);
    atype = br->GetAffectType();
    switch (msg) {
    case 0:
        switch (atype) {
        case 1:
        case 3:
            if (checkPartyAnnihilation() || compulsionGameOver) {
                break;
            }

            if (cheatHP) {
                hp -= (short)(p0 / 10);
                if (hp < mhp / 2) {
                    hp = mhp / 2;
                }

                if (((ccBossParam*)br->personality)->PPcount >= 0) {
                    BossParamOf(this)->PPcount = ((ccBossParam*)br->personality)->PPcount;
                }

                if (((ccBossParam*)br->personality)->PPcount == 300) {
                    ccBoss05Brother* p = br == m_brotherP ? m_brotherM : m_brotherP;

                    effProtect(p, 0, 2);
                    ((ccBossParam*)p->personality)->PP = 0;
                    BossParamOf(p)->PPcount = 300;
                }

                BossParamOf(this)->PP = br->GetPP();
                if (br == m_brotherP) {
                    BossParamOf(m_brotherM)->PP = br->GetPP();
                }
                else {
                    BossParamOf(m_brotherP)->PP = br->GetPP();
                }
            }
            else {
                hp -= p0;
            }

            if (hp <= 0) {
                hp = 0;
                OffBossCamera();
                ccClearSpcCondition();
                LockPlayer(0);
                m_brotherP->EraseCmndTarget();
                HideCommandTarget(m_brotherM);
                ccSqFade(0, 0, 30, 3);
                ChangeAction(14, 2, 4);
            }
            else if (affectType == 1) {
                ChangeAction((unsigned char)((ccSys->count & 1) ? 1 : 2), 0, 4);
            }

            HP = hp;
            m_brotherP->HP = hp;
            m_brotherM->HP = hp;
            if (m_patMode) {
                break;
            }

            if (GetPP() < GetMaxPP() >> 1) {
                break;
            }

            SetPatternMode(1);
            break;
        case 7:
        case 9:
            ccEntryFlyFontNew(20, p0, m_brotherP->pos, this, 1.0f, 1.0f);
            ccEntryFlyFontNew(20, p0, m_brotherM->pos, this, 1.0f, 1.0f);
            hp += p0;
            if (hp > mhp) {
                hp = mhp;
            }

            HP = hp;
            m_brotherP->HP = hp;
            m_brotherM->HP = hp;
            break;
        case 13:
            ChangeAction(11, 2, 4);
            br->affectType = 0;
            cheatHP = 0;
            break;
        case 21: {
            short shp = 6000;

            m_brotherP->SetBaseParam(ccGetBossParam(4), &param);
            m_brotherM->SetBaseParam(ccGetBossParam(4), &param);
            HP = shp;
            maxHP = shp;
            BossParamOf(this)->PP = -1;
            BossParamOf(this)->PPcount = 0;
            BossParamOf(m_brotherP)->PP = -1;
            BossParamOf(m_brotherM)->PP = -1;
            ((ccBossParam*)m_brotherP->personality)->PPcount = 0;
            ((ccBossParam*)m_brotherM->personality)->PPcount = 0;
            m_brotherP->HP = shp;
            m_brotherM->HP = shp;
            m_brotherP->maxHP = shp;
            m_brotherM->maxHP = shp;
            break;
        }
        }
        break;
    case 1: {
        sceVu0FVECTOR hitOffset;
        ccBoss05Brother* p;

        sceVu0CopyVector(hitOffset, br->bodyHit.offset);
        if (br != m_brotherP) {
            p = m_brotherP;
        }
        else {
            p = m_brotherM;
        }

        p->m_bTransInvOffset = 1;
        sceVu0CopyVector(p->m_invOffset, hitOffset);
        break;
    }
    case 5:
        if (m_brotherP->GetSendMsgFlag(msg) && m_brotherM->GetSendMsgFlag(msg)) {
            sceVu0FVECTOR vp;
            sceVu0FVECTOR cp;

            sceVu0CopyVector(m_prevPos, pos);
            sceVu0CopyVector(pos, targetPos);
            sceVu0CopyVector(vp, pos);
            CalcEffectCameraPos(vp, 1500.0f, cp);
            cp[2] += 100.0f;
            vp[2] += 200.0f;
            cameraSetPos(cp, 3);
            cameraSetView(vp, 3);
            m_brotherP->m_sendMsgFlag[msg] = 0;
            m_brotherM->m_sendMsgFlag[msg] = 0;
        }
        break;
    case 6:
        if (m_brotherP->GetSendMsgFlag(msg) && m_brotherM->GetSendMsgFlag(msg)) {
            changeCamera(2);
            UnlockPlayer();
            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            ChangeNextPattern();
        }
        break;
    case 7:
        if (m_brotherP->GetSendMsgFlag(msg) && m_brotherM->GetSendMsgFlag(msg)) {
            int tbl[4] = { 0xC8, 0xD4, 0xE8, 0x108 };

            if (ccCheckTarget(targetChar) && !targetChar->condition.dead) {
                if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
                ccItemSkillRequest(m_brotherM, targetChar, tbl[abs(ccRand() & 3)], 0);
            }

            m_brotherP->m_sendMsgFlag[msg] = 0;
            m_brotherM->m_sendMsgFlag[msg] = 0;
        }
        break;
    case 2:
        if (m_brotherP->GetSendMsgFlag(msg) && m_brotherM->GetSendMsgFlag(msg)) {
            UnlockPlayer();
            m_brotherP->EntryCmndTarget();
            ShowCommandTarget(m_brotherM);
            m_brotherP->m_sendMsgFlag[msg] = 0;
            m_brotherM->m_sendMsgFlag[msg] = 0;
            ChangeNextPattern();
        }
        break;
    case 4:
        if (m_brotherP->GetSendMsgFlag(msg) && m_brotherM->GetSendMsgFlag(msg)) {
            OnExit();
            m_brotherP->m_sendMsgFlag[msg] = 0;
            m_brotherM->m_sendMsgFlag[msg] = 0;
        }
        break;
    case 3:
        if (br == m_brotherP) {
            m_brotherM->EntryAffect(br, 5, 0, 0, 0);
        }
        else {
            m_brotherP->EntryAffect(br, 5, 0, 0, 0);
        }
        break;
    }
}

ccBoss05Brother::ccBoss05Brother()
{
    m_parent = 0;
    memset(m_sendMsgFlag, 0, sizeof(m_sendMsgFlag));
}

ccBoss05Brother::~ccBoss05Brother()
{
    delete anmw;
    anmw = 0;
    delete anm;
    anm = 0;
}

// Boss-local offset; id 1 is the minus brother
void ccBoss05Brother::Init(ccBoss05* _master, float* offset, int id)
{
    ENTRYAFTERIMAGE_T* t;
    SetMaster(_master, id);
    if (!id) {
        SetBaseParam(ccGetBossParam(40), &param);
    }
    else {
        SetBaseParam(ccGetBossParam(41), &param);
    }

    SetBrotherPos(this, offset);
    _master->TransPosB2W(pos, offset);

    if (id & 1) {
        actAnmTbl = boss05SlaveAnmTbl2;
    }
    else {
        actAnmTbl = boss05SlaveAnmTbl1;
    }

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = base->width;
    bodyHit.height = base->height;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);

    ccsc = ccStream::GetCCSAdrs("x51");

    clump = 0;

    anm = new ccAnm;

    ChangeAction(0, 0, 4);

    anmw = new ccAnm;
    anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);

    m_effDead = 0;
    m_parent = _master;
    m_fRad = 0.0f;
    m_bWaveEnd = 0;
    m_bTransInvOffset = 0;
    m_moveSpdB = 0.0f;
    m_moveDircB = 0.0f;
    m_effDead = 0;
    m_fRadSpd = 0.087266468f;
    m_fRadAccel = 0.17453294f;
    m_bTornadeGenFlag = 0;
    ZERO_VECTOR(m_moveVectorB);
    ZERO_VECTOR(m_dircB);
    ZERO_VECTOR(m_tornadeStartPos);

    ccEntryCmnd(this);

    InitAfterImage(anm, 30);

    t = &m_ai;
    t->maxFrame = 30.0f;

    t->color = -1;
    t->colorAlpha = 50.0f;
    t->colorSpd = 0.0f;
    t->transparency = 0.5f;
    t->transSpd = (t->transparency - 1.0f) / t->maxFrame;
}

// Moves in boss-local space, then converts to world
void ccBoss05Brother::Move()
{
    float spdB;
    float moveDircB;
    sceVu0FMATRIX mat;
    ccBoss05* parent;
    float spd;
    float dt = PC_DtScale();
    sceVu0FVECTOR mv;

    parent = (ccBoss05*)master;

    // Online: the server's next action can end a wave (4, 13) while they still fly back to the boss, which
    // only the wave's last step stops: they flew on for good, tens of thousands of units out. The rest of
    // the way back to their circle here.
    if (PC_BossFollows(parent) && actNum != 4 && actNum != 13) {
        constexpr float kCircle = 300.0f, kBack = 50.0f;
        m_moveSpdB = 0.0f;
        m_sendMsgFlag[2] = 0; // (one back, the other not: the next wave would end at its first)
        const float r = sqrtf(m_posB[0] * m_posB[0] + m_posB[1] * m_posB[1]);
        if (r > kCircle) {
            const float to = r - kBack * dt > kCircle ? r - kBack * dt : kCircle;
            m_posB[0] *= to / r;
            m_posB[1] *= to / r;
        }
    }

    spdB = m_moveSpdB * dt;
    moveDircB = m_moveDircB;

    if (0.0f != spdB) {
        m_posB[0] += spdB * sinf(moveDircB);
        m_posB[1] -= spdB * cosf(moveDircB);
    }
    sceVu0UnitMatrix(mat);
    sceVu0ScaleVector(mv, m_moveVectorB, dt);
    sceVu0TransMatrix(mat, mat, mv);
    sceVu0ApplyMatrix(m_posB, mat, m_posB);

    parent->TransPosB2W(pos, m_posB);

    ccTransPosW2P(posP, pos);

    if (moveSpd != 0.0f) {
        spd = moveSpd * dt;
        posP[0] += spd * sinf(moveDirc);
        posP[1] -= spd * cosf(moveDirc);
    }

    sceVu0ScaleVector(mv, moveVector, dt);
    sceVu0AddVector(posP, posP, mv);
    ccTransPosP2W(pos, posP);

    if (m_bTransInvOffset) {
        sceVu0SubVector(pos, pos, m_invOffset);
        sceVu0SubVector(posP, posP, m_invOffset);
        m_bTransInvOffset = 0;
    }
}

void ccBoss05Brother::Main()
{
    ccBoss::Main();
    if (!PC_IsFixedTick()) {
        return;
    }

    condition.hold = 0;

    if (m_parent->lockPlayer && ((ccBossParam*)personality)->PPcount > 0) {
        ((ccBossParam*)personality)->PPcount++;
    }
}

void ccBoss05Brother::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;
    case 12:

        OnThinkEpitaph();
        break;
    case 4:

        OnThinkWave();
        break;
    case 21:

        OnThinkTornade();
        break;
    case 14:

        OnThinkDead();
        break;
    case 13:

        OnThinkEpitaphWave();
        break;
    }
}

// Circles the boss, one degree per frame
void ccBoss05Brother::OnThinkNeutral()
{
    float centerDirc;
    sceVu0FVECTOR vm;
    ccBoss05* parent;
    sceVu0FMATRIX mat;
    parent = (ccBoss05*)master;

    moveSpd = 0.0f;
    if (stop || condition.hold) {
        m_sendMsgFlag[3] = 1;
        m_parent->SendMessage(this, 3);
    }
    else {
        sceVu0CopyVector(vm, parent->posP);
        centerDirc = ccGetDirc(posP, vm);

        ccSetDirc(&dirc[2], centerDirc, 0x100);

        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, 0.017453292f);
        sceVu0ApplyMatrix(m_posB, mat, m_posB);
        m_posB[3] = 1.0f;
    }
}

void ccBoss05Brother::OnThinkEpitaph()
{
    float centerDirc;
    sceVu0FVECTOR vm;
    ccBoss05* parent;
    sceVu0FMATRIX mat;
    parent = (ccBoss05*)master;

    moveSpd = 0.0f;
    sceVu0CopyVector(vm, parent->posP);
    centerDirc = ccGetDirc(posP, vm);
    ccSetDirc(&dirc[2], centerDirc, 0x100);
    if (stop || condition.hold) {
        m_sendMsgFlag[3] = 1;
        m_parent->SendMessage(this, 3);
    }
    else {
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrixZ(mat, mat, 0.017453292f);
        sceVu0ApplyMatrix(m_posB, mat, m_posB);
        m_posB[3] = 1.0f;
    }
}

// Moves out, circles half a turn, casts the wave, returns
void ccBoss05Brother::OnThinkEpitaphWave()
{
    int aws = 0;
    ccBoss05* parent;
    sceVu0FVECTOR mposP;
    sceVu0FMATRIX mat;
    float rad;
    float centerDircB;
    float centerDircI;
    float centerDistB;
    parent = (ccBoss05*)master;

    sceVu0CopyVector(mposP, parent->posP);

    centerDircB = ccGetDirc(posP, mposP);
    centerDircI = ccGetDirc(mposP, posP);
    centerDistB = ccGetDist(posP, mposP);

    sceVu0UnitMatrix(mat);

    switch (actProccess) {
    case 0:
        m_fRadius = 20.0f;
        m_fRad = 0.0f;
        sceVu0CopyVector(m_prevPosB, m_posB);
        anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);

        EraseCmndTarget();
        OffBodyHit();

        actProccess++;
        break;
    case 1:

        if (centerDistB > 500.0f) {
            m_moveSpdB = 0.0f;

            if (actCount++ == 30) {
                actProccess++;
                actCount = 0;
                sceVu0CopyVector(m_prevPosB, m_posB);
            }
        }
        else {
            m_moveDircB = centerDircI;
            m_moveSpdB = 50.0f;
        }

        break;
    case 2:

        if (actCount++ == 5) {
            actCount = 0;

            EntryAfterImage(&m_ai);
        }

        moveSpd = 0.0f;
        m_fRad += 0.087266468f;
        rad = m_fRad;
        if (rad < -3.1415927f) {
            rad += 6.2831855f;
        }
        if (rad > 3.1415927f) {
            rad -= 6.2831855f;
        }
        if (m_fRad > 3.1415927f) {
            actProccess++;
            actCount = 0;
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_ex5xact", 0), 0);
        }
        sceVu0RotMatrixZ(mat, mat, rad);
        sceVu0ApplyMatrix(m_posB, mat, m_prevPosB);

        break;
    case 3:

        if (anm->frameNow == 15) {
            ccSeOn3D(0xDF, pos);
        }
        else if (anm->frameNow == 35) {
            ccSeOn3D(0xE0, pos);
        }
        else if (anm->frameNow >= 40) {
            aws = anmw->AnimateForward();
            anmw->frameSpd = 0x200;
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            DrawParts(anmw, 0);
            PcKeepThinkParts(anmw, 0);
            if (anm->frameNow == 55) {
                ccBossSkillDamage(this, pos, 18);
            }
        }
        if (anmStatus && aws) {
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(actAnmTbl[12], 0), 0);
            actProccess++;
            actCount = 0;
        }
        break;
    case 4:

        if (actCount++ >= 15) {
            m_moveSpdB = 50.0f;
            m_moveDircB = centerDircB;

            if (centerDistB <= 300.0f) {
                m_bWaveEnd = 1;
                m_sendMsgFlag[2] = 1;
                m_parent->SendMessage(this, 2);
                actProccess++;
                actCount = 0;
                m_moveSpdB = 0.0f;

                EntryCmndTarget();
            }
        }
        break;
    }
}

static inline float& TornadeAngleOf(ccBoss05Brother* brother)
{
    return brother->m_fRad;
}

// Fades out and in, then spins around the boss ever faster
void ccBoss05Brother::OnThinkTornade()
{
    sceVu0FVECTOR mpP;
    float dircB;
    sceVu0CopyVector(mpP, m_parent->posP);
    dircB = ccGetDirc(posP, mpP);

    dirc[2] = dircB;

    switch (actProccess) {
    case 0:

        if (actCount++ >= 15) {
            float t;

            if (actCount == 16) {
                ccSeOnNote(0x39, 0x37);
            }

            t = GetSetTransparency();
            t -= 0.033333335f;
            if (t <= 0.0f) {
                m_sendMsgFlag[5] = 1;
                m_parent->SendMessage(this, 5);

                t = 0.0f;

                actCount = 0;
                actProccess++;
            }
            SetTransparencyOf(this, t);

            m_fRad = 0.0f;
            m_fRadSpd = 0.008726646f;
            m_fRadAccel = 0.0034906587f;
            m_bTornadeGenFlag = 0;
        }
        break;
    case 1:

        if (actCount++ >= 15) {
            float t;
            if (actCount == 16) {
                ccSeOnNote(0x39, 0x37);
            }

            t = GetSetTransparency();
            t += 0.033333335f;

            if (t > 1.0f) {
                t = 1.0f;
                actCount = 0;
                actProccess++;
            }
            SetTransparencyOf(this, t);
        }

        break;
    case 2:

        if (actCount++ < 211) {
            sceVu0FMATRIX mat;
            float rad;

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, TornadeAngleOf(this));
            sceVu0ApplyMatrix(m_posB, mat, m_posB);

            rad = m_fRadSpd;
            if (rad < -3.1415927f) {
                rad += 6.2831855f;
            }
            else if (rad > 3.1415927f) {
                rad -= 6.2831855f;
            }
            m_fRad = rad;

            rad = m_fRadSpd;
            rad += m_fRadAccel;
            if (rad >= 0.7853982f) {
                rad = 0.7853982f;
            }
            if (actCount == 120 && !m_bTornadeGenFlag) {
                m_bTornadeGenFlag = 1;

                m_sendMsgFlag[7] = 1;
                m_parent->SendMessage(this, 7);
            }
            m_fRadSpd = rad;

            switch (actCount) {
            case 32:
            case 52:
            case 72:
            case 87:
            case 99:
            case 111:
            case 121:
            case 130:
            case 139:
            case 146:
            case 152:
            case 157:
            case 162:
            case 167:
            case 171:
            case 175:
            case 179:
            case 182:
            case 186:
            case 190:
            case 193:
            case 197:
            case 201:
            case 204:
            case 207:
            case 211:
                ccSeOnNote(0xA9, 0x37);
                break;
            }
        }
        else {
            actProccess++;
            m_sendMsgFlag[6] = 1;
            m_parent->SendMessage(this, 6);
        }
        break;
    }
}

// OnThinkEpitaphWave with afterimages and per-brother animations
void ccBoss05Brother::OnThinkWave()
{
    int aws = 0;
    ccBoss05* parent;
    sceVu0FVECTOR mposP;
    sceVu0FMATRIX mat;
    float rad;
    float centerDircB;
    float centerDircI;
    float centerDistB;
    parent = (ccBoss05*)master;

    sceVu0CopyVector(mposP, parent->posP);

    centerDircB = ccGetDirc(posP, mposP);
    centerDircI = ccGetDirc(mposP, posP);
    centerDistB = ccGetDist(posP, mposP);

    sceVu0UnitMatrix(mat);

    switch (actProccess) {
    case 0:

        m_fRadius = 20.0f;
        m_fRad = 0.0f;
        sceVu0CopyVector(m_prevPosB, m_posB);
        anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);

        EraseCmndTarget();
        OffBodyHit();

        actProccess++;
        break;
    case 1:

        if (centerDistB > 500.0f) {
            m_moveSpdB = 0.0f;

            if (actCount++ == 30) {
                actProccess++;
                actCount = 0;
                sceVu0CopyVector(m_prevPosB, m_posB);

                ccSeOn3DNote(0x39, pos, 0x37);
            }
        }
        else {
            m_moveDircB = centerDircI;
            m_moveSpdB = 50.0f;
        }

        break;
    case 2:

        if (!(actCount++ & 3)) {
            EntryAfterImage(&m_ai);

            if (actCount == 1) {
                ccSeOn3D(0xE5, pos);
            }
        }
        moveSpd = 0.0f;
        m_fRad += 0.087266468f;
        rad = m_fRad;
        if (rad < -3.1415927f) {
            rad += 6.2831855f;
        }
        if (rad > 3.1415927f) {
            rad -= 6.2831855f;
        }
        if (m_fRad > 3.1415927f) {
            actProccess++;
            actCount = 0;
            if (!CheckSlaveID()) {
                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_ex51act2", 0), 0);
            }
            else {
                anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF("ANM_ex52act2", 0), 0);
            }
        }
        sceVu0RotMatrixZ(mat, mat, rad);
        sceVu0ApplyMatrix(m_posB, mat, m_prevPosB);

        break;
    case 3:

        if (anm->frameNow == 15) {
            ccSeOn3D(0xDF, pos);
        }
        else if (anm->frameNow == 35) {
            ccSeOn3D(0xE0, pos);
        }

        else if (anm->frameNow >= 40) {
            aws = anmw->AnimateForward();
            anmw->frameSpd = 0x200;
            anmw->SetMatrix_PosRotZYX(pos, dirc);
            DrawParts(anmw, 0);
            PcKeepThinkParts(anmw, 0);
            if (anm->frameNow == 55) {
                ccBossSkillDamage(this, pos, 18);
            }
        }
        if (anmStatus && aws) {
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(actAnmTbl[0], 0), 0);
            actProccess++;
            actCount = 0;
        }
        break;
    case 4:

        if (actCount++ >= 15) {
            m_moveSpdB = 50.0f;
            m_moveDircB = centerDircB;

            if (centerDistB <= 300.0f) {
                m_bWaveEnd = 1;
                m_sendMsgFlag[2] = 1;
                m_parent->SendMessage(this, 2);
                actProccess++;
                actCount = 0;
                m_moveSpdB = 0.0f;

                EntryCmndTarget();
                OnBodyHit();
            }
        }
        break;
    }

    ccSetDirc(&dirc[2], m_moveDircB, 0x100);
}

void ccBoss05Brother::OnThinkDead()
{
    switch (actProccess) {
    case 0:
        m_effDead = ccGetBossEffAdrs(ccBossEffDeadCreate(pos, pos, 0));

        ccDeleteCmnd(this);

        actProccess++;

        break;

    case 1:
        if (!IsBossEffValid(m_effDead)) {
            m_sendMsgFlag[4] = 1;
            m_parent->SendMessage(this, 4);

            OnExit();

            m_effDead = 0;

            actProccess++;
        }
        break;
    }
}

// Follows the boss's action change
void ccBoss05Brother::Order(int on)
{
    switch (on) {
    case 0:
    case 15:
        ChangeAction(0, 1, 4);
        break;
    case 4:

        m_bWaveEnd = 0;
        anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);
        ChangeAction(4, 3, 4);
        break;
    case 3:
    case 5:

        ChangeAction(15, 3, 4);
        break;
    case 14:

        ChangeAction(14, 3, 4);
        break;
    case 21:

        ChangeAction(21, 3, 4);
        break;
    case 12:

        ChangeAction(12, 3, 4);
        break;
    default:

        ChangeAction(on, 3, 4);
        break;
    }
}

// Reports hits to the boss, except holds (13) in the epitaph
void ccBoss05Brother::Affect()
{
    if (affectType == 13) {
        if (!CheckEpitaph()) {
            m_sendMsgFlag[0] = 1;
            m_parent->SendMessage(this, 0);
        }
    }
    else {
        m_sendMsgFlag[0] = 1;
        m_parent->SendMessage(this, 0);
    }
    switch (affectType) {
    case 1:
    case 3:

        switch (base->id) {
        case 40:
            if (ccSkillCheckType(affectParam[1]) == 0) {
                ccEffectElement* eff;
                sceVu0FVECTOR v;
                eff = effResistantShield(this, 0, -1);
                if (eff) {
                    sceVu0CopyVector(v, eff->m_scale);
                    v[0] *= 0.5f;
                    v[2] *= 1.3f;
                    sceVu0CopyVector(eff->m_scale, v);

                    sceVu0CopyVector(v, eff->m_offset);

                    v[2] += 200.0f;
                    sceVu0CopyVector(eff->m_offset, v);
                }
            }
            break;
        case 41:

            if (ccSkillCheckType(affectParam[1]) == 1) {
                ccEffectElement* eff;
                sceVu0FVECTOR v;
                eff = effResistantShield(this, 1, -1);
                if (eff) {
                    sceVu0CopyVector(v, eff->m_scale);
                    v[0] *= 0.5f;
                    v[2] *= 1.3f;
                    sceVu0CopyVector(eff->m_scale, v);

                    sceVu0CopyVector(v, eff->m_offset);

                    v[2] += 200.0f;
                    sceVu0CopyVector(eff->m_offset, v);
                }
            }
            break;
        }

        if (!checkPartyAnnihilation() && !compulsionGameOver) {
            ccEntryFlyFontNew(2, GetAffectParam(0), pos, this, 1.0f, 1.0f);

            ccHitMarkDisp(this, GetAffectPerson());
        }

        break;
    case 5:

        stop = 1;
        break;
    case 6:

        stop = 0;
        break;
    }
}

void ccBoss05Brother::OnExit()
{
    exit = 1;
    ccDeleteCmnd(this);
    OffBodyHit();
}

#include <string.h>
static ccBoss05* pc_gorre(ccTscb* t)
{
    if (!t || !t->name || strcmp(t->name, "BOSS05") != 0 || t->param[0] || !t->param[1]) {
        return 0;
    }
    return t->GetPointer<ccBoss05>(1);
}

// What the server's Gorre chose (boss.rs `hint`): 4 its skill attack's or magic's spell, 6
// whether its brothers are targets.
void PC_Boss05Hint(ccTscb* t, int kind, int a)
{
    ccBoss05* bs = pc_gorre(t);
    if (!bs) {
        return;
    }
    switch (kind) {
    case 4:
        bs->m_skillID = a;
        break;
    case 6:
        for (ccBoss05Brother* br : { bs->m_brotherP, bs->m_brotherM }) {
            if (br->CheckExit()) {
                continue;
            }
            if (a) {
                br->EntryCmndTarget();
            }
            else {
                br->EraseCmndTarget();
            }
        }
        break;
    }
}

// Which of the story's Gorre's brothers c is (-1: none), and brother n.
int PC_Boss05PartOf(ccTscb* t, ccChar* c)
{
    ccBoss05* bs = pc_gorre(t);
    if (!bs || !c) {
        return -1;
    }
    return c == (ccChar*)bs->m_brotherP ? 0 : c == (ccChar*)bs->m_brotherM ? 1 : -1;
}

ccChar* PC_Boss05PartChar(ccTscb* t, int n)
{
    ccBoss05* bs = pc_gorre(t);
    return !bs ? 0 : n == 0 ? (ccChar*)bs->m_brotherP : n == 1 ? (ccChar*)bs->m_brotherM : 0;
}

// The brothers show the server's HP and gauge (the copy's boss has them: kBossState, kBossGauge).
void PC_Boss05Sync(ccTscb* t)
{
    ccBoss05* bs = pc_gorre(t);
    if (!bs) {
        return;
    }
    for (ccBoss05Brother* br : { bs->m_brotherP, bs->m_brotherM }) {
        br->HP = bs->HP;
        br->maxHP = bs->maxHP;
        ((ccBossParam*)br->personality)->PP = ((ccBossParam*)bs->personality)->PP;
        ((ccBossParam*)br->personality)->PPcount = ((ccBossParam*)bs->personality)->PPcount;
    }
}

#include "pc_text.h"
#include "source/boss05_registry.inc"
