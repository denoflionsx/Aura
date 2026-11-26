#ifndef LIBGCC_DIV_H
#define LIBGCC_DIV_H

/* Copyright (C) 1989, 92-98, 1999 Free Software Foundation, Inc.

This file is part of GNU CC.

GNU CC is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2, or (at your option)
any later version.

GNU CC is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with GNU CC; see the file COPYING.  If not, write to
the Free Software Foundation, 59 Temple Place - Suite 330,
Boston, MA 02111-1307, USA.  */

/* As a special exception, if you link this library with other files,
   some of which are compiled with GCC, to produce an executable,
   this library does not by itself cause the resulting executable
   to be covered by the GNU General Public License.
   This exception does not however invalidate any other reasons why
   the executable file might be covered by the GNU General Public License.  */

/* longlong.h -- definitions for mixed size 32/64 bit arithmetic.
   Copyright (C) 1991, 92, 94, 95, 96, 1997, 1998 Free Software Foundation, Inc.

   This definition file is free software; you can redistribute it
   and/or modify it under the terms of the GNU General Public
   License as published by the Free Software Foundation; either
   version 2, or (at your option) any later version.

   This definition file is distributed in the hope that it will be
   useful, but WITHOUT ANY WARRANTY; without even the implied
   warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
   See the GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place - Suite 330,
   Boston, MA 02111-1307, USA.  */

typedef unsigned char UQItype;
typedef int SItype;
typedef unsigned int USItype;
typedef long long DItype;
typedef unsigned long long UDItype;
struct DIstruct {
    SItype low, high;
};
typedef union {
    struct DIstruct s;
    DItype ll;
} DIunion;
#define SI_TYPE_SIZE 32
#define __BITS4 (SI_TYPE_SIZE / 4)
#define __ll_B ((USItype)1 << (SI_TYPE_SIZE / 2))
#define __ll_lowpart(t) ((USItype)(t) % __ll_B)
#define __ll_highpart(t) ((USItype)(t) / __ll_B)

// GCC 2 has LO/HI constraints; later GCCs widen in C (longlong.h)
#if !defined(__clang__) && __GNUC__ < 3
#define umul_ppmm(w1, w0, u, v) __asm__("multu %2,%3" : "=l"((USItype)(w0)), "=h"((USItype)(w1)) : "d"((USItype)(u)), "d"((USItype)(v)))
#else
#define umul_ppmm(w1, w0, u, v)                                                                                                                                          \
    do {                                                                                                                                                                 \
        UDItype __x = (UDItype)(USItype)(u) * (USItype)(v);                                                                                                              \
        (w1) = (USItype)(__x >> 32);                                                                                                                                     \
        (w0) = (USItype)__x;                                                                                                                                             \
    } while (0)
#endif
#define __udiv_qrnnd_c(q, r, n1, n0, d)                                                                                                                                  \
    do {                                                                                                                                                                 \
        USItype __d1, __d0, __q1, __q0;                                                                                                                                  \
        USItype __r1, __r0, __m;                                                                                                                                         \
        __d1 = __ll_highpart(d);                                                                                                                                         \
        __d0 = __ll_lowpart(d);                                                                                                                                          \
                                                                                                                                                                         \
        __r1 = (n1) % __d1;                                                                                                                                              \
        __q1 = (n1) / __d1;                                                                                                                                              \
        __m = (USItype)__q1 * __d0;                                                                                                                                      \
        __r1 = __r1 * __ll_B | __ll_highpart(n0);                                                                                                                        \
        if (__r1 < __m) {                                                                                                                                                \
            __q1--, __r1 += (d);                                                                                                                                         \
            if (__r1 >= (d)) {                                                                                                                                           \
                if (__r1 < __m) {                                                                                                                                        \
                    __q1--, __r1 += (d);                                                                                                                                 \
                }                                                                                                                                                        \
            }                                                                                                                                                            \
        }                                                                                                                                                                \
        __r1 -= __m;                                                                                                                                                     \
                                                                                                                                                                         \
        __r0 = __r1 % __d1;                                                                                                                                              \
        __q0 = __r1 / __d1;                                                                                                                                              \
        __m = (USItype)__q0 * __d0;                                                                                                                                      \
        __r0 = __r0 * __ll_B | __ll_lowpart(n0);                                                                                                                         \
        if (__r0 < __m) {                                                                                                                                                \
            __q0--, __r0 += (d);                                                                                                                                         \
            if (__r0 >= (d)) {                                                                                                                                           \
                if (__r0 < __m) {                                                                                                                                        \
                    __q0--, __r0 += (d);                                                                                                                                 \
                }                                                                                                                                                        \
            }                                                                                                                                                            \
        }                                                                                                                                                                \
        __r0 -= __m;                                                                                                                                                     \
                                                                                                                                                                         \
        (q) = (USItype)__q1 * __ll_B | __q0;                                                                                                                             \
        (r) = __r0;                                                                                                                                                      \
    } while (0)
