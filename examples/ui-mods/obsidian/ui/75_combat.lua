-- Combat: floating numbers over whoever took them (on "damage", ui.world_to_screen, the
-- foreground draw list, fonts at any size), nameplates over the enemies (the background draw
-- list), a damage meter (damage done, healing, damage taken; per fight or overall), and a combat
-- log in the monospaced font. An Elemental Hit (ev.elemental, ev.element) pops in the element's
-- colour with its name over it, in place of the game's popup; a critical (ev.crit) pops gold with
-- CRITICAL over it. The game's own numbers, Elemental Hit popup and CRITICAL text are hidden while
-- ours show (hud.hide "damage_numbers", "elemental_hit", "critical_hit").

local floats = {}
local names = {}        -- key -> name, kept after a character is gone
local jobs = {}         -- key -> job, for the meter's colours
local fight = { start = 0, stop = nil, done = {}, healed = {}, taken = {} }
local total = { done = {}, healed = {}, taken = {} }
local log_lines = {}

local MODES = { "Damage done", "Healing", "Damage taken" }
local ELEMENT_COLORS = { Earth = 0xffc8a050, Water = 0xff58a8ff, Fire = 0xffff6a38, Wood = 0xff68d860, Thunder = 0xfff8e048, Darkness = 0xffb070ff }
local MODE_KEYS = { "done", "healed", "taken" }

local function remember(key)
  local c = O.find(key)
  if c then names[key] = c.name; jobs[key] = c.job end
  return c
end

local function add(t, key, n)
  t[key] = (t[key] or 0) + n
end

on("battle", function(started)
  if started then
    fight = { start = ui.time(), stop = nil, done = {}, healed = {}, taken = {} }
    O.toast("Battle!", O.C.bad, "data_battle")
  else
    fight.stop = ui.time()
    local sum = 0
    for _, n in pairs(fight.done) do sum = sum + n end
    O.toast(string.format("Battle over: %s damage in %.0fs", O.short(sum), fight.stop - fight.start), O.C.good, "data_battle")
  end
end)

