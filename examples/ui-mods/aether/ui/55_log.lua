-- The combat log. Three tabs:
--   Log:     every number the game shows (damage, heals, misses), newest last;
--   Skills:  each party member's damage and healing by skill, this battle;
--   Battles: summaries of the last ten battles.
-- It reads what 30_combat.lua records (SUI.combat_log, SUI.combat, SUI.battles).

local E = SUI.edit
local chk, sldi = E.chk, E.sldi

local TABS = { "Log", "Skills", "Battles" }
local offset = 0   -- lines scrolled back in the Log tab

local function clock(t)
  if not t then return "  -  " end
  return string.format("%d:%02d", math.floor(t / 60), math.floor(t % 60))
end

local function shown(l)
  local f = settings.log
  if l.miss and not f.misses then return false end
  if l.heal and not f.heals then return false end
  if l.sp and not f.sp then return false end
  if not l.src_party and l.tgt_party and not f.enemy_hits then return false end
  return true
end

local function line_text(l)
  local who = l.src or (l.heal and "?" or "(condition)")
  local what = l.skill and (" " .. l.skill) or ""
  local amount
  if l.miss then amount = "MISS"
  elseif l.heal then amount = "+" .. l.amount .. (l.sp and " SP" or " HP")
  elseif l.sp then amount = l.amount .. " SP"
  else amount = tostring(l.amount) .. (l.crit and " CRIT" or "") end
  return string.format("%s  %s > %s%s  %s", clock(l.t), who, l.tgt, what, amount)
end

local function line_color(l)
  if l.miss then return 0xff909090 end
  if l.heal then return 0xff70e090 end
  if l.sp then return 0xff70a8ff end
  if l.tgt_party then return 0xffff7060 end    -- the party getting hit
  if l.crit then return 0xffffb040 end
  return settings.global.text_color
end

-- This window's data: the real records, or samples in layout mode while there are none.
local function data()
  local preview = SUI.preview_on()
  local log, combat, battles = SUI.combat_log, SUI.combat, SUI.battles
  if preview and #log == 0 then log = SUI.preview_log() end
  if preview and combat.total <= 0 and combat.heal <= 0 then combat = SUI.preview_combat() end
  if preview and #battles == 0 then battles = SUI.preview_battles() end
  return log, combat, battles
end

local function log_tab(source, nlines)
  local f = settings.log
  nlines = nlines or f.lines
  local list = {}
  for _, l in ipairs(source) do if shown(l) then list[#list + 1] = l end end
  local last = #list - offset
  local first = math.max(1, last - nlines + 1)
  if #list == 0 then ui.text_disabled("Nothing yet.") end
  for i = first, last do ui.text_colored(SUI.c(line_color(list[i])), line_text(list[i])) end
  if not ui.layout_mode() then
    if SUI.button("Older##log") and first > 1 then offset = math.min(#list - 1, offset + nlines) end
    ui.same_line()
    if SUI.button("Newer##log") then offset = math.max(0, offset - nlines) end
    if offset > 0 then ui.same_line(); if SUI.button("Latest##log") then offset = 0 end end
  end
end

local function skills_tab(combat)
  local f = settings.log
  local members = {}
  for _, e in pairs(combat.by) do if e.dmg > 0 or e.heal > 0 then members[#members + 1] = e end end
  table.sort(members, function(a, b) return a.dmg + a.heal > b.dmg + b.heal end)
  if #members == 0 then ui.text_disabled("No damage or healing this battle.") return end
  for mi, e in ipairs(members) do
    ui.text_colored(SUI.c(SUI.class_color(e)), string.format("%s   %d damage, %d healing", e.name, e.dmg, e.heal))
    local rows = {}
    for name, s in pairs(e.skills) do if s.dmg + s.heal > 0 or s.misses > 0 then rows[#rows + 1] = { name = name, s = s } end end
    table.sort(rows, function(a, b) return a.s.dmg + a.s.heal > b.s.dmg + b.s.heal end)
    if ui.begin_table("skills" .. mi, 5, { row_bg = true, sizing_fixed = true }) then
      local x = SUI.sx
      ui.table_setup_column("Skill", 140 * x); ui.table_setup_column("Amount", 70 * x)
      ui.table_setup_column("Share", 50 * x); ui.table_setup_column("Hits", 70 * x); ui.table_setup_column("Best", 60 * x)
      ui.table_headers_row()
      local total = math.max(1, e.dmg + e.heal)
      for i = 1, math.min(#rows, f.skills_shown) do
        local r, s = rows[i], rows[i].s
        local amount = s.dmg + s.heal
        ui.table_next_row()
        ui.table_next_column(); ui.text(r.name .. (s.heal > 0 and s.dmg == 0 and " (heal)" or ""))
        ui.table_next_column(); ui.text(tostring(amount))
        ui.table_next_column(); ui.text(string.format("%d%%", math.floor(amount * 100 / total + 0.5)))
        ui.table_next_column(); ui.text(string.format("%d/%d%s", s.hits, s.hits + s.misses, s.crits > 0 and (" " .. s.crits .. "c") or ""))
        ui.table_next_column(); ui.text(tostring(s.biggest))
      end
      ui.end_table()
    end
    ui.spacing()
  end
end

local function battles_tab(battles)
  if #battles == 0 then ui.text_disabled("No finished battles yet.") return end
  for i, b in ipairs(battles) do
    local secs = math.max(1, b.time)
    ui.text(string.format("%d.  %s   %d damage (%.0f/s)", i, clock(b.time), b.total, b.total / secs))
    ui.text_disabled(string.format("     top: %s%s   healed %d   taken %d", b.top or "-",
      b.top_skill and (" (" .. b.top_skill .. ")") or "", b.heal, b.taken))
  end
end

function SUI.combatlog()
  local f = settings.log
  SUI.window("log", true, function()
    -- Fixed size: as wide as the window, as many lines as fit below the tabs.
    local w, nlines = f.width * SUI.sx, nil
    if SUI.fixed then
      local aw, ah = ui.content_region_avail()
      local lh = select(2, ui.text_size("Ag")) + settings.global.spacing * ui.scale()
      w, nlines = aw, math.max(1, math.floor(ah / lh) - 3)
    end
    for i, name in ipairs(TABS) do
      if i > 1 then ui.same_line() end
      if SUI.button((i == f.tab and ("[" .. name .. "]") or name) .. "##logtab" .. i) then f.tab = i; offset = 0 end
    end
    ui.separator()
    local log, combat, battles = data()
    if f.tab == 2 then skills_tab(combat) elseif f.tab == 3 then battles_tab(battles) else log_tab(log, nlines) end
    if not SUI.fixed then ui.dummy(w, 1) end
  end)
end

function SUI.log_page(f)
  chk(f, "enabled", "Show the combat log"); ui.same_line(); chk(f, "background", "Background")
  sldi(f, "width", "Width", 240, 1000)
  sldi(f, "lines", "Lines shown", 4, 40); sldi(f, "history", "Lines kept", 50, 2000)
  sldi(f, "skills_shown", "Skills shown per member", 3, 20)
  ui.spacing()
  ui.text_disabled("In the log:")
  chk(f, "misses", "Misses"); ui.same_line(); chk(f, "heals", "Heals"); ui.same_line()
  chk(f, "enemy_hits", "Hits on the party"); ui.same_line(); chk(f, "sp", "SP numbers")
  if ui.button("Clear the log") then
    for i = #SUI.combat_log, 1, -1 do SUI.combat_log[i] = nil end
    offset = 0
  end
end
