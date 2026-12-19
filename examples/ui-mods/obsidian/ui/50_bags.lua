-- The bags: Kite's items as a grid of icons or a table, sorted and searched, with what the game
-- says of each in its tooltip (game.item_info). In the Personal menu, or with no menu open when
-- the game could open it (game.personal_ready), a click uses an item (menu.act "use_item") and a
-- drop on the bin throws one away ("discard"); in a shop a click sells one ("sell"). Items drag
-- onto the action bar (online) and onto party frames (use on them). The key items (View > Key
-- items) are listed with what the game says of them and used on the game's Key Items page
-- (menu.act "use_key_item"). A right click locks an item, or unlocks it: a locked item shows a
-- padlock, and the game refuses to sell it, discard it, throw it away or in a Spring of Myst, trade
-- it or give it, whichever menu the player uses (menu.protect). The locks are the character's
-- (savedata.locks), locked again whenever a save loads.
-- API: game.items, game.key_items, game.item_info, input_text (hint), a window menu bar
-- (begin_menu_bar, begin_menu, menu_item), tables, drag and drop, menu.current, menu.act,
-- menu.protect, menu.protected (a padlock for any mod's lock), menu.protected_items, savedata.

local search = ""
local infos = {}

local function info(it)
  local k = it.category .. ":" .. it.id
  if infos[k] == nil then infos[k] = game.item_info(it.category, it.id) or false end
  return infos[k] or nil
end

local SORTS = { "Category", "Name", "Count", "Value" }

local function sorted_items()
  local list = {}
  local q = search:lower()
  for _, it in ipairs(game.items) do
    if it.category ~= 15 and (q == "" or it.name:lower():find(q, 1, true)) then
      list[#list + 1] = it
    end
  end
  local by = settings.bag_sort
  table.sort(list, function(a, b)
    if by == 2 and a.name ~= b.name then return a.name < b.name end
    if by == 3 and a.count ~= b.count then return a.count > b.count end
    if by == 4 then
      local va, vb = (info(a) or {}).sell_price or 0, (info(b) or {}).sell_price or 0
      if va ~= vb then return va > vb end
    end
    if a.category ~= b.category then return a.category < b.category end
    return a.id < b.id
  end)
  return list
end

-- Locks: savedata.locks["category:id"] = true, handed to the game with menu.protect.
local function locks()
  if type(savedata.locks) ~= "table" then savedata.locks = {} end
  return savedata.locks
end

local function relock()
  for _, it in ipairs(menu.protected_items()) do menu.unprotect(it) end
  for k, on in pairs(locks()) do
    local cat, id = tostring(k):match("^(%d+):(%d+)$")
    if on and cat then menu.protect({ category = tonumber(cat), id = tonumber(id) }) end
  end
end

local function locked(it)
  return locks()[it.category .. ":" .. it.id] == true
end

-- Locked by any loaded mod (menu.protected), not only this one: what the game will refuse.
function O.locked(it)
  return menu.protected(it)
end

local function toggle_lock(it)
  local k = it.category .. ":" .. it.id
  local on = not locked(it)
  locks()[k] = on or nil
  menu.protect(it, on)
  O.toast(it.name .. (on and ": locked (won't be sold, thrown away, traded or given)" or ": unlocked"), on and O.C.gold or O.C.dim)
end

-- A small padlock in a slot's corner.
local function padlock(dl, x, y, s)
  local w, h = 9 * s, 7 * s
  dl:rect(x + 2 * s, y, x + w - 2 * s, y + 5 * s, O.C.gold, 2 * s, 1.5 * s)
  dl:rect_filled(x, y + 4 * s, x + w, y + 4 * s + h, O.C.gold, 1 * s)
end

-- What a click on an item does where Kite is now; nil when nothing.
local function click_action()
  local m = menu.current()
  if not m then return game.personal_ready and "use" or nil end
  if m.id == "personal" then return "use" end
  if m.id == "shop" and (m.page == "sell" or settings.replace_menus) then return "sell" end
  return nil
end

local function act_on(it)
  local what = click_action()
  local ok, why
  if what == "use" then
    ok, why = menu.act("use_item", it)
  elseif what == "sell" then
    if O.locked(it) then
      O.toast(it.name .. (locked(it) and " is locked (right click to unlock)" or " is locked by another mod"), O.C.bad)
      return
    end
    ok, why = menu.act("sell", it, 1)
    if ok then O.toast("Sold " .. it.name, O.C.gold, "data_gold") end
  else
    O.toast("Items can't be used now (a menu, a scene or a battle); a shop's Sell page sells them", O.C.dim)
    return
  end
  if not ok then O.toast(it.name .. ": " .. why, O.C.bad) end
end

local function drag(it, size)
  if ui.begin_drag_source() then
    ui.set_drag_payload("item", it.category .. ":" .. it.id)
    O.icon_item(O.item_icon(it), size)
    ui.text(it.name)
    ui.end_drag_source()
  end
end

local function grid(list)
  local s = O.s
  local size = 38 * s
  local cols = 8
  ui.push_style_var("item_spacing", 3 * s, 3 * s)
  for i, it in ipairs(list) do
    ui.push_id(it.category * 1000 + it.id)
    local x, y = ui.cursor_screen_pos()
    local clicked = ui.invisible_button("##item", size, size)
    local hovered = ui.is_item_hovered()
    local rclick = ui.is_item_clicked(1)
    local dl = ui.draw_list()
    dl:image("icons/ui_slot.png", x, y, x + size, y + size)
    O.icon(dl, O.item_icon(it), x + 3 * s, y + 3 * s, x + size - 3 * s, y + size - 3 * s, it.usable == false and click_action() == "use" and 0xff808080 or nil)
    dl:image("icons/ui_gloss.png", x, y, x + size, y + size)
    if it.count and it.count > 1 then O.text(dl, x + size - 3 * s, y + size - 14 * s, O.C.text, tostring(it.count), 11, "right") end
    if O.locked(it) then padlock(dl, x + 3 * s, y + 3 * s, s) end
    if rclick then toggle_lock(it) end
    if hovered then
      dl:rect(x + 1, y + 1, x + size - 1, y + size - 1, settings.accent, 0, 2)
      O.item_tooltip(it.category, it.id, it.count)
    end
    if clicked then act_on(it) end
    drag(it, size)
    ui.pop_id()
    if i % cols ~= 0 and i < #list then ui.same_line() end
  end
  -- Empty slots to the end of the row, so the bag looks like a bag.
  local rest = (cols - #list % cols) % cols
  if #list > 0 and rest > 0 then ui.same_line() end
  for j = 1, rest do
    local x, y = ui.cursor_screen_pos()
    ui.draw_list():image("icons/ui_slot.png", x, y, x + size, y + size, 0x80ffffff)
    ui.dummy(size, size)
    if j < rest then ui.same_line() end
  end
  ui.pop_style_var()
end

local function list_view(list)
  local s = O.s
  if ui.begin_table("items", 4, { row_bg = true, borders = false, sizing_fixed = true }) then
    ui.table_setup_column("##icon", 22 * s)
    ui.table_setup_column("Item", 170 * s)
    ui.table_setup_column("Count", 44 * s)
    ui.table_setup_column("Value", 70 * s)
    ui.table_headers_row()
    for _, it in ipairs(list) do
      ui.push_id(it.category * 1000 + it.id)
      ui.table_next_row()
      ui.table_next_column()
      O.icon_item(O.item_icon(it), 18 * s)
      ui.table_next_column()
      if ui.selectable(it.name .. (O.locked(it) and "  (locked)" or "")) then act_on(it) end
      if ui.is_item_clicked(1) then toggle_lock(it) end
      if ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
      drag(it, 32 * s)
      ui.table_next_column()
      ui.text(tostring(it.count))
      ui.table_next_column()
      local inf = info(it)
      if inf and inf.sell_price and inf.sell_price > 0 then ui.text_colored(O.C.gold, O.short(inf.sell_price)) else ui.text_disabled("-") end
      ui.pop_id()
    end
    ui.end_table()
  end
end

-- The key items, as the game's Key Items page lists them (game.key_items: its pages in order), with
-- what the game says of each and Use (menu.act "use_key_item": the page moves to it and presses
-- OK, so that page must be open).
local function key_items()
  local s = O.s
  local list = game.key_items or {}
  O.header("Key items  (" .. #list .. ")")
  if #list == 0 then ui.text_disabled("None.") return end
  local m = menu.current()
  local page_open = m and m.id == "personal" and m.page == "key_items"
  ui.begin_child("##keys", 8 * 41 * s - 6 * s, math.min(#list, 6) * 26 * s + 4 * s)
  for i, k in ipairs(list) do
    ui.push_id(i)
    O.icon_item(O.item_icon(k), 20 * s, 20 * s, k.usable and nil or 0xff707070)
    ui.same_line()
    ui.text_colored(k.usable and O.C.text or O.C.dim, k.name .. (k.count > 1 and ("  x" .. k.count) or ""))
    if ui.is_item_hovered() and ui.begin_tooltip() then
      ui.text(k.name)
      for _, line in ipairs(k.description or {}) do ui.text_disabled(line) end
      ui.text_disabled(k.usable and "Usable now" or "Can't be used now")
      ui.end_tooltip()
    end
    if k.usable and page_open then
      ui.same_line()
      if ui.small_button("Use") then
        local ok, why = menu.act("use_key_item", k)
        if not ok then O.toast(k.name .. ": " .. why, O.C.bad) end
      end
    end
    ui.pop_id()
  end
  ui.end_child()
  if not page_open then ui.text_disabled("Use them on the Personal menu's Key Items page.") end
end

local function bags_window()
  local title = "Bags"
  local x, y = O.at(0.985, 0.93)
  ui.set_next_window_pos(x, y, "first", 1, 1)
  if O.begin(title, { auto_resize = true, menu_bar = true, no_collapse = true }) then
    if ui.begin_menu_bar() then
      if ui.begin_menu("Sort") then
        for i, name in ipairs(SORTS) do
          if ui.menu_item(name, nil, settings.bag_sort == i) then settings.bag_sort = i end
        end
        ui.end_menu()
      end
      if ui.begin_menu("View") then
        if ui.menu_item("Grid", nil, settings.bag_view == 1) then settings.bag_view = 1 end
        if ui.menu_item("List", nil, settings.bag_view == 2) then settings.bag_view = 2 end
        ui.separator()
        local c, v = ui.menu_item("Key items", nil, settings.bag_keys)
        if c then settings.bag_keys = v end
        ui.end_menu()
      end
      if ui.menu_item("Close") then O.open.bags = false end
      ui.end_menu_bar()
    end
    local s = O.s
    ui.set_next_item_width(8 * 41 * s - 6 * s)
    local _
    _, search = ui.input_text("##search", search, 40, { hint = "Search" })
    local list = sorted_items()
    if settings.bag_view == 1 then grid(list) else list_view(list) end
    if #list == 0 then ui.text_disabled(search ~= "" and "Nothing matches." or "The bags are empty.") end
    if settings.bag_keys then key_items() end
    -- The footer: gold, what a click does here, and the bin.
    ui.separator()
    local p = game.player
    local dl = ui.draw_list()
    local fx, fy = ui.cursor_screen_pos()
    O.icon(dl, "data_gold", fx, fy, fx + 16 * s, fy + 16 * s)
    O.text(dl, fx + 20 * s, fy + 1, O.C.gold, O.short(p and p.gold or 0) .. " GP", 13)
    local what = click_action()
    O.text(dl, fx + 110 * s, fy + 1, O.C.dim, what == "use" and "Click: use" or what == "sell" and "Click: sell one" or "", 12)
    ui.dummy(1, 18 * s)
    ui.same_line(8 * 41 * s - 70 * s)
    O.button("##bin", "Discard", 70 * s, 20 * s)
    if ui.is_item_hovered() then ui.tooltip("Drop an item here to throw one away (a locked one stays)") end
    if ui.begin_drop_target() then
      local item = ui.accept_drop("item")
      if item then
        local cat, id = item:match("(%d+):(%d+)")
        local ok, why = menu.act("discard", { category = tonumber(cat), id = tonumber(id) }, 1)
        if not ok then O.toast("Discard: " .. why, O.C.bad) end
      end
      ui.end_drop_target()
    end
  end
  O.finish()
end

settings.default{ bag_keys = false }

on("frame", function()
  if not O.in_world() then return end
  if O.open.bags then bags_window() end
end)

on("area", function() infos = {} end)
on("save_loaded", relock)
relock() -- (loaded after the save, or reloaded)
