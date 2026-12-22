# Lua API: ui

`ui` draws the mod's interface with Dear ImGui. Its functions follow ImGui's, with snake_case names (`ImGui::BeginTable` is `ui.begin_table`), so ImGui's own documentation explains what each one does. Free shapes, images and fonts are on [[Lua_drawing]].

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

## Windows

| Function | Returns | Notes |
|---|---|---|
| `begin_window(title [, opts])` | `bool` | True when the contents are to be drawn. **Always** call `end_window()` after it, whatever it returned. |
| `end_window()` | | |
| `set_next_window_pos(x, y [, when [, pivot_x, pivot_y]])` | | Call before `begin_window`. `when` is `"always"` (the default), `"first"` (only the first time the window ever appears), `"once"` (once each time the mod loads) or `"appearing"` (each time the window appears). The pivot is 0–1: `(1, 0)` puts the window's top-right corner at `(x, y)`. Ignored in layout mode, while the player places the windows. |
| `set_next_window_size(w, h [, when])` | | `when` as for `set_next_window_pos`. Ignored in layout mode. |
| `set_next_window_bg_alpha(a)` | | 0–1. |
| `window_pos()` | `x, y` | The current window's. |
| `window_size()` | `w, h` | |
| `drag_header(height [, y])` | | Limit dragging to this header outside layout mode. Height is in pixels. Screen Y defaults to the window top. |
| `is_window_hovered()` | `bool` | |
| `set_window_font_scale(s)` | | |
| `begin_child(id [, w, h, border, flattened, reset])` | `open, overflow` | A scrolling region. Zero fills the available space. `reset` starts at the top. `overflow` reports vertical scrolling. With `flattened`, focus crosses the boundary directly and the right stick scrolls the pane in live panels and replaced menus. Always call `end_child()`. |
| `begin_list(id, width, rows, count, stride [, target, wrap])` | `first, last, focus` | Fixed-height scrolling list. Submit the inclusive 1-based range at y = `(index - 1) * stride` pixels, including a margin for navigation. Call `focus_next()` before row `focus` and finish with `end_child()`. Pass a row to reveal and focus it, 0 to reset the scroll, or omit for normal scrolling. Left and Right page a focused list. Set `wrap` to `true` to cycle between the first and last rows with Up and Down. |
| `end_child()` | | |
| `begin_group([width, navigation])`, `end_group()` | | Give a column's width in pixels to keep vertical navigation in that column. Pass `false` for navigation to skip the group and its children. |
| `keyboard_bounds()` | `x, y, w, h, modifier` | Aura's keyboard bounds in window pixels and the left-stick action label while visible. Otherwise no values. |
| `layout_mode()` | `bool` | The player is moving windows ([[Lua_settings#layouts-where-the-player-puts-windows|Layouts]]). |
| `set_layout_mode(on)` | `bool` | Turns layout mode on or off, as Ctrl+F6. Only on the player's click, as [[Lua_input|`input.press`]]: true when it acted. |
| `clear_layout(title)` | | Forgets where the player put this mod's window `title`, so the mod places it again. Does nothing in layout mode. |
| `layout_scale(title)` | `number` | The window's saved scale, default 1. Multiply the window's dimensions and content sizes by it. |
| `set_layout_scale(title, scale)` | | Sets the scale for this mod's window, clamped to 0.5–3. `clear_layout` restores both position and scale. |

`begin_window` options (booleans unless noted):

| Option | Effect |
|---|---|
| `no_title` | No title bar. |
| `no_background` | No background (draw your own). |
| `auto_resize` | The window sizes itself to its contents each frame. |
| `no_move`, `no_resize`, `no_collapse`, `no_scrollbar` | As named. |
| `no_inputs` | Clicks pass through to the game. Use it for HUD parts the player only looks at. |
| `no_saved` | ImGui doesn't remember the window's place and size between runs (the mod sets them). |
| `menu_bar` | The window has a menu bar ([[#menus|Menus]]). |
| `avoid` | Another window’s title. For fixed or auto-sized windows, use the default anchor if the saved position would overlap that window’s last bounds. |
| `focus` | Request keyboard and controller focus this frame. Set it only when a panel opens. |
| `menu` | Restores controller focus while this window takes input through `menu.replace` or `input.navigate`. |
| `no_nav` | Keep a mouse-only HUD behind menus and skip keyboard and controller navigation. |
| `no_scroll` | Disable the scrollbar and mouse-wheel scrolling for the window itself. |

## Text

| Function | Notes |
|---|---|
| `text(...)` | Values joined with tabs. |
| `text_colored(color, ...)` | |
| `text_disabled(...)` | Dimmed. |
| `text_wrapped(...)` | Wraps at the window's edge. |
| `bullet_text(...)` | |
| `text_size(text)` → `w, h` | Its size at the current font. Works outside windows too. |
| `push_text_wrap([x])`, `pop_text_wrap()` | Wraps text at `x` (0: the window's edge). |

## Widgets

| Function | Returns |
|---|---|
| `button(label [, w, h])` | `clicked` |
| `small_button(label)` | `clicked` |
| `invisible_button(id, w, h)` | `clicked`: an undrawn button that accepts clicks and keyboard or controller navigation. |
| `default_focus([force])` | Use the preceding item as the default. Pass `true` to focus it now, for example after switching tabs. |
| `category_step()` | Returns −1 or +1 on a shoulder press in the focused window, otherwise 0. A step permits one action. |
| `focus_next()` | Move keyboard or controller focus to the next widget, for instance after confirming a list row. |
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
player's click for [[Lua_input|`input.press`]] when they return true.

## Tables

| Function | Notes |
|---|---|
| `begin_table(id, columns [, opts])` → `bool` | Options: `borders`, `row_bg`, `resizable`, `sizing_fixed`. Call `end_table()` only when it returned true. |
| `end_table()` | |
| `table_setup_column(label [, width])` | A width makes the column fixed-width. |
| `table_headers_row()` | |
| `table_next_row()` | |
| `table_next_column()` → `bool` | True when the column is visible. |

## Layout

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

## Style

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

## State

| Function | Returns |
|---|---|
| `scale()` | The overlay's UI scale. Fonts already follow it; multiply your own sizes by it. |
| `font_size()` | The current font's size in pixels. |
| `display_size()` | `w, h`: the game window's size. |
| `mouse_pos()` | `x, y` |
| `mouse_wheel()` | `number`: this frame's vertical wheel movement, positive away from the player; 0 when none. Act on it only while the mouse is over your own item (`is_item_hovered`). While the mouse is over a window that takes input, the game doesn't get the wheel. |
| `set_clipboard(text)` | `ok [, reason]`: puts `text` (up to 64 KB) on the system's clipboard, for a Copy button. On the player's click only, one action per click (`"no click"`). |
| `open_url(url)` | `ok [, reason]`: opens an `http://` or `https://` link in the system's browser, on the player's click only. The first time each site is asked for (each run), the overlay asks the player itself ("Open a link?", the site and the link; Open or Cancel), and a mod can't answer for them; `ok` is true when it's opened or asked. Anything else is `"not an http(s) link"`, and without a click it's `"no click"`. |
| `is_item_hovered()` | `bool`: the previous item. |
| `is_item_focused()` | `bool` indicating keyboard or controller focus on the previous item. |
| `is_item_clicked([button])` | `bool`: 0 left (default), 1 right, 2 middle. |
| `time()` | Seconds since the overlay started. |
| `delta_time()` | Seconds since the last frame. |
| `clock()` → `hour, minute, second, year, month, day` | The computer's local time (24-hour), for timestamps (`time()` counts from the session's start). |
| `rgba(r, g, b [, a])` | A colour number from 0–255 values. |
| `world_to_screen(x, y, z)` | `sx, sy, in_front`: where a point of the world (as `character.pos` gives, z up) is in the window's pixels, from this frame's camera as the game places its own tags, even off the picture (to point towards it). `in_front` is false behind the camera (then sx, sy come out mirrored). nil without a scene. |

## Menus

The overlay's menu bar (the `` ` `` key) has a **UI mods** menu: "Load again", "Move windows", then
a menu for each mod that has `on("menu_bar", fn)`. The runtime opens and ends that menu; `fn`
draws its items each frame while it's open. A mod's own windows can have a menu bar too (the
`menu_bar` window option).

| Function | Returns | Notes |
|---|---|---|
| `begin_menu(label [, enabled])` | `bool` | A submenu. Call `end_menu()` only when it returned true. |
| `end_menu()` | | |
| `begin_context()` | `bool` | Opens for a right-click in this window or a right-stick click in its focused menu. Call `end_context()` only when it returns true. |
| `end_context()` | | |
| `menu_item(label [, shortcut, selected, enabled])` | `clicked, selected` | `shortcut` is text only. `selected` shows a check mark; when clicked, the second value is it flipped. A click counts as the player's for [[Lua_input|`input.press`]]. |
| `begin_menu_bar()` | `bool` | In a window with the `menu_bar` option. Call `end_menu_bar()` only when it returned true. |
| `end_menu_bar()` | | |

Menu calls work only inside the `menu_bar` handler, a `begin_menu`, or a window's
`begin_menu_bar`; elsewhere they're an error. An error in a `menu_bar` handler stops only that
handler (until a reload), shown greyed in the menu.

```lua
on("menu_bar", function()
  local c, v = ui.menu_item("Show the target frame", nil, settings.show_target)
  if c then settings.show_target = v end
  if ui.menu_item("Move windows", "Ctrl+F6", ui.layout_mode()) then
    ui.set_layout_mode(not ui.layout_mode())
  end
end)
```

## Drag and drop

ImGui's, so its documentation applies. After the item to drag (a button, an invisible button, an
image), `begin_drag_source`; after the item to drop onto, `begin_drop_target`. Payloads are strings
of a kind, a name of the mod's own (up to 32 characters), copied by the runtime. A mod only sees
its own payloads.

| Function | |
|---|---|
| `begin_drag_source()` → `bool` | The player is dragging the last item. Then `set_drag_payload` and what to draw by the mouse, and `end_drag_source()` (only when it returned true). |
| `set_drag_payload(kind, text)` → `bool` | What's dragged. `true` when a target accepted it this frame. |
| `begin_drop_target()` → `bool` | Something is dragged over the last item. Then `accept_drop`, and `end_drop_target()` (only when it returned true). |
| `accept_drop(kind)` → `text` or nil | The payload's text in the frame it's dropped here. A drop counts as the player's click (`input.press`, `input.use_skill`, `menu.act`). |
| `drag_payload()` → `kind, text` or nil | What this mod's drag carries, while one goes on. |

Not in layout mode (the player is moving windows then). The begin and end calls pair like the
other scopes.
