-- The controller's action bar, in the place of the ten slots while a controller plays.
-- A trigger held picks a set of eight slots, the D-pad's four and the face buttons' four: L2, R2, L2
-- then R2, R2 then L2 (input.bind_pad with "l2", "r2", "l2+r2", "r2+l2"). A trigger tapped first, then
-- held, picks another four sets (bind_pad's double_id). The two large sets are L2's and R2's, the two
-- small ones over them those both triggers pick; the set held comes to the front on its first
-- trigger's side, lit, with its slots' names over the bar.
-- settings.pad_hold: 1 as above, 2 with L1 and R1 held in L2's and R2's place, 3 with a set on each of
-- L2, R2, L1 and R1 (the small sets are L1's and R1's).
-- The slots are the character's: savedata.pad[1..64], eight a set. The first time they're filled with
-- the ten slots of the other bar and what else Kite can use.
-- Also with a trigger: L2+Start the Character window, R2+L1 the next ally, L2+R1 the next enemy,
-- R2+Start auto-attack.
-- O.assign: a skill's or an item's "Action bar" button (60_character.lua) puts O.assign_page in the
-- Character window's place, to pick the slot: with a controller by pressing what the slot will be
-- pressed with, else a click or the slot's key.
-- API: input.bind_pad, input.pad_held, input.last_device, input.button/actions/bindings,
-- input.navigate, input.target, input.auto_attack, savedata, on("hotkey").

local BUTTONS = { "left", "up", "right", "down", "square", "triangle", "circle", "cross" }
local HOLD = {} -- by settings.pad_hold: what's held for each set, its pictures, and what else they do
for i, h in ipairs({ { "l2", "r2", "l1", "r1" }, { "l1", "r1", "l2", "r2" }, { "l2", "r2", "l1", "r1" } }) do
  local l, r, l3, r3 = table.unpack(h)
  local t = { l = l, r = r, four = i == 3, character = { l, "start" }, attack = { r, "start" } }
  if t.four then
    t.sets, t.prompts = h, { { l }, { r }, { l3 }, { r3 } }
    t.enemy, t.ally = { r3, "start" }, { l3, "start" }
  else
    t.sets, t.prompts = { l, r, l .. "+" .. r, r .. "+" .. l }, { { l }, { r }, { l, "then", r }, { r, "then", l } }
    t.enemy, t.ally = { l, r3 }, { r, l3 }
  end
  for g = 1, 4 do t.prompts[g + 4] = { t.prompts[g][1], "then", table.unpack(t.prompts[g]) } end
  HOLD[i] = t
end
local PLACES = { { 0, 1 }, { 1, 0 }, { 2, 1 }, { 1, 2 } } -- a diamond's left, up, right, down
local TITLE = "Obsidian: controller bar"

local assigning -- what the picker is putting on a slot: { kind, id, category, name, icon, clear, twice }

O.pad_can = input.bind_pad ~= nil and input.use_skill ~= nil
O.pad_hold_can = O.pad_can and pcall(input.pad_held, "l1+r1") -- (an older Aura has only the triggers' pair)

function O.pad_hold() return HOLD[O.pad_hold_can and settings.pad_hold] or HOLD[1] end

-- The set the triggers held pick (1-8), or nil.
local function held_set()
  if not O.pad_can then return nil end
  local h = O.pad_hold()
  local sets = h.sets
  for k = 1, 4 do
    local g = h.four and k or 5 - k -- (both triggers before one; else as they're bound below)
    if input.pad_held(sets[g]) then
      return settings.pad_double and input.pad_held(sets[g], true) and g + 4 or g
    end
  end
end

function O.slots.pad()
  local t = savedata.pad
  if type(t) ~= "table" then
    t = {}
    local list = game.actions and game.actions.list or {}
    if #list > 0 then
      savedata.pad = t
      local has = {}
      local function add(e)
        local k = e.kind and e.kind .. (e.category or "") .. ":" .. e.id
        if k and not has[k] and #t < 16 then
          has[k] = true
          t[#t + 1] = { kind = e.kind, id = e.id, category = e.category }
        end
      end
      for i = 1, 10 do add(O.slots.entry(i)) end
      for _, a in ipairs(list) do add(a) end
    end
  end
  for i = 1, 64 do
    if type(t[i]) ~= "table" then t[i] = {} end
  end
  return t
end

-- A controller is what plays (not its pointer).
local function playing()
  local dev, _, pointer = input.last_device()
  return dev == "pad" and not pointer
end

-- Whether this bar is up, not the ten slots. (While windows are moved: the one that was up before.)
local up = false
function O.pad_bar_up()
  if not O.pad_can or settings.pad_bar == 3 then return false end
  if not ui.layout_mode() then up = settings.pad_bar == 2 or playing() end
  return up or settings.pad_bar == 2
end

-- ---------------------------------------------------------------- the picker

-- Puts it on a slot of the player's choosing: the Character window shows O.assign_page until then.
function O.assign(action)
  assigning = action
  action.fresh = true
  O.unask()
end
function O.assigning() return assigning ~= nil end
function O.assign_cancel()
  if not assigning then return false end
  assigning = nil
  O.back_to_list()
  return true
end

-- Slot i was picked (its button, key or a click): true when that was for the picker.
function O.assign_to(i)
  if not assigning then return false end
  local a = assigning
  O.slots.put(i, not a.clear and a or nil)
  if a.clear then return true end -- (more to empty, perhaps)
  O.toast(a.name .. " is on the action bar", O.C.good, a.icon)
  return O.assign_cancel()
end

-- Set g's eight slots as two diamonds, their top left at x, y (the window's own units): draw(i, size, n)
-- draws each at the cursor. Returns the width and height they take.
local GAP = 8
local function diamonds(g, x, y, size, step, draw)
  for n = 1, 8 do
    local p = PLACES[(n - 1) % 4 + 1]
    ui.set_cursor_pos(x + p[1] * step + (n > 4 and 3 * step + GAP * O.s or 0), y + p[2] * step)
    draw(100 + (g - 1) * 8 + n, size, n)
  end
  return 6 * step + GAP * O.s, 3 * step
end

-- A slot of the picker at the cursor: what's on it, and a click picks it.
local function pick(i, size, lit)
  local e = O.slots.entry(i)
  e.usable = true
  local x, y = ui.cursor_screen_pos()
  if assigning.fresh then ui.focus_next(); assigning.fresh = nil end -- (the keys start on the first)
  local clicked = O.slots.slot(i, e, size, true, 1, lit, true)
  if ui.is_item_hovered() or O.focused() then assigning.there = O.slots.name(e) or "nothing" end
  if O.focused() then
    ui.draw_list():rect(x, y, x + size, y + size, settings.accent, 0, 2 * O.s)
  end
  if clicked then assigning.choice = i end
end

function O.assign_page(w)
  local s, a = O.s, assigning
  local dl = ui.draw_list()
  a.there, a.choice = nil, nil
  input.navigate() -- (Cancel comes back here, and a trigger's buttons are the picker's)
  local pad = O.pad_bar_up()
  local x, y = ui.cursor_pos()
  local sx, sy = ui.cursor_screen_pos()
  if a.clear then
    O.text(dl, sx, sy + 4 * s, O.C.gold, "Pick the slots to empty", 18)
  else
    O.icon(dl, a.icon, sx, sy, sx + 32 * s, sy + 32 * s)
    O.text(dl, sx + 42 * s, sy + 4 * s, O.C.text, a.name, 18)
  end
  y = y + 42 * s
  if pad then
    ui.set_cursor_pos(x, y)
    if settings.pad_double then
      local held = held_set()
      if held then a.twice = held > 4 end
      a.twice = O.tabs("twice", { "Hold", "Tap, then hold" }, a.twice and 2 or 1, w) == 2
    end
    y = y + 34 * s
    local held = held_set()
    local cw, ch = (w - 12 * s) / 2, 168 * s
    for p = 1, 4 do
      local g = p + (a.twice and 4 or 0)
      local bx, by = x + (p - 1) % 2 * (cw + 12 * s), y + (p - 1) // 2 * (ch + 10 * s)
      ui.set_cursor_pos(bx, by)
      local px, py = ui.cursor_screen_pos()
      dl:rect_filled(px, py, px + cw, py + ch, held == g and O.alpha(settings.accent, 0.14) or 0x50000000)
      if held == g then dl:rect(px, py, px + cw, py + ch, settings.accent, 0, 1) end
      local gw = O.pad_glyphs(dl, px + 8 * s, py + 7 * s, 16 * s, O.pad_hold().prompts[g])
      O.text(dl, px + 14 * s + gw, py + 7 * s, O.C.dim, held == g and "now its button" or "and a button", 13)
      local size, step = 38 * s, 41 * s
      local dw = 6 * step + GAP * s
      diamonds(g, bx + (cw - dw) / 2, by + 34 * s, size, step, function(i, sz, n)
        local gx, gy = ui.cursor_screen_pos()
        pick(i, sz, held == g and input.pad_held(BUTTONS[n]))
        O.pad_glyph(dl, gx - 4 * s, gy - 3 * s, 15 * s, BUTTONS[n])
      end)
    end
    ui.set_cursor_pos(x, y + 2 * ch + 18 * s)
    ui.text_colored(O.C.dim, a.there and "On this one now: " .. a.there or "Hold the buttons shown and press the button it should be on, or pick a slot.")
  else
    local size = math.min(56 * s, (w - 9 * 5 * s) / 10)
    for i = 1, 10 do
      ui.set_cursor_pos(x + (i - 1) * (size + 5 * s), y)
      pick(i, size)
    end
    ui.set_cursor_pos(x, y + size + 12 * s)
    ui.text_colored(O.C.dim, a.there and "On this one now: " .. a.there or "Click a slot, or press its key.")
  end
  if a.choice then O.assign_to(a.choice) end -- (once they're all drawn: it closes the page)
end

-- The Character window's footer while it's picked.
function O.assign_footer()
  local a = assigning
  if not a then return end
  local other = a.clear and { "Back to " .. O.fit(a.name, 160 * O.s), function() a.clear = false end } or { "Empty slots", function() a.clear = true end, "Take what's on a slot off it" }
  O.footer({ other }, { { "Back", O.assign_cancel } })
end

-- ---------------------------------------------------------------- the bar

local shown = {} -- set -> how lit it is, 0 to 1 (eased)

-- The held set's eight names, in the small sets' place: the D-pad's on the left, the face buttons'.
local function names(g, x, y, w)
  local s, dl = O.s, ui.draw_list("background")
  O.panel(dl, x, y, x + w, y + 72 * s)
  for n = 1, 8 do
    local e = O.slots.entry(100 + (g - 1) * 8 + n)
    local nx, ny = x + (n > 4 and w / 2 or 0) + 7 * s, y + 4 * s + (n - 1) % 4 * 16.5 * s
    O.pad_glyph(dl, nx, ny, 14 * s, BUTTONS[n])
    O.text(dl, nx + 19 * s, ny, e.usable and O.C.text or O.C.dim, O.fit(O.slots.name(e) or "-", w / 2 - 30 * s, 12), 12)
  end
end

local function pad_window()
  local active = game.actions.active
  local x, y = O.at(0.5, 0.955)
  local W, H = 430, 171 -- (its top row fits between Kite's frame and the target's)
  ui.set_next_window_pos(x, y, "always", 0.5, 1)
  local s = O.k(TITLE)
  ui.set_next_window_size(W * s, H * s, "always")
  if O.begin(TITLE, { no_title = true, no_resize = true, no_scroll = true, no_saved = true, no_background = true, no_move = true }, nil, 0, s) then -- (its gaps look like the field: moved in the layout only)
    local dl = ui.draw_list()
    local wx, wy = ui.window_pos()
    local held = held_set()
    local ease = ui.layout_mode() and 1 or 1 - math.exp(-20 * ui.delta_time())
    for g = 1, 8 do shown[g] = (shown[g] or 0) + ((g == held and 1 or 0) - (shown[g] or 0)) * ease end

    local function set(g, sx, sy, size, step, strength)
      local on = shown[g]
      local fade = ((held and g ~= held) and 0.4 or 1) * (strength or 1)
      if not active then fade = fade * 0.55 end
      local sw, sh = 6 * step + GAP * s, 3 * step
      if on > 0.02 then
        dl:rect_filled(wx + sx, wy + sy, wx + sx + sw, wy + sy + sh, O.alpha(0xff0c0d10, 0.6 * on))
        dl:rect(wx + sx, wy + sy, wx + sx + sw, wy + sy + sh, O.alpha(settings.accent, on), 0, 1)
      end
      -- Its triggers, between its two upper buttons (a small one's over it).
      local h = 13 * s
      local gw = O.pad_glyphs(dl, 0, -99, h, O.pad_hold().prompts[g], 0)
      O.pad_glyphs(dl, wx + sx + (sw - gw) / 2, wy + sy + (strength and -14 or 3) * s, h, O.pad_hold().prompts[g], fade)
      diamonds(g, sx, sy, size, step, function(i, sz, n)
        local gx, gy = ui.cursor_screen_pos()
        O.slots.live_slot(i, sz, active, fade, g == held and input.pad_held(BUTTONS[n]))
        if step > 20 * s then O.pad_glyph(dl, gx - 3 * s, gy - 3 * s, 14 * s, BUTTONS[n], fade) end
      end)
    end

    -- Each side: the first trigger's own set large, the one both triggers pick small over it; the
    -- set held takes the large place, the one that was there its small one.
    for side = 1, 2 do
      local big, small = side, side + 2
      if held and (held - 1) % 2 + 1 == side then
        big = held
        small = held == side + 2 and side or held > 4 and (held == side + 4 and side + 6 or side + 4) or small
      end
      local step, mini = 31 * s, 16 * s
      local bw, mw = 6 * step + GAP * s, 6 * mini + GAP * s
      local left = side == 1 and 6 * s or (W - 6) * s - bw
      set(big, left, (H - 94) * s, 30 * s, step)
      if settings.pad_more and not (held and settings.pad_names) then set(small, W / 2 * s + (side == 1 and -mw - 14 * s or 14 * s), 14 * s, 15 * s, mini, 0.7) end
    end
    if game.auto_attack and input.auto_attack then
      ui.set_cursor_pos((W / 2 - 13) * s, (H - 27) * s)
      O.slots.auto_attack(26 * s)
    end
    if held and settings.pad_names then names(held, wx + (W / 2 - 162) * s, wy, 324 * s) end
  end
  O.finish()
end

-- ---------------------------------------------------------------- the buttons

-- The next one alive after the target in a list (from first on), round again at its end.
local function next_target(list, first)
  local n, at = #list - first + 1, 0
  if n < 1 then return end
  for i = first, #list do
    if game.target and list[i].key == game.target.key then at = i - first + 1 end
  end
  for k = 0, n - 1 do
    local c = list[first + (at + k) % n]
    if not c.dead and input.target(c.key) then return end
  end
end

on("hotkey", function(id)
  if not O.in_world() or ui.layout_mode() or not settings.hotbar then return end
  local i = tonumber(id:match("^pad(%d+)$") or "")
  if i then
    if not O.assign_to(100 + i) then O.slots.press(100 + i) end
  elseif id == "pad_character" then O.show("character")
  elseif id == "pad_ally" then next_target(game.party, 2)
  elseif id == "pad_enemy" then next_target(game.enemies, 1)
  elseif id == "pad_attack" and game.auto_attack then
    if not input.auto_attack(not game.auto_attack.on) then O.toast("Auto-attack can't be changed now", O.C.bad) end
  elseif id == "pad_view" then input.press("cam_mode") end
end)

on("save_loaded", function() assigning = nil end)

-- The game's first person view is a tap of a trigger as the game comes. Where the right stick's click
-- is free (nothing of the game's on it, no other input put on it), it can move there.
function O.pad_view_free()
  local b = O.pad_can and input.button("cam_mode")
  if b ~= "l2" and b ~= "r2" then return nil end
  for _, a in ipairs(input.actions()) do
    if input.button(a) == "r3" then return nil end
  end
  local r3 = input.bindings("r3")
  return r3 and r3.pad[1] == "rightstick" and b or nil
end

on("frame", function()
  if not O.pad_can or not O.in_world() or not game.player then assigning = nil return end
  local m = menu.current()
  -- The picker goes with the window it's in (60_character.lua).
  if assigning and not (O.open.character or m and m.id == "personal") then assigning = nil end
  if not settings.hotbar or settings.pad_bar == 3 or ui.layout_mode() and not O.pad_bar_up() then return end
  if not ui.layout_mode() and (not m or assigning) then
    local h = O.pad_hold()
    if assigning or game.actions and game.actions.active then
      for g = 1, 4 do
        for n = 1, 8 do
          local i = (g - 1) * 8 + n
          input.bind_pad("pad" .. i, h.sets[g], BUTTONS[n], settings.pad_double and "pad" .. (i + 32) or nil, settings.pad_double_ms)
        end
      end
    end
    if not assigning then
      input.bind_pad("pad_character", table.unpack(h.character))
      input.bind_pad("pad_ally", table.unpack(h.ally))
      input.bind_pad("pad_enemy", table.unpack(h.enemy))
      if game.auto_attack then input.bind_pad("pad_attack", table.unpack(h.attack)) end
      local trigger = settings.pad_view == 2 and h.l == "l2" and O.pad_view_free()
      if trigger then
        input.bind_pad("pad_nothing", trigger)
        input.bind_pad("pad_view", "r3")
      end
    end
  end
  if not O.pad_bar_up() or not game.actions then return end
  -- As the ten slots: gone in the game's menus and conversations. Over a window of this mod's a
  -- controller has the picker for (the mouse can still drag onto the bar), it's there while a trigger is held.
  if m and m.id ~= "personal" and not ui.layout_mode() then return end
  local window = m or O.open.character or O.open.bags
  if assigning or window and playing() and (m or not held_set()) then return end
  if game.actions.active or window or ui.layout_mode() then pad_window() end
end)
