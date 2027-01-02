-- Building the hotbar, and the inventory. A Skills window and the Inventory list what
-- Kite has, with their icons; drag one onto a hotbar slot (or click it, then
-- click a slot) to put it there. While either window is open, hotbar slots
-- can be dragged onto each other to swap them, and right-clicked to clear.
--
-- Slots are Aether's own, kept with the save (25_hotbar.lua); for dragging,
-- ImGui's drag and drop (ui.begin_drag_source ...): ui-mods-api-requests.md,
-- section 20. Without drag and drop, click-to-place still works.

local DRAG = "aether_hotbar"   -- the drag-and-drop payload type
SUI.build = { skills = false, items = false, picked = nil, msg = nil, msg_t = 0 }
local B = SUI.build

local SKILL_TABS = {
  { "All" }, { "Attack", "attack" }, { "Magic", "magic" }, { "Recovery", "recovery" },
  { "Strengthen", "strengthen" }, { "Weaken", "weaken" }, { "Data Drain", "data_drain" },
}
local skill_tab = 1

local function say(m) B.msg, B.msg_t = m, ui.time() end

function SUI.building() return B.skills or B.items or B.picked ~= nil end

-- An entry as text, for the drag-and-drop payload, and back.
local function encode(e)
  if e.kind == "skill" then return "skill:" .. e.id end
  if e.kind == "item" then return ("item:%d:%d"):format(e.category, e.id) end
  if e.kind == "slot" then return "slot:" .. e.slot end
  return ""
end
local function decode(t)
  local k, a, b = t:match("^(%a+):(%-?%d+):?(%-?%d*)$")
  if k == "skill" then return { kind = "skill", id = tonumber(a) } end
  if k == "item" then return { kind = "item", category = tonumber(a), id = tonumber(b) } end
  if k == "slot" then return { kind = "slot", slot = tonumber(a) } end
end

-- Puts an entry (or nothing) on hotbar slot i. On the player's click or drop.
function SUI.set_slot(i, e)
  if not SUI.can_set_slots() then say("The runtime can't set hotbar slots yet.") return false end
  local ok = SUI.write_slot(i, e)
  if not ok then say("The hotbar didn't take that.") end
  return ok
end

-- What's on slot i now, as an entry (for swapping).
local function slot_entry(i)
  local s = SUI.slot_state(i)
  if s.empty then return nil end
  if s.kind == "skill" then return { kind = "skill", id = s.id, name = s.name } end
  return { kind = "item", category = s.category, id = s.id, name = s.name }
end

-- A dropped or placed entry onto slot i: a skill or item goes there; another
-- slot's contents swap with this one's.
function SUI.place_on_slot(i, e)
  if e.kind == "slot" then
    if e.slot == i then return end
    local a, b = slot_entry(e.slot), slot_entry(i)
    SUI.set_slot(i, a)
    SUI.set_slot(e.slot, b)
  elseif e.kind == "none" then SUI.set_slot(i, nil)
  else
    SUI.set_slot(i, e)
  end
end

-- What's being placed, onto slot i (clicked, or its buttons pressed).
function SUI.place_picked(i)
  local e = B.picked
  if not e then return end
  B.picked = nil
  SUI.place_on_slot(i, e)
end

-- The hotbar's side (25_hotbar.lua calls these for each slot, right after its
-- clickable area): drop target, drag source, click to place, right-click to clear.
function SUI.slot_build(i, s, clicked)
  if ui.layout_mode() then return false end
  local handled = false
  if ui.begin_drop_target and ui.begin_drop_target() then
    local p = ui.accept_drop(DRAG)
    if p then local e = decode(p); if e then SUI.place_on_slot(i, e) end; handled = true end
    ui.end_drop_target()
  end
  if SUI.building() then
    if not s.empty and ui.begin_drag_source and ui.begin_drag_source() then
      ui.set_drag_payload(DRAG, encode({ kind = "slot", slot = i }))
      ui.text(s.name or "?")
      ui.end_drag_source()
    end
    if clicked and B.picked then SUI.place_picked(i); handled = true end
    if ui.is_item_clicked(1) then SUI.set_slot(i, nil); handled = true end
  end
  return handled
end

