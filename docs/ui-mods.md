# UI mods

The API reference for mod authors is [ui-mods-api.md](ui-mods-api.md); this page is the design
and its milestones. Its own reference sections are as each milestone left them, and miss what came
later (`menu`, `dialog`, `savedata`, hotkeys, most HUD parts).

Client-side mods that add to, change or replace the game's interface with Dear ImGui parts, written
in Lua. The end goal: a mod can be a whole custom HUD, in the spirit of FFXIV's DelvUI. That means
unit frames for Kite, his party and his target, cast and skill bars, and a party list, each movable,
resizable and configured in the mod's own settings window. The game's own panels are hidden where
the mod replaces them.

Branch: `modern-ui-mods`, from `main` (then named `modern`), merged back and up the usual chain.

## Principles

- **Presentation, and the player's own actions.** A UI mod shows things and reads the game. It
  doesn't change the game's state, its saves or what's sent online by itself. What it does is
  what the player could do in the same place: pad presses (`input.press`), and, since issue #2
  (section 13), what the game's open menu does on confirm (`menu.act`: use, equip, discard, buy,
  sell). Both only on the player's click of the mod's widget, one action a click; `menu.act` only
  while that menu is open, run by the game's own menu code on its thread, with its checks. There is
  no way to set a value. So, as looks-only mods already can (docs/online.md), UI mods can differ
  between players in an online session.
- **What the player could know.** The API gives what the game shows or what Kite's game holds
  about itself, its party and what's on screen, not hidden data (other players' items, unseen
  enemies' stats). Where a stat the game never shows is useful (an enemy's exact HP), it's a
  deliberate, listed choice.
- **Sandboxed, as the server's scripts are** (docs/server-scripting.md):
  - Lua 5.5 without `io`, `os`, `debug`, `package` or binary chunks;
  - an instruction budget per call and a memory cap per mod;
  - an error disables that mod's callback, with a line in the log and a notice in the overlay,
    never a crash.
- **Off the game's thread.** Mods run where the overlay draws (the host's thread). They read a
  snapshot of the game's state, copied once per game frame, so the game is never stopped or raced.
- **Both renderers.** Everything draws through the overlay's ImGui, which the GPU renderer and the
  Vulkan renderer (PR #1) both present.

## Where mods live

In the existing mods system (`mods/`, `load_order.txt`, the Mods window): a mod folder or zip with a
`ui/` folder holding `*.lua` files, plus the mod's own images (`ui/*.png`). One Lua state per mod,
loaded in load order. A mod's settings are saved by the runtime as JSON beside the game
(`ui-settings/<mod>.json`), not inside the mod. A reload key (and a button in the Mods window)
loads them again.

## The API (first sketch)

**Events:**
- `on("frame", fn(dt))`: each presented frame, where the mod draws.
- `on("load", fn())`.
- `on("battle", fn(started))`.
- `on("area", fn(place))`.
- `on("settings", fn())`: the mod's settings window is open; draw its contents.

**Reading the game** (read-only tables, refreshed each game frame):
- `game.player`: name, class, level, HP/SP and their maximums, conditions (buffs, debuffs, each
  with time left where the game has it), position, facing.
- `game.party[1..2]`: the same for the party members.
- `game.target`: what Kite targets: an enemy, NPC or object, its name, HP as the game shows it, and
  its distance.
- `game.enemies`: those the game has on screen in a battle.
- `game.battle`: whether in battle, the battle's state, the selected command.
- `game.place`: town, field or dungeon, floor and room, and the time.
- `game.skills`, `game.items`: Kite's lists, as the menus show them.
- `game.screen`: the picture's rectangle in the window, and the UI scale, so a mod can anchor to the
  picture or to the window.

**Drawing:** ImGui, bound closely so ImGui's own documentation applies:
- windows (`ui.begin_window`, flags for no title, no background, click-through);
- text, buttons, sliders, checkboxes, colour pickers, combos, tables, progress bars, tooltips;
- a draw list for free shapes (rects, rounded rects, circles, lines, polygons, text);
- `ui.image(name, ...)`, where `name` is one of the mod's PNGs or a game picture by name (item and
  skill icons, portraits);
