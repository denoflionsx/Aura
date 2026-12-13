-- Messages: toasts the other files post (O.toast), drawn on the foreground list with no window,
-- and the place's name in large letters when Kite arrives somewhere (on "area"), as zone text.
-- Also the game's answers to menu.act that went through (on "menu_act"), what Kite picks up (on
-- "pickup", in place of the online branch's own pickup toasts: hud.hide "pickup_toast"), and a
-- Level Up banner when a party member gains a level (in place of the game's LEVEL UP text:
-- hud.hide "level_up"). Autosaves (Aura Settings' Autosave: on "autosave") as a toast too.

local zone = nil
local levelup = nil
local levels = {} -- each party member's level, by key, to see one go up

local SOURCES = { field = "Picked up", chest = "From a treasure box:", object = "Found:", other = "Obtained" }

on("autosave", function(a)
  if a.ok then O.toast("Autosaved to file " .. a.slot, O.C.good) else O.toast("Autosave skipped: " .. (a.why or "?"), O.C.bad) end
end)

-- A player Kite asked to join his party answers (the Character window's Party tab, or the F4 window).
local NO = { declined = " declined your invitation", ["party full"] = " said yes, but the party is full", left = " left before answering" }
on("party_invite", function(ev)
  if ev.accepted then O.toast(ev.name .. " joined your party", O.C.good) else O.toast(ev.name .. (NO[ev.reason] or NO.declined), O.C.bad) end
end)

-- A player Kite asked to trade answers (the Party tab's Trade, or the game's Party menu): the game's
-- Trade menus open on their list when they say yes.
local NO_TRADE = { declined = " turned down the trade", busy = " can't trade now", left = " left the party" }
on("trade_request", function(ev)
  if ev.accepted then O.toast(ev.name .. " is ready to trade", O.C.good) else O.toast(ev.name .. (NO_TRADE[ev.reason] or NO_TRADE.declined), O.C.bad) end
end)

on("pickup", function(ev)
  local what = ev.name .. (ev.count > 1 and (" x" .. ev.count) or "")
  O.toast((SOURCES[ev.source] or "Obtained") .. " " .. what, O.C.gold, O.item_icon(ev))
end)

on("frame", function()
  -- The game's own pickup toasts and LEVEL UP text step aside while Obsidian shows its messages.
  for _, part in ipairs({ "pickup_toast", "level_up" }) do
    if settings.toasts then hud.hide(part) else hud.show(part) end
  end
  if not game.valid then return end
  for _, c in ipairs(game.party or {}) do
    local was = levels[c.key]
    if was and c.level > was then levelup = { name = c.name, level = c.level, t = ui.time() } end
    levels[c.key] = c.level
  end
end)

on("area", function() levels = {} end) -- (a new scene's characters: their keys are new)

on("area", function(place)
  if not settings.zone_text then return end
  local name = O.place_name(place)
  if name ~= "" then zone = { text = name, sub = place.kind, t = ui.time() } end
end)

local DONE = {
  use_item = "Used", use_skill = "Cast", equip = "Equipped", discard = "Thrown away",
  present = "Given", trade = "Traded",
}

on("menu_act", function(ev)
  if ev.ok and DONE[ev.action] then O.toast(DONE[ev.action], O.C.good) end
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

local function draw_levelup(dl)
  local age = ui.time() - levelup.t
  if age > 3.5 then levelup = nil return end
  local a = math.min(1, age / 0.25, (3.5 - age) / 0.8)
  local k = O.k()
  local sc = game.screen
  local cx, y = sc.x + sc.w / 2, sc.y + sc.h * 0.32
  ui.push_font(settings.font, 30 * k)
  local t = "LEVEL UP"
  local tw = ui.text_size(t)
  dl:text(cx - tw / 2 + 2, y + 2, O.alpha(0xff000000, a * 0.8), t)
  dl:text(cx - tw / 2, y, O.alpha(O.C.gold, a), t)
  ui.pop_font()
  ui.push_font(settings.font, 16 * k)
  local sub = levelup.name .. " is now level " .. levelup.level
  local sw = ui.text_size(sub)
  dl:text(cx - sw / 2, y + 36 * k, O.alpha(0xfff4ecd8, a), sub)
  ui.pop_font()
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
  if zone and not O.covered() then draw_zone(dl) end
  if levelup then draw_levelup(dl) end
  if game.tutorial and O.covered() then -- (over a lesson's tabs: they wait for it)
    for _, one in ipairs(O.toasts) do one.t = one.t + ui.delta_time() end
  elseif #O.toasts > 0 then
    draw_toasts(dl)
  end
end)
