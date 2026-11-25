-- unit-frames: the settings' defaults and the settings window (see frames.lua). What the player
-- changes is kept in ui-settings/unit-frames.json beside the game.

settings.default {
  scale = 1.0,
  width = 260,
  party_width = 200,
  enemy_width = 190,
  enemy_rows = 6,
  numbers = 1, -- 1: "63 / 80", 2: "79%", 3: "63 / 80 (79%)", 4: "63"
  show_player = true,
  show_target = true,
  show_party = true,
  show_enemies = true,
  show_conditions = true,
  show_portraits = true,
  show_actions = true,
  enemies_in_battle_only = false,
  show_dead_enemies = false,
  hide_game_panels = true,
}

Settings = {}

local NUMBERS = { "63 / 80", "79%", "63 / 80 (79%)", "63" }

function Settings.number_text(v, max)
  local n = settings.numbers
  local pct = (max and max > 0) and math.floor(v * 100 / max + 0.5) or 0
  if n == 2 then return pct .. "%" end
  if n == 3 then return string.format("%d / %d (%d%%)", v, max, pct) end
  if n == 4 then return tostring(v) end
  return string.format("%d / %d", v, max)
end

local function check(label, key)
  local changed, v = ui.checkbox(label, settings[key])
  if changed then settings[key] = v end
end

on("settings", function()
  ui.text_disabled("Ctrl+F6 moves the frames; the Mods window's Reset layout puts them back.")
  ui.separator()
  check("Kite's frame", "show_player")
  check("The target's frame", "show_target")
  check("The party list", "show_party")
  check("The enemy list", "show_enemies")
  if settings.show_enemies then
    ui.indent()
    check("Only in battle", "enemies_in_battle_only")
    check("Defeated enemies too", "show_dead_enemies")
    local _, rows = ui.slider_int("Rows", settings.enemy_rows, 1, 12)
    settings.enemy_rows = rows
    ui.unindent()
  end
  check("Conditions with their timers", "show_conditions")
  check("Portraits", "show_portraits")
  check("The action bar (Personal, Chat, Map, Options)", "show_actions")
  check("Hide the game's own panels", "hide_game_panels")
  ui.separator()
  local _, sc = ui.slider("Size", settings.scale, 0.5, 2.0, "%.2f")
  settings.scale = sc
  local _, w = ui.slider_int("Frame width", settings.width, 160, 480)
  settings.width = w
  local _, pw = ui.slider_int("Party width", settings.party_width, 140, 400)
  settings.party_width = pw
  local _, ew = ui.slider_int("Enemy width", settings.enemy_width, 140, 400)
  settings.enemy_width = ew
  local _, n = ui.combo("Numbers", settings.numbers, NUMBERS)
  settings.numbers = n
end)

-- The overlay's menu bar (` key): UI mods, unit-frames.
on("menu_bar", function()
  local function toggle(label, key)
    local c, v = ui.menu_item(label, nil, settings[key])
    if c then settings[key] = v end
  end
  toggle("Kite's frame", "show_player")
  toggle("The target's frame", "show_target")
  toggle("The party list", "show_party")
  toggle("The enemy list", "show_enemies")
  toggle("The action bar", "show_actions")
  toggle("Hide the game's own panels", "hide_game_panels")
  ui.separator()
  if ui.menu_item("Move windows", "Ctrl+F6", ui.layout_mode()) then
    ui.set_layout_mode(not ui.layout_mode())
  end
end)

