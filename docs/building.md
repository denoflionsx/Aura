# Building

Both targets are 64-bit and built with clang. The recommended setup is WSL (or
Linux) for building both, then running the Windows `.exe` directly.

How changes are tested (unattended runs, scripted input, frame dumps, making new test routes) is in
[testing.md](testing.md).

## Requirements

- CMake 3.24+ and Ninja. On Linux/WSL without root, CMake is pip-installable:

  ```sh
  python3 -m venv .venv && .venv/bin/pip install cmake
  export PATH="$PWD/.venv/bin:$PATH"
  ```
- clang (Linux build and `tools/gen_sdk_stubs.py`).
- For Windows: native Windows Clang targeting the MSVC ABI (standalone LLVM such as `F:\llvm` or `C:\Program Files\LLVM`, or Visual Studio's bundled **C++ Clang Compiler for Windows** component), or `llvm-mingw` (`tools/fetch_toolchain.sh` installs it into `tools/toolchain/`).
- Third-party libraries (SDL3, Dear ImGui, Vulkan-Headers, volk, VulkanMemoryAllocator, miniz, Lua) are tracked as git submodules under `third_party/`, built/linked statically by CMake (`git submodule update --init` after cloning).
- SDL3 is built statically from `third_party/SDL` (falling back to `find_package(SDL3)` / `FetchContent` if submodules are not initialized). A windowed Linux build also needs the X11/Wayland
  development packages SDL looks for (`libx11-dev libxext-dev libwayland-dev
  libxkbcommon-dev`, ...); without them use the `linux-headless` preset. For sound, the audio
  ones (`libpulse-dev` for PulseAudio, which WSL's sound goes through, `libpipewire-0.3-dev`,
  `libasound2-dev`): without any, SDL builds only its silent drivers (configuring warns, and the
  game's log says so). SDL keeps what it found, so install them before the first configure, or
  use a fresh build directory.

The game's source is its own tree, `game/` (`src/source`, `src/system`, `include`): generated
once from IMOQ_Decomp (10745d3d) with the port's patches applied, and edited directly since
(docs/modernization.md, milestone 5); it has since taken in upstream up to Infection's final
commit (9d041dd5), formatted with the decomp's `.clang-format`, and then moved to its `IMOQ` branch,
the 4-in-1 Super-ROM (docs/super-rom.md). The decomp, the submodule, stays as the reference
(`git submodule update --init` to read it); the build doesn't use it. It's on the `IMOQ` branch at
3b0b02aa (2026-12-12), and `game/` has every fix up to there. Upstream's later changes are merged
into `game/`, and the submodule is moved with them.

## Presets

See [the web build](web.md) for Emscripten and browser setup.

The presets build the port's self test. The game is the same preset with `-DIMOQ_BUILD_GAME=ON`
in its own build directory:

```sh
cmake --preset windows-clang -B build/windows-clang-game -DIMOQ_BUILD_GAME=ON
cmake --build build/windows-clang-game
```

| Preset | Output |
| --- | --- |
| `windows-clang` | `build/windows-clang/imoq.exe`, native Windows Clang (MSVC ABI, static CRT + static SDL3/ImGui/miniz) |
| `windows-clang-headless` | Native Windows Clang exe without a window; `ctest --preset windows-clang-headless` runs the self test |
| `windows-clang-vs` | Same as `windows-clang`, preferring Visual Studio's bundled Clang/LLVM (`VC/Tools/Llvm/x64/bin`) |
| `windows-clang-vs-headless` | Visual Studio Clang exe without a window; `ctest --preset windows-clang-vs-headless` |
| `windows` | `build/windows/imoq.exe`, one static exe via `llvm-mingw` (cross from Linux/WSL or native) |
| `windows-headless` | `llvm-mingw` Windows exe without a window, for automated runs |
| `linux` | `build/linux/imoq` with SDL3 |
| `linux-headless` | Linux binary without a window; `ctest` runs the self test |
| `linux-release` | `build/linux-release/imoq` against the Debian 13 sysroot (glibc 2.41), what the packages ship |
| `linux-release-headless` | the same without a window (the dedicated server package) |

```sh
cmake --preset windows
cmake --build --preset windows
```

Linux builds made with the `linux` presets need the build machine's glibc or newer, so one
built on a new distribution won't start on Debian. Release builds use `linux-release`: clang and
lld against `third_party/sysroot-linux`, Debian 13's glibc 2.41 and libstdc++ 14, fetched once
with `tools/fetch_linux_sysroot.sh`. What's built that way runs on any x64 distribution at least
as new as Debian 13. `tools/build_ffmpeg.sh linux`, `tools/build_studio.sh` and
`tools/build_launcher.sh` use the sysroot too when it's present (`tools/linux_sysroot.sh`).
Check a binary with `objdump -T imoq | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1`.

From WSL the Windows build can be launched in place: `build/windows/imoq.exe`.

Building natively on Windows works directly with native Windows Clang (`cmake/toolchains/windows-clang.cmake`)
using either a standalone LLVM install (e.g. `F:\llvm`, `C:\Program Files\LLVM`, or `-DLLVM_ROOT=<path>`)
or Visual Studio's bundled Clang/LLVM (`--preset windows-clang-vs`), plus Visual Studio's MSVC STL/Windows SDK,
CMake, Ninja, and `slangc` (from the Vulkan SDK). It also still works with `llvm-mingw` on `PATH` (or
`LLVM_MINGW_ROOT` set) via the `windows` / `windows-headless` presets.

## Options

| CMake option | Default | Meaning |
| --- | --- | --- |
| `IMOQ_BUILD_GAME` | `OFF` | Compile the game from `game/` instead of the self test (needs miniz; the disc image on first launch, see Running). |
| `IMOQ_HOST` | `sdl` | `sdl` or `headless` |
| `IMOQ_FETCH_SDL` | `ON` | Download SDL3 when no installed copy is found |
| `IMOQ_GPU` | `ON` when glslangValidator is found | Build the SDL_GPU renderer (`--gs-backend gpu`); brings SDL3 into headless builds too |
| `IMOQ_PARALLEL_GS` | `ON` when `third_party/parallel-gs` exists | Build the paraLLEl-GS backend library (see Running) |

The game build follows the decomp's own setup: the units in `game/units.txt` (from the decomp's
Splat layouts, `tools/units.py`), game C++ units compiled with `-include include/prefix.pch`
(retail's precompiled header; not `system/libcc3d.cpp`, as in its `configure.py`), and the VU
microprogram entry points of `port/game/vu_entry_points.txt` generated into
`build/<preset>/game_imports.cpp`. `PC_PORT` is defined; its guards from the patches remain
until their code is rewritten.

## Running

(`imoq --help` lists every flag; docs/environment.md every environment variable.)

```
imoq [--iso PATH] [--frames N] [--scale N] [--fullscreen] [--gs-backend NAME] [--ss N] [--widescreen] [--coop]
```

`--widescreen` (`IMOQ_WIDESCREEN=1`) shows the 3D game at 16:9: the projection and the clip
volume widen together (`ccSetViewScreenClipMatrix`, so nothing is culled at the new edges),
2D layers are compressed around the centre to keep their shape (`SetLayerScreen`; the HUD
stays within the central 4:3), and the host presents 16:9. Movies, the title page and the
Altimit desktop (while TOPPAGE.PRG or DESKTOP.PRG is the loaded overlay) stay 4:3 with side
bars (`port/ps2/display_opts.cpp`). Off by default; off, nothing changes. Widescreen defaults
to `--ss 4`: from 4x super-sampling paraLLEl-GS scans out at twice the resolution, which keeps
the horizontally compressed text legible; the host filters the stretched image, and sprites
are super-sampled too (a paraLLEl-GS option in `tools/patches/parallel-gs.patch`; normally
sprites are drawn single-sampled, which would drop texel columns of the compressed letters).

`--coop` (`IMOQ_COOP=1`) is a local co-op prototype: pad port 2 drives a party
member in fields and dungeons (the first, until player 2 picks another). Port 2 gets a second gamepad; with only one gamepad, it goes
to port 2 and port 1 keeps the keyboard. The stick moves (relative to the camera), Cross
locks on to the nearest enemy and attacks, Square uses a skill on it (the one the AI would
pick), Circle stops attacking, and Triangle hands control back to the AI. Start opens player 2's
own menu: with two party members, first the game's member list (the last page of the chat
menu, menu 3), which also picks the member player 2 controls; then the party member menu (Designate Skill, Change Equipment, ...; menu 71 in
`menu.cpp`) plus Use Item, which uses one of Kite's items with the party member as the user.
The game pauses as for Kite's menu, and the controllers are swapped while it is open (the
menu reads port 1). A skill or target chosen there is carried out by player 2's character
directly, without Kite's chat order. The AI also takes
over after about 5 s without input, while the member is far from Kite, and during events
(`port/game/coop.cpp`, called from `ccAI::Brains`). A label at the bottom left says who
controls the member (`P2: name`, or `AI: name` with the reason); it hides in town, menus and
events.

