-- The crossbar: the hotbar for a controller, in the hotbar's place while one
-- is played with. A trigger held picks a set of eight slots, the D-pad's four
-- and the face buttons' four: L2, R2, L2 then R2, R2 then L2. A trigger tapped
-- first, then held, picks another four sets: 64 slots in all. L1 and R1 can be
-- held in the triggers' place, or each of the four have a set of its own
-- (settings.crossbar.hold).
--
-- The slots are numbered 101-164 (eight a set) and used, dragged, swapped and
-- cleared as the hotbar's own (25_hotbar.lua, 62_hotbar_build.lua); they're
-- kept with the save too (savedata.crossbar). While something is being placed,
-- pressing a slot's buttons puts it there.
--
-- API: input.bind_pad (the double-tap id: mod level 5), input.pad_held,
-- input.last_device.

local BASE, PER = 100, 8   -- (eight sets of eight)
SUI.CROSS_BASE = BASE

local BUTTONS = { "left", "up", "right", "down", "square", "triangle", "circle", "cross" }
-- By settings.crossbar.hold: what's held for each set, and its label as drawn
-- (">": then).
local HOLD = {
  { sets = { "l2", "r2", "l2+r2", "r2+l2" }, labels = { { "l2" }, { "r2" }, { "l2", ">", "r2" }, { "r2", ">", "l2" } } },
  { sets = { "l1", "r1", "l1+r1", "r1+l1" }, labels = { { "l1" }, { "r1" }, { "l1", ">", "r1" }, { "r1", ">", "l1" } } },
  { sets = { "l2", "r2", "l1", "r1" }, labels = { { "l2" }, { "r2" }, { "l1" }, { "r1" } }, four = true },
}
for _, h in ipairs(HOLD) do
  for g = 1, 4 do h.labels[g + 4] = { h.labels[g][1], table.unpack(h.labels[g]) } end
