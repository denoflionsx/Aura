
#include "libvu0.h"
#include "math.h"
#include "stdlib.h"
#include "string.h"
#include "source/eventarea.h"
#include "source/boss.h"
#include "source/bosscam.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/common.h"
#include "source/effect.h"
#include "source/gamectrl.h"
#include "source/menu.h"
#include "source/particle.h"
#include "source/party.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/skillparam.h"
#include "source/sndlib.h"
#include "source/world_man.h"
#include "source/efftblB.h"
#include "system/fade.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libhit.h"
#include "system/libccs2.h"
#include "system/system.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"
#include "source/effect2.h"
#include "source/bosseff.h"
#include "source/enesub.h"
#include <iterator>

inline void SetTexMod(ccParticleGenerator* gp, signed short m)
{
    gp->pTexMod = m;
}

class ccLeafMark : public ccAnimateObject {
public:
    /* 0x130 */ ccParticleGenerator* m_gpSmoke;
    /* 0x134 */ ccParticleGenerator* m_gpSmoke2;
    /* 0x138 */ int m_forbid;
    /* 0x13C */ int m_bInitAtOnce;

    ccLeafMark();
    ~ccLeafMark();
    void SetPause(int sw)
    {
        ccParticleGenerator* gp;

        gp = m_gpSmoke;
        gp->pauseFlag = sw;
        gp = m_gpSmoke2;
        gp->pauseFlag = sw;
    }

    void SetForbid(int sw)
    {
        if (m_bInitAtOnce) {
            m_forbid = sw;
            SetPause(sw);
        }
    }

    void Draw();
    void InitAtOnce();
}; /* size 0x140 */

class DRAWSTATUS {
public:
    /* 0x00 */ float alpha;
    /* 0x04 */ float baseAlpha;
    /* 0x08 */ float alphaSpd;
    /* 0x0C */ float scaleMax;
    /* 0x10 */ float scaleSpd;
    /* 0x14 */ float scale;
}; /* size 0x18 */

#include <string.h>
// mmo-server (milestone 7f): a copy of the Magus the server runs (boss.cpp PC_BossFollows) makes
// no decisions: the server's actions come through ChangeAction, its place through
// net_enemies.cpp, and its leaves' orders through PC_Boss03Leaf (kBossLeaf). Kite's hits on a
// leaf go to the server (PC_Boss03LeafOf), which says what lands and when one breaks.
bool PC_BossFollows(ccBoss* b);

class ccBoss03LeafExplode {
public:
    /* 0x00 */ ccStream* ccs;
    /* 0x04 */ ccEffObj* m_eff;
    /* 0x08 */ ccObj* m_exp;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR dirc;
    /* 0x30 */ DRAWSTATUS m_stEff;
    /* 0x48 */ DRAWSTATUS m_stExp;

    ccBoss03LeafExplode();
    virtual ~ccBoss03LeafExplode();
    void Init();
    int Draw();
    void SetMatrix_PosRotZYX(float* _pos, float* _rot);
}; /* size 0x70 */

class ccBoss03LaserShock {
public:
    /* 0x00 */ ccStream* m_ccs;
    /* 0x04 */ ccObj* obj;
    /* 0x08 */ ccEffObj* eff;
    /* 0x0C */ ccObj* leaf;
    /* 0x10 */ sceVu0FVECTOR dirc;
    /* 0x20 */ sceVu0FVECTOR basePos;
    /* 0x30 */ int m_index;
    /* 0x34 */ float transparency;
    /* 0x38 */ int m_bDraw;
    /* 0x3C */ int m_actCount;

    ccBoss03LaserShock();
    ~ccBoss03LaserShock();
    void Init(ccObj* o, ccObj* l, int idx);
    void SetDirc(float* d);
    float Draw();
}; /* size 0x40 */

class ccBoss03Leaf : public ccBoss {
public:
    /* 0x29350 */ ccObj* m_objLeaf;
    /* 0x29354 */ ccObj* m_objLight;
    /* 0x29358 */ ccClump* m_cmpLeaf;
    /* 0x2935C */ ccEffObj* m_effExp;
    /* 0x29360 */ ccClump* m_cmpShock;
    /* 0x29370 */ ccLeafMark m_leafMarker;
    /* 0x294B0 */ ccAnimateObject m_animateBlink;
    /* 0x295E0 */ ccBoss03LeafExplode m_exp;
    /* 0x29650 */ ccParticleGenerator* m_charge;
    /* 0x29660 */ ENTRYAFTERIMAGE_T m_eai;
    /* 0x296B0 */ int m_actCnt;
    /* 0x296B4 */ int m_bAnmEnd;
    /* 0x296B8 */ int m_expCntr;
    /* 0x296BC */ float m_expAlpha;
    /* 0x296C0 */ float m_expAlphaSpd;
    /* 0x296C4 */ float m_expBaseAlpha;
    /* 0x296C8 */ float m_expScale;
    /* 0x296CC */ float m_expScaleSpd;
    /* 0x296D0 */ sceVu0FVECTOR m_vecRot;
    /* 0x296E0 */ sceVu0FMATRIX m_matDrop;
    /* 0x29720 */ sceVu0FMATRIX m_matLeaf;
    /* 0x29760 */ sceVu0FMATRIX m_matScale;
    /* 0x297A0 */ sceVu0FMATRIX m_matExp;
    /* 0x297E0 */ int m_bPrepareExplode;
    /* 0x297E4 */ int m_bDrop;
    /* 0x297E8 */ int m_blinkInterval;
    /* 0x297EC */ int m_blinkBaseTime;
    /* 0x297F0 */ int m_bBlink;
    /* 0x297F4 */ int m_bExplode;
    /* 0x297F8 */ float m_fShockScale;
    /* 0x297FC */ float m_transparency;
    /* 0x29800 */ float m_transSpd;
    /* 0x29804 */ float m_exitAlpha;

    static ccStream* cmn_ccsc;

    ccBoss03Leaf();
    void PreDrawAnm();
    void Main();
    void OnExit();
    void ChangeAction(short act, short forbid, int af);
    void Move();
    ~ccBoss03Leaf();
    void DeadEffect();
    void OnThinkDie();
    void Init();
    void OnThinkDrop();
    void OnThinkFire();
    void OnThinkCountDown();
    void OnThinkDestroy();
    void Think();
    void PrepareExplode();
    void StartCountDown();
    void SetDropPos();
    void Order(int n);
    void Affect();
    int CheckBlink();
    void SetBlinkTime(unsigned int t);
    // Fades from t to zero over the animation
    void SetFadeOut(float t)
    {
        m_transparency = t;
        m_transSpd = t / anm->GetAnmFrameMax();
    }
    void RedrawThinkEff()
    {
        if (actNum == 22) {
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
                font->MakeSignedNum(2, (slong)((m_expCntr + 29) / 30.0f));
            }

            sceVu0CopyVector(m_leafMarker.m_pos, pos); // the marker's smoke follows the leaf
        }
    }
}; /* size 0x29810 */

class ccBoss03 : public ccBoss {
public:
    /* 0x29350 */ ccClump* m_clumpx;
    /* 0x29354 */ ccClump* m_clumpw;
    /* 0x29358 */ ccAnm* m_anmw;
    /* 0x2935C */ ccEffObj* m_effShock;
    /* 0x29360 */ ENTRYAFTERIMAGE_T m_aiLaser;
    /* 0x293B0 */ ccBossAfterImageManager m_aiMngr;
    /* 0x52400 */ ccIBossEff* m_effDead;
    /* 0x52410 */ ccAnimateObject m_animateDead;
    /* 0x52540 */ ccAnimateObject m_animateChase;
    /* 0x52670 */ ENTRYAFTERIMAGE_T m_eai;
    /* 0x526C0 */ int m_actCnt;
    /* 0x526C4 */ int m_atkCount[3];
    /* 0x526D0 */ int m_bIsNeutralAnm;
    /* 0x526D4 */ int m_atkWait;
    /* 0x526D8 */ float m_fPrevRise;
    /* 0x526DC */ int m_laserFlash;
    /* 0x526E0 */ unsigned int m_growInterval;
    /* 0x526E4 */ int m_bEpitaph;
    /* 0x526E8 */ int m_camID;
    /* 0x526EC */ int m_shockIdx;
    /* 0x526F0 */ int m_bPrepareExplodeAll;
    /* 0x526F4 */ int m_bDropping;
    /* 0x526F8 */ int m_breserveLaser;
    /* 0x526FC */ int m_bExplosion;
    /* 0x52700 */ int m_dmgCount;
    /* 0x52704 */ int m_bHighDrive;
    /* 0x52708 */ int m_bLaserOnece;
    /* 0x5270C */ int m_bReserveLeafDrop;
    /* 0x52710 */ int m_explodeLeafNum;
    /* 0x52714 */ int m_laserCount;
    /* 0x52718 */ int m_laserChargeSE;
    /* 0x5271C */ int m_leafGrowSE;
    /* 0x52720 */ int m_bDashCenter;
    /* 0x52724 */ int m_stuckCount;
    /* 0x52728 */ int m_stageEffId;
    /* 0x5272C */ int m_bRegrowLeaf;
    /* 0x52730 */ float m_blurRad;
    /* 0x52734 */ float m_blurScale;
    /* 0x52740 */ ccBoss03LaserShock m_laserShock[12];
    /* 0x52A40 */ int m_bNoLeaf;
    /* 0x52A44 */ int m_camCount;
    /* 0x52A50 */ sceVu0FVECTOR m_vecPrevLaser;
    /* 0x52A60 */ sceVu0FVECTOR m_vecPrevDirc;

    static ccBoss03* cmn_thisPtr;

    ccBoss03();
    void ChangeAction(short n, short forbid, int af);
    void CalcCamera();
    void SetupLaserShock();
    void PcCutAction(int next);
    void Action();
    void Think();
    void Slave();
    void PreDrawAnm();
    int CheckEpitaph();
    int ExecPatternIndex(int* tbl, int _index);
    void Affect();
    void Main();
    void SetupLeafObjPtr();
    int _GetLeafIndex(ccSubstSearchTbl* tbl);
    void OnFireEnd();
    ~ccBoss03();
    void OnExitLeaf();
    void OnThinkNeutral();
    void OnThinkEpitaph();
    void OnThinkDataDrain();
    void OnThinkChase();
    void OnThinkEpitaphWave();
    void OnThinkDataDrainAtk();
    void OnThinkNeedle();
    void OnThinkDie();
    void OnThinkReturn();
    void OnThinkStop();
    void OnThinkWander();
    void OnThinkDash();
    void OnThinkEscape();
    void OnThinkWave();
    void OnThinkLeafDrop();
    void OnThinkLeafCountDown();
    void OnThinkLeafGrow();
    void OnThinkDmg0();
    void OnThinkDestroyLeaf();
    void OnThinkLaser();
    void OnThinkRise();
    void OnThinkFall();
    void Move();
    void HideDroppedLeaves(ccAnm* a);
    void OnThinkDashCenter();
    void OnThinkItemSkill();
    void RedrawThinkEff()
    {
        // OnThinkWave's wave (primed: stepped since SetAnm).
        if (actNum == 4 && actProccess == 1 && m_anmw->primed) {
            m_anmw->SetMatrix_PosRotZYX(pos, dirc);
            worldman->SetActiveLayer(3);
            m_anmw->Draw();
            worldman->SetActiveLayer(5);
        }
    }
    // Revives the first resting leaf; returns its slave ID or -1
    int EntryLeaf(int on)
    {
        int id = -1;
        ccBoss03Leaf* leaf = (ccBoss03Leaf*)slaveCtrl[0];
        int i;
        if (PC_BossFollows(this)) {
            return -1; // (a server's Magus: its leaves' orders come from there, PC_Boss03Leaf)
        }

        for (i = 0; i < slaveNum[0]; i++) {
            if (!leaf->m_bDrop) {
                leaf->m_actCnt = 0;
                leaf->OffExit();
                leaf->Order(on);
                id = leaf->CheckSlaveID();
                break;
            }

            leaf++;
        }

        return id;
    }
}; /* size 0x52A70 */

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

