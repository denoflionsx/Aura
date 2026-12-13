// The rows of the port's pages in the desktop's Options menu (port/include/pc_desktop.h,
// docs/desktop.md): what the overlay's Graphics & Display window sets, as a list of choices the
// game's own menu windows draw. Each change applies and is saved at once (imoq_settings.ini).
#include "include/pc_desktop.h"
#include "include/pc_loc.h"

#if __has_include("net/online.h") // (the online branch: its pages, port/host/desktop_world.cpp, desktop_updates.cpp)
#define IMOQ_DT_ONLINE 1
#endif

#include "host/config_file.h"
#include "host/mod_updates.h"
#include "host/discord.h"
#include "host/host.h"
#include "host/settings.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/language.h"
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace host::settings {
namespace {

void copy(char* dst, int size, const std::string& s)
{
    if (dst && size > 0) {
        std::snprintf(dst, static_cast<size_t>(size), "%s", s.c_str());
    }
}

// A row: its label, its choices' names, which one the settings hold now, and taking choice c.
struct Row {
    PC_LocText label;
    std::vector<std::string> (*names)();
    int (*now)(const RenderSettings& s);
    void (*take)(RenderSettings& s, int c);
};

std::vector<std::string> list(std::initializer_list<const char*> l)
{
    return std::vector<std::string>(l.begin(), l.end());
}

// The resolution: the window's, a scale of it, or a multiple of the PS2's picture. (The game's
// text draws no percent sign: scales are written x0.75.)
const int kPercents[] = { 50, 75, 100, 125, 150, 200 };
const int kMsaa[] = { 1, 2, 4, 8 };

bool same_as(const RenderSettings& a, const RenderSettings& b)
{
    return a.resolution_mode == b.resolution_mode && a.resolution_percent == b.resolution_percent && a.ps2_scale == b.ps2_scale
        && a.aspect_mode == b.aspect_mode && a.upscale_filter == b.upscale_filter && a.texture_filter == b.texture_filter
        && a.msaa_samples == b.msaa_samples && a.dof_mode == b.dof_mode && a.shadow_mode == b.shadow_mode && a.ps2_anti_flicker == b.ps2_anti_flicker
        && a.dynamic_timestep == b.dynamic_timestep && a.interpolation == b.interpolation;
}

const Row kDisplay[] = {
    { TRGN("options.look", "Look"), [] { return list({ TRG("options.modern_pc", "Modern PC"), TRG("options.classic_ps2", "Classic PS2"), TRG("options.your_own", "Your own") }); },
        [](const RenderSettings& s) { return same_as(s, make_modern_preset()) ? 0 : same_as(s, make_classic_preset()) ? 1 : 2; },
        [](RenderSettings& s, int c) {
            if (c == 2) {
                return; // (yours: what you set below)
            }
            RenderSettings p = c == 0 ? make_modern_preset() : make_classic_preset();
            p.imgui_scale = s.imgui_scale; // (the presets keep the layout and the overlay's size)
            p.hud_scale = s.hud_scale;
            p.hud_anchor_edges = s.hud_anchor_edges;
            p.hud_minimap_dx = s.hud_minimap_dx;
            p.hud_minimap_dy = s.hud_minimap_dy;
            p.hud_minimap_scale = s.hud_minimap_scale;
            p.hud_party_dx = s.hud_party_dx;
            p.hud_party_dy = s.hud_party_dy;
            p.hud_party_scale = s.hud_party_scale;
            p.vsync = s.vsync;
            p.fps_cap = s.fps_cap;
            s = p;
        } },
    { TRGN("options.picture_shape", "Picture shape"), [] { return list({ TRG("options.fill_the_window", "Fill the window"), "16:9", "4:3" }); }, [](const RenderSettings& s) { return static_cast<int>(s.aspect_mode); },
        [](RenderSettings& s, int c) { s.aspect_mode = static_cast<AspectMode>(c); } },
    // (the window, not a render setting: switched now and kept in imoq.ini, as Alt+Enter does)
    { TRGN("options.fullscreen", "Fullscreen"), [] { return list({ TRG("options.off", "Off"), TRG("options.on", "On") }); }, [](const RenderSettings&) { return host::fullscreen() ? 1 : 0; },
        [](RenderSettings&, int c) { host::set_fullscreen(c != 0); } },
    { TRGN("options.resolution", "Resolution"),
        [] {
            std::vector<std::string> v { TRG("options.the_windows", "The window's") };
            for (int p : kPercents) {
                v.push_back(PC_LocFormat(TRG("options.window_x_0", "Window x{0}"), { std::to_string(p / 100) + "." + std::to_string(p % 100 / 10) + (p % 10 ? std::to_string(p % 10) : "") }));
            }
            for (int m = 1; m <= 4; m++) {
                v.push_back("PS2 x" + std::to_string(m));
            }
            return v;
        },
        [](const RenderSettings& s) {
            if (s.resolution_mode == ResolutionMode::ScalePercent) {
                for (int i = 0; i < 6; i++) {
                    if (kPercents[i] == s.resolution_percent) {
                        return 1 + i;
                    }
                }
                return 3; // (100%)
            }
            if (s.resolution_mode == ResolutionMode::Ps2Multiple) {
                return 6 + (s.ps2_scale < 1 ? 1 : s.ps2_scale > 4 ? 4 : s.ps2_scale);
            }
            return 0;
        },
        [](RenderSettings& s, int c) {
            if (c == 0) {
                s.resolution_mode = ResolutionMode::MatchWindow;
            }
            else if (c <= 6) {
                s.resolution_mode = ResolutionMode::ScalePercent;
                s.resolution_percent = kPercents[c - 1];
            }
            else {
                s.resolution_mode = ResolutionMode::Ps2Multiple;
                s.ps2_scale = c - 6;
            }
        } },
    { TRGN("options.smooth_edges", "Smooth edges"), [] { return list({ TRG("options.off", "Off"), "2x", "4x", "8x" }); },
        [](const RenderSettings& s) {
            for (int i = 0; i < 4; i++) {
                if (kMsaa[i] == s.msaa_samples) {
                    return i;
                }
            }
            return 0;
        },
        [](RenderSettings& s, int c) { s.msaa_samples = kMsaa[c]; } },
    { TRGN("options.textures", "Textures"), [] { return list({ TRG("options.sharp_16x", "Sharp (16x)"), TRG("options.trilinear", "Trilinear"), TRG("options.bilinear", "Bilinear"), TRG("options.as_on_the_ps2", "As on the PS2") }); },
        [](const RenderSettings& s) { return static_cast<int>(s.texture_filter); },
        [](RenderSettings& s, int c) { s.texture_filter = static_cast<TextureFilterMode>(c); } },
    { TRGN("options.2d_scaling", "2D scaling"), [] { return list({ TRG("options.sharp_scaling", "Sharp"), TRG("options.smooth", "Smooth"), TRG("options.pixelated", "Pixelated") }); }, [](const RenderSettings& s) { return static_cast<int>(s.upscale_filter); },
        [](RenderSettings& s, int c) { s.upscale_filter = static_cast<UpscaleFilter>(c); } },
    { TRGN("options.shadows", "Shadows"), [] { return list({ TRG("options.soft", "Soft"), TRG("options.sharp_shadows", "Sharp"), TRG("options.as_on_the_ps2", "As on the PS2"), TRG("options.none_shadows", "Off") }); }, [](const RenderSettings& s) { return static_cast<int>(s.shadow_mode); },
        [](RenderSettings& s, int c) { s.shadow_mode = static_cast<ShadowMode>(c); } },
    { TRGN("options.depth_of_field", "Depth of field"), [] { return list({ TRG("options.modern_depth_of_field", "Modern"), TRG("options.as_on_the_ps2", "As on the PS2"), TRG("options.none_depth_of_field", "Off") }); }, [](const RenderSettings& s) { return static_cast<int>(s.dof_mode); },
        [](RenderSettings& s, int c) { s.dof_mode = static_cast<DofMode>(c); } },
    { TRGN("options.tv_softening", "TV softening"), [] { return list({ TRG("options.off", "Off"), TRG("options.on", "On") }); }, [](const RenderSettings& s) { return s.ps2_anti_flicker ? 1 : 0; },
        [](RenderSettings& s, int c) { s.ps2_anti_flicker = c != 0; } },
    { TRGN("options.dynamic_timestep", "Dynamic timestep"), [] { return list({ TRG("options.off", "Off"), TRG("options.on", "On") }); }, [](const RenderSettings& s) { return s.dynamic_timestep ? 1 : 0; },
        [](RenderSettings& s, int c) {
            s.dynamic_timestep = c != 0;
            if (s.dynamic_timestep) {
                s.interpolation = false;
            }
        } },
    { TRGN("options.smooth_motion", "Smooth motion"), [] { return list({ TRG("options.off", "Off"), TRG("options.on", "On") }); }, [](const RenderSettings& s) { return s.interpolation ? 1 : 0; },
        [](RenderSettings& s, int c) {
            s.interpolation = c != 0;
            if (s.interpolation) {
                s.dynamic_timestep = false;
            }
        } },
    { TRGN("options.v_sync", "V-sync"), [] { return list({ TRG("options.off", "Off"), TRG("options.on", "On") }); }, [](const RenderSettings& s) { return s.vsync ? 1 : 0; }, [](RenderSettings& s, int c) { s.vsync = c != 0; } },
    { TRGN("options.frame_limit", "Frame limit"), [] {
            auto names = list({ TRG("options.monitor_refresh", "Monitor refresh"), "30", "60", "90", "120", "144", "240" });
            int cap = get().fps_cap;
            if (FPS_Cap_Index(cap) == static_cast<int>(names.size())) {
                names.push_back(std::to_string(cap));
            }
            return names;
        },
        [](const RenderSettings& s) { return FPS_Cap_Index(s.fps_cap); },
        [](RenderSettings& s, int c) {
            if (c < static_cast<int>(std::size(kFpsCaps))) {
                s.fps_cap = kFpsCaps[c];
            }
        } },
    { TRGN("options.hud_size", "HUD size"),
        [] {
            std::vector<std::string> v;
            for (int p = 50; p <= 200; p += 10) {
                v.push_back("x" + std::to_string(p / 100) + "." + std::to_string(p % 100 / 10)); // (the game's text has no percent sign)
            }
            return v;
        },
        [](const RenderSettings& s) {
            int i = static_cast<int>((s.hud_scale * 100.0f + 5.0f) / 10.0f) - 5;
            return i < 0 ? 0 : i > 15 ? 15 : i;
        },
        [](RenderSettings& s, int c) { s.hud_scale = (50 + c * 10) / 100.0f; } },
};

// ---- the Game page: imoq.ini's options (port/main.cpp), most read when the game starts ----

// A label: translated (TRGN) or as it is.
struct Label : PC_LocText {
    Label(const char* s)
        : PC_LocText { nullptr, s }
    {
    }
    Label(PC_LocText t)
        : PC_LocText(t)
    {
    }
};

// A choice of imoq.ini's: what each choice writes ("" takes the key out: the game's default), and
// whether the running game only reads it at startup (then a change shows "on restart" until the
// game starts again).
struct IniChoice {
    Label name;
    const char* value;
};
struct IniRow {
    Label label;
    const char* key;
    std::vector<IniChoice> choices;
    bool restart;
    int kind; // PC_DT_CHOICE or PC_DT_TEXT
    const char* text_default;
};

bool truthy(const std::string& v)
{
    return v == "true" || v == "yes" || v == "on" || v == "1";
}

// The Display page's own (its other rows: kDisplay).
const std::vector<IniRow>& display_ini_rows()
{
    static const std::vector<IniRow> rows = {
#ifndef __EMSCRIPTEN__ // (the browser page owns the window and the renderer)
        { TRGN("options.widescreen", "Widescreen"), "widescreen", { { TRGN("options.off", "Off"), "" }, { TRGN("options.on", "On"), "true" } }, true, PC_DT_CHOICE, nullptr },
        { TRGN("options.window_size", "Window size"), "scale", { { PC_LOC_AS_IS("x1"), "1" }, { PC_LOC_AS_IS("x2"), "" }, { PC_LOC_AS_IS("x3"), "3" }, { PC_LOC_AS_IS("x4"), "4" } }, true, PC_DT_CHOICE, nullptr },
        { TRGN("options.renderer", "Renderer"), "gs-backend", { { PC_LOC_AS_IS("Vulkan"), "" }, { PC_LOC_AS_IS("paraLLEl-GS"), "parallel" }, { TRGN("options.built_in", "Built-in"), "builtin" } }, true, PC_DT_CHOICE, nullptr },
        { TRGN("options.super_sampling", "Super-sampling"), "ss", { { PC_LOC_AS_IS("x1"), "1" }, { PC_LOC_AS_IS("x2"), "2" }, { PC_LOC_AS_IS("x4"), "" }, { PC_LOC_AS_IS("x8"), "8" }, { PC_LOC_AS_IS("x16"), "16" } }, true, PC_DT_CHOICE, nullptr },
#endif
        { TRGN("options.title_logo", "Title logo"), "title-logo", { { TRGN("options.aura", "Aura"), "" }, { TRGN("options.original_logo", "Original"), "original" } }, true, PC_DT_CHOICE, nullptr }, // (port/ps2/tex_replace.cpp)
        { TRGN("options.holiday", "Holiday decorations"), "holiday", { { TRGN("options.in_season", "In season"), "" }, { TRGN("options.off", "Off"), "off" }, { TRGN("options.winter", "Winter"), "winter" }, { TRGN("options.new_year", "New Year's"), "new-year" } }, true, PC_DT_CHOICE, nullptr }, // (imoq_holiday)
    };
    return rows;
}

const std::vector<IniRow>& game_rows()
{
    static const std::vector<IniRow> rows = {
#ifdef IMOQ_HAVE_ASSETS
        { TRGN("options.language", "Language"), "language", {}, false, PC_DT_CHOICE, nullptr },
#endif
        { TRGN("options.two_players", "Two players"), "coop", { { TRGN("options.off", "Off"), "" }, { TRGN("options.on", "On"), "true" } }, true, PC_DT_CHOICE, nullptr },
        { TRGN("options.start_in_the_world", "Start in The World"), "quick-start", { { TRGN("options.off", "Off"), "" }, { TRGN("options.on", "On"), "true" } }, true, PC_DT_CHOICE, nullptr },
        { TRGN("options.quick_pickup", "Quick pickup"), "quick-pickup", { { TRGN("options.off", "Off"), "" }, { TRGN("options.on", "On"), "true" } }, false, PC_DT_CHOICE, nullptr }, // (issue #6: imoq_quick_pickup)
        { TRGN("options.auto_attack", "Auto-attack"), "auto-attack", { { TRGN("options.off", "Off"), "" }, { TRGN("options.hold_attack", "Hold attack"), "true" } }, false, PC_DT_CHOICE, nullptr }, // (Action held down, and R: imoq_auto_attack_enabled)
        { TRGN("options.autosave", "Autosave"), "autosave", { { TRGN("options.off", "Off"), "" }, { TRGN("options.leaving_town", "Leaving town"), "leave" }, { TRGN("options.entering_town", "Entering town"), "enter" }, { TRGN("options.leaving_and_entering", "Both"), "both" } }, false, PC_DT_CHOICE, nullptr },
        { TRGN("options.autosave_files", "Autosave files"), "autosave-files", { { PC_LOC_AS_IS("2"), "2" }, { PC_LOC_AS_IS("3"), "" }, { PC_LOC_AS_IS("4"), "4" } }, false, PC_DT_CHOICE, nullptr },
        { TRGN("options.smooth_run_cycles", "Smooth run cycles"), "smooth-running", { { TRGN("options.off", "Off"), "" }, { TRGN("options.on", "On"), "true" } }, false, PC_DT_CHOICE, nullptr },
        { TRGN("options.party_orders", "Party orders"), "party-orders", { { TRGN("options.kept", "Kept"), "" }, { TRGN("options.original", "Original"), "original" } }, false, PC_DT_CHOICE, nullptr }, // (imoq_keep_party_orders)
        { TRGN("options.room_changes", "Room changes"), "room-changes", { { TRGN("options.original_rooms", "Original"), "" }, { TRGN("options.quick", "Quick"), "quick" }, { TRGN("options.instant", "Instant"), "instant" } }, false, PC_DT_CHOICE, nullptr },
        { TRGN("options.discord_status", "Discord status"), "discord", { { TRGN("options.on", "On"), "" }, { TRGN("options.without_the_area", "Without the area"), "no-area" }, { TRGN("options.off", "Off"), "off" } }, false, PC_DT_CHOICE, nullptr }, // (port/host/discord.cpp)
        { TRGN("options.tester_report", "Tester report"), "gpu-report", { { TRGN("options.off", "Off"), "" }, { TRGN("options.on", "On"), "true" } }, true, PC_DT_CHOICE, nullptr },
    };
#ifdef __EMSCRIPTEN__
    // In a browser the window, the renderer and how it starts are the page's (docs/web.md): the rows
    // that are about playing.
    static const std::vector<IniRow> web = [] {
        std::vector<IniRow> v;
        for (const IniRow& r : rows) {
            const std::string_view k = r.key;
            if (k == "language" || k == "quick-pickup" || k == "auto-attack" || k == "autosave" || k == "autosave-files" || k == "room-changes" || k == "smooth-running" || k == "party-orders") {
                v.push_back(r);
            }
        }
        return v;
    }();
    return web;
#else
    return rows;
#endif
}

// Which choice a stored value is (flags by truth; the Vulkan renderer's other names; a default
// written out: the "" choice).
int choice_of(const IniRow& r, const std::string& stored)
{
    for (size_t c = 0; c < r.choices.size(); c++) {
        const std::string v = r.choices[c].value;
        if (v == stored) {
            return static_cast<int>(c);
        }
    }
    bool flag = r.choices.size() == 2 && (std::string(r.choices[0].value) == "true" || std::string(r.choices[1].value) == "true");
    if (flag) {
        for (size_t c = 0; c < r.choices.size(); c++) {
            if (truthy(r.choices[c].value) == truthy(stored)) {
                return static_cast<int>(c);
            }
        }
    }
    if (std::string(r.key) == "gs-backend" && (stored == "gpu" || stored == "vulkan")) {
        return 0;
    }
    if (std::string(r.key) == "widescreen") {
        return stored == "false" || stored == "no" || stored == "off" || stored == "0" ? 1 : 0;
    }
    for (size_t c = 0; c < r.choices.size(); c++) {
        if (!*r.choices[c].value) {
            return static_cast<int>(c); // (something else: as the default)
        }
    }
    return 0;
}

} // namespace
} // namespace host::settings

