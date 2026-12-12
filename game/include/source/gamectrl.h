#ifndef GAMECTRL_H
#define GAMECTRL_H

class ccDamUprStr;

class ccChar;

unsigned char ccCheckTarget(ccChar* cmnd);
void ccEntryCmnd(ccChar* cmnd);
void ccDeleteCmnd(ccChar* cmnd);
void ccChangeCmndTarget(ccChar* cmnd);
int ccCalcTagPosChar(ccChar* cmnd, sceVu0IVECTOR& hv, float* ofs, int fl);

ccChar* ccCheckTargetTypeId(int type, int id);
ccChar* ccSearchNearPerson(ccChar* ch, int type, int dcon, float lim);
int ccCalcTagPos(sceVu0FVECTOR& pos, sceVu0IVECTOR& hv, float* ofs);
void ccEntryRecoveryReq(ccChar* c, int r);
void ccCtrlFlyFont(int t);
ccDamUprStr* ccEntryFlyFontNewMiss(float*, ccChar* ch);
ccDamUprStr* ccEntryFlyFontNewExp(int col, int exp, float*, ccChar* ch);
ccDamUprStr* ccEntryFlyFontNewLevelDown(int col, float*, ccChar* ch);
ccDamUprStr* ccEntryFlyFontNew(int col, int num, float*, ccChar* ch, float sx = 1.0f, float sy = 1.0f);
void ccEntryFlyFontNum(int col, int num, float* pos, float x, float y, int xofs);

extern ccChar* cmndEneRoot;
extern ccChar* cmndPcRoot;
extern ccChar* cmndSortRoot;
extern ccChar* cmndTarget;
extern int cmndTargetFix;
extern int compulsionGameOver;

extern ccChar* cmndObjRoot;
extern ccChar* cmndTargetPrev;
extern int menuClrWait;

void ccCtrlRecoveryReq();
void ccReleaseGcmnHeap();
void ccInitFlyFont();
void ccInitRecoveryReq();

void ccThGameCtrl(ccTscb* tsm);

#endif
