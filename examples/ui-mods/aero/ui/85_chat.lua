-- The online chat, in place of the overlay's: lines fade a while after the last one.

if not chat then return end

local text, retry, notice, notice_color = "", false
local last_line = -100

local STAFF = { moderator = "[MOD] ", gm = "[GM] ", admin = "[ADMIN] " }

local function speaker(line)
  if line.name == "*" then return "*" end -- the game's own notes
  local name = (STAFF[line.staff] or "") .. line.name .. ":"
  if line.channel == "tell" then return line.self and "To " .. (line.to or "?") .. ":" or "From " .. name, 0xffe89cff end
  if line.channel == "party" then return "[Party] " .. name, A.C.good end
  return name, line.staff and 0xfffff233
end

local function change_channel(to)
  local channels = game.channels
  if not channels then return false, "Channels: only on a server that has them" end
  to = tonumber(to) or to:lower()
  if to == "new" or to == "any" or math.type(to) == "integer" and to > 0 and to < 255 then
    local ok = game.channel_request(to)
    if ok then chat.close() end
    return ok, "Can't change channel now"
  end
  local where = channels.channel and "Channel " .. channels.channel .. " of " .. #channels.list or "Not in a town"
  notice, notice_color, retry = where .. "; " .. channels.total .. " online. /ch N, /ch new or /ch any picks one.", A.C.cyan, true
  return true
end

local function send(typed)
  if not typed:find("%S") then chat.close() return true end
  -- A space before a private command must never make the line public.
  typed = typed:gsub("^%s+/", "/")
  local word, rest = typed:match("^/(%S+)%s*(.-)%s*$")
  word = word and word:lower()
  if word == "tell" or word == "t" then
    local pattern = rest:sub(1, 1) == '"' and '^"([^"]+)"%s+(.+)$' or "^(%S+)%s+(.+)$"
    local name, said = rest:match(pattern)
    if not name then return false, "Type /tell, a name and a message" end
    return chat.tell(name, said)
  elseif word == "p" or word == "party" or word == "s" then
    if rest == "" then return false, "Type a message after /" .. word end
    return chat.say(rest, word == "s" and "all" or "party")
  elseif word == "ch" then
    return change_channel(rest)
  end
  return chat.say(typed)
end

local REASONS = {
  ["not a chat line"] = "Use up to 70 printable ASCII characters",
  ["not in a party"] = "You're not in a party with another player",
  ["no such player"] = "Player not found",
  ["that's you"] = "That's your own name",
  offline = "You're offline",
}

-- Shows why something was refused, if it was, and returns the keyboard to the box.
local function answer(ok, why)
  notice, notice_color, retry = not ok and (REASONS[why] or why), A.C.bad, true
end

local WHY = { "Harassment or threats", "Hate", "Sexual content", "Violence or self-harm", "Spam or scams", "Their name or look", "Something else" }

local function player_menu(name)
  return function()
    if ui.menu_item("Block " .. name) then answer(chat.block(name)) end
    if ui.begin_menu("Report " .. name) then
      for _, why in ipairs(WHY) do
        if ui.menu_item(why) then answer(chat.report(name, why)) end
      end
      ui.end_menu()
    end
  end
end

on("chat", function(line)
  last_line = ui.time()
  if line.self then return end
  local who, color = speaker(line)
  A.toast(who .. " " .. line.text, color)
end)

on("frame", function()
  if not settings.chat or not chat.active() or not A.in_world() then return end
  chat.replace()
  local open = chat.is_open()
  local fade = open and 1 or math.max(0, math.min(1, (14 - (ui.time() - last_line)) / 2))
  if fade <= 0 and not ui.layout_mode() then return end
  local title = "Aero: chat"
  local x, y = A.at(0.014, 0.51)
  ui.set_next_window_pos(x, y, "always", 0, 1)
  ui.set_next_window_size(338 * A.k(title), 161 * A.k(title), "first")
  if A.begin(title, { no_title = true, no_scrollbar = true, no_inputs = not open, no_saved = true, menu = open },
      { header = "Chat", fade = open and 1 or 0.85 * fade }) then
    local s = A.s
    local log = chat.log()
    local opening = open and chat.just_opened()
    if not open or opening then notice = nil end
    local player
    ui.begin_child("##lines", 0, open and -32 * s or 0)
    local over, _, pointer = ui.is_window_hovered(), ui.mouse_pos()
    local first = ui.follow_end and 1 or math.max(1, #log - 9)
    ui.push_text_wrap(0)
    for index = first, #log do
      local line = log[index]
      local who, color = speaker(line)
      local _, top = ui.cursor_screen_pos()
      if color then
        ui.text_colored(color, who .. " " .. line.text)
      else
        ui.text_colored(line.self and A.C.cyan or 0xff9ad8ff, who)
        ui.same_line()
        ui.text(line.text)
      end
      local _, bottom = ui.cursor_screen_pos()
      if over and pointer >= top and pointer < bottom and who ~= "*" and not line.self then player = line.name end
    end
    if notice then ui.text_colored(notice_color, notice)
    elseif #log == 0 then ui.text_disabled("No one has said anything yet.") end
    ui.pop_text_wrap()
    if ui.follow_end then ui.follow_end(not open or opening or retry) end
    ui.end_child()
    -- Only a server takes blocks and reports.
    if over or ui.is_window_hovered() then A.context[title] = player and game.channels and player_menu(player) or nil end
    if open then
      ui.set_next_item_width(-1)
      local changed, entered
      -- The 70-character limit applies to the message after its command and recipient.
      changed, text, entered = ui.input_text("##say", text, nil, { enter = true, focus = opening or retry, hint = "Say something (/p party, /tell name, /ch channel)" })
      retry = false
      if changed then notice = nil end
      if entered then
        local ok, why = send(text)
        if ok then text = ""
        elseif why == "terms" then chat.close()
        else answer(ok, why) end
      end
    end
  end
  A.finish()
end)
