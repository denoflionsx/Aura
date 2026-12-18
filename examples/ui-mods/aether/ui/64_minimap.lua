-- The minimap. The game's own minimap picture (ui.map_image: the
-- Vulkan renderer) where there is one, else a drawn map, with Aether's own
-- icons over it from game.map: Kite's arrow, portals, objects, ways up and
-- down, a town's places, a field's dungeon entrances, the rooms explored, and
-- (as chosen) the party. Zoomed round Kite; square or round.
--
-- The game's own minimap is hidden from the Windows page (Game's own HUD).

local E = SUI.edit
local chk, sld, sldi, col, cmb = E.chk, E.sld, E.sldi, E.col, E.cmb

SUI.MAP_SHAPES = { "Square", "Round" }

local function rotate(x, y, a) return x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a) end

-- A small arrow (Kite) at (x, y) turned by angle a (0: pointing up).
local function arrow(dl, x, y, s, a, color)
  local tip_x, tip_y = rotate(0, -s * 1.3, a)
  local l_x, l_y = rotate(-s * 0.8, s, a)
  local r_x, r_y = rotate(s * 0.8, s, a)
  dl:triangle_filled(x + tip_x, y + tip_y, x + l_x, y + l_y, x + r_x, y + r_y, SUI.c(0xff000000))
  local k = 0.72
  dl:triangle_filled(x + tip_x * k, y + tip_y * k, x + l_x * k, y + l_y * k, x + r_x * k, y + r_y * k, SUI.c(color))
end

local ICON_STYLE = {   -- [kind] = { colour, shape }
  portal = { 0xff60c8ff, "diamond" }, object = { 0xffffd060, "square" }, up = { 0xff80ff90, "up" },
  down = { 0xffff9060, "down" }, place = { 0xfff0f0f0, "dot" }, dungeon = { 0xffc080ff, "door" },
}

local function icon(dl, kind, x, y, s, faded)
  local st = ICON_STYLE[kind] or { 0xffffffff, "dot" }
  local c = SUI.c(faded and ((st[1] & 0xffffff) | 0x60000000) or st[1])
  local k = SUI.c(0xff000000)
  if st[2] == "diamond" then
    dl:poly_filled({ x, y - s, x + s, y, x, y + s, x - s, y }, k)
    dl:poly_filled({ x, y - s * 0.7, x + s * 0.7, y, x, y + s * 0.7, x - s * 0.7, y }, c)
  elseif st[2] == "square" then
    dl:rect_filled(x - s * 0.8, y - s * 0.8, x + s * 0.8, y + s * 0.8, k)
    dl:rect_filled(x - s * 0.55, y - s * 0.55, x + s * 0.55, y + s * 0.55, c)
  elseif st[2] == "up" or st[2] == "down" then
    local d = st[2] == "up" and -1 or 1
    dl:triangle_filled(x, y + d * s, x - s, y - d * s * 0.6, x + s, y - d * s * 0.6, k)
    dl:triangle_filled(x, y + d * s * 0.6, x - s * 0.6, y - d * s * 0.35, x + s * 0.6, y - d * s * 0.35, c)
  elseif st[2] == "door" then
    dl:rect_filled(x - s * 0.7, y - s, x + s * 0.7, y + s, k)
    dl:rect_filled(x - s * 0.45, y - s * 0.75, x + s * 0.45, y + s, c)
  else
    dl:circle_filled(x, y, s * 0.75, k, 12)
    dl:circle_filled(x, y, s * 0.5, c, 12)
  end
end

local NAMES = { portal = "Magic portal", object = "Object", up = "Way up", down = "Way down", place = "Place",
                dungeon = "Dungeon entrance" }

