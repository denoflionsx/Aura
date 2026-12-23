-- Trades and presents, in Obsidian's look. A trade (game.trade): the partner's offers on the left,
-- Kite's items on the right with what each is worth to them. Pick an offer, then click items to put
-- them in (again for more; a right click, or L1 and R1 with a pad, takes one back), up to three kinds;
-- the bar under them shows what's given against the offer's worth (a fixed trade lists what it wants,
-- filled in for the player). Trade asks in the footer, then trades (menu.act "trade"). A present: Kite's
-- items and a count (menu.act "present"). The game's notices and the partner's reply come as dialogs.
-- API: game.trade (offers, items, worth, wants, fixed, partner, stage), menu.act("trade"/"present"),
-- ui.is_item_clicked, ui.category_step.

local want = nil -- the offer picked (its key)
local give = {}  -- key -> how many of it Kite gives
local present = {}

local function kinds()
  local n = 0
  for _ in pairs(give) do n = n + 1 end
  return n
end

local function add(it, n)
  local k = O.key(it)
  local now = math.max(0, math.min(it.count or 0, (give[k] or 0) + n))
  if now > 0 and not give[k] and kinds() >= 3 then O.toast("Up to three kinds of items", O.C.dim) return end
  give[k] = now > 0 and now or nil
  O.unask()
end

local function name(it) return it.name or (O.item_info(it.category, it.id) or {}).name or "?" end

local function trade_window(tr)
  if O.sheet("Trade", 800, 520) then
    local s = O.s
    local x, y = ui.cursor_pos()
    local w, h = O.room()
    local lw = (w - 14 * s) / 2
    local rx = x + lw + 14 * s
    local lh = h - 22 * s - 64 * s
    ui.text_colored(settings.accent, tr.partner.name .. " offers")
    ui.set_cursor_pos(rx, y)
    ui.text_colored(settings.accent, tr.fixed and "What they want for it" or "Kite gives")
    if not tr.fixed then
      ui.same_line()
      ui.text_colored(O.C.dim, "click: one more, right click: one less")
    end
    local offer
    for _, o in ipairs(tr.offers) do if O.key(o) == want then offer = o end end
    ui.set_cursor_pos(x, y + 22 * s)
    local picked = O.list("offers", tr.offers, lw, lh, function(o, _, inner)
      local clicked = O.row("##offer", inner, { icon = O.item_icon(o), label = name(o) .. (o.count > 1 and ("  x" .. o.count) or ""),
        note = o.worth and ("worth " .. O.short(o.worth)) or nil, selected = O.key(o) == want })
      if ui.is_item_hovered() then O.item_tooltip(o.category, o.id, o.count) end
      return clicked
    end, "Nothing to offer.")
    if picked and O.key(picked) ~= want then
      if offer and O.same(offer, picked) then give = {} end
      offer, want = picked, O.key(picked)
      O.unask()
    end
    local list, words, enough, got = {}, {}, true, 0
    if offer and tr.fixed then
      ui.set_cursor_pos(rx, y + 22 * s)
      O.list("wants", offer.wants or {}, lw, lh, function(e, _, inner)
        local have = O.owned(tr.items, e)
        local ok = have >= e.count and not O.locked(e)
        enough = enough and ok
        O.row("##want", inner, { icon = O.item_icon(e), label = e.count .. "  " .. name(e), note = O.locked(e) and "locked" or "Kite has " .. have, note_color = ok and O.C.good or O.C.bad })
        return false
      end, "Nothing.")
      for _, e in ipairs(offer.wants or {}) do
        list[#list + 1] = { e, e.count }
        words[#words + 1] = e.count .. " " .. name(e)
      end
    elseif not tr.fixed then
      ui.set_cursor_pos(rx, y + 22 * s)
      O.list("give", tr.items, lw, lh, function(it, _, inner)
        local n = give[O.key(it)] or 0
        local no = O.locked(it) or it.category == 15 or offer and O.same(it, offer)
        local clicked = O.row("##mine", inner, { icon = O.item_icon(it), label = name(it), dim = no, selected = n > 0,
          note = no and (O.locked(it) and "locked" or "") or (n > 0 and n .. " of " or "x") .. (it.count or 0) .. "    " .. O.short(it.worth), note_color = n > 0 and settings.accent or nil })
        if ui.is_item_hovered() then O.item_tooltip(it.category, it.id, it.count) end
        local step = O.focused() and ui.category_step() or 0
        if not no and (clicked or step > 0) then add(it, 1) end
        if ui.is_item_clicked(1) or step < 0 then add(it, -1) end
        return false
      end, "Kite carries nothing.")
      for _, it in ipairs(tr.items) do
        local n = give[O.key(it)]
        if n and not (offer and O.same(it, offer)) then
          list[#list + 1] = { it, n }
          words[#words + 1] = n .. " " .. name(it)
          got = got + (it.worth or 0) * n
        end
      end
      enough = offer and got >= (offer.worth or 0) or false
    end
    -- What it comes to, under the lists.
    ui.set_cursor_pos(x, y + 22 * s + lh + 8 * s)
    if not offer then
      ui.text_colored(O.C.dim, "Pick what " .. tr.partner.name .. " offers.")
    else
      if not tr.fixed then
        ui.progress(math.min(1, got / math.max(1, offer.worth or 0)), w, 18 * s, O.short(got) .. " / " .. O.short(offer.worth or 0) .. (enough and "   enough" or ""),
          enough and O.C.good or settings.accent, O.C.bg_dark)
      end
      ui.text_colored(O.C.dim, O.fit(#words > 0 and (table.concat(words, ", ") .. "  for  " .. offer.count .. " " .. name(offer)) or "Click Kite's items to put them in.", w, 14))
    end
    local ready = offer and enough and #list > 0
    O.menu_footer("trade", ready and { "Trade", function()
      O.ask("Trade " .. table.concat(words, ", ") .. " for " .. name(offer) .. "?", "Trade", function()
        if O.act("Trade", "trade", offer, list) then give, want = {}, nil end
      end)
    end, nil, true } or nil)
  end
  O.sheet_end()
end

local function present_window()
  if O.sheet("Present", 720, 460) then
    local s = O.s
    ui.text_colored(O.C.dim, "A present for a party member")
    local x, y = ui.cursor_pos()
    local w, h = O.room()
    local lw = 380 * s
    local it, by_keys = O.stock("present", present, game.items, lw, h, { note = function(e)
      if O.locked(e) then return "locked", O.C.gold, true end
      return "x" .. e.count
    end })
    ui.set_cursor_pos(x + lw + 14 * s, y)
    O.deal("present", present, it, w - lw - 14 * s, h, { verb = "Give", max = it and it.count or 1, why = it and O.locked(it) and "Locked: it stays" or nil,
      act = function(e, n) O.ask("Give " .. n .. " " .. e.name .. "?", "Give", function() O.act("Present", "present", e, n) end) end }, by_keys)
    O.menu_footer("trade")
  end
  O.sheet_end()
end

on("frame", function()
  local tr, m = game.trade, menu.current()
  if not tr then want, give = nil, {} end
  if not settings.trade_window or not O.menu_ok("trade") then return end
  if m.page == "present" then present_window(); O.menu_window("trade")
  elseif tr and tr.stage == "choose" then trade_window(tr); O.menu_window("trade") end
end)
