#include <iterator>
#include "source/skilltbl.h"

#include "source/skilltbl_text.inc"

int ccGetSkillCount()
{
    return static_cast<int>(std::size(skillTbl));
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/skilltbl_registry.inc" // (the asset overlay's text patching)
#endif
