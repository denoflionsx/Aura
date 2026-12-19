-- The session tracker. Since the game started (or the last reset):
-- time played, gold gained and gold an hour, battles, enemies defeated, Data
-- Drains used, the party's damage, and Kite's infection over time.

local E = SUI.edit
local chk, sldi = E.chk, E.sldi

local S
local function fresh()
  S = { start = nil, gold0 = nil, battles = 0, kills = 0, drains = 0, damage = 0,
        peak = 0, samples = {}, last_sample = -1e9, alive = {}, kite_skill = nil }
end
fresh()
SUI.session_reset = fresh

-- Data Drain and its kin: skill ids 2-5 in the game's skill table, or a name with "Drain".
local function is_drain(a)
  return a and ((a.id and a.id >= 2 and a.id <= 5) or (a.name and a.name:find("Drain", 1, true) ~= nil))
end

on("battle", function(started) if not started and S.start then S.battles = S.battles + 1 end end)

on("damage", function(ev)
  if ev.heal or ev.sp or ev.miss or not S.start then return end
  for _, m in ipairs(game.party) do
    if SUI.ckey(m) == ev.source then S.damage = S.damage + (ev.amount or 0); return end
  end
end)

on("frame", function()
  if not game.valid or not game.player then return end
  local now, p = ui.time(), game.player
  if not S.start then S.start, S.gold0 = now, p.gold end
  if S.gold0 == nil then S.gold0 = p.gold end
  -- Defeats: an enemy that was alive last frame and isn't now.
  local seen = {}
  for _, e in ipairs(game.enemies) do
    local k = SUI.ckey(e)
    if k ~= nil then
      local alive = not e.dead and (e.hp or 0) > 0
      if S.alive[k] and not alive then S.kills = S.kills + 1 end
      S.alive[k], seen[k] = alive, true
    end
  end
  for k in pairs(S.alive) do if not seen[k] then S.alive[k] = nil end end
  -- Data Drains: Kite starting one.
  local a = p.acting
  local skill = a and (a.id or a.name)
  if skill and skill ~= S.kite_skill and is_drain(a) then S.drains = S.drains + 1 end
  S.kite_skill = skill
  -- Infection: its peak, and a sample every few seconds for the graph.
  if p.infection then
    S.peak = math.max(S.peak, p.infection)
    if now - S.last_sample >= settings.session.sample then
      S.samples[#S.samples + 1] = p.infection / math.max(1, p.infection_max or 100)
      while #S.samples > 90 do table.remove(S.samples, 1) end
      S.last_sample = now
    end
  end
end)

local function hms(s)
  s = math.floor(s)
  return string.format("%d:%02d:%02d", s // 3600, (s // 60) % 60, s % 60)
end

function SUI.session()
  local f = settings.session
  SUI.window("session", false, function()
    local w = f.width * SUI.sx
    -- In layout mode, a sample while nothing has been counted yet.
    local T = S
    if SUI.preview_on() and S.battles == 0 and S.kills == 0 and S.damage == 0 then T = SUI.preview_session(ui.time()) end
    if not T.start then ui.text_disabled("Session"); ui.dummy(w, 1); return end
    local elapsed = ui.time() - T.start
    local p = game.player
    local hours = math.max(elapsed / 3600, 1 / 60)
    SUI.header(w, "Session", hms(elapsed))
    local gained = T.gained or (p and p.gold and T.gold0 and p.gold - T.gold0)
    if gained then ui.text(string.format("Gold  %+d   (%.0f an hour)", gained, gained / hours)) end
    ui.text(string.format("Battles  %d    Defeated  %d", T.battles, T.kills))
    ui.text(string.format("Damage dealt  %d", T.damage))
    ui.text(string.format("Data Drains  %d", T.drains))
    if p and p.infection then
      local max = math.max(1, p.infection_max or 100)
      ui.text(string.format("Infection  %d%%   peak %d%%", math.floor(p.infection * 100 / max), math.floor(T.peak * 100 / max)))
      if f.graph and #T.samples > 1 then
        local dl = ui.draw_list("window")
        local x, y = ui.cursor_screen_pos()
        local h = 36 * SUI.sy
        dl:rect_filled(x, y, x + w, y + h, SUI.c(settings.global.bar_bg), 2)
        for _, lv in ipairs({ 0.6, 0.8 }) do   -- the game's warning and danger lines
          dl:line(x, y + h * (1 - lv), x + w, y + h * (1 - lv), SUI.c(lv == 0.8 and 0x80ff4040 or 0x80e0c040), 1)
        end
        local n = #T.samples
        for i = 2, n do
          local x1, x2 = x + w * (i - 2) / (n - 1), x + w * (i - 1) / (n - 1)
          dl:line(x1, y + h * (1 - T.samples[i - 1]), x2, y + h * (1 - T.samples[i]), SUI.c(0xff50c8a0), 1.5)
        end
        ui.dummy(w, h)
      end
    end
  end)
end

function SUI.session_page(f)
  chk(f, "enabled", "Show the session tracker"); ui.same_line(); chk(f, "background", "Background")
  sldi(f, "width", "Width", 160, 600)
  chk(f, "graph", "Infection graph")
  if f.graph then sldi(f, "sample", "Graph point every (seconds)", 2, 60) end
  if ui.button("Start a new session") then fresh() end
end
