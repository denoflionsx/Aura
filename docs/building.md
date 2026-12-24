# Building Aura

Use Clang with C++20 support, CMake 3.24+, Ninja, Git and Python 3.11+. The preset commands below run from the repository root.
Each preset puts its output in `build/<preset>`. To use a directory you created yourself, run
`cmake --preset linux -S .. -B . -DIMOQ_BUILD_GAME=ON` from `build/`, then `cmake --build .`.

```sh
git submodule update --init
cmake --preset linux -DIMOQ_BUILD_GAME=ON
cmake --build --preset linux
build/linux/imoq
```

Edit `game/` directly. `game/units.txt` lists the translation units.
`IMOQ_Decomp` tracks the `IMOQ` branch's four-volume Super-ROM at `7f30b0d2`. It supplies the reference code, localization tools and release notices. Merge later upstream code changes into `game/` and update the submodule to match.

## Native builds

| Target | Preset | Requirements |
| --- | --- | --- |
| Linux on the build machine | `linux` | Clang, SDL display and audio dependencies |
| Linux ARM64 | `linux-arm64` | Native AArch64 or the ARM64 sysroot below |
| Windows x64 | `windows-clang` | Clang, Visual Studio C++ tools and Windows SDK |
| Windows on Arm (WoA64) | `windows-clang-arm64` | Same, with the MSVC ARM64 libraries |
| Android | none | [Aura on Android](android.md) |

Use `-DIMOQ_BUILD_GAME=ON` for the game. Without it, desktop presets build the runtime tests.
On Linux install X11 or Wayland development packages and at least one audio backend
(e.g. `libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libpulse-dev`).
Use a headless preset on a machine without a display.

On Windows, run from a Visual Studio developer shell. Put LLVM on PATH or pass `-DLLVM_ROOT=...`.
Use `windows-clang-vs` or `-DIMOQ_CLANG_VARIANT=vs` to select the Clang bundled with Visual Studio.

```powershell
cmake --preset windows-clang-arm64 -DIMOQ_BUILD_GAME=ON
cmake --build --preset windows-clang-arm64
```

## Cross-compiling on Linux or WSL

Install Clang, LLD, pkg-config, curl, Python 3, dpkg and xz. Run the setup commands for the targets you need.

```sh
bash tools/fetch_linux_sysroot.sh arm64
cmake --preset linux-arm64 -DIMOQ_BUILD_GAME=ON
cmake --build --preset linux-arm64

sh tools/fetch_toolchain.sh
cmake --preset windows-arm64 -DIMOQ_BUILD_GAME=ON
cmake --build --preset windows-arm64
```

`windows` and `windows-arm64` use llvm-mingw for x64 and ARM64 respectively.
Set `LLVM_MINGW_ROOT` for an existing toolchain.
`linux-release` and `linux-arm64-release` always use Debian 13 sysroots.
The ARM builds target 64-bit Armv8-A. The x64 builds require x86-64-v2.

## Renderers and movies

Install `slangc` from Slang or the Vulkan SDK on the **build host** before configuring.
The game supports `--gs-backend vulkan`, `--gs-backend parallel` (paraLLEl-GS)
and `--gs-backend builtin` (CPU). Use `--ss 1`, `2`, `4`, `8` or `16` with paraLLEl-GS.

SDL, ImGui, Lua, miniz and the Vulkan headers are bundled. Native builds use static libdeflate
for faster texture and archive reads when CMake finds it. The two optional runtime libraries
come from separate checkouts. Install GNU Make for FFmpeg and use a checkout path without spaces.

```sh
git clone https://github.com/Arntzen-Software/parallel-gs third_party/parallel-gs
git -C third_party/parallel-gs checkout --detach e687f142dfdbe5ce43539528a45496023f74fa2d
git -C third_party/parallel-gs submodule update --init --recursive
bash tools/patches/apply.sh

git clone --depth 1 --branch n7.1.6 https://github.com/FFmpeg/FFmpeg third_party/ffmpeg
bash tools/build_ffmpeg.sh linux-arm64
```

Build FFmpeg for each target before running CMake. Use `linux-x64`, `windows-x64`, `linux-arm64` or `windows-arm64`.
Windows movie support uses llvm-mingw. Keep `imoq_mpeg` and `parallel_gs` beside the executable.
Without a movie decoder, the game skips movies.

