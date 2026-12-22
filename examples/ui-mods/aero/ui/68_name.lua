settings.default{ name_entry = true }
local field, source, text, problem, original

local function names(n)
  local entry = n.stage == "entry"
  local info = n.stage == "info"
  local shown = A.sheet("Registration", 480, info and 166 or 220)
  if shown and info then
    ui.text_wrapped(table.concat(n.message, "\n"))
    if n.waiting then
      A.footer({}, 92 * A.s)
      if A.button("##next", "Next", 92 * A.s, 28 * A.s) then A.act("name_next") end
    end
  elseif shown then
    local s, entered = A.s
    for _, key in ipairs({ "user", "character" }) do
      local active = entry and n.field == key
      ui.text_colored(active and A.C.cyan or A.C.dim, key == "user" and "User name" or "Character name")
      ui.same_line(155 * s)
      if active then
        local focus = field ~= key or source ~= n[key]
        if focus then field, source, text, problem = key, n[key], n[key], nil end
        ui.set_next_item_width(240 * s)
        local changed
        changed, text, entered = ui.input_text("##" .. key, text, n.max[key], { enter = true, focus = focus })
        if changed then problem = nil end
        ui.same_line()
        ui.text_disabled(#text .. "/" .. n.max[key])
      else
        ui.text(n[key])
      end
    end
    if entry and problem then ui.text_colored(A.C.bad, problem)
    else ui.text_wrapped(table.concat(n.message, "\n")) end
    if entry then
      local back = field == "character"
      A.footer({ { "Enter", "ok", "Next" } }, (back and 350 or 268) * s)
      if A.button("##grid", "Original", 84 * s, 28 * s) then
        if text ~= source then A.act("name_set", field, text) end
        original = true
      end
      ui.same_line()
      if A.button("##default", "Default", 78 * s, 28 * s) then A.act("name_default"); field = nil end
      if back then
        ui.same_line()
        if A.button("##back", "Back", 74 * s, 28 * s) then A.act("name_back") end
      end
      ui.same_line()
      if A.button("##next", back and "Review" or "Next", 82 * s, 28 * s, { selected = true }) or entered then
        local ok, why = menu.act("name_enter", text)
        if not ok then
          problem = why == "not allowed" and "Use characters from the original grid." or why == "no name" and "Enter a name." or why
        end
      end
    else
      A.footer({}, 220 * s)
      if A.button("##edit", "Edit", 92 * s, 28 * s) then A.act("name_confirm", false) end
      ui.same_line()
      if A.button("##proceed", "Proceed", 108 * s, 28 * s) then A.act("name_confirm", true) end
    end
  end
  A.finish()
end

on("frame", function()
  local n = game.name_entry
  if not n then original = nil end
  if n and settings.name_entry and not original and n.stage ~= "between" then names(n) end
  if not n or n.stage ~= "entry" then field = nil end
  if n and settings.name_entry and not original then hud.hide("name_entry") else hud.show("name_entry") end
end)
