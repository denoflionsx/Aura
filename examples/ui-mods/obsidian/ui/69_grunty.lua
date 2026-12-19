-- Feeding the Grunty, in Obsidian's look: while the breeder's feeding list is open (game.grunty),
-- the Grunty's level and traits as bars, and the foods Kite has with what each does; pick one and
-- how many, a click asks, then feeds it (menu.act "grunty_feed"). How it takes it comes after, as
-- dialogs.
-- API: game.grunty (level, eaten, traits, foods, effects), menu.act("grunty_feed").

local TRAITS = { "size", "smell", "crooked", "cruel", "iq", "pure" }
local NAMES = { size = "Size", smell = "Smell", crooked = "Crooked", cruel = "Cruel", iq = "IQ", pure = "Pure" }
local picked, count, asking = nil, 1, false

local function grunty_window(g)
  local title = "Grunty"
  local x, y = O.at(0.03, 0.08)
  ui.set_next_window_pos(x, y, "first")
  ui.set_next_window_size(360 * O.k(title), 440 * O.k(title), "first")
  if O.begin(title, { no_collapse = true }) then
    local s = O.s
    ui.text_colored(settings.accent, g.name)
    ui.same_line()
    ui.text_disabled("Lv " .. g.level .. ", " .. g.eaten .. " foods eaten")
    for _, t in ipairs(TRAITS) do
      local v = g.traits[t]
      local gain = picked and picked.effects[t] * count or 0
      ui.text(NAMES[t])
      ui.same_line(80 * s)
      ui.progress(math.min(1, v / 100), 180 * s, 17 * s, tostring(v) .. (gain ~= 0 and string.format(" (%+d)", gain) or ""),
        gain > 0 and O.C.good or gain < 0 and O.C.bad or settings.accent, O.C.bg_dark)
    end
    O.header("Foods")
    if ui.begin_child("##foods", 0, -60 * s) then
      for _, f in ipairs(g.foods) do
        ui.push_id(f.id)
        local fx = {}
        for _, t in ipairs(TRAITS) do if f.effects[t] ~= 0 then fx[#fx + 1] = string.format("%s %+d", NAMES[t], f.effects[t]) end end
        if ui.selectable(f.name .. "  x" .. f.count, picked and picked.id == f.id) then picked = f; count = 1; asking = false end
        if ui.is_item_hovered() then ui.tooltip(#fx > 0 and table.concat(fx, ", ") or "No effect") end
        ui.pop_id()
      end
    end
    ui.end_child()
    if picked then
      local _
      ui.set_next_item_width(120 * s)
      _, count = ui.slider_int("How many", count, 1, math.max(1, picked.count))
      if asking then
        ui.text_colored(O.C.gold, "Feed " .. count .. " " .. picked.name .. "?")
        ui.same_line()
        if ui.small_button("Yes") then
          local ok, why = menu.act("grunty_feed", picked, count)
          if not ok then O.toast("Grunty: " .. why, O.C.bad) end
          picked, asking = nil, false
        end
        ui.same_line()
        if ui.small_button("No") then asking = false end
      elseif O.button("##feed", "Feed", 90 * s, 22 * s) then
        asking = true
      end
    end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() or not settings.grunty then return end
  if game.grunty then grunty_window(game.grunty); O.menu_window("breeder") else picked, asking = nil, false end
end)
