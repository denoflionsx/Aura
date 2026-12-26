-- Round minimap with the live picture, party, enemies and points of interest.

local ICONS = {
  portal = 0xff40f0ff, object = 0xffffe070, up = 0xff7cf08a, down = 0xffff7a6a, place = 0xfff4fbff, dungeon = 0xffffa050,
}

-- The game's six town symbols in service order.
local places = { "Chaos Gate", "Recorder (Save)", "Item Shop", "Elf's Haven (Storage)", "Magic Shop", "Weapon Shop" }
local rows = { 120, 96, 48, 24, 72, 0 }
local labels = { portal = "Magic portal", object = "Object", up = "Way up", down = "Way down", dungeon = "Dungeon entrance" }
local legends = {
  town = { "place", "place", "place", "place", "place", "place" },
  field = { "portal", "used", "dungeon" },
  dungeon = { "portal", "object", "up", "down" },
}

function A.map_icon(dl, x, y, r, index)
  local v = rows[index]
  dl:circle_filled(x, y, r + 1.5 * A.s, 0xeb092033)
  dl:game_image("town/TOWN01.CCS", "TEX_sr1map1", x - r, y - r, x + r, y + r, nil, 231 / 256, v / 256, 1, (v + 24) / 256)
end

local function marker(dl, x, y, kind, index, used, large)
  local s = A.s
  if kind == "place" and rows[index] then
    A.map_icon(dl, x, y, (large and 12 or 10) * s, index)
    return places[index]
  end
  local r = (large and 8 or 5) * s
  local col = ICONS[kind] or A.C.text
  dl:circle_filled(x, y, r + 2 * s, 0xd0001018)
  if kind == "portal" then
    dl:circle(x, y, r, used and A.alpha(col, 0.5) or col, 2 * s)
    if used then
      dl:poly({ x - r * 0.6, y, x - r * 0.2, y + r * 0.4, x + r * 0.7, y - r * 0.5 }, col, false, 1.5 * s)
      return "Opened portal"
    end
  elseif kind == "up" or kind == "down" then
    local h = kind == "up" and r or -r
    dl:triangle_filled(x, y - h, x + r, y + h, x - r, y + h, col)
  elseif kind == "dungeon" then
    dl:poly({ x - r, y + r, x - r, y, x, y - r, x + r, y, x + r, y + r }, col, false, 2 * s)
  else
    dl:poly_filled({ x, y - r, x + r, y, x, y + r, x - r, y }, col)
  end
  return labels[kind] or kind
end

