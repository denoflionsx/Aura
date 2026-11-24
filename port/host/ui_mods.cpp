// See ui_mods.h. Milestone 1 of docs/ui-mods.md: the Lua host on the client, its sandbox, and the
// first drawing calls.
//
// The sandbox is the server's (docs/server-scripting.md, port/net/scripts.cpp on modern-server):
// only Lua's base (less dofile, loadfile, collectgarbage, require and binary chunks: `load` takes
// text only), string (less dump), table, math, utf8 and coroutine libraries are opened; io, os,
// debug and package aren't, so a script reaches nothing outside its state but the functions
// below. Every call into a mod (a file's body, an event's handler) has an instruction budget,
// checked every 1000 instructions, and each mod's state has a memory cap (its allocator refuses
// past it: an out-of-memory error that ends that call). An error ends only that call, logged with
// its place; an error in a "frame" handler stops that mod's frame handlers until the mods are
// loaded again (Ctrl+F5, the Mods window), so one broken frame doesn't log sixty times a second.
//
// Drawing: windows a mod's call left open are closed after it (ImGui requires every Begin to
// have its End), so an error halfway through a window can't upset the overlay's frame. Window
// names are the mod's own: a title's ImGui ID has the mod's name after "##".
#include "host/ui_mods.h"

#include "ps2/ps2_log.h"
#include "ps2/zip.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#endif

#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace fs = std::filesystem;

