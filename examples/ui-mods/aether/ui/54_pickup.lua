-- Pickup toasts. Each item Kite picks up (a chest, a broken object,
-- Grunty's food on the field) shows as a small plate stacked above the
-- message window's place: the item's icon, "Obtained <item>" and the count,
-- with where it came from. They slide in, stay a few seconds and fade.
--
-- From the runtime's pickup event (on("pickup"), with #6's quick pickup); the
-- game's own toasts are hidden while these show (hud.hide("pickup_toast")).

local E = SUI.edit

-- (Its defaults and window are in 01_core.lua, with the other windows: it's
-- placed, scaled and shown like them, from layout mode and the Layout page.)

local toasts = {}   -- { name, category, id, count, source, t }, newest last
local SOURCE = { field = "Found", chest = "Chest", object = "Broken open", other = nil }

local function add(ev)
  toasts[#toasts + 1] = { name = ev.name or "?", category = ev.category, id = ev.id, count = ev.count or 1,
                          source = ev.source, t = ui.time() }
  while #toasts > settings.pickups.max do table.remove(toasts, 1) end
end
-- Only pickups the game didn't box: with Quick pickup off the game shows its
-- own box, and a toast as well would say it twice: a pickup with the game's
-- message window up counts as boxed (ev.quick, if the runtime says, wins).
on("pickup", function(ev)
  if not settings.pickups.enabled then return end
  local quick = ev.quick
  if quick == nil then quick = game.dialog == nil end
  if quick then add(ev) end
end)

