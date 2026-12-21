# Translations

The game's own text (its messages, menus, items, mail and board posts) comes from the player's
European discs in French, German, Italian and Spanish (PC Settings, Game, Language), or from a mod's
`TEXT/<unit>.json` files (docs/modernization.md, mods). This page is about the text the port adds on
top: PC Settings, the pick-up and target notices, and the ImGui windows. The online branch has
more of it (The World's sign-in, parties, trades, chat), with the same ids and files. That text is in English in the source. Its French, German, Italian
and Spanish are built into the game and go on with PC Settings' Language; a mod can change them, or
translate the text into another language, with two files. (Not translatable: the first start's window for the US discs, shown before mods are read, and
the testing windows under Debug.)

## The languages in the game

`lang/french/`, `lang/german/`, `lang/italian/` and `lang/spanish/` each hold a `game.json` and a
`ui.json` like a mod's below. CMake builds them into the game, and `PC_LocLoadLanguage` puts them in:
`ui.json` first, for the window that asks for the European discs, then `game.json` once their text is
read (its accented letters come with it). A mod's `LANG/` goes over them string by string.

To correct a translation, change its value there and run `python3 tools/gen_lang.py --check`. Use
the official European game's words (its class names, Data Drain, Chaos Gate, SP), and call the player
"tu" or "du" as it does. `ui.json` can only use the built-in font's letters (Latin-1: no œ, curly
quotes or `…`), and `game.json` Windows-1252's. PC Settings' names have room for about 20 characters and
their values for about 21, and lines on these pages without a value for 32. The
window captions (`options.title_*`, but not `options.title_logo`, a row's name) have capitals, digits and spaces only.

## The files for a mod

A translation is a mod (a folder or zip in `mods/`, turned on in the Mods window) with a `LANG/`
folder:

| File | What it translates | Text |
| --- | --- | --- |
| `LANG/game.json` | What the game draws in its own font: menus, help lines, its yes/no and message boxes, the desktop pages' rows | The game's characters only (Shift-JIS); `\u0000` is the game's line end |
| `LANG/ui.json` | The ImGui windows (menus and notices the port draws) | UTF-8, any language |
| `LANG/font.ttf` | Optional: a font for `ui.json`'s letters the built-in font lacks (Cyrillic, Japanese, ...) | Merged into the windows' font |

Each string has an id, and each JSON file is an object from the id to its translation:

```json
{
  "options.display": "Anzeige",
  "windows.obtained_0_x_1": "{0} x{1} erhalten!"
}
```

Start from the repository's `lang/game.json` and `lang/ui.json`, which list every id with its
English; copy them into the mod's `LANG/` and change the values. A string left out or left empty
stays English. With several translation mods, later ones in the load order win string by string.

Because the ids stay put, a translation keeps working when the English is reworded. To see what a
translation lacks after an update, and which of its ids the game no longer uses:

```bash
python3 tools/gen_lang.py --compare mods/my_translation
```

## Rules a translation has to keep

The first time the game shows a string, it checks the translation against the English; one that
breaks these is left out (the English is shown, and imoq.log gets a line starting `[lang]` that
names its id):

- The same `%` codes in the same order (`%d`, `%s`, `%.1f`, ...) and the same `{0}`, `{1}`, ...
  places, in any order.
- The same line ends and line breaks, in the same order. In `game.json` a `\u0000` ends a line of a
  help text or message box (two end the text), and a `\n` breaks one. Only characters the game's text can hold (Shift-JIS; the
  `«XX»` byte escapes of `TEXT/<unit>.json` work too). The US font draws Latin letters; a mod's
  `FONT/` sheets can add more (docs/modernization.md).
- Keep game text about as long as the English: the game's menus and help lines don't wrap.

The `##...` part of an ImGui label is its id and isn't in `ui.json`; it's kept as it is.

## For developers

Wrap player-visible text you add in `port/` or `game/` (include `port/include/pc_loc.h`):

- `TR("id", "...")` for ImGui windows and notices, `TRG("id", "...")` for text the game
  draws (it returns the game's bytes; cast to `char*` where the game wants one). Only literals: the
  tool reads them from the source.
- The id is lower case, `area.words`: the area is the file's part of the port (`options`, `keys`,
  `windows`, ...), the words the English's first few (`targeting.no_enemy_near`). One id has one English
  (the tool fails otherwise); the same English in two places with different meanings gets two ids.
  Reword the English freely; give the string a new id when its meaning changes, so old
  translations of it aren't shown.
- Joined text: `PC_LocFormat(TR("windows.obtained_0", "Obtained {0}!"), { name })`, so a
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

The lookups are `port/loc/loc.cpp` (each translation checked against its English at its first use);
`port/ps2/loc_load.cpp` puts in the game's language, then the mounted mods' `LANG/` over it.
