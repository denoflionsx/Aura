-- The quest log and its tracker: what the story and the side quests Kite has met want next
-- (game.quests: the game works it out from its own event scripts while it's read here). The log
-- (the data bar's Quests, or O) lists the open quests and the finished ones, with the tasks of the one
-- picked beside them, done ones ticked; Track keeps a side quest on the tracker (kept with the character's
-- save: savedata). The tracker shows the story's task under the minimap; a click on it opens the log.
-- API: game.quests, begin_list, begin_child, selectable, savedata.

local function name_of(q)
  return q.title or (q.kind == "story" and "The story" or "A side quest")
end

local function tracked(q)
  return q.kind == "story" or (savedata.tracked or {})[tostring(q.id)] == true
end

local function track(q, on)
  local t = savedata.tracked or {}
  t[tostring(q.id)] = on or nil
  savedata.tracked = t
end

local function tasks(q)
  if #q.tasks == 0 then ui.text_colored(O.C.dim, "Nothing to do for now.") return end
  for _, t in ipairs(q.tasks) do
    ui.push_text_wrap(0)
    ui.text_colored(t.done and O.C.dim or O.C.text, (t.done and "[x] " or "[  ] ") .. t.text)
    ui.pop_text_wrap()
  end
end

local at = nil -- the quest picked, by key

local function key_of(q) return q.kind .. (q.volume or "") .. ":" .. q.id end

local function log_window(quests)
  if O.sheet("Quests", 720, 460, { live = true, close = function() O.open.quests = false end }) then
    local s = O.s
    local w, h = O.room()
    local x, y = ui.cursor_pos()
    local lw = 330 * s
    -- What's open (the story first), then what's finished, the latest volume's first.
    local list = {}
    for _, kind in ipairs({ "story", "side" }) do
      for _, q in ipairs(quests) do if q.kind == kind then list[#list + 1] = { q = q } end end
    end
    for v = 4, 1, -1 do
      for _, q in ipairs(quests.done) do if q.volume == v then list[#list + 1] = { q = q, done = true } end end
    end
    local now
    for _, e in ipairs(list) do if key_of(e.q) == at then now = e break end end
    now = now or list[1]
    local picked, by_keys = O.list("quests", list, lw, h, function(e, _, inner)
      local q = e.q
      return (O.row("##quest", inner, {
        label = name_of(q), color = q.kind == "story" and settings.accent or nil, dim = e.done, selected = now == e,
        note = e.done and ("done, vol. " .. q.volume) or tracked(q) and "tracked" or q.kind == "side" and "side" or nil,
      }))
    end, "Nothing to do for now.")
    now = picked or now
    if now then
      local q = now.q
      at = key_of(q)
      local dw = w - lw - 14 * s
      ui.set_cursor_pos(x + lw + 14 * s, y)
      O.pane("quest", dw, h - 36 * s, at)
      O.font(17)
      ui.text_colored(settings.accent, name_of(q))
      ui.pop_font()
      ui.text_colored(O.C.dim, (q.kind == "story" and "The story" or "Side quest") .. (q.volume and ("   Volume " .. q.volume) or ""))
      ui.spacing()
      if now.done then ui.text_colored(O.C.good, "Finished.") else tasks(q) end
      O.pane_end()
      ui.set_cursor_pos(x + lw + 14 * s, y + h - 32 * s)
      if not now.done and q.kind == "side" then
        if by_keys then ui.focus_next() end
        local on = tracked(q)
        if O.button("##track", on and "Stop tracking" or "Track on the screen", dw, 28 * s, on) then track(q, not on) end
      end
    end
    O.footer({}, { { "Close", function() O.open.quests = false end } })
  end
  O.sheet_end()
end

local function tracker(quests)
  if settings.enemies and #(game.enemies or {}) > 0 and not ui.layout_mode() then return end -- (their list has its place)
  local any = false
  for _, q in ipairs(quests) do any = any or (tracked(q) and #q.tasks > 0) end
  if not any and not ui.layout_mode() then return end
  local title = "Obsidian: quests"
  local x, y = O.at(0.985, 0.42)
  ui.set_next_window_pos(x, y, "first", 1, 0)
  ui.set_next_window_size(250 * O.k(title), 0, "always")
  ui.set_next_window_bg_alpha(0.45)
  if O.begin(title, { no_title = true, auto_resize = true, no_scrollbar = true }) then
    for _, q in ipairs(quests) do
      if tracked(q) and #q.tasks > 0 then
        ui.push_id(q.id)
        ui.push_style_color("text", settings.accent)
        if ui.selectable(name_of(q)) then O.show("quests") end
        ui.pop_style_color()
        tasks(q)
        ui.pop_id()
      end
    end
  end
  O.finish()
end

on("frame", function()
  if not O.in_world() or not (settings.quest_tracker or O.open.quests) then return end
  local quests = game.quests
  if settings.quest_tracker and not O.hud_aside() then tracker(quests) end
  if O.open.quests and not menu.current() and not O.talking() then log_window(quests) end
end)
