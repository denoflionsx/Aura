#include "include/pc_desktop.h"
#include "include/pc_language.h"
#include "include/pc_loc.h"

#include "host/config_file.h"
#include "host/mod_updates.h"
#include "host/mod_install.h"
#include "host/discord.h"
#include "host/host.h"
#include "host/aura.h"
#include "host/graphics_options.h"

#include "ps2/memory.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/language.h"
#endif

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace host::settings {

namespace {

using host::aura::Option;
using host::aura::Page;

// An empty value restores the imoq.ini default.
struct IniChoice {
    PC_LocText name;
    const char* value;
};
struct IniRow {
    PC_LocText label;
    const char* key;
    std::vector<IniChoice> choices;
    bool restart;
    PC_LocText hint;
};

bool truthy(std::string_view v)
{
    return v == "true" || v == "yes" || v == "on" || v == "1";
}

IniRow Ini_Toggle(PC_LocText label, const char* key, PC_LocText hint, bool restart = false)
{
    return { label, key, { { TRGN("options.off", "Off"), "" }, { TRGN("options.on", "On"), "true" } }, restart, hint };
}

const std::vector<IniRow>& Ini_Rows(int page)
{
    static const std::vector<IniRow> display = {
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
        { TRGN("options.window_size", "Window size"), "scale", {
            { {}, "1" }, { {}, "" }, { {}, "3" }, { {}, "4" }
        }, true, TRGN("options.window_hint", "Set the window size at startup.") },
#endif
    };
    static const std::vector<IniRow> graphics = {
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
        { TRGN("options.renderer", "Renderer"), "gs-backend", {
            { PC_LOC_AS_IS("Vulkan"), "" },
            { PC_LOC_AS_IS("paraLLEl-GS"), "parallel" },
            { TRGN("options.built_in", "Built-in"), "builtin" },
        }, true, TRGN("options.renderer_hint", "Choose the renderer for the next start.") },
        { TRGN("options.super_sampling", "Super-sampling"), "ss", {
            { TRGN("options.auto", "Auto"), "" },
            { PC_LOC_AS_IS("x1"), "1" },
            { PC_LOC_AS_IS("x2"), "2" },
            { PC_LOC_AS_IS("x4"), "4" },
            { PC_LOC_AS_IS("x8"), "8" },
            { PC_LOC_AS_IS("x16"), "16" },
        }, true, TRGN("options.sampling_hint", "Smooth edges in paraLLEl-GS at startup.") },
#endif
    };
    static const std::vector<IniRow> system = {
        { TRGN("options.title_logo", "Title logo"), "title-logo", {
            { TRGN("options.aura", "Aura"), "" },
            { TRGN("options.original_logo", "Original"), "original" },
        }, true, TRGN("options.title_logo_hint", "Choose the logo on the title screen.") },
        { TRGN("options.holiday", "Holiday decorations"), "holiday", {
            { TRGN("options.in_season", "In season"), "" },
            { TRGN("options.off", "Off"), "off" },
            { TRGN("options.winter", "Winter"), "winter" },
            { TRGN("options.new_year", "New Year's"), "new-year" },
        }, true, TRGN("options.holiday_hint", "Change seasonal decorations on restart.") },
    };
    static const std::vector<IniRow> game = [] {
        std::vector<IniRow> options = {
#ifdef IMOQ_HAVE_ASSETS
            { TRGN("options.language", "Language"), "language", {}, false, TRGN("options.language_hint", "Choose the language of the game text.") },
#endif
#ifndef __EMSCRIPTEN__
            Ini_Toggle(TRGN("options.two_players", "Two players"), "coop", TRGN("options.two_players_hint", "Let a second pad control a party member."), true),
            Ini_Toggle(TRGN("options.start_in_the_world", "Start in The World"), "quick-start",
                TRGN("options.start_in_the_world_hint", "Skip the desktop and enter The World."), true),
#endif
            Ini_Toggle(TRGN("options.quick_pickup", "Quick pickup"), "quick-pickup", TRGN("options.quick_pickup_hint", "Skip the item box when a pickup fits.")),
            { TRGN("options.auto_attack", "Auto-attack"), "auto-attack", {
                { TRGN("options.off", "Off"), "" },
                { TRGN("options.hold_attack", "Hold attack"), "true" },
            }, false, TRGN("options.auto_attack_hint", "Hold the attack button to keep attacking.") },
            { TRGN("options.autosave", "Autosave"), "autosave", {
                { TRGN("options.off", "Off"), "" },
                { TRGN("options.leaving_town", "Leaving town"), "leave" },
                { TRGN("options.entering_town", "Entering town"), "enter" },
                { TRGN("options.leaving_and_entering", "Both"), "both" },
            }, false, TRGN("options.autosave_hint", "Save automatically at town gates.") },
            { TRGN("options.autosave_files", "Autosave files"), "autosave-files", {
                { PC_LOC_AS_IS("2"), "2" },
                { PC_LOC_AS_IS("3"), "" },
                { PC_LOC_AS_IS("4"), "4" },
            }, false, TRGN("options.autosave_files_hint", "Rotate saves through this many files.") },
            Ini_Toggle(TRGN("options.smooth_run_cycles", "Smooth run cycles"), "smooth-running",
                TRGN("options.smooth_run_cycles_hint", "Smooth abrupt steps in run animations.")),
            { TRGN("options.party_orders", "Party orders"), "party-orders", {
                { TRGN("options.kept", "Kept"), "" },
                { TRGN("options.original", "Original"), "original" },
            }, false, TRGN("options.party_orders_hint", "Keep orders active or let them expire.") },
            { TRGN("options.room_changes", "Room changes"), "room-changes", {
                { TRGN("options.original_rooms", "Original"), "" },
                { TRGN("options.quick", "Quick"), "quick" },
                { TRGN("options.instant", "Instant"), "instant" },
            }, false, TRGN("options.room_changes_hint", "Set the speed of room transitions.") },
        };
#ifndef __EMSCRIPTEN__
        options.push_back({ TRGN("options.name", "Name"), "name", {}, false, {} });
        if (discord::available()) {
            options.push_back({ TRGN("options.discord_status", "Discord status"), "discord", {
                { TRGN("options.on", "On"), "" },
                { TRGN("options.without_the_area", "Without the area"), "no-area" },
                { TRGN("options.without_the_server", "Without the server"), "no-server" },
                { TRGN("options.without_both", "Without both"), "no-area-server" },
                { TRGN("options.off", "Off"), "off" },
            }, false, TRGN("options.discord_status_hint", "Choose what Discord shows about play.") });
        }
        options.push_back(Ini_Toggle(TRGN("options.tester_report", "Tester report"), "gpu-report",
            TRGN("options.tester_report_hint", "Log Vulkan compatibility details."), true));
#ifdef IMOQ_HAVE_ASSETS
        options.push_back({ TRGN("options.language_discs", "Language discs"), "language-discs", {}, false,
            TRGN("options.import_hint", "Add another region on restart.") });
#endif
#endif
        return options;
    }();
    static const std::vector<IniRow> empty;
    switch (page) {
    case PC_DT_PAGE_DISPLAY: return display;
    case PC_DT_PAGE_GRAPHICS: return graphics;
    case PC_DT_PAGE_SYSTEM: return system;
    case PC_DT_PAGE_GAME: return game;
    default: return empty;
    }
}

int choice_of(const IniRow& row, std::string_view stored)
{
    const std::string_view key = row.key;
    if (key == "gs-backend" && (stored == "gpu" || stored == "vulkan")) {
        return 0;
    }
    if (key == "holiday" && (stored == "false" || stored == "no")) {
        stored = "off";
    }
    int fallback = 0;
    for (size_t index = 0; index < row.choices.size(); ++index) {
        const std::string_view value = row.choices[index].value;
        if (value == stored || (value == "true" && truthy(stored))) {
            return static_cast<int>(index);
        }
        if (value.empty()) {
            fallback = static_cast<int>(index);
        }
    }
    return fallback;
}

bool ini_restart_pending()
{
    for (int page : { PC_DT_PAGE_GAME, PC_DT_PAGE_SYSTEM, PC_DT_PAGE_DISPLAY, PC_DT_PAGE_GRAPHICS }) {
        for (const auto& row : Ini_Rows(page)) {
            if (row.restart && choice_of(row, config::get(row.key)) != choice_of(row, config::at_start(row.key))) {
                return true;
            }
        }
    }
    return false;
}

bool exists(const std::string& p)
{
    std::error_code ec;
    return !p.empty() && std::filesystem::exists(std::filesystem::u8path(p), ec);
}

// Read files once per visit, outside the drawing loop.
struct Facts {
    bool fresh = false;
    bool base = false, marker = false, iso = false, iso_set = false;
    uint64_t base_size = 0;
};
Facts g_facts;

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

#ifdef IMOQ_HAVE_ASSETS
std::vector<assets::ModEntry> sMods;

bool Save_Mods()
{
    if (assets::mods_save(sMods)) {
        return true;
    }
    sMods = assets::mods_list();
    return false;
}
#endif

int mods_shown()
{
#ifdef IMOQ_HAVE_ASSETS
    return static_cast<int>(sMods.size());
#else
    return 0;
#endif
}

bool mods_pending()
{
#ifdef IMOQ_HAVE_ASSETS
    const auto folder = assets::mods_folder();
    std::vector<std::string> order;
    for (const auto& mod : sMods) {
        if (mod_pending(folder, mod.name) != ModPending::kNone) {
            return true;
        }
        if (mod.enabled) {
            order.push_back(mod.name);
        }
    }
    return order != assets::mods_loaded();
#else
    return false;
#endif
}

bool restart_pending()
{
    return ini_restart_pending() || facts().marker || config::Language_Discs_Pending() || mods_pending();
}

enum { kDataInfo, kDataDisc, kDataRebuild, kDataMods, kDataFolder, kDataModsFolder, kDataSaves };

constexpr int kDataPages[] = {
    kDataInfo,
#ifdef __EMSCRIPTEN__
    kDataMods
#else
    kDataDisc, kDataRebuild, kDataMods, kDataFolder, kDataModsFolder, kDataSaves
#endif
};

Option Data_Row(int entry)
{
    char text[64];
    switch (entry) {
    case kDataInfo: {
        const char* hint = TRG("options.data_hint", "The game reads its data from base.zip.");
        const char* label = TRG("options.game_data", "Game data");
        if (facts().marker) {
            return { label, TRG("options.built_again_on_restart", "Built again on restart"), PC_DT_INFO, hint };
        }
        if (!facts().base) {
            return { label, TRG("options.built_at_the_next_start", "Built at the next start"), PC_DT_INFO, hint };
        }
        std::snprintf(text, sizeof(text), TRG("options.ready_1f_gb", "Ready (%.1f GB)"), static_cast<double>(facts().base_size) / 1e9);
        return { label, text, PC_DT_INFO, hint };
    }
    case kDataDisc: {
        const auto file = config::get("iso");
        const auto name = std::filesystem::u8path(file.empty() ? config::path("iso") : file).filename().u8string();
        const char* status = facts().iso_set ? TRG("options.here", " (here)") : TRG("options.not_here", " (not here)");
        return { TRG("options.disc_image", "Disc image"), name + status, PC_DT_TEXT, TRG("options.disc_hint", "Source used to build the game data.") };
    }
    case kDataRebuild: {
        const char* label = TRG("options.rebuild_game_data", "Rebuild game data");
        const char* hint = TRG("options.rebuild_hint", "Recreate base.zip from the disc image.");
        if (!facts().marker && !facts().iso) {
            return { label, TRG("options.needs_the_disc_image", "Needs the disc image"), PC_DT_DISABLED, hint };
        }
        return { label, facts().marker ? TRG("options.on_restart_rebuild", "On restart") : "", PC_DT_CONFIRM, hint };
    }
    case kDataMods: {
        const int count = mods_shown();
        int on = 0;
#ifdef IMOQ_HAVE_ASSETS
        for (const auto& mod : sMods) {
            on += mod.enabled;
        }
#endif
        std::snprintf(text, sizeof(text), count ? TRG("options.d_of_d_on", "%d of %d on") : TRG("options.none", "None"), on, count);
        return { TRG("options.mods", "Mods"), text, PC_DT_ACTION, TRG("options.mods_hint", "Enable mods and set their load order."), PC_DT_PAGE_MODS };
    }
    case kDataFolder:
        return { TRG("options.open_the_games_folder", "Open the game's folder"), "", PC_DT_ACTION, TRG("options.folder_hint", "Show files in the file manager.") };
    case kDataModsFolder:
        return { TRG("options.open_the_mods_folder", "Open the mods folder"), "", PC_DT_ACTION, TRG("options.folder_hint", "Show files in the file manager.") };
    default:
        return { TRG("options.open_the_saves_folder", "Open the saves folder"), "", PC_DT_ACTION, TRG("options.folder_hint", "Show files in the file manager.") };
    }
}

bool Data_Step(int entry)
{
    switch (entry) {
    case kDataRebuild: {
        std::string marker = config::rebuild_marker();
        if (facts().marker) {
            std::error_code ec;
            std::filesystem::remove(std::filesystem::u8path(marker), ec);
            return !ec;
        }
        if (!exists(config::path("iso")) || marker.empty()) {
            return false;
        }
        std::ofstream out(std::filesystem::u8path(marker));
        out << "The game data (base.zip) is built again from the disc image at the next start.\n";
        out.close();
        return out.good();
    }
    case kDataFolder:
        return config::open_folder(config::path("folder"));
    case kDataModsFolder: {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::u8path(config::path("mods")), ec);
        return config::open_folder(config::path("mods"));
    }
    case kDataSaves:
        return config::open_folder(config::path("saves"));
    }
    return false;
}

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

Option Mod_Row(int index)
{
#ifdef IMOQ_HAVE_ASSETS
    if (index < mods_shown()) {
        const auto& mod = sMods[index];
        std::string value = mod.enabled ? TRG("options.on", "On") : TRG("options.off", "Off");
        if (mod.enabled != mod.loaded) {
            value += TRG("options.on_restart", " (on restart)");
        }
        else if (mod_newer(mod.name)) {
            value += TRG("options.mod_update", ", update out");
        }
        return { std::to_string(index + 1) + " " + mod.name, value, PC_DT_CHOICE, TRG("options.mod_hint", "Later mods override earlier ones.") };
    }
#endif
    return { TRG("options.mods", "Mods"), TRG("options.none", "None"), PC_DT_INFO, TRG("options.packs_hint", "Install or remove mods.") };
}

struct PageName {
    const char* Id;
    PC_LocText Title;
    PC_LocText Summary {};
};
const PageName kPages[] = {
    { "settings", TRGN("options.aura_settings", "Aura Settings") },
    { "display", TRGN("options.display", "Display"), TRGN("options.display_summary", "Window and resolution") },
    { "graphics", TRGN("options.graphics", "Graphics"), TRGN("options.graphics_summary", "Effects and lighting") },
    { "lighting", TRGN("options.lighting", "Modern lighting") },
    { "motion", TRGN("options.frame_rate", "Frame rate"), TRGN("options.motion_summary", "Limit and motion") },
    { "hud", PC_LOC_AS_IS("HUD"), TRGN("options.hud_summary", "Size and position") },
    { "game", TRGN("options.game", "Game"), TRGN("options.play_and_autosave", "Play and autosave") },
    { "system", TRGN("options.system", "System"), TRGN("options.system_summary", "Startup and themes") },
    { "data", TRGN("options.data", "Data"), TRGN("options.game_data_and_mods", "Game data and mods") },
    { "mods", TRGN("options.mods", "Mods"), TRGN("options.mods_hint", "Enable mods and set their load order.") },
    { "world", TRGN("options.the_world", "The World") },
    { "game_updates", TRGN("options.updates", "Updates") },
    { "archipelago", PC_LOC_AS_IS("Archipelago"), TRGN("options.multiworld_randomizer", "multiworld randomizer") },
    { "controls", TRGN("options.controls", "Controls"), TRGN("options.controls_summary", "Input and camera") },
    { "bindings", TRGN("options.bindings", "Bindings"), TRGN("options.binding_summary", "Assign keys and buttons.") },
    { "pointer", TRGN("options.pointer", "Mouse and touch"), TRGN("options.pointer_hint", "Adjust the camera and touch controls.") },
    { "interface", TRGN("options.ui_mods", "Mods and interface"), TRGN("options.mod_summary", "Layout and scripts") },
    { "get_mods", TRGN("options.get_mods", "Get mods"), TRGN("options.get_mods_hint", "Aura's own mods, from dothack.online.") },
    { "packs", TRGN("options.mod_files", "Mod files"), TRGN("options.packs_hint", "Install or remove mods.") },
    { "updates", TRGN("options.mod_updates", "Mod updates"), TRGN("options.updates_summary", "Check for new mod versions.") },
    { "shortcuts", TRGN("options.mod_keys", "Mod hotkeys"), TRGN("options.keys_hint", "Set keyboard shortcuts for mods.") },
    { "mod_menu", TRGN("options.mod_menu", "Mod menu"), TRGN("options.mod_menu_hint", "Open commands provided by mods.") },
    { "tools", TRGN("options.tools", "Tools"), TRGN("options.tool_summary", "Performance and party") },
    { "party", TRGN("options.party", "Party members"), TRGN("options.party_hint", "Change who can join the party.") }
};
static_assert(std::size(kPages) == PC_DT_PAGES);

#ifdef __EMSCRIPTEN__
constexpr bool kWebBuild = true;
#else
constexpr bool kWebBuild = false;
#endif

std::atomic<bool> sHasHost;
std::atomic<int> sRequested { -1 };
std::mutex sPageMutex;
Page sHost, sPending, sCurrent;
std::vector<std::string> sPath;
std::string sGroup;
bool sRestart;

const std::vector<int>& Categories()
{
    const auto list = [](bool with_host) {
        std::vector<int> result;
        for (int page : { PC_DT_PAGE_DISPLAY, PC_DT_PAGE_GRAPHICS, PC_DT_PAGE_MOTION, PC_DT_PAGE_HUD, PC_DT_PAGE_CONTROLS,
            PC_DT_PAGE_GAME, PC_DT_PAGE_SYSTEM, PC_DT_PAGE_DATA, PC_DT_PAGE_INTERFACE, PC_DT_PAGE_ARCHIPELAGO, PC_DT_PAGE_GAME_UPDATES, PC_DT_PAGE_TOOLS }) {
            if (page >= PC_DT_PAGE_CONTROLS && !with_host) {
                continue;
            }
            if (kWebBuild && (page == PC_DT_PAGE_GAME_UPDATES || page == PC_DT_PAGE_CONTROLS || page == PC_DT_PAGE_TOOLS || (page == PC_DT_PAGE_DATA && config::path("mods").empty()))) {
                continue;
            }
            result.push_back(page);
        }
        return result;
    };
    static const auto basic = list(false);
    static const auto full = list(true);
    return sHasHost ? full : basic;
}

const IniRow* Ini_Option(int page, int index)
{
    const auto& rows = Ini_Rows(page);
    index -= Graphics_Count(page);
    return index >= 0 && index < static_cast<int>(rows.size()) ? &rows[index] : nullptr;
}

int Count(int page)
{
    switch (page) {
    case PC_DT_PAGE_WORLD:
        return imoq_dt_world_rows();
    case PC_DT_PAGE_GAME_UPDATES:
        return imoq_dt_updates_rows();
    case PC_DT_PAGE_ARCHIPELAGO:
        return imoq_dt_ap_rows();
    case PC_DT_PAGE_SETTINGS:
        return static_cast<int>(Categories().size()) + (kWebBuild ? sRestart : 2);
    case PC_DT_PAGE_DATA:
        return std::size(kDataPages);
    case PC_DT_PAGE_MODS:
        return std::max(1, mods_shown());
    case PC_DT_PAGE_HUD:
        return Graphics_Count(page) + 1 + static_cast<int>(sHasHost.load() && !kWebBuild);
    default:
        if (page >= PC_DT_PAGE_CONTROLS) {
            return sCurrent.Id == page ? static_cast<int>(sCurrent.Rows.size()) : 0;
        }
        const int size = static_cast<int>(Ini_Rows(page).size());
        const bool hide_sampling = page == PC_DT_PAGE_GRAPHICS && size && config::get("gs-backend") != "parallel";
        return Graphics_Count(page) + size - hide_sampling;
    }
}

Option Get_Row(int page, int index)
{
    if (page == PC_DT_PAGE_SETTINGS) {
        const int count = static_cast<int>(Categories().size());
        if (index < count) {
            const int target = Categories()[index];
            const char* status = target == PC_DT_PAGE_GAME_UPDATES && imoq_dt_update_waiting() ? TRG("options.a_new_version", "a new version") : "";
            return { PC_LocGameText(kPages[target].Title), status, PC_DT_ACTION, PC_LocGameText(kPages[target].Summary), target };
        }
        const char* warning = TRG("options.unsaved", "Unsaved progress will be lost.");
        if (index == count) {
            return { TRG("options.restart_now", "Restart now"), sRestart ? TRG("options.to_apply_the_changes", "to apply the changes") : "", PC_DT_CONFIRM, warning };
        }
        return { TRG("options.quit", "Quit game"), "", PC_DT_CONFIRM, warning };
    }
    if (page == PC_DT_PAGE_DATA) {
        return Data_Row(kDataPages[index]);
    }
    if (page == PC_DT_PAGE_MODS) {
        return Mod_Row(index);
    }
    if (page >= PC_DT_PAGE_CONTROLS) {
        return sCurrent.Rows[index];
    }
    if (const auto* row = Ini_Option(page, index)) {
        const char* label = PC_LocGameText(row->label);
        const char* hint = PC_LocGameText(row->hint);
        const std::string_view key = row->key;
#ifdef IMOQ_HAVE_ASSETS
        if (key == "language-discs") {
            const char* action = config::Language_Discs_Pending() ? TRG("options.asked_on_restart", "Asked on restart") : TRG("options.import", "Import");
            return { label, action, PC_DT_ACTION, hint };
        }
        if (key == "language") {
            return { label, assets::language_name(), PC_DT_CHOICE, hint };
        }
#endif
        if (key == "name") {
            auto value = config::get(row->key);
            return { label, value.empty() ? "Player" : value, PC_DT_TEXT };
        }
        const int current = choice_of(*row, config::get(row->key));
        std::string value;
        if (key == "scale") {
            const auto [width, height] = Window_Size(current + 1, get().aspect_mode != AspectMode::Ratio4x3);
            value = std::to_string(width) + " x " + std::to_string(height);
        }
        else {
            value = PC_LocGameText(row->choices[current].name);
        }
        if (row->restart && current != choice_of(*row, config::at_start(row->key))) {
            value += TRG("options.on_restart", " (on restart)");
        }
        return { label, value, PC_DT_CHOICE, hint };
    }
    if (page == PC_DT_PAGE_HUD && index >= Graphics_Count(page)) {
        if (index == Graphics_Count(page)) {
            return { TRG("options.reset_hud", "Reset HUD layout"), "", PC_DT_CONFIRM, TRG("options.reset_hud_hint", "Restore default HUD sizes and positions.") };
        }
        return { TRG("options.edit_hud", "Edit HUD Layout"), "", PC_DT_ACTION, TRG("options.edit_hud_hint", "Drag HUD panels into position.") };
    }
    const auto& settings = get();
    const auto& row = Graphics_Option(page, index, settings);
    const char* blocked = row.Blocked(settings);
    const bool link = !blocked && row.Kind == GraphicsRow::Link;
    return { PC_LocGameText(row.Label), row.Text(settings), blocked ? PC_DT_DISABLED : link ? PC_DT_ACTION : PC_DT_CHOICE,
        blocked ? blocked : row.Help(settings), link ? PC_DT_PAGE_LIGHTING : -1 };
}

bool Step(int page, int index, int direction)
{
    if (page == PC_DT_PAGE_SETTINGS) {
        if (index == static_cast<int>(Categories().size())) {
            config::request_restart();
        }
        else {
            config::request_quit();
        }
        return true;
    }
    if (page == PC_DT_PAGE_DATA) {
        const bool changed = Data_Step(kDataPages[index]);
        g_facts.fresh = false;
        return changed;
    }
    if (page == PC_DT_PAGE_MODS) {
#ifdef IMOQ_HAVE_ASSETS
        auto& mod = sMods[index];
        mod.enabled = !mod.enabled;
        return Save_Mods();
#else
        return false;
#endif
    }
    if (page >= PC_DT_PAGE_CONTROLS) {
        const auto& row = sCurrent.Rows[index];
        std::lock_guard lock(sPageMutex);
        if (sPending.Edit >= 0 || sHost.Id != page || sHost.Busy || sHost.Hidden) {
            return false;
        }
        sPending.Edit = index;
        sPending.Direction = direction;
        sPending.Expected = row;
        return true;
    }
    const int step = direction < 0 ? -1 : 1;
    if (const auto* row = Ini_Option(page, index)) {
#ifdef IMOQ_HAVE_ASSETS
        if (std::string_view(row->key) == "language-discs") {
            return config::Set_Language_Discs_Pending(!config::Language_Discs_Pending());
        }
        if (std::string_view(row->key) == "language") {
            const auto& id = assets::language_step(step);
            return !id.empty() && config::set(row->key, id);
        }
#endif
        const int count = static_cast<int>(row->choices.size());
        const int next = (choice_of(*row, config::get(row->key)) + step + count) % count;
        return config::set(row->key, row->choices[next].value);
    }
    auto settings = get();
    if (page == PC_DT_PAGE_HUD && index >= Graphics_Count(page)) {
        if (index > Graphics_Count(page)) {
            settings.hud_edit_mode = true;
            set(settings);
            return true;
        }
        reset_hud_layout(settings);
    }
    else {
        const auto& row = Graphics_Option(page, index, settings);
        const int value = row.Read(settings);
        const int next = row.Next(settings, value, step);
        if (next == value) {
            return false;
        }
        row.Write(settings, next);
    }
    set(settings);
    return save();
}

} // namespace
} // namespace host::settings