namespace host::ui_mods {

namespace {

using Clock = std::chrono::steady_clock;

long long env_ll(const char* name, long long def)
{
    const char* e = std::getenv(name);
    long long v = e ? std::atoll(e) : 0;
    return v > 0 ? v : def;
}

// A call's instructions: a frame's handlers share the frame with the game's picture, so far fewer
// than the server's 20 million; a file's body (its setup) gets more.
long long frame_budget()
{
    static const long long b = env_ll("IMOQ_UI_BUDGET", 2000000); // (instructions a mod's frame call may take)
    return b;
}
long long load_budget()
{
    return frame_budget() * 10;
}
size_t memory_cap()
{
    static const size_t m = static_cast<size_t>(env_ll("IMOQ_UI_MEMORY", 32)) << 20; // (MB a UI mod may hold)
    return m;
}

// A mod's scripts as read: its name and its ui/*.lua files, in name order.
struct Source {
    std::string mod;
    std::vector<std::pair<std::string, std::string>> files; // (path as shown, text)
};

struct Mod {
    std::string name;
    int files = 0;
    lua_State* L = nullptr;
    size_t bytes = 0;
    long long left = 0;
    std::vector<std::pair<std::string, int>> handlers; // event, function ref (registration order)
    bool frame_stopped = false;                         // an error in a frame handler (until a reload)
    std::string error;                                  // the last error
    int windows = 0;                                    // begin_window calls not yet ended, in this call
};

std::vector<std::unique_ptr<Mod>> g_mods;
std::atomic<bool> g_reload { false };
bool g_loaded = false;
std::string g_loaded_folder; // the mods folder they were read from (a change: read again)
// The latest error, shown in the corner for a while.
std::string g_notice;
Clock::time_point g_notice_at;
// Tests: sources instead of the mods folder, and where log lines go.
std::vector<Source>* g_test_sources = nullptr;
std::vector<std::string>* g_test_log = nullptr;

void say(const Mod& m, const std::string& line)
{
    if (g_test_log) {
        g_test_log->push_back(m.name + ": " + line);
        return;
    }
    ps2_log("[ui:%s] %s", m.name.c_str(), line.c_str());
}

void failed(Mod& m, const std::string& what)
{
    m.error = what;
    say(m, what);
    g_notice = m.name + ": " + what;
    g_notice_at = Clock::now();
}

Mod& mod_of(lua_State* L)
{
    return **static_cast<Mod**>(lua_getextraspace(L));
}

void* alloc(void* ud, void* ptr, size_t osize, size_t nsize)
{
    Mod* m = static_cast<Mod*>(ud);
    size_t old = ptr ? osize : 0;
    if (nsize == 0) {
        std::free(ptr);
        m->bytes -= old;
        return nullptr;
    }
    if (nsize > old && m->bytes - old + nsize > memory_cap()) {
        return nullptr; // (Lua raises "not enough memory" in the call that asked)
    }
    void* p = std::realloc(ptr, nsize);
    if (p) {
        m->bytes = m->bytes - old + nsize;
    }
    return p;
}

void hook(lua_State* L, lua_Debug*)
{
    Mod& m = mod_of(L);
    m.left -= 1000;
    if (m.left <= 0) {
        luaL_error(L, "took too long (its call ran out of instructions)");
    }
}

// Windows the call left open are ended (see the top).
void close_windows(Mod& m)
{
    for (; m.windows > 0; m.windows--) {
        ImGui::End();
    }
}

// A protected call with a budget: nargs below the function on the stack, no results. On an error
// the message is recorded with `what` and false returned.
bool call(Mod& m, int nargs, long long budget, const std::string& what)
{
    m.left = budget;
    m.windows = 0;
    lua_sethook(m.L, hook, LUA_MASKCOUNT, 1000);
    int r = lua_pcall(m.L, nargs, 0, 0);
    lua_sethook(m.L, nullptr, 0, 0);
    close_windows(m);
    if (r != LUA_OK) {
        const char* e = lua_tostring(m.L, -1);
        failed(m, what + ": " + (e ? e : "an error"));
        lua_pop(m.L, 1);
        return false;
    }
    return true;
}

std::string args_text(lua_State* L)
{
    std::string out;
    int n = lua_gettop(L);
    for (int i = 1; i <= n; i++) {
        size_t len = 0;
        const char* t = luaL_tolstring(L, i, &len);
        out += (i > 1 ? "\t" : "") + std::string(t, len);
        lua_pop(L, 1);
    }
    return out;
}

// ---- the functions mods call ----

// log(...), print(...): a line in the game's log.
int l_log(lua_State* L)
{
    say(mod_of(L), args_text(L));
    return 0;
}

// load(text [, name [, mode [, env]]]): Lua's, text chunks only.
int l_load(lua_State* L)
{
    size_t len = 0;
    const char* text = luaL_checklstring(L, 1, &len);
    const char* name = luaL_optstring(L, 2, "=(load)");
    if (len > 0 && text[0] == LUA_SIGNATURE[0]) {
        lua_pushnil(L);
        lua_pushstring(L, "binary chunks aren't allowed");
        return 2;
    }
    int env = !lua_isnone(L, 4) ? 4 : 0;
    if (luaL_loadbufferx(L, text, len, name, "t") != LUA_OK) {
        lua_pushnil(L);
        lua_insert(L, -2);
        return 2;
    }
    if (env) {
        lua_pushvalue(L, env);
        if (!lua_setupvalue(L, -2, 1)) {
            lua_pop(L, 1);
        }
    }
    return 1;
}

// on(event, fn): fn runs at each of the event ("frame": each presented frame, where a mod draws;
// "load": its scripts were loaded).
int l_on(lua_State* L)
{
    const char* ev = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (std::strcmp(ev, "frame") != 0 && std::strcmp(ev, "load") != 0) {
        return luaL_error(L, "no event \"%s\" (frame, load)", ev);
    }
    lua_pushvalue(L, 2);
    mod_of(L).handlers.emplace_back(ev, luaL_ref(L, LUA_REGISTRYINDEX));
    return 0;
}

bool opt_flag(lua_State* L, int t, const char* key)
{
    if (!lua_istable(L, t)) {
        return false;
    }
    lua_getfield(L, t, key);
    bool v = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return v;
}

ImGuiCond cond_arg(lua_State* L, int i)
{
    const char* c = luaL_optstring(L, i, "always");
    if (std::strcmp(c, "first") == 0) {
        return ImGuiCond_FirstUseEver;
    }
    if (std::strcmp(c, "once") == 0) {
        return ImGuiCond_Once;
    }
    if (std::strcmp(c, "appearing") == 0) {
        return ImGuiCond_Appearing;
    }
    return ImGuiCond_Always;
}

// ui.begin_window(title [, options]): true when its contents are to be drawn. Always end it with
// ui.end_window(), whatever it returned (as ImGui's Begin and End). Options: no_title,
// no_background, auto_resize, no_move, no_resize, no_scrollbar, no_inputs (clicks pass through to
// the game).
int l_begin_window(lua_State* L)
{
    Mod& m = mod_of(L);
    const char* title = luaL_checkstring(L, 1);
    if (!*title) {
        return luaL_error(L, "a window needs a title");
    }
    ImGuiWindowFlags f = ImGuiWindowFlags_NoFocusOnAppearing;
    if (opt_flag(L, 2, "no_title")) {
        f |= ImGuiWindowFlags_NoTitleBar;
    }
    if (opt_flag(L, 2, "no_background")) {
        f |= ImGuiWindowFlags_NoBackground;
    }
    if (opt_flag(L, 2, "auto_resize")) {
        f |= ImGuiWindowFlags_AlwaysAutoResize;
    }
    if (opt_flag(L, 2, "no_move")) {
        f |= ImGuiWindowFlags_NoMove;
    }
    if (opt_flag(L, 2, "no_resize")) {
        f |= ImGuiWindowFlags_NoResize;
    }
    if (opt_flag(L, 2, "no_scrollbar")) {
        f |= ImGuiWindowFlags_NoScrollbar;
    }
    if (opt_flag(L, 2, "no_inputs")) {
        f |= ImGuiWindowFlags_NoInputs;
    }
    std::string id = std::string(title) + "##ui:" + m.name; // (each mod's windows its own)
    bool open = ImGui::Begin(id.c_str(), nullptr, f);
    m.windows++;
    lua_pushboolean(L, open);
    return 1;
}

int l_end_window(lua_State* L)
{
    Mod& m = mod_of(L);
    if (m.windows <= 0) {
        return luaL_error(L, "end_window without a begin_window");
    }
    ImGui::End();
    m.windows--;
    return 0;
}

// Calls that draw into a window need one begun.
void need_window(lua_State* L)
{
    if (mod_of(L).windows <= 0) {
        luaL_error(L, "draw inside ui.begin_window ... ui.end_window");
    }
}

// ui.text(...): its arguments as text (tab-separated, as print).
int l_text(lua_State* L)
{
    need_window(L);
    std::string t = args_text(L);
    ImGui::TextUnformatted(t.c_str(), t.c_str() + t.size());
    return 0;
}

// ui.button(label): true when clicked.
int l_button(lua_State* L)
{
    need_window(L);
    const char* label = luaL_checkstring(L, 1);
    if (!*label) {
        return luaL_error(L, "a button needs a label");
    }
    lua_pushboolean(L, ImGui::Button(label));
    return 1;
}

int l_same_line(lua_State* L)
{
    need_window(L);
    ImGui::SameLine();
    return 0;
}

int l_separator(lua_State* L)
{
    need_window(L);
    ImGui::Separator();
    return 0;
}

// ui.set_next_window_pos(x, y [, when]): when "always" (the default), "first" (the first time
// ever), "once" (each load) or "appearing".
int l_set_next_window_pos(lua_State* L)
{
    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_checknumber(L, 2))), cond_arg(L, 3));
    return 0;
}

