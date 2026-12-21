-- The town's traders: whom the game drew for this visit (game.town_traders), in view or still to
-- come across, and what each offers Kite now. The list (the data bar's Traders in a town, or N)
-- finds a person or an item by name; an offer's colour and "can afford" say whether the bag could
-- pay for it. Hovering an item tells about it. The trade itself is the game's: walk up and talk.
-- API: game.town_traders (offers, worth, wants, affordable, in_view, distance), input_text,
-- begin_child, checkbox, selectable.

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

local function price(o)
  if not o.wants then return O.short(o.worth) end
  local parts = {}
  for _, w in ipairs(o.wants) do parts[#parts + 1] = w.count .. " " .. w.name end
  return "for " .. table.concat(parts, ", ")
end

local function trader(t, offers)
  ui.push_id(t.id)
  ui.text_colored(t.in_view and settings.accent or O.C.text, t.name)
  ui.same_line()
  ui.text_colored(t.in_view and O.C.good or O.C.dim, t.in_view and string.format("in view, %.0f away", t.distance) or t.distance and string.format("%.0f away", t.distance) or "walking about")
  if settings.trader_offers then
    for i, o in ipairs(offers) do
      ui.push_id(i)
      ui.dummy(8 * O.s, 1)
      ui.same_line()
      O.icon_item(O.item_icon(o), 16 * O.s)
      ui.same_line()
      ui.push_style_color("text", o.affordable and O.C.text or O.C.dim)
      ui.selectable(o.name .. (o.count > 1 and "  x" .. o.count or "") .. "   " .. price(o))
      ui.pop_style_color()
      if ui.is_item_hovered() then O.item_tooltip(o.category, o.id, o.count) end
      ui.pop_id()
    end
  end
  ui.spacing()
  ui.pop_id()
end

local function window()
  local title = "Town traders"
  local x, y = O.at(0.5, 0.45)
  ui.set_next_window_pos(x, y, "first", 0.5, 0.5)
  ui.set_next_window_size(400 * O.k(title), 440 * O.k(title), "first")
  if O.begin(title, { no_collapse = true }) then
    local _
    ui.set_next_item_width(200 * O.s)
    _, search = ui.input_text("##search", search, 40, { hint = "Search a name or an item" })
    ui.same_line()
    local c, v = ui.checkbox("Can afford", settings.traders_affordable)
    if c then settings.traders_affordable = v end
    if ui.is_item_hovered() then ui.tooltip("Only what your bag could pay for: up to three kinds of items, as many as you have") end
    ui.begin_child("##traders", 0, -28 * O.s)
    local list, n = {}, 0
    for _, t in ipairs(game.town_traders) do
      local offers, named = shown(t)
      if #offers > 0 or (named and not settings.traders_affordable) then list[#list + 1] = { t, offers } end
      n = n + 1
    end
    table.sort(list, function(a, b)
      local ta, tb = a[1], b[1]
      if ta.in_view ~= tb.in_view then return ta.in_view end
      if ta.name ~= tb.name then return ta.name < tb.name end
      return ta.id < tb.id
    end)
    for _, e in ipairs(list) do trader(e[1], e[2]) end
    if #list == 0 then ui.text_colored(O.C.dim, n == 0 and "Nobody is trading here." or "Nothing matches.") end
    ui.end_child()
    if ui.small_button("Close") then O.open.traders = false end
    ui.same_line()
    ui.text_colored(O.C.dim, n .. " in town until you leave it")
  end
  O.finish()
end

on("frame", function()
  if O.open.traders and O.in_world() and game.place.kind == "town" then window() end
end)
