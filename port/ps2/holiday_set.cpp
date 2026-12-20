// The holiday decorations' models (game/src/source/holiday.cpp), as a CCS file.
#include "ps2/ps2_log.h"

#include <cstring>
#include <vector>

#ifdef IMOQ_HAVE_MINIZ
#include <miniz.h>
#endif

namespace {
#include "ps2/holiday_set.inc" // (tools/make_holiday_set.py)

// Unpacks a set into `out`; `patch`, when there is one, gives it its second textures.
bool unpack(void* out, unsigned int size, const unsigned char* set, size_t set_bytes, unsigned int patch_size, const unsigned char* patch, size_t patch_bytes)
{
#ifdef IMOQ_HAVE_MINIZ
    mz_ulong n = size;
    if (mz_uncompress(static_cast<unsigned char*>(out), &n, set, static_cast<mz_ulong>(set_bytes)) == MZ_OK && n == size) {
        if (!patch) {
            return true;
        }
        std::vector<unsigned char> runs(patch_size);
        n = patch_size;
        if (mz_uncompress(runs.data(), &n, patch, static_cast<mz_ulong>(patch_bytes)) == MZ_OK && n == patch_size) {
            for (size_t i = 0; i + 8 <= runs.size();) {
                unsigned int at[2];
                std::memcpy(at, &runs[i], 8);
                std::memcpy(static_cast<unsigned char*>(out) + at[0], &runs[i + 8], at[1]);
                i += 8 + at[1];
            }
            return true;
        }
    }
#endif
    ps2_log("[holiday] the decorations don't unpack: they stay away");
    return false;
}
} // namespace

// Its size, and with `out` (that many bytes) the file itself, or the crisis towns' (the same models,
// corrupted). False when it can't be read.
bool PC_HolidaySet(void* out, unsigned int* size, bool crisis)
{
    *size = kHolidaySetSize;
    return !out || unpack(out, *size, kHolidaySet, sizeof kHolidaySet, kHolidayCrisisSize, crisis ? kHolidayCrisis : nullptr, sizeof kHolidayCrisis);
}

// Hat N, the same way: 0 Monsieur's, 1 Grandpa's (the same one in green), 2 Aura's.
bool PC_HolidayHat(void* out, unsigned int* size, int hat)
{
    *size = hat == 2 ? kHolidayAuraHatSize : kHolidayHatSize;
    if (!out) {
        return true;
    }
    if (hat == 2) {
        return unpack(out, *size, kHolidayAuraHat, sizeof kHolidayAuraHat, 0, nullptr, 0);
    }
    return unpack(out, *size, kHolidayHat, sizeof kHolidayHat, kHolidayGreenHatSize, hat == 1 ? kHolidayGreenHat : nullptr, sizeof kHolidayGreenHat);
}
