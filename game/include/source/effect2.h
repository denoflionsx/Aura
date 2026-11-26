#ifndef EFFECT2_H
#define EFFECT2_H

#include "source/vector.h"
#include "libvu0.h"
#include "string.h"
#include "system/libcc3d.h"

class ccAnm;
class ccChar;
class ccClump;
class ccParticleGenerator;
class ccSkill;
class ccStream;

class ccLayer;
class ccSkillParam;

class FreeTemp {
public:
    union {
        float f;
        int i;
        short s[2];
        char c[4];
    };
}; /* size 0x4 */

class ccEffect {
public:
    /* 0x00 */ sceVu0FVECTOR pos;
    /* 0x10 */ sceVu0FVECTOR offset;
    /* 0x20 */ sceVu0FVECTOR rot;
    /* 0x30 */ sceVu0FVECTOR speed;
    /* 0x40 */ sceVu0FVECTOR scale;
    /* 0x50 */ sceVu0FVECTOR posT;
    /* 0x60 bit 0 */ unsigned char distSW : 1;
    /* 0x60 bit 1 */ unsigned char dispSW : 1;
    /* 0x60 bit 2 */ unsigned char pauseSW : 1;
    /* 0x60 bit 3 */ unsigned char endFlag : 1;
    /* 0x60 bit 4 */ unsigned char zyxFlag : 1;
    /* 0x60 bit 5 */ int level : 4;
    /* 0x64 */ int param;
    /* 0x68 */ int flags;
    /* 0x6C */ short id;
    /* 0x6E */ short status;
    /* 0x70 */ short lifeTime;
    /* 0x72 */ short age;
    /* 0x74 */ short cnt;
    /* 0x76 */ unsigned short texAnmPat;
    /* 0x78 */ unsigned short rotSpeed[4];
    /* 0x80 */ float velocity;
    /* 0x84 */ float transparency;
    /* 0x88 */ ccChar* targetPtr;
    /* 0x8C */ void* effPtr;
    /* 0x90 */ sceVu0FVECTOR* posPtr;
    /* 0x94 */ sceVu0FVECTOR* rotPtr;
    /* 0x98 */ ccEffect* linkPtr;
    /* 0x9C */ ccLayer* layer;
    /* 0xA0 */ FreeTemp temp[4];
    /* 0xB0 */ unsigned int sn;
#ifdef PC_PORT
    sceVu0FVECTOR pcLastSyncPos;
    unsigned char pcSyncValid;
    unsigned char pcTicked; // placed by its first tick
#endif

    void InitEffect(int effectID, int sw);
    void Main();
    void MainStr();
    void FadeIn(int fadeInTime, int tt);
    void FadeOut(int fadeOutTime, int tt);
    void FadeInOut(int fadeInTime, int fadeOutTime, int life);
}; /* size 0xC0 */
#ifndef PC_PORT
typedef char check_size_ccEffect[sizeof(ccEffect) == 0xC0 ? 1 : -1];
#endif

// Running skill; effect elements read its target position
class ccSkill {
public:
    /* 0x00 */ int ID;
    /* 0x04 */ ccSkill* next;
    /* 0x08 */ ccSkillParam* param;
    /* 0x0C bit 0 */ short type : 4;
    /* 0x0C bit 4 */ short endFlag : 2;
    /* 0x0C bit 6 */ unsigned char conFlag : 1;
    /* 0x0C bit 7 */ unsigned char unwired : 1;
    /* 0x0D bit 0 */ unsigned char holdFlag : 1;
    /* 0x0D bit 1 */ unsigned char successFlag : 1;
    /* 0x10 */ int level;
    /* 0x14 */ short count;
    /* 0x16 */ short trigger;
    /* 0x18 */ short step;
    /* 0x1A */ short effNum;
    /* 0x1C */ int atkCnt;
    /* 0x20 */ int tempCnt;
    /* 0x24 */ int skillType;
    /* 0x28 */ int tType;
    /* 0x2C */ int cParam;
    /* 0x30 */ sceVu0FVECTOR cPos;
    /* 0x40 */ sceVu0FVECTOR cDirc;
    /* 0x50 */ float cHeight;
    /* 0x54 */ short acFlag;
    /* 0x60 */ sceVu0FVECTOR tPos;
    /* 0x70 */ ccChar* creator;
    /* 0x74 */ ccChar* target;
    /* 0x78 */ ccClump* clump;
    /* 0x7C */ ccStream* nCcs;
    /* 0x80 */ ccAnm* nTrack;
    /* 0x84 */ ccEffect* effPtr[8];
    /* 0xA4 */ class ccEffectElement* m_effElm;

    ccSkill(int);
    ~ccSkill();
    ccSkill* GetNext()
    {
        return next;
    }

    ccChar* GetCreator()
    {
        return creator;
    }

    int Main();
    void NoteEventAffect(unsigned int);
    void CheckNote(ccAnmNote* note);
    void ConditionModifySystem();
    void HealingSystem();
    void RecoverySystem();
    void TornadoSystem();
    void FallSystem();
    void ConvergenceSystem();
    void UpheavalSystem();
    void SummonsSystem();
    int GetID()
    {
        return ID;
    }

    ccChar* GetTarget()
    {
        return target;
    }
}; /* size 0xB0 */
#ifndef PC_PORT
typedef char check_size_ccSkill[sizeof(ccSkill) == 0xB0 ? 1 : -1];
#endif

int ccSkillEntryCheck(ccSkill* ptr);

