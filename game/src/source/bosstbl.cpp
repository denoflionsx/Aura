#include <iterator>
#include "source/bosstbl.h"

#include "source/bosstbl_text.inc"

int ccGetBossCount()
{
    return static_cast<int>(std::size(bossTbl));
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/bosstbl_registry.inc" // (the asset overlay's text patching)
#endif
