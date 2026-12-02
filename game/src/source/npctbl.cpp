#include <iterator>
#include "source/npcmsg.h"
#include "source/enetable.h"

#include "source/npctbl_text.inc"

int ccGetNpcCount()
{
    return static_cast<int>(std::size(npcTbl));
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/npctbl_registry.inc" // (the asset overlay's text patching)
#endif
