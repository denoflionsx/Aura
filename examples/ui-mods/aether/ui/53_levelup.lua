-- The Level Up popup. When Kite or a party member
-- gains a level, a banner like the Elemental Hit one shows "LEVEL UP" with
-- who and their new level, in gold, over their head as the game's does.
--
-- Aether spots the level-up itself (a party member's level going up while
-- they stay in the party); the game's own Level Up text is hidden while this
-- shows (hud.hide("level_up")).

local E = SUI.edit

SUI.DEFAULTS.levelup = { enabled = true, hide_game = true, scale = 1.1, height = 0.32, length = 2.6,
                         color = 0xffffd24a, who = 1, to_chat = true }
SUI.fill(settings, { levelup = SUI.DEFAULTS.levelup })

local levels = {}     -- [character key] = last level seen
local queue = {}      -- { title, sub, t } waiting or showing, oldest first

-- A level-up: the popup (for whoever settings.levelup.who covers), and a
-- line in the chat for anyone in the party.
local function announce(name, level, key, is_kite)
  local f = settings.levelup
  if f.who ~= 2 or is_kite then
    queue[#queue + 1] = { sub = ("%s  Lv %s"):format(tostring(name), tostring(level)), key = key, t = nil }
  end
  if f.to_chat and SUI.chat_add then
    SUI.chat_add({ name = "", kind = "system", levelup = true,
                   text = (is_kite and "You are" or (tostring(name) .. " is")) .. " now level " .. tostring(level) .. "." })
  end
end
function SUI.levelup_preview()
  local kite = game.party and game.party[1]
  local f = settings.levelup
  local chat = f.to_chat; f.to_chat = false
  announce(kite and kite.name or "Kite", (kite and kite.level or 1) + 1, kite and SUI.ckey(kite), true)
  f.to_chat = chat
end

-- Levels, watched each frame. A member seen for the first time (joining, a
-- zone change) only records a level; a rise afterwards is a level-up.
local function watch()
  local seen = {}
  for i, m in ipairs(game.party or {}) do
    local key = SUI.ckey(m)
    if key and m.level then
      seen[key] = true
      local before = levels[key]
      if before and m.level > before then announce(m.name, m.level, key, i == 1) end
      levels[key] = m.level
    end
  end
  for key in pairs(levels) do if not seen[key] then levels[key] = nil end end
end

on("frame", function()
  local f = settings.levelup
  do
    if settings.global.enabled and f.enabled then hud.hide("level_up") else hud.show("level_up") end
  end
  if not game.valid then levels = {}; return end
  watch()
  if not (f.enabled and settings.global.enabled) or #queue == 0 then
    if not f.enabled then queue = {} end
    return
  end
  -- One at a time: each waits for the one before.
  local cur = queue[1]
  cur.t = cur.t or ui.time()
  local t = ui.time() - cur.t
  if t > f.length then table.remove(queue, 1); return end
  SUI.popup_banner("LEVEL UP", cur.sub, f.color, t, f.length, f.height, f.scale, cur.key)
end)

function SUI.levelup_page(f)
  E.chk(f, "enabled", "Show the Level Up popup")
  E.cmb(f, "who", "Popup for", { "The whole party", "Only you" })
  E.chk(f, "to_chat", "A line in the chat for every level up in the party (\"Orca is now level 12.\")")
  E.sld(f, "scale", "Size", 0.5, 2.5, "%.2fx")
  E.sld(f, "height", "Height on screen when they aren't", 0.05, 0.9, "%.2f")
  E.sld(f, "length", "Seconds shown", 0.8, 5, "%.1f")
  E.col(f, "color", "Colour")
  if ui.button("Preview##levelup") then SUI.levelup_preview() end
end
