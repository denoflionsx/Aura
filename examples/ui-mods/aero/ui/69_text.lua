-- The game handles typing, timing, choices and pad input. Clicks use the same actions.
settings.default{ dialogue = true }

local marks = {
  [utf8.codepoint("△")] = "triangle", [utf8.codepoint("○")] = "circle",
  [utf8.codepoint("□")] = "square", [utf8.codepoint("×")] = "cross",
}

local function line(dl, text, x, y, size)
  local start = 1
  for index, code in utf8.codes(text) do
    local button = marks[code]
    if button then
      local part = text:sub(start, index - 1)
      A.text(dl, x, y, A.C.text, part, size)
      x = x + A.width(part, size * A.s) + A.s
      x = x + A.pad_icon(dl, x, y, size * A.s, button) + A.s
      start = utf8.offset(text, 2, index)
    end
  end
  A.text(dl, x, y, A.C.text, text:sub(start), size)
end

local function bubbles()
  local dl, sc = ui.draw_list("background"), game.screen
  local s = A.k()
  A.s = s
  for _, b in ipairs(game.bubbles) do
    if b.x and b.text ~= "" then
      local w = A.width(b.text, 17 * s)
      local width = math.min(sc.w - 8 * s, w + 24 * s)
      local cx = b.x + b.w / 2
      local x = math.max(sc.x, math.min(cx - width / 2, sc.x + sc.w - width))
      local y = math.max(sc.y, math.min(b.y + b.h - 39 * s, sc.y + sc.h - 39 * s))
      local tail = math.max(x + 10 * s, math.min(x + width - 10 * s, cx))
      A.fade = math.min(1, b.time * 6)
      local color = game.player and b.key == game.player.key and 0xffff9b82 or A.C.cyan
      dl:triangle_filled(tail - 8 * s, y + 30 * s, tail + 8 * s, y + 30 * s, tail, y + 39 * s, A.alpha(color, A.fade))
      A.panel(dl, x, y, x + width, y + 32 * s)
      dl:rect(x, y, x + width, y + 32 * s, A.alpha(color, A.fade * 0.75), 6 * s, s)
      line(dl, b.text, x + 12 * s, y + 6 * s, 17 * math.min(1, (width - 24 * s) / math.max(1, w)))
    end
  end
  A.s, A.fade = 1, 1
end

local function draw(d)
  local title = "Aero: dialogue"
  local narration, notice = d.kind == "narration", d.kind == "notice"
  local s = math.min(A.k(title) * 1.3, game.screen.w / 752, game.screen.h / 310)
  local header = d.speaker or notice and "Notice"
  -- The tutorial puts instructions below the list and confirmations over it.
  local below = notice and game.tutorial and d.y and d.y > game.screen.y + game.screen.h / 2
  local centered = notice and not below
  local rows = math.max(#d.full, centered and 1 or 3)
  local units = 49 + rows * 28
  if below then s = math.min(s, d.h / units) end
  local width, height = 664 * s, units * s
  local x, y = A.at(0.5, centered and 0.44 or 0.955)
  ui.set_next_window_pos(x, below and d.y + d.h or y, "always", 0.5, centered and 0.5 or 1)
  ui.set_next_window_size(width, height, "always")
  local opts = { no_title = true, no_saved = true, no_scroll = true, no_resize = true, no_inputs = d.closing }
  if A.begin(title, opts, { scale = s, panel = false, fade = d.opacity }) then
    local dl = ui.draw_list()
    x, y = ui.window_pos()
    if not narration then
      ui.drag_header(30 * s)
      A.nine(dl, "frame", x, y, x + width, y + height, 26 * s)
      if header then A.text(dl, x + 30 * s, y + 3 * s, A.C.text, header, 21) end
    end
    local top, margin = y + 32 * s, 30 * s
    for index, text in ipairs(d.full) do
      local w = A.width(text, 23 * s)
      local size = 23 * math.min(1, (width - 2 * margin) / math.max(1, w))
      local left = (notice or narration) and math.max(margin, (width - w) / 2) or margin
      line(dl, d.text[index] or "", x + left, top + (index - 1) * 28 * s, size)
    end
    if d.kind == "choice" and d.choices then
      for index, text in ipairs(d.choices) do
        ui.set_cursor_pos(20 * s, (31 + index * 28) * s)
        local click, _, left, upper = A.row("##choice" .. index, width - 40 * s, 27 * s, index == d.selected)
        line(dl, text, left + 15 * s, upper + s, 21)
        if click then dialog.choose(index) end
      end
    else
      if d.waiting then
        local cx, cy = x + width / 2, y + height - (10 + math.sin(ui.time() * 5) * 2) * s
        for index, color in ipairs({ 0xff00526b, 0xff28dee7, 0xffbcffff }) do
          local r = (10 - index * 2) * s
          dl:triangle_filled(cx - r, cy - 3 * s, cx + r, cy - 3 * s, cx, cy + r, A.alpha(color, A.fade))
          cy = cy - 1.5 * s
        end
      end
      local next_y = (narration and 4 or 30) * s
      ui.set_cursor_pos(4 * s, next_y)
      if ui.invisible_button("##next", width - 8 * s, height - next_y - 4 * s) then dialog.next() end
    end
  end
  A.finish()
end

local last_help
on("frame", function()
  local m, d = menu.current(), game.dialog
  local covered = m and A.replaced[m.id]
  -- Registration starts with dialogue on the desktop. Leave its menu help in place.
  local desktop = game.mode == "desktop" and (not d or d.kind ~= "notice")
  local enabled = settings.dialogue and not game.book and (game.mode == "world" or desktop) and not A.interactions.original
  if enabled and game.mode == "world" then
    hud.hide("speech_bubbles")
    if not A.aura_open and game.bubbles and #game.bubbles > 0 then bubbles() end
  else
    hud.show("speech_bubbles")
  end
  if enabled or covered then hud.hide("message_window") else hud.show("message_window") end
  if not d then last_help = nil return end
  if covered then last_help = d.full[1] return end
  if not d.waiting and last_help and d.full[1] == last_help then return end
  last_help = nil
  if enabled and d.opacity > 0 and (#d.full > 0 or d.speaker or d.choices) then draw(d) end
end)
