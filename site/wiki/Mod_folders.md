# Mod folders

A mod folder is laid out like the game's unpacked data, and holds only what it changes. Every file in it is an edit. The game reads mods over its own data, in [[Getting_started#load-order|load order]], each time it starts.

## Layout

| Path in the mod | What it replaces |
|---|---|
| `DATA/DATA.BIN/<category>/<file>/` | A file of the game's main archive, unpacked: a model file (`.CCS`) as JSON and binary pieces, with a `blender/` folder when it's edited in Blender. It's packed when the game starts. |
| `TEXT/<unit>.json` | A text unit: a table or a block of text (items, skills, dialogue, menus…). |
| `STREAM/<file>/<member>/` | A cutscene archive's member (cutscenes' models, motions and audio). |
| `DATA/SNDDATA/<bank>/` | A sound bank: its samples and sequences (effects and music). |
| `VOICE/<BANK>.BIN/<line>.wav` | Voice lines, by bank and line. |
| `FONT/ef12x20.png`, `FONT/ef8x16.png`, `FONT/spacing.json` | The English font sheets and their spacing. |
| `PSS/<NAME>.mp4` | A movie, replaced by a modern video file. |
| `textures/<key>.png` | A texture pack's replacement ([[Texture_packs]]). |
| `LANG/<id>/` | A selectable [[Mod_folders#translations|translation]] and optional artwork. |
| `LANG/game.json`, `LANG/ui.json`, `LANG/font.ttf` | Overrides for Aura’s menus and interface across all languages. |
| `ui/*.lua`, `ui/**.png`, `ui/**.ttf` | A UI mod's scripts, images and fonts ([[UI_mods]]). |
| `bodies.json` | New player bodies ([[New_bodies]]). |
| `weapons.json` | New weapons ([[New_weapons]]). |
| Any other path | A whole file of the game's data, by its path on the disc. |

A zip may hold this layout at its top, or one folder down (a zip made of the mod's folder).

> **Note** Names follow the game's unpacked tree exactly. Get that tree with [[Aura_Studio]] (it unpacks the game the first time it starts) or with `imoq --unpack DIR` ([[Tools_reference]]).

## Text and tables

Text units are JSON, written the way the unpacked data writes them. [[Aura_Studio]] edits them in words: every table is named for what it holds, and every field is labelled. Two mods that edit the same unit don't merge: the later one in the load order wins.

Some things can't change. A table's number of rows is fixed, because the game's code counts on it: a shop's empty slots can be filled, but there's no 25th recovery item. Fields that are really the game's code, such as an NPC's behaviour or an enemy's animations, stay as they are.

## Translations

Add `LANG/<id>/retail.json` to translate the game's text. Put Aura's menus and interface in `game.json` and `ui.json` alongside it. Aura discovers the language at startup. Choose it in **Aura Settings → Game → Language**.

For custom textures, put uncompressed CCS files or unpacked CCS folders in `LANG/<id>/textures/`. Set `"textures"` in `language.json` to another language ID to use its artwork. Missing artwork falls back to the base. See the [translation guide](https://github.com/denoflionsx/Aura/blob/main/docs/translations.md).

## Models

A model file's folder (`DATA/DATA.BIN/spc/CTU1BODY.CCS/`, Kite in the field) holds its pieces as JSON and binary files. When it's exported for Blender it also holds a glTF in `blender/`, and the game imports what Blender saved when it next starts. See [[Models]].

## Sound

Sound banks (`DATA/SNDDATA/<bank>/`) hold the samples and MIDI sequences of the game's effects and music. The game packs them again and points to them. Voice lines are WAV files by bank and line. The game places a mod's lines past their bank's end and points its voice tables at them, so a line can be longer than the original. [[Aura_Studio#sound|Aura Studio's Sound view]] converts any WAV to what its place holds.

## Fonts

`FONT/ef12x20.png` and `FONT/ef8x16.png` are the English font sheets, and `FONT/spacing.json` their letters' widths. They're written over the game's own after it reads them. The Japanese sheets can't be replaced.

## Movies

A modern video file named like the disc's movie (`PSS/<NAME>.mp4`, `.mkv`, `.webm` or `.mov`) plays in its place. It can be in any folder mod. `imoq --extract-movies DIR` writes the disc's own as `DIR/PSS/<NAME>.mkv`, for a starting point.

## Finding what to change

- **Run with `IMOQ_DATA_TRACE=1`.** The game logs every file of its main archive it loads (in `imoq.log`). Walk to what you want to change and look at the log. Kite in the field is `spc/CTU1BODY.CCS`.
- **Search in Aura Studio.** Its search box finds tables by the words in them, and its Pictures view names model files after the tables (enemies, weapons, characters, towns).
- **Dump the textures.** `--dump-textures` writes every texture the game draws, named by its key. See [[Texture_packs]].

## Sharing a mod

- Zip the mod's folder. A zip with the folder inside it works. Players add it with **Add a mod...** in the Mods window.
- Leave out what didn't change. Aura Studio takes a table, folder or line back out when it's changed back to the original.
- Don't include the game's own files. A mod made of edits is yours to share; the game's data isn't.
- For online play, say which files are shared. See [[Mods_online]].

## Versions and updates

Put a `mod.json` in the mod's folder to show its version in the Mods window and to tell players about
newer ones:

```json
{
  "name": "My mod",
  "version": "1.2.0",
  "update": "https://example.com/my-mod.json"
}
```

`version` is numbers and dots. `update` is optional: the `https` address of a file you keep current.

```json
{ "version": "1.3.0", "notes": "What's new.", "page": "https://example.com/my-mod" }
```

The game reads it at the start for each mod that's on. When the version is newer, a notice says so and
the Mods window has your notes and a button that opens `page`. Players can turn the check off for one
mod or for all.

To let players update with one click, add the zip's address, its size in bytes and its SHA-256:

```json
{ "version": "1.3.0", "notes": "What's new.", "url": "my-mod.zip", "size": 48213, "sha256": "..." }
```

The zip holds the mod's folder, with the new version in its `mod.json`. When the player clicks
**Update**, the game downloads and checks it, and puts it in place at the next start. The old copy is
kept in `mods/.old`. Nothing is installed without a click.
