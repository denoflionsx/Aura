// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 688
#include "source/equiptbl.h"
#include "source/common.h"

#include "source/equiptbl_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/equiptbl_registry.inc" // (the asset overlay's text patching)
#endif
