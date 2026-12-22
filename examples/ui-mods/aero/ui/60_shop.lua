-- Shared controls for the interactions dispatched by 69_menus.lua.
local I = {}
A.interactions = I
settings.default{ interactions = true }

function I.step(ok, reason)
  if not ok then A.toast(reason or "Not available", A.C.bad) end
end

function I.line(text, note, color)
  local s, dl = A.s, ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local w = ui.content_region_avail()
  if note then
    A.text(dl, x + w, y, A.C.number, note, 14, "right", true)
    w = w - A.width(note, 14 * s) - 10 * s
  end
  A.text(dl, x, y, color or A.C.cyan, A.fit(text, w, 14), 14, nil, true)
  ui.dummy(1, 19 * s)
end

function I.row(w, label, note, selected, disabled, item, color, tooltip)
  local s, dl = A.s, ui.draw_list()
  local clicked, over, x, y = A.row("##entry", w, 30 * s, selected)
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
    if tooltip then tooltip(item, x, y + 15 * s)
    elseif item then A.item_tooltip(item.category, item.id, item.count)
    elseif shown ~= label then ui.tooltip(label) end
  end
  return clicked and not disabled
end

function I.list(id, items, rows, draw, width)
  local state = I.state
  width = width or ui.content_region_avail()
  ui.begin_group(width)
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
  I.state.ask = { title = title, detail = detail, action = action, args = { ... } }
end

function I.back()
  local state = I.state
  if not state then return false end
  if state.ask then
    state.ask = nil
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
  local ask = I.state.ask
  local shown = A.sheet(ask and "Confirm" or title, ask and 500 or width, ask and 228 or height)
  if shown then
    local s = A.s
    if ask then
      input.navigate()
      I.line(ask.title, nil, A.C.number)
      ui.text_wrapped(ask.detail)
      A.footer({ { nil, "dpad", "Move" } }, 225 * s)
      if A.button("##cancel", "Cancel", 100 * s, 28 * s) then I.state.ask = nil end
      ui.same_line()
      if A.button("##accept", "Confirm", 108 * s, 28 * s, { color = A.C.number }) then
        I.state.ask = nil
        if A.act(ask.action, table.unpack(ask.args)) then I.state.pending = ask.action end
      end
    else
      I.shoulders, I.long = nil, nil
      draw()
      A.context["Aero: " .. title] = original
      local hints = { { "Click", "ok", "Choose" } }
      if I.long then hints[#hints + 1] = { nil, { "left", "right" }, "Page" } end
      if not (I.long and I.shoulders) then hints[#hints + 1] = { "Right click", "r3", "Menu" } end
      if I.shoulders then hints[#hints + 1] = { nil, { "l1", "r1" }, I.shoulders } end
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
  return I.panel(title, 566, 536, function()
    local s = A.s
    if box then I.line("Make room for " .. game.box.item.name, "Bag full")
    elseif grunty then I.line(game.grunty.name, "Lv " .. game.grunty.level .. "    Eaten " .. game.grunty.eaten)
    elseif shop then I.line("Merchant    /    " .. game.shop.kind, A.short(gold) .. " GP")
    elseif game.storage then I.line("Storage", #game.storage.items .. " / " .. game.storage.capacity .. " stored")
    else I.line("Choose a present for your party member") end
    local function price(item)
      if action == "buy" then return item.price end
      if action == "sell" then return (A.item_info(item.category, item.id) or {}).sell_price or 0 end
    end
    local sort = action == "buy" and "buy" or "stock"
    local items = stock
    if not grunty then
      I.shoulders = "Category"
      local filter = A.categories(A.bag_filters, state.filter or 1, 386 * s)
      ui.same_line(0, 8 * s)
      if A.sort_picker(sort) or filter ~= state.filter then
        state.filter, state.index, state.n, state.reset = filter, nil, 1, true
      end
      items = A.filtered_items(stock, filter, sort)
    end
    -- Reveal the selected row when the quantity controls take two rows of space.
    local selected = items[state.index or 0]
    local picked = state.enter == "stock" and input.last_device() ~= "mouse"
    I.list("stock", items, selected and 9 or 11, function(it, index, width)
      local unit = price(it)
      local count = action == "buy" and I.owned(game.items, it) or it.count
      local note = (unit and unit .. " GP    " or "") .. (action == "buy" and "Own " or "x") .. count
      local ok, reason = menu.can(action, it, 1)
      if not ok then note = reason end
      if I.row(width, it.name, note, state.index == index, not ok, it) then
        state.index, state.n = index, 1
        state.enter, state.target = "stock", index
      end
    end)
    if not selected then
      if grunty then I.line(growth(game.grunty)) end
      return
    end
    local it = items[state.index]
    local unit = price(it)
    local max = action == "buy" and 99 or it.count
    if action == "buy" or action == "withdraw" then max = math.min(max, 99 - I.owned(game.items, it)) end
    if action == "deposit" then max = math.min(max, 99 - I.owned(game.storage.items, it)) end
    if action == "buy" and unit > 0 then max = math.min(max, gold // unit) end
    state.n = box and it.count or math.max(1, math.min(max, state.n))
    local n = state.n
    local total = unit and (unit * n) .. " GP" or nil
    I.line(it.name, total or "x" .. n)
    if not box then
      if grunty then I.line(growth(game.grunty, it, n)) end
      if A.button("##less", "-", 35 * s, 30 * s) then state.n = math.max(1, n - 1) end
      ui.same_line()
      ui.text("x" .. n)
      ui.same_line()
      if A.button("##more", "+", 35 * s, 30 * s) then state.n = math.min(max, n + 1) end
      ui.same_line()
      if A.button("##max", "Max", 55 * s, 30 * s) then state.n = max end
      ui.same_line()
    end
    if picked and max > 0 then ui.focus_next() end
    if max <= 0 then ui.text_colored(A.C.bad, action == "buy" and unit > gold and "Not enough GP" or "Full")
    elseif A.button("##apply", verb, 148 * s, 30 * s, { selected = true }) then
      local prompt = verb .. " " .. n .. " x " .. it.name .. "?"
      local detail = box and "All of this stack will be lost. Take " .. game.box.item.name .. " instead."
          or total and total .. " total" or grunty and growth(game.grunty, it, n)
          or action == "present" and "Give this to your party member." or action == "deposit" and "Move to storage." or "Move to your bag."
      I.ask(prompt, detail, action, it, n)
    end
  end)
end
