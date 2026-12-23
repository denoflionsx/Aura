-- Storage, in Obsidian's look: while the storage keeper's Deposit or Withdraw page is open
-- (game.storage), Kite's items and what's kept, side by side. The one picked shows its details and how
-- many to move, with a button to move them; a right click on a row moves all of it at once (menu.act
-- "deposit"/"withdraw").
-- API: game.storage (items, capacity), menu.act("deposit"/"withdraw"), menu.can, ui.is_item_clicked.

local sides = {
  { id = "deposit", act = "deposit", done = "Stored", verb = "Store", empty = "Kite carries nothing." },
  { id = "withdraw", act = "withdraw", done = "Took", verb = "Take", empty = "Nothing is kept here." },
}
local side = 1
local page = nil

local function move(d, it, n)
  if O.act(d.verb, d.act, it, n) then O.toast(d.done .. " " .. n .. " " .. it.name, O.C.good, O.item_icon(it)) end
end

-- How many of it the other side still has room for.
local function room_for(d, it)
  local other = d.act == "deposit" and game.storage.items or game.items
  return math.min(it.count, 99 - O.owned(other, it))
end

local function storage_window(st)
  if O.sheet("Storage", 940, 520) then
    local s = O.s
    local w, h = O.room()
    local lw = 330 * s
    local dw = w - 2 * lw - 24 * s
    local x, y = ui.cursor_pos()
    local at, keys
    for i, d in ipairs(sides) do
      local items = i == 1 and game.items or st.items
      local left = x + (i - 1) * (lw + 12 * s)
      ui.set_cursor_pos(left, y)
      ui.begin_group(lw)
      ui.text_colored(i == side and settings.accent or O.C.dim, i == 1 and ("Kite's items   " .. #items .. " / 40") or ("Kept   " .. #items .. " / " .. st.capacity))
      ui.set_cursor_pos(left, y + 22 * s)
      local it, by_keys, now = O.stock(d.id, d, items, lw, h - 22 * s, { empty = d.empty, right = function(e)
        local n = room_for(d, e)
        if n > 0 then move(d, e, n) else O.toast("99 of " .. e.name .. " there already", O.C.bad) end
      end })
      ui.end_group()
      if now then side = i end
      if i == side then at, keys = it, by_keys end
    end
    local d = sides[side]
    ui.set_cursor_pos(x + 2 * (lw + 12 * s), y + 22 * s)
    if at then
      local n = room_for(d, at)
      local _, why = menu.can(d.act, at, 1)
      O.deal("storage", d, at, dw, h - 22 * s, { verb = d.verb, max = n, why = n < 1 and "99 there already" or why, act = function(it, k) move(d, it, k) end }, keys)
    else
      ui.text_colored(O.C.dim, "Pick an item.")
    end
    O.menu_footer("storage")
  end
  O.sheet_end()
end

on("frame", function()
  local m = menu.current()
  if not (settings.storage and game.storage and O.menu_ok("storage") and (m.page == "deposit" or m.page == "withdraw")) then page = nil return end
  if page ~= m.page then page = m.page; side = page == "deposit" and 1 or 2 end
  storage_window(game.storage)
  O.menu_window("storage")
end)
