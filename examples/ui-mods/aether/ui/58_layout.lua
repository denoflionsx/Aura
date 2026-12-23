-- The Layout panel, in layout mode (Ctrl+F6): one window to pick any of
-- Aether's windows and set it up.
--
-- The list has every window once, by what it is: "HUD: ..." (the HUD's
-- parts), "Window: ..." (Aether's own windows) and "Game menu: ..." (the
-- game's menus Aether draws). A click on a window picks it too.
--
-- For the picked window: Shown (hidden HUD parts are off, hidden game menus
-- are the game's own again, hidden windows never open), Lock (its size and
-- place can't be changed by dragging outside layout mode), its size, where
-- it sits (where it was put, or centred across, down or both) and Reset.
-- Below: snapping, the grid, locking every window, and Done.

local E = SUI.edit

local picked = nil
local GROUP_ORDER = { HUD = 1, Window = 2, ["Game menu"] = 3 }

-- Every window, in the list's order: { key, label, hud = SUI.WINDOWS entry
-- or free = SUI.FREE_WINDOWS entry }.
local function all_windows()
  local list = {}
  for _, w in ipairs(SUI.WINDOWS) do list[#list + 1] = { key = w.key, label = "HUD: " .. w.name, group = "HUD", hud = w } end
  for _, e in ipairs(SUI.FREE_WINDOWS) do
    list[#list + 1] = { key = "free:" .. e.id, label = e.group .. ": " .. e.label, group = e.group, free = e }
  end
  table.sort(list, function(a, b)
    local ga, gb = GROUP_ORDER[a.group] or 9, GROUP_ORDER[b.group] or 9
    if ga ~= gb then return ga < gb end
    return a.label:lower() < b.label:lower()
  end)
  return list
end

-- Resets asked for in layout mode wait for its end (the runtime keeps every
-- place while it's on): the window goes back to Aether's own place and size.
SUI.layout_resets = {}

local POSITIONS = { "Where it was put", "Centred across", "Centred down", "Centred" }
local function position_index(h, v)
  if h and v then return 4 elseif v then return 3 elseif h then return 2 end
  return 1
end
local HV = { { false, false }, { true, false }, { false, true }, { true, true } }

local function hud_controls(item, u)
  local key, f = item.key, settings[item.key]
  local c, v = ui.checkbox("Shown", f.enabled ~= false); if c then f.enabled = v end
  ui.same_line()
  local cl, vl = ui.checkbox("Lock size and position", SUI.locked(key)); if cl then settings.layout.locked[key] = vl or nil end
  if ui.is_item_hovered() then ui.tooltip("Locked, it can't be dragged or sized outside layout mode.\nIn layout mode every window still moves.") end
  ui.same_line()
  if ui.small_button("Reset") then SUI.layout_resets[key] = true end
  if ui.is_item_hovered() then ui.tooltip("Back to Aether's own place and size, as you leave layout mode.") end
  if SUI.layout_resets[key] then ui.same_line(); ui.text_disabled("(resets as you leave)") end
  if f.enabled == false then ui.text_disabled("Hidden. Tick Shown to bring it back."); return end

  ui.set_next_item_width(220 * u); E.sld(f, "scale", "Size", SUI.SCALE_MIN, SUI.SCALE_MAX, "%.2fx")
  if f.width and not f.fixed_size then ui.set_next_item_width(220 * u); E.sldi(f, "width", "Width", 60, 1200) end
  local pos = f.pos or {}
  local cur = position_index(pos.custom and pos.ch, pos.custom and pos.cv)
  ui.set_next_item_width(220 * u)
  local cp, vp = ui.combo("Position", cur, POSITIONS)
  if cp and vp ~= cur then
    pos.ch, pos.cv = nil, nil
    if vp > 1 then SUI.centre_window(key, HV[vp][1], HV[vp][2]) end
  end
  if ui.tree_node("Stretch") then
    ui.set_next_item_width(200 * u); E.sld(f, "scale_x", "Across", SUI.SCALE_MIN, SUI.SCALE_MAX, "%.2fx")
    ui.set_next_item_width(200 * u); E.sld(f, "scale_y", "Down", SUI.SCALE_MIN, SUI.SCALE_MAX, "%.2fx")
    if item.hud.resizable then
      E.chk(f, "fixed_size", "Fixed size (drag its edges)")
      if ui.is_item_hovered() then ui.tooltip("The window keeps the size you drag it to; its lines fit the space.") end
    end
    ui.tree_pop()
  end
end

local function free_controls(item, u)
  local e = item.free
  local id = e.id
  if e.no_hide then ui.text_disabled("Always available.")
  else
    local c, v = ui.checkbox("Shown", not SUI.free_hidden(id)); if c then settings.layout.hidden[id] = (not v) or nil end
    if ui.is_item_hovered() then
      ui.tooltip(e.group == "Game menu" and "Hidden, the game draws this menu itself." or "Hidden, this window never opens.")
    end
  end
  if e.fixed then
    if e.note then ui.text_disabled(e.note) end
    return
  end
  ui.same_line()
  local cl, vl = ui.checkbox("Lock size and position", SUI.locked(id)); if cl then settings.layout.locked[id] = vl or nil end
  if ui.is_item_hovered() then ui.tooltip("Locked, it can't be dragged or sized outside layout mode.\nIn layout mode every window still moves.") end
  ui.same_line()
  if ui.small_button("Reset") then SUI.layout_resets[item.key] = true end
  if ui.is_item_hovered() then ui.tooltip("Back to Aether's own place, as you leave layout mode.") end
  if SUI.layout_resets[item.key] then ui.same_line(); ui.text_disabled("(resets as you leave)") end
  local cen = settings.layout.free_centre[id]
  if cen == nil and e.centred then cen = { h = true, v = true } end
  local cur = position_index(cen and cen.h, cen and cen.v)
  ui.set_next_item_width(220 * u)
  local cp, vp = ui.combo("Position", cur, POSITIONS)
  if cp and vp ~= cur then
    settings.layout.free_centre[id] = { h = HV[vp][1], v = HV[vp][2] }
    if vp > 1 then SUI.centre_free(e, HV[vp][1], HV[vp][2]) end
  end
  if e.note then ui.text_disabled(e.note) end
end

-- Locks or unlocks every window at once.
local function lock_all(on)
  for _, w in ipairs(SUI.WINDOWS) do settings.layout.locked[w.key] = on or nil end
  for _, e in ipairs(SUI.FREE_WINDOWS) do settings.layout.locked[e.id] = on or nil end
end

function SUI.layout_panel()
  local u = ui.scale()
  local list = all_windows()
  if SUI.layout_pick then picked, SUI.layout_pick = SUI.layout_pick, nil end
  local idx
  for i, it in ipairs(list) do if it.key == picked then idx = i end end
  if not idx then idx, picked = 1, list[1].key end
  local item = list[idx]

  local dw = ui.display_size()
  ui.set_next_window_pos(dw / 2, 8 * u, "appearing", 0.5, 0)
  if SUI.begin_free("Aether layout", { auto_resize = true, no_collapse = true }) then
    local names = {}
    for i, it in ipairs(list) do names[i] = it.label end
    ui.set_next_item_width(320 * u)
    local c, v = ui.combo("##window", idx, names)
    if c then picked, item = list[v].key, list[v] end
    if ui.is_item_hovered() then ui.tooltip("Every window, once. Clicking a window picks it too.") end
    ui.separator()
    if item.hud then hud_controls(item, u) else free_controls(item, u) end
    ui.separator()
    E.chk(settings.grid, "snap", "Snap to the grid"); ui.same_line(); E.chk(settings.grid, "show", "Show the grid")
    if ui.small_button("Lock all") then lock_all(true) end
    ui.same_line(); if ui.small_button("Unlock all") then lock_all(false) end
    ui.same_line(0, 24 * u)
    if ui.button("Done") then ui.set_layout_mode(false) end
    local dev = input.last_device and select(1, input.last_device())
    if dev == "pad" then
      SUI.glyph_text("{l1}{r1} Window   {up}{down} Move   {l2}{r2} Size   {triangle} Reset   {circle} Done", settings.global.subtext_color)
    else
      ui.text_disabled("Drag to move, mouse wheel to size, Ctrl+F6 or Done to finish.")
    end
  end
  SUI.end_free()
end

-- As layout mode ends (58_grid.lua has kept every window's place by then):
-- the resets asked for.
local was = false
on("frame", function()
  local now = ui.layout_mode()
  if was and not now then
    for key in pairs(SUI.layout_resets) do
      local id = key:match("^free:(.+)$")
      if id then
        local e = SUI.free_entry(id)
        settings.layout.free_centre[id] = nil
        if e then ui.clear_layout(e.title) end
      elseif settings[key] then
        local f = settings[key]
        f.scale, f.scale_x, f.scale_y = 1, 1, 1
        if f.pos then f.pos.custom, f.pos.ch, f.pos.cv = false, nil, nil end
        ui.clear_layout(SUI.title_of(key))
      end
      SUI.layout_resets[key] = nil
    end
  end
  was = now
end)
