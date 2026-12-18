// See scripts.h. Milestone 1 of docs/server-scripting.md: the Lua host, its sandbox and the
// scripts' first functions (log, on, every, cancel, server.role, server.time).
//
// The sandbox: only Lua's base (less dofile, loadfile, collectgarbage and binary chunks: `load`
// takes text only), string (less dump), table, math, utf8 and coroutine libraries are opened; io,
// os, debug and package aren't, so a script reaches nothing outside its state but the functions
// below. Each call into the scripts (a file's body, an event's handler, a timer, a console line)
// has an instruction budget, checked every 1000 instructions, and the state has a memory cap (its
// allocator refuses past it: an out-of-memory error that ends that call). An error ends only the
// call it happened in, logged with its place.
#include "net/scripts.h"
#include "net/online.h"

#include "assets/json.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/looks.h"
#endif
#include "net/looks.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#ifdef IMOQ_HAVE_LUA
extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}
#endif

namespace fs = std::filesystem;

extern "C" int PC_NetItemValid(int category, int id); // port/game/net_valid.cpp
extern "C" int PC_ServerEnemyKinds(int* kinds, int max); // port/game/server_world.cpp
extern "C" int PC_ServerSpawnEnemy(int kind, const float* pos);

namespace scripts {

namespace {

std::function<void(const std::string&)> g_sink;
std::mutex g_req_m;
bool g_reload = false;
std::deque<std::string> g_evals;

void say(const std::string& line)
{
    if (g_sink) {
        g_sink(line);
    }
    else {
        ps2_log("[script] %s", line.c_str());
    }
}

#ifdef IMOQ_HAVE_LUA

using Clock = std::chrono::steady_clock;

long long budget_setting()
{
    static const long long b = [] {
        const char* e = std::getenv("IMOQ_SCRIPT_BUDGET"); // (instructions a call may take)
        long long v = e ? std::atoll(e) : 0;
        return v > 0 ? v : 20000000LL;
    }();
    return b;
}

size_t memory_setting()
{
    static const size_t m = [] {
        const char* e = std::getenv("IMOQ_SCRIPT_MEMORY"); // (MB the scripts may hold)
        long v = e ? std::atol(e) : 0;
        return static_cast<size_t>(v > 0 ? v : 64) << 20;
    }();
    return m;
}

struct Timer {
    int id;
    double every; // seconds
    Clock::time_point next;
    int ref;      // the function, in the registry
    int strikes = 0; // its calls in a row that ran out of budget (two: cancelled, it would stall the server)
};

// A script NPC (milestone 2): what players' games were last sent, and when (its motion runs from
// then: online.cpp npc_now does the same on their side).
struct Npc {
    online::ScriptNpc n;
    Clock::time_point at;
    int handle = LUA_NOREF; // its handle table, in the registry (npc.on_talk)
};

// A question waiting for a player's answer (milestone 3).
struct Ask {
    int peer;
    uint16_t npc;
    int fn; // the callback, in the registry
};

// Tests: where lines and questions go instead of the players' games.
std::function<void(int, uint16_t, const std::string&, const std::vector<std::string>&)> g_dialog_sink;
// ... and item and shop orders (as text: "give 5 10 3 2", "shop 5 1 0 10:3 10:4").
std::function<void(const std::string&)> g_order_sink;
fs::path g_data_dir; // players' data (milestone 4), set_data_dir

// An instance's enemies that died (milestone 5), for the next frame's on("kill").
struct Kill {
    int kind, peer;
    float pos[3];
};
std::vector<Kill> g_kills;
// Tests: the instance's place and its loaded kinds, and where its spawns go, instead of the game's.
bool g_test_place = false;
int g_test_place_v[5];
std::function<int(int, const float*)> g_spawn_sink;

struct State {
    std::map<uint16_t, Npc> npcs;
    uint16_t next_npc = 1;
    std::map<uint16_t, Ask> asks;
    uint16_t next_ask = 1;
    lua_State* L = nullptr;
    size_t bytes = 0, cap = 0;
    long long left = 0; // the call's instructions left
    bool over = false;  // the budget ran out in this call
    std::string role;
    fs::path dir;
    Clock::time_point started;
    std::vector<std::pair<std::string, int>> handlers; // event, function ref (in registration order)
    std::vector<Timer> timers;
    int next_timer = 1;
    std::map<std::string, int> data; // character name -> their player.data table, in the registry
    std::map<std::string, std::string> written; // character name -> the text last in their file (save_data)
    Clock::time_point saved;
    std::map<std::string, std::pair<int, int>> looks; // NPC looks offered (milestone 6): name -> (number + 1, body)
    int place[5] = { -9, -9, -9, -9, -9 }; // an instance: the place it was last told it runs (on("place"))
    int spawned = 0;                        // ... and the enemies its scripts made there
};
State* g_state = nullptr;

void* alloc(void* ud, void* ptr, size_t osize, size_t nsize)
{
    State* s = static_cast<State*>(ud);
    size_t old = ptr ? osize : 0;
    if (nsize == 0) {
        std::free(ptr);
        s->bytes -= old;
        return nullptr;
    }
    if (nsize > old && s->bytes - old + nsize > s->cap) {
        return nullptr; // (Lua raises "not enough memory" in the call that asked)
    }
    void* p = std::realloc(ptr, nsize);
    if (p) {
        s->bytes = s->bytes - old + nsize;
    }
    return p;
}

void hook(lua_State* L, lua_Debug*)
{
    State* s = g_state;
    if (!s) {
        return;
    }
    s->left -= 1000;
    if (s->left <= 0) {
        s->over = true;
        char n[32];
        std::snprintf(n, sizeof n, "%lld", budget_setting()); // (lua_pushfstring has no %lld)
        luaL_error(L, "took too long (over %s instructions in one call)", n);
    }
}

// A protected call with the budget: nargs below the function on the stack, nresults kept on
// success; on error the message is logged with `what` and false returned (the stack as before).
bool call(State& s, int nargs, int nresults, const std::string& what)
{
    s.left = budget_setting();
    s.over = false;
    lua_sethook(s.L, hook, LUA_MASKCOUNT, 1000);
    int r = lua_pcall(s.L, nargs, nresults, 0);
    lua_sethook(s.L, nullptr, 0, 0);
    if (r != LUA_OK) {
        const char* m = lua_tostring(s.L, -1);
        say(what + ": " + (m ? m : "an error"));
        lua_pop(s.L, 1);
        return false;
    }
    return true;
}

State& state_of(lua_State* L)
{
    return *static_cast<State*>(*static_cast<State**>(lua_getextraspace(L)));
}

std::string args_text(lua_State* L)
{
    std::string out;
    int n = lua_gettop(L);
    for (int i = 1; i <= n; i++) {
        size_t len = 0;
        const char* t = luaL_tolstring(L, i, &len);
        out += (i > 1 ? "\t" : "") + std::string(t, len);
        lua_pop(L, 1);
    }
    return out;
}

// log(...) and print(...): a line in the server's log, with the script's place.
int l_log(lua_State* L)
{
    std::string text = args_text(L);
    lua_Debug ar;
    std::string where;
    if (lua_getstack(L, 1, &ar) && lua_getinfo(L, "Sl", &ar) && ar.currentline > 0) {
        where = std::string(ar.short_src) + ":" + std::to_string(ar.currentline) + ": ";
    }
    if (text.size() > 2000) {
        text.resize(2000);
        text += " ...";
    }
    say(where + text);
    return 0;
}

// on(event, fn): fn runs when the event happens (several may be registered for one).
int l_on(lua_State* L)
{
    const char* ev = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    State& s = state_of(L);
    if (s.handlers.size() >= 4096) {
        return luaL_error(L, "too many handlers");
    }
    lua_pushvalue(L, 2);
    s.handlers.push_back({ ev, luaL_ref(L, LUA_REGISTRYINDEX) });
    return 0;
}

// every(seconds, fn): fn runs every so many seconds (at least 0.05); returns an id for cancel.
int l_every(lua_State* L)
{
    double secs = luaL_checknumber(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    State& s = state_of(L);
    if (s.timers.size() >= 1024) {
        return luaL_error(L, "too many timers");
    }
    secs = std::max(secs, 0.05);
    lua_pushvalue(L, 2);
    Timer t { s.next_timer++, secs, Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(secs)), luaL_ref(L, LUA_REGISTRYINDEX) };
    s.timers.push_back(t);
    lua_pushinteger(L, t.id);
    return 1;
}

int l_cancel(lua_State* L)
{
    lua_Integer id = luaL_checkinteger(L, 1);
    State& s = state_of(L);
    for (auto it = s.timers.begin(); it != s.timers.end(); ++it) {
        if (it->id == id) {
            luaL_unref(L, LUA_REGISTRYINDEX, it->ref);
            s.timers.erase(it);
            lua_pushboolean(L, 1);
            return 1;
        }
    }
    lua_pushboolean(L, 0);
    return 1;
}

int l_role(lua_State* L)
{
    lua_pushstring(L, state_of(L).role.c_str());
    return 1;
}

int l_time(lua_State* L)
{
    lua_pushnumber(L, std::chrono::duration<double>(Clock::now() - state_of(L).started).count());
    return 1;
}

// load(text [, name [, mode [, env]]]): Lua's, text only (bytecode isn't checked by Lua: it
// could do anything to the state), from a string only.
int l_load(lua_State* L)
{
    size_t len = 0;
    const char* text = luaL_checklstring(L, 1, &len);
    const char* name = luaL_optstring(L, 2, "=(load)");
    int env = !lua_isnone(L, 4) ? 4 : 0;
    int r = luaL_loadbufferx(L, text, len, name, "t");
    if (r != LUA_OK) {
        lua_pushnil(L);
        lua_insert(L, -2);
        return 2;
    }
    if (env) {
        lua_pushvalue(L, env);
        if (!lua_setupvalue(L, -2, 1)) {
            lua_pop(L, 1);
        }
    }
    return 1;
}

// ---- Script NPCs (milestone 2) ----

const char* const kBodyNames[18] = {
    "ctu1body", "cbu3body", "cbu4body", "cbu2body", "chb2body", "cla1body", "cbu1body", "ctu3body", "cha1body",
    "cwm3body", "cwm1body", "ctu2body", "cbu5body", "cla2body", "cha2body", "chb1body", "cwm4body", "cwm2body",
};
constexpr float kWalk = 150.0f, kRun = 400.0f; // units a second
constexpr size_t kMaxNpcs = 64;

// Where it is now along its motion (as players' games work it out).
void npc_pos(const Npc& c, float* out)
{
    const online::ScriptNpc& n = c.n;
    float d[3] = { n.target[0] - n.pos[0], n.target[1] - n.pos[1], n.target[2] - n.pos[2] };
    float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float go = static_cast<float>(n.speed * std::chrono::duration<double>(Clock::now() - c.at).count());
    float f = len < 0.001f || n.speed <= 0 || go >= len ? 1.0f : go / len;
    for (int k = 0; k < 3; k++) {
        out[k] = n.pos[k] + d[k] * f;
    }
}

Npc* npc_of(lua_State* L, int idx)
{
    luaL_checktype(L, idx, LUA_TTABLE);
    lua_getfield(L, idx, "id");
    lua_Integer id = lua_tointeger(L, -1);
    lua_pop(L, 1);
    State& s = state_of(L);
    auto it = s.npcs.find(static_cast<uint16_t>(id));
    if (it == s.npcs.end()) {
        luaL_error(L, "that NPC was removed");
    }
    return &it->second;
}

void npc_send(Npc& c)
{
    c.at = Clock::now();
    online::npc_put(c.n);
}

void read_pos(lua_State* L, int idx, float* out)
{
    luaL_checktype(L, idx, LUA_TTABLE);
    for (int k = 0; k < 3; k++) {
        lua_rawgeti(L, idx, k + 1);
        if (!lua_isnumber(L, -1)) {
            luaL_error(L, "a position is {x, y, z}");
        }
        double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!(v > -1e6 && v < 1e6)) {
            luaL_error(L, "a position out of range");
        }
        out[k] = static_cast<float>(v);
    }
}

int anim_of(lua_State* L, const char* name)
{
    if (!std::strcmp(name, "idle")) {
        return 0;
    }
    if (!std::strcmp(name, "walk")) {
        return 1;
    }
    if (!std::strcmp(name, "run")) {
        return 2;
    }
    return luaL_error(L, "an animation is idle, walk or run");
}

// npc:move_to({x, y, z} [, speed or "walk" / "run"]): heads there from where it is now.
int l_npc_move_to(lua_State* L)
{
    Npc* c = npc_of(L, 1);
    float to[3];
    read_pos(L, 2, to);
    float speed = kWalk;
    if (lua_type(L, 3) == LUA_TSTRING) {
        speed = std::strcmp(lua_tostring(L, 3), "run") == 0 ? kRun : kWalk;
    }
    else if (!lua_isnoneornil(L, 3)) {
        speed = static_cast<float>(std::clamp(luaL_checknumber(L, 3), 1.0, 2000.0));
    }
    float now[3];
    npc_pos(*c, now);
    for (int k = 0; k < 3; k++) {
        c->n.pos[k] = now[k];
        c->n.target[k] = to[k];
    }
    float dx = to[0] - now[0], dy = to[1] - now[1];
    if (dx * dx + dy * dy > 0.0001f) {
        c->n.dir = std::atan2(dx, -dy); // (it keeps facing its way when it arrives)
    }
    c->n.speed = speed;
    npc_send(*c);
    return 0;
}

int l_npc_face(lua_State* L)
{
    Npc* c = npc_of(L, 1);
    double deg = luaL_checknumber(L, 2);
    float now[3];
    npc_pos(*c, now); // (it stops where it is)
    for (int k = 0; k < 3; k++) {
        c->n.pos[k] = c->n.target[k] = now[k];
    }
    c->n.dir = static_cast<float>(std::fmod(deg, 360.0) * 3.14159265358979 / 180.0);
    npc_send(*c);
    return 0;
}

int l_npc_anim(lua_State* L)
{
    Npc* c = npc_of(L, 1);
    c->n.act = anim_of(L, luaL_checkstring(L, 2));
    float now[3];
    npc_pos(*c, now);
    for (int k = 0; k < 3; k++) {
        c->n.pos[k] = now[k];
    }
    npc_send(*c);
    return 0;
}

int l_npc_position(lua_State* L)
{
    Npc* c = npc_of(L, 1);
    float now[3];
    npc_pos(*c, now);
    for (int k = 0; k < 3; k++) {
        lua_pushnumber(L, now[k]);
    }
    return 3;
}

int l_npc_remove(lua_State* L)
{
    Npc* c = npc_of(L, 1);
    uint16_t id = c->n.id;
    luaL_unref(L, LUA_REGISTRYINDEX, c->handle);
    state_of(L).npcs.erase(id);
    online::npc_remove(id);
    return 0;
}

// A look of the server's own for its NPCs (milestone 6): <content>/looks/<name>.ccs, a body file as
// a mod would have it (models, textures and palettes edited on body's), offered to players' games
// as shared looks are, which rebuild it on their own data. Its number + 1 (ScriptNpc::look).
constexpr size_t kMaxLookFile = 4u << 20;
int npc_look(lua_State* L, State& s, const std::string& name, int body)
{
    auto it = s.looks.find(name);
    if (it != s.looks.end()) {
        if (it->second.second != body) {
            luaL_error(L, "spawn_npc: the look %s is on another body", name.c_str());
        }
        return it->second.first;
    }
    if (name.empty() || name.size() > 40 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos) {
        luaL_error(L, "spawn_npc: a look's name is letters, digits, - and _ (looks/NAME.ccs)");
    }
    if (s.looks.size() >= 24) {
        luaL_error(L, "spawn_npc: at most 24 looks");
    }
#ifdef IMOQ_HAVE_ASSETS
    fs::path f = s.dir / "looks" / (name + ".ccs");
    std::error_code ec;
    if (!fs::is_regular_file(f, ec) || fs::file_size(f, ec) > kMaxLookFile) {
        luaL_error(L, "spawn_npc: no look %s (looks/%s.ccs, at most 4 MB)", name.c_str(), name.c_str());
    }
    std::ifstream in(f, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
    assets::looks::Item item;
    std::string why;
    if (!assets::looks::body_look(body, bytes, &item, &why)) {
        luaL_error(L, "spawn_npc: the look %s can't be worn: %s", name.c_str(), why.c_str());
    }
    int key = static_cast<int>(s.looks.size());
    if (!online::looks::set_npc_look(key, body, item.blob)) {
        luaL_error(L, "spawn_npc: the look %s couldn't be offered", name.c_str());
    }
    s.looks[name] = { key + 1, body };
    say("NPC look " + name + ": " + item.what + " (" + std::to_string((item.blob.size() + 1023) / 1024) + " KB)");
    return key + 1;
#else
    luaL_error(L, "spawn_npc: this build can't read looks");
    return 0;
#endif
}

// spawn_npc{ body = 0-17 or "cbu4body", name = "...", town = 0-4, pos = {x, y, z}, facing =
// degrees, anim = "idle" }: a character in a town, drawn by every player's game there.
int l_spawn_npc(lua_State* L)
{
    State& s = state_of(L);
    if (s.role == "instance") {
        return luaL_error(L, "spawn_npc: towns are the hub's (an instance runs a field)");
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    if (s.npcs.size() >= kMaxNpcs) {
        return luaL_error(L, "spawn_npc: at most %d NPCs", static_cast<int>(kMaxNpcs));
    }
    Npc c;
    lua_getfield(L, 1, "body");
    if (lua_type(L, -1) == LUA_TSTRING) {
        const char* b = lua_tostring(L, -1);
        c.n.body = -1;
        for (int i = 0; i < 18; i++) {
            if (!std::strcmp(b, kBodyNames[i])) {
                c.n.body = i;
            }
        }
    }
    else {
        c.n.body = lua_isinteger(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : -1;
    }
    lua_pop(L, 1);
    if (c.n.body < 0 || c.n.body >= 18) {
        return luaL_error(L, "spawn_npc: body is 0-17 or a body file's name (cbu4body)");
    }
    lua_getfield(L, 1, "name");
    const char* name = lua_isstring(L, -1) ? lua_tostring(L, -1) : "NPC";
    for (const char* p = name; *p; p++) {
        if (*p < 32 || *p > 126) {
            return luaL_error(L, "spawn_npc: a name is printable ASCII (the game's font)");
        }
    }
    c.n.name = std::string(name).substr(0, 23);
    lua_pop(L, 1);
    lua_getfield(L, 1, "town");
    lua_Integer town = lua_isinteger(L, -1) ? lua_tointeger(L, -1) : 0;
    lua_pop(L, 1);
    if (town < 0 || town > 4) {
        return luaL_error(L, "spawn_npc: town is 0-4");
    }
    c.n.town = static_cast<int>(town);
    lua_getfield(L, 1, "pos");
    read_pos(L, -1, c.n.pos);
    lua_pop(L, 1);
    for (int k = 0; k < 3; k++) {
        c.n.target[k] = c.n.pos[k];
    }
    lua_getfield(L, 1, "facing");
    c.n.dir = static_cast<float>(std::fmod(luaL_optnumber(L, -1, 0.0), 360.0) * 3.14159265358979 / 180.0);
    lua_pop(L, 1);
    lua_getfield(L, 1, "anim");
    c.n.act = lua_isstring(L, -1) ? anim_of(L, lua_tostring(L, -1)) : 0;
    lua_pop(L, 1);
    lua_getfield(L, 1, "look");
    if (!lua_isnil(L, -1)) {
        c.n.look = npc_look(L, s, luaL_checkstring(L, -1), c.n.body);
    }
    lua_pop(L, 1);
    while (s.npcs.count(s.next_npc) || s.next_npc == 0) {
        s.next_npc++;
    }
    c.n.id = s.next_npc++;
    Npc& kept = s.npcs[c.n.id] = c;
    npc_send(kept);
    // The handle: { id = N, name = "..." } with the NPC methods; kept in the registry, so a talk
    // finds its on_talk.
    lua_newtable(L);
    lua_pushinteger(L, kept.n.id);
    lua_setfield(L, -2, "id");
    lua_pushstring(L, kept.n.name.c_str());
    lua_setfield(L, -2, "name");
    luaL_setmetatable(L, "imoq.npc");
    lua_pushvalue(L, -1);
    kept.handle = luaL_ref(L, LUA_REGISTRYINDEX);
    return 1;
}

// ---- Dialogue (milestone 3) ----

constexpr size_t kMaxText = 600, kMaxAsks = 1024;
constexpr float kTalkReach = 400.0f; // units from the NPC a talk counts from

void push_data(lua_State* L, const std::string& name);

// A player's handle: { peer = N, name = "...", data = {...} }.
void push_player(lua_State* L, int peer, const std::string& name)
{
    lua_newtable(L);
    lua_pushinteger(L, peer);
    lua_setfield(L, -2, "peer");
    lua_pushstring(L, name.c_str());
    lua_setfield(L, -2, "name");
    if (!name.empty()) {
        push_data(L, name);
        lua_setfield(L, -2, "data");
    }
    luaL_setmetatable(L, "imoq.player");
}

// A player handle's peer (a table with the player metatable: one the scripts were given).
int player_peer(lua_State* L, int idx)
{
    if (!lua_istable(L, idx) || !lua_getmetatable(L, idx)) {
        return luaL_argerror(L, idx, "a player");
    }
    luaL_getmetatable(L, "imoq.player");
    bool same = lua_rawequal(L, -1, -2);
    lua_pop(L, 2);
    if (!same) {
        return luaL_argerror(L, idx, "a player");
    }
    lua_getfield(L, idx, "peer");
    int peer = static_cast<int>(lua_tointeger(L, -1));
    lua_pop(L, 1);
    return peer;
}

std::string text_of(lua_State* L, int idx)
{
    size_t len = 0;
    const char* t = luaL_checklstring(L, idx, &len);
    if (len > kMaxText) {
        luaL_error(L, "a line is at most %d characters", static_cast<int>(kMaxText));
    }
    for (size_t i = 0; i < len; i++) {
        if ((t[i] < 32 || t[i] > 126) && t[i] != '\n') {
            luaL_error(L, "a line is printable ASCII (the game's font) and line breaks");
        }
    }
    return std::string(t, len);
}

void send_dialog(int peer, uint16_t ask, const Npc& c, const std::string& text, const std::vector<std::string>& choices)
{
    if (g_dialog_sink) {
        g_dialog_sink(peer, ask, text, choices);
        return;
    }
    online::dialog_send(peer, ask, c.n.id, c.n.name, text, choices);
}

// npc:say(player, text): a line in the player's game's window, as the NPC's.
int l_npc_say(lua_State* L)
{
    Npc* c = npc_of(L, 1);
    int peer = player_peer(L, 2);
    send_dialog(peer, 0, *c, text_of(L, 3), {});
    return 0;
}

// npc:ask(player, text, {choices}, fn): a question (at most 3 choices of 15 characters);
// fn(choice, player) when they answer (choice from 1, 0 if they backed out).
int l_npc_ask(lua_State* L)
{
    Npc* c = npc_of(L, 1);
    int peer = player_peer(L, 2);
    std::string text = text_of(L, 3);
    luaL_checktype(L, 4, LUA_TTABLE);
    luaL_checktype(L, 5, LUA_TFUNCTION);
    std::vector<std::string> choices;
    lua_Integer n = luaL_len(L, 4);
    if (n < 1 || n > 3) {
        return luaL_error(L, "ask: 1 to 3 choices");
    }
    for (lua_Integer i = 1; i <= n; i++) {
        lua_rawgeti(L, 4, i);
        size_t len = 0;
        const char* t = lua_tolstring(L, -1, &len);
        if (!t || len < 1 || len > 15) {
            return luaL_error(L, "ask: a choice is 1 to 15 characters");
        }
        for (size_t k = 0; k < len; k++) {
            if (t[k] < 32 || t[k] > 126) {
                return luaL_error(L, "ask: a choice is printable ASCII");
            }
        }
        choices.emplace_back(t, len);
        lua_pop(L, 1);
    }
    State& s = state_of(L);
    if (s.asks.size() >= kMaxAsks) {
        return luaL_error(L, "ask: too many questions waiting");
    }
    while (s.asks.count(s.next_ask) || s.next_ask == 0) {
        s.next_ask++;
    }
    uint16_t id = s.next_ask++;
    lua_pushvalue(L, 5);
    s.asks[id] = { peer, c->n.id, luaL_ref(L, LUA_REGISTRYINDEX) };
    send_dialog(peer, id, *c, text, choices);
    return 0;
}

void open_dialog(lua_State* L)
{
    luaL_newmetatable(L, "imoq.player");
    lua_pushliteral(L, "imoq.player");
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    luaL_getmetatable(L, "imoq.npc");
    lua_getfield(L, -1, "__index");
    lua_pushcfunction(L, l_npc_say);
    lua_setfield(L, -2, "say");
    lua_pushcfunction(L, l_npc_ask);
    lua_setfield(L, -2, "ask");
    lua_pop(L, 2);
}

// A player talked to an NPC: its on_talk(player), then every on("talk", fn(player, npc)) -- if
// they're in its town and within reach of it.
void talk(State& s, int peer, uint16_t id, const std::string& name, int area, int town, const float* pos)
{
    auto it = s.npcs.find(id);
    if (it == s.npcs.end()) {
        return;
    }
    float at[3];
    npc_pos(it->second, at);
    float dx = pos[0] - at[0], dy = pos[1] - at[1];
    if (area != 0 || town != it->second.n.town || dx * dx + dy * dy > kTalkReach * kTalkReach) {
        say(name + " talked to " + it->second.n.name + " from too far: left unanswered");
        return;
    }
    int handle = it->second.handle;
    lua_rawgeti(s.L, LUA_REGISTRYINDEX, handle);
    lua_getfield(s.L, -1, "on_talk");
    if (lua_isfunction(s.L, -1)) {
        push_player(s.L, peer, name);
        call(s, 1, 0, it->second.n.name + ".on_talk");
    }
    else {
        lua_pop(s.L, 1);
    }
    lua_pop(s.L, 1);
    for (const auto& [ev, ref] : std::vector<std::pair<std::string, int>>(s.handlers)) {
        if (ev == "talk") {
            lua_rawgeti(s.L, LUA_REGISTRYINDEX, ref);
            push_player(s.L, peer, name);
            lua_rawgeti(s.L, LUA_REGISTRYINDEX, handle);
            call(s, 2, 0, "on(\"talk\")");
        }
    }
}

// A player answered a question: its fn(choice, player) (only theirs: an answer for another's
// question is ignored).
void answer(State& s, int peer, uint16_t ask, int choice, const std::string& name)
{
    auto it = s.asks.find(ask);
    if (it == s.asks.end() || it->second.peer != peer) {
        return;
    }
    int fn = it->second.fn;
    s.asks.erase(it);
    lua_rawgeti(s.L, LUA_REGISTRYINDEX, fn);
    luaL_unref(s.L, LUA_REGISTRYINDEX, fn);
    lua_pushinteger(s.L, std::clamp(choice, 0, 3));
    push_player(s.L, peer, name);
    call(s, 2, 0, "ask's answer");
}

// ---- Items, shops and players' data (milestone 4) ----

constexpr size_t kMaxData = 256 * 1024; // bytes of a player's data file
constexpr int kDataDepth = 16;

// (category, id[, count]) at idx: an item the game knows, 1 to 99 of it.
void item_args(lua_State* L, int idx, int* category, int* id, int* count)
{
    *category = static_cast<int>(luaL_checkinteger(L, idx));
    *id = static_cast<int>(luaL_checkinteger(L, idx + 1));
    *count = static_cast<int>(luaL_optinteger(L, idx + 2, 1));
    if (!PC_NetItemValid(*category, *id)) {
        luaL_error(L, "no item %d:%d (category 0-9 equipment, 10-15 items; ids from 0)", *category, *id);
    }
    if (*count < 1 || *count > 99) {
        luaL_error(L, "a count is 1 to 99");
    }
}

void order(int peer, bool give, int category, int id, int count)
{
    if (g_order_sink) {
        online::item_send(peer, give, category, id, count); // (the mirror kept, no session to send on)
        g_order_sink(std::string(give ? "give " : "take ") + std::to_string(peer) + " " + std::to_string(category) + " " + std::to_string(id) + " " +
            std::to_string(count));
        return;
    }
    online::item_send(peer, give, category, id, count);
}

// player:give_item(category, id[, count]): into their inventory (their game says "Received ...").
int l_give_item(lua_State* L)
{
    int peer = player_peer(L, 1), category, id, count;
    item_args(L, 2, &category, &id, &count);
    order(peer, true, category, id, count);
    return 0;
}

// player:take_item(category, id[, count]): true, and out of their inventory, if they have that
// many (as their game last said); else false and nothing taken.
int l_take_item(lua_State* L)
{
    int peer = player_peer(L, 1), category, id, count;
    item_args(L, 2, &category, &id, &count);
    if (online::item_count(peer, category, id) < count) {
        lua_pushboolean(L, 0);
        return 1;
    }
    order(peer, false, category, id, count);
    lua_pushboolean(L, 1);
    return 1;
}

// player:item_count(category, id): how many they carry; nil before their game has said.
int l_item_count(lua_State* L)
{
    int peer = player_peer(L, 1), category, id, count;
    item_args(L, 2, &category, &id, &count);
    int n = online::item_count(peer, category, id);
    if (n < 0) {
        lua_pushnil(L);
    }
    else {
        lua_pushinteger(L, n);
    }
    return 1;
}

// player:has_item(category, id[, count]): whether they carry at least that many.
int l_has_item(lua_State* L)
{
    int peer = player_peer(L, 1), category, id, count;
    item_args(L, 2, &category, &id, &count);
    lua_pushboolean(L, online::item_count(peer, category, id) >= count);
    return 1;
}

// npc:open_shop(player, kind, {{category, id}, ...}): the vendor menu on the player's game, its
// stock these (1 to 24); kind "item", "equipment" or "magic" (which of the game's menus).
int l_open_shop(lua_State* L)
{
    Npc* c = npc_of(L, 1);
    int peer = player_peer(L, 2);
    static const char* const kinds[] = { "item", "equipment", "magic", nullptr };
    int kind = luaL_checkoption(L, 3, nullptr, kinds);
    luaL_checktype(L, 4, LUA_TTABLE);
    lua_Integer n = luaL_len(L, 4);
    if (n < 1 || n > 24) {
        return luaL_error(L, "open_shop: 1 to 24 items");
    }
    std::vector<std::pair<int, int>> items;
    for (lua_Integer i = 1; i <= n; i++) {
        lua_rawgeti(L, 4, i);
        if (!lua_istable(L, -1)) {
            return luaL_error(L, "open_shop: each item is {category, id}");
        }
        lua_rawgeti(L, -1, 1);
        lua_rawgeti(L, -2, 2);
        int isnum1 = 0, isnum2 = 0;
        int category = static_cast<int>(lua_tointegerx(L, -2, &isnum1)), id = static_cast<int>(lua_tointegerx(L, -1, &isnum2));
        if (!isnum1 || !isnum2 || !PC_NetItemValid(category, id)) {
            return luaL_error(L, "open_shop: item %d isn't one the game knows", static_cast<int>(i));
        }
        items.emplace_back(category, id);
        lua_pop(L, 3);
    }
    if (g_order_sink) {
        std::string t = "shop " + std::to_string(peer) + " " + std::to_string(c->n.id) + " " + std::to_string(kind);
        for (const auto& [category, id] : items) {
            t += " " + std::to_string(category) + ":" + std::to_string(id);
        }
        g_order_sink(t);
        return 0;
    }
    online::shop_send(peer, c->n.id, kind, items);
    return 0;
}

// Players' data: a table per character name, kept between sessions and restarts as JSON in
// <data dir>/players/<name>.json. Strings, numbers, booleans and tables of them (keys strings, or
// 1..n for a list), at most 16 deep and 256 KB.
fs::path data_file(const std::string& name)
{
    std::string f;
    for (unsigned char ch : name) {
        if (std::isalnum(ch) || ch == '-' || ch == '_') {
            f += static_cast<char>(ch);
        }
        else {
            char hex[4];
            std::snprintf(hex, sizeof hex, "%%%02X", ch); // (a name's other characters, kept apart)
            f += hex;
        }
    }
    return g_data_dir / "players" / (f + ".json");
}

void push_json(lua_State* L, const assets::Json& j, int depth)
{
    luaL_checkstack(L, 4, "data");
    switch (j.kind()) {
    case assets::Json::BOOL: lua_pushboolean(L, j.as_bool()); break;
    case assets::Json::INT: lua_pushinteger(L, j.as_int()); break;
    case assets::Json::FLOAT: lua_pushnumber(L, j.as_double()); break;
    case assets::Json::STRING: lua_pushlstring(L, j.str().data(), j.str().size()); break;
    case assets::Json::ARRAY:
        lua_newtable(L);
        if (depth < kDataDepth) {
            for (size_t i = 0; i < j.size(); i++) {
                push_json(L, j[i], depth + 1);
                lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
            }
        }
        break;
    case assets::Json::OBJECT:
        lua_newtable(L);
        if (depth < kDataDepth) {
            for (const auto& [k, v] : j.members()) {
                push_json(L, v, depth + 1);
                lua_setfield(L, -2, k.c_str());
            }
        }
        break;
    default: lua_pushnil(L); break;
    }
}

// The table at idx as JSON (what can't be kept is left out, the reason in *why).
assets::Json to_json(lua_State* L, int idx, int depth, std::string* why)
{
    idx = lua_absindex(L, idx);
    switch (lua_type(L, idx)) {
    case LUA_TBOOLEAN: return assets::Json(lua_toboolean(L, idx) != 0);
    case LUA_TNUMBER:
        if (lua_isinteger(L, idx)) {
            return assets::Json(static_cast<long long>(lua_tointeger(L, idx)));
        }
        return std::isfinite(lua_tonumber(L, idx)) ? assets::Json(lua_tonumber(L, idx)) : assets::Json();
    case LUA_TSTRING: {
        size_t len;
        const char* t = lua_tolstring(L, idx, &len);
        return assets::Json(std::string(t, len));
    }
    case LUA_TTABLE: {
        if (depth >= kDataDepth) {
            *why = "tables deeper than 16";
            return assets::Json();
        }
        luaL_checkstack(L, 4, "data");
        lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, idx));
        bool list = n > 0;
        if (list) { // (a list: keys exactly 1..n)
            lua_Integer keys = 0;
            lua_pushnil(L);
            while (lua_next(L, idx)) {
                lua_pop(L, 1);
                keys++;
                if (!lua_isinteger(L, -1)) {
                    list = false;
                }
            }
            list = list && keys == n;
        }
        if (list) {
            assets::Json a = assets::Json::array();
            for (lua_Integer i = 1; i <= n; i++) {
                lua_rawgeti(L, idx, i);
                a.push(to_json(L, -1, depth + 1, why));
                lua_pop(L, 1);
            }
            return a;
        }
        assets::Json o = assets::Json::object();
        lua_pushnil(L);
        while (lua_next(L, idx)) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                std::string k = lua_tostring(L, -2);
                assets::Json v = to_json(L, -1, depth + 1, why);
                if (!v.is_null()) {
                    o.set(k, std::move(v));
                }
            }
            else if (lua_type(L, -2) == LUA_TNUMBER) {
                lua_pushvalue(L, -2); // (a number key, as text: tostring on a copy keeps lua_next's key)
                std::string k = lua_tostring(L, -1);
                lua_pop(L, 1);
                assets::Json v = to_json(L, -1, depth + 1, why);
                if (!v.is_null()) {
                    o.set(k, std::move(v));
                }
            }
            else {
                *why = "keys that aren't strings or numbers";
            }
            lua_pop(L, 1);
        }
        return o;
    }
    case LUA_TNIL: return assets::Json();
    default: *why = std::string(lua_typename(L, lua_type(L, idx))) + " values"; return assets::Json();
    }
}

