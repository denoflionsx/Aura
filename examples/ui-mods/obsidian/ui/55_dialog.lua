-- The message window in Obsidian's look: stands in for the game's (hud.hide "message_window") with
-- what it says (game.dialog: the text as it types, the speaker, their face when they're in the
-- party, a question's choices). A click on it is OK (dialog.next: finishes the typing, the next
-- page, closes it); a question's choices are rows (dialog.choose). The game's own OK still
-- works. In event scenes too, as subtitles, unless that's turned off. Where the game hasn't given
-- the words (none yet), its own window shows. Narration (Kite's thoughts over black, no window: kind
-- "narration") shows as the game shows it, centred white lines with a page marker, in Obsidian's
-- font, no box; a click goes on.
-- API: game.dialog (text, full, speaker, speaker_key, waiting, choices, selected, kind, x/y/w/h),
-- dialog.next, dialog.choose, hud.hide("message_window").

local function wanted()
  local d = game.dialog
  if not settings.dialog or not d or not d.full or #d.full == 0 and not d.speaker then return nil end
  if game.mode ~= "world" then return nil end
  if game.book then return nil end -- (a Ryu Book's own lines, fitted to its pages)
  if game.cutscene and not settings.dialog_scenes then return nil end
  return d
end

-- The pad's button marks the game's text uses (its own font has them; Obsidian's doesn't), as words.
local MARKS = { ["\u{25B3}"] = "Triangle", ["\u{25CB}"] = "Circle", ["\u{25A1}"] = "Square", ["\u{00D7}"] = "Cross" }
local function words(text)
  for mark, name in pairs(MARKS) do text = text:gsub(mark, name) end
  return text
end

local function portrait_of(d)
  local c = d.speaker_key and O.find(d.speaker_key)
  return O.portrait(c)
end

-- One size and place whatever is said (three lines, as the game's box; longer pages grow it upwards).
local WIDTH = 640
local BOX = "Obsidian: dialog##box"
local function box_scale() return O.k(BOX) * math.max(1, math.min(game.screen.w / 1600, game.screen.h / 900) / ui.scale()) end

-- The top of the box with three lines under a name: what a window over it leaves free (05_sheet.lua).
function O.dialog_top()
  local _, y = O.at(0.5, 0.86)
  return y - 114 * box_scale()
end

local function dialog_window(d)
  local title = BOX
  local k = box_scale()
  local p = portrait_of(d)
  local face = p and 76 or 0
  local rows = math.max(3, #d.full)
  local head = (d.speaker or d.kind == "notice") and 24 or 0
  local height = 24 + math.max(head + rows * 22, face) + (d.choices and #d.choices * O.ROW + 4 or 0)
  local x, y = O.at(0.5, 0.86)
  ui.set_next_window_pos(x - WIDTH * k / 2, y - height * k, "always")
  ui.set_next_window_size(WIDTH * k, height * k, "always")
  if O.begin(title, { no_title = true, no_resize = true, no_scroll = true, no_saved = true }, 16, 12, k) then
    local s = O.s
    local dl = ui.draw_list()
    local wx, wy = ui.window_pos()
    local left, top = wx + 12 * s, wy + 12 * s
    if p then
      O.panel(dl, left, top, left + face * s, top + face * s)
      dl:game_image(p.file, p.texture, left + 2, top + 2, left + face * s - 2, top + face * s - 2, nil, p.u0, p.v0, p.u1, p.v1)
      left = left + (face + 14) * s
    end
    if head > 0 then
      O.text(dl, left, top - 2 * s, d.speaker and settings.accent or O.C.dim, d.speaker or "Notice", 16)
      top = top + head * s
    end
    -- The text as typed; a line too wide for the box is drawn smaller.
    local room = wx + (WIDTH - 12) * s - left
    for i, full in ipairs(d.full) do
      local size = 16 * math.min(1, room / math.max(1, ui.text_size(words(full)) * 16 * s / ui.font_size()))
      O.text(dl, left, top + (i - 1) * 22 * s, O.C.text, words(d.text[i] or ""), size)
    end
    if d.choices then
      ui.set_cursor_pos(left - wx, top - wy + rows * 22 * s + 2 * s)
      for i, c in ipairs(d.choices) do
        ui.set_cursor_pos(left - wx, top - wy + rows * 22 * s + 2 * s + (i - 1) * O.ROW * s)
        if O.row("##choice" .. i, room, { label = c, selected = i == d.selected }) then O.step("Dialog", dialog.choose(i)) end
      end
    else
      -- Waiting for OK: a blinking marker at the end.
      if d.waiting and math.floor(ui.time() * 2.5) % 2 == 0 then
        local mx, my = wx + (WIDTH - 20) * s, wy + (height - 9) * s
        dl:triangle_filled(mx - 6 * s, my - 8 * s, mx + 6 * s, my - 8 * s, mx, my, settings.accent)
      end
      -- The click that goes on: anywhere on the box (the player's click: dialog.next).
      ui.set_cursor_pos(0, 0)
      if ui.invisible_button("##next", WIDTH * s, height * s) then O.step("Dialog", dialog.next()) end
    end
  end
  O.finish()
end

-- Narration: centred over the picture (where the game drew its lines, when it says), and the whole
-- picture a click to go on.
local function narration(d)
  local title = "Obsidian: narration"
  local sc = game.screen
  ui.set_next_window_pos(sc.x, sc.y, "always")
  ui.set_next_window_size(sc.w, sc.h, "always")
  if O.begin(title, { no_title = true, no_background = true, no_scrollbar = true, no_move = true, no_resize = true }, 16) then
    local s = O.s
    local dl = ui.draw_list("window")
    local lh = 24 * s
    local cx = sc.x + sc.w / 2
    local cy = d.y and (d.y + d.h / 2) or (sc.y + sc.h * 0.5)
    local top = cy - #d.full * lh / 2
    for i = 1, #d.full do
      O.text(dl, cx, top + (i - 1) * lh, O.C.text, words(d.text[i] or ""), 17, "center")
    end
    ui.set_cursor_pos(0, 0)
    if ui.invisible_button("##next", sc.w, sc.h) then
      local ok, why = dialog.next()
      if not ok then O.toast("Dialog: " .. why, O.C.bad) end
    end
    if d.waiting and math.floor(ui.time() * 2.5) % 2 == 0 then
      local my = top + #d.full * lh + 14 * s
      dl:triangle_filled(cx - 7 * s, my, cx + 7 * s, my, cx, my + 9 * s, settings.accent)
    end
  end
  O.finish()
end

local help = nil -- the line a menu's window covers

on("frame", function()
  local d = wanted()
  if not d then
    help = nil
    -- (a menu's window is up: its help line's empty box isn't wanted either)
    if O.covered() then hud.hide("message_window") else hud.show("message_window") end
    return
  end
  hud.hide("message_window")
  -- (a question's own window, 73_questions, has the words of the notice under it)
  if d.kind ~= "narration" and O.asking(menu.current()) then return end
  -- A menu's own help line ("Select a skill that can be used.") uses the same box: with a window of
  -- this mod's in the menu's place it says nothing the window doesn't, and isn't left behind for a
  -- moment as the menu goes.
  if not game.tutorial and not O.talking() and not d.speaker_key and (O.covered() or help and d.full[1] == help) then help = d.full[1] return end
  help = nil
  if d.kind == "narration" then narration(d) else dialog_window(d) end
end)
