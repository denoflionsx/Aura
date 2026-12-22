#include <vector>
#include "source/savext.h"
#include "source/ccSaveData.h"

#include <algorithm>
#include <bit>
#include <iterator>
#include "string.h"

ccSaveExtension saveExt;

// Runtime shared storage: retail plItemList slots first, then extension slots.
static std::vector<ccItemList> sharedStorage;
// Runtime key item quantities: retail impItemList entries first, then extension entries.
static std::vector<char> keyItemCounts;

// Key item catalog size, known once the GCMN overlay (which holds the item tables) is loaded
static int keyItemCatalog = 0;

static int KeyItemSlots()
{
    const int retail = sizeof(ccSaveData::impItemList);
    return std::max({ retail, retail + static_cast<int>(saveExt.keyItems.size()), keyItemCatalog });
}

void ccSetKeyItemCatalogSize(int count)
{
    if (count == keyItemCatalog) {
        return;
    }
    ccSyncExtensionToSave();
    keyItemCatalog = count;
    ccSyncExtensionFromSave();
}

static constexpr unsigned int kMagic = 0x58514D49; // "IMQX"
// The only format this build reads: any other version (none exist outside testing) is rejected
static constexpr unsigned int kVersion = 8;
static constexpr u32 kAcquisitionTag = 0x31514341; // "ACQ1"
static constexpr u32 kRandomizerTag = 0x31444E52; // "RND1"
static constexpr u32 kArchipelagoTag = 0x31305041; // "AP01"
static constexpr int kMaxEnemyKills = 99;

namespace {

class Writer {
public:
    Writer(u8* output, usize capacity)
        : output(output)
        , capacity(capacity)
    {
    }

    void U32(u32 value)
    {
        if (capacity - position < sizeof(value)) {
            failed = true;
            return;
        }
        memcpy(output + position, &value, sizeof(value));
        position += sizeof(value);
    }

    void Count(usize count)
    {
        if (count > capacity / sizeof(u32)) {
            failed = true;
            return;
        }
        U32(static_cast<u32>(count));
    }

    int Size() const
    {
        return failed ? -1 : static_cast<int>(position);
    }

private:
    u8* output;
    usize capacity;
    usize position = 0;
    bool failed = false;
};

class Reader {
public:
    explicit Reader(std::span<const u8> input)
        : input(input)
    {
    }

    u32 U32()
    {
        u32 value;
        if (input.size() < sizeof(value)) {
            valid = false;
            return 0;
        }
        memcpy(&value, input.data(), sizeof(value));
        input = input.subspan(sizeof(value));
        return value;
    }

    u32 Count(usize words = 1)
    {
        u32 count = U32();
        if (!valid || count > input.size() / sizeof(u32) / words) {
            valid = false;
            return 0;
        }
        return count;
    }

    bool More() const
    {
        return !input.empty();
    }

    bool At(u32 tag) const
    {
        return input.size() >= sizeof(tag) && memcmp(input.data(), &tag, sizeof(tag)) == 0;
    }

    void Archipelago_Field(u32& value)
    {
        if (Ok() && More() && !At(kAcquisitionTag) && !At(kRandomizerTag)) {
            value = U32();
        }
    }

    bool Ok() const
    {
        return valid;
    }

private:
    std::span<const u8> input;
    bool valid = true;
};

} // namespace

void ccSaveExtension::Clear()
{
    keywordBits.clear();
    eventSteps.clear();
    storage.clear();
    enemies.clear();
    eventWords.clear();
    eventStatus.clear();
    tableValues.clear();
    keyItems.clear();
    archipelago = {};
    acquisitionOrder.clear();
    randomizer.clear();
    extraSections.clear();
}

static u32 Acquisition_Key(int group, int id)
{
    return (static_cast<u32>(group) << 16) | static_cast<u16>(id);
}

void ccSaveExtension::Record_Acquisition(int group, int id, bool present)
{
    const u32 key = Acquisition_Key(group, id);
    std::erase(acquisitionOrder, key);
    if (present) {
        acquisitionOrder.push_back(key);
    }
}

