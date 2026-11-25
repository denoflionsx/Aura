#ifndef BOSS02_H
#define BOSS02_H

#include "source/boss.h"
#include "source/bosseff.h"

class ccTscb;

class ccSkillParam;
class BreakMirror;
class ccBoss02Slave;

class ccBoss02 : public ccBoss {
public:
    /* 0x29350 */ ccAnm* anmw;
    /* 0x29360 */ sceVu0FVECTOR InitVector;
    /* 0x29370 */ int ActionFlg;
    /* 0x29374 */ unsigned char Escape;
    /* 0x29375 */ unsigned char EnyFlg;
    /* 0x29378 */ int Enyint;
    /* 0x2937C */ float Enyfloat;
    /* 0x29380 */ int EntryFlg;
    /* 0x29384 */ int EPITAPH_FLG;
    /* 0x29388 */ int ddFlg;
    /* 0x2938C */ float Hipos;
    /* 0x29390 */ ENTRYAFTERIMAGE_T t;
    /* 0x293E0 */ ccEffSamonRing* samon;
    /* 0x293E4 */ int samonID;
    /* 0x293E8 */ int NowMode;
    /* 0x293EC */ int PatEndMode[3];
    /* 0x293F8 */ unsigned char PatEndFlg;
    /* 0x293FC */ int LockTargetFlg;
    /* 0x29400 */ int flg;
    /* 0x29404 */ int MoveFlg;
    /* 0x29408 */ int endFlg;
    /* 0x2940C */ int temphi;
    /* 0x29410 */ float Rotate;
    /* 0x29414 */ float Dircsub;
    /* 0x29418 */ float SubHi;
    /* 0x2941C */ float ActionStartFlg;
    /* 0x29420 */ float m;
    /* 0x29424 */ float PosB;
    /* 0x29428 */ float PosA;
    /* 0x2942C */ unsigned char PFlg;
    /* 0x29430 */ float pDist;
    /* 0x29434 */ float MAXRangeX;
    /* 0x29438 */ float MAXRangeY;
    /* 0x2943C */ int cou;
    /* 0x29440 */ int DMGcou;
    /* 0x29444 */ int AFcou;
    /* 0x29448 */ int AFtiming;
    /* 0x2944C */ int NO;
    /* 0x29450 */ int SubNO;
    /* 0x29454 */ int MirrorPros;
    /* 0x29458 */ int MonsterID;
    /* 0x2945C */ float SubSpeed;
    /* 0x29460 */ float Alpha;
    /* 0x29464 */ int BackStepDist;
    /* 0x29468 */ unsigned char ExSpinBackFlg;
    /* 0x2946C */ int EscapeActCou;
    /* 0x29470 */ int DmgCount;
    /* 0x29474 */ int DmgWait;
    /* 0x29478 */ int Dmgtime;
    /* 0x2947C */ ccSkillParam* SkAtk;
    /* 0x29480 */ unsigned int DefaultARGB;
    /* 0x29484 */ unsigned int ExARGB;
    /* 0x29488 */ float CamDist;
    /* 0x29490 */ sceVu0FVECTOR ZoomVec;
    /* 0x294A0 */ sceVu0FVECTOR ZoomView;
    /* 0x294B0 */ sceVu0FVECTOR CamPos;
    /* 0x294C0 */ sceVu0FVECTOR CamView;
    /* 0x294D0 */ sceVu0FMATRIX CamMat;
    /* 0x29510 */ int SkillID;
    /* 0x29520 */ sceVu0FVECTOR QuakeVector;
    /* 0x29530 */ sceVu0FVECTOR Tdirc;
    /* 0x29540 */ sceVu0FVECTOR Tdist;
    /* 0x29550 */ sceVu0FVECTOR CamRot;
    /* 0x29560 */ sceVu0FVECTOR RotVec;
    /* 0x29570 */ sceVu0FVECTOR SubVec;
    /* 0x29580 */ float Rot;
    /* 0x29584 */ float SubRot;
    /* 0x29590 */ sceVu0FVECTOR vecCenter;
    /* 0x295A0 */ sceVu0FVECTOR vecCenterP;
    /* 0x295B0 */ sceVu0FVECTOR* targetPOS;
    /* 0x295B4 */ ccBossParam* bparam;
    /* 0x295B8 */ ccBossParamData* bdata;
    /* 0x295BC */ ccIBossEff* DeadEff;

