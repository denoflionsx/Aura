-- Its font. Nine free fonts ship in ui/fonts (see fonts/README.md
-- for each one's licence); Aether uses one of them, regular or bold, or the
-- game's own font, for everything it draws.

SUI.FONT_FAMILIES = {
  { name = "The game's font" },
  { name = "Noto Sans", regular = "fonts/noto-sans/NotoSans-Regular.ttf", bold = "fonts/noto-sans/NotoSans-Bold.ttf" },
  { name = "Open Sans", regular = "fonts/open-sans/OpenSans-Regular.ttf", bold = "fonts/open-sans/OpenSans-Bold.ttf" },
  { name = "DejaVu Sans", regular = "fonts/dejavu-sans/DejaVuSans.ttf", bold = "fonts/dejavu-sans/DejaVuSans-Bold.ttf" },
  { name = "Liberation Sans", regular = "fonts/liberation-sans/LiberationSans-Regular.ttf", bold = "fonts/liberation-sans/LiberationSans-Bold.ttf" },
  { name = "Red Hat Display", regular = "fonts/red-hat-display/RedHatDisplay-Regular.otf", bold = "fonts/red-hat-display/RedHatDisplay-Bold.otf" },
  { name = "Cantarell", regular = "fonts/cantarell/Cantarell-Regular.otf", bold = "fonts/cantarell/Cantarell-Bold.otf" },
  { name = "Comfortaa (rounded)", regular = "fonts/comfortaa/Comfortaa-Regular.otf", bold = "fonts/comfortaa/Comfortaa-Bold.otf" },
  { name = "Hack (monospaced)", regular = "fonts/hack/Hack-Regular.ttf", bold = "fonts/hack/Hack-Bold.ttf" },
  { name = "Source Code Pro (monospaced)", regular = "fonts/source-code-pro/SourceCodePro-Regular.otf", bold = "fonts/source-code-pro/SourceCodePro-Bold.otf" },
}

-- One font for everything Aether draws (settings.font): its windows, the
-- game menus it stands in for, the dialog box, popups, bubbles and the text
-- over characters. Saved setups with a font per kind of text take the one
-- they had for plain text.
if not settings.font then
  local t = settings.fonts and settings.fonts.text
  settings.font = { family = t and t.family or 1, bold = t and t.bold or false }
end
SUI.DEFAULTS.font = { family = 1, bold = false }
SUI.fill(settings, { font = SUI.DEFAULTS.font })
local SAMPLE = "Kite  Lv 24   240 / 300   Bursting Hidden Holy Ground   312!"

-- The fonts the runtime loaded for this mod, by name (nil: it can't load fonts).
local loaded
local function available()
  if loaded == nil and ui.fonts then
    loaded = {}
    for _, n in ipairs(ui.fonts() or {}) do loaded[n] = true end
  end
  return loaded
end

function SUI.fonts_supported() return ui.push_font ~= nil and available() ~= nil end

-- The font file, or nil for the game's own (or when the runtime hasn't it).
function SUI.font_file()
  local r = settings.font
  local fam = SUI.FONT_FAMILIES[r.family or 1]
  if not fam or not fam.regular or not ui.push_font then return nil end
  local file = r.bold and fam.bold or fam.regular
  local have = available()
  if have and not have[file] then return nil end
  return file
end

-- Runs fn with Aether's font current (ui.text, widgets, ui.text_size and
-- draw lists' text all use it). Takes an old kind-of-text name first too,
-- which no longer matters. Returns what fn returns.
local depth = 0
function SUI.with_font(a, b, ...)
  local fn = type(a) == "function" and a or b
  local file = depth == 0 and SUI.font_file() or nil
  if not file then return fn(...) end
  ui.push_font(file)
  depth = depth + 1
  local ok, r1, r2, r3 = pcall(fn, ...)
  depth = depth - 1
  ui.pop_font()
  if not ok then error(r1, 0) end
  return r1, r2, r3
end

-- Every frame handler Aether registers runs in its font: whatever it draws
-- (a window, a menu, a draw list's text) uses it, with nothing to remember.
local base_on = on
on = function(event, fn, ...)
  if event == "frame" and type(fn) == "function" then
    return base_on(event, function(...) return SUI.with_font(fn, ...) end, ...)
  end
  return base_on(event, fn, ...)
end

-- The Appearance page's Font section.
function SUI.fonts_section()
  if not SUI.fonts_supported() then
    ui.text_colored(0xffff8060, "The runtime can't load a mod's fonts yet: everything uses the game's font.")
  end
  local names = {}
  for i, f in ipairs(SUI.FONT_FAMILIES) do names[i] = f.name end
  local r = settings.font
  ui.set_next_item_width(260 * ui.scale())
  local c, v = ui.combo("Font##sui", r.family, names); if c then r.family = v end
  if r.family > 1 then
    ui.same_line()
    local c2, v2 = ui.checkbox("Bold##suifont", r.bold); if c2 then r.bold = v2 end
  end
  ui.text_disabled(SAMPLE)
end