local function draw_map(dl, map, ready, cx, cy, r, large)
  local s, size = A.s, 2 * r
  local half = large and 0.5 or 0.5 / settings.map_zoom
  local ku, kv = map.kite.u, map.kite.v
  local u0 = math.max(0, math.min(1 - 2 * half, ku - half))
  local v0 = math.max(0, math.min(1 - 2 * half, kv - half))
  local u1, v1 = u0 + 2 * half, v0 + 2 * half
  local town = large and map.kind == "town" and map.top
  if town then
    -- The live view is 160 units square and scrolls vertically across the 140 x 256 map.
    local server = game.place.server + 1
    local dx = r * 140 / 256
    dl:game_image("town/TOWN0" .. server .. ".CCS", "TEX_sr" .. server .. "map1", cx - dx, cy - r, cx + dx, cy + r, nil, 0, 0, 140 / 256, 1)
  elseif large then
    ready = dl:map_image(cx - r, cy - r, cx + r, cy + r)
    if not ready then
      A.text(dl, cx, cy, A.C.dim, "Live map unavailable", 15, "center")
      return
    end
  elseif ready then
    A.circle_strips(cx, cy, r, u0, v0, u1, v1, function(xa, ya, xb, yb, ua, va, ub, vb)
      dl:map_image(xa, ya, xb, yb, nil, ua, va, ub, vb)
    end, 36)
  end
  local function place(u, v)
    if town then return cx + (160 * u - 70) * size / 256, cy - r + (160 * v + town) * size / 256 end
    return cx - r + (u - u0) / (u1 - u0) * size, cy - r + (v - v0) / (v1 - v0) * size
  end
  local function inside(px, py, margin)
    local limit = r - (margin or 0)
    if large then return math.max(math.abs(px - cx), math.abs(py - cy)) <= limit end
    return (px - cx) ^ 2 + (py - cy) ^ 2 <= limit ^ 2
  end
  local mx, my = ui.mouse_pos()
  local hovered = ui.is_window_hovered() and inside(mx, my)
  local tip
  for _, ic in ipairs(map.icons) do
    local px, py = place(ic.u, ic.v)
    local radius = (ic.kind == "place" and 11 or 7) * s
    if inside(px, py, radius) then
      local label = marker(dl, px, py, ic.kind, ic.index, ic.used, large)
      if hovered and math.abs(mx - px) <= radius and math.abs(my - py) <= radius then tip = ic.name or label end
    end
  end
  local function dot(c, col, rad)
    if not c.pos then return end
    local u, v = game.map_to_picture(c.pos.x, c.pos.y)
    if not u then return end
    local px, py = place(u, v)
    if inside(px, py, 3 * s) then
      dl:circle_filled(px, py, rad + 1.5, 0xff001018)
      dl:circle_filled(px, py, rad, col)
      if game.target and game.target.key == c.key then dl:circle(px, py, rad + 4 * s, A.C.cyan, 1.5) end
      if hovered and math.abs(mx - px) < 6 * s and math.abs(my - py) < 6 * s then tip = c.name .. "  Lv " .. c.level end
    end
  end
  for _, e in ipairs(game.enemies) do
    if not e.dead then dot(e, e.drainable and A.C.drain or 0xffff6a5a, 3 * s) end
  end
  for i = 2, #game.party do dot(game.party[i], A.name_color(game.party[i]), 3.5 * s) end
  -- Kite's arrow, as the game draws its own: turned by facing, pointing down at 0 in towns and
  -- up in fields and dungeons (their maps flip the sprite: ctrl 0x40).
  local kx, ky = place(ku, kv)
  local a = map.kite.facing or 0
  local c, sn = math.cos(a), math.sin(a)
  local function pt(dx, dy)
    return kx + (dx * c + dy * sn) * s, ky + (-dx * sn + dy * c) * s
  end
  local point = map.kind == "town" and 1 or -1 -- (1: down)
  local ax, ay = pt(0, 9 * point)
  local bx, by = pt(-7, -7 * point)
  local mx2, my2 = pt(0, -3 * point)
  local ex, ey = pt(7, -7 * point)
  dl:triangle_filled(ax, ay, bx, by, mx2, my2, 0xffffffff)
  dl:triangle_filled(ax, ay, mx2, my2, ex, ey, 0xffb8f0ff)
  dl:poly({ ax, ay, bx, by, mx2, my2, ex, ey }, 0xff002030, true, 1.2)
  return tip
end

function A.map_page()
  local map = game.map
  if not map then ui.text_disabled("Enable the game map to show this area.") return end
  local s, dl = A.s, ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local r = 165 * s
  A.well(dl, x, y, x + 2 * r, y + 2 * r)
  local tip = draw_map(dl, map, true, x + r, y + r, r, true)
  local name, server = A.place_name()
  x = x + 360 * s
  A.text(dl, x, y + 4 * s, A.C.cyan, name, 20)
  A.text(dl, x, y + 31 * s, A.C.dim, server, 14)
  for index, kind in ipairs(legends[map.kind]) do
    local cy = y + (42 + index * 38) * s
    local label = marker(dl, x + 12 * s, cy, kind == "used" and "portal" or kind, index, kind == "used", true)
    A.text(dl, x + 40 * s, cy - 8 * s, A.C.text, label, 16)
  end
  if tip then A.text(dl, x, y + 306 * s, A.C.number, A.fit(tip, 260 * s, 14), 14) end
  ui.dummy(620 * s, 2 * r)
end

