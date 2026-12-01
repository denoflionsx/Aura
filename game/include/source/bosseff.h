#ifndef BOSSEFF_H
#define BOSSEFF_H

#include "imoq/vector.h"
#include "source/areabk0.h"
#include "source/boss.h"
#include "source/particle.h"
#include "system/libcc3d.h"

class ccMask;
class ccSkill;
class ENERGY_T;

// The callback typedef names are ours
typedef int (*ccBossEffMissileCB)(float*, int);
typedef int (*ccBossEffMeteoriteCB)(float*);
typedef int (*ccBossEffMeteoCB)(float*);
typedef int (*ccBossEffTeraLaserCB)(float*);
typedef void (*ccBossEffRefrectionLaserCB)(ccChar*);
typedef void (*ccBossEffSpikeRainCB)(ccChar*, float*, int);
typedef void (*ccBossEffWaveCB)(ccAnm*, float*);

class ccIBossEff {
public:
    /* 0x00 */ unsigned char m_bEnabled;
#ifdef PC_PORT
    unsigned char pcReapTick; // finished, and a tick frame has passed since
#endif
    /* 0x04 */ int m_actCount;
    /* 0x08 */ int m_actProccess;
    /* 0x0C: vtable pointer */

    ccIBossEff()
    {
        m_bEnabled = 0;
#ifdef PC_PORT
        pcReapTick = 0;
#endif
        m_actProccess = 0;
        m_actCount = 0;
    }

    virtual void Draw() = 0;
    virtual ~ccIBossEff()
    {
    }

    static ccBossCam* cmn_bossCam;
}; /* size 0x10 */

class ccBossEffThunderbolt : public ccIBossEff {
public:
    /* 0x10 */ sceVu0FVECTOR CenterPos;
    /* 0x20 */ sceVu0FVECTOR TopPos;
    /* 0x30 */ sceVu0FVECTOR* Spot;
    /* 0x34 */ sceVu0FVECTOR* Pos;
    /* 0x38 */ sceVu0FVECTOR* Scale;
    /* 0x3C */ int TopRange;
    /* 0x40 */ int BottomRange;
    /* 0x44 */ int Thunder_Mode;
    /* 0x48 */ short Num;
    /* 0x4A */ unsigned char flg;
    /* 0x4B */ unsigned char flg2;
    /* 0x4C */ short* BreakPoint;
    /* 0x50 */ int hoge;
    /* 0x60 */ ThunderData DefaultData;
    /* 0xA0 */ float DefaultAngle;
    /* 0xA4 */ float RandAngle;
    /* 0xA8 */ int DefaultScale;
    /* 0xAC */ int RandScale;
    /* 0xB0 */ sceVu0FVECTOR RndPoint;
    /* 0xC0 */ sceVu0FMATRIX SpMat;
    /* 0x100 */ ccStream* Effccsc;
    /* 0x104 */ ccClump* EffCmp;
    /* 0x108 */ int Time;
    /* 0x10C */ unsigned char EndFlg;

    ccBossEffThunderbolt(float* vec, int time, int ran, short num, ThunderData* dat);
    virtual ~ccBossEffThunderbolt();
    virtual void Draw();
    void UnitPoint();
    void SetBreakPoint();
}; /* size 0x110 */

class ccEffSamonRing : public ccIBossEff {
public:
    /* 0x10 */ sceVu0FVECTOR Pos;
    /* 0x20 */ sceVu0FVECTOR Rot;
    /* 0x30 */ sceVu0FVECTOR Scale;
    /* 0x40 */ sceVu0FVECTOR Spoint;
    /* 0x50 */ const char* CMPSTR;
    /* 0x54 */ const char* CLUTSTR;
    /* 0x58 */ const char* CLUT;
    /* 0x5C */ const char* CCSSTR;
    /* 0x60 */ unsigned char EnyFlg;
    /* 0x64 */ int Flg;
    /* 0x68 */ int* FlgP;
    /* 0x6C */ float Transparency;
    /* 0x70 */ float Tpoint;
    /* 0x74 */ ccStream* Effccsc;
    /* 0x78 */ ccClump* EffCmp;

    void SetEnyFlg(unsigned char flag)
    {
        EnyFlg = flag;
    }

    ccEffSamonRing(float* VP, float* VR, float* VS, int Mode);
    virtual void Draw();
    virtual ~ccEffSamonRing();
    void SetModel(int Mode);
    void BurstScale(float* scale);
    void BurstTransparency(float trans);
    void SetPosRot(float* pos, float* rot);
}; /* size 0x80 */

class CinemaDataSet {
public:
    /* 0x00 */ float TopX;
    /* 0x04 */ float TopY;
    /* 0x08 */ float BotX;
    /* 0x0C */ float BotY;
}; /* size 0x10 */

class CINEMASKILLNAME_T {
public:
    /* 0x00 */ const char* ccsName;
    /* 0x04 */ const char* texName;
    /* 0x08 */ int nameIndex;
}; /* size 0xC */

class ccBossEffCinemaFade : public ccIBossEff {
public:
    /* 0x10 */ int CineMode;
    /* 0x14 */ ccLayer* m_layer;
    /* 0x18 */ ccScFade* scfade;
    /* 0x1C */ ccMask* m_name;
    /* 0x20 */ CINEMASKILLNAME_T* m_cinemaName;
    /* 0x24 */ float m_texTransparency;
    /* 0x28 */ int m_drawNameFlag;
    /* 0x2C */ CinemaDataSet CinemaData;
    /* 0x3C */ CinemaDataSet NowCinemaData;
    /* 0x4C */ CinemaDataSet tempDat;
    /* 0x5C */ int CinemaHight;

    ccBossEffCinemaFade(CinemaDataSet* Data);
    virtual ~ccBossEffCinemaFade();
    virtual void Draw();
    void Init(CinemaDataSet* Data);
    void SetupSkillName(CINEMASKILLNAME_T* name);
    void CinemaOn(int skillID);
    void CinemaOnSkill(int skillID);
    void CinemaOff();
    void Clear();
    int GetCineMode()
    {
        return CineMode;
    }
}; /* size 0x60 */

class ccBossEffFinalPhotonFlash : public ccIBossEff {
public:
    /* 0x10 */ ccEff* m_corona;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ float m_scale;
    /* 0x34 */ int m_actCount;
    /* 0x38 */ int m_actProccess;
    /* 0x3C */ int m_flashSE;
    /* 0x40 */ int m_expSE;
    /* 0x44 */ ccClump* m_aura;

    ccBossEffFinalPhotonFlash(float* pos);
    void Explode();
    virtual void Draw();
    virtual ~ccBossEffFinalPhotonFlash();
}; /* size 0x50 */

class ccBossEffAutoSamonRing : public ccIBossEff {
public:
    /* 0x10 */ ccEffSamonRing* m_ring;
    /* 0x14 */ float m_scale;
    /* 0x18 */ float m_maxScale;
    /* 0x1C */ float m_scaleSpd;

