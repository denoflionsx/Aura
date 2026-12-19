-- The new game's registration, in Obsidian's look: in place of the game's screen (hud.hide
-- "name_entry"), its messages with an OK, a text box for the name being typed (user name, then the
-- character's) with Default, Back and Enter, and the Proceed? question with Yes and No. The
-- keyboard is the window's while it's up (the game's own typing is off).
-- API: game.name_entry (stage, message, waiting, field, user, character, max, selected),
-- menu.act("name_next"/"name_set"/"name_enter"/"name_default"/"name_back"/"name_confirm"), hud.hide("name_entry").

local text, field_seen = "", nil

local function act(...)
  local ok, why = menu.act(...)
  if not ok then O.toast("Registration: " .. why, O.C.bad) end
end

local function register_window(n)
  local title = "Registration"
  local x, y = O.at(0.5, 0.45)
  ui.set_next_window_pos(x, y, "always", 0.5, 0.5)
  if O.begin(title, { auto_resize = true, no_collapse = true, no_move = true }) then
    local s = O.s
    O.header("The World: user registration")
    for _, line in ipairs(n.message) do ui.text(line) end
    if n.stage == "info" then
      if n.waiting and O.button("##ok", "OK", 90 * s, 22 * s) then act("name_next") end
    elseif n.stage == "entry" then
      -- A new field: the box starts with the name the screen has for it.
      if field_seen ~= n.field then
        field_seen = n.field
        text = n.field == "user" and n.user or n.character
      end
      ui.text_colored(O.C.dim, "User name:")
      ui.same_line(130 * s)
      ui.text_colored(n.field == "user" and settings.accent or O.C.text, n.field == "user" and "(typing)" or n.user)
      ui.text_colored(O.C.dim, "Character name:")
      ui.same_line(130 * s)
      ui.text_colored(n.field == "character" and settings.accent or O.C.text, n.field == "character" and "(typing)" or n.character)
      ui.set_next_item_width(220 * s)
      local _, entered
      _, text, entered = ui.input_text("##name", text, n.max[n.field], { enter = true, focus = true, hint = n.field == "user" and "Your user name" or "Your character's name" })
      if O.button("##default", "Default", 80 * s, 22 * s) then act("name_default"); field_seen = nil end
      ui.same_line()
      -- Set: the name into the game's own field (menu.act "name_set"), without going on.
      if O.button("##set", "Set", 60 * s, 22 * s) and text ~= "" then act("name_set", n.field, text) end
      if n.field == "character" then
        ui.same_line()
        if O.button("##back", "Back", 70 * s, 22 * s) then act("name_back"); field_seen = nil end
      end
      ui.same_line()
      if (O.button("##enter", "Enter", 80 * s, 22 * s) or entered) and text ~= "" then act("name_enter", text) end
    elseif n.stage == "confirm" then
      ui.text_colored(O.C.dim, "User name:")
      ui.same_line(130 * s)
      ui.text(n.user)
      ui.text_colored(O.C.dim, "Character name:")
      ui.same_line(130 * s)
      ui.text(n.character)
      if O.button("##yes", "Yes", 80 * s, 22 * s, n.selected == 1) then act("name_confirm", true) end
      ui.same_line()
      if O.button("##no", "No", 80 * s, 22 * s, n.selected == 2) then act("name_confirm", false); field_seen = nil end
    end
  end
  O.finish()
end

on("frame", function()
  local n = game.name_entry
  if settings.register and n then
    hud.hide("name_entry")
    if n.stage ~= "between" then register_window(n) end
  else
    hud.show("name_entry")
    if not n then field_seen = nil end
  end
end)
