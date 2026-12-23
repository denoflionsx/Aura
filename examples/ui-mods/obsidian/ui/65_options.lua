-- The game's Options, in Obsidian's look: stands in for the Options menu (menu.replace "options")
-- with every setting its screens have (game.options: Controller, Vibration, Screen, Sound, Voice,
-- Text Window), each changed at once as its screen would (menu.act "option"): choices and on/off as
-- buttons, ranges with - and + (a click is the player's action: a slider's drag isn't). The game's own
-- Reset (back to the title) stays the game's: "Game's menu" shows its menu this once, and a page of
-- its own (Reset's questions) is the game's too. The data bar's Options opens it with no game menu at
-- all: options change then too (menu.can("option")).
-- API: game.options, menu.replace/release/close, menu.current, menu.act("option"), menu.can.

local replacing = false

local function set(o, value) O.act(o.label, "option", o.id, value) end

local LABEL, BUTTON = 200, 26

local function row(o, w)
  local s = O.s
  ui.push_id(o.id)
  local x, y = ui.cursor_pos()
  local sx, sy = ui.cursor_screen_pos()
  O.text(ui.draw_list(), sx + 6 * s, sy + 4 * s, O.C.text, O.fit(o.label, (LABEL - 12) * s, 14), 14)
  ui.set_cursor_pos(x + LABEL * s, y)
  local room = w - LABEL * s
  if o.kind == "range" then
    local h = BUTTON * s
    if O.button("##less", "-", h, h) and o.value > o.min then set(o, o.value - 1) end
    ui.same_line(0, 4 * s)
    ui.progress((o.value - o.min) / math.max(1, o.max - o.min), room - 2 * h - 8 * s, h, tostring(o.value), settings.accent, O.C.bg_dark)
    ui.same_line(0, 4 * s)
    if O.button("##more", "+", h, h) and o.value < o.max then set(o, o.value + 1) end
  else
    local toggle = o.kind == "toggle"
    local choices = toggle and { "On", "Off" } or o.choices or {}
    local each = (room - (#choices - 1) * 4 * s) / math.max(1, #choices)
    for i, name in ipairs(choices) do
      if i > 1 then ui.same_line(0, 4 * s) end
      local now = toggle and o.value == (i == 1) or o.value == i
      if O.button("##choice" .. i, O.fit(name, each - 8 * s), each, BUTTON * s, now) and not now then
        if toggle then set(o, i == 1) else set(o, i - 1) end -- (an index from 0)
      end
    end
  end
  ui.pop_id()
end

local function options_window(live)
  if O.sheet("Options", 600, 520, live and { live = true, close = function() O.open.options = false end } or nil) then
    local w, h = O.room()
    O.pane("options", w, h)
    w = ui.content_region_avail()
    local group = nil
    for _, o in ipairs(game.options or {}) do
      if o.group ~= group then
        group = o.group
        O.header(group)
      end
      row(o, w)
    end
    if #(game.options or {}) == 0 then ui.text_disabled("No save loaded.") end
    O.pane_end()
    if live then O.footer({}, { { "Close", function() O.open.options = false end } })
    else
      O.footer({ { "Game's menu", function() O.original = "options" end, "The game's own Options menu, Reset and all, this once" } },
        { { "Close", function() menu.close() end } })
    end
  end
  O.sheet_end()
end

on("frame", function()
  if not O.in_world() then return end
  local m = menu.current()
  -- Replaced on its first page; any other page of it (Reset's questions) is the game's.
  local want = settings.replace_options and O.original ~= "options" and not (m and m.id == "options" and m.page ~= "main")
  if want ~= replacing then
    if want then menu.replace("options") else menu.release("options") end
    replacing = want
  end
  if m and m.id == "options" then
    if replacing and O.menu_ok("options") then options_window(false) end
  elseif O.open.options and not m and menu.can("option") then
    options_window(true) -- (no game menu open: the options change anyway)
  end
end)

on("load", function() replacing = false end)
