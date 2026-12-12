# Aero

A whole interface in the look of the game's own windows (colours and shapes sampled from its
screens), with ideas from modern MMOs. Its icons are the game's own, drawn from
`gcmn/XWINDOW.CCS`. Built for keyboard and mouse, usable with a controller.

To try it, copy this folder into `mods/` and turn it on in the Mods window, or point `IMOQ_UI_MOD`
at it. Settings are under **Settings** in the Mods window; the first picks keyboard and mouse or
controller.

## Parts

| Part | |
|---|---|
| Kite's and the target's frames | The game's party panel: portrait ring, name tube with class and level, HP, SP and infection bars with their numbers inside. Conditions to the right as icons with their time beneath, wrapping into rows (hover for what each does). A trail shows health just lost; frames fade when idle. |
| Party and enemy lists | FFXIV-style rows. |
| Minimap | The game's map picture, round, zoomed round Kite, with its marks and Kite's arrow. |
| Info bar | Place, gold, infection, level and EXP, party, battle. Menu buttons sit under the minimap. |
| Action bar | On the online branch: ten slots of its own, kept with the save (`savedata`), keys 1-0 (its hotkeys), used without a menu (`input.use_skill`, `use_item`). Else Kite's skills. |
| Character window | Replaces the Personal menu: skills, items (filters, discard), equipment (compared with what's worn), status, and the game's own choices (Party, Log Out...). A search box with the keyboard. On a field a server runs, the Personal button opens it without the game's menu (`menu.claim`), and it acts in battle there; "Game's menu" opens the game's own after all (`menu.open`). |
| Merchant | Buy and Sell beside a shop. |
| Chaos Gate | Replaces the gate: keyword columns, the STATUS card, random, starred, story, history, servers. |
| Combat | Floating numbers, nameplates, a damage meter. |
| Alerts | Toasts, zone banners, callouts (Protect Break, Data Drain, level up), red edges at low HP. |
| Chat | Online only. |

**Targeting:** click a frame or row to target it; Tab, Shift+Tab and Esc in fields and dungeons.
Clicking your own frame selects you in the target frame only (the game can't target Kite).

**Moving:** drag a window by a part without buttons; Ctrl+F6 (layout mode) also moves the
click-through ones.

**Controller:** larger rows, the game's button glyphs in hints, lists that page instead of
scroll (pad navigation reaches every row), and steppers instead of sliders. While the character
window or gate is open the pad moves through it; Cancel closes it.

## Files

`ui/01_theme.lua` is the shared theme and helpers (global `A`); the other files are one part
each, run in name order. `tools/make_textures.py` draws `ui/tex`.

Droid Sans (`ui/fonts`) comes with Dear ImGui, under the Apache License 2.0.
