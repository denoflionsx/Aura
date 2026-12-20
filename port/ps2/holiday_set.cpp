// The holiday decorations' models (game/src/source/holiday.cpp), as a CCS file.
#include "ps2/ps2_log.h"

#include <cstring>
#include <vector>

#ifdef IMOQ_HAVE_MINIZ
#include <miniz.h>
#endif

namespace {
#include "ps2/holiday_set.inc" // (tools/make_holiday_set.py)
} // namespace

// Its size, and with `out` (that many bytes) the file itself, or the crisis towns' (the same models,
// corrupted). False when it can't be read.
bool PC_HolidaySet(void* out, unsigned int* size, bool crisis)
{
    *size = kHolidaySetSize;
#ifdef IMOQ_HAVE_MINIZ
    if (!out) {
        return true;
    }
    mz_ulong n = kHolidaySetSize;
    if (mz_uncompress(static_cast<unsigned char*>(out), &n, kHolidaySet, sizeof kHolidaySet) == MZ_OK && n == kHolidaySetSize) {
        if (!crisis) {
            return true;
        }
        std::vector<unsigned char> runs(kHolidayCrisisSize);
        n = kHolidayCrisisSize;
        if (mz_uncompress(runs.data(), &n, kHolidayCrisis, sizeof kHolidayCrisis) == MZ_OK && n == kHolidayCrisisSize) {
            for (size_t i = 0; i + 8 <= runs.size();) {
                unsigned int at[2];
                std::memcpy(at, &runs[i], 8);
                std::memcpy(static_cast<unsigned char*>(out) + at[0], &runs[i + 8], at[1]);
                i += 8 + at[1];
            }
            return true;
        }
    }
    ps2_log("[holiday] the decorations don't unpack: the towns stay as they are");
#endif
    return false;
}

// Monsieur's hat, the same way.
bool PC_HolidayHat(void* out, unsigned int* size)
{
    *size = kHolidayHatSize;
#ifdef IMOQ_HAVE_MINIZ
    mz_ulong n = kHolidayHatSize;
    return !out || (mz_uncompress(static_cast<unsigned char*>(out), &n, kHolidayHat, sizeof kHolidayHat) == MZ_OK && n == kHolidayHatSize);
#else
    return false;
#endif
}