using namespace host::settings;
namespace config = host::config;

bool host::aura::Page::Toggle(const char* label, bool& value, const char* blocked, const char* hint)
{
    const bool edit = Add({ label, value ? TRG("options.on", "On") : TRG("options.off", "Off"), blocked ? PC_DT_DISABLED : PC_DT_CHOICE, blocked ? blocked : hint });
    if (edit) {
        value = !value;
    }
    return edit;
}

void host::aura::Page::Link(int page, const char* blocked)
{
    Add({ imoq_dt_title(page), "", blocked ? PC_DT_DISABLED : PC_DT_ACTION, blocked ? blocked : PC_LocGameText(kPages[page].Summary), blocked ? -1 : page });
}

void host::aura::Enable()
{
    sHasHost = true;
}

bool host::aura::Active()
{
    return sRequested >= 0;
}

bool host::aura::Needs_Frame()
{
    return sRequested >= PC_DT_PAGE_CONTROLS;
}

void host::aura::Pump(void (*fill)(Page&))
{
    const int page = sRequested.load();
    if (page < PC_DT_PAGE_CONTROLS) {
        return;
    }
    Page next;
    {
        std::lock_guard lock(sPageMutex);
        if (sRequested != page) {
            return;
        }
        next = std::exchange(sPending, {});
        next.Entered = sHost.Id != page;
        next.Path = sPath;
    }
    next.Id = page;
    fill(next);
    if (next.Rows.empty()) {
        next.Rows.push_back({ TRG("options.none", "None"), "", PC_DT_INFO });
    }
    std::lock_guard lock(sPageMutex);
    if (sRequested == page && next.Path == sPath) {
        sHost = std::move(next);
    }
}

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

