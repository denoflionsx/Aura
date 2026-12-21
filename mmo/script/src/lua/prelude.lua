-- The API's Lua side (7h): argument checks and handles over the host's primitives (P), so the
-- host's functions take plain numbers and strings and never raise. Run once per state.
local P = ...
local type, error, rawget, rawlen, next, pairs, pcall, setmetatable, getmetatable, tostring, tonumber, ipairs, math, string, table, utf8 =
    type, error, rawget, rawlen, next, pairs, pcall, setmetatable, getmetatable, tostring, tonumber, ipairs, math, string, table, utf8

local BODIES = { "ctu1body", "cbu3body", "cbu4body", "cbu2body", "chb2body", "cla1body", "cbu1body", "ctu3body", "cha1body",
    "cwm3body", "cwm1body", "ctu2body", "cbu5body", "cla2body", "cha2body", "chb1body", "cwm4body", "cwm2body" }
-- The towns' shopkeepers, which no player is; the Administrator has the first one's.
local SHOPS = { ctr1 = 200, ctr2 = 201, ctr3 = 202, ctr4 = 203, administrator = 200 }
local ANIMS = { idle = 0, walk = 1, run = 2 }
local WALK, RUN = 150, 400

local function pos(p, what)
    if type(p) ~= "table" then error(what .. ": a position is {x, y, z}", 3) end
    local x, y, z = rawget(p, 1), rawget(p, 2), rawget(p, 3)
    if type(x) ~= "number" or type(y) ~= "number" or type(z) ~= "number" then error(what .. ": a position is {x, y, z}", 3) end
    if not (x > -1e6 and x < 1e6 and y > -1e6 and y < 1e6 and z > -1e6 and z < 1e6) then error(what .. ": a position out of range", 3) end
    return x, y, z
end

local function anim(name, what)
    local a = ANIMS[name]
    if not a then error(what .. ": an animation is idle, walk or run", 3) end
    return a
end

-- ---- NPCs (7h2) ----
local handles = {} -- id -> handle, until removed (a talk finds its on_talk: 7h3)
local Npc = {}
local NpcMeta = { __index = Npc, __metatable = "imoq.npc" }

local function live(npc, what)
    if getmetatable(npc) ~= "imoq.npc" or handles[rawget(npc, "id")] ~= npc then error(what .. ": that NPC was removed", 3) end
    return rawget(npc, "id")
end

function Npc.move_to(npc, p, speed)
    local id = live(npc, "move_to")
    local x, y, z = pos(p, "move_to")
    local s = WALK
    if speed == "run" then s = RUN
    elseif type(speed) == "number" then s = math.max(1, math.min(2000, speed))
    elseif speed ~= nil and speed ~= "walk" then error("move_to: a speed is a number, \"walk\" or \"run\"", 2) end
    P.npc_motion(id, x, y, z, s)
end

function Npc.face(npc, deg)
    local id = live(npc, "face")
    if type(deg) ~= "number" then error("face: degrees", 2) end
    P.npc_face(id, math.fmod(deg, 360) * math.pi / 180)
end

function Npc.anim(npc, name)
    P.npc_act(live(npc, "anim"), anim(name, "anim"))
end

function Npc.position(npc)
    return P.npc_where(live(npc, "position"))
end

function Npc.remove(npc)
    local id = live(npc, "remove")
    handles[id] = nil
    P.npc_remove(id)
end