    static ccBoss02* THIS;

    ccBoss02();
    virtual ~ccBoss02();
    virtual void Move();
    virtual void Action();
    virtual void Main();
    virtual void Affect();
    virtual void Think();
    void ResetData();
    void ActionDecision();
    void ActionEnd();
    void SwitchActionPattern(int);
    void Pattern01();
    void Pattern02();
    void Pattern03(int);
    void Pattern05(int);
    void Pattern06();
    void Pattern07();
    void Pattern08();
    void Pattern10();
    void Pattern11(int);
    void SkillAttack();
    void DataDrainAtk();
    int GetRndSkill_INIS(int);
    void Checkstate();
    unsigned char CheckRange(float*);
    ccChar* RndTarget();
    void ParticularCount();
    void SetCameraEyes();
    void CharALLHold();
    void CharRangeHold();
    void LockTarget();
    void UnLockTarget();
    void DmgCheckCount();
    void MagicSquare();
    static int MagicDamage(float*, int);
    void EnemyAttack();
    void AllAttack();
    void IceAttack();
    void ThunderAttack();
    void BlazeAttack();
    virtual void Slave();
    int EntrySlave(int, int);
}; /* size 0x295C0 */
#ifndef PC_PORT
typedef char check_size_ccBoss02[sizeof(ccBoss02) == 0x295C0 ? 1 : -1];
#endif

class ccBoss02Slave : public ccBoss {
public:
    /* 0x29350 */ ccEffSamonRing* samon;
    /* 0x29354 */ int samonID;
    /* 0x29358 */ float Dist;
    /* 0x2935C */ float Dirc;
    /* 0x29360 */ float Transparency;
    /* 0x29364 */ unsigned char EnyFlg;
    /* 0x29370 */ sceVu0FVECTOR Pos;
    /* 0x29380 */ sceVu0FVECTOR Rot;
    /* 0x29390 */ sceVu0FVECTOR scale;
    /* 0x293A0 */ ccStream* Effccsc;
    /* 0x293A4 */ ccAnm* EffAnm;
    /* 0x293A8 */ ccClump* EffCmp;
    /* 0x293B0 */ sceVu0FVECTOR spin;
    /* 0x293C0 */ sceVu0FVECTOR TargetPOS;
    /* 0x293D0 */ int StartCount;
    /* 0x293D4 */ int MyNo;
    /* 0x293D8 */ int flg;
    /* 0x293DC */ unsigned char EndFlg;
    /* 0x293E0 */ BreakMirror* Mirror;
    /* 0x293E4 */ ccBossCam* bcamera;
    /* 0x293F0 */ sceVu0FVECTOR QuakeVector;
    /* 0x29400 */ int QuakeTime;

    ccBoss02Slave();
    void SetMonster(int);
    void EnemyAttackStream(int);
    virtual ~ccBoss02Slave();
    void SetStartPosition();
    virtual void Think();
    void EnemyBurst();
    void GetPosRot(float (*)[4], float (*)[4]);
    void GetMasterTarget();
    void SetTan();
    void SetLotate();
    int GetEndFlg()
    {
        return EndFlg;
    }
#ifdef PC_PORT
    virtual void RedrawThinkEff();
#endif
}; /* size 0x29410 */
#ifdef __MWERKS__
typedef char check_size_ccBoss02Slave[sizeof(ccBoss02Slave) == 0x29410 ? 1 : -1];
#endif

void ccThBoss02(ccTscb* tscb);

#endif
