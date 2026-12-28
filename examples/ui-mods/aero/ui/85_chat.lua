-- The online chat, in place of the overlay's: lines fade a while after the last one.

if not chat then return end

local text = ""
local last_line = -100

on("chat", function(line)
  last_line = ui.time()
  if not line.self then A.toast(line.name .. ": " .. line.text, A.C.text) end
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
      ui.text_colored(line.self and A.C.cyan or 0xff9ad8ff, line.name .. ":")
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
      _, text, entered = ui.input_text("##say", text, 70, { enter = true, focus = opening, hint = "Say something (Enter sends, Esc closes)" })
      if entered then
        if text ~= "" and not chat.say(text) then A.toast("Only plain text, up to 70 characters", A.C.bad) end
        text = ""
        chat.close()
      end
    end
  end
  A.finish()
end)
