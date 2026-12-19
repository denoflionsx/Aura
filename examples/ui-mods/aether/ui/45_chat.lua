-- A chat window to replace the overlay's (online sessions), with
-- the game's own lines too (NPCs, notices) and tabs to sort them.
--
-- The runtime keeps the keyboard side: T opens the chat, the keyboard goes
-- only to it while it's open, Esc closes it. This window draws the lines and
-- the text box, and sends what the player typed when they press Enter or
-- click Send (chat.say acts only then, like input.press).

local E = SUI.edit
local chk, sld, sldi, col = E.chk, E.sld, E.sldi, E.col

local MAX = 70   -- the game's chat bubble: printable ASCII, 70 characters

local function api() local c = _G.chat; return type(c) == "table" and c or nil end

local lines = {}       -- this window's scrollback: { name, text, self, t, kind }

-- The tabs: the player's own (Settings > Chat), each showing the kinds of
-- line ticked for it.
local CATS = { "player", "tell", "party", "npc", "system", "loot", "levelup" }
local CAT_NAME = { player = "Players (everyone)", tell = "Tells", party = "Party (chatter and party channel)",
                   npc = "NPCs and the story", system = "The game's notices", loot = "Items obtained and discarded",
                   levelup = "Level ups" }
local function all_cats() local t = {} for _, k in ipairs(CATS) do t[k] = true end return t end
local function default_tabs()
  return { { name = "All", kinds = all_cats() }, { name = "Players", kinds = { player = true, tell = true } },
           { name = "Party", kinds = { party = true } }, { name = "NPCs", kinds = { npc = true } },
           { name = "System", kinds = { system = true, loot = true, levelup = true } } }
end
local function tabs()
  local f = settings.chat
  if type(f.tabs) ~= "table" or #f.tabs == 0 then
    f.tabs = default_tabs()
    -- (the old All tab's kinds carry over)
    for k, v in pairs(f.show or {}) do
      if v == false then f.tabs[1].kinds[k] = nil; if k == "system" then f.tabs[1].kinds.loot = nil; f.tabs[1].kinds.levelup = nil end
      elseif k == "player" and v == false then f.tabs[1].kinds.tell = nil end
    end
  end
  return f.tabs
end
local function cat(l)
  if l.tell then return "tell" end
  if l.levelup then return "levelup" end
  if l.item then return "loot" end
  if l.kind == "party" or l.channel == "party" then return "party" end
  return l.kind or "system"
end
local function in_tab(l)
  local ts = tabs()
  local t = ts[settings.chat.tab] or ts[1]
  return t.kinds[cat(l)] == true
end
local last_line_t = -1e9
local offset = 0       -- how many lines the player has scrolled up
local bottom_h = 0     -- the height of what's under the lines (measured each frame)
local right_w = 200    -- the width of the count, Send and Emoji after the text box (measured)
local fit_n, used_h     -- how many lines fit the panel, and the height they took (measured each frame)
local typed = ""
local was_open = false
local R = SUI.chat_rich
local copy_text = nil   -- a line (or link) put in the copy box: select it and Ctrl+C
local copied_t = -1e9   -- when a click last put a line on the clipboard
local who = nil         -- the player whose name was right-clicked: their actions
local tell_to = nil     -- sending a tell (private message) to this player
-- A tell started from elsewhere (the Players window): the chat opens on it.
function SUI.chat_tell(name)
  tell_to = name
  settings.chat.hidden = false
  if type(_G.chat) == "table" and chat.open and not chat.is_open() then chat.open() end
end
local picker = false    -- the emoji picker open
local channel = "all"   -- where a line goes: "all" or "party" (chat.channels)
local chat_err = nil    -- why the last line wasn't sent ("no such player")

-- The time a line came, from the computer's clock (ui.clock: hour, minute,
-- second, local). A runtime without it has no time to show: lines go without.
local function clock()
  if ui.clock then
    local ok, h, m, sec = pcall(ui.clock)
    if ok and h then return h, m, sec end
  end
end
local function stamp()
  local h, m, sec = clock()
  if not h then return nil end
  return { h, m, sec or 0 }
