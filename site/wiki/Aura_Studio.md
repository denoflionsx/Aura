# Aura Studio

Aura Studio edits game data and writes your changes to a [[Mod_folders|mod folder]]. It ships with the x64 and ARM64 builds for Windows (`imoq_studio.exe`) and Linux (`imoq_studio`).

## First start

Start Aura Studio, beside the game or anywhere. The first time, it asks for three things:

1. **The game's folder**: the one with the game (`imoq.exe` or `imoq`) and `base.zip`.
2. **The game's data**: it runs `imoq --unpack` once, into `<game>/studio/base` (about 2 GB).
3. **Your mod**: a new one, or one already in `<game>/mods`.

**Test in game** saves your changes and starts the game. The game loads the mods folder's mods, and a new mod is turned on.

## Tables and text

Every text unit is listed by what it holds, and each table is named for what it is ("Item shop: Lambda Server", "Main story event 101 (Parody Mode)").

- Records sit beside a form whose fields are labelled and explained. Hover a field for its explanation and the game's own name for it.
- Items, skills, enemies and talk tables are picked by name. Shop, treasure and trade slots can be filled or emptied. Kinds and targets are checkboxes.
- Text previews in the game's own font, with its colour codes (`#Y` … `#W`), names (`#0`) and symbols. A mark shows the widest line the game uses there, and anything the game can't hold is pointed out in words.
- Dialogue reads as a script.
- The search box finds tables by the words in them.
- Changes are marked down to the field, with a way back. **Save** (Ctrl+S) writes them.

## Pictures

Pictures lists every model file (named from the tables: enemies, weapons, characters, towns), every cutscene and the English fonts.

- See a texture large, with its palette. Click a colour to change it, or try the texture's other colourings.
- **Export** a texture to paint it in any image editor, and **Import** to put it back: fitted to its own colours, or with new ones. Mip levels are made for you.

Changes are written into the mod as you make them. For higher-resolution textures than the game's files can hold, see [[Texture_packs]].

## Sound

Sound lists voice lines (named by the game's voice tables, the party's banks by character), sound banks (effects and music: samples and MIDI sequences) and cutscene audio.

- **Play**, **Export**, or **Replace** with any WAV (converted to what its place holds), or put the original back.

## Models

- **Open in Blender** makes a model file editable in Blender, through the game's own export (a glTF in the mod). The game imports what Blender saves when it next starts. See [[Models]].
- **Import a character…** on a body turns another model into that body. It takes `.zobj`, `.gltf`, `.glb`, or an unrigged `.obj`, which is given a skeleton from its shape (a heavy one is brought down to 8000 triangles). See [[Models#importing-a-character|Importing a character]].
- In **Import a character…**, the **Motions** choice keeps the body's own stand, walk and run, or plays a motion kit's clips over them. The preview can show the model standing, walking or running, and the kit is written into the body with the import. See [[New_bodies#motion-kits|Motion kits]].

## What it writes

A mod folder in the game's layout, holding only what changed:

| What | Where in the mod |
|---|---|
| Tables and text | `TEXT/<unit>.json` |
| Models | `DATA/DATA.BIN/<category>/<file>/` |
| Cutscenes | `STREAM/<file>/<member>/` |
| Sound banks | `DATA/SNDDATA/<bank>/` |
| Voice lines | `VOICE/<BANK>.BIN/<line>.wav` |
| Font sheets | `FONT/` |

Pictures, sounds and models are written as you change them, each with its own way back. Tables and text are written when you save. A table, folder or line changed back to the original is taken out of the mod again.

## What can't change

- **A table's number of rows.** The game's code counts on them. Shops' empty slots can be filled, but there's no 25th recovery item.
- **Fields that are the game's code**, such as an NPC's behaviour or an enemy's animations. They're shown, and kept as they are.
- **The Japanese font sheets.**

## See also

- [[Mod_folders]]
- [[Models]]
- [[Texture_packs]]