int l_set_next_window_size(lua_State* L)
{
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_checknumber(L, 2))), cond_arg(L, 3));
    return 0;
}

void open_api(lua_State* L)
{
    static const luaL_Reg libs[] = { { LUA_GNAME, luaopen_base }, { LUA_TABLIBNAME, luaopen_table }, { LUA_STRLIBNAME, luaopen_string },
        { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 }, { LUA_COLIBNAME, luaopen_coroutine } };
    for (const luaL_Reg& lib : libs) {
        luaL_requiref(L, lib.name, lib.func, 1);
        lua_pop(L, 1);
    }
    for (const char* name : { "dofile", "loadfile", "collectgarbage", "require" }) {
        lua_pushnil(L);
        lua_setglobal(L, name);
    }
    lua_getglobal(L, "string");
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_pop(L, 1);
    lua_register(L, "load", l_load);
    lua_register(L, "print", l_log);
    lua_register(L, "log", l_log);
    lua_register(L, "on", l_on);
    static const luaL_Reg ui[] = {
        { "begin_window", l_begin_window },
        { "end_window", l_end_window },
        { "text", l_text },
        { "button", l_button },
        { "same_line", l_same_line },
        { "separator", l_separator },
        { "set_next_window_pos", l_set_next_window_pos },
        { "set_next_window_size", l_set_next_window_size },
        { nullptr, nullptr },
    };
    luaL_newlib(L, ui);
    lua_setglobal(L, "ui");
}