// The online branch's quick pickup (issue #6, the Game page's row; port/game: menu.cpp): a field's
// pickup, a chest's or a broken object's item goes straight into Kite's items with a toast, no box
// to confirm and no halt. Read as each pickup comes, so a change takes at once.
// Party orders (the Game page's row; game/src/source/personal.cpp: PcRestoreOrder): a member's
// skill order stays between fights and areas ("" Kept, the default), or lapses as the game's
// does ("original"). Read each frame, so a change takes at once.
extern "C" int imoq_keep_party_orders(void)
{
    return host::config::get("party-orders") != "original";
}

extern "C" int imoq_quick_pickup(void)
{
    std::string v = host::config::get("quick-pickup");
    return v == "true" || v == "yes" || v == "on" || v == "1";
}

namespace host::settings {
namespace {

bool ini_restart_pending()
{
    for (const auto* rows : { &game_rows(), &display_ini_rows() }) {
        for (const IniRow& r : *rows) {
            if (r.restart && choice_of(r, config::get(r.key)) != choice_of(r, config::at_start(r.key))) {
                return true;
            }
        }
    }
    return false;
}

// ---- the Data page: the game data, the disc image, the mods, the folders ----

bool exists(const std::string& p)
{
    std::error_code ec;
    return !p.empty() && std::filesystem::exists(std::filesystem::u8path(p), ec);
}

// What the Data page shows of the files (the game data, its size, the rebuild marker, the disc
// image): read when a page opens and after a change the page makes, not as the menu draws (its
// rows are asked for every frame, and a disk is slow to ask, Windows' most).
struct Facts {
    bool fresh = false;
    bool base = false, marker = false, iso = false, iso_set = false;
    uint64_t base_size = 0;
};
Facts g_facts;
bool g_mods_stale = true; // the mods' list to be read again

const Facts& facts()
{
    if (!g_facts.fresh) {
        std::error_code ec;
        std::string base = config::path("base"), set = config::get("iso");
        g_facts.base = exists(base);
        g_facts.base_size = g_facts.base ? static_cast<uint64_t>(std::filesystem::file_size(std::filesystem::u8path(base), ec)) : 0;
        g_facts.marker = exists(config::rebuild_marker());
        g_facts.iso = exists(config::path("iso"));
        g_facts.iso_set = set.empty() ? g_facts.iso : exists(set);
        g_facts.fresh = true;
    }
    return g_facts;
}

// A page opened, or the page changed something: read the files and the mods again.
void forget()
{
    g_facts.fresh = false;
    g_mods_stale = true;
}

bool rebuild_asked()
{
    return facts().marker;
}

// The mods: the folder's list (assets: load order, on or off, whether this run loaded it), read
// again when a page opens or after a change; the order this run started with, to tell a change of it.
struct ModsState {
#ifdef IMOQ_HAVE_ASSETS
    std::vector<assets::ModEntry> list;
#endif
    std::vector<std::string> start_order; // (the loaded ones, in order)
    bool have_start = false;
    std::chrono::steady_clock::time_point read_at {};
};
ModsState g_mods;

void mods_refresh(bool now)
{
#ifdef IMOQ_HAVE_ASSETS
    if (!now && !g_mods_stale) {
        return;
    }
    g_mods_stale = false;
    g_mods.read_at = std::chrono::steady_clock::now();
    g_mods.list = assets::mods_list();
    if (!g_mods.have_start) {
        g_mods.have_start = true;
        for (const assets::ModEntry& m : g_mods.list) {
            if (m.loaded) {
                g_mods.start_order.push_back(m.name);
            }
        }
    }
#else
    (void)now;
#endif
}

bool mods_pending()
{
#ifdef IMOQ_HAVE_ASSETS
    mods_refresh(false);
    std::vector<std::string> order;
    for (const assets::ModEntry& m : g_mods.list) {
        if (m.enabled != m.loaded) {
            return true;
        }
        if (m.enabled) {
            order.push_back(m.name);
        }
    }
    return order != g_mods.start_order;
#else
    return false;
#endif
}

int mods_shown()
{
#ifdef IMOQ_HAVE_ASSETS
    mods_refresh(false);
    return static_cast<int>(g_mods.list.size() < 15 ? g_mods.list.size() : 15); // (a page holds 16 rows: Restart now the last)
#else
    return 0;
#endif
}

bool restart_pending()
{
    return ini_restart_pending() || rebuild_asked() || config::Language_Discs_Pending() || mods_pending();
}

bool g_confirm_rebuild = false; // ("press again")

enum { kDataInfo, kDataDisc, kDataRebuild, kDataMods, kDataFolder, kDataModsFolder, kDataSaves, kDataRows };

// The row after a page's own: Restart now, when something waits for one.
void restart_row(char* label, int label_size, char* value, int value_size)
{
    copy(label, label_size, TRG("options.restart_now", "Restart now"));
    copy(value, value_size, TRG("options.to_apply_the_changes", "to apply the changes"));
}

std::string short_name(const std::string& p, size_t max)
{
    std::string n = std::filesystem::u8path(p).filename().u8string();
    return n.size() > max ? n.substr(0, max - 2) + ".." : n;
}

// The Data page's rows as shown: in a browser only the game data and the mods (and Restart now),
// so a shown row's number is mapped to its row here.
int data_index(int i)
{
#ifdef __EMSCRIPTEN__
    static const int kWeb[] = { kDataInfo, kDataMods };
    return i >= 0 && i < 2 ? kWeb[i] : i == 2 ? kDataRows : -1;
#else
    return i;
#endif
}

int data_shown()
{
#ifdef __EMSCRIPTEN__
    return 2;
#else
    return kDataRows;
#endif
}

void data_row(int i, char* label, int label_size, char* value, int value_size)
{
    std::string iso = config::path("iso");
    switch (i) {
    case kDataInfo: {
        copy(label, label_size, TRG("options.game_data", "Game data"));
        if (rebuild_asked()) {
            copy(value, value_size, TRG("options.built_again_on_restart", "Built again on restart"));
        }
        else if (facts().base) {
            double gb = static_cast<double>(facts().base_size) / 1e9;
            char v[48];
            std::snprintf(v, sizeof v, TRG("options.ready_1f_gb", "Ready (%.1f GB)"), gb);
            copy(value, value_size, v);
        }
        else {
            copy(value, value_size, TRG("options.built_at_the_next_start", "Built at the next start"));
        }
        return;
    }
    case kDataDisc: {
        copy(label, label_size, TRG("options.disc_image", "Disc image"));
        std::string set = config::get("iso");
        std::string shown = set.empty() ? short_name(iso, 22) : short_name(set, 22);
        copy(value, value_size, shown + (facts().iso_set ? TRG("options.here", " (here)") : TRG("options.not_here", " (not here)")));
        return;
    }
    case kDataRebuild:
        copy(label, label_size, TRG("options.rebuild_game_data", "Rebuild game data"));
        copy(value, value_size, rebuild_asked() ? TRG("options.on_restart_rebuild", "On restart") : !facts().iso ? TRG("options.needs_the_disc_image", "Needs the disc image") : g_confirm_rebuild ? TRG("options.press_again_to_confirm", "Press again to confirm") : "");
        return;
    case kDataMods: {
        copy(label, label_size, TRG("options.mods", "Mods"));
        int on = 0, n = 0;
#ifdef IMOQ_HAVE_ASSETS
        mods_refresh(false);
        for (const assets::ModEntry& m : g_mods.list) {
            n++;
            on += m.enabled ? 1 : 0;
        }
#endif
        char v[48];
        std::snprintf(v, sizeof v, n ? TRG("options.d_of_d_on", "%d of %d on") : TRG("options.none", "None"), on, n);
        copy(value, value_size, v);
        return;
    }
    case kDataFolder:
        copy(label, label_size, TRG("options.open_the_games_folder", "Open the game's folder"));
        copy(value, value_size, "");
        return;
    case kDataModsFolder:
        copy(label, label_size, TRG("options.open_the_mods_folder", "Open the mods folder"));
        copy(value, value_size, "");
        return;
    case kDataSaves:
        copy(label, label_size, TRG("options.open_the_saves_folder", "Open the saves folder"));
        copy(value, value_size, "");
        return;
    }
    restart_row(label, label_size, value, value_size);
}

int data_step(int i)
{
    if (i != kDataRebuild) {
        g_confirm_rebuild = false;
    }
    switch (i) {
    case kDataRebuild: {
        std::string marker = config::rebuild_marker();
        if (rebuild_asked()) {
            std::error_code ec;
            std::filesystem::remove(std::filesystem::u8path(marker), ec); // (asked again: not now)
            return 1;
        }
        if (!exists(config::path("iso")) || marker.empty()) {
            return 0;
        }
        if (!g_confirm_rebuild) {
            g_confirm_rebuild = true;
            return 1;
        }
        g_confirm_rebuild = false;
        std::ofstream(std::filesystem::u8path(marker)) << "The game data (base.zip) is built again from the disc image at the next start.\n";
        return 1;
    }
    case kDataFolder:
        return config::open_folder(config::path("folder")) ? 1 : 0;
    case kDataModsFolder: {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::u8path(config::path("mods")), ec);
        return config::open_folder(config::path("mods")) ? 1 : 0;
    }
    case kDataSaves:
        return config::open_folder(config::path("saves")) ? 1 : 0;
    }
    if (i == kDataRows && restart_pending()) {
        config::request_restart();
        return 1;
    }
    return 0;
}

// Its own update check found a newer version (mod_updates.cpp; the Mods window has its page).
bool mod_newer(const std::string& name)
{
    static std::vector<mod_updates::Info> all;
    static unsigned seen = ~0u;
    if (seen != mod_updates::generation()) {
        seen = mod_updates::generation();
        all = mod_updates::list();
    }
    return std::any_of(all.begin(), all.end(), [&](const mod_updates::Info& i) { return i.mod == name && i.phase == mod_updates::Info::kNewer; });
}

void mods_row(int i, char* label, int label_size, char* value, int value_size)
{
#ifdef IMOQ_HAVE_ASSETS
    if (i >= 0 && i < mods_shown()) {
        const assets::ModEntry& m = g_mods.list[static_cast<size_t>(i)];
        std::string name = m.name.size() > 22 ? m.name.substr(0, 20) + ".." : m.name;
        copy(label, label_size, std::to_string(i + 1) + " " + name);
        copy(value, value_size, std::string(m.enabled ? TRG("options.on", "On") : TRG("options.off", "Off")) + (m.enabled != m.loaded ? TRG("options.on_restart", " (on restart)") : mod_newer(m.name) ? TRG("options.mod_update", ", update out") : ""));
        return;
    }
#endif
    restart_row(label, label_size, value, value_size);
}

const Row* rows_of(int page, int* n)
{
    if (page == PC_DT_PAGE_DISPLAY) {
#ifdef __EMSCRIPTEN__
        // In a browser (docs/web.md): the page sets the picture's shape, the browser paces the
        // frames, the WebGPU renderer has no interpolation, and its MSAA is 4x only (WebGPU's).
        static const std::vector<Row> web = [] {
            std::vector<Row> v;
            for (const Row& r : kDisplay) {
                const std::string l = r.label.text;
                if (l == "Smooth edges") {
                    v.push_back({ r.label, [] { return list({ TRG("options.off", "Off"), "4x" }); },
                        [](const RenderSettings& s) { return s.msaa_samples >= 2 ? 1 : 0; },
                        [](RenderSettings& s, int c) { s.msaa_samples = c ? 4 : 1; } });
                }
                else if (l != "Picture shape" && l != "Fullscreen" && l != "Smooth motion" && l != "V-sync") {
                    v.push_back(r);
                }
            }
            return v;
        }();
        *n = static_cast<int>(web.size());
        return web.data();
#else
        *n = static_cast<int>(sizeof kDisplay / sizeof kDisplay[0]);
        return kDisplay;
#endif
    }
    *n = 0;
    return nullptr;
}

void language_discs_row(char* label, int label_size, char* value, int value_size)
{
    copy(label, label_size, TRG("options.language_discs", "Language discs"));
    copy(value, value_size, config::Language_Discs_Pending() ? TRG("options.asked_on_restart", "Asked on restart") : TRG("options.import", "Import"));
}

// ---- Display and Game: a list too long for the window (16 rows) comes in pages, as the lobby's
// games do: a last row, More, steps through them ----

struct Item {
    enum { kNone, kRow, kIni, kDiscs, kMore, kRestart } what = kNone;
    const Row* row = nullptr;
    const IniRow* ini = nullptr;
};
int g_list_page = 0;    // which of them shows (the open page's)
int g_list_cursor = -1; // the row More went to on the page it opened (imoq_dt_cursor)

const std::vector<Item>& list_of(int page)
{
    static const auto make = [](int p) {
        std::vector<Item> v;
        auto ini = [&](const std::vector<IniRow>& rows, const char* key) {
            for (const IniRow& r : rows) {
                if (!key || std::string_view(key) == r.key) {
                    v.push_back({ Item::kIni, nullptr, &r });
                }
            }
        };
        if (p == PC_DT_PAGE_GAME) {
            ini(game_rows(), nullptr);
            if (!discord::available()) {
                v.erase(std::remove_if(v.begin(), v.end(), [](const Item& i) { return std::string_view(i.ini->key) == "discord"; }), v.end());
            }
#if defined(IMOQ_HAVE_ASSETS) && !defined(__EMSCRIPTEN__)
            v.insert(v.begin() + 1, { Item::kDiscs }); // (after Language)
#endif
            return v;
        }
        // Display: the window and the picture first, then how it's drawn.
        static const char* const order[] = { "Look", "Picture shape", "=widescreen", "Fullscreen", "=scale", "Resolution", "HUD size", "=gs-backend", "=ss", "=title-logo", "=holiday" };
        int n = 0;
        const Row* rows = rows_of(p, &n);
        auto early = [&](const Row& r) {
            return std::any_of(std::begin(order), std::end(order), [&](const char* o) { return std::string_view(o) == r.label.text; });
        };
        for (const char* o : order) {
            if (*o == '=') {
                ini(display_ini_rows(), o + 1);
                continue;
            }
            for (int i = 0; i < n; i++) {
                if (std::string_view(o) == rows[i].label.text) {
                    v.push_back({ Item::kRow, &rows[i], nullptr });
                }
            }
        }
        for (int i = 0; i < n; i++) {
            if (!early(rows[i])) {
                v.push_back({ Item::kRow, &rows[i], nullptr });
            }
        }
        return v;
    };
    static const std::vector<Item> display = make(PC_DT_PAGE_DISPLAY), game = make(PC_DT_PAGE_GAME);
    return page == PC_DT_PAGE_GAME ? game : display;
}

// How a list is split: rows a page (evenly), leaving room for More and Restart now.
struct Split {
    int total, pages, per, first, shown;
};

Split split_of(int page)
{
    constexpr int kWindow = 16;
    Split s {};
    s.total = static_cast<int>(list_of(page).size());
    s.pages = s.total < kWindow ? 1 : (s.total + kWindow - 3) / (kWindow - 2);
    s.per = (s.total + s.pages - 1) / s.pages;
    g_list_page = g_list_page < 0 || g_list_page >= s.pages ? 0 : g_list_page;
    s.first = g_list_page * s.per;
    s.shown = std::min(s.per, s.total - s.first);
    return s;
}

int list_count(int page)
{
    Split s = split_of(page);
    return s.shown + (s.pages > 1 ? 1 : 0) + (restart_pending() ? 1 : 0);
}

Item item_at(int page, int i)
{
    Split s = split_of(page);
    if (i >= 0 && i < s.shown) {
        return list_of(page)[static_cast<size_t>(s.first + i)];
    }
    i -= s.shown;
    if (s.pages > 1 && i-- == 0) {
        return { Item::kMore };
    }
    return { i == 0 && restart_pending() ? Item::kRestart : Item::kNone };
}


} // namespace
} // namespace host::settings

