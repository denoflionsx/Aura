-- The game's other menus, in Obsidian's look, in place of the game's (menu.replace): with "Every
-- other game menu" on, a menu this mod has a window for (storage, saving, a full bag at a box, a
-- shop, trades and presents, the Grunty's food, the party's orders, the Springs of Myst, the
-- menus' questions) is drawn by that window alone, and every other menu that is a list of choices
-- (a person's menu, a party member's, another player's, a symbol, an idol, a dog, food, the virus,
-- the field transfer, the target list, Data Drain's, a menu's own page of choices such as a
-- keeper's first page) by the window here: its question, its tabs (menu.page), its rows as the game
-- shows them (greyed ones dimmed, the cursor's marked; an item row with its icon and the game's
-- text), Back (menu.back), Close (menu.close) and "Game's menu" (the game's own, this once:
-- O.original). A page that is no list (a scene, a count the game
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

-- The open menu's choices o (menu.options), under its name (or name): the question, the tabs, the
-- rows. As tall as its rows, tabs that turn keeping the height of a full page.
function O.choices(m, o, name)
  name = name or NAMES[m.id] or (o.title ~= "" and o.title) or m.id
  local rows = math.min(o.tabs and #o.tabs > 1 and math.max(8, #o.items) or #o.items, 12)
  local lines = {}
  for line in ((o.question or "") .. "\n"):gmatch("(.-)\n") do
    if line ~= "" then lines[#lines + 1] = line end
  end
  -- What the game's box says about them ("Throw in the Goblin Cap?") goes on top of them: that box
  -- isn't drawn under a menu's window (55_dialog.lua).
  local d = game.dialog
  if #lines == 0 and d and not d.speaker_key and d.kind ~= "narration" and not O.talking() then
    for _, line in ipairs(d.full) do if line ~= "" then lines[#lines + 1] = line end end
  end
  local title = o.title ~= "" and o.title ~= name and o.title or nil
  local tabs = o.tabs and #o.tabs > 1
  local height = 26 + 20 + rows * O.ROW + 48 + #lines * 21 + (o.from and 21 or 0) + (tabs and 34 or title and 24 or 0) + (#lines > 0 and 6 or 0)
  if O.sheet(name, tabs and 480 or 420, height, { id = "menu_choices" }) then
    local s = O.s
    if title and not tabs then O.header(title) end
    if o.from then ui.text_colored(O.C.dim, o.from .. " asks:") end
    for _, line in ipairs(lines) do ui.text(line) end
    if #lines > 0 then ui.spacing() end
    if tabs then
      local want = O.tabs("choices", o.tabs, o.page or 1)
      if want ~= o.page then O.step(name, menu.page(want)); O.list_top("choices") end
      ui.dummy(1, 2 * s)
    end
    local w, h = O.room()
    O.list("choices", o.items, w, math.max(rows * O.ROW * s, math.min(h, rows * O.ROW * s)), function(it, i, inner)
      local locked = it.category and O.locked(it)
      local clicked, cut = O.row("##choice", inner, {
        icon = it.category and O.item_icon(it) or nil, label = it.label, dim = not it.enabled or locked,
        note = locked and "locked" or i == o.current and "now" or (it.count or 1) > 1 and ("x" .. it.count) or nil,
        note_color = i == o.current and settings.accent or nil, selected = o.selected == i,
      })
      if it.category and ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) elseif cut then ui.tooltip(it.label) end
      if clicked and it.enabled and not locked then O.step(name, menu.choose(i)) end
      return false
    end)
    O.menu_footer(m.id)
  end
  O.sheet_end()
end

-- (After the other files' frame handlers: they say what they drew first.)
on("frame", function()
  local m = O.in_world() and menu.current() or nil
  local want = nil
  if settings.replace_menus and m and not OWN[m.id] and O.original ~= m.id then
    if m.closing then
      want = held == m.id and held or nil -- (it backs out hidden)
    elseif drawn and drawn.id == m.id then
      want = m.id
    elseif not O.talking() then
      local o = menu.options()
      if o and o.items and #o.items > 0 then
        O.choices(m, o)
        want = m.id
      end
    end
  end
  drawn = nil
  if want then
    unlisted = 0
  elseif held and m and m.id == held and O.original ~= held and not O.talking() then
    unlisted = unlisted + 1
    if unlisted <= GRACE then want = held end -- (a page between two lists)
  end
  if held and held ~= want then menu.release(held); held = nil end
  if want and held ~= want then menu.replace(want); held = want end
end)

-- A reload runs the files again (nothing replaced yet); a setting turned off gives the menu back.
on("load", function() held = nil; unlisted = 0 end)