// ---- loading ----

bool lua_file(const std::string& rel, std::string* name)
{
    // ui/<name>.lua, or <folder>/ui/<name>.lua in a zip made of the mod's folder
    std::string p = rel;
    std::replace(p.begin(), p.end(), '\\', '/');
    size_t at = p.rfind("ui/");
    if (at == std::string::npos || (at != 0 && p[at - 1] != '/') || p.size() < 4 || p.compare(p.size() - 4, 4, ".lua") != 0) {
        return false;
    }
    if (p.find('/', at + 3) != std::string::npos || std::count(p.begin(), p.begin() + static_cast<long>(at), '/') > 1) {
        return false; // (only ui/'s own files, and ui/ at the top or one folder down)
    }
    *name = p;
    return true;
}

// The mods that are on, with their scripts.
std::vector<Source> read_sources()
{
    std::vector<Source> out;
    std::vector<fs::path> dirs; // (a mod's folder or zip)
#ifdef IMOQ_HAVE_ASSETS
    fs::path folder = assets::mods_folder();
    if (!folder.empty()) {
        for (const assets::ModEntry& e : assets::mods_list()) {
            if (e.enabled) {
                dirs.push_back(folder / fs::u8path(e.name));
            }
        }
    }
#endif
    if (const char* e = std::getenv("IMOQ_UI_MOD")) { // IMOQ_UI_MOD=dir[;dir...]: mod folders of UI scripts loaded besides the mods folder's (testing a mod)
        std::stringstream ss(e);
        std::string d;
        while (std::getline(ss, d, ';')) {
            if (!d.empty()) {
                dirs.push_back(fs::u8path(d));
            }
        }
    }
    std::error_code ec;
    for (const fs::path& d : dirs) {
        Source s;
        s.mod = d.filename().u8string();
        if (fs::is_directory(d, ec)) {
            for (const auto& f : fs::directory_iterator(d / "ui", ec)) {
                std::string name;
                if (f.is_regular_file(ec) && lua_file("ui/" + f.path().filename().u8string(), &name)) {
                    std::ifstream in(f.path(), std::ios::binary);
                    std::stringstream text;
                    text << in.rdbuf();
                    s.files.emplace_back(name, text.str());
                }
            }
        }
        else {
            ps2::ZipReader zip;
            if (zip.open(d)) {
                for (const auto& e : zip.entries()) {
                    std::string name;
                    if (lua_file(e.name, &name)) {
                        std::string text(static_cast<size_t>(e.size), '\0');
                        if (zip.read(e, 0, text.size(), text.data())) {
                            s.files.emplace_back(name.substr(name.rfind("ui/")), text);
                        }
                    }
                }
            }
        }
        std::sort(s.files.begin(), s.files.end());
        if (!s.files.empty()) {
            out.push_back(std::move(s));
        }
    }
    return out;
}

void unload()
{
    for (auto& m : g_mods) {
        close_windows(*m);
        lua_close(m->L);
    }
    g_mods.clear();
}

void emit(Mod& m, const char* event)
{
    std::vector<int> refs;
    for (const auto& [ev, ref] : m.handlers) {
        if (ev == event) {
            refs.push_back(ref);
        }
    }
    for (int ref : refs) {
        lua_rawgeti(m.L, LUA_REGISTRYINDEX, ref);
        if (!call(m, 0, std::strcmp(event, "frame") == 0 ? frame_budget() : load_budget(), std::string("on(\"") + event + "\")")) {
            if (std::strcmp(event, "frame") == 0) {
                m.frame_stopped = true;
                say(m, "its frame handlers are stopped until the UI mods are loaded again (Ctrl+F5)");
                return;
            }
        }
    }
}

