#ifndef COMMON_H
#define COMMON_H

#include "libvu0.h"

class ccBossParam;
class ccBossParamData;
class ccNpcParam;
class ccEnemyParam;
class ccEnemyParamData;
class ccAnm;
class ccClump;
class ccSpcParam;
class ccStream;

class ccCharBaseParam {
public:
    /* 0x00 */ char* name;
    /* 0x04 */ char* ccsname;
    /* 0x08 */ int type;
    /* 0x0C */ signed short id;
    /* 0x0E */ signed short level;
    /* 0x10 */ signed short exp;
    /* 0x14 */ int gold;
    /* 0x18 */ float height;
    /* 0x1C */ float width;
    /* 0x20 */ void* msg;
}; /* size 0x24 */
#ifndef PC_PORT
typedef char check_size_ccCharBaseParam[sizeof(ccCharBaseParam) == 0x24 ? 1 : -1];
#endif

class ccBattleAbility {
public:
    /* 0x00 */ signed short pAtk;
    /* 0x02 */ signed short pDef;
    /* 0x04 */ signed short pHit;
    /* 0x06 */ signed short pEva;
    /* 0x08 */ signed short mAtk;
    /* 0x0A */ signed short mDef;
    /* 0x0C */ signed short mHit;
    /* 0x0E */ signed short mEva;
}; /* size 0x10 */
#ifndef PC_PORT
typedef char check_size_ccBattleAbility[sizeof(ccBattleAbility) == 0x10 ? 1 : -1];
#endif

class ccAttribute {
public:
    /* 0x00 */ signed short soil;
    /* 0x02 */ signed short water;
    /* 0x04 */ signed short fire;
    /* 0x06 */ signed short wind;
    /* 0x08 */ signed short thunder;
    /* 0x0A */ signed short dark;
}; /* size 0xc */
#ifndef PC_PORT
typedef char check_size_ccAttribute[sizeof(ccAttribute) == 0xc ? 1 : -1];
#endif

class ccTolerance {
public:
    /* 0x00 */ signed short spirit;
    /* 0x02 */ signed short body;
}; /* size 0x4 */
#ifndef PC_PORT
typedef char check_size_ccTolerance[sizeof(ccTolerance) == 0x4 ? 1 : -1];
#endif

class ccCharParamElement {
public:
    /* 0x00 */ ccBattleAbility battleAbility;
    /* 0x10 */ ccAttribute attribute;
    /* 0x1C */ ccTolerance tolerance;
}; /* size 0x20 */
#ifndef PC_PORT
typedef char check_size_ccCharParamElement[sizeof(ccCharParamElement) == 0x20 ? 1 : -1];
#endif

class ccBattleEffect {
public:
    /* 0x00 */ signed short drainHP;
    /* 0x02 */ signed short drainSP;
    /* 0x04 */ signed short critical;
    /* 0x06 */ signed short dying;
    /* 0x08 */ signed short invincible;
}; /* size 0xa */
#ifndef PC_PORT
typedef char check_size_ccBattleEffect[sizeof(ccBattleEffect) == 0xa ? 1 : -1];
#endif

class ccItemParam {
public:
    /* 0x00 */ char* name;
    /* 0x04 */ signed int code;
    /* 0x08 */ signed int skillID;
    /* 0x0C */ signed int price;
    /* 0x10 */ char* str;
}; /* size 0x14 */
#ifndef PC_PORT
typedef char check_size_ccItemParam[sizeof(ccItemParam) == 0x14 ? 1 : -1];
#endif

// ccsname: its own model file, if any
class ccEquipmentParam {
public:
    /* 0x00 */ char* name;
    /* 0x04 */ char* ccsname;
    /* 0x08 */ signed short auraSW;
    /* 0x0A */ ccCharParamElement elm;
    /* 0x2A */ ccBattleEffect beff;
    /* 0x34 */ signed int code;
    /* 0x38 */ signed short level;
    /* 0x3A */ signed short skillID[3];
    /* 0x40 */ signed int price;
    /* 0x44 */ char* str;
}; /* size 0x48 */
#ifndef PC_PORT
typedef char check_size_ccEquipmentParam[sizeof(ccEquipmentParam) == 0x48 ? 1 : -1];
#endif

