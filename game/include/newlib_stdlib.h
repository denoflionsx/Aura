#ifndef NEWLIB_STDLIB_H
#define NEWLIB_STDLIB_H

#include "stdlib.h"
#include "newlib_reent.h"

typedef struct {
    int quot;
    int rem;
} div_t;

typedef struct {
    long quot;
    long rem;
} ldiv_t;

#ifdef __cplusplus
extern "C" {
#endif

div_t div(int numer, int denom);
ldiv_t ldiv(long numer, long denom);
void* _malloc_r(struct _reent* ptr, unsigned int size);
void _free_r(struct _reent* ptr, void* mem);

#ifdef __cplusplus
}
#endif

#endif
