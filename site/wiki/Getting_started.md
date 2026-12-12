# Getting started

This page covers putting mods in, turning them on and off, and the order they're read in. To make a mod, read [[Mod_folders]] next, or start [[Aura_Studio]].

## The mods folder

The game reads mods from the `mods` folder beside it (beside `imoq.exe` on Windows, `imoq` on Linux). Each mod is one of these:

- **a folder**, laid out like the game's unpacked data and holding only what it changes ([[Mod_folders]]);
- **a `.zip` of a folder** like that, unpacked once into `mods/.cache` and then read as a folder;
- **a `.zip` of packed files**, whole files of the game's data by path, mounted as it is.

A mod's name is its folder's name, or its zip's file name.

```
mods/
  load_order.txt
  kite-recolour/          a folder mod
    DATA/DATA.BIN/spc/CTU1BODY.CCS/...
  hd-textures.zip         a texture pack
  unit-frames/            a UI mod
    ui/frames.lua
```

## Turning mods on and off

Open the **Mods** window, from either of these places:

- the game's desktop: **PC Settings**, then **Data**, then **Mods**;
- the tools menu: press `` ` `` (the key left of 1), then **Game**, then **Mods**.

It lists every mod in the folder in load order, with:

- a checkbox to turn each one on or off;
- arrows to move it up and down;
- its kind (folder, zip of packed files, zip in a folder's layout);
- what it changes (model files, text units, cutscene files, sound banks, other files);
- whether this session loaded it.

**Save** writes the list. Mods load when the game starts, so a change takes effect at the next start. The window says when the saved list isn't the one that's loaded. **Open folder** shows the mods folder.

> **Tip** UI mods can be loaded again without a restart: Ctrl+F5, or **Load again** in the Mods window. See [[UI_mods]].

## Load order

Mods are read over the game's data in the order `mods/load_order.txt` gives: one mod per line, later lines over earlier ones. When two mods change the same file, the later one wins.

```
kite-recolour
-old-test-mod
hd-textures.zip
```

- A `-` before a name turns that mod off.
- Mods that aren't listed come after the listed ones, in name order.
- The game writes the file, listing every mod, when there isn't one.

## Starting with other mods

| Option | What it does |
|---|---|
| `--mods DIR` | Reads mods from `DIR` instead of the `mods` folder. |
| `--no-mods` | Starts without any mods. |
| `IMOQ_UI_MOD=dir[;dir]` | Loads UI mod folders from anywhere as well, for trying one without installing it. |

## Where to go next

- [[Mod_folders]]: what goes where in a mod.
- [[Aura_Studio]]: the data editor that writes mods for you.
- [[UI_mods]]: a first UI mod in ten lines of Lua.
- [[Browser_player_mods]]: using mods in the browser player.
