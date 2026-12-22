-- Keep saved bank offsets. Ordered trigger sets follow the two 16-slot banks.
local buttons = { "left", "up", "right", "down", "square", "triangle", "circle", "cross" }
local triggers = { "l2", "r2", "l2+r2", "r2+l2" }
local prompts = { { "l2" }, { "r2" }, { "l2", "then", "r2" }, { "r2", "then", "l2" } }
local keys = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=" }
local bank, pending, context_slot = 1

local function slot_number(index)
  if index > 24 then return 48 + (bank - 1) * 8 + index - 24 end
  if index > 16 then return 32 + (bank - 1) * 8 + index - 16 end
  return (bank - 1) * 16 + index
end

local function held_set()
  for group = #triggers, 1, -1 do
    if input.pad_held(triggers[group]) then return group end
  end
end

local function put(index, action)
  savedata.slots[slot_number(index)] = action and { kind = action.kind, id = action.id, category = action.category } or nil
end

local function slots()
  if type(savedata.slots) == "table" then return savedata.slots end
  local actions = game.actions.list
  if #actions == 0 then return end
  savedata.slots = {}
  for index = 1, math.min(#actions, 16) do put(index, actions[index]) end
  return savedata.slots
end

local function entry(index)
  local slot = savedata.slots[slot_number(index)]
  if type(slot) ~= "table" or not slot.kind then return end
  for _, action in ipairs(game.actions.list) do
    if action.kind == slot.kind and action.id == slot.id and action.category == slot.category then return action end
  end
  local info = slot.kind == "skill" and A.skill_info(slot.id) or slot.category and A.item_info(slot.category, slot.id)
  return { kind = slot.kind, id = slot.id, category = slot.category, name = info and info.name or "?", count = slot.category and 0 }
end

function A.use(action, target)
  if not action then return end
  local skill = action.kind == "skill"
  if not game.actions.active then
    return A.act(skill and "use_skill" or "use_item", skill and action.id or action, target)
  end
  local ok
  if skill then ok = input.use_skill(action.id, target)
  else ok = input.use_item(action.category, action.id, target) end
  if not ok then A.toast((action.name or "Action") .. " unavailable", A.C.bad) end
  return ok
end

local function activate(index)
  if pending then
    put(index, not pending.clear and pending.action)
    local text = (pending.clear and "Cleared" or pending.action.name) .. "   /   Bank " .. bank
    local chord
    if settings.chords and A.controller() then
      chord = { table.unpack(prompts[(index - 1) // 8 + 1]) }
      chord[#chord + 1] = buttons[(index - 1) % 8 + 1]
    else
      local key = input.hotkey("slot" .. index)
      text = text .. "   /   " .. (key ~= "" and key or "Slot " .. index)
    end
    A.toast(text, A.C.cyan, chord)
    pending = nil
  elseif not menu.current() then
    A.use(entry(index))
  end
end

local function cycle(list, first)
  if #list < first then return end
  local next_index = first
  for index = first, #list do
    if game.target and list[index].key == game.target.key then next_index = index + 1 end
  end
  for offset = 0, #list - first do
    local c = list[first + (next_index - first + offset) % (#list - first + 1)]
    if not c.dead and input.target(c.key) then return end
  end
end

input.bind("personal", "Live Personal panel", "P")
input.bind("bank", "Switch action bar", "Shift+Space")
for index = 1, 24 do
  local key = (index > 12 and "Shift+" or "") .. keys[(index - 1) % 12 + 1]
  input.bind("slot" .. index, "Action bar slot " .. index, key)
end

on("hotkey", function(id)
  if not A.in_world() or ui.layout_mode() then return end
  if id == "nav_cancel" then
    if A.interactions.back() then return end
    if A.open.camera then A.open.camera, settings.camera = false, 2
    elseif pending then pending = nil
    elseif not A.back_to_categories() then A.open.hub = false end
    return
  end
  local index = tonumber(id:match("^slot(%d+)$") or "")
  if pending then
    if index then activate(index)
    elseif id == "bank" then bank = 3 - bank end
    return
  end
  if game.dialog or menu.current() then return end
  if id == "view" then input.press("cam_mode") return end
  if id == "camera" then A.open.camera = true return end
  if id == "personal" then
    A.open.hub = not A.open.hub
    return
  end
  if not settings.hotbar or not game.player or not slots() then return end
  if index then activate(index)
  elseif id == "bank" then bank = 3 - bank
  elseif id == "ally" then cycle(game.party, 2)
  elseif id == "enemy" then cycle(game.enemies, 1)
  elseif id == "attack" and game.auto_attack then input.auto_attack(not game.auto_attack.on) end
end)

on("save_loaded", function()
  bank, pending = 1, nil
end)

function A.assign(action)
  if not settings.hotbar or not slots() then return end
  if A.button("##assign", "Assign to action bar", 178 * A.s, 28 * A.s) then
    pending = { action = action, focus = true }
  end
end

local function icon(dl, action, x, y, size, dim)
  if action.kind == "skill" then
    local info = A.skill_info(action.id)
    A.skill_icon(dl, info and info.kind, x, y, x + size, y + size, dim)
  else
    A.item_icon(dl, action.category, x, y, x + size, y + size, dim and A.alpha(0xff939fac, A.fade) or nil)
  end
end

function A.dropped_action()
  local skill = ui.accept_drop("skill")
  if skill then return { kind = "skill", id = tonumber(skill) } end
  local item = ui.accept_drop("item")
  if item then
    local category, id = item:match("^(%d+):(%d+)$")
    if category then return { kind = "item", category = tonumber(category), id = tonumber(id) } end
  end
end

local function drag(index, action, size)
  if action and ui.begin_drag_source() then
    ui.set_drag_payload("slot", tostring(index))
    local x, y = ui.cursor_screen_pos()
    icon(ui.draw_list(), action, x, y, size)
    ui.dummy(size, size)
    ui.end_drag_source()
  end
  if not ui.begin_drop_target() then return end
  local from = math.tointeger(ui.accept_drop("slot") or "")
  if from and from >= 1 and from <= 32 then
    local saved, source, target = savedata.slots, slot_number(from), slot_number(index)
    saved[source], saved[target] = saved[target], saved[source]
  else
    local dropped = A.dropped_action()
    if dropped and (not dropped.category or dropped.category >= 10) then put(index, dropped) end
  end
  ui.end_drop_target()
end

-- One D-pad and one face-button diamond per set, in controller order.
local function offset(index)
  local key = (index - 1) % 4
  local x = (index - 1) % 8 >= 4 and 132 or 0
  return x + (key == 0 and 0 or key == 2 and 84 or 42), key == 1 and 0 or key == 3 and 80 or 40
end

local function legend(group, x, y, amount)
  local s, dl = A.s, ui.draw_list()
  local expanded = group > 2
  if amount <= 0 or not expanded and (not settings.context_hints or A.open.hub or menu.current()) then return end
  A.fade = amount
  if expanded then
    local dx = A.prompt(dl, x + 12 * s, y + 8 * s, 16 * s, { "l1", "r1" }, true)
    A.text(dl, x + 15 * s + dx, y + 9 * s, A.C.number, "Bank " .. bank, 14)
  else
    dl = ui.draw_list("background")
    local above = y >= game.screen.y + 60 * s
    y = y + (above and -60 or 168) * s + (above and 1 or -1) * (1 - amount) * 12 * s
    A.panel(dl, x, y, x + 594 * s, y + 56 * s)
  end
  for index = 1, 8 do
    local action = entry((group - 1) * 8 + index)
    local column = expanded and (index - 1) // 4 or (index - 1) % 4
    local row = expanded and (index - 1) % 4 or (index - 1) // 4
    local left = x + (12 + column * (expanded and 442 or 144)) * s
    local top = y + ((expanded and 37 or 7) + row * (expanded and 30 or 23)) * s
    local dx = A.pad_icon(dl, left, top, 18 * s, buttons[index]) + 4 * s
    local col = action and action.usable and A.C.text or A.C.dim
    A.text(dl, left + dx, top + s, col, A.fit(action and action.name or "—", (expanded and 130 or 138) * s - dx, 14), 14)
  end
  A.fade = 1
end

local function pad_targets()
  local s, dl = A.s, ui.draw_list()
  local held = held_set()
  local x, y = ui.cursor_screen_pos()
  local wx, wy = ui.window_pos()
  local choice
  for group = 1, 4 do
    local left = x + (group - 1) % 2 * 422 * s
    local top = y + (group - 1) // 2 * 188 * s
    local active = group == held
    if active then A.cursor(dl, left, top, left + 414 * s, top + 180 * s, 0.75)
    else A.well(dl, left, top, left + 414 * s, top + 180 * s) end
    local label = A.prompt(dl, left + 13 * s, top + 7 * s, 18 * s, prompts[group], true)
    A.text(dl, left + label + 21 * s, top + 8 * s, active and A.C.number or A.C.dim,
      active and "Press a slot" or group > 2 and "Hold in order" or "Hold", 14)
    for n = 1, 8 do
      local index = (group - 1) * 8 + n
      local action = entry(index)
      local dx, dy = offset(n)
      local bx = left + (34 + dx + (n > 4 and 68 or 0)) * s
      local by = top + (31 + dy * 1.16) * s
      local size = 36 * s
      ui.set_cursor_pos(bx - wx, by - wy)
      local clicked = ui.invisible_button("##target" .. index, size, size)
      local focus = not held and (ui.is_item_hovered() or ui.is_item_focused())
      if clicked then choice = index end
      if focus then A.cursor(dl, bx, by, bx + size, by + size)
      else A.plate(dl, bx, by, bx + size, by + size, active) end
      if action then icon(dl, action, bx + 3 * s, by + 3 * s, size - 6 * s, false) end
      A.pad_icon(dl, bx - 7 * s, by - 2 * s, 18 * s, buttons[n])
      local name = action and action.name or "Empty"
      if n % 4 == 1 or n % 4 == 3 then
        local side = n % 4 == 1 and -1 or 1
        A.text(dl, bx + size / 2 + side * 9 * s, by + size, action and A.C.text or A.C.faint, A.fit(name, 76 * s, 12), 12, "center")
      else
        A.text(dl, bx + 41 * s, by + 10 * s, action and A.C.text or A.C.faint, A.fit(name, 61 * s, 12), 12)
      end
      if focus then A.text(dl, left + 401 * s, top + 8 * s, A.C.number, A.fit(name, 180 * s, 14), 14, "right") end
    end
  end
  ui.set_cursor_pos(12 * s, 448 * s)
  ui.text("Hold a trigger or both in the order shown. Press a direction or face button to " .. (pending.clear and "clear." or "assign."))
  return choice
end

local function keyboard_targets()
  local s, dl = A.s, ui.draw_list()
  local width = (ui.content_region_avail() - 11 * 4 * s) / 12
  local choice, preview
  for index = 1, 24 do
    if index % 12 == 1 then
      ui.dummy(1, 10 * s)
      A.section(index == 1 and "First row" or "Second row")
    else
      ui.same_line(0, 4 * s)
    end
    local x, y = ui.cursor_screen_pos()
    local clicked, over = A.button("##target" .. index, "", width, 105 * s)
    local key = input.hotkey("slot" .. index)
    local action = entry(index)
    local name = action and action.name or "Empty"
    if clicked then choice = index end
    if over then
      A.cursor(dl, x, y, x + width, y + 105 * s, 0.8)
      preview = (key ~= "" and key or "Slot " .. index) .. "    " .. name
    end
    local cx = x + width / 2
    if key ~= "" then
      A.prompt(dl, x + 4 * s, y + 6 * s, 16 * s, A.fit(key, width - 16 * s, 11), false)
    end
    A.well(dl, cx - 24 * s, y + 28 * s, cx + 24 * s, y + 76 * s)
    if action then icon(dl, action, cx - 21 * s, y + 31 * s, 42 * s) end
    A.text(dl, cx, y + 83 * s, action and A.C.text or A.C.dim, A.fit(name, width - 6 * s, 12), 12, "center")
  end
  ui.dummy(1, 12 * s)
  if preview then ui.text_colored(A.C.number, preview) end
  ui.set_cursor_pos(12 * s, 448 * s)
  ui.text("Click a slot or press its shortcut to " .. (pending.clear and "clear it." or "assign the action."))
  return choice
end

function A.assignment(cancel_key)
  if not pending or not settings.hotbar then return false end
  input.navigate()
  local s = A.s
  if ui.category_step() ~= 0 then bank = 3 - bank end
  A.section((pending.clear and "Clear a slot" or "Assign  /  " .. pending.action.name) .. "     ·     Bank " .. bank)
  if pending.focus then ui.focus_next() pending.focus = nil end
  local choice
  if settings.chords and A.controller() then choice = pad_targets()
  else choice = keyboard_targets() end
  A.footer({ { input.hotkey("bank"), { "l1", "r1" }, "Switch bank" }, { cancel_key, "cancel", "Back" } }, 370 * s)
  if A.button("##bank", "Switch bank", 120 * s, 28 * s) then bank = 3 - bank end
  ui.same_line()
  if A.button("##clear", pending.clear and "Assign" or "Clear a slot", 120 * s, 28 * s, { selected = pending.clear }) then pending.clear = not pending.clear end
  ui.same_line()
  if A.button("##cancel", "Cancel", 110 * s, 28 * s) then pending = nil
  elseif choice then activate(choice) end
  return true
end

local function slot(index, pad, x, y, w, h, active)
  local s, dl = A.s, ui.draw_list()
  local action = entry(index)
  local button = pad and buttons[(index - 1) % 8 + 1]
  local pressed = active and input.pad_held(button)
  local clicked = ui.invisible_button("##slot" .. index, w, h)
  local hover = ui.is_item_hovered()
  if hover or pressed then A.cursor(dl, x, y, x + w, y + h)
  elseif active then A.plate(dl, x, y, x + w, y + h, true)
  else A.well(dl, x, y, x + w, y + h) end
  if action then
    local dim = not action.usable
    if game.personal_ready and not game.actions.active then
      dim = not menu.can(action.kind == "skill" and "use_skill" or "use_item", action.category and action or action.id)
    end
    local size = h - (pad and 5 or 17) * s
    icon(dl, action, x + (w - size) / 2, y + 2 * s, size, dim)
    local cost = action.count or action.sp_cost or 0
    if cost > 0 or action.count then
      A.text(dl, x + w - 3 * s, y + size - 10 * s, action.count and A.C.number or A.C.cyan, tostring(cost), 12, "right")
    end
    if not pad then
      A.text(dl, x + w / 2, y + h - 15 * s, dim and A.C.dim or A.C.text, A.fit(action.name, w - 4 * s, 12), 12, "center")
    end
  end
  if pressed then dl:rect(x, y, x + w, y + h, A.C.number, 5 * s, 2 * s) end
  if settings.hotbar_keys then
    local key = pad and button or A.fit(input.hotkey("slot" .. index), w - 7 * s, 10)
    if key ~= "" then A.prompt(dl, x - 2 * s, y - 2 * s, pad and h * 0.45 or 14 * s, key, pad) end
  end
  if clicked and not ui.layout_mode() then activate(index) end
  if hover then context_slot = index end
  drag(index, action, h)
  if hover and action then
    if action.kind == "skill" then A.skill_tooltip(action.id, game.player.sp)
    else A.item_tooltip(action.category, action.id, action.count) end
  end
end

A.context["Aero: action bar"] = function()
  if context_slot and entry(context_slot) and ui.menu_item("Clear slot " .. context_slot) then put(context_slot) end
  if ui.menu_item("Switch bank") then bank = 3 - bank end
  if ui.menu_item("Show bindings", nil, settings.hotbar_keys) then settings.hotbar_keys = not settings.hotbar_keys end
end

local function camera_available()
  if input.button("cam_mode") ~= "l2" then return false end
  for _, action in ipairs(input.actions()) do
    if input.button(action) == "r3" then return false end
  end
  local bindings = input.bindings("r3")
  return bindings and bindings.pad[1] == "rightstick"
end

local function camera()
  if not camera_available() then A.open.camera = false return end
  if settings.camera == 1 then
    input.bind_pad("reserve", "l2")
    input.bind_pad("view", "r3")
  elseif settings.camera == 0 then
    input.bind_pad("camera", "l2")
  end
  if not A.open.camera then return end
  input.navigate()
  if A.sheet("First person", 462, 202) then
    local s = A.s
    A.hints({ { nil, "l2", "Action bar" }, { nil, "r3", "Unused" } })
    ui.text_wrapped("Move first person to the right stick click to keep the trigger free for shortcuts?")
    ui.dummy(1, 4 * s)
    if A.button("##move", "Move first person", 204 * s, 34 * s) then settings.camera, A.open.camera = 1, false end
    ui.same_line()
    if A.button("##keep", "Keep trigger", 204 * s, 34 * s) then
      settings.camera, A.open.camera = 2, false
      input.press("cam_mode")
    end
  end
  A.finish()
end

local function bar_hint(dl, x, y, key, label)
  local s = A.s
  local width = A.pad_icon(dl, x, y + 8 * s, 16 * s, key)
  A.text(dl, x + width + 4 * s, y + 9 * s, A.C.cyan, label, 13)
end

-- Scale around each pair of diamonds. Bring the ordered set to the middle.
local lift, center, lead = { 0, 0 }, 0, 1

local function cross_bar(x, y)
  local s, dl = A.s, ui.draw_list()
  local held = held_set()
  local expanded = held and held > 2
  local step = ui.layout_mode() and 1 or 1 - math.exp(-22 * ui.delta_time())
  if held then
    local side = (held - 1) % 2 + 1
    if side ~= lead and center >= 1 / 3 then
      -- Releasing the first trigger sends the centered pair to the other side.
      center, lift[1], lift[2] = 2 - center, lift[2], lift[1]
    end
    lead = side
  end
  center = center + ((expanded and 1 or 0) - center) * step
  for side = 1, 2 do
    local active = held and side == lead
    lift[side] = lift[side] + ((active and 1 or held and -1 or 0) - lift[side]) * step
    local visible = side == lead and 1 or 1 - 3 * center
    if visible > 0 then
      local amount = lift[side]
      A.fade = visible
      local group = active and held or side
      local scale = 0.89 + 0.13 * amount
      local cx = 297 + (side == 1 and -159 or 159) * (side == lead and 1 - center or 1)
      local cy = 95 - 3 * amount
      local left = x + (cx - 128) * s
      local width = A.prompt(dl, left + 5 * s, y + 7 * s, 18 * s, prompts[group], true)
      if active and expanded then
        A.text(dl, left + width + 13 * s, y + 9 * s, A.C.cyan, side == 1 and "Extra left" or "Extra right", 14)
      else
        local right = side == 2
        bar_hint(dl, left + 46 * s, y, right and "r1" or "l1", "Bank")
        bar_hint(dl, left + 118 * s, y, right and "l1" or "r1", right and "Party" or "Enemy")
        if right then bar_hint(dl, left + 193 * s, y, "start", "Auto") end
      end
      if active then
        local glow = math.max(0, amount)
        local inset = (1 - glow) * 13 * s
        dl:rect_filled(left + inset, y + 28 * s, left + 256 * s - inset, y + 156 * s, A.alpha(A.C.cyan, 0.11 * glow), 12 * s)
        dl:rect(left - 5 * s + inset, y + 4 * s, left + 261 * s - inset, y + 159 * s, A.alpha(A.C.cyan, 0.65 * glow), 9 * s, 1.4 * s)
      end
      A.fade = visible * (1 + math.min(0, amount) * 0.45)
      local size = 40 * scale * s
      for index = 1, 8 do
        local dx, dy = offset(index)
        local bx, by = x + (cx + (dx - 128) * scale) * s, y + (cy + (dy - 60) * scale) * s
        ui.set_cursor_pos(bx - x, by - y)
        slot((group - 1) * 8 + index, true, bx, by, size, size, active)
      end
      A.fade = 1
    end
  end
  if held then legend(held, x, y, expanded and 1 - 6 * math.abs(1 - center) or lift[held]) end
end

on("frame", function()
  A.action_top = nil
  local editing = ui.layout_mode()
  local m = menu.current()
  local personal = m and m.id == "personal" and m.page == "main" and settings.hub
  if not A.in_world() or not game.player or game.dialog and not personal then pending = nil return end
  if not A.open.hub and not (m and m.id == "personal") then pending = nil end
  if settings.chords and not m and not editing then
    if not A.open.hub then camera() end
    if A.open.camera then return end
    input.bind_pad("personal", "l2", "start")
  else
    A.open.camera = false
  end
  if not settings.hotbar or not slots() then pending = nil return end
  if settings.chords and not editing and (not m or pending) then
    for group, trigger in ipairs(triggers) do
      for index, button in ipairs(buttons) do input.bind_pad("slot" .. ((group - 1) * 8 + index), trigger, button) end
    end
    if not pending then
      input.bind_pad("bank", "l2", "l1")
      input.bind_pad("bank", "r2", "r1")
      input.bind_pad("bank", "l2+r2", "l1")
      input.bind_pad("bank", "l2+r2", "r1")
      input.bind_pad("ally", "r2", "l1")
      input.bind_pad("enemy", "l2", "r1")
      input.bind_pad("attack", "r2", "start")
    end
  end
  if pending or m and (not personal or not A.replaced.personal) then return end
  local pad = settings.chords and A.pad()
  if pad and (m or A.open.hub) and not input.pad_held("l2") and not input.pad_held("r2") then return end
  local title = "Aero: action bar"
  local x, y = A.at(0.5, 0.988)
  ui.set_next_window_pos(x, y, "always", 0.5, 1)
  local width = pad and 594 or 628
  local height = pad and 164 or 112
  local s = math.min(A.k(title), (game.screen.w - 8) / width, (game.screen.h - 8) / height)
  if ui.layout_scale(title) == 1 then s = math.min(s, game.screen.w / 1260) end
  ui.set_next_window_size(width * s, height * s)
  if A.begin(title, { no_title = true, no_resize = true, no_scrollbar = true, no_saved = true }, { scale = s }) then
    local x0, y0 = ui.window_pos()
    A.action_top, A.action_right = y0, x0 + ui.window_size()
    if ui.is_window_hovered() then context_slot = nil end
    if pad then
      cross_bar(x0, y0)
    else
      for index = 1, 24 do
        local dx, dy = (9 + (index - 1) % 12 * 46) * s, (8 + (index - 1) // 12 * 50) * s
        ui.set_cursor_pos(dx, dy)
        slot(index, false, x0 + dx, y0 + dy, 43 * s, 46 * s)
      end
    end
    if pad and center > 0.03 then A.finish() return end
    local rail = (pad and 275 or 562) * s
    ui.set_cursor_pos(rail, (pad and 54 or 8) * s)
    if A.button("##bank", bank .. " / 2", 46 * s, 40 * s, { selected = bank == 2 }) then bank = 3 - bank end
    if ui.is_item_hovered() then ui.tooltip("Switch bar   " .. input.hotkey("bank")) end
    if game.auto_attack then
      ui.set_cursor_pos(rail, (pad and 98 or 58) * s)
      if A.button("##attack", "Auto", 46 * s, 40 * s, { selected = game.auto_attack.on }) then input.auto_attack(not game.auto_attack.on) end
    end
  end
  A.finish()
end)
