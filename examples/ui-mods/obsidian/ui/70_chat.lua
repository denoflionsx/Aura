-- The chat (online builds: chat is nil elsewhere): in place of the overlay's window
-- (chat.replace), a chat frame bottom left whose lines fade some seconds after they come
-- (on "chat") and stay while it's open; T opens it (the runtime's key), the box takes the keyboard
-- (input_text's focus on chat.just_opened), Enter sends (chat.say) and the box stays open for the
-- next line (opts.keep_open); an empty Enter closes it (chat.close), so does Esc (the runtime).
-- While it's closed a small box under it says so, and a click on it opens the chat (chat.open).
-- With it open, a click on a line picks it: Copy (ui.set_clipboard), Open link for a line with an
-- http(s) link (ui.open_url: the overlay asks the player the first time for a site), Tell (a
-- private line: "/tell name text" in the box, chat.tell). Tells show in their own colour, "to" or
-- "from". In a party, a picker beside the box sends to All or Party (chat.channels, chat.say's
-- channel; "/p text" and "/s text" too), and party lines are green, marked [Party].
-- Beside the box, how many players are online, and who on hover (game.players).
-- A player's line also has Block and Report; the count of who's online opens the players' window:
-- Tell, Block and Report for each, and whom you blocked, with Unblock.
-- API: chat.log/say/tell/channels/open/close/replace/just_opened/block/unblock/report/blocked, on("chat"), ui.set_clipboard,
-- ui.open_url, game.players. A server's staff have their tag before the name ([GM]: a line's and a
-- player's staff).

if not chat then return end

local text = ""
local last_line = -100
local picked = nil -- the line picked (its seq)
local channel = "all" -- where the box sends
local players_open = false
local report = nil -- the report being written: { name, why, note }

-- What the staff read (in English, as the overlay's own report window sends) and what the player sees.
local WHY = {
  { "harassment", "Harassment or threats" }, { "hate", "Hate" }, { "sexual", "Sexual content" }, { "violence", "Violence or self-harm" },
  { "spam", "Spam or scams" }, { "name/look", "Their name or look" }, { "other", "Something else" },
}
local FAILED = { offline = "not on this server", ["no such player"] = "no such player", ["say why"] = "plain letters only", ["no click"] = "try again" }

local function done(what, ok, why)
  if not ok then O.toast(what .. ": " .. (FAILED[why] or why or "it didn't go"), O.C.bad) end
  return ok
end

local function block(name)
  if done("Block", chat.block(name)) then O.toast("Blocked " .. name, O.C.good) end
end

local function blocked_names()
  local set, list = {}, chat.blocked and chat.blocked() or {}
  for _, n in ipairs(list) do set[n:lower()] = true end
  return list, set
end

-- An mmo server's staff, as the game's own window tags them (a line's and a player's staff).
local STAFF = { moderator = "[MOD] ", gm = "[GM] ", admin = "[ADMIN] " }
local function tagged(p) return (STAFF[p.staff or ""] or "") .. p.name end

local function link_in(t) return t:match("https?://[%w%-%._~:/%?#%[%]@!%$&'%(%)%*%+,;=%%]+") end

on("chat", function(line)
  last_line = ui.time()
  if not line.self then O.toast((line.tell and (tagged(line) .. " tells you") or tagged(line)) .. ": " .. line.text, line.tell and 0xffe89cff or O.C.text, "data_party") end
end)

-- The players' window: everyone online, and whom you blocked.
local function players_window()
  local title = "Obsidian: players"
  local cx, cy = O.at(0.5, 0.45)
  ui.set_next_window_pos(cx, cy, "appearing", 0.5, 0.5)
  ui.set_next_window_size(400 * O.k(title), 300 * O.k(title), "first")
  if O.begin(title, { no_title = true, no_saved = true }, nil, 12) then
    ui.text_colored(settings.accent, "Players online")
    ui.same_line()
    if ui.small_button("Close") then players_open = false end
    ui.separator()
    local list, set = blocked_names()
    local rows = 0
    for i, p in ipairs(game.players or {}) do
      if p.name and p.name ~= "" then
        rows = rows + 1
        ui.push_id(i)
        ui.text(tagged(p))
        ui.same_line()
        ui.text_disabled("Lv " .. p.level .. " " .. p.job_name)
        ui.same_line()
        if ui.small_button("Tell") then text = "/tell " .. p.name .. " " end
        if not set[p.name:lower()] then
          ui.same_line()
          if ui.small_button("Block") then block(p.name) end
        end
        ui.same_line()
        if ui.small_button("Report...") then report = { name = p.name, why = 1, note = "" } end
        ui.pop_id()
      end
    end
    if rows == 0 then ui.text_disabled("No one else is online.") end
    ui.separator()
    ui.text_colored(settings.accent, "Blocked")
    for i, n in ipairs(list) do
      ui.push_id(1000 + i)
      ui.text(n)
      ui.same_line()
      if ui.small_button("Unblock") and done("Unblock", chat.unblock(n)) then O.toast("Unblocked " .. n, O.C.good) end
      ui.pop_id()
    end
    if #list == 0 then ui.text_disabled("No one.") end
  end
  O.finish()
end

local function report_window()
  local title = "Obsidian: report"
  local cx, cy = O.at(0.5, 0.45)
  ui.set_next_window_pos(cx, cy, "always", 0.5, 0.5)
  if O.begin(title, { no_title = true, auto_resize = true, no_saved = true }, nil, 12) then
    local s = O.s
    ui.text_colored(settings.accent, "Report " .. report.name)
    for i, w in ipairs(WHY) do
      if ui.radio_button(w[2], report.why == i) then report.why = i end
    end
    -- ("/report NAME why: note" is one chat line of 70)
    local room = 70 - #"/report " - #report.name - 1 - #WHY[report.why][1] - 2
    ui.set_next_item_width(340 * s)
    local _
    _, report.note = ui.input_text("##note", report.note, math.max(1, room), { hint = "What happened? (you can leave this empty)" })
    ui.text_disabled("The staff also get what they wrote to everyone")
    ui.text_disabled("and to you in the last hour.")
    if O.button("##send", "Send report", 120 * s, 26 * s, true) then
      local why = WHY[report.why][1]
      if done("Report", chat.report(report.name, report.note ~= "" and why .. ": " .. report.note or why)) then report = nil end
    end
    ui.same_line()
    if O.button("##cancel", "Cancel", 90 * s, 26 * s) then report = nil end
  end
  O.finish()
end

on("frame", function()
  if not settings.chat or not chat.active() or not O.in_world() then return end
  chat.replace()
  local open = chat.is_open()
  local age = ui.time() - last_line
  local fade = open and 1 or math.max(0, math.min(1, (12 - age) / 2))
  local x, y = O.at(0.015, 0.93)
  if not open then
    -- The box that opens it: a click is the player's, as T is.
    local s = O.k("Obsidian: chat box")
    ui.set_next_window_pos(x, y, "always", 0, 1)
    if O.begin("Obsidian: chat box", { no_title = true, auto_resize = true, no_scrollbar = true, no_saved = true }) then
      if ui.selectable("Click or press T to chat") then chat.open() end -- (or the terms of use, the first time)
    end
    O.finish()
    y = y - 30 * s
  end
  if fade <= 0 and not ui.layout_mode() then return end
  local title = "Obsidian: chat"
  ui.set_next_window_pos(x, y, "always", 0, 1)
  ui.set_next_window_size(380 * O.k(title), 180 * O.k(title), "first")
  ui.set_next_window_bg_alpha(open and 0.92 or 0.5 * fade)
  if O.begin(title, { no_title = true, no_scrollbar = true, no_inputs = not open, no_saved = true }) then
    local s = O.s
    local log = chat.log()
    ui.begin_child("##lines", 0, open and (picked and -47 or -28) * s or 0)
    -- The newest lines that fit (there's no scrolling to the bottom: the window shows the last few).
    local picked_line = nil
    for i = math.max(1, #log - 7), #log do
      local l = log[i]
      local party = l.channel == "party"
      local col = l.tell and 0xffe89cff or party and 0xff8cff99 or l.staff and 0xff40e8ff or l.self and settings.accent or 0xff7ab8ff
      local who = l.tell and (l.self and ("To " .. (l.to or "?")) or (tagged(l) .. " tells you")) or (party and ("Party] [" .. tagged(l)) or tagged(l))
      local at = l.time and string.format("%02d:%02d ", l.time.hour, l.time.minute) or "" -- (when it came in: the computer's clock)
      if open then
        -- (a click picks the line: its Copy / Open link / Tell below)
        ui.push_id(l.seq)
        if ui.selectable(at .. "[" .. who .. "] " .. l.text, picked == l.seq) then picked = picked ~= l.seq and l.seq or nil end
        ui.pop_id()
      else
        if at ~= "" then
          ui.text_colored(O.alpha(O.C.dim, fade), at)
          ui.same_line(0, 0)
        end
        ui.text_colored(O.alpha(col, fade), "[" .. who .. "]")
        ui.same_line()
        ui.push_text_wrap(0)
        ui.text_colored(O.alpha(O.C.text, fade), l.text)
        ui.pop_text_wrap()
      end
      if l.seq == picked then picked_line = l end
    end
    if #log == 0 then ui.text_disabled("No one has said anything yet.") end
    ui.end_child()
    if open and picked_line then
      local l = picked_line
      if ui.small_button("Copy") then
        local ok, why = ui.set_clipboard((l.tell and "" or (l.name .. ": ")) .. l.text)
        if ok then O.toast("Copied", O.C.good) else O.toast("Copy: " .. why, O.C.bad) end
        picked = nil
      end
      local url = link_in(l.text)
      if url then
        ui.same_line()
        if ui.small_button("Open link") then
          local ok, why = ui.open_url(url)
          if not ok then O.toast("Link: " .. why, O.C.bad) end
          picked = nil
        end
        if ui.is_item_hovered() then ui.tooltip(url) end
      end
      local other = l.self and l.to or (not l.self and l.name ~= "*" and l.name)
      if other and chat.tell then
        ui.same_line()
        if ui.small_button("Tell " .. other) then text = "/tell " .. other .. " "; picked = nil end
      end
      if other and not l.self and chat.block then
        ui.same_line()
        if ui.small_button("Block") then block(other); picked = nil end
        if ui.is_item_hovered() then ui.tooltip("No more chat, tells, mail or invitations from " .. other .. ". They aren't told.") end
        ui.same_line()
        if ui.small_button("Report...") then report = { name = other, why = 1, note = "" }; picked = nil end
      end
    end
    if open then
      -- Who's online (game.players): a count, and each player's level, class and place on hover.
      local players = game.players or {}
      if #players > 0 or #blocked_names() > 0 then -- (whom you blocked stays in reach with no one else on)
        if chat.block then
          if ui.small_button(#players .. " online") then players_open = not players_open end
        else
          ui.text_disabled(#players .. " online")
        end
        if ui.is_item_hovered() then
          local rows = {}
          for _, p in ipairs(players) do
            local where = p.area == "dungeon" and ("dungeon, floor " .. ((p.floor or 0) + 1)) or p.area or ""
            rows[#rows + 1] = string.format("%s  Lv %d %s  (%s)%s", tagged(p), p.level, p.job_name, where, p.in_party and "  [Party]" or "")
          end
          ui.tooltip(table.concat(rows, "\n"))
        end
        ui.same_line()
      end
      -- The channel picker (only when there's more than everyone to send to).
      local chans = chat.channels and chat.channels() or {}
      local has_party = false
      for _, c in ipairs(chans) do has_party = has_party or c == "party" end
      if not has_party then channel = "all" end
      if has_party then
        if ui.small_button(channel == "party" and "Party" or "All") then channel = channel == "party" and "all" or "party" end
        if ui.is_item_hovered() then ui.tooltip("Click: send to " .. (channel == "party" and "everyone" or "the party") .. " (or start with /p, /s)") end
        ui.same_line()
      end
      ui.set_next_item_width(-1)
      local _, entered
      _, text, entered = ui.input_text("##say", text, 70, { enter = true, focus = chat.just_opened(), hint = "Say something (Enter sends, empty Enter or Esc closes)" })
      if entered then
        local to, said = text:match("^/t[ell]* (%S+) (.+)$")
        local p_text = text:match("^/p (.+)$")
        local s_text = text:match("^/s (.+)$")
        local keep = { keep_open = true } -- (the box takes the keyboard back for the next line)
        local ok, terms = false, false -- (terms: the overlay asks about the terms of use first)
        if to and chat.tell then -- ("/tell name text": a private line)
          local why
          ok, why = chat.tell(to, said, keep)
          terms = why == "terms"
          if not ok and not terms then O.toast("Tell: " .. why, O.C.bad) end
        elseif text ~= "" then
          local ch = text:match("^/%a%a") and "all" or p_text and "party" or s_text and "all" or channel
          local why
          ok, why = chat.say(p_text or s_text or text, ch, keep)
          terms = why == "terms"
          if not ok and not terms then O.toast("Chat: " .. (why or "only plain text, up to 70 characters"), O.C.bad) end
        end
        if not terms then text = "" end -- (else kept, to send once they're accepted)
        if not ok then chat.close() end -- (an empty Enter, or a line that couldn't go)
      end
    end
  end
  O.finish()
  if not open then report = nil; return end -- (they need the keyboard and the mouse the open chat has)
  if report then report_window() elseif players_open then players_window() end
end)
