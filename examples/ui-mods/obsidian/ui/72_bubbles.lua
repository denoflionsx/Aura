-- Speech bubbles in Obsidian's look: in place of the game's (hud.hide "speech_bubbles"), a dark
-- bubble with a tail where the game puts its own (game.bubbles' x, y, w, h), the speaker's name in
-- the accent colour (a party member's in their class colour), the line, fading as it runs out.
-- Every bubble that opens also goes into the combat log's window as a line (on "bubble").
-- API: game.bubbles (key, name, text, time, x/y/w/h), on("bubble"), hud.hide("speech_bubbles"),
-- the foreground draw list.

O.said = O.said or {} -- recent lines, for the combat log's "Said" tab

on("bubble", function(b)
  table.insert(O.said, 1, { name = b.name, text = b.text, t = ui.time() })
  while #O.said > 50 do table.remove(O.said) end
end)

local function draw_bubbles()
  local dl = ui.draw_list("foreground")
  local k = O.k()
  ui.push_font(settings.font, 14 * k) -- (the font the text is drawn and measured in)
  local function width(t, size) return ui.text_size(t) * size * k / ui.font_size() end
  for _, b in ipairs(game.bubbles) do
    if b.x then
      local a = math.min(1, b.time / 0.4)
      local w = math.max(width(b.text, 14), width(b.name, 12)) + 16 * k
      local h = 40 * k
      -- Over the game's own place: centred on it, its bottom where the game's tail would point.
      local cx = b.x + b.w / 2
      local x0, y1 = cx - w / 2, b.y + b.h
      local y0 = y1 - h
      dl:rect_filled(x0, y0, x0 + w, y1, O.alpha(O.C.bg, 0.92 * a), 6 * k)
      local c = O.find(b.key)
      local accent = c and O.name_color(c) or settings.accent
      dl:rect(x0, y0, x0 + w, y1, O.alpha(accent, 0.8 * a), 6 * k, 1.5)
      dl:triangle_filled(cx - 7 * k, y1, cx + 7 * k, y1, cx, y1 + 9 * k, O.alpha(O.C.bg, 0.92 * a))
      O.text(dl, x0 + 8 * k, y0 + 3 * k, O.alpha(accent, a), b.name, 12)
      O.text(dl, x0 + 8 * k, y0 + 18 * k, O.alpha(O.C.text, a), b.text, 14)
    end
  end
  ui.pop_font()
end

on("frame", function()
  if settings.bubbles and O.in_world() then
    hud.hide("speech_bubbles")
    draw_bubbles()
  else
    hud.show("speech_bubbles")
  end
end)