void load_all()
{
    unload();
    std::vector<Source> sources = g_test_sources ? *g_test_sources : read_sources();
    for (Source& src : sources) {
        auto m = std::make_unique<Mod>();
        m->name = src.mod;
        m->files = static_cast<int>(src.files.size());
        m->L = lua_newstate(alloc, m.get());
        if (!m->L) {
            continue;
        }
        *static_cast<Mod**>(lua_getextraspace(m->L)) = m.get();
        open_api(m->L);
        for (const auto& [name, text] : src.files) {
            std::string chunk = "@" + src.mod + "/" + name;
            if (luaL_loadbufferx(m->L, text.data(), text.size(), chunk.c_str(), "t") != LUA_OK) {
                const char* e = lua_tostring(m->L, -1);
                failed(*m, e ? e : "doesn't load");
                lua_pop(m->L, 1);
                continue;
            }
            call(*m, 0, load_budget(), name);
        }
        emit(*m, "load");
        if (!g_test_log) {
            ps2_log("[ui] %s: %d script(s) loaded%s", m->name.c_str(), m->files, m->error.empty() ? "" : " (with an error)");
        }
        g_mods.push_back(std::move(m));
    }
    g_loaded = true;
}

// The latest error, in a small window in the bottom left corner for 12 seconds.
void draw_notice()
{
    if (g_notice.empty() || Clock::now() - g_notice_at > std::chrono::seconds(12)) {
        return;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + 8, vp->WorkPos.y + vp->WorkSize.y - 8), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(vp->WorkSize.x * 0.6f, vp->WorkSize.y * 0.3f));
    ImGui::Begin("##ui-mods-notice", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs);
    ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "UI mod error");
    ImGui::PushTextWrapPos(vp->WorkSize.x * 0.58f);
    ImGui::TextUnformatted(g_notice.c_str());
    ImGui::PopTextWrapPos();
    ImGui::TextDisabled("Ctrl+F5 loads the UI mods again");
    ImGui::End();
}

} // namespace

void request_reload()
{
    g_reload = true;
}

bool active()
{
    if (!g_loaded) {
        return true; // (the first frame: read them)
    }
    for (const auto& m : g_mods) {
        if (!m->frame_stopped) {
            for (const auto& h : m->handlers) {
                if (h.first == "frame") {
                    return true;
                }
            }
        }
    }
    return !g_notice.empty() && Clock::now() - g_notice_at < std::chrono::seconds(12);
}

void frame()
{
    std::string folder;
#ifdef IMOQ_HAVE_ASSETS
    folder = assets::mods_folder().u8string();
#endif
    if (!g_loaded || g_reload.exchange(false) || folder != g_loaded_folder) {
        g_loaded_folder = folder;
        load_all();
    }
    for (auto& m : g_mods) {
        if (!m->frame_stopped) {
            emit(*m, "frame");
        }
    }
    draw_notice();
}

std::vector<Status> status()
{
    std::vector<Status> out;
    for (const auto& m : g_mods) {
        Status s;
        s.mod = m->name;
        s.files = m->files;
        s.running = !m->frame_stopped;
        s.error = m->error;
        out.push_back(s);
    }
    return out;
}

// ---- self-test ----

