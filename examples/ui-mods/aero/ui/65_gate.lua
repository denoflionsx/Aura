-- Only the gate's first page is ours. Warp checks and Gate Hacking stay with the game.
local tabs = { "New Keyword", "Random", "Find Areas", "Word List", "Warp History", "Starred", "Servers" }
local elements = { "Any element", "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" }
local towns = A.TOWNS
local gems = { red = 0xffff5a50, green = 0xff60e070, blue = 0xff5a90ff }
local empty = {
  [3] = "No matching areas. Try another element or level range.",
  [4] = "No story destinations yet.",
  [5] = "No warps from this server yet.",
  [6] = "Star a destination to keep it here.",
}
local G

local function address(words)
  return table.concat(words, "  ")
end

local function open(g)
  local level = game.player and game.player.level or 1
  G = {
    server = g.server, language = game.language, tab = 1, reset = {}, pick = { 1, 1, 1 }, filter = { "", "", "" },
    column = 1, enter = input.last_device() ~= "mouse" and 1 or nil,
    low = math.max(1, level - 3), high = math.min(99, level + 3), element = 1,
    ids = { {}, {}, {} }, names = {}, events = {}, prefix = "@" .. g.server .. ":",
  }
  local ok, cancel = input.button("ok"), input.button("cancel")
  for _, key in ipairs({ "square", "triangle", "cross" }) do
    if key ~= ok and key ~= cancel then G.star_button = key break end
  end
  G.star_held = input.pad_held(G.star_button)
  for n, list in ipairs(g.words) do
    for i, word in ipairs(list) do
      local id = g.word_ids[n][i]
      G.names[id], G.ids[n][word] = word, id
    end
  end
  for _, list in ipairs({ g.events, g.recent }) do
    for _, words in ipairs(list) do
      for n, id in ipairs(words.ids) do G.names[id] = words[n] end
      if list == g.events then G.events[address(words)] = words end
    end
  end
end

-- Keep addresses in the server's word IDs so they survive text changes. Read old saves too.
local function star_key(words)
  local ids = words.ids or { G.ids[1][words[1]], G.ids[2][words[2]], G.ids[3][words[3]] }
  for i = 1, 3 do
    if not ids[i] or ids[i] < 0 then return table.concat(words, "|") end
  end
  return G.prefix .. table.concat(ids, ":")
end

