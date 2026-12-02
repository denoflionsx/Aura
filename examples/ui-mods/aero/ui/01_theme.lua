-- Aero's theme and shared helpers, in the global A (files run in name order).
-- Icons are the game's own (gcmn/XWINDOW.CCS); frames are ui/tex (tools/make_textures.py).

A = {}

settings.default{
  scale = 1.0,
  prompts = 1, -- 1 keyboard and mouse, 2 controller
  font = "fonts/DroidSans.ttf",
  numbers = 1, -- 1 "63 / 80", 2 "79%", 3 "63", 4 "63 (79%)"
  fade_idle = true, idle_alpha = 0.55,
  ghost = true, -- a trail where health was lost
  player = true, target = true, party = true, enemies = true, minimap = true, hotbar = true,
  infobar = true, combat_text = true, nameplates = true, meter = true, toasts = true,
  zone_text = true, callouts = true, low_hp = true, chat = true,
  hub = true, gate = true, shop = true,
  map_zoom = 1.8, map_size = 180,
  text_size = 20, meter_mode = 1, meter_rows = 5, toast_seconds = 4,
  hotbar_keys = true, low_hp_at = 0.3, meter_always = false, meter_fight = true,
  favorites = {}, -- starred gate keywords, "w1|w2|w3"
}

-- ---------------------------------------------------------------- colours (0xAARRGGBB)

-- Sampled from the game's screens. Bars are { fill, bottom edge }.
A.C = {
  text = 0xfff4f8fa, dim = 0xff9ab4c4, faint = 0xff5f7c8c, outline = 0xe8000a12,
  cyan = 0xff6fd2e8, number = 0xffd4d477,
  hp = { 0xff60ff9f, 0xff49c279 }, sp = { 0xff609fff, 0xff4979c1 }, exp = { 0xffc8a0ff, 0xff8a60c8 },
  enemy = { 0xffff7a5c, 0xffc0402e }, pb = { 0xffffd860, 0xffc09030 },
  drain = 0xff40f0ff, good = 0xff60ff9f, bad = 0xffff6a5a,
  infection = { safe = 0xff60ff9f, warning = 0xffffc850, danger = 0xffff5040 },
}

A.JOBS = {
  [0] = { name = "Twin Blade", color = 0xffff7a5c },
  [1] = { name = "Blademaster", color = 0xffffb050 },
  [2] = { name = "Heavy Blade", color = 0xffe8d050 },
  [3] = { name = "Heavy Axeman", color = 0xffc89058 },
  [4] = { name = "Long Arm", color = 0xff7ad860 },
  [5] = { name = "Wavemaster", color = 0xff78a8ff },
}