static inline int StopCount(signed short t)
{
    return t;
}

static inline void NotifyLeafExit(ccBoss03* m)
{
    if (!m->CheckEpitaph()) {
        m->OnExitLeaf();
    }
}

ccStream* ccBoss03Leaf::cmn_ccsc;
ccBoss03* ccBoss03::cmn_thisPtr;

static int boss03EpitaphActTbl[28] = {
    3, 2, 30, 10, 3, 2, 30, 4, 2, 30, 1, 2, 30, 3, 2, 30, 14, 6, 1500, 2, 30, 4, 2, 30, 1, 2, 30, -1,
};
static const char* Boss03AnmTbl[34] = {
    "ANM_ex31nut0",
    0,
    0,
    0,
    "ANM_ex31atc3",
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    "ANM_ex3xnut0",
    "ANM_ex3xatc0",
    "ANM_ex3xdea0",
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
    "ANM_ex31atc2",
    "ANM_ex31grow",
    0,
    0,
    0,
    0,
    0,
    0,
    0,
};

static void ccThBoss03Delete(void* bs)
{
    delete (ccBoss03*)bs;
}

void ccThBoss03(ccTscb* tscb)
{
    ccBoss03* bs;
    tscb->name = "BOSS03";

    bs = new ccBoss03;

    SetDeleteFunc(tscb, ccThBoss03Delete, bs);

    tscb->SetParam(1, bs);
    do {
        tscb->Breath(1);
        font->SetType(0);

        bs->Main();
    } while (!bs->CheckExit());

    for (tscb->param[0] = 1;;) {
        tscb->Breath(1);
    }
}

ccBoss03::ccBoss03()
{
    ccBoss03Leaf* slv;
    int i;
    SetBaseParam(ccGetBossParam(2), &param);

    actAnmTbl = Boss03AnmTbl;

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

    ccsc = ccStream::GetCCSAdrs("x31");

    clump = 0;

    m_clumpx = 0;

    m_clumpw = 0;

    anm = new ccAnm;

    m_anmw = new ccAnm;

    m_actCnt = 0;
    m_growInterval = 0;
    m_bEpitaph = 0;
    m_camID = 1;
    m_bDropping = 0;
    m_laserFlash = -1;
    m_breserveLaser = 0;
    m_bExplosion = 0;
    m_bPrepareExplodeAll = 0;
    m_bHighDrive = 0;
    m_bLaserOnece = 0;
    m_laserCount = 0;
    memset(m_atkCount, 0, sizeof(m_atkCount));
    m_atkWait = abs(ccRand() & 0x1F);
    SetStopTime(0);
    m_dmgCount = 100;
    m_bReserveLeafDrop = 0;
    m_bRegrowLeaf = 0;
    m_explodeLeafNum = 0;
    m_leafGrowSE = -1;
    m_bDashCenter = 0;
    m_stuckCount = 0;
    m_stageEffId = -1;
    cmn_thisPtr = this;

    m_bNoLeaf = 0;

    ccBoss03Leaf::cmn_ccsc = ccscEff;
    slaveNum[0] = 12;
    slaveCtrl[0] = new ccBoss03Leaf[12];
    slv = (ccBoss03Leaf*)slaveCtrl[0];
    for (i = 0; i < 12; i++) {
        slv->SetMaster(this, i);
        slv++;
    }

    ccEntryCmnd(this);
    ChangeAction(0, 3, 4);
    {
        ENTRYAFTERIMAGE_T ai;
        ai.color = 0xFFFFFF;
        ai.colorAlpha = 100.0f;
        ai.colorSpd = 0.0f;
        ai.maxFrame = 60.0f;
        ai.transparency = 0.5f;
        ai.transSpd = (ai.transparency - 1.0f) / ai.maxFrame;
        memcpy(&m_aiLaser, &ai, sizeof(ENTRYAFTERIMAGE_T));
    }
    {
        ENTRYAFTERIMAGE_T* t = &m_eai;
        t->maxFrame = 20.0f;
        t->color = -1;
        t->colorAlpha = 100.0f;
        t->colorSpd = 0.0f;
        t->transparency = 1.0f;
        t->transSpd = -0.05f;
    }
    InitBossEffect(64);
    InitCenterPos();
    InitStageEffect();
    InitAfterImage(anm, 5);

    bossBlur->Enable();
    bossBlur->SetAbgr(0x48808080);
    bossBlur->SetScale(1.01f);
    m_blurRad = 0.0f;
    m_blurScale = 1.005f;

    SetPatternTbl(boss03EpitaphActTbl);

    m_bReserveLeafDrop = 1;
}

ccBoss03::~ccBoss03()
{
    cmn_thisPtr = 0;
    delete anm;
    delete m_anmw;

    delete[] (ccBoss03Leaf*)slaveCtrl[0];
}

// After-images hide the dropped leaves as the body does
static void HideDroppedLeavesCB(ccAnm* a)
{
    if (ccBoss03::cmn_thisPtr) {
        ccBoss03::cmn_thisPtr->HideDroppedLeaves(a);
    }
}

void ccBoss03::HideDroppedLeaves(ccAnm* a)
{
    if (!CheckEpitaph() && actNum != 26) {
        ccBoss03Leaf* leaf;
        leaf = (ccBoss03Leaf*)slaveCtrl[0];
        if (leaf->m_objLeaf) {
            int i;
            for (i = 0; i < 12; i++) {
                if (leaf->m_bDrop) {
                    SetFrameTransparency((ccCoord*)GetSubst(a, leaf->m_objLeaf->index->name), 0.0f);
                }
                leaf++;
            }
        }

        leaf = (ccBoss03Leaf*)slaveCtrl[0];
        if (leaf->m_objLight) {
            int i;
            for (i = 0; i < 12; i++) {
                if (leaf->m_bDrop) {
                    SetFrameTransparency((ccCoord*)GetSubst(a, leaf->m_objLight->index->name), 0.0f);
                }
                leaf++;
            }
        }
    }
}

inline int ccBoss03::CheckEpitaph()
{
    return m_bEpitaph;
}

void ccBoss03::CalcCamera()
{
    sceVu0FVECTOR vecPos;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR vec;
    float rad;
    sceVu0FVECTOR vecView;
    if (m_camID != 3) {
        return;
    }

    rad = 5.759587f + dirc[2];

    switch (actNum) {
    case 27:

        if (!(rad <= 3.1415927f)) {
            rad -= 6.2831855f;
        }
        if (rad < -3.1415927f) {
            rad += 6.2831855f;
        }

        vec[0] = -pos[0];
        vec[1] = -pos[1];
        vec[2] = -pos[2];
        vec[3] = 1.0f;

        sceVu0UnitMatrix(mat);
        sceVu0TransMatrix(mat, mat, vec);
        sceVu0RotMatrixY(mat, mat, 0.2617994f);
        sceVu0RotMatrixZ(mat, mat, rad);
        sceVu0TransMatrix(mat, mat, pos);

        sceVu0CopyVector(vecPos, pos);
        sceVu0CopyVector(vecView, pos);

        vecPos[0] += 1.0f;
        vecPos[1] += 1.0f;
        vecPos[2] += 1500.0f;

        sceVu0ApplyMatrix(vecPos, mat, vecPos);
        cameraSetPos(vecPos, 3);
        cameraSetView(vecView, 3);

        break;
    case 28: {
        sceVu0FVECTOR cp;
        sceVu0FVECTOR cv;
        sceVu0FVECTOR offset;
        sceVu0FMATRIX mat;

        ZERO_VECTOR(offset);
        sceVu0UnitMatrix(mat);

        offset[0] = 2000.0f;
        sceVu0RotMatrixZ(mat, mat, -1.5707964f);
        sceVu0RotMatrixZ(mat, mat, targetDirc);
        sceVu0ApplyMatrix(offset, mat, offset);
        sceVu0AddVector(cp, pos, offset);

        cp[2] = 100.0f;
        sceVu0CopyVector(cv, pos);

        cameraSetPos(cp, 3);
        cameraSetView(cv, 3);

        break;
    case 25:

        if (actProccess == 0) {
            dirc[2] = centerDirc;

            sceVu0UnitMatrix(mat);
            sceVu0RotMatrixZ(mat, mat, dirc[2]);
            sceVu0CopyVector(vecPos, pos);
            vecPos[0] += 0.1f;
            vecPos[1] -= 1000.0f;
            vecPos[2] = 50.0f;
            sceVu0SubVector(vecPos, vecPos, pos);
            sceVu0ApplyMatrix(vecPos, mat, vecPos);
            sceVu0AddVector(vecPos, vecPos, pos);
            cameraSetPos(vecPos, 3);
            cameraSetView(pos, 3);
        }
        else if (actProccess == 2) {
            if (anm->frameNow < 135 && actCount++ == 15) {
                actCount = 0;
            }
            else if (anm->frameNow == 135) {
                ccChar* pc;
                sceVu0FVECTOR vecView;
                sceVu0CopyVector(m_vecPrevLaser, pos);

                pc = cmndPcRoot;
                sceVu0CopyVector(vecPos, pc->pos);
                pos[0] = vecPos[0];
                pos[1] = vecPos[1];

                ccSetDirc(&dirc[2], centerDirc, 0x100);

                m_camID = 3;

                sceVu0UnitMatrix(mat);
                sceVu0RotMatrixZ(mat, mat, dirc[2]);
                sceVu0CopyVector(vecPos, pos);
                vecPos[0] += 0.1f;
                vecPos[1] -= 1000.0f;
                vecPos[2] = 50.0f;
                sceVu0SubVector(vecPos, vecPos, pos);
                sceVu0ApplyMatrix(vecPos, mat, vecPos);
                sceVu0AddVector(vecPos, vecPos, pos);
                cameraSetPos(vecPos, 3);

                sceVu0CopyVector(vecView, pos);
                vecView[2] = 10.0f;
                cameraSetView(vecView, 3);
                m_camCount = 0;

                m_laserFlash = scFadeDef->EntryFlash3(80, 80, 20, 0x80E0FFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);
            }

            ccRand();
            if (anm->frameNow >= 150) {
                float dr;
                sceVu0FVECTOR vt;
                m_camCount++;

                dr = ccRandF();

                if (dr < -3.1415927f) {
                    dr += 6.2831855f;
                }
                if (!(dr <= 3.1415927f)) {
                    dr -= 6.2831855f;
                }

                sceVu0CopyVector(vt, pos);
                vt[2] = 10.0f;

                vt[2] += 100.0f * sinf(dr);

                cameraSetView(vt, 3);
            }
        }
        break;
    }
    }
}

