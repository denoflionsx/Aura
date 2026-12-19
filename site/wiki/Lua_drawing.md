# Lua API: draw lists, images and fonts

Beyond widgets, a mod can draw free shapes, its own PNGs and fonts, the game's own textures, the party's heads drawn from their models, and the minimap. Windows and widgets are on [[Lua_ui]].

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
| `:map_image(x1, y1, x2, y2 [, tint, u0, v0, u1, v1])` | The minimap's picture ([[#images|below]]). |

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
indexed (1–8 bits) with transparency.

| Function | |
|---|---|
| `ui.image(name [, w, h, tint, u0, v0, u1, v1])` | Its own size unless given. `u0, v0, u1, v1` pick part of it (0–1). |
| `ui.image_size(name)` → `w, h` | |

A PNG that doesn't decode is reported when the mod loads. A missing name draws an outline and
reports an error.

**The game's pictures:** any texture in the game's CCS files (mods' replacements included), named
by CCS file and texture name. It's drawn with its own palette and the right way up.

| Function | |
|---|---|
| `ui.game_image(file, texture [, w, h, tint, u0, v0, u1, v1])` | |
| `ui.game_image_size(file, texture)` → `w, h` | `0, 0` when it isn't there. |

Example: `ui.game_image("menu/XWIN_F00.CCS", "TEX_xwin_f00", 64, 64, nil, 0, 0, 0.68, 0.75)`
draws Kite's menu portrait. Its face fills u 0–0.68, v 0–0.75 of the 128×128 texture.

**Portraits from the models** (the Vulkan renderer, and the browser player's WebGPU): while a mod
draws portraits, the game renders each party member's head from their 3D model every frame, into a
strip of four square slots. `character.portrait` ([[Lua_game]]) returns `file` `"@head"`, the
slot as `texture`, and its part of the strip as `u0`, `v0`, `u1`, `v1`. The head looks as the
character does in the world, with setup colours and other bodies. The game's own face panels keep
the game's pictures.

**The minimap's picture** (the Vulkan renderer, and the browser player's WebGPU): the game's minimap as the game draws it this
frame, alone (not the world behind it, nor the icons the game draws over it in another layer, such
as a town's shop bubbles). It's a square picture of the map's rectangle on the screen. It keeps
coming while `hud.hide("minimap")` keeps the game's own map off the screen, so a mod can draw the
map in its place, larger, cropped round Kite (texture coordinates) or tinted.

| Function | |
|---|---|
| `ui.map_image(w, h [, tint, u0, v0, u1, v1])` → `bool` | `false` (an outlined space) when there's no picture: another renderer, or no minimap now (a battle, a scene without one). |
| `:map_image(x1, y1, x2, y2 [, tint, u0, v0, u1, v1])` → `bool` | The same in a draw list. |

`game.map` ([[Lua_game]]) gives where things are on the picture, with every renderer.

The renderer draws the picture only while a mod asks for it (for a second after the last call), so
a mod that doesn't draw it costs nothing.

Textures are made when an image is first drawn and freed at a reload. With the Vulkan renderer,
each image a mod draws takes one of the overlay's 128 texture slots, so keep a mod's images to
dozens, not hundreds.

## Fonts

A mod's own fonts: every `.ttf` and `.otf` file under its `ui/` folder (in a zip too), named by
its path from there, as images are (`"fonts/NotoSans-Regular.ttf"`). They're loaded with the mod
and at each reload; a file that isn't a TrueType or OpenType font is reported then and left out. A
mod may have up to 32 font files, 32 MB in all. A font draws sharp at any size, and has whatever
characters its file has.

| Function | |
|---|---|
| `ui.fonts()` | The mod's fonts' names, in name order. |
| `ui.push_font(name [, size])` | Text is in that font, at `size` pixels (default: the current size), until `ui.pop_font()`: `ui.text`, widgets' labels, `ui.text_size`, draw lists' `:text`. It works inside and outside windows (for text on the foreground and background draw lists). An unknown name is an error. |
| `ui.pop_font()` | |

`push_font` and `pop_font` pair like the other pushes: a pop that doesn't match the newest push is
an error, and a font left pushed is popped after the call, so one mod's fonts never reach another's
text.
