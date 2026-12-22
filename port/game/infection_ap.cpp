// Archipelago-Infection's client plays .hack//Infection (US) in PCSX2 by its memory's addresses
// (port/ps2/infection_ap.h). This is that memory: Aura's own data at Infection's addresses.
//
// Nearly all the client touches is the save, whose layout the four volumes share: ccSaveData stood
// at 0xA3F9D0. The Vol. 1 events, items, key items and monsters have the same numbers here, so
// its reads and writes there need nothing else. The rest:
// (Key items and the storage in it: the game's running copies, savext.cpp.)
//   0x400804 the overlay loaded (1 The World, 2 the demo, 3 the desktop, 4 the title)
//   0xA3F5F0 ccGame
//   0x72EFE0 the menus (the shop's kind and cursor)
//   0x648050 the shops' stock, 0x6247F8... five key items' prices, names and description
//   0x6FA660 messages for the player: the client patches code into the game to draw them
//   0x54E8D8 ... and patches the trade menu to offer key items
// Its code patches change nothing here (their bytes go nowhere): Aura does what they did.
//
// Its checks also go by the place in a list, so a save played with it (marked in the save) keeps
// Infection's own lists (infection_tables.inc) and stays in Vol. 1 after the ending, as Infection did.
#include "portability.h"
#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/itemtbl.h"
#include "source/mother.h"
#include "source/savext.h"
#include "source/shoplist.h"
#include "../include/pc_loc.h"
#include "../ps2/infection_ap.h"
#include "../ps2/ps2_log.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstring>

extern "C" int imoq_online_active(void);          // port/net/presence.h
void* PC_Ps2SaveAt(uint32_t offset, uint32_t n);  // test_hook.cpp: the save as the PS2 lays it out
ccMenuList* PC_MenuList(int n);                   // menu.cpp
extern ccTradeList vol1_spcDefTradeList[][16];    // tradelst.cpp
extern int* vol1_itemShopItemList[];              // shoplist.cpp
extern int* vol1_equipShopItemList[];
extern int* vol1_magicShopItemList[];

