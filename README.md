# IMOQ_Recomp

A native PC port of *.hack//INFECTION* (PS2, USA SLUS-20267) for 64-bit Windows and Linux, built
from the matching decompilation in [IMOQ_Decomp](https://github.com/denoflionsx/IMOQ_Decomp) (a
submodule). There's no emulator: the game's own C/C++ is compiled for x86-64 against a PC
reimplementation of the PS2 SDK and hardware.

This `main` branch is the port, kept close to the original game. The
[`online`](https://github.com/denoflionsx/IMOQ_Recomp/tree/online) branch builds on it to make
the game's fake MMO real: multiplayer sessions, parties, trades, mail and a launcher.

You need your own copy of the game (a disc image of SLUS-20267). No game data is included or
distributed.

## What's here

- The whole game runs natively: the title, the ALTIMIT desktop with its mail, news and board, The
  World, the story's scenes and the movies, with sound. Saves go to a memory card folder next to
  the game.
- Two renderers: paraLLEl-GS on Vulkan (the default, with super-sampling) and a built-in software
  one.
- 16:9 widescreen (`--widescreen`): a wider 3D view, with the 2D kept in proportion.
- A smaller HUD (`--hud-scale`, or the tools menu while playing).
- Gamepads and keyboard, with every button rebindable.
- Local co-op (`--coop`): a second gamepad controls the first party member.
- A tools menu on `` ` `` (the key left of 1): the controller settings, the HUD size, and the
  debugging windows (performance, party members, warp, save anywhere, GS capture).

## Running

```sh
imoq --iso game.iso [--widescreen] [--fullscreen] [--scale N] [--coop]
```

The game looks for `game.iso` next to it if `--iso` isn't given. [docs/building.md](docs/building.md)
lists every option (an unknown option prints them too, to the terminal or to `imoq.log`), the
controls and the debugging tools.

## Building

```sh
git submodule update --init
tools/decomp_patches.sh apply
cmake --preset linux -B build/linux-game -DIMOQ_BUILD_GAME=ON   # or the windows preset
cmake --build build/linux-game
build/linux-game/imoq --iso game.iso
```

[docs/building.md](docs/building.md) has the requirements (clang, CMake and Ninja, llvm-mingw for
Windows), the presets and the build options.

## Documentation

- [Building and running](docs/building.md): requirements, presets, options, controls, tools.
- [Porting plan and architecture](docs/porting-plan.md): how the port is put together.
- `tools/item_db.py`: builds an item lookup page from the decomp's tables, with every item's stats
  and where to get it.
