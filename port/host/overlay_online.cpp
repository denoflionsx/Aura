// The overlay's online windows: Kite's look (F7), pickup toasts, the chat (T), mail (F6), the board
// (F8), loot rolls and the session and lobby window (F4). Shared by the native overlay
// (debug_overlay.cpp: its keys, its Online menu and the drawing calls) and the browser build's own
// overlay: nothing here uses SDL or Vulkan, only ImGui, the overlay's scale (px) and the online code.
#include "host/overlay_online.h"

#include "host/debug_overlay.h"
#include "host/host.h"
#include "host/input.h"
#include "include/pc_hud.h"
#include "include/pc_loc.h"
#include "net/looks.h"
#include "net/online.h"
#include "ps2/game_hooks.h"
#include "ps2/ps2.h"
#include "ps2/ui_state_host.h"

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
    ImGui::TextDisabled(TR("windows.only_the_look_changes_kite_keeps", "Only the look changes: Kite keeps his class and gear."));
    ImGui::Separator();
    bool alt = look[LOOK_ALT] != 0;
    if (ImGui::Checkbox(TR("windows.start_from_the_games_other_kite", "Start from the game's other Kite palette"), &alt)) {
        look[LOOK_ALT] = alt;
        changed = true;
    }
    ImGui::TextDisabled(TR("windows.changes_show_on_kite_straight_away", "Changes show on Kite straight away."));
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

// Quick pickup's toasts (issue #6, the Game page's Quick pickup): each item a pickup put straight into
// Kite's items (menu.cpp PcQuickTake) shows as a line just above where the message window comes,
// newest at the bottom, for three seconds, fading out the last half second. They take no input.
// A UI mod hides them with hud.hide("pickup_toast") (drawing its own from on("pickup")).
struct PickupToast {
    std::string text;
    double t0;
};
std::vector<PickupToast> g_pickup_toasts;
constexpr double kToastLife = 3.0;

bool pickup_toasts_update()
{
    imoq_ui_pickup p[16];
    int n = ps2::ui_state_pickup_toast_take(p, 16);
    double now = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    for (int i = 0; i < n; i++) {
        std::string t = p[i].count > 1 ? PC_LocFormat(TR("windows.obtained_x", "Obtained {0} x{1}!"), { p[i].name, std::to_string(p[i].count) }) : PC_LocFormat(TR("windows.obtained", "Obtained {0}!"), { p[i].name });
        g_pickup_toasts.push_back({ t, -1.0 }); // (its clock starts when first drawn)
    }
    while (g_pickup_toasts.size() > 5) {
        g_pickup_toasts.erase(g_pickup_toasts.begin());
    }
    g_pickup_toasts.erase(std::remove_if(g_pickup_toasts.begin(), g_pickup_toasts.end(), [&](const PickupToast& t) { return t.t0 >= 0.0 && now - t.t0 > kToastLife; }),
        g_pickup_toasts.end());
    return !g_pickup_toasts.empty();
}