extern "C" void imoq_dt_page_opened(int page, int group)
{
    ps2::HostAllocScope host;
    {
        std::lock_guard lock(sPageMutex);
        sPending = sHost = {};
        if (page != sRequested) {
            sPath.clear();
        }
        else if (group >= 0 && group < static_cast<int>(sCurrent.Rows.size())) {
            sPath.push_back(sCurrent.Rows[group].Label);
        }
        else if (!sPath.empty()) {
            sPath.pop_back();
        }
        sGroup = sPath.empty() ? "" : sPath.back().substr(0, sPath.back().find("##"));
        sRequested = page;
    }
    sCurrent = {};
    if (page == PC_DT_PAGE_SETTINGS || page == PC_DT_PAGE_DATA || page == PC_DT_PAGE_MODS) {
        g_facts.fresh = false;
#ifdef IMOQ_HAVE_ASSETS
        sMods = assets::mods_list();
#endif
        if (page == PC_DT_PAGE_SETTINGS) {
            sRestart = restart_pending();
        }
    }
}

extern "C" const char* imoq_dt_group()
{
    return sGroup.empty() ? nullptr : sGroup.c_str();
}

extern "C" const char* imoq_dt_title(int page)
{
    return page >= 0 && page < PC_DT_PAGES ? PC_LocGameText(kPages[page].Title) : "";
}

