// Host entry point: sets up the platform, boots the EE main thread, then runs
// the display loop (one vblank, one present per NTSC field).
#include "host/host.h"
#include "games.h"
#include "profile.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <timeapi.h>
#endif
#include "ps2/kernel.h"
#include "ps2/clock.h"
#include "ps2/vif.h"

extern "C" int g_swap_count;  // port/ps2/libgraph.cpp
#ifdef __linux__
extern "C" void imoq_heap_track_dump(); // port/ps2/heap_track.cpp
#endif
extern "C" int g_syncv_calls; // port/ps2/libgraph.cpp
extern "C" long g_host_frame;  // port/ps2/libgraph.cpp
extern "C" double g_syncv_ms;
#include "ps2/iop.h"
#include "ps2/ps2.h"
#include "ps2/perf.h"
#include "ps2/movie.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#endif
#include "ps2/ps2_log.h"

#include <algorithm>
#include <chrono>
#include <utility>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <thread>
#ifndef _WIN32
#include <dirent.h>
#include <malloc.h>
#include <signal.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
#include <cstring>
#include <string>
#include <thread>
#include <vector>

// The game's main() (IMOQ_Decomp/src/system/main.cpp, renamed by the build),
// or the built-in self test when the game isn't compiled in.
#include "ps2/game_hooks.h"

