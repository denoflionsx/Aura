#ifndef BOSS_H
#define BOSS_H

#include "source/common.h"
#include "source/vector.h"
#include "system/libccs2.h"
#include "system/syslayer.h"

class ccSkillParam;

class ccBossAfterImageManager;
class ccBossCam;
class ccClump;
class ccIBossEff;
class ccLayer;
class ccScFade;

// The typedef name is ours
typedef void (*ccBossBlurFunc)(float*, float*, unsigned int*);

class ccBossBlur {
public:
    /* 0x00 */ ccLayer* m_defLayer;
    /* 0x04 */ ccLayer* m_setLayer;
    /* 0x08 */ ccBufferSampling* m_bs;
    /* 0x0C */ float m_scale;
    /* 0x10 */ float m_endScale;
    /* 0x14 */ float m_rot;
    /* 0x18 */ float m_endRot;
    /* 0x1C */ unsigned int m_abgr;
    /* 0x20 */ unsigned int m_endAbgr;
    /* 0x24 */ int m_enabled;
    /* 0x28 */ int m_exit;
    /* 0x2C */ ccBossBlurFunc m_func;

    ccBossBlur()
    {
        m_defLayer = new ccLayer;
        m_defLayer->Init(200, sysLayer.view);
        SetLayer(m_defLayer);
        m_bs = new ccBufferSampling;
        m_scale = 1.01f;
        m_rot = 0.0f;
        m_abgr = 0x40808080;
        m_func = 0;
        m_enabled = 0;
        m_endScale = m_scale;
        m_endRot = m_rot;
        m_endAbgr = m_abgr;
    }

    void SetLayer(ccLayer* l)
    {
        if (!l) {
            m_setLayer = m_defLayer;
        }
        else {
            m_setLayer = l;
        }
    }

    ~ccBossBlur()
    {
        delete m_defLayer;
        delete m_bs;
    }

    void Main();
    void Enable()
    {
        m_enabled = 1;
        m_exit = 0;
    }

    // Fades out from the current parameters
    void Disable()
    {
        m_enabled = 0;
        m_endScale = m_scale;
        m_endRot = m_rot;
        m_endAbgr = m_abgr;
    }

    void SetFunc(ccBossBlurFunc func)
    {
        m_func = func;
    }

    void SetAbgr(unsigned int abgr)
    {
        m_abgr = abgr;
    }

    unsigned int GetAbgr()
    {
        return m_abgr;
    }

    void SetScale(float scale)
    {
        m_scale = scale;
    }

    void SetRot(float rot)
    {
        m_rot = rot;
    }
}; /* size 0x30 */
#ifndef PC_PORT
typedef char check_size_ccBossBlur[sizeof(ccBossBlur) == 0x30 ? 1 : -1];
#endif

class ccBossParam {
public:
    /* 0x00 */ ccCharParamElement real;
    /* 0x20 */ ccCharParamElement temp;
    /* 0x40 */ ccCharParamElement time;
    /* 0x60 */ signed short PP;
    /* 0x62 */ signed short PPcount;
    /* 0x64 */ signed short PPrestore;

    void SetPP(short pp)
    {
        PP = pp;
    }
}; /* size 0x66 */
#ifndef PC_PORT
typedef char check_size_ccBossParam[sizeof(ccBossParam) == 0x66 ? 1 : -1];
#endif

class ENTRYAFTERIMAGE_T {
public:
    /* 0x00 */ unsigned int color;
    /* 0x04 */ float colorAlpha;
    /* 0x08 */ float colorSpd;
    /* 0x0C */ float maxFrame;
    /* 0x10 */ float transparency;
    /* 0x14 */ float transSpd;
    /* 0x20 */ sceVu0FVECTOR ss;
    /* 0x30 */ sceVu0FVECTOR es;
    /* 0x40 */ float scaleTime;

    ENTRYAFTERIMAGE_T()
    {
        color = -1;
        colorAlpha = 0.0f;
        colorSpd = 0.0f;
        maxFrame = 0.0f;
        transparency = 0.0f;
        transSpd = 0.0f;
        ClearVector(ss);
        ClearVector(es);
        scaleTime = 0.0f;
    }
}; /* size 0x50 */
#ifndef PC_PORT
typedef char check_size_ENTRYAFTERIMAGE_T[sizeof(ENTRYAFTERIMAGE_T) == 0x50 ? 1 : -1];
#endif