-- spawn_npc{ body = 0-17 or "cbu4body", name = "...", town = 0-4, pos = {x, y, z}, facing =
-- degrees, anim = "idle" }: a character in a town, drawn by every player's game there.
function spawn_npc(t)
    if type(t) ~= "table" then error("spawn_npc{ body =, name =, town =, pos = }", 2) end
    local body = t.body
    if type(body) == "string" then
        for i, b in ipairs(BODIES) do if b == body then body = i - 1 end end
        body = SHOPS[body] or body
    end
    if math.type(body) ~= "integer" or body < 0 or body > 17 and (body < 200 or body > 203) then error("spawn_npc: body is 0-17, a body file's name (cbu4body), 'administrator' or 'ctr1' to 'ctr4'", 2) end
    local name = t.name == nil and "NPC" or t.name
    if type(name) ~= "string" and type(name) ~= "number" then error("spawn_npc: a name is text", 2) end
    name = tostring(name)
    if name:find("[^\32-\126]") then error("spawn_npc: a name is printable ASCII (the game's font)", 2) end
    name = name:sub(1, 23)
    local town = t.town == nil and 0 or t.town
    if math.type(town) ~= "integer" or town < 0 or town > 4 then error("spawn_npc: town is 0-4", 2) end
    local x, y, z = pos(t.pos, "spawn_npc")
    local facing = t.facing == nil and 0 or t.facing
    if type(facing) ~= "number" then error("spawn_npc: facing is degrees", 2) end
    local act = t.anim == nil and 0 or anim(t.anim, "spawn_npc")
    local look = 0
    if t.look ~= nil then
        if type(t.look) ~= "string" then error("spawn_npc: a look is a name (looks/NAME.look)", 2) end
        local k, why = P.look(t.look, body)
        if not k then error("spawn_npc: " .. why, 2) end
        look = k
    end
    local id, why = P.npc_new(body, name, town, x, y, z, math.fmod(facing, 360) * math.pi / 180, act, look)
    if not id then error("spawn_npc: " .. why, 2) end
    local h = setmetatable({ id = id, name = name }, NpcMeta)
    handles[id] = h
    return h
end

-- ---- Players (7h5) ----
local players = {} -- peer -> handle, while they're on (one handle a player: scripts may key tables by it)
local Player = {}
local PlayerMeta = { __index = Player, __metatable = "imoq.player" }

local function peer_of(p, what)
    if getmetatable(p) ~= "imoq.player" or players[rawget(p, "peer")] ~= p then error(what .. ": a player (one the scripts were given, still on)", 3) end
    return rawget(p, "peer")
end

-- player:position(): x, y, z where their game last said they were (nil before it has).
function Player.position(p)
    return P.player_where(peer_of(p, "position"))
end

local KINDS = { [0] = "town", "field", "dungeon" }

-- A place as scripts see it: { area = 0 town / 1 field / 2 dungeon, kind =, town = (in towns),
-- zone =, floor =, block = (in dungeons), server = }.
-- (id: the place's number when this server runs it: spawn_enemy's place, server.enemy_kinds)
local function place(area, town, zone, floor, block, server, id)
    local t = { area = area, kind = KINDS[area] or "?", server = server, id = id }
    if area == 0 then t.town = town else
        t.zone = zone
        if area == 2 then t.floor, t.block = floor, block end
    end
    return t
end

local data_of -- (below)
local function player(peer, name)
    local h = players[peer]
    if not h then
        h = setmetatable({ peer = peer, name = name, data = data_of(peer, name) }, PlayerMeta)
        players[peer] = h
    end
    h.name = name -- (another since, if their character was renamed)
    return h
end

-- ---- Their story (7h6): read from the server's copy, never changed ----
local function story_num(p, what, q, a, b)
    local peer = peer_of(p, what)
    if a ~= nil and math.type(a) ~= "integer" then error(what .. ": a number", 3) end
    if b ~= nil and math.type(b) ~= "integer" then error(what .. ": a number", 3) end
    return P.story(peer, q, a or 0, b or 0)
end

-- player:story(): { volume =, clears =, completed = {groups...} } (a copy), nil before the server
-- has their story.
function Player.story(p)
    local v = story_num(p, "story", 1)
    if v == nil then return nil end
    local done = {}
    for i = 1, story_num(p, "story", 8) do done[i] = story_num(p, "story", 9, i) end
    return { volume = v, clears = story_num(p, "story", 2), completed = done }
end

-- player:event_done(group): its complete mark (bit 62); player:event_bit(group, bit) one step.
function Player.event_done(p, g)
    local w = story_num(p, "event_done", 3, g)
    if w == nil then return nil end
    return w ~= 0
end
function Player.event_bit(p, g, bit)
    local w = story_num(p, "event_bit", 4, g, bit)
    if w == nil then return nil end
    return w ~= 0
end
function Player.event_status(p, id) return story_num(p, "event_status", 5, id) end
function Player.keyword_known(p, id)
    local w = story_num(p, "keyword_known", 6, id)
    if w == nil then return nil end
    return w ~= 0
