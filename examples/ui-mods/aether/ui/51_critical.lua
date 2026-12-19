-- The Critical popup. When a hit is critical,
-- bouncing letters (or a banner) show "CRITICAL!" over the character it
-- struck, as the game's own does; its damage under it.
--
-- From the damage event's crit flag (ev.crit); the game's own CRITICAL text
-- is hidden while this shows (hud.hide("critical_hit")).

local E = SUI.edit

SUI.DEFAULTS.critical = { enabled = true, hide_game = true, party_only = false, scale = 0.9, height = 0.3,
                          length = 1.6, color = 0xffff5a3c, style = 1 }
SUI.fill(settings, { critical = SUI.DEFAULTS.critical })


-- Animated letters, in the Nice popup's way (50_nice.lua), shared with the
-- Elemental Hit popup: each letter pops in a moment after the one before,
-- then bounces on its own beat, with a 3D drop, an outline and a shine; a
-- lighter shimmer runs across the word in `col`. `sub` (the damage, the
-- element) shows under it. Over the character with `key` when it's on screen
-- (smaller there, rising a little), else at `height` down the picture.
local function pop(t)   -- overshoots to 1.3 and settles at 1
  if t <= 0 then return 0 end
  if t >= 0.3 then return 1 end
  local k = t / 0.3
  return k * (1 + 0.3 * math.sin(k * math.pi))
end
function SUI.letter_popup(word, sub, col, t, length, height, scale, key, shake)
  local scr = game.screen
  local dl = ui.draw_list("foreground")
  local fade = t > length - 0.35 and math.max(0, (length - t) / 0.35) or 1
  local ax, ay = SUI.over_char(key, 30)
  local size = math.min(scr.w, scr.h) * 0.075 * scale * (ax and 0.6 or 1)
  local k = size / ui.font_size()
  local letters, widths, total = {}, {}, 0
  for ch in word:gmatch(".") do
    letters[#letters + 1] = ch
    local w = (ch == " ") and size * 0.35 or (ui.text_size(ch) * k + size * 0.04)
    widths[#widths + 1] = w
    total = total + w
  end
  local cx, cy
  if ax then cx, cy = ax, ay - math.min(1, t / length) * 18 * ui.scale()
  else cx, cy = scr.x + scr.w / 2, scr.y + scr.h * height end
  -- (a hard hit shakes the whole word for its first moments)
  if shake and t < 0.25 then
    local m = (1 - t / 0.25) * size * 0.06
    cx, cy = cx + math.sin(t * 90) * m, cy + math.cos(t * 70) * m
  end
  local function a(c, mult) return (math.floor(255 * fade * (mult or 1)) << 24) | (c & 0xffffff) end
  local depth = math.max(2, math.floor(size * 0.07))
  local out = math.max(1, size * 0.035)
  local x = cx - total / 2
  local top = cy - size / 2
  for i, ch in ipairs(letters) do
    local lt = t - (i - 1) * 0.045
    local s = pop(lt)
    if ch ~= " " and s > 0 then
      local ls = size * s
      local lw = widths[i]
      -- (scaled about the letter's middle; a gentle bounce once it's in)
      local bx = x + lw / 2 - (lw - size * 0.04) * s / 2
      local by = top + size * (1 - s) / 2 - math.abs(math.sin(t * 6 + i * 0.6)) * size * 0.12
      local shine = 0.5 + 0.5 * math.sin(t * 8 - i * 0.7)
      local c = SUI.lerp(col, 0xffffffff, 0.15 + 0.35 * shine)
      for d = depth, 1, -1 do
        local g = math.floor(20 + 60 * (1 - d / depth))
        dl:text(bx + d, by + d * 1.4, a(0xff000000 | (g << 16) | (g << 8) | g), ch, ls)
      end
      for _, o in ipairs({ { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } }) do
        dl:text(bx + o[1] * out, by + o[2] * out, a(0xff000000), ch, ls)
      end
      dl:text(bx, by - out * 0.7, a(SUI.lerp(c, 0xffffffff, 0.6)), ch, ls)
      dl:text(bx, by, a(c), ch, ls)
    end
    x = x + widths[i]
  end
  if sub then
    local st = t - #letters * 0.045
    if st > 0 then
      local small = size * 0.45 * pop(st)
      local sw = select(1, ui.text_size(sub)) * small / ui.font_size()
      local sy = top + size * 1.05
      for _, o in ipairs({ { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { 1, 1 } }) do
        dl:text(cx - sw / 2 + o[1] * 2, sy + o[2] * 2, a(0xff000000, 0.8), sub, small)
      end
      dl:text(cx - sw / 2, sy, a(SUI.lerp(col, 0xffffffff, 0.3)), sub, small)
    end
  end
end

local pops = {}   -- { key, amount, t }, at most a few at once

local in_party = SUI.in_party

on("damage", function(ev)
  local f = settings.critical
  if not (f.enabled and ev.crit) or ev.heal or ev.sp or ev.miss then return end
  if f.party_only and not in_party(ev.source) then return end
  -- One per character: a new crit on the same one replaces the last.
  for i = #pops, 1, -1 do if pops[i].key == ev.target then table.remove(pops, i) end end
  pops[#pops + 1] = { key = ev.target, amount = ev.amount, t = ui.time() }
  while #pops > 4 do table.remove(pops, 1) end
end)

function SUI.critical_preview()
  pops[#pops + 1] = { key = SUI.ckey(game.target), amount = 169, t = ui.time() }
end

on("frame", function()
  local f = settings.critical
  if settings.global.enabled and f.enabled then hud.hide("critical_hit") else hud.show("critical_hit") end
  if #pops == 0 or not (game.valid and settings.global.enabled) then return end
  local now = ui.time()
  for i = #pops, 1, -1 do
    local p = pops[i]
    local t = now - p.t
    if t > f.length then table.remove(pops, i)
    elseif f.style == 2 then SUI.popup_banner("CRITICAL!", p.amount and tostring(p.amount) or nil, f.color, t, f.length, f.height, f.scale, p.key)
    else
      SUI.with_font("banner", function()
        SUI.letter_popup("CRITICAL!", p.amount and tostring(p.amount) or nil, f.color, t, f.length, f.height, f.scale, p.key, true)
      end)
    end
  end
end)

function SUI.critical_page(f)
  E.chk(f, "enabled", "Show the Critical popup")
  E.cmb(f, "style", "Style", { "Animated letters", "Banner" })
  E.chk(f, "party_only", "Only the party's critical hits (not enemies' on the party)")
  E.sld(f, "scale", "Size", 0.4, 2.5, "%.2fx")
  E.sld(f, "height", "Height on screen when the character isn't", 0.05, 0.9, "%.2f")
  E.sld(f, "length", "Seconds shown", 0.4, 3, "%.1f")
  E.col(f, "color", "Colour")
  if ui.button("Preview##critical") then SUI.critical_preview() end
end
