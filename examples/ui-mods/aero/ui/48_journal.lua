-- The lists are refreshed by the game. Keep IDs across refreshes.
local selected, search = {}, ""
local removing -- the player whose removal is asked, and when
local held     -- the focused button on a player

local function choose(id, items, width, label)
  local current, first
  local choice, focus = A.page_list(id, A.sorted(id, items), width, function(item, _, width)
    first = first or item
    local key, title, note = label(item)
    if key == selected[id] then current = item end
    local clicked, _, x, y = A.row("##entry", width, 30 * A.s, key == selected[id])
    local dl, s = ui.draw_list(), A.s
    A.text(dl, x + 10 * s, y + 6 * s, A.C.text, A.fit(title, width - A.width(note, 13 * s) - 30 * s, 14), 14, nil, true)
    A.text(dl, x + width - 8 * s, y + 7 * s, A.C.number, note, 13, "right", true)
    return clicked
  end)
  ui.same_line(0, 14 * A.s)
  current = choice or current or first
  if current then selected[id] = label(current) end
  return current, focus
end

local AREAS = { town = "In a root town", field = "In a field", dungeon = "In a dungeon" }

-- Another player online. These calls act at once, with no on("menu_act").
local function player_details(player, focus)
  local asking = removing and removing.peer == player.peer and ui.time() - removing.t < 4
  -- Joining and leaving swap the buttons: the cursor moves to a new one. Trading takes a moment
  -- after joining, so it waits for that instead of landing on Remove.
  if held and held.peer ~= player.peer then held = nil end
  if held and menu.can(held.action, player) then held = nil
  elseif held then
    held.t = held.t or ui.time()
    if not player.in_party or menu.can("trade_request", player) or ui.time() - held.t > 2 then focus, held = true, nil end
  end
  local function button(action, label)
    if not menu.can(action, player) then return end
    if focus then ui.focus_next() focus = false end
    local clicked = A.button("##" .. action, label, 202 * A.s, 32 * A.s)
    if ui.is_item_focused() then held = { peer = player.peer, action = action } end
    return clicked
  end
  ui.text_disabled(AREAS[player.area] or "Online")
  if player.in_party then ui.text(player.leader and "Leads your party" or "In your party") end
  if button("party_invite", "Invite") then A.act("party_invite", player) end
  if button("trade_request", "Ask to trade") and A.act("trade_request", player) then
    A.toast("Asked " .. player.name .. " to trade", A.C.good)
  end
  if button("party_remove_player", asking and "Confirm removal" or "Remove from party") then
    if asking then
      removing = nil
      A.act("party_remove_player", player)
    else
      removing = { peer = player.peer, t = ui.time() }
    end
  end
  if not player.in_party then
    local ok, reason = menu.can("party_invite", player)
    if not ok and reason == "party full" then ui.text_disabled("Your party is full.")
    elseif not ok and reason == "not the party's leader" then ui.text_disabled("Only the party's leader can invite.") end
  end
end

