// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 672
#pragma name_counter 836 after 163
#include "source/srdata.h"

#include "source/srdata_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/srdata_registry.inc" // (the asset overlay's text patching)
#endif