int ccSaveExtension::Acquisition_Order(int group, int id) const
{
    const auto found = std::find(acquisitionOrder.begin(), acquisitionOrder.end(), Acquisition_Key(group, id));
    return found == acquisitionOrder.end() ? 0 : static_cast<int>(found - acquisitionOrder.begin()) + 1;
}

// Layout: magic, version, then counted sections in version order.
int ccSaveExtension::Write(u8* out, usize capacity) const
{
    if (!out) {
        return -1;
    }
    Writer w(out, std::min<usize>(capacity, kSaveExtensionMaxBytes));
    w.U32(kMagic);
    w.U32(kVersion);
    w.Count(keywordBits.size());
    for (unsigned int bits : keywordBits) {
        w.U32(bits);
    }
    w.Count(eventSteps.size());
    for (const EventSteps& e : eventSteps) {
        w.U32(e.grp);
        w.Count(e.bits.size());
        for (unsigned int bits : e.bits) {
            w.U32(bits);
        }
    }
    w.Count(storage.size());
    for (const ccItemList& item : storage) {
        w.U32(std::bit_cast<u32>(item));
    }
    w.Count(enemies.size());
    for (const EnemyRecord& e : enemies) {
        w.U32(e.kills);
        w.U32(static_cast<unsigned short>(e.area[0]) | static_cast<unsigned int>(static_cast<unsigned short>(e.area[1])) << 16);
        w.U32(static_cast<unsigned short>(e.area[2]) | static_cast<unsigned int>(static_cast<unsigned short>(e.area[3])) << 16);
    }
    w.Count(eventWords.size());
    for (const EventWord& e : eventWords) {
        w.U32(e.grp);
        w.U32(static_cast<unsigned int>(e.word));
        w.U32(static_cast<unsigned int>(static_cast<unsigned long long>(e.word) >> 32));
    }
    w.Count(eventStatus.size());
    for (signed char v : eventStatus) {
        w.U32(static_cast<unsigned char>(v));
    }
    w.Count(tableValues.size());
    for (const TableValue& t : tableValues) {
        w.U32(t.table);
        w.U32(t.id);
        w.U32(t.sub);
        w.U32(t.value);
    }
    w.Count(keyItems.size());
    for (signed char n : keyItems) {
        w.U32(static_cast<unsigned char>(n));
    }
    if (!archipelago.seed.empty()) {
        w.U32(kArchipelagoTag);
        w.Count(archipelago.seed.size());
        for (char c : archipelago.seed) {
            w.U32(static_cast<unsigned char>(c));
        }
        w.U32(archipelago.applied);
        w.U32(archipelago.goal);
        w.Count(archipelago.checked.size());
        for (unsigned int id : archipelago.checked) {
            w.U32(id);
        }
        w.Count(archipelago.locations.size());
        for (unsigned int id : archipelago.locations) {
            w.U32(id);
        }
        for (unsigned int base : archipelago.bases) { // (later fields: a reader stops where its section ends)
            w.U32(base);
        }
        w.U32(archipelago.drainShuffled);
        w.U32(archipelago.sprint);
        w.U32(archipelago.ending);
    }
    for (u32 word : extraSections) {
        w.U32(word);
    }
    if (!randomizer.empty()) {
        w.U32(kRandomizerTag);
        w.Count(randomizer.size());
        for (u32 word : randomizer) {
            w.U32(word);
        }
    }
    if (!acquisitionOrder.empty()) {
        w.U32(kAcquisitionTag);
        w.Count(acquisitionOrder.size());
        for (u32 key : acquisitionOrder) {
            w.U32(key);
        }
    }
    return w.Size();
}

