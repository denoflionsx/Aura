local buttons = { "left", "up", "right", "down", "square", "triangle", "circle", "cross" }
local triggers = { "l2", "r2", "l2+r2", "r2+l2" }
local prompts = { { "l2" }, { "r2" }, { "l2", "then", "r2" }, { "r2", "then", "l2" } }
local keys = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=" }
local modifiers = { "", "Shift+", "Ctrl+", "Alt+" }
local pending, context_slot

settings.default{ wxhb = true, double_tap_ms = 200, bar_visible = { true, true, false, false }, bar_shape = { 1, 1, 1, 1 } }
A.bar_titles = { "Aero: action bar", "Aero: Shift bar", "Aero: Ctrl bar", "Aero: Alt bar" }
A.bar_shapes = { "1 × 12", "2 × 6", "3 × 4", "4 × 3", "6 × 2", "12 × 1" }
local columns = { 12, 6, 4, 3, 2, 1 }
local pad_title = "Aero: cross hotbar"

-- Keep both banks' saved offsets. Each pair of keyboard bars shares its original 24 slots.
local offsets = { 0, 8, 32, 48, 16, 24, 40, 56 }
local function slot_number(index)
  return offsets[(index - 1) // 8 + 1] + (index - 1) % 8 + 1
end

local function key_slot(index)
  return index <= 24 and index or index + 8
end

local function shortcut(index)
  return input.hotkey("slot" .. (index <= 24 and index or index - 8))
end

for group = 1, 4 do
  local prompt = prompts[group]
  prompts[group + 4] = { prompt[1], "then", table.unpack(prompt) }
end

local function held_set()
  for group = #triggers, 1, -1 do
    local trigger = triggers[group]
    if input.pad_held(trigger) then
      return settings.wxhb and input.pad_held(trigger, true) and group + 4 or group
    end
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

local function activate(index, pad)
  if pending then
    put(index, not pending.clear and pending.action)
    local text = pending.clear and "Cleared" or pending.action.name
    if pad then
      local chord = { table.unpack(prompts[(index - 1) // 8 + 1]) }
      chord[#chord + 1] = buttons[(index - 1) % 8 + 1]
      A.toast(text, A.C.cyan, chord)
    else
      local key = shortcut(index)
      A.toast(key ~= "" and text .. "   /   " .. key or text, A.C.cyan)
    end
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
for index = 1, 48 do
  local key = modifiers[(index - 1) // 12 + 1] .. keys[(index - 1) % 12 + 1]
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
  local key = tonumber(id:match("^slot(%d+)$"))
  local index = key and key_slot(key) or tonumber(id:match("^pad(%d+)$"))
  if pending then
    if index then activate(index, not key) end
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
  elseif id == "ally" then cycle(game.party, 2)
  elseif id == "enemy" then cycle(game.enemies, 1)
  elseif id == "attack" and game.auto_attack then input.auto_attack(not game.auto_attack.on) end
end)

on("save_loaded", function()
  pending = nil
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
  if from and from >= 1 and from <= 64 then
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
  if amount <= 0 or not settings.context_hints or A.open.hub or menu.current() then return end
  local s, dl = A.s, ui.draw_list("background")
  local above = y >= game.screen.y + 60 * s
  y = math.min(y + (above and -60 or 260) * s, game.screen.y + game.screen.h - 56 * s)
  A.fade = amount
  A.panel(dl, x, y, x + 594 * s, y + 56 * s)
  for index = 1, 8 do
    local action = entry((group - 1) * 8 + index)
    local left = x + (12 + (index - 1) % 4 * 144) * s
    local top = y + (7 + (index - 1) // 4 * 23) * s
    local dx = A.pad_icon(dl, left, top, 18 * s, buttons[index]) + 4 * s
    local col = action and action.usable and A.C.text or A.C.dim
    A.text(dl, left + dx, top + s, col, A.fit(action and action.name or "—", 138 * s - dx, 14), 14)
  end
  A.fade = 1
end

local function pad_targets()
  local s, dl = A.s, ui.draw_list()
  local held = held_set()
  if held then pending.twice = held > 4 end
  local x, y = ui.cursor_screen_pos()
  local wx, wy = ui.window_pos()
  local choice
  for panel = 1, 4 do
    local group = pending.twice and panel + 4 or panel
    local left = x + (panel - 1) % 2 * 422 * s
    local top = y + (panel - 1) // 2 * 188 * s
    local active = group == held
    if active then A.cursor(dl, left, top, left + 414 * s, top + 180 * s, 0.75)
    else A.well(dl, left, top, left + 414 * s, top + 180 * s) end
    local label = A.prompt(dl, left + 13 * s, top + 7 * s, 18 * s, prompts[group], true)
    A.text(dl, left + label + 21 * s, top + 8 * s, active and A.C.number or A.C.dim,
      active and "Press a slot" or pending.twice and "Tap, then hold" or panel > 2 and "Hold in order" or "Hold", 14)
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
      if focus then A.text(dl, left + 401 * s, top + 8 * s, A.C.number, A.fit(name, 130 * s, 14), 14, "right") end
    end
  end
  ui.set_cursor_pos(12 * s, 448 * s)
  ui.text("Follow the triggers shown, then press a direction or face button to " .. (pending.clear and "clear." or "assign."))
  return choice
end

local function keyboard_targets()
  local s, dl = A.s, ui.draw_list()
  local width = (ui.content_region_avail() - 11 * 4 * s) / 12
  local choice, preview
  for position = 0, 47 do
    local key = (3 - position // 12) * 12 + position % 12 + 1
    if position % 12 ~= 0 then ui.same_line(0, 4 * s) end
    if key == 1 and pending.focus then ui.focus_next() end
    local index = key_slot(key)
    local x, y = ui.cursor_screen_pos()
    local clicked, over = A.button("##target" .. index, "", width, 84 * s)
    local binding, action = shortcut(index), entry(index)
    local name = action and action.name or "Empty"
    if clicked then choice = index end
    if over then
      A.cursor(dl, x, y, x + width, y + 84 * s, 0.8)
      preview = (binding ~= "" and binding or "Slot " .. key) .. "    " .. name
    end
    local cx = x + width / 2
    if binding ~= "" then
      A.prompt(dl, x + 4 * s, y + 4 * s, 16 * s, A.fit(binding, width - 16 * s, 11), false)
    end
    A.well(dl, cx - 20 * s, y + 22 * s, cx + 20 * s, y + 62 * s)
    if action then icon(dl, action, cx - 18 * s, y + 24 * s, 36 * s) end
    A.text(dl, cx, y + 65 * s, action and A.C.text or A.C.dim, A.fit(name, width - 6 * s, 12), 12, "center")
  end
  if preview then ui.text_colored(A.C.number, preview) end
  ui.set_cursor_pos(12 * s, 448 * s)
  ui.text("Click a slot or press its shortcut to " .. (pending.clear and "clear it." or "assign the action."))
  return choice
end

function A.assignment(cancel_key)
  if not pending or not settings.hotbar then return false end
  input.navigate()
  local s = A.s
  local pad = settings.chords and A.controller()
  A.section(pending.clear and "Clear a slot" or "Assign  /  " .. pending.action.name)
  if pad and pending.focus then ui.focus_next() end
  local choice
  if pad then choice = pad_targets()
  else choice = keyboard_targets() end
  pending.focus = nil
  local twice = pad and settings.wxhb
  A.footer({ { cancel_key, "cancel", "Back" } }, (twice and 398 or 240) * s)
  if twice then
    if A.button("##twice", pending.twice and "Show single press" or "Show double tap", 148 * s, 28 * s) then pending.twice = not pending.twice end
    ui.same_line()
  end
  if A.button("##clear", pending.clear and "Assign" or "Clear a slot", 120 * s, 28 * s, { selected = pending.clear }) then pending.clear = not pending.clear end
  ui.same_line()
  if A.button("##cancel", "Cancel", 110 * s, 28 * s) then pending = nil
  elseif choice then activate(choice, pad) end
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
    local size = pad and h * 0.87 or h - 17 * s
    icon(dl, action, x + (w - size) / 2, y + 2 * s, size, dim)
    local cost = action.count or action.sp_cost or 0
    if (cost > 0 or action.count) and h >= 30 * s then
      A.text(dl, x + w - 3 * s, y + size - 10 * s, action.count and A.C.number or A.C.cyan, tostring(cost), 12, "right")
    end
    if not pad then
      A.text(dl, x + w / 2, y + h - 15 * s, dim and A.C.dim or A.C.text, A.fit(action.name, w - 4 * s, 12), 12, "center")
    end
  end
  if pressed then dl:rect(x, y, x + w, y + h, A.C.number, 5 * s, 2 * s) end
  if settings.hotbar_keys then
    local key = pad and button or A.fit(shortcut(index), w - 9 * s, 9.5)
    if key ~= "" then A.prompt(dl, x - 2 * s, y - 2 * s, pad and h * 0.45 or 14 * s, key, pad) end
  end
  if clicked and not ui.layout_mode() then activate(index, pad) end
  if hover then context_slot = index end
  drag(index, action, h)
  if hover and action then
    if action.kind == "skill" then A.skill_tooltip(action.id, game.player.sp)
    else A.item_tooltip(action.category, action.id, action.count) end
  end
end

local function bar_menu()
  if context_slot and entry(context_slot) and ui.menu_item("Clear slot") then put(context_slot) end
  if ui.menu_item("Show bindings", nil, settings.hotbar_keys) then settings.hotbar_keys = not settings.hotbar_keys end
end

A.context[pad_title] = function()
  bar_menu()
  if ui.menu_item("Double tap", nil, settings.wxhb) then settings.wxhb = not settings.wxhb end
end

for bar, title in ipairs(A.bar_titles) do
  A.context[title] = function()
    bar_menu()
    if ui.begin_menu("Rows × columns") then
      for index, label in ipairs(A.bar_shapes) do
        if ui.menu_item(label, nil, settings.bar_shape[bar] == index) then settings.bar_shape[bar] = index end
      end
      ui.end_menu()
    end
    if ui.menu_item("Hide this bar") then settings.bar_visible[bar] = false end
  end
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

-- Float the selected pair of diamonds forward from its preview.
local lift = {}
local function cross_bar(x, y)
  local s, dl = A.s, ui.draw_list()
  local held = held_set()
  local step = ui.layout_mode() and 1 or 1 - math.exp(-22 * ui.delta_time())
  for group = 1, 8 do
    local amount = lift[group] or 0
    lift[group] = amount + ((group == held and 1 or 0) - amount) * step
  end
  local center = math.max(lift[3], lift[4], lift[7], lift[8])
  local function pair(group)
    local active = held == group
    local side = group % 2 == 1 and -1 or 1
    local ordered = (group - 1) % 4 >= 2
    local preview = group > 2
    local amount = lift[group]
    local opacity = active and 1 or held and 0.4 or preview and 0.8 or 1
    if not preview and not active then
      opacity = opacity * (1 - 3 * math.max(center, lift[group + 4]))
      if opacity <= 0 then return end
    end
    local scale = preview and 0.51 or 0.91
    local distance = preview and (ordered and 74 or 219) or 150
    local cy = preview and 58 or 188
    local cx = 297 + side * (distance + ((ordered and 0 or 150) - distance) * amount)
    cy = cy + (181 - cy) * amount
    scale = scale + (1.035 - scale) * amount
    A.fade = opacity
    local left = x + (cx - 128 * scale) * s
    local top = y + (cy - 60 * scale) * s
    local h = (12 + 7 * scale) * s
    A.prompt(dl, left + 2 * s, top - h - 4 * s, h, prompts[group], true)
    local size = 40 * scale * s
    for index = 1, 8 do
      local dx, dy = offset(index)
      local bx, by = left + dx * scale * s, top + dy * scale * s
      ui.set_cursor_pos(bx - x, by - y)
      slot((group - 1) * 8 + index, true, bx, by, size, size, active)
    end
    A.fade = 1
  end
  for group = 1, settings.wxhb and 6 or 4 do
    local shown = group
    if held and held > 4 and group == 3 + (held - 1) % 2 then shown = group + 4 end
    if shown ~= held then pair(shown) end
  end
  if held then
    pair(held)
    legend(held, x, y, lift[held])
  end
end

local function bar_scale(title, width, height)
  local screen = game.screen
  local s = math.min(A.k(title), (screen.w - 8) / width, (screen.h * 0.975) / height)
  if ui.layout_scale(title) == 1 then s = math.min(s, screen.w / (title == pad_title and 1080 or 1260)) end
  return s
end

local function bar_window(title, x, bottom, width, height, s, count, first)
  ui.set_next_window_pos(x, bottom, "always", 0.5, 1)
  ui.set_next_window_size(width * s, height * s)
  if A.begin(title, { no_title = true, no_resize = true, no_scroll = true, no_saved = true }, { scale = s, panel = false }) then
    local left, top = ui.window_pos()
    if top > game.screen.y + game.screen.h * 0.60 then
      A.action_top = math.min(A.action_top or top, top)
      A.action_right = math.max(A.action_right or 0, left + ui.window_size())
    end
    if ui.is_window_hovered() then context_slot = nil end
    if count then
      for index = 0, 11 do
        local dx, dy = (6 + index % count * 52) * s, (5 + index // count * 50) * s
        ui.set_cursor_pos(dx, dy)
        slot(key_slot(first + index), false, left + dx, top + dy, 49 * s, 46 * s)
      end
    else
      cross_bar(left, top)
    end
  end
  A.finish()
end

local function bar_size(bar)
  local count = columns[settings.bar_shape[bar]] or 12
  local width, height = count * 52 + 9, 12 // count * 50 + 6
  return count, width, height, bar_scale(A.bar_titles[bar], width, height)
end

-- Reserve the same space for Personal with either input device.
function A.bar_space()
  local height = 0
  for bar = 1, #A.bar_titles do
    if settings.bar_visible[bar] then
      local count, _, h, s = bar_size(bar)
      if count > 3 then height = height + h * s end
    end
  end
  return math.min(height, game.screen.h / 3)
end

local function keyboard_bars(x, bottom)
  local left, y = game.screen.x + 4, bottom
  local side = bottom - (settings.player and math.min(144 * A.k("Aero: player"), game.screen.h / 3) or 0)
  for bar, title in ipairs(A.bar_titles) do
    if settings.bar_visible[bar] then
      local count, width, height, s = bar_size(bar)
      local first = (bar - 1) * 12 + 1
      if count <= 3 or y - height * s < game.screen.y then
        s = math.min(s, (side - game.screen.y - 4) / height)
        bar_window(title, left + width * s / 2, side, width, height, s, count, first)
        left = left + width * s
      else
        bar_window(title, x, y, width, height, s, count, first)
        y = y - height * s
      end
    end
  end
end

on("frame", function()
  A.action_top, A.action_right = nil, nil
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
      for index, button in ipairs(buttons) do
        local slot = (group - 1) * 8 + index
        input.bind_pad("pad" .. slot, trigger, button, settings.wxhb and ("pad" .. (slot + 32)) or nil, settings.double_tap_ms)
      end
    end
    if not pending then
      input.bind_pad("ally", "r2", "l1")
      input.bind_pad("enemy", "l2", "r1")
      input.bind_pad("attack", "r2", "start")
    end
  end
  if pending or m and (not personal or not A.replaced.personal) then return end
  local pad = settings.chords and A.pad()
  if pad and (m or A.open.hub) and not input.pad_held("l2") and not input.pad_held("r2") then return end
  local x, y = A.at(0.5, 0.988)
  if pad then
    bar_window(pad_title, x, y, 594, 256, bar_scale(pad_title, 594, 256))
  else
    keyboard_bars(x, y)
  end
end)
