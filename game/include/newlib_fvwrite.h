/*
 * Copyright (c) 1990 The Regents of the University of California.
 * All rights reserved. See licenses/BSD-UC-1990.txt.
 */
#ifndef NEWLIB_FVWRITE_H
#define NEWLIB_FVWRITE_H

#include "newlib_reent.h"

struct __siov {
    /* 0x00 */ const void* iov_base;
    /* 0x04 */ unsigned int iov_len;
}; /* size 0x8 */

struct __suio {
    /* 0x00 */ struct __siov* uio_iov;
    /* 0x04 */ int uio_iovcnt;
    /* 0x08 */ int uio_resid;
}; /* size 0xC */

int __sfvwrite(struct __sFILE* fp, struct __suio* uio);

#endif
