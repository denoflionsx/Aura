/*
 * Copyright (c) 1990 The Regents of the University of California.
 * All rights reserved. See licenses/BSD-UC-1990.txt.
 */
#ifndef NEWLIB_STDIO_H
#define NEWLIB_STDIO_H

#include "types.h"

#include "newlib_reent.h"

void __sinit(struct _reent* ptr);
struct _glue* __sfmoreglue(struct _reent* ptr, int n);
struct __sFILE* __sfp(struct _reent* ptr);
void _cleanup_r(struct _reent* ptr);
void _cleanup(void);
int __sread(void* cookie, char* buf, int n);
int __swrite(void* cookie, const char* buf, int n);
slong __sseek(void* cookie, slong offset, int whence);
int __sclose(void* cookie);
void __smakebuf(struct __sFILE* fp);
int __swsetup(struct __sFILE* fp);
void _free_r(struct _reent* ptr, void* p);
int _fwalk(struct _reent* ptr, int (*callback)(struct __sFILE* fp));

#define CHECK_INIT(fp)                                                                                                                                                   \
    do {                                                                                                                                                                 \
        if ((fp)->_data == 0) {                                                                                                                                          \
            (fp)->_data = _REENT;                                                                                                                                        \
        }                                                                                                                                                                \
        if (!(fp)->_data->__sdidinit) {                                                                                                                                  \
            __sinit((fp)->_data);                                                                                                                                        \
        }                                                                                                                                                                \
    } while (0)

#define HASUB(fp) ((fp)->_ub._base != 0)
#define FREEUB(fp)                                                                                                                                                       \
    {                                                                                                                                                                    \
        if ((fp)->_ub._base != (fp)->_ubuf) {                                                                                                                            \
            _free_r((fp)->_data, (char*)(fp)->_ub._base);                                                                                                                \
        }                                                                                                                                                                \
        (fp)->_ub._base = 0;                                                                                                                                             \
    }

#endif