    ccBossEffAutoSamonRing(float* pos, float* dirc, float* param, int type)
    {
        float scale[4];
        scale[0] = scale[1] = scale[2] = param[0];
        scale[3] = 1.0f;
        m_ring = new ccEffSamonRing(pos, dirc, scale, type);
        m_ring->SetEnyFlg(1);
        m_scale = param[0];
        m_scaleSpd = param[1];
        m_maxScale = param[2];
        m_bEnabled = 1;
    }

    virtual void Draw();
    virtual ~ccBossEffAutoSamonRing();
}; /* size 0x20 */

class ccBossEffWave : public ccIBossEff {
public:
    /* 0x10 */ ccAnm* m_anmWave;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ ccBossEffWaveCB m_func;
#ifdef PC_PORT
    unsigned int pcFuncFrame; // last wave frame the callback was called for
#endif

    ccBossEffWave(float* pos, ccBossEffWaveCB func);
    virtual ~ccBossEffWave();
    virtual void Draw();
}; /* size 0x40 */

class ccBossEffFlush : public ccIBossEff {
public:
    /* 0x10 */ float m_ss;
    /* 0x14 */ float m_es;
    /* 0x18 */ float m_scale;
    /* 0x1C */ ccEff* m_corona;
    /* 0x20 */ sceVu0FVECTOR m_pos;

    ccBossEffFlush(float* pos, float ss, float es);
    virtual void Draw();
    virtual ~ccBossEffFlush();
}; /* size 0x30 */

class ccBossEffLaserShot : public ccIBossEff {
public:
    /* 0x10 */ ccClump* m_laser;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ sceVu0FVECTOR m_sp;
    /* 0x40 */ sceVu0FVECTOR m_ep;
    /* 0x50 */ sceVu0FVECTOR m_velocity;

    ccBossEffLaserShot(float* sp, float* ep, float v);
    virtual ~ccBossEffLaserShot();
    virtual void Draw();
}; /* size 0x60 */

class ccBossEffWaveShock : public ccIBossEff {
public:
    /* 0x10 */ sceVu0FVECTOR pos;
    /* 0x20 */ sceVu0FVECTOR dirc;
    /* 0x30 */ ccAnm* anm;
    /* 0x34 */ float scale;

    ccBossEffWaveShock(float* p, float* d, float s);
    virtual ~ccBossEffWaveShock();
    virtual void Draw();
}; /* size 0x40 */

class ccBossEffLightBallShock : public ccIBossEff {
public:
    /* 0x10 */ ccClump* m_dome;
    /* 0x14 */ float m_transparency;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ float m_scale;
    /* 0x34 */ int m_actCount;

    ccBossEffLightBallShock(float* pos);
    virtual void Draw();
    virtual ~ccBossEffLightBallShock();
}; /* size 0x40 */

class ccBossEffPhantom : public ccIBossEff {
public:
    class ELEMENT_T {
    public:
        /* 0x0 */ ccParticleGenerator* gp;
        /* 0x10 */ sceVu0FVECTOR pos;
        /* 0x20 */ sceVu0FVECTOR basePos;
        /* 0x30 */ sceVu0FVECTOR velocity;
        /* 0x40 */ int status;
        /* 0x44 */ float rot;
        /* 0x48 */ int interval;
        /* 0x4C */ int colorIndex;
    }; /* size 0x50 */

    /* 0x10 */ ccEff* m_corona;
    /* 0x20 */ ELEMENT_T m_elements[14];
    /* 0x480 */ float m_scale;
    /* 0x484 */ float m_radius;
    /* 0x490 */ sceVu0FVECTOR m_pos;
    /* 0x4A0 */ sceVu0FVECTOR m_posP;
    /* 0x4B0 */ sceVu0FVECTOR m_camPos;
    /* 0x4C0 */ sceVu0FVECTOR m_basePos;
    /* 0x4D0 */ int m_actProccess;
    /* 0x4D4 */ int m_actCount;
    /* 0x4D8 */ float ELEMENT_RADIUS;
    /* 0x4DC */ int m_radiateTime;
    /* 0x4E0 */ int m_firstExplodeFlag;
    /* 0x4E4 */ float m_camDirc;

    ccBossEffPhantom(float* pos, float dirc);
    void ChangePtclGenerator();
    void InitRadiateParam();
    void InitFallParam();
    virtual ~ccBossEffPhantom();
    virtual void Draw();
}; /* size 0x4F0 */

class ccBossEffEnergyGrow : public ccIBossEff {
public:
    /* 0x10 */ ccEff m_energy;
    /* 0x80 */ ENERGY_T* m_energyTbl;
    /* 0x84 */ int m_tblNum;
    /* 0x90 */ sceVu0FVECTOR m_pos;
    /* 0xA0 */ int m_life;
    /* 0xA4 */ int m_genV;
    /* 0xA8 */ int m_genA;
    /* 0xAC */ float m_genRnd;
    /* 0xB0 */ float m_movV;
    /* 0xB4 */ float m_movA;
    /* 0xB8 */ float m_movMax;
    /* 0xBC */ float m_movRnd;
    /* 0xC0 */ float m_radius;
    /* 0xC4 */ float m_radV;
    /* 0xC8 */ float m_radMax;
    /* 0xCC */ float m_radRnd;
    /* 0xD0 */ float m_fadeIn;
    /* 0xD4 */ float m_noFade;
    /* 0xD8 */ float m_fadeOut;
    /* 0xDC */ float m_fadeRnd;
    /* 0xE0 */ ccIBossEff* m_effRain;

    ccBossEffEnergyGrow(float* pos, float* gp, float* vp, float* rp, float* fp, int life, int type);
    virtual void Draw();
    virtual ~ccBossEffEnergyGrow();
    void _Entry(int n);
}; /* size 0xF0 */

// Sparks thrown off a sphere around the energy
class ccBossEffEnergySpark : public ccIBossEff {
public:
    class SPARK_T {
    public:
        /* 0x00 */ sceVu0FVECTOR pos;
        /* 0x10 */ sceVu0FVECTOR rot;
        /* 0x20 */ int frame;
        /* 0x24 */ float transparency;
        /* 0x28 */ float rotate;
    }; /* size 0x30 */

    /* 0x10 */ ccEff* m_eff;
    /* 0x20 */ SPARK_T m_sparkTbl[128];
    /* 0x1820 */ float m_radius;
    /* 0x1830 */ sceVu0FVECTOR m_pos;
    /* 0x1840 */ int m_actCount;

    ccBossEffEnergySpark(float* pos);
    virtual ~ccBossEffEnergySpark();
    virtual void Draw();
    void Entry(int n);
    void SetRadius(float r)
    {
        m_radius = r;
    }
}; /* size 0x1850 */

