-- Obsidian: a complete HUD in one mod, and a tour of the UI mod API (docs/ui-mods-api.md).
-- This file: the theme, the drawing helpers and the tables the others share, in the global O.
-- The files run in name order (00_atlas.lua, made by tools/make_icons.py, comes first), so what
-- this file defines is there for all the ones after it.

O = {}

settings.default{
  scale = 1.0,          -- every window's size, times ui.scale() and the window's layout scale
  accent = 0xffc8a050,  -- the theme's highlight (borders of what's selected, headers)
  health_style = 1,     -- 1 dark (a dark bar, the class's colour where health is lost), 2 the class's colour, 3 green to red
  font = "fonts/Roboto-Medium.ttf",
  numbers = 1,          -- 1: "63 / 80", 2: "79%", 3: "63"
  -- which parts are on
  player = true, target = true, party = true, enemies = true,
  minimap = true, hotbar = true, databar = true, combat_text = true, nameplates = true,
  meter = true, toasts = true, zone_text = true, chat = true,
  replace_personal = true, replace_gate = true, replace_options = true, replace_tutorial = true, model_portraits = true, status_effects = false, hidden_effects = "", merchant = true, gate = true,
  dialog = true, dialog_scenes = true, storage = true, save_window = true, box_window = true, bubbles = true, trade_window = true, orders = true, tutorial = true, grunty = true, spring = true, questions = true, loot = true, status_glow = true, register = true, replace_menus = true, effects_enemies_only = false, combat_ids = false, quest_tracker = true, trader_offers = true, traders_affordable = false,
  -- parts' own options
  map_zoom = 1.6, map_size = 200, map_square = true,
  text_size = 18, text_crits = 1.6,
  meter_mode = 1, meter_rows = 5,
  bag_sort = 1, bag_view = 1,
  pad_bar = 1, pad_hold = 1, pad_double = true, pad_double_ms = 200, pad_more = true, pad_names = true, pad_view = 1, pad_glyphs = 1,
  toast_seconds = 4,
  loot_auto = 1,        -- loot rolls: 1 ask, 2 always Need, 3 always Greed, 4 always Pass (game.loot_auto)
}

-- ---------------------------------------------------------------- colours (0xAARRGGBB)

O.C = {
  bg = 0xeb111316,       -- panels
  bg_dark = 0xf2080a0c,  -- wells: under bars and icons
  border = 0xff000000,
  edge = 0x24ffffff,     -- the inner light line of a panel
  text = 0xffeae6da,
  dim = 0xff8c929a,
  faint = 0xff5a6068,
  hp = 0xff3fb35a, sp = 0xff3a7fd8, exp = 0xff9a5ad8,
  enemy = 0xffc8402e, neutral = 0xffd8c040,
  good = 0xff5ad870, bad = 0xffe85040, gold = 0xfff0c850, drain = 0xff38d8e8,
  infection = { safe = 0xff6ad060, warning = 0xffe8c040, danger = 0xffe84030 },
}

