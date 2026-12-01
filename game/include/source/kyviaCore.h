#ifndef KYVIACORE_H
#define KYVIACORE_H

#include "libvu0.h"
#include "source/boss.h"
#include "source/particle.h"

class ccAnm;
class ccBossCam;
class ccClump;
class kyviaGomora;

class kyviaCore : public ccBoss {
public:
    /* 0x29350 */ ccClump* clumpx;
    /* 0x29354 */ ccClump* clumpw;
    /* 0x29358 */ ccAnm* anmw;
    /* 0x2935C */ int Myattribute;
    /* 0x29360 */ ccParticleGenerator* Aura;
    /* 0x29364 */ ccParticleGenerator* Aura2;
    /* 0x29370 */ ccParticleForceField ff;
    /* 0x293A0 */ int NO;
    /* 0x293A4 */ int MoveFlg;
    /* 0x293A8 */ int endFlg;
    /* 0x293AC */ int CoreState;
    /* 0x293B0 */ int tempState;
    /* 0x293B4 */ int AtkMeter;
    /* 0x293B8 */ unsigned char DeadFlg;
    /* 0x293BC */ int DeadCount;
    /* 0x293C0 */ unsigned char ThinkLock;
    /* 0x293C2 */ signed short kAtkFlg;
    /* 0x293C4 */ signed short kDmgFlg;
    /* 0x293C8 */ int AtkThink;
    /* 0x293CC */ signed short KyviaLV;
    /* 0x293CE */ signed short KyviaStep;
    /* 0x293D0 */ signed short ConeVoiceCou;
    /* 0x293D4 */ int KyviaExFlg;
    /* 0x293D8 */ ccBossCam* DammyBossCam;
    /* 0x293DC */ int NowGomoraNum;
    /* 0x293E0 */ int GomoraCount;
    /* 0x293E4 */ int GcuntRimit;
    /* 0x293E8 */ int GsCount;
    /* 0x293EC */ int GsRimit;
    /* 0x293F0 */ unsigned char GomoraFlg[5];
    /* 0x293F6 */ signed short Gomorahold;
    /* 0x293F8 */ int GomoraMeter;
    /* 0x293FC */ int GomoraLock;
    /* 0x29400 */ signed short GomoraMode;
    /* 0x29410 */ sceVu0FVECTOR GomoraKpos;
    /* 0x29420 */ float time;
    /* 0x29424 */ float timeCount;
    /* 0x29428 */ float timeFlg;
    /* 0x2942C */ float TempTime;
    /* 0x29430 */ int timeMode;
    /* 0x29434 */ int TempTimeMode;
    /* 0x29440 */ sceVu0FVECTOR SpVec1;
    /* 0x29450 */ sceVu0FVECTOR SpVec2;
    /* 0x29460 */ sceVu0FVECTOR SpVec3;
    /* 0x29470 */ sceVu0FVECTOR SpVec4;
    /* 0x29480 */ sceVu0FVECTOR DeadPos;
    /* 0x29490 */ sceVu0FVECTOR DeadRot;
    /* 0x294A0 */ sceVu0FVECTOR OffSet;
    /* 0x294B0 */ sceVu0FMATRIX Mat;
    /* 0x294F0 */ ENTRYAFTERIMAGE_T t;
    /* 0x29540 */ unsigned char StFlg;
    /* 0x29544 */ float Alpha;
    /* 0x29550 */ sceVu0FVECTOR DiscPos;
    /* 0x29560 */ sceVu0FVECTOR fVec;
    /* 0x29570 */ signed short EscapeCou;
    /* 0x29574 */ int DmgCount;
    /* 0x29578 */ int DmgWait;
    /* 0x2957C */ int NowDmgtime;
    /* 0x29580 */ int Dmgtime;
    /* 0x29584 */ int ThinkProccess;
    /* 0x29588 */ unsigned char ImgFlg;
    /* 0x2958C */ int AFcou;
    /* 0x29590 */ int AFtiming;
    /* 0x29594 */ unsigned char FadeFlg;
    /* 0x29598 */ int db_Flg;
    /* 0x2959C */ int MovePattern;

    kyviaCore();
    // Overrides in vtable order
    void Action();
    void Think();
    void Affect();
    void Slave();
    void Main();
    ~kyviaCore();
    void InitData();
    void ResetData();
    void CoreInit(signed short kLv);
    void SetCoreBaseParam(int kLv, int attribute);
    void StartInit();
    void ActionStart();
    void ActionStart_K();
    void KyviaExModeOn();
    void CoreVoice(int Mode);
    void ThinkESCAPE();
    void ChangeAttribute();
    void CharHoldON(float* Vec, int RangeX, int RangeY);
    void FadeCore();
    void EndFadeEX();
    unsigned char FadeCheck();
    unsigned char GetGomoraState(int CheckCase);
    void JudgmentDmgAnm();
    void CheckCountAtkTime();
    void CheckCountGomora();
    void CheckCountAtkTimeEX();
    void CheckCountGomoraEX();
    void SetCoreState(int ste);
    int GetActNum();
    void ActionEnd();
    void ActionDecision();
    void SwitchActionPattern();
    void MoveSpline(float* point1, float* point2, float* point3, float* point4);
    void SetEnterPos(float* Setpos);
    void SetSpPoint();
    int EntrySlave(int sn, int on);
    kyviaGomora* GetGomoraTbl();
    void StepGomoraList();
    void StepAllGomoraList();
    int KillGomora();
    int AtkGomora();
    void FadeOutGomora();
    void FadeInGomora();
    void EntryGomora();
    void StartGomora();
    int CheckGomoraSkillAct(int ID);

    void SetAtkFlag(short f)
    {
        kAtkFlg = f;
    }

    // Mutation
    short GetAtkFlag()
    {
        return kAtkFlg;
    }

    // Kyvia04 reads the core count through a getter.
    int GetDeadCount()
    {
        return DeadCount;
    }

    void SetDammyBossCam(ccBossCam* c)
    {
        DammyBossCam = c;
    }
}; /* size 0x295A0 */

// Catmull-Rom point; zero time gives *base
inline void Spline(float* pos, float* p1, float* p2, float* p3, float* p4, float time, float* base)
{
    float b1;
    float b2;
    float b3;
    float b4;
    float T2;
    float T3;

    if (time == 0.0f) {
        time = *base;
    }

    T2 = time * time;
    T3 = T2 * time;
    b1 = -0.5f * T3 + T2 - 0.5f * time;
    b2 = 1.0f + (1.5f * T3 + -2.5f * T2);
    b3 = 0.5f * time + (-1.5f * T3 + 2.0f * T2);
    b4 = 0.5f * T3 - 0.5f * T2;
    pos[0] = p1[0] * b1 + p2[0] * b2 + p3[0] * b3 + p4[0] * b4;
    pos[1] = p1[1] * b1 + p2[1] * b2 + p3[1] * b3 + p4[1] * b4;
    pos[2] = p1[2] * b1 + p2[2] * b2 + p3[2] * b3 + p4[2] * b4;
    pos[3] = 1.0f;
}

#endif
