# Obsidian

A complete HUD for the game in one UI mod, in the spirit of World of Warcraft's big interface
replacements: flat dark panels with thin black borders, one accent colour, class colours, its own
icons and fonts. It is also the showpiece of the UI mod API: almost every call in
[docs/ui-mods-api.md](../../docs/ui-mods-api.md) is used somewhere in it, and each file's header says
which.

To try it, copy this folder into the game's `mods/` folder and turn it on in the Mods window (then
restart), or point `IMOQ_UI_MOD` at it. Its settings are under **Settings** in the Mods window, and
its menu is in the overlay's menu bar (`` ` ``, UI mods, obsidian).

## What it does

| Part | What it shows and does | API |
|---|---|---|
| Kite's frame | Face, name, HP (dark style: the class's colour where health is lost), SP, level and class, conditions with a sweep of the time left, infection and EXP bars. Online: click to target, hover for mouse-over casting; drop an item on it to use it. | `game.player`, `portrait` + `:game_image`, `conditions`/`conditions_total`, `infection`, `exp_next`, `input.target`, `input.hover_target`, drop targets, `menu.act("use_item")` |
| Target frame | As Kite's, plus Protect Break's count, what it's casting (a cast bar), and a pulsing glow behind it when Data Drain is ready. | `game.target`, `protect_break`, `acting`, `drainable`, the `background` draw list |
| Party, enemies | The other members' frames; the enemies near Kite by distance, the target outlined, drainable ones marked. | `game.party`, `game.enemies`, `distance`, `key` |
| Minimap | The game's map picture, square, zoomed round Kite (+/- buttons), with the game's marks (portals, objects, ways up and down, places), the party and enemies as dots, Kite's arrow, tooltips. | `hud.hide("minimap")`, `:map_image` with texture coordinates, `game.map`, `game.map_to_picture` |
| Action bar | Online: the port's hotbar with icons per skill kind and item category, keys, counts, SP costs; click to use, drag to swap, right click to clear, skills and items dragged in from the spellbook and bags. Elsewhere: Kite's skills, cast through the Personal menu. | `game.hotbar`, `input.use_hotbar`, `input.set_hotbar`, drag and drop, `game.skill_info`, `menu.act("use_skill")`, `input.press("personal")` |
| Data bar | Along the bottom: the place, gold, infection, the party, items, battle, frame rate, session time, each with a tooltip; a micro menu (Character, Bags, Log, the game's Menu/Map/Options, Layout). | `game.place`, `input.press` with game actions, `input.button`, `ui.set_layout_mode` |
| Bags | Items as a grid or a table, sorted and searched; tooltips from the game's text; click to use (Personal menu) or sell (a shop's Sell page); drop on Discard to throw one away. | `game.items`, `game.item_info`, `input_text` (hint), a window menu bar, tables, `menu.act("use_item"/"sell"/"discard")` |
| Character | Stands in for the game's Personal menu: status (stats tables), equipment (Kite changes his, from what he carries), the spellbook by kind with a target picker. "Game's menu" gives the game's menu back. | `menu.replace`/`release`/`close`, `menu.current`, `menu.act("equip"/"use_skill")`, `combo`, `collapsing_header`, `begin_child` |
| Merchant | Beside a shop: its wares with icons and prices, a count, Buy. | `game.shop`, `menu.act("buy")`, `slider_int` |
| Chaos Gate | Replaces the gate's menu: Random, New Keyword, Word List, Warp History and Other Servers as tabs, each warping with the gate's own warp (the transfer, the history, the party following online); the game's hack questions for a protected area are given back to the game. Random and New Keyword show the gate's STATUS for the words (which word decides each part of the area), and so do the lines' tooltips. With the replacement off, a panel beside the game's menu with the same lines to click. | `game.gate`, `game.gate_status`, `menu.replace("gate")`, `menu.act("gate"/"gate_town")`, `menu.close` |
| Combat | Floating numbers over whoever took them (crits pop), nameplates over enemies, a damage meter (done, healing, taken; per fight or overall), a combat log in a monospaced font. | `on("damage")`, `on("battle")`, `ui.world_to_screen`, the `foreground` list, `push_font` at any size |
| Messages | Toasts (bought, can't use, battle over, chat), the place's name in large letters on arriving. | `on("area")`, `on("menu_act")`, `on("chat")` |
| Chat (online) | In place of the overlay's chat: fading lines, a box that takes the keyboard when T opens it. | `chat.replace/log/say/close/just_opened`, `input_text` (enter, focus) |
| Settings | Size, font, accent colour, health bar style, numbers, every part on or off, map and combat options, putting windows back, what the game shows (HUD parts, keys, menus). | `on("settings")`, `checkbox`, `slider`, `drag`, `combo`, `color_edit`, `radio_button`, `tree_node`, `ui.fonts`, `ui.clear_layout`, `hud.parts`/`hidden`, `input.actions`, `menu.list` |

Everything steps aside outside The World and during event scenes (`game.mode`, `game.cutscene`),
as the game's own HUD does.

Every window can be moved, and scaled with the mouse wheel, in layout mode (Ctrl+F6, or Layout on
the data bar): the sizes follow `ui.layout_scale`.

## Files

| File | |
|---|---|
| `ui/00_atlas.lua` | Generated: where each icon is in `ui/icons/atlas.png`. |
| `ui/01_core.lua` | The theme (ImGui's colours and spacing pushed around each window), drawing helpers (panels, bars, icons, text with a shadow, buttons from the textures, cooldown sweeps), tooltips, the shared tables. Everything in the global `O`. |
| `ui/10_units.lua` ... `ui/90_config.lua` | One part each, as above. Files run in name order, so `01_core.lua` comes before the parts that use it. |
| `ui/icons/` | The atlas and the interface textures (slot, gloss, bar sheen, buttons, panel, glow, map frame, logo). |
| `ui/fonts/` | Roboto Medium and Cousine (see below). |
| `tools/make_icons.py` | Draws every PNG in `ui/icons` and writes `ui/00_atlas.lua`, in pure Python. Change a colour or a shape there and run it again. |

The icons are packed into one atlas because each image a mod draws takes one of the overlay's 128
texture slots (shared by all mods); the interface textures are separate because they're stretched.

## Licences

Obsidian's code, icons and textures are part of this project. The fonts come with Dear ImGui
(`third_party/imgui/misc/fonts`): **Roboto Medium** is under the Apache License 2.0 (Christian
Robertson / Google), **Cousine Regular** under the SIL Open Font License 1.1 (Steve Matteson).
