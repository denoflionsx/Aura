-- Shared controls for the interactions dispatched by 69_menus.lua.
local I = {}
A.interactions = I
settings.default{ interactions = true }

function I.step(ok, reason)
  if not ok then A.toast(reason or "Not available", A.C.bad) end
end

function A.bag_capacity()
  local used = #game.items
  return "Bag " .. used .. " / 40", A.capacity_color(used, 40)
end

function I.line(text, note, color, note_color)
  local s, dl = A.s, ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local w = ui.content_region_avail()
  if note then
    A.text(dl, x + w, y, note_color or A.C.number, note, 14, "right", true)
    w = w - A.width(note, 14 * s) - 10 * s
  end
  A.text(dl, x, y, color or A.C.cyan, A.fit(text, w, 14), 14, nil, true)
  ui.dummy(1, 19 * s)
end

-- Pin item details outside the sheet, including when the pointer is over a price.
local function item_tip(item, x, y)
  if not A.item_info(item.category, item.id) then return end
  local w, h = ui.display_size()
  local scale = math.min(A.k(), w / 1280, h / 720)
  local gap, minimum = 6 * scale, 152 * scale
  local room_left, room_right = I.left - 2 * gap, w - I.right - 2 * gap
  local on_left = x < (I.left + I.right) / 2
  if (on_left and room_left or room_right) < minimum then on_left = room_left > room_right end
  local width = math.max(minimum, math.min(312 * scale, on_left and room_left or room_right))
  local edge = on_left and math.max(width + gap, I.left - gap) or math.min(w - width - gap, I.right + gap)
  ui.set_next_window_pos(edge, y, "always", on_left and 1 or 0, y / h)
  ui.set_next_window_size(width, 0)
  if ui.begin_tooltip() then
    ui.push_font(settings.font, 14 * scale)
    ui.push_text_wrap()
    A.item_body(item.category, item.id, I.owned(game.items, item))
    A.tip_end()
  end
end

function I.row(w, label, note, selected, disabled, item, color)
  local s, dl = A.s, ui.draw_list()
  local clicked, over, x, y
  if I.state.ask then
    x, y = ui.cursor_screen_pos()
    ui.dummy(w, 30 * s)
    if selected then A.cursor(dl, x, y, x + w, y + 30 * s, 0.5) end
  else
    clicked, over, x, y = A.row("##entry", w, 30 * s, selected)
  end
  local right = x + w - 8 * s
  x = x + 8 * s
  if item then
    A.item_icon(dl, item.category, x, y + 3 * s, x + 24 * s, y + 27 * s)
    x = x + 30 * s
  end
  if note then
    A.text(dl, right, y + 7 * s, disabled and A.C.dim or A.C.number, note, 13, "right", true)
    right = right - A.width(note, 13 * s) - 8 * s
  end
  local shown = A.fit(label, math.max(1, right - x), 14)
  A.text(dl, x, y + 6 * s, disabled and A.C.faint or color or A.C.text, shown, 14, nil, true)
  if over then
    if item then item_tip(item, x, y + 15 * s)
    elseif shown ~= label then ui.tooltip(label) end
  end
  return clicked and not disabled
end