// Their table: the one this state has, else read from their file (a new one if there's none).
void push_data(lua_State* L, const std::string& name)
{
    State& s = state_of(L);
    auto it = s.data.find(name);
    if (it != s.data.end()) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, it->second);
        return;
    }
    std::error_code ec;
    fs::path f = data_file(name);
    bool made = false;
    if (!g_data_dir.empty() && fs::is_regular_file(f, ec) && fs::file_size(f, ec) <= kMaxData) {
        std::ifstream in(f, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), {});
        try {
            assets::Json j = assets::parse(text);
            if (j.is_object()) {
                push_json(L, j, 0);
                made = true;
            }
        }
        catch (const std::exception& e) {
            say("the data of " + name + " doesn't read (" + e.what() + "): they start with none");
        }
    }
    if (!made) {
        lua_newtable(L);
    }
    lua_pushvalue(L, -1);
    s.data[name] = luaL_ref(L, LUA_REGISTRYINDEX);
}

// Every player's data this state has (or only `only`'s), to their files (written aside, then moved
// over). A file is written only when its text changed since this state last wrote it: the scripts
// can change a table anywhere, so nothing marks it, but rewriting every player ever seen every 30
// seconds was hundreds of file writes on a long-running hub.
void save_data(State& s, const std::string* only = nullptr)
{
    if (g_data_dir.empty() || s.data.empty()) {
        return;
    }
    std::error_code ec;
    fs::create_directories(g_data_dir / "players", ec);
    for (const auto& [name, ref] : s.data) {
        if (only && name != *only) {
            continue;
        }
        lua_rawgeti(s.L, LUA_REGISTRYINDEX, ref);
        std::string why;
        assets::Json j = lua_istable(s.L, -1) ? to_json(s.L, -1, 0, &why) : assets::Json::object();
        lua_pop(s.L, 1);
        if (!j.is_object()) {
            j = assets::Json::object(); // (a list at the top: kept as an object of its numbers)
        }
        if (!why.empty()) {
            say("the data of " + name + " has " + why + ": those parts aren't kept");
        }
        std::string text = assets::dumps(j);
        if (text.size() > kMaxData) {
            say("the data of " + name + " is over 256 KB: not saved");
            continue;
        }
        auto was = s.written.find(name);
        if (was != s.written.end() && was->second == text) {
            continue;
        }
        fs::path f = data_file(name), tmp = f;
        tmp += ".tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << text;
            if (!out) {
                say("the data of " + name + " couldn't be written to " + tmp.u8string());
                continue;
            }
        }
        fs::rename(tmp, f, ec);
        if (ec) {
            say("the data of " + name + " couldn't be saved: " + ec.message());
            continue;
        }
        s.written[name] = std::move(text);
    }
    if (!only) {
        s.saved = Clock::now();
    }
}

