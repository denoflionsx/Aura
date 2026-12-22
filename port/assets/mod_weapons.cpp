// Weapons that mods add (the site's wiki, "New weapons"): a mod folder's weapons.json lists them.
// port/game/weapons.cpp gives them to the game, beside its own.
//
//   { "weapons": [ { "id": "moonlit_edge", "name": "Moonlit Edge", "class": "Heavy Blade", "level": 20,
//       "model": "cw2hmoon", "stats": { "Physical attack": 18 }, "skills": [ "Gan Break" ],
//       "price": 5000, "shops": [ "Delta" ] } ] }
//
// A save keeps a weapon as its class and a number. An added one's number comes from its id alone,
// so it stays the same whatever other mods are there and whatever order they load in.
#include "assets/mod_weapons.h"
#include "assets/ccs.h"
#include "assets/json.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using assets::Json;

const char* const kClassNames[6] = { "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster" };
const char* const kServerNames[5] = { "Delta", "Theta", "Lambda", "Sigma", "Omega" };
// (the names game.item_info gives: port/host/ui_mods_game.cpp)
const char* const kStats[16] = { "Physical attack", "Physical defense", "Physical accuracy", "Physical evade", "Magical attack", "Magical defense",
    "Magical accuracy", "Magical evade", "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness", "Spirit", "Body" };
const char* const kEffects[5] = { "Life Drain", "Skill Drain", "Critical Hit", "Death", "No Damage" };
const char* const kGlows[8] = { "Plain", "", "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" }; // auraSW
const size_t kMaxWeapons = 512;

std::vector<imoq_mod_weapon> g_weapons;
bool g_read = false;
std::once_flag g_once;

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

template <size_t N>
int pick(const std::string& s, const char* const (&names)[N])
{
    for (size_t i = 0; i < N; i++) {
        if (names[i][0] && lower(s) == lower(names[i])) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::string text_of(const Json& w, const char* field, bool required, size_t most)
{
    const Json* v = w.find(field);
    if (!v) {
        if (required) {
            throw std::runtime_error(std::string("no \"") + field + "\"");
        }
        return "";
    }
    if (!v->is_string() || (required && v->str().empty())) {
        throw std::runtime_error(std::string("\"") + field + "\" isn't text");
    }
    const std::string& s = v->str();
    // (the menus' font and widths: plain characters, one line)
    if (s.size() > most || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= 0x20 && c < 0x7F; })) {
        throw std::runtime_error(std::string("\"") + field + "\" can have up to " + std::to_string(most) + " plain characters");
    }
    return s;
}

int number_of(const Json& v, const std::string& what, int least, int most)
{
    if (!v.is_number() || v.as_int() < least || v.as_int() > most) {
        throw std::runtime_error("\"" + what + "\" is a whole number from " + std::to_string(least) + " to " + std::to_string(most));
    }
    return static_cast<int>(v.as_int());
}

int number_in(const Json& w, const char* field, int otherwise, int least, int most)
{
    const Json* v = w.find(field);
    return v ? number_of(*v, field, least, most) : otherwise;
}

template <size_t N>
void named_numbers(const Json& w, const char* field, const char* const (&names)[N], short* out)
{
    const Json* v = w.find(field);
    if (!v) {
        return;
    }
    if (!v->is_object()) {
        throw std::runtime_error(std::string("\"") + field + "\" isn't a list of names and numbers");
    }
    for (const auto& [name, value] : v->members()) {
        int k = pick(name, names);
        if (k < 0) {
            throw std::runtime_error(std::string("\"") + field + "\" has no \"" + name + "\"");
        }
        out[k] = static_cast<short>(number_of(value, name, -999, 999));
    }
}