// Fade, scale and movement shared by effect elements
class ccAnimateObject {
public:
    /* 0x00 */ float m_startFade;
    /* 0x04 */ float m_endFade;
    /* 0x08 */ float m_fadeSpd;
    /* 0x0C */ float m_fadeAccel;
    /* 0x10 */ int m_fadeFlag;
    /* 0x20 */ sceVu0FVECTOR m_startScale;
    /* 0x30 */ sceVu0FVECTOR m_endScale;
    /* 0x40 */ sceVu0FVECTOR m_scaleSpd;
    /* 0x50 */ sceVu0FVECTOR m_scaleAccel;
    /* 0x60 */ int m_scaleFlag;
    /* 0x70 */ sceVu0FVECTOR m_accel;
    /* 0x80 */ sceVu0FVECTOR m_startSpeed;
    /* 0x90 */ sceVu0FVECTOR m_endSpeed;
    /* 0xA0 */ int m_posFlag;
    /* 0xA4 */ int m_accelFlag;
    /* 0xB0 */ sceVu0FVECTOR m_pos;
    /* 0xC0 */ sceVu0FVECTOR m_dirc;
    /* 0xD0 */ sceVu0FVECTOR m_offset;
    /* 0xE0 */ sceVu0FVECTOR m_speed;
    /* 0xF0 */ sceVu0FVECTOR m_sp;
    /* 0x100 */ sceVu0FVECTOR m_ep;
    /* 0x110 */ sceVu0FVECTOR m_scale;
    /* 0x120 */ float m_transparency;

    ccAnimateObject()
    {
        ZERO_VECTOR(m_pos);
        ZERO_VECTOR(m_dirc);
        ZERO_VECTOR(m_speed);
        ZERO_VECTOR(m_sp);
        ZERO_VECTOR(m_ep);
        ZERO_VECTOR(m_offset);
        ZERO_VECTOR(m_startScale);
        ZERO_VECTOR(m_endScale);
        ZERO_VECTOR(m_scaleAccel);
        ZERO_VECTOR(m_accel);
        ZERO_VECTOR(m_startSpeed);
        ZERO_VECTOR(m_endSpeed);
        m_transparency = m_scale[0] = m_scale[1] = m_scale[2] = m_scale[3] = 1.0f;
        m_fadeFlag = 0;
        m_scaleFlag = 0;
        m_startFade = 0.0f;
        m_accelFlag = 0;
        m_posFlag = 0;
        m_endFade = 0.0f;
        m_fadeAccel = 0.0f;
    }

    void SetFade(float s, float e, float t);
    void SetScale(float s)
    {
        m_scale[0] = m_scale[1] = m_scale[2] = s;
    }

    void SetScaleAnm(float s, float e, float t);
    void SetScaleAnm(float* s, float* e, float t);
    int AnimateFade();
    int AnimateScale();
    int AnimateSpeed();
    int AnimatePos();
    float GetTransparency() const
    {
        return m_transparency;
    }
}; /* size 0x130 */
#ifndef PC_PORT
typedef char check_size_ccAnimateObject[sizeof(ccAnimateObject) == 0x130 ? 1 : -1];
#endif

class ccEffectElement : public ccAnimateObject {
public:
    /* 0x130 */ ccSkill* m_skillPtr;
    /* 0x134 */ ccChar* m_target;
    /* 0x138 */ int m_level;
    /* 0x13C */ int m_endFlag;
    /* 0x140 */ int m_delFlag;
    /* 0x144 */ int m_life;
    /* 0x148 */ int m_attr;
    /* 0x14C */ int m_count;
    /* 0x150 */ int m_proccess;
    /* 0x154 */ int m_status[4];
    /* 0x164 */ int m_interval;
    /* 0x170 */ sceVu0FVECTOR m_accel;
    /* 0x180 */ sceVu0FVECTOR* m_syncPos;
    /* 0x184 */ sceVu0FVECTOR* m_syncDirc;

    ccEffectElement()
    {
        m_delFlag = m_endFlag = 0;
        m_level = 1;
        m_target = 0;
        m_life = -1;
        m_proccess = m_count = m_attr = 0;
        memset(m_status, 0, sizeof(m_status));
        m_syncDirc = m_syncPos = 0;
        m_proccess = m_count = 0;
        m_skillPtr = 0;
        ZERO_VECTOR(m_accel);
    }

    virtual void Main() = 0;
    virtual ~ccEffectElement()
    {
    }
}; /* size 0x190 */
#ifndef PC_PORT
typedef char check_size_ccEffectElement[sizeof(ccEffectElement) == 0x190 ? 1 : -1];
#endif

// Owns the live effect elements; runs them each frame
class ccEffectElementManager {
public:
    /* 0x000 */ ccEffectElement* m_effTbl[1024];

    static ccEffectElementManager* m_instance;

    ccEffectElementManager();
    ~ccEffectElementManager();
    void Main();

    static ccEffectElementManager* GetInstance()
    {
        if (!m_instance) {
            m_instance = new ccEffectElementManager;
        }

        return m_instance;
    }

    bool Entry(ccEffectElement* eff)
    {
        int no = -1;

        for (int i = 0; i < 1024; i++) {
            if (!m_effTbl[i]) {
                no = i;
                m_effTbl[i] = eff;
                break;
            }
        }

        if (no == -1) {
            return false;
        }

        return true;
    }
}; /* size 0x1000 */
#ifndef PC_PORT
typedef char check_size_ccEffectElementManager[sizeof(ccEffectElementManager) == 0x1000 ? 1 : -1];
#endif

// Draws itself after it moves
class ccDrawElement : public ccEffectElement {
public:
    ccDrawElement()
    {
    }

    ~ccDrawElement();
    void Main();
    virtual void Draw() = 0;
}; /* size 0x190 */
#ifndef PC_PORT
typedef char check_size_ccDrawElement[sizeof(ccDrawElement) == 0x190 ? 1 : -1];
#endif