class ccBossEffEnergyGrow2 : public ccIBossEff {
public:
    /* 0x10 */ ccParticleGenerator* m_gp;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ sceVu0FVECTOR m_dirc;
    /* 0x40 */ float m_scale;
    /* 0x44 */ float m_transparency;
    /* 0x48 */ int m_actCount;
    /* 0x4C */ int m_actProccess;
    /* 0x50 */ float m_sparkRadius;
    /* 0x54 */ ccBossEffEnergySpark* m_spark;

    ccBossEffEnergyGrow2(float* pos);
    virtual ~ccBossEffEnergyGrow2();
    virtual void Draw();
}; /* size 0x60 */

class ccBossEffThunder3 : public ccIBossEff {
public:
    class CONNECTION_T {
    public:
        /* 0x00 */ sceVu0FVECTOR pos;
    }; /* size 0x10 */

    /* 0x10 */ sceVu0FVECTOR m_pos;
    /* 0x20 */ sceVu0FVECTOR m_sp;
    /* 0x30 */ sceVu0FVECTOR m_ep;
    /* 0x40 */ sceVu0FVECTOR* m_spSync;
    /* 0x44 */ sceVu0FVECTOR* m_epSync;
    /* 0x48 */ float m_transparency;
    /* 0x4C */ float m_scale;
    /* 0x50 */ int m_anmIndex;
    /* 0x54 */ int m_actProccess;
    /* 0x58 */ int m_tblNum;
    /* 0x5C */ int m_life;
    /* 0x60 */ ccClump m_thunder;
    /* 0x100 */ CONNECTION_T* m_coTbl;

    ccBossEffThunder3(float (*sp)[4], float (*ep)[4], float scale, int life, int sync, int col);
    virtual void Draw();
    virtual ~ccBossEffThunder3();
}; /* size 0x110 */

class ccBossEffIceBreak : public ccIBossEff {
public:
    /* 0x10 */ ccClump* m_cmpIce;
    /* 0x14 */ int m_count;
    /* 0x18 */ int m_proccess;
    /* 0x1C */ float m_scale;
    /* 0x20 */ sceVu0FVECTOR m_tPos;
    /* 0x30 */ float m_transparency;
    /* 0x34 */ ccParticleGenerator* m_gp;

    ccBossEffIceBreak(float* tPos, float scale);
    virtual void Draw();
    virtual ~ccBossEffIceBreak();
}; /* size 0x40 */

class HeDataSet {
public:
    /* 0x00 */ ccBossBlur* blur;
    /* 0x04 */ ccBossCam* bossCam;
    /* 0x08 */ void (*cbFunc)(ccChar*);
    /* 0x0C */ ccChar* target;
    /* 0x10 */ int KyviaLV;
}; /* size 0x14 */

class HellSpecialExpress : public ccIBossEff {
public:
    /* 0x10 */ HeDataSet HellDataSet;
    /* 0x24 */ ccParticleGenerator* Sgp[5];
    /* 0x38 */ ccParticleGenerator* Kgp[5];
    /* 0x4C */ ccParticleGenerator* Pgp[5];
    /* 0x60 */ ccParticleGenerator* Ogp;
    /* 0x70 */ sceVu0FVECTOR Spoint1;
    /* 0x80 */ sceVu0FVECTOR Spoint2;
    /* 0x90 */ sceVu0FVECTOR Spoint3;
    /* 0xA0 */ sceVu0FVECTOR Spoint4;
    /* 0xB0 */ ccChar* target;
    /* 0xC0 */ sceVu0FVECTOR targetCamPos;
    /* 0xD0 */ sceVu0FVECTOR Pos[5];
    /* 0x120 */ int DCount[5];
    /* 0x134 */ float time[5];
    /* 0x148 */ int ActProccess[5];
    /* 0x15C */ int EndCount;
    /* 0x160 */ int SoulNum;
    /* 0x164 */ int HellAct;
    /* 0x168 */ int HellCou;
    /* 0x16C */ ccStream* ccsc;
    /* 0x170 */ ccAnm* BungAnm;
    /* 0x174 */ unsigned char BungStartFlg;
    /* 0x180 */ sceVu0FVECTOR BungPos;
    /* 0x190 */ sceVu0FVECTOR BungRot;
    /* 0x1A0 */ sceVu0FVECTOR BungScale;

    HellSpecialExpress(float* pos, HeDataSet* func);
    virtual ~HellSpecialExpress();
    void Init(float* pos, HeDataSet* func);
    virtual void Draw();
    void Clear();
    void Spline(float* pos, float* p1, float* p2, float* p3, float* p4, float time);
    int HellStartScene();
}; /* size 0x1B0 */

class ccBossEffMagicalBall : public ccIBossEff {
public:
    /* 0x10 */ ccBossEffMissileCB m_cbFunc;
    /* 0x14 */ int Delay;
    /* 0x18 */ int NUM;
    /* 0x1C */ ccStream* Effccsc;
    /* 0x20 */ ccClump* EffCmp;
    /* 0x24 */ ccAnm* EffAnm;
    /* 0x28 */ ccEff* PlaEff;
    /* 0x2C */ int EffMode;
    /* 0x30 */ sceVu0FVECTOR Pos;
    /* 0x40 */ sceVu0FVECTOR Rot;
    /* 0x50 */ sceVu0FVECTOR Scale;
    /* 0x60 */ ccBossBlur* blur;
    /* 0x64 */ unsigned int ABGR;
    /* 0x68 */ int DePoint;
    /* 0x6C */ float DeScale;
    /* 0x70 */ sceVu0FVECTOR* SBpoint1;
    /* 0x74 */ sceVu0FVECTOR* SBpoint2;
    /* 0x78 */ sceVu0FVECTOR* SBpoint3;
    /* 0x7C */ sceVu0FVECTOR* RndSBpoint1;
    /* 0x80 */ sceVu0FVECTOR* RndSBpoint2;
    /* 0x84 */ sceVu0FVECTOR* RndSBpoint3;
    /* 0x88 */ float* time;
    /* 0x8C */ int* Mode;
    /* 0x90 */ float ScalePoint;
    /* 0x94 */ float MaxScale;
    /* 0x98 */ float* SetT;
    /* 0x9C */ float* TempT;
    /* 0xA0 */ unsigned int color;
    /* 0xA4 */ float Transparency;
    /* 0xA8 */ int Count;
    /* 0xAC */ int CFLG;
    /* 0xB0 */ int BlurDelay;
    /* 0xB4 */ ccParticleGenerator** Plasma_gp;
    /* 0xB8 */ ccParticleGenerator** Plasma_gp2;
    /* 0xBC */ sceVu0FVECTOR* PlaPos;
    /* 0xC0 */ sceVu0FVECTOR* PlaPos2;

