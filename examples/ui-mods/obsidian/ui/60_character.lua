-- The character window, standing in for the game's Personal menu (menu.replace "personal"):
-- the party's status (stats tables), their equipment (Kite changes his: menu.act "equip"), the
-- spellbook (menu.act "use_skill" on a target picked from a combo; skills drag to the action
-- bar), and the bags. "Game's menu" gives the game's menu back (menu.release); Close closes it
-- (menu.close). Also: a merchant's window beside the game's shop (game.shop, menu.act "buy"), and
-- a Chaos Gate panel (game.gate).

local tab = 1
local member = 1
local open_slot = nil
local cast_target = 1

local TABS = { "Status", "Equipment", "Skills" }
local SLOT_CATEGORY = { Head = 6, Body = 7, Hand = 8, Leg = 9 }

local function personal_open()
  local m = menu.current()
  return m and m.id == "personal"
end

-- ---------------------------------------------------------------- status

local function status(c)
  local s = O.s
  local dl = ui.draw_list()
  local x, y = ui.cursor_screen_pos()
  local face = 76 * s
  if c.portrait then
    local p = c.portrait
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
  if not personal_open() then ui.text_disabled("Changing equipment needs the Personal menu open.") end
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
        O.icon_item(O.skill_icon(kind), 26 * s, 26 * s, (sk.usable or not kite) and nil or 0xff707070)
        if ui.begin_drag_source() then
          ui.set_drag_payload("skill", tostring(sk.id))
          O.icon_item(O.skill_icon(kind), 36 * s)
          ui.text(sk.name)
          ui.end_drag_source()
        end
        if ui.is_item_hovered() then O.skill_tooltip(sk.id) end
        ui.same_line()
        local label = string.format("%s  %s", sk.name, sk.sp_cost > 0 and (sk.sp_cost .. " SP") or "")
        if ui.selectable(label) and kite then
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
  if kite and not personal_open() then ui.text_disabled("Using skills needs the Personal menu open.") end
  if O.online then ui.text_disabled("Drag a skill onto the action bar to keep it there.") end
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
    member = math.min(member, #game.party)
    ui.begin_child("##members", 64 * s, 0)
    for i, c in ipairs(game.party) do
      ui.push_id(i)
      local px, py = ui.cursor_screen_pos()
      if ui.invisible_button("##m", 56 * s, 56 * s) then member = i; open_slot = nil end
      if ui.is_item_hovered() then ui.tooltip(c.name .. "  Lv " .. c.level .. "  " .. (c.job_name or "")) end
      local dl = ui.draw_list()
      O.panel(dl, px, py, px + 56 * s, py + 56 * s)
      if c.portrait then
        local p = c.portrait
        dl:game_image(p.file, p.texture, px + 2, py + 2, px + 56 * s - 2, py + 56 * s - 2, nil, p.u0, p.v0, p.u1, p.v1)
      end
      if i == member then dl:rect(px, py, px + 56 * s, py + 56 * s, settings.accent, 0, 2) end
      ui.pop_id()
    end
    ui.end_child()
    ui.same_line()
    ui.begin_group()
    for i, name in ipairs(TABS) do
      if O.button("##tab" .. i, name, 92 * s, 24 * s, tab == i) then tab = i end
      ui.same_line()
    end
    if O.button("##bags", "Bags", 70 * s, 24 * s, O.open.bags, "item_10") then O.open.bags = not O.open.bags end
    ui.begin_child("##page", 0, -30 * s)
    local c = game.party[member]
    if c then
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
      if O.button("##close", "Close", 80 * s, 22 * s) then O.open.character = false end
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
    ui.text_disabled("Sell from the Bags: click an item in the shop's Sell page.")
  end
  O.finish()
end

-- ---------------------------------------------------------------- the Chaos Gate

local function gate_window()
  local g = game.gate
  local title = "Chaos Gate"
  local x, y = O.at(0.01, 0.02)
  ui.set_next_window_pos(x, y, "first")
  if O.begin(title, { auto_resize = true, no_collapse = true }) then
    local s = O.s
    ui.text_colored(settings.accent, (g.server_name or "?") .. " Server")
    if #g.recent > 0 then
      O.header("Recent warps")
      for i = 1, math.min(5, #g.recent) do
        local w = g.recent[i]
        ui.bullet_text(table.concat(w, "  "))
      end
    end
    if #g.events > 0 then
      O.header("Keywords from the story")
      for _, w in ipairs(g.events) do ui.text_colored(O.C.drain, table.concat(w, "  ")) end
    end
    if ui.collapsing_header("Words Kite knows") and ui.begin_table("words", 3, { borders = true, sizing_fixed = true }) then
      for col = 1, 3 do ui.table_setup_column(({ "First", "Second", "Third" })[col], 110 * s) end
      ui.table_headers_row()
      local rows = math.max(#(g.words[1] or {}), #(g.words[2] or {}), #(g.words[3] or {}))
      for r = 1, math.min(rows, 12) do
        ui.table_next_row()
        for col = 1, 3 do
          ui.table_next_column()
          local w = g.words[col] and g.words[col][r]
          if w then ui.text(w) end
        end
      end
      ui.end_table()
      if rows > 12 then ui.text_disabled("... and " .. (rows - 12) .. " more rows") end
    end
  end
  O.finish()
end

-- ---------------------------------------------------------------- each frame

local replacing = false

on("frame", function()
  if not O.in_world() then return end
  -- The Personal menu: ours while the setting's on (it must be asked again each time it changes).
  local want = settings.replace_personal
  if want ~= replacing then
    if want then menu.replace("personal") else menu.release("personal") end
    replacing = want
  end
  local m = menu.current()
  if replacing and m and m.id == "personal" then
    character_window(true)
  elseif O.open.character then
    character_window(false)
  end
  if settings.merchant and game.shop and m and m.id == "shop" then merchant_window() end
  if settings.gate and game.gate then gate_window() end
end)

-- A reload runs the files again: replacing starts false, and the frame handler asks again.
on("load", function() replacing = false end)