ccSaveExtension::ReadResult ccSaveExtension::Read(const u8* in, usize size)
{
    Clear();
    if (!in || size < 2 * sizeof(u32) || size > kSaveExtensionMaxBytes) {
        return ReadResult::Malformed;
    }
    Reader reader({ in, size });
    if (reader.U32() != kMagic) {
        return ReadResult::Malformed;
    }
    if (reader.U32() != kVersion) {
        return ReadResult::Unsupported;
    }
    for (u32 count = reader.Count(); count; --count) {
        keywordBits.push_back(reader.U32());
    }
    for (u32 count = reader.Count(2); count && reader.Ok(); --count) {
        auto& event = eventSteps.emplace_back();
        event.grp = static_cast<int>(reader.U32());
        for (u32 words = reader.Count(); words; --words) {
            event.bits.push_back(reader.U32());
        }
    }
    for (u32 count = reader.Count(); count; --count) {
        storage.push_back(std::bit_cast<ccItemList>(reader.U32()));
    }
    for (u32 count = reader.Count(3); count; --count) {
        int kills = static_cast<int>(reader.U32());
        u32 first = reader.U32();
        u32 second = reader.U32();
        enemies.push_back({ kills, { static_cast<s16>(first), static_cast<s16>(first >> 16), static_cast<s16>(second), static_cast<s16>(second >> 16) } });
    }
    for (u32 count = reader.Count(3); count; --count) {
        int group = static_cast<int>(reader.U32());
        u64 low = reader.U32();
        u64 high = reader.U32();
        eventWords.push_back({ group, static_cast<slong>((high << 32) | low) });
    }
    for (u32 count = reader.Count(); count; --count) {
        eventStatus.push_back(static_cast<s8>(reader.U32()));
    }
    for (u32 count = reader.Count(4); count; --count) {
        tableValues.push_back({ static_cast<int>(reader.U32()), static_cast<int>(reader.U32()), static_cast<int>(reader.U32()), static_cast<int>(reader.U32()) });
    }
    for (u32 count = reader.Count(); count; --count) {
        keyItems.push_back(static_cast<s8>(reader.U32()));
    }
    if (reader.Ok() && reader.At(kArchipelagoTag)) {
        reader.U32();
        for (u32 count = reader.Count(); count; --count) {
            archipelago.seed.push_back(static_cast<char>(reader.U32()));
        }
        archipelago.applied = reader.U32();
        archipelago.goal = reader.U32() != 0;
        for (u32 count = reader.Count(); count; --count) {
            archipelago.checked.push_back(reader.U32());
        }
        for (u32 count = reader.Count(); count; --count) {
            archipelago.locations.push_back(reader.U32());
        }
        // Older AP01 records may end before any optional field.
        for (u32& base : archipelago.bases) {
            reader.Archipelago_Field(base);
        }
        reader.Archipelago_Field(archipelago.drainShuffled);
        reader.Archipelago_Field(archipelago.sprint);
        reader.Archipelago_Field(archipelago.ending);
    }
    while (reader.Ok() && reader.More()) {
        const u32 word = reader.U32();
        if (word == kRandomizerTag) {
            for (u32 count = reader.Count(); count; --count) {
                randomizer.push_back(reader.U32());
            }
            continue;
        }
        if (word != kAcquisitionTag) {
            extraSections.push_back(word);
            continue;
        }
        for (u32 count = reader.Count(); count; --count) {
            acquisitionOrder.push_back(reader.U32());
        }
    }
    if (!reader.Ok()) {
        Clear();
        return ReadResult::Malformed;
    }
    return ReadResult::Ok;
}

bool ccKeywordKnown(int id)
{
    if (id < 0) {
        return false;
    }
    if (id < imoq::kKeywordCount) {
        return saveData->wordList[id / 32] & (1u << (id % 32));
    }
    const unsigned int n = id - imoq::kKeywordCount;
    return n / 32 < saveExt.keywordBits.size() && (saveExt.keywordBits[n / 32] & (1u << (n % 32)));
}

void ccLearnKeyword(int id)
{
    if (id < 0) {
        return;
    }
    if (id < imoq::kKeywordCount) {
        saveData->wordList[id / 32] |= 1u << (id % 32);
        return;
    }
    const unsigned int n = id - imoq::kKeywordCount;
    if (n / 32 >= saveExt.keywordBits.size()) {
        saveExt.keywordBits.resize(n / 32 + 1, 0);
    }
    saveExt.keywordBits[n / 32] |= 1u << (n % 32);
}

