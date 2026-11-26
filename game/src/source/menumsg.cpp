// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 693
#pragma name_counter 848 after 150
#pragma name_counter 977 after 278
#include "source/menumsg_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/menumsg_registry.inc" // (the asset overlay's text patching)
#endif
