-- The lists are refreshed by the game. Keep IDs across refreshes.
local selected, search = {}, ""

local function choose(id, items, width, label)
  items = A.sorted(id, items)
  -- The selected row can move or scroll out of view between frames.
  local position
  for index, item in ipairs(items) do
    if label(item) == selected[id] then position = index break end
  end
  local current, focus = A.page_list(id, items, width, function(item, _, width)
    local key, title, note = label(item)
    local clicked, _, x, y = A.row("##entry" .. key, width, 30 * A.s, key == selected[id])
    local dl, s = ui.draw_list(), A.s
    A.text(dl, x + 10 * s, y + 6 * s, A.C.text, A.fit(title, width - A.width(note, 13 * s) - 30 * s, 14), 14, nil, true)
    A.text(dl, x + width - 8 * s, y + 7 * s, A.C.number, note, 13, "right", true)
    return clicked
  end, position)
  ui.same_line(0, 14 * A.s)
  current = current or items[position or 1]
  selected[id] = current and label(current)
  return current, focus
end

local AREAS = { town = "In a root town", field = "In a field", dungeon = "In a dungeon" }
local pressed_action

local function player_details(player, focus, confirm)
  ui.text_disabled(AREAS[player.area] or "Online")
  if player.in_party then ui.text(player.leader and "Leads your party" or "In your party") end

  local action = player.in_party and "trade_request" or "party_invite"
  local ok, reason = menu.can(action, player)
  local can_remove = player.in_party and menu.can("party_remove_player", player)
  if confirm and confirm.peer ~= player.peer then confirm = nil end
  local w, h = 202 * A.s, 32 * A.s
  if ok or player.in_party then
    -- Keep navigation focus from Invite to Trade, but never carry a mouse press across actions.
    local mouse = input.last_device() == "mouse"
    if ok and (focus or confirm and not can_remove and not mouse) then ui.focus_next() end
    local label = player.in_party and "Ask to trade" or "Invite"
    local clicked = A.button("##request", label, w, h, { disabled = not ok })
    if ui.is_item_clicked() then pressed_action = action end
    if clicked and (not mouse or pressed_action == action) then
      if A.act(action, player) and player.in_party then A.toast("Asked " .. player.name .. " to trade", A.C.good) end
    end
    if reason == "busy" and menu.current() then ui.text_disabled("Open Live Personal to trade.") end
  elseif reason == "party full" then ui.text_disabled("Your party is full.")
  elseif reason == "not the party's leader" then ui.text_disabled("Only the party's leader can invite.") end

  if not can_remove then return end
  if focus and not ok then ui.focus_next() end
  local asking = confirm and confirm.t and ui.time() - confirm.t < 4
  if A.button("##remove", asking and "Confirm removal" or "Remove from party", w, h) then
    if not asking then return { peer = player.peer, t = ui.time() } end
    A.act("party_remove_player", player)
    confirm.t = nil
  end
  if ui.is_item_focused() then return confirm or { peer = player.peer } end
end

local function party_list()
  local players = game.players
  if not players or #players == 0 then return game.members end
  return table.move(game.members, 1, #game.members, #players + 1, { table.unpack(players) })
end

function A.party_page(width, details_width, confirm)
  local member, focus = choose("party", party_list(), width, function(m)
    if m.peer then return "player" .. m.peer, m.name, m.in_party and "Party" or "Online" end
    return m.id, m.name, m.in_party and "Party" or m.available and "Available" or "Offline"
  end)
  if not member then ui.text_disabled("No member addresses yet") return end
  A.details("party", details_width, selected.party)
  ui.push_id(selected.party)
  A.tip_title(member.name)
  ui.text((member.job_name or "") .. "    Lv " .. (member.level or "?"))
  local pending
  if member.peer then
    pending = player_details(member, focus, confirm)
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
  ui.pop_id()
  A.end_details()
  return pending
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
