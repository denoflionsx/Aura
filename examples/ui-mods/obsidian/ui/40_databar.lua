-- The data bar: a strip along the bottom of the picture with data texts (the place, gold,
-- infection, the party, the bags, the battle, the frame rate, the session's time), each with a
-- tooltip, and a micro menu on the right: the mod's windows, and the game's menus by its buttons
-- (input.press with game actions, input.button to name the key), the layout mode toggle, and
-- Restart and Quit (game.restart, game.quit: the game asks the player first).

local fps = 60

local function data_text(dl, x, y, icon, text, color, tip)
  local s = O.s
  local is = 16 * s
  O.icon(dl, icon, x, y + 3 * s, x + is, y + 3 * s + is)
  local tw = ui.text_size(text) * (12 * s) / ui.font_size()
  O.text(dl, x + is + 4 * s, y + 4 * s, color or O.C.text, text, 12)
  local w = is + 4 * s + tw
  local mx, my = ui.mouse_pos()
  if tip and ui.is_window_hovered() and mx >= x and mx <= x + w and my >= y and my <= y + 22 * s then
    if ui.begin_tooltip() then
      for _, l in ipairs(tip) do
        if type(l) == "table" then ui.text_colored(l[1], l[2]) else ui.text(l) end
      end
      ui.end_tooltip()
    end
  end
  return w + 16 * s
end

-- The micro menu's buttons: a label, what it does, and its tooltip.
local function micro_items()
  local function key(action)
    local b = O.press_name(action)
    return b and (" (" .. b .. ")") or ""
  end
  local function hk(id) -- (Obsidian's own hotkeys: input.bind in 90_config.lua)
    local k = input.hotkey(id)
    return k ~= "" and (" (" .. k .. ")") or ""
  end
  local items = {
    { "Character", function() O.open.character = not O.open.character end, O.open.character, "Your character, equipment, skills and party" .. hk("character") },
    { "Quests", function() O.open.quests = not O.open.quests end, O.open.quests, "What the story and the side quests want next" .. hk("quests") },
    { "Bags", function() O.open.bags = not O.open.bags end, O.open.bags, "Your items and key items" .. hk("bags") },
    { "Log", function() O.open.log = not O.open.log end, O.open.log, "The combat log (the damage meter shows itself in battle)" .. hk("log") },
    { "Menu", function() input.press("personal") end, false, "The game's Personal menu" .. key("personal") },
    { "Map", function() input.press("map") end, false, "The game's map" .. key("map") },
    { "Options", function()
        -- Obsidian's own Options window, no game menu needed (menu.act "option" with none open);
        -- with the replacement off, the game's.
        if settings.replace_options then O.open.options = not O.open.options else input.press("option") end
      end, O.open.options, "The game's options" .. key("option") },
    { "Layout", function() ui.set_layout_mode(not ui.layout_mode()) end, ui.layout_mode(), "Move and size Obsidian's windows (Ctrl+F6); the mouse wheel over one scales it" },
    { "Restart", function() game.restart() end, false, "Restart the game from its start (the game asks first)" },
    { "Quit", function() game.quit() end, false, "Quit the game (the game asks first)" },
  }
  if game.place and game.place.kind == "town" then
    table.insert(items, 3, { "Traders", function() O.open.traders = not O.open.traders end, O.open.traders, "Who trades in this town, and what for" .. hk("traders") })
  end
  return items
end

local function micro_width(label)
  return (ui.text_size(label) * 12 / ui.font_size() + 16) * O.s
end

-- The micro menu at the cursor (right-aligned by the caller: all its buttons, Restart and Quit too).
local function micro(items)
  local h = 18 * O.s
  for i, it in ipairs(items) do
    if O.button("##micro" .. i, it[1], micro_width(it[1]), h, it[3]) then it[2]() end
    if ui.is_item_hovered() then ui.tooltip(it[4]) end
    ui.same_line()
  end
  ui.new_line()
end

on("frame", function()
  if not settings.databar or not O.in_world() then return end
  fps = fps + (1 / math.max(0.001, ui.delta_time()) - fps) * 0.05
  local sc = game.screen
  local title = "Obsidian: data bar"
  local k = O.k(title)
  local h = 24 * k
  ui.set_next_window_pos(sc.x, sc.y + sc.h, "always", 0, 1)
  ui.set_next_window_size(sc.w, h)
  if O.begin(title, { no_title = true, no_background = true, no_resize = true, no_scrollbar = true, no_saved = true }, nil, 0) then
    local s = O.s
    local dl = ui.draw_list()
    local x, y = ui.cursor_screen_pos()
    local w = ui.window_size()
    O.panel(dl, x, y, x + w, y + h)
    dl:line(x, y, x + w, y, O.alpha(settings.accent, 0.5), 1)
    dl:image("icons/ui_logo.png", x + 4 * s, y + 2 * s, x + 4 * s + h - 4 * s, y + h - 2 * s)
    local cx = x + h + 6 * s
    local p = game.player
    local place = O.place_name()
    cx = cx + data_text(dl, cx, y, "data_place", place ~= "" and place or "Somewhere", O.C.text,
      { place ~= "" and place or "Somewhere", { O.C.dim, "Area " .. game.place.area .. ", block " .. game.place.block } })
    if p then
      cx = cx + data_text(dl, cx, y, "data_gold", O.short(p.gold or 0) .. " GP", O.C.gold, { (p.gold or 0) .. " GP" })
      local lvl = p.infection_level or "safe"
      cx = cx + data_text(dl, cx, y, "data_infection", (p.infection or 0) .. "%", O.C.infection[lvl],
        { "Infection", { O.C.infection[lvl], "Kite's data: " .. lvl }, { O.C.dim, "Each Data Drain adds to it; 60 warns, 80 is danger" } })
    end
    local party = {}
    for i, c in ipairs(game.party) do party[#party + 1] = { O.name_color(c), c.name .. "  Lv " .. c.level .. "  " .. (c.job_name or "") } end
    cx = cx + data_text(dl, cx, y, "data_party", #game.party .. "/3", O.C.text, #party > 0 and party or { "No party" })
    local n = 0
    for _, it in ipairs(game.items) do n = n + (it.count or 0) end
    cx = cx + data_text(dl, cx, y, "data_bag", tostring(n), O.C.text, { #game.items .. " kinds of items, " .. n .. " in all", { O.C.dim, "Click Bags to open them" } })
    if game.battle.active then
      local a = 0.6 + 0.4 * math.sin(ui.time() * 5)
      cx = cx + data_text(dl, cx, y, "data_battle", "In battle", O.alpha(O.C.bad, a), { "In battle with " .. #game.enemies .. " enemies near" })
    end
    local t = ui.time()
    local session = string.format("%d:%02d:%02d", t // 3600, t // 60 % 60, t // 1 % 60)
    local hh, mm = ui.clock() -- (the computer's clock)
    local now = hh and string.format("%02d:%02d", hh, mm) or session
    cx = cx + data_text(dl, cx, y, "data_clock", string.format("%.0f fps  %s", fps, now), O.C.dim,
      { "Frames a second (shown)", "The time: " .. now, "This session: " .. session, { O.C.dim, "Game frames: " .. game.frames } })
    -- The micro menu, on the right.
    local items = micro_items()
    local gap = 6 * s -- (the theme's item spacing: O.push_theme)
    local mw = 0
    for _, it in ipairs(items) do mw = mw + micro_width(it[1]) + gap end
    local wx, wy = ui.window_pos()
    ui.set_cursor_pos(math.max(cx, x + w - mw) - wx, y + 3 * s - wy)
    micro(items)
  end
  O.finish()
end)
