# Environment variables

Every `IMOQ_*` variable the port reads, written by `tools/gen_env_doc.py` from the sources (run it again after
adding one). Most are for debugging and measurement; the ones a player might set are the flags' (first table).
A switch is on at `1`. "Read in" is the file whose code (and its comments) says what it does.

## Same as a command-line flag

| Variable | Read in | Notes |
| --- | --- | --- |
| `IMOQ_ANTI_FLICKER` | `port/host/settings.cpp`, `port/ps2/gs.cpp` | `--anti-flicker` |
| `IMOQ_ASSETS` | `port/main.cpp` | `--assets` (see modernization.md) |
| `IMOQ_AUTO_TEXT` | `port/game/debug_tools.cpp` | `--debug-auto-text` |
| `IMOQ_COOP` | `port/game/coop.cpp`, `port/ps2/display_opts.cpp` | `--coop` (see building.md) |
| `IMOQ_DEBUG_MODE` | `port/game/test_hook.cpp` | `--debug-mode` |
| `IMOQ_DEBUG_STRONG` | `port/game/debug_tools.cpp` | `--debug-strong` |
| `IMOQ_DETERMINISTIC` | `port/ps2/clock.cpp` | `--deterministic` (see building.md, modernization.md) |
| `IMOQ_DYNAMIC_TIMESTEP` | `port/host/settings.cpp` | `--no-dynamic-timestep` |
| `IMOQ_FALLBACK_LOG` | `port/ps2/gs.cpp` | `--gpu-report` (see modernization.md) |
| `IMOQ_GPU_SCALE` | `port/host/host_sdl.cpp`, `port/host/settings.cpp`, `port/ps2/gs_gpu.cpp` | `--gpu-scale` (see modernization.md) |
| `IMOQ_GS_BACKEND` | `port/host/host_headless.cpp`, `port/host/host_sdl.cpp`, `port/ps2/gs_gpu.cpp`, `port/ps2/gs_parallel.cpp` | `--gs-backend` (see building.md, modernization.md) |
| `IMOQ_HUD_SCALE` | `port/host/settings.cpp` | `--hud-scale` |
| `IMOQ_INPUT_RECORD` | `port/ps2/libpad.cpp` | `--record-input` (see building.md) |
| `IMOQ_INPUT_REPLAY` | `port/ps2/libpad.cpp` | `--replay-input` (see building.md) |
| `IMOQ_INTERP` | `port/host/settings.cpp`, `port/ps2/gs.cpp` | `--interp` (see modernization.md) |
| `IMOQ_ISO` | `port/main.cpp` | `--iso` (see building.md) |
| `IMOQ_PGS_SS` | `port/ps2/gs_parallel.cpp` | `--ss` (see building.md) |
| `IMOQ_QUICK_START` | `port/game/quickstart.cpp` | `--quick-start` |
| `IMOQ_SIM_FPS` | `port/ps2/timestep.cpp` | `--sim-fps` |
| `IMOQ_STORY_TO` | `port/game/debug_tools.cpp` | `--story-to` |
| `IMOQ_TEST_HOOK` | `port/main.cpp` | `--test-hook` |
| `IMOQ_TEX_DUMP` | `port/ps2/tex_dump.cpp` | `--dump-textures` (see modernization.md) |
| `IMOQ_TRACE` | `port/game/verify.cpp` | `--trace` |
| `IMOQ_UI_SCALE` | `port/host/settings.cpp` | `--ui-scale` |
| `IMOQ_WARP` | `port/game/debug_tools.cpp` | `--warp-to` |
| `IMOQ_WIDESCREEN` | `port/gs_parallel/gs_parallel.cpp`, `port/host/settings.cpp` | `--widescreen` (see building.md) |

## Data, saves and logs

