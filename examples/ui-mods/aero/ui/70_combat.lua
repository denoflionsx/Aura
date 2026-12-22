-- Floating numbers, nameplates, and a damage meter (done, healing or taken; per fight or session).

local floats = {}
local names, jobs = {}, {}
local function new_fight() return { start = ui.time(), stop = nil, done = {}, healed = {}, taken = {} } end
local fight = new_fight()
local total = { start = ui.time(), done = {}, healed = {}, taken = {} }

local MODES = { { "done", "Damage" }, { "healed", "Healing" }, { "taken", "Taken" } }

local function remember(key)
  local c = A.find(key)
  if c then names[key] = c.name; jobs[key] = c.job end
  return c
end

local function add(t, key, n) t[key] = (t[key] or 0) + n end

on("battle", function(started)
  if started then
    fight = new_fight()
  else
    fight.stop = ui.time()
    local sum = 0
    for _, n in pairs(fight.done) do sum = sum + n end
    local secs = math.max(1, fight.stop - fight.start)
    if sum > 0 then
      A.toast(string.format("Victory: %s damage in %.0fs (%.0f DPS)", A.short(sum), secs, sum / secs), A.C.good)
    end
  end
end)

on("damage", function(ev)
  local victim = remember(ev.target)
  if ev.source then remember(ev.source) end
  local amount = ev.amount or 0
  if not ev.miss and amount > 0 then
    if ev.heal then
      if ev.source then add(fight.healed, ev.source, amount); add(total.healed, ev.source, amount) end
    elseif not ev.sp then
      if ev.source and A.is_party(ev.source) then add(fight.done, ev.source, amount); add(total.done, ev.source, amount) end
      if A.is_party(ev.target) then add(fight.taken, ev.target, amount); add(total.taken, ev.target, amount) end
    end
  end
  if not settings.combat_text or not victim or not victim.pos then return end
  local col
  if ev.miss then col = A.C.dim
  elseif ev.sp then col = A.C.sp[1]
  elseif ev.heal then col = A.C.good
  elseif A.is_party(ev.target) then col = 0xffff6a5a
  else col = ev.crit and 0xffffe070 or 0xfffffaf0 end
  local p = victim.pos
  floats[#floats + 1] = {
    text = ev.miss and "Miss" or ((ev.heal and "+" or "") .. amount .. (ev.crit and "!" or "")),
    color = col, crit = ev.crit, key = ev.target, t = ui.time(), skill = ev.skill,
    pos = { x = p.x, y = p.y, z = p.z }, dx = (math.random() - 0.5) * 60,
  }
end)

