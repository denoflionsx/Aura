// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 706 after 31
#include "source/npcmsg.h"
#include "source/enetable.h"

#include "source/npctbl_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/npctbl_registry.inc" // (the asset overlay's text patching)
#endif