    ccBossEffMagicalBall(float ren, float* pos, ccBossBlur* blur, ccBossEffMissileCB cbFunc);
    void InitData(float ren, float* pos, ccBossBlur* blur, ccBossEffMissileCB cbFunc);
    void SetSpPoint();
    void DrawPlasma();
    virtual ~ccBossEffMagicalBall();
    virtual void Draw();
    void Spline(float* pos, float* p1, float* p2, float* p3, float* p4, float time);
}; /* size 0xD0 */

class ccBossEffMeteoriteMissile : public ccIBossEff {
public:
    /* 0x10 */ sceVu0FVECTOR Pos;
    /* 0x20 */ sceVu0FVECTOR Rot;
    /* 0x30 */ sceVu0FVECTOR Scale;
    /* 0x40 */ sceVu0FVECTOR offset;
    /* 0x50 */ sceVu0FVECTOR* Start;
    /* 0x54 */ sceVu0FVECTOR* Pos2;
    /* 0x58 */ sceVu0FVECTOR* Pos3;
    /* 0x5C */ sceVu0FVECTOR* End;
    /* 0x60 */ sceVu0FVECTOR* NowPos;
    /* 0x70 */ sceVu0FVECTOR VecCenter;
    /* 0x80 */ float Renge;
    /* 0x84 */ int INnum;
    /* 0x88 */ int OUTnum;
    /* 0x8C */ ccBossCam* bossCam;
    /* 0x90 */ ccParticleGenerator* Pgp;
    imoq::Vector<ccParticleGenerator*> Pgptemp; // one per missile (INnum)
    imoq::Vector<ccParticleGenerator*> Pgptemp2; // one per missile (INnum)
    imoq::Vector<ccParticleGenerator*> Pgptemp3; // one per missile (INnum)
    /* 0x1FC */ ccParticleGenerator* Pgp2;
    /* 0x200 */ ccParticleForceField FF;
    /* 0x230 */ ccBossEffMeteoriteCB m_cbFunc;
    /* 0x240 */ sceVu0FVECTOR QuakeVector;
    /* 0x250 */ float* t;
    /* 0x254 */ float* Time;
    /* 0x258 */ unsigned char* EnyFlg;
    /* 0x25C */ int Flg;
    /* 0x260 */ int* FlgP;
    /* 0x264 */ int* Enyint;
    /* 0x268 */ float Transparency;
    /* 0x26C */ int NO;
    /* 0x270 */ ccStream* Effccsc;
    /* 0x274 */ ccClump* EffCmp;
    /* 0x278 */ ccClump* EffEobj;
    /* 0x27C */ ccAnm* EffAnm;

    ccBossEffMeteoriteMissile(float (*Bdata)[4], float ren, int IN, int OUT, ccBossEffMeteoriteCB cbFunc, ccBossCam* Cam);
    virtual void Draw();
    virtual ~ccBossEffMeteoriteMissile();
    void Spline(float* Pos, float* Vec1, float* Vec2, float* Vec3, float* Vec4, float t);
}; /* size 0x280 */

class ccBossEffTeraLaser : public ccIBossEff {
public:
    /* 0x10 */ ccParticleGenerator* m_gp;
    /* 0x14 */ ccClump* m_cmpLaser;
    /* 0x18 */ ccAnm* m_anmShock;
    /* 0x1C */ ccIBossEff* m_energyGrow;
    /* 0x20 */ ccEff* m_auraLay;
    /* 0x24 */ ccAnm* m_anmHead;
    /* 0x28 */ ccClump* m_cmpHead;
    /* 0x30 */ sceVu0FVECTOR m_pos;
    /* 0x40 */ sceVu0FVECTOR m_targetPos;
    /* 0x50 */ sceVu0FVECTOR m_dirc;
    /* 0x60 */ sceVu0FVECTOR m_scale;
    /* 0x70 */ sceVu0FVECTOR m_camPos;
    /* 0x80 */ sceVu0FVECTOR m_camView;
    /* 0x90 */ sceVu0FVECTOR m_rotBasePos;
    /* 0xA0 */ float m_radius;
    /* 0xA4 */ float m_rot;
    /* 0xA8 */ float m_laserBlend;
    /* 0xAC */ ccBossEffTeraLaserCB m_funcCB;

    ccBossEffTeraLaser(float* pos, float* dirc, float* scale, float* tpos, ccBossEffTeraLaserCB func);
    virtual ~ccBossEffTeraLaser();
    virtual void Draw();
}; /* size 0xB0 */

class ccBossEffLaserRain : public ccIBossEff {
public:
    class CONNECTION_T {
    public:
        /* 0x00 */ sceVu0FVECTOR pos;
        /* 0x10 */ float transparency;
        /* 0x14 */ int coStatus;
    }; /* size 0x20 */

    class LASER_T {
    public:
        /* 0x0 */ CONNECTION_T co[16];
        /* 0x200 */ sceVu0FVECTOR sp;
        /* 0x210 */ sceVu0FVECTOR ep;
        /* 0x220 */ sceVu0FVECTOR velocity;
        /* 0x230 */ sceVu0FVECTOR dirc;
        /* 0x240 */ sceVu0FMATRIX coMat;
        /* 0x280 */ sceVu0FMATRIX headMat;
        /* 0x2C0 */ sceVu0FMATRIX headMat2;
        /* 0x300 */ int status;
        /* 0x304 */ int interval;
    }; /* size 0x310 */

    /* 0x10 */ ccObj* m_laserWhite;
    /* 0x14 */ ccObj* m_laserBlue;
    /* 0x18 */ ccAnm* m_anmHead;
    /* 0x1C */ ccClump* m_cmpHead;
    /* 0x20 */ int m_actCount;
    /* 0x30 */ sceVu0FVECTOR m_targetPos;
    /* 0x40 */ LASER_T m_laserTbl[32];

    ccBossEffLaserRain(float* pos);
    virtual ~ccBossEffLaserRain();
    virtual void Draw();
    void _LaserHit(LASER_T* p);
    void _Init(LASER_T* p);
    void _Entry(int num);
}; /* size 0x6240 */

class ccBossEffLaserRain2 : public ccIBossEff {
public:
    class CONNECTION_T {
    public:
        /* 0x00 */ sceVu0FVECTOR pos;
        /* 0x10 */ float transparency;
        /* 0x14 */ int coStatus;
    }; /* size 0x20 */

    class LASER_T {
    public:
        /* 0x0 */ CONNECTION_T co[16];
        /* 0x200 */ sceVu0FVECTOR sp;
        /* 0x210 */ sceVu0FVECTOR ep;
        /* 0x220 */ sceVu0FVECTOR velocity;
        /* 0x230 */ sceVu0FVECTOR dirc;
        /* 0x240 */ sceVu0FMATRIX coMat;
        /* 0x280 */ sceVu0FMATRIX headMat;
        /* 0x2C0 */ sceVu0FMATRIX headMat2;
        /* 0x300 */ int status;
        /* 0x304 */ int interval;
    }; /* size 0x310 */

