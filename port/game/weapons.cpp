// Weapons that mods add (port/assets/mod_weapons.cpp: weapons.json), as the game's own records:
// ccGetEquipParam gives them for numbers past its tables, so menus, fights, shops and saves take
// them as any weapon. A save keeps the number: one whose mod is gone reads as "Missing weapon",
// which stays where it is and can't be put on, until the mod is back.
#include "pc_language.h"
#include "pc_loc.h"
#include "portability.h"
#include "source/common.h"
#include "source/equiptbl.h"
#include "source/shoplist.h"
#include "source/skill.h"
#include "source/skilltbl.h"
#include "system/font.h"
#include "../assets/mod_weapons.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>

extern "C" void ps2_log(const char* fmt, ...);

decltype(&equipShopItemList[0]) equipShopItemListVol(); // shoplist.cpp

namespace {

const int kClasses = 6;

struct Added {
    imoq_mod_weapon from;
    std::string text;
    ccEquipmentParam param;
};

std::deque<Added> g_added; // (records stay where they are: the game keeps pointers to them)
std::string g_missing_text;
ccEquipmentParam g_missing[kClasses];
std::atomic<bool> g_ready { false };
std::mutex g_mutex; // (the host's thread asks too: ui_data.cpp)

bool same_word(const char* a, const char* b)
{
    for (; *a && *b; a++, b++) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
    }
    return *a == *b;
}

// A skill by its name, as the menus show it in English, or its number; -1 when there's none.
int skill_of(const char* s)
{
    const int count = 304;
    if (!*s) {
        return -1;
    }
    char* end;
    long n = strtol(s, &end, 10);
    if (!*end) {
        return n > 1 && n < count ? (int)n : -1;
    }
    for (int i = 2; i < count; i++) {
        if (skillTbl[i].name && same_word(skillTbl[i].name, s)) {
            return i;
        }
    }
    return -1;
}

// The game's description of the class's first weapon ("Lv. 1: Weapon for Twin Blade.", a line, the
// button's help) in the player's language, with this level and middle line.
std::string describe(const ccEquipmentParam& first, int level, const char* middle)
{
    std::string line = ccKanjiStrSeparate(first.str, 0), help = ccKanjiStrSeparate(first.str, 2);
    size_t at = line.find_first_of("0123456789");
    if (at != std::string::npos) {
        size_t end = line.find_first_not_of("0123456789", at);
        line.replace(at, (end == std::string::npos ? line.size() : end) - at, std::to_string(level));
    }
    return line + '\0' + middle + '\0' + help + '\0';
}

void build()
{
    for (int c = 0; c < kClasses; c++) {
        const ccEquipmentParam& first = ccGetEquipTable(c)[0];
        ccEquipmentParam& m = g_missing[c];
        memset(&m, 0, sizeof m);
        m.name = TRG("weapons.missing", "Missing weapon");
        m.str = TRG("weapons.missing_help", "Its mod isn't installed.\0\0");
        m.ccsname = first.ccsname;
        m.auraSW = -1;
        m.level = 99; // (no class puts it on)
        m.skillID[0] = m.skillID[1] = m.skillID[2] = -1;
    }
    imoq_mod_weapon w;
    for (int i = 0; imoq_mod_weapon_get(i, &w); i++) {
        const ccEquipmentParam& first = ccGetEquipTable(w.cls)[0];
        Added& a = g_added.emplace_back();
        a.from = w;
        a.text = describe(first, w.level, w.text);
        ccEquipmentParam& p = a.param;
        memset(&p, 0, sizeof p);
        p.name = a.from.name;
        p.ccsname = a.from.file[0] ? a.from.file : first.ccsname;
        p.auraSW = (short)w.glow;
        short* stats = &p.elm.battleAbility.pAtk; // (sixteen shorts in a row, as ui_data.cpp reads them)
        for (int k = 0; k < 16; k++) {
            stats[k] = (short)(w.stats[k] * 10);
        }
        memcpy(&p.beff.drainHP, w.effects, sizeof w.effects);
        p.code = (('1' + w.cls) << 24) | w.id; // (ccGetItemEditCode: its number)
        int n = 0;
        p.skillID[0] = p.skillID[1] = p.skillID[2] = -1;
        for (const char* s : w.skills) {
            int id = skill_of(s);
            if (id >= 0) {
                p.skillID[n++] = (short)id;
            }
            else if (*s) {
                ps2_log("[weapons] %s: no skill \"%s\": left out", w.key, s);
            }
        }
        p.price = w.price;
        p.str = a.text.c_str();
    }
}

bool ready()
{
    if (!g_ready.load(std::memory_order_acquire)) {
        if (imoq_mod_weapon_count() < 0) { // (boot, before the mods are read)
            return false;
        }
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_ready.load(std::memory_order_relaxed)) {
            build();
            g_ready.store(true, std::memory_order_release);
        }
    }
    return true;
}

} // namespace

// Whether a mod that's loaded adds this one.
bool PC_AddedWeaponKnown(int category, int id)
{
    return id >= IMOQ_ADDED_WEAPON_FIRST && ready()
        && std::any_of(g_added.begin(), g_added.end(), [&](const Added& a) { return a.from.cls == category && a.from.id == id; });
}

// The n-th added weapon's class and number; false past the last.
bool PC_AddedWeaponAt(int n, int* category, int* id)
{
    if (!ready() || n < 0 || n >= (int)g_added.size()) {
        return false;
    }
    *category = g_added[n].from.cls;
    *id = g_added[n].from.id;
    return true;
}

// common.cpp, ccGetEquipParam: a weapon past the game's own table, or null.
ccEquipmentParam* PC_AddedWeapon(int category, int id)
{
    if (category < 0 || category >= kClasses || id < IMOQ_ADDED_WEAPON_FIRST || id > 0x7FFF || !ready()) {
        return nullptr;
    }
    for (Added& a : g_added) {
        if (a.from.cls == category && a.from.id == id) {
            return &a.param;
        }
    }
    return &g_missing[category];
}

// menu.cpp: a server's weapon shop's stock, the mods' weapons after the game's, -1 after the last.
int* PC_EquipShopList(int server)
{
    int* own = equipShopItemListVol()[server];
    static std::array<int, ShopListSlots + 1> list; // (the game thread's)
    int n = 0;
    while (n < ShopStockSlots && own[n] >= 0) {
        list[n] = own[n];
        n++;
    }
    if (ready()) {
        for (const Added& a : g_added) {
            if (!(a.from.shops & 1 << server)) {
                continue;
            }
            if (n == ShopListSlots) {
                static bool told = false;
                if (!told) {
                    told = true;
                    ps2_log("[weapons] a shop holds %d: the rest of the mods' weapons for it are left out", (int)ShopListSlots);
                }
                break;
            }
            list[n++] = a.from.cls << 16 | a.from.id;
        }
    }
    std::fill(list.begin() + n, list.end(), -1);
    return list.data();
}

// port/game/oracle.cpp, IMOQ_TEST_WEAPON: the class's added weapon with that id, or -1.
int PC_AddedWeaponByKey(int category, const char* key)
{
    if (ready()) {
        for (const Added& a : g_added) {
            if (a.from.cls == category && !strcmp(a.from.key, key)) {
                return a.from.id;
            }
        }
    }
    return -1;
}