// Runs a list of draw elements
class ccMoveElement : public ccEffectElement {
public:
    /* 0x190 */ ccDrawElement* m_drawElmTbl[256];
    /* 0x590 */ int m_elmNum;

    ccMoveElement()
    {
        for (int i = 0; i < 256; i++) {
            m_drawElmTbl[i] = 0;
        }
    }

    ~ccMoveElement();

    void Main();
}; /* size 0x5A0 */
#ifdef __MWERKS__
typedef char check_size_ccMoveElement[sizeof(ccMoveElement) == 0x5A0 ? 1 : -1];
#endif

class ccLightBallElement : public ccDrawElement {
public:
    /* 0x190 */ ccParticleGenerator* m_gpBall;
    /* 0x194 */ ccClump* m_cmpBall;

    ccLightBallElement()
    {
        m_gpBall = 0;
    }

    ~ccLightBallElement();
    void Init(float* pos, short attr);

    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccLightBallElement[sizeof(ccLightBallElement) == 0x1A0 ? 1 : -1];
#endif

class ENERGY_T {
public:
    /* 0x00 */ float transparency;
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ short status;
    /* 0x22 */ short anmIndex;
    /* 0x24 */ float velocity;
    /* 0x28 */ float fadeIn;
    /* 0x2C */ float fadeOut;
    /* 0x30 */ float noFade;
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_ENERGY_T[sizeof(ENERGY_T) == 0x40 ? 1 : -1];
#endif

class ccEnergyGrowElement : public ccDrawElement {
public:
    /* 0x190 */ ccEff m_energy;
    /* 0x200 */ ENERGY_T* m_energyTbl;
    /* 0x204 */ int m_tblNum;
    /* 0x208 */ int m_genV;
    /* 0x20C */ int m_genA;
    /* 0x210 */ float m_genRnd;
    /* 0x214 */ float m_movV;
    /* 0x218 */ float m_movA;
    /* 0x21C */ float m_movMax;
    /* 0x220 */ float m_movRnd;
    /* 0x224 */ float m_radius;
    /* 0x228 */ float m_radV;
    /* 0x22C */ float m_radMax;
    /* 0x230 */ float m_radRnd;
    /* 0x234 */ float m_fadeIn;
    /* 0x238 */ float m_noFade;
    /* 0x23C */ float m_fadeOut;
    /* 0x240 */ float m_fadeRnd;

    ccEnergyGrowElement(float* gp, float* vp, float* rp, float* fp, int type);
    ~ccEnergyGrowElement();
    void Draw();
    void _Entry(int n);

    void Main();
}; /* size 0x250 */
#ifndef PC_PORT
typedef char check_size_ccEnergyGrowElement[sizeof(ccEnergyGrowElement) == 0x250 ? 1 : -1];
#endif

class ccTreeUpheavalMngrElement : public ccMoveElement {
public:
    /* 0x5A0 */ ccSkill* m_skillPtr;
    /* 0x5A4 */ ccClump* m_bigTree;
    /* 0x5B0 */ sceVu0FVECTOR m_treeOffset;
    /* 0x5C0 */ ccAnm* m_anmRoots;
    /* 0x5D0 */ ccAnimateObject m_treeAnimate;
    /* 0x700 */ ccParticleGenerator* m_gpLeaf;
    /* 0x710 */ sceVu0FVECTOR m_tPos;

    ccTreeUpheavalMngrElement(ccSkill* skillPtr, int level);
    ~ccTreeUpheavalMngrElement();
    void Main();
    ccEffectElement* _EntryLevel4(int s);
    void _Level3();
    void _Level4();
    void _SetupLevel3();
    void _SetupLevel4();
}; /* size 0x720 */
#ifdef __MWERKS__
typedef char check_size_ccTreeUpheavalMngrElement[sizeof(ccTreeUpheavalMngrElement) == 0x720 ? 1 : -1];
#endif

class ccRockElement : public ccDrawElement {
public:
    /* 0x190 */ ccClump* m_cmpRock;

    ccRockElement();
    ~ccRockElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccRockElement[sizeof(ccRockElement) == 0x1A0 ? 1 : -1];
#endif

class ccNeedleElement : public ccDrawElement {
public:
    /* 0x190 */ ccClump* m_needle;

    ccNeedleElement();
    ~ccNeedleElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccNeedleElement[sizeof(ccNeedleElement) == 0x1A0 ? 1 : -1];
#endif

class ccBlantchElement : public ccDrawElement {
public:
    /* 0x190 */ ccClump* m_cmpTree;

    ccBlantchElement();
    ~ccBlantchElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccBlantchElement[sizeof(ccBlantchElement) == 0x1A0 ? 1 : -1];
#endif

class ccDarkBallElement : public ccDrawElement {
public:
    /* 0x190 */ ccParticleGenerator* m_gpStar;
    /* 0x194 */ ccParticleGenerator* m_gpConv;
    /* 0x198 */ ccEff* m_effDark;

    ccDarkBallElement();
    ~ccDarkBallElement();
    void Draw();
}; /* size 0x1A0 */
#ifndef PC_PORT
typedef char check_size_ccDarkBallElement[sizeof(ccDarkBallElement) == 0x1A0 ? 1 : -1];
#endif

class ccStarElement : public ccDrawElement {
public:
    /* 0x190 */ ccEff m_star;
    /* 0x200 */ ccParticleGenerator* m_gpSm;
    /* 0x204 */ ccParticleGenerator* m_gpTail;
    /* 0x208 */ ccParticleGenerator* m_gpTail2;