    /* 0x10 */ ccObj* m_laserWhite;
    /* 0x14 */ ccObj* m_laserBlue;
    /* 0x18 */ ccAnm* m_anmHead;
    /* 0x1C */ ccClump* m_cmpHead;
    /* 0x20 */ int m_actCount;
    /* 0x30 */ sceVu0FVECTOR m_targetPos;
    /* 0x40 */ int m_laserNum;
    /* 0x44 */ float m_range;
    /* 0x48 */ LASER_T* m_laserTbl;

    ccBossEffLaserRain2(float* tpos, float range, float (*posTbl)[4], int tblNum);
    virtual ~ccBossEffLaserRain2();
    virtual void Draw();
    void _LaserHit(LASER_T* p);
    void _Init(LASER_T* p);
    void _Entry(int num);
}; /* size 0x50 */

class ccBossEffThunder2 : public ccIBossEff {
public:
    class CONNECTION_T {
    public:
        /* 0x00 */ ccEff* thunder;
        /* 0x04 */ ccClump* bow;
        /* 0x10 */ sceVu0FVECTOR pos;
        /* 0x20 */ int index;
    }; /* size 0x30 */

    /* 0x10 */ ccEffChunk* m_eChunk;
    /* 0x14 */ ccClutChunk* m_eClut;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ float m_eTransparency;
    /* 0x34 */ float m_eScale;
    /* 0x38 */ int m_actProccess;
    /* 0x3C */ int m_actCount;
    /* 0x40 */ int m_anmIndex;
    /* 0x44 */ int m_bShock;
    /* 0x50 */ CONNECTION_T m_connection[10];

    ccBossEffThunder2(float* pos, float scale, int type);
    int Shock();
    virtual void Draw();
    virtual ~ccBossEffThunder2();
}; /* size 0x230 */

class NEEDLE_T {
public:
    /* 0x0 */ ccObj* needle;
    /* 0x10 */ sceVu0FVECTOR dirc;
}; /* size 0x20 */

class ccBossEffNeedle : private ccIBossEff {
public:
    /* 0x10 */ NEEDLE_T* needle;
    /* 0x20 */ sceVu0FVECTOR pos;
    /* 0x30 */ float length;
    /* 0x34 */ float velocity;
    /* 0x38 */ float transparency;
    /* 0x3C */ int needleNum;
    /* 0x40 */ float trans1;
    /* 0x44 */ float trans2;
    /* 0x48 */ float trans3;
    /* 0x4C */ int actProccess;
    /* 0x50 */ char breturn;

    ccBossEffNeedle(float* p, float l, float v, float a, int n, short t1, short t2, short t3);
    virtual ~ccBossEffNeedle();
    virtual void Draw();
}; /* size 0x60 */

class ccBossEffThunderStorm : public ccIBossEff {
public:
    class THUNDER_T {
    public:
        /* 0x00 */ ccBossEffThunder2* thunder;
        /* 0x04 */ char status;
        /* 0x08 */ int interval;
    }; /* size 0xC */

    /* 0x10 */ THUNDER_T* m_tbl;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ float m_radius;
    /* 0x34 */ int m_num;
    /* 0x38 */ int m_actCount;

    ccBossEffThunderStorm(float* pos, float radius, int n);
    virtual ~ccBossEffThunderStorm();
    virtual void Draw();
}; /* size 0x40 */

class ccBossEffLight : public ccIBossEff {
public:
    /* 0x10 */ sceVu0FVECTOR Pos;
    /* 0x20 */ sceVu0FVECTOR Rot;
    /* 0x30 */ sceVu0FVECTOR Scale;
    /* 0x40 */ sceVu0FVECTOR offset;
    /* 0x50 */ sceVu0FVECTOR Lpos;
    /* 0x60 */ sceVu0FVECTOR Lrot;
    /* 0x70 */ sceVu0FVECTOR Vec;
    /* 0x80 */ sceVu0FVECTOR CamRot;
    /* 0x90 */ unsigned char EnyFlg;
    /* 0x94 */ int Enyint;
    /* 0x98 */ float Enyfloat;
    /* 0x9C */ ccOmniLight* light;
    /* 0xA0 */ ccOmniLight* light2;
    /* 0xA4 */ ccOmniLight* light3;
    /* 0xA8 */ int Time;
    /* 0xAC */ int count;
    /* 0xB0 */ int count2;
    /* 0xB4 */ int Delay;
    /* 0xB8 */ int Mode;

    ccBossEffLight(float* vec, int mode, int time, int delay);
    virtual ~ccBossEffLight();
    virtual void Draw();
}; /* size 0xC0 */

class ccBossEffBrightMagicSquare : public ccIBossEff {
public:
    class FOTON_T {
    public:
        /* 0x0 */ ccParticleGenerator* gp;
        /* 0x4 */ ccEff* foton;
        /* 0x10 */ sceVu0FVECTOR pos;
        /* 0x20 */ sceVu0FVECTOR cpos;
        /* 0x30 */ sceVu0FVECTOR dirc;
        /* 0x40 */ int interval;
        /* 0x44 */ char enabled;
        /* 0x48 */ float transparency;
        /* 0x4C */ char bf;
        /* 0x50 */ float radius;
        /* 0x54 */ int life;
    }; /* size 0x60 */

    /* 0x10 */ sceVu0FVECTOR m_cpos;
    /* 0x20 */ FOTON_T* m_tbl;
    /* 0x30 */ sceVu0FVECTOR m_dirc;
    /* 0x40 */ float m_velocity;
    /* 0x44 */ float m_genR;
    /* 0x48 */ float m_outR;
    /* 0x4C */ int m_tblNum;
    /* 0x50 */ int m_type;
    /* 0x54 */ int m_actCount;
    /* 0x58 */ int m_maxLife;

    ccBossEffBrightMagicSquare(float* sp, float* dirc, float velocity, float genR, float outR, int num, int life, int type);
    virtual ~ccBossEffBrightMagicSquare();
    virtual void Draw();
}; /* size 0x60 */

class ccBossEffStarDustFlash : public ccIBossEff {
public:
    class STAR_T {
    public:
        /* 0x00 */ float transparency;
        /* 0x10 */ sceVu0FVECTOR p;
        /* 0x20 */ sceVu0FVECTOR bp;
        /* 0x30 */ short status;
        /* 0x32 */ short interval;
        /* 0x34 */ float dist3D;
        /* 0x38 */ float scale;
        /* 0x3C */ float velocity;
    }; /* size 0x40 */

