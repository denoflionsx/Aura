#ifndef SYSAXIS_H
#define SYSAXIS_H

int EigenVector(float* t, float* v0, float (*m)[4]);
void EigenVec2Mat(float (*smat)[4], float* ev, float* t);
void m2a(float* a, float (*m)[4]);
void a2m(float (*m)[4], float* a);

#endif
