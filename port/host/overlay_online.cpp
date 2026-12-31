// The overlay's online windows: Kite's look (F7), pickup toasts, the chat (T), mail (F6), the board
// (F8), loot rolls and the session and lobby window (F4). Shared by the native overlay
// (debug_overlay.cpp: its keys, its Online menu and the drawing calls) and the browser build's own
// overlay: nothing here uses SDL or Vulkan, only ImGui, the overlay's scale (px) and the online code.
#include "host/own_server.h"
#include "host/overlay_online.h"
#include "host/server_mods.h"

#include "host/debug_overlay.h"
#include "host/discord.h"
#include "host/host.h"
#include "host/input.h"
#ifndef __EMSCRIPTEN__
#include "host/touch.h"
#endif
#include "include/pc_hud.h"
#include "include/pc_language.h"
#include "include/pc_loc.h"
#include "net/looks.h"
#include "net/online.h"
#include "ps2/auto_attack.h"
#include "ps2/game_hooks.h"
#include "ps2/presence.h"
#include "ps2/ps2.h"
#include "ps2/ui_state_host.h"

#include <imgui.h>

extern "C" void ps2_log(const char* fmt, ...);

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace host::overlay::online_ui {

using Clock = std::chrono::steady_clock;

bool g_online_visible = false; // online session window (F4)
bool g_look_visible = false;   // Kite's appearance window (F7)
bool g_mail_visible = false;   // writing mail to another player (F6, online)
bool g_bbs_visible = false;    // posting to the board (F8, online)

// Kite's look (F7): recolours of his palette (port/game/appearance.cpp), kept in
// imoq_look.txt next to the game: hue, saturation and brightness for clothes, hair and skin,
// then whether to start from the game's other Kite palette, then whose body he uses (0 his own).
enum { LOOK_HUE, LOOK_SAT, LOOK_VAL, LOOK_PER_GROUP };
enum { LOOK_GROUPS = 3, LOOK_ALT = LOOK_GROUPS * LOOK_PER_GROUP, LOOK_COUNT };
const char* const kLookFile = "imoq_look.txt";
int g_body_choice; // saved with the look; the game uses it from the next start

extern "C" int imoq_mod_body_count(void); // port/assets/mod_bodies.cpp: the mods' bodies (18 and up)
extern "C" int imoq_mod_body(int i, char* file, int file_size, char* name, int name_size, int* base, int* cls);

// Body id's name in the list: the cast member's, then the mods' bodies' own.
const char* body_label(int id)
{
    static const char* const kCast[18] = { "Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone", "Piros",
        "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba" };
    if (id >= 0 && id < 18) {
        return id == 0 ? TR("windows.kite_his_own", "Kite (his own)") : kCast[id];
    }
    static char name[64][40];
    if (id >= 18 && id < 18 + 64 && imoq_mod_body(id - 18, nullptr, 0, name[id - 18], sizeof(name[0]), nullptr, nullptr)) {
        static char label[64][80];
        std::snprintf(label[id - 18], sizeof label[0], "%s", PC_LocFormat(TR("windows.mod", "{0} (mod)"), { name[id - 18] }).c_str());
        return label[id - 18];
    }
    return "?";
}

void load_look()
{
    int look[LOOK_COUNT] = { 0, 100, 100, 0, 100, 100, 0, 100, 100, 0 };
    if (std::FILE* f = std::fopen(kLookFile, "r")) {
        int v[LOOK_COUNT];
        int n = 0;
        while (n < LOOK_COUNT && std::fscanf(f, "%d", &v[n]) == 1) {
            n++;
        }
        if (n == LOOK_COUNT) {
            std::copy(v, v + LOOK_COUNT, look);
            int body = 0;
            if (std::fscanf(f, "%d", &body) == 1 && body >= 0 && body < 18 + 64) { // (a mod's body: the mods aren't read yet; the game checks it)
                g_body_choice = body;
            }
        }
        else if (n == 5) { // the first version: one hue/saturation/brightness for everything
            std::copy(v, v + 3, look);
            look[LOOK_ALT] = v[4];
        }
        std::fclose(f);
    }
    imoq_look_set(look);
    imoq_body_set(g_body_choice);
}

void save_look(const int* look)
{
    if (std::FILE* f = std::fopen(kLookFile, "w")) {
        for (int i = 0; i < LOOK_COUNT; i++) {
            std::fprintf(f, "%d ", look[i]);
        }
        std::fprintf(f, "%d\n", g_body_choice);
        std::fclose(f);
    }
}

void draw_look()
{
    struct Preset {
        PC_LocText name;
        int hue, sat, val; // relative to the game's colours
    };
    // Kite's clothes are red-orange, his hair teal (about 175 degrees), his skin about 25.
    static const Preset kClothes[] = { { TRN("windows.default", "Default"), 0, 100, 100 }, { TRN("windows.azure", "Azure"), -160, 100, 100 }, { TRN("windows.emerald", "Emerald"), 110, 100, 100 },
        { TRN("windows.violet", "Violet"), -100, 100, 100 }, { TRN("windows.rose", "Rose"), -30, 100, 100 }, { TRN("windows.gold", "Gold"), 40, 110, 105 }, { TRN("windows.shadow", "Shadow"), 0, 35, 60 }, { TRN("windows.snow", "Snow"), 0, 15, 130 } };
    static const Preset kHair[] = { { TRN("windows.default", "Default"), 0, 100, 100 }, { TRN("windows.black", "Black"), 0, 25, 30 }, { TRN("windows.brown", "Brown"), -150, 70, 60 }, { TRN("windows.blond", "Blond"), -130, 65, 125 },
        { TRN("windows.red", "Red"), 180, 90, 90 }, { TRN("windows.silver", "Silver"), 0, 8, 130 }, { TRN("windows.blue", "Blue"), 45, 100, 100 }, { TRN("windows.pink", "Pink"), 145, 70, 120 } };
    static const Preset kSkin[] = { { TRN("windows.default", "Default"), 0, 100, 100 }, { TRN("windows.pale", "Pale"), 0, 55, 112 }, { TRN("windows.fair", "Fair"), 0, 75, 106 }, { TRN("windows.tan", "Tan"), -4, 125, 85 },
        { TRN("windows.brown", "Brown"), -6, 120, 62 }, { TRN("windows.dark", "Dark"), -8, 110, 42 } };
    struct Group {
        PC_LocText name;
        const Preset* presets;
        int count;
    };
    static const Group kGroups[LOOK_GROUPS] = { { TRN("windows.clothes", "Clothes"), kClothes, 8 }, { TRN("windows.hair", "Hair"), kHair, 8 }, { TRN("windows.skin", "Skin"), kSkin, 6 } };

    ImGui::SetNextWindowSize(ImVec2(px(420), px(560)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(px(120), px(60)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(TR("windows.kites_look_f7", "Kite's look (F7)###look"), &g_look_visible)) {
        ImGui::End();
        return;
    }
    int look[LOOK_COUNT];
    imoq_look_get(look);
    bool changed = false;
    for (int g = 0; g < LOOK_GROUPS; g++) {
        int* v = look + g * LOOK_PER_GROUP;
        ImGui::PushID(g);
        ImGui::SeparatorText(PC_LocUiText(kGroups[g].name));
        for (int i = 0; i < kGroups[g].count; i++) {
            if (i % 4) {
                ImGui::SameLine();
            }
            const Preset& p = kGroups[g].presets[i];
            if (ImGui::Button(PC_LocUiText(p.name), ImVec2(px(90), 0))) {
                v[LOOK_HUE] = p.hue;
                v[LOOK_SAT] = p.sat;
                v[LOOK_VAL] = p.val;
                changed = true;
            }
        }
        changed |= ImGui::SliderInt(TR("windows.hue", "Hue"), &v[LOOK_HUE], -180, 180, "%+d\xc2\xb0");
        changed |= ImGui::SliderInt(TR("windows.saturation", "Saturation"), &v[LOOK_SAT], 0, 200, "%d%%");
        changed |= ImGui::SliderInt(TR("windows.brightness", "Brightness"), &v[LOOK_VAL], 25, 150, "%d%%");
        ImGui::PopID();
    }
    ImGui::SeparatorText(TR("windows.body", "Body"));
    if (ImGui::Combo("##body", &g_body_choice, [](void*, int i) { return body_label(i); }, nullptr, 18 + std::clamp(imoq_mod_body_count(), 0, 64))) {
        changed = true;
    }
    int active = imoq_body_active();
    int pending = imoq_body_change_pending();
    if (pending >= 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), TR("windows.changing_to_when_kite_is_free", "Changing to %s when Kite is free to move..."), body_label(pending));
    }
    else if (active >= 0 && active != g_body_choice) {
        if (ImGui::Button(TR("windows.change_now_reloads_the_area", "Change now (reloads the area)"))) {
            imoq_body_change(g_body_choice);
        }
    }
    ImGui::TextDisabled("%s", TR("windows.only_the_look_changes_kite_keeps", "Only the look changes: Kite keeps his class and gear."));
    ImGui::Separator();
    bool alt = look[LOOK_ALT] != 0;
    if (ImGui::Checkbox(TR("windows.start_from_the_games_other_kite", "Start from the game's other Kite palette"), &alt)) {
        look[LOOK_ALT] = alt;
        changed = true;
    }
    ImGui::TextDisabled("%s", TR("windows.changes_show_on_kite_straight_away", "Changes show on Kite straight away."));
    if (changed) {
        imoq_look_set(look);
        save_look(look);
    }
    ImGui::End();
}

// Online session (F4): who is connected (port/net/online.cpp).
// Chat (T): a line to send to the other players, and the last lines said. Shown while typing and
// for a while after a line arrives. The keyboard drives nothing in the game meanwhile.
void show_terms();
void draw_safety();
void player_menu(const std::string& name);
bool g_chat_open = false;
bool g_chat_focus = false;   // the box has just opened: focus it, dropping the "t" that opened it
bool g_chat_replaced; // a UI mod draws the chat window this frame (chat.replace)
bool g_chat_refocus;  // a mod's line went with keep_open: its box takes the keyboard next frame
char g_chat_text[online::kChatMax + 1];
uint64_t g_chat_seen; // online::chat_seq when last drawn
Clock::time_point g_chat_until;

bool chat_showing()
{
    if (g_chat_open) {
        return true;
    }
    if (!online::started()) {
        return false;
    }
    uint64_t n = online::chat_seq(); // (the log's size stops growing at its 50 lines)
    if (n != g_chat_seen) {
        g_chat_seen = n;
        g_chat_until = Clock::now() + std::chrono::seconds(8);
    }
    return Clock::now() < g_chat_until;
}

void close_chat()
{
    g_chat_open = false;
    g_chat_text[0] = 0;
    input::block_keyboard(false);
}

// What a player can do about another: their name in the chat, clicked.
void player_menu(const std::string& name)
{
    ImGui::TextDisabled("%s", name.c_str());
    if (ImGui::MenuItem(TR("safety.block", "Block"))) {
        online::block(name);
    }
    if (ImGui::MenuItem(TR("safety.report", "Report..."))) {
        close_chat();
        open_report(name);
    }
}

// The top left corner (the party's panels are along the bottom left, the map top
// right), below the co-op label if it shows (top: where that ends).
void draw_chat(float top)
{
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(px(12.0f), top + px(12.0f)), ImGuiCond_Always);
    float width = px(460.0f);
#ifndef __EMSCRIPTEN__
    if (touch::visible() && !g_chat_open) {
        width = std::min(width, touch::chat_width() - px(12.0f)); // (left of the buttons at the top)
    }
#endif
    ImGui::SetNextWindowSize(ImVec2(width, px(0.0f)), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(g_chat_open ? 0.75f : 0.35f);
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoFocusOnAppearing | (g_chat_open ? 0 : ImGuiWindowFlags_NoInputs);
    if (ImGui::Begin("##chat", nullptr, fl)) {
        std::vector<online::ChatLine> log = online::chat_log();
        const size_t shown = g_chat_open ? 16 : 6; // (open: room for a server command's answer)
        size_t from = log.size() > shown ? log.size() - shown : 0;
        const bool players = g_chat_open && online::moderated();
        for (size_t i = from; i < log.size(); i++) {
            ImVec4 c = log[i].tell ? ImVec4(0.95f, 0.6f, 1.0f, 1.0f) : log[i].self ? ImVec4(0.6f, 0.85f, 1.0f, 1.0f) : ImVec4(1.0f, 0.9f, 0.6f, 1.0f);
            if (log[i].tell) { // (a private line: who it's to, or from)
                ImGui::TextColored(c, log[i].self ? TR("windows.to_line", "To %s%s:") : TR("windows.tells_you", "%s%s tells you:"), log[i].self ? "" : online::staff_tag(log[i].staff), log[i].self ? log[i].to.c_str() : log[i].name.c_str());
            }
            else if (log[i].name == "*") { // (the game's own notes)
                ImGui::TextColored(c, "*");
                if (const unsigned own = log[i].colour) {
                    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(own >> 16 & 255, own >> 8 & 255, own & 255, 255));
                    ImGui::SameLine();
                    ImGui::TextWrapped("%s", log[i].text.c_str());
                    ImGui::PopStyleColor();
                    continue;
                }
            }
            else { // ("[Party]" or "[All]": request 42)
                bool party = log[i].channel == "party";
                ImGui::TextColored(party ? ImVec4(0.55f, 1.0f, 0.6f, 1.0f) : log[i].staff ? ImVec4(1.0f, 0.95f, 0.2f, 1.0f) : c, "[%s] %s%s:", party ? TR("windows.party", "Party") : TR("windows.all", "All"), online::staff_tag(log[i].staff), log[i].name.c_str());
            }
            if (players && !log[i].self && log[i].name != "*") {
                ImGui::PushID((int)log[i].seq);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                }
                if (ImGui::IsItemClicked()) {
                    ImGui::OpenPopup("##player");
                }
                if (ImGui::BeginPopup("##player")) {
                    player_menu(log[i].name);
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
            ImGui::SameLine();
            ImGui::TextWrapped("%s", log[i].text.c_str());
        }
        if (g_chat_open) {
            if (g_chat_focus) {
                io.InputQueueCharacters.resize(0);
                ImGui::SetKeyboardFocusHere();
                g_chat_focus = false;
            }
            ImGui::SetNextItemWidth(-1.0f);
            if (ImGui::InputTextWithHint("##say", TR("windows.say_something_p_party_tell_name", "Say something (/p party, /tell name, /ch channel; Enter sends, Esc closes)"), g_chat_text, sizeof g_chat_text,
                    ImGuiInputTextFlags_EnterReturnsTrue)) {
                if (std::strncmp(g_chat_text, "/tell ", 6) == 0 || std::strncmp(g_chat_text, "/t ", 3) == 0) {
                    // "/tell name text": a private line (online::tell); its refusal in the log
                    const char* p = std::strchr(g_chat_text, ' ') + 1;
                    const char* sp = std::strchr(p, ' ');
                    const char* why = sp ? online::tell(std::string(p, sp), sp + 1) : TR("windows.tell_name_text", "/tell name text");
                    if (why) {
                        online::note(PC_LocFormat(TR("windows.tell", "Tell: {0}"), { why }));
                    }
                    close_chat();
                }
                else if (std::strcmp(g_chat_text, "/ch") == 0 || std::strncmp(g_chat_text, "/ch ", 4) == 0) {
                    // "/ch N": town channel N; "/ch new", "/ch any"; "/ch" alone says where we are
                    const char* a = g_chat_text[3] ? g_chat_text + 4 : "";
                    online::Channels c = online::channels();
                    int n = std::strcmp(a, "new") == 0 ? (int)c.players.size() + 1 : std::strcmp(a, "any") == 0 ? 0 : *a ? std::atoi(a) : -1;
                    if (!c.known) {
                        online::note(TR("windows.channels_only_on_a_server_that", "Channels: only on a server that has them."));
                    }
                    else if (n < 0 || (n == 0 && std::strcmp(a, "any") != 0)) {
                        online::note(c.channel ? PC_LocFormat(TR("windows.channel_of_online_ch_n_moves", "Channel {0} of {1}; {2} online. /ch N moves, /ch new opens one."),
                                                   { std::to_string(c.channel), std::to_string(c.players.size()), std::to_string(c.total) })
                                             : PC_LocFormat(TR("windows.not_in_a_town_online_ch", "Not in a town ({0} online). /ch N picks the next town's channel."), { std::to_string(c.total) }));
                    }
                    else {
                        online::request_channel(n);
                    }
                    close_chat();
                }
                else if (std::strncmp(g_chat_text, "/p ", 3) == 0) { // ("/p text": the party only)
                    if (const char* why = online::say_party(g_chat_text + 3)) {
                        online::note(PC_LocFormat(TR("windows.party_note", "Party: {0}"), { why }));
                    }
                    close_chat();
                }
                else if (g_chat_text[0]) { // (plain text, or "/s text": everyone)
                    online::say(std::strncmp(g_chat_text, "/s ", 3) == 0 ? g_chat_text + 3 : g_chat_text, true);
                    close_chat();
                }
                else {
                    g_chat_focus = true; // an empty Enter keeps the box open
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                close_chat();
            }
        }
    }
    ImGui::End();
}

// The mail and board boxes take only what the game's font can show.
int shown_letters(ImGuiInputTextCallbackData* d)
{
    return d->EventChar == '\n' || PC_FontShows(d->EventChar) ? 0 : 1;
}

// Mail (F6): to another player in the session; it lands in their desktop mailbox (the game has
// no keyboard of its own for writing, so it is written here). The keyboard goes to this window
// while it is open.
int g_mail_to = -1;          // a peer in view; -2: g_mail_known, someone out of view (an mmo server)
std::string g_mail_known;
char g_mail_title[online::kMailTitleMax + 1];
char g_mail_body[online::kMailBodyMax + 1];
std::string g_mail_status;

void close_mail()
{
    g_mail_visible = false;
    input::block_keyboard(false);
}

void draw_mail()
{
    ImGui::SetNextWindowSize(ImVec2(px(420.0f), px(0.0f)), ImGuiCond_FirstUseEver);
    bool open = true;
    if (!ImGui::Begin(TR("windows.mail_f6", "Mail (F6)###mail"), &open)) {
        ImGui::End();
        if (!open) {
            close_mail();
        }
        return;
    }
    online::RemotePlayer rp[net::kMaxPeers];
    int n = online::remote_players(rp, net::kMaxPeers);
    std::string to_name = TR("windows.choose", "(choose)");
    std::vector<std::string> known = online::known_players();
    for (int i = 0; i < n; i++) {
        if (rp[i].peer == g_mail_to) {
            to_name = rp[i].name;
        }
    }
    if (g_mail_to == -2) {
        to_name = g_mail_known;
    }
    if (ImGui::BeginCombo(TR("windows.to_combo", "To"), to_name.c_str())) {
        for (int i = 0; i < n; i++) {
            if (ImGui::Selectable(rp[i].name, rp[i].peer == g_mail_to)) {
                g_mail_to = rp[i].peer;
            }
        }
        if (!known.empty()) {
            ImGui::SeparatorText(TR("windows.not_nearby", "Not nearby"));
        }
        for (const std::string& k : known) {
            ImGui::PushID(k.c_str());
            if (ImGui::Selectable(k.c_str(), g_mail_to == -2 && g_mail_known == k)) {
                g_mail_to = -2;
                g_mail_known = k;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::InputText(TR("windows.subject", "Subject"), g_mail_title, sizeof g_mail_title, ImGuiInputTextFlags_CallbackCharFilter, shown_letters);
    ImGui::InputTextMultiline("##body", g_mail_body, sizeof g_mail_body, ImVec2(-1.0f, 160.0f), ImGuiInputTextFlags_CallbackCharFilter, shown_letters);
    ImGui::TextDisabled("%s", TR("windows.lines_wrap_at_about_32_characters", "Lines wrap at about 32 characters in the mailbox."));
    bool ready = (g_mail_to >= 0 || g_mail_to == -2) && g_mail_title[0] && g_mail_body[0];
    ImGui::BeginDisabled(!ready);
    if (ImGui::Button(TR("windows.send", "Send"))) {
        if (g_mail_to == -2 ? online::send_mail_known(g_mail_known, g_mail_title, g_mail_body)
                            : online::send_mail(g_mail_to, g_mail_title, g_mail_body)) {
            g_mail_status = PC_LocFormat(TR("windows.sent_to", "Sent to {0}."), { to_name });
            g_mail_title[0] = 0;
            g_mail_body[0] = 0;
        }
        else {
            g_mail_status = PC_LocFormat(TR("windows.isnt_online", "{0} isn't online."), { to_name });
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextUnformatted(g_mail_status.c_str());
    ImGui::End();
    if (!open) {
        close_mail();
    }
}

// Board posts (F8): to a players' thread, or a new one; everyone in the session gets it, and the
// desktop's own board shows it (the game has no keyboard for writing).
int g_bbs_thread = -1; // index into the thread titles; -1: a new thread
char g_bbs_new_thread[online::kBbsThreadMax + 1];
char g_bbs_title[online::kBbsTitleMax + 1];
char g_bbs_body[online::kBbsBodyMax + 1];
std::string g_bbs_status;

void close_bbs()
{
    g_bbs_visible = false;
    input::block_keyboard(false);
}

void draw_bbs()
{
    ImGui::SetNextWindowSize(ImVec2(px(440.0f), px(0.0f)), ImGuiCond_FirstUseEver);
    bool open = true;
    if (!ImGui::Begin(TR("windows.board_f8", "Board (F8)###board"), &open)) {
        ImGui::End();
        if (!open) {
            close_bbs();
        }
        return;
    }
    std::vector<std::string> threads;
    for (const online::BbsPost& p : online::bbs_posts()) {
        if (std::find(threads.begin(), threads.end(), p.thread) == threads.end()) {
            threads.push_back(p.thread);
        }
    }
    if (g_bbs_thread >= (int)threads.size()) {
        g_bbs_thread = -1;
    }
    if (ImGui::BeginCombo(TR("windows.thread", "Thread"), g_bbs_thread < 0 ? TR("windows.new_thread_choice", "(new thread)") : threads[g_bbs_thread].c_str())) {
        if (ImGui::Selectable(TR("windows.new_thread_choice", "(new thread)"), g_bbs_thread < 0)) {
            g_bbs_thread = -1;
        }
        for (int i = 0; i < (int)threads.size(); i++) {
            if (ImGui::Selectable(threads[i].c_str(), i == g_bbs_thread)) {
                g_bbs_thread = i;
            }
        }
        ImGui::EndCombo();
    }
    if (g_bbs_thread < 0) {
        ImGui::InputText(TR("windows.new_thread_title", "New thread"), g_bbs_new_thread, sizeof g_bbs_new_thread, ImGuiInputTextFlags_CallbackCharFilter, shown_letters);
    }
    ImGui::InputText(TR("windows.title", "Title"), g_bbs_title, sizeof g_bbs_title, ImGuiInputTextFlags_CallbackCharFilter, shown_letters);
    ImGui::InputTextMultiline("##bbsbody", g_bbs_body, sizeof g_bbs_body, ImVec2(-1.0f, 160.0f), ImGuiInputTextFlags_CallbackCharFilter, shown_letters);
    ImGui::TextDisabled("%s", TR("windows.lines_wrap_at_about_38_characters", "Lines wrap at about 38 characters on the board."));
    std::string thread = g_bbs_thread < 0 ? std::string(g_bbs_new_thread) : threads[g_bbs_thread];
    const online::Status st = online::status();
    bool ready = !thread.empty() && g_bbs_title[0] && g_bbs_body[0] && st.connected && st.failed.empty();
    ImGui::BeginDisabled(!ready);
    if (ImGui::Button(TR("windows.post", "Post"))) {
        online::post_bbs(thread, g_bbs_title, g_bbs_body);
        g_bbs_status = PC_LocFormat(TR("windows.posted_in", "Posted in {0}."), { thread });
        g_bbs_title[0] = 0;
        g_bbs_body[0] = 0;
        g_bbs_new_thread[0] = 0;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextUnformatted(g_bbs_status.c_str());
    ImGui::End();
    if (!open) {
        close_bbs();
    }
}

// The loot window's pad state (loot_pad), shared by the input update and the drawing.
std::mutex g_roll_mutex;
std::vector<int> g_roll_open;      // the rolls to choose in, as last drawn
Clock::time_point g_roll_drawn;    // when (a UI mod's window, or none, in its place: no pad here)
bool g_roll_pad = false;           // the window has the pad
int g_roll_id = -1, g_roll_col = 0; // the choice picked: the roll, 0 need, 1 greed, 2 pass
uint16_t g_roll_last = 0;          // the buttons as they were
uint16_t g_roll_held = 0;          // pressed here: kept from the game until let go

// The game's OK and Cancel (its controls can swap them).
void roll_buttons(uint16_t* ok, uint16_t* cancel)
{
    *ok = ps2::PAD_CROSS;
    *cancel = ps2::PAD_CIRCLE;
    auto p = ps2::ui_state_latest();
    if (p && p->valid) {
        auto bits = [&](int i) {
            unsigned a = p->pad_assign[i]; // (its two bytes swapped)
            return (uint16_t)(((a & 0xff) << 8) | ((a >> 8) & 0xff));
        };
        if (bits(5) && bits(6)) {
            *ok = bits(5);
            *cancel = bits(6);
        }
    }
}

uint16_t loot_pad(uint16_t buttons)
{
    std::lock_guard<std::mutex> lock(g_roll_mutex);
    const uint16_t pressed = buttons & ~g_roll_last;
    g_roll_last = buttons;
    g_roll_held &= buttons;
    const bool shown = !g_roll_open.empty() && Clock::now() - g_roll_drawn < std::chrono::milliseconds(500);
    if (!shown) {
        g_roll_pad = false;
    }
    else if ((pressed & ps2::PAD_R3) && !(buttons & ps2::PAD_L3)) { // (L3 + R3 is the toolbar's)
        g_roll_pad = !g_roll_pad;
        g_roll_held |= ps2::PAD_R3;
        g_roll_id = g_roll_open[0];
        g_roll_col = 0;
    }
    else if (g_roll_pad) {
        uint16_t ok, cancel;
        roll_buttons(&ok, &cancel);
        const uint16_t mine = ps2::PAD_UP | ps2::PAD_DOWN | ps2::PAD_LEFT | ps2::PAD_RIGHT | ok | cancel;
        g_roll_held |= pressed & mine;
        size_t at = std::find(g_roll_open.begin(), g_roll_open.end(), g_roll_id) - g_roll_open.begin();
        if (at >= g_roll_open.size()) { // (its time ran out: the first of the rest, nothing chosen by a press meant for it)
            g_roll_id = g_roll_open[0];
            g_roll_col = 0;
        }
        else if (pressed & cancel) {
            g_roll_pad = false;
        }
        else if (pressed & ok) {
            online::loot_choose(g_roll_id, g_roll_col + 1);
            g_roll_open.erase(g_roll_open.begin() + at);
            if (g_roll_open.empty()) {
                g_roll_pad = false; // (the last one: the pad is the game's again)
            }
            else {
                g_roll_id = g_roll_open[std::min(at, g_roll_open.size() - 1)];
                g_roll_col = 0;
            }
        }
        else if (pressed & ps2::PAD_LEFT) {
            g_roll_col = std::max(0, g_roll_col - 1);
        }
        else if (pressed & ps2::PAD_RIGHT) {
            g_roll_col = std::min(2, g_roll_col + 1);
        }
        else if ((pressed & ps2::PAD_UP) && at > 0) {
            g_roll_id = g_roll_open[at - 1];
        }
        else if ((pressed & ps2::PAD_DOWN) && at + 1 < g_roll_open.size()) {
            g_roll_id = g_roll_open[at + 1];
        }
        if (g_roll_pad) {
            g_roll_held |= buttons & mine; // (held since before R3 too: Kite doesn't walk on)
        }
    }
    return buttons & ~g_roll_held;
}

// What a pad control is called on what the player uses: the pad's own name for it, or the key.
std::string control_name(const char* control, const char* fallback)
{
    input::ControlBindings b;
    if (!input::bindings_of(control, &b)) {
        return fallback;
    }
    if (input::last_device() != "pad") {
        return b.keys.empty() ? fallback : b.keys[0];
    }
    if (b.pad.empty()) {
        return fallback;
    }
    const std::string type = input::pad_type();
    static const char* const kFace[4][4] = { { "a", "A", "Cross", "B" }, { "b", "B", "Circle", "A" }, { "x", "X", "Square", "Y" }, { "y", "Y", "Triangle", "X" } };
    for (const auto& f : kFace) {
        if (b.pad[0] == f[0]) {
            return type == "playstation" ? f[2] : type == "nintendo" ? f[3] : f[1];
        }
    }
    return b.pad[0] == "rightstick" ? "R3" : b.pad[0] == "leftstick" ? "L3" : b.pad[0];
}

const char* button_control(uint16_t bit)
{
    switch (bit) {
    case ps2::PAD_CROSS: return "cross";
    case ps2::PAD_CIRCLE: return "circle";
    case ps2::PAD_SQUARE: return "square";
    case ps2::PAD_TRIANGLE: return "triangle";
    default: return "";
    }
}

// Loot rolls: the items someone in the party found, each need, greed or pass on its own, then
// who won. Drops come back to back, so every open roll is listed, oldest first.
void draw_loot(const std::vector<online::LootOffer>& offers)
{
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, px(60.0f)), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(px(340.0f), px(0.0f)), ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(io.DisplaySize.x, io.DisplaySize.y * 0.6f)); // (a long list scrolls)
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse
        | ImGuiWindowFlags_NoFocusOnAppearing;
    static int shown = -1; // the roll last scrolled to
    int open = 0, picked = -1, col = 0;
    bool pad;
    {
        std::lock_guard<std::mutex> lock(g_roll_mutex);
        g_roll_open.clear();
        for (const online::LootOffer& lo : offers) {
            if (!lo.decided && !lo.chosen) {
                open++;
                g_roll_open.push_back(lo.id);
            }
        }
        g_roll_drawn = Clock::now();
        pad = g_roll_pad && open > 0;
        if (pad) {
            picked = g_roll_id;
            col = g_roll_col;
        }
    }
    if (open) {
        ps2::ui_state_want(); // (which buttons are the game's OK and Cancel: roll_buttons)
    }
    if (pad) {
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.85f, 0.3f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, px(2.0f));
    }
    char title[48];
    std::snprintf(title, sizeof title, open > 1 ? TR("windows.loot_to_choose", "Loot: %d to choose###roll") : TR("windows.loot", "Loot###roll"), open);
    if (ImGui::Begin(title, nullptr, fl)) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", TR("windows.need_beats_greed_otherwise_the_higher", "Need beats greed; otherwise the higher roll (1-100) wins."));
        ImGui::PopTextWrapPos();
        if (open) {
            if (pad) {
                uint16_t ok, cancel;
                roll_buttons(&ok, &cancel);
                ImGui::Text(TR("windows.s_pick_s_choose_s_back", "%s: pick   %s: choose   %s: back"), input::last_device() == "pad" ? TR("windows.d_pad", "D-pad") : TR("windows.arrows", "Arrows"),
                    control_name(button_control(ok), "OK").c_str(), control_name(button_control(cancel), "Cancel").c_str());
            }
#ifndef __EMSCRIPTEN__
            else if (touch::in_use()) {} // (its buttons are tapped)
#endif
            else {
                ImGui::Text(TR("windows.press_s_to_choose", "Press %s to choose"), control_name("r3", "R3").c_str());
            }
        }
        static const PC_LocText kChoice[4] = { PC_LOC_AS_IS(""), TRN("windows.need", "Need"), TRN("windows.greed", "Greed"), TRN("windows.pass", "Pass") };
        for (size_t i = 0; i < offers.size(); i++) {
            const online::LootOffer& lo = offers[i];
            ImGui::PushID(lo.id);
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%s", lo.name.c_str());
            if (!lo.decided) {
                ImGui::SameLine();
                ImGui::TextDisabled("%ds", lo.seconds_left);
            }
            if (lo.decided) {
                ImGui::TextUnformatted(lo.result.c_str());
            }
            else if (lo.chosen) {
                ImGui::Text(TR("windows.waiting_for_the_party", "%s - waiting for the party..."), PC_LocUiText(kChoice[lo.choice >= 1 && lo.choice <= 3 ? lo.choice : 0]));
            }
            else {
                for (int c = 1; c <= 3; c++) {
                    if (c > 1) {
                        ImGui::SameLine();
                    }
                    const bool here = lo.id == picked && c == col + 1;
                    if (here) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 0.8f, 0.25f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.05f, 0.05f, 1.0f));
                    }
                    if (ImGui::Button(PC_LocUiText(kChoice[c]), ImVec2(px(96.0f), 0))) {
                        online::loot_choose(lo.id, c);
                    }
                    if (here) {
                        ImGui::PopStyleColor(2);
                        if (shown != picked) {
                            ImGui::SetScrollHereY(0.5f);
                        }
                    }
                }
            }
            ImGui::PopID();
        }
        shown = picked;
    }
    ImGui::End();
    if (pad) {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
}

// With a lobby (--lobby) and no session running: its sessions, to join, or host one.
void draw_lobby(bool ended)
{
    static bool asked = false;
    net::Config d = online::defaults();
    if (d.lobby.empty()) {
        if (!ended) {
            ImGui::TextWrapped("%s", TR("windows.offline_with_no_lobby", "Offline, with no lobby to list games from. Choose The World on the desktop to join a server "
                               "by its address or host a game, or set a lobby there (Game list from)."));
        }
        return;
    }
    if (!asked) {
        asked = true;
        online::refresh_lobby();
    }
    if (ended) {
        ImGui::Separator();
    }
    ImGui::Text(TR("windows.online_now_from_the_lobby_s", "Online now, from the lobby %s"), d.lobby.c_str());
    online::LobbyView v = online::lobby_view();
    ImGui::BeginDisabled(v.busy);
    if (ImGui::Button(v.busy ? TR("windows.looking", "Looking...###refresh") : TR("windows.refresh", "Refresh###refresh"))) {
        online::refresh_lobby();
    }
    ImGui::EndDisabled();
    if (host::own_server_there()) { // (not in a browser or on a phone)
        static bool failed = false;
        ImGui::SameLine();
        ImGui::BeginDisabled(v.busy || !online::can_host());
        if (ImGui::Button(TR("windows.host_a_game", "Host a game"))) {
            failed = !online::host_session();
        }
        ImGui::EndDisabled();
        if (!online::can_host()) {
            ImGui::TextDisabled("%s", TR("windows.hosting_starts_from_a_town", "Hosting starts from a town."));
        }
        else if (failed) {
            ImGui::TextDisabled("%s", TR("windows.couldnt_host_the_log_says_why", "Couldn't host (the log says why)."));
        }
    }
    if (!v.error.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), "%s", PC_LocGameToUi(v.error).c_str());
    }
    else if (v.fetched && v.sessions.empty()) {
        ImGui::TextDisabled("%s", TR("windows.nothing_is_listed_right_now", "Nothing is listed right now."));
    }
    const uint32_t ours = net::content_short(online::defaults().content);
    for (const net::LobbySession& s : v.sessions) {
        ImGui::PushID((int)s.id);
        bool full = s.players >= s.max;
        // Its game data, mods included, must be ours (looks may differ): else the host refuses us.
        bool other = s.content != ours;
#ifdef __EMSCRIPTEN__
        bool no_browsers = s.ws.empty(); // (a game's session, or a server without a public WebSocket)
#else
        bool no_browsers = false;
        other = other && s.mods.empty(); // (one with mods can send them: host/server_mods.h)
#endif
        ImGui::BeginDisabled(full || other || no_browsers);
        if (ImGui::Button(full ? TR("windows.full", "Full###join") : other ? TR("windows.other_mods", "Other mods###join") : no_browsers ? TR("windows.no_browsers", "No browsers###join") : TR("windows.join", "Join###join"))) {
            online::join_lobby_session(s);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Text(s.official ? TR("windows.s_official_server_d_d", "%s  (official server, %d/%d)") : s.server ? TR("windows.s_server_d_d", "%s  (server, %d/%d)") : TR("windows.ss_game_d_d", "%s's game  (%d/%d)"), s.name.c_str(), s.players, s.max);
        if (!s.mods.empty() || other) {
            ImGui::TextDisabled(TR("windows.mods_that_change_the_game", "    mods that change the game: %s%s"), s.mods.empty() ? TR("windows.none", "none") : s.mods.c_str(), other ? TR("windows.yours_differ", " (yours differ)") : "");
        }
        ImGui::PopID();
    }
}

// Players out of view, those blocked, and the terms (in the online window).
void draw_safety()
{
    if (!ImGui::CollapsingHeader(TR("safety.header", "Block or report###safety"))) {
        return;
    }
    static std::string chosen;
    std::vector<std::string> known = online::known_players();
    if (std::find(known.begin(), known.end(), chosen) == known.end()) {
        chosen.clear();
    }
    ImGui::SetNextItemWidth(px(160.0f));
    if (ImGui::BeginCombo("##known", chosen.empty() ? TR("safety.not_nearby", "A player not nearby") : chosen.c_str())) {
        for (const std::string& k : known) {
            if (ImGui::Selectable(k.c_str(), k == chosen)) {
                chosen = k;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::PushID("known");
    ImGui::BeginDisabled(chosen.empty());
    ImGui::SameLine();
    if (ImGui::Button(TR("safety.block", "Block"))) {
        online::block(chosen);
    }
    ImGui::SameLine();
    if (ImGui::Button(TR("safety.report", "Report..."))) {
        open_report(chosen);
    }
    ImGui::EndDisabled();
    ImGui::PopID();
    std::vector<std::string> blocked = online::blocked();
    if (blocked.empty()) {
        ImGui::TextDisabled("%s", TR("safety.none_blocked", "You haven't blocked anyone."));
    }
    for (const std::string& b : blocked) {
        ImGui::PushID(b.c_str());
        if (ImGui::SmallButton(TR("safety.unblock", "Unblock"))) {
            online::unblock(b);
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(b.c_str());
        ImGui::PopID();
    }
    if (ImGui::Button(TR("safety.read_terms", "Terms of use"))) {
        show_terms();
    }
}

void draw_online()
{
    ImGui::SetNextWindowSize(ImVec2(px(380), px(260)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(px(100), px(80)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(TR("windows.online_f4", "Online (F4)###online"), &g_online_visible)) {
        ImGui::End();
        return;
    }
    online::Status st = online::status();
    if (!st.active) {
        draw_lobby(false);
    }
    else {
        if (st.own_server && st.connected) {
            ImGui::Text(TR("windows.hosting_on_udp_port_as", "Hosting on UDP port %u as %s"), st.port, st.name.c_str());
        }
        else if (st.connected) {
            ImGui::Text(st.port ? TR("windows.joined_as", "Joined %s:%u as %s") : TR("windows.joined_as_no_port", "Joined %s%.0u as %s"), st.address.c_str(), st.port, st.name.c_str());
        }
        else if (st.failed.empty()) {
            ImGui::Text(st.port ? TR("windows.joining", "Joining %s:%u ...") : TR("windows.joining_no_port", "Joining %s%.0u ..."), st.address.c_str(), st.port);
        }
        if (!st.failed.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), TR("windows.session_ended", "Session ended: %s"), PC_LocGameToUi(st.failed).c_str());
            draw_lobby(true);
        }
        ImGui::Separator();
        if (online::Channels ch = online::channels(); ch.known) {
            // Town channels (an mmo server): ours, and a button for each other one, a new one
            if (ch.channel) {
                ImGui::Text(TR("windows.channel_of_online", "Channel %d of %d   (%d online)"), ch.channel, (int)ch.players.size(), ch.total);
                for (int i = 0; i < (int)ch.players.size(); i++) {
                    ImGui::PushID(i);
                    char label[48];
                    std::snprintf(label, sizeof label, "%d: %d/%d", i + 1, ch.players[i], ch.cap);
                    ImGui::BeginDisabled(i + 1 == ch.channel || (ch.cap > 0 && ch.players[i] >= ch.cap));
                    if (ImGui::SmallButton(label)) {
                        online::request_channel(i + 1);
                    }
                    ImGui::EndDisabled();
                    ImGui::PopID();
                    ImGui::SameLine();
                }
                if (ImGui::SmallButton(TR("windows.new", "New"))) {
                    online::request_channel((int)ch.players.size() + 1);
                }
            }
            else {
                ImGui::Text(TR("windows.online", "%d online"), ch.total);
                ImGui::TextDisabled("%s", TR("windows.town_channels_ch_n_in_chat", "Town channels: /ch N in chat picks the next town's."));
            }
            ImGui::Separator();
        }
        auto is_server = [&](int id) { return std::find(st.server_peers.begin(), st.server_peers.end(), id) != st.server_peers.end(); };
        size_t players = 0;
        for (const net::PeerInfo& p : st.peers) {
            players += is_server(p.id) ? 0 : 1;
        }
        if (players == 0 && st.failed.empty()) {
            ImGui::TextDisabled("%s", st.own_server ? TR("windows.waiting_for_players_to_join", "Waiting for players to join.") : TR("windows.no_one_else_here_yet", "No one else here yet."));
        }
        // An invitation waiting for an answer.
        int from = -1;
        std::string from_name;
        if (online::invite_pending(&from, &from_name)) {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), TR("windows.invites_you_to_their_party", "%s invites you to their party."), from_name.c_str());
            if (ImGui::Button(TR("windows.accept", "Accept"))) {
                online::answer_invite(true);
            }
            ImGui::SameLine();
            if (ImGui::Button(TR("windows.decline", "Decline"))) {
                online::answer_invite(false);
            }
        }
        {
            online::Party pt = online::party();
            if (pt.in) {
                ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.6f, 1.0f), pt.leading ? TR("windows.you_lead_a_party_of_your", "You lead a party of %d. Your Chaos Gate takes them along.")
                                                                              : TR("windows.youre_in_a_party_of_you", "You're in a party of %d. You follow its leader's Chaos Gate."),
                    (int)pt.members.size());
                if (ImGui::Button(pt.leading ? TR("windows.break_up_the_party", "Break up the party###leave") : TR("windows.leave_the_party", "Leave the party###leave"))) {
                    online::leave_party();
                }
            }
        }
        online::RemotePlayer rp[net::kMaxPeers];
        int nrp = online::remote_players(rp, net::kMaxPeers);
        static const char* const kCast[18] = { "Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone", "Piros",
            "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba" };
        online::Party party = online::party();
        auto in_party = [&](int id) { return std::find(party.members.begin(), party.members.end(), id) != party.members.end(); };
        online::looks::View looks = online::looks::view();
        for (const net::PeerInfo& p : st.peers) {
            if (is_server(p.id)) { // a dedicated server (a hub or its instance), not a player
                if (p.rtt_ms >= 0) {
                    ImGui::TextDisabled(TR("windows.server_ms", "%-20s (server)  %d ms"), p.name.c_str(), p.rtt_ms);
                }
                else {
                    ImGui::TextDisabled(TR("windows.server", "%-20s (server)"), p.name.c_str());
                }
                continue;
            }
            std::string pname = p.name; // their character's name once they send it
            for (int i = 0; i < nrp; i++) {
                if (rp[i].peer == p.id && rp[i].name[0]) {
                    pname = rp[i].name;
                }
            }
            if (p.rtt_ms >= 0) {
                ImGui::Text("%-20s %s  %d ms", pname.c_str(), p.id == net::kHost ? TR("windows.host", "(host)") : "      ", p.rtt_ms);
            }
            else {
                ImGui::Text("%-20s %s", pname.c_str(), p.id == net::kHost ? TR("windows.host", "(host)") : "");
            }
            // Parties: the leader (or anyone not yet in one) invites; party members are marked.
            ImGui::SameLine();
            if (in_party(p.id)) {
                ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.6f, 1.0f), "%s", p.id == party.leader ? TR("windows.leader", "[leader]") : TR("windows.party_tag", "[party]"));
            }
            else if ((!party.in || party.leading) && (int)party.members.size() < online::kPartyMax) {
                ImGui::PushID(p.id);
                if (ImGui::SmallButton(TR("windows.invite", "Invite"))) {
                    online::invite(p.id);
                }
                ImGui::PopID();
            }
            // Town presence: their body and where they are (port/game/net_presence.cpp shows them in your town).
            for (int i = 0; i < nrp; i++) {
                if (rp[i].peer != p.id) {
                    continue;
                }
                const char* body = rp[i].has_info && rp[i].body >= 0 && rp[i].body < 18 ? (rp[i].body == 0 ? TR("windows.kite", "Kite") : kCast[rp[i].body]) : "?";
                if (rp[i].has_state && rp[i].state.area >= 0 && rp[i].state.area <= 2) {
                    if (rp[i].state.area == 0) {
                        ImGui::TextDisabled(TR("windows.as_in_a_town_town", "    as %s, in a town (town %d)"), body, rp[i].state.town);
                    }
                    else {
                        ImGui::TextDisabled("%s", rp[i].state.area == 1 ? PC_LocFormat(TR("windows.as_in_a_field", "    as {0}, in a field"), { body }).c_str()
                                                                         : PC_LocFormat(TR("windows.as_in_a_dungeon", "    as {0}, in a dungeon"), { body }).c_str());
                    }
                }
                else {
                    ImGui::TextDisabled(TR("windows.as_not_in_the_world_yet", "    as %s, not in the world yet"), body);
                }
            }
            if (online::moderated()) { // (on a line of their own: the one above is full)
                ImGui::PushID(p.id);
                ImGui::Indent(px(28.0f));
                if (ImGui::SmallButton(TR("safety.block", "Block"))) {
                    online::block(pname);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton(TR("safety.report", "Report..."))) {
                    open_report(pname);
                }
                ImGui::Unindent(px(28.0f));
                ImGui::PopID();
            }
            // Their shared look (port/net/looks.cpp): what it is and whether it's in use here.
            for (const online::looks::PeerView& lv : looks.peers) {
                if (lv.peer != p.id) {
                    continue;
                }
                if (!lv.body.empty()) {
                    ImGui::TextDisabled(TR("windows.look", "    look: %s"), lv.body.c_str());
                }
                if (!lv.portrait.empty()) {
                    ImGui::TextDisabled(TR("windows.portrait", "    portrait: %s"), lv.portrait.c_str());
                }
                if (!lv.voice.empty()) {
                    ImGui::TextDisabled(TR("windows.voice", "    voice: %s"), lv.voice.c_str());
                }
            }
        }
        if (online::moderated()) {
            draw_safety();
        }
        // Ours: what our mods' look of our character gives the others, or why it can't.
        if (ImGui::CollapsingHeader(TR("windows.shared_looks", "Shared looks###sharedlooks"))) {
            if (!looks.send && !looks.receive) {
                ImGui::TextDisabled("%s", TR("windows.off_looks_off_everyone_looks_as", "Off (--looks off): everyone looks as each game's own files have them."));
            }
            else {
                ImGui::TextWrapped("%s", !looks.send ? TR("windows.yours_arent_sent_looks_receive", "Yours aren't sent (--looks receive).")
                        : looks.self.empty() ? TR("windows.your_mods_give_your_character_no", "Your mods give your character no look of their own to share.")
                                             : PC_LocFormat(TR("windows.yours", "Yours: {0}"), { looks.self }).c_str());
                for (const std::string& n : looks.notes) {
                    ImGui::TextWrapped("%s", n.c_str());
                }
                if (!looks.receive) {
                    ImGui::TextDisabled("%s", TR("windows.others_arent_used_looks_send", "Others' aren't used (--looks send)."));
                }
            }
        }
    }
    ImGui::End();
}