using namespace host::settings;
using host::RenderSettings;
namespace config = host::config;

extern "C" int imoq_keep_party_orders()
{
    return config::get("party-orders") != "original";
}

extern "C" int imoq_quick_pickup()
{
    return truthy(config::get("quick-pickup"));
}

extern "C" int imoq_auto_attack_enabled()
{
    return truthy(config::get("auto-attack"));
}

extern "C" int imoq_smooth_running()
{
    return truthy(config::get("smooth-running"));
}

extern "C" int imoq_dt_page_available(int page)
{
#if defined(__EMSCRIPTEN__)
    // (a browser: no folders or disc image; Data and Mods when the page was given a mods folder)
    return page == PC_DT_PAGE_DISPLAY || page == PC_DT_PAGE_GAME || page == PC_DT_PAGE_SETTINGS
        || ((page == PC_DT_PAGE_DATA || page == PC_DT_PAGE_MODS) && !assets::mods_folder().empty());
#elif defined(IMOQ_DT_ONLINE)
    return page >= 0 && page < PC_DT_PAGES;
#else
    return page == PC_DT_PAGE_DISPLAY || page == PC_DT_PAGE_DATA || page == PC_DT_PAGE_MODS || page == PC_DT_PAGE_SETTINGS; // (imoq.ini, The World's sign-in and updates: the online branch's)
#endif
}