    ccStarElement();
    ~ccStarElement();
    void Draw();
}; /* size 0x210 */
#ifndef PC_PORT
typedef char check_size_ccStarElement[sizeof(ccStarElement) == 0x210 ? 1 : -1];
#endif

class ccPlasmaBallElement : public ccDrawElement {
public:
    /* 0x190 */ ccAnm* m_anmBall;
    /* 0x194 */ float m_orgScale;

    ccPlasmaBallElement();
    ~ccPlasmaBallElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccPlasmaBallElement[sizeof(ccPlasmaBallElement) == 0x1A0 ? 1 : -1];
#endif

class ccSoilUpheavalMngrElement : public ccMoveElement {
public:
    /* 0x5A0 */ ccSkill* m_skillPtr;
    /* 0x5B0 */ sceVu0FVECTOR m_tPos;

    ccSoilUpheavalMngrElement(ccSkill* skillPtr, int level);
    ~ccSoilUpheavalMngrElement();
    void Main();
    ccEffectElement* _Entry(int type);
    void _Level3();
    void _Level4();
}; /* size 0x5C0 */
#ifdef __MWERKS__
typedef char check_size_ccSoilUpheavalMngrElement[sizeof(ccSoilUpheavalMngrElement) == 0x5C0 ? 1 : -1];
#endif

class ccDarkElement : public ccDrawElement {
public:
    /* 0x190 */ ccClump* m_cmpDark;

    ccDarkElement();
    ~ccDarkElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccDarkElement[sizeof(ccDarkElement) == 0x1A0 ? 1 : -1];
#endif

class ccIceElement : public ccDrawElement {
public:
    /* 0x190 */ ccClump* m_cmpIce;

    ccIceElement(int type);
    ~ccIceElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccIceElement[sizeof(ccIceElement) == 0x1A0 ? 1 : -1];
#endif

class ccMagicCircleElement : public ccDrawElement {
public:
    /* 0x190 */ ccClump* m_cmpCircle;
    /* 0x194 */ float m_scaleSpd;
    /* 0x198 */ float m_scaleLimit;
    /* 0x19C */ float m_fadeSpd;
    /* 0x1A0 */ float m_fadeLimit;

    ccMagicCircleElement(int attr);
    void SetScaleRamp(float spd, float limit)
    {
        m_scaleSpd = spd;
        m_scaleLimit = limit;
    }

    void SetFadeRamp(float limit, float spd)
    {
        m_fadeLimit = limit;
        m_fadeSpd = spd;
    }

    void FadeOut(float limit, float frames)
    {
        m_fadeLimit = limit;
        limit = m_transparency - limit;
        if (limit <= 0.0f) {
            m_fadeSpd = 0.0f;
        }
        else {
            m_fadeSpd = limit / -frames;
        }
    }

    ~ccMagicCircleElement();
    void Draw();
}; /* size 0x1B0 */
#ifdef __MWERKS__
typedef char check_size_ccMagicCircleElement[sizeof(ccMagicCircleElement) == 0x1B0 ? 1 : -1];
#endif

class ccDarkHandElement : public ccDrawElement {
public:
    /* 0x190 */ ccAnm* m_hand;
    /* 0x1A0 */ sceVu0FVECTOR m_offset;
    ccDarkHandElement();
    ~ccDarkHandElement();
    void Draw();
}; /* size 0x1B0 */
#ifdef __MWERKS__
typedef char check_size_ccDarkHandElement[sizeof(ccDarkHandElement) == 0x1B0 ? 1 : -1];
#endif

class ccFireBallElement : public ccDrawElement {
public:
    /* 0x190 */ ccAnm* m_anmBall;

    ccFireBallElement();
    ~ccFireBallElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccFireBallElement[sizeof(ccFireBallElement) == 0x1A0 ? 1 : -1];
#endif

class ccDarkBatElement : public ccDrawElement {
public:
    /* 0x190 */ ccAnm* m_anmBat;

    ccDarkBatElement();
    ~ccDarkBatElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccDarkBatElement[sizeof(ccDarkBatElement) == 0x1A0 ? 1 : -1];
#endif

class ccExplodeElement : public ccDrawElement {
public:
    /* 0x190 */ ccAnm* m_anm;

    ccExplodeElement(int attr);
    ~ccExplodeElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccExplodeElement[sizeof(ccExplodeElement) == 0x1A0 ? 1 : -1];
#endif

class ccRingElement : public ccDrawElement {
public:
    /* 0x190 */ sceVu0FVECTOR Pos;
    /* 0x1A0 */ sceVu0FVECTOR Rot;
    /* 0x1B0 */ sceVu0FVECTOR Scale;
    /* 0x1C0 */ sceVu0FVECTOR Spoint;
    /* 0x1D0 */ char* CMPSTR;
    /* 0x1D4 */ char* CLUTSTR;
    /* 0x1D8 */ char* CLUT;
    /* 0x1DC */ unsigned char EnyFlg;
    /* 0x1E0 */ int Flg;
    /* 0x1E4 */ int* FlgP;
    /* 0x1E8 */ float Transparency;
    /* 0x1EC */ float Tpoint;
    /* 0x1F0 */ ccStream* Effccsc;
    /* 0x1F4 */ ccClump* EffCmp;

    ccRingElement(float* VP, float* VR, float* VS, int Mode);
    ~ccRingElement();
    void SetModel(int Mode);
    void Draw();
}; /* size 0x200 */
#ifndef PC_PORT
typedef char check_size_ccRingElement[sizeof(ccRingElement) == 0x200 ? 1 : -1];
#endif

class ccResistantShieldElement : public ccEffectElement {
public:
    /* 0x190 */ ccAnm* m_anmShield;
    /* 0x194 */ ccChar* m_targetChar;

