#include <iterator>
#include "source/bbsmsg.h"

#include "source/bbsmsg_text.inc"

extern int ccGetBbsThreadCountP();

int ccGetBbsThreadCount(bool parody)
{
    return parody ? ccGetBbsThreadCountP() : static_cast<int>(std::size(bbsThreadTbl));
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/bbsmsg_registry.inc" // (the asset overlay's text patching)
#endif
