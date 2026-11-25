# IMOQ Studio

The game's data, edited as a mod, in words: items, equipment, skills, enemies, shops, treasure,
the Chaos Gate's words, dialogue, mail, the board and menus, each field named for what it does.

**Using it:** start `imoq_studio` (beside the game, or anywhere). The first time it asks for:

1. **The game's folder:** the one with `imoq` (`imoq.exe`) and `base.zip`.
2. **The game's data:** it runs `imoq --unpack` once, into `<game>/studio/base` (about 2 GB).
3. **Your mod:** a new one, or one in `<game>/mods`.

Then pick something on the left. A changed field is marked (and `*` beside its record, table and
file); hover over a field for what it does and its name in the game's data, and `↺` puts back the
original. **Save** (Ctrl+S) writes the mod; **Test in game** saves and starts the game, which loads
the mods folder's mods (a new mod is on).

**What it writes:** a mod folder in the game's layout holding only what you changed:
`TEXT/<unit>.json` for the game's text and tables, written as the unpacked data is (a unit changed
back to the original is taken out of the mod). The game applies them at start-up
(docs/modernization.md, "Packaging, part 2").

**Limits for now:** a table's rows can't be added or removed, and fields that are part of the
game's code (an NPC's behaviour, an enemy's animations, which dialogue table something uses) are
shown but kept as they are.

## Building

`tools/build_studio.sh` (Linux and Windows x64; Rust and, for Windows, llvm-mingw). Tests:
`cargo test --release`, with `IMOQ_STUDIO_BASE=<an unpacked tree>` for the ones that need the
game's data; they render the screens offscreen (wgpu) into `target/ui-shots/`.

## Code

| File | |
|---|---|
| `src/app.rs` | The window: setup, then the editor (sections on the left, the table, Save and Test). |
| `src/editor.rs` | A table's editor: records beside a form, lists, text in lines. |
| `src/catalog.rs` | What things are called: sections, tables and fields in words. |
| `src/text.rs` | The text units: the base's, the mod's, what changed, saving. |
| `src/json.rs` | JSON as the unpacked tree writes it (read and written back byte for byte). |
| `src/project.rs` | The game's folder, the base tree, the mod, unpacking and starting the game. |
| `src/fonts.rs` | A system Japanese font as a fallback (some of the game's text has Japanese). |