## Options

| CMake setting | Effect |
| --- | --- |
| `IMOQ_BUILD_GAME=ON` | Build the game. The web presets already enable it. |
| `IMOQ_HOST=headless` | Run without a window or audio output. The native default is `sdl`. |
| `IMOQ_VULKAN=OFF` | Skip the native Vulkan renderer. |
| `IMOQ_PARALLEL_GS=OFF` | Skip the paraLLEl-GS library. |
| `IMOQ_FFMPEG=OFF` | Skip the movie library. |
| `IMOQ_FETCH_SDL=OFF` | Require the SDL submodule or an installed SDL3. |

## Tests

```sh
cmake --preset linux-headless
cmake --build --preset linux-headless
ctest --preset linux-headless
```

Use `linux-arm64-headless`, `windows-clang-headless` or `windows-clang-arm64-headless` on the corresponding host.
To run cross-built Linux ARM64 tests with QEMU, configure `linux-arm64-headless` with
`"-DCMAKE_CROSSCOMPILING_EMULATOR=qemu-aarch64;-L;$PWD/third_party/sysroot-linux-arm64"`.
See [testing.md](testing.md) for scripted runs and [web.md](web.md) for the browser build.

## Releases

Use a clean Linux or WSL checkout with the submodules, both runtime libraries, `slangc`, Rust via rustup (1.88+ for the server),
Python 3.12+ and `readelf`. Install [Emscripten and Emdawnwebgpu](web.md#webgpu) for the website.
Prepare both sysroots and llvm-mingw before building FFmpeg.

```sh
bash tools/fetch_linux_sysroot.sh x64
bash tools/fetch_linux_sysroot.sh arm64
sh tools/fetch_toolchain.sh
sh tools/fetch_rust.sh
for target in linux-x64 windows-x64 linux-arm64 windows-arm64; do
    bash tools/build_ffmpeg.sh "$target"
done
bash tools/fetch_android.sh --accept-sdk-license
bash tools/build_ffmpeg.sh android
python3 -I tools/release.py --out dist/release --base /path/to/base.zip --server-base /path/to/server-base.zip
```

The smoke test uses the game's `base.zip` and a separate [server archive](mmo-admins.md#starting-it).
Keep both private. It defaults to testing the Windows build on WSL. Pass `--smoke-platform linux-x64` or
`--smoke-platform linux-arm64` to test the Linux build for your host architecture.
The release includes the game and Studio, server tools, update manifests, licenses and a staged [website](../site/README.md).
The Android app needs the [release key](android.md#the-app-that-ships); `--no-android` leaves it out.
Use `--no-web` to omit the site or `--no-smoke` to package without game data. The game packages, the Android app and the web build are built at the same time, each in its own build folder with its own log (`build/release-COMMIT-NAME.log`); `--parallel N` sets how many at once (default a quarter of the cores, each given its share of them, so memory holds; `--parallel 1` builds one at a time). For a single development package, run
`python3 -I tools/package.py linux-arm64` or add `--server`. Keep clients and servers on the same commit.

### Releases by GitHub

`.github/workflows/release.yml` builds the Windows, Linux and Android packages, the servers and the website on GitHub. Under Actions >
Release > Run workflow, choose `online` and give a version such as `v2026.12.22` (`v2026.12.22.2` for a second one that day). It leaves a **draft** release with
the packages, `SHA256SUMS` and the changelog's newest day. The tag is made when the draft is published. Without a version it only builds, and the
Android app is signed with a key made for that run: not for players. With one, the run may wait for its approval on GitHub before it uses
the [release key](android.md#the-app-that-ships).
The run keeps the whole release folder (`release`) and the Windows and Android crash symbols (`symbols-*`) for 90 days: save the symbols of
every published version.

GitHub has no game data, so a draft is finished on your own machine:

```sh
python3 tools/deploy.py --github v2026.12.22 --prerelease   # public on GitHub, for testers
python3 tools/deploy.py --github v2026.12.22                # the website too, then Latest on GitHub
```

Both download the run's files to `dist/VERSION`, run the play test and ask before anything is
sent; what is done already isn't repeated. (For a release without the Android app, up to v2026.12.23.2, they build and sign it.) The second then goes on as in [Deploying one](#deploying-one), and makes the GitHub release Latest
once the server runs it. `--dry-run` does everything up to the question. They need `gh`, signed in, and a checkout of the release's commit with its submodules
and release dependencies: this one, or `--checkout DIR`.

The versions of slangc, FFmpeg and paraLLEl-GS are in the workflow and above: change them together.

### Deploying one

`tools/deploy.py` puts a finished release on the website through a site saved in WinSCP (Windows or
WSL), which keeps the login: packages first, `update.json` and `server-update.json` last. It checks
the files against the manifests, asks before it sends, checks the site, and then waits for the
server's public log to say the new version. Its settings go in `~/.config/aura/deploy.ini`; the top of the
script lists them. `--dry-run` sends nothing.

```sh
python3 tools/deploy.py --dry-run dist/release-COMMIT
python3 tools/deploy.py dist/release-COMMIT
```

The server installs it by itself once an admin has typed `/update auto` in the game
([mmo-admins.md](mmo-admins.md#updating)).

Packages and the web release leave out the testing switches (`-DIMOQ_TEST_SWITCHES=OFF`): the
`IMOQ_TEST_*` and `IMOQ_DEBUG_SAVE_*` variables, the debug options (`--debug-strong`, `--debug-mode`, `--debug-items`,
`--drain-anything`, `--debug-auto-text`, `--test-hook`, `--warp-to`, `--story-to`,
`--replay-input`) and the Debug menu's Warp and Save anywhere. Such a build says so for each one
it is given, and goes on without it. Development builds keep them (the option is on by default).
The release's smoke test builds its own client with them (`tools/package.py --test-switches
--build-dir DIR`, in `build/<preset>-test-game`), since the story runner needs them.

## Running

Start `imoq` (`imoq.exe` on Windows) in a writable folder. Select [all four disc images](series.md#game-data) from one region (US, PAL, JP or KR) or pass them in any order.

```sh
build/linux/imoq --iso infection.iso --iso mutation.iso --iso outbreak.iso --iso quarantine.iso
```

Allow 7.5 GB of free space for setup. The first run builds `base.zip` beside the executable. With no `--iso` arguments, the setup screen can use `IMOQ_ISO` or `game.iso` as one of the discs. Use `--base PATH` for an existing archive, `--mods DIR` to choose a mod folder or `--no-mods` to disable mods. Saves live in `memcard/` unless you set `IMOQ_MEMCARD`. See `imoq --help` and the [environment reference](environment.md).

Switch languages in **Aura Settings → Game → Language** or **Game → Language** on the SDL toolbar.
For another region's text and artwork, put its four ISOs in `isos/` beside the executable, or choose **Language discs** in Aura Settings and restart.
See [Translations](translations.md).

- `--host` hosts a session: it needs `imoq_mmo` beside the game (`cargo build --release -p imoq_mmo` in `mmo/`). Use `--port N` to change the UDP port from 47267.
- `--join ADDRESS[:PORT]` joins a session. `--name NAME` sets your display name.
- `--coop` gives a second controller a party member in fields and dungeons. Cross attacks, Square uses a skill, Circle stops attacking and Triangle restores AI control.
- **Aura Settings → Display** controls the aspect ratio and startup window size. **Graphics** includes the renderer and, for paraLLEl-GS, super-sampling. Movies, the title screen and desktop retain their original aspect ratio.

## Controls and debugging

Click both sticks together (**L3 + R3**) to open or close the toolbar. Move with the D-pad, scroll with the left stick, select with A/Cross and go back with B/Circle. The backtick key also toggles the toolbar.

Under **Game → Controller**, select a binding and press the new key or control. Clear it with Y/Triangle or right-click. While waiting for input, **L3 + R3** or Esc cancels the change. Bindings and dead zones live in `imoq_input.ini`.

| Input | Keyboard |
| --- | --- |
| Left and right sticks | WASD and IJKL |
| Walk | Hold Left Shift |
| D-pad | Arrow keys |
| Cross, Circle, Square, Triangle | Z, X, C, V |
| L1, R1, L2, R2 | Q, E, Page Up, Page Down |
| Select enemy, clear target | Tab (Shift reverses), Esc |
| Select heal recipient | Ctrl+F1 through Ctrl+F3 |
| Toggle auto-attack when enabled | R |
| L3, R3, Start, Select | F, H, Enter, Backspace |

Alt+Enter switches full screen on and off (Enter alone is Start).

Enable **Smooth run cycles** in **Aura Settings → Game** or the toolbar’s **Game** menu to remove a brief jerk in some characters’ running animations. It defaults to off.

F7 opens Kite's appearance settings (`imoq_look.txt`). In **Aura Settings → Game**, choose Original, Quick or Instant for room changes inside dungeons. The entry and exit fades stay the same. Quick and Instant also carry a walk through a door on into the next room: Kite keeps his facing (within 60° of the door's way) and his run's step, and the party comes through behind him on the side each was on, rather than placed ahead of him (`port/game/room_carry.cpp`). The camera already keeps its angle and distance within a floor. They also skip the fade to black at a door: with the Vulkan renderer the old room's last picture stays on screen while the game sets up the next room, and the game's frames run unpaced meanwhile, each a whole game tick (no one sees them), so the new room follows in a few milliseconds (`render::hold_picture`). The picture is let go when the game draws a room again, or after 3 seconds at most.

**Aura Settings → Game → Party orders** (`party-orders` in `imoq.ini`) defaults to **Kept**. Skill usage orders persist across fights and areas until you give another order or change strategy. Choose **Original** to clear them after each fight.

**Aura Settings → Game → Discord status** shows on your Discord profile where you are in The World, your level and class, and who's in your party. Choose Without the area, Without the server or Without both to leave those out, or Off (`imoq.ini`: `discord = no-area`, `no-server`, `no-area-server` or `off`). It needs the Discord app running on the same computer; the browser version can't show it. The row appears only in builds that have a Discord application ID (`kApplication` in `port/host/discord.cpp`). For tests, `IMOQ_DISCORD_APP` gives an ID and `IMOQ_DISCORD_PIPE` a stand-in's pipe or socket; automated runs tell Discord nothing without the latter. Online it also shows how many players your party has, without naming them, and the server's name if the public lobby (`dothack.online`) lists it and you joined from the lobby's list. Otherwise it says only that you're online: never an address, or the name of a player's own game.

On such a server, and with the server shown, friends get Discord's **Join** button (until the party is full: Discord offers none then). It hands their game the server's name and its number in the lobby's list; their game looks it up there and joins as if they had picked it. A game that's in The World asks first, and joins once the player has logged out; one in another session asks before leaving it. So that Discord can start a game that isn't running, Aura registers `discord-APPLICATION://` for the current user when it first reaches the Discord app (Windows: `HKCU\Software\Classes`; Linux: `~/.local/share/applications` and `xdg-mime`), with `--folder` giving the folder it ran in. With `IMOQ_DISCORD_PIPE` set it registers nothing, unless `IMOQ_DISCORD_APP` gives a test's own ID.

The debugging options and tools below, except `--quick-start` and **Party members**, are in development builds only, not in packages (see [Releases](#releases)). Use a separate `IMOQ_MEMCARD` folder when testing. **Debug → Save anywhere** writes to slot 12 by default. Loading restores story progress, party and inventory at the desktop. To save at game frame N, set `IMOQ_DEBUG_SAVE_AT=N` and `IMOQ_DEBUG_SAVE_SLOT=1..12`.

- `--quick-start [N]` loads slot N (default 1) and opens The World's sign-in. With `--host` or `--join` it logs in by itself. A failed load returns to the title.
- `--story-to G` sets earlier story flags once in town. `--warp-to A[:F[:R]]` takes the gate to event area A, then dungeon floor F and room R. The online party follows its leader.
- `--debug-strong` and `--debug-auto-text` speed up battles and dialogue. `--drain-anything` skips the Protect Break requirement.
- **Debug → Party members** adds member addresses. Invite members from a town.

### Diagnostics

Use the binary's matching symbols and module-relative offsets with `tools/symbolize_log.py`. On Linux, `timeout -s ABRT` dumps stacks on a hang. `--frames N` logs thread state and rendering counters on exit. `IMOQ_TRACE_KERNEL=1` traces thread activity and `IMOQ_TRACE_DMA=1` traces DMA chains.

`IMOQ_EE_RAM_MB` requests 32–192 MiB (default 128) for guest memory. The startup log shows the actual size. Guest DMA addresses must fit below 256 MiB. Host stacks and pointers use the native address space.

For Linux sanitizer runs, see [testing.md](testing.md#sanitizers). For profiling, open **Debug → Performance** or set `IMOQ_PERF_LOG=1`. `IMOQ_PROFILE=file` samples CPU time on Linux and `IMOQ_PROFILE_WALL=file` samples the game thread including waits. Read the first with `python3 tools/profile_report.py file --exe build/linux/imoq`, and add `--stacks` for the second.

SDL outputs 48 kHz stereo. Set `IMOQ_AUDIO=0` to mute or `IMOQ_TRACE_SND=1` to log sound commands. In a headless build, `IMOQ_AUDIO_DUMP=file.wav` records the mix. The mixer plays PS-ADPCM, sequenced music, voice and movie audio. Reverb and LFOs are missing.

### Graphics and VU replay

**Debug → GS capture** records 60 vsyncs to `gs_capture_<frame>.bin`. For unattended runs set `IMOQ_GS_CAPTURE=file`, `IMOQ_GS_CAPTURE_FROM=N` and `IMOQ_GS_CAPTURE_VSYNCS=60`. Compare single-threaded and parallel output on the same capture.

```sh
IMOQ_GS_THREADS=1 IMOQ_GS_SYNC_UPLOADS=1 IMOQ_GS_SYNC_DECODES=1 IMOQ_REPLAY_FRAMES=reference.txt build/linux/imoq --gs-replay capture.bin
IMOQ_GS_THREADS=4 IMOQ_REPLAY_FRAMES=frames.txt IMOQ_REPLAY_REF=reference.txt build/linux/imoq --gs-replay capture.bin
```

The first mismatch produces an image. Set `IMOQ_REPLAY_HASH_ALL=1` in both runs to include offscreen buffers. `IMOQ_REPLAY_VRAM_AT=N` dumps local memory at vsync N. `IMOQ_REPLAY_STOP_REC=N` stops just before record N. Use the same switches with `pgs_replay` to compare the two renderers.

`IMOQ_DUMP_FRAME=N` and `IMOQ_DUMP_EVERY=K` save frames N, N+K and so on. `IMOQ_DUMP_VRAM=file.ppm` saves GS memory on exit. See [environment.md](environment.md) for the trace switches.

ARM64 and WebAssembly run the portable VU interpreter. On x64, `IMOQ_VU_JIT=0` selects it and `IMOQ_VU_AOT=0` disables precompiled programs. After a VU change, replay captures with `vu_bench` and check the reference hashes. Generate a precompiled program with `vu_bench capture.bin --aot name:entry[:jr-targets] --aot-out port/ps2/vu_aot_generated.inc`.

## Tools

| Task | Tool |
| --- | --- |
| Compile game units without linking | `cmake --build build/linux --target imoq_game -- -k0` |
| Build server tools and packages | `sh tools/build_mmo.sh package` |
| Serve a local update | `python3 tools/update_server.py --dir dist/release` |
| Look up items and weather | `tools/item_db.py`, `tools/field_weather.py` |
| Inspect textures and color masks | `tools/ccs_extract.py` (Quarantine disc), `tools/look_dump.py`, `tools/look_server.py` |
| Regenerate appearance tables | `tools/look_tables.py` |
| Extract animation clips | `tools/make_motion_kit.py` |
| Remake the towns' holiday decorations (models in `port/holiday/`) | `tools/make_holiday_set.py` |
| Redraw the game's icon (the Aura mark) | `tools/make_aura_icon.py` |
| Run scripted scenarios | `tools/runner/port_test.py`, `tools/scenarios/` |
| Capture a PCSX2 reference | `tools/pcsx2.ps1` with PINE enabled |
| Analyze crashes and samples | `tools/symbolize_log.py`, `tools/profile_report.py`, `tools/vu_profile.py` |
| Replay graphics and audio | `vu_bench`, `pgs_replay`, `audio_test` |
