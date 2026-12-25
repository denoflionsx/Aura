-- The kit every menu window is built from, so that they all look and work alike:
--   O.sheet / O.sheet_end   a window of one size (it never grows or jumps while it's used), in the
--                           middle of the picture until the player moves it; "game" ones stand in for
--                           a menu of the game's: the HUD's frames step aside for them
--   O.footer                its bottom line: buttons left and right, or the question O.ask asks there
--   O.tabs, O.row, O.list   tabs (L1/R1 turn them), a full-width row (icon, name, note), a scrolling
--                           list of rows that keeps its place with a pad or the keys
--   O.pane, O.stepper       the details beside a list, a count (- a slider + Max)
--   O.stock, O.deal         Kite's items (or a shop's, the storage's) to pick from, and what to do with
--                           the one picked, in one place under its details
-- A click on a row picks it; what it does is a button. What can't be undone is asked in the footer.
-- API: begin_window (menu, no_scroll, focus), begin_list, begin_group (width), begin_child (flattened,
-- overflow, reset), category_step, default_focus, focus_next, is_item_focused, input.navigate,
-- on("hotkey") "nav_cancel", input.last_device, menu.current (closing), menu.back, menu.close.

local frame = 0
local game_sheet = -9 -- the last frame a game menu's sheet was up
local live_sheet = -9 -- ... one of this mod's own, over the running game
local seen = {}       -- sheet -> the last frame it was up
local current = nil   -- the sheet being drawn
local to_list = false -- the keys go to the next list drawn (a sheet opens, a question is answered)
local question = nil  -- { sheet, text, yes, act }
local closers = {}    -- sheet -> what Cancel does with it (the windows that stand in for no menu)

on("frame", function()
  frame = frame + 1
  if question and (seen[question.sheet] or 0) < frame - 2 then question = nil end
  for title in pairs(closers) do
    if seen[title] < frame - 2 then closers[title] = nil end
  end
end)

-- A window stands in for one of the game's menus now: the frames under it aren't drawn.
function O.covered() return frame - game_sheet <= 1 end

-- The frames and the tracker step aside for it, and for one of this mod's own out of battle.
function O.hud_aside()
  return O.covered() or frame - live_sheet <= 1 and not (game.battle and game.battle.active)
end

-- The keys or a pad are on the last item (the mouse has its hover).
function O.focused() return input.last_device() ~= "mouse" and ui.is_item_focused() end
function O.keys() return input.last_device() ~= "mouse" end

-- Someone is speaking, or a notice waits for OK: that comes before the menu under it. A greeting that
-- stays up beside a menu's choices ("What can I do for you?") waits for nothing: both show.
local talk_frame, talk
function O.talking()
  if talk_frame == frame then return talk end
  local d = game.dialog
  talk_frame, talk = frame, false
  if d then
    talk = d.waiting or d.kind == "choice" or d.kind == "narration" or false
    if not talk and d.speaker_key then
      local o = menu.options()
      talk = not (o and o.items and #o.items > 0)
    end
  end
  return talk
end

-- The menu whose own window the player asked for ("Game's menu"), until it closes.
O.original = nil
on("frame", function()
  local m = menu.current()
  if O.original and not (m and m.id == O.original) then O.original = nil end
end)

-- Whether this mod's window for the game's menu id shows now.
function O.menu_ok(id)
  local m = menu.current()
  return m and m.id == id and not m.closing and O.original ~= id and not O.talking() and O.in_world() or false
end

-- Does it, and says why when it can't.
function O.act(what, ...)
  local ok, why = menu.act(...)
  if not ok then O.toast(what .. ": " .. (why or "not now"), O.C.bad) end
  return ok
end

function O.step(what, ok, why)
  if not ok then O.toast(what .. ": " .. (why or "not now"), O.C.bad) end
  return ok
end

-- The text, shortened to fit w pixels.
function O.fit(text, w, size)
  local k = (size or 13) * O.s / ui.font_size()
  if ui.text_size(text) * k <= w then return text end
  local lo, hi = 0, utf8.len(text) or 0
  while lo < hi do
    local mid = (lo + hi + 1) // 2
    if ui.text_size(text:sub(1, utf8.offset(text, mid + 1) - 1) .. "...") * k <= w then lo = mid else hi = mid - 1 end
  end
  return text:sub(1, utf8.offset(text, lo + 1) - 1) .. "..."
end

-- ---------------------------------------------------------------- the window

-- w, h: its size at scale 1 (made smaller where the picture is too small for it). o.live: a window of
-- this mod's own, over the running game, with o.close to close it. o.top: at the top of the picture,
-- the dialog box under it left free (68_tutorial.lua).
function O.sheet(name, w, h, o)
  o = o or {}
  local title = o.id and (name .. "###" .. o.id) or (name .. "##menu")
  local sc = game.screen
  local s = math.max(ui.scale(), math.min(sc.w / 1600, sc.h / 900)) * settings.scale * ui.layout_scale(title)
  local bottom = sc.y + sc.h - 32
  if O.bar_top and O.bar_top > sc.y + sc.h * 0.75 then bottom = math.min(bottom, O.bar_top - 6) end
  local height = o.top and math.max(sc.h * 0.4, O.dialog_top() - sc.y - 16) or bottom - sc.y - 4
  s = math.min(s, (sc.w - 16) / w, height / h)
  local appearing = (seen[title] or -9) < frame - 1
  seen[title], current = frame, title
  if o.live then
    live_sheet = frame
    closers[title] = o.close
    if input.last_device() == "pad" then input.navigate() end -- (the pad works it; Cancel closes it)
  else
    game_sheet = frame
    if question and question.sheet == title then input.navigate() end -- (Cancel answers No)
  end
  local x, y = O.at(0.5, 0.46)
  local top = math.max(sc.y + 4, math.min(y - h * s / 2, bottom - h * s))
  ui.set_next_window_pos(x - w * s / 2, o.top and sc.y + 8 or top, "always")
  ui.set_next_window_size(w * s, h * s, "always")
  ui.set_next_window_bg_alpha(0.97)
  local focus = appearing and (not o.live or input.last_device() == "pad")
  if appearing then to_list = focus and O.keys() end
  return O.begin(title, { no_collapse = true, no_resize = true, no_scroll = true, no_saved = true, menu = true, focus = focus }, 14, 10, s)
end

function O.sheet_end()
  current, to_list = nil, false
  O.finish()
end

-- What's left of the sheet above its footer: width, height.
local FOOTER = 42
function O.room()
  local w, h = ui.content_region_avail()
  return w, h - FOOTER * O.s
end

-- Asks in the footer of the sheet being drawn; act runs in the click on yes (or the other yes: all
-- of them rather than one).
function O.ask(text, yes, act, yes2, act2)
  question = { sheet = current, text = text, yes = { { yes, act }, yes2 and { yes2, act2 } }, fresh = true }
end
function O.unask() question = nil end

local answered = false
-- The keys go back to the row the next list was on (a page over it has closed).
function O.back_to_list() answered = true end

on("hotkey", function(id)
  if id ~= "nav_cancel" then return end
  if O.assign_cancel() then return end -- (picking a slot: back to the page it came from)
  if question then question, answered = nil, true return end
  for title, close in pairs(closers) do
    if seen[title] >= frame - 1 then close() return end
  end
end)

local function label_width(label) return math.max(78 * O.s, ui.text_size(label) * 13 * O.s / ui.font_size() + 26 * O.s) end

local to_primary = false
-- The keys go to the footer's main button (what a list's OK leads to).
function O.focus_footer() to_primary = true end

-- left, right: { { label, act [, tooltip, primary] }, ... }.
function O.footer(left, right)
  local s = O.s
  local ww, wh = ui.window_size()
  ui.set_cursor_pos(10 * s, wh - (FOOTER - 4) * s)
  ui.separator()
  local _, y = ui.cursor_pos()
  y = y + 2 * s
  local h = 26 * s
  local q = question and question.sheet == current and question
  if q then
    right = {}
    for _, a in ipairs(q.yes) do right[#right + 1] = { a[1], function() question, answered = nil, true; a[2]() end, nil, true } end
    right[#right + 1] = { "No", function() question, answered = nil, true end }
    left = {}
  end
  local width = -6 * s
  for _, b in ipairs(right or {}) do width = width + label_width(b[1]) + 6 * s end
  local x = 10 * s
  for i, b in ipairs(left or {}) do
    ui.set_cursor_pos(x, y)
    if O.button("##left" .. i, b[1], label_width(b[1]), h) then b[2]() end
    if b[3] and ui.is_item_hovered() then ui.tooltip(b[3]) end
    x = x + label_width(b[1]) + 6 * s
  end
  if q then
    local wx, wy = ui.window_pos()
    O.text(ui.draw_list(), wx + x + 2 * s, wy + y + 5 * s, O.C.gold, O.fit(q.text, ww - width - 34 * s, 14), 14)
  end
  x = ww - 10 * s - width
  for i, b in ipairs(right or {}) do
    ui.set_cursor_pos(x, y)
    if to_primary and b[4] and not q then ui.focus_next(); to_primary = false end
    if O.button((q and "##answer" or "##right") .. i, b[1], label_width(b[1]), h, b[4]) then b[2]() end
    if q and q.fresh and i == #right then ui.default_focus(true); q.fresh = nil end -- (No, for the keys)
    if b[3] and ui.is_item_hovered() then ui.tooltip(b[3]) end
    x = x + label_width(b[1]) + 6 * s
  end
end

-- A game menu's footer: the game's own menu instead, back a page, and out.
function O.menu_footer(id, extra)
  local right = { { "Back", function() O.step("Back", menu.back()) end }, { "Close", function() menu.close() end } }
  if extra then table.insert(right, 1, extra) end
  local left = settings.replace_menus and { { "Game's menu", function() O.original = id end, "The game's own menu, this once" } } or {}
  O.footer(left, right)
end

-- ---------------------------------------------------------------- tabs, rows, lists

-- names, the one in front; returns the one the player wants in front (its own row, w wide). L1/R1
-- turn a window's first row of tabs only; the ones under it are a D-pad's.
local turned = -1
function O.tabs(id, names, at, w)
  local s = O.s
  local gap = 4 * s
  w = w or ui.content_region_avail()
  local step = turned ~= frame and ui.category_step() or 0
  turned = frame
  if step ~= 0 then to_list = true end -- (the keys go to the new page's list, where it has one)
  local want = step ~= 0 and (at - 1 + step) % #names + 1 or at
  local each = (w - gap * (#names - 1)) / #names
  for i, name in ipairs(names) do
    if i > 1 then ui.same_line(0, gap) end
    if O.button("##" .. id .. i, O.fit(name, each - 8 * s), each, 26 * s, want == i) then want = i end
    if step ~= 0 and want == i then ui.default_focus(true) end
  end
  return want
end

O.ROW = 30 -- a row and the gap under it

-- A row w wide. r: icon (the atlas's), draw_icon(dl, x0, y0, x1, y1), label, sub (a small line under
-- the label), note, note_color, color, selected, dim, h. Returns clicked, over (mouse or keys).
function O.row(id, w, r)
  local s = O.s
  local h = r.h or (O.ROW - 2) * s
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button(id, w, h)
  local over = ui.is_item_hovered() or O.focused()
  local dl = ui.draw_list()
  if r.selected then
    dl:rect_filled(x, y, x + w, y + h, O.alpha(settings.accent, 0.16))
    dl:rect_filled(x, y, x + 2 * s, y + h, settings.accent)
  elseif over then
    dl:rect_filled(x, y, x + w, y + h, 0x16ffffff)
  end
  local tx, right = x + 8 * s, x + w - 8 * s
  if r.icon or r.draw_icon then
    local is = math.min(h - 6 * s, 34 * s)
    local iy = y + (h - is) / 2
    if r.draw_icon then r.draw_icon(dl, tx, iy, tx + is, iy + is) else O.icon(dl, r.icon, tx, iy, tx + is, iy + is, r.dim and 0xff808080 or nil) end
    tx = tx + is + 8 * s
  end
  if r.note and r.note ~= "" then
    O.text(dl, right, y + h / 2 - 8 * s, r.note_color or O.C.dim, r.note, 13, "right")
    right = right - ui.text_size(r.note) * 13 * s / ui.font_size() - 10 * s
  end
  local label = O.fit(r.label, math.max(20 * s, right - tx), 14)
  O.text(dl, tx, r.sub and y + 4 * s or y + h / 2 - 8 * s, r.dim and O.C.dim or r.color or O.C.text, label, 14)
  if r.sub then O.text(dl, tx, y + h - 17 * s, O.C.dim, r.sub, 11) end
  if clicked then question = nil end -- (another choice: the one asked about is off)
  return clicked, over and label ~= r.label
end

local goal = {} -- list -> { row = where it starts next, left = frames for the keys to get there }
local row_of = {} -- list -> the row the keys were on last

-- The next frame's list starts at its top again, or the keys go to its row at.
function O.list_top(id, at) goal[id] = { row = at or 1, left = 6 } end

-- draw(item, i, w) draws a row and says whether it's picked. A list keeps its height with few rows or
-- none (then empty says why). Returns the item picked this frame, and whether the keys or a pad did.
function O.list(id, items, w, h, draw, empty, stride)
  local s = O.s
  stride = math.floor((stride or O.ROW) * s)
  local rows = math.max(1, h // stride)
  local x, y = ui.cursor_screen_pos()
  ui.draw_list():rect_filled(x, y, x + w, y + rows * stride, 0x50000000)
  if to_list or answered then
    if O.keys() and #items > 0 and not goal[id] then O.list_top(id, answered and row_of[id] or 1) end
    to_list, answered = false, false
  end
  local to = goal[id]
  local keys = O.keys() and #items > 0
  ui.begin_group(w)
  local first, last, focus = ui.begin_list("##" .. id, w, rows, #items, stride, to and (keys and math.min(to.row, #items) or 0) or nil)
  local inner = ui.content_region_avail()
  local picked, by_keys
  for i = first, last do
    ui.set_cursor_pos(0, (i - 1) * stride)
    ui.push_id(i)
    if i == focus then ui.focus_next() end
    if draw(items[i], i, inner) then picked, by_keys = items[i], O.keys() end
    if O.focused() then
      row_of[id] = i
      if i == focus and to then to.left = 0 end
    end
    if not picked and O.focused() then picked = items[i] end -- (moving there shows it)
    ui.pop_id()
  end
  -- (a key still held on the button that led here can keep the focus a frame or two)
  if to then
    to.left = to.left - 1
    if not keys or to.left <= 0 then goal[id] = nil end
  end
  if #items == 0 and empty then
    ui.set_cursor_pos(8 * s, 6 * s)
    ui.push_text_wrap(w - 8 * s)
    ui.text_colored(O.C.dim, empty)
    ui.pop_text_wrap()
  end
  ui.end_child()
  ui.end_group()
  return picked, by_keys
end

-- The details beside a list: a scrolling region at the cursor, its text wrapped. key: what it shows
-- (it starts at its top again when that changes).
local shown = {}
function O.pane(id, w, h, key)
  ui.begin_group(w)
  local open, more = ui.begin_child("##" .. id, w, h, false, true, shown[id] ~= key)
  shown[id] = key
  ui.push_text_wrap(ui.content_region_avail())
  return more
end

function O.pane_end()
  ui.pop_text_wrap()
  ui.end_child()
  ui.end_group()
end

-- A count from 1 to max: - and + (one at a time), the slider between them, Max.
function O.stepper(id, n, max, w)
  local s = O.s
  max = math.max(1, max)
  n = math.max(1, math.min(max, n))
  local h = 24 * s
  if O.button("##less" .. id, "-", h, h) then n = math.max(1, n - 1) end
  ui.same_line(0, 4 * s)
  ui.set_next_item_width(w - 2 * h - 46 * s - 12 * s)
  local _
  _, n = ui.slider_int("##n" .. id, n, 1, math.max(2, max))
  n = math.min(n, max)
  ui.same_line(0, 4 * s)
  if O.button("##more" .. id, "+", h, h) then n = math.min(max, n + 1) end
  ui.same_line(0, 4 * s)
  if O.button("##max" .. id, "Max", 46 * s, h) then n = max end
  return n
end

-- ---------------------------------------------------------------- items to pick from

function O.key(it) return it.category .. ":" .. it.id end
function O.same(a, b) return a and b and a.category == b.category and a.id == b.id end

function O.owned(list, it)
  for _, e in ipairs(list or {}) do if O.same(e, it) then return e.count or 0 end end
  return 0
end

O.SORTS = { "Category", "Name", "Count", "Value", "Newest" }
local GROUPS = {
  { "All", function() return true end },
  { "Recovery", function(c) return c == 10 end },
  { "Scrolls", function(c) return c == 11 or c == 12 end },
  { "Gear", function(c) return c <= 9 end },
  { "Other", function(c) return c >= 13 end },
}
local GROUP_NAMES = {}
for i, g in ipairs(GROUPS) do GROUP_NAMES[i] = g[1] end

-- The items a search finds, in the bags' order (settings.bag_sort), as a new list.
function O.sorted(items, search)
  local q, by, list = (search or ""):lower(), settings.bag_sort, {}
  for _, it in ipairs(items) do
    if q == "" or it.name:lower():find(q, 1, true) then list[#list + 1] = it end
  end
  local function value(it) return (O.item_info(it.category, it.id) or {}).sell_price or 0 end
  table.sort(list, function(a, b)
    local x, y
    if by == 2 then x, y = b.name, a.name
    elseif by == 3 then x, y = a.count or 0, b.count or 0
    elseif by == 4 then x, y = value(a), value(b)
    elseif by == 5 then x, y = a.acquired or 0, b.acquired or 0 end
    if x ~= y then return x > y end
    if a.category ~= b.category then return a.category < b.category end
    return a.id < b.id
  end)
  return list
end

-- A list of items under its groups' tabs; st ({}, the caller's) keeps the group and the one picked.
-- o: note(it) -> its note, colour, dim; right(it): a right click; keep: the items' own order; plain:
-- no tabs; drag(it); empty. Returns the item picked (the first when the player hasn't), by_keys, and
-- whether it was picked just now.
function O.stock(id, st, items, w, h, o)
  o = o or {}
  local s = O.s
  local list = items
  if not o.plain then
    local group = O.tabs("group" .. id, GROUP_NAMES, st.group or 1, w)
    if group ~= (st.group or 1) then st.group = group; st.key = nil; O.unask(); O.list_top(id) end
    h = h - 30 * s
    list = {}
    for _, it in ipairs(o.keep and items or O.sorted(items)) do
      if GROUPS[st.group or 1][2](it.category) then list[#list + 1] = it end
    end
  end
  local at
  for _, it in ipairs(list) do if O.key(it) == st.key then at = it end end
  at = at or list[1]
  local picked, by_keys = O.list(id, list, w, h, function(it, _, inner)
    local note, color, dim = nil, nil, nil
    if o.note then note, color, dim = o.note(it) else note = "x" .. (it.count or 1) end
    local clicked, cut = O.row("##row", inner, { icon = O.item_icon(it), label = it.name or "?", note = note, note_color = color, dim = dim, selected = at and O.same(at, it) })
    if cut then ui.tooltip(it.name) end
    if o.drag then o.drag(it) end
    if o.right and ui.is_item_clicked(1) then o.right(it) end
    return clicked
  end, o.empty or "Nothing here.")
  if picked and not O.same(picked, at) then st.n = 1; O.unask() end
  at = picked or at
  st.key = at and O.key(at)
  return at, by_keys, picked ~= nil
end

-- The item picked: what the game says of it, and at the bottom how many and the button. d: verb, max,
-- why (why it can't be done: no button), unit (GP each), fixed (all of it: no count), body (more
-- lines), act(it, n). focus: put the keys on the button.
function O.deal(id, st, it, w, h, d, focus)
  local s = O.s
  local foot = d.why and 30 * s or (d.fixed and 34 or d.unit and 84 or 62) * s
  local x, y = ui.cursor_pos()
  O.pane("deal" .. id, w, h - foot, it and O.key(it))
  if it then O.item_body(it.category, it.id, d.count) end
  if it and d.body then d.body(it, st.n or 1) end
  O.pane_end()
  if not it then return end
  ui.set_cursor_pos(x, y + h - foot + 4 * s)
  ui.begin_group(w)
  if d.why then
    ui.text_colored(O.C.bad, O.fit(d.why, w, 14))
  else
    local n = d.fixed and (it.count or 1) or math.max(1, math.min(d.max, st.n or 1))
    if not d.fixed then n = O.stepper(id, n, d.max, w) end
    st.n = n
    if d.unit then
      ui.text_colored(O.C.dim, "Total")
      ui.same_line(0, 8 * s)
      ui.text_colored(O.C.gold, O.short(d.unit * n) .. " GP")
    end
    if focus then ui.focus_next() end
    if O.button("##do" .. id, d.verb .. (n > 1 and not d.fixed and ("  x" .. n) or ""), w, 28 * s, true) then d.act(it, n) end
  end
  ui.end_group()
end