bool is_file_name(const std::string& f)
{
    return !f.empty() && f.size() <= 23 && std::all_of(f.begin(), f.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
}

int id_of(const std::string& key)
{
    uint32_t h = 2166136261u; // FNV-1a. Saves hold what this gives: it can't change.
    for (unsigned char c : key) {
        h = (h ^ c) * 16777619u;
    }
    return IMOQ_ADDED_WEAPON_FIRST + static_cast<int>(h % 31000u); // (a save's number is a short)
}

// What's wrong with equip/<file>.CCS as a weapon of class cls, "" when nothing: the game looks a
// loaded file up by the name inside it and its models by that name (ccSpcChar's weapons), and
// halts when they aren't there.
std::string model_trouble(const std::string& file, int cls)
{
    std::vector<uint8_t> d;
    if (!ps2::cdvd_read_file("DATA/equip/" + file + ".ccs", &d)) {
        return "(equip/" + file + ") isn't in the game or the mods";
    }
    try {
        if (d.size() > 18 && d[0] == 0x1F && d[1] == 0x8B) { // (as the disc has them)
            d = assets::gunzip_bytes(d);
        }
        assets::CcsNames names = assets::ccs_names(d);
        if (names.file != file) {
            return "(equip/" + file + ") is named " + names.file + " inside";
        }
        for (const char* part : cls == 0 ? std::vector<const char*> { "r", "l" } : std::vector<const char*> { "" }) {
            std::string model = "MDL_" + file + part;
            if (std::find(names.parts.begin(), names.parts.end(), model) == names.parts.end()) {
                return "(equip/" + file + ") has no " + model + (cls == 0 ? " (a Twin Blade's file has one for each hand)" : "");
            }
        }
    }
    catch (const std::exception& e) {
        return "(equip/" + file + ") doesn't read: " + e.what();
    }
    return "";
}

imoq_mod_weapon weapon_of(const Json& w)
{
    if (!w.is_object()) {
        throw std::runtime_error("not a weapon");
    }
    imoq_mod_weapon out {};
    auto put = [](char* to, size_t size, const std::string& s) { std::snprintf(to, size, "%s", s.c_str()); };
    std::string key = lower(text_of(w, "id", true, sizeof out.key - 1));
    if (!std::all_of(key.begin(), key.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-' || c == '.'; })) {
        throw std::runtime_error("\"id\" takes letters, digits, _, - and .");
    }
    put(out.key, sizeof out.key, key);
    out.id = id_of(key);
    put(out.name, sizeof out.name, text_of(w, "name", true, sizeof out.name - 1));
    put(out.text, sizeof out.text, text_of(w, "description", false, sizeof out.text - 1));
    if (const Json* c = w.find("class"); c && c->is_number()) {
        out.cls = number_of(*c, "class", 0, 5);
    }
    else {
        std::string cls = text_of(w, "class", true, 31);
        out.cls = pick(cls, kClassNames);
        if (out.cls < 0) {
            throw std::runtime_error("no class \"" + cls + "\"");
        }
    }
    std::string file = lower(text_of(w, "model", true, 27));
    if (file.size() > 4 && file.substr(file.size() - 4) == ".ccs") {
        file.resize(file.size() - 4);
    }
    if (!is_file_name(file)) {
        throw std::runtime_error("\"model\" isn't a file name (letters, digits and _, up to 23)");
    }
    put(out.file, sizeof out.file, file);
    if (std::string why = model_trouble(file, out.cls); !why.empty()) {
        ps2_log("[weapons] %s: its model %s: the class's first weapon's instead", out.key, why.c_str());
        out.file[0] = 0;
    }
    out.level = number_in(w, "level", 1, 1, 99);
    out.price = number_in(w, "price", 0, 0, 9999999);
    out.glow = -1;
    if (std::string glow = text_of(w, "glow", false, 31); !glow.empty() && (out.glow = pick(glow, kGlows)) < 0) {
        throw std::runtime_error("no glow \"" + glow + "\"");
    }
    named_numbers(w, "stats", kStats, out.stats);
    named_numbers(w, "effects", kEffects, out.effects);
    if (const Json* skills = w.find("skills")) {
        if (!skills->is_array() || skills->size() > 3) {
            throw std::runtime_error("\"skills\" is a list of up to 3");
        }
        for (size_t i = 0; i < skills->size(); i++) {
            const Json& s = skills->items()[i];
            if (!s.is_string() && !s.is_number()) {
                throw std::runtime_error("\"skills\" takes names or numbers");
            }
            put(out.skills[i], sizeof out.skills[i], s.is_number() ? std::to_string(s.as_int()) : s.str());
        }
    }
    if (const Json* shops = w.find("shops")) {
        if (!shops->is_array()) {
            throw std::runtime_error("\"shops\" is a list of servers");
        }
        for (const Json& s : shops->items()) {
            int server = s.is_string() ? pick(s.str(), kServerNames) : -1;
            if (server < 0) {
                throw std::runtime_error("\"shops\" takes Delta, Theta, Lambda, Sigma and Omega");
            }
            out.shops |= 1 << server;
        }
    }
    return out;
}

void add(const imoq_mod_weapon& w, const std::string& from)
{
    auto same = std::find_if(g_weapons.begin(), g_weapons.end(), [&](const imoq_mod_weapon& o) { return !std::strcmp(o.key, w.key); });
    if (same != g_weapons.end()) {
        ps2_log("[weapons] %s: replaces the weapon \"%s\" of a mod before it", from.c_str(), w.key);
        *same = w;
        return;
    }
    for (const imoq_mod_weapon& o : g_weapons) {
        if (o.cls == w.cls && o.id == w.id) {
            ps2_log("[weapons] %s: \"%s\" gets the same number as \"%s\": left out (another \"id\" gives it another)", from.c_str(), w.key, o.key);
            return;
        }
    }
    if (g_weapons.size() >= kMaxWeapons) {
        ps2_log("[weapons] more than %zu weapons: %s left out", kMaxWeapons, w.key);
        return;
    }
    ps2_log("[weapons] %s (%s): %s %d", w.name, w.key, kClassNames[w.cls], w.id);
    g_weapons.push_back(w);
}

void load()
{
    ps2::HostAllocScope host_alloc;
    std::vector<std::filesystem::path> dirs = ps2::cdvd_overlay_dirs(); // (the top layer first)
    std::reverse(dirs.begin(), dirs.end());                            // (the load order: later mods after)
    for (const auto& dir : dirs) {
        std::error_code ec;
        std::filesystem::path p = dir / "weapons.json";
        if (!std::filesystem::is_regular_file(p, ec)) {
            continue;
        }
        const std::string from = p.u8string();
        std::ifstream f(p, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Json doc;
        const Json* list = nullptr;
        try {
            doc = assets::parse(text);
            list = doc.is_object() ? doc.find("weapons") : nullptr;
            if (!list || !list->is_array()) {
                throw std::runtime_error("no \"weapons\" list");
            }
        }
        catch (const std::exception& e) {
            ps2_log("[weapons] %s: %s", from.c_str(), e.what());
            continue;
        }
        for (size_t i = 0; i < list->size(); i++) {
            try {
                add(weapon_of(list->items()[i]), from);
            }
            catch (const std::exception& e) {
                ps2_log("[weapons] %s: weapon %zu left out: %s", from.c_str(), i + 1, e.what());
            }
        }
    }
    g_read = true;
}

} // namespace

// main.cpp, once the mods are mounted.
extern "C" void imoq_mod_weapons_read(void)
{
    std::call_once(g_once, load);
}

extern "C" int imoq_mod_weapon_count(void)
{
    return g_read ? static_cast<int>(g_weapons.size()) : -1;
}

extern "C" int imoq_mod_weapon_get(int i, imoq_mod_weapon* out)
{
    if (!g_read || !out || i < 0 || i >= static_cast<int>(g_weapons.size())) {
        return 0;
    }
    *out = g_weapons[static_cast<size_t>(i)];
    return 1;
}
