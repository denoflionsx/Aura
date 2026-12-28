local buttons = { "left", "up", "right", "down", "square", "triangle", "circle", "cross" }
local holds = {
  { triggers = { "l2", "r2", "l2+r2", "r2+l2" }, ally = "l1", enemy = "r1" },
  { triggers = { "l1", "r1", "l1+r1", "r1+l1" }, ally = "l2", enemy = "r2" },
  { triggers = { "l2", "r2", "l1", "r1" }, ally = "l1", enemy = "r1", four = true },
}
-- Older games pair only the triggers.
A.can_hold_bumpers = pcall(input.pad_held, "l1+r1")
function A.pad_hold() return holds[A.can_hold_bumpers and settings.pad_hold] or holds[1] end
local keys = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=" }
local modifiers = { "", "Shift+", "Ctrl+", "Alt+" }
local pending, context_slot, wait_trigger

settings.default{ wxhb = true, double_tap_ms = 200, bar_layout = 1, bar_visible = { true, true, false, false }, bar_shape = { 1, 1, 1, 1 } }
A.bar_titles = { "Aero: action bar", "Aero: Shift bar", "Aero: Ctrl bar", "Aero: Alt bar" }
A.bar_shapes = { "1 × 12", "2 × 6", "3 × 4", "4 × 3", "6 × 2", "12 × 1" }
local columns = { 12, 6, 4, 3, 2, 1 }
local pad_title = "Aero: cross hotbar"
local compact_height = 146
local pad_layout

function A.bar_pad()
  if not settings.chords then return false end
  if settings.bar_layout ~= 1 then return settings.bar_layout ~= 3 end
  if pad_layout == nil or not (ui.layout_mode() or ui.drag_payload()) then pad_layout = A.last_pad() end
  return pad_layout
end

local function picker_pad()
  if settings.bar_layout == 4 then return settings.chords and A.last_pad() end
  return A.bar_pad()
end

