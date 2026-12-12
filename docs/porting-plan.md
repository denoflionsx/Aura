# Porting plan

Aura turns the decompilation of the four *.hack* games (IMOQ_Decomp) into a native 64-bit Windows
and Linux game. It began with *INFECTION*'s 100% matching decompilation, which much of this plan
describes, and moved to the decomp's 4-in-1 `IMOQ` branch, which isn't a matching one, in December
2026 ([super-rom.md](super-rom.md)). The game's code is now the port's own tree, `game/`. It is a
**source port**: the game's C/C++ is recompiled for x86-64, and everything it linked from Sony's SDK
is replaced by a PC implementation. This follows the projects below rather than static recompilers
(PS2Recomp, rac-rs), which translate MIPS binaries because they have no source.

| Project | What we take from it |
| --- | --- |
| [Ship of Harkinian / libultraship](https://github.com/HarbourMasters/Shipwright), sm64-port | Keep the decomp as the reference; port by replacing the console SDK with a PC library; game changes go behind `#ifdef`s that leave the console build matching. |
| [OpenGOAL](https://github.com/open-goal/jak-project) | PS2 specifics: a C++ "kernel" for threads and heaps, Sony library replacements (`game/sce`), the IOP driver rewritten rather than emulated, assets read from the user's own disc. |
| [rac-rs](https://github.com/AsobiCodes/rac-rs) | Verification by replaying inputs and comparing game memory between versions. |
| [Perfect Dark port](https://github.com/fgsfdsfgs/perfect_dark) | Getting a decomp running before solving every 64-bit problem, then fixing data-layout issues per loader. |

## Architecture

```
game/src/{source,system}          game code (from the decomp), with the port's changes in it
port/include/                     shims for the decomp's libc headers, prelude, renames
port/ps2/                         PS2 SDK + hardware replacement ("ps2rt")
  kernel.cpp                      EE threads/semaphores/interrupts (single-runner scheduling)
  memory.cpp                      guest arena below 2 GiB (EE RAM, stacks, scratchpad)
  libvu0.cpp                      VU0 macro library in C++
  cdvd.cpp, sifdev.cpp            disc and file I/O from the user's ISO
  dma.cpp, gs.cpp                 DMA chains -> VIF1/GIF -> GS model
  libgraph.cpp, libgifpk.cpp      libgraph/libgifpk (ported from the decomp's matched SDK code)
  libpad.cpp                      DualShock 2 fed by the host
  runtime_symbols.cpp             linker/MW runtime symbols, overlay buffers, guest malloc
  sdk_stubs.generated.cpp         every other SDK function, logging on first call
port/host/                        SDL3 (default) or headless backend
port/main.cpp                     host loop: vblank -> present at the NTSC field rate
port/selftest.cpp                 EE program used while the game isn't compiled in
```

### Decisions already made

- **64-bit only, Windows and Linux.** Built with clang everywhere (llvm-mingw on
  Windows) because the decomp's headers use GNU extensions and `__int128`.
- **Pointers stay 64-bit; memory the game can DMA stays below 2 GiB.** DMA tags
  carry 31-bit addresses and the game casts pointers to `u32`. Linux links
  non-PIE and allocates EE RAM and EE thread stacks with `MAP_32BIT`. Windows
  links without large-address awareness, so the whole process is below 2 GiB.
- **Single-runner EE scheduling.** Each EE thread is a host thread, but only
  one runs at a time, switching at kernel calls by PS2 priority rules. The game
  keeps the ordering guarantees it had on one core.
- **Overlays are linked statically.** GCMN/DEMO/DESKTOP/TOPPAGE code is all in
  the executable; `mwLoadOverlay()` still reads each PRG, into a scratch buffer.
- **The heap is the game's own.** `ccHeap::InitFirst()` runs unchanged:
  `_end`/`_stack_size` are absolute symbols and its `malloc` goes to EE RAM.
- **Renderer route: interpret GS packets first.** The GS model consumes the
  game's real DMA/GIF traffic. Swap hot paths to direct renderer calls later
  (libcc3d/sysdl level) once the picture is right.

## Measured blockers

`tools/probe.py` compiles every game unit for a target and groups the errors
(a full report goes to `build/probe-<target>.md`). Started at 3 of 165 units
compiling on both targets. **All 216 game units (including data-only ones), plus the port's 2 glue units, now compile on Linux and Windows.**

| Blocker | Scale | Fix |
| --- | --- | --- |
| `typedef char check_size_X[...]` layout asserts | 597 asserts | **Done:** each raw typedef is guarded with `#ifndef PC_PORT` (or upstream's `#ifdef __MWERKS__`). Not a shared macro header: extra includes across a unit perturbed MWCC's literal order (`ccDtMenu::SystemMenu`) even with identical tokens. |
| `long` used as a 64-bit type | ~1,400 declarations + literals | **Done upstream** (`6f834c97`): `slong`/`ulong`, `u128` and `(slong)1 << n` in `include/types.h`; long long on modern compilers, so 64-bit on Windows too. |
| Pointer to `u32`/`int` casts | ~470 casts | **Done upstream** (`6f834c97`): `spointer`/`upointer`/`usize`, pointer-sized on modern compilers. Lossless on PC because every game address stays below 2 GiB. |
| MIPS / VU0 inline asm | 142 statements, 64 files | **Done:** 128 idiom sites use `portability.h` macros (`VU_STORE_VF0`, `SQ_ZERO*`, `VU_FTOI*`, `VU_ITOF0`); the 14 halts use upstream's `CC_HALT()` that expand to the original asm on PS2. One-offs have C++ under `#ifdef PC_PORT`: `ccCoord::_SetLWMatrix` (VU0 matrix chain), `ccMorpher::Modify` (MMI morph blend), `ccApplyMatrixFTOI0`, and three smaller sites. Untested against hardware results. |
| VU0 microprograms (`vcallmsr`) | `_ccCheckBoundingBoxEx` (entry points 0xF8 and 0x0) | Calls `PC_VU0CheckBoundingBox` (port/ps2/vu0_micro.cpp), currently a stub reporting every box visible. Port the microcode from the `vu/_vif_0` blob. |
| MWCC dialect | 9 units, ~25 errors | **Done:** `ARRAY_COPY` for Metrowerks array assignment, braces around a case that declares an initialized local, an explicit `(void*)` cast, `PC_PORT` branches for `operator new(size_t)`/`malloc` in sysmem and for `msl_vector.h`'s newlib stderr, and a newlib-style `abs` in port/include/stdlib.h. |
| Data still in assembly | **Done upstream** (IMOQ_Decomp `ea519a26`): the game link needs no more decomp data | Port: load the 4 `vu/` databin assets (VU0 init list/microcode, two fonts) from the user's disc. |
| Binary assets and allocator | 4 `vu/` databin symbols; the game's global `operator new` | **Done:** port/ps2/exec_assets.cpp reserves the symbols and fills them from SLUS_202.67's `main` section at startup. sysmem.cpp's allocator is `ccGameOperatorNew`/`Delete` under `PC_PORT`; port/game/allocator.cpp sends EE-thread allocations to the game heap and everything else to the host heap (delete by address). |
| 64-bit game heap | `ccHeap`/`ccHeapFree` headers | **Done:** under `PC_PORT` the links are `ccHeapLink<T>` 32-bit guest addresses, so the headers keep the 16-byte layout sysmem.cpp's constants (`0x10`, `0x1F`, `0x20`) assume. |
| Null-pointer reads at boot | `saveData` before mother.cpp allocates it | **Done:** zeroed scratch storage under `PC_PORT` (the PS2 reads and writes low memory there). Expect more of these. |
| Windows one-definition conflicts | shadow's inline `ccLight` copies, `ccDistantLight`'s hidden destructor | **Done:** `PC_PORT` conditions in libcc3d.h give every unit the same class (COFF rejects strong/COMDAT duplicates that ELF tolerates). |
| Raw hardware registers | `system.cpp`, `mpeg.cpp` defines | **Done:** `PC_HW_REG(T, addr)` proxies under `PC_PORT` call port/ps2/hwregs.cpp: GS privileged registers, timer 0 (H-blanks from host time), DMA channel registers (a `CHCR` start runs the chain and raises the channel interrupt), `D_STAT`/`D_ENABLE`, IPU (idle). |
| DMA-visible memory below 256 MiB | `DmaAddr` masks to 28 bits | **Done:** guest arena at a fixed low address (reserved in a priority-102 constructor, before SDL or drivers can take the range), image base 0x400000 on Windows, segment bits stripped in `dma_address_to_host`. The EE scratchpad is real memory mapped at `0x70000000`. |
| Hardware structs with pointer fields | `sceDmaTag` | **Done:** `next` is `PcGuestPtr` and `p[]` 32-bit under `PC_PORT` (`include/pc_guest_ptr.h`), keeping the 16-byte tag the DMA walker reads; the game heap's links use the same type. |
| Local partial class definitions | `main.cpp`'s `ccTscb` stub | **Done:** uses `thread.h`'s class under `PC_PORT` (the stub put `tid` at offset 4). Expect more such stubs. |
| EE interrupt and scheduling semantics | port/ps2/kernel.cpp | **Done:** per-thread interrupt enable (the EE saves it with each thread), pending interrupts delivered when enabled or at `EIntr`, rescheduling after every wakeup/signal, fixed-size handler tables, and kernel locks that force host-heap allocation. |
| SDK functions | **Done:** `sceMSIn_*` (port/ps2/libmsin.cpp), `sceMpegCreate`/`AddCallback`/`AddStrCallback` with decoder state but no decoder yet (port/ps2/libmpeg.cpp; movies end immediately), `sceVu0CameraMatrix`, `sceVu0ITOF4Vector`, and `sceCdStInit` retyped to upstream's `upointer`. | `sifDmaFalse`/`sifRpcFalse` are game variables in sndlib's assembly BSS, part of the data work. |
| Calls through Metrowerks-mangled names | 14 (`CalcBattleDamage__6ccChar…`, `ChangeTex__7ccModel…`, …) | **Done:** port/game/mwcc_member_glue.cpp defines each `extern "C"` MWCC-mangled name and forwards to the member; compiled with the game's flags. New ones show up as undefined `Name__…` symbols at link. |
| Metrowerks C++ library vector | `std::vector` in `msl_vector.h` (mailer, audio, webnews, acces) | **Done:** MSL stores elements as 4-byte words (pointers truncated, and `operator[]` reads 8 bytes from a 4-byte slot on PC) and its `insert` lives in the excluded `src/msl`. A `PC_PORT` branch of `msl_vector.h` keeps the interface (raw-pointer `begin`/`end`/`insert`) with real `T` storage. |
| Itanium-ABI and newlib extras | `_ccFree`, `ccDrawElement::Draw`, `strupr`/`strlwr`, `_impure_ptr` | **Done:** port/game/abi_glue.cpp (an external `_ccFree`, since clang expands `ccBltGrp::operator delete` in callers while MWCC used a deleting destructor; a trapping `ccDrawElement::Draw` for the vtable clang emits) and port/ps2/libc_extras.cpp. |
| Game `operator new`/`delete` | sysmem.cpp | Replaces the global allocator on PC too, so host C++ code allocates from the game heap and anything allocated before `ccHeap::InitFirst()` breaks. Route host allocations around it before the game links. |
| Raw hardware addresses | ~60 literals (`0x1000xxxx` DMA/VIF regs, `0x11000000` VU mem, `0x12000000` GS) | Route through port functions (`ps2::` register accessors). |
| Hardware structs with pointer fields | e.g. `sceDmaTag.next` | Keep 32-bit fields on PC (`u32` + guest address). |
| Data files with embedded 32-bit pointers or offsets | per loader | Fix up at load time into 64-bit structures, as the N64 ports do. |
| MWCC vtable layout | 13 headers with virtual classes | Only matters where binary data maps onto those classes; audit loaders. |
| Overlay BSS reset | 4 overlays | PS2 re-zeroes an overlay's BSS on every load; give each overlay its own section and zero it in `mwLoadOverlay`. |

IMOQ_Decomp's own `configure.py --modern` build (current GCC for the R5900) shares these
goals, and upstream now carries the type work (`include/types.h`), the `__I_nop` and
`ee_stdarg.h` branches, and `#ifdef __MWERKS__` guards. The port adds only `PC_PORT`
guards, `portability.h` (asm idioms, `ARRAY_COPY`) in the 50 files that use it, and
hand-written PC blocks.

The decomp source changes have to keep the PS2 build matching. Two ways to
organize them:

1. **Upstream portability changes into IMOQ_Decomp** (recommended). `PC_PORT`
   guards and macros that expand to the original text keep `ninja`'s five
   checksums, so one source tree serves both. Keep includes out of widely used
   headers: MWCC's literal order is sensitive to a unit's include structure.
2. **A `pc-port` branch of the decomp** carrying `#ifdef PC_PORT` patches. Less
   coordination, but it has to be rebased as the decomp's cleanup continues.

## Upstream data still needed

None for the link, as of IMOQ_Decomp `ea519a26`. With all 216 game units the game link
is missing only the 4 `vu/` databin assets (`ccInitDL_dsmS`, `ccInitDL_dsmE`, `ef12x20`,
`ef8x16`: the VU0 init display list and microcode, and two English fonts), which the
port loads from the user's executable on the disc.

What the decomp still keeps in assembly is never referenced by the PC build: two vtable
segments (clang emits its own vtables), `linker_data` and the MWCC common BSS, the
static-initializer tables (the host C++ runtime runs constructors), and 69
`INCLUDE_RODATA` literal pools (clang emits its own constants). An earlier count of 492
missing symbols came from `tools/units.py` skipping data-only units, which the layouts
list only as `type: o` object sections.

## Reference material on the `asset-research` branch

IMOQ_Decomp's `asset-research` branch (`docs/assets.md`, `tools/assets/`) documents and
round-trips the disc's formats. Useful for the port:

- Sound: `SNDDATA.BIN` HD/BD banks and SQ sequences (`sound.py`, `midi.py`), SPU ADPCM
  decoding (`adpcm.py`), and voice/BGM banks (headerless 48 kHz PCM streamed by
  `SEWORDS.IRX`, line tables in `seWavTbl`/`voicetbl`). This is what the IOP-side sound
  replacement has to play.
- Textures: CCS textures are 8-bit or 4-bit indexed (GS `0x13`/`0x14`) with linear RGBA
  CLUTs, alpha 0x80 opaque, rows bottom-up, 4-bit low nibble first: what the GS model's
  PSMT8/PSMT4 and CLUT support must cover.
- Fonts: the six `vu/` font sheets (16 cells wide, 4-bit, low nibble first); only
  `ef8x16`/`ef12x20` are drawn.
- Containers: `DATA.BIN` (19 categories of gzip CCS files), `STREAM/*.BIN` cutscenes,
  CCS chunk types and model/animation layouts, for debugging and a future native renderer.

## Integrating upstream

(The retired line's way, which built IMOQ_Decomp. Now the game is its own tree, `game/`, and
upstream's changes are merged into it: docs/building.md, docs/modernization.md.)

1. Back up local decomp work (`git stash push -u`), fast-forward IMOQ_Decomp, and
   check that the matching build passes on its own.
2. `python3 tools/decomp_migrate.py all`: size-check guards, asm-idiom macros, and
   direct `portability.h` includes. Never add that include to widely used headers;
   give such headers a local `#ifdef PC_PORT` branch instead (as `vector.h` has).
3. Replay the hand-written `PC_PORT` blocks from the stash with `git apply --3way`
   (stage the tree first); prefer upstream's side where it changed the same code.
4. Rebuild the PS2 images (five `OK`), run `tools/probe.py` for both targets, and
   prune `port/game/mwcc_member_glue.cpp` entries no unit references any more.

## Milestones

1. **Done: scaffold.** Builds on Linux and Windows. The self-test shows kernel,
   VU0, libgraph, DMA, GS and presentation working, and `ctest` runs it headless.
2. **Done: compile.** `tools/probe.py` reports 168/168 on both targets.
3. **Done: link.** `IMOQ_BUILD_GAME=ON` produces `imoq` on Linux and `imoq.exe` on
   Windows. Run with `--iso path/to/game.iso`; `port/crash.cpp` prints a backtrace on a
   fault (resolve with `llvm-symbolizer --obj=imoq`).
4. **Boot (done to the title sequence).** On Linux and Windows the game gets through disc,
   IOP, memory card, sound driver handshakes and the logo movies (skipped: no decoder yet)
   into the 3D opening, running for thousands of frames with heavy GS traffic. The screen
   is still black because almost everything is drawn through VU1 microcode and only flat
   sprites are rasterized. Boot fixes along the way:
   - port/ps2/sound_rpc.cpp models SNDBASE.IRX (`0x12346`-`0x12349`): bank loads
     (`0x9210`, `0x9310`) reply with the body size the game polls for; no audio yet.
   - port/ps2/libmc.cpp: a memory card in `memcard/` (or `$IMOQ_MEMCARD`) on port 0.
   - Game units build with `-fno-delete-null-pointer-checks -fwrapv`: the game calls
     members through null (`noteRoot->DelAll()`), which MWCC compiles as written.
   - The host linker owns `_end`; system.cpp (which includes sysmem.cpp) reads the PS2
     link's value as `ps2_end`, giving the full ~31 MB game heap instead of ~10 MB.
   - mpeg.cpp: `UncAddr` is the identity under `PC_PORT`, and `ccDecodeMpeg` returns
     "played" while `PC_MpegDecoderAvailable()` (port/ps2/libmpeg.cpp) is 0.
5. **Picture.** Grow the GS model: textures (PSMT8/4 + CLUT, swizzles),
   triangles, alpha, Z. Then VU1: the game uploads VU1 microcode over VIF1
   (`MPG`/`MSCAL`), which needs a C++ reimplementation of those programs.
6. **Sound and video.** SPU2 via an IOP-side replacement; MPEG/IPU cutscenes.
7. **Verify.** Record inputs and compare game state against PCSX2 frame by frame.
