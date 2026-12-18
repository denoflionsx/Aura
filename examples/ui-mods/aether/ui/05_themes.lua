-- Colour schemes. Applying one copies its colours into settings, so
-- the player can still change any single colour afterwards.

local SLATE_CLASS = { 0xffd04848, 0xffe0a030, 0xff6080e0, 0xff8a6040, 0xff40b070, 0xffa060e0 }

local function T(name, t)
  t.name = name
  t.class = t.class or SLATE_CLASS
  t.hover = t.hover or ((t.text & 0xffffff) | 0xa0000000)
  return t
end

SUI.THEMES = {
  T("Slate (default)", {
    bg = 0xb0101418, border = 0xff000000, bar_bg = 0xc0202428, text = 0xffffffff, sub = 0xffb0b8c0,
    accent = 0xffffd040, hp = 0xff40c060, hp_mid = 0xffd8b030, hp_low = 0xffd04030, sp = 0xff3a80d8,
    enemy = 0xffc83232, cast = 0xffe0a030, tcast = 0xffd06030, button = 0xd0283038 }),
  T("Midnight", {
    bg = 0xd0080a14, border = 0xff2a3050, bar_bg = 0xc0141828, text = 0xffdce4ff, sub = 0xff8890b8,
    accent = 0xff7aa2ff, hp = 0xff4ad0a0, hp_mid = 0xffe0c060, hp_low = 0xffe05070, sp = 0xff6a8cff,
    enemy = 0xffd04a6a, cast = 0xff9a7aff, tcast = 0xffff7a9a, button = 0xd01a2040 }),
  T("Crimson", {
    bg = 0xc0180808, border = 0xff400000, bar_bg = 0xc0281010, text = 0xfffff0f0, sub = 0xffc09090,
    accent = 0xffffc040, hp = 0xffe04040, hp_mid = 0xffe08030, hp_low = 0xff902020, sp = 0xffd06080,
    enemy = 0xffa02020, cast = 0xffffa040, tcast = 0xffff6060, button = 0xd0401818,
    class = { 0xffff5050, 0xffffa040, 0xffd07070, 0xffa06040, 0xffe0c060, 0xffd060a0 } }),
  T("Emerald", {
    bg = 0xc0081410, border = 0xff003020, bar_bg = 0xc0102018, text = 0xffe8fff0, sub = 0xff90c0a0,
    accent = 0xffc0ff60, hp = 0xff30d070, hp_mid = 0xffb0d040, hp_low = 0xffd06030, sp = 0xff30b0c0,
    enemy = 0xffc04040, cast = 0xffa0e040, tcast = 0xffe08040, button = 0xd0103020 }),
  T("Amethyst", {
    bg = 0xc0140a1c, border = 0xff301040, bar_bg = 0xc0201428, text = 0xfff4e8ff, sub = 0xffb098c8,
    accent = 0xffff80e0, hp = 0xff60d0a0, hp_mid = 0xffe0b060, hp_low = 0xffe05080, sp = 0xffa070ff,
    enemy = 0xffd04080, cast = 0xffe080ff, tcast = 0xffff6090, button = 0xd0301840 }),
  T("Ocean", {
    bg = 0xc0061420, border = 0xff003048, bar_bg = 0xc00c2030, text = 0xffe0f8ff, sub = 0xff80b0c8,
    accent = 0xff40e0ff, hp = 0xff30c0a0, hp_mid = 0xffe0c050, hp_low = 0xffe06040, sp = 0xff3090ff,
    enemy = 0xffe05050, cast = 0xff40d0ff, tcast = 0xffff9040, button = 0xd0083048 }),
  T("Ember", {
    bg = 0xc01c1008, border = 0xff402000, bar_bg = 0xc0281808, text = 0xfffff4e0, sub = 0xffd0a880,
    accent = 0xffffe060, hp = 0xffa0d040, hp_mid = 0xffffb030, hp_low = 0xffff5030, sp = 0xff60a0e0,
    enemy = 0xffe04020, cast = 0xffffa020, tcast = 0xffff6040, button = 0xd0402810 }),
  T("Arctic", {
    bg = 0xd02e3440, border = 0xff3b4252, bar_bg = 0xc03b4252, text = 0xffeceff4, sub = 0xff9aa5b8,
    accent = 0xff88c0d0, hp = 0xffa3be8c, hp_mid = 0xffebcb8b, hp_low = 0xffbf616a, sp = 0xff81a1c1,
    enemy = 0xffbf616a, cast = 0xffd08770, tcast = 0xffb48ead, button = 0xd0434c5e,
    class = { 0xffbf616a, 0xffd08770, 0xff5e81ac, 0xffa08060, 0xffa3be8c, 0xffb48ead } }),
  T("Vampire", {
    bg = 0xd0282a36, border = 0xff44475a, bar_bg = 0xc044475a, text = 0xfff8f8f2, sub = 0xff8a94c0,
    accent = 0xffff79c6, hp = 0xff50fa7b, hp_mid = 0xfff1fa8c, hp_low = 0xffff5555, sp = 0xff8be9fd,
    enemy = 0xffff5555, cast = 0xffffb86c, tcast = 0xffbd93f9, button = 0xd044475a,
    class = { 0xffff5555, 0xffffb86c, 0xff8be9fd, 0xfff1fa8c, 0xff50fa7b, 0xffbd93f9 } }),
  T("Retro", {
    bg = 0xd0282828, border = 0xff504945, bar_bg = 0xc03c3836, text = 0xffebdbb2, sub = 0xffa89984,
    accent = 0xfffabd2f, hp = 0xffb8bb26, hp_mid = 0xfffabd2f, hp_low = 0xfffb4934, sp = 0xff83a598,
    enemy = 0xffcc241d, cast = 0xfffe8019, tcast = 0xffd3869b, button = 0xd0504945,
    class = { 0xfffb4934, 0xfffe8019, 0xff83a598, 0xffd5c4a1, 0xffb8bb26, 0xffd3869b } }),
  T("Sakura", {
    bg = 0xc0201418, border = 0xff503040, bar_bg = 0xc0302028, text = 0xfffff0f4, sub = 0xffd0a0b0,
    accent = 0xffffb0d0, hp = 0xff80d090, hp_mid = 0xfff0d080, hp_low = 0xffff6080, sp = 0xffb090ff,
    enemy = 0xffe05070, cast = 0xffffa0c0, tcast = 0xffff7090, button = 0xd0402838 }),
  T("Cyber", {
    bg = 0xc0001018, border = 0xff00a0a0, bar_bg = 0xc0002028, text = 0xffc0ffff, sub = 0xff60b0b0,
    accent = 0xffffd000, hp = 0xff00e0a0, hp_mid = 0xffffd000, hp_low = 0xffff3060, sp = 0xff00a0ff,
    enemy = 0xffff3060, cast = 0xffffd000, tcast = 0xffff6000, button = 0xd0003040,
    style = { rounding = 0, bar_style = 1 } }),
  T("Paper (light)", {
    bg = 0xe0f0ece4, border = 0xff8a8070, bar_bg = 0xc0d8d0c4, text = 0xff202020, sub = 0xff605850,
    accent = 0xffc04000, hp = 0xff2e9a40, hp_mid = 0xffc89010, hp_low = 0xffc03020, sp = 0xff2060c0,
    enemy = 0xffb02020, cast = 0xffd07010, tcast = 0xffb03050, button = 0xe0d8d0c4,
    hover = 0xc0000000, style = { shadow = false } }),
  T("High contrast", {
    bg = 0xf0000000, border = 0xffffffff, bar_bg = 0xff202020, text = 0xffffffff, sub = 0xffffff00,
    accent = 0xff00ffff, hp = 0xff00ff00, hp_mid = 0xffffff00, hp_low = 0xffff0000, sp = 0xff00a0ff,
    enemy = 0xffff0000, cast = 0xffffa000, tcast = 0xffff00ff, button = 0xff303030,
    class = { 0xffff4040, 0xffffa000, 0xff40a0ff, 0xffc08040, 0xff00ff00, 0xffff00ff },
    style = { rounding = 0, bar_style = 1, border = true } }),
  T("Colour-blind safe", {
    -- Okabe-Ito palette: tells apart under the common colour-vision deficiencies.
    bg = 0xc0101418, border = 0xff000000, bar_bg = 0xc0202428, text = 0xffffffff, sub = 0xffb0b8c0,
    accent = 0xfff0e442, hp = 0xff0072b2, hp_mid = 0xfff0e442, hp_low = 0xffd55e00, sp = 0xff56b4e9,
    enemy = 0xffd55e00, cast = 0xffe69f00, tcast = 0xffcc79a7, button = 0xd0283038,
    class = { 0xffd55e00, 0xffe69f00, 0xff0072b2, 0xff999999, 0xff009e73, 0xffcc79a7 } }),
  T("Monochrome", {
    bg = 0xb0101010, border = 0xff000000, bar_bg = 0xc0282828, text = 0xffffffff, sub = 0xffa0a0a0,
    accent = 0xffffffff, hp = 0xffd0d0d0, hp_mid = 0xffa0a0a0, hp_low = 0xff707070, sp = 0xff909090,
    enemy = 0xffb0b0b0, cast = 0xffe0e0e0, tcast = 0xffc0c0c0, button = 0xd0303030,
    class = { 0xffe0e0e0, 0xffc8c8c8, 0xffb0b0b0, 0xff989898, 0xff808080, 0xff686868 } }),
}

