-- The unit frames (player, target, party, enemies), the info panel,
-- the action bar, and the frame loop that draws everything.

-- The portrait beside a frame: as tall as its name line, bars and spacing.
local function portrait_size(f, sc)
  local _, lh = ui.text_size("Ag")
  return lh + (f.hp_h + (f.show_sp and f.sp_h or 0)) * SUI.sy + settings.global.spacing * sc * 2
end

-- One character's frame: a name line, HP, SP, the acting bar, conditions.
-- kind: "player", "target" or "party" (each section has its own options).
local function unit(ch, f, sc, kind)
  local w = f.width * SUI.sx
  local left, right, lcol
  if f.show_name ~= false then left = ch.name end
  if f.show_level and ch.level then left = (left and left .. "  " or "") .. "Lv " .. ch.level end
  if kind == "player" and f.show_class then right = ch.job_name
  elseif kind == "party" and f.class_names then right = ch.job_name
  elseif kind == "target" and f.show_distance and ch.distance then right = string.format("%.1f", ch.distance) end
  if kind == "party" then lcol = SUI.class_color(ch) end
  if left or right then SUI.header(w, left, right, lcol) end
  SUI.bar(w, f.hp_h * SUI.sy, ch.hp / math.max(1, ch.hp_max), SUI.hp_color(ch), SUI.fmt(ch.hp, ch.hp_max, f.hp_text))
  if f.show_sp and (ch.sp_max or 0) > 0 then
    SUI.bar(w, f.sp_h * SUI.sy, ch.sp / ch.sp_max, settings.colors.sp, SUI.fmt(ch.sp, ch.sp_max, f.sp_text))
  end
  local cb = settings.castbar
  if ch.acting and ((kind == "target" and cb.target) or (kind == "party" and cb.party)) then
    SUI.cast_bar(ch, w, (kind == "target" and cb.target_h or cb.party_h) * SUI.sy,
      kind == "target" and cb.target_color or cb.color)
  end
  if kind == "player" then SUI.infection_bar(ch, w) end
  if kind == "target" then SUI.drain_badge(ch, w) end
  if f.show_conditions then SUI.conditions(ch, w, sc) end
end

-- A frame with its portrait, as one hoverable, clickable group.
local function unit_frame(ch, f, sc, kind)
  SUI.unit_group(ch, kind, function()
    SUI.with_portrait(ch, f.portrait, portrait_size(f, sc), function() unit(ch, f, sc, kind) end)
  end)
end

-- What an empty frame shows in layout mode, so it can still be found and moved.
local function placeholder(f, text)
  ui.text_disabled(text)
  ui.dummy(f.width * SUI.sx, 1)
end

local function player_frame()
  local p = game.player
  if not p then return end
  SUI.window("player", SUI.interactive("player"), function(sc) unit_frame(p, settings.player, sc, "player") end)
end

-- The target, when it's a mob (one of game.enemies): an NPC, a merchant or a
-- party member targeted gets no frame.
local function enemy_target()
  local t = game.target
  if not t then return nil end
  local key = SUI.ckey(t)
  for _, e in ipairs(game.enemies or {}) do
    if e == t or (key ~= nil and SUI.ckey(e) == key) then return t end
  end
end

local function target_frame()
  local f, t = settings.target, enemy_target()
  if not t and not ui.layout_mode() then return end
  SUI.window("target", SUI.interactive("target"), function(sc)
    if t then unit_frame(t, f, sc, "target") else placeholder(f, "Target") end
  end)
end

