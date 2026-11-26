-- The settings window and the overlay menu.

local PARTS = {
  { "HUD", {
    { "player", "Kite's frame" }, { "target", "The target's frame" }, { "party", "The party list" },
    { "enemies", "The enemy list" }, { "minimap", "The minimap" }, { "hotbar", "The action bar" },
    { "infobar", "The info bar" }, { "chat", "The chat (online)" },
  } },
  { "Combat", {
    { "combat_text", "Floating numbers" }, { "nameplates", "Nameplates" }, { "meter", "The damage meter" },
    { "callouts", "Callouts (Protect Break, Data Drain)" }, { "low_hp", "Red edges at low HP" },
  } },
  { "Menus", {
    { "hub", "The character window (in place of the Personal menu)" },
    { "gate", "The Chaos Gate (in place of the game's)" }, { "shop", "The merchant panel in shops" },
    { "toasts", "Messages" }, { "zone_text", "Place names on arriving" },
  } },
}

local WINDOWS = {
  "Aero: player", "Aero: target", "Aero: party", "Aero: enemies", "Aero: map", "Aero: action bar",
  "Aero: skill bar", "Aero: info bar", "Aero: menu", "Aero: meter", "Aero: chat", "Aero: merchant",
  "Aero: character", "Aero: chaos gate",
}

local function check(key, label)
  local c, v = ui.checkbox(label, settings[key])
  if c then settings[key] = v end
end

function A.settings_ui()
  A.s, A.fade = ui.scale(), 1
  A.push_style()
  A.font(15)
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  dl:image("tex/orb.png", x, y, x + 40 * A.s, y + 40 * A.s)
  A.text(dl, x + 52 * A.s, y, A.C.text, "Aero", 24)
  A.text(dl, x + 52 * A.s, y + 28 * A.s, A.C.dim, "The game's own look, with modern MMO ideas", 13, nil, true)
  ui.dummy(420 * A.s, 48 * A.s)

  A.section("Input")
  ui.text("Prompts and sizes for")
  for i, label in ipairs({ "Keyboard and mouse", "Controller" }) do
    ui.same_line()
    if ui.radio_button(label, settings.prompts == i) then settings.prompts = i end
  end
  ui.text_disabled(settings.prompts == 2
    and "Larger rows, the pad's button prompts, lists that select as the pad moves; no search boxes."
    or "Keycaps on the action bar, search boxes, hover tooltips, drag and drop.")

  A.section("Look")
  local _
  _, settings.scale = ui.slider("Size", settings.scale, 0.6, 2.0, "%.2f")
  local fonts = ui.fonts()
  local idx = 1
  for i, f in ipairs(fonts) do if f == settings.font then idx = i end end
  local c, v = ui.combo("Font", idx, fonts)
  if c then settings.font = fonts[v] end
  ui.text("Numbers on bars:")
  for i, label in ipairs({ "63 / 80", "79%", "63", "63 (79%)" }) do
    ui.same_line()
    if ui.radio_button(label, settings.numbers == i) then settings.numbers = i end
  end
  check("ghost", "A trail where health was lost")
  check("fade_idle", "Fade unit frames out of battle at full health")
  if settings.fade_idle then
    _, settings.idle_alpha = ui.slider("Faded to", settings.idle_alpha, 0.1, 1.0, "%.2f")
  end

  for _, group in ipairs(PARTS) do
    if ui.collapsing_header(group[1], group[1] == "HUD") then
      if ui.begin_table("parts" .. group[1], 2, { sizing_fixed = true }) then
        for i, p in ipairs(group[2]) do
          if i % 2 == 1 then ui.table_next_row() end
          ui.table_next_column()
          check(p[1], p[2])
        end
        ui.end_table()
      end
    end
  end

  if ui.collapsing_header("Options") then
    _, settings.map_zoom = ui.drag("Map zoom", settings.map_zoom, 0.02, 1, 4, "%.2fx")
    _, settings.map_size = ui.slider_int("Map size", settings.map_size, 120, 360, "%d px")
    check("hotbar_keys", "Keys on the action bar's slots")
    _, settings.text_size = ui.slider_int("Number size", settings.text_size, 10, 40)
    _, settings.meter_rows = ui.slider_int("Meter rows", settings.meter_rows, 1, 10)
    _, settings.low_hp_at = ui.slider("Low HP below", settings.low_hp_at, 0.1, 0.6, "%.2f")
    _, settings.toast_seconds = ui.slider("Messages stay", settings.toast_seconds, 1, 10, "%.0f s")
    if #settings.favorites > 0 and ui.button("Forget the starred keywords (" .. #settings.favorites .. ")") then
      settings.favorites = {}
    end
  end

  if ui.collapsing_header("Windows") then
    if ui.button(ui.layout_mode() and "Done moving" or "Move windows") then ui.set_layout_mode(not ui.layout_mode()) end
    ui.text_disabled("Put a window back where Aero places it:")
    for i, w in ipairs(WINDOWS) do
      if ui.small_button((w:gsub("^Aero: ", ""))) then ui.clear_layout(w) end
      if i % 6 ~= 0 then ui.same_line() end
    end
    ui.new_line()
  end
  ui.pop_font()
  A.pop_style()
end

on("settings", A.settings_ui)

on("menu_bar", function()
  local function toggle(label, key)
    local c, v = ui.menu_item(label, nil, settings[key])
    if c then settings[key] = v end
  end
  if ui.begin_menu("Prompts") then
    if ui.menu_item("Keyboard and mouse", nil, settings.prompts == 1) then settings.prompts = 1 end
    if ui.menu_item("Controller", nil, settings.prompts == 2) then settings.prompts = 2 end
    ui.end_menu()
  end
  for _, group in ipairs(PARTS) do
    if ui.begin_menu(group[1]) then
      for _, p in ipairs(group[2]) do toggle(p[2], p[1]) end
      ui.end_menu()
    end
  end
  if ui.begin_menu("Size") then
    for _, v in ipairs({ 0.8, 1.0, 1.2, 1.5 }) do
      if ui.menu_item(string.format("%.0f%%", v * 100), nil, math.abs(settings.scale - v) < 0.01) then settings.scale = v end
    end
    ui.end_menu()
  end
  local c, v = ui.menu_item("Character window", nil, A.open.hub)
  if c then A.open.hub = v end
  if ui.menu_item("Move windows", "Ctrl+F6", ui.layout_mode()) then ui.set_layout_mode(not ui.layout_mode()) end
end)

on("load", function()
  local fonts = ui.fonts()
  local ok = false
  for _, f in ipairs(fonts) do if f == settings.font then ok = true end end
  if not ok then settings.font = fonts[1] end
  if type(settings.favorites) ~= "table" then settings.favorites = {} end
  log(string.format("Aero: %d font(s), %s prompts%s", #fonts, settings.prompts == 2 and "controller" or "keyboard and mouse",
    chat and ", online" or ""))
end)
