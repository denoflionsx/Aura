-- Toasts, the zone banner, callouts (Protect Break, Data Drain, level up) and red edges at low HP.

local zone = nil
local callout = nil
local last = { level = nil, infection = nil, pb = nil, drain = nil }

on("area", function(place)
  if not settings.zone_text then return end
  local name, server = A.place_name(place)
  if name ~= "" then zone = { text = name, sub = server, t = ui.time() } end
end)

local DONE = {
  use_item = "Used", use_skill = "Cast", equip = "Equipped", discard = "Discarded", buy = "Bought", sell = "Sold",
  gate = "Warping", gate_town = "Warping", deposit = "Deposited", withdraw = "Withdrawn", trade = "Traded",
  save = "Saved", present = "Given", box_take = "Taken", grunty_feed = "Fed", party_add = "Invited", party_remove = "Removed",
}

local VERB = {
  use_item = "use", use_key_item = "use", use_skill = "cast", present = "give", box_take = "take", box_leave = "leave", grunty_feed = "feed",
  party_add = "invite", party_invite = "invite", party_remove = "remove", party_remove_player = "remove", trade_request = "request trade",
  gate = "warp", gate_town = "warp", gate_out = "gate out", log_out = "log out", save_card = "select card",
  option = "change option", back = "go back", page = "change page", aura_settings = "open Aura Settings",
}

function A.refused(action, reason)
  local verb = VERB[action] or (DONE[action] and action)
  local text = verb and "Can't " .. verb or "Unavailable"
  if reason and reason ~= "" then
    if not verb or reason:match("^can't ") or reason:match("^couldn't ") then
      text = reason:gsub("^%l", string.upper)
    else
      text = text .. ": " .. reason
    end
  end
  A.toast(text, A.C.bad)
end

on("menu_act", function(ev)
  if ev.ok then
    if DONE[ev.action] then A.toast(DONE[ev.action], A.C.good) end
  else
    A.refused(ev.action, ev.reason)
  end
end)

-- Offline builds don't register these events. Chat already reports normal invite answers.
local NOT_JOINED = { ["party full"] = " said yes, but the party is full", left = " left before answering" }
pcall(on, "party_invite", function(ev)
  local message = NOT_JOINED[ev.reason]
  if message then A.toast(ev.name .. message, A.C.bad) end
end)

local NO_TRADE = { declined = " turned down the trade", busy = " can't trade now", left = " left the party" }
pcall(on, "trade_request", function(ev)
  if ev.accepted then A.toast(ev.name .. " is ready to trade", A.C.good)
  else A.toast(ev.name .. (NO_TRADE[ev.reason] or NO_TRADE.declined), A.C.bad) end
end)

local function say(text, sub, color)
  if settings.callouts then callout = { text = text, sub = sub, color = color, t = ui.time() } end
end

-- Level, infection level, the target's Protect Break and drain, against last frame.
local function watch()
  local p = game.player
  if not p then return end
  if last.level and p.level > last.level then
    say("LEVEL UP", "Level " .. p.level, A.C.number)
  end
  last.level = p.level
  local inf = p.infection_level
  if last.infection and inf ~= last.infection and inf ~= "safe" then
    A.toast("Infection: " .. inf .. " (" .. (p.infection or 0) .. "%)", A.C.infection[inf])
  end
  last.infection = inf
  local t = game.target
  local pb = t and t.protect_break ~= nil and t.key
  local drain = t and t.drainable and t.key
  if pb and pb ~= last.pb then say("PROTECT BREAK", t.name, A.C.pb[1]) end
  if drain and drain ~= last.drain then say("DATA DRAIN", "Ready on " .. t.name, A.C.drain) end
  last.pb, last.drain = pb, drain
end

local function draw_zone(dl, k)
  local age = ui.time() - zone.t
  if age > 4.5 then zone = nil return end
  local a = math.min(1, age / 0.5, (4.5 - age) / 1.2)
  local sc = game.screen
  local cx, y = sc.x + sc.w / 2, sc.y + sc.h * 0.22
  ui.push_font(settings.font, 38 * k)
  local tw = ui.text_size(zone.text)
  for _, o in ipairs({ { -2, 0 }, { 2, 0 }, { 0, -2 }, { 0, 2 } }) do
    dl:text(cx - tw / 2 + o[1], y + o[2], A.alpha(0xff021018, a * 0.85), zone.text)
  end
  dl:text(cx - tw / 2, y, A.alpha(0xfff4fbff, a), zone.text)
  ui.pop_font()
  -- Lines that grow out from the middle, the server under them.
  local grow = math.min(1, age / 0.8)
  local lw = (tw / 2 + 60 * k) * grow
  local ly = y + 50 * k
  dl:rect_gradient(cx - lw, ly, cx, ly + 2 * k, 0x00000000, A.alpha(A.C.cyan, a), A.alpha(A.C.cyan, a), 0x00000000)
  dl:rect_gradient(cx, ly, cx + lw, ly + 2 * k, A.alpha(A.C.cyan, a), 0x00000000, 0x00000000, A.alpha(A.C.cyan, a))
  ui.push_font(settings.font, 17 * k)
  local sw = ui.text_size(zone.sub)
  dl:text(cx - sw / 2 + 1, ly + 8 * k + 1, A.alpha(0xff021018, a), zone.sub)
  dl:text(cx - sw / 2, ly + 8 * k, A.alpha(A.C.cyan, a), zone.sub)
  ui.pop_font()
