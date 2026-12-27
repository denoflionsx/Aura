-- The settings window and the overlay menu.
local prompts = { "Keyboard and mouse", "Controller", "Automatic" }
local layouts = { "Automatic", "Controller", "Keyboard", "Both" }
local families = { "Auto", "Sony", "Xbox", "Nintendo", "Generic" }

local PARTS = {
  { "HUD", {
    { "player", "Kite's frame" }, { "target", "The target's frame" }, { "party", "The party list" },
    { "enemies", "The enemy list" }, { "minimap", "The minimap" }, { "hotbar", "The action bar" },
    { "infobar", "The system bar" }, { "chat", "The chat (online)" },
  } },
  { "Combat", {
    { "combat_text", "Floating numbers" }, { "nameplates", "Nameplates" }, { "meter", "The damage meter" },
    { "callouts", "Callouts (Protect Break, Data Drain)" }, { "low_hp", "Red edges at low HP" },
  } },
  { "Menus", {
    { "hub", "The character window (in place of the Personal menu)" },
    { "gate", "The Chaos Gate (in place of the game's)" }, { "shop", "The merchant panel in shops" },
    { "interactions", "Storage, trade and other interactions" }, { "name_entry", "Registration" },
    { "dialogue", "Dialogue, notices and speech bubbles" }, { "toasts", "Messages" }, { "zone_text", "Place names on arriving" },
  } },
}

local WINDOWS = {
  "Aero: player", "Aero: target", "Aero: party", "Aero: enemies", "Aero: map", "Aero: cross hotbar",
  A.bar_titles[1], A.bar_titles[2], A.bar_titles[3], A.bar_titles[4],
  "Aero: info bar", "Aero: controls", "Aero: dialogue", "Aero: meter", "Aero: objective", "Aero: chat", "Aero: Personal", "Aero: Chaos Gate",
}

local function check(key, label)
  local c, v = ui.checkbox(label, settings[key])
  if c then settings[key] = v end
end

local function font_index(fonts)
  for i, font in ipairs(fonts) do
    if font == settings.font then return i end
  end
  return 1
end

on("settings", function()
  A.s, A.fade = ui.scale(), 1
  A.push_style()
  A.font(15)
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  dl:image("tex/orb.png", x, y, x + 40 * A.s, y + 40 * A.s)
  A.text(dl, x + 52 * A.s, y, A.C.text, "Aero", 24)
  A.text(dl, x + 52 * A.s, y + 28 * A.s, A.C.dim, "The World   /   Interface settings", 13, nil, true)
  ui.dummy(420 * A.s, 48 * A.s)

  A.input_settings()

  A.section("Look")
  check("stock_portraits", "Original portraits")
  local _
  _, settings.scale = ui.slider("Size", settings.scale, 0.6, 2.0, "%.2f")
  local fonts = ui.fonts()
  local c, v = ui.combo("Font", font_index(fonts), fonts)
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
end)

function A.input_settings(enter)
  A.section("Input")
  if enter then ui.focus_next() end
  for i, label in ipairs(prompts) do
    if i > 1 then ui.same_line() end
    if ui.radio_button(label, settings.prompts == i) then settings.prompts = i end
  end
  local changed, family = ui.combo("Controller glyphs", settings.glyphs, families)
  if changed then settings.glyphs = family end
  local x, y = ui.cursor_screen_pos()
  for _, button in ipairs({ "cross", "circle", "square", "triangle", "l1", "r1", "l2", "r2", "start" }) do
    x = x + A.pad_icon(ui.draw_list(), x, y, 19 * A.s, button, true) + 4 * A.s
  end
  ui.dummy(1, 20 * A.s)
  check("core_hints", "Core controls")
  ui.same_line()
  check("context_hints", "Context controls")
  local changed, layout = ui.combo("Hotbar layout", settings.bar_layout, layouts)
  if changed then settings.bar_layout = layout end
  if settings.hotbar and A.in_world() and ui.button("Edit action bar") then A.edit_hotbar() end
  if input.targeting then
    ui.text_wrapped("For D-pad targeting, Cancel to release, free look and bumper targeting, open Aura Settings > Controls.")
  end
  check("chords", "Controller shortcuts")
  if settings.chords then
    if A.can_hold_bumpers then
      local _, hold = ui.combo("Hold for shortcuts", settings.pad_hold, { "L2 and R2", "L1 and R1", "L1, R1, L2 and R2" })
      settings.pad_hold = hold
    end
    local hold = A.pad_hold()
    check("wxhb", "Double-tap hotbars")
    if settings.wxhb then
      local _, interval = ui.slider_int("Double-tap window", settings.double_tap_ms, 50, 500, "%d ms")
      settings.double_tap_ms = math.max(50, math.min(interval, 500))
    end
    if hold.left == "l2" then
      local _, mode = ui.combo("First person", settings.camera + 1, { "Ask on first tap", "Right stick click", "Original trigger" })
      settings.camera = mode - 1
      ui.text_wrapped("A stick click is used only when the game leaves it free.")
    end
    local extra = hold.four and "L1 set" or "Extra left"
    A.hints({ { input.hotkey("personal"), { hold.left, "start" }, "Live menu" }, { nil, hold.prompts[3], extra }, { nil, hold.prompts[4], hold.four and "R1 set" or "Extra right" } })
  end
  A.hints({ { "Ctrl+F6", { "l3", "triangle" }, "Edit HUD", physical = true }, { nil, "l3", "Cursor", physical = true }, { "Right click", "r3", "Menu" } })
  if ui.collapsing_header("Keyboard hotbars") then
    for bar, label in ipairs({ "1 … =", "Shift + 1 … =", "Ctrl + 1 … =", "Alt + 1 … =" }) do
      ui.push_id(bar)
      local _, visible = ui.checkbox("##visible", settings.bar_visible[bar])
      settings.bar_visible[bar] = visible
      ui.same_line()
      ui.set_next_item_width(122 * A.s)
      _, settings.bar_shape[bar] = ui.combo(label, settings.bar_shape[bar], A.bar_shapes)
      ui.pop_id()
    end
    ui.text_disabled("Rows × columns. Hidden bars keep their shortcuts.")
  end