namespace {

#include "infection_tables.inc"

constexpr uint32_t kSaveVa = 0xA3F9D0, kGameVa = 0xA3F5F0, kOverlayVa = 0x400804;
constexpr uint32_t kMenuVa = 0x72EFE0, kMenuSize = 0x20, kMenuIndex = 0x10; // ccMenuList
constexpr uint32_t kMessageVa = 0x6FA660, kMessageSize = 0x46, kMessages = 4;
constexpr uint32_t kPatchVa = 0x51D12C, kUnpatched = 0x8F849174;
constexpr uint32_t kKeyTradeVa = 0x54E8D8;
constexpr uint32_t kShopMarkVa = 0x648664;
static_assert(offsetof(ccGame, status) == 0 && offsetof(ccGame, server) == 0x1C);

// Spare bytes at the end of Infection's save that the client keeps its flags and prices in. In
// the later volumes the races' best times are there: here they're kept in spare ones of today's.
constexpr uint32_t kSpareAt = 0x8434, kSpareSize = 0x24;
constexpr int kSpareReserved = 128; // ... in ccSaveData::reserved (body.cpp uses its first 66)
constexpr int kMarkReserved = 124;
constexpr char kMark[4] = { 'I', 'A', 'P', '1' };
static_assert(kSpareReserved + kSpareSize <= sizeof(ccSaveData::reserved));

struct Shop {
    uint32_t va;
    int kind, server; // PC_InfectionShops' kinds
};
constexpr Shop kShops[] = {
    { 0x648050, 0, 0 }, { 0x6480B0, 0, 1 }, { 0x648250, 1, 0 }, { 0x6482B0, 1, 1 }, { 0x648450, 2, 0 }, { 0x6484C0, 2, 1 },
};
int g_stock[std::size(kShops)][ShopStockSlots];
int* g_shops[3][imoq::kServerCount]; // as shoplist.cpp's: by kind, then server
uint8_t g_shop_mark[8];

// The key items the client sells and trades as "AP Item"s.
struct KeyItem {
    int id;
    uint32_t price_va, name_va;
};
constexpr KeyItem kKeyItems[] = {
    { 59, 0x6247F8, 0x6BB358 }, { 287, 0x6259C8, 0x6BEC08 }, { 288, 0x6259DC, 0x6BEC38 }, { 289, 0x6259F0, 0x6BEC48 }, { 290, 0x625A04, 0x6BEC58 },
};
constexpr uint32_t kTextVa = 0x6BB370;
int g_price[std::size(kKeyItems)];
char g_name[std::size(kKeyItems)][16];
char g_text[32];
struct Shown { // what the game shows of them now (the game thread's; the table's own while it isn't)
    bool on = false;
    const char *name, *str;
    int price;
    char name_now[16];
} g_shown[std::size(kKeyItems)];
char g_text_now[32];

uint8_t g_message[kMessages * kMessageSize + 8];
uint32_t g_patch = kUnpatched;
uint32_t g_key_trades = 1; // 0 once the client has patched the check out

std::atomic<int> g_overlay { 0 };  // the overlay loaded, Infection's number
std::atomic<bool> g_ready { false }; // a save the client may play is loaded
std::atomic<long long> g_heard { 0 }; // ms of the clock at its last request, 0 never

// The game's running copies (savext.cpp; made once, on the game's thread before g_ready).
char* g_key_items;
ccItemList* g_storage;

long long now_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool in(uint32_t va, uint32_t n, uint32_t base, uint32_t size)
{
    return va >= base && size >= n && va - base <= size - n;
}

template <typename T> uint8_t* bytes(T& at, uint32_t offset)
{
    return reinterpret_cast<uint8_t*>(&at) + offset;
}

bool marked()
{
    return saveData && !std::memcmp(saveData->reserved + kMarkReserved, kMark, sizeof(kMark));
}

// The save becomes one of Infection's: the party's trades are the PS2 game's.
void mark_save()
{
    for (int m = 0; m < static_cast<int>(std::size(kInfectionPartyTrades)); m++) {
        ccItemList* offers = saveData->GetSpcTradeList(m);
        for (int i = 0; i < 16; i++) {
            offers[i] = kInfectionPartyTrades[m][i].lst;
        }
    }
    std::memset(saveData->reserved + kSpareReserved, 0, kSpareSize);
    std::memcpy(saveData->reserved + kMarkReserved, kMark, sizeof(kMark));
    ps2_log("[infection] this save now plays Archipelago-Infection");
}

// The tables the client writes over, as Infection loads them with The World.
void reset_tables()
{
    int** const lists[3] = { vol1_itemShopItemList, vol1_equipShopItemList, vol1_magicShopItemList };
    for (int kind = 0; kind < 3; kind++) {
        for (int s = 0; s < imoq::kServerCount; s++) {
            g_shops[kind][s] = lists[kind][s];
        }
    }
    for (size_t i = 0; i < std::size(kShops); i++) {
        const Shop& s = kShops[i];
        const int* own = s.kind == 1 && s.server == 0 ? kInfectionMacAnuWeapons : lists[s.kind][s.server];
        std::copy(own, own + ShopStockSlots, g_stock[i]);
        g_shops[s.kind][s.server] = g_stock[i];
    }
    std::memset(g_shop_mark, 0, sizeof(g_shop_mark));
    std::memset(g_price, 0, sizeof(g_price));
    std::memset(g_name, 0, sizeof(g_name));
    std::memset(g_text, 0, sizeof(g_text));
    std::memset(g_message, 0, sizeof(g_message));
    g_patch = kUnpatched;
    g_key_trades = 1;
}

// The key items' names and prices the client wrote, into the game's table, and back out of it.
void show_key_items(bool on)
{
    if (on) {
        std::memcpy(g_text_now, g_text, sizeof(g_text_now) - 1);
    }
    for (size_t i = 0; i < std::size(kKeyItems); i++) {
        ccItemParam& item = itemTblE[kKeyItems[i].id];
        Shown& s = g_shown[i];
        if (on && g_name[i][0]) {
            if (!s.on) {
                s.on = true;
                s.name = item.name;
                s.str = item.str;
                s.price = item.price;
            }
            std::memcpy(s.name_now, g_name[i], sizeof(s.name_now) - 1);
            item.name = s.name_now;
            item.price = g_price[i];
            if (g_text_now[0]) {
                item.str = g_text_now;
            }
        }
        else if (!on && s.on) {
            s.on = false;
            if (item.name == s.name_now) { // (a language change has put its own there)
                item.name = s.name;
            }
            if (item.str == g_text_now) {
                item.str = s.str;
            }
            item.price = s.price;
        }
    }
}

// The client's colours (MessageColor), the ones past the game's font's made up by its patch.
uint32_t message_rgb(int color)
{
    switch (color) {
    case 24: return 0xEE4444;
    case 25: return 0x55EE77;
    case 26: return 0xF5E960;
    case 27: return 0x6C8CFF;
    case 28: return 0xE070E0;
    case 29: return 0x40E8E8;
    case 30: return 0x9A8CF0;
    case 31: return 0xCFA0EF;
    case 32: return 0xFA8072;
    case 34: return 0xFFA550;
    }
    return 0xFFFFFF;
}

// { status 1 written last, place, colour, type 1 "Received ...", frames (2), text (64, Shift-JIS) }
void take_messages()
{
    for (uint32_t i = 0; i < kMessages; i++) {
        uint8_t* m = g_message + i * kMessageSize;
        std::atomic_ref<uint8_t> status(m[0]);
        if (status.load(std::memory_order_acquire) != 1) {
            continue;
        }
        char text[65] = {};
        std::memcpy(text, m + 6, 64);
        std::string line = PC_LocGameToUi(text);
        if (m[3] == 1) {
            line = PC_LocFormat(TR("infection.received", "Received {0}"), { line });
        }
        ps2_log("[infection] message: %s", line.c_str());
        ps2::ap_notice(std::move(line), message_rgb(m[2]));
        status.store(0, std::memory_order_release);
    }
}

} // namespace

