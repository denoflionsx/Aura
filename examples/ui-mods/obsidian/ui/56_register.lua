-- The new game's registration, in Obsidian's look: in place of the game's screen (hud.hide
-- "name_entry"), its messages with an OK, a text box for the name being typed (user name, then the
-- character's) with Default, Keep, Back and Next, and the Proceed? question with Proceed and Change. The
-- keyboard is the window's while it's up (the game's own typing is off).
-- API: game.name_entry (stage, message, waiting, field, user, character, max, selected),
-- menu.act("name_next"/"name_set"/"name_enter"/"name_default"/"name_back"/"name_confirm"), hud.hide("name_entry").

local text, field_seen = "", nil
local grab, nameless = false, false -- the keyboard goes to the box once (each frame would undo a click on a button); Next with no name

local function act(...) return O.act("Registration", ...) end

local function register_window(n)
  if O.sheet("Registration", 480, 250, { id = "registration" }) then
    local s = O.s
    -- A new field: the box starts with the name the screen has for it.
    if n.stage == "entry" and field_seen ~= n.field then
      field_seen = n.field
      text = n.field == "user" and n.user or n.character
      grab, nameless = true, false
    end
    local entered
    if n.stage ~= "info" then
      for _, f in ipairs({ { "user", "User name", n.user }, { "character", "Character name", n.character } }) do
        local typing = n.stage == "entry" and n.field == f[1]
        ui.text_colored(typing and settings.accent or O.C.dim, f[2])
        ui.same_line(140 * s)
        if typing then
          ui.set_next_item_width(220 * s)
          local _
          _, text, entered = ui.input_text("##name", text, n.max[n.field], { enter = true, focus = grab, hint = "Type a name" })
          grab = false
          if text ~= "" then nameless = false end
          ui.same_line()
          ui.text_colored(O.C.faint, #text .. " / " .. n.max[n.field])
        else
          ui.text(f[3] ~= "" and f[3] or "-")
        end
        ui.spacing()
      end
      ui.separator()
    end
    ui.push_text_wrap(0)
    for _, line in ipairs(n.message) do ui.text(line) end
    ui.pop_text_wrap()
    if nameless and n.stage == "entry" then ui.text_colored(O.C.bad, "Type a name first.") end
    local left, right = {}, {}
    if n.stage == "info" then
      if n.waiting then right[1] = { "OK", function() act("name_next") end, nil, true } end
    elseif n.stage == "entry" then
      left[1] = { "Default", function() act("name_default"); field_seen = nil end, "The game's own name" }
      -- Keep: the name into the game's own field (menu.act "name_set"), without going on.
      left[2] = { "Keep", function() if text ~= "" then act("name_set", n.field, text) end; grab = true end, "Keep this name, and stay here" }
      if n.field == "character" then right[1] = { "Back", function() act("name_back"); field_seen = nil end } end
      right[#right + 1] = { "Next", function() entered = true end, nil, true }
    elseif n.stage == "confirm" then
      right = { { "Change", function() act("name_confirm", false); field_seen = nil end }, { "Proceed", function() act("name_confirm", true) end, nil, true } }
    end
    O.footer(left, right)
    if entered then
      if text ~= "" then act("name_enter", text) else nameless, grab = true, true end
    end
  end
  O.sheet_end()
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