    /* 0x10 */ int m_bAllUp;
    /* 0x14 */ STAR_T* m_starTbl;
    /* 0x20 */ ccEff m_star;
    /* 0x90 */ int m_tblNum;
    /* 0x94 */ int m_actCount;
    /* 0x98 */ int m_actProccess;
    /* 0x9C */ float m_scale;
    /* 0xA0 */ sceVu0FVECTOR m_pos;
    /* 0xB0 */ sceVu0FVECTOR m_cp;
    /* 0xC0 */ int m_energyUp;
    /* 0xC4 */ float m_camV;
    /* 0xC8 */ float m_camA;
    /* 0xD0 */ sceVu0FVECTOR m_targetPos;
    /* 0xE0 */ sceVu0FVECTOR m_camPos;
    /* 0xF0 */ ccEff m_energy;
    /* 0x160 */ float m_transparency;
    /* 0x164 */ float m_eScale;
    /* 0x168 */ float m_camRot;
    /* 0x16C */ int m_oldCamID;
    /* 0x170 */ ccIBossEff* m_effRain;
    /* 0x174 */ int m_blurEnabled;
    /* 0x178 */ float m_blurScale;
    /* 0x17C */ float m_blurRot;
    /* 0x180 */ unsigned int m_blurABGR;
    /* 0x184 */ ccBossBlurFunc m_blurFunc;

    ccBossEffStarDustFlash(float* pos, float* targetPos);
    virtual void Draw();
    virtual ~ccBossEffStarDustFlash();
    void _Generate();
    void _Concentrate(STAR_T* star);
    void _Birst();
    void _CameraDown();
    void _Fall();
}; /* size 0x190 */

class ccBossEffTransform : public ccIBossEff {
public:
    class LAY_T {
    public:
        /* 0x00 */ sceVu0FVECTOR dirc;
        /* 0x10 */ float alpha;
        /* 0x14 */ int status;
        /* 0x18 */ int count;
    }; /* size 0x20 */

    /* 0x10 */ ccParticleGenerator* m_gp;
    /* 0x14 */ ccClump* m_cmpLay;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ int m_count;
    /* 0x34 */ int m_proccess;
    /* 0x40 */ LAY_T m_layTbl[8];

    ccBossEffTransform(float* pos);
    virtual ~ccBossEffTransform();
    virtual void Draw();
    void EntryLay(int n);
}; /* size 0x140 */

class ccBossEffRefrectionLaser : public ccIBossEff {
public:
    class CONNECTION_T {
    public:
        /* 0x00 */ sceVu0FVECTOR pos;
        /* 0x10 */ float transparency;
        /* 0x14 */ int status;
    }; /* size 0x20 */

    /* 0x10 */ int m_quakeCount;
    /* 0x20 */ CONNECTION_T m_connection[16];
    /* 0x220 */ ccBossEffRefrectionLaserCB m_func;
    /* 0x224 */ ccChar** m_refCharTbl;
    /* 0x228 */ ccObj* m_laserBlue;
    /* 0x22C */ ccObj* m_laserWhite;
    /* 0x230 */ ccAnm* m_anmHead;
    /* 0x234 */ ccClump* m_cmpHead;
    /* 0x240 */ sceVu0FVECTOR m_pos;
    /* 0x250 */ sceVu0FVECTOR* m_refPoints;
    /* 0x254 */ int m_refNum;
    /* 0x258 */ int m_refIndex;
    /* 0x25C */ float m_spd;

    ccBossEffRefrectionLaser(float* sp, float* ep, ccChar** tp, int tpNum, ccBossEffRefrectionLaserCB func);
    virtual ~ccBossEffRefrectionLaser();
    virtual void Draw();
    void OffEnabled();
}; /* size 0x260 */

class ccBossEffIceMissile : public ccIBossEff {
public:
    /* 0x10 */ sceVu0FVECTOR Pos;
    /* 0x20 */ sceVu0FVECTOR Rot;
    /* 0x30 */ sceVu0FVECTOR Scale;
    /* 0x40 */ sceVu0FVECTOR offset;
    /* 0x50 */ sceVu0FVECTOR Vec1;
    /* 0x60 */ sceVu0FVECTOR Vec2;
    /* 0x70 */ sceVu0FVECTOR Vec3;
    /* 0x80 */ sceVu0FVECTOR Vec4;
    /* 0x90 */ ccBossCam* bossCam;
    /* 0xA0 */ sceVu0FVECTOR QuakeVector;
    /* 0xB0 */ ccParticleGenerator* Pgp;
    /* 0xB4 */ ccBossEffMissileCB m_cbFunc;
    /* 0xB8 */ float t;
    /* 0xBC */ unsigned char EnyFlg;
    /* 0xC0 */ int Flg;
    /* 0xC4 */ int* FlgP;
    /* 0xC8 */ int Enyint;
    /* 0xCC */ float Transparency;
    /* 0xD0 */ int NO;
    /* 0xD4 */ ccStream* Effccsc;
    /* 0xD8 */ ccClump* EffCmp;
    /* 0xDC */ ccClump* EffEobj;
    /* 0xE0 */ ccAnm* EffAnm;
    /* 0xE4 */ ccAnm* EffAnm2;

    ccBossEffIceMissile(float (*vec)[4], int ModelFlg, ccBossEffMissileCB func, ccBossCam* Cam);
    virtual void Draw();
    virtual ~ccBossEffIceMissile();
    void Spline();
}; /* size 0xF0 */

class ccBossEffBlazeMissile : public ccIBossEff {
public:
    /* 0x10 */ sceVu0FVECTOR Pos;
    /* 0x20 */ sceVu0FVECTOR Rot;
    /* 0x30 */ sceVu0FVECTOR Scale;
    /* 0x40 */ sceVu0FVECTOR offset;
    /* 0x50 */ sceVu0FVECTOR Vec1;
    /* 0x60 */ sceVu0FVECTOR Vec2;
    /* 0x70 */ sceVu0FVECTOR Vec3;
    /* 0x80 */ sceVu0FVECTOR Vec4;
    /* 0x90 */ ccBossCam* bossCam;
    /* 0xA0 */ sceVu0FVECTOR QuakeVector;
    /* 0xB0 */ ccParticleGenerator* Pgp;
    /* 0xB4 */ ccParticleGenerator* Pgp2;
    /* 0xB8 */ ccBossEffMissileCB m_cbFunc;
    /* 0xBC */ float t;
    /* 0xC0 */ unsigned char EnyFlg;
    /* 0xC4 */ int Flg;
    /* 0xC8 */ int* FlgP;
    /* 0xCC */ int Enyint;
    /* 0xD0 */ float Transparency;
    /* 0xD4 */ int NO;
    /* 0xD8 */ ccStream* Effccsc;
    /* 0xDC */ ccClump* EffCmp;
    /* 0xE0 */ ccClump* EffEobj;
    /* 0xE4 */ ccAnm* EffAnm;
    /* 0xE8 */ ccAnm* EffAnm2;

