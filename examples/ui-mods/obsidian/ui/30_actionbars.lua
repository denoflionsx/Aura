-- The action bar along the bottom.
-- Online: ten slots of Obsidian's own, kept with the character's save (savedata.slots, loaded with
-- on("save_loaded")), with keys 1-0 (Obsidian's hotkeys: input.bind, rebound in the Mods window).
-- What's on them is what Kite can use without a menu (game.actions); a click or its key uses a slot
-- (input.use_skill / use_item; a key's goes to the frame under the mouse, input.hover_target); slots
-- drag onto each other to swap, skills and items drag in from the spellbook and the bags, and a
-- right click empties one.
-- With a controller its own bar takes this one's place (31_padbar.lua), its slots drawn, filled and
-- used by what this file puts in O.slots.
-- Elsewhere (no game.actions): Kite's first ten skills; a click casts through the Personal menu
-- (menu.act "use_skill"), opening it first (input.press "personal") when it's closed.
-- Auto-attack (online builds with game.auto_attack): a button at the bar's left end turns the
-- game's auto-attack on and off (input.auto_attack, a click as input.press); lit while on, its
-- border pulsing while Kite swings (game.auto_attack.swinging). With the bar on, the game's own
-- marker goes (hud.hide "auto_attack"): the button shows it.

local kinds = {}

-- A skill's kind (its icon), from what the game says of it; kept, it doesn't change.
function O.skill_kind(id)
  if kinds[id] == nil then
    local info = game.skill_info(id)
    kinds[id] = info and info.kind or false
  end
  return kinds[id] or "attack"
end

-- One slot: the frame, the icon, the key, the count or SP; returns clicked, hovered.
-- entry: { kind = "skill"/"item", id, category, count, sp_cost, usable, binding } or { empty }.
-- fade (the controller's bar: how much of it shows, 1 all), lit (its button is held), quiet (no tooltip).
local function slot(i, e, size, ready, fade, lit, quiet)
  local s = O.s
  fade = fade or 1
  local function f(c) return O.alpha(c, (c >> 24) / 255 * fade) end
  local small = size < 26 * s -- (no room for its number)
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button("##slot" .. i, size, size)
  local hovered = ui.is_item_hovered()
  local dl = ui.draw_list()
  dl:image("icons/ui_slot.png", x, y, x + size, y + size, f(0xffffffff))
  if not e.empty then
    local icon = e.kind == "skill" and O.skill_icon(O.skill_kind(e.id)) or O.item_icon(e)
    local usable = e.usable and ready
    local tint = usable and 0xffffffff or 0xff707070
    if e.kind == "skill" and e.sp_cost and game.player and game.player.sp < e.sp_cost then tint = 0xff8080d0 end
    O.icon(dl, icon, x + 3 * s, y + 3 * s, x + size - 3 * s, y + size - 3 * s, f(tint))
    if small then
    elseif e.kind == "item" and e.count then
      O.text(dl, x + size - 4 * s, y + size - 15 * s, f(O.C.text), tostring(e.count), 12, "right")
    elseif e.sp_cost and e.sp_cost > 0 then
      O.text(dl, x + size - 4 * s, y + size - 15 * s, f(0xff9ac4ff), tostring(e.sp_cost), 11, "right")
    end
  end
  dl:image("icons/ui_gloss.png", x, y, x + size, y + size, f(0xffffffff))
  if e.binding then O.text(dl, x + 4 * s, y + 2 * s, O.C.dim, e.binding, 11) end
  if lit then dl:rect(x + 1, y + 1, x + size - 1, y + size - 1, O.C.gold, 0, 2 * s) end
  if hovered then
    dl:rect(x + 1, y + 1, x + size - 1, y + size - 1, settings.accent, 0, 2)
    if not e.empty and not quiet then
      if e.kind == "skill" then O.skill_tooltip(e.id) else O.item_tooltip(e.category, e.id, e.count) end
    end
  end
  return clicked, hovered
end

-- The slots, the character's: savedata.slots[1..10], each {} (empty) or { kind, id, category }.
local function slots()
  local t = savedata.slots
  if type(t) ~= "table" then t = {} savedata.slots = t end
  for i = 1, 10 do
    if type(t[i]) ~= "table" then t[i] = {} end
  end
  return t
end

-- Where slot i is kept: 1-10 are this bar's, 101-164 the controller's (31_padbar.lua: O.slots.pad).
local function cell(i)
  if i > 100 then return O.slots.pad(), i - 100 end
  return slots(), i
end

on("save_loaded", function()
  local n = 0
  for _, s in ipairs(slots()) do n = n + (s.kind and 1 or 0) end
  if n > 0 then O.toast(n .. " action bar slot" .. (n > 1 and "s" or "") .. " from this save", O.C.dim) end
end)

-- What Kite can use now of that (game.actions' list), or nil.
local function action(kind, id, category)
  for _, a in ipairs(game.actions and game.actions.list or {}) do
    if a.kind == kind and a.id == id and (kind == "skill" or a.category == category) then return a end
  end
end

-- Slot i for slot(): { empty = true }, or what's on it with the game's name, SP cost, count and
-- whether it's usable now, and its key.
local function entry(i)
  local t, at = cell(i)
  local s = t[at]
  local e = { empty = true }
  if s.kind then
    local a = action(s.kind, s.id, s.category)
    e = { kind = s.kind, id = s.id, category = s.category, usable = a and a.usable or false }
    if a then
      e.name, e.sp_cost, e.count = a.name, a.sp_cost, a.count
    elseif s.kind == "item" then
      e.count = 0 -- (none left: the game doesn't list it)
    end
  end
  if i <= 10 then
    local key = input.hotkey("slot" .. i)
    e.binding = key ~= "" and key or nil
  end
  return e
end

local function put(i, e)
  local t, at = cell(i)
  t[at] = (e and not e.empty) and { kind = e.kind, id = e.id, category = e.category } or {}
end

-- Uses slot i (on the character with key, else the target or the frame under the mouse).
local function use(i, key)
  local t, at = cell(i)
  local s = t[at]
  if not s.kind then return false end
  if s.kind == "skill" then return input.use_skill(s.id, key) end
  return input.use_item(s.category, s.id, key)
end

if input.use_skill then -- (online builds)
  for i = 1, 10 do input.bind("slot" .. i, "Action bar slot " .. i, tostring(i % 10)) end
  on("hotkey", function(id)
    local i = tonumber(id:match("^slot(%d+)$") or "")
    if i and settings.hotbar and not O.assign_to(i) then O.slots.press(i) end
  end)
end

-- The same, saying so when it can't be (an empty slot says nothing).
local function press(i)
  if use(i) then return end
  local e = entry(i)
  if not e.empty then O.toast((O.slots.name(e) or "That") .. " can't be used now", O.C.bad) end
end

-- What's on a slot, by name (the game's, also with none left).
local function name(e)
  if e.empty then return nil end
  if e.name then return e.name end
  local info = e.kind == "skill" and O.skill_info(e.id) or e.kind == "item" and O.item_info(e.category, e.id)
  return info and info.name
end

-- Auto-attack's button: lit while on, the border pulsing while Kite swings; a click turns it over.
local function auto_attack_button(size)
  local aa = game.auto_attack
  local s = O.s
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button("##auto_attack", size, size)
  local hovered = ui.is_item_hovered()
  local dl = ui.draw_list()
  dl:image("icons/ui_slot.png", x, y, x + size, y + size)
  local on = aa and aa.on
  O.icon(dl, O.skill_icon("attack"), x + 3 * s, y + 3 * s, x + size - 3 * s, y + size - 3 * s,
    on and 0xffffffff or 0xff707070)
  dl:image("icons/ui_gloss.png", x, y, x + size, y + size)
  O.text(dl, x + 4 * s, y + 2 * s, on and O.C.good or O.C.dim, "A", 11)
  if on then
    local a = aa.swinging and (0.55 + 0.45 * math.sin(ui.time() * 8)) or 1
    dl:rect(x + 1, y + 1, x + size - 1, y + size - 1, O.alpha(O.C.good, a), 0, 2 * s)
  elseif hovered then
    dl:rect(x + 1, y + 1, x + size - 1, y + size - 1, settings.accent, 0, 2)
  end
  if hovered and ui.begin_tooltip() then
    O.font(15)
    ui.text_colored(settings.accent, "Auto-attack")
    ui.pop_font()
    if not on then
      ui.text_disabled("Off")
    elseif aa.swinging then
      ui.text_colored(O.C.good, "On: swinging at " .. (game.target and game.target.name or "the target"))
    else
      ui.text_colored(O.C.good, "On: waiting for a target in reach")
    end
    ui.text_wrapped("Kite swings his weapon by himself while his target is in reach. Click to turn it "
      .. (on and "off" or "on") .. ".")
    ui.text_disabled("With Aura Settings > Game > Auto-attack: hold the attack button, or R.")
    ui.end_tooltip()
  end
  if clicked and not input.auto_attack(not on) then
    O.toast("Auto-attack can't be turned " .. (on and "off" or "on") .. " now", O.C.bad)
  end
end

-- What the bar's drag carries: "slot" (a slot's number), "skill" (an id) or "item" ("cat:id").
local function drop_on(i)
  if not ui.begin_drop_target() then return end
  local from = ui.accept_drop("slot")
  if from then
    from = tonumber(from)
    local a, b = entry(from), entry(i)
    put(i, a)
    put(from, b) -- (a swap)
  end
  local skill = ui.accept_drop("skill")
  if skill then put(i, { kind = "skill", id = tonumber(skill) }) end
  local item = ui.accept_drop("item")
  if item then
    local cat, id = item:match("(%d+):(%d+)")
    put(i, { kind = "item", category = tonumber(cat), id = tonumber(id) })
  end
  ui.end_drop_target()
end

-- A slot at the cursor that works: a click uses it, a right click empties it, it drags and is dropped on.
local function live_slot(i, size, active, fade, lit)
  local e = entry(i)
  local clicked = slot(i, e, size, active, fade, lit)
  if clicked and not e.empty and not ui.layout_mode() then press(i) end
  if ui.is_item_clicked(1) and not e.empty then put(i, nil) end
  if not e.empty and ui.begin_drag_source() then
    ui.set_drag_payload("slot", tostring(i))
    O.icon_item(e.kind == "skill" and O.skill_icon(O.skill_kind(e.id)) or O.item_icon(e), size)
    ui.end_drag_source()
  end
  drop_on(i)
end

-- For the controller's bar and the picker (31_padbar.lua); pad (its slots) is put here by that file.
O.slots = { entry = entry, put = put, press = press, name = name, slot = slot, live_slot = live_slot, auto_attack = auto_attack_button }

local function begin_bar(title)
  local x, y = O.at(0.5, 0.955)
  if settings.databar then
    local sc = game.screen
    y = math.min(y, sc.y + sc.h - 24 * O.k("Obsidian: data bar") - 4)
  end
  ui.set_next_window_pos(x, y, "always", 0.5, 1)
  local open = O.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true })
  if open then O.bar_top = select(2, ui.window_pos()) end
  return open
end

local function hotbar_window()
  local active = game.actions.active
  if begin_bar("Obsidian: action bar") then
    local s = O.s
    local size = 42 * s
    ui.push_style_var("item_spacing", 3 * s, 3 * s)
    if game.auto_attack and input.auto_attack then
      auto_attack_button(size)
      ui.same_line(0, 9 * s)
    end
    for i = 1, 10 do
      live_slot(i, size, active)
      if i < 10 then ui.same_line() end
    end
    ui.pop_style_var()
    if not active then
      local wx, wy = ui.window_pos()
      local ww, wh = ui.window_size()
      ui.draw_list():rect_filled(wx, wy, wx + ww, wy + wh, 0x60000000)
    end
  end
  O.finish()
end

-- No game.actions: Kite's skills, cast through the Personal menu.
local function skill_bar()
  local p = game.player
  if not p or not p.skills or #p.skills == 0 then return end
  if begin_bar("Obsidian: skill bar") then
    local s = O.s
    local size = 42 * s
    local open = menu.current()
    open = open and open.id == "personal"
    ui.push_style_var("item_spacing", 3 * s, 3 * s)
    for i = 1, math.min(10, #p.skills) do
      local sk = p.skills[i]
      local e = { kind = "skill", id = sk.id, sp_cost = sk.sp_cost, usable = sk.usable or not open, binding = nil }
      if slot(i, e, size, true) then
        if open then
          -- An enemy skill goes to the target; the party's to the target when it's one of us, else Kite.
          local info = game.skill_info(sk.id)
          local t = game.target and game.target.key
          if info and info.target == "party" and t and not O.is_party(t) then t = nil end
          local ok, why = menu.act("use_skill", sk.id, t)
          if not ok then O.toast(sk.name .. ": " .. why, O.C.bad) end
        elseif input.press("personal") then
          O.toast("The Personal menu is open: click " .. sk.name .. " again to use it", O.C.dim, O.skill_icon(O.skill_kind(sk.id)))
        end
      end
      if ui.begin_drag_source() then
        ui.set_drag_payload("skill", tostring(sk.id))
        O.icon_item(O.skill_icon(O.skill_kind(sk.id)), size)
        ui.end_drag_source()
      end
      if i < math.min(10, #p.skills) then ui.same_line() end
    end
    ui.pop_style_var()
  end
  O.finish()
end

-- Whether the game has the auto-attack marker (builds before it don't: hud.hide would refuse it).
local aa_part
local function has_aa_part()
  if aa_part == nil then
    aa_part = false
    for _, p in ipairs(hud.parts()) do aa_part = aa_part or p == "auto_attack" end
  end
  return aa_part
end

on("frame", function()
  O.bar_top = nil
  -- The game's auto-attack marker goes while the bar (and its button) is on.
  if has_aa_part() then
    if settings.hotbar and game.actions then hud.hide("auto_attack") else hud.show("auto_attack") end
  end
  if not settings.hotbar or not O.in_world() then return end
  -- Out of the way of the game's menus and conversations (they draw along the bottom too), but
  -- there in the Personal menu, whose skills the bar can cast.
  local m = menu.current()
  if m and m.id ~= "personal" and not ui.layout_mode() then return end
  -- Skills and items work without a menu in fields and dungeons out of conversations
  -- (game.actions.active): the bar goes when they don't (a conversation draws along the bottom),
  -- but stays, greyed, while the Character or Bags window is open, to drag skills and items onto
  -- (a town's included).
  if game.actions then
    if O.pad_bar_up() then return end -- (the controller's, in this one's place)
    if game.actions.active or ui.layout_mode() or O.open.character or O.open.bags or m then hotbar_window() end
  else
    skill_bar()
  end
end)

-- The game's answer to a menu.act this mod asked for (every file's actions come back here too).
on("menu_act", function(ev)
  if not ev.ok then
    O.toast(ev.action:gsub("_", " ") .. ": " .. (ev.reason or "refused"), O.C.bad)
  end
end)