| Variable | Read in | Notes |
| --- | --- | --- |
| `IMOQ_ASSETS_TRACE` | `port/assets/archive.cpp` |  |
| `IMOQ_AUDIO` | `port/host/host_sdl.cpp` | (see building.md) |
| `IMOQ_AUDIO_DUMP` | `port/host/host_headless.cpp` | (see building.md) |
| `IMOQ_DATA_TRACE` | `port/ps2/cdvd.cpp` | (which files a scene loads: for modders) (see modernization.md) |
| `IMOQ_DEBUG_SAVE_AT` | `port/ps2/libmc.cpp` | IMOQ_DEBUG_SAVE_AT=N: the same at game frame N (automated runs). (see building.md) |
| `IMOQ_DEBUG_SAVE_SLOT` | `port/ps2/libmc.cpp` | (see building.md) |
| `IMOQ_DISC_SPEED` | `port/ps2/cdvd.cpp` | (see modernization.md) |
| `IMOQ_LOG_NAME` | `port/crash.cpp` | IMOQ_LOG_NAME=file: another name, e.g. for a second copy of the game (online testing). |
| `IMOQ_MEMCARD` | `port/main.cpp`, `port/ps2/libmc.cpp` | (see building.md, porting-plan.md, testing.md) |
| `IMOQ_NO_LOG_FILE` | `port/crash.cpp` |  |
| `IMOQ_UNPACK_NO_STREAM` | `port/main.cpp` |  |

## Automated runs and input

