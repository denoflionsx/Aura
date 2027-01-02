-- Core. Namespace, defaults, colour and drawing helpers.
-- Files run in name order, so everything here is ready for the files after it.

SUI = { alpha = 1 }

SUI.PARTS = { "party_panels", "conditions", "target", "minimap", "damage_numbers", "enemy_bars" }
SUI.PART_NAMES = {
  party_panels = "Party panels (faces, HP, SP)", conditions = "Condition icons",
  target = "Target panel", minimap = "Minimap", damage_numbers = "Damage numbers",
  enemy_bars = "HP bars over enemies",
}
SUI.JOBS = { "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster" }
SUI.TEXT_FORMATS = { "63 / 80", "79%", "63", "63 / 80 (79%)", "None" }
SUI.BAR_STYLES = { "Flat", "Gradient", "Glossy" }
SUI.HP_MODES = { "Fixed colour", "By health left", "By class (party)" }
-- Aether's own actions for action-bar buttons, beside the game's (SUI.ACTIONS).
SUI.MOD_ACTIONS = {
  { id = "toggle_chat", name = "Show / hide the chat window" },
  { id = "chat_menu", name = "Open the Chat Commands menu" },
  { id = "toggle_log", name = "Show / hide the combat log" },
  { id = "toggle_dps", name = "Show / hide the DPS meter" },
  { id = "toggle_skills", name = "Show / hide the Skills window (hotbar building)" },
  { id = "toggle_items", name = "Show / hide the Inventory" },
  { id = "personal", name = "Open the Personal menu (own window)" },
  { id = "players", name = "Show / hide the Players window (online)" },
  { id = "quests", name = "Show / hide the quest log" },
  { id = "config", name = "Open the configuration" },
  { id = "next_enemy", name = "Target the next enemy" },
  { id = "next_ally", name = "Target the next party member" },
  { id = "auto_attack", name = "Auto-attack on / off" },
  { id = "restart", name = "Restart the game (asks first)" },
  { id = "quit", name = "Quit the game (asks first)" },
}
function SUI.mod_action(id)
  for _, a in ipairs(SUI.MOD_ACTIONS) do if a.id == id then return a end end
end

SUI.ACTIONS = {
  "personal", "chat", "map", "option", "action", "ok", "cancel",
  "cam_in", "cam_out", "cam_reset", "cam_mode",
  "cross", "circle", "square", "triangle", "l1", "r1", "l2", "r2", "l3", "r3",
  "start", "select", "up", "down", "left", "right",
}

SUI.COND_ORDER = {
  "poison", "paralysis", "sleep", "confusion", "charm", "curse", "speed",
  "regen_hp", "regen_sp", "drain_hp", "drain_sp", "invincible",
  "critical", "dying", "hold", "dead",
}
SUI.COND = {
  poison = { "PSN", 0xff5aa832 }, paralysis = { "PAR", 0xffd2c020 },
  sleep = { "SLP", 0xff6c6cd0 }, confusion = { "CNF", 0xffc86ad0 },
  charm = { "CHM", 0xffe060a0 }, curse = { "CRS", 0xff8a40a8 },
  speed = { "SPD", 0xff40c0d0 }, regen_hp = { "RHP", 0xff40d080 },
  regen_sp = { "RSP", 0xff4090e0 }, drain_hp = { "DHP", 0xffc04040 },
  drain_sp = { "DSP", 0xff4050a8 }, invincible = { "INV", 0xffe8e8e8 },
  critical = { "CRT", 0xffff8020 }, dying = { "DYG", 0xffff3030 },
  hold = { "HLD", 0xffa0a0a0 }, dead = { "DED", 0xff606060 },
}
-- Each condition's full name, for settings and tooltips.
SUI.COND_NAME = {
  poison = "Poison",
  paralysis = "Paralysis",
  sleep = "Sleep",
  confusion = "Confusion",
  charm = "Charm",
  curse = "Curse",
  speed = "Speed",
  regen_hp = "HP Regen",
  regen_sp = "SP Regen",
  drain_hp = "HP Drain",
  drain_sp = "SP Drain",
  invincible = "Invincible",
  critical = "Critical",
  dying = "Dying",
  hold = "Hold",
  dead = "Dead",
}
-- A condition's or effect's name as a proper noun: its full name if it has
-- one ("regen_hp": "HP Regen"), else each word capitalised.
function SUI.proper_name(k)
  k = tostring(k)
  if SUI.COND_NAME[k] then return SUI.COND_NAME[k] end
  return (k:gsub("_", " "):gsub("(%a)(%w*)", function(a, b) return a:upper() .. b end))
end
-- States, not timers: no countdown under them.
SUI.STATES = { drain_hp = true, drain_sp = true, invincible = true, critical = true, dying = true, hold = true, dead = true }

local function cond_show_defaults()
  local t = {}
  for _, n in ipairs(SUI.COND_ORDER) do t[n] = true end
  return t
end