// PC Settings: the port's pages this build has, each opening its page.
namespace {
#ifdef __EMSCRIPTEN__
#define GAME_PAGE_ABOUT "autosave, room changes"
#else
#define GAME_PAGE_ABOUT "the window, renderer, name"
#endif
const int kSettingsPages[] = { PC_DT_PAGE_DISPLAY, PC_DT_PAGE_GAME, PC_DT_PAGE_DATA, PC_DT_PAGE_UPDATES };

int settings_page(int row)
{
    int n = 0;
    for (int p : kSettingsPages) {
        if (imoq_dt_page_available(p) && n++ == row) {
            return p;
        }
    }
    return -1;
}

int settings_rows()
{
    int n = 0;
    for (int p : kSettingsPages) {
        n += imoq_dt_page_available(p) ? 1 : 0;
    }
    return n;
}
} // namespace

#ifndef IMOQ_DT_ONLINE
// Without the online branch's pages: The World goes straight in, and no update waits.
extern "C" void imoq_dt_world_begin(void) {}
extern "C" int imoq_dt_world_skip(void) { return 1; }
extern "C" int imoq_dt_world_result(void) { return 1; }
extern "C" void imoq_dt_world_auto(void) {}
extern "C" int imoq_dt_world_back(void) { return 0; }
extern "C" int imoq_dt_world_cursor(void) { return -1; }
extern "C" int imoq_dt_world_rows(void) { return 0; }
extern "C" int imoq_dt_world_kind(int) { return PC_DT_INFO; }
extern "C" void imoq_dt_world_row(int, char* label, int label_size, char* value, int value_size)
{
    copy(label, label_size, "");
    copy(value, value_size, "");
}
extern "C" void imoq_dt_world_text(int, char* text, int size) { copy(text, size, ""); }
extern "C" int imoq_dt_world_text_max(int) { return 24; }
extern "C" void imoq_dt_world_set_text(int, const char*) {}
extern "C" int imoq_dt_world_step(int) { return 0; }
extern "C" int imoq_dt_updates_rows(void) { return 0; }
extern "C" int imoq_dt_updates_kind(int) { return PC_DT_INFO; }
extern "C" void imoq_dt_updates_row(int, char* label, int label_size, char* value, int value_size)
{
    copy(label, label_size, "");
    copy(value, value_size, "");
}
extern "C" int imoq_dt_updates_step(int, int) { return 0; }
extern "C" int imoq_dt_update_waiting(void) { return 0; }
#endif

