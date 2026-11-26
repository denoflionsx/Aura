// UI mods' hotkeys (issue #2, request 28): input.bind(id, name, default_key) registers one, and
// on("hotkey", fn(id)) runs when the player presses it, outside text boxes. The press is the
// player's action (a menu.act or input.press in that call counts as a click's). The player rebinds
// or clears each in the Mods window; the runtime keeps their choice in ui-settings/hotkeys.txt.
//
// A key the game's controls use (the Controller window), the overlay's own keys, or another mod's
// hotkey isn't taken: the hotkey stays unbound, and the Mods window says what has the key.
#include "host/ui_mods_internal.h"

#include "host/debug_overlay.h"
#include "host/input.h"
#include "ps2/dynlib.h"
#include <imgui.h>

#include <SDL3/SDL.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

namespace fs = std::filesystem;

namespace host::ui_mods {

namespace {

const int kMods = SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT;

// The player's choices: "mod\tid" -> the key ("" when cleared). Loaded once, saved when changed.
std::map<std::string, std::string> g_saved;
bool g_saved_loaded = false;
std::string g_dir; // tests: elsewhere than beside the game

struct Pressed {
    std::string mod, id;
};
std::vector<Pressed> g_pressed;

// The Mods window's rebinding: which hotkey waits for a key.
std::string g_capture_mod, g_capture_id;

fs::path saved_path()
{
    fs::path dir = g_dir.empty() ? fs::u8path(ps2::exe_dir()) / "ui-settings" : fs::u8path(g_dir);
    return dir / "hotkeys.txt";
}

void load_saved()
{
    if (g_saved_loaded) {
        return;
    }
    g_saved_loaded = true;
    std::ifstream f(saved_path());
    std::string line;
    while (std::getline(f, line)) {
        size_t eq = line.rfind('=');
        if (eq != std::string::npos && line.find('\t') < eq) {
            g_saved[line.substr(0, eq)] = line.substr(eq + 1);
        }
    }
}

void save_saved()
{
    std::error_code ec;
    fs::create_directories(saved_path().parent_path(), ec);
    std::ofstream f(saved_path(), std::ios::trunc);
    f << "# UI mods' hotkeys as the player bound them (the Mods window): mod<tab>id=key, empty when cleared\n";
    for (const auto& [k, v] : g_saved) {
        f << k << '=' << v << '\n';
    }
}

std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

// "Ctrl+Shift+P" -> scancode and modifiers; false when it isn't a key.
bool parse(const std::string& text, int* sc, int* mods)
{
    *sc = 0;
    *mods = 0;
    size_t start = 0;
    while (true) {
        size_t plus = text.find('+', start);
        if (plus == std::string::npos || plus == text.size() - 1) {
            break;
        }
        std::string m = lower(text.substr(start, plus - start));
        if (m == "ctrl" || m == "control") {
            *mods |= SDL_KMOD_CTRL;
        }
        else if (m == "shift") {
            *mods |= SDL_KMOD_SHIFT;
        }
        else if (m == "alt") {
            *mods |= SDL_KMOD_ALT;
        }
        else {
            return false;
        }
        start = plus + 1;
    }
    SDL_Scancode s = SDL_GetScancodeFromName(text.substr(start).c_str());
    if (s == SDL_SCANCODE_UNKNOWN) {
        return false;
    }
    *sc = s;
    return true;
}

std::string format(int sc, int mods)
{
    if (!sc) {
        return "";
    }
    std::string s;
    if (mods & SDL_KMOD_CTRL) {
        s += "Ctrl+";
    }
    if (mods & SDL_KMOD_SHIFT) {
        s += "Shift+";
    }
    if (mods & SDL_KMOD_ALT) {
        s += "Alt+";
    }
    return s + SDL_GetScancodeName(static_cast<SDL_Scancode>(sc));
}

int norm_mods(int mods)
{
    int m = 0;
    if (mods & SDL_KMOD_CTRL) {
        m |= SDL_KMOD_CTRL;
    }
    if (mods & SDL_KMOD_SHIFT) {
        m |= SDL_KMOD_SHIFT;
    }
    if (mods & SDL_KMOD_ALT) {
        m |= SDL_KMOD_ALT;
    }
    return m;
}

// What else has this key ("" when nothing): the game's controls, the overlay, another hotkey.
std::string key_taken(int sc, int mods, const Mod* self_mod, const std::string& self_id)
{
    if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE) {
        return "the overlay (Esc, Backspace and Delete)";
    }
    if (!mods) {
        std::string game = input::key_use(sc);
        if (!game.empty()) {
            return "the game's " + game;
        }
    }
    std::string ov = overlay::key_use(sc, mods);
    if (!ov.empty()) {
        return "the overlay's " + ov;
    }
    for (const auto& m : mods_loaded()) {
        for (const Hotkey& h : m->hotkeys) {
            if (h.sc == sc && h.mods == mods && !(m.get() == self_mod && h.id == self_id)) {
                return m->name + "'s " + h.name;
            }
        }
    }
    return "";
}

// The key the hotkey gets: the player's choice if any, else the mod's default; nothing if taken.
void resolve(Mod& m, Hotkey& h)
{
    load_saved();
    auto it = g_saved.find(m.name + "\t" + h.id);
    std::string want = it != g_saved.end() ? it->second : h.deflt;
    h.sc = 0;
    h.mods = 0;
    h.clash.clear();
    int sc, mods;
    if (want.empty() || !parse(want, &sc, &mods)) {
        return;
    }
    std::string taken = key_taken(sc, mods, &m, h.id);
    if (!taken.empty()) {
        h.clash = format(sc, mods) + " is " + taken;
        return;
    }
    h.sc = sc;
    h.mods = mods;
}

// input.bind(id, name, default_key) -> the key it got, or nil and why.
int l_bind(lua_State* L)
{
    Mod& m = mod_of(L);
    std::string id = luaL_checkstring(L, 1);
    std::string name = luaL_checkstring(L, 2);
    std::string deflt = luaL_optstring(L, 3, "");
    int sc, mods;
    if (id.empty() || id.find('\t') != std::string::npos || id.find('=') != std::string::npos) {
        return luaL_error(L, "input.bind: an id without tabs or =");
    }
    if (!deflt.empty() && !parse(deflt, &sc, &mods)) {
        return luaL_error(L, "input.bind: no key \"%s\" (names as \"P\", \"F7\", \"Ctrl+Shift+K\")", deflt.c_str());
    }
    Hotkey* h = nullptr;
    for (Hotkey& x : m.hotkeys) {
        if (x.id == id) {
            h = &x;
        }
    }
    if (!h) {
        if (m.hotkeys.size() >= 32) {
            return luaL_error(L, "input.bind: at most 32 hotkeys a mod");
        }
        m.hotkeys.push_back(Hotkey {});
        h = &m.hotkeys.back();
        h->id = id;
    }
    h->name = name;
    h->deflt = deflt;
    resolve(m, *h);
    if (h->sc) {
        lua_pushstring(L, format(h->sc, h->mods).c_str());
        return 1;
    }
    lua_pushnil(L);
    lua_pushstring(L, h->clash.empty() ? "unbound" : h->clash.c_str());
    return 2;
}

// input.hotkey(id) -> the key it's on now ("" when none).
int l_hotkey(lua_State* L)
{
    Mod& m = mod_of(L);
    const char* id = luaL_checkstring(L, 1);
    for (const Hotkey& h : m.hotkeys) {
        if (h.id == id) {
            lua_pushstring(L, format(h.sc, h.mods).c_str());
            return 1;
        }
    }
    lua_pushstring(L, "");
    return 1;
}

} // namespace

