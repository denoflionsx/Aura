-- The menus' own questions, in Obsidian's look: another player's party invitation (online: the
-- party menu opens by itself with it, page "invite", who asks in `from`) and Options' Reset (back to
-- the title, page "reset": its question and then its "are you sure"). The question's words over its
-- choices as buttons; the game's own still answers too. With --loot-native, a loot roll the party
-- menu asks (page "loot_roll": Need, Greed, Pass) too.
-- API: menu.current() (page "invite" / "reset" / "loot_roll"), menu.options() (question, from), menu.choose.

local function question_window(m, o)
  local title = m.page == "invite" and "Party invitation" or m.page == "loot_roll" and "Loot roll" or "Reset"
  local x, y = O.at(0.5, 0.35)
  ui.set_next_window_pos(x, y, "appearing", 0.5, 0.5)
  if O.begin(title, { no_collapse = true, auto_resize = true }) then
    local s = O.s
    if o.from then ui.text_colored(O.C.dim, o.from .. " asks:") end
    for line in (o.question .. "\n"):gmatch("(.-)\n") do
      if line ~= "" then ui.text(line) end
    end
    ui.spacing()
    for i, it in ipairs(o.items) do
      if i > 1 then ui.same_line() end
      if O.button("##q" .. i, it.label, 110 * s, 22 * s, o.selected == i) and it.enabled then
        local ok, why = menu.choose(i)
        if not ok then O.toast(title .. ": " .. why, O.C.bad) end
      end
    end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() or not settings.questions then return end
  local m = menu.current()
  if not m or (m.page ~= "invite" and m.page ~= "reset" and m.page ~= "loot_roll") then return end
  local o = menu.options()
  if o and o.question and #o.items > 0 then question_window(m, o); O.menu_window(m.id, "full") end
end)