// Pairs each shock frame, named by angle, with its leaf
void ccBoss03::SetupLaserShock()
{
    ccObj* obj;
    ccBoss03Leaf* leaf = (ccBoss03Leaf*)slaveCtrl[0];
    ccBoss03LaserShock* shock = m_laserShock;
    ccSubstSearchResult res;
    ccChunkIndex* idx;
    const char* c;
    int index, len, i, li;

    if (actNum != 25) {
        return;
    }

    anm->GetSubstAdrs("OBJ_ex31les*", &res);

    for (i = 0; i < std::ssize(res.entries); i++) {
        obj = (ccObj*)res.entries[i].adrs;
        idx = obj->index;

        len = strlen(idx->name);
        c = idx->name + (len - 2);

        // Shock objects end in a two-digit step of five: 00, 05, 10, ... index = value / 5
        index = -1;
        if (c[0] >= '0' && c[0] <= '9' && c[1] >= '0' && c[1] <= '9') {
            const int value = (c[0] - '0') * 10 + (c[1] - '0');
            if (value % 5 == 0 && value / 5 < std::ssize(m_laserShock)) {
                index = value / 5;
            }
        }

        if (index != -1) {
            li = index & 1;
            if (li) {
                li = index - 1;
            }
            else {
                li = index + 1;
            }
            shock[index].Init(obj, leaf[li].m_objLeaf, index);
        }
    }

    m_shockIdx = 0;
}

// Counts the frames the body keeps colliding
void ccBoss03::Move()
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

    bodyHit.SetHitSW(bodyHitSW);
    if (bodyHitSW) {
        sceVu0CopyVector(bodyHit.pos, pos);
        if (bodyHit.CollisionDetection()) {
            bodyHit.offset[2] = 0.0f;
            sceVu0AddVector(pos, pos, bodyHit.offset);
            sceVu0AddVector(posP, posP, bodyHit.offset);
            sceVu0CopyVector(bodyHit.pos, pos);
            if (PC_IsFixedTick()) {
                m_stuckCount++;
            }
        }
        else if (PC_IsFixedTick()) {
            m_stuckCount = 0;
        }
    }
    else if (PC_IsFixedTick()) {
        m_stuckCount = 0;
    }
}

static inline void ReleaseLeafHold(ccBoss03* b)
{
    ccBoss03Leaf* leaf = (ccBoss03Leaf*)b->slaveCtrl[0];
    int i;

    for (i = 0; i < 12; i++) {
        leaf->condition.hold = 0;
        leaf++;
    }
}

void ccBoss03::Main()
{
    if (PC_IsFixedTick()) {
        switch (actNum) {
        case 0:
        case 12:
        case 22:
        case 21:
        case 29:
            m_atkWait--;
            if (m_atkWait < 0) {
                m_atkWait = 0;
            }
            break;
        }
    }

    ccBoss::Main();
    CalcCamera();
    if (PC_IsFixedTick()) {
        condition.hold = 0;
        ReleaseLeafHold(this);

        // The PP timer pauses while the players are locked
        if (lockPlayer && ((ccBossParam*)personality)->PPcount > 0) {
            ((ccBossParam*)personality)->PPcount++;
        }
    }
}

inline void SetPPCount(ccBossParam* p, short n)
{
    p->PPcount = n;
}

void ccBoss03::Affect()
{
    signed short mhp, hp, p0;
    mhp = GetMaxHP();
    hp = HP;
    p0 = GetAffectParam(0);

    if (affectType != 21) {
        if (lockPlayer || actForbid == 2) {
            return;
        }
    }
    switch (affectType) {
    case 13:

        ChangeAction(11, 2, 4);

        affectType = 0;

        if (m_leafGrowSE != -1) {
            ccSeOffLoop(0xE6, m_leafGrowSE);
        }
        break;
    case 21:
        HP = 4500;
        maxHP = 4500;
        ((ccBossParam*)personality)->SetPP(-1);
        anm->frameSpd = 256;
        SetPPCount((ccBossParam*)personality, 0);
        break;
    case 1:
    case 3:
        if (checkPartyAnnihilation() || compulsionGameOver) {
            break;
        }

        ccEntryFlyFontNew(2, p0, pos, this);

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

                ccClearSpcCondition();

                ClearCondition();

                ChangeAction(14, 2, 4);
            }
            else if (affectType == 1) {
                ChangeAction((unsigned char)((ccSys->count & 1) ? 1 : 2), 0, 4);
            }

            HP = hp;
        }

        if (!CheckEpitaph() && !m_bHighDrive && GetPP() >= GetMaxPP() >> 1) {
            m_breserveLaser = 1;
            m_bHighDrive = 1;
        }

        break;
    default:
        ccBoss::Affect();
        break;
    }
}

void ccBoss03::Action()
{
}

void ccBoss03::Think()
{
    switch (actNum) {
    case 0:
        OnThinkNeutral();
        break;

    case 1:
        OnThinkDmg0();
        break;

    case 2:
        OnThinkDmg0();
        break;

    case 7:
        OnThinkDash();
        break;

    case 20:
        OnThinkLeafDrop();
        break;

    case 23:
        OnThinkLeafCountDown();
        break;

    case 4:
        OnThinkWave();
        break;

    case 25:
        OnThinkLaser();
        break;

    case 12:
        OnThinkEpitaph();
        break;

    case 14:
        OnThinkDie();
        break;

    case 26:
        OnThinkLeafGrow();
        break;

    case 21:
        OnThinkWander();
        break;

    case 27:
        OnThinkRise();
        break;

    case 28:
        OnThinkFall();
        break;

    case 22:
        OnThinkStop();
        break;

    case 16:
        OnThinkEscape();
        break;

    case 29:
        OnThinkReturn();
        break;

    case 30:
        OnThinkDestroyLeaf();
        break;

    case 31:
        OnThinkNeedle();
        break;

    case 5:
        if (PC_BossFollows(this)) {
            break; // (its drain's scene and the drain come from the server: kBossDrain, affect 13)
        }
        OnThinkDataDrainAtk();
        break;

    case 18:
        OnThinkChase();
        break;

    case 11:
        OnThinkDataDrain();
        break;

    case 13:
        OnThinkEpitaphWave();
        break;

    case 8:
        OnThinkDashCenter();
        break;

    case 9:
        OnThinkItemSkill();
        break;
    }
}

void ccBoss03::Slave()
{
    int i;
    ccBoss03Leaf* slv;
    int sn;
    for (i = 0; i < std::ssize(slaveNum); i++) {
        if (slaveNum[i] != 0) {
            slv = (ccBoss03Leaf*)slaveCtrl[i];
            for (sn = 0; sn < slaveNum[i]; sn++) {
                if (!slv->CheckExit()) {
                    slv->OnDraw();
                }
                slv->Main();
                slv++;
            }
        }
    }
}

int ccBoss03::ExecPatternIndex(int* tbl, int _index)
{
    int index;
    int action;
    ccChar* target;
    int id;
    index = _index;
    action = tbl[index++];

    if (action == -1) {
        index = 1;
        _index = index;
        action = tbl[0];
    }

    patNum = action;

    switch (action) {
    case 14:
        ChangeAction(9, 3, 4);
        break;
    case 2:
        SetStopTime(tbl[index++]);
        ChangeAction(12, 3, 4);

        break;
    case 1:

        if (CheckEpitaph()) {
            ChangeAction(13, 3, 4);
        }
        else {
            ChangeAction(4, 3, 4);
        }
        break;
    case 9:
    case 11:
    case 10:

        if (action == 9 || action == 10) {
            targetChar = SelectTarget(patTbl[index++], 999999.0f);
        }

        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            targetChar = SelectTarget(3, 999999.0f);

            if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
                ExecPattern(2, 30, 0, 0);
                return _index;
            }
        }
        CalcTargetInfo();

        if (action == 10) {
            int s[3] = { 0x9D, 0x9E, 0xA0 };
            id = s[abs(ccRand() % 3)];
            target = this;
        }
        else {
            id = patTbl[index++];
            if (action == 9) {
                target = this;
            }
            else {
                target = this;
            }
        }
        ccItemSkillCompel(target, targetChar, id, 1);

        ExecPattern(2, -2, 0, 0);

        break;
    default:

        index = ccBoss::ExecPatternIndex(tbl, _index);
        break;
    }

    return index;
}

void ccBoss03::ChangeAction(short n, short forbid, int af)
{
    int chg;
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

        if (af && actNum != 25 && actAnmTbl[actNum]) {
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(actAnmTbl[actNum], 0), 0);
            if (!CheckEpitaph()) {
                SetupLeafObjPtr();
            }
            if (actNum == 0) {
                m_bIsNeutralAnm = 1;
            }
            else if (actNum == 12) {
                if (m_bUseAfterImage) {
                    InitAfterImage(anm, m_aiMngr.GetMaxAfterImgs());
                }
            }
            else {
                m_bIsNeutralAnm = 0;
            }
        }
    }
}

void ccBoss03::SetupLeafObjPtr()
{
    auto* leaves = static_cast<ccBoss03Leaf*>(slaveCtrl[0]);
    if (!leaves) {
        return;
    }

    ccSubstSearchResult objects, lights;
    anm->GetSubstAdrs("EXT_ex31leaf*", &objects);
    anm->GetSubstAdrs("OBJ_ex31ligh", &lights);

    for (int index = 0; index < 12; ++index) {
        leaves[index].m_objLeaf = nullptr;
        leaves[index].m_objLight = nullptr;
    }
    for (int index = 0; index < 12 && index < std::ssize(objects.entries); ++index) {
        int slot = _GetLeafIndex(&objects.entries[index]);
        if (slot >= 0 && slot < 12) {
            leaves[slot].m_objLeaf = static_cast<ccObj*>(objects.entries[index].adrs);
            leaves[slot].m_objLight = index < std::ssize(lights.entries) ? static_cast<ccObj*>(lights.entries[index].adrs) : nullptr;
        }
    }
}

// Leaf names end in "af" or two digits; returns its slot
int ccBoss03::_GetLeafIndex(ccSubstSearchTbl* tbl)
{
    const char* name;
    const char* c;
    int len;
    ccChunkIndex* index = nullptr;
    switch (tbl->ccstag) {
    case 0x900:
        index = ((ccClump*)tbl->adrs)->index;
        break;
    case 0x100:
        index = ((ccObj*)tbl->adrs)->index;
        break;
    case 0x800:
        index = ((ccModel*)tbl->adrs)->index;
        break;
    case 0x200:
        index = ((ccMaterial*)tbl->adrs)->chunk->index;
        break;
    case 0xB00:
        break;
    case 0xE00:
        index = ((ccEffObj*)tbl->adrs)->index;
        break;
    case 0xD00:
        index = ((ccObj*)tbl->adrs)->index;
        break;
    default:
        index = 0;
        break;
    }

    name = index->name;
    len = strlen(name);
    if (len < 2) {
        return -1;
    }
    c = name + (len - 2);

    if (c[0] == 'a' && c[1] == 'f') {
        return 0;
    }
    if (c[0] == '0' && c[1] == '1') {
        return 1;
    }
    if (c[0] == '0' && c[1] == '2') {
        return 2;
    }
    if (c[0] == '0' && c[1] == '3') {
        return 3;
    }
    if (c[0] == '0' && c[1] == '4') {
        return 4;
    }
    if (c[0] == '0' && c[1] == '5') {
        return 5;
    }
    if (c[0] == '0' && c[1] == '6') {
        return 6;
    }
    if (c[0] == '0' && c[1] == '7') {
        return 7;
    }
    if (c[0] == '0' && c[1] == '8') {
        return 8;
    }
    if (c[0] == '0' && c[1] == '9') {
        return 9;
    }
    if (c[0] == '1' && c[1] == '0') {
        return 10;
    }
    if (c[0] == '1' && c[1] == '1') {
        return 11;
    }

    return -1;
}

