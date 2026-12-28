-- A trade is assembled locally, then submitted once with up to three stacks.
local I = A.interactions

local function label(item, n)
  return n .. " x " .. (item.name or (A.item_info(item.category, item.id) or {}).name or "Unknown")
end

local function selection(tr, selected)
  local item = tr.offers[selected or 0]
  if not item or not tr.fixed then return item end
  local give = {}
  for index, want in ipairs(item.wants) do give[index] = { want, want.count } end
  return item, give, menu.can("trade", item, give)
end

local function fixed(offer)
  local lines = {}
  for _, want in ipairs(offer.wants) do
    lines[#lines + 1] = label(want, want.count)
    local count = I.owned(game.trade.items, want)
    local ok = count >= want.count and not menu.protected(want)
    I.line(lines[#lines], "Own " .. count, ok and A.C.text or A.C.bad)
  end
  return lines
end

local function item_key(item)
  return item.category .. ":" .. item.id
end

local function bargain(offer, locked)
  local s, state = A.s, I.state
  local give, lines, worth = {}, {}, 0
  for _, item in ipairs(game.trade.items) do
    local n = math.min(state.offer[item_key(item)] or 0, item.count or 0)
    if n > 0 then
      give[#give + 1] = { item, n }
      lines[#lines + 1] = label(item, n)
      worth = worth + item.worth * n
    end
  end
  local controls = 68 * s
  I.list("mine", game.trade.items, 7, function(it, _, width)
    local key = item_key(it)
    local n = math.min(state.offer[key] or 0, it.count or 0)
    local unavailable = not it.count or A.same_item(it, offer) or menu.protected(it) or it.category == 15
    local note = unavailable and "Unavailable" or n .. "/" .. it.count .. "   " .. it.worth
    local picked = I.row(width - controls, it.name or "Unknown", note, n > 0, unavailable, it)
    local adjust = not locked and ui.is_item_focused() and ui.category_step() or 0
    ui.same_line(0, 4 * s)
    ui.begin_group(0, not A.controller())
    if A.button("##less", "-", 30 * s, 30 * s, { disabled = locked or n == 0 }) or adjust < 0 and n > 0 then
      state.offer[key] = n - 1
    end
    ui.same_line(0, 4 * s)
    local limit = n == 0 and #give >= 3
    local full = unavailable or n >= it.count
    local more = A.button("##more", "+", 30 * s, 30 * s, { disabled = locked or full or limit })
    if more or not full and (picked or adjust > 0) then
      if limit then A.toast("Up to three different items", A.C.dim)
      else state.offer[key] = n + 1 end
    end
    ui.end_group()
  end, 245 * s + controls)
  I.shoulders = "Quantity"
  I.line("Offer value", worth .. " / " .. offer.worth, worth >= offer.worth and A.C.good or A.C.number)
  return give, lines, worth >= offer.worth and menu.can("trade", offer, give)
end

function I.trade()
  local tr, state = game.trade, I.state
  return I.panel("Trade", 656, 498, function(locked)
    local s = A.s
    local bag, color = A.bag_capacity()
    local item, give, ready = selection(tr, state.index)
    local beside = item and (ready or not tr.fixed and #tr.items > 0)
    I.line(tr.partner.name .. (tr.fixed and "    Requested items" or "    Quantity   /   Unit value"), bag, nil, color)
    I.list("offers", tr.offers, 7, function(it, index, width)
      local note = "x" .. it.count .. (it.worth and "    " .. it.worth or "")
      if I.row(width, it.name, note, state.index == index, false, it) then
        if state.index ~= index then
          state.index, state.offer = index, {}
          item, give, ready = selection(tr, index)
        end
        if input.last_device() ~= "mouse" and not tr.fixed then state.enter = "mine" end
      end
    end, 288 * s, not beside)
    ui.same_line(0, 14 * s)
    ui.begin_group(320 * s)
    if item then
      input.navigate()
      local lines
      if tr.fixed then lines = fixed(item) else give, lines, ready = bargain(item, locked) end
      if not locked and #give > 0 then
        if state.restore and ready then ui.focus_next() end
        state.restore = nil
        if A.button("##trade", "Trade", 110 * s, 30 * s, { primary = true, disabled = not ready }) then
          I.ask("Receive " .. label(item, item.count) .. "?", "Give " .. table.concat(lines, ", "), "trade", item, give)
        end
        if not tr.fixed then
          ui.same_line()
          if A.button("##clear", "Clear", 90 * s, 30 * s) then state.offer = {} end
        end
      end
    else
      ui.text_disabled("Choose what you want.")
    end
    ui.end_group()
  end)
end
