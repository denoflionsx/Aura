// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 690 after 31
#include "source/enetable.h"

#include "source/gimtbl_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/gimtbl_registry.inc" // (the asset overlay's text patching)
#endif
