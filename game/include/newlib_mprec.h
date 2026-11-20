#ifndef NEWLIB_MPREC_H
#define NEWLIB_MPREC_H

/****************************************************************
 *
 * The author of this software is David M. Gay.
 *
 * Copyright (c) 1991 by AT&T.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose without fee is hereby granted, provided that this entire notice
 * is included in all copies of any software which is or includes a copy
 * or modification of this software and in all copies of the supporting
 * documentation for such software.
 *
 * THIS SOFTWARE IS BEING PROVIDED "AS IS", WITHOUT ANY EXPRESS OR IMPLIED
 * WARRANTY.  IN PARTICULAR, NEITHER THE AUTHOR NOR AT&T MAKES ANY
 * REPRESENTATION OR WARRANTY OF ANY KIND CONCERNING THE MERCHANTABILITY
 * OF THIS SOFTWARE OR ITS FITNESS FOR ANY PARTICULAR PURPOSE.
 *
 ***************************************************************/

#include "newlib_reent.h"
#include "string.h"

typedef int __Long;
typedef unsigned int __uint32_t;
typedef struct _Bigint _Bigint;

union double_union {
    double d;
    __uint32_t i[2];
};

#define word0(x) (x.i[1])
#define word1(x) (x.i[0])
#define Storeinc(a, b, c) (((unsigned short*)a)[1] = (unsigned short)b, ((unsigned short*)a)[0] = (unsigned short)c, a++)
#define Sign_Extend(a, b)
#define Exp_shift 20
#define Exp_msk1 ((__uint32_t)0x100000L)
#define Exp_mask ((__uint32_t)0x7ff00000L)
#define P 53
#define Bias 1023
#define Exp_1 ((__uint32_t)0x3ff00000L)
#define Ebits 11
#define Frac_mask ((__uint32_t)0xfffffL)
#define _CONST const
#define Bcopy(x, y) memcpy((char*)&x->_sign, (char*)&y->_sign, y->_wds * sizeof(__Long) + 2 * sizeof(int))

#define Balloc _Balloc
#define Bfree _Bfree
#define multadd _multadd
#define s2b _s2b
#define lo0bits _lo0bits
#define hi0bits _hi0bits
#define i2b _i2b
#define mult _multiply
#define pow5mult _pow5mult
#define lshift _lshift
#define cmp __mcmp
#define diff __mdiff
#define ulp _ulp
#define b2d _b2d
#define d2b _d2b
#define ratio _ratio
#define tens __mprec_tens
#define bigtens __mprec_bigtens
#define tinytens __mprec_tinytens

void* _calloc_r(struct _reent*, unsigned int, unsigned int);
_Bigint* _Balloc(struct _reent*, int);
void _Bfree(struct _reent*, _Bigint*);
_Bigint* _multadd(struct _reent*, _Bigint*, int, int);
_Bigint* _s2b(struct _reent*, const char*, int, int, __ULong);
int _hi0bits(__ULong);
int _lo0bits(__ULong*);
_Bigint* _i2b(struct _reent*, int);
_Bigint* _multiply(struct _reent*, _Bigint*, _Bigint*);
_Bigint* _pow5mult(struct _reent*, _Bigint*, int);
_Bigint* _lshift(struct _reent*, _Bigint*, int);
int __mcmp(_Bigint*, _Bigint*);
_Bigint* __mdiff(struct _reent*, _Bigint*, _Bigint*);
double _ulp(double);
double _b2d(_Bigint*, int*);
_Bigint* _d2b(struct _reent*, double, int*, int*);
double _ratio(_Bigint*, _Bigint*);
double _mprec_log10(int);

extern const double __mprec_tens[25], __mprec_bigtens[5], __mprec_tinytens[5];

#endif
