// PINE addresses mirror tools/runner/port_test.py.
// Addresses (tools/runner/port_test.py has the same):
//   0x00100000 ccTestHook (source/testhook.h)
//   0x00100800 ccPadInject[2]
//   0x00100C00 saveData: the pointer, a word holding 0x01000000 while there is save data
//   0x01000000 *saveData, laid out as on the PS2 (translated below)
#include "portability.h"
#include "source/ccSaveData.h"
#include "source/testhook.h"
#include "stdlib.h"
#include "../ps2/pine_server.h"

#include <cstddef>

extern volatile unsigned int ccPadInject[2];

namespace {

constexpr uint32_t kHookVa = 0x00100000;
constexpr uint32_t kPadVa = 0x00100800;
constexpr uint32_t kSaveCellVa = 0x00100C00;
constexpr uint32_t kSaveVa = 0x01000000;

// The save as the PS2 lays it out (sdmng.cpp's PC_SaveDataPack): the same bytes as the struct
// before the party's records and after them; each record (ccSpcParam, 0xDC bytes on the PS2) has its
// base's two leading pointers and its trailing one as 4-byte words, which read as 0 here.
constexpr uint32_t kPs2SpcParam = 0x7488, kPs2SpcSize = 0xDC, kPs2BaseSize = 0x24;
constexpr uint32_t kPs2Tail = kPs2SpcParam + 18 * kPs2SpcSize; // playTime onwards
constexpr uint32_t kPs2SaveSize = PC_SAVE_FILE_SIZE;
static_assert(offsetof(ccSaveData, spcParam) == kPs2SpcParam);
static_assert(offsetof(ccCharBaseParam, msg) - offsetof(ccCharBaseParam, type) == 0x24 - 0x08 - 4);
static_assert(sizeof(ccSpcParam) - offsetof(ccSpcParam, maxHP) == kPs2SpcSize - kPs2BaseSize);
static_assert(sizeof(ccSaveData) - offsetof(ccSaveData, playTime) == kPs2SaveSize - kPs2Tail);
static_assert(offsetof(imoq::TestHook, censusCaller) == 30 * sizeof(uint32_t));
static_assert(offsetof(imoq::TestHook, erosion) == 52 * sizeof(uint32_t) + imoq::kAllocCensusRows * sizeof(void*));

uint32_t g_save_cell;
uint64_t g_zero; // (the PS2's pointer words in the save)

void* HookAt(uint32_t offset, uint32_t)
{
    return reinterpret_cast<char*>(const_cast<imoq::TestHook*>(&ccTestHook)) + offset;
}

void* PadAt(uint32_t offset, uint32_t)
{
    return reinterpret_cast<char*>(const_cast<unsigned int*>(ccPadInject)) + offset;
}

void* SaveCellAt(uint32_t offset, uint32_t)
{
    g_save_cell = saveData ? kSaveVa : 0;
    return reinterpret_cast<char*>(&g_save_cell) + offset;
}

void* SaveAt(uint32_t offset, uint32_t n)
{
    if (!saveData) {
        return nullptr;
    }
    char* sd = reinterpret_cast<char*>(saveData);
    if (offset < kPs2SpcParam) {
        return sd + offset;
    }
    if (offset >= kPs2Tail) {
        return reinterpret_cast<char*>(&saveData->playTime) + (offset - kPs2Tail);
    }
    const uint32_t i = (offset - kPs2SpcParam) / kPs2SpcSize, r = (offset - kPs2SpcParam) % kPs2SpcSize;
    ccSpcParam* p = &saveData->spcParam[i];
    if (r >= kPs2BaseSize) {
        return reinterpret_cast<char*>(&p->maxHP) + (r - kPs2BaseSize);
    }
    if (r >= 8 && r + n <= 0x20) {
        return reinterpret_cast<char*>(&p->base.type) + (r - 8);
    }
    g_zero = 0;
    return &g_zero;
}

} // namespace

// port/game/infection_ap.cpp reads the same layout at its own address.
void* PC_Ps2SaveAt(uint32_t offset, uint32_t n)
{
    return SaveAt(offset, n);
}

namespace {

[[maybe_unused]] const bool mapped = [] {
    pine::map(kHookVa, sizeof(imoq::TestHook), HookAt);
    pine::map(kPadVa, sizeof(ccPadInject), PadAt);
    pine::map(kSaveCellVa, 4, SaveCellAt);
    pine::map(kSaveVa, kPs2SaveSize, SaveAt);
    return true;
}();

} // namespace

// Whether the runner has armed the hook (port/main.cpp waits for it before the game boots, as the
// decomp's runner arms PCSX2's before the game's first scene)
extern "C" bool PC_TestHookArmed()
{
    return ccTestHook.magic == imoq::kTestHookMagic;
}

bool PC_DebugMode()
{
    static const bool on = [] {
        const char* e = getenv("IMOQ_DEBUG_MODE");
        return e && *e && *e != '0';
    }();
    return on;
}
