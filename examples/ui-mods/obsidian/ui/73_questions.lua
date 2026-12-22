-- The menus' own questions, in Obsidian's look: another player's party invitation (online: the
-- party menu opens by itself with it, page "invite", who asks in `from`) and Options' Reset (back to
-- the title, page "reset": its question and then its "are you sure"). The question's words over its
-- choices as buttons; the game's own still answers too. With --loot-native, a loot roll the party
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
  local x, y = O.at(0.5, 0.35)
  ui.set_next_window_pos(x, y, "appearing", 0.5, 0.5)
  if O.begin(title .. "###question", { no_collapse = true, auto_resize = true }) then
    local s = O.s
    if o.from and not talk then ui.text_colored(O.C.dim, o.from .. " asks:") end
    for line in (o.question .. "\n"):gmatch("(.-)\n") do
      if line ~= "" then ui.text(line) end
    end
    ui.spacing()
    for i, it in ipairs(o.items) do
      if i > 1 then ui.same_line() end
      if O.button("##q" .. i, it.label, 110 * s, 22 * s, o.selected == i, nil, not it.enabled) and it.enabled then
        local ok, why = menu.choose(i)
        if not ok then O.toast(title .. ": " .. why, O.C.bad) end
      end
    end
  end
  O.finish()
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
