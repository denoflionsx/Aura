-- The party chat's orders, in Obsidian's look: while the game's chat menu is open, its tabs (Skill
-- Usage, Strategy, Members; a town's Strategy and Members) and its rows as the game shows them, the
-- strategy in force marked, in the menus' own window (O.choices, 76_menus.lua); a click gives that
-- order, as its OK would (menu.choose). The orders for one member open the game's next list, which
-- comes here too.
-- API: menu.options (page, pages, tabs, current), menu.page, menu.choose, menu.back, menu.current.

on("frame", function()
  if not settings.orders or not O.menu_ok("chat") then return end
  local o = menu.options()
  if o and #o.items > 0 then O.choices(menu.current(), o, "Party orders"); O.menu_window("chat", "full") end
end)
