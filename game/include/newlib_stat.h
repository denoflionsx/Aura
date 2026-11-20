#ifndef NEWLIB_STAT_H
#define NEWLIB_STAT_H

#include "types.h"

struct _reent;

// Newlib non-SVR4 layout; EE long and time_t are 64-bit
struct stat {
    /* 0x00 */ short st_dev;
    /* 0x02 */ unsigned short st_ino;
    /* 0x04 */ unsigned int st_mode;
    /* 0x08 */ unsigned short st_nlink;
    /* 0x0A */ unsigned short st_uid;
    /* 0x0C */ unsigned short st_gid;
    /* 0x0E */ short st_rdev;
    /* 0x10 */ slong st_size;
    /* 0x18 */ slong st_atime;
    /* 0x20 */ slong st_spare1;
    /* 0x28 */ slong st_mtime;
    /* 0x30 */ slong st_spare2;
    /* 0x38 */ slong st_ctime;
    /* 0x40 */ slong st_spare3;
    /* 0x48 */ slong st_blksize;
    /* 0x50 */ slong st_blocks;
    /* 0x58 */ slong st_spare4[2];
}; /* size 0x68 */

#define S_IFMT 0170000
#define S_IFCHR 0020000
#define S_IFREG 0100000

int _fstat_r(struct _reent* ptr, int fd, struct stat* pstat);
int isatty(int fd);

#endif
