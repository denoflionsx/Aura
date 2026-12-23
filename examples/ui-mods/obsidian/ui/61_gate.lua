-- The Chaos Gate, in Obsidian's look: stands in for the gate's menu (menu.replace "gate"). Six tabs
-- (Random, New Keyword, Word List, Warp History, Other Servers, Find Areas) over one layout: what to
-- pick from on the left, the gate's STATUS for it on the right (game.gate_status: the Battle Level and
-- element, which word decides each part of the area, its enemies), and the words picked with Warp in
-- the footer. A pick warps nowhere until Warp (menu.act "gate"/"gate_town"); a double click on a line,
-- or OK on it with a pad, does both. Find Areas lists what Kite's words make near a Battle Level
-- (game.gate_find), those the party's elements hit first. The hack questions of a protected area stay
-- the game's (page "hack"). With the replacement off, a panel beside the game's menu with the lines.
-- API: game.gate, game.gate_status, game.gate_find, menu.replace, menu.act("gate"/"gate_town"),
-- menu.close, slider_int, input_text (hint), checkbox.

local TABS = { "New Keyword", "Random", "Find Areas", "Word List", "Warp History", "Other Servers" }
local TOWNS = { [0] = "Mac Anu", "Dun Loireag", "Carmina Gadelica", "Fort Ouph", "Lia Fail" }
local ELEMENTS = { "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" }

local G = nil -- while the gate is open: { tab, pick = { 1, 1, 1 }, filter, rolled, at = tab -> words, find }
local warping = nil

local function warp(w)
  if O.act("Gate", "gate", w[1], w[2], w[3]) then
    warping = (game.gate.server_name or "") .. " " .. table.concat(w, " ")
    O.toast("Warping to " .. table.concat(w, " "), O.C.drain, "data_place")
  end
end

-- ---------------------------------------------------------------- STATUS