end
function Player.key_item(p, id) return story_num(p, "key_item", 7, id) end

-- ---- Dialogue (7h3) ----
local MAX_TEXT, MAX_ASKS = 600, 1024
local asks, ask_count, next_ask = {}, 0, 1 -- ask id -> { peer =, fn =, player = }

local function text(t, what, max)
    if type(t) == "number" then t = tostring(t) end
    if type(t) ~= "string" then error(what .. ": text", 3) end
    if t:find("[^\n\32-\126]") then error(what .. ": printable ASCII and line breaks (the game's font)", 3) end
    if #t > max then error(what .. ": at most " .. max .. " characters", 3) end
    return t
end

-- npc:say(player, text): a line for that player, from the NPC.
function Npc.say(npc, p, t)
    local id = live(npc, "say")
    local peer = peer_of(p, "say")
    P.dialog(peer, 0, id, rawget(npc, "name"), text(t, "say", MAX_TEXT))
end

-- npc:ask(player, text, {choices}, fn(choice, player)): a question (1 to 3 choices of 15
-- characters); fn runs on their answer (choice from 1, 0 backed out), theirs only, once.
function Npc.ask(npc, p, t, choices, fn)
    local id = live(npc, "ask")
    local peer = peer_of(p, "ask")
    t = text(t, "ask", MAX_TEXT)
    if type(choices) ~= "table" or rawlen(choices) < 1 or rawlen(choices) > 3 then error("ask: 1 to 3 choices", 2) end
    local c = {}
    for i = 1, rawlen(choices) do c[i] = text(rawget(choices, i), "ask", 15) end
    if type(fn) ~= "function" then error("ask: fn(choice, player) is a function", 2) end
    if ask_count >= MAX_ASKS then error("ask: too many questions waiting", 2) end
    while asks[next_ask] do next_ask = next_ask % 65535 + 1 end
    local ask = next_ask
    next_ask = next_ask % 65535 + 1
    asks[ask] = { peer = peer, fn = fn, player = p }
    ask_count = ask_count + 1
    P.dialog(peer, ask, id, rawget(npc, "name"), t, c[1], c[2], c[3])
end

-- ---- Items and shops (7h4) ----
local function item(cat, id, n, what)
    if math.type(cat) ~= "integer" or math.type(id) ~= "integer" or not P.item_ok(cat, id) then
        error(what .. ": no such item (category 0-15, id)", 3)
    end
    n = n == nil and 1 or n
    if math.type(n) ~= "integer" or n < 1 or n > 99 then error(what .. ": a count is 1 to 99", 3) end
    return cat, id, n
end

-- player:give_item(category, id [, n]): into their bag (their game says "Received ...").
function Player.give_item(p, cat, id, n)
    local peer = peer_of(p, "give_item")
    P.give(peer, item(cat, id, n, "give_item"))
end

-- player:take_item(category, id [, n]): true, and taken, only if they carry that many.
function Player.take_item(p, cat, id, n)
    local peer = peer_of(p, "take_item")
    return P.take(peer, item(cat, id, n, "take_item"))
end

-- player:item_count(category, id): how many they carry (nil before their game has said).
function Player.item_count(p, cat, id)
    local peer = peer_of(p, "item_count")
    cat, id = item(cat, id, 1, "item_count")
    return P.count(peer, cat, id)
end

function Player.has_item(p, cat, id, n)
    local peer = peer_of(p, "has_item")
    local c, i, k = item(cat, id, n, "has_item")
    local have = P.count(peer, c, i)
    return have ~= nil and have >= k
end

-- ---- Classes ----
local CLASSES = { [0] = "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster" }
local CLASS_WHY = { "bag", "same", "place", "busy" }
local changes, next_change = {}, 1 -- peer -> { ticket =, fn = }: changes their games haven't answered

-- player:class(): "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm" or
-- "Wavemaster" (nil before their game has said); player:level().
function Player.class(p)
    local c = P.class_level(peer_of(p, "class"))
    return c and CLASSES[c]
end

function Player.level(p)
    local _, n = P.class_level(peer_of(p, "level"))
    return n
end

