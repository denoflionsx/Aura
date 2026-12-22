-- A Virus Core decompiler for the mmo server: copy this file into the server's server-content folder.
--
-- He takes a Virus Core apart into two simpler ones of one kind, which the player chooses:
-- J, K, L -> G, H, I -> D, E, F -> A, B, C. Cores M to Z belong to the story: he leaves them alone.

local TOWN = 0                    -- 0 Mac Anu, 1 Dun Loireag, ...
local POS = { -350, 5000, 600 }   -- beside the Chaos Gate, across from the Class Master
local FACING = 90                 -- degrees (the street)
local APART = 2                   -- simpler cores from one
local COMBINE = nil               -- a number: he also makes one better core from this many

local CORES = 15                  -- the key items' category; ids 0 to 11 are cores A to L
local npc = spawn_npc{ body = "ctr2", name = "Core Decompiler", town = TOWN, pos = POS, facing = FACING }

local function letter(id) return string.char(65 + id) end
local function have(p, id) return p:item_count(CORES, id) or 0 end
local function row(p, id, enabled) return { ("Core %s  x%d"):format(letter(id), have(p, id)), enabled = enabled } end

-- One question of the cores they carry, first to last: `take` of one changed for `give` of one from
-- the group `step` away. False once they're done, or carry none (then `none` is said, if given).
local function change(p, question, none, first, last, take, give, step)
  local ids, rows = {}, {}
  for id = first, last do
    if have(p, id) >= take then
      ids[#ids + 1] = id
      rows[#rows + 1] = row(p, id)
    end
  end
  if #ids == 0 then
    if none then npc:say(p, none) end
    return false
  end
  local from = ids[npc:ask(p, question, rows)]
  if not from then return false end

  local group = (from // 3 + step) * 3
  rows = {}
  for id = group, group + 2 do rows[#rows + 1] = row(p, id, have(p, id) + give <= 99) end
  local to = npc:ask(p, ("%d Core %s for %d of these. Which do you need?"):format(take, letter(from), give), rows)
  if to == 0 then return true end
  to = group + to - 1

  local most = math.min(have(p, from) // take, (99 - have(p, to)) // give)
  local counts = { 1 }
  if most > 5 then counts[2] = 5 end
  if most > 1 then counts[#counts + 1] = most end
  local n = 1
  if #counts > 1 then
    rows = {}
    for i, c in ipairs(counts) do rows[i] = ("%d for %d"):format(c * take, c * give) end
    n = counts[npc:ask(p, ("Core %s for Core %s. How many?"):format(letter(from), letter(to)), rows)]
    if not n then return true end
  end

  local ok, why = p:exchange{ take = { CORES, from, n * take }, give = { CORES, to, n * give } }
  if ok then
    log(("%s: %d Core %s for %d Core %s"):format(p.name, n * take, letter(from), n * give, letter(to)))
  elseif why == "busy" then
    npc:say(p, "Finish your trade first.")
    return false
  else
    npc:say(p, "Your cores have changed. Look again.")
  end
  return true
end

-- ... again and again, until they back out.
local function changes(p, question, none, ...)
  while change(p, question, none, ...) do none = nil end
end

local function apart(p)
  changes(p, "Which core shall I take apart?", "I take Virus Cores D to L apart into simpler ones. Bring me one.", 3, 11, 1, APART, -1)
end

function npc.on_talk(p)
  if not p:item_count(CORES, 0) then return end -- (their game hasn't said yet)
  if not COMBINE then return apart(p) end
  local c = npc:ask(p, "Virus Cores: simpler ones, or a better one?", { "Take apart", "Combine" })
  if c == 1 then
    apart(p)
  elseif c == 2 then
    changes(p, "Which cores shall I combine?", ("I make one better core from %d of a kind, A to I."):format(COMBINE), 0, 8, COMBINE, 1, 1)
  end
end
