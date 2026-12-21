-- A merchant, in Obsidian's look: on the shop's Buy and Sell pages, its wares and Kite's items as two
-- tabs, each a list to pick from with what the game says of the item beside it (gear compared with
-- what Kite wears), how many, the total, and one button (menu.act "buy"/"sell"). The shop's first
-- page (Talk, Buy, Sell) is the menu window's (76_menus.lua).
-- API: game.shop, menu.act("buy"/"sell"), menu.can, game.item_info (sell_price), menu.protected.

local buy, sell = {}, {}
local tab, page = 1, nil

local function shop_window(shop)
  if O.sheet("Merchant", 740, 500) then
    local s = O.s
    local gold = game.player and game.player.gold or 0
    local w = ui.content_region_avail()
    local want = O.tabs("shop", { "Buy", "Sell" }, tab, 240 * s)
    if want ~= tab then tab = want; O.list_top(tab == 1 and "wares" or "mine") end
    local wx, wy = ui.window_pos()
    local x, y = ui.cursor_pos()
    O.text(ui.draw_list(), wx + x + 254 * s, wy + y - 26 * s, O.C.dim, (shop.kind:gsub("^%l", string.upper)), 14)
    O.text(ui.draw_list(), wx + x + w, wy + y - 26 * s, O.C.gold, O.short(gold) .. " GP", 16, "right")
    y = y + 4 * s
    local _, h = O.room()
    h = h - 4 * s
    local lw = 400 * s
    local dw = w - lw - 14 * s
    ui.set_cursor_pos(x, y)
    local it, by_keys, d
    if tab == 1 then
      it, by_keys = O.stock("wares", buy, shop.items, lw, h, { keep = true, note = function(e)
        local price = e.price or 0
        return O.short(price) .. " GP", price <= gold and O.C.gold or O.C.bad, price > gold
      end })
      if it then
        local price, have = it.price or 0, O.owned(game.items, it)
        local max = it.category == 16 and 1 or math.min(99 - have, price > 0 and gold // price or 99)
        local _, why = menu.can("buy", it, 1)
        d = { verb = "Buy", unit = price, count = have, max = max, why = price > gold and "Not enough GP" or have >= 99 and "Kite has 99, no room for more" or why,
          act = function(e, n) if O.act("Buy", "buy", e, n) then O.toast("Bought " .. n .. " " .. e.name, O.C.gold, O.item_icon(e)) end end }
      end
    else
      local function pays(e) return (O.item_info(e.category, e.id) or {}).sell_price or 0 end
      it, by_keys = O.stock("mine", sell, game.items, lw, h, { note = function(e)
        if O.locked(e) then return "locked", O.C.gold, true end
        return "x" .. e.count .. "    " .. O.short(pays(e)) .. " GP", O.C.gold
      end, right = O.toggle_lock })
      if it then
        local _, why = menu.can("sell", it, 1)
        d = { verb = "Sell", unit = pays(it), max = it.count, why = O.locked(it) and "Locked: right click its row to unlock it" or why,
          act = function(e, n) if O.act("Sell", "sell", e, n) then O.toast("Sold " .. n .. " " .. e.name, O.C.gold, "data_gold") end end }
      end
    end
    ui.set_cursor_pos(x + lw + 14 * s, y)
    O.deal("shop" .. tab, tab == 1 and buy or sell, it, dw, h, d or {}, by_keys)
    O.menu_footer("shop")
  end
  O.sheet_end()
end

on("frame", function()
  local m = menu.current()
  if not (settings.merchant and game.shop and O.menu_ok("shop") and (m.page == "buy" or m.page == "sell")) then
    page = nil
    return
  end
  if page ~= m.page then page = m.page; tab = page == "buy" and 1 or 2; buy.n, sell.n = 1, 1 end
  shop_window(game.shop)
  O.menu_window("shop")
end)
