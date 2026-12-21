# IMOQ Studio

The game's data, edited as a mod, in words: items, equipment, skills, enemies, shops, treasure,
the Chaos Gate's words, dialogue, mail, the board and menus; textures and fonts; voices, sound
effects and music; and models, through Blender.

**Using it:** start `imoq_studio` (beside the game, or anywhere). The first time it asks for:

1. **The game's folder:** the one with `imoq` (`imoq.exe`) and `base.zip`.
2. **The game's data:** it runs `imoq --unpack` once, into `<game>/studio/base` (about 2 GB).
3. **Your mod:** a new one, or one in `<game>/mods`.

**Test in game** saves and starts the game, which loads the mods folder's mods (a new mod is on).

## What's in it

| View | |
|---|---|
| **Tables and text** | Every text unit by what it holds, each table named for what it is ("Item shop: Lambda Server", "Main story event 101 (Parody Mode)"). Records beside a form whose fields are labelled and explained (hover; the game's own name too). Items, skills, enemies and talk tables are picked by name; shop, treasure and trade slots filled or emptied; kinds and targets are checkboxes. Text previews in the game's own font, with its colour codes (`#Y`...`#W`), names (`#0`) and symbols, a mark at the widest line the game uses there, and what the game can't hold said in words. Dialogue reads as a script. The search box finds tables by the words in them. Changes are marked to the field, with a way back; **Save** (Ctrl+S) writes them. |
| **Pictures** | Every model file (named from the tables: enemies, weapons, characters, towns), cutscene and the English fonts. A texture large, its palette (click a colour to change it) and other colourings; **Export** to paint it anywhere, **Import** to put it back, fitted to its colours or with new ones, mip levels made. |
| **Sound** | Voice lines (named by the game's voice tables; the party's banks by character), sound banks (effects and music: samples and MIDI sequences) and cutscene audio. Play, export, replace (any WAV, converted to what its place holds), put back. |
| **Models** | A model file made editable in Blender by the game's own export (glTF in the mod); **Open in Blender**. The game imports what Blender saves when it next starts. **Import a character...** on a body makes another model (.zobj, .gltf, .glb, or an unrigged .obj given a skeleton from its shape, a heavy one brought down to 8000 triangles) that body, in its own proportions or the body's: bones matched in a table (each part can be turned or tilted there), a front and side preview, the original kept in `blender/original/`; written over the body or (the online builds, feature `new-bodies`) added as a new body (`bodies.json`). **Motions**: the body's own stand, walk and run, or a motion kit's clips played over them (Universal is built in; more are folders in `<game>/studio/kits/`, each its clips as .glb and a `kit.json` table), and the preview shows the model standing, walking or running. |

Pictures, sounds and models are written into the mod as you change them (each has its way back);
tables and text when you save.

**What it writes:** a mod folder in the game's layout holding only what changed:
`TEXT/<unit>.json` (written as the unpacked data is), model and cutscene folders
(`DATA/DATA.BIN/<category>/<file>/`, `STREAM/<file>/<member>/`), sound banks
(`DATA/SNDDATA/<bank>/`), voice lines (`VOICE/<BANK>.BIN/<line>.wav`) and font sheets (`FONT/`).
A table, folder or line changed back to the original is taken out again.

**What the game was taught for it:** a mod's voice lines (placed past their bank's end, the voice
tables pointed at them), its English font sheets and spacing, and a character's dialogue table
named in its record (pointed at that table).

**What still can't change:** a table's number of rows (the game's code counts on them: shops'
empty slots can be filled, but there's no 25th recovery item), and the fields that are the game's
code (an NPC's behaviour, an enemy's animations: shown, kept as they are). Japanese font sheets
aren't the port's to replace.

## Building

`tools/build_studio.sh` (Linux and Windows for this computer's CPU, or `all` for x64 and ARM64;
Rust, Clang and, for Windows, llvm-mingw). Tests:
`cargo test --release`, with `IMOQ_STUDIO_BASE=<an unpacked tree>` for the ones that need the
game's data; they render the screens offscreen (wgpu) into `target/ui-shots/`. With
`IMOQ_STUDIO_E2E=<a mods folder>` two of them write mods to check in the game (a recoloured Kite,
a font of blocks).

## Code

| File | |
|---|---|
| `src/app.rs` | The window: setup, then the views (left: what to edit; middle: editing; top: Save and Test). |
| `src/editor.rs` | A table's editor: records beside a form, lists, pickers, text with previews, dialogue as a script. |
| `src/catalog.rs` | What things are called: sections, tables and fields in words. |
| `src/refs.rs` | References by name: items (codes), skills, enemies, talk tables; named flags. |
| `src/text.rs` | The text units: the base's, the mod's, what changed, saving. |
| `src/textkit.rs` | The game's text codes, its font (previews, widths), what Shift-JIS holds (built from port/assets/cp932.inc). |
| `src/pictures.rs`, `src/pictures_ui.rs` | Textures and palettes; indexed PNGs read and written, fitting to a palette, new palettes, mip levels. |
| `src/sound.rs`, `src/sound_ui.rs` | Sound groups, WAV reading, conversion and writing, playback. |
| `src/models_ui.rs` | The Blender round trip through the game's export. |
| `src/charimp/`, `src/charimp_ui.rs` | **Import a character...**: reading models, matching bones, fitting, motion kits, new bodies; its screen. |
| `src/json.rs` | JSON as the unpacked tree writes it (read and written back byte for byte). |
| `src/project.rs` | The game's folder, the base tree, the mod, unpacking and starting the game. |
| `src/fonts.rs` | A system Japanese font as a fallback (some of the game's text has Japanese). |
