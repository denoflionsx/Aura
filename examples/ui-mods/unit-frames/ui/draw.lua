-- unit-frames: bars, text, condition icons and the colours (see frames.lua).

Draw = {}

-- Colours: 0xAARRGGBB.
Draw.TEXT = 0xfff2f2f2
Draw.DIM = 0xffa0a8b0
Draw.PANEL = 0xa0101418
Draw.PANEL_HI = 0xc0283038
Draw.BAR_BG = 0xc0080a0c
Draw.BORDER = 0xff000000
Draw.TARGET = 0xffffd040
Draw.SP = { 0xff3a8ee8, 0xff1c4f9c }
Draw.ENEMY = { 0xffe05040, 0xff902818 }

-- The classes' colours (game.player.job: 0-5).
local JOBS = {
  [0] = 0xffe0453a, -- Twin Blade
  [1] = 0xffe8963a, -- Blademaster
  [2] = 0xffd8c040, -- Heavy Blade
  [3] = 0xffa8703a, -- Heavy Axeman
  [4] = 0xff58b84c, -- Long Arm
  [5] = 0xff5a7ae8, -- Wavemaster
}

function Draw.job_color(job)
  return job and JOBS[job]
end

-- The size factor: the overlay's UI scale, the player's size setting, and the window's own scale
-- (the wheel over it in layout mode: ui.layout_scale; set as each window begins).
Draw.window_scale = 1

function Draw.k()
  return ui.scale() * (settings.scale or 1) * Draw.window_scale
end

-- A character's face (character.portrait: the game's face panel picture), size x size.
function Draw.portrait(dl, p, x, y, size)
  dl:rect_filled(x, y, x + size, y + size, Draw.BAR_BG, 3 * Draw.k())
  dl:game_image(p.file, p.texture, x, y, x + size, y + size, nil, p.u0, p.v0, p.u1, p.v1)
  dl:rect(x, y, x + size, y + size, Draw.BORDER, 3 * Draw.k(), 1)
end

-- HP's colours by how much is left.
function Draw.hp_colors(hp, max)
  local f = (max and max > 0) and hp / max or 0
  if f > 0.5 then return { 0xff4cc85a, 0xff26803a } end
  if f > 0.25 then return { 0xffe0c040, 0xff9a7a18 } end
  return { 0xffe04838, 0xff8c2014 }
end

-- Text of a size in points (at UI scale 1), with a shadow.
function Draw.text(dl, x, y, color, text, size)
  local px = (size or 14) * Draw.k()
  dl:text(x + 1, y + 1, 0xc0000000, text, px)
  dl:text(x, y, color, text, px)
end

local function width_of(text, size)
  local tw = ui.text_size(text)
  return tw * ((size or 14) * Draw.k()) / ui.font_size()
end

function Draw.text_right(dl, right, y, color, text, size)
  Draw.text(dl, right - width_of(text, size), y, color, text, size)
end

function Draw.text_center(dl, cx, y, color, text, size)
  Draw.text(dl, cx - width_of(text, size) / 2, y, color, text, size)
end

-- A bar: value of max, filled with a top-to-bottom gradient of colors[1] to colors[2], a label in
-- its middle.
function Draw.bar(dl, x, y, w, h, value, max, colors, label, size)
  local f = (max and max > 0) and math.max(0, math.min(1, value / max)) or 0
  local r = math.min(3 * Draw.k(), h / 2)
  dl:rect_filled(x, y, x + w, y + h, Draw.BAR_BG, r)
  if f > 0 then
    local fx = x + math.max(w * f, 2 * r)
    dl:rect_gradient(x, y, fx, y + h, colors[1], colors[1], colors[2], colors[2])
  end
  dl:rect(x, y, x + w, y + h, Draw.BORDER, r, 1)
  if label then
    local px = (size or 13) * Draw.k()
    Draw.text_center(dl, x + w / 2, y + (h - px) / 2, Draw.TEXT, label, size or 13)
  end
end

-- The conditions: a short name and colour for each, and whether its number is a timer.
local CONDITIONS = {
  { "poison", "PSN", 0xff9a4ad0, true },
  { "paralysis", "PAR", 0xffd8c830, true },
  { "sleep", "SLP", 0xff5878d8, true },
  { "confusion", "CNF", 0xffd860a8, true },
  { "charm", "CHM", 0xffe070d0, true },
  { "curse", "CRS", 0xff704888, true },
  { "speed", "SPD", 0xff40c8d0, true },
  { "regen_hp", "HP+", 0xff40c060, true },
  { "regen_sp", "SP+", 0xff4090e0, true },
  { "drain_hp", "DRN", 0xffc03838, false },
  { "drain_sp", "DRS", 0xff7838c0, false },
  { "invincible", "INV", 0xffe8c048, false },
  { "critical", "CRT", 0xffe86030, false },
  { "dying", "DYG", 0xffe03030, false },
  { "hold", "HLD", 0xff808890, false },
  { "dead", "KO", 0xff606870, false },
}

-- The seconds a timer has left (the game counts them down once a frame, 60 a second).
local function seconds(t)
  local sec = math.ceil(t / 60)
  if sec >= 60 then
    return string.format("%d:%02d", sec // 60, sec % 60)
  end
  return tostring(sec)
end

-- A row of icons for the conditions on c, wrapping at w; returns the height it took.
function Draw.conditions(dl, x, y, w, c, size)
  local s = Draw.k() * (size or 1)
  local iw, ih = 30 * s, 16 * s
  local cx, cy = x, y
  local any = false
  for _, d in ipairs(CONDITIONS) do
    local t = c.conditions and c.conditions[d[1]]
    if t and t ~= 0 then
      any = true
      if cx + iw > x + w then
        cx = x
        cy = cy + ih + 13 * s
      end
      dl:rect_filled(cx, cy, cx + iw, cy + ih, d[3], 3 * s)
      dl:rect(cx, cy, cx + iw, cy + ih, Draw.BORDER, 3 * s, 1)
      Draw.text_center(dl, cx + iw / 2, cy + 1 * s, Draw.TEXT, d[2], 11 * (size or 1))
      if d[4] and t > 1 then
        Draw.text_center(dl, cx + iw / 2, cy + ih, Draw.DIM, seconds(t), 10 * (size or 1))
      end
      cx = cx + iw + 4 * s
    end
  end
  return any and (cy - y + ih + 12 * s) or 0
end