-- The STATUS grid for three words, w wide: a row per part of the area, a square per word that affects
-- it, the one that decides it in the accent colour, as the game's gate marks them. st: one already
-- worked out (game.area_info).
function O.status_grid(words, w, st)
  local s = O.s
  st = st or game.gate_status(words[1], words[2], words[3])
  if not st then ui.text_colored(O.C.dim, "Not a place on this server.") return false end
  if st.pending then
    ui.text_colored(O.C.dim, "Reading the area...")
  else
    ui.text_colored(O.C.dim, "Battle level")
    ui.same_line()
    ui.text_colored(settings.accent, tostring(st.battle_level))
    ui.same_line()
    ui.text_colored(O.C.dim, "   Element")
    ui.same_line()
    ui.text_colored(settings.accent, st.element)
  end
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local names = 104 * s
  local each = (w - names) / 3
  for n = 1, 3 do O.text(dl, x + names + (n - 0.5) * each, y + 2 * s, O.C.dim, O.fit(words[n], each - 6 * s, 11), 11, "center") end
  local rh, cell = 20 * s, 11 * s
  local mx, my = ui.mouse_pos()
  local tip
  for i, row in ipairs(st.rows) do
    local ry = y + i * rh
    if i % 2 == 1 then dl:rect_filled(x, ry, x + w, ry + rh, 0x0affffff) end
    O.text(dl, x + 6 * s, ry + 2 * s, O.C.text, row.label, 13)
    for n = 1, 3 do
      local cx, cy = x + names + (n - 0.5) * each - cell / 2, ry + (rh - cell) / 2
      local r = row.ranks[n]
      if r then
        dl:rect_filled(cx, cy, cx + cell, cy + cell, O.alpha(settings.accent, r == 1 and 1 or r == 2 and 0.45 or 0.2))
        dl:rect(cx, cy, cx + cell, cy + cell, 0xff000000)
        if mx >= cx - 4 and mx <= cx + cell + 4 and my >= ry and my < ry + rh then
          tip = words[n] .. (r == 1 and " decides the " or " has a say, outweighed, in the ") .. row.label:lower()
        end
      else
        dl:circle_filled(cx + cell / 2, cy + cell / 2, 1.5 * s, O.C.faint)
      end
    end
  end
  ui.dummy(w, (#st.rows + 1) * rh + 4 * s)
  if tip and ui.is_item_hovered() then ui.tooltip(tip .. "\n(the brightest square decides)") end
  if st.protected then ui.text_colored(O.C.bad, "Protected: the gate asks its hack questions first") end
  -- Its enemies; those an element of the party's hits (Find Areas' ticks, once it's been open) in green.
  local on = G and (G.find and G.find.on or G.party) or {}
  for _, e in ipairs(st.enemies or {}) do
    ui.text_colored(e.weak_to and on[e.weak_to] and O.C.good or O.C.text, e.name)
    ui.same_line()
    ui.text_colored(O.C.dim, "Lv " .. e.level .. (e.element and ("  " .. e.element) or "") .. (e.weak_to and ("   weak to " .. e.weak_to) or ""))
  end
  return true
end

-- ---------------------------------------------------------------- what to pick from

-- A list of areas, { words..., note } or gate_find's; returns the words picked, and whether to go.
local function area_list(id, list, w, h, empty, row)
  local at
  for _, e in ipairs(list) do
    if table.concat(e.words or e, " ") == G.at[id] then at = e break end
  end
  at = at or list[1]
  local go = false
  local picked, by_keys = O.list(id, list, w, h, function(e, _, inner)
    local r = row and row(e) or {}
    r.label = table.concat(e.words or e, "  ")
    r.selected = e == at
    local clicked = O.row("##area", inner, r)
    if clicked and e == at and not O.keys() and ui.time() - (G.clicked or -1) < 0.4 then go = true end
    if clicked then G.clicked = ui.time() end
    return clicked
  end, empty)
  at = picked or at
  if not at then return nil end
  G.at[id] = table.concat(at.words or at, " ")
  return at.words or at, go or by_keys, at
end

-- Three words at random, one of each column, never a story area's (as the game's own Random draws
-- again when they name one).
local function roll(g)
  local story = {}
  for _, e in ipairs(g.events or {}) do story[table.concat(e, "|")] = true end
  for _ = 1, 30 do
    local r = {}
    for col = 1, 3 do
      local list = g.words[col] or {}
      if #list == 0 then return nil end
      r[col] = list[math.random(#list)]
    end
    if not story[table.concat(r, "|")] then return r end
  end
end

local function random_page(g, w)
  local s = O.s
  ui.text_colored(O.C.dim, "Three words Kite knows, drawn at random.")
  G.rolled = G.rolled or roll(g)
  if not G.rolled then ui.text_colored(O.C.dim, "Kite doesn't know enough words yet.") return nil end
  local dl = ui.draw_list()
  for i, word in ipairs(G.rolled) do
    local x, y = ui.cursor_screen_pos()
    dl:rect_filled(x, y, x + w, y + 50 * s, 0x50000000)
    O.text(dl, x + 12 * s, y + 16 * s, O.C.faint, tostring(i), 14)
    O.text(dl, x + w / 2, y + 12 * s, settings.accent, O.fit(word, w - 60 * s, 20), 20, "center")
    ui.dummy(w, 50 * s)
  end
  if O.button("##again", "Draw again", w, 30 * s) then G.rolled = roll(g) end
  return G.rolled
end

-- The words Kite knows, a column each, narrowed by typing; one of each makes the area.
local function word_page(g, w, h)
  local s = O.s
  local each = (w - 16 * s) / 3
  local x, y = ui.cursor_pos()
  local words = {}
  for n = 1, 3 do
    local column = g.words[n] or {}
    ui.set_cursor_pos(x + (n - 1) * (each + 8 * s), y)
    ui.begin_group(each)
    ui.set_next_item_width(each)
    local _, text = ui.input_text("##filter" .. n, G.filter[n], 24, { hint = "Word " .. n })
    if text ~= G.filter[n] then G.filter[n] = text; O.list_top("words" .. n) end
    local list = {}
    for i, word in ipairs(column) do
      if text == "" or word:lower():find(text:lower(), 1, true) then list[#list + 1] = i end
    end
    ui.set_cursor_pos(x + (n - 1) * (each + 8 * s), y + 28 * s)
    if G.next == n then
      local row = 1
      for i, v in ipairs(list) do if v == G.pick[n] then row = i end end
      O.list_top("words" .. n, row)
      G.next = nil
    end
    local picked, by_keys = O.list("words" .. n, list, each, h - 28 * s, function(i, _, inner)
      local clicked, cut = O.row("##word", inner, { label = column[i], selected = G.pick[n] == i })
      if cut then ui.tooltip(column[i]) end
      return clicked
    end, #column == 0 and "None yet." or "Nothing matches.", 27)
    if picked then G.pick[n] = picked end
    if by_keys then -- (OK on a word: the next column's, then Warp)
      if n < 3 then G.next = n + 1 else O.focus_footer() end
    end
    ui.end_group()
    words[n] = column[G.pick[n]]
  end
  return words[1] and words[2] and words[3] and words or nil
end

-- The elements of the party's attack and magic skills (those present).
local function party_elements()
  local on = {}
  for _, c in ipairs(game.party or {}) do
    for _, sk in ipairs(c.skills or {}) do
      if sk.kind == "attack" or sk.kind == "magic" then
        local info = O.skill_info(sk.id)
        if info and info.element then on[info.element] = true end
      end
    end
  end
  return on
end

-- Find Areas: near Kite's level, and first those with the most enemies an Elemental Hit takes
-- (their weak_to is an element ticked), then the nearest Battle Level.
local function find_page(w, h)
  local s = O.s
  local lv = game.player and game.player.level or 1
  local f = G.find
  if not f then f = { lo = math.max(1, lv - 3), hi = math.min(99, lv + 3), on = party_elements() }; G.find = f end
  local half = (w - 8 * s) / 2
  local x, y = ui.cursor_pos()
  local _
  ui.set_next_item_width(half)
  _, f.lo = ui.slider_int("##lo", f.lo, 1, 99, "from level %d")
  ui.same_line(0, 8 * s)
  ui.set_next_item_width(half)
  _, f.hi = ui.slider_int("##hi", f.hi, 1, 99, "to level %d")
  if f.hi < f.lo then f.hi = f.lo end
  local wanted = {}
  local each = (w - 5 * 4 * s) / #ELEMENTS
  for i, e in ipairs(ELEMENTS) do
    if i > 1 then ui.same_line(0, 4 * s) end
    if O.button("##el" .. i, e, each, 24 * s, f.on[e]) then f.on[e] = not f.on[e] or nil end
    if f.on[e] then wanted[#wanted + 1] = e end
  end
  -- asked again only when the range or the elements change (the game keeps the scan)
  local key = f.lo .. "-" .. f.hi .. ":" .. table.concat(wanted, ",")
  if f.key ~= key then
    local r, why = game.gate_find({ min_level = f.lo, max_level = f.hi, elements = #wanted > 0 and wanted or nil })
    if not r then ui.text_colored(O.C.dim, why) return nil end
    if r.pending then
      ui.progress(r.scanned / math.max(1, r.total), w, 18 * s, "Reading the words: " .. r.scanned .. " / " .. r.total, settings.accent, O.C.bg_dark)
      return nil
    end
    for _, a in ipairs(r.results) do
      a.hits = 0
      for _, e in ipairs(a.enemies) do
        if e.weak_to and f.on[e.weak_to] then a.hits = a.hits + 1 end
      end
    end
    table.sort(r.results, function(a, b)
      if a.hits ~= b.hits then return a.hits > b.hits end
      return math.abs(a.battle_level - lv) < math.abs(b.battle_level - lv)
    end)
    f.key, f.results = key, r.results
    O.list_top("find")
  end
  ui.text_colored(O.C.dim, #f.results .. " areas; the enemies the party's elements hit first")
  local _, top = ui.cursor_pos()
  return area_list("find", f.results, w, h - (top - y), "No area of Kite's words is in that range.", function(a)
    return { note = "Lv " .. a.battle_level .. "  " .. a.element .. "  " .. a.hits .. "/" .. #a.enemies,
      note_color = a.hits > 0 and O.C.good or O.C.dim, color = a.story and O.C.drain or nil }
  end)
end

-- ---------------------------------------------------------------- the window

local function gate_menu(g)
  if O.sheet("Chaos Gate", 900, 560) then
    local s = O.s
    if warping then
      local t = ui.time() * 3
      O.font(20)
      ui.text_colored(O.alpha(O.C.drain, 0.6 + 0.4 * math.sin(t)), "Warping to " .. warping .. string.rep(".", 1 + math.floor(t) % 3))
      ui.pop_font()
      O.sheet_end()
      return
    end
    local tab = O.tabs("gate", TABS, G.tab)
    if tab ~= G.tab then
      G.tab = tab
      O.list_top(tab == 3 and "find" or tab == 4 and "story" or "recent")
    end
    local x, y = ui.cursor_pos()
    y = y + 6 * s
    ui.set_cursor_pos(x, y)
    local w, h = O.room()
    local lw = w * 0.58
    local dw = w - lw - 14 * s
    local words, go, entry, town
    ui.begin_group(lw)
    if tab == 1 then words = word_page(g, lw, h)
    elseif tab == 2 then words = random_page(g, lw)
    elseif tab == 3 then words, go = find_page(lw, h)
    elseif tab == 4 then words, go, entry = area_list("story", g.events, lw, h, "No keywords from the story yet.", function() return { color = O.C.drain } end)
    elseif tab == 5 then words, go = area_list("recent", g.recent, lw, h, "No warps from this server yet.")
    else
      local picked, by_keys = O.list("towns", g.towns or {}, lw, h, function(t, _, inner)
        return (O.row("##town", inner, { icon = "data_place", label = TOWNS[t.server] or t.name, note = t.name .. " Server", selected = G.town == t.server }))
      end, "No other server's town to go to now.")
      if picked then G.town = picked.server end
      for _, t in ipairs(g.towns or {}) do if t.server == G.town then town = t end end
      go = by_keys
    end
    ui.end_group()
    if words then
      ui.set_cursor_pos(x + lw + 14 * s, y)
      O.pane("gstatus", dw, h, table.concat(words, " "))
      if entry and entry.note then
        ui.text_colored(settings.accent, entry.note)
        ui.spacing()
      end
      if not O.status_grid(words, (ui.content_region_avail())) then go = false end
      O.pane_end()
    end
    local function depart()
      if town then
        if O.act("Gate", "gate_town", town.server) then warping = town.name .. " Server" end
      elseif words then warp(words) end
    end
    if go and (words or town) then depart() end
    local right = { { "Close", function() menu.close() end } }
    if words or town then table.insert(right, 1, { "Warp", depart, "Go there", true }) end
    O.footer({ { "Game's menu", function() O.original = "gate" end, "The gate's own menu, this once" } }, right)
    -- Where Warp goes, beside it.
    local wx, wy = ui.window_pos()
    local ww, wh = ui.window_size()
    O.text(ui.draw_list(), wx + ww - 210 * s, wy + wh - 31 * s, O.C.drain,
      O.fit((g.server_name or "?") .. ":  " .. (words and table.concat(words, "  ") or town and (TOWNS[town.server] or town.name) or "-"), ww - 350 * s, 15), 15, "right")
  end
  O.sheet_end()
end

-- Beside the game's own gate menu (when the replacement is off): its lines to click.
local function gate_window(g)
  local title = "Chaos Gate"
  local x, y = O.at(0.985, 0.36) -- (right, under the map: the game's gate menu is on the left)
  ui.set_next_window_pos(x, y, "first", 1, 0)
  if O.begin(title, { auto_resize = true, no_collapse = true }) then
    local s = O.s
    local main = menu.current().page == "main" -- (a warp starts from the gate's first page)
    ui.text_colored(settings.accent, (g.server_name or "?") .. " Server")
    if not main then ui.text_disabled("Back on the gate's first page, click a line to warp.") end
    local w = 330 * s
    local function lines(name, list, most, color)
      if #list == 0 then return end
      O.header(name)
      O.list("beside" .. name, list, w, math.min(most, #list) * 26 * s, function(e, _, inner)
        local clicked = O.row("##line", inner, { h = 24 * s, label = table.concat(e, "  "), color = color, dim = not main })
        if clicked and main then warp(e) end
        if ui.is_item_hovered() and ui.begin_tooltip() then
          ui.text("Warp to " .. (g.server_name or "") .. " " .. table.concat(e, " "))
          if e.note then ui.text_colored(settings.accent, e.note) end
          O.status_grid(e, w)
          ui.end_tooltip()
        end
        return false
      end, nil, 26)
    end
    lines("Recent warps", g.recent, 4)
    lines("Keywords from the story", g.events, 7, O.C.drain)
    -- A word from each column, as the window's New Keyword.
    O.header("New keyword")
    local words = {}
    for n = 1, 3 do
      local column = g.words[n] or {}
      G.pick[n] = math.max(1, math.min(G.pick[n], #column))
      if n > 1 then ui.same_line(0, 4 * s) end
      ui.set_next_item_width((w - 8 * s) / 3)
      local _
      _, G.pick[n] = ui.combo("##word" .. n, G.pick[n], #column > 0 and column or { "-" })
      words[n] = column[G.pick[n]]
    end
    local ready = words[1] and words[2] and words[3] and true or false
    if O.button("##warp", "Warp", w, 26 * s, true, "data_place", not (main and ready)) and main and ready then warp(words) end
    if ready and ui.is_item_hovered() and ui.begin_tooltip() then
      O.status_grid(words, w)
      ui.end_tooltip()
    end
  end
  O.finish()
end

local replacing = false

on("frame", function()
  if not O.in_world() then return end
  local m = menu.current()
  local at = m and m.id == "gate"
  -- Ours while the setting's on, but for a protected area's hack questions and what the game says.
  local want = settings.replace_gate and O.original ~= "gate" and not (at and (m.page == "hack" or O.talking()))
  if want ~= replacing then
    if want then menu.replace("gate") else menu.release("gate") end
    replacing = want
  end
  if not at then G, warping = nil, nil return end
  local g = game.gate
  if not g then return end
  if not G or G.server ~= g.server then G = { server = g.server, tab = 1, pick = { 1, 1, 1 }, filter = { "", "", "" }, at = {}, party = party_elements() } end
  if replacing then
    if O.menu_ok("gate") then gate_menu(g) end
  elseif settings.gate and (not settings.replace_gate or O.original == "gate") then gate_window(g) end
end)

on("load", function() replacing = false end)
