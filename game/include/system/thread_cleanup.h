#ifndef THREAD_CLEANUP_H
#define THREAD_CLEANUP_H

#include "system/thread.h"

// The original header name for these setters is unknown.
static inline void SetDeleteFunc(ccTscb* t, void (*f)(void*), void* p)
{
    t->func = f;
    t->tmng = p;
}

static inline void SetInstantFunc(ccTscb* t, void (*f)(void*), void* p)
{
    t->funcI = f;
    t->tmngI = p;
}

#endif