-- The game's autosave (Aura Settings' Autosave, on leaving or entering a town)
-- shows as a toast too: "Autosaved, file 11", or "Autosave skipped" and why.
on("autosave", function(ev)
  local f = settings.pickups
  if not (f.enabled and f.autosave ~= false) then return end
  toasts[#toasts + 1] = { autosave = true, ok = ev.ok ~= false, slot = ev.slot, why = ev.why, t = ui.time() }
  while #toasts > f.max do table.remove(toasts, 1) end
end)

function SUI.pickup_preview()
  add({ name = "Cordyceps", category = 10, id = 0, count = 1, source = "field" })
  add({ name = "Health Drink", category = 10, id = 0, count = 2, source = "chest" })
  toasts[#toasts + 1] = { autosave = true, ok = true, slot = 11, t = ui.time() }
end

-- One toast at (x, y) (its bottom-left), w wide and h tall.
local function toast(dl, t, x, y, w, h, s, fs, fade)
  local f, g = settings.pickups, settings.global
  local age = ui.time() - t.t
  local slide = 1 - (1 - math.min(1, age / 0.2)) ^ 3
  x = x + (1 - slide) * 40 * s
  local function a(col, alpha) return SUI.c((col & 0xffffff) | (math.floor(alpha * fade * slide) << 24)) end
  local acc = g.target_color
  -- The plate: dark glass, a gloss, an accent bar on the left, a thin rim.
  dl:rect_filled(x, y - h + 2, x + w, y + 2, a(0xff000000, 0x50), 6)
  dl:rect_gradient(x, y - h, x + w, y, a(0xff1c222b, 0xe8), a(0xff1c222b, 0xc0), a(0xff10141a, 0xc0), a(0xff10141a, 0xe8))
  dl:rect_gradient(x, y - h, x + w, y - h / 2, a(0xffffffff, 0x14), a(0xffffffff, 0x06), a(0xffffffff, 0), a(0xffffffff, 0))
  dl:rect_filled(x, y - h, x + 3 * s, y, a(acc, 0xff))
  dl:rect(x, y - h, x + w, y, a(0xff000000, 0xc0), 6, 1)
  -- The item's icon (for an autosave, a disk: green when saved, red when not).
  local isz = h - 10 * s
  local ix, iy = x + 9 * s, y - h + 5 * s
  if t.autosave then
    local col = t.ok and 0xff60d080 or 0xffff7060
    local p = isz * 0.12
    dl:rect_filled(ix + p, iy + p, ix + isz - p, iy + isz - p, a(col, 0xff), 3 * s)
    dl:rect_filled(ix + isz * 0.3, iy + p, ix + isz * 0.7, iy + isz * 0.38, a(0xff10141a, 0xff))
    dl:rect_filled(ix + isz * 0.25, iy + isz * 0.55, ix + isz * 0.75, iy + isz - p * 1.5, a(0xffe8eef4, 0xff), 2 * s)
    local tx = ix + isz + 8 * s
    dl:text(tx, y - h + 4 * s, a(g.subtext_color, 0xff), t.ok and "Autosaved" or "Autosave skipped", fs * 0.85)
    local line = t.ok and ("File " .. tostring(t.slot or "?")) or tostring(t.why or "")
    dl:text(tx + 1, y - h + 4 * s + fs + 1, a(0xff000000, 0xc0), line, fs)
    dl:text(tx, y - h + 4 * s + fs, a(t.ok and g.text_color or 0xffff9080, 0xff), line, fs)
    return
  end
  if SUI.item_icon_uv and t.category then
    local u0, v0, u1, v1 = SUI.item_icon_uv(t.category, t.id, t.name)
    if u0 then dl:image(SUI.ITEM_ATLAS, ix, iy, ix + isz, iy + isz, a(0xffffffff, 0xff), u0, v0, u1, v1)
    elseif SUI.gear_icon_uv and type(t.id) == "number" and game.item_info then
      -- (equipment: the generic icon for its class or slot)
      u0, v0, u1, v1 = SUI.gear_icon_uv(game.item_info(t.category, t.id))
      if u0 then dl:image(SUI.GEAR_ATLAS, ix, iy, ix + isz, iy + isz, a(0xffffffff, 0xff), u0, v0, u1, v1) end
    end
  end
  -- "Obtained" and the item, the count, and where it came from.
  local tx = ix + isz + 8 * s
  dl:text(tx, y - h + 4 * s, a(g.subtext_color, 0xff), "Obtained", fs * 0.85)
  local line = t.name .. (t.count > 1 and ("  x" .. t.count) or "")
  dl:text(tx + 1, y - h + 4 * s + fs + 1, a(0xff000000, 0xc0), line, fs)
  dl:text(tx, y - h + 4 * s + fs, a(g.text_color, 0xff), line, fs)
  local src = f.show_source and SOURCE[t.source or ""]
  if src then
    local sw = select(1, ui.text_size(src)) * 0.8 * fs / ui.font_size()
    dl:text(x + w - sw - 8 * s, y - h + 5 * s, a(acc, 0xd0), src, fs * 0.8)
  end
end

-- The window: as tall as the most toasts at once, so it never moves as they
-- come and go; newest at the bottom, older ones pushed up.
function SUI.pickups_window()
  local f = settings.pickups
  local now = ui.time()
  for i = #toasts, 1, -1 do if now - toasts[i].t > f.length then table.remove(toasts, i) end end
  local layout = ui.layout_mode()
  if #toasts == 0 and not layout then return end
  SUI.window("pickups", false, function()
    local s = SUI.sx   -- (the window's scale and stretch)
    local fs = ui.font_size()
    local h = fs * 2 + 10 * s
    local w = 300 * SUI.sx
    local gap = 4 * s
    local x0, y0 = ui.cursor_screen_pos()
    local total = f.max * h + (f.max - 1) * gap
    local dl = ui.draw_list("window")
    local list = toasts
    if #list == 0 and layout then
      list = { { name = "Cordyceps", category = 10, id = 0, count = 1, source = "field", t = now - 1 },
               { name = "Health Drink", category = 10, id = 0, count = 2, source = "chest", t = now - 1 } }
    end
    local y = y0 + total
    for i = #list, 1, -1 do
      local t = list[i]
      local age = now - t.t
      local fade = age > f.length - 0.5 and math.max(0, (f.length - age) / 0.5) or 1
      if layout and list ~= toasts then fade = 1 end
      toast(dl, t, x0, y, w, h, s, fs, fade)
      y = y - h - gap
    end
    ui.dummy(w, total)
  end)
end

on("frame", function()
  local f = settings.pickups
  if SUI.has_part("pickup_toast") then
    if settings.global.enabled and f.enabled then hud.hide("pickup_toast") else hud.show("pickup_toast") end
  end
end)

function SUI.pickups_page(f)
  E.chk(f, "enabled", "Show pickup toasts")
  E.chk(f, "show_source", "Say where it came from (chest, broken open, found)")
  E.chk(f, "autosave", "Autosaves too (\"Autosaved, file 11\", or why it was skipped)")
  E.sld(f, "length", "Seconds shown", 1, 8, "%.1f")
  E.sldi(f, "max", "Most at once", 1, 10)
  if ui.button("Preview##pickups") then SUI.pickup_preview() end
end
