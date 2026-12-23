-- Previews for layout mode. While the player arranges windows
-- (Ctrl+F6), every window shows realistic sample data where there's nothing
-- real yet: a full party, enemies, a target, the hotbar, a DPS meter, combat
-- log lines, warnings, chat. Real data always wins over a sample.
--
-- The samples never reach the trackers: the frame loop draws with
-- SUI.preview_game(game) and puts the real `game` back straight after.

-- Previews are on while layout mode is, unless turned off (Layout & scaling).
function SUI.preview_on()
  -- (and in demo mode, 98_demo.lua: the showcase's windows filled)
  return (ui.layout_mode() or SUI.demo_active == true) and settings.layout.preview ~= false
end

local KEY = -1000   -- sample characters' keys: negative, so they never match a real one

local function sample(n, name, job, frac, dx, dy, origin, extra)
  local hp_max = job and 420 or 300
  local c = {
    key = KEY - n, id = KEY - n, name = name, type = 1, level = 24 + n, job = job,
    job_name = job and SUI.JOBS[job + 1] or nil,
    hp = math.floor(hp_max * frac), hp_max = hp_max, sp = 60, sp_max = 90,
    pos = { x = origin.x + dx, y = origin.y + dy, z = origin.z },
    facing = 0, distance = math.sqrt(dx * dx + dy * dy), conditions = {}, dead = frac <= 0,
  }
  for k, v in pairs(extra or {}) do c[k] = v end
  return c
end

local function sample_hotbar()
  local names = { "Gan Don", "Repth", "Vak Kruz", "Rue Zot", "Health Drink", "Rip Maen", "Ap Corv", "Juk Rom", "Data Drain", "Antidote" }
  local ids = { 193, 150, 233, 217, nil, 180, 181, 241, 2, nil }
  local slots = {}
  for i, n in ipairs(names) do
    local item = ids[i] == nil
    slots[i] = { kind = item and "item" or "skill", id = ids[i] or (30 + i), name = n,
                 sp_cost = (not item) and (8 + i * 2) or nil, count = item and (3 + i) or nil,
                 usable = i ~= 7, binding = tostring(i % 10) }
  end
  return { active = true, slots = slots }
end

-- The game as the windows should see it in layout mode: the real one, with
-- whatever's missing filled in with samples.
function SUI.preview_game(real)
  local g = {}
  for k, v in pairs(real) do g[k] = v end
  local origin = real.player and real.player.pos or { x = 0, y = 0, z = 0 }

  local p = real.player and SUI.copy(real.player) or sample(0, "Kite", 0, 0.82, 0, 0, origin)
  p.acting = p.acting or { id = 193, name = "Gan Don", state = "acting" }
  if not p.conditions or next(p.conditions) == nil then
    p.conditions = { poison = 1800, speed = 900, regen_hp = 1200 }
    p.conditions_total = { poison = 5400, speed = 1800, regen_hp = 1800 }
    p.speed_value = 1
  end
  if p.infection == nil then p.infection, p.infection_max, p.infection_level = 64, 100, "warning" end
  p.gold = p.gold or 12480

  local party = { p }
  for i = 2, #real.party do party[i] = real.party[i] end
  local fill = {
    { "BlackRose", 2, 0.22, -3, -2, { conditions = { critical = 1 } } },   -- low: shows the danger alert
    { "Mistral", 5, 0.9, 3, -3, { acting = { id = 150, name = "Repth", state = "acting" } } },
  }
  for i = #party + 1, 3 do
    local f = fill[i - 1]
    party[i] = sample(i, f[1], f[2], f[3], f[4], f[5], origin, f[6])
  end

  local enemies = real.enemies
  if #enemies == 0 then
    enemies = {
      sample(10, "Goblin", nil, 0.35, 5, 4, origin, { protect_break = 180, drainable = true,
        conditions = { sleep = 600 }, acting = { id = 300, name = "Goblin Punch", state = "requested" } }),
      sample(11, "Goblin", nil, 0.8, -6, 7, origin),
      sample(12, "Grunty Boar", nil, 1, 9, -3, origin),
      sample(13, "Wyrm Whelp", nil, 0.6, -10, -8, origin),
    }
  end

  g.player, g.party, g.enemies = p, party, enemies
  g.target = real.target or enemies[1]
  g.hotbar = real.hotbar or sample_hotbar()
  g.battle = { active = true }
  g.place = real.place or { kind = "dungeon", dungeon = "Bursting Hidden Holy Ground", floor = 2 }
  return g
end

-- Samples for the windows that keep their own records -------------------------

local function skills(list)
  local t = {}
  for _, s in ipairs(list) do
    t[s[1]] = { dmg = s[2], hits = s[3], misses = s[4] or 0, crits = s[5] or 0, biggest = s[6] or s[2] // math.max(1, s[3]) * 2, heal = s[7] or 0 }
  end
  return t
end

-- What 30_combat.lua's records look like mid-battle.
function SUI.preview_combat()
  local function e(name, job, dmg, heal, taken, sk)
    return { name = name, job = job, dmg = dmg, hits = 40, misses = 4, biggest = 312, crits = 6,
             given = 0, received = 0, heal = heal, taken = taken, skills = skills(sk) }
  end
  return {
    active = true, time = 83, has_mods = false,
    total = 15840, heal = 2210, taken = 3960,
    by = {
      kite = e("Kite", 0, 7420, 0, 980, { { "Gan Don", 3100, 9, 1, 2 }, { "Attack", 2600, 22, 3, 3 }, { "Vak Kruz", 1720, 5 } }),
      br = e("BlackRose", 2, 6110, 0, 2240, { { "Attack", 4310, 18, 2, 3 }, { "Calamity", 1800, 3 } }),
      mia = e("Mistral", 5, 2310, 2210, 740, { { "Rue Zot", 2310, 6 }, { "Repth", 0, 5, 0, 0, 0, 2210 } }),
    },
  }
end

function SUI.preview_log()
  local rows = {
    { 75, "Kite", "Goblin", 212, "Gan Don" }, { 76, "Goblin", "Kite", 48, "Goblin Punch", tgt_party = true },
    { 77, "BlackRose", "Goblin", 312, nil, crit = true }, { 78, "Mistral", "BlackRose", 180, "Repth", heal = true },
    { 79, "Kite", "Grunty Boar", 0, nil, miss = true }, { 80, "BlackRose", "Wyrm Whelp", 141, "Calamity" },
    { 81, "Kite", "Goblin", 69, "Vak Kruz" }, { 82, "Mistral", "Goblin", 156, "Rue Zot" },
  }
  local out = {}
  for i, r in ipairs(rows) do
    out[i] = { t = r[1], src = r[2], tgt = r[3], amount = r[4], skill = r[5], src_party = not r.tgt_party,
               tgt_party = r.tgt_party or r.heal, crit = r.crit, miss = r.miss, heal = r.heal }
  end
  return out
end

function SUI.preview_battles()
  return {
    { time = 83, total = 15840, heal = 2210, taken = 3960, top = "Kite", top_skill = "Gan Don" },
    { time = 41, total = 6020, heal = 640, taken = 1210, top = "BlackRose", top_skill = "Attack" },
    { time = 112, total = 22410, heal = 3980, taken = 6550, top = "Kite", top_skill = "Vak Kruz" },
  }
end

function SUI.preview_banners(now)
  return { { text = "Goblin: Goblin Punch", t = now - 0.5 }, { text = "Wyrm Whelp: Vak Don", t = now - 0.3 } }
end

function SUI.preview_chat(now)
  return {
    { name = "Mistral", text = "Ready when you are!", self = false, t = now - 40, at = { 21, 14, 2 } },
    { name = "Kite", text = "Heading to Delta, Bursting Hidden Holy Ground.", self = true, t = now - 25, at = { 21, 14, 17 } },
    { name = "BlackRose", text = "Kite, watch your HP.", self = false, t = now - 8, at = { 21, 14, 34 } },
  }
end

function SUI.preview_session(now)
  return { start = now - 4520, gold0 = 0, gained = 3480, battles = 14, kills = 46, drains = 3, damage = 128400,
           infection = 64, peak = 72, samples = { 0.1, 0.18, 0.22, 0.35, 0.33, 0.48, 0.55, 0.62, 0.6, 0.72, 0.64 } }
end