extern "C" int imoq_dt_rows(int page)
{
    if (page == PC_DT_PAGE_SETTINGS) {
        return settings_rows();
    }
    if (page == PC_DT_PAGE_GAME || page == PC_DT_PAGE_DISPLAY) {
        return list_count(page);
    }
    if (page == PC_DT_PAGE_DATA) {
        return data_shown() + (restart_pending() ? 1 : 0);
    }
    if (page == PC_DT_PAGE_MODS) {
        return mods_shown() + (restart_pending() ? 1 : 0);
    }
    return 0;
}

extern "C" int imoq_dt_cursor(int)
{
    int row = g_list_cursor;
    g_list_cursor = -1;
    return row;
}

extern "C" int imoq_dt_opens(int page, int i)
{
    if (page == PC_DT_PAGE_SETTINGS) {
        return settings_page(i);
    }
    return page == PC_DT_PAGE_DATA && data_index(i) == kDataMods ? PC_DT_PAGE_MODS : -1;
}

static int move_impl(int page, int i, int dir)
{
#ifdef IMOQ_HAVE_ASSETS
    if (page == PC_DT_PAGE_MODS && i >= 0 && i < mods_shown()) {
        int j = i + (dir < 0 ? -1 : 1);
        if (j < 0 || j >= mods_shown()) {
            return i;
        }
        std::swap(g_mods.list[static_cast<size_t>(i)], g_mods.list[static_cast<size_t>(j)]);
        assets::mods_save(g_mods.list); // (load_order.txt: read at the next start)
        mods_refresh(true);
        return j;
    }
#endif
    (void)page;
    (void)dir;
    return i;
}

