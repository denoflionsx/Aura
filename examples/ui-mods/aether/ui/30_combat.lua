-- Acting bars, buff/debuff timers and the DPS meter.

-- Acting bars ----------------------------------------------------------------
-- The game has no cast times: a skill lasts as long as its animation. What it
-- does know is that a character is acting out a skill (character.acting), so
-- the bar has no progress:
-- it shows the skill's name over a sweeping highlight.

function SUI.cast_bar(ch, w, h, color)
  local a = ch.acting
  local g = settings.global
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  dl:rect_filled(x, y, x + w, y + h, SUI.c(g.bar_bg), g.rounding)
  dl:rect_filled(x, y, x + w, y + h, SUI.c((color & 0xffffff) | 0x60000000), g.rounding)
  local band = w * 0.25
  local t = (ui.time() * 1.6) % 1
  local bx = x - band + (w + band) * t
  local x1, x2 = math.max(x, bx), math.min(x + w, bx + band)
  if x2 > x1 then
    local clear = color & 0xffffff
    local mid = math.min(x2, math.max(x1, bx + band / 2))
    dl:rect_gradient(x1, y, mid, y + h, SUI.c(clear), SUI.c(color), SUI.c(color), SUI.c(clear))
    dl:rect_gradient(mid, y, x2, y + h, SUI.c(color), SUI.c(clear), SUI.c(clear), SUI.c(color))
  end
  if g.border then dl:rect(x, y, x + w, y + h, SUI.c(g.border_color), g.rounding, 1) end
  local text = a.name or "..."
  if a.item then text = text .. "  (item)" end
  if a.state == "requested" then text = text .. "  (starting)" end
  if h >= 5 then
    local size, tw, th = SUI.fit_text(text, w - 4, h + 2)
    SUI.label(dl, x + (w - tw) / 2, y + (h - th) / 2, text, g.text_color, size)
  end
  ui.dummy(w, h)
end

function SUI.castbar()
  local f = settings.castbar
  local p = game.player
  local acting = p and p.acting
  if not acting and not ui.layout_mode() then return end
  SUI.window("castbar", false, function()
    if acting then
      SUI.cast_bar(p, f.width * SUI.sx, f.height * SUI.sy, f.color)
    else
      ui.text_disabled("Acting bar")
      ui.dummy(f.width * SUI.sx, 1)
    end
  end)
end

-- Buff and debuff timers -------------------------------------------------------
-- Conditions carry their time left, and their length (conditions_total);
-- the length is kept here across scene changes (below).

local BUFFS = { speed = true, regen_hp = true, regen_sp = true, drain_hp = true, drain_sp = true,
  invincible = true, critical = true, dying = true }
local NAMES = {
  poison = "Poison", paralysis = "Paralysis", sleep = "Sleep", confusion = "Confusion",
  charm = "Charm", curse = "Curse", speed = "Speed", regen_hp = "HP regen",
  regen_sp = "SP regen", drain_hp = "HP drain", drain_sp = "SP drain",
  invincible = "Invincible", critical = "Critical", dying = "Dying", hold = "Hold", dead = "Dead",
}
-- Each timer's full length, kept across scene changes: { total, v, t } by a
-- key that outlives them. A party member's character key changes with each
-- scene, and the runtime's conditions_total starts again from the time left
-- then, so both would make the bar jump back to full.
local longest = {}
local function who(ch)
  for i, m in ipairs(game.party or {}) do
    if m == ch or (m.key ~= nil and m.key == ch.key) then return "party:" .. tostring(m.id or m.name or i) end
  end
  return tostring(SUI.ckey(ch))
end
-- Notes a timer's time left v (and the runtime's total, if given): a timer
-- counting on keeps its length; one put on again (more time left than
-- before) takes the new one.
local function note(key, v, total)
  local r, now = longest[key], ui.time()
  local again = not r or (type(v) == "number" and type(r.v) == "number" and v > r.v + 2)
  if again then
    r = { total = (type(total) == "number" and total > 0) and total or v }
    longest[key] = r
  elseif type(total) == "number" and total > (r.total or 0) then
    r.total = total
  end
  if type(v) == "number" and v > (r.total or 0) then r.total = v end
  r.v, r.t = v, now
end
local function length(key, v) local r = longest[key]; return r and r.total or v end

local function is_buff(ch, name)
  if name == "speed" then return (ch.speed_value or 0) >= 0 end
  return BUFFS[name] == true
end