// The PINE server's threads. The client reads and writes between and during the game's frames, as
// it does PCSX2's: saveData and game are made once and stay.
unsigned char* game_infection_memory(unsigned int va, unsigned int n, bool write)
{
    static thread_local uint8_t none[8]; // (an address that isn't here reads 0 and keeps nothing)
    std::memset(none, 0, sizeof(none));
    g_heard.store(now_ms(), std::memory_order_relaxed);
    if (!g_ready.load(std::memory_order_acquire)) {
        return none; // (overlay 0: the client waits)
    }
    if (in(va, n, kSaveVa, PC_SAVE_FILE_SIZE)) {
        const uint32_t at = va - kSaveVa;
        if (in(at, n, kSpareAt, kSpareSize)) {
            return bytes(saveData->reserved[kSpareReserved], at - kSpareAt);
        }
        // Key items and the storage: the game goes by running copies, which a save is written from.
        if (in(at, n, offsetof(ccSaveData, impItemList), sizeof(saveData->impItemList))) {
            return reinterpret_cast<uint8_t*>(g_key_items) + (at - offsetof(ccSaveData, impItemList));
        }
        if (in(at, n, offsetof(ccSaveData, plItemList), sizeof(saveData->plItemList))) {
            return reinterpret_cast<uint8_t*>(g_storage) + (at - offsetof(ccSaveData, plItemList));
        }
        return static_cast<uint8_t*>(PC_Ps2SaveAt(at, n));
    }
    if (va == kOverlayVa) {
        none[0] = static_cast<uint8_t>(g_overlay.load(std::memory_order_relaxed));
        return none;
    }
    if (!write && in(va, n, kGameVa, offsetof(ccGame, layer))) {
        std::memcpy(none, bytes(*game, va - kGameVa), n);
        return none;
    }
    if (!write && va >= kMenuVa && va < kMenuVa + kMenuSize * 80 && in((va - kMenuVa) % kMenuSize, n, kMenuIndex, 2)) {
        const short index = PC_MenuList(static_cast<int>((va - kMenuVa) / kMenuSize))->index;
        std::memcpy(none, reinterpret_cast<const uint8_t*>(&index) + (va - kMenuVa) % kMenuSize - kMenuIndex, n);
        return none;
    }
    if (in(va, n, kMessageVa, sizeof(g_message))) {
        return g_message + (va - kMessageVa);
    }
    if (in(va, n, kPatchVa, sizeof(g_patch))) {
        return bytes(g_patch, va - kPatchVa);
    }
    if (write && va == kPatchVa) { // (its hook's 8 bytes)
        g_patch = 0;
        return none;
    }
    if (in(va, n, kKeyTradeVa, sizeof(g_key_trades))) {
        return bytes(g_key_trades, va - kKeyTradeVa);
    }
    if (in(va, n, kShopMarkVa, sizeof(g_shop_mark))) {
        return g_shop_mark + (va - kShopMarkVa);
    }
    for (size_t i = 0; i < std::size(kShops); i++) {
        if (in(va, n, kShops[i].va, sizeof(g_stock[i]))) {
            return bytes(g_stock[i], va - kShops[i].va);
        }
    }
    for (size_t i = 0; i < std::size(kKeyItems); i++) {
        if (in(va, n, kKeyItems[i].price_va, sizeof(g_price[i]))) {
            return bytes(g_price[i], va - kKeyItems[i].price_va);
        }
        if (in(va, n, kKeyItems[i].name_va, sizeof(g_name[i]))) {
            return bytes(g_name[i], va - kKeyItems[i].name_va);
        }
    }
    if (in(va, n, kTextVa, sizeof(g_text))) {
        return bytes(g_text, va - kTextVa);
    }
    return none;
}