- fonts and sizes from the overlay's font set, scaled with the UI scale.

**Replacing the game's UI:** `hud.hide(part)` and `hud.show(part)` for the game's own panels:
- `"party_panels"`: the face, HP and SP panels (`ccMenuCtrl::FacePanelDisp`);
- `"conditions"`;
- `"minimap"` (world.cpp, dungeon.cpp; `port/game/hud_scale.cpp` already places it);
- `"battle_commands"`;
- `"damage_numbers"`;
- `"message_window"` (only to restyle it; its text still has to reach the player).

Each is a hook where the game draws that part. A part is hidden only while a mod that asked for it
is on, and the overlay lists which mod hid what.

**Settings:** `settings` is a table the runtime saves and loads for the mod. A mod declares its
defaults, and the overlay's Mods window gets a Settings button that opens the mod's settings
window.

**Later (not presentation-only, needs care):** acting on the game the way the pad does, e.g.
clicking a party frame to target that member, or a skill bar that sends the same input as choosing
the skill. That would go through the input layer (`PC_PadPress`-style), never by writing game
state.

```lua
-- mods/simple-hud/ui/hud.lua: Kite's HP and SP as two bars, the game's panels hidden
hud.hide("party_panels")
settings.default{ x = 40, y = 600, width = 260 }

on("frame", function()
  local p = game.player
  ui.set_next_window_pos(settings.x, settings.y, "first")
  if ui.begin_window("Kite", { no_title = true, no_background = true, auto_resize = true }) then
    ui.text(p.name .. "  Lv " .. p.level)
    ui.progress(p.hp / p.hp_max, settings.width, 14, string.format("%d / %d", p.hp, p.hp_max), 0xff40c060)
    ui.progress(p.sp / p.sp_max, settings.width, 10, nil, 0xffc08030)
  end
  ui.end_window()
end)
```

## Milestones

1. **Lua host on the client.** *Built* (`port/host/ui_mods.cpp`):
   - `IMOQ_UI_MOD=dir[;dir]` loads mod folders besides the mods folder's, for trying a mod;
   - `IMOQ_UI_BUDGET` sets a frame call's instructions (2 million);
   - `IMOQ_UI_MEMORY` sets a mod's MB (32);
   - `--ui-mods-selftest` runs the checks (18 then, 61 with milestone 7); their result is in
     `imoq.log`.
   
   The plan for it:
   - Lua (`third_party/lua`, as on the server) with the server's sandbox: budget, memory cap,
     errors.
   - `ui/*.lua` loaded from the mods that are on, one state each.
   - `on("frame")` run inside the overlay's frame; a minimal `ui` (window, text, button).
   - Reload; errors shown in the overlay.
   - A self-test, as the server's has.
2. **The ImGui binding.** *Built* (`port/host/ui_mods_imgui.cpp`); the reference is below. Game
   images (item and skill icons, portraits) come with the game snapshot (milestone 3), as they need
   the game's textures.
3. **The game snapshot.** *Built*:
   - `port/ps2/ui_state.h` is the struct;
   - `port/game/ui_state.cpp` is the game's side, through the `ui_state` hook;
   - `port/host/ui_mods_game.cpp` builds the table;
   - the game images are in `ui_mods_imgui.cpp`.
   
   The reference is below. The plan for it:
   - the game thread fills a plain struct each game frame (player, party, target, battle, place,
     screen), copied under a lock;
   - the runtime turns it into the read-only `game` table.
4. **Hiding the game's parts.** *Built*: `port/include/pc_hud.h`; hooks in `menu.cpp`,
   `gamectrl.cpp`, `syslayer.cpp`, `sprite.cpp` and `port/game/hud_scale.cpp`. The reference is below.
   The battle banner, the battle commands and restyling the message window are left for later.
