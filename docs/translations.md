# Translations

Aura uses one complete set of four US, PAL, Japanese or Korean discs. Choose **Game → Language** in the desktop window or **Aura Settings → Game → Language** in the game. Both switch immediately and save your choice. To start in a specific language, use `--language ID` or `language = ID` in `imoq.ini`.

| ID | Text |
| --- | --- |
| `english` | English (US) |
| `pal` | English (PAL) |
| `french`, `german`, `italian`, `spanish` | European translations |
| `japanese`, `korean` | Japanese and Korean |

US English is always available. Setup extracts the other languages from your discs into `base.zip`. PAL discs supply PAL English, French, German, Italian and Spanish. Japanese and Korean sets each supply their own language. The base region determines the default language and voice options.

## Import another region

1. Choose **Aura Settings → Game → Language discs** or **Game → Language → Import from discs on next launch** and restart Aura.
2. Select all four volumes from one region. Choose **Add another set** to queue another region, then **Import**. Cancel discards the queue.
3. Choose an imported language in **Game → Language**. You can put the discs away.

Aura caches additional text and differing artwork in `languages/artwork.zip` and keeps your base intact. For an older base without catalogs, import the original region this way too. Aura also checks the executable folder, its `isos/` subfolder and the folders of images passed with `--iso`. In the [browser](web.md), use **Add language discs** before starting.

Aura's own menus have English, French, German, Italian and Spanish translations. Some port-specific prompts also have Japanese and Korean translations.

## Add a language

Put a folder like this in `mods/`, or zip its contents. Use a lowercase ID with letters, digits, underscores or hyphens. An existing ID overrides that language. A new ID adds an option at launch.

```text
MyTranslation/LANG/portuguese/
    language.json
    retail.json
    game.json
    ui.json
    textures/title1.ccs/
```

Each file is optional. For example, `language.json` can name the language and borrow Spanish pictures.

```json
{
  "name": "Português",
  "textures": "spanish"
}
```

Omit `textures` to use the language's own artwork if available. Missing artwork falls back to the base. Files in the language's `textures/` override that choice. Use an uncompressed CCS file named after its stream, or an editable `<stream>.ccs/` directory from `--unpack` with `ccs.json` and edited PNGs. Keep the base file's texture slots, dimensions and pixel formats. Only textures and palettes are applied.

Generate a US text template without discs from the repository root.

```sh
python tools/gen_language_tables.py --template mods/MyTranslation/LANG/portuguese/retail.json
```

- `retail.json` contains numbered game strings grouped by table, short labels in `words` and the staff rolls. Keep the table names, indices, control codes, format fields and line endings. Remove entries you don't want to change.
- `game.json` and `ui.json` translate Aura's own menus and windows. Start with the files in [lang](../lang). Keep their IDs and change the values.
- All text files use UTF-8. Aura includes a Unifont fallback for the game and the window menus. An optional `font.ttf` adds glyphs to the window menus.

Translations are personal in [online play](online.md). Each player can use a different language. Party and channel menu rows fit about 15 characters.

Later mods override earlier ones per string. A missing entry keeps the underlying translation. New languages start with US English text. Legacy `LANG/game.json`, `LANG/ui.json` and `LANG/font.ttf` still apply to every language.

Compare a translation's Aura menu IDs to the current source with `python tools/gen_lang.py --compare mods/MyTranslation/LANG/portuguese`.

## Text formatting

Keep printf codes such as `%d` and `%s` in order. Numbered fields such as `{0}` and `{1}` can move. Keep `\u0000` and `\n` breaks in order. The game uses NULs to separate lines and terminate messages. The `«XX»` escapes in game text represent raw bytes. Keep labels short enough for the original menus.

For Aura's menus the runtime checks formatting on first use, logs invalid translations under `[lang]` and shows English. ImGui's `##` suffix is kept automatically.

Text a host or server makes and sends (a host's refusal when you join, for example) is in the
host's language. The MMO server's own messages aren't translatable yet.

## For developers

Wrap player-visible text you add in `port/` or `game/` (include `port/include/pc_loc.h`):

- `TR("id", "...")` for ImGui and the chat and log windows, `TRG("id", "...")` for text the game
  draws (it returns the game's bytes; cast to `char*` where the game wants one). Only literals: the
  tool reads them from the source.
- The id is lower case, `area.words`: the area is the file's part of the port (`party`, `world`,
  `windows`, ...), the words the English's first few (`party.invite_sent`). One id has one English
  (the tool fails otherwise); the same English in two places with different meanings gets two ids.
  Reword the English freely; give the string a new id when its meaning changes, so old
  translations of it aren't shown.
- Joined text: `PC_LocFormat(TR("updates.could_not_open", "could not open {0}"), { url })`, so a
  translation can reorder it. printf-style text keeps its `%` codes:
  `ImGui::Text(TR("windows.players", "%d players"), n)`.
- ImGui window titles: `TR("windows.the_world", "The World###world")`, so the window's saved place
  doesn't move with the language.
- A table made before the translations are read (a static array): its entries are `PC_LocText`s,
  made with `TRN("id", "...")` (`TRGN` for game text; `PC_LOC_AS_IS("...")` for one never
  translated), translated where they're used with `PC_LocUiText` (`PC_LocGameText`).
- Then run `python3 tools/gen_lang.py` to update `lang/`, and add the string to the four languages'
  files. The test `lang_strings` (ctest) fails when `lang/` isn't current, an id has two Englishes,
  or a language lacks a string or has one that doesn't fit its English.

Game catalogs contain differences from the US tables. The build uses the `IMOQ_Decomp` submodule to generate an index of disc offsets. After a submodule update, verify each generated archive against your discs and regenerate the artwork index with all 16 discs.

```sh
python tools/gen_language_tables.py /path/to/discs --check /path/to/base.zip
python tools/gen_language_tables.py /path/to/discs --check /path/to/languages/artwork.zip
python tools/gen_language_art.py /path/to/discs
```

Keep disc images, extracted text and textures out of the repository.
