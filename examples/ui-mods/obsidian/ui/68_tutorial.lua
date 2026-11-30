-- The tutorial, in Obsidian's look: while one of its menus is open (game.tutorial), a small panel
-- saying what Orca wants done now (press a button, choose a row) with a button that does it
-- (menu.act "tutorial"); Orca's words come in Obsidian's dialog box (game.dialog).
-- With "replace_tutorial" on, the panel stands in for the game's tutorial menu (menu.replace
-- "tutorial"): its lists are the panel's rows (menu.options, the wanted one marked and clickable,
-- menu.choose; the skills lesson's whole list under its types), and the pad still works: a step that waits for OK or Action takes that
-- button's press, and OK does a step that waits for a row. (The panel takes no focus, so the
-- press doesn't also hit "Do it".)
-- API: game.tutorial (step, button, row, page, label), menu.act("tutorial"), menu.replace/release,
-- menu.options (page, type), menu.choose, input.bindings and input.last_device (O.press_name).

local BUTTONS = { personal = "the Personal menu's button", chat = "the chat button", action = "the action button", ok = "OK" }
local replacing = false

local function tutorial_window(t, replaced)
  local title = "Tutorial"
  local x, y = O.at(0.97, 0.3)
  ui.set_next_window_pos(x, y, "first", 1, 0)
  if O.begin(title, { auto_resize = true, no_collapse = true }) then
    local s = O.s
    O.header("Tutorial")
    if t.step == "press" then
      local b = O.press_name(t.button)
      ui.text("Press " .. (BUTTONS[t.button] or t.button) .. (b and (" (" .. b .. ")") or ""))
    elseif t.step == "choose" then
      ui.text("Choose " .. (t.label and ('"' .. t.label .. '"') or ("row " .. t.row)) .. (t.page and (" on page " .. t.page) or ""))
    else
      ui.text_disabled("Listen to Orca...")
    end
    -- The game's list, while its menu is hidden: the row Orca wants marked.
    -- A skill list comes whole (all its pages, each row's type): grouped under the types, and a row
    -- can be clicked (menu.choose turns to its page first).
    local opts = replaced and t.step == "choose" and menu.options()
    if opts and opts.items then
      local group
      for i, o in ipairs(opts.items) do
        if o.type and o.type ~= group then
          group = o.type
          ui.text_colored(O.C.dim, group)
        end
        if i == t.row then
          if ui.selectable(">  " .. o.label .. "##row" .. i, true) then
            local ok, why = menu.choose(i)
            if not ok then O.toast("Tutorial: " .. why, O.C.bad) end
          end
        else
          ui.text_disabled("   " .. o.label)
        end
      end
    end
    if t.step ~= "wait" and O.button("##do", "Do it", 90 * s, 22 * s) then
      local ok, why = menu.act("tutorial")
      if not ok then O.toast("Tutorial: " .. why, O.C.bad) end
    end
    if replaced and ui.is_item_hovered() then
      if t.step == "press" and (t.button == "ok" or t.button == "action") then
        ui.tooltip("Or press the button itself: it reaches the game with its menu replaced")
      elseif t.step == "choose" then
        ui.tooltip("Or press OK (" .. (O.press_name("ok") or "?") .. "): it chooses the row Orca wants")
      end
    end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() or not settings.tutorial then
    if replacing then menu.release("tutorial"); replacing = false end
    return
  end
  local t = game.tutorial
  local want = settings.replace_tutorial and t ~= nil
  if want ~= replacing then
    if want then menu.replace("tutorial") else menu.release("tutorial") end
    replacing = want
  end
  if t then tutorial_window(t, replacing) end
end)