namespace {
enum class After { Nothing, Chat, Mail, Board, Write };
bool g_terms_open = false;
After g_terms_after = After::Nothing; // what opens once they're accepted
std::string g_write_thread;           // After::Write: the thread ("" a new one)
bool g_write_mail;                     // ... or a mail
std::string g_report_name;            // whom the report window is about ("" closed)
int g_report_why = 0;
bool g_report_block = true;
char g_report_note[online::kChatMax + 1];

bool ask_terms(After then)
{
    if (online::terms_accepted()) {
        return false;
    }
    g_terms_open = true;
    g_terms_after = then;
    return true;
}

// A window in the middle of the picture for a question.
bool begin_question(const char* id, float width)
{
    float rx = 0, ry = 0, rw = ImGui::GetIO().DisplaySize.x, rh = ImGui::GetIO().DisplaySize.y;
    host::picture_window_rect(&rx, &ry, &rw, &rh);
    ImGui::SetNextWindowPos(ImVec2(rx + rw * 0.5f, ry + rh * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(rw * 0.96f, rh * 0.96f)); // (a small screen: it scrolls)
    ImGui::SetNextWindowBgAlpha(0.95f);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.35f, 0.75f, 1.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(16), px(12)));
    bool shown = ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse
        | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushTextWrapPos(std::min(px(width), rw * 0.88f));
    return shown;
}