    ccResistantShieldElement(ccChar* ch, int type);
    ~ccResistantShieldElement();
    void Main();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccResistantShieldElement[sizeof(ccResistantShieldElement) == 0x1A0 ? 1 : -1];
#endif

class ccBubbleElement : public ccDrawElement {
public:
    /* 0x190 */ ccEff* m_bubble;
    /* 0x194 */ unsigned int m_pat;

    ccBubbleElement();
    ~ccBubbleElement();
    void Draw();
}; /* size 0x1A0 */
#ifdef __MWERKS__
typedef char check_size_ccBubbleElement[sizeof(ccBubbleElement) == 0x1A0 ? 1 : -1];
#endif

class ccDarkUpheavalMngrElement : public ccMoveElement {
public:
    /* 0x5A0 */ ccSkill* m_skillPtr;
    /* 0x5B0 */ sceVu0FVECTOR m_tPos;

    ccDarkUpheavalMngrElement(ccSkill* skillPtr, int level);
    ~ccDarkUpheavalMngrElement();
    void Main();
    ccEffectElement* _Entry(int s);
}; /* size 0x5C0 */
#ifdef __MWERKS__
typedef char check_size_ccDarkUpheavalMngrElement[sizeof(ccDarkUpheavalMngrElement) == 0x5C0 ? 1 : -1];
#endif

class ccSoilUpheavalElement : public ccDrawElement {
public:
    /* 0x190 */ ccClump m_rock;

    ccSoilUpheavalElement(int type);
    void Draw();
}; /* size 0x230 */
#ifndef PC_PORT
typedef char check_size_ccSoilUpheavalElement[sizeof(ccSoilUpheavalElement) == 0x230 ? 1 : -1];
#endif

class ccTreeUpheavalElement : public ccDrawElement {
public:
    /* 0x190 */ ccClump m_tree;

    ccTreeUpheavalElement(int type);
    ~ccTreeUpheavalElement();
    void Draw();
}; /* size 0x230 */
#ifndef PC_PORT
typedef char check_size_ccTreeUpheavalElement[sizeof(ccTreeUpheavalElement) == 0x230 ? 1 : -1];
#endif

class ccFireElement : public ccDrawElement {
public:
    /* 0x190 */ ccAnm* m_anmFire;
    /* 0x194 */ ccClump* m_cmpKasa;
    /* 0x198 */ float m_kasaRot;
    /* 0x19C */ int m_syncSW;
    /* 0x1A0 */ int m_count;

    ccFireElement();
    ~ccFireElement();
    void Draw();
}; /* size 0x1B0 */
#ifdef __MWERKS__
typedef char check_size_ccFireElement[sizeof(ccFireElement) == 0x1B0 ? 1 : -1];
#endif

int ccCheckParticleGenerator(ccParticleGenerator* gp);
int ccCheckObjectSize(ccChar* tptr);
ccEffectElement* effResistantShield(ccChar* ch, int type, float* scale);
ccEffect* effUpheavalFragment(float* p, float* r, float v, int n, int atr);
ccEffect* effUpheavalFlash(float* p, float* r, float v, int n, int atr);
void effSkillTornadeSmoke(float* tpos, float* offset, int atr, int level);
ccEffect* effSkillTornadeRingsPos(float* tpos, float* offset, int atr, int level);
int ccSkillDamage(ccChar* attacker, ccChar* target, ccSkill* sp);
int ccSkillDamage(ccChar* attacker, float* tPos, int tType, int skillID);
ccEffect* effSmokeRock(float* p, float* r, float v, int n, int c, int life);
ccEffect* effRadiateSomething(float* p, float* r, float v, int atr, int n);
ccEffect* effRadiateSomething2(float* p, float* r, float v, int atr, int n);
ccEffectElement* effExplode3(float* pos, float* spd, float scale, int attr);
void effSummonRingElement(float* pos, float* dirc, int type);
void effThunderShock(float* pos, int type);
ccEffectElement* effEnergyGrow(float* pos, float* gp, float* vp, float* rp, float* fp, int life, int type);
void effSkillBreakSE(float* pos, int attr);

class ccTornadeElement : public ccEffectElement {
public:
    /* 0x190 */ ccSkill* m_skillPtr;
    /* 0x1A0 */ sceVu0FVECTOR m_offsets[4];
    /* 0x1E0 */ int m_index;
    /* 0x1F0 */ sceVu0FVECTOR m_tPos;
    /* 0x200 */ signed short m_skillType;

    ccTornadeElement(ccSkill* skillPtr, int level);
    void Main();
    void _Level3();
    void _Level4();
    void EntryRings(int index, ccSkillParam* param, int level);
    void EntrySmoke(int index, ccSkillParam* param, int level);
}; /* size 0x210 */
#ifdef __MWERKS__
typedef char check_size_ccTornadeElement[sizeof(ccTornadeElement) == 0x210 ? 1 : -1];
#endif

class ccDarkSummonsElement : public ccMoveElement {
public:
    class ELEMENT_T {
    public:
        /* 0x000 */ ccDarkBatElement elm;
        /* 0x1A0 */ int status;
        /* 0x1B0 */ sceVu0FVECTOR spP;
        /* 0x1C0 */ sceVu0FVECTOR epP;
        /* 0x1D0 */ sceVu0FVECTOR cpP[2];
        /* 0x1F0 */ float splineTime;
        /* 0x1F4 */ int timeMode;
    }; /* size 0x200 */
    class BALL_T {
    public:
        /* 0x000 */ ccLightBallElement elm;
        /* 0x1A0 */ sceVu0FVECTOR spP;
        /* 0x1B0 */ sceVu0FVECTOR epP;
        /* 0x1C0 */ sceVu0FVECTOR cpP;
        /* 0x1D0 */ int status;
        /* 0x1D4 */ float splineTime;
        /* 0x1D8 */ float addTime;
        /* 0x1DC */ int timeMode;
    }; /* size 0x1E0 */

