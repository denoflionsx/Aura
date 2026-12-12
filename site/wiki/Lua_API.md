# Lua API

The Lua API is what [[UI_mods]] are written in. Every mod gets the same globals, in a Lua state of its own. This page lists them and the events a mod can handle. Each library has a page of its own:

| Library | Page | What it's for |
|---|---|---|
| `ui` | [[Lua_ui]] | Windows, text, widgets, tables, layout, style, menus, drag and drop |
| `ui.draw_list`, images, fonts | [[Lua_drawing]] | Free shapes, the mod's PNGs and fonts, the game's pictures, the minimap |
| `game` | [[Lua_game]] | The game's state: party, target, enemies, place, items, map, menus' data |
| `menu`, `dialog` | [[Lua_menu]] | The game's menus and message window, and acting through them |
| `hud` | [[Lua_hud]] | Hiding the game's own HUD parts |
| `settings`, `savedata` | [[Lua_settings]] | Saved options, data kept with the save, the player's window layout |
| `input` | [[Lua_input]] | Pad presses, targeting, skills and items, hotkeys |
| `chat` | [[Lua_chat]] | The chat in online play |

## The rules every call follows

- **Lua 5.5, sandboxed.** The base library, `string`, `table`, `math`, `utf8` and `coroutine`. No `io`, `os`, `debug` or `package`; no `dofile`, `loadfile`, `collectgarbage`, `require` or `string.dump`; `load` takes text only.
- **Budgets.** Each call may run 2 million Lua instructions in a frame (10 times that while loading). Each mod may hold 32 MB.
- **Colours** are `0xAARRGGBB` numbers, or `{ r, g, b [, a] }` tables of 0–1. `ui.rgba(r, g, b [, a])` makes one from 0–255 values.
- **Positions and sizes** are the game window's pixels. `game.screen` is the game's picture in them.
- **Acting needs the player.** Anything that changes the game (`input.press`, `menu.act`, `chat.say`…) works only in the call where the player clicked one of the mod's widgets, dropped something on one, pressed Enter in its text box, or pressed one of its hotkeys. One action per click. Otherwise the functions return `false`, and some also give a reason.
- **Begin and end calls pair.** Every `begin_*` or `push_*` needs its `end_*` or `pop_*`. Whatever a call leaves open is closed after it, so one mod can't break the frame for the others.

## Globals

| Name | What it is |
|---|---|
| `on(event, fn)` | Runs `fn` at each `event` ([[#events|Events]]). Several handlers per event are fine. They run in the order given. |
| `log(...)`, `print(...)` | Writes a line to the game's log (`imoq.log`): the values joined with tabs, labelled with the mod's name. |
| `load(text [, name [, mode [, env]]])` | Lua's `load`, for text only. |
| `ui` | Drawing ([[Lua_ui|`ui`]]). |
| `game` | The game's state, a fresh copy each frame ([[Lua_game|`game`]]). |
| `hud` | The game's own HUD parts ([[Lua_hud|`hud`]]). |
| `settings` | The mod's saved options ([[Lua_settings#settings-saved-options|`settings`]]). |
| `savedata` | What the mod keeps with the loaded save, such as its hotbar's slots ([[Lua_settings#savedata-kept-with-the-save|`savedata`]]). |
| `input` | Pressing pad buttons on the player's clicks ([[Lua_input|`input`]]). |
| `menu` | The game's menus, read and acted through ([[Lua_menu|`menu`]]). |
| `dialog` | Going on through the game's message window ([[Lua_menu#dialog-the-message-window|`dialog`]]). |
| `chat` | Online builds: the chat ([[Lua_chat|`chat`]]). |

## Events

| Event | Handler | When |
|---|---|---|
| `"load"` | `fn()` | After the mod's files ran (at start, and at each reload). |
| `"frame"` | `fn()` | Every presented frame. This is where a mod draws. It runs before a game is loaded too: check `game.valid`. |
| `"area"` | `fn(place)` | When a scene starts and whenever the place changes (town, field, dungeon floor or room). `place` is a table like `game.place`. |
| `"battle"` | `fn(started)` | When a battle starts (`true`) and ends (`false`). |
| `"damage"` | `fn(ev)` | Each damage, heal or SP number the game shows, in order, before the frame's handlers ([[Lua_game#damage-events|below]]). |
| `"settings"` | `fn()` | Each frame while the mod's settings window is open. It draws that window's contents ([[Lua_settings#settings-saved-options|Settings]]). |
| `"chat"` | `fn(line)` | Online builds: each new chat line, a table like the entries of `chat.log()` ([[Lua_chat]]). |
| `"menu_claimed"` | `fn(id)` | The player pressed the button of a menu this mod claims (`menu.claim`) on a field a server runs, so the game's menu didn't open. |
| `"menu_act"` | `fn(ev)` | The game's result of this mod's `menu.act`, `{ action, ok, reason }` ([[Lua_menu#menuact|menu.act]]). |
| `"pickup"` | `fn(ev)` | Kite picked up an item (it went into his items): `{ name, category, id, count, source }`, `source` `"field"` (Grunty's food on the field), `"chest"`, `"object"` (a broken barrel, crate or pot, an item idol) or `"other"`. With the online builds' quick pickup too. |
| `"bubble"` | `fn(ev)` | A speech bubble opened over a character: `{ key, name, text }` (as the entries of `game.bubbles`). Once each. |
| `"party_invite"` | `fn(ev)` | Online builds: a player answered Kite's party invitation (`menu.act("party_invite", peer)`): `{ peer, name, accepted, reason }`. |
| `"trade_request"` | `fn(ev)` | Online builds: a player answered Kite's request to trade (`menu.act("trade_request", peer)`): `{ peer, name, accepted, reason }`. |
| `"autosave"` | `fn(ev)` | The game autosaved, or tried to (Aura Settings' Autosave: on leaving or entering a town): `{ slot, ok, why }`, `slot` the file it wrote (1-12), `why` when it didn't (no card, its files all hold the player's own saves). The overlay shows its own short notice as well. |
| `"save_loaded"` | `fn()` | A save was loaded: `savedata` is now that save's ([[Lua_settings#savedata-kept-with-the-save|`savedata`]]). |
| `"hotkey"` | `fn(id)` | The player pressed one of this mod's hotkeys ([[Lua_input#hotkeys|Hotkeys]]). The press is the player's action, as a click. |
| `"menu_bar"` | `fn()` | While the mod's menu is open in the overlay's menu bar ([[Lua_ui#menus|Menus]]). It draws the menu's items. |

Any other name is an error.
