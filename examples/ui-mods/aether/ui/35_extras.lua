-- Profiles, visibility rules, the radar and danger alerts.

local E = SUI.edit
local chk, sld, sldi, cmb, col = E.chk, E.sld, E.sldi, E.cmb, E.col

-- ===========================================================================
-- Visibility rules: each window shows always, only in or out of battle, or
-- when someone's hurt, and only in the kinds of place ticked.

SUI.VIS_MODES = { "Always", "Only in battle", "Only out of battle", "When someone's hurt", "In battle or when hurt" }

local function party_hurt()
  for _, m in ipairs(game.party) do
    if not m.dead and (m.hp or 0) < (m.hp_max or 0) then return true end
  end
  return false
end

function SUI.visible(f)
  local v = f.vis
  if not v or ui.layout_mode() then return true end
  local kind = game.place and game.place.kind
  if kind and v[kind] == false then return false end
  local battle = (game.battle and game.battle.active) == true
  local m = v.mode
  if m == 2 then return battle end
  if m == 3 then return not battle end
  if m == 4 then return party_hurt() end
  if m == 5 then return battle or party_hurt() end
  return true
end

function SUI.visibility_page()
  ui.spacing()
  if ui.begin_table("vis", 5, { row_bg = true, borders = true, sizing_fixed = true }) then
    ui.table_setup_column("Window"); ui.table_setup_column("Shows")
    ui.table_setup_column("Town"); ui.table_setup_column("Field"); ui.table_setup_column("Dungeon")
    ui.table_headers_row()
    for _, w in ipairs(SUI.WINDOWS) do
      do
        local v = settings[w.key].vis
        ui.push_id(w.key)
        ui.table_next_row()
        ui.table_next_column(); ui.text(w.name)
        ui.table_next_column(); ui.set_next_item_width(190 * ui.scale()); cmb(v, "mode", "##mode", SUI.VIS_MODES)
        ui.table_next_column(); chk(v, "town", "##town")
        ui.table_next_column(); chk(v, "field", "##field")
        ui.table_next_column(); chk(v, "dungeon", "##dungeon")
        ui.pop_id()
      end
    end
    ui.end_table()
  end
end