inline void ccBoss03::OnFireEnd()
{
    ccBoss03Leaf* leaf = (ccBoss03Leaf*)slaveCtrl[0];
    int i;
    for (i = 0; i < 12; i++) {
        if (leaf->m_bDrop && !leaf->CheckExit()) {
            return;
        }
        leaf++;
    }

    m_bExplosion = 0;

    ChangeAction(28, 3, 4);

    bossBlur->SetAbgr(0x48808080);
}

void ccBoss03::PreDrawAnm()
{
    switch (actNum) {
    case 26:
        anmStatus = anm->AnimateForward();

        anm->SetMatrix_PosRotZYX(pos, dirc);

        anm->SetLocalTp(1.0f);

        break;
    case 25:

        if (actProccess != 1) {
            anmStatus = anm->AnimateForward();
            anm->SetMatrix_PosRotZYX(pos, dirc);
        }
        if (actProccess == 2) {
            ccBoss03LaserShock* shock = m_laserShock;

            if (anm->frameNow >= 100) {
                int i;
                int cnt = (anm->frameNow - 100) / 15 * 2;

                if (cnt > 11) {
                    cnt = 11;
                }
                for (i = 0; i < cnt + 1; i++) {
                    shock->SetDirc(dirc);
                    shock->Draw();
                    shock++;
                }
            }
        }

        break;
    default:

        anmStatus = anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(pos, dirc);
        break;
    }

    if (!CheckEpitaph() && actNum != 26) {
        ccBoss03Leaf* leaf;
        leaf = (ccBoss03Leaf*)slaveCtrl[0];
        if (leaf->m_objLeaf) {
            int i;
            for (i = 0; i < 12; i++) {
                if (leaf->m_bDrop) {
                    SetFrameTransparency(leaf->m_objLeaf, 0.0f);
                }
                leaf++;
            }
        }

        leaf = (ccBoss03Leaf*)slaveCtrl[0];
        if (leaf->m_objLight) {
            int i;
            for (i = 0; i < 12; i++) {
                if (leaf->m_bDrop) {
                    SetFrameTransparency(leaf->m_objLight, 0.0f);
                }
                leaf++;
            }
        }
    }
}

void ccBoss03::OnExitLeaf()
{
    int i;
    ccBoss03Leaf* leaf = (ccBoss03Leaf*)slaveCtrl[0];
    int act = CheckActNum();

    if (act == 27 || act == 28) {
        return;
    }

    for (i = 0; i < 12; i++) {
        if (!leaf->m_bDrop || !leaf->CheckExit()) {
            return;
        }
        leaf++;
    }

    // The neutral think regrows the leaves
    m_bRegrowLeaf = 1;
    if (actNum == 30) {
        ChangeAction(0, 3, 4);
    }

    m_bNoLeaf = 0;
}

static inline int CountDroppedLeaves(ccBoss03* b)
{
    ccBoss03Leaf* leaf;
    int i;
    int cnt;

    leaf = (ccBoss03Leaf*)b->slaveCtrl[0];
    for (i = 0, cnt = 0; i < 12; i++) {
        if (leaf->m_bDrop) {
            cnt++;
        }

        leaf++;
    }

    return cnt;
}

void ccBoss03::OnThinkNeutral()
{
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

    ccSetDirc(&dirc[2], targetDirc, 0x100);

    if (actCount++ == 0) {
        m_atkWait = abs(ccRand() & 0x3D);
    }
    moveSpd = 0.0f;

    targetChar = SelectTarget(0, 999999.0f);

    if (!targetChar) {
        if (m_bPrepareExplodeAll) {
            ccBoss03Leaf* leaf = (ccBoss03Leaf*)slaveCtrl[0];
            int i;
            for (i = 0; i < 12; i++) {
                leaf[i].Order(27);
            }
        }
        return;
    }
    CalcTargetInfo();

    if (!m_dmgCount) {
        ChangeAction(31, 3, 4);
        m_dmgCount = (ccRand() & 0x1F) + 50;
        return;
    }

    if (m_bRegrowLeaf) {
        m_bRegrowLeaf = 0;
        ChangeAction(26, 3, 4);
        return;
    }

    if (m_bPrepareExplodeAll) {
        ChangeAction(27, 3, 4);
        m_bPrepareExplodeAll = 0;
        return;
    }

    if (m_bDropping) {
        ChangeAction(20, 3, 4);
        return;
    }

    if (m_breserveLaser) {
        if (CountDroppedLeaves(this) == 0) {
            if (m_bHighDrive && m_laserCount > 0) {
                ChangeAction(5, 3, 4);
                m_laserCount = 0;

                m_breserveLaser = 0;
                m_bReserveLeafDrop = 1;

                return;
            }

            ChangeAction(25, 3, 4);
            m_breserveLaser = 0;
            m_bReserveLeafDrop = 1;
            m_laserCount++;
            return;
        }
        ChangeAction(30, 3, 4);
        return;
    }

    if (m_bReserveLeafDrop) {
        if (CountDroppedLeaves(this) == 12) {
            if (GetPP() > GetMaxPP() >> 2) {
                m_breserveLaser = 1;
            }
            else {
                m_bReserveLeafDrop = 1;
            }

            ChangeAction(26, 3, 4);
            return;
        }
        m_bReserveLeafDrop = 0;
        ChangeAction(20, 3, 4);
        return;
    }

    m_bReserveLeafDrop = 1;
    ChangeAction(20, 3, 4);
}

void ccBoss03::OnThinkEpitaph()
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

void ccBoss03::OnThinkDataDrain()
{
    ccBoss03Leaf* leaf;
    cheatHP = 0;
    m_bEpitaph = 1;

    ChangeAction(12, 3, 4);
    moveSpd = 0.0f;

    leaf = (ccBoss03Leaf*)slaveCtrl[0];
    int i;
    for (i = 0; i < 12; i++) {
        leaf->Order(0x1B);
        leaf++;
    }
}

void ccBoss03::OnThinkChase()
{
    int cnt = actCount++;

    switch (actProccess) {
    case 0:
        SpdUp(150.0f, 150.0f);

        HideCommandTarget(this);

        m_animateChase.SetFade(transparency, 0.5f, 15.0f);

        ccSeOn3D(0xE5, pos);

        actProccess++;

        break;

    case 1:
        if ((cnt & 3) == 3) {
            EntryAfterImage(&m_eai);
            if (cnt == 6) {
                ccSeOn3D(0x39, pos);
            }
        }

        if (ccCheckTarget(targetChar)) {
            moveDirc = targetDirc;
            if (targetDist < 150.0f) {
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

        if (cnt >= 120) {
            actProccess++;
        }

        dirc[2] = moveDirc;

        m_animateChase.AnimateFade();
        setTransparency = m_animateChase.m_transparency;

        break;

    case 2:
    end:
        setTransparency = 1.0f;

        ShowCommandTarget(this);
        break;
    }
}

void ccBoss03::OnThinkEpitaphWave()
{
    int aws;
    switch (actProccess) {
    case 0:

        m_anmw->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_xx11wave", 0), 0);
        actProccess++;
        ccSeOn3D(0xDF, pos);

        break;
    case 1:
        if (actCount++ == 60) {
            ccBossSkillDamage(this, pos, 12);
        }

        if (anm->frameNow == 30) {
            ccSeOn3D(0xE0, pos);
        }
        if (actCount >= 35) {
            if (actCount == 36) {
                ccBossEffWaveShockCreate(pos, dirc, 1.0f);
                scFadeDef->EntryFlash(15, 0x80E0FFFF);
            }
            if (checkCameraShakeRange(pos)) {
                cameraShake(2, 2, 3, 2);
            }

            aws = m_anmw->AnimateForward();
            m_anmw->frameSpd = 0x200;
            m_anmw->SetMatrix_PosRotZYX(pos, dirc);
            DrawParts(m_anmw, 0);
            PcKeepThinkParts(m_anmw, 0);
            if (aws && anmStatus) {
                ChangeAction(12, 3, 4);
            }
        }
        break;
    }

    SpdDown(0.0f, 5.0f);
}

void ccBoss03::OnThinkDataDrainAtk()
{
    int pn;
    switch (actProccess) {
    case 0:

        targetChar = SelectTarget(0, 999999.0f);
        if (!ccCheckTarget(targetChar) || targetChar->condition.dead) {
            ChangeAction(0, 3, 4);
            break;
        }
        CalcTargetInfo();

        LockPlayer(0);

        pn = ccPartyManager.CheckMemberID(targetChar->base->id);
        ccMenu->RequestStreamMenu(46, 1 << pn);

        actProccess++;

        break;
    case 1:

        if (ccMenu->CheckMenuType() == -1) {
            if (ccCheckTarget(targetChar)) {
                targetChar->EntryAffect(this, 13, 0, 0, 0);
            }
            UnlockPlayer();

            ChangeAction(0, 3, 4);
        }
        break;
    }
}

// Views vp from offset, turned by the angles d
static inline void OnMagicCamera(float* vp, float* d, float* offset, short cameraID)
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

    changeCamera(cameraID);
    cameraSetPos(cp, cameraID);
    cameraSetView(vp, cameraID);
}

// Casts item skill 250 on the target under a fixed camera
void ccBoss03::OnThinkItemSkill()
{
    int cnt;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR d;
    sceVu0FVECTOR offset;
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

        m_stageEffId = BeginStageEffect(0x64000000, 15, 15, 3000);

        LockPlayer(1);
        HideCommandTarget(this);

        height = 200.0f;

        sceVu0CopyVector(vp, targetPos);
        vp[2] = height;
        ClearVector(d);
        d[2] = targetDirc;

        ClearVector(offset);
        offset[0] = 1000.0f;

        OnMagicCamera(vp, d, offset, 3);

        actProccess++;

        break;
    case 1:
        if (cnt == 15) {
            if (!PC_BossFollows(this)) // (the server's spell comes as kBossSkill)
            ccItemSkillRequest(this, targetChar, 250, 1);

            actCount = 0;
            actProccess++;
        }
        break;
    case 2:
        if (cnt == 90) {
            EndStageEffect(m_stageEffId, 0x64000000, 15);
            actCount = 0;
            actProccess++;
        }
        break;
    case 3:
        if (cnt == 15) {
            ShowCommandTarget(this);
            UnlockPlayer();
            changeCamera(1);
            ChangeNextPattern();
        }
        break;
    }
}

void ccBoss03::OnThinkNeedle()
{
    sceVu0FVECTOR npos, nposP;
    sceVu0FMATRIX mr;
    sceVu0FVECTOR ep, epr, pr, tpos;
    float v, vr;
    sceVu0UnitMatrix(mr);

    npos[0] = 0.0f;
    npos[1] = -465.0f;
    npos[2] = 200.0f;
    npos[3] = 1.0f;

    sceVu0TransMatrix(mr, mr, npos);
    sceVu0RotMatrixZ(mr, mr, dirc[2]);
    sceVu0TransMatrix(mr, mr, posP);
    ZERO_VECTOR(nposP);
    sceVu0ApplyMatrix(nposP, mr, nposP);

    ccTransPosP2W(npos, nposP);

    switch (actProccess) {
    case 0:

        if (ccCheckTarget(targetChar) == 0) {
            targetChar = SelectTarget(0, 999999.0f);
            if (!targetChar) {
                ChangeAction(0, 3, 0);
                break;
            }
        }
        actProccess++;

        break;
    case 1:

        if (actCount++ > 20) {
            sceVu0CopyVector(tpos, targetPos);
            sceVu0CopyVector(ep, tpos);
            ZERO_VECTOR(pr);
            ZERO_VECTOR(epr);
            epr[0] = 500.0f;

            ccBossEffNeedleCreate(npos, 0.0f, v = 50.0f, vr = 0.3f, 0x80, 3, 15, 15);
            actProccess++;
            actCount = 0;
        }
        break;
    case 2:

        if (actCount++ == 2) {
            ccBossSkillDamage(this, npos, 11);
        }

        if (actCount >= 35) {
            ChangeAction(0, 3, 4);
        }
    }
}

