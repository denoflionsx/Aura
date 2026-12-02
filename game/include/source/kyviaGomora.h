#ifndef KYVIAGOMORA_H
#define KYVIAGOMORA_H

#include "libvu0.h"
#include "source/boss.h"

class ccAnm;
class ccBossCam;
class ccCharBaseParam;
class ccClump;
class ccParticleGenerator;

class kyviaGomora : public ccBoss {
public:
    /* 0x29350 */ ccClump* clumpx;
    /* 0x29354 */ ccClump* clumpw;
    /* 0x29358 */ ccAnm* anmw;
    /* 0x2935C */ int NO;
    /* 0x29360 */ int MoveFlg;
    /* 0x29364 */ int endFlg;
    /* 0x29368 */ unsigned char LifeFlg;
    /* 0x29369 */ unsigned char EnyFlg;
    /* 0x2936C */ int Enyint;
    /* 0x29370 */ float Enyfloat;
    /* 0x29380 */ ENTRYAFTERIMAGE_T t;
    /* 0x293D0 */ int AtkFlg;
    /* 0x293D4 */ int TmpAtkFlg;
    /* 0x293D8 */ int MyAttribute;
    /* 0x293DC */ int AuraLv;
    /* 0x293E0 */ ccParticleGenerator* MyAuraGp;
    /* 0x293F0 */ sceVu0FVECTOR AuraPos;
    /* 0x29400 */ ccBossCam* DammyBossCam;
    /* 0x29404 */ int ripusNUM;
    /* 0x29408 */ int AFcou;
    /* 0x2940C */ int AFtiming;
    /* 0x29410 */ int AtkWait;
    /* 0x29414 */ int AtkTime;
    /* 0x29418 */ unsigned char AtkTmpFLg;
    /* 0x29420 */ sceVu0FVECTOR AtkTarPos;
    /* 0x29430 */ ccCharBaseParam* AtkTarBase;
    /* 0x29434 */ int DpCou;
    /* 0x29438 */ int StopMoveCount;
    /* 0x2943C */ float time;
    /* 0x29440 */ float timeCount;
    /* 0x29444 */ int timeMode;
    /* 0x29448 */ int timeFlg;
    /* 0x2944C */ int stopCount;
    /* 0x29450 */ unsigned char FadeFlg;
    /* 0x29452 */ signed short NowListNum;
    /* 0x29454 */ signed short** MasterList;
    /* 0x29458 */ signed short* GomoraList;
    /* 0x2945C */ signed short KyviaLV;
    /* 0x2945E */ signed short KyviaStep;
    /* 0x29460 */ sceVu0FVECTOR SpVec1;
    /* 0x29470 */ sceVu0FVECTOR SpVec2;
    /* 0x29480 */ sceVu0FVECTOR SpVec3;
    /* 0x29490 */ sceVu0FVECTOR SpVec4;
    /* 0x294A0 */ sceVu0FVECTOR AtkVec1;
    /* 0x294B0 */ sceVu0FVECTOR AtkVec2;
    /* 0x294C0 */ sceVu0FVECTOR AtkVec3;
    /* 0x294D0 */ sceVu0FVECTOR AtkVec4;
    /* 0x294E0 */ sceVu0FVECTOR AtkVec5;
    /* 0x294F0 */ sceVu0FVECTOR AtkVec6;
    /* 0x29500 */ sceVu0FVECTOR AtkVec7;
    /* 0x29510 */ sceVu0FVECTOR AtkVec8;
    /* 0x29520 */ sceVu0FVECTOR DpVec1;
    /* 0x29530 */ sceVu0FVECTOR DpVec2;
    /* 0x29540 */ sceVu0FVECTOR DpVec3;
    /* 0x29550 */ sceVu0FVECTOR DpVec4;
    /* 0x29560 */ sceVu0FVECTOR OffSet;
    /* 0x29570 */ sceVu0FVECTOR* CorePos;
    /* 0x29580 */ sceVu0FVECTOR DiscPos;
    /* 0x29590 */ sceVu0FVECTOR HitOffSet;
    /* 0x295A0 */ sceVu0FVECTOR QuakeVector;
    /* 0x295B0 */ sceVu0FVECTOR EnterVec;
    /* 0x295C0 */ sceVu0FVECTOR Departure;
    /* 0x295D0 */ int MovePattern;
    /* 0x295D4 */ unsigned char DeadVoiceFlg;
    /* 0x295D8 */ float Alpha;
    /* 0x295DC */ int KyviaExFlg;
    /* 0x295E0 */ unsigned char StFlg;
    /* 0x295E4 */ int state;
    /* 0x295E8 */ int tmpstate;

    kyviaGomora();
    // Overrides in vtable order
    void Action();
    void Think();
    void Move();
    void Affect();
    void Main();
    ~kyviaGomora();
    void InitData();
    void ResetData();
    void KyviaExModeOn_G();
    void GomoraInit(int kLv);
    int GetAttribute();
    int StartInit();
    void Start()
    {
        timeFlg = 1;
        state = 1;
    }

    void SetGomoraState(int sta);
    int DepartureMove();
    void NextGList();
    void ListStepUp(int num);
    void TargetSetting();
    void ActionEnd();
    void ActionDecision();
    void TimeAuraCount();
    void CheckCountAtkTime();
    ccChar* RndTarget();
    int GetRndSkill(int type);
    void MoveGomora();
    void FadeGomora();
    void SwitchActionPattern();
    void MoveSpline(float* point1, float* point2, float* point3, float* point4, float SetT);
    void SetSpPoint();
    void SetAtkPoint();
    void SetDiscPos(float* POS);
    void SetMasterPos(float (*POS)[4]);
}; /* size 0x295F0 */

#endif
