-- Obsidian's settings (the Mods window's Settings button: on "settings"), its menu in the
-- overlay's menu bar (on "menu_bar": menu_item, begin_menu), its hotkeys (input.bind, on
-- "hotkey"; changed here: Change waits for the next key, input.capture_key, and puts the hotkey on
-- it, input.set_hotkey; or in the Mods window), and what it says when it loads.
-- "What the game shows" also drives the game's open menu from here: its choices
-- (menu.options), choosing one (menu.choose) and going back (menu.back).
-- API: checkbox, slider, slider_int, drag, combo, color_edit, collapsing_header, tree_node,
-- radio_button, tables, ui.fonts, ui.image (the logo), ui.clear_layout, ui.set_layout_mode,
-- hud.parts/hidden/effect_hidden, input.actions/buttons/button/allowed, ui.game_image, input.bind/hotkey/set_hotkey/capture_key, menu.list/options/choose/
-- back, game.dialog/paused/seq, ui.display_size, ui.push_item_width, ui.rgba,
-- ui.set_window_font_scale.

local PARTS = {
  { "player", "Kite's frame" }, { "target", "The target's frame" }, { "party", "The party's frames" },
  { "enemies", "The enemies list" }, { "minimap", "The minimap" }, { "hotbar", "The action bar" },
  { "databar", "The data bar" }, { "combat_text", "Floating combat text" }, { "nameplates", "Nameplates" },
  { "meter", "The damage meter" }, { "toasts", "Messages" }, { "zone_text", "Place names" },
  { "chat", "The chat (online)" }, { "replace_personal", "Character window (Personal menu)" },
  { "merchant", "The merchant's window in shops" }, { "replace_gate", "The Chaos Gate's menu (replaced)" },
  { "gate", "The gate panel (when not replaced)" }, { "replace_options", "The game's Options (replaced)" },
  { "dialog", "The message window (replaced)" }, { "dialog_scenes", "The message window in event scenes" },
  { "storage", "The storage window at the keeper" }, { "save_window", "The save window at a save point" },
  { "box_window", "A full bag at a box" }, { "bubbles", "Speech bubbles (replaced)" },
  { "trade_window", "Trades and presents" }, { "orders", "The party's orders (chat menu)" },
  { "tutorial", "The tutorial's steps" }, { "model_portraits", "Portraits from the 3D models (Vulkan)" }, { "status_effects", "Buff and condition effects on characters" }, { "replace_tutorial", "The tutorial's menus (replaced)" }, { "grunty", "Feeding the Grunty" }, { "spring", "The Springs of Myst" }, { "questions", "Questions: invitations, trades, a server's characters, Reset" }, { "loot", "Loot rolls (online)" }, { "status_glow", "The tint conditions give characters" },
  { "register", "New game registration (replaced)" }, { "replace_menus", "Every other game menu (replaced)" }, { "combat_ids", "Ids in the combat log" }, { "quest_tracker", "The quest tracker" }, { "trader_offers", "What each trader offers, in the town's list" },
}

-- The windows whose places the player may have moved, by title (for "put it back").
local WINDOWS = {
  "Obsidian: player", "Obsidian: target", "Obsidian: party", "Obsidian: enemies", "Obsidian: map",
  "Obsidian: action bar", "Obsidian: controller bar", "Obsidian: skill bar", "Obsidian: data bar", "Obsidian: meter", "Obsidian: chat", "Obsidian: quests", "Obsidian: dialog##box",
}
local MENUS = { "Character", "Merchant", "Storage", "Save", "Bag full", "Chaos Gate", "Options", "Trade", "Present", "Grunty",
  "Springs of Myst", "Quests", "Town traders" }

-- Hotkeys for the windows (taken only where the game, the overlay and other mods leave the key).
local HOTKEYS = { { "character", "Obsidian: Character", "P" }, { "bags", "Obsidian: Bags", "B" }, { "log", "Obsidian: Combat log", "U" }, { "quests", "Obsidian: Quest log", "O" }, { "traders", "Obsidian: Town traders", "N" } }
for _, h in ipairs(HOTKEYS) do
  local key, why = input.bind(h[1], h[2], h[3])
  if not key then log(h[2] .. ": no hotkey (" .. why .. ")") end
