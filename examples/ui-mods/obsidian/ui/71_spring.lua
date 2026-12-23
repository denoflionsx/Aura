-- The Springs of Myst, in Obsidian's look: every weapon and piece of armour Kite could throw in, with
-- what the game says of the one picked beside the list and a button that throws it in (the game asks
-- first). The spring's own questions, and Monsieur's, come as any menu's choices do (O.choices,
-- 76_menus.lua). Once a piece is in, Monsieur's scene is no menu (menu.current() nil): no window.
-- API: menu.current() ("fountain"), menu.options() (an item list: category, id, count), menu.choose,
-- menu.back.

local at = 1

local function spring_window(o)
  if O.sheet("Springs of Myst", 700, 440) then
    local s = O.s
    ui.text_colored(O.C.dim, "Throw a piece of equipment in")
    local x, y = ui.cursor_pos()
    local w, h = O.room()
    local lw = 370 * s
    local dw = w - lw - 14 * s
    at = math.max(1, math.min(at, #o.items))
    local picked, by_keys = O.list("pieces", o.items, lw, h, function(it, i, inner)
      local clicked = O.row("##piece", inner, { icon = O.item_icon(it), label = it.label, dim = O.locked(it) or not it.enabled,
        note = O.locked(it) and "locked" or "x" .. it.count, selected = at == i })
      return clicked
    end)
    if picked then for i, it in ipairs(o.items) do if it == picked then at = i end end end
    local it = o.items[at]
    ui.set_cursor_pos(x + lw + 14 * s, y)
    O.pane("piece", dw, h - 36 * s, O.key(it))
    O.item_body(it.category, it.id, it.count)
    O.pane_end()
    ui.set_cursor_pos(x + lw + 14 * s, y + h - 32 * s)
    if O.locked(it) then ui.text_colored(O.C.bad, "Locked: it stays")
    else
      if by_keys then ui.focus_next() end
      if O.button("##throw", "Throw it in", dw, 28 * s, true) then O.step("Spring", menu.choose(at)) end
    end
    O.menu_footer("fountain")
  end
  O.sheet_end()
end

on("frame", function()
  if not settings.spring or not O.menu_ok("fountain") then return end
  local o = menu.options()
  if not o or #o.items == 0 then return end
  if o.items[1].category then spring_window(o) else O.choices(menu.current(), o) end
  O.menu_window("fountain", "full")
end)