// player:position(): x, y, z where their game last said they were (nil before it has).
int l_player_position(lua_State* L)
{
    int peer = player_peer(L, 1);
    std::string name;
    int area, town;
    float pos[3];
    if (!online::player_place(peer, &name, &area, &town, pos)) {
        lua_pushnil(L);
        return 1;
    }
    for (float v : pos) {
        lua_pushnumber(L, v);
    }
    return 3;
}

void open_items(lua_State* L)
{
    luaL_getmetatable(L, "imoq.player");
    lua_newtable(L);
    static const luaL_Reg methods[] = { { "give_item", l_give_item }, { "take_item", l_take_item }, { "item_count", l_item_count },
        { "has_item", l_has_item }, { "position", l_player_position }, { nullptr, nullptr } };
    luaL_setfuncs(L, methods, 0);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    luaL_getmetatable(L, "imoq.npc");
    lua_getfield(L, -1, "__index");
    lua_pushcfunction(L, l_open_shop);
    lua_setfield(L, -2, "open_shop");
    lua_pop(L, 2);
}

void open_npcs(lua_State* L)
{
    luaL_newmetatable(L, "imoq.npc");
    lua_newtable(L);
    static const luaL_Reg methods[] = { { "move_to", l_npc_move_to }, { "face", l_npc_face }, { "anim", l_npc_anim }, { "position", l_npc_position },
        { "remove", l_npc_remove }, { nullptr, nullptr } };
    luaL_setfuncs(L, methods, 0);
    lua_setfield(L, -2, "__index");
    lua_pushliteral(L, "imoq.npc");
    lua_setfield(L, -2, "__metatable"); // (scripts can't swap the methods out)
    lua_pop(L, 1);
    lua_register(L, "spawn_npc", l_spawn_npc);
}