static ccSaveExtension::EventSteps* FindEventSteps(int grp, bool create)
{
    for (ccSaveExtension::EventSteps& e : saveExt.eventSteps) {
        if (e.grp == grp) {
            return &e;
        }
    }
    if (!create) {
        return nullptr;
    }
    saveExt.eventSteps.push_back({ grp, {} });
    return &saveExt.eventSteps[saveExt.eventSteps.size() - 1];
}

static constexpr int kRetailEventWords = sizeof(ccSaveData::eventFlag) / sizeof(slong);
static constexpr int kRetailEventStatus = sizeof(ccSaveData::eventStatus);

static ccSaveExtension::EventWord* FindEventWord(int grp, bool create)
{
    for (ccSaveExtension::EventWord& e : saveExt.eventWords) {
        if (e.grp == grp) {
            return &e;
        }
    }
    if (!create) {
        return nullptr;
    }
    saveExt.eventWords.push_back({ grp, 0 });
    return &saveExt.eventWords[saveExt.eventWords.size() - 1];
}

slong& ccEventWord(int grp)
{
    if (grp >= 0 && grp < kRetailEventWords) {
        return saveData->eventFlag[grp];
    }
    return FindEventWord(grp, true)->word;
}

slong ccEventWordValue(int grp)
{
    if (grp >= 0 && grp < kRetailEventWords) {
        return saveData->eventFlag[grp];
    }
    const ccSaveExtension::EventWord* e = FindEventWord(grp, false);
    return e ? e->word : 0;
}

int ccSaveTableValue(SaveTable table, int id, int sub)
{
    for (const ccSaveExtension::TableValue& t : saveExt.tableValues) {
        if (t.table == static_cast<int>(table) && t.id == id && t.sub == sub) {
            return t.value;
        }
    }
    return 0;
}

void ccSetSaveTableValue(SaveTable table, int id, int value, int sub)
{
    for (ccSaveExtension::TableValue& t : saveExt.tableValues) {
        if (t.table == static_cast<int>(table) && t.id == id && t.sub == sub) {
            t.value = value;
            return;
        }
    }
    if (value) {
        saveExt.tableValues.push_back({ static_cast<int>(table), id, sub, value });
    }
}

int ccEventStatus(int id)
{
    if (id < 0) {
        return 0;
    }
    if (id < kRetailEventStatus) {
        return saveData->eventStatus[id];
    }
    const int n = id - kRetailEventStatus;
    return n < std::ssize(saveExt.eventStatus) ? saveExt.eventStatus[n] : 0;
}

void ccSetEventStatus(int id, int value)
{
    if (id < 0) {
        return;
    }
    if (id < kRetailEventStatus) {
        saveData->eventStatus[id] = value;
        return;
    }
    const int n = id - kRetailEventStatus;
    if (n >= std::ssize(saveExt.eventStatus)) {
        saveExt.eventStatus.resize(n + 1, 0);
    }
    saveExt.eventStatus[n] = value;
}

bool ccCheckEventBit(int grp, int bit)
{
    if (bit < 64) {
        return ccEventWordValue(grp) & (static_cast<slong>(1) << bit);
    }
    const int n = bit - 64;
    const ccSaveExtension::EventSteps* e = FindEventSteps(grp, false);
    return e && n / 32 < std::ssize(e->bits) && (e->bits[n / 32] & (1u << (n % 32)));
}

void ccSetEventBit(int grp, int bit, bool on)
{
    if (bit < 64) {
        if (on) {
            ccEventWord(grp) |= static_cast<slong>(1) << bit;
        }
        else if (grp < kRetailEventWords || FindEventWord(grp, false)) {
            ccEventWord(grp) &= ~(static_cast<slong>(1) << bit);
        }
        return;
    }
    const int n = bit - 64;
    ccSaveExtension::EventSteps* e = FindEventSteps(grp, on);
    if (!e) {
        return;
    }
    if (on) {
        if (n / 32 >= std::ssize(e->bits)) {
            e->bits.resize(n / 32 + 1, 0);
        }
        e->bits[n / 32] |= 1u << (n % 32);
    }
    else if (n / 32 < std::ssize(e->bits)) {
        e->bits[n / 32] &= ~(1u << (n % 32));
    }
}

static constexpr int kRetailEnemies = sizeof(ccSaveData::enemyKillCount);

