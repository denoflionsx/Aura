-- The quest log and its tracker: what the story and the side quests Kite has met want next
-- (game.quests: the game works it out from its own event scripts while it's read here). The log
-- (the data bar's Quests, or O) lists the open quests with their tasks, done ones ticked, and the
-- finished ones by volume; Track keeps a side quest on the tracker (kept with the character's
-- save: savedata). The tracker shows the story's task under the minimap; a click on it opens the log.
-- API: game.quests, begin_child, tree_node, checkbox, selectable, savedata.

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

local function quest(q)
  ui.push_id(q.id)
  ui.text_colored(q.kind == "story" and settings.accent or O.C.text, name_of(q))
  if q.kind == "side" then
    ui.same_line()
    local c, v = ui.checkbox("Track", tracked(q))
    if c then track(q, v) end
  end
  tasks(q)
  ui.spacing()
  ui.pop_id()
end

local function finished(quests)
  local by = {}
  for _, q in ipairs(quests.done) do
    by[q.volume] = by[q.volume] or {}
    table.insert(by[q.volume], q)
  end
  for v = 1, 4 do
    if by[v] and ui.tree_node("Volume " .. v .. " (" .. #by[v] .. ")") then
      for _, q in ipairs(by[v]) do
        ui.text_colored(O.C.dim, name_of(q) .. (q.kind == "side" and "  (side quest)" or ""))
      end
      ui.tree_pop()
    end
  end
  if #quests.done == 0 then ui.text_colored(O.C.dim, "None yet.") end
end

local function log_window(quests)
  local title = "Quests"
  local x, y = O.at(0.5, 0.45)
  ui.set_next_window_pos(x, y, "first", 0.5, 0.5)
  ui.set_next_window_size(430 * O.k(title), 420 * O.k(title), "first")
  if O.begin(title, { no_collapse = true }) then
    ui.begin_child("##quests", 0, -28 * O.s)
    O.header("The story")
    local side = 0
    for _, q in ipairs(quests) do
      if q.kind == "story" then quest(q) else side = side + 1 end
    end
    if side == #quests then ui.text_colored(O.C.dim, "Nothing to do for now.") end
    if side > 0 then
      O.header("Side quests")
      for _, q in ipairs(quests) do if q.kind == "side" then quest(q) end end
    end
    O.header("Finished")
    finished(quests)
    ui.end_child()
    if ui.small_button("Close") then O.open.quests = false end
  end
  O.finish()
end

local function tracker(quests)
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
        if ui.selectable(name_of(q)) then O.open.quests = not O.open.quests end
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
  if settings.quest_tracker then tracker(quests) end
  if O.open.quests then log_window(quests) end
end)