class ccEquipment {
public:
    /* 0x00 */ signed short head;
    /* 0x02 */ signed short body;
    /* 0x04 */ signed short arm;
    /* 0x06 */ signed short leg;
    /* 0x08 */ signed short weapon;
    /* 0x0A */ signed short shield;
}; /* size 0xc */
#ifndef PC_PORT
typedef char check_size_ccEquipment[sizeof(ccEquipment) == 0xc ? 1 : -1];
#endif

// Party character's starting parameters
class ccSpcParamData {
public:
    /* 0x00 */ ccCharBaseParam base;
    /* 0x24 */ signed short maxHP;
    /* 0x26 */ signed short maxSP;
    /* 0x28 */ ccCharParamElement elm;
    /* 0x48 */ ccEquipment equipment;
    /* 0x54 */ float velocity;
    /* 0x58 */ signed short job;
    /* 0x5A */ signed short friendship;
}; /* size 0x5c */
#ifndef PC_PORT
typedef char check_size_ccSpcParamData[sizeof(ccSpcParamData) == 0x5c ? 1 : -1];
#endif

class ccSpcParam {
public:
    /* 0x00 */ ccCharBaseParam base;
    /* 0x24 */ signed short maxHP;
    /* 0x26 */ signed short maxSP;
    /* 0x28 */ ccCharParamElement elm;
    /* 0x48 */ ccCharParamElement real;
    /* 0x68 */ ccCharParamElement tune;
    /* 0x88 */ ccCharParamElement temp;
    /* 0xA8 */ ccCharParamElement time;
    /* 0xC8 */ ccEquipment equipment;
    /* 0xD4 */ float velocity;
    /* 0xD8 */ signed short job;
    /* 0xDA */ signed short friendship;
}; /* size 0xdc */
#ifndef PC_PORT
typedef char check_size_ccSpcParam[sizeof(ccSpcParam) == 0xdc ? 1 : -1];
#endif

class ccCondition {
public:
    /* 0x00 */ signed short dead;
    /* 0x02 */ signed short hold;
    /* 0x04 */ signed short drainHP;
    /* 0x06 */ signed short drainSP;
    /* 0x08 */ signed short critical;
    /* 0x0A */ signed short dying;
    /* 0x0C */ signed short invincible;
    /* 0x0E */ signed short regeneSP;
    /* 0x10 */ signed short curse;
    /* 0x12 */ signed short sleep;
    /* 0x14 */ signed short confusion;
    /* 0x16 */ signed short charm;
    /* 0x18 */ signed short regeneHP;
    /* 0x1A */ signed short poison;
    /* 0x1C */ signed short paralysis;
    /* 0x1E */ signed short speed;
    /* 0x20 */ float speedValue;
}; /* size 0x24 */

class ccGimmickParam {
public:
    /* 0x00 */ ccCharBaseParam base;
}; /* size 0x24 */
#ifndef PC_PORT
typedef char check_size_ccGimmickParam[sizeof(ccGimmickParam) == 0x24 ? 1 : -1];
#endif