-- A tile: icon, name, and the ways to move it to the hotbar.
-- Item locks (menu.protect): the game won't sell, discard, throw away,
-- trade or give a locked item, in any menu. (nil without the runtime's locks)
local function has_locks() return menu and menu.protect and menu.protected and true or false end
local function is_locked(it)
  if not has_locks() then return false end
  local ok, v = pcall(menu.protected, { category = it.category, id = it.id })
  return ok and v == true
end
local function set_lock(it, on_)
  local x = { category = it.category, id = it.id }
  pcall(on_ and menu.protect or menu.unprotect, x)
end

-- A padlock in a tile's top-right corner.
local function draw_lock(dl, x, y, size)
  local s = math.max(8, size * 0.28)
  local lx, ly = x + size - s - 2, y + 2
  local col = SUI.c(0xffffd060)
  dl:rect_filled(lx - 1, ly + s * 0.42 - 1, lx + s + 1, ly + s + 1, SUI.c(0xc0000000), 2)
  dl:rect(lx + s * 0.22, ly, lx + s * 0.78, ly + s * 0.6, col, s * 0.3, math.max(1.5, s * 0.14))
  dl:rect_filled(lx, ly + s * 0.42, lx + s, ly + s, col, 2)
end

local function tile(e, size, dim, tip, icon, no_place)
  local x, y = ui.cursor_screen_pos()
  local clicked = ui.invisible_button("##" .. encode(e), size, size)
  local hovered = ui.is_item_hovered()
  local right = ui.is_item_clicked(1)
  local dl = ui.draw_list("window")
  local g = settings.global
  dl:rect_filled(x, y, x + size, y + size, g.bar_bg, 4)
  local tint = dim and 0xff707070 or 0xffffffff
  if icon then
    local u0, v0, u1, v1, atlas = icon()
    if u0 then dl:image(atlas, x + 1, y + 1, x + size - 1, y + size - 1, tint, u0, v0, u1, v1) end
  end
  local picked = B.picked and encode(B.picked) == encode(e)
  dl:rect(x, y, x + size, y + size, (hovered or picked) and g.target_color or g.border_color, 4, picked and 2.5 or 1)
  if e.locked then draw_lock(dl, x, y, size) end
  if not no_place and ui.begin_drag_source and ui.begin_drag_source() then
    ui.set_drag_payload(DRAG, encode(e))
    ui.text(e.name or "?")
    ui.end_drag_source()
  end
  if clicked and not no_place then B.picked = picked and nil or e end
  if hovered and tip and not picked and not SUI.item_menu_open then ui.tooltip(tip) end
  return right
end

local lines = SUI.joined

local function grid(entries, size, draw, fixed_per)
  local per = fixed_per or math.max(1, math.floor((select(1, ui.content_region_avail()) + 4) / (size + 6)))
  for i, e in ipairs(entries) do
    if (i - 1) % per ~= 0 then ui.same_line() end
    ui.push_id(i)
    ui.begin_group()
    draw(e)
    ui.end_group()
    ui.pop_id()
  end
  if #entries == 0 then ui.text_disabled("Nothing here.") end
end

local function tabs(list, current)
  for i, t in ipairs(list) do
    if i > 1 then ui.same_line() end
    if ui.small_button((i == current and ("[" .. t[1] .. "]") or t[1]) .. "##tab" .. i) then current = i end
  end
  return current
end

local function footer()
  ui.separator()
  if B.picked then
    ui.text_colored(settings.global.target_color, "Placing " .. (B.picked.name or "?") .. ": click a hotbar slot, or pick one here.")
    if SUI.crossbar_on() then SUI.glyph_text("Crossbar: hold " .. SUI.crossbar_hint() .. " and press the slot's button.", settings.global.target_color) end
    -- (the slots as buttons too: a controller can't reach the hotbar)
    for i = 1, SUI.HOTBAR_N or 10 do
      if i > 1 then ui.same_line() end
      if ui.small_button(tostring(i % 10) .. "##put" .. i) then SUI.place_picked(i); break end
    end
    if B.picked then
      ui.same_line()
      if ui.small_button("Cancel##placing") then B.picked = nil end
    end
    if B.picked and B.picked.kind == "item" and SUI.open_item_actions then
      if ui.small_button("Item actions...") then SUI.open_item_actions(B.picked) end
    end
  else
    ui.text_disabled(ui.begin_drag_source and "Drag onto a hotbar slot, or click then click a slot. Right-click a slot to clear it."
      or "Click one, then click a hotbar slot. Right-click a slot to clear it.")
    -- Clearing a slot without the mouse.
    ui.text_disabled("Clear a slot:")
    for i = 1, SUI.HOTBAR_N or 10 do
      ui.same_line()
      if ui.small_button(tostring(i % 10) .. "##clear" .. i) then SUI.set_slot(i, nil) end
    end
    if SUI.crossbar_on() and ui.small_button("Clear a crossbar slot...") then B.picked = { kind = "none", name = "nothing (clears the slot)" } end
  end
  if not SUI.can_set_slots() then ui.text_colored(0xffff8060, "The runtime can't set hotbar slots yet: nothing will change.") end
  if B.msg and ui.time() - B.msg_t < 4 then ui.text_colored(0xffff8060, B.msg) end
end

-- (w nil: sized to its contents, as wide as `wrap`)
SUI.register_window("Aether Skills", "Skills (hotbar building)")
SUI.register_window("Aether Inventory", "Inventory")
local function window(title, open_key, w, h, body, wrap)
  if SUI.free_hidden(title) then B[open_key] = false; return end
  local u = ui.scale()
  local dw, dh = ui.display_size()
  if w then ui.set_next_window_size(w * u, h * u, "first") end
  ui.set_next_window_pos(dw * (open_key == "skills" and 0.3 or 0.7), dh * 0.45, "first", 0.5, 0.5)
  if SUI.begin_free(title, { no_collapse = true, auto_resize = w == nil,
      on_close = function() B[open_key] = false end }) then
    body()
    if wrap then ui.push_text_wrap(ui.cursor_pos() + wrap) end
    footer()
    if wrap then ui.pop_text_wrap() end
  end
  SUI.end_free()
end

local function skills_window()
  local size = settings.build.icon * ui.scale()
  window("Aether Skills", "skills", 420, 420, function()
    skill_tab = tabs(SKILL_TABS, skill_tab)
    local want = SKILL_TABS[skill_tab][2]
    local list = {}
    local kite = game.party[1]
    for _, s in ipairs(kite and kite.skills or {}) do
      if not want or s.kind == want then list[#list + 1] = { kind = "skill", id = s.id, name = s.name, sp = s.sp_cost, usable = s.usable } end
    end
    if not (kite and kite.skills) then ui.text_disabled("Kite's skills come with the runtime's menu data.") end
    grid(list, size, function(e)
      local info = game.skill_info and game.skill_info(e.id) or {}
      local tip = e.name .. (e.sp and ("   SP " .. e.sp) or "") .. "\n" .. lines(info.description)
      tile(e, size, e.usable == false, tip, function()
        local u0, v0, u1, v1 = SUI.skill_icon_uv(e.id, e.name)
        return u0, v0, u1, v1, SUI.SKILL_ATLAS
      end)
      if settings.build.names then ui.text_disabled(e.name:sub(1, 9)) end
    end)
  end)
end

-- The inventory: every item Kite carries, by kind. Usable ones (recovery,
-- spells, tools) go on the hotbar as before; a right-click on any item opens
-- its actions (use, equip, the hotbar, stats, discard), each confirmed first.
local INV_TABS = { { "All" }, { "Recovery", "recovery" }, { "Spells", "spells" }, { "Tools", "tools" },
                   { "Equipment", "equipment" }, { "Other", "other" } }
local inv_tab = 1
local HOTBAR_KINDS = { [10] = true, [11] = true, [12] = true, [13] = true }   -- recovery, spells, cards, tools

local function kind_of(it, info)
  if it.category == 10 then return "recovery" elseif it.category == 11 then return "spells"
  elseif it.category == 13 then return "tools" elseif info and info.equip_slot then return "equipment" end
  return "other"
end

-- The actions menu: { it, x, y, ask = { text, fn } or nil, opened, left }.
-- Each opening is a new window (ctx_n): a new window opens over the others.
local CTX = nil
local ctx_n = 0

local function act(name, ...)
  if not (menu and menu.act) then say("The runtime has no menu.act."); return false end
  local ok, why = menu.act(name, ...)
  if not ok then say("Couldn't " .. name:gsub("_", " ") .. ": " .. tostring(why or "not now")) end
  return ok
end

-- Asks before doing it: the menu turns into "text  [Yes] [No]".
local function ask(text, fn) CTX.ask = { text = text, fn = fn } end

local function ctx_body(it, info)
  ui.text_colored(settings.global.target_color, it.name or "?")
  if (it.count or 1) > 1 then ui.same_line(); ui.text_disabled("x" .. it.count) end
  ui.separator()
  local busy = game.personal_ready == false
  local function item_btn(label, enabled)
    if enabled == false then ui.text_disabled(label); return false end
    return ui.selectable(label)
  end
  if HOTBAR_KINDS[it.category] then
    local can = it.usable ~= false and not busy
    if it.category == 10 then
      for _, m in ipairs(game.party or {}) do
        local key = SUI.ckey(m)
        if key and item_btn("Use on " .. (m.name or "?"), can) then
          ask(("Use %s on %s?"):format(it.name, m.name or "?"), function() act("use_item", it, key) end)
        end
      end
    elseif it.category == 11 and game.target and SUI.ckey(game.target) then
      local t = game.target
      if item_btn("Use on " .. (t.name or "the target"), can) then
        ask(("Use %s on %s?"):format(it.name, t.name or "the target"), function() act("use_item", it, SUI.ckey(t)) end)
      end
    else
      if item_btn("Use", can) then ask(("Use %s?"):format(it.name), function() act("use_item", it) end) end
    end
    ui.text_disabled("Put on hotbar slot:")
    for i = 1, 10 do
      if i > 1 then ui.same_line() end
      if ui.small_button(tostring(i % 10) .. "##hb" .. i) then
        SUI.set_slot(i, { kind = "item", category = it.category, id = it.id, name = it.name }); CTX = nil; return
      end
    end
    if SUI.crossbar_on() and item_btn("Put on the crossbar...") then
      B.picked = { kind = "item", category = it.category, id = it.id, name = it.name }; CTX = nil; return
    end
  end
  if info and info.equip_slot then
    local kite = game.party and game.party[1]
    local key = kite and SUI.ckey(kite)
    local heavy = SUI.too_heavy(info, kite)
    if heavy then ui.text_disabled(heavy)
    elseif key and item_btn("Equip", not busy) then
      ask(("Equip %s?"):format(it.name), function() act("equip", key, it) end)
    end
  end
  if item_btn("Stats") then SUI.item_stats(it); CTX = nil; return end
  local locked = is_locked(it)
  if has_locks() and item_btn(locked and "Unlock" or "Lock (can't be sold, discarded or traded)") then
    set_lock(it, not locked); CTX = nil; return
  end
  local n = it.count or 1
  if locked then ui.text_disabled("Locked: can't be discarded")
  elseif item_btn("Discard one", not busy) then
    ask(("Discard one %s?"):format(it.name), function() SUI.pending_drop = { action = "discard", item = it, count = 1 }; act("discard", it, 1) end)
  end
  if not locked and n > 1 and item_btn(("Discard all (%d)"):format(n), not busy) then
    ask(("Discard all %d %s?"):format(n, it.name), function() SUI.pending_drop = { action = "discard", item = it, count = n }; act("discard", it, n) end)
  end
  if busy then ui.text_disabled("(waits until out of battle, no menu or scene up)") end
  ui.separator()
  if ui.selectable("Cancel") then CTX = nil end
end

local function ctx_window()
  if not CTX then return end
  if CTX.wait then CTX.wait = nil; return end
  -- (gone from Kite's items meanwhile: nothing to act on)
  local it
  for _, x in ipairs(game.items or {}) do if x.category == CTX.it.category and x.id == CTX.it.id then it = x end end
  if not it then CTX = nil; return end
  ui.set_next_window_pos(CTX.x, CTX.y, "always")
  if SUI.begin_free("Aether Item actions###itemactions" .. ctx_n, { no_title = true, auto_resize = true, no_collapse = true, no_saved = true,
      nav_close = function() CTX = nil end }) then
    if CTX.ask then
      ui.text(CTX.ask.text)
      if ui.button("Yes##ctxyes") then local fn = CTX.ask.fn; CTX = nil; fn()
      else
        ui.same_line()
        if ui.button("No##ctxno") then CTX.ask = nil end
      end
    else
      ctx_body(it, game.item_info and game.item_info(it.category, it.id))
    end
    -- Closes once the mouse has been away from it a moment.
    if CTX then
      local now = ui.time()
      if ui.is_window_hovered() then CTX.left = nil; CTX.opened = true
      elseif not CTX.left then CTX.left = now
      -- (opened from the controller: it stays until chosen or Cancel)
      elseif now - CTX.left > (CTX.opened and 0.6 or 2.5) and not CTX.ask and not CTX.pad then CTX = nil end
    end
  end
  SUI.end_free()
end

-- Opens an item's actions (lock, discard, ...) by the Inventory, for the
-- controller's ways in (no mouse position to put it at).
function SUI.open_item_actions(e)
  local wx, wy = 0, 0
  local r = SUI.free_last["Aether Inventory"]
  if r then wx, wy = r[1] + r[3] + 8, r[2] end
  CTX = { it = { category = e.category, id = e.id, name = e.name }, x = wx, y = wy, wait = true, pad = true }
  ctx_n = ctx_n + 1
end

local function items_window()
  local size = settings.build.icon * ui.scale()
  -- (as wide as ten items, always)
  local per = 10
  window("Aether Inventory", "items", nil, nil, function()
    inv_tab = tabs(INV_TABS, inv_tab)
    local want = INV_TABS[inv_tab][2]
    local list = {}
    for _, it in ipairs(game.items or {}) do
      local info = game.item_info and game.item_info(it.category, it.id) or nil
      if not want or kind_of(it, info) == want then
        list[#list + 1] = { kind = "item", category = it.category, id = it.id, name = it.name, count = it.count,
                            usable = it.usable, info = info, locked = is_locked(it) }
      end
    end
    grid(list, size, function(e)
      local info = e.info or {}
      local tip = e.name .. "   x" .. tostring(e.count or 1) .. (e.locked and "   (locked)" or "") .. "\n"
        .. SUI.item_tip_text(info.description) .. "\nRight-click: actions" .. (has_locks() and ", lock" or "")
      local hb = HOTBAR_KINDS[e.category]
      local right = tile(e, size, hb and e.usable == false, tip, function()
        local u0, v0, u1, v1 = SUI.item_icon_uv(e.category, e.id, e.name)
        if u0 then return u0, v0, u1, v1, SUI.ITEM_ATLAS end
        u0, v0, u1, v1 = SUI.gear_icon_uv(e.info)
        return u0, v0, u1, v1, SUI.GEAR_ATLAS
      end, not hb)
      if ui.is_item_focused and ui.is_item_focused() then B.focused_item = e end
      if right then
        local mx, my = ui.mouse_pos()
        -- (drawn from the next frame: the click brings the inventory to the
        -- front first, then the menu appears, and opens over it)
        CTX = { it = { category = e.category, id = e.id, name = e.name }, x = mx + 4, y = my + 4, wait = true }
        ctx_n = ctx_n + 1
      end
      if settings.build.names then ui.text_disabled(e.name:sub(1, 9)) else ui.text_disabled("x" .. tostring(e.count or 1)) end
    end, per)
    if not game.items then ui.text_disabled("Kite's items come with the runtime's menu data.") end
    -- A right-stick click on the focused item (the runtime's context menu):
    -- its actions, as a right-click gives them.
    if ui.begin_context and B.focused_item then
      if ui.begin_context() then
        local e = B.focused_item
        ui.text_disabled(tostring(e.name))
        if ui.selectable("Actions...") then SUI.open_item_actions(e) end
        if ui.selectable("Put on the hotbar...") then B.picked = e end
        ui.end_context()
      end
    end
  end, per * (size + 6))
end

on("frame", function()
  if not game.valid or not settings.global.enabled or SUI.hidden then B.picked = nil; return end
  if B.skills then skills_window() end
  if B.items then items_window() end
  if B.items then ctx_window() else CTX = nil end
  SUI.item_menu_open = CTX ~= nil
  if not (B.skills or B.items) and not B.picked then return end
  -- What's being placed, by the mouse.
  if B.picked then
    local mx, my = ui.mouse_pos()
    local dl = ui.draw_list("foreground")
    SUI.label(dl, mx + 16, my + 8, "Placing " .. (B.picked.name or "?"), settings.global.target_color)
  end
end)

function SUI.build_page(f)
  local E = SUI.edit
  if ui.button(B.skills and "Close the Skills window" or "Open the Skills window") then B.skills = not B.skills end
  ui.same_line()
  if ui.button(B.items and "Close the Inventory" or "Open the Inventory") then B.items = not B.items end
  E.sldi(f, "icon", "Icon size", 24, 72)
  E.chk(f, "names", "Names under the icons")
end