// mother.cpp, ccLoadOverlay (ccGame::..., GameOverlay's order).
void PC_InfectionOverlay(GameOverlay overlay)
{
    if (!ps2::infection_ap_on()) {
        return;
    }
    static constexpr int kNumber[] = { 2, 3, 4, 1 }; // Demo, Desktop, Title, World
    g_ready.store(false, std::memory_order_release);
    show_key_items(false);
    reset_tables();
    g_overlay.store(kNumber[static_cast<int>(overlay)], std::memory_order_relaxed);
}

// Each buffer swap, on the game's thread (port/ps2/libgraph.cpp, by game_hooks.h).
void game_infection_poll()
{
    if (!ps2::infection_ap_on() || !saveData || !game) {
        return;
    }
    const long long heard = g_heard.load(std::memory_order_relaxed);
    const bool connected = heard && now_ms() - heard < 10000;
    const int overlay = g_overlay.load(std::memory_order_relaxed);
    bool ready = connected && (overlay == 1 || overlay == 3) && (game->status == 2 || game->status == 3 || game->status == 5);
    static const char* told = nullptr;
    const char* why = nullptr;
    if (ready && imoq_online_active()) {
        ready = false;
        why = TR("infection.play_offline", "Infection Archipelago works in Play offline only");
    }
    else if (ready && (saveData->parodyFlag || (!marked() && saveData->clearFlag != 0))) {
        ready = false;
        why = TR("infection.new_game", "Infection Archipelago needs a new Vol. 1 game");
    }
    if (why && why != told) {
        ps2::ap_notice(why, 0xFFA550);
        ps2_log("[infection] %s", why);
    }
    told = why;
    if (ready && !marked()) {
        mark_save();
    }
    static bool was = false;
    if (connected != was) {
        was = connected;
        ps2::ap_notice(connected ? TR("infection.connected", "Archipelago client connected") : TR("infection.disconnected", "Archipelago client disconnected"), 0xFFFFFF);
        ps2_log("[infection] the client %s", connected ? "is here" : "has gone");
    }
    if (ready) {
        g_key_items = ccKeyItems().data();
        g_storage = ccSharedStorage().data();
    }
    g_ready.store(ready, std::memory_order_release);
    if (ready) {
        take_messages();
        show_key_items(true);
    }
}

// sdmng.cpp: a save that plays Archipelago-Infection (with or without the client there).
bool PC_InfectionSave()
{
    return marked();
}

// sdmng.cpp, a new game.
void PC_InfectionNewGame(ccSaveData* data)
{
    std::memset(data->reserved + kMarkReserved, 0, kSpareReserved + kSpareSize - kMarkReserved);
}

// shoplist.cpp: the shops' stock with the client's items in it (0 items, 1 weapons, 2 magic), or null.
int** PC_InfectionShops(int kind)
{
    return g_shop_mark[0] && marked() ? g_shops[kind] : nullptr;
}

// tradelst.cpp: the party's trades of such a save, or null.
ccTradeList (*PC_InfectionPartyTrades())[16]
{
    if (!marked()) {
        return nullptr;
    }
    static ccTradeList list[20][16];
    static bool made = false;
    if (!made) {
        made = true;
        for (int m = 0; m < 20; m++) { // (18 to 20 aren't Infection's)
            const ccTradeList* from = m < 17 ? kInfectionPartyTrades[m] : vol1_spcDefTradeList[m];
            std::copy(from, from + 16, list[m]);
        }
    }
    return list;
}

// menu.cpp, the trade menus: key items on offer are shown (Infection hides them).
bool PC_InfectionKeyTrades()
{
    return g_key_trades == 0 && marked();
}
