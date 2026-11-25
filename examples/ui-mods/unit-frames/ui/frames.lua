-- unit-frames: a DelvUI-style HUD for .hack//INFECTION, as a UI mod (docs/ui-mods.md).
--
-- Kite's frame and the target's frame side by side under the middle of the picture, the party
-- members as a list on the left, the enemies near Kite on the right, and each one's conditions
-- with the seconds they have left, and an action bar (the game's menus by click). The game's own
-- panels are hidden while it runs (a setting).
-- Ctrl+F6 moves the frames; the Mods window's Settings button changes what's shown.
--
-- Files: frames.lua (this: the frames), draw.lua (bars, icons, colours), settings.lua (defaults and
-- the settings window). A mod's files run in name order and share one state: draw.lua's top level
-- runs before this file's and settings.lua's after it, all before the first frame.

Frames = {}

-- A frame's window: no title or background, click-through (the game keeps the mouse), sized by its
-- contents. Its place is the mod's unless the player moved it (layout mode).
local function begin_frame(title, x, y, pivot_x)
  Draw.window_scale = ui.layout_scale(title) -- (the player's, with the wheel in layout mode)
  ui.set_next_window_pos(x, y, "always", pivot_x or 0, 0) -- ("always": an auto-sized window has no size on its first frame for the pivot; a layout the player made still wins)
  return ui.begin_window(title, { no_title = true, no_background = true, no_inputs = true, auto_resize = true,
    no_scrollbar = true, no_saved = true })
end

-- Kite, or the target: name and level over a wide HP bar, SP under it (Kite), conditions below.
local function unit_frame(c, w, opts)
  local s = Draw.k()
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  local top, full_w, face = y, w, 0
  if settings.show_portraits and c.portrait then -- (the game's face panel picture: party members)
    face = 46 * s
    Draw.portrait(dl, c.portrait, x, y, face)
    x = x + face + 6 * s
    w = w - face - 6 * s
  end
  local name_h = 16 * s
  local hp_h = (opts.big and 22 or 16) * s
  local sp_h = 8 * s
  -- the class strip and the name line
  local job = Draw.job_color(c.job)
  if opts.strip and job then
    dl:rect_filled(x, y + 2 * s, x + 3 * s, y + name_h - 2 * s, job)
  end
  local left = c.name .. (opts.level and c.level and c.level > 0 and ("  Lv " .. c.level) or "")
  Draw.text(dl, x + (opts.strip and 7 * s or 0), y, Draw.TEXT, left, 15)
  if opts.right then
    Draw.text_right(dl, x + w, y, Draw.DIM, opts.right, 13)
  end
  y = y + name_h
  Draw.bar(dl, x, y, w, hp_h, c.hp, c.hp_max, Draw.hp_colors(c.hp, c.hp_max), Settings.number_text(c.hp, c.hp_max), opts.big and 15 or 13)
  y = y + hp_h + 2 * s
  if opts.sp and c.sp_max and c.sp_max > 0 then
    Draw.bar(dl, x, y, w, sp_h, c.sp, c.sp_max, Draw.SP, nil)
    y = y + sp_h + 2 * s
  end
  if settings.show_conditions then
    y = y + Draw.conditions(dl, x, y + 2 * s, w, c) + 2 * s
  end
  ui.dummy(full_w, math.max(y, top + face) - top)
end

-- A party member, compactly: the class strip, name, HP and SP side by side.
local function member_row(c, w)
  local s = Draw.k()
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  local h = 30 * s
  dl:rect_filled(x, y, x + w, y + h, Draw.PANEL, 3 * s)
  dl:rect_filled(x, y, x + 4 * s, y + h, Draw.job_color(c.job) or Draw.DIM, 3 * s)
  local tx = x + 9 * s
  if settings.show_portraits and c.portrait then
    Draw.portrait(dl, c.portrait, tx, y + 2 * s, h - 4 * s)
    tx = tx + h
  end
  Draw.text(dl, tx, y + 2 * s, c.dead and Draw.DIM or Draw.TEXT, c.name, 14)
  if c.level and c.level > 0 then
    Draw.text_right(dl, x + w - 5 * s, y + 2 * s, Draw.DIM, "Lv " .. c.level, 12)
  end
  local bw = x + w - tx - 5 * s
  Draw.bar(dl, tx, y + 17 * s, bw * 0.62, 9 * s, c.hp, c.hp_max, Draw.hp_colors(c.hp, c.hp_max), nil)
  Draw.bar(dl, tx + bw * 0.62 + 4 * s, y + 17 * s, bw * 0.38 - 4 * s, 9 * s, c.sp, c.sp_max, Draw.SP, nil)
  local used = h + 3 * s
  if settings.show_conditions then
    local ch = Draw.conditions(dl, x, y + h + 3 * s, w, c, 0.8)
    if ch > 0 then
      used = used + ch + 3 * s
    end
  end
  ui.dummy(w, used)
end

-- An enemy in the list: name, HP bar, and a marker on the one Kite targets.
local function enemy_row(c, w)
  local s = Draw.k()
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  local h = 22 * s
  local targeted = c.targeted or (game.target and game.target.id == c.id and game.target.name == c.name)
  dl:rect_filled(x, y, x + w, y + h, targeted and Draw.PANEL_HI or Draw.PANEL, 3 * s)
  if targeted then
    dl:triangle_filled(x - 8 * s, y + 5 * s, x - 2 * s, y + h / 2, x - 8 * s, y + h - 5 * s, Draw.TARGET)
  end
  Draw.text(dl, x + 5 * s, y + 1 * s, c.dead and Draw.DIM or Draw.TEXT, c.name, 13)
  Draw.text_right(dl, x + w - 5 * s, y + 1 * s, Draw.DIM, string.format("%.0f", c.distance or 0), 11)
  Draw.bar(dl, x + 5 * s, y + 15 * s, w - 10 * s, 4 * s, c.hp, c.hp_max, Draw.ENEMY, nil)
  ui.dummy(w, h + 2 * s)
end

-- What layout mode shows for a frame with nothing in it, so it can still be moved.
local function placeholder(text, w)
  ui.text_disabled(text)
  ui.dummy(w, 20 * Draw.k())
end

-- The game's panels, hidden or given back as the settings say.
local function apply_hiding()
  local want = settings.hide_game_panels
  for _, part in ipairs({ "party_panels", "conditions", "target" }) do
    if want then hud.hide(part) else hud.show(part) end
  end
end

-- The action bar: buttons that press the player's button for one of the game's actions. A mod may
-- press only when the player clicks it (input.press), so this window takes the mouse.
local ACTIONS = {
  { "Personal", "personal" },
  { "Chat", "chat" },
  { "Map", "map" },
  { "Options", "option" },
}

local function action_bar(x, y)
  ui.set_next_window_pos(x, y, "always", 0.5, 1)
  if ui.begin_window("Actions", { no_title = true, auto_resize = true, no_saved = true, no_scrollbar = true }) then
    local s = Draw.k()
    for i, a in ipairs(ACTIONS) do
      if i > 1 then ui.same_line() end
      if ui.button(a[1], 74 * s, 24 * s) then
        input.press(a[2])
      end
      if ui.is_item_hovered() then
        local b = input.button(a[2])
        ui.tooltip(b and ("Presses " .. b) or "Not in a scene")
      end
    end
  end
  ui.end_window()
end

on("frame", function()
  apply_hiding()
  if not game.valid and not ui.layout_mode() then
    return
  end
  local sc = game.screen
  local s = Draw.k()
  local layout = ui.layout_mode()
  local w = settings.width * s
  local mid_x, low_y = sc.x + sc.w * 0.5, sc.y + sc.h * 0.74
  local player = game.player

  if settings.show_player then
    if begin_frame("Player", mid_x - 12 * s, low_y, 1) then
      if player then
        unit_frame(player, w, { big = true, sp = true, strip = true, level = true, right = player.job_name })
      elseif layout then
        placeholder("Kite", w)
      end
    end
    ui.end_window()
  end

  if settings.show_actions and game.valid and not game.paused then
    action_bar(mid_x, sc.y + sc.h - 8 * s)
  end

  if settings.show_target then
    local t = game.target
    if t or layout then
      if begin_frame("Target", mid_x + 12 * s, low_y, 0) then
        if t then
          local right = t.distance and string.format("%.0f away", t.distance) or nil
          unit_frame(t, w, { big = true, level = true, right = right })
        else
          placeholder("Target", w)
        end
      end
      ui.end_window()
    end
  end

  if settings.show_party then
    local members = {}
    for i = 2, #game.party do
      members[#members + 1] = game.party[i]
    end
    if #members > 0 or layout then
      local pw = settings.party_width * s
      if begin_frame("Party", sc.x + 16 * s, sc.y + sc.h * 0.30, 0) then
        for i, c in ipairs(members) do
          ui.push_id(i)
          member_row(c, pw)
          ui.pop_id()
        end
        if #members == 0 then
          placeholder("Party", pw)
        end
      end
      ui.end_window()
    end
  end

  if settings.show_enemies then
    local list = {}
    for _, e in ipairs(game.enemies) do
      if not e.dead or settings.show_dead_enemies then
        list[#list + 1] = e
      end
    end
    table.sort(list, function(a, b) return (a.distance or 0) < (b.distance or 0) end)
    if (#list > 0 and (game.battle.active or not settings.enemies_in_battle_only)) or layout then
      local ew = settings.enemy_width * s
      if begin_frame("Enemies", sc.x + sc.w - 16 * s, sc.y + sc.h * 0.30, 1) then
        local hx, hy = ui.cursor_screen_pos()
        Draw.text(ui.draw_list("window"), hx, hy, Draw.DIM, "Enemies", 12)
        ui.dummy(ew, 15 * s)
        for i = 1, math.min(#list, settings.enemy_rows) do
          ui.push_id(i)
          enemy_row(list[i], ew)
          ui.pop_id()
        end
        if #list == 0 then
          placeholder("(none near)", ew)
        end
      end
      ui.end_window()
    end
  end
end)