-- { key, label, timed, good, the game's icon (nil: a glyph), description }
A.CONDITIONS = {
  { "poison", "Poison", true, false, 0, "Loses HP over time." },
  { "paralysis", "Paralysis", true, false, 1, "Can't move or act." },
  { "sleep", "Sleep", true, false, 5, "Asleep: can't act." },
  { "confusion", "Confusion", true, false, 4, "Confused: acts erratically." },
  { "charm", "Charm", true, false, 3, "Charmed: not in control." },
  { "curse", "Curse", true, false, 6, "SP doesn't recover, and drains over time." },
  { "speed", "Speed", true, true, nil, "Moves at a changed speed." },
  { "regen_hp", "HP regen", true, true, 20, "Recovers HP over time." },
  { "regen_sp", "SP regen", true, true, 21, "Recovers SP over time." },
  { "drain_hp", "Life Drain", true, true, nil, "Attacks drain HP." },
  { "drain_sp", "Skill Drain", true, true, nil, "Attacks drain SP." },
  { "invincible", "No Damage", true, true, nil, "Takes no damage." },
  { "critical", "Critical Hit", false, true, nil, "Attacks may land critical hits." },
  { "dying", "Death", false, true, nil, "Attacks may defeat outright." },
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
  return ui.scale() * settings.scale * (title and ui.layout_scale(title) or 1)
end

function A.pad() return settings.prompts == 2 end

function A.font(size)
  ui.push_font(settings.font, (size or 15) * A.s)
end

function A.width(text, size)
  ui.push_font(settings.font, size)
  local w = ui.text_size(text)
  ui.pop_font()
  return w
end

-- ---------------------------------------------------------------- textures

-- { file, w, h, corner (left [, right]) }
local TEX = {
  panel = { "tex/panel.png", 64, 64, 10 }, slot = { "tex/slot.png", 32, 24, 6 },
  tab = { "tex/tab.png", 96, 24, 8, 26 },
  cursor = { "tex/cursor.png", 32, 24, 4 }, plate = { "tex/plate.png", 32, 24, 6 },
  plate_hot = { "tex/plate_hot.png", 32, 24, 6 }, namebar = { "tex/namebar.png", 96, 32, 2, 18 },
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

-- The row cursor; a < 1 for hover.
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
  if shadow_only then
    dl:text(x + 1, y + 1, o, text)
  else
    dl:text(x - 1, y, o, text)
    dl:text(x + 1, y, o, text)
    dl:text(x, y - 1, o, text)
    dl:text(x, y + 1, o, text)
    dl:text(x + 1, y + 1, o, text)
  end
  dl:text(x, y, A.alpha(color, A.fade * (((color >> 24) & 255) / 255)), text)
  ui.pop_font()
end

-- A window tab with slats beside it; returns its width.
function A.tab(dl, x, y, text, h, slats)
  local s = A.s
  h = h or 22 * s
  local w = A.width(text, 14 * s) + 12 * s + h
  A.nine(dl, "tab", x, y, x + w, y + h, 6 * s, nil, h * 26 / 24)
  A.text(dl, x + 10 * s, y + (h - 15 * s) / 2, A.C.text, text, 14)
  if slats ~= false then
    dl:image("tex/slats.png", x + w - 2 * s, y, x + w - 2 * s + h * 32 / 24, y + h, A.alpha(0xffffffff, A.fade))
  end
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

-- Pad glyphs in TEX_xwindo00: face 16x16 from (0, 64), shoulders 32x16 from (0, 80).
local FACE = { circle = 0, triangle = 1, square = 2, cross = 3 }
local SHOULDER = { l1 = 0, l2 = 1, r1 = 2, r2 = 3 }

-- A pad glyph, or a keycap with the text; returns its width.
function A.prompt(dl, x, y, h, key)
  local s = A.s
  local tint = A.alpha(0xffffffff, A.fade)
  if FACE[key] then
    local u = FACE[key] * 16
    dl:game_image(XW, "TEX_xwindo00", x, y, x + h, y + h, tint, u / 256, 64 / 256, (u + 16) / 256, 80 / 256)
    return h
  elseif SHOULDER[key] then
    local u = SHOULDER[key] * 32
    dl:game_image(XW, "TEX_xwindo00", x, y, x + h * 2, y + h, tint, u / 256, 80 / 256, (u + 32) / 256, 96 / 256)
    return h * 2
  end
  local label = ({ up = "Up", down = "Down", left = "Left", right = "Right", start = "Start", select = "Select",
    l3 = "L3", r3 = "R3", dpad = "D-pad" })[key] or key
  local tw = A.width(label, h * 0.68)
  local w = math.max(h, tw + 10 * s)
  dl:rect_filled(x, y, x + w, y + h, A.alpha(0xffe8f4f8, A.fade), 4 * s)
  dl:rect_filled(x, y + h - 3 * s, x + w, y + h, A.alpha(0xff8aa4b0, A.fade), 4 * s)
  ui.push_font(settings.font, h * 0.68)
  dl:text(x + (w - tw) / 2, y + h * 0.1, A.alpha(0xff10202a, A.fade), label)
  ui.pop_font()
  return w
end

-- A hint bar: { { kbm key, pad key, "words" }, ... }; a pad key may be a game action ("cancel").
local ACTIONS = {}
for _, a in ipairs(input.actions()) do ACTIONS[a] = true end

function A.hints(list)
  local s = A.s
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local h = 18 * s
  local cx = x
  for _, it in ipairs(list) do
    local key = A.pad() and it[2] or it[1]
    if key then
      if A.pad() and ACTIONS[key] then key = input.button(key) or key end
      cx = cx + A.prompt(dl, cx, y, h, key) + 5 * s
      A.text(dl, cx, y + 1 * s, A.C.dim, it[3], 13, nil, true)
      cx = cx + A.width(it[3], 13 * s) + 16 * s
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
    local near = (ya < 0 and yb > 0) and 0 or math.min(math.abs(ya), math.abs(yb))
    local hw = math.sqrt(math.max(0, r * r - near * near))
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
    local tint = A.alpha(c.dead and 0xff707070 or 0xffffffff, A.fade)
    A.circle_strips(cx, cy, r - 2, p.u0, p.v0, p.u1, p.v1, function(xa, ya, xb, yb, ua, va, ub, vb)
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

function A.trail(key, frac)
  if not settings.ghost or not key then return frac end
  local now = ui.time()
  local t = trails[key]
  if not t or frac >= t.v then
    trails[key] = { v = frac, since = now }
    return frac
  end
  if now - t.since > 0.45 then
    t.v = math.max(frac, t.v - ui.delta_time() * 0.5)
  end
  return t.v
end

-- A flat bar in a black slot, with the trail (key: whose).
function A.bar(dl, x, y, w, h, frac, colors, key)
  frac = math.max(0, math.min(1, frac or 0))
  local p = math.max(1, math.floor(1.5 * A.s + 0.5))
  A.well(dl, x - p, y - p, x + w + p, y + h + p)
  local ghost = A.trail(key, frac)
  local x0, y0, iw, ih = x + p * 0.5, y + p * 0.5, w - p, h - p
  if ghost > frac then
    dl:rect_filled(x0, y0, x0 + iw * ghost, y0 + ih, A.alpha(0xfffff0d8, 0.7 * A.fade))
  end
  if frac > 0 then
    local fw = iw * frac
    local edge = math.max(1, ih * 0.22)
    dl:rect_filled(x0, y0, x0 + fw, y0 + ih, A.alpha(colors[1], A.fade))
    dl:rect_filled(x0, y0 + ih - edge, x0 + fw, y0 + ih, A.alpha(colors[2], A.fade))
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

-- Condition timers count game updates (60 a second): "45s", "3m".
function A.seconds(t)
  local s = math.ceil(t / 60)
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
  { "drag_drop_target", 0xffd4d477 }, { "nav_cursor", 0xff6fd2e8 }, { "text_selected_bg", 0x80089ba3 },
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
  ui.push_style_var("scrollbar_size", (A.pad() and 12 or 9) * s)
  ui.push_style_var("tab_rounding", 4 * s)
  ui.push_style_var("window_padding", 12 * s, 10 * s)
  ui.push_style_var("frame_padding", 8 * s, (A.pad() and 6 or 4) * s)
  ui.push_style_var("item_spacing", 8 * s, (A.pad() and 6 or 5) * s)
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
  A.s = A.k(title)
  A.fade = o.fade or 1
  A.push_style()
  A.font()
  opts = opts or {}
  opts.no_background = true
  stack[#stack + 1] = { s = A.s, fade = A.fade }
  local open = ui.begin_window(title, opts)
  if open and o.panel ~= false then
    local x, y = ui.window_pos()
    local w, h = ui.window_size()
    local dl = ui.draw_list()
    local top = o.header and 12 * A.s or 0
    A.panel(dl, x, y + top, x + w, y + h)
    if o.header then
      A.tab(dl, x + 6 * A.s, y, o.header, 24 * A.s)
      ui.dummy(1, 16 * A.s)
    end
  end
  return open
end

function A.finish()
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

-- A plate button (pad-navigable); returns clicked, hovered.
-- o: { selected, icon = fn(dl, x0, y0, x1, y1), color, size }.
function A.button(id, label, w, h, o)
  o = o or {}
  local s = A.s
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button(id, w, h)
  local hovered = ui.is_item_hovered()
  local dl = ui.draw_list()
  if o.selected then
    A.cursor(dl, x, y, x + w, y + h)
  else
    A.plate(dl, x, y, x + w, y + h, hovered)
  end
  local tx = x + w / 2
  if o.icon then
    local is = h - 8 * s
    o.icon(dl, x + 6 * s, y + 4 * s, x + 6 * s + is, y + 4 * s + is)
    tx = tx + is / 2 + 2 * s
  end
  if label and label ~= "" then
    local size = o.size or 14
    A.text(dl, tx, y + (h - size * s * 1.15) / 2, o.color or A.C.text, label, size, "center", true)
  end
  return clicked, hovered
end

-- A square button with a glyph, draw(dl, cx, cy, r); active: what it opens is on.
function A.icon_button(id, size, draw, active)
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button(id, size, size)
  local hovered = ui.is_item_hovered()
  local dl = ui.draw_list()
  if active then A.cursor(dl, x, y, x + size, y + size) else A.plate(dl, x, y, x + size, y + size, hovered) end
  draw(dl, x + size / 2, y + size / 2, size * 0.28)
  return clicked, hovered
end

-- A list row; returns clicked, hovered (or pad-focused), x, y.
function A.row(id, w, h, selected)
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button(id, w, h)
  local hovered = ui.is_item_hovered()
  local dl = ui.draw_list()
  if selected then
    A.cursor(dl, x, y, x + w, y + h)
  elseif hovered then
    A.cursor(dl, x, y, x + w, y + h, 0.45)
  end
  return clicked, hovered, x, y
end

-- A fixed-size window's footer, pinned to the bottom: the hints, then the cursor placed for
-- buttons bw wide at the right.
function A.footer(hints, bw)
  local s = A.s
  local _, wh = ui.window_size()
  local _, cy = ui.cursor_pos()
  ui.set_cursor_pos(12 * s, math.max(cy, wh - 46 * s))
  ui.separator()
  A.hints(hints)
  ui.same_line()
  local avail = ui.content_region_avail()
  if avail > bw then
    ui.dummy(avail - bw - 4 * s, 1)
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
  ui.push_font(settings.font, 17 * A.k())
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
  if c.job and A.JOBS[c.job] then return A.JOBS[c.job].color end
  return A.is_party(c.key) and A.C.text or 0xffffb0a0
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

-- In The World outside event scenes (as the game's HUD); always in layout mode.
function A.in_world()
  if ui.layout_mode() then return game.valid end
  return game.mode == "world" and not game.cutscene and game.place and game.place.kind ~= "none"
end

-- The game's own menu or a message is up: the bottom of the HUD steps back.
function A.busy()
  local m = menu.current()
  return (m and not A.replaced[m.id]) or game.dialog ~= nil
end

A.replaced = {} -- menus Aero draws itself now (50_hub.lua, 65_gate.lua)
A.open = {}     -- windows opened from the menu buttons
A.can_target = input.target ~= nil
A.hotbar = input.use_skill ~= nil -- (the online branch: the action bar uses skills and items without a menu)

function A.place_name(p)
  p = p or game.place
  if not p or p.kind == "none" then return "", "" end
  local server = (A.SERVERS[p.server] or "?") .. " Server"
  if p.kind == "town" then return "Root Town", server end
  if p.kind == "field" then return "Field" .. (p.level and p.level > 0 and ("  Lv " .. p.level) or ""), server end
  return "Dungeon  B" .. ((p.floor or 0) + 1) .. "F", server
end

-- Item and skill info, cached.
local item_infos, skill_infos = {}, {}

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

function A.toast(text, color)
  if not settings.toasts then return end
  table.insert(A.toasts, 1, { text = text, color = color or A.C.text, t = ui.time() })
  while #A.toasts > 5 do table.remove(A.toasts) end
end