5. **Settings and layouts.** *Built* (`port/host/ui_mods_settings.cpp`); the reference is below.
   The plan for it: the saved table, defaults, the Settings button, moving and resizing a mod's
   windows with the mouse and keeping where they were put.
6. **A sample HUD mod.** *Built*: `examples/ui-mods/unit-frames` (see below). The plan for it: unit
   frames for Kite, the party and the target, a party list, conditions with timers, an enemy list
   in battle. It doubles as the test of the API.
7. **Acting through the input layer.** *Built* (`port/host/ui_mods_input.cpp`); the reference is
   below. Sharing a UI mod with an online session is left to the online branch: UI mods change
   nothing others see, so they're the player's own, like the overlay.

## Open questions

- **Online.** Settled: UI mods work in online sessions, as looks-only mods do.
- **Hidden information.** Settled for HP and level: a character has its exact HP and its level.
- **The Vulkan PR (#1).** Merged: the overlay draws with Vulkan (or SDL's renderer), ImGui 1.93.
  Mods' images are Vulkan textures there, each taking one of the ImGui backend's 128 descriptor
  sets, so a mod with very many images can run out.

## The `ui` reference (milestone 2)

The names follow Dear ImGui's, in snake_case, so ImGui's own documentation explains each.

**Conventions:**
- Colours are `0xAARRGGBB` numbers or `{ r, g, b [, a] }` tables of 0–1; `ui.rgba(r, g, b [, a])`
  makes one from 0–255 values.
- Positions and sizes are window pixels.
- Widgets that change a value return `changed, value`.
- Every `begin_*` or `push_*` needs its `end_*` or `pop_*`. Those that return whether they opened
  (`begin_table`, `tree_node`, `begin_tooltip`) need theirs only when they did. An end or pop that
  doesn't match the newest thing open is an error. Anything a call leaves open is closed after it.

**Windows:**
- `begin_window(title [, opts])` and `end_window()`. Options: `no_title`, `no_background`,
  `auto_resize`, `no_move`, `no_resize`, `no_scrollbar`, `no_inputs` (clicks go through to the
  game), `no_collapse`, `no_saved`.
- `set_next_window_pos(x, y [, when, pivot_x, pivot_y])`, `set_next_window_size(w, h [, when])` and
  `set_next_window_bg_alpha(a)`. `when` is `"always"`, `"first"`, `"once"` or `"appearing"`.
- `window_pos()`, `window_size()`, `is_window_hovered()`, `set_window_font_scale(s)`.
- `begin_child(id, w, h [, border])` and `end_child()`; `begin_group()` and `end_group()`.
- Call `follow_end()` before `end_child()` to follow new lines at the bottom, or `follow_end(true)` to jump there.

**Text:**
- `text(...)`, `text_colored(color, ...)`, `text_disabled(...)`, `text_wrapped(...)`,
  `bullet_text(...)`.
- `text_size(text)`.
- `push_text_wrap([x])` and `pop_text_wrap()`.

**Widgets:**
- `button(label [, w, h])`, `small_button(label)`, `invisible_button(id, w, h)`.
- `checkbox(label, v)`, `radio_button(label, active)`, `selectable(label [, selected])`.
- `slider(label, v, min, max [, fmt])`, `slider_int(...)`, `drag(label, v [, speed, min, max, fmt])`.
- `input_text(label, text [, max])`, `color_edit(label, color [, no_alpha])`,
  `combo(label, index, items)`.
- `progress(fraction [, w, h, overlay, fill, background])`.
- `collapsing_header(label [, open])`, `tree_node(label)` and `tree_pop()`.
- `tooltip(...)`, and `begin_tooltip()` with `end_tooltip()`.

**Tables:**
- `begin_table(id, columns [, opts])` and `end_table()`. Options: `borders`, `row_bg`, `resizable`,
  `sizing_fixed`.
- `table_setup_column(label [, width])`, `table_headers_row()`, `table_next_row()`,
  `table_next_column()`.

**Layout:**
- `same_line([offset, spacing])`, `separator()`, `new_line()`, `spacing()`, `dummy(w, h)`,
  `indent([w])`, `unindent([w])`.
- `set_next_item_width(w)`, `push_item_width(w)` and `pop_item_width()`.
- `cursor_pos()`, `set_cursor_pos(x, y)`, `cursor_screen_pos()`, `content_region_avail()`.

**Style:**
- `push_style_color(name, color)` and `pop_style_color([n])`. Names are ImGui's colours: `text`,
  `window_bg`, `button`, `frame_bg`, `plot_histogram`, and so on.
- `push_style_var(name, v)` or `push_style_var(name, x, y)`, and `pop_style_var([n])`. Names:
  `alpha`, `window_padding`, `window_rounding`, `frame_padding`, `frame_rounding`, `item_spacing`,
  and the rest of ImGui's.
- `push_id(x)` and `pop_id()`.

**State:**
- `scale()` (the overlay's UI scale), `font_size()`, `display_size()`, `mouse_pos()`.
- `is_item_hovered()`, `is_item_clicked([button])`.
- `time()`, `delta_time()`.

**Images:** the mod's own PNGs, anywhere under `ui/`, named from there (`"icons/hp.png"`):
`image(name [, w, h, tint])` and `image_size(name)`.

**Draw lists:** `ui.draw_list("window" | "foreground" | "background")` returns a list with these
methods:
- `:rect(x1, y1, x2, y2, color [, rounding, thickness])`,
  `:rect_filled(x1, y1, x2, y2, color [, rounding])`,
  `:rect_gradient(x1, y1, x2, y2, tl, tr, br, bl)`;
- `:line(x1, y1, x2, y2, color [, thickness])`;
- `:circle(x, y, r, color [, thickness, segments])`, `:circle_filled(x, y, r, color [, segments])`;
- `:triangle_filled(x1, y1, x2, y2, x3, y3, color)`;
- `:poly({ x1, y1, ... }, color [, closed, thickness])`, `:poly_filled({ ... }, color)`;
- `:text(x, y, color, text [, size])`;
- `:image(name, x1, y1, x2, y2 [, tint])`.

"background" draws under every window but over the game's picture.

## The `game` reference (milestone 3)

The game fills a snapshot at each of its frames while UI mods draw (between its frames, on its
own thread). Each frame, each mod gets a fresh copy as the global `game`. A mod can change its
copy; that changes nothing for the game or for other mods.

- `game.valid`: a scene is running. The other fields are there only then (except `screen`).
- `game.screen`: `x, y, w, h`, the game's picture in the window's pixels (where `ui` draws), and
  `scale`, the overlay's UI scale.
- `game.player`: Kite, the same table as `game.party[1]`.
- `game.party[1..3]`: the members there. Each character has:
  - `name`, `id`, `type`, `level`;
  - `job`, 0–5, and `job_name` (Twin Blade, Blademaster, Heavy Blade, Heavy Axeman, Long Arm,
    Wavemaster), for the party;
  - `hp`, `hp_max`, `sp`, `sp_max`, and `gold` (Kite);
  - `pos` (`{x, y, z}`; z is up), `facing` (radians on the ground plane), `distance` (from Kite);
  - `conditions`, the ones on, each with its time left as the game counts it: `poison`,
    `paralysis`, `sleep`, `confusion`, `charm`, `curse`, `speed`, `regen_hp`, `regen_sp`,
    `drain_hp`, `drain_sp`, `invincible`, `critical`, `dying`, `hold`, `dead` (`drain_hp` to
    `dying` come from gear and last while it is worn: their number is a chance in percent, not a
    time; `hold` and `dead` are states);
  - `speed_value`, `targeted`, `dead`.
- `game.target`: Kite's target, a character, or nil. Exact HP, as agreed for hidden numbers.
- `game.enemies`: the enemies the game has near Kite, as characters.
- `game.items`: Kite's items, each `{ name, category, id, count }`.
- `game.place`: `kind` ("town", "field", "dungeon", "none"), `area`, `server`, `town`, `field`,
  `dungeon`, `floor`, `block`, `level`.
- `game.battle.active`, `game.paused`, `game.frames`.

**Events:**
- `on("area", fn(place))`: when a scene starts and when the place changes.
- `on("battle", fn(started))`: when a battle starts and ends.

**Game images:**
- `ui.game_image(file, texture [, w, h, tint, u0, v0, u1, v1])`, `ui.game_image_size(file, texture)`
  and the draw lists' `:game_image(file, texture, x1, y1, x2, y2 [, tint, u0, v0, u1, v1])`.
- They draw a texture from the game's CCS files with its own palette, the right way up. For
  example `("menu/XWIN_F00.CCS", "TEX_xwin_f00")` is Kite's menu portrait; its face fills u 0–0.68,
  v 0–0.75.
- `ui.image` and the draw lists' `:image` take the same optional texture coordinates.

## The `hud` reference (milestone 4)

- `hud.hide(part)` and `hud.show(part)`. A part stays hidden only while a mod that hid it still
  draws, so if an error stops that mod's frame handlers, the game's part comes back.
- `hud.hidden(part)`: whether any mod hides it.
- `hud.parts()`: the parts' names.

The parts:
- `"party_panels"`: the face, HP and SP panels;
- `"conditions"`: their condition icons;
- `"target"`: the target's name and HP panel (the cursor over the target stays);
- `"minimap"`: the map in the top right corner, with the icons over it;
- `"damage_numbers"`: damage numbers and their words (MISS, ...).

The Mods window lists what each mod hides.

## Settings and layouts (milestone 5)

**Settings:**
- `settings` is a global table, loaded from `ui-settings/<mod>.json` beside the game when the mod
  loads.
- It's written back when it changes: looked at every two seconds, and at a reload or exit. Only
  plain values are kept: numbers, strings, booleans, and tables of them. Functions and the like are
  skipped.
- `settings.default{ key = value, ... }` sets the keys that are missing, so a player's choices win
  over the mod's defaults.
- `on("settings", fn)`: the mod has a settings window. The Mods window shows a Settings button for
  it, which opens a window the runtime makes (titled "<mod> settings"). `fn` draws its contents each
  frame while it's open, e.g. `_, settings.scale = ui.slider("Scale", settings.scale, 0.5, 2)`.
  The window is the runtime's, so `ui.end_window()` can't end it.

**Layouts:**
- Layout mode (Ctrl+F6, or "Move windows" in the Mods window) makes every mod window movable and
  resizable, even one made click-through, and outlines each with its name.
- Where the player puts a window is kept with the mod's settings (`"__layout"`, by window title):
  its place as fractions of the game window, its size over the UI scale.
- Outside layout mode the player's place wins over the mod's `ui.set_next_window_pos` and `_size`.
  In layout mode those calls are ignored, apart from the first frame. An `auto_resize` window keeps
  sizing itself; only its place is the player's.
- `ui.layout_mode()` tells a mod that layout mode is on, so it can draw a frame that's empty now (no
  target) as a placeholder that can still be moved. Windows lose `no_background` while it's on.
- "Reset layout" (per mod, in the Mods window) or "Reset all" (layout mode's panel) forgets the
  player's places, so the mod places its windows again.

## The sample: unit-frames (milestone 6)

`examples/ui-mods/unit-frames` is a DelvUI-style HUD made only with the API above. To try it, copy the
folder into the mods folder and turn it on in the Mods window, or point `IMOQ_UI_MOD` at it.

- **Kite's frame** and **the target's frame**, side by side under the middle of the picture: name,
  level, class (Kite) or distance (target), a wide HP bar coloured by what's left, SP (Kite), and
  conditions.
- **The party list** on the left: each member's class colour, name, level, HP and SP, conditions.
- **The enemy list** on the right: the enemies near Kite by distance (in the game's units), their HP, a marker on the
  target.
- **Conditions** as short coloured tags (PSN, PAR, SLP, ...) with the seconds left under the timed
  ones (the game counts them down once a frame).
- It hides the game's party panels, condition icons and target panel (a setting).
- **An action bar** at the bottom: Personal, Chat, Map and Options, each pressing the button the
  player gave that action (milestone 7).
- **Settings:** which frames are shown, the size and widths, how numbers read (`63 / 80`, `79%`,
  ...), the enemy list only in battle, defeated enemies.

Files: `draw.lua` (bars, text with a shadow, condition tags, colours), `frames.lua` (the windows),
`settings.lua` (`settings.default` and the settings window).

## The showpiece: obsidian

`examples/ui-mods/obsidian` is a whole HUD in the spirit of WoW's interface replacements, and a tour
of the API: unit frames, a minimap from the game's picture, the action bar with drag and drop, a
data bar, bags, windows in place of the game's menus (character, Chaos Gate, shops, storage, trades and
the rest, all on one frame, `ui/05_sheet.lua`), floating combat text, nameplates, a damage meter, toasts, a chat window and a full settings
window. Its icons and interface textures are drawn by its own `tools/make_icons.py` (pure Python)
into one atlas. Its README maps each part to the calls it uses.

## Aero

[Aero](../examples/ui-mods/aero/) uses the game's icons and portraits. Press **P** or **L2 + Start**
for the live Personal panel. Each bank has 32 controller slots. Keyboard and mouse share the first 24. See the
[controls](../examples/ui-mods/aero/README.md#controls) for editing, sorting and text entry.

## Actions: the `input` reference (milestone 7)

A mod can press the pad's buttons the way the player would (through `PC_PadPress`, as the game's
own mouse support does). It never writes the game's state.

**The rule:** a mod acts only for the player.
- `input.press` works only in a call where the player acted on that mod: clicked one of its widgets
  (`ui.button`, `small_button`, `invisible_button`, `selectable`, `menu_item`, or `is_item_clicked`
  returning true), pressed Enter in one of its text boxes, dropped something on it, or pressed one
  of its hotkeys.
- Each action allows one press.
- Nothing is pressed in layout mode, or without a scene.

So a mod can make a skill bar or a clickable frame, but it can't play by itself.

**Functions:**
- `input.press(name [, name...])` presses those buttons together for the next two game frames (a
  tap). It returns true when it pressed, false when the mod may not act now. Each name is one of:
  - a pad button: `cross`, `circle`, `square`, `triangle`, `l1`, `r1`, `l2`, `r2`, `l3`, `r3`,
    `start`, `select`, `up`, `down`, `left`, `right`;
  - a game action, which presses the button the player gave it in the game's options: `action`,
    `personal`, `chat`, `option`, `map`, `ok`, `cancel`, `cam_in`, `cam_out`, `cam_reset`,
    `cam_mode`.
- `input.allowed()`: whether `input.press` would act now.
- `input.button(action)`: the pad button the player gave an action (`"map"` gives `"select"`), or
  nil without a scene.
- `input.buttons()` and `input.actions()`: the names.

```lua
if ui.button("Map") then input.press("map") end
```

`input.target(key)` locks Kite's target through `port/game/targeting.cpp`, which also takes Tab,
Shift+Tab and Esc from the keyboard.

Automated runs can click a mod's widgets with `IMOQ_INPUT="frame:uiclick=x/y"` (fractions of the
picture), and drag with `uidrag=x0/y0/x1/y1`. It sends the window's mouse to the overlay, unlike
`click=`, which goes to the game's own
screens.

