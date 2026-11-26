#ifndef HIT_H
#define HIT_H

void initHitCheck();
float ccLandHitCheck(float* pos, unsigned int mask);
unsigned int checkHitResultAttlibute();
float ccLandHitCheck2(float* pos, float offsetZ, unsigned int mask);

#endif