-- ===========================================================================
-- Profiles: named copies of the settings, switched by hand or automatically
-- by place and battle, and shared as text.
--
-- Not in a profile: where the player dragged windows (the runtime keeps that,
-- per window, outside the mod's control). Exact positions (Layout & scaling)
-- are in it.

local META = { profiles = true, profile_active = true, profile_rules = true, profile_autosave = true, __layout = true, chords_moved = true }

local function snapshot()
  local t = {}
  for k, v in pairs(settings) do
    -- Only plain data: settings also holds the runtime's settings.default function.
    if type(k) == "string" and not META[k] and type(v) ~= "function" then t[k] = SUI.copy(v) end
  end
  return t
end

local function deep_merge(dst, src)
  for k, v in pairs(src) do
    if type(v) == "table" and type(dst[k]) == "table" and #v == 0 then deep_merge(dst[k], v)
    else dst[k] = SUI.copy(v) end
  end
end

function SUI.profile_save(name)
  settings.profiles[name] = snapshot()
  settings.profile_active = name
end

function SUI.profile_load(name)
  local p = settings.profiles[name]
  if not p then return false end
  local cur = settings.profile_active
  if settings.profile_autosave and cur ~= "" and cur ~= name and settings.profiles[cur] then
    settings.profiles[cur] = snapshot()
  end
  for k, v in pairs(p) do settings[k] = SUI.copy(v) end
  SUI.carry_chords(settings.pad)   -- (saved before the crossbar)
  SUI.fill(settings, SUI.DEFAULTS)
  settings.profile_active = name
  return true
end

-- Automatic switching. Battle wins over the place; when the battle ends, the
-- place's profile comes back.
local area_kind, in_battle = nil, false

local function apply_rules()
  local r = settings.profile_rules
  local name = (in_battle and r.battle ~= "" and r.battle) or (area_kind and r[area_kind]) or ""
  if name ~= "" and name ~= settings.profile_active and settings.profiles[name] then SUI.profile_load(name) end
end

on("area", function(place) area_kind = place and place.kind; apply_rules() end)
on("battle", function(started) in_battle = started; apply_rules() end)

-- Sharing: only what differs from the defaults, as a Lua table literal.

local function same(a, b)
  if type(a) ~= "table" or type(b) ~= "table" then return a == b end
  for k, v in pairs(a) do if not same(v, b[k]) then return false end end
  for k in pairs(b) do if a[k] == nil then return false end end
  return true
end

local function diff(v, d)
  if type(v) ~= "table" then if v ~= d then return v end return nil end
  if type(d) ~= "table" then return SUI.copy(v) end
  if #v > 0 or #d > 0 then if same(v, d) then return nil end return SUI.copy(v) end  -- lists whole
  local out, any = {}, false
  for k, x in pairs(v) do
    local y = diff(x, d[k])
    if y ~= nil then out[k], any = y, true end
  end
  return any and out or nil
end

local function ser(v)
  local t = type(v)
  if t == "number" then
    if math.type(v) == "integer" then
      return (v > 0xffffff) and string.format("0x%x", v) or string.format("%d", v)
    end
    return string.format("%.4g", v)
  elseif t == "boolean" then return tostring(v)
  elseif t == "string" then return string.format("%q", v)
  elseif t == "table" then
    local parts, n = {}, #v
    for i = 1, n do parts[#parts + 1] = ser(v[i]) end
    local keys = {}
    for k in pairs(v) do
      if not (math.type(k) == "integer" and k >= 1 and k <= n) then keys[#keys + 1] = k end
    end
    table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
    for _, k in ipairs(keys) do
      local ks = (type(k) == "string" and k:match("^[%a_][%w_]*$")) and k or ("[" .. ser(k) .. "]")
      parts[#parts + 1] = ks .. "=" .. ser(v[k])
    end
    return "{" .. table.concat(parts, ",") .. "}"
  end
  return "nil"
end

local PREFIX = "Aether1:"

function SUI.profile_export()
  return PREFIX .. ser(diff(snapshot(), SUI.DEFAULTS) or {})
end

function SUI.profile_import(text, name)
  text = (text or ""):gsub("^%s+", ""):gsub("%s+$", "")
  -- (profiles exported before the rename start "SmurfUI1:")
  local body = text:sub(1, #PREFIX) == PREFIX and text:sub(#PREFIX + 1)
    or text:sub(1, 9) == "SmurfUI1:" and text:sub(10)
  if not body then return false, "not an Aether profile (it should start " .. PREFIX .. ")" end
  local chunk = load("return " .. body, "profile", "t", {})  -- empty environment: data only
  if not chunk then return false, "the text is damaged" end
  local ok, t = pcall(chunk)
  if not ok or type(t) ~= "table" then return false, "the text is damaged" end
  local p = {}
  for k, v in pairs(SUI.DEFAULTS) do if not META[k] then p[k] = SUI.copy(v) end end
  for k in pairs(META) do t[k] = nil end
  deep_merge(p, t)
  -- (exported before the crossbar: its shortcuts come over as it's loaded)
  if type(t.pad) == "table" and t.pad.chords and not t.pad.cross_chords then p.pad.cross_chords = nil end
  settings.profiles[name] = p
  return true
end

local ui_state = { new_name = "", import_text = "", import_name = "Imported", export_text = nil, msg = nil, msg_t = 0 }

local function say(m) ui_state.msg, ui_state.msg_t = m, ui.time() end

function SUI.profiles_page()
  local names = {}
  for n in pairs(settings.profiles) do names[#names + 1] = n end
  table.sort(names)

  ui.text("Profiles")
  ui.spacing()
  if #names == 0 then ui.text_disabled("No profiles yet. Save the current setup as one below.") end
  if ui.begin_table("profiles", 2, { row_bg = true, sizing_fixed = true }) then
    for _, n in ipairs(names) do
      ui.push_id(n)
      ui.table_next_row()
      ui.table_next_column()
      if n == settings.profile_active then ui.text_colored(settings.global.target_color, "> " .. n) else ui.text("  " .. n) end
      ui.table_next_column()
      if ui.small_button("Load") then SUI.profile_load(n); say("Loaded " .. n) end
      ui.same_line()
      if ui.small_button("Save here") then settings.profiles[n] = snapshot(); settings.profile_active = n; say("Saved into " .. n) end
      ui.same_line()
      if ui.small_button("Delete") then
        settings.profiles[n] = nil
        if settings.profile_active == n then settings.profile_active = "" end
        for k, v in pairs(settings.profile_rules) do if v == n then settings.profile_rules[k] = "" end end
      end
      ui.pop_id()
    end
    ui.end_table()
  end
  ui.set_next_item_width(200 * ui.scale())
  local c, v = ui.input_text("##newname", ui_state.new_name, 40); if c then ui_state.new_name = v end
  ui.same_line()
  if ui.button("Save current as") and ui_state.new_name ~= "" then
    SUI.profile_save(ui_state.new_name); say("Saved " .. ui_state.new_name); ui_state.new_name = ""
  end
  chk(settings, "profile_autosave", "Keep changes: save into the current profile before switching away")

  ui.spacing(); ui.separator()
  ui.text("Switch automatically")
  local opts = { "(don't switch)" }
  for _, n in ipairs(names) do opts[#opts + 1] = n end
  for _, k in ipairs({ { "town", "In town" }, { "field", "In a field" }, { "dungeon", "In a dungeon" }, { "battle", "In battle (wins over the place)" } }) do
    local cur = 1
    for i, n in ipairs(opts) do if i > 1 and n == settings.profile_rules[k[1]] then cur = i end end
    ui.set_next_item_width(200 * ui.scale())
    local c2, i2 = ui.combo(k[2] .. "##rule" .. k[1], cur, opts)
    if c2 then settings.profile_rules[k[1]] = i2 == 1 and "" or opts[i2] end
  end

  ui.spacing(); ui.separator()
  ui.text("Share")
  if ui.button("Export the current setup") then
    ui_state.export_text = SUI.profile_export()
    if #ui_state.export_text > 4000 then
      log("Aether profile export: " .. ui_state.export_text)
      say("Too long for the box: written to imoq.log instead")
    end
  end
  if ui_state.export_text then
    ui.text_disabled("Select it and press Ctrl+C:")
    ui.set_next_item_width(-1)
    ui.input_text("##export", ui_state.export_text:sub(1, 4000), 4096)
  end
  ui.text_disabled("Paste a shared profile (Ctrl+V), name it, and import:")
  ui.set_next_item_width(-1)
  local c3, v3 = ui.input_text("##import", ui_state.import_text, 4096); if c3 then ui_state.import_text = v3 end
  ui.set_next_item_width(200 * ui.scale())
  local c4, v4 = ui.input_text("Name##importname", ui_state.import_name, 40); if c4 then ui_state.import_name = v4 end
  ui.same_line()
  if ui.button("Import") then
    local ok, why = SUI.profile_import(ui_state.import_text, ui_state.import_name ~= "" and ui_state.import_name or "Imported")
    say(ok and ("Imported as " .. ui_state.import_name .. ": load it above") or ("Couldn't import: " .. why))
    if ok then ui_state.import_text = "" end
  end
  if ui_state.msg and ui.time() - ui_state.msg_t < 5 then ui.text_colored(settings.global.target_color, ui_state.msg) end
end

-- ===========================================================================
-- Danger alerts: a red pulse at the edges of the picture when Kite or a party
-- member is low, critical or dying; frames pulse too (SUI.unit_group).

local function in_party(ch) return SUI.in_party(SUI.ckey(ch)) end

-- 0: fine, 1: below the HP threshold, 2: critical or dying. Party members only.
function SUI.alert(ch)
  if not ch or ch.dead or not in_party(ch) then return 0 end
  local c = ch.conditions or {}
  if c.dying or c.critical then return 2 end
  if (ch.hp or 0) / math.max(1, ch.hp_max or 1) < settings.alerts.hp_threshold then return 1 end
  return 0
end

function SUI.alerts_draw(scr)
  local a = settings.alerts
  if not a.enabled or not a.vignette then return end
  local lvl = SUI.alert(game.player)
  if a.party then for i, m in ipairs(game.party) do if i > 1 then lvl = math.max(lvl, SUI.alert(m)) end end end
  if lvl == 0 then return end
  local k = 0.5 + 0.5 * math.sin(ui.time() * (lvl == 2 and 8 or 4))
  local alpha = math.floor(255 * a.intensity * (0.35 + 0.65 * k) * (lvl == 2 and 1 or 0.6))
  local c = (a.vignette_color & 0xffffff) | (alpha << 24)
  local clear = a.vignette_color & 0xffffff
  local dl = ui.draw_list("background")  -- over the game's picture, under every window
  local x, y, w, h = scr.x, scr.y, scr.w, scr.h
  local e = math.min(w, h) * 0.12
  dl:rect_gradient(x, y, x + w, y + e, c, c, clear, clear)
  dl:rect_gradient(x, y + h - e, x + w, y + h, clear, clear, c, c)
  dl:rect_gradient(x, y, x + e, y + h, c, clear, clear, c)
  dl:rect_gradient(x + w - e, y, x + w, y + h, clear, c, c, clear)
end

function SUI.alerts_page(a)
  chk(a, "enabled", "Danger alerts")
  sld(a, "hp_threshold", "Low HP below", 0.05, 0.75, "%.2f")
  chk(a, "party", "Party members too, not only Kite")
  chk(a, "vignette", "Red pulse at the screen's edges")
  if a.vignette then sld(a, "intensity", "Strength", 0.1, 1.0); col(a, "vignette_color", "Colour") end
  chk(a, "frame_pulse", "Pulsing outline on the frame")
end

-- ===========================================================================
-- Data Drain readiness: Protect Break with its time left, "drain now" when the
-- game would offer Data Drain, and Kite's infection from using it.

local INFECTION = { safe = 0xff50c8a0, warning = 0xffe0c040, danger = 0xffff4040 }
local BREAK_LENGTH = 300   -- the game's Protect Break count when it begins (bosses keep their own)

-- A Protect Break bar under an enemy's frame, glowing when it can be drained.
function SUI.drain_badge(ch, w)
  local d = settings.drain
  if not d.enabled or not d.badge or not ch.protect_break then return end
  local secs = ch.protect_break / math.max(1, settings.conditions.rate)
  local text = ch.drainable and string.format("DATA DRAIN  %.0fs", secs) or string.format("Protect Break  %.0fs", secs)
  local color = ch.drainable and d.drain_color or d.break_color
  if ch.drainable and d.highlight then
    color = SUI.lerp(color, 0xffffffff, 0.5 + 0.5 * math.sin(ui.time() * 7))
  end
  SUI.bar(w, 12 * SUI.sy, math.min(1, ch.protect_break / BREAK_LENGTH), color, text)
end

-- Kite's infection under his frame, coloured by the game's own levels.
function SUI.infection_bar(p, w)
  local d = settings.drain
  if not d.enabled or not d.infection or not p.infection then return end
  local level = p.infection_level or "safe"
  local color = INFECTION[level] or INFECTION.safe
  if level == "danger" then color = SUI.lerp(color, 0xffffffff, 0.3 + 0.3 * math.sin(ui.time() * 6)) end
  local max = math.max(1, p.infection_max or 100)
  SUI.bar(w, 8 * SUI.sy, p.infection / max, color,
    level ~= "safe" and string.format("Infection %d%%  %s", math.floor(p.infection * 100 / max), level) or nil)
end

function SUI.drain_page(d)
  chk(d, "enabled", "Show Data Drain readiness")
  chk(d, "badge", "Protect Break bar on enemies, with its time left")
  chk(d, "highlight", "Pulse when Data Drain would work now")
  chk(d, "radar", "Ring drainable enemies on the radar")
  chk(d, "infection", "Kite's infection under his frame (only when it's above safe)")
  col(d, "break_color", "Protect Break"); col(d, "drain_color", "Drainable")
end

-- ===========================================================================
-- The radar: a top-down view around Kite from positions the game gives mods.

-- The camera's right and forward directions on the ground plane, as unit
-- vectors { x, y }, from where two points beside `at` land on screen. nil
-- without ui.world_to_screen or when the camera looks straight down.
function SUI.camera_ground_axes(at)
  if not ui.world_to_screen then return nil end
  local d = 10
  local x0, y0, front = ui.world_to_screen(at.x, at.y, at.z or 0)
  local x1, y1 = ui.world_to_screen(at.x + d, at.y, at.z or 0)
  local x2, y2 = ui.world_to_screen(at.x, at.y + d, at.z or 0)
  if not (x0 and x1 and x2) or front == false then return nil end
  -- Screen x ~ the ground offset along the camera's right.
  local hx, hy = x1 - x0, x2 - x0
  local n = math.sqrt(hx * hx + hy * hy)
  if n < 1e-6 then return nil end
  local R = { hx / n, hy / n }
  -- Forward: the perpendicular that moves up the screen.
  local Fw = { -R[2], R[1] }
  if (y1 - y0) * Fw[1] + (y2 - y0) * Fw[2] > 0 then Fw = { R[2], -R[1] } end
  return R, Fw
end

function SUI.radar()
  local f = settings.radar
  local p = game.player
  if not p or not p.pos then return end
  SUI.window("radar", f.click_target, function(sc)
    local g = settings.global
    -- The radar stays round: stretched, it takes the smaller of the two factors.
    local size = f.size * math.min(SUI.sx, SUI.sy)
    local r = size / 2
    local x0, y0 = ui.cursor_screen_pos()
    local cx, cy = x0 + r, y0 + r
    local clicked = SUI.hit("##radar", size, size)
    local dl = ui.draw_list("window")

    -- What to show.
    local blips = {}
    local tkey = SUI.ckey(game.target)
    if f.show_party then
      for i, m in ipairs(game.party) do
        if i > 1 and m.pos then blips[#blips + 1] = { ch = m, color = SUI.class_color(m), party = true } end
      end
    end
    if f.show_enemies then
      for _, e in ipairs(game.enemies) do
        if e.pos and (f.show_dead or not e.dead) then
          blips[#blips + 1] = { ch = e, color = e.dead and 0xff707070 or settings.colors.enemy_hp }
        end
      end
    end

    -- The range is the setting's; "fit" only widens it (up to 4x) to take in
    -- something farther, so whatever's nearer still closes in as Kite nears it.
    local range = f.range
    if f.auto_range then
      for _, b in ipairs(blips) do
        local dx, dy = b.ch.pos.x - p.pos.x, b.ch.pos.y - p.pos.y
        range = math.max(range, math.sqrt(dx * dx + dy * dy) * 1.15)
      end
      range = math.min(range, f.range * 4)
    end
    local k = (r - 6 * sc) / range

    -- Ground-plane offset -> radar point. With "Turn with the camera" (the
    -- default), what's ahead on screen is up: the camera's right and forward
    -- on the ground are found by projecting two points beside Kite to the
    -- screen (ui.world_to_screen). Otherwise Kite's facing is up, or north.
    local yaw = (p.facing or 0) + math.rad(f.facing_offset)
    local R, F = SUI.camera_ground_axes(p.pos)
    local by_camera = f.camera and R ~= nil
    local function project(pos)
      local dx, dy = pos.x - p.pos.x, pos.y - p.pos.y
      local fwd, right
      if by_camera then
        right, fwd = dx * R[1] + dy * R[2], dx * F[1] + dy * F[2]
      else
        if f.mirror then dx = -dx end
        if f.rotate then
          fwd = dx * math.cos(yaw) + dy * math.sin(yaw)
          right = dx * math.sin(yaw) - dy * math.cos(yaw)
        else
          fwd, right = dy, dx
        end
      end
      local sx, sy = right * k, -fwd * k
      local d = math.sqrt(sx * sx + sy * sy)
      local edge = false
      if d > r - 5 * sc then sx, sy, edge = sx / d * (r - 5 * sc), sy / d * (r - 5 * sc), true end
      return cx + sx, cy + sy, edge
    end

    dl:circle_filled(cx, cy, r, SUI.c((g.bg_color & 0xffffff) | 0xc0000000), 48)
    for i = 1, f.rings do dl:circle(cx, cy, r * i / (f.rings + 1), SUI.c((g.border_color & 0xffffff) | 0x80000000), 1, 40) end
    dl:line(cx - r, cy, cx + r, cy, SUI.c(0x30ffffff), 1)
    dl:line(cx, cy - r, cx, cy + r, SUI.c(0x30ffffff), 1)
    dl:circle(cx, cy, r, SUI.c(g.border_color), 1.5, 48)

    local mx, my = ui.mouse_pos()
    local nearest, best = nil, (10 * sc) ^ 2
    for _, b in ipairs(blips) do
      local bx, by, edge = project(b.ch.pos)
      local is_t = tkey ~= nil and SUI.ckey(b.ch) == tkey
      local br = (is_t and 4.5 or 3.2) * sc * (edge and 0.8 or 1)
      if b.party then
        dl:rect_filled(bx - br, by - br, bx + br, by + br, SUI.c(b.color), 1)
      else
        dl:circle_filled(bx, by, br, SUI.c(b.color), 12)
      end
      dl:circle(bx, by, br + 0.5, SUI.c(0xff000000), 1, 12)
      if is_t then dl:circle(bx, by, br + 3 * sc, SUI.c(g.target_color), 1.5, 16) end
      local dr = settings.drain
      if dr.enabled and dr.radar and b.ch.drainable then
        dl:circle(bx, by, br + 5.5 * sc, SUI.c(dr.drain_color), 1.5, 16)
      end
      local d2 = (bx - mx) ^ 2 + (by - my) ^ 2
      if d2 < best then nearest, best = b, d2 end
    end

    -- Kite: a dot in the middle (no facing arrow).
    dl:circle_filled(cx, cy, 3.5 * sc, SUI.c(0xffffffff), 16)
    dl:circle(cx, cy, 3.5 * sc, SUI.c(0xc0000000), 1, 16)

    if nearest and ui.is_item_hovered() then
      local c = nearest.ch
      ui.tooltip(string.format("%s  Lv %s\n%s", c.name or "?", tostring(c.level or "?"), SUI.fmt(c.hp, c.hp_max, 1) or ""))
      if clicked and f.click_target and input.target and not ui.layout_mode() then input.target(SUI.ckey(c)) end
    end
  end)
end

function SUI.radar_page(f)
  chk(f, "enabled", "Show"); ui.same_line(); chk(f, "background", "Background")
  sldi(f, "size", "Size", 80, 400)
  chk(f, "show_enemies", "Enemies"); ui.same_line(); chk(f, "show_party", "Party"); ui.same_line(); chk(f, "show_dead", "Defeated")
  sldi(f, "range", "Range (game units; an enemy 1000 away is a short run)", 300, 10000)
  chk(f, "auto_range", "Widen it to take in what's farther (up to 4x)")
  sldi(f, "rings", "Rings", 0, 5)
  chk(f, "camera", "Turn with the camera (ahead on screen is up)")
  if not f.camera then chk(f, "rotate", "Turn with Kite (his facing is up)") end
  chk(f, "click_target", "Click a blip to target it")
  ui.spacing()
  if not f.camera then
    ui.text_disabled("If the radar is turned or flipped compared with the game, fix it here:")
    sldi(f, "facing_offset", "Facing offset (degrees)", -180, 180)
    chk(f, "mirror", "Mirror left and right")
  end
end
