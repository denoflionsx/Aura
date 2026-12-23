-- Saving, in Obsidian's look: the memory card choice (game.save_cards: each slot, whether a card's in
-- it and its free space; menu.act "save_card"), then the card's files (game.saves: name, level, play
-- time, a cleared volume's colour) in the same window. A click on a file asks in the footer
-- (overwriting says so), then saves there (menu.act "save"), the game's own steps confirmed for the
-- player; the result comes back as on("menu_act").
-- API: game.saves, game.save_cards, menu.act("save"/"save_card"), on("menu_act"), menu.current.

local saving = nil -- the file being written

local function clock(seconds) return string.format("%d:%02d", seconds // 3600, seconds // 60 % 60) end

local function save_window()
  if O.sheet("Save", 560, 500) then
    local s = O.s
    local w, h = O.room()
    local files = game.saves
    if saving then
      ui.text_colored(settings.accent, "Saving to file " .. saving .. "...")
    elseif files then
      ui.text_colored(O.C.dim, "Which file?")
      O.list("files", files, w, h - 22 * s, function(f, _, inner)
        local color = not f.used and O.C.dim or f.parody and O.C.drain or (f.volume or 0) > 0 and O.C.gold or O.C.text
        local clicked = O.row("##file", inner, {
          label = string.format("%2d    %s", f.slot, f.used and f.label or "empty"), color = color,
          note = f.used and ("Lv " .. f.level .. "      " .. clock(f.playtime)) or nil,
        })
        if clicked then
          O.ask(f.used and ("Overwrite file " .. f.slot .. " (" .. f.label .. ", Lv " .. f.level .. ")?") or ("Save to file " .. f.slot .. "?"),
            f.used and "Overwrite" or "Save", function() if O.act("Save", "save", f.slot) then saving = f.slot end end)
        end
        return false
      end)
    elseif game.save_cards then
      ui.text_colored(O.C.dim, "Which memory card?")
      O.list("cards", game.save_cards, w, h - 22 * s, function(c, _, inner)
        local clicked = O.row("##card", inner, {
          label = c.label ~= "" and c.label or ("Slot " .. c.slot), note = c.present and (c.free_kb .. " KB free") or "no card", dim = not c.present,
        })
        if clicked and c.present then O.act("Save", "save_card", c) end
        return false
      end)
    else
      ui.text_colored(O.C.dim, "Reading the memory card...")
    end
    O.menu_footer("save")
  end
  O.sheet_end()
end

on("menu_act", function(ev)
  if ev.action ~= "save" then return end
  if ev.ok then O.toast("Saved to file " .. (saving or "?"), O.C.good) else O.toast("Save: " .. ev.reason, O.C.bad) end
  saving = nil
end)

on("frame", function()
  local m = menu.current()
  if not (m and m.id == "save") then saving = nil return end
  -- (while it writes, the game's notices are confirmed for the player: the window stays up)
  if settings.save_window and m.page == "save" and O.original ~= "save" and not m.closing and (saving or O.menu_ok("save")) then
    save_window()
    O.menu_window("save")
  end
end)
