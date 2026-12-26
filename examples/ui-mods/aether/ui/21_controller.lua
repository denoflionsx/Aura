-- Playing with a controller only.
--
-- Aether's own windows (configuration, Players, Quest log, Inventory,
-- Skills, the Personal window, item actions...) are live panels while open:
-- the D-pad and OK work their buttons and lists (input.navigate), the left
-- stick still moves Kite, and Cancel closes the newest one (the runtime's
-- "nav_cancel"). Each window takes the focus as it appears (SUI.begin_free).
-- The game's menus Aether draws get the pad from the runtime itself
-- (menu.replace), their focus kept with the `menu` window option.
--
-- Controller shortcuts open Aether's windows: a trigger held and a button
-- pressed (input.bind_pad), set on the Controller page. The crossbar
-- (26_crossbar.lua) has the triggers with the D-pad and the face buttons, so
-- while it's on the shortcuts are a second set, clear of those; switching it off
-- brings the first back. On runtimes without
-- input.bind_pad / input.navigate, the keyboard and mouse ways stay.

SUI.DEFAULTS.pad = {
  enabled = true,
  -- [Aether action] = { trigger, button }; the trigger "" leaves it unbound
  chords = {
    config = { "r2", "start" }, quests = { "r2", "up" }, players = { "r2", "left" },
    toggle_items = { "r2", "right" }, toggle_skills = { "r2", "down" }, personal = { "r2", "triangle" },
  },
  -- the same while the crossbar is on
  cross_chords = {
    config = { "r2", "start" }, personal = { "l2", "start" },
    toggle_skills = { "l2", "select" }, toggle_items = { "r2", "select" },
    quests = { "l2+r2", "start" }, players = { "r2+l2", "start" },
    next_enemy = { "l2", "r1" }, next_ally = { "r2", "l1" }, auto_attack = { "r2", "r1" },
  },
  view_r3 = false,   -- the first-person view on R3 (a trigger's tap otherwise), with the crossbar
}
SUI.fill(settings, { pad = SUI.DEFAULTS.pad })

local TRIGGERS = { "", "l2", "r2", "l2+r2", "r2+l2", "l1", "r1" }
local TRIGGER_NAMES = { "Not bound", "L2", "R2", "L2 then R2", "R2 then L2", "L1", "R1" }
local BUTTONS = { "cross", "circle", "square", "triangle", "up", "down", "left", "right", "start", "select", "l1", "r1" }

-- The shortcuts in use, and whether the crossbar keeps one from working.
local function chords(f) return SUI.crossbar_on() and f.cross_chords or f.chords end
local function taken(c) return SUI.crossbar_on() and SUI.crossbar_chord(c[1], c[2]) end

-- The game's first-person view is a trigger's tap as the game comes, easily
-- done by accident with the crossbar. Where R3 is free (none of the game's
-- actions on it) it can go there: returns that trigger, or nil.
local function view_trigger()
  if not (SUI.crossbar_on() and input.actions) then return nil end
  local b = input.button("cam_mode")
  if b ~= "l2" and b ~= "r2" then return nil end
  for _, a in ipairs(input.actions()) do if input.button(a) == "r3" then return nil end end
  return b
end

-- Live panels: [window ID] = { close, frame, since }.
local panels = {}
local navigated = -1
local opened = 0
function SUI.nav_panel(id, close, appearing)
  local p = panels[id]
  -- (opening order, not the clock: two opened in one frame still have an order)
  if not p or appearing then opened = opened + 1; p = { since = opened }; panels[id] = p end
  p.close, p.frame = close, SUI.frame_no
  if navigated ~= SUI.frame_no and input.navigate then
    navigated = SUI.frame_no
    pcall(input.navigate)
  end
end
-- The newest live panel still open (drawn this frame or the last).
local function newest()
  local best, best_id
  for id, p in pairs(panels) do
    if p.frame >= SUI.frame_no - 1 and (not best or p.since > best.since) then best, best_id = p, id end
  end
  return best, best_id
end
SUI.nav_newest = newest

on("hotkey", function(id)
  if id == "nav_cancel" then
    local p, pid = newest()
    -- (dropped at once: a second Cancel goes to the next one)
    if p then panels[pid] = nil; p.close() end
    return
  end
  if id == "view_r3" then input.press("cam_mode") return end
  local action = id:match("^pad_(.+)$")
  if action and SUI.mod_action(action) then SUI.run_mod_action(action) end
end)

on("frame", function()
  local f = settings.pad
  if not (f.enabled and input.bind_pad and settings.global.enabled) then return end
  for action, c in pairs(chords(f)) do
    if c[1] and c[1] ~= "" and c[2] and c[1] ~= c[2] and not taken(c) and SUI.mod_action(action) then
      pcall(input.bind_pad, "pad_" .. action, c[1], c[2])
    end
  end
  -- (R3 is the loot rolls' while there are any: 63_loot.lua)
  local rolls = type(game.loot) == "table" and #game.loot > 0
  local t = f.view_r3 and not rolls and game.actions and game.actions.active and view_trigger()
  if t then
    pcall(input.bind_pad, "view_tap", t)   -- (its tap does nothing)
    pcall(input.bind_pad, "view_r3", "r3")
  end
end)

local function index_of(list, v)
  for i, x in ipairs(list) do if x == v then return i end end
  return 1
end

function SUI.controller_page(f)
  SUI.edit.chk(f, "enabled", "Controller shortcuts for Aether's windows (hold a trigger, press a button)")
  if not input.bind_pad then ui.text_disabled("This runtime has no controller shortcuts yet (it needs a newer Aura).") end
  if not f.enabled then return end
  local u = ui.scale()
  local set = chords(f)
  if SUI.crossbar_on() then
    ui.text_wrapped("The crossbar has the triggers with the D-pad and the face buttons, so these are the shortcuts used with it. Switch it off (Crossbar page) for the others.")
  end
  for _, a in ipairs(SUI.MOD_ACTIONS) do
    ui.push_id(a.id)
    local c = set[a.id] or { "", "start" }
    ui.set_next_item_width(130 * u)
    local ct, vt = ui.combo("##trigger", index_of(TRIGGERS, c[1]), TRIGGER_NAMES)
    if ct then c[1] = TRIGGERS[vt]; set[a.id] = c end
    ui.same_line()
    if c[1] ~= "" then
      ui.set_next_item_width(110 * u)
      local names = {}
      for i, b in ipairs(BUTTONS) do names[i] = SUI.glyph_name(b) end
      local cb, vb = ui.combo("##button", index_of(BUTTONS, c[2]), names)
      if cb then c[2] = BUTTONS[vb]; set[a.id] = c end
      ui.same_line()
    end
    ui.text(a.name)
    if c[1] ~= "" and taken(c) then ui.same_line(); ui.text_colored(0xffff8060, "(the crossbar's: pick another)") end
    ui.pop_id()
  end
  if view_trigger() then
    SUI.edit.chk(f, "view_r3", "First-person view on the right stick's click (a trigger's tap does nothing)")
  end
  ui.spacing()
  ui.text_disabled("In Aether's windows: the D-pad and OK use them, Cancel closes the newest one.")
  ui.text_disabled("Right-stick click opens an item's actions (Inventory) where the runtime supports it.")
end
