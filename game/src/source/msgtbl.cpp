// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 693
#pragma name_counter 1160 after 466
#pragma name_counter 1178 after 483
#include "source/msgtbl.h"
#include "source/npcmsg.h"

#include "source/msgtbl_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/msgtbl_registry.inc" // (the asset overlay's text patching)
#endif