// The typedef name is ours
typedef void (*ccPreDrawCB)(ccAnm*);

class ccBossAfterImageEx : public ccCoord {
public:
    /* 0x90 */ ccBossAfterImageManager* m_mngr;
    /* 0xA0 */ ccAnm m_anm;
    /* 0x1B0 */ sceVu0FVECTOR m_pos;
    /* 0x1C0 */ sceVu0FVECTOR m_dirc;
    /* 0x1D0 */ sceVu0FVECTOR m_scale;
    /* 0x1E0 */ ENTRYAFTERIMAGE_T m_eai;
    /* 0x230 */ int m_bDrawing;
    /* 0x240 */ sceVu0FMATRIX dbg_mat;
    /* 0x280 */ ccPreDrawCB m_preDrawCB;

    ccBossAfterImageEx();
    ~ccBossAfterImageEx();

    void SetManager(ccBossAfterImageManager* m)
    {
        m_mngr = m;
    }

    void Init(ccAnm* l_anm, float* p, float* d, ENTRYAFTERIMAGE_T* eai, unsigned int sw);
    void Release();
    int Draw();
}; /* size 0x290 */
#ifndef PC_PORT
typedef char check_size_ccBossAfterImageEx[sizeof(ccBossAfterImageEx) == 0x290 ? 1 : -1];
#endif

class ccBossAfterImageManager {
public:
    /* 0x00 */ ccBossAfterImageEx afterImgs[256];
    /* 0x29000 */ sceVu0FVECTOR pos;
    /* 0x29010 */ sceVu0FVECTOR dirc;
    /* 0x29020 */ int maxAfterImgs;
    /* 0x29024 */ int bInitialized;
    /* 0x29028 */ int blendType;
    /* 0x29030 */ sceVu0FVECTOR m_shadowVector;
    /* 0x29040 */ float m_shadowLength;
    /* 0x29044 */ ccPreDrawCB m_setPreDrawCB;

    ccBossAfterImageManager();
    virtual ~ccBossAfterImageManager();
    ccBossAfterImageEx* EntryAfterImageAnm(ccAnm* a, ENTRYAFTERIMAGE_T* eai, float* p, float* d);
    void Release();
    int GetMaxAfterImgs()
    {
        return maxAfterImgs;
    }

    void Draw()
    {
        int n;
        ccBossAfterImageEx* ai;
        int i;

        if (bInitialized) {
            n = maxAfterImgs;
            ai = afterImgs;
            for (i = 0; i < n; ai++, i++) {
                if (ai->m_bDrawing) {
                    ai->Draw();
                }
            }
        }
    }
}; /* size 0x29050 */
#ifdef __MWERKS__
typedef char check_size_ccBossAfterImageManager[sizeof(ccBossAfterImageManager) == 0x29050 ? 1 : -1];
#endif

class ccBossParamData {
public:
    /* 0x00 */ ccCharBaseParam base;
    /* 0x24 */ signed short maxHP;
    /* 0x26 */ signed short maxSP;
    /* 0x28 */ ccCharParamElement elm;
    /* 0x48 */ ccBattleEffect beff;
    /* 0x52 */ signed short maxPP;
    /* 0x54 */ signed short pDefPP;
    /* 0x56 */ signed short mDefPP;
    /* 0x58 */ int item[3];
    /* 0x64 */ signed short Exdefense;
}; /* size 0x68 */
#ifndef PC_PORT
typedef char check_size_ccBossParamData[sizeof(ccBossParamData) == 0x68 ? 1 : -1];
#endif

ccBossParamData* ccGetBossParam(int id);