-- Keep both banks' saved offsets. Each pair of keyboard bars shares its original 24 slots.
local offsets = { 0, 8, 32, 48, 16, 24, 40, 56 }
local function slot_number(index)
  return offsets[(index - 1) // 8 + 1] + (index - 1) % 8 + 1
end

local function key_slot(index)
  return index <= 24 and index or index + 8
end

local function key_number(index)
  return index <= 24 and index or index - 8
end

local function shortcut(index)
  return input.hotkey("slot" .. key_number(index))
end

for _, hold in ipairs(holds) do
  hold.left, hold.right = hold.triggers[1], hold.triggers[2]
  hold.order = hold.four and { 1, 2, 3, 4 } or { 4, 3, 2, 1 }
  hold.prompts = {}
  for group, trigger in ipairs(hold.triggers) do
    local first, second = trigger:match("(.+)%+(.+)")
    local prompt = first and { first, "then", second } or { trigger }
    hold.prompts[group] = prompt
    hold.prompts[group + 4] = { prompt[1], "then", table.unpack(prompt) }
  end
end

function A.held_set()
  local hold = A.pad_hold()
  for _, group in ipairs(hold.order) do
    local trigger = hold.triggers[group]
    if input.pad_held(trigger) then
      return settings.wxhb and input.pad_held(trigger, true) and group + 4 or group, trigger
    end
  end
end

local function put(index, action)
  savedata.slots[slot_number(index)] = action and { kind = action.kind, id = action.id, category = action.category } or nil
end

local function ensure_slots()
  if type(savedata.slots) ~= "table" then savedata.slots = {} end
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

function A.editing_hotbar()
  return pending and pending.editor
end

function A.edit_hotbar(pad)
  if not settings.hotbar or pending or ui.layout_mode() then return end
  ensure_slots()
  if pad == nil then pad = picker_pad() end
  pending = { editor = true, pad = pad, focus = 1 }
end

function A.use(action, target)
  if not action or A.editing_hotbar() then return end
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

local function chord(index)
  local buttons_held = { table.unpack(A.pad_hold().prompts[(index - 1) // 8 + 1]) }
  buttons_held[#buttons_held + 1] = buttons[(index - 1) % 8 + 1]
  return buttons_held
end

local function reset_selection(focus)
  pending.focus = focus or pending.source or 1
  pending.source, pending.pick, pending.confirm = nil, nil, nil
end

local function finish_edit()
  pending.closing = true
  wait_trigger = A.held_set()
end

local function remember()
  pending.undo = {}
  for index, slot in pairs(savedata.slots) do pending.undo[index] = slot end
end

local function swap(from, to)
  if from == to then return end
  if A.editing_hotbar() then
    remember()
    reset_selection(to)
  end
  local saved, source, target = savedata.slots, slot_number(from), slot_number(to)
  saved[source], saved[target] = saved[target], saved[source]
end

local function activate(index, pad)
  if A.editing_hotbar() then
    if pending.confirm or pending.pick then return end
    pending.pad, pending.twice = pad, pad and index > 32
    if pending.source == index then
      pending.confirm, pending.focus = "slot", 1
    elseif pending.source then
      swap(pending.source, index)
    else
      pending.source, pending.source_pad = index, pad
      pending.pick, pending.focus = not entry(index), index
    end
  elseif pending then
    put(index, not pending.clear and pending.action)
    local text = pending.clear and "Cleared" or pending.action.name
    if pad then
      A.toast(text, A.C.cyan, chord(index))
    else
      local key = shortcut(index)
      A.toast(key ~= "" and text .. "   /   " .. key or text, A.C.cyan)
    end
    finish_edit()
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
  if not A.in_world() or ui.layout_mode() or pending and pending.closing then return end
  if id == "edit_bar" then
    if A.editing_hotbar() then finish_edit()
    else A.edit_hotbar(true) end
    return
  end
  if id == "nav_cancel" then
    if A.editing_hotbar() and (pending.source or pending.confirm) then reset_selection()
    elseif pending then finish_edit()
    elseif A.interactions.back() then return
    elseif A.open.camera then A.open.camera, settings.camera = false, 2
    elseif not A.back_to_categories() then
      if A.replaced.personal then menu.close() else A.open.hub = false end
    end
    return
  end
  local key = tonumber(id:match("^slot(%d+)$"))
  local index = key and key_slot(key) or tonumber(id:match("^pad(%d+)$"))
  if pending then
    if index then activate(index, not key) end
    return
  end
  if game.dialog or menu.current() or wait_trigger and not key then return end
  if id == "view" then input.press("cam_mode") return end
  if id == "camera" then A.open.camera = true return end
  if id == "personal" then
    A.open.hub = not A.open.hub
    return
  end
  if not settings.hotbar or not game.player then return end
  ensure_slots()
  if index then activate(index)
  elseif id == "ally" then cycle(game.party, 2)
  elseif id == "enemy" then cycle(game.enemies, 1)
  elseif id == "attack" and game.auto_attack then input.auto_attack(not game.auto_attack.on) end
end)

on("save_loaded", function()
  pending, wait_trigger = nil, nil
end)

function A.assign(action)
  if not settings.hotbar then return end
  if A.button("##assign", "Assign to action bar", 178 * A.s, 28 * A.s) then
    pending = { action = action, pad = picker_pad(), focus = 1 }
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
    swap(from, index)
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

local function edit_target(index, action, x, y, w, h)
  if not pending.editor then return end
  if pending.source == index then
    ui.draw_list():rect(x, y, x + w, y + h, A.C.number, 4 * A.s, 2 * A.s)
  end
  drag(index, action, 36 * A.s)
end

local function pad_targets(held, twice)
  local s, dl = A.s, ui.draw_list()
  local hold = A.pad_hold()
  local x, y = ui.cursor_screen_pos()
  local wx, wy = ui.window_pos()
  local choice
  for panel = 1, 4 do
    local group = twice and panel + 4 or panel
    local left = x + (panel - 1) % 2 * 422 * s
    local top = y + (panel - 1) // 2 * 188 * s
    local active = group == held
    if active then A.cursor(dl, left, top, left + 414 * s, top + 180 * s, 0.75)
    else A.well(dl, left, top, left + 414 * s, top + 180 * s) end
    local label = A.prompt(dl, left + 13 * s, top + 7 * s, 18 * s, hold.prompts[group], true)
    A.text(dl, left + label + 21 * s, top + 8 * s, active and A.C.number or A.C.dim,
      active and "Press a slot" or twice and "Tap, then hold" or panel > 2 and not hold.four and "Hold in order" or "Hold", 14)
    for n = 1, 8 do
      local index = (group - 1) * 8 + n
      local action = entry(index)
      local dx, dy = offset(n)
      local bx = left + (34 + dx + (n > 4 and 68 or 0)) * s
      local by = top + (31 + dy * 1.16) * s
      local size = 36 * s
      ui.set_cursor_pos(bx - wx, by - wy)
      if pending.focus == index then ui.focus_next() end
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
      edit_target(index, action, bx, by, size, size)
    end
  end
  return choice
end

local function keyboard_targets()
  local s, dl = A.s, ui.draw_list()
  local width = (ui.content_region_avail() - 11 * 4 * s) / 12
  local choice, preview
  for position = 0, 47 do
    local key = (3 - position // 12) * 12 + position % 12 + 1
    if position % 12 ~= 0 then ui.same_line(0, 4 * s) end
    local index = key_slot(key)
    if pending.focus == index then ui.focus_next() end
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
    edit_target(index, action, x, y, width, 84 * s)
  end
  if preview then ui.text_colored(A.C.number, preview) end
  return choice
end

local function source_label()
  local index, pad = pending.source, pending.source_pad
  local action = entry(index)
  local key = pad and chord(index) or shortcut(index)
  if key == "" then key = "Slot " .. key_number(index) end
  local x, y = ui.cursor_screen_pos()
  local w = A.prompt(ui.draw_list(), x, y + 2 * A.s, 20 * A.s, key, pad)
  ui.dummy(w, 22 * A.s)
  ui.same_line()
  ui.text_colored(A.C.number, A.fit(action and action.name or "Empty slot", ui.content_region_avail(), 15))
end

local single_tabs = { "Controller", "Keyboard" }
local double_tabs = { "Controller", "Double tap", "Keyboard" }
local function targets()
  local s = A.s
  local held = settings.chords and A.held_set()
  local twice = pending.twice
  if settings.chords then
    local tabs = settings.wxhb and double_tabs or single_tabs
    -- Preview the held set without changing the tab a bumper tap will step from.
    if pending.pad and held and not ui.drag_payload() then twice = held > 4 end
    local current = not pending.pad and #tabs or twice and 2 or 1
    local chosen = (current - 1 + ui.category_step()) % #tabs + 1
    for index, label in ipairs(tabs) do
      if A.button(label, label, 112 * s, 26 * s, { selected = current == index }) then chosen = index end
      ui.same_line()
    end
    if current ~= chosen then
      pending.pad, pending.twice = chosen ~= #tabs, chosen == 2 and settings.wxhb
      pending.focus = pending.twice and 33 or 1
      twice = pending.twice
    end
  end
  if pending.source then source_label()
  elseif pending.editor then ui.text_colored(A.C.cyan, "Choose a slot to move or assign")
  elseif pending.clear then ui.text("Choose a slot to clear")
  else ui.text_colored(A.C.cyan, A.fit("Assign  /  " .. pending.action.name, ui.content_region_avail(), 15)) end
  ui.set_cursor_pos(12 * s, 72 * s)
  local choice
  if pending.pad then choice = pad_targets(held, twice)
  else choice = keyboard_targets() end
  pending.focus = nil
  ui.set_cursor_pos(12 * s, 452 * s)
  if pending.source then ui.text("Pick another slot to move or swap. Pick the same slot again to clear it.")
  elseif pending.editor then ui.text("Select a filled slot to move it, or an empty slot to choose a skill or item.")
  elseif pending.pad then ui.text("Hold the buttons shown, then press a direction or face button.")
  else ui.text("Click a slot or press its shortcut.") end
  return choice
end

function A.assignment()
  if not pending or pending.editor or not settings.hotbar then return false end
  input.navigate()
  local choice, s = targets(), A.s
  A.footer({ { "Esc", "cancel", "Back" } }, 240 * s)
  if A.button("##clear", pending.clear and "Assign" or "Clear a slot", 120 * s, 28 * s, { selected = pending.clear }) then pending.clear = not pending.clear end
  ui.same_line()
  if A.button("##cancel", "Cancel", 110 * s, 28 * s) then finish_edit()
  elseif choice then activate(choice, pending.pad) end
  return true
end

local function picker()
  local s, actions = A.s, game.actions.list
  source_label()
  ui.separator()
  local preview
  ui.begin_group(392 * s)
  local choice = A.scroll("actions", actions, 392 * s, 11, function(action, index, width, height)
    local clicked, over, x, y = A.row("##action", width, height, false)
    icon(ui.draw_list(), action, x, y, height, false)
    A.text(ui.draw_list(), x + height + 6 * s, y + 6 * s, A.C.text, A.fit(action.name, width - 112 * s, 15), 15)
    local cost = action.count and "x" .. action.count or (action.sp_cost or 0) .. " SP"
    A.text(ui.draw_list(), x + width - 6 * s, y + 6 * s, A.C.dim, cost, 14, "right")
    if over then preview = action end
    return clicked
  end, pending.focus and 1, 36 * s, true)
  pending.focus = nil
  ui.end_group()
  ui.same_line()
  A.details("bind", 418 * s, preview and preview.name)
  if not actions[1] then ui.text_disabled("No skills or items available")
  elseif not preview then ui.text("Select a skill or item.")
  elseif preview.kind == "skill" then A.skill_body(preview.id, game.player.sp)
  else A.item_body(preview.category, preview.id, preview.count, nil, true) end
  A.end_details()
  A.footer({ { "Enter", "ok", "Assign" }, { "Esc", "cancel", "Back" } }, 110 * s)
  if A.button("##back", "Back", 110 * s, 28 * s) then reset_selection()
  elseif choice then
    remember()
    put(pending.source, choice)
    reset_selection()
  end
end

local function confirm_clear()
  local s, scope, index = A.s, pending.confirm, pending.source
  local pad = pending.source_pad
  local count = pad and 8 or 12
  local first = index and ((pad and index or key_number(index)) - 1) // count * count + 1
  ui.set_cursor_pos(100 * s, 174 * s)
  if scope ~= "all" then source_label() end
  ui.set_cursor_pos(100 * s, 211 * s)
  ui.text(scope == "slot" and "Clear this assignment?" or scope == "set" and "Clear all " .. count .. " slots in this set?" or "Clear every action bar, including hidden and double-tap slots?")
  ui.set_cursor_pos(100 * s, 240 * s)
  ui.text_disabled("Shared by both layouts. Undo before editing again or closing the editor.")
  ui.set_cursor_pos(100 * s, 282 * s)
  if pending.focus then ui.focus_next() pending.focus = nil end
  if A.button("##cancel", "Cancel", 120 * s, 32 * s) then reset_selection() end
  ui.same_line()
  if A.button("##erase", "Clear", 120 * s, 32 * s, { color = A.C.bad }) then
    remember()
    if scope == "all" then savedata.slots = {}
    elseif scope == "slot" then put(index)
    else
      for slot = first, first + count - 1 do put(pad and slot or key_slot(slot)) end
    end
    reset_selection()
  end
end

local function editor()
  if pending.pick then return picker() end
  if pending.confirm then return confirm_clear() end
  local choice, s = targets(), A.s
  A.footer({ { "Esc", "cancel", pending.source and "Back" or "Done" }, { settings.chords and "Q / E", settings.chords and { "l1", "r1" }, "Layout" } }, 552 * s)
  if pending.source then
    if A.button("##replace", "Replace", 124 * s, 28 * s) then pending.pick, pending.focus = true, 1 end
  elseif A.button("##suggest", "Suggest", 124 * s, 28 * s, { disabled = next(savedata.slots) ~= nil or #game.actions.list == 0 }) then
    remember()
    for index = 1, math.min(#game.actions.list, 16) do put(index, game.actions.list[index]) end
  end
  ui.same_line()
  if A.button("##set", "Clear set", 100 * s, 28 * s, { disabled = not pending.source }) then pending.confirm, pending.focus = "set", 1 end
  ui.same_line()
  if A.button("##all", "Clear all", 100 * s, 28 * s, { disabled = not next(savedata.slots) }) then pending.confirm, pending.focus = "all", 1 end
  ui.same_line()
  if A.button("##undo", "Undo", 90 * s, 28 * s, { disabled = not pending.undo }) then
    savedata.slots, pending.undo = pending.undo, nil
    reset_selection()
  end
  ui.same_line()
  if A.button("##done", "Done", 100 * s, 28 * s, { primary = true }) then finish_edit()
  elseif choice then activate(choice, pending.pad) end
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

local function bar_menu(pad)
  if ui.menu_item("Edit action bar") then A.edit_hotbar(pad) end
  if context_slot and entry(context_slot) and ui.menu_item("Clear slot") then put(context_slot) end
  if ui.menu_item("Show bindings", nil, settings.hotbar_keys) then settings.hotbar_keys = not settings.hotbar_keys end
end

A.context[pad_title] = function()
  bar_menu(true)
  if ui.menu_item("Double tap", nil, settings.wxhb) then settings.wxhb = not settings.wxhb end
end

for bar, title in ipairs(A.bar_titles) do
  A.context[title] = function()
    bar_menu(false)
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
  if input.button("cam_mode") ~= "l2" or A.pad_hold().left ~= "l2" then return false end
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

local function diamonds(x, y, group, active, cx, cy, scale)
  local s, dl = A.s, ui.draw_list()
  local left = x + (cx - 128 * scale) * s
  local top = y + (cy - 60 * scale) * s
  local h = (12 + 7 * scale) * s
  A.prompt(dl, left + 2 * s, top - h - 4 * s, h, A.pad_hold().prompts[group], true)
  local size = 40 * scale * s
  for index = 1, 8 do
    local dx, dy = offset(index)
    local bx, by = left + dx * scale * s, top + dy * scale * s
    ui.set_cursor_pos(bx - x, by - y)
    slot((group - 1) * 8 + index, true, bx, by, size, size, active)
  end
end

-- Float the selected pair of diamonds forward from its preview.
local lift, held = {}
local function cross_bar(x, y, compact)
  if ui.drag_payload() ~= "slot" then held = A.held_set() end
  if compact then
    for side = 1, 2 do
      local group = held and held % 2 == side % 2 and held or side
      diamonds(x, y, group, held == group, side == 1 and 147 or 447, 86, 0.91)
    end
    return
  end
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
    diamonds(x, y, group, active, cx, cy, scale)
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
  ui.push_style_var("window_min_size", 1, 1)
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
      cross_bar(left, top, height == compact_height)
    end
  end
  A.finish()
  ui.pop_style_var()
end

local function bar_size(bar)
  local count = columns[settings.bar_shape[bar]] or 12
  local width, height = count * 52 + 9, 12 // count * 50 + 6
  return count, width, height, bar_scale(A.bar_titles[bar], width, height)
end

local function keyboard_bars(x, bottom, scale, side_scale, reserved)
  local left, y = game.screen.x + 4, bottom
  local player = settings.player and math.min(144 * A.k("Aero: player"), game.screen.h / 3) or 0
  local side = bottom - math.max(player, reserved)
  for bar, title in ipairs(A.bar_titles) do
    if settings.bar_visible[bar] then
      local count, width, height, s = bar_size(bar)
      local first = (bar - 1) * 12 + 1
      if count <= 3 then
        s = math.min(s * side_scale, (side - game.screen.y - 4) / height)
        bar_window(title, left + width * s / 2, side, width, height, s, count, first)
        left = left + width * s
      else
        s = s * scale
        bar_window(title, x, y, width, height, s, count, first)
        y = y - height * s
      end
    end
  end
  return y
end

on("frame", function()
  A.action_top, A.action_right = nil, nil
  local editing = ui.layout_mode()
  local m = menu.current()
  local personal = A.personal_page(m)
  if wait_trigger and not A.held_set() then wait_trigger = nil end
  if not A.in_world() or not game.player or chat and chat.is_open() or game.dialog and not personal then pending = nil return end
  if pending and (pending.closing or editing or (m and not personal) or not (pending.editor or A.open.hub or personal)) then pending = nil end
  local hold = settings.chords and not editing and A.pad_hold()
  if hold and not m and not pending then
    if not A.open.hub then camera() end
    if A.open.camera then return end
    input.bind_pad("personal", hold.left, "start")
  else
    A.open.camera = false
  end
  if not settings.hotbar then pending = nil return end
  ensure_slots()
  if hold then
    local replacing = personal and A.replaced.personal
    if ui.keyboard_navigation and (not m or replacing) and (not pending or pending.editor) then
      if replacing then input.navigate() end
      input.bind_pad("edit_bar", hold.left, "select")
      input.bind_pad("edit_bar", hold.right, "select")
    end
    if not m or pending then
      for group, trigger in ipairs(hold.triggers) do
        for index, button in ipairs(buttons) do
          local slot = (group - 1) * 8 + index
          input.bind_pad("pad" .. slot, trigger, button, settings.wxhb and ("pad" .. (slot + 32)) or nil, settings.double_tap_ms)
        end
      end
    end
    if not m and not pending then
      input.bind_pad("ally", hold.right, hold.ally)
      input.bind_pad("enemy", hold.left, hold.enemy)
      input.bind_pad("attack", hold.right, "start")
    end
  end
  if A.editing_hotbar() then
    input.navigate()
    if A.sheet("Edit action bar", 860, 540) then editor() end
    A.finish()
    return
  end
  if m and (not personal or not A.replaced.personal) then return end
  A.layout_bars(m or A.open.hub, true)
end)

-- Personal needs the compact dimensions even before the first draw.
function A.layout_bars(compact, draw)
  if pending then return 0, 0 end
  local pad = A.bar_pad()
  local keyboard = not pad or settings.bar_layout == 4
  local height = compact and compact_height or 256
  local size = pad and bar_scale(pad_title, 594, height) or 0
  local stack, side = height * size, 0
  if keyboard then
    for bar in ipairs(A.bar_titles) do
      if settings.bar_visible[bar] then
        local count, width, bar_height, s = bar_size(bar)
        if count > 3 then stack = stack + bar_height * s
        else side = side + width * s end
      end
    end
  end
  local scale = math.min(1, game.screen.h * (compact and 1 / 3 or 0.98) / math.max(stack, 1))
  local side_scale = compact and math.min(1, game.screen.w / 3 / math.max(side, 1)) or 1
  if not draw then return stack * scale, side * side_scale end
  local x, bottom = A.at(0.5, 0.988)
  local y = keyboard and keyboard_bars(x, bottom, scale, side_scale, compact and stack * scale or 0) or bottom
  if pad then bar_window(pad_title, x, y, 594, height, size * scale) end
end