class ccChar {
public:
    /* 0x00 */ ccCharBaseParam* base;
    /* 0x04 */ void* personality;
    /* 0x08 */ ccCondition condition;
    /* 0x2C */ void* conditionEffect;
    /* 0x30 */ int conditionNum;
    /* 0x40 */ sceVu0FVECTOR pos;
    /* 0x50 */ sceVu0FVECTOR posP;
    /* 0x60 */ sceVu0FVECTOR dirc;
    /* 0x70 */ signed short HP;
    /* 0x72 */ signed short SP;
    /* 0x74 */ signed short maxHP;
    /* 0x76 */ signed short maxSP;
    /* 0x78 */ ccChar* targetChar;
    /* 0x7C */ signed short skillID;
    /* 0x7E */ signed short skillStatus;
    /* 0x80 */ int hitAttribute;
    /* 0x84 */ unsigned char hitFlip;
    /* 0x88 */ float transparency;
    /* 0x8C */ float setTransparency;
    /* 0x90 */ int transDist;
    /* 0x94 */ void (*affectFunc)(ccChar*);
    /* 0x98 */ ccChar* affectPerson;
    /* 0x9C */ signed short affectType;
    /* 0x9E */ signed short affectParam[3];
    /* 0xA4 */ signed short affectHoldNest;
    /* 0xA6 */ signed short affectColorFix;
    /* 0xA8 */ signed short affectColorCnt;
    /* 0xAA */ signed short affectColorRate;
    /* 0xAC */ unsigned int affectColor;
    /* 0xB0 */ int affectMask;
    /* 0xB4 */ signed short conditionColorCnt;
    /* 0xB6 */ signed short conditionColorRate;
    /* 0xB8 */ unsigned int conditionColor;
    /* 0xBC */ ccChar* cmndLink;
    /* 0xC0 */ ccChar* cmndSort;
    /* 0xC4 */ float cmndDist;
    /* 0xC8 */ float cmndDirc;
    /* 0xCC */ ccStream* ccsc;
    /* 0xD0 */ ccClump* clump;
    /* 0xD4 */ ccAnm* anm;

    ccChar();
    ~ccChar();
    ccCharBaseParam* GetBaseParam()
    {
        return base;
    }

    void* GetPersonality()
    {
        return personality;
    }

    int GetType()
    {
        return base->type;
    }

    float GetCmndDist()
    {
        return cmndDist;
    }

    void ClearCondition();
    void ClearConditionEffect();
    void SetBaseParam(ccSpcParam* b);
    void SetBaseParam(ccGimmickParam* b);
    void SetBaseParam(ccNpcParam* b);
    void SetBaseParam(ccBossParamData* b, ccBossParam* p);
    int Draw();
    int CalcBattleDamage(ccChar* t, int s, float mag, int h);
    int CalcBattleDamage(ccChar* t, class ccSkillParam* sk, float mag, int h);
    void LevelDown();
    int CheckCharAttribute(int flag);
    void EntryAffect(ccChar* ch, short t, short p0, short p1, short p2);
    void ClearCondition(ccEnemyParam* ep);
    void CalcReal(int flag);
    void SetBaseParam(ccEnemyParamData* d, ccEnemyParam* b);
    void ConditionTimeCount();
    void ConditionBattleEffect();
    void DispConditionEffect();
    int CheckLevelUp();
    void ClearCondition(ccSpcParam* sp);

    ccChar* GetAffectPerson()
    {
        return affectPerson;
    }

    ccChar* GetTargetChar()
    {
        return targetChar;
    }

    short GetAffectParam(int n)
    {
        return affectParam[n];
    }

    short GetHP()
    {
        return HP;
    }

    short GetMaxHP()
    {
        return maxHP;
    }

    short GetSP()
    {
        return SP;
    }

    short GetAffectType()
    {
        return affectType;
    }

    short GetMaxSP()
    {
        return maxSP;
    }

    float GetTransparency()
    {
        return transparency;
    }

    float GetSetTransparency()
    {
        return setTransparency;
    }

    void GetPos(float* p)
    {
        sceVu0CopyVector(p, pos);
    }

    void GetDirc(float* d)
    {
        sceVu0CopyVector(d, dirc);
    }

    ccCondition* GetCondition()
    {
        ccCondition* c = &condition;
        return c;
    }

    ccChar* GetCmndLink()
    {
        ccChar* c = cmndLink;
        return c;
    }

    int GetHitAttribute()
    {
        return hitAttribute;
    }

    ccChar* GetCmndSort()
    {
        return cmndSort;
    }

    int GetConditionNum()
    {
        return conditionNum;
    }

    int GetSkillID()
    {
        return skillID;
    }
}; /* size 0xe0 */

