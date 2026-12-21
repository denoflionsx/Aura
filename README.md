# Aura

Aura is an unofficial source port of the four US PlayStation 2 *.hack* games for Windows, Linux, Android and the web.
It builds on the four-volume Super-ROM from [IMOQ_Decomp](https://github.com/denoflionsx/IMOQ_Decomp), the separate decompilation project.

## Play

Use your own US disc images of **Infection**, **Mutation**, **Outbreak** and **Quarantine**.
The game builds `base.zip` (about 6.5 GB) locally. Keep it beside `imoq.exe` or `imoq` and back up your `memcard` folder.
No game data is included.

- Download the **x64** build for Intel or AMD, or **ARM64** for Windows on Arm and 64-bit Arm Linux. For a phone, see [Aura on Android](docs/android.md).
- In a [browser](docs/web.md), select the same four images or an existing `base.zip`. Export your saves before clearing site data.
- The original story is playable offline. Use `--coop` for a second local player. For multiplayer, see the [online branch](https://github.com/denoflionsx/Aura/tree/online).
- Open the toolbar with the backtick key or both controller sticks (**L3 + R3**). Use the in-game desktop’s **PC Settings** for widescreen, rendering, autosave and mods.
- The game's text and pictures can be French, German, Italian or Spanish: choose **PC Settings > Game > Language** and restart. The game finds your own **European** disc images beside it or with your US ones, or asks for them. Quarantine's disc is required; each other volume's adds its own story, and **Language discs** on the same page adds one later. Aura's own menus follow; the films are still English.
- [Aura Studio](studio/README.md) edits mods. [Obsidian and Aero](examples/ui-mods/) provide alternative interfaces.

## Build

Install Clang with C++20 support, CMake 3.24+, Ninja and Python 3. On Linux, install SDL's display and audio development dependencies.

```sh
git submodule update --init
cmake --preset linux -DIMOQ_BUILD_GAME=ON
cmake --build --preset linux
build/linux/imoq
```

Use `windows-clang` for native Windows x64 or `windows-clang-arm64` for Windows on Arm.
The `linux` preset uses the host CPU. For cross-compilation, movies, Vulkan, release packages and tests,
see [Building Aura](docs/building.md).

## Source

- [Architecture](docs/porting-plan.md) and [the four volumes](docs/series.md)
- [Tests](docs/testing.md) and [environment variables](docs/environment.md)
- [UI mods](docs/ui-mods.md), [Lua API](docs/ui-mods-api.md) and [custom player models](docs/custom-models.md)

Aura's original code is released under [CC0 1.0 Universal](LICENSE).
The game, upstream code and third-party components retain their own rights and licenses.
Release archives include the applicable notices in `licenses/`.
