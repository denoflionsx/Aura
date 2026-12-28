// Host entry point: sets up the platform, boots the EE main thread, then runs
// the display loop (one vblank, one present per NTSC field).
#include "include/pc_frames.h"
#include "include/pc_loc.h"
#include "ps2/loc.h"
#include "log_file.h"
#ifdef IMOQ_ANDROID_APP
#include "android/android.h"
#include <SDL3/SDL_main.h>
#endif
#include "host/discord.h"
#include "host/mod_install.h"
#include "host/mod_link.h"
#include "host/mod_updates.h"
#include "host/host.h"
#include "host/own_server.h"
#include "host/server_mods.h"
#include "host/settings.h"
#include "games.h"
#include "net/lobby.h"
#include "net/online_build.h"
#include "net/online.h"
#include "profile.h"
#include "ps2/pine_server.h"
#ifdef IMOQ_BUILD_GAME
extern "C" bool PC_TestHookArmed(); // port/game/test_hook.cpp
#endif
#include "ps2/timestep.h"
#include "render/scene_capture.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <timeapi.h>
#else
#include <sys/resource.h>
#endif
#include "ps2/kernel.h"
#include "ps2/clock.h"
#include "ps2/vif.h"

extern "C" void imoq_mod_bodies_read(void); // port/assets/mod_bodies.cpp
extern "C" void imoq_mod_weapons_read(void); // port/assets/mod_weapons.cpp
#ifdef __linux__
extern "C" void imoq_heap_track_dump(); // port/ps2/heap_track.cpp
#endif
#include "ps2/iop.h"
#include "ps2/pointer.h"
#ifdef IMOQ_UI_MODS
#include "host/ui_mods.h"
#endif
#include "ps2/ps2.h"
#include "ps2/perf.h"
#include "ps2/movie.h"
#include "ps2/status.h"
#include "ps2/dynlib.h"
#include "ps2/gs_gpu.h"
#include "ps2/cdvd.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/iso.h"
#include "assets/looks.h"
#include "net/looks.h"
#include "ps2/zip.h"
#include "assets/language.h"
#endif
#include "ps2/tex_dump.h"
#include "host/artwork.h"
#include "host/config_file.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <atomic>
#include <chrono>
#include <utility>
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <thread>
#ifndef _WIN32
#include <dirent.h>
#include <malloc.h>
#ifdef __EMSCRIPTEN__
#include <emscripten/em_asm.h>
#endif
#include <signal.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
#include <cstring>
#include <set>
#include <string>
#include <thread>
#include <vector>

// The game's main() (IMOQ_Decomp/src/system/main.cpp, renamed by the build),
// or the built-in self test when the game isn't compiled in.
#include "ps2/game_hooks.h"

#ifdef IMOQ_BUILD_GAME
void PC_RefreshLanguage();
#endif

