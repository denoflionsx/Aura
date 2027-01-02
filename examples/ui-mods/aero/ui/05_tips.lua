-- Item and skill tooltips; equipment is compared with what's worn.

local SLOT_OF = { [6] = "Head", [7] = "Body", [8] = "Hand", [9] = "Leg" }

function A.slot_of(category)
  if category and category <= 5 then return "Weapon" end
  return SLOT_OF[category]
end

-- What c wears where this category goes.
function A.worn(c, category)
  local slot = A.slot_of(category)
  if not c or not slot then return nil end
  for _, e in ipairs(c.equipment or {}) do
    if e.slot == slot then return e.item end
  end
  return nil
end

-- Armor's level is its weight (1 to 3), not a character level: the heaviest each class wears, by job.
local HEAVIEST = { [0] = 2, 3, 3, 3, 2, 1 }

-- Why c can never wear this armor, or nil.
function A.too_heavy(info, c)
  local most = info and info.level and c and HEAVIEST[c.job]
  return most and info.level > most and "Too heavy for a " .. (c.job_name or "this class") or nil
end

-- { { stat, change } } from wearing info instead of worn_info.
function A.compare(info, worn_info)
  local old = {}
  for _, st in ipairs(worn_info and worn_info.stats or {}) do old[st.name] = st.value end
  local out, seen = {}, {}
  for _, st in ipairs(info and info.stats or {}) do
    out[#out + 1] = { st.name, st.value - (old[st.name] or 0) }
    seen[st.name] = true
  end
  for _, st in ipairs(worn_info and worn_info.stats or {}) do
    if not seen[st.name] then out[#out + 1] = { st.name, -st.value } end
  end
  return out
end

local function lines(t)
  for _, l in ipairs(t or {}) do
    if l ~= "" then ui.text_wrapped(l) end
  end
end

-- An item's lines (the tooltip, and the menu's detail pane); who: compared against (Kite).
function A.item_body(category, id, count, who, compact)
  local info = A.item_info(category, id)
  if not info then return end
  A.tip_title(info.name)
  local kind = info.job_name or A.CATEGORIES[category] or "?"
  ui.text_disabled(kind .. (A.slot_of(category) and ("  " .. A.slot_of(category)) or ""))
  if count and category ~= 15 then ui.text_colored(A.capacity_color(count, 99), "Owned " .. count .. " / 99") end
  who = who or game.player
  local heavy = A.too_heavy(info, who)
  if heavy then ui.text_colored(A.C.bad, heavy) end
  if info.job and who and who.job and category <= 5 and info.job ~= who.job then
    ui.text_colored(A.C.bad, "Not " .. (who.name or "Kite") .. "'s weapon")
  end
  local worn = A.worn(who, category)
  local compare = worn and not (worn.category == category and worn.id == id)
  for _, st in ipairs(info.stats or {}) do
    if compact and compare then break end
    ui.text_colored(st.value > 0 and A.C.text or A.C.bad, string.format("%+d  %s", st.value, st.name))
  end
  for _, e in ipairs(info.effects or {}) do ui.text_colored(A.C.drain, e.name .. "  " .. e.value) end
  for _, sid in ipairs(info.skills or {}) do
    local sk = A.skill_info(sid)
    if sk then ui.text_colored(A.KIND[sk.kind] and A.KIND[sk.kind][2] or A.C.cyan, "Grants " .. sk.name) end
  end
  if info.skill then
    local sk = A.skill_info(info.skill)
    if sk then ui.text_colored(A.C.dim, "Casts " .. sk.name .. (sk.target == "party" and " on the party" or " on an enemy")) end
  end
  ui.spacing()
  lines(info.description)
  if compare then
    local wi = A.item_info(worn.category, worn.id)
    if wi then
      ui.separator()
      ui.text_disabled("Instead of " .. wi.name .. ":")
      local any = false
      for _, d in ipairs(A.compare(info, wi)) do
        if d[2] ~= 0 then
          any = true
          ui.text_colored(d[2] > 0 and A.C.good or A.C.bad, string.format("%+d  %s", d[2], d[1]))
        end
      end
      if not any then ui.text_disabled("The same stats") end
    end
  elseif worn then
    ui.text_colored(A.C.cyan, "Worn now")
  end
  if compact then return end
  if info.price and info.price > 0 then
    ui.text_colored(A.C.number, "Sells for " .. A.short(info.sell_price) .. " GP")
  end
end

function A.item_tooltip(category, id, count, who)
  if not A.item_info(category, id) then return end
  if not A.tip_begin() then return end
  A.item_body(category, id, count, who)
  A.tip_end()
end

function A.skill_body(id, sp_now)
  local info = A.skill_info(id)
  if not info then return end
  local k = A.KIND[info.kind]
  A.tip_title(info.name, k and k[2])
  ui.text_disabled((k and k[1] or info.kind or "") .. (info.target == "party" and "  on the party" or "  on an enemy"))
  if (info.sp_cost or 0) > 0 then
    local short = sp_now and sp_now < info.sp_cost
    ui.text_colored(short and A.C.bad or A.C.sp[1], info.sp_cost .. " SP" .. (short and "  (not enough)" or ""))
  end
  ui.spacing()
  lines(info.description)
end

function A.skill_tooltip(id, sp_now)
  if not A.skill_info(id) then return end
  if not A.tip_begin() then return end
  A.skill_body(id, sp_now)
  A.tip_end()
end