int l_place(lua_State* L); // (milestone 5, below)
int l_enemy_kinds(lua_State* L);
int l_spawn_enemy(lua_State* L);

void open_sandbox(State& s)
{
    lua_State* L = s.L;
    *static_cast<State**>(lua_getextraspace(L)) = &s;
    static const luaL_Reg libs[] = { { LUA_GNAME, luaopen_base }, { LUA_TABLIBNAME, luaopen_table }, { LUA_STRLIBNAME, luaopen_string },
        { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 }, { LUA_COLIBNAME, luaopen_coroutine } };
    for (const luaL_Reg& lib : libs) {
        luaL_requiref(L, lib.name, lib.func, 1);
        lua_pop(L, 1);
    }
    for (const char* name : { "dofile", "loadfile", "collectgarbage", "require" }) {
        lua_pushnil(L);
        lua_setglobal(L, name);
    }
    lua_getglobal(L, "string");
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_pop(L, 1);
    lua_register(L, "load", l_load);
    lua_register(L, "print", l_log);
    lua_register(L, "log", l_log);
    lua_register(L, "on", l_on);
    lua_register(L, "every", l_every);
    lua_register(L, "cancel", l_cancel);
    lua_newtable(L);
    lua_pushcfunction(L, l_role);
    lua_setfield(L, -2, "role");
    lua_pushcfunction(L, l_time);
    lua_setfield(L, -2, "time");
    lua_pushcfunction(L, l_place);
    lua_setfield(L, -2, "place");
    lua_pushcfunction(L, l_enemy_kinds);
    lua_setfield(L, -2, "enemy_kinds");
    lua_setglobal(L, "server");
    lua_register(L, "spawn_enemy", l_spawn_enemy);
    open_npcs(L);
    open_dialog(L);
    open_items(L);
}

