-- Loot rolls (request 62). Each open Need/Greed roll from game.loot: the
-- item's icon and name (hover for its tooltip), the seconds left, Need, Greed
-- and Pass, and each player's choice as it comes in; once it's decided, the
-- rolls and who won. The game's own window is hidden while this shows
-- (hud.hide("loot_roll")).
-- An automatic choice (always Need, Greed or Pass) is the runtime's to make,
-- as a choice needs the player's click: game.loot_auto (request 66).

local E = SUI.edit

local CHOICE = { need = "Need", greed = "Greed", pass = "Pass" }
local CHOICE_COLOR = { need = 0xff60d080, greed = 0xffe0c050, pass = 0xff909090 }

local SAMPLE = { { roll = 1, category = 10, id = 0, name = "Health Drink", seconds_left = 18,
  players = { { name = "You", you = true }, { name = "Crest", choice = "greed" } } } }

local function roll_row(r, layout)
  local g = settings.global
  local s = SUI.sx
  ui.push_id("roll" .. tostring(r.roll))
  local isz = 32 * s
  local u0, v0, u1, v1 = SUI.item_icon_uv(r.category, r.id, r.name)
  if u0 then ui.image(SUI.ITEM_ATLAS, isz, isz, nil, u0, v0, u1, v1) else ui.dummy(isz, isz) end
  if ui.is_item_hovered() then SUI.item_tooltip(r) end
  ui.same_line()
  ui.begin_group()
  ui.text(tostring(r.name or "?"))
  if ui.is_item_hovered() then SUI.item_tooltip(r) end
  if r.decided then
    if r.winner_name then
      ui.text_colored(SUI.c(r.won and 0xff60d080 or g.subtext_color),
        (r.won and "You won it" or (tostring(r.winner_name) .. " won it")) .. (r.result and (" (" .. tostring(r.result) .. ")") or ""))
    else
      ui.text_disabled("Everyone passed")
    end
  else
    ui.text_disabled(("%d s left"):format(math.max(0, math.floor(r.seconds_left or 0))))
  end
  ui.end_group()
  -- The choices, until one's made.
  if not r.decided and not r.chosen and not layout then
    for i, k in ipairs({ "need", "greed", "pass" }) do
      if i > 1 then ui.same_line() end
      ui.push_style_color("button", SUI.c((CHOICE_COLOR[k] & 0xffffff) | 0x80000000))
      if ui.button(CHOICE[k] .. "##" .. k, 80 * s, 0) and game.loot_choose then game.loot_choose(r.roll, k) end
      ui.pop_style_color(1)
    end
  elseif r.chosen and not r.decided then
    ui.text_disabled("You chose " .. (CHOICE[r.choice] or tostring(r.choice)))
  end
  -- Who rolls: each one's choice, then their roll once it's decided.
  for _, p in ipairs(r.players or {}) do
    local what = p.choice and (CHOICE[p.choice] or tostring(p.choice)) or "..."
    if r.decided and p.roll then what = what .. "  " .. tostring(p.roll) end
    ui.text_colored(SUI.c(p.winner and g.target_color or g.text_color), (p.you and "You" or tostring(p.name)) .. ":")
    ui.same_line()
    ui.text_colored(SUI.c(CHOICE_COLOR[p.choice] or g.subtext_color), what)
  end
  ui.pop_id()
end

-- The pad: while a roll is open, R3 gives this window the D-pad, OK and
-- Cancel (input.navigate) until the rolls are done or Cancel; nothing is
-- taken before R3, as with the game's own loot window.
local pad_nav = false
on("hotkey", function(id)
  if id == "loot_nav" then
    pad_nav = not pad_nav
    if pad_nav then SUI.focus_hud.loot = true end
  end
end)
on("frame", function()
  local open = type(game.loot) == "table" and #game.loot > 0 and settings.loot.enabled and settings.global.enabled
  if not open then pad_nav = false; return end
  if input.bind_pad then pcall(input.bind_pad, "loot_nav", "r3") end
  if pad_nav and SUI.nav_panel then SUI.nav_panel("loot", function() pad_nav = false end) end
end)

function SUI.loot_window()
  local layout = ui.layout_mode()
  local list = game.loot
  if (type(list) ~= "table" or #list == 0) and not layout then return end
  if layout and (type(list) ~= "table" or #list == 0) then list = SAMPLE end
  SUI.window("loot", true, function()
    for i, r in ipairs(list) do
      if i > 1 then ui.separator() end
      roll_row(r, layout)
    end
    ui.dummy(settings.loot.width * SUI.sx, 1)
    if input.bind_pad and not layout then
      SUI.glyph_text(pad_nav and "{circle} Back to the game" or "{r3} Choose with the controller", settings.global.subtext_color)
    end
  end)
end

local AUTO = { nil, "need", "greed", "pass" }
local AUTO_NAME = { "Choose each time", "Always Need", "Always Greed", "Always Pass" }
local auto_sent = false   -- (what the runtime was last told; false: nothing yet)

-- The runtime's automatic choice, kept in step with the setting.
local function auto_works() return type(game.loot_auto) == "function" end
on("frame", function()
  if not auto_works() then return end
  local want = settings.global.enabled and AUTO[settings.loot.auto or 1] or nil
  -- (checked against the runtime's own setting too, in case something
  -- cleared it: an area change, a reload)
  -- (only when it's gone: the runtime may give it as a number, 1-3)
  local pc, now_set = pcall(game.loot_auto)
  if pc and want ~= nil and now_set == nil then auto_sent = false end
  if auto_sent == false or want ~= auto_sent then
    local ok = pcall(game.loot_auto, want)
    auto_sent = ok and want or false
  end
end)

on("frame", function()
  if not SUI.has_part("loot_roll") then return end
  if settings.global.enabled and settings.loot.enabled then hud.hide("loot_roll") else hud.show("loot_roll") end
end)

function SUI.loot_page(f)
  E.chk(f, "enabled", "Show loot rolls")
  E.cmb(f, "auto", "Loot choice", AUTO_NAME)
  if (f.auto or 1) > 1 and not auto_works() then
    ui.text_disabled("Needs a newer runtime: choose with the buttons for now.")
  end
  E.chk(f, "background", "Background")
  E.sldi(f, "width", "Width", 200, 600)
end
