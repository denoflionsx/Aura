-- Aero's theme and shared helpers, in the global A (files run in name order).
-- Icons are the game's own (gcmn/XWINDOW.CCS); frames are ui/tex (tools/make_textures.py).

A = {}

if ui.keyboard_navigation then ui.keyboard_navigation(true) end

settings.default{
  scale = 1.0,
  prompts = 3, glyphs = 1, camera = 0, stock_portraits = false,
  font = "fonts/DroidSans.ttf",
  numbers = 1, -- 1 "63 / 80", 2 "79%", 3 "63", 4 "63 (79%)"
  fade_idle = true, idle_alpha = 0.9,
  ghost = true, -- a trail where health was lost
  player = true, target = true, party = true, enemies = true, minimap = true, hotbar = true,
  infobar = true, core_hints = true, context_hints = true, combat_text = true, nameplates = true, meter = true, toasts = true,
  zone_text = true, callouts = true, low_hp = true, chat = true,
  hub = true, gate = true, shop = true,
  map_zoom = 1.8, map_size = 180,
  text_size = 20, meter_mode = 1, meter_rows = 5, toast_seconds = 4,
  chords = true, pad_hold = 1, hotbar_keys = true, low_hp_at = 0.3, meter_always = false, meter_fight = true,
  favorites = {},
}

-- ---------------------------------------------------------------- colours (0xAARRGGBB)

-- Sampled from the game's screens. Bars are { fill, bottom edge }.
A.C = {
  text = 0xfff4f8fa, dim = 0xffb2ccd9, faint = 0xff849faa, outline = 0xe8000a12,
  cyan = 0xff77ecff, number = 0xffffeb96,
  hp = { 0xff60ff9f, 0xff49c279 }, sp = { 0xff609fff, 0xff4979c1 }, exp = { 0xffc8a0ff, 0xff8a60c8 },
  enemy = { 0xffff7a5c, 0xffc0402e }, pb = { 0xffffd860, 0xffc09030 },
  drain = 0xff40f0ff, good = 0xff60ff9f, bad = 0xffff6a5a,
  infection = { safe = 0xff60ff9f, warning = 0xffffc850, danger = 0xffff5040 },
}

A.JOB_COLORS = { [0] = 0xffff7a5c, 0xffffb050, 0xffe8d050, 0xffc89058, 0xff7ad860, 0xff78a8ff }