// A place as scripts see it: { area = 0 town / 1 field / 2 dungeon, kind = "town" / "field" /
// "dungeon", town = (in towns), zone =, floor =, block =, server = }.
void push_place(lua_State* L, const int* place, int server)
{
    lua_createtable(L, 0, 7);
    static const char* kinds[] = { "town", "field", "dungeon" };
    lua_pushinteger(L, place[0]);
    lua_setfield(L, -2, "area");
    lua_pushstring(L, place[0] >= 0 && place[0] <= 2 ? kinds[place[0]] : "?");
    lua_setfield(L, -2, "kind");
    if (place[0] == 0) {
        lua_pushinteger(L, place[1]);
        lua_setfield(L, -2, "town");
    }
    else {
        lua_pushinteger(L, place[2]);
        lua_setfield(L, -2, "zone");
        if (place[0] == 2) {
            lua_pushinteger(L, place[3]);
            lua_setfield(L, -2, "floor");
            lua_pushinteger(L, place[4]);
            lua_setfield(L, -2, "block");
        }
    }
    lua_pushinteger(L, server);
    lua_setfield(L, -2, "server");
}

// Every handler of `event` with arguments (push: pushes them, its count returned), in order.
void emit_with(State& s, const char* event, const std::function<int(lua_State*)>& push)
{
    std::vector<int> refs;
    for (const auto& [ev, ref] : s.handlers) {
        if (ev == event) {
            refs.push_back(ref);
        }
    }
    for (int ref : refs) {
        lua_rawgeti(s.L, LUA_REGISTRYINDEX, ref);
        int n = push(s.L);
        call(s, n, 0, std::string("on(\"") + event + "\")");
    }
}

// An instance's place (online::assigned) as { area, kind, zone, floor, block, server }; false
// for a hub, a server on its own, or an instance with no place yet.
bool instance_place(int* place, int* server)
{
    if (g_test_place) {
        std::memcpy(place, g_test_place_v, sizeof g_test_place_v);
        *server = 0;
        return true;
    }
    int area, zone, floor, block, story;
    if (online::server_role() != 2 || !online::assigned(&area, &zone, &floor, &block, server, &story)) {
        return false;
    }
    int p[5] = { area, -1, zone, area == 2 ? floor : -1, area == 2 ? block : -1 };
    std::memcpy(place, p, sizeof p);
    return true;
}

// server.place(): the instance's field or room (a place table), nil elsewhere.
int l_place(lua_State* L)
{
    int place[5], server;
    if (!instance_place(place, &server)) {
        lua_pushnil(L);
        return 1;
    }
    push_place(L, place, server);
    return 1;
}

