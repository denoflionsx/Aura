-- Widgets of its own, for the polished look. Every window calls
-- ImGui's standard widgets (ui.checkbox, ui.slider, ...); in the polished
-- look those calls are answered here, drawn:
--   checkbox     -> a toggle switch          radio_button -> a lit pip
--   button       -> a raised glossy plate    selectable   -> a row with an accent bar
--   slider       -> a slim track and a knob, the value beside it
--   combo        -> a dropdown box with a chevron (its list is ImGui's popup, recoloured)
--   collapsing_header -> a banner with a chevron
--   separator    -> a line fading out at both ends
-- Sliders and combos keep ImGui's own control underneath, invisible, for the
-- dragging and the popup (a mod can't read the mouse button); the rest are
-- invisible buttons with Aether's drawing. The calls' meanings, ids and
-- return values are ImGui's, so nothing that uses them changes.
-- In the "Plain ImGui" look, ImGui answers as before.

local base = ui      -- the runtime's own
local W = {}        -- The answers; everything else falls through to base
local raw = {}
for _, n in ipairs({ "checkbox", "radio_button", "button", "small_button", "selectable", "slider", "slider_int",
                     "combo", "collapsing_header", "separator", "set_next_item_width" }) do
  raw[n] = base[n]
end

-- Aether's own drawing of a widget (the polished look, outside layout mode).
local function fancy() return SUI.polished() and not ui.layout_mode() end
local function shown(label) return (tostring(label):gsub("##.*$", "")) end
local function c(col) return SUI.c(col) end
local function A(col, a) return (math.floor(col) & 0xffffff) | (a << 24) end
local function accent() return settings.global.target_color end
local function sc() return ui.scale() end
local function frame_h() return ui.font_size() + 8 * sc() end

-- The width the next widget asked for (ui.set_next_item_width), or ImGui's
-- usual share of the line.
local next_w
W.set_next_item_width = function(w) next_w = w; return raw.set_next_item_width(w) end
local function take_width(default_share)
  local w = next_w
  next_w = nil
  local avail = select(1, ui.content_region_avail())
  if not w or w == 0 then w = math.max(80 * sc(), avail * (default_share or 0.6)) end
  if w < 0 then w = math.max(40 * sc(), avail + w) end
  return w
end

-- Toggle switch -----------------------------------------------------------
W.checkbox = function(label, v)
  if not fancy() then return raw.checkbox(label, v) end
  next_w = nil
  local s, fh = sc(), frame_h()
  local text = shown(label)
  local tw = text ~= "" and select(1, ui.text_size(text)) or 0
  local pw, ph = 30 * s, 16 * s
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button(label, pw + (tw > 0 and 8 * s + tw or 0), fh)
  local hov = ui.is_item_hovered()
  local dl = ui.draw_list("window")
  local py = y + (fh - ph) / 2
  local onc = v and accent() or 0xff262b33
  dl:rect_filled(x, py + 1, x + pw, py + ph + 1, c(0x70000000), ph / 2)
  dl:rect_gradient(x, py, x + pw, py + ph, c(SUI.shade(onc, 0.75)), c(SUI.shade(onc, 0.75)), c(onc), c(onc))
  dl:rect(x, py, x + pw, py + ph, c(hov and A(accent(), 0xd0) or 0xff07090c), ph / 2, 1)
  local kx = v and (x + pw - ph / 2) or (x + ph / 2)
  dl:circle_filled(kx, py + ph / 2 + 1, ph / 2 - 1, c(0x80000000), 16)
  dl:circle_filled(kx, py + ph / 2, ph / 2 - 2, c(0xfff2f4f8), 16)
  dl:circle_filled(kx, py + ph / 2 - 2 * s, ph / 4, c(0x60ffffff), 12)
  if tw > 0 then SUI.label(dl, x + pw + 8 * s, y + (fh - ui.font_size()) / 2, text, settings.global.text_color) end
  if clicked then return true, not v end
  return false, v
end

-- Radio pip ---------------------------------------------------------------
W.radio_button = function(label, active)
  if not fancy() then return raw.radio_button(label, active) end
  local s, fh = sc(), frame_h()
  local text = shown(label)
  local tw = text ~= "" and select(1, ui.text_size(text)) or 0
  local r = 7 * s
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button(label, 2 * r + (tw > 0 and 7 * s + tw or 0), fh)
  local hov = ui.is_item_hovered()
  local dl = ui.draw_list("window")
  local cx, cy = x + r, y + fh / 2
  dl:circle_filled(cx, cy, r, c(0xff15181d), 20)
  dl:circle(cx, cy, r, c(hov and A(accent(), 0xd0) or 0xff3a404a), 1.5, 20)
  if active then
    dl:circle_filled(cx, cy, r * 0.55, c(accent()), 16)
    dl:circle_filled(cx - r * 0.15, cy - r * 0.2, r * 0.2, c(0x90ffffff), 10)
  end
  if tw > 0 then SUI.label(dl, x + 2 * r + 7 * s, y + (fh - ui.font_size()) / 2, text, settings.global.text_color) end
  return clicked
end

-- Buttons -----------------------------------------------------------------
W.button = function(label, w, h)
  if not fancy() then return raw.button(label, w, h) end
  next_w = nil
  if w and w < 0 then w = math.max(20 * sc(), select(1, ui.content_region_avail()) + w) end
  if w == 0 then w = nil end
  if h == 0 then h = nil end
  return SUI.plate_button(label, w, h or frame_h())
end
W.small_button = function(label)
  if not fancy() then return raw.small_button(label) end
  return SUI.plate_button(label, nil, ui.font_size() + 4 * sc())
end

-- List rows ---------------------------------------------------------------
W.selectable = function(label, selected)
  if not fancy() then return raw.selectable(label, selected) end
  local s = sc()
  local text = shown(label)
  local x, y = ui.cursor_screen_pos()
  local w = math.max(select(1, ui.text_size(text)) + 12 * s, select(1, ui.content_region_avail()))
  local h = ui.font_size() + 5 * s
  local clicked = ui.invisible_button(label, w, h)
  local hov = ui.is_item_hovered()
  local dl = ui.draw_list("window")
  if selected then
    dl:rect_gradient(x, y, x + w, y + h, c(A(accent(), 0x48)), c(A(accent(), 0x08)), c(A(accent(), 0x08)), c(A(accent(), 0x48)))
    dl:rect_filled(x, y + 1, x + 3 * s, y + h - 1, c(accent()))
  elseif hov then
    dl:rect_gradient(x, y, x + w, y + h, c(0x22ffffff), c(0x04ffffff), c(0x04ffffff), c(0x22ffffff))
  end
  SUI.label(dl, x + 8 * s, y + (h - ui.font_size()) / 2, text,
    selected and settings.global.text_color or (hov and settings.global.text_color or SUI.lerp(settings.global.text_color, settings.global.subtext_color, 0.35)))
  return clicked
end

-- Sliders: Aether's track and knob over ImGui's slider, made invisible ---
local INVISIBLE = { "frame_bg", "frame_bg_hovered", "frame_bg_active", "slider_grab", "slider_grab_active", "border" }
local function slider(kind, label, v, lo, hi, fmt)
  local w = take_width(0.55)
  local s, fh = sc(), frame_h()
  local x, y = ui.cursor_screen_pos()
  local dl = ui.draw_list("window")
  local th = 6 * s
  local ty = y + (fh - th) / 2
  -- (the track first, underneath)
  dl:rect_filled(x, ty, x + w, ty + th, c(0xff101318), th / 2)
  dl:rect_gradient(x, ty, x + w, ty + th / 2, c(0x50000000), c(0x50000000), c(0x00000000), c(0x00000000))
  for _, n in ipairs(INVISIBLE) do ui.push_style_color(n, 0x00000000) end
  ui.push_style_color("text", 0x00000000)
  raw.set_next_item_width(w)
  local changed, nv = raw[kind]("##" .. tostring(label), v, lo, hi, fmt)
  local hov = ui.is_item_hovered()
  ui.pop_style_color(#INVISIBLE + 1)
  local val = changed and nv or v
  local f = (hi > lo) and math.max(0, math.min(1, (val - lo) / (hi - lo))) or 0
  local kx = x + th / 2 + (w - th) * f
  dl:rect_gradient(x, ty, kx, ty + th, c(SUI.shade(accent(), 0.6)), c(accent()), c(accent()), c(SUI.shade(accent(), 0.6)))
  dl:rect(x, ty, x + w, ty + th, c(0xff07090c), th / 2, 1)
  local kr = (hov and 8 or 7) * s
  dl:circle_filled(kx, y + fh / 2 + 1, kr, c(0x90000000), 18)
  dl:circle_filled(kx, y + fh / 2, kr, c(0xffe8ebf0), 18)
  dl:circle_filled(kx, y + fh / 2, kr * 0.45, c(accent()), 14)
  -- The value and the label after it.
  local vt
  if kind == "slider_int" then vt = string.format(fmt and fmt ~= "" and fmt or "%d", math.floor(val + 0.5))
  else vt = string.format(fmt and fmt ~= "" and fmt or "%.2f", val) end
  local text = shown(label)
  ui.same_line(0, 8 * s)
  local tx, tyy = ui.cursor_screen_pos()
  local vw = select(1, ui.text_size(vt))
  SUI.label(dl, tx, tyy + (fh - ui.font_size()) / 2, vt, accent())
  local lw = text ~= "" and (12 * s + select(1, ui.text_size(text))) or 0
  if lw > 0 then SUI.label(dl, tx + vw + 12 * s, tyy + (fh - ui.font_size()) / 2, text, settings.global.text_color) end
  ui.dummy(vw + lw, fh)
  return changed, nv
end
W.slider = function(label, v, lo, hi, fmt)
  if not fancy() then return raw.slider(label, v, lo, hi, fmt) end
  return slider("slider", label, v, lo, hi, fmt)
end
W.slider_int = function(label, v, lo, hi, fmt)
  if not fancy() then return raw.slider_int(label, v, lo, hi, fmt) end
  return slider("slider_int", label, v, lo, hi, fmt)
end

-- Dropdowns: Aether's box and chevron, ImGui's own popup list -------------
W.combo = function(label, idx, items)
  if not fancy() then return raw.combo(label, idx, items) end
  local w = take_width(0.55)
  local s, fh = sc(), frame_h()
  local x, y = ui.cursor_screen_pos()
  local dl = ui.draw_list("window")
  local box = 0xff1b1f26
  dl:rect_filled(x, y + 1, x + w, y + fh + 1, c(0x70000000), 4)
  dl:rect_gradient(x, y, x + w, y + fh, c(SUI.shade(box, 1.5)), c(SUI.shade(box, 1.5)), c(box), c(box))
  for _, n in ipairs({ "frame_bg", "frame_bg_hovered", "frame_bg_active", "button", "button_hovered", "button_active", "border" }) do
    ui.push_style_color(n, 0x00000000)
  end
  raw.set_next_item_width(w)
  local changed, ni = raw.combo("##" .. tostring(label), idx, items)
  local hov = ui.is_item_hovered()
  ui.pop_style_color(7)
  dl:rect(x, y, x + w, y + fh, c(hov and A(accent(), 0xd0) or 0xff07090c), 4, 1)
  dl:line(x + 4, y + 1, x + w - 4, y + 1, c(0x30ffffff), 1)
  -- A chevron where ImGui's arrow was.
  local cx, cy, k = x + w - fh / 2, y + fh / 2, 4 * s
  dl:triangle_filled(cx - k, cy - k * 0.5, cx + k, cy - k * 0.5, cx, cy + k * 0.7, c(hov and accent() or settings.global.subtext_color))
  local text = shown(label)
  if text ~= "" then
    ui.same_line(0, 8 * s)
    local tx, ty = ui.cursor_screen_pos()
    local tw = select(1, ui.text_size(text))
    SUI.label(dl, tx, ty + (fh - ui.font_size()) / 2, text, settings.global.text_color)
    ui.dummy(tw, fh)
  end
  return changed, ni
end

-- Section banners -----------------------------------------------------------
local open_state = {}
W.collapsing_header = function(label, default_open)
  if not fancy() then return raw.collapsing_header(label, default_open) end
  local s = sc()
  local key = tostring(label)
  if open_state[key] == nil then open_state[key] = default_open == true end
  local text = shown(label):upper()
  local x, y = ui.cursor_screen_pos()
  local w = select(1, ui.content_region_avail())
  local h = ui.font_size() + 8 * s
  local clicked = ui.invisible_button(label, w, h)
  if clicked then open_state[key] = not open_state[key] end
  local hov = ui.is_item_hovered()
  local dl = ui.draw_list("window")
  local b = settings.actionbar and settings.actionbar.button_color or 0xff283038
  b = (math.floor(b) & 0xffffff) | 0xff000000
  dl:rect_gradient(x, y, x + w, y + h, c(SUI.shade(b, hov and 1.6 or 1.3)), c(A(b, 0x40)), c(A(b, 0x10)), c(SUI.shade(b, 0.9)))
  dl:line(x, y + h, x + w * 0.85, y + h, c(A(accent(), 0x90)), 1)
  dl:rect_filled(x, y, x + 3 * s, y + h, c(accent()))
  local cx, cy, k = x + 12 * s, y + h / 2, 4 * s
  if open_state[key] then
    dl:triangle_filled(cx - k, cy - k * 0.5, cx + k, cy - k * 0.5, cx, cy + k * 0.7, c(accent()))
  else
    dl:triangle_filled(cx - k * 0.5, cy - k, cx - k * 0.5, cy + k, cx + k * 0.7, cy, c(accent()))
  end
  SUI.label(dl, x + 22 * s, y + (h - ui.font_size()) / 2, text, settings.global.text_color)
  return open_state[key]
end

-- Separator ---------------------------------------------------------------
W.separator = function()
  if not fancy() then return raw.separator() end
  local s = sc()
  local x, y = ui.cursor_screen_pos()
  local w = select(1, ui.content_region_avail())
  local dl = ui.draw_list("window")
  local my = y + 3 * s
  local a = A(accent(), 0x70)
  dl:rect_gradient(x, my, x + w / 2, my + 1, c(A(accent(), 0)), c(a), c(a), c(A(accent(), 0)))
  dl:rect_gradient(x + w / 2, my, x + w, my + 1, c(a), c(A(accent(), 0)), c(A(accent(), 0)), c(a))
  dl:line(x, my + 1, x + w, my + 1, c(0x40000000), 1)
  ui.dummy(w, 6 * s)
end

-- A free window's title banner (SUI.begin_free draws it instead of ImGui's
-- title bar): the name in capitals over an accent rule.
function SUI.title_banner(title, closable)
  local s = sc()
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  local w = select(1, ui.content_region_avail())
  local text = shown(title):gsub("^Aether ", ""):upper()
  local h = ui.font_size() * 1.35 + 6 * s
  SUI.label(dl, x + 2 * s, y + 2 * s, text, accent(), ui.font_size() * 1.25)
  dl:rect_gradient(x, y + h - 2, x + w, y + h - 1, c(accent()), c(A(accent(), 0)), c(A(accent(), 0)), c(accent()))
  -- The title's own width is claimed (and the X's, if there is one), so an
  -- auto-fitting window is at least that wide; claiming the whole row would
  -- hold it at whatever width it last had (the menus share one).
  local tw = select(1, ui.text_size(text)) * 1.25 + 4 * s
  if closable then tw = tw + ui.font_size() * 1.1 + 8 * s end
  ui.dummy(tw, h + 2 * s)
end

-- From here on, the mod's files (all in one environment) see the proxy.
-- (If the runtime won't let a mod replace a global, ImGui's widgets stay.)
local proxy = setmetatable(W, { __index = base })
if not pcall(function() ui = proxy end) then log("Aether: couldn't use its own widgets; ImGui's stay") end
