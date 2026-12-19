-- A full bag at a treasure box, in Obsidian's look: while the game asks what to throw away for the
-- find (game.box), the find and Kite's items; a click on one asks, then throws all of it away for
-- the find (menu.act "box_take"); "Leave it" leaves the find (menu.act "box_leave").
-- API: game.box, menu.act("box_take"/"box_leave"), game.items, O.item_tooltip.

local asking = nil

local function box_window()
  local b = game.box
  local title = "Bag full"
  local x, y = O.at(0.5, 0.4)
  ui.set_next_window_pos(x, y, "first", 0.5, 0.5)
  ui.set_next_window_size(330 * O.k(title), 380 * O.k(title), "first")
  if O.begin(title, { no_collapse = true }) then
    local s = O.s
    ui.text("Found")
    ui.same_line()
    O.icon_item(O.item_icon(b.item), 18 * s)
    ui.same_line()
    ui.text_colored(O.C.gold, b.item.name)
    if ui.is_item_hovered() then O.item_tooltip(b.item.category, b.item.id) end
    ui.text_disabled("Kite's items are full. Throw one away for it?")
    if ui.begin_child("##items", 0, -56 * s) then
      for _, it in ipairs(game.items) do
        ui.push_id(it.category .. ":" .. it.id)
        O.icon_item(O.item_icon(it), 18 * s)
        ui.same_line()
        if ui.selectable(it.name .. "  x" .. it.count, asking == it) then asking = it end
        if ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
        ui.pop_id()
      end
    end
    ui.end_child()
    if asking then
      ui.text_colored(O.C.bad, "Throw away all " .. asking.count .. " " .. asking.name .. "?")
      ui.same_line()
      if ui.small_button("Yes") then
        local ok, why = menu.act("box_take", asking)
        if ok then O.toast("Took " .. b.item.name, O.C.good, O.item_icon(b.item)) else O.toast("Box: " .. why, O.C.bad) end
        asking = nil
      end
      ui.same_line()
      if ui.small_button("No") then asking = nil end
    else
      ui.text_disabled("Pick one to throw away.")
    end
    if O.button("##leave", "Leave it", 100 * s, 22 * s) then
      local ok, why = menu.act("box_leave")
      if not ok then O.toast("Box: " .. why, O.C.bad) end
    end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() then return end
  if settings.box_window and game.box then box_window(); O.menu_window("box") else asking = nil end
end)
