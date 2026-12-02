#include <iterator>
#include "source/enetable.h"

#include "source/gimtbl_text.inc"

int ccGetGimmickCount()
{
    return static_cast<int>(std::size(gimmickTbl));
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/gimtbl_registry.inc" // (the asset overlay's text patching)
#endif
