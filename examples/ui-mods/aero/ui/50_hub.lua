-- The character window, in place of the Personal menu: pages of paged lists and a detail pane.
-- Lists page rather than scroll so pad navigation reaches every row (child windows need a press
-- to enter). Opened outside the menu it acts when the game could open the menu now
-- (game.personal_ready), else acting opens the menu first. On a field a server runs, the Personal
-- button opens this window and not the game's menu (menu.claim), which would stop Kite's game while
-- the world goes on; there it acts in battle too, and "Game's menu" opens the game's own after all
-- (menu.open).

local H = {
  page = "skills", member = 1, sel = {}, pages = {}, search = "", filter = 1,
  discard_n = 1, confirm = nil, replacing = false, released = false,
}

local PAGES = {
  { "skills", "Skills" }, { "items", "Items" }, { "equipment", "Equipment" },
  { "status", "Status" }, { "game", "Party & more" },
}

local FILTERS = {
  { "All", function(it) return it.category ~= 15 end },
  { "Recovery", function(it) return it.category == 10 end },
  { "Scrolls", function(it) return it.category == 11 or it.category == 12 end },
  { "Gear", function(it) return it.category <= 9 end },
  { "Other", function(it) return it.category == 13 or it.category == 14 end },
  { "Key", function(it) return it.category == 15 end },
}

local function live()
  local m = menu.current()
  return (m and m.id == "personal") or game.personal_ready
end

local function act(ok, why, what)
  if not ok then A.toast((what or "That") .. ": " .. (why or "refused"), A.C.bad) end
  return ok
end

-- Outside the menu: open it (this click) and act on the next.
local function need_menu()
  if live() then return false end
  if input.press("personal") then A.toast("The menu is open: choose again to act", A.C.dim) end
  return true
end

-- ---------------------------------------------------------------- pieces

local function row_h() return (A.pad() and 36 or 30) * A.s end
local function rows_per_page() return A.pad() and 8 or 10 end

