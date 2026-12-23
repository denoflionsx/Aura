-- The tutorial, in Obsidian's windows: Orca walks Kite through the Personal menu, the party, the Chaos
-- Gate, a skill and the party chat (game.tutorial), and each lesson is played in the window it is
-- about: the Character window's tabs, its Party and Skills pages, the Chaos Gate's words and STATUS,
-- the chat's orders. The player does each step there, as in the game's own menus: what Orca asks for
-- has a lit frame round it, anything else only says what Orca asked. Orca's words are in the dialog
-- box below, and the window stays up while Orca explains it.
-- Before a menu is open (the Personal button, the chat button, the gate, a treasure) a line over the
-- dialog box names the button: the press is the player's, in the game. With "replace_tutorial" off the
-- game's menus show, and the line says what to choose.
-- API: game.tutorial (step, button, row, label, word), menu.act("tutorial"), menu.replace/release,
-- menu.options (page, type), menu.choose, input.navigate, input.bindings and input.last_device
-- (O.press_name), game.gate, game.gate_status, game.members.

local BUTTONS = { personal = "to open the Personal menu", chat = "to open the party's chat", action = "to open the treasure box", ok = "to open the Chaos Gate" }
local TABS = { "Status", "Equipment", "Skills", "Items", "Party", "Area" }
local GRACE = 12 -- frames between two of the lesson's menus, the window kept up

local L = nil -- the lesson: { page, on (its window is up), opts, t, asked = when something else was picked, word }
local replacing = false

-- ---------------------------------------------------------------- what Orca wants

-- A lit frame that breathes, round the thing to pick.
local function lit(dl, x, y, w, h)
  dl:rect(x, y, x + w, y + h, O.alpha(settings.accent, 0.55 + 0.45 * math.sin(ui.time() * 4)), 0, 2)
end

local function do_step() O.act("Tutorial", "tutorial") end

-- Picked: the step when it's the one (and it's the player's turn), else a word about what is.
local function pick(right)
  if L.t.step == "wait" then return end
  if right then do_step() else L.asked = ui.time() end
end

-- What to do, in the footer; louder for a moment after another choice.
local function footer(what, right)
  O.footer({}, right)
  if not what then return end
  local wx, wy = ui.window_pos()
  local _, wh = ui.window_size()
  local loud = L.asked and ui.time() - L.asked < 1.2
  O.text(ui.draw_list(), wx + 14 * O.s, wy + wh - 31 * O.s, loud and O.C.bad or settings.accent, what, 15)
end

local function turn(what) return L.t.step ~= "wait" and what or nil end

-- ---------------------------------------------------------------- the Character window

