-- A trade is assembled locally, then submitted once with up to three stacks.
local I = A.interactions

local function label(item, n)
  return n .. " x " .. (item.name or (A.item_info(item.category, item.id) or {}).name or "Unknown")
end

local function fixed(offer)
  local give, lines = {}, {}
  for _, want in ipairs(offer.wants) do
    give[#give + 1] = { want, want.count }
    lines[#lines + 1] = label(want, want.count)
    local count = I.owned(game.trade.items, want)
    local ok = count >= want.count and not menu.protected(want)
    I.line(lines[#lines], "Own " .. count, ok and A.C.text or A.C.bad)
  end
  return give, lines
end

local function bargain(offer, tooltip)
  local s, state = A.s, I.state
  local give, lines, worth = {}, {}, 0
  for index, item in ipairs(game.trade.items) do
    local n = state.offer[index] or 0
    if n > 0 then
      give[#give + 1] = { item, n }
      lines[#lines + 1] = label(item, n)
      worth = worth + item.worth * n
    end
  end
  local controls = 68 * s
  I.list("mine", game.trade.items, 7, function(it, index, width)
    local n = state.offer[index] or 0
    local locked = not it.count or A.same_item(it, offer) or menu.protected(it) or it.category == 15
    local note = locked and "Unavailable" or n .. "/" .. it.count .. "   " .. it.worth
    local picked = I.row(width - controls, it.name or "Unknown", note, n > 0, locked, it, nil, tooltip)
    local adjust = ui.is_item_focused() and ui.category_step() or 0
    ui.same_line(0, 4 * s)
    ui.begin_group(0, not A.controller())
    if A.button("##less", "-", 30 * s, 30 * s) or adjust < 0 then state.offer[index] = math.max(0, n - 1) end
    ui.same_line(0, 4 * s)
    if (A.button("##more", "+", 30 * s, 30 * s) or picked or adjust > 0) and not locked then
      if n == 0 and #give >= 3 then A.toast("Up to three different items", A.C.dim)
      else state.offer[index] = math.min(it.count, n + 1) end
    end
    ui.end_group()
  end, 245 * s + controls)
  I.shoulders = "Quantity"
  I.line("Offer value", worth .. " / " .. offer.worth, worth >= offer.worth and A.C.good or A.C.number)
  return give, lines
end

function I.trade()
  local tr, state = game.trade, I.state
  return I.panel("Trade", 656, 498, function()
    local s = A.s
    local left = ui.window_pos()
    local right = left + ui.window_size()
    local function tooltip(item, x, y)
      if not A.item_info(item.category, item.id) then return end
      local w, h = ui.display_size()
      local scale = math.min(A.k(), w / 1280, h / 720)
      local gap, minimum = 6 * scale, 152 * scale
      local room_left, room_right = left - 2 * gap, w - right - 2 * gap
      local on_left = x < (left + right) / 2
      if (on_left and room_left or room_right) < minimum and math.max(room_left, room_right) >= minimum then
        on_left = room_left > room_right
      end
      local width = math.max(minimum, math.min(312 * scale, on_left and room_left or room_right))
      local edge = on_left and math.max(width + gap, left - gap) or math.min(w - width - gap, right + gap)
      ui.set_next_window_pos(edge, y, "always", on_left and 1 or 0, y / h)
      ui.set_next_window_size(width, 0)
      if ui.begin_tooltip() then
        ui.push_font(settings.font, 14 * scale)
        ui.push_text_wrap()
        A.item_body(item.category, item.id, item.count)
        A.tip_end()
      end
    end
    I.line(tr.partner.name, tr.fixed and "Requested items" or "Quantity   /   Unit value")
    I.list("offers", tr.offers, 7, function(it, index, width)
      local note = "x" .. it.count .. (it.worth and "    " .. it.worth or "")
      if I.row(width, it.name, note, state.index == index, false, it, nil, tooltip) then
        state.index, state.offer = index, {}
        if A.controller() and not tr.fixed then state.enter = "mine" end
      end
    end, 288 * s)
    ui.same_line(0, 14 * s)
    ui.begin_group(320 * s)
    local item = tr.offers[state.index or 0]
    if item then
      input.navigate()
      local give, lines
      if tr.fixed then give, lines = fixed(item) else give, lines = bargain(item, tooltip) end
      if #give > 0 then
        if A.button("##trade", "Trade", 110 * s, 30 * s, { selected = true }) then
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
