-- Floating combat text, nameplates, and an arrow to an off-screen
-- target, drawn over the game's picture.
-- Placed with ui.world_to_screen.

local E = SUI.edit
local chk, sld, sldi = E.chk, E.sld, E.sldi

local floats = {}   -- { key, text, color, size, t, dx }

local function project(pos)
  if not pos then return nil end
  return ui.world_to_screen(pos.x, pos.y, pos.z)   --> x, y, in front of the camera
end

local function find(key)
  for _, m in ipairs(game.party) do if SUI.ckey(m) == key then return m end end
  for _, e in ipairs(game.enemies) do if SUI.ckey(e) == key then return e end end
end

local in_party = SUI.in_party

-- Floating combat text: one number per damage event, rising and fading.
on("damage", function(ev)
  local o = settings.overhead
  if not o.fct or not ui.world_to_screen or ev.target == nil then return end
  if ev.miss and not o.fct_misses then return end
  if ev.heal and not o.fct_heals then return end
  if in_party(ev.target) and not ev.heal and not o.fct_party_hits then return end
  local text, color, size = tostring(ev.amount or 0), 0xffffffff, 1
  if ev.miss then text, color, size = "MISS", 0xffa0a0a0, 0.85
  elseif ev.heal then text, color = "+" .. text, ev.sp and 0xff70b0ff or 0xff70f090
  elseif ev.sp then color = 0xff70b0ff
  elseif in_party(ev.target) then color = 0xffff6050
  elseif ev.crit then text, color, size = text .. "!", 0xffffb030, o.crit_scale end
  floats[#floats + 1] = { key = ev.target, text = text, color = color, size = size, t = ui.time(),
                          dx = (#floats % 5 - 2) * 10 }
  while #floats > 40 do table.remove(floats, 1) end
end)

local function draw_floats(dl)
  local o = settings.overhead
  local now = ui.time()
  for i = #floats, 1, -1 do
    local fl = floats[i]
    local age = now - fl.t
    local ch = find(fl.key)
    if age > o.fct_time or not ch then
      table.remove(floats, i)
    else
      local x, y, front = project(ch.pos)
      if x and front then
        local k = age / o.fct_time
        local pop = age < 0.12 and (1.3 - age / 0.12 * 0.3) or 1
        local size = ui.font_size() * o.fct_size * fl.size * pop * ui.scale()
        local tw = ui.text_size(fl.text) * size / ui.font_size()
        local a = math.floor(255 * math.min(1, (1 - k) * 2.5))
        local px, py = x + fl.dx * ui.scale() - tw / 2, y - o.raise * ui.scale() - k * 40 * ui.scale()
        dl:text(px + 2, py + 2, (a << 24), fl.text, size)
        dl:text(px, py, (a << 24) | (fl.color & 0xffffff), fl.text, size)
      end
    end
  end
end

-- Nameplates: a name and an HP bar above each enemy (and party members, if on).
local function plate(dl, ch, is_target)
  local o = settings.overhead
  -- (anchored a head's height above the feet, in the world: it stays over
  -- the head at any distance, then Height above lifts it in pixels)
  local p = ch.pos
  local x, y, front = project(p and { x = p.x, y = p.y, z = p.z + (o.plate_lift or 140) })
  if not (x and front) then return end
  local u = ui.scale()
  local w, h = o.plate_width * u, 6 * u
  local top = y - o.raise * u
  local frac = (ch.hp or 0) / math.max(1, ch.hp_max or 1)
  local name = ch.name or "?"
  local tw, th = ui.text_size(name)
  local g = settings.global
  local dr = settings.drain
  SUI.label(dl, x - tw / 2, top - h - th - 2 * u, name, is_target and g.target_color or g.text_color)
  dl:rect_filled(x - w / 2, top - h, x + w / 2, top, SUI.c(g.bar_bg), 2)
  dl:rect_filled(x - w / 2, top - h, x - w / 2 + w * frac, top, SUI.c(SUI.hp_color(ch)), 2)
  local edge = (dr.enabled and ch.drainable) and dr.drain_color or (is_target and g.target_color or g.border_color)
  dl:rect(x - w / 2, top - h, x + w / 2, top, SUI.c(edge), 2, is_target and 1.5 or 1)
end

local function draw_plates(dl)
  local o = settings.overhead
  local tkey = SUI.ckey(game.target)
  for _, e in ipairs(game.enemies) do
    if (o.plate_dead or not e.dead) and (o.plate_distance <= 0 or (e.distance or 0) <= o.plate_distance) then
      plate(dl, e, SUI.ckey(e) == tkey)
    end
  end
  if o.plate_party then
    -- (online players among them get their names from draw_npc_names instead)
    local players = {}
    if o.player_names then for _, p in ipairs(type(game.players) == "table" and game.players or {}) do players[p.name or ""] = true end end
    for i, m in ipairs(game.party) do if i > 1 and not players[m.name or ""] then plate(dl, m, SUI.ckey(m) == tkey) end end
  end
end

-- Names over nearby people (game.npcs, request 56): at the spot over the head
-- where the game raises speech bubbles; a shop's or keeper's role under it.
local ROLE = { merchant = "Merchant", elf_shop = "Elf shop", save_keeper = "Save keeper", breeder = "Grunty breeder",
               spring = "Spring of Myst" }
-- One person's name at (x, y) over the head: a role or "Lv N Class" under it,
-- and for a player an HP bar.
local function draw_person(dl, n, x, y, player, targeted)
  local o = settings.overhead
  local u = ui.scale()
  local g = settings.global
  local role = o.npc_roles and ROLE[n.kind] or nil
  if player and o.player_info and n.level then
    role = ("Lv %s %s"):format(tostring(n.level), tostring(n.job_name or ""))
  end
  local bar = player and o.player_info and n.hp and n.hp_max and n.hp_max > 0
  local tw, th = ui.text_size(n.name)
  local bh = bar and 5 * u or 0
  local top = y - th - (role and th or 0) - (bar and bh + 3 * u or 0) - 2 * u
  local ncol = targeted and g.target_color or (player and n.in_party and settings.chat.party_color) or g.text_color
  SUI.label(dl, x - tw / 2, top, n.name, ncol)
  if role then
    local rw = ui.text_size(role)
    SUI.label(dl, x - rw / 2, top + th, role, g.subtext_color)
  end
  if bar then
    local w = (o.plate_width or 90) * u
    local by = top + th * (role and 2 or 1) + 2 * u
    local frac = math.max(0, math.min(1, n.hp / n.hp_max))
    dl:rect_filled(x - w / 2, by, x + w / 2, by + bh, SUI.c(g.bar_bg), 2)
    dl:rect_filled(x - w / 2, by, x - w / 2 + w * frac, by + bh, SUI.c(SUI.hp_color(n)), 2)
    dl:rect(x - w / 2, by, x + w / 2, by + bh, SUI.c(g.border_color), 2, 1)
  end
end

local function draw_npc_names(dl)
  local o = settings.overhead
  for _, n in ipairs(game.npcs or {}) do
    local player = n.kind == "player"
    -- (players have their own reach, any by default, as the party's names
    -- have none: the people's limit is for townsfolk)
    -- (the town's own player characters, with no peer, go by the people's)
    local reach = (player and n.peer) and (o.player_distance or 0) or o.npc_distance
    if n.on_screen and n.x and n.y and n.name and n.name ~= ""
      and (reach <= 0 or (n.distance or 0) <= reach) then
      -- (online players' names are the game's while some can't be placed)
      if (player and o.player_names and not (n.peer and SUI.players_unplaced)) or (not player and o.npc_names) then draw_person(dl, n, n.x, n.y, player, n.targeted) end
    end
  end
  -- Party members who are online players (game.npcs leaves the party out):
  -- over their heads, with what game.players has on them.
  if type(game.players) ~= "table" or not o.player_names or SUI.players_unplaced then return end
  local by = {}
  for _, p in ipairs(game.players) do if p.name then by[p.name] = p end end
  local tkey = SUI.ckey(game.target)
  for i, m in ipairs(game.party or {}) do
    local p = i > 1 and m.name and by[m.name]
    if p and m.pos then
      local x, y, front = project({ x = m.pos.x, y = m.pos.y, z = m.pos.z + (o.plate_lift or 140) })
      if x and front then
        draw_person(dl, { name = m.name, level = p.level, job_name = p.job_name, hp = m.hp or p.hp,
          hp_max = m.hp_max or p.hp_max, in_party = true }, x, y, true, SUI.ckey(m) == tkey)
      end
    end
  end
end

-- The game's own name plate for a targeted person: hidden while these show
-- (and the game's names over online players: "player_names", request 63)
on("frame", function()
  local o = settings.overhead
  local on_ = settings.global.enabled
  -- (by pcall: a runtime without the part refuses it)
  pcall((on_ and o.npc_names) and hud.hide or hud.show, "npc_names")
  -- Online players in this town that game.npcs doesn't list have no
  -- position for Aether to draw at: while there are any, the game's own
  -- names over players stay up (all of them, so none is named twice).
  local unplaced = false
  if on_ and o.player_names and game.place and game.place.kind == "town" and type(game.players) == "table" then
    local listed = {}
    for _, n in ipairs(game.npcs or {}) do if n.name then listed[n.name] = true end end
    for _, p in ipairs(game.players) do
      if p.area == "town" and not p.in_party and p.name and not listed[p.name] then unplaced = true; break end
    end
  end
  SUI.players_unplaced = unplaced
  pcall((on_ and o.player_names and not unplaced) and hud.hide or hud.show, "player_names")
end)

-- The arrow: at the edge of the picture, pointing to a target that's off it.
local function draw_arrow(dl)
  local t = game.target
  if not t then return end
  local x, y, front = project(t.pos)
  if not x then return end
  local scr = game.screen
  local cx, cy = scr.x + scr.w / 2, scr.y + scr.h / 2
  local inside = front and x >= scr.x and x <= scr.x + scr.w and y >= scr.y and y <= scr.y + scr.h
  if inside then return end
  local dx, dy = x - cx, y - cy
  if not front then dx, dy = -dx, -dy end      -- behind the camera: the point comes out mirrored
  local len = math.sqrt(dx * dx + dy * dy)
  if len < 1 then return end
  dx, dy = dx / len, dy / len
  local m = 40 * ui.scale()
  local sx = (scr.w / 2 - m) / math.max(1e-6, math.abs(dx))
  local sy = (scr.h / 2 - m) / math.max(1e-6, math.abs(dy))
  local d = math.min(sx, sy)
  local ax, ay = cx + dx * d, cy + dy * d
  local s = 14 * ui.scale()
  local px, py = -dy, dx
  local col = SUI.c(settings.global.target_color)
  dl:triangle_filled(ax + dx * s, ay + dy * s, ax - dx * s * 0.6 + px * s * 0.7, ay - dy * s * 0.6 + py * s * 0.7,
    ax - dx * s * 0.6 - px * s * 0.7, ay - dy * s * 0.6 - py * s * 0.7, col)
  SUI.label(dl, ax - dx * s * 2.2 - 20 * ui.scale(), ay - dy * s * 2.2 - 6 * ui.scale(), t.name or "?", settings.global.text_color)
end

on("frame", function()
  local o = settings.overhead
  if not ui.world_to_screen or not game.valid or not settings.global.enabled then return end
  if SUI.hidden and not SUI.hidden_for_dialog then return end
  local dl = ui.draw_list("background")   -- over the game's picture, under every window
  if o.plates then SUI.with_font("names", function() draw_plates(dl) end) end
  if (o.npc_names or o.player_names) and (game.npcs or game.players) and not game.cutscene then SUI.with_font("names", function() draw_npc_names(dl) end) end
  if o.fct then SUI.with_font("overhead", function() draw_floats(dl) end) end
  if o.arrow then draw_arrow(ui.draw_list("foreground")) end
end)

function SUI.overhead_page(o)
  ui.text("Floating combat text")
  chk(o, "fct", "Numbers over whoever was hit")
  if o.fct then
    sld(o, "fct_size", "Size", 0.6, 3.0); sld(o, "crit_scale", "Critical hits bigger by", 1.0, 2.5)
    sld(o, "fct_time", "Seconds on screen", 0.5, 3.0, "%.1f")
    chk(o, "fct_misses", "Misses"); ui.same_line(); chk(o, "fct_heals", "Heals"); ui.same_line(); chk(o, "fct_party_hits", "Hits on the party")
    local c, v = ui.checkbox("Hide the game's own damage numbers", settings.hide.damage_numbers)
    if c then settings.hide.damage_numbers = v end
  end
  ui.spacing(); ui.text("Nameplates")
  chk(o, "plates", "Name and HP above enemies")
  if o.plates then
    chk(o, "plate_party", "Above party members too"); ui.same_line(); chk(o, "plate_dead", "Defeated enemies")
    sldi(o, "plate_width", "Width", 40, 240); sldi(o, "plate_distance", "Only within (game units, 0 = any)", 0, 10000)
  end
  sldi(o, "plate_lift", "Nameplate: head height (game units)", 0, 400)
  ui.spacing(); ui.text("People's names")
  chk(o, "npc_names", "Names over nearby people (NPCs, shops)")
  if o.npc_names then chk(o, "npc_roles", "Shops' and keepers' roles under their names") end
  chk(o, "player_names", "Names over online players (in the party or not)")
  if o.player_names then chk(o, "player_info", "Their level, class and HP") end
  if o.npc_names then sldi(o, "npc_distance", "People: only within (game units, 0 = any)", 0, 10000) end
  if o.player_names then sldi(o, "player_distance", "Players: only within (game units, 0 = any)", 0, 10000) end
  sldi(o, "raise", "Height above the character (pixels)", 0, 200)
  ui.spacing(); ui.text("Target arrow")
  chk(o, "arrow", "An arrow at the screen's edge when the target is off it")
end