function SUI.apply_theme(i)
  local t = SUI.THEMES[i]
  if not t then return end
  local g, c = settings.global, settings.colors
  g.bg_color, g.border_color, g.bar_bg = t.bg, t.border, t.bar_bg
  g.text_color, g.subtext_color, g.target_color = t.text, t.sub, t.accent
  c.hp, c.hp_mid, c.hp_low, c.sp, c.enemy_hp = t.hp, t.hp_mid, t.hp_low, t.sp, t.enemy
  c.class = SUI.copy(t.class)
  settings.castbar.color, settings.castbar.target_color = t.cast, t.tcast
  settings.targeting.hover_color = t.hover
  settings.actionbar.button_color = t.button
  local s = t.style or {}
  g.rounding = s.rounding or 2
  g.bar_style = s.bar_style or 2
  g.text_shadow = s.shadow ~= false
  if s.border ~= nil then g.border = s.border end
  settings.theme = i
end

-- Colour swatches for a theme, on one line.
function SUI.theme_swatches(t, size)
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  local cols = { t.bg, t.hp, t.hp_mid, t.hp_low, t.sp, t.enemy, t.cast, t.accent,
                 t.class[1], t.class[2], t.class[3], t.class[4], t.class[5], t.class[6] }
  for i, c in ipairs(cols) do
    local sx = x + (i - 1) * (size + 2)
    dl:rect_filled(sx, y, sx + size, y + size, c | 0xff000000, 2)
    dl:rect(sx, y, sx + size, y + size, 0xff000000, 2, 1)
  end
  ui.dummy(#cols * (size + 2), size)
end