// server.enemy_kinds(): the enemy kinds the instance's place has loaded (enemyTbl indexes), the
// only ones spawn_enemy can make; {} elsewhere.
int l_enemy_kinds(lua_State* L)
{
    int kinds[0x130];
    int n = 0;
    if (g_test_place) {
        n = 2;
        kinds[0] = 5;
        kinds[1] = 9;
    }
#ifdef IMOQ_BUILD_GAME
    else {
        n = PC_ServerEnemyKinds(kinds, 0x130);
    }
#endif
    lua_createtable(L, n, 0);
    for (int i = 0; i < n; i++) {
        lua_pushinteger(L, kinds[i]);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

constexpr int kMaxSpawned = 64; // a place's script enemies, at most

// spawn_enemy{ kind = N, pos = {x, y, z} }: an enemy of a loaded kind in the instance's field or
// room (set on the ground there), simulated by the instance and seen by its players. True if made.
int l_spawn_enemy(lua_State* L)
{
    State& s = state_of(L);
    if (s.role != "instance" && !g_test_place) {
        return luaL_error(L, "spawn_enemy: enemies are an instance's (it runs a field)");
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_getfield(L, 1, "kind");
    int isnum = 0;
    int kind = static_cast<int>(lua_tointegerx(L, -1, &isnum));
    lua_pop(L, 1);
    if (!isnum) {
        return luaL_error(L, "spawn_enemy: kind is an enemy kind's number (server.enemy_kinds())");
    }
    lua_getfield(L, 1, "pos");
    float pos[3];
    read_pos(L, lua_gettop(L), pos);
    lua_pop(L, 1);
    if (s.spawned >= kMaxSpawned) {
        return luaL_error(L, "spawn_enemy: at most %d a place", kMaxSpawned);
    }
    int r = 0;
    if (g_spawn_sink) {
        r = g_spawn_sink(kind, pos);
    }
#ifdef IMOQ_BUILD_GAME
    else {
        r = PC_ServerSpawnEnemy(kind, pos);
    }
#endif
    if (r < 0) {
        return luaL_error(L, "spawn_enemy: kind %d isn't loaded in this place (server.enemy_kinds())", kind);
    }
    s.spawned += r > 0;
    lua_pushboolean(L, r > 0);
    return 1;
}

// Every handler of `event`, in order (each its own call: one's error doesn't stop the rest).
void emit(State& s, const char* event)
{
    std::vector<int> refs;
    for (const auto& [ev, ref] : s.handlers) {
        if (ev == event) {
            refs.push_back(ref);
        }
    }
    for (int ref : refs) {
        lua_rawgeti(s.L, LUA_REGISTRYINDEX, ref);
        call(s, 0, 0, std::string("on(\"") + event + "\")");
    }
}

State* make_state(const fs::path& dir, const std::string& role)
{
    auto* s = new State;
    s->cap = memory_setting();
    s->role = role;
    s->dir = dir;
    s->started = s->saved = Clock::now();
    s->L = lua_newstate(alloc, s, luaL_makeseed(nullptr));
    if (!s->L) {
        delete s;
        return nullptr;
    }
    g_state = s;
    open_sandbox(*s);
    return s;
}

void close_state(State* s)
{
    if (!s) {
        return;
    }
    if (!s->npcs.empty()) {
        online::npc_clear(); // (its NPCs go with it: a reload makes its own)
    }
    if (!s->looks.empty()) {
        online::looks::clear_npc_looks(); // (and their looks: a reload offers them again)
    }
    save_data(*s);
    if (g_state == s) {
        g_state = nullptr;
    }
    lua_close(s->L);
    delete s;
}

// A file's text as a chunk, run (its errors logged).
bool run_text(State& s, const std::string& text, const std::string& name)
{
    if (luaL_loadbufferx(s.L, text.data(), text.size(), ("@" + name).c_str(), "t") != LUA_OK) {
        const char* m = lua_tostring(s.L, -1);
        say(name + " doesn't load: " + (m ? m : "?"));
        lua_pop(s.L, 1);
        return false;
    }
    return call(s, 0, 0, name);
}

void load_all(State& s)
{
    std::vector<fs::path> files;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(s.dir, ec)) {
        if (e.is_regular_file(ec) && e.path().extension() == ".lua") {
            files.push_back(e.path());
        }
    }
    std::sort(files.begin(), files.end());
    int ok = 0;
    for (const fs::path& f : files) {
        std::ifstream in(f, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), {});
        ok += run_text(s, text, f.filename().u8string());
    }
    if (files.empty()) {
        say("no scripts in " + s.dir.u8string());
    }
    else {
        say(std::to_string(ok) + " of " + std::to_string(files.size()) + " scripts loaded from " + s.dir.u8string() + " (" + s.role + ")");
    }
    emit(s, "load");
}

#endif

} // namespace

bool available()
{
#ifdef IMOQ_HAVE_LUA
    return true;
#else
    return false;
#endif
}

void set_log_sink(std::function<void(const std::string&)> sink)
{
    g_sink = std::move(sink);
}

void set_data_dir(const fs::path& dir)
{
    g_data_dir = dir;
}

void queue_kill(int kind, int peer, const float* pos)
{
#ifdef IMOQ_HAVE_LUA
    if (g_state && g_kills.size() < 256) {
        g_kills.push_back({ kind, peer, { pos[0], pos[1], pos[2] } });
    }
#else
    (void)kind;
    (void)peer;
    (void)pos;
#endif
}

void start(const fs::path& dir, const std::string& role)
{
#ifdef IMOQ_HAVE_LUA
    ps2::HostAllocScope host;
    stop();
    State* s = make_state(dir, role);
    if (!s) {
        say("the scripts' state couldn't be made");
        return;
    }
    load_all(*s);
#else
    (void)dir;
    (void)role;
    say("this build has no Lua (git submodule update --init third_party/lua, then build again): no scripts run");
#endif
}

void stop()
{
#ifdef IMOQ_HAVE_LUA
    close_state(g_state);
#endif
}

void request_reload()
{
    std::lock_guard<std::mutex> lock(g_req_m);
    g_reload = true;
}

void request_eval(const std::string& code)
{
    std::lock_guard<std::mutex> lock(g_req_m);
    g_evals.push_back(code);
}

void frame()
{
#ifdef IMOQ_HAVE_LUA
    State* s = g_state;
    if (!s) {
        return;
    }
    ps2::HostAllocScope host;
    bool reload;
    std::deque<std::string> evals;
    {
        std::lock_guard<std::mutex> lock(g_req_m);
        reload = g_reload;
        g_reload = false;
        evals.swap(g_evals);
    }
    if (reload) {
        fs::path dir = s->dir;
        std::string role = s->role;
        say("reloading the scripts");
        start(dir, role);
        s = g_state;
        if (!s) {
            return;
        }
    }
    for (const std::string& code : evals) {
        // As an expression first ("return ..."), its values logged; else as statements.
        std::string text = "return " + code;
        if (luaL_loadbufferx(s->L, text.data(), text.size(), "=console", "t") != LUA_OK) {
            lua_pop(s->L, 1);
            if (luaL_loadbufferx(s->L, code.data(), code.size(), "=console", "t") != LUA_OK) {
                say(std::string("console: ") + lua_tostring(s->L, -1));
                lua_pop(s->L, 1);
                continue;
            }
        }
        int top = lua_gettop(s->L) - 1;
        if (call(*s, 0, LUA_MULTRET, "console") && lua_gettop(s->L) > top) {
            std::string out;
            for (int i = top + 1; i <= lua_gettop(s->L); i++) {
                size_t len = 0;
                const char* t = luaL_tolstring(s->L, i, &len);
                out += (i > top + 1 ? "\t" : "") + std::string(t, len);
                lua_pop(s->L, 1);
            }
            say("= " + out);
            lua_settop(s->L, top);
        }
    }
    // An instance's place: on("place", fn(place)) when it's given one (milestone 5).
    int place[5], place_server;
    bool placed = instance_place(place, &place_server);
    if (placed && std::memcmp(place, s->place, sizeof place) != 0) {
        std::memcpy(s->place, place, sizeof place);
        s->spawned = 0;
        emit_with(*s, "place", [&](lua_State* L) {
            push_place(L, place, place_server);
            return 1;
        });
    }
    // Players joining, leaving and arriving somewhere (milestone 5; an instance hears only of
    // arrivals at its own place).
    online::ScriptEvent ev;
    while (online::take_script_event(&ev)) {
        static const char* names[] = { "join", "leave", "enter" };
        if (ev.kind < 0 || ev.kind > 2) {
            continue;
        }
        if (ev.kind == 2 && s->role == "instance"
            && (!placed || ev.place[0] != place[0] || ev.place[2] != place[2] || ev.place[3] != place[3] || ev.place[4] != place[4])) {
            continue;
        }
        emit_with(*s, names[ev.kind], [&](lua_State* L) {
            push_player(L, ev.peer, ev.name);
            if (ev.kind == 2) {
                push_place(L, ev.place, ev.server);
                return 2;
            }
            return 1;
        });
        if (ev.kind == 1) {
            save_data(*s, &ev.name); // (what the scripts keep of them, written as they go)
        }
    }
    // Enemies that died in an instance's place: on("kill", fn(kind, player or nil, pos)).
    std::vector<Kill> kills;
    kills.swap(g_kills);
    for (const Kill& k : kills) {
        emit_with(*s, "kill", [&](lua_State* L) {
            lua_pushinteger(L, k.kind);
            std::string name;
            int area, town;
            float at[3];
            if (k.peer >= 0 && online::player_place(k.peer, &name, &area, &town, at)) {
                push_player(L, k.peer, name);
            }
            else {
                lua_pushnil(L);
            }
            lua_createtable(L, 3, 0);
            for (int i = 0; i < 3; i++) {
                lua_pushnumber(L, k.pos[i]);
                lua_rawseti(L, -2, i + 1);
            }
            return 3;
        });
    }
    // Talks to the NPCs and answers to their questions (milestone 3).
    int peer;
    uint16_t id;
    while (online::take_talk(&peer, &id)) {
        std::string name;
        int area = -1, town = -1;
        float pos[3] = {};
        if (online::player_place(peer, &name, &area, &town, pos)) {
            talk(*s, peer, id, name, area, town, pos);
        }
    }
    int choice;
    while (online::take_dialog_answer(&peer, &id, &choice)) {
        std::string name;
        int area, town;
        float pos[3];
        online::player_place(peer, &name, &area, &town, pos);
        answer(*s, peer, id, choice, name);
    }
    // Timers due (each at most once a frame; one made by another's call starts next frame).
    Clock::time_point now = Clock::now();
    if (now - s->saved > std::chrono::seconds(30)) {
        save_data(*s); // (players' data, every 30 seconds and when the state closes)
    }
    std::vector<int> due;
    for (const Timer& t : s->timers) {
        if (t.next <= now) {
            due.push_back(t.id);
        }
    }
    for (int id : due) {
        auto it = std::find_if(s->timers.begin(), s->timers.end(), [id](const Timer& t) { return t.id == id; });
        if (it == s->timers.end()) {
            continue; // (cancelled by one before it)
        }
        it->next = now + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(it->every));
        lua_rawgeti(s->L, LUA_REGISTRYINDEX, it->ref);
        call(*s, 0, 0, "every(" + std::to_string(it->every) + ")");
        it = std::find_if(s->timers.begin(), s->timers.end(), [id](const Timer& t) { return t.id == id; });
        if (it == s->timers.end()) {
            continue; // (it cancelled itself)
        }
        it->strikes = s->over ? it->strikes + 1 : 0;
        if (it->strikes >= 2) {
            say("a timer ran out of its budget twice in a row: cancelled (fix it and reload)");
            luaL_unref(s->L, LUA_REGISTRYINDEX, it->ref);
            s->timers.erase(it);
        }
    }
