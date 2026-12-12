-- The minimap: the game's own map picture (ui.map_image), square and zoomed round Kite, in a
-- framed panel, with the game's marks (game.map.icons), the party and the enemies placed with
-- game.map_to_picture, Kite's arrow, and the place's name under it. The game's map and its own
-- arrow for Kite (in the picture too) are hidden (hud.hide "minimap", "map_arrow"). The mouse
-- wheel over the map zooms it (ui.mouse_wheel).
-- On an mmo server (game.channels), a line under the place: the town's channel and how many are
-- online; a click on it shows a button for each channel (its players, full ones greyed) and New,
-- which ask the server to move (game.channel_request).
-- With another renderer than Vulkan there's no picture; the marks still show on a dark square.

O.SERVERS = { [0] = "Delta", "Theta", "Lambda", "Sigma", "Omega" }

function O.place_name(p)
  p = p or game.place
  if not p or p.kind == "none" then return "" end
  local server = O.SERVERS[p.server] or "?"
  if p.kind == "town" then return server .. " Server  Root Town" end
  if p.kind == "field" then return server .. " Server  Field" .. (p.level and p.level > 0 and ("  Lv " .. p.level) or "") end
  return server .. " Server  Dungeon  Floor " .. (p.floor + 1)
end

local ICON_COLORS = {
  portal = 0xff38d8e8, object = 0xfff0c850, up = 0xff5ad870, down = 0xffe85040,
  place = 0xffeae6da, dungeon = 0xffe86030,
}

local zoom_hover = nil
local channels_open = false

