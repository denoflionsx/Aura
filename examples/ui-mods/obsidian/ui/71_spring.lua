-- The Springs of Myst, in Obsidian's look: beside the game's menu at a field's spring, its choices
-- as buttons (throw something in or not, "Throw in <item>?"), and the list of weapons and armour to
-- throw in, every piece at once, with icons, counts and the game's text as tooltips; a click throws
-- it in (the game asks first), Leave cancels. Once a piece is in, Monsieur's scene is no menu
-- (menu.current() nil), so the window goes; his question comes back as choices.
-- API: menu.current() ("fountain"), menu.options() (an item list: category, id, count), menu.choose,
-- menu.back.

local function spring_window(m, o)
  local title = "Springs of Myst"
  local x, y = O.at(0.62, 0.12)
  ui.set_next_window_pos(x, y, "first")
  ui.set_next_window_size(300 * O.k(title), 0, "first")
  if O.begin(title, { no_collapse = true, auto_resize = true }) then
    local s = O.s
    local items = o.items[1] and o.items[1].category ~= nil
    if items then
      ui.text_colored(O.C.dim, "Throw a piece of equipment in:")
      if ui.begin_child("##pieces", 280 * s, math.min(#o.items, 10) * 22 * s + 8 * s) then
        for i, it in ipairs(o.items) do
          ui.push_id(i)
          O.icon_item(O.item_icon(it), 18 * s)
          ui.same_line()
          if ui.selectable(it.label .. (it.count > 1 and ("  x" .. it.count) or ""), o.selected == i) then
            local ok, why = menu.choose(i)
            if not ok then O.toast("Spring: " .. why, O.C.bad) end
          end
          if ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
          ui.pop_id()
        end
      end
      ui.end_child()
      if O.button("##leave", "Leave", 90 * s, 22 * s) then menu.back() end
    else
      -- The spring's questions (and Monsieur's): the rows the game shows.
      for i, it in ipairs(o.items) do
        if O.button("##q" .. i, it.label, 130 * s, 22 * s, o.selected == i) and it.enabled then menu.choose(i) end
        if i % 2 == 1 and i < #o.items then ui.same_line() end
      end
    end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() or not settings.spring then return end
  local m = menu.current()
  local o = m and m.id == "fountain" and menu.options()
  if o and #o.items > 0 then spring_window(m, o); O.menu_window("fountain", "full") end
end)
