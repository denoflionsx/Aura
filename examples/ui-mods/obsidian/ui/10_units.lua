-- Unit frames: Kite (portrait, HP, SP, conditions, infection, EXP), his target (Protect Break,
-- what it's casting, a glow when it can be drained), the party, and the enemies near him.
-- API: game.player/target/party/enemies, character.portrait (:game_image; the 3D model's head when rendered), conditions and
-- conditions_total, stat_changes, protect_break, drainable, acting, infection; hud.hide (and
-- "condition_effects": the effects drawn on characters, a setting); ui.layout_scale;
-- the background draw list; input.target and input.hover_target (online); drop targets
-- (menu.act use_item on a member).

local function frame_opts(interactive)
  return { no_title = true, no_background = true, auto_resize = true, no_scrollbar = true,
    no_saved = true, no_inputs = not interactive }
end

-- The game's own panels go while ours show, the target's panel and the condition icons too; the
-- gauges over enemies while 75_combat.lua's nameplates show. Every frame, to follow settings.
local function hide_parts()
  if settings.party or settings.player then hud.hide("party_panels") else hud.show("party_panels") end
  if settings.nameplates then hud.hide("enemy_bars") else hud.show("enemy_bars") end
  -- The people's names too (the game's plate for a targeted person, Monsieur's at a spring): 75_combat.lua
  -- draws them over their heads.
  if settings.nameplates then hud.hide("npc_names") else hud.show("npc_names") end
  -- The online players' names over their heads too (in the party or not): 75_combat.lua's again.
  if settings.nameplates then hud.hide("player_names") else hud.show("player_names") end
  if settings.player or settings.party then hud.hide("conditions") else hud.show("conditions") end
  if settings.target then hud.hide("target") else hud.show("target") end
  -- The effects drawn on characters while a buff or condition lasts (Ap Vorma's shields ...): the
  -- frames show them, so they're off unless the setting wants them.
  if settings.status_effects then hud.show("condition_effects") else hud.hide("condition_effects") end
  -- Or only on the enemies (the party's frames have theirs): "party_condition_effects".
  if settings.status_effects and settings.effects_enemies_only then hud.hide("party_condition_effects") else hud.show("party_condition_effects") end
  -- The tint a condition gives a character (poison's purple ...), on its own (hud.hide("condition_glow")).
  if settings.status_glow then hud.show("condition_glow") else hud.hide("condition_glow") end
  -- With them on, the kinds the player turned off one by one (settings.hidden_effects, names
  -- separated by commas): the game draws the next kind on in their place (hud.hide_effect).
  for _, kind in ipairs(hud.effect_kinds()) do
    if settings.status_effects and O.effect_hidden(kind) then hud.hide_effect(kind) else hud.show_effect(kind) end
    -- (and a kind can be off on the party alone: hud.hide_effect's party_only)
    if settings.status_effects and O.effect_hidden(kind .. "@party") then hud.hide_effect(kind, true) else hud.show_effect(kind, true) end
  end
end

-- Whether the player turned off this kind of effect (Parts > Effects on characters).
function O.effect_hidden(kind)
  return ("," .. (settings.hidden_effects or "") .. ","):find("," .. kind .. ",", 1, true) ~= nil
end

function O.set_effect_hidden(kind, hide)
  local list = {}
  for _, base in ipairs(hud.effect_kinds()) do
    for _, k in ipairs({ base, base .. "@party" }) do -- (on everyone; on the party alone)
      if (k == kind and hide) or (k ~= kind and O.effect_hidden(k)) then list[#list + 1] = k end
    end
  end
  settings.hidden_effects = table.concat(list, ",")
end

-- The conditions on c as a row of icons with the time left swept over them; returns the height.
local function conditions(dl, x, y, w, c, size)
  local s = O.s
  local is = (size or 22) * s
  local cx, rows = x, 0
  local any = false
  for _, d in ipairs(O.CONDITIONS) do
    local t = c.conditions and c.conditions[d[1]]
    if t and t ~= 0 then
      if not any then rows = 1 end
      any = true
      if cx + is > x + w + 0.5 then cx = x; rows = rows + 1 end
      local cy = y + (rows - 1) * (is + 3 * s)
      dl:rect_filled(cx - 1, cy - 1, cx + is + 1, cy + is + 1, d[4] and O.C.good or O.C.bad)
      O.icon(dl, "cond_" .. d[1], cx, cy, cx + is, cy + is)
      if d[3] and t > 1 then
        local total = c.conditions_total and c.conditions_total[d[1]] or t
        O.sweep(dl, cx, cy, cx + is, cy + is, t / math.max(t, total))
        O.text(dl, cx + is / 2, cy + is - 11 * s, O.C.text, O.seconds(t), 10, "center")
      end
      cx = cx + is + 3 * s
    end
  end
  -- Stat raises and lowerings (Ap Vorma, a fountain ...): a badge with the stat's short name.
  for _, st in ipairs(c.stat_changes or {}) do
    if not any then rows = 1 end
    any = true
    if cx + is > x + w + 0.5 then cx = x; rows = rows + 1 end
    local cy = y + (rows - 1) * (is + 3 * s)
    local good = st.amount > 0
    dl:rect_filled(cx - 1, cy - 1, cx + is + 1, cy + is + 1, good and O.C.good or O.C.bad)
    dl:rect_filled(cx, cy, cx + is, cy + is, O.shade(good and O.C.good or O.C.bad, 0.3))
    O.text(dl, cx + is / 2, cy + 1 * s, O.C.text, O.STAT_SHORT[st.index] or "?", 9, "center")
    O.sweep(dl, cx, cy, cx + is, cy + is, st.time / math.max(st.time, st.total))
    O.text(dl, cx + is / 2, cy + is - 11 * s, O.C.text, O.seconds(st.time), 10, "center")
    cx = cx + is + 3 * s
  end
  return any and rows * (is + 3 * s) or 0
end

-- A tooltip about a character: level and class, HP/SP, its conditions in words.
local function unit_tooltip(c)
  if ui.begin_tooltip() then
    O.font(15)
    ui.text_colored(O.name_color(c), c.name)
    ui.pop_font()
    ui.text_disabled("Level " .. c.level .. (c.job_name and ("  " .. c.job_name) or ""))
    ui.text(string.format("HP %d / %d", c.hp, c.hp_max))
    if c.sp_max and c.sp_max > 0 then ui.text(string.format("SP %d / %d", c.sp, c.sp_max)) end
    if c.distance and c.distance > 0 then ui.text_disabled(string.format("%.0f away", c.distance)) end
    for _, d in ipairs(O.CONDITIONS) do
      local t = c.conditions and c.conditions[d[1]]
      if t and t ~= 0 then
        ui.text_colored(d[4] and O.C.good or O.C.bad, d[2] .. (d[3] and t > 1 and ("  " .. O.seconds(t) .. "s") or ""))
      end
    end
    for _, st in ipairs(c.stat_changes or {}) do
      ui.text_colored(st.amount > 0 and O.C.good or O.C.bad,
        string.format("%s %+g  %ss", st.stat, st.amount, O.seconds(st.time)))
    end
    if c.protect_break then ui.text_colored(O.C.neutral, "Protect Break") end
    if c.drainable then ui.text_colored(O.C.drain, "Data Drain is ready") end
    if O.online then ui.text_disabled("Click: target") end
    if ui.drag_payload() then ui.text_disabled("Drop an item: use it on " .. c.name) end
    ui.end_tooltip()
  end
end

-- The click, hover and drop handling of a unit's area (an invisible button over it).
local function interact(c, w, h, id)
  if not ui.invisible_button(id, w, h) then
    -- (no click)
  elseif O.online then
    input.target(c.key)
  end
  if ui.is_item_hovered() then
    if O.online then input.hover_target(c.key) end -- mouse-over casting: the action bar's keys go to c
    unit_tooltip(c)
  end
  if O.is_party(c.key) and ui.begin_drop_target() then
    local item = ui.accept_drop("item")
    if item then
      local cat, iid = item:match("(%d+):(%d+)")
      local ok, why = menu.act("use_item", { category = tonumber(cat), id = tonumber(iid) }, c.key)
      if not ok then O.toast("Can't use that now: " .. why, O.C.bad) end
    end
    ui.end_drop_target()
  end
end

-- A unit frame: portrait, name and level, the HP bar with the class colour, SP under it.
-- opts: portrait, sp, height; returns nothing (it reserves its space).
local function unit(c, w, opts)
  local s = O.s
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local H = (opts.height or 46) * s
  local face = (opts.portrait and O.portrait(c)) and H or 0
  local x0 = x + face
  O.panel(dl, x, y, x + w, y + H)
  if face > 0 then
    local p = O.portrait(c)
    dl:rect_filled(x + 2, y + 2, x + face - 1, y + H - 2, O.C.bg_dark)
    dl:game_image(p.file, p.texture, x + 2, y + 2, x + face - 1, y + H - 2, c.dead and 0xff606060 or nil, p.u0, p.v0, p.u1, p.v1)
    dl:rect(x + 1, y + 1, x + face, y + H - 1, O.C.border)
  end
  local sp = opts.sp and c.sp_max and c.sp_max > 0
  local bx, bw = x0 + 4 * s, w - face - 8 * s
  local sp_h = sp and 7 * s or 0
  local hp_h = H - 8 * s - (sp and sp_h + 4 * s or 0)
  local hp_y = y + 4 * s
  local fill, back = O.hp_colors(c)
  O.bar(dl, bx, hp_y, bw, hp_h, c.hp / math.max(1, c.hp_max), fill, back)
  local ty = hp_y + (hp_h - 14 * s) / 2
  local name = c.name
  if c.dead then name = name .. "  (dead)" end
  O.text(dl, bx + 5 * s, ty, settings.health_style == 2 and c.job and O.C.text or O.name_color(c), name, 14)
  O.text(dl, bx + bw - 5 * s, ty, O.C.text, O.amount(c.hp, c.hp_max), 13, "right")
  if sp then
    O.bar(dl, bx, hp_y + hp_h + 4 * s, bw, sp_h, c.sp / math.max(1, c.sp_max), O.C.sp)
  end
  -- The level in a small badge on the corner, the class's icon beside it.
  local lv = tostring(c.level)
  local bwid = (8 + 7 * #lv) * s
  dl:rect_filled(x + w - bwid - 2, y + H - 2, x + w - 2, y + H + 12 * s, O.C.bg_dark)
  dl:rect(x + w - bwid - 2, y + H - 2, x + w - 2, y + H + 12 * s, O.C.border)
  O.text(dl, x + w - 2 - bwid / 2, y + H - 1, O.C.neutral, lv, 11, "center")
  if c.job then O.icon(dl, "class_" .. c.job, x + w - bwid - 18 * s, y + H - 2, x + w - bwid - 4 * s, y + H + 12 * s) end
  ui.dummy(w, H + 12 * s)
  return x, y, H
end

-- A thin labelled bar under a frame (infection, EXP, Protect Break); returns its height.
local function thin_bar(dl, x, y, w, frac, color, label, right)
  local s = O.s
  O.bar(dl, x, y + 2 * s, w, 5 * s, frac, color)
  O.text(dl, x, y + 8 * s, O.C.dim, label, 10)
  if right then O.text(dl, x + w, y + 8 * s, O.C.dim, right, 10, "right") end
  return 21 * s
end

-- ---------------------------------------------------------------- Kite

local function player_frame()
  local p = game.player
  local title = "Obsidian: player"
  local x, y = O.at(0.5, 0.80)
  ui.set_next_window_pos(x - 170 * O.k(title), y, "always", 1, 1)
  if O.begin(title, frame_opts(O.online or ui.drag_payload() ~= nil)) then
    local w = 260 * O.s
    local bx, by = ui.cursor_screen_pos()
    unit(p, w, { portrait = true, sp = true, height = 50 })
    local dl = ui.draw_list()
    local cx, cy = ui.cursor_screen_pos()
    local h = conditions(dl, cx, cy, w, p)
    local yy = cy + h
    if p.infection then
      local col = O.C.infection[p.infection_level] or O.C.infection.safe
      yy = yy + thin_bar(dl, cx, yy, w, p.infection / math.max(1, p.infection_max or 100), col,
        "Infection", string.format("%d%%  %s", p.infection, p.infection_level))
    end
    if p.exp_next then
      local got = 1000 - p.exp_next
      yy = yy + thin_bar(dl, cx, yy, w, got / 1000, O.C.exp, "Experience", string.format("%d to level %d", p.exp_next, p.level + 1))
    end
    ui.dummy(w, yy - cy)
    -- Clicks and drops on the frame: an invisible button over the unit, drawn last so it's on top.
    O.over(bx, by, function() interact(p, w, 50 * O.s, "##player") end)
  end
  O.finish()
end

-- ---------------------------------------------------------------- the target

local function cast_bar(dl, x, y, w, act)
  local s = O.s
  local h = 14 * s
  O.bar(dl, x, y, w, h, 1, act.item and O.C.good or 0xffd88a30)
  -- No progress is known (the game times skills by their animations): a light sweeping across.
  local t = (ui.time() * 0.8) % 1
  local gx = x + w * t
  dl:rect_gradient(math.max(x, gx - 40 * s), y, gx, y + h, 0x00ffffff, 0x70ffffff, 0x70ffffff, 0x00ffffff)
  O.text(dl, x + 4 * s, y, O.C.text, act.name .. (act.state == "requested" and "  ..." or ""), 12)
  return h + 5 * s
end

local function target_frame()
  local t = game.target
  if t and (t.hp_max or 0) <= 0 then t = nil end -- (things, not characters: the Chaos Gate)
  local title = "Obsidian: target"
  local x, y = O.at(0.5, 0.80)
  ui.set_next_window_pos(x + 170 * O.k(title), y, "always", 0, 1)
  if not t and not ui.layout_mode() then return end
  if O.begin(title, frame_opts(O.online or ui.drag_payload() ~= nil)) then
    local w = 260 * O.s
    if not t then
      ui.dummy(w, 50 * O.s)
      ui.text_disabled("The target")
    else
      local bx, by = ui.cursor_screen_pos()
      if t.drainable then
        -- Data Drain is ready: a pulsing glow behind the frame, under every window.
        local a = 0.55 + 0.35 * math.sin(ui.time() * 6)
        ui.draw_list("background"):image("icons/ui_glow.png", bx - 40 * O.s, by - 30 * O.s, bx + w + 40 * O.s, by + 80 * O.s, O.alpha(O.C.drain, a))
      end
      unit(t, w, { portrait = true, sp = O.is_party(t.key), height = 50 })
      local dl = ui.draw_list()
      local cx, cy = ui.cursor_screen_pos()
      local yy = cy + conditions(dl, cx, cy, w, t)
      if t.protect_break then
        yy = yy + thin_bar(dl, cx, yy, w, t.protect_break / 300, O.C.neutral, "Protect Break",
          t.drainable and "Data Drain!" or O.seconds(t.protect_break) .. "s")
      end
      if t.acting then yy = yy + cast_bar(dl, cx, yy, w, t.acting) end
      if t.drainable then
        O.icon(dl, "skill_data_drain", bx + w - 26 * O.s, by - 30 * O.s, bx + w, by - 4 * O.s)
      end
      ui.dummy(w, math.max(1, yy - cy))
      O.over(bx, by, function() interact(t, w, 50 * O.s, "##target") end)
    end
  end
  O.finish()
end

-- ---------------------------------------------------------------- the party

local function party_frames()
  local title = "Obsidian: party"
  local x, y = O.at(0.015, 0.42)
  ui.set_next_window_pos(x, y, "always", 0, 0)
  if #game.party < 2 and not ui.layout_mode() then return end
  if O.begin(title, frame_opts(true)) then
    local w = 190 * O.s
    for i = 2, #game.party do
      local c = game.party[i]
      ui.push_id(c.key)
      local bx, by = ui.cursor_screen_pos()
      unit(c, w, { portrait = true, sp = true, height = 38 })
      local dl = ui.draw_list()
      local cx, cy = ui.cursor_screen_pos()
      local h = conditions(dl, cx, cy, w, c, 18)
      if game.target and game.target.key == c.key then
        dl:rect(bx - 2, by - 2, bx + w + 2, by + 38 * O.s + 2, settings.accent, 0, 2)
      end
      if c.acting then h = h + cast_bar(dl, cx, cy + h, w, c.acting) end
      ui.dummy(w, h + 4 * O.s)
      O.over(bx, by, function() interact(c, w, 38 * O.s, "##unit") end)
      ui.pop_id()
    end
    if #game.party < 2 then ui.text_disabled("The party") end
  end
  O.finish()
end

-- ---------------------------------------------------------------- enemies nearby

local function enemy_list()
  local title = "Obsidian: enemies"
  local x, y = O.at(0.985, 0.42)
  ui.set_next_window_pos(x, y, "always", 1, 0)
  local list = {}
  for _, e in ipairs(game.enemies) do if not e.dead then list[#list + 1] = e end end
  if #list == 0 and not ui.layout_mode() then return end
  table.sort(list, function(a, b) return (a.distance or 0) < (b.distance or 0) end)
  if O.begin(title, frame_opts(O.online)) then
    local s = O.s
    local w, h = 180 * s, 18 * s
    O.header("Enemies  " .. #list)
    for i = 1, math.min(#list, 6) do
      local e = list[i]
      ui.push_id(e.key)
      local dl = ui.draw_list()
      local bx, by = ui.cursor_screen_pos()
      local targeted = game.target and game.target.key == e.key
      O.bar(dl, bx, by, w, h, e.hp / math.max(1, e.hp_max), e.protect_break and O.C.neutral or O.C.enemy)
      O.text(dl, bx + 4 * s, by + 2 * s, O.C.text, e.name, 12)
      O.text(dl, bx + w - 4 * s, by + 2 * s, O.C.dim, "Lv " .. e.level, 11, "right")
      if targeted then dl:rect(bx - 2, by - 2, bx + w + 2, by + h + 2, settings.accent, 0, 2) end
      if e.drainable then O.icon(dl, "skill_data_drain", bx - h - 4 * s, by, bx - 4 * s, by + h) end
      if e.acting then O.text(dl, bx + 4 * s, by + h + 1, 0xffd88a30, e.acting.name, 10) end
      interact(e, w, h + (e.acting and 12 * s or 0), "##enemy")
      ui.dummy(w, 3 * s)
      ui.pop_id()
    end
    if #list == 0 then ui.text_disabled("No enemies") end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() then return end
  hide_parts()
  if O.hud_aside() and not ui.layout_mode() then return end -- (a window over them)
  if settings.player and game.player then player_frame() end
  if settings.target then target_frame() end
  if settings.party then party_frames() end
  if settings.enemies then enemy_list() end
end)
