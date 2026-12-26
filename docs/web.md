# The web build

Aura runs in the browser using WebGPU or the software GS. Choose four disc
images from one region (US, PAL, JP or KR) or an existing `base.zip`.

## Build and run

Install the pinned Emscripten SDK and activate it in your shell.

```bash
bash tools/fetch_emsdk.sh
source tools/emsdk/emsdk_env.sh
cmake --preset web
cmake --build --preset web
python3 tools/web_serve.py build/web
```

Open [localhost:8080](http://localhost:8080/) in Chrome or Edge. Host the
player over HTTPS with the same headers as the preview tool. Shared WebAssembly
memory requires `Cross-Origin-Opener-Policy: same-origin` and
`Cross-Origin-Embedder-Policy: require-corp`.

Use `web-release` for a smaller WebAssembly file. Keep `imoq.js.symbols` from
that build for crash reports.

### WebGPU

Put the host's `slangc` on PATH or set `-DIMOQ_SLANGC=/path/to/slangc`.
Fetch the pinned Dawn port into Emscripten's cache before building.

```bash
bash tools/fetch_emdawnwebgpu.sh
cmake --preset web -DIMOQ_SLANGC=/path/to/slangc
cmake --build --preset web
```

WebGPU draws the port's scene records at the canvas resolution. The software
GS provides the fallback when WebGPU or the shaders are unavailable. Add
`?gpu=0` to use the software GS. The player's log shows the active renderer.

### Node tests

The `web-node` preset builds the headless game. It uses the host filesystem
and reads `IMOQ_*` environment variables.

```bash
cmake --preset web-node
cmake --build --preset web-node
IMOQ_MEMCARD=/path/to/memcard node build/web-node/imoq.js --base /path/to/base.zip --no-mods --frames 1500 --deterministic
```

## Play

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