-- Players online first: the member addresses alone fill more than a screen.
local function party_list()
  local players = game.players or {}
  if #players == 0 then return game.members end
  local list = {}
  for _, player in ipairs(players) do list[#list + 1] = player end
  for _, member in ipairs(game.members) do list[#list + 1] = member end
  return list
end

function A.party_page(width, details_width)
  local member, focus = choose("party", party_list(), width, function(m)
    if m.peer then return "player" .. m.peer, m.name, m.in_party and "Party" or "Online" end
    return m.id, m.name, m.in_party and "Party" or m.available and "Available" or "Offline"
  end)
  if not member then ui.text_disabled("No member addresses yet") return end
  A.details("party", details_width, selected.party)
  A.tip_title(member.name)
  ui.text((member.job_name or "") .. "    Lv " .. (member.level or "?"))
  if member.peer then
    player_details(member, focus)
  elseif game.place.kind ~= "town" then
    ui.text_disabled("Change the party in a root town.")
  elseif member.in_party then
    for _, c in ipairs(game.party) do
      if c.id == member.id then
        if focus then ui.focus_next() end
        if A.button("##membership", "Remove from party", 202 * A.s, 32 * A.s) then A.act("party_remove", c.key) end
      end
    end
  elseif member.available then
    if focus then ui.focus_next() end
    if A.button("##membership", "Invite", 202 * A.s, 32 * A.s) then A.act("party_add", member) end
  end
  A.end_details()
end

local function quest_id(q)
  return q.volume .. "/" .. q.kind .. "/" .. q.id
end

local function quest_title(q)
  return q.title or (q.kind == "story" and "Main story" or "Side quest")
end

function A.quest_page(width, details_width)
  local quest, focus = choose("quests", game.quests, width, function(q)
    local id = quest_id(q)
    return id, quest_title(q), savedata.tracking == id and "Pinned" or q.kind
  end)
  if not quest then ui.text_disabled("No active quests") return end
  A.details("quest", details_width, selected.quests)
  A.tip_title(quest_title(quest))
  for _, task in ipairs(quest.tasks) do
    ui.text_wrapped((task.done and "[x]  " or "[ ]  ") .. task.text)
  end
  local id = selected.quests
  local pinned, controller = savedata.tracking == id, A.controller()
  local toggle = focus
  if not controller then
    if focus then ui.focus_next() end
    toggle = A.button("##pin", pinned and "Unpin" or "Pin to HUD", 156 * A.s, 32 * A.s)
  end
  if toggle then
    pinned = not pinned
    savedata.tracking = pinned and id or nil
  end
  if controller then
    A.hints({ { nil, "ok", pinned and "Pinned to HUD  /  Unpin" or "Pin to HUD" } })
  end
  A.end_details()
end

A.context["Aero: objective"] = function()
  if ui.menu_item("Unpin") then savedata.tracking = nil end
end

on("frame", function()
  if not savedata.tracking or not A.in_world() or A.open.hub or menu.current() or game.dialog then return end
  for _, quest in ipairs(game.quests) do
    if savedata.tracking == quest_id(quest) then
      local title = "Aero: objective"
      local x = A.at(0.014, 0.02)
      ui.set_next_window_pos(x, A.below_info, "always")
      if A.begin(title, { no_title = true, no_saved = true, auto_resize = true }) then
        ui.drag_header(27 * A.s)
        A.tip_title(A.fit(quest_title(quest), 288 * A.s, 17))
        ui.push_text_wrap(300 * A.s)
        for _, task in ipairs(quest.tasks) do
          if not task.done then ui.text_wrapped(task.text) break end
        end
        ui.pop_text_wrap()
      end
      A.finish()
      return
    end
  end
end)

function A.trader_page(width, details_width)
  if game.place.kind ~= "town" then ui.text_disabled("Visit a root town to see traders.") return end
  ui.set_next_item_width(width)
  local _, value = ui.input_text("##find", search, 60, { hint = "Find trader or offer" })
  search = value
  local offers, query = {}, search:lower()
  for _, trader in ipairs(game.town_traders) do
    local matches = trader.name:lower():find(query, 1, true)
    for _, it in ipairs(trader.offers) do
      if matches or it.name:lower():find(query, 1, true) then
        offers[#offers + 1] = { trader = trader, item = it }
      end
    end
  end
  local offer = choose("traders", offers, width, function(o)
    local it = o.item
    return o.trader.id .. "/" .. it.category .. "/" .. it.id, it.name, o.trader.name
  end)
  if not offer then ui.text_disabled("No offers found") return end
  A.details("trader", details_width, selected.traders)
  local it, trader = offer.item, offer.trader
  A.tip_title(trader.name)
  ui.text_disabled(trader.distance and string.format("%.0f away", trader.distance) or "Out of sight")
  ui.text_colored(it.affordable and A.C.good or A.C.number, it.affordable and "Affordable" or "More items needed")
  for _, want in ipairs(it.wants or {}) do ui.text(want.name .. "  x" .. want.count) end
  if it.worth then ui.text("Value  " .. it.worth) end
  A.item_body(it.category, it.id, it.count)
  A.end_details()
end