namespace {

#ifdef IMOQ_BUILD_GAME
extern "C" int PC_AssetsUnpack(const char* dir, bool extract = false); // game/src/source/filelib.cpp
#endif

struct Args {
    std::string iso;
    std::vector<std::string> isos; // (every --iso: the four volumes' images, for the first launch)
    std::string base;      // the game data archive (--base; default base.zip beside the executable)
    bool from_iso = false; // run from the disc image as before, no archive (--from-iso)
    std::string mods;      // the mods folder (--mods; default mods/ beside the executable)
    bool no_mods = false;  // (--no-mods)
    std::string looks = "on"; // shared looks online: on, send, receive or off (--looks)
    std::string npc_look_in, npc_look_out; // an NPC look's recipe for the mmo server (--npc-look FILE.ccs OUT)
    bool looks_selftest = false; // the shared looks' rules checked over the game data, then exit (--looks-selftest)
    std::string dump_all_textures; // every texture in the game data written there, then exit (--dump-all-textures)
    std::vector<std::string> swap; // DONOR TARGET MOD: a character swap made as a mod folder (--swap)
    std::vector<std::string> unpack_ccs; // FILE DIR: one CCS file (raw or gzipped) unpacked (--unpack-ccs)
    long frames = -1; // stop after N frames (automated runs)
    std::string gs_replay; // render a GS capture and exit
    std::string assets;       // the asset overlay's folder (--assets, IMOQ_ASSETS)
    std::string extract_data; // write DATA.BIN's entries there and exit (--extract-data)
    std::string language;
    std::string unpack_text; // the game's text tables alone, as --unpack writes them (--unpack-text)
    std::string unpack; // the game data as the decomp's asset tools unpack it (--unpack)
    std::string pack_src, pack_out; // an unpacked tree packed for the asset overlay (--pack SRC OUT)
    std::string blender; // CCS folders exported to glTF for Blender (--blender PATH)
    bool blender_import = false; // or what Blender saved over them imported (--blender-import PATH)
    std::string blender_out; // where --blender unpacks files from the game data (--blender-out DIR)
    std::string import_saves, export_saves; // move the saves in or out and exit
    std::string extract_movies; // write the disc's movies there and exit (--extract-movies)
    host::Options host;
    net::Config online;    // --host / --join
    bool online_on = false;
    bool online_host = false; // --host
};

void set_env(const char* name, const char* value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

void usage(const char* exe)
{
    std::fprintf(stderr,
        "usage: %s [--iso PATH] [--frames N] [--scale N] [--fullscreen] [--gs-backend NAME] [--ss N] [--gpu-scale N]\n"
        "  --iso PATH     a disc image (default: $IMOQ_ISO, then game.iso): read once, on first launch, to build the base\n"
        "                 archive. Give all four volumes from a region (--iso each). Extra sets supply text and artwork.\n"
        "  --base PATH    the game data archive (default: base.zip beside the executable; built from the disc when missing)\n"
        "  --from-iso     run from the disc image itself, without the archive\n"
        "  --mods DIR     the mods folder (default: mods/ beside the executable; its load_order.txt orders them)\n"
        "  --no-mods      leave the mods out\n"
        "  --unpack-ccs FILE DIR  one CCS file (as stored, or gzipped) unpacked into the folder DIR, and exit\n"
        "  --swap DONOR TARGET MOD  the unpacked CCS folder DONOR as TARGET (e.g. spc/CTU1BODY.CCS, Kite) in the mod folder MOD, its names renamed, and exit\n"
        "  --frames N     exit after N frames\n"
        "  --scale N      startup window scale (default 2, 1280x720 in widescreen)\n"
        "  --fullscreen   start full screen\n"
        "  --gs-replay F  render a GS capture (IMOQ_GS_CAPTURE) and exit\n"
        "  --gs-backend NAME  vulkan (default, alias gpu: native PC Vulkan renderer), parallel (opt-in paraLLEl-GS), or builtin ($IMOQ_GS_BACKEND)\n"
        "  --ss N         paraLLEl-GS super-sampling: 1, 2, 4, 8 or 16 ($IMOQ_PGS_SS)\n"
        "  --ui-scale S   the overlay's windows (the ` menu) at S times their size (default: the window's\n"
        "                 height over 720) ($IMOQ_UI_SCALE)\n"
        "  --gpu-scale N  the GPU renderer (--gs-backend gpu) at N times the PS2's resolution, 1 to 4, or auto: from the window's height (the default; $IMOQ_GPU_SCALE)\n"
        "  --assets DIR   files read in place of the disc's: DIR/DATA/<section>/<name> an entry of\n"
        "                 DATA.BIN (town, field, pc, ...), DIR/STREAM/STR1.BIN a whole file ($IMOQ_ASSETS)\n"
        "  --extract-data DIR  write every DATA.BIN entry to DIR/DATA/<section>/<name> and exit\n"
        "  --unpack DIR        the game data as editable files (the decomp's tools/assets layout: DIR/DATA/DATA.BIN/...) and exit\n"
        "  --language NAME     text language or translation mod ID (default: the base disc language)\n"
        "  --unpack-text DIR   the game's text and tables alone (DIR/TEXT/<unit>.json; no game data needed) and exit\n"
        "  --pack SRC OUT      an unpacked tree packed for the asset overlay (OUT/DATA/<category>/<name>; use --assets OUT) and exit\n"
        "  --blender PATH      a CCS folder of an unpacked tree (or every one under PATH) exported to <folder>/blender/ as glTF and exit;\n"
        "                      or a file of the game data (spc/CTU1BODY.CCS), a category (spc) or all, unpacked from the base archive\n"
        "                      into --blender-out DIR (default blender-export/ beside the executable, a mod folder's layout) first\n"
        "                      packing (and --assets) imports what Blender saved over it\n"
        "  --blender-out DIR   where --blender unpacks game data first (default blender-export/ beside the executable)\n"
        "  --blender-import PATH  what Blender saved in PATH's blender/ folders imported into its JSON (as packing does) and exit\n"
        "  --extract-movies DIR write the disc's movies to DIR/PSS/<NAME>.mkv, as they are, and exit\n"
        "                      (with --assets DIR they play from there; replace them with any MKV/WebM/MP4)\n"
        "  --import-saves FILE copy the game's saves from a PCSX2 memory card (.ps2), a .psu or a\n"
        "                      folder into memcard/ (the saves there are kept in memcard-backup/) and exit\n"
        "  --export-saves FILE write the game's saves as a .psu (PCSX2's memory card manager imports it) and exit\n"
        "  --anti-flicker with --gs-backend gpu: keep the game's anti-flicker filter (its two display circuits\n"
        "                 blended a line apart: softer, as on a TV) ($IMOQ_ANTI_FLICKER)\n"
        "  --gpu-report   with --gs-backend gpu: logs the first few of each kind of read the renderer still\n"
        "                 makes from emulated GS memory, for testers' reports ($IMOQ_FALLBACK_LOG)\n"
        "  --interp       with --gs-backend gpu: frames the game draws at 30 fps shown at 60, a frame\n"
        "                 between each two drawn by interpolation, a field later ($IMOQ_INTERP)\n"
        "  --no-dynamic-timestep  disable native dynamic timestep and run classic fixed-rate PS2 stepping ($IMOQ_DYNAMIC_TIMESTEP=0)\n"
        "  --sim-fps N    simulate a fixed host framerate of N fps for dynamic-timestep testing (5..4000; $IMOQ_SIM_FPS)\n"
        "  --widescreen   16:9: a wider 3D view, presented 16:9 (movies stay 4:3; $IMOQ_WIDESCREEN)\n"
        "  --hud-scale S  the field's map and the party's panels at S times their size (0.4-1)\n"
        "                 ($IMOQ_HUD_SCALE)\n"
        "  --coop         local co-op: a second gamepad controls the first party member ($IMOQ_COOP)\n"
        "  --warp-to A[:F[:R]]  debugging: from a town, to event area A (17: Expansive Haunted Sea of\n"
        "                 Sand), floor F of its dungeon, room R there; or the Warp window, ` menu ($IMOQ_WARP)\n"
        "  --story-to G   debugging: once in a town, the main story before script group G is done\n"
        "                 (flags only, as the game does for a later volume; $IMOQ_STORY_TO)\n"
        "  --debug-strong debugging: Kite's hits do the most damage there is, enemies' none ($IMOQ_DEBUG_STRONG)\n"
        "  --debug-auto-text  debugging: message boxes confirm themselves ($IMOQ_AUTO_TEXT)\n"
        "  --test-hook [PORT]  testing: serve the test hook to tools/runner/port_test.py over PINE\n"
        "                 on 127.0.0.1:PORT (28011; $IMOQ_TEST_HOOK)\n"
        "  --debug-mode   testing: the decomp's debug mode (the party takes no damage, hits break\n"
        "                 protects ...), for the story runs ($IMOQ_DEBUG_MODE)\n"
        "  --drain-anything  debugging: Data Drain without a protect break first ($IMOQ_DRAIN_ANY)\n"
        "  --debug-items     debugging: Kite carries the condition cards and Banes ($IMOQ_DEBUG_ITEMS)\n"
        "  --loot-native  online: loot rolls in the game's own window, not the overlay's ($IMOQ_LOOT_NATIVE)\n"
        "  --looks MODE   online: your mods' look of your character (its body's model and textures, its\n"
        "                 voice) shown to the others, and theirs to you: on (default), send, receive or off\n"
        "  --looks-selftest  check the shared looks' rules over the game data and exit\n"
        "  --npc-look FILE.ccs OUT  an NPC look for imoq_mmo's scripts: FILE (a modded copy of a body's\n"
        "                    file, or a mod's unpacked folder of one) as the recipe the game builds\n"
        "                    it from, written to OUT, and exit\n"
        "  --dump-all-textures [DIR]  dump texture and palette pairs from the game and mods, then exit\n"
        "  --dump-textures [DIR]  dump each pair seen in play as an indexed PNG (Vulkan, builtin or GPU)\n"
        "                 to DIR (default texture-dump beside the game, $IMOQ_TEX_DUMP)\n"
        "  --quick-start [N] debugging: skip the title and desktop, load memory card file N (1)\n"
        "                    and log straight into The World ($IMOQ_QUICK_START)\n"
        "  --deterministic  a run that goes the same every time: a virtual clock, fields when the\n"
        "                   game is ready for them, no movies (docs/modernization.md; $IMOQ_DETERMINISTIC)\n"
        "  --trace F      the game's state each frame, to F (tools/verify.py; $IMOQ_TRACE)\n"
        "  --record-input F  record pad 1 per game frame to F ($IMOQ_INPUT_RECORD)\n"
        "  --replay-input F  play pad 1 back from such a file ($IMOQ_INPUT_REPLAY)\n"
        "  --host         host an online session (docs/online.md; UDP port 47267 unless --port)\n"
        "  --join ADDR    join the online session hosted at ADDR (name or IPv4, optionally ADDR:PORT)\n"
        "  --port N       the online session's UDP port\n"
        "  --name NAME    your name online (default Player)\n"
        "  --lobby ADDR   the lobby server (ADDR or ADDR:PORT, UDP 47268; default dothack.online, the\n"
        "                 official one, except with --host; none for no lobby): a hosted session is\n"
        "                 listed there; The World's sign-in and the Online window (F4) list its sessions\n"
        "  --lobby-join ID  join session ID on the lobby (as The World's sign-in lists them; needs --lobby)\n"
        "  --slot N       play character N (1 to 8) on a server that keeps your characters, unasked\n"
        "                 (0: ask, even with --quick-start)\n"
        "  --folder PATH  run in this folder: imoq.ini and the saves are there (how Discord starts the game)\n"
        "  --link LINK    aura://mod/NAME: ask to add that official mod (how the website opens the game;\n"
        "                 the last option: anything after it is ignored)\n"
        "  --config PATH  options file (default imoq.ini; its keys are these options without the\n"
        "                 dashes, \"key = value\", true or false for switches; options given here win)\n",
        exe);
}

struct ConfigKey {
    const char* key;
    bool takes_value; // else a switch: true/yes/on/1 sets it
};
const ConfigKey kConfigKeys[] = {
    { "iso", true }, { "scale", true }, { "fullscreen", false }, { "gs-backend", true }, { "ss", true }, { "widescreen", false }, { "hud-scale", true },
    { "coop", false }, { "drain-anything", false }, { "debug-items", false }, { "debug-strong", false }, { "loot-native", false }, { "quick-start", true }, { "record-input", true },
    { "replay-input", true }, { "host", false }, { "join", true }, { "port", true }, { "name", true }, { "frames", true },
    { "lobby", true }, { "gpu-scale", true }, { "ui-scale", true }, { "interp", false }, { "gpu-report", false }, { "anti-flicker", false }, { "base", true }, { "language", true }, { "mods", true }, { "no-mods", false }, { "from-iso", false }, { "looks", true }, { "dump-textures", true },
    { "assets", true },
};

bool truthy(const std::string& v)
{
    std::string l;
    for (char c : v) {
        l += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return l == "true" || l == "yes" || l == "on" || l == "1";
}

std::vector<std::string> load_config(const std::string& path)
{
    std::vector<std::string> words;
    for (const auto& [key, val, line] : host::config::Startup_Options()) {
        if (key == "update-url" || key == "update-ca" || key == "update-check" || key == "quick-pickup" || key == "auto-attack" || key == "room-changes" || key == "smooth-running" || key == "party-orders" || key == "title-logo" || key == "holiday" || key == "discord" || key == "mod-updates" || key == "mod-updates-off" || key == "randomizer-api") {
            continue;
        }
        if (key == "autosave" || key == "autosave-files" || key == "autosave-written" || key == "autosave-next") {
            continue;
        }
        const ConfigKey* k = nullptr;
        for (const ConfigKey& c : kConfigKeys) {
            k = key == c.key ? &c : k;
        }
        if (!k) {
            std::fprintf(stderr, "%s:%zu: unknown option \"%s\" (ignored)\n", path.c_str(), line, key.c_str());
            continue;
        }
        if (!k->takes_value || key == "quick-start") { // a switch (quick-start: a switch or a file number)
            if (key == "quick-start" && !val.empty() && val[0] >= '1' && val[0] <= '9') {
                words.push_back("--quick-start");
                words.push_back(val);
            }
            else if (truthy(val)) {
                words.push_back("--" + key);
            }
            else if (key == "widescreen") {
                words.push_back("--no-widescreen");
            }
            continue;
        }
        if (!val.empty()) {
            words.push_back("--" + key);
            words.push_back(val);
        }
    }
    return words;
}

void restart_self(int argc, char** argv)
{
#ifdef _WIN32
    std::wstring cmd = GetCommandLineW();
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi = {};
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, GetConsoleWindow() ? 0 : DETACHED_PROCESS, nullptr, nullptr, &si, &pi)) { // (no console here: none there)
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
#elif defined(IMOQ_ANDROID_APP)
    (void)argc, (void)argv;
    host::android_restart();
#else
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        setsid(); // (on its own: not taken down with this one)
        std::vector<char*> av(argv, argv + argc);
        av.push_back(nullptr);
        // The executable at the game's path (an update put a new one there: /proc/self/exe is the
        // old one, renamed aside).
        std::string exe = ps2::exe_dir() + "/imoq";
        execv(exe.c_str(), av.data());
        execv("/proc/self/exe", av.data());
        _exit(127);
    }
#endif
}

bool parse(int argc, char** argv, Args& args)
{
    if (const char* env = std::getenv("IMOQ_ISO")) {
        args.iso = env;
    }
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if (a == "--from-iso") {
            args.from_iso = true;
        }
        else if (a == "--unpack-ccs") {
            for (int k = 0; k < 2; k++) {
                const char* v = value();
                if (!v) {
                    return false;
                }
                args.unpack_ccs.push_back(v);
            }
        }
        else if (a == "--swap") {
            for (int k = 0; k < 3; k++) {
                const char* v = value();
                if (!v) {
                    return false;
                }
                args.swap.push_back(v);
            }
        }
        else if (a == "--no-mods") {
            args.no_mods = true;
        }
        else if (a == "--mods") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.mods = v;
        }
        else if (a == "--base") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.base = v;
        }
        else if (a == "--iso") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.iso = v;
            args.isos.push_back(v);
        }
        else if (a == "--frames") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.frames = std::atol(v);
        }
        else if (a == "--scale") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.host.scale = std::atoi(v);
        }
        else if (a == "--gs-replay") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.gs_replay = v;
        }
        else if (a == "--gs-backend" || a == "--ss" || a == "--gpu-scale" || a == "--ui-scale" || a == "--record-input" || a == "--replay-input" || a == "--sim-fps") {
            const char* v = value();
            if (!v) {
                return false;
            }
            if (a == "--ss" && std::string(v) != "1" && std::string(v) != "2" && std::string(v) != "4" && std::string(v) != "8" && std::string(v) != "16") {
                std::fprintf(stderr, "--ss takes 1, 2, 4, 8 or 16, not %s\n", v);
                return false;
            }
            // Read where they apply (gs::pgs::init, libpad.cpp).
            const char* name = a == "--ss"      ? "IMOQ_PGS_SS"
                : a == "--gpu-scale"            ? "IMOQ_GPU_SCALE"
                : a == "--ui-scale"             ? "IMOQ_UI_SCALE"
                : a == "--gs-backend"           ? "IMOQ_GS_BACKEND"
                : a == "--record-input"         ? "IMOQ_INPUT_RECORD"
                : a == "--sim-fps"              ? "IMOQ_SIM_FPS"
                                                : "IMOQ_INPUT_REPLAY";
#ifdef _WIN32
            _putenv_s(name, v);
#else
            setenv(name, v, 1);
#endif
        }
        else if (a == "--pack") {
            const char* v = value();
            const char* w = v ? value() : nullptr;
            if (!v || !w) {
                return false;
            }
            args.pack_src = v;
            args.pack_out = w;
        }
        else if (a == "--blender-out") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.blender_out = v;
        }
        else if (a == "--blender" || a == "--blender-import") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.blender = v;
            args.blender_import = a == "--blender-import";
        }
        else if (a == "--language") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.language = v;
        }
        else if (a == "--unpack-text") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.unpack_text = v;
        }
        else if (a == "--unpack") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.unpack = v;
        }
        else if (a == "--extract-movies") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.extract_movies = v;
        }
        else if (a == "--import-saves" || a == "--export-saves") {
            const char* v = value();
            if (!v) {
                return false;
            }
            (a == "--import-saves" ? args.import_saves : args.export_saves) = v;
        }
        else if (a == "--assets" || a == "--extract-data") {
            const char* v = value();
            if (!v) {
                return false;
            }
            (a == "--assets" ? args.assets : args.extract_data) = v;
        }
        else if (a == "--anti-flicker") {
            // Read by gs.cpp (queue_gpu_display): the game's blend of its two display circuits kept.
#ifdef _WIN32
            _putenv_s("IMOQ_ANTI_FLICKER", "1");
#else
            setenv("IMOQ_ANTI_FLICKER", "1", 1);
#endif
        }
        else if (a == "--gpu-report") {
            // Read by gs.cpp (note_fallback): the renderer's reads of emulated GS memory, logged.
#ifdef _WIN32
            _putenv_s("IMOQ_FALLBACK_LOG", "1");
#else
            setenv("IMOQ_FALLBACK_LOG", "1", 1);
#endif
        }
        else if (a == "--interp") {
            // Read by the GS (gs.cpp's interpolated frames: the GPU renderer, presenting).
#ifdef _WIN32
            _putenv_s("IMOQ_INTERP", "1");
#else
            setenv("IMOQ_INTERP", "1", 1);
#endif
        }
        else if (a == "--no-widescreen") {
#ifdef _WIN32
            _putenv_s("IMOQ_WIDESCREEN", "0");
#else
            setenv("IMOQ_WIDESCREEN", "0", 1);
#endif
        }
        else if (a == "--widescreen") {
            // Read by the game's projection (PC_WidescreenScale) and the host.
#ifdef _WIN32
            _putenv_s("IMOQ_WIDESCREEN", "1");
#else
            setenv("IMOQ_WIDESCREEN", "1", 1);
#endif
        }
        else if (a == "--quick-start") {
            // Read by port/game/quickstart.cpp: an optional file number may follow.
            std::string file = "1";
            if (i + 1 < argc && argv[i + 1][0] >= '1' && argv[i + 1][0] <= '9') {
                file = argv[++i];
            }
#ifdef _WIN32
            _putenv_s("IMOQ_QUICK_START", file.c_str());
#else
            setenv("IMOQ_QUICK_START", file.c_str(), 1);
#endif
        }
        else if (a == "--looks") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.looks = v;
            if (args.looks != "on" && args.looks != "send" && args.looks != "receive" && args.looks != "off") {
                std::fprintf(stderr, "--looks takes on, send, receive or off\n");
                return false;
            }
        }
        else if (a == "--no-dynamic-timestep") {
#ifdef _WIN32
            _putenv_s("IMOQ_DYNAMIC_TIMESTEP", "0");
#else
            setenv("IMOQ_DYNAMIC_TIMESTEP", "0", 1);
#endif
        }
        else if (a == "--dump-all-textures") {
            args.dump_all_textures = (std::filesystem::u8path(ps2::exe_dir()) / "texture-dump").u8string();
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                args.dump_all_textures = argv[++i];
            }
        }
        else if (a == "--dump-textures") {
            // Read by port/ps2/tex_dump.cpp; an optional folder may follow.
            std::string dir = (std::filesystem::u8path(ps2::exe_dir()) / "texture-dump").u8string();
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                dir = argv[++i];
            }
#ifdef _WIN32
            _putenv_s("IMOQ_TEX_DUMP", dir.c_str());
#else
            setenv("IMOQ_TEX_DUMP", dir.c_str(), 1);
