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

-- Settings (or a profile) from before the crossbar: the shortcuts the player
-- chose come over to the crossbar's set, wherever it leaves them free. One of
-- its own shortcuts on the same buttons changes places with the player's, or
-- goes to free ones.
-- Those it can't take are kept in settings.chords_moved, for the notice below.
local function free_chord(set)
  for _, t in ipairs({ "l2", "r2", "l2+r2", "r2+l2" }) do
    for _, b in ipairs({ "start", "select", "l1", "r1" }) do
      local used = false
      for _, o in pairs(set) do if o[1] == t and o[2] == b then used = true end end
      if not used then return { t, b } end
    end
  end
  return { "", "start" }
end
function SUI.carry_chords(pad)
  if type(pad) ~= "table" or type(pad.chords) ~= "table" or pad.cross_chords then return end
  local set, moved = SUI.copy(SUI.DEFAULTS.pad.cross_chords), {}
  for _, a in ipairs(SUI.MOD_ACTIONS) do
    local c, d = pad.chords[a.id], SUI.DEFAULTS.pad.chords[a.id] or { "", "start" }
    if type(c) == "table" and c[1] and (c[1] ~= d[1] or (c[1] ~= "" and c[2] ~= d[2])) then
      if SUI.crossbar_chord(c[1], c[2]) then moved[#moved + 1] = a.id
      else
        for id, o in pairs(set) do
          if id ~= a.id and c[1] ~= "" and o[1] == c[1] and o[2] == c[2] then
            local own = set[a.id]
            set[a.id] = SUI.copy(c)
            set[id] = own or free_chord(set)
            break
          end
        end
        set[a.id] = SUI.copy(c)
      end
    end
  end
  pad.cross_chords = set
  settings.chords_moved = #moved > 0 and moved or nil
end

local TRIGGERS = { "", "l2", "r2", "l2+r2", "r2+l2", "l1", "r1" }
local TRIGGER_NAMES = { "Not bound", "L2", "R2", "L2 then R2", "R2 then L2", "L1", "R1" }
local BUTTONS = { "cross", "circle", "square", "triangle", "up", "down", "left", "right", "start", "select", "l1", "r1" }
if input.bind_pad and pcall(input.pad_held, "l1+r1") then   -- (as 26_crossbar.lua's can_hold_bumpers)
  for _, t in ipairs({ { "l1+r1", "L1 then R1" }, { "r1+l1", "R1 then L1" } }) do
    TRIGGERS[#TRIGGERS + 1], TRIGGER_NAMES[#TRIGGER_NAMES + 1] = t[1], t[2]
  end
  BUTTONS[#BUTTONS + 1], BUTTONS[#BUTTONS + 2] = "l2", "r2"
end

-- The shortcuts in use, and whether the crossbar keeps one from working.
local function chords(f) return SUI.crossbar_on() and f.cross_chords or f.chords end
-- A shortcut's buttons as they're pressed (the crossbar's can change places).
local function pressed(c)
  if not SUI.crossbar_on() then return c end
  return { SUI.crossbar_swap(c[1]), SUI.crossbar_swap(c[2]) }
end
-- (a trigger is only L1's and R1's button, and nothing is its own)
local function fits(c) return not (c[2]:match("2$") and c[1]:find("2")) and not c[1]:find(c[2], 1, true) end
local function taken(c) return SUI.crossbar_on() and SUI.crossbar_chord(c[1], c[2]) end

-- The game's first-person view is a trigger's tap as the game comes, easily
-- done by accident with the crossbar. Where R3 is free (none of the game's
-- actions on it) it can go there: returns that trigger, or nil.
local function view_trigger()
  if not (SUI.crossbar_on() and input.actions) then return nil end
  local b = input.button("cam_mode")
  if b ~= "l2" and b ~= "r2" or not SUI.crossbar_chord(b, "cross") then return nil end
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
  for action, kept in pairs(chords(f)) do
    local c = kept[1] and kept[2] and pressed(kept) or {}
    if c[1] and c[1] ~= "" and fits(c) and not taken(c) and SUI.mod_action(action) then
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

-- Once: the player's own shortcuts the crossbar's buttons took.
local MOVED = "Aether Shortcuts moved"
SUI.register_window(MOVED, "Moved shortcuts (once, after an update)", { fixed = true, note = "Opens once, when the crossbar takes a shortcut you had chosen." })
local function chord_text(c)
  if not c or c[1] == "" then return "none" end
  return "{" .. c[1]:gsub("%+", "}{") .. "} + {" .. c[2] .. "}"
end
on("frame", function()
  local moved = settings.chords_moved
  if not moved or not settings.setup_done or not settings.pad.enabled or not SUI.crossbar_on() then return end
  if not settings.global.enabled or not game.valid or SUI.hidden or ui.layout_mode() or SUI.free_hidden(MOVED) then return end
  if game.battle and game.battle.active or type(_G.menu) == "table" and menu.current() then return end
  local function done() settings.chords_moved = nil end
  local dw, dh = ui.display_size()
  ui.set_next_window_pos(dw / 2, dh * 0.4, "always", 0.5, 0.5)
  if SUI.begin_free(MOVED, { auto_resize = true, no_collapse = true, no_saved = true, on_close = done }) then
    ui.text("The new crossbar uses the buttons of some shortcuts you chose:")
    ui.spacing()
    for _, id in ipairs(moved) do
      local a = SUI.mod_action(id)
      if a then SUI.glyph_text(("%s: %s is now %s"):format(a.name, chord_text(settings.pad.chords[id]), chord_text(pressed(settings.pad.cross_chords[id] or { "", "start" })))) end   -- (none: a shortcut the crossbar's set hasn't)
    end
    ui.spacing()
    if ui.button("OK") then done() end
    ui.same_line()
    if ui.button("Change them") then done(); SUI.config_select("Controller") end
    ui.same_line()
    if ui.button("Turn the crossbar off") then done(); settings.crossbar.enabled = false end
  end
  SUI.end_free()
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
    ui.text_wrapped("The crossbar has the buttons it holds with the D-pad and the face buttons, so these are the shortcuts used with it. Switch it off (Crossbar page) for the others.")
  end
  for _, a in ipairs(SUI.MOD_ACTIONS) do
    ui.push_id(a.id)
    local kept = set[a.id] or { "", "start" }
    local c = { table.unpack(pressed(kept)) }
    local function keep() set[a.id] = pressed(c) end   -- (as the triggers have it)
    ui.set_next_item_width(130 * u)
    local ct, vt = ui.combo("##trigger", index_of(TRIGGERS, c[1]), TRIGGER_NAMES)
    if ct then c[1] = TRIGGERS[vt]; keep() end
    ui.same_line()
    if c[1] ~= "" then
      ui.set_next_item_width(110 * u)
      local names = {}
      for i, b in ipairs(BUTTONS) do names[i] = SUI.glyph_name(b) end
      local cb, vb = ui.combo("##button", index_of(BUTTONS, c[2]), names)
      if cb then c[2] = BUTTONS[vb]; keep() end
      ui.same_line()
    end
    ui.text(a.name)
    if c[1] ~= "" and not fits(c) then ui.same_line(); ui.text_colored(0xffff8060, "(these don't go together)")
    elseif c[1] ~= "" and taken(c) then ui.same_line(); ui.text_colored(0xffff8060, "(the crossbar's: pick another)") end
    ui.pop_id()
  end
  if view_trigger() then
    SUI.edit.chk(f, "view_r3", "First-person view on the right stick's click (a trigger's tap does nothing)")
  end
  ui.spacing()
  ui.text_disabled("In Aether's windows: the D-pad and OK use them, Cancel closes the newest one.")
  ui.text_disabled("Right-stick click opens an item's actions (Inventory) where the runtime supports it.")
end
