-- The info bar (place, gold, infection, EXP, party, battle) beside the minimap, and the menu
-- buttons under it.

local fps = 60

-- A tooltip of lines (text, or { colour, text }) while the mouse is over x..x+w, y..y+h.
local function tip_over(x, y, w, h, lines)
  local mx, my = ui.mouse_pos()
  if ui.is_window_hovered() and mx >= x and mx <= x + w and my >= y and my <= y + h and A.tip_begin() then
    for _, l in ipairs(lines) do
      if type(l) == "table" then ui.text_colored(l[1], l[2]) else ui.text(l) end
    end
    A.tip_end()
  end
end

-- A dot and a text; returns its width.
local function datum(dl, x, y, h, col, text, tip)
  local s = A.s
  local r = 6 * s
  dl:image("tex/orb.png", x, y + h / 2 - r, x + 2 * r, y + h / 2 + r, col)
  local tx = x + 2 * r + 5 * s
  A.text(dl, tx, y + (h - 16 * s) / 2, col, text, 14, nil, true)
  local w = tx - x + A.width(text, 14 * s)
  tip_over(x, y, w, h, tip)
  return w + 18 * s
end

-- The menu buttons' glyphs.
local G = {}
function G.person(dl, cx, cy, r)
  dl:circle_filled(cx, cy - r * 0.45, r * 0.42, 0xffffffff)
  dl:poly_filled({ cx - r * 0.8, cy + r * 0.9, cx - r * 0.55, cy + r * 0.1, cx + r * 0.55, cy + r * 0.1, cx + r * 0.8, cy + r * 0.9 }, 0xffffffff)
end
function G.map(dl, cx, cy, r)
  dl:poly_filled({ cx, cy - r, cx + r * 0.35, cy, cx, cy + r, cx - r * 0.35, cy }, 0xffffffff)
  dl:circle(cx, cy, r * 0.95, 0xffffffff, 1.3)
end
function G.gear(dl, cx, cy, r)
  for i = 0, 7 do
    local a = i * math.pi / 4
    dl:line(cx + math.cos(a) * r * 0.45, cy + math.sin(a) * r * 0.45, cx + math.cos(a) * r, cy + math.sin(a) * r, 0xffffffff, r * 0.32)
  end
  dl:circle_filled(cx, cy, r * 0.62, 0xffffffff)
  dl:circle_filled(cx, cy, r * 0.28, 0xff1a6a90)
end
function G.meter(dl, cx, cy, r)
  for i, f in ipairs({ 0.5, 1.0, 0.75 }) do
    local x = cx - r + (i - 1) * r * 0.72
    dl:rect_filled(x, cy + r - 2 * r * f, x + r * 0.5, cy + r, 0xffffffff)
  end
end
function G.move(dl, cx, cy, r)
  dl:line(cx - r, cy, cx + r, cy, 0xffffffff, 1.6)
  dl:line(cx, cy - r, cx, cy + r, 0xffffffff, 1.6)
  local a = r * 0.35
  dl:triangle_filled(cx, cy - r - 1, cx - a, cy - r + a, cx + a, cy - r + a, 0xffffffff)
  dl:triangle_filled(cx, cy + r + 1, cx + a, cy + r - a, cx - a, cy + r - a, 0xffffffff)
  dl:triangle_filled(cx - r - 1, cy, cx - r + a, cy + a, cx - r + a, cy - a, 0xffffffff)
  dl:triangle_filled(cx + r + 1, cy, cx + r - a, cy - a, cx + r - a, cy + a, 0xffffffff)
end

local function key_of(action)
  local b = input.button(action)
  return b and ("  (" .. b:upper() .. ")") or ""
end

