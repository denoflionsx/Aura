-- The character window, standing in for the game's Personal menu (menu.replace "personal"): the
-- party's status, their equipment (Kite changes his: menu.act "equip"), the skills (menu.act
-- "use_skill"; they drag to the action bar), the items (use, lock, discard; the key items on the
-- game's own Key Items page), the party (game.members, menu.act "party_add"/"party_remove"/
-- "party_disband"; online, the other players: game.players, menu.act "party_invite"/"party_leave"/
-- "party_remove_player"/"trade_request"), the area (game.area_info: the Area Info page's keywords,
-- level, element and STATUS), and Gate Out and Log Out where the game's menu offers them (menu.can),
-- asked first. Equipping, casting and using work with the Personal menu open, or with none when the
-- game could open it (game.personal_ready). On a field a server runs, the Personal button opens this
-- window and not the game's menu (menu.claim, on "menu_claimed"): the game's menu would stop Kite's
-- game while the world goes on, and there the actions work in battle too. "Game's menu" shows the
-- game's own this once (menu.release, or menu.open).

local TABS = { "Status", "Equipment", "Skills", "Items", "Party", "Area" }
local SLOT_CATEGORY = { Head = 6, Body = 7, Hand = 8, Leg = 9 }

-- What each page shows; the window opens where it was left.
local C = { tab = 1, member = 1, slot = "Weapon", kind = 1, skill = nil, items = {}, who = nil }

-- The Personal actions work with the game's Personal menu open, or with no menu open when it could
-- open now.
local function personal_open()
  local m = menu.current()
  return (m and m.id == "personal") or game.personal_ready
end

local function portrait(dl, c, x, y, size)
  O.panel(dl, x, y, x + size, y + size)
  local p = O.portrait(c)
  if p then dl:game_image(p.file, p.texture, x + 2, y + 2, x + size - 2, y + size - 2, nil, p.u0, p.v0, p.u1, p.v1) end
end

-- ---------------------------------------------------------------- status

