-- Trades and presents, in Obsidian's look. A trade (game.trade): the partner's offers on the left,
-- Kite's items on the right with what each is worth to them; pick an offer, click items to put
-- them in (again for more, right-click to take one back), and a bar shows the offer's worth against
-- what's given (a fixed trade lists the items it wants); Trade asks, then trades (menu.act "trade").
-- A present (the present page): Kite's items and a count; a click asks, then gives (menu.act
-- "present"). The game's notices and the partner's reply come as dialogs after.
-- API: game.trade (offers, items, worth, wants, fixed, partner), menu.act("trade"/"present"),
-- menu.current, ui.is_item_clicked.

local want = nil     -- the offer picked (its category:id)
local give = {}      -- { { item, count }, ... }, up to three kinds
local asking = false
local present_count, present_item = 1, nil

local function key(it) return it.category .. ":" .. it.id end

local function given_worth(tr)
  local w = 0
  for _, g in ipairs(give) do
    if not (want and key(g[1]) == want) then w = w + g[1].worth * g[2] end
  end
  return w
end

local function add(it, n)
  for i, g in ipairs(give) do
    if key(g[1]) == key(it) then
      g[2] = math.max(0, math.min(it.count, g[2] + n))
      if g[2] == 0 then table.remove(give, i) end
      return
    end
  end
  if n > 0 and #give < 3 then give[#give + 1] = { it, 1 } end
end

local function trade_window(tr)
  local title = "Trade"
  local x, y = O.at(0.5, 0.42)
  ui.set_next_window_pos(x, y, "first", 0.5, 0.5)
  ui.set_next_window_size(560 * O.k(title), 400 * O.k(title), "first")
  if O.begin(title, { no_collapse = true }) then
    local s = O.s
    ui.text("Trading with")
    ui.same_line()
    ui.text_colored(settings.accent, tr.partner.name)
    -- Their offers.
    ui.begin_group()
    ui.text_colored(O.C.dim, "They offer")
    if ui.begin_child("##offers", 250 * s, 210 * s) then
      for _, o in ipairs(tr.offers) do
        ui.push_id("o" .. key(o))
        O.icon_item(O.item_icon(o), 18 * s)
        ui.same_line()
        local label = o.name .. (o.count > 1 and ("  x" .. o.count) or "") .. (o.worth and ("   " .. O.short(o.worth)) or "")
        if ui.selectable(label, want == key(o)) then want = key(o); asking = false end
        if ui.is_item_hovered() then O.item_tooltip(o.category, o.id, o.count) end
        ui.pop_id()
      end
    end
    ui.end_child()
    ui.end_group()
    ui.same_line()
    -- Kite's items, worth to them; a click puts one in, a right-click takes one back.
    ui.begin_group()
    ui.text_colored(O.C.dim, "Kite gives (click, right-click)")
    if ui.begin_child("##mine", 270 * s, 210 * s) then
      for _, it in ipairs(tr.items) do
        ui.push_id("m" .. key(it))
        O.icon_item(O.item_icon(it), 18 * s)
        ui.same_line()
        local in_offer = 0
        for _, g in ipairs(give) do if key(g[1]) == key(it) then in_offer = g[2] end end
        local label = (it.name or "?") .. "  x" .. (it.count or 0) .. "   " .. O.short(it.worth) .. (in_offer > 0 and ("   [" .. in_offer .. "]") or "")
        if ui.selectable(label, in_offer > 0) then add(it, 1); asking = false end
        if ui.is_item_clicked(1) then add(it, -1); asking = false end
        if ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
        ui.pop_id()
      end
    end
    ui.end_child()
    ui.end_group()
    -- What it comes to.
    local offer
    for _, o in ipairs(tr.offers) do if key(o) == want then offer = o end end
    if not offer then
      ui.text_disabled("Pick what they offer, then what Kite gives.")
    elseif tr.fixed then
      local parts = {}
      for _, w in ipairs(offer.wants or {}) do
        local name = "?"
        for _, it in ipairs(tr.items) do if it.category == w.category and it.id == w.id then name = it.name end end
        parts[#parts + 1] = w.count .. " " .. name
      end
      ui.text("They want: " .. (#parts > 0 and table.concat(parts, ", ") or "nothing"))
    else
      local got = given_worth(tr)
      ui.progress(math.min(1, got / math.max(1, offer.worth)), 300 * s, 16 * s, O.short(got) .. " / " .. O.short(offer.worth),
        got >= offer.worth and O.C.good or settings.accent, O.C.bg_dark)
      ui.same_line()
      ui.text_colored(got >= offer.worth and O.C.good or O.C.dim, got >= offer.worth and "Enough" or "Not enough yet")
    end
    if offer and #give > 0 then
      if asking then
        ui.text_colored(O.C.gold, "Trade for " .. offer.name .. "?")
        ui.same_line()
        if ui.small_button("Yes") then
          local list = {}
          for _, g in ipairs(give) do list[#list + 1] = { g[1], g[2] } end
          local ok, why = menu.act("trade", offer, list)
          if ok then give = {}; want = nil else O.toast("Trade: " .. why, O.C.bad) end
          asking = false
        end
        ui.same_line()
        if ui.small_button("No") then asking = false end
      elseif O.button("##trade", "Trade", 90 * s, 22 * s) then
        asking = true
      end
      ui.same_line()
      if ui.small_button("Clear") then give = {} end
    end
  end
  O.finish()
end

local function present_window()
  local title = "Present"
  local x, y = O.at(0.03, 0.08)
  ui.set_next_window_pos(x, y, "first")
  ui.set_next_window_size(320 * O.k(title), 380 * O.k(title), "first")
  if O.begin(title, { no_collapse = true }) then
    local s = O.s
    ui.text_disabled("A present for a party member")
    if ui.begin_child("##items", 0, -60 * s) then
      for _, it in ipairs(game.items) do
        ui.push_id(key(it))
        O.icon_item(O.item_icon(it), 18 * s)
        ui.same_line()
        if ui.selectable(it.name .. "  x" .. it.count, present_item and key(present_item) == key(it)) then present_item = it end
        if ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
        ui.pop_id()
      end
    end
    ui.end_child()
    if present_item then
      local _
      ui.set_next_item_width(140 * s)
      _, present_count = ui.slider_int("How many", present_count, 1, math.max(1, present_item.count))
      if O.button("##give", "Give " .. present_count .. " " .. present_item.name, 220 * s, 22 * s) then
        local ok, why = menu.act("present", present_item, present_count)
        if not ok then O.toast("Present: " .. why, O.C.bad) end
        present_item = nil
      end
    end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() then return end
  local tr = game.trade
  if settings.trade_window and tr then trade_window(tr); O.menu_window("trade") else asking = false end
  if not tr then want = nil; give = {} end
  local m = menu.current()
  if settings.trade_window and m and m.id == "trade" and m.page == "present" then present_window(); O.menu_window("trade") end
end)