on("frame", function()
  local map = settings.minimap and A.in_world() and game.map
  -- Request the live texture. Leave the game's map intact until it arrives.
  local ready = map and ui.draw_list("background"):map_image(0, 0, 1, 1, 0)
  if ready or A.aura_open then
    hud.hide("minimap")
    hud.hide("map_arrow")
    if A.aura_open then return end
  else
    hud.show("minimap")
    hud.show("map_arrow")
    if not (settings.minimap and ui.layout_mode() and A.in_world()) then return end
  end
  if not ui.layout_mode() and (A.open.hub or A.editing_hotbar() or game.dialog or menu.current()) then return end
  local title = "Aero: map"
  local x, y = A.at(0.988, 0.035)
  ui.set_next_window_pos(x, y, "always", 1, 0)
  if A.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }, { panel = false }) then
    local s = A.s
    local size = settings.map_size * s
    local r = size / 2
    local dl = ui.draw_list()
    local x0, y0 = ui.cursor_screen_pos()
    ui.drag_header(26 * s, y0)
    local cx, cy = x0 + r + 4 * s, y0 + 33 * s + r
    local name, server = A.place_name()
    if not map then name, server = "Map", "" end
    local outer = r + 7 * s
    local cap = math.min(outer * 0.94, math.max(outer * 0.56, 78 * s))
    local font = math.min(15, 16 * cap / math.max(1, A.width(name, 15 * s)))
    local bottom = cy - math.sqrt(outer * outer - cap * cap) + 6 * s
    dl:image("tex/map_title.png", cx - cap, y0, cx + cap, bottom)
    A.text(dl, cx, y0 + (13 - font / 2) * s, A.C.text, name, font, "center")
    dl:circle_filled(cx, cy, r, 0xf0061826, 64)
    local tip = map and draw_map(dl, map, ready, cx, cy, r, false)
    local wx, wy = ui.window_pos()
    local hit = r * 1.4
    ui.set_cursor_pos(cx - wx - hit / 2, cy - wy - hit / 2)
    if ui.invisible_button("##map", hit, hit) then A.show_map() end
    if ui.is_item_hovered() and not tip then tip = "Map and legend" end
    dl:image("tex/ring.png", cx - r - 7 * s, cy - r - 7 * s, cx + r + 7 * s, cy + r + 7 * s)
    if map and map.explored and #map.explored > 0 then
      A.text(dl, cx, cy + r - 22 * s, A.C.dim, #map.explored .. " rooms", 11, "center")
    end
    local bs = 22 * s
    for i, d in ipairs({ { "+", 0.3 }, { "-", -0.3 } }) do
      local ang = math.pi * (0.18 + 0.14 * (i - 1))
      local bx, by = cx + math.cos(ang) * (r + 2 * s) - bs / 2, cy + math.sin(ang) * (r + 2 * s) - bs / 2
      ui.set_cursor_pos(bx - wx, by - wy)
      local clicked = A.icon_button("##zoom" .. i, bs, function(d2, ox, oy, rr)
        d2:rect_filled(ox - rr, oy - 1.2 * s, ox + rr, oy + 1.2 * s, 0xffffffff)
        if d[1] == "+" then d2:rect_filled(ox - 1.2 * s, oy - rr, ox + 1.2 * s, oy + rr, 0xffffffff) end
      end)
      if clicked then settings.map_zoom = math.max(1, math.min(4, settings.map_zoom + d[2])) end
      if ui.is_item_hovered() then ui.tooltip(d[1] == "+" and "Zoom in" or "Zoom out") end
    end
    ui.set_cursor_pos(x0 - wx, cy + r + 8 * s - wy)
    local _, ty = ui.cursor_screen_pos()
    A.text(ui.draw_list(), cx, ty, A.C.dim, server ~= "" and server or " ", 12, "center", true)
    ui.dummy(size + 8 * s, 16 * s)
    if tip and A.tip_begin() then
      ui.text(tip)
      A.tip_end()
    end
  end
  A.finish()
end)
