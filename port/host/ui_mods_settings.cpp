// UI mods' settings and layouts (milestone 5 of docs/ui-mods.md).
//
// Settings: each mod has a global `settings` table, loaded from ui-settings/<mod>.json beside the
// game when the mod loads and written back when it changes (looked at every two seconds, and at
// a reload), so what a player chose stays. Only plain values are kept: numbers, strings,
// booleans and tables of them (functions and the like are skipped). settings.default{...} fills
// in what's missing.
//
// Savedata: each mod also has a global `savedata` table, kept with the loaded save rather than beside
// the game (port/ps2/savedata.h: the save's dhmodNN file, written when the game saves). It's {} until
// a save loads, then that save's (on("save_loaded") runs); changes are handed over a few times a
// second and go into the save file at its next save. The same plain values as settings.
//
// Layouts: in layout mode (Ctrl+F6, the Mods window) every mod window can be moved and resized,
// even one made click-through; where the player puts each is kept with the mod's settings (by
// window title, its place as fractions of the window it's in, its size over the UI scale) and,
// outside layout mode, wins over where the mod itself puts it. Windows that take the mouse can also
// be dragged outside layout mode; that place is kept the same way.
#include "ps2/savedata.h"
#include "host/ui_mods_internal.h"

#include "assets/json.h"
#include "host/debug_overlay.h"
#include "ps2/dynlib.h"
#include "ps2/ps2_log.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace host::ui_mods {

namespace {

bool g_layout_mode = false;
int g_layout_frames = 0; // frames since layout mode was turned on
std::string g_settings_dir; // tests: elsewhere than beside the game

fs::path settings_path(const Mod& m)
{
    fs::path dir = g_settings_dir.empty() ? fs::u8path(ps2::exe_dir()) / "ui-settings" : fs::u8path(g_settings_dir);
    std::string name;
    for (char c : m.name) { // (a file name of the mod's: no folder separators)
        name += (c == '/' || c == '\\' || c == ':') ? '_' : c;
    }
    return dir / fs::u8path(name + ".json");
}

// A Lua value as JSON (depth-limited; what can't be kept is null).
assets::Json to_json(lua_State* L, int i, int depth)
{
    i = lua_absindex(L, i);
    switch (lua_type(L, i)) {
    case LUA_TBOOLEAN:
        return assets::Json(lua_toboolean(L, i) != 0);
    case LUA_TNUMBER:
        if (lua_isinteger(L, i)) {
            return assets::Json(static_cast<long long>(lua_tointeger(L, i)));
        }
        return assets::Json(static_cast<double>(lua_tonumber(L, i)));
    case LUA_TSTRING:
        return assets::Json(std::string(lua_tostring(L, i)));
    case LUA_TTABLE: {
        if (depth > 16) {
            return assets::Json();
        }
        lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, i));
        bool array = n > 0;
        if (array) { // (only 1..n: else an object)
            lua_pushnil(L);
            while (lua_next(L, i)) {
                lua_pop(L, 1);
                if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 1 || lua_tointeger(L, -1) > n) {
                    array = false;
                }
            }
        }
        if (array) {
            assets::Json a = assets::Json::array();
            for (lua_Integer k = 1; k <= n; k++) {
                lua_rawgeti(L, i, k);
                a.push(to_json(L, -1, depth + 1));
                lua_pop(L, 1);
            }
            return a;
        }
        assets::Json o = assets::Json::object();
        lua_pushnil(L);
        while (lua_next(L, i)) {
            int vt = lua_type(L, -1);
            if ((lua_type(L, -2) == LUA_TSTRING || lua_isinteger(L, -2)) && (vt == LUA_TBOOLEAN || vt == LUA_TNUMBER || vt == LUA_TSTRING || vt == LUA_TTABLE)) {
                lua_pushvalue(L, -2);
                std::string key = lua_tostring(L, -1);
                lua_pop(L, 1);
                o.set(key, to_json(L, -1, depth + 1));
            }
            lua_pop(L, 1);
        }
        return o;
    }
    default:
        return assets::Json();
    }
}

// The key text a whole number gives (lua_tostring of an integer): its value.
static bool integer_key(const std::string& k, lua_Integer& out)
{
    size_t i = k.size() > 1 && k[0] == '-' ? 1 : 0;
    if (k.size() == i || k.size() - i > 18 || (k[i] == '0' && k.size() > i + 1) || (i == 1 && k == "-0")) {
        return false;
    }
    lua_Integer n = 0;
    for (size_t c = i; c < k.size(); c++) {
        if (k[c] < '0' || k[c] > '9') {
            return false;
        }
        n = n * 10 + (k[c] - '0');
    }
    out = i ? -n : n;
    return true;
}