local function favorites()
  local list = {}
  for index, saved in ipairs(settings.favorites) do
    local words = {}
    if saved:sub(1, #G.prefix) == G.prefix then
      for id in saved:sub(#G.prefix + 1):gmatch("%d+") do
        words[#words + 1] = G.names[tonumber(id)]
      end
    elseif saved:sub(1, 1) ~= "@" then
      for word in saved:gmatch("[^|]+") do words[#words + 1] = word end
    end
    if #words == 3 then
      words.star = index
      list[#list + 1] = words
    end
  end
  return list
end

local function shortcut(key)
  if not key or not A.pad() then return end
  return function(dl, x, y, _, bottom)
    A.pad_icon(dl, x, y, bottom - y, key)
  end
end

local function star(words, focused, pressed)
  local key, old = star_key(words), table.concat(words, "|")
  local index = words.star
  if not index then
    for i, saved in ipairs(settings.favorites) do
      if saved == key or saved == old then index = i break end
    end
  end
  local opts = { color = A.C.number, selected = index ~= nil, icon = shortcut(focused and G.star_button) }
  if A.button("##star", index and "Unstar" or "Star", 98 * A.s, 34 * A.s, opts) or pressed then
    if index then table.remove(settings.favorites, index) else table.insert(settings.favorites, 1, key) end
    return true
  end
end

local function random_words(g)
  local a, b, c = table.unpack(g.words)
  local total = #a * #b * #c
  if total == 0 then return end
  local start = math.random(total)
  for offset = 0, math.min(#g.events, total - 1) do
    local i = (start + offset) % total
    local words = { a[i % #a + 1], b[i // #a % #b + 1], c[i // (#a * #b) + 1] }
    if not G.events[address(words)] then return words end
  end
end

local function rows(key, list, x, y, width, height, draw, empty, selected)
  ui.set_cursor_pos(x, y)
  local target = G.enter == key and (selected or 1) or G.reset[key] and 0 or nil
  if G.enter == key then G.enter = nil end
  G.reset[key] = nil
  if #list == 0 then
    ui.text_disabled(empty)
    return
  end
  local stride = (key == "towns" and 45 or 33) * A.s
  local count = math.max(1, math.floor(height / stride))
  if #list > count then G.long = true end
  A.scroll(key, list, width, count, draw, target, stride, G.tab >= 4 and A.controller())
end

local function keywords(g, x, y, width, height)
  local words, s = {}, A.s
  local w = (width - 16 * s) / 3
  local navigate = input.last_device() ~= "mouse"
  local step = ui.section_step and ui.section_step(true) or 0
  if step ~= 0 then G.enter = (G.column - 1 + step) % 3 + 1 end
  for n, column in ipairs(g.words) do
    ui.set_cursor_pos(x, y)
    ui.begin_group(w)
    ui.set_next_item_width(w)
    local changed, value, entered = ui.input_text("##filter" .. n, G.filter[n], 64, { hint = "Filter word " .. n, enter = true })
    if ui.is_item_focused() then G.column = n end
    if changed then G.filter[n], G.reset[n] = value, true end
    if entered then G.enter = n end
    local indices, filter, selected = {}, G.filter[n]:lower()
    for i, word in ipairs(column) do
      if word:lower():find(filter, 1, true) then
        indices[#indices + 1] = i
        if G.pick[n] == i then selected = #indices end
      end
    end
    if not selected and indices[1] then G.pick[n] = indices[1] end
    if G.enter == n and not indices[1] then ui.default_focus(true) end
    rows(n, indices, x, y + 34 * s, w, height - 34 * s, function(i, _, w, h)
      local click, hover, left, upper = A.row("##word", w, h, G.pick[n] == i)
      if click or navigate and ui.is_item_focused() then G.pick[n], G.column = i, n end
      if click and navigate then G.enter = n < 3 and n + 1 or "warp" end
      local text = A.fit(column[i], w - 14 * s, 15)
      A.text(ui.draw_list(), left + 7 * s, upper + (h - 17 * s) / 2, A.C.text, text, 15, nil, true)
      if hover and text ~= column[i] then ui.tooltip(column[i]) end
    end, "No words", selected)
    ui.end_group()
    if indices[1] then words[n] = column[G.pick[n]] end
    x = x + w + 8 * s
  end
  if words[1] and words[2] and words[3] then return words end
end

local function find(width)
  local s = A.s
  local w = (width - 16 * s) / 3
  ui.set_next_item_width(w)
  local changed, low = ui.slider_int("##min", G.low, 1, 99, "From Lv %d")
  if changed then G.low, G.high = low, math.max(low, G.high) end
  ui.same_line(0, 8 * s)
  ui.set_next_item_width(w)
  local _, high = ui.slider_int("##max", G.high, 1, 99, "To Lv %d")
  G.high, G.low = high, math.min(high, G.low)
  ui.same_line(0, 8 * s)
  ui.set_next_item_width(w)
  _, G.element = ui.combo("##element", G.element, elements)
  local key = G.low .. ":" .. G.high .. ":" .. G.element
  if G.search ~= key then
    local result, why = game.gate_find {
      min_level = G.low, max_level = G.high, elements = G.element > 1 and { elements[G.element] } or nil, limit = 501,
    }
    G.reset.areas, G.selected = true, nil
    if not result then ui.text_disabled(why) return end
    if result.pending then
      ui.progress(result.scanned / math.max(1, result.total), width, 22 * s, "Scanning " .. result.scanned .. " / " .. result.total)
      return
    end
    G.search, G.results = key, result.results
    G.more = #G.results > 500
    if G.more then G.results[501] = nil end
  end
  ui.text_disabled(G.more and "First 500 areas. Narrow the level range or choose an element." or
    #G.results .. " areas   /   Element matches area or enemy weakness")
  return G.results
end

local function areas(list, x, y, width, height)
  local s = A.s
  local warp, focused
  local navigate = input.last_device() ~= "mouse"
  G.selected = math.max(1, math.min(#list, G.selected or 1))
  rows("areas", list, x, y, width, height, function(entry, i, w, h)
    local words = entry.words or entry
    local click, hover, left, top = A.row("##area", w, h, G.selected == i)
    if click or navigate and ui.is_item_focused() then
      G.selected, warp, focused = i, click and navigate, A.controller()
    end
    local label = address(words)
    local limit = w - (entry.battle_level and 142 or 27) * s
    local middle = top + (h - 17 * s) / 2
    local dl = ui.draw_list()
    A.text(dl, left + 15 * s, middle, (entry.story or entry.note) and A.C.drain or A.C.text, A.fit(label, limit, 15), 15, nil, true)
    if entry.battle_level then
      local level = (entry.protected and "Hack   " or "") .. "Lv " .. entry.battle_level .. "   " .. entry.element
      A.text(dl, left + w - 8 * s, middle, entry.protected and A.C.bad or A.C.number, level, 13, "right", true)
    end
    if hover and not navigate and words.note then ui.tooltip(words.note) end
  end, empty[G.tab], G.selected)
  local entry = list[G.selected]
  return entry and (entry.words or entry), warp, focused
end

local function status(words, width, height)
  local s, dl = A.s, ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  A.well(dl, x, y, x + width, y + height)
  local function label(px, py, text, color, size, align)
    A.text(dl, x + px, y + py * s, color or A.C.text, text, size or 14, align, true)
  end
  local st = game.gate_status(words[1], words[2], words[3])
  if not st then return "These keywords are unavailable on this server." end
  label(12 * s, 12, "AREA", A.C.cyan, 16)
  if st.pending then
    label(width - 12 * s, 12, "Reading area...", A.C.dim, 14, "right")
  else
    label(98 * s, 12, "Battle Lv " .. st.battle_level, A.C.number, 16)
    local n = A.ELEMENTS[st.element]
    if n then A.element_icon(dl, n, x + width - 108 * s, y + 10 * s, x + width - 88 * s, y + 32 * s) end
    label(width - 12 * s, 12, st.element, A.C.text, 15, "right")
    if st.protected then label(12 * s, 38, "Gate Hacking required", A.C.bad) end
    if st.story then label(width - 12 * s, 38, "Story", A.C.drain, 14, "right") end
    for i, enemy in ipairs(st.enemies) do
      local row = 39 + i * 22
      label(12 * s, row, A.fit(enemy.name, width - 160 * s, 14))
      label(width - 12 * s, row, "Lv " .. enemy.level .. (enemy.weak_to and "   Weak to " .. enemy.weak_to or ""), A.C.number, 13, "right")
    end
  end
  dl:line(x + 10 * s, y + 130 * s, x + width - 10 * s, y + 130 * s, A.C.faint)
  label(12 * s, 138, "KEYWORD INFLUENCE", A.C.cyan, 15)
  local cell = (width - 126 * s) / 3
  for n = 1, 3 do label(120 * s + (n - 0.5) * cell, 165, A.fit(words[n], cell - 4 * s, 13), A.C.dim, 13, "center") end
  local mx, my = ui.mouse_pos()
  local tip
  for i, row in ipairs(st.rows) do
    local top = 174 + i * 20
    label(12 * s, top - 8, row.label)
    for n = 1, 3 do
      local cx, cy = x + 120 * s + (n - 0.5) * cell, y + top * s
      local color = gems[row.gems[n]]
      if color then
        dl:image("tex/bubble.png", cx - 7 * s, cy - 7 * s, cx + 7 * s, cy + 7 * s, color)
        if math.abs(mx - cx) < 8 * s and math.abs(my - cy) < 8 * s then
          tip = words[n] .. (row.ranks[n] == 1 and " decides " or " affects ") .. row.label:lower()
        end
      else
        dl:circle(cx, cy, 3 * s, A.C.faint, 1)
      end
    end
  end
  label(12 * s, 375, "Red decides", gems.red)
  label(width / 2, 375, "Green  2nd", gems.green, 14, "center")
  label(width - 12 * s, 375, "Blue  3rd", gems.blue, 14, "right")
  ui.dummy(width, height)
  if tip then ui.tooltip(tip) end
end

local function switch_tab(tab)
  G.tab, G.reset.areas, G.selected = tab, true, 1
  G.enter = input.last_device() ~= "mouse" and (tab == 1 and G.column or tab == 7 and "towns" or tab >= 3 and "areas") or nil
end

local function content(g)
  local s = A.s
  local held = input.pad_held(G.star_button)
  local pressed = held and not G.star_held or ui.secondary_action and ui.secondary_action()
  G.star_held = held
  local width = ui.content_region_avail()
  local tab_width = (width - (#tabs - 1) * 5 * s) / #tabs
  local step = ui.category_step()
  if step ~= 0 then switch_tab((G.tab - 1 + step) % #tabs + 1) end
  for i, name in ipairs(tabs) do
    if i > 1 then ui.same_line(0, 5 * s) end
    if A.button("##tab" .. i, name, tab_width, 32 * s, { selected = G.tab == i }) and i ~= G.tab then
      switch_tab(i)
    end
    if G.tab == i and (step ~= 0 or G.enter == "tab") then ui.default_focus(true) end
  end
  if G.enter == "tab" then G.enter = nil end
  G.long = false
  local x, y = ui.cursor_pos()
  local _, available = ui.content_region_avail()
  local w, h = width * 0.59, available - 84 * s
  local words, warp, focused, list
  if G.tab == 1 then
    words = keywords(g, x, y, w, h)
  elseif G.tab == 2 then
    if A.button("##reroll", "Draw again", w, 34 * s) or not G.roll then G.roll = random_words(g) end
    words = G.roll
    if words then
      local dl = ui.draw_list()
      for n, word in ipairs(words) do
        local left, top = ui.cursor_screen_pos()
        A.well(dl, left, top, left + w, top + 54 * s)
        A.text(dl, left + 15 * s, top + 18 * s, A.C.dim, "0" .. n, 15)
        A.text(dl, left + w / 2, top + 14 * s, A.C.text, A.fit(word, w - 80 * s, 21), 21, "center")
        ui.dummy(w, 54 * s)
      end
      ui.text_disabled("Random draws exclude story destinations.")
    else
      ui.text_disabled("No random destinations yet.")
    end
  elseif G.tab == 7 then
    ui.text_disabled("Warp to another server's root town")
    local _, top = ui.cursor_pos()
    rows("towns", g.towns, x, top, width, y + h - top, function(town, _, w, h)
      if A.button("##town" .. town.server, town.name .. "    /    " .. towns[town.server], w, h) then A.act("gate_town", town.server) end
    end, "No other server is available.")
  else
    if G.tab == 3 then list = find(w)
    elseif G.tab == 4 then list = g.events
    elseif G.tab == 5 then list = g.recent
    else list = favorites() end
    if list then
      local _, top = ui.cursor_pos()
      words, warp, focused = areas(list, x, top, w, y + h - top)
    end
  end
  local reason
  if words then
    ui.set_cursor_pos(x + w + 12 * s, y)
    reason = status(words, width - w - 12 * s, h)
  elseif G.tab ~= 7 then
    reason = G.tab == 1 and "Match a keyword in each column." or G.tab == 3 and not list and "Finding areas..." or "No destination selected."
  end
  local destination = words and address(words)
  local event = destination and G.events[destination]
  ui.set_cursor_pos(x, y + h + 4 * s)
  if reason then
    ui.text_colored(A.C.dim, reason)
  elseif event and event.note then
    ui.text_colored(A.C.drain, A.fit(event.note, width, 15))
    ui.tooltip(event.note)
  else
    A.hints({
      { "Enter", focused and "dpad" or "ok", focused and "Move" or "Choose" },
      { G.tab == 1 and "A/D", G.tab == 1 and { "left", "right" }, "Column" },
      { G.long and "PgUp/PgDn", G.long and G.tab ~= 1 and { "left", "right" }, "Page" },
      { "Q/E", { "l1", "r1" }, "Category" },
      { words and ui.secondary_action and "F", words and not focused and G.star_button, "Star" },
      { "Esc", not focused and "cancel", "Close" },
    })
  end
  ui.set_cursor_pos(x, y + h + 36 * s)
  local left, top = ui.cursor_screen_pos()
  local title = g.server_name .. "   /   " .. (destination or (G.tab == 7 and towns[g.server] or "Select a destination"))
  A.text(ui.draw_list(), left, top + 6 * s, A.C.cyan, A.fit(title, width - 340 * s, 17), 17)
  ui.set_cursor_pos(x + width - 330 * s, y + h + 36 * s)
  ui.begin_group(0, not focused)
  if G.tab ~= 7 then
    if words and star(words, focused, pressed) and G.tab == 6 then
      G.enter = #list == 1 and "tab" or "areas"
    end
    ui.set_cursor_pos(x + width - 224 * s, y + h + 36 * s)
    if G.enter == "warp" then
      if not reason then ui.focus_next() end
      G.enter = nil
    end
    local opts = { primary = true, disabled = reason ~= nil, size = 16, icon = shortcut(focused and input.button("ok")) }
    if (A.button("##warp", "Warp", 110 * s, 34 * s, opts) or warp) and not reason then A.act("gate", words[1], words[2], words[3]) end
  end
  ui.set_cursor_pos(x + width - 106 * s, y + h + 36 * s)
  if A.button("##close", "Close", 106 * s, 34 * s, { icon = shortcut(focused and input.button("cancel")) }) then menu.close() end
  ui.end_group()
end

A.context["Aero: Chaos Gate"] = function()
  if ui.menu_item("Reset filters") then open(game.gate) end
end

on("frame", function()
  local m = menu.current()
  local g = settings.gate and A.in_world() and m and m.id == "gate" and m.page == "main" and game.gate
  A.menu("gate", not not g)
  if not g then G = nil return end
  if not G or G.server ~= g.server or G.language ~= game.language then open(g) end
  if A.sheet("Chaos Gate", 920, 590) then content(g) end
  A.finish()
end)
