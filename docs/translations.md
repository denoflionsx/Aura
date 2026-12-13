# Translations

The game's own text (its messages, menus, items, mail and board posts) is translated by a mod's
`TEXT/<unit>.json` files, as any text edit is (docs/modernization.md, mods). This page is about the
text the port adds on top: online play's menus, notices and refusals, the desktop's World and
Updates pages, the chat and log windows, and the ImGui windows. That text is in English in the
source, and a mod can translate it with two files.

## The files

A translation is a mod (a folder or zip in `mods/`, turned on in the Mods window) with a `LANG/`
folder:

| File | What it translates | Text |
| --- | --- | --- |
| `LANG/game.json` | What the game draws in its own font: menus, help lines, its yes/no and message boxes, the desktop pages' rows | The game's characters only (Shift-JIS); `\n` is the game's line end |
| `LANG/ui.json` | The ImGui windows (the online overlay, the chat and log windows, menus the port draws) | UTF-8, any language |
| `LANG/font.ttf` | Optional: a font for `ui.json`'s letters the built-in font lacks (Cyrillic, Japanese, ...) | Merged into the windows' font |

Each JSON file is an object from the English text to its translation:

```json
{
  "Check now": "Jetzt prüfen",
  "{0} of {1}": "{0} von {1}"
}
```

Start from the repository's `lang/game.json` and `lang/ui.json`, which list every string (each
translated as itself); copy them into the mod's `LANG/` and change the values. A string left out,
left empty or left as the English stays English. With several translation mods, later ones in the
load order win string by string.

`LANG/` is personal for online play, like `ui/` and `textures/`: players with different translations
play together (docs/online.md, Mods).

## Rules a translation has to keep

The game reads each string at start-up and leaves out (in English, with a line in imoq.log
starting `[lang]`) any translation that breaks these:

- The same `%` codes in the same order (`%d`, `%s`, `%.1f`, ...) and the same `{0}`, `{1}`, ...
  places, in any order.
- In `game.json`: the same number of `\n` as the English (each one ends a line of a help text or
  message box, and two end the text), and only characters the game's text can hold (Shift-JIS; the
  `«XX»` byte escapes of `TEXT/<unit>.json` work too). The US font draws Latin letters; a mod's
  `FONT/` sheets can add more (docs/modernization.md).
- Keep game text about as long as the English: the game's menus and help lines don't wrap.

The `##...` part of an ImGui label is its id and isn't in `ui.json`; it's kept as it is.

Text a host or server makes and sends (a host's refusal when you join, for example) is in the
host's language. The MMO server's own messages aren't translatable yet.

## For developers

Wrap player-visible text you add in `port/` or `game/` (include `port/include/pc_loc.h`):

- `TR("...")` for ImGui and the chat and log windows, `TRG("...")` for text the game draws (it
  returns the game's bytes; cast to `char*` where the game wants one). Only literals: the tool reads
  them from the source.
- Joined text: `PC_LocFormat(TR("could not open {0}"), { url })`, so a translation can reorder it.
  printf-style text keeps its `%` codes: `ImGui::Text(TR("%d players"), n)`.
- ImGui window titles: `TR("The World###world")`, so the window's saved place doesn't move with the
  language.
- A table made before the translations are read (a static array): mark its literals with `TRN`
  (`TRGN` for game text) and translate where it's used with `PC_LocUiText` (`PC_LocGameText`).
- Then run `python3 tools/gen_lang.py` to update `lang/`. The test `lang_strings` (ctest) fails when
  `lang/` isn't current.

The lookups are `port/loc/loc.cpp`; `port/ps2/loc_load.cpp` reads the mounted mods' `LANG/` once the mods are mounted.
