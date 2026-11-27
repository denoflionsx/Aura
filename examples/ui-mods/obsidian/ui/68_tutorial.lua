-- The tutorial, in Obsidian's look: while one of its menus is open (game.tutorial), a small panel
-- saying what Orca wants done now (press a button, choose a row) with a button that does it
-- (menu.act "tutorial"); Orca's words come in Obsidian's dialog box (game.dialog).
-- API: game.tutorial (step, button, row, page, label), menu.act("tutorial").

local BUTTONS = { personal = "the Personal menu's button", chat = "the chat button", action = "the action button", ok = "OK" }

local function tutorial_window(t)
  local title = "Tutorial"
  local x, y = O.at(0.97, 0.3)
  ui.set_next_window_pos(x, y, "first", 1, 0)
  if O.begin(title, { auto_resize = true, no_collapse = true }) then
    local s = O.s
    O.header("Tutorial")
    if t.step == "press" then
      ui.text("Press " .. (BUTTONS[t.button] or t.button))
    elseif t.step == "choose" then
      ui.text("Choose " .. (t.label and ('"' .. t.label .. '"') or ("row " .. t.row)) .. (t.page and (" on page " .. t.page) or ""))
    else
      ui.text_disabled("Listen to Orca...")
    end
    if t.step ~= "wait" and O.button("##do", "Do it", 90 * s, 22 * s) then
      local ok, why = menu.act("tutorial")
      if not ok then O.toast("Tutorial: " .. why, O.C.bad) end
    end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() or not settings.tutorial then return end
  if game.tutorial then tutorial_window(game.tutorial) end
end)
