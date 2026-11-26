-- Unit frames (Kite, the target) in the shape of the game's party panel, with conditions in a
-- table to the right; the party and enemy lists. A click targets; your own frame selects you in
-- the target frame only (the game can't target Kite). Frames fade when idle.

local function frame_opts()
  return { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }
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

local function hurt(c)
  return c and (c.hp < c.hp_max or (c.sp_max or 0) > 0 and c.sp < c.sp_max or next(c.conditions or {}) ~= nil)
end

local function active()
  if game.battle.active or game.target then return true end
  for _, c in ipairs(game.party) do if hurt(c) then return true end end
  return false
end

-- ---------------------------------------------------------------- conditions

local function list_conditions(c)
  local out = {}
  for _, d in ipairs(A.CONDITIONS) do
    local t = c.conditions and c.conditions[d[1]]
    if t and t ~= 0 then out[#out + 1] = { d = d, t = t } end
  end
  return out
end

local function condition_cell(dl, c, e, x, y, is)
  local s = A.s
  A.well(dl, x, y, x + is, y + is)
  A.condition_icon(dl, e.d, x + 2, y + 2, x + is - 2, y + is - 2)
  if e.d[3] and e.t > 1 then
    local total = c.conditions_total and c.conditions_total[e.d[1]] or e.t
    A.sweep(dl, x + 1, y + 1, x + is - 1, y + is - 1, e.t / math.max(e.t, total))
  end
  dl:rect(x, y, x + is, y + is, A.alpha(e.d[4] and A.C.good or A.C.bad, 0.85 * A.fade), 3 * s, 1)
end

-- Icon, name and time left, `rows` to a column; returns its size.
local function condition_table(dl, x, y, c, rows)
  local s = A.s
  local list = list_conditions(c)
  if #list == 0 then return 0, 0 end
  local rh, cw = 22 * s, 118 * s
  local cols = math.ceil(#list / rows)
  local used = math.min(#list, rows)
  local w, h = cols * cw + 8 * s, used * rh + 8 * s
  A.panel(dl, x, y, x + w, y + h)
  for i, e in ipairs(list) do
    local col, row = (i - 1) // rows, (i - 1) % rows
    local cx, cy = x + 4 * s + col * cw, y + 4 * s + row * rh
    condition_cell(dl, c, e, cx, cy + 1 * s, rh - 2 * s)
    A.text(dl, cx + rh + 3 * s, cy + 3 * s, e.d[4] and A.C.text or 0xffffc8c0, e.d[2], 12, nil, true)
    if e.d[3] and e.t > 1 then
      A.text(dl, cx + cw - 8 * s, cy + 3 * s, A.C.number, A.seconds(e.t) .. "s", 12, "right", true)
    end
  end
  return w, h
end

-- Icons in a line (the party list); returns the height.
local function condition_strip(dl, x, y, w, c, size)
  local s = A.s
  local is = (size or 18) * s
  local cx, rows, any = x, 1, false
  for _, e in ipairs(list_conditions(c)) do
    any = true
    if cx + is > x + w + 0.5 then cx = x; rows = rows + 1 end
    local cy = y + (rows - 1) * (is + 3 * s)
    condition_cell(dl, c, e, cx, cy, is)
    if e.d[3] and e.t > 1 then
      A.text(dl, cx + is / 2, cy + is - 9 * s, A.C.number, A.seconds(e.t), 10, "center")
    end
    cx = cx + is + 3 * s
  end
  return any and rows * (is + 3 * s) or 0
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
      ui.text_colored(e.d[4] and A.C.good or A.C.bad, e.d[2] .. (e.d[3] and e.t > 1 and ("  " .. A.seconds(e.t) .. "s") or ""))
    end
    if c.protect_break then ui.text_colored(A.C.pb[1], "Protect Break") end
    if c.drainable then ui.text_colored(A.C.drain, "Data Drain is ready") end
    if game.player and c.key == game.player.key then
      if not A.pad() then ui.text_disabled(self_pick and "Click: let go" or "Click: select") end
    elseif A.can_target and not A.pad() then
      ui.text_disabled(game.target and game.target.key == c.key and "Targeted" or "Click to target")
    end
    if ui.drag_payload() then ui.text_disabled("Drop an item to use it on " .. c.name) end
    A.tip_end()
  end
end

-- A unit's button: click to target, hover for its tooltip, drop an item to use it on them.
local function interact(c, w, h, id)
  if ui.invisible_button(id, w, h) then
    if game.player and c.key == game.player.key then
      self_pick = not self_pick and { since = target_key() } or nil
    elseif A.can_target then
      self_pick = nil
      if not input.target(c.key) then A.toast("Can't target " .. c.name .. " now", A.C.dim) end
    end
  end
  local hovered = ui.is_item_hovered()
  if hovered then
    if A.can_target then input.hover_target(c.key) end
    unit_tooltip(c)
  end
  if A.is_party(c.key) and ui.begin_drop_target() then
    local item = ui.accept_drop("item")
    if item then
      local cat, iid = item:match("(%d+):(%d+)")
      local ok, why = menu.act("use_item", { category = tonumber(cat), id = tonumber(iid) }, c.key)
      if not ok then A.toast("Can't use that now: " .. why, A.C.bad) end
    end
    ui.end_drop_target()
  end
  return hovered
end

-- ---------------------------------------------------------------- the party panel's shape

-- A plate with a label (at lx) and a bar; returns its height.
local function bar_plate(dl, x, y, w, label, frac, colors, key, label_color, lx)
  local s = A.s
  local h = 18 * s
  lx = lx or x + 6 * s
  A.plate(dl, x, y, x + w, y + h)
  A.text(dl, lx, y + 1 * s, label_color or A.C.text, label, 13, nil, true)
  local bx = math.max(lx + A.width(label, 13 * s) + 6 * s, lx + 22 * s)
  A.bar(dl, bx, y + 4 * s, x + w - bx - 6 * s, h - 8 * s, frac, colors, key)
  return h
end

-- Yellow numbers on a black plate; returns its height.
local function number_plate(dl, x, y, w, text, color)
  local s = A.s
  local h = 18 * s
  A.well(dl, x, y, x + w, y + h)
  A.text(dl, x + w / 2, y + 1 * s, color or A.C.number, text, 15, "center")
  return h
end

-- Returns the clickable part (below the name tube, which is the drag handle) and the height.
local function big_frame(c, w)
  local s = A.s
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local r = 34 * s
  local cx, cy = x + r + 4 * s, y + r + 8 * s
  local tube_h = 26 * s
  A.nine(dl, "namebar", cx, y + 2 * s, x + w, y + 2 * s + tube_h, 2 * s, A.alpha(0xffffffff, A.fade), tube_h * 18 / 32)
  local nx = cx + r + 8 * s
  A.text(dl, nx, y + 6 * s, A.C.text, c.name, 16)
  local right = x + w - tube_h * 0.55
  local lv = "Lv " .. c.level
  A.text(dl, right, y + 7 * s, A.C.number, lv, 13, "right")
  local info = c.job_name or ((c.distance or 0) > 0 and string.format("%.0f away", c.distance)) or nil
  if info then
    A.text(dl, right - A.width(lv, 13 * s) - 8 * s, y + 8 * s, c.job_name and 0xffd8f0ff or A.C.dim, info, 12, "right", true)
  end
  local px = cx + r - 12 * s -- (plates start under the ring)
  local pw = x + w - px
  local lx = cx + r + 6 * s
  local py = y + tube_h + 6 * s
  local nx0 = lx + 8 * s
  py = py + bar_plate(dl, px, py, pw, "HP", c.hp / math.max(1, c.hp_max), A.hp_colors(c), c.key, nil, lx) + 1 * s
  py = py + number_plate(dl, nx0, py, x + w - nx0, A.amount(c.hp, c.hp_max)) + 4 * s
  if A.is_party(c.key) and (c.sp_max or 0) > 0 then
    py = py + bar_plate(dl, px, py, pw, "SP", c.sp / math.max(1, c.sp_max), A.C.sp, c.key .. "sp", nil, lx) + 1 * s
    py = py + number_plate(dl, nx0, py, x + w - nx0, A.amount(c.sp, c.sp_max)) + 4 * s
  end
  if c.infection then
    local col = A.C.infection[c.infection_level] or A.C.infection.safe
    local h = bar_plate(dl, px, py, pw - 60 * s, "Infection", c.infection / math.max(1, c.infection_max or 100),
      { col, A.shade(col, 0.7) }, nil, col, lx)
    A.well(dl, px + pw - 56 * s, py, px + pw, py + h)
    A.text(dl, px + pw - 28 * s, py + 1 * s, col, c.infection .. "%", 13, "center")
    py = py + h + 4 * s
  end
  if c.portrait or c.job then
    A.portrait(dl, c, cx, cy, r)
  else
    dl:image("tex/bubble.png", cx - r, cy - r, cx + r, cy + r, A.alpha(c.protect_break and 0xffffc040 or 0xffe05040, A.fade))
    A.text(dl, cx, cy - 13 * s, A.C.text, tostring(c.level), 22, "center")
    local e = r * 0.12
    dl:image("tex/ring.png", cx - r - e, cy - r - e, cx + r + e, cy + r + e, A.alpha(0xffffffff, A.fade))
  end
  if c.dead then A.text(dl, cx, cy - 8 * s, A.C.bad, "Down", 15, "center") end
  local H = math.max(py - y, cy + r + 4 * s - y)
  return x, y + tube_h + 4 * s, w, H - tube_h - 4 * s, H
end

-- extra(dl, x, y, w) draws under the frame and returns its height.
local function frame_window(title, c, fx, fy, pivot_x, fade, extra)
  ui.set_next_window_pos(fx, fy, "always", pivot_x, 1)
  if A.begin(title, frame_opts(), { panel = false, fade = fade }) then
    local s = A.s
    local w = 270 * s
    local x0, y0 = ui.cursor_screen_pos()
    local bx, by, bw, bh, H = big_frame(c, w)
    local dl = ui.draw_list()
    local tw, th = condition_table(dl, x0 + w + 6 * s, y0 + 6 * s, c, 5)
    local more = extra and extra(dl, x0 + 40 * s, y0 + H + 4 * s, w - 40 * s) or 0
    ui.dummy(w + (tw > 0 and tw + 6 * s or 0), math.max(H + (more > 0 and more + 4 * s or 0), th + 6 * s))
    A.over(bx, by, function() interact(c, bw, bh, "##frame") end)
    remember(title)
  end
  A.finish()
end

-- ---------------------------------------------------------------- Kite

local function player_frame()
  local title = "Aero: player"
  local fx, fy = A.at(0.5, 0.86)
  local fade = (A.busy() and not ui.layout_mode()) and 0.25 or fade_for(title, active())
  frame_window(title, game.player, fx - 14 * A.k(title), fy, 1, fade)
end

-- ---------------------------------------------------------------- the target

-- The game gives no cast progress: a light runs along a full bar.
local function cast_bar(dl, x, y, w, act)
  local s = A.s
  local h = 14 * s
  A.bar(dl, x, y, w, h, 1, act.item and A.C.hp or { 0xffffc070, 0xffc07020 })
  local t = (ui.time() * 0.9) % 1
  local gx = x + w * t
  dl:rect_gradient(math.max(x, gx - 50 * s), y, gx, y + h, 0x00ffffff, A.alpha(0x90ffffff, A.fade), A.alpha(0x90ffffff, A.fade), 0x00ffffff)
  A.text(dl, x + 6 * s, y - 1 * s, A.C.text, act.name .. (act.state == "requested" and " ..." or ""), 12)
  return h + 4 * s
end

local function target_frame()
  if self_pick and target_key() ~= self_pick.since then self_pick = nil end
  local t = self_pick and game.player or game.target
  if t and (t.hp_max or 0) <= 0 then t = nil end -- (objects)
  local title = "Aero: target"
  local fx, fy = A.at(0.5, 0.86)
  if not t then
    if not ui.layout_mode() then return end
    ui.set_next_window_pos(fx + 14 * A.k(title), fy, "always", 0, 1)
    if A.begin(title, frame_opts()) then
      ui.dummy(270 * A.s, 90 * A.s)
      ui.text_disabled("Target")
    end
    A.finish()
    return
  end
  local fade = (A.busy() and not ui.layout_mode()) and 0.25 or 1
  if t.drainable then
    local k = A.k(title)
    local a = 0.5 + 0.3 * math.sin(ui.time() * 6)
    ui.draw_list("background"):image("tex/glow.png", fx - 20 * k, fy - 170 * k, fx + 330 * k, fy + 20 * k, A.alpha(A.C.drain, a))
  end
  frame_window(title, t, fx + 14 * A.k(title), fy, 0, fade, function(dl, x, y, w)
    local h = 0
    if t.protect_break then
      h = bar_plate(dl, x, y, w, t.drainable and "Data Drain!" or "Protect Break", t.protect_break / 300, A.C.pb, nil,
        t.drainable and A.C.drain or A.C.pb[1]) + 4 * A.s
    end
    if t.acting then h = h + cast_bar(dl, x, y + h, w, t.acting) end
    return h
  end)
end

-- ---------------------------------------------------------------- the party list

local function party_list()
  local title = "Aero: party"
  local x, y = A.at(0.012, 0.30)
  ui.set_next_window_pos(x, y, "always", 0, 0)
  if #game.party < 2 and not ui.layout_mode() then return end
  if A.begin(title, frame_opts(), { header = "Party", fade = fade_for(title, active()) }) then
    local s = A.s
    local w, h = 240 * s, 42 * s
    for i = 2, #game.party do
      local c = game.party[i]
      ui.push_id(c.key)
      local targeted = game.target and game.target.key == c.key
      local rx, ry = ui.cursor_screen_pos()
      local hovered = interact(c, w, h, "##unit")
      local dl = ui.draw_list()
      if targeted or hovered then A.cursor(dl, rx, ry, rx + w, ry + h, targeted and 1 or 0.45) end
      A.well(dl, rx + 3 * s, ry + 5 * s, rx + 33 * s, ry + 37 * s)
      A.job_icon(dl, c.job, rx + 6 * s, ry + 8 * s, rx + 30 * s, ry + 34 * s, c.dead and A.alpha(0xff606060, A.fade) or nil)
      A.text(dl, rx + 40 * s, ry + 2 * s, A.name_color(c), c.name, 14)
      A.text(dl, rx + w - 6 * s, ry + 3 * s, A.C.number, "Lv " .. c.level, 12, "right", true)
      local bx, bw = rx + 40 * s, w - 46 * s
      A.bar(dl, bx, ry + 21 * s, bw, 10 * s, c.hp / math.max(1, c.hp_max), A.hp_colors(c), c.key)
      A.text(dl, bx + bw - 4 * s, ry + 19 * s, A.C.number, A.amount(c.hp, c.hp_max), 12, "right")
      if (c.sp_max or 0) > 0 then
        A.bar(dl, bx, ry + 34 * s, bw, 4 * s, c.sp / math.max(1, c.sp_max), A.C.sp, c.key .. "sp")
      end
      if c.acting then A.text(dl, bx + 4 * s, ry + 19 * s, 0xffffd090, c.acting.name, 12) end
      local cx, cy = ui.cursor_screen_pos()
      local ch = condition_strip(dl, cx + 40 * s, cy, bw, c, 18)
      if ch > 0 then ui.dummy(w, ch) end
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
  if A.begin(title, frame_opts(), { header = "Enemies  " .. #list }) then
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
      A.text(dl, x0 + 22 * s, y0 + 2 * s, targeted and A.C.text or 0xffffc8b8, e.name, 13, nil, true)
      A.text(dl, x0 + w - 6 * s, y0 + 2 * s, A.C.number, string.format("%d%%", math.floor(f * 100 + 0.5)), 12, "right", true)
      if e.acting then
        A.text(dl, x0 + w - 44 * s, y0 + 2 * s, 0xffffd090, e.acting.name, 11, "right", true)
      end
      A.bar(dl, x0 + 22 * s, y0 + 19 * s, w - 30 * s, 6 * s, f, A.hp_colors(e), e.key)
      ui.pop_id()
    end
    if #list > 8 then ui.text_disabled("+" .. (#list - 8) .. " more") end
    if #list == 0 then ui.text_disabled("No enemies") end
    if A.can_target and not A.pad() then ui.text_disabled("Click: target   Tab: next   Esc: let go") end
  end
  A.finish()
end

on("frame", function()
  if not A.in_world() then return end
  hide_parts()
  if settings.player and game.player then player_frame() end
  if settings.target then target_frame() end
  if settings.party then party_list() end
  if settings.enemies then enemy_list() end
end)