local function entries(ch)
  local f, out, seen = settings.buffs, {}, {}
  for _, name in ipairs(SUI.COND_ORDER) do
    local v = ch.conditions and ch.conditions[name]
    if v and settings.conditions.show[name] then
      local buff = is_buff(ch, name)
      local state = SUI.STATES[name]
      if (state and f.show_states) or (not state and ((buff and f.show_buffs) or (not buff and f.show_debuffs))) then
        local key = who(ch) .. ":" .. name
        seen[key] = true
        if type(v) == "number" and not state then note(key, v, ch.conditions_total and ch.conditions_total[name]) end
        out[#out + 1] = { name = name, v = v, buff = buff, state = state, key = key }
      end
    end
  end
  -- Stat raises and lowerings (Ap Vorma, Pure Water, a statue's blessing):
  -- character.stat_changes, buffs when raised, debuffs when lowered.
  for _, sc in ipairs(ch.stat_changes or {}) do
    local amt = tonumber(sc.amount) or 0
    local buff = amt >= 0
    if (buff and f.show_buffs) or (not buff and f.show_debuffs) then
      local key = who(ch) .. ":stat:" .. tostring(sc.index or sc.stat)
      seen[key] = true
      if type(sc.time) == "number" then note(key, sc.time, sc.total) end
      out[#out + 1] = { stat = true, label = ("%s %+d"):format(tostring(sc.stat), amt), v = sc.time, buff = buff, key = key }
    end
  end
  -- (worn off: forgotten once it's been gone a few seconds, so a scene
  -- change, where it's gone for a moment, doesn't count)
  local now = ui.time()
  for key, rec in pairs(longest) do
    if not seen[key] and now - (rec.t or now) > 3 then longest[key] = nil end
  end
  return out
end

local function buff_rows(list)
  local f = settings.buffs
  local w, h = f.width * SUI.sx, f.bar_h * SUI.sy
  local rate = math.max(1, settings.conditions.rate)
  for _, e in ipairs(list) do
    local color = (f.cond_colors and not e.stat) and SUI.COND[e.name][2]
      or (e.stat and f.cond_colors and (e.buff and 0xff50b060 or 0xffc04040))
      or (e.buff and f.buff_color or f.debuff_color)
    local frac, text = 1, e.label or NAMES[e.name]
    if not e.state and type(e.v) == "number" then
      frac = e.v / math.max(1, length(e.key, e.v))
      text = string.format("%s  %ds", text, math.ceil(e.v / rate))
    end
    SUI.bar(w, h, frac, color, text)
  end
end

function SUI.buffs()
  local f = settings.buffs
  local p = game.player
  if not p then return end
  local mine = entries(p)
  local t = f.show_target and game.target or nil
  local theirs = t and entries(t) or {}
  if #mine == 0 and #theirs == 0 and not ui.layout_mode() then return end
  SUI.window("buffs", false, function()
    if #mine == 0 and #theirs == 0 then
      ui.text_disabled("Buffs and debuffs")
      ui.dummy(f.width * SUI.sx, 1)
      return
    end
    buff_rows(mine)
    if #theirs > 0 then
      SUI.header(f.width * SUI.sx, t.name, nil, settings.global.subtext_color)
      buff_rows(theirs)
    end
  end)
end

-- The effects the game draws on characters while a buff or condition lasts
-- (Ap Vorma's shields, sparkles, poison's bubbles): hidden while Aether's
-- timers show the buffs, unless turned back on.
-- (hide_effects: 1 shows them all, 2 hides them on the party, 3 on everyone,
-- 4 the kinds ticked in effect_kinds)
local effects_set, effects_party = {}, false   -- kinds Aether has hidden now
on("frame", function()
  local f = settings.buffs
  local m = f.hide_effects
  if m == true then m = 3 elseif m == false or m == nil then m = 1 end   -- (older settings)
  if not (settings.global.enabled and f.enabled) then m = 1 end
  if m == 4 and not hud.hide_effect then m = 1 end
  if m == 3 then hud.hide("condition_effects") else hud.show("condition_effects") end
  if m == 2 then hud.hide("party_condition_effects") else hud.show("party_condition_effects") end
  -- (4: kind by kind, request 55's hud.hide_effect; set again only on a change)
  if hud.hide_effect then
    local want = {}
    if m == 4 then for k, v in pairs(f.effect_kinds or {}) do if v then want[k] = true end end end
    local party = m == 4 and f.effect_party_only or false
    for k in pairs(effects_set) do
      if not want[k] or party ~= effects_party then pcall(hud.show_effect, k, effects_party or nil); effects_set[k] = nil end
    end
    for k in pairs(want) do
      if not effects_set[k] then pcall(hud.hide_effect, k, party or nil); effects_set[k] = true end
    end
    effects_party = party
  end
  if SUI.has_part("condition_glow") then
    if settings.global.enabled and f.enabled and f.hide_tint then hud.hide("condition_glow") else hud.show("condition_glow") end
  end
end)

-- Combat records ---------------------------------------------------------------
-- From the "damage" event: each party member's damage (with a breakdown by
-- skill), healing and damage taken; a log of recent events (55_log.lua) and
-- summaries of recent battles. Without the event, the meter measures the
-- party's total damage from enemy HP drops.

local D = { active = false, time = 0, by = {}, total = 0, heal = 0, taken = 0, has_mods = false }
SUI.combat = D        -- this battle's (or the last one's) records
SUI.battles = {}      -- summaries of recent battles, newest first
SUI.combat_log = {}   -- recent events, oldest first

-- rDPS and aDPS need ev.mods, which the game can't give yet (it doesn't keep
-- who applied a buff, and buffs change stats before a non-linear formula).
-- Until a damage event carries mods, the meter is plain DPS and the choice is
-- hidden. mods_seen outlives a meter reset; D.has_mods is this battle's.
local mods_seen = false
function SUI.dps_has_mods() return mods_seen or D.has_mods end

local function reset()
  D.time, D.by, D.total, D.heal, D.taken, D.has_mods = 0, {}, 0, 0, 0, false
end
SUI.dps_reset = reset

-- Per member: dmg (raw), given (bonus their buffs/debuffs added to others'
-- hits), received (bonus others' buffs added to their hits).
--   DPS  = dmg
--   aDPS = dmg - received
--   rDPS = dmg - received + given   (the rDPS column sums to the party total)
local function entry(id, name, job)
  local e = D.by[id]
  if not e then
    e = { name = name, job = job, dmg = 0, hits = 0, misses = 0, biggest = 0, crits = 0, given = 0, received = 0,
          heal = 0, taken = 0, skills = {} }
    D.by[id] = e
  end
  return e
end

local function skill_row(e, name)
  local s = e.skills[name]
  if not s then
    s = { dmg = 0, hits = 0, misses = 0, crits = 0, biggest = 0, heal = 0 }
    e.skills[name] = s
  end
  return s
end

local function credit(id, name, job, amount, skill, crit)
  local e = entry(id, name, job)
  e.dmg, e.hits = e.dmg + amount, e.hits + 1
  if amount > e.biggest then e.biggest = amount end
  if crit then e.crits = e.crits + 1 end
  local s = skill_row(e, skill or "Attack")
  s.dmg, s.hits = s.dmg + amount, s.hits + 1
  if amount > s.biggest then s.biggest = amount end
  if crit then s.crits = s.crits + 1 end
  D.total = D.total + amount
  return e
end

local function member(key)
  if key == nil then return nil end
  for _, m in ipairs(game.party) do if SUI.ckey(m) == key then return m end end
end

local function find(key)
  if key == nil then return nil end
  for _, m in ipairs(game.party) do if SUI.ckey(m) == key then return m end end
  for _, e in ipairs(game.enemies) do if SUI.ckey(e) == key then return e end end
end

-- Splits a hit's bonus damage among the modifiers that raised it.
-- A mod with `bonus` (the runtime worked out the damage it added) gets that
-- exactly. The rest, with `factor` (a multiplier), share what's left: the
-- bonus is rest * (1 - 1/product of factors), split by each log(factor).
function SUI.split_bonus(amount, mods)
  local out, known, logsum = {}, 0, 0
  for _, m in ipairs(mods) do
    if m.bonus then
      out[#out + 1] = { source = m.source, bonus = m.bonus }
      known = known + m.bonus
    elseif m.factor and m.factor > 1 then
      logsum = logsum + math.log(m.factor)
    end
  end
  if logsum > 0 then
    local pool = math.max(0, amount - known) * (1 - math.exp(-logsum))
    for _, m in ipairs(mods) do
      if not m.bonus and m.factor and m.factor > 1 then
        out[#out + 1] = { source = m.source, bonus = pool * math.log(m.factor) / logsum }
      end
    end
  end
  return out
end

-- The combat log: every number the game shows, in or out of battle.
local function log_event(ev)
  local src, tgt = find(ev.source), find(ev.target)
  local log = SUI.combat_log
  log[#log + 1] = {
    t = D.active and D.time or nil, src = src and src.name, tgt = tgt and tgt.name or "?",
    src_party = member(ev.source) ~= nil, tgt_party = member(ev.target) ~= nil,
    amount = ev.amount or 0, skill = ev.skill, crit = ev.crit, miss = ev.miss, heal = ev.heal, sp = ev.sp,
  }
  while #log > settings.log.history do table.remove(log, 1) end
end

on("damage", function(ev)
  log_event(ev)
  if not D.active or ev.sp then return end
  local amount = ev.amount or 0
  local src, tgt = member(ev.source), member(ev.target)

  if ev.heal then
    if src and amount > 0 then
      local e = entry(SUI.ckey(src), src.name, src.job)
      e.heal = e.heal + amount
      local s = skill_row(e, ev.skill or "Item")
      s.heal, s.hits = s.heal + amount, s.hits + 1
      D.heal = D.heal + amount
    end
    return
  end

  if tgt and not ev.miss and amount > 0 then
    local e = entry(SUI.ckey(tgt), tgt.name, tgt.job)
    e.taken = e.taken + amount
    D.taken = D.taken + amount
  end

  if not src then
    -- No known party attacker: an enemy's hit, or poison and the like. Damage
    -- to an enemy with no known attacker gets its own row.
    if settings.dps.unattributed and not tgt and not ev.miss and amount > 0 then
      for _, en in ipairs(game.enemies) do
        if SUI.ckey(en) == ev.target then credit("unattributed", "Unattributed", nil, amount); break end
      end
    end
    return
  end

  if ev.miss or amount <= 0 then
    local e = entry(SUI.ckey(src), src.name, src.job)
    e.misses = e.misses + 1
    local s = skill_row(e, ev.skill or "Attack")
    s.misses = s.misses + 1
    return
  end

  local e = credit(SUI.ckey(src), src.name, src.job, amount, ev.skill, ev.crit)
  if ev.mods then D.has_mods = true; mods_seen = true end
  for _, b in ipairs(SUI.split_bonus(amount, ev.mods or {})) do
    local giver = member(b.source)
    -- Bonus from outside the party (the field, an item) stays the attacker's.
    if giver and b.bonus > 0 and SUI.ckey(giver) ~= SUI.ckey(src) then
      e.received = e.received + b.bonus
      local g = entry(SUI.ckey(giver), giver.name, giver.job)
      g.given = g.given + b.bonus
    end
  end
end)

-- The best skill among a member's (or everyone's) rows, by damage.
local function top_skill(e)
  local best, bn = nil, 0
  for name, s in pairs(e.skills) do if s.dmg > bn then best, bn = name, s.dmg end end
  return best
end

-- At the end of a battle, a summary for the history (newest first, ten kept).
local function summarise()
  if D.total <= 0 and D.heal <= 0 and D.taken <= 0 then return end
  local top, tv = nil, 0
  for _, e in pairs(D.by) do if e.dmg > tv then top, tv = e, e.dmg end end
  table.insert(SUI.battles, 1, {
    time = D.time, total = D.total, heal = D.heal, taken = D.taken,
    top = top and top.name, top_skill = top and top_skill(top),
  })
  while #SUI.battles > 10 do table.remove(SUI.battles) end
end

on("battle", function(started)
  if started then reset() elseif D.active then summarise() end
  D.active = started
end)

function SUI.dps_update()
  local in_battle = game.battle and game.battle.active
  if in_battle and not D.active then reset(); D.active = true end  -- loaded mid-battle
  if not in_battle and D.active then summarise(); D.active = false end
  if not D.active then return end
  if not game.paused then D.time = D.time + ui.delta_time() end
end

-- The meter -------------------------------------------------------------------

SUI.DPS_MODES = { "DPS", "rDPS (raid contribution)", "aDPS (own, unbuffed)" }
SUI.METER_TABS = { "Damage", "Healing", "Taken" }
local MODE_SHORT = { "DPS", "rDPS", "aDPS" }

-- A member's number on the tab shown (for damage, by the measure chosen).
local function value(e, tab, mode)
  if tab == 2 then return e.heal end
  if tab == 3 then return e.taken end
  if mode == 2 then return e.dmg - e.received + e.given end
  if mode == 3 then return e.dmg - e.received end
  return e.dmg
end

-- The tooltip for a member's row: their numbers and their best skills.
local function row_tooltip(e, tab, secs)
  local f = settings.dps
  local lines = { e.name }
  if tab == 1 then
    local tries = e.hits + e.misses
    lines[#lines + 1] = string.format("Damage %d   Hits %d   Misses %d (%d%% hit)   Crits %d   Biggest %d",
      e.dmg, e.hits, e.misses, tries > 0 and math.floor(e.hits * 100 / tries + 0.5) or 100, e.crits, e.biggest)
    if SUI.dps_has_mods() then
      lines[#lines + 1] = string.format("DPS %.0f   rDPS %.0f   aDPS %.0f   (buffs gave others %+.0f, others' buffs gave %+.0f)",
        e.dmg / secs, value(e, 1, 2) / secs, value(e, 1, 3) / secs, e.given, e.received)
    end
  elseif tab == 2 then
    lines[#lines + 1] = string.format("Healing %d (%.0f a second)", e.heal, e.heal / secs)
  else
    lines[#lines + 1] = string.format("Damage taken %d (%.0f a second)", e.taken, e.taken / secs)
  end
  if tab ~= 3 and f.skills_in_tooltip > 0 then
    local rows = {}
    for name, s in pairs(e.skills) do
      local v = tab == 1 and s.dmg or s.heal
      if v > 0 then rows[#rows + 1] = { name = name, v = v, s = s } end
    end
    table.sort(rows, function(a, b) return a.v > b.v end)
    local total = tab == 1 and e.dmg or e.heal
    for i = 1, math.min(#rows, f.skills_in_tooltip) do
      local r = rows[i]
      lines[#lines + 1] = string.format("  %-16s %6d  %3d%%  %d hits%s", r.name, r.v, math.floor(r.v * 100 / math.max(1, total) + 0.5),
        r.s.hits, r.s.crits > 0 and string.format(", %d crits", r.s.crits) or "")
    end
  end
  ui.tooltip(table.concat(lines, "\n"))
end

function SUI.dps()
  local f = settings.dps
  local R = D   -- this battle's records, or a sample in layout mode while there are none
  if SUI.preview_on() and R.total <= 0 and R.heal <= 0 and R.taken <= 0 then R = SUI.preview_combat() end
  local any = R.total > 0 or R.heal > 0 or R.taken > 0
  local has_data = any and (R.active or f.keep_last)
  local show = (R.active or not f.only_in_battle) and has_data
  if not show and not ui.layout_mode() then return end
  SUI.window("dps", true, function()
    local w = f.width * SUI.sx
    local secs = math.max(1, R.time)
    local tab = f.tab
    if f.tabs then
      for i, name in ipairs(SUI.METER_TABS) do
        if i > 1 then ui.same_line() end
        local label = (i == tab and ("[" .. name .. "]") or name) .. "##tab" .. i
        if SUI.button(label) then f.tab = i end
      end
    end
    local mode = SUI.dps_has_mods() and f.mode or 1
    local total = tab == 2 and R.heal or tab == 3 and R.taken or R.total
    local title = tab == 1 and (MODE_SHORT[mode] or "DPS") or (tab == 2 and "HPS" or "Taken/s")
    title = string.format("%s  %d:%02d", title, math.floor(R.time / 60), math.floor(R.time % 60))
    if not R.active and any then title = title .. "  (last battle)" end
    SUI.header(w, title, f.show_total and string.format("%.0f", total / secs) or nil)
    if not has_data or total <= 0 then
      ui.text_disabled("Nothing yet")
      return
    end
    local rows = {}
    for _, e in pairs(R.by) do if value(e, tab, mode) > 0 then rows[#rows + 1] = e end end
    table.sort(rows, function(a, b) return value(a, tab, mode) > value(b, tab, mode) end)
    local top = math.max(1, value(rows[1], tab, mode) / secs)
    for _, e in ipairs(rows) do
      local v = value(e, tab, mode)
      local per = v / secs
      local text = string.format("%s  %.0f", e.name, per)
      if f.show_percent then text = text .. string.format("  (%d%%)", math.floor(v * 100 / total + 0.5)) end
      local color = e.job and settings.colors.class[e.job + 1] or settings.colors.hp
      SUI.bar(w, f.bar_h * SUI.sy, per / top, color, text)
      if ui.is_item_hovered() then row_tooltip(e, tab, secs) end
    end
  end)
end
