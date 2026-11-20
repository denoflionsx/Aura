#ifndef CALC_H
#define CALC_H

float DEG2RAD(short d);
short RAD2DEG(float r);
void ccInitRand();
int ccRand();
float ccRandF();
float ccRandF(float sc);
float ccRandF(float sc, float abs);
signed short ccRandS();
float ccGetDirc0(float* pos0, float* pos1);
float ccGetDirc(float* pos0, float* pos1);
float ccGetDist(float* pos0, float* pos1);
float ccGetDist3D(float* pos0, float* pos1);
signed short ccGetDircChg(short nd, short td, int param);
float ccGetDircChgF(float nd, float td, int param);
void ccSetDirc(float* ndp, float td, int param);
void ccSetRadDisperse(float* nrp, float dsp);
void ccSetDist(float* ndp, float td, float param);
void ccSetRad(float* ndp, float td, float param);
float ccGetDircPL(float* pos);
int ccCheckCameraDeg(float* pos, short pdeg);
float ccGetCameraTransparency(float* pos, float lw, float lh, float farDist, float farTrans);
float ccGetCameraTransparency(float* pos, float lw, float lh, float farDist, float farTrans, int& near);

#endif
