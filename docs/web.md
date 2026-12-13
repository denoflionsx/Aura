# The web build

Aura runs in the browser using WebGPU or the software GS. Choose four disc
images from one region (US, PAL, JP or KR) or an existing `base.zip`.

## Build and run

Install the project's Emscripten SDK and activate it in your shell.

```bash
bash tools/fetch_emsdk.sh
source tools/emsdk/emsdk_env.sh
cmake --preset web
cmake --build --preset web
python3 tools/web_serve.py build/web
```

Open [localhost:8080](http://localhost:8080/) in Chrome or Edge. The development server sets the COOP and COEP headers required for shared WebAssembly memory. Use the same headers when hosting the page. See [WebGPU](#webgpu) for renderer dependencies.

- **Game data**: a chosen `base.zip` is read from the disk a slice at a time as the game needs it
  (WORKERFS), never copied. For testing, `web_serve.py --base /path/to/base.zip` serves it too, and
  `?base=base.zip` reads it from there by byte ranges instead (it keeps what it has read in memory,
  so only for tests). `&quick=1` ticks Quick start, `&autostart=1` starts at once.
- **Saves**: `memcard/` and `imoq.ini` live in the browser's IndexedDB (IDBFS), written back every 10
  seconds and when the page closes. A chosen memory card folder is copied over them at the start.
  If IndexedDB doesn't answer within 8 seconds (another copy of the page holding it), the game
  starts without them and its saves last until the page closes.
- **How it fits together**: the page (`port/web/index.html`) starts a worker (`port/web/boot.js`)
  that becomes Emscripten's main thread; file access from every thread goes there. `main()` and
  the game run on pthreads. The page and the game share the wasm memory: the page writes the held
  keys and the gamepad as pad state (keys are the native build's defaults). The page hands its
  canvas to the worker, which draws it each animation frame: the web host
  (`port/host/host_web.cpp`) writes each software frame into one of two buffers and publishes it,
  and the worker copies the newest to the canvas (with WebGPU, see below).

### Release build

Use the `web-release` preset for a smaller WebAssembly binary. It keeps the function names in a separate `imoq.js.symbols` file for crash reports. Use [the release pipeline](building.md#releases) to package the site with licenses.

### Headless tests under Node

The `web-node` preset builds `build/web-node/imoq.js` and `imoq.wasm`. It reads files from the host and passes through `IMOQ_*` environment variables.

```bash
cmake --preset web-node
cmake --build --preset web-node
IMOQ_MEMCARD=/path/to/memcard node build/web-node/imoq.js --base /path/to/base.zip --no-mods --frames 1500 --deterministic
```

## WebGPU

- Select a `base.zip` or all four ISOs together. A selected `base.zip` is
  read in slices. When you choose ISOs, Aura builds and stores the archive in
  the browser's origin-private filesystem. Allow 7.6 GB for setup.
- With a stored or selected `base.zip`, use **Add language discs** on the start
  page and select all four ISOs for each additional region. Start the game to
  import their text and artwork. The browser keeps them in IndexedDB for future
  launches. Switch languages under **PC Settings → Game → Language**.
- Saves and `imoq.ini` stay in IndexedDB. Import a memory card folder, a single
  save folder, or a ZIP containing either. Use **Download saves** to export
  the card. You can extract the ZIP into the native client's `memcard` folder.
- Choose **Local co-op** to give a party member to a second gamepad. With one
  gamepad and co-op enabled, the keyboard controls player one.
- The page offers a 16:9 or 4:3 view, full screen, sound, and screenshots.
  Sound starts after a user gesture. Movies and 2D screens keep their
  intended aspect ratio.
- Hold the right mouse button and move to turn the camera. In the field or
  dungeon, Tab selects the nearest target and cycles forward. Shift+Tab
  cycles backward. Esc clears the target.

| Controls | Keys |
| --- | --- |
| Left and right sticks | WASD and IJKL |
| D-pad | Arrow keys |
| Cross, Circle, Square, Triangle | Z, X, C, V |
| L1, R1, L2, R2 | Q, E, Page Up, Page Down |
| Select enemy, clear target | Tab (Shift reverses), Esc |
| Select heal recipient | Ctrl+F1 through Ctrl+F3 |
| Toggle auto-attack when enabled | R |
| L3, R3, Start, Select | F, H, Enter, Backspace |
| Screenshot | F9 |

- **slangc**, as for the Vulkan renderer (pass `-DIMOQ_SLANGC=/path/to/slangc` if it isn't on
  `PATH`). Without it the web build draws software frames only.
- **Emdawnwebgpu**, Dawn's `webgpu.h` for Emscripten. Download it into emsdk's cache once:

  ```bash
  tools/fetch_emdawnwebgpu.sh
  ```

How it fits together:

- **Thread.** The canvas belongs to the boot worker (`boot.js`, Emscripten's main thread), which
  calls `imoq_web_render_tick` each animation frame. The renderer reads the newest records
  (`render::acquire_frame_pair`) there, apart from the game's thread, as the native renderer does
  on its own. A worker shows a WebGPU frame only when it returns to its event loop, which the boot
  worker does between frames and the game's thread never does. boot.js makes the device
  (`Module.preinitializedWebGPUDevice`) before the runtime starts.
- **Shaders.** The same Slang files as the Vulkan renderer, compiled with `-DIMOQ_WGSL -target wgsl`
  and embedded by `tools/embed_wgsl.py`. `port/vk/shaders/bindings.slang` holds the differences:
  WebGPU has no push constants, so push blocks are uniforms at group 1; a combined image sampler
  becomes a texture and a sampler, so texture *n* is at binding 2*n* and its sampler at 2*n* + 1;
  clip space's y points up in WebGPU, so vertex shaders flip it (`FLIP_CLIP_Y`, `CLIP_Y`). The
  SPIR-V for Vulkan is unchanged by all three. Slang's WGSL numbers vertex inputs by semantic, not
  in declaration order, so `embed_wgsl.py` checks the locations the vertex layouts are written for.
- **Per-frame data.** One stream buffer a frame holds the draw uniforms, bones, push blocks and
  the frame's vertices, written in one `writeBuffer` before the frame is submitted, and read at
  dynamic offsets.
- **Movies** come as pictures (`present`), which the renderer shows while they keep arriving.
- **MSAA**: 4x only (WebGPU has 1 or 4 samples; PC Settings offers Off or 4x). The scene's passes
  draw into 4-sample colour and depth, resolved into the picture at each pass's end; after a pass
  draws on the resolved picture (DoF, the screen effects), the next scene pass copies it back into
  the samples first (vk_renderer.cpp's restore). WebGPU resolves colour only, so DoF reads sample 0
  of the depth, copied into a 1x depth by a small WGSL pass. The UI mods' pictures stay 1x.
- **Not ported**: interpolation (the dynamic timestep, the default, doesn't need it).

## Game data from the disc images

A player without `base.zip` chooses their disc images of the four volumes instead, and the game
builds `base.zip` from them as the native build does on its first start (`main.cpp`,
`assets::collect_volumes` and `write_base`), into the browser's own storage. Later starts read it
from there and need no file at all; the page says it's there and can delete it.

- **Where it goes.** The Origin Private File System, mounted at `/store` by `boot.js`. A worker
  reads and writes OPFS files synchronously, as Emscripten's file calls need, but opening one is
  asynchronous; so `boot.js` opens a pool of 16 before the runtime starts, and its file system
  (`STOREFS`) maps the game's paths onto them, with `manifest.json` saying which path each holds.
  Creating, renaming and removing are changes to that map. The build needs four at once at most:
  `base.zip.tmp`, the two Japanese voice streams built on the way (0.8 GB), and an old `base.zip`.
- **Space.** About 7.6 GB free while it's built (6.5 GB after). The page asks the browser to keep
  the storage for good (`navigator.storage.persist()`), and the build stops at once with a message
  when the browser offers less.
- **Progress.** The builder's status (`host::set_busy`, `present_status`) is shown on the page.
- **One tab.** OPFS lets one worker hold a file at a time: a second tab of the game finds the
  storage busy and says so.

## Sound, mouse and display

- **Sound.** A thread in the web host mixes the game's sound ahead (about 64 ms) into a ring in the
  wasm memory, and an AudioWorklet on the page (`port/web/audio_worklet.js`) plays it from there.
  Browsers start sound only after a click or a key, so with `?autostart=1` it starts at the first
  one. While nothing plays it (before that, or muted), the game's audio output counts as off, so
  streams don't wait for it. The worklet logs when the ring runs dry.
- **Mouse.** The page writes mouse events to a second ring, which the host takes each frame, as
  `host/input.cpp` takes SDL's: clicks on the game's own screens, right-click to go back, the wheel
  for lists and the camera's distance. Holding the right button and moving turns the camera (the
  native build's mouse camera, on here). Positions go through the picture's place on the canvas.
- **Page.** Full screen, a sound switch, and the speed: the game's frames a second and the canvas's.
- **Widescreen.** The game's view follows the canvas's shape (free aspect, as the native window:
  `imoq_web_canvas_size` calls `ps2::set_window_aspect`). The page's picture is 16:9 by default,
  with a 16:9 / 4:3 switch kept in the browser; full screen takes the screen's own shape. 2D screens
  and movies stay 4:3 with the ambient backdrop. The software frames are letterboxed to their shape.

## Saves, screenshots, co-op, PC Settings and mods

- **Saves out and in.** The page reads the kept memory card straight from IDBFS's IndexedDB
  database (`/save`, store `FILE_DATA`), so "Download them" works before a start too; while the game
  runs, the Saves button has `boot.js` write its saves there first. The zip (`port/web/zip.js`,
  stored) holds the save folders at its top, as the native `memcard` folder does. The memory card
  chooser takes such a zip as well (stored or deflated, through `DecompressionStream`), or a zip of
  the `memcard` folder or of one save folder. The game's keys to the player's characters on servers
  that keep them (`server-keys.txt`, `online.cpp` `char_key`: one `SERVERID KEY` line per server) are
  written to the working folder, `/save`, so they're kept with the saves; the zip carries them at
  its top beside the save folders. A chosen zip or folder with one at its top adds its lines to the
  kept file, ahead of the lines already there (the game takes a server's first line), so no key is
  lost. Natively the file sits beside the game, not in `memcard`.
- **Screenshots.** The Screenshot button or F9: `boot.js` reads the canvas (`convertToBlob`) in the
  task that drew it, as a WebGPU canvas's picture is only readable until it's shown; the page saves
  the PNG.
- **Local co-op.** The start screen's "Local co-op" passes `--coop`. Port 2's pad is WebShared words
  13 and 14, and word 15 says the game runs with co-op; as natively, port 2 gets a second gamepad,
  or the only one while the keyboard stays with port 1.
- **PC Settings.** The game's desktop pages (`desktop_options.cpp`), as natively, with what doesn't
  apply in a browser left out: on Display, the picture's shape (the page's), smooth edges and
  smooth motion (not ported) and V-sync (the browser paces frames); Game has only Quick pickup,
  Autosave, its files, Room changes and Party orders (the window, the renderer and the name are the page's); Data shows only the game data
  and the mods, and Data and Mods appear only with a mods folder.
- **Restart now.** The game ends (`host_web.cpp`'s `pump_events`, then `main.cpp` posts
  `restart`); the page has the saves written, ends the worker, and starts a new one on a new canvas
  (a canvas hands its drawing to one worker only) with the same choices, without copying the memory
  card again. `boot.js` tries the game data storage again for a few seconds, as the old worker's
  handles close a moment after it ends.
- **Mods.** The player chooses the native game's `mods` folder (its folders, zips and texture
  packs). Where the browser can (`showDirectoryPicker`: Chrome, Edge) the folder's handle is kept in
  the page's IndexedDB and read again at each start after asking for access; elsewhere it's chosen
  at each visit. `boot.js` mounts the files with WORKERFS at `/modsrc`, read a slice at a time, and
  makes `--mods /mods` of folders in memory whose files are links to them: what the game writes
  beside a mod's files (a glTF import's converted pictures, `.cache`'s unpacked zips) lands in memory
  for that run, and the player's folder is never written. `load_order.txt` is a link to
  `/save/mods_load_order.txt`, kept with the saves (`write_order` writes through a link), so the
  Mods page's choices last. Packed members (`assets/cache.cpp`) are kept with the saves too, in
  `/save/modcache` (unused ones swept at each start), so a start reuses the last one's; a CCS is
  stored under its folder's key from before packing, as the folder is made again at each start
  without what packing wrote in it.
- **Exceptions.** The code that reports errors by exceptions (`port/assets/`, `cdvd.cpp`,
  `main.cpp`) is built with Emscripten's exceptions (`-fexceptions`, JavaScript-based, which
  Asyncify allows); the rest without, for speed. Without them a throw the native build catches (the
  glTF importer's, for one) stops the game.
- **UI mods.** Dear ImGui drawn by the WebGPU renderer (`imgui_impl_wgpu`), in place of the native
  overlay (`debug_overlay.cpp`, SDL and Vulkan): `port/web/web_overlay.cpp` builds the frame on the
  game's thread, as natively, as UI mods read the game there, and keeps a copy of its draw lists,
  which the canvas's thread draws over the picture each animation frame (one lock for the context,
  its textures and the copy). The WebGPU backend starts on the canvas's thread, so its flags are set
  when the context is made and the first frames' textures wait for it. Mods' own textures
  (`overlay::make_texture`) are made there too, from ids the game's thread hands out. The page sends
  keys (SDL's scancodes, the USB HID usages) and typed characters through the event ring (kinds 6,
  7 and 8), so mods' hotkeys, text boxes, and the game's name entry work; while a text box or the
  name entry has the keys, WebShared word 16 tells the page to leave them off the pad. A window under
  the pointer keeps clicks from the game. `` ` `` opens a window of the mods' scripts (load again,
  move windows, settings, hotkeys). `port/web/sdl_shim/SDL3/SDL.h` gives the shared code the SDL
  names it takes (key names, the clipboard and links, done by the page). Scripts are named by their
  path below `ui/` lexically, as `fs::relative` would resolve the links the mod folders are made of.
  The map and portrait pictures (`overlay::map_texture`, `heads_texture`) are drawn by
  `wgpu_renderer.cpp` after the scene, as `vk_renderer.cpp` draws them: the map layer's prims into a
  512 square, the heads layers' meshes a slot at a time into a 256 square copied into a strip of
  four (slots not drawn keep their picture). WebGPU keeps viewports inside the target, so the
  screen's rectangle is mapped onto the picture in clip space instead: each head mesh's MVP is
  premultiplied by the remap, and the map's UI vertices are remapped in a copy. The overlay hands
  out two reserved texture ids for them, mapped to the renderer's views on the canvas's thread.
- **Online play.** A browser can't send UDP, so `net.cpp` joins an mmo server's WebSocket instead
  (`imoq_mmo`'s listener: TCP on the game's port, path `/imoq`; docs/mmo-admins.md, "Browser
  players"). Under `__EMSCRIPTEN__` the guest's socket is Emscripten's WebSocket API
  (`-lwebsocket.js` on `imoq_net`), made on the main runtime thread with subprotocol `imoq`, its
  callbacks there too; each binary message is one protocol datagram, both ways, unchanged, and
  `run_ws` feeds received ones to the same `on_packet` the UDP loop uses, as if from the server's
  address. A close or error ends the session with a reason. The page's "Online server" field (or
  `?server=`, kept in `localStorage`) passes `--join URL`: `ws://`/`wss://` URLs are kept whole
  (`main.cpp`, `desktop_world.cpp`), a bare host becomes `wss://HOST/imoq` on an https page. A
  browser can't host (`host` refuses with a reason), and `spawn.cpp` (a hub's instance processes)
  does nothing. The lobby (`imoq_mmo_lobby`, docs/wire-protocol.md 7.9) is asked over its
  WebSocket too (TCP on its port, `/lobby`): `lobby_list` sends lobby protocol 3's LIST, a page at a
  time from `from` until the LISTING's `total`, over a short-lived socket (a `ws://`/`wss://` URL as
  given, `host:port` as `ws://host:port/lobby`, a bare host as `wss://host/lobby`). Each entry
  carries the address browsers join it at (`ws`, from the server's `public-ws`), and
  `join_lobby_session` joins that directly, without the lobby's UDP introduction; entries without
  one show "No browsers". The page's `?lobby=` passes `--lobby`. `IMOQ_TEST_LOBBY=1` logs the
  lobby's list at start, `=join` also joins the first session the game can. The online windows are the native
  overlay's, shared through `port/host/overlay_online.cpp`; `web_overlay.cpp` handles their keys
  (F4, F6, F7, F8, T) and has its own copy of the chat calls UI mods make. The page keeps F4 and
  F6 to F8 from the browser, and keys typed into its own text boxes from the pad. Hosting the site
  with a server: `site/Caddyfile.example` proxies `/imoq` to it, so players use
  `wss://SITE/imoq`, and `/lobby` to a lobby. Test locally against `imoq_mmo --base DIR --port 47990 --any-content`, with
  `node build/web-node/imoq.js ... --join ws://127.0.0.1:47990/imoq`.
- **The log.** Repeated lines count up, the log isn't redrawn while text in it is selected, and
  Copy log copies the last 5000 lines.

## How it differs from the native builds

- **Pointer width.** wasm32 has 32-bit native pointers. The guest DMA arena uses the same 28-bit address limit as the x64 and ARM64 builds.
- **Function pointers.** WebAssembly checks indirect call signatures at runtime. Interrupt handlers use the SDK's `int(int)` signature.
- **Game threads are Emscripten fibers** (`fiber.cpp`), switched with Asyncify. Each fiber's stack
  must be 16-byte aligned: the compiler relies on it, and on wasm32 `malloc` only promises 8.
- **Threads are Web Workers.** The port starts many host threads, so the pool holds 64
  (`PTHREAD_POOL_SIZE`), and the main thread is proxied to a worker (`PROXY_TO_PTHREAD`).
- **Exit.** On the way out, Node's main thread calls `process.exit`, because the workers would keep
  the process alive (`main.cpp`).