-- alone: nothing beside the list to select, so Up from the footer's far side reaches it too.
function I.list(id, items, rows, draw, width, alone)
  local state = I.state
  width = width or ui.content_region_avail()
  ui.begin_group(alone and 0 or width, not state.ask)
  if #items == 0 then
    ui.text_disabled("Nothing here")
    ui.dummy(width, 1)
  else
    I.long = I.long or #items > rows
    local target = state.enter == id and (state.target or 1) or state.reset and 0 or nil
    if state.enter == id then state.enter, state.target = nil, nil end
    state.reset = nil
    local wrap = id == "cards" or id == "files" or id == "list" and (not I.shoulders or A.controller())
    A.scroll(id, items, width, math.min(#items, rows), draw, target, nil, wrap)
  end
  ui.end_group()
end

function I.ask(title, detail, action, ...)
  local ok, reason = menu.can(action, ...)
  if not ok then I.step(ok, reason); return end
  I.state.ask = { title = title, detail = detail, action = action, args = { ... }, focus = true }
  input.navigate()
end

function I.back()
  local state = I.state
  if not state then return false end
  if state.pending then return true end
  if state.ask then
    state.ask = nil
    state.restore = true
  elseif state.offer then
    state.enter, state.target = "offers", state.index
    state.index, state.offer = nil, nil
  else
    return false
  end
  return true
end

local function original()
  if ui.menu_item("Original menu") then I.original = true end
end

function I.panel(title, width, height, draw)
  local state, ask = I.state, I.state.ask
  local shown = A.sheet(title, width, height)
  if shown then
    local s = A.s
    I.left = ui.window_pos()
    I.right = I.left + ui.window_size()
    I.shoulders, I.long = nil, nil
    if not ask or ask.action ~= "save" then draw(ask ~= nil) end
    A.context["Aero: " .. title] = not state.ask and original or nil
    if ask then
      input.navigate()
      I.line(ask.title, nil, A.C.number)
      ui.text_wrapped(ask.detail)
      -- Keep Confirm clear of Back and Close when the buttons switch.
      A.footer({ { "Esc", "cancel", "Cancel" } }, 380 * s)
      if ask.focus then
        ui.focus_next()
        ask.focus = nil
      end
      if A.button("##cancel", "Cancel", 100 * s, 28 * s, { disabled = state.pending }) then I.back() end
      ui.same_line()
      if A.button("##accept", state.pending and "Working..." or "Confirm", 108 * s, 28 * s, { primary = true, disabled = state.pending }) then
        if A.act(ask.action, table.unpack(ask.args)) then state.pending = ask.action else I.back() end
      end
    else
      local mouse = input.last_device() == "mouse"
      local hints = { { mouse and "Click" or "Enter", "ok", "Choose" } }
      if I.long then hints[#hints + 1] = { width >= 500 and "PgUp/PgDn" or nil, { "left", "right" }, "Page" } end
      if not (I.long and I.shoulders) then hints[#hints + 1] = { mouse and "Right click" or "Esc", "r3", (mouse or A.pad()) and "Menu" or "Back" } end
      if I.shoulders then hints[#hints + 1] = { "Q/E", { "l1", "r1" }, I.shoulders } end
      A.footer(hints, 148 * s)
      if game.box then
        if A.button("##leave", "Leave the find", 148 * s, 28 * s) then
          I.ask("Leave the find?", game.box.item.name .. " will be left behind.", "box_leave")
        end
      else
        if A.button("##back", "Back", 70 * s, 28 * s) and not I.back() then I.step(menu.back()) end
        ui.same_line()
        if A.button("##close", "Close", 70 * s, 28 * s) then menu.close() end
      end
    end
  end
  A.finish()
  return shown
end

function I.owned(list, item)
  for _, entry in ipairs(list) do
    if A.same_item(entry, item) then return entry.count or 0 end
  end
  return 0
end

-- Every transfer starts with a row selection. Confirm shows the exact stack and price.
local verbs = { buy = "Buy", sell = "Sell", deposit = "Deposit", withdraw = "Withdraw",
                present = "Give", grunty_feed = "Feed", box_take = "Discard" }
local traits = { "size", "smell", "crooked", "cruel", "iq", "pure" }

local function growth(g, item, n)
  local parts = {}
  for _, k in ipairs(traits) do
    local delta = item and item.effects[k] * n or 0
    parts[#parts + 1] = k .. " " .. g.traits[k] .. (delta ~= 0 and string.format(" (%+d)", delta) or "")
  end
  return table.concat(parts, "   ")
end

function I.inventory(action)
  local stock = action == "buy" and game.shop.items or action == "withdraw" and game.storage.items
      or action == "grunty_feed" and game.grunty.foods or game.items
  local verb, state = verbs[action], I.state
  local gold = game.player and game.player.gold or 0
  local shop = action == "buy" or action == "sell"
  local box, grunty = action == "box_take", action == "grunty_feed"
  local title = box and "Bag full" or grunty and "Feed Grunty" or action == "present" and "Present" or verb
  return I.panel(title, 566, 536, function(locked)
    local s = A.s
    local bag, color = A.bag_capacity()
    if box then I.line("Make room for " .. game.box.item.name, bag, nil, color)
    elseif grunty then I.line(game.grunty.name, "Lv " .. game.grunty.level .. "    Eaten " .. game.grunty.eaten)
    elseif shop then I.line("Merchant    /    " .. game.shop.kind .. "      " .. A.short(gold) .. " GP", bag, nil, color)
    elseif game.storage then
      local used, limit = #game.storage.items, game.storage.capacity
      I.line("Storage " .. used .. " / " .. limit, bag, A.capacity_color(used, limit), color)
    else I.line("Choose a present for your party member", bag, nil, color) end
    local function price(item)
      if action == "buy" then return item.price end
      if action == "sell" then return (A.item_info(item.category, item.id) or {}).sell_price or 0 end
    end
    local sort = action == "buy" and "buy" or "stock"
    local items = stock
    if not grunty then
      I.shoulders = "Category"
      local filter = A.categories(A.bag_filters, state.filter or 1, 386 * s, locked)
      ui.same_line(0, 8 * s)
      if A.sort_picker(sort, locked) then state.reset = true end
      if filter ~= state.filter then
        state.filter, state.item, state.reset = filter, nil, true
      end
      items = A.filtered_items(stock, filter, sort)
    end
    -- A transfer can reorder a quantity-sorted list or remove the whole stack.
    if state.item and not locked then
      local row
      for index, item in ipairs(items) do
        if A.same_item(item, state.item) then row = index break end
      end
      if row ~= state.index or state.reset or state.restore then
        state.enter, state.target = "stock", row or math.min(state.index, #items)
      end
      state.index, state.item = row, items[row]
      state.restore = nil
    end
    local picked
    I.list("stock", items, 9, function(it, index, width)
      local unit = price(it)
      local count = stock == game.items and it.count or I.owned(game.items, it)
      local note = grunty and "x" .. it.count or "Bag " .. count .. " / 99"
      if unit then note = unit .. " GP    " .. note end
      if game.storage then
        local stored = action == "withdraw" and it.count or I.owned(game.storage.items, it)
        note = note .. "    Stored " .. stored .. " / 99"
      end
      local ok, reason = menu.can(action, it, 1)
      if not ok then note = reason .. "    " .. note end
      if I.row(width, it.name, note, A.same_item(state.item, it), not ok, it) then
        state.item, state.index, state.n = it, index, 1
        picked = input.last_device() ~= "mouse"
      end
    end)
    if locked then return end
    local it = state.item
    if not it then
      if grunty then I.line(growth(game.grunty)) end
      return
    end
    local unit = price(it)
    local ok, reason = menu.can(action, it, 1)
    local max = action == "buy" and 99 or it.count
    if action == "buy" or action == "withdraw" then max = math.min(max, 99 - I.owned(game.items, it)) end
    if action == "deposit" then max = math.min(max, 99 - I.owned(game.storage.items, it)) end
    if action == "buy" and unit > 0 then max = math.min(max, gold // unit) end
    if not ok or max <= 0 then
      I.line(it.name, reason or "Full", nil, A.C.bad)
      return
    end
    state.n = box and it.count or math.max(1, math.min(max, state.n))
    local n = state.n
    local total = unit and (unit * n) .. " GP" or nil
    local owned = I.owned(game.items, it)
    local incoming = action == "buy" or action == "withdraw"
    local preview = "Bag " .. owned .. (incoming and " + " or " - ") .. n .. " = " .. (incoming and owned + n or owned - n)
    I.line(it.name, total and total .. "    " .. preview or preview)
    if not box then
      if grunty then I.line(growth(game.grunty, it, n)) end
      if A.button("##less", "-", 35 * s, 30 * s, { disabled = n <= 1 }) then state.n = n - 1 end
      ui.same_line()
      ui.text(string.format("x%2d / %d", n, max))
      ui.same_line()
      if A.button("##more", "+", 35 * s, 30 * s, { disabled = n >= max }) then state.n = n + 1 end
      ui.same_line()
      if A.button("##max", "Max", 55 * s, 30 * s, { disabled = n >= max }) then state.n = max end
      ui.same_line()
    end
    if picked then ui.focus_next() end
    if A.button("##apply", verb, 148 * s, 30 * s, { primary = true }) then
      local prompt = verb .. " " .. n .. " x " .. it.name .. "?"
      local detail = box and "All of this stack will be lost. Take " .. game.box.item.name .. " instead."
          or total and total .. " total" or grunty and growth(game.grunty, it, n)
          or action == "present" and "Give this to your party member." or action == "deposit" and "Move to storage." or "Move to your bag."
      I.ask(prompt, detail, action, it, n)
    end
  end)
end