-- The channel line and, opened, the channel buttons (width w).
local function channel_line(w)
  local ch = game.channels
  if not ch then channels_open = false return end
  local s = O.s
  local label = (ch.channel and ("Channel " .. ch.channel .. "  |  ") or "") .. ch.total .. " online"
  local x, y = ui.cursor_screen_pos()
  local clicked = ch.channel and ui.invisible_button("##channels", w, 15 * s)
  if not ch.channel then ui.dummy(w, 15 * s) end
  local hovered = ch.channel and ui.is_item_hovered()
  O.text(ui.draw_list(), x + w / 2, y, hovered and O.C.text or O.C.dim, label, 11, "center")
  if clicked then channels_open = not channels_open end
  if not ch.channel then channels_open = false end
  if not channels_open then return end
  local bw, bh, gap = 44 * s, 18 * s, 3 * s
  local per_row = math.max(1, math.floor((w + gap) / (bw + gap)))
  local items = {}
  for _, c in ipairs(ch.list) do items[#items + 1] = c end
  items[#items + 1] = { new = true }
  for i, c in ipairs(items) do
    if (i - 1) % per_row ~= 0 then ui.same_line(0, gap) end
    local label = c.new and "New" or tostring(c.channel)
    local bx, by = ui.cursor_screen_pos()
    local hit, hov = O.button("##ch" .. i, label, bw, bh, c.here)
    if c.full and not c.here then ui.draw_list():rect_filled(bx, by, bx + bw, by + bh, 0xa0000000) end
    if hov and ui.begin_tooltip() then
      ui.text(c.new and "A new channel" or ("Channel " .. c.channel .. ": " .. c.players .. " of " .. ch.cap
        .. (c.full and " (full)" or "") .. (c.here and " (you're here)" or "")))
      ui.end_tooltip()
    end
    if hit and not c.here and not c.full then
      game.channel_request(c.new and "new" or c.channel)
      channels_open = false
    end
  end
end

on("frame", function()
  if not settings.minimap then hud.show("minimap") hud.show("map_arrow") return end
  hud.hide("minimap")
  hud.hide("map_arrow")
  if O.hud_aside() and not ui.layout_mode() then return end
  local map = O.in_world() and game.map
  if not map and not (ui.layout_mode() and O.in_world()) then return end
  local title = "Obsidian: map"
  local x, y = O.at(0.985, 0.025)
  ui.set_next_window_pos(x, y, "always", 1, 0)
  if O.begin(title, { no_title = true, no_background = true, auto_resize = true, no_scrollbar = true, no_saved = true }) then
    local s = O.s
    local size = settings.map_size * s
    local dl = ui.draw_list()
    local mx, my = ui.cursor_screen_pos()
    O.panel(dl, mx - 3, my - 3, mx + size + 3, my + size + 3)
    -- The part of the picture to show: 1/zoom of it, round Kite, kept inside the picture.
    local half = 0.5 / settings.map_zoom
    local ku, kv = 0.5, 0.5
    if map then ku, kv = map.kite.u, map.kite.v end
    local u0 = math.max(0, math.min(1 - 2 * half, ku - half))
    local v0 = math.max(0, math.min(1 - 2 * half, kv - half))
    local u1, v1 = u0 + 2 * half, v0 + 2 * half
    local function place(u, v) return mx + (u - u0) / (u1 - u0) * size, my + (v - v0) / (v1 - v0) * size end
    local function inside(px, py) return px >= mx and py >= my and px <= mx + size and py <= my + size end
    dl:rect_filled(mx, my, mx + size, my + size, 0xff0a0d10)
    if map and not dl:map_image(mx, my, mx + size, my + size, nil, u0, v0, u1, v1) then
      O.text(dl, mx + size / 2, my + size / 2 - 8 * s, O.C.faint, "(no map picture with this renderer)", 11, "center")
    end
    -- (no item over the map: the zoom buttons drawn over it later must get the mouse)
    local mouse_x, mouse_y = ui.mouse_pos()
    local hovered = ui.is_window_hovered() and inside(mouse_x, mouse_y)
    local wheel = hovered and ui.mouse_wheel() or 0
    if wheel ~= 0 then settings.map_zoom = math.max(1, math.min(4, settings.map_zoom + wheel * 0.25)) end
    local tip = nil
    if map then
      -- The game's marks.
      for _, ic in ipairs(map.icons) do
        local px, py = place(ic.u, ic.v)
        if inside(px, py) then
          local col = ICON_COLORS[ic.kind] or O.C.text
          local r = 5 * s
          if ic.kind == "portal" then
            dl:circle(px, py, r, ic.used and O.alpha(col, 0.4) or col, 2 * s)
          elseif ic.kind == "up" then
            dl:triangle_filled(px, py - r, px + r, py + r, px - r, py + r, col)
          elseif ic.kind == "down" then
            dl:triangle_filled(px - r, py - r, px + r, py - r, px, py + r, col)
          elseif ic.kind == "object" then
            dl:poly_filled({ px, py - r, px + r, py, px, py + r, px - r, py }, col)
          elseif ic.kind == "dungeon" then
            O.icon(dl, "data_place", px - 8 * s, py - 14 * s, px + 8 * s, py + 2 * s)
          else
            dl:circle_filled(px, py, 6 * s, 0xc0000000)
            O.text(dl, px, py - 6 * s, col, tostring(ic.index or "?"), 10, "center")
          end
          if hovered and math.abs(mouse_x - px) < 8 * s and math.abs(mouse_y - py) < 8 * s then
            tip = ic.name or (ic.kind == "portal" and (ic.used and "Opened portal" or "Portal"))
              or (ic.kind == "up" and "Way up") or (ic.kind == "down" and "Way down")
              or (ic.kind == "dungeon" and "Dungeon entrance") or (ic.kind == "place" and ("Place " .. (ic.index or "")))
          end
        end
      end
      -- The party and the enemies, by their world positions.
      local function dot(c, col, r)
        if not c.pos then return end
        local u, v = game.map_to_picture(c.pos.x, c.pos.y)
        if not u then return end
        local px, py = place(u, v)
        if inside(px, py) then
          dl:circle_filled(px, py, r + 1.5, 0xff000000)
          dl:circle_filled(px, py, r, col)
          if game.target and game.target.key == c.key then dl:circle(px, py, r + 4 * s, settings.accent, 1.5) end
          if hovered and math.abs(mouse_x - px) < 6 * s and math.abs(mouse_y - py) < 6 * s then
            tip = c.name .. "  Lv " .. c.level
          end
        end
      end
      for _, e in ipairs(game.enemies) do
        if not e.dead then dot(e, e.drainable and O.C.drain or O.C.enemy, 3 * s) end
      end
      for i = 2, #game.party do dot(game.party[i], O.name_color(game.party[i]), 3.5 * s) end
      -- Kite's arrow, turned as the game turns its own: by -game.map.kite.facing, and half a
      -- turn more in a town (the game's arrow points down at 0 there, up in fields and dungeons).
      local kx, ky = place(ku, kv)
      local a = map and (-map.kite.facing + (map.kind == "town" and math.pi or 0)) or 0
      local function pt(dx, dy)
        local c, sn = math.cos(a), math.sin(a)
        return kx + (dx * c - dy * sn) * s, ky + (dx * sn + dy * c) * s
      end
      local ax, ay = pt(0, -9)
      local bx, by = pt(6, 6)
      local cx, cy = pt(0, 3)
      local ex, ey = pt(-6, 6)
      dl:triangle_filled(ax, ay, bx, by, cx, cy, settings.accent)
      dl:triangle_filled(ax, ay, cx, cy, ex, ey, O.shade(settings.accent, 0.7, 0xff))
      dl:poly({ ax, ay, bx, by, cx, cy, ex, ey }, 0xff000000, true, 1)
      if map.explored and #map.explored > 0 then
        O.text(dl, mx + 5 * s, my + 4 * s, O.C.dim, #map.explored .. " rooms", 10)
      end
    end
    dl:image("icons/ui_map_frame.png", mx - 3, my - 3, mx + size + 3, my + size + 3, settings.accent)
    -- Zoom buttons, as a minimap's + and -, over the corner.
    local bs = 16 * s
    for i, d in ipairs({ { "+", 0.25 }, { "-", -0.25 } }) do
      local bx, by = mx + size - bs - 4 * s, my + size - (bs + 3 * s) * i - 2 * s
      local wx, wy = ui.window_pos()
      ui.set_cursor_pos(bx - wx, by - wy)
      if O.button("##zoom" .. i, d[1], bs, bs) then
        settings.map_zoom = math.max(1, math.min(4, settings.map_zoom + d[2]))
      end
    end
    local wx, wy = ui.window_pos()
    ui.set_cursor_pos(mx - wx, my + size + 4 * s - wy)
    ui.dummy(0, 0)
    -- The place, under the map.
    local name = map and O.place_name() or "The map"
    local dl2 = ui.draw_list()
    local tx, ty = ui.cursor_screen_pos()
    O.text(dl2, tx + size / 2, ty, settings.accent, name, 13, "center")
    ui.dummy(size, 16 * s)
    if map then channel_line(size) end
    if tip and ui.begin_tooltip() then
      ui.text(tip)
      ui.end_tooltip()
    end
  end
  O.finish()
end)