-- player:set_class(class, fn(ok, why, slots, player)): their game changes their class, in a town.
-- Their weapon, and armour the new class can't wear, go into their bag. fn runs once it's done
-- (ok true) or refused, nothing changed: why "bag" (slots: how many more they must free), "same"
-- (it's their class), "place" (not in a town), "busy" (a trade, or another change). It doesn't
-- run if they leave first.
function Player.set_class(p, class, fn)
    local peer = peer_of(p, "set_class")
    local n
    for i = 0, 5 do
        if class == i or type(class) == "string" and string.lower(class) == string.lower(CLASSES[i]) then n = i end
    end
    if not n then error("set_class: a class is a name (\"Wavemaster\")", 2) end
    if fn ~= nil and type(fn) ~= "function" then error("set_class: fn(ok, why, slots, player) is a function", 2) end
    if changes[peer] then
        if fn then fn(false, "busy", 0, p) end
        return
    end
    changes[peer] = { ticket = next_change, fn = fn }
    P.set_class(peer, n, next_change)
    next_change = next_change % 65535 + 1
end

local SHOPS = { item = 0, equipment = 1, magic = 2 }

-- npc:open_shop(player, "item" | "equipment" | "magic", {{category, id}, ...}): the vendor menu
-- on that NPC with this stock (1 to 24), at the game's prices.
function Npc.open_shop(npc, p, kind, stock)
    local id = live(npc, "open_shop")
    local peer = peer_of(p, "open_shop")
    local k = SHOPS[kind]
    if not k then error("open_shop: a shop is \"item\", \"equipment\" or \"magic\"", 2) end
    if type(stock) ~= "table" or rawlen(stock) < 1 or rawlen(stock) > 24 then error("open_shop: 1 to 24 items", 2) end
    local flat = {}
    for i = 1, rawlen(stock) do
        local e = rawget(stock, i)
        if type(e) ~= "table" then error("open_shop: an item is {category, id}", 2) end
        local c, d = item(rawget(e, 1), rawget(e, 2), 1, "open_shop")
        flat[#flat + 1] = c
        flat[#flat + 1] = d
    end
    P.shop(peer, id, k, table.unpack(flat))
end

-- ---- Players' data (7h4): a table each, kept as JSON (as the engine server's) ----
local MAX_DEPTH, MAX_DATA = 16, 256 * 1024
local datas, written = {}, {} -- file id -> table; -> the text last written

local ESC = { ['"'] = '\\"', ["\\"] = "\\\\", ["\b"] = "\\b", ["\f"] = "\\f", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }
local function quote(v)
    return '"' .. v:gsub('[%c"\\]', function(c) return ESC[c] or ("\\u%04x"):format(c:byte()) end) .. '"'
end

local function encode(v, depth, out, why)
    local t = type(v)
    if t == "boolean" then out[#out + 1] = tostring(v)
    elseif t == "number" then
        if math.type(v) == "integer" then out[#out + 1] = ("%d"):format(v)
        elseif v ~= v or v == math.huge or v == -math.huge then why[1] = "numbers that aren't finite"; return false
        else
            local f = ("%.17g"):format(v)
            out[#out + 1] = f:find("[%.eEn]") and f or f .. ".0"
        end
    elseif t == "string" then
        if not utf8.len(v) then why[1] = "strings that aren't UTF-8"; return false end
        out[#out + 1] = quote(v)
    elseif t == "table" then
        if depth >= MAX_DEPTH then why[1] = "tables deeper than 16"; return false end
        local n, keys, list = rawlen(v), 0, true
        for k in next, v do
            keys = keys + 1
            if math.type(k) ~= "integer" then list = false end
        end
        if n > 0 and list and keys == n then
            out[#out + 1] = "["
            for i = 1, n do
                if i > 1 then out[#out + 1] = "," end
                if not encode(rawget(v, i), depth + 1, out, why) then out[#out + 1] = "null" end
            end
            out[#out + 1] = "]"
        else
            out[#out + 1] = "{"
            local first = true
            for k, x in next, v do
                local tk = type(k)
                if tk == "string" or tk == "number" then
                    local mark = #out
                    out[#out + 1] = (first and "" or ",") .. quote(tostring(k)) .. ":"
                    if encode(x, depth + 1, out, why) then first = false
                    else for i = #out, mark + 1, -1 do out[i] = nil end end
                else
                    why[1] = "keys that aren't strings or numbers"
                end
            end
            out[#out + 1] = "}"
        end
    else
        why[1] = t .. " values"
        return false
    end
    return true
end

local UNESC = { b = "\b", f = "\f", n = "\n", r = "\r", t = "\t", ['"'] = '"', ["\\"] = "\\", ["/"] = "/" }
local function decode(s)
    local pos = 1
    local function ws() pos = s:find("[^ \t\r\n]", pos) or #s + 1 end
    local function str()
        local out = {}
        pos = pos + 1
        while true do
            local a = s:find('["\\]', pos)
            if not a then error("a string doesn't end") end
            out[#out + 1] = s:sub(pos, a - 1)
            if s:byte(a) == 34 then pos = a + 1; break end
            local e = s:sub(a + 1, a + 1)
            if e == "u" then
                local cp = tonumber(s:sub(a + 2, a + 5), 16) or error("a bad \\u")
                pos = a + 6
                if cp >= 0xD800 and cp < 0xDC00 and s:sub(pos, pos + 1) == "\\u" then
                    local lo = tonumber(s:sub(pos + 2, pos + 5), 16)
                    if lo and lo >= 0xDC00 and lo < 0xE000 then
                        cp = 0x10000 + (cp - 0xD800) * 0x400 + (lo - 0xDC00)
                        pos = pos + 6
                    end
                end
                out[#out + 1] = utf8.char(cp)
            else
                out[#out + 1] = UNESC[e] or error("a bad escape")
                pos = a + 2
            end
        end
        return table.concat(out)
    end
    local value
    function value(depth)
        ws()
        local c = s:sub(pos, pos)
        if c == "{" then
            local t = {}
            pos = pos + 1
            ws()
            if s:sub(pos, pos) == "}" then pos = pos + 1; return t end
            while true do
                ws()
                if s:sub(pos, pos) ~= '"' then error("a key isn't a string") end
                local k = str()
                ws()
                if s:sub(pos, pos) ~= ":" then error("no : after a key") end
                pos = pos + 1
                local v = value(depth + 1)
                if depth < MAX_DEPTH then t[k] = v end
                ws()
                local d = s:sub(pos, pos)
                pos = pos + 1
                if d == "}" then return t end
                if d ~= "," then error("no , or } in an object") end
            end
        elseif c == "[" then
            local t = {}
            pos = pos + 1
            ws()
            if s:sub(pos, pos) == "]" then pos = pos + 1; return t end
            while true do
                local v = value(depth + 1)
                if depth < MAX_DEPTH then t[#t + 1] = v end
                ws()
                local d = s:sub(pos, pos)
                pos = pos + 1
                if d == "]" then return t end
                if d ~= "," then error("no , or ] in a list") end
            end
        elseif c == '"' then return str()
        elseif s:find("^true", pos) then pos = pos + 4; return true
        elseif s:find("^false", pos) then pos = pos + 5; return false
        elseif s:find("^null", pos) then pos = pos + 4; return nil
        else
            local num = s:match("^-?%d+%.?%d*[eE]?[-+]?%d*", pos)
            if not num or num == "" then error("unexpected " .. (c == "" and "end" or c)) end
            pos = pos + #num
            return math.tointeger(tonumber(num)) or tonumber(num) or error("a bad number")
        end
    end
    local v = value(0)
    ws()
    if pos <= #s then error("more after the value") end
    return v
end

function data_of(peer, name)
    local id = P.data_id(peer)
    if not id then return nil end
    local t = datas[id]
    if t then return t end
    local textv = P.data_read(id)
    if textv then
        local ok, v = pcall(decode, textv)
        if ok and type(v) == "table" then t = v
        else P.note("the data of " .. name .. " doesn't read (" .. tostring(v) .. "): they start with none") end
        written[id] = textv
    end
    t = t or {}
    datas[id] = t
    return t
end

-- Every player's data (or only `only`'s file) to their files, those whose text changed.
local function save(only)
    for id, t in pairs(datas) do
        if not only or only == id then
            local out, why = {}, {}
            encode(t, 0, out, why)
            local textv = table.concat(out)
            if why[1] then P.note("the data of " .. id .. " has " .. why[1] .. ": left out") end
            if #textv > MAX_DATA then P.note("the data of " .. id .. " is over 256 KB: not saved")
            elseif textv ~= written[id] and P.data_write(id, textv) then written[id] = textv end
        end
    end
end

-- ---- Places this server runs (7h5) ----
local function place_of(id)
    local area, town, zone, floor, block, server = P.place_info(id)
    if area then return place(area, town, zone, floor, block, server, id) end
end

local function place_id(p, what)
    local id = type(p) == "table" and rawget(p, "id") or p
    if math.type(id) ~= "integer" or not P.place_info(id) then error(what .. ": a place this server runs (server.places(), on(\"place\"))", 3) end
    return id
end

-- server.time(): the time in seconds since 1970 (for waits that outlast a restart).
function server.time() return P.time() end

-- server.places(): the fields and floors this server runs now.
function server.places()
    local t = {}
    for i = 1, P.place_count() do t[i] = place_of(P.place_at(i)) end
    return t
end

-- server.enemy_kinds(place): the enemy kinds it has loaded (the only ones spawn_enemy makes).
function server.enemy_kinds(p)
    local id = place_id(p, "enemy_kinds")
    local t = {}
    for i = 1, P.kind_count(id) do t[i] = P.kind_at(id, i) end
    return t
end

-- spawn_enemy{ place = p, kind = N, pos = {x, y, z} }: an enemy of a loaded kind there (on the
-- ground), run by the server and seen by its players; true if made (at most 64 a place).
function spawn_enemy(t)
    if type(t) ~= "table" then error("spawn_enemy{ place =, kind =, pos = }", 2) end
    local id = place_id(t.place, "spawn_enemy")
    if math.type(t.kind) ~= "integer" then error("spawn_enemy: kind is an enemy kind's number (server.enemy_kinds(place))", 2) end
    local x, y, z = pos(t.pos, "spawn_enemy")
    local ok, why = P.spawn(id, t.kind, x, y, z)
    if ok == nil then error("spawn_enemy: " .. why, 2) end
    return ok
end

-- what the host calls (kept in its registry)
return {
    npc = function(id) return handles[id] end,
    -- fn(player [, place]) for join, leave and enter; a player who left has no handle after
    player_event = function(fn, peer, name, left, area, town, zone, floor, block, server, id)
        local h = player(peer, name)
        if left then
            players[peer] = nil
            changes[peer] = nil
            for ask, a in pairs(asks) do
                if a.peer == peer then asks[ask] = nil; ask_count = ask_count - 1 end
            end
            local id = P.data_id(peer)
            if id then save(id) end -- (what the scripts keep of them, written as they go)
        end
        if area then return fn(h, place(area, town, zone, floor, block, server, id)) end
        return fn(h)
    end,
    -- a talk to an NPC (the host checked they're by it): its on_talk, if it has one
    talk = function(peer, name, id)
        local npc = handles[id]
        local f = npc and rawget(npc, "on_talk")
        if type(f) == "function" then return f(player(peer, name)) end
    end,
    -- fn(player, npc) for on("talk")
    player_npc_event = function(fn, peer, name, id)
        local npc = handles[id]
        if npc then return fn(player(peer, name), npc) end
    end,
    answer = function(peer, ask, choice)
        local a = asks[ask]
        if not a or a.peer ~= peer then return end
        asks[ask] = nil
        ask_count = ask_count - 1
        return a.fn(choice, players[peer] or a.player)
    end,
    class_answer = function(peer, ticket, result, need)
        local c = changes[peer]
        if not c or c.ticket ~= ticket then return end
        changes[peer] = nil
        if c.fn then return c.fn(result == 0, CLASS_WHY[result], need, players[peer]) end
    end,
    save = save,
    place_event = function(fn, id) local p = place_of(id) if p then return fn(p) end end,
    -- fn(kind, player or nil, pos, place) for on("kill")
    kill_event = function(fn, id, kind, peer, name, x, y, z)
        local who = peer and players[peer] and player(peer, name) or nil
        return fn(kind, who, { x, y, z }, place_of(id))
    end,
    -- (tests)
    encode = function(v) local out, why = {}, {} encode(v, 0, out, why) return table.concat(out), why[1] end,
    decode = decode,
}