#endif
        }
        else if (a == "--looks-selftest") {
            args.looks_selftest = true;
        }
        else if (a == "--npc-look") {
            const char* in = value();
            const char* out = in ? value() : nullptr;
            if (!out) {
                return false;
            }
            args.npc_look_in = in;
            args.npc_look_out = out;
        }
        else if (a == "--loot-native") {
            // Read by the overlay and port/game/net_enemies.cpp.
#ifdef _WIN32
            _putenv_s("IMOQ_LOOT_NATIVE", "1");
#else
            setenv("IMOQ_LOOT_NATIVE", "1", 1);
#endif
        }
        else if (a == "--drain-anything") {
            set_env("IMOQ_DRAIN_ANY", "1");
        }
        else if (a == "--warp-to") {
            const char* v = value();
            if (!v) {
                return false;
            }
            // Read by port/game/debug_tools.cpp.
#ifdef _WIN32
            _putenv_s("IMOQ_WARP", v);
#else
            setenv("IMOQ_WARP", v, 1);
#endif
        }
        else if (a == "--story-to") {
            const char* v = value();
            if (!v) {
                return false;
            }
            // Read by port/game/debug_tools.cpp.
#ifdef _WIN32
            _putenv_s("IMOQ_STORY_TO", v);
#else
            setenv("IMOQ_STORY_TO", v, 1);
#endif
        }
        else if (a == "--debug-strong") {
            // Read by port/game/debug_tools.cpp.
#ifdef _WIN32
            _putenv_s("IMOQ_DEBUG_STRONG", "1");
#else
            setenv("IMOQ_DEBUG_STRONG", "1", 1);
#endif
        }
        else if (a == "--quick-start" || a == "--deterministic" || a == "--trace") {
            // Read by port/game/quickstart.cpp (an optional file number may follow), the runtime's
            // clock (ps2/clock.h) and port/game/verify.cpp.
            std::string v = "1";
            if (a == "--quick-start" && i + 1 < argc && argv[i + 1][0] >= '1' && argv[i + 1][0] <= '9') {
                v = argv[++i];
            }
            else if (a == "--trace") {
                const char* t = value();
                if (!t) {
                    return false;
                }
                v = t;
            }
            const char* name = a == "--quick-start" ? "IMOQ_QUICK_START" : a == "--deterministic" ? "IMOQ_DETERMINISTIC" : "IMOQ_TRACE";
#ifdef _WIN32
            _putenv_s(name, v.c_str());
#else
            setenv(name, v.c_str(), 1);
#endif
        }
        else if (a == "--test-hook" || a == "--debug-mode") {
            // Read below (pine::start) and by port/game/test_hook.cpp.
            std::string v = "1";
            if (a == "--test-hook") {
                v = "28011";
                if (i + 1 < argc && argv[i + 1][0] >= '1' && argv[i + 1][0] <= '9') {
                    v = argv[++i];
                }
            }
            const char* name = a == "--test-hook" ? "IMOQ_TEST_HOOK" : "IMOQ_DEBUG_MODE";
#ifdef _WIN32
            _putenv_s(name, v.c_str());
#else
            setenv(name, v.c_str(), 1);
#endif
        }
        else if (a == "--debug-auto-text") {
            // Read by port/game/debug_tools.cpp.
#ifdef _WIN32
            _putenv_s("IMOQ_AUTO_TEXT", "1");
#else
            setenv("IMOQ_AUTO_TEXT", "1", 1);
#endif
        }
        else if (a == "--debug-items") {
            set_env("IMOQ_DEBUG_ITEMS", "1");
        }
        else if (a == "--coop") {
            // Read by the host's input (port 2's pad) and the party AI hook (port/game/coop.cpp).
#ifdef _WIN32
            _putenv_s("IMOQ_COOP", "1");
#else
            setenv("IMOQ_COOP", "1", 1);
#endif
        }
        else if (a == "--hud-scale") {
            const char* v = value();
            if (!v) {
                return false;
            }
            // Read by port/game/hud_scale.cpp.
#ifdef _WIN32
            _putenv_s("IMOQ_HUD_SCALE", v);
#else
            setenv("IMOQ_HUD_SCALE", v, 1);
#endif
        }
        else if (a == "--fullscreen") {
            args.host.fullscreen = true;
        }
        else if (a == "--host") {
            args.online_on = true;
            args.online_host = true;
        }
        else if (a == "--join") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.online_on = true;
            args.online_host = false;
            std::string addr = v;
            size_t colon = addr.find("://") == std::string::npos ? addr.rfind(':') : std::string::npos; // (a ws:// URL, the browser's, as it is)
            if (colon != std::string::npos) {
                args.online.port = static_cast<uint16_t>(std::atoi(addr.c_str() + colon + 1));
                addr.resize(colon);
            }
            args.online.address = addr;
        }
        else if (a == "--port") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.online.port = static_cast<uint16_t>(std::atoi(v));
        }
        else if (a == "--name") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.online.name = v;
        }
        else if (a == "--lobby") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.online.lobby = v;
        }
        else if (a == "--slot") { // the character to play on a server that keeps several
            const char* v = value();
            if (!v) {
                return false;
            }
            set_env("IMOQ_SLOT", v);
        }
        else if (a == "--lobby-join") { // a session the lobby lists
            const char* v = value();
            if (!v) {
                return false;
            }
            args.online_on = true;
            args.online_host = false;
            args.online.lobby_session = static_cast<uint32_t>(std::strtoul(v, nullptr, 10));
            args.online.address = "the lobby's session";
        }
        else {
            return false;
        }
    }
    if (args.iso.empty()) {
        args.iso = "game.iso";
    }
    return true;
}

// A long job (unpacking, packing, importing) on a worker thread while this thread keeps the window
// responding and shows a status box: the title and what the job says it's doing (ps2::status_set).
// Closing the window meanwhile lets the job finish (its files stay whole) and then exits.
template <class F> int busy(const std::string& title, F work)
{
    std::atomic<bool> done { false };
    int result = 0;
    ps2::status_set("");
    std::thread worker([&] {
        ps2::HostAllocScope host_alloc;
        // A job's error (a folder that can't be written, a file that can't be read) is logged and the
        // job counts as failed: the caller says so (an exception leaving the thread would end the game).
        try {
            result = work();
        }
        catch (const std::exception& e) {
            ps2_log("[host] %s failed: %s", title.c_str(), e.what());
            result = -1;
        }
        catch (...) {
            ps2_log("[host] %s failed", title.c_str());
            result = -1;
        }
        done = true;
    });
    host::set_busy(title);
    bool closing = false;
    while (!done) {
        if (!host::pump_events() && !closing) {
            closing = true;
            host::set_busy(title + " (closing when this finishes)");
        }
        host::present_status();
        std::this_thread::sleep_for(std::chrono::milliseconds(33));
    }
    worker.join();
    host::set_busy("");
    ps2::status_set("");
    if (closing) {
        host::shutdown();
        std::fflush(nullptr);
        std::_Exit(0);
    }
    return result;
}

#ifdef IMOQ_HAVE_ASSETS
int dump_all_textures(const std::filesystem::path& dir)
{
    ps2::HostAllocScope host_alloc;
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    std::ofstream bindings(dir / "bindings.tsv");
    std::ofstream index(dir / "index.tsv");
    if (!bindings || !index) {
        ps2_log("[texdump] can't write to %s", dir.u8string().c_str());
        return 0;
    }
    std::set<std::string> pairs;
    size_t written = 0;
    auto collect = [&](const std::string& source, const std::vector<uint8_t>& data) {
        static constexpr uint8_t magic[] = { 1, 0, 0xcc, 0xcc };
        if (data.size() < sizeof magic || !std::equal(magic, magic + sizeof magic, data.begin())) {
            return;
        }
        try {
            for (const auto& texture : assets::ccs_textures(data, true)) {
                const auto key = gs::texdump::key(texture.bits, texture.w, texture.h, texture.indices.data());
                const auto palette = gs::texdump::Palette_Key(texture.palette.data(), texture.palette.size());
                const auto name = gs::texdump::Pair_Name(key, palette);
                const auto label = assets::Decode_CP932(texture.name);
                bindings << name << '\t' << source << '\t' << label << '\t' << assets::Decode_CP932(texture.palette_name) << '\n';
                if (pairs.insert(name).second) {
                    written += gs::texdump::write_now(dir / name, texture.w, texture.h, texture.indices, texture.palette);
                    index << name << '\t' << texture.w << 'x' << texture.h << "\tT" << texture.bits << '\t' << source << ' ' << label << '\n';
                }
            }
        }
        catch (const std::exception& exception) {
            ps2_log("[texdump] %s: %s", source.c_str(), exception.what());
        }
    };
    std::vector<std::string> paths;
    for (const auto& category : ps2::cdvd_list("\\DATA")) {
        if (category.dir) {
            for (const auto& file : ps2::cdvd_list(("\\DATA\\" + category.name).c_str())) {
                if (!file.dir) {
                    paths.push_back("DATA/" + category.name + "/" + file.name);
                }
            }
        }
    }
    for (const auto& path : ps2::cdvd_mod_paths("stream/setup/")) {
        paths.push_back(path);
    }
    for (size_t slot = 0; slot < paths.size(); ++slot) {
        const auto& path = paths[slot];
        ps2::status_progress("Reading", slot + 1, paths.size(), path);
        std::vector<uint8_t> data;
        if (!ps2::cdvd_read_file(path, &data)) {
            continue;
        }
        try {
            if (data.size() >= 18 && data[0] == 0x1f && data[1] == 0x8b) {
                data = assets::gunzip_bytes(data);
            }
            collect(path.substr(0, 5) == "DATA/" ? path.substr(5) : path, data);
        }
        catch (const std::exception& exception) {
            ps2_log("[texdump] %s: %s", path.c_str(), exception.what());
        }
    }
    ps2::status_set("Reading cutscenes");
    assets::Visit_Stream_Files(collect);
    ps2_log("[texdump] %zu texture and palette pairs, %zu written to %s", pairs.size(), written, dir.u8string().c_str());
    return static_cast<int>(pairs.size());
}
#endif


} // namespace

#if !IMOQ_TEST_SWITCHES
#ifdef _WIN32
#define IMOQ_ENVIRON _environ
#else
extern char** environ;
#define IMOQ_ENVIRON environ
#endif
// Clear testing switches after parsing command-line and config options.
void drop_test_switches()
{
    static const char* const kNames[] = { "IMOQ_DEBUG_STRONG", "IMOQ_DEBUG_MODE", "IMOQ_DEBUG_ITEMS", "IMOQ_DRAIN_ANY", "IMOQ_AUTO_TEXT",
        "IMOQ_WARP", "IMOQ_WARP_SPECIAL", "IMOQ_STORY_TO", "IMOQ_STORY_UNDO", "IMOQ_STORY_MAP", "IMOQ_STORY_FLAGSET", "IMOQ_AUTO_PARTY", "IMOQ_INPUT_REPLAY",
        "IMOQ_DEBUG_SAVE_AT", "IMOQ_DEBUG_SAVE_SLOT", "IMOQ_FAST" };
    std::vector<std::string> drop;
    for (char** e = IMOQ_ENVIRON; e && *e; e++) {
        std::string name(*e, std::strcspn(*e, "="));
        bool test = name.rfind("IMOQ_TEST_", 0) == 0;
        for (const char* n : kNames) {
            test = test || name == n;
        }
        if (test) {
            drop.push_back(name);
        }
    }
    for (const std::string& name : drop) {
#ifdef _WIN32
        _putenv_s(name.c_str(), "");
#else
        unsetenv(name.c_str());
#endif
        std::fprintf(stderr, "%s: a testing switch, not in this build (ignored)\n", name.c_str());
    }
}
#endif

int main(int argc, char** argv)
{
#ifdef IMOQ_ANDROID_APP
    host::android_start(&argc, argv);
#endif
#ifdef IMOQ_UI_MODS
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--ui-mods-selftest") == 0) { // (UI mods' sandbox and drawing calls, docs/ui-mods.md)
            return host::ui_mods::selftest() | (host::mod_updates::selftest() ? 1 : 0);
        }
    }
#endif
#ifndef _WIN32
    {
        // Open files up to the system's hard limit rather than its soft one (often 1024): the
        // Vulkan driver and the audio need file handles of their own beside the game's (#13).
        struct rlimit lim;
        if (getrlimit(RLIMIT_NOFILE, &lim) == 0 && lim.rlim_cur < lim.rlim_max) {
            lim.rlim_cur = lim.rlim_max;
            setrlimit(RLIMIT_NOFILE, &lim);
        }
    }
#endif
    Args args;
    {
        std::string config = "imoq.ini";
        std::vector<std::string> words;
        std::vector<std::string> given;
        std::string link;
        bool linked = false;
        for (int i = 1; i < argc; i++) {
            if (std::string(argv[i]) == "--folder" && i + 1 < argc) {
                std::error_code ec; // (first: imoq.ini is there)
                std::filesystem::current_path(std::filesystem::u8path(argv[++i]), ec);
                if (ec) {
                    std::fprintf(stderr, "--folder %s: %s\n", argv[i], ec.message().c_str());
                    return 2;
                }
            }
            else if (std::string(argv[i]) == "--config" && i + 1 < argc) {
                config = argv[++i];
            }
            else if (std::string(argv[i]) == "--link") {
                link = argv[i + 1] ? argv[i + 1] : "";
                linked = true;
                break; // (the last option: a web page chose what comes after it)
            }
            else {
                given.push_back(argv[i]);
            }
        }
        if (linked && host::mod_link::open(link)) {
            return 0; // (a running game has it)
        }
#ifdef _WIN32
        _putenv_s("IMOQ_CONFIG_PATH", config.c_str()); // the overlay saves options it changes there
#else
        setenv("IMOQ_CONFIG_PATH", config.c_str(), 1);
#endif
        words = load_config(config);
        words.insert(words.end(), given.begin(), given.end());
        std::vector<char*> all = { argv[0] };
        for (std::string& w : words) {
            all.push_back(&w[0]);
        }
        if (!parse(static_cast<int>(all.size()), all.data(), args)) {
            usage(argv[0]);
            return 2;
        }
    }
    // The lobby: the official one unless another is given, or none ("none", as The World's sign-in
    // keeps a cleared one). Not for a game started with --host: scripts and tests host that way, and
    // their games aren't for the public list (hosting from the sign-in is).
    if (args.online.lobby == "none" || args.online.lobby == "off") {
        args.online.lobby.clear();
    }
    else if (args.online.lobby.empty() && !args.online_host) {
        args.online.lobby = net::kPublicLobby;
    }