end
-- (an older Aura knows only the triggers' pair)
SUI.can_hold_bumpers = input.bind_pad ~= nil and input.pad_held ~= nil and (pcall(input.pad_held, "l1+r1"))
local function hold() return HOLD[SUI.can_hold_bumpers and settings.crossbar.hold] or HOLD[1] end
local PLACES = { { 0, 1 }, { 1, 0 }, { 2, 1 }, { 1, 2 } }   -- a diamond's left, up, right, down

-- A chord the crossbar needs for itself (21_controller.lua keeps off these).
local IS_BUTTON = {}
for _, b in ipairs(BUTTONS) do IS_BUTTON[b] = true end
function SUI.crossbar_chord(trigger, button)
  if not IS_BUTTON[button] then return false end
  for _, t in ipairs(hold().sets) do if t == trigger then return true end end
  return false
end

-- Aether's shortcuts beside the crossbar are kept as its triggers have them:
-- with L1 and R1 held in their place, the two pairs change places. (Both ways:
-- it's its own inverse.)
local OTHER = { l1 = "l2", l2 = "l1", r1 = "r2", r2 = "r1", ["l1+r1"] = "l2+r2", ["l2+r2"] = "l1+r1", ["r1+l1"] = "r2+l2", ["r2+l2"] = "r1+l1" }
function SUI.crossbar_swap(b) return hold() == HOLD[2] and OTHER[b] or b end

-- "{l2} or {r2} (or both)", as it's set, for SUI.glyph_text.
function SUI.crossbar_hint()
  local h = hold()
  if h.four then return "{l1}, {r1}, {l2} or {r2}" end
  return ("{%s} or {%s} (or both)"):format(h.sets[1], h.sets[2])
end

SUI.carry_chords(settings.pad)
SUI.fill(settings, { pad = SUI.DEFAULTS.pad })

function SUI.crossbar_can() return input.bind_pad ~= nil and SUI.can_set_slots() end
function SUI.crossbar_on() return settings.crossbar.enabled and SUI.crossbar_can() end

-- The first time, it holds the hotbar's slots, then what else Kite can use.
function SUI.crossbar_fill()
  local list = game.actions and game.actions.list or {}
  if #list == 0 then return nil end
  local t, has = {}, {}
  local function add(e)
    if #t >= 2 * PER or type(e) ~= "table" or not e.kind then return end
    local k = e.kind .. ":" .. tostring(e.category or "") .. ":" .. tostring(e.id)
    if has[k] then return end
    has[k] = true
    t[#t + 1] = { kind = e.kind, id = e.id, category = e.category, name = e.name }
  end
  for i = 1, SUI.HOTBAR_N do add(SUI.saved_slot(i)) end
  for _, a in ipairs(list) do add(a) end
  return t
end

-- The set the triggers held pick (1-8), or nil.
local function held_set()
  local h = hold()
  for k = 1, 4 do
    local g = h.four and k or 5 - k   -- (both before one; four in the order they're bound)
    if input.pad_held(h.sets[g]) then
      return settings.crossbar.double and input.pad_held(h.sets[g], true) and g + 4 or g
    end
  end
end

-- Whether the crossbar stands in for the hotbar now: always, or while a
-- controller is played with (its pointer and the mouse leave it as it was, to
-- drag onto). In layout mode, whichever was up before.
local up = false
function SUI.crossbar_up()
  if not SUI.crossbar_on() then return false end
  if settings.crossbar.show == 2 then return true end
  if not ui.layout_mode() then
    local dev, _, _, _, keys = input.last_device()
    up = (keys or dev) == "pad"
  end
  return up
end

-- The buttons ----------------------------------------------------------------

on("frame", function()
  local f = settings.crossbar
  if not (settings.global.enabled and SUI.crossbar_on()) or ui.layout_mode() or not game.valid then return end
  -- (only while there's something for them to do: the triggers are the game's otherwise)
  if not (game.actions and game.actions.active) and not SUI.building() then return end
  for g, t in ipairs(hold().sets) do
    for n, b in ipairs(BUTTONS) do
      local i = (g - 1) * PER + n
      pcall(input.bind_pad, "cross" .. i, t, b, f.double and "cross" .. (i + 4 * PER) or nil, f.double_ms)
    end
  end
end)

on("hotkey", function(id)
  local i = tonumber(id:match("^cross(%d+)$"))
  if not i then return end
  if SUI.build.picked then SUI.place_picked(BASE + i) else SUI.use_slot(BASE + i) end
end)

-- Targets, for the controller's shortcuts: the next one alive after the target
-- in a list (from `first` on), round again at its end.
function SUI.next_target(list, first)
  if type(list) ~= "table" or not input.target then return end
  local n, at = #list - first + 1, 0
  if n < 1 then return end
  local now = SUI.ckey(game.target)
  for i = first, #list do if now ~= nil and SUI.ckey(list[i]) == now then at = i - first + 1 end end
  for k = 0, n - 1 do
    local c = list[first + (at + k) % n]
    if not c.dead and input.target(SUI.ckey(c)) then return end
  end
end

-- The window -----------------------------------------------------------------

-- A set's trigger label, h tall, its middle at cx. Returns its width.
local function trigger_label(dl, cx, y, h, g)
  local sep = h * 0.45
  local function run(draw, x)
    for _, p in ipairs(hold().labels[g]) do
      if p == ">" then
        if draw then dl:triangle_filled(x + 1, y + h * 0.3, x + 1, y + h * 0.7, x + sep - 1, y + h * 0.5, SUI.c(settings.global.subtext_color)) end
        x = x + sep
      else
        x = x + SUI.pad_glyph(draw and dl or nil, x, y, h, p) + 1
      end
    end
    return x
  end
  local w = run(false, 0) - 1
  run(true, cx - w / 2)
  return w
end

-- What a small set's slots show: only their icons.
local BARE = { show_counts = false, show_cost = false, show_binding = false, tooltips = true }

-- Set g's two diamonds, their top left at cx, cy (window coordinates).
local function diamonds(g, cx, cy, sw, sh, gap, sc, opts)
  local px, py = sw + 2 * SUI.sx, sh + 2 * SUI.sy
  for n, b in ipairs(BUTTONS) do
    local p = PLACES[(n - 1) % 4 + 1]
    ui.set_cursor_pos(cx + p[1] * px + (n > 4 and 3 * px + gap or 0), cy + p[2] * py)
    local x, y = ui.cursor_screen_pos()
    local i = BASE + (g - 1) * PER + n
    SUI.slot_cell(i, SUI.slot_state(i), sw, sh, opts.small and BARE or opts.f, opts.inactive, opts.held and input.pad_held(b))
    if not opts.small and settings.crossbar.buttons then
      SUI.pad_glyph(ui.draw_list("window"), x - 2 * sc, y - 2 * sc, 13 * sc, b)
    end
  end
end

local function set_size(sw, sh, gap) return 6 * (sw + 2 * SUI.sx) - 2 * SUI.sx + gap, 3 * (sh + 2 * SUI.sy) - 2 * SUI.sy end

-- The held set's names, in the middle: the D-pad's, then the face buttons'.
local function names(g, x, y, w, h)
  local dl, s = ui.draw_list("window"), settings.global
  local row = h / 4
  local gh = math.min(row - 1, 15 * SUI.sy)
  for n, b in ipairs(BUTTONS) do
    local e = SUI.slot_state(BASE + (g - 1) * PER + n)
    local nx, ny = x + (n > 4 and w / 2 or 0) + 2 * SUI.sx, y + ((n - 1) % 4) * row
    SUI.pad_glyph(dl, nx, ny + (row - gh) / 2, gh, b)
    local tx = nx + gh + 4 * SUI.sx
    local text = e.empty and "-" or (e.name or "?")
    local size, _, th = SUI.fit_text(text, x + (n > 4 and w or w / 2) - tx - 2 * SUI.sx, row)
    SUI.label(dl, tx, ny + (row - th) / 2, text, e.usable and s.text_color or s.subtext_color, size)
  end
end

function SUI.crossbar()
  if not SUI.crossbar_up() then return end
  local f, g = settings.crossbar, settings.global
  SUI.window("crossbar", true, function(sc)
    local inactive = not (game.actions and game.actions.active)
    local held = not ui.layout_mode() and held_set() or nil
    local sw, sh, gap = f.slot * SUI.sx, f.slot * SUI.sy, 8 * SUI.sx
    local w, h = set_size(sw, sh, gap)
    local mid = (f.names or f.previews) and 210 * SUI.sx or 12 * SUI.sx
    local x0, y0 = ui.cursor_pos()
    local ox, oy = ui.cursor_screen_pos()
    local dl = ui.draw_list("window")
    local alpha = SUI.alpha
    local look = { show_counts = f.show_counts, show_cost = f.show_cost, tooltips = f.tooltips }

    -- Each side: its trigger's own set large, the one both triggers pick small
    -- in the middle. The set held takes the large place on its first trigger's
    -- side, and the large one the small place.
    for side = 1, 2 do
      local big, small = side, side + 2
      if held and (held - 1) % 2 + 1 == side then
        big = held
        if held == side + 2 then small = side end
      end
      local x = side == 1 and 0 or w + mid
      SUI.alpha = (held and big ~= held) and alpha * 0.4 or alpha
      if big == held then
        dl:rect_filled(ox + x - 2, oy - 2, ox + x + w + 2, oy + h + 2, SUI.c((g.target_color & 0xffffff) | 0x28000000), g.rounding)
        dl:rect(ox + x - 2, oy - 2, ox + x + w + 2, oy + h + 2, SUI.c(g.target_color), g.rounding, 1.5)
      end
      diamonds(big, x0 + x, y0, sw, sh, gap, sc, { f = look, inactive = inactive, held = big == held })
      -- (between the two diamonds' upper slots)
      trigger_label(dl, ox + x + w / 2, oy + 1, 13 * sc, big)

      if f.previews and not (held and f.names) then
        local mw, mh, mgap = 11 * SUI.sx, 11 * SUI.sy, 5 * SUI.sx
        local tw = set_size(mw, mh, mgap)
        local mx = w + mid / 2 + (side == 1 and -tw - 10 * SUI.sx or 10 * SUI.sx)
        local my = 17 * SUI.sy
        SUI.alpha = alpha * (held and 0.4 or 0.75)
        diamonds(small, x0 + mx, y0 + my, mw, mh, mgap, sc, { small = true, inactive = inactive })
        trigger_label(dl, ox + mx + tw / 2, oy + 2 * SUI.sy, 11 * sc, small)
      end
    end
    SUI.alpha = alpha
    if held and f.names then names(held, ox + w, oy, mid, h)
    elseif f.previews and game.auto_attack and game.auto_attack.on then
      local text = "Auto-attack"
      local size, tw, th = SUI.fit_text(text, mid - 8 * SUI.sx, 15 * SUI.sy)
      SUI.label(dl, ox + w + (mid - tw) / 2, oy + h - th - 2 * SUI.sy, text, g.target_color, size)
    end
    -- (the window's size, however its slots were placed)
    ui.set_cursor_pos(x0, y0)
    ui.dummy(2 * w + mid, h)
  end)
end

function SUI.crossbar_page(f)
  local E = SUI.edit
  if not SUI.crossbar_can() then ui.text_disabled("This runtime has no controller shortcuts yet (it needs a newer Aura).") end
  E.cmb(f, "show", "Shows", { "While playing with a controller", "Always" })
  ui.text_disabled("It takes the hotbar's place while it's up.")
  if SUI.can_hold_bumpers then E.cmb(f, "hold", "Hold for shortcuts", { "L2 and R2", "L1 and R1", "L1, R1, L2 and R2" }) end
  local four = hold().four
  E.sldi(f, "slot", "Slot size", 16, 64)
  E.chk(f, "names", "The held set's names"); ui.same_line(); E.chk(f, "previews", four and "The sets of L1 and R1, small" or "The sets for both held, small")
  E.chk(f, "buttons", "Buttons on the slots"); ui.same_line(); E.chk(f, "tooltips", "Tooltips")
  E.chk(f, "show_counts", "Counts"); ui.same_line(); E.chk(f, "show_cost", "SP cost")
  E.chk(f, "double", "Four more sets: tap a button, then hold it")
  if f.double then
    E.sldi(f, "double_ms", "Time between presses (ms)", 100, 500)
    ui.text_disabled("The game's own use of a tap waits this long.")
  end
  ui.spacing()
  SUI.glyph_text("Use a slot: hold " .. SUI.crossbar_hint() .. ", then the D-pad or a face button.", settings.global.subtext_color)
  ui.text_wrapped("Fill one: choose a skill or an item in the Skills window or the Inventory, then press the slot's buttons, or drag it on.")
end