int selftest()
{
    int failures = 0;
    auto check = [&](bool ok, const char* what) {
        std::fprintf(stderr, "[ui-selftest] %s: %s\n", ok ? "ok" : "FAILED", what);
        failures += ok ? 0 : 1;
    };
    std::vector<std::string> log;
    std::vector<Source> sources;
    g_test_log = &log;
    g_test_sources = &sources;
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 720);
    unsigned char* px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
    auto run_frames = [&](int n) {
        for (int i = 0; i < n; i++) {
            io.DeltaTime = 1.0f / 60.0f;
            ImGui::NewFrame();
            frame();
            ImGui::Render();
        }
    };
    auto logged = [&](const char* text) {
        for (const std::string& l : log) {
            if (l.find(text) != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    auto mod_named = [&](const char* name) -> Mod* {
        for (auto& m : g_mods) {
            if (m->name == name) {
                return m.get();
            }
        }
        return nullptr;
    };

    sources = {
        { "hud", { { "ui/a.lua", "frames = 0\n"
                                 "on('load', function() log('loaded') end)\n"
                                 "on('frame', function()\n"
                                 "  frames = frames + 1\n"
                                 "  ui.set_next_window_pos(10, 10, 'first')\n"
                                 "  if ui.begin_window('Kite', { no_title = true, auto_resize = true }) then\n"
                                 "    ui.text('HP', 63, '/', 63) ui.same_line() ui.separator()\n"
                                 "    if ui.button('Reset') then frames = 0 end\n"
                                 "  end\n"
                                 "  ui.end_window()\n"
                                 "  if frames == 3 then log('three frames') end\n"
                                 "end)\n" },
                       { "ui/b.lua", "log('b sees frames', frames)\n" } } },
        { "sandbox", { { "ui/s.lua", "log('io', io, 'os', os, 'require', require, 'dump', string.dump, 'debug', debug)\n"
                                     "local f, e = load(string.char(27) .. 'Lua')\n"
                                     "log('binary', f, e)\n"
                                     "log('hud global', frames)\n" } } },
        { "loop", { { "ui/l.lua", "on('frame', function() while true do end end)\n" } } },
        { "hog", { { "ui/h.lua", "local t = {} for i = 1, 1e9 do t[i] = string.rep('x', 1000) .. i end\n" } } },
        { "unended", { { "ui/u.lua", "n = 0\non('frame', function() n = n + 1 ui.begin_window('Open') ui.text('x') error('halfway') end)\n" } } },
        { "extra", { { "ui/e.lua", "on('frame', function() ui.end_window() end)\n" } } },
        { "outside", { { "ui/o.lua", "on('frame', function() ui.text('no window') end)\n" } } },
        { "badevent", { { "ui/v.lua", "on('nonsense', function() end)\n" } } },
        { "syntax", { { "ui/x.lua", "this is not lua\n" } } },
    };
    run_frames(5);
    check(g_mods.size() == sources.size(), "every mod with scripts is loaded");
    check(logged("hud: loaded"), "on(\"load\") runs");
    check(logged("hud: three frames"), "on(\"frame\") runs each frame");
    check(logged("hud: b sees frames\t0"), "a mod's files share its state, in name order");
    check(logged("sandbox: io\tnil\tos\tnil\trequire\tnil\tdump\tnil\tdebug\tnil"), "io, os, require, string.dump and debug aren't there");
    check(logged("sandbox: binary\tnil\tbinary chunks aren't allowed"), "load refuses binary chunks");
    check(logged("sandbox: hud global\tnil"), "mods don't see each other's globals");
    check(logged("loop: on(\"frame\"): ") && logged("took too long"), "a loop without end is stopped by the budget");
    check(mod_named("loop") && mod_named("loop")->frame_stopped, "... and that mod's frame handlers stop");
    check(logged("hog: ui/h.lua: not enough memory"), "the memory cap stops a mod that takes too much");
    check(mod_named("unended") && mod_named("unended")->frame_stopped && logged("halfway"), "an error inside a window is caught (and the window closed)");
    check(logged("extra: on(\"frame\"): ") && logged("end_window without a begin_window"), "end_window without begin_window is an error");
    check(logged("outside: on(\"frame\"): ") && logged("draw inside ui.begin_window"), "drawing outside a window is an error");
    check(logged("badevent: ui/v.lua: ") && logged("no event \"nonsense\""), "an unknown event is an error");
    check(logged("syntax: "), "a script that doesn't parse is reported");
    Mod* hud = mod_named("hud");
    check(hud && !hud->frame_stopped && hud->error.empty(), "the other mods' errors don't touch a good one");
    ImDrawData* dd = ImGui::GetDrawData();
    check(dd && dd->CmdListsCount > 0, "the frame drew (ImGui's Begin and End stayed matched)");

    log.clear();
    request_reload();
    run_frames(1);
    check(logged("hud: loaded") && logged("loop: on(\"frame\")"), "a reload loads every mod again and runs stopped ones");

    unload();
    g_loaded = false;
    g_test_log = nullptr;
    g_test_sources = nullptr;
    ImGui::DestroyContext(ctx);
    std::fprintf(stderr, "[ui-selftest] %s\n", failures ? "some checks failed" : "every check passed");
    return failures ? 1 : 0;
}

} // namespace host::ui_mods