end
-- As the settings ask: 12- or 24-hour, with or without seconds.
local function stamp_text(at)
  local f = settings.chat
  local h, m, sec = at[1], at[2], at[3]
  local suffix = ""
  if f.stamp_12h then suffix = h < 12 and " AM" or " PM"; h = (h % 12 == 0) and 12 or h % 12 end
  local t = f.stamp_12h and ("%d:%02d"):format(h, m) or ("%02d:%02d"):format(h, m)
  if f.stamp_seconds then t = t .. (":%02d"):format(sec) end
  return "[" .. t .. suffix .. "]"
end
local function muted(name)
  for _, m in ipairs(settings.chat.muted) do if m == name then return true end end
  return false
end

local function add(l)
  if muted(l.name) then return end
  -- An online player's line comes twice, as a chat line and as a speech
  -- bubble (59_bubbles.lua): keep one, as the player's.
  local now = ui.time()
  for i = #lines, math.max(1, #lines - 5), -1 do
    local o = lines[i]
    if now - o.t > 3 then break end
    if o.name == (l.name or "?") and o.text == (l.text or "") and o.tell == (l.tell == true) then
      if (l.kind or "player") == "player" then o.kind = "player" end
      return
    end
  end
  -- (a chat line carries when it came in: lines from before the mod loaded too)
  local tm = type(l.time) == "table" and l.time.hour and { l.time.hour, l.time.minute or 0, l.time.second or 0 } or stamp()
  lines[#lines + 1] = { name = l.name or "?", text = l.text or "", self = l.self == true, t = ui.time(), at = tm, kind = l.kind or "player",
                         tell = l.tell == true, to = l.to, channel = l.channel, item = l.item, verb = l.verb }
  last_line_t = ui.time()
  if offset > 0 then offset = offset + 1 end  -- keep the player's place while they read back
  local keep = settings.chat.history
  while #lines > keep do table.remove(lines, 1) end
end

-- (Other files' lines, such as the party's speech bubbles: 59_bubbles.lua.)
SUI.chat_add = add

-- New lines: the chat event (players' lines are kind "player").
on("chat", function(l) add(l) end)

-- Items picked up, as a system line: "You obtain Health Drink x2." with the
-- item's name in its own colour (hover it for the item's tooltip).
on("pickup", function(ev)
  if not settings.chat.pickups then return end
  local n = ev.count or 1
  local it = { name = ev.name or "?", category = ev.category, id = ev.id, count = n }
  add({ name = "", kind = "system", item = it,
        text = "You obtain " .. it.name .. (n > 1 and (" x" .. n) or "") .. "." })
end)

-- Items thrown away (Bag full's choice, the inventory's Discard), once the
-- game has done it: "You discard Antidote x2." (SUI.pending_drop is what was asked.)
on("menu_act", function(ev)
  local p = SUI.pending_drop
  if not (p and ev.action == p.action) then return end
  SUI.pending_drop = nil
  if not ev.ok then return end
  local n = p.count or 1
  local it = { name = p.item.name or "?", category = p.item.category, id = p.item.id, count = n }
  add({ name = "", kind = "system", item = it, verb = "You discard",
        text = "You discard " .. it.name .. (n > 1 and (" x" .. n) or "") .. "." })
end)

-- Each source's text colour.
local function text_color(l)
  local f = settings.chat
  if l.tell then return f.tell_color end
  if l.channel == "party" or l.kind == "party" then return f.party_color end
  if l.item then return f.loot_color end
  if l.kind == "npc" then return f.npc_text_color end
  if l.kind == "system" then return f.system_text_color end
  return f.say_color
end

