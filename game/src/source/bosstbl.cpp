// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 684 after 24
#include "source/bosstbl.h"

#include "source/bosstbl_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/bosstbl_registry.inc" // (the asset overlay's text patching)
#endif
