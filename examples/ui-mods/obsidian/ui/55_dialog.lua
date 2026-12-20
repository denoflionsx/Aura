-- The message window in Obsidian's look: stands in for the game's (hud.hide "message_window") with
-- what it says (game.dialog: the text as it types, the speaker, their face when they're in the
-- party, a question's choices). A click on it is OK (dialog.next: finishes the typing, the next
-- page, closes it); a question's choices are buttons (dialog.choose). The game's own OK still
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

local function dialog_window(d)
  local title = "Obsidian: dialog"
  local sc = game.screen
  local x, y = O.at(0.5, 0.86)
  ui.set_next_window_pos(x, y, "first", 0.5, 1)
  ui.set_next_window_size(560 * O.k(title), 0, "first")
  if O.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true }, 16) then
    local s = O.s
    local dl = ui.draw_list()
    local p = portrait_of(d)
    if p then
      local px, py = ui.cursor_screen_pos()
      local size = 64 * s
      ui.dummy(size, size)
      O.panel(dl, px, py, px + size, py + size)
      dl:game_image(p.file, p.texture, px + 2, py + 2, px + size - 2, py + size - 2, nil, p.u0, p.v0, p.u1, p.v1)
      ui.same_line()
    end
    ui.begin_group()
    if d.speaker then
      ui.push_font(settings.font, 15 * s)
      ui.text_colored(settings.accent, d.speaker)
      ui.pop_font()
    elseif d.kind == "notice" then
      ui.text_colored(O.C.dim, "Notice")
    end
    -- The text as typed, each line as wide as its whole (so the window doesn't grow while it types).
    local tx, ty = ui.cursor_screen_pos()
    local lh = 20 * s
    local widest = 0
    for i, full in ipairs(d.full) do
      widest = math.max(widest, ui.text_size(words(full)))
      O.text(dl, tx, ty + (i - 1) * lh, O.C.text, words(d.text[i] or ""), 16)
    end
    local area_w = math.max(widest, 360 * s)
    local area_h = math.max(3, #d.full) * lh -- (three lines always, as the game's box: it doesn't jump)
    -- The click that goes on: over the text (the player's click: dialog.next).
    if ui.invisible_button("##next", area_w, area_h) then
      local ok, why = dialog.next()
      if not ok then O.toast("Dialog: " .. why, O.C.bad) end
    end
    if ui.is_item_hovered() and d.waiting then ui.tooltip("Click to go on") end
    -- Waiting for OK: a blinking marker at the end.
    if d.waiting and not d.choices and math.floor(ui.time() * 2.5) % 2 == 0 then
      local mx, my = tx + area_w - 10 * s, ty + area_h - 4 * s
      dl:triangle_filled(mx - 6 * s, my - 8 * s, mx + 6 * s, my - 8 * s, mx, my, settings.accent)
    end
    if d.choices then
      for i, c in ipairs(d.choices) do
        if i > 1 then ui.same_line() end
        if O.button("##choice" .. i, c, 110 * s, 24 * s, i == d.selected) then
          local ok, why = dialog.choose(i)
          if not ok then O.toast("Dialog: " .. why, O.C.bad) end
        end
      end
    end
    ui.end_group()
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

on("frame", function()
  local d = wanted()
  -- (a question's own window, 73_questions, has the words of the notice under it)
  if d and d.kind ~= "narration" and O.asking(menu.current()) then
    hud.hide("message_window")
  elseif d then
    hud.hide("message_window")
    if d.kind == "narration" then narration(d) else dialog_window(d) end
  else
    hud.show("message_window")
  end
end)