class ccBoss : public ccChar {
public:
    /* 0xE0 */ ccBossParam param;
    /* 0x148 */ ccBossBlur* bossBlur;
    /* 0x14C */ ccBossCam* bossCam;
    /* 0x150 */ int bossCamSW;
    /* 0x154 */ ccStream* ccscEff;
    /* 0x160 */ sceVu0FVECTOR targetPos;
    /* 0x170 */ sceVu0FVECTOR targetPosP;
    /* 0x180 */ float targetDist;
    /* 0x184 */ float targetDirc;
    /* 0x188 */ float moveSpd;
    /* 0x18C */ float moveDirc;
    /* 0x190 */ sceVu0FVECTOR moveVector;
    /* 0x1A0 */ signed short stopCount;
    /* 0x1A2 */ signed short actNum;
    /* 0x1A4 */ signed short actProccess;
    /* 0x1A6 */ signed short actCount;
    /* 0x1A8 */ char** actAnmTbl;
    /* 0x1B0 */ sceVu0FVECTOR actPos;
    /* 0x1C0 */ sceVu0FVECTOR actDirc;
    /* 0x1D0 */ char actForbid;
    /* 0x1D1 */ char anmStatus;
    /* 0x1D2 */ char stop;
    /* 0x1D3 */ char cheatHP;
    /* 0x1D4 */ char exit;
    /* 0x1D5 */ char drawSW;
    /* 0x1D6 */ char bodyHitSW;
    /* 0x1D7 */ char lockPlayer;
    /* 0x1D8 */ char epitaph;
    /* 0x1DC */ int menuForbid;
    /* 0x1E0 */ sceVu0FVECTOR centerPos;
    /* 0x1F0 */ sceVu0FVECTOR centerPosP;
    /* 0x200 */ float centerDist;
    /* 0x204 */ float centerDirc;
    /* 0x208 */ int* patTbl;
    /* 0x20C */ int patIndex;
    /* 0x210 */ int patNum;
    /* 0x214 */ int waitPatNum;
    /* 0x220 */ sceVu0FVECTOR dashPos;
    /* 0x230 */ sceVu0FVECTOR dashPrevPos;
    /* 0x240 */ ccCharHit bodyHit;
    /* 0x290 */ ccBoss* slaveCtrl[4];
    /* 0x2A0 */ int slaveNum[4];
    /* 0x2B0 */ ccBoss* master;
    /* 0x2B4 */ int slaveID;
    /* 0x2B8 */ int orderNum;
    /* 0x2BC */ int m_bEraseTarget;
    /* 0x2C0 */ int m_bBodyHitOnErase;
    /* 0x2D0 */ ccBossAfterImageManager m_aiMngr;
    /* 0x29320 */ unsigned char m_bUseAfterImage;
    /* 0x29321 */ char drawAfterImageSW;
    /* 0x29324: vtable pointer; declarations below follow vtable order. */
    virtual void PreDrawAnm();
    virtual ccChar* SelectTarget(int targetType, float radius);
    virtual int IsValidArea(float* _posP);
    virtual void CalcTargetInfo();
    virtual ~ccBoss();
    virtual void Main();
#ifdef PC_PORT
    virtual void RedrawThinkEff()
    {
    }
    // Think-time draws are made on ticks: they are made again on the rendered frames up to the next one.
    ccAnm* pcThinkParts; // a DrawParts call (PcKeepThinkParts)
    int pcThinkPartsCf;
    unsigned int pcThinkPartsTick;
    unsigned int pcThinkDrawTick; // a subclass's own draw (PcMarkThinkDraw), tested by its RedrawThinkEff
    void PcKeepThinkParts(ccAnm* pa, int cf)
    {
        pcThinkParts = pa;
        pcThinkPartsCf = cf;
        pcThinkPartsTick = PC_FixedTickCount();
    }
    void PcMarkThinkDraw()
    {
        pcThinkDrawTick = PC_FixedTickCount();
    }
    int PcThinkDrawn()
    {
        return pcThinkDrawTick == PC_FixedTickCount();
    }
    void PcRedrawThink();
#endif
    virtual void Move();
    virtual void Affect();
    virtual void ChangeAction(short n, short forbid, int af);
    virtual int CheckActNum()
    {
        return actNum;
    }

    virtual void DrawParts(ccAnm* pa, int cf);
    virtual void DrawPartsClump(ccClump* pa);
    virtual void ExecPattern(int pat, int p0, int p1, int p2);
    virtual int ExecPatternIndex(int* patTbl, int index);
    virtual void SetPatternTbl(int* tbl)
    {
        patTbl = tbl;
        patIndex = 0;
    }

    virtual void ChangeNextPattern();
    virtual int CheckEpitaph()
    {
        return epitaph;
    }

    virtual int CheckExit()
    {
        return exit;
    }

    virtual void OffExit()
    {
        exit = 0;
    }

    virtual void OnExit()
    {
        exit = 1;
    }