SUI.DEFAULTS = {
  global = {
    enabled = true, scale = 1.0, font_scale = 1.0,
    bar_style = 2, rounding = 2, border = true, text_shadow = true,
    padding = 6, spacing = 3,
    fade_ooc = false, ooc_alpha = 0.45, portrait_tints = true,
    hide_cutscenes = true, hide_in_menus = false,
    dialogs = 2, dialog_alpha = 0.2,   -- with a game menu or dialog up: 1 stay on top, 2 fade, 3 hide
    bg_color = 0xb0101418, border_color = 0xff000000, bar_bg = 0xc0202428,
    text_color = 0xffffffff, subtext_color = 0xffb0b8c0, target_color = 0xffffd040,
  },
  hide = { party_panels = true, conditions = true, target = true, minimap = false, damage_numbers = false, enemy_bars = false },
  colors = {
    hp_mode = 2, hp = 0xff40c060, hp_mid = 0xffd8b030, hp_low = 0xffd04030,
    sp = 0xff3a80d8, enemy_fixed = true, enemy_hp = 0xffc83232,
    class = { 0xffd04848, 0xffe0a030, 0xff6080e0, 0xff8a6040, 0xff40b070, 0xffa060e0 },
  },
  player = {
    enabled = true, scale = 1.0, background = true, width = 260, hp_h = 18, sp_h = 10,
    show_name = true, show_level = true, show_class = true, show_sp = true,
    show_conditions = true, portrait = true, hp_text = 1, sp_text = 1,
  },
  target = {
    enabled = true, scale = 1.0, background = true, width = 260, hp_h = 18, sp_h = 10,
    show_name = true, show_level = true, show_distance = true, show_sp = false,
    show_conditions = true, portrait = true, hp_text = 4, sp_text = 1,
  },
  party = {
    enabled = true, scale = 1.0, background = true, width = 200, hp_h = 14, sp_h = 6,
    include_player = false, show_level = true, show_sp = true, show_conditions = true,
    class_names = true, portrait = true, hp_text = 1, sp_text = 5, gap = 6,
  },
  enemies = {
    enabled = true, scale = 1.0, background = true, width = 200, hp_h = 10,
    max = 8, battle_only = true, show_dead = false, show_level = true,
    show_distance = true, show_conditions = false, hp_text = 2,
  },
  conditions = { timers = true, rate = 60, tag_w = 30, tag_h = 14, show = cond_show_defaults() },
  targeting = {
    click_target = true, mouseover = true, highlight = true,
    hover_color = 0xa0ffffff, right_click_slot = 0,
    on_player = true, on_party = true, on_target = true, on_enemies = true,
  },
  hotbar = {
    enabled = true, scale = 1.0, background = true, slot = 40, columns = 10,
    show_names = false, show_counts = true, show_cost = true, show_binding = true,
    dim_unusable = true, clickable = true, tooltips = true,
  },
  crossbar = {  -- the hotbar for a controller (26_crossbar.lua): off until chosen (first setup, or its page)
    enabled = false, scale = 1.0, background = true, slot = 25, show = 1,   -- 1 with a controller, 2 always
    names = true, previews = true, buttons = true, show_counts = true, show_cost = false, tooltips = true,
    double = true, double_ms = 200,
    hold = 1,   -- what picks a set: 1 L2 and R2, 2 L1 and R1, 3 each of the four (26_crossbar.lua)
  },
  castbar = {  -- "acting" bars: the game has no cast times, only a skill being acted out
    enabled = true, scale = 1.0, background = true, width = 280, height = 16,
    color = 0xffe0a030, show_time = true,
    target = true, target_h = 10, target_color = 0xffd06030,
    party = false, party_h = 6,
  },
  buffs = {
    enabled = true, scale = 1.0, background = true, width = 190, bar_h = 14,
    show_buffs = true, show_debuffs = true, show_states = true, show_target = false,
    cond_colors = true, buff_color = 0xff40b0d0, debuff_color = 0xffc04040, hide_effects = 3,
    effect_kinds = {}, effect_party_only = false, hide_tint = false,
  },
  dps = {
    enabled = true, scale = 1.0, background = true, width = 230, bar_h = 16,
    mode = 1, only_in_battle = false, keep_last = true, unattributed = true, show_percent = true, show_total = true,
    tab = 1, tabs = true, skills_in_tooltip = 5,
  },
  log = {  -- the combat log (55_log.lua)
    enabled = false, scale = 1.0, background = true, width = 440, lines = 12, history = 400, tab = 1,
    misses = true, heals = true, enemy_hits = true, sp = false, skills_shown = 8,
  },
  warn = {  -- enemy skill warnings (52_warnings.lua)
    enabled = true, scale = 1.0, background = false, width = 360, duration = 2.5, max = 3,
    target_only = false, max_distance = 2500, min_hp = 0, items = false, text_scale = 1.3,
    color = 0xd0901818,
  },
  dialog = {  -- the dialog box (57_dialog.lua)
    outside_world = true,
    enabled = true, scale = 1.0, background = true, width = 960, lines = 3, portrait = true, hide_game = true,
    text_scale = 2.0,   -- the text's size on its own (Scale sizes the whole window)
    click_anywhere = true, to_chat = true,
  },
  pickups = {  -- pickup toasts (54_pickup.lua)
    enabled = true, scale = 1.0, background = false, hide_game = true, length = 3.5, max = 5, show_source = true, autosave = true,
  },
  players = {  -- the Players window: who's online, friends, invites (65_players.lua)
    open = false, friends = {},
  },
  loot = {  -- Need/Greed loot rolls (63_loot.lua)
    enabled = true, scale = 1.0, background = true, width = 300,
    auto = 1,   -- 1 choose each time, 2 always Need, 3 always Greed, 4 always Pass
  },
  quests = {  -- the quest tracker and log (67_quests.lua)
    enabled = true, scale = 1.0, background = true, width = 260, side = true, done_tasks = true, log_open = false,
  },
  session = {  -- the session tracker (56_session.lua)
    enabled = false, scale = 1.0, background = true, width = 220, graph = true, sample = 10,
  },
  overhead = {  -- floating combat text, nameplates, the target arrow (60_overhead.lua)
    fct = true, fct_size = 1.4, crit_scale = 1.5, fct_time = 1.1, fct_misses = true, fct_heals = true,
    fct_party_hits = true, plates = true, plate_party = false, plate_width = 90, plate_distance = 3000,
    plate_dead = false, arrow = true, raise = 40, plate_lift = 140,
    npc_names = true, npc_distance = 1500, player_distance = 0, npc_roles = true, player_names = true, player_info = true,
  },
  fonts = {  -- a font for each kind of text (08_fonts.lua); family 1 is the game's own
    text = { family = 1, bold = false }, names = { family = 1, bold = false },
    numbers = { family = 1, bold = false }, overhead = { family = 1, bold = true },
    banner = { family = 1, bold = true },
  },
  build = { icon = 40, names = false },   -- the Skills and Items windows (62_hotbar_build.lua)
  minimap = {  -- 64_minimap.lua
    enabled = true, scale = 1.0, background = false, size = 170, zoom = 1.5, follow = true, shape = 1,
    picture = true, label = true, party = true, icon = 5,
    icons = { portal = true, object = true, up = true, down = true, place = true, dungeon = true },
    kite_color = 0xffffe060, backdrop = 0xd0182028, room_color = 0xff406080, frame_color = 0xff101418,
  },
  setup_done = false,  -- the first-run setup (95_setup.lua) has been finished or skipped
  info = { enabled = true, scale = 1.0, background = true, show_place = true, show_gold = true, show_battle = true },
  actionbar = {
    enabled = true, scale = 1.0, background = false, vertical = false,
    button_w = 78, button_h = 28, button_color = 0xd0283038, tooltips = true,
    slots = {
      { enabled = true, label = "Personal", action = "personal" },
      { enabled = true, label = "Chat", action = "toggle_chat" },
      { enabled = true, label = "Map", action = "map" },
      { enabled = true, label = "Options", action = "option" },
    },
  },
  radar = {
    enabled = true, scale = 1.0, background = true, size = 150,
    camera = true, rotate = true, facing_offset = 0, mirror = false,
    auto_range = true, range = 2500, show_party = true, show_enemies = true, show_dead = false,
    rings = 2, click_target = true,
  },
  alerts = {
    enabled = true, hp_threshold = 0.25, party = true,
    vignette = true, vignette_color = 0xffd02020, intensity = 0.6, frame_pulse = true,
  },
  drain = {  -- Data Drain readiness (35_extras.lua)
    enabled = true, badge = true, highlight = true, radar = true, infection = true,
    break_color = 0xff40d8f0, drain_color = 0xff70fff0,
  },
  chat = {  -- 45_chat.lua
    enabled = true, scale = 1.0, background = true, width = 460, lines = 8, history = 200,
    always = false, fade_after = 8, alpha_open = 0.8, alpha_closed = 0.35, hidden = false,
    timestamps = true, stamp_12h = false, stamp_seconds = false, name_colors = true, highlight = true, wrap = true, counter = true,
    self_color = 0xff99d9ff, other_color = 0xffffe699, text_color = 0xffeeeeee,
    highlight_color = 0xffff9050, muted = {},
    -- Kinds of lines: players' chat, the party's chatter, NPCs and the story,
    -- the game's notices. A tab for each; "All" shows the kinds ticked here.
    tab = 1, opacity = 1, channel = "all", keep_open = true, show = { player = true, party = true, npc = true, system = true },
    npc_color = 0xffe8c870, system_color = 0xff9aa4b0,
    -- Each source's text in its own colour; items picked up, named in theirs.
    say_color = 0xffeeeeee, party_color = 0xff80c8ff, tell_color = 0xffff9ad0, npc_text_color = 0xfff0e2b8,
    system_text_color = 0xffb8c0cc, loot_color = 0xffd8d8d8, item_color = 0xff7fd0ff, pickups = true,
    -- Rich lines (44_chat_rich.lua): emoji, links, click a line to copy it.
    emoji = true, emoticons = true, links = true, click_copy = true,
    link_color = 0xff6cb4ff, youtube_color = 0xffff6060,
  },
  layout = { nudge = 1, preview = true, panel = true,
    free_centre = {},   -- [free window's ID] = { h, v }: centred across / down (58_grid.lua)
    locked = {},        -- [window ID] = true: its size and place locked (outside layout mode)
    hidden = {} },      -- [free window's ID] = true: never shown (HUD windows use their own Show)
  grid = {  -- the layout grid (58_grid.lua)
    show = true, snap = false, size = 16, major = 4, center = true, preview = true,
    color = 0x28ffffff, major_color = 0x50ffffff, center_color = 0x70ffd040,
  },
  theme = 1,
  profiles = {},                    -- [name] = a saved copy of the settings (35_extras.lua)
  profile_active = "",
  profile_rules = { town = "", field = "", dungeon = "", battle = "" },
  profile_autosave = true,
}

-- Every Aether window: its settings section, ImGui title, display name, and
-- where it goes until the player moves it: `at` = { x, y, pivot x, pivot y,
-- dx, dy }, x and y as fractions of the game's picture, dx and dy in pixels
-- at UI scale 1, the pivot (0-1) the corner of the window put there.
SUI.WINDOWS = {
  { key = "player",    title = "Aether Player",  name = "Player frame",         at = { 0.5, 0.70, 1, 0, -12, 0 } },
  { key = "target",    title = "Aether Target",  name = "Target frame",         at = { 0.5, 0.70, 0, 0, 12, 0 } },
  { key = "party",     title = "Aether Party",   name = "Party list",           at = { 0, 0.32, 0, 0, 20, 0 } },
  { key = "enemies",   title = "Aether Enemies", name = "Enemy list",           at = { 1, 0.28, 1, 0, -20, 0 } },
  { key = "hotbar",    title = "Aether Hotbar",  name = "Hotbar",               at = { 0.5, 1, 0.5, 1, 0, -56 } },
  { key = "crossbar",  title = "Aether Crossbar", name = "Crossbar (controller)", at = { 0.5, 1, 0.5, 1, 0, -56 } },
  { key = "castbar",   title = "Aether Cast",    name = "Acting bar",           at = { 0.5, 0.62, 0.5, 0, 0, 0 } },
  { key = "buffs",     title = "Aether Buffs",   name = "Buff / debuff timers", at = { 0.5, 0.62, 1, 1, -12, 0 } },
  { key = "dps",       title = "Aether DPS",     name = "DPS meter",            at = { 1, 0.65, 1, 0, -20, 0 } },
  { key = "info",      title = "Aether Info",    name = "Info panel",           at = { 0, 0, 0, 0, 16, 16 } },
  { key = "actionbar", title = "Aether Actions", name = "Action bar",           at = { 0.5, 1, 0.5, 1, 0, -12 } },
  { key = "radar",     title = "Aether Radar",   name = "Radar",                at = { 1, 0.05, 1, 0, -16, 40 } },
  { key = "chat",      title = "Aether Chat",    name = "Chat",                 at = { 0, 0.62, 0, 1, 16, 0 }, resizable = true },
  { key = "log",       title = "Aether Log",     name = "Combat log",           at = { 1, 1, 1, 1, -16, -16 }, resizable = true },
  { key = "warn",      title = "Aether Warnings", name = "Enemy warnings",      at = { 0.5, 0.16, 0.5, 0, 0, 0 } },
  { key = "session",   title = "Aether Session", name = "Session tracker",      at = { 0, 0, 0, 0, 16, 96 } },
  { key = "quests",    title = "Aether Quests tracker", name = "Quest tracker", at = { 0, 0.16, 0, 0, 16, 0 } },
  { key = "pickups",   title = "Aether Pickups", name = "Pickup toasts",        at = { 0.5, 0.72, 0.5, 1, 0, 0 } },
  { key = "dialog",    title = "Aether Dialog",  name = "Dialog box",           at = { 0.5, 0.97, 0.5, 1, 0, 0 } },
  { key = "minimap",   title = "Aether Map",     name = "Minimap",              at = { 1, 0, 1, 0, -12, 36 } },
  { key = "loot",      title = "Aether Loot",    name = "Loot rolls",           at = { 0.5, 0.45, 0.5, 0, 0, 0 } },
}
SUI.WIN = {}
for _, w in ipairs(SUI.WINDOWS) do
  SUI.WIN[w.key] = w
  -- Exact positioning: an anchor (1-9: TL, T, TR, L, C, R, BL, B, BR) on the
  -- picture and an offset in pixels at UI scale 1 (Layout & scaling page).
  SUI.DEFAULTS[w.key].pos = { custom = false, anchor = 5, x = 0, y = 0, tl = true }
  -- Visibility rules (35_extras.lua): a mode, and the kinds of place it shows in.
  SUI.DEFAULTS[w.key].vis = { mode = 1, town = true, field = true, dungeon = true }
  -- Stretching: width and height scales on top of the window's own scale (text keeps its size).
  SUI.DEFAULTS[w.key].scale_x = 1.0
  SUI.DEFAULTS[w.key].scale_y = 1.0
  -- Windows whose contents fit any space (`resizable`) can instead keep a size
  -- the player drags out in layout mode.
  if w.resizable then SUI.DEFAULTS[w.key].fixed_size = false end
end
SUI.ANCHORS = { "Top left", "Top", "Top right", "Left", "Centre", "Right", "Bottom left", "Bottom", "Bottom right" }

function SUI.anchor_xy(a)
  a = a - 1
  return (a % 3) / 2, (a // 3) / 2
end

SUI.last = {}  -- [title] = { x, y, w, h, frame } where each window was last drawn, and when
SUI.frame_no = 0

function SUI.copy(v)
  if type(v) ~= "table" then return v end
  local t = {}
  for k, x in pairs(v) do t[k] = SUI.copy(x) end
  return t
end

-- Fills missing keys from defaults, recursively. Lists (like action slots)
-- are only filled when missing, so a player's removed entries stay removed.
function SUI.fill(dst, src)
  for k, v in pairs(src) do
    if type(v) == "table" then
      if type(dst[k]) ~= "table" then dst[k] = SUI.copy(v)
      elseif #v == 0 then SUI.fill(dst[k], v) end
    elseif dst[k] == nil or type(dst[k]) ~= type(v) then
      dst[k] = v
    end
  end
end

function SUI.reset(section)
  settings[section] = SUI.copy(SUI.DEFAULTS[section])
end

SUI.fill(settings, SUI.DEFAULTS)

-- Settings widgets bound to a table field: chk(t, "key", "Label") and so on.
-- Sliders and combos are as wide as the row allows once their label's
-- measured, so a long label never runs off the side.
local function fit(label)
  local aw = ui.content_region_avail()
  local shown = tostring(label):gsub("##.*$", "")
  local lw = shown ~= "" and ui.text_size(shown) or 0
  local spare = aw - lw - 16 * ui.scale()
  ui.set_next_item_width(math.max(60 * ui.scale(), math.min(spare, aw * 0.65)))
end
SUI.fit_item = fit
SUI.edit = {
  chk = function(t, k, label) local c, v = ui.checkbox(label, t[k]); if c then t[k] = v end end,
  sld = function(t, k, label, mn, mx, fmt) fit(label); local c, v = ui.slider(label, t[k], mn, mx, fmt or "%.2f"); if c then t[k] = v end end,
  sldi = function(t, k, label, mn, mx) fit(label); local c, v = ui.slider_int(label, t[k], mn, mx); if c then t[k] = v end end,
  cmb = function(t, k, label, items) fit(label); local c, v = ui.combo(label, t[k], items); if c then t[k] = v end end,
  col = function(t, k, label) local c, v = ui.color_edit(label, t[k]); if c then t[k] = v end end,
}

-- A character's identity across frames: `key` (unique while it exists; what
-- input.target takes). (`id` is shared by enemies of one kind.)
function SUI.ckey(ch) return ch and ch.key end

-- The party member with this key, or nil.
function SUI.member(key)
  for _, m in ipairs(game.party or {}) do if m.key == key then return m end end
end
function SUI.in_party(key) return key ~= nil and SUI.member(key) ~= nil end

-- The game's text, given as a list of lines or as one string, joined by sep.
function SUI.joined(t, sep)
  if type(t) == "table" then return table.concat(t, sep or "\n") end
  return t ~= nil and tostring(t) or ""
end

-- Colours ------------------------------------------------------------------

local function ch8(c, s) return (c >> s) & 0xff end

-- Applies the current fade to a colour (draw lists ignore ImGui's alpha).
function SUI.c(col)
  col = math.floor(col)
  return (math.floor(ch8(col, 24) * SUI.alpha) << 24) | (col & 0xffffff)
end

function SUI.lerp(a, b, t)
  a, b = math.floor(a), math.floor(b)
  t = math.max(0, math.min(1, t))
  local r = 0
  for _, s in ipairs({ 24, 16, 8, 0 }) do
    local x, y = ch8(a, s), ch8(b, s)
    r = r | (math.floor(x + (y - x) * t + 0.5) << s)
  end
  return r
end

function SUI.shade(c, k)
  c = math.floor(c)
  local r = c & 0xff000000
  for _, s in ipairs({ 16, 8, 0 }) do
    r = r | (math.min(255, math.floor(ch8(c, s) * k)) << s)
  end
  return r
end

function SUI.hp_color(ch)
  local c = settings.colors
  local frac = (ch.hp or 0) / math.max(1, ch.hp_max or 1)
  if ch.job == nil and c.enemy_fixed then return c.enemy_hp end
  if c.hp_mode == 3 and ch.job then return c.class[ch.job + 1] or c.hp end
  if c.hp_mode == 1 then return c.hp end
  if frac > 0.5 then return SUI.lerp(c.hp_mid, c.hp, (frac - 0.5) * 2) end
  return SUI.lerp(c.hp_low, c.hp_mid, frac * 2)
end

function SUI.class_color(ch)
  return (ch.job and settings.colors.class[ch.job + 1]) or settings.global.text_color
end

-- Text ---------------------------------------------------------------------

function SUI.fmt(cur, max, mode)
  cur, max = math.floor(cur or 0), math.max(1, math.floor(max or 1))
  local pct = math.floor(cur * 100 / max + 0.5)
  if mode == 1 then return string.format("%d / %d", cur, max)
  elseif mode == 2 then return pct .. "%"
  elseif mode == 3 then return tostring(cur)
  elseif mode == 4 then return string.format("%d / %d (%d%%)", cur, max, pct) end
  return nil
end

function SUI.label(dl, x, y, text, col, size)
  if settings.global.text_shadow then dl:text(x + 1, y + 1, SUI.c(0xff000000), text, size) end
  dl:text(x, y, SUI.c(col), text, size)
end

-- Text that fits a box: the font size that makes `text` at most w wide and
-- h tall (never larger than the current font). Returns size, width, height.
function SUI.fit_text(text, w, h)
  local tw, th = ui.text_size(text)
  local k = math.min(1, w / math.max(1, tw), h / math.max(1, th))
  return ui.font_size() * k, tw * k, th * k
end

-- A line with text on the left and, optionally, right-aligned text. When the
-- line is too narrow for both, they shrink to fit rather than overlap.
function SUI.header(w, left, right, lcol)
  SUI.with_font("names", function() SUI.header_text(w, left, right, lcol) end)
end

function SUI.header_text(w, left, right, lcol)
  local g = settings.global
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  local _, h = ui.text_size("Ag")
  local lw = left and ui.text_size(left) or 0
  local rw = right and ui.text_size(right) or 0
  local gap = (left and right) and ui.font_size() or 0
  local k = math.min(1, w / math.max(1, lw + rw + gap))
  local size = ui.font_size() * k
  if right then SUI.label(dl, x + w - rw * k, y + (h - h * k) / 2, right, g.subtext_color, size) end
  if left then SUI.label(dl, x, y + (h - h * k) / 2, left, lcol or g.text_color, size) end
  ui.dummy(w, h)
end

-- Bars ---------------------------------------------------------------------

function SUI.bar(w, h, frac, fill, text)
  local g = settings.global
  local c = SUI.c
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  local r = g.rounding
  frac = math.max(0, math.min(1, frac or 0))
  dl:rect_filled(x, y, x + w, y + h, c(g.bar_bg), r)
  if frac > 0 then
    local fx = x + w * frac
    local dark = SUI.shade(fill, 0.55)
    if g.bar_style == 1 then
      dl:rect_filled(x, y, fx, y + h, c(fill), r)
    elseif g.bar_style == 2 then
      dl:rect_gradient(x, y, fx, y + h, c(fill), c(fill), c(dark), c(dark))
    else
      local light, mid = SUI.shade(fill, 1.4), y + h * 0.45
      dl:rect_gradient(x, y, fx, mid, c(light), c(light), c(fill), c(fill))
      dl:rect_gradient(x, mid, fx, y + h, c(fill), c(fill), c(dark), c(dark))
    end
  end
  if SUI.polished() then SUI.bar_dress(dl, x, y, w, h, x + w * frac, r)
  elseif g.border then dl:rect(x, y, x + w, y + h, c(g.border_color), r, 1) end
  if text and h >= 5 then
    -- Inside the bar, however it's stretched: smaller text when it doesn't fit.
    SUI.with_font("numbers", function()
      local size, tw, th = SUI.fit_text(text, w - 4, h + 2)
      SUI.label(dl, x + (w - tw) / 2, y + (h - th) / 2, text, g.text_color, size)
    end)
  end
  ui.dummy(w, h)
end

-- A stat's short name for a tag ("Physical attack" -> PAT, "Water" -> WAT).
local STAT_SHORT = {
  ["physical attack"] = "PAT", ["physical defense"] = "PDF", ["physical accuracy"] = "PAC", ["physical evade"] = "PEV",
  ["magical attack"] = "MAT", ["magical defense"] = "MDF", ["magical accuracy"] = "MAC", ["magical evade"] = "MEV",
}
function SUI.stat_short(name)
  local n = tostring(name or "?")
  return STAT_SHORT[n:lower()] or n:sub(1, 3):upper()
end

-- Conditions as coloured tags, wrapped to width w, with seconds left under timers.
function SUI.conditions(ch, w, sc)
  local cs = ch.conditions or {}
  local stat_ch = ch.stat_changes or {}
  if next(cs) == nil and #stat_ch == 0 then return end
  local s = settings.conditions
  local dl = ui.draw_list("window")
  local x0, y0 = ui.cursor_screen_pos()
  local tw, th = s.tag_w * sc, s.tag_h * sc
  local small = ui.font_size() * 0.8
  local row_h = th + (s.timers and small + 1 or 0)
  local x, y, any = x0, y0, false
  for _, name in ipairs(SUI.COND_ORDER) do
    local v = cs[name]
    if v and s.show[name] then
      if any and x + tw > x0 + w then x, y = x0, y + row_h + 2 end
      local info = SUI.COND[name]
      dl:rect_filled(x, y, x + tw, y + th, SUI.c(info[2]), 2)
      dl:rect(x, y, x + tw, y + th, SUI.c(0xff000000), 2, 1)
      local lw, lh = ui.text_size(info[1])
      local k = math.min(1, (th - 1) / lh, (tw - 2) / lw)
      SUI.label(dl, x + (tw - lw * k) / 2, y + (th - lh * k) / 2, info[1], 0xffffffff, ui.font_size() * k)
      if s.timers and not SUI.STATES[name] and type(v) == "number" then
        local secs = tostring(math.ceil(v / math.max(1, s.rate)))
        local sw = ui.text_size(secs) * 0.8
        SUI.label(dl, x + (tw - sw) / 2, y + th + 1, secs, settings.global.subtext_color, small)
      end
      x, any = x + tw + 2, true
    end
  end
  -- Stat raises (green) and lowerings (red), as tags with the stat's short name.
  if s.show.stat_changes ~= false then
    for _, chg in ipairs(stat_ch) do
      if any and x + tw > x0 + w then x, y = x0, y + row_h + 2 end
      local amt = tonumber(chg.amount) or 0
      local short = SUI.stat_short(chg.stat)
      dl:rect_filled(x, y, x + tw, y + th, SUI.c(amt >= 0 and 0xff3f9a4f or 0xffb03838), 2)
      dl:rect(x, y, x + tw, y + th, SUI.c(0xff000000), 2, 1)
      local lw, lh = ui.text_size(short)
      local k = math.min(1, (th - 1) / lh, (tw - 2) / lw)
      SUI.label(dl, x + (tw - lw * k) / 2, y + (th - lh * k) / 2, short, 0xffffffff, ui.font_size() * k)
      if s.timers and type(chg.time) == "number" then
        local secs = tostring(math.ceil(chg.time / math.max(1, s.rate)))
        local sw = ui.text_size(secs) * 0.8
        SUI.label(dl, x + (tw - sw) / 2, y + th + 1, secs, settings.global.subtext_color, small)
      end
      x, any = x + tw + 2, true
    end
  end
  if any then ui.dummy(w, y - y0 + row_h) end
end

-- A character's own portrait, as the game's face panel shows it
-- (character.portrait; party members only). Draws nothing without it.
-- The picture follows the character's current model (the runtime applies the
-- port's face remap), so it's read fresh every frame, never cached.
-- The tints copy the vanilla face panel: dark when dead, a red pulse when HP
-- is low, a flash when hit.
local last_hp, hit_at = {}, {}

local function portrait_tint(ch)
  if not settings.global.portrait_tints then return 0xffffffff end
  local id = SUI.ckey(ch) or ch.name
  local now = ui.time()
  if last_hp[id] and ch.hp < last_hp[id] then hit_at[id] = now end
  last_hp[id] = ch.hp
  if ch.dead or (ch.hp or 0) <= 0 then return 0xff484848 end
  if hit_at[id] and now - hit_at[id] < 0.25 then return 0xffff8080 end
  if (ch.hp or 0) / math.max(1, ch.hp_max or 1) < 0.25 then
    local k = 0.5 + 0.5 * math.sin(now * 6)
    return SUI.lerp(0xffffffff, 0xffff6060, k)
  end
  return 0xffffffff
end

function SUI.portrait(ch, size)
  local p = ch.portrait
  if not p then return false end
  -- (the runtime gives heads drawn from the 3D models, in the character's
  -- real colours, since request 52; the face picture where it can't)
  ui.game_image(p.file, p.texture, size, size, SUI.c(portrait_tint(ch)),
    p.u0 or 0, p.v0 or 0, p.u1 or 1, p.v1 or 1)
  return true
end

-- Draws body beside the character's portrait (when on and available).
function SUI.with_portrait(ch, on, size, body)
  if on and ch.portrait then
    SUI.portrait(ch, size)
    ui.same_line()
    ui.begin_group(); body(); ui.end_group()
  else
    body()
  end
end

-- Targeting ----------------------------------------------------------------
-- Click targeting and mouse-over casting on unit frames: input.target (built,
-- online branch), input.hover_target, and a hotbar slot used on a frame (SUI.use_slot)
-- (ui-mods-api-requests.md). Each is skipped while the runtime lacks it.

function SUI.interactive(kind)
  local t = settings.targeting
  return (t.click_target or t.mouseover or t.right_click_slot > 0) and t["on_" .. kind]
end

-- An outline around the group just drawn, which began at (x, y): the full
-- width of the window, down to where the next item would go.
local function outline_group(x, y, color, thickness)
  local g = settings.global
  local wx = ui.window_pos()
  local ww = ui.window_size()
  local _, y2 = ui.cursor_screen_pos()
  local pad = g.padding * ui.scale() * g.scale
  local sp = g.spacing * ui.scale() * g.scale
  ui.draw_list("window"):rect(x - 2, y - 2, wx + ww - pad + 2, y2 - sp + 2, SUI.c(color), g.rounding, thickness)
end

-- Draws body as one item for character ch, then handles hover and clicks on it.
function SUI.unit_group(ch, kind, body)
  local x, y = ui.cursor_screen_pos()
  ui.begin_group(); body(); ui.end_group()
  -- Danger alert: a pulsing outline on a frame whose character is low, critical or dying.
  local lvl = SUI.alert(ch)
  if lvl > 0 and settings.alerts.enabled and settings.alerts.frame_pulse then
    local k = 0.5 + 0.5 * math.sin(ui.time() * (lvl == 2 and 8 or 4))
    local col = (settings.alerts.vignette_color & 0xffffff) | (math.floor(255 * (0.4 + 0.6 * k)) << 24)
    outline_group(x, y, col, lvl == 2 and 2.5 or 1.5)
  end
  local key = SUI.ckey(ch)
  if not SUI.interactive(kind) or key == nil or ui.layout_mode() then return end
  local t = settings.targeting
  if not ui.is_item_hovered() then return end

  if t.mouseover and input.hover_target then input.hover_target(key) end
  if t.highlight then outline_group(x, y, t.hover_color, 1.5) end
  if t.click_target and ui.is_item_clicked(0) and input.target then
    input.target(key)
  elseif t.right_click_slot > 0 and ui.is_item_clicked(1) then
    SUI.use_slot(t.right_click_slot, key)
  end
end

-- Clickable parts of HUD windows -------------------------------------------
-- In layout mode the player drags windows, and ImGui moves a window only when
-- the press lands on empty space: a press on a button goes to the button. So
-- in layout mode these draw the same thing with nothing clickable under it,
-- and the whole window can be grabbed.

-- An invisible clickable area (draw-list shapes go on top). Returns clicked.
function SUI.hit(id, w, h)
  if ui.layout_mode() then ui.dummy(w, h); return false end
  return ui.invisible_button(id, w, h)
end

-- A button. w and h may be nil for one sized to its label, as small_button.
-- Returns clicked.
function SUI.button(label, w, h, color)
  if not ui.layout_mode() and SUI.polished() then return SUI.plate_button(label, w, h, color) end
  if not ui.layout_mode() then
    if w then return ui.button(label, w, h) end
    return ui.small_button(label)
  end
  local text = label:gsub("##.*$", "")
  local tw, th = ui.text_size(text)
  w, h = w or (tw + 8), h or (th + 4)
  local g = settings.global
  local dl = ui.draw_list("window")
  local x, y = ui.cursor_screen_pos()
  dl:rect_filled(x, y, x + w, y + h, SUI.c(color or 0xd0283038), g.rounding)
  SUI.label(dl, x + (w - tw) / 2, y + (h - th) / 2, text, g.text_color)
  ui.dummy(w, h)
  return false
end

-- When Aether's HUD shouldn't show at all: anywhere but playing in The
-- World (game.mode), in a cutscene if chosen, or for a game menu or dialog if
-- chosen. Returns why, or nil when it should show.
-- A game menu or dialog the player is looking at: a vanilla menu Aether isn't
-- standing in for (40_menus.lua sets SUI.menu_replaced), or the game's own
-- message window and the like (game.dialog). The target list,
-- chat and Data Drain don't count: the HUD is wanted then.
local MENUS_THAT_KEEP_THE_HUD = { target = true, chat = true, data_drain = true }
SUI.menu_replaced = false
function SUI.dialog_open()
  -- (the help line of a menu Aether draws isn't one: it would fade that menu)
  if game.dialog and (game.dialog.speaker or not SUI.menu_replaced) then return true end
  if type(_G.menu) == "table" and menu.current then
    local cur = menu.current()
    if cur and not MENUS_THAT_KEEP_THE_HUD[cur.id] and not SUI.menu_replaced then return true end
    -- (the tutorial's menus count even when Aether draws them: its scenes,
    -- a treasure box's lesson, keep the HUD off as the game does)
    if cur and cur.id == "tutorial" then return true end
  end
  return false
end

function SUI.hide_reason()
  if not game.valid then return "no game" end
  if game.mode ~= "world" then return game.mode end
  if SUI.aura_open then return "Aura Settings" end
  local g = settings.global
  if g.hide_cutscenes and game.cutscene then return "a cutscene" end
  if g.dialogs == 3 and SUI.dialog_open() then return "a game menu or dialog" end
  return nil
end
SUI.dialog_fade = false   -- this frame: fading for a game menu or dialog (20_frames.lua)

SUI.hidden = false   -- this frame (set by 20_frames.lua): the HUD is hidden

-- Whether the runtime has a HUD part (hud.parts()): hiding an unknown one is an error.
local parts_known
function SUI.has_part(name)
  if not parts_known then
    parts_known = {}
    for _, p in ipairs(hud.parts and hud.parts() or {}) do parts_known[p] = true end
  end
  return parts_known[name] == true
end

-- Free windows: Aether's ordinary windows (configuration, setup, menus, the
-- Skills and Items windows), with a title banner. Like the HUD's, they're
-- moved only in layout mode, where the runtime keeps their places.
-- Opens one; always call SUI.end_free after it.
SUI.free_last = {}    -- [free window's ID] = { x, y, w, h }: where it was last drawn
SUI.free_seen = {}    -- [free window's ID] = the frame it was last drawn (to focus it as it appears)
SUI.focus_hud = {}    -- [HUD window key] = true: give it the focus this frame (the loot window, from the pad)
function SUI.free_id(title) return tostring(title):match("###(.+)$") or title end

-- Every free window, for the layout panel's list: each file registers its
-- own once, at load. `label` is what the list shows ("Window: Players",
-- "Game menu: Shop"); opts: `group` ("Window" or "Game menu"), `centred`
-- (kept in the middle unless the player says otherwise), `no_hide` (the
-- configuration: hiding it would leave no way back), `fixed` (placed by
-- something else: no position controls), `note` (a line under its controls).
SUI.FREE_WINDOWS = {}   -- in registration order
local free_by_id = {}
function SUI.register_window(title, label, opts)
  local id = SUI.free_id(title)
  if free_by_id[id] then return free_by_id[id] end
  local e = SUI.copy(opts or {})
  e.id, e.title, e.label, e.group = id, title, label, e.group or "Window"
  free_by_id[id] = e
  SUI.FREE_WINDOWS[#SUI.FREE_WINDOWS + 1] = e
  return e
end
function SUI.free_entry(id) return free_by_id[id] end

-- A window's lock (size and place), by its ID: a HUD window's key, or a free
-- window's ID. The runtime lets every window move in layout mode, locked or not.
function SUI.locked(id) return settings.layout.locked[id] == true end
-- Whether a free window is hidden (by title or ID): its file then doesn't draw it.
function SUI.free_hidden(title) return settings.layout.hidden[SUI.free_id(title)] == true end
local cleared = {}    -- [ID] = true: a centred window's runtime record dropped since layout mode
function SUI.begin_free(base, opts)
  local id = SUI.free_id(base)
  -- Centred across and/or down: set from the layout panel, or by default for
  -- windows that ask for it (shops, saving, ...) until the player places them.
  local cen = settings.layout.free_centre[id]
  if cen == nil and opts and opts.centred then cen = { h = true, v = true } end
  -- (demo mode's place for it, 98_demo.lua: its top-left corner)
  local demo = SUI.demo_free and SUI.demo_free[id]
  if ui.layout_mode() then cleared[id] = nil
  elseif demo then ui.set_next_window_pos(demo[1], demo[2], "always")
  elseif cen and (cen.h or cen.v) then
    -- (a place left from layout mode is forgotten once it's over, so the
    -- centring takes: the runtime's place would win otherwise)
    if not cleared[id] then ui.clear_layout(base); cleared[id] = true end
    local scr, last = game.screen, SUI.free_last[id]
    local x, px = last and last[1] or scr.x, 0
    local y, py = last and last[2] or scr.y, 0
    if cen.h then x, px = scr.x + scr.w / 2, 0.5 end
    if cen.v then y, py = scr.y + scr.h / 2, 0.5 end
    ui.set_next_window_pos(x, y, "always", px, py)
  end
  SUI.style_push(true)
  -- The polished look draws its own title banner (SUI.title_banner) instead
  -- of ImGui's title bar; the window still drags by its empty space.
  local polished = SUI.polished() and not ui.layout_mode()
  opts = SUI.copy(opts or {})
  local on_close = opts.on_close
  -- Controller: a window takes the focus as it appears (so the pad lands in
  -- it), and Aether's own closable windows take the pad while they're open
  -- (21_controller.lua: input.navigate, Cancel closes the newest). Replaced
  -- game menus get the pad from the runtime (`menu` keeps their focus).
  local nav_close = on_close or opts.nav_close
  local appearing = (SUI.free_seen[id] or -10) < SUI.frame_no - 1
  SUI.free_seen[id] = SUI.frame_no
  if appearing and not ui.layout_mode() then opts.focus = true end
  if nav_close and not opts.menu and not ui.layout_mode() and SUI.nav_panel then SUI.nav_panel(id, nav_close, appearing) end
  opts.centred, opts.on_close, opts.nav_close = nil, nil, nil
  if polished then opts.no_title = true end
  -- Dragged by any empty part, unless the player locked it (the runtime lets
  -- every window move in layout mode, locked or not).
  if SUI.locked(id) then opts.no_move, opts.no_resize = true, true end
  local open = ui.begin_window(base, opts)
  local wx, wy = ui.window_pos()
  local ww, wh = ui.window_size()
  SUI.free_last[id] = { wx, wy, ww, wh }
  if open and not opts.no_background then SUI.panel(4) end
  if open and polished then SUI.title_banner(base, on_close ~= nil) end
  if open and on_close and not ui.layout_mode() then SUI.close_x(on_close) end
  return open
end

-- The X in a window's top right corner: on_close() when it's clicked.
function SUI.close_x(on_close)
  local s = ui.scale() * settings.global.scale
  local ww = ui.window_size()
  local cx, cy = ui.cursor_pos()
  local bs = ui.font_size() * 1.1
  -- (kept inside the window's right padding, and a little more: an auto-sized
  -- window would otherwise grow to hold it, every frame; this way it settles
  -- on its contents' width)
  local right = 12 * ui.scale() + 4   -- (free windows' padding: 06_style.lua)
  ui.set_cursor_pos(math.max(0, ww - bs - right), 6 * s)
  local x, y = ui.cursor_screen_pos()
  local hit = ui.invisible_button("##closex", bs, bs)
  local hov = ui.is_item_hovered()
  local dl = ui.draw_list("window")
  if hov then dl:rect_filled(x, y, x + bs, y + bs, SUI.c(0x60ffffff & settings.global.target_color | 0x50000000), 3 * s) end
  local m, col = bs * 0.28, SUI.c(hov and 0xffffffff or settings.global.subtext_color)
  dl:line(x + m, y + m, x + bs - m, y + bs - m, col, 1.6 * s)
  dl:line(x + bs - m, y + m, x + m, y + bs - m, col, 1.6 * s)
  if hov then ui.tooltip("Close") end
  ui.set_cursor_pos(cx, cy)
  if hit then on_close() end
end

-- Closes a free window (after SUI.begin_free, whatever it returned).
function SUI.end_free()
  ui.end_window()
  SUI.style_pop()
end

-- Scale limits: the window's Scale and its stretches across and down.
SUI.SCALE_MIN, SUI.SCALE_MAX = 0.25, 6

-- The window last clicked in layout mode: the Layout panel (58_grid.lua)
-- switches to it, then clears this.
SUI.layout_pick = nil

-- The window being drawn: its horizontal and vertical size factors. Widths
-- are multiplied by SUI.sx, heights by SUI.sy; text and anything that should
-- stay in proportion use the even factor body(sc) is given.
SUI.sx, SUI.sy = 1, 1

-- The title a HUD window is drawn under (the runtime keeps places by title).
function SUI.title_of(key) return SUI.WIN[key].title end

-- A HUD window for SUI.WINDOWS entry `key`: no title, sized to contents,
-- faded with the rest. `inputs`: the window takes the mouse (clickable parts).
-- body(sc) draws it; sc is the size factor for anything measured in pixels.
function SUI.window(key, inputs, body)
  local w = SUI.WIN[key]
  local title, f = SUI.title_of(key), settings[key]
  local g = settings.global
  local sc = ui.scale() * g.scale
  ui.push_style_color("window_bg", SUI.c(g.bg_color))
  ui.push_style_color("border", SUI.c(g.border_color))
  ui.push_style_var("window_padding", g.padding * sc, g.padding * sc)
  ui.push_style_var("item_spacing", g.spacing * sc, g.spacing * sc)
  ui.push_style_var("window_rounding", g.rounding)
  ui.push_style_var("alpha", math.max(0.05, SUI.alpha))
  local pos = f.pos
  if pos and pos.custom then
    -- An exact position: the window's top-left corner, at an offset from an
    -- anchor point on the picture (a corner, an edge's middle, the centre). The
    -- anchor keeps it by its side of the screen at any resolution; pinning the
    -- top-left keeps it still however its contents change size.
    local ax, ay = SUI.anchor_xy(pos.anchor)
    local scr, u = game.screen, ui.scale()
    -- (centred across or down: the window's middle on the picture's, at any size)
    local x, px = scr.x + scr.w * ax + pos.x * u, 0
    local y, py = scr.y + scr.h * ay + pos.y * u, 0
    if pos.ch then x, px = scr.x + scr.w / 2, 0.5 end
    if pos.cv then y, py = scr.y + scr.h / 2, 0.5 end
    ui.set_next_window_pos(x, y, "always", px, py)
  else
    -- "always", not "first": the runtime puts the player's dragged place first
    -- whenever there is one, and when "Reset layout" or "Reset all" forgets
    -- it, this puts the window back. ("first" would only ever place it once.)
    local a, scr, u = w.at, game.screen, ui.scale()
    ui.set_next_window_pos(scr.x + scr.w * a[1] + a[5] * u, scr.y + scr.h * a[2] + a[6] * u, "always", a[3], a[4])
  end
  -- The player's even scale for the window: the runtime's ui.layout_scale
  -- (the mouse wheel in layout mode) times the window's own Scale setting.
  -- The window always sizes itself to its contents, layout mode included, so
  -- however it's scaled or stretched nothing spills out of it.
  -- A resizable window with "Fixed size" on keeps the size the player drags
  -- out in layout mode (the runtime remembers it); its contents fit the space.
  local wheel = ui.layout_scale(title)
  local fixed = w.resizable and f.fixed_size
  local opts = {
    no_title = true, auto_resize = not fixed, no_collapse = true, no_scrollbar = true,
    -- Dragged by an empty part unless locked (click-through windows only
    -- move in layout mode, where the runtime moves every window).
    no_move = SUI.locked(key), no_resize = SUI.locked(key) or not fixed,
    -- (stepping aside for a game dialog: clicks go through to the game)
    no_background = not f.background, no_inputs = not inputs or SUI.dialog_fade,
    -- Drawn under the game's menus and dialogs, where the runtime can (request
    -- 23; runtimes without it ignore the option and draw on top as before).
    under_game_ui = true,
    focus = SUI.focus_hud[key] or nil,
  }
  SUI.focus_hud[key] = nil
  local ws = f.scale * wheel
  if fixed then
    local lh = select(2, ui.text_size("Ag"))
    ui.set_next_window_size(f.fixed_w or ((f.width or 300) * sc * ws), f.fixed_h or ((f.lines or 8) + 3) * lh * 1.3, "first")
  end
  SUI.fixed = fixed
  SUI.style_push(false)
  if ui.begin_window(title, opts) then
    if f.background ~= false then SUI.panel(math.max(2, g.padding * sc / 2)) end

    local wx, wy = ui.window_pos()
    local ww, wh = ui.window_size()
    -- (by its own title; the frame, and how many frames running it's had this
    -- size: see off_grid in 58_grid.lua, which trusts only a settled window)
    local prev = SUI.last[w.title]
    local steady = (prev and prev[5] == SUI.frame_no - 1 and math.abs(prev[3] - ww) < 1 and math.abs(prev[4] - wh) < 1)
      and (prev[6] or 1) + 1 or 1
    -- (and how many it's stayed in place: a drag outside layout mode is taken
    -- as over once the window has stayed put a while)
    local still = (prev and prev[5] == SUI.frame_no - 1 and math.abs(prev[1] - wx) < 1 and math.abs(prev[2] - wy) < 1)
      and (prev[7] or 1) + 1 or 1
    SUI.last[w.title] = { wx, wy, ww, wh, SUI.frame_no, steady, still }
    -- Fonts already follow the UI scale; add the overall and window scales.
    ui.set_window_font_scale(g.font_scale * g.scale * ws)
    SUI.sx, SUI.sy = sc * ws * (f.scale_x or 1), sc * ws * (f.scale_y or 1)
    if ui.layout_mode() then
      -- In layout mode, a click on the window picks it for the Layout panel. The
      -- contents are one group, so ImGui can tell a click on them (without
      -- taking the press: the window still drags).
      ui.begin_group()
      SUI.with_font("text", function() body(sc * ws) end)
      ui.end_group()
      if ui.is_item_clicked(0) then SUI.layout_pick = key end
    else
      SUI.with_font("text", function() body(sc * ws) end)
    end
  end
  ui.end_window()
  SUI.style_pop()
  ui.pop_style_var(4)
  ui.pop_style_color(2)
end
