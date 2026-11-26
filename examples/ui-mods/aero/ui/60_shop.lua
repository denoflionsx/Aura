-- A Buy/Sell panel beside the game's shop; counts step with buttons (pad-friendly).

local S = { tab = 1, n = {}, page = 1 }

local function trade(verb, item, n)
  local ok, why = menu.act(verb:lower(), item, n)
  if not ok then A.toast(verb .. ": " .. why, A.C.bad) end -- (done: 80_alerts.lua's toast)
end

local function stepper(k, max)
  local s = A.s
  local n = math.max(1, math.min(S.n[k] or 1, math.max(1, max)))
  if A.button("##less", "-", 26 * s, 26 * s) then n = math.max(1, n - 1) end
  ui.same_line(0, 2 * s)
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  A.text(dl, x + 14 * s, y + 4 * s, A.C.number, tostring(n), 14, "center")
  ui.dummy(28 * s, 26 * s)
  ui.same_line(0, 2 * s)
  if A.button("##more", "+", 26 * s, 26 * s) then n = math.min(math.max(1, max), n + 1) end
  S.n[k] = n
  return n
end

local function row(it, price, max, verb)
  local s = A.s
  local k = it.category .. ":" .. it.id
  ui.push_id(k)
  local x, y = ui.cursor_screen_pos()
  local w = 380 * s
  local dl = ui.draw_list()
  ui.dummy(w, 30 * s)
  local hovered = ui.is_item_hovered()
  if hovered then
    A.cursor(dl, x, y, x + w, y + 30 * s, 0.45)
    A.item_tooltip(it.category, it.id, it.count)
  end
  A.item_icon(dl, it.category, x + 4 * s, y + 3 * s, x + 28 * s, y + 27 * s)
  A.text(dl, x + 34 * s, y + 6 * s, A.C.text, it.name, 14, nil, true)
  local gold = game.player and game.player.gold or 0
  A.text(dl, x + 236 * s, y + 7 * s, (verb ~= "Buy" or gold >= price) and A.C.number or A.C.bad, A.short(price), 13, "right", true)
  ui.same_line(x + 244 * s - ui.window_pos())
  local n = stepper(k, max)
  ui.same_line(0, 4 * s)
  if A.button("##do", verb, 54 * s, 26 * s, { selected = true, size = 13 }) then trade(verb, it, n) end
  ui.pop_id()
end

local function shop_window()
  local shop = game.shop
  local title = "Aero: merchant"
  local x, y = A.at(0.988, 0.95)
  ui.set_next_window_pos(x, y, "always", 1, 1)
  if A.begin(title, { no_title = true, auto_resize = true, no_collapse = true, no_saved = true }, { header = "Merchant" }) then
    local s = A.s
    local gold = game.player and game.player.gold or 0
    for i, name in ipairs({ "Buy", "Sell" }) do
      if A.button("##tab" .. i, name, 90 * s, 28 * s, { selected = S.tab == i }) then S.tab = i; S.page = 1 end
      ui.same_line(0, 4 * s)
    end
    local dl = ui.draw_list()
    local tx, ty = ui.cursor_screen_pos()
    A.text(dl, tx + 190 * s, ty + 5 * s, A.C.number, A.short(gold) .. " GP", 15, "right")
    ui.dummy(190 * s, 28 * s)
    local list = {}
    if S.tab == 1 then
      for _, it in ipairs(shop.items or {}) do list[#list + 1] = it end
    else
      for _, it in ipairs(game.items) do
        local info = A.item_info(it.category, it.id)
        if it.category ~= 15 and info and (info.sell_price or 0) > 0 then list[#list + 1] = it end
      end
    end
    local per = A.pad() and 6 or 8
    local pages = math.max(1, math.ceil(#list / per))
    S.page = math.min(S.page, pages)
    for i = (S.page - 1) * per + 1, math.min(#list, S.page * per) do
      local it = list[i]
      if S.tab == 1 then
        local price = it.price or 0
        row(it, price, price > 0 and gold // price or 9, "Buy")
      else
        row(it, A.item_info(it.category, it.id).sell_price, it.count, "Sell")
      end
    end
    if #list == 0 then ui.text_disabled(S.tab == 1 and "Nothing for sale" or "Nothing to sell") end
    if pages > 1 then
      if A.button("##prev", "<", 34 * s, 24 * s) then S.page = math.max(1, S.page - 1) end
      ui.same_line()
      ui.text_disabled(S.page .. " / " .. pages)
      ui.same_line()
      if A.button("##next", ">", 34 * s, 24 * s) then S.page = math.min(pages, S.page + 1) end
    end
    ui.separator()
    A.hints({ { "Click", "cross", S.tab == 1 and "Buy" or "Sell" }, { nil, "dpad", "Move" } })
  end
  A.finish()
end

on("frame", function()
  if not settings.shop or not A.in_world() then return end
  local m = menu.current()
  if game.shop and m and m.id == "shop" then shop_window() end
end)