end

local function draw_callout(dl, k)
  local age = ui.time() - callout.t
  if age > 2.6 then callout = nil return end
  local a = math.min(1, age / 0.12, (2.6 - age) / 0.6)
  local pop = 1 + math.max(0, 0.18 - age) * 2.5
  local sc = game.screen
  local cx, y = sc.x + sc.w / 2, sc.y + sc.h * 0.33
  dl:image("tex/glow.png", cx - 220 * k, y - 50 * k, cx + 220 * k, y + 90 * k, A.alpha(callout.color, 0.35 * a))
  ui.push_font(settings.font, 40 * k * pop)
  local tw = ui.text_size(callout.text)
  for _, o in ipairs({ { -2, 0 }, { 2, 0 }, { 0, -2 }, { 0, 2 }, { 2, 3 } }) do
    dl:text(cx - tw / 2 + o[1], y + o[2], A.alpha(0xff021018, a * 0.9), callout.text)
  end
  dl:text(cx - tw / 2, y, A.alpha(callout.color, a), callout.text)
  ui.pop_font()
  if callout.sub then
    ui.push_font(settings.font, 18 * k)
    local sw = ui.text_size(callout.sub)
    dl:text(cx - sw / 2 + 1, y + 50 * k + 1, A.alpha(0xff021018, a), callout.sub)
    dl:text(cx - sw / 2, y + 50 * k, A.alpha(0xfff4fbff, a), callout.sub)
    ui.pop_font()
  end
end

local function draw_low_hp(dl, k)
  local p = game.player
  if not p or p.dead or p.hp_max <= 0 then return end
  local f = p.hp / p.hp_max
  if f > settings.low_hp_at then return end
  local depth = 1 - f / settings.low_hp_at
  local a = (0.35 + 0.3 * depth) * (0.75 + 0.25 * math.sin(ui.time() * (3 + depth * 5)))
  local sc = game.screen
  local e = 90 * k * (0.6 + depth * 0.6)
  local red, clear = A.alpha(0xffd01818, a), 0x00d01818
  local x0, y0, x1, y1 = sc.x, sc.y, sc.x + sc.w, sc.y + sc.h
  dl:rect_gradient(x0, y0, x1, y0 + e, red, red, clear, clear)
  dl:rect_gradient(x0, y1 - e, x1, y1, clear, clear, red, red)
  dl:rect_gradient(x0, y0, x0 + e, y1, red, clear, clear, red)
  dl:rect_gradient(x1 - e, y0, x1, y1, clear, red, red, clear)
end

local function draw_toasts(dl, k)
  local now = ui.time()
  local sc = game.screen
  local x = sc.x + sc.w / 2
  local y = sc.y + sc.h * (game.target and 0.25 or 0.12)
  A.s, A.fade = k, 1
  ui.push_font(settings.font, 14 * k)
  local i = 1
  while i <= #A.toasts do
    local t = A.toasts[i]
    local age = now - t.t
    if age > settings.toast_seconds then
      table.remove(A.toasts, i)
    else
      local a = math.min(1, age / 0.15, (settings.toast_seconds - age) / 0.6)
      local slide = math.max(0, 0.15 - age) * 80 * k
      local tw = ui.text_size(t.text)
      local extra = t.buttons and (#t.buttons == 2 and 64 or 120) * k or 0
      local w, h = tw + 36 * k + extra, 28 * k
      local x0 = x - w / 2
      A.fade = a
      A.panel(dl, x0, y - slide, x0 + w, y + h - slide)
      dl:circle_filled(x0 + 13 * k, y + h / 2 - slide, 4 * k, A.alpha(t.color, a))
      dl:text(x0 + 24 * k + 1, y + 6 * k + 1 - slide, A.alpha(0xff021018, a), t.text)
      dl:text(x0 + 24 * k, y + 6 * k - slide, A.alpha(t.color, a), t.text)
      if t.buttons then A.prompt(dl, x0 + w - extra - 6 * k, y + 5 * k - slide, 18 * k, t.buttons, true) end
      y = y + h + 5 * k
      i = i + 1
    end
  end
  ui.pop_font()
  A.fade = 1
end

on("frame", function()
  if not A.in_world() then return end
  watch()
  local k = A.k()
  if settings.low_hp then draw_low_hp(ui.draw_list("background"), k) end
  local dl = ui.draw_list("foreground")
  if zone and not A.open.hub and not A.editing_hotbar() and not menu.current() and not game.dialog then draw_zone(dl, k) end
  if callout then draw_callout(dl, k) end
  if #A.toasts > 0 then draw_toasts(dl, k) end
end)
