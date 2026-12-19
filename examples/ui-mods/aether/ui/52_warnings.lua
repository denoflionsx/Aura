-- Enemy skill warnings. When a nearby enemy starts using a skill
-- (character.acting; the normal attack isn't counted), a banner names it for a
-- moment: "Goblin King: Rai Don".

local E = SUI.edit
local chk, sld, sldi, col = E.chk, E.sld, E.sldi, E.col

local using = {}    -- [enemy key] = the skill it was using last frame
local banners = {}  -- { text, t }, newest last

local function watched(e)
  local w = settings.warn
  if e.dead or (e.hp or 0) <= 0 then return false end
  if w.target_only and SUI.ckey(e) ~= SUI.ckey(game.target) then return false end
  if w.max_distance > 0 and (e.distance or 0) > w.max_distance then return false end
  if (e.hp_max or 0) < w.min_hp then return false end
  return true
end

on("frame", function()
  local w = settings.warn
  if not game.valid or not w.enabled then return end
  local now, seen = ui.time(), {}
  for _, e in ipairs(game.enemies) do
    local k = SUI.ckey(e)
    local a = e.acting
    local skill = a and (a.id or a.name)
    if k ~= nil then
      seen[k] = true
      if skill and using[k] ~= skill and (w.items or not a.item) and watched(e) then
        banners[#banners + 1] = { text = string.format("%s: %s", e.name, a.name or "?"), t = now }
        while #banners > w.max do table.remove(banners, 1) end
      end
      using[k] = skill
    end
  end
  for k in pairs(using) do if not seen[k] then using[k] = nil end end
  for i = #banners, 1, -1 do
    if now - banners[i].t > w.duration then table.remove(banners, i) end
  end
end)

function SUI.warnings()
  local w = settings.warn
  if #banners == 0 and not ui.layout_mode() then return end
  local shown = banners   -- or samples, in layout mode while there are none
  if #shown == 0 and SUI.preview_on() then shown = SUI.preview_banners(ui.time()) end
  SUI.window("warn", false, function() SUI.with_font("banner", function()
    local width = w.width * SUI.sx
    local g = settings.global
    if #shown == 0 then
      ui.text_disabled("Enemy warnings")
      ui.dummy(width, 1)
      return
    end
    local size = ui.font_size() * w.text_scale
    local k = size / ui.font_size()
    for _, b in ipairs(shown) do
      local age = ui.time() - b.t
      local fade = math.min(1, (w.duration - age) / 0.4, age / 0.12)
      local dl = ui.draw_list("window")
      local x, y = ui.cursor_screen_pos()
      local tw, th = ui.text_size(b.text)
      tw, th = tw * k, th * k
      local h = th + 8 * SUI.sy
      local a = math.floor(((w.color >> 24) & 0xff) * fade)
      dl:rect_filled(x, y, x + width, y + h, SUI.c((a << 24) | (w.color & 0xffffff)), g.rounding)
      dl:rect(x, y, x + width, y + h, SUI.c((math.floor(255 * fade) << 24) | 0xffd060), g.rounding, 1.5)
      SUI.label(dl, x + (width - tw) / 2, y + (h - th) / 2, b.text,
        (math.floor(255 * fade) << 24) | (g.text_color & 0xffffff), size)
      ui.dummy(width, h)
    end
  end) end)
end

function SUI.warn_page(w)
  chk(w, "enabled", "Warn when an enemy starts a skill"); ui.same_line(); chk(w, "background", "Background")
  sldi(w, "width", "Width", 160, 800)
  sld(w, "duration", "Seconds on screen", 1, 6, "%.1f"); sldi(w, "max", "Most at once", 1, 6)
  sld(w, "text_scale", "Text size", 0.8, 2.5)
  col(w, "color", "Banner")
  ui.spacing()
  chk(w, "target_only", "Only my target")
  sldi(w, "max_distance", "Only within (game units, 0 = any)", 0, 10000)
  sldi(w, "min_hp", "Only enemies with at least this much max HP (0 = all)", 0, 5000)
  chk(w, "items", "Items enemies use, too")
end