static ccSaveExtension::EnemyRecord* EnemyRecordFor(int id, bool create)
{
    const int n = id - kRetailEnemies;
    if (n >= std::ssize(saveExt.enemies)) {
        if (!create) {
            return nullptr;
        }
        saveExt.enemies.resize(n + 1, { 0, { 0, 0, 0, 0 } });
    }
    return &saveExt.enemies[n];
}

int ccEnemyKills(int id)
{
    if (id < 0) {
        return 0;
    }
    if (id < kRetailEnemies) {
        return saveData->enemyKillCount[id];
    }
    const ccSaveExtension::EnemyRecord* e = EnemyRecordFor(id, false);
    return e ? e->kills : 0;
}

void ccAddEnemyKill(int id)
{
    if (id < 0) {
        return;
    }
    if (id < kRetailEnemies) {
        saveData->enemyKillCount[id] = std::min(saveData->enemyKillCount[id] + 1, kMaxEnemyKills);
        return;
    }
    ccSaveExtension::EnemyRecord* e = EnemyRecordFor(id, true);
    e->kills = std::min(e->kills + 1, kMaxEnemyKills);
}

short* ccEnemyKillArea(int id)
{
    if (id < kRetailEnemies) {
        return saveData->enemyKillArea[id];
    }
    return EnemyRecordFor(id, true)->area;
}

std::span<char> ccKeyItems()
{
    if (std::ssize(keyItemCounts) != KeyItemSlots()) {
        ccSyncExtensionFromSave();
    }
    return { keyItemCounts.data(), keyItemCounts.size() };
}

std::span<ccItemList> ccSharedStorage()
{
    if (sharedStorage.size() != imoq::kSharedStorageSlots) {
        ccSyncExtensionFromSave();
    }
    return { sharedStorage.data(), sharedStorage.size() };
}

void ccSyncExtensionFromSave()
{
    const int retailKeys = sizeof(saveData->impItemList);
    keyItemCounts.clear();
    keyItemCounts.resize(KeyItemSlots(), 0);
    for (int i = 0; i < std::ssize(keyItemCounts); i++) {
        if (i < retailKeys) {
            keyItemCounts[i] = saveData->impItemList[i];
        }
        else if (i - retailKeys < std::ssize(saveExt.keyItems)) {
            keyItemCounts[i] = saveExt.keyItems[i - retailKeys];
        }
    }

    sharedStorage.resize(imoq::kSharedStorageSlots, ccItemList { -1, -1, 0 });
    const int retail = std::ssize(saveData->plItemList);
    for (int i = 0; i < imoq::kSharedStorageSlots; i++) {
        if (i < retail) {
            sharedStorage[i] = saveData->plItemList[i];
        }
        else if (i - retail < static_cast<int>(saveExt.storage.size())) {
            sharedStorage[i] = saveExt.storage[i - retail];
        }
        else {
            sharedStorage[i] = { -1, -1, 0 };
        }
    }
}

void ccSyncExtensionToSave()
{
    if (std::ssize(keyItemCounts) == KeyItemSlots()) {
        const int retailKeys = sizeof(saveData->impItemList);
        for (int i = 0; i < retailKeys; i++) {
            saveData->impItemList[i] = keyItemCounts[i];
        }
        int last = std::ssize(keyItemCounts) - 1;
        while (last >= retailKeys && keyItemCounts[last] == 0) {
            last--;
        }
        saveExt.keyItems.clear();
        for (int i = retailKeys; i <= last; i++) {
            saveExt.keyItems.push_back(keyItemCounts[i]);
        }
    }

    if (sharedStorage.size() != imoq::kSharedStorageSlots) {
        return;
    }
    const int retail = std::ssize(saveData->plItemList);
    for (int i = 0; i < retail; i++) {
        saveData->plItemList[i] = sharedStorage[i];
    }
    // Keep extension slots up to the last occupied one
    int last = imoq::kSharedStorageSlots - 1;
    while (last >= retail && sharedStorage[last].id < 0) {
        last--;
    }
    saveExt.storage.clear();
    for (int i = retail; i <= last; i++) {
        saveExt.storage.push_back(sharedStorage[i]);
    }
}