void open_hotkeys(lua_State* L)
{
    lua_getglobal(L, "input");
    lua_pushcfunction(L, l_bind);
    lua_setfield(L, -2, "bind");
    lua_pushcfunction(L, l_hotkey);
    lua_setfield(L, -2, "hotkey");
    lua_pop(L, 1);
}

bool hotkey_key(int sc, int mods, bool repeat, bool typing)
{
    mods = norm_mods(mods);
    if (!g_capture_mod.empty()) {
        if (repeat) {
            return true;
        }
        if (sc == SDL_SCANCODE_LCTRL || sc == SDL_SCANCODE_RCTRL || sc == SDL_SCANCODE_LSHIFT || sc == SDL_SCANCODE_RSHIFT || sc == SDL_SCANCODE_LALT
            || sc == SDL_SCANCODE_RALT) {
            return true; // (a modifier alone: wait for the key it goes with)
        }
        for (const auto& m : mods_loaded()) {
            if (m->name != g_capture_mod) {
                continue;
            }
            for (Hotkey& h : m->hotkeys) {
                if (h.id != g_capture_id) {
                    continue;
                }
                if (sc == SDL_SCANCODE_ESCAPE) {
                    break; // (cancelled)
                }
                std::string key = (sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE) ? "" : format(sc, mods);
                load_saved();
                g_saved[m->name + "\t" + h.id] = key;
                save_saved();
                resolve(*m, h);
            }
        }
        g_capture_mod.clear();
        g_capture_id.clear();
        return true;
    }
    if (repeat || typing || layout_mode()) {
        return false;
    }
    for (const auto& m : mods_loaded()) {
        for (const Hotkey& h : m->hotkeys) {
            if (h.sc && h.sc == sc && h.mods == mods) {
                g_pressed.push_back(Pressed { m->name, h.id });
            }
        }
    }
    return false;
}

bool hotkey_capturing()
{
    return !g_capture_mod.empty();
}

std::vector<std::pair<std::string, std::string>> hotkeys_pressed()
{
    std::vector<std::pair<std::string, std::string>> out;
    for (const Pressed& p : g_pressed) {
        out.emplace_back(p.mod, p.id);
    }
    g_pressed.clear();
    return out;
}

void draw_hotkeys(const std::string& mod)
{
    for (const auto& m : mods_loaded()) {
        if (m->name != mod) {
            continue;
        }
        for (Hotkey& h : m->hotkeys) {
            if (g_capture_mod.empty()) {
                resolve(*m, h); // (the game's controls may have changed: a key taken or freed since)
            }
            ImGui::PushID(h.id.c_str());
            ImGui::Bullet();
            ImGui::TextUnformatted(h.name.c_str());
            ImGui::SameLine();
            bool waiting = g_capture_mod == m->name && g_capture_id == h.id;
            std::string label = waiting ? "press a key (Esc: cancel, Backspace: none)" : h.sc ? format(h.sc, h.mods) : "none";
            if (ImGui::SmallButton(label.c_str())) {
                g_capture_mod = m->name;
                g_capture_id = h.id;
            }
            if (!h.sc && !h.clash.empty()) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "(%s)", h.clash.c_str());
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Default")) {
                load_saved();
                g_saved.erase(m->name + "\t" + h.id);
                save_saved();
                resolve(*m, h);
            }
            ImGui::PopID();
        }
    }
}

void hotkeys_test_capture(const std::string& mod, const std::string& id)
{
    g_capture_mod = mod;
    g_capture_id = id;
}

void hotkeys_test_dir(const std::string& dir)
{
    g_dir = dir;
    g_saved.clear();
    g_saved_loaded = false;
}

} // namespace host::ui_mods
