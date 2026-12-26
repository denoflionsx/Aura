-- Configuration pages, shown two ways from the same list:
--   * the configuration window (the on-screen "Aether" button), a page per category;
--   * the Mods window's Settings, as collapsing sections.

local E = SUI.edit
local chk, sld, sldi, cmb, col = E.chk, E.sld, E.sldi, E.cmb, E.col

-- Each page: { title, key (settings section, or nil), body(section_table) }.
SUI.PAGES = {}
local function section(title, key, body)
  SUI.PAGES[#SUI.PAGES + 1] = { title = title, key = key, body = body }
end

local function draw_page(p)
  ui.push_id(p.title)
  p.body(p.key and settings[p.key])
  if p.key then
    ui.spacing()
    if ui.small_button("Reset " .. p.title .. " to defaults") then SUI.reset(p.key) end
  end
  ui.pop_id()
end

-- Pages that span sections ------------------------------------------------------

-- Window presets: which Aether windows show and which vanilla parts hide.
-- `on` lists the windows on (nil: each window's default).
SUI.PRESETS = {
  { name = "Full replacement", about = "Every window on, every vanilla part hidden, every game menu Aether can draw replaced.",
    on = "all", menus = "all",
    hide = { party_panels = true, conditions = true, target = true, minimap = true, damage_numbers = true, enemy_bars = true } },
  { name = "Minimal", about = "Your frame, the target, the party and the hotbar; the game's map and numbers stay.",
    on = { player = true, target = true, party = true, hotbar = true, chat = true, warn = true },
    hide = { party_panels = true, conditions = true, target = true, minimap = false, damage_numbers = false } },
  { name = "Default mix", about = "The defaults.", on = nil, hide = nil },
  { name = "Vanilla only", about = "Every window off; the game's HUD and menus back.",
    on = {}, menus = "none",
    hide = { party_panels = false, conditions = false, target = false, minimap = false, damage_numbers = false, enemy_bars = false } },
}

function SUI.apply_preset(i)
  local p = SUI.PRESETS[i]
  for _, w in ipairs(SUI.WINDOWS) do
    local on
    -- (the crossbar is a choice of hotbar, made in the first setup or on its page)
    if w.key == "crossbar" then on = settings.crossbar.enabled
    elseif p.on == "all" then on = true
    elseif p.on == nil then on = SUI.DEFAULTS[w.key].enabled
    else on = p.on[w.key] == true end
    settings[w.key].enabled = on
  end
  settings.hide = SUI.copy(p.hide or SUI.DEFAULTS.hide)
  -- The game's menus: every one Aether can draw, on every screen, with the
  -- generic window for the rest ("all"); the game's own ("none"); or the
  -- defaults (nil).
  local m = settings.menus
  if p.menus == "all" then
    m.enabled, m.generic = true, true
    for id in pairs(m.replace) do m.replace[id] = true end
    for _, scr in pairs(m.screens) do for k in pairs(scr) do scr[k] = true end end
    settings.registration.enabled = true
    -- (and none of them hidden in the layout panel)
    for _, e in ipairs(SUI.FREE_WINDOWS) do
      if e.group == "Game menu" then settings.layout.hidden[e.id] = nil end
    end
  elseif p.menus == "none" then
    m.enabled = false
    settings.registration.enabled = false
  else
    -- (which menus and screens only: the menus' look stays as set)
    local d = SUI.DEFAULTS.menus
    m.enabled, m.generic, m.replace, m.screens = d.enabled, d.generic, SUI.copy(d.replace), SUI.copy(d.screens)
    settings.registration.enabled = SUI.DEFAULTS.registration.enabled
  end
end

local function window_toggles()
  ui.text("Game's own HUD")
  local names = SUI.PART_NAMES
  if ui.begin_table("vanilla", 3, { row_bg = true, sizing_fixed = true }) then
    for _, part in ipairs(SUI.PARTS) do
      ui.push_id(part)
      ui.table_next_row()
      ui.table_next_column(); ui.text(names[part])
      ui.table_next_column(); if ui.radio_button("Keep", not settings.hide[part]) then settings.hide[part] = false end
      ui.table_next_column(); if ui.radio_button("Hide", settings.hide[part]) then settings.hide[part] = true end
      ui.pop_id()
    end
    ui.end_table()
  end

  ui.spacing(); ui.separator()
  ui.text("Windows")
  if ui.begin_table("mine", 2, { row_bg = true, sizing_fixed = true }) then
    for _, w in ipairs(SUI.WINDOWS) do
      ui.push_id(w.key)
      ui.table_next_row()
      ui.table_next_column(); ui.text(w.name)
      ui.table_next_column(); chk(settings[w.key], "enabled", "Show")
      ui.pop_id()
    end
    ui.end_table()
  end

  ui.spacing(); ui.separator()
  ui.text("Presets")
  for i, p in ipairs(SUI.PRESETS) do
    if i > 1 then ui.same_line() end
    if ui.button(p.name) then SUI.apply_preset(i) end
    if ui.is_item_hovered() then ui.tooltip(p.about) end
  end
end

local function nudge_row(pos, k, label)
  local step = math.max(1, settings.layout.nudge)
  ui.push_id(k)
  if ui.small_button("<<") then pos[k] = pos[k] - step * 10 end; ui.same_line()
  if ui.small_button("<") then pos[k] = pos[k] - step end; ui.same_line()
  ui.set_next_item_width(90)
  local c, v = ui.drag("##v", pos[k], 1, -4000, 4000, "%.0f"); if c then pos[k] = v end
  ui.same_line()
  if ui.small_button(">") then pos[k] = pos[k] + step end; ui.same_line()
  if ui.small_button(">>") then pos[k] = pos[k] + step * 10 end; ui.same_line()
  ui.text(label)
  ui.pop_id()
  -- With grid snapping on, typed offsets land on the grid too (58_grid.lua).
  if settings.grid.snap then pos[k] = SUI.grid_snap(pos[k]) end
end

-- Turns where a window is now into an anchor offset.
local function capture(w)
  local last = SUI.last[w.title]
  if not last then return false end
  local pos = settings[w.key].pos
  local ax, ay = SUI.anchor_xy(pos.anchor)
  local scr = game.screen
  -- (the top-left corner, from the anchor point: as SUI.window places it)
  pos.x = math.floor((last[1] - (scr.x + scr.w * ax)) / ui.scale() + 0.5)
  pos.y = math.floor((last[2] - (scr.y + scr.h * ay)) / ui.scale() + 0.5)
  return true
end

local function layout_page()
  local l = settings.layout
  ui.text_disabled("Ctrl+F6: drag windows, mouse wheel to scale.")
  chk(l, "preview", "Sample data in layout mode (a full party, enemies, DPS, chat ...)")
  ui.spacing()

  local lo, hi = SUI.SCALE_MIN, SUI.SCALE_MAX
  for _, w in ipairs(SUI.WINDOWS) do
    local f = settings[w.key]
    ui.push_id(w.key)
    if ui.tree_node(w.name) then
      sld(f, "scale", "Scale", lo, hi, "%.2f")
      sld(f, "scale_x", "Stretch across", lo, hi, "%.2f")
      sld(f, "scale_y", "Stretch down", lo, hi, "%.2f")
      if w.resizable then chk(f, "fixed_size", "Fixed size (drag its edges in layout mode; its lines fit the space)") end
      if f.width and not f.fixed_size then sldi(f, "width", "Width", 60, 1200) end
      if (f.scale ~= 1 or f.scale_x ~= 1 or f.scale_y ~= 1) and ui.small_button("Reset size") then
        f.scale, f.scale_x, f.scale_y = 1, 1, 1
      end
      local pos = f.pos
      local was = pos.custom
      chk(pos, "custom", "Exact position")
      if pos.custom then
        cmb(pos, "anchor", "Anchor on the picture", SUI.ANCHORS)
        nudge_row(pos, "x", "X offset")
        nudge_row(pos, "y", "Y offset")
        sldi(l, "nudge", "Nudge step (px)", 1, 50)
        if ui.button("Use where it is now") then capture(w) end
        ui.same_line()
        if ui.button("Zero offset") then pos.x, pos.y = 0, 0 end
      end
      -- A dragged place wins over exact positions: forget it when switching.
      if pos.custom ~= was then ui.clear_layout(SUI.title_of(w.key)) end
      ui.tree_pop()
    end
    ui.pop_id()
  end
end

-- Appearance: the colour scheme, then the style and single colours, folded.
local function appearance_page()
  local g, c = settings.global, settings.colors
  local cl, vl = ui.combo("Look", g.look or 1, SUI.LOOKS); if cl then g.look = vl end
  ui.spacing()
  local names = {}
  for i, t in ipairs(SUI.THEMES) do names[i] = t.name end
  local cur = math.max(1, math.min(#names, settings.theme or 1))
  local changed, i = ui.combo("Colour scheme", cur, names)
  if changed then SUI.apply_theme(i) end
  SUI.theme_swatches(SUI.THEMES[cur], 14 * ui.scale())
  if ui.small_button("Back to the scheme's colours") then SUI.apply_theme(cur) end
  ui.spacing()
  if ui.collapsing_header("All schemes") then
    for k, t in ipairs(SUI.THEMES) do
      ui.push_id(k)
      if ui.selectable(t.name, settings.theme == k) then SUI.apply_theme(k) end
      SUI.theme_swatches(t, 12 * ui.scale())
      ui.pop_id()
    end
  end
  if ui.collapsing_header("Button icons") then
    local cg, vg = ui.combo("Style##glyphs", g.glyphs or 1, SUI.GLYPH_STYLES); if cg then g.glyphs = vg end
    SUI.glyph_samples()
    if g.glyphs == 4 or g.glyphs == 5 then
      if not (input and input.bindings) and ui.tree_node("Keyboard keys") then SUI.pad_keys_section(); ui.tree_pop() end
    end
  end
  if ui.collapsing_header("Font") then SUI.fonts_section() end
  if ui.collapsing_header("Style") then
    cmb(g, "bar_style", "Bar style", SUI.BAR_STYLES)
    sldi(g, "rounding", "Rounding", 0, 12)
    sldi(g, "padding", "Window padding", 0, 20); sldi(g, "spacing", "Spacing", 0, 12)
    chk(g, "border", "Bar borders"); ui.same_line(); chk(g, "text_shadow", "Text shadow"); ui.same_line()
    chk(g, "portrait_tints", "Portrait tints")
  end
  if ui.collapsing_header("Window and text colours") then
    col(g, "bg_color", "Window background"); col(g, "border_color", "Borders"); col(g, "bar_bg", "Empty bar")
    col(g, "text_color", "Text"); col(g, "subtext_color", "Secondary text"); col(g, "target_color", "Target highlight")
  end
  if ui.collapsing_header("HP and SP colours") then
    cmb(c, "hp_mode", "HP colour", SUI.HP_MODES)
    col(c, "hp", "HP (full)")
    if c.hp_mode ~= 1 then col(c, "hp_mid", "HP (half)"); col(c, "hp_low", "HP (low)") end
    col(c, "sp", "SP")
    chk(c, "enemy_fixed", "Fixed colour for enemies")
    if c.enemy_fixed then col(c, "enemy_hp", "Enemy HP") end
  end
  if ui.collapsing_header("Class colours") then
    for k, name in ipairs(SUI.JOBS) do col(c.class, k, name) end
  end
end

section("Windows", nil, window_toggles)
section("Layout & scaling", nil, layout_page)
section("Appearance", nil, appearance_page)
section("Profiles", nil, function() SUI.profiles_page() end)
section("Hotkeys", nil, function() SUI.hotkeys_page() end)
section("Visibility", nil, function() SUI.visibility_page() end)
section("Radar", "radar", function(f) SUI.radar_page(f) end)
section("Chat", "chat", function(f) SUI.chat_page(f) end)
section("Danger alerts", "alerts", function(f) SUI.alerts_page(f) end)
section("Combat log", "log", function(f) SUI.log_page(f) end)
-- The three popups on one page, each under its own heading.
section("Popups", nil, function()
  for i, p in ipairs({ { "Critical", "critical", SUI.critical_page }, { "Elemental Hit", "elemental", SUI.elemental_page },
                       { "Level Up", "levelup", SUI.levelup_page } }) do
    ui.push_id(p[2])
    if i > 1 then ui.spacing(); ui.separator() end
    ui.text_colored(settings.global.target_color, p[1])
    p[3](settings[p[2]])
    if ui.small_button("Reset " .. p[1] .. " to defaults") then SUI.reset(p[2]) end
    ui.pop_id()
  end
end)
section("Pickups", "pickups", function(f) SUI.pickups_page(f) end)
section("Loot rolls", "loot", function(f) SUI.loot_page(f) end)
section("Dialog box", "dialog", function(f) SUI.dialog_page(f) end)
section("Speech bubbles", "bubbles", function(f) SUI.bubbles_page(f) end)
section("Registration", "registration", function(f) SUI.registration_page(f) end)
section("Enemy warnings", "warn", function(f) SUI.warn_page(f) end)
section("Session", "session", function(f) SUI.session_page(f) end)
section("Quest tracker", "quests", function(f) SUI.quests_page(f) end)
section("On-screen keyboard", "keyboard", function(f) SUI.keyboard_page(f) end)
section("Controller", "pad", function(f) SUI.controller_page(f) end)
section("Overhead", "overhead", function(f) SUI.overhead_page(f) end)
section("Grid", "grid", function(f) SUI.grid_page(f) end)
section("Minimap", "minimap", function(f) SUI.minimap_page(f) end)
section("Hotbar building", "build", function(f) SUI.build_page(f) end)
section("Data Drain", "drain", function(f) SUI.drain_page(f) end)
section("Game menus", "menus", function(f) SUI.menus_page(f) end)

-- The top of each window's page. Size and place are on Layout & scaling.
local function frame_common(f)
  chk(f, "enabled", "Show")
  ui.same_line(); chk(f, "background", "Background")
  if f.portrait ~= nil then ui.same_line(); chk(f, "portrait", "Portrait") end
  if f.width then sldi(f, "width", "Width", 80, 1200) end
end

local function index_of(list, v)
  for i, x in ipairs(list) do if x == v then return i end end
  return 1
end

do

  section("General", "global", function(g)
    chk(g, "enabled", "HUD on")
    ui.same_line()
    if ui.small_button("Run the setup again") then settings.setup_done = false end
    sld(g, "scale", "Overall size", SUI.SCALE_MIN, SUI.SCALE_MAX, "%.2f")
    sld(g, "font_scale", "Text size", 0.5, 2.0, "%.2f")
    chk(g, "fade_ooc", "Fade out of battle")
    if g.fade_ooc then sld(g, "ooc_alpha", "Faded opacity", 0.05, 1) end
    ui.spacing()
    chk(g, "hide_cutscenes", "Hide in cutscenes")
    SUI.DIALOG_MODES = SUI.DIALOG_MODES or { "Stay on top", "Fade and let clicks through", "Hide" }
    cmb(g, "dialogs", "When a game menu or dialog is up", SUI.DIALOG_MODES)
    if g.dialogs == 2 then sld(g, "dialog_alpha", "Faded opacity##dialogs", 0.05, 0.8) end
    local why = SUI.hide_reason()
    if why and game.valid then ui.text_colored(0xffffb040, "Hidden now: " .. why) end
  end)

  section("Player", "player", function(f)
    frame_common(f)
    sldi(f, "hp_h", "HP height", 4, 48); sldi(f, "sp_h", "SP height", 2, 32)
    chk(f, "show_name", "Name"); ui.same_line(); chk(f, "show_level", "Level"); ui.same_line(); chk(f, "show_class", "Class")
    chk(f, "show_sp", "SP bar"); ui.same_line(); chk(f, "show_conditions", "Conditions")
    cmb(f, "hp_text", "HP text", SUI.TEXT_FORMATS); cmb(f, "sp_text", "SP text", SUI.TEXT_FORMATS)
  end)

  section("Target", "target", function(f)
    frame_common(f)
    sldi(f, "hp_h", "HP height", 4, 48); sldi(f, "sp_h", "SP height", 2, 32)
    chk(f, "show_name", "Name"); ui.same_line(); chk(f, "show_level", "Level"); ui.same_line(); chk(f, "show_distance", "Distance")
    chk(f, "show_sp", "SP bar"); ui.same_line(); chk(f, "show_conditions", "Conditions")
    cmb(f, "hp_text", "HP text", SUI.TEXT_FORMATS); cmb(f, "sp_text", "SP text", SUI.TEXT_FORMATS)
  end)

  section("Party", "party", function(f)
    frame_common(f)
    sldi(f, "hp_h", "HP height", 4, 48); sldi(f, "sp_h", "SP height", 2, 32); sldi(f, "gap", "Gap", 0, 30)
    chk(f, "include_player", "Include Kite"); ui.same_line(); chk(f, "class_names", "Class names"); ui.same_line(); chk(f, "show_level", "Level")
    chk(f, "show_sp", "SP bar"); ui.same_line(); chk(f, "show_conditions", "Conditions")
    cmb(f, "hp_text", "HP text", SUI.TEXT_FORMATS); cmb(f, "sp_text", "SP text", SUI.TEXT_FORMATS)
  end)

  section("Enemies", "enemies", function(f)
    frame_common(f)
    sldi(f, "hp_h", "HP height", 4, 48); sldi(f, "max", "Most shown", 1, 20)
    chk(f, "battle_only", "Only in battle"); ui.same_line(); chk(f, "show_dead", "Defeated")
    chk(f, "show_level", "Level"); ui.same_line(); chk(f, "show_distance", "Distance"); ui.same_line(); chk(f, "show_conditions", "Conditions")
    cmb(f, "hp_text", "HP text", SUI.TEXT_FORMATS)
  end)

  section("Conditions", "conditions", function(s)
    sldi(s, "tag_w", "Tag width", 16, 60); sldi(s, "tag_h", "Tag height", 8, 30)
    chk(s, "timers", "Seconds left")
    if s.timers then sldi(s, "rate", "Game updates per second", 30, 60) end
    ui.text_disabled("Show:")
    if ui.begin_table("conds", 3) then
      for _, n in ipairs(SUI.COND_ORDER) do
        ui.table_next_column()
        chk(s.show, n, SUI.COND_NAME[n] or SUI.COND[n][1])
        if ui.is_item_hovered() then ui.tooltip("Tag: " .. SUI.COND[n][1]) end
      end
      ui.end_table()
    end
  end)

  section("Targeting", "targeting", function(t)
    chk(t, "click_target", "Left-click a frame to target")
    chk(t, "mouseover", "Mouse-over casting (skills go to the frame under the mouse)")
    sldi(t, "right_click_slot", "Right-click uses hotbar slot (0 = off)", 0, 16)
    chk(t, "highlight", "Outline the hovered frame")
    if t.highlight then col(t, "hover_color", "Outline") end
    ui.text_disabled("On:")
    chk(t, "on_player", "Player"); ui.same_line(); chk(t, "on_party", "Party"); ui.same_line()
    chk(t, "on_target", "Target"); ui.same_line(); chk(t, "on_enemies", "Enemies")
  end)

  section("Hotbar", "hotbar", function(f)
    frame_common(f)
    sldi(f, "slot", "Slot size", 16, 96); sldi(f, "columns", "Columns", 1, 16)
    chk(f, "show_names", "Names"); ui.same_line(); chk(f, "show_counts", "Counts"); ui.same_line(); chk(f, "show_cost", "SP cost")
    chk(f, "show_binding", "Key"); ui.same_line(); chk(f, "tooltips", "Tooltips")
  end)

  section("Crossbar", "crossbar", function(f)
    frame_common(f)
    SUI.crossbar_page(f)
  end)

  section("Acting bars", "castbar", function(f)
    frame_common(f)
    sldi(f, "height", "Height", 4, 40); col(f, "color", "Colour")
    chk(f, "target", "Target's (in its frame): see what an enemy is doing")
    if f.target then sldi(f, "target_h", "Target bar height", 4, 30); col(f, "target_color", "Target colour") end
    chk(f, "party", "Party members' (in the list)")
    if f.party then sldi(f, "party_h", "Party bar height", 2, 20) end
  end)

  section("Buff / debuff timers", "buffs", function(f)
    frame_common(f)
    sldi(f, "bar_h", "Bar height", 6, 30)
    chk(f, "show_buffs", "Buffs"); ui.same_line(); chk(f, "show_debuffs", "Debuffs"); ui.same_line(); chk(f, "show_states", "States")
    chk(f, "show_target", "The target's too")
    chk(f, "cond_colors", "Each condition's own colour")
    if not f.cond_colors then col(f, "buff_color", "Buffs##colour"); col(f, "debuff_color", "Debuffs##colour") end
    do
      local cur = f.hide_effects
      if cur == true then cur = 3 elseif cur == false or cur == nil then cur = 1 end
      SUI.fit_item("Buff and condition effects on characters")
      local opts = { "Show all", "Hide on the party", "Hide on everyone" }
      if hud.hide_effect then opts[4] = "Choose kind by kind" end
      if cur > #opts then cur = 1 end
      local c, v = ui.combo("Buff and condition effects on characters", cur, opts)
      if c then f.hide_effects = v end
      if cur == 4 and hud.effect_kinds then
        f.effect_kinds = f.effect_kinds or {}
        chk(f, "effect_party_only", "Only on the party")
        local ok, kinds = pcall(hud.effect_kinds)
        if ok and type(kinds) == "table" then
          -- (ticked: the game draws it; effect_kinds keeps the hidden ones)
          ui.text_disabled("Show:")
          if ui.begin_table("effkinds", 3, { sizing_fixed = true }) then
            for _, k in ipairs(kinds) do
              ui.table_next_column()
              local ch, val = ui.checkbox(SUI.proper_name(k) .. "##eff" .. tostring(k), f.effect_kinds[k] ~= true)
              if ch then f.effect_kinds[k] = (not val) or nil end
            end
            ui.end_table()
          end
        end
      end
      if SUI.has_part("condition_glow") then chk(f, "hide_tint", "Hide the colour tint on characters (all effects)") end
    end
  end)

  section("DPS meter", "dps", function(f)
    frame_common(f)
    sldi(f, "bar_h", "Bar height", 8, 32)
    chk(f, "tabs", "Damage / Healing / Taken tabs in the window")
    if not f.tabs then cmb(f, "tab", "Shows", SUI.METER_TABS) end
    sldi(f, "skills_in_tooltip", "Best skills in each row's tooltip", 0, 10)
    if SUI.dps_has_mods() then
      cmb(f, "mode", "Measure", SUI.DPS_MODES)
      if ui.is_item_hovered() then
        ui.tooltip("rDPS moves the damage a buff or debuff added to the one who applied it.\naDPS takes away what others' buffs added, giving none back.")
      end
    end
    chk(f, "only_in_battle", "Only in battle"); ui.same_line(); chk(f, "keep_last", "Keep the last battle")
    chk(f, "show_percent", "Share %"); ui.same_line(); chk(f, "show_total", "Party total")
    chk(f, "unattributed", "Unattributed row (poison and other damage with no known attacker)")
    if ui.button("Reset meter") then SUI.dps_reset() end
  end)

  section("Info panel", "info", function(f)
    frame_common(f)
    chk(f, "show_place", "Place"); ui.same_line(); chk(f, "show_gold", "Gold"); ui.same_line(); chk(f, "show_battle", "Battle")
  end)

  section("Action bar", "actionbar", function(f)
    frame_common(f)
    chk(f, "vertical", "Vertical"); ui.same_line(); chk(f, "tooltips", "Tooltips")
    sldi(f, "button_w", "Button width", 20, 200); sldi(f, "button_h", "Button height", 16, 80)
    col(f, "button_color", "Buttons")
    local remove
    for i, s in ipairs(f.slots) do
      ui.push_id(i)
      chk(s, "enabled", "##on")
      ui.same_line(); ui.set_next_item_width(110)
      local c, v = ui.input_text("##label", s.label, 32); if c then s.label = v end
      ui.same_line()
      -- Aether's own actions first, then the game's buttons and actions.
      local ids, labels = {}, {}
      for _, m in ipairs(SUI.MOD_ACTIONS) do ids[#ids + 1], labels[#labels + 1] = m.id, m.name end
      for _, g in ipairs(SUI.ACTIONS) do ids[#ids + 1], labels[#labels + 1] = g, "Game: " .. g end
      ui.set_next_item_width(220 * ui.scale())
      local c2, idx = ui.combo("##action", index_of(ids, s.action), labels)
      if c2 then s.action = ids[idx] end
      ui.same_line(); if ui.small_button("X") then remove = i end
      ui.pop_id()
    end
    if remove then table.remove(f.slots, remove) end
    if #f.slots < 12 and ui.button("Add button") then
      f.slots[#f.slots + 1] = { enabled = true, label = "Map", action = "map" }
    end
  end)
end

-- Pages in groups: setting up first, then each kind of window, then the game's
-- menus. A page not listed (a later addition) goes in "More", in the order added.
SUI.PAGE_GROUPS = {
  { "Setup", { "General", "Windows", "Appearance", "Hotkeys", "Profiles" } },
  { "Layout", { "Layout & scaling", "Grid", "Visibility" } },
  { "Unit frames", { "Player", "Target", "Party", "Enemies", "Conditions", "Targeting" } },
  { "Combat", { "Hotbar", "Crossbar", "Hotbar building", "Acting bars", "Buff / debuff timers", "DPS meter", "Combat log",
                "Enemy warnings", "Popups", "Data Drain", "Danger alerts" } },
  { "Overlays", { "Minimap", "Overhead", "Radar", "Chat", "Pickups", "Loot rolls", "Dialog box", "Speech bubbles", "Registration", "Session", "Info panel", "Action bar" } },
  { "Game menus", { "Game menus" } },
}
do
  local rank, group = {}, {}
  local n = 0
  for _, g in ipairs(SUI.PAGE_GROUPS) do
    for _, t in ipairs(g[2]) do n = n + 1; rank[t], group[t] = n, g[1] end
  end
  for i, p in ipairs(SUI.PAGES) do p.added, p.group = i, group[p.title] or "More" end
  table.sort(SUI.PAGES, function(a, b)
    return (rank[a.title] or (1000 + a.added)) < (rank[b.title] or (1000 + b.added))
  end)
end

-- The configuration window ----------------------------------------------------

SUI.config_open = false
local current = 1
-- Opens the configuration on a page, by its title.
function SUI.config_select(title)
  for i, p in ipairs(SUI.PAGES) do if p.title == title then current = i end end
  SUI.config_open = true
end
local find = ""   -- the page search

SUI.register_window("Aether configuration", "Configuration", { no_hide = true })
function SUI.draw_config()
  if not SUI.config_open then return end
  local sc = ui.scale()
  local dw, dh = ui.display_size()
  ui.set_next_window_size(760 * sc, 560 * sc, "first")
  ui.set_next_window_pos(dw / 2, dh / 2, "first", 0.5, 0.5)
  if SUI.begin_free("Aether configuration", { no_collapse = true, on_close = function() SUI.config_open = false end }) then

    if ui.begin_child("nav", 190 * sc, 0, true) then
      ui.set_next_item_width(-1)
      local c, v = ui.input_text("##find", find, 40, { hint = "Find a page" }); if c then find = v end
      -- Groups fold (each heading opens or closes its pages); while searching,
      -- every group with a match is shown open.
      local q = find:lower()
      local last_group, open = nil, true
      for i, p in ipairs(SUI.PAGES) do
        if q == "" or p.title:lower():find(q, 1, true) or p.group:lower():find(q, 1, true) then
          if p.group ~= last_group then
            last_group = p.group
            if q == "" then
              open = ui.collapsing_header(p.group .. "##grp", true)
            else
              ui.text_disabled(p.group); open = true
            end
          end
          if open then
            ui.indent(8 * sc)
            if ui.selectable(p.title .. "##nav" .. i, current == i) then current = i end
            ui.unindent(8 * sc)
          end
        end
      end
    end
    ui.end_child()
    ui.same_line()
    if ui.begin_child("page", 0, 0, true) then
      local p = SUI.PAGES[current]
      if p then
        ui.text(p.title); ui.separator()
        draw_page(p)
      end
    end
    ui.end_child()
  end
  SUI.end_free()
end

-- The Mods window's Settings: the same pages as collapsing sections.
on("settings", function()
  if ui.button(SUI.config_open and "Close the configuration window" or "Open the configuration window") then
    SUI.config_open = not SUI.config_open
  end
  -- Each group folds, with its pages folding inside it.
  local last_group, open = nil, false
  for i, p in ipairs(SUI.PAGES) do
    if p.group ~= last_group then
      last_group = p.group
      open = ui.collapsing_header(p.group .. "##modgrp")
    end
    if open then
      ui.indent()
      if ui.collapsing_header(p.title .. "##sec" .. i) then
        ui.indent(); draw_page(p); ui.unindent(); ui.spacing()
      end
      ui.unindent()
    end
  end
end)

-- Aether's menu in the overlay's menu bar (UI mods > Aether).
on("menu_bar", function()
  if ui.menu_item("Configuration...", nil, SUI.config_open) then SUI.config_open = not SUI.config_open end
  if SUI.testlist_menu then SUI.testlist_menu() end
  if SUI.attacks_menu then SUI.attacks_menu() end
  if SUI.demo_menu then SUI.demo_menu() end
  local c, v = ui.menu_item("Show HUD", nil, settings.global.enabled)
  if c then settings.global.enabled = v end
  if ui.menu_item("Move windows", "Ctrl+F6", ui.layout_mode()) then
    ui.set_layout_mode(not ui.layout_mode())
  end
  local cg, vg = ui.menu_item("Snap to the grid", nil, settings.grid.snap)
  if cg then settings.grid.snap = vg end
  if ui.begin_menu("Windows") then
    for _, w in ipairs(SUI.WINDOWS) do
      local c2, v2 = ui.menu_item(w.name .. "##w" .. w.key, nil, settings[w.key].enabled)
      if c2 then settings[w.key].enabled = v2 end
    end
    ui.end_menu()
  end
  if ui.begin_menu("Game's HUD") then
    local names = SUI.PART_NAMES
    for _, part in ipairs(SUI.PARTS) do
      -- Checked means the game's part is kept.
      local c3, keep = ui.menu_item(names[part] .. "##h" .. part, nil, not settings.hide[part])
      if c3 then settings.hide[part] = not keep end
    end
    ui.end_menu()
  end
  if ui.begin_menu("Theme") then
    for i, t in ipairs(SUI.THEMES) do
      if ui.menu_item(t.name .. "##t" .. i, nil, settings.theme == i) then SUI.apply_theme(i) end
    end
    ui.end_menu()
  end
  if settings.dps.enabled and ui.menu_item("Reset DPS meter") then SUI.dps_reset() end
  local c4, v4 = ui.menu_item("Skills window (hotbar building)", nil, SUI.build.skills); if c4 then SUI.build.skills = v4 end
  local c9, v9 = ui.menu_item("Personal menu (own window)", nil, SUI.own_personal == true); if c9 then SUI.own_personal = v9 end
  local c5, v5 = ui.menu_item("Inventory", nil, SUI.build.items); if c5 then SUI.build.items = v5 end
  if settings.session.enabled and ui.menu_item("New session") then SUI.session_reset() end
  if ui.menu_item("Run the setup again") then settings.setup_done = false end
end)