    ccBossEffBlazeMissile(float (*vec)[4], int ModelFlg, ccBossEffMissileCB func, ccBossCam* Cam);
    virtual void Draw();
    virtual ~ccBossEffBlazeMissile();
    void Spline();
}; /* size 0xF0 */

class ccBossEffLightningMissile : public ccIBossEff {
public:
    /* 0x10 */ sceVu0FVECTOR Pos;
    /* 0x20 */ sceVu0FVECTOR Rot;
    /* 0x30 */ sceVu0FVECTOR Scale;
    /* 0x40 */ sceVu0FVECTOR offset;
    /* 0x50 */ sceVu0FVECTOR Vec1;
    /* 0x60 */ sceVu0FVECTOR Vec2;
    /* 0x70 */ sceVu0FVECTOR Vec3;
    /* 0x80 */ sceVu0FVECTOR Vec4;
    /* 0x90 */ ccBossCam* bossCam;
    /* 0x94 */ ccParticleGenerator* Pgp;
    /* 0x98 */ ccParticleGenerator* Pgp2;
    /* 0x9C */ ccParticleGenerator* Pgp3;
    /* 0xA0 */ ccBossEffMissileCB m_cbFunc;
    /* 0xB0 */ sceVu0FVECTOR QuakeVector;
    /* 0xC0 */ float t;
    /* 0xC4 */ unsigned char EnyFlg;
    /* 0xC8 */ int Flg;
    /* 0xCC */ int* FlgP;
    /* 0xD0 */ int Enyint;
    /* 0xD4 */ float Transparency;
    /* 0xD8 */ int NO;
    /* 0xDC */ ccStream* Effccsc;
    /* 0xE0 */ ccClump* EffCmp;
    /* 0xE4 */ ccClump* EffEobj;
    /* 0xE8 */ ccAnm* EffAnm;

    ccBossEffLightningMissile(float (*vec)[4], int ModelFlg, ccBossEffMissileCB func, ccBossCam* Cam);
    virtual void Draw();
    virtual ~ccBossEffLightningMissile();
    void Spline();
}; /* size 0xF0 */

class ccBossEffExplode : public ccIBossEff {
public:
    /* 0x10 */ ccAnm* anm;
    /* 0x14 */ ccClump* cmpDome;
    /* 0x20 */ sceVu0FVECTOR pos;
    /* 0x30 */ sceVu0FVECTOR scale;
    /* 0x40 */ float transparency;

    ccBossEffExplode(float* p);
    virtual ~ccBossEffExplode();
    virtual void Draw();
}; /* size 0x50 */

class ccBossEffDead : public ccIBossEff {
public:
    /* 0x10 */ ccParticleGenerator* Pgp;
    /* 0x14 */ ccParticleGenerator* Pgp2;
    /* 0x18 */ ccParticleGenerator* Pgp3;
    /* 0x1C */ ccParticleGenerator* Pgp4;
    /* 0x20 */ ccParticleGenerator* Pgp5;
    /* 0x30 */ sceVu0FVECTOR Pos;
    /* 0x40 */ sceVu0FVECTOR Ran;
    /* 0x50 */ float Time;
    /* 0x54 */ int EffStep;
    /* 0x58 */ int EffCount;

    ccBossEffDead(float* pos, float* ran, int time);
    virtual ~ccBossEffDead();
    virtual void Draw();
}; /* size 0x60 */

class ccBossEffDrain : public ccIBossEff {
public:
    /* 0x10 */ ccParticleGenerator* m_gp;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ sceVu0FVECTOR m_radius;
    /* 0x40 */ float m_time;
    /* 0x44 */ int m_proccess;
    /* 0x48 */ int m_count;

    ccBossEffDrain(float* pos);
    virtual void Draw();
}; /* size 0x50 */

class ccBossEffEruption : public ccIBossEff {
public:
    ccBossEffEruption(float* pos, short tex);

    virtual void Draw()
    {
    }
}; /* size 0x10 */

class ccBossEffMeteo2 : public ccIBossEff {
public:
    /* 0x10 */ ccBossEffMeteoCB m_cbFunc;
    /* 0x14 */ ccAnm* m_anmFire;
    /* 0x18 */ ccClump* m_cmpLight;
    /* 0x1C */ ccStream* m_ccsc;
    /* 0x20 */ sceVu0FVECTOR m_pos;
    /* 0x30 */ sceVu0FVECTOR m_sp;
    /* 0x40 */ sceVu0FVECTOR m_ep;
    /* 0x50 */ float m_endHeight;
    /* 0x60 */ sceVu0FVECTOR m_velocity;
    /* 0x70 */ sceVu0FVECTOR m_accel;
    /* 0x80 */ sceVu0FVECTOR m_dirc;
    /* 0x90 */ int m_endFlag;
    /* 0x94 */ float m_rotLight;

    ccBossEffMeteo2()
    {
    }

    virtual ~ccBossEffMeteo2();
    virtual void Draw();
    void Move();
    void Init(float* sp, float* ep, float v, ccBossEffMeteoCB cbFunc, float accel);
}; /* size 0xA0 */

class ccBossEffMeteoSworm : public ccIBossEff {
public:
    class METEO_T {
    public:
        /* 0x00 */ char enabled;
        /* 0x04 */ int interval;
        /* 0x10 */ ccBossEffMeteo2 meteo;
        /* 0xB0 */ char bSEOn;
        /* 0xB2 */ signed short pad;
    }; /* size 0xC0 */

    /* 0x10 */ sceVu0FVECTOR m_startPos;
    /* 0x20 */ sceVu0FVECTOR m_endPos;
    /* 0x30 */ ccOmniLight* m_light;
    /* 0x34 */ sceVu0FVECTOR* m_syncPos;
    /* 0x40 */ sceVu0FVECTOR m_camPos;
    /* 0x50 */ sceVu0FVECTOR m_camView;
    /* 0x60 */ int m_camStatus;
    /* 0x64 */ METEO_T* m_meteoTbl;
    /* 0x68 */ int m_meteoNum;

    ccBossEffMeteoSworm(float* sp, float* ep, int n, float radius, float v, float (*syncPos)[4]);
    virtual ~ccBossEffMeteoSworm();
    virtual void Draw();
}; /* size 0x70 */

class ccBossEffRockTower : private ccIBossEff {
public:
    class TOWER_T {
    public:
        /* 0x00 */ ccClump tower;
        /* 0xA0 */ sceVu0FVECTOR pos;
        /* 0xB0 */ sceVu0FVECTOR scale;
        /* 0xC0 */ sceVu0FVECTOR dirc;
        /* 0xD0 */ float transparency;
        /* 0xD4 */ int interval;
        /* 0xD8 */ int status;
    }; /* size 0xE0 */

    /* 0x10 */ TOWER_T* m_towerTbl;
    /* 0x14 */ int m_actCount;
    /* 0x18 */ int m_actProccess;
    /* 0x1C */ int m_tblNum;
    /* 0x20 */ sceVu0FVECTOR m_camView;
    /* 0x30 */ sceVu0FVECTOR m_camShakeWidth;

