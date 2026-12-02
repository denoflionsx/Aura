#include "source/mailtbl.h"

#include <iterator>

#include "source/mailtblp_text.inc"

int ccGetParodyMailCount()
{
    return static_cast<int>(std::size(MailTblp));
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/mailtblp_registry.inc" // (the asset overlay's text patching)
#endif
