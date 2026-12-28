-- The first-run setup. On the first load (settings.setup_done false)
-- a short guide asks for a preset, a theme, a size, the buttons and the kind
-- of hotbar, then shows where everything is. "Run the setup again" (General page, or the menu bar) brings
-- it back.

local STEPS = { "Welcome", "Layout", "Theme", "Size", "Buttons", "Hotbar", "Done" }
local step = 1
local preset = 2   -- Minimal

local function finish() settings.setup_done = true; step = 1 end

local function welcome()
  ui.text_wrapped("Aether replaces the game's HUD with frames, bars and windows you can move, size and colour as you like.")
  ui.spacing()
  ui.text_wrapped("This takes six short steps. Everything here can be changed later in the configuration window.")
end

local function layout()
  ui.text("Which windows to start with?")
  ui.spacing()
  for i, p in ipairs(SUI.PRESETS) do
    if ui.radio_button(p.name .. "##preset", preset == i) then preset = i end
    ui.indent(); ui.text_disabled(p.about); ui.unindent()
  end
end

local function theme()
  ui.text("Pick a colour scheme:")
  ui.spacing()
  local _, h = ui.content_region_avail()
  if ui.begin_child("themes", 0, h - 40 * ui.scale(), false) then
    for i, t in ipairs(SUI.THEMES) do
      ui.push_id(i)
      if ui.selectable(t.name, settings.theme == i) then SUI.apply_theme(i) end
      SUI.theme_swatches(t, 12 * ui.scale())
      ui.pop_id()
    end
  end
  ui.end_child()
end

local function size()
  local g = settings.global
  ui.text("How big should it be?")
  ui.spacing()
  local c, v = ui.slider("Overall size", g.scale, 0.5, 2.5, "%.2f"); if c then g.scale = v end
  local c2, v2 = ui.slider("Text size", g.font_scale, 0.5, 2.0, "%.2f"); if c2 then g.font_scale = v2 end
  ui.text_disabled("The windows behind this one change as you drag.")
end

local function buttons()
  local g = settings.global
  ui.text("Which buttons do you play with?")
  ui.text_disabled("Menus and the tutorial show the buttons they ask for this way.")
  ui.spacing()
  for i, name in ipairs(SUI.GLYPH_STYLES) do
    if ui.radio_button(name .. "##glyphs", (g.glyphs or 1) == i) then g.glyphs = i end
  end
  ui.spacing()
  SUI.glyph_samples()
end

-- The hotbar step's pictures: what each kind looks like, in the colour
-- scheme chosen. Drawn at the cursor; they take their space.
local function slot(dl, x, y, s, filled)
  local g = settings.global
  dl:rect_filled(x, y, x + s, y + s, SUI.c(g.bar_bg), g.rounding * 0.5)
  if filled then
    dl:rect_filled(x + 3, y + 3, x + s - 3, y + s - 3, SUI.c((g.target_color & 0xffffff) | 0x58000000), g.rounding * 0.4)
  end
  dl:rect(x, y, x + s, y + s, SUI.c((g.subtext_color & 0xffffff) | 0x90000000), g.rounding * 0.5, 1)
end

-- A row of ten slots, keys 1 to 0.
local function traditional_example()
  local u, g = ui.scale(), settings.global
  local s, gap = 24 * u, 3 * u
  local ox, oy = ui.cursor_screen_pos()
  local dl = ui.draw_list("window")
  for i = 1, 10 do
    local x = ox + (i - 1) * (s + gap)
    slot(dl, x, oy, s, i <= 7)
    SUI.label(dl, x + 3 * u, oy + 2 * u, tostring(i % 10), g.text_color, 11 * u)
  end
  ui.dummy(10 * (s + gap) - gap, s)
  ui.text_disabled("Keys 1 to 0, or a click. A controller uses its own buttons for these.")
end

