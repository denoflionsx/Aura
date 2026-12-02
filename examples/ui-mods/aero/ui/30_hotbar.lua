-- The action bar. On the online branch: ten slots of Aero's own, kept with the save (savedata),
-- keys 1-0 (Aero's hotkeys: the Mods window rebinds them), click or key to use, drag to swap, right
-- click to clear, drop a skill or item on one from Aero's windows; what's on them is used without a
-- menu (input.use_skill / use_item). Elsewhere: Kite's skills, cast through the Personal menu.

local kinds = {}

function A.skill_kind(id)
  if kinds[id] == nil then
    local info = A.skill_info(id)
    kinds[id] = info and info.kind or false
  end
  return kinds[id] or "attack"
end

local function draw_icon(dl, e, x0, y0, x1, y1, dim)
  if e.kind == "skill" then
    A.skill_icon(dl, A.skill_kind(e.id), x0, y0, x1, y1, dim)
  else
    local pad = (x1 - x0) * 0.12
    A.item_icon(dl, e.category, x0 + pad, y0 + pad, x1 - pad, y1 - pad, dim and A.alpha(0xff707070, A.fade) or nil)
  end
end

-- One slot; returns clicked, hovered.
local function slot(i, e, size, ready)
  local s = A.s
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button("##slot" .. i, size, size)
  local hovered = ui.is_item_hovered()
  local dl = ui.draw_list()
  A.well(dl, x, y, x + size, y + size)
  if not e.empty then
    local short = e.kind == "skill" and e.sp_cost and game.player and game.player.sp < e.sp_cost
    draw_icon(dl, e, x + 4 * s, y + 4 * s, x + size - 4 * s, y + size - 4 * s, not (e.usable and ready) or short)
    if short then dl:rect_filled(x + 2, y + 2, x + size - 2, y + size - 2, A.alpha(0x502060ff, A.fade), 6 * s) end
    if e.kind == "item" and e.count then
      A.text(dl, x + size - 5 * s, y + size - 17 * s, A.C.text, tostring(e.count), 13, "right")
    elseif (e.sp_cost or 0) > 0 then
      A.text(dl, x + size - 5 * s, y + size - 16 * s, A.C.sp[1], tostring(e.sp_cost), 12, "right")
    end
  end
  if e.binding and settings.hotbar_keys and not A.pad() then
    A.prompt(dl, x - 3 * s, y - 4 * s, 15 * s, e.binding)
  end
  if hovered then
    dl:rect(x + 1, y + 1, x + size - 1, y + size - 1, A.C.cyan, 6 * s, 2)
    if not e.empty then
      if e.kind == "skill" then A.skill_tooltip(e.id, game.player and game.player.sp) else A.item_tooltip(e.category, e.id, e.count) end
    end
  end
  return clicked, hovered
end

-- The slots: savedata.slots[1..10], each {} (empty) or { kind, id, category (items) }.
local function slots()
  local t = savedata.slots
  if type(t) ~= "table" then t = {} savedata.slots = t end
  for i = 1, 10 do
    if type(t[i]) ~= "table" then t[i] = {} end
  end
  return t
end

-- What Kite can use now of that (game.actions), or nil.
local function action(kind, id, category)
  for _, a in ipairs(game.actions and game.actions.list or {}) do
    if a.kind == kind and a.id == id and (kind == "skill" or a.category == category) then return a end
  end
end

-- Slot i as the bar shows it: { empty = true } or the kind, id and category with the game's name,
-- SP cost, count and whether it's usable now; and its key.
local function entry(i)
  local s = slots()[i]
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
  local key = input.hotkey("slot" .. i)
  e.binding = key ~= "" and key or nil
  return e
end

local function put(i, e)
  slots()[i] = (e and not e.empty) and { kind = e.kind, id = e.id, category = e.category } or {}
end

local function use(i, key)
  local s = slots()[i]
  if not s.kind then return false end
  if s.kind == "skill" then return input.use_skill(s.id, key) end
  return input.use_item(s.category, s.id, key)
end

if input.use_skill then -- (the online branch's)
  for i = 1, 10 do input.bind("slot" .. i, "Action bar slot " .. i, tostring(i % 10)) end
  on("hotkey", function(id)
    local i = tonumber(id:match("^slot(%d+)$") or "")
    if i and settings.hotbar then use(i) end
  end)
end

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

local function tray(title, n, fn)
  local x, y = A.at(0.5, 0.975)
  ui.set_next_window_pos(x, y, "always", 0.5, 1)
  local fade = (A.busy() and not ui.layout_mode()) and 0.3 or 1
  if A.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }, { fade = fade }) then
    local s = A.s
    ui.push_style_var("item_spacing", 5 * s, 5 * s)
    for i = 1, n do
      fn(i, 46 * s)
      if i < n then ui.same_line() end
    end
    ui.pop_style_var()
  end
  A.finish()
end

local function hotbar_window()
  local active = game.actions.active
  tray("Aero: action bar", 10, function(i, size)
    local e = entry(i)
    local clicked = slot(i, e, size, active)
    if clicked and not e.empty and not use(i) then
      A.toast((e.name or "That") .. " can't be used now", A.C.bad)
    end
    if ui.is_item_clicked(1) and not e.empty then put(i, nil) end
    if not e.empty and ui.begin_drag_source() then
      ui.set_drag_payload("slot", tostring(i))
      local dl = ui.draw_list()
      local x, y = ui.cursor_screen_pos()
      draw_icon(dl, e, x, y, x + size, y + size)
      ui.dummy(size, size)
      ui.end_drag_source()
    end
    drop_on(i)
  end)
end

local function skill_bar()
  local p = game.player
  if not p or not p.skills or #p.skills == 0 then return end
  local m = menu.current()
  local open = m and m.id == "personal"
  local n = math.min(10, #p.skills)
  tray("Aero: skill bar", n, function(i, size)
    local sk = p.skills[i]
    local e = { kind = "skill", id = sk.id, sp_cost = sk.sp_cost, usable = sk.usable or not open }
    if slot(i, e, size, true) then
      if open then
        local info = A.skill_info(sk.id)
        local t = game.target and game.target.key
        if info and info.target == "party" and t and not A.is_party(t) then t = nil end
        local ok, why = menu.act("use_skill", sk.id, t)
        if not ok then A.toast(sk.name .. ": " .. why, A.C.bad) end
      elseif input.press("personal") then
        A.toast("The menu is open: choose " .. sk.name .. " again to use it", A.C.dim)
      end
    end
    if ui.begin_drag_source() then
      ui.set_drag_payload("skill", tostring(sk.id))
      local x, y = ui.cursor_screen_pos()
      draw_icon(ui.draw_list(), e, x, y, x + size, y + size)
      ui.dummy(size, size)
      ui.end_drag_source()
    end
  end)
end

on("frame", function()
  if not settings.hotbar or not A.in_world() then return end
  if game.actions then
    if game.actions.active or ui.layout_mode() then hotbar_window() end
  else
    skill_bar()
  end
end)
