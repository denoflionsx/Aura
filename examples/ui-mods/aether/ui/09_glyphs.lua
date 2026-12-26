-- Button icons. Wherever Aether names a button (the tutorial's
-- steps, Orca's "press the ? button", hints), it draws the button as the
-- player knows it: PlayStation, Xbox or Nintendo pad faces, or the keyboard
-- key the controls give it. Picked in the first-run setup and on the
-- Appearance page (settings.global.glyphs).
--
-- Drawn with the draw list (no image files), so they scale with the text.
-- Buttons are the game's pad names (cross, circle, ..., l1, r2, start, up)
-- or its actions (personal, ok, action, ...: the pad button the player gave
-- that action, from input.button).

-- Server tokens ("{delta}") in glyph_text draw the gate's server symbol.
SUI.SERVERS = { delta = "Delta", theta = "Theta", lambda = "Lambda", sigma = "Sigma", omega = "Omega" }
SUI.GLYPH_STYLES = { "PlayStation", "Xbox", "Nintendo", "Keyboard", "Auto (what you're playing with)" }

-- The style in use: the chosen one, or with Auto, the last device used
-- (input.last_device: the keyboard or mouse gives keys, a pad its family's).
local FAMILY = { xbox = 2, playstation = 1, nintendo = 3 }
function SUI.glyph_style()
  local s = settings.global.glyphs or 1
  if s ~= 5 then return s end
  if not (input and input.last_device) then return 1 end
  local ok, dev, family = pcall(input.last_device)
  if not ok or dev == nil then return 1 end
  if dev == "keyboard" or dev == "mouse" then return 4 end
  return FAMILY[family] or 1
end
SUI.DEFAULTS.global.glyphs = SUI.DEFAULTS.global.glyphs or 1
if settings.global.glyphs == nil then settings.global.glyphs = 1 end

local PAD = {
  cross = true, circle = true, square = true, triangle = true, l1 = true, r1 = true, l2 = true, r2 = true,
  l3 = true, r3 = true, start = true, select = true, up = true, down = true, left = true, right = true,
}

-- Each layout's name for the PS2 pad's buttons, by position (the bottom face
-- button is Cross, Xbox A, Nintendo B).
local NAMES = {
  [2] = { cross = "A", circle = "B", square = "X", triangle = "Y", l1 = "LB", r1 = "RB", l2 = "LT", r2 = "RT",
          l3 = "LS", r3 = "RS", start = "Menu", select = "View" },
  [3] = { cross = "B", circle = "A", square = "Y", triangle = "X", l1 = "L", r1 = "R", l2 = "ZL", r2 = "ZR",
          l3 = "LS", r3 = "RS", start = "+", select = "-" },
  [1] = { l1 = "L1", r1 = "R1", l2 = "L2", r2 = "R2", l3 = "L3", r3 = "R3", start = "START", select = "SELECT" },
}
local XBOX_COL = { A = 0xff5cb832, B = 0xffd8393a, X = 0xff2f7fd8, Y = 0xffe8b81c }
local PS_COL = { cross = 0xff7fa8e8, circle = 0xffe86a6a, square = 0xffd88ad0, triangle = 0xff3fc8a8 }

-- The pad button for a name: itself, or the button an action is on.
function SUI.pad_button(name)
  name = tostring(name or "")
  if PAD[name] then return name end
  local b = input and input.button and input.button(name)
  if b and PAD[b] then return b end
  return nil
end

-- The keyboard keys a pad button is on. The runtime doesn't report the
-- controls, so Aether keeps its own copy: the recomp's default keys
-- (imoq_input.ini [bindings]), changed on the Appearance page ("Set" takes
-- the key pressed). A runtime that does report them (input.bindings) wins.
SUI.DEFAULT_PAD_KEYS = {
  cross = "F", circle = "X", square = "C", triangle = "", l1 = "Q", r1 = "E", l2 = "PageUp", r2 = "PageDown",
  l3 = "", r3 = "", start = "Return", select = "Backspace", up = "Up", down = "Down", left = "Left", right = "Right",
}
SUI.PAD_ORDER = { "cross", "circle", "square", "triangle", "l1", "r1", "l2", "r2", "l3", "r3", "start", "select",
                  "up", "down", "left", "right" }
SUI.DEFAULTS.pad_keys = SUI.copy(SUI.DEFAULT_PAD_KEYS)
SUI.fill(settings, { pad_keys = SUI.DEFAULTS.pad_keys })
function SUI.keys_for(button)
  if input and input.bindings then
    local ok, b = pcall(input.bindings, button)
    local keys = ok and type(b) == "table" and (b.keys or b) or nil
    if type(keys) == "table" and #keys > 0 then return keys end
    -- (only on the mouse: its button, drawn as the mouse)
    local mouse = ok and type(b) == "table" and b.mouse
    if type(mouse) == "table" and mouse[1] then return { "{mouse_" .. tostring(mouse[1]) .. "}" } end
    -- (the controls answered: no key on it, so none of Aether's guesses)
    if ok and type(b) == "table" then return nil end
  end
  local k = settings.pad_keys and settings.pad_keys[button]
  if k and k ~= "" then
    local keys = {}
    for one in tostring(k):gmatch("[^,]+") do keys[#keys + 1] = one:match("^%s*(.-)%s*$") end
    return keys
  end
  return nil
end

local function keycap(dl, x, y, h, text)
  local tw = ui.text_size(text)
  local w = math.max(h, tw + h * 0.6)
  local r = h * 0.18
  dl:rect_filled(x, y + h * 0.08, x + w, y + h, SUI.c(0xff1c1e24), r)
  dl:rect_filled(x, y, x + w, y + h * 0.88, SUI.c(0xff4a4f5c), r)
  dl:rect(x, y, x + w, y + h * 0.88, SUI.c(0xff8a90a0), r, 1)
  local _, th = ui.text_size(text)
  dl:text(x + (w - tw) / 2, y + (h * 0.88 - th) / 2, SUI.c(0xffffffff), text)
  return w
end

local function pill(dl, x, y, h, text, tall)
  -- (smaller text where the icon is smaller than the line)
  local tw, th = ui.text_size(text)
  local k = math.min(1, (h - 1) / math.max(1, th))
  tw, th = tw * k, th * k
  local w = math.max(h * 1.3, tw + h * 0.7)
  if not dl then return w end   -- (only measured)
  local top = tall and y or y + h * 0.15
  local bot = tall and y + h or y + h * 0.85
  dl:rect_filled(x, top, x + w, bot, SUI.c(0xff2a2d36), tall and h * 0.3 or (bot - top) / 2)
  dl:rect(x, top, x + w, bot, SUI.c(0xffa0a6b4), tall and h * 0.3 or (bot - top) / 2, 1)
  dl:text(x + (w - tw) / 2, top + (bot - top - th) / 2, SUI.c(0xffffffff), text, ui.font_size() * k)
  return w
end

local function dpad(dl, x, y, h, which, base)
  local c, a = SUI.c(base or 0xff3a3e48), SUI.c(0xffffffff)
  local t = h / 3
  local cx, cy = x + h / 2, y + h / 2
  dl:rect_filled(cx - t / 2, y, cx + t / 2, y + h, c, 2)
  dl:rect_filled(x, cy - t / 2, x + h, cy + t / 2, c, 2)
  local arm = { up = { cx - t / 2, y, cx + t / 2, y + t }, down = { cx - t / 2, y + h - t, cx + t / 2, y + h },
                left = { x, cy - t / 2, x + t, cy + t / 2 }, right = { x + h - t, cy - t / 2, x + h, cy + t / 2 } }
  local r = arm[which]
  if r then dl:rect_filled(r[1], r[2], r[3], r[4], a, 2) end
  return h
end

local function face(dl, x, y, h, button, style)
  local cx, cy, r = x + h / 2, y + h / 2, h / 2 - 1
  if style == 1 then
    dl:circle_filled(cx, cy, r, SUI.c(0xff23252c), 24)
    dl:circle(cx, cy, r, SUI.c(0xff6a7080), 1, 24)
    local col, s, th = SUI.c(PS_COL[button]), r * 0.5, math.max(1.5, h / 10)
    if button == "cross" then
      dl:line(cx - s, cy - s, cx + s, cy + s, col, th); dl:line(cx - s, cy + s, cx + s, cy - s, col, th)
    elseif button == "circle" then
      dl:circle(cx, cy, s, col, th, 20)
    elseif button == "square" then
      dl:rect(cx - s * 0.85, cy - s * 0.85, cx + s * 0.85, cy + s * 0.85, col, 0, th)
    else
      dl:poly({ cx, cy - s, cx + s, cy + s * 0.75, cx - s, cy + s * 0.75 }, col, true, th)
    end
  else
    local letter = NAMES[style][button]
    local bg = style == 2 and XBOX_COL[letter] or 0xff2a2d36
    dl:circle_filled(cx, cy, r, SUI.c(bg), 24)
    if style == 3 then dl:circle(cx, cy, r, SUI.c(0xffa0a6b4), 1, 24) end
    local size, tw, th = SUI.fit_text(letter, h, h - 1)
    dl:text(cx - tw / 2, cy - th / 2, SUI.c(0xffffffff), letter, size)
  end
  return h
end

-- A mouse, its button lit: "mouse_left", "mouse_right", "mouse_middle",
-- "wheel" (both ways), "wheel_up", "wheel_down".
local MOUSE = { mouse_left = true, mouse_right = true, mouse_middle = true, wheel = true, wheel_up = true, wheel_down = true }
local function mouse(dl, x, y, h, which)
  local w = h * 0.72
  local body, line, lit = SUI.c(0xff2a2d36), SUI.c(0xffa0a6b4), SUI.c(settings.global.target_color)
  local r = w / 2
  dl:rect_filled(x, y, x + w, y + h, body, r)
  local mid, split = x + w / 2, y + h * 0.42
  if which == "mouse_left" then dl:rect_filled(x, y, mid, split, lit, r) end
  if which == "mouse_right" then dl:rect_filled(mid, y, x + w, split, lit, r) end
  dl:rect(x, y, x + w, y + h, line, r, 1)
  dl:line(x + 1, split, x + w - 1, split, line, 1)
  dl:line(mid, y + 1, mid, split, line, 1)
  local wy1, wy2 = y + h * 0.12, y + h * 0.34
  local wheel_lit = which == "mouse_middle" or which:sub(1, 5) == "wheel"
  dl:rect_filled(mid - w * 0.09, wy1, mid + w * 0.09, wy2, wheel_lit and lit or line, w * 0.09)
  if which:sub(1, 5) == "wheel" then
    -- (arrows beside it: up, down or both)
    local ax, s = x + w + h * 0.12, h * 0.16
    if which ~= "wheel_down" then dl:triangle_filled(ax, y + h * 0.3, ax + s * 2, y + h * 0.3, ax + s, y + h * 0.3 - s * 1.4, lit) end
    if which ~= "wheel_up" then dl:triangle_filled(ax, y + h * 0.5, ax + s * 2, y + h * 0.5, ax + s, y + h * 0.5 + s * 1.4, lit) end
    return w + h * 0.12 + s * 2
  end
  return w
end

-- A pad button's icon at x, y, h tall, in one of the pads' styles (1-3).
-- Returns its width. (dl nil: only measured)
local function pad_icon(dl, x, y, h, button, style, base)
  if button == "cross" or button == "circle" or button == "square" or button == "triangle" then
    return dl and face(dl, x, y, h, button, style) or h
  elseif button == "up" or button == "down" or button == "left" or button == "right" then
    return dl and dpad(dl, x, y, h, button, base) or h
  end
  return pill(dl, x, y, h, NAMES[style][button] or button:upper(), button == "l2" or button == "r2")
end

-- The same in the chosen style, always as a pad's: what's only on a
-- controller (the crossbar) isn't shown as keyboard keys.
function SUI.pad_glyph(dl, x, y, h, button)
  local style = SUI.glyph_style()
  if style == 4 then
    local _, family = input.last_device()
    style = FAMILY[family] or 1
  end
  return pad_icon(dl, x, y, h, button, style, 0xff747c8c)   -- (a lighter D-pad: it's small, on dark slots)
end

-- Draws the icon for a button at the cursor, sized to the text line, and
-- takes its space (like a word). Returns true when it drew one.
function SUI.glyph(name, size)
  -- (the game's "can't equip" mark: a red circle with a slash)
  if name == "no_entry" then
    local h = size or (ui.font_size() + 4)
    local x, y = ui.cursor_screen_pos()
    local dl = ui.draw_list("window")
    local cx, cy, r = x + h / 2, y + h / 2, h / 2 - 2
    local col, th = SUI.c(0xffff4a4a), math.max(1.5, h / 9)   -- (0xAARRGGBB)
    dl:circle(cx, cy, r, col, th, 24)
    local d = r * 0.7071
    dl:line(cx - d, cy - d, cx + d, cy + d, col, th)
    ui.dummy(h, h)
    return true
  end
  -- ("key_Ctrl+P": that key as a key cap, as Aether's hotkeys)
  local key = type(name) == "string" and name:match("^key_(.+)$")
  if key then
    local h = size or (ui.font_size() + 4)
    local x, y = ui.cursor_screen_pos()
    ui.dummy(keycap(ui.draw_list("window"), x, y, h, key), h)
    return true
  end
  if MOUSE[name] then
    local h = size or (ui.font_size() + 4)
    local x, y = ui.cursor_screen_pos()
    ui.dummy(mouse(ui.draw_list("window"), x, y, h, name), h)
    return true
  end
  local style = SUI.glyph_style()
  local button = SUI.pad_button(name)
  local h = size or (ui.font_size() + 4)
  local x, y = ui.cursor_screen_pos()
  local dl = ui.draw_list("window")
  local w
  if style == 4 then
    local keys = button and SUI.keys_for(button)
    if keys then
      w = 0
      for i, k in ipairs(keys) do
        if i > 1 then w = w + h * 0.25 end
        local mb = tostring(k):match("^{(mouse_%w+)}$")
        if mb and MOUSE[mb] then w = w + mouse(dl, x + w, y, h, mb)
        elseif mb then w = w + keycap(dl, x + w, y, h, mb == "mouse_x1" and "Mouse 4" or "Mouse 5")
        else w = w + keycap(dl, x + w, y, h, tostring(k)) end
      end
    end
    style = 1   -- (no key known: the pad's own)
  end
  if not w then
    if not button then
      w = keycap(dl, x, y, h, tostring(name or "?"))
    else
      w = pad_icon(dl, x, y, h, button, style)
    end
  end
  ui.dummy(w, h)
  return true
end

-- The button's name in words, in the chosen layout ("Cross", "A", "ZR", "F").
function SUI.glyph_name(name)
  local style = SUI.glyph_style()
  local button = SUI.pad_button(name)
  if not button then return tostring(name) end
  if style == 4 then
    local keys = SUI.keys_for(button)
    if keys then
      local names = {}
      for i, k in ipairs(keys) do
        local mb = tostring(k):match("^{mouse_(%w+)}$")
        names[i] = mb and (mb:gsub("^%l", string.upper) .. " click") or k
      end
      return table.concat(names, " / ")
    end
    style = 1
  end
  if style == 1 then
    local ps = { cross = "Cross", circle = "Circle", square = "Square", triangle = "Triangle" }
    return ps[button] or NAMES[1][button] or button
  end
  return NAMES[style][button] or button
end

-- A line of text with buttons in it: "{cross}" or "{personal}" draws that
-- button's icon in place. Lines are drawn as given (no wrapping).
function SUI.glyph_text(text, color)
  -- (no wrapping inside the line: a wrap width set around it would break
  -- the words after an icon a letter at a time; the game's lines are short)
  ui.push_text_wrap(-1)
  SUI._glyph_line(text, color)
  ui.pop_text_wrap()
end
function SUI._glyph_line(text, color)
  local s = tostring(text or "")
  local sp = 3 * ui.scale()
  local first = true
  local function part(fn)
    if not first then ui.same_line(0, sp) end
    first = false
    fn()
  end
  local pos = 1
  while true do
    local a, b, tok = s:find("{([^{}]+)}", pos)
    if not a then break end
    local before = s:sub(pos, a - 1)
    if before ~= "" then part(function() if color then ui.text_colored(color, before) else ui.text(before) end end) end
    local server = SUI.SERVERS[tok]
    if server then
      part(function() SUI.server_mark(server) end)
    else
      part(function() SUI.glyph(tok) end)
    end
    pos = b + 1
  end
  local rest = s:sub(pos)
  if rest ~= "" or first then part(function() if color then ui.text_colored(color, rest) else ui.text(rest) end end) end
end

-- The game's words with its button marks as tokens. The game's text has
-- its pad symbols as Unicode (x U+00D7, a circle U+25CB, a square U+25A1, a
-- triangle U+25B3; the font may not draw them): before "button" they're
-- that button. "L1 button" and the like too. Where the runtime has none
-- (an older one's "?"), the tutorial step's button, when Aether knows it.
local SYMBOL = { ["\u{D7}"] = "cross", ["\u{25CB}"] = "circle", ["\u{25A1}"] = "square", ["\u{25B3}"] = "triangle" }
function SUI.mark_buttons(text, button)
  local s = tostring(text or "")
  -- (item text's "Triangle button: view status": Aether's is a right-click)
  s = s:gsub("\u{25B3}%s*[Bb]utton(:%s*view status)", "{mouse_right} Right-click%1")
  for sym, b in pairs(SYMBOL) do
    s = s:gsub(sym .. "(%s*[Bb]utton)", "{" .. b .. "}%1")
  end
  s = s:gsub("%f[%w]([LR][12])(%s+[Bb]utton)", function(n, rest) return "{" .. n:lower() .. "}" .. rest end)
  if button then s = s:gsub("%?(%s+[Bb]utton)", "{" .. button .. "}%1") end
  -- (item text: "? button: view status" too, from an older runtime; its
  -- can't-equip mark comes as "%B%C", or as nothing before ": Twin Blade")
  s = s:gsub("%?%s+[Bb]utton(:%s*view status)", "{mouse_right} Right-click%1")
  s = s:gsub("%%B%%C%s*", "{no_entry}")
  s = s:gsub("^:(%s)", "{no_entry}:%1")
  -- The servers' Greek capitals (request 47) stay as text where the font
  -- has them; drawn as their shapes where it doesn't.
  if SUI.greek_ok() then return s end
  for sym, srv in pairs({ ["\u{394}"] = "delta", ["\u{398}"] = "theta", ["\u{39B}"] = "lambda",
                          ["\u{3A3}"] = "sigma", ["\u{3A9}"] = "omega" }) do
    s = s:gsub(sym, "{" .. srv .. "}")
  end
  return s
end

-- An item's or skill's description, line by line, with its marks drawn
-- (sentences kept apart: "%B%C" and "? button" start their own lines).
function SUI.description(d)
  local t = type(d) == "table" and table.concat(d, "\n") or tostring(d or "")
  t = t:gsub("%s*(%%B%%C)", "\n%1"):gsub("%s+(%?%s+[Bb]utton)", "\n%1")
  for l in t:gmatch("[^\n]+") do
    local m = SUI.mark_buttons(l)
    if m:find("{[^{}]+}") then SUI.glyph_text(m) else ui.text_wrapped(l) end
  end
end

-- A description as plain text (tooltips): the marks in words.
function SUI.description_plain(d)
  local t = type(d) == "table" and table.concat(d, " ") or tostring(d or "")
  return (t:gsub("%%B%%C%s*:?%s*", "Can't equip: "):gsub("%?%s+[Bb]utton(:%s*view status)", "Right-click%1"))
end

-- An item's description as tooltip lines, as the menus word it, without the
-- "view status" line (stats come from a right-click where there are any).
function SUI.item_tip_text(d)
  local ls = type(d) == "table" and d or {}
  if type(d) == "string" then for l in d:gmatch("[^\n]+") do ls[#ls + 1] = l end end
  local out = {}
  for _, l in ipairs(ls) do
    if l and l ~= "" and not tostring(l):lower():find("view status") then out[#out + 1] = SUI.description_plain(l) end
  end
  return table.concat(out, "\n")
end

-- An item's whole tooltip: its name (and count), level and slot, description.
function SUI.item_tooltip(it)
  local info = (game.item_info and it.category and game.item_info(it.category, it.id)) or {}
  local t = { tostring(it.name or info.name or "?") .. (((it.count or 1) > 1) and ("   x" .. it.count) or "") }
  local d = SUI.item_tip_text(info.description)
  if d ~= "" then t[#t + 1] = d end
  ui.tooltip(table.concat(t, "\n"))
end

-- What the mouse camera adds to Orca's camera lessons (the game names only
-- the pad: rotate with the stick or L1/R1, zoom with R1/R2 or the stick,
-- reset with L1/R2): the mouse's way, as a line to show after hers.
function SUI.camera_hint(text)
  local s = tostring(text or ""):lower()
  if s:find("rotate the camera") then return "Or hold {mouse_right} right-click and move the mouse." end
  if s:find("zoom in or out") or s:find("zoom the camera") then return "Or scroll {wheel} the mouse wheel up / down." end
  if s:find("reset the camera") then return "Or click {mouse_middle} the middle mouse button." end
  return nil
end

-- A sample row of every icon (the settings page and the setup).
function SUI.glyph_samples()
  local sp = 4 * ui.scale()
  for i, b in ipairs({ "cross", "circle", "square", "triangle", "l1", "r1", "l2", "r2", "start", "up" }) do
    if i > 1 then ui.same_line(0, sp) end
    SUI.glyph(b)
  end
end

-- The Keyboard style's keys, each pad button's, set by pressing the key.
local capturing
function SUI.pad_keys_section()
  ui.text_disabled("The keys your controls put on each pad button (the game's Controller menu). Several: comma between.")
  if ui.begin_table("padkeys", 3, { row_bg = true, sizing_fixed = true }) then
    for _, b in ipairs(SUI.PAD_ORDER) do
      ui.push_id(b)
      ui.table_next_row()
      ui.table_next_column(); local st = settings.global.glyphs; settings.global.glyphs = 1; SUI.glyph(b); settings.global.glyphs = st
      ui.table_next_column()
      if capturing == b then
        ui.text_colored(settings.global.target_color, "Press a key...")
        local got = input.capture_key()
        if got == false then capturing = nil
        elseif got then capturing = nil; settings.pad_keys[b] = got end
      else
        ui.set_next_item_width(140 * ui.scale())
        local c, v = ui.input_text("##key", settings.pad_keys[b] or "", 64); if c then settings.pad_keys[b] = v end
      end
      ui.table_next_column()
      if ui.small_button("Set") and input and input.capture_key then capturing = b; input.capture_key() end
      ui.same_line()
      if ui.small_button("Default") then settings.pad_keys[b] = SUI.DEFAULT_PAD_KEYS[b] end
      ui.pop_id()
    end
    ui.end_table()
  end
end
