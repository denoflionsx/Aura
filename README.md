# Aura

Aura is an unofficial source port of the four US PlayStation 2 *.hack* games for Windows, Linux and the web.
It builds on the four-volume Super-ROM from [IMOQ_Decomp](https://github.com/denoflionsx/IMOQ_Decomp), the separate decompilation project.

## Play

Use your own US disc images of **Infection**, **Mutation**, **Outbreak** and **Quarantine**.
The game builds `base.zip` (about 6.5 GB) locally. Keep it beside `imoq.exe` or `imoq` and back up your `memcard` folder.
No game data is included.

- Download the **x64** build for Intel or AMD, or **ARM64** for Windows on Arm and 64-bit Arm Linux.
- In a [browser](docs/web.md), select the same four images or an existing `base.zip`. Export your saves before clearing site data.
- Choose **The World** to play alone, host or join. Use matching game and server builds. See [online play](docs/online.md) and the [server guide](docs/mmo-admins.md).
- Use Vulkan rendering, widescreen, local co-op and optional autosave. [Aura Studio](studio/README.md) edits mods. [Obsidian and Aero](examples/ui-mods/) add configurable interfaces and hotbars.
- The game's text and pictures can be French, German, Italian or Spanish: put your own **European** disc images beside the game or with your US ones, then choose **PC Settings > Game > Language** and restart. Quarantine's disc is required; each other volume's adds its own story. Aura's own menus and the films are still English.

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
- [UI mods](docs/ui-mods.md) and [Lua API](docs/ui-mods-api.md)
- [Changelog](docs/changelog.md)

Aura's original code is released under [CC0 1.0 Universal](LICENSE).
The game, upstream code and third-party components retain their own rights and licenses.
Release archives include the applicable notices in `licenses/`.