function SUI.minimap()
  local f = settings.minimap
  local map = game.map
  if not map and not ui.layout_mode() then return end
  SUI.window("minimap", true, function(sc)
    local size = f.size * math.min(SUI.sx, SUI.sy)
    local dl = ui.draw_list("window")
    local x0, y0 = ui.cursor_screen_pos()
    SUI.hit("##minimap", size, size)
    local hovered = ui.is_item_hovered()
    local clicked = ui.is_item_clicked and ui.is_item_clicked(0)
    local g = settings.global
    local cx, cy, r = x0 + size / 2, y0 + size / 2, size / 2

    if not map then
      dl:rect_filled(x0, y0, x0 + size, y0 + size, SUI.c(g.bar_bg), g.rounding)
      SUI.label(dl, x0 + 8, y0 + 8, "Minimap", g.subtext_color)
      return
    end

    -- The part of the picture shown: zoomed round Kite (or the whole map).
    local zoom = math.max(1, f.zoom)
    local half = 0.5 / zoom
    local ku, kv = map.kite and map.kite.u or 0.5, map.kite and map.kite.v or 0.5
    local u0, v0 = ku - half, kv - half
    if not f.follow then u0, v0 = 0.5 - half, 0.5 - half end
    local function to_screen(u, v) return x0 + (u - u0) / (2 * half) * size, y0 + (v - v0) / (2 * half) * size end
    local function inside(x, y) return x >= x0 and x <= x0 + size and y >= y0 and y <= y0 + size end

    -- The ground: the game's own picture, or a plain backdrop with the rooms explored.
    dl:rect_filled(x0, y0, x0 + size, y0 + size, SUI.c(f.backdrop), f.shape == 2 and 0 or g.rounding)
    local picture = false
    if f.picture and dl.map_image then
      picture = dl:map_image(x0, y0, x0 + size, y0 + size, SUI.c(0xffffffff), u0, v0, u0 + 2 * half, v0 + 2 * half) ~= false
    end
    if not picture and map.explored and game.map_to_picture then
      for _, room in ipairs(map.explored) do
        local u, v = game.map_to_picture(room.x or room[1], room.y or room[2])
        if u then
          local x, y = to_screen(u, v)
          if inside(x, y) then dl:circle_filled(x, y, 6 * sc, SUI.c(f.room_color), 12) end
        end
      end
    end

    -- The game's picture already has everything on it (icons, the party,
    -- Kite's arrow); Aether's own marks are only for the drawn map.
    local near, best = nil, (8 * sc) ^ 2
    local mx, my = ui.mouse_pos()
    for _, ic in ipairs(picture and {} or map.icons or {}) do
      if f.icons[ic.kind] ~= false and ic.u and ic.v then
        local x, y = to_screen(ic.u, ic.v)
        if inside(x, y) then
          icon(dl, ic.kind, x, y, f.icon * sc, ic.used)
          local d2 = (x - mx) ^ 2 + (y - my) ^ 2
          if d2 < best then near, best = ic, d2 end
        end
      end
    end
    -- The party (where the game's map would show them).
    if f.party and not picture and game.map_to_picture then
      for i, m in ipairs(game.party) do
        if i > 1 and m.pos then
          local u, v = game.map_to_picture(m.pos.x, m.pos.y)
          if u then
            local x, y = to_screen(u, v)
            if inside(x, y) then
              dl:circle_filled(x, y, 4 * sc, SUI.c(0xff000000), 12)
              dl:circle_filled(x, y, 3 * sc, SUI.c(SUI.class_color(m)), 12)
            end
          end
        end
      end
    end
    -- Kite: the game's picture has his arrow already; only the drawn map needs one.
    if map.kite and not picture then
      local x, y = to_screen(ku, kv)
      arrow(dl, x, y, 6 * sc, map.kite.facing or 0, f.kite_color)
    end

    -- A round map: cover the corners with the backdrop's frame colour.
    if f.shape == 2 then
      local n = 24
      for corner = 0, 3 do
        local sx, sy = corner % 2 == 0 and -1 or 1, corner < 2 and -1 or 1
        local pts = { cx + sx * r, cy + sy * r }
        for k = 0, n do
          local a = (k / n) * (math.pi / 2)
          pts[#pts + 1] = cx + sx * r * math.cos(a)
          pts[#pts + 1] = cy + sy * r * math.sin(a)
        end
        -- (a fan from the corner: the shape between the square's corner and the circle)
        for k = 3, #pts - 2, 2 do
          dl:triangle_filled(pts[1], pts[2], pts[k], pts[k + 1], pts[k + 2], pts[k + 3], SUI.c(f.frame_color))
        end
      end
      dl:circle(cx, cy, r, SUI.c(g.border_color), 2, 48)
    else
      dl:rect(x0, y0, x0 + size, y0 + size, SUI.c(g.border_color), g.rounding, 1.5)
    end

    -- Zoom: the mouse wheel over the map (ui.mouse_wheel), or the
    -- + and - in its corner, shown while the mouse is over it.
    if hovered and not ui.layout_mode() then
      local wheel = ui.mouse_wheel and ui.mouse_wheel() or 0
      if wheel ~= 0 then f.zoom = math.max(1, math.min(6, f.zoom + wheel * 0.25)) end
      local b = 14 * sc
      local bx, by = x0 + size - b - 4 * sc, y0 + 4 * sc
      for k, sign in ipairs({ 1, -1 }) do
        local yy = by + (k - 1) * (b + 3 * sc)
        local over = mx >= bx and mx <= bx + b and my >= yy and my <= yy + b
        dl:rect_filled(bx, yy, bx + b, yy + b, SUI.c(over and 0xe0404858 or 0xc0202830), 3)
        SUI.label(dl, bx + b * 0.28, yy - 1, sign > 0 and "+" or "-", g.text_color)
        if over and clicked then f.zoom = math.max(1, math.min(6, f.zoom + sign * 0.5)) end
        if over then near = nil end
      end
    end

    if f.label then
      local p = game.place or {}
      local text = map.kind == "dungeon" and ("Floor " .. tostring(p.floor or "?")) or (map.kind or "")
      SUI.label(dl, x0 + 6 * sc, y0 + size - ui.font_size() - 4 * sc, text, g.text_color)
    end
    if hovered and near then
      ui.tooltip((near.kind == "object" and near.name) or NAMES[near.kind] or near.kind)
    end
  end)
end

function SUI.minimap_page(f)
  chk(f, "enabled", "Show the minimap"); ui.same_line(); chk(f, "background", "Background")
  local c, v = ui.checkbox("Hide the game's own minimap", settings.hide.minimap); if c then settings.hide.minimap = v end
  sldi(f, "size", "Size", 80, 480)
  sld(f, "zoom", "Zoom", 1, 6, "%.1fx"); chk(f, "follow", "Centred on Kite")
  cmb(f, "shape", "Shape", SUI.MAP_SHAPES)
  chk(f, "picture", "The game's own map picture (Vulkan renderer)")
  if f.picture and not ui.map_image then
    ui.same_line(); ui.text_disabled("(this runtime has none: a drawn map instead)")
  end
  chk(f, "label", "Floor / place label"); ui.same_line(); chk(f, "party", "Party members")
  sldi(f, "icon", "Icon size", 2, 12)
  ui.text_disabled("Icons:")
  for _, k in ipairs({ "portal", "object", "up", "down", "place", "dungeon" }) do
    ui.same_line(); chk(f.icons, k, NAMES[k])
  end
  col(f, "kite_color", "Kite's arrow"); col(f, "backdrop", "Backdrop"); col(f, "room_color", "Rooms explored")
  if f.shape == 2 then col(f, "frame_color", "Round frame's corners") end
end
