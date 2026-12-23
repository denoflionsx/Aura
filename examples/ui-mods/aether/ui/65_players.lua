-- The Players window (online): everyone in the session, from game.players,
-- with their level, class, where they are and whether they're in Kite's
-- party; a Tell and an Invite button on each; and a friends list kept in the
-- settings, online or not. Opened with the "players" action or hotkey, or by
-- clicking "N online" in the chat window.
--
-- Invite, Remove (the party's leader) and Leave go through menu.act
-- (request 64); the answer to an invitation comes as on("party_invite").
-- Trade asks a party member in the same area to trade
-- (menu.act("trade_request"), request 65); the answer comes as
-- on("trade_request").

local AREA = { town = "Town", field = "Field", dungeon = "Dungeon", away = "Away" }

local status = nil   -- { text, t }: the last invite's answer

local function where(p)
  local a = AREA[p.area] or (p.area and tostring(p.area)) or ""
  if p.area == "dungeon" and p.floor then a = ("%s B%d"):format(a, p.floor) end
  return a
end

local function online_by_name()
  local by = {}
  for _, p in ipairs(type(game.players) == "table" and game.players or {}) do
    if p.name then by[p.name:lower()] = p end
  end
  return by
end

local function is_friend(name)
  for i, n in ipairs(settings.players.friends) do if n:lower() == name:lower() then return i end end
end

local REASON = { declined = "declined", ["party full"] = "the party is full", left = "left the session" }

local function act(what, p, done)
  if not (menu and menu.act) then status = { "Not available in this runtime.", ui.time() } return end
  -- (an older runtime has no such action, and may raise for it)
  local pc, ok, why = pcall(menu.act, what, p and p.peer)
  if not pc then ok, why = false, "unknown" end
  if ok then status = { done, ui.time() }
  elseif why == "unknown" then status = { "Needs a newer runtime" .. (what == "trade_request" and ": use the Party menu's Trade for now." or ": use Online (F4) for now."), ui.time() }
  else status = { ("Can't: %s."):format(tostring(why)), ui.time() } end
end

local function can(what, p)
  if not (menu and menu.can) then return false end
  local pc, ok = pcall(menu.can, what, p and p.peer)
  return pc and ok == true
end

-- Trading: while the runtime can say (menu.can), only where it would work;
-- on an older runtime, always (the click then says what to do instead).
local function can_trade(p)
  if not (menu and menu.can) then return true end
  local pc, ok, why = pcall(menu.can, "trade_request", p.peer)
  if not pc or why == "unknown" then return true end
  return ok == true or why == "busy"
end

local TRADE_REASON = { declined = "declined", busy = "is busy or has nothing to trade", left = "left the party" }
pcall(on, "trade_request", function(ev)
  if ev.accepted then status = { ("Trading with %s."):format(tostring(ev.name)), ui.time() }
  else status = { ("%s %s."):format(tostring(ev.name), TRADE_REASON[ev.reason] or tostring(ev.reason or "declined")), ui.time() } end
end)

-- (an older runtime has no such event: then no answers show)
pcall(on, "party_invite", function(ev)
  if ev.accepted then status = { tostring(ev.name) .. " joined the party.", ui.time() }
  else status = { ("%s: %s."):format(tostring(ev.name), REASON[ev.reason] or tostring(ev.reason or "declined")), ui.time() } end
end)

-- One player's row: name, level and class, where, then the buttons.
local function row(p, name)
  local g = settings.global
  ui.table_next_row()
  ui.table_next_column()
  local col = not p and g.subtext_color or (p.in_party and settings.chat.party_color) or g.text_color
  ui.text_colored(SUI.c(col), name .. ((p and p.leader) and " (leader)" or ""))
  ui.table_next_column()
  if p then ui.text(("Lv %s %s"):format(tostring(p.level or "?"), tostring(p.job_name or ""))) else ui.text_disabled("Offline") end
  ui.table_next_column()
  if p then ui.text_disabled(where(p)) end
  ui.table_next_column()
  ui.push_id(name)
  if p then
    if SUI.button("Tell", nil, nil) then SUI.chat_tell(p.name) end
    -- (request 65: asks them to trade, only with a party member in the same
    -- area; once they accept, the trade opens in the Trade window)
    if p.in_party and can_trade(p) then
      ui.same_line()
      if SUI.button("Trade", nil, nil) then act("trade_request", p, "Asked " .. p.name .. " to trade.") end
    end
    if not p.in_party then
      ui.same_line()
      if SUI.button("Invite", nil, nil) then act("party_invite", p, "Invited " .. p.name .. ".") end
    elseif can("party_remove_player", p) then
      ui.same_line()
      if SUI.button("Remove", nil, nil) then act("party_remove_player", p, p.name .. " was put out of the party.") end
    end
    ui.same_line()
  end
  local fi = is_friend(name)
  if SUI.button(fi and "Unfriend" or "Friend", nil, nil) then
    if fi then table.remove(settings.players.friends, fi) else table.insert(settings.players.friends, name) end
  end
  ui.pop_id()
end

local function table_of(id, list)
  if ui.begin_table(id, 4, { row_bg = true, sizing_fixed = true }) then
    for _, it in ipairs(list) do row(it[1], it[2]) end
    ui.end_table()
  end
end

SUI.register_window("Aether Players", "Players (online)")
on("frame", function()
  if SUI.free_hidden("Aether Players") then settings.players.open = false end
  local f = settings.players
  if not f.open or not settings.global.enabled then return end
  local u = ui.scale()
  ui.set_next_window_size(560 * u, 380 * u, "first")
  if SUI.begin_free("Aether Players", { no_collapse = true, on_close = function() f.open = false end }) then
    local by = online_by_name()
    if type(game.players) ~= "table" then
      ui.text_disabled("Players show in an online session (F4: Online).")
    end
    -- Friends first, online or not.
    if #f.friends > 0 then
      ui.text("Friends")
      local list = {}
      for _, n in ipairs(f.friends) do list[#list + 1] = { by[n:lower()], n } end
      table_of("friends", list)
      ui.spacing()
    end
    ui.text("Online")
    local list = {}
    for _, p in ipairs(type(game.players) == "table" and game.players or {}) do
      if p.name and not is_friend(p.name) then list[#list + 1] = { p, p.name } end
    end
    if #list == 0 then ui.text_disabled("No one else online.")
    else table_of("online", list) end
    if can("party_leave") then
      ui.spacing()
      if SUI.button("Leave the party", nil, nil) then act("party_leave", nil, "You left the party.") end
    end
    if status and ui.time() - status[2] < 6 then ui.spacing(); ui.text_disabled(status[1]) end
  end
  SUI.end_free()
end)
