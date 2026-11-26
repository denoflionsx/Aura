// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 940
#include "source/message.h"
#include "source/common.h"
#include "source/chartbl.h"

#include "source/chartbl_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/chartbl_registry.inc" // (the asset overlay's text patching)
#endif
