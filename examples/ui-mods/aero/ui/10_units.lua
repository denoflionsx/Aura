-- Unit frames and target lists. Kite can be inspected but not targeted.

local function frame_opts(avoid)
  return { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true, avoid = avoid }
end

local function hide_parts()
  local function part(name, on) if on then hud.hide(name) else hud.show(name) end end
  part("party_panels", settings.player or settings.party)
  part("conditions", settings.player or settings.party)
  part("target", settings.target)
  part("enemy_bars", settings.nameplates)
  part("hotbar", settings.hotbar)
end

-- ---------------------------------------------------------------- fading when idle

local rects = {}

-- 1 when busy or under the mouse (last frame's rectangle), else the idle alpha.
local function fade_for(title, busy)
  if not settings.fade_idle or ui.layout_mode() then return 1 end
  local r = rects[title]
  if r then
    local mx, my = ui.mouse_pos()
    if mx >= r[1] and my >= r[2] and mx <= r[3] and my <= r[4] then return 1 end
  end
  if busy then return 1 end
  return settings.idle_alpha
end

local function remember(title)
  local x, y = ui.window_pos()
  local w, h = ui.window_size()
  rects[title] = { x, y, x + w, y + h }
end

local function condition_value(c, d)
  local value = c.conditions and c.conditions[d[1]]
  if not value or value == 0 then return end
  if d[1] == "speed" then
    local speed = c.speed_value or 1
    if speed == 1 or d[4] ~= (speed > 1) then return end
  end
  return value
end

local function active()
  if game.battle.active or game.target then return true end
  for _, c in ipairs(game.party) do
    if c.hp < c.hp_max or (c.sp_max or 0) > 0 and c.sp < c.sp_max then return true end
    for _, d in ipairs(A.CONDITIONS) do
      local timed, helpful = d[3], d[4]
      if (timed or not helpful) and condition_value(c, d) then return true end
    end
  end
  return false
end

-- ---------------------------------------------------------------- conditions

local function list_conditions(c)
  local out = {}
  for _, d in ipairs(A.CONDITIONS) do
    local value = condition_value(c, d)
    if value then out[#out + 1] = { d = d, time = d[3] and value > 0 and value } end
  end
  return out
end

local function condition_tip(e)
  if A.tip_begin() then
    ui.text_colored(e.d[4] and A.C.good or A.C.bad, e.d[2])
    ui.text(e.d[6])
    if e.time then ui.text_disabled(A.seconds(e.time) .. " left") end
    A.tip_end()
  end
end

local function conditions(c, small)
  local list = list_conditions(c)
  if #list == 0 then return end
  local s, dl = A.s, ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  if small then x = x + 38 * s end
  local cols = small and 8 or 10
  local is = (small and 20 or 22) * s
  local cw, ch = is + 4 * s, is + 15 * s
  local mx, my = ui.mouse_pos()
  local hover = ui.is_window_hovered()
  for i, e in ipairs(list) do
    local cx = x + ((i - 1) % cols) * cw
    local cy = y + ((i - 1) // cols) * ch
    local over = hover and mx >= cx and mx < cx + is and my >= cy and my < cy + ch
    local total = c.conditions_total and c.conditions_total[e.d[1]] or 0
    A.condition_frame(dl, e.d, cx, cy, is, e.time and e.time / math.max(e.time, total))
    if e.time then A.text(dl, cx + is / 2, cy + is + s, A.C.number, A.seconds(e.time), 11, "center") end
    if over then condition_tip(e) end
  end
  ui.dummy(0, math.ceil(#list / cols) * ch)
end

-- ---------------------------------------------------------------- clicks, hovers, drops

-- Kite selected in the target frame; { since = the game's target then }, ended when it changes.
local self_pick = nil

local function target_key()
  return game.target and game.target.key or 0
end

local function unit_tooltip(c)
  if A.tip_begin() then
    A.tip_title(c.name, A.name_color(c))
    ui.text_disabled("Level " .. c.level .. (c.job_name and ("  " .. c.job_name) or ""))
    ui.text(string.format("HP %d / %d", c.hp, c.hp_max))
    if (c.sp_max or 0) > 0 then ui.text(string.format("SP %d / %d", c.sp, c.sp_max)) end
    if (c.distance or 0) > 0 then ui.text_disabled(string.format("%.0f away", c.distance)) end
    for _, e in ipairs(list_conditions(c)) do
      ui.text_colored(e.d[4] and A.C.good or A.C.bad, e.d[2] .. (e.time and "  " .. A.seconds(e.time) or ""))
    end
    if c.protect_break then ui.text_colored(A.C.pb[1], "Protect Break") end
    if c.drainable then ui.text_colored(A.C.drain, "Data Drain is ready") end
    if game.player and c.key == game.player.key then
      if not A.pad() then ui.text_disabled(self_pick and "Click: let go" or "Click: select") end
    elseif not A.pad() then
      ui.text_disabled(game.target and game.target.key == c.key and "Targeted" or "Click to target")
    end
    if A.is_party(c.key) and ui.drag_payload() then ui.text_disabled("Drop a skill or item to use on " .. c.name) end
    A.tip_end()
  end
end

-- A unit's button: click to target, hover for its tooltip, drop an item to use it on them.
local function interact(c, w, h, id)
  if ui.invisible_button(id, w, h) then
    if game.player and c.key == game.player.key then
      self_pick = not self_pick and { since = target_key() } or nil
    else
      self_pick = nil
      if not input.target(c.key) then A.toast("Can't target " .. c.name .. " now", A.C.dim) end
    end
  end
  local hovered = ui.is_item_hovered()
  if hovered then
    local pad, bumpers
    if input.targeting and A.controller() then pad, bumpers = input.targeting() end
    if not (pad or bumpers) then input.hover_target(c.key) end
    unit_tooltip(c)
  end
  if A.is_party(c.key) and ui.begin_drop_target() then
    A.use(A.dropped_action(), c.key)
    ui.end_drop_target()
  end
  return hovered
end

-- ---------------------------------------------------------------- unit frames

local function name_line(dl, c, left, y, right, size, info, acting)
  local s = A.s
  local level, font = "Lv " .. c.level, math.min(13, size - 2)
  local detail_y = y + ((size - font) / 2 + 1) * s
  A.text(dl, right, detail_y, A.C.number, level, font, "right")
  right = right - A.width(level, font * s) - 9 * s
  if info then
    font = font - 1
    if acting then info = A.fit(info, right - left - 78 * s, font) end
    A.text(dl, right, detail_y, acting and 0xffffd090 or A.C.text, info, font, "right")
    right = right - A.width(info, font * s) - 8 * s
  end
  A.text(dl, left, y, c == game.player and A.C.text or A.name_color(c), A.fit(c.name, right - left, size), size)
end

local function readout(dl, x, y, w, label, text, ratio, colors, key, small, color)
  local s = A.s
  local h = small and label == "SP" and 12 or 18
  local gap = (small and 23 or 56) * s
  local width = w - gap
  local size = small and math.min(14, h - 1) or 15
  local caption = small and 11 or 13
  A.text(dl, x, y + ((h - caption) // 2) * s, color or A.C.text, label, caption)
  A.bar(dl, x + gap, y, width, h * s, ratio, colors, key)
  size = size * math.min(1, (width - 6 * s) / A.width(text, size * s))
  A.text(dl, x + gap + width / 2, y + (h - size) * s / 2, A.C.number, text, size, "center")
end

local function portrait_frame(c, x, y, w, small, highlight)
  local s, dl = A.s, ui.draw_list()
  local unit = small and s * 2 / 3 or s
  local cx, cy = x + 48 * unit, y + 62 * unit
  local sp = (c.sp_max or 0) > 0
  local infection = not small and c.infection
  local bottom = small and 69 or 60 + (sp and 24 or 0) + (infection and 24 or 0)
  A.nine(dl, "frame", cx, y + 8 * unit, x + w - 9 * s, y + bottom * s, 20 * unit)
  if highlight then A.cursor(dl, cx, y + 18 * s, x + w - 10 * s, y + 68 * s, highlight) end
  A.portrait(dl, c, cx, cy, 43 * unit)
  if c.dead then A.text(dl, cx, cy - 8 * unit, A.C.bad, "Down", small and 12 or 15, "center") end
  -- Scale the round end with the portrait and keep the straight strip wide.
  local tint = A.alpha(0xffffffff, A.fade)
  local split = x + 96 * unit
  dl:image("tex/namebar.png", x, y, split, cy, tint, 0, 0, 96 / 270, 1)
  dl:image("tex/namebar.png", split, y, x + w, cy, tint, 96 / 270, 0, 1, 1)
  if c.heal_target then
    A.skill_icon(dl, "recovery", cx + 16 * unit, cy + 16 * unit, cx + 44 * unit, cy + 44 * unit)
  end
  local action = small and c.acting
  name_line(dl, c, x + 55 * unit, y + (small and 1 or 3) * s, x + w - 17 * s, small and 14 or 17, action and action.name or c.job_name, action)
  local bx, by = x + 100 * unit, y + (small and 24 or 33) * s
  local bw = x + w - 17 * s - bx
  readout(dl, bx, by, bw, "HP", A.amount(c.hp, c.hp_max), c.hp / math.max(1, c.hp_max), A.hp_colors(c), c.key, small)
  if sp then
    by = by + 24 * s
    readout(dl, bx, by, bw, "SP", A.amount(c.sp, c.sp_max), c.sp / c.sp_max, A.C.sp, c.key .. "sp", small)
  end
  if infection then
    local col = A.C.infection[c.infection_level] or A.C.infection.safe
    readout(dl, bx, by + 24 * s, bw, "Infection", infection .. "%", infection / math.max(1, c.infection_max or 100), { col, A.shade(col, 0.7) }, nil, false, col)
  end
end

local function player_frame(busy)
  local title, c = "Aero: player", game.player
  local fx, fy = A.at(0.006, 0.988)
  local fade = (A.busy() and not ui.layout_mode()) and 0.25 or fade_for(title, busy)
  ui.set_next_window_pos(fx, fy, "always", 0, 1)
  local bar = A.bar_pad() and settings.bar_layout ~= 4 and "Aero: cross hotbar" or A.bar_titles[1]
  if A.begin(title, frame_opts(settings.hotbar and bar), { panel = false, fade = fade }) then
    local s = A.s
    local w = 270 * s
    conditions(c)
    local x, y = ui.cursor_screen_pos()
    ui.drag_header(27 * s, y)
    portrait_frame(c, x, y, w)
    ui.dummy(w, 110 * s)
    A.over(x, y + 27 * s, function() interact(c, w, 83 * s, "##frame") end)
    remember(title)
  end
  A.finish()
end

-- ---------------------------------------------------------------- the target

local function protect_bar(dl, w, t)
  local s = A.s
  local x, y = ui.cursor_screen_pos()
  local label = t.drainable and "Data Drain!" or "Protect Break"
  local value = A.seconds(t.protect_break)
  A.plate(dl, x, y, x + w, y + 22 * s)
  A.text(dl, x + 6 * s, y + 3 * s, t.drainable and A.C.drain or A.C.pb[1], label, 13, nil, true)
  local bx = x + A.width(label, 13 * s) + 12 * s
  local right = x + w - 6 * s
  A.bar(dl, bx, y + 5 * s, right - bx - A.width(value, 13 * s) - 6 * s, 12 * s, t.protect_break / 300, A.C.pb)
  A.text(dl, right, y + 3 * s, A.C.number, value, 13, "right")
  ui.dummy(w, 22 * s)
end

-- The game gives no cast progress, so a light runs along a full bar.
local function cast_bar(dl, w, act)
  local x, y = ui.cursor_screen_pos()
  local s = A.s
  local h = 14 * s
  A.bar(dl, x, y, w, h, 1, act.item and A.C.hp or { 0xffffc070, 0xffc07020 })
  local t = (ui.time() * 0.9) % 1
  local gx = x + w * t
  dl:rect_gradient(math.max(x, gx - 50 * s), y, gx, y + h, 0x00ffffff, A.alpha(0x90ffffff, A.fade), A.alpha(0x90ffffff, A.fade), 0x00ffffff)
  local name = act.name .. (act.state == "requested" and " ..." or "")
  A.text(dl, x + 6 * s, y, A.C.text, A.fit(name, w - 12 * s, 12), 12)
  ui.dummy(w, h)
end

local function target_frame()
  if self_pick and target_key() ~= self_pick.since then self_pick = nil end
  local t = self_pick and game.player or game.target
  if t and (t.hp_max or 0) <= 0 then t = nil end
  if not t and not ui.layout_mode() then return end
  local title = "Aero: target"
  local fx, fy = A.at(0.5, 0.015)
  local fade = (A.busy() and not ui.layout_mode()) and 0.25 or 1
  ui.set_next_window_pos(fx, fy, "always", 0.5, 0)
  if A.begin(title, frame_opts(), { fade = fade }) then
    local s, dl = A.s, ui.draw_list()
    local x, y = ui.cursor_screen_pos()
    local w = 270 * s
    if not t then
      ui.text_disabled("Target")
      ui.dummy(w, 14 * s)
      A.finish()
      return
    end
    if t.drainable then
      local a = 0.5 + 0.3 * math.sin(ui.time() * 6)
      ui.draw_list("background"):image("tex/glow.png", x - 40 * s, y - 36 * s, x + w + 40 * s, y + 98 * s, A.alpha(A.C.drain, a * fade))
    end
    local info = t.job_name or ((t.distance or 0) > 0 and string.format("%.0f away", t.distance))
    ui.drag_header(19 * s, y)
    name_line(dl, t, x, y, x + w, 15, info)
    ui.dummy(w, 14 * s)
    x, y = ui.cursor_screen_pos()
    A.bar(dl, x, y, w, 14 * s, t.hp / math.max(1, t.hp_max), A.hp_colors(t), t.key)
    A.text(dl, x + 4 * s, y, A.C.text, t.dead and "Down" or "HP", 12)
    A.text(dl, x + w - 4 * s, y, A.C.number, A.amount(t.hp, t.hp_max), 12, "right")
    local h = 14 * s
    if A.is_party(t.key) and (t.sp_max or 0) > 0 then
      A.bar(dl, x, y + 18 * s, w, 4 * s, t.sp / t.sp_max, A.C.sp, t.key .. "sp")
      h = 22 * s
    end
    interact(t, w, h, "##frame")
    if t.protect_break then protect_bar(dl, w, t) end
    if t.acting then cast_bar(dl, w, t.acting) end
    conditions(t)
  end
  A.finish()
end

-- ---------------------------------------------------------------- the party list

local function party_list(busy)
  if #game.party < 2 and not ui.layout_mode() then return end
  local title = "Aero: party"
  local x, y = A.at(0.006, 0.988)
  local rows = settings.player and game.player and math.ceil(#list_conditions(game.player) / 10) or 0
  local offset = settings.player and (126 + 37 * math.min(rows, 2)) * A.k("Aero: player") or 0
  ui.set_next_window_pos(x, y - offset, "always", 0, 1)
  if A.begin(title, frame_opts(settings.minimap and "Aero: map"), { panel = false, fade = fade_for(title, busy) }) then
    local s = A.s
    local w, h = 238 * s, 73 * s
    for i = 2, #game.party do
      local c = game.party[i]
      ui.push_id(c.key)
      local targeted = game.target and game.target.key == c.key
      local rx, ry = ui.cursor_screen_pos()
      local hovered = interact(c, w, h, "##unit")
      portrait_frame(c, rx, ry, w, true, targeted and 1 or hovered and 0.45)
      conditions(c, true)
      ui.pop_id()
    end
    if #game.party < 2 then ui.text_disabled("No one with Kite") end
    remember(title)
  end
  A.finish()
end

-- ---------------------------------------------------------------- the enemy list

local function enemy_list()
  local title = "Aero: enemies"
  local x, y = A.at(0.988, 0.46)
  ui.set_next_window_pos(x, y, "always", 1, 0)
  local list = {}
  for _, e in ipairs(game.enemies) do if not e.dead then list[#list + 1] = e end end
  if #list == 0 and not ui.layout_mode() then return end
  table.sort(list, function(a, b) return (a.distance or 0) < (b.distance or 0) end)
  if A.begin(title, frame_opts(settings.infobar and "Aero: info bar"), { header = "Enemies  " .. #list }) then
    local s = A.s
    local w, h = 220 * s, 30 * s
    for i = 1, math.min(#list, 8) do
      local e = list[i]
      ui.push_id(e.key)
      local targeted = game.target and game.target.key == e.key
      local x0, y0 = ui.cursor_screen_pos()
      local hovered = interact(e, w, h, "##enemy")
      local dl = ui.draw_list()
      if targeted or hovered then A.cursor(dl, x0, y0, x0 + w, y0 + h, targeted and 1 or 0.45) end
      local f = e.hp / math.max(1, e.hp_max)
      if e.drainable then
        A.glyph(dl, "data_drain", x0 + 10 * s, y0 + h / 2, 6 * s, A.alpha(A.C.drain, 0.6 + 0.4 * math.sin(ui.time() * 6)))
      elseif targeted then
        dl:triangle_filled(x0 + 5 * s, y0 + 9 * s, x0 + 14 * s, y0 + h / 2, x0 + 5 * s, y0 + h - 9 * s, A.C.cyan)
      end
      local name_width = e.acting and 72 or 147
      A.text(dl, x0 + 22 * s, y0 + 2 * s, targeted and A.C.text or 0xffffc8b8, A.fit(e.name, name_width * s, 13), 13, nil, true)
      A.text(dl, x0 + w - 6 * s, y0 + 2 * s, A.C.number, string.format("%d%%", math.floor(f * 100 + 0.5)), 12, "right", true)
      if e.acting then
        A.text(dl, x0 + w - 44 * s, y0 + 2 * s, 0xffffd090, A.fit(e.acting.name, 78 * s, 11), 11, "right", true)
      end
      A.bar(dl, x0 + 22 * s, y0 + 19 * s, w - 30 * s, 6 * s, f, A.hp_colors(e), e.key)
      ui.pop_id()
    end
    if #list > 8 then ui.text_disabled("+" .. (#list - 8) .. " more") end
    if #list == 0 then ui.text_disabled("No enemies") end
    if not A.pad() then ui.text_disabled("Click: target   Tab: next   Esc: let go") end
  end
  A.finish()
end

on("frame", function()
  if not A.in_world() then return end
  hide_parts()
  if game.dialog and not ui.layout_mode() then return end
  local busy = settings.fade_idle and active()
  if settings.player and game.player then player_frame(busy) end
  if settings.target then target_frame() end
  if settings.party then party_list(busy) end
  if settings.enemies then enemy_list() end
end)
