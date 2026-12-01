#include "source/mailtbl.h"

#include <iterator>

#include "source/mailtbl_text.inc"

int ccGetMailCount(bool parody)
{
    return parody ? ccGetParodyMailCount() : static_cast<int>(std::size(MailTbl));
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/mailtbl_registry.inc" // (the asset overlay's text patching)
#endif
