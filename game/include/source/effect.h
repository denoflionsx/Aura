#ifndef EFFECT_H
#define EFFECT_H

class ccSkillParam;

class ccLayer;

class ccChar;
class ccSpcChar;
class ccEffect;

int effStatueOfGod(float* p, int* sw);
ccEffect* effRemoveTrap(float* p, int t1, int t2);
int effOpenBox(float* pos);
int effUseSymbol(float* p);
int effSmoke(float* pos, float* speed, float scale, int life, int id, unsigned short f_in, unsigned short f_out);
int effSmokeN(float* pos, float* speed, float scale, int life, int id, unsigned short f_in, unsigned short f_out);
ccEffect* effTransfer(ccChar* t);
int effCrushBarrel(float* p, int c);
int effCrushPot(float* p, int c);
int effCrushCorpse(float* p, int c);
int effCrushEgg(float* p, int c);
ccEffect* effOpenTrapBox(float* p, int bc, int sc);
ccEffect* effVirusCrystal(float* pos);
ccEffect* effSkillExecForceRing(ccChar* tp, int atr, int flag);
ccEffect* effSkillExecForceRing2(ccChar* tp, int atr, int flag);
ccEffect* effSkillTornadeRings(ccChar* tp, int atr, int level);

void ccSetQuaternion(float* q, float* v, float w);
void ccQuaternionToMatrix(float (*m)[4], float* q);
void ccDetachEffects(ccChar* character);
void ccThEffect(void* data);
void ccThEffectStr(void* data);
ccEffect* ccNewEffect(int e);
ccEffect* effHitMark(float* pos);
ccEffect* effHitRing(float* pos, float* rot);
ccEffect* effHitPhoton(float* pos, float* rot);
ccEffect* effHitMarkStr(float* pos, float* rot, ccLayer* layerPtr);
ccEffect* effAttributeGuard(ccChar* target, ccChar* attacker);
ccEffect* effAttributeCritical(ccChar* target);
ccEffect* effHeal(ccChar* target, int level);
ccEffect* effFlareRing(float* pos, int col);
ccEffect* effMeteoFireBall2(float* p, ccChar* t, int atr);
ccEffect* effTransferStr(float* pos, float offZ, ccLayer* layerPtr);
ccEffect* effIceRock(float* p, float* r, float v, float s, int n);
ccEffect* effResurrect(ccChar* tp);
ccEffect* effCure(ccChar* tp);
ccEffect* effSanity(ccChar* tp);
int effMagicAttackSign(ccChar* tp, int atr);
ccEffect* effSummonsRing(float* p, int atr, int lvl, int sw);
ccEffect* effSummonsElement(float* p, float ofs, float dd, int atr, int sp);
void effSkillTornadeSmoke(float* tpos, float* offset, int atr, int);
ccEffect* effRadiateSomething2(float* p, float* r, float v, int atr, int n);
ccEffect* effSkillChargeObject(ccChar* tp, int atr, int lvl);
ccEffect* effSmokeIce(float* p, float* r, float v, float s, int n);
ccEffect* effSmokeSparks(float* p, float* r, float v, float s, int n);
ccEffect* effSmokeLeaf(float* p, float* r, float v, float s, int n);
ccEffect* effSmokeElectric(float* p, float* r, float v, float s, int n);
ccEffect* effSmokeSmoke(float* p, float* r, float v, float s, int n);
ccEffect* effAbilityUp(ccChar* tp, int ab);
ccEffect* effAbilityDown(ccChar* tp, int ab);
void effSkillBreakSE(float* pos, int attr);
ccEffect* effSBLockon(float* p);
ccEffect* effTCDrillMissile(float* p, float* c, int size);
int effCheckAttributeGuardEntry(ccChar* tp);
int effAddAttributeGuardEntry(ccChar* tp);
ccEffect* effHealSkill(ccChar* target, int id);
ccEffect* effAfterDrain(ccChar* target, int size);
ccEffect* effSmokeRock(float* p, float* r, float v, int, int n, int c);
ccEffect* effLevelUp(ccChar* t);
ccEffect* effWarpTransfer(ccChar* t);
void Footstep(ccSpcChar& actor, unsigned int sound);
int Foot_Smoke(float* position, float angle, float speed, float* velocity, int life);
int ccEffPawSmoke(ccChar* tp, float speed);
ccEffect* effProtect(ccChar* target, int sw, int size);
int effFountain(float* p, int* sw);
int effBossRoomEntrance(float* p, int* sw);
int effDungeonEntrance(float* p, int* sw, int col);
ccEffect* effEvolvePG(ccChar* tp);
int effGrowPG(ccChar* tp);
ccEffect* effPhysicalSkillHitShockWave(float* p, int atr);
ccEffect* effRadiateSomething(float* p, float* r, float v, int atr, int n);

extern ccLayer* effSBL;
extern int tableAbilityDownS1[7];
extern int tableAbilityDownS2[7];
extern int tableAbilityUpS1[7];
extern int tableAbilityUpS2[7];

void ccThEffectDelete(void*);
void ccThEffectStrDelete(void*);
int checkEffAbilityColor(int ab);
ccEffect* effBoneFragment(float* p, float* d, float v, float r, int n, int c);
ccEffect* effDarkSmoke(float* p, float* r, float v, int n);
int effDelAttributeGuardEntry(ccChar* tp);
ccEffect* effDrain(ccChar* ap, ccChar* bp, int type, int num);
ccEffect* effEggshellFragment(float* p, float* d, float v, float r, int n, int c);
ccEffect* effHugeFlareRing(float* pos, int col);
ccEffect* effPotFragment(float* p, float* d, float v, float r, int n, int c);
ccEffect* effSBLockonMark(float* p);
ccEffect* effSBStackNum(float* p);
void effSkillChargeObj(ccChar* tp, float* cp, float r, int atr, int* sw, int wait);
ccEffect* effSkillExecCircle(ccChar* tp, float* ofst, int atr, int flag);
ccEffect* effSkillExecRing(ccChar* tp, float* ofst, int atr, int flag);
ccEffect* effSkillExecSummonsCircle(ccChar* tp, float* ofst, int atr, int flag);
void effSkillTornadeObjPos(float* tpos, float* offset, float* v, int atr);
ccEffect* effSmmonsFragment(float* p, float* r, float v, int num, int atr);
ccEffect* effStackRangeRing(float* pos, int range);
ccEffect* effSummonsShockWave(float* p, int atr, int lvl);
ccEffect* effTransferRing(ccChar* t, float offZ);
ccEffect* effWoodFragment(float* p, float* d, float v, float r, int n, int c);

ccEffect* effDrainCtrl(ccChar*, ccChar*, int, int, int);

ccEffect* effSkillStart(ccChar* tp, int id, int item, int sw);
ccEffect* effSkillStart(ccChar* tp, ccSkillParam* skp, int item, int sw);
ccEffect* effSkillStartEffect(ccChar* tp, int atr, int sw);
ccEffect* effSkillTornadeRingsPos(float* tpos, int atr, int level);
void effSkillTornadeObjectPos(float* tpos, float* v, int atr, int level);
void effSkillTornadeObjectPos(float* tpos, float* offset, float* v, int atr, int level);
void effSkillTornadeThunderPos(float* tpos, int level);
void effSkillTornadeThunderPos(float* tpos, float* offset, int level);

#endif