    /* 0x5A0 */ ELEMENT_T* m_elements;
    /* 0x5A4 */ int m_batGenerateSE;
    /* 0x5A8 */ int m_batShockSE;
    /* 0x5AC */ int m_smokeGenerateSEOne;
    /* 0x5B0 */ BALL_T* m_ballTbl;
    /* 0x5B4 */ ccDarkBallElement* m_darkBall;
    /* 0x5C0 */ sceVu0FVECTOR m_tPos;

    ccDarkSummonsElement(ccSkill* skillPtr, int level);
    ~ccDarkSummonsElement();
    void Main();
    void CalcSplinePoint(BALL_T* ball);
    void EntryBat();
    void EntryBall(int num);
}; /* size 0x5D0 */
#ifdef __MWERKS__
typedef char check_size_ccDarkSummonsElement[sizeof(ccDarkSummonsElement) == 0x5D0 ? 1 : -1];
#endif

class ccFireSummonElement : public ccMoveElement {
public:
    class ELEMENT_T {
    public:
        /* 0x0 */ ccEffectElement* elm;
        /* 0x4 */ int interval;
    }; /* size 0x8 */

    /* 0x5A0 */ ELEMENT_T* m_elements;
    /* 0x5B0 */ sceVu0FVECTOR m_tPos;

    ccFireSummonElement(ccSkill* skillPtr, int level);
    ~ccFireSummonElement();
    void Main();
}; /* size 0x5C0 */
#ifdef __MWERKS__
typedef char check_size_ccFireSummonElement[sizeof(ccFireSummonElement) == 0x5C0 ? 1 : -1];
#endif

class ccTreeSummonsElement : public ccMoveElement {
public:
    class NEEDLE_T {
    public:
        /* 0x000 */ ccNeedleElement elm;
        /* 0x1A0 */ int interval;
        /* 0x1A4 */ int status;
        /* 0x1B0 */ sceVu0FVECTOR cp[2];
        /* 0x1D0 */ float splineTime;
    }; /* size 0x1E0 */
    class ROOTS_T {
    public:
        /* 0x0 */ sceVu0FVECTOR pos;
    }; /* size 0x10 */

    /* 0x5A0 */ NEEDLE_T* m_needleTbl;
    /* 0x5B0 */ ROOTS_T m_rootsTbl[8];
    /* 0x630 */ ccParticleGenerator* m_gpLeaf;
    /* 0x634 */ ccClump* m_cmpTree;
    /* 0x638 */ ccAnm* m_anmRoots;
    /* 0x63C */ float m_treeAlpha;
    /* 0x640 */ sceVu0FVECTOR m_tPos;

    ccTreeSummonsElement(ccSkill* skillPtr, int level);
    ~ccTreeSummonsElement();
    void Main();
}; /* size 0x650 */
#ifdef __MWERKS__
typedef char check_size_ccTreeSummonsElement[sizeof(ccTreeSummonsElement) == 0x650 ? 1 : -1];
#endif

class ccGoblinSummonsElement : public ccMoveElement {
public:
    class ELEMENT_T {
    public:
        /* 0x000 */ ccParticleGenerator* gp;
        /* 0x010 */ ccStarElement star;
        /* 0x220 */ int status;
        /* 0x230 */ sceVu0FVECTOR pos;
        /* 0x240 */ float splineTime;
        /* 0x244 */ float splineSpd;
        /* 0x250 */ sceVu0FVECTOR cp[2];
        /* 0x270 */ sceVu0FVECTOR cpP[2];
        /* 0x290 */ sceVu0FVECTOR ep;
        /* 0x2A0 */ sceVu0FVECTOR epP;
    }; /* size 0x2B0 */
    class STAR_T {
    public:
        /* 0x000 */ ccStarElement elm;
        /* 0x210 */ int interval;
        /* 0x214 */ int status;
    }; /* size 0x220 */

    /* 0x5A0 */ sceVu0FVECTOR m_genPos;
    /* 0x5B0 */ sceVu0FVECTOR m_genPosP;
    /* 0x5C0 */ ELEMENT_T* m_elements;
    /* 0x5C4 */ STAR_T* m_starTbl;
    /* 0x5D0 */ sceVu0FVECTOR m_tPos;

    ccGoblinSummonsElement(ccSkill* skillPtr, int level);
    ~ccGoblinSummonsElement();
    void Main();
    void _EntryElement(int n);
}; /* size 0x5E0 */
#ifdef __MWERKS__
typedef char check_size_ccGoblinSummonsElement[sizeof(ccGoblinSummonsElement) == 0x5E0 ? 1 : -1];
#endif

class ccSummonsSystemElement : public ccMoveElement {
public:
    /* 0x5A0 */ ccMagicCircleElement* m_effCircle;
    /* 0x5A4 */ ccEffectElement* m_effSummon;
    /* 0x5A8 */ ccSkill* m_skillPtr;

