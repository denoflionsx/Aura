-- Speech bubbles. The party's chatter (a heal request, "Nice one!",
-- a member's greeting), town NPCs' remarks, Grunty, and online players' chat
-- all show as bubbles over the speaker's head. Aether draws them its way:
-- a rounded glass bubble with a tail, the speaker's name, and the line,
-- fading as the game's would.
--
-- From game.bubbles (the game's four bubble slots: key, name, text, time
-- left, and where the game draws each, x/y/w/h), each drawn where the game's
-- would be; the game's own are hidden (hud.hide("speech_bubbles")). Each new
-- line can also go in the chat window (on("bubble")). A sample shows in
-- layout mode.

local E = SUI.edit

SUI.DEFAULTS.bubbles = { enabled = true, hide_game = true, scale = 1.0, width = 260, names = true, raise = 0,
                         to_chat = true }
SUI.fill(settings, { bubbles = SUI.DEFAULTS.bubbles })

local function draw_bubble(dl, x, y, name, text, alpha, s)
  local g = settings.global
  local fs = ui.font_size() * settings.bubbles.scale
  local maxw = settings.bubbles.width * s
  -- Wrap the line to the bubble's width (by words).
  local lines, cur = {}, ""
  for word in tostring(text):gmatch("%S+") do
    local try = cur == "" and word or (cur .. " " .. word)
    if select(1, ui.text_size(try)) * fs / ui.font_size() > maxw and cur ~= "" then
      lines[#lines + 1] = cur; cur = word
    else cur = try end
  end
  if cur ~= "" then lines[#lines + 1] = cur end
  local w = 0
  for _, l in ipairs(lines) do w = math.max(w, select(1, ui.text_size(l)) * fs / ui.font_size()) end
  local nh = (settings.bubbles.names and name) and fs * 0.85 or 0
  if nh > 0 then w = math.max(w, select(1, ui.text_size(name)) * 0.85 * fs / ui.font_size()) end
  local pad = 8 * s
  local bw, bh = w + pad * 2, #lines * (fs + 2) + nh + pad * 2
  local bx, by = x - bw / 2, y - bh - 10 * s
  local function a(c, k) return SUI.c((c & 0xffffff) | (math.floor(k * alpha) << 24)) end
  -- Shadow, body (a soft vertical gradient), the tail, a rim.
  dl:rect_filled(bx + 2, by + 3, bx + bw + 2, by + bh + 3, a(0xff000000, 0x50), 8 * s)
  dl:rect_gradient(bx, by, bx + bw, by + bh, a(0xff242b35, 0xf0), a(0xff242b35, 0xf0), a(0xff151a21, 0xf0), a(0xff151a21, 0xf0))
  dl:triangle_filled(x - 7 * s, by + bh - 1, x + 7 * s, by + bh - 1, x, by + bh + 10 * s, a(0xff151a21, 0xf0))
  dl:rect(bx, by, bx + bw, by + bh, a(g.target_color, 0x90), 8 * s, 1)
  dl:line(bx + 8 * s, by + 1, bx + bw - 8 * s, by + 1, a(0xffffffff, 0x30), 1)
  local ty = by + pad
  if nh > 0 then
    dl:text(bx + pad, ty, a(g.target_color, 0xff), name, fs * 0.85)
    ty = ty + nh
  end
  for _, l in ipairs(lines) do
    dl:text(bx + pad + 1, ty + 1, a(0xff000000, 0xa0), l, fs)
    dl:text(bx + pad, ty, a(g.text_color, 0xff), l, fs)
    ty = ty + fs + 2
  end
end

local SAMPLE = { { name = "Orca", text = "Kite, watch your HP!", time = 2 } }

-- Each new line into Aether's chat window, as the party's or an NPC's.
on("bubble", function(b)
  local f = settings.bubbles
  if not (f.enabled and f.to_chat) then return end
  SUI.chat_add({ name = b.name or "?", text = b.text or "", self = false,
                 kind = SUI.in_party(b.key) and "party" or "npc" })
end)

on("frame", function()
  local f = settings.bubbles
  local list = game.bubbles
  if settings.global.enabled and f.enabled then hud.hide("speech_bubbles") else hud.show("speech_bubbles") end
  -- (they stand in for the game's, so they show while the HUD hides for a
  -- menu or a cutscene too)
  if SUI.aura_open or not (game.valid and settings.global.enabled and f.enabled and game.mode == "world") then return end
  local layout = ui.layout_mode()
  if (not list or #list == 0) and not layout then return end
  if layout and (not list or #list == 0) then list = SAMPLE end
  local dl = ui.draw_list("background")   -- (under Aether's windows, as the game's are under its HUD)
  local s = ui.scale()
  -- Each bubble where the game's own would be (its place covers NPCs, who
  -- aren't in the snapshot); the sample over Kite.
  for _, b in ipairs(list) do
    local x, y
    if b.x and b.w then
      x, y = b.x + b.w / 2, b.y + b.h + 10 * s - f.raise * s
    else
      x, y = SUI.over_char(b.key or SUI.ckey(game.party[1]), f.raise)
    end
    if x then draw_bubble(dl, x, y, b.name, b.text, math.min(1, (b.time or 1) / 0.4), s) end
  end
end)

function SUI.bubbles_page(f)
  E.chk(f, "enabled", "Show the speech bubbles")
  E.chk(f, "names", "The speaker's name in the bubble")
  E.chk(f, "to_chat", "Also put the lines in the chat window")
  E.sld(f, "scale", "Text size", 0.6, 2, "%.2fx")
  E.sldi(f, "width", "Widest", 120, 500)
  E.sldi(f, "raise", "Higher than the game's own place", 0, 120)
end
