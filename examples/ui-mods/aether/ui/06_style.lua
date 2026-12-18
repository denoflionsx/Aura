-- The look. "Polished" (the default) dresses every window,
-- HUD and menus alike, in an MMO style built from the theme's colours:
--   * ImGui's own widgets (buttons, checkboxes, sliders, combos, lists, tabs,
--     scrollbars) recoloured and reshaped: rounded, thin dark edges, the
--     theme's accent for what's picked or hovered;
--   * each window a bevelled panel: a gradient body, a soft gloss across the
--     top, a light inner edge and small accent corners;
--   * bars recessed into a dark track, with a gloss and a bevelled rim;
--   * Aether's own buttons drawn as raised, glossy plates.
-- "Plain ImGui" leaves ImGui's stock look, as before.

SUI.LOOKS = { "Polished", "Plain ImGui" }
SUI.fill(settings, { global = { look = 1 } })

function SUI.polished() return settings.global.look ~= 2 end

local function with_alpha(c, a) return (math.floor(c) & 0xffffff) | (a << 24) end
local function opaque(c) return (math.floor(c) & 0xffffff) | 0xff000000 end

-- The ImGui colours and shapes, from the theme. `free`: a menu or the
-- configuration (roomier spacing); otherwise a HUD window (its own spacing,
-- set by SUI.window). Pushed before begin_window, popped after end_window.
local pushed = {}
function SUI.style_push(free)
  if not SUI.polished() then pushed[#pushed + 1] = { 0, 0 }; return end
  local g = settings.global
  local accent, bg, bar, text, sub = g.target_color, g.bg_color, g.bar_bg, g.text_color, g.subtext_color
  local button = settings.actionbar and settings.actionbar.button_color or 0xd0283038
  local frame = opaque(SUI.shade(bar, 0.9))
  local colors = {
    text = text, text_disabled = sub,
    window_bg = free and opaque(SUI.shade(bg, 1.1)) or bg,
    child_bg = 0x00000000, popup_bg = opaque(SUI.shade(bg, 1.05)),
    border = 0xff05070a, border_shadow = 0x00000000,
    frame_bg = with_alpha(frame, 0xe0), frame_bg_hovered = opaque(SUI.shade(bar, 1.35)),
    frame_bg_active = opaque(SUI.shade(bar, 1.6)),
    title_bg = opaque(SUI.shade(bg, 0.7)), title_bg_active = opaque(SUI.lerp(SUI.shade(bg, 0.8), accent, 0.12)),
    title_bg_collapsed = opaque(SUI.shade(bg, 0.6)),
    menu_bar_bg = opaque(SUI.shade(bg, 0.8)),
    scrollbar_bg = 0x00000000, scrollbar_grab = with_alpha(sub, 0x50),
    scrollbar_grab_hovered = with_alpha(sub, 0x80), scrollbar_grab_active = with_alpha(accent, 0xa0),
    check_mark = accent, slider_grab = with_alpha(accent, 0xd0), slider_grab_active = accent,
    button = opaque(button), button_hovered = opaque(SUI.lerp(SUI.shade(button, 1.5), accent, 0.15)),
    button_active = opaque(SUI.lerp(button, accent, 0.45)),
    header = with_alpha(accent, 0x38), header_hovered = with_alpha(accent, 0x58), header_active = with_alpha(accent, 0x80),
    separator = with_alpha(accent, 0x40), separator_hovered = with_alpha(accent, 0x80), separator_active = accent,
    resize_grip = with_alpha(accent, 0x30), resize_grip_hovered = with_alpha(accent, 0x70), resize_grip_active = accent,
    tab = opaque(SUI.shade(button, 0.9)), tab_hovered = opaque(SUI.lerp(button, accent, 0.35)),
    table_header_bg = opaque(SUI.shade(bar, 1.2)), table_border_strong = 0xff05070a,
    table_border_light = with_alpha(sub, 0x30), table_row_bg = 0x00000000, table_row_bg_alt = 0x0cffffff,
    text_selected_bg = with_alpha(accent, 0x50), nav_highlight = accent,
  }
  local nc = 0
  for name, c in pairs(colors) do
    if pcall(ui.push_style_color, name, SUI.c(c)) then nc = nc + 1 end
  end
  local sc = ui.scale()
  local vars = {
    { "frame_rounding", 3 }, { "frame_border_size", 1 }, { "grab_rounding", 3 }, { "grab_min_size", 10 * sc },
    { "scrollbar_size", 10 * sc }, { "scrollbar_rounding", 5 }, { "tab_rounding", 3 }, { "popup_rounding", 4 },
    { "child_rounding", 4 }, { "window_border_size", 1 }, { "window_title_align", 0.5, 0.5 },
  }
  if free then
    vars[#vars + 1] = { "window_rounding", 5 }
    vars[#vars + 1] = { "window_padding", 12 * sc, 10 * sc }
    vars[#vars + 1] = { "frame_padding", 8 * sc, 4 * sc }
    vars[#vars + 1] = { "item_spacing", 8 * sc, 6 * sc }
  end
  local nv = 0
  for _, v in ipairs(vars) do
    if pcall(ui.push_style_var, v[1], v[2], v[3]) then nv = nv + 1 end
  end
  pushed[#pushed + 1] = { nc, nv }
end

function SUI.style_pop()
  local p = table.remove(pushed)
  if not p then return end
  if p[2] > 0 then ui.pop_style_var(p[2]) end     -- (the reverse of the pushes)
  if p[1] > 0 then ui.pop_style_color(p[1]) end
end

-- The panel behind a window's contents: call first thing inside the window.
-- Drawn inset by `inset` (ImGui clips a window's drawing a little inside its
-- edge), over ImGui's own background: a gloss across the top, a light inner
-- edge, and the accent's corners.
function SUI.panel(inset)
  if not SUI.polished() then return end
  local g = settings.global
  local x, y = ui.window_pos()
  local w, h = ui.window_size()
  local i = inset or 3
  x, y, w, h = x + i, y + i, w - 2 * i, h - 2 * i
  if w < 8 or h < 8 then return end
  local dl = ui.draw_list("window")
  local c = SUI.c
  -- Gloss: a white wash fading out down the top third, and a darkening at the foot.
  local gh = math.min(h * 0.35, 40)
  dl:rect_gradient(x, y, x + w, y + gh, c(0x16ffffff), c(0x16ffffff), c(0x00ffffff), c(0x00ffffff))
  dl:rect_gradient(x, y + h - gh, x + w, y + h, c(0x00000000), c(0x00000000), c(0x30000000), c(0x30000000))
  -- Bevel: light along the top and left, dark along the bottom and right.
  dl:line(x, y, x + w, y, c(0x30ffffff), 1)
  dl:line(x, y, x, y + h, c(0x18ffffff), 1)
  dl:line(x, y + h, x + w, y + h, c(0x50000000), 1)
  dl:line(x + w, y, x + w, y + h, c(0x40000000), 1)
  -- Corners in the accent colour.
  local k, a = math.min(8, w / 4, h / 4), c(with_alpha(g.target_color, 0xb0))
  for _, p in ipairs({ { x, y, 1, 1 }, { x + w, y, -1, 1 }, { x, y + h, 1, -1 }, { x + w, y + h, -1, -1 } }) do
    dl:line(p[1], p[2], p[1] + k * p[3], p[2], a, 1.5)
    dl:line(p[1], p[2], p[1], p[2] + k * p[4], a, 1.5)
  end
end

-- A bar's dressing in the polished look (SUI.bar calls it): the track sunk
-- in (dark inner shadow), a gloss over the fill, and a rim.
function SUI.bar_dress(dl, x, y, w, h, fx, r)
  local c = SUI.c
  dl:rect_gradient(x, y, x + w, y + math.min(h, 4), c(0x50000000), c(0x50000000), c(0x00000000), c(0x00000000))
  if fx > x + 1 then
    local gh = h * 0.45
    dl:rect_gradient(x + 1, y + 1, fx - 1, y + gh, c(0x48ffffff), c(0x48ffffff), c(0x08ffffff), c(0x08ffffff))
    dl:line(fx, y + 1, fx, y + h - 1, c(0x60ffffff), 1)   -- a bright leading edge
  end
  dl:rect(x - 1, y - 1, x + w + 1, y + h + 1, c(0xc0000000), r + 1, 1)
  dl:rect(x, y, x + w, y + h, c(0x22ffffff), r, 1)
end

-- A raised, glossy button (SUI.button in the polished look). Returns clicked.
function SUI.plate_button(label, w, h, color)
  local g = settings.global
  local text = label:gsub("##.*$", "")
  local tw, th = ui.text_size(text)
  local sc = ui.scale()
  w, h = w or (tw + 14 * sc), h or (th + 6 * sc)
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button(label, w, h)
  local hovered, held = ui.is_item_hovered(), ui.is_item_active and ui.is_item_active()
  local base = opaque(color or (settings.actionbar and settings.actionbar.button_color) or 0xd0283038)
  if hovered then base = SUI.lerp(SUI.shade(base, 1.35), g.target_color, 0.12) end
  if held then base = SUI.lerp(base, g.target_color, 0.35) end
  local top, bottom = SUI.shade(base, held and 0.85 or 1.35), SUI.shade(base, held and 1.1 or 0.7)
  local dl = ui.draw_list("window")
  local c, r = SUI.c, math.min(4, h / 3)
  dl:rect_filled(x, y + 1, x + w, y + h + 1, c(0x60000000), r)            -- drop shadow
  dl:rect_filled(x, y, x + w, y + h, c(bottom), r)
  dl:rect_gradient(x + 1, y + 1, x + w - 1, y + h * 0.55, c(top), c(top), c(base), c(base))
  dl:line(x + r, y + 1, x + w - r, y + 1, c(0x50ffffff), 1)              -- top highlight
  dl:rect(x, y, x + w, y + h, c(hovered and with_alpha(g.target_color, 0xc0) or 0xff05070a), r, 1)
  SUI.label(dl, x + (w - tw) / 2, y + (h - th) / 2 + (held and 1 or 0), text, g.text_color)
  return clicked
end