local function status(c, w)
  local s = O.s
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local face = 92 * s
  portrait(dl, c, x, y, face)
  local tx = x + face + 14 * s
  O.text(dl, tx, y, O.name_color(c), c.name, 22)
  local sub = "Level " .. c.level .. "  " .. (c.job_name or "")
  if c.job then
    O.icon(dl, "class_" .. c.job, tx, y + 28 * s, tx + 18 * s, y + 46 * s)
    O.text(dl, tx + 24 * s, y + 29 * s, O.C.dim, sub, 14)
  else
    O.text(dl, tx, y + 29 * s, O.C.dim, sub, 14)
  end
  local bw = w - (tx - x)
  local function bar(by, h, frac, color, name, text)
    O.bar(dl, tx, y + by * s, bw, h * s, frac, color)
    O.text(dl, tx + 6 * s, y + by * s + (h - 15) / 2 * s, O.C.text, name, 12)
    O.text(dl, tx + bw - 6 * s, y + by * s + (h - 15) / 2 * s, O.C.text, text, 12, "right")
  end
  bar(52, 17, c.hp / math.max(1, c.hp_max), O.C.hp, "HP", c.hp .. " / " .. c.hp_max)
  bar(73, 17, (c.sp or 0) / math.max(1, c.sp_max or 1), O.C.sp, "SP", (c.sp or 0) .. " / " .. (c.sp_max or 0))
  ui.dummy(w, face + 4 * s)
  if c.exp_next then
    local ex, ey = ui.cursor_screen_pos()
    O.bar(dl, ex, ey, w, 15 * s, (1000 - c.exp_next) / 1000, O.C.exp)
    O.text(dl, ex + 6 * s, ey, O.C.text, "EXP", 12)
    O.text(dl, ex + w - 6 * s, ey, O.C.text, c.exp_next .. " to level " .. (c.level + 1), 12, "right")
    ui.dummy(w, 19 * s)
  end
  O.header("Stats")
  if not c.stats or #c.stats == 0 then
    ui.text_disabled("(the game shows the party's stats only)")
    return
  end
  -- Two columns: attack and defence, then the elements.
  local half = math.ceil(#c.stats / 2)
  local cw = (w - 16 * s) / 2
  local sx, sy = ui.cursor_screen_pos()
  local rh = 22 * s
  for i = 1, half do
    for j = 0, 1 do
      local st = c.stats[i + j * half]
      if st then
        local cx, cy = sx + j * (cw + 16 * s), sy + (i - 1) * rh
        if i % 2 == 1 then dl:rect_filled(cx, cy, cx + cw, cy + rh, 0x0affffff) end
        O.text(dl, cx + 8 * s, cy + 3 * s, O.C.dim, st.name, 13)
        O.text(dl, cx + cw - 8 * s, cy + 3 * s, st.value < 0 and O.C.bad or O.C.text, tostring(st.value), 13, "right")
      end
    end
  end
  ui.dummy(w, half * rh + 4 * s)
  if c.effects and #c.effects > 0 then
    O.header("Effects")
    for _, e in ipairs(c.effects) do ui.bullet_text(e.name .. "  " .. e.value) end
  end
end

-- ---------------------------------------------------------------- equipment

local function equipment(c, w, h)
  local s = O.s
  local kite = c.key == game.player.key
  local lw = 270 * s
  local dw = w - lw - 14 * s
  local x, y = ui.cursor_pos()
  local slot
  for _, e in ipairs(c.equipment or {}) do if e.slot == C.slot then slot = e end end
  slot = slot or (c.equipment or {})[1]
  local picked, by_keys = O.list("slots", c.equipment or {}, lw, h, function(e, _, inner)
    return (O.row("##slot", inner, {
      h = 44 * s, icon = e.item and O.item_icon(e.item) or "item_15", label = e.item and e.item.name or "(nothing)",
      sub = e.slot, dim = not e.item, selected = slot and slot.slot == e.slot,
    }))
  end, "Nothing to wear.", 47)
  if picked then slot = picked end
  if not slot then return end
  C.slot = slot.slot
  -- What could go there, the change it would make on each row, over what's worn now.
  ui.set_cursor_pos(x + lw + 14 * s, y)
  ui.begin_group(dw)
  local worn = slot.item and O.item_info(slot.item.category, slot.item.id)
  local list = {}
  if kite then
    local cat = slot.slot == "Weapon" and c.job or SLOT_CATEGORY[slot.slot]
    for _, it in ipairs(O.sorted(game.items)) do if it.category == cat then list[#list + 1] = it end end
  end
  local top = 150 * s
  O.pane("worn", dw, top, c.key .. slot.slot .. (slot.item and slot.item.id or ""))
  -- (with the keys on something in the bags: that, against what's worn)
  local over = C.over
  C.over = nil
  if over and O.keys() then O.item_body(over.category, over.id, over.count, c)
  elseif slot.item then O.item_body(slot.item.category, slot.item.id, nil, c)
  else ui.text_colored(O.C.dim, "Nothing on this slot (" .. slot.slot:lower() .. ").") end
  O.pane_end()
  ui.set_cursor_pos(x + lw + 14 * s, y + top + 6 * s)
  ui.begin_group(dw)
  O.header(kite and "In the bags" or "Changing it")
  ui.end_group()
  ui.set_cursor_pos(x + lw + 14 * s, y + top + 32 * s)
  local ready = personal_open()
  if by_keys and #list > 0 then O.list_top("gear") end
  local put_on = false
  O.list("gear", list, dw, h - top - 32 * s, function(it, _, inner)
    local info = O.item_info(it.category, it.id)
    local best
    for _, d in ipairs(O.compare(info, worn)) do
      if d[2] ~= 0 and (not best or math.abs(d[2]) > math.abs(best[2])) then best = d end
    end
    local heavy = O.too_heavy(info, c)
    local note, color = best and string.format("%+d %s", best[2], best[1]) or "the same", best and (best[2] > 0 and O.C.good or O.C.bad)
    if heavy then note, color = "Too heavy", O.C.bad end
    local clicked = O.row("##gear", inner, { icon = O.item_icon(it), label = it.name, note = note, note_color = color, dim = heavy or not ready })
    if O.focused() then C.over = it elseif ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
    if clicked and not put_on then
      put_on = true
      if heavy then O.toast(heavy, O.C.bad) else O.act("Equip", "equip", c.key, it) end
    end
    return false
  end, not kite and ("Only Kite's own items are known: trade with " .. c.name .. " in the game's menu.")
    or "Nothing for this slot in the bags.")
  ui.end_group()
end

-- ---------------------------------------------------------------- whom to use something on

-- The characters a skill can go to: the party, or the enemies near (the target first).
local function targets(info)
  if info.target == "party" then return game.party end
  local list = {}
  for _, e in ipairs(game.enemies) do
    if not e.dead then table.insert(list, game.target and game.target.key == e.key and 1 or #list + 1, e) end
  end
  return list
end

-- One button each, at the bottom of the details; returns the key of the one clicked.
local ROWS = 4
local function target_rows(info, w, focus)
  local s = O.s
  local list, key = targets(info), nil
  if #list == 0 then ui.text_colored(O.C.dim, "No enemy near.") return nil end
  for i = 1, math.min(#list, ROWS) do
    local c = list[i]
    if i == 1 and focus then ui.focus_next() end
    ui.push_id(c.key)
    if O.row("##target", w, {
      icon = c.job and ("class_" .. c.job) or nil, label = c.name, color = O.name_color(c),
      note = math.floor(c.hp * 100 / math.max(1, c.hp_max) + 0.5) .. "% HP",
    }) then key = c.key end
    ui.pop_id()
  end
  return key
end

local function targets_height(info)
  return (math.max(1, math.min(#targets(info), ROWS)) * (O.ROW + 2) + 26) * O.s
end

-- ---------------------------------------------------------------- skills

local KIND_TABS = { "All" }
for i, k in ipairs(O.SKILL_KINDS) do KIND_TABS[i + 1] = O.SKILL_KIND_NAMES[k] end

local function drag(kind, payload, icon, name)
  if ui.begin_drag_source() then
    ui.set_drag_payload(kind, payload)
    O.icon_item(icon, 36 * O.s)
    ui.text(name)
    ui.end_drag_source()
  end
end

local function skills(c, w, h)
  local s = O.s
  local kite = c.key == game.player.key
  local x, y = ui.cursor_pos()
  local kind = O.tabs("kind", KIND_TABS, C.kind, w)
  if kind ~= C.kind then C.kind = kind; C.skill = nil; O.list_top("skills") end
  local list = {}
  for _, k in ipairs(O.SKILL_KINDS) do
    for _, sk in ipairs(c.skills or {}) do
      if sk.kind == k and (kind == 1 or O.SKILL_KINDS[kind - 1] == k) then list[#list + 1] = sk end
    end
  end
  local at
  for _, sk in ipairs(list) do if sk.id == C.skill then at = sk end end
  at = at or list[1]
  y, h = y + 32 * s, h - 32 * s
  local lw = 330 * s
  local dw = w - lw - 14 * s
  ui.set_cursor_pos(x, y)
  local picked, by_keys = O.list("skills", list, lw, h, function(sk, _, inner)
    local short = kite and (sk.sp_cost or 0) > c.sp
    local clicked = O.row("##skill", inner, {
      icon = O.skill_icon(sk.kind), label = sk.name, note = (sk.sp_cost or 0) > 0 and (sk.sp_cost .. " SP") or nil,
      note_color = short and O.C.bad or O.C.sp, dim = short, selected = at and at.id == sk.id,
    })
    if kite then drag("skill", tostring(sk.id), O.skill_icon(sk.kind), sk.name) end
    return clicked
  end, "No skills of this kind.")
  at = picked or at
  if not at then return end
  C.skill = at.id
  local info = O.skill_info(at.id) or { target = "party" }
  -- (Data Drain has its own scene: the action bar does it.)
  local cast = kite and at.kind ~= "data_drain" and personal_open()
  local bar = kite and input.use_skill and settings.hotbar
  local foot = (cast and targets_height(info) or 24 * s) + (bar and 32 * s or 0)
  ui.set_cursor_pos(x + lw + 14 * s, y)
  O.pane("skill", dw, h - foot, c.key .. at.id)
  O.skill_body(at.id)
  O.pane_end()
  ui.set_cursor_pos(x + lw + 14 * s, y + h - foot + 4 * s)
  ui.begin_group(dw)
  if bar then
    if by_keys and (not cast or #targets(info) == 0) then ui.focus_next() end
    if O.button("##bar", "Put on the action bar", dw, 26 * s) then
      O.assign({ kind = "skill", id = at.id, name = at.name, icon = O.skill_icon(at.kind) })
    end
    if ui.is_item_hovered() then ui.tooltip("Or drag it there from the list") end
  end
  if cast then
    ui.text_colored(O.C.dim, "Cast on")
    local key = target_rows(info, dw, by_keys)
    if key then O.act(at.name, "use_skill", at.id, key) end
  elseif not kite then
    ui.text_colored(O.C.dim, c.name .. " casts it when it's needed.")
  else
    ui.text_colored(O.C.dim, at.kind == "data_drain" and "Used from the action bar, on a broken protection." or "Skills can't be used now.")
  end
  ui.end_group()
end

-- ---------------------------------------------------------------- items

local function key_items(w, h)
  local s = O.s
  local x, y = ui.cursor_pos()
  local list, at = game.key_items or {}, nil
  for _, k in ipairs(list) do if k.id == C.key_item then at = k end end
  at = at or list[1]
  local lw = 330 * s
  local dw = w - lw - 14 * s
  local picked, by_keys = O.list("keyitems", list, lw, h, function(k, _, inner)
    return (O.row("##key", inner, { icon = O.item_icon(k), label = k.name, note = k.count > 1 and ("x" .. k.count) or nil, dim = not k.usable, selected = at and at.id == k.id }))
  end, "No key items.")
  at = picked or at
  if not at then return end
  C.key_item = at.id
  ui.set_cursor_pos(x + lw + 14 * s, y)
  O.pane("keyitem", dw, h - 36 * s, at.id)
  O.font(16)
  ui.text_colored(settings.accent, at.name)
  ui.pop_font()
  for _, line in ipairs(at.description or {}) do ui.text_wrapped(line) end
  O.pane_end()
  ui.set_cursor_pos(x + lw + 14 * s, y + h - 32 * s)
  local m = menu.current()
  if not at.usable then
    ui.text_colored(O.C.dim, "Can't be used now.")
  elseif m and (m.page == "key_items" or menu.can("use_key_item", at)) then
    -- (from the Personal menu's first page the game opens Key Items itself; older games can't)
    if by_keys then ui.focus_next() end
    if O.button("##usekey", "Use", dw, 28 * s, true) then O.act(at.name, "use_key_item", at) end
  elseif m and m.id == "personal" then
    -- (its use is the game's Key Items page's: the Personal menu's third choice opens it)
    if O.button("##keypage", "Open the Key Items page to use it", dw, 28 * s) then O.step("Key items", menu.choose(3)) end
  else
    ui.text_colored(O.C.dim, "Used from the Personal menu.")
  end
end

local function items(w, h)
  local s = O.s
  local st = C.items
  local x, y = ui.cursor_pos()
  local page = O.tabs("bag", { "Items", "Key items" }, C.keys and 2 or 1, 200 * s)
  if (page == 2) ~= (C.keys or false) then C.keys = page == 2; O.unask() end
  ui.same_line(0, 14 * s)
  if not C.keys then
    ui.set_next_item_width(130 * s)
    local _
    _, settings.bag_sort = ui.combo("##sort", settings.bag_sort, O.SORTS)
    if ui.is_item_hovered() then ui.tooltip("The items' order") end
  end
  y, h = y + 32 * s, h - 32 * s
  ui.set_cursor_pos(x, y)
  if C.keys then key_items(w, h) return end
  local lw = 330 * s
  local dw = w - lw - 14 * s
  local it, by_keys = O.stock("items", st, game.items, lw, h, {
    note = function(e) return (O.locked(e) and "locked   " or "") .. "x" .. (e.count or 1), O.locked(e) and O.C.gold or nil end,
    drag = function(e) drag("item", O.key(e), O.item_icon(e), e.name) end,
    right = O.toggle_lock, empty = "Nothing of this kind.",
  })
  if not it then return end
  local info = O.item_info(it.category, it.id) or {}
  local skill = info.skill and O.skill_info(info.skill)
  local ready = personal_open()
  local gear = it.category <= 9
  local heavy = O.too_heavy(O.item_info(it.category, it.id), game.player)
  local fits = not heavy and (it.category > 5 or it.category == game.player.job)
  local aimed = ready and skill and it.usable ~= false
  local foot = aimed and targets_height(skill) or 36 * s
  ui.set_cursor_pos(x + lw + 14 * s, y)
  O.pane("item", dw, h - foot - 34 * s, O.key(it))
  O.item_body(it.category, it.id, it.count)
  O.pane_end()
  ui.set_cursor_pos(x + lw + 14 * s, y + h - foot - 30 * s)
  ui.begin_group(dw)
  local locked = O.locked(it)
  local bar = input.use_item and settings.hotbar and it.category >= 10 and it.category <= 13
  local half = bar and (dw - 12 * s) / 3 or (dw - 6 * s) / 2
  -- (with nothing to use it for, a list's OK leads here)
  if by_keys and not aimed and (not ready or gear and not fits or not gear and it.usable == false) then ui.focus_next() end
  if O.button("##lock", locked and "Unlock" or "Lock", half, 26 * s, locked) then O.toggle_lock(it) end
  if ui.is_item_hovered() then ui.tooltip("A locked item can't be sold, thrown away, traded or given") end
  ui.same_line(0, 6 * s)
  if O.button("##discard", "Discard", half, 26 * s, false, nil, locked or not ready) and not locked and ready then
    local function throw(n) return function() O.act("Discard", "discard", it, n) end end
    O.ask("Throw away " .. it.name .. "?", it.count > 1 and "Just one" or "Discard", throw(1), it.count > 1 and "All " .. it.count, throw(it.count))
  end
  if bar then
    ui.same_line(0, 6 * s)
    if O.button("##bar", "Action bar", half, 26 * s) then
      O.assign({ kind = "item", category = it.category, id = it.id, name = it.name, icon = O.item_icon(it) })
    end
    if ui.is_item_hovered() then ui.tooltip("Put it on a slot of the action bar (or drag it there from the list)") end
  end
  if aimed then
    ui.text_colored(O.C.dim, "Use on")
    local key = target_rows(skill, dw, by_keys)
    if key then O.act(it.name, "use_item", it, key) end
  elseif not ready or not gear and it.usable == false then
    ui.text_colored(O.C.dim, "Can't be used now.")
  elseif gear then
    if not fits then ui.text_colored(O.C.dim, heavy or "Another class's weapon.")
    else
      if by_keys then ui.focus_next() end
      if O.button("##equip", "Equip", dw, 28 * s, true) then O.act("Equip", "equip", game.player.key, it) end
    end
  else
    if by_keys then ui.focus_next() end
    if O.button("##use", "Use", dw, 28 * s, true) then O.act(it.name, "use_item", it) end
  end
  ui.end_group()
end

-- ---------------------------------------------------------------- the party

-- Everyone the party can be made of: who's in it, the Member Address list (Invite: the game's call,
-- as Party > Add; town only, as the game's menu), and online the other players, asked as the Online
-- (F4) window does. Their answer is on("party_invite") (80_toasts.lua). One in the party who is here
-- can be asked to trade (menu.act "trade_request": its menus open when they say yes).
local function party_page(w, h)
  local s = O.s
  local town = game.place and game.place.kind == "town"
  local list = {}
  for i, c in ipairs(game.party) do
    list[#list + 1] = { key = "p" .. i, c = c, name = c.name, job = c.job, job_name = c.job_name, level = c.level, note = i == 1 and "you" or "in the party", color = O.C.good }
  end
  for _, mb in ipairs(game.members or {}) do
    if not mb.in_party then
      list[#list + 1] = { key = "m" .. mb.id, member = mb, name = mb.name, job = mb.job, job_name = mb.job_name, level = mb.level,
        note = mb.available and "can come" or "busy", color = mb.available and O.C.text or O.C.dim, dim = not mb.available }
    end
  end
  local players = game.players or {}
  for i, p in ipairs(players) do
    list[#list + 1] = { key = "o" .. (p.id or i), player = p, name = p.name, job = p.job, job_name = p.job_name, level = p.level,
      note = "online" .. (p.leader and ", leader" or p.in_party and ", in the party" or ""), color = p.in_party and O.C.good or settings.accent }
  end
  local at
  for _, e in ipairs(list) do if e.key == C.who then at = e end end
  at = at or list[1]
  local lw = 330 * s
  local dw = w - lw - 14 * s
  local x, y = ui.cursor_pos()
  local picked, by_keys = O.list("party", list, lw, h, function(e, _, inner)
    return (O.row("##who", inner, { icon = e.job and ("class_" .. e.job) or nil, label = e.name, note = e.note, note_color = e.color, dim = e.dim, selected = at and at.key == e.key }))
  end)
  if picked then at = picked end
  if not at then return end
  C.who = at.key
  ui.set_cursor_pos(x + lw + 14 * s, y)
  ui.begin_group(dw)
  O.font(20)
  ui.text_colored(at.c and O.name_color(at.c) or O.C.text, at.name)
  ui.pop_font()
  ui.text_colored(O.C.dim, (at.job_name or "") .. "  Lv " .. at.level)
  ui.spacing()
  local function button(id, label, ask, ...)
    local args = { ... }
    if by_keys then ui.focus_next(); by_keys = false end
    if O.button("##" .. id, label, dw, 28 * s) then
      local function go() O.act("Party", table.unpack(args)) end
      if ask then O.ask(ask, "Yes", go) else go() end
    end
  end
  if at.player then
    local p = at.player
    if menu.can("party_invite", p) then button("pinvite", "Invite", nil, "party_invite", p) end
    if menu.can("trade_request", p) then button("ptrade", "Ask to trade", nil, "trade_request", p) end
    if menu.can("party_remove_player", p) then button("premove", "Remove from the party", "Remove " .. p.name .. " from the party?", "party_remove_player", p) end
  elseif at.member then
    if not town then ui.text_colored(O.C.dim, "The party only changes in a town.")
    elseif not at.member.available then ui.text_colored(O.C.dim, "Not answering calls now.")
    elseif #game.party >= 3 then ui.text_colored(O.C.dim, "The party is full.")
    else button("invite", "Invite", nil, "party_add", at.member) end
  elseif at.c.key ~= game.player.key then
    if town then button("remove", "Remove from the party", nil, "party_remove", at.c.key)
    else ui.text_colored(O.C.dim, "The party only changes in a town.") end
  else
    if #game.party > 1 and town then button("disband", "Disband the party", "Send everyone in the party home?", "party_disband") end
    if #players > 0 and menu.can("party_leave") then button("leave", "Leave the players' party", "Leave the players' party?", "party_leave") end
  end
  ui.end_group()
end

-- ---------------------------------------------------------------- the area

-- The Area Info page: the area's three keywords, its Battle Level and Element, and which keyword
-- decides each part of it (the gate's STATUS grid: 61_gate.lua).
local function area_page(w)
  local a = game.area_info
  if not a then ui.text_disabled("Area information is for fields and dungeons.") return end
  O.font(20)
  ui.text_colored(settings.accent, table.concat(a.words, "  "))
  ui.pop_font()
  O.status_grid(a.words, w, a)
end

-- ---------------------------------------------------------------- the window

local function character_window(replacing)
  if O.sheet("Character", 820, 540, not replacing and { live = true, close = function() O.open.character = false end } or nil) then
    if O.assigning() then -- (picking the action bar's slot for something: 31_padbar.lua)
      O.assign_page((O.room()))
      O.assign_footer()
      O.sheet_end()
      return
    end
    local s = O.s
    local x, y = ui.cursor_pos()
    local _, room = O.room()
    -- The party down the left, by their faces.
    C.member = math.max(1, math.min(C.member, #game.party)) -- (not 0 while the party is still empty)
    local face = 64 * s
    ui.begin_group(face)
    for i, c in ipairs(game.party) do
      ui.push_id(i)
      local px, py = ui.cursor_screen_pos()
      if ui.invisible_button("##m", face, face) then
        C.member = i
        if C.tab > 3 then C.tab = 1 end -- (the pages past Skills aren't a member's)
      end
      if ui.is_item_hovered() then ui.tooltip(c.name .. "  Lv " .. c.level .. "  " .. (c.job_name or "")) end
      local dl = ui.draw_list()
      portrait(dl, c, px, py, face)
      if i == C.member and C.tab <= 3 then dl:rect(px, py, px + face, py + face, settings.accent, 0, 2)
      elseif ui.is_item_hovered() then dl:rect(px, py, px + face, py + face, O.C.dim, 0, 1) end
      ui.pop_id()
    end
    ui.end_group()
    ui.set_cursor_pos(x + face + 12 * s, y)
    ui.begin_group()
    local tab = O.tabs("tab", TABS, C.tab)
    if tab ~= C.tab then C.tab = tab; O.unask() end
    local top = y + 34 * s
    ui.set_cursor_pos(x + face + 12 * s, top)
    local w = ui.content_region_avail()
    local h = room - 34 * s
    local c = game.party[C.member] or game.player
    if tab == 1 or tab == 6 then
      O.pane("page", w, h, tab .. (c and c.key or ""))
      if tab == 6 then area_page(ui.content_region_avail()) elseif c then status(c, ui.content_region_avail()) end
      O.pane_end()
    elseif tab == 5 then party_page(w, h)
    elseif c and tab == 2 then equipment(c, w, h)
    elseif c and tab == 3 then skills(c, w, h)
    elseif c then items(w, h) end
    ui.end_group()
    local left, right = {}, {}
    if replacing then
      left[1] = { "Game's menu", function() O.original = "personal" end, "The game's own Personal menu, this once" }
    elseif game.personal_ready and menu.open then -- (past the claim: the key items' readings and the like)
      left[1] = { "Game's menu", function() if menu.open("personal") then O.open.character = false; O.original = "personal" end end, "The game's own Personal menu, this once" }
    end
    left[#left + 1] = { "Bags", function() O.show("bags") end, "Kite's items as a grid" }
    if menu.can("aura_settings") then
      left[#left + 1] = { "Aura Settings", function()
        if O.act("Aura Settings", "aura_settings") then O.open.character = false end
      end }
    end
    for _, a in ipairs({ { "gate_out", "Gate Out", "Back to the root town?" }, { "log_out", "Log Out", "Log out to the log-in screen?" } }) do
      if menu.can(a[1]) then
        right[#right + 1] = { a[2], function() O.ask(a[3], a[2], function() O.act(a[2], a[1]) end) end }
      end
    end
    right[#right + 1] = { "Close", function() if replacing then menu.close() else O.open.character = false end end }
    O.footer(left, right)
  end
  O.sheet_end()
end

-- ---------------------------------------------------------------- each frame

local replacing, claimed = false, false
local page = nil

on("frame", function()
  if not O.in_world() then return end
  -- The Personal menu: ours while the setting's on (it must be asked again each time it changes).
  if settings.replace_personal ~= claimed and menu.claim then
    claimed = settings.replace_personal
    if claimed then menu.claim("personal") else menu.unclaim("personal") end
  end
  local m = menu.current()
  local mine = m and m.id == "personal"
  local want = settings.replace_personal and O.original ~= "personal" and not (mine and O.talking())
  if want ~= replacing then
    if want then menu.replace("personal") else menu.release("personal") end
    replacing = want
  end
  if mine and m.page == "key_items" and page ~= "key_items" then C.tab, C.keys = 4, true end
  page = mine and m.page or nil
  if mine then
    if replacing and O.menu_ok("personal") then character_window(true) end
  elseif O.open.character and not m and not O.talking() then
    character_window(false)
  end
end)

-- A reload runs the files again: replacing starts false, and the frame handler asks again.
on("load", function() replacing, claimed = false, false end)

-- The Personal button on a field a server runs (menu.claim): this window, not the game's menu.
if menu.claim then
  on("menu_claimed", function(id)
    if id == "personal" then O.show("character") end
  end)
end
