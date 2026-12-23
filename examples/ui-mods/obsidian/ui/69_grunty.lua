-- Feeding the Grunty, in Obsidian's look: while the breeder's feeding list is open (game.grunty), the
-- foods Kite has on the left; on the right the Grunty's level and traits as bars, with what the food
-- picked would add, how many, and Feed, which asks in the footer first (menu.act "grunty_feed"). How it
-- takes it comes after, as dialogs.
-- API: game.grunty (level, eaten, traits, foods, effects), menu.act("grunty_feed").

local TRAITS = { "size", "smell", "crooked", "cruel", "iq", "pure" }
local NAMES = { size = "Size", smell = "Smell", crooked = "Crooked", cruel = "Cruel", iq = "IQ", pure = "Pure" }
local picked, count = nil, 1

local function grunty_window(g)
  if O.sheet("Grunty", 660, 420) then
    local s = O.s
    ui.text_colored(settings.accent, g.name)
    ui.same_line()
    ui.text_colored(O.C.dim, "Lv " .. g.level .. ", " .. g.eaten .. " foods eaten")
    local x, y = ui.cursor_pos()
    local w, h = O.room()
    local lw = 300 * s
    local dw = w - lw - 14 * s
    local at
    for _, f in ipairs(g.foods) do if f.id == picked then at = f end end
    at = at or g.foods[1]
    local new, by_keys = O.list("foods", g.foods, lw, h, function(f, _, inner)
      return (O.row("##food", inner, { icon = "item_15", label = f.name, note = "x" .. f.count, selected = at and at.id == f.id }))
    end, "Kite has no food for it.")
    if new and new ~= at then at, count = new, 1; O.unask() end
    picked = at and at.id
    ui.set_cursor_pos(x + lw + 14 * s, y)
    ui.begin_group(dw)
    for _, t in ipairs(TRAITS) do
      local v = g.traits[t]
      local gain = at and at.effects[t] * count or 0
      ui.text(NAMES[t])
      ui.same_line(lw + 100 * s)
      ui.progress(math.min(1, v / 100), dw - 76 * s, 20 * s, tostring(v) .. (gain ~= 0 and string.format("  (%+d)", gain) or ""),
        gain > 0 and O.C.good or gain < 0 and O.C.bad or settings.accent, O.C.bg_dark)
    end
    if at then
      ui.set_cursor_pos(x + lw + 14 * s, y + h - 60 * s)
      count = O.stepper("food", count, at.count, dw)
      if by_keys then ui.focus_next() end
      if O.button("##feed", "Feed " .. count .. " " .. at.name, dw, 28 * s, true) then
        O.ask("Feed it " .. count .. " " .. at.name .. "?", "Feed", function() O.act("Grunty", "grunty_feed", at, count) end)
      end
    end
    ui.end_group()
    O.menu_footer("breeder")
  end
  O.sheet_end()
end

on("frame", function()
  if not game.grunty then picked = nil return end
  if settings.grunty and O.menu_ok("breeder") then grunty_window(game.grunty); O.menu_window("breeder") end
end)
