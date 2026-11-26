#ifndef ENEMY_H
#define ENEMY_H

#include "source/enesub.h"
#include "source/entctrl.h"
#include "source/skillparam.h"

class ccAnmNote;

class ccEnemyThinkParam {
public:
    /* 0x00 */ float area;
    /* 0x04 */ float territory;
    /* 0x08 */ float viewRange;
    /* 0x0C */ float atkRangeA;
    /* 0x10 */ float atkRangeB;
    /* 0x14 */ float atkRangeC;
    /* 0x18 */ int attackDelay;
    /* 0x1C */ float maxSpd;
    /* 0x20 */ float anmSpd;
    /* 0x24 */ int targetType;
}; /* size 0x28 */
typedef char check_size_ccEnemyThinkParam[sizeof(ccEnemyThinkParam) == 0x28 ? 1 : -1];

class ccEnemySkillParam {
public:
    /* 0x00 */ ccSkillParam atc0;
    /* 0x38 */ ccSkillParam atc1;
    /* 0x70 */ int mag0;
    /* 0x74 */ int mag1;
    /* 0x78 */ ccSkillParam ski0;
    /* 0xB0 */ ccSkillParam ski1;
}; /* size 0xe8 */
#ifndef PC_PORT
typedef char check_size_ccEnemySkillParam[sizeof(ccEnemySkillParam) == 0xe8 ? 1 : -1];
#endif

class ccEnemyParam {
public:
    /* 0x00 */ ccCharParamElement real;
    /* 0x20 */ ccCharParamElement temp;
    /* 0x40 */ ccCharParamElement time;
    /* 0x60 */ signed short PP;
    /* 0x62 */ signed short PPcount;
}; /* size 0x64 */
#ifndef PC_PORT
typedef char check_size_ccEnemyParam[sizeof(ccEnemyParam) == 0x64 ? 1 : -1];
#endif

class ccEnemySkill {
public:
    /* 0x00 bit 0 */ unsigned char atkFlag : 1;
    /* 0x00 bit 1 */ unsigned char intFlag : 1;
    /* 0x00 bit 2 */ unsigned char rangeFlag : 1;
    /* 0x00 bit 3 */ unsigned char costFlag : 1;
    /* 0x01 */ char atkId;
    /* 0x02 */ signed short skiId;
    /* 0x04 */ float percentage;
    /* 0x08 */ ccSkillParam* skiParam;
    /* 0x0C */ ccChar* skiTarget;
}; /* size 0x10 */
#ifndef PC_PORT
typedef char check_size_ccEnemySkill[sizeof(ccEnemySkill) == 0x10 ? 1 : -1];
#endif

class ccEnemy : public ccEntryObj {
public:
    /* 0x1D0 */ ccEnemyParam eParam;
    /* 0x234 */ ccCharBaseParam* bParam;
    /* 0x238 */ ccCondition* mycon;
    /* 0x23C */ ccEnemyThinkParam* tParam;
    /* 0x240 */ ccEnemySkillParam* sParam;
    /* 0x244 */ int eneId;
    /* 0x248 */ int race;
    /* 0x24C */ int raceId;
    /* 0x250 bit 0 */ unsigned short targetFlag : 1;
    /* 0x250 bit 1 */ unsigned short actionFlag : 1;
    /* 0x250 bit 2 */ unsigned short drainFlag : 1;
    /* 0x250 bit 3 */ unsigned short moveFlag : 2;
    /* 0x250 bit 5 */ unsigned short madFlag : 1;
    /* 0x250 bit 6 */ unsigned short virusFlag : 1;
    /* 0x250 bit 7 */ unsigned short optFlag0 : 1;
    /* 0x250 bit 8 */ unsigned short optFlag1 : 1;
    /* 0x252 */ signed short eneType;
    /* 0x254 */ signed short eneRand;
    /* 0x256 */ signed short eneSmoke;
    /* 0x258 */ signed short enePart;
    /* 0x25A */ signed short actNum;
    /* 0x25C */ signed short actCnt;
    /* 0x25E */ signed short atkNum;
    /* 0x260 */ signed short atkCnt;
    /* 0x262 */ signed short atkDellay;
    /* 0x264 */ signed short drainCnt;
    /* 0x266 */ signed short damageCnt;
    /* 0x268 */ ccChar* targetPtr;
    /* 0x26C */ float targetDirc;
    /* 0x270 */ float targetDist;
    /* 0x274 */ float crisisRate;
    /* 0x278 */ float baseDirc;
    /* 0x27C */ float baseDist;
    /* 0x280 */ sceVu0FVECTOR bpos;
    /* 0x290 */ sceVu0FVECTOR mdirc;
    /* 0x2A0 */ float maxSpd;
    /* 0x2A4 */ float radCnt;
    /* 0x2A8 */ int hitCnt;
    /* 0x2AC */ float hitSpd;
    /* 0x2B0 */ float speed;
    /* 0x2B4 */ float yoffs;
    /* 0x2B8 */ float zoffs;
    /* 0x2BC */ signed short anmNum;
    /* 0x2BE */ signed short anmNumOld;
    /* 0x2C0 */ unsigned short frameNum;
    /* 0x2C2 */ signed short anmFlag;
    /* 0x2C4 */ float lifeRate;
    /* 0x2C8 */ int skillId;
    /* 0x2CC */ ccSkillParam* skillParam;
    /* 0x2D0 */ ccChar* skillTarget;
    /* 0x2D4 */ int skillNum;
    /* 0x2D8 */ ccEnemySkill skillList[6];

