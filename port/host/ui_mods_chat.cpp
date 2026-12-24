// UI mods' `chat` global (issue #2, section 16): the online branch's chat, for a mod that draws its
// own chat window. The runtime keeps the keyboard side (T opens it, the game's keyboard is blocked
// while it's open, Esc closes it: debug_overlay.cpp); a mod reads the lines, draws the window
// (chat.replace: the overlay's isn't drawn that frame) and sends what the player typed (chat.say,
// on the player's Enter or click). Off the online branch there's no chat: `chat` is nil.
#include "host/ui_mods_internal.h"

#include <algorithm>
#include <cstring>

#if __has_include("net/online.h")
#include "net/online.h"
#define IMOQ_UI_CHAT 1
#endif

namespace host::ui_mods {

#ifdef IMOQ_UI_CHAT

} // namespace host::ui_mods

namespace host::overlay { // (debug_overlay.cpp, the online branch's)
bool chat_open();
bool chat_just_opened();
bool chat_request_open();
void chat_close();
void chat_keep_open();
void chat_replace();
namespace online_ui {
bool terms_ok();
}
} // namespace host::overlay

namespace host::ui_mods {

namespace {

unsigned g_seen_seq = 0; // the newest line handed to on("chat")
bool g_seen_any = false;

int l_active(lua_State* L)
{
    lua_pushboolean(L, online::started());
    return 1;
}

int l_is_open(lua_State* L)
{
    lua_pushboolean(L, overlay::chat_open());
    return 1;
}

int l_just_opened(lua_State* L)
{
    lua_pushboolean(L, overlay::chat_just_opened());
    return 1;
}

// chat.open() -> bool: opens the chat as T does (the game's keyboard blocked, just_opened() true
// next frame, Esc closes it); only for the player's click, once. False when it can't open now (no
// session, or the mail or the board is open) or wasn't asked by a click.
int l_open(lua_State* L)
{
    Mod& m = mod_of(L);
    if (!m.gesture || !online::started()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    m.gesture = false; // (one action a click)
    lua_pushboolean(L, overlay::chat_request_open());
    return 1;
}

// The `opts` table of chat.say/chat.tell (request 59): keep_open = true leaves the chat open after
// the line goes, with the game's keyboard still blocked and just_opened() true next frame, so the
// mod's box takes the keyboard back (an MMO chat box keeps focus until Esc or an empty Enter).
bool keep_open_opt(lua_State* L, int idx)
{
    if (lua_isnoneornil(L, idx)) {
        return false;
    }
    luaL_checktype(L, idx, LUA_TTABLE);
    lua_getfield(L, idx, "keep_open");
    bool keep = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return keep;
}

// After a line went: close the chat, or keep it open for the next line (opts.keep_open).
void after_line(bool keep)
{
    if (keep) {
        overlay::chat_keep_open();
    }
    else {
        overlay::chat_close();
    }
}

int l_close(lua_State* L)
{
    (void)L;
    overlay::chat_close();
    return 0;
}

int l_replace(lua_State* L)
{
    (void)L;
    overlay::chat_replace();
    return 0;
}

// chat.log(): { { seq, name, text, self }, ... }, oldest first: what the overlay's window shows.
int l_log(lua_State* L)
{
    std::vector<online::ChatLine> log = online::chat_log();
    lua_createtable(L, static_cast<int>(log.size()), 0);
    for (size_t i = 0; i < log.size(); i++) {
        ChatEvent e;
        e.seq = log[i].seq;
        e.name = log[i].name;
        e.text = log[i].text;
        e.self = log[i].self;
        e.tell = log[i].tell;
        e.to = log[i].to;
        e.channel = log[i].channel;
        e.when = log[i].when;
        e.staff = log[i].staff;
        push_chat_line(L, e);
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

// chat.say(text [, channel [, opts]]) --> ok [, reason]: sends a line as the overlay's Enter does
// (with the bubble over Kite) and closes the chat (opts.keep_open: it stays open, request 59);
// channel "all" (everyone, the default; nil too) or "party" (Kite's party only: request 42). A table
// in channel's place is opts. Only for the player's own action (Enter in one of the mod's boxes, or a
// click), once. Printable ASCII of at most the chat's limit: other text is refused, not changed.
int l_say(lua_State* L)
{
    Mod& m = mod_of(L);
    size_t len = 0;
    const char* t = luaL_checklstring(L, 1, &len);
    int opts = lua_istable(L, 2) ? 2 : 3;
    const char* channel = opts == 2 ? "all" : luaL_optstring(L, 2, "all");
    bool keep = keep_open_opt(L, opts);
    bool party = std::strcmp(channel, "party") == 0;
    if (!party && std::strcmp(channel, "all") != 0) {
        return luaL_error(L, "chat.say: no channel \"%s\" (all, party)", channel);
    }
    bool ok = len > 0 && len <= online::kChatMax;
    for (size_t i = 0; ok && i < len; i++) {
        ok = t[i] >= 0x20 && t[i] < 0x7f;
    }
    const char* why = !ok ? "not a chat line" : !online::started() ? "offline" : !m.gesture ? "no click" : nullptr;
    if (!why && party && !online::party().in) {
        why = "not in a party";
    }
    if (!why && t[0] != '/' && !overlay::online_ui::terms_ok()) { // (they're shown now)
        why = "terms";
    }
    if (!why) {
        m.gesture = false; // (one line an action)
        if (party) {
            why = online::say_party(std::string(t, len));
        }
        else {
            online::say(std::string(t, len), true);
        }
        if (!why) {
            after_line(keep);
        }
    }
    lua_pushboolean(L, why == nullptr);
    if (why) {
        lua_pushstring(L, why);
        return 2;
    }
    return 1;
}

// chat.channels() --> { "all" [, "party"] }: the channels a line can go to now (request 42).
int l_channels(lua_State* L)
{
    lua_createtable(L, 2, 0);
    int n = 0;
    if (online::started()) {
        lua_pushstring(L, "all");
        lua_rawseti(L, -2, ++n);
        if (online::party().in) {
            lua_pushstring(L, "party");
            lua_rawseti(L, -2, ++n);
        }
    }
    return 1;
}

// chat.tell(name, text [, opts]) --> ok [, reason]: a private line to one player in the session
// (request 40), as chat.say (printable ASCII, the chat's limit, the player's own action, once, the
// chat closed after it unless opts.keep_open), with no bubble; it comes to them, and to the
// sender's log, as a line with tell = true (and to).
int l_tell(lua_State* L)
{
    Mod& m = mod_of(L);
    const char* name = luaL_checkstring(L, 1);
    size_t len = 0;
    const char* t = luaL_checklstring(L, 2, &len);
    bool keep = keep_open_opt(L, 3);
    bool ok = len > 0 && len <= online::kChatMax;
    for (size_t i = 0; ok && i < len; i++) {
        ok = t[i] >= 0x20 && t[i] < 0x7f;
    }
    const char* why = !ok ? "not a chat line" : !online::started() ? "offline" : !m.gesture ? "no click" : nullptr;
    if (!why && !overlay::online_ui::terms_ok()) {
        why = "terms";
    }
    if (!why) {
        m.gesture = false; // (one line an action)
        why = online::tell(name, std::string(t, len));
        if (!why) {
            after_line(keep);
        }
    }
    lua_pushboolean(L, why == nullptr);
    if (why) {
        lua_pushstring(L, why);
        return 2;
    }
    return 1;
}

// chat.block(name), chat.unblock(name), chat.report(name, why) --> ok [, reason]: what the overlay's
// windows do about a player, on the player's own action (a click, Enter), once. The server answers
// in the chat's log. why: printable ASCII, cut to what fits a line.
int safety_call(lua_State* L, int what)
{
    Mod& m = mod_of(L);
    std::string name = luaL_checkstring(L, 1), text = what == 2 ? luaL_checkstring(L, 2) : "";
    auto plain = [](const std::string& s) { return std::all_of(s.begin(), s.end(), [](char c) { return c >= 0x20 && c < 0x7f; }); };
    const char* why = name.empty() || name.size() > 32 || !plain(name) || name.find('"') != std::string::npos ? "no such player"
        : what == 2 && (text.empty() || !plain(text)) ? "say why" : !online::moderated() ? "offline" : !m.gesture ? "no click" : nullptr;
    if (!why) {
        m.gesture = false; // (one an action)
        what == 0 ? online::block(name) : what == 1 ? online::unblock(name) : online::report(name, text);
    }
    lua_pushboolean(L, why == nullptr);
    if (why) {
        lua_pushstring(L, why);
        return 2;
    }
    return 1;
}
int l_block(lua_State* L) { return safety_call(L, 0); }
int l_unblock(lua_State* L) { return safety_call(L, 1); }
int l_report(lua_State* L) { return safety_call(L, 2); }

// chat.blocked() --> { name, ... }: whom the player blocked on this server.
int l_blocked(lua_State* L)
{
    lua_newtable(L);
    int n = 0;
    for (const std::string& b : online::blocked()) {
        lua_pushstring(L, b.c_str());
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}

} // namespace

void open_chat(lua_State* L)
{
    static const luaL_Reg fns[] = { { "active", l_active }, { "is_open", l_is_open }, { "just_opened", l_just_opened }, { "open", l_open }, { "close", l_close },
        { "log", l_log }, { "say", l_say }, { "tell", l_tell }, { "channels", l_channels }, { "replace", l_replace },
        { "block", l_block }, { "unblock", l_unblock }, { "report", l_report }, { "blocked", l_blocked }, { nullptr, nullptr } };
    luaL_newlib(L, fns);
    lua_setglobal(L, "chat");
}

std::vector<ChatEvent> chat_new_lines()
{
    std::vector<ChatEvent> out;
    if (!online::started()) {
        return out;
    }
    std::vector<online::ChatLine> log = online::chat_log();
    for (const online::ChatLine& l : log) {
        if (g_seen_any && l.seq <= g_seen_seq) {
            continue;
        }
        ChatEvent e;
        e.seq = l.seq;
        e.name = l.name;
        e.text = l.text;
        e.self = l.self;
        e.tell = l.tell;
        e.to = l.to;
        e.channel = l.channel;
        e.when = l.when;
        e.staff = l.staff;
        out.push_back(e);
    }
    if (!g_seen_any) {
        out.clear(); // (lines from before the mods were loaded aren't news; an empty log counts too)
    }
    if (!log.empty()) {
        g_seen_seq = log.back().seq;
    }
    g_seen_any = true;
    return out;
}

#else

void open_chat(lua_State*)
{
}

std::vector<ChatEvent> chat_new_lines()
{
    return {};
}

#endif

const char* staff_name(int staff)
{
    return staff == 1 ? "moderator" : staff == 2 ? "gm" : staff == 3 ? "admin" : "";
}

void push_chat_line(lua_State* L, const ChatEvent& e)
{
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, e.seq);
    lua_setfield(L, -2, "seq");
    lua_pushstring(L, e.name.c_str());
    lua_setfield(L, -2, "name");
    lua_pushstring(L, e.text.c_str());
    lua_setfield(L, -2, "text");
    lua_pushboolean(L, e.self);
    lua_setfield(L, -2, "self");
    lua_pushstring(L, e.channel.c_str()); // ("all", "party", "tell": request 42)
    lua_setfield(L, -2, "channel");
    if (e.staff >= 1 && e.staff <= 3) { // (an mmo server's: "moderator", "gm", "admin")
        lua_pushstring(L, staff_name(e.staff));
        lua_setfield(L, -2, "staff");
    }
    std::tm t;
    if (e.when && local_time(e.when, &t)) { // (request 57: when it came in, the computer's clock)
        lua_createtable(L, 0, 3);
        lua_pushinteger(L, t.tm_hour);
        lua_setfield(L, -2, "hour");
        lua_pushinteger(L, t.tm_min);
        lua_setfield(L, -2, "minute");
        lua_pushinteger(L, t.tm_sec);
        lua_setfield(L, -2, "second");
        lua_setfield(L, -2, "time");
    }
    if (e.tell) { // (a private line: request 40)
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "tell");
        if (!e.to.empty()) {
            lua_pushstring(L, e.to.c_str());
            lua_setfield(L, -2, "to");
        }
    }
}

} // namespace host::ui_mods