extern "C" int imoq_dt_kind(int page, int i)
{
    if (page == PC_DT_PAGE_SETTINGS) {
        return PC_DT_ACTION;
    }
    if (page == PC_DT_PAGE_UPDATES) {
        return imoq_dt_updates_kind(i);
    }
    if (page == PC_DT_PAGE_WORLD) {
        return imoq_dt_world_kind(i);
    }
    if (page == PC_DT_PAGE_DATA) {
        i = data_index(i);
#ifdef IMOQ_DT_ONLINE
        return i == kDataInfo ? PC_DT_INFO : i == kDataDisc ? PC_DT_TEXT : PC_DT_ACTION;
#else
        return i == kDataInfo || i == kDataDisc ? PC_DT_INFO : PC_DT_ACTION; // (the disc image: --iso, without imoq.ini to keep a typed one)
#endif
    }
    if (page == PC_DT_PAGE_MODS) {
        return i < mods_shown() ? PC_DT_CHOICE : PC_DT_ACTION;
    }
    const Item it = item_at(page, i);
    return it.what == Item::kIni ? it.ini->kind : it.what == Item::kRestart || it.what == Item::kDiscs ? PC_DT_ACTION : PC_DT_CHOICE;
}

extern "C" int imoq_dt_text_max(int page, int i)
{
    return page == PC_DT_PAGE_WORLD ? imoq_dt_world_text_max(i) : 63; // (63: dtmenu.cpp's pc_dt_edit)
}

