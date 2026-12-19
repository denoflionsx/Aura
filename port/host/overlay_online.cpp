// The overlay's online windows: Kite's look (F7), pickup toasts, the chat (T), mail (F6), the board
// (F8), loot rolls and the session and lobby window (F4). Shared by the native overlay
// (debug_overlay.cpp: its keys, its Online menu and the drawing calls) and the browser build's own
// overlay: nothing here uses SDL or Vulkan, only ImGui, the overlay's scale (px) and the online code.
#include "host/overlay_online.h"

#include "host/debug_overlay.h"
#include "host/host.h"
#include "host/input.h"
#include "include/pc_hud.h"
#include "net/looks.h"
#include "net/online.h"
#include "ps2/auto_attack.h"
#include "ps2/game_hooks.h"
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
    static const char* const kCast[18] = { "Kite (his own)", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone", "Piros",
        "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba" };
    if (id >= 0 && id < 18) {
        return kCast[id];
    }
    static char name[64][40];
    if (id >= 18 && id < 18 + 64 && imoq_mod_body(id - 18, nullptr, 0, name[id - 18], sizeof(name[0]), nullptr, nullptr)) {
        std::strcat(name[id - 18], " (mod)");
        return name[id - 18];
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
        const char* name;
        int hue, sat, val; // relative to the game's colours
    };
    // Kite's clothes are red-orange, his hair teal (about 175 degrees), his skin about 25.
    static const Preset kClothes[] = { { "Default", 0, 100, 100 }, { "Azure", -160, 100, 100 }, { "Emerald", 110, 100, 100 },
        { "Violet", -100, 100, 100 }, { "Rose", -30, 100, 100 }, { "Gold", 40, 110, 105 }, { "Shadow", 0, 35, 60 }, { "Snow", 0, 15, 130 } };
    static const Preset kHair[] = { { "Default", 0, 100, 100 }, { "Black", 0, 25, 30 }, { "Brown", -150, 70, 60 }, { "Blond", -130, 65, 125 },
        { "Red", 180, 90, 90 }, { "Silver", 0, 8, 130 }, { "Blue", 45, 100, 100 }, { "Pink", 145, 70, 120 } };
    static const Preset kSkin[] = { { "Default", 0, 100, 100 }, { "Pale", 0, 55, 112 }, { "Fair", 0, 75, 106 }, { "Tan", -4, 125, 85 },
        { "Brown", -6, 120, 62 }, { "Dark", -8, 110, 42 } };
    struct Group {
        const char* name;
        const Preset* presets;
        int count;
    };
    static const Group kGroups[LOOK_GROUPS] = { { "Clothes", kClothes, 8 }, { "Hair", kHair, 8 }, { "Skin", kSkin, 6 } };

    ImGui::SetNextWindowSize(ImVec2(px(420), px(560)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(px(120), px(60)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Kite's look (F7)", &g_look_visible)) {
        ImGui::End();
        return;
    }
    int look[LOOK_COUNT];
    imoq_look_get(look);
    bool changed = false;
    for (int g = 0; g < LOOK_GROUPS; g++) {
        int* v = look + g * LOOK_PER_GROUP;
        ImGui::PushID(g);
        ImGui::SeparatorText(kGroups[g].name);
        for (int i = 0; i < kGroups[g].count; i++) {
            if (i % 4) {
                ImGui::SameLine();
            }
            const Preset& p = kGroups[g].presets[i];
            if (ImGui::Button(p.name, ImVec2(px(90), 0))) {
                v[LOOK_HUE] = p.hue;
                v[LOOK_SAT] = p.sat;
                v[LOOK_VAL] = p.val;
                changed = true;
            }
        }
        changed |= ImGui::SliderInt("Hue", &v[LOOK_HUE], -180, 180, "%+d\xc2\xb0");
        changed |= ImGui::SliderInt("Saturation", &v[LOOK_SAT], 0, 200, "%d%%");
        changed |= ImGui::SliderInt("Brightness", &v[LOOK_VAL], 25, 150, "%d%%");
        ImGui::PopID();
    }
    ImGui::SeparatorText("Body");
    if (ImGui::Combo("##body", &g_body_choice, [](void*, int i) { return body_label(i); }, nullptr, 18 + std::clamp(imoq_mod_body_count(), 0, 64))) {
        changed = true;
    }
    int active = imoq_body_active();
    int pending = imoq_body_change_pending();
    if (pending >= 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Changing to %s when Kite is free to move...", body_label(pending));
    }
    else if (active >= 0 && active != g_body_choice) {
        if (ImGui::Button("Change now (reloads the area)")) {
            imoq_body_change(g_body_choice);
        }
    }
    ImGui::TextDisabled("Only the look changes: Kite keeps his class and gear.");
    ImGui::Separator();
    bool alt = look[LOOK_ALT] != 0;
    if (ImGui::Checkbox("Start from the game's other Kite palette", &alt)) {
        look[LOOK_ALT] = alt;
        changed = true;
    }
    ImGui::TextDisabled("Changes show on Kite straight away.");
    if (changed) {
        imoq_look_set(look);
        save_look(look);
    }
    ImGui::End();
}

// Online session (F4): who is connected (port/net/online.cpp).
// Chat (T): a line to send to the other players, and the last lines said. Shown while typing and
// for a while after a line arrives. The keyboard drives nothing in the game meanwhile.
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

// The top left corner (the party's panels are along the bottom left, the map top
// right), below the co-op label if it shows (top: where that ends).
void draw_chat(float top)
{
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(px(12.0f), top + px(12.0f)), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(px(460.0f), px(0.0f)), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(g_chat_open ? 0.75f : 0.35f);
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoFocusOnAppearing | (g_chat_open ? 0 : ImGuiWindowFlags_NoInputs);
    if (ImGui::Begin("##chat", nullptr, fl)) {
        std::vector<online::ChatLine> log = online::chat_log();
        const size_t shown = g_chat_open ? 16 : 6; // (open: room for a server command's answer)
        size_t from = log.size() > shown ? log.size() - shown : 0;
        for (size_t i = from; i < log.size(); i++) {
            ImVec4 c = log[i].tell ? ImVec4(0.95f, 0.6f, 1.0f, 1.0f) : log[i].self ? ImVec4(0.6f, 0.85f, 1.0f, 1.0f) : ImVec4(1.0f, 0.9f, 0.6f, 1.0f);
            if (log[i].tell) { // (a private line: who it's to, or from)
                ImGui::TextColored(c, log[i].self ? "To %s%s:" : "%s%s tells you:", log[i].self ? "" : online::staff_tag(log[i].staff), log[i].self ? log[i].to.c_str() : log[i].name.c_str());
            }
            else if (log[i].name == "*") { // (the game's own notes)
                ImGui::TextColored(c, "*");
            }
            else { // ("[Party]" or "[All]": request 42)
                bool party = log[i].channel == "party";
                ImGui::TextColored(party ? ImVec4(0.55f, 1.0f, 0.6f, 1.0f) : log[i].staff ? ImVec4(1.0f, 0.95f, 0.2f, 1.0f) : c, "[%s] %s%s:", party ? "Party" : "All", online::staff_tag(log[i].staff), log[i].name.c_str());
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
            if (ImGui::InputTextWithHint("##say", "Say something (/p party, /tell name, /ch channel; Enter sends, Esc closes)", g_chat_text, sizeof g_chat_text,
                    ImGuiInputTextFlags_EnterReturnsTrue)) {
                if (std::strncmp(g_chat_text, "/tell ", 6) == 0 || std::strncmp(g_chat_text, "/t ", 3) == 0) {
                    // "/tell name text": a private line (online::tell); its refusal in the log
                    const char* p = std::strchr(g_chat_text, ' ') + 1;
                    const char* sp = std::strchr(p, ' ');
                    const char* why = sp ? online::tell(std::string(p, sp), sp + 1) : "/tell name text";
                    if (why) {
                        online::note(std::string("Tell: ") + why);
                    }
                    close_chat();
                }
                else if (std::strcmp(g_chat_text, "/ch") == 0 || std::strncmp(g_chat_text, "/ch ", 4) == 0) {
                    // "/ch N": town channel N; "/ch new", "/ch any"; "/ch" alone says where we are
                    const char* a = g_chat_text[3] ? g_chat_text + 4 : "";
                    online::Channels c = online::channels();
                    int n = std::strcmp(a, "new") == 0 ? (int)c.players.size() + 1 : std::strcmp(a, "any") == 0 ? 0 : *a ? std::atoi(a) : -1;
                    if (!c.known) {
                        online::note("Channels: only on a server that has them.");
                    }
                    else if (n < 0 || (n == 0 && std::strcmp(a, "any") != 0)) {
                        online::note(c.channel ? "Channel " + std::to_string(c.channel) + " of " + std::to_string(c.players.size()) + "; " + std::to_string(c.total)
                                                     + " online. /ch N moves, /ch new opens one."
                                               : "Not in a town (" + std::to_string(c.total) + " online). /ch N picks the next town's channel.");
                    }
                    else {
                        online::request_channel(n);
                    }
                    close_chat();
                }
                else if (std::strncmp(g_chat_text, "/p ", 3) == 0) { // ("/p text": the party only)
                    if (const char* why = online::say_party(g_chat_text + 3)) {
                        online::note(std::string("Party: ") + why);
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
    if (!ImGui::Begin("Mail (F6)", &open)) {
        ImGui::End();
        if (!open) {
            close_mail();
        }
        return;
    }
    online::RemotePlayer rp[net::kMaxPeers];
    int n = online::remote_players(rp, net::kMaxPeers);
    std::string to_name = "(choose)";
    std::vector<std::string> known = online::known_players();
    for (int i = 0; i < n; i++) {
        if (rp[i].peer == g_mail_to) {
            to_name = rp[i].name;
        }
    }
    if (g_mail_to == -2) {
        to_name = g_mail_known;
    }
    if (ImGui::BeginCombo("To", to_name.c_str())) {
        for (int i = 0; i < n; i++) {
            if (ImGui::Selectable(rp[i].name, rp[i].peer == g_mail_to)) {
                g_mail_to = rp[i].peer;
            }
        }
        if (!known.empty()) {
            ImGui::SeparatorText("Not nearby");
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
    ImGui::InputText("Subject", g_mail_title, sizeof g_mail_title);
    ImGui::InputTextMultiline("##body", g_mail_body, sizeof g_mail_body, ImVec2(-1.0f, 160.0f));
    ImGui::TextDisabled("Lines wrap at about 32 characters in the mailbox.");
    bool ready = (g_mail_to >= 0 || g_mail_to == -2) && g_mail_title[0] && g_mail_body[0];
    ImGui::BeginDisabled(!ready);
    if (ImGui::Button("Send")) {
        if (g_mail_to == -2 ? online::send_mail_known(g_mail_known, g_mail_title, g_mail_body)
                            : online::send_mail(g_mail_to, g_mail_title, g_mail_body)) {
            g_mail_status = "Sent to " + to_name + ".";
            g_mail_title[0] = 0;
            g_mail_body[0] = 0;
        }
        else {
            g_mail_status = to_name + " isn't online.";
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
    if (!ImGui::Begin("Board (F8)", &open)) {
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
    if (ImGui::BeginCombo("Thread", g_bbs_thread < 0 ? "(new thread)" : threads[g_bbs_thread].c_str())) {
        if (ImGui::Selectable("(new thread)", g_bbs_thread < 0)) {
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
        ImGui::InputText("New thread", g_bbs_new_thread, sizeof g_bbs_new_thread);
    }
    ImGui::InputText("Title", g_bbs_title, sizeof g_bbs_title);
    ImGui::InputTextMultiline("##bbsbody", g_bbs_body, sizeof g_bbs_body, ImVec2(-1.0f, 160.0f));
    ImGui::TextDisabled("Lines wrap at about 38 characters on the board.");
    std::string thread = g_bbs_thread < 0 ? std::string(g_bbs_new_thread) : threads[g_bbs_thread];
    bool ready = !thread.empty() && g_bbs_title[0] && g_bbs_body[0];
    ImGui::BeginDisabled(!ready);
    if (ImGui::Button("Post")) {
        online::post_bbs(thread, g_bbs_title, g_bbs_body);
        g_bbs_status = "Posted in " + thread + ".";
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
    else if ((pressed & ps2::PAD_R3) && !(buttons & (ps2::PAD_L1 | ps2::PAD_L3))) { // (L1 + R3 is auto-attack's, L3 + R3 the toolbar's)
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
    std::snprintf(title, sizeof title, open > 1 ? "Loot: %d to choose###roll" : "Loot###roll", open);
    if (ImGui::Begin(title, nullptr, fl)) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Need beats greed; otherwise the higher roll (1-100) wins.");
        ImGui::PopTextWrapPos();
        if (open) {
            if (pad) {
                uint16_t ok, cancel;
                roll_buttons(&ok, &cancel);
                ImGui::Text("%s: pick   %s: choose   %s: back", input::last_device() == "pad" ? "D-pad" : "Arrows",
                    control_name(button_control(ok), "OK").c_str(), control_name(button_control(cancel), "Cancel").c_str());
            }
            else {
                ImGui::Text("Press %s to choose", control_name("r3", "R3").c_str());
            }
        }
        static const char* kChoice[4] = { "", "Need", "Greed", "Pass" };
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
                ImGui::Text("%s - waiting for the party...", kChoice[lo.choice >= 1 && lo.choice <= 3 ? lo.choice : 0]);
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
                    if (ImGui::Button(kChoice[c], ImVec2(px(96.0f), 0))) {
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
            ImGui::TextWrapped("Offline, with no lobby to list games from. Choose The World on the desktop to join a server "
                               "by its address or host a game, or set a lobby there (Game list from).");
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
    ImGui::Text("Online now, from the lobby %s", d.lobby.c_str());
    online::LobbyView v = online::lobby_view();
    ImGui::BeginDisabled(v.busy);
    if (ImGui::Button(v.busy ? "Looking..." : "Refresh")) {
        online::refresh_lobby();
    }
#ifndef __EMSCRIPTEN__ // (a browser can't host)
    ImGui::SameLine();
    if (ImGui::Button("Host a game")) {
        online::host_session();
    }
#endif
    ImGui::EndDisabled();
    if (!v.error.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), "%s", v.error.c_str());
    }
    else if (v.fetched && v.sessions.empty()) {
        ImGui::TextDisabled("Nothing is listed right now.");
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
#endif
        ImGui::BeginDisabled(full || other || no_browsers);
        if (ImGui::Button(full ? "Full" : other ? "Other mods" : no_browsers ? "No browsers" : "Join")) {
            online::join_lobby_session(s);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Text(s.official ? "%s  (official server, %d/%d)" : s.server ? "%s  (server, %d/%d)" : "%s's game  (%d/%d)", s.name.c_str(), s.players, s.max);
        if (!s.mods.empty() || other) {
            ImGui::TextDisabled("    mods that change the game: %s%s", s.mods.empty() ? "none" : s.mods.c_str(), other ? " (yours differ)" : "");
        }
        ImGui::PopID();
    }
}

void draw_online()
{
    ImGui::SetNextWindowSize(ImVec2(px(380), px(260)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(px(100), px(80)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Online (F4)", &g_online_visible)) {
        ImGui::End();
        return;
    }
    online::Status st = online::status();
    if (!st.active) {
        draw_lobby(false);
    }
    else {
        if (st.host) {
            ImGui::Text("Hosting on UDP port %u as %s", st.port, st.name.c_str());
            if (!st.lobby.empty()) {
                ImGui::TextDisabled("%s", st.lobby.c_str());
            }
        }
        else if (st.connected) {
            ImGui::Text(st.port ? "Joined %s:%u as %s" : "Joined %s%.0u as %s", st.address.c_str(), st.port, st.name.c_str());
        }
        else if (st.failed.empty()) {
            ImGui::Text(st.port ? "Joining %s:%u ..." : "Joining %s%.0u ...", st.address.c_str(), st.port);
        }
        if (!st.failed.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), "Session ended: %s", st.failed.c_str());
            draw_lobby(true);
        }
        ImGui::Separator();
        if (online::Channels ch = online::channels(); ch.known) {
            // Town channels (an mmo server): ours, and a button for each other one, a new one
            if (ch.channel) {
                ImGui::Text("Channel %d of %d   (%d online)", ch.channel, (int)ch.players.size(), ch.total);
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
                if (ImGui::SmallButton("New")) {
                    online::request_channel((int)ch.players.size() + 1);
                }
            }
            else {
                ImGui::Text("%d online", ch.total);
                ImGui::TextDisabled("Town channels: /ch N in chat picks the next town's.");
            }
            ImGui::Separator();
        }
        auto is_server = [&](int id) { return std::find(st.server_peers.begin(), st.server_peers.end(), id) != st.server_peers.end(); };
        size_t players = 0;
        for (const net::PeerInfo& p : st.peers) {
            players += is_server(p.id) ? 0 : 1;
        }
        if (players == 0 && st.failed.empty()) {
            ImGui::TextDisabled(st.host ? "Waiting for players to join." : "No one else here yet.");
        }
        // An invitation waiting for an answer.
        int from = -1;
        std::string from_name;
        if (online::invite_pending(&from, &from_name)) {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "%s invites you to their party.", from_name.c_str());
            if (ImGui::Button("Accept")) {
                online::answer_invite(true);
            }
            ImGui::SameLine();
            if (ImGui::Button("Decline")) {
                online::answer_invite(false);
            }
        }
        {
            online::Party pt = online::party();
            if (pt.in) {
                ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.6f, 1.0f), pt.leading ? "You lead a party of %d. Your Chaos Gate takes them along."
                                                                              : "You're in a party of %d. You follow its leader's Chaos Gate.",
                    (int)pt.members.size());
                if (ImGui::Button(pt.leading ? "Break up the party" : "Leave the party")) {
                    online::leave_party();
                }
            }
        }
        online::RemotePlayer rp[net::kMaxPeers];
        int nrp = online::remote_players(rp, net::kMaxPeers);
        static const char* const kAreas[] = { "town", "field", "dungeon" };
        static const char* const kCast[18] = { "Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone", "Piros",
            "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba" };
        online::Party party = online::party();
        auto in_party = [&](int id) { return std::find(party.members.begin(), party.members.end(), id) != party.members.end(); };
        online::looks::View looks = online::looks::view();
        for (const net::PeerInfo& p : st.peers) {
            if (is_server(p.id)) { // a dedicated server (a hub or its instance), not a player
                if (p.rtt_ms >= 0) {
                    ImGui::TextDisabled("%-20s (server)  %d ms", p.name.c_str(), p.rtt_ms);
                }
                else {
                    ImGui::TextDisabled("%-20s (server)", p.name.c_str());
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
                ImGui::Text("%-20s %s  %d ms", pname.c_str(), p.id == net::kHost ? "(host)" : "      ", p.rtt_ms);
            }
            else {
                ImGui::Text("%-20s %s", pname.c_str(), p.id == net::kHost ? "(host)" : "");
            }
            // Parties: the leader (or anyone not yet in one) invites; party members are marked.
            ImGui::SameLine();
            if (in_party(p.id)) {
                ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.6f, 1.0f), p.id == party.leader ? "[leader]" : "[party]");
            }
            else if ((!party.in || party.leading) && (int)party.members.size() < online::kPartyMax) {
                ImGui::PushID(p.id);
                if (ImGui::SmallButton("Invite")) {
                    online::invite(p.id);
                }
                ImGui::PopID();
            }
            // Town presence: their body and where they are (port/game/net_presence.cpp shows them in your town).
            for (int i = 0; i < nrp; i++) {
                if (rp[i].peer != p.id) {
                    continue;
                }
                const char* body = rp[i].has_info && rp[i].body >= 0 && rp[i].body < 18 ? kCast[rp[i].body] : "?";
                if (rp[i].has_state && rp[i].state.area >= 0 && rp[i].state.area <= 2) {
                    ImGui::TextDisabled("    as %s, in a %s%s", body, kAreas[rp[i].state.area],
                        rp[i].state.area == 0 ? (" (town " + std::to_string(rp[i].state.town) + ")").c_str() : "");
                }
                else {
                    ImGui::TextDisabled("    as %s, not in the world yet", body);
                }
            }
            // Their shared look (port/net/looks.cpp): what it is and whether it's in use here.
            for (const online::looks::PeerView& lv : looks.peers) {
                if (lv.peer != p.id) {
                    continue;
                }
                if (!lv.body.empty()) {
                    ImGui::TextDisabled("    look: %s", lv.body.c_str());
                }
                if (!lv.voice.empty()) {
                    ImGui::TextDisabled("    voice: %s", lv.voice.c_str());
                }
            }
        }
        // Ours: what our mods' look of our character gives the others, or why it can't.
        if (ImGui::CollapsingHeader("Shared looks")) {
            if (!looks.send && !looks.receive) {
                ImGui::TextDisabled("Off (--looks off): everyone looks as each game's own files have them.");
            }
            else {
                ImGui::TextWrapped("%s", !looks.send ? "Yours aren't sent (--looks receive)."
                        : looks.self.empty() ? "Your mods give your character no look of their own to share."
                                             : ("Yours: " + looks.self).c_str());
                for (const std::string& n : looks.notes) {
                    ImGui::TextWrapped("%s", n.c_str());
                }
                if (!looks.receive) {
                    ImGui::TextDisabled("Others' aren't used (--looks send).");
                }
            }
        }
    }
    ImGui::End();
}

// Mail and board posts take the keyboard while they are open (as the chat box).
void open_mail()
{
    ImGui::GetIO().ClearEventsQueue(); // as the chat box: no stale keys typed in
    ImGui::GetIO().ClearInputKeys();
    g_mail_visible = true;
    g_mail_status.clear();
    input::block_keyboard(true);
}

void open_bbs()
{
    ImGui::GetIO().ClearEventsQueue();
    ImGui::GetIO().ClearInputKeys();
    g_bbs_visible = true;
    g_bbs_status.clear();
    input::block_keyboard(true);
}

void open_chat()
{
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
    bool guest = st.active && !st.host;
    if (guest && st.connected && st.failed.empty()) {
        g_was_joined = true;
        g_ended_seen = false;
        g_ended_at = -1.0;
    }
    Conn was = g_conn;
    g_conn = Conn::None;
    if (guest && st.connected && st.failed.empty() && st.quiet_ms >= kQuietWarnMs) {
        g_conn = Conn::Quiet;
    }
    else if (guest && g_was_joined && !st.failed.empty()) {
        g_conn = Conn::Ended;
    }
    else if (!st.active || st.host) {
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
            ImGui::TextColored(amber, "Connection to the server lost");
            ImGui::Text("Waiting for it to answer... (%d s)", left);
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
            ImGui::TextColored(red, "Disconnected from the server");
            ImGui::SetWindowFontScale(1.0f);
            ImGui::Spacing();
            std::string why = g_conn_st.failed;
            if (!why.empty() && why[0] >= 'a' && why[0] <= 'z') {
                why[0] = static_cast<char>(why[0] - 'a' + 'A');
            }
            ImGui::Text("%s.", why.c_str());
            ImGui::TextDisabled("You are no longer playing online. Choose The World on the desktop to join again.");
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
        ImGui::TextColored(red, "Offline: disconnected");
    }
    ImGui::End();
}

} // namespace host::overlay::online_ui
