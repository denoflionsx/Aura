-- The Chaos Gate, in place of the game's: keyword columns, the gate's STATUS as a card (its gems:
-- which word decides each part of the area), random, starred, story, history and servers. A
-- protected area's hack questions stay the game's.

local G = { page = "keyword", pick = { 1, 1, 1 }, filter = { "", "", "" }, pages = {}, rolled = nil, warping = nil }

local RAIL = {
  { "keyword", "Keyword" }, { "random", "Random" }, { "starred", "Starred" },
  { "story", "Story" }, { "history", "History" }, { "servers", "Servers" },
}

local GEM = { red = 0xffff5a50, green = 0xff60e070, blue = 0xff5a90ff }
local RANK_GEM = { "red", "green", "blue" }

local function key_of(w) return table.concat(w, "|") end

local function starred(w)
  local k = key_of(w)
  for i, f in ipairs(settings.favorites) do if f == k then return i end end
  return nil
end

local function toggle_star(w)
  local i = starred(w)
  if i then table.remove(settings.favorites, i) else table.insert(settings.favorites, 1, key_of(w)) end
end

local function warp(w)
  local ok, why = menu.act("gate", w[1], w[2], w[3])
  if ok then G.warping = table.concat(w, " ") else A.toast("Chaos Gate: " .. why, A.C.bad) end
end

-- The address, large, with the server's letter.
local function address(w, size)
  local s = A.s
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local g = game.gate
  local server = (g.server_name or "?"):sub(1, 1)
  A.text(dl, x, y, A.C.cyan, server, size or 26)
  A.text(dl, x + A.width(server, (size or 26) * s) + 12 * s, y, A.C.text, table.concat(w, "  "), size or 26)
  ui.dummy(1, (size or 26) * 1.3 * s)
end

-- Battle Level, element, warnings, then a row a part of the area with a gem a word affecting it.
local function status_card(w, width)
  local s = A.s
  local st = game.gate_status(w[1], w[2], w[3])
  if not st then return end
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local rows = st.rows or {}
  local rh = 17 * s
  local h = 44 * s + 12 * s + #rows * rh + 6 * s
  A.well(dl, x, y, x + width, y + h)
  if st.pending then
    A.text(dl, x + 10 * s, y + 8 * s, A.C.dim, "Reading the area...", 14, nil, true)
  else
    A.text(dl, x + 10 * s, y + 6 * s, A.C.dim, "Battle Level", 12, nil, true)
    A.text(dl, x + 10 * s, y + 20 * s, A.C.number, tostring(st.battle_level), 18)
    local ex = x + 110 * s
    A.text(dl, ex, y + 6 * s, A.C.dim, "Element", 12, nil, true)
    local n = A.ELEMENTS[st.element]
    if n then A.element_icon(dl, n, ex, y + 21 * s, ex + 18 * s, y + 41 * s) end
    A.text(dl, ex + 22 * s, y + 22 * s, A.C.text, st.element or "?", 15, nil, true)
    local fx = x + 230 * s
    if st.protected then A.text(dl, fx, y + 8 * s, A.C.bad, "Protected: the gate asks its questions", 12, nil, true) end
    if st.story then A.text(dl, fx, y + 24 * s, A.C.drain, "An area of the story", 12, nil, true) end
  end
  local cx = { x + 150 * s, x + 150 * s + (width - 160 * s) / 3, x + 150 * s + 2 * (width - 160 * s) / 3 }
  local ry = y + 44 * s
  for i = 1, 3 do A.text(dl, cx[i], ry - 2 * s, A.C.faint, w[i], 11, nil, true) end
  ry = ry + 12 * s
  local mx, my = ui.mouse_pos()
  local tip
  for _, row in ipairs(rows) do
    A.text(dl, x + 10 * s, ry, A.C.text, row.label, 13, nil, true)
    for i = 1, 3 do
      local gem = row.gems and row.gems[i] or (row.ranks[i] and RANK_GEM[row.ranks[i]])
      local gx, gy = cx[i] + 8 * s, ry + 7 * s
      if gem then
        local col = GEM[gem] or A.C.cyan
        dl:image("tex/bubble.png", gx - 6 * s, gy - 6 * s, gx + 6 * s, gy + 6 * s, col)
        if math.abs(mx - gx) < 8 * s and math.abs(my - gy) < 8 * s then
          tip = row.ranks[i] == 1 and (w[i] .. " decides the " .. row.label:lower()) or (w[i] .. " affects the " .. row.label:lower() .. ", outweighed")
        end
      else
        dl:circle(gx, gy, 3 * s, A.alpha(A.C.faint, 0.6), 1)
      end
    end
    ry = ry + rh
  end
  ui.dummy(width, h)
  if tip and ui.is_window_hovered() and A.tip_begin() then
    ui.text(tip)
    A.tip_end()
  end
