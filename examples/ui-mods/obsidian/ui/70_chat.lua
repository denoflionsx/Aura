-- The chat (online builds: chat is nil elsewhere): in place of the overlay's window
-- (chat.replace), a chat frame bottom left whose lines fade some seconds after they come
-- (on "chat") and stay while it's open; T opens it (the runtime's key), the box takes the keyboard
-- (input_text's focus on chat.just_opened), Enter sends (chat.say), Esc closes (the runtime).
-- While it's closed a small box under it says so, and a click on it opens the chat (chat.open).

if not chat then return end

local text = ""
local last_line = -100

on("chat", function(line)
  last_line = ui.time()
  if not line.self then O.toast(line.name .. ": " .. line.text, O.C.text, "data_party") end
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
    for i = math.max(1, #log - 7), #log do
      local l = log[i]
      local col = l.self and settings.accent or 0xff7ab8ff
      ui.text_colored(O.alpha(col, fade), "[" .. l.name .. "]")
      ui.same_line()
      ui.push_text_wrap(0)
      ui.text_colored(O.alpha(O.C.text, fade), l.text)
      ui.pop_text_wrap()
    end
    if #log == 0 then ui.text_disabled("No one has said anything yet.") end
    ui.end_child()
    if open then
      ui.set_next_item_width(-1)
      local _, entered
      _, text, entered = ui.input_text("##say", text, 70, { enter = true, focus = chat.just_opened(), hint = "Say something (Enter sends, Esc closes)" })
      if entered then
        if text ~= "" and not chat.say(text) then O.toast("Only plain text, up to 70 characters", O.C.bad) end
        text = ""
        chat.close()
      end
    end
  end
  O.finish()
end)