extern "C" const char* imoq_dt_id(int page)
{
    return page >= 0 && page < PC_DT_PAGES ? kPages[page].Id : "";
}

extern "C" int imoq_dt_rows(int page)
{
    ps2::HostAllocScope host;
    if (page >= PC_DT_PAGE_CONTROLS) {
        std::lock_guard lock(sPageMutex);
        if (sHost.Id == page && !sHost.Rows.empty()) {
            sCurrent = std::move(sHost);
            sHost.Rows.clear();
        }
    }
    return Count(page);
}

extern "C" int imoq_dt_hidden()
{
    return sCurrent.Hidden || get().hud_edit_mode;
}

extern "C" int imoq_dt_busy()
{
    return sCurrent.Busy || imoq_dt_hidden();
}

extern "C" PC_AuraRow imoq_dt_row(int page, int index)
{
    ps2::HostAllocScope host;
    if (index < 0 || index >= Count(page)) {
        return { {}, {}, nullptr, PC_DT_INFO, -1 };
    }
    if (page == PC_DT_PAGE_WORLD || page == PC_DT_PAGE_GAME_UPDATES || page == PC_DT_PAGE_ARCHIPELAGO) {
        PC_AuraRow row { {}, {}, nullptr, PC_DT_INFO, -1 };
        if (page == PC_DT_PAGE_WORLD) {
            row.Kind = imoq_dt_world_kind(index);
            imoq_dt_world_row(index, row.Label, sizeof(row.Label), row.Value, sizeof(row.Value));
        }
        else if (page == PC_DT_PAGE_ARCHIPELAGO) {
            row.Kind = imoq_dt_ap_kind(index);
            imoq_dt_ap_row(index, row.Label, sizeof(row.Label), row.Value, sizeof(row.Value));
        }
        else {
            row.Kind = imoq_dt_updates_kind(index);
            imoq_dt_updates_row(index, row.Label, sizeof(row.Label), row.Value, sizeof(row.Value));
            if (row.Kind == PC_DT_CONFIRM) {
                row.Hint = TRG("options.unsaved", "Unsaved progress will be lost.");
            }
        }
        return row;
    }
    auto row = Get_Row(page, index);
    if (page == PC_DT_PAGE_MOD_MENU) {
        if (const auto mark = row.Label.find("##"); mark != std::string::npos) {
            row.Label.resize(mark);
        }
    }
    PC_AuraRow result { {}, {}, row.Hint, row.Kind, row.Opens };
    PC_Fill(result.Label, "%s", row.Label.c_str());
    PC_Fill(result.Value, "%s", row.Value.c_str());
    return result;
}