void push_json(lua_State* L, const assets::Json& j)
{
    switch (j.kind()) {
    case assets::Json::BOOL: lua_pushboolean(L, j.as_bool()); break;
    case assets::Json::INT: lua_pushinteger(L, static_cast<lua_Integer>(j.as_int())); break;
    case assets::Json::FLOAT: lua_pushnumber(L, j.as_double()); break;
    case assets::Json::STRING: lua_pushstring(L, j.str().c_str()); break;
    case assets::Json::ARRAY:
        lua_createtable(L, static_cast<int>(j.size()), 0);
        for (size_t k = 0; k < j.size(); k++) {
            push_json(L, j[k]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
        }
        break;
    case assets::Json::OBJECT:
        lua_createtable(L, 0, static_cast<int>(j.size()));
        for (const auto& [k, v] : j.members()) {
            // A key a whole number was written from (to_json: a table that isn't a list, such as
            // slots 4 and 1 alone) comes back a number, as the mod had it: "4", "-2", "0", not
            // "04", "+4" or "4.0".
            lua_Integer n = 0;
            if (integer_key(k, n)) {
                push_json(L, v);
                lua_rawseti(L, -2, n);
            }
            else {
                push_json(L, v);
                lua_setfield(L, -2, k.c_str());
            }
        }
        break;
    default: lua_pushnil(L); break;
    }
}

// settings.default{ key = value, ... }: the keys missing from the settings get those values.
int l_default(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_getglobal(L, "settings");
    if (!lua_istable(L, -1)) {
        return luaL_error(L, "settings isn't a table any more");
    }
    int s = lua_gettop(L);
    lua_pushnil(L);
    while (lua_next(L, 1)) {
        lua_pushvalue(L, -2);
        lua_rawget(L, s);
        bool missing = lua_isnil(L, -1);
        lua_pop(L, 1);
        if (missing) {
            lua_pushvalue(L, -2);
            lua_pushvalue(L, -2);
            lua_rawset(L, s);
        }
        lua_pop(L, 1);
    }
    return 0;
}

// What the file keeps: the settings, and the layout under "__layout".
std::string settings_text(Mod& m)
{
    lua_getglobal(m.L, "settings");
    assets::Json j = lua_istable(m.L, -1) ? to_json(m.L, -1, 0) : assets::Json::object();
    lua_pop(m.L, 1);
    if (!j.is_object()) {
        j = assets::Json::object();
    }
    j.erase("default");
    if (!m.layout.empty()) {
        assets::Json lay = assets::Json::object();
        for (const auto& [title, l] : m.layout) {
            assets::Json w = assets::Json::object();
            w.set("x", assets::Json(static_cast<double>(l.x)));
            w.set("y", assets::Json(static_cast<double>(l.y)));
            w.set("w", assets::Json(static_cast<double>(l.w)));
            w.set("h", assets::Json(static_cast<double>(l.h)));
            if (l.scale != 1.0f) {
                w.set("scale", assets::Json(static_cast<double>(l.scale)));
            }
            lay.set(title, w);
        }
        j.set("__layout", lay);
    }
    return assets::dumps(j);
}

} // namespace

void settings_open_api(Mod& m)
{
    lua_State* L = m.L;
    std::string text;
    std::error_code ec;
    fs::path path = settings_path(m);
    if (fs::exists(path, ec)) {
        std::ifstream in(path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        text = ss.str();
    }
    assets::Json j = assets::Json::object();
    if (!text.empty()) {
        try {
            j = assets::parse(text);
        }
        catch (const std::exception& e) {
            say(m, std::string("ui-settings: ") + e.what() + " (its settings start again)");
            j = assets::Json::object();
        }
    }
    if (!j.is_object()) {
        j = assets::Json::object();
    }
    m.layout.clear();
    if (const assets::Json* lay = j.find("__layout"); lay && lay->is_object()) {
        for (const auto& [title, w] : lay->members()) {
            const assets::Json *x = w.find("x"), *y = w.find("y"), *ww = w.find("w"), *hh = w.find("h");
            if (x && y && ww && hh && x->is_number() && y->is_number() && ww->is_number() && hh->is_number()) {
                Layout& l = m.layout[title];
                l.x = static_cast<float>(x->as_double());
                l.y = static_cast<float>(y->as_double());
                l.w = static_cast<float>(ww->as_double());
                l.h = static_cast<float>(hh->as_double());
                const assets::Json* sc = w.find("scale");
                l.scale = sc && sc->is_number() ? std::clamp(static_cast<float>(sc->as_double()), 0.5f, 3.0f) : 1.0f;
            }
        }
        j.erase("__layout");
    }
    push_json(L, j);
    lua_pushcfunction(L, l_default);
    lua_setfield(L, -2, "default");
    lua_setglobal(L, "settings");
    m.settings_saved = settings_text(m);
}

void settings_save(Mod& m, bool now)
{
    std::string text = settings_text(m);
    if (text == m.settings_saved) {
        m.settings_seen = text;
        return;
    }
    if (!now && text != m.settings_seen) {
        m.settings_seen = text; // (still changing, as while a window is dragged: written once it stops)
        return;
    }
    fs::path path = settings_path(m);
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        if (!out) {
            say(m, "ui-settings: can't write " + path.u8string());
            return;
        }
    }
    fs::rename(tmp, path, ec);
    if (ec) { // (Windows, when the old file can't be replaced in place: removed first)
        fs::remove(path, ec);
        fs::rename(tmp, path, ec);
    }
    if (ec) {
        fs::remove(tmp, ec);
        say(m, "ui-settings: can't write " + path.u8string());
        return;
    }
    m.settings_saved = text;
}

