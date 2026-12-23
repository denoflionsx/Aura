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
-- pressed (input.bind_pad), set on the Controller page. On runtimes without
-- input.bind_pad / input.navigate, the keyboard and mouse ways stay.

SUI.DEFAULTS.pad = {
  enabled = true,
  -- [Aether action] = { trigger, button }; the trigger "" leaves it unbound
  chords = {
    config = { "r2", "start" }, quests = { "r2", "up" }, players = { "r2", "left" },
    toggle_items = { "r2", "right" }, toggle_skills = { "r2", "down" }, personal = { "r2", "triangle" },
  },
}
SUI.fill(settings, { pad = SUI.DEFAULTS.pad })

local TRIGGERS = { "", "l2", "r2", "l2+r2", "r2+l2", "l1", "r1" }
local TRIGGER_NAMES = { "Not bound", "L2", "R2", "L2 then R2", "R2 then L2", "L1", "R1" }
local BUTTONS = { "cross", "circle", "square", "triangle", "up", "down", "left", "right", "start" }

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
  local action = id:match("^pad_(.+)$")
  if action and SUI.mod_action(action) then SUI.run_mod_action(action) end
end)

on("frame", function()
  local f = settings.pad
  if not (f.enabled and input.bind_pad and settings.global.enabled) then return end
  for action, c in pairs(f.chords) do
    if c[1] and c[1] ~= "" and c[2] and SUI.mod_action(action) then
      pcall(input.bind_pad, "pad_" .. action, c[1], c[2])
    end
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
  for _, a in ipairs(SUI.MOD_ACTIONS) do
    ui.push_id(a.id)
    local c = f.chords[a.id] or { "", "start" }
    ui.set_next_item_width(130 * u)
    local ct, vt = ui.combo("##trigger", index_of(TRIGGERS, c[1]), TRIGGER_NAMES)
    if ct then c[1] = TRIGGERS[vt]; f.chords[a.id] = c end
    ui.same_line()
    if c[1] ~= "" then
      ui.set_next_item_width(110 * u)
      local names = {}
      for i, b in ipairs(BUTTONS) do names[i] = SUI.glyph_name(b) end
      local cb, vb = ui.combo("##button", index_of(BUTTONS, c[2]), names)
      if cb then c[2] = BUTTONS[vb]; f.chords[a.id] = c end
      ui.same_line()
    end
    ui.text(a.name)
    ui.pop_id()
  end
  ui.spacing()
  ui.text_disabled("In Aether's windows: the D-pad and OK use them, Cancel closes the newest one.")
  ui.text_disabled("Right-stick click opens an item's actions (Inventory) where the runtime supports it.")
end