end

-- A paged column of words (filtered by the keyboard); sets G.pick[n].
local function column(n, width)
  local s = A.s
  local g = game.gate
  local words = g.words[n] or {}
  local list = {}
  local q = G.filter[n]:lower()
  for i, wd in ipairs(words) do
    if q == "" or wd:lower():find(q, 1, true) then list[#list + 1] = i end
  end
  ui.begin_group()
  if not A.pad() then
    ui.set_next_item_width(width)
    local _, text = ui.input_text("##filter" .. n, G.filter[n], 24, { hint = "Filter" })
    G.filter[n] = text
  end
  local per = A.pad() and 6 or 7
  local pages = math.max(1, math.ceil(#list / per))
  local page = math.min(G.pages[n] or 1, pages)
  local h = (A.pad() and 30 or 24) * s
  for j = (page - 1) * per + 1, math.min(#list, page * per) do
    local i = list[j]
    ui.push_id(n * 1000 + i)
    local clicked, hovered, x, y = A.row("##w", width, h, G.pick[n] == i)
    A.text(ui.draw_list(), x + 10 * s, y + (h - 16 * s) / 2, A.C.text, words[i], 14, nil, true)
    if clicked or (A.pad() and hovered) then G.pick[n] = i end
    ui.pop_id()
  end
  local shown = math.max(0, math.min(#list, page * per) - (page - 1) * per)
  if shown < per then ui.dummy(width, (per - shown) * (h + 5 * s)) end
  ui.push_id(n)
  if A.button("##prev", "<", 30 * s, 22 * s) then G.pages[n] = math.max(1, page - 1) end
  ui.same_line()
  ui.dummy(width - 76 * s, 1)
  ui.same_line()
  if A.button("##next", ">", 30 * s, 22 * s) then G.pages[n] = math.min(pages, page + 1) end
  ui.pop_id()
  G.pages[n] = page
  ui.end_group()
end

local function picked_words()
  local g = game.gate
  local w = {}
  for n = 1, 3 do
    local list = g.words[n] or {}
    G.pick[n] = math.min(G.pick[n], math.max(1, #list))
    w[n] = list[G.pick[n]]
    if not w[n] then return nil end
  end
  return w
end

-- The card, then Warp and Star (extra: buttons before them).
local function card_and_actions(w, width, extra)
  local s = A.s
  local bw = 150 * s
  status_card(w, width - bw - 10 * s)
  ui.same_line(0, 10 * s)
  ui.begin_group()
  if extra then extra(bw) end
  if A.button("##warp", "Warp", bw, 40 * s, { selected = true, size = 17 }) then warp(w) end
  local on = starred(w) ~= nil
  if A.button("##star", on and "Starred" or "Star", bw, 32 * s, { color = on and A.C.number or A.C.text }) then toggle_star(w) end
  if ui.is_item_hovered() then ui.tooltip(on and "Take it off the Starred page" or "Keep these words on the Starred page") end
  ui.end_group()
end

-- Keyword rows that warp (Starred, Story, History).
local function triples(list, width, empty, color, stars)
  local s = A.s
  if #list == 0 then ui.text_disabled(empty) return end
  for i, w in ipairs(list) do
    if i > 12 then ui.text_disabled("+" .. (#list - 12) .. " more") break end
    ui.push_id(i)
    local h = (A.pad() and 34 or 28) * s
    local clicked, hovered, x, y = A.row("##t", width - (stars and 40 * s or 0), h, false)
    A.text(ui.draw_list(), x + 10 * s, y + (h - 16 * s) / 2, color or A.C.text, table.concat(w, "  "), 14, nil, true)
    if clicked then warp(w) end
    if hovered and not A.pad() and A.tip_begin() then
      ui.text("Warp to " .. table.concat(w, " "))
      status_card(w, 420 * A.k())
      A.tip_end()
    end
    if stars then
      ui.same_line(0, 4 * s)
      if A.button("##unstar", "x", 34 * s, h) then toggle_star(w) end
      if ui.is_item_hovered() then ui.tooltip("Unstar") end
    end
    ui.pop_id()
  end
end

local function roll()
  local g = game.gate
  local story = {}
  for _, e in ipairs(g.events or {}) do story[key_of(e)] = true end
  for _ = 1, 30 do
    G.rolled = {}
    for n = 1, 3 do
      local list = g.words[n] or {}
      G.rolled[n] = list[math.random(math.max(1, #list))] or "-"
    end
    if not story[key_of(G.rolled)] then return end
  end
end

local function gate_window()
  local g = game.gate
  local title = "Aero: chaos gate"
  local x, y = A.at(0.5, 0.48)
  local k = A.k(title) -- (a fixed size: the buttons stay put between pages)
  ui.set_next_window_pos(x, y, "always", 0.5, 0.5)
  ui.set_next_window_size(772 * k, 620 * k, "always")
  if A.begin(title, { no_title = true, no_resize = true, no_scrollbar = true, no_saved = true }, { header = "Chaos Gate" }) then
    local s = A.s
    local W = 560 * s
    local dl = ui.draw_list()
    local hx, hy = ui.cursor_screen_pos()
    dl:image("tex/orb.png", hx, hy, hx + 30 * s, hy + 30 * s)
    A.text(dl, hx + 40 * s, hy, A.C.text, (g.server_name or "?") .. " Server", 22)
    ui.dummy(W + 190 * s, 32 * s)
    if G.warping then
      local t = ui.time() * 3
      ui.push_font(settings.font, 18 * s)
      ui.text_colored(A.alpha(A.C.drain, 0.6 + 0.4 * math.sin(t)), "Warping to " .. G.warping .. string.rep(".", 1 + math.floor(t) % 3))
      ui.pop_font()
    else
      ui.begin_group()
      for _, p in ipairs(RAIL) do
        local label = p[2] .. (p[1] == "starred" and #settings.favorites > 0 and ("  " .. #settings.favorites) or "")
        if A.button("##r" .. p[1], label, 170 * s, 34 * s, { selected = G.page == p[1] }) then G.page = p[1] end
      end
      ui.end_group()
      ui.same_line(0, 16 * s)
      ui.begin_group()
      if G.page == "keyword" then
        local w = picked_words()
        if w then address(w) else ui.text_disabled("Kite doesn't know words for every column yet.") end
        local cw = (W - 16 * s) / 3
        for n = 1, 3 do
          column(n, cw)
          if n < 3 then ui.same_line(0, 8 * s) end
        end
        if w then card_and_actions(w, W) end
      elseif G.page == "random" then
        if not G.rolled then roll() end
        ui.text_disabled("Three words Kite knows, drawn at random (never a story area's).")
        address(G.rolled, 30)
        card_and_actions(G.rolled, W, function(bw)
          if A.button("##again", "Draw again", bw, 32 * s) then roll() end
        end)
      elseif G.page == "starred" then
        local list = {}
        for _, f in ipairs(settings.favorites) do
          local w = {}
          for part in f:gmatch("[^|]+") do w[#w + 1] = part end
          if #w == 3 then list[#list + 1] = w end
        end
        triples(list, W, "Star keywords on the Keyword or Random page to keep them here.", A.C.number, true)
      elseif G.page == "story" then
        triples(g.events or {}, W, "No keywords from the story yet.", A.C.drain)
      elseif G.page == "history" then
        triples(g.recent or {}, W, "No warps from this server yet.")
      else
        if #(g.towns or {}) == 0 then ui.text_disabled("No other server's town to go to now.") end
        for _, t in ipairs(g.towns or {}) do
          if A.button("##town" .. t.server, t.name .. " Server  Root Town", 320 * s, 36 * s) then
            local ok, why = menu.act("gate_town", t.server)
            if ok then G.warping = t.name .. " Server" else A.toast("Chaos Gate: " .. why, A.C.bad) end
          end
        end
      end
      ui.end_group()
    end
    A.footer({ { "Click", "cross", "Choose" }, { nil, "dpad", "Move" }, { nil, "cancel", "Close" } }, 110 * s)
    if A.button("##close", "Close", 110 * s, 26 * s) then menu.close() end
  end
  A.finish()
end

local replacing = false

on("frame", function()
  if not A.in_world() then return end
  local m = menu.current()
  local at_gate = m and m.id == "gate"
  local want = settings.gate and not (at_gate and m.page == "hack")
  if want ~= replacing then
    if want then menu.replace("gate") else menu.release("gate") end
    replacing = want
  end
  A.replaced.gate = replacing
  if not at_gate then G.warping = nil; G.rolled = nil end
  if replacing and at_gate and game.gate then gate_window() end
end)

on("load", function() replacing = false end)
