#ifndef NEWLIB_MALLOC_H
#define NEWLIB_MALLOC_H

#include "string.h"

// Doug Lea's public-domain malloc 2.6.4

typedef unsigned int INTERNAL_SIZE_T;

struct malloc_chunk {
    /* 0x00 */ INTERNAL_SIZE_T prev_size;
    /* 0x04 */ INTERNAL_SIZE_T size;
    /* 0x08 */ struct malloc_chunk* fd;
    /* 0x0C */ struct malloc_chunk* bk;
}; /* size 0x10 */

#define SIZE_SZ (sizeof(INTERNAL_SIZE_T))
#define SIZE_BITS 3U
#define mem2chunk(mem) ((struct malloc_chunk*)((char*)(mem) - 2 * SIZE_SZ))
#define chunksize(p) ((p)->size & ~SIZE_BITS)

#define MALLOC_ZERO(charp, nbytes)                                                                                                                                       \
    do {                                                                                                                                                                 \
        INTERNAL_SIZE_T mzsz = (nbytes);                                                                                                                                 \
        if (mzsz <= 9 * sizeof(mzsz)) {                                                                                                                                  \
            INTERNAL_SIZE_T* mz = (INTERNAL_SIZE_T*)(charp);                                                                                                             \
            if (mzsz >= 5 * sizeof(mzsz)) {                                                                                                                              \
                *mz++ = 0;                                                                                                                                               \
                *mz++ = 0;                                                                                                                                               \
                if (mzsz >= 7 * sizeof(mzsz)) {                                                                                                                          \
                    *mz++ = 0;                                                                                                                                           \
                    *mz++ = 0;                                                                                                                                           \
                    if (mzsz >= 9 * sizeof(mzsz)) {                                                                                                                      \
                        *mz++ = 0;                                                                                                                                       \
                        *mz++ = 0;                                                                                                                                       \
                    }                                                                                                                                                    \
                }                                                                                                                                                        \
            }                                                                                                                                                            \
            *mz++ = 0;                                                                                                                                                   \
            *mz++ = 0;                                                                                                                                                   \
            *mz = 0;                                                                                                                                                     \
        }                                                                                                                                                                \
        else {                                                                                                                                                           \
            memset((charp), 0, mzsz);                                                                                                                                    \
        }                                                                                                                                                                \
    } while (0)

struct _reent;
void* _malloc_r(struct _reent* ptr, unsigned int size);

#endif
