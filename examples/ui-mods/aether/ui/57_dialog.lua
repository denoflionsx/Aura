-- The dialog box. Stands in for the game's message window: who's
-- speaking (and their portrait), what they say, a marker when it waits for
-- you, and any choices the box offers. Click it (or the game's own OK) to
-- go on; choices are buttons.
--
-- From game.dialog (text, speaker, speaker_key, waiting, choices, selected),
-- going on with dialog.next / dialog.choose; the game's box is hidden while
-- this shows (hud.hide("message_window")). A sample shows in layout mode.
-- It's a window like the others: placed, scaled and shown from layout mode
-- and the Layout page.

local E = SUI.edit

local SAMPLE = { speaker = "Orca", text = { "Yo, Kite! Ready to head out?", "Let's go see what's in that dungeon." },
                 waiting = true, kind = "message" }

local function lines_of(t)
  if type(t) == "table" then return t end
  local out = {}
  for line in tostring(t or ""):gmatch("[^\n]+") do out[#out + 1] = line end
  return out
end

-- Who's speaking, as a party member if they're one (for the portrait).
local function speaker_char(d)
  for _, m in ipairs(game.party or {}) do
    if (d.speaker_key and SUI.ckey(m) == d.speaker_key) or (d.speaker and m.name == d.speaker) then return m end
  end
end

-- Going on, and answering a question, through the game's own window (each
-- needs the player's click; a refusal just leaves the window as it is).
local function advance() if _G.dialog then _G.dialog.next() end end
local function choose(i) if _G.dialog then _G.dialog.choose(i) end end

-- Where the box stands in for the game's window: in The World, and (unless
-- turned off) the new game's setup and the desktop, where the tutorial's and
-- the story's first messages come.
function SUI.dialog_mode_ok()
  local m = game.mode
  if m == nil or m == "world" then return true end
  -- (the log-in screen, the desktop, a new game's setup, the opening: wherever
  -- the game puts up a message outside The World; not while it boots)
  return settings.dialog.outside_world ~= false and m ~= "boot"
end

-- Narration (a message with no window, as Kite's thoughts after Helba): white
-- lines centred on the picture, no box, a blinking page marker; a click
-- anywhere goes on, as in the game.
SUI.register_window("Aether Narration", "Narration (Kite's thoughts, over the whole picture)",
  { fixed = true, no_hide = true, note = "Covers the picture while it shows: nothing to place." })
local function narration(d)
  local f, g = settings.dialog, settings.global
  local scr = game.screen
  ui.set_next_window_pos(scr.x, scr.y, "always")
  ui.set_next_window_size(scr.w, scr.h, "always")
  if ui.begin_window("Aether Narration", { no_title = true, no_background = true, no_move = true,
      no_resize = true, no_scrollbar = true, no_collapse = true }) then
    ui.set_window_font_scale(g.font_scale * g.scale * f.scale * f.text_scale)
    local fs = ui.font_size()
    local lines = lines_of(d.text)
    local lh = fs * 1.5
    local cx = (d.x and d.w) and (d.x + d.w / 2) or (scr.x + scr.w / 2)
    local top = (d.y and d.h) and (d.y + d.h / 2 - #lines * lh / 2) or (scr.y + scr.h / 2 - #lines * lh / 2)
    if d.waiting then
      ui.set_cursor_pos(0, 0)
      if ui.invisible_button("##narration_go", scr.w, scr.h) then advance() end
    end
    local dl = ui.draw_list("window")
    for i, l in ipairs(lines) do
      local tw = ui.text_size(l)
      dl:text(cx - tw / 2 + 1, top + (i - 1) * lh + 1, SUI.c(0xff000000), l)
      dl:text(cx - tw / 2, top + (i - 1) * lh, SUI.c(0xffffffff), l)
    end
    if d.waiting then
      local sc = ui.scale()
      local k = 0.5 + 0.5 * math.sin(ui.time() * 6)
      local my = top + #lines * lh + 6 * sc + k * 3 * sc
      dl:triangle_filled(cx - 6 * sc, my - 4 * sc, cx + 6 * sc, my - 4 * sc, cx, my + 4 * sc,
        SUI.c(0x00ffffff | (math.floor(160 + 95 * k) << 24)))
    end
  end
  ui.end_window()
end

function SUI.dialog_box()
  local f = settings.dialog
  local d = game.dialog
  local layout = ui.layout_mode()
  if d and d.kind == "narration" and d.text ~= nil and not layout then
    if SUI.menu_replaced then return end
    SUI.dialog_drawn = ui.time()
    return narration(d)
  end
  local has_text = d and d.text ~= nil
  -- An Aether menu up shows the game's words itself (a keeper's greeting, a
  -- menu's help line): the box would only repeat them.
  -- (except the tutorial's: Orca's words stay in the dialog box, apart from
  -- the lesson's window, as the game shows them)
  if has_text and SUI.menu_replaced and not (game.tutorial or SUI.menu_words_in_box) then has_text = false end
  if not has_text and not layout then return end
  if not has_text then d = SAMPLE end
  -- It *is* the dialog: it never fades or lets clicks through for one.
  local alpha, fade = SUI.alpha, SUI.dialog_fade
  SUI.alpha, SUI.dialog_fade = 1, false
  if has_text then SUI.dialog_drawn = ui.time() end
  SUI.window("dialog", true, function(sc)
    local g = settings.global
    ui.set_window_font_scale(g.font_scale * g.scale * f.scale * f.text_scale)
    local w = f.width * SUI.sx
    local fs = ui.font_size()
    local ch = speaker_char(d)
    local pw = fs * (f.lines + 1.5)
    local choices = d.choices
    if (not choices or #choices == 0) and d.kind == "choice" and menu and menu.options then
      local ok, o = pcall(menu.options)
      if ok and o and o.items then choices = {} for i, it in ipairs(o.items) do choices[i] = it.label end end
    end
    local function body()
      local tw = w - ((f.portrait and ch) and (pw + 10 * sc) or 0)
      if d.speaker then ui.text_colored(g.target_color, tostring(d.speaker)) end
      ui.push_text_wrap(ui.cursor_pos() + tw)
      local lines = lines_of(d.text)
      -- (the game's "?" button marks, drawn as the button where it's known)
      local tut = game.tutorial
      local button = tut and tut.step == "press" and tut.button or nil
      for _, l in ipairs(lines) do
        local m = game.tutorial and SUI.tutorial_mark(l)
          or SUI.mark_buttons(l, button) or l
        if m:find("{[^{}]+}") then SUI.glyph_text(m) else ui.text_wrapped(l) end
      end
      -- The mouse camera's way, after Orca's camera lesson lines.
      local hint = SUI.camera_hint(SUI.joined(d.full or d.text, " "))
      if hint then SUI.glyph_text(hint, g.target_color) end
      ui.pop_text_wrap()
      -- Room for the box's usual number of lines, so it doesn't jump in size.
      local used = #lines + (d.speaker and 1 or 0)
      if used < f.lines + 1 then ui.dummy(tw, (f.lines + 1 - used) * (fs + 2)) end
      ui.dummy(tw, 1)
    end
    ui.begin_group()
    if f.portrait and ch then SUI.with_portrait(ch, true, pw, body) else body() end
    ui.end_group()
    -- Clicking the box goes on (while it waits, and there are no choices).
    local waiting = d.waiting and not (choices and #choices > 0)
    if waiting and f.click_anywhere and not layout and ui.is_item_clicked(0) then advance() end
    if waiting then
      -- The waiting marker, blinking in the bottom corner.
      local dl = ui.draw_list("window")
      local x, y = ui.cursor_screen_pos()
      local k = 0.5 + 0.5 * math.sin(ui.time() * 6)
      local mx, my = x + w - 12 * sc, y - 10 * sc + k * 3 * sc
      dl:triangle_filled(mx - 6 * sc, my - 4 * sc, mx + 6 * sc, my - 4 * sc, mx, my + 4 * sc,
        SUI.c((g.target_color & 0xffffff) | (math.floor(160 + 95 * k) << 24)))
    end
    -- Choices, as buttons.
    if choices and #choices > 0 and not layout then
      for i, c in ipairs(choices) do
        if i > 1 then ui.same_line() end
        local here = d.selected == i
        if here then ui.push_style_color("button", (settings.global.target_color & 0xffffff) | 0x90000000) end
        if ui.button(tostring(c) .. "##dlgchoice" .. i) then choose(i) end
        if here then ui.pop_style_color(1) end
      end
    end
  end)
  SUI.alpha, SUI.dialog_fade = alpha, fade
end

-- Each finished page into Aether's chat window, once: what NPCs and the
-- story say ("npc"), the game's notices ("system").
local last_logged
local function log_page(d)
  if not (d and d.waiting and settings.dialog.to_chat) then return end
  if SUI.menu_replaced and not d.speaker then return end   -- (a menu's help line)
  local t = d.full or d.text
  t = SUI.joined(t, " ")
  local id = tostring(d.speaker) .. "|" .. t
  if t == "" or id == last_logged then return end
  last_logged = id
  SUI.chat_add({ name = d.speaker or (d.kind == "notice" and "Notice" or ""), text = t,
                 kind = (d.kind == "notice" or not d.speaker) and "system" or "npc" })
end

on("frame", function()
  local f = settings.dialog
  if game.valid and settings.global.enabled then log_page(game.dialog) end
  do
    -- Hidden only while Aether can show what it says.
    local d = game.dialog
    -- (and only while Aether's box really shows, or an Aether menu shows its
    -- words: never no text at all)
    local shown = (SUI.dialog_drawn and ui.time() - SUI.dialog_drawn < 0.2) or SUI.menu_replaced
    local mine = settings.global.enabled and f.enabled and d and d.text ~= nil and shown
    if mine then hud.hide("message_window") else hud.show("message_window") end
  end
end)

function SUI.dialog_page(f)
  E.chk(f, "enabled", "Show the dialog box")
  E.chk(f, "outside_world", "Also outside The World (log-in screen, desktop, new game, opening)")
  E.chk(f, "portrait", "The speaker's portrait"); ui.same_line(); E.chk(f, "click_anywhere", "Click the box to go on")
  E.sld(f, "text_scale", "Text size", 0.5, 4, "%.1fx")
  E.sldi(f, "width", "Width", 320, 1800)
  E.sldi(f, "lines", "Lines of room", 2, 6)
  E.chk(f, "to_chat", "Also put each page in the chat window")
end