local function micro(h)
  local s = A.s
  local items = {
    { G.person, "Character" .. (A.replaced.personal and key_of("personal") or ""),
      function()
        local m = menu.current()
        if A.replaced.personal and not (m and m.id == "personal") then input.press("personal") else A.open.hub = not A.open.hub end
      end, A.open.hub },
    { G.map, "The game's map" .. key_of("map"), function() input.press("map") end },
    { G.gear, "The game's options" .. key_of("option"), function() input.press("option") end },
    { G.meter, "Damage meter: always, or in battle", function() settings.meter_always = not settings.meter_always end, settings.meter_always },
    { G.move, "Move windows (Ctrl+F6)",
      function() ui.set_layout_mode(not ui.layout_mode()) end, ui.layout_mode() },
  }
  for i, it in ipairs(items) do
    if A.icon_button("##micro" .. i, h, it[1], it[4]) then it[3]() end
    if ui.is_item_hovered() then ui.tooltip(it[2]) end
    if i < #items then ui.same_line(0, 6 * s) end
  end
end

-- Under the minimap, else top right.
local function micro_window()
  local title = "Aero: menu"
  if A.map_under then
    ui.set_next_window_pos(A.map_under[1], A.map_under[2], "always", 0.5, 0)
  else
    local x, y = A.at(0.988, 0.0)
    ui.set_next_window_pos(x, y + 6 * A.k(title), "always", 1, 0)
  end
  if A.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }) then
    micro(26 * A.s)
  end
  A.finish()
end

on("frame", function()
  if not settings.infobar or not A.in_world() then return end
  fps = fps + (1 / math.max(0.001, ui.delta_time()) - fps) * 0.05
  local title = "Aero: info bar"
  -- (top right: the game's notices are top left)
  local x, y = A.at(0.988, 0.0)
  local k = A.k(title)
  if settings.minimap then x = x - (settings.map_size + 30) * A.k("Aero: map") end
  ui.set_next_window_pos(x, y + 6 * k, "always", 1, 0)
  if A.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }) then
    local s = A.s
    local h = 24 * s
    local dl = ui.draw_list()
    local cx, cy = ui.cursor_screen_pos()
    local x0 = cx
    local p = game.player
    local name, server = A.place_name()
    local t = ui.time()
    cx = cx + datum(dl, cx, cy, h, A.C.cyan, name ~= "" and name or "The World",
      { name, { A.C.dim, server }, { A.C.faint, string.format("Session %d:%02d:%02d, %.0f fps", t // 3600, t // 60 % 60, t // 1 % 60, fps) } })
    if p then
      cx = cx + datum(dl, cx, cy, h, A.C.number, A.short(p.gold or 0) .. " GP", { (p.gold or 0) .. " GP" })
      local lvl = p.infection_level or "safe"
      cx = cx + datum(dl, cx, cy, h, A.C.infection[lvl] or A.C.good, (p.infection or 0) .. "%", { "Infection: " .. lvl })
      if p.exp_next then
        local got = 1000 - p.exp_next
        A.text(dl, cx, cy + (h - 16 * s) / 2, A.C.number, "Lv " .. p.level, 14, nil, true)
        local lx = cx + A.width("Lv " .. p.level, 14 * s) + 6 * s
        A.bar(dl, lx, cy + h / 2 - 3 * s, 70 * s, 6 * s, got / 1000, A.C.exp)
        local tx = lx + 76 * s
        A.text(dl, tx, cy + (h - 16 * s) / 2, A.C.dim, (got // 10) .. "%", 13, nil, true)
        local ew = tx + A.width("100%", 13 * s) - cx
        tip_over(cx, cy, ew, h, { got .. " / 1000 EXP", { A.C.dim, p.exp_next .. " to level " .. (p.level + 1) } })
        cx = cx + ew + 18 * s
      end
    end
    local party = {}
    for _, c in ipairs(game.party) do party[#party + 1] = { A.name_color(c), c.name .. "  Lv " .. c.level } end
    cx = cx + datum(dl, cx, cy, h, A.C.text, #game.party .. "/3", party)
    if game.battle.active then
      cx = cx + datum(dl, cx, cy, h, A.alpha(A.C.bad, 0.6 + 0.4 * math.sin(t * 5)), "Battle", { #game.enemies .. " enemies near" })
    end
    ui.dummy(cx - x0 - 18 * s, h)
  end
  A.finish()
end)

on("frame", function()
  if A.in_world() then micro_window() end
end)