void ccBoss03::OnThinkDie()
{
    switch (actProccess) {
    case 0:

        ccDeleteCmnd(this);

        moveSpd = 0.0f;
        ZERO_VECTOR(moveVector);

        m_effDead = BeginDeadEffect(2500.0f, 2500.0f);

        actProccess++;

        break;
    case 1:

        if (m_effDead) {
            if (!m_effDead->m_bEnabled) {
                m_effDead = 0;
                actProccess++;
                OnExit();
            }
        }

        break;
    case 2:
        break;
    }
}

void ccBoss03::OnThinkReturn()
{
    SpdUp(10.0f, 10.0f);

    if (stop || condition.hold) {
        moveSpd = 0.0f;
        return;
    }

    if (!IsValidArea(posP)) {
        moveDirc = centerDirc;
    }
    else if (centerDist <= 100.0f) {
        SetStopTime(0);
        ChangeAction(22, 3, 4);
    }

    ccSetDirc(&dirc[2], moveDirc, 0x100);
}

void ccBoss03::OnThinkStop()
{
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

    if (StopCount(m_stopTime)) {
        if (m_stopTime) {
            m_stopTime--;
        }
    }
    if (!StopCount(m_stopTime) && !anm->frameNow) {
        if (CheckEpitaph()) {
            ChangeAction(12, 3, 4);
        }
        else {
            ChangeAction(0, 3, 4);
        }

        SetStopTime(0);
    }
}

void ccBoss03::OnThinkWander()
{
    SpdUp(10.0f, 10.0f);

    if (stop || condition.hold) {
        moveSpd = 0.0f;

        return;
    }

    if (!IsValidArea(posP)) {
        if (!CheckEpitaph()) {
            ChangeAction(29, 3, 4);

            return;
        }
        goto next;
    }
    if (actCount++ == 0) {
        moveDirc = centerDirc + ccRandF();
        if (moveDirc < -3.1415927f) {
            moveDirc += 6.2831855f;
        }
        if (moveDirc > 3.1415927f) {
            moveDirc -= 6.2831855f;
        }

        actProccess = (ccRand() & 0x1F) + 90;
    }
    if (actCount >= actProccess) {
        moveSpd = 0.0f;
        if (!CheckEpitaph()) {
            SetStopTime(0);
            ChangeAction(22, 3, 4);

            return;
        }
        goto next;
    }
    ccSetDirc(&dirc[2], moveDirc, 0x100);
    return;

next:
    ChangeNextPattern();
}

void ccBoss03::OnThinkDash()
{
    sceVu0FVECTOR tpP;
    SpdUp(50.0f, 50.0f);

    switch (actProccess) {
    case 0:

        HideCommandTarget(this);

        actProccess++;

        ccSeOn3D(0xE5, pos);
        [[fallthrough]];
    case 1:

        if ((actCount & 3) == 3) {
            EntryAfterImage(&m_eai);
            if (actCount == 6) {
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

        if (ccGetDist(posP, tpP) < 100.0f) {
            actProccess++;
        }
        dirc[2] = moveDirc;

        actCount++;

        break;
    case 2:

        ShowCommandTarget(this);
        ChangeNextPattern();
        setTransparency = 1.0f;
        break;
    }
}

void ccBoss03::OnThinkEscape()
{
    int cnt = actCount++;
    float d;

    if (cnt > 120) {
        ShowCommandTarget(this);
        ChangeNextPattern();
        return;
    }

    moveSpd = 30.0f;
    if (stop || condition.hold) {
        moveSpd = 0.0f;
        return;
    }

    if (cnt == 0) {
        moveDirc = centerDirc + ccRandF(3.1415927f);
        actDirc[0] = moveDirc;
        actDirc[2] = moveDirc;

        if (!(moveDirc <= 3.1415927f)) {
            moveDirc -= 6.2831855f;
        }
        else if (moveDirc < -3.1415927f) {
            moveDirc += 6.2831855f;
        }

        sceVu0CopyVector(actPos, pos);
    }

    if ((cnt & 0x1F) == 0x1F) {
        actProccess ^= 1;

        if (actProccess) {
            d = 0.5235988f + actDirc[2];
        }
        else {
            d = actDirc[2] - 0.5235988f;
        }

        if (!(d <= 3.1415927f)) {
            d -= 6.2831855f;
        }
        else if (d < -3.1415927f) {
            d += 6.2831855f;
        }

        actDirc[0] = d;
    }

    // Retail steers by dirc[0], not actDirc[0]
    ccSetDirc(&moveDirc, dirc[0], 0x200);

    if (!IsValidArea(posP)) {
        ChangeNextPattern();
        return;
    }

    dirc[2] = moveDirc;
}

void ccBoss03::OnThinkWave()
{
    int aws;
    switch (actProccess) {
    case 0:
        if (actCount++ == 0) {
            ccSeOn3D(0xDF, pos);
        }
        else if (actCount == 30) {
            ccSeOn3D(0xE0, pos);
        }

        if (actCount == 35) {
            m_anmw->SetAnm(ccscEff, "ANM_xx11wave", 0);
            actCount = 0;
            ++actProccess;
            scFadeDef->EntryFlash(15, 0x80E0FFFF);

            ccBossEffWaveShockCreate(pos, dirc, 1.0f);
        }

        break;
    case 1:

        if (actCount++ == 25) {
            ccBossSkillDamage(this, pos, 12);
        }
        if (checkCameraShakeRange(pos)) {
            cameraShake(2, 2, 3, 2);
        }

        m_anmw->frameSpd = 0x200;

        aws = m_anmw->AnimateForward();
        m_anmw->SetMatrix_PosRotZYX(pos, dirc);

        worldman->SetActiveLayer(3);
        m_anmw->Draw();

        worldman->SetActiveLayer(5);

        if (anmStatus && aws) {
            ChangeAction(0, 3, 4);
        }
        break;
    }
    SpdDown(0.0f, 5.0f);
}

// A stuck or strayed leaf drop dashes back toward the center
void ccBoss03::OnThinkDashCenter()
{
    sceVu0FVECTOR tpP;
    dirc[2] = moveDirc;

    switch (actProccess) {
    case 0:
        HideCommandTarget(this);
        OffBodyHit();

        moveDirc = centerDirc;
        moveSpd = 100.0f;
        sceVu0CopyVector(actPos, pos);
        SetPreDrawCBAfterImage(HideDroppedLeavesCB);

        actProccess++;
        break;
    case 1:
        if ((actCount++ & 3) == 0) {
            EntryAfterImage(0);
        }

        ccTransPosW2P(tpP, actPos);
        if (ccGetDist(tpP, posP) > 1500.0f) {
            actProccess++;
        }
        break;
    case 2:
        ShowCommandTarget(this);
        OnBodyHit();

        if (m_bDashCenter) {
            m_bDashCenter = 0;
        }
        SetPreDrawCBAfterImage(0);

        if (CheckEpitaph()) {
            ChangeAction(12, 3, 4);
        }
        else {
            ChangeAction(0, 3, 4);
        }
        break;
    }
}

void ccBoss03::OnThinkLeafDrop()
{
    int proccess;
    SpdUp(10.0f, 10.0f);

    m_bDropping = 1;

    ccSetDirc(&dirc[2], moveDirc, 0x100);

    if (m_stuckCount >= 90) {
        m_bDashCenter = 1;
        moveSpd = 0.0f;
        ZERO_VECTOR(moveVector);
        ChangeAction(8, 3, 4);
        return;
    }

    if (stop || condition.hold) {
        moveSpd = 0.0f;
        ZERO_VECTOR(moveVector);

        proccess = actProccess++;
        if (proccess > 60) {
            ChangeAction(4, 3, 4);
            return;
        }
    }

    if (centerDist > 1500.0f) {
        moveDirc = 1.5707964f + centerDirc - 0.17453294f;
        ccSetDirc(&dirc[2], moveDirc, 0x100);

        if (!IsValidArea(posP)) {
            m_bDashCenter = 1;
            moveSpd = 0.0f;
            ZERO_VECTOR(moveVector);
            ChangeAction(8, 3, 4);
        }
        return;
    }

    if (centerDist < 1000.0f) {
        moveDirc = 1.5707964f + centerDirc + 1.5707964f * (1.0f - centerDist / 1500.0f);
    }
    else {
        moveDirc = 1.5707964f + centerDirc;
    }

    if (m_actCnt++ >= 60) {
        int num;
        int ln;
        m_actCnt = 0;

        if ((num = EntryLeaf(24)) == -1) {
            m_actCnt = 0;
            m_bNoLeaf = 1;

            if (GetPP() > GetMaxPP() >> 2) {
                m_breserveLaser = 1;
            }
            else {
                m_bReserveLeafDrop = 1;
            }
            ChangeAction(0, 3, 4);
            return;
        }

        ln = abs(num % 6);
        if (ln == 0) {
            ChangeAction(4, 3, 4);
        }
        else if (num == 5) {
            int skillID[3] = { 0x9D, 0x9E, 0xA0 };

            targetChar = SelectTarget(3, 999999.0f);
            if (ccCheckTarget(targetChar) && !targetChar->condition.dead) {
                ccItemSkillCompel(this, targetChar, skillID[abs(ccRand() % 3)], 0);
            }
            ChangeAction(22, 3, 4);
        }
    }
}

static inline void OrderDroppedLeaves(ccBoss03* b, int order)
{
    ccBoss03Leaf* leaf = (ccBoss03Leaf*)b->slaveCtrl[0];
    int i;

    for (i = 0; i < 12; i++) {
        if (leaf->m_bDrop && !leaf->CheckExit()) {
            leaf->Order(order);
        }

        leaf++;
    }
}

void ccBoss03::OnThinkLeafCountDown()
{
    if (m_actCnt++ >= 0) {
        OrderDroppedLeaves(this, 25);
        ChangeAction(0, 3, 4);
        m_actCnt = 0;
    }
}

void ccBoss03::OnThinkLeafGrow()
{
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);

    if (actCount == 1) {
        ccBoss03Leaf* leaf;
        int i;
        SetupLeafObjPtr();

        leaf = (ccBoss03Leaf*)slaveCtrl[0];
        for (i = 0; i < 12; i++) {
            leaf->Order(29);
            leaf++;
        }

        m_leafGrowSE = ccSeOn3DLoop(0xE6, pos);
    }

    if (actCount++ == 0) {
        // The growth plays at a fifth of the speed
        anm->frameSpd = 51;
        m_growInterval = 0;
    }

    if (anmStatus) {
        ccBoss03Leaf* leaf = (ccBoss03Leaf*)slaveCtrl[0];
        int i;
        for (i = 0; i < 12; i++) {
            leaf->Order(30);
            leaf->m_bDrop = 0;
            leaf++;
        }

        m_bDropping = 0;

        if (m_leafGrowSE != -1) {
            ccSeOffLoop(0xE6, m_leafGrowSE);
        }
        m_leafGrowSE = -1;
        anm->frameSpd = 256;

        ChangeAction(0, 3, 4);
    }
}

void ccBoss03::OnThinkDmg0()
{
}

void ccBoss03::OnThinkDestroyLeaf()
{
    moveSpd = 0.0f;
    ZERO_VECTOR(moveVector);
    int i;

    if (!anm->frameNow) {
        if (actCount++ == 0) {
            for (i = 0; i < 12; i++) {
                EntryLeaf(28);
            }
        }
    }
}

void ccBoss03::OnThinkLaser()
{
    switch (actProccess) {
    case 0:
        if (actCount++ == 0) {
            LockPlayer(1);
            HideCommandTarget(this);
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(9);
            }

            changeCamera(3);
            m_camID = 3;
            ZERO_VECTOR(moveVector);
            moveSpd = 0.0f;

            sceVu0CopyVector(m_vecPrevLaser, pos);
            sceVu0CopyVector(m_vecPrevDirc, dirc);
        }

        if (actCount == 5) {
            ccSeOn(0xDF);
        }

        if (pos[2] >= 1500.0f) {
            if (!anm->frameNow) {
                actProccess++;
                actCount = 0;
            }
            moveVector[2] = 0.0f;
        }
        else {
            moveVector[2] = 50.0f;
        }
        break;
    case 1:

        if (actCount++ == 0) {
            ccAnmChunk* ach;
            ccBoss03LaserShock* shock;
            sceVu0FVECTOR laserP;
            int i;
            const char* anmName = actAnmTbl[actNum];
            ach = (ccAnmChunk*)ccsc->GetChunkAdrsF(anmName, 0);

            anm->SetAnm(ach, 0);
            anm->AnimateForward();
            SetupLeafObjPtr();
            SetupLaserShock();
            shock = m_laserShock;

            for (i = 0; i < 12; i++) {
                shock->obj->GetWorldPos(laserP);
                shock++;
                ccBossEffThunderCreate(laserP);
            }

            ccSeOn(0x44);
        }
        else if (actCount == 40) {
            actProccess++;
            actCount = 0;
        }

        break;
    case 2:

        if (anmStatus) {
            pos[2] = 0.0f;
            actProccess++;
            actCount = 0;

            sceVu0CopyVector(pos, m_vecPrevLaser);
            sceVu0CopyVector(dirc, m_vecPrevDirc);
            pos[2] = 0.0f;
            moveVector[2] = 0.0f;
        }
        break;
    case 3:

        if (pos[2] <= 0.0f) {
            ccBossSkillDamage(this, targetPos, 9);

            moveVector[2] = 0.0f;
            pos[2] = 0.0f;

            m_camID = 1;
            changeCamera(1);
            UnlockPlayer();

            ShowCommandTarget(this);
            ChangeAction(0, 3, 4);
            if (_g_bossEffManager) {
                _g_bossEffManager->OffCinemaMode();
            }
            actProccess++;
        }
        break;
    }

    if (actProccess) {
        switch (anm->frameNow) {
        case 120:
        case 135:
        case 150:
        case 165:
        case 175:
        case 190:
            ccSeOnNote(0x3D, 0x48);
            break;
        case 127:
        case 142:
        case 157:
        case 172:
        case 187:
        case 202:

            ccSeOnNote(0x38, 0x46);
            break;
        case 222:

            ccSeOn(0x28);
            break;
        }
    }
}

