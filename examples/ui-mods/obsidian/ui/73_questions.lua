-- The menus' own questions, in Obsidian's look: another player's party invitation (online: the
-- party menu opens by itself with it, page "invite", who asks in `from`) and Options' Reset (back to
-- the title, page "reset": its question and then its "are you sure"). The question's words over its
-- choices as rows; the game's own still answers too. With --loot-native, a loot roll the party
-- menu asks (page "loot_roll": Need, Greed, Pass), another player's trade offer (page "trade_offer")
-- and what a server's own character says or asks (page "dialogue", under their name) too.
-- API: menu.current() (those pages), menu.options() (question, from), menu.choose, menu.replace.

local TITLES = { invite = "Party invitation", trade_offer = "Trade offer", loot_roll = "Loot roll", reset = "Reset", dialogue = "Talk" }
local held = nil -- the game's menu hidden for this window, when "Every other game menu" (76_menus) doesn't

-- Whether this window has the menu's question m (the message window leaves the same words to it).
function O.asking(m)
  return O.in_world() and settings.questions and m and (TITLES[m.page] or m.page == "dialogue_end") and (m.id == "party" or m.id == "npc" or m.id == "options") and true or false
end

local function question_window(m, o)
  local talk = m.page == "dialogue"
  local title = talk and o.from or TITLES[m.page]
  local lines, w = {}, 420
  for line in (o.question .. "\n"):gmatch("(.-)\n") do
    if line ~= "" then
      lines[#lines + 1] = line
      w = math.max(w, ui.text_size(line) * 14 / ui.font_size() + 40)
    end
  end
  local from = o.from and not talk
  if O.sheet(title, w, 26 + 26 + (#lines + (from and 1 or 0)) * 21 + #o.items * O.ROW, { id = "question" }) then
    local s = O.s
    if from then ui.text_colored(O.C.dim, o.from .. " asks:") end
    for _, line in ipairs(lines) do ui.text(line) end
    ui.dummy(1, 2 * s)
    O.list("question", o.items, ui.content_region_avail(), #o.items * O.ROW * s, function(it, i, inner)
      if O.row("##answer", inner, { label = it.label, dim = not it.enabled, selected = o.selected == i }) and it.enabled then
        O.step(title, menu.choose(i))
      end
      return false
    end)
  end
  O.sheet_end()
end

on("frame", function()
  local m = menu.current()
  local o = O.asking(m) and menu.options()
  local up = o and TITLES[m.page] and o.question and #o.items > 0
  if up then question_window(m, o); O.menu_window(m.id, "full") end
  -- (its menu opening or closing: nothing to show, the game's stays hidden)
  local ending = settings.questions and m and (m.page == "dialogue_end" or m.page == "party_end")
  if ending then O.menu_window(m.id, "full") end
  local want = (up or ending) and m.id ~= "options" and not settings.replace_menus and m.id or nil
  if held ~= want then
    if held and not settings.replace_menus then menu.release(held) end
    if want then menu.replace(want) end
    held = want
  end
end)

on("load", function() held = nil end)