void end_question()
{
    ImGui::PopTextWrapPos();
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void question_title(const char* s)
{
    ImGui::SetWindowFontScale(1.25f);
    ImGui::TextWrapped("%s", s);
    ImGui::SetWindowFontScale(1.0f);
}
} // namespace

// The game's own page opens, with our screen keyboard for a controller (software_keyboard.cpp). The
// browser has none: a controller's player gets the window there.
static void start_writing()
{
#ifdef __EMSCRIPTEN__
    if (input::last_device() == "pad") {
        if (g_write_mail) {
            open_mail();
            return;
        }
        open_bbs();
        g_bbs_thread = -1;
        std::vector<std::string> threads; // (as draw_bbs lists them)
        for (const online::BbsPost& p : online::bbs_posts()) {
            if (std::find(threads.begin(), threads.end(), p.thread) == threads.end()) {
                if (p.thread == g_write_thread) {
                    g_bbs_thread = (int)threads.size();
                }
                threads.push_back(p.thread);
            }
        }
        return;
    }
#endif
    online::board_answer();
}

void board_request_update()
{
    std::string thread;
    bool mail = false;
    if (!online::board_asked(&thread, &mail) || !online::started()) {
        return;
    }
    g_write_thread = thread;
    g_write_mail = mail;
    if (!ask_terms(After::Write)) {
        start_writing();
    }
}

