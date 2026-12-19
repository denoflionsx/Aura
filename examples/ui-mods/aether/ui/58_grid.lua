-- The layout grid. In layout mode (Ctrl+F6) a grid is drawn over the
-- game's picture. With snapping on, each window the player moved lands on it
-- when they leave layout mode.
--
-- The runtime places windows itself while layout mode is on (a mod's requests
-- are ignored then), so the snap happens as layout mode ends: where the window
-- was left becomes its exact position (Layout & scaling), rounded to the grid,
-- and ui.clear_layout drops the runtime's own record of the drag so the exact
-- position applies. While dragging, an outline shows where it will land.

local E = SUI.edit
local chk, sldi, col = E.chk, E.sldi, E.col

-- The grid's cell in window pixels: its size scales with the UI scale.
local function cell() return math.max(2, settings.grid.size * ui.scale()) end

-- Rounds an offset at UI scale 1 (as exact positions keep them) to the grid.
function SUI.grid_snap(v)
  local s = settings.grid.size
  return math.floor(v / s + 0.5) * s
end

-- The anchor for a window by which third of the picture its centre is in, so
-- windows by the right or bottom edge keep that edge on the grid.
local function anchor_for(x, y, w, h, scr)
  local cx, cy = (x + w / 2 - scr.x) / scr.w, (y + h / 2 - scr.y) / scr.h
  local ax = cx < 1 / 3 and 0 or (cx > 2 / 3 and 1 or 0.5)
  local ay = cy < 1 / 3 and 0 or (cy > 2 / 3 and 1 or 0.5)
  return ax, ay
end

-- Where a window drawn at (x, y, w, h) lands: its anchor, its offset at UI
-- scale 1, and the snapped rectangle in window pixels (for the preview).
local function snapped(x, y, w, h)
  local scr, u = game.screen, ui.scale()
  local ax, ay = anchor_for(x, y, w, h, scr)
  -- The window's top-left corner on the grid (the grid starts at the picture's
  -- top-left), as an offset from the picture's anchor point: so it stays put
  -- when its contents change size, and keeps to its side at any resolution.
  local gx = scr.x + SUI.grid_snap((x - scr.x) / u) * u
  local gy = scr.y + SUI.grid_snap((y - scr.y) / u) * u
  local ox, oy = (gx - (scr.x + scr.w * ax)) / u, (gy - (scr.y + scr.h * ay)) / u
  return ax, ay, ox, oy, gx, gy
end

-- Whether a window drawn at r sits centred across (h) or down (v).
local function centred(r, h)
  local scr = game.screen
  if h then return math.abs(r[1] + r[3] / 2 - (scr.x + scr.w / 2)) <= 1 end
  return math.abs(r[2] + r[4] / 2 - (scr.y + scr.h / 2)) <= 1
end

-- Keeps where the window is now as its place: on the grid, or (exact) just
-- where the player left it.
local function snap_window(win, exact)
  local r = SUI.last[win.title]
  if not r then return end
  local ax, ay, ox, oy = snapped(r[1], r[2], r[3], r[4])
  if exact then
    local scr, u = game.screen, ui.scale()
    ox, oy = (r[1] - (scr.x + scr.w * ax)) / u, (r[2] - (scr.y + scr.h * ay)) / u
  end
  local f = settings[win.key]
  local pos = f.pos
  -- (a centred window stays centred while it's still in the middle; one the
  -- player dragged away isn't any more)
  pos.ch = pos.ch and centred(r, true) or nil
  pos.cv = pos.cv and centred(r, false) or nil
  pos.custom, pos.anchor, pos.x, pos.y = true, math.floor(ay * 2 + 0.5) * 3 + math.floor(ax * 2 + 0.5) + 1, ox, oy
  -- The runtime's record of the drag wins over Aether's place, so it has to
  -- go. Either way the window's mouse-wheel scale goes with it: keep that in
  -- the window's own Scale (and a fixed-size window's size) first.
  local title = SUI.title_of(win.key)
  local wheel = ui.layout_scale(title)
  if wheel ~= 1 then f.scale = math.max(SUI.SCALE_MIN, math.min(SUI.SCALE_MAX, f.scale * wheel)) end
  if f.fixed_size and r[3] then f.fixed_w, f.fixed_h = r[3], r[4] end
  ui.clear_layout(title)   -- forget the drag
end