    ccBossEffRockTower(float* pos, int num);
    virtual void Draw();
    virtual ~ccBossEffRockTower();
}; /* size 0x40 */

class ccBossEffSpikeRain : private ccIBossEff {
public:
    class SPIKE_T {
    public:
        /* 0x00 */ ccClump spike;
        /* 0xA0 */ float transparency;
        /* 0xB0 */ sceVu0FVECTOR velocity;
        /* 0xC0 */ sceVu0FVECTOR pos;
        /* 0xD0 */ int status;
        /* 0xD4 */ int interval;
        /* 0xD8 */ float rot;
    }; /* size 0xE0 */

    /* 0x10 */ SPIKE_T m_spikeTbl[32];
    /* 0x1C10 */ ccChar* m_targetChar;
    /* 0x1C20 */ sceVu0FVECTOR m_tpos;
    /* 0x1C30 */ sceVu0FVECTOR m_tposP;
    /* 0x1C40 */ signed short m_dmg;
    /* 0x1C44 */ ccChar* m_master;
    /* 0x1C48 */ ccBossEffSpikeRainCB m_funcCB;
    /* 0x1C4C */ int m_fallSEOne;
    /* 0x1C50 */ int m_bFallSE;

    ccBossEffSpikeRain(ccChar* ch, ccChar* master, ccBossEffSpikeRainCB funcCB);
    virtual void Draw();
}; /* size 0x1C60 */

class ccBossEffManager {
public:
    ccBossEffCinemaFade* m_cinema;
    ccBossBlur m_blur;
    imoq::Vector<ccIBossEff*> m_effTbl;
    unsigned char m_bInitialized;

    ccBossEffManager();
    ~ccBossEffManager();
    void Init();
    void Draw();
    void OnCinemaMode(int skillID);
    void OnCinemaModeSkill(int skillID);
    void OffCinemaMode();
    void Release();
    void DeleteAllEffects();
    unsigned char IsEnabledEffect(ccIBossEff* eff);
    unsigned char IsValidAdrs(ccIBossEff* eff);
};

extern ccBossEffManager* _g_bossEffManager;

// Shows a boss skill's name, looked up by skill ID for the current server.
inline void ccBossCinemaSkill(int skillID)
{
    if (_g_bossEffManager) {
        _g_bossEffManager->OnCinemaModeSkill(skillID);
    }
}

inline unsigned char IsBossEffEnabled(ccIBossEff* eff)
{
    return _g_bossEffManager->IsEnabledEffect(eff);
}

inline unsigned char IsBossEffValid(ccIBossEff* eff)
{
    return _g_bossEffManager->IsValidAdrs(eff);
}

void ccBoss03BlurParamCB(float* s, float* r, unsigned int* abgr);
void ccThBossEffect(void* data);
ccIBossEff* ccGetBossEffAdrs(int n);
int ccBossEffEruptionCreate(float* pos, short tex, float, float);
int ccBossEffThunderCreate(float* pos);
int ccBossEffSamonRingCreate(float* pos, float* rot, float* scale, int mode);
int ccBossEffIceMissileCreate(float (*Bdata)[4], int flg, ccBossEffMissileCB cbFunc, ccBossCam* Cam);
int ccBossEffLightningMissileCreate(float (*Bdata)[4], int flg, ccBossEffMissileCB cbFunc, ccBossCam* Cam);
int ccBossEffBlazeMissileCreate(float (*Bdata)[4], int flg, ccBossEffMissileCB cbFunc, ccBossCam* Cam);
int ccBossEffMeteoriteMissileCreate(float (*Bdata)[4], float ren, int IN, int OUT, ccBossEffMeteoriteCB cbFunc, ccBossCam* Cam);
int ccBossEffThunderboltCreate(float* vec, int time, int ran, short num, ThunderData* dat);
int HellSpecialExpressCreate(float* pos, HeDataSet* func);
int ccBossEffWaveShockCreate(float* pos, float* dirc, float scale);
int ccBossEffMagicSquareCreate(float* pos, int Mode);
int ccBossEffNeedleCreate(float* p, float l, float v, float a, int n, short t1, short t2, short t3);
int ccBossEffMeteoSwormCreate(float* sp, float* ep, int n, float radius, float v, float (*syncPos)[4]);
int ccBossEffIceBreakCreate(float* tpos, float scale);
int ccBossEffThunderStormCreate(float* pos, float radius, int n);
int ccBossEffMagicalBallCreate(float ren, float* pos, ccBossBlur* blur, ccBossEffMissileCB cbFunc);
int ccBossEffDeadCreate(float* pos, float* ran, int time);
int ccBossEffRockTowerCreate(float* pos, int num);
int ccBossEffForceGeneratorCreate(float* pos, float* dirc, float velocity, float genR, float outR, int num, int life, int type);
int ccBossEffAutoSamonRingCreate(float* pos, float* dirc, float* param, int type);
int ccBossEffFinalPhotonFlashCreate(float* pos);
int ccBossEffSpikeRainCreate(ccChar* ch, ccChar* master, ccBossEffSpikeRainCB funcCB);
int ccBossEffLaserShotCreate(float* sp, float* ep, float v);
int ccBossEffLightBallShockCreate(float* pos);
int ccBossEffStarDustFlashCreate(float* pos, float* targetPos);
int ccBossEffPollenCreate(float* pos);
int ccBossEffEnergyGrowCreate(float* pos, float* gp, float* vp, float* rp, float* fp, int life, int type);
int ccBossEffRefrectionLaserCreate(float* sp, float* ep, ccChar** tp, int tpNum, ccBossEffRefrectionLaserCB func);
int ccBossEffTransEffectCreate(float* pos);
int ccBossEffPhantomCreate(float* pos, float dirc);
int ccBossEffWaveCreate(float* pos, ccBossEffWaveCB func);
int ccBossEffFlushCreate(float* pos, float ss, float es);
ccIBossEff* ccBossEffLaserRainCreate2(float* tpos, float range, float (*posTbl)[4], int tblNum);
ccIBossEff* ccBossEffTeraLaserCreate(float* pos, float* dirc, float* scale, float* tpos, ccBossEffTeraLaserCB func);
ccIBossEff* ccBossEffRootDrainCreate(float* pos);
ccIBossEff* ccBossEffTransformCreate(float* pos);

int ccBossEffExplode2Create(float* pos);
int ccBossEffExplodeCreate(float* pos);
int ccBossEffLightCreate(float* vec, int mode, int time, int delay);
int ccBossEffThunder3Create(float (*sp)[4], float (*ep)[4], float scale, int life, int sync, int col);
void ccThBossEffectDelete(void*);

void ccBossEffGenerateEyeCreate(float* pos);

#endif
