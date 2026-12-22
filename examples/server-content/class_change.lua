-- A class change NPC for the mmo server: copy this file into the server's server-content folder.
--
-- The player's game checks their bag before anything changes. Their weapon goes into it, and so
-- does armour the new class can't wear (Wavemasters wear light armour, Twin Blades and Long Arms
-- up to medium, the others anything). Without room for all of it they are told how many slots to
-- free, and pay nothing.

local TOWN = 0                     -- 0 Mac Anu, 1 Dun Loireag, ...
local POS = { 350, 5000, 600 }     -- beside the Chaos Gate
local FACING = 270                 -- degrees (the street)
local COST = { "Health Drink", 5 } -- nil: free
local COOLDOWN = 24 * 3600         -- seconds between changes; 0: none
local MIN_LEVEL = 1

local CLASSES = { "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster" }

local npc = spawn_npc{ body = "administrator", name = "Class Master", town = TOWN, pos = POS, facing = FACING }

function npc.on_talk(p)
  local now = p:class()
  if not now then return end -- (their game hasn't said yet)
  if p:level() < MIN_LEVEL then return npc:say(p, "Come back at level " .. MIN_LEVEL .. ".") end
  local left = (p.data.class_changed or 0) + COOLDOWN - server.time()
  if left > 0 then return npc:say(p, "You changed not long ago. Come back in " .. math.ceil(left / 3600) .. " hours.") end

  local rows = {}
  for i, class in ipairs(CLASSES) do rows[i] = { class, enabled = class ~= now } end
  local class = CLASSES[npc:ask(p, "You are a " .. now .. ". What would you be?", rows)]
  if not class then return end

  local price = COST and "This costs " .. COST[2] .. " " .. COST[1] .. "s. " or ""
  if npc:ask(p, price .. "Your weapon, and armour a " .. class .. " can't wear, go into your bag. Become a " .. class .. "?", { "Yes", "No" }) ~= 1 then return end

  local ok, why, slots = p:set_class(class, { cost = COST })
  if ok then
    p.data.class_changed = server.time()
    log(p.name .. " is a " .. class .. " now")
    npc:say(p, "It is done. You are a " .. class .. ".")
  elseif why == "missing" then
    npc:say(p, "Come back with " .. COST[2] .. " " .. COST[1] .. "s.")
  elseif why == "bag" then
    npc:say(p, "Your bag is too full for the gear you must take off. Free " .. slots .. (slots == 1 and " slot" or " slots") .. " and come back.")
  else
    npc:say(p, "Not now. Finish what you are doing first.")
  end
end