#if !IMOQ_TEST_SWITCHES
    drop_test_switches();
#endif
    std::string copy; // online: which window is which, with two copies on one desktop
    if (args.online_on) {
        std::string role = args.online_host ? "Host" : "Guest", name = args.online.name;
        copy = " - " + role + (name.empty() || name == role ? "" : " (" + name + ")"); // "Host (Host)" says it twice
        args.host.title += copy;
    }
    if (const char* hook = std::getenv("IMOQ_TEST_HOOK"); hook && *hook) {
        if (!pine::start(std::atoi(hook))) {
            std::fprintf(stderr, "the test hook can't listen on port %s\n", hook);
            return 1;
        }
#ifdef IMOQ_BUILD_GAME
        // The runner arms the hook before the game boots (a test boot from the logos on: armed at
        // the title, the title's opening stream would stay up over the new game)
        for (int i = 0; i < 3000 && !PC_TestHookArmed(); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
#endif
    }
    if (!args.gs_replay.empty()) {
        std::fflush(stdout);
        const char* prof = std::getenv("IMOQ_PROFILE");
        if (prof) {
            profile_start();
        }
        bool ok = gs::replay_capture(args.gs_replay.c_str());
        if (prof) {
            profile_stop(prof);
        }
        std::fflush(nullptr);
        std::_Exit(ok ? 0 : 1);
    }
    if (!args.import_saves.empty() || !args.export_saves.empty()) {
        return !args.import_saves.empty() ? ps2::import_saves(args.import_saves) : ps2::export_saves(args.export_saves);
    }
#ifdef IMOQ_ANDROID_APP
    args.host.fullscreen = true;
#endif
    if (!host::init(args.host)) {
        return 1;
    }
    ps2_log("[host] backend: %s", host::name());
    ps2::memory_init(); // (before any events are pumped: they reach the pads)
#ifdef IMOQ_HAVE_ASSETS
    if (!args.pack_src.empty()) { // (no disc)
        int n = busy("Packing the game data", [&] {
            int n = assets::pack_data_bin(args.pack_src, args.pack_out);
            ps2_log("[host] packed %d DATA.BIN entries into %s", n, args.pack_out.c_str());
            ps2::status_set("Packing the sound banks");
            if (int banks = assets::pack_sound(args.pack_src, args.pack_out)) {
                ps2_log("[host] packed %d sound banks into %s/DATA/SNDDATA.BIN", banks, args.pack_out.c_str());
            }
            return n;
        });
        host::shutdown();
        return n > 0 ? 0 : 1;
    }
    if (!args.unpack_text.empty()) { // (no disc: the tables are the game's own)
        int n = assets::unpack_text(std::filesystem::u8path(args.unpack_text));
        ps2_log("[host] unpacked %d text units", n);
        return n > 0 ? 0 : 1;
    }
    if (!args.unpack_ccs.empty()) { // (no disc)
        int ok = 1;
        try {
            std::ifstream f(std::filesystem::u8path(args.unpack_ccs[0]), std::ios::binary);
            std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (data.size() > 18 && data[0] == 0x1F && data[1] == 0x8B) {
                data = assets::gunzip_bytes(data);
            }
            assets::ccs_unpack(data, std::filesystem::u8path(args.unpack_ccs[1]));
            ps2_log("[host] unpacked %s into %s", args.unpack_ccs[0].c_str(), args.unpack_ccs[1].c_str());
            ok = 0;
        }
        catch (const std::exception& e) {
            ps2_log("[host] %s: %s", args.unpack_ccs[0].c_str(), e.what());
        }
        host::shutdown();
        return ok;
    }
    if (!args.swap.empty()) { // (no disc)
        int files = assets::make_swap_mod(std::filesystem::u8path(args.swap[0]), args.swap[1], std::filesystem::u8path(args.swap[2]));
        host::shutdown();
        return files > 0 ? 0 : 1;
    }
    if (!args.blender.empty()) { // (no disc)
        int failed_count = busy(args.blender_import ? "Importing Blender edits" : "Exporting for Blender", [&] {
            ps2::status_set("Finding the CCS folders in " + args.blender);
            std::filesystem::path root = std::filesystem::u8path(args.blender);
            std::vector<std::filesystem::path> folders;
            if (!args.blender_import && !std::filesystem::is_directory(root)) {
                // A file (or category) of the game data: unpacked from the base archive first.
                std::filesystem::path base = args.base.empty() ? std::filesystem::u8path(ps2::exe_dir()) / "base.zip" : std::filesystem::u8path(args.base);
                if (!ps2::cdvd_mount_archive(base)) {
                    ps2_log("[host] %s isn't a folder, and the game data (%s) isn't there to find it in", args.blender.c_str(), base.u8string().c_str());
                    return 1;
                }
                std::filesystem::path out = args.blender_out.empty() ? std::filesystem::u8path(ps2::exe_dir()) / "blender-export" : std::filesystem::u8path(args.blender_out);
                folders = assets::unpack_from_game_data(args.blender, out);
                if (folders.empty()) {
                    ps2_log("[host] nothing to export for %s", args.blender.c_str());
                    return 1;
                }
            }
            else if (std::filesystem::exists(root / "ccs.json")) {
                folders.push_back(root);
            }
            else {
                std::error_code ec;
                for (auto it = std::filesystem::recursive_directory_iterator(root, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                    if (it->path().filename() == "ccs.json" && (!args.blender_import || std::filesystem::is_directory(it->path().parent_path() / "blender"))) {
                        folders.push_back(it->path().parent_path());
                    }
                }
                std::sort(folders.begin(), folders.end());
            }
            std::atomic<size_t> next { 0 };
            std::atomic<int> meshes { 0 }, failed { 0 };
            auto work = [&] {
                ps2::HostAllocScope host_alloc;
                for (size_t i; (i = next++) < folders.size();) {
                    ps2::status_progress(args.blender_import ? "Importing" : "Exporting", i + 1, folders.size(), folders[i].parent_path().filename().u8string() + "/" + folders[i].filename().u8string());
                    try {
                        if (args.blender_import) {
                            for (const std::string& path : assets::gltf_import(folders[i])) {
                                ps2_log("[assets] %s: rebuilt from Blender", (folders[i] / std::filesystem::u8path(path)).u8string().c_str());
                                meshes++;
                            }
                        }
                        else {
                            meshes += assets::gltf_export(folders[i]);
                        }
                    }
                    catch (const std::exception& e) {
                        ps2_log("[assets] %s: %s", folders[i].u8string().c_str(), e.what());
                        failed++;
                    }
                }
            };
            std::vector<std::thread> threads;
            for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); t++) {
                threads.emplace_back(work);
            }
            for (std::thread& t : threads) {
                t.join();
            }
            if (args.blender_import) {
                ps2_log("[host] %zu CCS folders imported from Blender (%d files rewritten, %d failed)", folders.size(), meshes.load(), failed.load());
            }
            else {
                ps2_log("[host] %zu CCS folders exported for Blender (%d meshes, %d failed)", folders.size(), meshes.load(), failed.load());
            }
            return failed.load();
        });
        host::shutdown();
        return failed_count ? 1 : 0;
    }