namespace {

#ifdef IMOQ_BUILD_GAME
extern "C" int PC_ExtractData(const char* dir); // game/src/source/filelib.cpp
extern "C" int PC_AssetsUnpack(const char* dir);
#endif

struct Args {
    std::string iso;
    long frames = -1; // stop after N frames (automated runs)
    std::string gs_replay; // render a GS capture and exit
    std::string assets;       // the asset overlay's folder (--assets, IMOQ_ASSETS)
    std::string extract_data; // write DATA.BIN's entries there and exit (--extract-data)
    std::string unpack; // the game data as the decomp's asset tools unpack it (--unpack)
    std::string pack_src, pack_out; // an unpacked tree packed for the asset overlay (--pack SRC OUT)
    std::string import_saves, export_saves; // move the saves in or out and exit
    std::string extract_movies; // write the disc's movies there and exit (--extract-movies)
    host::Options host;
};

void usage(const char* exe)
{
    std::fprintf(stderr,
        "usage: %s [--iso PATH] [--frames N] [--scale N] [--fullscreen] [--gs-backend NAME] [--ss N] [--gpu-scale N]\n"
        "  --iso PATH     disc image (default: $IMOQ_ISO, then game.iso)\n"
        "  --frames N     exit after N frames\n"
        "  --gs-replay F  render a GS capture (IMOQ_GS_CAPTURE) and exit\n"
        "  --gs-backend NAME  parallel (default: paraLLEl-GS on Vulkan), builtin, or gpu (the SDL_GPU\n"
        "                 renderer in progress, docs/modernization.md) ($IMOQ_GS_BACKEND)\n"
        "  --ss N         paraLLEl-GS super-sampling: 1, 2, 4, 8 or 16 ($IMOQ_PGS_SS)\n"
        "  --gpu-scale N  the GPU renderer (--gs-backend gpu) at N times the PS2's resolution, 1 to 4 ($IMOQ_GPU_SCALE)\n"
        "  --assets DIR   files read in place of the disc's: DIR/DATA/<section>/<name> an entry of\n"
        "                 DATA.BIN (town, field, pc, ...), DIR/STREAM/STR1.BIN a whole file ($IMOQ_ASSETS)\n"
        "  --extract-data DIR  write every DATA.BIN entry to DIR/DATA/<section>/<name> and exit\n"
        "  --unpack DIR        the game data as editable files (the decomp's tools/assets layout: DIR/DATA/DATA.BIN/...) and exit\n"
        "  --pack SRC OUT      an unpacked tree packed for the asset overlay (OUT/DATA/<category>/<name>; use --assets OUT) and exit\n"
        "  --extract-movies DIR write the disc's movies to DIR/PSS/<NAME>.mkv, as they are, and exit\n"
        "                      (with --assets DIR they play from there; replace them with any MKV/WebM/MP4)\n"
        "  --import-saves FILE copy the game's saves from a PCSX2 memory card (.ps2), a .psu or a\n"
        "                      folder into memcard/ (the saves there are kept in memcard-backup/) and exit\n"
        "  --export-saves FILE write the game's saves as a .psu (PCSX2's memory card manager imports it) and exit\n"
        "  --interp       with --gs-backend gpu: frames the game draws at 30 fps shown at 60, a frame\n"
        "                 between each two drawn by interpolation, a field later ($IMOQ_INTERP)\n"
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
        "  --quick-start [N] debugging: skip the title and desktop, load memory card file N (1)\n"
        "                    and log straight into The World ($IMOQ_QUICK_START)\n"
        "  --deterministic  a run that goes the same every time: a virtual clock, fields when the\n"
        "                   game is ready for them, no movies (docs/modernization.md; $IMOQ_DETERMINISTIC)\n"
        "  --trace F      the game's state each frame, to F (tools/verify.py; $IMOQ_TRACE)\n"
        "  --record-input F  record pad 1 per game frame to F ($IMOQ_INPUT_RECORD)\n"
        "  --replay-input F  play pad 1 back from such a file ($IMOQ_INPUT_REPLAY)\n",
        exe);
}

bool parse(int argc, char** argv, Args& args)
{
    if (const char* env = std::getenv("IMOQ_ISO")) {
        args.iso = env;
    }
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if (a == "--iso") {
            const char* v = value();
            if (!v) {
                return false;
            }
            args.iso = v;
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
        else if (a == "--gs-backend" || a == "--ss" || a == "--gpu-scale" || a == "--record-input" || a == "--replay-input") {
            const char* v = value();
            if (!v) {
                return false;
            }
            // Read where they apply (gs::pgs::init, libpad.cpp).
            const char* name = a == "--ss"      ? "IMOQ_PGS_SS"
                : a == "--gpu-scale"            ? "IMOQ_GPU_SCALE"
                : a == "--gs-backend"           ? "IMOQ_GS_BACKEND"
                : a == "--record-input"         ? "IMOQ_INPUT_RECORD"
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
        else if (a == "--interp") {
            // Read by the GS (gs.cpp's interpolated frames: the GPU renderer, presenting).
#ifdef _WIN32
            _putenv_s("IMOQ_INTERP", "1");
#else
            setenv("IMOQ_INTERP", "1", 1);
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
        else if (a == "--debug-auto-text") {
            // Read by port/game/debug_tools.cpp.
#ifdef _WIN32
            _putenv_s("IMOQ_AUTO_TEXT", "1");
#else
            setenv("IMOQ_AUTO_TEXT", "1", 1);
#endif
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
        else {
            return false;
        }
    }
    if (args.iso.empty()) {
        args.iso = "game.iso";
    }
    return true;
}

} // namespace

int main(int argc, char** argv)
{
#ifdef _WIN32
    {
        // Interrupt handlers and startup code of the game run on this thread too; their
        // locals must be 32-bit addressable (see port/ps2/memory.h).
        volatile char probe = 0;
        if (reinterpret_cast<uintptr_t>(&probe) >= 0x80000000u) {
            std::fprintf(stderr, "[host] main thread stack at %p is above 2 GiB\n", const_cast<const char*>(&probe));
            return 1;
        }
    }
#endif
    Args args;
    if (!parse(argc, argv, args)) {
        usage(argv[0]);
        return 2;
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
#ifdef IMOQ_HAVE_ASSETS
    if (!args.pack_src.empty()) { // (no disc, no window)
        int n = assets::pack_data_bin(args.pack_src, args.pack_out);
        ps2_log("[host] packed %d DATA.BIN entries into %s", n, args.pack_out.c_str());
        if (int banks = assets::pack_sound(args.pack_src, args.pack_out)) {
            ps2_log("[host] packed %d sound banks into %s/DATA/SNDDATA.BIN", banks, args.pack_out.c_str());
        }
        return n > 0 ? 0 : 1;
    }
#endif
    if (!args.extract_movies.empty()) { // (before the host: no window for it)
        return ps2::cdvd_open(args.iso) ? ps2::movie::extract(args.extract_movies) : 1;
    }
    if (!host::init(args.host)) {
        return 1;
    }
    ps2_log("[host] backend: %s", host::name());
    ps2::memory_init();
    if (std::getenv("IMOQ_VIF_SELFTEST")) {
        return ps2::vif::unpack_selftest() ? 1 : 0;
    }
    if (args.assets.empty() && std::getenv("IMOQ_ASSETS")) {
        args.assets = std::getenv("IMOQ_ASSETS");
    }
    bool disc = ps2::cdvd_open(args.iso);
    if (disc && !args.assets.empty()) {
        ps2::cdvd_overlay_open(args.assets);
#ifdef IMOQ_HAVE_ASSETS
        assets::patch_text(args.assets); // (edited text and tables, before the game reads them)
        assets::patch_streams(args.assets); // (edited cutscene members: appended, their table entries moved)
        assets::patch_sound(args.assets); // (edited sound banks: likewise)
#endif
    }
#ifdef IMOQ_BUILD_GAME
    if (disc && !args.unpack.empty()) {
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
        ps2_log("[host] wrote %d pass-through files and the image layout", r);
        if (!std::getenv("IMOQ_UNPACK_NO_STREAM")) {
            int s = assets::unpack_stream(args.unpack);
            ps2_log("[host] unpacked %d STREAM members", s);
        }
#endif
        host::shutdown();
        return n > 0 ? 0 : 1;
    }
    if (disc && !args.extract_data.empty()) {
        int n = PC_ExtractData(args.extract_data.c_str());
        ps2_log("[host] wrote %d DATA.BIN entries to %s", n, args.extract_data.c_str());
        host::shutdown();
        return n > 0 ? 0 : 1;
    }
#endif
    if (!disc) {
#ifdef IMOQ_BUILD_GAME
        ps2_log("[host] the game needs your disc image: pass --iso or set IMOQ_ISO");
        host::shutdown();
        return 1;
#endif
    }
#ifdef IMOQ_BUILD_GAME
    else if (!ps2::load_executable_assets()) {
        host::shutdown();
        return 1;
    }
#endif
    host::set_title(port::game_name(ps2::cdvd_boot_file())); // the game on the disc

    ps2::sound_rpc_init();
    // The game (or the self test) gives its entry point and hooks in one call (game_hooks.h).
    static imoq_game_hooks game = {};
    game.version = IMOQ_GAME_HOOKS_VERSION;
    imoq_game_register(&game);
    imoq_set_game(&game);
    ps2_log("[host] game: %s", game.name ? game.name : "?");
    ps2::kernel_boot(game.game_main);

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
                long now = watched_frame.load(), swaps = *(volatile int*)&g_swap_count;
                if (now != last && swaps != last_swaps) {
                    last = now;
                    last_swaps = swaps;
                    continue;
                }
                std::fprintf(stderr, "[host] watchdog: no progress for %d s at frame %ld (%s; game swaps %ld)\n", secs, now,
                    now == last ? "the host loop" : "the game", swaps);
                last = now;
                last_swaps = swaps;
#ifndef _WIN32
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
            long clock = by_swaps ? g_swap_count : frame;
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
                if (log_presses && !by_swaps && frame == sp.frame) {
                    std::fprintf(stderr, "[input] press at host frame %ld = swap %d\n", frame, g_swap_count);
                }
            }
            ps2::pad_set_state(0, pad);
        }
        // IMOQ_PROFILE_SWAPS=1: IMOQ_PROFILE_FROM is a game frame (buffer swap) instead.
        {
            static const bool by_swaps = std::getenv("IMOQ_PROFILE_SWAPS") != nullptr;
            static bool armed = false;
            static const long from_swap = profile_from;
            if (by_swaps && !armed) {
                if (g_swap_count >= from_swap) {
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
                if (b_frame0 < 0 && g_swap_count >= bench_from) {
                    b_frame0 = frame;
                    b_dma0 = ps2::dma_wait_ms();
                    b_t0 = b_last = t;
                    b_swaps0 = g_swap_count;
                    b_wait0 = gs::raster_wait_ms();
                    b_worst = 0;
                    b_late = 0;
                }
                else if (b_frame0 >= 0 && b_swaps0 >= 0) {
                    double ms = std::chrono::duration<double, std::milli>(t - b_last).count();
                    b_last = t;
                    b_worst = ms > b_worst ? ms : b_worst;
                    b_late += ms > 20.0;
                    if (g_swap_count >= bench_from + bench_frames) {
                        double secs = std::chrono::duration<double>(t - b_t0).count();
                        std::fprintf(stderr,
                            "[bench] swaps %d-%d: %.2f s, %ld host frames (%.1f fps), %.1f game fps, %ld frames over 20 ms, worst %.1f ms, %.0f ms waiting for the rasterizer, game waited %.1f ms per frame for the DMA thread\n",
                            b_swaps0, g_swap_count, secs, frame - b_frame0, (frame - b_frame0) / secs, (g_swap_count - b_swaps0) / secs, b_late, b_worst,
                            gs::raster_wait_ms() - b_wait0, (ps2::dma_wait_ms() - b_dma0) / (g_swap_count - b_swaps0));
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
                    b_swaps0 = g_swap_count;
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
                        bench_from, frame, secs, bench_frames / secs, (g_swap_count - b_swaps0) / secs, b_late, b_worst, gs::raster_wait_ms() - b_wait0);
                }
            }
        }
        g_host_frame = frame;
        int syncv_before = *(volatile int*)&g_syncv_calls;
        if (ps2::deterministic()) { // at the safe point (below): the display, the clock, then timers and the vblank
            int dw = 0, dh = 0;
            if (gs::read_display(pixels, dw, dh, std::chrono::steady_clock::time_point::max())) { // nothing draws now
                host::present(pixels.data(), dw, dh);
            }
            ps2::clock_advance_field();
        }
        ps2::vblank(ps2::deterministic()); // (deterministic: timers due on the advanced clock readied ahead of the handlers)
        int w = 0;
        int h = 0;
        // The displayed frame waits for the rasterizer only until the next vblank is due: a
        // heavy frame is shown a field late instead of slowing the game's vblank clock.
        // (Frame dumps for automated checks always wait.)
        static const bool exact_frames = (std::getenv("IMOQ_DUMP_FRAME") != nullptr && !std::getenv("IMOQ_DUMP_LIVE")) || ps2::deterministic();
        auto display_deadline = exact_frames ? std::chrono::steady_clock::time_point::max() : next + frame_time - std::chrono::milliseconds(2);
        static long late_presents = 0;
        static std::vector<uint32_t> movie_pixels;
        if (ps2::deterministic()) {
            // (read at the safe point, before this field's vblank: above, ahead of it)
        }
        else if (ps2::movie::frame(&movie_pixels, &w, &h)) {
            host::present(movie_pixels.data(), w, h); // (the port's movie player: its picture in place of the game's)
        }
        else if (host::present_display()) {
            // (the GPU renderer's frame, from its texture: no pixels read)
        }
        else if (gs::read_display(pixels, w, h, display_deadline)) {
            host::present(pixels.data(), w, h);
        }
        else if (std::chrono::steady_clock::now() >= display_deadline) {
            late_presents++;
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
                    frame, g_swap_count, per(0), per(1) / 1e6, per(2) / 1e6, per(3) / 1e6, per(4) / 1e6, per(5) / 1e6, per(8) * ps2::perf::tsc_ns() / 1e6,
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
            struct mallinfo2 mi = mallinfo2();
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
            std::fprintf(stderr, "[mem] frame %ld swap %d: rss %ld MB, heap in use %zu MB (arena %zu MB, mmapped %zu MB)\n", frame, g_swap_count, rss_kb / 1024,
                (mi.uordblks + mi.hblkhd) >> 20, mi.arena >> 20, mi.hblkhd >> 20);
            imoq_heap_track_dump();
        }
#endif
        ++frame;
        watched_frame = frame;
        if (args.frames >= 0 && frame >= args.frames) {
            double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time).count();
            std::fprintf(stderr, "[host] game swapped buffers %d times, waited for vblank %d times (%.0f ms)\n", g_swap_count, g_syncv_calls, g_syncv_ms);
            std::fprintf(stderr, "[host] %ld frames in %.2f s (%.2f fps), %ld frames over 20 ms, worst %.1f ms\n", frame, secs, frame / secs, late, worst_ms);
            ps2::kernel_dump();
            gs::dump_stats();
            ps2::vif::dump_stats();
            ps2::dma_dump_waits();
            break;
        }
        if (ps2::deterministic()) {
            // IMOQ_DETERMINISTIC=1 (docs/modernization.md, milestone 0): the next field once the game
            // has done this one's work (it waits for a vblank again, or every EE thread waits), on
            // a virtual clock, so a run goes the same however fast the machine is.
            auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            for (;;) {
                bool waits = ps2::game_waits_for_vblank();
                if ((waits && *(volatile int*)&g_syncv_calls != syncv_before) || (!waits && ps2::kernel_idle())) {
                    break;
                }
                if (std::chrono::steady_clock::now() > give_up) {
                    static int forced;
                    if (forced++ < 10) {
                        std::fprintf(stderr, "[host] deterministic: the game neither waited nor idled for 2 s at frame %ld: a field anyway\n", frame);
                    }
                    if (forced == 1 && std::getenv("IMOQ_DETERMINISTIC_DUMP")) { // what the game was doing
                        ps2::kernel_dump();
#ifndef _WIN32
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
                    break;
                }
                std::this_thread::sleep_for(std::chrono::microseconds(50));
            }
            next = std::chrono::steady_clock::now();
            continue;
        }
        next += frame_time;
        auto now = std::chrono::steady_clock::now();
        if (next < now) {
            next = now; // fell behind; don't try to catch up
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
    host::shutdown();
    // EE threads may still be parked inside the scheduler; leave without unwinding them.
    std::fflush(nullptr);
    std::_Exit(code);
}
