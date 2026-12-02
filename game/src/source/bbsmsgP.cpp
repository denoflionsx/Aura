#include <iterator>
#include "source/bbsmsg.h"

#include "source/bbsmsgP_text.inc"

int ccGetBbsThreadCountP()
{
    return static_cast<int>(std::size(bbsThreadTblP));
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/bbsmsgP_registry.inc" // (the asset overlay's text patching)
#endif