    ccSummonsSystemElement(ccSkill* skillPtr, int attr, int level);
    ~ccSummonsSystemElement();
    void Main();
}; /* size 0x5B0 */
#ifdef __MWERKS__
typedef char check_size_ccSummonsSystemElement[sizeof(ccSummonsSystemElement) == 0x5B0 ? 1 : -1];
#endif

class ccEffThunderData {
public:
    /* 0x00 */ float DefaultAngle;
    /* 0x04 */ float RandAngle;
    /* 0x08 */ float DefaultScale;
    /* 0x0C */ float RandScale;
    /* 0x10 */ int Mode;
    /* 0x14 */ unsigned char EFF_SW;
    /* 0x20 */ sceVu0FVECTOR RndPoint;
    /* 0x30 */ sceVu0FVECTOR OffSet;
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_ccEffThunderData[sizeof(ccEffThunderData) == 0x40 ? 1 : -1];
#endif

class ccThunderBoltElement : public ccEffectElement {
public:
    class THUNDER_T {
    public:
        /* 0x00 */ sceVu0FVECTOR spot;
        /* 0x10 */ int breakPoint;
    }; /* size 0x20 */

    /* 0x190 */ THUNDER_T* m_thunderTbl;
    /* 0x1A0 */ sceVu0FVECTOR CenterPos;
    /* 0x1B0 */ sceVu0FVECTOR TopPos;
    /* 0x1C0 */ sceVu0FVECTOR* Pos;
    /* 0x1C4 */ sceVu0FVECTOR* Scale;
    /* 0x1C8 */ float TopRange;
    /* 0x1CC */ float BottomRange;
    /* 0x1D0 */ int Thunder_Mode;
    /* 0x1D4 */ int Num;
    /* 0x1D8 */ unsigned char flg;
    /* 0x1D9 */ unsigned char flg2;
    /* 0x1DC */ int hoge;
    /* 0x1E0 */ ccEffThunderData DefaultData;
    /* 0x220 */ float DefaultAngle;
    /* 0x224 */ float RandAngle;
    /* 0x228 */ int DefaultScale;
    /* 0x22C */ int RandScale;
    /* 0x230 */ sceVu0FVECTOR RndPoint;
    /* 0x240 */ sceVu0FMATRIX SpMat;
    /* 0x280 */ ccStream* Effccsc;
    /* 0x284 */ ccClump* EffCmp;
    /* 0x288 */ int Time;
    /* 0x28C */ unsigned char EndFlg;

    ccThunderBoltElement(float* pos, int num, float range, int mode, ccEffThunderData* data);
    void Main()
    {
        Draw();
    }

    ~ccThunderBoltElement();
    void UnitPoint();
    void SetBreakPoint();
    void Draw();
}; /* size 0x290 */
#ifdef __MWERKS__
typedef char check_size_ccThunderBoltElement[sizeof(ccThunderBoltElement) == 0x290 ? 1 : -1];
#endif

class ccThunderElement : public ccDrawElement {
public:
    class CONNECTION_T {
    public:
        /* 0x00 */ sceVu0FVECTOR pos;
        /* 0x10 */ sceVu0FVECTOR posP;
    }; /* size 0x20 */

    /* 0x190 */ ccClump* m_bow;
    /* 0x1A0 */ CONNECTION_T m_connection[20];
    /* 0x420 */ int m_anmIndex;
    /* 0x424 */ int m_bShock;

    ccThunderElement();
    ~ccThunderElement();
    void Draw();
}; /* size 0x430 */
#ifdef __MWERKS__
typedef char check_size_ccThunderElement[sizeof(ccThunderElement) == 0x430 ? 1 : -1];
#endif

class ccThunderSummonsElement : public ccMoveElement {
public:
    class THUNDER_T {
    public:
        /* 0x000 */ ccThunderElement elm;
        /* 0x430 */ int status;
    }; /* size 0x440 */
    class S_THUNDER_T {
    public:
        /* 0x0 */ ccThunderElement* thunder;
        /* 0x4 */ int status;
    }; /* size 0x8 */

    /* 0x5A0 */ THUNDER_T m_thunderTbl[6];
    /* 0x1F20 */ S_THUNDER_T m_smallThunderTbl[16];
    /* 0x1FA0 */ sceVu0FVECTOR m_basePos;
    /* 0x1FB0 */ int m_shockSEOne;
    /* 0x1FC0 */ sceVu0FVECTOR m_tPos;

    ccThunderSummonsElement(ccSkill* skillPtr, int level);
    ~ccThunderSummonsElement();
    void Main();
    void _EntryThunder(int num);
    void _Init();
}; /* size 0x1FD0 */
#ifdef __MWERKS__
typedef char check_size_ccThunderSummonsElement[sizeof(ccThunderSummonsElement) == 0x1FD0 ? 1 : -1];
#endif

class ccThunderFallElement : public ccMoveElement {
public:
    class ELEMENT_T {
    public:
        /* 0x0 */ ccThunderElement* elm;
        /* 0x4 */ int interval;
        /* 0x8 */ int status;
    }; /* size 0xC */

    /* 0x5A0 */ ELEMENT_T* m_elements;
    /* 0x5A4 */ ccSkill* m_skillPtr;
    /* 0x5B0 */ sceVu0FVECTOR m_tPos;

    ccThunderFallElement(ccSkill* skillPtr, int level);
    ~ccThunderFallElement();
    void Main();
    void Shock(float* pos);
}; /* size 0x5C0 */
#ifdef __MWERKS__
typedef char check_size_ccThunderFallElement[sizeof(ccThunderFallElement) == 0x5C0 ? 1 : -1];
#endif

class ccFallElement : public ccMoveElement {
public:
    class ELEMENT_T {
    public:
        /* 0x00 */ ccDrawElement* elm;
        /* 0x04 */ float height;
        /* 0x08 */ float radius;
        /* 0x0C */ float rad;
        /* 0x10 */ int interval;
        /* 0x14 */ int status;
        /* 0x18 */ int seOn;
    }; /* size 0x1C */

