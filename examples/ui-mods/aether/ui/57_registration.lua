-- The new game's registration screen (user name, character name,
-- "Registering name. Proceed?", and its messages).
--
-- From game.name_entry; the game's screen is hidden (hud.hide("name_entry"))
-- only while this window draws, and each step goes through menu.act
-- (name_next, name_enter, name_default, name_back, name_confirm) on the
-- player's click or Enter.

local E = SUI.edit

SUI.DEFAULTS.registration = { enabled = true }
SUI.fill(settings, { registration = SUI.DEFAULTS.registration })

local R = { buf = nil, focus = true, why = nil, on = nil }

local function act(name, ...)
  if not (menu and menu.act) then return false end
  local ok, why = menu.act(name, ...)
  R.why = (ok == false) and why or nil
  return ok ~= false
end

local function trim(v) return (tostring(v or ""):gsub("_+$", "")) end

local function message(ne)
  for _, l in ipairs(ne.message or {}) do ui.text(tostring(l)) end
end

local function draw(ne)
  local g = settings.global
  local stage = ne.stage
  if stage == "info" or stage == "between" then
    -- A message: click anywhere on it to go on, as with the dialog box.
    ui.begin_group()
    message(ne)
    ui.end_group()
    if stage == "info" and ne.waiting and ui.is_item_clicked(0) then act("name_next") end
    -- (and a button, for the pad and keys)
    if stage == "info" and ne.waiting and ui.button("Next##reg_next") then act("name_next") end
  elseif stage == "entry" then
    -- The name the screen is on, typed and entered; the other shown as it is.
    if R.on ~= ne.field then
      R.on, R.focus = ne.field, true
      R.buf = trim(ne.field == "character" and ne.character or ne.user)
    end
    message(ne)
    ui.spacing()
    local max = ne.max or {}
    for _, fld in ipairs({ { "user", "User name" }, { "character", "Character name" } }) do
      local id, label = fld[1], fld[2]
      ui.text_colored(SUI.c(id == ne.field and g.target_color or g.subtext_color), label)
      if id == ne.field then
        ui.set_next_item_width(320 * ui.scale())
        local changed, text, entered = ui.input_text("##reg_" .. id, R.buf or "", max[id] or 16,
          { enter = true, focus = R.focus, hint = "Type, then Enter" })
        R.focus = false
        if changed then R.buf = text end
        if entered then act("name_enter", R.buf) end
      else
        local v = trim(id == "character" and ne.character or ne.user)
        ui.text_disabled(v ~= "" and v or "-")
      end
    end
    ui.spacing()
    if SUI.button("Enter##reg", nil, nil) then act("name_enter", R.buf) end
    ui.same_line()
    if SUI.button("Default##reg", nil, nil) then act("name_default"); R.on = nil end
    if ne.field == "character" then
      ui.same_line()
      if SUI.button("Back##reg", nil, nil) then act("name_back"); R.on = nil end
    end
    ui.text_disabled("Letters, digits and . , & < > ( ) + - * / : ; $ | = ? ! { } ' \" ~ ^")
  elseif stage == "confirm" then
    R.on = nil
    ui.text_colored(SUI.c(g.subtext_color), "Your name"); ui.text(tostring(ne.user or ""))
    ui.text_colored(SUI.c(g.subtext_color), "Character name"); ui.text(tostring(ne.character or ""))
    ui.separator()
    message(ne)
    if SUI.button("Yes##reg", nil, nil) then act("name_confirm", true) end
    ui.same_line()
    if SUI.button("No##reg", nil, nil) then act("name_confirm", false) end
  end
  if R.why then ui.text_colored(SUI.c(0xffff8060), tostring(R.why)) end
end

SUI.register_window("Aether Registration", "Registration (new game)", { group = "Game menu", centred = true })
on("frame", function()
  local f = settings.registration
  local ne = game.name_entry
  local mine = settings.global.enabled and f.enabled and ne ~= nil and not SUI.free_hidden("Aether Registration")
  if mine then
    -- (the runtime gives the pad to this window while the game's screen is hidden)
    if SUI.begin_free("Aether Registration", { no_collapse = true, auto_resize = true, centred = true, menu = true }) then draw(ne) end
    SUI.end_free()
    hud.hide("name_entry")
  else
    R.why, R.on = nil, nil
    hud.show("name_entry")
  end
end)

function SUI.registration_page(f)
  E.chk(f, "enabled", "Draw the new game's registration screen (names and its messages)")
end