-- Its frame with the tab at in front; want: the tab to pick. Returns the page's place and size.
local function character(at, want)
  local s = O.s
  local face = 64 * s
  local x, y = ui.cursor_pos()
  local dl = ui.draw_list()
  local px, py = ui.cursor_screen_pos()
  O.panel(dl, px, py, px + face, py + face)
  local p = O.portrait(game.player)
  if p then dl:game_image(p.file, p.texture, px + 2, py + 2, px + face - 2, py + face - 2, nil, p.u0, p.v0, p.u1, p.v1) end
  x = x + face + 12 * s
  ui.set_cursor_pos(x, y)
  local w = ui.content_region_avail()
  px, py = ui.cursor_screen_pos()
  ui.begin_group(w)
  if want and L.t.step == "choose" and not L.started then L.started = true; if O.keys() then ui.focus_next() end end
  local here = L.at or at -- (L1 and R1 go along them, one at a time, to the one Orca names)
  local tab = O.tabs("lesson", TABS, here, w)
  ui.end_group()
  if tab ~= here and want then
    if L.t.step == "choose" then L.at = tab end
    pick(tab == want)
  end
  if want and L.t.step == "choose" then
    local each = (w - 4 * s * (#TABS - 1)) / #TABS
    lit(dl, px + (want - 1) * (each + 4 * s), py, each, 26 * s)
  end
  ui.set_cursor_pos(x, y + 34 * s)
  local _, h = O.room()
  return x, y + 34 * s, w, h
end

local function sheet(name, w, h) return O.sheet(name, w, h, { top = true }) end

-- The Personal menu: Kite's status, and the tab Orca names.
local function personal(want)
  if sheet("Character", 820, 430) then
    local s = O.s
    local _, _, w = character(1, want)
    local c = game.player
    ui.begin_group(w)
    O.font(20)
    ui.text_colored(O.name_color(c), c.name)
    ui.pop_font()
    ui.text_colored(O.C.dim, (c.job_name or "") .. "  Level " .. c.level)
    ui.spacing()
    ui.text_colored(O.C.dim, "HP")
    ui.same_line(60 * s)
    ui.text(c.hp .. " / " .. c.hp_max)
    ui.text_colored(O.C.dim, "SP")
    ui.same_line(60 * s)
    ui.text(c.sp .. " / " .. c.sp_max)
    ui.end_group()
    footer(turn("Open the " .. TABS[want] .. " tab"))
  end
  O.sheet_end()
end

-- The keys go to a lesson's list as it gets its rows (it's in the window the last lesson was in).
local function start(id, items)
  if not L.started and #items > 0 then L.started = true; O.list_top(id) end
end

-- A list of the lesson's own rows (menu.options), the wanted one lit.
local function rows(id, items, want, w, h, row)
  start(id, items)
  O.list(id, items, w, h, function(it, i, inner)
    local x, y = ui.cursor_screen_pos()
    local r = row and row(it, i) or {}
    r.label = r.label or it.label
    r.dim = i ~= want
    if O.row("##row", inner, r) then pick(i == want) end
    if i == want and L.t.step ~= "wait" then lit(ui.draw_list(), x, y, inner, (O.ROW - 2) * O.s) end
    return false
  end)
end

local function party()
  if sheet("Character", 820, 430) then
    local s = O.s
    local x, y, w, h = character(5)
    local lw = 330 * s
    rows("party", L.opts and L.opts.items or {}, 1, lw, h)
    ui.set_cursor_pos(x + lw + 14 * s, y)
    ui.begin_group(w - lw - 14 * s)
    ui.text_colored(O.C.dim, "The party now")
    for _, c in ipairs(game.party) do
      ui.text_colored(O.name_color(c), c.name)
      ui.same_line()
      ui.text_colored(O.C.dim, (c.job_name or "") .. "  Lv " .. c.level)
    end
    ui.end_group()
    footer(turn('Choose "' .. (L.t.label or "Add") .. '"'))
  end
  O.sheet_end()
end

-- The member addresses Kite has, one picked, and the question: OK or Cancel.
local function party_invite()
  if sheet("Character", 820, 430) then
    local s = O.s
    local x, y, w, h = character(5)
    local lw = 330 * s
    local list = {}
    for _, m in ipairs(game.members or {}) do
      if not m.in_party then list[#list + 1] = { label = m.name, m = m } end
    end
    if #list > 0 then L.member = list[1].m end
    local asking = L.t.step == "choose"
    rows("addresses", list, 1, lw, h, function(it)
      return { icon = it.m.job and ("class_" .. it.m.job) or nil, note = it.m.available and "can come" or nil, selected = true }
    end)
    local m = L.member
    if m then
      ui.set_cursor_pos(x + lw + 14 * s, y)
      ui.begin_group(w - lw - 14 * s)
      O.font(20)
      ui.text(m.name)
      ui.pop_font()
      ui.text_colored(O.C.dim, (m.job_name or "") .. "  Lv " .. m.level)
      ui.end_group()
    end
    local name = m and m.name or "Orca"
    if asking and not L.asking then O.focus_footer() end
    L.asking = asking
    footer(asking and ("Send " .. name .. " a Flash Mail to join?") or turn("Pick " .. name .. " to invite"),
      asking and { { "Cancel", function() pick(false) end }, { "OK", do_step, nil, true } } or nil)
  end
  O.sheet_end()
end

-- ---------------------------------------------------------------- the Chaos Gate

local PLATE = { "A", "B", "C" }

-- The words Kite knows, a column a part; word: the part picked from now (nil: none yet).
local function columns(g, word, x, y, w, h)
  local s = O.s
  local each = (w - 16 * s) / 3
  local dl = ui.draw_list()
  for n = 1, 3 do -- the entry plate: what's picked for each part
    ui.set_cursor_pos(x + (n - 1) * (each + 8 * s), y)
    local px, py = ui.cursor_screen_pos()
    dl:rect_filled(px, py, px + each, py + 26 * s, word == n and O.alpha(settings.accent, 0.16) or 0x50000000)
    O.text(dl, px + 8 * s, py + 5 * s, O.C.dim, PLATE[n], 14)
    O.text(dl, px + 28 * s, py + 5 * s, settings.accent, word and word > n and O.fit(g.words[n][1] or "", each - 34 * s, 14) or "", 14)
  end
  if not word then -- (to see, not to pick yet: the keys stay on the tabs)
    for n = 1, 3 do
      ui.set_cursor_pos(x + (n - 1) * (each + 8 * s), y + 32 * s)
      local px, py = ui.cursor_screen_pos()
      dl:rect_filled(px, py, px + each, py + h - 32 * s, 0x50000000)
      for i = 1, math.min(#(g.words[n] or {}), math.floor((h - 32 * s) / (27 * s))) do
        O.text(dl, px + 8 * s, py + (i - 1) * 27 * s + 5 * s, O.C.dim, O.fit(g.words[n][i], each - 16 * s, 14), 14)
      end
    end
    return
  end
  for n = 1, 3 do -- (left to right: a column drawn after the one the keys go to would take them back)
    ui.set_cursor_pos(x + (n - 1) * (each + 8 * s), y + 32 * s)
    ui.begin_group(each)
    ui.push_id(n)
    O.list("part" .. n, g.words[n] or {}, each, h - 32 * s, function(text, i, inner)
      local px, py = ui.cursor_screen_pos()
      local now = word == n
      if O.row("##word", inner, { label = text, dim = not now or i > 1, selected = word and word > n and i == 1 }) then pick(now and i == 1) end
      if now and i == 1 and L.go then -- (the keys go along to this part's column)
        if O.focused() then L.go = false else ui.default_focus(true) end
      end
      if now and i == 1 and L.t.step == "choose" then lit(ui.draw_list(), px, py, inner, 25 * s) end
      return false
    end, nil, 27)
    ui.pop_id()
    ui.end_group()
  end
end

-- The gate's first page: its tabs are the game's rows there (Word List, New Keyword, ...).
local function gate()
  local g = game.gate
  if sheet("Chaos Gate", 900, 460) then
    local s = O.s
    local names = {}
    for i, it in ipairs(L.opts and L.opts.items or {}) do names[i] = it.label end
    local x, y = ui.cursor_pos()
    local px, py = ui.cursor_screen_pos()
    local w, h = O.room()
    if #names > 0 then
      local here = L.at or 0
      if L.t.step == "choose" and not L.started then L.started = true; if O.keys() then ui.focus_next() end end
      local tab = O.tabs("lesson", names, here, w)
      if tab ~= here then
        if L.t.step == "choose" then L.at = tab end
        pick(tab == L.t.row)
      end
      if L.t.step == "choose" then
        local each = (w - 4 * s * (#names - 1)) / #names
        lit(ui.draw_list(), px + (L.t.row - 1) * (each + 4 * s), py, each, 26 * s)
      end
    end
    columns(g, nil, x, y + 34 * s, w * 0.58, h - 34 * s)
    footer(turn("Open " .. (L.t.label or "New Keyword")))
  end
  O.sheet_end()
end

local function gate_words()
  local g, word = game.gate, L.t.word
  if sheet("Chaos Gate", 900, 460) then
    local s = O.s
    if word ~= L.word then
      L.word, L.ready, L.go = word, nil, O.keys()
    end
    local x, y = ui.cursor_pos()
    local w, h = O.room()
    local lw = w * 0.58
    local dw = w - lw - 14 * s
    columns(g, word, x, y, lw, h)
    local a = { g.words[1][1], g.words[2][1], g.words[3][1] }
    ui.set_cursor_pos(x + lw + 14 * s, y)
    O.pane("lstatus", dw, h, tostring(word == 4))
    if word == 4 then
      ui.text_colored(O.C.dim, "Server")
      ui.same_line()
      ui.text_colored(O.C.drain, g.server_name or "?")
      O.status_grid(a, (ui.content_region_avail()))
    else ui.text_colored(O.C.dim, "The area's STATUS shows here once its three words are picked.") end
    O.pane_end()
    local go = word == 4 and L.t.step == "choose"
    if go and not L.ready then L.ready = true; O.focus_footer() end
    footer(go and ("Warp to " .. table.concat(a, " ")) or word <= 3 and turn('Pick "' .. (a[word] or "") .. '" for part ' .. PLATE[word]) or nil,
      word == 4 and { { "Warp", function() pick(true) end, nil, true } } or nil)
  end
  O.sheet_end()
end

-- ---------------------------------------------------------------- a skill, its target, the chat

local function skill_rows(w, h)
  local kinds = {}
  for _, sk in ipairs(game.player.skills or {}) do kinds[sk.name] = sk end
  local items = L.skills or {}
  rows("skills", items, L.skill, w, h, function(it)
    local sk = kinds[it.label]
    return { icon = sk and O.skill_icon(sk.kind) or nil, note = it.type, selected = L.page == "target" and items[L.skill] == it }
  end)
  return items[L.skill or 0], kinds
end

local function skills()
  if sheet("Character", 820, 430) then
    local s = O.s
    if L.opts then L.skills = L.opts.items end
    if L.t.step == "choose" and L.t.row ~= L.skill then L.skill = L.t.row end
    local x, y, w, h = character(3)
    local lw = 330 * s
    local at, kinds = skill_rows(lw, h)
    local sk = at and kinds[at.label]
    if sk then
      ui.set_cursor_pos(x + lw + 14 * s, y)
      O.pane("lskill", w - lw - 14 * s, h, at.label)
      O.skill_body(sk.id)
      O.pane_end()
    end
    footer(at and turn('Choose "' .. at.label .. '"'))
  end
  O.sheet_end()
end

-- Whom to cast it on: any of the party.
local function target()
  if sheet("Character", 820, 430) then
    local s = O.s
    local _, _, w, h = character(3)
    ui.begin_group(w)
    ui.text_colored(O.C.dim, L.skill and L.skills[L.skill] and ("Cast " .. L.skills[L.skill].label .. " on") or "Cast it on")
    ui.end_group()
    local names = L.opts and L.opts.items or {}
    start("targets", names)
    O.list("targets", names, 330 * s, h - 24 * s, function(it, i, inner)
      local c
      for _, m in ipairs(game.party) do if m.name == it.label then c = m end end
      local x, y = ui.cursor_screen_pos()
      if O.row("##target", inner, { icon = c and c.job and ("class_" .. c.job) or nil, label = it.label, color = c and O.name_color(c) or nil,
        note = c and (c.hp .. " / " .. c.hp_max .. " HP") or nil }) and L.t.step == "press" then
        O.step("Tutorial", menu.choose(i))
      end
      if L.t.step == "press" then lit(ui.draw_list(), x, y, inner, (O.ROW - 2) * s) end
      return false
    end)
    footer(turn("Pick who to cast it on"))
  end
  O.sheet_end()
end

local function chat()
  if sheet("Party chat", 460, 430) then
    local w, h = O.room()
    rows("orders", L.opts and L.opts.items or {}, L.t.step == "choose" and L.t.row or L.lit, w, h, function(it) return { note = it.type } end)
    if L.t.step == "choose" then L.lit = L.t.row end
    footer(turn('Choose "' .. (L.t.label or "") .. '"'))
  end
  O.sheet_end()
end

-- Each lesson's window, and whether it's up from the start or only once its button is pressed.
local LESSONS = {
  personal = { function() personal(5) end, button = true }, personal_skills = { function() personal(3) end, button = true },
  party = { party }, party_invite = { party_invite }, gate = { gate, button = true, needs = function() return game.gate end },
  gate_new_word = { gate_words, needs = function() return game.gate and L.t.word end },
  skills = { skills }, target = { target }, chat = { chat, button = true },
}

-- ---------------------------------------------------------------- the line over the dialog box

local function prompt(text, key)
  local title = "Tutorial##line"
  local x, y = O.at(0.5, 0.66)
  ui.set_next_window_pos(x, y, "always", 0.5, 1)
  if O.begin(title, { auto_resize = true, no_title = true, no_resize = true, no_saved = true, no_inputs = true }, 16, 10) then
    ui.text(text[1])
    if key then
      ui.same_line()
      ui.text_colored(settings.accent, key)
      ui.same_line()
      ui.text(text[2] or "")
    end
  end
  O.finish()
end

-- ---------------------------------------------------------------- each frame

local gone = 0

on("frame", function()
  local t = O.in_world() and settings.tutorial and game.tutorial or nil
  local m = t and menu.current()
  if t and m then
    gone = 0
    if not L or L.page ~= m.page then
      local old = L or {}
      L = { page = m.page, skills = old.skills, skill = old.skill, member = old.member }
    end
    local lesson = LESSONS[L.page]
    if lesson and (not lesson.button or t.step == "choose" or L.pressed and t.step == "wait") then L.on = true end
    if t.step == "press" then L.pressed = true; if lesson and lesson.button then L.on = false end end
    L.t = t
    L.opts = menu.options() or L.opts
  elseif L then
    gone = gone + 1
    if gone > GRACE or not O.in_world() then L = nil else L.t = { step = "wait", word = L.t.word } end
  end
  local lesson = L and LESSONS[L.page]
  local up = lesson and L.on and settings.replace_tutorial and (not lesson.needs or lesson.needs()) and true or false
  -- (Given back while a button is asked for: the press is the game's.)
  if up ~= replacing then
    if up then menu.replace("tutorial") else menu.release("tutorial") end
    replacing = up
  end
  if not L then return end
  if up then
    input.navigate() -- (OK is the window's, for the row the player is on)
    lesson[1]()
  elseif L.t.step == "press" then
    prompt({ "Press", BUTTONS[L.t.button] or "" }, O.press_name(L.t.button) or L.t.button)
  elseif L.t.step == "choose" then
    prompt({ "Choose", "" }, L.t.label or (game.gate and L.t.word and L.t.word <= 3 and game.gate.words[L.t.word][1]) or L.t.word == 4 and "Warp" or ("row " .. L.t.row))
  end
end)

on("load", function() L, replacing = nil, false end)