-- Whether a window drawn this frame sits off the grid.
local function off_grid(win)
  local r = SUI.last[win.title]
  -- (a window just shown, or still sizing itself, isn't where it'll be yet:
  -- its first frames after a restart would otherwise be kept as its place)
  if not r or r[5] ~= SUI.frame_no or (r[6] or 0) < 5 then return false end
  local _, _, _, _, sx, sy = snapped(r[1], r[2], r[3], r[4])
  local pos = settings[win.key].pos
  local off_x = (pos.custom and pos.ch) and not centred(r, true) or (not (pos.custom and pos.ch) and math.abs(sx - r[1]) > 0.5)
  local off_y = (pos.custom and pos.cv) and not centred(r, false) or (not (pos.custom and pos.cv) and math.abs(sy - r[2]) > 0.5)
  return off_x or off_y
end

function SUI.snap_all()
  for _, w in ipairs(SUI.WINDOWS) do snap_window(w) end
end

-- Snapping: whenever it's on and layout mode is off, a window found off the
-- grid is snapped onto it. That catches every window the player moved,
-- however layout mode ended, and tries again if a snap didn't take. A window
-- that stays off the grid after a few tries is left alone and reported (once
-- in imoq.log, and on the Grid page): something outside Aether is holding it.
local tries, stuck = {}, {}
-- Windows centred from the Layout panel: their places from layout mode are
-- dropped as it ends, so the centring takes (in layout mode the runtime
-- keeps the window where it is).
local to_centre = {}
-- Where each centred window was when layout mode saw it first: dragged from
-- there, its centring goes (no Un-center needed before placing it by hand).
local centre_mark, free_mark = {}, {}
local was_layout = false
-- (a centred side is judged by the window's middle, so a window that only
-- changes size, as the dialog box does with its text, hasn't moved)
local function mark_of(pos, r)
  return { pos.ch and (r[1] + r[3] / 2) or r[1], pos.cv and (r[2] + r[4] / 2) or r[2] }
end
local function moved(a, b) return math.abs(a[1] - b[1]) > 2 or math.abs(a[2] - b[2]) > 2 end
function SUI.centre_window(key, h, v)
  local f, w = settings[key], SUI.WIN[key]
  local pos = f.pos
  -- (where it is now, dragged or not, for the side that isn't centred)
  local r = SUI.last[w.title]
  if r then
    local ax, ay, ox, oy = snapped(r[1], r[2], r[3], r[4])
    pos.anchor, pos.x, pos.y = math.floor(ay * 2 + 0.5) * 3 + math.floor(ax * 2 + 0.5) + 1, ox, oy
  end
  pos.custom = true
  if h then pos.ch = true end
  if v then pos.cv = true end
  to_centre[key] = true
  centre_mark[key] = nil
end
-- The same for a free window (a menu's): kept by its ID in the layout settings.
local free_to_centre = {}   -- [title] = true
function SUI.centre_free(entry, h, v)
  local all = settings.layout.free_centre
  local cen = all[entry.id] or {}
  if h then cen.h = true end
  if v then cen.v = true end
  all[entry.id] = cen
  free_to_centre[entry.title] = true
  free_mark[entry.id] = nil
end
SUI.grid_stuck = stuck
local layout_panel   -- (below: the Layout panel)
on("frame", function()
  local now = ui.layout_mode()
  if now then
    for t in pairs(stuck) do stuck[t] = nil end   -- a new arrangement: try again
    for t in pairs(tries) do tries[t] = nil end
    -- A centred window the player drags is no longer centred.
    for _, w in ipairs(SUI.WINDOWS) do
      local pos, rr = settings[w.key].pos, SUI.last[w.title]
      if pos and (pos.ch or pos.cv) and rr then
        local m = centre_mark[w.key]
        if not m then centre_mark[w.key] = mark_of(pos, rr)
        elseif moved(m, mark_of(pos, rr)) then pos.ch, pos.cv, to_centre[w.key], centre_mark[w.key] = nil, nil, nil, nil end
      end
    end
    for id, cen in pairs(settings.layout.free_centre) do
      local rr = SUI.free_last[id]
      if cen and rr then
        local m = free_mark[id]
        if not m then free_mark[id] = { rr[1], rr[2] }
        elseif moved(m, rr) then settings.layout.free_centre[id], free_mark[id] = nil, nil
          for t in pairs(free_to_centre) do if SUI.free_id(t) == id then free_to_centre[t] = nil end end
        end
      end
    end
  elseif was_layout then
    -- Layout mode just ended: every window keeps where it was left (on the
    -- grid when snapping is on), and centred ones take their centre.
    for k in pairs(centre_mark) do centre_mark[k] = nil end
    for k in pairs(free_mark) do free_mark[k] = nil end
    if game.valid then
      for _, w in ipairs(SUI.WINDOWS) do
        local pos = settings[w.key].pos
        -- (a centred one keeps its centring, and where it was left the other way)
        local ch, cv = pos and pos.ch, pos and pos.cv
        snap_window(w, not settings.grid.snap)
        if pos then pos.ch, pos.cv = ch, cv end
        to_centre[w.key] = nil
      end
    end
    for t in pairs(free_to_centre) do ui.clear_layout(t); free_to_centre[t] = nil end
  elseif next(to_centre) or next(free_to_centre) then
    for key in pairs(to_centre) do ui.clear_layout(SUI.title_of(key)); to_centre[key] = nil end
    for t in pairs(free_to_centre) do ui.clear_layout(t); free_to_centre[t] = nil end
  elseif settings.grid.snap and game.valid then
    for _, w in ipairs(SUI.WINDOWS) do
      if off_grid(w) then
        if not stuck[w.title] then
          tries[w.title] = (tries[w.title] or 0) + 1
          if tries[w.title] > 4 then
            stuck[w.title] = true
            log(("grid: %s won't move onto the grid; try Reset layout in the Mods window"):format(w.title))
          else
            snap_window(w)
          end
        end
      else
        tries[w.title] = nil
      end
    end
  end

  was_layout = now
  if now and game.valid then layout_panel() end
  local g = settings.grid
  if not (now and g.show and game.valid) then return end
  local scr = game.screen
  local dl = ui.draw_list("background")
  local step = cell()
  local n = 0
  for x = scr.x, scr.x + scr.w, step do
    dl:line(x, scr.y, x, scr.y + scr.h, (n % g.major == 0) and g.major_color or g.color, 1)
    n = n + 1
  end
  n = 0
  for y = scr.y, scr.y + scr.h, step do
    dl:line(scr.x, y, scr.x + scr.w, y, (n % g.major == 0) and g.major_color or g.color, 1)
    n = n + 1
  end
  if g.center then
    dl:line(scr.x + scr.w / 2, scr.y, scr.x + scr.w / 2, scr.y + scr.h, g.center_color, 1)
    dl:line(scr.x, scr.y + scr.h / 2, scr.x + scr.w, scr.y + scr.h / 2, g.center_color, 1)
  end
  -- Where each window will land.
  if g.snap and g.preview then
    local fg = ui.draw_list("foreground")
    for _, w in ipairs(SUI.WINDOWS) do
      local r = SUI.last[w.title]
      if r then
        local _, _, _, _, sx, sy = snapped(r[1], r[2], r[3], r[4])
        if math.abs(sx - r[1]) > 0.5 or math.abs(sy - r[2]) > 0.5 then
          fg:rect(sx, sy, sx + r[3], sy + r[4], settings.global.target_color, settings.global.rounding, 1.5)
        end
      end
    end
  end
end)

-- The Layout panel: in layout mode, exact controls for the window the mouse
-- was last over (or one picked from the list). The mouse wheel over a window
-- scales it evenly (the runtime's); this adds stretching across and down.
local picked = nil

layout_panel = function()
  local E2 = SUI.edit
  -- A window clicked in layout mode becomes the one shown; otherwise it stays
  -- whatever the dropdown was last set to.
  if SUI.layout_pick then picked, SUI.layout_pick = SUI.layout_pick, nil end
  picked = picked or SUI.WINDOWS[1].key
  local u = ui.scale()
  local dw = ui.display_size()
  ui.set_next_window_pos(dw / 2, 8 * u, "appearing", 0.5, 0)
  if SUI.begin_free("Aether layout", { auto_resize = true, no_collapse = true }) then
    -- The HUD's windows, then the menus' (free windows: "free:<id>").
    local names, keys, idx = {}, {}, 1
    for _, w in ipairs(SUI.WINDOWS) do names[#names + 1] = w.name; keys[#keys + 1] = w.key end
    for _, e in ipairs(SUI.FREE_LAYOUT) do names[#names + 1] = e.name; keys[#keys + 1] = "free:" .. e.id end
    for i, k in ipairs(keys) do if k == picked then idx = i end end
    ui.set_next_item_width(220 * u)
    local c, v = ui.combo("Window", idx, names); if c then picked = keys[v] end
    ui.same_line(); ui.text_disabled("(or click one)")
    local free_id = picked:match("^free:(.+)$")
    if free_id then
      local entry
      for _, e in ipairs(SUI.FREE_LAYOUT) do if e.id == free_id then entry = e end end
      local cen = settings.layout.free_centre[free_id]
      if ui.button("Center") then SUI.centre_free(entry, true, true) end
      ui.same_line(); if ui.button("Horizontal center") then SUI.centre_free(entry, true, false) end
      ui.same_line(); if ui.button("Vertical center") then SUI.centre_free(entry, false, true) end
      if cen and (cen.h or cen.v) then
        ui.same_line()
        if ui.small_button("Un-center") then settings.layout.free_centre[free_id] = nil end
        ui.text_disabled(("Centred %s%s. It moves there as you leave layout mode (Ctrl+F6)."):format(
          cen.h and "across" or "", (cen.h and cen.v) and " and down" or (cen.v and "down" or "")))
      end
      ui.text_disabled("Menu windows size themselves; their text size is on Game menus > Menu appearance.")
      ui.text_disabled("Drag windows to move them. Ctrl+F6 when done.")
      SUI.end_free()
      return
    end
    local f = settings[picked]
    local lo, hi = SUI.SCALE_MIN, SUI.SCALE_MAX
    ui.set_next_item_width(200 * u); E2.sld(f, "scale", "Scale", lo, hi, "%.2f")
    ui.set_next_item_width(200 * u); E2.sld(f, "scale_x", "Stretch across", lo, hi, "%.2f")
    ui.set_next_item_width(200 * u); E2.sld(f, "scale_y", "Stretch down", lo, hi, "%.2f")
    if SUI.WIN[picked].resizable then
      E2.chk(f, "fixed_size", "Fixed size: drag its edges")
      if ui.is_item_hovered() then ui.tooltip("The window keeps the size you drag it to; its lines fit the space.") end
    end
    if f.width and not f.fixed_size then ui.set_next_item_width(200 * u); E2.sldi(f, "width", "Width", 60, 1200) end
    -- Centring: across, down, or both (taken as layout mode ends).
    if ui.button("Center") then SUI.centre_window(picked, true, true) end
    ui.same_line(); if ui.button("Horizontal center") then SUI.centre_window(picked, true, false) end
    ui.same_line(); if ui.button("Vertical center") then SUI.centre_window(picked, false, true) end
    local pos = f.pos
    if pos and pos.custom and (pos.ch or pos.cv) then
      ui.same_line()
      if ui.small_button("Un-center") then pos.ch, pos.cv = nil, nil end
      ui.text_disabled(("Centred %s%s. It moves there as you leave layout mode (Ctrl+F6)."):format(
        pos.ch and "across" or "", (pos.ch and pos.cv) and " and down" or (pos.cv and "down" or "")))
    end
    if ui.button("Reset size") then f.scale, f.scale_x, f.scale_y = 1, 1, 1 end
    ui.same_line()
    E2.chk(settings.grid, "snap", "Snap to the grid")
    ui.text_disabled("Drag windows to move them; the mouse wheel over one scales it. Ctrl+F6 when done.")
  end
  SUI.end_free()
end

function SUI.grid_page(g)
  chk(g, "show", "Show the grid in layout mode (Ctrl+F6)")
  chk(g, "snap", "Snap windows to it when leaving layout mode")
  sldi(g, "size", "Cell size (pixels at UI scale 1)", 4, 128)
  sldi(g, "major", "A brighter line every (cells)", 1, 16)
  chk(g, "center", "Centre lines"); ui.same_line(); chk(g, "preview", "Show where windows will land")
  col(g, "color", "Lines##colour"); col(g, "major_color", "Brighter lines##colour"); col(g, "center_color", "Centre lines##colour")
  ui.spacing()
  if ui.button("Snap every window now") then SUI.snap_all() end
  local held = {}
  for t in pairs(SUI.grid_stuck) do held[#held + 1] = t:gsub("^Aether ", "") end
  if #held > 0 then
    table.sort(held)
    ui.text_colored(0xffff8060, "Couldn't snap: " .. table.concat(held, ", ") .. ". Reset layout in the Mods window, then try again.")
  end
end