void draw_pickup_toasts()
{
    double now = ImGui::GetTime();
    for (PickupToast& t : g_pickup_toasts) {
        if (t.t0 < 0.0) {
            t.t0 = now;
        }
    }
    if (imoq_hud_hidden(PC_HUD_PICKUP_TOAST)) {
        return; // (a UI mod draws its own: they still run their course)
    }
    float rx = 0, ry = 0, rw = ImGui::GetIO().DisplaySize.x, rh = ImGui::GetIO().DisplaySize.y;
    host::picture_window_rect(&rx, &ry, &rw, &rh);
    float y = ry + rh * 0.70f;
    for (int i = static_cast<int>(g_pickup_toasts.size()) - 1; i >= 0; i--) {
        const PickupToast& t = g_pickup_toasts[static_cast<size_t>(i)];
        float age = static_cast<float>(now - t.t0);
        float a = age < kToastLife - 0.5 ? 1.0f : std::max(0.0f, static_cast<float>((kToastLife - age) / 0.5));
        ImGui::SetNextWindowPos(ImVec2(rx + rw * 0.5f, y), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
        ImGui::SetNextWindowBgAlpha(0.6f * a);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, a);
        char id[32];
        std::snprintf(id, sizeof id, "##pickup_toast%d", i);
        ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing
            | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin(id, nullptr, f)) {
            ImGui::TextColored(ImVec4(0.55f, 1.0f, 0.55f, 1.0f), "%s", t.text.c_str());
            y -= ImGui::GetWindowHeight() + px(4);
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }
}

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
                ImGui::TextColored(c, log[i].self ? TR("windows.to_line", "To %s%s:") : TR("windows.tells_you", "%s%s tells you:"), log[i].self ? "" : online::staff_tag(log[i].staff), log[i].self ? log[i].to.c_str() : log[i].name.c_str());
            }
            else if (log[i].name == "*") { // (the game's own notes)
                ImGui::TextColored(c, "*");
            }
            else { // ("[Party]" or "[All]": request 42)
                bool party = log[i].channel == "party";
                ImGui::TextColored(party ? ImVec4(0.55f, 1.0f, 0.6f, 1.0f) : log[i].staff ? ImVec4(1.0f, 0.95f, 0.2f, 1.0f) : c, "[%s] %s%s:", party ? TR("windows.party", "Party") : TR("windows.all", "All"), online::staff_tag(log[i].staff), log[i].name.c_str());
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
    ImGui::InputText(TR("windows.subject", "Subject"), g_mail_title, sizeof g_mail_title);
    ImGui::InputTextMultiline("##body", g_mail_body, sizeof g_mail_body, ImVec2(-1.0f, 160.0f));
    ImGui::TextDisabled(TR("windows.lines_wrap_at_about_32_characters", "Lines wrap at about 32 characters in the mailbox."));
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
        ImGui::InputText(TR("windows.new_thread_title", "New thread"), g_bbs_new_thread, sizeof g_bbs_new_thread);
    }
    ImGui::InputText(TR("windows.title", "Title"), g_bbs_title, sizeof g_bbs_title);
    ImGui::InputTextMultiline("##bbsbody", g_bbs_body, sizeof g_bbs_body, ImVec2(-1.0f, 160.0f));
    ImGui::TextDisabled(TR("windows.lines_wrap_at_about_38_characters", "Lines wrap at about 38 characters on the board."));
    std::string thread = g_bbs_thread < 0 ? std::string(g_bbs_new_thread) : threads[g_bbs_thread];
    bool ready = !thread.empty() && g_bbs_title[0] && g_bbs_body[0];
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

// Loot rolls: the items someone in the party found, each need, greed or pass on its own, then
// who won. Drops come back to back, so every open roll is listed, oldest first.
void draw_loot(const std::vector<online::LootOffer>& offers)
{
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, px(60.0f)), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(px(340.0f), px(0.0f)), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse
        | ImGuiWindowFlags_NoFocusOnAppearing;
    int open = 0;
    for (const online::LootOffer& lo : offers) {
        open += !lo.decided && !lo.chosen;
    }
    char title[48];
    std::snprintf(title, sizeof title, open > 1 ? TR("windows.loot_to_choose", "Loot: %d to choose###roll") : TR("windows.loot", "Loot###roll"), open);
    if (ImGui::Begin(title, nullptr, fl)) {
        ImGui::TextDisabled(TR("windows.need_beats_greed_otherwise_the_higher", "Need beats greed; otherwise the higher roll (1-100) wins."));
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
                    if (ImGui::Button(PC_LocUiText(kChoice[c]), ImVec2(px(96.0f), 0))) {
                        online::loot_choose(lo.id, c);
                    }
                }
            }
            ImGui::PopID();
        }
    }
    ImGui::End();
}

