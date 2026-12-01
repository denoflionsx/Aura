#ifndef CCHALT_H
#define CCHALT_H

#include "types.h"

inline void __I_nop()
{
    __asm__ volatile("nop");
}

// Halts with a null store
inline void ccHalt()
{
    *reinterpret_cast<volatile s32*>(0) = 0;
    __I_nop();
}

#define CC_HALT() ccHalt();

#endif
