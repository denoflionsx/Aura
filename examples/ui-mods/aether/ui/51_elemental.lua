-- The Elemental Hit popup. When a party member's hit
-- strikes an enemy's elemental weakness, a banner slides in near the top of
-- the picture: "ELEMENTAL HIT" over a glowing strip in the element's colour,
-- with the element's name under it, then fades.
--
-- From the damage event (ev.elemental, ev.element); the game's own popup is
-- hidden while this shows (hud.hide("elemental_hit")).

local E = SUI.edit

SUI.DEFAULTS.elemental = { enabled = true, hide_game = true, scale = 1.0, height = 0.24, length = 1.8, style = 1 }
SUI.fill(settings, { elemental = SUI.DEFAULTS.elemental })

local ELEMENT_COLOR = {
  Fire = 0xffff6a3a, Water = 0xff4aa8ff, Earth = 0xffd8a24a, Wood = 0xff5ad070,
  Thunder = 0xffffe04a, Darkness = 0xffb070ff,
}

local shown_at, element, over = nil, nil, nil

local in_party = SUI.in_party

on("damage", function(ev)
  local f = settings.elemental
  if f.enabled and ev.elemental and not (ev.heal or ev.sp or ev.miss) and in_party(ev.source) then
    shown_at, element, over = ui.time(), ev.element, ev.target
  end
end)

function SUI.elemental_preview() shown_at, element, over = ui.time(), "Fire", SUI.ckey(game.target) end

local function ease_out(k) return 1 - (1 - k) ^ 3 end

-- A banner popup, shared with the Level Up popup (53_levelup.lua): `title` in
-- big outlined letters over a glowing strip in `col`, `sub` under it; it
-- slides in from the right, `t` seconds after it started, and fades out by
-- `length`. `height` is its place down the picture (0-1); `scale` its size.
--
-- With `key` (a character's), it shows over that character's head, as the
-- game's own do, rising a little; smaller there. Off screen or gone, it
-- falls back to the fixed place.
function SUI.over_char(key, extra)
  if not (key and ui.world_to_screen) then return nil end
  local ch = SUI.member(key)
  for _, e in ipairs(game.enemies or {}) do if SUI.ckey(e) == key then ch = e end end
  if not (ch and ch.pos) then return nil end
  local x, y, front = ui.world_to_screen(ch.pos.x, ch.pos.y, ch.pos.z or 0)
  if not (x and front) then return nil end
  local scr = game.screen
  if x < scr.x or x > scr.x + scr.w or y < scr.y or y > scr.y + scr.h then return nil end
  return x, y - ((settings.overhead and settings.overhead.raise or 40) + (extra or 0)) * ui.scale()
end

function SUI.popup_banner(title, sub, col, t, length, height, scale, key)
  local scr = game.screen
  local dl = ui.draw_list("foreground")
  local fade = t > length - 0.35 and (length - t) / 0.35 or 1
  local slide = ease_out(math.min(1, t / 0.22))
  local ax, ay = SUI.over_char(key, 30)
  local base = math.min(scr.w, scr.h) * 0.045 * scale * (ax and 0.6 or 1)
  local k = base / ui.font_size()
  local tw, th = ui.text_size(title)
  tw, th = tw * k, th * k
  local cx, cy
  if ax then
    cx, cy = ax, ay - slide * 18 * ui.scale() - math.min(1, t / length) * 14 * ui.scale()
  else
    cx = scr.x + scr.w / 2 + (1 - slide) * scr.w * 0.25
    cy = scr.y + scr.h * height
  end
  local function a(c, alpha) return (c & 0xffffff) | (math.floor(alpha * fade) << 24) end
  -- The strip: brightest in the middle, fading out to both sides, with lines above and below.
  local half = tw * 0.9
  local sy0, sy1 = cy - th * 0.75, cy + th * 0.95
  dl:rect_gradient(cx - half, sy0, cx, sy1, a(col, 0), a(col, 0x70), a(col, 0x70), a(col, 0))
  dl:rect_gradient(cx, sy0, cx + half, sy1, a(col, 0x70), a(col, 0), a(col, 0), a(col, 0x70))
  dl:rect_gradient(cx - half, sy0, cx + half, cy, a(0xffffff, 0x18), a(0xffffff, 0x18), a(0xffffff, 0), a(0xffffff, 0))
  for _, ly in ipairs({ sy0, sy1 }) do
    dl:rect_gradient(cx - half, ly, cx, ly + 2, a(col, 0), a(col, 0xff), a(col, 0xff), a(col, 0))
    dl:rect_gradient(cx, ly, cx + half, ly + 2, a(col, 0xff), a(col, 0), a(col, 0), a(col, 0xff))
  end
  -- The words: a dark outline, a glow in the colour, then white.
  local x, y = cx - tw / 2, cy - th / 2
  for _, o in ipairs({ { -2, 0 }, { 2, 0 }, { 0, -2 }, { 0, 2 }, { 2, 2 } }) do
    dl:text(x + o[1], y + o[2], a(0xff000000, 0xd0), title, base)
  end
  dl:text(x, y - 1, a(col, 0xff), title, base)
  dl:text(x, y, a(0xffffffff, 0xff), title, base)
  if sub then
    local small = base * 0.5
    local ew = select(1, ui.text_size(sub)) * small / ui.font_size()
    dl:text(cx - ew / 2 + 1, sy1 + 5, a(0xff000000, 0xc0), sub, small)
    dl:text(cx - ew / 2, sy1 + 4, a(col, 0xff), sub, small)
  end
end

local function draw()
  local f = settings.elemental
  local t = ui.time() - shown_at
  if t > f.length then shown_at = nil; return end
  local col = ELEMENT_COLOR[element or ""] or settings.global.target_color
  if f.style == 2 then SUI.popup_banner("ELEMENTAL HIT", element, col, t, f.length, f.height, f.scale, over)
  else SUI.with_font("banner", function() SUI.letter_popup("ELEMENTAL HIT", element, col, t, f.length, f.height, f.scale, over) end) end
end

on("frame", function()
  local f = settings.elemental
  -- The game's own popup, hidden while Aether's stands in for it.
  if settings.global.enabled and f.enabled then hud.hide("elemental_hit") else hud.show("elemental_hit") end
  if shown_at and game.valid and settings.global.enabled then draw() end
end)

function SUI.elemental_page(f)
  E.chk(f, "enabled", "Show the Elemental Hit popup")
  E.cmb(f, "style", "Style", { "Animated letters", "Banner" })
  E.sld(f, "scale", "Size", 0.5, 2.5, "%.2fx")
  E.sld(f, "height", "Height on screen when the enemy isn't", 0.05, 0.9, "%.2f")
  E.sld(f, "length", "Seconds shown", 0.6, 4, "%.1f")
  if ui.button("Preview") then SUI.elemental_preview() end
end
