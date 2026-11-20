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
    ~kyviaGomora();
    void Main();
    void Move();
    void Affect();
    void Action();
    void Think();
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
#ifndef PC_PORT
typedef char check_size_kyviaGomora[sizeof(kyviaGomora) == 0x295F0 ? 1 : -1];
#endif

static signed short GomoList1_1[5] = { 3, 3, 3, 2, 0 };
static signed short GomoList1_2[5] = { 0, 1, 1, 1, 2 };
static signed short GomoList1_3[5] = { 3, 3, 0, 1, 2 };
static signed short* Gomora1[4] = { GomoList1_1, GomoList1_2, GomoList1_3, 0 };
static signed short GomoList2_11[5] = { 3, 3, 3, 4, 4 };
static signed short GomoList2_12[5] = { 0, 3, 3, 3, 4 };
static signed short GomoList2_21[5] = { 1, 3, 3, 3, 4 };
static signed short GomoList2_22[5] = { 0, 3, 3, 3, 4 };
static signed short GomoList2_23[5] = { 0, 0, 3, 3, 1 };
static signed short GomoList4_11[5] = { 3, 3, 3, 4, 4 };
static signed short GomoList4_12[5] = { 0, 3, 3, 4, 4 };
static signed short GomoList4_21[5] = { 1, 3, 3, 3, 4 };
static signed short GomoList4_22[5] = { 0, 3, 3, 3, 4 };
static signed short GomoList4_23[5] = { 0, 3, 3, 3, 1 };
static signed short GomoList4_EX_1[5] = { 3, 3, 3, 4, 4 };
static signed short GomoList4_EX_2[5] = { 1, 3, 3, 4, 4 };
static signed short* Gomora2_1[4] = { GomoList2_11, GomoList2_11, GomoList2_12, 0 };
static signed short* Gomora2_2[4] = { GomoList2_21, GomoList2_22, GomoList2_23, 0 };
static signed short* Gomora4_1[4] = { GomoList4_11, GomoList4_12, GomoList2_21, 0 };
static signed short* Gomora4_2[4] = { GomoList4_21, GomoList4_22, GomoList4_23, 0 };
static signed short* Gomora4_3[4] = { GomoList2_21, GomoList2_22, GomoList2_23, 0 };
static signed short* Gomora4_EX[3] = { GomoList4_EX_1, GomoList4_EX_2, 0 };
static signed short** AllGomoraList_1[2] = { Gomora1, 0 };
static signed short** AllGomoraList_2[3] = { Gomora2_1, Gomora2_2, 0 };
static signed short** AllGomoraList_4[5] = { Gomora4_1, Gomora4_2, Gomora4_3, Gomora4_EX, 0 };
static signed short Skill_VARIOUS[7] = { 156, 157, 158, 159, 160, 161, 162 };
static signed short Skill_DOWNER[12] = { 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174 };

#endif
