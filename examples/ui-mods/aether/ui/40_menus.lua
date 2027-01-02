-- Replacements for the game's menus.
--
-- Uses the runtime's `menu` API (ui-mods-api-requests.md, sections 11-13 and
-- 22). On a runtime without it this file does nothing and the game's own
-- menus show.
--
-- A replacement is drawn while the game says that menu is open, and only on
-- screens Aether can show (SUI.takes_screen); the game's own drawing of it is
-- turned off with menu.replace(id). Every change (equip, use, buy, warp, ...)
-- goes through menu.act, menu.choose or menu.back on the player's click.

SUI.DEFAULTS.menus = {
  enabled = true, scale = 1.0, width = 760, height = 500, background = true,
  -- (the Chaos Gate's replacement warps with menu.act("gate"/"gate_town"))
  replace = { personal = true, shop = true, gate = true, options = true, storage = true, save = true, box = true,
              trade = true, breeder = true, tutorial = true },
  -- Each screen on its own. "other" is every screen Aether has no page for
  -- (drawn from the game's own options): off, those stay the game's.
  -- The Party screen is off: the game's has the invites Aether's lacks.
  screens = {
    personal = { status = true, items = true, key_items = true, equipment = true, skills = true, party = false, area_info = true, other = false },
    shop = { main = true, buy = true, sell = true, other = false },
    gate = { main = true, other = true },
    options = { other = true },
  },
  dialog_text = 2.0, descriptions = true, compare = true, confirm_sell = true, icon = 20, generic = true,
}
SUI.fill(settings, { menus = SUI.DEFAULTS.menus })

local M = {}          -- [menu id] = { name, draw(sc, cur) }
local function register(id, name, draw)
  M[id] = { name = name, draw = draw }
  -- (for the layout panel's list; the Personal menu goes where the player
  -- puts it, the rest sit in the middle until placed)
  SUI.register_window("Aether " .. name, name, { group = "Game menu", centred = id ~= "personal" })
end
-- A menu hidden in the layout panel is the game's own again.
local function menu_hidden(id)
  return M[id] ~= nil and SUI.free_hidden("Aether " .. M[id].name)
end

local function api() local m = _G.menu; return type(m) == "table" and m or nil end

-- The open menu as { id, page } (menu.current's names).
local function normalise(cur)
  if not cur then return nil end
  return { id = cur.id, page = cur.page, raw = cur }
end

local function hand_over(m, id, replace)
  if replace then m.replace(id) else m.release(id) end
end

-- The screens Aether draws itself. Anything else the menu shows (the Personal
-- menu's main page with Gate Out, a merchant's Talk, a question or message
-- after buying) stays the game's: hidden, it would wait for an answer the
-- player can't see or give. A screen that's a list of the game's choices
-- (menu.options) Aether can draw, and takes.
SUI.MENU_PAGES = {
  personal = { items = true, skills = true, status = true, equipment = true, party = true, key_items = true, area_info = true },
  shop = { main = true, buy = true, sell = true },
  gate = { main = true },
  options = {},
}
SUI.SCREEN_NAMES = { status = "Status", items = "Items", equipment = "Equipment", skills = "Skills",
  party = "Party", key_items = "Key Items", area_info = "Area Info", main = "First page (words, warp, towns)", buy = "Buy", sell = "Sell", other = "Every other screen" }
SUI.DATA_MENUS = {
  storage = function() return game.storage end,
  save = function() return game.saves or game.save_cards end,
  box = function() return game.box end,
  -- (a trade's lists, or a party member's present list)
  trade = function(page) return game.trade or (page == "present" and game.items) or nil end,
  breeder = function() return game.grunty end,
  tutorial = function() return game.tutorial end,
}
SUI.menu_released = nil   -- a menu the player handed back to the game until it closes

function SUI.takes_screen(id, page)
  if SUI.menu_released == id then return false end
  local on_ = settings.menus.screens[id] or {}
  -- Storage, saving and a full bag: every page of them, while the runtime
  -- gives what they show; otherwise the game's own.
  -- Never its keeper's Talk (the game's message, waiting for OK: the dialog
  -- box shows it), nor while the game puts up a notice or a question of its
  -- own: hidden, the game would wait for an answer the player can't give.
  if SUI.DATA_MENUS[id] then
    local d = game.dialog
    -- (the tutorial's window shows Orca's words and goes on itself, notices included)
    local busy = d and (d.kind == "choice" or (d.kind == "notice" and id ~= "tutorial"))
    if page == "talk" or busy then return false end
    return SUI.DATA_MENUS[id](page) ~= nil
  end
  if SUI.MENU_PAGES[id] and SUI.MENU_PAGES[id][page] then return on_[page] == true end
  -- A screen Aether has no page for: only while the game gives its choices
  -- for it right now. Otherwise (the gate's Warp/Cancel and keyword screens,
  -- an item's target pick, ...) Aether would hide a screen it can't show,
  -- and the game would wait for an answer the player can't give.
  local m = api()
  if not (m and m.options and m.choose and on_.other == true) then return false end
  local ok, o = pcall(m.options)
  return ok and type(o) == "table" and type(o.items) == "table" and #o.items > 0
end

-- Helpers ----------------------------------------------------------------------

local status = { text = nil, t = 0 }

-- Runs a menu action. Call it straight after the button that was clicked.
-- Runs a menu action (menu.act). (Using an item or skill closes the Personal
-- window, as the game's menu closes.) Items are tables with category and id. The
-- runtime's own checks answer at once; the game's result comes later as the
-- menu_act event (below). Call it straight after the button that was clicked.
local function act(name, ...)
  local m = api()
  if not (m and m.act) then
    status.text, status.t = "The runtime has no menu.act yet", ui.time()
    return false
  end
  local ok, why = m.act(name, ...)
  if not ok then status.text, status.t = "Couldn't " .. name .. ": " .. tostring(why or "not allowed now"), ui.time() end
  return ok
end

-- The game's answer to an action: say so if it refused.
on("menu_act", function(ev)
  if not ev.ok then status.text, status.t = ("Couldn't %s: %s"):format(tostring(ev.action), tostring(ev.reason or "the game said no")), ui.time() end
end)

-- An item's icon: the game's, if it gives one, else Aether's (16_item_icons.lua).
local function icon(ic, size, it)
  if ic then ui.game_image(ic.file, ic.texture, size, size, nil, ic.u0 or 0, ic.v0 or 0, ic.u1 or 1, ic.v1 or 1); return end
  local u0, v0, u1, v1
  if it then u0, v0, u1, v1 = SUI.item_icon_uv(it.category, it.id, it.name) end
  if u0 then ui.image(SUI.ITEM_ATLAS, size, size, nil, u0, v0, u1, v1); return end
  -- (equipment: the generic icon for its weapon class or armour slot)
  local info = it and (it.equip_slot and it or (game.item_info and game.item_info(it.category, it.id)))
  u0, v0, u1, v1 = SUI.gear_icon_uv(info)
  if u0 then ui.image(SUI.GEAR_ATLAS, size, size, nil, u0, v0, u1, v1) else ui.dummy(size, size) end
end

local function stat_list(stats, cols)
  if not stats or #stats == 0 then return end
  if ui.begin_table("stats", cols * 2, { row_bg = true, sizing_fixed = true }) then
    for i, s in ipairs(stats) do
      if (i - 1) % cols == 0 then ui.table_next_row() end
      ui.table_next_column(); ui.text_disabled(s.name)
      ui.table_next_column(); ui.text(tostring(s.value))
    end
    ui.end_table()
  end
end

-- Differences between two stat lists ({name, value}), as "+5 Phys Atk".
-- What the game says of an item or skill (game.item_info, game.skill_info).
-- Shop items already are item_info tables; inventory entries are looked up.
local function item_info(it)
  if not it then return {} end
  if it.price or it.sell_price or it.equip_slot then return it end
  return (game.item_info and game.item_info(it.category, it.id)) or {}
end
local function skill_info(sk) return (sk and game.skill_info and game.skill_info(sk.id)) or {} end


-- The item stats window (the game's Triangle "view status"): an item's
-- skills, added effects and stats, as the game's window lays them out.
-- Right-click an item in a list to open it.
-- (Armor's level is its weight, 1 to 3, not a character level: the heaviest each class wears, by job.)
local HEAVIEST = { [0] = 2, 3, 3, 3, 2, 1 }
-- Why c can never wear this armor, or nil.
function SUI.too_heavy(info, c)
  local most = info and info.level and c and HEAVIEST[c.job]
  return most and info.level > most and "Too heavy for a " .. (c.job_name or "this class") or nil
end
local STATS = { open = nil }
function SUI.item_stats(it) STATS.open = it end   -- (opened from elsewhere: the inventory)
local function stats_hook(it)
  if ui.is_item_clicked(1) then STATS.open = it end
end
local function stat_group(name)
  local n = name:lower()
  if n:find("^phys") then return 1 elseif n:find("^mag") then return 2 end
  return 3
end
SUI.register_window("Aether Item stats", "Item details")
local function item_stats_window()
  local it = STATS.open
  if not it or SUI.free_hidden("Aether Item stats") then return end
  local info = item_info(it)
  local u = ui.scale()
  local keep = true
  if SUI.begin_free("Aether Item stats", { no_collapse = true, auto_resize = true,
      on_close = function() keep = false end }) then
    icon(it.icon, settings.menus.icon * u * 1.5, it); ui.same_line()
    ui.text_colored(settings.global.target_color, tostring(it.name or info.name or "?"))
    if info.equip_slot then ui.text_disabled(info.equip_slot) end
    if info.job_name then ui.text_disabled("For " .. info.job_name) end
    ui.separator()
    local pad = 12 * u
    local function widest(list, f)
      local w = 0
      for _, x in ipairs(list) do w = math.max(w, (ui.text_size(f(x)))) end
      return w
    end
    -- Skills (hover: what the skill does) and added effects, side by side.
    local skills = {}
    for _, id in ipairs(info.skills or {}) do
      local si = game.skill_info and game.skill_info(id) or {}
      skills[#skills + 1] = { name = si.name or ("skill " .. tostring(id)), info = si }
    end
    local effects = {}
    for _, e in ipairs(info.effects or {}) do
      effects[#effects + 1] = e.value ~= nil and (tostring(e.name) .. "  " .. tostring(e.value)) or tostring(e.name)
    end
    local w1 = math.max(widest(skills, function(x) return x.name end), (ui.text_size("Added effects:")), (ui.text_size("(none)"))) + pad
    local w2 = math.max(widest(effects, function(x) return x end), (ui.text_size("Added effects:"))) + pad
    if ui.begin_table("itemstats_top", 2, { borders = true, sizing_fixed = true }) then
      ui.table_setup_column("##sk", w1); ui.table_setup_column("##ef", w2)
      ui.table_next_row(); ui.table_next_column()
      ui.text_colored(0xffe0b070, "Skills:")
      for _, sk in ipairs(skills) do
        ui.text(sk.name)
        if ui.is_item_hovered() then
          local d = sk.info.description and SUI.description_plain(sk.info.description)
          local bits = { sk.name }
          if sk.info.sp then bits[#bits + 1] = "SP " .. tostring(sk.info.sp) end
          ui.tooltip(table.concat(bits, "   ") .. (d and ("\n" .. d) or "\n(no description from the game)"))
        end
      end
      if #skills == 0 then ui.text_disabled("(none)") end
      ui.table_next_column()
      ui.text_colored(0xffe0b070, "Added effects:")
      for _, e in ipairs(effects) do ui.text(e) end
      if #effects == 0 then ui.text_disabled("(none)") end
      ui.end_table()
    end
    -- Stats: Physical, Magical, Others, each a name and a number. Physical's
    -- and Magical's names lose their group word ("Physical attack" -> "Attack").
    local groups = { {}, {}, {} }
    for _, st in ipairs(info.stats or {}) do
      local nm = tostring(st.name)
      local gi = stat_group(nm)
      if gi < 3 then nm = nm:gsub("^%a+%s+", ""):gsub("^%l", string.upper) end
      local g = groups[gi]; g[#g + 1] = { name = nm, value = tostring(st.value) }
    end
    if #(info.stats or {}) > 0 then
      local rows = math.max(#groups[1], #groups[2], #groups[3])
      if ui.begin_table("itemstats_st", 6, { borders = true, sizing_fixed = true, row_bg = true }) then
        local titles = { "Physical:", "Magical:", "Others:" }
        for i = 1, 3 do
          local nw = math.max(widest(groups[i], function(x) return x.name end), (ui.text_size(titles[i]))) + pad
          local vw = math.max(widest(groups[i], function(x) return x.value end), (ui.text_size("00"))) + pad
          ui.table_setup_column("##n" .. i, nw); ui.table_setup_column("##v" .. i, vw)
        end
        ui.table_next_row()
        for i = 1, 3 do ui.table_next_column(); ui.text_colored(0xffe0b070, titles[i]); ui.table_next_column() end
        for r = 1, rows do
          ui.table_next_row()
          for i = 1, 3 do
            local st = groups[i][r]
            ui.table_next_column(); if st then ui.text_disabled(st.name) end
            ui.table_next_column(); if st then ui.text(st.value) end
          end
        end
        ui.end_table()
      end
    else ui.text_disabled("No stats.") end
    if info.description then ui.separator(); SUI.description(info.description) end
  end
  SUI.end_free()
  if not keep then STATS.open = nil end
end
on("frame", function() if game.valid and settings.global.enabled then item_stats_window() end end)

-- Items are told apart by category and id together: ids repeat across categories.
-- The height of a list showing `rows` items (icon rows), and the rows a
-- keeper's lists show at least.
SUI.LIST_ROWS = 15
local function list_height(rows, sc)
  local row = math.max(settings.menus.icon * sc, ui.font_size()) + settings.global.spacing * ui.scale() + 2
  return rows * row + 12 * sc
end

local function item_key(it) return tostring(it.category) .. ":" .. tostring(it.id) end

local function member_picker(state)
  local names = {}
  for i, m in ipairs(game.party) do names[i] = m.name end
  if #names == 0 then return nil end
  state.member = math.min(state.member or 1, #names)
  ui.set_next_item_width(200 * ui.scale())
  local c, v = ui.combo("Character", state.member, names); if c then state.member = v end
  return game.party[state.member]
end

-- A combo of party members as targets; returns the chosen character.
local function target_picker(label, state, key)
  local names = {}
  for i, m in ipairs(game.party) do names[i] = m.name end
  if #names == 0 then return nil end
  state[key] = math.min(state[key] or 1, #names)
  ui.set_next_item_width(160 * ui.scale())
  local c, v = ui.combo(label, state[key], names); if c then state[key] = v end
  return game.party[state[key]]
end

-- The open menu's own options, as the game lists them (menu.options, request
-- 22): every vanilla choice, even those Aether has no page for. Choosing one
-- does what picking it with the pad does. `skip` names options Aether's own
-- pages already cover.
local function game_options(skip, lit, closable)
  local m = api()
  if not (m and m.options and m.choose) then return false end
  local o = m.options()
  if not o or not o.items or #o.items == 0 then return false end
  if o.title then ui.text_disabled(o.title) end
  -- (another player's invitation or trade offer, Reset's question: its words)
  if o.from then ui.text_colored(settings.global.target_color, tostring(o.from)) end
  if o.question then ui.text_wrapped(SUI.joined(o.question, "\n")) end
  -- A tabbed list (the party's orders): its tabs, turned as L1/R1 do.
  if o.tabs and #o.tabs > 1 and m.page then
    for i, t in ipairs(o.tabs) do
      if i > 1 then ui.same_line() end
      local here = o.page == i
      if here then ui.push_style_color("button", (settings.global.target_color & 0xffffff) | 0x90000000) end
      if ui.small_button(tostring(t) .. "##tab" .. i) and not here then m.page(i) end
      if here then ui.pop_style_color(1) end
    end
    if o.current then ui.text_disabled("In use: " .. tostring(o.current)) end
    ui.separator()
  end
  -- A question in the dialog box answered OK / Cancel ("Exchange with a
  -- current item?"): Yes / No, as it asks, and no Back beside No.
  local yesno = false
  if #o.items == 2 and (o.items[1].label or ""):lower() == "ok" and (o.items[2].label or ""):lower() == "cancel" then
    local q = game.dialog and SUI.joined(game.dialog.full or game.dialog.text, " ") or ""
    yesno = q:find("%?%s*$") ~= nil
    -- (the Spring of Myst's first screen is a question without a "?")
    local cur = m.current and m.current()
    if cur and cur.id == "fountain" then yesno = true end
  end
  -- An item list (the Spring of Myst's equipment): icons, counts and
  -- tooltips, in a scrolling list when it's long.
  local items_list = o.items[1].category ~= nil and o.items[1].id ~= nil
  local sc = ui.scale() * settings.menus.scale
  local isz = settings.menus.icon * sc
  local scrolled = items_list and #o.items > SUI.LIST_ROWS
  if scrolled then ui.begin_child("opt_items", 420 * sc, list_height(SUI.LIST_ROWS, sc), true) end
  local last_type
  for i, it in ipairs(o.items) do
    -- (a list that gives every page at once, each row with its type: one
    -- list, a heading per type, as the game's L1/R1 pages are)
    if it.type and it.type ~= last_type then
      last_type = it.type
      ui.text_colored(settings.global.subtext_color, tostring(it.type))
    end
    if items_list and it.category ~= nil then
      ui.push_id("opti" .. i)
      local row = { category = it.category, id = it.id, name = it.label, count = it.count }
      icon(nil, isz, row); ui.same_line()
      local text = tostring(it.label or "?") .. (((it.count or 1) > 1) and ("  x" .. it.count) or "")
      if it.enabled == false then
        ui.text_disabled(text)
      elseif ui.selectable(text, o.selected == i) then
        local ok, why = m.choose(i)
        if not ok then status.text, status.t = "Couldn't choose that: " .. tostring(why or "not now"), ui.time() end
      end
      if ui.is_item_hovered() and not STATS.open then SUI.item_tooltip(row) end
      stats_hook(row)
      ui.pop_id()
    elseif not (skip and skip[(it.label or ""):lower():sub(1, 4)]) then
      local label = (yesno and (i == 1 and "Yes" or "No") or it.label or "?") .. "##opt" .. i
      if it.enabled == false then
        ui.text_disabled(it.label or "?")
      elseif lit == i then
        -- The row a tutorial wants: the row itself lit, pulsing (one bar the
        -- width of the list, as a selected row), and marked.
        local k = 0.5 + 0.5 * math.sin(ui.time() * 5)
        local tc = settings.global.target_color & 0xffffff
        ui.push_style_color("header", tc | (math.floor(60 + 90 * k) << 24))
        ui.push_style_color("header_hovered", tc | 0xb0000000)
        ui.push_style_color("text", 0xffffffff)
        local hit = ui.selectable("> " .. label, true) and ui.is_item_hovered()
        ui.pop_style_color(3)
        if hit then
          local ok, why = m.choose(i)
          if not ok then status.text, status.t = "Couldn't choose that: " .. tostring(why or "not now"), ui.time() end
        end
      elseif ui.selectable(label, o.selected == i) then
        local ok, why = m.choose(i)
        if not ok then status.text, status.t = "Couldn't choose that: " .. tostring(why or "not now"), ui.time() end
      end
    end
  end
  if scrolled then ui.end_child() end
  local backed = m.back and not yesno
  if backed and ui.small_button("Back##opts") then m.back() end
  -- (the generic window: Close leaves the whole menu, as Cancel pressed
  -- until it's gone; the tutorial's menus have no exit)
  if closable and m.close then
    if backed then ui.same_line() end
    if ui.small_button("Close##opts") then
      local ok, why = m.close()
      if not ok then status.text, status.t = "Couldn't close it: " .. tostring(why or "not now"), ui.time() end
    end
  end
  return true
end

-- The game's own choice for a page (its main list: "Items", "Party", ...),
-- matched by the first letters, as the game's words may differ a little.
local function game_choice(page)
  local m = api()
  if not (m and m.options and m.choose) then return nil end
  local o = m.options()
  for i, it in ipairs(o and o.items or {}) do
    if (it.label or ""):lower():sub(1, 4) == page:lower():sub(1, 4) then return i, it.enabled ~= false end
  end
end

-- The page list. A page the game has its own screen for is opened in the
-- game too (menu.choose), so the game's own steps on it (Party's Add, Remove,
-- Disband) are there; Aether draws it if that screen is on, else the game's
-- shows. Without the game's choice in reach (another page open), Aether's
-- own data pages still show.
local function nav(pages, state)
  for i, p in ipairs(pages) do
    if ui.selectable(p .. "##page" .. i, state.page == i) then
      local k, enabled = game_choice(p)
      if k and enabled then
        local ok, why = api().choose(k)
        if not ok then status.text, status.t = "Couldn't open " .. p .. ": " .. tostring(why or "not now"), ui.time() end
      elseif p == "Party" then
        status.text, status.t = "Party's Add, Remove and Disband: open Party from the game's main list (Cancel to get there).", ui.time()
      end
      state.page = i
    end
  end
end

-- The Personal menu ------------------------------------------------------------

local P = { page = 1, member = 1, item = nil, slot = nil, skill = nil, category = 1 }
local OP = { page = 1 }   -- Aether's own Personal window's page
local PAGES = { "Status", "Items", "Key Items", "Equipment", "Skills", "Party", "Area Info" }

-- Picks an item on the Items page, by "category:id" (for the tests, and for
-- other parts of Aether that want to open the menu on an item).
function SUI.menu_select_item(key) P.item, P.use_target = key, 1 end
function SUI.menu_own_page(i) OP.page = i end   -- (tests: Aether's own window's page)
-- (tests: preview the piece with this id on Kite's Weapon slot)
function SUI.menu_equip_preview(id) P.member, P.slot, P.preview, P.preview_id = 1, "Weapon", nil, id end

local function page_status(sc)
  local ch = member_picker(P); if not ch then return end
  ui.separator()
  SUI.with_portrait(ch, true, 72 * sc, function()
    ui.text(ch.name .. "   Lv " .. tostring(ch.level))
    if ch.job_name then ui.text_disabled(ch.job_name) end
    SUI.bar(260 * sc, 16 * sc, ch.hp / math.max(1, ch.hp_max), SUI.hp_color(ch), SUI.fmt(ch.hp, ch.hp_max, 1))
    SUI.bar(260 * sc, 12 * sc, (ch.sp or 0) / math.max(1, ch.sp_max or 1), settings.colors.sp, SUI.fmt(ch.sp, ch.sp_max, 1))
  end)
  if ch.gold then ui.text_colored(0xffe0c050, tostring(ch.gold) .. " GP") end
  if ch.exp then ui.text_disabled(string.format("EXP %s   next %s", tostring(ch.exp), tostring(ch.exp_next or "?"))) end
  ui.spacing()
  if ch.stats then stat_list(ch.stats, 2) else ui.text_disabled("Stats need character.stats from the runtime.") end
  SUI.conditions(ch, 260 * sc, sc)
end

-- The game's item categories, by number (0-9 are equipment).
local CATEGORY_NAME = { [10] = "Recovery", [11] = "Magic", [13] = "Tools" }
local function category_name(n)
  if n == nil then return "Other" end
  if CATEGORY_NAME[n] then return CATEGORY_NAME[n] end
  if n <= 5 then return "Weapons" elseif n <= 9 then return "Armour" end
  return "Category " .. tostring(n)
end

local function page_items(sc)
  local inv = game.items or {}
  local cats, seen = { "All" }, {}
  for _, it in ipairs(inv) do
    local c = category_name(it.category)
    if not seen[c] then seen[c] = true; cats[#cats + 1] = c end
  end
  P.category = math.min(P.category, #cats)
  ui.set_next_item_width(160 * sc)
  local c, v = ui.combo("Category", P.category, cats); if c then P.category = v end

  local isz = settings.menus.icon * sc
  local _, h = ui.content_region_avail()
  if ui.begin_child("list", 300 * sc, h - 4, true) then
    for i, it in ipairs(inv) do
      if P.category == 1 or category_name(it.category) == cats[P.category] then
        ui.push_id(i)
        icon(it.icon, isz, it); ui.same_line()
        if ui.selectable(string.format("%s  x%s", it.name, tostring(it.count or 1)), P.item == item_key(it)) then SUI.menu_select_item(item_key(it)) end
        stats_hook(it)
        ui.pop_id()
      end
    end
  end
  ui.end_child()
  ui.same_line()
  ui.begin_group()
  local sel
  for _, it in ipairs(inv) do if item_key(it) == P.item then sel = it end end
  if sel then
    local info = item_info(sel)
    icon(sel.icon, isz * 2, sel); ui.same_line(); ui.text(sel.name)
    if info.description then SUI.description(info.description) end
    if info.stats then stat_list(info.stats, 1) end
    if info.job_name then ui.text_disabled("For " .. info.job_name) end
    ui.spacing()
    -- Tools (category 13: Sprite Ocarina, Fortune Wire, Fairy's Orb) are used
    -- as they are, with no one to use them on; recovery items go to a member.
    local targetless = sel.category == 13
    if targetless then
      -- Always offered: the game decides (a Fortune Wire goes on the nearest
      -- treasure in reach; the Sprite Ocarina only in a dungeon), and a
      -- refusal shows its reason from the menu_act answer.
      if ui.button("Use") and act("use_item", sel) then SUI.own_personal = false end
      if sel.usable == false then
        ui.same_line()
        ui.text_disabled(sel.id == 0 and "(no treasure in reach)" or "(can't be used here now)")
      end
    elseif sel.usable then
      local t = target_picker("On", P, "use_target")
      ui.same_line()
      if ui.button("Use") and t and act("use_item", sel, SUI.ckey(t)) then SUI.own_personal = false end
    end
    if info.equip_slot then
      local t = target_picker("Equip on", P, "equip_target")
      local heavy = SUI.too_heavy(info, t)
      if heavy then ui.text_disabled(heavy)
      else
        ui.same_line()
        if ui.button("Equip") and t then act("equip", SUI.ckey(t), sel) end
      end
    end
    if ui.button("Discard one") then act("discard", sel, 1) end
  else
    ui.text_disabled("Pick an item.")
  end
  ui.end_group()
end

-- Equipment, laid out as the game's: the slot's equipped piece and what else
-- fits on the left; the character's skills on the right, with the ones a
-- change would lose (orange) and gain (green); the stats below as they'd be
-- after the change. Hovering a piece previews it; clicking picks it.
local SLOTS = { "Weapon", "Head", "Body", "Hand", "Leg" }
local LOST, GAINED, UP, DOWN = 0xffffa040, 0xff60e060, 0xff60e060, 0xffe06060   -- (0xAARRGGBB)

local function skill_set(info)
  local t = {}
  for _, id in ipairs(info and info.skills or {}) do t[id] = true end
  return t
end
local function skill_name(id)
  local si = game.skill_info and game.skill_info(id) or {}
  return si.name or ("skill " .. tostring(id))
end
local function stat_map(list)
  local t = {}
  for _, st in ipairs(list or {}) do t[st.name] = tonumber(st.value) or 0 end
  return t
end

-- A piece of equipment against what each party member wears in its slot:
-- the stats it would raise (green) or lower (red), the skills it would give
-- and take away, or that they can't wear it. For the shop (and anywhere an
-- item is picked).
local function short_stat(name)
  local n = tostring(name)
  local g = n:match("^(%a+)%s")
  if g == "Physical" or g == "Magical" then n = g:sub(1, 1) .. ". " .. n:gsub("^%a+%s+", ""):gsub("^%l", string.upper) end
  return n
end
function SUI.compare_party(info)
  local party = game.party or {}
  if #party == 0 then return end
  ui.spacing()
  ui.text_colored(0xffe0b070, "Against what the party wears:")
  if ui.begin_table("shopcompare", 3, { borders = true, row_bg = true, sizing_fixed = true }) then
    for i, m in ipairs(party) do
      ui.push_id(i)
      ui.table_next_row()
      ui.table_next_column(); ui.text(tostring(m.name))
      local cur
      for _, e in ipairs(m.equipment or {}) do if e.slot == info.equip_slot then cur = e.item end end
      ui.table_next_column()
      if info.job ~= nil and m.job ~= nil and info.job ~= m.job then
        ui.text_disabled("Can't equip"); ui.table_next_column()
      elseif not m.equipment then
        ui.text_disabled("(equipment unknown)"); ui.table_next_column()
      else
        local now = cur and item_info(cur) or {}
        if cur then ui.text_disabled("vs " .. tostring(cur.name)) else ui.text_disabled("(slot empty)") end
        local heavy = SUI.too_heavy(info, m)
        if heavy then ui.text_colored(DOWN, heavy) end
        ui.table_next_column()
        -- stats that change, in the new piece's order, then any it lacks
        local a, b, any = stat_map(now.stats), stat_map(info.stats), false
        local order, seen = {}, {}
        for _, st in ipairs(info.stats or {}) do order[#order + 1] = st.name; seen[st.name] = true end
        for _, st in ipairs(now.stats or {}) do if not seen[st.name] then order[#order + 1] = st.name end end
        local first = true
        for _, name in ipairs(order) do
          local d = (b[name] or 0) - (a[name] or 0)
          if d ~= 0 then
            if not first then ui.same_line() end
            first, any = false, true
            ui.text_colored(d > 0 and UP or DOWN, ("%+d %s"):format(d, short_stat(name)))
          end
        end
        local had, gets = skill_set(now), skill_set(info)
        for id in pairs(gets) do if not had[id] then ui.text_colored(GAINED, "+ " .. skill_name(id)); any = true end end
        for id in pairs(had) do if not gets[id] then ui.text_colored(LOST, "- " .. skill_name(id)); any = true end end
        if not any then ui.text_disabled("no change") end
      end
      ui.pop_id()
    end
    ui.end_table()
  end
end

local function page_equipment(sc)
  local ch = member_picker(P); if not ch then return end
  local eq = ch.equipment
  if not eq then ui.text_disabled("Equipment needs character.equipment from the runtime."); return end
  local isz = settings.menus.icon * sc
  P.slot = P.slot or "Weapon"
  for k, sl in ipairs(SLOTS) do
    if k > 1 then ui.same_line() end
    if ui.small_button((sl == P.slot and ("[" .. sl .. "]") or sl) .. "##slot") then P.slot, P.preview = sl, nil end
  end
  local current
  for _, e in ipairs(eq) do if e.slot == P.slot then current = e.item end end
  local now = current and item_info(current) or {}

  -- What fits, for this character.
  local fits = {}
  for _, it in ipairs(game.items or {}) do
    local info = item_info(it)
    if info.equip_slot == P.slot and (info.job == nil or info.job == ch.job) then fits[#fits + 1] = { it = it, info = info } end
  end
  if P.preview_id then
    for k, f in ipairs(fits) do if f.it.id == P.preview_id then P.preview = k end end
    P.preview_id = nil
  end
  local hover
  local _, h = ui.content_region_avail()
  local list_h = h - ui.font_size() * 1.4 * 6
  if ui.begin_table("equipcols", 2, { borders = true }) then
    ui.table_next_row(); ui.table_next_column()
    ui.text_colored(0xffe0b070, "Equipped " .. P.slot .. ":")
    if current then icon(current.icon, isz, current); ui.same_line(); ui.text(current.name) else ui.text_disabled("(nothing)") end
    ui.separator()
    ui.text_colored(0xffe0b070, "Available " .. P.slot .. ":")
    if ui.begin_child("fits", 0, math.max(60 * sc, list_h * 0.55), false) then
      for k, f in ipairs(fits) do
        ui.push_id(k)
        icon(f.it.icon, isz, f.it); ui.same_line()
        local label = f.it.name .. (SUI.too_heavy(f.info, ch) and "  (too heavy)" or "")
        if ui.selectable(label, P.preview == k) then P.preview = k end
        if ui.is_item_hovered() then hover = k end
        stats_hook(f.it)
        ui.pop_id()
      end
      if #fits == 0 then ui.text_disabled("Nothing in Kite's items fits.") end
    end
    ui.end_child()
    local pick = P.preview and fits[P.preview]
    if pick then
      local heavy = SUI.too_heavy(pick.info, ch)
      if not heavy then
        if ui.button("Equip " .. pick.it.name) then act("equip", SUI.ckey(ch), pick.it); P.preview = nil end
      else
        ui.text_disabled(heavy)
      end
    end

    -- Skills: what the character has, what the change takes away and adds.
    -- The piece hovered, else the one picked. Hovering what's already worn
    -- changes nothing, so the picked piece's preview stays then.
    local shown = hover and fits[hover]
    if not shown or (current and shown.it.id == current.id and shown.it.category == current.category) then shown = pick end
    local new = shown and shown.info
    local had, gets = skill_set(now), skill_set(new)
    ui.table_next_column()
    ui.text_colored(0xffe0b070, "Skills:")
    for _, sk in ipairs(ch.skills or {}) do
      if new and had[sk.id] and not gets[sk.id] then ui.text_colored(LOST, sk.name .. "  (lost)")
      else ui.text(sk.name) end
    end
    if new then
      for id in pairs(gets) do if not had[id] then ui.text_colored(GAINED, skill_name(id) .. "  (gained)") end end
    end
    ui.separator()
    ui.text_colored(0xffe0b070, "Added effects:")
    local eff_now, eff_new = stat_map(now.effects), stat_map(new and new.effects)
    local any = false
    for _, e in ipairs(ch.effects or {}) do
      any = true
      local v = (tonumber(e.value) or 0) - (eff_now[e.name] or 0) + (new and (eff_new[e.name] or 0) or (eff_now[e.name] or 0))
      ui.text(("%s %s"):format(e.name, tostring(new and v or e.value)))
    end
    if new then
      local have = {}
      for _, e in ipairs(ch.effects or {}) do have[e.name] = true end
      for name, v in pairs(eff_new) do if not have[name] then any = true; ui.text_colored(GAINED, ("%s %s"):format(name, tostring(v))) end end
    end
    if not any then ui.text_disabled("(none)") end
    ui.end_table()

    -- Stats, as they'd be after the change.
    ui.separator()
    local s_now, s_new = stat_map(now.stats), stat_map(new and new.stats)
    local stats = ch.stats or {}
    if #stats > 0 and ui.begin_table("equipstats", 4) then
      for k, st in ipairs(stats) do
        if (k - 1) % 4 == 0 then ui.table_next_row() end
        ui.table_next_column()
        local base = tonumber(st.value) or 0
        local v = new and (base - (s_now[st.name] or 0) + (s_new[st.name] or 0)) or base
        local name = st.name:gsub("^Physical ", "Phys. "):gsub("^Magical ", "Mag. ")
        if v > base then ui.text_colored(UP, ("%s  %d"):format(name, v))
        elseif v < base then ui.text_colored(DOWN, ("%s  %d"):format(name, v))
        else ui.text(("%s  %d"):format(name, v)) end
      end
      ui.end_table()
    end
  end
  local d = (hover and fits[hover] or (P.preview and fits[P.preview]) or {}).info
  if d and d.description then SUI.description(d.description) end
end

local function page_skills(sc)
  local ch = member_picker(P); if not ch then return end
  local skills = ch.skills
  if not skills then ui.text_disabled("Skills need character.skills from the runtime."); return end
  if ui.begin_table("skills", 4, { row_bg = true, borders = true, resizable = true }) then
    ui.table_setup_column("Skill"); ui.table_setup_column("SP", 50 * sc)
    ui.table_setup_column("Kind", 90 * sc); ui.table_setup_column("", 70 * sc)
    ui.table_headers_row()
    for i, s in ipairs(skills) do
      ui.push_id(i)
      ui.table_next_row()
      ui.table_next_column()
      local u0, v0, u1, v1 = SUI.skill_icon_uv(s.id, s.name)
      if u0 then
        local isz = settings.menus.icon * sc
        ui.image(SUI.SKILL_ATLAS, isz, isz, nil, u0, v0, u1, v1)
        ui.same_line()
      end
      if ui.selectable(s.name, P.skill == s.id) then P.skill = s.id end
      local si = skill_info(s)
      if si.description and ui.is_item_hovered() then ui.tooltip(SUI.description_plain(si.description)) end
      ui.table_next_column(); ui.text(tostring(s.sp_cost or ""))
      ui.table_next_column(); ui.text_disabled(tostring(s.kind or ""))
      ui.table_next_column()
      -- Only Kite's skills can be used from the menu (as in the game).
      if s.usable and P.skill == s.id and ch == game.party[1] then
        if ui.small_button("Use") then
          -- A party skill goes to the member picked below; an enemy skill to the target.
          local t = si.target == "enemy" and game.target or game.party[P.skill_target or 1]
          if t and act("use_skill", s.id, SUI.ckey(t)) then SUI.own_personal = false end
        end
      end
      ui.pop_id()
    end
    ui.end_table()
  end
  target_picker("Skill target", P, "skill_target")
end

local function page_party(sc, cur)
  if cur and cur.page == "party" then
    -- Add, Remove, Disband: the game's own choices on this page (menu.choose).
    game_options()
    ui.separator()
  elseif not cur then
    -- Aether's own window: the party's management as menu.act's own actions.
    if game.members then
      P.party_ui = P.party_ui or {}
      local Q = P.party_ui
      ui.text_colored(settings.global.target_color, "Invite")
      local any = false
      for i, mem in ipairs(game.members) do
        if not mem.in_party then
          any = true
          ui.push_id("mem" .. i)
          local line = ("%s  Lv %s  %s"):format(tostring(mem.name), tostring(mem.level or "?"), tostring(mem.job_name or ""))
          if mem.available then
            if ui.small_button("Invite") then act("party_add", mem) end
            ui.same_line(); ui.text(line)
          else
            ui.text_disabled(line .. "   (not answering)")
          end
          ui.pop_id()
        end
      end
      if not any then ui.text_disabled("Everyone on the Member Address list is in the party.") end
      if #game.party > 1 then
        ui.spacing()
        if Q.disband then
          ui.text_colored(0xffff8060, "Disband the party?")
          ui.same_line(); if ui.small_button("Yes, disband") then act("party_disband"); Q.disband = false end
          ui.same_line(); if ui.small_button("No##disband") then Q.disband = false end
        elseif ui.small_button("Disband the party") then Q.disband = true end
      end
      ui.text_disabled("Inviting, removing and disbanding work in a town, as the game's Party menu.")
    end
  else
    ui.text_disabled("Add, Remove and Disband come with the game's Party page: pick Party from the game's main list.")
    ui.separator()
  end
  for i, m in ipairs(game.party) do
    ui.push_id(i)
    SUI.with_portrait(m, true, 48 * sc, function()
      ui.text_colored(SUI.class_color(m), m.name)
      ui.same_line(); ui.text_disabled("Lv " .. tostring(m.level) .. "  " .. tostring(m.job_name or ""))
      SUI.bar(240 * sc, 12 * sc, m.hp / math.max(1, m.hp_max), SUI.hp_color(m), SUI.fmt(m.hp, m.hp_max, 1))
      -- Straight to this member's status or equipment.
      if ui.small_button("Status") then P.page, P.member, OP.page = 1, i, 1 end
      ui.same_line()
      if ui.small_button("Equipment") then P.page, P.member, OP.page = 4, i, 4 end
      if i > 1 and cur == nil and game.members then
        ui.same_line()
        if ui.small_button("Remove") then act("party_remove", m) end
      end

    end)
    ui.separator()
    ui.pop_id()
  end
end

-- Key items: the game's own list of them (game.key_items), with
-- what each says, and Use where the game's Key Items menu has one.
local function page_key_items(sc)
  local list = game.key_items
  if not list then return end
  local _, h = ui.content_region_avail()
  if ui.begin_child("keylist", 280 * sc, h - 4, true) then
    for i, it in ipairs(list) do
      local cx, aw = ui.cursor_pos(), ui.content_region_avail()
      if ui.selectable(tostring(it.name) .. "##key" .. i, P.key == i) then P.key = i end
      if it.count then
        -- (the count right-aligned on the row, as the Items page shows it)
        local ct = "x" .. tostring(it.count)
        ui.same_line(cx + aw - ui.text_size(ct))
        ui.text_disabled(ct)
      end
    end
    if #list == 0 then ui.text_disabled("No key items.") end
  end
  ui.end_child()
  ui.same_line()
  if ui.begin_child("keyinfo", 0, h - 4, true) then
    local it = P.key and list[P.key]
    if it then
      ui.text_colored(settings.global.target_color, tostring(it.name))
      ui.separator()
      local d = it.description
      if d then SUI.description(d) end
      if it.usable ~= nil then
        ui.spacing()
        if it.usable then
          if ui.button("Use##key") then act("use_key_item", it) end
        else ui.text_disabled("Can't be used here.") end
      end
    else
      ui.text_disabled("Pick a key item.")
    end
  end
  ui.end_child()
end

-- The STATUS grid the gate and Area Info share: each part of an area, with a
-- gem under the keyword (A, B, C) that affects it. Drawn at fixed places (not
-- a table), so the column is exactly this wide.
local GEM = { red = 0xffff5a50, green = 0xff60e080, blue = 0xff5a9cff, white = 0xffe0e0e0 }   -- (0xAARRGGBB)
local function status_rows(sc, rows, lit, heads)
  if not (rows and #rows > 0) then return end
  local d = ui.font_size()
  local label_w, cell = 110 * sc, d * 1.3
  local dl = ui.draw_list("window")
  local x0 = ui.cursor_screen_pos()
  if heads then
    -- (the keyword columns' letters, as the game's list heads them)
    local _, y = ui.cursor_screen_pos()
    for c, h in ipairs({ "A", "B", "C" }) do
      local tw = ui.text_size(h)
      dl:text(x0 + label_w + cell * (c - 0.5) - tw / 2, y, SUI.c(settings.global.subtext_color), h)
    end
    ui.dummy(label_w + cell * 3, d)
  end
  for i, r in ipairs(rows) do
    local _, y = ui.cursor_screen_pos()
    if i % 2 == 0 then dl:rect_filled(x0, y, x0 + label_w + cell * 3, y + d + 2, SUI.c(0x18ffffff)) end
    if lit and lit[tostring(r.label or r.name or ""):lower()] then
      SUI.pulse_rect(x0, y, label_w + cell * 3, d + 2)
    end
    ui.text(tostring(r.label or r.name or "?"))
    for c = 1, 3 do
      local g = r.gems and r.gems[c]   -- "red" decides the part, then "green", "blue"; false: none
      if g then dl:circle_filled(x0 + label_w + cell * (c - 0.5), y + d / 2 + 1, d * 0.3, SUI.c(GEM[g] or GEM.white), 12) end
    end
  end
  ui.dummy(label_w + cell * 3, 1)
end

-- Where Kite is: the game's place (and, when the runtime gives it, the
-- Area Info page's own details, game.area_info).
local PLACE_KIND = { town = "Root town", field = "Field", dungeon = "Dungeon" }
local SERVERS = { [0] = "Delta", "Theta", "Lambda", "Sigma", "Omega" }
local function page_area_info()
  local p = game.place or {}
  local function row(k, v) if v ~= nil then ui.text_disabled(k); ui.same_line(130 * ui.scale()); ui.text(tostring(v)) end end
  ui.text_colored(settings.global.target_color, PLACE_KIND[p.kind] or "Nowhere in The World")
  ui.separator()
  row("Server", SERVERS[p.server] or p.server)
  row("Area level", p.level)
  if p.kind == "dungeon" then row("Floor", p.floor) end
  local a = game.area_info
  if type(a) == "table" then
    -- (the area's own page: its keywords, battle level, element, and which keyword decides what)
    if a.words then
      ui.spacing()
      ui.text_colored(settings.global.target_color, table.concat(a.words, "  "))
    end
    row("Battle level", a.battle_level); row("Element", a.element)
    ui.spacing()
    status_rows(ui.scale(), a.rows)
  end
end

local PAGE_FN = { page_status, page_items, page_key_items, page_equipment, page_skills, page_party, page_area_info }

register("personal", "Personal menu", function(sc, cur)
  -- Follow the game's page: Aether draws the screen the game is on.
  if cur.page then
    for i, p in ipairs(PAGES) do if p:lower():gsub(" ", "_") == tostring(cur.page) then P.page = i end end
  end
  P.opened = true
  local _, h = ui.content_region_avail()
  if ui.begin_child("nav", 150 * sc, h, true) then
    nav(PAGES, P)
    -- Everything else the game's Personal menu offers, as the game lists it.
    ui.spacing(); ui.separator()
    local skip = {}
    for _, p in ipairs(PAGES) do skip[p:lower():sub(1, 4)] = true end
    game_options(skip)
  end
  ui.end_child()
  ui.same_line()
  if ui.begin_child("body", 0, h, true) then PAGE_FN[P.page](sc, cur) end
  ui.end_child()
end)

-- Aether's own Personal menu: a window of its own, opened from Aether's
-- action bar or menu bar, with no vanilla menu behind it. Its pages read the
-- game's data directly; changes go through menu.act whenever the game would
-- let its Personal menu open (game.personal_ready).
SUI.own_personal = false
SUI.register_window("Aether Personal", "Personal (own window, the Personal action)")
local function own_personal()
  if SUI.free_hidden("Aether Personal") then SUI.own_personal = false; return end
  local f = settings.menus
  local sc = ui.scale() * f.scale
  local dw, dh = ui.display_size()
  ui.set_next_window_size(f.width * sc, f.height * sc, "first")
  ui.set_next_window_pos(dw / 2, dh / 2, "first", 0.5, 0.5)
  if SUI.begin_free("Aether Personal", { no_collapse = true, no_background = not f.background,
      on_close = function() SUI.own_personal = false end }) then
    ui.set_window_font_scale(f.scale)
    ui.separator()
    local _, h = ui.content_region_avail()
    h = h - ui.font_size() * 1.6
    if ui.begin_child("ownnav", 150 * sc, h, true) then
      for i, p in ipairs(PAGES) do
        if ui.selectable(p .. "##own" .. i, OP.page == i) then OP.page = i end
      end
      -- The game's Gate Out (fields, dungeons) and Log Out (towns), shown
      -- when the game's own menu would offer them.
      local kind = game.place and game.place.kind
      local leave = (kind == "field" or kind == "dungeon") and { "gate_out", "Gate Out" }
        or (kind == "town" and { "log_out", "Log Out" }) or nil
      local m = api()
      if m and m.can("aura_settings") and ui.selectable("Aura Settings") then act("aura_settings") end
      if leave and not (m and m.can(leave[1])) then leave = nil end
      if leave then
        ui.spacing(); ui.separator()
        if OP.leaving == leave[1] then
          ui.text_colored(0xffff8060, leave[2] .. "?")
          if ui.small_button("Yes##leave") then
            OP.leaving = nil
            act(leave[1])
            SUI.own_personal = false   -- (it closes, as the game's menu does)
          end
          ui.same_line(); if ui.small_button("No##leave") then OP.leaving = nil end
        elseif ui.selectable(leave[2] .. "##leave") then
          OP.leaving = leave[1]
        end
      end
    end
    ui.end_child()
    ui.same_line()
    if ui.begin_child("ownbody", 0, h, true) then
      P.page = OP.page; PAGE_FN[OP.page](sc, nil)
    end
    ui.end_child()
    if game.personal_ready == false then
      ui.text_disabled("Changes wait until the game would let the Personal menu open (out of battle, no menu or scene up).")
    end
    if status.text and ui.time() - status.t < 4 then ui.text_colored(0xffff8060, status.text) end
  end
  SUI.end_free()
end

on("frame", function()
  if SUI.own_personal and not (game.valid and (game.mode == nil or game.mode == "world")) then SUI.own_personal = false end
  -- (not over a game menu, the tutorial's included: that menu is up instead)
  if SUI.own_personal and menu and menu.current and menu.current() then SUI.own_personal = false end
  if SUI.own_personal and settings.global.enabled then own_personal() end
end)

-- Shops ----------------------------------------------------------------------

local S = { page = 1, count = 1, sel = nil }

-- A keeper's first screen, as the game has it: their greeting (game.dialog)
-- and the game's own choices (Talk, Store Items, Buy, ...), each
-- chosen with menu.choose, so the game goes on to that screen itself: Talk
-- to the keeper's talk (the dialog box shows it), the others to Aether's
-- page for that screen. Back is the game's Cancel: the keeper's own exit.
local function keeper_choice()
  -- (what the keeper says is in the dialog box, apart from this list)
  if not game_options() then ui.text_disabled("(waiting for the game's choices)") end
end
SUI.KEEPER_PAGES = { shop = true, storage = true }

register("shop", "Shop", function(sc, cur)
  if cur.page == "main" then keeper_choice(); S.opened = false; return end
  -- Buy and Sell are the game's own screens, chosen on the first one.
  local fixed = cur.page == "buy" or cur.page == "sell"
  if fixed then
    local want = cur.page == "buy" and 1 or 2
    if S.page ~= want then S.page, S.sel = want, nil end
  end
  S.opened = true
  local shop = game.shop
  if not shop then ui.text_disabled("Shops need game.shop from the runtime."); return end
  local gold = game.player and game.player.gold or 0
  local titles = { items = "Item shop", equipment = "Equipment shop", magic = "Magic shop" }
  ui.text(titles[shop.kind] or "Shop"); ui.same_line(); ui.text_colored(0xffe0c050, "   " .. tostring(gold) .. " GP")
  if not fixed then
    if ui.radio_button("Buy", S.page == 1) then S.page, S.sel = 1, nil end
    ui.same_line()
    if ui.radio_button("Sell", S.page == 2) then S.page, S.sel = 2, nil end
  end
  -- Back to the merchant's first screen, as the game's Cancel.
  if api().back then ui.same_line(); if ui.small_button("Back##shop") then api().back() end end
  ui.separator()
  local list = S.page == 1 and (shop.items or {}) or (game.items or {})
  local isz = settings.menus.icon * sc
  local listed = ui.begin_child("shoplist", 520 * sc, list_height(SUI.LIST_ROWS, sc), true)
  if listed and ui.begin_table("shop", 3, { row_bg = true, borders = true }) then
    ui.table_setup_column("Item"); ui.table_setup_column(S.page == 1 and "Price" or "Sells for", 90 * sc)
    ui.table_setup_column(S.page == 1 and "Held" or "Held", 60 * sc)
    ui.table_headers_row()
    local held = {}
    for _, it in ipairs(game.items or {}) do held[item_key(it)] = it.count or 1 end
    for i, it in ipairs(list) do
      local info = item_info(it)
      local price = S.page == 1 and info.price or info.sell_price
      if price then
        ui.push_id(i)
        ui.table_next_row()
        ui.table_next_column(); icon(it.icon, isz, it); ui.same_line()
        if ui.selectable(it.name, S.sel == item_key(it)) then S.sel, S.count = item_key(it), 1 end
        stats_hook(it)
        if info.description and ui.is_item_hovered() then ui.tooltip(SUI.description_plain(info.description)) end
        ui.table_next_column()
        if S.page == 1 and price > gold then ui.text_disabled(tostring(price)) else ui.text(tostring(price)) end
        ui.table_next_column(); ui.text(tostring(held[item_key(it)] or 0))
        ui.pop_id()
      end
    end
    ui.end_table()
  end
  ui.end_child()
  local sel
  for _, it in ipairs(list) do if item_key(it) == S.sel then sel = it end end
  if not sel then return end
  ui.spacing()
  local sinfo = item_info(sel)
  local price = (S.page == 1 and sinfo.price or sinfo.sell_price) or 0
  local most = S.page == 1 and math.max(1, math.min(99, math.floor(gold / math.max(1, price))))   -- shops don't run out
                            or math.max(1, sel.count or 1)   -- (never a range of 1 to 0)
  ui.set_next_item_width(160 * sc)
  local c, v = ui.slider_int("How many", S.count, 1, most); if c then S.count = v end
  ui.same_line(); ui.text(string.format("= %d GP", price * S.count))
  ui.same_line()
  if S.page == 1 then
    if ui.button("Buy##confirm") then act("buy", sel, S.count) end
  else
    local label = (S.armed and "Sure? Sell" or "Sell") .. "##confirm"
    if ui.button(label) then
      if not S.armed then S.armed = true
      else act("sell", sel, S.count); S.armed = false end
    end
  end
  if sinfo.equip_slot then SUI.compare_party(sinfo) end
end)

-- The Chaos Gate -----------------------------------------------------------------

local G = { w = { 1, 1, 1 } }

-- The game's STATUS for three words (game.gate_status): a line
-- of what the area is, then the grid of traits with each word's gem.
-- The tutorial's gate lesson always warps to the same words, and the game
-- gives no status there ("menu not open"): its STATUS, as the game shows it.
local TUTORIAL_STATUS = {
  words = { "Bursting", "Passed Over", "Aqua Field" },
  battle_level = 1, element = "Wood",
  rows = {
    { label = "Field Type", gems = { false, false, "red" } },
    { label = "Dungeon", gems = { "red", "green", "blue" } },
    { label = "Weather", gems = { false, false, "red" } },
    { label = "Ground Level", gems = { false, false, false } },
    { label = "Structures", gems = { "red", false, false } },
    { label = "Area Level", gems = { "red", false, false } },
    { label = "Monsters", gems = { false, "red", false } },
    { label = "Items", gems = { false, "red", false } },
    { label = "Magic Portals", gems = { false, false, false } },
  },
}
local function gate_status(sc, w, lit, heads)
  local ok, p, why = pcall(game.gate_status, w[1], w[2], w[3])
  local tw = TUTORIAL_STATUS.words
  if (not ok or type(p) ~= "table") and game.tutorial and w[1] == tw[1] and w[2] == tw[2] and w[3] == tw[3] then
    ok, p = true, TUTORIAL_STATUS
  end
  if not ok or type(p) ~= "table" then ui.text_disabled("(" .. tostring(why or "no status for these words") .. ")"); return end
  if p.battle_level or p.element then
    ui.text(("Lv %s  %s"):format(tostring(p.battle_level or "?"), tostring(p.element or "?")))
    if p.protected then ui.same_line(); ui.text_colored(0xff60c0ff, "Protected") end
    if p.story then ui.same_line(); ui.text_colored(0xffffd060, "Story area") end
  elseif p.pending then
    ui.text_disabled("Lv ...  (asking the game)")
  end
  status_rows(sc, p.rows, lit, heads)
end

-- A list of word triples; clicking one puts it in the three pickers.
local function gate_sets(gate, list, id)
  for i, r in ipairs(list or {}) do
    ui.push_id(id .. i)
    if ui.selectable(string.format("%s %s %s", r[1] or "", r[2] or "", r[3] or "")) then
      for k = 1, 3 do
        for j, word in ipairs(gate.words[k] or {}) do if word == r[k] then G.w[k] = j end end
      end
    end
    ui.pop_id()
  end
  if not list or #list == 0 then ui.text_disabled("(none)") end
end

-- The gate in one compact page: the words with Random and Warp on one line,
-- what the area is under them, the STATUS grid beside the word lists, and
-- the root towns. The game's own first-page choices are all here, so its
-- list only shows on the gate's later screens.
register("gate", "Chaos Gate", function(sc, cur)
  local gate = game.gate
  if not gate then ui.text_disabled("The Chaos Gate needs game.gate from the runtime."); return end
  local m = api()
  local first = cur and (cur.page == nil or cur.page == "main")
  if not (m and m.can and first) then game_options(); return end

  local w = {}
  SUI.server_mark(gate.server_name)
  if ui.is_item_hovered() then ui.tooltip("The server's symbol: these keywords lead to " .. tostring(gate.server_name) .. ".") end
  ui.same_line()
  if ui.small_button("Random##gate") then
    -- Three words at random; again if they're a story keyword set.
    for _ = 1, 20 do
      for i = 1, 3 do local n = #(gate.words and gate.words[i] or {}); if n > 0 then G.w[i] = math.random(n) end end
      local story = false
      for _, e in ipairs(gate.events or {}) do
        if e[1] == gate.words[1][G.w[1]] and e[2] == gate.words[2][G.w[2]] and e[3] == gate.words[3][G.w[3]] then story = true end
      end
      if not story then break end
    end
  end
  for i = 1, 3 do
    local words = gate.words and gate.words[i] or {}
    ui.same_line()
    if #words > 0 then
      G.w[i] = math.min(G.w[i], #words)
      ui.set_next_item_width(150 * sc)
      local c, v = ui.combo("##word" .. i, G.w[i], words); if c then G.w[i] = v end
      w[i] = words[G.w[i]]
    end
  end
  local ok, why = true, nil
  if w[1] and w[2] and w[3] then
    ok, why = m.can("gate", w[1], w[2], w[3])
    ui.same_line()
    if ui.button("Warp##gate") then act("gate", w[1], w[2], w[3]) end
  end
  ui.text_disabled(tostring(gate.server_name or ""))
  if not ok then ui.same_line(); ui.text_disabled("(" .. tostring(why or "not now") .. ")") end

  ui.begin_group()
  if w[1] and w[2] and w[3] then gate_status(sc, w) end
  ui.end_group()
  ui.same_line(0, 16 * sc)
  ui.begin_group()
  local line = ui.font_size() + 4
  local function list(title, rows, id)
    ui.text_disabled(title)
    local n = math.max(1, math.min(#(rows or {}), 7))
    if ui.begin_child("gate" .. id, 300 * sc, n * line + 4, false) then gate_sets(gate, rows, id) end
    ui.end_child()
  end
  list("Recent warps", gate.recent, "r")
  list("Story keywords", gate.events, "e")
  if gate.towns and #gate.towns > 0 then
    ui.text_disabled("Root towns:")
    for _, t in ipairs(gate.towns) do
      ui.same_line()
      if ui.small_button(tostring(t.name) .. "##town" .. tostring(t.server)) then act("gate_town", t.server) end
    end
  end
  ui.end_group()
end)

-- The game's Options ---------------------------------------------------------
-- Every setting the game's Options menu has (game.options), in its
-- groups and words, changed with menu.act("option", id, value): choices as
-- dropdowns, on/off as toggles, ranges as sliders.
local function options_page(sc)
  local list = game.options
  if not list then return end
  local group
  for i, o in ipairs(list) do
    if o.group ~= group then
      group = o.group
      if group then ui.spacing(); ui.text_colored(settings.global.target_color, tostring(group):upper()); ui.separator() end
    end
    ui.push_id(i)
    local label = tostring(o.label or o.id)
    if o.kind == "toggle" then
      local c, v = ui.checkbox(label, o.value == true); if c then act("option", o.id, v) end
    elseif o.kind == "range" then
      ui.set_next_item_width(220 * sc)
      local c, v = ui.slider_int(label, math.floor(o.value or 0), o.min or 0, o.max or 10); if c then act("option", o.id, v) end
    elseif o.choices then
      ui.set_next_item_width(220 * sc)
      -- (game.options' value is 1-based; menu.act("option") takes the choice from 0)
      local c, v = ui.combo(label, o.value or 1, o.choices); if c then act("option", o.id, v - 1) end
    else
      ui.text(label .. ": " .. tostring(o.value))
    end
    ui.pop_id()
  end
  -- Restart and Quit (the game's own question follows: Restart/Quit or Cancel)
  if game.restart or game.quit then
    ui.spacing(); ui.text_colored(settings.global.target_color, "GAME"); ui.separator()
    if game.restart and ui.button("Restart the game...##options") then game.restart() end
    if game.quit then
      if game.restart then ui.same_line() end
      if ui.button("Quit the game...##options") then game.quit() end
    end
  end
end
register("options", "Options", function(sc) options_page(sc) end)

-- Storage, saving, a full bag -------------------------------------------------

local ST = { count = 1, mine = nil, kept = nil }
local function item_rows(id, list, sel_key, isz)
  local picked
  for i, it in ipairs(list) do
    ui.push_id(id .. i)
    icon(it.icon, isz, it); ui.same_line()
    if ui.selectable(string.format("%s  x%s", tostring(it.name), tostring(it.count or 1)), sel_key == item_key(it)) then
      picked = item_key(it)
    end
    stats_hook(it)
    ui.pop_id()
  end
  return picked
end
local function find(list, key) for _, it in ipairs(list or {}) do if item_key(it) == key then return it end end end

register("storage", "Storage", function(sc, cur)
  if cur.page == "main" then keeper_choice(); return end
  local st = game.storage
  if not st then ui.text_disabled("(the storage's lists aren't there yet)"); return end
  local isz = settings.menus.icon * sc
  local kept = st.items or {}
  local h = list_height(SUI.LIST_ROWS, sc)
  local cw = 340 * sc
  local mine_on, kept_on = cur.page ~= "withdraw", cur.page ~= "deposit"
  if not mine_on then ST.mine = nil end
  if not kept_on then ST.kept = nil end
  if mine_on then
  ui.begin_group()
  ui.text_colored(settings.global.target_color, "KITE'S ITEMS")
  if ui.begin_child("st_mine", cw, h, true) then
    local k = item_rows("m", game.items or {}, ST.mine, isz); if k then ST.mine, ST.kept, ST.count = k, nil, 1 end
  end
  ui.end_child()
  ui.end_group()
  end
  if mine_on and kept_on then ui.same_line() end
  if kept_on then
  ui.begin_group()
  ui.text_colored(settings.global.target_color, ("KEPT  %d/%s"):format(#kept, tostring(st.capacity or "?")))
  if ui.begin_child("st_kept", cw, h, true) then
    local k = item_rows("k", kept, ST.kept, isz); if k then ST.kept, ST.mine, ST.count = k, nil, 1 end
  end
  ui.end_child()
  ui.end_group()
  end
  local it = ST.mine and find(game.items, ST.mine) or (ST.kept and find(kept, ST.kept))
  if it then
    local most = math.max(1, math.min(99, it.count or 1))
    ST.count = math.min(ST.count, most)
    ui.text(tostring(it.name)); ui.same_line()
    if most > 1 then
      ui.set_next_item_width(160 * sc)
      local c, v = ui.slider_int("##stcount", ST.count, 1, most); if c then ST.count = v end
      ui.same_line()
    end
    if ST.mine then
      if ui.button("Deposit##st") and act("deposit", it, ST.count) then ST.count = 1 end
    elseif ui.button("Withdraw##st") and act("withdraw", it, ST.count) then ST.count = 1 end
  else
    ui.text_disabled("Pick an item: yours to deposit, a kept one to withdraw.")
  end
  -- The keeper's other choices (Talk, ...), as the game lists them.
  -- Leaving goes through the game's own Cancel (menu.back), never menu.close:
  -- only the keeper's own exit puts the camera back and ends the talk.
  if not game_options({ depo = true, with = true }) and api().back and ui.small_button("Back##storage") then api().back() end
end)

local SV = { asking = nil }
local function playtime(sec)
  sec = math.floor(sec or 0)
  return ("%d:%02d:%02d"):format(sec // 3600, sec // 60 % 60, sec % 60)
end
register("save", "Save", function()
  local saves = game.saves
  -- First the memory card, as the game's screen asks.
  if not saves and game.save_cards then
    ui.text("Save to which memory card?")
    for _, cd in ipairs(game.save_cards) do
      ui.push_id(cd.slot)
      local label = tostring(cd.label or ("Memory card " .. cd.slot))
      if cd.present then
        if SUI.button(label, nil, nil) then act("save_card", cd.slot) end
        ui.same_line(); ui.text_disabled(cd.free_kb and (cd.free_kb .. " KB free") or "")
      else
        ui.text_disabled(label .. "  (no card)")
      end
      ui.pop_id()
    end
    if api().back and ui.small_button("Back##save") then api().back() end
    return
  end
  if not saves then ui.text_disabled("(the save files aren't listed yet)"); return end
  if ui.begin_table("saves", 4, { row_bg = true, sizing_fixed = true }) then
    for _, f in ipairs(saves) do
      ui.table_next_row()
      ui.table_next_column(); ui.text(("%02d"):format(f.slot))
      ui.table_next_column()
      if f.used then
        local col = f.parody and 0xffff9ad0 or settings.global.text_color
        ui.text_colored(col, tostring(f.label or "?"))
      else ui.text_disabled("(empty)") end
      ui.table_next_column()
      if f.used then ui.text_disabled(("Lv %s  %s  Vol %s"):format(tostring(f.level or "?"), playtime(f.playtime), tostring(f.volume or "?"))) end
      ui.table_next_column()
      ui.push_id(f.slot)
      if SV.asking == f.slot then
        ui.text_colored(0xffff8060, "Overwrite?"); ui.same_line()
        if ui.small_button("Yes") then SV.asking = nil; act("save", f.slot) end
        ui.same_line(); if ui.small_button("No") then SV.asking = nil end
      elseif ui.small_button("Save") then
        if f.used then SV.asking = f.slot else act("save", f.slot) end
      end
      ui.pop_id()
    end
    ui.end_table()
  end
  if api().back and ui.small_button("Back##save") then SV.asking = nil; api().back() end
end)

local BX = { asking = nil }
register("box", "Bag full", function(sc)
  local bx = game.box
  if not bx then return end
  local isz = settings.menus.icon * sc
  local find_ = bx.item or {}
  ui.text("Your bag is full. Throw something away for:")
  icon(find_.icon, isz * 1.5, find_); ui.same_line(); ui.text_colored(settings.global.target_color, tostring(find_.name or "?"))
  ui.separator()
  -- (a set height: the window fits its contents, so a list sized to what's
  -- left of the window would chase its own size every frame)
  if ui.begin_child("bx_list", 0, list_height(SUI.LIST_ROWS, sc), true) then
    local k = item_rows("b", game.items or {}, BX.asking, isz); if k then BX.asking = k end
  end
  ui.end_child()
  local it = BX.asking and find(game.items, BX.asking)
  if it then
    ui.text_colored(0xffff8060, ("Throw away all %s (x%s)?"):format(tostring(it.name), tostring(it.count or 1))); ui.same_line()
    if ui.button("Yes##bx") then
      BX.asking = nil
      SUI.pending_drop = { action = "box_take", item = it, count = it.count or 1 }
      act("box_take", it)
    end
    ui.same_line(); if ui.button("No##bx") then BX.asking = nil end
  end
  if ui.button("Leave it##bx") then BX.asking = nil; act("box_leave") end
end)

-- Trades and presents -------------------------------------------------------
-- A trade (game.trade): pick what the partner offers, then up to three of
-- Kite's items to give for it, with what they're worth against the offer (a
-- trade goes when it's at least that); a fixed trade takes the items it names.
-- A present: one of Kite's items to a party member. Both ask first.
local TR = { offer = nil, give = {}, asking = false, item = nil, count = 1 }
local function worth_of(list, it)
  for _, x in ipairs(list or {}) do if item_key(x) == item_key(it) then return x.worth or 0 end end
  return 0
end
register("trade", "Trade", function(sc)
  local isz = settings.menus.icon * sc
  local h = list_height(SUI.LIST_ROWS, sc)
  local t = game.trade
  if not t then
    -- The present list: one of Kite's items, as many as chosen.
    ui.text("A present for them:")
    if ui.begin_child("pr_list", 340 * sc, h, true) then
      local k = item_rows("p", game.items or {}, TR.item, isz); if k then TR.item, TR.count, TR.asking = k, 1, false end
    end
    ui.end_child()
    local it = TR.item and find(game.items, TR.item)
    if it then
      local most = math.max(1, it.count or 1)
      if most > 1 then
        ui.set_next_item_width(160 * sc)
        local c, v = ui.slider_int("How many##pr", math.min(TR.count, most), 1, most); if c then TR.count = v end
      end
      if TR.asking then
        ui.text_colored(0xffff8060, ("Give %s x%d?"):format(tostring(it.name), TR.count)); ui.same_line()
        if ui.button("Yes##pr") then TR.asking = false; act("present", it, TR.count) end
        ui.same_line(); if ui.button("No##pr") then TR.asking = false end
      elseif ui.button("Give##pr") then TR.asking = true end
    end
    if api().back and ui.small_button("Back##pr") then api().back() end
    return
  end
  ui.text_colored(settings.global.target_color, "Trading with " .. tostring(t.partner and t.partner.name or "?"))
  -- What they offer.
  ui.begin_group()
  ui.text_disabled("THEY OFFER")
  if ui.begin_child("tr_offers", 300 * sc, h, true) then
    for i, o in ipairs(t.offers or {}) do
      ui.push_id("o" .. i)
      icon(o.icon, isz, o); ui.same_line()
      local label = ("%s x%s"):format(tostring(o.name), tostring(o.count or 1)) .. (o.worth and ("   (%d)"):format(o.worth) or "")
      if ui.selectable(label, TR.offer == i) then TR.offer, TR.give, TR.asking = i, {}, false end
      ui.pop_id()
    end
  end
  ui.end_child()
  ui.end_group()
  ui.same_line()
  -- What Kite gives: up to three of his items, with counts.
  ui.begin_group()
  ui.text_disabled("KITE GIVES (up to three)")
  if ui.begin_child("tr_items", 340 * sc, h, true) then
    for i, it in ipairs(t.items or {}) do
      ui.push_id("g" .. i)
      local key = item_key(it)
      local n = TR.give[key]
      icon(it.icon, isz, it); ui.same_line()
      local label = ("%s x%s   (%d)"):format(tostring(it.name), tostring(it.count or 1), it.worth or 0)
      if ui.selectable(label, n ~= nil) then
        local picked = 0
        for _ in pairs(TR.give) do picked = picked + 1 end
        if n then TR.give[key] = nil elseif picked < 3 then TR.give[key] = 1 end
        TR.asking = false
      end
      if n and (it.count or 1) > 1 then
        ui.same_line(); ui.set_next_item_width(90 * sc)
        local c, v = ui.slider_int("##n", n, 1, it.count); if c then TR.give[key] = v end
      end
      ui.pop_id()
    end
  end
  ui.end_child()
  ui.end_group()
  local offer = TR.offer and (t.offers or {})[TR.offer]
  if offer then
    local give, total = {}, 0
    for _, it in ipairs(t.items or {}) do
      local n = TR.give[item_key(it)]
      if n then give[#give + 1] = { it, n }; total = total + worth_of(t.items, it) * n end
    end
    if offer.worth then
      local need = math.max(1, offer.worth)
      local col = total >= need and 0xff60e080 or 0xffff8060
      ui.progress(math.min(1, total / need), 340 * sc, 0, ("%d / %d"):format(total, need), col)
    elseif offer.wants then
      local w = {}
      for _, x in ipairs(offer.wants) do w[#w + 1] = ("%s x%d"):format(tostring(x.name or (x.category .. ":" .. x.id)), x.count or 1) end
      ui.text_disabled("They want: " .. table.concat(w, ", "))
    end
    if #give > 0 then
      if TR.asking then
        ui.text_colored(0xffff8060, "Trade for " .. tostring(offer.name) .. "?"); ui.same_line()
        if ui.button("Yes##tr") then TR.asking = false; act("trade", offer, give); TR.give = {} end
        ui.same_line(); if ui.button("No##tr") then TR.asking = false end
      elseif ui.button("Trade##tr") then TR.asking = true end
    end
  else
    ui.text_disabled("Pick what you want from their offers.")
  end
  if api().back and ui.small_button("Back##tr") then api().back() end
end)

-- Grunty -------------------------------------------------------------------
-- The breeder's feeding list (game.grunty): the Grunty's traits so far, and
-- each food Kite has with what one does to them.
local GR = { food = nil, count = 1, asking = false }
local TRAITS = { { "size", "Size" }, { "smell", "Smell" }, { "crooked", "Crooked" }, { "cruel", "Cruel" },
                 { "iq", "IQ" }, { "pure", "Pure" } }
register("breeder", "Grunty", function(sc)
  local g = game.grunty
  if not g then return end
  ui.text_colored(settings.global.target_color, ("%s  Lv %s"):format(tostring(g.name or "Grunty"), tostring(g.level or "?")))
  ui.same_line(); ui.text_disabled(("(%s foods eaten)"):format(tostring(g.eaten or 0)))
  local food = GR.food and (g.foods or {})[GR.food]
  local top = 1
  for _, tr in ipairs(TRAITS) do top = math.max(top, math.abs((g.traits or {})[tr[1]] or 0)) end
  if ui.begin_table("traits", 3, { sizing_fixed = true }) then
    for _, tr in ipairs(TRAITS) do
      local v = (g.traits or {})[tr[1]] or 0
      local d = food and food.effects and food.effects[tr[1]] or 0
      ui.table_next_row()
      ui.table_next_column(); ui.text(tr[2])
      ui.table_next_column(); ui.progress(math.max(0, v) / top, 220 * sc, 0, tostring(v))
      ui.table_next_column()
      if d ~= 0 then ui.text_colored(d > 0 and 0xff60e080 or 0xffff8060, (d > 0 and "+" or "") .. tostring(d * GR.count)) end
    end
    ui.end_table()
  end
  ui.separator()
  local isz = settings.menus.icon * sc
  if ui.begin_child("gr_foods", 420 * sc, list_height(8, sc), true) then
    for i, f in ipairs(g.foods or {}) do
      ui.push_id(i)
      icon(f.icon, isz, f); ui.same_line()
      if ui.selectable(("%s x%s"):format(tostring(f.name), tostring(f.count or 1)), GR.food == i) then
        GR.food, GR.count, GR.asking = i, 1, false
      end
      ui.pop_id()
    end
    if #(g.foods or {}) == 0 then ui.text_disabled("Kite has no Grunty food.") end
  end
  ui.end_child()
  if food then
    local most = math.max(1, food.count or 1)
    if most > 1 then
      ui.set_next_item_width(160 * sc)
      local c, v = ui.slider_int("How many##gr", math.min(GR.count, most), 1, most); if c then GR.count = v end
    end
    if GR.asking then
      ui.text_colored(0xffff8060, ("Feed it %s x%d?"):format(tostring(food.name), GR.count)); ui.same_line()
      if ui.button("Yes##gr") then GR.asking = false; act("grunty_feed", food, GR.count) end
      ui.same_line(); if ui.button("No##gr") then GR.asking = false end
    elseif ui.button("Feed##gr") then GR.asking = true end
  end
  if api().back and ui.small_button("Back##gr") then api().back() end
end)

-- Tutorials ----------------------------------------------------------------
-- Orca walking Kite through a menu (game.tutorial): what she says, what the
-- step wants, and its list with the rows it doesn't want greyed; Do it does
-- the step.
-- It teaches: the step's button is lit on Aether's own
-- action bar (and the chat window), and Aether's button or hotkey does the
-- step (SUI.tutorial_take); its list rows light up the one it wants.
local BUTTON_NAME = { personal = "Personal menu", chat = "chat", action = "action", ok = "OK" }
-- The game button a step wants, from Aether's own action (or game button) ids.
local TUT_OF = { personal = "personal", toggle_chat = "chat", chat_menu = "chat", chat = "chat", action = "action", ok = "ok" }

-- The button the tutorial waits for right now, or nil.
function SUI.tutorial_want()
  local t = game.tutorial
  if not (t and t.step == "press" and settings.global.enabled and settings.menus.enabled and settings.menus.replace.tutorial ~= false) then return nil end
  return t.button
end

-- An Aether button or hotkey (id) that is the tutorial's step: does the step
-- and returns true (instead of its usual job).
function SUI.tutorial_take(id)
  local want = SUI.tutorial_want()
  if want and TUT_OF[id] == want then act("tutorial"); return true end
  return false
end
function SUI.tutorial_lit(id) local w = SUI.tutorial_want(); return w ~= nil and TUT_OF[id] == w end

-- A pulsing outline (the tutorial's "here"), over everything.
function SUI.pulse_rect(x, y, w, h)
  -- (on the window's own draw list, so it's clipped to the window; it
  -- pulses in brightness and only a little in size)
  local dl = ui.draw_list("window")
  local k = 0.5 + 0.5 * math.sin(ui.time() * 5)
  local col = (settings.global.target_color & 0xffffff) | (math.floor(120 + 135 * k) << 24)
  local o = (1 + 1.5 * k) * ui.scale()
  dl:rect(x - o, y - o, x + w + o, y + h + o, SUI.c(col), 4 * ui.scale(), 2 * ui.scale())
end

local function key_of(id)
  local k = input and input.hotkey and input.hotkey(id)
  return (k and k ~= "") and k or nil
end
local function on_bar(ids)
  for _, s in ipairs(settings.actionbar.slots) do
    if s.enabled and ids[s.action] then return s.label ~= "" and s.label or s.action end
  end
end

local function how_to(button)
  local g = settings.global
  local ways = {}
  if button == "personal" then
    local b = on_bar({ personal = true })
    if b then ways[#ways + 1] = 'click "' .. b .. '" on the action bar' end
    local k = key_of("personal")
    if k then ways[#ways + 1] = "press " .. k end
  elseif button == "chat" then
    local b = on_bar({ toggle_chat = true, chat = true })
    if b then ways[#ways + 1] = 'click "' .. b .. '" on the action bar' end
    local k = key_of("chat_menu")
    if k then ways[#ways + 1] = "press " .. k end
  elseif button == "action" or button == "ok" then
    local b = input and input.button and input.button(button)
    ways[#ways + 1] = "press " .. tostring(b or button)
  end
  if button == "action" or button == "ok" then
    SUI.glyph_text("Press {" .. button .. "} (" .. SUI.glyph_name(button) .. ").", g.target_color)
    return
  end
  ui.text_colored(g.target_color, "Open the " .. (BUTTON_NAME[button] or tostring(button)) .. ".")
  if SUI.pad_button(button) then SUI.glyph_text("In the game: {" .. button .. "}", g.subtext_color) end
  if #ways > 0 then
    ui.text("Here: " .. table.concat(ways, ", or ") .. ".")
    if button == "personal" or button == "chat" then ui.text_disabled("(It's lit up for you.)") end
  end
end

-- The gate lesson (tutorial pages "gate" and "gate_new_word"): Aether's own
-- Chaos Gate layout (three word boxes and Warp on one line, as the gate page
-- above), with the box or button Orca wants lit. The word she wants comes
-- from her line ("Select Bursting from the list."); the gate's words when
-- the runtime gives them (game.gate), else just that word.
-- The gate's server symbol (the mark the game shows left of the keywords):
-- drawn, since the fonts may not have Greek letters. Delta is a triangle;
-- the rest their letter's shape, roughly.
local GREEK = { Delta = "\u{394}", Theta = "\u{398}", Lambda = "\u{39B}", Sigma = "\u{3A3}", Omega = "\u{3A9}" }
-- Whether Aether's font has the Greek letters (all its fonts but Red Hat
-- Display; the runtime's own default font doesn't).
function SUI.greek_ok()
  local f = SUI.font_file()
  return f ~= nil and not tostring(f):lower():find("redhat", 1, true)
end
function SUI.server_mark(name, size)
  -- The server's letter, as the game writes it (the runtime gives the Greek
  -- letters since request 47), in the highlight colour.
  local letter = GREEK[tostring(name or "")]
  if letter and SUI.greek_ok() then
    ui.text_colored(settings.global.target_color, letter)
    return
  end
  -- (a font without Greek: the letter's shape, drawn)
  local s = size or (ui.font_size() + 4)
  local x, y = ui.cursor_screen_pos()
  local dl = ui.draw_list("window")
  local col = SUI.c(settings.global.target_color)
  local th = math.max(1.5, s / 9)
  local n = tostring(name or "")
  if n == "Delta" then
    dl:poly({ x + s / 2, y + 2, x + s - 2, y + s - 2, x + 2, y + s - 2 }, col, true, th)
  elseif n == "Lambda" then
    dl:line(x + 2, y + s - 2, x + s / 2, y + 2, col, th); dl:line(x + s / 2, y + 2, x + s - 2, y + s - 2, col, th)
  elseif n == "Theta" then
    dl:circle(x + s / 2, y + s / 2, s / 2 - 2, col, th, 20); dl:line(x + 4, y + s / 2, x + s - 4, y + s / 2, col, th)
  elseif n == "Sigma" then
    dl:line(x + s - 3, y + 3, x + 3, y + 3, col, th); dl:line(x + 3, y + 3, x + s / 2, y + s / 2, col, th)
    dl:line(x + s / 2, y + s / 2, x + 3, y + s - 3, col, th); dl:line(x + 3, y + s - 3, x + s - 3, y + s - 3, col, th)
  else
    dl:circle(x + s / 2, y + s / 2 - 1, s / 2 - 3, col, th, 20)
    dl:line(x + 3, y + s - 2, x + s / 2 - 2, y + s - 2, col, th); dl:line(x + s / 2 + 2, y + s - 2, x + s - 3, y + s - 2, col, th)
  end
  ui.dummy(s, s)
end

local TG = { page = nil, words = {}, want = nil }
local function tutorial_gate(t, cur, d)
  local sc = ui.scale()
  local g = settings.global
  if TG.page ~= cur.page then TG.page, TG.words, TG.want, TG.warped, TG.warp_asked = cur.page, {}, nil, nil, nil end
  local said = d and d.text and SUI.joined(d.text, " ") or ""
  -- ("Select Bursting from the list." / "Next for Part B, select Passed
  -- Over." / "in Part C, select Aqua Field.": the word Orca names now)
  local w = said:match("[Ss]elect%s+(.-)%s+from the list") or said:match("[Ss]elect%s+(.-)%.?%s*$")
  w = w and (w:gsub("%s+", " ")) or nil
  -- (keywords only on the New Keyword screen: "Select New Keyword." on the
  -- gate's first screen is the button, not a word)
  if cur.page ~= "gate_new_word" or (w and (w:lower():find("new keyword", 1, true) or w:lower() == "warp")) then w = nil end
  -- (Warp done with the pad's OK: once Orca has asked for it and the step
  -- has moved on, the window goes as it does for a click)
  if said:lower():find("select warp", 1, true) and t.step == "choose" then TG.warp_asked = true end
  if TG.warp_asked and t.step ~= "choose" then TG.warped = true end
  local function had(x) for _, v in ipairs(TG.words) do if v == x then return true end end return false end
  -- (a word picked with the pad's OK goes to the game, not through Aether:
  -- Orca moving on to the next word, or off words, means it was taken)
  if TG.want and w ~= TG.want and not had(TG.want) and #TG.words < 3 then TG.words[#TG.words + 1] = TG.want end
  TG.want = (w and not had(w)) and w or nil
  local col = #TG.words + 1
  local gate = game.gate
  local server = gate and gate.server_name
  if not server then
    for n, letter in pairs(GREEK) do if said:find(letter, 1, true) then server = n end end
  end
  server = server or "Delta"
  ui.text_colored(g.target_color, "Chaos Gate")
  ui.same_line(); ui.text_disabled(tostring(server))
  local choose = t.step == "choose"
  local new_word = cur.page == "gate_new_word"
  -- The words, as Aether's gate shows them: the server's symbol, one box
  -- each, then Warp.
  -- (lit while Orca explains it: "the symbol on the left next to the
  -- keyword", "the Server Symbol", "This symbol is delta")
  local sx, sy = ui.cursor_screen_pos()
  SUI.server_mark(server)
  if ui.is_item_hovered() then ui.tooltip("The server's symbol: these keywords lead to " .. tostring(server) .. ".") end
  local sl = said:lower()
  if sl:find("symbol", 1, true) then
    local mw = ui.text_size(GREEK[server] or "W")
    SUI.pulse_rect(sx, sy, math.max(mw, ui.font_size()), ui.font_size() + 2)
  end
  for i = 1, 3 do
    ui.same_line()
    local x, y = ui.cursor_screen_pos()
    local bw = 150 * sc
    local here = choose and new_word and i == col and TG.want
    local v = TG.words[i] or (here and TG.want) or "-"
    local list = { v }
    if here and gate and gate.words and gate.words[i] and #gate.words[i] > 0 then list = gate.words[i] end
    local sel = 1
    for k, s in ipairs(list) do if s == v then sel = k end end
    ui.set_next_item_width(bw)
    local picked
    if #list > 1 then
      local c, nv = ui.combo("##tutword" .. i, sel, list)
      picked = c and list[nv] == TG.want
    else
      picked = ui.button(v .. "##tutword" .. i, bw, 0) and here and ui.is_item_hovered()
    end
    if here then
      SUI.pulse_rect(x, y, bw, ui.font_size() + 6)
      if picked and act("tutorial") then TG.words[i] = TG.want; TG.want = nil end
    end
  end
  ui.same_line()
  local x, y = ui.cursor_screen_pos()
  local warp_lit = choose and new_word and #TG.words >= 3
  if ui.button("Warp##tutgate") and warp_lit and ui.is_item_hovered() then
    if act("tutorial") then TG.warped = true end   -- (the window goes: the warp follows)
  end
  if warp_lit then SUI.pulse_rect(x, y, ui.text_size("Warp") + 16 * sc, ui.font_size() + 6) end
  ui.spacing()
  -- The Area Status List, as Aether's gate shows it, once the three words
  -- are in: the part Orca talks about lit ("the field type", "dungeon").
  if #TG.words >= 3 then
    local s = said:lower()
    local lit = {}
    if s:find("field type") then lit["field type"] = true end
    if s:find("dungeon") then lit["dungeon"] = true end
    ui.text_colored(g.target_color, "Area Status List")
    gate_status(sc, TG.words, lit, true)
    ui.spacing()
  end
  -- What to do.
  if t.step == "press" then
    SUI.glyph_text("Step up to the gate: press {ok}.")
  elseif choose and not new_word then
    local bx, by = ui.cursor_screen_pos()
    if ui.button("New Keyword##tutgate") and ui.is_item_hovered() then act("tutorial") end
    SUI.pulse_rect(bx, by, ui.text_size("New Keyword") + 16 * sc, ui.font_size() + 6)
  end
end

-- A line of Orca's, marked for the dialog box: the button the step waits
-- for, and Aether's own key for it. (The server's Greek letter comes as
-- the game writes it.)
local HOTKEY_OF = { personal = "personal", chat = "chat_menu" }
function SUI.tutorial_mark(l)
  local t = game.tutorial
  local button = t and t.step == "press" and t.button or nil
  l = SUI.mark_buttons(l, button)
  -- "press the [triangle] button" + "or [Aether's key]": Aether's own way
  local hk = button and HOTKEY_OF[button] and input and input.hotkey and input.hotkey(HOTKEY_OF[button])
  if hk and hk ~= "" then
    -- ("the [C] or [Ctrl+H] button", so the line still reads on)
    l = l:gsub("({[%w_]+})(%s*[Bb]utton)", "%1 or {key_" .. hk:gsub("%%", "%%%%") .. "}%2", 1)
  end
  return l
end

-- The Personal, Party and Skills lessons: its own Personal
-- menu (the page list beside the page), with the control that does the step
-- lit, whatever Orca's words say the game's menu would need. Each click of
-- it is one of the lesson's steps (menu.act("tutorial")).
local TUT_PAGES = { personal = 1, personal_skills = 1, party = 6, party_invite = 6, skills = 5 }
local function lit_button(label, id, w)
  local sc = ui.scale()
  local bx, by = ui.cursor_screen_pos()
  local bw = w or (ui.text_size(label) + 24 * sc)
  local hit = ui.button(label .. "##" .. id, bw, 0) and ui.is_item_hovered()
  SUI.pulse_rect(bx, by, bw, ui.font_size() + 6)
  return hit
end
local function tutorial_personal(t, cur, sc)
  local choose = t.step == "choose"
  local o = menu and menu.options and select(2, pcall(menu.options)) or nil
  local want = t.label or (type(o) == "table" and o.items and o.items[t.row or 0] and o.items[t.row].label) or ""
  -- Which of Aether's pages the step leads to (on the first page: the
  -- row it wants, Party or Skills).
  local lead
  if cur.page == "personal" or cur.page == "personal_skills" then
    for i, p in ipairs(PAGES) do if p:lower() == tostring(want):lower() then lead = i end end
  end
  local here = TUT_PAGES[cur.page] or 1
  -- (fixed sizes, the window fitted round them: sizing the panels from the
  -- room left in a window that fits its contents feeds back and grows)
  local h = 340 * sc
  if ui.begin_child("tutnav", 150 * sc, h, true) then
    for i, p in ipairs(PAGES) do
      if choose and lead == i then
        local k = 0.5 + 0.5 * math.sin(ui.time() * 5)
        local tc = settings.global.target_color & 0xffffff
        ui.push_style_color("header", tc | (math.floor(60 + 90 * k) << 24))
        ui.push_style_color("text", 0xffffffff)
        local hit = ui.selectable("> " .. p .. "##tutpage" .. i, true) and ui.is_item_hovered()
        ui.pop_style_color(2)
        if hit then act("tutorial") end
      else
        ui.selectable(p .. "##tutpage" .. i, here == i)
      end
    end
  end
  ui.end_child()
  ui.same_line()
  if ui.begin_child("tutbody", 440 * sc, h, true) then
    if lead then
      ui.text_colored(settings.global.target_color, "Click " .. PAGES[lead] .. " on the left.")
      ui.separator()
      PAGE_FN[1](sc, nil)
    elseif cur.page == "party" or cur.page == "party_invite" then
      -- Aether's Party page invites from the member list in one go: Invite
      -- beside the name (each click takes the lesson one step on).
      ui.text_colored(settings.global.target_color, "Invite")
      local names = {}
      for _, m in ipairs(game.members or {}) do if not m.in_party then names[#names + 1] = m.name end end
      if #names == 0 then names = { "Orca" } end
      for i, n in ipairs(names) do
        ui.push_id("tutmem" .. i)
        if i == 1 and choose or (i == 1 and t.step == "press") then
          if lit_button("Invite", "tutinv") then act("tutorial") end
        else
          ui.small_button("Invite")
        end
        ui.same_line(); ui.text(tostring(n))
        ui.pop_id()
      end
      ui.text_disabled("(click Invite until " .. tostring(names[1]) .. " joins: the game asks a couple of times)")
    elseif cur.page == "skills" then
      ui.text_colored(settings.global.target_color, "Click " .. (want ~= "" and want or "the lit skill") .. ".")
      if not game_options(nil, t.row) then PAGE_FN[5](sc, nil) end
    else
      game_options(nil, choose and t.row or nil)
    end
  end
  ui.end_child()
end

register("tutorial", "Tutorial", function(sc, cur)
  local t = game.tutorial
  if not t then return end
  if cur and TUT_PAGES[cur.page] then
    tutorial_personal(t, cur, sc)
    return
  end
  if cur and (cur.page == "gate" or cur.page == "gate_new_word") then
    local d = game.dialog
    -- (Orca's words are in the dialog box, beside this window)
    tutorial_gate(t, cur, d)
    return
  end
  local d = game.dialog
  -- (Orca's words are in the dialog box, beside this window)
  if t.step == "press" then
    how_to(t.button)
  elseif t.step == "choose" then
    -- What to choose: the runtime's label, else the name in Orca's line
    -- ("choose Repth from the list", "choose First Aid! from the menu").
    local said = d and d.text and SUI.joined(d.text, " ") or ""
    local named = said:match("[Cc]hoose%s+(.-)%s+from the %a+") or said:match("[Ss]elect%s+(.-)%s+from the %a+")
    -- A paged list (the Repth lesson): the rows are the page showing, and
    -- the runtime fills in label once the wanted page is up. Until then the
    -- row number is about another page: turn to it first.
    local o = menu and menu.options and select(2, pcall(menu.options)) or nil
    -- (only a list that's showing rows can be on the wrong page: with none,
    -- as the chat lesson's orders, the row she names is drawn below)
    local has_rows = type(o) == "table" and o.items and #o.items > 0
    local off_page = t.page ~= nil and t.label == nil and has_rows
    local row = not off_page and type(o) == "table" and o.items and o.items[t.row]
    local name = t.label or (row and row.label) or (named and named:gsub("%s+", " ")) or nil
    if off_page then
      ui.text_colored(settings.global.target_color,
        ("Choose %s: it's on page %d."):format(name and ('"' .. name .. '"') or "it", t.page))
      -- (a list with unnamed pages: menu.page refuses it, "no pages"; only
      -- when the runtime gives the pages does Aether offer to turn them)
      local m = api()
      if type(o) == "table" and o.tabs and #o.tabs > 1 and m and m.page then
        local label = "Turn to page " .. tostring(t.page)
        local bx, by = ui.cursor_screen_pos()
        local bw = ui.text_size(label) + 24 * sc
        if ui.button(label .. "##tutpage", bw, 0) and ui.is_item_hovered() then
          local ok, why = m.page(t.page)
          if not ok then status.text, status.t = "Couldn't turn the page: " .. tostring(why or "not now"), ui.time() end
        end
        SUI.pulse_rect(bx, by, bw, ui.font_size() + 6)
      end
      SUI.glyph_text("Press {ok}: the step turns to it and chooses it.", settings.global.subtext_color)
      game_options()
    else
      ui.text_colored(settings.global.target_color,
        "Choose " .. (name and ('"' .. name .. '"') or ("row " .. tostring(t.row))) .. ": click it.")
      if not game_options(nil, t.row) then
        -- No list from the runtime here: the one row she wants, lit.
        local label = (name or ("Row " .. tostring(t.row))) .. (t.page and ("   (page " .. tostring(t.page) .. ")") or "")
        local bx, by = ui.cursor_screen_pos()
        local bw = math.max(260 * sc, ui.text_size(label) + 24 * sc)
        if ui.button("> " .. label .. "##tutrow", bw, 0) and ui.is_item_hovered() then act("tutorial") end
        SUI.pulse_rect(bx, by, bw, ui.font_size() + 6)
      end
    end
  else
    game_options()
  end
end)

-- Driving it -------------------------------------------------------------------

-- Every other game menu that's a list of choices right now (an NPC's or a
-- party member's menu, a statue, a fountain, the dog, Grunty's food, a field
-- transfer, the target pick, a question, ...): its title, what the game says
-- (game.dialog's text), and its own choices, chosen with
-- menu.choose; Back as Cancel. Screens that aren't a list stay the game's.
local GENERIC_NAME = {
  npc = "Talk", party_member = "Party member", player = "Player", save = "Save", storage = "Storage",
  breeder = "Grunty", box = "Treasure", symbol = "Symbol", virus = "Virus Core", idol = "Statue",
  fountain = "Spring of Myst", spring = "Spring of Myst", food = "Grunty's food", dog = "Dog", trade = "Trade", target = "Target",
  data_drain = "Data Drain", party = "Party", chat = "Chat", field_transfer = "Transfer",
  tutorial = "Tutorial", stream = "Stream", other = "Menu",
}
-- Questions with pages of their own (request 61).
-- (since 2026-12-19 the party's questions have the id "party", a server
-- character's words "npc", page "dialogue"; before, all were "personal")
local QUESTION_NAME = { invite = "Party invitation", trade_offer = "Trade offer", reset = "Return to the title", loot_roll = "Loot",
                        dialogue = "Talk" }
SUI.register_window("Aether Menu", "Every other menu (one shared window)", { group = "Game menu", centred = true })
local GENERIC = { name = "Menu", draw = function()
  -- (what's said is in the dialog box, apart from the choices)
  local cur = menu.current and menu.current()
  if not game_options(nil, nil, not (cur and cur.id == "tutorial")) then ui.text_disabled("(nothing to choose here)") end
end }

local function generic_takes(cur)
  local f, m = settings.menus, api()
  if not (f.enabled and f.generic and cur and cur.id ~= SUI.menu_released) then return false end
  if SUI.free_hidden("Aether Menu") then return false end
  -- (a menu Aether has a page for is its own; storage, saving and a full bag
  -- only while their data is there, and the generic list otherwise)
  if M[cur.id] and not (SUI.DATA_MENUS[cur.id] and not SUI.takes_screen(cur.id, cur.page)) then return false end
  if not (m and m.options and m.choose) then return false end
  local ok, o = pcall(m.options)
  return ok and type(o) == "table" and type(o.items) == "table" and #o.items > 0
end

-- Menus confirmed working in play: no "Use the game's menu" button.
local VERIFIED = { personal = true, tutorial = true, gate = true, options = true, trade = true, save = true,
                   shop = true, storage = true, box = true }

local function draw_menu(cur, generic)
  -- (the generic list when that's what took the screen: a save screen's card
  -- choice, a storage keeper's screen without its lists, ...)
  local entry = (not generic) and M[cur.id] or nil
  if not entry then
    GENERIC.name = QUESTION_NAME[cur.page] or GENERIC_NAME[cur.id] or (tostring(cur.id):gsub("_", " "):gsub("^%l", string.upper))
    entry = GENERIC
  end
  local f = settings.menus
  local sc = ui.scale() * f.scale
  local dw, dh = ui.display_size()
  -- The gate and the other menus size themselves to their contents; the rest take the set size.
  -- The tutorial between steps (Orca talking, nothing to choose or press):
  -- no window until the next step, the game's still hidden. The gate lesson
  -- stays up: she talks through what it shows.
  -- Menus whose words go to the dialog box (a keeper's first screen, an
  -- NPC's or object's choices, the tutorial's lessons).
  SUI.menu_words_in_box = entry == GENERIC or (SUI.KEEPER_PAGES[cur.id] and cur.page == "main") or cur.id == "tutorial"
  local tstep = cur.id == "tutorial" and game.tutorial
  -- (Orca's line waiting for a click counts: the step can't be done then)
  local talking = game.dialog and game.dialog.text and game.dialog.waiting
  -- (a press step too: Orca's line in the dialog box names the button, and
  -- Aether's own, and the action bar's button is lit; nothing to click here)
  -- (except picking the member to invite: Aether's Invite button is that)
  local pressing = tstep and tstep.step == "press" and cur.page ~= "party_invite"
  -- (Warp clicked in the gate lesson: its window goes until the next screen)
  if tstep and TG.warped and TG.page == cur.page and not ui.layout_mode() then return end
  if tstep and (tstep.step == "wait" or talking or pressing) and (pressing or (cur.page ~= "gate" and cur.page ~= "gate_new_word"))
    and not ui.layout_mode() then
    return
  end
  local fit = cur.id == "gate" or cur.id == "tutorial" or cur.id == "options" or entry == GENERIC or SUI.KEEPER_PAGES[cur.id] or SUI.DATA_MENUS[cur.id] ~= nil
  if not fit then ui.set_next_window_size(f.width * sc, f.height * sc, "first") end
  -- (game menus sit in the middle of the picture, always; the Personal menu
  -- goes where the player puts it)
  local centred = cur.id ~= "personal"
  if not centred then ui.set_next_window_pos(dw / 2, dh / 2, "first", 0.5, 0.5) end
  ui.push_style_color("window_bg", settings.global.bg_color | 0xff000000)
  ui.push_style_color("title_bg_active", settings.global.bar_bg | 0xff000000)
  -- (every generic list shares one place: its name changes, its ID doesn't)
  local title = "Aether " .. entry.name .. (entry == GENERIC and "###Aether Menu" or "")
  if SUI.begin_free(title, { no_collapse = true, no_background = not f.background, auto_resize = fit,
      centred = centred, menu = true,
      on_close = (cur.id == "gate" or cur.id == "options") and function() local mm = api(); if mm and mm.back then mm.back() end end
        or nil }) then
    -- Dialog-like menus (a keeper's first screen, an NPC's choices): their
    -- text at the dialog size.
    ui.set_window_font_scale(f.scale)
    -- A way back to the game's own menu (until this one closes), on menus
    -- not yet confirmed working in play; confirmed ones (VERIFIED) go
    -- without. Screens can still be turned off in Settings > Game menus.
    if not (VERIFIED[cur.id] or entry == GENERIC) then   -- (the generic lists are confirmed too)
      if ui.small_button("Use the game's menu##release") then SUI.menu_released = cur.id end
      if ui.is_item_hovered() then ui.tooltip("Hands this menu back to the game until it closes.\nTurn screens off for good in Settings > Game menus.") end
      ui.separator()
    end
    -- (in layout mode a click on the open menu picks it in the layout panel,
    -- as its placeholder's does)
    ui.begin_group()
    entry.draw(sc, cur)
    ui.end_group()
    if not centred and ui.layout_mode() and ui.is_item_clicked(0) then SUI.layout_pick = "free:" .. SUI.free_id(title) end
    if status.text and ui.time() - status.t < 4 then ui.text_colored(0xffff8060, status.text) end
  end
  SUI.end_free()
  ui.pop_style_color(2)
end

-- Layout mode: the Personal menu windows, as placeholders of about their
-- size, so they can be placed before the menu is ever opened. (The other
-- menus, shops, saving and the like, are always in the middle: not placed.)
local LAYOUT_MENUS = { { "Aether Personal menu", 760, 500 }, { "Aether Personal", 760, 500 } }
local function layout_placeholders()
  local sc = ui.scale() * settings.menus.scale
  local dw, dh = ui.display_size()
  for i, m in ipairs(LAYOUT_MENUS) do
    if not (m[1] == "Aether Personal" and SUI.own_personal) and not SUI.free_hidden(m[1]) then
      ui.set_next_window_pos(dw / 2 + (i - 1) * 24 * sc, dh / 2 + (i - 1) * 24 * sc, "first", 0.5, 0.5)
      -- (sized once, not to its contents: the menu shares this window, so a
      -- size dragged out here or on the menu is kept by both)
      ui.set_next_window_size(m[2] * sc, m[3] * sc, "first")
      if SUI.begin_free(m[1], { no_collapse = true }) then
        -- (a click picks it for the layout panel, as the HUD's windows)
        ui.begin_group()
        ui.text_disabled(m[4] or "Placed here when it opens.")
        local aw, ah = ui.content_region_avail()
        ui.dummy(math.max(1, aw), math.max(1, ah))
        ui.end_group()
        if ui.is_item_clicked(0) then SUI.layout_pick = "free:" .. SUI.free_id(m[1]) end
      end
      SUI.end_free()
    end
  end
end

local last_id
on("frame", function()
  local m = api()
  if not m then SUI.menu_replaced, SUI.menu_words_in_box = false, false; return end
  local f = settings.menus
  -- Only in The World: on the log-in screen and the desktop every menu is the
  -- game's (a replaced one there takes the mouse from the game's own).
  local in_world = game.valid and (game.mode == nil or game.mode == "world")
  local cur = in_world and normalise(m.current()) or nil
  -- Taken over only while it's open, and only on a screen Aether draws.
  for id in pairs(M) do
    hand_over(m, id, f.enabled and f.replace[id] and cur ~= nil and cur.id == id
      and SUI.takes_screen(id, cur.page) and not menu_hidden(id))
  end
  -- Any other menu that's a list of choices now: taken while it is.
  local generic = in_world and generic_takes(cur)
  -- A question's closing moment ("party_end", "dialogue_end": its outcome,
  -- no choices) stays held, drawn by nothing, so the game's window doesn't
  -- flash up between the question and what comes next.
  -- (and while menu.close() backs out through its pages: menu.current's
  -- closing, newer runtimes; nothing drawn, so the pages don't flash past)
  local closing = in_world and cur and (SUI.generic_id == cur.id or (f.enabled and M[cur.id] and f.replace[cur.id] and not menu_hidden(cur.id)))
    and ((not generic and type(cur.page) == "string" and cur.page:find("_end$") ~= nil) or cur.raw.closing == true)
  if closing then hand_over(m, cur.id, true)
  elseif generic then hand_over(m, cur.id, true); SUI.generic_id = cur.id
  elseif SUI.generic_id then hand_over(m, SUI.generic_id, false); SUI.generic_id = nil end
  if not game.valid then return end
  if not cur or cur.id ~= SUI.menu_released then SUI.menu_released = nil end
  if not cur and ui.layout_mode() and f.enabled then layout_placeholders() end
  if not cur then last_id = nil; P.opened = false; S.opened = false; SUI.menu_replaced, SUI.menu_words_in_box = false, false; return end
  if cur.id ~= last_id then status.text = nil; S.armed = false end
  last_id = cur.id
  local own = f.enabled and f.replace[cur.id] and M[cur.id] ~= nil and SUI.takes_screen(cur.id, cur.page) and not menu_hidden(cur.id)
  SUI.menu_replaced = own or generic or closing
  -- (always at full strength and taking clicks: a speaker's line while a
  -- menu Aether draws is up still fades the HUD, but not the menu itself)
  if (own or generic) and not closing then
    local a, fade = SUI.alpha, SUI.dialog_fade
    SUI.alpha, SUI.dialog_fade = 1, false
    draw_menu(cur, not own)
    SUI.alpha, SUI.dialog_fade = a, fade
  end
end)

-- Settings page (registered by 90_settings.lua) ---------------------------------

-- One page per menu: whether Aether draws it, and which of its screens.
-- The Game menus page: the shared look, then which menus Aether draws, each
-- with its screens folded under it.
local MENU_ORDER = { "personal", "shop", "gate", "storage", "save", "box", "trade", "breeder", "tutorial" }
function SUI.menus_page(f)
  local c, v = ui.checkbox("Replace the game's menus", f.enabled); if c then f.enabled = v end
  if not f.enabled then return end
  SUI.fit_item("Menu scale"); local c3, v3 = ui.slider("Menu scale", f.scale, 0.5, 2.5, "%.2f"); if c3 then f.scale = v3 end
  SUI.fit_item("Width"); local c4, v4 = ui.slider_int("Width", f.width, 400, 1600); if c4 then f.width = v4 end
  SUI.fit_item("Height"); local c5, v5 = ui.slider_int("Height", f.height, 300, 1200); if c5 then f.height = v5 end
  SUI.fit_item("Icon size"); local c6, v6 = ui.slider_int("Icon size", f.icon, 12, 48); if c6 then f.icon = v6 end
  local c7, v7 = ui.checkbox("Background", f.background); if c7 then f.background = v7 end
  local cg, vg = ui.checkbox("Every other game menu", f.generic); if cg then f.generic = vg end
  if ui.is_item_hovered() then ui.tooltip("Any other menu that's a list of choices (an NPC's, a statue, a question, ...) in one plain window: its choices, Back and Close") end
  ui.spacing(); ui.text("Menus")
  for _, id in ipairs(MENU_ORDER) do
    if M[id] then
      ui.push_id(id)
      local c8, v8 = ui.checkbox("##rep", f.replace[id] == true); if c8 then f.replace[id] = v8 end
      ui.same_line()
      local scr = f.screens[id]
      if scr and f.replace[id] then
        if ui.tree_node(M[id].name) then
          local keys = {}
          for k in pairs(SUI.MENU_PAGES[id] or {}) do keys[#keys + 1] = k end
          table.sort(keys); keys[#keys + 1] = "other"
          for _, k in ipairs(keys) do
            local name = (id == "shop" and k == "main") and "First page (Buy, Sell, Talk)" or SUI.SCREEN_NAMES[k]
            local c9, v9 = ui.checkbox(name .. "##scr" .. k, scr[k] == true); if c9 then scr[k] = v9 end
          end
          ui.tree_pop()
        end
      else
        ui.text(M[id].name)
      end
      ui.pop_id()
    end
  end
end