// ---- layouts ----

bool layout_mode()
{
    return g_layout_mode;
}

void layout_toggle()
{
    g_layout_mode = !g_layout_mode;
    g_layout_frames = 0;
}

void layout_frame()
{
    if (g_layout_mode) {
        g_layout_frames++;
    }
}

// Layout mode's first frame: mods still place their windows (they start where the mod put them).
bool layout_first_frame()
{
    return g_layout_mode && g_layout_frames <= 1;
}

// The player drags this window (by an empty part) outside layout mode.
bool layout_dragging(const std::string& id)
{
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (g_layout_mode || !g || !g->MovingWindow || !g->MovingWindow->RootWindow) {
        return false;
    }
    return id == g->MovingWindow->RootWindow->Name;
}

// Before a mod window's Begin: where the player put it (layout mode: once, then the player drags).
void layout_before(Mod& m, const std::string& title, bool sized, bool dragging)
{
    if (dragging) {
        GImGui->NextWindowData.HasFlags &= ~ImGuiNextWindowDataFlags_HasPos; // (not the mod's place)
        return;
    }
    auto it = m.layout.find(title);
    if (it == m.layout.end()) {
        return;
    }
    if (g_layout_mode && !layout_first_frame()) {
        return; // (the player moves it now)
    }
    ImVec2 d = ImGui::GetIO().DisplaySize;
    float s = overlay::ui_scale();
    ImVec2 p(it->second.x * d.x, it->second.y * d.y);
    if (sized && it->second.w > 0 && it->second.h > 0) {
        // Kept at another window size or UI scale, it may not fit now: no bigger than the window
        // and inside it, before Begin (keep_on_screen's fix after Begin only takes the next frame,
        // so the mod would lay its contents out over the old size, past the window's edge).
        ImVec2 z(it->second.w * s, it->second.h * s);
        if (d.x > 0 && d.y > 0) {
            z.x = std::min(z.x, d.x);
            z.y = std::min(z.y, d.y);
            p.x = std::clamp(p.x, 0.0f, d.x - z.x);
            p.y = std::clamp(p.y, 0.0f, d.y - z.y);
        }
        ImGui::SetNextWindowSize(z, ImGuiCond_Always);
    }
    ImGui::SetNextWindowPos(p, ImGuiCond_Always);
}

// After it: in layout mode, where it is now is kept, and it's outlined with its name; dragged, its
// place is kept.
void layout_after(Mod& m, const std::string& title, bool dragging)
{
    if (dragging) {
        ImVec2 d = ImGui::GetIO().DisplaySize;
        ImVec2 p = ImGui::GetWindowPos();
        if (d.x > 0 && d.y > 0) {
            Layout& l = m.layout[title];
            l.x = p.x / d.x;
            l.y = p.y / d.y;
        }
        return;
    }
    if (!g_layout_mode || layout_first_frame()) {
        return;
    }
    ImVec2 d = ImGui::GetIO().DisplaySize;
    float s = overlay::ui_scale();
    ImVec2 p = ImGui::GetWindowPos(), z = ImGui::GetWindowSize();
    Layout& l = m.layout[title];
    if (d.x > 0 && d.y > 0) {
        l.x = p.x / d.x;
        l.y = p.y / d.y;
        l.w = z.x / s;
        l.h = z.y / s;
    }
    // The wheel over it: its scale (the mod sizes its contents by ui.layout_scale).
    float wheel = ImGui::GetIO().MouseWheel;
    if (wheel != 0.0f && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
        l.scale = std::clamp(std::round(l.scale * (wheel > 0 ? 1.1f : 1.0f / 1.1f) * 20.0f) / 20.0f, 0.5f, 3.0f);
    }
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    fg->AddRect(p, ImVec2(p.x + z.x, p.y + z.y), IM_COL32(255, 210, 60, 230), 0, 0, 2.0f);
    std::string label = m.name + ": " + title;
    if (l.scale != 1.0f) {
        char pct[24];
        std::snprintf(pct, sizeof pct, " (%d%%)", static_cast<int>(std::lround(l.scale * 100)));
        label += pct;
    }
    fg->AddText(ImVec2(p.x + 4, p.y - ImGui::GetFontSize() - 2), IM_COL32(255, 210, 60, 255), label.c_str());
}