void ccBoss03::OnThinkRise()
{
    switch (actProccess) {
    case 0:
        if (actCount++ == 0) {
            m_explodeLeafNum = 0;

            bossBlur->SetAbgr(0x60808080);

            changeCamera(3);
            m_camID = 3;
            ZERO_VECTOR(moveVector);
            moveSpd = 0.0f;

            LockPlayer(1);
            HideCommandTarget(this);
            if (_g_bossEffManager) {
                _g_bossEffManager->OnCinemaMode(10);
            }

            ccSeOnNote(0x3D, 0x24);
        }
        moveVector[2] = 250.0f;
        if (pos[2] >= 5000.0f) {
            moveVector[2] = 0.0f;
            actProccess++;
            actCount = 0;
        }
        else if (pos[2] >= 2000.0f) {
            moveVector[2] = 10.0f + (5000.0f - pos[2]) / 6.0f;
        }
        break;
    case 1:

        moveVector[2] = 0.0f;
        if (actCount++ >= 15) {
            actCount = 0;
            actProccess++;
        }

        break;
    default:

        actCount++;
        if (actProccess == 2 && actCount >= 5) {
            scFadeDef->EntryFlash2(60, 60, 0x80E0FFFF, 0.0f, 0.0f, SCREEN_W, SCREEN_H);

            // The leaves are counted and the blast lands at once; the count never
            // advances past the first leaf
            {
                ccBoss03Leaf* leaf;
                int i;
                leaf = (ccBoss03Leaf*)slaveCtrl[0];
                for (i = 0; i < 12; i++) {
                    if (!leaf->CheckExit() && leaf->m_bDrop && !leaf->m_bExplode) {
                        m_explodeLeafNum++;
                    }
                }
            }
            {
                ccSkillParam* srcParam;
                ccSkillParam newParam;
                int expNum;

                srcParam = ccGetBossSkillParam(10);
                newParam = *srcParam;

                expNum = m_explodeLeafNum;
                newParam.atk = expNum * 300 / 7;

                ccBossSkillDamage(this, targetPos, &newParam);
            }

            actProccess++;
        }

        if (actCount == 5) {
            ccBoss03Leaf* leaf;
            int i;
            actCount = 0;
            leaf = (ccBoss03Leaf*)slaveCtrl[0];

            for (i = 0; i < 12; i++) {
                if (PC_BossFollows(this)) {
                    break; // (the server says which bursts: PC_Boss03Leaf)
                }
                if (!leaf->CheckExit() && leaf->m_bDrop && !leaf->m_bExplode) {
                    leaf->Order(26);
                    return;
                }
                leaf++;
            }
        }
        break;
    }
}

// (port) His laser, or his rise and fall, cut short by the server's next action: as their last steps leave
// him. The server's fall ends some frames before a copy's (the copy starts it anew at the server's word),
// and the camera, the bars and the attack's name stayed through the fight.
void ccBoss03::PcCutAction(int next)
{
    const bool laser = actNum == 25, rise = actNum == 27, fall = actNum == 28;
    if (!(laser || rise || fall) || next == actNum || (rise && next == 28) || (!fall && !actProccess && !actCount)) {
        return;
    }
    changeCamera(1);
    m_camID = 1;
    pos[2] = 0.0f;
    moveVector[2] = 0.0f;
    ShowCommandTarget(this);
    if (_g_bossEffManager) {
        _g_bossEffManager->OffCinemaMode();
    }
}

void ccBoss03::OnThinkFall()
{
    switch (actProccess) {
    case 0:
        moveVector[2] = -50.0f;

        if (pos[2] <= 0.0f) {
            moveVector[2] = 0.0f;
            actProccess++;
            pos[2] = m_fPrevRise;
        }
        break;

    case 1:
        moveVector[2] = 0.0f;

        if (actCount++ >= 30) {
            actProccess++;
            actCount = 0;
        }

        break;
    case 2: {
        ccBoss03Leaf* leaf;
        int i;

        changeCamera(1);
        m_camID = 1;

        UnlockPlayer();

        ShowCommandTarget(this);

        pos[2] = 0.0f;
        if (_g_bossEffManager) {
            _g_bossEffManager->OffCinemaMode();
        }

        if (CountDroppedLeaves(this) == 12) {
            leaf = (ccBoss03Leaf*)slaveCtrl[0];

            for (i = 0; i < 12; i++) {
                leaf[i].m_bDrop = 0;
            }

            m_bRegrowLeaf = 1;
            ChangeAction(0, 3, 4);
        }
        else {
            ChangeAction(0, 3, 4);
        }
        break;
    }
    }
}

static const char* Boss03SlaveAnmTbl[24] = {
    "ANM_ex31atc0", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "ANM_ex31atc0", 0, 0, 0, 0,
};

ccBoss03Leaf::ccBoss03Leaf()
{
    SetBaseParam(ccGetBossParam(11), &param);

    cheatHP = 0;
    actAnmTbl = Boss03SlaveAnmTbl;

    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = 300.0f;
    bodyHit.height = 300.0f;
    bodyHit.type = base->type;
    bodyHit.SetHitSW(bodyHitSW);

    ccsc = ccStream::GetCCSAdrs("x31");

    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_ex31leaf", 0));

    anm = new ccAnm;
    anm->ApplyClump(clump, ccsc);
    ChangeAction(0, 3, 4);

    m_effExp = 0;
    m_cmpShock = 0;
    m_effExp = new ccEffObj((ccEffChunk*)ccscEff->GetChunkAdrsF("EFF_ex31exp2", 0));
    m_cmpShock = new ccClump((ccClumpChunk*)ccscEff->GetChunkAdrsF("CMP_ex31les2", 0));

    m_bAnmEnd = 0;
    m_actCnt = 0;
    m_bPrepareExplode = 0;
    m_bBlink = 0;
    m_blinkInterval = 0;
    m_bExplode = 0;
    m_charge = 0;

    m_animateBlink.m_scale[0] = m_animateBlink.m_scale[1] = m_animateBlink.m_scale[2] = 0.0f;
    m_animateBlink.m_transparency = 0.0f;

    m_bDrop = 0;
    {
        ENTRYAFTERIMAGE_T* eai = &m_eai;
        eai->color = 0x5050FF;
        eai->transparency = 0.5f;
        eai->transSpd = -1.0f / 60.0f;
        eai->colorAlpha = 100.0f;
        eai->ss[0] = eai->ss[1] = eai->ss[2] = eai->ss[3] = 1.0f;
        eai->es[0] = 1.0f;
        eai->es[1] = 4.0f;
        eai->es[2] = 2.0f;
        eai->es[3] = 1.0f;
        eai->scaleTime = 30.0f;
    }
    InitAfterImage(anm, 0x100);
}

ccBoss03Leaf::~ccBoss03Leaf()
{
    delete anm;
    delete m_effExp;
    delete m_cmpShock;
    delete clump;
}

void ccBoss03Leaf::Move()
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

    bodyHit.SetHitSW(bodyHitSW);
    if (bodyHitSW) {
        sceVu0CopyVector(bodyHit.pos, pos);
        if (bodyHit.CollisionDetection()) {
            bodyHit.offset[2] = 0.0f;
            sceVu0AddVector(pos, pos, bodyHit.offset);
            sceVu0AddVector(posP, posP, bodyHit.offset);
            sceVu0CopyVector(bodyHit.pos, pos);
        }
    }
}

