#include "source/savext.h"
#include "source/ccSaveData.h"

#include <algorithm>
#include <iterator>
#include "string.h"

ccSaveExtension saveExt;

// Runtime shared storage: retail plItemList slots first, then extension slots.
static imoq::Vector<ccItemList> sharedStorage;
// Runtime key item quantities: retail impItemList entries first, then extension entries.
static imoq::Vector<char> keyItemCounts;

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
static constexpr int kMaxEnemyKills = 99;

namespace {

class Writer {
public:
    Writer(unsigned char* out, int capacity)
        : out_(out)
        , capacity_(capacity)
    {
    }

    void U32(unsigned int v)
    {
        if (pos_ + 4 <= capacity_) {
            memcpy(out_ + pos_, &v, 4);
        }
        pos_ += 4;
    }

    bool Ok() const
    {
        return pos_ <= capacity_;
    }

    int Size() const
    {
        return pos_;
    }

private:
    unsigned char* out_;
    int capacity_;
    int pos_ = 0;
};

class Reader {
public:
    Reader(const unsigned char* in, int size)
        : in_(in)
        , size_(size)
    {
    }

    bool U32(unsigned int& v)
    {
        if (pos_ + 4 > size_) {
            return false;
        }
        memcpy(&v, in_ + pos_, 4);
        pos_ += 4;
        return true;
    }

private:
    const unsigned char* in_;
    int size_;
    int pos_ = 0;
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
}

// Layout: magic, version, then counted sections in version order.
int ccSaveExtension::Write(unsigned char* out, int capacity) const
{
    Writer w(out, capacity);
    w.U32(kMagic);
    w.U32(kVersion);
    w.U32(keywordBits.size());
    for (unsigned int bits : keywordBits) {
        w.U32(bits);
    }
    w.U32(eventSteps.size());
    for (const EventSteps& e : eventSteps) {
        w.U32(e.grp);
        w.U32(e.bits.size());
        for (unsigned int bits : e.bits) {
            w.U32(bits);
        }
    }
    w.U32(storage.size());
    for (const ccItemList& item : storage) {
        unsigned int packed;
        memcpy(&packed, &item, sizeof(packed));
        w.U32(packed);
    }
    w.U32(enemies.size());
    for (const EnemyRecord& e : enemies) {
        w.U32(e.kills);
        w.U32(static_cast<unsigned short>(e.area[0]) | static_cast<unsigned int>(static_cast<unsigned short>(e.area[1])) << 16);
        w.U32(static_cast<unsigned short>(e.area[2]) | static_cast<unsigned int>(static_cast<unsigned short>(e.area[3])) << 16);
    }
    w.U32(eventWords.size());
    for (const EventWord& e : eventWords) {
        w.U32(e.grp);
        w.U32(static_cast<unsigned int>(e.word));
        w.U32(static_cast<unsigned int>(static_cast<unsigned long long>(e.word) >> 32));
    }
    w.U32(eventStatus.size());
    for (signed char v : eventStatus) {
        w.U32(static_cast<unsigned char>(v));
    }
    w.U32(tableValues.size());
    for (const TableValue& t : tableValues) {
        w.U32(t.table);
        w.U32(t.id);
        w.U32(t.sub);
        w.U32(t.value);
    }
    w.U32(keyItems.size());
    for (signed char n : keyItems) {
        w.U32(static_cast<unsigned char>(n));
    }
    return w.Ok() ? w.Size() : -1;
}

ccSaveExtension::ReadResult ccSaveExtension::Read(const unsigned char* in, int size)
{
    Clear();
    Reader r(in, size);
    unsigned int magic, version, count;
    if (!r.U32(magic) || magic != kMagic || !r.U32(version)) {
        return ReadResult::Malformed;
    }
    if (version != kVersion) {
        return ReadResult::Unsupported;
    }
    bool ok = r.U32(count);
    for (unsigned int i = 0; ok && i < count; i++) {
        unsigned int bits;
        ok = r.U32(bits);
        keywordBits.push_back(bits);
    }
    ok = ok && r.U32(count);
    for (unsigned int i = 0; ok && i < count; i++) {
        unsigned int grp, words;
        ok = r.U32(grp) && r.U32(words);
        EventSteps e { static_cast<int>(grp), {} };
        for (unsigned int k = 0; ok && k < words; k++) {
            unsigned int bits;
            ok = r.U32(bits);
            e.bits.push_back(bits);
        }
        eventSteps.push_back(e);
    }
    ok = ok && r.U32(count);
    for (unsigned int i = 0; ok && i < count; i++) {
        unsigned int packed;
        ok = r.U32(packed);
        ccItemList item;
        memcpy(&item, &packed, sizeof(item));
        storage.push_back(item);
    }
    ok = ok && r.U32(count);
    for (unsigned int i = 0; ok && i < count; i++) {
        unsigned int kills, a01, a23;
        ok = r.U32(kills) && r.U32(a01) && r.U32(a23);
        enemies.push_back(
            { static_cast<int>(kills), { static_cast<short>(a01), static_cast<short>(a01 >> 16), static_cast<short>(a23), static_cast<short>(a23 >> 16) } }
        );
    }
    ok = ok && r.U32(count);
    for (unsigned int i = 0; ok && i < count; i++) {
        unsigned int grp, lo, hi;
        ok = r.U32(grp) && r.U32(lo) && r.U32(hi);
        eventWords.push_back({ static_cast<int>(grp), static_cast<slong>(static_cast<unsigned long long>(hi) << 32 | lo) });
    }
    ok = ok && r.U32(count);
    for (unsigned int i = 0; ok && i < count; i++) {
        unsigned int v;
        ok = r.U32(v);
        eventStatus.push_back(static_cast<signed char>(v));
    }
    ok = ok && r.U32(count);
    for (unsigned int i = 0; ok && i < count; i++) {
        unsigned int table, id, sub, value;
        ok = r.U32(table) && r.U32(id) && r.U32(sub) && r.U32(value);
        tableValues.push_back({ static_cast<int>(table), static_cast<int>(id), static_cast<int>(sub), static_cast<int>(value) });
    }
    ok = ok && r.U32(count);
    for (unsigned int i = 0; ok && i < count; i++) {
        unsigned int n;
        ok = r.U32(n);
        keyItems.push_back(static_cast<signed char>(n));
    }
    if (!ok) {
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