#endif
    if (!args.extract_movies.empty()) {
        int r = busy("Extracting the movies", [&] { return ps2::cdvd_open(args.iso) ? ps2::movie::extract(args.extract_movies) : 1; });
        host::shutdown();
        return r;
    }
    if (std::getenv("IMOQ_VIF_SELFTEST")) {
        const int r = ps2::vif::unpack_selftest() ? 1 : 0;
        host::shutdown(); // (else the sound's thread outlives what it uses)
        return r;
    }
    if (args.assets.empty() && std::getenv("IMOQ_ASSETS")) {
        args.assets = std::getenv("IMOQ_ASSETS");
    }
    bool disc = false;
    std::string setup_error; // (why there's no game data, shown to the player)
    std::string data_id;     // (names the game data mounted: the base archive's or disc image's path, size and time)
    auto identify = [&](const std::filesystem::path& p) {
        std::error_code ec;
        data_id = p.u8string() + ":" + std::to_string(std::filesystem::file_size(p, ec)) + ":"
            + std::to_string(static_cast<long long>(std::filesystem::last_write_time(p, ec).time_since_epoch().count()));
    };
    std::filesystem::path base_path = args.base.empty() ? std::filesystem::u8path(ps2::exe_dir()) / "base.zip" : std::filesystem::u8path(args.base);
    {
        // Where the game's files are, for the desktop's Data page (port/host/config_file.h).
        std::error_code ec;
        const char* mc = std::getenv("IMOQ_MEMCARD");
        host::config::set_path("folder", ps2::exe_dir());
        host::config::set_path("base", std::filesystem::absolute(base_path, ec).u8string());
        host::config::set_path("iso", std::filesystem::absolute(std::filesystem::u8path(args.iso), ec).u8string());
        host::config::set_path("saves", std::filesystem::absolute(std::filesystem::u8path(mc && *mc ? mc : "memcard"), ec).u8string());
        host::config::set_path("mods", std::filesystem::absolute(args.mods.empty() ? std::filesystem::u8path(ps2::exe_dir()) / "mods" : std::filesystem::u8path(args.mods), ec).u8string());
    }
    bool tool_from_base = (!args.unpack.empty() || (!args.extract_data.empty() && !args.base.empty())) && std::filesystem::exists(base_path);
    if (args.from_iso || ((!args.unpack.empty() || !args.extract_data.empty()) && !tool_from_base)) {
        disc = ps2::cdvd_open(args.iso); // (the tools read the disc itself)
        identify(std::filesystem::u8path(args.iso));
    }
    else {
        // The game data comes from the base archive; the disc image is read once, to build it.
        std::filesystem::path base = base_path;
        bool stale_base = false; // (an older layout that couldn't be removed: never mounted)
        {
            // The desktop's "Rebuild the game data" (port/host/config_file.h): asked for in the last
            // run, done now, before the archive is opened, when the disc image is here to build it.
            std::error_code ec;
            std::filesystem::path marker = std::filesystem::u8path(base.u8string() + ".rebuild");
            if (std::filesystem::exists(marker, ec)) {
                if (std::filesystem::exists(std::filesystem::u8path(args.iso), ec)) {
                    std::filesystem::remove(base, ec);
                    ps2_log("[host] the game data is built again from %s, as asked", args.iso.c_str());
                }
                else {
                    ps2_log("[host] the game data isn't built again: %s isn't here", args.iso.c_str());
                }
                std::filesystem::remove(marker, ec);
            }
        }
#if defined(IMOQ_BUILD_GAME) && defined(IMOQ_HAVE_ASSETS)
        // One an older build wrote in another layout is built again. One built from Infection's
        // disc alone can't run this game at all: it goes even without the disc images here, and the
        // setup screen asks for them.
        if (std::filesystem::exists(base)) {
            int format = assets::base_format(base);
            if (format != assets::kBaseFormat) {
                std::error_code ec;
                ps2_log("[host] %s is in layout %d, this build's is %d: built again from the disc images", base.u8string().c_str(), format, assets::kBaseFormat);
                // Started by an update (port/host/updater.cpp), the old game may still have it open
                // for a moment (Windows won't remove an open file): waited for, up to 15 seconds.
                for (int tries = 0; !std::filesystem::remove(base, ec) && std::filesystem::exists(base) && tries < 150; tries++) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
                if (std::filesystem::exists(base)) {
                    // Never mounted: this game can't run it (it waits for files it lacks, for ever).
                    stale_base = true;
                    setup_error = "The game data (" + base.u8string() + ") was made by an older version and has to be built again, but it couldn't be removed"
                        + (ec ? " (" + ec.message() + ")" : std::string()) + ". Close any other copy of the game, or delete it, and start again.";
                    ps2_log("[host] %s", setup_error.c_str());
                }
            }
        }
#endif
        if (!std::filesystem::exists(base)) {
#if defined(IMOQ_BUILD_GAME) && defined(IMOQ_HAVE_ASSETS)
            // The four volumes' disc images: the archive is built from Quarantine's (the game's data),
            // with files from the other three (assets::collect_volumes). Any missing, or ones it
            // couldn't be built from: the setup screen asks for them (docs/desktop.md, milestone 4).
            static const char* const kVolumes[4] = { ".hack//INFECTION", ".hack//MUTATION", ".hack//OUTBREAK", ".hack//QUARANTINE" };
            if (args.isos.empty() && !args.iso.empty()) {
                args.isos.push_back(args.iso);
            }
            std::string why;
            bool asked = false;
            bool failed = false; // (the last build failed: the setup screen says why before another, not straight round again)
            for (;;) {
                const auto by_volume = assets::disc_set(args.isos);
                std::string missing;
                for (int v = 0; v < 4; v++) {
                    if (by_volume[v].empty()) {
                        missing += std::string(missing.empty() ? "" : ", ") + kVolumes[v];
                    }
                }
                if (failed || !missing.empty() || !ps2::cdvd_open(by_volume[3])) {
#ifdef IMOQ_ANDROID_APP
                    const bool say = missing.empty(); // (nothing is found by itself there: the rows say it)
#else
                    const bool say = true;
#endif
                    if (why.empty() && !asked && say) {
                        why = missing.empty() ? "Quarantine's disc image couldn't be opened." : "Missing discs from the same region: " + missing + ".";
                    }
                    std::vector<std::string> chosen = host::ask_disc_images(by_volume, why);
                    if (chosen.empty()) {
                        if (setup_error.empty()) { // (else: why the last build failed)
                            setup_error = "The first launch builds the game data from your disc images of the four volumes"
                                + std::string(missing.empty() ? "." : " (missing: " + missing + ").")
#ifndef IMOQ_ANDROID_APP
                                + "\n\nPass --iso PATH for each of them."
#endif
                                ;
                        }
                        break;
                    }
                    asked = true;
                    failed = false;
                    args.isos = chosen;
                    why.clear();
                    continue;
                }
                args.iso = by_volume[3];
                std::string volumes_why;
                {
                    // The folder has to take new files. (imoq.log isn't there either when it doesn't.)
                    const std::filesystem::path test = std::filesystem::u8path(base.u8string() + ".tmp");
                    std::FILE* f = ps2::open_file(test, "wb");
                    if (!f) {
                        std::error_code ec;
                        why = setup_error = "Aura can't write to its folder (" + std::filesystem::absolute(base, ec).parent_path().u8string()
                            + "). Move Aura to a folder of your own, such as one in Documents, or allow it in your virus scanner, and start it again.";
                        ps2_log("[host] %s", why.c_str());
                        failed = true;
                        continue;
                    }
                    std::fclose(f);
                    std::error_code ec;
                    std::filesystem::remove(test, ec);
                }
#ifndef __EMSCRIPTEN__ // (its file system gives a made-up 2 GB: the page asks the browser itself, port/web/boot.js)
                {
                    // Allow for the temporary Japanese cutscene banks built from US discs.
                    constexpr uint64_t kNeeded = 7'500'000'000;
                    std::error_code ec;
                    const std::filesystem::space_info space = std::filesystem::space(std::filesystem::absolute(base, ec).parent_path(), ec);
                    if (!ec && space.available < kNeeded) {
                        char text[160];
                        std::snprintf(text, sizeof text, "The game data needs 7.5 GB of free space while it's built, and there are %.1f GB. Free some, then try again.",
                            static_cast<double>(space.available) / 1e9);
                        why = setup_error = text;
                        ps2_log("[host] %s", text);
                        failed = true;
                        continue;
                    }
                }
#endif
                busy("Setting up the game data (first launch)", [&] {
                    std::filesystem::path tree = base.parent_path() / "base-build.tmp";
                    std::error_code ec;
                    std::filesystem::remove_all(tree, ec);
                    ps2::status_set("Unpacking DATA.BIN");
                    // (members only listed, not decoded, unless the round trip is asked for: S1)
                    bool roundtrip = assets::base_roundtrip();
                    int n = PC_AssetsUnpack(roundtrip ? tree.u8string().c_str() : "");
                    int b = roundtrip ? assets::unpack_sound(tree) : 1;
                    std::filesystem::create_directories(tree, ec);
                    std::vector<assets::BaseExtra> extras;
                    bool volumes = n > 0 && b > 0 && assets::collect_volumes(by_volume, tree, &extras, &volumes_why);
                    int files = volumes ? assets::write_base(tree, base, extras, &volumes_why) : 0;
                    if (!files && !volumes_why.empty()) {
                        ps2_log("[host] %s", volumes_why.c_str());
                    }
                    ps2::status_set("Removing the unpacked files");
                    std::filesystem::remove_all(tree, ec);
                    return files;
                });
                ps2::cdvd_close_iso();
                if (std::filesystem::exists(base)) {
                    std::error_code ec;
                    if (!ps2::is_content(args.iso)) { // (Android's picker: not a path)
                        host::config::set("iso", args.iso);
                        host::config::set_path("iso", std::filesystem::absolute(std::filesystem::u8path(args.iso), ec).u8string());
                    }
                    break;
                }
                setup_error = "The game data couldn't be built from the disc images into " + base.u8string() + ".\n\n" + (volumes_why.empty() ? "The log (imoq.log) says why." : volumes_why);
                why = volumes_why.empty() ? "The game data couldn't be built from these disc images (imoq.log says more)." : volumes_why;
                failed = true;
            }
#endif
        }
        disc = !stale_base && std::filesystem::exists(base) && ps2::cdvd_mount_archive(base);
        identify(base);
        if (!disc && setup_error.empty()) {
            setup_error = base.u8string() + " couldn't be read. Delete it to have it built again from the disc image.";
        }
    }
#ifdef IMOQ_HAVE_ASSETS
    // Mods (in their load order) over the game data, then the asset overlay (--assets) over them.
    std::filesystem::path mods_dir = args.mods.empty() ? std::filesystem::u8path(ps2::exe_dir()) / "mods" : std::filesystem::u8path(args.mods);
    if (!args.no_mods) {
        assets::mods_set_folder(mods_dir); // (the overlay's Mods window lists it)
#ifdef IMOQ_UI_MODS
        host::ui_mods::request_reload(); // Disc setup can draw before the mods folder is set.
#endif
    }
    bool have_mods = false;
    if (!args.no_mods && args.unpack.empty() && args.extract_data.empty()) {
        std::error_code ec;
        host::mod_apply_staged(mods_dir); // (the updates the player asked for, before any mod is read)
    }
    assets::ServerMods server_mods;
    if (args.unpack.empty() && args.extract_data.empty()) {
        // (a server's mods the player took, and the way back to it: this start's only)
        bool joins = false;
        host::server_mods::Playing playing = host::server_mods::take(mods_dir, &args.online, &joins);
        server_mods.folders = playing.folders;
        server_mods.names = playing.names;
        have_mods = !server_mods.folders.empty();
        if (joins) {
            args.online_on = true;
            args.online_host = false;
        }
    }
    if (!args.no_mods && args.unpack.empty() && args.extract_data.empty()) {
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(mods_dir, ec)) {
            std::string name = e.path().filename().u8string();
            have_mods |= !name.empty() && name[0] != '.' && name != "load_order.txt";
        }
    }
    ps2::cdvd_mark_base(); // (what's mounted so far is the base: shared looks are made from it)
#ifdef IMOQ_BUILD_GAME
    if (disc && !ps2::cdvd_iso_open() && !ps2::load_stream_tables()) {
        ps2_log("[assets] invalid or missing cutscene tables");
        host::shutdown();
        return 1;
    }
    const bool localize = disc && args.unpack.empty() && args.extract_data.empty();
    if (localize) {
        std::vector<std::string> paths = args.isos;
        if (!args.iso.empty()) {
            paths.push_back(args.iso);
        }
        std::error_code error;
        bool importing = false;
        if (std::filesystem::remove(std::filesystem::u8path(host::config::language_discs_marker()), error)) {
            const auto extra = host::ask_disc_images({}, "", true);
            importing = !extra.empty();
            paths.insert(paths.end(), extra.begin(), extra.end());
        }
        const int imported = busy("Reading game text and artwork", [&] {
            return assets::language_prepare(paths);
        });
        if (importing && imported <= 0) {
            host::show_error("Aura", "Some language files could not be imported. Check your discs and the languages folder. See imoq.log for details.");
        }
    }
#endif
    if (disc && !args.no_mods && args.unpack.empty() && args.extract_data.empty()) {
        busy("Loading the enhanced artwork", [&] { return host::artwork::mount(mods_dir); });
    }
    if (disc && (have_mods || !args.assets.empty())) {
        busy(have_mods ? "Loading mods" : "Loading your edited game files", [&] {
            assets::cache_open(have_mods ? mods_dir : std::filesystem::u8path(args.assets)); // (members packed by an earlier launch, unchanged since, are reused)
            int mods = have_mods ? assets::mods_mount(mods_dir, server_mods, !args.no_mods) : 0;
            if (!args.assets.empty()) {
                ps2::status_set("Reading " + args.assets);
                ps2::cdvd_overlay_open(args.assets);
                // (a whole tree, a developer's: not looked into for online, so it matches only
                // itself; a stock game's player can't join)
                assets::content_add_opaque("the --assets folder", std::filesystem::absolute(std::filesystem::u8path(args.assets)).u8string());
            }
            ps2::cdvd_overlay_prepare(); // (edited DATA.BIN members packed now, not as the game reads them)
            if (mods) {
                assets::mods_patch(args.assets.empty() ? std::filesystem::path() : std::filesystem::u8path(args.assets), data_id);
            }
            if (!args.assets.empty()) {
                ps2::status_set("Applying edited text and tables");
                assets::patch_text(args.assets); // (edited text and tables, before the game reads them)
                ps2::status_set("Looking for edited cutscenes");
                assets::patch_streams(args.assets); // (edited cutscene members: appended, their table entries moved)
                ps2::status_set("Looking for edited sound banks");
                assets::patch_sound(args.assets); // (edited sound banks: likewise)
            }
            assets::cache_sweep();
            return 0;
        });
    }
    imoq_mod_bodies_read(); // (the mods' new bodies, once they're mounted: port/assets/mod_bodies.cpp)
    imoq_mod_weapons_read(); // (and their new weapons)
    {
        assets::ContentId content = assets::content_id();
        auto join = [](const std::vector<std::string>& v) {
            std::string s;
            for (const std::string& n : v) {
                s += (s.empty() ? "" : ", ") + n;
            }
            return s.empty() ? std::string("none") : s;
        };
        ps2_log("[mods] online content %.12s: mods others must have: %s; looks only: %s", content.fingerprint.c_str(), join(content.shared_mods).c_str(),
            join(content.visual_mods).c_str());
    }
    if (!args.dump_all_textures.empty()) {
        int n = disc ? busy("Dumping every texture", [&] { return dump_all_textures(std::filesystem::u8path(args.dump_all_textures)); }) : 0;
        host::shutdown();
        return n > 0 ? 0 : 1;
    }
    if (!args.npc_look_in.empty()) {
        // (mmo-server gap 7) what the engine server's spawn_npc{ look = } offers: the body, then
        // the body look's recipe (net/looks.cpp set_npc_look); imoq_mmo serves it as it is
        int ok = 0;
        std::vector<uint8_t> bytes;
        std::error_code ec;
        if (std::filesystem::is_directory(std::filesystem::u8path(args.npc_look_in), ec)) {
            try { // (a mod's unpacked body, as mods keep them)
                bytes = assets::ccs_pack(std::filesystem::u8path(args.npc_look_in));
            }
            catch (const std::exception& e) {
                std::printf("can't pack %s: %s\n", args.npc_look_in.c_str(), e.what());
            }
        }
        else {
            std::ifstream in(std::filesystem::u8path(args.npc_look_in), std::ios::binary);
            bytes.assign(std::istreambuf_iterator<char>(in), {});
        }
        std::string why, whys;
        for (int body = 0; disc && !bytes.empty() && body < 18 && !ok; body++) {
            assets::looks::Item item;
            if (assets::looks::body_look(body, bytes, &item, &why)) {
                std::vector<uint8_t> blob(1, static_cast<uint8_t>(body));
                blob.insert(blob.end(), item.blob.begin(), item.blob.end());
                std::ofstream out(std::filesystem::u8path(args.npc_look_out), std::ios::binary);
                out.write(reinterpret_cast<const char*>(blob.data()), static_cast<std::streamsize>(blob.size()));
                ok = out.good() ? 1 : 0;
                std::printf("%s: body %d, %s (%zu bytes)%s\n", args.npc_look_out.c_str(), body, item.what.c_str(), blob.size(), ok ? "" : ": couldn't write it");
            }
            else if (whys.find(why) == std::string::npos) {
                whys += (whys.empty() ? "" : "; ") + why;
            }
        }
        if (!ok && !bytes.empty()) {
            std::printf("%s fits no body: %s\n", args.npc_look_in.c_str(), whys.c_str());
        }
        else if (bytes.empty()) {
            std::printf("can't read %s\n", args.npc_look_in.c_str());
        }
        host::shutdown();
        return ok ? 0 : 1;
    }
    if (args.looks_selftest) {
        int failures = disc ? assets::looks::selftest() : 1;
        host::shutdown();
        return failures ? 1 : 0;
    }
