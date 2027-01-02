-- Personal and its live counterpart share the same categories and actions.

local H = {
  page = "skills", member = 1, sel = {}, cursor = {}, search = "", filter = 1, skill_filter = 1,
  discard_n = 1, released = false,
}

local PAGES = {
  { "skills", "Skills" }, { "items", "Items" }, { "equipment", "Equipment" },
  { "status", "Status" }, { "party", "Party" }, { "quests", "Quests" },
  { "map", "Map" }, { "icons", "Status icons" },
  { "traders", "Town traders" }, { "options", "Options" }, { "system", "System" },
}

local FILTERS = {
  { "All", function(it) return it.category ~= 15 end },
  { "Recovery", function(it) return it.category == 10 end },
  { "Scrolls", function(it) return it.category == 11 or it.category == 12 end },
  { "Gear", function(it) return it.category <= 9 end },
  { "Other", function(it) return it.category == 13 or it.category == 14 end },
  { "Key" },
}

A.bag_filters = { table.unpack(FILTERS, 1, #FILTERS - 1) }
settings.default{ sort = {} }
local orders = {
  items = { "Game order", "Newest", "Oldest", "Alphabetical", "Quantity" },
  skills = { "Skill type", "Newest", "Oldest", "Alphabetical", "SP cost" },
  equipment = { "Game order", "Newest", "Oldest", "Alphabetical", "Weight" },
  party = { "Game order", "Alphabetical", "Level" },
  quests = { "Game order", "Alphabetical" },
  traders = { "Game order", "Alphabetical", "Trader", "Distance" },
  buy = { "Game order", "Alphabetical", "Price" },
}
orders.stock = orders.items

function A.sort_picker(id, locked)
  if locked then
    A.button("##sort" .. id, orders[id][settings.sort[id] or 1], 134 * A.s, 24 * A.s, { disabled = true, size = 13 })
    return false
  end
  ui.set_next_item_width(134 * A.s)
  local changed, order = ui.combo("##sort" .. id, settings.sort[id] or 1, orders[id])
  if ui.is_item_hovered() then ui.tooltip("Sort order") end
  if changed then settings.sort[id] = order end
  return changed
end

function A.sorted(id, list)
  local order = orders[id][settings.sort[id] or 1]
  if not order or order == "Game order" then return list end
  local function rank(entry)
    local item = entry.item or entry
    if order == "Alphabetical" then return (item.name or item.title or item.kind or ""):lower() end
    if order == "Quantity" then return -(item.count or 0) end
    if order == "Price" then return item.price or 0 end
    if order == "SP cost" then return item.sp_cost or 0 end
    if order == "Level" then return -(item.level or 0) end
    if order == "Weight" then
      local info = A.item_info(item.category, item.id) or item
      return -(info.level or 0)
    end
    if order == "Distance" then return entry.trader.distance or math.huge end
    if order == "Trader" then return entry.trader.name:lower() end
    if order == "Skill type" then
      for index, kind in ipairs(A.SKILL_KINDS) do if kind == item.kind then return index end end
      return 100
    end
    local stamp = item.acquired or 0
    return order == "Newest" and -stamp or stamp
  end
  local result, ranks, original = {}, {}, {}
  for index, entry in ipairs(list) do
    result[index], ranks[entry], original[entry] = entry, rank(entry), index
  end
  table.sort(result, function(a, b)
    if id == "party" and (a.peer == nil) ~= (b.peer == nil) then return a.peer ~= nil end
    if ranks[a] == ranks[b] then return original[a] < original[b] end
    return ranks[a] < ranks[b]
  end)
  return result
end

local function open_personal()
  if menu.open then return menu.open("personal") end
  return input.press("personal")
end

local function live()
  local m = menu.current()
  return (m and m.id == "personal") or game.personal_ready
end

local function restore_locks()
  for _, it in ipairs(menu.protected_items()) do menu.unprotect(it) end
  for key in pairs(savedata.locks or {}) do
    local category, id = key:match("^(%d+):(%d+)$")
    menu.protect({ category = tonumber(category), id = tonumber(id) })
  end
end

on("save_loaded", restore_locks)
restore_locks()

-- ---------------------------------------------------------------- pieces

function A.page_list(id, list, width, draw, position)
  local gear = id == "equipment"
  local rows = gear and 6 or 9
  local reset = H.reset == id
  local target = reset and 0 or nil
  local navigate = id ~= "search" and input.last_device() ~= "mouse"
  if id == "party" and (not position or position ~= H.cursor[id]) then
    H.cursor[id] = position or 1
    if H.inside and navigate then H.enter = true end
  end
  if reset then H.reset, H.cursor[id] = nil, 1 end
  if #list > 0 and (H.enter or reset and H.inside and id ~= "search") then
    target = math.min(#list, H.cursor[id] or 1)
    H.enter = false
  end
  H.long = #list > rows
  ui.begin_group(width)
  local focus
  local chosen = A.scroll(id, list, width, rows, function(item, index, w)
    local click = draw(item, index, w)
    if click or navigate and ui.is_item_focused() then
      H.cursor[id] = index
      focus = click and navigate
      return true
    end
  end, target, gear and 45 * A.s)
  ui.end_group()
  return chosen, focus
end

local function list_row(w, selected, icon, name, note, color, note_color)
  local s, dl = A.s, ui.draw_list()
  local clicked, _, x, y = A.row("##row", w, 30 * s, selected)
  icon(dl, x + 6 * s, y + 4 * s, x + 28 * s, y + 26 * s)
  local right = note and A.width(note, 13 * s) or 0
  name = A.fit(name, w - 54 * s - right, 14)
  A.text(dl, x + 36 * s, y + 7 * s, selected and A.C.text or color or A.C.text, name, 14, nil, true)
  if note then A.text(dl, x + w - 10 * s, y + 7.5 * s, note_color or A.C.number, note, 13, "right", true) end
  return clicked
end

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
  if info.target == "party" then return game.party end
  local list = {}
  for _, e in ipairs(game.enemies) do
    if not e.dead then
      if game.target and game.target.key == e.key then table.insert(list, 1, e) else list[#list + 1] = e end
    end
  end
  return list
end

local function target_buttons(info, w, label)
  local s = A.s
  local list = targets(info)
  if #list == 0 then
    ui.text_disabled(info.target == "party" and "No one to use it on" or "No enemy in reach")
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
    local clicked = ui.invisible_button("##m", w, 2 * r + 4 * s)
    local hovered = ui.is_item_hovered() or input.last_device() ~= "mouse" and ui.is_item_focused()
    if clicked and H.member ~= i then
      H.member, H.sel.skill, H.sel.equipment = i, nil, nil
    end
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

-- Keep long descriptions and equipment comparisons inside the right pane.
function A.details(id, width, entry)
  local _, height = ui.content_region_avail()
  width = width + 14 * A.s
  ui.begin_group(width)
  local key = id .. ":" .. H.member .. ":" .. (entry or "")
  local _, overflow = ui.begin_child("##" .. id, width, math.max(1, height - 44 * A.s), false, true, H.detail_key ~= key)
  H.detail_key, H.overflow = key, overflow
end

function A.end_details()
  ui.end_child()
  ui.end_group()
end

-- ---------------------------------------------------------------- Skills

local skill_filters = { { "All" } }
for _, kind in ipairs(A.SKILL_KINDS) do
  skill_filters[#skill_filters + 1] = { A.KIND[kind][1], kind }
end

function A.categories(filters, current, available, locked)
  local step = locked and 0 or ui.category_step()
  local selected = (current - 1 + step) % #filters + 1
  local s = A.s
  local width = (available - (#filters - 1) * 4 * s) / #filters
  for index, filter in ipairs(filters) do
    if index > 1 then ui.same_line(0, 4 * s) end
    if A.button("##filter" .. index, filter[1], width, 24 * s, { selected = selected == index, size = 13, disabled = locked }) then selected = index end
    if step ~= 0 and index == selected then ui.default_focus(true) end
  end
  return selected
end

local function skills_page(c, lw, dw)
  local s = A.s
  local kite = c.key == game.player.key
  local filter = A.categories(skill_filters, H.skill_filter, lw + dw + 14 * s)
  if H.skill_filter ~= filter then H.skill_filter, H.reset, H.sel.skill = filter, "skills", nil end
  local list = {}
  for _, skill in ipairs(c.skills or {}) do
    if filter == 1 or skill.kind == skill_filters[filter][2] then list[#list + 1] = skill end
  end
  list = A.sorted("skills", list)
  H.sel.skill = H.sel.skill or (list[1] and list[1].id)
  ui.begin_group(lw)
  local chosen, focus = A.page_list("skills", list, lw, function(sk, _, width)
    local dim = kite and (sk.sp_cost or 0) > c.sp
    local clicked = list_row(width, H.sel.skill == sk.id, function(dl, x0, y0, x1, y1) A.skill_icon(dl, sk.kind, x0, y0, x1, y1, dim) end,
      sk.name, (sk.sp_cost or 0) > 0 and (sk.sp_cost .. " SP") or nil, dim and A.C.faint or A.C.text, A.C.sp[1])
    if kite then drag("skill", tostring(sk.id), function(dl, x, y) A.skill_icon(dl, sk.kind, x, y, x + 36 * s, y + 36 * s) end) end
    return clicked
  end)
  if chosen then H.sel.skill = chosen.id end
  if #list == 0 then ui.text_disabled("No skills") end
  ui.end_group()
  ui.same_line(0, 14 * s)
  A.details("skills", dw, H.sel.skill)
  local sk
  for _, x in ipairs(list) do if x.id == H.sel.skill then sk = x end end
  if not sk then
    H.sel.skill = nil
    ui.dummy(dw, 1)
    ui.text_disabled("Choose a skill")
  else
    local info = A.skill_info(sk.id) or { name = sk.name, target = "enemy" }
    wrap_here(dw)
    A.skill_body(sk.id, c.sp)
    ui.pop_text_wrap()
    ui.dummy(dw, 6 * s)
    if kite then
      local action = { kind = "skill", id = sk.id, name = sk.name }
      if focus and settings.hotbar then ui.focus_next() end
      A.assign(action)
      if game.actions.active or live() then
        local key = target_buttons(info, dw, "Cast on")
        if key then A.use(action, key) end
      end
    end
  end
  A.end_details()
end

-- ---------------------------------------------------------------- Items

function A.filtered_items(stock, filter, sort)
  local list, matches = {}, FILTERS[filter][2]
  for _, it in ipairs(stock) do if matches(it) then list[#list + 1] = it end end
  return A.sorted(sort, list)
end

function A.same_item(a, b)
  return a and b and a.category == b.category and a.id == b.id
end

local function assignable(it)
  return it.category >= 10 and it.category <= 13
end

-- Why it can't be put on, the note's color and its info.
local function gear_note(it, short)
  if not it or it.category > 9 then return end
  if A.same_item(it, A.worn(game.player, it.category)) then return "Worn now", A.C.cyan end
  local info = A.item_info(it.category, it.id)
  if not info then return "Unavailable", A.C.bad end
  return A.equip_error(info, game.player, short), A.C.bad, info
end

local function wear(it)
  local reason, color = gear_note(it)
  if reason then A.toast(reason, color) else A.act("equip", game.player.key, it) end
end

local function item_actions(it, dw)
  local s = A.s
  if it.category == 15 then
    local m = menu.current()
    -- Older builds require the Key Items page.
    if m and (m.page == "key_items" or it.usable and menu.can("use_key_item", it)) then
      if it.usable and A.button("##use", "Use", dw, 32 * s) then A.act("use_key_item", it) end
    elseif A.button("##keys", "Open Key Items", dw, 32 * s) then
      if not m then open_personal()
      else
        local ok, why = menu.choose(3) -- Key Items on the Personal menu
        if not ok then A.toast(why, A.C.bad) end
      end
    end
    return
  end
  local info = A.item_info(it.category, it.id)
  local key = it.category .. ":" .. it.id
  local locked = savedata.locks and savedata.locks[key]
  if A.button("##lock", locked and "Unlock" or "Lock", 90 * s, 28 * s, { selected = locked }) then
    savedata.locks = savedata.locks or {}
    savedata.locks[key] = not locked or nil
    menu.protect(it, not locked)
  end
  local action = { kind = "item", id = it.id, category = it.category, name = it.name }
  if settings.hotbar and assignable(it) then
    ui.same_line()
    A.assign(action)
  end
  if it.category <= 9 then
    if not gear_note(it) then
      if not live() then ui.text_disabled("Cannot equip now")
      elseif A.button("##equip", "Equip", dw, 32 * s, { primary = true }) then A.act("equip", game.player.key, it) end
    end
  elseif not it.usable then
    ui.text_disabled("Cannot use now")
  elseif info and info.skill then
    local sk = A.skill_info(info.skill)
    local key = target_buttons(sk or { target = "party" }, dw)
    if key then A.use(action, key) end
  elseif A.button("##use", "Use", dw, 32 * s, { primary = true }) then
    A.use(action)
  end
  if menu.protected(it) or not live() then return end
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
  local asking = H.confirm and H.confirm.k == key and ui.time() - H.confirm.t < 4
  local bw = dw - 132 * s
  if A.button("##discard", asking and "Sure?" or "Discard", bw, 28 * s, { color = asking and A.C.bad or A.C.text }) then
    if asking then
      H.confirm = nil
      A.act("discard", it, H.discard_n)
    else
      H.confirm = { k = key, t = ui.time() }
    end
  end
end

local function items_page(lw, dw)
  local s = A.s
  local filter = A.categories(FILTERS, H.filter, lw + dw + 14 * s)
  if filter ~= H.filter then H.filter, H.reset, H.sel.item, H.confirm = filter, "items", nil, nil end
  local list = filter == #FILTERS and A.sorted("items", game.key_items) or A.filtered_items(game.items, filter, "items")
  local current
  for _, item in ipairs(list) do
    if A.same_item(item, H.sel.item) then current = item break end
  end
  H.sel.item = current or list[1]
  local chosen, focus = A.page_list("items", list, lw, function(it, _, width)
    local reason, color = gear_note(it, true)
    local dim = reason or it.category == 15 and not it.usable
    local note = (menu.protected(it) and "Locked   " or "") .. "x" .. it.count
    if reason then note = reason .. "   " .. note end
    local clicked = list_row(width, A.same_item(H.sel.item, it), function(dl, x0, y0, x1, y1)
      A.item_icon(dl, it.category, x0, y0, x1, y1, dim and 0xff707070 or nil)
    end, it.name, note, dim and A.C.faint or A.C.text, reason and color or it.category ~= 15 and A.capacity_color(it.count, 99))
    if assignable(it) then
      drag("item", it.category .. ":" .. it.id, function(dl, x, y) A.item_icon(dl, it.category, x, y, x + 36 * s, y + 36 * s) end)
    end
    return clicked
  end)
  if chosen and not A.same_item(chosen, H.sel.item) then
    H.sel.item, H.confirm, H.discard_n = chosen, nil, 1
  end
  ui.same_line(0, 14 * s)
  local it = H.sel.item
  A.details("items", dw, it and it.category .. ":" .. it.id)
  if not it then
    ui.dummy(dw, 1)
    ui.text_disabled("Nothing here")
  else
    wrap_here(dw)
    if it.category == 15 then
      A.tip_title(it.name)
      for _, line in ipairs(it.description) do ui.text_wrapped(line) end
    else
      A.item_body(it.category, it.id, it.count, nil, true)
    end
    ui.pop_text_wrap()
    ui.dummy(dw, 6 * s)
    if focus and (it.category ~= 15 or it.usable or not menu.current() or menu.current().page ~= "key_items") then ui.focus_next() end
    item_actions(it, dw)
  end
  A.end_details()
end

-- ---------------------------------------------------------------- Equipment

local CAT_OF_SLOT = { Head = 6, Body = 7, Hand = 8, Leg = 9 }

on("menu_act", function(event)
  if event.action == "equip" and H.page == "equipment" and input.last_device() ~= "mouse" then H.refocus = H.sel.equipment end
end)

local function stat_change(info, worn)
  local best
  for _, d in ipairs(A.compare(info, worn)) do
    if d[2] ~= 0 and (not best or math.abs(d[2]) > math.abs(best[2])) then best = d end
  end
  if best then return string.format("%+d %s", best[2], best[1]), best[2] > 0 and A.C.good or A.C.bad end
end

local function equipment_page(c, lw, dw)
  local s = A.s
  local kite = c.key == game.player.key
  H.sel.equipment = H.sel.equipment or "Weapon"
  local chosen, focus = A.page_list("equipment", c.equipment or {}, lw, function(e, _, width)
    local h = 40 * s
    local clicked, hovered, x, y = A.row("##slot", width, h, H.sel.equipment == e.slot)
    if H.refocus == e.slot then ui.default_focus(true) H.refocus = nil end
    local dl = ui.draw_list()
    A.well(dl, x + 6 * s, y + 4 * s, x + 6 * s + h - 8 * s, y + h - 4 * s)
    if e.item then A.item_icon(dl, e.item.category, x + 10 * s, y + 8 * s, x + h - 6 * s, y + h - 8 * s) end
    A.text(dl, x + h + 8 * s, y + 4 * s, A.C.dim, e.slot, 11, nil, true)
    A.text(dl, x + h + 8 * s, y + 18 * s, e.item and A.C.text or A.C.faint, e.item and e.item.name or "(nothing)", 14, nil, true)
    if hovered and e.item and not A.pad() then A.item_tooltip(e.item.category, e.item.id, nil, c) end
    return clicked
  end)
  if chosen then H.sel.equipment = chosen.slot end
  ui.same_line(0, 14 * s)
  local slot
  for _, e in ipairs(c.equipment or {}) do if e.slot == H.sel.equipment then slot = e end end
  A.details("equipment", dw, H.sel.equipment .. ":" .. (slot and slot.item and slot.item.id or ""))
  if not slot then
    H.sel.equipment = nil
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
      A.section("In the bags")
      local gear = {}
      for _, it in ipairs(game.items) do
        if it.category == cat then gear[#gear + 1] = it end
      end
      for index, it in ipairs(A.sorted("equipment", gear)) do
        if focus and index == 1 then ui.focus_next() end
        ui.push_id(it.category * 1000 + it.id)
        local reason, col, info = gear_note(it, true)
        local note = reason
        if not reason then note, col = stat_change(info, wi) end
        local clicked = list_row(dw, false, function(dl, x0, y0, x1, y1) A.item_icon(dl, it.category, x0, y0, x1, y1) end,
          it.name, note, reason and A.C.faint or A.C.text, col)
        if ui.is_item_hovered() and not A.pad() then A.item_tooltip(it.category, it.id, it.count, c) end
        if clicked then wear(it) end
        ui.pop_id()
      end
      if #gear == 0 then ui.text_disabled("Nothing for this slot in the bags.") end
    end
  end
  A.end_details()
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
        if H.enter and n == 1 then ui.focus_next() end
        local _, over, cx, cy = A.row("##stat" .. n, cw, 24 * s)
        if not over and i % 2 == 1 then dl:rect_filled(cx, cy, cx + cw, cy + 24 * s, 0x14a0e0ff, 4 * s) end
        local icon = A.ELEMENTS[st.name] or (st.name == "Spirit" and 6) or (st.name == "Body" and 7)
        local lx = cx + 8 * s
        if icon then
          A.element_icon(dl, icon, cx + 4 * s, cy + 3 * s, cx + 22 * s, cy + 21 * s)
          lx = cx + 28 * s
        end
        A.text(dl, lx, cy + 4 * s, A.C.dim, st.name, 13, nil, true)
        A.text(dl, cx + cw - 8 * s, cy + 3 * s, st.value < 0 and A.C.bad or A.C.number, tostring(st.value), 14, "right")
      end
      if j == 0 then ui.same_line(0, 16 * s) end
    end
  end
  if c.effects and #c.effects > 0 then
    A.section("Added effects")
    for index, e in ipairs(c.effects) do
      local _, _, left, top = A.row("##effect" .. index, w, 24 * s)
      A.text(dl, left + 8 * s, top + 4 * s, A.C.drain, e.name .. "  " .. e.value, 14, nil, true)
    end
  end
end

-- ---------------------------------------------------------------- what the status icons mean

local function icons_page(w)
  local s, dl = A.s, ui.draw_list()
  local cw, h = (w - 16 * s) / 2, 34 * s
  local columns = { {}, {} }
  for _, d in ipairs(A.CONDITIONS) do table.insert(columns[d[4] and 1 or 2], d) end
  for i, title in ipairs({ "Helpful", "Harmful" }) do
    ui.begin_group(cw)
    local left, top = ui.cursor_screen_pos()
    A.text(dl, left, top, i == 1 and A.C.good or A.C.bad, title, 13)
    ui.dummy(cw, 18 * s)
    for n, d in ipairs(columns[i]) do
      if H.enter and i == 1 and n == 1 then ui.focus_next() end
      local _, _, x, y = A.row("##icon" .. d[1], cw, h)
      local x0, y0, size = x + 6 * s, y + 6 * s, 22 * s
      A.well(dl, x0, y0, x0 + size, y0 + size)
      A.condition_icon(dl, d, x0 + 2, y0 + 2, x0 + size - 2, y0 + size - 2)
      dl:rect(x0, y0, x0 + size, y0 + size, A.alpha(d[4] and A.C.good or A.C.bad, 0.85 * A.fade), 3 * s, 1)
      A.text(dl, x + 38 * s, y + 2 * s, A.C.text, d[2], 14, nil, true)
      A.text(dl, x + 38 * s, y + 18 * s, A.C.dim, A.fit(d[6], cw - 44 * s, 12), 12, nil, true)
    end
    ui.end_group()
    if i == 1 then ui.same_line(0, 16 * s) end
  end
end

-- ---------------------------------------------------------------- the game's own pages

local function system_page()
  local s = A.s
  A.section("System")
  local available = false
  for _, pair in ipairs({ { "gate_out", "Gate Out" }, { "log_out", "Log Out" } }) do
    if menu.can(pair[1]) then
      if H.enter and not available then ui.focus_next() end
      available = true
      local asking = H.confirm and H.confirm.k == pair[1] and ui.time() - H.confirm.t < 4
      if A.button("##" .. pair[1], asking and "Confirm " .. pair[2] or pair[2], 180 * s, 32 * s) then
        if asking then A.act(pair[1]) else H.confirm = { k = pair[1], t = ui.time() } end
      end
    end
  end
  if not available then ui.text_disabled("Gate Out and Log Out are unavailable here.") end
  local area = game.area_info
  if area then
    A.section("Area information")
    ui.text(table.concat(area.words, "  "))
    ui.text_colored(A.C.number, "Battle level " .. (area.battle_level or "-") .. "    " .. (area.element or ""))
  end
end

-- ---------------------------------------------------------------- search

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
  if r.skill then
    local info = A.skill_info(r.skill.id)
    local t = info and targets(info)[1]
    A.use({ kind = "skill", id = r.skill.id, name = r.skill.name }, t and t.key)
  elseif r.item.category <= 9 then
    wear(r.item)
  else
    local info = A.item_info(r.item.category, r.item.id)
    local sk = info and info.skill and A.skill_info(info.skill)
    local t = sk and targets(sk)[1]
    A.use({ kind = "item", category = r.item.category, id = r.item.id, name = r.item.name }, t and t.key)
  end
end

local function search_page(list, w, entered)
  A.section(#list .. " found")
  local chosen = A.page_list("search", list, w, function(r, i, width)
    if entered and i == 1 then ui.focus_next() end
    local name = r.skill and r.skill.name or r.item.name
    local note = r.skill and ((r.skill.sp_cost or 0) > 0 and (r.skill.sp_cost .. " SP") or "Skill") or ("x" .. r.item.count)
    local reason, color = gear_note(r.item, true)
    local clicked = list_row(width, false, function(dl, x0, y0, x1, y1)
      if r.skill then A.skill_icon(dl, r.skill.kind, x0, y0, x1, y1) else A.item_icon(dl, r.item.category, x0, y0, x1, y1) end
    end, name, reason or note, reason and A.C.faint, reason and color)
    if ui.is_item_hovered() then
      if r.skill then A.skill_tooltip(r.skill.id, game.player.sp) else A.item_tooltip(r.item.category, r.item.id, r.item.count) end
    end
    return clicked
  end)
  if chosen then use_result(chosen) end
  if #list == 0 then ui.text_disabled("Nothing by that name") end
end

-- ---------------------------------------------------------------- the window

local function page_glyph(id, dl, x0, y0, x1, y1)
  local cx, cy, r = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) * 0.36
  if id == "skills" then A.glyph(dl, "magic", cx, cy, r, 0xffffffff)
  elseif id == "items" then A.item_icon(dl, 10, x0, y0, x1, y1)
  elseif id == "equipment" then A.item_icon(dl, 7, x0, y0, x1, y1)
  elseif id == "quests" then A.item_icon(dl, 12, x0, y0, x1, y1)
  elseif id == "map" then A.map_icon(dl, cx, cy, r, 1)
  elseif id == "icons" then A.condition_icon(dl, A.CONDITIONS[1], x0, y0, x1, y1)
  elseif id == "traders" then A.item_icon(dl, 14, x0, y0, x1, y1)
  elseif id == "party" then A.job_icon(dl, game.player.job, x0, y0, x1, y1)
  elseif id == "status" then A.element_icon(dl, 6, x0, y0, x1, y1)
  elseif id == "options" then A.gear(dl, cx, cy, r)
  else A.glyph(dl, "strengthen", cx, cy, r, 0xffffffff) end
end

function A.show_map()
  if menu.current() or ui.layout_mode() or A.editing_hotbar() then return end
  A.open.hub, H.page, H.search, H.inside, H.returning = true, "map", "", false, true
end

function A.back_to_categories()
  if not H.inside then return false end
  H.inside, H.returning, H.enter, H.confirm = false, true, false, nil
  return true
end

local function window(replacing)
  if A.sheet("Personal", 860, 540) then
    if A.assignment() then H.assigning = true A.finish() return end
    local s = A.s
    local navigating = input.last_device() ~= "mouse"
    if H.assigning then H.enter, H.assigning = true, false end
    local step = ui.section_step and ui.section_step() or 0
    if step ~= 0 then
      local section = ((H.searching and 2 or H.inside and 1 or 0) + step) % 3
      if H.page == "map" and section == 1 then section = section + step end
      H.inside, H.enter, H.returning = section ~= 0, section == 1, section == 0
      H.searching = section == 2
    end
    local switch_member = H.search == "" and #game.party > 1 and (H.page == "equipment" or H.page == "status")
    if switch_member then H.member = (H.member - 1 + ui.category_step()) % #game.party + 1 end
    ui.begin_group(0, not navigating or H.inside == true)
    ui.begin_group(math.max(1, #game.party) * 158 * s)
    members()
    ui.end_group()
    local c = game.party[H.member] or game.player
    ui.same_line(0, 14 * s)
    local sx, sy = ui.cursor_pos()
    ui.set_cursor_pos(sx, sy + 9 * s)
    ui.set_next_item_width(math.min(220 * s, ui.content_region_avail() - 154 * s))
    if step ~= 0 and H.searching then ui.focus_next() end
    local _, text, entered = ui.input_text("##search", H.search, 60, { hint = "Search skills and items", enter = true })
    H.searching = ui.is_item_focused()
    if H.searching and not H.returning then H.inside = true end
    if text ~= H.search or entered then H.reset = "search" end
    H.search = text
    if H.search == "" and orders[H.page] then
      ui.same_line()
      ui.set_cursor_pos(ui.cursor_pos(), sy + 9 * s)
      if A.sort_picker(H.page) then
        H.reset, H.confirm = H.page, nil
        if H.page ~= "equipment" then H.sel = {} end
      end
    elseif H.search ~= "" then
      ui.same_line()
      ui.set_cursor_pos(ui.cursor_pos(), sy + 9 * s)
      if A.button("##clear", "Clear", 84 * s, 24 * s) then H.search = "" end
    end
    ui.same_line()
    local width = ui.content_region_avail()
    if width > 105 * s then
      local x, y = ui.cursor_screen_pos()
      local label, color = replacing and "Personal menu" or "Live", replacing and A.C.number or A.C.good
      if H.page == "items" and H.search == "" then label, color = A.bag_capacity() end
      A.text(ui.draw_list(), x + width, y + 6 * s, color, label, 14, "right")
    end
    ui.end_group()
    ui.separator()
    ui.begin_group(156 * s, not (navigating and H.inside))
    A.scroll("categories", PAGES, 156 * s, #PAGES, function(p, _, width, height)
      local clicked, _, left, top = A.row("##p" .. p[1], width, height, H.page == p[1])
      local dl = ui.draw_list()
      page_glyph(p[1], dl, left + 11 * s, top + 5 * s, left + 34 * s, top + 28 * s)
      A.text(dl, left + 42 * s, top + 7 * s, A.C.text, p[2], 16)
      if clicked or navigating and not H.inside and not H.returning and ui.is_item_focused() then
        H.page, H.search, H.confirm = p[1], "", nil
      end
      if clicked then
        H.inside = navigating and H.page ~= "map"
        H.enter = H.inside
      end
      if H.page == p[1] and not H.inside then ui.default_focus(H.returning or navigating and not H.was_nav) end
    end, nil, 34 * s, true)
    H.was_nav, H.returning = navigating, false
    if H.inside then input.navigate() end
    ui.end_group()
    ui.same_line(0, 14 * s)
    local lw, dw = 298 * s, 336 * s
    local x0, y0 = ui.cursor_screen_pos()
    local dl = ui.draw_list()
    if H.search == "" and (H.page == "skills" or H.page == "items" or H.page == "equipment") then
      local dy = H.page == "equipment" and 0 or 30 * s
      dl:rect_filled(x0 - 2 * s, y0 + dy, x0 + lw + 2 * s, y0 + 311 * s, 0x51001932, 6 * s)
      dl:rect_gradient(x0 + lw + 7 * s, y0 + dy, x0 + lw + 8 * s, y0 + 311 * s, 0xba70d6ff, 0xba70d6ff, 0x0070d6ff, 0x0070d6ff)
    end
    H.long, H.overflow = false, false
    ui.begin_group(lw + dw + 32 * s, not navigating or H.inside == true)
    if H.search ~= "" then
      search_page(search_results(), lw + dw + 14 * s, entered)
    elseif H.page == "skills" then skills_page(c, lw, dw)
    elseif H.page == "items" then items_page(lw, dw)
    elseif H.page == "equipment" then equipment_page(c, lw, dw)
    elseif H.page == "status" then
      A.details("status", lw + dw)
      status_page(c, lw + dw)
      A.end_details()
    elseif H.page == "party" then H.confirm = A.party_page(lw, dw, H.confirm)
    elseif H.page == "quests" then A.quest_page(lw, dw)
    elseif H.page == "map" then A.map_page()
    elseif H.page == "icons" then
      A.details("icons", lw + dw)
      icons_page(lw + dw)
      A.end_details()
    elseif H.page == "traders" then A.trader_page(lw, dw)
    elseif H.page == "options" then
      A.details("options", lw + dw)
      A.input_settings(H.enter)
      if menu.can("aura_settings") and A.button("##aura", "Aura Settings", 180 * s, 32 * s) then menu.act("aura_settings") end
      if not menu.current() and A.button("##options", "Game options", 180 * s, 32 * s) then input.press("option") end
      A.end_details()
    else
      A.details("system", lw + dw)
      system_page()
      A.end_details()
    end
    ui.end_group()
    -- Both lists can be empty until the next game update.
    H.enter = H.enter and (H.page == "quests" or H.page == "traders" and game.place.kind == "town") and H.search == ""
    local hints = {
      { "WASD", "dpad", "Move" },
      { "Enter", "ok", H.inside and H.page == "quests" and "Toggle pin" or "Select" },
      { "Tab", nil, "Section" },
      { nil, "r3", "Menu" },
    }
    local category = H.search == "" and (H.page == "skills" or H.page == "items")
    if category or switch_member then
      hints[#hints + 1] = { "Q/E", { "l1", "r1" }, category and "Category" or "Member" }
    end
    if H.long and H.inside then hints[#hints + 1] = { "PgUp/Dn", { "left", "right" }, "Page" } end
    if H.overflow then hints[#hints + 1] = { nil, { "r3", "up", "down" }, "Scroll", physical = true } end
    hints[#hints + 1] = { "Esc", "cancel", H.inside and "Back" or "Close" }
    local edit = category and settings.hotbar
    local buttons = (edit and 266 or 110) * s
    A.footer(hints, buttons)
    ui.begin_group(buttons, not navigating or H.inside)
    if edit then
      if A.button("##edit", "Edit action bar", 144 * s, 26 * s) then A.edit_hotbar() end
      ui.same_line()
    end
    if A.button("##close", "Close", 110 * s, 26 * s) then
      if replacing then menu.close() else A.open.hub = false end
    end
    ui.end_group()
  end
  A.finish()
end

A.context["Aero: Personal"] = function()
  if settings.hotbar and ui.menu_item("Edit action bar") then A.edit_hotbar() end
  if ui.menu_item("Original menu") then
    H.released = menu.current() ~= nil or open_personal()
    H.awaiting = ui.time() + 1
  end
  if ui.menu_item("Reset filters") then
    H.search, H.filter, H.skill_filter, H.cursor, H.sel, H.confirm = "", 1, 1, {}, {}, nil
    settings.sort[H.page] = nil
  end
  A.context["Aero: player"]()
end

-- A server field keeps running while Personal is open.
if menu.claim then
  on("menu_claimed", function(id)
    if id == "personal" then A.open.hub = not A.open.hub end
  end)
end

on("frame", function()
  local m = menu.current()
  local personal = m and m.id == "personal"
  local d = game.dialog
  local world = A.in_world() and game.player and not ui.layout_mode() and not (chat and chat.is_open())
  if not personal and not H.awaiting then H.released = false end
  if personal or H.awaiting and ui.time() > H.awaiting then H.awaiting = nil end
  if menu.claim and H.claimed ~= settings.hub then
    if settings.hub then menu.claim("personal") else menu.unclaim("personal") end
    H.claimed = settings.hub
  end
  if not world or m or d then A.open.hub = false end
  local replace = world and A.personal_page(m) and not H.released
  A.menu("personal", not not replace)
  if A.editing_hotbar() then return end
  if not replace and not A.open.hub then
    H.confirm, H.search, H.last, H.enter, H.refocus, H.assigning = nil, "", nil, nil, nil, nil
    H.inside, H.returning, H.was_nav, H.searching, H.detail_key = false, false, false, false, nil
    return
  end
  if replace and m.page == "key_items" and H.last ~= "key_items" then
    H.page, H.filter, H.sel.item, H.search = "items", #FILTERS, nil, ""
  end
  H.last = m and m.page
  if A.open.hub then input.navigate() end
  window(replace)
end)
