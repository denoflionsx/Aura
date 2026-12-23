-- A full bag at a treasure box, in Obsidian's look: while the game asks what to throw away for the
-- find (game.box), the find over Kite's items; pick one, and the button asks in the footer, then
-- throws all of it away for the find (menu.act "box_take"). "Leave it" leaves the find (menu.act
-- "box_leave"), asked too.
-- API: game.box, menu.act("box_take"/"box_leave"), game.items.

local st = {}

local function box_window(b)
  if O.sheet("Bag full", 720, 480) then
    local s = O.s
    O.icon_item(O.item_icon(b.item), 20 * s)
    ui.same_line()
    ui.text_colored(O.C.gold, b.item.name)
    if ui.is_item_hovered() then O.item_tooltip(b.item.category, b.item.id) end
    ui.same_line()
    ui.text_colored(O.C.dim, "is in the box, and Kite's items are full. Throw something away for it?")
    local x, y = ui.cursor_pos()
    y = y + 4 * s
    local w, h = O.room()
    h = h - 4 * s
    local lw = 380 * s
    ui.set_cursor_pos(x, y)
    local it, by_keys = O.stock("box", st, game.items, lw, h, { note = function(e)
      if O.locked(e) then return "locked", O.C.gold, true end
      return "x" .. e.count
    end })
    ui.set_cursor_pos(x + lw + 14 * s, y)
    O.deal("box", st, it, w - lw - 14 * s, h, { verb = "Throw it away", fixed = true, why = it and O.locked(it) and "Locked: it stays" or nil,
      act = function(e, n)
        O.ask("Throw away " .. (n > 1 and ("all " .. n .. " ") or "the ") .. e.name .. " for the " .. b.item.name .. "?", "Yes", function()
          if O.act("Box", "box_take", e) then O.toast("Took " .. b.item.name, O.C.good, O.item_icon(b.item)) end
        end)
      end }, by_keys)
    O.footer({}, { { "Leave it", function()
      O.ask("Leave the " .. b.item.name .. " in the box?", "Leave it", function() O.act("Box", "box_leave") end)
    end } })
  end
  O.sheet_end()
end

on("frame", function()
  local m = menu.current()
  if not (O.in_world() and settings.box_window and game.box and m and O.original ~= m.id) then return end
  box_window(game.box)
  O.menu_window("box")
end)
