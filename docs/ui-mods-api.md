# UI mods: API reference

UI mods are Lua scripts in a mod that draw your own interface over the game with Dear ImGui:
unit frames, bars, lists, an action bar. They can hide the game's own HUD parts and replace them.
They read the game, and act on it only for the player: when the player clicks one of the mod's
widgets (or drops something on one, or presses one of its hotkeys), a mod may press a pad button,
target a character, use a skill or item, or do what the game's open menu does on confirm
(`menu.act`). Never on its own. A hotbar is a mod's own: its slots in `savedata`, its keys from
`input.bind`, and `input.use_skill`/`use_item` on a press.

This page is the reference for writing one. The design and its history are in
[ui-mods.md](ui-mods.md). Examples:
[examples/ui-mods/unit-frames](../examples/ui-mods/unit-frames) (small: unit frames and an action
bar), [examples/ui-mods/obsidian](../examples/ui-mods/obsidian) (a whole HUD that uses nearly
every call here, with generated icons and its own fonts) and
[examples/ui-mods/aero](../examples/ui-mods/aero) (a whole interface in the game's own look).

**Contents:**
1. [A first mod](#a-first-mod)
2. [Where scripts live](#where-scripts-live)
3. [How scripts run](#how-scripts-run)
4. [Globals](#globals)
5. [Events](#events)
6. [`ui`: drawing](#ui-drawing)
7. [Draw lists](#draw-lists)
8. [Images](#images)
9. [Fonts](#fonts)
10. [`game`: reading the game](#game-reading-the-game)
11. [`hud`: the game's own HUD](#hud-the-games-own-hud)
12. [`settings`: saved options](#settings-saved-options)
    ([`savedata`: kept with the save](#savedata-kept-with-the-save))
13. [Layouts: where the player puts windows](#layouts-where-the-player-puts-windows)
14. [`input`: pressing buttons](#input-pressing-buttons)
15. [Online](#online)
16. [Testing and debugging](#testing-and-debugging)
17. [Errors you may see](#errors-you-may-see)

---

## A first mod

Make a folder `mods/my-hud/ui/` beside the game, and put `hud.lua` in it:

```lua
-- Kite's HP as a bar, bottom left; the game's party panels hidden.
hud.hide("party_panels")
settings.default{ width = 240 }

on("frame", function()
  local p = game.player
  if not p then return end
  ui.set_next_window_pos(game.screen.x + 20, game.screen.y + game.screen.h - 80, "first")
  if ui.begin_window("Kite", { no_title = true, no_background = true, auto_resize = true, no_inputs = true }) then
    ui.text(p.name .. "  Lv " .. p.level)
    ui.progress(p.hp / math.max(1, p.hp_max), settings.width, 14, p.hp .. " / " .. p.hp_max, 0xff40c060)
  end
  ui.end_window()
end)
```

Turn it on in the Mods window (the `` ` `` menu, Game, Mods), and restart the game so the mod list
takes effect. From then on, Ctrl+F5 loads the scripts again after you edit them.

## Where scripts live

A UI mod is any mod (a folder or a `.zip` in `mods/`, turned on in the Mods window) with a `ui/`
folder:

```
mods/my-hud/
  ui/
    draw.lua        scripts: ui/*.lua only (not in subfolders)
    frames.lua
    settings.lua
    icons/hp.png    images: any .png anywhere under ui/
```

- **Scripts:** a mod's `ui/*.lua` files all run in one Lua state, in name order (`draw.lua`, then
  `frames.lua`, then `settings.lua`). A global one file sets is there for the files after it, and
  for every handler.
- **Zips:** in a zip, `ui/` may be at the top or one folder down (a zip made of the mod's folder).
- **Name:** the mod's name is its folder's name (or the zip's file name). It names the mod's
  settings file and labels its log lines.
- **Trying a mod:** `IMOQ_UI_MOD=dir[;dir...]` loads mod folders from anywhere, besides the mods
  folder's, without installing them.

To share a mod, zip its folder: players add it with **Add a mod...** in the Mods window (or put the zip in
`mods/`). It's named after the folder in the zip, or the zip itself when the files are at its top. A mod
they already have, by that name or by `mod.json`'s `name`, is replaced at the next start, after a question;
the old copy goes to `mods/.old`. So does one taken out with **Remove...** (on Android it's deleted).

## Versions and updates

Any mod, UI scripts or not, can say its version and where the latest one is, so that players don't
keep an old copy without knowing. Put a `mod.json` in the mod's folder (in an archive, beside `ui/`):

```json
{
  "name": "My HUD",
  "version": "1.2.0",
  "update": "https://example.com/my-hud.json"
}
```

- `version` is numbers and dots: 1.10 is newer than 1.9, and 1.0 is the same as 1.0.0.
- `update`, if you want checks, is the `https` address of a file you keep current:

```json
{ "version": "1.3.0", "notes": "What's new, in a few lines.", "page": "https://example.com/my-hud" }
```

When the game starts it reads that file (up to 64 KB) for each mod that's on. When its version is
newer, a notice says so, and the Mods window shows the notes and a **Get it...** button that opens
`page` (an `https` address) in the player's browser. Scripts take no part: they still can't reach the
network. The site sees the player's IP address, as any site does, and the user agent `Aura`, nothing
else.

### The Update button

Say where the new version's zip is, and the game can install it too, when the player clicks **Update**:

```json
{
  "version": "1.3.0",
  "notes": "What's new, in a few lines.",
  "url": "my-hud.zip",
  "size": 48213,
  "sha256": "the zip's SHA-256, in hexadecimal",
  "releases": { "1.2.0": "...", "1.3.0": "..." }
}
```

- `url` is an `https` address, or a file name beside the update file. `size` is the zip's in bytes (up
  to 512 MB). Without all three of `url`, `size` and `sha256` there's no Update button.
- The zip holds the mod in one folder of its own, with a `mod.json` that says the same `version`.
- `releases` (optional) tells the game what each version's files were, so that it knows an untouched
  copy. `python3 tools/ui_mods.py --digest FOLDER` prints a version's line. For any other copy the game
  asks first, because the player may have changed it.
- `needs` (optional) is the minimum Aura mod level. Older games show a notice in place of the
  update button. Level 4 covers ordered controller chords, scrolling lists, navigation groups,
  acquisition order, context menus, keyboard bounds, language and gate word IDs, menu and dialogue
  fades and the mail notice. Level 5 adds double-tap chords, 64 hotkeys per mod and custom drag
  headers. Level 6 adds the [Aura Settings menu](#aura-settings). Level 7 adds keyboard navigation,
  Select chords and complete town maps. See `kModLevel` in `port/host/mod_updates.h`.

The download is checked against its size and checksum and unpacked to `mods/.updates`. The next start
moves the old copy to `mods/.old` and the new one into its place, before any mod is read. The whole
folder is replaced, so tell players to keep nothing of their own in it: settings and `savedata` are
elsewhere and stay.

### Turning checks off

Players can turn off one mod's check or all of them in the Mods window (imoq.ini: `mod-updates = off`,
`mod-updates-off = my-hud | other`). The browser version doesn't check. Copies of Obsidian, Aether and
Aero from before they had versions are known by their folder's name and shown as old.

### The mods kept here

For the mods kept in `examples/ui-mods`: after changing one, raise `version` and rewrite `notes` in its
`mod.json` and run `python3 tools/ui_mods.py --release`, which records its files and makes its archive
again. `tools/site_build.py` writes the update files and archives into the site's `mods/` folder, and
stops if a mod's files changed without a new version.

`mods/index.json` there lists them, for the site and for **Get mods** in Aura Settings and the Mods window. A mod's
line in the list, and its place, come from `examples/ui-mods/listing.json`, which names every mod that
has a `mod.json`. The game reads the list only when the player opens it, takes zips only from the same
site, checks their size and checksum, and adds them as **Add a mod...** does.

**Add to Aura** on the site's Mods page is a link, `aura://mod/NAME`, NAME being the mod's folder. At each start
the game registers `aura://` for the current user (Windows: `HKCU\Software\Classes`; Linux:
`~/.local/share/applications` and `xdg-mime`, as the type `x-scheme-handler/aura`; Android: the app's manifest),
so the copy started last opens the links. The system then runs it with `--link`: a game already running in the same
folder is given the link, else this one starts. Either way it looks NAME up in the official list and asks before
it downloads anything. A link can't name an address, and options after it are ignored.

## How scripts run

- **When:** each mod's files run when the game starts, and again at a reload (Ctrl+F5, or "Load
  again" in the Mods window). Then the `load` event runs. After that, the `frame` handlers run
  once per presented frame (at your display's rate), inside the overlay's ImGui frame, on the
  host's thread.
- **Separate states:** each mod has its own Lua state. Mods can't see each other's globals.
- **Lua 5.5, sandboxed:**
  - you get the base library, `string`, `table`, `math`, `utf8` and `coroutine`;
  - `io`, `os`, `debug` and `package` aren't there;
  - neither are `dofile`, `loadfile`, `collectgarbage`, `require` or `string.dump`;
  - `load` takes text only, never binary chunks.
- **Instruction budget:** a `frame`, `settings` or `menu_bar` handler may run 2 million Lua
  instructions a call; a file's body and the other events' handlers 10 times that. Past that, the
  call stops with an error. `IMOQ_UI_BUDGET` changes the 2 million (the other follows).
- **Memory:** each mod may hold 32 MB (`IMOQ_UI_MEMORY`, in MB). Past that, allocation fails with
  an error.
- **Errors:**
  - an error ends only that call, and is logged with its file and line;
  - it shows for a while in the corner, and stays in the Mods window;
  - an error in a `frame` handler stops that mod's frame handlers until the next reload, so a
    broken frame doesn't repeat sixty times a second;
  - if a mod's handlers stop, the game's HUD parts that mod hid come back.
- **Begin and end calls:** ImGui needs every `begin_*`/`push_*` to have its `end_*`/`pop_*`. The
  runtime tracks them:
  - an end that doesn't match the newest thing open is an error that names what is open;
  - whatever a call leaves open (because of an error, say) is closed after it, so one mod can't
    break the frame for the others.
- **Window names:** two mods can use the same window titles; each mod's windows are its own.

## Globals

| Name | What it is |
|---|---|
| `on(event, fn)` | Runs `fn` at each `event` ([Events](#events)). Several handlers per event are fine. They run in the order given. |
| `log(...)`, `print(...)` | Writes a line to the game's log (`imoq.log`): the values joined with tabs, labelled with the mod's name. |
| `load(text [, name [, mode [, env]]])` | Lua's `load`, for text only. |
| `ui` | Drawing ([`ui`](#ui-drawing)). |
| `game` | The game's state, a fresh copy each frame ([`game`](#game-reading-the-game)). |
| `hud` | The game's own HUD parts ([`hud`](#hud-the-games-own-hud)). |
| `settings` | The mod's saved options ([`settings`](#settings-saved-options)). |
| `savedata` | What the mod keeps with the loaded save, such as its hotbar's slots ([`savedata`](#savedata-kept-with-the-save)). |
| `input` | Pressing pad buttons on the player's clicks ([`input`](#input-pressing-buttons)). |
| `dialog` | Going on through the game's message window ([`dialog`](#dialog-the-message-window)). |

## Events

| Event | Handler | When |
|---|---|---|
| `"load"` | `fn()` | After the mod's files ran (at start, and at each reload). |
| `"frame"` | `fn()` | Every presented frame. This is where a mod draws. It runs before a game is loaded too: check `game.valid`. |
| `"area"` | `fn(place)` | When a scene starts and whenever the place changes (town, field, dungeon floor or room). `place` is a table like `game.place`. |
| `"battle"` | `fn(started)` | When a battle starts (`true`) and ends (`false`). |
| `"damage"` | `fn(ev)` | Each damage, heal or SP number the game shows, in order, before the frame's handlers ([below](#damage-events)). |
| `"settings"` | `fn()` | Each frame while the mod's settings window is open. It draws that window's contents ([Settings](#settings-saved-options)). |
| `"chat"` | `fn(line)` | Online builds: each new chat line, a table like the entries of `chat.log()`. |
| `"menu_claimed"` | `fn(id)` | The player pressed the button of a menu this mod claims (`menu.claim`), on a field a server runs: the game's menu didn't open. |
| `"menu_act"` | `fn(ev)` | The game's result of this mod's `menu.act`, `{ action, ok, reason }` ([menu.act](#menuact)). |
| `"pickup"` | `fn(ev)` | Kite picked up an item (it went into his items): `{ name, category, id, count, source }`, `source` `"field"` (Grunty's food on the field), `"chest"`, `"object"` (a broken barrel, crate or pot, an item idol) or `"other"`. With the online builds' quick pickup too. |
| `"bubble"` | `fn(ev)` | A speech bubble opened over a character: `{ key, name, text }` (as the entries of `game.bubbles`). Once each. |
| `"party_invite"` | `fn(ev)` | Online builds: a player answered Kite's party invitation ([below](#menu-the-games-menus)): `{ peer, name, accepted, reason }`. |
| `"trade_request"` | `fn(ev)` | Online builds: a player answered Kite's asking to trade ([below](#menu-the-games-menus)): `{ peer, name, accepted, reason }`. |
| `"autosave"` | `fn(ev)` | The game autosaved, or tried to (Aura Settings' Autosave: on leaving or entering a town): `{ slot, ok, why }`, `slot` the file it wrote (1-12), `why` when it didn't (no card, its files all hold the player's own saves). The overlay shows its own short notice as well. |
| `"save_loaded"` | `fn()` | A save was loaded: `savedata` is now that save's ([`savedata`](#savedata-kept-with-the-save)). |
| `"hotkey"` | `fn(id)` | The player pressed one of this mod's hotkeys ([Hotkeys](#hotkeys)). The press is the player's action, as a click. |
| `"menu_bar"` | `fn()` | While the mod's menu is open in the overlay's menu bar ([Menus](#menus)). It draws the menu's items. |

Any other name is an error.

## `ui`: drawing

The `ui` functions follow Dear ImGui's, with snake_case names (`ImGui::BeginTable` is
`ui.begin_table`), so ImGui's own documentation explains what each does.

**Conventions:**
- **Colours** are `0xAARRGGBB` numbers (`0xff40c060` is opaque green), or tables `{ r, g, b [, a] }`
  of 0–1. `ui.rgba(r, g, b [, a])` makes a colour number from 0–255 values.
- **Positions and sizes** are in the game window's pixels (where ImGui draws). `game.screen`
  gives the picture's rectangle in them.
- **Labels** must not be empty. `"##name"` gives a widget an id without showing a label, and
  `"Text##name"` shows `Text` with id `name`.
- **Widgets that edit a value** return `changed, value`, so write `_, v = ui.slider("Size", v, 0, 1)`.
- **Where calls go:** functions that draw an item must be called inside a window (between
  `begin_window` and `end_window`), a tooltip or a menu. Elsewhere they're an error.

### Windows

| Function | Returns | Notes |
|---|---|---|
| `begin_window(title [, opts])` | `bool` | True when the contents are to be drawn. **Always** call `end_window()` after it, whatever it returned. |
| `end_window()` | | |
| `set_next_window_pos(x, y [, when [, pivot_x, pivot_y]])` | | Call before `begin_window`. `when` is `"always"` (the default), `"first"` (only the first time the window ever appears), `"once"` (once each time the mod loads) or `"appearing"` (each time the window appears). Ignored in layout mode, while the player places the windows. The pivot is 0–1: `(1, 0)` puts the window's top-right corner at `(x, y)`. |
| `set_next_window_size(w, h [, when])` | | |
| `set_next_window_bg_alpha(a)` | | 0–1. |
| `window_pos()` | `x, y` | The current window's. |
| `window_size()` | `w, h` | |
| `drag_header(height [, y])` | | Limit window dragging to a custom header outside layout mode. Give its height in pixels and optionally its screen Y, defaulting to the window top. |
| `is_window_hovered()` | `bool` | |
| `set_window_font_scale(s)` | | |
| `begin_child(id [, w, h, border, flattened, reset])` | `open, overflow` | A scrolling region. Zero fills the available space. `reset` starts at the top. `overflow` reports vertical scrolling. With `flattened`, focus crosses the boundary directly and the right stick scrolls the pane in live panels and replaced menus. Always call `end_child()`. |
| `follow_end([always])` | | Call after the last line, before `end_child()`. Scrolling up pauses following. Pass `true` to jump to the end. Check for `ui.follow_end` on older builds. |
| `begin_list(id, width, rows, count, stride [, target, wrap])` | `first, last, focus` | Fixed-height scrolling list. Submit the inclusive 1-based range at y = `(index - 1) * stride` pixels, including a margin for navigation. Call `focus_next()` before row `focus` and finish with `end_child()`. Pass a row to reveal and focus it, 0 to reset the scroll, or omit for normal scrolling. Left and Right page a focused list. Set `wrap` to `true` to cycle between the first and last rows with Up and Down. |
| `end_child()` | | |
| `begin_group([width, navigation])`, `end_group()` | | Give a column's width in pixels to keep vertical navigation in that column. Pass `false` for navigation to skip the group and its children. |
| `keyboard_bounds()` | `x, y, w, h, modifier` | Aura's keyboard bounds in window pixels and the left-stick action label while visible. Otherwise no values. |
| `layout_mode()` | `bool` | The player is moving windows ([Layouts](#layouts-where-the-player-puts-windows)). |
| `set_layout_mode(on)` | `bool` | Turns layout mode on or off, as Ctrl+F6. Only on the player's click, as [`input.press`](#input-pressing-buttons): true when it acted. |
| `clear_layout(title)` | | Forgets where the player put this mod's window `title`, so the mod places it again. Does nothing in layout mode. |
| `layout_scale(title)` | `number` | The window's saved scale, default 1. Multiply the window's dimensions and content sizes by it. |
| `set_layout_scale(title, scale)` | | Sets the scale for this mod's window, clamped to 0.5–3. `clear_layout` restores both position and scale. |

`begin_window` options (booleans unless noted):

| Option | Effect |
|---|---|
| `avoid` | Another window’s title. For fixed or auto-sized windows, use the default anchor if the saved position would overlap that window’s last bounds. |
| `focus` | Request keyboard and controller focus this frame. Set it only when a panel opens. |
| `menu` | Restores controller focus while this window takes input through `menu.replace` or `input.navigate`. |
| `no_nav` | Keep a mouse-only HUD behind menus and skip keyboard and controller navigation. |
| `no_scroll` | Disable the scrollbar and mouse-wheel scrolling for the window itself. |
| `no_title` | No title bar. |
| `no_background` | No background (draw your own). |
| `auto_resize` | The window sizes itself to its contents each frame. |
| `no_move`, `no_resize`, `no_collapse`, `no_scrollbar` | As named. |
| `no_inputs` | Clicks pass through to the game. Use it for HUD parts the player only looks at. |
| `no_saved` | ImGui doesn't remember the window's place and size between runs (the mod sets them). |
| `menu_bar` | The window has a menu bar ([Menus](#menus)). |

### Text

| Function | Notes |
|---|---|
| `text(...)` | Values joined with tabs. |
| `text_colored(color, ...)` | |
| `text_disabled(...)` | Dimmed. |
| `text_wrapped(...)` | Wraps at the window's edge. |
| `bullet_text(...)` | |
| `text_size(text)` → `w, h` | Its size at the current font. Works outside windows too. |
| `push_text_wrap([x])`, `pop_text_wrap()` | Wraps text at `x` (0: the window's edge). |

### Widgets

| Function | Returns |
|---|---|
| `button(label [, w, h])` | `clicked` |
| `small_button(label)` | `clicked` |
| `invisible_button(id, w, h)` | `clicked`: an undrawn button that accepts clicks and keyboard or controller navigation. |
| `checkbox(label, value)` | `changed, value` |
| `radio_button(label, active)` | `clicked` |
| `selectable(label [, selected])` | `clicked` |
| `slider(label, value, min, max [, format])` | `changed, value`. `format` is printf-style, `"%.3f"` by default. |
| `slider_int(label, value, min, max [, format])` | `changed, value` (a whole number). |
| `drag(label, value [, speed, min, max, format])` | `changed, value` |
| `input_text(label, text [, max_length, opts])` | `changed, text, entered`. Max length 256 by default, 4096 at most. Options: `enter` (Enter ends the edit and `entered` is true; it counts as the player's action, as a click), `focus` (the keyboard goes to it this frame), `hint` (grey text while it's empty). |
| `color_edit(label, color [, no_alpha])` | `changed, color` (`0xAARRGGBB`) |
| `combo(label, index, { "item", ... })` | `changed, index`. The index is **1-based**. |
| `progress(fraction [, w, h, overlay, fill, background])` | A bar; `w` 0 or nil fills the line, `overlay` is text over it, and `fill`/`background` are colours. |
| `collapsing_header(label [, open])` | `open` (no end call). `open` means open at first. |
| `tree_node(label)` | `open`. Call `tree_pop()` only when it returned true. |
| `tree_pop()` | |
| `tooltip(...)` | Shows a tooltip with that text while the previous item is hovered. |
| `begin_tooltip()` | On controller, the tooltip opens beside the focused item. Draw into it and call `end_tooltip()` only when it returns true. |
| `end_tooltip()` | |

`button`, `small_button`, `invisible_button`, `selectable` and `is_item_clicked` also count as the
player's click for [`input.press`](#input-pressing-buttons) when they return true.

### Tables

| Function | Notes |
|---|---|
| `begin_table(id, columns [, opts])` → `bool` | Options: `borders`, `row_bg`, `resizable`, `sizing_fixed`. Call `end_table()` only when it returned true. |
| `end_table()` | |
| `table_setup_column(label [, width])` | A width makes the column fixed-width. |
| `table_headers_row()` | |
| `table_next_row()` | |
| `table_next_column()` → `bool` | True when the column is visible. |

### Layout

| Function | Notes |
|---|---|
| `same_line([offset, spacing])` | The next item on this line. |
| `separator()`, `new_line()`, `spacing()` | |
| `dummy(w, h)` | Takes space without drawing: reserve room for draw-list shapes. |
| `indent([w])`, `unindent([w])` | |
| `set_next_item_width(w)` | |
| `push_item_width(w)`, `pop_item_width()` | |
| `cursor_pos()` → `x, y` | Where the next item goes, inside the window. |
| `set_cursor_pos(x, y)` | |
| `cursor_screen_pos()` → `x, y` | Where the next item goes, in screen pixels. This is the origin for draw lists. |
| `content_region_avail()` → `w, h` | The space left in the window. |

### Style

| Function | Notes |
|---|---|
| `push_style_color(name, color)`, `pop_style_color([count])` | `name` is one of ImGui's colours, spelt `window_bg`, `WindowBg` or `windowbg`: `text`, `window_bg`, `border`, `frame_bg`, `button`, `button_hovered`, `header`, `plot_histogram`, and the rest. |
| `push_style_var(name, value)` or `(name, x, y)`, `pop_style_var([count])` | Names below. The ones marked "x, y" take two values (one value sets both). |
| `push_id(name_or_number)`, `pop_id()` | Gives what follows ids of its own. Use it for the same labels in a loop. |

Style variables: `alpha`, `disabled_alpha`, `window_padding` (x, y), `window_rounding`,
`window_border_size`, `window_min_size` (x, y), `window_title_align` (x, y), `child_rounding`,
`child_border_size`, `popup_rounding`, `popup_border_size`, `frame_padding` (x, y),
`frame_rounding`, `frame_border_size`, `item_spacing` (x, y), `item_inner_spacing` (x, y),
`indent_spacing`, `cell_padding` (x, y), `scrollbar_size`, `scrollbar_rounding`, `grab_min_size`,
`grab_rounding`, `tab_rounding`, `button_text_align` (x, y), `selectable_text_align` (x, y).

### State

| Function | Returns |
|---|---|
| `scale()` | The overlay's UI scale. Fonts already follow it; multiply your own sizes by it. |
| `font_size()` | The current font's size in pixels. |
| `display_size()` | `w, h`: the game window's size. |
| `mouse_pos()` | `x, y` |
| `mouse_wheel()` | `number`: this frame's vertical wheel movement, positive away from the player; 0 when none. Act on it only while the mouse is over your own item (`is_item_hovered`). While the mouse is over a window that takes input, the game doesn't get the wheel. |
| `set_clipboard(text)` | `ok [, reason]`: puts `text` (up to 64 KB) on the system's clipboard, for a Copy button. On the player's click only, one a click (`"no click"`). |
| `open_url(url)` | `ok [, reason]`: opens an `http://` or `https://` link in the system's browser, on the player's click only. The first time each site is asked for (each run), the overlay asks the player itself ("Open a link?", the site and the link; Open or Cancel), and a mod can't answer for them; `ok` is true when it's opened or asked. Anything else is `"not an http(s) link"`. |
| `default_focus([force])` | Use the preceding item as the default. Pass `true` to focus it now, for example after switching tabs. |
| `keyboard_navigation(enable)` | Opt in to arrow and WASD navigation in replaced menus and live panels. Reserves the menu keys while navigating. Text input keeps priority. |
| `category_step()` | Returns −1 or +1 on a shoulder press in the focused window, otherwise 0. With keyboard navigation, Q and E also step. A step permits one action. |
| `section_step([columns])` | With keyboard navigation, consumes Shift+Tab or Tab and returns −1 or +1, otherwise 0. Pass true to also handle left and right across child lists. |
| `secondary_action()` | True on F in the focused window with keyboard navigation. Does not authorize a game action. |
| `is_item_active()` | True while the previous item is active, such as a button held down. |
| `focus_next()` | Move keyboard or controller focus to the next widget, for instance after confirming a list row. |
| `is_item_focused()` | `bool` indicating keyboard or controller focus on the previous item. |
| `is_item_hovered()` | `bool`: the previous item. |
| `is_item_clicked([button])` | `bool`: 0 left (default), 1 right, 2 middle. |
| `time()` | Seconds since the overlay started. |
| `delta_time()` | Seconds since the last frame. |
| `clock()` → `hour, minute, second, year, month, day` | The computer's local time (24-hour), for timestamps (`time()` counts from the session's start). |
| `rgba(r, g, b [, a])` | A colour number from 0–255 values. |
| `world_to_screen(x, y, z)` | `sx, sy, in_front`: where a point of the world (as `character.pos` gives, z up) is in the window's pixels, from this frame's camera as the game places its own tags, even off the picture (to point towards it). `in_front` is false behind the camera (then sx, sy come out mirrored). nil without a scene. |

### Menus

The overlay's menu bar (the `` ` `` key) has a **UI mods** menu: "Load again", "Move windows", then
a menu for each mod that has `on("menu_bar", fn)`. The runtime opens and ends that menu; `fn`
draws its items each frame while it's open. A mod's own windows can have a menu bar too (the
`menu_bar` window option).

| Function | Returns | Notes |
|---|---|---|
| `begin_context()` | `bool` | Opens for a right-click in this window or a right-stick click in its focused menu. Call `end_context()` only when it returns true. |
| `end_context()` | | |
| `begin_menu(label [, enabled])` | `bool` | A submenu. Call `end_menu()` only when it returned true. |
| `end_menu()` | | |
| `menu_item(label [, shortcut, selected, enabled])` | `clicked, selected` | `shortcut` is text only. `selected` shows a check mark; when clicked, the second value is it flipped. A click counts as the player's for [`input.press`](#input-pressing-buttons). |
| `begin_menu_bar()` | `bool` | In a window with the `menu_bar` option. Call `end_menu_bar()` only when it returned true. |
| `end_menu_bar()` | | |

Use menu items inside the `menu_bar` handler, `begin_menu`, `begin_context` or `begin_menu_bar`.
An error in a `menu_bar` handler disables that handler until reload.

```lua
on("menu_bar", function()
  local c, v = ui.menu_item("Show the target frame", nil, settings.show_target)
  if c then settings.show_target = v end
  if ui.menu_item("Move windows", "Ctrl+F6", ui.layout_mode()) then
    ui.set_layout_mode(not ui.layout_mode())
  end
end)
```

### Drag and drop

ImGui's, so its documentation applies. After the item to drag (a button, an invisible button, an
image), `begin_drag_source`; after the item to drop onto, `begin_drop_target`. Payloads are strings
of a kind, a name of the mod's own (up to 32 characters), copied by the runtime. A mod only sees
its own payloads.

| Function | |
|---|---|
| `ui.begin_drag_source()` → `bool` | The player is dragging the last item. Then `ui.set_drag_payload` and what to draw by the mouse, and `ui.end_drag_source()` (only when it returned true). |
| `ui.set_drag_payload(kind, text)` → `bool` | What's dragged. `true` when a target accepted it this frame. |
| `ui.begin_drop_target()` → `bool` | Something is dragged over the last item. Then `ui.accept_drop`, and `ui.end_drop_target()` (only when it returned true). |
| `ui.accept_drop(kind)` → `text` or nil | The payload's text in the frame it's dropped here. A drop counts as the player's click (`input.press`, `input.use_skill`, `menu.act`). |
| `ui.drag_payload()` → `kind, text` or nil | What this mod's drag carries, while one goes on. |

Not in layout mode (the player is moving windows then). The begin and end calls pair like the
other scopes.

## Draw lists

For free shapes (HP bars with gradients, frames, markers): `ui.draw_list(layer)` returns a list,
and its methods draw on it.

| Layer | Draws |
|---|---|
| `"window"` (default) | Into the current window (only inside one), clipped to it. |
| `"foreground"` | Over every window. |
| `"background"` | Under every window, over the game's picture. |

Coordinates are screen pixels. Take a window's origin from `ui.cursor_screen_pos()`, then reserve
the space with `ui.dummy(w, h)` so the window sizes around what you drew.

| Method | |
|---|---|
| `:rect(x1, y1, x2, y2, color [, rounding, thickness])` | An outline. |
| `:rect_filled(x1, y1, x2, y2, color [, rounding])` | |
| `:rect_gradient(x1, y1, x2, y2, top_left, top_right, bottom_right, bottom_left)` | Four corner colours. |
| `:line(x1, y1, x2, y2, color [, thickness])` | |
| `:circle(x, y, radius, color [, thickness, segments])` | |
| `:circle_filled(x, y, radius, color [, segments])` | |
| `:triangle_filled(x1, y1, x2, y2, x3, y3, color)` | |
| `:poly({ x1, y1, x2, y2, ... }, color [, closed, thickness])` | A polyline. |
| `:poly_filled({ x1, y1, ... }, color)` | A convex polygon. |
| `:text(x, y, color, text [, size])` | `size` in pixels (default: the current font's). |
| `:image(name, x1, y1, x2, y2 [, tint, u0, v0, u1, v1])` | One of the mod's PNGs. |
| `:game_image(file, texture, x1, y1, x2, y2 [, tint, u0, v0, u1, v1])` | One of the game's textures. |
| `:map_image(x1, y1, x2, y2 [, tint, u0, v0, u1, v1])` | The minimap's picture ([below](#images)). |

```lua
local dl = ui.draw_list("window")
local x, y = ui.cursor_screen_pos()
local w, h = 200 * ui.scale(), 12 * ui.scale()
dl:rect_filled(x, y, x + w, y + h, 0xc0080a0c, 3)
dl:rect_gradient(x, y, x + w * frac, y + h, 0xff4cc85a, 0xff4cc85a, 0xff26803a, 0xff26803a)
dl:rect(x, y, x + w, y + h, 0xff000000, 3, 1)
ui.dummy(w, h)
```

## Images

**The mod's own images:** any `.png` under `ui/`, named by its path from there
(`"icons/hp.png"`). Supported: non-interlaced PNGs, 8-bit grey, grey + alpha, RGB and RGBA, and
indexed (1–8 bits) with transparency, up to 4096x4096.

| Function | |
|---|---|
| `ui.image(name [, w, h, tint, u0, v0, u1, v1])` | Its own size unless given. `u0, v0, u1, v1` pick part of it (0–1). |
| `ui.image_size(name)` → `w, h` | |

A PNG that doesn't decode is reported when the mod loads. A name the mod has no PNG for is an error
(`no image "x"`), which ends the call.

**The game's pictures:** any texture in the game's CCS files (mods' replacements included), by
file and texture name, with its own palette, the right way up.

| Function | |
|---|---|
| `ui.game_image(file, texture [, w, h, tint, u0, v0, u1, v1])` | |
| `ui.game_image_size(file, texture)` → `w, h` | `0, 0` when it isn't there. |

Example: `ui.game_image("menu/XWIN_F00.CCS", "TEX_xwin_f00", 64, 64, nil, 0, 0, 0.68, 0.75)`
draws Kite's menu portrait. Its face fills u 0–0.68, v 0–0.75 of the 128×128 texture.

**Portraits from the models** (the Vulkan renderer, and the browser player's WebGPU): while a mod draws portraits (a face picture
or `"@head"`), the game draws each party member's head from their 3D model into a picture of its
own (four square slots side by side) each frame, and `character.portrait` hands that out (`file`
`"@head"`, `texture` the slot, `u0..v1` its part). It shows the character as the world does,
setup colours and other bodies included; the game's own face panels keep the game's pictures.

**The minimap's picture** (the Vulkan renderer, and the browser player's WebGPU): the game's minimap as the game draws it this
frame, alone (not the world behind it, nor the icons the game draws over it in another layer, such
as a town's shop bubbles). It's a square picture of the map's rectangle on the screen. It keeps
coming while `hud.hide("minimap")` keeps the game's own map off the screen, so a mod can draw the
map in its place, larger, cropped round Kite (texture coordinates) or tinted.

| Function | |
|---|---|
| `ui.map_image(w, h [, tint, u0, v0, u1, v1])` → `bool` | `false` (an outlined space) when there's no picture: another renderer, or no minimap now (a battle, a scene without one). |
| `:map_image(x1, y1, x2, y2 [, tint, u0, v0, u1, v1])` → `bool` | The same in a draw list, but `false` draws no outline. |

`game.map` (in the `game` section above) gives where things are on the picture, with every renderer.

The renderer draws the picture only while a mod asks for it (for a second after the last call), so
a mod that doesn't draw it costs nothing.

Textures are made when an image is first drawn and freed at a reload. With the Vulkan renderer,
each image a mod draws takes one of the overlay's 128 texture slots, so keep a mod's images to
dozens, not hundreds.

## Fonts

A mod's own fonts: every `.ttf` and `.otf` file under its `ui/` folder (in a zip too), named by
its path from there, as images are (`"fonts/NotoSans-Regular.ttf"`). They're loaded with the mod
and at each reload; a file that isn't a TrueType or OpenType font is reported then and left out. A
mod may have up to 32 font files, 32 MB in all. Missing characters use the bundled Unifont-JP fallback.

| Function | |
|---|---|
| `ui.fonts()` | The mod's fonts' names, in name order. |
| `ui.push_font(name [, size])` | Text is in that font, at `size` pixels (default: the current size), until `ui.pop_font()`: `ui.text`, widgets' labels, `ui.text_size`, draw lists' `:text`. Inside windows and outside them (text on the foreground and background draw lists). An unknown name is an error. |
| `ui.pop_font()` | |

`push_font` and `pop_font` pair like the other pushes: a pop that doesn't match the newest push is
an error, and a font left pushed is popped after the call, so one mod's fonts never reach another's
text.

## `game`: reading the game

`game` is a fresh table every frame: the snapshot the game took at its last frame. A mod can
change its copy; that changes nothing in the game or for other mods. The game only takes
snapshots while some UI mod draws.

Items, key items, storage stacks and party skills include `acquired`. Larger numbers indicate
more recent additions or newly granted skills. Zero means the entry predates recorded history.
Use it to sort the current snapshot. Ranks can change as entries leave the list.

| Field | |
|---|---|
| `game.valid` | A scene is running. Without one, the lists (`party`, `enemies`, `npcs`, `items`, `key_items`, `members`, `options`) are empty and the rest of the state is missing. `screen`, `mode`, `cutscene`, `hud_hidden` and the functions are always there. |
| `game.screen` | `x, y, w, h`: the game's picture in window pixels, and `scale`, the overlay's UI scale. Always there. |
| `game.frames` | The game's frame count (buffer swaps). |
| `game.seq` | Counts snapshots. |
| `game.paused` | |
| `game.mode` | What the game is doing, from its status: `"world"` (playing in The World), `"desktop"`, `"title"`, `"demo"` (the opening and logos), `"entering"` (the setup of a new game or a log-in, before The World runs), `"game_over"`, `"boot"` (starting, or between two of those). Always there. A HUD shows in `"world"`. |
| `game.cutscene` | An event scene plays: the game has turned its own HUD off for it (the story's scenes, a field's or dungeon's arrival scene, the tutorial's scripted scenes with the camera moving on its own, the cathedral's scenes over black), between its lines too; a movie (a volume's opening); the Springs of Myst's scene once a piece is thrown in; a Ryu Book, its scene and its pages. A menu opened in one (the tutorial's) isn't: it's the player's to play. Talking to someone, a menu or a notice isn't one. |
| `game.book` | A Ryu Book's pages are open (its scene over; `game.cutscene` is on through both). The game draws them, takes the pad for them, and fits its own messages to them. |
| `game.hud_hidden` | The game has its own party panels off (or fading out) now, for whatever reason: an event scene, a menu, a notice. |
| `game.new_mail` | The localized unread mail notice while active, otherwise nil. |
| `game.dialog` | The game's message window while open, otherwise nil. Its rectangle uses window pixels (`x, y, w, h`). `opacity` ranges from 0 to 1. `closing` signals the fade out. `kind`: `"message"` (what someone says; a menu's help line too, which uses the same window), `"notice"` ("Data loaded.", a trap removed), `"choice"` (a yes/no question in it), `"narration"` (words with no window: Kite's thoughts as white lines over black; `x`, `y`, `w`, `h` where their text is drawn, nil when nothing is, as when a mod hides it with `hud.hide("message_window")`, which hides these lines and their cursor too; `dialog.next()` goes on from them). Menus are `menu.current()`. What it says: `text` (its lines as typed so far), `full` (the whole lines of this page), `speaker` (the name in its name box, or nil), `speaker_key` (that character's `key` when they're in the party), `waiting` (the page is done: OK goes on), and for a question `choices` (`{ "Yes", "No" }`, its own words) and `selected` (the cursor, from 1). Event scenes' messages count too (subtitles). The pad's button marks in the game's text come as △ ○ □ × (a font without them shows boxes: Obsidian writes them as words). The game doesn't know how many pages a message has, so there's no page count. |
| `game.battle.active` | In battle. |
| `game.place` | `kind` (`"town"`, `"field"`, `"dungeon"`, `"none"`), `area`, `server`, `town`, `field`, `dungeon`, `floor`, `block`, `level`. |
| `game.player` | Kite: the same table as `game.party[1]`, with `infection` (his infection from Data Drain, 0 to `infection_max`, 100) and `infection_level`: `"safe"`, `"warning"` from 60, `"danger"` from 80, where the game's drain panel warns. |
| `game.party` | The party members present, Kite first (up to 3). A member's `heal_target` is true when selected with the D-pad for party actions. |
| `game.target` | The character Kite targets (as the game's command target has it), or nil. |
| `game.enemies` | The enemies the game has near Kite (16 at most). |
| `game.npcs` | The people here Kite can talk to, nearest first (24 at most; the party left out): `{ key, name, kind, type, pos, distance, height, targeted, x, y, on_screen }`. `kind`: what Action on them opens, `"cast"` (one of the cast, not in the party), `"player"` (a player character), `"npc"`, `"merchant"`, `"elf_shop"`, `"save_keeper"`, `"breeder"` or `"spring"` (the Springs of Myst's Monsieur). `x`, `y`: over their head in the window's pixels (as the game raises speech bubbles, 0.9 of `height` above `pos`), `on_screen` when that point is in front of the camera and on the picture. With `hud.hide("npc_names")` a mod draws their names itself. An online player (`kind = "player"`, online builds) also has what `game.players` gives: `peer`, `level`, `job`, `job_name`, `hp`, `hp_max`, `sp`, `sp_max`, `in_party`, `leader`, `staff`. |
| `game.loot` | Online builds, in a party: the open Need/Greed loot rolls (none for a player with nobody to roll against: they just get the item), oldest first, then each one's result for 8 seconds: `{ roll, category, id, name, seconds_left, chosen, choice, decided, result, winner, winner_name, won, players }`. `roll` is the roll's number for `game.loot_choose`; `category`, `id` the item (`game.item_info`). Undecided: `seconds_left` until whoever hasn't chosen passes (30 at the start), `chosen` once this player has, `choice` theirs (`"need"`, `"greed"`, `"pass"`). Decided: `winner` (a peer id) and `winner_name`, nil when everyone passed (on an mmo server, a winner out of view has no `winner` and `winner_name` `"Someone"`); `won` when it's this player; `result` the overlay's text. `players`: who rolls, `{ peer, name, you, choice, roll, winner }` (a player out of view: `peer` -2, `name` `"Someone"`), each `choice` as it comes in (nil until then; a leader on an older version tells nobody's until the result), `roll` (1-100) once decided, for need and greed. Empty with no session; nil off the online branch. With `--loot-native` the game asks in its party menu instead (`menu.current()` page `"loot_roll"`), and this is empty. |
| `game.loot_choose(roll, choice)` → `bool` | This player's choice in an open roll from `game.loot`: `"need"`, `"greed"` or `"pass"` (or 1-3). Only on the player's click or key press, as `menu.choose`; false otherwise, or when the roll isn't open or this player has already chosen. Online builds only. |
| `game.loot_auto([choice])` → the setting | Online builds: `"need"`, `"greed"` or `"pass"` (or 1-3) answers every new roll in `game.loot` with that choice as it opens, as the player's click on it would; `nil` turns it off. A standing setting, so no click is needed (as `hud.hide`); a reload clears it, so a mod sets it again as it loads (`game` is there while a mod loads, with `valid` false until the game runs). With no argument it only gives the setting (nil when off). With several mods setting it, the first in the load order counts. The players' choices and the result go on showing in `game.loot`. |
| `game.channels` | Online builds on an mmo server: the town channels, nil elsewhere: `{ town, channel, total, cap, list }`. `town` and `channel` (from 1) are this player's, nil outside a town; `total` the players on the server ("N online"); `cap` a channel's size; `list` this town's channels, `{ channel, players, full, here }` each. |
| `game.channel_request(n)` → `bool` | Online builds on an mmo server: ask to move to channel `n` of this town (a number from 1, `"any"` for any with room, `"new"` for a new one); the party's leader moves the whole party, a member's request is refused. Outside a town it's the wish for the next town. False when not on an mmo server or the mod may not act now (as `menu.choose`); the answer shows as `game.channels`' change, or a line in the chat log (full, kept with the party). |
| `game.players` | Online builds: the other players in the session, wherever they are: `{ peer, name, level, job, job_name, hp, hp_max, sp, sp_max, in_party, leader, staff, area [, floor, block] }`, as their games last sent them (HP and SP several times a second). `in_party`: in Kite's party; `leader`: its leader. `staff` is `"moderator"`, `"gm"` or `"admin"` for dedicated server staff, and `nil` for other players. `area`: `"town"`, `"field"`, `"dungeon"` (then `floor` and `block`, the room) or `"away"` (the desktop, the title). Empty with no session; nil off the online branch. Players nearby are in `game.npcs` too (in towns), party members in `game.party`. |
| `game.key_items` | Kite's key items, as the Key Items page lists them (its pages in order): each `{ id, category (15), name, description = { lines }, count, acquired, page, usable }`. `usable` is the page's own greying (Grunty's food only for Grunty, the flute in a field). |
| `game.options` | Each setting the Options menu's screens show, in their order: `{ id, group, label, kind, value, choices, min, max }`. `kind` is `"choice"` (`value` an index into `choices`), `"toggle"` (`true`/`false`) or `"range"` (a whole number from `min` to `max`); `group` is the screen (`"Controller"`, `"Vibration"`, `"Screen"`, `"Sound"`, `"Voice"`, `"Text Window"`). Ids: `controller`, `vibration`, `screen_x`, `screen_y`, `main_volume`, `bgm_volume`, `se_volume`, `output`, `voice`, `text_window`. The Options menu's Reset (back to the title) stays the game's own screen. |
| `game.quests` | What the story and the side quests want next: a list, the story's quest first, then the side quests Kite has met, and `.done`, the finished ones. Each quest: `{ id, kind, volume, title, tasks }`; `kind` is `"story"` or `"side"`, `volume` 1 to 4, `title` (from its mail, board post or area) may be nil. Each of `tasks`: `{ kind, text, done }`, `text` ready to show in the player's language; `kind` is `"mail"`, `"board"`, `"news"`, `"desktop"`, `"login"`, `"town"`, `"field"`, `"dungeon"`, `"search"`, `"talk"`, `"gate"`, `"party"`, `"item"` or `"fight"`; where they apply also `name` (the subject, town, character or item), `from` (a mail's sender), `id` (a cast member's), `count` (items), `server`, `server_name` and `words` (an area's three keywords; nil while Kite doesn't have them). `tasks` is empty while the game itself waits for something. Worked out a few times a second while a mod reads it, so the first read gives an empty list. |
| `game.town_traders` | In a root town, the wandering player characters who trade there: the ones the game picked for this visit (up to 16, picked anew each time the town loads), in view or not. Each: `{ id, name, in_view, fixed, offers }`, with `key`, `pos` and `distance` for those who are somewhere now: whoever is `in_view` (near enough to be shown), and those who stand talking in a group anywhere in town. The rest walk in when Kite comes near. Each of `offers`, as their Trade menu would list them now: `{ name, category, id, count, affordable }` with `worth` (to them, as in `game.trade`) or, from a `fixed` trader, `wants` (`{ { name, category, id, count }, ... }`). `affordable`: Kite's bag has what a fixed trade wants, or three kinds of items worth enough together. Worked out a few times a second while a mod reads it, so empty at the first read; empty outside a town. Online, each player's game picks its own. |
| `game.members` | The Member Address list (who the Party menu's Add lists): each `{ id, name, job, job_name, level, in_party, available }`, Kite left out. `available`: they'd come if called now. |
| `game.storage` | While the storage keeper's menu is open (any of its pages), what's kept: `{ items = { { name, category, id, count, acquired }, ... }, capacity }` (`capacity` is 198 kinds, 99 of each). nil otherwise. |
| `game.save_cards` | While the save screen asks which memory card: `{ { slot, label, present, free_kb, selected }, ... }` for slots 1 and 2 (`present`: a card in it; `free_kb` its free space; `selected` the screen's cursor). nil otherwise. In this port only slot 1 has a card. |
| `game.saves` | While the save screen lists the card's files (after its card is chosen), the twelve files: `{ { slot, used, label, level, playtime, volume, parody }, ... }` (`label` the name the screen shows; `playtime` in seconds; `volume` the volumes cleared, `parody` true when the save is in the game's parody mode (shown in other colours)). An empty file has only `slot` and `used = false`. nil otherwise. |
| `game.box` | A full bag at a treasure box (or a drained item), while the game asks what to throw away for it: `{ item = { name, category, id } }`, the find. nil otherwise. |
| `game.bubbles` | The speech bubbles over characters' heads up now (the party's chatter, NPCs' remarks, Grunty, online players' lines), oldest first: `{ { key, name, text, time, x, y, w, h }, ... }`: the speaker's key and name, the line, the seconds left, and where the game draws it in window pixels (when it's on the screen). Empty when there are none. |
| `game.trade` | A trade (with a party member, an NPC that trades, another player online), while its lists wait for a choice: `{ stage, partner = { name, key }, fixed, offers, items }`. `stage`: `"choose"` (what Kite wants) or `"offer"` (what he gives for it). `offers`: what the partner offers, `{ name, category, id, count, worth }`; a fixed trade's (`fixed`, some NPCs) have `wants` instead of `worth`, the items it takes (`{ category, id, count }`). `items`: Kite's items as `game.items` with each one's `worth` to this partner. A trade goes when what's given is worth at least the offer's `worth` (an item the same as the offer counts nothing); online, another player decides. nil otherwise. |
| `game.tutorial` | While one of the tutorial's menus is open (Orca walking Kite through the Personal, Party, gate, skill, target and chat menus, and a treasure; `menu.current()` id `"tutorial"`), what its step waits for: `{ step, button, row, page, label, word }`. `step`: `"press"` (a button: `button` `"personal"`, `"chat"`, `"action"` or `"ok"`), `"choose"` (row `row`, on page `page` when it has pages, then OK; `label` its text when `menu.options` has it), `"wait"` (it's talking, or between steps: its words are `game.dialog`). `word`: in the gate's keyword lesson, the word it's on, 1 to 3, then 4 with all three picked (nil in the others). With the menu replaced, the button a `"press"` step waits for still reaches the game, OK moves her words on, and OK does a `"choose"` step (`menu.replace`). The tutorial's lists are also `menu.options` (the rows it doesn't want greyed); the skills lesson's and the chat lesson's lists give all their pages as one list (as `menu.options` does for the Personal menu's Skills), and `row` and `label` point into it (`page` is the page the row is on). |
| `game.grunty` | The Grunty being fed, while the breeder's feeding list waits for a choice: `{ name, key, level, eaten, traits, foods }`. `traits`: `{ size, smell, crooked, cruel, iq, pure }`, what its food has made of it so far; `eaten` how many foods. `foods`: the foods Kite has (key items), `{ id, category, name, count, effects }`, `effects` what one does to each trait. nil otherwise. The breeder's own first page (feeding, the lessons) is `menu.options`. |
| `game.name_entry` | The new game's registration screen while it's up (its messages, the user and character name with its letter grid, the Proceed? question), else nil: `{ stage, message, waiting, field, user, character, max, selected }`. `stage`: `"info"` (a message: OK goes on), `"entry"` (typing a name), `"confirm"` (the names and Proceed? with YES / NO), `"between"` (going from one to the next). `message`: its lines as shown; `waiting`: the message is done; `field`: `"user"` or `"character"`, the one being typed; `user`, `character`: the names so far; `max`: `{ user, character }`, the longest each may be; `selected` (at the question) 1 YES, 2 NO. |
| `game.area_info` | The Area Info page's details for the field or dungeon Kite is in, nil in a town: `{ words = { three texts }, battle_level, element, rows }`, `rows` as `game.gate_status`'s (which keyword decides each part of the area). |
| `game.actions` | Skills, items and tools for a hotbar. `active` is true when Kite can act in a field with no menu open. Each entry in `list` has `kind` (`"skill"` or `"item"`), `id`, `name` and `usable`. Skills include `sp_cost`. Items include `category` and `count`. |
| `game.auto_attack` | In a scene, `on` reports whether auto-attack is enabled and `swinging` reports an attack this frame (also while the player holds the attack button, with `on` false). Kite attacks enemies in reach while free to act. Moving or using a skill pauses attacks. Auto-attack ends when the fight ends or Kite leaves the field. |
| `game.language` | Active text language ID, including custom packs. Refresh cached names and descriptions when it changes. |
| `game.personal_ready` | The game's Personal menu could open now (no menu or scene up, Kite free to act, out of battle): the Personal actions of `menu.act` run without it. On a field a server runs, in battle too (there the game's menu wouldn't stop the world anyway). |
| `game.items` | Kite's items: each `{ name, category, id, count, acquired, usable }` (`usable`: the item menu would let him use it now, as it greys them: the Fortune Wire with a treasure in reach and on screen, the Sprite Ocarina in a dungeon out of battle). |
| `game.shop` | While a shop is open: `{ kind ("items", "equipment", "magic"), items = { game.item_info tables } }` (the price is what it asks; it pays `sell_price`). Shops don't run out, except of a randomizer's entries (category 16): one of each, and buying it gives no item. A trade's `offers` can have them too. The game names no shop. |
| `game.map` | The minimap the game draws now (nil without one: a battle, a scene without a map): `{ kind ("town", "field", "dungeon"), kite = { u, v, facing }, icons, explored }`, in the minimap picture's coordinates (`u`, `v`: 0–1 across `ui.map_image`'s picture; outside 0–1 when off it). `facing` is the arrow's rotation (radians, as the game turns it). `icons`: what the game marks on it, each `{ kind, u, v }`: `"portal"` (with `used`: its symbol fading, opened), `"object"` (a dungeon's marked object, with `name`, the game's), `"up"` and `"down"` (a floor's ways up and down), `"place"` (a town's marked place, the point of its bubble, by `index`), `"dungeon"` (a field's dungeon entrance); those the game keeps a world position for have `pos = { x, y }`. Towns include offscreen places. On the 140 × 256 town atlas, coordinates are `(160 * u, 160 * v + game.map.top)`. Unexplored dungeon rooms omit objects. `explored` (dungeons): the centres of the rooms the map shows, `{ { x, y }, ... }` in world units. |
| `game.map_to_picture(x, y)` → `u, v` | Where a point of the world (`character.pos`'s x and y) is on the minimap's picture, as the game places things on its map (the map moves with Kite). nil without a map. |
| `game.gate` | While the Chaos Gate is open, the tutorial's gate lessons too: `{ server (0-4), server_name ("Delta" ... "Omega"), words = { {column 1's}, {2's}, {3's} } (the words Kite knows), word_ids (parallel numeric IDs), recent = { {w1, w2, w3}, ... } (the warp history, newest first), events = { {w1, w2, w3, note = text}, ... } (the story's keywords; `note` is Word List's help on them, where they come from, in the player's language; nil when it has none), towns = { { server, name }, ... } (Other Servers: the root towns Kite may warp to now; empty while the story keeps him on this server) }`. Each event and recent triple also has `ids`, the three word IDs in the same order. |
| `game.gate_status(word1, word2, word3)` → `{ rows }` or `nil, reason` | The gate's STATUS window for three words (texts as `game.gate` lists them, as `menu.act("gate")` takes them): `rows` is the game's nine, `{ label, ranks = { r1, r2, r3 } }` (`"Field Type"`, `"Dungeon"`, `"Weather"`, `"Ground Level"`, `"Structures"`, `"Area Level"`, `"Monsters"`, `"Items"`, `"Magic Portals"`). Each word that affects a row has a rank, 1 for the one that decides it (the highest priority among those that affect it), as the game colours its marks; `false` for a word that doesn't. `gems = { g1, g2, g3 }` the same as the game's gem colours: `"red"` (rank 1, it decides), `"green"`, `"blue"`, or `false`. The game shows marks, not values, and so does this. Also what the gate's Warp/Cancel screen shows for the words: `battle_level` (its Battle Level), `element` (`"Earth"`, `"Water"`, `"Fire"`, `"Wood"`, `"Thunder"`, `"Darkness"`), `protected` (the warp stops at the gate's hack questions first), `story` (a story area) and `enemies`, the area's enemy group, the one Battle Level is the highest level of: `{ { kind, name, level, element, weak_to }, ... }` (`kind` the enemy's kind, as a character's `id`; `element` its strongest attribute, nil for a tie; `weak_to` the element a skill needs to hit it elementally, the opposite one: Earth and Wood, Water and Fire, Thunder and Darkness). The game works those out by generating the area, so the first call for three words asks it and returns `pending = true` without them; a later call has them (a frame or so; kept for each three words while the gate stays open). Asking from the gate's first page only (a replaced gate stays there), or in the tutorial's gate lessons. While the gate is open (`"menu not open"`, `"unknown words"`). |
| `game.restart()`, `game.quit()` → `bool` | Ask the player (the game's own question, Restart or Cancel, Quit or Cancel) to restart the game from its start, as a console reset (it starts again with the same command line), or to quit it, as closing the window does. Only on the player's click; false otherwise. The overlay's Game menu has the same two. |
| `game.gate_find{ min_level, max_level, elements, limit }` → `{ results }`, `{ pending = true, scanned, total }` or `nil, reason` | Every three words of the gate's columns (`game.gate.words`: one from each) worked out as `game.gate_status`'s areas are, for finding where to go. The game reads a few hundred a frame from the gate's first page (some thousands of words in a second or so); until it's done, `pending = true` with how many it has read. The scan is kept while the gate's words and server stay the same, so a new range or filter answers at once. `results`: `{ words = { three texts }, battle_level, element, protected, story, enemies }` each, as `game.gate_status` gives them, by Battle Level (then the words); only those with `min_level <= battle_level <= max_level` (each optional); with `elements` (optional, a list of `"Earth"` ... `"Darkness"`), only those whose `element` is one of them or one of whose enemies is weak to one; the first `limit` (optional). While the gate is open (`"menu not open"`). |
| `game.skill_info(id)` | What the game says of a skill: `{ id, name, description = { lines }, sp_cost, kind, target ("party" or "enemy"), level, element }`, or nil. `element`: an elemental skill's (`"Earth"`, `"Water"`, `"Fire"`, `"Wood"`, `"Thunder"`, `"Darkness"`; the game's own check), nil for one without: an Elemental Hit is a skill whose element is the target's `weak_to` (half the time, double damage). |
| `game.item_info(category, id)` | Returns `{ category, id, name, description = { lines }, price, sell_price, skill }` or nil for an unknown item. Equipment also has `equip_slot`, `level`, `skills` (IDs for `game.skill_info`), `stats` and `effects` (nonzero bonuses). For armor, `level` is weight. Wavemasters can wear up to 1, Twin Blades and Long Arms up to 2, and other classes up to 3. Weapons include `job` and `job_name`. Their `level` is 0, or 99 for a missing mod weapon. |

**A character** (in `party`, `player`, `target`, `enemies`):

| Field | |
|---|---|
| `name`, `id`, `type`, `level` | `id` is the cast member for the party, the enemy's kind for enemies: two Goblins share it. |
| `key` | This character while it exists, unique: what `input.target` takes, and what to track a character by across frames. |
| `hp`, `hp_max`, `sp`, `sp_max` | Exact values, for enemies too. |
| `job`, `job_name` | Party members only: 0–5, and Twin Blade, Blademaster, Heavy Blade, Heavy Axeman, Long Arm or Wavemaster. |
| `gold` | Kite only; nil when he has none. |
| `pos` | `{ x, y, z }` in the game's units (z is up). |
| `facing` | Radians on the ground plane. |
| `distance` | From Kite, in the game's units. |
| `conditions` | The conditions on now, each with its time left (see below). Missing ones aren't in the table. |
| `conditions_total` | Each condition's length as it was applied (its time left when it came on, or was put on again), for a bar's full width. |
| `stat_changes` | Stat raises and lowerings on it now (Ap Vorma, Dek Vorma, Pure Water and the other Bloods and Waters, fountains, statues, traps), party, enemies and bosses alike: `{ { stat, index, amount, time, total }, ... }` in `stats`' order. `stat` is the status page's name ("Physical attack" ... "Darkness", "Spirit", "Body") and `index` its place (1-16); `amount` the change in the status page's points (positive a raise, negative a lowering: Ap Vorma 5, Pure Water 10); `time` its time left as the game counts it (one a game update) and `total` its length as applied, as `conditions_total`. The game doesn't keep what applied it. The game's own row of status icons shows these with the conditions. |
| `speed_value` | The speed condition's amount. |
| `targeted`, `dead` | Booleans. |
| `stats` | The party's: the status page's stats, `{ { name, value }, ... }` as it shows them: Physical attack, defense, accuracy, evade, the same Magical, Earth, Water, Fire, Wood, Thunder, Darkness, Spirit, Body. |
| `effects` | The party's added effects (Life Drain, Skill Drain, Critical Hit, Death, No Damage) that are on, `{ { name, value } }`. |
| `exp`, `exp_next` | The party's EXP towards the next level, and what's left (1000 a level). |
| `equipment` | The party's: `{ { slot, item = { category, id, name } or nil }, ... }`, slots Weapon, Head, Body, Hand, Leg. |
| `skills` | The party's: `{ { id, name, acquired, sp_cost, kind, usable }, ... }`. `kind` is the skill menu's tab: `"attack"`, `"magic"`, `"recovery"`, `"strengthen"`, `"weaken"`, `"data_drain"`. `usable` is the skill menu's own check (Kite's: not in a town, enough SP, a target for it). |
| `protect_break` | Enemies in Protect Break: the game's count left (300 when it begins, one a game update; bosses keep their own counts). nil when not in it. |
| `drainable` | The target menu would offer Data Drain on it now: in Protect Break, in Data Drain's reach, a kind it takes, alive and in view (the game's own check). |
| `acting` | The skill it's using now, `{ id, name, state, item }`, or nil. `state` is `"requested"`, then `"acting"` as Kite's or a party member's action starts (enemies may stay `"requested"` throughout); `item` is true for an item's effect. There's no progress or total: the game times skills by their animations. The normal attack isn't counted. |
| `portrait` | Party members (and the target when it's one of them): `{ file, texture, u0, v0, u1, v1, rendered [, face] }`, ready for `ui.game_image(p.file, p.texture, w, h, nil, p.u0, p.v0, p.u1, p.v1)` or a draw list's `:game_image`. With the Vulkan renderer or the browser player's it's the character's head drawn from its 3D model as it stands now, in its own colours (a character made in the setup, an online player's): `rendered` true, `file` `"@head"`, square, on a clear background; `face` is then the game's face panel picture. Otherwise (another renderer, a scene with no model, the first moments) it's that face picture, `rendered` false; it follows what the panel shows (another body's face, online players' faces). nil for enemies and NPCs. |

**Conditions:** `poison`, `paralysis`, `sleep`, `confusion`, `charm`, `curse`, `speed`,
`regen_hp`, `regen_sp`, `drain_hp`, `drain_sp`, `invincible`, `critical`, `dying`, `hold`, `dead`.
Each value is the game's own count of time left, counted down once per game update; poison starts
at 5400. `critical`, `dying`, `hold` and `dead` are states rather than timers. To show seconds,
divide by the game's update rate. The unit-frames sample takes it as 60 a
second (poison's 5400 is then 90 seconds).

Names are the game's text in ASCII. Other bytes show as `?` (some enemies' names are corrupted on
purpose in the game).

### Damage events

`on("damage", fn(ev))` runs once for each number the game shows over a character (even with the
`"damage_numbers"` HUD part hidden), in the order they happened, before the frame's handlers:

| Field | |
|---|---|
| `source`, `source_id` | The attacker's `key` and `id`, or nil when the game doesn't know it (poison and other conditions name the victim). |
| `target`, `target_id` | Who the number is over. |
| `amount` | What the number shows (0 for a miss). |
| `miss` | The number was MISS. |
| `heal`, `sp` | A heal (HP or SP), an SP number. |
| `skill`, `skill_id` | The skill's name and id, or nil for a normal attack. Heals name theirs too (a healing skill, or an item that works as one); a heal over time or a drain has none. |
| `crit` | A critical hit. |
| `elemental`, `element` | An Elemental Hit: the game showed its Elemental Hit popup for this hit (the attack's element is the one the enemy is weak to, its `weak_to` in `game.gate_status`, so it does double damage). `element` is the attack's element in the game's words (`"Earth"`, `"Water"`, `"Fire"`, `"Wood"`, `"Thunder"`, `"Darkness"`), nil when not elemental. |

In an online session it covers the numbers your own game shows. The event doesn't say who buffed
the hit, because the game doesn't record who applied a buff.

## `menu`: the game's menus

| Function | |
|---|---|
| `menu.current()` → `{ id, page, closing }` or nil | `closing` stays true while `menu.close()` unwinds nested pages. The game's open menu, by name. `id` is the menu (`"personal"`, `"shop"`, `"gate"`, `"save"`, `"storage"`, `"options"`, `"chat"`, `"party"`, `"trade"`, `"box"`, `"target"`, `"data_drain"`, `"tutorial"`, ...), `page` the part of it open (`"main"`, `"items"`, `"skills"`, `"status"`, `"equipment"`, `"buy"`, `"sell"`, `"talk"`, `"words"`, ...). A page reached from another menu (a merchant's Talk) takes that menu's id. One without a name is `"other"`, page `"type_N"`. Options Reset uses page `"reset"`. Use `menu.options()` to read the question and its choices. A menu that has handed the screen to its own scene isn't open: at the Springs of Myst, once a piece is thrown in, Monsieur's scene is nil (and `game.cutscene`), his question a menu again; so is a Ryu Book, from its Use until it's closed. |
| `menu.list()` | The menu ids, in the game's order. |
| `menu.replace(id)` | While this mod draws: the game doesn't draw menu `id` (its menu layer is hidden, the party panels with it; the menu still opens, closes and keeps its state). Meanwhile the pad and keys move through ImGui windows (gamepad and keyboard navigation), the mouse goes to them, and the hidden menu gets neither; the player's Cancel button still closes it (not the tutorial's: they have no exit in the game). A replaced tutorial waiting for a button (`game.tutorial` step `"press"`) gets that button's press too (pad, or the key it's on), so the step goes on as in the game's own menu; OK also moves its words on (step `"wait"`), and on a `"choose"` step OK does the step as `menu.act("tutorial")` does (the row it wants, then OK). While a window of the mod's has the pad (`input.navigate`), OK on a `"choose"` step, or one waiting for OK, is only the window's: the player picks the row there, and the mod does the step. If the mod stops (an error, turned off), the game's menu draws again at once. |
| `menu.release(id)` | Gives it back. |
| `menu.claim(id)` / `menu.unclaim(id)` | While this mod draws, on a field a server runs: the button that opens menu `id` doesn't open it, and this mod gets `on("menu_claimed", id)` instead (the game's menu would stop the player's game while the world goes on there). Elsewhere the game's menu opens as ever. Only `"personal"` for now: the window it opens instead acts through `menu.act` with `game.personal_ready`. |
| `menu.open("personal")` → `ok [, reason]` | Opens the game's own Personal menu, as its button would, past a claim (`menu.claim`): for what a mod's window doesn't do, such as the key items' readings. Only on the player's click (`"no click"`), with no menu open (`"menu open"`), when `game.personal_ready` (`"not now"`). Only `"personal"`. |
| `menu.close()` → `bool` | Closes the game's open menu with Cancel, pressed into it until it's closed: each page backs out as Cancel takes it, and the menu leaves through its own exit (a keeper's or merchant's camera put back, the NPC let go). Cancel while a mod draws the menu (`menu.replace`) does the same. The tutorial's menus don't close (Orca's lessons have no exit in the game: closing one skipped it). Only on the player's click, as `input.press`. |
| `menu.act(action, ...)` → `ok [, reason]` | Does what the game's open menu does when the player confirms (below). |
| `menu.can(action, ...)` → `ok [, reason]` | Whether `menu.act` with the same arguments would be taken now: the same checks and reasons, without the click and without acting. `menu.can(action)` alone: whether the action is available in the open menu at all (`menu.can("gate")` at the gate). For `gate_out` and `log_out`, alone: whether the game's menu would offer them here and now (show the button only then). The game checks again when one runs. The registration screen's `name_*` actions aren't taken here (an error). |
| `menu.options()` → `{ title, items, selected [, page, pages, tabs, current, question, from] }` or nil | The choices the open menu shows now, as the game draws them: its pages (the Personal menu's Skills, Items, ..., Party), a page's own (Party's Add, Remove, Disband), a character's or a merchant's menu (Talk, Buy, Sell), the gate's first page, a yes/no question. For the questions with pages of their own (`menu.current()`'s `"invite"`, `"trade_offer"`, `"loot_roll"`, `"dialogue"` and `"reset"`), `question` is its words (lines split by `\n`) and `from` who asks: an invitation's player, a dialogue's character; `menu.choose(1)` answers the first choice (Yes, or for a party further in the story, its first way to join). `items` is `{ { label, enabled }, ... }` in the game's order and words, `enabled` false where the game greys it; `selected` the game's cursor (1-based). nil when the open menu isn't a list of choices (an item list, a status page, a keyword column). A tabbed list (the party chat's menu: Skill Usage, Strategy, Members; a town's Strategy and Members) also has `page` (its tab, from 1), `pages`, `tabs` (their names; `title` is the open one's) and `current` (the row in force now: the Strategy in use). Lists of several pages are given as one: Kite's skill lists (the Personal menu's Skills, the tutorial's skills lesson: `type` `"Attack"`, `"Magic"`, `"Recovery"`, `"Strengthen"`, `"Weaken"`) and the tutorial's chat lesson (its orders, tactics and members, `type` the tab's name), each item with `page` (1-5) and `type` (its page's heading); `selected` is 0 while the game's cursor is on an empty page. The Springs of Myst's list of the equipment to throw in is given whole (every piece, though the game's window shows 8), each item with `category`, `id` (for `game.item_info`) and `count`; `menu.choose(i)` throws that piece in (the game asks first), `menu.back()` leaves. |
| `menu.choose(i)` → `ok [, reason]` | Picks choice `i` of `menu.options()` as moving the cursor there and pressing OK would: the menu goes on through its own steps (a page opens, a question comes), and `menu.current()` and `menu.options()` show where it went. Only on the player's click, one action per click; the game's result comes as `on("menu_act")` with action `"choose"`. Reasons: `"menu not open"`, `"can't choose that"` (no such row, or greyed), `"no click"`. On a skill list, a skill of another page is turned to first, as L1/R1 would. |
| `menu.back()` → `ok [, reason]` | As Cancel: back one level, or closes the menu at the top. As `menu.choose` for the click and the result (`"back"`). |
| `menu.page(n)` → `ok [, reason]` | A tabbed list's tab `n` (as `menu.options` lists them), as L1/R1 turn it; its rows follow. The player's click only, one action per click (`"no pages"`, `"no such page"`). |
| `menu.protect(item [, on])` | Locks one of Kite's kinds of item (an entry of `game.items`, or any `{ category, id }`), or unlocks it with `on` false ([locked items](#locked-items-menuprotect)). |
| `menu.unprotect(item)` | Unlocks it (as `menu.protect(item, false)`). |
| `menu.protected(item)` → `bool` | Whether any loaded mod locks it. |
| `menu.protected_items()` → `{ item, ... }` | This mod's locks, each `{ category, id }`. |

### Aura Settings

Level 6 adds `menu.act("aura_settings")` to Personal and live panels. Check `menu.can("aura_settings")` first. Use `menu.current().page` for the page ID. Call `menu.replace("aura_settings")` before reading `menu.options()`. Other mods receive nil so generic list renderers leave the native controls visible. This works on the title screen and desktop too.

`menu.options()` gives the page title, visible `items`, selected row, one-based `first` row, `total` rows and `busy`. Each item has a `label`, `value`, `hint`, `enabled` flag and `kind` (`choice`, `action`, `binding`, `confirm`, `disabled` or `info`). Submenu links include `opens`, the destination page ID.

Use the visible row number with `menu.choose(i)` to select it. An optional second argument accepts `"left"` or `"right"` to change a value or binding slot, `"clear"` for bindings and `"up"` or `"down"` for mod order. Use `menu.page(n)` for long lists and `menu.back()` to go up one level. Each action needs a player gesture. Draw the `confirm` page when it appears and wait for the player's next choice.

### Locked items (`menu.protect`)

A mod can lock items so they aren't lost by accident. While an item is locked, the game's own
menus refuse to part with it, whichever menu the player uses: the shop's Sell, Discard, a full
bag's "throw away" for a find, a Spring of Myst, a trade and a present. The game plays its
"not allowed" sound, stays on the list, and the item's help line says it's locked. `menu.act`
refuses the same actions (`sell`, `discard`, `box_take`, `present`, and `trade` when it gives a
locked item) with the reason `"locked"`, whichever mod asks, and `menu.can` says so too. Using,
equipping and storing an item are not affected.

- Locks are by kind of item (category and id), not by a single piece.
- They last while the mod is loaded (an error that stops the mod keeps them). A reload or an
  unload lets them go, so keep the list in `savedata` (the character's) and lock again at load
  and on `on("save_loaded")`. At most 512 a mod.
- Several mods may lock: an item stays locked while any of them locks it.

```lua
local function relock()
  for _, it in ipairs(menu.protected_items()) do menu.unprotect(it) end
  for k in pairs(savedata.locks or {}) do
    local cat, id = k:match("^(%d+):(%d+)$")
    menu.protect({ category = tonumber(cat), id = tonumber(id) })
  end
end
on("save_loaded", relock)
relock()
```

### `menu.act`

`menu.act` runs the same code the game's menu runs on confirm, with the same checks and effects
(sounds, the menu closing after a use, the equipment change on the model). It acts only:

- **on the player's click** of one of the mod's widgets, as `input.press`: one action a click;
- **while the menu that does it is open**: `buy` and `sell` in a shop (`menu.current().id ==
  "shop"`), `gate` and `gate_town` on the Chaos Gate's first page (`"gate"`, page `"main"`),
  `option` in the Options menu (`"options"`, any screen), `use_key_item` on the Key Items page
  or the Personal menu's first (`"personal"`, page `"key_items"` or `"main"`), the other item, skill, equipment, party, Gate Out and Log Out actions in the Personal menu (`"personal"`, any page); the rest need the menu their row below names, **or
  with no menu open when `game.personal_ready` is true**: the game runs them as its menu would,
  without opening it, so a mod can have a Personal menu of its own (otherwise `"not now"`).

| Call | The game's menu |
|---|---|
| `menu.act("use_item", item [, target])` | Items: use. An item used on someone (a heal, a scroll) goes to `target` (a character's `key`: a party member or an enemy the target menu would list); without one, Kite (a revival such as Resurrect: the first knocked-out party member). Tools: the Fortune Wire goes on the nearest treasure in reach (a Risky Treasure's trap; `target` picks another of the ones the target menu would list), the Sprite Ocarina is used without the menu's question (ask your own). A notice the use brings up (the Wire's "trap removed") is confirmed for the player after a moment, since a replaced menu leaves no way to press OK on it; `game.dialog` shows it meanwhile. The menu closes, as it does. |
| `menu.act("use_skill", skill_id [, target])` | Skills: Kite's skill on `target` (default Kite; a revival: the first knocked-out party member), as the skill menu and its target list allow; the menu closes. Only Kite's skills: the game's menu uses no one else's. Data Drain has its own scene and isn't available. |
| `menu.act("equip", character, item)` | Equipment: `character` (a party member's `key`) wears `item` from their own items; the old piece goes back to their items. The class and level rules are the menu's. |
| `menu.act("discard", item [, count])` | Discard: `count` (default 1) of a Kite's item. |
| `menu.act("buy", item [, count])` | The shop's Buy: `count` (default 1) of an item it sells (`game.shop.items`), for the shop's price. |
| `menu.act("sell", item [, count])` | The shop's Sell: `count` of Kite's item, for half its price. |
| `menu.act("gate", word1, word2, word3)` | The Chaos Gate's warp, as New Keyword's: the words are texts as `game.gate` lists them, either one of each of `game.gate.words`' three columns, or a triple of `game.gate.recent` or `game.gate.events`. The click is the confirm: the gate's own warp follows (its check of the words: a story refusal closes the menu; a protected area opens the gate's hack questions, page `"hack"`; the party's transfer out; the warp history). Online, the party follows as it does from the menu. |
| `menu.act("gate_town", server)` | The gate's Other Servers: a warp to that server's root town (a `server` of `game.gate.towns`), as its confirm, with the transfer out. |
| `menu.act("party_add", member)` | Party > Add, confirmed: calls `member` (an entry of `game.members`, or its id) as the menu's call does, and they join. Town only, as the menu (`"only in town"`); `"party full"`, `"already in the party"`, `"can't come now"` (not answering calls), `"can't invite"`. The menu's question and their greeting are the mod's to show. |
| `menu.act("party_remove", member)` | Party > Remove, confirmed: the party member (their `key`, or `game.party`'s entry) leaves. Town only. |
| `menu.act("party_disband")` | Party > Disband, confirmed: everyone but Kite leaves. Town only. |
| `menu.act("gate_out")` | Gate Out, confirmed: the screen fades and Kite goes back to the root town (members not in the party leave), as the menu does. Only where the game's menu has it and doesn't grey it: a field's menu (not the story fields', not a dungeon's but the special ones), out of battle, when the story allows it (`"not here"`, `"not in battle"`). Online, the party follows as from the menu. The scene ends with it: `on("menu_act")` comes first. |
| `menu.act("log_out")` | Log Out, confirmed: the screen fades and the game goes back to the log-in screen. In a town (`"only in a town"`). |
| `menu.act("use_key_item", key_item)` | Key Items: its Use. `key_item` is an entry of `game.key_items` (or its id). The Key Items page must be open, or the Personal menu's first page, from where the game opens Key Items itself (`"open the Key Items page"` otherwise): the page moves to the item and presses OK, and goes on with its own checks, notices and questions, as the player's press would. |
| `menu.act("deposit", item [, count])` | Storage: puts `count` (1 by default) of Kite's `item` into it, as its Deposit page does once the count is confirmed. While the storage keeper's menu is open (`"storage"`, any page). Up to 99 of an item there, a free slot for a new one (`"storage full"`, `"too many"`); key items stay Kite's (`"can't store that"`). |
| `menu.act("withdraw", item [, count])` | Storage: takes `count` of a kept `item` (`game.storage.items`' entries) into Kite's items, as its Withdraw page does (`"none there"`, `"Kite's items full"`, `"too many"`). |
| `menu.act("save_card", slot)` | The save screen's card choice: slot 1 or 2 (or a `game.save_cards` entry), as the cursor there and OK; the screen goes on to read it (`game.saves` once it lists the files). `"no card"`, `"not now"` (not at the card choice). |
| `menu.act("save", slot)` | Saves to file `slot` (1-12, or a `game.saves` entry) as the save screen does: the card already chosen, the file chosen, its overwrite question answered Yes (ask your own first), its notices confirmed after a moment. From the save screen's file list, or its card choice before it (`"not now"` elsewhere in it). `on("menu_act")` comes when it's written, or with `"couldn't save"`, `"cancelled"`, `"menu closed"`. |
| `menu.act("box_take", item)` | A full bag at a box: throws all of Kite's `item` away for the find, as the game's list does once confirmed (ask your own question). While `game.box` is there (`"not now"`); key items can't go (`"can't throw that away"`). The box's menu closes as the game's does. |
| `menu.act("box_leave")` | ... leaves the find where it is. |
| `menu.act("trade", offer, give)` | A trade: the partner's `offer` (one of `game.trade.offers`) for `give`: one of Kite's items (one of it), or a list of up to three `{ item, count }`. As the trade's screens do once chosen and confirmed (ask your own question): from either of its lists (`"not now"` elsewhere), `"they don't offer that"`, `"nothing offered"`, `"Kite hasn't that many"`, `"not enough"` (worth less than the offer, or a fixed trade's items missing), `"too many"`, `"Kite's items full"`. The game's notices after it, and a party member's thanks, are dialogs as ever. Online, another player gets the offer to accept (`on("menu_act")` comes as it's sent). |
| `menu.act("present", item [, count])` | A present to a party member: `count` (1 by default) of Kite's `item`, as the present screen does once chosen and confirmed. On its item list (`"not now"`). Their reply and the notice are dialogs. |
| `menu.act("tutorial")` | Does the tutorial's step (`game.tutorial`): the button it waits for, or its row (and page) then OK, as the player's press would. `"not now"` while it talks or waits. |
| `menu.act("grunty_feed", food [, count])` | Feeds the Grunty `count` (1 by default) of `food` (a `game.grunty.foods` entry, or the key item's id), as the feeding screen does once chosen and confirmed (ask your own question). On its list (`"not now"`); `"not a food"`, `"Kite has none"`, `"Kite hasn't that many"`. How it takes it comes after, as dialogs. |
| `menu.act("name_next")` | The registration screen: OK on its message (`stage` `"info"`). |
| `menu.act("name_set", field, text)` | ... puts `text` in as the `"user"` or `"character"` name, as typing it would: only the grid's characters (letters, digits, `.,&<>()+-*/:;$|=?!{}'"~^`; `"not allowed"`), up to its `max` (`"too long"`). While typing (`"entry"`). |
| `menu.act("name_enter" [, text])` | ... the grid's Enter: the name being typed done, on to the character name or the question. With `text`, that name is set first (one click for both). |
| `menu.act("name_default")` / `menu.act("name_back")` | ... the grid's Default (the name back to the game's own), One Back (from the character name back to the user name). |
| `menu.act("name_confirm", yes)` | ... YES (`true`) or NO on Proceed? (`"confirm"`). The `name_*` actions act at once, with no `on("menu_act")`. |
| `menu.act("option", id, value)` | Options: sets one (`game.options`' `id`) as its screen would, at once (the sound's volumes heard, the camera type taken): a choice's index from 0, `true`/`false` or a number in range (`"out of range"`). While the Options menu is open (any of its screens, `"options"`), or with no menu open at all (`menu.can("option")` says when). It's kept in the save, as the menu's changes are. |

`item` is any table with `category` and `id`: an entry of `game.items`, `game.shop.items` or an
equipment slot's `item`, or `game.item_info(...)`'s result. Key items aren't sold or discarded, and
are used with `use_key_item`.

`"unequip"` (the game has none) always returns `false, "not available"`.

**The party of players** (online builds). These are the Online (F4) window's buttons, so they need
no menu open, only the player's click, and they act at once (no `on("menu_act")`). `player` is an
entry of `game.players`, or its `peer`. `menu.can` takes them too, so a mod can show a button only
where it would work.

| Call | |
|---|---|
| `menu.act("party_invite", player)` | Asks the player to join Kite's party. `"offline"`, `"not here"` (no such player in the session), `"already in a party"` (Kite's; nobody can see whether they're in someone else's: they decline then), `"party full"`, `"not the party's leader"` (only its leader invites). |
| `menu.act("party_leave")` | Leaves the party of players; its leader breaks it up. `"offline"`, `"not in a party"`. |
| `menu.act("party_remove_player", player)` | The leader puts a player out. `"offline"`, `"not in a party"`, `"not the party's leader"`, `"not in the party"`. |
| `menu.act("trade_request", player)` | Asks a player to trade, as the game's Party menu's Trade does: the game trades only with players in Kite's party whose characters are here. When they say yes, the game's Trade menus open on their items, and the trade goes on as with the game's (`game.trade`, `menu.act("trade")`). `"offline"`, `"not in the party"`, `"not here"` (in the party, elsewhere), `"busy"` (Kite in a menu or a fight, or a trade under way), `"no click"`. |

The answer to an invitation comes to every mod as `on("party_invite", function(ev) ... end)`,
`ev = { peer, name, accepted [, reason] }`, whether a mod, the F4 window or the party menu sent it.
When `accepted` is false, `reason` is `"declined"` (also when they were in a party already),
`"party full"` (it filled up meanwhile) or `"left"` (they left the session first).

The answer to a trade Kite asked for comes the same way, as `on("trade_request", function(ev) ... end)`,
`ev = { peer, name, accepted [, reason] }`, whether a mod or the game's Party menu asked. `accepted`:
their items came and the Trade menus open. Otherwise `reason` is `"declined"` (they turned it down),
`"busy"` (in another trade, or nothing they can trade) or `"left"` (they left the party first).

```lua
for _, p in ipairs(game.players or {}) do
  if menu.can("party_invite", p) and ui.small_button("Invite " .. p.name) then menu.act("party_invite", p) end
end
```

Everything else a menu offers that `menu.act` doesn't name is `menu.choose` through its own pages. An unknown action is an error.

A mod that replaces the gate's menu (`menu.replace("gate")`) draws all of it itself: Random (three
words of `game.gate.words` the mod picks), New Keyword, Word List (`events`), Warp History
(`recent`) and Other Servers (`towns`), warping with `menu.act("gate", ...)` and
`menu.act("gate_town", ...)`; Cancel closes it. During a warp the gate's page changes (`"new_word"`,
`"servers"`) until Kite leaves. The other pages are the game's questions: release the menu when
`menu.current().page` isn't `"main"` (the hack questions of a protected area, say), or the
player can only cancel them.

The call returns at once. `ok` is `true` when the action was queued: the runtime's own checks,
from what the mod could see, passed. Otherwise `false` and a reason: `"no click"`, `"menu not
open"`, `"none left"`, `"not that many"`, `"can't use"`, `"no such skill"`, `"not in the party"`,
`"not sold here"`, `"full"`, `"not enough gold"`, `"not on the first page"`, `"unknown words"`, `"can't go there"`,
`"open the Key Items page"`, `"Kite has none"`, `"out of range"`, `"not now"`, `"only in town"`, `"party full"`,
`"already in the party"`, `"can't come now"`, `"can't invite"`, `"no one to leave"`, `"not here"`,
`"not in battle"`, `"only in a town"`, `"busy"`, `"locked"`, `"no such item"`, among others. The game runs a queued action at the
start of its next menu pass and checks everything again. Its result comes to the mod that asked as
`on("menu_act", function(ev) ... end)`, `ev = { action, ok, reason }`, with the game's reasons too
(`"can't equip"`, `"already equipped"`, `"no target"`, `"only on Kite"`, `"not in town"`, `"not enough SP"`,
and `"menu not open"` when the menu closed in the meantime). Tools are always passed to the game, so
their reasons are the game's: `"no treasure near"`, `"only in a dungeon"`, `"not in battle"`, `"not now"`. The snapshot after it shows the change.

Online, these are the player's own menu actions, as with the menus by hand: the items and gold
come from the player's own game, and an equipment change is sent the way the equipment menu sends it. Another
player in the party can't be equipped (`"another player's"`), as in the menu.

## `dialog`: the message window

What the game's message window says is `game.dialog` (above). A mod that draws the window itself
moves it on with these, on the player's click or hotkey only, one action per click (as `menu.choose`). Each returns
`ok [, reason]` (`"no dialog"` with none up, `"no such choice"`, `"no click"`); the game takes it
on its next check of the window.

| Function | What it does |
|---|---|
| `dialog.next()` | As OK on it: finishes the typing, or goes to the next page, or closes it. |
| `dialog.choose(i)` | A question's choice `i` (1 or 2), as moving the cursor there and OK; shown at once if it was still typing. |

`hud.hide("message_window")` hides the game's window while the mod draws its own: the text goes on
as ever, and the game's own OK still works.

## `chat`: the online chat

Online builds only (`chat` is nil elsewhere). The runtime keeps the keyboard side: T opens the
chat, the game's keyboard is blocked while it's open, and Esc closes it, whichever window shows it.
A mod that replaces the overlay's chat window draws it and sends what the player typed.

| Function | |
|---|---|
| `chat.active()` | True while an online session is running. |
| `chat.is_open()` | True while the chat is open (the player opened it and hasn't closed it). |
| `chat.just_opened()` | It opened this frame: focus the text box (`input_text`'s `focus`). The key that opened it is dropped. |
| `chat.open()` → `bool` | Opens it as T does: the game's keyboard is blocked, `just_opened()` is true next frame, Esc closes it. Only for the player's click, once (a chat window's "click to chat" box). False when it can't open now (no session, or the mail or the board is open) or no click asked. |
| `chat.close()` | Closes it, as Esc. |
| `chat.log()` | The last lines, oldest first: `{ seq, name, text, self, time }`. `seq` counts up across the session; `time` is when it came in, `{ hour, minute, second }` of the computer's clock (lines from before the mod loaded carry theirs too). Each has `channel`: `"all"` (everyone), `"party"` (Kite's party only) or `"tell"`. A private line (a tell) also has `tell = true`: a tell sent to you has the sender in `name`; one you sent has `self = true` and the recipient in `to`. `staff` is `"moderator"`, `"gm"` or `"admin"` for dedicated server staff, and `nil` for other speakers. Lines from `"*"` are the game's own notes (the party, a tell that couldn't go). |
| `chat.say(text [, channel [, opts]])` → `ok [, reason]` | Sends a line as the overlay's Enter does (with the bubble over Kite) and closes the chat. With `opts.keep_open = true` the chat stays open instead: the game's keyboard stays blocked and `just_opened()` is true next frame, so your box takes the keyboard back for the next line (close it yourself on an empty Enter with `chat.close()`; Esc closes it as always). A table in `channel`'s place is `opts`. `channel`: `"all"` (everyone in the session, the default) or `"party"` (only the players in Kite's party: they get the line and the bubble, no one else does; when Kite isn't in one it returns false, `"not in a party"`). The overlay's box sends to the party with `/p text`, to everyone with `/s text` or plain text. Only for the player's action: Enter in one of the mod's boxes (`entered`) or a click; one line each. Printable ASCII, at most 70 characters: other text is refused, not changed. |
| `chat.tell(name, text [, opts])` → `ok [, reason]` | A private line to one player in the session, by name (any case), as `chat.say` (the player's action, printable ASCII, 70 characters, the chat closed after it unless `opts.keep_open`) but with no bubble: it comes to them, and to your own log, as a line with `tell = true`. `"no such player"`, `"that's you"`, `"offline"`, `"not a chat line"`, `"no click"`. The overlay's own chat box sends one with `/tell name text` (or `/t`). `chat.say` and `chat.tell` return `"terms"` when the player hasn't accepted the terms of use for chat: the overlay shows them then. |
| `chat.block(name)`, `chat.unblock(name)`, `chat.report(name, why)` → `ok [, reason]` | Block a player, take it back, or report them to the server's staff, by the whole name. Only for the player's action, one each. The server's answer is a line in the chat's log. `why`: printable ASCII, cut to what fits a line. `"no such player"`, `"say why"`, `"offline"`, `"no click"`. |
| `chat.blocked()` | The names of the players blocked on this server: `{ name, ... }`. `chat.log()` leaves their lines out. |
| `chat.channels()` | The channels a line can go to now: `{ "all" }`, with `"party"` while Kite is in a party with other players (empty with no session). |
| `chat.replace()` | This frame, the overlay doesn't draw its chat window. Call it every frame: if the mod stops, the overlay's window is back. |

`on("chat", function(line) ... end)` runs for each new line, with the same fields as `chat.log()`'s lines.

## `hud`: the game's own HUD

| Function | |
|---|---|
| `hud.hide(part)`, `hud.show(part)` | Hide or give back one of the game's parts. |
| `hud.hidden(part)` → `bool` | Whether any mod hides it. |
| `hud.parts()` | The parts' names. |
| `hud.hide_effect(kind [, party_only])`, `hud.show_effect(kind [, party_only])` | Hide or give back one kind of the effects drawn on characters (`"condition_effects"` below hides them all), on everyone, or on the party only with `party_only`. The game draws one effect per character at a time, the first kind on in its order (`hud.effect_kinds`), so a hidden kind gives way to the next one on: Ap Vorma's shields hidden, poison's bubbles show. The character's tint (poison, paralysis, sleep, confusion, charm, curse) follows the effect drawn. The conditions themselves stay on. |
| `hud.effect_hidden(kind [, party_only])` → `bool` | Whether any mod hides that kind (on the party only, with `party_only`). For a stat's name alone, or `"speed"`, it's true only when both kinds are hidden. |
| `hud.effect_kinds()` | The kinds' names, in the game's order: `"paralysis"`, `"sleep"`, `"confusion"`, `"charm"`, `"haste"`, `"slow"`, the stat changes as `stat_changes` names them with `" up"` or `" down"` (`"Physical attack up"`, ... `"Darkness down"`), `"regen_hp"`, `"regen_sp"`, `"poison"`, `"curse"`. A stat's name alone (`"Physical defense"`) means both its raise and its lowering, and `"speed"` both haste and slow. |

| Part | The game's |
|---|---|
| `"party_panels"` | Face, HP and SP panels along the bottom. |
| `"conditions"` | Condition icons on those panels. |
| `"target"` | The target's name and HP panel (the cursor over the target stays). |
| `"minimap"` | The map in the top right corner, with the icons over it. |
| `"damage_numbers"` | Damage numbers and their words (MISS, ...). |
| `"enemy_bars"` | The HP gauges over the enemies on screen, and Protect Break's under them (the pointers to enemies off the screen stay). |
| `"hotbar"` | Gone: the port's own hotbar was retired (a hotbar is a mod's own now). Still accepted; hiding it does nothing. |
| `"level_up"` | The LEVEL UP text over a character who gains a level (the level-up itself, its sound and the stats are unchanged). |
| `"elemental_hit"` | The Elemental Hit popup over an enemy hit on its element (the sparks, the camera shake and the damage stay). |
| `"mail_notice"` | The unread mail alert in town. The sound still plays. See `game.new_mail`. |
| `"pickup_toast"` | The online builds' quick pickup toasts (the "obtained" lines that don't stop the game). Elsewhere there are none, and hiding it does nothing. |
| `"message_window"` | The message window (what characters say, notices, event scenes' lines, a menu's help line): its box, text and cursors. It still runs, so `game.dialog` still has its words and place. |
| `"speech_bubbles"` | The speech bubbles over characters' heads: drawn clear (their places still found), their text not at all. They still come and go, so `game.bubbles` still has them. |
| `"name_entry"` | The new game's registration screen: its windows, grid, face and text. It still runs, so `game.name_entry` has it; while it's hidden the pad and the keyboard are your window's (as with `menu.replace`), and the screen's own typing is off. |
| `"critical_hit"` | The CRITICAL text over a character struck by a critical hit (the sparks, the doubled damage and its number stay). |
| `"condition_effects"` | The effects drawn on characters while a condition or a stat change lasts (Ap Vorma's shields, the sparkles of a raise, poison's bubbles), on everyone. The conditions and stat changes stay on. |
| `"party_condition_effects"` | The same, on the party only. |
| `"condition_glow"` | The tint a condition gives a character (poison's purple, paralysis' and sleep's, charm's, confusion's, curse's), on everyone; the conditions and their effects stay. Hiding one kind with `hud.hide_effect` takes its tint with it (the tint follows the effect drawn). |
| `"npc_names"` | The name plate of a person Kite targets (the target panel, for the people `game.npcs` lists: enemies' and the party's stay, as `"target"` has them) and Monsieur's name tag at the Springs of Myst. |
| `"player_names"` | Online builds: the names over the other players' heads, in Kite's party or not (staff tags too). `game.players` and `game.npcs` (which leaves the party out) have what a mod needs to draw its own. Elsewhere there are none, and hiding it does nothing. |
| `"auto_attack"` | The Auto-attack label in the picture's bottom right corner while auto-attack is on (bright while it swings). `game.auto_attack` has what a mod needs to draw its own. |
| `"loot_roll"` | The online builds' loot roll window (Need, Greed, Pass and the results). The rolls go on: `game.loot` has them and `game.loot_choose` answers. Elsewhere there's no window, and hiding it does nothing. |
| `"map_arrow"` | Kite's arrow on the minimap, on the screen and in `ui.map_image`'s picture. The game turns it by `-game.map.kite.facing`: at 0 it points up in fields and dungeons, down in towns. |

A part stays hidden only while a mod that hid it still draws: if an error stops that mod's frame
handlers, or it has no `frame` handler at all, the game's part comes back. The Mods window lists
what each mod hides. Call `hide`/`show` at load, or every frame to follow a setting.

## `settings`: saved options

`settings` is an ordinary table that the runtime saves for the mod in
`ui-settings/<mod>.json`, beside the game. It's loaded before the mod's files run, and written
when it changes (checked every two seconds, and at a reload or exit). Only plain values are kept:
numbers, strings, booleans, and tables of them. Functions and other values are skipped.

- `settings.default{ key = value, ... }` sets the keys that are missing. The player's saved
  choices win; new options get their defaults.
- `on("settings", fn)`: the Mods window gets a **Settings** button for the mod. The button opens a
  window that the runtime makes and ends (titled "<mod> settings"); `fn` draws its contents each
  frame while it's open. Don't call `begin_window`/`end_window` for it.
  `ui.end_window()` there is an error.

```lua
settings.default{ scale = 1.0, show_target = true, numbers = 1 }

on("settings", function()
  local c, v = ui.checkbox("The target's frame", settings.show_target)
  if c then settings.show_target = v end
  _, settings.scale = ui.slider("Size", settings.scale, 0.5, 2.0, "%.2f")
  _, settings.numbers = ui.combo("Numbers", settings.numbers, { "63 / 80", "79%" })
end)
```

## `savedata`: kept with the save

`savedata` is a table the runtime keeps for the mod **with the loaded save**, not beside the game:
in a separate file next to the save on the memory card (`dhmodNN`, beside `dhdataNN`), written
when the game saves (by hand or the autosave) and read when that save loads. So it goes with the
save: another save has its own, a renamed character keeps theirs, and what changed since the last
save is gone if the player quits without saving, as with everything else in the save. Use it for
what belongs to the character, such as a hotbar's slots; use `settings` for the player's options.

- It's `{}` until a save loads (at the title, or a new game until its first save), then that save's.
  `on("save_loaded", fn)` runs when one has (a mod loaded after that has it already).
- The same plain values as `settings`: numbers, strings, booleans and tables of them. Changes are
  handed over a few times a second. At most 16 KB a mod (more isn't kept, and the log says so).
- A folder and its matching ZIP reuse the same saved data. If both are loaded or the save already
  has separate entries, each keeps its own. Removing a mod leaves its saved data intact.
- A character an MMO server keeps is saved there, and the server keeps only the game's save. Its
  `savedata` is kept on the player's device instead, per server and character slot
  (`ui-settings/characters/<server>_<port>_slot<N>.json` beside the game; in the browser, with the
  saves), written within seconds of a change and loaded with the character (`on("save_loaded")`
  runs). The first time, the memory card save's goes on as the character's. Another device starts
  without it.
- Tables are kept as JSON. A list (keys 1 to n, no gaps) stays a list. Any other table is kept by
  key, and a key that was a whole number (`slots[4]`) comes back a number, so `slots[4]` still
  finds it after a load. A string key made of digits (`slots["4"]`) comes back a number as well.

```lua
-- A hotbar of five slots: what's on them is the character's, the keys are the player's
for i = 1, 5 do input.bind("slot" .. i, "Slot " .. i, tostring(i)) end

local function slots()
  savedata.slots = savedata.slots or {}
  return savedata.slots
end

on("hotkey", function(id)
  local s = slots()[tonumber(id:match("%d+"))]
  if s and s.kind == "skill" then input.use_skill(s.id)
  elseif s then input.use_item(s.category, s.id) end
end)
```

## Layouts: where the player puts windows

Press **Ctrl+F6** or choose **Move windows** in Mods to arrange the HUD, including click-through windows.
In the native game, hold the left stick click and press the top face button while the stick click is free.
Use the shoulders to select a window, the left stick or D-pad to move it, and the triggers to scale it.
The top face button resets one window. Start or Cancel finishes editing.

- **Dragging:** outside layout mode too, a window that takes the mouse (not `no_inputs` or
  `no_move`) can be dragged by a part without widgets; its place is kept as in layout mode.
- **Where it's kept:** with the mod's settings, by window title. The place is kept as fractions of
  the game window, and the size relative to the UI scale.
- Fixed windows take their size from the mod. If a saved position no longer fits, an `always` position
  takes over until the saved placement fits again.
- **On the screen:** a window past the game window's edge is moved back in, and one larger than the
  game window is shrunk to it.
- **Auto-sized windows:** an `auto_resize` window keeps sizing itself; only its place is the
  player's. To let the player size one anyway, use `ui.layout_scale(title)`: the mouse wheel over
  a window in layout mode changes its scale (shown beside its name), and the mod multiplies its
  sizes by it.
- **Resetting:** "Reset layout" (per mod, in the Mods window) or "Reset all" (layout mode's panel)
  gives the mod its own placement back. A mod can forget one window's place itself with
  `ui.clear_layout(title)`, from a setting the player just changed (an "exact position" option,
  say); it does nothing in layout mode.
- **Empty frames:** use `ui.layout_mode()` to draw something in a frame that's empty now (no target
  yet), so the player can still find it and move it:

```lua
if game.target or ui.layout_mode() then
  if ui.begin_window("Target", opts) then
    if game.target then draw_target(game.target) else ui.text_disabled("Target") end
  end
  ui.end_window()
end
```

Give windows stable titles: a changing title is a different window, with a new layout entry.

## `input`: pressing buttons

**The rule:** a mod acts only for the player.
- `input.press` works only in a call where the player acted on that mod: clicked one of its widgets
  (`button`, `small_button`, `invisible_button`, `selectable`, `menu_item` or `is_item_clicked`
  returning true), pressed Enter in one of its text boxes, dropped something on it, or pressed one
  of its hotkeys.
- Each action allows one press.
- Nothing is pressed in layout mode, or without a scene.

So a mod can be a skill bar or a clickable frame, but it can't play the game by itself.

| Function | |
|---|---|
| `input.press(name [, name...])` → `bool` | Presses those buttons together for the next two game frames (a tap). Returns false (and does nothing) when the mod may not act now. |
| `input.allowed()` → `bool` | Whether `press` would act now. |
| `input.targeting()` → `bool, bool, bool` | Whether D-pad targeting is enabled, bumper targeting is enabled, and Cancel can release a selection. Check that the function exists on older builds and the web. |
| `input.target(key)` → `bool` | Kite's target becomes the character with that `key` (a party member, an enemy, the target), held as the game's targeting lock holds one (Tab). The same click rule as `press`. False when it may not act or the key isn't a live character in `game`; true when asked, though the game may still refuse (out of range, a menu open), and `game.target` shows the result. False for Kite himself. The keyboard's Tab, Shift+Tab and Esc use the same lock. |
| `input.auto_attack(on)` → `bool` | Turns auto-attack on (`true`) or off, whatever Aura Settings' Auto-attack row says (the row only gates the player's key and holding the attack button). The same click rule as `press`. False when it may not act; true when asked, though the game may still refuse (out of a field: it says so in the chat window), and `game.auto_attack` shows the result. While it's on it presses Action as the player would; online these are ordinary attacks. |
| `input.hover_target(key)` | Mouse-over casting: call it each frame a character's frame is under the mouse. A skill or item the player then uses (`input.use_skill`/`use_item` without a key, from a hotkey) goes to that character when it may (a party skill to a member, Data Drain to a drainable enemy, an enemy's skill in reach), else to the usual target; the current target stays. No click needed; it lapses a tenth of a second after the last call. It only matters with `use_skill` and `use_item`. |
| `input.use_skill(id [, key])` → `bool` | Kite uses that skill now, as the skill menu would but without one (the game's own skill request): on the character with `key` when it may go there, else the usual target (Kite's target or the nearest in reach; for a skill cast on the party, Kite or the member chosen with Ctrl+F1-F3). The player's click or a hotkey's press, once (targeting and using count as one action). False when it may not act, or Kite can't use it now (`game.actions` doesn't list it usable). |
| `input.use_item(category, id [, key])` → `bool` | The same for an item Kite carries (the item menu's use). A tool goes through the item menu's own use, as `menu.act("use_item")` (so only when the Personal menu could open: out of battle, no menu open); if the game refuses it after all ("no treasure near"), a short notice over the picture says why. |
| `input.button(action)` → `string` or nil | The pad button the player gave an action (`"map"` gives `"select"`), or nil without a scene. |
| `input.bindings(name)` → `{ keys, mouse, wheel, pad }` or nil | What the controls put on a pad button, or on a game action's button (`"ok"`: nil while there's no scene), as they are now (changes in the Controller window too). Each a list of names: `keys` as SDL names them (`"F"`, `"Return"`, `"PageDown"`), `mouse` (`"left"`, `"middle"`, `"right"`, `"x1"`, `"x2"`), `wheel` (`"up"`, `"down"`), `pad` (SDL's gamepad names: `"a"`, `"leftshoulder"`, `"righttrigger"`, `"leftx-"`). |
| `input.last_device()` → `device, pad_type, cursor, source, keys` | Last input device (`"keyboard"`, `"mouse"` or `"pad"`, initially nil) and chosen gamepad family (`"xbox"`, `"playstation"`, `"nintendo"`, `"other"` or nil). With keyboard navigation, mouse motion alone leaves the device unchanged. The controller pointer reports `"mouse"` with `cursor` true and source `"stick"` or `"trackpad"`. `keys` tracks the last keyboard or pad independently of pointer input. |
| `input.buttons()`, `input.actions()` | The names below. |

**Names:**
- **Pad buttons:** `cross`, `circle`, `square`, `triangle`, `l1`, `r1`, `l2`, `r2`, `l3`, `r3`,
  `start`, `select`, `up`, `down`, `left`, `right`.
- **Game actions:** these press the button the player assigned in the game's options, so prefer
  them: `action`, `personal`, `chat`, `option`, `map`, `ok`, `cancel`, `cam_in`, `cam_out`,
  `cam_reset`, `cam_mode`.

```lua
if ui.button("Map") then input.press("map") end
if ui.is_item_hovered() then ui.tooltip("Presses " .. (input.button("map") or "?")) end
```

The window holding such buttons must take the mouse, so leave out `no_inputs`. Clicks on it don't
reach the game.

### Controller chords and live panels

In `on("frame")`, call `input.bind_pad(id, modifier, button)` each frame the binding applies.
Use `l2`, `r2`, `l2+r2`, `r2+l2`, `l1`, `r1`, `l1+r1` or `r1+l1` with a different button from `cross`, `circle`, `square`, `triangle`,
`left`, `right`, `up`, `down`, `l1`, `r1`, `select` or `start`. Pressing that button with the modifier down
fires `on("hotkey")` once and allows one action. `input.pad_held(button)` reports the controller
state for highlighting. On-screen pad buttons also support chords and use PlayStation prompts.
Browsers report standard gamepads as `other`.

With `l1`, `r1` or both held, the button can also be `l2` or `r2`. An Aura without the `l1+r1` pairs
raises an error for them: check with `pcall(input.pad_held, "l1+r1")`.

`l1` and `r1` work as the triggers do in what follows. Both triggers take priority over single triggers. Bind both orders for the same button to distinguish
which trigger came first. A lone `l2+r2` binding accepts either order. Simultaneous presses start on
the left. `input.pad_held("r2+l2")` and `input.pad_held("l2+r2")` always check order. Releasing
one trigger makes the other the new first trigger. The HUD editor suspends chords and held states.

Use `input.bind_pad(id, trigger, button, double_id [, ms])` to give the second press
of a trigger a different action. Tap, release, then hold the same trigger and press
the button. For ordered chords, double-tap the first trigger. Check the active set
with `input.pad_held(trigger, true)`. The interval between presses defaults to 200 ms
(50–1000). Use the same interval for every binding on a trigger. A single unused tap
waits for the interval to end. A chord consumes the tap.

An unused modifier sends a tap on release. With bumper targeting enabled, `l1` and `r1`
cycle enemies. In live panels and focused replacement menus, they switch
tabs instead (`ui.category_step`). Bind `input.bind_pad(id, button)` with
a single shoulder, trigger, `l3` or `r3` to handle its tap instead. A bound button loses its native hold action.

Call `input.navigate()` each frame a live panel is open. The D-pad, arrows, OK, Enter and
Space operate its widgets. Modified shortcuts such as Shift+Space still fire their hotkeys.
The left stick still controls movement. WASD does too unless the panel uses `ui.keyboard_navigation(true)`. The right stick controls the camera unless a focused panel has scrollable details. Cancel, controller Back, Escape and Backspace send the panel's mod a `nav_cancel` hotkey. Chords and live
navigation yield to native menus, cutscenes, dialogue, text entry and controller settings.
In a replaced menu, call `input.navigate()` to handle Cancel with `nav_cancel` while a confirmation
or slot picker is open. Otherwise Cancel closes the game menu. A focused replacement can use
`input.bind_pad` alongside `input.navigate()` to capture a chord before ordinary navigation.

```lua
local panel, focus = false, false
on("hotkey", function(id)
  if id == "panel" then panel, focus = true, true end
  if id == "nav_cancel" then panel = false end
end)
on("frame", function()
  input.bind_pad("panel", "r2", "start")
  if not panel then return end
  input.navigate()
  if ui.begin_window("Actions", { focus = focus }) then
    if ui.button("Close") then panel = false end
  end
  ui.end_window()
  focus = false
end)
```

### Hotkeys

A mod can register keys the player presses for it: its own menus, windows, a meter's reset.

| Function | |
|---|---|
| `input.bind(id, name, default_key)` → `key` or `nil, why` | Registers a hotkey (at load is best). `name` is what the Mods window shows; `default_key` is a key name as SDL names it, with `Ctrl+`, `Shift+`, `Alt+` before it if wanted: `"P"`, `"F7"`, `"Ctrl+Shift+K"`, `"Keypad 1"` (an unknown name is an error). Returns the key it got, or nil and why not (`"P is the game's Cross"`). Calling it again with the same id updates the name and default. At most 64 per mod. |
| `input.hotkey(id)` → `string` | The key it's on now, `""` when none. |
| `input.set_hotkey(id, key)` → `ok [, why]` | Puts one of the mod's hotkeys on `key`, as the Mods window's rebinding does. `key` is a key name as `input.bind` takes it, `""` for none, or nil for the mod's default. The choice is kept in `ui-settings/hotkeys.txt`. Returns true, or false and why: what already has the key (`"F2 is the overlay's"`), `"no such hotkey"`, or `"no click"` (it works only on the player's action). |
| `input.capture_key()` → `key` / `nil` | For a "press the new key" button: the call after the player's click starts it (`nil`), later calls give `nil` while it waits, then, once a key is pressed, its name with `Ctrl+`/`Shift+`/`Alt+` (`"Ctrl+J"`), `""` for Backspace or Delete (none), `false` for Esc (cancelled). That key doesn't reach the game or fire hotkeys, and the call that gives it counts as the player's action (an `input.set_hotkey` in it is taken). `nil, "no click"` without a click; `nil, "busy"` while another mod or the Mods window waits for a key. |

`on("hotkey", function(id) ... end)` runs when the player presses one (not while a text box has the
keyboard or in layout mode, not on a key's repeat, and with exactly its modifiers). That call is the
player's action: an `input.press`, `menu.act` or `chat.open` in it counts as a click's.

- **A key that's taken stays unbound:** one the game's controls use (the Controller window), the
  overlay's own (`` ` ``, Tab, T, F2, F4, F6, F7, F8, Ctrl+F1-F3, Ctrl+F5, Ctrl+F6, Alt+Enter, Esc,
  Backspace and Delete, and R while Aura Settings' Auto-attack is on),
  or another mod's hotkey. The Mods window shows it with what has the key.
- **The player rebinds them** in the Mods window, under the mod: click the key, press another
  (Backspace for none, Esc to cancel), or Default for the mod's. Their choice is kept in
  `ui-settings/hotkeys.txt`, whatever the mod's default says later.

```lua
input.bind("personal", "SmurfUI Personal menu", "P")
on("hotkey", function(id)
  if id == "personal" then show_personal = not show_personal end
end)
```

## Online

- UI mods work in online sessions.
- A mod's `ui/` folder is the player's own: it never makes players' setups differ, so others in a
  session don't need your UI mods.
- What `game` shows is your own game's view of the session.
- `input.press` is the same as you pressing the button.

## Testing and debugging

| | |
|---|---|
| Ctrl+F5 / "Load again" | Loads every UI mod's scripts again (their settings saved first). |
| Ctrl+F6 / "Move windows" | Layout mode. |
| The Mods window | Each UI mod: its files, running or stopped, its last error, the HUD parts it hides, **Settings** and **Reset layout**. |
| `log(...)` | Lines go to `imoq.log` beside the game, as `[ui:<mod>] ...`. |
| `IMOQ_UI_MOD=dir[;dir]` | Loads mod folders from anywhere. |
| `IMOQ_UI_BUDGET=N` | A frame call's instruction budget (2000000). |
| `IMOQ_UI_MEMORY=MB` | A mod's memory cap (32). |
| `imoq --ui-mods-selftest` | The runtime's own checks; their results go to `imoq.log`. |
| `IMOQ_INPUT="frame:uiclick=x/y"` | Automated runs: a click of the window's mouse at a point of the picture (fractions), for mods' widgets. |

## Errors you may see

| Message | Meaning |
|---|---|
| `draw inside ui.begin_window ... ui.end_window` | An item drawn outside a window. |
| `end_window, but the newest thing open is a table (begin_table)` | Ends out of order. Close the newest first. |
| `..., but nothing is open` | An end with no begin. In a settings handler, the window is the runtime's. |
| `an empty label (give it one, or "##name" for none shown)` | A widget with `""` as its label. |
| `no event "x" (frame, load, battle, ...)` | `on` with an unknown event. |
| `no HUD part "x" (party_panels, ...)` | `hud.hide` with an unknown part. |
| `no button or action "x"` | `input.press` with an unknown name. |
| `no style colour "x"` | An unknown colour name for `push_style_color`. |
| `"x": when is always, first, once or appearing` | A bad `when` for `set_next_window_pos`/`_size`. |
| `took too long (its call ran out of instructions)` | A call ran too long: a loop without end, or too much work in a frame. |
| `not enough memory` | The mod passed its memory cap. |
