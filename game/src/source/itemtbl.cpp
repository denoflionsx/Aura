// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 684
#include "source/itemtbl.h"
#include "source/common.h"

#include "source/itemtbl_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/itemtbl_registry.inc" // (the asset overlay's text patching)
#endif