local function party_frame()
  local f = settings.party
  local members = {}
  for i, m in ipairs(game.party) do
    if i > 1 or f.include_player then members[#members + 1] = m end
  end
  if #members == 0 and not ui.layout_mode() then return end
  SUI.window("party", SUI.interactive("party"), function(sc)
    if #members == 0 then placeholder(f, "Party") end
    for i, m in ipairs(members) do
      if i > 1 then ui.dummy(f.width * SUI.sx, f.gap * SUI.sy) end
      ui.push_id(i)
      unit_frame(m, f, sc, "party")
      ui.pop_id()
    end
  end)
end

local function enemy_frame()
  local f = settings.enemies
  local list = {}
  if (game.battle and game.battle.active) or not f.battle_only then
    for _, e in ipairs(game.enemies) do
      if f.show_dead or not (e.dead or (e.hp or 0) <= 0) then list[#list + 1] = e end
    end
  end
  if #list == 0 and not ui.layout_mode() then return end
  table.sort(list, function(a, b) return (a.distance or 0) < (b.distance or 0) end)
  local tkey = SUI.ckey(game.target)
  SUI.window("enemies", SUI.interactive("enemies"), function(sc)
    if #list == 0 then placeholder(f, "Enemies") end
    local w = f.width * SUI.sx
    for i = 1, math.min(#list, f.max) do
      local e = list[i]
      local is_target = tkey ~= nil and SUI.ckey(e) == tkey
      local left = (is_target and "> " or "") .. e.name .. (f.show_level and ("  Lv " .. (e.level or "?")) or "")
      local right = f.show_distance and e.distance and string.format("%.1f", e.distance) or nil
      ui.push_id(i)
      SUI.unit_group(e, "enemies", function()
        SUI.header(w, left, right, is_target and settings.global.target_color or nil)
        SUI.bar(w, f.hp_h * SUI.sy, e.hp / math.max(1, e.hp_max), SUI.hp_color(e), SUI.fmt(e.hp, e.hp_max, f.hp_text))
        SUI.drain_badge(e, w)
        if f.show_conditions then SUI.conditions(e, w, sc) end
      end)
      ui.pop_id()
    end
  end)
end

local function place_text(p)
  if not p or p.kind == "none" then return nil end
  local s = p.kind:sub(1, 1):upper() .. p.kind:sub(2)
  local name = p[p.kind]
  if name ~= nil and name ~= "" and name ~= 0 then s = s .. " " .. tostring(name) end
  if p.kind == "dungeon" and p.floor then s = s .. "  F" .. tostring(p.floor) end
  return s
end

local function info_frame()
  local f, g = settings.info, settings.global
  SUI.window("info", false, function()
    if f.show_place then
      local t = place_text(game.place)
      if t then ui.text_colored(SUI.c(g.text_color), t) end
    end
    if f.show_gold and game.player and game.player.gold then
      ui.text_colored(SUI.c(0xffe0c050), game.player.gold .. " GP")
    end
    if f.show_battle and game.battle and game.battle.active then
      ui.text_colored(SUI.c(0xffff6050), "In battle")
    end
    if game.paused then ui.text_disabled("Paused") end
  end)
end

local function action_bar()
  local f = settings.actionbar
  local slots = {}
  for _, s in ipairs(f.slots) do if s.enabled then slots[#slots + 1] = s end end
  if #slots == 0 and not ui.layout_mode() then return end
  SUI.window("actionbar", true, function()
    if #slots == 0 then ui.text_disabled("Action bar (no buttons on)") end
    ui.push_style_color("button", SUI.c(f.button_color))
    ui.push_style_color("button_hovered", SUI.c(SUI.shade(f.button_color, 1.5)))
    ui.push_style_var("frame_rounding", settings.global.rounding)
    for i, s in ipairs(slots) do
      if i > 1 and not f.vertical then ui.same_line() end
      local label = (s.label ~= "" and s.label or s.action) .. "##slot" .. i
      local mine = SUI.mod_action(s.action)
      local bx, by = ui.cursor_screen_pos()
      if SUI.button(label, f.button_w * SUI.sx, f.button_h * SUI.sy, f.button_color) then
        if mine then SUI.run_mod_action(s.action)
        elseif not SUI.tutorial_take(s.action) then input.press(s.action) end
      end
      if SUI.tutorial_lit(s.action) then SUI.pulse_rect(bx, by, f.button_w * SUI.sx, f.button_h * SUI.sy) end
      if f.tooltips and ui.is_item_hovered() then
        ui.tooltip(mine and mine.name or (s.action .. " (" .. (input.button(s.action) or s.action) .. ")"))
      end
    end
    ui.pop_style_var()
    ui.pop_style_color(2)
  end)
end

-- Hotkeys (input.bind): each of Aether's own actions, with a
-- default the player can rebind or clear in the overlay's Mods window. All on
-- Ctrl, clear of the game's controls and the overlay's keys.
local HOTKEYS = {
  personal = "Ctrl+P", config = "Ctrl+O", chat_menu = "Ctrl+H", toggle_log = "Ctrl+L",
  toggle_dps = "Ctrl+D", toggle_skills = "Ctrl+K", toggle_items = "Ctrl+I",
}
local refused = {}   -- [id] = why the runtime didn't bind it (a key something else has)
for _, a in ipairs(SUI.MOD_ACTIONS) do
  if HOTKEYS[a.id] then
    local got, why = input.bind(a.id, a.name, HOTKEYS[a.id])
    if not got then refused[a.id] = why or "refused"; log("Aether: hotkey " .. a.id .. " not bound: " .. tostring(why)) end
  end
end
on("hotkey", function(id)
  if SUI.mod_action(id) then SUI.run_mod_action(id) end
end)


-- The Hotkeys page: each of Aether's hotkeys and the key it's on, changed
-- right here: Change, then the new key (input.capture_key, started on the
-- click; the key it hands back counts as the player's action, so
-- input.set_hotkey goes straight after it).
local capturing = nil   -- the hotkey id waiting for a key
function SUI.hotkeys_page()
  if ui.begin_table("hotkeys", 3, { row_bg = true, sizing_fixed = true }) then
    ui.table_setup_column("Action"); ui.table_setup_column("Key", 130 * ui.scale()); ui.table_setup_column("")
    for _, a in ipairs(SUI.MOD_ACTIONS) do
      if HOTKEYS[a.id] then
        ui.push_id(a.id)
        ui.table_next_row()
        ui.table_next_column(); ui.text(a.name)
        ui.table_next_column()
        local key = input.hotkey(a.id) or ""
        if capturing == a.id then
          ui.text_colored(settings.global.target_color, "Press a key...")
          -- The key pressed, once there is one ("" for Backspace: none).
          local got, why = input.capture_key()
          if got == false then capturing = nil   -- (Esc: cancelled)
          elseif why then capturing = nil; SUI.hotkey_msg = "Can't listen for a key now (" .. tostring(why) .. ")."
          elseif got then
            capturing = nil
            local ok, why_set = input.set_hotkey(a.id, got)
            if not ok then SUI.hotkey_msg = tostring(why_set or "not set") end
          end
        elseif key == "" then
          ui.text_disabled(refused[a.id] and "(refused)" or "(none)")
          if refused[a.id] and ui.is_item_hovered() then ui.tooltip(tostring(refused[a.id])) end
        else ui.text(key) end
        ui.table_next_column()
        if capturing == a.id then
          if ui.small_button("Cancel") then capturing = nil end
        else
          if ui.small_button("Change") then
            SUI.hotkey_msg = nil
            local _, why = input.capture_key()   -- (starts listening; nil while it waits)
            if why then SUI.hotkey_msg = "Can't listen for a key now (" .. tostring(why) .. ")." else capturing = a.id end
          end
          ui.same_line()
          if ui.small_button("Clear") then input.set_hotkey(a.id, "") end
          ui.same_line()
          if ui.small_button("Default") then input.set_hotkey(a.id, nil) end
        end
        ui.pop_id()
      end
    end
    ui.end_table()
  end
  if SUI.hotkey_msg then ui.text_colored(0xffff8060, SUI.hotkey_msg) end
  ui.text_disabled("Change, then press the new key (with Ctrl, Shift or Alt if you like). Backspace clears it, Esc cancels.")
end

-- The Aether window Orca is talking about right now in a tutorial line (the
-- map lesson, the target cursor, ...), by its SUI.WINDOWS key, or nil.
local LESSONS = {
  { "minimap", { "the map", "red down arrow", "magic portals" } },
  { "target", { "cursor appears on the target", "its name and hp", "the target's hp" } },
  { "party", { "target a party member", "my name appears under your screen", "that means i'm in your party" } },
}
function SUI.lesson_window()
  -- (a press step Aether's action bar does: the bar shows, lit, through it)
  local want = SUI.tutorial_want()
  if (want == "personal" or want == "chat") and not ui.layout_mode() then return "actionbar" end
  local d = game.valid and game.dialog
  if not (d and d.text and d.speaker == "Orca") or ui.layout_mode() then return nil end
  local s = SUI.joined(d.full or d.text, " "):lower()
  for _, l in ipairs(LESSONS) do
    for _, w in ipairs(l[2]) do if s:find(w, 1, true) then return l[1] end end
  end
  return nil
end
function SUI.map_lesson() return SUI.lesson_window() == "minimap" end

-- What Aether's own action-bar actions do (SUI.MOD_ACTIONS).
function SUI.run_mod_action(id)
  -- The tutorial waiting for this button (Orca's Personal or chat lesson):
  -- Aether's button or hotkey is the press.
  if SUI.tutorial_take(id) then return end
  -- (during the tutorial, Aether's Personal window waits for its lesson:
  -- Orca opens the menu the game's way, and Aether draws that)
  if id == "personal" and game.tutorial then return end
  if id == "toggle_chat" then settings.chat.hidden = not settings.chat.hidden
  elseif id == "chat_menu" then input.press("chat")   -- (the game's chat button: its Chat Commands menu)
  elseif id == "toggle_log" then settings.log.enabled = not settings.log.enabled
  elseif id == "toggle_dps" then settings.dps.enabled = not settings.dps.enabled
  elseif id == "toggle_skills" then SUI.build.skills = not SUI.build.skills
  elseif id == "toggle_items" then SUI.build.items = not SUI.build.items
  elseif id == "personal" then SUI.own_personal = not SUI.own_personal
  elseif id == "config" then SUI.config_open = not SUI.config_open
  elseif id == "players" then settings.players.open = not settings.players.open
  elseif id == "quests" then settings.quests.log_open = not settings.quests.log_open
  elseif id == "next_enemy" then SUI.next_target(game.enemies, 1)
  elseif id == "next_ally" then SUI.next_target(game.party, 2)
  elseif id == "auto_attack" then
    if game.auto_attack and input.auto_attack then input.auto_attack(not game.auto_attack.on) end
  -- (the game's own question follows: Restart/Quit or Cancel)
  elseif id == "restart" then if game.restart then game.restart() end
  elseif id == "quit" then if game.quit then game.quit() end end
end

-- The windows in drawing order, by SUI.WINDOWS key. (The configuration opens
-- from the overlay's menu bar.)
local DRAW = {
  { "info", info_frame }, { "party", party_frame }, { "enemies", enemy_frame },
  { "player", player_frame }, { "target", target_frame }, { "actionbar", action_bar },
  { "hotbar", function() SUI.hotbar() end }, { "crossbar", function() SUI.crossbar() end },
  { "castbar", function() SUI.castbar() end },
  { "buffs", function() SUI.buffs() end }, { "dps", function() SUI.dps() end },
  { "radar", function() SUI.radar() end }, { "chat", function() SUI.chat() end },
  { "log", function() SUI.combatlog() end }, { "warn", function() SUI.warnings() end },
  { "session", function() SUI.session() end }, { "minimap", function() SUI.minimap() end },
  { "pickups", function() SUI.pickups_window() end }, { "dialog", function() SUI.dialog_box() end },
  { "loot", function() SUI.loot_window() end }, { "quests", function() SUI.quests() end },
}

on("frame", function()
  SUI.frame_no = SUI.frame_no + 1
  local current = menu and menu.current()
  SUI.aura_open = current and current.id == "aura_settings" and not ui.layout_mode()
  SUI.draw_config()
  local g = settings.global
  for _, part in ipairs(SUI.PARTS) do
    -- (the game's HP bars over enemies also go while Aether's nameplates
    -- stand in for them)
    -- (Aether's plates keep showing through a dialog or menu: see
    -- SUI.hidden_for_dialog)
    local mine = part == "enemy_bars" and settings.overhead and settings.overhead.plates
      and (not SUI.hidden or SUI.hidden_for_dialog)
    if g.enabled and (SUI.aura_open or settings.hide[part] or mine) then hud.hide(part) else hud.show(part) end
  end
  if not g.enabled or not game.valid then SUI.hidden = true; return end
  -- Cutscenes, the desktop, menus (as chosen): nothing of the HUD shows.
  -- Layout mode always shows it, to arrange.
  local why = SUI.hide_reason()
  SUI.hidden = why ~= nil and not ui.layout_mode()
  -- (hidden only because a dialog or menu is up: what's over the world, the
  -- nameplates, still shows, as the game's HP bars would)
  -- (and in a fight, whatever hides the rest: the tutorial's first fight is
  -- an event scene with Orca talking, and the game keeps its bars there)
  SUI.hidden_for_dialog = why == "a game menu or dialog"
    or (why == "a cutscene" and ((game.battle ~= nil and game.battle.active == true) or game.target ~= nil))

  local fading = g.fade_ooc and not (game.battle and game.battle.active) and not ui.layout_mode()
  SUI.alpha = fading and g.ooc_alpha or 1
  -- A game menu or dialog up: fade right down and let clicks through to it.
  -- (not needed where the runtime draws the HUD under the game's dialogs)
  local under = ui.can_draw_under and ui.can_draw_under()
  SUI.dialog_fade = g.dialogs == 2 and not under and not ui.layout_mode() and SUI.dialog_open()
  if SUI.dialog_fade then SUI.alpha = math.min(SUI.alpha, g.dialog_alpha) end

  SUI.dps_update()
  -- Orca's map lesson ("check the map at top right", the Red Down Arrow, the
  -- Magic Portals): Aether's map shows through it, at full strength and lit,
  -- whatever hides or fades the HUD meanwhile (it's what she's pointing at).
  local spot = SUI.lesson_window()
  -- (no map data from the runtime then: the game's own map shows instead)
  if spot == "minimap" and not game.map then hud.show("minimap") end
  if spot == "target" and not game.target then hud.show("target") end
  if spot == "party" and not (type(game.party) == "table" and #game.party > 0) then hud.show("party_panels") end
  local function spot_window(fn)
    local a, fade = SUI.alpha, SUI.dialog_fade
    SUI.alpha, SUI.dialog_fade = 1, false
    fn()
    SUI.alpha, SUI.dialog_fade = a, fade
    local r = SUI.last[SUI.title_of(spot)]
    if r and r[5] == SUI.frame_no then
      local k = 0.5 + 0.5 * math.sin(ui.time() * 5)
      local o = (2 + 2 * k) * ui.scale()
      ui.draw_list("foreground"):rect(r[1] - o, r[2] - o, r[1] + r[3] + o, r[2] + r[4] + o,
        SUI.c((g.target_color & 0xffffff) | (math.floor(120 + 135 * k) << 24)), 6 * ui.scale(), 2 * ui.scale())
    end
  end
  local spot_fn
  for _, d in ipairs(DRAW) do if d[1] == spot then spot_fn = d[2] end end
  if SUI.hidden then
    if spot_fn then spot_window(spot_fn) end
    -- Only the chat, while the player is typing.
    if settings.chat.enabled and type(_G.chat) == "table" and chat.is_open() then SUI.chat() end
    -- And the dialog box: it stands in for the game's message window, which a
    -- cutscene or a hidden HUD doesn't take away.
    if settings.dialog.enabled and game.valid and SUI.dialog_mode_ok() then SUI.dialog_box() end
    return
  end
  SUI.alerts_draw(game.screen)
  -- In layout mode the windows draw with sample data filling the gaps
  -- (18_preview.lua); the real game is put back afterwards, so nothing that
  -- keeps records (DPS, session, warnings) ever sees a sample.
  local real = game
  if SUI.preview_on() then game = SUI.preview_game(real) end
  for _, d in ipairs(DRAW) do
    local f = settings[d[1]]
    -- (the chat always shows while the player is typing, whatever its visibility rules)
    local typing = d[1] == "chat" and type(_G.chat) == "table" and chat.is_open()
    if d[1] == spot and spot_fn then spot_window(spot_fn)
    elseif f.enabled and (typing or SUI.visible(f)) then d[2]() end
  end
  game = real
end)
