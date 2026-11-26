#ifndef NEWLIB_REENT_H
#define NEWLIB_REENT_H

#include "types.h"

#define __SLBF 0x0001
#define __SNBF 0x0002
#define __SRD 0x0004
#define __SWR 0x0008
#define __SRW 0x0010
#define __SEOF 0x0020
#define __SERR 0x0040
#define __SMBF 0x0080
#define __SAPP 0x0100
#define __SSTR 0x0200
#define __SOPT 0x0400
#define __SNPT 0x0800
#define __SOFF 0x1000

struct __sFILE;
typedef unsigned int __ULong;

struct _Bigint {
    struct _Bigint* _next;
    int _k, _maxwds, _sign, _wds;
    __ULong _x[1];
}; /* size 0x18 */
struct _reent;

#define _ATEXIT_SIZE 32
#define _N_LISTS 30

struct _glue {
    struct _glue* _next;
    int _niobs;
    struct __sFILE* _iobs;
}; /* size 0xC */

struct _atexit {
    struct _atexit* _next;
    int _ind;
    void (*_fns[_ATEXIT_SIZE])(void);
}; /* size 0x88 */

struct __sbuf {
    unsigned char* _base;
    int _size;
};

struct __sFILE {
    /* 0x00 */ unsigned char* _p;
    /* 0x04 */ int _r;
    /* 0x08 */ int _w;
    /* 0x0C */ short _flags;
    /* 0x0E */ short _file;
    /* 0x10 */ struct __sbuf _bf;
    /* 0x18 */ int _lbfsize;
    /* 0x1C */ void* _cookie;
    /* 0x20 */ int (*_read)(void* cookie, char* buf, int n);
    /* 0x24 */ int (*_write)(void* cookie, const char* buf, int n);
    /* 0x28 */ slong (*_seek)(void* cookie, slong offset, int whence);
    /* 0x2C */ int (*_close)(void* cookie);
    /* 0x30 */ struct __sbuf _ub;
    /* 0x38 */ unsigned char* _up;
    /* 0x3C */ int _ur;
    /* 0x40 */ unsigned char _ubuf[3];
    /* 0x43 */ unsigned char _nbuf[1];
    /* 0x44 */ struct __sbuf _lb;
    /* 0x4C */ int _blksize;
    /* 0x50 */ int _offset;
    /* 0x54 */ struct _reent* _data;
}; /* size 0x58 */

struct tm {
    int tm_sec;
    int tm_min;
    int tm_hour;
    int tm_mday;
    int tm_mon;
    int tm_year;
    int tm_wday;
    int tm_yday;
    int tm_isdst;
};

struct _reent {
    /* 0x00 */ int _errno;
    /* 0x04 */ struct __sFILE* _stdin;
    /* 0x08 */ struct __sFILE* _stdout;
    /* 0x0C */ struct __sFILE* _stderr;
    /* 0x10 */ int _inc;
    /* 0x14 */ char _emergency[25];
    /* 0x30 */ int _current_category;
    /* 0x34 */ const char* _current_locale;
    /* 0x38 */ int __sdidinit;
    /* 0x3C */ void (*__cleanup)(struct _reent*);
    /* 0x40 */ struct _Bigint* _result;
    /* 0x44 */ int _result_k;
    /* 0x48 */ struct _Bigint* _p5s;
    /* 0x4C */ struct _Bigint** _freelist;
    /* 0x50 */ int _cvtlen;
    /* 0x54 */ char* _cvtbuf;
    /* 0x58 */ union {
        struct {
#ifdef NEWLIB_1_8
            unsigned int _rand_next;
#else
            unsigned int _unused_rand;
#endif
            char* _strtok_last;
            char _asctime_buf[26];
            struct tm _localtime_buf;
            int _gamma_signgam;
#ifndef NEWLIB_1_8
            /* 0x50 */ unsigned long long _rand_next;
#endif
        } _reent;
        struct {
            unsigned char* _nextf[_N_LISTS];
            unsigned int _nmalloc[_N_LISTS];
        } _unused;
    } _new;
    /* 0x148 */ struct _atexit* _atexit;
    /* 0x14C */ struct _atexit _atexit0;
    /* 0x1D4 */ void (**_sig_func)(int);
    /* 0x1D8 */ struct _glue __sglue;
    /* 0x1E4 */ struct __sFILE __sf[3];
}; /* size 0x2F0, 0x2EC in newlib 1.8 */

// Standard streams point into the structure; rand's seed starts at 1
#define _REENT_INIT(var)                                                                                                                                                 \
    {                                                                                                                                                                    \
        0, &var.__sf[0], &var.__sf[1], &var.__sf[2], 0, "", 0, "C", 0, 0, 0, 0, 0, 0, 0, 0,                                                                              \
        { { 0, 0, "", { 0, 0, 0, 0, 0, 0, 0, 0 }, 0, 1 } }                                                                                                               \
    }

#ifdef __cplusplus
// In .data, not small data
extern "C" struct _reent* _impure_ptr __attribute__((section(".data")));
#else
extern struct _reent* _impure_ptr;
#endif

#define _REENT _impure_ptr

#endif