end
on("hotkey", function(id) if O.open[id] ~= nil then O.show(id) end end)
local capturing = nil -- the hotkey whose new key is awaited (input.capture_key)

local function check(key, label)
  local c, v = ui.checkbox(label, settings[key])
  if c then settings[key] = v end
end

-- (Kept in O as well as given to on(), so another file could draw them elsewhere too.)
function O.settings_ui()
  local s = ui.scale()
  O.s = s
  O.push_theme()
  O.font(14)
  -- The banner: the logo (an ImGui image item) and the name in the theme's font.
  local lw, lh = ui.image_size("icons/ui_logo.png") -- (its own proportions, 40 high)
  ui.image("icons/ui_logo.png", 40 * s * (lw > 0 and lw / math.max(1, lh) or 1), 40 * s)
  ui.same_line()
  ui.begin_group()
  ui.push_font(settings.font, 22 * s)
  ui.text_colored(settings.accent, "Obsidian")
  ui.pop_font()
  ui.text_disabled("A whole HUD, and a tour of the UI mod API")
  ui.end_group()
  ui.separator()

  if ui.collapsing_header("Look", true) then
    local _
    _, settings.scale = ui.slider("Size", settings.scale, 0.6, 2.0, "%.2f")
    local fonts = ui.fonts()
    local idx = 1
    for i, f in ipairs(fonts) do if f == settings.font then idx = i end end
    local c, v = ui.combo("Font", idx, fonts)
    if c then settings.font = fonts[v] end
    c, v = ui.color_edit("Accent", settings.accent, true)
    if c then settings.accent = v end
    ui.same_line()
    if ui.small_button("Gold") then settings.accent = 0xffc8a050 end
    ui.same_line()
    if ui.small_button("Data") then settings.accent = 0xff38d8e8 end
    _, settings.health_style = ui.combo("Health bars", settings.health_style, { "Dark (the class's colour where health is lost)", "The class's colour", "Green to red" })
    ui.text("Numbers on bars:")
    for i, label in ipairs({ "63 / 80", "79%", "63" }) do
      ui.same_line()
      if ui.radio_button(label, settings.numbers == i) then settings.numbers = i end
    end
  end

  if ui.collapsing_header("Parts") then
    if ui.begin_table("parts", 2, { sizing_fixed = true }) then
      for i, p in ipairs(PARTS) do
        if i % 2 == 1 then ui.table_next_row() end
        ui.table_next_column()
        check(p[1], p[2])
      end
      ui.end_table()
    end
    -- One kind at a time (hud.effect_kinds, hud.hide_effect: 10_units.lua), with the effects on.
    if settings.status_effects and ui.tree_node("Effects on characters, kind by kind") then
      ui.text_disabled("The game draws one at a time: a kind turned off gives way to the next one on.")
      check("effects_enemies_only", "Only on enemies (none on the party)")
      if ui.begin_table("effects", 3, { sizing_fixed = true }) then
        ui.table_setup_column("Kind")
        ui.table_setup_column("Everyone")
        ui.table_setup_column("Party")
        ui.table_headers_row()
        for _, kind in ipairs(hud.effect_kinds()) do
          ui.table_next_row()
          ui.table_next_column()
          -- hud.effect_hidden: hidden by any mod (another one's too), on everyone or on the party.
          ui.text_colored(hud.effect_hidden(kind) and O.C.dim or O.C.text, kind)
          if hud.effect_hidden(kind) and not O.effect_hidden(kind) then ui.tooltip("Another mod hides it") end
          ui.table_next_column()
          local c, v = ui.checkbox("##fx" .. kind, not O.effect_hidden(kind))
          if c then O.set_effect_hidden(kind, not v) end
          ui.table_next_column()
          c, v = ui.checkbox("##fxp" .. kind, not O.effect_hidden(kind .. "@party") and not hud.effect_hidden(kind, true))
          if c then O.set_effect_hidden(kind .. "@party", not v) end
        end
        ui.end_table()
      end
      ui.tree_pop()
    end
  end

  if ui.collapsing_header("Minimap") then
    local _
    ui.push_item_width(200 * s)
    _, settings.map_zoom = ui.drag("Zoom (or the mouse wheel over the map)", settings.map_zoom, 0.02, 1, 4, "%.2fx")
    _, settings.map_size = ui.slider_int("Size", settings.map_size, 120, 360, "%d px")
    ui.pop_item_width()
  end

  if ui.collapsing_header("Combat") then
    local _
    _, settings.text_size = ui.slider_int("Number size", settings.text_size, 10, 40)
    _, settings.text_crits = ui.slider("Critical hits' size", settings.text_crits, 1, 3, "%.1fx")
    _, settings.meter_mode = ui.combo("Meter shows", settings.meter_mode, { "Damage done", "Healing", "Damage taken" })
    _, settings.meter_rows = ui.slider_int("Meter rows", settings.meter_rows, 1, 10)
    _, settings.toast_seconds = ui.slider("Messages stay", settings.toast_seconds, 1, 10, "%.0f s")
    _, settings.loot_auto = ui.combo("Loot rolls", settings.loot_auto or 1, O.LOOT_AUTO or { "Ask", "Always Need", "Always Greed", "Always Pass" })
  end

  if O.pad_can and ui.collapsing_header("Controller") then
    local _
    ui.push_item_width(220 * s)
    _, settings.pad_bar = ui.combo("Controller bar", settings.pad_bar, { "While a controller plays", "Always", "Off: L1, R1, L2 and R2 are the game's" })
    if settings.pad_bar < 3 then
      if O.pad_hold_can then
        _, settings.pad_hold = ui.combo("Hold for shortcuts", settings.pad_hold, { "L2 and R2", "L1 and R1", "L1, R1, L2 and R2" })
      end
      local h = O.pad_hold()
      check("pad_more", h.four and "Show the sets of L1 and R1" or "Show the sets for both buttons held")
      check("pad_names", "Name the slots while a set is held")
      check("pad_double", "Four more sets: tap a button, then hold it")
      if settings.pad_double then
        _, settings.pad_double_ms = ui.slider_int("Time for the tap", settings.pad_double_ms, 50, 500, "%d ms")
        settings.pad_double_ms = math.max(50, math.min(500, settings.pad_double_ms))
      end
      if h.l == "l2" then -- (else the triggers are the game's)
        _, settings.pad_view = ui.combo("First person view", settings.pad_view, { "Where the game has it", "A click of the right stick" })
        if settings.pad_view == 2 and not O.pad_view_free() then
          ui.text_disabled("(Only while that click is free, and the view is on a trigger.)")
        end
      end
      _, settings.pad_glyphs = ui.combo("Button pictures", settings.pad_glyphs, O.PAD_FAMILIES)
      -- What they do besides the slots.
      ui.dummy(1, 2 * s)
      for _, h in ipairs({ { h.character, "Character" }, { h.enemy, "Next enemy" }, { h.ally, "Next ally" }, { h.attack, "Auto-attack" } }) do
        local x, y = ui.cursor_screen_pos()
        O.pad_glyphs(ui.draw_list(), x, y, 16 * s, h[1])
        ui.dummy(90 * s, 17 * s)
        ui.same_line()
        ui.text(h[2])
      end
    end
    ui.pop_item_width()
  end

  if ui.collapsing_header("Hotkeys") then
    for _, h in ipairs(HOTKEYS) do
      ui.push_id(h[1])
      ui.text(h[2]:gsub("^Obsidian: ", ""))
      ui.same_line(140 * s)
      local key = input.hotkey(h[1])
      if capturing == h[1] then
        -- Waiting for the key (input.capture_key: nil until it comes; "" none; false Esc).
        ui.text_colored(O.C.gold, "Press a key (Esc: cancel, Backspace: none)")
        local k = input.capture_key()
        if k ~= nil then
          capturing = nil
          if k ~= false then -- (the key press is the player's action: set it now)
            local ok, why = input.set_hotkey(h[1], k)
            if ok then O.toast("Hotkey: " .. (k ~= "" and k or "none"), O.C.good) else O.toast("Hotkey: " .. why, O.C.bad) end
          end
        end
      else
        ui.text_colored(key ~= "" and settings.accent or O.C.dim, key ~= "" and key or "none")
        ui.same_line(260 * s)
        if ui.small_button("Change") then
          local _, why = input.capture_key()
          if why then O.toast("Hotkey: " .. why, O.C.bad) else capturing = h[1] end
        end
        ui.same_line()
        if ui.small_button("Clear") then
          local ok, why = input.set_hotkey(h[1], "")
          if not ok then O.toast("Hotkey: " .. why, O.C.bad) end
        end
        ui.same_line()
        if ui.small_button("Default") then
          local ok, why = input.set_hotkey(h[1])
          if not ok then O.toast("Hotkey: " .. why, O.C.bad) end
        end
      end
      ui.pop_id()
    end
  end

  if ui.collapsing_header("Windows") then
    if ui.button(ui.layout_mode() and "Done moving" or "Move windows") then ui.set_layout_mode(not ui.layout_mode()) end
    ui.text_disabled("Put a window back where Obsidian places it:")
    for _, w in ipairs(WINDOWS) do
      local short = w:gsub("^Obsidian: ", ""):gsub("##.*", "")
      if ui.small_button(short) then ui.clear_layout(w) end
      ui.same_line()
    end
    if ui.small_button("menus") then
      for _, w in ipairs(MENUS) do ui.clear_layout(w .. "##menu") end
    end
  end

  if ui.collapsing_header("What the game shows") then
    -- The game's HUD parts and whether a mod hides them; the game's actions and their keys.
    if ui.tree_node("HUD parts") then
      for _, part in ipairs(hud.parts()) do
        ui.text_colored(hud.hidden(part) and O.C.dim or O.C.text, part .. (hud.hidden(part) and "  (hidden)" or ""))
      end
      ui.tree_pop()
    end
    if ui.tree_node("Keys") then
      local dev, pad = input.last_device()
      ui.text_disabled("Playing with: " .. (dev or "-") .. (pad and (" (" .. pad .. " pad)") or ""))
      if ui.begin_table("keys", 3, { row_bg = true, sizing_fixed = true }) then
        for _, a in ipairs(input.actions()) do
          ui.table_next_row()
          ui.table_next_column()
          ui.text(a)
          ui.table_next_column()
          ui.text_colored(settings.accent, input.button(a) or "-")
          ui.table_next_column()
          local b = input.bindings(a) -- (the keys and mouse buttons the controls put on that button)
          local on = {}
          for _, k in ipairs(b and b.keys or {}) do on[#on + 1] = k end
          for _, m in ipairs(b and b.mouse or {}) do on[#on + 1] = "Mouse " .. m end
          ui.text_disabled(#on > 0 and table.concat(on, ", ") or "-")
        end
        ui.end_table()
      end
      -- The pad's own buttons (input.buttons): where the controls put each one.
      ui.text_disabled("Pad buttons:")
      local pads = {}
      for _, name in ipairs(input.buttons()) do
        local b = input.bindings(name)
        pads[#pads + 1] = name .. " " .. ((b and b.keys and b.keys[1]) or "-")
      end
      ui.text_wrapped(table.concat(pads, ",  "))
      ui.tree_pop()
    end
    if ui.tree_node("Menus") then
      local m = menu.current()
      ui.text("Open now: " .. (m and (m.id .. " / " .. m.page) or "none"))
      -- The open menu's choices, as the game shows them: click one to choose it, as its OK would.
      local o = menu.options()
      if o then
        if o.pages then -- (a tabbed list: its tabs, menu.page)
          for i, tab in ipairs(o.tabs) do
            if i > 1 then ui.same_line() end
            if ui.small_button((i == o.page and "[" .. tab .. "]" or tab) .. "##t" .. i) then menu.page(i) end
          end
        end
        ui.text_colored(settings.accent, o.title ~= "" and o.title or "(untitled)")
        for i, it in ipairs(o.items) do
          ui.push_id(i)
          if not it.enabled then ui.push_style_color("text", O.C.dim) end
          if ui.selectable((i == o.selected and "> " or "  ") .. it.label) then
            local ok, why = menu.choose(i)
            if not ok then O.toast("Choose: " .. why, O.C.bad) end
          end
          if not it.enabled then ui.pop_style_color() end
          ui.pop_id()
        end
        if ui.small_button("Back") then menu.back() end
      elseif m then
        ui.text_disabled("(not a list of choices)")
      end
      ui.text_wrapped(table.concat(menu.list(), ", "))
      ui.tree_pop()
    end
    if ui.tree_node("Now") then
      ui.set_window_font_scale(0.92) -- (the details a little smaller)
      local w, h = ui.display_size()
      local d = game.dialog
      ui.text(string.format("Window %d x %d, snapshot %d", w, h, game.seq or 0))
      ui.text("Mode: " .. tostring(game.mode) .. (game.paused and "  (paused)" or "") .. (game.cutscene and "  (a scene)" or "") .. (game.hud_hidden and "  (the game's HUD off)" or ""))
      ui.text("Message window: " .. (d and (d.kind .. string.format(" at %.2f, %.2f", d.x, d.y)) or "none"))
      ui.text("A click may press buttons now: " .. tostring(input.allowed()))
      ui.text_colored(game.personal_ready and ui.rgba(90, 216, 112) or ui.rgba(140, 146, 154), "Personal actions without the menu: " .. tostring(game.personal_ready))
      local p = game.player and game.player.portrait
      if p then
        local tw, th = ui.game_image_size(p.file, p.texture)
        ui.text(string.format("Kite's portrait: %s %s, %d x %d%s", p.file, p.texture, tw, th, p.rendered and " (his model's head)" or ""))
        -- The same picture as an ImGui item (ui.game_image; the frames use a draw list's :game_image).
        ui.game_image(p.file, p.texture, 48, 48, nil, p.u0, p.v0, p.u1, p.v1)
      end
      ui.set_window_font_scale(1)
      ui.tree_pop()
    end
  end
  ui.pop_font()
  O.pop_theme()
  O.s = 1
end

on("settings", O.settings_ui)

function O.menu_bar_ui()
  local function toggle(label, t, key)
    local hk = t == O.open and input.hotkey(key) or ""
    local c, v = ui.menu_item(label, hk ~= "" and hk or nil, t[key])
    if c then if t == O.open then O.show(key) else t[key] = v end end
  end
  toggle("Character", O.open, "character")
  toggle("Bags", O.open, "bags")
  toggle("Combat log", O.open, "log")
  ui.separator()
  if ui.begin_menu("Show") then
    for _, p in ipairs(PARTS) do toggle(p[2], settings, p[1]) end
    ui.end_menu()
  end
  if ui.begin_menu("Size") then
    for _, v in ipairs({ 0.8, 1.0, 1.2, 1.5 }) do
      if ui.menu_item(string.format("%.0f%%", v * 100), nil, math.abs(settings.scale - v) < 0.01) then settings.scale = v end
    end
    ui.end_menu()
  end
  if ui.menu_item("Move windows", "Ctrl+F6", ui.layout_mode()) then ui.set_layout_mode(not ui.layout_mode()) end
end

on("menu_bar", O.menu_bar_ui)

on("load", function()
  -- A font the player chose may have gone (a mod update): fall back to the first.
  local fonts = ui.fonts()
  local ok = false
  for _, f in ipairs(fonts) do if f == settings.font then ok = true end end
  if not ok then settings.font = fonts[1] end
  local n = 0
  for _ in pairs(Atlas) do n = n + 1 end
  log(string.format("Obsidian: %d fonts, %d icons, %d game menus known%s", #fonts, n, #menu.list(), chat and ", online" or ""))
end)
