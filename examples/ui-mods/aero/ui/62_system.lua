local I = A.interactions

function I.save()
  local files = game.saves
  return I.panel("Save", 480, files and 422 or 208, function()
    if not files then
      I.line("Choose a memory card")
      I.list("cards", game.save_cards, 2, function(card, _, width)
        local note = card.present and card.free_kb .. " KB free" or "No card"
        if I.row(width, card.label, note, card.selected, not card.present) then A.act("save_card", card) end
      end)
      return
    end
    I.line("Choose a file", "Level    /    Play time")
    I.list("files", files, 8, function(file, _, width)
      local label = string.format("%02d    %s", file.slot, file.used and file.label or "Empty")
      local detail
      if file.used then
        local time = file.playtime
        detail = string.format("Lv %d    %d:%02d", file.level, time // 3600, time // 60 % 60)
        if file.parody then detail = "Parody    " .. detail
        elseif file.volume > 0 then detail = "Clear    " .. detail end
      end
      if I.row(width, label, detail, false, false, nil, file.used and A.C.text or A.C.dim) then
        local prompt = (file.used and "Overwrite file " or "Save to file ") .. file.slot .. "?"
        I.ask(prompt, file.used and file.label .. "    " .. detail .. "\nThe existing save will be replaced." or "This file is empty.", "save", file)
      end
    end)
  end)
end

local function setting(o)
  local s = A.s
  ui.push_id(o.id)
  local x, y = ui.cursor_screen_pos()
  A.text(ui.draw_list(), x, y + 5 * s, A.C.text, o.label, 14, nil, true)
  ui.dummy(184 * s, 28 * s)
  ui.same_line(202 * s)
  if o.kind == "range" then
    if A.button("##less", "-", 35 * s, 28 * s) and o.value > o.min then A.act("option", o.id, o.value - 1) end
    ui.same_line()
    ui.progress((o.value - o.min) / (o.max - o.min), 180 * s, 26 * s, tostring(o.value), A.C.cyan)
    ui.same_line()
    if A.button("##more", "+", 35 * s, 28 * s) and o.value < o.max then A.act("option", o.id, o.value + 1) end
  else
    local choices = o.choices or { "On", "Off" }
    for index, text in ipairs(choices) do
      if index > 1 then ui.same_line(0, 4 * s) end
      local active = o.value == index
      local value = index - 1
      if o.kind == "toggle" then
        value = index == 1
        active = o.value == value
      end
      local enabled = menu.can("option", o.id, value)
      local style = { selected = active, disabled = not enabled }
      if A.button("##choice" .. index, text, (270 / #choices - 4) * s, 28 * s, style) and not active then
        A.act("option", o.id, value)
      end
    end
  end
  ui.pop_id()
end

function I.options(options)
  local pages = options and options.items
  local aura = pages and #pages == 9
  return I.panel("Options", 508, 503, function()
    for _, option in ipairs(game.options) do setting(option) end
    if pages and #pages >= 8 then
      ui.separator()
      local function page(index)
        local item = pages[index]
        if A.button("##page" .. index, item.label, 228 * A.s, 28 * A.s, { disabled = not item.enabled }) then
          I.step(menu.choose(index))
        end
        if options.selected == index and not I.state.ready then ui.default_focus(true) end
      end
      page(5)
      ui.same_line()
      page(#pages)
      if aura then page(6) end
      I.state.ready = true
    end
  end)
end
