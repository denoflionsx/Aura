#ifndef SKILL_H
#define SKILL_H

class ccSkill;

class ccSkillParam;

class ccChar;

int ccSkillCheck(ccChar* cp);

void ccItemSkillRequest(ccChar* cp, ccChar* tp, int id, int anm);

int ccSkillCostConsume(ccChar* cp, ccSkillParam* param);
int ccSkillRecoveryCheck(int sid);
void ccSkillRequest(ccChar* cp, ccChar* tp, int id);
void ccItemSkillCompel(ccChar* cp, ccChar* tp, int id, int anm);
void ccItemSkillRequestParam(ccChar* cp, ccChar* tp, int id, int param, int anm);
void ccSkillRequestParam(ccChar* cp, ccChar* tp, int id, int param);
int ccSkillCheckTypeAttribute(int type);
int ccGetArmsEffectAttribute(int a);
int ccCheckTargetConditionBySkill(ccChar* tp, int sid);

int _ccSkillCheckType(int);
void _ccSkillModifyCondition(ccChar*, ccChar*, int);
void ccThSkill(void*);
void ccThSkillDelete(void*);

int ccSkillCostCheck(ccChar* cp, int id);
int ccSkillCostCheck(ccChar* cp, ccSkillParam* param);
int ccSkillMaxCostCheck(ccChar* cp, int id);
int ccSkillMaxCostCheck(ccChar* cp, ccSkillParam* param);
int ccSkillAttributeCheck(int id);
int ccSkillAttributeCheck(ccSkillParam* param);
int ccSkillRangeCheck(int id, float dist);
int ccSkillRangeCheck(ccSkillParam* param, float dist);
ccSkill* _ccSkillRequest(ccChar* cp, ccChar* tp, int id, int type);
void ccSkillCheckNote(ccAnmNote* note);
int ccSkillCheckType(int id);
int ccSkillCheckType(ccSkillParam* param);
int ccSkillDamage(ccChar* attacker, ccChar* target, ccSkillParam* skillParam, int skillID);
int ccSkillDamage(ccChar* attacker, ccChar* target, short& acFlag, int skillID);
int ccSkillDamage(ccChar* attacker, ccChar* target, ccSkillParam* skillParam, short& acFlag, int sid);
int ccSkillDamage(ccChar* attacker, float* tPos, int tType, ccSkillParam* skillParam, int sid);
int ccSkillDamage2(ccChar* attacker, ccChar* target, float* tPos, int tType, ccSkillParam* skillParam, short& acFlag, int sid);
int ccSkillRecovery(ccChar* creator, ccChar* target, int id, int param);
int ccSkillRecovery(ccChar* creator, float* tPos, int id, int param);
int ccSkillHold(ccChar* attacker, ccChar* target, int skillID);
int ccSkillHold(ccChar* attacker, ccChar* target, ccSkillParam* skillParam);
int ccSkillHold(ccChar* caster, float* tPos, int tType, int skillID);
int ccSkillHold(ccChar* caster, float* tPos, int tType, ccSkillParam* skillParam);
int ccSkillModifyCondition(ccChar* caster, ccChar* target, int skillID, int item, int successFlag);
int ccSkillModifyCondition(ccChar* caster, float* tPos, int tType, int skillID, int item, int successFlag);

#endif