    /* 0x5A0 */ float SPIRAL_RADIUS;
    /* 0x5A4 */ float SPIRAL_HEIGHT;
    /* 0x5A8 */ int m_hitCheck;
    /* 0x5AC */ float m_velocity;
    /* 0x5B0 */ ccSkill* m_skillPtr;
    /* 0x5B4 */ int m_iceShockSEOne;
    /* 0x5B8 */ ELEMENT_T* m_elements;

    ccFallElement(ccSkill* skillPtr, int atr, int level);
    void Main();
    ~ccFallElement();
    void Shock(float* pos);
}; /* size 0x5C0 */
#ifdef __MWERKS__
typedef char check_size_ccFallElement[sizeof(ccFallElement) == 0x5C0 ? 1 : -1];
#endif

class ccConvergenceElement : public ccMoveElement {
public:
    class ELEMENT_T {
    public:
        /* 0x00 */ ccDrawElement* elm;
        /* 0x04 */ int interval;
        /* 0x10 */ sceVu0FVECTOR cp[2];
        /* 0x30 */ float time;
        /* 0x34 */ int status;
        /* 0x38 */ int life;
    }; /* size 0x40 */

    /* 0x5A0 */ ELEMENT_T* m_elements;
    /* 0x5A4 */ ccSkill* m_skillPtr;
    /* 0x5A8 */ int m_generateSEOne;
    /* 0x5AC */ int m_moveSEOne;
    /* 0x5B0 */ int m_shockSEOne;
    /* 0x5C0 */ sceVu0FVECTOR m_tPos;

    ccConvergenceElement(ccSkill* skillPtr, int attr, int level);
    ~ccConvergenceElement();
    void Main();
    void MoveSE(float* pos);
    void ShockSE();
    void Shock3(float* _pos);
    void Shock4(float* _pos);
}; /* size 0x5D0 */
#ifdef __MWERKS__
typedef char check_size_ccConvergenceElement[sizeof(ccConvergenceElement) == 0x5D0 ? 1 : -1];
#endif

class ccFallElement;

class ccWaterSummonsElement : public ccMoveElement {
public:
    class ELEMENT_T {
    public:
        /* 0x000 */ ccBubbleElement elm;
        /* 0x1A0 */ int interval;
    }; /* size 0x1B0 */

    /* 0x5A0 */ ELEMENT_T* m_elements;
    /* 0x5A4 */ ccParticleGenerator* m_gp;
    /* 0x5A8 */ ccFallElement* m_iceFall;
    /* 0x5B0 */ sceVu0FVECTOR m_tPos;

    ccWaterSummonsElement(ccSkill* skillPtr, int level);
    ~ccWaterSummonsElement();
    void Main();
    void Level3();
    void Level4();
}; /* size 0x5C0 */
#ifdef __MWERKS__
typedef char check_size_ccWaterSummonsElement[sizeof(ccWaterSummonsElement) == 0x5C0 ? 1 : -1];
#endif

class ccSoilSummonsElement : public ccMoveElement {
public:
    class ELEMENT_T {
    public:
        /* 0x000 */ ccRockElement elm;
        /* 0x1A0 */ int status;
        /* 0x1A4 */ int interval;
    }; /* size 0x1B0 */

    /* 0x5A0 */ ELEMENT_T* m_elements;
    /* 0x5B0 */ sceVu0FVECTOR m_tPos;

    ccSoilSummonsElement(ccSkill* skillPtr, int level);
    ~ccSoilSummonsElement();
    void Main();
}; /* size 0x5C0 */
#ifdef __MWERKS__
typedef char check_size_ccSoilSummonsElement[sizeof(ccSoilSummonsElement) == 0x5C0 ? 1 : -1];
#endif

int ccSkillDamage2(ccChar* attacker, ccChar* target, float* tPos, int tType, short& acFlag, int skillID);

class ccIceUpheavalMngrElement : public ccMoveElement {
public:
    class ELEMENT_T {
    public:
        /* 0x00 */ ccEffectElement* elm;
        /* 0x04 */ int status;
    }; /* size 0x8 */

    /* 0x5A0 */ ccSkill* m_skillPtr;
    /* 0x5A4 */ ELEMENT_T m_elements[128];
    /* 0x9A4 */ ccEffectElement* m_bigIce;
    /* 0x9B0 */ ccAnimateObject m_animateBigIce;
    /* 0xAE0 */ sceVu0FVECTOR m_tPos;

    ccIceUpheavalMngrElement(ccSkill* skillPtr, int level);
    ~ccIceUpheavalMngrElement();
    void Main();
    void _SetupLevel3();
    void _SetupLevel4();
    void _Level3();
    void _Level4();
    int _Entry(int elmMax, int cnt);
    void Delete();
}; /* size 0xAF0 */
#ifdef __MWERKS__
typedef char check_size_ccIceUpheavalMngrElement[sizeof(ccIceUpheavalMngrElement) == 0xAF0 ? 1 : -1];
#endif

ccEffectElement* ccConvergenceElementGenerate(ccSkill* skillPtr, int attr, int level);
ccEffectElement* ccFallElementGenerate(ccSkill* skillPtr, int atr, int level);
ccEffectElement* ccSkillTornadeElementsGenerate(ccSkill* skillPtr, int level);
ccEffectElement* ccSummonsElementGenerate(ccSkill* skillPtr, int attr, int level);
ccEffectElement* ccUpheavalElementGenerate(ccSkill* skillPtr, int level);

ccEffectElement* effResistantShield(ccChar* ch, int type, int size);

#endif
