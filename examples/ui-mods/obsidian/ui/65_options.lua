-- The game's Options, in Obsidian's look: stands in for the Options menu (menu.replace "options")
-- with every setting its screens have (game.options: Controller, Vibration, Screen, Sound, Voice,
-- Text Window), each changed at once as its screen would (menu.act "option"). Choices and on/off
-- settings are clicks; ranges step with - and + (a click is the player's action: a slider's drag
-- isn't). The game's own Reset (back to the title) stays the game's: "Game's menu" gives the menu
-- back (menu.release), and a page of its own (Reset's questions) is the game's too. The data bar's
-- Options opens it with no game menu at all: options change then too (menu.can("option")).
-- API: game.options, menu.replace/release/close, menu.current, menu.act("option"), menu.can.

local replacing = false

local function set(o, value)
  local ok, why = menu.act("option", o.id, value)
  if not ok then O.toast(o.label .. ": " .. why, O.C.bad) end
end

local function row(o)
  local s = O.s
  ui.push_id(o.id)
  ui.text(o.label)
  ui.same_line(170 * s)
  if o.kind == "choice" then
    for i, name in ipairs(o.choices or {}) do
      if i > 1 then ui.same_line() end
      if ui.selectable(name, i == o.value) and i ~= o.value then set(o, i - 1) end -- (an index from 0)
    end
  elseif o.kind == "toggle" then
    if ui.selectable("On", o.value) and not o.value then set(o, true) end
    ui.same_line()
    if ui.selectable("Off", not o.value) and o.value then set(o, false) end
  else
    if ui.small_button("-") and o.value > o.min then set(o, o.value - 1) end
    ui.same_line()
    ui.progress((o.value - o.min) / math.max(1, o.max - o.min), 150 * s, 0, tostring(o.value), settings.accent, O.C.bg_dark)
    ui.same_line()
    if ui.small_button("+") and o.value < o.max then set(o, o.value + 1) end
  end
  ui.pop_id()
end

local function options_window(standalone)
  local title = "Options"
  local x, y = O.at(0.5, 0.45)
  ui.set_next_window_pos(x, y, "first", 0.5, 0.5)
  if O.begin(title, { no_collapse = true, auto_resize = true }) then
    local s = O.s
    local group = nil
    for _, o in ipairs(game.options or {}) do
      if o.group ~= group then
        group = o.group
        O.header(group)
      end
      row(o)
    end
    if #(game.options or {}) == 0 then ui.text_disabled("No save loaded.") end
    ui.separator()
    if not standalone then
      if O.button("##release", "Game's menu", 110 * s, 22 * s) then
        settings.replace_options = false
        menu.release("options")
      end
      if ui.is_item_hovered() then ui.tooltip("The game's own Options menu, Reset and all (Obsidian's settings turn this back on)") end
      ui.same_line()
    end
    if O.button("##close", "Close", 80 * s, 22 * s) then
      if standalone then O.open.options = false else menu.close() end
    end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() then return end
  local m = menu.current()
  -- Replaced on its first page; any other page of it (Reset's questions) is the game's.
  local want = settings.replace_options and not (m and m.id == "options" and m.page ~= "main")
  if want ~= replacing then
    if want then menu.replace("options") else menu.release("options") end
    replacing = want
  end
  if replacing and m and m.id == "options" then
    options_window(false)
  elseif O.open.options and not m and menu.can("option") then
    options_window(true) -- (no game menu open: the options change anyway)
  end
end)

on("load", function() replacing = false end)