class ccCharHit {
public:
    /* 0x00 */ int hitSW;
    /* 0x04 */ int mask;
    /* 0x08 */ int mask2;
    /* 0x0C */ int type;
    /* 0x10 */ ccCharHit* next;
    /* 0x14 */ float radius;
    /* 0x18 */ float height;
    /* 0x20 */ sceVu0FVECTOR pos;
    /* 0x30 */ sceVu0FVECTOR offset;
    /* 0x40 */ unsigned int attlibute;

    ccCharHit();
    ~ccCharHit();
    void SetHitSW(int sw);
    void HitEnable();
    void HitDisable();
    int CollisionDetection();

    int GetMask()
    {
        return mask;
    }
}; /* size 0x50 */

ccGimmickParam* ccGetGimmickParam(int i);
ccNpcParam* ccGetNpcParam(int i);

void ccStoreSpcCondition();
void ccRestoreSpcCondition(ccChar* ch);
void ccClearSpcCondition();
void ccAddParamElement(ccCharParamElement* d, ccCharParamElement* s, int limMax, int limMin);
void ccAddBattleAbility(ccBattleAbility* d, ccBattleAbility* s, int limMax, int limMin);
void ccAddAttribute(ccAttribute* d, ccAttribute* s, int limMax, int limMin);
void ccAddTolerance(ccTolerance* d, ccTolerance* s, int limMax, int limMin);
void ccSetBeffToCondition(ccCondition* d, ccBattleEffect* s);
ccEnemyParamData* ccGetEnemyParam(int i);
ccSkillParam* ccGetSkillParam(int i);
ccItemParam* ccGetItemParam(int i);
ccEquipmentParam* ccGetEquipHeadParam(int i);
ccEquipmentParam* ccGetEquipBodyParam(int i);
ccEquipmentParam* ccGetEquipArmParam(int i);
ccEquipmentParam* ccGetEquipLegParam(int i);
ccEquipmentParam* ccGetEquipWeapon1Param(int i);
ccEquipmentParam* ccGetEquipWeapon2Param(int i);
ccEquipmentParam* ccGetEquipWeapon3Param(int i);
ccEquipmentParam* ccGetEquipWeapon4Param(int i);
ccEquipmentParam* ccGetEquipWeapon5Param(int i);
ccEquipmentParam* ccGetEquipWeapon6Param(int i);
ccEquipmentParam* ccGetJobWeaponParam(int job, int i);
int ccGetJobWeaponCategory(int job);
void ccExpDistributor(short lv);
void ccHitMarkDisp(ccChar* v, ccChar* p);
int ccCheckConditionSkillSuccess(ccChar* t, int s);
void ccSetLevelParam(ccSpcParam* p, int lvs);

void ccClearParamElement(ccCharParamElement*);
void ccMulAttribute(ccAttribute*, ccAttribute*, int);
void ccMulBattleAbility(ccBattleAbility*, ccBattleAbility*, int);
void ccStoreSpcConditionOne(ccChar*);

ccEquipmentParam* ccGetEquipParam(int type, int i);
ccEquipmentParam* ccGetEquipParam(int i);

inline short MaxHPOf(ccChar* c)
{
    return c->maxHP;
}

inline ccBossParam* BossParamOf(ccChar* c)
{
    return (ccBossParam*)c->personality;
}

inline int TypeOf(ccChar* c)
{
    return c->base->type;
}

inline short Param0Of(ccChar* c)
{
    return c->affectParam[0];
}

inline ccEnemyParam* EnemyParamOf(ccChar* c)
{
    return (ccEnemyParam*)c->personality;
}

inline short CharacterIDOf(ccChar* character)
{
    return character->base->id;
}

inline ccCharBaseParam* BaseOf(ccChar* c)
{
    return c->base;
}

inline float* PosOf(ccChar* c)
{
    return c->pos;
}

inline void CopyDircOf(float* d, ccChar* c)
{
    sceVu0CopyVector(d, c->dirc);
}

inline void SetTransparencyOf(ccChar* c, float t)
{
    c->transparency = t;
    c->setTransparency = t;
}

inline void GetCondition(ccChar* c, ccCondition*& out)
{
    ccCondition* p;

    p = &c->condition;
    out = p;
}

#endif