-- { key, label, timed, good, the game's icon (nil: a glyph), description }
A.CONDITIONS = {
  { "poison", "Poison", true, false, 0, "Loses HP over time." },
  { "paralysis", "Paralysis", true, false, 1, "Can't move or act." },
  { "sleep", "Sleep", true, false, 5, "Asleep: can't act." },
  { "confusion", "Confusion", true, false, 4, "Attacks allies and enemies." },
  { "charm", "Charm", true, false, 3, "Attacks allies." },
  { "curse", "Curse", true, false, 6, "Loses SP and stops natural SP recovery." },
  { "speed", "Slow", true, false, 2, "Moves more slowly." },
  { "speed", "Haste", true, true, 22, "Moves faster." },
  { "regen_hp", "HP regen", true, true, 20, "Recovers HP over time." },
  { "regen_sp", "SP regen", true, true, 21, "Recovers SP over time." },
  { "drain_hp", "Life Drain", false, true, nil, "Normal attacks may drain HP." },
  { "drain_sp", "Skill Drain", false, true, nil, "Normal attacks may drain SP." },
  { "invincible", "No Damage", false, true, nil, "May take no damage from a normal attack." },
  { "critical", "Critical Hit", false, true, nil, "Normal attacks may deal double damage." },
  { "dying", "Death", false, true, nil, "Normal attacks may take 3/4 of a foe's HP." },
  { "hold", "Hold", false, false, nil, "Held in place." },
  { "dead", "Dead", false, false, nil, "Down." },
}

A.SKILL_KINDS = { "attack", "magic", "recovery", "strengthen", "weaken", "data_drain" }
A.KIND = {
  attack = { "Attack", 0xffff8a50 }, magic = { "Magic", 0xffb088ff }, recovery = { "Recovery", 0xff70e890 },
  strengthen = { "Strengthen", 0xffffd060 }, weaken = { "Weaken", 0xffd070c0 }, data_drain = { "Data Drain", 0xff40f0ff },
}
A.CATEGORIES = {
  [0] = "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster",
  "Head", "Body", "Hand", "Leg", "Recovery", "Scroll", "Book", "Special", "Doll & Card", "Key item",
}
A.SERVERS = { [0] = "Delta", "Theta", "Lambda", "Sigma", "Omega" }
A.TOWNS = { [0] = "Mac Anu", "Dun Loireag", "Carmina Gadelica", "Fort Ouph", "Lia Fail" }
A.ELEMENTS = { Earth = 0, Water = 1, Fire = 2, Wood = 3, Thunder = 4, Darkness = 5 }

function A.shade(c, f, a)
  local r = math.min(255, ((c >> 16) & 255) * f) // 1
  local g = math.min(255, ((c >> 8) & 255) * f) // 1
  local b = math.min(255, (c & 255) * f) // 1
  return ((a or (c >> 24) & 255) << 24) | (r << 16) | (g << 8) | b
end

function A.alpha(c, a)
  a = math.max(0, math.min(1, a))
  return ((((c >> 24) & 255) * a // 1) << 24) | (c & 0xffffff)
end

-- ---------------------------------------------------------------- sizes and fonts

A.s = 1    -- the current window's scale (set by A.begin)
A.fade = 1 -- the current window's alpha

function A.k(title)
  local fit = math.min(game.screen.w / 16, game.screen.h / 9)
  return math.min(math.max(ui.scale(), fit / 100), fit / 72) * settings.scale * (title and ui.layout_scale(title) or 1)
end

function A.controller()
  local device, _, cursor = input.last_device()
  return device == "pad" and not cursor
end

function A.last_pad()
  local device, _, cursor, _, last = input.last_device()
  return last == "pad" or not last and (cursor or device == "pad")
end

local layout_pad
function A.pad()
  if ui.layout_mode() and layout_pad ~= nil then return layout_pad end
  local pad = settings.prompts == 2 or settings.prompts == 3 and A.controller()
  if ui.layout_mode() then layout_pad = pad end
  return pad
end

function A.font(size)
  ui.push_font(settings.font, (size or 15) * A.s)
end

function A.width(text, size)
  ui.push_font(settings.font, size)
  local w = ui.text_size(text)
  ui.pop_font()
  return w
end

function A.fit(text, width, size)
  local px = (size or 14) * A.s
  if A.width(text, px) <= width then return text end
  local left, right = 0, utf8.len(text) or 0
  local function prefix(n)
    return text:sub(1, utf8.offset(text, n + 1) - 1) .. "..."
  end
  while left < right do
    local mid = (left + right + 1) // 2
    if A.width(prefix(mid), px) <= width then left = mid else right = mid - 1 end
  end
  return prefix(left)
end

-- ---------------------------------------------------------------- textures

-- { file, w, h, corner (left [, right]) }
local TEX = {
  frame = { "tex/frame.png", 64, 64, 20 },
  panel = { "tex/panel.png", 64, 64, 10 }, slot = { "tex/slot.png", 32, 24, 6 },
  tab = { "tex/tab.png", 96, 24, 8, 26 },
  cursor = { "tex/cursor.png", 32, 24, 4 }, plate = { "tex/plate.png", 32, 24, 6 },
  plate_hot = { "tex/plate_hot.png", 32, 24, 6 },
}

-- A 9-slice; m (and mr, the right corners) in screen pixels.
function A.nine(dl, name, x0, y0, x1, y1, m, tint, mr)
  local t = TEX[name]
  x0, y0, x1, y1 = math.floor(x0 + 0.5), math.floor(y0 + 0.5), math.floor(x1 + 0.5), math.floor(y1 + 0.5)
  if x1 <= x0 or y1 <= y0 then return end
  m = math.floor(math.min(m or t[4], (x1 - x0) / 2, (y1 - y0) / 2))
  mr = math.floor(math.min(mr or (t[5] and m * t[5] / t[4]) or m, (x1 - x0) - m))
  local um, umr, vm = t[4] / t[2], (t[5] or t[4]) / t[2], t[4] / t[3]
  local xs, us = { x0, x0 + m, x1 - mr, x1 }, { 0, um, 1 - umr, 1 }
  local ys, vs = { y0, y0 + m, y1 - m, y1 }, { 0, vm, 1 - vm, 1 }
  if tint == nil then tint = A.alpha(0xffffffff, A.fade) end
  for j = 1, 3 do
    if ys[j + 1] > ys[j] then
      for i = 1, 3 do
        if xs[i + 1] > xs[i] then
          dl:image(t[1], xs[i], ys[j], xs[i + 1], ys[j + 1], tint, us[i], vs[j], us[i + 1], vs[j + 1])
        end
      end
    end
  end
end

function A.panel(dl, x0, y0, x1, y1)
  A.nine(dl, "panel", x0, y0, x1, y1, 8 * A.s)
end

-- A black plate: under numbers, bars and icons.
function A.well(dl, x0, y0, x1, y1)
  A.nine(dl, "slot", x0, y0, x1, y1, math.min(5 * A.s, (y1 - y0) / 2))
end

-- A navy plate (labels, buttons); hot: lit.
function A.plate(dl, x0, y0, x1, y1, hot)
  A.nine(dl, hot and "plate_hot" or "plate", x0, y0, x1, y1, math.min(5 * A.s, (y1 - y0) / 2))
end

-- HUD highlight.
function A.cursor(dl, x0, y0, x1, y1, a)
  A.nine(dl, "cursor", x0, y0, x1, y1, 4 * A.s, A.alpha(0xffffffff, (a or 1) * A.fade))
end

-- Outlined text (or shadowed); align nil, "center" or "right".
function A.text(dl, x, y, color, text, size, align, shadow_only)
  local px = (size or 14) * A.s
  if align then
    local tw = A.width(text, px)
    if align == "center" then x = x - tw / 2 else x = x - tw end
  end
  ui.push_font(settings.font, px)
  local o = A.alpha(A.C.outline, A.fade * (((color >> 24) & 255) / 255))
  local edge = math.max(1, math.floor(px / 20 + 0.5))
  if shadow_only then
    dl:text(x + edge, y + edge, o, text)
  else
    dl:text(x - edge, y, o, text)
    dl:text(x + edge, y, o, text)
    dl:text(x, y - edge, o, text)
    dl:text(x, y + edge, o, text)
    dl:text(x + edge, y + edge, o, text)
  end
  dl:text(x, y, A.alpha(color, A.fade * (((color >> 24) & 255) / 255)), text)
  ui.pop_font()
end

-- A window tab with slats beside it; returns its width.
function A.tab(dl, x, y, text, h, edge)
  local s = A.s
  h = h or 22 * s
  local w = A.width(text, 15 * s) + 21 * s + h
  A.nine(dl, "tab", x, y, x + w, y + h, 6 * s, nil, h * 26 / 24)
  A.text(dl, x + 10 * s, y + (h - 17 * s) / 2, A.C.text, text, 15)
  dl:image("tex/slats.png", x + w - 2 * s, edge, x + w - 2 * s + h * 38 / 24, y + h, A.alpha(0xffffffff, A.fade))
  return w
end

-- ---------------------------------------------------------------- the game's icons

local XW = "gcmn/XWINDOW.CCS"
-- Item category -> icon (ccGetItemIcon): 14x16 cells, 9 a row, from (0, 288).
local CAT_ICON = { [0] = 0, 3, 5, 6, 7, 1, 9, 12, 11, 13, 14, 15, 16, 17, 17, 8 }

local function cell(dl, n, cw, ch, cols, ox, oy, x0, y0, x1, y1, tint, crop)
  local u = ox + (n % cols) * cw
  local v = oy + (n // cols) * ch
  local bw, bh = x1 - x0, y1 - y0
  local ch2 = crop or ch
  local sc = math.min(bw / cw, bh / ch2)
  local w, h = cw * sc, ch2 * sc
  local x, y = x0 + (bw - w) / 2, y0 + (bh - h) / 2
  dl:game_image(XW, "TEX_xicon00", x, y, x + w, y + h, tint or A.alpha(0xffffffff, A.fade),
    u / 128, v / 512, (u + cw) / 128, (v + ch2) / 512)
end

function A.item_icon(dl, category, x0, y0, x1, y1, tint)
  cell(dl, CAT_ICON[category or 15] or 17, 14, 16, 9, 0, 288, x0, y0, x1, y1, tint)
end

-- A class's icon: its weapon category's.
function A.job_icon(dl, job, x0, y0, x1, y1, tint)
  cell(dl, CAT_ICON[job or 0] or 0, 14, 16, 9, 0, 288, x0, y0, x1, y1, tint)
end

-- Earth ... Darkness, Spirit, Body: 14x16 from (0, 320).
function A.element_icon(dl, n, x0, y0, x1, y1, tint)
  cell(dl, n, 14, 16, 9, 0, 320, x0, y0, x1, y1, tint)
end

-- Conditions: 32x32 cells, 4 a row (the figure in the top 22 rows), else a glyph.
function A.condition_icon(dl, d, x0, y0, x1, y1)
  if d[5] then
    cell(dl, d[5], 32, 32, 4, 0, 0, x0, y0, x1, y1, nil, 22)
  else
    local cx, cy, r = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2
    dl:circle_filled(cx, cy, r * 0.9, A.alpha(d[4] and 0xff1e6a40 or 0xff6a1e28, A.fade))
    dl:circle(cx, cy, r * 0.9, A.alpha(d[4] and A.C.good or A.C.bad, A.fade), 1.5)
    A.text(dl, cx, cy - r * 0.55, A.C.text, d[2]:sub(1, 2):upper(), r * 0.95 / A.s, "center", true)
  end
end

local function window_icon(dl, x, y, w, h, u, v, tw, th, tint)
  dl:game_image(XW, "TEX_xwindo00", x, y, x + w, y + h, tint,
    u / 256, v / 256, (u + tw) / 256, (v + th) / 256)
end

local families = { "auto", "playstation", "xbox", "nintendo", "generic" }
local controls = {
  a = "cross", b = "circle", x = "square", y = "triangle", dpup = "up", dpdown = "down", dpleft = "left", dpright = "right",
  leftshoulder = "l1", rightshoulder = "r1", lefttrigger = "l2", righttrigger = "r2", leftstick = "l3", rightstick = "r3", back = "select", start = "start",
}
local faces = { circle = 0, triangle = 1, square = 2, cross = 3 }
local directions = { right = 0, down = 1, left = 2, up = 3 }
local shoulders = { l1 = 0, l2 = 1, r1 = 2, r2 = 3 }
local labels = {
  xbox = { "B", "Y", "X", "A", "LB", "LT", "RB", "RT" },
  nintendo = { "A", "X", "Y", "B", "L", "ZL", "R", "ZR" },
  playstation = { [5] = "L1", [6] = "L2", [7] = "R1", [8] = "R2" },
}
local colors = { 0xffff7962, 0xffffd955, 0xff69baff, 0xff84eb8d }
local diamond = { { 1, 0 }, { 0, -1 }, { -1, 0 }, { 0, 1 } }

function A.pad_icon(dl, x, y, h, key, physical)
  if key == "then" then
    dl:triangle_filled(x + h * 0.22, y + h * 0.23, x + h * 0.6, y + h * 0.5, x + h * 0.22, y + h * 0.77, A.alpha(A.C.cyan, A.fade))
    return 0.8 * h
  end
  local _, detected = input.last_device()
  local family = families[settings.glyphs]
  if family == "auto" then family = detected or "playstation" end
  if not labels[family] then family = "generic" end
  if not physical and key ~= "dpad" then
    local binding = input.bindings(key)
    key = binding and controls[binding.pad[1]] or key
  end
  local white = A.alpha(0xfff6fbff, A.fade)
  local face, direction, shoulder = faces[key], directions[key], shoulders[key]
  local stick = key == "l3" or key == "r3"
  local tile = shoulder and 1 or stick and 3 or direction and 4 + direction or key == "dpad" and 8 or 0
  local w = shoulder and 2 * h or h
  local cx, cy = x + w / 2, y + h * 0.407
  dl:image("tex/buttons.png", x, y, x + w, y + h, A.alpha(0xffffffff, A.fade), tile / 9, 0, (tile + w / h) / 9, 1)
  if stick then
    A.text(dl, x + h, y + h * 0.2, A.C.text, key == "l3" and "L" or "R", h * 0.76 / A.s, "center")
    return 1.37 * h
  elseif direction then
    local a = direction * math.pi / 2
    local dx, dy = math.cos(a) * h, math.sin(a) * h
    dl:triangle_filled(cx + dx * 0.21, cy + dy * 0.21, cx - dx * 0.14 - dy * 0.21, cy - dy * 0.14 + dx * 0.21,
      cx - dx * 0.14 + dy * 0.21, cy - dy * 0.14 - dx * 0.21, white)
  elseif key == "start" or key == "select" then
    if family == "nintendo" then
      dl:rect_filled(cx - h * 0.29, cy - h * 0.06, cx + h * 0.29, cy + h * 0.06, white)
      if key == "start" then dl:rect_filled(cx - h * 0.06, cy - h * 0.24, cx + h * 0.06, cy + h * 0.24, white) end
    elseif key == "select" then
      for index = 0, 1 do
        local bx, by = x + h * (0.2 + index * 0.18), y + h * (0.18 + index * 0.16)
        dl:rect(bx, by, bx + h * 0.4, by + h * 0.3, white, 0, h * 0.06)
      end
    elseif family == "playstation" then
      dl:triangle_filled(x + h * 0.35, cy - h * 0.24, x + h * 0.77, cy, x + h * 0.35, cy + h * 0.24, white)
    else
      for index = -1, 1 do
        local by = cy + index * h * 0.16
        dl:rect_filled(x + h * 0.24, by - h * 0.04, x + h * 0.76, by + h * 0.04, white)
      end
    end
  elseif face and family == "generic" then
    for index, delta in ipairs(diamond) do
      local on = index == face + 1
      dl:circle_filled(cx + delta[1] * h * 0.25, cy + delta[2] * h * 0.218, (on and 0.135 or 0.082) * h, on and white or A.alpha(0xff8e9399, A.fade))
    end
  elseif face and family == "playstation" then
    local r, t = h * 0.22, h * 0.074
    if key == "circle" then
      dl:circle(cx, cy, r, A.alpha(0xffff8147, A.fade), t)
    elseif key == "square" then
      dl:rect(cx - r, cy - r, cx + r, cy + r, A.alpha(0xffeda5da, A.fade), 0, t)
    elseif key == "triangle" then
      local green = A.alpha(0xff49c9a2, A.fade)
      dl:line(cx, cy - r, cx - r * 1.2, cy + r, green, t)
      dl:line(cx, cy - r, cx + r * 1.2, cy + r, green, t)
      dl:line(cx - r * 1.2, cy + r, cx + r * 1.2, cy + r, green, t)
    else
      local blue = A.alpha(0xff84a3db, A.fade)
      dl:line(cx - r, cy - r, cx + r, cy + r, blue, t)
      dl:line(cx + r, cy - r, cx - r, cy + r, blue, t)
    end
  elseif face or shoulder then
    local label = (labels[family] or labels.playstation)[face and face + 1 or 5 + shoulder]
    local color = family == "xbox" and face and colors[face + 1] or A.C.text
    A.text(dl, cx, y - 0.035 * h, color, label, h * 0.79 / A.s, "center", true)
  end
  return w
end

function A.prompt(dl, x, y, h, key, pad, physical)
  if pad then
    if type(key) ~= "table" then return A.pad_icon(dl, x, y, h, key, physical) end
    local width = 0
    for _, button in ipairs(key) do width = width + A.pad_icon(dl, x + width, y, h, button, physical) + 2 * A.s end
    return width
  end
  local s = A.s
  local tw = A.width(key, h * 0.68)
  local w = math.max(h, tw + 8 * s)
  dl:rect_filled(x, y, x + w, y + h, A.alpha(0xffe8f4f8, A.fade), 3 * s)
  dl:rect_filled(x, y + h - 2 * s, x + w, y + h, A.alpha(0xff8aa4b0, A.fade), 3 * s)
  ui.push_font(settings.font, h * 0.68)
  dl:text(x + (w - tw) / 2, y + h * 0.1, A.alpha(0xff10202a, A.fade), key)
  ui.pop_font()
  return w
end

-- A hint bar: { { kbm key, pad key, "words" }, ... }; a pad key may be a game action ("cancel").
local ACTIONS = {}
for _, a in ipairs(input.actions()) do ACTIONS[a] = true end

function A.hints(list, core)
  local s = A.s
  if not settings.context_hints and not core then ui.dummy(1, 18 * s) return end
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local h = 18 * s
  local cx, pad = x, A.pad()
  for _, it in ipairs(list) do
    local key = it[pad and 2 or 1]
    if key and key ~= "" then
      if cx > x then cx = cx + 16 * s end
      if pad and ACTIONS[key] then key = input.button(key) or key end
      cx = cx + A.prompt(dl, cx, y, h, key, pad, it.physical) + 5 * s
      A.text(dl, cx, y + 1 * s, A.C.dim, it[3], 13, nil, true)
      cx = cx + A.width(it[3], 13 * s)
    end
  end
  ui.dummy(math.max(1, cx - x), h)
end

-- A bubble in the skill kind's colour with its glyph.
function A.skill_icon(dl, kind, x0, y0, x1, y1, dim)
  local k = A.KIND[kind] or A.KIND.attack
  local col = dim and A.shade(k[2], 0.45) or k[2]
  dl:image("tex/bubble.png", x0, y0, x1, y1, A.alpha(col, A.fade))
  A.glyph(dl, kind, (x0 + x1) / 2, (y0 + y1) / 2 + (y1 - y0) * 0.04, (x1 - x0) * 0.3, A.alpha(dim and 0xffb0b0b0 or 0xffffffff, A.fade))
end

function A.glyph(dl, kind, cx, cy, r, col)
  local t = math.max(1.5, r * 0.2)
  local shadow = A.alpha(0x90002030, A.fade)
  local function line(x1, y1, x2, y2, w)
    dl:line(x1 + 1, y1 + 1, x2 + 1, y2 + 1, shadow, w or t)
    dl:line(x1, y1, x2, y2, col, w or t)
  end
  if kind == "attack" then
    line(cx - r, cy + r, cx + r, cy - r)
    line(cx - r * 0.75, cy + r * 0.05, cx - r * 0.05, cy + r * 0.75)
  elseif kind == "magic" then
    dl:poly_filled({ cx, cy - r * 1.1, cx + r * 0.28, cy, cx, cy + r * 1.1, cx - r * 0.28, cy }, col)
    dl:poly_filled({ cx - r * 1.1, cy, cx, cy - r * 0.28, cx + r * 1.1, cy, cx, cy + r * 0.28 }, col)
  elseif kind == "recovery" then
    dl:rect_filled(cx - r * 0.28, cy - r, cx + r * 0.28, cy + r, col)
    dl:rect_filled(cx - r, cy - r * 0.28, cx + r, cy + r * 0.28, col)
  elseif kind == "strengthen" then
    dl:triangle_filled(cx, cy - r, cx + r, cy, cx - r, cy, col)
    dl:rect_filled(cx - r * 0.35, cy, cx + r * 0.35, cy + r, col)
  elseif kind == "weaken" then
    dl:triangle_filled(cx - r, cy, cx + r, cy, cx, cy + r, col)
    dl:rect_filled(cx - r * 0.35, cy - r, cx + r * 0.35, cy, col)
  else -- data_drain
    local pts = {}
    for i = 0, 5 do
      local a = math.pi / 6 + i * math.pi / 3
      pts[#pts + 1] = cx + math.cos(a) * r
      pts[#pts + 1] = cy + math.sin(a) * r
    end
    dl:poly(pts, col, true, t)
    dl:circle_filled(cx, cy, r * 0.3, col)
  end
end

-- An image cut to a circle in horizontal strips: draw(xa, ya, xb, yb, ua, va, ub, vb).
function A.circle_strips(cx, cy, r, u0, v0, u1, v1, draw, n)
  n = n or 28
  for i = 0, n - 1 do
    local ya, yb = -r + 2 * r * i / n, -r + 2 * r * (i + 1) / n
    local center = (ya + yb) / 2
    local hw = math.sqrt(math.max(0, r * r - center * center))
    local fx0, fx1 = (r - hw) / (2 * r), (r + hw) / (2 * r)
    local fy0, fy1 = (ya + r) / (2 * r), (yb + r) / (2 * r)
    draw(cx - hw, cy + ya, cx + hw, cy + yb,
      u0 + (u1 - u0) * fx0, v0 + (v1 - v0) * fy0, u0 + (u1 - u0) * fx1, v0 + (v1 - v0) * fy1)
  end
end

-- A face in a ring, as the game's party panel.
function A.portrait(dl, c, cx, cy, r)
  dl:circle_filled(cx, cy, r, A.alpha(0xff012237, A.fade))
  local p = c.portrait
  if p then
    if settings.stock_portraits and p.face then p = p.face end
    local tint = A.alpha(c.dead and 0xff707070 or 0xffffffff, A.fade)
    local u0, v0, u1, v1 = p.u0, p.v0, p.u1, p.v1
    if not p.rendered then
      -- The stock mask is centred at (43, 47) with a flat top at row 12.
      u0, v0, u1, v1 = 7 / 128, 12 / 128, 79 / 128, 84 / 128
      dl:circle_filled(cx, cy, r - 2, tint)
    end
    A.circle_strips(cx, cy, r - 2, u0, v0, u1, v1, function(xa, ya, xb, yb, ua, va, ub, vb)
      dl:game_image(p.file, p.texture, xa, ya, xb, yb, tint, ua, va, ub, vb)
    end)
  elseif c.job then
    A.job_icon(dl, c.job, cx - r * 0.55, cy - r * 0.55, cx + r * 0.55, cy + r * 0.55)
  end
  local e = r * 0.12
  dl:image("tex/ring.png", cx - r - e, cy - r - e, cx + r + e, cy + r + e, A.alpha(0xffffffff, A.fade))
end

-- ---------------------------------------------------------------- bars

-- The trail behind a bar where health was lost: waits, then drains to the bar.
local trails = {}

local function trail(key, frac)
  if not settings.ghost or not key then return frac end
  local now = ui.time()
  local t = trails[key]
  if not t then
    trails[key] = { v = frac, since = now }
    return frac
  elseif frac >= t.v then
    t.v, t.since = frac, now
  elseif now - t.since > 0.45 then
    t.v = math.max(frac, t.v - ui.delta_time() * 0.5)
  end
  return t.v
end

-- Glass gauge with a delayed damage trail.
function A.bar(dl, x, y, w, h, frac, colors, key)
  frac = math.max(0, math.min(1, frac or 0))
  local p = math.max(1, math.floor(1.5 * A.s + 0.5))
  A.well(dl, x - p, y - p, x + w + p, y + h + p)
  local ghost = trail(key, frac)
  local x0, y0, iw, ih = x + p * 0.5, y + p * 0.5, w - p, h - p
  if ghost > frac then
    dl:rect_filled(x0, y0, x0 + iw * ghost, y0 + ih, A.alpha(0xfffff0d8, 0.7 * A.fade))
  end
  if frac > 0 then
    local fw = iw * frac
    local lit, dark = A.alpha(colors[1], A.fade), A.alpha(colors[2], A.fade)
    dl:rect_gradient(x0, y0, x0 + fw, y0 + ih, lit, lit, dark, dark)
    local rim = A.alpha(0x98ffffff, A.fade)
    dl:rect_gradient(x0, y0, x0 + fw, y0 + ih * 0.45, rim, rim, 0x17ffffff, 0x17ffffff)
  end
end

function A.short(n)
  n = n or 0
  if n >= 1000000 then return string.format("%.1fm", n / 1000000) end
  if n >= 10000 then return string.format("%.1fk", n / 1000) end
  return tostring(math.floor(n))
end

function A.amount(v, max)
  local pct = max > 0 and math.floor(v * 100 / max + 0.5) or 0
  if settings.numbers == 2 then return pct .. "%" end
  if settings.numbers == 3 then return A.short(v) end
  if settings.numbers == 4 then return A.short(v) .. "  (" .. pct .. "%)" end
  return A.short(v) .. " / " .. A.short(max)
end

function A.capacity_color(used, limit)
  return used >= limit and A.C.bad or used >= limit * 0.9 and A.C.number or A.C.dim
end

-- Condition timers count game updates (60 a second): "45s", "3m".
-- The game counts 30 a second.
function A.seconds(t)
  local s = math.ceil(t / 30)
  if s >= 60 then return math.ceil(s / 60) .. "m" end
  return s .. "s"
end

-- Darkens the part of a condition's time that's gone.
function A.sweep(dl, x0, y0, x1, y1, left)
  if left >= 1 then return end
  local cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
  local r = (x1 - x0) * 0.5
  local gone = (1 - math.max(0, left)) * math.pi * 2
  local steps = math.max(2, math.ceil(gone / 0.3))
  local px, py
  for i = 0, steps do
    local a = -math.pi / 2 + gone * i / steps
    local x, y = cx + math.cos(a) * r, cy + math.sin(a) * r
    if px then dl:triangle_filled(cx, cy, px, py, x, y, A.alpha(0x90000810, A.fade)) end
    px, py = x, y
  end
end

function A.condition_frame(dl, d, x, y, size, left)
  A.well(dl, x, y, x + size, y + size)
  A.condition_icon(dl, d, x + 2, y + 2, x + size - 2, y + size - 2)
  if left then A.sweep(dl, x + 1, y + 1, x + size - 1, y + size - 1, left) end
  dl:rect(x, y, x + size, y + size, A.alpha(d[4] and A.C.good or A.C.bad, 0.85 * A.fade), 3 * A.s, 1)
end

-- ---------------------------------------------------------------- windows

-- ImGui's widgets in the game's colours.
local COLORS = {
  { "window_bg", 0xe01e3843 }, { "child_bg", 0x00000000 }, { "popup_bg", 0xf20a2e43 },
  { "border", 0xff63879e }, { "border_shadow", 0x00000000 }, { "text", 0xfff4f8fa },
  { "text_disabled", 0xff7f98a8 }, { "frame_bg", 0xe0000000 }, { "frame_bg_hovered", 0xe00a2e43 },
  { "frame_bg_active", 0xe014535d }, { "title_bg", 0xf0142c39 }, { "title_bg_active", 0xf029455a },
  { "title_bg_collapsed", 0xc0142c39 }, { "menu_bar_bg", 0xe0142c39 }, { "scrollbar_bg", 0x00000000 },
  { "scrollbar_grab", 0xc0446878 }, { "scrollbar_grab_hovered", 0xff63879e }, { "scrollbar_grab_active", 0xff089ba3 },
  { "check_mark", 0xff60ff9f }, { "slider_grab", 0xff63879e }, { "slider_grab_active", 0xff089ba3 },
  { "button", 0xf00a2e43 }, { "button_hovered", 0xf014535d }, { "button_active", 0xff089ba3 },
  { "header", 0xe014535d }, { "header_hovered", 0xc014535d }, { "header_active", 0xff089ba3 },
  { "separator", 0xa063879e }, { "resize_grip", 0x00000000 }, { "resize_grip_hovered", 0x80089ba3 },
  { "tab", 0xe0142c39 }, { "tab_hovered", 0xf014535d }, { "table_header_bg", 0xe0142c39 },
  { "table_border_strong", 0xa063879e }, { "table_border_light", 0x50446878 },
  { "table_row_bg", 0x00000000 }, { "table_row_bg_alt", 0x18638798 }, { "plot_histogram", 0xff60ff9f },
  { "drag_drop_target", 0xffffeb96 }, { "nav_cursor", 0xff77ecff }, { "text_selected_bg", 0x80089ba3 },
}

local VARS = 18

function A.push_style()
  for _, c in ipairs(COLORS) do ui.push_style_color(c[1], c[2]) end
  local s = A.s
  ui.push_style_var("alpha", math.max(0.05, A.fade))
  ui.push_style_var("window_rounding", 5 * s)
  ui.push_style_var("window_border_size", 1)
  ui.push_style_var("child_rounding", 3 * s)
  ui.push_style_var("popup_rounding", 4 * s)
  ui.push_style_var("popup_border_size", 1)
  ui.push_style_var("frame_rounding", 3 * s)
  ui.push_style_var("frame_border_size", 1)
  ui.push_style_var("grab_rounding", 3 * s)
  ui.push_style_var("scrollbar_rounding", 3 * s)
  ui.push_style_var("scrollbar_size", 11 * s)
  ui.push_style_var("tab_rounding", 4 * s)
  ui.push_style_var("window_padding", 12 * s, 10 * s)
  ui.push_style_var("frame_padding", 8 * s, 4 * s)
  ui.push_style_var("item_spacing", 8 * s, 5 * s)
  ui.push_style_var("item_inner_spacing", 6 * s, 4 * s)
  ui.push_style_var("cell_padding", 6 * s, 3 * s)
  ui.push_style_var("window_title_align", 0.5, 0.5)
end

function A.pop_style()
  ui.pop_style_var(VARS)
  ui.pop_style_color(#COLORS)
end

-- A themed window; pair with A.finish(). o: { panel = false, header = "tab text", fade = 0-1 }.
local stack = {}

function A.begin(title, opts, o)
  o = o or {}
  A.s = o.scale or A.k(title)
  A.fade = o.fade or 1
  A.push_style()
  A.font()
  opts = opts or {}
  opts.no_background = true
  opts.no_nav = not opts.menu
  local open = ui.begin_window(title, opts)
  stack[#stack + 1] = { s = A.s, fade = A.fade, title = title, menu = opts.menu, open = open }
  if open and o.panel ~= false then
    local x, y = ui.window_pos()
    local w, h = ui.window_size()
    local dl = ui.draw_list()
    local top = o.header and 12 * A.s or 0
    A.panel(dl, x, y + top, x + w, y + h)
    if o.header then
      ui.drag_header(24 * A.s)
      A.tab(dl, x + 6 * A.s, y, o.header, 24 * A.s, y + top)
      ui.dummy(1, 16 * A.s)
    end
  end
  return open
end

local frame, last, language = 0, {}
local bars, tick = {}, 0
local item_infos, skill_infos = {}, {}

on("frame", function()
  frame = frame + 1
  tick = math.floor(ui.time() * 30)
  for key, bar in pairs(bars) do
    if bar.frame < frame - 1 then bars[key] = nil end
  end
  A.cursor_inline = false
  if not ui.layout_mode() then layout_pad = nil end
  if language ~= game.language then
    language, item_infos, skill_infos = game.language, {}, {}
  end
end)

function A.sheet(title, width, height)
  local id = "Aero: " .. title
  local sc = game.screen
  local s = math.min(A.k(id), (sc.w - 12) / width, (sc.h - 12) / height)
  local focus = last[id] ~= frame - 1
  last[id] = frame
  local x, y = A.at(0.5, title == "Personal" and settings.hotbar and 0.425 or 0.5)
  if title == "Personal" and settings.hotbar and ui.layout_scale(id) == 1 then
    local stack, side = A.layout_bars(true)
    local bottom = sc.y + sc.h * 0.988 - stack
    s = math.min(s, (sc.w - side - 12) / width, (bottom - sc.y - 8) / height)
    x = math.max(x, sc.x + side + 6 + width * s / 2)
    y = math.min(y, bottom - height * s / 2)
  end
  ui.set_next_window_pos(x - width * s / 2, math.max(sc.y + 2, y - height * s / 2), "always")
  ui.set_next_window_size(width * s, height * s, "always")
  local opts = { no_title = true, no_resize = true, no_saved = true, menu = true, focus = focus, no_scroll = title == "Personal" }
  if not A.begin(id, opts, { scale = s, panel = false }) then return false end
  ui.drag_header(31 * s)
  local dl = ui.draw_list()
  x, y = ui.window_pos()
  local w, h = ui.window_size()
  A.nine(dl, "frame", x, y + 10 * s, x + w, y + h, 20 * s)
  local right, bottom = x + w - 4 * s, y + h - 5 * s
  dl:rect_gradient(x + 5 * s, y + 31 * s, right, y + 67 * s, 0x292a9cff, 0x3235e2fa, 0x0023a8ed, 0x000475ca)
  dl:rect_gradient(x + 5 * s, bottom - 42 * s, right, bottom, 0x0023a8ed, 0x000475ca, 0x4010bccb, 0x361481d7)
  for index = 1, 3 do
    local cx = right - (13 + 42 * index) * s
    local cy = bottom - (17 + index * index * 6) * s
    local r = (index == 2 and 42 or 17) * s
    dl:image("tex/bubble.png", cx - r, cy - r, cx + r, cy + r, 0x3878edff)
  end
  A.tab(dl, x + 7 * s, y + 2 * s, title:upper(), 27 * s, y + 10 * s)
  ui.set_cursor_pos(12 * s, 38 * s)
  return true
end

A.context = {}

function A.finish()
  local window = stack[#stack]
  if window.open and not ui.layout_mode() and ui.begin_context() then
    local title = window.title
    ui.text_colored(A.C.cyan, (title:gsub("^Aero: ", "")))
    ui.separator()
    ui.set_next_item_width(200 * A.s)
    local changed, scale = ui.slider("Scale", ui.layout_scale(title), 0.5, 3, "%.2fx")
    if changed then ui.set_layout_scale(title, scale) end
    if ui.menu_item("Reset position and scale") then ui.clear_layout(title) end
    if not window.menu and ui.menu_item("Edit HUD") then ui.set_layout_mode(true) end
    if A.context[title] then
      ui.separator()
      A.context[title]()
    end
    ui.end_context()
  end
  ui.end_window()
  ui.pop_font()
  A.pop_style()
  table.remove(stack)
  local top = stack[#stack]
  A.s, A.fade = top and top.s or 1, top and top.fade or 1
end

-- A point of the picture, in fractions of it.
function A.at(fx, fy)
  local sc = game.screen
  return sc.x + sc.w * fx, sc.y + sc.h * fy
end

-- ---------------------------------------------------------------- widgets

-- Personal's three-part selection strip in XWINDOW.
local function strip(dl, x, y, w, h, alpha)
  local cap = math.min(16 * A.s, w / 2)
  local tint = A.alpha(0xffffffff, alpha / 128 * A.fade)
  window_icon(dl, x, y, cap, h, 96, 96, 16, 20, tint)
  if w > 2 * cap then window_icon(dl, x + cap, y, w - 2 * cap, h, 112, 96, 16, 20, tint) end
  window_icon(dl, x + w - cap, y, cap, h, 128, 96, 16, 20, tint)
end

local wings = {}
local list_id

local function feather(dl, x, y, h, alpha)
  local s = A.s
  local size = math.min((list_id and 16 or 20) * s, h)
  local wx, wy = ui.window_pos()
  local scope = stack[#stack].title
  local reset = wings.window ~= scope or wings.list ~= list_id or wings.frame ~= frame - 1
  wings.window, wings.list, wings.frame = scope, list_id, frame
  local offset = (alpha > 96 and alpha / 10 or alpha / 12 - 4) * size / 20
  local tx = math.max((list_id and 6 or 1) * s, x - wx - 0.58 * size + offset * 0.45)
  local ty = math.max(s, y - wy - size / 2 + offset)
  local dt = ui.delta_time() * 30
  local lead, trail = 1 - (1 - 2 / 4.5) ^ dt, 1 - 0.15 ^ dt
  for i = 5, 0, -1 do
    local wing = wings[i]
    if reset then
      wing = { x = tx, y = ty }
      wings[i] = wing
    else
      local px, py = tx, ty
      if i > 0 then
        local prev = wings[i - 1]
        px = prev.x + (tx - prev.x) / (10 - i)
        py = prev.y + (ty - prev.y) / (10 - i)
      end
      local k = i == 0 and lead or trail
      wing.x, wing.y = wing.x + (px - wing.x) * k, wing.y + (py - wing.y) * k
    end
    local shade = 255 - 16 * i
    local tint = A.alpha(0xff000000 | shade * 0x010101, A.fade * (i == 0 and 1 or (6 - i) / 16))
    -- A solid strip touches the feather. Sample at texel centers.
    window_icon(dl, wx + wing.x, wy + wing.y, size, size, 160.5, 48.5, 15, 15, tint)
  end
end

-- DispSelectCursol pulses on 30 Hz ticks. Each previous row fades independently.
local function selection(key, active)
  local bar = bars[key]
  if active and not (bar and bar.active) then
    bar = { alpha = 128, tick = tick }
    bars[key] = bar
  end
  if not bar then return 0 end
  local a = bar.alpha
  for _ = math.max(bar.tick + 1, tick - 37), tick do
    if active then
      a = a < 48 and 96 or a - math.max(1, (a - 32) // 16)
    else
      a = a - math.max(4, a // 8)
      if a < 8 then bars[key] = nil return 0 end
    end
  end
  bar.tick, bar.frame, bar.alpha, bar.active = tick, frame, a, active
  return a
end

local function menu_item(id, w, h, selected, button)
  local x, y = ui.cursor_screen_pos()
  local left, top = ui.cursor_pos()
  local window = stack[#stack]
  local menu = window.menu
  if menu then ui.push_style_color("nav_cursor", 0) end
  local clicked = ui.invisible_button(id, w, h)
  if menu then ui.pop_style_color() end
  local mouse = input.last_device() == "mouse"
  local hovered = ui.is_item_hovered() or not mouse and ui.is_item_focused()
  local dl = ui.draw_list()
  if button and ui.is_item_active and ui.is_item_active() then
    A.well(dl, x, y, x + w, y + h)
  elseif button and not menu then
    if selected then A.cursor(dl, x, y, x + w, y + h) else A.plate(dl, x, y, x + w, y + h, hovered) end
  else
    -- Repeated row IDs use their position in the list, independent of scrolling.
    local key = table.concat({ window.title, list_id or "", id, left, top }, "/")
    local active = hovered or not menu and selected and not mouse
    local alpha = selection(key, active)
    if button and not selected then A.plate(dl, x, y, x + w, y + h, hovered and mouse) end
    if selected and not active then alpha = math.max(alpha, 64) end
    if alpha > 0 then strip(dl, x, y, w, h, alpha) end
    if active and wings.frame ~= frame then feather(dl, x, y, h, alpha) end
  end
  return clicked, hovered, x, y
end

-- A plate button (pad-navigable); returns clicked, hovered.
-- selected is a persistent choice. primary marks the main action.
function A.button(id, label, w, h, o)
  o = o or {}
  local s = A.s
  local dl = ui.draw_list()
  local clicked, hovered, x, y
  if o.disabled then
    x, y = ui.cursor_screen_pos()
    ui.dummy(w, h)
    A.well(dl, x, y, x + w, y + h)
    hovered = ui.is_item_hovered()
  else
    clicked, hovered, x, y = menu_item(id, w, h, o.selected, true)
    if o.primary then dl:rect(x, y, x + w, y + h, A.alpha(A.C.cyan, 0.68), 4 * s, s) end
  end
  local tx = x + w / 2
  if o.icon then
    local is = h - 8 * s
    o.icon(dl, x + 6 * s, y + 4 * s, x + 6 * s + is, y + 4 * s + is)
    tx = tx + is / 2 + 2 * s
  end
  if label and label ~= "" then
    local size = o.size or 15
    local space = w - (o.icon and h + 6 * s or 8 * s)
    local color = o.disabled and A.C.faint or o.color or o.primary and A.C.cyan or A.C.text
    A.text(dl, tx, y + (h - size * s * 1.15) / 2, color, A.fit(label, space, size), size, "center", true)
  end
  return clicked, hovered
end

-- A square button with a glyph, draw(dl, cx, cy, r); active: what it opens is on.
function A.icon_button(id, size, draw, active)
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button(id, size, size)
  local hovered = ui.is_item_hovered() or input.last_device() ~= "mouse" and ui.is_item_focused()
  local dl = ui.draw_list()
  if active then A.cursor(dl, x, y, x + size, y + size) else A.plate(dl, x, y, x + size, y + size, hovered) end
  draw(dl, x + size / 2, y + size / 2, size * 0.28)
  return clicked, hovered
end

-- A list row; returns clicked, hovered (or pad-focused), x, y.
function A.row(id, w, h, selected)
  return menu_item(id, w, h, selected)
end

-- Keep room for the feather inside the child clip. Only visible rows need item data.
function A.scroll(id, list, width, rows, draw, target, stride, wrap)
  local inset = 17 * A.s
  stride = stride or 35 * A.s
  local first, last, focus = ui.begin_list("##list" .. id, width, rows, #list, stride, target, wrap)
  local w = ui.content_region_avail() - inset
  local chosen
  list_id = id
  for index = first, last do
    ui.set_cursor_pos(inset, (index - 1) * stride)
    ui.push_id(index)
    if index == focus then ui.focus_next() end
    if draw(list[index], index, w, stride - 5 * A.s) then chosen = list[index] end
    ui.pop_id()
  end
  list_id = nil
  ui.end_child()
  return chosen
end

-- A fixed-size window's footer, pinned to the bottom: the hints, then the cursor placed for
-- buttons bw wide at the right.
function A.footer(hints, bw)
  local s = A.s
  local _, wh = ui.window_size()
  local _, cy = ui.cursor_pos()
  ui.set_cursor_pos(12 * s, math.max(cy, wh - 48 * s))
  ui.separator()
  local controls = settings.context_hints and A.cursor_controls()
  if controls and ui.content_region_avail() - bw >= 456 * s then
    local x, y = ui.cursor_screen_pos()
    A.draw_controls(ui.draw_list(), controls, x, y, s * 0.86)
    ui.dummy(440 * s, 18 * s)
    A.cursor_inline = true
  else
    A.hints(hints)
  end
  ui.same_line()
  local avail = ui.content_region_avail()
  if avail > bw + 9 * s then
    ui.dummy(avail - bw - 9 * s, 1)
    ui.same_line()
  end
end

-- fn's items at screen point x, y; the cursor goes back after.
function A.over(x, y, fn)
  local ex, ey = ui.cursor_pos()
  local wx, wy = ui.window_pos()
  ui.set_cursor_pos(x - wx, y - wy)
  fn()
  ui.set_cursor_pos(ex, ey)
  ui.dummy(0, 0)
end

-- A section title over a fading line.
function A.section(text)
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local w = ui.content_region_avail()
  local s = A.s
  A.text(dl, x, y, A.C.cyan, text:upper(), 12, nil, true)
  local lx = x + A.width(text:upper(), 12 * s) + 8 * s
  dl:rect_gradient(lx, y + 8 * s, x + w, y + 9 * s, A.alpha(0xff63879e, A.fade), 0x00000000, 0x00000000, A.alpha(0xff63879e, A.fade))
  ui.dummy(w, 17 * s)
end

function A.tip_begin()
  if not ui.begin_tooltip() then return false end
  ui.push_font(settings.font, 14 * A.k())
  ui.push_text_wrap(300 * A.k())
  return true
end

function A.tip_end()
  ui.pop_text_wrap()
  ui.pop_font()
  ui.end_tooltip()
end

function A.tip_title(text, color)
  ui.push_font(settings.font, 17 * A.s)
  ui.text_colored(color or A.C.cyan, text)
  ui.pop_font()
end

-- ---------------------------------------------------------------- the game

function A.find(key)
  if not key or not game.valid then return nil end
  for _, c in ipairs(game.party) do if c.key == key then return c end end
  for _, c in ipairs(game.enemies) do if c.key == key then return c end end
  if game.target and game.target.key == key then return game.target end
  return nil
end

function A.is_party(key)
  for _, c in ipairs(game.party or {}) do if c.key == key then return true end end
  return false
end

function A.name_color(c)
  return A.JOB_COLORS[c.job] or A.is_party(c.key) and A.C.text or 0xffffb0a0
end

function A.hp_colors(c)
  if not A.is_party(c.key) then
    return c.protect_break and A.C.pb or A.C.enemy
  end
  local f = c.hp / math.max(1, c.hp_max)
  if f <= 0.25 then return { 0xffff9a78, 0xffd83a2a } end
  if f <= 0.5 then return { 0xffffe890, 0xffd8a030 } end
  return A.C.hp
end

on("frame", function()
  local current = menu.current()
  A.aura_open = current and current.id == "aura_settings" and not ui.layout_mode()
end)

-- In The World outside event scenes (as the game's HUD); always in layout mode.
function A.in_world()
  if ui.layout_mode() then return game.valid end
  return not A.aura_open and game.mode == "world" and not game.cutscene and game.place and game.place.kind ~= "none"
end

-- The game's own menu or a message is up: the bottom of the HUD steps back.
function A.busy()
  local m = menu.current()
  return (m and not A.replaced[m.id]) or game.dialog ~= nil
end

function A.personal_page(m)
  local d = game.dialog
  return settings.hub and m and m.id == "personal" and (m.page == "main" or m.page == "key_items")
    and not (d and (d.waiting or d.kind == "narration"))
end

A.replaced = {}
A.open = {}

function A.menu(id, visible)
  if (A.replaced[id] or false) == visible then return end
  if visible then menu.replace(id) else menu.release(id) end
  A.replaced[id] = visible
end

function A.act(action, ...)
  local ok, reason = menu.act(action, ...)
  if not ok then A.refused(action, reason) end
  return ok
end

function A.place_name(p)
  p = p or game.place
  if not p or p.kind == "none" then return "", "" end
  local server = (A.SERVERS[p.server] or "?") .. " Server"
  if p.kind == "town" then return A.TOWNS[p.server] or "Root Town", server end
  if p.kind == "field" then return "Field" .. (p.level and p.level > 0 and ("  Lv " .. p.level) or ""), server end
  return "Dungeon  B" .. ((p.floor or 0) + 1) .. "F", server
end

-- Item and skill info, cached.
function A.item_info(category, id)
  local k = category .. ":" .. id
  if item_infos[k] == nil then item_infos[k] = game.item_info(category, id) or false end
  return item_infos[k] or nil
end

function A.skill_info(id)
  if skill_infos[id] == nil then skill_infos[id] = game.skill_info(id) or false end
  return skill_infos[id] or nil
end

-- Toasts (drawn by 80_alerts.lua).
A.toasts = {}

function A.toast(text, color, buttons)
  if not settings.toasts or not text then return end
  table.insert(A.toasts, 1, { text = text, color = color or A.C.text, t = ui.time(), buttons = buttons })
  while #A.toasts > 5 do table.remove(A.toasts) end
end