#endif
#ifdef IMOQ_BUILD_GAME
    if (disc && !args.unpack.empty()) {
        int n = busy("Unpacking the game data", [&] {
            int n = PC_AssetsUnpack(args.unpack.c_str());
            ps2_log("[host] unpacked %d DATA.BIN entries into %s", n, args.unpack.c_str());
#ifdef IMOQ_HAVE_ASSETS
            int b = assets::unpack_sound(args.unpack);
            ps2_log("[host] unpacked %d sound banks", b);
            int v = assets::unpack_voice(args.unpack);
            ps2_log("[host] unpacked %d voice banks", v);
            int t = assets::unpack_text(args.unpack);
            ps2_log("[host] unpacked %d text units", t);
            int r = assets::unpack_disc_rest(args.unpack);
            ps2_log(ps2::cdvd_iso_open() ? "[host] wrote %d pass-through files and the image layout" : "[host] wrote %d pass-through files", r);
            if (!std::getenv("IMOQ_UNPACK_NO_STREAM")) {
                int s = assets::unpack_stream(args.unpack);
                ps2_log("[host] unpacked %d STREAM members", s);
            }
            // (what each file was, so the overlay tells edits by any change, not only a newer time)
            if (!assets::tree_snapshot_write(std::filesystem::u8path(args.unpack))) {
                ps2_log("[host] the tree's snapshot (.unpacked) couldn't be written: edits are told by their times");
            }
#endif
            return n;
        });
        host::shutdown();
        return n > 0 ? 0 : 1;
    }
    if (disc && !args.extract_data.empty()) {
        int n = busy("Extracting DATA.BIN", [&] { return PC_AssetsUnpack(args.extract_data.c_str(), true); });
        ps2_log("[host] wrote %d DATA.BIN entries to %s", n, args.extract_data.c_str());
        host::shutdown();
        return n > 0 ? 0 : 1;
    }
#endif
    if (!disc) {
#ifdef IMOQ_BUILD_GAME
        if (setup_error.empty()) {
            setup_error = "The disc image wasn't found at " + args.iso + ". Pass --iso PATH or set IMOQ_ISO.";
        }
        ps2_log("[host] %s", setup_error.c_str());
        host::show_error("Aura", setup_error);
        host::shutdown();
        return 1;
#endif
    }
#ifdef IMOQ_BUILD_GAME
    else if (!ps2::load_executable_assets()) {
        host::shutdown();
        return 1;
    }
    else if (disc) {
        const int fonts = assets::patch_fonts(args.assets.empty() ? std::filesystem::path() : std::filesystem::u8path(args.assets));
        render::Load_Fonts(fonts != 0);
        if (localize) {
            assets::language_start(args.language, PC_RefreshLanguage);
        }
    }
#endif
    host::set_title(port::window_title(ps2::cdvd_boot_file()) + copy); // "Aura - " and the game on the disc

    if (args.online.name.empty()) {
        args.online.name = "Player";
    }
    args.online.build = IMOQ_ONLINE_BUILD; // (port/net/online_build.h)
#ifdef IMOQ_HAVE_ASSETS
    {
        // The game data players in a session must share: the base and the mods' shared files
        // (assets/content.cpp; looks, sound and wording may differ).
        assets::ContentId content = assets::content_id();
        args.online.content = content.fingerprint;
        for (const std::string& m : content.shared_mods) {
            args.online.content_mods += (args.online.content_mods.empty() ? "" : ", ") + m;
        }
    }
#endif
    online::looks::set_mode(args.looks == "on" || args.looks == "send", args.looks == "on" || args.looks == "receive");
    online::set_defaults(args.online); // the Online window hosts and joins with these
    if (const char* t = std::getenv("IMOQ_TEST_LOBBY"); t && *t && !args.online.lobby.empty()) {
        // Test aid: list the lobby's sessions at start (=join: and join the first that takes this
        // game: a browser joins by a session's WebSocket address), for the lobby without its window.
        std::vector<net::LobbySession> v;
        std::string err;
        if (!net::lobby_list(args.online.lobby, args.online.build, &v, &err)) {
            ps2_log("[test] lobby %s: %s", args.online.lobby.c_str(), err.c_str());
        }
        for (const net::LobbySession& ls : v) {
            ps2_log("[test] lobby session %u: %s (%d/%d) content %08x mods '%s' ws '%s'%s", ls.id, ls.name.c_str(), ls.players, ls.max,
                ls.content, ls.mods.c_str(), ls.ws.c_str(), ls.official ? " official server" : ls.server ? " server" : " player's game");
        }
        ps2_log("[test] lobby listed %zu session(s)", v.size());
        if (std::strcmp(t, "join") == 0 && !args.online_on) {
            for (const net::LobbySession& ls : v) {
#ifdef __EMSCRIPTEN__
                if (ls.ws.empty()) {
                    continue;
                }
#endif
                if (online::join_lobby_session(ls)) {
                    break;
                }
            }
        }
    }
    host::own_server_data(args.assets.empty() ? std::string() : std::filesystem::absolute(std::filesystem::u8path(args.assets)).u8string(),
        args.from_iso ? std::filesystem::absolute(std::filesystem::u8path(args.iso)).u8string() : std::string());
    if (args.online_on) {
        args.online_host ? online::host_session() : online::start(args.online);
    }
    ps2::sound_rpc_init();
    // The game (or the self test) gives its entry point and hooks in one call (game_hooks.h).
    static imoq_game_hooks game = {};
    game.version = IMOQ_GAME_HOOKS_VERSION;
    imoq_game_register(&game);
    imoq_set_game(&game);
    const bool automated = args.frames >= 0 || ps2::deterministic() || std::getenv("IMOQ_INPUT");
    host::discord::start(automated); // (the player's status on Discord)
    host::mod_updates::start(automated); // (mods' own update checks)
    host::mod_link::start(automated, host::to_front); // (the website's Add to Aura)
    ps2_log("[host] game: %s", game.name ? game.name : "?");
    if (!ps2::deterministic()) {
        ps2::kernel_boot(game.game_main);
    }

#ifdef _WIN32
    // Windows sleeps in ~15.6 ms ticks by default, which would stretch 16.7 ms fields and
    // slow the game (its clock is the vblank count). Ask for 1 ms scheduling.
    timeBeginPeriod(1);
    ps2::host_tune_process();