#endif
}

void start_console()
{
    std::thread([] {
        ps2::HostAllocScope host;
        std::string line;
        while (std::getline(std::cin, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
                line.pop_back();
            }
            if (line == "reload") {
                request_reload();
            }
            else if (line.rfind("lua ", 0) == 0) {
                request_eval(line.substr(4));
            }
            else if (line == "help" || !line.empty()) {
                say("console: reload (the scripts again), lua CODE (a line of Lua in the scripts' state), help");
            }
        }
    }).detach(); // (ends with the process)
}

int selftest()
{
#ifdef IMOQ_HAVE_LUA
    ps2::HostAllocScope host;
    int failures = 0, checks = 0;
    std::vector<std::string> lines;
    set_log_sink([&](const std::string& l) { lines.push_back(l); });
    auto check = [&](bool ok, const std::string& what) {
        checks++;
        if (!ok) {
            failures++;
            ps2_log("[scripts-test] FAIL: %s", what.c_str());
        }
    };
    auto logged = [&](const std::string& part) {
        for (const std::string& l : lines) {
            if (l.find(part) != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    std::error_code ec;
    fs::path dir = fs::temp_directory_path(ec) / ("imoq-scripts-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir, ec);
    auto write = [&](const char* name, const char* text) { std::ofstream(dir / name, std::ios::binary) << text; };
    write("10_reach.lua", R"(
        log("reach", io, os, debug, package, require, dofile, loadfile, collectgarbage, string.dump)
        local f, err = load("\27Lua\84\0")
        log("binary", f, err ~= nil)
        log("text", load("return 6 * 7")())
        log("role", server.role())
    )");
    write("20_events.lua", R"(
        on("load", function() log("load one") end)
        on("load", function() error("boom in load two") end)
        on("load", function() log("load three") end)
        ticks = 0
        every(0.05, function() ticks = ticks + 1 end)
        every(0.05, function() while true do end end)
        local t = every(0.05, function() log("cancelled timer ran") end)
        cancel(t)
    )");
    write("15_npcs.lua", R"(
        npc = spawn_npc{ body = "cbu4body", name = "Old Wiseman", town = 0, pos = {100, 200, 0}, facing = 90 }
        log("npc", npc.id, npc.name, npc:position())
        npc:move_to({100, 500, 0}, 300)
        log("bad body", pcall(spawn_npc, { body = 40, pos = {0, 0, 0} }))
        log("bad name", pcall(spawn_npc, { body = 1, name = "caf", pos = {0, 0, 0} }))
        log("bad town", pcall(spawn_npc, { body = 1, town = 9, pos = {0, 0, 0} }))
        log("bad pos", pcall(spawn_npc, { body = 1, pos = {0, 0} }))
        gone = spawn_npc{ body = 3, pos = {0, 0, 0} }
        gone:remove()
        log("removed", pcall(gone.position, gone))
        log("locked", pcall(setmetatable, npc, {}))
        log("bad look", pcall(spawn_npc, { body = 1, pos = {0, 0, 0}, look = "../x" }))
        log("no look", pcall(spawn_npc, { body = 1, pos = {0, 0, 0}, look = "nothere" }))
    )");
    write("16_talk.lua", R"(
        asker = spawn_npc{ body = 2, name = "Asker", town = 0, pos = {0, 0, 0} }
        function asker.on_talk(p)
            asker:say(p, "Hello, " .. p.name)
            asker:ask(p, "Yes or no?", {"Yes", "No"}, function(c, who) log("answer", c, who.name) end)
        end
        on("talk", function(p, npc) log("talk event", p.name, npc.name) end)
        log("say bad", pcall(asker.say, asker, {peer = 1}, "x"))
        log("ask bad", pcall(function() asker:ask(setmetatable({}, {}), "q", {"a"}, print) end))
        log("long", pcall(function() asker:say({}, string.rep("x", 700)) end))
    )");
    write("17_items.lua", R"(
        shopkeep = spawn_npc{ body = 4, name = "Shopkeep", town = 0, pos = {0, 0, 0} }
        function item_test(p)
            p:give_item(10, 3, 2)
            log("has", p:has_item(10, 3, 2), p:has_item(10, 3, 4), p:item_count(10, 3))
            log("take", p:take_item(10, 3, 1), p:take_item(10, 3, 5), p:item_count(10, 3))
            log("bad item", pcall(p.give_item, p, 99, 0), pcall(p.give_item, p, 10, 3, 0), pcall(p.give_item, p, 10, 9999))
            shopkeep:open_shop(p, "equipment", {{0, 1}, {0, 2}})
            log("bad shop", pcall(shopkeep.open_shop, shopkeep, p, "weapons", {{0, 1}}), pcall(shopkeep.open_shop, shopkeep, p, "item", {}),
                pcall(shopkeep.open_shop, shopkeep, p, "item", {{77, 1}}))
            p.data.visits = (p.data.visits or 0) + 1
            p.data.flags = { met = true, list = {1, 2, "three"} }
            p.data.bad = function() end
            log("visits", p.name, p.data.visits)
        end
    )");
    write("18_instance.lua", R"(
        on("place", function(pl) log("place", pl.kind, pl.zone) end)
        on("kill", function(kind, p, pos) log("kill", kind, p and p.name or "nobody", pos[1]) end)
        function spawn_test()
            log("kinds", #server.enemy_kinds())
            log("spawn", spawn_enemy{ kind = 5, pos = {1, 2, 3} })
            log("spawn bad", pcall(spawn_enemy, { kind = 77, pos = {1, 2, 3} }))
            log("where", server.place().kind)
        end
        log("no place", server.place())
    )");
    write("30_broken.lua", "this is not lua");
    write("40_memory.lua", R"(
        every(0.05, function()
            if bombed then return end
            bombed = true
            local t = {}
            for i = 1, 1e9 do t[i] = string.rep("x", 4096) .. i end
        end)
    )");
    set_data_dir(dir / "data");
    start(dir, "test");
    check(logged("reach\tnil\tnil\tnil\tnil\tnil\tnil\tnil\tnil\tnil"), "io, os, debug, package, require, dofile, loadfile, collectgarbage and string.dump aren't there");
    check(logged("binary\tnil\ttrue"), "a binary chunk doesn't load");
    check(logged("text\t42"), "a text chunk loads and runs");
    check(logged("role\ttest"), "server.role() says the role");
    check(logged("load one") && logged("boom in load two") && logged("load three"), "every load handler runs, one's error logged and the rest still run");
    check(logged("30_broken.lua doesn't load"), "a script that doesn't parse is logged and left out");
    check(logged("7 of 8 scripts loaded"), "the rest load");
    check(logged("npc\t1\tOld Wiseman\t100.0\t200.0\t0.0"), "spawn_npc gives a handle with its id, name and position");
    check(logged("bad body\tfalse") && logged("bad name\tfalse") && logged("bad town\tfalse") && logged("bad pos\tfalse"),
        "spawn_npc refuses a body, name, town or position it can't use");
    check(logged("removed\tfalse\t") && logged("that NPC was removed"), "a removed NPC's handle says so");
    check(logged("locked\tfalse"), "an NPC's methods can't be swapped out");
    check(logged("a look's name is letters") && logged("no look nothere"), "spawn_npc takes only a look in looks/, by a plain name");
    check(online::npc_out_count() == 3, "the NPCs are what players' games are sent (" + std::to_string(online::npc_out_count()) + ")");
    std::vector<std::string> orders;
    auto item_test = [&](const char* name) {
        g_order_sink = [&](const std::string& o) { orders.push_back(o); };
        lua_getglobal(g_state->L, "item_test");
        push_player(g_state->L, 7, name);
        call(*g_state, 1, 0, "item_test");
        g_order_sink = nullptr;
    };
    online::inventory_put(7, { { 10, 3, 1 } });
    item_test("Tester");
    check(orders.size() >= 2 && orders[0] == "give 7 10 3 2" && orders[1] == "take 7 10 3 1", "give_item and take_item send their orders");
    check(logged("has\ttrue\tfalse\t3"), "has_item and item_count see what the player carries (and what was given)");
    check(logged("take\ttrue\tfalse\t2"), "take_item takes only what they have");
    check(logged("bad item\tfalse\tfalse\tfalse\tno item 10:9999"), "items the game doesn't know, and counts out of 1 to 99, are refused");
    check(orders.size() == 3 && orders[2].rfind("shop 7 ", 0) == 0 && orders[2].find(" 1 0:1 0:2") != std::string::npos, "open_shop sends the shop (" +
        (orders.size() > 2 ? orders[2] : std::string("none")) + ")");
    check(logged("bad shop\tfalse\tfalse\tfalse\topen_shop: item 1 isn't one"), "open_shop refuses a kind, an empty list or items it can't use");
    check(logged("visits\tTester\t1"), "player.data starts empty and keeps what's put in it");
    check(logged("say bad\tfalse") && logged("ask bad\tfalse"), "say and ask take only a player they were given");
    {
        std::vector<std::string> said;
        std::vector<uint16_t> asks;
        g_dialog_sink = [&](int peer, uint16_t ask, const std::string& text, const std::vector<std::string>& choices) {
            said.push_back(std::to_string(peer) + ":" + text + (choices.empty() ? "" : "?" + std::to_string(choices.size())));
            if (ask) {
                asks.push_back(ask);
            }
        };
        uint16_t asker = 0;
        for (const auto& [id, c] : g_state->npcs) {
            if (c.n.name == "Asker") {
                asker = id;
            }
        }
        float near[3] = { 100, 50, 0 }, far[3] = { 5000, 0, 0 };
        talk(*g_state, 5, asker, "Tester", 0, 0, far);
        check(said.empty() && logged("from too far"), "a talk from out of reach goes unanswered");
        talk(*g_state, 5, asker, "Tester", 0, 1, near);
        check(said.empty(), "a talk from another town goes unanswered");
        talk(*g_state, 5, asker, "Tester", 0, 0, near);
        check(said.size() == 2 && said[0] == "5:Hello, Tester" && said[1] == "5:Yes or no??2", "on_talk's say and ask reach the player who talked");
        check(logged("talk event\tTester\tAsker"), "on(\"talk\") runs too, with the player and the NPC");
        if (!asks.empty()) {
            answer(*g_state, 6, asks[0], 1, "Other");
            check(!logged("answer\t1"), "another player's answer to the question is ignored");
            answer(*g_state, 5, asks[0], 2, "Tester");
            check(logged("answer\t2\tTester"), "the answer runs the question's callback");
            answer(*g_state, 5, asks[0], 1, "Tester");
            check(!logged("answer\t1"), "a question is answered once");
        }
        g_dialog_sink = nullptr;
    }
    {
        check(logged("no place\tnil"), "server.place() is nil away from an instance");
        std::vector<std::pair<int, float>> spawns;
        g_test_place = true;
        int pl[5] = { 1, -1, 123, -1, -1 };
        std::memcpy(g_test_place_v, pl, sizeof pl);
        g_spawn_sink = [&](int kind, const float* pos) {
            spawns.emplace_back(kind, pos[2]);
            return kind == 5 ? 1 : -1;
        };
        frame();
        check(logged("place\tfield\t123"), "on(\"place\") hears the instance's place");
        lua_getglobal(g_state->L, "spawn_test");
        call(*g_state, 0, 0, "spawn_test");
        check(logged("kinds\t2"), "server.enemy_kinds() lists the loaded kinds");
        check(logged("spawn\ttrue") && spawns.size() == 2 && spawns[0].first == 5 && spawns[0].second == 3.0f, "spawn_enemy makes one at its position");
        check(logged("spawn bad\tfalse") && logged("isn't loaded in this place"), "spawn_enemy refuses a kind that isn't loaded");
        check(logged("where\tfield"), "server.place() says where the instance is");
        float at[3] = { 4, 5, 6 };
        queue_kill(9, -1, at);
        frame();
        check(logged("kill\t9\tnobody\t4.0"), "on(\"kill\") hears an enemy's death, its kind and where");
        g_test_place = false;
        g_spawn_sink = nullptr;
        request_eval("select(2, pcall(spawn_enemy, { kind = 5, pos = {0, 0, 0} }))");
        frame();
        check(logged("enemies are an instance's"), "spawn_enemy is only an instance's");
    }
    for (int i = 0; i < 12; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        frame();
    }
    check(logged("took too long"), "a loop without end is stopped by the budget");
    check(logged("ran out of its budget twice in a row: cancelled"), "a timer that keeps running out of budget is cancelled");
    check(logged("not enough memory"), "a script past the memory cap is stopped");
    check(!logged("cancelled timer ran"), "a cancelled timer doesn't run");
    request_eval("ticks");
    frame();
    int ticks = 0;
    for (const std::string& l : lines) {
        if (l.rfind("= ", 0) == 0) {
            ticks = std::atoi(l.c_str() + 2);
        }
    }
    check(ticks >= 5, "timers keep running after others' errors (ticks " + std::to_string(ticks) + ")");
    request_eval("select(2, npc:position())");
    frame();
    double y = 0;
    for (const std::string& l : lines) {
        if (l.rfind("= ", 0) == 0) {
            y = std::atof(l.c_str() + 2);
        }
    }
    check(y > 300 && y <= 500, "an NPC moves along its way (y " + std::to_string(y) + ")");
    check(g_state && g_state->bytes < memory_setting(), "the state is under its cap after the memory error");
    request_eval("x = 5");
    request_eval("x * 2");
    frame();
    check(logged("= 10"), "console lines run as statements and expressions");
    write("50_after.lua", "log('after reload', x)");
    request_reload();
    frame();
    check(fs::exists(dir / "data" / "players" / "Tester.json"), "players' data is saved when the state closes");
    check(logged("has function values"), "what data can't keep is said");
    item_test("Tester");
    check(logged("visits\tTester\t2"), "players' data comes back after a reload");
    {
        std::ifstream in(dir / "data" / "players" / "Tester.json", std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), {});
        check(text.find("\"three\"") != std::string::npos && text.find("\"met\": true") != std::string::npos, "nested tables and lists are kept");
    }
    item_test("Odd/Name ..");
    check(logged("visits\tOdd/Name ..\t1"), "each character has their own data");
    check(logged("after reload\tnil"), "a reload starts from a new state (globals gone) and loads new scripts");
    check(logged("8 of 9 scripts loaded"), "the reload loads them all again");
    check(online::npc_out_count() == 3, "a reload removes the scripts' NPCs before they make them again");
    stop();
    check(online::npc_out_count() == 0, "stopping removes them");
    check(fs::exists(dir / "data" / "players" / "Odd%2FName%20%2E%2E.json"), "a name's other characters are kept out of the file's path");
    set_data_dir({});
    set_log_sink(nullptr);
    fs::remove_all(dir, ec);
    for (const std::string& l : lines) {
        ps2_log("[scripts-test] log: %s", l.c_str());
    }
    ps2_log("[scripts-test] %d of %d checks passed", checks - failures, checks);
    return failures;
#else
    ps2_log("[scripts-test] this build has no Lua (git submodule update --init third_party/lua)");
    return 1;
#endif
}

} // namespace scripts

// The game thread's frame (port/game/net_presence.cpp, a dedicated server's).
extern "C" void imoq_scripts_frame()
{
    scripts::frame();
}

extern "C" void imoq_script_kill(int kind, int peer, const float* pos)
{
#ifdef IMOQ_HAVE_LUA
    ps2::HostAllocScope host;
    scripts::queue_kill(kind, peer, pos);
#else
    (void)kind;
    (void)peer;
    (void)pos;
#endif
}