end

local function toggle(label, key)
  local changed, value = ui.menu_item(label, nil, settings[key])
  if changed then settings[key] = value end
end

local function options(title, key, labels)
  if not ui.begin_menu(title) then return end
  for index, label in ipairs(labels) do
    if ui.menu_item(label, nil, settings[key] == index) then settings[key] = index end
  end
  ui.end_menu()
end

on("menu_bar", function()
  options("Prompts", "prompts", prompts)
  options("Hotbar layout", "bar_layout", layouts)
  if settings.hotbar and A.in_world() and ui.menu_item("Edit action bar") then A.edit_hotbar() end
  options("Controller glyphs", "glyphs", families)
  toggle("Core controls", "core_hints")
  toggle("Context controls", "context_hints")
  toggle("Original portraits", "stock_portraits")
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
  settings.font = fonts[font_index(fonts)]
  if type(settings.favorites) ~= "table" then settings.favorites = {} end
end)

A.context["Aero: map"] = function()
  if ui.menu_item("Reset zoom") then settings.map_zoom = 1.8 end
  if ui.menu_item("Map and legend") then A.show_map() end
  if ui.menu_item("Toggle game map") then input.press("map") end
end

A.context["Aero: player"] = function()
  toggle("Original portraits", "stock_portraits")
end
A.context["Aero: party"] = A.context["Aero: player"]

A.context["Aero: meter"] = function()
  toggle("Always visible", "meter_always")
end

local stick = {
  { "r3", "Move" }, { "l1", "Click" }, { "r1", "Right click" }, { { "up", "down" }, "Scroll" }, { "l3", "Exit cursor" },
}

local trackpad = {
  { "l1", "Click or tap" }, { "r1", "Right click or two-finger tap" }, { "dpad", "Resume" },
}

function A.cursor_controls()
  local _, _, cursor, source = input.last_device()
  if cursor then return source == "trackpad" and trackpad or stick end
end

function A.draw_controls(dl, hints, x, y, s)
  for _, hint in ipairs(hints) do
    x = x + A.prompt(dl, x, y, 21 * s, hint[1], true, true) + 5 * s
    A.text(dl, x, y + 2 * s, A.C.text, hint[2], 15 * s / A.s, nil, true)
    x = x + A.width(hint[2], 15 * s) + 20 * s
  end
end

local function strip(hints, x, y, s, width)
  local dl = ui.draw_list("foreground")
  A.panel(dl, x, y, x + width, y + 39 * s)
  A.draw_controls(dl, hints, x + 12 * s, y + 9 * s, s)
end

on("frame", function()
  if not settings.context_hints then return end
  local controls = A.cursor_controls()
  if controls then
    if A.cursor_inline then return end
    local s = math.min(A.k(), game.screen.w / 640)
    local x, y = A.at(0.5, 0.982)
    if A.action_top then y = A.action_top - 6 * s end
    strip(controls, x - 258 * s, y - 39 * s, s, 516 * s)
    return
  end
  if not A.pad() then return end
  local left, top, width, _, modifier = ui.keyboard_bounds()
  if left then
    local s = width / 768
    strip({ { "dpad", "Move" }, { "cross", "Type" }, { "square", "Erase" }, { "triangle", "Space" }, { "l3", modifier },
      { { "l1", "r1" }, "Caret" }, { "circle", "Cancel" }, { "start", "Done" } }, left, top - 42 * s, s, width)
  elseif ui.layout_mode() then
    local x, y = A.at(0.5, 0.44)
    local s = math.min(A.k(), game.screen.w / 600)
    strip({ { { "l1", "r1" }, "Window" }, { "dpad", "Move" }, { { "l2", "r2" }, "Scale" },
      { "triangle", "Reset" }, { "circle", "Done" } }, x - 280 * s, y, s, 560 * s)
  end
end)