-- A paged list: draw(entry) draws a row and returns whether it's picked; returns the pick.
local function paged(id, list, w, draw)
  local s = A.s
  local per = rows_per_page()
  local pages = math.max(1, math.ceil(#list / per))
  local page = math.min(H.pages[id] or 1, pages)
  H.pages[id] = page
  local chosen
  ui.begin_group()
  for i = (page - 1) * per + 1, math.min(#list, page * per) do
    ui.push_id(i)
    if draw(list[i], i) then chosen = list[i] end
    ui.pop_id()
  end
  local shown = math.max(0, math.min(#list, page * per) - (page - 1) * per) -- (a short page keeps the height)
  if shown < per then ui.dummy(w, (per - shown) * (row_h() + 5 * s)) end
  if pages > 1 then
    if A.button("##prev", "<", 34 * s, 24 * s) then H.pages[id] = math.max(1, page - 1) end
    ui.same_line()
    local dl = ui.draw_list()
    local x, y = ui.cursor_screen_pos()
    A.text(dl, x + (w - 76 * s - 16 * s) / 2, y + 3 * s, A.C.dim, page .. " / " .. pages, 13, "center", true)
    ui.dummy(w - 76 * s - 16 * s, 24 * s)
    ui.same_line()
    if A.button("##next", ">", 34 * s, 24 * s) then H.pages[id] = math.min(pages, page + 1) end
  else
    ui.dummy(w, 24 * s)
  end
  ui.end_group()
  return chosen
end

-- An icon, a name and a note; returns clicked, hovered.
local function list_row(w, selected, icon, name, note, color, note_color)
  local s = A.s
  local h = row_h()
  local clicked, hovered, x, y = A.row("##row", w, h, selected)
  local dl = ui.draw_list()
  local is = h - 8 * s
  icon(dl, x + 6 * s, y + 4 * s, x + 6 * s + is, y + 4 * s + is)
  A.text(dl, x + is + 14 * s, y + (h - 16 * s) / 2, selected and A.C.text or color or A.C.text, name, 14, nil, true)
  if note then A.text(dl, x + w - 10 * s, y + (h - 15 * s) / 2, note_color or A.C.number, note, 13, "right", true) end
  return clicked, hovered
end

-- Clicked, or the pad moved onto it.
local function picked(clicked, hovered) return clicked or (A.pad() and hovered) end

-- The last item's drag: kind, payload, and draw(dl, x, y) for what follows the mouse.
local function drag(kind, payload, draw)
  if ui.begin_drag_source() then
    ui.set_drag_payload(kind, payload)
    local x, y = ui.cursor_screen_pos()
    draw(ui.draw_list(), x, y)
    ui.dummy(36 * A.s, 36 * A.s)
    ui.end_drag_source()
  end
end

-- A skill's targets: the party, or living enemies (the target first).
local function targets(info)
  local list = {}
  if info.target == "party" then
    for _, c in ipairs(game.party) do list[#list + 1] = c end
  else
    for _, e in ipairs(game.enemies) do
      if not e.dead then
        if game.target and game.target.key == e.key then table.insert(list, 1, e) else list[#list + 1] = e end
      end
    end
  end
  return list
end

-- A button a target; returns the key picked.
local function target_buttons(info, w, label)
  local s = A.s
  local list = targets(info)
  if #list == 0 then
    ui.text_colored(A.C.bad, info.target == "party" and "No one to use it on" or "No enemy in reach")
    return nil
  end
  ui.text_disabled(label or "Use on")
  local key
  for i, c in ipairs(list) do
    ui.push_id(c.key)
    local pct = math.floor(c.hp * 100 / math.max(1, c.hp_max) + 0.5)
    if A.button("##t", c.name .. "   " .. pct .. "%", w, 30 * s, { color = A.name_color(c), icon = function(dl, x0, y0, x1, y1)
      if c.job then A.job_icon(dl, c.job, x0, y0, x1, y1) else dl:image("tex/orb.png", x0, y0, x1, y1, 0xffff7060) end
    end }) then key = c.key end
    ui.pop_id()
    if i >= 6 then break end
  end
  return key
end

local function wrap_here(w)
  local cx = ui.cursor_pos()
  ui.push_text_wrap(cx + w)
end

-- ---------------------------------------------------------------- the party strip

local function members()
  local s = A.s
  local r = 22 * s
  H.member = math.min(H.member, math.max(1, #game.party))
  for i, c in ipairs(game.party) do
    ui.push_id(i)
    local x, y = ui.cursor_screen_pos()
    local w = 150 * s
    local clicked, hovered = ui.invisible_button("##m", w, 2 * r + 4 * s), ui.is_item_hovered()
    if clicked or (A.pad() and hovered) then H.member = i; H.sel.equipment = nil end
    local dl = ui.draw_list()
    if i == H.member then
      A.cursor(dl, x, y + 4 * s, x + w, y + 2 * r)
    elseif hovered then
      A.cursor(dl, x, y + 4 * s, x + w, y + 2 * r, 0.45)
    end
    A.portrait(dl, c, x + r + 2 * s, y + r + 2 * s, r)
    A.text(dl, x + 2 * r + 10 * s, y + 6 * s, A.name_color(c), c.name, 14, nil, true)
    A.text(dl, x + 2 * r + 10 * s, y + 24 * s, A.C.number, "Lv " .. c.level, 12, nil, true)
    ui.pop_id()
    if i < #game.party then ui.same_line() end
  end
end

-- ---------------------------------------------------------------- Skills

local function skill_list(c)
  local list = {}
  for _, kind in ipairs(A.SKILL_KINDS) do
    for _, sk in ipairs(c.skills or {}) do if sk.kind == kind then list[#list + 1] = sk end end
  end
  return list
end

local function skills_page(c, lw, dw)
  local s = A.s
  local kite = c.key == game.player.key
  local list = skill_list(c)
  local sel = H.sel.skill
  ui.begin_group()
  local chosen = paged("skills" .. c.key, list, lw, function(sk)
    local dim = kite and live() and not sk.usable
    local clicked, hovered = list_row(lw, sel == sk.id, function(dl, x0, y0, x1, y1) A.skill_icon(dl, sk.kind, x0, y0, x1, y1, dim) end,
      sk.name, (sk.sp_cost or 0) > 0 and (sk.sp_cost .. " SP") or nil, dim and A.C.faint or A.C.text, A.C.sp[1])
    drag("skill", tostring(sk.id), function(dl, x, y) A.skill_icon(dl, sk.kind, x, y, x + 36 * s, y + 36 * s) end)
    return picked(clicked, hovered)
  end)
  if chosen then H.sel.skill = chosen.id end
  if #list == 0 then ui.text_disabled("No skills") end
  ui.end_group()
  ui.same_line(0, 14 * s)
  ui.begin_group()
  local sk
  for _, x in ipairs(list) do if x.id == H.sel.skill then sk = x end end
  if not sk then
    ui.dummy(dw, 1)
    ui.text_disabled("Choose a skill")
  else
    local info = A.skill_info(sk.id) or { name = sk.name, target = "enemy" }
    wrap_here(dw)
    A.skill_body(sk.id, c.sp)
    ui.pop_text_wrap()
    ui.dummy(dw, 6 * s)
    if not kite then
      ui.text_disabled("Only Kite's skills are used from the menu.")
    elseif sk.kind == "data_drain" then
      ui.text_disabled("Data Drain has its own scene: use it from the game's target menu.")
    elseif not live() then
      if A.button("##open", "Open the menu to use it", dw, 32 * s) then need_menu() end
    else
      if not sk.usable then ui.text_colored(A.C.bad, "Can't be used now") end
      local key = target_buttons(info, dw, "Cast on")
      if key then act(menu.act("use_skill", sk.id, key), nil, sk.name) end
    end
  end
  ui.end_group()
end

-- ---------------------------------------------------------------- Items

local function item_list()
  local list = {}
  local f = FILTERS[H.filter][2]
  for _, it in ipairs(game.items) do if f(it) then list[#list + 1] = it end end
  table.sort(list, function(a, b)
    if a.category ~= b.category then return a.category < b.category end
    return a.id < b.id
  end)
  return list
end

local function same(a, b) return a and b and a.category == b.category and a.id == b.id end

local function item_actions(it, dw)
  local s = A.s
  local info = A.item_info(it.category, it.id)
  local kite = game.player
  if it.category == 15 then
    ui.text_disabled("Key items are used where the story needs them.")
    return
  end
  if not live() then
    if A.button("##open", "Open the menu to use it", dw, 32 * s) then need_menu() end
    return
  end
  if it.category <= 9 then
    local fits = it.category > 5 or it.category == kite.job
    if fits then
      if A.button("##equip", "Equip", dw, 32 * s, { selected = true }) then
        act(menu.act("equip", kite.key, it), nil, "Equip")
      end
    else
      ui.text_disabled("Not a weapon Kite can wield.")
    end
  elseif info and info.skill then
    local sk = A.skill_info(info.skill)
    if it.usable == false then ui.text_colored(A.C.bad, "Can't be used now") end
    local key = target_buttons(sk or { target = "party" }, dw)
    if key then act(menu.act("use_item", it, key), nil, it.name) end
  else
    if it.usable == false then ui.text_colored(A.C.bad, "Can't be used now") end
    if A.button("##use", "Use", dw, 32 * s, { selected = true }) then act(menu.act("use_item", it), nil, it.name) end
  end
  -- Discard: a count, then "Sure?".
  ui.dummy(dw, 4 * s)
  ui.text_disabled("Discard")
  H.discard_n = math.max(1, math.min(H.discard_n, it.count or 1))
  if A.button("##less", "-", 34 * s, 28 * s) then H.discard_n = math.max(1, H.discard_n - 1) end
  ui.same_line()
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  A.text(dl, x + 20 * s, y + 5 * s, A.C.number, tostring(H.discard_n), 15, "center")
  ui.dummy(40 * s, 28 * s)
  ui.same_line()
  if A.button("##more", "+", 34 * s, 28 * s) then H.discard_n = math.min(it.count or 1, H.discard_n + 1) end
  ui.same_line()
  local asking = H.confirm and H.confirm.k == it.category .. ":" .. it.id and ui.time() - H.confirm.t < 4
  local bw = dw - 3 * 34 * s - 8 * s * 3 - 6 * s
  if A.button("##discard", asking and "Sure?" or "Discard", bw, 28 * s, { color = asking and A.C.bad or A.C.text }) then
    if asking then
      H.confirm = nil
      act(menu.act("discard", it, H.discard_n), nil, "Discard")
    else
      H.confirm = { k = it.category .. ":" .. it.id, t = ui.time() }
    end
  end
end

local function items_page(lw, dw)
  local s = A.s
  for i, f in ipairs(FILTERS) do
    local w = A.width(f[1], 13 * s) + 22 * s
    if A.button("##f" .. i, f[1], w, 24 * s, { selected = H.filter == i, size = 13 }) then H.filter = i; H.pages.items = 1 end
    if i < #FILTERS then ui.same_line(0, 4 * s) end
  end
  local list = item_list()
  ui.begin_group()
  local chosen = paged("items", list, lw, function(it)
    local dim = live() and it.usable == false and it.category >= 10
    local clicked, hovered = list_row(lw, same(H.sel.item, it), function(dl, x0, y0, x1, y1)
      A.item_icon(dl, it.category, x0, y0, x1, y1, dim and 0xff707070 or nil)
    end, it.name, "x" .. it.count, dim and A.C.faint or A.C.text)
    drag("item", it.category .. ":" .. it.id, function(dl, x, y) A.item_icon(dl, it.category, x, y, x + 36 * s, y + 36 * s) end)
    return picked(clicked, hovered)
  end)
  if chosen then H.sel.item = { category = chosen.category, id = chosen.id } end
  if #list == 0 then ui.text_disabled("Nothing here") end
  ui.end_group()
  ui.same_line(0, 14 * s)
  ui.begin_group()
  local it
  for _, x in ipairs(game.items) do if same(x, H.sel.item) then it = x end end
  if not it then
    ui.dummy(dw, 1)
    ui.text_disabled("Choose an item")
  else
    wrap_here(dw)
    A.item_body(it.category, it.id, it.count)
    ui.pop_text_wrap()
    ui.dummy(dw, 6 * s)
    item_actions(it, dw)
  end
  ui.end_group()
end

-- ---------------------------------------------------------------- Equipment

local CAT_OF_SLOT = { Head = 6, Body = 7, Hand = 8, Leg = 9 }

local function equipment_page(c, lw, dw)
  local s = A.s
  local kite = c.key == game.player.key
  ui.begin_group()
  local chosen = paged("equipment", c.equipment or {}, lw, function(e)
    local h = row_h() + 10 * s
    local clicked, hovered, x, y = A.row("##slot", lw, h, H.sel.equipment == e.slot)
    local dl = ui.draw_list()
    A.well(dl, x + 6 * s, y + 4 * s, x + 6 * s + h - 8 * s, y + h - 4 * s)
    if e.item then A.item_icon(dl, e.item.category, x + 10 * s, y + 8 * s, x + h - 6 * s, y + h - 8 * s) end
    A.text(dl, x + h + 8 * s, y + 4 * s, A.C.dim, e.slot, 11, nil, true)
    A.text(dl, x + h + 8 * s, y + 18 * s, e.item and A.C.text or A.C.faint, e.item and e.item.name or "(nothing)", 14, nil, true)
    if hovered and e.item and not A.pad() then A.item_tooltip(e.item.category, e.item.id, nil, c) end
    return picked(clicked, hovered)
  end)
  if chosen then H.sel.equipment = chosen.slot end
  ui.end_group()
  ui.same_line(0, 14 * s)
  ui.begin_group()
  local slot
  for _, e in ipairs(c.equipment or {}) do if e.slot == H.sel.equipment then slot = e end end
  if not slot then
    ui.dummy(dw, 1)
    ui.text_disabled("Choose a slot to change what " .. c.name .. " wears")
  else
    A.section(slot.slot)
    if slot.item then
      wrap_here(dw)
      A.item_body(slot.item.category, slot.item.id, nil, c)
      ui.pop_text_wrap()
    end
    ui.dummy(dw, 4 * s)
    if not kite then
      ui.text_disabled("Only Kite's own items are known: trade with " .. c.name .. " in the game's menu.")
    else
      local cat = slot.slot == "Weapon" and c.job or CAT_OF_SLOT[slot.slot]
      local wi = slot.item and A.item_info(slot.item.category, slot.item.id)
      local any = false
      A.section("In the bags")
      for _, it in ipairs(game.items) do
        if it.category == cat then
          any = true
          ui.push_id(it.category * 1000 + it.id)
          local info = A.item_info(it.category, it.id)
          local note, col = "", A.C.dim
          local best = nil
          for _, d in ipairs(A.compare(info, wi)) do
            if d[2] ~= 0 and (not best or math.abs(d[2]) > math.abs(best[2])) then best = d end
          end
          if best then note = string.format("%+d %s", best[2], best[1]); col = best[2] > 0 and A.C.good or A.C.bad end
          local need = info and info.level and info.level > c.level
          if need then note, col = "Needs Lv " .. info.level, A.C.bad end
          local clicked = list_row(dw, false, function(dl, x0, y0, x1, y1) A.item_icon(dl, it.category, x0, y0, x1, y1) end,
            it.name, note, need and A.C.faint or A.C.text, col)
          if ui.is_item_hovered() and not A.pad() then A.item_tooltip(it.category, it.id, it.count, c) end
          if clicked and not need_menu() then act(menu.act("equip", c.key, it), nil, "Equip") end
          ui.pop_id()
        end
      end
      if not any then ui.text_disabled("Nothing for this slot in the bags.") end
    end
  end
  ui.end_group()
end

-- ---------------------------------------------------------------- Status

local function status_page(c, w)
  local s = A.s
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local r = 48 * s
  A.portrait(dl, c, x + r + 4 * s, y + r + 4 * s, r)
  local tx = x + 2 * r + 24 * s
  A.text(dl, tx, y + 2 * s, A.name_color(c), c.name, 22)
  A.text(dl, tx, y + 32 * s, A.C.dim, "Level " .. c.level .. "   " .. (c.job_name or ""), 14, nil, true)
  local bw = w - (tx - x) - 10 * s
  for i, b in ipairs({ { "HP", c.hp, c.hp_max, A.C.hp }, { "SP", c.sp or 0, c.sp_max or 0, A.C.sp } }) do
    local by = y + (36 + 20 * i) * s
    A.bar(dl, tx, by, bw, 14 * s, b[2] / math.max(1, b[3]), b[4])
    A.text(dl, tx + 6 * s, by - 1 * s, A.C.text, b[1], 12)
    A.text(dl, tx + bw - 6 * s, by - 1 * s, A.C.number, b[2] .. " / " .. b[3], 13, "right")
  end
  if c.exp_next then
    A.bar(dl, tx, y + 96 * s, bw, 6 * s, (1000 - c.exp_next) / 1000, A.C.exp)
    A.text(dl, tx + bw, y + 104 * s, A.C.dim, c.exp_next .. " EXP to level " .. (c.level + 1), 11, "right", true)
  end
  ui.dummy(w, 2 * r + 24 * s)
  if not c.stats or #c.stats == 0 then
    ui.text_disabled("The game shows the party's stats only.")
    return
  end
  -- Two columns: the battle stats, then the elements.
  local half = math.ceil(#c.stats / 2)
  local cw = (w - 16 * s) / 2
  for i = 1, half do
    for j = 0, 1 do
      local n = i + j * half
      local st = c.stats[n]
      if st then
        local cx, cy = ui.cursor_screen_pos()
        local d2 = ui.draw_list()
        if i % 2 == 1 then d2:rect_filled(cx, cy, cx + cw, cy + 24 * s, 0x14a0e0ff, 4 * s) end
        local icon = A.ELEMENTS[st.name] or (st.name == "Spirit" and 6) or (st.name == "Body" and 7)
        local lx = cx + 8 * s
        if icon then
          A.element_icon(d2, icon, cx + 4 * s, cy + 3 * s, cx + 22 * s, cy + 21 * s)
          lx = cx + 28 * s
        end
        A.text(d2, lx, cy + 4 * s, A.C.dim, st.name, 13, nil, true)
        A.text(d2, cx + cw - 8 * s, cy + 3 * s, st.value < 0 and A.C.bad or A.C.number, tostring(st.value), 14, "right")
        ui.dummy(cw, 24 * s)
      end
      if j == 0 then ui.same_line(0, 16 * s) end
    end
  end
  if c.effects and #c.effects > 0 then
    A.section("Added effects")
    for _, e in ipairs(c.effects) do ui.text_colored(A.C.drain, e.name .. "  " .. e.value) end
  end
end

-- ---------------------------------------------------------------- the game's own pages

local function game_page(w)
  local s = A.s
  if not live() then
    ui.text_disabled("The game's own choices (Party, Key Items, Log Out...) show here while its menu is open.")
    if A.button("##open", "Open the menu", 220 * s, 32 * s) then need_menu() end
    return
  end
  local o = menu.options()
  local m = menu.current()
  A.section(o and o.title ~= "" and o.title or (m.page:gsub("_", " ")))
  if o then
    for i, it in ipairs(o.items) do
      ui.push_id(i)
      local clicked = A.button("##o", it.label, 300 * s, 32 * s, { color = it.enabled and A.C.text or A.C.faint, selected = i == o.selected })
      if clicked and it.enabled then act(menu.choose(i), nil, it.label) end
      ui.pop_id()
    end
  else
    ui.text_disabled("This page of the game's menu has no choices to show.")
  end
  ui.dummy(w, 6 * s)
  if m.page ~= "main" and A.button("##back", "Back", 140 * s, 30 * s) then act(menu.back(), nil, "Back") end
end

-- ---------------------------------------------------------------- search (keyboard)

-- Enter in the search box uses the first result, on its first target.
local function search_results()
  local q = H.search:lower()
  local out = {}
  for _, sk in ipairs(game.player.skills or {}) do
    if sk.name:lower():find(q, 1, true) then out[#out + 1] = { skill = sk } end
  end
  for _, it in ipairs(game.items) do
    if it.name:lower():find(q, 1, true) then out[#out + 1] = { item = it } end
  end
  return out
end

local function use_result(r)
  if need_menu() then return end
  if r.skill then
    local info = A.skill_info(r.skill.id)
    local t = info and targets(info)[1]
    act(menu.act("use_skill", r.skill.id, t and t.key), nil, r.skill.name)
  else
    if r.item.category <= 9 then
      act(menu.act("equip", game.player.key, r.item), nil, "Equip")
    else
      local info = A.item_info(r.item.category, r.item.id)
      local sk = info and info.skill and A.skill_info(info.skill)
      local t = sk and targets(sk)[1]
      act(menu.act("use_item", r.item, t and t.key), nil, r.item.name)
    end
  end
end

local function search_page(list, w)
  local s = A.s
  A.section(#list .. " found")
  for i, r in ipairs(list) do
    if i > 12 then break end
    ui.push_id(i)
    local name = r.skill and r.skill.name or r.item.name
    local note = r.skill and ((r.skill.sp_cost or 0) > 0 and (r.skill.sp_cost .. " SP") or "Skill") or ("x" .. r.item.count)
    local clicked = list_row(w, i == 1, function(dl, x0, y0, x1, y1)
      if r.skill then A.skill_icon(dl, r.skill.kind, x0, y0, x1, y1) else A.item_icon(dl, r.item.category, x0, y0, x1, y1) end
    end, name, note)
    if ui.is_item_hovered() then
      if r.skill then A.skill_tooltip(r.skill.id, game.player.sp) else A.item_tooltip(r.item.category, r.item.id, r.item.count) end
    end
    if clicked then use_result(r) end
    ui.pop_id()
  end
  if #list == 0 then ui.text_disabled("Nothing by that name") end
end

-- ---------------------------------------------------------------- the window

local function page_glyph(id)
  return function(dl, x0, y0, x1, y1)
    local cx, cy, r = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) * 0.36
    if id == "skills" then A.glyph(dl, "magic", cx, cy, r, 0xffffffff)
    elseif id == "items" then A.item_icon(dl, 10, x0, y0, x1, y1)
    elseif id == "equipment" then A.item_icon(dl, 7, x0, y0, x1, y1)
    elseif id == "status" then A.element_icon(dl, 6, x0, y0, x1, y1)
    else A.glyph(dl, "strengthen", cx, cy, r, 0xffffffff) end
  end
end

local function window(replacing)
  local title = "Aero: character"
  local x, y = A.at(0.5, 0.47)
  local k = A.k(title) -- (a fixed size: the buttons stay put between pages)
  ui.set_next_window_pos(x, y, replacing and "always" or "first", 0.5, 0.5)
  ui.set_next_window_size(850 * k, 610 * k, "always")
  if A.begin(title, { no_title = true, no_resize = true, no_scrollbar = true, no_collapse = true, no_saved = true },
      { header = replacing and "Menu" or "Character" }) then
    local s = A.s
    local c = game.party[H.member] or game.player
    members()
    if not A.pad() then
      ui.same_line(0, 20 * s)
      ui.set_next_item_width(220 * s)
      local _, text, entered = ui.input_text("##search", H.search, 40, { hint = "Search skills and items", enter = true })
      H.search = text
      if entered and H.search ~= "" then
        local list = search_results()
        if list[1] then use_result(list[1]) end
      end
    end
    ui.dummy(1, 4 * s)
    ui.begin_group()
    for _, p in ipairs(PAGES) do
      if A.button("##p" .. p[1], p[2], 160 * s, 36 * s, { selected = H.page == p[1], icon = page_glyph(p[1]) }) then
        H.page = p[1]
        H.search = ""
      end
    end
    ui.end_group()
    ui.same_line(0, 14 * s)
    local lw, dw = 300 * s, 300 * s
    ui.begin_group()
    if H.search ~= "" and not A.pad() then
      search_page(search_results(), lw + dw + 14 * s)
    elseif H.page == "skills" then skills_page(c, lw, dw)
    elseif H.page == "items" then items_page(lw, dw)
    elseif H.page == "equipment" then equipment_page(c, lw, dw)
    elseif H.page == "status" then status_page(c, lw + dw)
    else game_page(lw + dw) end
    ui.end_group()
    local hints = {
      { "Click", "cross", A.pad() and "Choose" or "Select" },
      { A.hotbar and "Drag" or nil, nil, "To the action bar" },
      { nil, "dpad", "Move" },
    }
    if replacing then hints[#hints + 1] = { nil, "cancel", "Close" } end
    A.footer(hints, (replacing or game.personal_ready) and 250 * s or 110 * s)
    if replacing then
      if A.button("##release", "Game's menu", 130 * s, 26 * s) then H.released = true end
      if ui.is_item_hovered() then ui.tooltip("Show the game's own menu until it closes") end
      ui.same_line()
      if A.button("##close", "Close", 110 * s, 26 * s) then menu.close() end
    else
      if game.personal_ready then
        -- (the game's own menu, for what this window doesn't do: the key items' readings and the
        -- like; on a server's field the Personal button opens this window, so this is the way)
        if A.button("##gamemenu", "Game's menu", 130 * s, 26 * s) and menu.open("personal") then A.open.hub = false end
        if ui.is_item_hovered() then ui.tooltip("Open the game's own Personal menu") end
        ui.same_line()
      end
      if A.button("##close", "Close", 110 * s, 26 * s) then A.open.hub = false end
    end
  end
  A.finish()
end

on("frame", function()
  if not A.in_world() then return end
  local m = menu.current()
  -- "Game's menu" gives it back until the menu closes.
  if H.released and not (m and m.id == "personal") then H.released = false end
  local want = settings.hub and not H.released
  if want ~= H.replacing then
    if want then menu.replace("personal"); menu.claim("personal") else menu.release("personal"); menu.unclaim("personal") end
    H.replacing = want
  end
  A.replaced.personal = H.replacing
  if H.replacing and m and m.id == "personal" then
    window(true)
  elseif A.open.hub and not (m and m.id == "personal") then
    window(false)
  end
end)

on("load", function() H.replacing = false end)

-- The Personal button on a field a server runs (menu.claim): the window, without the game's menu.
on("menu_claimed", function(id)
  if id == "personal" then A.open.hub = not A.open.hub end
end)