on("damage", function(ev)
  local victim = remember(ev.target)
  if ev.source then remember(ev.source) end
  local amount = ev.amount or 0
  -- The meter: who did what (party members only on the left: an enemy's damage counts as taken).
  if not ev.miss and amount > 0 then
    if ev.heal then
      if ev.source then add(fight.healed, ev.source, amount); add(total.healed, ev.source, amount) end
    elseif not ev.sp then
      if ev.source and O.is_party(ev.source) then add(fight.done, ev.source, amount); add(total.done, ev.source, amount) end
      if O.is_party(ev.target) then add(fight.taken, ev.target, amount); add(total.taken, ev.target, amount) end
    end
  end
  -- The log.
  local who = ev.source and (names[ev.source] or "?") or "-"
  local what = ev.skill or (ev.heal and "Heal" or "Attack")
  if ev.skill_id and game.skill_info(ev.skill_id) and settings.combat_ids then what = what .. " #" .. ev.skill_id end -- (ids: skill_id, source_id, target_id)
  if settings.combat_ids and ev.source_id then who = (names[ev.source] or "?") .. "#" .. ev.source_id end
  local whom = (names[ev.target] or "?") .. (settings.combat_ids and ev.target_id and ("#" .. ev.target_id) or "")
  local line = string.format("%6.1f  %-12s %-14s %-12s %s%s%s", ui.time() - fight.start, who:sub(1, 12), what:sub(1, 14),
    whom:sub(1, 12), ev.miss and "MISS" or (ev.heal and "+" or "") .. amount, ev.sp and " SP" or "", (ev.crit and " (crit)" or "") .. (ev.elemental and (" (" .. (ev.element or "elemental") .. ")") or ""))
  table.insert(log_lines, { line, ev.heal and O.C.good or ev.miss and O.C.dim or O.is_party(ev.target) and O.C.bad or O.C.text })
  while #log_lines > 200 do table.remove(log_lines, 1) end
  -- The number over the victim.
  if not settings.combat_text then return end
  local col
  if ev.miss then col = O.C.dim
  elseif ev.sp then col = 0xff7ab8ff
  elseif ev.heal then col = O.C.good
  elseif O.is_party(ev.target) then col = 0xffff5a48
  elseif ev.elemental then col = ELEMENT_COLORS[ev.element] or 0xffffd040
  else col = ev.crit and 0xffffd040 or 0xfffff4e0 end
  local pos = victim and victim.pos
  if not pos then return end
  floats[#floats + 1] = {
    text = ev.miss and "Miss" or ((ev.heal and "+" or "") .. amount),
    color = col, crit = ev.crit or ev.elemental, key = ev.target, t = ui.time(),
    pos = { x = pos.x, y = pos.y, z = pos.z }, dx = (math.random() - 0.5) * 50,
    skill = ev.elemental and ((ev.element and (ev.element:upper() .. " ") or "") .. "ELEMENTAL HIT")
      or (ev.crit and ((ev.skill and (ev.skill .. "  ") or "") .. "CRITICAL")) or ev.skill,
  }
end)

local function draw_floats()
  local dl = ui.draw_list("foreground")
  local now = ui.time()
  local k = O.k()
  local i = 1
  while i <= #floats do
    local f = floats[i]
    local age = now - f.t
    if age > 1.3 then
      table.remove(floats, i)
    else
      local c = O.find(f.key)
      local pos = c and c.pos or f.pos
      local sx, sy, front = ui.world_to_screen(pos.x, pos.y, pos.z + 150)
      if sx and front then
        local rise = age * 70 * k
        -- Crits pop: bigger at first, settling.
        local size = settings.text_size * k * (f.crit and (settings.text_crits * (1 + math.max(0, 0.25 - age) * 2)) or 1)
        local a = math.min(1, (1.3 - age) / 0.4)
        ui.push_font(settings.font, size)
        local tw = ui.text_size(f.text)
        local x, y = sx + f.dx * k - tw / 2, sy - rise
        for _, o in ipairs({ { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } }) do
          dl:text(x + o[1] * 1.5, y + o[2] * 1.5, O.alpha(0xff000000, a * 0.9), f.text)
        end
        dl:text(x, y, O.alpha(f.color, a), f.text)
        ui.pop_font()
        if f.skill and age < 0.9 then
          ui.push_font(settings.font, 11 * k)
          local sw = ui.text_size(f.skill)
          dl:text(sx + f.dx * k - sw / 2 + 1, y - 12 * k + 1, O.alpha(0xff000000, a), f.skill)
          dl:text(sx + f.dx * k - sw / 2, y - 12 * k, O.alpha(O.C.dim, a), f.skill)
          ui.pop_font()
        end
      end
      i = i + 1
    end
  end
end

local function draw_nameplates()
  local dl = ui.draw_list("background")
  local k = O.k()
  local w, h = 84 * k, 7 * k
  local sc = game.screen
  ui.push_font(settings.font, 12 * k)
  for _, e in ipairs(game.enemies) do
    if not e.dead and (e.distance or 0) < 3000 then
      local sx, sy, front = ui.world_to_screen(e.pos.x, e.pos.y, e.pos.z + 190)
      if sx and front and sx > sc.x and sx < sc.x + sc.w and sy > sc.y and sy < sc.y + sc.h then
        local x, y = sx - w / 2, sy
        local targeted = game.target and game.target.key == e.key
        if e.drainable then
          dl:image("icons/ui_glow.png", x - 20 * k, y - 18 * k, x + w + 20 * k, y + h + 14 * k, O.alpha(O.C.drain, 0.6 + 0.3 * math.sin(ui.time() * 6)))
        end
        dl:rect_filled(x - 1, y - 1, x + w + 1, y + h + 1, targeted and settings.accent or 0xff000000)
        dl:rect_filled(x, y, x + w, y + h, 0xff2a0c08)
        dl:rect_filled(x, y, x + w * e.hp / math.max(1, e.hp_max), y + h, e.protect_break and O.C.neutral or O.C.enemy)
        dl:image("icons/ui_bar.png", x, y, x + w * e.hp / math.max(1, e.hp_max), y + h)
        local label = e.name .. "  " .. e.level
        local tw = ui.text_size(label)
        dl:text(sx - tw / 2 + 1, y - 15 * k + 1, 0xc0000000, label)
        dl:text(sx - tw / 2, y - 15 * k, targeted and 0xffffffff or 0xffd8c8c0, label)
        if e.acting then
          local aw = ui.text_size(e.acting.name)
          dl:text(sx - aw / 2, y + h + 2, 0xffd88a30, e.acting.name)
        end
      end
    end
  end
  -- The people near (game.npcs: x, y over their heads), their names; the targeted one brighter, a
  -- merchant's or a keeper's kind under it. An online player's plate also has their level and class
  -- and a thin HP bar (a player's level, job_name, hp in game.npcs), green when in Kite's party.
  local STAFF = { moderator = "[MOD] ", gm = "[GM] ", admin = "[ADMIN] " }
  local KINDS = { merchant = "Merchant", elf_shop = "Elf shop", save_keeper = "Save", breeder = "Grunty breeder", spring = "Springs of Myst" }
  local people = { table.unpack(game.npcs) }
  -- (game.npcs leaves the party out: its other players are added here, the game's own names over them
  -- being hidden with hud.hide "player_names")
  for i = 2, #game.party do
    local c = game.party[i]
    for _, p in ipairs(game.players or {}) do
      if p.in_party and p.name == c.name and c.pos then
        local x, y, shown = ui.world_to_screen(c.pos.x, c.pos.y, c.pos.z + (c.height or 150) * 0.9 + 45)
        people[#people + 1] = { name = p.name, staff = p.staff, kind = "player", level = p.level, job_name = p.job_name, hp = p.hp, hp_max = p.hp_max,
          in_party = true, x = x, y = y, on_screen = shown, distance = c.distance or 0 }
      end
    end
  end
  for _, n in ipairs(people) do
    if n.on_screen and n.distance < 2500 then
      local name = (STAFF[n.staff or ""] or "") .. n.name -- (an mmo server's staff: "[GM] " before it, in yellow)
      local tw = ui.text_size(name)
      local y = n.y - 16 * k
      dl:text(n.x - tw / 2 + 1, y + 1, 0xc0000000, name)
      dl:text(n.x - tw / 2, y, n.targeted and 0xffffffff or n.staff and 0xff40e8ff or O.alpha(settings.accent, 0.9), name)
      local sub = KINDS[n.kind]
      if n.kind == "player" and n.level then
        sub = "Lv " .. n.level .. " " .. n.job_name
        if n.hp and n.hp_max and n.hp_max > 0 then
          local bw, by = 60 * k, y - 5 * k
          dl:rect_filled(n.x - bw / 2, by, n.x + bw / 2, by + 3 * k, 0xa0000000)
          dl:rect_filled(n.x - bw / 2, by, n.x - bw / 2 + bw * math.min(1, n.hp / n.hp_max), by + 3 * k, n.in_party and 0xff60d070 or 0xff4080e0)
        end
      end
      if sub and (n.targeted or n.kind == "player") then
        local sw = ui.text_size(sub)
        dl:text(n.x - sw / 2, y + 13 * k, 0xffb0a090, sub)
      end
    end
  end
  ui.pop_font()
end

-- ---------------------------------------------------------------- the meter

local function meter_window()
  local title = "Obsidian: meter"
  local x, y = O.at(0.985, 0.80)
  ui.set_next_window_pos(x, y, "always", 1, 1)
  if O.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }) then
    local s = O.s
    local w = 220 * s
    local per_fight = settings.meter_fight ~= false
    local src = per_fight and fight or total
    -- The header: the mode (click to change), per fight or overall, the time.
    local secs = math.max(1, (src == fight and ((fight.stop or ui.time()) - fight.start)) or ui.time())
    if O.button("##mode", MODES[settings.meter_mode], 120 * s, 18 * s) then
      settings.meter_mode = settings.meter_mode % #MODES + 1
    end
    if ui.is_item_hovered() then ui.tooltip("Click: the next of " .. table.concat(MODES, ", ")) end
    ui.same_line()
    if O.button("##scope", per_fight and "Fight" or "Overall", 60 * s, 18 * s) then settings.meter_fight = not per_fight end
    ui.same_line()
    if O.button("##reset", "x", 18 * s, 18 * s) then
      fight = { start = ui.time(), stop = nil, done = {}, healed = {}, taken = {} }
      total = { done = {}, healed = {}, taken = {} }
    end
    if ui.is_item_hovered() then ui.tooltip("Reset") end
    local rows = {}
    local top, sum = 0, 0
    for key, n in pairs(src[MODE_KEYS[settings.meter_mode]]) do
      rows[#rows + 1] = { key = key, n = n }
      top = math.max(top, n); sum = sum + n
    end
    table.sort(rows, function(a, b) return a.n > b.n end)
    local dl = ui.draw_list()
    O.mono(12)
    for i = 1, math.min(#rows, settings.meter_rows) do
      local r = rows[i]
      local bx, by = ui.cursor_screen_pos()
      local h = 17 * s
      local col = jobs[r.key] and O.CLASS[jobs[r.key]] and O.CLASS[jobs[r.key]].color or O.C.dim
      O.bar(dl, bx, by, w, h, r.n / math.max(1, top), O.shade(col, 0.8, 0xff), 0xc0101215)
      O.text(dl, bx + 4 * s, by + 2 * s, O.C.text, i .. ". " .. (names[r.key] or "?"), 12)
      O.text(dl, bx + w - 4 * s, by + 2 * s, O.C.text, string.format("%s (%.0f/s, %d%%)", O.short(r.n), r.n / secs, r.n * 100 // math.max(1, sum)), 12, "right")
      ui.dummy(w, h + 2 * s)
    end
    ui.pop_font()
    if #rows == 0 then ui.dummy(w, 1); ui.text_disabled("Nothing yet this " .. (per_fight and "fight" or "session")) end
  end
  O.finish()
end

local log_tab = 1 -- 1 the fights, 2 what was said (72_bubbles.lua: O.said)

local function log_window()
  local title = "Combat log"
  local x, y = O.at(0.5, 0.5)
  ui.set_next_window_pos(x, y, "first", 0.5, 0.5)
  ui.set_next_window_size(560 * O.k(title), 260 * O.k(title), "first")
  if O.begin(title, { no_collapse = true }) then
    if ui.small_button("Clear") then log_lines = {} end
    ui.same_line()
    if ui.small_button("Close") then O.open.log = false end
    ui.same_line()
    ui.text_disabled(#log_lines .. " lines, newest first")
    ui.same_line()
    if ui.small_button(log_tab == 1 and "Said" or "Fights") then log_tab = 3 - log_tab end
    if ui.is_item_hovered() then ui.tooltip("What characters said in their speech bubbles (on \"bubble\"), or the fights") end
    ui.separator()
    ui.begin_child("##log", 0, 0)
    if log_tab == 2 then
      for _, l in ipairs(O.said or {}) do
        ui.text_colored(settings.accent, l.name .. ":")
        ui.same_line()
        ui.text(l.text)
      end
    else
      O.mono(12)
      ui.text_disabled("  time  who          what           whom         amount")
      for i = #log_lines, math.max(1, #log_lines - 60), -1 do
        ui.text_colored(log_lines[i][2], log_lines[i][1])
      end
      ui.pop_font()
    end
    ui.end_child()
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() then floats = {} return end
  for _, part in ipairs({ "damage_numbers", "elemental_hit", "critical_hit" }) do
    if settings.combat_text then hud.hide(part) else hud.show(part) end
  end
  if settings.nameplates then draw_nameplates() end
  if settings.combat_text then draw_floats() end
  if settings.meter and (game.battle.active or next(fight.done) or ui.layout_mode()) then meter_window() end
  if O.open.log then log_window() end
end)
