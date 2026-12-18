-- Storage, in Obsidian's look: while the storage keeper's menu is open (game.storage), Kite's items
-- and what's kept side by side; a click on one moves it across (menu.act "deposit" / "withdraw"),
-- as many as the count says. The game's own pages stay under it (Cancel leaves as ever).
-- API: game.storage (items, capacity), menu.act("deposit"/"withdraw"), menu.can.

local count = 1

local function column(title, list, act, verb)
  local s = O.s
  ui.begin_group()
  ui.text_colored(settings.accent, title)
  if ui.begin_child("##" .. act, 230 * s, 260 * s) then
    if #list == 0 then ui.text_disabled("Nothing.") end
    for _, it in ipairs(list) do
      ui.push_id(act .. it.category .. ":" .. it.id)
      O.icon_item(O.item_icon(it), 18 * s)
      ui.same_line()
      if ui.selectable(it.name .. "  x" .. it.count) then
        local n = math.min(count, it.count)
        local ok, why = menu.act(act, it, n)
        if ok then O.toast(verb .. " " .. n .. " " .. it.name, O.C.good, O.item_icon(it))
        else O.toast(verb .. ": " .. why, O.C.bad) end
      end
      if ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
      ui.pop_id()
    end
  end
  ui.end_child()
  ui.end_group()
end

local function storage_window()
  local st = game.storage
  local title = "Storage"
  local x, y = O.at(0.03, 0.08)
  ui.set_next_window_pos(x, y, "first")
  ui.set_next_window_size(490 * O.k(title), 370 * O.k(title), "first")
  if O.begin(title, { no_collapse = true }) then
    local s = O.s
    -- Key items stay Kite's (the game's rule): only the rest are listed.
    local mine = {}
    for _, it in ipairs(game.items or {}) do mine[#mine + 1] = it end
    column("Kite's items  (" .. #mine .. "/40)", mine, "deposit", "Stored")
    ui.same_line()
    column("Kept  (" .. #st.items .. "/" .. st.capacity .. ")", st.items, "withdraw", "Took")
    ui.text("How many a click moves")
    ui.same_line()
    ui.set_next_item_width(160 * s)
    local _
    _, count = ui.slider_int("##count", count, 1, 99)
    ui.text_disabled("Up to 99 of an item on each side; the game's pages Cancel.")
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() then return end
  if settings.storage and game.storage then storage_window(); O.menu_window("storage") end
end)
