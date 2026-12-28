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
function A.gear(dl, cx, cy, r)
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

function G.help(dl, cx, cy, r)
  dl:circle(cx, cy, r, A.C.text, 1.5 * A.s)
  A.text(dl, cx, cy - r * 0.88, A.C.text, "?", 14, "center", true)
end

function G.keys(dl, cx, cy, r)
  dl:rect(cx - r, cy - r * 0.6, cx + r, cy + r * 0.6, A.C.text, r * 0.24, A.s)
  for index = -1, 1 do dl:circle_filled(cx + index * r * 0.55, cy, r * 0.14, A.C.text) end
end

local function micro(h)
  local s = A.s
  local items = {
    { G.map, "The game's map", function() input.press("map") end },
    { A.gear, "The game's options", function() input.press("option") end },
    { G.meter, "Damage meter: always, or in battle", function() settings.meter_always = not settings.meter_always end, settings.meter_always },
    { G.help, "Core controls", function() settings.core_hints = not settings.core_hints end, settings.core_hints },
    { G.keys, "Context controls", function() settings.context_hints = not settings.context_hints end, settings.context_hints },
    { G.move, "Move windows (Ctrl+F6)",
      function() ui.set_layout_mode(not ui.layout_mode()) end, ui.layout_mode() },
  }
  for i, it in ipairs(items) do
    if A.icon_button("##micro" .. i, h, it[1], it[4]) then it[3]() end
    if ui.is_item_hovered() then ui.tooltip(it[2]) end
    if i < #items then ui.same_line(0, 6 * s) end
  end
end

-- System bar.
on("frame", function()
  if not settings.infobar or not A.in_world() then hud.show("mail_notice") return end
  hud.hide("mail_notice")
  if menu.current() or A.open.hub or A.editing_hotbar() or game.dialog then return end
  fps = fps + (1 / math.max(0.001, ui.delta_time()) - fps) * 0.05
  local title = "Aero: info bar"
  local x, y = A.at(0.014, 0.02)
  ui.set_next_window_pos(x, y, "always", 0, 0)
  if A.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }) then
    local s = A.s
    local h = 24 * s
    local dl = ui.draw_list()
    local cx, cy = ui.cursor_screen_pos()
    local x0 = cx
    local p = game.player
    local name, server = A.place_name()
    local t = ui.time()
    local label = game.new_mail and game.new_mail:gsub(utf8.char(0x3000), " "):gsub(" +$", "") or name ~= "" and name or "The World"
    cx = cx + datum(dl, cx, cy, h, game.new_mail and A.C.good or A.C.cyan, label,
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
    ui.dummy(cx - x0 - 18 * s, h)
    micro(27 * s)
    ui.same_line()
    local left, top = ui.cursor_screen_pos()
    local pad = A.pad() and settings.chords
    local key = pad and { A.pad_hold().left, "start" } or input.hotkey("personal")
    if A.button("##personal", "", 177 * s, 30 * s) then A.open.hub = true end
    G.person(dl, left + 16 * s, top + 15 * s, 8 * s)
    A.text(dl, left + 34 * s, top + 6 * s, A.C.text, "Personal", 15)
    if key ~= "" then A.prompt(dl, left + 111 * s, top + 6 * s, 18 * s, key, pad) end
  end
  A.finish()
end)

A.context["Aero: controls"] = function()
  if ui.menu_item("Hide core controls") then settings.core_hints = false end
end

on("frame", function()
  local x, y = A.at(0.014, 0.02)
  A.below_info = y + (settings.infobar and 84 * A.k("Aero: info bar") or 0)
  if not settings.core_hints or not A.in_world() or menu.current() or A.open.hub or A.editing_hotbar() or game.dialog then return end
  ui.set_next_window_pos(x, A.below_info, "always")
  if A.begin("Aero: controls", { avoid = settings.minimap and "Aero: map", no_title = true, no_saved = true, no_scroll = true, auto_resize = true }) then
    if A.pad() then
      local hold = A.pad_hold()
      local group, trigger = A.held_set()
      if settings.chords and settings.hotbar and trigger then
        local extra
        if trigger == hold.left or trigger == hold.right then
          local left = trigger == hold.left
          extra = not hold.four and (left and hold.right or hold.left)
          A.hints({ { nil, left and hold.enemy or hold.ally, left and "Enemy" or "Party" }, { nil, "start", left and "Live menu" or "Auto-attack" },
            { nil, ui.keyboard_navigation and "select", "Edit bar" } }, true)
        else
          A.hints({ { nil, { "dpad", "square", "triangle", "circle", "cross" }, "Use a slot" } }, true)
        end
        local twice = settings.wxhb and hold.prompts[group + 4]
        if extra or twice then
          A.hints({ { nil, extra, "Extra slots" }, { nil, twice, "Double tap" } }, true)
        end
      else
        A.hints({ { nil, "personal", "Personal" }, { nil, "l3", "Cursor", physical = true }, { nil, { "l3", "triangle" }, "Edit HUD", physical = true } }, true)
        if settings.chords and settings.hotbar then
          A.hints({ { nil, hold.four and hold.triggers or { hold.left, hold.right }, "Hold one for actions" } }, true)
        end
        if input.targeting and not input.pad_held("l2") and not input.pad_held("r2") and game.place and (game.place.kind == "field" or game.place.kind == "dungeon") then
          local pad, bumpers, release = input.targeting()
          if pad or bumpers or release then
            local enemy = pad and { "left", "right" } or bumpers and { "l1", "r1" }
            A.hints({ { nil, enemy, "Enemy" }, { nil, pad and { "up", "down" }, "Heal target" }, { nil, release and "cancel", "Release" } }, true)
          end
        end
      end
    else
      if settings.hotbar then
        A.hints({ { "1 … =", nil, "Bar 1" }, { "Shift", nil, "Bar 2" }, { "Ctrl", nil, "Bar 3" }, { "Alt", nil, "Bar 4" } }, true)
      end
      A.hints({ { input.hotkey("personal"), nil, "Live menu" }, { "Right click", nil, "Menu" }, { "Ctrl+F6", nil, "Edit HUD" } }, true)
    end
    local _, h = ui.window_size()
    A.below_info = A.below_info + h + 6 * A.s
  end
  A.finish()
end)