bool terms_ok()
{
    return !ask_terms(After::Nothing);
}

void show_terms()
{
    g_terms_open = true;
    g_terms_after = After::Nothing;
}

bool terms_asking()
{
    return g_terms_open;
}

void draw_terms()
{
    if (!g_terms_open) {
        return;
    }
    const bool accepted = online::terms_accepted(); // (read again, from the online window)
    bool yes = false, no = false;
    if (begin_question("##terms", 460)) {
        question_title(TR("terms.title", "Terms of use for chat"));
        ImGui::TextWrapped("%s", TR("terms.intro", "Chat, private messages, mail, board posts, character names and shared looks reach other players. When you use them:"));
        const char* const rules[] = {
            TR("terms.harassment", "Don't harass, threaten or bully anyone, and don't post hate about who people are."),
            TR("terms.sexual", "Don't post sexual content. Anything that sexualizes or endangers children is forbidden."),
            TR("terms.violence", "Don't encourage violence, self-harm or anything illegal."),
            TR("terms.private", "Don't share other people's private information, spam, scam, or pretend to be someone else or the staff."),
        };
        for (const char* r : rules) {
            ImGui::Bullet();
            ImGui::SameLine();
            ImGui::TextWrapped("%s", r);
        }
        ImGui::TextWrapped("%s", TR("terms.staff", "A server's staff can mute, remove or ban players who break these terms."));
        ImGui::TextWrapped("%s", TR("terms.report", "You can block or report any player: click their name in the chat, or open Online (F4). A report sends the staff what that player wrote to everyone and to you in the last hour."));
        ImGui::Spacing();
        if (accepted) {
            no = ImGui::Button(TR("terms.close", "Close###no"));
        }
        else {
            yes = ImGui::Button(TR("terms.accept", "I accept###yes"));
            ImGui::SameLine();
            no = ImGui::Button(TR("terms.not_now", "Not now###no"));
        }
    }
    end_question();
    if (!yes && !no) {
        return;
    }
    g_terms_open = false;
    const After then = g_terms_after;
    g_terms_after = After::Nothing;
    if (yes) {
        online::accept_terms();
        if (online::started()) {
            then == After::Chat ? open_chat() : then == After::Mail ? open_mail() : then == After::Board ? open_bbs() : then == After::Write ? start_writing() : (void)0;
        }
    }
}

