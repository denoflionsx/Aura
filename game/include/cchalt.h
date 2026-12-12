#ifndef CCHALT_H
#define CCHALT_H

#include "types.h"

[[noreturn]] inline void ccHalt()
{
    __builtin_trap();
}

#define CC_HALT() ccHalt();

#endif
