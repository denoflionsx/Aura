// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 963
#include "source/bbsmsg.h"

#include "source/bbsmsgP_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/bbsmsgP_registry.inc" // (the asset overlay's text patching)
#endif
