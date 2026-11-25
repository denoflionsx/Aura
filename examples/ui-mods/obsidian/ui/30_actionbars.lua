-- The action bar along the bottom.
-- Online: the port's hotbar (game.hotbar), drawn with the mod's icons. A click uses a slot
-- (input.use_hotbar; on the frame under the mouse, as the keys do with input.hover_target); slots
-- drag onto each other to swap, skills and items drag in from the spellbook and the bags
-- (input.set_hotbar), and a right click empties one.
-- Elsewhere (no port hotbar): Kite's first ten skills; a click casts through the Personal menu
-- (menu.act "use_skill"), opening it first (input.press "personal") when it's closed.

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
local function slot(i, e, size, ready)
  local s = O.s
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button("##slot" .. i, size, size)
  local hovered = ui.is_item_hovered()
  local dl = ui.draw_list()
  dl:image("icons/ui_slot.png", x, y, x + size, y + size)
  if not e.empty then
    local icon = e.kind == "skill" and O.skill_icon(O.skill_kind(e.id)) or O.item_icon(e)
    local usable = e.usable and ready
    local tint = usable and 0xffffffff or 0xff707070
    if e.kind == "skill" and e.sp_cost and game.player and game.player.sp < e.sp_cost then tint = 0xff8080d0 end
    O.icon(dl, icon, x + 3 * s, y + 3 * s, x + size - 3 * s, y + size - 3 * s, tint)
    if e.kind == "item" and e.count then
      O.text(dl, x + size - 4 * s, y + size - 15 * s, O.C.text, tostring(e.count), 12, "right")
    elseif e.sp_cost and e.sp_cost > 0 then
      O.text(dl, x + size - 4 * s, y + size - 15 * s, 0xff9ac4ff, tostring(e.sp_cost), 11, "right")
    end
  end
  dl:image("icons/ui_gloss.png", x, y, x + size, y + size)
  if e.binding then O.text(dl, x + 4 * s, y + 2 * s, O.C.dim, e.binding, 11) end
  if hovered then
    dl:rect(x + 1, y + 1, x + size - 1, y + size - 1, settings.accent, 0, 2)
    if not e.empty then
      if e.kind == "skill" then O.skill_tooltip(e.id) else O.item_tooltip(e.category, e.id, e.count) end
    end
  end
  return clicked, hovered
end

-- What the hotbar's drag carries: "slot" (a slot's number), "skill" (an id) or "item" ("cat:id").
local function drop_on(i)
  if not ui.begin_drop_target() then return end
  local from = ui.accept_drop("slot")
  if from then
    from = tonumber(from)
    local a, b = game.hotbar.slots[from], game.hotbar.slots[i]
    local function put(n, e)
      if e.empty then return input.set_hotbar(n, nil) end
      if e.kind == "skill" then return input.set_hotbar(n, "skill", e.id) end
      return input.set_hotbar(n, "item", e.category, e.id)
    end
    put(i, a)
    put(from, b)
  end
  local skill = ui.accept_drop("skill")
  if skill then input.set_hotbar(i, "skill", tonumber(skill)) end
  local item = ui.accept_drop("item")
  if item then
    local cat, id = item:match("(%d+):(%d+)")
    input.set_hotbar(i, "item", tonumber(cat), tonumber(id))
  end
  ui.end_drop_target()
end

local function hotbar_window()
  local hb = game.hotbar
  local title = "Obsidian: action bar"
  local x, y = O.at(0.5, 0.955)
  ui.set_next_window_pos(x, y, "always", 0.5, 1)
  if O.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }) then
    local s = O.s
    local size = 42 * s
    ui.push_style_var("item_spacing", 3 * s, 3 * s)
    for i = 1, 10 do
      local e = hb.slots[i] or { empty = true }
      local clicked = slot(i, e, size, hb.active)
      if clicked and not e.empty then
        if not input.use_hotbar(i) then O.toast((e.name or "That") .. " can't be used now", O.C.bad) end
      end
      if ui.is_item_clicked(1) and not e.empty then input.set_hotbar(i, nil) end
      if not e.empty and ui.begin_drag_source() then
        ui.set_drag_payload("slot", tostring(i))
        O.icon_item(e.kind == "skill" and O.skill_icon(O.skill_kind(e.id)) or O.item_icon(e), size)
        ui.end_drag_source()
      end
      drop_on(i)
      if i < 10 then ui.same_line() end
    end
    ui.pop_style_var()
    if not hb.active then
      local wx, wy = ui.window_pos()
      local ww, wh = ui.window_size()
      ui.draw_list():rect_filled(wx, wy, wx + ww, wy + wh, 0x60000000)
    end
  end
  O.finish()
end

-- No port hotbar: Kite's skills, cast through the Personal menu.
local function skill_bar()
  local p = game.player
  if not p or not p.skills or #p.skills == 0 then return end
  local title = "Obsidian: skill bar"
  local x, y = O.at(0.5, 0.955)
  ui.set_next_window_pos(x, y, "always", 0.5, 1)
  if O.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }) then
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

on("frame", function()
  if not settings.hotbar or not O.in_world() then return end
  -- Out of the way of the game's menus and conversations (they draw along the bottom too), but
  -- there in the Personal menu, whose skills the bar can cast.
  local m = menu.current()
  if m and m.id ~= "personal" and not ui.layout_mode() then return end
  -- The port's hotbar works in fields and dungeons out of conversations (game.hotbar.active):
  -- the bar goes when it doesn't (a conversation draws along the bottom).
  if game.hotbar then
    if game.hotbar.active or ui.layout_mode() then hotbar_window() end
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