| Variable | Read in | Notes |
| --- | --- | --- |
| `IMOQ_BENCH_EXIT` | `port/main.cpp` | (see building.md) |
| `IMOQ_BENCH_FRAMES` | `port/main.cpp` | (see building.md) |
| `IMOQ_BENCH_FROM` | `port/main.cpp` | (see building.md) |
| `IMOQ_BENCH_SWAPS` | `port/main.cpp` | IMOQ_BENCH_SWAPS=1: the window is in game frames (buffer swaps) instead. (see building.md) |
| `IMOQ_DETERMINISTIC_DUMP` | `port/main.cpp` | what the game was doing |
| `IMOQ_DISPLAY_HZ` | `port/ps2/gs_gpu.cpp` | (testing) (see modernization.md) |
| `IMOQ_DUMP_EVERY` | `port/host/host_headless.cpp`, `port/host/host_sdl.cpp` | (see building.md, testing.md) |
| `IMOQ_DUMP_FRAME` | `port/host/host_headless.cpp`, `port/host/host_sdl.cpp`, `port/main.cpp` | (Frame dumps for automated checks always wait.) (see building.md, testing.md) |
| `IMOQ_DUMP_LIVE` | `port/main.cpp` | (Frame dumps for automated checks always wait.) |
| `IMOQ_HASH_SWAPS` | `port/ps2/libgraph.cpp` | IMOQ_HASH_SWAPS=a,b,...: logs a hash of EE RAM at those game frames (determinism checks). |
| `IMOQ_HEAP_CHECK` | `port/game/heap_debug.cpp` | (see building.md) |
| `IMOQ_HEAP_FILL` | `port/game/heap_debug.cpp` | (see building.md, modernization.md) |
| `IMOQ_HEAP_TRACK` | `port/ps2/heap_track.cpp` | (see building.md) |
| `IMOQ_INPUT` | `port/main.cpp` | (see building.md, performance-audit.md, testing.md, ui-mods-api.md, ui-mods.md) |
| `IMOQ_INPUT_LOG` | `port/main.cpp` | (see building.md, testing.md) |
| `IMOQ_INPUT_SWAPS` | `port/host/host_sdl.cpp`, `port/main.cpp` | step however fast the port runs. IMOQ_INPUT_LOG=1 prints each press's swap. (see building.md, testing.md) |
| `IMOQ_MEM_LOG` | `port/main.cpp` | (see building.md) |
| `IMOQ_OVERLAY` | `port/host/debug_overlay.cpp` | (see building.md, modernization.md) |
| `IMOQ_PERF_LOG` | `port/main.cpp` | IMOQ_PERF_LOG=1: the overlay's counters once a second (ms per second of wall time). (see building.md) |
| `IMOQ_SCREENSHOT` | `port/host/host_sdl.cpp` | (see testing.md) |
| `IMOQ_SCREENSHOT_EVERY` | `port/host/host_sdl.cpp` | (see testing.md) |
| `IMOQ_SCREENSHOT_SWAPS` | `port/host/host_sdl.cpp` | (see testing.md) |
| `IMOQ_SELFTEST_EXIT` | `port/selftest.cpp` | (see building.md) |
| `IMOQ_SYNC_DMA` | `port/ps2/hwregs.cpp` | (a deterministic run: no host thread in the game's timing) (see building.md) |
| `IMOQ_TEST_AUTOSAVE` | `port/game/autosave.cpp` | into the first town or field, with the setting as it is (or both ways when it's off) (see testing.md) |
| `IMOQ_TEST_FACE_TALK` | `port/game/face.cpp` | (see modernization.md) |
| `IMOQ_TEST_GAMEOVER` | `port/game/debug_tools.cpp` | (see building.md, testing.md) |
| `IMOQ_TEST_MENU` | `port/game/debug_tools.cpp` | (see testing.md) |
| `IMOQ_TEST_TYPE` | `port/ps2/text_input.cpp` | IMOQ_TEST_TYPE=text: typed into the first name entry ('<': Backspace), testing (see testing.md) |
| `IMOQ_VIF_SELFTEST` | `port/main.cpp` | (see building.md) |
| `IMOQ_WATCHDOG` | `port/main.cpp` | (see building.md) |
| `IMOQ_WIN_TUNE` | `port/ps2/host_tune.cpp` | (see building.md) |

## Profiling

| Variable | Read in | Notes |
| --- | --- | --- |
| `IMOQ_INTERP_PROFILE` | `port/ps2/gs.cpp` |  |
| `IMOQ_PROFILE` | `port/main.cpp` | (see building.md, performance-audit.md) |
| `IMOQ_PROFILE_FRAMES` | `port/main.cpp` | (see building.md) |
| `IMOQ_PROFILE_FROM` | `port/main.cpp` | (see building.md) |
| `IMOQ_PROFILE_SCHED` | `port/main.cpp` |  |
| `IMOQ_PROFILE_SWAPS` | `port/main.cpp` | (see building.md) |
| `IMOQ_PROFILE_WALL` | `port/main.cpp` | IMOQ_PROFILE_WALL=path: wall-clock stacks of the EE main thread over the window. (see building.md, performance-audit.md) |
| `IMOQ_PROFILE_WALL_DMA` | `port/main.cpp` | IMOQ_PROFILE_WALL_DMA=1 samples the DMA thread instead of the EE main thread. (see building.md) |

## The GPU renderer

| Variable | Read in | Notes |
| --- | --- | --- |
| `IMOQ_GPU_DEBUG` | `port/ps2/gs_gpu.cpp` |  |
| `IMOQ_GPU_DISPLAY_CHECK` | `port/ps2/gs.cpp` | as the asynchronous display does, and read_display compares it with its read-out. (see modernization.md) |
| `IMOQ_GPU_DISPLAY_FROM_MEMORY` | `port/ps2/gs.cpp` | IMOQ_GPU_DISPLAY_FROM_MEMORY=1 (the screenshots as before 2026-11-23). (see modernization.md) |
| `IMOQ_GPU_MIXED_RELOAD` | `port/ps2/gs_gpu.cpp` | IMOQ_GPU_MIXED_RELOAD=1: a target reloads its pages an upload wrote part of (merged in memory) (see modernization.md) |
| `IMOQ_GPU_NO_SNAPSHOTS` | `port/ps2/gs_gpu.cpp` | (comparisons) (see modernization.md) |
| `IMOQ_GPU_RASTER_OFF` | `port/ps2/gs_gpu.cpp` | (see modernization.md) |
| `IMOQ_GPU_SHADOW` | `port/ps2/gs_gpu.cpp` | (see modernization.md) |
| `IMOQ_GPU_SNAPCHECK` | `port/ps2/gs_gpu.cpp` | (see modernization.md) |
| `IMOQ_GPU_SNAPCHECK_ROWS` | `port/ps2/gs_gpu.cpp` |  |
| `IMOQ_GPU_SNAPCHECK_SIZE` | `port/ps2/gs_gpu.cpp` | e.g. 128x128: log and dump only that size |
| `IMOQ_GPU_SNAPCHECK_TOL` | `port/ps2/gs_gpu.cpp` |  |
| `IMOQ_GPU_WORK` | `port/ps2/gs_gpu.cpp` | (see modernization.md) |
| `IMOQ_HMESH_WHY` | `port/ps2/gs.cpp`, `port/ps2/render_native.cpp` |  |
| `IMOQ_INTERP_COMPARE` | `port/ps2/gs.cpp` | (the same drawing again: does it depend on what's left in the targets?) |
| `IMOQ_INTERP_DUMP` | `port/ps2/gs_gpu.cpp` |  |
| `IMOQ_INTERP_DUMP_AFTER` | `port/main.cpp`, `port/ps2/gs_gpu.cpp` | the newest download, and a drawn frame always follows its interpolated one at once. |
| `IMOQ_INTERP_DUMP_FROM` | `port/ps2/gs_gpu.cpp` | (the first seq written) |
| `IMOQ_INTERP_HEADLESS` | `port/ps2/gs.cpp` | (measuring: the replays without a window) |
| `IMOQ_INTERP_HIDE` | `port/ps2/gs.cpp` |  |
| `IMOQ_INTERP_RECORDS` | `port/ps2/gs.cpp` | (debugging: screen-space strips only) |
| `IMOQ_INTERP_SHIFT` | `port/ps2/gs.cpp` | (debugging: the replayed strips 64 pixels to the right) |
| `IMOQ_INTERP_WHY` | `port/ps2/gs.cpp` | (debugging: why strips go unpaired) |

## paraLLEl-GS

| Variable | Read in | Notes |
| --- | --- | --- |
| `IMOQ_PGS_LOG_STALLS` | `port/gs_parallel/gs_parallel.cpp` | (see building.md) |
| `IMOQ_PGS_NO_PREWAIT` | `port/gs_parallel/gs_parallel.cpp` |  |
| `IMOQ_PGS_TRACE_SCANOUT` | `port/gs_parallel/gs_parallel.cpp` |  |
| `IMOQ_WS_2D` | `port/ps2/display_opts.cpp` |  |
| `IMOQ_WS_SPRITES` | `port/gs_parallel/gs_parallel.cpp` | =0: keep single-sampled sprites (comparison) |

## The built-in GS and its captures

| Variable | Read in | Notes |
| --- | --- | --- |
| `IMOQ_DIRECT_DRAW` | `port/ps2/gs.cpp` | (see modernization.md) |
| `IMOQ_DUMP_AT_BUF` | `port/ps2/gs.cpp` | more buffers at the same moment (see building.md) |
| `IMOQ_DUMP_AT_TEX` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_DUMP_BAD_AD` | `port/ps2/gs.cpp` |  |
| `IMOQ_DUMP_BUF` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_DUMP_TEX` | `port/ps2/gs.cpp` | IMOQ_DUMP_TEX=N writes the first N decoded 8-bit textures as tex_<tbp>_<cbp>.ppm. (see building.md) |
| `IMOQ_DUMP_VRAM` | `port/ps2/gs.cpp` | IMOQ_DUMP_VRAM=path writes all of local memory as a 1024x1024 PSMCT32 image (PPM). (see building.md) |
| `IMOQ_DUMP_VU1_MICRO` | `port/ps2/vif.cpp` | IMOQ_DUMP_VU1_MICRO=path writes VU1 micro memory (debugging). (see building.md) |
| `IMOQ_GS_CAPTURE` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_GS_CAPTURE_FROM` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_GS_CAPTURE_VSYNCS` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_GS_NO_DISPLAY_SNAPSHOT` | `port/ps2/gs.cpp` |  |
| `IMOQ_GS_NO_RASTER` | `port/ps2/gs.cpp` | benchmarks: everything but drawing (see building.md) |
| `IMOQ_GS_PIXEL_STATS` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_GS_SPLIT_OPS` | `port/ps2/gs.cpp` | reference runs (see building.md) |
| `IMOQ_GS_STATS` | `port/ps2/gs.cpp` | per-program stats in dump_stats (see building.md) |
| `IMOQ_GS_SYNC_DECODES` | `port/ps2/gs.cpp` | queued work still writes the texture's blocks, compare their contents instead. (see building.md) |
| `IMOQ_GS_SYNC_PARSE` | `port/ps2/gs.cpp` | (a deterministic run: what a vblank shows is fixed) (see building.md) |
| `IMOQ_GS_SYNC_UPLOADS` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_GS_THREADS` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_REPLAY_DUMP` | `port/ps2/gs.cpp` | reference IMOQ_REPLAY_FRAMES list) the first frame that differs from it. (see building.md) |
| `IMOQ_REPLAY_DUMP_ALL` | `port/ps2/gs.cpp` | every displayed frame (see building.md) |
| `IMOQ_REPLAY_FRAMES` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_REPLAY_HASH_ALL` | `port/ps2/gs.cpp` | all of local memory (see building.md) |
| `IMOQ_REPLAY_LOG` | `port/ps2/gs_gpu.cpp` | (debugging: what each replay put back) |
| `IMOQ_REPLAY_REF` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_REPLAY_STOP_REC` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_REPLAY_VRAM_AT` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_SYNC_WHY` | `port/ps2/gs.cpp` | (see modernization.md) |
| `IMOQ_TEXREP_TRACE` | `port/ps2/tex_replace.cpp` | (see modernization.md) |
| `IMOQ_TEX_IDENTITY` | `port/ps2/gs.cpp` | (see modernization.md) |
| `IMOQ_TEX_NO_RECHECK` | `port/ps2/gs.cpp` |  |
| `IMOQ_TEX_REPLACE` | `port/ps2/tex_replace.cpp` | (see modernization.md) |
| `IMOQ_TRACE_BIG` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_TRACE_CLUT` | `port/ps2/gs_memory.cpp` | (see building.md) |
| `IMOQ_TRACE_FOGCOL` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_TRACE_FRAME` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_TRACE_FRAME_PRIMS` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_TRACE_GS` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_TRACE_GS_AFTER` | `port/ps2/gs.cpp` | IMOQ_TRACE_GS_AFTER=N starts the trace after the game's Nth buffer swap. (see building.md) |
| `IMOQ_TRACE_GS_PSM` | `port/ps2/gs.cpp` |  |
| `IMOQ_TRACE_PIXEL` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_TRACE_SCANMSK` | `port/ps2/gs.cpp` | (see building.md) |
| `IMOQ_TRACE_TRX` | `port/ps2/gs_memory.cpp` | (see building.md) |
| `IMOQ_VUP_CHECK` | `port/ps2/gs.cpp` | (see modernization.md) |
| `IMOQ_VUP_WHY` | `port/ps2/gs.cpp` | (see modernization.md) |

## VU, VIF and native rendering

| Variable | Read in | Notes |
| --- | --- | --- |
| `IMOQ_LOOT_NATIVE` | `port/host/ui_mods_game.cpp` |  |
| `IMOQ_NATIVE_CHECK` | `port/ps2/render_native.cpp` | (see modernization.md) |
| `IMOQ_NATIVE_NO_CLIP` | `port/ps2/render_native.cpp` | (the clipped path by the microcode) |
| `IMOQ_NATIVE_RENDER` | `port/ps2/render_native.cpp` | (see modernization.md) |
| `IMOQ_SIDE_STATS` | `port/ps2/render_native.cpp` |  |
| `IMOQ_SKIN_CHECK` | `port/ps2/render_native.cpp` | (see modernization.md) |
| `IMOQ_SKIN_INTERP` | `port/ps2/render_native.cpp` | (see modernization.md) |
| `IMOQ_TRACE_LIGHT` | `port/ps2/vu.cpp` | IMOQ_TRACE_LIGHT=N logs VU1 lighting registers at the first N runs of 0x0a08/0x0a40. (see building.md) |
| `IMOQ_TRACE_STROW` | `port/ps2/vif.cpp` |  |
| `IMOQ_TRACE_VIF` | `port/ps2/vif.cpp` | (see building.md) |
| `IMOQ_TRACE_VIF_PROG` | `port/ps2/vif.cpp` | (see building.md) |
| `IMOQ_TRACE_VU` | `port/ps2/vu.cpp` | (see building.md) |
| `IMOQ_TRACE_VU_PROG` | `port/ps2/vu.cpp` | IMOQ_TRACE_VU_PROG=hex: start tracing at the Kth run (IMOQ_TRACE_VU_SKIP) of that program. (see building.md) |
| `IMOQ_TRACE_VU_SKIP` | `port/ps2/vu.cpp` | (see building.md) |
| `IMOQ_TRACE_VU_VF` | `port/ps2/vu.cpp` | IMOQ_TRACE_VU_VF=a,b,...: also print those VF registers. |
| `IMOQ_VU0_CHECK` | `port/ps2/vu0_micro.cpp` | (see modernization.md) |
| `IMOQ_VU_CAPTURE` | `port/ps2/vu.cpp` | (see building.md) |
| `IMOQ_VU_CAPTURE_COUNT` | `port/ps2/vu.cpp` | (see building.md) |
| `IMOQ_VU_CAPTURE_FROM` | `port/ps2/vu.cpp` | (see building.md) |

## Other tracing and checks

| Variable | Read in | Notes |
| --- | --- | --- |
| `IMOQ_AMBIENT` | `port/host/settings.cpp` |  |
| `IMOQ_AUTOSAVE_TRACE` | `port/game/autosave.cpp` | (see testing.md) |
| `IMOQ_BASE_ROUNDTRIP` | `port/assets/archive.cpp` | (see performance-audit.md) |
| `IMOQ_CAMERA_CHECK` | `port/ps2/gs.cpp` | IMOQ_CAMERA_CHECK=1: the camera's matrices rebuilt at both ends against the frames' own, logged |
| `IMOQ_CLUT_CHECK` | `port/ps2/gs.cpp` | IMOQ_CLUT_CHECK=1: palettes loaded from uploads compared with memory's (see modernization.md) |
| `IMOQ_CONFIG_PATH` | `port/host/config_file.cpp` |  |
| `IMOQ_DIV_LOG` | `port/crash.cpp` | (see modernization.md) |
| `IMOQ_EE_RAM_MB` | `port/ps2/memory.cpp` | EE RAM in MiB (default 128, 32 to 192): the game heap's room (see building.md, modernization.md) |
| `IMOQ_EXIT_AT_SWAP` | `port/main.cpp` | (tools: end at a game frame) |
| `IMOQ_KICK_WHY` | `port/ps2/render_native.cpp` |  |
| `IMOQ_PACKET_CENSUS` | `port/ps2/packet_census.cpp` | IMOQ_PACKET_CENSUS=1: what the GS gets that isn't a record, logged at exit (see modernization.md) |
| `IMOQ_SERVER` | `port/game/quickstart.cpp` |  |
| `IMOQ_SETUP_TEST` | `port/host/host_sdl.cpp` | its volume's row), with a screenshot of the screen (setup-screen.bmp) before it. (see desktop.md, testing.md) |
| `IMOQ_SMESH_AT` | `port/ps2/gs.cpp` | in a frame between, logged with what's in it, the first time each tag is seen there. |
| `IMOQ_SMESH_STILL` | `port/ps2/gs.cpp` | (experiment: the frame's own pose, no motion) |
| `IMOQ_SMESH_TINT` | `port/ps2/gs.cpp` | (plain strips: paired yellow, unpaired blue) |
| `IMOQ_TRACE_DMA` | `port/ps2/dma.cpp` | (see building.md) |
| `IMOQ_TRACE_KERNEL` | `port/ps2/kernel.cpp` | (see building.md) |
| `IMOQ_TRACE_MPEG` | `port/ps2/libmpeg.cpp` | (see building.md) |
| `IMOQ_TRACE_SND` | `port/ps2/sound_rpc.cpp` | (see building.md) |
| `IMOQ_UI_MOD` | `port/host/ui_mods.cpp` | IMOQ_UI_MOD=dir[;dir...]: mod folders of UI scripts loaded besides the mods folder's (testing a mod) (see performance-audit.md, testing.md, ui-mods-api.md, ui-mods.md) |
| `IMOQ_VK_DEBUG` | `port/vk/vk_context.cpp` |  |
