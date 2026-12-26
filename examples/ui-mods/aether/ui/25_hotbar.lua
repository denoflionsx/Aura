-- The hotbar. Ten slots of Aether's own, kept with the save
-- (savedata.slots: a renamed character keeps them, two saves never share a
-- bar), keys 1-0 (hotkeys "slot1".."slot10", rebound in the Mods window), what's
-- on them used without a menu (input.use_skill / use_item), their names, costs
-- and counts from game.actions. Online branch only.
-- The game has no cooldowns: a busy slot has usable = false. Skills use
-- Aether's own icons (15_skill_icons.lua), items theirs (16_item_icons.lua),
-- anything else its name's first letters.

local N = 10
SUI.HOTBAR_N = N

-- The new way (savedata + game.actions), or nil on an older runtime.
local function own_bar() return input.use_skill ~= nil and type(savedata) == "table" end

-- The slots kept with the save: the hotbar's (savedata.slots), or the
-- crossbar's (savedata.crossbar, 26_crossbar.lua), which are 101 and up here.
-- Returns the table and slot i's place in it.
local function saved(i)
  local cross = SUI.CROSS_BASE and i > SUI.CROSS_BASE
  local name = cross and "crossbar" or "slots"
  local t = savedata[name]
  if type(t) ~= "table" then
    t = cross and SUI.crossbar_fill() or {}
    -- (nothing to fill the crossbar with yet: it's kept from the first slot set)
    if #t > 0 or not cross then savedata[name] = t end
  end
  -- (a loaded save gives the slots back keyed "1".."10": numbers again)
  local moved
  for k, v in pairs(t) do
    if type(k) == "string" and tonumber(k) then moved = moved or {}; moved[tonumber(k)] = v end
  end
  if moved then
    for n, v in pairs(moved) do t[tostring(n)] = nil; if t[n] == nil then t[n] = v end end
  end
  return t, cross and i - SUI.CROSS_BASE or i
end
-- What the save has on slot i (nil or {} for nothing).
function SUI.saved_slot(i)
  local t, n = saved(i)
  return t[n]
end

local function action(kind, id, category)
  for _, a in ipairs(game.actions and game.actions.list or {}) do
    if a.kind == kind and a.id == id and (kind == "skill" or a.category == category) then return a end
  end
end

-- An item Kite carries, from game.items (for a slot game.actions doesn't list now).
local function carried(category, id)
  for _, it in ipairs(game.items or {}) do
    if it.category == category and it.id == id then return it end
  end
end

if own_bar() then
  for i = 1, N do input.bind("slot" .. i, "Hotbar slot " .. i, tostring(i % N)) end
  on("hotkey", function(id)
    local i = tonumber(id:match("^slot(%d+)$"))
    if i then SUI.use_slot(i) end
  end)
end

-- Slot i as it is now: {empty} or {kind, id, category, name, sp_cost, count, usable}.
function SUI.slot_state(i)
  local s = SUI.saved_slot(i)
  if type(s) ~= "table" or not s.kind then return { empty = true } end
  local a = action(s.kind, s.id, s.category)
  if not a and s.kind == "item" then
    -- (none left, or not usable here: still named, with its count)
    local it = carried(s.category, s.id)
    if it then a = { name = it.name, count = it.count, usable = false } end
  end
  return { kind = s.kind, id = s.id, category = s.category, name = a and a.name or s.name,
           sp_cost = a and a.sp_cost, count = a and a.count or (s.kind == "item" and 0 or nil),
           usable = a and a.usable or false }
end

-- The bar as it is now: { active, slots = { {empty} or {kind, id, category,
-- name, sp_cost, count, usable, binding} } }, or nil where there's none.
function SUI.hotbar_state()
  if game.hotbar then return game.hotbar end   -- (the preview's sample)
  if not (own_bar() and game.actions) then return nil end
  local slots = {}
  for i = 1, N do
    local key = input.hotkey and input.hotkey("slot" .. i) or ""
    local e = SUI.slot_state(i)
    e.binding = key ~= "" and key or nil
    slots[i] = e
  end
  return { active = game.actions.active, slots = slots }
end

-- Uses slot i (on a click or a hotkey press), on the character with key when given.
function SUI.use_slot(i, key)
  if own_bar() then
    local s = SUI.saved_slot(i)
    if type(s) ~= "table" or not s.kind then return false end
    if s.kind == "skill" then return input.use_skill(s.id, key) end
    return input.use_item(s.category, s.id, key)
  end
  return false
end

function SUI.can_set_slots() return own_bar() end

-- Puts an entry (kind "skill" or "item", id, category, name) or nothing on slot i.
function SUI.write_slot(i, e)
  if own_bar() then
    local t, n = saved(i)
    t[n] = e and { kind = e.kind, id = e.id, category = e.category, name = e.name } or {}
    if SUI.CROSS_BASE and i > SUI.CROSS_BASE then savedata.crossbar = t end
    return true
  end
  return false
end

-- One slot. `inactive`: the hotbar doesn't work right now (hotbar.active false:
-- a menu open, no field), so every slot is dimmed. `lit`: its button is down.
function SUI.slot_cell(i, s, sw, sh, f, inactive, lit)
  local g = settings.global
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  local clicked = SUI.hit("##hot" .. i, sw, sh)
  local hovered = ui.is_item_hovered()

  dl:rect_filled(x, y, x + sw, y + sh, SUI.c(g.bar_bg), g.rounding)
  if not s.empty then
    local dim = (s.usable == false or inactive)
    local tint = SUI.c(dim and 0xff606060 or 0xffffffff)
    local ic = s.icon
    if ic then
      dl:game_image(ic.file, ic.texture, x + 2, y + 2, x + sw - 2, y + sh - 2, tint,
        ic.u0 or 0, ic.v0 or 0, ic.u1 or 1, ic.v1 or 1)
    elseif s.kind ~= "item" and SUI.skill_icon_uv(s.id, s.name) then
      -- Aether's own skill icons (15_skill_icons.lua): one atlas texture for all of them.
      local u0, v0, u1, v1 = SUI.skill_icon_uv(s.id, s.name)
      dl:image(SUI.SKILL_ATLAS, x + 1, y + 1, x + sw - 1, y + sh - 1, tint, u0, v0, u1, v1)
    elseif s.kind == "item" and SUI.item_icon_uv(s.category, s.id, s.name) then
      -- And its own item icons (16_item_icons.lua).
      local u0, v0, u1, v1 = SUI.item_icon_uv(s.category, s.id, s.name)
      dl:image(SUI.ITEM_ATLAS, x + 1, y + 1, x + sw - 1, y + sh - 1, tint, u0, v0, u1, v1)
    else
      local abbr = (s.name or "?"):sub(1, 3)
      local tw, th = ui.text_size(abbr)
      SUI.label(dl, x + (sw - tw) / 2, y + (sh - th) / 2, abbr, dim and 0xff808080 or g.text_color)
    end
    local small = ui.font_size() * 0.75
    if f.show_counts and s.count then
      local t = tostring(s.count)
      local tw = ui.text_size(t) * 0.75
      SUI.label(dl, x + sw - tw - 2, y + sh - small - 1, t, g.text_color, small)
    end
    if f.show_cost and s.sp_cost and s.sp_cost > 0 then
      SUI.label(dl, x + 2, y + sh - small - 1, tostring(s.sp_cost), settings.colors.sp, small)
    end
  end
  if f.show_binding and s.binding then
    SUI.label(dl, x + 2, y + 1, s.binding, g.subtext_color, ui.font_size() * 0.7)
  end
  local pa = game.player and game.player.acting
  local casting = pa and not s.empty and pa.id ~= nil and pa.id == s.id
  local edge = (hovered or casting or lit) and g.target_color or g.border_color
  dl:rect(x, y, x + sw, y + sh, SUI.c(edge), g.rounding, (casting or lit) and 2 or 1)

  if hovered and f.tooltips and not s.empty then
    -- Its name, cost or count, and what the game says of it.
    local head = s.name or "?"
    if s.sp_cost and s.sp_cost > 0 then head = head .. "   SP " .. s.sp_cost end
    if s.count then head = head .. "   x" .. s.count end
    local lines = { head }
    local info
    if s.kind == "skill" and game.skill_info then info = game.skill_info(s.id)
    elseif s.kind == "item" and game.item_info and s.category then info = game.item_info(s.category, s.id) end
    local d = info and SUI.item_tip_text(info.description) or ""
    if d ~= "" then lines[#lines + 1] = d end
    ui.tooltip(table.concat(lines, "\n"))
  end

  -- Building the hotbar (62_hotbar_build.lua) takes the click first: dropping,
  -- placing, clearing. Otherwise a click uses the slot.
  local built = SUI.slot_build(i, s, clicked)
  if clicked and not built and not SUI.building() and not s.empty then
    SUI.use_slot(i)
  end
end

function SUI.hotbar()
  local f = settings.hotbar
  if SUI.crossbar_up() and SUI.visible(settings.crossbar) then return end   -- (the controller's stands in for it)
  local hb = SUI.hotbar_state()
  if not hb and not ui.layout_mode() then return end
  SUI.window("hotbar", true, function(sc)
    if not hb then
      ui.text_disabled("Hotbar (needs the online branch)")
      ui.dummy(f.slot * f.columns * SUI.sx, f.slot * SUI.sy)
      return
    end
    local inactive = hb.active == false
    local sw, sh = f.slot * SUI.sx, f.slot * SUI.sy
    local cols = math.max(1, f.columns)
    ui.push_style_var("item_spacing", 3 * sc, 3 * sc)
    for i, s in ipairs(hb.slots or {}) do
      if (i - 1) % cols ~= 0 then ui.same_line() end
      ui.begin_group()
      SUI.slot_cell(i, s, sw, sh, f, inactive)
      if f.show_names then
        local n = s.empty and "" or (s.name or "")
        ui.push_text_wrap(ui.cursor_pos() + sw)
        ui.text_disabled(n ~= "" and n or " ")
        ui.pop_text_wrap()
      end
      ui.end_group()
    end
    ui.pop_style_var()
  end)
end
