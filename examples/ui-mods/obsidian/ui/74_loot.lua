-- Online loot rolls in Obsidian's look, in place of the game's window (hud.hide "loot_roll"): each
-- item someone in the party found, with its icon and tooltip, the seconds left, Need, Greed and
-- Pass as buttons, and each player's choice as it comes in; then their rolls and who won.
-- With --loot-native the game asks in its party menu instead: 73_questions shows that.
-- "Always" answers every roll by itself (game.loot_auto), set here or in Settings, Combat.
-- API: game.loot, game.loot_choose, game.loot_auto, game.item_info (via O.item_tooltip), hud.hide("loot_roll").

local CHOICES = { "need", "greed", "pass" }
local LABELS = { need = "Need", greed = "Greed", pass = "Pass" }
O.LOOT_AUTO = { "Ask", "Always Need", "Always Greed", "Always Pass" } -- (settings.loot_auto: 1 ask, 2-4 CHOICES)

local function pick_line(p, decided)
  local text = p.name .. (p.you and " (you)" or "")
  local color = O.C.dim
  if p.choice then
    text = text .. ": " .. LABELS[p.choice]
    if p.roll then text = text .. " " .. p.roll end
    color = p.choice == "pass" and O.C.faint or O.C.text
  elseif not decided then
    text = text .. ": ..."
  end
  if p.winner then color = O.C.gold end
  ui.text_colored(color, text)
end

local function roll_block(r)
  local s = O.s
  O.icon_item("item_" .. tostring(r.category), 28 * s)
  if ui.is_item_hovered() then O.item_tooltip(r.category, r.id, 1) end
  ui.same_line()
  ui.begin_group()
  ui.text_colored(settings.accent, r.name)
  if r.decided then
    if r.winner_name then
      ui.text_colored(r.won and O.C.good or O.C.text, (r.won and "You win" or r.winner_name .. " wins"))
    else
      ui.text_colored(O.C.dim, "Nobody wanted it")
    end
  else
    ui.text_colored(r.seconds_left <= 5 and O.C.bad or O.C.dim, r.seconds_left .. "s left")
  end
  ui.end_group()
  if not r.decided and not r.chosen then
    for i, c in ipairs(CHOICES) do
      if i > 1 then ui.same_line() end
      if O.button("##" .. r.roll .. c, LABELS[c], 80 * s, 22 * s) then game.loot_choose(r.roll, c) end
    end
  end
  for _, p in ipairs(r.players) do pick_line(p, r.decided) end
end

on("frame", function()
  -- the standing answer, each frame (a reload clears the runtime's; Obsidian's setting stays)
  local want = CHOICES[(settings.loot_auto or 1) - 1]
  if game.loot_auto() ~= want then game.loot_auto(want) end
  local rolls = game.loot
  if not settings.loot or rolls == nil then hud.show("loot_roll") return end
  hud.hide("loot_roll")
  if #rolls == 0 then return end
  local x, y = O.at(0.5, 0.12)
  ui.set_next_window_pos(x, y, "first", 0.5, 0)
  if O.begin("Loot", { no_collapse = true, auto_resize = true }) then
    ui.text_colored(O.C.dim, "Need beats greed; then the higher roll (1-100).")
    ui.set_next_item_width(160 * O.s)
    local _
    _, settings.loot_auto = ui.combo("##auto", settings.loot_auto or 1, O.LOOT_AUTO)
    for i, r in ipairs(rolls) do
      ui.separator()
      ui.push_id(r.roll)
      roll_block(r)
      ui.pop_id()
    end
  end
  O.finish()
end)