    // Virtuals in vtable order
    ccEnemy();
    unsigned char main();












    virtual unsigned char freeze()
    {
        return freezeFlag != 0;
    }
    virtual void think()
    {
    }
    virtual void action()
    {
    }
    virtual void exclusive()
    {
    }
    virtual void note(ccAnmNote* note)
    {
    }

#ifdef PC_PORT
    // Drawn by its own exclusive(), not by main()'s dispEnemy.
    virtual unsigned char pcDrawsInExclusive()
    {
        return 0;
    }
#endif

    void initEnemy(ccEntry* ent);
    void defaultThink();
    unsigned char selectAttack();
    void setInterval();
    unsigned char selectTarget(int lttype);
    unsigned char selectTarget();
    void initSkillList();
    void setSkillRate();
    void actFollow(float tMd, float pMd, float tSpd, float pSpd, float pRed);
    void actEscape();

    void actEscape(int escType, float escReduce);

    void actMove(float targetMd, float paramMd, float targetDd, float paramDd, float targetSpd, float paramSpd, float paramReduce);
    void actSlide(float tMd, float pMd, float tSpd, float pSpd, float pRed);
    void dispEnemy();
    void initEnemyCCS(ccEntry* ent);
    void checkEnemy();
    void moveEnemy();
    void animEnemy();
    void interruptThink();
    int checkSkillList();
    void actEscapeX();
    void setAct(int act);
    unsigned char checkSkillTarget(ccChar* t);
    void checkCrisisRate();
    void startSkill();
    void affectSkill();
    unsigned char checkSkillRange(ccChar* ch, float range);
    ccChar* selectSkillTarget(int sid, ccSkillParam* spp);
    unsigned char affectEnemy();
    void routineEnemy();
    void entryDrainEnemy();
    void clearSkillList();
    void clearTarget();
    void noteEnemy();
    void clearConditionEnemy();
}; /* size 0x340 */
#ifndef PC_PORT
typedef char check_size_ccEnemy[sizeof(ccEnemy) == 0x340 ? 1 : -1];
#endif

class ccEnemyWpInfo {
public:
    /* 0x00 */ char* dmyName;
    /* 0x04 */ char* objName;
    /* 0x08 */ int type;
    /* 0x0C */ float scale;
    /* 0x10 */ float inpAlpha;
    /* 0x14 */ unsigned short inpNum;
    /* 0x16 */ unsigned short life;
    /* 0x18 */ unsigned short edgeNum;
    /* 0x20 */ sceVu0FVECTOR pos[4];
}; /* size 0x60 */
#ifndef PC_PORT
typedef char check_size_ccEnemyWpInfo[sizeof(ccEnemyWpInfo) == 0x60 ? 1 : -1];
#endif

class ccEnemyWeaponCtrl {
public:
    /* 0x00 */ int wpNum;
    /* 0x04 */ ccEnemyWeapon* wpTop;

    ccEnemyWeaponCtrl(int wn, ccEnemyWpInfo* wi, ccEntryObj* op);
    ~ccEnemyWeaponCtrl();
    void ctrl(ccEntryObj* lobj);
    void note(ccEntryObj* lobj, ccAnmNote* note);
}; /* size 0x8 */
#ifndef PC_PORT
typedef char check_size_ccEnemyWeaponCtrl[sizeof(ccEnemyWeaponCtrl) == 0x8 ? 1 : -1];
#endif

class ccEnemyDustInfo {
public:
    /* 0x00 */ unsigned char anmNum;
    /* 0x01 */ unsigned char div;
    /* 0x02 */ unsigned char life;
    /* 0x03 */ unsigned char blank;
    /* 0x04 */ signed short frame0;
    /* 0x06 */ signed short frame1;
    /* 0x08 */ float scale;
    /* 0x0C */ float radius;
    /* 0x10 */ sceVu0FVECTOR opos;
}; /* size 0x20 */
#ifndef PC_PORT
typedef char check_size_ccEnemyDustInfo[sizeof(ccEnemyDustInfo) == 0x20 ? 1 : -1];
#endif

class ccEnemyDustCtrl {
public:
    /* 0x00 */ int dsNum;
    /* 0x04 */ ccEnemyDust* dsTop;

    ccEnemyDustCtrl(int dn, ccEnemyDustInfo* di, ccEntryObj* op);
    ~ccEnemyDustCtrl();
    void ctrl(ccEntryObj* lobj, int note);
}; /* size 0x8 */
#ifndef PC_PORT
typedef char check_size_ccEnemyDustCtrl[sizeof(ccEnemyDustCtrl) == 0x8 ? 1 : -1];
#endif

void ccEnemyInfluence(ccChar* ch);

#endif
