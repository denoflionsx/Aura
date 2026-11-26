// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 762
#include "source/evmsg.h"
#include "source/message.h"

#include "source/evmsg_text.inc"

#ifdef PC_PORT
#include "pc_text.h"
#include "source/evmsg_registry.inc" // (the asset overlay's text patching)
#endif
