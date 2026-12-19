-- Rich chat lines. Emoji (":fire:" and the usual emoticons, drawn
-- from icons/emoji_atlas.png), links (underlined; hover for the address,
-- click to open or copy), and wrapping that keeps them inline.
--
-- The game's chat carries printable ASCII only (70 characters), so emoji
-- travel as their codes: other Aether players see the picture, everyone
-- else sees ":fire:" or ":)". The emoji pictures are from Noto Color Emoji
-- (SIL Open Font License: icons/emoji_atlas_OFL.txt).

local R = {}
SUI.chat_rich = R
R.ATLAS = "icons/emoji_atlas.png"
R.NAMES = { "smile", "grin", "joy", "rofl", "wink", "blush", "heart_eyes", "cool",
  "thinking", "neutral", "sweat", "sad", "sob", "angry", "rage", "scream",
  "tongue", "kiss", "sleepy", "eyeroll", "skull", "ghost", "clown", "party",
  "thumbsup", "thumbsdown", "clap", "wave", "pray", "muscle", "ok", "eyes",
  "heart", "broken_heart", "fire", "star", "sparkles", "100", "boom", "zzz",
  "sword", "shield", "crown", "gem", "pig", "cat", "dog", "tada" }
local INDEX = {}
for i, n in ipairs(R.NAMES) do INDEX[n] = i end
local COLS, ROWS = 8, 6
R.EMOTICONS = { [":)"] = "blush", [":-)"] = "blush", [":D"] = "grin", [":-D"] = "grin", [";)"] = "wink", [";-)"] = "wink",
  [":("] = "sad", [":-("] = "sad", [":P"] = "tongue", [":p"] = "tongue", ["<3"] = "heart", ["</3"] = "broken_heart",
  ["xD"] = "rofl", ["XD"] = "rofl", [":'("] = "sob", [":O"] = "scream", [":o"] = "scream", ["B)"] = "cool", [":|"] = "neutral" }

function R.uv(name)
  local i = INDEX[name]
  if not i then return nil end
  local c, r = (i - 1) % COLS, (i - 1) // COLS
  return c / COLS, r / ROWS, (c + 1) / COLS, (r + 1) / ROWS
end

-- An emoji's picture at size s (inline, as an item).
function R.emoji(name, s)
  local u0, v0, u1, v1 = R.uv(name)
  if u0 then ui.image(R.ATLAS, s, s, nil, u0, v0, u1, v1) else ui.dummy(s, s) end
end

-- A line's text as pieces: { kind = "text" | "space" | "emoji" | "link", s, url, youtube }.
function R.tokens(text)
  local f = settings.chat
  local out = {}
  local function add(kind, s, extra)
    local t = extra or {}
    t.kind, t.s = kind, s
    out[#out + 1] = t
  end
  for space, word in tostring(text):gmatch("(%s*)(%S+)") do
    if space ~= "" and #out > 0 then add("space", " ") end
    local url = f.links and (word:match("^https?://%S+") or word:match("^www%.[%w%-]+%.%S+"))
    if url then
      local u = url:gsub("[%.,;:!%?%)%]]+$", "")
      local yt = u:find("youtube%.com/") ~= nil or u:find("youtu%.be/") ~= nil
      add("link", u, { url = u:find("^www%.") and ("https://" .. u) or u, youtube = yt })
      if #u < #word then add("text", word:sub(#u + 1)) end
    elseif f.emoji and f.emoticons and R.EMOTICONS[word] then
      add("emoji", R.EMOTICONS[word])
    elseif f.emoji and word:find(":", 1, true) then
      local pos = 1
      while true do
        local a, b, n = word:find(":([%w_]+):", pos)
        if not a then break end
        if INDEX[n] then
          if a > pos then add("text", word:sub(pos, a - 1)) end
          add("emoji", n)
        else
          add("text", word:sub(pos, b))
        end
        pos = b + 1
      end
      if pos <= #word then add("text", word:sub(pos)) end
    else
      add("text", word)
    end
  end
  return out
end

local function link_label(t)
  local s = t.s:gsub("^https?://", "")
  if #s > 42 then s = s:sub(1, 40) .. ".." end
  return (t.youtube and "[YouTube] " or "") .. s
end

-- Draws a line's pieces after whatever is on the line now (fresh: nothing
-- yet), wrapping at x0 + w. Returns what the player clicked: "copy" (the
-- text), or { url = ... } (a link).
function R.draw(tokens, x0, w, color, fresh)
  local fs = ui.font_size()
  local f = settings.chat
  local got
  for _, t in ipairs(tokens) do
    local label = t.kind == "link" and link_label(t) or t.s
    local tw = t.kind == "emoji" and (fs + 2) or select(1, ui.text_size(label))
    local skip = false
    if not fresh then
      ui.same_line(0, 0)
      local x = ui.cursor_screen_pos()
      if f.wrap and x + tw > x0 + w and x > x0 + 1 then
        ui.dummy(0, 0)   -- (ends this line: the next piece starts the next)
        skip = t.kind == "space"
      end
    end
    if not skip then
      if t.kind == "emoji" then
        R.emoji(t.s, fs)
        if ui.is_item_hovered() then ui.tooltip(":" .. t.s .. ":") end
      elseif t.kind == "link" then
        local x, y = ui.cursor_screen_pos()
        local col = t.youtube and f.youtube_color or f.link_color
        ui.text_colored(SUI.c(col), label)
        local hov = ui.is_item_hovered()
        ui.draw_list("window"):line(x, y + fs, x + tw, y + fs, SUI.c(hov and 0xffffffff or col), 1)
        if hov then
          ui.tooltip(t.url .. "\n" .. (ui.open_url and "Click to open it in your browser." or "Click to copy it (Ctrl+C)."))
        end
        if ui.is_item_clicked(0) then got = { url = t.url } end
      else
        ui.text_colored(SUI.c(color), label)
        if f.click_copy and ui.is_item_clicked(0) then got = got or "copy" end
      end
      fresh = false
    end
  end
  return got
end
