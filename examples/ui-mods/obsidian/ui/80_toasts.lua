-- Messages: toasts the other files post (O.toast), drawn on the foreground list with no window,
-- and the place's name in large letters when Kite arrives somewhere (on "area"), as zone text.
-- Also the game's answers to menu.act that went through (on "menu_act").

local zone = nil

on("area", function(place)
  if not settings.zone_text then return end
  local name = O.place_name(place)
  if name ~= "" then zone = { text = name, sub = place.kind, t = ui.time() } end
end)

local DONE = {
  use_item = "Used", use_skill = "Cast", equip = "Equipped", discard = "Thrown away", buy = "Bought", sell = "Sold",
}

on("menu_act", function(ev)
  if ev.ok then O.toast(DONE[ev.action] or ev.action, O.C.good) end
end)

local function draw_zone(dl)
  local age = ui.time() - zone.t
  if age > 4 then zone = nil return end
  local a = math.min(1, age / 0.4, (4 - age) / 1)
  local k = O.k()
  local sc = game.screen
  local cx, y = sc.x + sc.w / 2, sc.y + sc.h * 0.2
  -- The server and the kind of place on top in the accent, the rest large under it.
  local server, rest = zone.text:match("^(%S+ Server)%s+(.*)$")
  server = server or ""
  rest = rest or zone.text
  ui.push_font(settings.font, 34 * k)
  local tw = ui.text_size(rest)
  dl:text(cx - tw / 2 + 2, y + 2, O.alpha(0xff000000, a * 0.8), rest)
  dl:text(cx - tw / 2, y, O.alpha(0xfff4ecd8, a), rest)
  ui.pop_font()
  ui.push_font(settings.font, 16 * k)
  local sw = ui.text_size(server)
  dl:text(cx - sw / 2 + 1, y - 20 * k + 1, O.alpha(0xff000000, a * 0.8), server)
  dl:text(cx - sw / 2, y - 20 * k, O.alpha(settings.accent, a), server)
  ui.pop_font()
  dl:line(cx - 140 * k, y + 44 * k, cx + 140 * k, y + 44 * k, O.alpha(settings.accent, a * 0.6), 1)
end

local function draw_toasts(dl)
  local k = O.k()
  local sc = game.screen
  local now = ui.time()
  local x = sc.x + sc.w / 2
  local y = sc.y + sc.h * 0.07 -- (over the middle's windows: the character window, the gate)
  ui.push_font(settings.font, 14 * k)
  local i = 1
  while i <= #O.toasts do
    local t = O.toasts[i]
    local age = now - t.t
    if age > settings.toast_seconds then
      table.remove(O.toasts, i)
    else
      local a = math.min(1, age / 0.15, (settings.toast_seconds - age) / 0.6)
      local tw = ui.text_size(t.text)
      local is = t.icon and 18 * k or 0
      local w = tw + is + (t.icon and 6 * k or 0) + 20 * k
      local h = 24 * k
      local x0 = x - w / 2
      dl:rect_filled(x0, y, x0 + w, y + h, O.alpha(0xff0c0d10, 0.85 * a))
      dl:rect(x0, y, x0 + w, y + h, O.alpha(0xff000000, a))
      dl:line(x0, y, x0 + 3 * k, y, O.alpha(t.color, a), 1)
      dl:rect_filled(x0, y, x0 + 3 * k, y + h, O.alpha(t.color, a))
      local tx = x0 + 12 * k
      if t.icon then
        O.icon(dl, t.icon, tx, y + 3 * k, tx + is, y + 3 * k + is, O.alpha(0xffffffff, a))
        tx = tx + is + 6 * k
      end
      dl:text(tx, y + 5 * k, O.alpha(t.color, a), t.text)
      y = y + h + 4 * k
      i = i + 1
    end
  end
  ui.pop_font()
end

on("frame", function()
  if not O.in_world() then return end
  local dl = ui.draw_list("foreground")
  if zone then draw_zone(dl) end
  if #O.toasts > 0 then draw_toasts(dl) end
end)