extern "C" void imoq_dt_text(int page, int i, char* text, int size)
{
    if (page == PC_DT_PAGE_WORLD) {
        imoq_dt_world_text(i, text, size);
        return;
    }
    if (page == PC_DT_PAGE_DATA && data_index(i) == kDataDisc) {
        std::string v = config::get("iso");
        copy(text, size, v.empty() ? config::path("iso") : v);
        return;
    }
    const Item it = page == PC_DT_PAGE_GAME || page == PC_DT_PAGE_DISPLAY ? item_at(page, i) : Item {};
    if (it.what != Item::kIni || it.ini->kind != PC_DT_TEXT) {
        copy(text, size, "");
        return;
    }
    const IniRow& r = *it.ini;
    std::string v = config::get(r.key);
    copy(text, size, v.empty() ? r.text_default : v);
}

static void set_text_impl(int page, int i, const char* text)
{
    if (page == PC_DT_PAGE_WORLD) {
        imoq_dt_world_set_text(i, text);
        return;
    }
    if (page == PC_DT_PAGE_DATA && data_index(i) == kDataDisc && text) {
        std::string t = text;
        while (!t.empty() && t.back() == ' ') {
            t.pop_back();
        }
        config::set("iso", t); // (read when the game data is built: the next start)
        config::set_path("iso", t.empty() ? std::string("game.iso") : t);
        return;
    }
    const Item it = page == PC_DT_PAGE_GAME || page == PC_DT_PAGE_DISPLAY ? item_at(page, i) : Item {};
    if (it.what != Item::kIni || it.ini->kind != PC_DT_TEXT || !text) {
        return;
    }
    std::string t = text;
    while (!t.empty() && t.back() == ' ') {
        t.pop_back();
    }
    config::set(it.ini->key, t);
}

