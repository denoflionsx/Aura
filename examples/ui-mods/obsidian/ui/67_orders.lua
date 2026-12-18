-- The party chat's orders, in Obsidian's look: while the game's chat menu is open, its tabs (Skill
-- Usage, Strategy, Members; a town's Strategy and Members) as buttons (menu.page) and its rows as
-- the game shows them (menu.options: greyed ones dimmed, the strategy in force marked); a click
-- gives that order, as its OK would (menu.choose). The orders for one member open the game's next
-- list, which comes here too. The game's menu stays under it.
-- API: menu.options (page, pages, tabs, current), menu.page, menu.choose, menu.back, menu.current.

local function orders_window(o)
  local title = "Party orders"
  local x, y = O.at(0.03, 0.08)
  ui.set_next_window_pos(x, y, "first")
  if O.begin(title, { auto_resize = true, no_collapse = true }) then
    local s = O.s
    if o.pages then
      for i, tab in ipairs(o.tabs) do
        if i > 1 then ui.same_line() end
        if O.button("##tab" .. i, tab, 100 * s, 22 * s, i == o.page) and i ~= o.page then
          local ok, why = menu.page(i)
          if not ok then O.toast("Orders: " .. why, O.C.bad) end
        end
      end
    else
      O.header(o.title ~= "" and o.title or "Orders")
    end
    for i, it in ipairs(o.items) do
      ui.push_id(i)
      if not it.enabled then ui.push_style_color("text", O.C.dim) end
      local mark = o.current == i and "  (in force)" or ""
      if ui.selectable(it.label .. mark, i == o.selected) and it.enabled then
        local ok, why = menu.choose(i)
        if not ok then O.toast("Orders: " .. why, O.C.bad) end
      end
      if not it.enabled then ui.pop_style_color() end
      ui.pop_id()
    end
    if ui.small_button("Back") then menu.back() end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() or not settings.orders then return end
  local m = menu.current()
  local o = m and m.id == "chat" and menu.options()
  if o then orders_window(o); O.menu_window("chat", "full") end
end)
