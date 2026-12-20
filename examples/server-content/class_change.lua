-- A class change NPC for the mmo server: copy this file into the server's server-content folder.
--
-- The player's game checks their bag before anything changes. Their weapon goes into it, and so
-- does armour the new class can't wear (Wavemasters wear light armour, Twin Blades and Long Arms
-- up to medium, the others anything). Without room for all of it they are told how many slots to
-- free, and pay nothing.

local TOWN = 0                  -- 0 Mac Anu, 1 Dun Loireag, ...
local POS = { 350, 5000, 600 }   -- beside the Chaos Gate
local FACING = 270              -- degrees (the street)
local COST = { 10, 0, 5 }       -- category, id, how many (5 Health Drinks); nil: free
local COST_NAME = "5 Health Drinks"
local COOLDOWN = 24 * 3600      -- seconds between changes; 0: none
local MIN_LEVEL = 1

local npc = spawn_npc{ body = "administrator", name = "Class Master", town = TOWN, pos = POS, facing = FACING }

-- Two classes a page (a question has at most 3 choices).
local PAGES = {
  { "Twin Blade", "Blademaster" },
  { "Heavy Blade", "Heavy Axeman" },
  { "Long Arm", "Wavemaster" },
}

local function change(p, class)
  p:set_class(class, function(ok, why, slots)
    if ok then
      if COST then p:take_item(COST[1], COST[2], COST[3]) end
      p.data.class_changed = server.time()
      log(p.name .. " is a " .. class .. " now")
    elseif why == "bag" then
      npc:say(p, "Your bag is too full for the gear you must take off. Free " .. slots .. (slots == 1 and " slot" or " slots") .. " and come back.")
    elseif why == "same" then
      npc:say(p, "You already are a " .. class .. ".")
    else
      npc:say(p, "Not now. Finish what you are doing first.")
    end
  end)
end

local function confirm(p, class)
  local price = COST and ("This costs " .. COST_NAME .. ". ") or ""
  npc:ask(p, price .. "Your weapon, and armour a " .. class .. " can't wear, go into your bag. Become a " .. class .. "?", { "Yes", "No" }, function(c)
    if c ~= 1 then return end
    if COST and not p:has_item(COST[1], COST[2], COST[3]) then
      npc:say(p, "Come back with " .. COST_NAME .. ".")
      return
    end
    change(p, class)
  end)
end

local function choose(p, page)
  local two = PAGES[page]
  npc:ask(p, "You are a " .. p:class() .. ". What would you be?", { two[1], two[2], "More..." }, function(c)
    if c == 3 then choose(p, page % #PAGES + 1)
    elseif c > 0 and two[c] == p:class() then npc:say(p, "You already are a " .. two[c] .. ".")
    elseif c > 0 then confirm(p, two[c]) end
  end)
end

function npc.on_talk(p)
  if not p:class() then return end -- (their game hasn't said yet)
  local left = (p.data.class_changed or 0) + COOLDOWN - server.time()
  if p:level() < MIN_LEVEL then
    npc:say(p, "Come back at level " .. MIN_LEVEL .. ".")
  elseif p.data.class_changed and left > 0 then
    npc:say(p, "You changed not long ago. Come back in " .. math.ceil(left / 3600) .. " hours.")
  else
    choose(p, 1)
  end
end