extern "C" void imoq_dt_row(int page, int i, char* label, int label_size, char* value, int value_size)
{
    if (page == PC_DT_PAGE_SETTINGS) {
        static const PC_LocText names[] = { TRGN("options.display", "Display"), TRGN("options.game", "Game"), TRGN("options.data", "Data"), TRGN("options.mods", "Mods") };
        const int p = settings_page(i);
        copy(label, label_size, p >= 0 ? PC_LocGameText(names[p]) : "");
        copy(value, value_size, p == PC_DT_PAGE_DISPLAY ? TRG("options.window_and_picture", "window and picture") : p == PC_DT_PAGE_DATA ? TRG("options.game_data_and_mods", "game data and mods")
            : p == PC_DT_PAGE_GAME ? TRG("options.play_and_autosave", "play and autosave") : "");
        return;
    }
    if (page == PC_DT_PAGE_DATA) {
        data_row(data_index(i), label, label_size, value, value_size);
        return;
    }
    if (page == PC_DT_PAGE_MODS) {
        mods_row(i, label, label_size, value, value_size);
        return;
    }
    const Item it = item_at(page, i);
    if (it.what == Item::kRestart) {
        restart_row(label, label_size, value, value_size);
        return;
    }
    if (it.what == Item::kDiscs) {
        language_discs_row(label, label_size, value, value_size);
        return;
    }
    if (it.what == Item::kMore) {
        copy(label, label_size, TRG("options.more", "More"));
        copy(value, value_size, PC_LocFormat(TRG("options.page_0_of_1", "page {0} of {1}"), { std::to_string(g_list_page + 1), std::to_string(split_of(page).pages) }));
        return;
    }
    if (it.what == Item::kIni) {
        const IniRow& r = *it.ini;
        copy(label, label_size, PC_LocGameText(r.label));
#ifdef IMOQ_HAVE_ASSETS
        if (std::string_view(r.key) == "language") {
            copy(value, value_size, assets::language_name());
            return;
        }
#endif
        if (r.kind == PC_DT_TEXT) {
            std::string v = config::get(r.key);
            copy(value, value_size, v.empty() ? r.text_default : v);
            return;
        }
        int now = choice_of(r, config::get(r.key));
        std::string v = PC_LocGameText(r.choices[static_cast<size_t>(now)].name);
        if (r.restart && now != choice_of(r, config::at_start(r.key))) {
            v += TRG("options.on_restart", " (on restart)");
        }
        copy(value, value_size, v);
        return;
    }
    if (it.what != Item::kRow) {
        copy(label, label_size, "");
        copy(value, value_size, "");
        return;
    }
    std::vector<std::string> names = it.row->names();
    int c = it.row->now(get());
    copy(label, label_size, PC_LocGameText(it.row->label));
    copy(value, value_size, c >= 0 && c < static_cast<int>(names.size()) ? names[static_cast<size_t>(c)] : "?");
}

static int step_impl(int page, int i, int dir)
{
    if (page == PC_DT_PAGE_UPDATES) {
        return imoq_dt_updates_step(i, dir);
    }
    if (page == PC_DT_PAGE_WORLD) {
        return dir ? imoq_dt_world_step(i) : 0;
    }
    if (page == PC_DT_PAGE_DATA) {
        return data_step(data_index(i));
    }
    if (page == PC_DT_PAGE_MODS) {
#ifdef IMOQ_HAVE_ASSETS
        if (i >= 0 && i < mods_shown()) {
            g_mods.list[static_cast<size_t>(i)].enabled = !g_mods.list[static_cast<size_t>(i)].enabled;
            assets::mods_save(g_mods.list);
            mods_refresh(true);
            return 1;
        }
#endif
        if (i == mods_shown() && restart_pending()) {
            config::request_restart();
            return 1;
        }
        return 0;
    }
    const Item it = item_at(page, i);
    if (it.what == Item::kRestart) {
        config::request_restart(); // (the host quits, and the game starts again: port/main.cpp)
        return 1;
    }
    if (it.what == Item::kDiscs) {
        return config::Set_Language_Discs_Pending(!config::Language_Discs_Pending());
    }
    if (!dir) {
        return 0;
    }
    const int way = dir > 0 ? 1 : -1;
    if (it.what == Item::kMore) {
        const int pages = split_of(page).pages;
        g_list_page = (g_list_page + way + pages) % pages;
        g_list_cursor = split_of(page).shown; // (the cursor stays on More: the last page may be shorter)
        return 1;
    }
    if (it.what == Item::kIni && it.ini->kind == PC_DT_CHOICE) {
        const IniRow& r = *it.ini;
#ifdef IMOQ_HAVE_ASSETS
        if (std::string_view(r.key) == "language") {
            const auto& id = assets::language_step(way);
            if (id.empty()) {
                return 0;
            }
            config::set(r.key, id);
            return 1;
        }
#endif
        int count = static_cast<int>(r.choices.size());
        int next = (choice_of(r, config::get(r.key)) + way + count) % count;
        return config::set(r.key, r.choices[static_cast<size_t>(next)].value) ? 1 : 0;
    }
    if (it.what != Item::kRow) {
        return 0;
    }
    const Row& r = *it.row;
    int count = static_cast<int>(r.names().size());
    RenderSettings s = get();
    int next = ((r.now(s) + way) % count + count) % count; // (round the ends, as the game's own pages don't: a click steps on)
    if (std::string_view(r.label.text) == "Look" && next == 2) {
        next = dir > 0 ? 0 : 1; // ("your own" is what the rows below make, not a choice)
    }
    r.take(s, next);
    set(s);
    save();
    return 1;
}

// A change from the page: done, then what the page shows is read again (forget).
extern "C" int imoq_dt_step(int page, int i, int dir)
{
    int r = step_impl(page, i, dir);
    forget();
    return r;
}

extern "C" void imoq_dt_set_text(int page, int i, const char* text)
{
    set_text_impl(page, i, text);
    forget();
}

extern "C" int imoq_dt_move(int page, int i, int dir)
{
    int r = move_impl(page, i, dir);
    forget();
    return r;
}

extern "C" void imoq_dt_page_opened(int)
{
    g_list_page = 0;
    g_list_cursor = -1;
    forget();
}