-- Each player's name in its own colour, the same every time.
local NAME_COLORS = { 0xffffb060, 0xff80e0a0, 0xffa0b0ff, 0xffff80c0, 0xffe0e070, 0xff70d8e0, 0xffd0a0ff, 0xffffd090 }
local function name_color(l)
  local f = settings.chat
  if l.self then return f.self_color end
  if l.kind == "npc" then return f.npc_color end
  if l.kind == "system" then return f.system_color end
  if not f.name_colors then return f.other_color end
  local h = 0
  for i = 1, #l.name do h = (h * 31 + l.name:byte(i)) % 9973 end
  return NAME_COLORS[h % #NAME_COLORS + 1]
end

-- What the game can show: printable ASCII, at most MAX characters.
local function clean(text)
  return (text:gsub("[^\32-\126]", "")):sub(1, MAX)
end

function SUI.chat()
  local f = settings.chat
  local c = api()
  local layout = ui.layout_mode()
  if not c and not layout and #lines == 0 then return end
  local open = c and c.is_open() or false
  if open and not was_open then offset = 0 end
  was_open = open
  local recent = ui.time() - last_line_t < f.fade_after
  if not (open or f.always or recent or layout) then return end
  -- Hidden (the action bar's Chat button): only while typing, and in layout mode.
  if f.hidden and not open and not layout then return end

  ui.set_next_window_bg_alpha((open or layout) and f.alpha_open or f.alpha_closed)
  -- (the whole window, text too, when it isn't being typed in)
  local op = (open or layout) and 1 or (f.opacity or 1)
  ui.push_style_var("alpha", math.max(0.1, op))
  -- While the player types, the chat never steps aside: no fading and no
  -- click-through for a game dialog (the game's message window is often up),
  -- or the text box couldn't take the keyboard.
  local alpha, fade = SUI.alpha, SUI.dialog_fade
  if open then SUI.alpha, SUI.dialog_fade = 1, false end
  SUI.window("chat", open or (c ~= nil and c.open ~= nil), function(sc)
    -- Fixed size: as wide as the window, as many lines as fit above the text box.
    local w, nlines = f.width * SUI.sx, f.lines
    if SUI.fixed then
      local aw, ah = ui.content_region_avail()
      local lh = select(2, ui.text_size("Ag")) + settings.global.spacing * ui.scale()
      w = aw
      -- (the lines' panel takes the height that's left once the tabs are
      -- drawn, less what went under it last frame, measured: the copy box,
      -- a player's actions, the text box and its buttons, the emoji picker)
      nlines = math.max(1, math.floor((ah - lh * 1.6 - bottom_h) / lh))
    end
    -- The tabs, then the lines the open tab shows; who's online at the end.
    local ntabs = 0
    for i, t in ipairs(layout and {} or tabs()) do
      ntabs = i   -- (in layout mode nothing here may take the mouse)
      if i > 1 then ui.same_line() end
      local on_ = f.tab == i
      if on_ then ui.push_style_color("button", SUI.c((settings.global.target_color & 0xffffff) | 0x90000000)) end
      if ui.small_button(tostring(t.name) .. "##chattab" .. i) then f.tab, offset = i, 0 end
      if on_ then ui.pop_style_color(1) end
    end
    if not layout and type(game.players) == "table" and #game.players > 0 then
      if ntabs > 0 then ui.same_line() end
      ui.text_disabled(("%d online"):format(#game.players))
      if ui.is_item_hovered() then
        local names = {}
        for _, p in ipairs(game.players) do
          names[#names + 1] = ("%s  Lv %s %s%s"):format(tostring(p.name), tostring(p.level or "?"), tostring(p.job_name or ""),
            p.in_party and "  (party)" or "")
        end
        ui.tooltip(table.concat(names, "\n") .. "\n\nClick: the Players window")
      end
      if ui.is_item_clicked(0) then settings.players.open = true end
    end
    local shown = {}
    for _, l in ipairs(lines) do if in_tab(l) then shown[#shown + 1] = l end end
    if #shown == 0 and SUI.preview_on() then shown = SUI.preview_chat(ui.time()) end
    if not c and #shown == 0 then
      ui.text_disabled("Chat (waiting for the runtime's chat API)")
      ui.dummy(w, 1)
      return
    end
    local me = game.player and game.player.name
    offset = math.max(0, math.min(offset, math.max(0, #shown - 1)))
    local last = #shown - offset
    -- How many lines fit the panel: measured, not guessed. Each frame the
    -- lines drawn are measured, and the count goes up while there's room for
    -- another and down when they overflow (long lines wrap over several rows).
    local lh = select(2, ui.text_size("Ag")) + settings.global.spacing * ui.scale()
    local panel_h = nlines * lh
    fit_n = math.max(1, math.min(fit_n or nlines, #shown > 0 and #shown or 1, 400))
    local first = math.max(1, last - fit_n + 1)
    local online = c and (not c.active or c.active())
    if #shown == 0 then
      ui.text_disabled(open and "No messages yet." or (online and "Chat" or "Chat: offline. It works in an online session (F4: Online)."))
    end
    -- The lines in a panel of their own, nlines high: the tabs above stay put,
    -- and it always ends on the newest line unless the player scrolls back
    -- (the mouse wheel over it, or Older / Newer).
    local panel_px = nlines * lh
    if SUI.fixed then
      local _, ah2 = ui.content_region_avail()
      panel_px = math.max(lh, ah2 - bottom_h)
      panel_h = panel_px
    end
    local panel_open = ui.begin_child("chatlines", w, panel_px, false)
    if panel_open and not layout and ui.is_window_hovered() then
      local wheel = ui.mouse_wheel and ui.mouse_wheel() or 0
      if wheel > 0 then offset = math.min(#shown - 1, offset + 3) elseif wheel < 0 then offset = math.max(0, offset - 3) end
    end
    -- (bottom-aligned: the room the lines left last frame goes above them)
    local gap = math.max(0, panel_h - (used_h or panel_h) - lh * 0.25)
    if gap > 1 then ui.dummy(1, gap) end
    local _, ly0 = ui.cursor_pos()
    if f.wrap then ui.push_text_wrap(ui.cursor_pos() + w) end
    local x0 = ui.cursor_screen_pos()
    for i = first, last do
      local l = shown[i]
      ui.push_id(i)
      local fresh = true
      if f.timestamps and l.at then ui.text_disabled(stamp_text(l.at)); fresh = false end
      if l.name ~= "" then
        if not fresh then ui.same_line() end
        if l.tell then   -- a tell: "To name:" for the sender's copy, "From name:" otherwise
          ui.text_colored(SUI.c(f.tell_color), l.to and ("To " .. tostring(l.to) .. ":") or ("From " .. tostring(l.name) .. ":"))
        elseif l.channel == "party" then
          ui.text_colored(SUI.c(f.party_color), "[Party] " .. l.name .. ":")
        else
          ui.text_colored(SUI.c(name_color(l)), l.name .. ":")
        end
        fresh = false
        -- Right-click a player's name: mention them, send a tell, mute them.
        if not layout and not l.self and l.kind == "player" and ui.is_item_clicked(1) then who = l.name end
        if not layout and l.kind == "player" and ui.is_item_hovered() then ui.tooltip("Right-click: mention, tell, mute") end
        ui.same_line(); ui.dummy(0, 0); ui.same_line(0, 0)   -- (a space after the name)
      end
      local mention = f.highlight and me and not l.self and l.text:lower():find(me:lower(), 1, true)
      local tc = mention and f.highlight_color or text_color(l)
      local got
      if l.item then
        -- "You obtain [item] x2.": the name in the item colour, its tooltip on hover.
        if not fresh then ui.same_line() end
        ui.text_colored(SUI.c(tc), l.verb or "You obtain")
        ui.same_line(); ui.text_colored(SUI.c(f.item_color), l.item.name)
        if not layout and ui.is_item_hovered() then SUI.item_tooltip(l.item) end
        ui.same_line(0, 0)
        ui.text_colored(SUI.c(tc), ((l.item.count or 1) > 1 and (" x" .. l.item.count) or "") .. ".")
      else
        got = R.draw(R.tokens(l.text), x0, w, tc, fresh)
      end
      if not layout and got then
        if type(got) == "table" then
          if ui.open_url then ui.open_url(got.url) else copy_text = got.url end
        else
          local line = (l.name ~= "" and (l.name .. ": ") or "") .. l.text
          if ui.set_clipboard and ui.set_clipboard(line) ~= false then copied_t = ui.time() else copy_text = line end
        end
      end
      ui.pop_id()
    end
    if f.wrap then ui.pop_text_wrap() end
    local _, ly1 = ui.cursor_pos()
    local h_used = ly1 - ly0
    used_h = h_used
    if h_used > panel_h - lh * 0.25 and fit_n > 1 then fit_n = fit_n - 1
    elseif h_used + lh * 1.5 <= panel_h and first > 1 then fit_n = fit_n + 1 end
    ui.end_child()
    local _, below_y0 = ui.cursor_pos()
    if not layout and ui.time() - copied_t < 1.5 then ui.text_disabled("Copied.") end
    -- The copy box: the clicked line, to select and copy (Ctrl+A, Ctrl+C).
    if copy_text and not layout then
      ui.set_next_item_width(w - 40 * sc)
      local cc, ct = ui.input_text("##chatcopy", copy_text, 4096, { hint = "Select, then Ctrl+C" })
      if cc then copy_text = ct end   -- (edits only change this box)
      ui.same_line(); if ui.small_button("x##copy") then copy_text = nil end
      if ui.is_item_hovered() then ui.tooltip("Select the text and press Ctrl+C to copy it.") end
      if ui.set_clipboard then
        ui.same_line(); if ui.small_button("Copy##copy") then ui.set_clipboard(copy_text); copy_text = nil; copied_t = ui.time() end
      end
    end
    -- A right-clicked player's actions.
    if who and not layout then
      ui.text_colored(SUI.c(f.other_color), who); ui.same_line()
      if ui.small_button("Mention##who") then
        typed = clean("@" .. who .. " " .. typed); tell_to = nil
        if not open and c and c.open then c.open() end
        who = nil
      end
      ui.same_line()
      if c and c.tell then
        if ui.small_button("Tell##who") then
          tell_to = who; who = nil
          if not open and c.open then c.open() end
        end
      else
        ui.text_disabled("Tell"); if ui.is_item_hovered() then ui.tooltip("This runtime can't send private messages.") end
      end
      if who then
        ui.same_line()
        if ui.small_button("Mute##who") then if not muted(who) then f.muted[#f.muted + 1] = who end; who = nil end
        ui.same_line(); if ui.small_button("x##who") then who = nil end
      end
    end
    if offset > 0 then
      ui.text_disabled(string.format("(%d newer below: click for the latest)", offset))
      if ui.is_item_clicked(0) then offset = 0 end
    end
    ui.dummy(w, 1)

    if not open and not layout and c and c.active and c.active() then
      -- The text box, always there: while the chat is closed it's drawn dimmed
      -- (the game keeps the keyboard), with what was being typed; a click
      -- opens the chat as T does, and the real box takes over in its place.
      local bw = w
      local bh = ui.font_size() + 8 * ui.scale()
      local x, y = ui.cursor_screen_pos()
      local clicked = ui.invisible_button("##chatbox", bw, bh)
      local hov = ui.is_item_hovered()
      local dl = ui.draw_list("window")
      local g = settings.global
      dl:rect_filled(x, y, x + bw, y + bh, SUI.c(hov and 0x80303a48 or 0x60202830), g.rounding)
      dl:rect(x, y, x + bw, y + bh, SUI.c(hov and g.target_color or g.border_color), g.rounding, 1)
      local pad = 6 * ui.scale()
      local shown_text = typed ~= "" and typed or (tell_to and ("A tell to " .. tell_to) or "Click or press T to chat")
      -- (a long line shows its end, as the box would with the cursor there)
      while #shown_text > 1 and ui.text_size(shown_text) > bw - 2 * pad do shown_text = shown_text:sub(2) end
      dl:text(x + pad, y + 4 * ui.scale(), SUI.c(typed ~= "" and 0xffc8c8c8 or 0xff808080), shown_text)
      if clicked and c.open then c.open() end
    end
    if open and not layout then   -- (in layout mode nothing here may take the mouse)
      -- (older lines: the mouse wheel over them)
      -- One row: the channel (or the tell's name), the text box, then the
      -- count, Send and Emoji, whose widths are measured each frame so the box
      -- takes exactly what's left.
      local x_start = ui.cursor_screen_pos()
      if tell_to then
        ui.text_colored(SUI.c(f.tell_color), "Tell " .. tell_to .. ":"); ui.same_line()
        if ui.small_button("x##tell") then tell_to = nil end
        ui.same_line()
      else
        -- The default channel, kept in the settings: Global, or Party while
        -- Kite is in a party with players (Global otherwise, whatever's chosen).
        local has_party = false
        for _, v in ipairs(c.channels and c.channels() or {}) do if v == "party" then has_party = true end end
        channel = (has_party and f.channel == "party") and "party" or "all"
        if channel == "party" then ui.push_style_color("button", SUI.c((f.party_color & 0xffffff) | 0x90000000)) end
        if ui.button((channel == "party" and "Party" or "Global") .. "##chan") then
          if has_party then f.channel = (f.channel == "party") and "all" or "party" else f.channel = "all" end
        end
        if channel == "party" then ui.pop_style_color(1) end
        if ui.is_item_hovered() then
          ui.tooltip(has_party and "Where your lines go. Click to switch between Global (everyone) and Party.\n/p text: the party; /s text: everyone, whatever this says."
            or "Global: everyone in the session. Party is there while you're in a party with other players.")
        end
        ui.same_line()
      end
      local left_w = ui.cursor_screen_pos() - x_start
      ui.set_next_item_width(math.max(80 * ui.scale(), w - left_w - right_w))
      local changed, text, entered = ui.input_text("##say", typed, MAX,
        { enter = true, focus = c.just_opened and c.just_opened(),
          hint = tell_to and ("A tell to " .. tell_to) or (channel == "party") and "To the party (Enter to send)" or "Say something (Enter to send, Esc to close)" })
      if changed then typed = clean(text) end
      ui.same_line()
      local x_right = ui.cursor_screen_pos()
      if f.counter then
        ui.text_colored(SUI.c(#typed >= MAX and 0xffff8060 or 0xff909090), string.format("%d/%d", #typed, MAX))
        ui.same_line()
      end
      local send = SUI.button("Send##chat", nil, nil)
      if f.emoji then
        ui.same_line()
        if SUI.button((picker and "Emoji v" or "Emoji") .. "##chat", nil, nil) then picker = not picker end
      end
      ui.same_line(0, 0)
      right_w = ui.cursor_screen_pos() - x_right
      ui.new_line()
      -- An empty Enter closes the chat (with the chat kept open after a line,
      -- that's the way out besides Esc).
      if entered and typed == "" and c.close then c.close() end
      if (entered or send) and typed ~= "" then
        -- "/tell name text" (or "/t") sends a tell too, as the overlay's chat box does.
        -- "/p text" to the party, "/s text" to everyone, whatever the picker says.
        local tname, ttext = typed:match("^/te?l?l?%s+(%S+)%s+(.+)$")
        local to, msg, ch = tell_to, typed, channel
        if tname and c.tell then to, msg = tname, ttext end
        local pm = typed:match("^/p%s+(.+)$") or typed:match("^/party%s+(.+)$"); if pm then msg, ch, to = pm, "party", nil end
        local sm = typed:match("^/s%s+(.+)$"); if sm then msg, ch, to = sm, "all", nil end
        -- (request 59: the chat stays open for the next line, if wanted;
        -- an older runtime ignores the options and closes it)
        local opts = f.keep_open and { keep_open = true } or nil
        local ok, why
        if to and c.tell then ok, why = c.tell(to, msg, opts)
        elseif ch == "party" then ok, why = c.say(msg, "party", opts)
        else ok, why = c.say(msg, "all", opts) end
        if ok then typed = ""; offset = 0; chat_err = nil else chat_err = why end
      end
      if chat_err then ui.text_colored(SUI.c(0xffff8060), tostring(chat_err)) end
      -- The emoji picker: a click puts its code in the line (as ASCII, so it
      -- fits the game's chat; other Aether players see the picture).
      if picker and f.emoji then
        local s = ui.font_size() * 1.6
        for i, n in ipairs(R.NAMES) do
          if (i - 1) % 12 ~= 0 then ui.same_line() end
          R.emoji(n, s)
          if ui.is_item_hovered() then ui.tooltip(":" .. n .. ":") end
          if ui.is_item_clicked(0) then
            local code = ":" .. n .. ":"
            local sep = (typed == "" or typed:sub(-1) == " ") and "" or " "
            if #typed + #sep + #code <= MAX then typed = typed .. sep .. code end
          end
        end
      end
    end
    -- (what went under the lines this frame, for the next frame's panel)
    local _, below_y1 = ui.cursor_pos()
    bottom_h = math.max(0, below_y1 - below_y0)
  end)
  ui.pop_style_var(1)
  SUI.alpha, SUI.dialog_fade = alpha, fade
end

-- Every frame, whether or not the window shows now (visibility rules): keep
-- the overlay's chat window replaced, and keep collecting lines.
on("frame", function()
  local c = api()
  if not c or not settings.global.enabled or not settings.chat.enabled then return end
  c.replace()   -- for this frame: stop calling it and the overlay's window is back
end)

-- Settings page ---------------------------------------------------------------

local mute_name = ""

function SUI.chat_page(f)
  chk(f, "enabled", "Replace the chat window"); ui.same_line(); chk(f, "background", "Background")
  sldi(f, "width", "Width", 200, 1200)
  sldi(f, "lines", "Lines shown", 2, 30); sldi(f, "history", "Lines kept", 20, 1000)
  ui.spacing()
  chk(f, "always", "Always show it"); ui.same_line(); chk(f, "hidden", "Hidden (the action bar's Chat button)")
  if not f.always then sldi(f, "fade_after", "Hide this long after a line (seconds)", 2, 60) end
  sld(f, "alpha_open", "Background while typing", 0, 1); sld(f, "alpha_closed", "Background otherwise", 0, 1)
  sld(f, "opacity", "Whole window (text too) while not typing", 0.1, 1)
  ui.spacing()
  chk(f, "keep_open", "Keep the chat open after sending a line (an empty Enter or Esc closes it)")
  chk(f, "wrap", "Wrap long lines"); ui.same_line()
  chk(f, "counter", "Character count")
  chk(f, "timestamps", "Timestamps")
  if f.timestamps then
    ui.same_line(); chk(f, "stamp_12h", "12-hour"); ui.same_line(); chk(f, "stamp_seconds", "Seconds")
  end
  chk(f, "name_colors", "A colour for each player")
  col(f, "self_color", "Your name"); if not f.name_colors then col(f, "other_color", "Others' names") end
  col(f, "npc_color", "NPCs' names"); col(f, "system_color", "Notices' names")
  ui.spacing(); ui.text("Text, by where it comes from")
  col(f, "say_color", "Everyone (players)"); col(f, "party_color", "Party")
  col(f, "tell_color", "Tells"); col(f, "npc_text_color", "NPCs and the story")
  col(f, "system_text_color", "The game's notices")
  chk(f, "pickups", "Items picked up, in the chat (\"You obtain ...\")")
  if f.pickups then col(f, "loot_color", "Pickup lines"); col(f, "item_color", "Item names") end
  ui.spacing(); ui.text("Rich lines")
  chk(f, "emoji", "Emoji (:fire: and the picker)"); ui.same_line(); chk(f, "emoticons", "Emoticons as emoji (:) <3 xD)")
  chk(f, "links", "Links underlined (click to open or copy)"); ui.same_line(); chk(f, "click_copy", "Click a line to copy it")
  col(f, "link_color", "Links"); col(f, "youtube_color", "YouTube links")
  ui.text_disabled("Right-click a player's name to mention them, send a tell or mute them. /tell name text (or /t) sends a tell; /p text to the party, /s text to everyone.")
  ui.spacing(); ui.text("Tabs")
  local ts = tabs()
  local remove, up
  for i, t in ipairs(ts) do
    ui.push_id("tab" .. i)
    ui.set_next_item_width(140 * ui.scale())
    local cn, nv = ui.input_text("##name", tostring(t.name), 24)
    if cn then t.name = nv end
    ui.same_line(); if i > 1 and ui.small_button("Up") then up = i end
    ui.same_line(); if #ts > 1 and ui.small_button("Remove") then remove = i end
    for j, k in ipairs(CATS) do
      if j > 1 and (j - 1) % 3 ~= 0 then ui.same_line() end
      local c3, v3 = ui.checkbox(CAT_NAME[k] .. "##k" .. k, t.kinds[k] == true)
      if c3 then t.kinds[k] = v3 or nil end
    end
    ui.separator()
    ui.pop_id()
  end
  if up then ts[up], ts[up - 1] = ts[up - 1], ts[up] end
  if remove then table.remove(ts, remove); if f.tab > #ts then f.tab = #ts end end
  if ui.small_button("Add a tab") then ts[#ts + 1] = { name = "Tab " .. (#ts + 1), kinds = {} } end
  ui.same_line(); if ui.small_button("Back to the usual tabs") then f.tabs = default_tabs(); f.tab = 1 end
  ui.spacing()
  chk(f, "highlight", "Highlight lines that mention you")
  if f.highlight then col(f, "highlight_color", "Mentions") end
  ui.spacing(); ui.separator()
  ui.text("Muted players")
  local unmute
  for i, n in ipairs(f.muted) do
    ui.push_id(i)
    ui.text(n); ui.same_line()
    if ui.small_button("Unmute") then unmute = i end
    ui.pop_id()
  end
  if unmute then table.remove(f.muted, unmute) end
  ui.set_next_item_width(200 * ui.scale())
  local c2, v2 = ui.input_text("##mute", mute_name, 32); if c2 then mute_name = v2 end
  ui.same_line()
  if ui.button("Mute") and mute_name ~= "" and not muted(mute_name) then
    f.muted[#f.muted + 1] = mute_name; mute_name = ""
  end
  if ui.button("Clear this window's history") then lines, offset = {}, 0 end
end
