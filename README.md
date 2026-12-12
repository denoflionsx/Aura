# Aura

A native PC port of the four PS2 *.hack* games, *INFECTION*, *MUTATION*, *OUTBREAK* and
*QUARANTINE*, as one game for 64-bit Windows and Linux: each volume's story leads into the next. It's
built from the 4-in-1 version of the decompilation, the `IMOQ` branch of
[IMOQ_Decomp](https://github.com/denoflionsx/IMOQ_Decomp) (a submodule, for reference; the port's own
copy of the code is `game/`). There's no emulator: the game's own C/C++ is compiled for x86-64 against
a PC reimplementation of the PS2 SDK and hardware.

This `main` branch is the port, kept close to the original game. The
[`online`](https://github.com/denoflionsx/Aura/tree/online) branch builds on it to make
the game's fake MMO real: multiplayer sessions and servers, parties, trades, mail and updates.

You need your own copies of the games: disc images of all four volumes (USA). No game data is
included or distributed.

## What's here

- The whole game runs natively: the title, the ALTIMIT desktop with its mail, news and board, The
  World, the story's scenes and the movies, with sound. Saves go to a memory card folder next to
  the game.
- The port's own Vulkan renderer, at up to four times the PS2's resolution. paraLLEl-GS (with
  super-sampling) and a software renderer are there as options (`--gs-backend`).
- 60 frames a second, if you like, for what the game draws at 30 (`--interp`).
- 16:9 widescreen (`--widescreen`): a wider 3D view, with the 2D kept in proportion.
- A smaller HUD (`--hud-scale`, or the tools menu while playing).
- Gamepads and keyboard, with every button rebindable.
- Local co-op (`--coop`): a second gamepad controls the first party member.
- PC Settings on the game's own desktop: the display, the game's options, its data and mods.
- Mods ([docs/ui-mods.md](docs/ui-mods.md) for the interface ones, in Lua): replaced textures, models,
  text, sounds and data, turned on and ordered in the game. [IMOQ Studio](studio/README.md) makes them
  without code, with models through Blender.
- Optional autosave on the way into or out of a town.
- [Browser play](docs/web.md) with WebAssembly, WebGPU, local co-op and mods.
- A tools menu on `` ` `` (the key left of 1): the controller settings, the HUD size, and the
  debugging windows (performance, party members, warp, save anywhere, GS capture).

## Running

```sh
imoq [--widescreen] [--fullscreen] [--scale N] [--coop]
```

The first start asks for the disc images of the four volumes and builds the game's data from them,
`base.zip` (about 6.5 GB), beside the game. After that the images aren't needed. They can be given on
the command line too, with an `--iso` each.

[docs/building.md](docs/building.md) lists every option (an unknown option prints them too, to the
terminal or to `imoq.log`), the controls and the debugging tools.

## Building

```sh
cmake --preset linux -B build/linux-game -DIMOQ_BUILD_GAME=ON   # or the windows preset
cmake --build build/linux-game
build/linux-game/imoq
```

[docs/building.md](docs/building.md) has the requirements (clang, CMake and Ninja, llvm-mingw for
Windows), the presets and the build options.

## Documentation

- [Building and running](docs/building.md): requirements, presets, options, controls, tools.
- [Porting plan and architecture](docs/porting-plan.md): how the port is put together.
- [UI mods](docs/ui-mods.md) and [their API](docs/ui-mods-api.md); [IMOQ Studio](studio/README.md):
  making mods.
- [Testing](docs/testing.md): how to check a change.
- [The move to the 4-in-1 version](docs/super-rom.md).
- `tools/item_db.py`: builds an item lookup page from the decomp's tables, with every item's stats
  and where to get it.