// With a lobby (--lobby) and no session running: its sessions, to join, or host one.
void draw_lobby(bool ended)
{
    static bool asked = false;
    net::Config d = online::defaults();
    if (d.lobby.empty()) {
        if (!ended) {
            ImGui::TextWrapped("%s", TR("windows.offline_start_the_game_with_host", "Offline. Start the game with --host to host a session, --join ADDRESS to join one, or --lobby "
                                     "ADDRESS to find sessions on a lobby server."));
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
    ImGui::Text(TR("windows.sessions_on_the_lobby", "Sessions on the lobby %s"), d.lobby.c_str());
    online::LobbyView v = online::lobby_view();
    ImGui::BeginDisabled(v.busy);
    if (ImGui::Button(v.busy ? TR("windows.looking", "Looking...###refresh") : TR("windows.refresh", "Refresh###refresh"))) {
        online::refresh_lobby();
    }
#ifndef __EMSCRIPTEN__ // (a browser can't host)
    ImGui::SameLine();
    if (ImGui::Button(TR("windows.host_a_session", "Host a session"))) {
        online::host_session();
    }
#endif
    ImGui::EndDisabled();
    if (!v.error.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), "%s", PC_LocGameToUi(v.error).c_str());
    }
    else if (v.fetched && v.sessions.empty()) {
        ImGui::TextDisabled(TR("windows.no_one_is_hosting_right_now", "No one is hosting right now."));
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
        if (ImGui::Button(full ? TR("windows.full", "Full###join") : other ? TR("windows.other_mods", "Other mods###join") : no_browsers ? TR("windows.no_browsers", "No browsers###join") : TR("windows.join", "Join###join"))) {
            online::join_lobby_session(s);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Text(TR("windows.s_session", "%s's session  (%d/%d)"), s.name.c_str(), s.players, s.max);
        if (!s.mods.empty() || other) {
            ImGui::TextDisabled(TR("windows.mods_that_change_the_game", "    mods that change the game: %s%s"), s.mods.empty() ? TR("windows.none", "none") : s.mods.c_str(), other ? TR("windows.yours_differ", " (yours differ)") : "");
        }
        ImGui::PopID();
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
        if (st.host) {
            ImGui::Text(TR("windows.hosting_on_udp_port_as", "Hosting on UDP port %u as %s"), st.port, st.name.c_str());
            if (!st.lobby.empty()) {
                ImGui::TextDisabled("%s", st.lobby.c_str());
            }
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
                ImGui::TextDisabled(TR("windows.town_channels_ch_n_in_chat", "Town channels: /ch N in chat picks the next town's."));
            }
            ImGui::Separator();
        }
        auto is_server = [&](int id) { return std::find(st.server_peers.begin(), st.server_peers.end(), id) != st.server_peers.end(); };
        size_t players = 0;
        for (const net::PeerInfo& p : st.peers) {
            players += is_server(p.id) ? 0 : 1;
        }
        if (players == 0 && st.failed.empty()) {
            ImGui::TextDisabled("%s", st.host ? TR("windows.waiting_for_players_to_join", "Waiting for players to join.") : TR("windows.no_one_else_here_yet", "No one else here yet."));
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
            // Their shared look (port/net/looks.cpp): what it is and whether it's in use here.
            for (const online::looks::PeerView& lv : looks.peers) {
                if (lv.peer != p.id) {
                    continue;
                }
                if (!lv.body.empty()) {
                    ImGui::TextDisabled(TR("windows.look", "    look: %s"), lv.body.c_str());
                }
                if (!lv.voice.empty()) {
                    ImGui::TextDisabled(TR("windows.voice", "    voice: %s"), lv.voice.c_str());
                }
            }
        }
        // Ours: what our mods' look of our character gives the others, or why it can't.
        if (ImGui::CollapsingHeader(TR("windows.shared_looks", "Shared looks###sharedlooks"))) {
            if (!looks.send && !looks.receive) {
                ImGui::TextDisabled(TR("windows.off_looks_off_everyone_looks_as", "Off (--looks off): everyone looks as each game's own files have them."));
            }
            else {
                ImGui::TextWrapped("%s", !looks.send ? TR("windows.yours_arent_sent_looks_receive", "Yours aren't sent (--looks receive).")
                        : looks.self.empty() ? TR("windows.your_mods_give_your_character_no", "Your mods give your character no look of their own to share.")
                                             : PC_LocFormat(TR("windows.yours", "Yours: {0}"), { looks.self }).c_str());
                for (const std::string& n : looks.notes) {
                    ImGui::TextWrapped("%s", n.c_str());
                }
                if (!looks.receive) {
                    ImGui::TextDisabled(TR("windows.others_arent_used_looks_send", "Others' aren't used (--looks send)."));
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

} // namespace host::overlay::online_ui
