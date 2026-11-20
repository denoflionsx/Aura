#ifndef MATH_H
#define MATH_H

#ifdef __cplusplus
extern "C" {
#endif
double fabs(double x);
double copysign(double x, double y);
float copysignf(float x, float y);
int isnan(double x);
int isinf(double x);
double sqrt(double x);
double atan2(double y, double x);
double fmod(double x, double y);
float atan2f(float y, float x);
double cos(double x);
double sin(double x);
float sinf(float x);
float sqrtf(float x);
float cosf(float x);
float tanf(float x);
float acosf(float x);
float asinf(float x);
float scalbnf(float x, int n);
float fmodf(float x, float y);
float floorf(float x);
float modff(float x, float* iptr);
#ifdef __cplusplus
}
#endif

#endif
