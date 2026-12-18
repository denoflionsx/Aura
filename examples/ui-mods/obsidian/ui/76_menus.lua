-- The game's other menus, in Obsidian's look, in place of the game's (menu.replace): with "Every
-- other game menu" on, a menu this mod has a window for (storage, saving, a full bag at a box, a
-- shop, trades and presents, the Grunty's food, the party's orders, the Springs of Myst, the
-- menus' questions) is drawn by that window alone, and every other menu that is a list of choices
-- (a person's menu, a party member's, another player's, a symbol, an idol, a dog, food, the virus,
-- the field transfer, the target list, Data Drain's, a menu's own page of choices such as a
-- keeper's first page) by the window here: its question, its tabs (menu.page), its rows as the game
-- shows them (greyed ones dimmed, the cursor's marked; an item row with its icon and the game's
-- text), Back (menu.back) and Close (menu.close). A page that is no list (a scene, a count the game
-- asks for, a status page) goes back to the game's own menu after a moment, and the next list
-- takes it again. The Personal menu, the Chaos Gate, Options and the tutorial have their own
-- windows and settings (60_character, 65_options, 68_tutorial).
-- The other files say what they draw with O.menu_window(id, full): "full" when their window has
-- the menu's choices too (no list here then).
-- API: menu.current, menu.options (title, items, selected, question, from, tabs, page), menu.choose,
-- menu.page, menu.back, menu.close, menu.replace/release, game.item_info.

local OWN = { personal = true, gate = true, options = true, tutorial = true, stream = true }
local NAMES = {
  npc = "Talk", party_member = "Party member", player = "Player", symbol = "Symbol", virus = "Virus core",
  idol = "Item idol", food = "Food", dog = "Dog", field_transfer = "Field transfer", target = "Target",
  data_drain = "Data Drain", party = "Party", box = "Treasure", shop = "Shop", save = "Save",
  storage = "Storage", breeder = "Grunty breeder", trade = "Trade", chat = "Party chat", fountain = "Springs of Myst",
}
local GRACE = 6 -- frames a replaced menu waits on a page that is no list before it's given back

local drawn = nil  -- this frame: { id, full } from O.menu_window
local held = nil   -- the menu id replaced now
local unlisted = 0 -- frames the held menu has shown nothing of ours

function O.menu_window(id, full)
  if not drawn or full then drawn = { id = id, full = full } end
end

local function choices_window(m, o)
  local title = o.title and o.title ~= "" and o.title or NAMES[m.id] or m.id
  local x, y = O.at(0.5, 0.3)
  ui.set_next_window_pos(x, y, "appearing", 0.5, 0)
  if O.begin("Menu: " .. m.id .. "###menu_choices", { no_collapse = true, auto_resize = true }) then
    local s = O.s
    O.header(title)
    if o.from then ui.text_colored(O.C.dim, o.from .. " asks:") end
    if o.question then
      for line in (o.question .. "\n"):gmatch("(.-)\n") do
        if line ~= "" then ui.text(line) end
      end
      ui.spacing()
    end
    if o.tabs and #o.tabs > 1 then
      for i, name in ipairs(o.tabs) do
        if i > 1 then ui.same_line() end
        if O.button("##tab" .. i, name, 100 * s, 20 * s, o.page == i) and o.page ~= i then
          local ok, why = menu.page(i)
          if not ok then O.toast(title .. ": " .. why, O.C.bad) end
        end
      end
      ui.separator()
    end
    for i, it in ipairs(o.items) do
      ui.push_id(i)
      if it.category then
        O.icon_item(O.item_icon(it), 18 * s)
        ui.same_line()
      end
      local label = it.label .. ((it.count or 1) > 1 and ("  x" .. it.count) or "") .. (i == o.current and "  (now)" or "")
      if not it.enabled then ui.push_style_color("text", O.C.dim) end
      if ui.selectable(label, o.selected == i) and it.enabled then
        local ok, why = menu.choose(i)
        if not ok then O.toast(title .. ": " .. why, O.C.bad) end
      end
      if not it.enabled then ui.pop_style_color() end
      if it.category and ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
      ui.pop_id()
    end
    ui.spacing()
    if O.button("##back", "Back", 80 * s, 22 * s) then menu.back() end
    ui.same_line()
    if O.button("##close", "Close", 80 * s, 22 * s) then menu.close() end
  end
  O.finish()
end

-- (After the other files' frame handlers: they say what they drew first.)
on("frame", function()
  local m = O.in_world() and menu.current() or nil
  local want = nil
  if settings.replace_menus and m and not OWN[m.id] then
    local o = not (drawn and drawn.full) and menu.options() or nil
    if o and o.items and #o.items > 0 then
      choices_window(m, o)
      want = m.id
    elseif drawn and drawn.id == m.id then
      want = m.id
    end
  end
  drawn = nil
  if want then
    unlisted = 0
  elseif held and m and m.id == held then
    unlisted = unlisted + 1
    if unlisted <= GRACE then want = held end -- (a page between two lists)
  end
  if held and held ~= want then menu.release(held); held = nil end
  if want and held ~= want then menu.replace(want); held = want end
end)

-- A reload runs the files again (nothing replaced yet); a setting turned off gives the menu back.
on("load", function() held = nil; unlisted = 0 end)
