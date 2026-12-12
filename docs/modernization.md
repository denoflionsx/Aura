# Modernization history

This design log describes the old `modern` branch and its original runtime. For the current port, see [Aura architecture](porting-plan.md) and [Building Aura](building.md). For making mods, see the wiki's [Models](../site/wiki/Models.md) and [Texture packs](../site/wiki/Texture_packs.md), and [custom player models](custom-models.md).

The port runs the decompiled game on a PC by emulating what it expected of a PS2: 32 MB of EE
RAM below 2 GiB with 32-bit guest pointers, EE threads and interrupts, DMA chains through VIF1,
VU1 microcode and the GS rasterizer, the IOP and SPU2, memory-card saves, the vblank as the
game's clock. This plan replaces that emulation with proper ports of the same behaviour: the game
does what it did, but natively, and in the end its assets are converted to modern formats and
drawn by a modern renderer instead of an emulated PS2 pipeline.

Behaviour stays the game's: every step is checked against the current build (milestone 0) before
the old path goes. Visuals stay faithful by default; a modern look is an option.

The branch starts from `main`. After a handful of milestones (0 to 3) the gains are weighed
before going on with the whole conversion.

## Milestones

0. **A verification harness.** Deterministic scripted runs over a set of scenarios (boot, the
   title, a town, a field, a dungeon fight, a scripted event), each writing a per-frame digest of
   the game's state and screenshots at chosen frames, and a comparison that reports the first
   frame two builds differ. In CI, headless. Every later step is proven against it.
   *Built:* `--deterministic` (`IMOQ_DETERMINISTIC=1`) makes a run go the same every time:
   - a virtual clock (`port/ps2/clock.h`) that advances one field per vblank, for timer 0, the
     kernel's timed waits, disc streaming and the audio position;
   - the next field only once the game is ready for it (it waits for a vblank again, or every EE
     thread waits), with the display read, the clock advanced and due timers readied at that
     safe point, before the vblank;
   - DMA and GS parsing on the caller, no movies, and pad 1 always plugged in.
   `--trace F` (`port/game/verify.cpp`) writes the game's state each frame: the scene, Kite, the
   party, the enemies, gimmicks and NPCs, the event flags, the menu, as the game sees them (not
   raw memory, so a build laid out differently still compares). `tools/verify.py` runs five
   scenarios (the title, a new game, a town, a dungeon by the warp, a story event with its Data
   Bug) and compares two builds' traces and screenshots; `selfcheck` runs one build twice. The
   scenarios need the user's disc and a memory card with a save in The World, so the harness runs
   locally, not in CI. All five match run to run, also five at once.
   Making runs deterministic found and fixed a race in every build: the vblank woke a thread
   waiting for it before the interrupt handlers ran, so the game's frame counter raced the code
   reading it; now the handlers run first, as on the PS2.
1. **CPU and compiler quirks as plain C++.** R5900 division (the SIGFPE fix-up) as explicit
   code at the sites; the code needing `-fwrapv` and null member calls fixed; an audit of casts
   and member-linked lists that assume MWCC's layout (its vtable last: three crashes so far); the
   VU0 macro layer (`sceVu0*`) native, without the asm-shaped `VU_OP`/`VU_LOAD` macros.
   *Built:*
   - **Division by zero:** `IMOQ_DIV_LOG=1` lists every site the R5900 fix-up (the SIGFPE handler)
     serves; across the five scenarios there is one, the camera shake (`0x10000 / vibrateCycle`
     with no shake set up), now explicit code (`PS2_DIV` in `portability.h`: the R5900's quotient
     for a zero divisor). The handler stays, logging, for paths the scenarios don't reach.
   - **Undefined behaviour:** `IMOQ_CENSUS=ON` builds the game with the undefined sanitizer, its
     vptr check (the game with RTTI) and no `-fwrapv`; run over the scenarios (in normal mode: a
     census build stalls the deterministic pacing) it found 13 sites, each ported to defined C++
     doing what the game did: member calls through null (`noteRoot->DelAll()`), the layer list's
     head taken for a layer (`ccLayer::Add`, `Del`), left shifts of negative values, a chunk
     name's slot and `protectArea` cleared past their arrays (as their bytes, as before), the
     closed menu's -1 index, `memcpy` with null pointers and size 0. No signed overflow and no
     layout miscast showed. The game builds without `-fwrapv` and
     `-fno-delete-null-pointer-checks` now.
   - **The layout audit:** the classes whose base sits after the vtable on PC (ccChar's, ccCoord's,
     ccAnimateObject's, ccPartList's derived classes), the casts to them from untyped storage
     (thread parameters, `param[]` slots, `void*`), and the classes linking a member into a list:
     every case is safe or was fixed (the three crashes so far).
   - **VU0:** the macro layer was C++ already (`libvu0.cpp`; the asm-shaped macros are only in the
     decomp's copy of Sony's library). The two VU0 microprograms the game runs (the bounding-box
     checks, normal and shadow) are C++ now, step for step with the VU's float rules, keeping VF21
     between calls as the shadow program's retail quirk needs; `IMOQ_VU0_CHECK=1` runs the
     interpreter beside them (no difference in the scenarios).
   - **Result:** all five scenarios the same as milestone 0, every frame and screenshot.
2. **Native pointers and memory.** `PcGuestPtr` and pointer-in-`int` fields retired; the game
   heap an ordinary allocator with the same behaviour, not a carve-out of emulated EE RAM; the
   below-2-GiB rules dropped once nothing addresses memory through DMA (after milestone 5).
   *Built so far* (the part that doesn't wait for milestone 5):
   - **The scratchpad** is an ordinary 16 KB block of the guest arena (`ps2::scratchpad()`,
     `PC_Scratchpad()` for the game's `spadAdrs`), not a mapping fixed at the PS2's `0x70000000`.
   - **The heap's headers** hold native pointers (`PcGuestPtr` is gone from `sysmem.h`): a block's
     header is 0x20 bytes, named once in `sysmem.cpp` (`PC_HEAP_HEADER`) where the code had 0x10.
   - **New blocks are cleared.** The game's heap never cleared, so code reading memory it never
     wrote saw whatever the layout left there; the new headers moved blocks, and the dungeon
     scenario changed. Found with `IMOQ_HEAP_FILL=B` (each new block filled with byte B; a run that
     differs from the cleared one reads memory it never wrote):
     - The warp (`--warp-to`) took a room's height from `DUNGEON::pos`, which the game sets only x
       and y of: every build so far reached the dungeon scenario's room with Kite at a NaN height
       and the room not drawn. The warp now puts z at 0, as the game's own room changes do.
     - A town NPC with a route faces `nextPos` before it's set (`ccRtownPC`'s constructor): retail
       behaviour, now a heading from zeros whatever the layout.
     The trace now prints the gimmicks' and NPCs' hash it computed (only their counts showed), so
     it sees the town NPCs.
   - **Result:** all five scenarios the same as milestone 1 apart from the fixed warp (the
     dungeon room drawn now). Under a 0xFF fill, the first difference is in the town NPCs, every
     scenario.
   - **EE RAM past 32 MiB.** The heap is still a carve-out, but of a larger block: 128 MiB by
     default (`IMOQ_EE_RAM_MB`, 32 to 192, less when the addresses below 256 MiB can't hold it),
     `ccHeap::InitFirst` sizing the heap from it as it did from the PS2's 32. The arena is found
     in 1 MiB steps above the executable, and the Windows build moves its debug information to
     `imoq.debug` (mapped with the image it took about 70 MiB of that range). All five scenarios
     the same at 32 and 128 MiB.
   *Waits for milestone 5:* the DMA tags' 32-bit `next` (`libdma.h`, the last `PcGuestPtr`), the
   28-bit DMA address masks, and the heap and every buffer the game DMAs from being in the
   guest arena below 2 GiB; the heap becomes a host allocation once nothing reaches it by DMA.
3. **A native task system in place of the EE kernel.** The game's threads (`ccTscb`, `Breath`)
   on a native cooperative scheduler; interrupt handlers as per-frame callbacks; no handler ever
   runs on another host thread.
   *Built:*
   - **One host thread for the game.** The game's threads were host threads passing a token; now
     they are fibers (`port/ps2/fiber.h`: ucontext on Linux, the system's fibers on Windows, their
     stacks still below 2 GiB) switched by a scheduler on the game's host thread. The EE kernel's
     calls stay the interface (the game calls `CreateThread`, `WakeupThread`, `WaitSema`), with
     the same scheduling rules; a switch is a fiber switch, not a host thread handoff (50-70 us on
     average each, some 80,000 per scenario).
   - **Interrupt handlers on the game's thread only.** Another host thread (the DMA thread's chain
     ends, the host loop's vblank) posts its interrupt; the game's thread delivers it at its next
     delivery point: any kernel call, EIntr and EnableIntc, the waits for the vblank and for DMA,
     or the scheduler when every thread waits. A handler never runs beside game code now. Each
     posted interrupt runs its handlers once, as each did on the raising thread.
   - **The vblank in the game's timeline.** The GS's field bit and VSINT flip as the game takes
     each vblank, just before its handlers (`gs::field_flip`), not when the host's refresh came:
     the movie player's handler alternates on the field it reads. The flip happens even while
     interrupts are held off, as a polled register would show it.
   - **A wait for an interrupt with no SDK call in it** (`while (voBuf->count) {}`, the movie
     player waiting for its last pictures' DMA interrupts) only worked because handlers ran on
     another thread; it is a delivery point now (`PC_InterruptPoll`). The game's other loops on
     state its handlers write (`dma1trans`, `frameRateCnt`, the movie's buffers) call the SDK
     already. The display list's callbacks (patching the next segment) run in the VIF1 handler as
     before; the chain waits for it, as it did.
   - **Result:** all five scenarios the same as milestone 2, every frame and screenshot, about 2%
     faster in a deterministic run; in normal mode the movies, the title, a town, the dungeon, the
     event and a new game make the same progress as milestone 2. Windows runs the same way.
4. **Time apart from the refresh rate.** A fixed simulation tick with interpolated rendering.
   *Plan:* the game already runs on a fixed tick: `ccSystem::Ctrl` ends each frame by waiting
   `frameRate` fields (2 in the field and battles, 1 in menus) and swapping. Only about 35 places
   scale by the frame rate; the field's logic steps a fixed amount each frame, so the tick can't
   simply go to 60 Hz. Rendering is interpolated instead, at the level every 3D draw now passes
   through: `gs::draw_strip` (static, clipped, lit and skinned meshes, effects, shadows). Strips
   are matched between consecutive frames by a key (the primitive, its vertex count, its
   context's texture, its texture coordinates divided by Q, which stay a mesh's as it moves):
   97-100% match in the event and a town (the rest are strips whose texture coordinates change,
   animated water, drawn where they are).
   *Built (`--interp`, `IMOQ_INTERP=1`; the GPU renderer presenting):* the GS thread keeps each
   frame's commands (everything between two buffer swaps) and its strips; at the swap the frame
   is composed and held, and when the next frame's first command comes (or the next field) the
   commands run again from the GS state the frame started from (registers, the GIF paths, the
   vertex queues, the CLUT and a transfer in progress), every matched strip halfway between where
   it was and where it is. That image is composed and presented first, the held frame at the next
   field (the host presents from a queue: each frame at least once, in order): 60 fps motion for
   the 30 fps game, a field later. A frame drawn in one field (menus) isn't interpolated. The 2D
   (sprites, the HUD) and anything not a strip are drawn as they are. The cost: the frame's GS work
   twice (a town on Windows: the GS thread 336 -> 653 ms a second, still 30 game fps).
   Screen-space blending seamed where clipped geometry can't be matched (the camera turning:
   the floor near the camera clipped differently each frame, its neighbours moved halfway).
   *At the record level:* the static meshes (the world) are interpolated before they're drawn: as
   the DMA thread runs a static mesh record it finds its partner among the frame before's (the
   same mesh data, the origin nearest on the screen, within 64 pixels), and runs the mesh again
   at the matrix halfway between (clipped if either frame's was), VU1's registers and data memory
   and VIF1's state saved and restored around it, its strips captured (`emit_strip`) and handed to
   the GS as `Cmd::ALT` after the record's own strips, which carry its tag; the replay draws those
   in place of the tagged ones. Clipping happens on the geometry between, so the world fits
   together. Skinned models, effects and shadows still blend in screen space. Frames are the
   chains the game sends (`PC_RenderFrame` in `ccSystem::Ctrl`). Cost with the camera turning
   (a town on Windows): the meshes drawn twice (about 70 us each, about 8 ms a frame on the DMA
   thread), the GS thread 413 -> 693 ms a second.
   A strip whose key occurs once in both frames pairs for certain (a character's parts, whose
   limbs bend as they animate): any bend, up to 128 pixels; repeated keys keep the limits. The
   replay reuses each strip's context and GPU state as the frame resolved them (resolving them
   again, texture lookups and syncs, was 6.3 of the replay's 7.1 ms of strips a frame on Aqua
   Field): with --interp there, the GS thread 590 ms a second (400 without), 30 fps.
   *Any fraction, any display:* a static mesh with a partner is now handed to the GS as it is
   (`gs::draw_hmesh`: its vertices in model space with what the executor gave each, colour, ST
   over Q and Q's base, the strip break; a lit mesh's colours as the executor sent them, one
   vertex out per vertex in; both matrices and the fog), and the replay draws it at its fraction:
   the matrices blended, each vertex transformed, the triangles clipped at the near plane in clip
   space and divided (the GPU's scissor does the screen's edges). No second executor run, no VU
   state saved. Strips blend by the fraction too. After a swap the GS draws as many frames between
   as the display shows in the frame's time (60 Hz: one, 75 Hz: two, 180 Hz: five), no more than
   half its frame's time allows (a replay about 6 ms in a town turning: two), each composed with
   the time it's due (`gpu::set_show_time`), the frame itself last; the host presents again at
   the display's refresh between fields (`host::present_until`, the display's rate read each
   second, `IMOQ_DISPLAY_HZ` to force one) and shows the newest frame that's due. A replayed strip
   marks what it writes once, by its box (6.3 -> 0.2 ms of state, 4.9 -> 3.7 ms of strips).
   *Skinned models at the record level:* a character's blocks (`mc03m`, one bone; `mc03b`,
   blended) keep each vertex's position in clip space as the program computes it (local-screen
   times the bone, or times the blended position: what it divides by w). A model, from its
   `mc03_SetParam`, pairs with the frame before's that has the same bone count and the same first
   block (its vertex count and texture coordinates), the origin nearest on the screen within 128
   pixels, then block k with block k; a paired block that moved goes to the GS as `draw_smesh`,
   both frames' positions per vertex, its own strips tagged, and the replay blends the positions
   in clip space, clips at the near plane and divides, as a static mesh's matrices. Colours are
   the frame's own, FOG the model's as the GS has it. In a town walking and turning, 99.6% of the
   blocks pair and the frames between show Kite whole (so did screen-space blending on this walk:
   what changes is a model cut by the near plane, and models whose strips repeat, now paired by
   model rather than by screen distance); the GS thread's time the same within noise. Found on the way: a block's
   tag carries no PRIM, so the replay took the type from the PRIM register as it stood, not always
   a strip, and cut some blocks into triangle lists (shards); a skinned block is drawn as a strip.
   `IMOQ_SKIN_INTERP=0` blends them in screen space again, `IMOQ_SKIN_CHECK=1` compares the kept
   positions with the program's output.
   Next: a replay at the GPU level (the frame's draw lists kept, positions blended in the vertex
   shader) for 180 Hz's five.