void ccBoss03Leaf::Main()
{
    if (!exit) {
        if (PC_IsFixedTick()) {
            PcFixedDtScope fixed;
            CalcReal(0);

            CalcTargetInfo();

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

        if (drawSW) {
            PreDrawAnm();
            Draw();

            DrawAfterImages();
        }

        Slave();
    }
}

void ccBoss03Leaf::PreDrawAnm()
{
    // Unused
    switch (actNum) {
    case 19:
        anm->SetLocalTp(1.0f);
        anmStatus = anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(pos, m_vecRot);

        break;

    case 21:
        m_exp.SetMatrix_PosRotZYX(pos, dirc);
        anmStatus = m_exp.Draw();

        break;

    case 14:
        anmStatus = anm->AnimateForward();
        anm->SetLocalTp(0.0f);
        break;

    case 23:
        m_transparency -= m_transSpd * PC_DtScale();
        if (m_transparency < 0.0f) {
            m_transparency = 0.0f;
        }

        setTransparency = transparency = m_transparency;
        anmStatus = anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(pos, m_vecRot);

        break;

    default:
        anmStatus = anm->AnimateForward();
        anm->SetMatrix_PosRotZYX(pos, dirc);
        break;
    }
}

void ccBoss03Leaf::Affect()
{
    signed short mhp;
    signed short hp;
    signed short p0;

    if (!lockPlayer && actForbid != 2) {
        mhp = GetMaxHP();
        hp = HP;
        p0 = GetAffectParam(0);

        switch (affectType) {
        case 1:
        case 3:

            ccEntryFlyFontNew(2, p0, pos, this);

            if (p0 >= 0) {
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
        default:

            ccBoss::Affect();
        }
    }
}

void ccBoss03Leaf::Think()
{
    switch (actNum) {
    case 0:
        if (orderNum) {
            sceVu0CopyVector(pos, master->pos);
            sceVu0CopyVector(dirc, master->dirc);
            OnDraw();
            m_actCnt = 0;
            ChangeAction(19, 3, 4);
        }

        break;

    case 7:
        if (actCount++ > 120) {
            OnExit();
            OffDraw();
            ChangeAction(0, 3, 4);
        }
        break;

    case 14:
        OnThinkDie();
        break;

    case 19:
        OnThinkDrop();
        break;

    case 21:
        OnThinkFire();
        break;

    case 22:
        OnThinkCountDown();
        break;

    case 23:
        OnThinkDestroy();
        break;
    }
}

void ccBoss03Leaf::DeadEffect()
{
    ccSeOn3DNote(0x68, pos, 0x24);
    ccParticleGenerator* gp;
    ccParticleGeneratorParam* gen;
    ccParticleForceFieldParam* ff;
    sceVu0FVECTOR param;
    sceVu0FVECTOR p;

    gen = &g_leafDeadGen;
    ff = g_leafDeadFF;
    gp = new ccParticleGenerator(gen, ff, 0, 0, 0);
    sceVu0CopyVector(gp->pos, pos);
    gp->pTexMod = 0x6C;
    startParticleGenerator(gp);

    ZERO_VECTOR(param);
    param[0] = 0.5f;
    param[1] = 1.0f;
    param[3] = 40.0f;
    sceVu0CopyVector(p, pos);
    p[2] += 50.0f;
    ccBossEffAutoSamonRingCreate(p, dirc, param, 0xC3);
}

void ccBoss03Leaf::OnThinkDie()
{
    switch (actProccess) {
    case 0:
        m_exitAlpha = 1.0f;
        actProccess++;
        ccDeleteCmnd(this);

        m_leafMarker.SetForbid(1);

        ClearCondition();

        DeadEffect();

        break;

    case 1:
        m_exitAlpha -= 1.0f / 30.0f;
        if (m_exitAlpha < 0.0f) {
            m_exitAlpha = 0.0f;
            OnExit();
        }
        setTransparency = transparency = m_exitAlpha;
        break;

    default:
        actProccess = 1;
        break;
    }
}

void ccBoss03Leaf::Init()
{
    sceVu0FVECTOR vec;
    ZERO_VECTOR(vec);

    m_objLeaf->GetWorldPos(pos);

    pos[2] = 0.0f;

    sceVu0CopyVector(dirc, master->dirc);
    sceVu0CopyVector(m_vecRot, dirc);
    sceVu0UnitMatrix(m_matDrop);
    vec[2] = dirc[2];
    sceVu0RotMatrix(m_matDrop, m_matDrop, vec);

    if (slaveID & 1) {
        anm->SetAnm(ccsc, "ANM_ex31atc1", 0);
    }
    else {
        anm->SetAnm(ccsc, "ANM_ex31atc0", 0);
    }

    sceVu0CopyMatrix(m_matLeaf, m_objLeaf->lwMatrix);
    m_bAnmEnd = 0;

    HP = maxHP;

    m_bDrop = 1;

    m_bExplode = 0;
}

inline void ccBoss03Leaf::StartCountDown()
{
    SetBlinkTime(30);
    m_expCntr = 450;
    m_expAlpha = 0.0f;
    m_expBaseAlpha = 0.0f;
    m_expAlphaSpd = 100.0f / m_expCntr;
    m_actCnt = 0;
    m_bPrepareExplode = 0;
    m_expScale = 1.0f;
    m_expScaleSpd = 1.0f / m_expCntr;
    SetBlinkTime(30);
    ChangeAction(22, 3, 4);
}

// Odd slave IDs move 137.6 along the facing, even ones back
inline void ccBoss03Leaf::SetDropPos()
{
    sceVu0FVECTOR p;
    sceVu0FVECTOR v;
    float d;

    ZERO_VECTOR(v);
    if (CheckSlaveID() & 1) {
        d = 137.6f;
    }
    else {
        d = -137.6f;
    }

    v[0] = d * cosf(dirc[2]);
    v[1] = d * sinf(dirc[2]);
    ccTransPosW2P(p, pos);
    sceVu0AddVector(p, p, v);
    ccTransPosP2W(pos, p);
    sceVu0CopyVector(posP, p);
    sceVu0CopyVector(bodyHit.pos, pos);
}

void ccBoss03Leaf::OnThinkDrop()
{
    sceVu0FVECTOR p;
    if (anmStatus) {
        StartCountDown();

        SetDropPos();

        sceVu0CopyVector(p, pos);

        if (CheckSlaveID() & 1) {
            anm->SetAnm(ccsc, "ANM_ex31lea1", 0);
        }
        else {
            anm->SetAnm(ccsc, "ANM_ex31lea0", 0);
        }

        ccEnemyEffDust(p, 30, 4.0f);

        ccSeOn3DNote(0x38, pos, 0x48);

        m_leafMarker.SetForbid(0);

        ccEntryCmnd(this);
    }
}

void ccBoss03Leaf::OnThinkFire()
{
    if (anmStatus) {
        ccBoss03* bs;

        OnExit();
        bs = (ccBoss03*)master;
        bs->OnFireEnd();
    }
}

// Start the boss's explosion action when a leaf's countdown ends, or leave it to the
// next explode-all while the boss is predicting, stopped or held
static inline void StartBossExplosion(ccBoss03* bs)
{
    if (bs->CheckActNum() != 27) {
        bs->m_fPrevRise = bs->pos[2];
        if (bs->CheckActNum() == 4) {
            bs->m_bPrepareExplodeAll = 1;
        }
        else if (bs->stop || bs->condition.hold) {
            bs->m_bPrepareExplodeAll = 1;
        }
        else {
            bs->m_bExplosion = 1;
            bs->moveSpd = 0.0f;
            bs->ChangeAction(27, 3, 4);
            bs->m_bPrepareExplodeAll = 0;
        }
    }
}

void ccBoss03Leaf::OnThinkCountDown()
{
    ccBoss03* parent = (ccBoss03*)master;
    char n;
    sceVu0FVECTOR p;
    sceVu0FVECTOR offset;
    sceVu0IVECTOR fp;
    sceVu0FVECTOR mp;
    sceVu0FVECTOR s;

    // The count pauses while the boss dashes back or the battle is decided
    if (parent->m_bDashCenter || checkPartyAnnihilation() || compulsionGameOver) {
        return;
    }

    if (!m_bPrepareExplode && actCount++ >= 0) {
        if (CheckBlink()) {
            SetBlinkTime((unsigned int)(m_expCntr * 15 * 2) / 450);

            if (m_bBlink) {
                // Unused
                n = 10 - (char)(m_expCntr * 10 / 450 / 2);
                if (n > 10) {
                    n = 10;
                }
            }

            EntryAfterImageAnm(anm, pos, dirc, &m_eai);
        }

        if (m_blinkBaseTime) {
            m_expAlphaSpd = (100.0f - m_expBaseAlpha) / m_blinkBaseTime;
            m_expScaleSpd = 0.5f / m_blinkBaseTime;
        }
        if (m_bBlink) {
            m_expAlpha -= m_expAlphaSpd;
            m_expScale -= m_expScaleSpd;
        }
        else {
            m_expAlpha += m_expAlphaSpd;
            m_expScale += m_expScaleSpd;
        }

        if (m_expScale < 1.0f) {
            m_expScale = 1.0f;
        }
        m_expBaseAlpha += 0.11111111f;
        if (!(m_expBaseAlpha <= 50.0f)) {
            m_expBaseAlpha = 50.0f;
        }
        if (!(m_expAlpha <= 100.0f)) {
            m_expAlpha = 100.0f;
        }
        else if (m_expAlpha < m_expBaseAlpha) {
            m_expAlpha = m_expBaseAlpha;
        }

        if (m_expCntr-- == 0) {
            m_expCntr = 0;

            PrepareExplode();

            StartBossExplosion(parent);

            ccDeleteCmnd(this);
        }
    }

    ZERO_VECTOR(offset);
    sceVu0CopyVector(p, pos);
    offset[2] += 100.0f;
    if (ccCalcTagPos(p, fp, offset)) {
        font->SetType(1);
        font->SetColor(7);
        font->SetPos(fp[0], fp[1]);
        font->ctrl |= 0x10;
        font->MakeSignedNum(2, (slong)((m_expCntr + 29) / 30.0f));
    }

    ZERO_VECTOR(offset);
    ZERO_VECTOR(s);
    ZERO_VECTOR(mp);

    sceVu0CopyVector(mp, pos);

    s[0] = s[1] = s[2] = 3.0f;

    m_leafMarker.m_transparency = m_expAlpha / 100.0f;
    sceVu0CopyVector(m_leafMarker.m_pos, mp);
    sceVu0CopyVector(m_leafMarker.m_scale, s);
    m_leafMarker.Draw();
}

void ccBoss03Leaf::OnThinkDestroy()
{
    if (anmStatus) {
        OnExit();
    }
}

void ccBoss03Leaf::OnExit()
{
    exit = 1;

    NotifyLeafExit((ccBoss03*)master);
    ccDeleteCmnd(this);

    m_bPrepareExplode = 0;
}

void ccBoss03Leaf::PrepareExplode()
{
    sceVu0UnitMatrix(m_matScale);
    sceVu0CopyMatrix(m_matExp, m_matScale);
    m_matScale[0][0] = m_matScale[1][1] = m_matScale[2][2] = 1.5f;

    m_bPrepareExplode = 1;

    ccDeleteCmnd(this);

    m_fShockScale = 1.0f;

    m_effExp->Init((ccEffChunk*)ccscEff->GetChunkAdrsF("EFF_ex31exp2", 0));

    m_exp.Init();

    m_leafMarker.SetForbid(1);

    ClearCondition();
}

// Burst sound cues of an exploding leaf
static inline void PlayLeafBurstSound()
{
    ccSeOnNote(0x23, 0x35);
    ccSeOn(0x38);
}

void ccBoss03Leaf::Order(int n)
{
    orderNum = n;

    switch (n) {
    case 24:
        m_actCnt = 0;
        ChangeAction(19, 3, 4);
        Init();

        ccSeOn3DNote(0xA9, pos, 0x32);

        m_leafMarker.InitAtOnce();
        sceVu0CopyVector(m_leafMarker.m_pos, pos);

        setTransparency = transparency = 1.0f;

        break;
    case 25:

        StartCountDown();
        break;
    case 26:

        m_actCnt = 0;
        m_bExplode = 1;
        PrepareExplode();
        ChangeAction(21, 3, 4);

        PlayLeafBurstSound();

        break;
    case 27:

        if (m_charge && ccCheckParticleGenerator(m_charge)) {
            m_charge->ParticleKill();
            m_charge = 0;
        }

        m_leafMarker.SetForbid(1);

        OnExit();
        break;
    case 28:

        Init();
        m_transparency = 1.0f;
        m_transSpd = 1.0f / anm->GetAnmFrameMax();
        ChangeAction(23, 3, 4);
        break;
    case 29: {
        ccParticleForceFieldParam* ff;
        sceVu0FVECTOR lpos;

        ff = g_energyChargeForceField;

        if (m_charge && ccCheckParticleGenerator(m_charge)) {
            m_charge->ParticleKill();
        }
        m_objLeaf->GetWorldPos(lpos);
        m_charge = new ccParticleGenerator(&g_energyChargeGenerator[1], ff, ff + 3, 0, 0);
        m_charge->distSW = 0;
        sceVu0CopyVector(m_charge->pos, lpos);
        startParticleGenerator(m_charge);

        break;
    }
    case 30:
        if (m_charge && ccCheckParticleGenerator(m_charge)) {
            m_charge->ParticleKill();
            m_charge = 0;
        }
        break;
    }
}

void ccBoss03Leaf::ChangeAction(short act, short forbid, int af)
{
    ccBoss::ChangeAction(act, forbid, af);
    if (af && actNum == 21) {
        anm->SetAnm((ccAnmChunk*)ccscEff->GetChunkAdrsF("ANM_ex31exp1", 0), 0);
    }
    anmStatus = 0;
}

inline int ccBoss03Leaf::CheckBlink()
{
    if (m_blinkInterval-- <= 0) {
        m_blinkInterval = 0;
        m_bBlink ^= 1;

        return 1;
    }

    return 0;
}

inline void ccBoss03Leaf::SetBlinkTime(unsigned int t)
{
    m_blinkInterval = t;
    m_blinkBaseTime = t;
}

ccBoss03LeafExplode::ccBoss03LeafExplode()
{
    ccStream* ccs = ccStream::GetCCSAdrs("xeffect");

    m_eff = new ccEffObj((ccEffChunk*)ccs->GetChunkAdrsF("EFF_ex31exp2", 0));
    m_exp = new ccObj((ccObjChunk*)ccs->GetChunkAdrsF("OBJ_ex31exp1", 0), 0, 0);
}

ccBoss03LeafExplode::~ccBoss03LeafExplode()
{
    delete m_eff;
    delete m_exp;
}

void ccBoss03LeafExplode::Init()
{
    m_stEff.baseAlpha = 0.8f;
    m_stEff.alpha = 0.8f;
    m_stEff.alphaSpd = -0.05f;
    m_stEff.scaleMax = 60.0f;
    m_stEff.scaleSpd = 5.0f;
    m_stEff.scale = 0.0f;

    m_stExp = m_stEff;

    m_stExp.alpha = 1.0f;
}

int ccBoss03LeafExplode::Draw()
{
    sceVu0FMATRIX mat;
    sceVu0FVECTOR vec;

    m_stEff.scale += m_stEff.scaleSpd;
    if (m_stEff.scale >= m_stEff.scaleMax) {
        m_stEff.alpha += m_stEff.alphaSpd;
    }
    if (!(m_stEff.alpha <= 1.0f)) {
        m_stEff.alpha = 1.0f;
    }
    else if (m_stEff.alpha < 0.0f) {
        m_stEff.alpha = 0.0f;
    }

    sceVu0UnitMatrix(mat);

    sceVu0CopyVector(vec, pos);
    vec[2] += 100.0f;
    mat[0][0] = mat[1][1] = mat[2][2] = m_stEff.scale;

    m_eff->eff.transparency = m_stEff.alpha;
    m_eff->eff.scaleX = m_stEff.scale;
    m_eff->eff.scaleY = m_stEff.scale;
    m_eff->SetTransMatrix(vec);
    m_eff->UpdateLWMatrix();
    m_eff->eff.Draw(m_eff->lwMatrix[3], 0);

    m_stExp.scale += m_stExp.scaleSpd;
    if (m_stExp.scale >= m_stExp.scaleMax) {
        m_stExp.alpha += m_stExp.alphaSpd;
    }
    if (!(m_stExp.alpha <= 1.0f)) {
        m_stExp.alpha = 1.0f;
    }
    else if (m_stExp.alpha < 0.0f) {
        m_stExp.alpha = 0.0f;
    }

    mat[0][0] = mat[1][1] = mat[2][2] = m_stExp.scale;
    m_exp->SetTransMatrix(pos);
    sceVu0MulMatrix(mat, m_exp->matrix, mat);
    SetFrameMatrix(m_exp, mat);
    SetFrameTransparency(m_exp, m_stExp.alpha);
    m_exp->Draw(1.0f);

    return m_stExp.alpha ? 0 : 1;
}

void ccBoss03LeafExplode::SetMatrix_PosRotZYX(float* _pos, float* _rot)
{
    sceVu0CopyVector(pos, _pos);
    sceVu0CopyVector(dirc, _rot);
}

ccBoss03LaserShock::ccBoss03LaserShock()
{
    m_ccs = ccStream::GetCCSAdrs("xeffect");

    obj = 0;
    eff = 0;
    transparency = 1.0f;

    eff = new ccEffObj((ccEffChunk*)m_ccs->GetChunkAdrsF("EFF_ex31les2", 0));
}

ccBoss03LaserShock::~ccBoss03LaserShock()
{
    delete eff;
}

void ccBoss03LaserShock::Init(ccObj* o, ccObj* l, int idx)
{
    m_index = idx;
    obj = o;
    leaf = l;

    transparency = 1.0f;
    obj->GetWorldPos(basePos);
    m_bDraw = 0;
    m_actCount = 0;
}

inline void ccBoss03LaserShock::SetDirc(float* d)
{
    sceVu0CopyVector(dirc, d);
}

float ccBoss03LaserShock::Draw()
{
    sceVu0FVECTOR sp, ep, lp;
    int bdraw = 0;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR spd, rot;
    obj->GetWorldPos(sp);
    leaf->GetWorldPos(lp);

    sceVu0CopyVector(ep, sp);
    ep[2] -= 2000.0f;

    sceVu0SubVector(ep, ep, sp);
    sceVu0RotMatrix(mat, leaf->matrix, dirc);
    sceVu0ApplyMatrix(ep, mat, ep);
    sceVu0AddVector(ep, ep, sp);

    if (ccHitCheckLM(sp, ep, 0x20000000) != -1.0f) {
        transparency -= 0.01f;
        if (transparency < 0.0f) {
            bdraw = 1;
            transparency = 0.0f;
        }

        eff->eff.transparency = transparency;
        eff->eff.scaleX = eff->eff.scaleY = 6.0f;
        eff->SetTransMatrix(ep);
        eff->UpdateLWMatrix();
        eff->eff.Draw(eff->lwMatrix[3], 0);

        if (m_actCount++ == 5) {
            if (m_index % 3 == 0) {
                float v = 45.0f;

                ZERO_VECTOR(rot);
                ZERO_VECTOR(spd);
                spd[2] = 10.0f;
                ccParticleExplode(ep, spd, 5.0f, 1);
                spd[2] = 15.0f;
                ccParticleExplode(ep, spd, 5.0f, 1);

                rot[0] = DEG2RAD(-0x4000);
                rot[2] = ccRandF(3.1415927f);
                effSmokeRock(ep, rot, v, 2, 2, -1);

                m_actCount = 0;
            }
        }
    }

    m_bDraw = bdraw;

    return bdraw;
}

ccLeafMark::ccLeafMark()
{
    m_gpSmoke = 0;
    m_gpSmoke2 = 0;

    m_bInitAtOnce = 0;
}

ccLeafMark::~ccLeafMark()
{
    if (m_gpSmoke && ccCheckParticleGenerator(m_gpSmoke)) {
        m_gpSmoke->pauseFlag = 0;
        m_gpSmoke->ParticleKill();
    }

    if (m_gpSmoke2 && ccCheckParticleGenerator(m_gpSmoke2)) {
        m_gpSmoke2->pauseFlag = 0;
        m_gpSmoke2->ParticleKill();
    }
}

void ccLeafMark::Draw()
{
}

void ccLeafMark::InitAtOnce()
{
    if (!m_bInitAtOnce) {
        ccParticleGeneratorParam* gp;
        ccParticleForceFieldParam* ff;
        m_bInitAtOnce = 1;

        gp = g_leafMarkerGen;
        ff = g_leafMarkerFF;

        m_gpSmoke = new ccParticleGenerator(gp, &ff[0], &ff[1], 0, 0);
        m_gpSmoke->SyncPos(m_pos);
        SetTexMod(m_gpSmoke, 0x66);

        m_gpSmoke2 = new ccParticleGenerator(gp, &ff[1], &ff[2], 0, 0);
        m_gpSmoke2->gSyncFlag = 1;
        m_gpSmoke2->SyncPos(m_pos);
        SetTexMod(m_gpSmoke2, 0x66);

        startParticleGenerator(m_gpSmoke);
        startParticleGenerator(m_gpSmoke2);

        SetPause(1);
    }
}

// The story's Magus (its thread, evmng.cpp bossTscb), or 0.
static ccBoss03* pc_magus(ccTscb* t)
{
    if (!t || !t->name || strcmp(t->name, "BOSS03") != 0 || t->param[0] || !t->param[1]) {
        return 0;
    }
    return t->GetPointer<ccBoss03>(1);
}

// The server's order for leaf n (boss.rs leaf_order): drop 24, count again 25, burst 26, gone
// 27, wither 28; 14 broken by a player's hit.
void PC_Boss03Leaf(ccTscb* t, int n, int what)
{
    ccBoss03* bs = pc_magus(t);
    if (!bs || n < 0 || n >= bs->slaveNum[0]) {
        return;
    }
    ccBoss03Leaf* leaf = (ccBoss03Leaf*)bs->slaveCtrl[0] + n;
    switch (what) {
    case 24:
    case 28: // (as EntryLeaf)
        leaf->m_actCnt = 0;
        leaf->OffExit();
        leaf->Order(what);
        break;
    case 25:
    case 26:
    case 27:
        leaf->Order(what);
        break;
    case 14:
        if (leaf->CheckActNum() != 14 && !leaf->CheckExit()) {
            leaf->HP = 0;
            leaf->ClearCondition();
            leaf->ChangeAction(14, 2, 4);
        }
        break;
    }
}

// What the server's Magus decided (boss.rs `hint`): 6 whether it is a target (its rise, fall,
// laser and dashes hide it; the copy's own step that shows it again can be cut short by the
// server's next action).
void PC_Boss03Hint(ccTscb* t, int kind, int a)
{
    ccBoss03* bs = pc_magus(t);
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

// Which of the story's Magus's leaves c is (-1: none).
int PC_Boss03LeafOf(ccTscb* t, ccChar* c)
{
    ccBoss03* bs = pc_magus(t);
    for (int i = 0; bs && c && i < bs->slaveNum[0]; i++) {
        if ((ccChar*)((ccBoss03Leaf*)bs->slaveCtrl[0] + i) == c) {
            return i;
        }
    }
    return -1;
}

// Leaf n of the story's Magus (0: none).
ccChar* PC_Boss03LeafChar(ccTscb* t, int n)
{
    ccBoss03* bs = pc_magus(t);
    if (!bs || n < 0 || n >= bs->slaveNum[0]) {
        return 0;
    }
    return (ccChar*)((ccBoss03Leaf*)bs->slaveCtrl[0] + n);
}

#include "pc_text.h"
#include "source/boss03_registry.inc"