    virtual void OffDraw()
    {
        drawSW = 0;
    }

    virtual void OnDraw()
    {
        drawSW = 1;
    }

    virtual void OffBodyHit()
    {
        bodyHitSW = 0;
    }

    virtual void OnBodyHit()
    {
        bodyHitSW = 1;
    }

    virtual void OffCheatHP()
    {
        cheatHP = 0;
    }

    virtual void OnCheatHP()
    {
        cheatHP = 1;
    }

    virtual signed short GetPP()
    {
        return ((ccBossParam*)personality)->PP;
    }

    virtual signed short GetMaxPP()
    {
        return ccGetBossParam(base->id)->maxPP;
    }

    virtual void SpdUp(float ms, float rate);
    virtual void SpdDown(float ms, float rate);
    virtual void SetMaster(ccBoss* m, int n)
    {
        master = m;
        slaveID = n;
    }

    ccBoss* GetMaster()
    {
        return master;
    }

    void SetStopTime(int t)
    {
        m_stopTime = t;
        m_stopCounter = 0;
    }

    virtual void Order(int on)
    {
        orderNum = on;
    }

    virtual int CheckSlaveID()
    {
        return slaveID;
    }

    virtual void Action()
    {
    }

    virtual void Think()
    {
    }

    virtual void Slave()
    {
    }

    /* 0x29328 */ int m_stopTime;
    /* 0x2932C */ int m_stopCounter;
    /* 0x29330 */ char useBossEffect;
    /* 0x29331 */ char effSW;
    /* 0x29334 */ int bReserveForbidMenu;
    /* 0x29338 */ int bReserveForbidChatExcept;
    /* 0x2933C */ char stageSW;
    /* 0x29340 */ ccLayer* stageLayer;
    /* 0x29344 */ ccScFade* scStageFade;
    /* 0x29348 */ char useStageEff;
    /* 0x2934C */ int bStageEffFlag;

    ccBoss();
    void InitAfterImage(ccAnm* anm, int n);
    void Draw();
    void ReleaseAfterImage();
    ccBossAfterImageEx* EntryAfterImage(ENTRYAFTERIMAGE_T* eai);
    void DrawAfterImages();
    void SetBlendTypeAfterImage(unsigned char t);
    ccBossAfterImageEx* EntryAfterImageAnm(ccAnm* a, float* p, float* d, ENTRYAFTERIMAGE_T* eai);
    void EraseCmndTarget();
    void EntryCmndTarget();
    void InitBossEffect(int n);
    void DrawBossEffect();
    void InitBossCamera(float height, float depth);
    void InitCenterPos();
    void LockPlayer(int chatExcept);
    void UnlockPlayer();
    int BeginStageEffect(int rgba, int t0, int t1, int t2);
    void EndStageEffect(int& id, int rgba, int t);
    void InitStageEffect();
    void DrawStageEffect();
    int CheckStageEffect(int id);
    void CalcEffectCameraPos(float* tpos, float d, float* p);
    void OffBossCamera();
    ccIBossEff* BeginDeadEffect(float dist, float height);
    int IsEraseTarget()
    {
        return m_bEraseTarget;
    }
}; /* size 0x29350 */
#ifdef __MWERKS__
typedef char check_size_ccBoss[sizeof(ccBoss) == 0x29350 ? 1 : -1];
#endif

int ccBossSkillDamage(ccBoss* attacker, ccChar* target, int skillID);
int ccBossSkillDamage(ccBoss* attacker, float* tPos, int skillID);

ccSkillParam* ccGetBossSkillParam(int skillID);

void ccSetFileListBoss(int id);

ccTscb* ccBossEntryStart(int bn);
int ccBossSkillDamage(ccBoss* attacker, float* tPos, ccSkillParam* skillParam);

void ccThBoss01(ccTscb* tscb);
void ccThBoss03(ccTscb* tscb);
void ccThBoss04(ccTscb* tscb);
void ccThBoss05(ccTscb* tscb);
void ccThBoss06(ccTscb* tscb);
void ccThBoss07(ccTscb* tscb);
void ccThBoss08(ccTscb* tscb);
void ccThKyvia01(ccTscb* tscb);
void ccThKyvia02(ccTscb* tscb);
void ccThKyvia03(ccTscb* tscb);
void ccThKyvia04(ccTscb* tscb);

#endif