void layout_reset(Mod& m)
{
    m.layout.clear();
}

void layout_forget(Mod& m, const std::string& title)
{
    m.layout.erase(title);
}

float layout_scale(const Mod& m, const std::string& title)
{
    auto it = m.layout.find(title);
    return it == m.layout.end() ? 1.0f : it->second.scale;
}

// Layout mode's own panel: what it is, Done and Reset.
bool draw_layout_panel()
{
    if (!g_layout_mode) {
        return false;
    }
    bool reset = false;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + 8), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::Begin("##ui-mods-layout", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.25f, 1.0f), "Moving the UI mods' windows");
    ImGui::TextUnformatted("Drag them into place; drag a corner to resize.");
    if (ImGui::Button("Done (Ctrl+F6)")) {
        layout_toggle();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset all")) {
        reset = true;
    }
    ImGui::End();
    return reset;
}

void settings_test_dir(const std::string& dir)
{
    g_settings_dir = dir;
}


namespace {

unsigned g_savedata_serial;      // the store's, as last taken
assets::Json g_savedata_loaded;  // the loaded save's file (mod name -> value)

std::string savedata_text(Mod& m)
{
    lua_getglobal(m.L, "savedata");
    assets::Json j = lua_istable(m.L, -1) ? to_json(m.L, -1, 0) : assets::Json::object();
    lua_pop(m.L, 1);
    if (!j.is_object() || j.members().empty()) {
        return "";
    }
    std::string text = assets::dumps(j);
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) {
        text.pop_back();
    }
    return text;
}

// m's value as the store keeps it (the loaded save's, with the changes since) as its `savedata`
// (a fresh table without one).
void savedata_set(Mod& m)
{
    assets::Json v;
    std::string text = ps2::savedata::get(m.name);
    if (!text.empty()) {
        try {
            v = assets::parse(text);
        }
        catch (const std::exception&) {
        }
    }
    if (v.is_object()) {
        push_json(m.L, v);
    }
    else {
        lua_newtable(m.L);
    }
    lua_setglobal(m.L, "savedata");
    m.savedata_pushed = savedata_text(m);
    m.savedata_quiet = 0;
}

} // namespace

void savedata_open_api(Mod& m)
{
    savedata_take(); // (a load the frame hasn't taken yet: taken here)
    savedata_set(m);
}

// Each frame, before the mods' handlers: a save loaded since? Then its file is parsed, every mod's
// value in it handed back to the store (those of mods not loaded now too: theirs stay), and each
// loaded mod gets its own. Returns whether one was.
bool savedata_take()
{
    std::string loaded;
    unsigned serial = ps2::savedata::serial(&loaded);
    if (serial == g_savedata_serial) {
        return false;
    }
    g_savedata_serial = serial;
    g_savedata_loaded = assets::Json::object();
    if (!loaded.empty()) {
        try {
            assets::Json j = assets::parse(loaded);
            if (j.is_object()) {
                g_savedata_loaded = j;
            }
        }
        catch (const std::exception&) {
        }
    }
    for (const auto& [name, v] : g_savedata_loaded.members()) {
        if (v.is_object()) {
            std::string text = assets::dumps(v);
            while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) {
                text.pop_back();
            }
            ps2::savedata::put(name, text);
        }
    }
    return true;
}

void savedata_reset(Mod& m)
{
    savedata_set(m);
}

// ... and a mod's changes to the store (a few times a second).
void savedata_push(Mod& m, bool now)
{
    if (ps2::savedata::serial(nullptr) != g_savedata_serial) {
        return; // (a save loaded since this frame began: its own first, next frame)
    }
    if (!now && m.savedata_quiet) {
        m.savedata_quiet--;
        return;
    }
    std::string text = savedata_text(m);
    if (text == m.savedata_pushed) {
        return;
    }
    if (text.size() > IMOQ_SAVEDATA_MAX / 4) {
        if (m.savedata_pushed != "!") {
            say(m, "savedata: more than " + std::to_string(IMOQ_SAVEDATA_MAX / 4) + " bytes isn't kept");
            m.savedata_pushed = "!";
        }
        m.savedata_quiet = 30; // (about five seconds: turning it into text is the cost)
        return;
    }
    ps2::savedata::put(m.name, text);
    m.savedata_pushed = text;
}

} // namespace host::ui_mods