#endif
    // NTSC field rate.
    const auto frame_time = std::chrono::nanoseconds(1000000000LL * 1001 / 60000);
    auto next = std::chrono::steady_clock::now();
    std::vector<uint32_t> pixels;
    long frame = 0;
    // IMOQ_WATCHDOG=N (Linux): when the host loop or the game (its buffer swaps) makes no progress
    // for N seconds, logs every host thread's stack (through the crash handler's SIGUSR2) and the
    // EE threads' states.
    static std::atomic<long> watched_frame { 0 };
    if (const char* wd = std::getenv("IMOQ_WATCHDOG")) {
        int secs = std::max(1, std::atoi(wd));
        std::thread([secs] {
            long last = -1, last_swaps = -1;
            for (;;) {
                std::this_thread::sleep_for(std::chrono::seconds(secs));
                long now = watched_frame.load(), swaps = gSwapCount.load();
                if (now != last && swaps != last_swaps) {
                    last = now;
                    last_swaps = swaps;
                    continue;
                }
                std::fprintf(stderr, "[host] watchdog: no progress for %d s at frame %ld (%s; game swaps %ld)\n", secs, now,
                    now == last ? "the host loop" : "the game", swaps);
                last = now;
                last_swaps = swaps;
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
                if (DIR* d = opendir("/proc/self/task")) {
                    while (dirent* e = readdir(d)) {
                        long tid = std::atol(e->d_name);
                        if (tid > 0) {
                            syscall(SYS_tgkill, getpid(), tid, SIGUSR2);
                            usleep(50000);
                        }
                    }
                    closedir(d);
                }
#endif
                ps2::kernel_dump();
                std::fflush(nullptr);
                std::_Exit(3);
            }
        }).detach();
    }
    const char* profile_path = std::getenv("IMOQ_PROFILE");
    long profile_from = std::getenv("IMOQ_PROFILE_FROM") ? std::atol(std::getenv("IMOQ_PROFILE_FROM")) : 0;
    long profile_frames = std::getenv("IMOQ_PROFILE_FRAMES") ? std::atol(std::getenv("IMOQ_PROFILE_FRAMES")) : 600;
    // IMOQ_PROFILE_SCHED=1: during the profile window, sample which EE thread holds the
    // EE every 0.2 ms of wall time (-1: all threads waiting).
    std::atomic<bool> sched_on { false };
    std::atomic<bool> sched_quit { false };
    std::thread sched_thread;
    long sched_hist[260] = {};
    if (std::getenv("IMOQ_PROFILE_SCHED")) {
        sched_thread = std::thread([&] {
            while (!sched_quit) {
                if (sched_on) {
                    int r = ps2::kernel_running_thread();
                    sched_hist[(r < -1 || r > 255) ? 257 : r + 1]++;
                }
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
        });
    }
    // IMOQ_INPUT="frame:button[+button],...": scripted presses on pad 1, each held for 6
    // frames (automated runs; buttons as in tools/pcsx2.ps1).
    struct ScriptPress {
        long frame;
        uint16_t buttons;
        uint8_t sticks = 0; // bits: rs up/down/left/right, ls up/down/left/right
        int pointer = 0; // 1: the mouse moves to (px, py) over the picture, 2: clicks there, 3: right-clicks, 4/5: wheel up/down
        float px = 0.0f, py = 0.0f;
        float qx = 0.0f, qy = 0.0f; // (uidrag: where the drag ends)
        std::string language;
        std::string text; // uitype=HEX.HEX...: letters (code points) typed into the overlay's windows
        std::string key; // key=NAME: a key (as SDL names it), down now and up two frames on (host::test_key)
    };
    std::vector<ScriptPress> script;
    if (const char* in = std::getenv("IMOQ_INPUT")) {
        static const std::pair<const char*, uint16_t> kNames[] = { { "select", ps2::PAD_SELECT }, { "l3", ps2::PAD_L3 }, { "r3", ps2::PAD_R3 },
            { "start", ps2::PAD_START }, { "up", ps2::PAD_UP }, { "right", ps2::PAD_RIGHT }, { "down", ps2::PAD_DOWN }, { "left", ps2::PAD_LEFT },
            { "l2", ps2::PAD_L2 }, { "r2", ps2::PAD_R2 }, { "l1", ps2::PAD_L1 }, { "r1", ps2::PAD_R1 }, { "triangle", ps2::PAD_TRIANGLE },
            { "circle", ps2::PAD_CIRCLE }, { "cross", ps2::PAD_CROSS }, { "square", ps2::PAD_SQUARE } };
        std::string spec = in;
        size_t pos = 0;
        while (pos < spec.size()) {
            size_t end = spec.find(',', pos);
            std::string item = spec.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
            pos = end == std::string::npos ? spec.size() : end + 1;
            size_t colon = item.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            ScriptPress sp { std::atol(item.c_str()), 0 };
            std::string names = item.substr(colon + 1);
            size_t b = 0;
            while (b <= names.size()) {
                size_t plus = names.find('+', b);
                std::string name = names.substr(b, plus == std::string::npos ? std::string::npos : plus - b);
                for (const auto& [n, bit] : kNames) {
                    if (name == n) {
                        sp.buttons |= bit;
                    }
                }
                // Stick directions (full tilt): rs_up, rs_down, rs_left, rs_right, ls_...
                static const char* kSticks[] = { "rs_up", "rs_down", "rs_left", "rs_right", "ls_up", "ls_down", "ls_left", "ls_right" };
                for (int k = 0; k < 8; k++) {
                    if (name == kSticks[k]) {
                        sp.sticks |= static_cast<uint8_t>(1 << k);
                    }
                }
                // The mouse over the game's screens: mouse=x/y moves it there, click=x/y clicks
                // there (fractions of the picture, port/include/pc_input.h).
                if (name == "back") { // (and back: the right button; wheelup, wheeldown: a notch)
                    sp.pointer = 3;
                }
                if (name == "wheelup" || name == "wheeldown") {
                    sp.pointer = name == "wheelup" ? 4 : 5;
                }
                if (name == "release") { // (the left button up: ends a drag that click= began)
                    sp.pointer = 6;
                }
                if (name.rfind("look=", 0) == 0 && std::sscanf(name.c_str() + 5, "%f/%f", &sp.px, &sp.py) == 2) {
                    sp.pointer = 9; // (look=yaw/pitch: the mouse camera turns by that much each frame of the press, as a right-button drag)
                }
                if (name.rfind("camzoom=", 0) == 0 && std::sscanf(name.c_str() + 8, "%f", &sp.px) == 1) {
                    sp.pointer = 10; // (camzoom=N: N notches of the wheel to the mouse camera, negative nearer)
                }
                if (name.rfind("lang=", 0) == 0) {
                    sp.language = name.substr(5);
                }
                if (name.rfind("key=", 0) == 0) { // (key=P, key=F7: the keyboard, through SDL's events as the player's)
                    sp.key = name.substr(4);
                }
                if (name.rfind("uitype=", 0) == 0) { // (uitype=4F.68.2665: letters by code point, as typed into the overlay's windows)
                    for (const char* at = name.c_str() + 7; *at;) {
                        char* end;
                        const unsigned long code = std::strtoul(at, &end, 16);
                        const int more = code < 0x80 ? 0 : code < 0x800 ? 1 : code < 0x10000 ? 2 : 3;
                        sp.text += static_cast<char>(more ? (0xFF00 >> (more + 1) & 0xFF) | code >> 6 * more : code);
                        for (int k = more - 1; k >= 0; k--) {
                            sp.text += static_cast<char>(0x80 | (code >> 6 * k & 0x3F));
                        }
                        at = *end == '.' ? end + 1 : "";
                    }
                }
                if (name.rfind("uiclick=", 0) == 0 && std::sscanf(name.c_str() + 8, "%f/%f", &sp.px, &sp.py) == 2) {
                    sp.pointer = 7; // (uiclick=x/y: a click of the window's mouse there, for UI mods' windows; fractions of the picture)
                }
                if (name.rfind("uidrag=", 0) == 0 && std::sscanf(name.c_str() + 7, "%f/%f/%f/%f", &sp.px, &sp.py, &sp.qx, &sp.qy) == 4) {
                    sp.pointer = 8; // (uidrag=x0/y0/x1/y1: pressed, moved over 20 frames, let go)
                }
                for (int k = 0; k < 2; k++) {
                    const char* pre = k ? "click=" : "mouse=";
                    if (name.rfind(pre, 0) == 0 && std::sscanf(name.c_str() + 6, "%f/%f", &sp.px, &sp.py) == 2) {
                        sp.pointer = k + 1;
                    }
                }
                if (plus == std::string::npos) {
                    break;
                }
                b = plus + 1;
            }
            script.push_back(sp);
        }
    }
    while (host::pump_events() && !ps2::kernel_exited()) {
        if (!script.empty()) {
            ps2::PadState pad;
            pad.connected = true;
            // IMOQ_INPUT_SWAPS=1 times presses in game frames (buffer swaps) instead, held
            // for 3: game logic advances per game frame, so a route keyed this way stays in
            // step however fast the port runs. IMOQ_INPUT_LOG=1 prints each press's swap.
            static const bool by_swaps = std::getenv("IMOQ_INPUT_SWAPS") != nullptr;
            static const bool log_presses = std::getenv("IMOQ_INPUT_LOG") != nullptr;
            long clock = by_swaps ? gSwapCount.load() : frame;
            long hold = by_swaps ? 3 : 6;
            for (const ScriptPress& sp : script) {
                if (clock >= sp.frame && clock < sp.frame + hold) {
                    pad.buttons |= sp.buttons;
                    auto axis = [&](uint8_t& v, int neg, int pos) {
                        if (sp.sticks & (1 << neg)) {
                            v = 0x00;
                        }
                        if (sp.sticks & (1 << pos)) {
                            v = 0xff;
                        }
                    };
                    axis(pad.ry, 0, 1);
                    axis(pad.rx, 2, 3);
                    axis(pad.ly, 4, 5);
                    axis(pad.lx, 6, 7);
                }
#ifdef IMOQ_HAVE_ASSETS
                if (!sp.language.empty() && clock == sp.frame) {
                    assets::language_request(sp.language);
                }
#endif
                if (!sp.key.empty() && (clock == sp.frame || clock == sp.frame + 2)) {
                    host::test_key(sp.key.c_str(), clock == sp.frame);
                }
                if (!sp.text.empty() && clock == sp.frame) {
                    host::test_text(sp.text);
                }
                if (sp.pointer == 7) { // (uiclick: the window's mouse, for the overlay's ImGui: down now, up two frames on)
                    if (clock == sp.frame) {
                        host::test_mouse(sp.px, sp.py, true);
                    }
                    else if (clock == sp.frame + 2) {
                        host::test_mouse(sp.px, sp.py, false);
                    }
                }
                else if (sp.pointer == 8 && clock >= sp.frame && clock <= sp.frame + 24) { // (ImGui ignores the repeated "down")
                    float t = std::min(1.0f, static_cast<float>(clock - sp.frame) / 20.0f);
                    host::test_mouse(sp.px + (sp.qx - sp.px) * t, sp.py + (sp.qy - sp.py) * t, clock < sp.frame + 24);
                }
                else if (sp.pointer == 3 && clock == sp.frame) {
                    ps2::pointer::back();
                }
                else if (sp.pointer == 6 && clock == sp.frame) {
                    ps2::pointer::release();
                }
                else if (sp.pointer == 9 && clock >= sp.frame && clock < sp.frame + hold) { // (in the press's frames)
                    ps2::mouse_add(sp.px, sp.py, 0.0f);
                }
                else if (sp.pointer == 10) {
                    if (clock == sp.frame) {
                        ps2::mouse_add(0.0f, 0.0f, sp.px * 120.0f); // (input.cpp: kZoomPerNotch)
                    }
                }
                else if (sp.pointer >= 4 && clock == sp.frame) {
                    ps2::pointer::wheel(sp.pointer == 4 ? -1 : 1);
                }
                else if (sp.pointer && clock == sp.frame) {
                    ps2::pointer::move(sp.px, sp.py);
                    if (sp.pointer == 2) {
                        ps2::pointer::click(sp.px, sp.py);
                    }
                }
                if (log_presses && !by_swaps && frame == sp.frame) {
                    std::fprintf(stderr, "[input] press at host frame %ld = swap %d\n", frame, gSwapCount.load());
                }
            }
            pad.buttons = host::test_pad(pad.buttons); // (the windows that take the pad, as input.cpp's)
            ps2::pad_set_state(0, pad);
        }
        // IMOQ_PROFILE_SWAPS=1: IMOQ_PROFILE_FROM is a game frame (buffer swap) instead.
        {
            static const bool by_swaps = std::getenv("IMOQ_PROFILE_SWAPS") != nullptr;
            static bool armed = false;
            static const long from_swap = profile_from;
            if (by_swaps && !armed) {
                if (gSwapCount.load() >= from_swap) {
                    armed = true;
                    profile_from = frame;
                }
                else if (profile_from <= frame) {
                    profile_from = frame + 1; // not yet
                }
            }
        }
        if (frame == profile_from) {
            sched_on = true;
        }
        if (frame == profile_from + profile_frames && sched_on) {
            sched_on = false;
            for (int i = 0; i < 258; i++) {
                if (sched_hist[i]) {
                    std::fprintf(stderr, "[sched] thread %d: %ld samples\n", i - 1, sched_hist[i]);
                }
            }
        }
        // IMOQ_PROFILE_WALL=path: wall-clock stacks of the EE main thread over the window.
        if (const char* wall = std::getenv("IMOQ_PROFILE_WALL")) {
#ifndef _WIN32
            unsigned long handle;
            // IMOQ_PROFILE_WALL_DMA=1 samples the DMA thread instead of the EE main thread.
            bool got = std::getenv("IMOQ_PROFILE_WALL_DMA") ? ps2::dma_host_thread(&handle) : ps2::kernel_host_thread(1, &handle);
            if (frame == profile_from && got) {
                std::fprintf(stderr, "[host] wall profile from frame %ld\n", frame);
                profile_wall_start(handle);
            }
#endif
            if (frame == profile_from + profile_frames) {
                std::fprintf(stderr, "[host] wall profile written at frame %ld\n", frame);
                profile_wall_stop(wall);
            }
        }
        if (profile_path && frame == profile_from) {
            profile_start();
        }
        if (profile_path && frame == profile_from + profile_frames) {
            profile_stop(profile_path);
        }
        // IMOQ_BENCH_FROM=N IMOQ_BENCH_FRAMES=M: wall time, game frames and stalls over a
        // window of host frames (performance comparisons on a scripted route).
        {
            static const long bench_from = std::getenv("IMOQ_BENCH_FROM") ? std::atol(std::getenv("IMOQ_BENCH_FROM")) : -1;
            static const long bench_frames = std::getenv("IMOQ_BENCH_FRAMES") ? std::atol(std::getenv("IMOQ_BENCH_FRAMES")) : 600;
            static std::chrono::steady_clock::time_point b_t0, b_last;
            static int b_swaps0;
            static double b_wait0, b_worst, b_dma0;
            static long b_late;
            // IMOQ_BENCH_SWAPS=1: the window is in game frames (buffer swaps) instead.
            static const bool bench_swaps = std::getenv("IMOQ_BENCH_SWAPS") != nullptr;
            static long b_frame0 = -1;
            if (bench_swaps && bench_from >= 0) {
                auto t = std::chrono::steady_clock::now();
                if (b_frame0 < 0 && gSwapCount.load() >= bench_from) {
                    b_frame0 = frame;
                    b_dma0 = ps2::dma_wait_ms();
                    b_t0 = b_last = t;
                    b_swaps0 = gSwapCount.load();
                    b_wait0 = gs::raster_wait_ms();
                    b_worst = 0;
                    b_late = 0;
                }
                else if (b_frame0 >= 0 && b_swaps0 >= 0) {
                    double ms = std::chrono::duration<double, std::milli>(t - b_last).count();
                    b_last = t;
                    b_worst = ms > b_worst ? ms : b_worst;
                    b_late += ms > 20.0;
                    if (gSwapCount.load() >= bench_from + bench_frames) {
                        double secs = std::chrono::duration<double>(t - b_t0).count();
                        std::fprintf(stderr,
                            "[bench] swaps %d-%d: %.2f s, %ld host frames (%.1f fps), %.1f game fps, %ld frames over 20 ms, worst %.1f ms, %.0f ms waiting for the rasterizer, game waited %.1f ms per frame for the DMA thread\n",
                            b_swaps0, gSwapCount.load(), secs, frame - b_frame0, (frame - b_frame0) / secs, (gSwapCount.load() - b_swaps0) / secs, b_late, b_worst,
                            gs::raster_wait_ms() - b_wait0, (ps2::dma_wait_ms() - b_dma0) / (gSwapCount.load() - b_swaps0));
                        b_swaps0 = -1; // done
                        ps2::dma_dump_waits();
                        if (std::getenv("IMOQ_BENCH_EXIT")) {
                            args.frames = frame + 1; // end the run here (with the usual report and dumps)
                        }
                    }
                }
            }
            else if (bench_from >= 0 && frame >= bench_from && frame <= bench_from + bench_frames) {
                auto t = std::chrono::steady_clock::now();
                if (frame == bench_from) {
                    b_t0 = b_last = t;
                    b_swaps0 = gSwapCount.load();
                    b_wait0 = gs::raster_wait_ms();
                    b_worst = 0;
                    b_late = 0;
                }
                else {
                    double ms = std::chrono::duration<double, std::milli>(t - b_last).count();
                    b_last = t;
                    b_worst = ms > b_worst ? ms : b_worst;
                    b_late += ms > 20.0;
                }
                if (frame == bench_from + bench_frames) {
                    double secs = std::chrono::duration<double>(t - b_t0).count();
                    std::fprintf(stderr,
                        "[bench] frames %ld-%ld: %.2f s, %.1f host fps, %.1f game fps, %ld frames over 20 ms, worst %.1f ms, %.0f ms waiting for the rasterizer\n",
                        bench_from, frame, secs, bench_frames / secs, (gSwapCount.load() - b_swaps0) / secs, b_late, b_worst, gs::raster_wait_ms() - b_wait0);
                }
            }
        }
        gHostFrame = frame;
        int syncv_before = ps2::syncv_count();
        if (ps2::deterministic()) { // at the safe point (below): the display, the clock, then timers and the vblank
            if (!host::present_deterministic()) {
                int dw = 0, dh = 0;
                if (gs::read_display(pixels, dw, dh, std::chrono::steady_clock::time_point::max())) { // nothing draws now
                    host::present(pixels.data(), dw, dh);
                }
            }
            ps2::clock_advance_field();
        }
        ps2::vblank(ps2::deterministic());
        // Post the first field before the game can draw into it.
        if (ps2::deterministic() && frame == 0) {
            ps2::kernel_boot(game.game_main);
        }
        int w = 0;
        int h = 0;
        // The displayed frame waits for the rasterizer only until the next vblank is due: a
        // heavy frame is shown a field late instead of slowing the game's vblank clock.
        // (Frame dumps for automated checks always wait.)
        static const bool exact_frames = (std::getenv("IMOQ_DUMP_FRAME") != nullptr && !std::getenv("IMOQ_DUMP_LIVE")) || ps2::deterministic();
        // A rasterizer that is always behind (a slow CPU, such as a handheld's) would miss every
        // deadline and never show the game: after 3 fields with nothing shown, wait for a picture.
        static int unshown_fields = 0;
        auto display_deadline = (exact_frames || unshown_fields >= 3)
            ? std::chrono::steady_clock::time_point::max() : next + frame_time - std::chrono::milliseconds(2);
        static long late_presents = 0;
        static std::vector<uint32_t> movie_pixels;
        if (ps2::deterministic()) {
            // (read at the safe point, before this field's vblank: above, ahead of it)
        }
        else if (ps2::movie::frame(&movie_pixels, &w, &h)) {
            host::present(movie_pixels.data(), w, h); // (the port's movie player: its picture in place of the game's)
            unshown_fields = 0;
        }
        else if (host::present_display()) {
            // (the GPU renderer's frame, from its texture: no pixels read)
            unshown_fields = 0;
        }
        else if (gs::read_display(pixels, w, h, display_deadline)) {
            host::present(pixels.data(), w, h);
            unshown_fields = 0;
        }
        else {
            unshown_fields++;
            if (std::chrono::steady_clock::now() >= display_deadline) {
                late_presents++;
            }
        }
        // IMOQ_SCENE_REPORT_AT=N: the scene, as the overlay's report gives it, logged at host frame N
        // (scripted runs; port/game/scene_report.cpp).
        static const long scene_report_at = [] {
            const char* e = std::getenv("IMOQ_SCENE_REPORT_AT");
            return e ? std::atol(e) : -1L;
        }();
        if (frame == scene_report_at) {
            static char scene[6144];
            imoq_scene_report(scene, sizeof scene);
            ps2_log("[report]\n%s", scene);
        }
        // Frame pacing statistics, printed with --frames.
        static auto start_time = std::chrono::steady_clock::now();
        static auto last_time = start_time;
        static double worst_ms = 0;
        static long late = 0;
        {
            auto t = std::chrono::steady_clock::now();
            double ms = std::chrono::duration<double, std::milli>(t - last_time).count();
            last_time = t;
            if (frame > 0) {
                worst_ms = ms > worst_ms ? ms : worst_ms;
                late += ms > 20.0;
            }
        }
        // IMOQ_PERF_LOG=1: the overlay's counters once a second (ms per second of wall time).
        static const bool perf_log = std::getenv("IMOQ_PERF_LOG") != nullptr;
        if (perf_log) {
            static auto t0 = std::chrono::steady_clock::now();
            static uint64_t last[12];
            auto t = std::chrono::steady_clock::now();
            double dt = std::chrono::duration<double>(t - t0).count();
            if (dt >= 1.0) {
                auto& pc = ps2::perf::counters();
                uint64_t now[12] = { pc.game_frames.load(), pc.ee_dma_wait_ns.load(), pc.ee_vsync_wait_ns.load(), pc.dma_busy_ns.load(), pc.dma_raster_wait_ns.load(),
                    pc.vu1_ns.load(), pc.raster_busy_ns.load(), pc.prims.load(), pc.gif_ticks.load(), pc.parse_busy_ns.load(), pc.parse_full_ns.load(), pc.pgs_ns.load() };
                auto per = [&](int i) { return (now[i] - last[i]) / dt; };
                static long late_last = 0;
                std::fprintf(stderr, "[perf] %ld late displays; ", late_presents - late_last);
                late_last = late_presents;
                std::fprintf(stderr, "[perf] frame %ld swap %d: %.1f game fps; game waits DMA %.0f ms, vsync %.0f ms; DMA busy %.0f ms (raster wait %.0f, VU1 %.0f, GS packets %.0f); raster busy %.0f ms/thread; %.0f prims\n",
                    frame, gSwapCount.load(), per(0), per(1) / 1e6, per(2) / 1e6, per(3) / 1e6, per(4) / 1e6, per(5) / 1e6, per(8) * ps2::perf::tsc_ns() / 1e6,
                    per(6) / 1e6 / std::max(1, pc.raster_threads.load()), per(7));
                std::fprintf(stderr, "[perf]   GS parse thread busy %.0f ms (paraLLEl-GS %.0f); DMA thread waited for its queue %.0f ms\n", per(9) / 1e6, per(11) / 1e6, per(10) / 1e6);
                std::memcpy(last, now, sizeof(now));
                t0 = t;
            }
        }
        // IMOQ_MEM_LOG=1 (Linux): resident memory and the host heap every 30 s (leak hunting).
#ifdef __linux__
        static const bool mem_log = std::getenv("IMOQ_MEM_LOG") != nullptr;
        if (mem_log && frame % 1800 == 0) {
#ifdef __ANDROID__
            auto mi = mallinfo(); // (as wide there as mallinfo2)
#else
            struct mallinfo2 mi = mallinfo2();
#endif
            long rss_kb = 0;
            if (std::FILE* st = std::fopen("/proc/self/status", "r")) {
                char line[256];
                while (std::fgets(line, sizeof(line), st)) {
                    if (std::sscanf(line, "VmRSS: %ld", &rss_kb) == 1) {
                        break;
                    }
                }
                std::fclose(st);
            }
            std::fprintf(stderr, "[mem] frame %ld swap %d: rss %ld MB, heap in use %zu MB (arena %zu MB, mmapped %zu MB)\n", frame, gSwapCount.load(), rss_kb / 1024,
                (mi.uordblks + mi.hblkhd) >> 20, mi.arena >> 20, mi.hblkhd >> 20);
            imoq_heap_track_dump();
        }
#endif
        ++frame;
        {
            static const long dump_after = std::getenv("IMOQ_INTERP_DUMP_AFTER") ? std::atol(std::getenv("IMOQ_INTERP_DUMP_AFTER")) : -1;
            static bool dumping = false;
            static const long exit_at = std::getenv("IMOQ_EXIT_AT_SWAP") ? std::atol(std::getenv("IMOQ_EXIT_AT_SWAP")) : -1; // (tools: end at a game frame)
            if (exit_at >= 0 && gSwapCount.load() >= exit_at && (args.frames < 0 || args.frames > frame + 1)) {
                args.frames = frame + 1;
            }
            if (!dumping && dump_after >= 0 && gSwapCount.load() >= dump_after) { // (a game frame: buffer swaps)
                dumping = true;
                gs::gpu::set_interp_dump(true); // (tools/interp_studio.py: the settled stretch only)
            }
        }
        watched_frame = frame;
        if (ps2::deterministic()) {
            // Finish the last field before reporting or exiting.
            if (!ps2::wait_for_frame_end(syncv_before, std::chrono::steady_clock::now() + std::chrono::seconds(2))) {
                static int forced;
                if (forced++ < 10) {
                    std::fprintf(stderr, "[host] deterministic: the game neither waited nor idled for 2 s at frame %ld: a field anyway\n", frame);
                }
                if (forced == 1 && std::getenv("IMOQ_DETERMINISTIC_DUMP")) { // what the game was doing
                    ps2::kernel_dump();
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
                    if (DIR* d = opendir("/proc/self/task")) {
                        while (dirent* e = readdir(d)) {
                            long tid = std::atol(e->d_name);
                            if (tid > 0) {
                                syscall(SYS_tgkill, getpid(), tid, SIGUSR2);
                                usleep(50000);
                            }
                        }
                        closedir(d);
                    }
#endif
                }
            }
        }
        if (args.frames >= 0 && frame >= args.frames) {
            double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time).count();
            std::fprintf(stderr, "[host] game swapped buffers %d times, waited for vblank %d times (%.0f ms)\n", gSwapCount.load(), ps2::syncv_count(), ps2::syncv_wait_ms());
            std::fprintf(stderr, "[host] %ld frames in %.2f s (%.2f fps), %ld frames over 20 ms, worst %.1f ms\n", frame, secs, frame / secs, late, worst_ms);
            ps2::kernel_dump();
            gs::dump_stats();
            ps2::vif::dump_stats();
            ps2::dma_dump_waits();
            break;
        }
        if (ps2::deterministic()) {
            next = std::chrono::steady_clock::now();
            continue;
        }
        if (ps2::timestep_dynamic_enabled()) {
            // Dynamic timestep: the next vblank once the game has finished this frame, no sooner than the frame-rate cap.
            const double sim_fps = ps2::timestep_sim_fps();
            auto wait_limit = std::chrono::steady_clock::now()
                + (sim_fps > 0.0 ? std::chrono::seconds(2) : std::chrono::milliseconds(33));
            ps2::wait_for_frame_end(syncv_before, wait_limit);
            // A held picture (a seamless room change, render::hold_picture): nobody sees the game's
            // frames meanwhile, so the next comes as soon as the game has finished this one.
            if (sim_fps > 0.0 || render::picture_held()) {
                next = std::chrono::steady_clock::now();
                continue;
            }
            host::RenderSettings rs = host::settings::get();
            double cap_hz = 1.0 / ps2::kMinDtSec;
            if (rs.fps_cap != host::kMonitorRefreshFps) {
                cap_hz = std::min(cap_hz, static_cast<double>(rs.fps_cap));
            }
            if (rs.vsync || rs.fps_cap == host::kMonitorRefreshFps) {
                cap_hz = std::min(cap_hz, static_cast<double>(host::display_hz()));
            }
            next = std::max(next + std::chrono::nanoseconds(static_cast<int64_t>(1e9 / cap_hz)), std::chrono::steady_clock::now());
            {
                auto rem = next - std::chrono::steady_clock::now();
                constexpr auto kSpinMargin = std::chrono::microseconds(250);
                if (rem > kSpinMargin) {
#ifdef _WIN32
                    static HANDLE s_hi_timer = []() -> HANDLE {
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
                        constexpr DWORD CREATE_WAITABLE_TIMER_HIGH_RESOLUTION = 0x00000002;
#endif
                        HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
                        return h ? h : CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
                    }();
                    if (s_hi_timer) {
                        LARGE_INTEGER due;
                        due.QuadPart = -std::chrono::duration_cast<std::chrono::nanoseconds>(rem - kSpinMargin).count() / 100;
                        if (due.QuadPart < 0 && SetWaitableTimer(s_hi_timer, &due, 0, nullptr, nullptr, FALSE)) {
                            WaitForSingleObject(s_hi_timer, INFINITE);
                        }
                    } else {
                        std::this_thread::sleep_until(next - kSpinMargin);
                    }
#else
                    std::this_thread::sleep_until(next - kSpinMargin);
#endif
                }
                while (std::chrono::steady_clock::now() < next) {
                    std::this_thread::yield();
                }
            }
            continue;
        }
        next += frame_time;
        auto now = std::chrono::steady_clock::now();
        if (next < now) {
            next = now; // fell behind; don't try to catch up
        }
        static const bool fast = [] { // IMOQ_FAST=1 (testing): fields as fast as the game takes them
            const char* e = std::getenv("IMOQ_FAST");
            return e && *e && *e != '0';
        }();
        if (fast) { // the next field as soon as the game waits for it (its clock is the field count)
            int calls = ps2::syncv_count();
            auto until = now + std::chrono::milliseconds(20);
            while (ps2::syncv_count() == calls && std::chrono::steady_clock::now() < until) {
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
            next = std::chrono::steady_clock::now();
            continue;
        }
        if (render::picture_held()) { // (as with a dynamic timestep above: unseen frames come unpaced)
            ps2::wait_for_frame_end(syncv_before, now + std::chrono::milliseconds(33));
            next = std::chrono::steady_clock::now();
            continue;
        }
        host::present_until(next); // (a faster display presented again meanwhile: --interp)
    }
    sched_quit = true;
    if (sched_thread.joinable()) {
        sched_thread.join();
    }
#ifdef _WIN32
    timeEndPeriod(1);
#endif
    int code = ps2::kernel_exited() ? ps2::kernel_exit_code() : 0;
    online::stop(); // tells the others
    host::shutdown();
    gs::texdump::Finish();
    log_file_closed(host::config::restart_requested() ? "starting again" : ps2::kernel_exited() ? "the game ended" : "Quit, the window or the system");
#ifndef __EMSCRIPTEN__
    if (host::config::restart_requested()) {
        log_file_release();
        restart_self(argc, argv); // (the desktop's Restart now: options read at startup apply)
    }
#endif
    // EE threads may still be parked inside the scheduler; leave without unwinding them.
    std::fflush(nullptr);
#ifdef __EMSCRIPTEN__
    // (Node: _Exit's proc_exit runs on the main thread, but the process stays while the pthreads'
    // workers do, so the main thread ends it outright; a browser's tab just stops)
    // (a browser: Aura Settings' Restart now, done by the page, which keeps the saves and starts a
    //  new runtime with the same choices: port/web/index.html)
    MAIN_THREAD_ASYNC_EM_ASM({
        if (typeof process === 'object' && process.exit) {
            process.exit($0);
        } else if ($1) {
            postMessage({ restart: true });
        }
    }, code, host::config::restart_requested() ? 1 : 0);
    for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
#endif
    std::_Exit(code);
}
