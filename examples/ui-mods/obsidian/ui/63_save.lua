-- Saving, in Obsidian's look: while the save screen lists the card's files (game.saves), a table
-- of them (name, level, play time, a cleared volume's colour); a click asks first (overwriting a
-- used file says so) and then saves there (menu.act "save"), the game's own steps confirmed for
-- the player; the result comes back as on("menu_act"). The game's pages stay under it.
-- API: game.saves, menu.act("save"), on("menu_act"), menu.current.

local asking = nil  -- the file being asked about
local saving = nil  -- the file being written

local function clock(seconds)
  local h = math.floor(seconds / 3600)
  local m = math.floor(seconds / 60) % 60
  return string.format("%d:%02d", h, m)
end

local function save_window()
  local title = "Save"
  local x, y = O.at(0.03, 0.08)
  ui.set_next_window_pos(x, y, "first")
  if O.begin(title, { auto_resize = true, no_collapse = true }) then
    local s = O.s
    if not game.saves then
      ui.text_disabled(saving and ("Saving to file " .. saving .. "...") or "Choose the memory card in the game's menu.")
    elseif ui.begin_table("files", 4, { row_bg = true, sizing_fixed = true }) then
      ui.table_setup_column("File", 40 * s)
      ui.table_setup_column("Name", 150 * s)
      ui.table_setup_column("Level", 50 * s)
      ui.table_setup_column("Time", 60 * s)
      ui.table_headers_row()
      for _, f in ipairs(game.saves) do
        ui.table_next_row()
        ui.table_next_column()
        ui.text(tostring(f.slot))
        ui.table_next_column()
        local col = not f.used and O.C.dim or f.parody and O.C.drain or (f.volume or 0) > 0 and O.C.gold or O.C.text
        ui.push_style_color("text", col)
        if ui.selectable((f.used and f.label or "(empty)") .. "##f" .. f.slot, asking == f.slot) then asking = f.slot end
        ui.pop_style_color()
        if f.used then
          ui.table_next_column()
          ui.text(tostring(f.level))
          ui.table_next_column()
          ui.text(clock(f.playtime))
        end
      end
      ui.end_table()
    end
    if asking and game.saves then
      local f = game.saves[asking]
      ui.text_colored(O.C.gold, f.used and ("Overwrite file " .. asking .. " (" .. f.label .. ")?") or ("Save to file " .. asking .. "?"))
      ui.same_line()
      if ui.small_button("Yes") then
        local ok, why = menu.act("save", asking)
        if ok then saving = asking else O.toast("Save: " .. why, O.C.bad) end
        asking = nil
      end
      ui.same_line()
      if ui.small_button("No") then asking = nil end
    end
  end
  O.finish()
end

on("menu_act", function(ev)
  if ev.action ~= "save" then return end
  if ev.ok then O.toast("Saved to file " .. (saving or "?"), O.C.good) else O.toast("Save: " .. ev.reason, O.C.bad) end
  saving = nil
end)

on("frame", function()
  if not O.in_world() then return end
  local m = menu.current()
  if settings.save_window and m and m.id == "save" and m.page == "save" then save_window() else asking = nil end
end)
