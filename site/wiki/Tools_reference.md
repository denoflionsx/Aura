# Tools reference

The game itself (`imoq`, `imoq.exe` on Windows) carries the tools for making mods, as command-line options. Run them from the game's folder. Settings that start with `IMOQ_` are environment variables.

## Game data

| Option | What it does |
|---|---|
| `--iso PATH` | Give one image per volume from US, PAL, JP or KR. Additional complete sets supply text and artwork. |
| `--language ID` | Start with an available language or a [[Mod_folders#translations|translation mod]]. |
| `--unpack DIR` | Writes the game's data into `DIR` as an unpacked tree (from `base.zip`, or the disc with `--from-iso`): the layout mod folders follow. [[Aura_Studio]] runs it for you the first time. |
| `--unpack-ccs FILE DIR` | Unpacks a single model file (as stored or gzipped). |
| `--extract-movies DIR` | Writes the disc's movies as `DIR/PSS/<NAME>.mkv`. |
| `IMOQ_DATA_TRACE=1` | Logs every file of the main archive the game loads, for finding what to mod. |

## Mods

| Option | What it does |
|---|---|
| `--mods DIR` | Reads mods from `DIR` instead of `mods/` beside the game. |
| `--no-mods` | Starts without mods. |

## Models

| Option | What it does |
|---|---|
| `--blender PATH` | Exports a model file (`spc/CTU1BODY.CCS`), a category (`spc`) or `all` for Blender, into `--blender-out DIR` (default `blender-export/`), laid out as a mod folder. |
| `--blender-import PATH` | Imports a folder's Blender edits without starting the game. |
| `--swap DONOR TARGET MOD` | Puts the character in `DONOR` in `TARGET`'s place, in the mod `MOD` ([[Models#character-swaps|Character swaps]]). |
| `IMOQ_TEST_BODY=N` | Kite uses body N, whatever the save says ([[New_bodies]]). Only in a game built from source: the released packages ignore testing switches. |

## Textures

| Option | What it does |
|---|---|
| `--dump-textures [DIR]` | Writes every texture the game draws while playing, named by its key ([[Texture_packs]]). |
| `--dump-all-textures [DIR]` | Writes every texture in the game's model files, without playing. |
| `IMOQ_TEX_REPLACE=0` | Turns texture packs off. |
| `tools/make_texture_pack.sh` | Makes a whole pack from a dump with an upscaler (in Aura's source). |
| `tools/texture_region.py` | Crops and names a region replacement from one dumped texture (in Aura's source). |

## UI mods

| Option | What it does |
|---|---|
| `IMOQ_UI_MOD=dir[;dir]` | Loads UI mod folders from anywhere as well. |
| `IMOQ_UI_BUDGET=N` | A frame call's instruction budget (2,000,000). |
| `IMOQ_UI_MEMORY=MB` | A mod's memory cap (32). |
| `--ui-mods-selftest` | Runs the UI mod runtime's own checks; the results go to `imoq.log`. |
| Ctrl+F5 | Loads every UI mod's scripts again. |
| Ctrl+F6 | Layout mode: move and resize mods' windows. |

## Aura Studio

`imoq_studio` (`imoq_studio.exe` on Windows) is the data editor ([[Aura_Studio]]). It also runs the character import without its window:

```
imoq_studio --import-character <source> <body export .gltf> [--preview <png>]
    [--map <bone>=<joint>] [--turn <joint>=<degrees>] [--tilt <joint>=<degrees>]
    [--body-proportions] [--triangles <n>] [--dry]
    [--new-body <name> [--base <cast member>] [--class <class>]]
    [--kit <kit> [--motion <motion>=<clip>[:own-arms|:arms=<motion>[@<seconds>]]]]
    [--pose <motion>:<seconds>]
```

- `--new-body` adds the import as a new body instead of writing it over the body ([[New_bodies]]).
- `--kit` takes a kit's folder or `Universal`. `--motion` plays a clip over one of the body's motions, in place of the kit's own line for it.
- `--pose` shows the `--preview` picture at that moment of a motion.
