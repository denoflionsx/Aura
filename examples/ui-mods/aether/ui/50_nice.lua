-- Nice.
--
-- A hidden option, on by default and on no settings page: when Kite or a
-- party member deals damage ending in 69 (69, 169, 1069, ...), a bouncing NICE! shows in the middle
-- of the picture for a couple of seconds. Turn it off by setting
-- settings.nice to false in ui-settings/aether.json.

SUI.DEFAULTS.nice = true
if settings.nice == nil then settings.nice = true end

local LETTERS = { "N", "I", "C", "E", "!" }

-- The rainbow: each letter's hue moves with time, a step behind the one before
-- it, so the colours scroll across the word from left to right.
local RAINBOW_SPEED = 0.9   -- trips round the colour wheel a second
local RAINBOW_STEP = 0.12   -- hue difference between neighbouring letters

local function hsv(h, s, v)   -- h, s, v in 0-1 -> 0xffRRGGBB
  local i = math.floor(h * 6)
  local f = h * 6 - i
  local p, q, t = v * (1 - s), v * (1 - f * s), v * (1 - (1 - f) * s)
  local rgb = ({ { v, t, p }, { q, v, p }, { p, v, t }, { p, q, v }, { t, p, v }, { v, p, q } })[i % 6 + 1]
  local r, g, b = rgb[1], rgb[2], rgb[3]
  return 0xff000000 | (math.floor(r * 255) << 16) | (math.floor(g * 255) << 8) | math.floor(b * 255)
end
local LENGTH = 2.2   -- seconds on screen
local started = nil  -- ui.time() when it was set off

local in_party = SUI.in_party

on("damage", function(ev)
  if settings.nice and ev.amount and ev.amount % 100 == 69 and not (ev.heal or ev.sp or ev.miss) and in_party(ev.source) then
    started = ui.time()
  end
end)

-- Overshoots to 1.25 and settles at 1 (a pop), over the first 0.35 seconds.
local function pop(t)
  if t >= 0.35 then return 1 end
  local k = t / 0.35
  return 1 + 0.25 * math.sin(k * math.pi) - (1 - k) ^ 3
end

local function nice()
  local t = ui.time() - started
  if t > LENGTH then started = nil; return end
  local scr = game.screen
  local dl = ui.draw_list("foreground")
  local fade = t > LENGTH - 0.4 and (LENGTH - t) / 0.4 or 1
  -- Pops in, then shrinks a little as it fades (stacked layers stay solid-looking).
  local size = math.min(scr.w, scr.h) * 0.16 * math.max(0.05, pop(t)) * (0.6 + 0.4 * fade)
  local k = size / ui.font_size()

  -- Lay the letters out centred, with a little room between them.
  local widths, total = {}, 0
  for i, l in ipairs(LETTERS) do
    widths[i] = ui.text_size(l) * k + size * 0.06
    total = total + widths[i]
  end
  local x = scr.x + (scr.w - total) / 2
  local cy = scr.y + scr.h * 0.42 - size / 2

  local function a(col, mult) return (math.floor(255 * fade * (mult or 1)) << 24) | (col & 0xffffff) end
  local depth = math.max(2, math.floor(size * 0.07))
  local out = math.max(1, size * 0.035)
  for i, l in ipairs(LETTERS) do
    -- Each letter bounces on its own beat (the GIF's, a little faster).
    local y = cy - math.abs(math.sin(t * 7.5 + i * 0.7)) * size * 0.22
    local ch = l
    local col = hsv((i * -RAINBOW_STEP + t * RAINBOW_SPEED) % 1, 0.85, 1)
    -- The 3D drop: dark copies stepping down and right.
    for d = depth, 1, -1 do
      local g = math.floor(20 + 60 * (1 - d / depth))
      dl:text(x + d, y + d * 1.4, a(0xff000000 | (g << 16) | (g << 8) | g), ch, size)
    end
    -- A black outline, a lighter copy a touch higher (a shine along the top
    -- edge once the letter covers the rest), then the letter.
    for _, o in ipairs({ { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } }) do
      dl:text(x + o[1] * out, y + o[2] * out, a(0xff000000), ch, size)
    end
    dl:text(x, y - out * 0.7, a(SUI.lerp(col, 0xffffffff, 0.6)), ch, size)
    dl:text(x, y, a(col), ch, size)
    x = x + widths[i]
  end
end

on("frame", function()
  if started and settings.nice and game.valid and not SUI.hidden then SUI.with_font("banner", nice) end
end)
