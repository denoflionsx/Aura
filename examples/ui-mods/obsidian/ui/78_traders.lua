-- The town's traders: whom the game drew for this visit (game.town_traders), in view or still to
-- come across, and what each offers Kite now. The list (the data bar's Traders in a town, or N)
-- finds a person or an item by name, with the one picked's offers beside it; "can pay" says whether the bag could
-- pay for it. Hovering an item tells about it. The trade itself is the game's: walk up and talk.
-- API: game.town_traders (offers, worth, wants, affordable, in_view, distance), input_text,
-- begin_list.

local search = ""

local function has(text)
  return text:lower():find(search:lower(), 1, true) ~= nil
end

-- The offers to list: all of a trader found by name, else those found by what's offered or wanted.
local function shown(t)
  local named, out = has(t.name), {}
  for _, o in ipairs(t.offers) do
    local hit = named or has(o.name)
    for _, w in ipairs(o.wants or {}) do hit = hit or has(w.name) end
    if hit and (o.affordable or not settings.traders_affordable) then out[#out + 1] = o end
  end
  return out, named
end

local at = nil -- the trader picked, by id

local function wants(o)
  local parts = {}
  for _, w in ipairs(o.wants) do parts[#parts + 1] = w.count .. " " .. w.name end
  return "for " .. table.concat(parts, ", ")
end

local function where(t)
  return t.in_view and string.format("in view, %.0f away", t.distance) or t.distance and string.format("%.0f away", t.distance) or "walking about"
end

local function window()
  if O.sheet("Town traders", 760, 480, { live = true, close = function() O.open.traders = false end }) then
    local s = O.s
    local x, y = ui.cursor_pos()
    local lw = 300 * s
    local w = ui.content_region_avail()
    ui.set_next_item_width(lw)
    local _
    _, search = ui.input_text("##search", search, 40, { hint = "Search a name or an item" })
    ui.set_cursor_pos(x + lw + 14 * s, y)
    local only = settings.traders_affordable
    if O.button("##afford", "Only what the bag can pay for", 230 * s, 25 * s, only) then settings.traders_affordable = not only end
    if ui.is_item_hovered() then ui.tooltip("Up to three kinds of items, as many as you have") end
    y = y + 32 * s
    ui.set_cursor_pos(x, y)
    local _, h = O.room()
    local list, n = {}, 0
    for _, t in ipairs(game.town_traders) do
      local offers, named = shown(t)
      if #offers > 0 or (named and not only) then list[#list + 1] = { t = t, offers = offers } end
      n = n + 1
    end
    table.sort(list, function(a, b)
      local ta, tb = a.t, b.t
      if ta.in_view ~= tb.in_view then return ta.in_view end
      if ta.name ~= tb.name then return ta.name < tb.name end
      return ta.id < tb.id
    end)
    local now
    for _, e in ipairs(list) do if e.t.id == at then now = e end end
    now = now or list[1]
    local picked = O.list("traders", list, lw, h, function(e, _, inner)
      return (O.row("##trader", inner, {
        h = 40 * s, label = e.t.name, color = e.t.in_view and settings.accent or nil, selected = now == e,
        sub = where(e.t), note = #e.offers .. (#e.offers == 1 and " offer" or " offers"),
      }))
    end, n == 0 and "Nobody is trading here." or "Nothing matches.", 43)
    now = picked or now
    if now then
      at = now.t.id
      local dw = w - lw - 14 * s
      ui.set_cursor_pos(x + lw + 14 * s, y)
      O.list("offers", settings.trader_offers and now.offers or {}, dw, h, function(o, _, inner)
        O.row("##offer", inner, {
          h = 40 * s, icon = O.item_icon(o), label = o.name .. (o.count > 1 and "  x" .. o.count or ""), dim = not o.affordable,
          sub = o.wants and O.fit(wants(o), inner - 60 * s, 11) or "worth " .. O.short(o.worth) .. " to them",
          note = o.affordable and "can pay" or nil, note_color = O.C.good,
        })
        if ui.is_item_hovered() then O.item_tooltip(o.category, o.id, o.count) end
        return false
      end, settings.trader_offers and "Nothing now." or "Offers are off in Obsidian's settings.", 43)
    end
    O.footer({}, { { "Close", function() O.open.traders = false end } })
    local wx, wy = ui.window_pos()
    local _, wh = ui.window_size()
    O.text(ui.draw_list(), wx + 10 * s, wy + wh - 30 * s, O.C.dim, n .. " here until you leave the town. To trade, walk up and talk.", 13)
  end
  O.sheet_end()
end

on("frame", function()
  if O.open.traders and O.in_world() and game.place.kind == "town" and not menu.current() and not O.talking() then window() end
end)