5. **Rendering at the game's level.** A render-command layer under `ccModel`, `ccObj`, `ccEff`,
   layers, sprites and fonts, on a modern GPU backend; the GS/VIF/VU1 emulation retired one
   subsystem at a time, each diffed against the old path.
   *Plan:* the game's 3D runs on VU1 microcode (`game/src/system/ccInitDL.dsm`): static models
   (`mc01`/`mc02`, most of the runs), skinned models (`mc03`), effects (`mc_DrawEff`) and
   shadows (`mc_DrawShadow1-3`), set up by `mc_SetMatrix`/`mc_SetObjParam`/`mc03_SetParam`;
   sprites, fonts and screen effects are GIF packets straight to the GS.
   - Stage 1: a render-command layer. The game's draw code (`libcc3d`, `libccs2`, `shadow`, the
     sprites and fonts) emits commands (a mesh with its matrices, material and lighting; a
     sprite) instead of VIF packets; a first executor does in C++ what the microcode did and
     feeds the GS emulation, so the harness proves each draw family the same, frame for frame,
     as its VIF/VU1 path goes.
   - Stage 2: an SDL_GPU executor of the same commands, with textures by identity (their
     chunks, not GS memory), the framebuffer effects as render targets; then the GS emulation
     and its VRAM model go, and with the DMA the below-2-GiB rules (milestone 2's rest).
   *Built:*
   - `game/`, the branch's own source tree (the harness: the same as milestone 3).
   - The render-command layer's carrier: a record in the layer's display list, run through a
     PC-only VIF1 command (0x0F, a native call), so it keeps its place in the lists and the depth
     sort (`port/include/pc_render.h`).
   - The first family: static unlit meshes wholly inside the view (`mc_DrawTriFast`, about 85%
     of the static meshes in a town) from `ccModel::Draw` as records, drawn by
     `port/ps2/render_native.cpp` on the VU's float rules. It leaves VU1's memory, VIF1's
     registers and its double buffer as the packets did: retail meshes without normals take
     their strip flags from what an earlier mesh's unpack left in VU1 memory.
     `IMOQ_NATIVE_RENDER=0` builds the packets as before. The five scenarios: the same, every
     frame and screenshot.
   - Clipped static meshes too (`mc_DrawTriSFast` and its clipper, `mc_ScissorTriPolyXYZ` and
     `mc_ScissorTriPoly`): the guard-band test on the VU's flags, the three-vertex window kept
     between batches, the near-plane flag, clip-space clipping against six planes into fans, and
     the packets that re-prime the GS's strip afterwards; with the VU1 memory the microcode
     uses as scratch and save space. No unlit static mesh runs microcode now. Records whose
     family isn't native yet run the microcode on the inputs the record writes.
   - Lit static meshes (`mc_DrawTriL`, `mc_DrawTriLC`): the normal through the light directions,
     the light colors plus the ambient times 128, the guard-band window dropping triangles that
     leave it. No static model runs microcode now; on VU1 remain `mc_SetMatrix` (the matrix
     packet, kept), the skinned models (`mc03`), the effects and the shadows.
   - Skinned models, as native VU1 programs: an MSCAL to `mc03_SetParam`, `mc03m_DrawModel0/1`
     (one bone matrix) or `mc03b_DrawModel0/1` (blended) calls C++ instead (VIF1 still places
     their prebuilt streams' inputs). The blended pass sums each vertex's influences and
     renormalizes its normal one vertex behind, as the microcode does, down to retail's quirks:
     the first vertex's lagging normal stored below TOP, a bone matrix prefetched from wherever
     the stale data points after the last influence, and the single-vertex block that leaves its
     ST unconverted and clamps its color at 64. Each native program leaves every register as the
     microcode does. The bone-flag variants (`mc04`) don't occur in the scenarios and still run
     the microcode.
   - `mc_SetMatrix` (the static models' matrix packet) and the effects (`mc_DrawEff`: a sprite's
     four corners transformed and tested against the screen, the sprite dropped if one is off
     it) as native programs too.
   - The shadows (`mc_DrawShadow1-3`, `mc_DrawShadowClip`, `mc_ScissorShadowPolyXY`): the
     volume's normals marked by facing (Shadow1, continued by MSCNT once they're in), its polygons
     and silhouette quads extruded, culled and drawn two-sided, those leaving the clip box split
     at its near plane and scissored to the screen. The culling and the clip test read the VU's
     flags, and the clip test reads the sticky sign after `FSSET 0`, which results still in flight
     land on (the edge vectors, the next vertex): the native code models when each lands, as the
     interpreter has it, and the D/I status of a zero divisor. The scissor's A+D packet is kicked
     before its front-face values are stored, so the GS gets the back face's: kept.
   - With these, no VU1 microcode runs in any scenario (VIF1's statistics count native and
     microcode runs); the bone-flag skinned models (`mc04`, unseen) would still run it.
   - The 2D: every sprite batch (`ccSprite::SendPacket`: the menus, the HUD, the masks, the fonts)
     and the screen fades are records too, carrying their GS state, their quads and the
     texture's identity (its chunk and palette, or its image group), so stage 2 can keep
     textures by what they are rather than where in GS memory they went. The executor sends the
     same packets. Still GS-level: the texture uploads, the layers' framebuffer effects (buffer
     sampling, buffer transfers). (The movie frames were too, until milestone 6's player: it
     hands its pictures to the host, which presents them without the GS.)
   *Stage 2 plan* (SDL_GPU, shaders in GLSL compiled to SPIR-V with the build, `glslangValidator`;
   SDL's offscreen video driver gives a device headless, so the harness can run it):
   1. A GPU renderer in shadow: `gs.cpp` hands each primitive it queues (window coordinates,
      the GS state, the texture its cache decoded) to `port/ps2/gs_gpu.cpp`, which draws it into
      a render target per frame buffer; the CPU rasterizer keeps drawing, so GS memory stays
      exact for what reads it back (the layers' buffer sampling). At each buffer swap the
      displayed buffer is read back into the display snapshot, so the read-out (both circuits,
      field mode) and the screenshots are unchanged code. Compared with the CPU frames by a
      tolerance and side by side.
   2. Frame buffers sampled as textures from their render targets; then the CPU rasterizer off:
      the GS rasterizer retired (the parser stays, as the state machine for what isn't a record).
   3. Render targets at a multiple of the PS2's resolution.
   4. Records drawn directly: textures from their chunks (decoded once, kept by identity), the
      3D in full precision rather than through the GS's fixed-point coordinates.
   *Built (step 1, in progress):* `--gs-backend gpu` (`IMOQ_GS_BACKEND=gpu`; built when CMake finds
   `glslangValidator`, `IMOQ_GPU`). `port/ps2/gs_gpu.cpp` takes each primitive `gs.cpp` queues:
   render targets per frame buffer (loaded from GS memory when new or overwritten by a
   transfer), depth targets per Z buffer, textures kept by their contents' hash; consecutive
   primitives with the same state batched; the alpha test's fail modes and the blend's colour
   and stored alpha as passes (SDL_GPU has no dual-source blending); the GS blend's modes as
   pipeline blends, those needing a factor of 1 + C and a destination-alpha factor (/255 for
   /128) approximated and logged. Shaders: `port/ps2/shaders/gs.vert`, `gs.frag` (the
   rasterizer's sampling, wrap modes, texture functions, fog and alpha test in 8-bit steps).
   The title and a town: the same image, 94-95% of channel values equal, nearly all the rest
   off by one or two (rounding). Not yet: destination alpha test, SCANMSK, partial frame
   masks, 16-bit frame buffers on display, framebuffer textures on the GPU.
   Textures reach the GPU by name: a CLUT texture by `gs.cpp`'s decode (its cache entry's
   decode id), so a primitive neither hashes nor waits for texels already uploaded; a
   direct-color texture is read from memory (after queued drawing lands) only when its pages'
   generations changed since the last read. A town on Windows: 30 game fps, as the CPU
   rasterizer alone. Found on the way: `sceGsResetGraph` cleared GS memory, which the GS doesn't;
   the game resets after uploading the font's CLUT at boot, and the data-load screen's text went.
   *Step 2, first part (frame buffers as textures):* GS memory's pages each have a generation and
   an owner (the target that drew them last, or memory: a transfer, Z the CPU rasterizer also
   writes). A target holds a generation per page and is brought up to date only for the rows a
   primitive draws or a texture reads: a page another 32-bit target drew is copied from it on the
   GPU (a page's layout is the same whatever the buffer's width: the 0x3800 offscreens are drawn
   128, 256 and 512 wide), one memory has is read from it, page by page. A frame buffer read as a
   texture at its own base and width (32- or 24-bit, within the rows it drew) is a copy of its
   target queued in drawing order (one per size and version), so `gs.cpp` doesn't read it from
   memory. Z buffers are depth targets loaded from memory too, and when the game draws a Z buffer
   as colour (the scene's depth downscaled for the shadow volumes) the depth target is converted
   from that colour target on the GPU (`shaders/depth_from_color.frag`); a draw binds depth only
   when its test or its Z write needs it. The shadow volumes count in the red channel and the
   24-bit read keys on exact black (TEXA's AEM), so their depth test must match the GS's.
   `IMOQ_GPU_SNAPCHECK=1` compares each copy with GS memory (`_TOL`, `_SIZE`, `_ROWS`);
   `IMOQ_GPU_NO_SNAPSHOTS=1` reads frame buffers from memory. Town and the event match the CPU
   frames as before (0.03-0.08% of values off by more than 16); a town on Windows runs at 28-29
   game fps (30 before): texture uploads land in the offscreens' pages each frame, and those
   pages come from memory, a wait for the CPU rasterizer, until step 2's second part.
   *Step 2, second part (the CPU rasterizer off):* the default with `--gs-backend gpu`
   (`IMOQ_GPU_SHADOW=1` shadows as before; `IMOQ_GPU_RASTER_OFF=0` too). GS memory gets the GPU's drawing only when
   something reads it: each page also has the generation memory holds (a depth target can own a
   page's Z), and before a texture decode, a CLUT load, a direct-colour read or a transfer reads
   memory, the blocks the GPU drew there are read back (downloaded, stored in GS memory's layout).
   A 32-bit texture whose pages the GPU wrote is built on the GPU instead, from the targets that
   drew them (Z converted, `shaders/color_from_depth.frag`). Pages a primitive replaces whole
   (an opaque sprite or triangle covering them) aren't loaded first; a 32-bit upload into part of
   a page the GPU drew makes it mixed (the upload's words in memory, the rest on the GPU), merged
   only if something needs it; reads are checked per 256-byte block the GPU drew. A game that
   stops swapping buffers (a loading screen) has the GPU's frame snapshotted every other field.
   Town and the event match the CPU frames as with the shadow; a town on Windows runs at 30 game
   fps with the GS parse thread about 70% busy, the displayed frame's read-back (about 2.7 ms a
   swap, a wait for the GPU) the largest cost left.
   *Step 3 (built):* the displayed frame no longer waits for the GPU: at a buffer swap the
   parse thread queues downloads of the displayed buffers' rectangles (one when both circuits
   show the same buffer, as this game's anti-flicker blend does) into three slots with fences, and
   the host's read-out blends the circuits from the newest finished one (deterministic runs keep
   the exact read-out from GS memory). `--gpu-scale N` (`IMOQ_GPU_SCALE`, 1 to 4) renders at N
   times the PS2's resolution: targets, depth targets, snapshots and downloads are N times larger,
   while every rectangle the renderer keeps stays in GS pixels; pages loaded from memory are
   enlarged, pages read back keep each pixel's top-left sample, and a render target read as a
   texture is sampled at its scale (`gs.frag`, wrap modes in GS texels). The host shows the
   larger image as it does paraLLEl-GS's. A town on Windows: 30 game fps at 1x and 2x, 27 at 4x.
   *Step 4, first part (records drawn directly):* when the GPU renderer draws alone the native
   executors don't kick their GIF packets: the packet a program built in VU1 memory (still written,
   as the game reads VU1 memory back) is read back on the DMA thread into strips
   (`render_native.cpp`'s `kick`: PACKED FOG, ST, RGBAQ, XYZ2/3, PRIM by PRE or A+D; anything
   else kicked as it is), with each vertex's position in full precision where the program noted it
   (`side_xyz`, before FTOI4), and handed to the parse thread as one command (`gs::draw_strip`):
   PRIM applied, registers a packet leaves unset carried over, the context resolved once, the
   strip's triangles drawn together (`gpu::triangles`); sprites, lines and points go through the
   GS's own vertex kick. `IMOQ_DIRECT_DRAW=0` kicks the packets. Frames match the CPU's but for
   edges (sub-pixel positions); a town on Windows: the GS parse thread 42% busy (83% kicking).
   *The display straight from the GPU:* at a buffer swap the frame the read circuits show is
   composed on the GPU (`shaders/display.frag`: circuit 1 blended over circuit 2 or the
   background, as the read-out does) into one of three display textures, and the SDL host presents
   that texture through the renderer's own device: the window claimed for it (mailbox, else
   immediate), the frame blitted letterboxed into the swapchain, the overlay drawn with Dear
   ImGui's SDL_GPU backend. Nothing is downloaded and nothing uploaded again (at 4x the round trip
   was 22 MB a frame each way). The headless host and frame dumps download the composed texture
   instead; `IMOQ_GPU_DISPLAY_CHECK=1` composes on the GPU in a deterministic run too and compares
   with the read-out from GS memory (the event and a town: every frame within 2). Frames given as
   pixels (deterministic runs, 16-bit frame buffers) are uploaded and presented the same way. The
   host's and the GS thread's command buffers are recorded under one lock: SDL_GPU cleans up
   finished command buffers from whichever thread waits, which crashed lavapipe while the other
   thread recorded. `IMOQ_GPU_WORK=1` adds rasterized pixels to the per-frame GPU work the stats
   print (render passes, draw calls, pixels copied and converted, bytes moved). On the test laptop
   (RTX 5060 Laptop) a town at 1x keeps the GPU near idle clocks (about 500 MHz, 6.5 W against 3.4 W
   idle); at 4x what remains is the target copies and Z conversions, which grow with the scale.
   *Step 4, textures by identity:* every texture and palette upload (`ccBltData::
   MakePacketLoadDataSub`: each chunk's image data, mip level and CLUT, re-sent every frame, about
   2.4 MB a frame in a town) is a record naming its data (`PcTexUpload`) in place of the DIRECT of
   its registers and the REF to the data. Without the GPU renderer drawing alone the executor sends
   the same packets. With it the upload goes by identity (`gs::upload_identity`): the DMA thread
   keeps one copy of each source's data, compared each time (a palette animation rewrites its data
   in place), so the copy's pointer names the content; the GS thread doesn't write GS memory but
   lets the upload own its 256-byte blocks until something reads them there. Every reader already
   goes through a hook (`gpu_sync`, `gpu_sync_rect`, `gpu_fill`, transfers, the display read-out,
   captures), which writes pending uploads in first, after queued work over their pages. The same
   data sent again to the same place changes nothing, so pages keep their generations and decoded
   textures stay valid; a texture an upload covers is decoded from its data, and an entry decoded
   from the same data is current whatever its pages say, so textures the game streams through the
   same memory (the 0x3800 area, also its offscreen buffers) are decoded once. Uploads into pages
   the GPU drew in part (the palettes beside the offscreens) go as packets, for the direct path's
   read-back and patching. An upload counts as held only while its pages keep the generations it
   left them at, pending or written in: the offscreen buffers drawn over a pending texture must be
   replaced by its next upload (missing that showed the offscreen's pixels on a dungeon wall).
   A town on Windows: the GS thread about 15% less busy than the same build with
   `IMOQ_TEX_IDENTITY=0` (346 against 409 ms a second; image data 5.3 s -> 0.4 s a minute), the
   DMA thread the same (the executor about 14 ms a second). Generations are per page, so drawing
   anywhere in a page makes its uploads count as new (per-block tracking would keep more).
   `IMOQ_VUP_CHECK=1` compares each texture from an upload by identity with its decode from
   memory. `tools/verify.py run --backend gpu` runs the harness on the GPU renderer; identity on
   and off give the same state and screenshots in all five scenarios.
   *Step 4, the 3D in full precision:* the skinned program mc03b, the effects (DrawEff) and the
   shadows note each position before FTOI4 too (`side_xyz`), and `kick` uses a noted position only
   while the packet holds exactly its conversion (nothing wrote another there since): in the event
   99.7% of the vertices kicked directly come in full precision. *Uploads into the GPU's pages:*
   the game draws its offscreen effects into the memory it uploads small 8-bit textures into every
   frame (0x3800 on); an upload into part of a page a 32-bit target drew read the page back first
   (a wait for the GPU) unless it was 32-bit. Any format now makes the page mixed, what it wrote
   noted per nibble (a 4-bit texel is half a byte) and kept when the page is merged; a texture
   decode syncs only where it meets blocks the GPU drew, and not at all when it reads only what
   uploads wrote. The event: 22,419 pages read back -> 2,142. `IMOQ_SYNC_WHY=1` logs what asks
   for read-backs, every 5 s.
   *Repeated palettes:* Bursting Passed Over Aqua Field sends about a thousand uploads a frame,
   mostly 16x16 32-bit palettes re-sent before each draw into the pages the offscreen buffers are
   drawn in, which went as packets (the GPU drew in those pages). Each 256-byte block now has a
   write serial (set by the GPU's draws as they're queued, by transfers at TRXDIR, by uploads by
   identity): an upload of the same data whose blocks still hold the serial it left them is a
   repeat, and nothing is done. There 77% of uploads are repeats: the GS thread 580 -> 400 ms a
   second (`IMOQ_VUP_WHY=1` lists what still goes as packets).
   *Where it stands (2026-11-23):* with the GPU renderer nothing is rasterized on the CPU and, in
   the event, nothing drawn is read back for a texture: 0 pages synced for decodes, 2,508 pages
   read back over 11,000 frames (the shadows' and the layers' effects), 1.1 million of 5.2 million
   uploads still as packets (palettes beside the offscreen buffers, about 0.3 s of the run's image
   handling). What remains of the GS on that path is its front end: the register state machine
   the native programs' and the sprites' packets drive, and the model of GS memory that resolves
   the game's aliasing (offscreen buffers drawn in the texture area, palettes beside them, a Z
   buffer drawn as colour). Retiring those means a renderer fed by records alone (state as well
   as geometry), with textures and render targets named rather than addressed; and without the
   CPU rasterizer and paraLLEl-GS the harness loses its reference and the faithful backends go.
   - `IMOQ_NATIVE_CHECK=1` runs each native mesh through the microcode too, from the same state,
     and compares what the GS reads of each packet and all of VU1 memory afterwards: over the
     scenarios, 1.8 million meshes (180,000 clipped, 240,000 clipper runs, 1,860 fans) without a
     difference. Native programs are checked per call the same way, and every register too (MAC and
     status for the shadows): 3.8 million program runs over the scenarios without a difference.
   *Stage 3 plan (a renderer fed by records alone; 2026-11-23):* the GPU renderer without the GS
   in front of it. The GS's register meanings stay (they are the game's vocabulary: blend modes,
   tests, TEX0), held as plain state the records set; what goes is the packet parser and the model
   of GS memory. The reference for the harness is the branch `modern-gs-reference` (the last
   commit with the CPU rasterizer, paraLLEl-GS and the VU1 interpreter): its state traces are the
   renderer's whatever draws, and its GPU renderer's frames are the screenshots' reference.
   1. A census of what isn't a record (`IMOQ_PACKET_CENSUS=1`, `port/ps2/packet_census.cpp`):
      every GIF packet by source (a record's executor, a native VU1 program, the game's own lists)
      and kind (its tags, the registers its A+D writes, its primitive), per buffer swap at exit.
      The event's, per swap: 430 strips from mesh records and 140 from native programs; 910
      uploads by identity; from the game itself, the uploads of image groups and immediate loads,
      the fog colour and scissor set around objects (38 and 27), the layers' environments
      (FRAME, ZBUF, XYOFFSET, SCISSOR, the frame's clear), their effects on context 2 (sprites
      sampling a frame buffer), and a few direct strips.
   2. Every write into GS memory a record (built): texture uploads by identity, the chunks', the
      image groups' (`ccBltGrp::AddLoadImageDL`) and `sceGsExecLoadImage`'s.
   3. The game's own packets: register writes, read as they are (A+D, PACKED and REGLIST: a
      small reader, not the GS's parser), so only what writes or reads GS memory itself needed
      replacing. The census over the title, a town, a dungeon and the event finds none per frame:
      the game builds no local copies and never reads GS memory back (no `StoreImage`); the only
      image transfers left are the boot's clears of GS memory, sent before the GPU renderer
      starts, which a renderer starting from zeroed memory needn't have.
   5a. *A census of memory reads (built):* each 256-byte block keeps its last upload (transfer and
      write serial), and every read the GPU path still makes from GS memory is counted at exit by
      what it finds there (`[gs] read from memory`): one upload in its own layout, inside one
      upload, several uploads, the GPU's drawing, nothing written. The title, a town and the
      event: no direct-colour texture is read from memory (they all come from targets); every
      CLUT load reads one upload in its own layout (1.1 million in the event); CLUT textures
      decoded from memory are one upload in its own layout (1.4 million: written in already, or
      sent as packets) or span several (35,000); targets and depth loaded from memory number in
      the hundreds to low thousands. None of the 8H/4HL/4HH, 16-bit or reinterpreted reads occur.
   5b. *Palettes and textures from the uploads that hold them (built):* each block's last upload
      keeps its data too, so a CLUT load or a CLUT texture whose rectangle one upload still holds
      whole, in its own layout, reads that upload's data rather than memory, whether the upload
      is pending, written in already or was sent as packets. `IMOQ_CLUT_CHECK=1` loads each such
      palette from memory too and compares; `IMOQ_VUP_CHECK=1` does the same for textures. The
      event: 1.1 million palettes and 2.8 million texture lookups from uploads, no difference; no
      palette and no single-upload texture read from memory. `IMOQ_FALLBACK_LOG=1` details the
      first few reads of each kind that remain: textures that span uploads are real aliasing (a
      128x128 and a 256x256 4-bit texture uploaded to the same base in turn, so the larger reads
      part of the smaller), and the target loads are offscreen buffers drawn where textures were
      uploaded. So the end state keeps a store of memory written by uploads only, never by drawing
      (decoding such mixes from it is simplest and exact); what goes is everything that brings the
      GPU's drawing back into memory: read-backs, mixed pages, patching, and the targets loaded
      from memory the GPU drew.
   5c. *A target's own mixed pages kept (built):* the GPU's read-backs into memory are counted by
      cause at exit (`[gpu] pages read back into memory for ...`). In the event 2,380 of 2,508
      were one: a palette uploaded into an offscreen buffer's page beside what it drew, which on
      its next draw the buffer read back, merged in memory and loaded again, to keep its copy
      whole. Palettes are read from their uploads now (5b), so the buffer keeps drawing on what it
      holds; the page stays mixed, so a later read-back still merges the upload's words
      (`IMOQ_GPU_MIXED_RELOAD=1`: as before). The event: 128 pages read back (2,508), 1,766 target
      loads from memory, each a wait for the GPU (4,146); its state and every screenshot the same
      as the reference's on a real GPU (Windows), and the harness's three the same.
   5d. *A deterministic run shows the GPU's composition (built):* the harness's frames are composed
      on the GPU as play's are, not read out of a copy of memory with the GPU's frame pasted in
      (the 4 MB copy per buffer swap goes); memory's read-out stays for what the GPU can't compose
      (16-bit frame buffers), and with `IMOQ_GPU_DISPLAY_FROM_MEMORY=1`. The screenshots needed no
      new baseline: the title, town and dungeon (lavapipe) and the event (a real GPU, Windows)
      give the same bytes as before.
   5e. *A depth buffer's first load converts what was drawn (built):* it loads from memory and
      converts the rows a colour target drew at its base and width on the GPU over them, as later
      loads did, instead of reading those pages back first; a colour target in CT32 (or CT24 for
      Z24) converts as well as one drawn in the Z format (the same bytes in the same layout). The
      event: 96 pages read back (128), from a Z buffer set at the front buffer's base with another
      width, whose rows don't line up; the same state and screenshots.
   5f. *Depth loads convert page by page (built):* a depth buffer's load converts each page a
      colour target of a compatible layout holds, from wherever that page lies in the target
      (`depth_from_color.frag` takes the source's offset), so a Z buffer set at another buffer's
      base with another width no longer reads its pages back; only the rest come from memory. A
      chapter 1 run's report (the user's, 2026-11-23) found no kind of read the scenarios lack, and
      no VU1 program on the microcode. The event: no page read back at all (96); the same state
      and screenshots as the reference's, and the harness's three the same.
   *Sharpness and memory (2026-11-23, from players' reports):* the GPU renderer looked fuzzy beside
   the older default (paraLLEl-GS, 4x super-sampling: a 1024x896 picture) for two reasons: it
   defaulted to 1x (512x448 stretched to the window), and it shows the game's anti-flicker filter
   (both display circuits on one buffer a line apart, blended: a vertical blur). The default is 2x
   now, and that blend is shown as circuit 2 alone unless `--anti-flicker` asks for it
   (deterministic runs keep it, and the harness pins `--gpu-scale 1`). The process grew by
   gigabytes in play while the renderer's resources stayed flat (testers' logs with the `[mem]`
   line): presented frames weren't waited for, so a GPU behind the game let them pile up, each
   holding a copy of an upload buffer that only grew; now at most three frames are in flight, the
   shared upload buffer stays small and larger uploads get buffers of their own.
   4. (For milestone 9, after the renderer: not needed by it.) The native programs' inputs as
      records: skinned models (mc03), effects (DrawEff) and shadows built from the game's data
      rather than from VIF unpacks into VU1 memory.
   5. The renderer: the frame as records in display-list order; textures named by the upload
      that holds them, frame and Z buffers by base, width and format as render targets; the
      game's aliasing (offscreen buffers in the texture area, palettes beside them, Z drawn as
      colour) resolved by a map of which upload or target holds each 256-byte block, without
      contents.
   6. The default; then the CPU rasterizer, paraLLEl-GS, the VU1 interpreter and the GS memory
      model removed.
