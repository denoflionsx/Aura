-- The chat (online builds: chat is nil elsewhere): in place of the overlay's window
-- (chat.replace), a chat frame bottom left whose lines fade some seconds after they come
-- (on "chat") and stay while it's open; T opens it (the runtime's key), the box takes the keyboard
-- (input_text's focus on chat.just_opened), Enter sends (chat.say), Esc closes (the runtime).
-- While it's closed a small box under it says so, and a click on it opens the chat (chat.open).
-- With it open, a click on a line picks it: Copy (ui.set_clipboard), Open link for a line with an
-- http(s) link (ui.open_url: the overlay asks the player the first time for a site), Tell (a
-- private line: "/tell name text" in the box, chat.tell). Tells show in their own colour, "to" or
-- "from".
-- API: chat.log/say/tell/open/close/replace/just_opened, on("chat"), ui.set_clipboard, ui.open_url.

if not chat then return end

local text = ""
local last_line = -100
local picked = nil -- the line picked (its seq)

local function link_in(t) return t:match("https?://[%w%-%._~:/%?#%[%]@!%$&'%(%)%*%+,;=%%]+") end

on("chat", function(line)
  last_line = ui.time()
  if not line.self then O.toast((line.tell and (line.name .. " tells you") or line.name) .. ": " .. line.text, line.tell and 0xffe89cff or O.C.text, "data_party") end
end)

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
      if ui.selectable("Click or press T to chat") and not chat.open() then
        O.toast("The chat can't open now", O.C.bad)
      end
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
    ui.begin_child("##lines", 0, open and -28 * s or 0)
    -- The newest lines that fit (there's no scrolling to the bottom: the window shows the last few).
    local picked_line = nil
    for i = math.max(1, #log - 7), #log do
      local l = log[i]
      local col = l.tell and 0xffe89cff or l.self and settings.accent or 0xff7ab8ff
      local who = l.tell and (l.self and ("To " .. (l.to or "?")) or (l.name .. " tells you")) or l.name
      if open then
        -- (a click picks the line: its Copy / Open link / Tell below)
        ui.push_id(l.seq)
        if ui.selectable("[" .. who .. "] " .. l.text, picked == l.seq) then picked = picked ~= l.seq and l.seq or nil end
        ui.pop_id()
      else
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
    end
    if open then
      ui.set_next_item_width(-1)
      local _, entered
      _, text, entered = ui.input_text("##say", text, 70, { enter = true, focus = chat.just_opened(), hint = "Say something (Enter sends, Esc closes)" })
      if entered then
        local to, said = text:match("^/t[ell]* (%S+) (.+)$")
        if to and chat.tell then -- ("/tell name text": a private line)
          local ok, why = chat.tell(to, said)
          if not ok then O.toast("Tell: " .. why, O.C.bad) end
        elseif text ~= "" and not chat.say(text) then O.toast("Only plain text, up to 70 characters", O.C.bad) end
        text = ""
        chat.close()
      end
    end
  end
  O.finish()
end)
