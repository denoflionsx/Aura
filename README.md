# Aura

Aura is an unofficial source port of the four PlayStation 2 *.hack* games for Windows, Linux, Android and the web.
It builds on the four-volume Super-ROM from [IMOQ_Decomp](https://github.com/denoflionsx/IMOQ_Decomp), the separate decompilation project.

## Play

Use your own disc images of **Infection**, **Mutation**, **Outbreak** and **Quarantine** from [one region](docs/series.md) (US, PAL, JP or KR).
Aura builds `base.zip` locally. Keep it beside `imoq.exe` or `imoq` and back up your `memcard` folder.

- Download the **x64** build for Intel or AMD, or **ARM64** for Windows on Arm and 64-bit Arm Linux. For a phone, see [Aura on Android](docs/android.md).
- In a [browser](docs/web.md), select the same four images or an existing `base.zip`. Export your saves before clearing site data.
- Choose **The World** to play alone, host (US base) or join. Use matching game and server builds. See [online play](docs/online.md) and the [server guide](docs/mmo-admins.md).
- Use `--coop` for a second local player.
- Open the toolbar with the backtick key or both controller sticks (**L3 + R3**). Open **Aura Settings** from **OPTION** at the title, **Start** or Triangle on the desktop, and **Personal** or **Start** in The World.
- Setup adds your region’s text to `base.zip`. Switch languages in **Aura Settings → Game → Language** or the toolbar’s **Game → Language** menu.
- To add [languages and artwork](docs/translations.md), select **Aura Settings → Game → Language discs**, restart and choose all four discs for each additional region.
- On native Vulkan, open **Aura Settings → Graphics → Modern lighting** for [real-time lighting, diffuse GI, toon shading and grass](docs/lighting.md). The original lighting is the default.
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
- [Changelog](docs/changelog.md)

Aura's original code is released under [CC0 1.0 Universal](LICENSE).
The game, upstream code and third-party components retain their own rights and licenses.
Release archives include the applicable notices in `licenses/`.