#define count_leading_zeros(count, x)                                                                                                                                    \
    do {                                                                                                                                                                 \
        USItype __xr = (x);                                                                                                                                              \
        USItype __a;                                                                                                                                                     \
                                                                                                                                                                         \
        if (SI_TYPE_SIZE <= 32) {                                                                                                                                        \
            __a =                                                                                                                                                        \
                __xr < ((USItype)1 << 2 * __BITS4) ? (__xr < ((USItype)1 << __BITS4) ? 0 : __BITS4) : (__xr < ((USItype)1 << 3 * __BITS4) ? 2 * __BITS4 : 3 * __BITS4);  \
        }                                                                                                                                                                \
        else {                                                                                                                                                           \
            for (__a = SI_TYPE_SIZE - 8; __a > 0; __a -= 8) {                                                                                                            \
                if (((__xr >> __a) & 0xff) != 0) {                                                                                                                       \
                    break;                                                                                                                                               \
                }                                                                                                                                                        \
            }                                                                                                                                                            \
        }                                                                                                                                                                \
                                                                                                                                                                         \
        (count) = SI_TYPE_SIZE - (__clz_tab[__xr >> __a] + __a);                                                                                                         \
    } while (0)
#define sub_ddmmss(sh, sl, ah, al, bh, bl)                                                                                                                               \
    do {                                                                                                                                                                 \
        USItype __x;                                                                                                                                                     \
        __x = (al) - (bl);                                                                                                                                               \
        (sh) = (ah) - (bh) - (__x > (al));                                                                                                                               \
        (sl) = __x;                                                                                                                                                      \
    } while (0)
#define udiv_qrnnd __udiv_qrnnd_c
#define UDIV_NEEDS_NORMALIZATION 1

#if defined(L_moddi3) || defined(L_divdi3)
typedef int word_type __attribute__((mode(__word__)));

static inline DItype __negdi2(DItype u)
{
    DIunion w;
    DIunion uu;

    uu.ll = u;
    w.s.low = -uu.s.low;
    w.s.high = -uu.s.high - ((USItype)w.s.low > 0);
    return w.ll;
}
#endif

static const UQItype __clz_tab[] = {
    0, 1, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
};

static inline UDItype __udivmoddi4(UDItype n, UDItype d, UDItype* rp)
{
    DIunion ww;
    DIunion nn, dd;
    DIunion rr;
    USItype d0, d1, n0, n1, n2;
    USItype q0, q1;
    USItype b, bm;

    nn.ll = n;
    dd.ll = d;

    d0 = dd.s.low;
    d1 = dd.s.high;
    n0 = nn.s.low;
    n1 = nn.s.high;

    if (d1 == 0) {
        if (d0 > n1) {
            count_leading_zeros(bm, d0);

            if (bm != 0) {
                d0 = d0 << bm;
                n1 = (n1 << bm) | (n0 >> (SI_TYPE_SIZE - bm));
                n0 = n0 << bm;
            }

            udiv_qrnnd(q0, n0, n1, n0, d0);
            q1 = 0;
        }
        else {
            if (d0 == 0) {
                // Deliberate divide-by-zero trap
                d0 = 1 / d0;
            }

            count_leading_zeros(bm, d0);

            if (bm == 0) {
                n1 -= d0;
                q1 = 1;
            }
            else {
                b = SI_TYPE_SIZE - bm;

                d0 = d0 << bm;
                n2 = n1 >> b;
                n1 = (n1 << bm) | (n0 >> b);
                n0 = n0 << bm;

                udiv_qrnnd(q1, n1, n2, n1, d0);
            }

            udiv_qrnnd(q0, n0, n1, n0, d0);
        }

        if (rp != 0) {
            rr.s.low = n0 >> bm;
            rr.s.high = 0;
            *rp = rr.ll;
        }
    }
    else {
        if (d1 > n1) {
            q0 = 0;
            q1 = 0;

            if (rp != 0) {
                rr.s.low = n0;
                rr.s.high = n1;
                *rp = rr.ll;
            }
        }
        else {
            count_leading_zeros(bm, d1);
            if (bm == 0) {
                if (n1 > d1 || n0 >= d0) {
                    q0 = 1;
                    sub_ddmmss(n1, n0, n1, n0, d1, d0);
                }
                else {
                    q0 = 0;
                }

                q1 = 0;

                if (rp != 0) {
                    rr.s.low = n0;
                    rr.s.high = n1;
                    *rp = rr.ll;
                }
            }
            else {
                USItype m1, m0;

                b = SI_TYPE_SIZE - bm;

                d1 = (d1 << bm) | (d0 >> b);
                d0 = d0 << bm;
                n2 = n1 >> b;
                n1 = (n1 << bm) | (n0 >> b);
                n0 = n0 << bm;

                udiv_qrnnd(q0, n1, n2, n1, d1);
                umul_ppmm(m1, m0, q0, d0);

                if (m1 > n1 || (m1 == n1 && m0 > n0)) {
                    q0--;
                    sub_ddmmss(m1, m0, m1, m0, d1, d0);
                }

                q1 = 0;

                if (rp != 0) {
                    sub_ddmmss(n1, n0, n1, n0, m1, m0);
                    rr.s.low = (n1 << b) | (n0 >> bm);
                    rr.s.high = n1 >> bm;
                    *rp = rr.ll;
                }
            }
        }
    }

    ww.s.low = q0;
    ww.s.high = q1;
    return ww.ll;
}

#endif
