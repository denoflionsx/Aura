// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 860 after 31
#include "source/enemy_entry.h"
#include "source/enetable.h"

#include "source/enemytbl_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/enemytbl_registry.inc" // (the asset overlay's text patching)
#endif