6. **Native services.** Audio (the game's ADPCM and sequences) without the IOP/SPU2 model;
   movies decoded directly; native save files (PS2 saves imported); a file system over the disc
   or extracted assets; input actions.
   *Where it stands (done, 2026-11-21):* every part is in, below; what's left of the IOP (audio's
   addressing) goes with milestone 9. Audio is already a native synthesizer (`port/ps2/audio.cpp`:
   the HD/BD banks' PS-ADPCM, the SQ sequencer, streams and cutscene PCM) behind thin RPC handlers
   (`sound_rpc.cpp`); what remains of the IOP is addressing (banks by IOP/SPU address, SIF calls),
   left for milestone 9.
   *Saves:* a save file keeps the PS2's layout (0x8530 bytes, the characters' name pointers 4 bytes
   each), so the port's saves and a PS2's are the same files. Native pointers had made the game's
   ccSaveData wider (34,312 bytes): saves written that way were read back skewed elsewhere, and a
   PCSX2 save loaded into them crashed the game (a garbage party member). The game now packs and
   unpacks it on the way to and from the card (`PC_SaveDataPack`/`Unpack` in sdmng.cpp, also the
   quick start and the debug save), its checksum the PS2's over the file's bytes (a PCSX2 card's
   agrees). Saves already written wide are converted the first time the game looks at the card,
   their checksums with them, the originals kept in `memcard-backup/<time>-wide/`. `--import-saves
   FILE` copies the game's folder in from a PCSX2 memory card (`.ps2`, its file system read: the
   superblock, the indirect FAT, 512-byte pages with or without ECC), a `.psu` or a folder, moving
   the saves already there to `memcard-backup/<time>/`; `--export-saves FILE.psu` writes them out
   for PCSX2's memory card manager or a PS2 (`memcard_files.cpp`). Tested on the user's PCSX2
   cards: twelve saves imported, slot 1 loaded, a debug save written and loaded again; a blank card
   is reported as one.
   The Super-ROM uses `BASLUS-20564DOTHACK` (`ps2::kSaveDir`) for all four volumes. Import prefers
   this folder, then Outbreak, Mutation and Infection in that order. To combine saves from several
   folders, use the [browser converter](../site/saves.html) to choose the destination slots.
   Retail files keep their system entries and checksums. Infection saves contain only `ccSaveData`
   (0x8530 bytes). From Mutation onward they also contain `ccSaveDataEx`. Save anywhere writes both
   blocks and the same extension and mod files as the save screen. Conversion of old wide saves
   runs only in Infection's folder, where those builds saved.
   *Movies (`port/ps2/movie.cpp`):* the port plays them itself, in place of the game's PS2
   player (its IPU decoding through DMA channel 4, its vblank handler's GS image transfers, its
   sound sent to the IOP): `ccDecodeMpeg` starts the port's player and waits, stopping it when
   the player skips (OK, Cancel or Start after ten frames, as the game's reader thread did). A
   host thread decodes with the movie library (`imoq_mpeg`, FFmpeg, LGPL), hands its pictures to
   the main loop, which presents them in place of the game's (at the movie's own shape for a
   replacement), and its sound to the mixer, timed by the sound played (the wall clock without
   a sound device). What it plays: the overlay's `PSS/<NAME>.mkv`, `.webm`, `.mp4` or `.mov`
   (any codec the library has: MPEG-2, H.264, HEVC, VP9; Opus, AAC, FLAC, Vorbis, PCM; 8- or
   10-bit 4:2:0), else the disc's PSS, demuxed here (MPEG-PS: the MPEG-2 video, and the PS2's
   PCM in private stream 1, an SShd header then 512 bytes of each channel in turn).
   `--extract-movies DIR` writes the disc's four as `DIR/PSS/<NAME>.mkv`, the video and sound as
   they are (85 MB in about a second), for `--assets DIR` or a modder's re-encode; this is
   milestone 7's movie conversion, done early. The library's movie functions are found by name
   (`mpg_open`), its API version staying 1, so the other branches' builds, which load the same
   DLL and check for exactly 1, keep working with it (and an older DLL leaves the game's own
   player playing the disc's). Deterministic runs still skip movies. `tools/build_ffmpeg.sh`
   builds FFmpeg with libavformat (Matroska, MP4, MPEG-PS, raw MPEG video in; Matroska out), the
   decoders above and libswresample.
   *The asset overlay (`--assets DIR`, `IMOQ_ASSETS`):* files in a folder read in place of the
   disc's. Nearly everything the game loads is an entry of DATA.BIN, named in the game's tables by
   section (cmn, town, field, pc, npc, enemy, ...) and name, so the overlay mirrors that:
   `DIR/DATA/<section>/<name>` replaces an entry (gzipped or plain: gzip's magic decides, its
   trailer gives the size the tables record), `DIR/STREAM/STR1.BIN` a whole file. An overlay file
   gets sectors past the disc's end and is read as the disc is (`cdvd_overlay`, the loader's hook
   in `filelib.cpp`, `PC_DataOverride`), so the game's streaming and decompression are unchanged.
   `--extract-data DIR` writes every entry as the disc has it (1,023 entries, 132 MB). The five
   scenarios with every entry from the overlay: the same as from the disc, every frame and
   screenshot (decompressed entries load too, but being larger they take longer to read, and a
   scripted run's timing moves with them). Found on the way: the hook's path string was allocated
   in the game's heap (a runtime call on a game thread needs `HostAllocScope`), which moved the
   game's own blocks and a dungeon gimmick's spawn by a frame.
   *Input actions (`port/host/input.cpp`):* every DualShock 2 control the game reads is an action
   bound to up to four inputs of any kind: keys, mouse buttons, the wheel (held a few fields, as
   the game reads the pad once a frame), gamepad buttons and axes. The mouse can turn the camera:
   its motion turns and tilts the camera directly (the online branch's hook in camera.cpp,
   port/game/mouse_camera.cpp: the following camera takes only the stick's turn, so a stick
   deflection couldn't tilt it; sensitivity, invert Y) while the right button is held, the wheel
   moving it nearer or farther (a wheel direction bound to a control presses that instead), the
   pointer captured for the hold and put back after (or always, the pointer captured until the
   overlay opens; Ctrl+M turns it on or off). `imoq_input.ini` lists each control's inputs on one
   line (`cross=key:Space,mouse:left,pad:button:a`); the old layout (a key under [keyboard], a
   gamepad input under [gamepad]) is read the same way and rewritten. The Controller window shows
   each control's inputs as buttons: click to rebind, right-click to remove, + to add from any
   device. The actions keep the PS2 controls' names: the game tests raw button masks, whose meaning
   depends on the screen.
7. **Assets converted.** A converter run on the user's disc (nothing distributed): models,
   skeletons and animations to glTF, textures to PNG/KTX2 (palettes kept for recolouring), rooms
   and fields to scenes, audio and movies to modern formats; the game's resource lookups served
   from them; overrides for HD packs and mods.
   *The converter: the decomp's asset tools in C++ (`port/assets/`).* The decomp's asset-research
   branch has the game's data as editable files (its `tools/assets`, documented in its
   `docs/assets.md`): `DATA.BIN` as one CCS folder per file (`ccs.json`, `textures/*.png` with
   each mip level, `palettes/`, models, animations and collisions as JSON, cutscene
   `frames.json` and `audio.wav`), packed back byte for byte. The port's converter is that
   toolkit ported, file for file, checked against it on the user's disc.
   *Stage 1 (DATA.BIN and CCS):* `--unpack DIR` writes the Python tool's tree (the JSON
   formatting and float repr as Python prints them, `f32`'s shortest float32 forms, the chunk
   walk that measures textures and models by their contents, since their chunk sizes don't
   hold, the setup, frame, model, collision and animation records): all 36,319 files the same as
   the Python tool's (JSON, WAV and binaries byte for byte; PNGs the same pixels and palettes,
   compressed by miniz rather than zlib), in 6 s against Python's 14. `--pack SRC OUT` packs a tree
   (the port's or the Python tool's) into the asset overlay's layout (`OUT/DATA/<category>/<name>`,
   for `--assets OUT`): every one of the 1,023 members byte for byte the disc's decompressed
   member. Members are written uncompressed (the overlay reads either): the disc's own
   compression is GNU gzip 1.2.4's, which the port doesn't carry. An edited texture (a town's
   palettes recoloured in its PNGs) shows in the game.
   *Stage 2 (the overlay reads the tree):* `--assets DIR` takes an unpacked tree as it is
   (`DIR/DATA/DATA.BIN/...`, the port's or the Python tool's): a member edited since the tree was
   written (a file in its folder newer than `DATA.BIN.json`, which unpacking writes last) is packed
   in memory the first time the game asks for it and served from there (town01, 3.2 MB: 180 ms);
   the rest are read from the disc as they are, so a whole tree costs nothing until something in
   it changes. Edit a PNG, start the game, and the texture is the edited one.
   *Stage 3 (more of the disc, unpacked):* `--unpack` also writes STREAM (the cutscene archives:
   9,663 files the same as the Python tool's, `streams.json`'s tables read from the disc's
   executable by symbol, `elf.cpp`) and the sound banks (`DATA/SNDDATA/`: a WAV per sample with the
   chunk that rebuilds its SPU ADPCM, a MIDI file per SQ sequence, `bank.json`, snddtbl's tables;
   1,243 files the same). Their serving comes with the runtime's side: an edited cutscene member
   is appended to its file and the game's stream table entries pointed at it (stage 6); sound
   banks likewise move snddtbl's entries.
   *Stage 4 (the rest of the disc):* the voice banks (`VOICE/`, `VOICE_E/`: a WAV per line, split at
   the lines GCMN's tables locate; 7,119 files the same), the executable's text and tables
   (`TEXT/<unit>.json`: messages, mail, board posts, menu strings, parameter records and the item,
   enemy, shop and trade lists, read by symbol from the executable and its overlays; the Shift-JIS
   decoded through a table generated from Python's cp932 codec, `tools/gen_cp932.py`; each
   string's padding placed as the tool places it; 31 files the same), the fonts (`FONT/`: the 4-bit
   sheets as PNGs and the English spacing; 7 the same), the files passed through and the image's
   own layout (`iso/header.bin`, `tail.bin`, `layout.json`). `--unpack` is the Python tool's
   `unpack`, every file of it.
   *Stage 5 (edited text and tables, at start-up):* with `--assets`, every `TEXT/<unit>.json`
   changed since the tree was unpacked is written into the game's tables before it runs: messages,
   mail (the offered replies copied again, as the static initialiser copies them), board posts and
   threads, menu strings, parameter records (names, descriptions, stats, item codes) and the
   item, shop and trade lists, the Shift-JIS encoded back (text.encode). Each game source file
   holding TEXT tables registers them by name at start-up (`game/include/source/<file>_registry.inc`,
   written by `tools/gen_text_registry.py`: 1,822 tables in 31 files, the static ones too); the
   patcher lays each record out for this build (natural alignment, its pointer size; the schemas'
   PS2-only gaps dropped) and writes it only where that layout times the rows gives the table's
   real size, so a table whose rows were added or removed, or whose layout isn't known, is left as
   compiled and named in the log. Symbol pointers (entry functions, animations) stay as compiled.
   Every table rewritten unchanged: 1,729 tables (the rest are pointer tables).
   *Stage 6 (edited cutscene members):* with `--assets`, a STREAM member whose folder (or `.bin`)
   changed since `STREAM/streams.json` was written is packed (`ccs_pack`), gzipped (miniz's
   deflate: a valid member, not retail's bytes) and appended past the end of its STREAM file, read
   as an extended copy of it (`cdvd_overlay_extend`: the disc's own sectors, then the appended
   ones); a member shared by STR1.BIN and STR1E.BIN goes into both. Nothing else moves, so only the
   stream table entries naming it change: their offset, size and decompressed size, found by the
   Python tool's `table_file` rules (which file and base each table's offsets are from) and written
   through the same registry (the stream tables in `strtbl`/`strtblp` added: 1,997 tables in 33
   files). Checked: an unedited STREAM tree runs every scenario the same; the opening cutscene's
   member with its palettes inverted plays inverted.
   *Stage 7 (edited sound banks):* the Python tool's packing in C++ (`sound.cpp`: a sample's retail
   ADPCM blocks rebuilt from its WAV and the `vagh` chunk, an edited one encoded again as
   adpcm.encode does; MIDI files, format 0 or 1, written back as SQ sequences, their explicit zero
   deltas kept while the events are unchanged). `--pack SRC OUT` also writes
   `OUT/DATA/SNDDATA.BIN`: the unedited tree gives the disc's file byte for byte, and banks with
   halved samples, a stripped `vagh`, a transposed sequence and a two-track MIDI file give the
   Python tool's bytes. At start-up a bank whose folder changed since `SNDDATA.json` was written
   is packed and appended past SNDDATA.BIN's end (an extended copy, as STREAM's), and snddtbl's
   entries loading it (`commseTbl`, the SQ_LOAD tables, registered as unit `snddtbl`: 2,014 tables
   in 34 files now) get its offset, header, sequence and sample sizes (sound.write_tables, in
   place). Checked: the common effects bank and the title music edited load from the appended
   sectors, the bytes stored in sound memory the Python tool's; every scenario unchanged without
   edits. A bank grown past what sound memory holds isn't caught.
   *Stage 8 (Blender, glTF):* `gltf.py` in C++ (`port/assets/gltf.cpp`). `--blender PATH`
   exports a CCS folder (or every one under PATH) to `<folder>/blender/<file>.gltf`, `.bin` and
   `.basis.json`: a node per object at its rest pose, rigid, shadow and skinned meshes with
   materials and embedded textures, shape keys, and an animation per `animations/*.json`. All
   1,023 DATA.BIN folders export the Python tool's 3,069 files byte for byte, in 6.5 seconds. The
   Python code's arithmetic is followed exactly: ints and floats kept apart (`-y` of an int 0 is 0,
   of a float -0.0), and `sum()` as Python 3.12+ computes it (Neumaier's compensated summation,
   which differs from a running total in the last digit). On Windows a few values differ in their
   last digit from Linux, from the C library's `cos`/`sin` (Python on Windows differs likewise);
   imports compare within tolerances, so it doesn't matter there. Importing (`gltf.import_`) runs
   when a folder with a `blender/` folder is packed (`--pack`, the asset overlay at start-up or on
   first use, STREAM members) and from `--blender-import PATH`: models whose triangles changed are
   rebuilt (positions snapped to the 16-bit grid, triangles restripped; skinned vertices
   re-weighted to their four heaviest bones), shape keys, shadows, and object animation tracks whose motion moved
   beyond the tolerances (resampled, step and cubic tracks included). Checked: exports imported
   unedited rewrite nothing; seeded random edits over every folder (moved and deleted geometry,
   Blender's two colour sets, reweighted skins, shape keys, moved mesh nodes, edited, resampled,
   step and cubic tracks) make both tools rewrite the same 3,372 files, all 24,653 JSON files
   identical afterwards; player models scaled in their glTFs draw larger in the town.
   *New materials from Blender:* a glTF material whose name isn't one of the file's
   (`m<id>[p<part>]_...`) but whose base colour has a PNG image texture (a file beside the glTF,
   a data URI or a buffer view) becomes a CCS material of its own on import, a texture
   `TEX_<name>` and a material `MAT_<name>` (see *Bigger and 32-bit textures* below for its size
   and format; an 8-bit one is reduced to 256 colours, exact when it has no more, median cut
   otherwise, with its palette `CLT_<name>`). Their pages are taken from the body textures' part of
   the texture area (x 896 on) that the file's own textures and palettes don't use (an error when
   none are left): a file's textures are uploaded together before it is drawn, so only they must
   not overlap.
   Names are cut to 20 characters; one that would then be the same as another's, case aside, ends
   in a number instead (`name_textures`; the Studio keeps its materials' names apart likewise).
   Importing again rebuilds them from the image under the same ids. On a skinned model the faces
   given such a material become a part of their own after the model's parts; a part left with no
   faces stays in the model JSON (the glTF names parts by their index) and is left out when
   packing. Rigid meshes already make a part per material. Checked: a checker material on half of
   Kite's faces draws green and blue in the game (`--mods`, Vulkan), and re-imports keep the same
   22 parts. Not checked: a new material on a rigid mesh. Alpha is the image's own.
   *Four bones per vertex:* the importer keeps a skinned vertex's four heaviest bones (glTF's
   JOINTS_0), where the Python tool kept two. The game never limited it: its decoder and both
   renderers (the Vulkan shader and the PS2 microcode's port, `prog_mc03b`) read each vertex's own
   count; the disc's models just use one or two (295,000 vertices with two, 178,000 with one, no
   more). One or two bones are encoded exactly as before (one 256, two sharing 255), so unedited
   imports still match the Python tool byte for byte; three or four share 255 the same way, the
   largest remainders rounded up, a bone left with none dropped. Checked: Kite with 527 vertices
   on four bones (their own two and two parents) draws the same on both renderers.
   *Bigger and 32-bit textures:* a CCS texture can be 32-bit colour (`"psm": 0` in `ccs.json`, an
   RGBA PNG, palette 0: none) as well as 8- or 4-bit, and up to 512 pixels a side. The game's
   loader and both renderers already took both: `Decode_Texture` sizes and places any GS format,
   a texture with no palette is drawn with the texture's own alpha (`tex0`'s TCC), and the Vulkan
   renderer's uploads keep CT32 like the 8-bit ones; the disc just never stored one (5,482 8-bit
   and 941 4-bit textures, 380 of them 512 x 512). What still limits them is the PS2's 4 MB of
   GS memory, which both renderers keep: textures are sampled from where they were uploaded. A
   body's textures are uploaded again before it is drawn into x 896-1023 (512 KB, pages 448-511;
   the disc's bodies all use it, Kite's 256 x 256 texture and palette taking 72 KB); x 768-895
   holds the particle effects' and the font's textures, uploaded once, so a body's new textures
   must stay out of it (item 1 placed new materials from x 768 and could overwrite them: fixed).
   So per body there are about 440 KB beside Kite's own: a 256 x 256 32-bit texture (256 KB) or a
   512 x 512 8-bit one fits, a 512 x 512 32-bit one (1 MB) doesn't. The new materials from Blender
   are given their room together (`plan_textures`): each keeps its image's sides (powers of two, up
   to 512; a larger image of powers of two keeps its shape), 8-bit with a palette. If they don't all
   fit, some are halved, both sides alike, so that as much as possible of the images is still drawn
   at full size (*Imported textures at full size*: up to 8 times the game's copy), then so that the
   copies are as large as they can be. An image of more than 256 colours with no larger one to draw
   is 32-bit when there's room. The log says what each got. (Until 2026-12-20 they were placed one
   after another: a body, a head, eyes and a mouth of 2048 pixels each had the body take half the
   room, the head and eyes halved on one side only, which cost them their full-size images, and none
   left for the mouth, so the import failed. Now all four are drawn at full size.) Shared looks (ILB2) take 32-bit and 512-pixel textures, on pages from x 896
   (or where the game's own texture was). Bigger still would need the renderer to take textures
   from their chunks instead of GS memory (the records-only renderer of the GS retirement).
   Checked: a 256 x 256 rainbow image stored 32-bit and a 512 x 512 one stored 8-bit draw on
   Kite on Vulkan and the builtin renderer, and a guest online sees the host's 32-bit look.
   *New bones:* a skin joint in the glTF that isn't one of the clump's objects becomes a bone of
   its own on import (`new_bones`), named as in the glTF and under its glTF parent (one of the
   body's bones or another new one; 64 bones at most, the game's bone ids being 6 bits): a name,
   an object chunk and the clump's last node in `ccs.json`, and in every animation of the file a
   name of its own, an external object linking it to the clump's (as the file's animations bind
   to its bones) and a controller: the glTF animation of that name's channels for it (baked keys,
   resampled as the other tracks), or its rest pose from the glTF held. The game moves only the
   bones a motion names, so in another file's motion (an event's, a class move retargeted) the
   bone stays as the body's last motion left it, following its parent. Importing again finds the
   bone already there and adds nothing. A body with new bones isn't shared online (its skeleton
   and motions differ from the receiver's). Checked: Kite's head skinned to a new bone under the
   head, swung only in its idle motion, swings standing and is still walking and running, on
   both renderers.
   *Faces that change:* the game's own faces change only in the streamed cutscenes: Kite's
   cutscene eyes are materials of their own (`MAT_kit_r_eye`, `MAT_kit_l_eye`) whose `F_Material`
   tracks shift the texture coordinates each frame to one cell of an eye sheet (`TEX_ckiteye1`:
   open, half, closed, looking aside), and his cutscene head morphs between mouth shapes
   (`F_Morpher` on `MPH_ckithedn0`). The field bodies have neither: their faces are painted on.
   A mod's body can have faces that change the first way (`port/game/face.cpp`): a Blender
   material named `FACE_EYES_<n>` draws one cell of an image of n cells side by side (2-16), the
   faces using it mapped to the first; `FACE_MOUTH_<n>` likewise. Before a model is drawn
   (`ccModel::Draw`, `PC_FaceUV`) each such material's horizontal offset (its `ccMaterial` u, what
   the game's material tracks set, so both renderers draw it) moves to a cell: the eyes open
   (cell 0) and every few seconds, each character on its own rhythm, blink for about 160 ms
   through the middle cells to the last (closed); the mouth closed (cell 0) except while its
   character says something (a chat bubble over them: `PC_ChatOpened` calls `PC_FaceSay`, about
   70 ms a character, 0.6-4 s), when it changes cell about every 90 ms. Powers of two for n place
   the cells exactly (the builtin renderer keeps the offset in 1/256 steps).
   `IMOQ_TEST_FACE_TALK=1` keeps every such mouth moving. Found on the way, in the importer's
   new materials (item 1): a texture's GS pages are counted by its format's page shape, not its
   bytes (a 256 x 32 8-bit texture is 8 KB but lies across two 128 x 64 pages, and its palette
   had been given the second: the mouth vanished), the look checker counting the same way; and
   a new palette is stored in index order as the disc's are (it was put in CSM1 order, which
   swapped entries 8-15 and 16-23: wrong colours in images of more than 8). Checked: Kite's
   painted face split into an eye part and a mouth part (four cells each: open, half, closed;
   closed and three open mouths), blinking and talking in a model portrait on Vulkan.
   *Body memory budgets:* the disc's bodies are 400-500 KB, and the question was whether the
   game's PS2-sized memory caps a mod's. Main memory doesn't: a file is read whole onto the game
   heap and decoded there, and the heap fills the port's EE RAM (`IMOQ_EE_RAM_MB`, 128 MB by
   default, against the PS2's 32). What did cap a body was a table in the decoder: a skinned part
   (all of a material's faces; the importer makes one part per material) is cut into vector-unit
   transfers of at most 82 vertices and bone rows, and `Decode_Mmat02` counted them in two tables
   of 2048, so a part of more than about 33,000 vertices at four bones each (84,000 at one) wrote
   past them and crashed while loading. They grow now. Measured with Kite's mesh repeated: 4x
   (0.6 MB), 16x (1.1 MB, 36,000 bone rows in one part), 64x (3.4 MB, 143,000; crashed before)
   and 256x (12 MB, about 460,000 vertices) all load and draw (headless under software
   Vulkan: 18 frames a second at 4x, 13 at 64x, 6.5 at 256x). The Vulkan renderer skins on the GPU
   (`mesh.slang`), so on a real one a body's triangles show only in crowds (custom-models.md has
   the figures), where the number of its parts, each a draw, counts as much. The limits left: a
   body's textures share 512 KB of GS memory (*Bigger and 32-bit
   textures* above), 64 bones (*New bones*), and a shared look's checks (`looks.cpp`: 2 MB
   compressed, 64 parts, 65,536 vertices a skinned part, the game's decoder trusting what it
   reads), so a bigger body works locally but isn't shared.
   *Importing a character:* the Studio's Models view makes any rigged model a body (a skinned
   body's export: **Import a character...**; `studio/src/charimp/`, the screen
   `charimp_ui.rs`; headless `imoq_studio --import-character <source> <body export .gltf>
   [--preview <png>] [--pose <animation>:<seconds>] [--map <bone>=<joint>] [--turn
   <joint>=<degrees>] [--tilt <joint>=<degrees>] [--dry] [--body-proportions] [--triangles <n>]`). Sources: an Ocarina of Time player model (`.zobj`, the
   zzplayas layout: its display lists run through a small F3DEX2 interpreter after the Zobj
   Viewer's, textures decoded with the combiner's tint baked in, the eye and mouth textures
   made FACE_EYES_4 / FACE_MOUTH_4 strips, triangles drawn with culling off doubled, Link's 21
   limbs in a built-in T-pose), or a glTF / .glb (its skins' joints and weights, base colour
   textures). Its bones are guessed onto the body's shared names (Link's limbs by number,
   Mixamo's and the usual names by word) and can be changed in a table, with a turn per joint.
   The fit: the whole model turned, scaled and placed by its hips and shoulders (the joints all
   skeletons mark alike: a root or head joint sits elsewhere on each, and Link's waist-high root
   put Malon 0.19 too low), then each part, from the hips out, swung from its parent's turn onto
   the body's next joint and stretched to it (limbs only, between the two joints: the trunk only
   turns, as a neck stretched to Kite's higher head joint grew long); the chest is set by the
   shoulder line, the feet by their meshes' middles against the body's own mesh, and the head
   along the body's head bone (by its mesh's middle, Kite's swept-back hair tipped Big Smoke's
   head back).
   It's made in the body's most upright pose: the first frame among its animations that
   stands straightest (Kite: `ctu1nut3`; his bind pose, `nut0`'s first frame, is a fencer's
   crouch with the shoulders turned 40 degrees against the hips, against which every per-part
   guess went wrong in the game), and moved into the bind pose by each joint's bind times its
   posed matrix inverted, as the skinning will undo it. The result replaces the body's skinned
   mesh in its export (one primitive and PNG per material), the export as it was kept in
   `blender/original/` (the game reads only `blender/` itself) so every import starts from it;
   the game imports it on its next start. Checked: Malon (a PlayAs zobj) as Kite in the game,
   idling and walking on Windows. *As a new body* (the online builds only: the Studio's `new-bodies` feature, on by default
   there, since only their game reads `bodies.json`; **Add it as a new body**, `--new-body <name>
   [--base <cast member>] [--class <class>]`; `charimp/newbody.rs`): the body's folder copied
   beside it under a new file (`c` + the name's first three letters + `body`, or the file the
   mod's `bodies.json` already gives that name), its names changed as `--swap` changes them (the
   motions' prefix in file names and JSON, the export's `.gltf` and `basis.json` included, and
   the Header's name), the import written into the copy's export, and the body listed in
   `bodies.json` (online.md: New bodies). The copy keeps all the motions of the body it came
   from, so it moves with its own file. Checked: Malon as body 18 (`cmalbody`) in the town.
   *Unrigged models* (`.obj` with its `.mtl` and textures; `charimp/obj.rs`: its objects or
   groups kept as the model's pieces, a model lying along Z stood up) get a skeleton from their
   shape, for a person standing with the arms out or down (turned round when the toes point
   -Z). A heavy model is first brought to 8000 triangles (`--triangles <n>`, 0 keeps all;
   `charimp/simplify.rs`: edges collapsed onto one of their ends, the cheapest first by quadric
   error, open edges, texture seams and material borders held by planes across them; vertices
   clustered in a grid, tried first, tore a cape and a face into holes). The skeleton is read
   from the model's volume (`charimp/volrig.rs`): the model filled into voxels 160 rows high
   (inside by the signed crossings along each axis, the axes voting, so a shell with holes or
   doubled faces still fills) and opened by three voxels, which leaves the *core*, the body's
   thick parts without capes, hems, straps and fingers. From the core: the head's top its
   highest point near the middle; the feet the far ends of its two lowest parts; the crotch the
   first height where the legs' slices join with no pinch between them; the arms the far ends
   from the trunk's line on each side with the legs closed off, the shoulder where the path
   from the hand widens into the trunk and one arm's thickness further in (the two evened), the
   elbow and wrist at 0.42 and 0.76 of shoulder to fingertips; the chin where the front of the
   body's middle, followed up from the throat (its furthest-back row between the shoulders and
   the head), has come halfway out to the face (the narrowest slice, used first and still the
   fallback, lay in mid-face under a hood and under a hat); the head's joint at the chin, as
   Kite's is, the neck's 0.58 of the way up to it from the shoulders, and the pelvis, spine and
   neck joints on one upright line over the hips (each at the core's middle at its own height,
   they zigzagged front to back with a chest and a hood, and the fit, turning each part onto
   the body's straight spine, pushed the stomach out and arched the back); on each foot the ankle where the leg comes down (a
   little over a quarter of the foot's length from the heel) and the toe joint under the ball,
   on the ground as the bodies' are (taken from the leg's path, one ankle sat at the heel and
   the other at the foot's edge, and the fit stretched one boot 1.7 times). Weights: each bone
   holds the core's voxels along its line (a foot the sole and heel too), each voxel belongs to
   the bone nearest through the core in bone thicknesses (one thickness along a limb), and a
   bone's weight falls off with the distance through the core, reaching only into the ground of
   the bones next to it in the skeleton. Above the chin all is the head's: what the trunk's bones
   hold there goes to the head, over a short ramp below the chin (measured in thicknesses, a
   wide chest was nearer a nose than the head's own thin line, and a face sheared under its
   glasses). A vertex takes the weights of the core under it (found
   inwards along its normal); a thin part those of the core it hangs from, except a *sheet* (a
   thin region a fifth of the height tall: a cape, a coat's skirt), which follows the trunk by
   height alone (with the limbs' weights by nearness it bent with them like dough). *Pieces*
   (a split model, as a part-segmented AI model's pants, cape, torso and head) are each filled
   alone, every core voxel the piece's it lies deepest in; where two meet along a seam (a loop
   of vertices they share) the core is joined, elsewhere kept apart, the largest seams first
   and as a tree (a second seam between parts already joined is a touch: fingertips fused to a
   thigh had smeared a glove down the leg); weights are shared across a seam, not across a touch
   or onto a sheet. Where the volume can't be read (no two feet, no arms clear of the body,
   nothing thick enough) the first rig places the bones from the outline alone
   (`charimp/autorig.rs`, `IMOQ_AUTORIG=outline` asks for it; a note says why): the outline
   sliced at heights, the crotch the highest slice with nothing across the middle, the neck the
   narrowest slice from 75 to 95% up, the hands the furthest points out, vertices weighted by
   region and by distance over each part's thickness. It reads a hood as a head and a cape as
   arms: on a hooded, caped model it put the neck inside the hood and the wrists at the
   fingertips, and the body came out stretched. A model rigged from its shape is known to stand
   upright on its soles (`Model::standing`), which the fit uses: its head goes along the body's
   head bone by its own up (by the line from its hips to its head joint, a hood's bulk leant
   the face 6 degrees further down), and its feet turn only about the vertical and keep their
   length (by the joints, an ankle lower than Kite's tipped the toes down). *Turn and tilt*
   (the bone table's two columns, `--turn` / `--tilt <joint>=<degrees>`): a part turned about
   its own length, or tipped about the body's side-to-side line (positive lifts its front).
   The head is the use: Kite's motions hold his head bone 11 degrees forward standing and 15
   running or in the stance, and his own face is modelled to look level so; a model with a
   level face on that bone looks at the ground, most under a hood. `--tilt head=11` levels it
   standing (the default stays 0: the bone as the body has it). *Own
   proportions* (the default; off: **Keep the model's proportions** unticked,
   `--body-proportions`): a model far from the body's build (Big Smoke's short legs and long
   trunk on Kite stretched his limbs 1.9 times: stilt shoes, slab arms) gives the body its own
   lengths instead (`fit::proportions`, `Target::rescale`): the model at the body's height, each
   arm and leg bone's child translation scaled to the model's length (both sides alike), the
   trunk's joints by its hips-to-shoulders length, the collars and hips by its widths, and the
   ankles' height by the model's (the toe joints' translations: the body's ankle above its toe
   joint, which lies on the ground, against the model's above its lowest point), and the hip
   height and root motion (the nodes above the pelvis, `footsteps` with them) by its legs' and
   ankles' (by the legs alone, a model with lower ankles than Kite's boots stood in the air).
   The scales go into the export's node translations, its inverse bind matrices and every
   animation's translation keys, which the game's import carries into the motions. The trunk's
   joints then stay the model's own, not snapped onto the body's (each snapped a different way,
   Big Smoke's parts parted and stretched his neck long); the limbs' still snap. Checked: Big
   Smoke (an .obj) as body 18 (`cbigbody`) standing in the town; a hooded, caped model in four
   pieces (24,386 triangles made 8000) as body 18 (`ccyabody`), standing in the town on Windows
   with its boots flat on the ground and its face showing under the hood (head tilted 11).
   *Motion kits* (`charimp/kit.rs`; the import window's **Motions**; `--kit <kit>`): a new
   body is a copy of the body it was made from and stands, walks and runs as that one does
   (only its attacks, spells and skills are its class's). A kit plays clips made for another
   skeleton over those motions. It's a folder: its clips (.glb or .gltf files, each a rig in a
   T-pose with its animations: an animation library as it comes, or one file a clip) and
   `kit.json`, the table:
   `{"name": "...", "about": "...", "motions": {"nut2": {"clip": "Idle_Loop", "arms":
   "nut4@1.2"}, "wal0": {"clip": "Walk_Loop"}, "run0": "Sprint_Loop"}}`. A motion is named by
   the end of its name: `nut0` to `nut4` the stands, `wal0` the walk, `run0` the run (a still
   player goes through all five stands, `player.cpp`: `nut2` on stopping in town, `nut0`
   elsewhere, and after 450 ticks on through `nut3`, `nut4`, `nut0`, `nut1`; a kit that leaves
   one out leaves the body's own pose popping in). A clip is an animation's name in any of the
   kit's files, or the name of a file that holds one. `arms` says how the arms go: left out, as
   the clip's; `"own"`, the motion's own keys; `"<motion>@<seconds>"`, held as another of the
   body's motions has them at that moment. The game draws a weapon in the hand always (it's the
   hand joint's own model, long along the joint's local Y), and a clip made for empty hands
   hangs them at the hips, a staff through the legs: the body's own motions carry it clear.
   The hold is taken as turns in the world, not under the chest, which a kit holds upright
   where Kite's motions lean (the same local keys came out 25 degrees off).
   The retarget is in the world, bone by bone: what turns the kit's bone from its bind pose
   turns the body's from where it would be in that T-pose (the body's rest pose taken there
   first: the trunk and head upright, each limb bone swung the shortest way from its parent's
   turn, the feet turned about the vertical only). A Biped's thighs hang from its lowest spine
   bone and its collars from its neck, so those follow the kit's hips and chest. The hips'
   place is the kit's by the legs' lengths, the lowest a sole comes in the clip put on the
   ground. A loop starts where its feet are as the body's own were. Lengths: the game moves a
   body by its speed, not by the motion (the run plays at velocity / 20 and moves velocity
   units a frame, so the ground goes 20 units a motion frame; the walk 3.1 at 1.1 times), so a
   walk or run is made as long as takes its feet over the ground at that pace (the library's
   walk 43 frames, its sprint 24, Kite's own 37 and 21); a stand is as long as its clip; any
   other motion keeps its length. The motions' files (`animations/<name>.json`) take the new
   length, a mark per frame, and the footstep sounds (notes of event 2, sound 0) at the frames
   the clip's feet come down, none for a stand; they are made from the files as they were,
   kept in `blender/original/animations/`, and put back when the body is written without a
   kit. One kit is built into the Studio, **Universal** (`studio/kits/universal`: a relaxed
   stand, a walk and a sprint from Quaternius's Universal Animation Library, CC0; its clips
   file cut from the library by `tools/make_motion_kit.py`, 100 KB of its 6.7 MB); others are
   folders in `<game>/studio/kits/`. `--motion <motion>=<clip>[:own-arms|:arms=<motion>[@<s>]]`
   gives one line of the table on the command line, and a clips file as the `--kit` plays only
   those: for trying clips out. Checked on the cat (an unrigged .obj) in the game on Windows:
   the stand holding a Wavemaster's staff clear at the hip through all five stands, the walk
   and the sprint with their footsteps. Only the Quaternius rig has been tried; Mixamo's bone
   names are known to the guess, its clips aren't tested.
   *Long jobs in the window:* unpacking, packing, the Blender export and import, extracting the
   movies or DATA.BIN, and the start-up work of `--assets` run on a worker thread while the main
   thread keeps the window responding (Windows no longer marks it "Not Responding") and draws a
   status box: the job, what it's working on with a count (`ps2::status_set`/`status_progress`),
   and the time so far (`busy()` in `main.cpp`, `host::set_busy`, the overlay's box). Closing the
   window lets the job finish, so no file is left half written, then exits. With `--assets`, edited
   DATA.BIN members (Blender edits imported) are packed at start-up, in parallel, instead of
   when the game first reads them, which had stalled the game mid-play with no message
   (`cdvd_overlay_prepare`).
   *The packed-member cache:* `<assets>/.cache/` keeps every member a launch packed (DATA.BIN
   members, STREAM members gzipped, sound banks) under a key of its identity and its folder's file
   names, sizes and times (as the Python tool's `stream.cache_key`; `port/assets/cache.cpp`), so a
   launch repacks, and reimports from Blender, only what changed. The key is taken after a Blender
   import, which rewrites the folder's JSON, so the next launch reuses it. Entries no launch used
   are removed at the end of start-up. A tree with every folder exported for Blender (all 1,023
   members count as edited) starts in 8.4 s with an empty cache and 1.9 s after; editing one
   glTF repacks just that member.
   *Packaging, part 1 (the base archive):* Setup builds `base.zip` from the
   [four volumes](series.md#game-data) of one region. Quarantine supplies the DATA.BIN
   catalog. The other discs supply openings, voices and cutscenes. Archive members keep
   their retail gzip data under `DATA/<category>/<name>`. The builder normalizes paths
   and stream tables so the same game code can read any region. STREAM, VOICE, movies
   and SNDDATA.BIN are stored for direct reads. Small files are deflated. On later launches
   `cdvd_mount_archive` assigns virtual sectors on demand. Setup stores regional text in the base.
   [Text and artwork](translations.md) from additional sets are cached separately.

   *Packaging, part 2 (mods):* `mods/` beside the executable (`--mods DIR`, `--no-mods`) holds mod
   folders and `.zip` archives, read over the base in the order `mods/load_order.txt` gives (a line
   per mod, later over earlier; `-name` leaves one out; unlisted mods come after, by name; the file
   is written listing them when missing). A mod folder has an unpacked tree's layout and only what
   it changes, every file an edit: files by disc path, `DATA/DATA.BIN/<category>/<name>/` members
   (packed through the cache, Blender's edits imported), `TEXT/<unit>.json`,
   `STREAM/<file>/<member>/`, `DATA/SNDDATA/<bank>/`, and the English font sheets with their
   spacing (`FONT/ef12x20.png`, `ef8x16.png`, `spacing.json`: written over the executable's own
   after it's read, `assets::patch_fonts`; the Japanese sheets aren't the port's to replace). An archive of packed files
   (`DATA/<category>/<name>`, whole disc files) is mounted as it is; one holding a folder's layout
   (or a single folder) is unpacked once into `mods/.cache` and read as a folder. The virtual disc
   is a stack of layers (`cdvd.cpp`: the base archive, the mods, then `--assets`), the topmost
   having a path giving it. Cutscene and sound edits need streams.json and SNDDATA.json: the asset
   overlay's when present, else made once per base from the mounted data (`unpack_stream` and
   `unpack_sound` with only their indexes). Modern-format movie replacements (`PSS/<name>.mp4` and
   the like) are found in any folder layer. `IMOQ_DATA_TRACE=1` logs every DATA.BIN file the game
   loads, for finding what to mod: Kite in the field is `spc/CTU1BODY.CCS` (`pc/CTH_K.CCS` is
   another character). Checked: two mods editing one TEXT unit, the later wins and swapping their
   lines swaps the town banner's name; a mod folder scaling Kite's glTF and a packed zip of the
   original, whichever is later shows; an editable zip of an inverted cutscene member plays
   inverted; a sound bank folder repacks and repoints.
   *Character swaps:* a character is found by its file's names, so another character's unpacked
   CCS folder works in a character's place once its name prefix is the target's. `--swap DONOR
   TARGET MOD` copies DONOR to MOD/DATA/DATA.BIN/TARGET (`spc/CTU1BODY.CCS` is Kite), renaming the
   prefix its animations carry (`ANM_ctu2atc0`: `ctu2`) to the target's (`ctu1`, from the file's
   name) in every file name and JSON file (`make_swap_mod`). Checked: Kite's teammate's file
   (`CTU2BODY`) swapped in plays as the player in the town, walking and standing as Kite would.
   The file's own name (its Header's) becomes the target's too: the game finds a loaded file by it,
   and a mismatch crashes as the player loads. `--unpack-ccs FILE DIR` unpacks a single CCS file
   (as stored or gzipped) for a donor. A character from .hack//frägment (same engine and CCS
   version; `ch6ib_pp`, 53 bones and 22 animations matching Kite's) unpacks and packs back byte for
   byte and plays as Kite in the town. frägment's characters come in sizes a to i (the root's
   height 50.6 to 103.2 units against Kite's 86), so the size nearest Kite's is f or g.
   A character's file holds far more than its mesh (Kite's: 36 bones, 47 models, 22 animations,
   1,463 records linking each animation file's objects to the skeleton), so a swap starts from the
   donor's CCS file; its glTF is for editing it afterwards.
   *The mod list:* the overlay's Game menu (` opens it) has a Mods window: every mod in the mods
   folder in load order, a checkbox to turn each on or off, arrows to reorder, its kind (folder,
   zip of packed files, zip in a folder's layout), what it changes (model files, text units,
   cutscene files, sound banks, other files, counted from its paths) and whether this session
   loaded it. Save writes load_order.txt (a line per mod, `-` before one that's off); mods load at
   start-up, so a change applies at the next launch, and the window says when the saved list isn't
   the one loaded. Open folder shows the mods folder. `IMOQ_OVERLAY=mods` opens the window from the
   start (`mods_list`, `mods_save` in mods.cpp).
   *Tools from the base archive:* `--unpack` reads `base.zip` when present, including
   the normalized regional files. The physical disc layout requires `--from-iso`.
   `--blender` takes a file of the game data
   (`spc/CTU1BODY.CCS`), a category (`spc`) or `all` as well as a folder: each is unpacked from the
   archive into `--blender-out DIR` (default `blender-export/` beside the executable, a mod
   folder's layout) and exported there; a folder that's there already is left as it is, its
   Blender files too (`unpack_from_game_data`). Checked: Kite's file exported that way is the
   Python tool's export byte for byte.
   Next: GPU-level replay for 180 Hz.
   *Loading at the hardware's speed (done):* the PS2's disc timing is gone. Two things held loads
   back. The drive model: `sceCdStRead` waited as a 3 MB/s drive would; it now only lets the
   other EE threads run (`kernel_yield`), keeping the drive's pace for the game's own movie player
   (which relies on its reader blocking, and plays movies only without the movie library) and with
   `IMOQ_DISC_SPEED=1`. That alone changed nothing measurable: the game's loader was the limit.
   Its File Read and Ungzip threads pass each file on through ring buffers of four 32 KB blocks,
   every wait for a block a game tick, and the idle threads see new work, and the loader sees them
   finish, a tick later: a tick or two per file however small. Scene files are now read whole,
   inflated and decoded from memory in the loader itself (`filelib.cpp` under `PC_PORT`,
   `PC_ReadEntry`), the game's way kept for directly opened files, when memory is short, and with
   `IMOQ_DISC_SPEED=1`. Measured in game frames (the scenarios, deterministic): start-up 14, 96
   and 8 frames before, now none; the town 157, now none; dungeon areas 84, 67 and 5, now none
   (each load finishes within the frame it starts). Fades and screens the game holds for a time are
   its own and unchanged. Scripted runs stay deterministic. With `IMOQ_DISC_SPEED=1` every
   scenario matches the old timing exactly; the new timing changes them all (the game reaches each
   scene sooner), so the harness's baselines are made again from it. The regression trace walks
   an object list only through live heap blocks now: a list rebuilt just after a load can hold a
   freed entry for a frame (the game doesn't walk it then).
8. **Modern rendering**, with a classic mode that reproduces the original look.
   *Texture replacement* (built, below; the Vulkan renderer draws it too): higher-resolution textures swapped in where the
   texture cache decodes a texture, drawn at their scale through the shader's scaled sampling
   (`wrap_scaled`, as render targets at `--gpu-scale` already are). The game's own files can't hold
   larger textures (GS memory is 4 MB). Steps: dumping (built), a pack's loading (`textures/` in
   a mod), the renderer using them (indexed replacements taking the palette drawn with, so
   recolours and palette animations still work; RGBA ones fixed), then mipmaps, sub-images, the
   recolour code's edited copies of body textures, and memory.
   *Built: dumping.* `--dump-textures [DIR]` (`IMOQ_TEX_DUMP`; default `texture-dump` beside the
   game) writes every paletted texture the game draws with (T8, T4, T8H, T4HL, T4HH; through the
   texture cache: the builtin and GPU renderers, not paraLLEl-GS) once, as an indexed PNG named by
   its key: a 64-bit hash of its indices, size and depth, not its palette, so a texture under any
   palette is the same one (`port/ps2/tex_dump.cpp`). The PNG keeps the indices with the first
   palette it was drawn with (the GS's alpha 0-128 as 0-255); `index.tsv` lists each with its
   size, format, GS address and host frame. Left out: textures in memory the GPU drew (offscreen
   effects read as textures) and decodes queued behind drawing. Textures are dumped as the game
   holds them: some (the area names' lettering) are stored upside down. A town's first seconds:
   44 textures, mostly 256x256 8-bit.
   *Built: every texture at once.* `--dump-all-textures [DIR]` writes every paletted texture in
   DATA.BIN's CCS files as mounted (the base and the mods) the way `--dump-textures` does, without
   playing: the first level's indices in memory order (as uploaded: the texture cache decodes them
   so, so the key is the one the game works out; the asset tools' PNGs are turned upright), the
   palette as stored, and in `index.tsv` the file and texture name (`spc/CBU1BODY.CCS
   TEX_cbu1body`). 4306 textures in 1023 files, 3406 different, in about 7 seconds (70 MB). Of the
   89 a walk through Mac Anu dumped in game, every one loaded from a file is there with the same key
   and palette (one drawn recoloured has another palette); the rest are pages the game composes as
   it runs (the font page it writes text into) and textures the recolour code edits, which only
   the in-game dump catches. Not looked into yet: STREAM's cutscene files.
   *Built: packs, drawn by the GPU renderer.* A pack is `textures/<key>.png` in a mod (folder or
   zip; `ps2::cdvd_mod_paths` lists the layers above the base), each the original's size times a
   whole factor up to 8 on both sides (`port/ps2/tex_replace.cpp`). Indexed PNGs (8 bits or fewer a
   pixel) are drawn through the palette the game draws the texture with, their own ignored; colour
   PNGs (RGB, RGBA, grey) as they are (alpha 255 the GS's 128). The texture cache works out a
   decoded texture's key when a pack is loaded (the identity-palette decode the dump uses) and asks
   for its replacement: decoded from its PNG in the background at the first sighting (the game's
   texture meanwhile; the entry is decoded again once it's ready), then the colours a palette makes
   kept by key and palette within 384 MB. `gpu::State` carries them (`hires`, its scale and id); the
   GPU renderer uploads them once by id and draws with the draw's texture scale (`u.fogcol.w`, the
   shader's `wrap_scaled`), so wrapping and clamping stay the game's. The builtin renderer and
   paraLLEl-GS draw the originals. Mods' `textures/` are personal (`content.cpp`): not compared
   online. `IMOQ_TEX_REPLACE=0` turns packs off. Tested headless in Mac Anu at `--gpu-scale 4`:
   every dumped texture at 4x with lines a quarter of a texel wide, the lines drawn on the gate,
   floor, map and HUD; at 4x as plain enlargements, a deterministic frame matching the plain run
   but for the bilinear filter's edges.
   *Imported textures at full size.* A texture the Blender import makes from a larger image than
   GS memory holds (a body's 512 KB, so 512x512 at 256 colours at most) keeps the image beside it
   (`TEX_<name>.hd.png`, the game's size times a whole factor up to 8; `"hd"` in `ccs.json`). When
   the folder is packed at launch, `cdvd.cpp` gives each to the packs (`texrep::add_hd`) as a
   colour replacement of the texture the game uploads (its key from the game's indexed PNG, rows
   bottom first as the CCS holds them). Where the game draws that texture with another palette
   (looks, recolours), each pixel moves by what its texel's palette entry moved by, so recolours
   keep the image's detail. Only the Vulkan renderer draws them; others, and other players (looks
   carry the CCS, not the image), see the game's copy. `IMOQ_TEXREP_TRACE=1` logs each registered
   image's key and each key of 256x256 or larger the renderer asks for.
   *Mipmaps:* the GS's aren't modelled (every texture is drawn from its first level, the game's
   own included), but a replacement shrunk on screen would shimmer, so each gets levels halved
   while its scale halves evenly, down to the game's own size (a 2x2 box, the GS's alpha
   averaged too). The shader picks a level per pixel from the texels it spans (the derivatives of
   its texture coordinates in the draw-uniform branch: `u.tex.w` bits 8-11 carry the count). With
   4x plain enlargements at `--gpu-scale 1` the frame is the plain one where surfaces are shrunk
   and sharper only where they're magnified (the gate's glow, the near floor).
   *Region replacements:* a long walk through Mac Anu dumped 89 textures, the keys of all but one
   page stable: the 4-bit page at 0x3000 the game writes text into ("You have new mail", names,
   "Talk") beside a font's glyphs, 22 versions in that walk. A region replacement covers a
   rectangle that stays the same: `textures/r<W>x<H>b<bits>_<x>_<y>_<w>x<h>_<key>.png`, the key that
   of the rectangle's indices; textures of that size and depth have each region hashed as they're
   decoded, and the matching ones are drawn over the texture enlarged nearest-neighbour (all at the
   first match's scale). `tools/texture_region.py DUMP X Y W H PACK` crops and names one from a dump
   (`--key` prints a dump's key: it matches the game's for all 89). The font page's glyphs (rows
   128-255, the same in all 22) replaced: the HUD's digits drawn from them at 4x, the names the game
   wrote above them its own.
   *Making a pack* (`tools/make_texture_pack.sh DUMP OUT.zip [--model M] [--rgba] [--gpu N]`):
   Real-ESRGAN's portable upscaler (`tools/fetch_upscaler.sh`, realesrgan-ncnn-vulkan, BSD-3; from
   WSL its Windows build runs on the GPU) between two steps of `imoq_texpack`
   (`tools/texpack/texpack.cpp`). *prepare* writes each dumped texture through its palette, padded
   16 pixels: wrapped round on an axis where its opposite edges match (it tiles), its edge pixels
   repeated where they don't (pieces drawn side by side: wrapping showed a seam down the middle of
   the area name's panel); its transparency as a grey image of its own. *finish* cuts the 4x
   result back and maps it onto the texture's own palette (nearest by a weighted distance, alpha
   weighed most), so recolours and palette animations still work (`--rgba` keeps full colour). The
   work folder keeps the upscaled images; prepare drops only those whose input changed, and only
   those are upscaled again. The whole dump (3407 with the font region; 811 with transparency) on
   an RTX 5060 Laptop GPU: 17 minutes, a 628 MB pack.
   *Budgets:* decoded PNGs within 512 MB (the least recently used dropped, decoded again when
   asked), the colours palettes make within 384 MB, the GPU's copies evicted with its other idle
   textures (`evict_idle`).
9. **The PS2 runtime removed** (`port/ps2`), the disc only an asset source.

Order: 0, 1, 3, 2 (the heap), 5, 2 (the rest), 6, 4, 7, 8, 9.

## Decisions

- Decomp patches carried milestones 1 to 3. At milestone 5 the branch's source became its own
  tree, `game/`, generated from the decomp (10745d3d) and the patches; the decomp stays as the
  reference, and `main`'s later fixes to it are ported to `game/` by hand.
- The modern renderer (milestone 5, stage 2) is on SDL_GPU (SDL3, already a dependency), with
  SPIR-V shaders built with the program: Vulkan first, D3D12 and Metal through SDL later.
- Online and server merge from `main`; whatever lands on `main` from here merges up after each
  milestone, not in one batch.
