-- The quest tracker and quest log, from game.quests: what the story and the
-- side quests Kite has met want next.
--
-- The tracker (a HUD window, "quests") shows the story's tasks, and those of
-- any side quest marked Track; clicking a quest's name opens the log. The
-- log (a window of its own: the "quests" action, or a click on the tracker)
-- lists every open quest with its tasks, Track beside each side quest, and
-- the finished ones by volume. Tracked side quests are kept with the
-- character's save (savedata.quests_tracked).
--
-- game.quests is worked out while a mod reads it, so its first read is an
-- empty list; on runtimes without it there's nothing to show and both stay
-- away (the tracker shows a sample in layout mode).

local E = SUI.edit
local chk, sldi = E.chk, E.sldi

local KIND_MARK = { story = "Story", side = "Side quest" }

local function quests()
  local q = game.quests
  return type(q) == "table" and q or nil
end

local function name_of(q)
  return q.title or (q.kind == "story" and "The story" or "A side quest")
end

local function tracked_set()
  savedata.quests_tracked = savedata.quests_tracked or {}
  return savedata.quests_tracked
end

local function tracked(q)
  return q.kind == "story" or tracked_set()[tostring(q.id)] == true
end

local function set_tracked(q, on) tracked_set()[tostring(q.id)] = on or nil end

-- One quest's tasks: open ones in the text colour, done ones dimmed and
-- ticked (or left out, with "Finished tasks" off).
local function draw_tasks(q, w, show_done)
  local g = settings.global
  if #(q.tasks or {}) == 0 then ui.text_colored(g.subtext_color, "Nothing to do for now.") return end
  for _, t in ipairs(q.tasks) do
    if show_done or not t.done then
      ui.push_text_wrap(ui.cursor_pos() + w)
      ui.text_colored(t.done and g.subtext_color or g.text_color, (t.done and "[x] " or "[  ] ") .. tostring(t.text or ""))
      ui.pop_text_wrap()
    end
  end
end

-- The tracker -------------------------------------------------------------------

-- In layout mode, with nothing from the runtime: a sample to place it by.
local SAMPLE = {
  { id = "s", kind = "story", volume = 1, title = "A mail from Orca",
    tasks = { { kind = "mail", text = "Read Orca's mail", done = true }, { kind = "gate", text = "Go to Bursting Hopeless Fate" } } },
  { id = "q", kind = "side", volume = 1, title = "The lost Grunty",
    tasks = { { kind = "talk", text = "Talk to the Grunty breeder in Mac Anu" } } },
}

function SUI.quests()
  local f = settings.quests
  local list = quests()
  local sample = (not list or #list == 0) and SUI.preview_on()
  if sample then list = SAMPLE end
  if not list then return end
  local shown = {}
  for _, q in ipairs(list) do
    if (q.kind == "story" or (f.side and tracked(q))) and (#(q.tasks or {}) > 0 or sample) then shown[#shown + 1] = q end
  end
  if #shown == 0 and not ui.layout_mode() then return end
  SUI.window("quests", true, function()
    local w = f.width * SUI.sx
    local g = settings.global
    SUI.header(w, "Quests", nil)
    if #shown == 0 then ui.text_disabled("No quest to track."); ui.dummy(w, 1); return end
    for i, q in ipairs(shown) do
      ui.push_id("qt" .. tostring(q.id) .. "_" .. i)
      if i > 1 then ui.spacing() end
      local col = q.kind == "story" and g.target_color or g.text_color
      -- (in layout mode a click drags the window: the name is only text then)
      if ui.layout_mode() then ui.text_colored(col, name_of(q))
      else
        ui.push_style_color("text", col)
        if ui.selectable(name_of(q), false) then settings.quests.log_open = true end
        ui.pop_style_color(1)
        if ui.is_item_hovered() then ui.tooltip("Open the quest log") end
      end
      draw_tasks(q, w, f.done_tasks)
      ui.pop_id()
    end
    ui.dummy(w, 1)
  end)
end

-- The log -----------------------------------------------------------------------

local function log_quest(q)
  local g = settings.global
  ui.push_id("ql" .. tostring(q.id))
  ui.text_colored(q.kind == "story" and g.target_color or g.text_color, name_of(q))
  if q.kind == "side" then
    ui.same_line()
    local c, v = ui.checkbox("Track", tracked(q)); if c then set_tracked(q, v) end
  end
  if q.volume then ui.same_line(); ui.text_disabled(("Vol. %s"):format(tostring(q.volume))) end
  draw_tasks(q, 400 * ui.scale(), true)
  ui.spacing()
  ui.pop_id()
end

local function draw_log()
  local f = settings.quests
  local list = quests() or {}
  ui.set_next_window_size(440 * ui.scale(), 460 * ui.scale(), "first")
  if SUI.begin_free("Aether Quests", { no_collapse = true, on_close = function() f.log_open = false end }) then
    if not quests() then
      ui.text_disabled("This runtime doesn't give the quests (game.quests).")
    else
      ui.text_colored(settings.global.target_color, "The story")
      local side = 0
      for _, q in ipairs(list) do if q.kind == "story" then log_quest(q) else side = side + 1 end end
      if side == #list then ui.text_disabled("Nothing to do for now.") end
      ui.separator()
      ui.text_colored(settings.global.target_color, "Side quests")
      if side == 0 then ui.text_disabled("None met yet.") end
      for _, q in ipairs(list) do if q.kind == "side" then log_quest(q) end end
      ui.separator()
      local done = type(list.done) == "table" and list.done or {}
      if ui.tree_node(("Finished (%d)"):format(#done)) then
        local by = {}
        for _, q in ipairs(done) do
          local v = q.volume or 0
          by[v] = by[v] or {}
          by[v][#by[v] + 1] = q
        end
        for v = 0, 4 do
          if by[v] and ui.tree_node((v == 0 and "Other" or ("Volume " .. v)) .. (" (%d)"):format(#by[v]) .. "##vol" .. v) then
            for _, q in ipairs(by[v]) do
              ui.text_disabled(name_of(q) .. (q.kind == "side" and "  (side quest)" or ""))
            end
            ui.tree_pop()
          end
        end
        if #done == 0 then ui.text_disabled("None yet.") end
        ui.tree_pop()
      end
    end
  end
  SUI.end_free()
end

SUI.register_window("Aether Quests", "Quest log")
on("frame", function()
  if SUI.free_hidden("Aether Quests") then settings.quests.log_open = false end
  if settings.quests.log_open and game.valid and settings.global.enabled then draw_log() end
end)

function SUI.quests_page(f)
  chk(f, "enabled", "Show the quest tracker"); ui.same_line(); chk(f, "background", "Background")
  sldi(f, "width", "Width", 160, 600)
  chk(f, "side", "Side quests marked Track (in the quest log)")
  chk(f, "done_tasks", "Finished tasks (ticked)")
  if ui.button("Open the quest log") then f.log_open = true end
  if not quests() then ui.text_disabled("(this runtime doesn't give the quests yet)") end
end

SUI.QUEST_KIND = KIND_MARK