local function draw_floats()
  local dl = ui.draw_list("foreground")
  local now = ui.time()
  local k = A.k()
  local i = 1
  while i <= #floats do
    local f = floats[i]
    local age = now - f.t
    if age > 1.4 then
      table.remove(floats, i)
    else
      local c = A.find(f.key)
      local pos = c and c.pos or f.pos
      local sx, sy, front = ui.world_to_screen(pos.x, pos.y, pos.z + 150)
      if sx and front then
        -- Rises and slows; crits pop large and settle.
        local rise = (1 - (1 - math.min(1, age / 1.4)) ^ 2) * 70 * k
        local size = settings.text_size * k * (f.crit and (1.5 + math.max(0, 0.2 - age) * 3) or 1)
        local a = math.min(1, (1.4 - age) / 0.4)
        ui.push_font(settings.font, size)
        local tw = ui.text_size(f.text)
        local x, y = sx + f.dx * k - tw / 2, sy - rise
        for _, o in ipairs({ { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { 1.5, 1.5 } }) do
          dl:text(x + o[1] * 1.5, y + o[2] * 1.5, A.alpha(0xff021018, a * 0.9), f.text)
        end
        dl:text(x, y, A.alpha(f.color, a), f.text)
        ui.pop_font()
        if f.skill and age < 1.0 then
          ui.push_font(settings.font, 12 * k)
          local sw = ui.text_size(f.skill)
          dl:text(sx + f.dx * k - sw / 2 + 1, y - 13 * k + 1, A.alpha(0xff021018, a), f.skill)
          dl:text(sx + f.dx * k - sw / 2, y - 13 * k, A.alpha(0xffbfe8f4, a), f.skill)
          ui.pop_font()
        end
      end
      i = i + 1
    end
  end
end

local function draw_nameplates()
  local dl = ui.draw_list("background")
  local k = A.k()
  local sc = game.screen
  A.s, A.fade = k, 1
  for _, e in ipairs(game.enemies) do
    if not e.dead and (e.distance or 0) < 3000 then
      local sx, sy, front = ui.world_to_screen(e.pos.x, e.pos.y, e.pos.z + 190)
      if sx and front and sx > sc.x and sx < sc.x + sc.w and sy > sc.y and sy < sc.y + sc.h then
        local targeted = game.target and game.target.key == e.key
        local w, h = (targeted and 120 or 90) * k, (targeted and 9 or 6) * k
        local x, y = sx - w / 2, sy
        if e.drainable then
          dl:image("tex/glow.png", x - 24 * k, y - 22 * k, x + w + 24 * k, y + h + 18 * k, A.alpha(A.C.drain, 0.6 + 0.3 * math.sin(ui.time() * 6)))
        end
        local f = e.hp / math.max(1, e.hp_max)
        A.bar(dl, x, y, w, h, f, A.hp_colors(e), e.key .. "np")
        if targeted then dl:rect(x - 2, y - 2, x + w + 2, y + h + 2, A.C.cyan, 4 * k, 1.5) end
        local label = e.name .. "  " .. e.level
        A.text(dl, sx, y - 17 * k, targeted and A.C.text or 0xffffd0c4, label, targeted and 14 or 12, "center")
        local yy = y + h + 2 * k
        if e.acting then
          A.text(dl, sx, yy, 0xffffc070, e.acting.name, 12, "center")
          yy = yy + 14 * k
        end
        if targeted and e.protect_break then
          A.bar(dl, x, yy + 2 * k, w, 4 * k, e.protect_break / 300, A.C.pb)
        end
      end
    end
  end
end

-- ---------------------------------------------------------------- the meter

local function meter_window()
  local title = "Aero: meter"
  local x, y = A.at(0.988, 0.975) -- (the bottom right: the target's conditions are beside its frame)
  if A.action_top and A.action_right + 282 * A.k(title) > x and A.action_top > game.screen.y + game.screen.h * 0.66 then
    y = A.action_top - 6 * A.k(title)
  end
  ui.set_next_window_pos(x, y, "always", 1, 1)
  if A.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }) then
    local s = A.s
    local w = 250 * s
    local per_fight = settings.meter_fight ~= false
    local src = per_fight and fight or total
    local secs = math.max(1, ((src == fight and (fight.stop or ui.time())) or ui.time()) - src.start)
    local mode = MODES[settings.meter_mode] or MODES[1]
    -- The header: the encounter's time, the party's per second; the mode and the scope as buttons.
    local rows, top, sum = {}, 0, 0
    for key, n in pairs(src[mode[1]]) do
      rows[#rows + 1] = { key = key, n = n }
      top = math.max(top, n)
      sum = sum + n
    end
    table.sort(rows, function(a, b) return a.n > b.n end)
    local dl = ui.draw_list()
    local hx, hy = ui.cursor_screen_pos()
    A.text(dl, hx, hy, A.C.cyan, string.format("%d:%02d", secs // 60, secs // 1 % 60), 16)
    A.text(dl, hx + w, hy + 1 * s, A.C.number, string.format("%s  %.0f/s", A.short(sum), sum / secs), 14, "right")
    ui.dummy(w, 22 * s)
    if A.button("##mode", mode[2], 90 * s, 22 * s, { size = 12 }) then settings.meter_mode = settings.meter_mode % #MODES + 1 end
    if ui.is_item_hovered() then ui.tooltip("Show the next: damage done, healing, damage taken") end
    ui.same_line(0, 4 * s)
    if A.button("##scope", per_fight and "This fight" or "Session", 90 * s, 22 * s, { size = 12 }) then settings.meter_fight = not per_fight end
    ui.same_line(0, 4 * s)
    if A.button("##reset", "Reset", w - 188 * s, 22 * s, { size = 12 }) then fight = new_fight(); total = { start = ui.time(), done = {}, healed = {}, taken = {} } end
    for i = 1, math.min(#rows, settings.meter_rows) do
      local r = rows[i]
      local bx, by = ui.cursor_screen_pos()
      local h = 20 * s
      local col = A.JOB_COLORS[jobs[r.key]] or A.C.dim
      A.bar(dl, bx, by, w, h, r.n / math.max(1, top), { A.shade(col, 1.1), A.shade(col, 0.55) })
      if jobs[r.key] then A.job_icon(dl, jobs[r.key], bx + 3 * s, by + 2 * s, bx + 19 * s, by + h - 2 * s) end
      A.text(dl, bx + 24 * s, by + 2 * s, A.C.text, names[r.key] or "?", 13)
      A.text(dl, bx + w - 6 * s, by + 2 * s, A.C.text, string.format("%s  %.0f/s  %d%%", A.short(r.n), r.n / secs, r.n * 100 // math.max(1, sum)), 12, "right")
      ui.dummy(w, h + 3 * s)
    end
    if #rows == 0 then ui.text_disabled("Nothing yet " .. (per_fight and "this fight" or "this session")) end
  end
  A.finish()
end

on("frame", function()
  if not A.in_world() then floats = {} return end
  if settings.combat_text then hud.hide("damage_numbers") else hud.show("damage_numbers") end
  if settings.nameplates then draw_nameplates() end
  if settings.combat_text then draw_floats() end
  -- In battle, and for a while after it (to read the result), or always (the info bar's button).
  local after = fight.stop and ui.time() - fight.stop < 20 and next(fight.done)
  if settings.meter and (ui.layout_mode() or not (game.dialog or menu.current() or A.open.hub) and (game.battle.active or after or settings.meter_always)) then
    meter_window()
  end
end)