extern "C" int imoq_dt_step(int page, int index, int direction)
{
    ps2::HostAllocScope host;
    if (index < 0 || index >= Count(page)) {
        return 0;
    }
    if (page == PC_DT_PAGE_WORLD) {
        return imoq_dt_world_step(index);
    }
    if (page == PC_DT_PAGE_GAME_UPDATES) {
        return imoq_dt_updates_step(index, direction ? direction : 1);
    }
    if (page == PC_DT_PAGE_ARCHIPELAGO) {
        return imoq_dt_ap_step(index);
    }
    const auto row = Get_Row(page, index);
    if (!row.Editable() || row.Kind == PC_DT_TEXT) {
        return 0;
    }
    return Step(page, index, direction);
}

extern "C" void imoq_dt_text(int page, int index, char* text, int size)
{
    ps2::HostAllocScope host;
    if (page == PC_DT_PAGE_WORLD) {
        imoq_dt_world_text(index, text, size);
        return;
    }
    if (page == PC_DT_PAGE_ARCHIPELAGO) {
        imoq_dt_ap_text(index, text, size);
        return;
    }
    auto value = config::get(page == PC_DT_PAGE_DATA ? "iso" : "name");
    if (value.empty() && page == PC_DT_PAGE_DATA) {
        value = config::path("iso");
    }
    std::snprintf(text, size, "%s", value.c_str());
}

extern "C" void imoq_dt_set_text(int page, int index, const char* text)
{
    ps2::HostAllocScope host;
    if (page == PC_DT_PAGE_WORLD) {
        imoq_dt_world_set_text(index, text);
        return;
    }
    if (page == PC_DT_PAGE_ARCHIPELAGO) {
        imoq_dt_ap_set_text(index, text);
        return;
    }
    std::string value = text;
    value.erase(value.find_last_not_of(' ') + 1);
    if (page == PC_DT_PAGE_DATA) {
        config::set("iso", value);
        config::set_path("iso", value.empty() ? "game.iso" : value);
        g_facts.fresh = false;
    }
    else {
        config::set("name", value);
    }
}

extern "C" int imoq_dt_move(int page, int index, int direction)
{
#ifdef IMOQ_HAVE_ASSETS
    ps2::HostAllocScope host;
    const int next = index + (direction < 0 ? -1 : 1);
    if (page == PC_DT_PAGE_MODS && index >= 0 && index < mods_shown() && next >= 0 && next < mods_shown()) {
        std::swap(sMods[index], sMods[next]);
        return Save_Mods() ? next : index;
    }
#endif
    return index;
}