-- The classes (character.job 0-5): a colour each, for bars and names, and their icons (atlas
-- class_N, the class's weapon).
O.CLASS = {
  [0] = { name = "Twin Blade", color = 0xffe0503c },
  [1] = { name = "Blademaster", color = 0xffeba040 },
  [2] = { name = "Heavy Blade", color = 0xffd8c24a },
  [3] = { name = "Heavy Axeman", color = 0xffb07a44 },
  [4] = { name = "Long Arm", color = 0xff62c050 },
  [5] = { name = "Wavemaster", color = 0xff5a86f0 },
}

-- The conditions: atlas icon cond_<name>, a short name, whether the number is a timer, and whether
-- it's good for whoever has it.
O.CONDITIONS = {
  { "poison", "Poison", true, false }, { "paralysis", "Paralysis", true, false },
  { "sleep", "Sleep", true, false }, { "confusion", "Confusion", true, false },
  { "charm", "Charm", true, false }, { "curse", "Curse", true, false },
  { "speed", "Speed", true, true }, { "regen_hp", "HP regen", true, true },
  { "regen_sp", "SP regen", true, true }, { "drain_hp", "HP drain", true, false },
  { "drain_sp", "SP drain", true, false }, { "invincible", "Invincible", true, true },
  { "critical", "Critical", false, false }, { "dying", "Dying", false, false },
  { "hold", "Hold", false, false }, { "dead", "Dead", false, false },
}

-- Stat raises and lowerings (character.stat_changes, by its index in stats' order): a short label
-- for the badge in a condition row.
O.STAT_SHORT = { "ATK", "DEF", "ACC", "EVA", "MAT", "MDF", "MAC", "MEV",
  "EAR", "WAT", "FIR", "WD", "THU", "DRK", "SPI", "BOD" }

O.SKILL_KINDS = { "attack", "magic", "recovery", "strengthen", "weaken", "data_drain" }
O.SKILL_KIND_NAMES = {
  attack = "Attack", magic = "Magic", recovery = "Recovery", strengthen = "Strengthen",
  weaken = "Weaken", data_drain = "Data Drain",
}
O.ITEM_CATEGORIES = {
  [0] = "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster",
  "Head", "Body", "Hand", "Leg", "Recovery", "Scroll", "Book", "Special", "Doll & Card", "Key item", "Randomizer",
}

-- A colour's channels scaled (0.25 darkens to a bar's background), alpha kept.
function O.shade(c, f, a)
  local r = math.min(255, ((c >> 16) & 255) * f) // 1
  local g = math.min(255, ((c >> 8) & 255) * f) // 1
  local b = math.min(255, (c & 255) * f) // 1
  return ((a or (c >> 24) & 255) << 24) | (r << 16) | (g << 8) | b
end

function O.alpha(c, a)
  return ((a * 255 // 1) << 24) | (c & 0xffffff)
end

-- ---------------------------------------------------------------- sizes

-- The size factor of the window being drawn: the overlay's UI scale, the player's Size setting and
-- the window's layout scale (the mouse wheel over it in layout mode). O.begin sets it.
O.s = 1

function O.k(title)
  return ui.scale() * settings.scale * (title and ui.layout_scale(title) or 1)
end

-- ---------------------------------------------------------------- fonts

-- Text in the theme's font (the player's choice in the settings) at size points (times O.s).
function O.font(size)
  ui.push_font(settings.font, (size or 14) * O.s)
end

-- Numbers that line up (the meter, the combat log): the monospaced font.
function O.mono(size)
  ui.push_font("fonts/Cousine-Regular.ttf", (size or 13) * O.s)
end

-- ---------------------------------------------------------------- windows

-- The theme over ImGui's own look, for every window this mod draws: flat dark panels, square
-- corners, thin borders, the accent on what's active. Pushed by O.begin, popped by O.finish.
local STYLE_COLORS = {
  { "window_bg", 0xeb111316 }, { "child_bg", 0x00000000 }, { "popup_bg", 0xf2101215 },
  { "border", 0xff000000 }, { "text", 0xffeae6da }, { "text_disabled", 0xff6a7078 },
  { "frame_bg", 0xff1c1f24 }, { "frame_bg_hovered", 0xff262a31 }, { "frame_bg_active", 0xff2e333b },
  { "title_bg", 0xff0c0d10 }, { "title_bg_active", 0xff15171b }, { "title_bg_collapsed", 0xff0c0d10 },
  { "menu_bar_bg", 0xff15171b }, { "scrollbar_bg", 0x00000000 }, { "scrollbar_grab", 0xff2a2e35 },
  { "scrollbar_grab_hovered", 0xff3a3f48 }, { "scrollbar_grab_active", 0xff4a505a },
  { "check_mark", 0xffc8a050 }, { "slider_grab", 0xffc8a050 }, { "slider_grab_active", 0xffe8c070 },
  { "button", 0xff22262c }, { "button_hovered", 0xff30353d }, { "button_active", 0xff3c424c },
  { "header", 0xff22262c }, { "header_hovered", 0xff30353d }, { "header_active", 0xff3c424c },
  { "separator", 0xff2a2e35 }, { "resize_grip", 0x00000000 }, { "tab", 0xff1a1d22 },
  { "table_header_bg", 0xff1a1d22 }, { "table_border_strong", 0xff2a2e35 },
  { "table_border_light", 0xff1f2228 }, { "table_row_bg", 0x00000000 }, { "table_row_bg_alt", 0x0affffff },
  { "plot_histogram", 0xffc8a050 }, { "drag_drop_target", 0xffc8a050 }, { "nav_cursor", 0xffc8a050 },
}

function O.push_theme()
  for _, c in ipairs(STYLE_COLORS) do ui.push_style_color(c[1], c[2]) end
  ui.push_style_color("check_mark", settings.accent)
  ui.push_style_color("slider_grab", settings.accent)
  local s = O.s
  ui.push_style_var("window_rounding", 0)
  ui.push_style_var("window_border_size", 1)
  ui.push_style_var("frame_rounding", 0)
  ui.push_style_var("frame_border_size", 1)
  ui.push_style_var("popup_rounding", 0)
  ui.push_style_var("scrollbar_rounding", 0)
  ui.push_style_var("grab_rounding", 0)
  ui.push_style_var("tab_rounding", 0)
  ui.push_style_var("child_rounding", 0)
  ui.push_style_var("scrollbar_size", 8 * s)
  ui.push_style_var("grab_min_size", 8 * s)
  ui.push_style_var("window_padding", 6 * s, 6 * s)
  ui.push_style_var("frame_padding", 6 * s, 3 * s)
  ui.push_style_var("item_spacing", 6 * s, 4 * s)
  ui.push_style_var("cell_padding", 4 * s, 2 * s)
  ui.push_style_var("window_title_align", 0.5, 0.5)
end

local STYLE_COLOR_COUNT = #STYLE_COLORS + 2
local STYLE_VAR_COUNT = 16

function O.pop_theme()
  ui.pop_style_var(STYLE_VAR_COUNT)
  ui.pop_style_color(STYLE_COLOR_COUNT)
end

-- A themed window: sets O.s from the window's scale, pushes the theme and the font, and begins.
-- pad: the window's padding (default the theme's); scale: the size factor, when the caller works out
-- its own (O.sheet). Always pair it with O.finish(), whatever it
-- returned (begin_window's rule).
local padded = {}

function O.begin(title, opts, font_size, pad, scale)
  O.s = scale or O.k(title)
  O.push_theme()
  if pad then ui.push_style_var("window_padding", pad * O.s, pad * O.s) end
  padded[#padded + 1] = pad ~= nil
  O.font(font_size)
  return ui.begin_window(title, opts)
end

function O.finish()
  ui.end_window()
  ui.pop_font()
  if table.remove(padded) then ui.pop_style_var() end
  O.pop_theme()
  O.s = 1
end

-- Where things go: a point of the game's picture, from fractions of it.
function O.at(fx, fy)
  local sc = game.screen
  return sc.x + sc.w * fx, sc.y + sc.h * fy
end

-- ---------------------------------------------------------------- drawing

-- A panel (ElvUI's look: flat, dark, a black outline and a faint inner edge).
function O.panel(dl, x0, y0, x1, y1, fill)
  dl:image("icons/ui_panel.png", x0, y0, x1, y1, fill)
  dl:rect(x0, y0, x1, y1, O.C.border, 0, 1)
  dl:rect(x0 + 1, y0 + 1, x1 - 1, y1 - 1, O.C.edge, 0, 1)
end

-- An icon from the atlas, in a draw list (tint: a colour, nil for none).
function O.icon(dl, name, x0, y0, x1, y1, tint)
  local uv = Atlas[name]
  if not uv then
    dl:rect(x0, y0, x1, y1, 0xffff00ff)
    return
  end
  dl:image("icons/atlas.png", x0, y0, x1, y1, tint, uv[1], uv[2], uv[3], uv[4])
end

-- An icon from the atlas as an ImGui item (it takes space; tooltips and drags can follow it).
function O.icon_item(name, w, h, tint)
  local uv = Atlas[name] or Atlas.item_15
  ui.image("icons/atlas.png", w, h or w, tint, uv[1], uv[2], uv[3], uv[4])
end

function O.item_icon(item)
  return "item_" .. tostring(item and item.category ~= 16 and item.category or 15)
end

function O.skill_icon(kind)
  return "skill_" .. (kind or "attack")
end

-- Text with a dark shadow; align "left" (default), "center" or "right" of x.
function O.text(dl, x, y, color, text, size, align)
  local px = (size or 13) * O.s
  if align then
    local tw = ui.text_size(text) * px / ui.font_size()
    if align == "center" then x = x - tw / 2 elseif align == "right" then x = x - tw end
  end
  dl:text(x + 1, y + 1, 0xd0000000, text, px)
  dl:text(x, y, color, text, px)
end

-- A status bar: a flat fill (ElvUI's), its colour darkened behind it, the sheen texture over it.
function O.bar(dl, x, y, w, h, frac, color, back)
  frac = math.max(0, math.min(1, frac or 0))
  dl:rect_filled(x - 1, y - 1, x + w + 1, y + h + 1, O.C.border)
  dl:rect_filled(x, y, x + w, y + h, back or O.shade(color, 0.22, 0xff))
  if frac > 0 then
    dl:rect_filled(x, y, x + w * frac, y + h, color)
    dl:image("icons/ui_bar.png", x, y, x + w * frac, y + h)
  end
end

-- The numbers on a bar, as the player chose (settings.numbers).
function O.amount(v, max)
  if settings.numbers == 2 then
    return string.format("%d%%", max > 0 and math.floor(v * 100 / max + 0.5) or 0)
  elseif settings.numbers == 3 then
    return O.short(v)
  end
  return O.short(v) .. " / " .. O.short(max)
end

function O.short(n)
  n = n or 0
  if n >= 1000000 then return string.format("%.1fm", n / 1000000) end
  if n >= 10000 then return string.format("%.1fk", n / 1000) end
  return tostring(math.floor(n))
end

-- The game counts conditions down once an update; the unit-frames sample takes 60 a second.
function O.seconds(t)
  local s = math.ceil(t / 60)
  if s >= 60 then return string.format("%dm", math.ceil(s / 60)) end
  return tostring(s)
end

-- A cooldown sweep over a square (the time left of a condition): a dark wedge from the top,
-- clockwise, over the part that's gone.
function O.sweep(dl, x0, y0, x1, y1, frac_left)
  if frac_left >= 1 then return end
  local cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
  local r = (x1 - x0) * 0.71
  local gone = (1 - math.max(0, frac_left)) * math.pi * 2
  local steps = math.max(2, math.ceil(gone / 0.3))
  local pts = { cx, cy }
  for i = 0, steps do
    local a = -math.pi / 2 + gone * i / steps
    pts[#pts + 1] = math.max(x0, math.min(x1, cx + math.cos(a) * r))
    pts[#pts + 1] = math.max(y0, math.min(y1, cy + math.sin(a) * r))
  end
  -- A fan of triangles (poly_filled wants a convex shape; a wedge past half a turn isn't).
  for i = 3, #pts - 3, 2 do
    dl:triangle_filled(cx, cy, pts[i], pts[i + 1], pts[i + 2], pts[i + 3], 0xa0000000)
  end
end

-- A themed button: the generated button textures under an invisible button, the label centred.
-- Returns clicked (a click counts as the player's, as ui.button's does).
function O.button(id, label, w, h, selected, icon, dim)
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button(id, w, h)
  local hovered = ui.is_item_hovered() or O.focused()
  local dl = ui.draw_list()
  local tex = selected and "icons/ui_button_down.png" or hovered and "icons/ui_button_hover.png" or "icons/ui_button.png"
  dl:image(tex, x, y, x + w, y + h)
  local tx = x + w / 2
  if icon then
    local is = h - 6 * O.s
    O.icon(dl, icon, x + 4 * O.s, y + 3 * O.s, x + 4 * O.s + is, y + 3 * O.s + is)
    tx = tx + is / 2
  end
  if label and label ~= "" then
    O.text(dl, tx, y + (h - 13 * O.s) / 2 - 1, dim and O.C.dim or selected and settings.accent or O.C.text, label, 13, "center")
  end
  return clicked, hovered
end

-- Items over what's already drawn (an invisible button over a frame): fn's items go at screen
-- point (x, y), then the cursor goes back to where it was (and an empty item there: ImGui wants an
-- item after the cursor moves, or it calls it extending the window).
function O.over(x, y, fn)
  local ex, ey = ui.cursor_pos()
  local wx, wy = ui.window_pos()
  ui.set_cursor_pos(x - wx, y - wy)
  fn()
  ui.set_cursor_pos(ex, ey)
  ui.dummy(0, 0)
end

-- A header strip: a title in the accent colour over a thin line.
-- What to press for a pad button or game action, the way the player plays now (input.last_device):
-- the key (or mouse button) the controls put on it for keyboard and mouse, else the pad's button
-- (input.bindings, input.button). nil when it isn't known.
local PAD_NAMES = { cross = "Cross", circle = "Circle", square = "Square", triangle = "Triangle", l1 = "L1", r1 = "R1", l2 = "L2", r2 = "R2",
  l3 = "L3", r3 = "R3", start = "Start", select = "Select", up = "Up", down = "Down", left = "Left", right = "Right" }
function O.press_name(name)
  local b = input.bindings(name)
  local dev = input.last_device()
  if b and dev ~= "pad" then
    if b.keys[1] then return b.keys[1] end
    if b.mouse[1] then return "Mouse " .. b.mouse[1] end
  end
  local pad = input.button(name) or name
  return PAD_NAMES[pad] or pad
end

-- A controller's button drawn at x, y, h high; returns its width. key: a pad button's name, "dpad" or
-- "then" (the arrow between two triggers). It's the picture on the player's own controller
-- (input.last_device's family, or settings.pad_glyphs) of whatever the controls put on that button
-- (input.bindings).
local SDL = { a = "cross", b = "circle", x = "square", y = "triangle", dpup = "up", dpdown = "down", dpleft = "left", dpright = "right",
  leftshoulder = "l1", rightshoulder = "r1", lefttrigger = "l2", righttrigger = "r2", leftstick = "l3", rightstick = "r3", back = "select", start = "start" }
O.PAD_FAMILIES = { "Automatic", "PlayStation", "Xbox", "Nintendo" }
local LETTERS = {
  xbox = { circle = "B", triangle = "Y", square = "X", cross = "A", l1 = "LB", l2 = "LT", r1 = "RB", r2 = "RT", l3 = "LS", r3 = "RS", start = "Menu", select = "View" },
  nintendo = { circle = "A", triangle = "X", square = "Y", cross = "B", l1 = "L", l2 = "ZL", r1 = "R", r2 = "ZR", l3 = "LS", r3 = "RS", start = "+", select = "-" },
  playstation = { l1 = "L1", l2 = "L2", r1 = "R1", r2 = "R2", l3 = "L3", r3 = "R3", start = "Start", select = "Select" },
}
local FACES = {
  playstation = { circle = 0xffff6a6a, triangle = 0xff50d0a8, square = 0xffe898d8, cross = 0xff8cb0f0 },
  xbox = { circle = 0xffff6a5a, triangle = 0xfff0c840, square = 0xff62a8ff, cross = 0xff78d870 },
  nintendo = { circle = 0xffeae6da, triangle = 0xffeae6da, square = 0xffeae6da, cross = 0xffeae6da },
}
local on_pad, on_pad_until = {}, 0 -- a button of the game's -> the controller's own (asked twice a second)
local ARROWS = { up = { 0, -1 }, down = { 0, 1 }, left = { -1, 0 }, right = { 1, 0 } }

function O.pad_glyph(dl, x, y, h, key, fade)
  fade = fade or 1
  local cx, cy = x + h / 2, y + h / 2
  if key == "then" then
    dl:triangle_filled(x + h * 0.15, y + h * 0.28, x + h * 0.15, y + h * 0.72, x + h * 0.5, cy, O.alpha(O.C.dim, fade))
    return h * 0.62
  end
  local _, family = input.last_device()
  if settings.pad_glyphs > 1 then family = O.PAD_FAMILIES[settings.pad_glyphs]:lower() end
  if not LETTERS[family] then family = "playstation" end
  if key ~= "dpad" then
    if ui.time() > on_pad_until then on_pad, on_pad_until = {}, ui.time() + 0.5 end
    if not on_pad[key] then
      local b = input.bindings(key)
      on_pad[key] = b and SDL[b.pad[1]] or key
    end
    key = on_pad[key]
  end
  local face, arrow, letters = FACES[family][key], ARROWS[key], LETTERS[family][key]
  if face or arrow or key == "dpad" then
    dl:circle_filled(cx, cy, h * 0.5, O.alpha(0xff0c0d10, fade * 0.92))
    dl:circle(cx, cy, h * 0.5, O.alpha(0xff4a505a, fade), 1)
  end
  if arrow then
    local ax, ay, c = arrow[1] * h, arrow[2] * h, O.alpha(O.C.text, fade)
    dl:triangle_filled(cx + ax * 0.28, cy + ay * 0.28, cx - ax * 0.16 - ay * 0.27, cy - ay * 0.16 + ax * 0.27, cx - ax * 0.16 + ay * 0.27, cy - ay * 0.16 - ax * 0.27, c)
    return h
  elseif key == "dpad" then
    local c = O.alpha(O.C.text, fade)
    dl:rect_filled(cx - h * 0.3, cy - h * 0.1, cx + h * 0.3, cy + h * 0.1, c)
    dl:rect_filled(cx - h * 0.1, cy - h * 0.3, cx + h * 0.1, cy + h * 0.3, c)
    return h
  elseif face and not letters then
    local c, r, t = O.alpha(face, fade), h * 0.23, math.max(1, h * 0.09)
    if key == "circle" then dl:circle(cx, cy, r * 1.1, c, t)
    elseif key == "square" then dl:rect(cx - r, cy - r, cx + r, cy + r, c, 0, t)
    elseif key == "triangle" then
      dl:line(cx, cy - r * 1.15, cx - r * 1.15, cy + r * 0.8, c, t)
      dl:line(cx, cy - r * 1.15, cx + r * 1.15, cy + r * 0.8, c, t)
      dl:line(cx - r * 1.15, cy + r * 0.8, cx + r * 1.15, cy + r * 0.8, c, t)
    else
      dl:line(cx - r, cy - r, cx + r, cy + r, c, t)
      dl:line(cx + r, cy - r, cx - r, cy + r, c, t)
    end
    return h
  end
  local size = h * 0.72 / O.s
  if face then O.text(dl, cx, y + h * 0.12, O.alpha(face, fade), letters, size, "center") return h end
  letters = letters or key
  local w = ui.text_size(letters) * size * O.s / ui.font_size() + h * 0.5
  dl:rect_filled(x, y, x + w, y + h, O.alpha(0xff262a31, fade), h * 0.22)
  dl:rect(x, y, x + w, y + h, O.alpha(0xff4a505a, fade), h * 0.22, 1)
  O.text(dl, x + w / 2, y + h * 0.12, O.alpha(O.C.text, fade), letters, size, "center")
  return w
end

-- Several in a row; returns their width.
function O.pad_glyphs(dl, x, y, h, keys, fade)
  local at = x
  for _, k in ipairs(keys) do at = at + O.pad_glyph(dl, at, y, h, k, fade) + h * 0.14 end
  return at - x
end

-- A character's portrait to draw (character.portrait): its head from its 3D model, in its own
-- colours, while the game draws it (portrait.rendered; the Vulkan renderer), else the game's face
-- picture; with "model_portraits" off, always the face (portrait.face). nil without one.
function O.portrait(c)
  local p = c and c.portrait
  if p and p.rendered and not settings.model_portraits then return p.face end
  return p
end

function O.header(text)
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local w = ui.content_region_avail()
  O.text(dl, x, y, settings.accent, text, 12)
  dl:line(x, y + 16 * O.s, x + w, y + 16 * O.s, O.alpha(settings.accent, 0.35), 1)
  ui.dummy(w, 19 * O.s)
end

-- ---------------------------------------------------------------- the game

-- A character by its key (input.target's), wherever it is in this frame's snapshot.
function O.find(key)
  if not key or not game.valid then return nil end
  for _, c in ipairs(game.party) do if c.key == key then return c end end
  for _, c in ipairs(game.enemies) do if c.key == key then return c end end
  if game.target and game.target.key == key then return game.target end
  return nil
end

function O.is_party(key)
  for _, c in ipairs(game.party or {}) do if c.key == key then return true end end
  return false
end

-- A character's name colour: the class's for the party, red for enemies.
function O.name_color(c)
  if c.job and O.CLASS[c.job] then return O.CLASS[c.job].color end
  return O.is_party(c.key) and O.C.text or O.C.enemy
end

-- A health bar's fill and background, by the player's style (settings.health_style).
function O.hp_colors(c)
  local class = c.job and O.CLASS[c.job] and O.CLASS[c.job].color
  local base = class or (O.is_party(c.key) and O.C.hp or O.C.enemy)
  if settings.health_style == 1 then
    return 0xff2a2d33, O.shade(base, 0.8, 0xff)
  elseif settings.health_style == 2 and class then
    return class, O.shade(class, 0.22, 0xff)
  end
  local f = c.hp / math.max(1, c.hp_max)
  if not O.is_party(c.key) then return O.C.enemy end
  if f > 0.5 then return O.C.hp elseif f > 0.25 then return O.C.neutral end
  return O.C.bad
end

local aura_open
on("frame", function()
  local current = menu.current()
  aura_open = current and current.id == "aura_settings"
end)

function O.in_world()
  if ui.layout_mode() then return game.valid end
  return not aura_open and game.mode == "world" and not game.cutscene and game.place and game.place.kind ~= "none"
end

-- Targeting (input.target) is nil on builds without the port's target lock.
O.online = input.target ~= nil

-- What the game says of an item or a skill, kept (a list asks for every row, every frame) until the
-- game's language changes.
local infos, language = {}, nil

local function known(key, ask, ...)
  if language ~= game.language then infos, language = {}, game.language end
  if infos[key] == nil then infos[key] = ask(...) or false end
  return infos[key] or nil
end

function O.item_info(category, id)
  if category == 16 then return game.item_info(category, id) end -- (a randomizer's entry: another save has others)
  return known(category .. ":" .. id, game.item_info, category, id)
end
function O.skill_info(id) return known("s" .. id, game.skill_info, id) end

local function lines(t)
  for _, l in ipairs(t or {}) do
    if l ~= "" then ui.text_wrapped(l) end
  end
end

-- What c wears where an item of this category goes, and { { stat, change }, ... } for wearing the
-- one instead of the other.
local SLOT_OF = { [6] = "Head", [7] = "Body", [8] = "Hand", [9] = "Leg" }
function O.worn(c, category)
  local slot = category <= 5 and "Weapon" or SLOT_OF[category]
  for _, e in ipairs(slot and c and c.equipment or {}) do
    if e.slot == slot then return e.item end
  end
  return nil
end

function O.compare(info, old)
  local before, seen, out = {}, {}, {}
  for _, st in ipairs(old and old.stats or {}) do before[st.name] = st.value end
  for _, st in ipairs(info and info.stats or {}) do
    seen[st.name] = true
    out[#out + 1] = { st.name, st.value - (before[st.name] or 0) }
  end
  for _, st in ipairs(old and old.stats or {}) do
    if not seen[st.name] then out[#out + 1] = { st.name, -st.value } end
  end
  return out
end

-- Armor's level is its weight (1 to 3), not a character level: the heaviest each class wears, by job.
local HEAVIEST = { [0] = 2, 3, 3, 3, 2, 1 }

-- Why c can never wear this armor, or nil.
function O.too_heavy(info, c)
  local most = info and info.level and c and HEAVIEST[c.job]
  return most and info.level > most and "Too heavy for a " .. (c.job_name or "this class") or nil
end

-- An item's lines: the tooltip's, and a menu's details beside its list. Gear Kite could wear is
-- compared with what he wears (who: another member instead).
function O.item_body(category, id, count, who)
  local info = O.item_info(category, id)
  if not info then return end
  who = who or game.player
  O.font(16)
  ui.text_colored(settings.accent, info.name)
  ui.pop_font()
  ui.text_disabled((info.job_name or O.ITEM_CATEGORIES[category] or "?") .. (info.equip_slot and ("  (" .. tostring(info.equip_slot) .. ")") or ""))
  local heavy = O.too_heavy(info, who)
  if heavy then ui.text_colored(O.C.bad, heavy) end
  for _, st in ipairs(info.stats or {}) do
    ui.text_colored(st.value > 0 and O.C.good or O.C.bad, string.format("%+d %s", st.value, st.name))
  end
  for _, e in ipairs(info.effects or {}) do ui.text_colored(O.C.drain, e.name .. " " .. e.value) end
  for _, sid in ipairs(info.skills or {}) do -- (skill ids)
    local sk = O.skill_info(sid)
    if sk then ui.text_colored(O.C.exp, "Gives " .. sk.name) end
  end
  lines(info.description)
  local worn = category <= 9 and who and (category > 5 or category == who.job) and O.worn(who, category)
  if worn and worn.category == category and worn.id == id then
    ui.text_colored(settings.accent, who.name .. " wears this")
  elseif worn then
    local old = O.item_info(worn.category, worn.id)
    ui.spacing()
    ui.text_disabled("Instead of " .. (old and old.name or "?") .. ":")
    local any = false
    for _, d in ipairs(O.compare(info, old)) do
      if d[2] ~= 0 then
        any = true
        ui.text_colored(d[2] > 0 and O.C.good or O.C.bad, string.format("%+d %s", d[2], d[1]))
      end
    end
    if not any then ui.text_disabled("the same stats") end
  end
  if category == 16 then return end -- (a randomizer's entry: nobody carries or sells one)
  if count then ui.text_disabled("Carrying " .. count) end
  if info.price and info.price > 0 then
    ui.text_colored(O.C.gold, "Sells for " .. O.short(info.sell_price) .. " GP")
  end
end

function O.skill_body(id)
  local info = O.skill_info(id)
  if not info then return end
  O.font(16)
  ui.text_colored(settings.accent, info.name)
  ui.pop_font()
  ui.text_disabled((O.SKILL_KIND_NAMES[info.kind] or info.kind or "") .. "  on " .. (info.target == "party" and "the party" or "an enemy"))
  if info.sp_cost and info.sp_cost > 0 then ui.text_colored(O.C.sp, info.sp_cost .. " SP") end
  lines(info.description)
end

function O.item_tooltip(category, id, count)
  if O.item_info(category, id) and ui.begin_tooltip() then
    ui.push_text_wrap(260 * O.k())
    O.item_body(category, id, count)
    ui.pop_text_wrap()
    ui.end_tooltip()
  end
end

function O.skill_tooltip(id)
  if O.skill_info(id) and ui.begin_tooltip() then
    ui.push_text_wrap(260 * O.k())
    O.skill_body(id)
    ui.pop_text_wrap()
    ui.end_tooltip()
  end
end

-- Messages other parts post (toasts draw them: 80_toasts.lua).
O.toasts = {}

function O.toast(text, color, icon)
  if not settings.toasts then return end
  table.insert(O.toasts, 1, { text = text, color = color or O.C.text, icon = icon, t = ui.time() })
  while #O.toasts > 5 do table.remove(O.toasts) end
end

-- The windows' shown/hidden toggles that the data bar and menus flip (not saved: they start closed).
-- O.show turns one over; the four that open in the middle of the screen take turns.
O.open = { bags = false, character = false, log = false, options = false, quests = false, traders = false }

local MIDDLE = { "character", "quests", "traders", "options" }
function O.show(name)
  local on = not O.open[name]
  for _, n in ipairs(MIDDLE) do
    if n == name then
      for _, other in ipairs(MIDDLE) do O.open[other] = false end
    end
  end
  O.open[name] = on
end
