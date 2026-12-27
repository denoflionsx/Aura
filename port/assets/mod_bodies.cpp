// Bodies that mods add (the site's wiki, "New bodies"): a mod folder's bodies.json lists them, each
// a body file the mod brings (DATA/DATA.BIN/spc/<file>/, any name the disc doesn't use) with the
// built-in body it stands in for (its base: whose voice, face, height and place in the story it
// takes) and its class. port/game/body.cpp numbers them after the 18 built-in bodies, in the mods'
// load order.
//
//   { "bodies": [ { "file": "cmalbody", "name": "Malon", "base": "Kite", "class": "Twin Blade",
//                   "portrait": "DATA/DATA.BIN/spc/CMALBODY.CCS/portrait.png" } ] }
//
// "base" and "class" take a number (0-17, 0-5) or a name. A body needs no animations of its own:
// moves it lacks come from its base's file and its class's, made to fit it (body.cpp:
// PC_RetargetAnim). "portrait", a PNG in the mod, takes the place of its base's face on the menus
// (body_portrait.cpp).
#include "assets/ccs.h"
#include "assets/json.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace {

const char* const kCastNames[18] = { "Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone", "Piros",
    "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba" };
const char* const kClassNames[6] = { "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster" };
// The built-in bodies' classes (their files' letters: tu bu bu bu hb la bu tu ha wm wm tu bu la ha hb wm wm).
const int kCastClass[18] = { 0, 1, 1, 1, 2, 4, 1, 0, 3, 5, 5, 0, 1, 4, 3, 2, 5, 5 };

struct Body {
    std::string file, name;
    int base = 0, cls = 0;
    std::filesystem::path portrait; // (empty: its base's)
};

std::once_flag g_once;
std::atomic<bool> g_read { false }; // (the list is read once the mods are mounted: before, there's none)
std::vector<Body> g_bodies;

std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// A number in [0, n) or one of the names (any case), else -1.
int pick(const assets::Json* v, const char* const* names, int n)
{
    if (!v) {
        return -1;
    }
    if (v->is_number()) {
        long long i = v->as_int();
        return i >= 0 && i < n ? static_cast<int>(i) : -1;
    }
    if (v->is_string()) {
        for (int i = 0; i < n; i++) {
            if (lower(v->str()) == lower(names[i])) {
                return i;
            }
        }
    }
    return -1;
}

bool valid_file(const std::string& f)
{
    // A CCS name the file list takes (filelib.cpp: up to 27 characters with ".CCS"), letters and digits.
    if (f.empty() || f.size() > 23) {
        return false;
    }
    return std::all_of(f.begin(), f.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
}

void load()
{
    ps2::HostAllocScope host_alloc;
    std::vector<std::filesystem::path> dirs = ps2::cdvd_overlay_dirs(); // (the top layer first)
    std::reverse(dirs.begin(), dirs.end());                            // (the load order: later mods after)
    for (const auto& dir : dirs) {
        std::error_code ec;
        std::filesystem::path p = dir / "bodies.json";
        if (!std::filesystem::is_regular_file(p, ec)) {
            continue;
        }
        std::ifstream f(p, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        assets::Json doc;
        try {
            doc = assets::parse(text);
        }
        catch (const std::exception& e) {
            ps2_log("[bodies] %s: %s", p.u8string().c_str(), e.what());
            continue;
        }
        const assets::Json* list = doc.find("bodies");
        if (!list || !list->is_array()) {
            ps2_log("[bodies] %s: no \"bodies\" list", p.u8string().c_str());
            continue;
        }
        for (const assets::Json& b : list->items()) {
            const assets::Json* file = b.find("file");
            Body body;
            body.file = file && file->is_string() ? lower(file->str()) : "";
            if (body.file.size() > 4 && body.file.substr(body.file.size() - 4) == ".ccs") {
                body.file.resize(body.file.size() - 4);
            }
            if (!valid_file(body.file)) {
                ps2_log("[bodies] %s: a body's \"file\" isn't a file name (letters and digits, up to 23): left out", p.u8string().c_str());
                continue;
            }
            body.base = std::max(0, pick(b.find("base"), kCastNames, 18));
            int cls = pick(b.find("class"), kClassNames, 6);
            body.cls = cls >= 0 ? cls : kCastClass[body.base];
            const assets::Json* name = b.find("name");
            body.name = name && name->is_string() && !name->str().empty() ? name->str().substr(0, 23) : body.file;
            if (const assets::Json* portrait = b.find("portrait"); portrait && portrait->is_string() && !portrait->str().empty()) {
                try {
                    body.portrait = dir / assets::safe_relative(portrait->str());
                }
                catch (const std::exception& e) {
                    ps2_log("[bodies] %s: %s's portrait: %s", p.u8string().c_str(), body.name.c_str(), e.what());
                }
            }
            auto same = std::find_if(g_bodies.begin(), g_bodies.end(), [&](const Body& o) { return o.file == body.file; });
            if (same != g_bodies.end()) {
                *same = body; // (a later mod's entry for the same file replaces it)
                continue;
            }
            if (g_bodies.size() >= 64) {
                ps2_log("[bodies] more than 64 bodies: %s left out", body.file.c_str());
                continue;
            }
            uint32_t lsn = 0, size = 0;
            if (!ps2::cdvd_overlay(("DATA/spc/" + body.file + ".ccs").c_str(), &lsn, &size)) {
                ps2_log("[bodies] %s: the mods have no DATA/DATA.BIN/spc/%s: left out", p.u8string().c_str(), body.file.c_str());
                continue;
            }
            ps2_log("[bodies] %s (%s): body %d, standing in for %s, a %s", body.name.c_str(), body.file.c_str(), 18 + static_cast<int>(g_bodies.size()),
                kCastNames[body.base], kClassNames[body.cls]);
            g_bodies.push_back(body);
        }
    }
    g_read = true;
}

void copy(char* dst, int size, const std::string& s)
{
    if (dst && size > 0) {
        std::snprintf(dst, static_cast<size_t>(size), "%s", s.c_str());
    }
}

} // namespace

namespace assets {

// body_portrait.cpp: mod body i's "portrait", or empty.
std::filesystem::path mod_body_portrait_file(int i)
{
    return g_read && i >= 0 && i < static_cast<int>(g_bodies.size()) ? g_bodies[static_cast<size_t>(i)].portrait : std::filesystem::path();
}

} // namespace assets

// main.cpp, once the mods are mounted: their bodies.json files read.
extern "C" void imoq_mod_bodies_read(void)
{
    std::call_once(g_once, load);
}

// The mods' bodies: how many, or -1 before they're read.
extern "C" int imoq_mod_body_count(void)
{
    return g_read ? static_cast<int>(g_bodies.size()) : -1;
}

// Mod body i: its file, its name, the built-in body it stands in for and its class; 0 past the end.
extern "C" int imoq_mod_body(int i, char* file, int file_size, char* name, int name_size, int* base, int* cls)
{
    if (!g_read || i < 0 || i >= static_cast<int>(g_bodies.size())) {
        return 0;
    }
    const Body& b = g_bodies[static_cast<size_t>(i)];
    copy(file, file_size, b.file);
    copy(name, name_size, b.name);
    if (base) {
        *base = b.base;
    }
    if (cls) {
        *cls = b.cls;
    }
    return 1;
}
