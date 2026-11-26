// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 1019
#include "source/mailtbl.h"

#include "source/mailtblp_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/mailtblp_registry.inc" // (the asset overlay's text patching)
#endif