-- Each trigger's eight slots, as two diamonds: the D-pad's and the face buttons'.
local DIAMOND = { { 0, 1 }, { 1, 0 }, { 2, 1 }, { 1, 2 } }   -- left, up, right, down
local SIDES = { { "l2", { "left", "up", "right", "down" } }, { "r2", { "square", "triangle", "circle", "cross" } } }
local function crossbar_example()
  local u = ui.scale()
  local s, p, gap = 20 * u, 22 * u, 10 * u
  local glyph, label = 13 * u, 15 * u
  local ox, oy = ui.cursor_screen_pos()
  local dl = ui.draw_list("window")
  local dw = 3 * p - (p - s)          -- one diamond's width
  local side_w = 2 * dw + gap
  for side, trig in ipairs({ SUI.crossbar_swap("l2"), SUI.crossbar_swap("r2") }) do
    local sx = ox + (side - 1) * (side_w + 3 * gap)
    -- (the trigger held, over the middle of its side)
    SUI.pad_glyph(dl, sx + side_w / 2 - label / 2, oy, label, trig)
    for d, sd in ipairs(SIDES) do
      local dx = sx + (d - 1) * (dw + gap)
      for n, pl in ipairs(DIAMOND) do
        local x, y = dx + pl[1] * p, oy + label + 4 * u + pl[2] * p
        slot(dl, x, y, s, side == 1 or n % 2 == 0)
        SUI.pad_glyph(dl, x + (s - glyph) / 2, y + (s - glyph) / 2, glyph, sd[2][n])
      end
    end
  end
  ui.dummy(2 * side_w + 3 * gap, label + 4 * u + 3 * p - (p - s))
  SUI.glyph_text("Hold " .. SUI.crossbar_hint() .. ", then the D-pad or a face button: up to 64 slots.", settings.global.subtext_color)
end

local function hotbar()
  local f = settings.crossbar
  ui.text("Which hotbar?")
  ui.spacing()
  if ui.radio_button("Traditional##hotbar", not f.enabled) then f.enabled = false end
  ui.indent(); traditional_example(); ui.unindent()
  ui.spacing(); ui.separator(); ui.spacing()
  if not SUI.crossbar_can() then
    ui.text_disabled("Crossbar (controller): needs a newer Aura.")
    ui.indent(); crossbar_example(); ui.unindent()
    return
  end
  if ui.radio_button("Crossbar (for a controller)##hotbar", f.enabled == true) then f.enabled = true end
  ui.indent()
  crossbar_example()
  ui.text_disabled("It takes the hotbar's place while you play with a controller; the mouse and keys keep the traditional one.")
  ui.unindent()
end

local function done()
  ui.text("You're set. Where things are:")
  ui.spacing()
  ui.bullet_text("Ctrl+F6: move windows. Drag them; the mouse wheel over one sizes it.")
  ui.bullet_text("The overlay's menu bar (the ` key): Aether's configuration.")
  if SUI.crossbar_on() then
    ui.bullet_text("With a controller, hold " .. SUI.crossbar_hint():gsub("[{}]", ""):upper():gsub("OR", "or"):gsub("BOTH", "both") .. " and press the D-pad or a face button: skills and items.")
  end
  ui.bullet_text("Profiles: save setups, and switch them by town, field, dungeon or battle.")
  ui.bullet_text("Ctrl+F5: reload Aether after changing its files.")
end

local BODY = { welcome, layout, theme, size, buttons, hotbar, done }
SUI.SETUP_STEPS, SUI.SETUP_BODY = STEPS, BODY   -- (for the checks)

SUI.register_window("Welcome to Aether", "Welcome (first setup)", { fixed = true, note = "Opens once, in the middle, until the setup is finished." })
on("frame", function()
  if settings.setup_done or SUI.aura_open or not settings.global.enabled or SUI.free_hidden("Welcome to Aether") then return end
  local u = ui.scale()
  local dw, dh = ui.display_size()
  ui.set_next_window_size(500 * u, 420 * u, "appearing")
  ui.set_next_window_pos(dw / 2, dh / 2, "appearing", 0.5, 0.5)
  if SUI.begin_free("Welcome to Aether", { no_collapse = true, no_saved = true }) then
    ui.text_disabled(string.format("Step %d of %d: %s", step, #STEPS, STEPS[step]))
    ui.separator()
    local _, h = ui.content_region_avail()
    if ui.begin_child("body", 0, h - 34 * u, false) then BODY[step]() end
    ui.end_child()
    ui.separator()
    if step > 1 and ui.button("Back") then step = step - 1 end
    if step > 1 then ui.same_line() end
    if step < #STEPS then
      if ui.button(step == 1 and "Start" or "Next") then
        if step == 2 then SUI.apply_preset(preset) end
        step = step + 1
      end
      ui.same_line()
      if ui.button("Skip the setup") then finish() end
    elseif ui.button("Finish") then
      finish()
    end
  end
  SUI.end_free()
end)