Graphics are drawn by [paraLLEl-GS](https://github.com/Arntzen-Software/parallel-gs) on
Vulkan by default. `--gs-backend builtin` (or `IMOQ_GS_BACKEND=builtin`) uses the built-in
CPU rasterizer instead, which is also the fallback when the backend library or a Vulkan
device is missing (the log says which). `--ss N` (`IMOQ_PGS_SS`) sets paraLLEl-GS
super-sampling (1, 2, 4, 8, 16).

paraLLEl-GS is LGPLv3+ and not committed. Clone it with its submodules into
`third_party/parallel-gs` (`git clone --recursive --depth 1
https://github.com/Arntzen-Software/parallel-gs third_party/parallel-gs`), apply the port's
changes with `tools/patches/apply.sh`, and reconfigure. The patches add pipeline hints: the
shader variants the game needs (built into `port/gs_parallel/pgs_default_hints.inc`, plus any
that rendering later had to compile, saved to `pgs_pipelines.bin` next to the executable) are
compiled while the game boots, so a first run (or the first after a driver update) doesn't
stutter compiling them mid-frame; the rest of paraLLEl-GS's precompilation follows in the
background, limited to the configured super-sampling rate. `IMOQ_PGS_LOG_STALLS=1` logs any
compile that still stalls rendering.
It is built as a separate library, `parallel_gs.dll` / `libparallel_gs.so` next to the
executable, behind the small C API of `port/gs_parallel/pgs_api.h`. The game loads it at
run time (`port/ps2/gs_parallel.cpp`), so it can be rebuilt and replaced on its own; ship
it with the executable together with paraLLEl-GS's licence (`COPYING.LGPLv3`) and a pointer
to its source.

Movies (the logos and the opening, `\PSS\*.PSS`: MPEG-2 640x448 with 48 kHz PCM) are decoded
by `imoq_mpeg.dll` / `libimoq_mpeg.so`, next to the executable: FFmpeg's MPEG-2 decoder (LGPL)
behind the C API of `port/mpeg/mpg_api.h`. It is built when FFmpeg is: clone FFmpeg n7.1.1 into
`third_party/ffmpeg` (`git clone --depth 1 --branch n7.1.1 https://github.com/FFmpeg/FFmpeg
third_party/ffmpeg`), run `tools/build_ffmpeg.sh linux` and/or `tools/build_ffmpeg.sh windows`
(a minimal static LGPL build: the MPEG-2 decoder and parser, no assembly), and reconfigure.
Without the library the game skips movies, as it always did. `port/ps2/libmpeg.cpp` implements
libmpeg for the game's SDK-style player: it demuxes the program stream to the game's stream
callbacks, pulls the video bitstream through the game's DMA channel 4 chain (as the IPU would)
and returns RGB32 macroblocks in the IPU's layout; the PCM goes through the IOP's block
transfer (`sound_rpc.cpp`) into the audio engine. `IMOQ_TRACE_MPEG=1` logs decoding progress.
`--record-input F` (`IMOQ_INPUT_RECORD`) writes pad 1 as the game reads it, a line per change
keyed by game frame, and `--replay-input F` (`IMOQ_INPUT_REPLAY`) plays such a file back (a
recorded route from boot, with a copy of the memory card as it was, reproduces a scene
headless; `build/scenarios/cutscene2` holds one through the Balmung cutscene). `IMOQ_PERF_LOG`
also reports the GS parse thread's load and how long the DMA thread waited for its queue.
`IMOQ_MEM_LOG=1` (Linux) logs resident memory and the host heap every 30 s, and with
`IMOQ_HEAP_TRACK=N` also the call stacks holding the most memory in host allocations of at
least N bytes (resolve the addresses with llvm-symbolizer).
On Windows the process opts out of power throttling and the DMA and GS parse threads run
above normal priority (`port/ps2/host_tune.cpp`); `IMOQ_WIN_TUNE=0` turns that off. Without
it, the same VU1 work took about twice as long in-game on a Ryzen laptop.
`IMOQ_VIF_SELFTEST=1` checks the fast VIF unpack path against the general one and exits.
`IMOQ_WATCHDOG=N` (Linux) logs every thread's stack and the EE threads' states when the host
loop or the game (its buffer swaps) makes no progress for N seconds, then exits (hangs).
`--deterministic` (`IMOQ_DETERMINISTIC=1`) makes a run go the same every time (a virtual clock,
fields when the game is ready for them, synchronous DMA and GS parsing, no movies) and `--trace F`
writes the game's state each frame; `tools/verify.py` runs a set of scenarios with both and
compares two builds (docs/modernization.md, milestone 0). `--quick-start [N]` loads memory card
file N straight into The World.
`IMOQ_HEAP_CHECK=N` checks the game heap whole every N buffer swaps (each block linked both ways,
each free gap's entry), refuses a free of what isn't a block, and notes a display list's function
tag running in freed memory, a host thread freeing a game-heap block (that one is always deferred to
the game's thread), each logged with the bytes or the stack. New game-heap blocks are cleared;
`IMOQ_HEAP_FILL=B` fills them with byte B instead, so a run that differs from a cleared one reads
memory the game never wrote. `IMOQ_TEST_GAMEOVER=N` gives the game's
own game over N frames into a field (`boss:N`: into a story boss's fight).

The port's GS still parses every packet (registers, CSR, SIGNAL/FINISH, transfers) and feeds
paraLLEl-GS the same stream a GS capture records; its scanout is read back one vsync later
for presenting. GS captures (menu: Debug) and `--gs-replay` keep using the built-in renderer;
`tools/pgs_replay` replays a capture through paraLLEl-GS on its own (`pgs_frame_<n>.ppm` per
vsync). On Windows, EE thread stacks come from address-space holes reserved below 2 GiB at
boot (`kernel.cpp`), since the Vulkan driver takes much of the low address space.

The first launch needs your own disc images of all four volumes (USA): an `--iso` each, in any
order, or chosen on the setup screen, which asks for those missing (`$IMOQ_ISO`, or `game.iso` in
the working directory, counts as one). Nothing from the discs is committed or redistributed. They're
read once: that launch builds `base.zip` (about 6.5 GB) from them beside the exe (the folder must be
writable), and the game runs from that afterwards, with mods from `mods/` over it (`--base`,
`--mods`, `--no-mods`; `--from-iso` runs from the disc as before).

The tools menu: `` ` `` (the key left of 1) shows a menu bar across the top with every overlay
window and the debug actions: Game (Controller, and the HUD size: the map and the party's panels
from 40% to 100%, applied at once; `--hud-scale` sets it at start) and Debug (Performance, Party
members, Warp, save anywhere, GS capture).

Room changes in dungeons (issue #14): PC Settings, Game, **Room changes**, saved as `room-changes`
in `imoq.ini` (`$IMOQ_ROOM_CHANGES` first). **Original** keeps the game's fades (Kite can move about
0.5 s after touching a door, the picture is back at 0.8 s); **Quick** shortens them (0.27 s and
0.33 s); **Instant** cuts (about 0.2 s). It covers doors and stairs inside a dungeon; entering and
leaving it keep the game's fades. Nothing is loaded there to wait for: a floor's rooms are all in
memory, and a new floor reads a file or two.

Controls: the controller window (menu: Game), where every DualShock 2 button and stick
direction can be bound to a key and to a gamepad button, stick or trigger (click a
binding, then press; right-click clears), the gamepad and stick deadzone chosen, and each
control's live state seen. Bindings are saved to `imoq_input.ini` next to the executable.
Default keyboard: left stick W/A/S/D, right stick I/J/K/L, D-pad arrows, Cross Z,
Circle X, Square C, Triangle V, L1/R1 Q/E, L2/R2 1/3, L3/R3 F/H, Start Enter, Select
Backspace. Gamepads default to the positional layout (south = Cross) with both sticks
and the triggers as L2/R2.

The party member window (menu: Debug): ticking a member gives Kite their member
address and makes them reachable by mail, as the story's member address event does
(`port/game/debug_party.cpp`); invite them from the member address menu in a town. Members from
other volumes work too.

Save anywhere (menu: Debug): the live save data goes to memory-card slot 12 with
the summary and checksum the save screen writes, and loads from the game's load screen like
any save. Story events, party, items and flags come back; position and the current area
don't (a load always starts at the desktop, as in the game). `IMOQ_DEBUG_SAVE_AT=N` does the
same at game frame N and `IMOQ_DEBUG_SAVE_SLOT=1..12` picks another slot.

The performance window (menu: Debug; SDL builds; `IMOQ_OVERLAY=1` starts with it shown):
display and game frame rates with graphs, how long the game thread waits for the DMA
thread and for vsync, the DMA thread's load, VU1 time and instruction rate, GS
primitives, batches, decodes, uploads and pixels per game frame, and rasterizer load, all
over the last second (counters in `port/ps2/perf.h`). "Copy report" puts a text summary
on the clipboard. Dear ImGui is fetched at configure time, like SDL3.

Audio: the IOP sound modules are replaced by `port/ps2/audio.cpp` (driven through the RPC
services in `port/ps2/sound_rpc.cpp`): an SPU2-style voice engine (PS-ADPCM with the SPU's
ADSR envelopes, 48 voices) playing the HD/BD banks of `DATA/SNDDATA.BIN` from MIDI, the SQ
sequencer for the music (loops through NRPN 99), the MIDI stream the game sends each frame
for sound effects (Sony's 0xF9 pan and 0xFD keyed-note messages included), the SEWORDS
streams of `VOICE/*.BIN` (voices, `BGM.BIN`), and cutscene PCM. Reverb and LFOs are not
emulated. SDL builds output 48 kHz stereo (`IMOQ_AUDIO=0` runs silent); headless builds
write the mix to a WAV in real time with `IMOQ_AUDIO_DUMP=file.wav`. `IMOQ_TRACE_SND=1`
logs every sound command. `audio_test` (target) renders a bank's sequence or effects from a
copy of `SNDDATA.BIN` offline.

Crash reports: the Windows exe loads at its link address (no ASLR), so reported addresses
resolve directly with `llvm-symbolizer --obj=imoq.exe`. Integer division by zero, which
the PS2 doesn't trap, is emulated with the R5900's results and logged instead of crashing.

Debugging: `--frames N` ends the run with a dump of every EE thread and GS activity
counters; `IMOQ_TRACE_KERNEL=1` logs thread creation, starts, sleeps and wakeups;
`IMOQ_TRACE_DMA=1` logs every DMA chain tag. A fault prints a backtrace (resolve with
`llvm-symbolizer --obj=imoq <addr>...`); on Linux, `timeout -s ABRT` on a hang prints
every thread's stack.

`tools/symbolize_log.py run.log` resolves a crash or `ABRT` log grouped by thread; a
game-build crash also prints the registers and a summary of the game heap. On Windows the
build puts the debug information in `imoq.debug` beside `imoq.exe` (Windows would otherwise map it
with the image, in the low addresses EE RAM needs); keep the two together and the symbolizers find
it through the exe.

EE RAM, the game heap's room, is 128 MiB by default rather than the PS2's 32 (`IMOQ_EE_RAM_MB`,
32 to 192); the log's first lines say what it got (`[ps2] EE RAM: ...`), less when the addresses
below 256 MiB are taken.

Reaching a place without playing there (`port/game/debug_tools.cpp`): `--story-to G` marks the
main story before script group G done once in a town (flags only, as the game does when starting
a later volume); `--warp-to A[:F[:R]]`, or the Warp window (menu: Debug), goes from a town to event area
A's field (17: Expansive Haunted Sea of Sand), floor F of its dungeon and room R, through the
game's own gate, entrance, stairs and room changes, and lists the story's event points (the rooms
its events wait in). `--debug-strong` (Kite's hits do the most damage, enemies' none) and
`--debug-auto-text` (message boxes confirm themselves) get a jumped save or a scripted run through
fights and text. A file the game asks for but hasn't loaded is named in the log, with the scene's
file list, before it halts.

Sanitizers (Linux): configure with `-DIMOQ_SANITIZE=address,undefined` (for example
`cmake --preset linux-headless -B build/linux-asan -DIMOQ_BUILD_GAME=ON -DIMOQ_SANITIZE=address,undefined`)
and run through `tools/sanitizers/run.sh build/linux-asan/imoq ...`, which sets the options
the game needs: no leak reports (the game keeps what it allocates), no array cookie checks (the
game heap, in EE RAM, reuses memory without the sanitizer knowing), and the undefined-behaviour
suppressions in `tools/sanitizers/ubsan.supp`, each a deliberate retail idiom checked safe on PC.
The game heap itself isn't covered (only the host heap, globals and stacks). It runs several times
slower than a normal build: a headless scripted run (`--quick-start --story-to --warp-to
--debug-auto-text`, `--gs-backend builtin`) wants a long `--frames`.

Graphics tracing: `IMOQ_DUMP_FRAME=N IMOQ_DUMP_EVERY=K` writes frames N, N+K, ...;
`IMOQ_DUMP_VRAM=file.ppm` writes all of GS memory at the end of a `--frames` run, which
also lists draw targets; `IMOQ_TRACE_GS=N` logs the first N distinct primitive setups,
`IMOQ_TRACE_TRX=N` texture uploads, `IMOQ_TRACE_FRAME=N` FRAME register changes, and
`IMOQ_TRACE_VU=N` the first N VU1 instruction pairs.

Performance: `IMOQ_PERF_LOG=1` prints the overlay's counters once a second (any build): game
frame rate, how long the game waited for the DMA thread and for vsync, DMA thread and VU1
load, rasterizer load per thread, and "late displays" (vblanks where the rasterizer had not
finished the displayed frame: the previous image stays up one more field rather than the
vblank clock slowing down, so heavy scenes keep the game at full speed).
`--frames N` also reports game frames (buffer swaps), vblank waits, frame
pacing and time spent waiting for the rasterizer. The GS rasterizes asynchronously on
`IMOQ_GS_THREADS` worker threads (default: logical CPUs - 2, at most 12). On Linux,
`IMOQ_PROFILE=file` samples CPU time and `IMOQ_PROFILE_WALL=file` samples the EE main
thread's stacks on wall time (blocked time included) from frame `IMOQ_PROFILE_FROM` for
`IMOQ_PROFILE_FRAMES` frames (`IMOQ_PROFILE_SWAPS=1`: from game frame `IMOQ_PROFILE_FROM`;
`IMOQ_PROFILE_WALL_DMA=1`: the DMA thread instead); summarize with
`tools/profile_report.py file [--stacks]`.
From WSL, environment variables reach a Windows `.exe` only when listed in `WSLENV`.
`IMOQ_BENCH_FROM=N IMOQ_BENCH_FRAMES=M` reports wall time, host and game frame rates and
rasterizer waits over a window of host frames (with `IMOQ_BENCH_SWAPS=1`, of game frames;
`IMOQ_BENCH_EXIT=1` ends the run after it, with the usual report and dumps).
Display lists started through the DMA registers run on a DMA thread alongside the game, as
on the PS2; `IMOQ_SYNC_DMA=1` runs them on the game thread instead. GS packets (XGKICK, VIF
DIRECT, GIF DMA) are copied into a queue and parsed into primitives on a thread of their
own, so VU1 keeps running meanwhile; `IMOQ_GS_SYNC_PARSE=1` parses on the producing thread.
The Performance window's report's "GS packet parsing" line is that thread's time; a GS capture also takes 5000 VU1
program runs to `vu_capture_<frame>.bin` for `vu_bench`, which lists time by program. VU1 microprograms run
recompiled to x86-64 (`port/ps2/vu_jit.inc`, emitter in `x86_emit.h`): each straight run of
instruction pairs up to a branch or the end becomes native code with the interpreter's
exact pipeline model, and anything it doesn't generate inline goes through the
interpreter's code. Programs can also be compiled ahead of time (`port/ps2/vu_aot.inc`):
`vu_bench capture.bin --aot name:entry[:jr-targets] --aot-out port/ps2/vu_aot_generated.inc`
writes C++ for a program from a capture (one function, a label per pair, the interpreter's op
templates with constant operands); it runs while its instruction words are in micro memory
and hands over to the JIT at jump targets it wasn't generated for (`IMOQ_VU_AOT=0` turns it
off). `IMOQ_VU_JIT=0` uses the interpreter only; after changing either,
check with `tools/vu_bench` (captured runs must still match the reference hashes).

GS replay: GS capture (menu: Debug; SDL builds) captures the next 60 vsyncs to `gs_capture_<game frame>.bin` in
the working directory, for bugs that are hard to reach in a scripted run. `IMOQ_GS_CAPTURE=file` records the GS state at the first vsync from game frame
`IMOQ_GS_CAPTURE_FROM`, then everything sent to the GS for `IMOQ_GS_CAPTURE_VSYNCS` vsyncs
(default 60); `imoq --gs-replay file` renders it alone and prints the time, the waits and a
hash of local memory. The hash must not change with `IMOQ_GS_THREADS` or with the reference
switches `IMOQ_GS_SYNC_UPLOADS=1` / `IMOQ_GS_SYNC_DECODES=1` (uploads and texture decodes
into memory queued drawing still uses are normally queued behind it rather than waiting
for the rasterizer). Queued operations (uploads, texture decodes) join the batch being
filled unless its primitives sample or draw what they touch (`IMOQ_GS_SPLIT_OPS=1` always
starts a new batch), and an upload identical to the queued upload it would overwrite is
dropped. Races show up in single frames rather than the end state:
`IMOQ_REPLAY_FRAMES=file` writes a hash of every displayed frame, and with
`IMOQ_REPLAY_REF=file` (such a list from a reference run, e.g. `IMOQ_GS_THREADS=1` with
both sync switches) the first frame that differs is reported and dumped as a PPM
(`IMOQ_REPLAY_DUMP=N` dumps frame N). Repeat the run a few dozen times to catch timing
dependent bugs. `IMOQ_REPLAY_HASH_ALL=1` hashes all of local memory per frame instead of
the displayed buffer, which also catches wrong off-screen buffers (glow, blur sources)
before they reach the screen. `IMOQ_REPLAY_DUMP_ALL=1` dumps every displayed frame.
`IMOQ_REPLAY_VRAM_AT=N` writes local memory at vsync N to `replay_vram.bin`, and
`IMOQ_REPLAY_STOP_REC=N` writes it before capture record N and exits; `tools/pgs_replay`
takes the same switches (writing `pgs_vram.bin`), so the two renderers can be diffed and a
difference bisected to the record that causes it. `IMOQ_TRACE_PIXEL=frame,x,y` logs every primitive whose box covers that pixel while the replay
draws displayed frame `frame` (with `IMOQ_REPLAY_FRAMES`). `IMOQ_GS_PIXEL_STATS=1` counts shaded pixels by primitive kind and
`IMOQ_GS_NO_RASTER=1` skips drawing (to time everything else).

Scripted input (stick directions too: `rs_up`, `rs_down`, `rs_left`, `rs_right`, `ls_...`): `IMOQ_INPUT="frame:button[+button],..."` holds each press on pad 1 for 6
frames (e.g. `1900:start,2000:up,2060:cross` reaches the first cutscene). Game logic
advances per game frame, so a route keyed by host frames drifts when the port's speed
changes: `IMOQ_INPUT_SWAPS=1` keys presses by game frame (buffer swaps, held for 3), and
`IMOQ_INPUT_LOG=1` prints the swap at which each host-frame press happened, for
converting a route. More traces:
`IMOQ_TRACE_VIF=N` (with `IMOQ_TRACE_VIF_PROG=hex`), `IMOQ_TRACE_VU_PROG=hex` /
`IMOQ_TRACE_VU_SKIP=K` with `IMOQ_TRACE_VU`, `IMOQ_TRACE_BIG=N` (oversized triangles and the
VU1 program that drew them), `IMOQ_TRACE_CLUT`, `IMOQ_TRACE_FOGCOL`, `IMOQ_TRACE_LIGHT=N`,
`IMOQ_TRACE_GS_AFTER=swap`, `IMOQ_GS_STATS=1` (primitives per VU1 program in the `--frames` report), and `IMOQ_DUMP_TEX=N` (decoded 8-bit textures as PPM).
Buffer dumps: `IMOQ_DUMP_BUF="bp,bw,psm,w,h,file;..."` (hex bp/psm) at the end of a run;
`IMOQ_DUMP_AT_TEX=tbp,psm,frame` dumps the texture and target of the first primitive using
that texture from host frame `frame` on, plus any `IMOQ_DUMP_AT_BUF` buffers.
`IMOQ_TRACE_FRAME_PRIMS=-frame` logs each draw-state change during one host frame (a
positive value selects a buffer swap instead). `IMOQ_TRACE_SCANMSK` logs SCANMSK changes,
`IMOQ_DUMP_VU1_MICRO=file` writes VU1 microcode at the end of a run.

Reference screenshots come from PCSX2 through `tools/pcsx2.ps1` (PINE must be enabled):

```sh
powershell.exe -ExecutionPolicy Bypass -File tools/pcsx2.ps1 -Exe 'C:\path\pcsx2-qt.exe' \
    -Iso "$(wslpath -w /path/to/game.iso)" \
    -Steps 'boot; hook; until start 0.526,0.739 188,113,2 150; shot C:\Temp\title.png; quit'
```

Saves go to `memcard/` in the working directory (override with `IMOQ_MEMCARD`), one host
file per memory-card file.

Headless runs honor `IMOQ_DUMP_FRAME=N` (writes `frameN.ppm`), and the self test
exits after `IMOQ_SELFTEST_EXIT=N` frames with its result as the exit code.

## Tools

| Script | Purpose |
| --- | --- |
| `tools/units.py` | Retired: lists the game's translation units from the decomp's Splat layouts, which its `IMOQ` branch doesn't have (the units are in `game/units.txt`). |
| `tools/probe.py [--target windows]` | Retired: compiles every unit of a matching decomp tree (`IMOQ_DECOMP=` a checkout of 10745d3d) and groups the errors. |
| `tools/gen_sdk_stubs.py` | Regenerates `port/ps2/sdk_stubs.generated.cpp` after you implement SDK functions. |
| `tools/fetch_toolchain.sh` | Installs llvm-mingw. |
| `tools/item_db.py [out.html]` | Builds the item lookup page (`build/item_lookup.html` by default) from the decomp's tables: every item, weapon and armor with its stats, skills and where it comes from (shops, treasure by server, element and depth, goddess statues, Data Drain, trades, time-trial prizes). Uses `tools/item_lookup.template.html`. |
| `tools/symbolize_log.py` | Symbolizes crash/`ABRT` logs per thread. |
| `tools/vu_profile.py` | Charges `vu_bench` CPU samples (`VU_BENCH_PROFILE`, `VU_JIT_MAP`) to VU instructions and pipeline stages. |
| `tools/field_weather.py` | Lists the keyword combinations that make a field with rain, snow and so on (finding weather to test). |
| `tools/ccs_extract.py` | Extracts paletted textures from the CCS files of Vol. 4's disc image (`--list` lists a file's textures). |
| `tools/make_icon.py` | Makes the Windows icon from Kite's party portrait on Vol. 4's disc (the build runs it when `IMOQ_ICON_ISO` is set). |
| `tools/scenarios/` | `IMOQ_INPUT` scripts for headless regression runs (see its README). |
| `tools/make_motion_kit.py` | Cuts a motion kit's clips file out of an animation library's .glb (the rig and the clips named, no mesh): how `studio/kits/universal/universal.glb`, the kit built into the Studio, is made from Quaternius's Universal Animation Library. |
| `tools/profile_report.py` | Summarizes `IMOQ_PROFILE`/`IMOQ_PROFILE_WALL` samples by function or stack. |
| `tools/vu_bench/` | `vu_bench` target: replays VU1 program runs captured with `IMOQ_VU_CAPTURE=file` (`IMOQ_VU_CAPTURE_FROM=swap`, `IMOQ_VU_CAPTURE_COUNT=N`) through the interpreter alone; times it and checks results against a reference (`--write ref.txt`, then `--check ref.txt` after a change). |
| `tools/audio_test/` | `audio_test` target: `audio_test SNDDATA.BIN out.wav seconds seq <ofs> <hdSize> <sq1> <sq2> <sq3> <bdSize>` (an `SQ_LOAD` entry) or `... se <program> [notes]` (the common effects bank) renders through the sound emulation. |
| `tools/pcsx2.ps1` | Drives PCSX2 over PINE for reference screenshots and scripted input. |