void open_report(const std::string& name)
{
    ImGui::GetIO().ClearEventsQueue(); // (as the chat box)
    ImGui::GetIO().ClearInputKeys();
    g_report_name = name;
    g_report_why = 0;
    g_report_block = true;
    g_report_note[0] = 0;
    input::block_keyboard(true);
}

bool report_asking()
{
    return !g_report_name.empty();
}

void close_report()
{
    if (report_asking()) {
        g_report_name.clear();
        input::block_keyboard(false);
    }
}

void draw_report()
{
    if (!report_asking()) {
        return;
    }
    if (!online::moderated()) { // (the session ended)
        close_report();
        return;
    }
    // (the staff read the reasons in English, whatever language the player has)
    static const char* const kWhy[] = { "harassment", "hate", "sexual", "violence", "spam", "name/look", "other" };
    const char* const why[] = { TR("safety.why_harassment", "Harassment or threats"), TR("safety.why_hate", "Hate"), TR("safety.why_sexual", "Sexual content"),
        TR("safety.why_violence", "Violence or self-harm"), TR("safety.why_spam", "Spam or scams"), TR("safety.why_name", "Their name or look"), TR("safety.why_other", "Something else") };
    bool send = false, cancel = false;
    if (begin_question("##report", 380)) {
        question_title(PC_LocFormat(TR("safety.report_title", "Report {0}"), { g_report_name }).c_str());
        for (int i = 0; i < 7; i++) {
            ImGui::RadioButton(why[i], &g_report_why, i);
        }
        const size_t head = std::strlen(kWhy[g_report_why]) + 2, room = online::report_room(g_report_name);
        ImGui::SetNextItemWidth(px(340.0f));
        ImGui::InputTextWithHint("##note", TR("safety.note", "What happened? (you can leave this empty)"), g_report_note, std::min(sizeof g_report_note, room > head ? room - head + 1 : 1));
        ImGui::Checkbox(TR("safety.also_block", "Block them too"), &g_report_block);
        ImGui::TextWrapped("%s", TR("safety.what_goes", "The staff also get what they wrote to everyone and to you in the last hour."));
        ImGui::Spacing();
        send = ImGui::Button(TR("safety.send", "Send report###send"));
        ImGui::SameLine();
        cancel = ImGui::Button(TR("join.cancel", "Cancel###cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape);
    }
    end_question();
    if (send) {
        const std::string name = g_report_name;
        online::report(name, std::string(kWhy[g_report_why]) + (g_report_note[0] ? std::string(": ") + g_report_note : std::string()));
        if (g_report_block) {
            online::block(name);
        }
    }
    if (send || cancel) {
        close_report();
    }
}

// Mail and board posts take the keyboard while they are open (as the chat box).
void open_mail()
{
    if (ask_terms(After::Mail)) {
        return;
    }
    ImGui::GetIO().ClearEventsQueue(); // as the chat box: no stale keys typed in
    ImGui::GetIO().ClearInputKeys();
    g_mail_visible = true;
    g_mail_status.clear();
    input::block_keyboard(true);
}

void open_bbs()
{
    if (ask_terms(After::Board)) {
        return;
    }
    ImGui::GetIO().ClearEventsQueue();
    ImGui::GetIO().ClearInputKeys();
    g_bbs_visible = true;
    g_bbs_status.clear();
    input::block_keyboard(true);
}

void open_chat()
{
    if (ask_terms(After::Chat)) {
        return;
    }
    // Chat: the keyboard types into the box until it closes. ImGui sees every event but only
    // runs while a window shows, so drop what piled up meanwhile (an Enter there, the game's
    // Start, would send an empty line and close the box at once).
    ImGui::GetIO().ClearEventsQueue();
    ImGui::GetIO().ClearInputKeys();
    g_chat_open = true;
    g_chat_focus = true;
    input::block_keyboard(true);
}

// The connection, where a player sees it (2026-12-18: the party log's one line was easily
// missed). A joined game hears the server at least every 100 ms (net.cpp kKeepaliveMs), so 2 s of
// silence is a link in trouble: a banner counts down to the session's end (Config::timeout_ms).
// When a session that was joined ends, a panel says why until OK or 30 s, then a badge stays in
// the corner until a session starts again.
namespace {
constexpr int kQuietWarnMs = 2000;
constexpr double kEndedPanelS = 30.0;
enum class Conn { None, Quiet, Ended };
Conn g_conn = Conn::None;
online::Status g_conn_st;
bool g_was_joined = false;   // this session was joined (an end is news, a failed join is on the desktop)
bool g_ended_seen = false;   // the panel was shown for this end (OK or timed out): the badge now
double g_ended_at = -1.0;
} // namespace

bool connection_notice_update()
{
    online::Status st = online::status();
    if (st.active && st.connected && st.failed.empty()) {
        g_was_joined = true;
        g_ended_seen = false;
        g_ended_at = -1.0;
    }
    Conn was = g_conn;
    g_conn = Conn::None;
    if (st.active && st.connected && st.failed.empty() && st.quiet_ms >= kQuietWarnMs) {
        g_conn = Conn::Quiet;
    }
    else if (st.active && g_was_joined && !st.failed.empty()) {
        g_conn = Conn::Ended;
    }
    else if (!st.active) {
        g_was_joined = false;
    }
    if (g_conn != was) {
        ps2_log("[online] connection notice: %s", g_conn == Conn::Quiet ? "the server is quiet" : g_conn == Conn::Ended ? "the session ended" : "none");
    }
    g_conn_st = st;
    return g_conn != Conn::None;
}

void draw_connection_notice()
{
    float rx = 0, ry = 0, rw = ImGui::GetIO().DisplaySize.x, rh = ImGui::GetIO().DisplaySize.y;
    host::picture_window_rect(&rx, &ry, &rw, &rh);
    const ImVec4 amber(1.0f, 0.78f, 0.3f, 1.0f), red(1.0f, 0.42f, 0.35f, 1.0f);
    const ImGuiWindowFlags still = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing
        | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings;
    if (g_conn == Conn::Quiet) {
        int left = std::max(0, (g_conn_st.timeout_ms - g_conn_st.quiet_ms + 999) / 1000);
        ImGui::SetNextWindowPos(ImVec2(rx + rw * 0.5f, ry + rh * 0.06f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.85f);
        ImGui::PushStyleColor(ImGuiCol_Border, amber);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
        if (ImGui::Begin("##conn_quiet", nullptr, still | ImGuiWindowFlags_NoInputs)) {
            ImGui::TextColored(amber, "%s", TR("windows.connection_to_the_server_lost", "Connection to the server lost"));
            ImGui::Text(TR("windows.waiting_for_it_to_answer_d", "Waiting for it to answer... (%d s)"), left);
        }
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        return;
    }
    if (g_conn != Conn::Ended) {
        return;
    }
    double now = ImGui::GetTime();
    if (g_ended_at < 0.0) {
        g_ended_at = now;
    }
    if (!g_ended_seen && now - g_ended_at > kEndedPanelS) {
        g_ended_seen = true;
    }
    if (!g_ended_seen) {
        ImGui::SetNextWindowPos(ImVec2(rx + rw * 0.5f, ry + rh * 0.4f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowBgAlpha(0.92f);
        ImGui::PushStyleColor(ImGuiCol_Border, red);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(16), px(12)));
        if (ImGui::Begin("##conn_ended", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav)) {
            ImGui::SetWindowFontScale(1.25f);
            ImGui::TextColored(red, "%s", TR("windows.disconnected_from_the_server", "Disconnected from the server"));
            ImGui::SetWindowFontScale(1.0f);
            ImGui::Spacing();
            std::string why = g_conn_st.failed;
            if (!why.empty() && why[0] >= 'a' && why[0] <= 'z') {
                why[0] = static_cast<char>(why[0] - 'a' + 'A');
            }
            ImGui::Text("%s.", why.c_str());
            ImGui::TextDisabled("%s", TR("windows.you_are_no_longer_playing_online", "You are no longer playing online. Choose The World on the desktop to join again."));
            ImGui::Spacing();
            if (ImGui::Button("OK", ImVec2(px(90), 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                g_ended_seen = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();
        return;
    }
    // The badge: top right of the picture, for as long as the session stays ended
    ImGui::SetNextWindowPos(ImVec2(rx + rw - px(8), ry + px(8)), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.7f);
    if (ImGui::Begin("##conn_badge", nullptr, still | ImGuiWindowFlags_NoInputs)) {
        ImGui::TextColored(red, "%s", TR("windows.offline_disconnected", "Offline: disconnected"));
    }
    ImGui::End();
}

namespace {
constexpr double kAskS = 90.0, kSaidS = 20.0; // (no answer in that time is a no)
enum class Joining { None, Ask, Later, Started, Said };
Joining g_joining = Joining::None;
discord::Join g_join;
std::string g_join_said;
bool g_join_connected = false; // what's said is that it worked: gone once they're in The World
bool g_join_playing = false; // asked while in The World: it joins once they've logged out
double g_join_since = 0.0;

void join_step(Joining to, std::string said = std::string())
{
    static const char* const kNames[] = { "none", "ask", "wait for the log out", "joining", "said" };
    g_joining = to;
    g_join_said = std::move(said);
    g_join_connected = false;
    g_join_since = ImGui::GetTime();
    ps2_log("[online] a friend's Join: %s", kNames[static_cast<int>(to)]);
}

void join_go()
{
    if (!online::join_public_session(g_join.session)) {
        join_step(Joining::Said, PC_LocFormat(TR("join.failed", "Couldn't join {0}: {1}"), { g_join.name, PC_LocGameToUi(online::status().failed) }));
        return;
    }
#ifndef __EMSCRIPTEN__
    host::sign_in_joining();
#endif
    join_step(Joining::Started);
}

bool in_the_world()
{
    imoq_presence p {};
    return ps2::presence_get(&p) && p.playing;
}
} // namespace

bool join_asking()
{
    return g_joining == Joining::Ask;
}

bool join_notice_update()
{
    discord::Join got;
    if (discord::take_join(&got)) {
        g_join = std::move(got);
        const online::Shown on = online::shown();
        const online::Status st = online::status();
        if (!g_join.error.empty()) {
            join_step(Joining::Said, g_join.error);
        }
        else if (on.on && on.session == g_join.session.id) {
            join_step(Joining::Said, PC_LocFormat(TR("join.already", "You're already on {0}."), { g_join.name }));
        }
        else if ((g_join_playing = in_the_world()) || (st.active && st.failed.empty())) {
            join_step(Joining::Ask);
        }
        else {
            join_go();
        }
    }
    const double here = ImGui::GetTime() - g_join_since;
    if (g_joining == Joining::Later && !in_the_world()) {
        join_go();
    }
    else if (g_joining == Joining::Started) {
        const online::Status st = online::status();
        if (!st.failed.empty()) {
            join_step(Joining::Said, PC_LocFormat(TR("join.failed", "Couldn't join {0}: {1}"), { g_join.name, PC_LocGameToUi(st.failed) }));
        }
        else if (!st.active) {
            join_step(Joining::None);
        }
        else if (st.connected) {
            join_step(Joining::Said, PC_LocFormat(TR("join.connected", "Connected to {0}. Log in to The World to play."), { g_join.name }));
            g_join_connected = true;
        }
    }
    else if ((g_joining == Joining::Ask && here > kAskS) || (g_joining == Joining::Said && (here > kSaidS || (g_join_connected && in_the_world())))) {
        join_step(Joining::None);
    }
    return g_joining != Joining::None;
}

void draw_join_notice()
{
    if (g_joining == Joining::None) {
        return;
    }
    float rx = 0, ry = 0, rw = ImGui::GetIO().DisplaySize.x, rh = ImGui::GetIO().DisplaySize.y;
    host::picture_window_rect(&rx, &ry, &rw, &rh);
    const bool ask = g_joining == Joining::Ask;
    ImGui::SetNextWindowPos(ImVec2(rx + rw * 0.5f, ry + rh * (ask ? 0.4f : 0.06f)), ImGuiCond_Always, ImVec2(0.5f, ask ? 0.5f : 0.0f));
    ImGui::SetNextWindowBgAlpha(0.92f);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.35f, 0.75f, 1.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(16), px(12)));
    if (ImGui::Begin("##friend_join", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing)) {
        ImGui::PushTextWrapPos(std::min(px(360), rw * 0.8f));
        auto text = [](const std::string& s) { ImGui::TextWrapped("%s", s.c_str()); };
        const ImVec2 wide(px(90), 0);
        if (ask) {
            ImGui::SetWindowFontScale(1.25f);
            text(PC_LocFormat(TR("join.ask", "Join {0}?"), { g_join.name }));
            ImGui::SetWindowFontScale(1.0f);
            text(g_join_playing ? TR("join.log_out_first", "You're in The World. Choose Join, then save and log out: you'll join as soon as you're out.")
                                : TR("join.leaves", "You'll leave the server or game you're in now."));
            ImGui::Spacing();
            if (ImGui::Button(TR("join.join", "Join###join"), wide)) {
                if (g_join_playing) {
                    join_step(Joining::Later);
                }
                else {
                    join_go();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button(TR("join.cancel", "Cancel###cancel"), wide)) {
                join_step(Joining::None);
            }
        }
        else if (g_joining == Joining::Later) {
            text(PC_LocFormat(TR("join.waiting", "You'll join {0} once you log out of The World."), { g_join.name }));
            if (ImGui::Button(TR("join.cancel", "Cancel###cancel"), wide)) {
                join_step(Joining::None);
            }
        }
        else if (g_joining == Joining::Started) {
            text(PC_LocFormat(TR("join.joining", "Joining {0}..."), { g_join.name }));
        }
        else if (g_joining == Joining::Said) {
            text(g_join_said);
            if (ImGui::Button("OK", wide)) {
                join_step(Joining::None);
            }
        }
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

namespace {
server_mods::Phase g_server_mods = server_mods::Phase::kNone;
bool g_go_back = false, g_go_back_seen = false; // (the server's mods are still on, and it's been left)
} // namespace

bool server_mods_update()
{
    g_server_mods = server_mods::update();
    const online::Status st = online::status();
    const bool on = st.active && st.failed.empty();
    if (on) {
        g_go_back_seen = false;
    }
    // (once they've saved and logged out, and read why the session ended)
    const bool ended_panel = g_conn == Conn::Ended && !g_ended_seen;
    g_go_back = server_mods::playing() && !on && !g_go_back_seen && !in_the_world() && !ended_panel;
    return g_server_mods != server_mods::Phase::kNone || g_go_back;
}

bool server_mods_asking()
{
    return g_server_mods != server_mods::Phase::kNone || g_go_back;
}

void draw_server_mods()
{
    using server_mods::Phase;
    if (!server_mods_asking()) {
        return;
    }
    float rx = 0, ry = 0, rw = ImGui::GetIO().DisplaySize.x, rh = ImGui::GetIO().DisplaySize.y;
    host::picture_window_rect(&rx, &ry, &rw, &rh);
    ImGui::SetNextWindowPos(ImVec2(rx + rw * 0.5f, ry + rh * 0.4f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.95f);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.35f, 0.75f, 1.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(16), px(12)));
    if (ImGui::Begin("##server_mods", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushTextWrapPos(std::min(px(380), rw * 0.8f));
        auto text = [](const std::string& s) { ImGui::TextWrapped("%s", s.c_str()); };
        auto title = [&](const char* s) {
            ImGui::SetWindowFontScale(1.25f);
            text(s);
            ImGui::SetWindowFontScale(1.0f);
        };
        auto megabytes = [](size_t n) {
            char b[32];
            std::snprintf(b, sizeof b, "%.1f", std::max(0.1, static_cast<double>(n) / 1e6));
            return std::string(b);
        };
        const net::ModsOffer o = server_mods::offer();
        if (g_server_mods == Phase::kOffered) {
            const bool here = server_mods::here();
            title(TR("servermods.title", "This server plays with mods"));
            text(PC_LocFormat(TR("servermods.names", "Mods: {0}"), { o.mods }));
            text(here ? std::string(TR("servermods.here", "You got them before. The game starts again with them and joins."))
                      : PC_LocFormat(TR("servermods.ask", "The server can send them ({0} MB). The game then starts again with them and joins. They're only used here: your own mods stay as they are."), { megabytes(o.size) }));
            ImGui::TextDisabled("%s", TR("servermods.trust", "Only take mods from servers you trust."));
            ImGui::Spacing();
            if (ImGui::Button(here ? TR("servermods.join", "Restart and join###get") : TR("servermods.get", "Get and join###get"))) {
                server_mods::accept();
            }
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetItemDefaultFocus();
            }
            ImGui::SameLine();
            if (ImGui::Button(TR("join.cancel", "Cancel###cancel"))) {
                server_mods::refuse();
            }
        }
        else if (g_server_mods == Phase::kGetting) {
            title(TR("servermods.getting", "Getting the server's mods"));
            const std::string label = megabytes(o.done) + " / " + megabytes(o.size) + " MB";
            ImGui::ProgressBar(o.size ? static_cast<float>(o.done) / static_cast<float>(o.size) : 0.0f, ImVec2(std::min(px(340), rw * 0.7f), 0), label.c_str());
            if (ImGui::Button(TR("join.cancel", "Cancel###cancel"))) {
                server_mods::refuse();
            }
        }
        else if (g_server_mods == Phase::kChecking) {
            text(TR("servermods.checking", "Checking the server's mods..."));
        }
        else if (g_server_mods == Phase::kRestarting) {
            text(TR("servermods.restarting", "Starting again..."));
        }
        else {
            title(TR("servermods.left", "You're still playing with a server's mods"));
            text(TR("servermods.back", "Start again to have your own mods back. The next time you open the game it has them too."));
            ImGui::Spacing();
            if (ImGui::Button(TR("servermods.restart", "Restart now###back"))) {
                server_mods::leave();
            }
            ImGui::SameLine();
            if (ImGui::Button(TR("servermods.later", "Later###later"))) {
                g_go_back_seen = true;
            }
        }
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

} // namespace host::overlay::online_ui
