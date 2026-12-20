// The towns' holiday decorations' models (game/src/source/holiday.cpp), as a CCS file.
#include "ps2/ps2_log.h"

#ifdef IMOQ_HAVE_MINIZ
#include <miniz.h>
#endif

namespace {
#include "ps2/holiday_set.inc" // (tools/make_holiday_set.py)
} // namespace

// Its size, and with `out` (that many bytes) the file itself. False when it can't be read.
bool PC_HolidaySet(void* out, unsigned int* size)
{
    *size = kHolidaySetSize;
#ifdef IMOQ_HAVE_MINIZ
    if (!out) {
        return true;
    }
    mz_ulong n = kHolidaySetSize;
    if (mz_uncompress(static_cast<unsigned char*>(out), &n, kHolidaySet, sizeof kHolidaySet) == MZ_OK && n == kHolidaySetSize) {
        return true;
    }
    ps2_log("[holiday] the decorations don't unpack: the towns stay as they are");
#endif
    return false;
}
