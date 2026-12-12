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
  launches. Switch languages under **Aura Settings → Game → Language**.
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

## Mods

Select the native game's `mods` folder and enable mods under **Aura Settings →
Data → Mods**. Supported browsers remember the folder handle and may ask
again for permission. The original folder remains read-only. Mod order and
the unpacked ZIP cache stay in browser storage.

UI mods use the WebGPU renderer. Press the backtick key to open the UI mods
window for script status, settings, reload and layout controls. Ctrl+F5
reloads scripts and Ctrl+F6 toggles layout mode.

## Online play

A browser can't send UDP, so `net.cpp` joins an mmo server's WebSocket instead
(`imoq_mmo`'s listener: TCP on the game's port, path `/imoq`; docs/mmo-admins.md, "Browser
players"). Under `__EMSCRIPTEN__` the guest's socket is Emscripten's WebSocket API
(`-lwebsocket.js` on `imoq_net`), made on the main runtime thread with subprotocol `imoq`, its
callbacks there too; each binary message is one protocol datagram, both ways, unchanged, and
`run_ws` feeds received ones to the same `on_packet` the UDP loop uses, as if from the server's
address. A close or error ends the session with a reason. The page's "Online server" field (or
`?server=`, kept in `localStorage`; the official `wss://dothack.online/imoq` until the player
chooses another or clears it, an empty choice kept too) passes `--join URL`: `ws://`/`wss://` URLs are kept whole
(`main.cpp`, `desktop_world.cpp`), a bare host becomes `wss://HOST/imoq` on an https page. A
browser can't host (`host` refuses with a reason). The lobby (`imoq_mmo_lobby`, docs/wire-protocol.md 7.9) is asked over its
WebSocket too (TCP on its port, `/lobby`): `lobby_list` sends lobby protocol 4's LIST, a page at a
time from `from` until the LISTING's `total`, over a short-lived socket (a `ws://`/`wss://` URL as
given, `host:port` as `ws://host:port/lobby` (`wss://` from an https page), a bare host as
`wss://host/lobby`). Each entry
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

The browser keeps server character keys in `server-keys.txt` in the save folder.
Save exports include that file. Imports merge keys, preferring the imported entry for each server.
Keep these archives private.

## Testing with a hosted archive

The preview tool can serve a local archive by byte ranges.

```sh
python3 tools/web_serve.py build/web --base /path/to/base.zip
```

Open `http://localhost:8080/?base=base.zip` to use that archive. Add
`&quick=1` to select the first saved game or `&autostart=1` to start
automatically when data is available. Use a separate browser profile for
test saves.

## Implementation notes

- `port/web/boot.js` starts the Emscripten runtime in a worker, with the game
  running on pthreads. The page writes input into shared WebAssembly memory
  and gives the worker its canvas. The software GS publishes frames in two
  buffers. WebGPU consumes the same scene records as the native Vulkan
  renderer.
- `port/host/host_web.cpp` publishes frames, consumes input events, and writes
  audio to a shared ring. The page's AudioWorklet reads the ring. WebGPU UI
  mods build their ImGui frame on the game thread and render a copy on the
  canvas thread.
- wasm32 uses 32-bit host pointers. Guest DMA addresses still have a 28-bit
  limit. Emscripten fibers switch with Asyncify and require 16-byte aligned
  stacks. WebAssembly checks callback signatures at runtime.
- IDBFS saves are flushed periodically. Restarting from Aura Settings writes
  saves, stops the worker, and starts a replacement worker with a new canvas.
