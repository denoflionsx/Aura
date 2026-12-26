-- Cover supported interactions. The game still drives conversations and scenes.
local I = A.interactions
local titles = {
  shop = "Merchant", storage = "Storage", trade = "Trade", save = "Save", breeder = "Grunty breeder",
  chat = "Party orders", party = "Party", options = "Options", fountain = "Springs of Myst",
  npc = "Talk", party_member = "Party member", player = "Player", box = "Treasure",
  symbol = "Symbol", virus = "Virus core", idol = "Idol", dog = "Grunty", food = "Food",
  target = "Target", data_drain = "Data Drain", field_transfer = "Field transfer",
}

local function choices(m, o)
  if not o or #o.items == 0 then return false end
  for _, item in ipairs(o.items) do
    if item.label == "" then return false end
  end
  local heading = o.title ~= "" and o.title or nil
  -- Keep the tabs and footer in place as orders change.
  local rows = o.tabs and (#o.tabs == 2 and 2 or 8) or math.min(8, #o.items)
  local height = 108 + rows * 36
      + (o.question and (o.from and 92 or 64) or 0) + (o.tabs and 36 or heading and 26 or 0)
  return I.panel(titles[m.id], o.tabs and 496 or 456, height, function()
    if o.tabs then
      I.shoulders = "Category"
      local step = ui.category_step()
      local page = (o.page - 1 + step) % #o.tabs + 1
      if step ~= 0 then I.step(menu.page(page)) end
      local width = (ui.content_region_avail() - 6 * A.s * (#o.tabs - 1)) / #o.tabs
      for index, tab in ipairs(o.tabs) do
        if index > 1 then ui.same_line(0, 6 * A.s) end
        if A.button("##tab" .. index, A.fit(tab, width - 12 * A.s, 14), width, 30 * A.s, { selected = index == o.page })
            and index ~= o.page then I.step(menu.page(index)) end
        if step ~= 0 and index == page then ui.default_focus(true) end
      end
    elseif heading then I.line(heading) end
    if o.question then
      if o.from then I.line(o.from) end
      ui.text_wrapped(o.question)
    end
    I.list("list", o.items, rows, function(item, index, width)
      local gear = item.category and item
      local locked = gear and menu.protected(gear)
      local note = locked and "Locked" or gear and "x" .. item.count or index == o.current and "Active" or item.type
      if I.row(width, item.label, note, index == o.selected, locked or not item.enabled, gear) then
        I.step(menu.choose(index))
      end
    end)
  end)
end

local function draw(m)
  local id, page = m.id, m.page
  if id == "box" and game.box then return I.inventory("box_take") end
  local d = game.dialog
  local greeting = page == "main" and (id == "party_member" or id == "player")
  if page == "talk" or d and (d.kind == "choice" or d.kind == "narration" or not greeting and (d.waiting or d.speaker_key)) then return false end
  if id == "shop" and game.shop and (page == "buy" or page == "sell") then return I.inventory(page) end
  if id == "storage" and game.storage and (page == "deposit" or page == "withdraw") then return I.inventory(page) end
  if id == "trade" then
    if page == "present" then return I.inventory("present") end
    if game.trade and game.trade.stage == "choose" then return I.trade() end
    return false
  end
  if id == "breeder" and game.grunty then return I.inventory("grunty_feed") end
  if id == "save" and (game.save_cards or game.saves) then return I.save() end
  local options = menu.options()
  if id == "options" and page == "main" and #game.options > 0 then return I.options(options) end
  if options and d and not options.question and #d.full > 0 and (d.kind == "notice" or d.speaker and page == "main") then
    options.from, options.question = d.speaker, table.concat(d.full, "\n")
  end
  return choices(m, options)
end

on("menu_act", function(event)
  local state = I.state
  if state and state.pending == event.action then
    state.ask, state.pending, state.restore = nil, nil, true
    if event.ok then
      state.n = 1
      if event.action == "trade" then state.index, state.offer = nil, nil end
    end
  end
end)

on("frame", function()
  local world = A.in_world()
  local m = world and menu.current()
  if not m then I.original = false end
  local want
  if m and titles[m.id] and not I.original and settings[m.id == "shop" and "shop" or "interactions"] then
    local key = m.id .. "/" .. m.page
    if not I.state or I.state.key ~= key then I.state = { key = key, reset = true } end
    if m.closing or draw(m) and not I.original then want = m.id end
  end
  if not want and not (m and I.state and I.state.pending) then I.state = nil end
  -- The greeting and the action list open in the same game frame.
  local ready = world and settings.interactions and not m
  for id in pairs(titles) do
    A.menu(id, id == want or (id == "party_member" or id == "player") and ready)
  end
end)
