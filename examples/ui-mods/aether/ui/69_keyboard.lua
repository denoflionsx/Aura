-- The on-screen keyboard's controls. Aura has its own on-screen keyboard
-- (the "Aura keyboard"): it opens for any text box chosen with a controller,
-- Aether's chat and settings boxes included, when the system has none (F4
-- switches keyboards). While it's up and a controller is in use, this shows
-- its buttons in a strip above it, as Aero does: D-pad to pick a key, Cross to
-- type, Square to erase, Triangle for a space, L3 for Shift, L1/R1 to move the
-- caret, Circle to cancel and Start when done.
--
-- ui.keyboard_bounds (mod level 4) gives where the keyboard is; on runtimes
-- without it there's nothing to show.

SUI.DEFAULTS.keyboard = { hints = true }
SUI.fill(settings, { keyboard = SUI.DEFAULTS.keyboard })

local TITLE = "Aether Keyboard controls"
SUI.register_window(TITLE, "Keyboard controls (above the on-screen keyboard)",
  { fixed = true, note = "Shown above Aura's on-screen keyboard while a controller types." })

local function bounds()
  if not ui.keyboard_bounds then return nil end
  local ok, x, y, w, h, modifier = pcall(ui.keyboard_bounds)
  if ok and x and w then return x, y, w, h, modifier end
  return nil
end

on("frame", function()
  if not (settings.global.enabled and settings.keyboard.hints) or SUI.free_hidden(TITLE) then return end
  local x, y, w, _, modifier = bounds()
  if not x then return end
  local dev = input.last_device and select(1, input.last_device())
  if dev ~= "pad" then return end
  local u = ui.scale()
  ui.set_next_window_pos(x, y - 6 * u, "always", 0, 1)
  ui.set_next_window_size(w, 0, "always")
  SUI.style_push(true)
  if ui.begin_window(TITLE, { no_title = true, no_inputs = true, no_move = true, no_resize = true,
      no_collapse = true, no_scrollbar = true, auto_resize = true }) then
    SUI.panel(4)
    local sub = settings.global.subtext_color
    SUI.glyph_text("{up}{down}{left}{right} Move   {cross} Type   {square} Erase   {triangle} Space", sub)
    SUI.glyph_text(("{l3} %s   {l1}{r1} Caret   {circle} Cancel   {start} Done"):format(tostring(modifier or "Shift")), sub)
  end
  ui.end_window()
  SUI.style_pop()
end)

function SUI.keyboard_page(f)
  SUI.edit.chk(f, "hints", "Show the controls above the on-screen keyboard (with a controller)")
  ui.text_disabled(ui.keyboard_bounds and "Aura's keyboard opens for a text box chosen with the controller."
    or "This runtime has no on-screen keyboard yet (it needs a newer Aura).")
end
