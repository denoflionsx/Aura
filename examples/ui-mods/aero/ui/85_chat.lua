-- The online chat, in place of the overlay's: lines fade a while after the last one.
-- "/p text" goes to the party, "/s text" to everyone and "/tell name text" to one player,
-- as in the overlay's box. Other commands go to the server.

if not chat then return end

local text = ""
local last_line = -100

local TELL = 0xffe89cff

-- Who a line is from (or to, for a tell the player sent), and its colour.
local function speaker(line)
  if line.channel == "tell" then return line.self and "To " .. (line.to or "?") or "From " .. line.name, TELL end
  if line.channel == "party" then return "[Party] " .. line.name, A.C.good end
  return line.name, line.self and A.C.cyan or 0xff9ad8ff
end

-- Sends what was typed: ok [, reason].
local function send(typed)
  local word, rest = typed:match("^/(%S+)%s*(.-)%s*$")
  word = word and word:lower()
  if word == "tell" or word == "t" then
    local name, said = rest:match("^(%S+)%s+(.+)$")
    if not name then return false, "Type /tell, a name and a message" end
    return chat.tell(name, said)
  elseif word == "p" or word == "party" or word == "s" then
    if rest == "" then return false, "Type a message after /" .. word end
    return chat.say(rest, word == "s" and "all" or "party")
  end
  return chat.say(typed)
end

local REASONS = {
  ["not a chat line"] = "Only plain text, up to 70 characters",
  ["not in a party"] = "You're not in a party with another player",
  ["no such player"] = "No player by that name is online",
  ["that's you"] = "That's your own name",
}

on("chat", function(line)
  last_line = ui.time()
  if not line.self then A.toast(speaker(line) .. ": " .. line.text, line.channel == "tell" and TELL or A.C.text) end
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
    ui.begin_child("##lines", 0, open and -32 * s or 0)
    local first = ui.follow_end and 1 or math.max(1, #log - 9)
    for index = first, #log do
      local line = log[index]
      local who, color = speaker(line)
      ui.text_colored(color, who .. ":")
      ui.same_line()
      ui.push_text_wrap(0)
      ui.text(line.text)
      ui.pop_text_wrap()
    end
    if #log == 0 then ui.text_disabled("No one has said anything yet.") end
    if ui.follow_end then ui.follow_end(not open or opening) end
    ui.end_child()
    if open then
      ui.set_next_item_width(-1)
      local _, entered
      _, text, entered = ui.input_text("##say", text, 70, { enter = true, focus = opening, hint = "Say something (/p party, /tell name)" })
      if entered then
        local ok, why = true, nil
        if text:find("%S") then ok, why = send(text) end
        if ok then text = "" -- (a refused line stays in the box for the next time it opens)
        elseif why ~= "terms" then A.toast(REASONS[why] or why or "That couldn't be sent", A.C.bad) end
        chat.close()
      end
    end
  end
  A.finish()
end)
