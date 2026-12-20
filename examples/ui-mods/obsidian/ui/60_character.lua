-- The character window, standing in for the game's Personal menu (menu.replace "personal"):
-- the party's status (stats tables), their equipment (Kite changes his: menu.act "equip"), the
-- spellbook (menu.act "use_skill" on a target picked from a combo; skills drag to the action
-- bar), the party (game.members, menu.act "party_add"/"party_remove"/"party_disband"; online, the other
-- players: game.players, menu.act "party_invite"/"party_leave"/"party_remove_player"/"trade_request"), the area
-- (game.area_info: the Area Info page's keywords, level, element and STATUS), Gate Out and Log
-- Out where the game's menu offers them (menu.can, menu.act "gate_out"/"log_out", asked first), and
-- the bags. Equipping and casting work with the Personal menu open, or with none when the game could
-- open it (game.personal_ready). On a field a server runs, the Personal button opens this window
-- and not the game's menu (menu.claim, on "menu_claimed"): the game's menu would stop Kite's game
-- while the world goes on, and there the actions work in battle too; "Game's menu" opens the game's
-- own this once (menu.open). Replacing the menu, "Game's menu" gives the game's menu back (menu.release); Close
-- closes it (menu.close). Also: a merchant's window beside the game's shop (game.shop, menu.act "buy"), and
-- a Chaos Gate panel (game.gate) that warps (menu.act "gate").

local tab = 1
local member = 1
local open_slot = nil
local cast_target = 1

local TABS = { "Status", "Equipment", "Skills", "Party", "Area" }
local confirming = nil -- "gate_out" or "log_out" while it asks
local SLOT_CATEGORY = { Head = 6, Body = 7, Hand = 8, Leg = 9 }

-- The Personal actions (menu.act use_item, use_skill, equip, discard) work with the game's Personal
-- menu open, or with no menu open when it could open now (game.personal_ready).
local function personal_open()
  local m = menu.current()
  return (m and m.id == "personal") or game.personal_ready
end

-- ---------------------------------------------------------------- status

local function status(c)
  local s = O.s
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local face = 76 * s
  if O.portrait(c) then
    local p = O.portrait(c)
    O.panel(dl, x, y, x + face, y + face)
    dl:game_image(p.file, p.texture, x + 2, y + 2, x + face - 2, y + face - 2, nil, p.u0, p.v0, p.u1, p.v1)
  end
  local tx = x + face + 10 * s
  ui.push_font(settings.font, 20 * s)
  O.text(dl, tx, y, O.name_color(c), c.name, 20)
  ui.pop_font()
  O.text(dl, tx, y + 24 * s, O.C.dim, "Level " .. c.level .. "  " .. (c.job_name or ""), 13)
  if c.job then O.icon(dl, "class_" .. c.job, tx + 200 * s, y + 2 * s, tx + 224 * s, y + 26 * s) end
  local bw = 230 * s
  O.bar(dl, tx, y + 44 * s, bw, 10 * s, c.hp / math.max(1, c.hp_max), O.C.hp)
  O.text(dl, tx + bw + 6 * s, y + 41 * s, O.C.text, c.hp .. " / " .. c.hp_max .. " HP", 12)
  O.bar(dl, tx, y + 60 * s, bw, 10 * s, (c.sp or 0) / math.max(1, c.sp_max or 1), O.C.sp)
  O.text(dl, tx + bw + 6 * s, y + 57 * s, O.C.text, (c.sp or 0) .. " / " .. (c.sp_max or 0) .. " SP", 12)
  ui.dummy(400 * s, face + 6 * s)
  if c.exp_next then
    ui.progress((1000 - c.exp_next) / 1000, 0, 18 * s, (1000 - c.exp_next) .. " / 1000 EXP", O.C.exp, O.C.bg_dark)
  end
  O.header("Stats")
  if c.stats and #c.stats > 0 then
    -- The stats in two tables side by side: attack and defence, then the elements.
    local half = math.ceil(#c.stats / 2)
    if ui.begin_table("stats", 4, { row_bg = true, sizing_fixed = true }) then
      ui.table_setup_column("##n1", 130 * s)
      ui.table_setup_column("##v1", 60 * s)
      ui.table_setup_column("##n2", 130 * s)
      ui.table_setup_column("##v2", 60 * s)
      for i = 1, half do
        ui.table_next_row()
        for j = 0, 1 do
          local st = c.stats[i + j * half]
          ui.table_next_column()
          if st then ui.text_colored(O.C.dim, st.name) end
          ui.table_next_column()
          if st then ui.text(tostring(st.value)) end
        end
      end
      ui.end_table()
    end
  else
    ui.text_disabled("(the game shows the party's stats only)")
  end
  if c.effects and #c.effects > 0 then
    O.header("Effects")
    for _, e in ipairs(c.effects) do ui.bullet_text(e.name .. "  " .. e.value) end
  end
end

-- ---------------------------------------------------------------- equipment

local function candidates(c, slot)
  local cat = slot == "Weapon" and c.job or SLOT_CATEGORY[slot]
  local list = {}
  for _, it in ipairs(game.items) do
    if it.category == cat then list[#list + 1] = it end
  end
  return list
end

local function equipment(c)
  local s = O.s
  local kite = c.key == game.player.key
  for _, e in ipairs(c.equipment or {}) do
    ui.push_id(e.slot)
    local x, y = ui.cursor_screen_pos()
    local w = 380 * s
    local h = 40 * s
    local clicked = ui.invisible_button("##slot", w, h)
    local hovered = ui.is_item_hovered()
    local dl = ui.draw_list()
    O.panel(dl, x, y, x + w, y + h)
    if hovered or open_slot == e.slot then dl:rect(x, y, x + w, y + h, settings.accent) end
    dl:image("icons/ui_slot.png", x + 3 * s, y + 3 * s, x + h - 3 * s, y + h - 3 * s)
    if e.item then
      O.icon(dl, O.item_icon(e.item), x + 5 * s, y + 5 * s, x + h - 5 * s, y + h - 5 * s)
      O.text(dl, x + h + 6 * s, y + 4 * s, O.C.text, e.item.name, 14)
      if hovered then O.item_tooltip(e.item.category, e.item.id) end
    else
      O.text(dl, x + h + 6 * s, y + 4 * s, O.C.faint, "(nothing)", 14)
    end
    O.text(dl, x + h + 6 * s, y + 21 * s, O.C.dim, e.slot, 11)
    if clicked then open_slot = open_slot ~= e.slot and e.slot or nil end
    if open_slot == e.slot then
      ui.indent(h)
      local list = candidates(c, e.slot)
      if not kite then
        ui.text_disabled("Only Kite's own items are known: trade " .. c.name .. " equipment in the game's menu.")
      elseif #list == 0 then
        ui.text_disabled("No " .. e.slot:lower() .. " equipment in the bags.")
      end
      for _, it in ipairs(kite and list or {}) do
        ui.push_id(it.category * 1000 + it.id)
        O.icon_item(O.item_icon(it), 20 * s)
        ui.same_line()
        local inf = game.item_info(it.category, it.id)
        local need = inf and inf.level and inf.level > c.level
        local label = it.name .. (inf and inf.level and ("  (Lv " .. inf.level .. ")") or "")
        if need then ui.push_style_color("text", O.C.bad) end
        if ui.selectable(label) then
          local ok, why = menu.act("equip", c.key, it)
          if ok then open_slot = nil else O.toast("Equip: " .. why, O.C.bad) end
        end
        if need then ui.pop_style_color() end
        if ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
        ui.pop_id()
      end
      ui.unindent(h)
    end
    ui.pop_id()
  end
  if not personal_open() then ui.text_disabled("Equipment can't change now (a menu, a scene or a battle).") end
end

-- ---------------------------------------------------------------- the spellbook

local function targets(info)
  local list = {}
  if info.target == "party" then
    for _, c in ipairs(game.party) do list[#list + 1] = c end
  else
    for _, e in ipairs(game.enemies) do if not e.dead then list[#list + 1] = e end end
  end
  return list
end

local function spellbook(c)
  local s = O.s
  local kite = c.key == game.player.key
  if not c.skills or #c.skills == 0 then ui.text_disabled("No skills.") return end
  -- A target for party skills and one for enemy skills, picked in combos.
  local party_names, enemy_names = {}, {}
  for _, p in ipairs(game.party) do party_names[#party_names + 1] = p.name end
  local enemies = {}
  for _, e in ipairs(game.enemies) do if not e.dead then enemies[#enemies + 1] = e; enemy_names[#enemy_names + 1] = e.name .. " Lv " .. e.level end end
  if kite then
    ui.set_next_item_width(180 * s)
    local _
    _, cast_target = ui.combo("Party target", math.min(cast_target, math.max(1, #party_names)), #party_names > 0 and party_names or { "-" })
    ui.same_line()
    ui.text_disabled(#enemies > 0 and ("Enemy skills: " .. (game.target and game.target.name or enemy_names[1])) or "No enemy near")
  end
  for _, kind in ipairs(O.SKILL_KINDS) do
    local list = {}
    for _, sk in ipairs(c.skills) do if sk.kind == kind then list[#list + 1] = sk end end
    if #list > 0 and ui.collapsing_header(O.SKILL_KIND_NAMES[kind] .. "  (" .. #list .. ")##" .. kind, true) then
      for _, sk in ipairs(list) do
        ui.push_id(sk.id)
        -- The icon as a button (an image alone has no id: ImGui won't start a drag from it, and a
        -- press on it moves the window instead), drawn over; the icon and the name both drag.
        local ix, iy = ui.cursor_screen_pos()
        ui.invisible_button("##icon", 26 * s, 26 * s)
        O.icon(ui.draw_list(), O.skill_icon(kind), ix, iy, ix + 26 * s, iy + 26 * s, (sk.usable or not kite) and nil or 0xff707070)
        local function drag()
          if ui.begin_drag_source() then
            ui.set_drag_payload("skill", tostring(sk.id))
            O.icon_item(O.skill_icon(kind), 36 * s)
            ui.text(sk.name)
            ui.end_drag_source()
          end
        end
        drag()
        if ui.is_item_hovered() then O.skill_tooltip(sk.id) end
        ui.same_line()
        local label = string.format("%s  %s", sk.name, sk.sp_cost > 0 and (sk.sp_cost .. " SP") or "")
        local picked = ui.selectable(label)
        drag()
        if picked and kite then
          local info = game.skill_info(sk.id)
          local t
          if info and info.target == "party" then
            t = game.party[cast_target] and game.party[cast_target].key
          else
            t = (game.target and not O.is_party(game.target.key) and game.target.key) or (enemies[1] and enemies[1].key)
          end
          local ok, why = menu.act("use_skill", sk.id, t)
          if not ok then O.toast(sk.name .. ": " .. why, O.C.bad) end
        end
        if ui.is_item_hovered() then O.skill_tooltip(sk.id) end
        ui.pop_id()
      end
    end
  end
  if kite and not personal_open() then ui.text_disabled("Skills can't be used now (a menu, a scene or a battle).") end
  if input.use_skill then ui.text_disabled("Drag a skill onto the action bar to keep it there.") end
end

-- ---------------------------------------------------------------- the party

-- The Party menu's pages, done here: who's in the party (Remove), everyone on the Member Address
-- list (Invite: the game's call, as Party > Add), and Disband. Town only, as the game's menu.
local function party_page()
  local s = O.s
  local town = game.place and game.place.kind == "town"
  local function act(...)
    local ok, why = menu.act(...)
    if not ok then O.toast("Party: " .. why, O.C.bad) end
  end
  O.header("In the party")
  for i, c in ipairs(game.party) do
    ui.push_id(i)
    O.icon_item(c.job and ("class_" .. c.job) or "class_0", 20 * s)
    ui.same_line()
    ui.text_colored(O.name_color(c), c.name)
    ui.same_line()
    ui.text_disabled("Lv " .. c.level .. "  " .. (c.job_name or ""))
    if i > 1 then
      ui.same_line()
      if ui.small_button("Remove") then act("party_remove", c.key) end
    end
    ui.pop_id()
  end
  if #game.party > 1 and ui.small_button("Disband") then act("party_disband") end
  O.header("Member Address")
  local members = game.members or {}
  if #members == 0 then ui.text_disabled("No one yet.") end
  if ui.begin_table("members", 4, { row_bg = true, sizing_fixed = true }) then
    for i, mb in ipairs(members) do
      ui.push_id(100 + i)
      ui.table_next_row()
      ui.table_next_column()
      ui.text(mb.name)
      ui.table_next_column()
      ui.text_disabled((mb.job_name or "") .. "  Lv " .. mb.level)
      ui.table_next_column()
      ui.text_colored(mb.in_party and O.C.good or (mb.available and O.C.text or O.C.dim), mb.in_party and "in the party" or (mb.available and "free" or "busy"))
      ui.table_next_column()
      if not mb.in_party and mb.available and #game.party < 3 then
        if ui.small_button("Invite") then act("party_add", mb) end
      end
      ui.pop_id()
    end
    ui.end_table()
  end
  if not town then ui.text_disabled("The party only changes in a town.") end
  -- Online: the other players, asked as the Online (F4) window does. Their answer is on("party_invite")
  -- (80_toasts.lua). A player in the party who is here can be asked to trade (menu.act "trade_request",
  -- as the game's Party menu's Trade: its menus open when they say yes; on("trade_request") toasts).
  local players = game.players or {}
  if #players == 0 then return end
  O.header("Players online")
  if menu.can("party_leave") and ui.small_button("Leave the players' party") then act("party_leave") end
  if ui.begin_table("players", 3, { row_bg = true, sizing_fixed = true }) then
    for i, p in ipairs(players) do
      ui.push_id(1000 + i)
      ui.table_next_row()
      ui.table_next_column()
      ui.text_colored(p.in_party and O.C.good or O.C.text, p.name)
      ui.table_next_column()
      ui.text_disabled((p.job_name or "") .. "  Lv " .. p.level .. (p.leader and "  leader" or ""))
      ui.table_next_column()
      if menu.can("party_invite", p) then
        if ui.small_button("Invite") then act("party_invite", p) end
      elseif menu.can("party_remove_player", p) then
        if ui.small_button("Remove") then act("party_remove_player", p) end
      end
      if menu.can("trade_request", p) then
        ui.same_line()
        if ui.small_button("Trade") then act("trade_request", p) end
      end
      ui.pop_id()
    end
    ui.end_table()
  end
end

-- ---------------------------------------------------------------- the area

-- The Area Info page: the area's three keywords, its Battle Level and Element, and which keyword
-- decides each part of it (the gate's STATUS grid, drawn below for the gate too).
local function area_page()
  local a = game.area_info
  if not a then ui.text_disabled("Area information is for fields and dungeons.") return end
  O.header("Area information")
  ui.push_font(settings.font, 18 * O.s)
  ui.text_colored(settings.accent, table.concat(a.words, "  "))
  ui.pop_font()
  O.status_grid(a.words, O.s, a)
end

-- ---------------------------------------------------------------- the window

local function character_window(replacing)
  local title = "Character"
  local x, y = O.at(0.5, 0.45)
  ui.set_next_window_pos(x, y, "first", 0.5, 0.5)
  ui.set_next_window_size(560 * O.k(title), 470 * O.k(title), "first")
  if O.begin(title, { no_collapse = true }) then
    local s = O.s
    -- The party down the left, by their faces.
    member = math.max(1, math.min(member, #game.party)) -- (not 0 while the party is still empty)
    ui.begin_child("##members", 64 * s, 0)
    for i, c in ipairs(game.party) do
      ui.push_id(i)
      local px, py = ui.cursor_screen_pos()
      if ui.invisible_button("##m", 56 * s, 56 * s) then member = i; open_slot = nil end
      if ui.is_item_hovered() then ui.tooltip(c.name .. "  Lv " .. c.level .. "  " .. (c.job_name or "")) end
      local dl = ui.draw_list()
      O.panel(dl, px, py, px + 56 * s, py + 56 * s)
      if O.portrait(c) then
        local p = O.portrait(c)
        dl:game_image(p.file, p.texture, px + 2, py + 2, px + 56 * s - 2, py + 56 * s - 2, nil, p.u0, p.v0, p.u1, p.v1)
      end
      if i == member then dl:rect(px, py, px + 56 * s, py + 56 * s, settings.accent, 0, 2) end
      ui.pop_id()
    end
    ui.end_child()
    ui.same_line()
    ui.begin_group()
    for i, name in ipairs(TABS) do
      if O.button("##tab" .. i, name, 78 * s, 24 * s, tab == i) then tab = i end
      ui.same_line()
    end
    if O.button("##bags", "Bags", 70 * s, 24 * s, O.open.bags, "item_10") then O.open.bags = not O.open.bags end
    ui.begin_child("##page", 0, -30 * s)
    local c = game.party[member]
    if tab == 4 then party_page() elseif tab == 5 then area_page()
    elseif c then
      if tab == 1 then status(c) elseif tab == 2 then equipment(c) else spellbook(c) end
    end
    ui.end_child()
    -- The buttons along the bottom.
    if replacing then
      if O.button("##release", "Game's menu", 110 * s, 22 * s) then
        settings.replace_personal = false
        menu.release("personal")
      end
      if ui.is_item_hovered() then ui.tooltip("Show the game's own Personal menu (Obsidian's settings turn this back on)") end
      ui.same_line()
      if O.button("##close", "Close", 80 * s, 22 * s) then menu.close() end
    else
      if game.personal_ready then -- (the game's own menu once, past the claim: the key items' readings and the like)
        if O.button("##gamemenu", "Game's menu", 110 * s, 22 * s) and menu.open("personal") then O.open.character = false end
        if ui.is_item_hovered() then ui.tooltip("Open the game's own Personal menu this once") end
        ui.same_line()
      end
      if O.button("##close", "Close", 80 * s, 22 * s) then O.open.character = false end
    end
    -- Gate Out and Log Out, where the game's menu would offer them, asked first as the menu asks.
    for _, a in ipairs({ { "gate_out", "Gate Out", "Back to the root town?" }, { "log_out", "Log Out", "Log out to the log-in screen?" } }) do
      if menu.can(a[1]) then
        ui.same_line()
        if confirming == a[1] then
          ui.text_colored(O.C.gold, a[3])
          ui.same_line()
          if ui.small_button("Yes") then
            confirming = nil
            local ok, why = menu.act(a[1])
            if not ok then O.toast(a[2] .. ": " .. why, O.C.bad) end
          end
          ui.same_line()
          if ui.small_button("No") then confirming = nil end
        elseif O.button("##" .. a[1], a[2], 90 * s, 22 * s) then
          confirming = a[1]
        end
      end
    end
    ui.end_group()
  end
  O.finish()
end

-- ---------------------------------------------------------------- a merchant

local buy_count = {}

local function merchant_window()
  local shop = game.shop
  local title = "Merchant"
  local x, y = O.at(0.03, 0.08)
  ui.set_next_window_pos(x, y, "first")
  if O.begin(title, { auto_resize = true, no_collapse = true }) then
    local s = O.s
    local gold = game.player and game.player.gold or 0
    ui.text_colored(settings.accent, (shop.kind:gsub("^%l", string.upper)) .. " for sale")
    ui.same_line(300 * s)
    ui.text_colored(O.C.gold, O.short(gold) .. " GP")
    if ui.begin_table("wares", 4, { row_bg = true, sizing_fixed = true }) then
      ui.table_setup_column("##i", 24 * s)
      ui.table_setup_column("Item", 170 * s)
      ui.table_setup_column("Price", 60 * s)
      ui.table_setup_column("##buy", 130 * s)
      ui.table_headers_row()
      for _, it in ipairs(shop.items) do
        local k = it.category .. ":" .. it.id
        ui.push_id(k)
        ui.table_next_row()
        ui.table_next_column()
        O.icon_item(O.item_icon(it), 20 * s)
        ui.table_next_column()
        ui.text(it.name)
        if ui.is_item_hovered() then O.item_tooltip(it.category, it.id) end
        ui.table_next_column()
        ui.text_colored(gold >= (it.price or 0) and O.C.gold or O.C.bad, O.short(it.price or 0))
        ui.table_next_column()
        local n = buy_count[k] or 1
        ui.set_next_item_width(60 * s)
        local _
        _, n = ui.slider_int("##n", n, 1, 9)
        buy_count[k] = n
        ui.same_line()
        if ui.small_button("Buy") then
          local ok, why = menu.act("buy", it, n)
          if ok then O.toast("Bought " .. n .. " " .. it.name, O.C.gold, O.item_icon(it)) else O.toast("Buy: " .. why, O.C.bad) end
        end
        ui.pop_id()
      end
      ui.end_table()
    end
    -- Kite's items, sold for what the shop pays (game.item_info's sell_price); locked ones stay.
    if ui.collapsing_header("Sell", settings.replace_menus) then
      if ui.begin_table("sell", 4, { row_bg = true, sizing_fixed = true }) then
        ui.table_setup_column("##i", 24 * s)
        ui.table_setup_column("Item", 170 * s)
        ui.table_setup_column("Pays", 60 * s)
        ui.table_setup_column("##sell", 130 * s)
        for _, it in ipairs(game.items or {}) do
          local info = game.item_info(it.category, it.id) or {}
          local k = "s" .. it.category .. ":" .. it.id
          ui.push_id(k)
          ui.table_next_row()
          ui.table_next_column()
          O.icon_item(O.item_icon(it), 20 * s)
          ui.table_next_column()
          ui.text(it.name .. (it.count > 1 and ("  x" .. it.count) or ""))
          if ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
          ui.table_next_column()
          ui.text_colored(O.C.gold, O.short(info.sell_price or 0))
          ui.table_next_column()
          if O.locked(it) then
            ui.text_disabled("locked")
          else
            local n = math.min(buy_count[k] or 1, it.count)
            ui.set_next_item_width(60 * s)
            local _
            _, n = ui.slider_int("##n", n, 1, math.max(1, it.count))
            buy_count[k] = n
            ui.same_line()
            if ui.small_button("Sell") then
              local ok, why = menu.act("sell", it, n)
              if ok then O.toast("Sold " .. n .. " " .. it.name, O.C.gold, "data_gold") else O.toast("Sell: " .. why, O.C.bad) end
            end
          end
          ui.pop_id()
        end
        ui.end_table()
      end
    end
  end
  O.finish()
  O.menu_window("shop")
end

-- ---------------------------------------------------------------- the Chaos Gate

local picked = { 1, 1, 1 }
local gate_tab = 1
local rolled = nil
local warping = nil

-- A warp, as the gate's own (menu.act "gate"): the click is the confirm.
local function warp(w)
  local ok, why = menu.act("gate", w[1], w[2], w[3])
  if ok then
    warping = (game.gate.server_name or "") .. " " .. table.concat(w, " ")
    O.toast("Warping to " .. table.concat(w, " "), O.C.drain, "data_place")
  else
    O.toast("Gate: " .. why, O.C.bad)
  end
end

local function warp_town(t)
  local ok, why = menu.act("gate_town", t.server)
  if ok then warping = t.name .. " Server" else O.toast("Gate: " .. why, O.C.bad) end
end

-- The gate's STATUS window for three words (game.gate_status): a row per part of the area, a
-- square per word that affects it, the one that decides it in the accent colour, as the game's
-- own gate marks them.
local function status_grid(w, s, st)
  st = st or game.gate_status(w[1], w[2], w[3]) -- (or one already worked out: game.area_info)
  if not st then return end
  -- The Warp/Cancel screen's Battle Level and Element, once the game has worked them out.
  if st.pending then
    ui.text_disabled("Battle level ...")
  else
    ui.text("Battle level")
    ui.same_line()
    ui.text_colored(settings.accent, tostring(st.battle_level))
    ui.same_line()
    ui.text("  Element")
    ui.same_line()
    ui.text_colored(settings.accent, st.element)
    if st.protected then
      ui.same_line()
      ui.text_colored(O.C.bad, "  Protected: the gate asks its hack questions first")
    end
  end
  local dl = ui.draw_list()
  local cell = 12 * s
  if ui.begin_table("##gstatus", 4, { sizing_fixed = true, row_bg = true }) then
    ui.table_next_row()
    ui.table_next_column()
    ui.text_disabled("STATUS")
    for n = 1, 3 do
      ui.table_next_column()
      ui.text_disabled(w[n])
    end
    for _, row in ipairs(st.rows) do
      ui.table_next_row()
      ui.table_next_column()
      ui.text(row.label)
      for n = 1, 3 do
        ui.table_next_column()
        local x, y = ui.cursor_screen_pos()
        y = y + 2 * s
        local r = row.ranks[n]
        if r then
          local a = r == 1 and 1 or r == 2 and 0.5 or 0.25
          dl:rect_filled(x, y, x + cell, y + cell, O.alpha(settings.accent, a))
          dl:rect(x, y, x + cell, y + cell, 0xff000000)
        else
          dl:rect(x, y, x + cell, y + cell, O.C.dim)
        end
        ui.dummy(cell, cell + 2 * s)
        if r and ui.is_item_hovered() then
          ui.tooltip(r == 1 and (w[n] .. " decides the " .. row.label:lower()) or (w[n] .. " affects it, outweighed"))
        end
      end
    end
    ui.end_table()
  end
  ui.text_disabled("The bright square decides that part of the area; fainter ones are outweighed.")
end
O.status_grid = status_grid -- (the character window's Area page, defined above it, draws it too)

-- A clickable keyword line (its STATUS in the tooltip).
local function keyword_line(g, w, color)
  local label = table.concat(w, "  ")
  if color then ui.push_style_color("text", color) end
  if ui.selectable(label .. "##" .. label) then warp(w) end
  if color then ui.pop_style_color() end
  if ui.is_item_hovered() then
    if ui.begin_tooltip() then
      ui.text("Warp to " .. (g.server_name or "") .. " " .. table.concat(w, " "))
      if w.note then ui.text_colored(settings.accent, w.note) end
      status_grid(w, O.s)
      ui.end_tooltip()
    end
  end
end

-- Three combos, one per column of the words Kite knows; true when every column has some.
local function word_pickers(g, s)
  local ready = true
  for col = 1, 3 do
    local list = g.words[col] or {}
    if #list == 0 then ready = false; list = { "-" } end
    picked[col] = math.min(picked[col], #list)
    ui.set_next_item_width(130 * s)
    local _
    _, picked[col] = ui.combo("##word" .. col, picked[col], list)
    if col < 3 then ui.same_line() end
  end
  return ready
end

-- Three words at random, one of each column, never a story area's keywords (as the game's own
-- Random draws again when they name one).
local function roll(g)
  local story = {}
  for _, e in ipairs(g.events or {}) do story[table.concat(e, "|")] = true end
  for _ = 1, 30 do
    rolled = {}
    for col = 1, 3 do
      local list = g.words[col] or {}
      rolled[col] = list[math.random(math.max(1, #list))] or "-"
    end
    if not story[table.concat(rolled, "|")] then return end
  end
end

-- Find Areas: the areas Kite's words make (game.gate_find, worked out by the game a few hundred a
-- frame) whose Battle Level is near his and whose enemies the party's elements hit (game.skill_info's
-- element against each enemy's weak_to: an Elemental Hit). Best first: most enemies hit, then the
-- nearest Battle Level.
local ELEMENTS = { "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" }
local find = nil -- { lo, hi, on = { element = true }, key, results } while the gate is open

-- The elements of the party's attack and magic skills (those present).
local function party_elements()
  local on = {}
  for _, c in ipairs(game.party or {}) do
    for _, sk in ipairs(c.skills or {}) do
      if sk.kind == "attack" or sk.kind == "magic" then
        local info = game.skill_info(sk.id)
        if info and info.element then on[info.element] = true end
      end
    end
  end
  return on
end

local function find_areas(g, s)
  local lv = game.player and game.player.level or 1
  if not find then find = { lo = math.max(1, lv - 3), hi = lv + 3, on = party_elements() } end
  ui.set_next_item_width(160 * s)
  _, find.lo = ui.slider_int("##flo", find.lo, 1, 99, "From level %d")
  ui.same_line()
  ui.set_next_item_width(160 * s)
  _, find.hi = ui.slider_int("##fhi", find.hi, 1, 99, "to %d")
  if find.hi < find.lo then find.hi = find.lo end
  ui.same_line()
  ui.text_disabled("Kite " .. lv)
  local wanted = {}
  for i, e in ipairs(ELEMENTS) do
    local _, v = ui.checkbox(e .. "##fel", find.on[e] or false)
    find.on[e] = v or nil
    if v then wanted[#wanted + 1] = e end
    if i < #ELEMENTS then ui.same_line() end
  end
  -- asked again only when the range or the elements change (the game keeps the scan)
  local key = find.lo .. "-" .. find.hi .. ":" .. table.concat(wanted, ",")
  if find.key ~= key then
    local r, why = game.gate_find({ min_level = find.lo, max_level = find.hi, elements = #wanted > 0 and wanted or nil })
    if not r then ui.text_disabled(why); return end
    if r.pending then
      ui.progress(r.scanned / math.max(1, r.total), 300 * s, 16 * s, "Reading the words: " .. r.scanned .. " / " .. r.total, settings.accent, O.C.bg_dark)
      return
    end
    -- rank: enemies an Elemental Hit takes, then the Battle Level nearest Kite's
    for _, a in ipairs(r.results) do
      a.hits = 0
      for _, e in ipairs(a.enemies) do
        if e.weak_to and find.on[e.weak_to] then a.hits = a.hits + 1 end
      end
    end
    table.sort(r.results, function(a, b)
      if a.hits ~= b.hits then return a.hits > b.hits end
      return math.abs(a.battle_level - lv) < math.abs(b.battle_level - lv)
    end)
    find.key, find.results = key, r.results
  end
  local r = { results = find.results }
  ui.text_disabled(#r.results == 0 and "No area of Kite's words is in that range." or (#r.results .. " areas"))
  ui.begin_child("##fres", 0, 0)
  if ui.begin_table("##ftab", 5, { sizing_fixed = true, row_bg = true }) then
    for i, a in ipairs(r.results) do
      if i > 200 then break end
      ui.table_next_row()
      ui.table_next_column()
      if O.button("##fw" .. i, "Warp", 54 * s, 20 * s, false) then warp(a.words) end
      ui.table_next_column()
      ui.text_colored(a.story and O.C.drain or settings.accent, table.concat(a.words, " "))
      if a.protected and ui.is_item_hovered() then ui.tooltip("Protected: the gate asks its hack questions first") end
      ui.table_next_column()
      ui.text("Lv " .. a.battle_level)
      ui.table_next_column()
      ui.text(a.element)
      ui.table_next_column()
      for k, e in ipairs(a.enemies) do
        local hit = e.weak_to and find.on[e.weak_to]
        if hit then ui.text_colored(O.C.good, e.name) else ui.text_disabled(e.name) end
        if ui.is_item_hovered() then
          ui.tooltip(e.name .. ", level " .. e.level .. (e.element and (", " .. e.element) or "")
            .. (e.weak_to and (": " .. e.weak_to .. " hits it elementally") or ""))
        end
        if k < #a.enemies then ui.same_line() end
      end
    end
    ui.end_table()
  end
  ui.end_child()
end

local GATE_TABS = { "Random", "New Keyword", "Word List", "Warp History", "Other Servers", "Find Areas" }

-- The gate's whole menu (menu.replace "gate"): its five pages as tabs.
local function gate_menu()
  local g = game.gate
  local title = "Chaos Gate##menu"
  local x, y = O.at(0.5, 0.40)
  ui.set_next_window_pos(x, y, "always", 0.5, 0.5)
  if O.begin(title, { no_title = true, auto_resize = true, no_collapse = true, no_saved = true }, 14, 12) then
    local s = O.s
    local dl = ui.draw_list()
    local hx, hy = ui.cursor_screen_pos()
    dl:image("icons/ui_logo.png", hx, hy, hx + 34 * s, hy + 34 * s, O.C.drain)
    ui.dummy(38 * s, 34 * s)
    ui.same_line()
    ui.begin_group()
    ui.push_font(settings.font, 22 * s)
    ui.text_colored(O.C.drain, "Chaos Gate")
    ui.pop_font()
    ui.text_disabled((g.server_name or "?") .. " Server")
    ui.end_group()
    if warping then
      ui.spacing()
      local t = ui.time() * 3
      ui.text_colored(O.alpha(O.C.drain, 0.6 + 0.4 * math.sin(t)), "Warping to " .. warping .. string.rep(".", 1 + math.floor(t) % 3))
      ui.dummy(460 * s, 1)
    else
      for i, name in ipairs(GATE_TABS) do
        if O.button("##gtab" .. i, name, 96 * s, 24 * s, gate_tab == i) then gate_tab = i end
        if i < #GATE_TABS then ui.same_line() end
      end
      ui.spacing()
      ui.begin_child("##gpage", (gate_tab == 6 and 700 or 540) * s, 330 * s) -- (Find Areas: room for the enemies)
      if gate_tab == 1 then
        ui.text_disabled("Three words Kite knows, drawn at random.")
        if not rolled then roll(g) end
        ui.push_font(settings.font, 24 * s)
        ui.text_colored(settings.accent, table.concat(rolled, "  "))
        ui.pop_font()
        ui.spacing()
        if O.button("##reroll", "Again", 90 * s, 24 * s) then roll(g) end
        ui.same_line()
        if O.button("##rwarp", "Warp", 90 * s, 24 * s, false, "data_place") then warp(rolled) end
        ui.spacing()
        status_grid(rolled, s)
      elseif gate_tab == 2 then
        ui.text_disabled("A word from each column.")
        local ready = word_pickers(g, s)
        ui.spacing()
        if O.button("##nwarp", "Warp", 90 * s, 24 * s, false, "data_place") and ready then
          warp({ g.words[1][picked[1]], g.words[2][picked[2]], g.words[3][picked[3]] })
        end
        if ready then
          ui.spacing()
          status_grid({ g.words[1][picked[1]], g.words[2][picked[2]], g.words[3][picked[3]] }, s)
        end
      elseif gate_tab == 3 then
        if #g.events == 0 then ui.text_disabled("No keywords from the story yet.") end
        for _, w in ipairs(g.events) do
          keyword_line(g, w, O.C.drain)
          if w.note then -- (where the keywords come from, as the game's Word List tells)
            ui.push_text_wrap(0)
            ui.text_colored(O.C.dim, w.note)
            ui.pop_text_wrap()
            ui.spacing()
          end
        end
      elseif gate_tab == 4 then
        if #g.recent == 0 then ui.text_disabled("No warps from this server yet.") end
        for _, w in ipairs(g.recent) do keyword_line(g, w) end
      elseif gate_tab == 6 then
        find_areas(g, s)
      else
        if #(g.towns or {}) == 0 then ui.text_disabled("No other server's town to go to now.") end
        for _, t in ipairs(g.towns or {}) do
          if O.button("##town" .. t.server, t.name .. " Server  Root Town", 260 * s, 28 * s, false, "data_place") then warp_town(t) end
        end
      end
      ui.end_child()
    end
    ui.separator()
    if O.button("##gclose", "Close", 90 * s, 22 * s) then menu.close() end
    ui.same_line()
    ui.text_disabled("Esc or Cancel closes it too")
  end
  O.finish()
end

-- Beside the game's own gate menu (when the replacement is off): the same lines to click.
local function gate_window()
  local g = game.gate
  local title = "Chaos Gate"
  local x, y = O.at(0.985, 0.36) -- (right, under the map: the game's gate menu is on the left)
  ui.set_next_window_pos(x, y, "first", 1, 0)
  if O.begin(title, { auto_resize = true, no_collapse = true }) then
    local s = O.s
    local m = menu.current()
    local main = m and m.page == "main" -- (a warp starts from the gate's first page)
    ui.text_colored(settings.accent, (g.server_name or "?") .. " Server")
    if not main then ui.text_disabled("Back on the gate's first page, click a line to warp.") end
    if #g.recent > 0 then
      O.header("Recent warps")
      for i = 1, math.min(5, #g.recent) do keyword_line(g, g.recent[i]) end
    end
    if #g.events > 0 then
      O.header("Keywords from the story")
      for _, w in ipairs(g.events) do keyword_line(g, w, O.C.drain) end
    end
    O.header("New keyword")
    local ready = word_pickers(g, s)
    ui.same_line()
    if O.button("##warp", "Warp", 60 * s, 20 * s, false, "data_place") and main and ready then
      warp({ g.words[1][picked[1]], g.words[2][picked[2]], g.words[3][picked[3]] })
    end
  end
  O.finish()
end

-- ---------------------------------------------------------------- each frame

local replacing = false
local gate_replacing = false

on("frame", function()
  if not O.in_world() then return end
  -- The Personal menu: ours while the setting's on (it must be asked again each time it changes).
  local want = settings.replace_personal
  if want ~= replacing then
    if want then menu.replace("personal"); menu.claim("personal") else menu.release("personal"); menu.unclaim("personal") end
    replacing = want
  end
  local m = menu.current()
  if replacing and m and m.id == "personal" then
    character_window(true)
  elseif O.open.character and not O.asking(m) then -- (a question comes first)
    character_window(false)
  end
  if settings.merchant and game.shop and m and m.id == "shop" then merchant_window() end
  -- The Chaos Gate: replaced while the setting's on, but for the hack questions of a protected
  -- area (the game's own, page "hack"), which go back to the game.
  local want_gate = settings.replace_gate and not (m and m.id == "gate" and m.page == "hack")
  if want_gate ~= gate_replacing then
    if want_gate then menu.replace("gate") else menu.release("gate") end
    gate_replacing = want_gate
  end
  if not (m and m.id == "gate") then warping = nil; rolled = nil; find = nil end
  if game.gate and m and m.id == "gate" then
    if gate_replacing then gate_menu() elseif settings.gate then gate_window() end
  end
end)

-- A reload runs the files again: replacing starts false, and the frame handler asks again.
on("load", function() replacing = false; gate_replacing = false end)

-- The Personal button on a field a server runs (menu.claim): this window, not the game's menu.
on("menu_claimed", function(id)
  if id == "personal" then O.open.character = not O.open.character end
end)
