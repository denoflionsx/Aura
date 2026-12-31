// The web build's ImGui: UI mods, a window for them, and the parts of the native overlay and input
// (port/host/debug_overlay.cpp, input.cpp: SDL and Vulkan) that UI mods and the host use. See
// web_overlay.h and docs/web.md.
#include "web/web_overlay.h"

#include "host/aura.h"
#include "host/config_file.h"
#include "host/debug_overlay.h"
#include "include/pc_loc.h"
#include "include/pc_unifont.h"
#include "ps2/loc.h"
#include "ps2/ps2.h"
#include "host/input.h"
#include "host/overlay_online.h"
#include "include/pc_hud.h"
#include "net/online.h"
#include "host/settings.h"
#include "host/ui_mods.h"
#include "ps2/auto_attack.h"
#include "ps2/ps2_log.h"
#include "ps2/text_input.h"
#include "include/pc_input.h"
#include "ps2/ui_state_host.h"
#include "render/scene_capture.h"
#include "web/wgpu_renderer.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#endif

#include "ps2/actions.h"
#include "ps2/targeting.h"

#include <imgui.h>
#include <imgui_impl_wgpu.h>

#include <emscripten/emscripten.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

// ImGui's context: built on the game's thread (frame, the input), its textures and the frame's
// copy drawn on the canvas's (render). One lock for both.
std::mutex g_mutex;
bool g_ready = false;
bool g_menu = false; // (`: the UI mods window)
bool g_keys_blocked = false; // (the chat, mail or board box has the keyboard: input::block_keyboard)
ImGuiStyle g_base_style;
float g_applied_scale = 0.0f;
const unsigned char* g_applied_font = nullptr;
unsigned g_fonts_gen = 0;
Clock::time_point g_last;
bool g_want_mouse = false, g_typing = false;
const char* g_last_device = "";
const char* sLastAction = "";
const char* sLastKeyDevice = nullptr;
bool g_has_pad = false;

// The last frame, as drawn: copies of its lists (the context's change at the next frame).
struct Copy {
    std::vector<ImDrawList*> lists;
    ImVec2 pos, size, scale;
};
Copy g_copy;
bool g_have_copy = false;

void drop_copy()
{
    for (ImDrawList* l : g_copy.lists) {
        IM_DELETE(l);
    }
    g_copy.lists.clear();
    g_have_copy = false;
}

// UI mods' textures (overlay::make_texture): made on the canvas's thread, where the device is; the
// game's thread hands out ids that the drawn copy's commands are mapped from.
constexpr unsigned long long kTexTag = 1ull << 62;
// (the renderer's pictures: the map's, the party's heads')
constexpr unsigned long long kMapId = kTexTag | 0xFFFFFFF0ull, kHeadsId = kTexTag | 0xFFFFFFF1ull;
struct NewTexture {
    unsigned long long id;
    int w, h;
    std::vector<unsigned int> rgba;
};
std::vector<NewTexture> g_new_textures;
std::vector<unsigned long long> g_freed_textures;
unsigned long long g_next_texture = 1;
struct MadeTexture {
    WGPUTexture tex = nullptr;
    WGPUTextureView view = nullptr;
};
std::unordered_map<unsigned long long, MadeTexture> g_textures; // (the canvas's thread)

// Autosave's notice (issue #7), as the native overlay shows it.
std::string g_autosave_notice;
bool g_autosave_ok = false;
Clock::time_point g_autosave_until;

ImGuiKey imgui_key(int sc)
{
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return static_cast<ImGuiKey>(ImGuiKey_A + (sc - SDL_SCANCODE_A));
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return static_cast<ImGuiKey>(ImGuiKey_1 + (sc - SDL_SCANCODE_1));
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) return static_cast<ImGuiKey>(ImGuiKey_F1 + (sc - SDL_SCANCODE_F1));
    switch (sc) {
    case SDL_SCANCODE_0: return ImGuiKey_0;
    case SDL_SCANCODE_RETURN: return ImGuiKey_Enter;
    case SDL_SCANCODE_ESCAPE: return ImGuiKey_Escape;
    case SDL_SCANCODE_BACKSPACE: return ImGuiKey_Backspace;
    case SDL_SCANCODE_TAB: return ImGuiKey_Tab;
    case SDL_SCANCODE_SPACE: return ImGuiKey_Space;
    case SDL_SCANCODE_MINUS: return ImGuiKey_Minus;
    case SDL_SCANCODE_EQUALS: return ImGuiKey_Equal;
    case SDL_SCANCODE_LEFTBRACKET: return ImGuiKey_LeftBracket;
    case SDL_SCANCODE_RIGHTBRACKET: return ImGuiKey_RightBracket;
    case SDL_SCANCODE_BACKSLASH: return ImGuiKey_Backslash;
    case SDL_SCANCODE_SEMICOLON: return ImGuiKey_Semicolon;
    case SDL_SCANCODE_APOSTROPHE: return ImGuiKey_Apostrophe;
    case SDL_SCANCODE_GRAVE: return ImGuiKey_GraveAccent;
    case SDL_SCANCODE_COMMA: return ImGuiKey_Comma;
    case SDL_SCANCODE_PERIOD: return ImGuiKey_Period;
    case SDL_SCANCODE_SLASH: return ImGuiKey_Slash;
    case SDL_SCANCODE_INSERT: return ImGuiKey_Insert;
    case SDL_SCANCODE_HOME: return ImGuiKey_Home;
    case SDL_SCANCODE_PAGEUP: return ImGuiKey_PageUp;
    case SDL_SCANCODE_DELETE: return ImGuiKey_Delete;
    case SDL_SCANCODE_END: return ImGuiKey_End;
    case SDL_SCANCODE_PAGEDOWN: return ImGuiKey_PageDown;
    case SDL_SCANCODE_RIGHT: return ImGuiKey_RightArrow;
    case SDL_SCANCODE_LEFT: return ImGuiKey_LeftArrow;
    case SDL_SCANCODE_DOWN: return ImGuiKey_DownArrow;
    case SDL_SCANCODE_UP: return ImGuiKey_UpArrow;
    case SDL_SCANCODE_KP_ENTER: return ImGuiKey_KeypadEnter;
    case SDL_SCANCODE_LCTRL: return ImGuiKey_LeftCtrl;
    case SDL_SCANCODE_RCTRL: return ImGuiKey_RightCtrl;
    case SDL_SCANCODE_LSHIFT: return ImGuiKey_LeftShift;
    case SDL_SCANCODE_RSHIFT: return ImGuiKey_RightShift;
    case SDL_SCANCODE_LALT: return ImGuiKey_LeftAlt;
    case SDL_SCANCODE_RALT: return ImGuiKey_RightAlt;
    default: return ImGuiKey_None;
    }
}

void apply_scale(float pixel_ratio)
{
    const auto& lang = PC_LocFont();
    float total = std::clamp(pixel_ratio * host::settings::get().imgui_scale, 0.5f, 6.0f);
    if (std::fabs(total - g_applied_scale) < 0.01f && g_applied_font == lang.data()) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::GetStyle() = g_base_style;
    ImGui::GetStyle().ScaleAllSizes(total);
    io.Fonts->Clear();
    g_fonts_gen++; // (UI mods' fonts are gone with it)
    ImFontConfig cfg;
    cfg.SizePixels = std::round(13.0f * total);
    cfg.OversampleH = cfg.OversampleV = 2;
    ImGui::GetStyle().FontSizeBase = cfg.SizePixels;
    if (cfg.SizePixels >= 15.0f) {
        io.Fonts->AddFontDefaultVector(&cfg);
    }
    else {
        io.Fonts->AddFontDefaultBitmap(&cfg);
    }
    cfg.MergeMode = true;
    cfg.FontDataOwnedByAtlas = false;
    if (!lang.empty()) {
        io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(lang.data()), static_cast<int>(lang.size()), cfg.SizePixels, &cfg);
    }
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(imoq_unifont), static_cast<int>(imoq_unifont_size), cfg.SizePixels, &cfg);
    g_applied_font = lang.data();
    g_applied_scale = total;
}

void draw_notice()
{
    float left = std::chrono::duration<float>(g_autosave_until - Clock::now()).count();
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, host::overlay::px(12)), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.7f * std::min(1.0f, left));
    if (ImGui::Begin("##autosave", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
        ImGui::TextColored(g_autosave_ok ? ImVec4(0.6f, 1.0f, 0.65f, std::min(1.0f, left)) : ImVec4(1.0f, 0.75f, 0.5f, std::min(1.0f, left)), "%s", g_autosave_notice.c_str());
    }
    ImGui::End();
}

// The ` window: the UI mods' scripts, as the native overlay's Mods window shows them (the mods
// themselves are turned on and off in Aura Settings).
void draw_menu()
{
    using host::overlay::px;
    ImGui::SetNextWindowSize(ImVec2(px(560), px(320)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("UI mods", &g_menu)) {
        ImGui::End();
        return;
    }
    // Online (docs/web.md): the session window and the chat, mail and board, as the native
    // overlay's Online menu has them.
    {
        namespace ou = host::overlay::online_ui;
        bool online_on = online::started();
        ImGui::TextDisabled("%s", TR("overlay.online_heading", "Online:"));
        ImGui::SameLine();
        if (ImGui::SmallButton(ou::g_online_visible ? TR("overlay.session_f4_hide", "Session (F4): hide###session") : TR("overlay.session_f4", "Session (F4)###session"))) {
            ou::g_online_visible = !ou::g_online_visible;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(TR("overlay.kites_look_f7", "Kite's look (F7)"))) {
            ou::g_look_visible = !ou::g_look_visible;
        }
        ImGui::BeginDisabled(!online_on);
        ImGui::SameLine();
        if (ImGui::SmallButton(TR("overlay.chat_t", "Chat (T)")) && !ou::g_chat_open && !ou::g_mail_visible && !ou::g_bbs_visible) {
            ou::open_chat();
            g_menu = false; // (the keyboard goes to the box)
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(TR("overlay.mail_f6", "Mail (F6)"))) {
            if (ou::g_mail_visible) ou::close_mail(); else ou::open_mail();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(TR("overlay.board_f8", "Board (F8)"))) {
            if (ou::g_bbs_visible) ou::close_bbs(); else ou::open_bbs();
        }
        ImGui::EndDisabled();
        ImGui::Separator();
    }
    std::vector<host::ui_mods::Status> ui = host::ui_mods::status();
    if (ImGui::SmallButton(TR("overlay.load_again", "Load again"))) {
        host::ui_mods::request_reload();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(Ctrl+F5)");
    ImGui::SameLine();
    if (ImGui::SmallButton(host::ui_mods::in_layout() ? TR("overlay.done_moving", "Done moving") : TR("overlay.move_windows", "Move windows"))) {
        host::ui_mods::toggle_layout();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(Ctrl+F6)");
    if (ui.empty()) {
        ImGui::TextWrapped("%s", TR("overlay.no_mod_thats_on_has_a_2",
            "No mod that's on has a ui/ folder of .lua files. Choose a mods folder on the start page, and turn mods on in Aura Settings (Data, Mods)."));
    }
    for (const host::ui_mods::Status& st : ui) {
        ImGui::Text(st.running ? TR("overlay.s_d_files_running", "%s: %d files, running") : TR("overlay.s_d_files_stopped_by_an", "%s: %d files, stopped by an error"), st.mod.c_str(), st.files);
        ImGui::PushID(st.mod.c_str());
        if (st.has_settings) {
            ImGui::SameLine();
            if (ImGui::SmallButton(TR("overlay.settings", "Settings"))) {
                host::ui_mods::open_settings(st.mod);
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(TR("overlay.reset_layout", "Reset layout"))) {
            host::ui_mods::reset_layout(st.mod);
        }
        ImGui::PopID();
        if (!st.hides.empty()) { // (its own line, wrapped: a long list kept the buttons off the window)
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled(TR("overlay.hides_the_games_s", "Hides the game's %s."), st.hides.c_str());
            ImGui::PopTextWrapPos();
        }
        host::ui_mods::draw_hotkeys(st.mod);
        if (!st.error.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s", st.error.c_str());
            ImGui::PopTextWrapPos();
        }
    }
    ImGui::End();
}

} // namespace

namespace webui {

void init()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_ready) {
        return;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendPlatformName = "imoq_web";
    // (the WebGPU backend starts on the canvas's thread, at its first frame there: what it does is
    //  said now, so the game's thread's frames can come first; their textures wait until it makes them)
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
    ImGui::StyleColorsDark();
    g_base_style = ImGui::GetStyle();
    g_last = Clock::now();
    host::aura::Enable();
    g_ready = true;
}

void key(int sc, int mods, bool down, bool repeat)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_ready) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    if (down) {
        g_last_device = sLastAction = sLastKeyDevice = "keyboard";
        // Keep text entry separate from hotkeys.
        const bool typing = io.WantTextInput || ps2::text::wanted();
        // Mods' hotkeys (input.bind), and the window's rebinding of one (it takes the key).
        if (host::ui_mods::hotkey_key(sc, mods, repeat, typing)) {
            return;
        }
        if (!repeat && !typing) {
            if (sc == SDL_SCANCODE_GRAVE) {
                g_menu = !g_menu;
            }
            if (sc == SDL_SCANCODE_F5 && (mods & SDL_KMOD_CTRL)) {
                host::ui_mods::request_reload();
            }
            if (sc == SDL_SCANCODE_F6 && (mods & SDL_KMOD_CTRL)) {
                host::ui_mods::toggle_layout();
            }
            int actions_on = 0;
            imoq_actions_entries(nullptr, 0, &actions_on);
            if (actions_on && !g_keys_blocked && !g_menu && !host::ui_mods::menu_takes_pad()) {
                const bool navigating = host::ui_mods::live_navigation();
                if (sc == SDL_SCANCODE_TAB && !navigating) {
                    imoq_target_request((mods & SDL_KMOD_SHIFT) ? IMOQ_TARGET_PREV : IMOQ_TARGET_NEXT);
                }
                else if (sc == SDL_SCANCODE_ESCAPE && !navigating) {
                    imoq_target_request(IMOQ_TARGET_CLEAR);
                }
                else if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F3 && (mods & SDL_KMOD_CTRL)) {
                    imoq_target_request(IMOQ_TARGET_ALLY + sc - SDL_SCANCODE_F1);
                }
                else if (sc == SDL_SCANCODE_R && !mods && imoq_auto_attack_enabled()) {
                    imoq_auto_attack_request(IMOQ_AUTO_ATTACK_TOGGLE);
                }
            }
            // The online windows, on the native overlay's keys (debug_overlay.cpp's event()).
            namespace ou = host::overlay::online_ui;
            if (sc == SDL_SCANCODE_F4) {
                ou::g_online_visible = !ou::g_online_visible;
            }
            if (sc == SDL_SCANCODE_F7) {
                ou::g_look_visible = !ou::g_look_visible;
            }
            if (sc == SDL_SCANCODE_T && !mods && !ou::g_chat_open && !ou::g_mail_visible && !ou::g_bbs_visible && online::started()) {
                ou::open_chat();
            }
            if (sc == SDL_SCANCODE_F6 && !(mods & SDL_KMOD_CTRL) && online::started()) {
                if (ou::g_mail_visible) ou::close_mail(); else ou::open_mail();
            }
            if (sc == SDL_SCANCODE_F8 && online::started()) {
                if (ou::g_bbs_visible) ou::close_bbs(); else ou::open_bbs();
            }
        }
        // The game's name entry (as input.cpp): its keys, when no text box has them.
        if (ps2::text::wanted() && !io.WantTextInput) {
            if (sc == SDL_SCANCODE_BACKSPACE) ps2::text::push(8);
            const bool page = ps2::text::page();
            if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) ps2::text::push(page && (mods & SDL_KMOD_CTRL) ? PC_KEY_SEND : 13);
            if (page) { // (the board's: input.cpp's page_key)
                if (sc == SDL_SCANCODE_LEFT) ps2::text::push(PC_KEY_LEFT);
                if (sc == SDL_SCANCODE_RIGHT) ps2::text::push(PC_KEY_RIGHT);
                if (sc == SDL_SCANCODE_UP) ps2::text::push(PC_KEY_UP);
                if (sc == SDL_SCANCODE_DOWN) ps2::text::push(PC_KEY_DOWN);
                if (sc == SDL_SCANCODE_HOME) ps2::text::push(PC_KEY_HOME);
                if (sc == SDL_SCANCODE_END) ps2::text::push(PC_KEY_END);
                if (sc == SDL_SCANCODE_DELETE) ps2::text::push(PC_KEY_DELETE);
            }
            if (sc == SDL_SCANCODE_ESCAPE) ps2::text::push(27);
            if (sc == SDL_SCANCODE_TAB) ps2::text::push((mods & SDL_KMOD_SHIFT) ? 11 : 9);
        }
    }
    io.AddKeyEvent(ImGuiMod_Ctrl, (mods & SDL_KMOD_CTRL) != 0);
    io.AddKeyEvent(ImGuiMod_Shift, (mods & SDL_KMOD_SHIFT) != 0);
    io.AddKeyEvent(ImGuiMod_Alt, (mods & SDL_KMOD_ALT) != 0);
    io.AddKeyEvent(ImGuiMod_Super, (mods & SDL_KMOD_GUI) != 0);
    ImGuiKey k = imgui_key(sc);
    if (k != ImGuiKey_None) {
        io.AddKeyEvent(k, down);
    }
}

void text(uint32_t cp)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_ready) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) {
        io.AddInputCharacter(cp);
    } else if (ps2::text::wanted() && cp >= 32 && (cp < 127 || ps2::text::page())) {
        ps2::text::push(static_cast<int>(cp)); // (the game takes what its own grids have)
    }
}

void mouse_move(float x, float y)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_ready) {
        g_last_device = "mouse";
        ImGui::GetIO().AddMousePosEvent(x, y);
    }
}

void mouse_button(int button, bool down)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_ready && button >= 0 && button < 3) {
        static const int kMap[3] = { 0, 2, 1 }; // (the page's left, middle, right: ImGui's 0, 2, 1)
        if (down) {
            g_last_device = sLastAction = "mouse";
        }
        ImGui::GetIO().AddMouseButtonEvent(kMap[button], down);
    }
}

void wheel(float steps)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_ready) {
        g_last_device = sLastAction = "mouse";
        ImGui::GetIO().AddMouseWheelEvent(0.0f, -steps);
    }
}

void gamepad(bool connected, bool used)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_has_pad = connected;
    if (used) {
        g_last_device = sLastAction = sLastKeyDevice = "pad";
    }
    else if (!connected && sLastKeyDevice && std::strcmp(sLastKeyDevice, "pad") == 0) {
        sLastKeyDevice = nullptr;
        if (std::strcmp(sLastAction, "pad") == 0) {
            sLastAction = "";
        }
        if (std::strcmp(g_last_device, "pad") == 0) {
            g_last_device = "";
        }
    }
}

void Filter_Pad(ps2::PadState& pad, uint16_t physical)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    // The popup owns Cancel through release, even after closing.
    const bool popup = g_ready && (host::ui_mods::editor_open() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup));
    static uint16_t captured;
    captured = popup ? pad.buttons : captured & pad.buttons;
    pad.buttons &= ~captured;
    host::ui_mods::Filter_Pad(pad, popup ? physical : physical & ~captured, popup || g_typing);
}

bool wants_mouse()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_want_mouse;
}

bool typing()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_typing || host::ui_mods::keyboard_navigation();
}

void frame(uint32_t canvas_w, uint32_t canvas_h, float pixel_ratio)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_ready || !canvas_w || !canvas_h) {
        return;
    }
    // Autosave's results (issue #7): a notice for a few seconds; UI mods hear of each.
    {
        imoq_autosave got[8];
        int n = ps2::autosave_take(got, 8);
        for (int i = 0; i < n; i++) {
            char line[192];
            if (got[i].ok) {
                std::snprintf(line, sizeof line, TR("overlay.autosaved_file_d", "Autosaved (file %d)"), got[i].file + 1);
            } else {
                std::snprintf(line, sizeof line, TR("overlay.autosave_skipped_s", "Autosave skipped: %s"), got[i].why);
            }
            g_autosave_notice = line;
            g_autosave_ok = got[i].ok != 0;
            g_autosave_until = Clock::now() + std::chrono::milliseconds(3500);
            host::ui_mods::autosave_event(got[i].file, got[i].ok != 0, got[i].why);
        }
    }
    bool notice = !g_autosave_notice.empty() && Clock::now() < g_autosave_until;
    bool mods_on = host::ui_mods::active();
    namespace ou = host::overlay::online_ui;
    bool chat = ou::chat_showing();
    std::vector<online::LootOffer> loot_offers;
    // --loot-native: the game asks in its own window instead (port/game/net_enemies.cpp).
    static const bool loot_native = std::getenv("IMOQ_LOOT_NATIVE") && *std::getenv("IMOQ_LOOT_NATIVE") && *std::getenv("IMOQ_LOOT_NATIVE") != '0';
    if (!loot_native && online::started()) {
        loot_offers = online::loot_offers();
    }
    bool loot = !loot_offers.empty();
    bool toasts = host::overlay::pickup_toasts_update();
    bool connection = ou::connection_notice_update();
    ou::board_request_update();
    bool auto_marker = host::overlay::auto_attack_marker_wanted();
    bool online_windows = ou::g_online_visible || ou::g_look_visible || ou::g_mail_visible || ou::g_bbs_visible || ou::terms_asking() || ou::report_asking();
    ImGuiIO& io = ImGui::GetIO();
    g_typing = (ps2::text::wanted() && !host::ui_mods::menu_takes_pad()) || g_keys_blocked;
    if (!host::aura::Needs_Frame() && !mods_on && !g_menu && !notice && !chat && !loot && !toasts && !connection && !auto_marker && !online_windows) {
        drop_copy();
        g_want_mouse = false;
        io.ClearInputKeys();
        return;
    }
    drop_copy(); // (before the fonts may be made again: the copy points at their texture)
    apply_scale(pixel_ratio);
    Clock::time_point now = Clock::now();
    io.DeltaTime = std::clamp(std::chrono::duration<float>(now - g_last).count(), 1.0f / 1000.0f, 0.25f);
    g_last = now;
    io.DisplaySize = ImVec2(static_cast<float>(canvas_w), static_cast<float>(canvas_h));
    io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
    if (!g_menu && (host::ui_mods::live_navigation() || host::ui_mods::menu_takes_pad() || host::ui_mods::editor_open())) {
        host::ui_mods::navigation_frame();
    }
    else {
        io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard);
        io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
    }
    ImGui::NewFrame();
    host::aura::Pump(host::aura::Interface);
    if (mods_on) {
        host::ui_mods::frame(); // (first: the mods' parts are under the window)
    }
    if (notice) {
        draw_notice();
    }
    if (g_menu) {
        draw_menu();
    }
    // The online windows, as the native overlay's frame() draws them.
    if (ou::g_online_visible) {
        ou::draw_online();
    }
    if (ou::g_look_visible) {
        ou::draw_look();
    }
    if (ou::g_chat_open && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ou::close_chat(); // (Esc closes the chat, its window replaced by a UI mod's or not)
    }
    if (chat && !ou::g_chat_replaced) {
        ou::draw_chat(0.0f);
    } else if (ou::g_chat_replaced && ou::g_chat_focus) {
        ou::g_chat_focus = false; // (a mod's box took the keyboard this frame: chat.just_opened)
    }
    ou::g_chat_replaced = false;
    if (ou::g_chat_refocus) {
        ou::g_chat_refocus = false;
        ou::g_chat_focus = ou::g_chat_open;
    }
    if (loot && !imoq_hud_hidden(PC_HUD_LOOT_ROLL)) {
        ou::draw_loot(loot_offers);
    }
    if (toasts) {
        host::overlay::draw_pickup_toasts();
    }
    if (connection) {
        ou::draw_connection_notice();
    }
    if (auto_marker) {
        host::overlay::draw_auto_attack_marker();
    }
    if (ou::g_mail_visible) {
        ou::draw_mail();
    }
    if (ou::g_bbs_visible) {
        ou::draw_bbs();
    }
    ou::draw_terms();
    ou::draw_report();
    ImGui::Render();
    g_want_mouse = io.WantCaptureMouse;
    g_typing = g_typing || io.WantTextInput;
    // The copy the canvas draws until the next frame.
    ImDrawData* dd = ImGui::GetDrawData();
    for (ImDrawList* l : dd->CmdLists) {
        g_copy.lists.push_back(l->CloneOutput());
    }
    g_copy.pos = dd->DisplayPos;
    g_copy.size = dd->DisplaySize;
    g_copy.scale = dd->FramebufferScale;
    g_have_copy = true;
}

bool has_frame()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_have_copy || !g_new_textures.empty() || !g_freed_textures.empty();
}

void render(WGPUDevice device, WGPUQueue queue, WGPURenderPassEncoder pass, WGPUTextureFormat format,
    WGPUTextureView map, WGPUTextureView heads, uint32_t canvas_w, uint32_t canvas_h)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_ready) {
        return;
    }
    static bool backend = false;
    if (!backend) {
        ImGui_ImplWGPU_InitInfo info;
        info.Device = device;
        info.NumFramesInFlight = 3;
        info.RenderTargetFormat = format;
        backend = ImGui_ImplWGPU_Init(&info);
        if (!backend) {
            return;
        }
    }
    // UI mods' textures: made, and let go.
    for (unsigned long long id : g_freed_textures) {
        auto it = g_textures.find(id);
        if (it != g_textures.end()) {
            wgpuTextureViewRelease(it->second.view);
            wgpuTextureRelease(it->second.tex);
            g_textures.erase(it);
        }
    }
    g_freed_textures.clear();
    for (NewTexture& t : g_new_textures) {
        WGPUTextureDescriptor d = WGPU_TEXTURE_DESCRIPTOR_INIT;
        d.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        d.size = { static_cast<uint32_t>(t.w), static_cast<uint32_t>(t.h), 1 };
        d.format = WGPUTextureFormat_RGBA8Unorm;
        MadeTexture m;
        m.tex = wgpuDeviceCreateTexture(device, &d);
        WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        dst.texture = m.tex;
        WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
        layout.bytesPerRow = static_cast<uint32_t>(t.w) * 4;
        layout.rowsPerImage = static_cast<uint32_t>(t.h);
        wgpuQueueWriteTexture(queue, &dst, t.rgba.data(), t.rgba.size() * 4, &layout, &d.size);
        m.view = wgpuTextureCreateView(m.tex, nullptr);
        g_textures[t.id] = m;
    }
    g_new_textures.clear();
    if (!g_have_copy || !pass) {
        return;
    }
    ImDrawData dd;
    dd.Valid = true;
    for (ImDrawList* l : g_copy.lists) {
        // (a mod's texture: its id here, the view's on the canvas's thread)
        for (ImDrawCmd& c : l->CmdBuffer) {
            // (the canvas was made smaller since this was drawn: nothing may be clipped past its edge,
            // or the whole frame is refused)
            c.ClipRect.z = std::min(c.ClipRect.z, g_copy.pos.x + canvas_w / g_copy.scale.x);
            c.ClipRect.w = std::min(c.ClipRect.w, g_copy.pos.y + canvas_h / g_copy.scale.y);
            if (!c.TexRef._TexData && (c.TexRef._TexID & kTexTag)) {
                WGPUTextureView v = nullptr;
                if (c.TexRef._TexID == kMapId) {
                    v = map;
                }
                else if (c.TexRef._TexID == kHeadsId) {
                    v = heads;
                }
                else {
                    auto it = g_textures.find(c.TexRef._TexID);
                    v = it != g_textures.end() ? it->second.view : nullptr;
                }
                c.TexRef._TexID = v ? static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(v)) : ImTextureID_Invalid;
            }
        }
        dd.CmdLists.push_back(l);
        dd.TotalVtxCount += l->VtxBuffer.Size;
        dd.TotalIdxCount += l->IdxBuffer.Size;
    }
#ifndef IMGUI_DISABLE_OBSOLETE_FUNCTIONS
    dd.CmdListsCount = dd.CmdLists.Size;
#endif
    dd.DisplayPos = g_copy.pos;
    dd.DisplaySize = g_copy.size;
    dd.FramebufferScale = g_copy.scale;
    dd.Textures = &ImGui::GetPlatformIO().Textures;
    ImGui_ImplWGPU_NewFrame();
    ImGui_ImplWGPU_RenderDrawData(&dd, pass);
    dd.CmdLists.clear(); // (the copy's own: kept for the next canvas frame)
}

} // namespace webui

// ---- what the shared host code takes from the native overlay ----

namespace host::overlay {

void on_dpi_changed() {}
bool Controller_Menu()
{
    return g_menu;
}
float ui_scale() { return g_applied_scale > 0.0f ? g_applied_scale : 1.0f; }
bool wants_pointer()
{
    namespace ou = online_ui;
    return g_menu || ou::g_online_visible || ou::g_look_visible || ou::g_mail_visible || ou::g_bbs_visible || ou::terms_asking() || ou::report_asking();
}
bool screen_up()
{
    return false;
}
unsigned fonts_generation() { return g_fonts_gen; }

unsigned long long make_texture(int w, int h, const TextureWriter& write)
{
    if (w <= 0 || h <= 0) {
        return 0;
    }
    // (called inside the frame: the lock is the frame's, held by this thread)
    NewTexture t;
    t.id = kTexTag | g_next_texture++;
    t.w = w;
    t.h = h;
    t.rgba.resize(static_cast<size_t>(w) * h);
    write(t.rgba.data());
    g_new_textures.push_back(std::move(t));
    return g_new_textures.back().id;
}

void free_textures(const unsigned long long* ids, int n)
{
    for (int i = 0; i < n; i++) {
        if (ids[i] & kTexTag) {
            g_freed_textures.push_back(ids[i]);
        }
    }
}

// The map's and the party's heads' pictures need the WebGPU renderer to draw them (not yet).
// The renderer's pictures (wgpu_renderer.cpp draws them while they're wanted).
unsigned long long map_texture()
{
    render::want_map();
    return wgr::map_drawn() ? kMapId : 0;
}
unsigned long long heads_texture()
{
    render::want_heads();
    return kHeadsId;
}
void want_heads() { render::want_heads(); }
bool head_ready(int slot)
{
    unsigned long long at = wgr::head_drawn(slot);
    return at && wgr::heads_frame() - at < 30;
}

std::string key_use(int sc, int mods)
{
    bool ctrl = (mods & SDL_KMOD_CTRL) != 0;
    if (sc == SDL_SCANCODE_GRAVE) return TR("keys.ui_mods_window", "UI mods window (`)");
    if (sc == SDL_SCANCODE_F5 && ctrl) return TR("keys.load_again_ctrl_f5", "Load again (Ctrl+F5)");
    if (sc == SDL_SCANCODE_F6 && ctrl) return TR("keys.move_windows_ctrl_f6", "Move windows (Ctrl+F6)");
    if (sc == SDL_SCANCODE_F9) return TR("keys.screenshot_f9", "Screenshot (F9)");
    // (as debug_overlay.cpp's: the online windows, the chat, targeting)
    if (sc == SDL_SCANCODE_F4) return TR("keys.session_and_lobby_f4", "Session and lobby (F4)");
    if (sc == SDL_SCANCODE_F6) return TR("keys.mail_f6", "Mail (F6)");
    if (sc == SDL_SCANCODE_F7) return TR("keys.look_f7", "Look (F7)");
    if (sc == SDL_SCANCODE_F8) return TR("keys.board_f8", "board (F8)");
    if (sc == SDL_SCANCODE_T && !mods) return TR("keys.chat_t", "chat (T)");
    if (sc == SDL_SCANCODE_TAB) return TR("keys.targeting_tab", "targeting (Tab)");
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F3 && ctrl) return TR("keys.heal_target_ctrl_f1_f3", "Heal target (Ctrl+F1-F3)");
    if (sc == SDL_SCANCODE_R && !mods && imoq_auto_attack_enabled()) return TR("keys.auto_attack_r", "Auto-attack (R)");
    return "";
}

// UI mods' chat (port/host/ui_mods_chat.cpp), as debug_overlay.cpp has it: open, just opened (its
// box takes the keyboard: the "t" that opened it is dropped), close, keep open, replaced.
bool chat_open()
{
    return online_ui::g_chat_open;
}

bool chat_just_opened()
{
    if (online_ui::g_chat_open && online_ui::g_chat_focus) {
        ImGui::GetIO().InputQueueCharacters.resize(0);
        return true;
    }
    return false;
}

void chat_close()
{
    if (online_ui::g_chat_open) {
        online_ui::close_chat();
    }
}

bool chat_request_open()
{
    namespace ou = online_ui;
    if (!ou::g_chat_open && !ou::g_mail_visible && !ou::g_bbs_visible && online::started()) {
        ou::open_chat();
    }
    return ou::g_chat_open;
}

void chat_keep_open()
{
    if (online_ui::g_chat_open) {
        online_ui::g_chat_refocus = true;
    }
}

void chat_replace()
{
    online_ui::g_chat_replaced = true;
}

void ask_restart() { config::request_restart(); }
void ask_quit() { ps2_log("[web] quit: close the page's tab"); }

} // namespace host::overlay

// ---- the page's controls, for UI mods' input.bindings and hotkeys (index.html's keys) ----

namespace host::input {
namespace {
struct WebControl {
    const char* key;
    const char* label;
    const char* keys[2];
    const char* pad;
};
const WebControl kWebControls[] = {
    { "cross", "Cross", { "Z" }, "a" }, { "circle", "Circle", { "X" }, "b" }, { "square", "Square", { "C" }, "x" },
    { "triangle", "Triangle", { "V" }, "y" }, { "l1", "L1", { "Q" }, "leftshoulder" }, { "r1", "R1", { "E" }, "rightshoulder" },
    { "l2", "L2", { "PageUp" }, "lefttrigger" }, { "r2", "R2", { "PageDown" }, "righttrigger" }, { "l3", "L3", { "F" }, "leftstick" },
    { "r3", "R3", { "H" }, "rightstick" }, { "start", "Start", { "Return" }, "start" }, { "select", "Select", { "Backspace" }, "back" },
    { "up", "D-pad up", { "Up" }, "dpup" }, { "down", "D-pad down", { "Down" }, "dpdown" }, { "left", "D-pad left", { "Left" }, "dpleft" },
    { "right", "D-pad right", { "Right" }, "dpright" },
    { "lstick_left", "Left stick left", { "A" }, "leftx-" }, { "lstick_right", "Left stick right", { "D" }, "leftx+" },
    { "lstick_up", "Left stick up", { "W" }, "lefty-" }, { "lstick_down", "Left stick down", { "S" }, "lefty+" },
    { "rstick_left", "Right stick left", { "J" }, "rightx-" }, { "rstick_right", "Right stick right", { "L" }, "rightx+" },
    { "rstick_up", "Right stick up", { "I" }, "righty-" }, { "rstick_down", "Right stick down", { "K" }, "righty+" },
};
} // namespace

bool bindings_of(const char* control, ControlBindings* out)
{
    *out = ControlBindings();
    for (const WebControl& c : kWebControls) {
        if (std::strcmp(c.key, control) == 0) {
            for (const char* k : c.keys) {
                if (k) out->keys.push_back(k);
            }
            out->pad.push_back(c.pad);
            return true;
        }
    }
    return false;
}

std::string key_use(int scancode)
{
    const char* name = SDL_GetScancodeName(static_cast<SDL_Scancode>(scancode));
    for (const WebControl& c : kWebControls) {
        for (const char* k : c.keys) {
            if (k && name && *name && std::strcmp(k, name) == 0) {
                return c.label;
            }
        }
    }
    return "";
}

bool Target_Messages()
{
    return true;
}

const char* Cursor_Source()
{
    return nullptr;
}

std::string last_device(bool ignore_motion)
{
    return ignore_motion ? sLastAction : g_last_device;
}

const char* last_key_device()
{
    return sLastKeyDevice;
}
std::string pad_type() { return g_has_pad ? "other" : ""; }
void block_keyboard(bool on) { g_keys_blocked = on; }

} // namespace host::input

// ---- the SDL calls the shared code makes (port/web/sdl_shim/SDL3/SDL.h) ----

namespace {
struct KeyName {
    int sc;
    const char* name;
};
const KeyName kKeyNames[] = {
    { SDL_SCANCODE_RETURN, "Return" }, { SDL_SCANCODE_ESCAPE, "Escape" }, { SDL_SCANCODE_BACKSPACE, "Backspace" },
    { SDL_SCANCODE_TAB, "Tab" }, { SDL_SCANCODE_SPACE, "Space" }, { SDL_SCANCODE_MINUS, "-" }, { SDL_SCANCODE_EQUALS, "=" },
    { SDL_SCANCODE_LEFTBRACKET, "[" }, { SDL_SCANCODE_RIGHTBRACKET, "]" }, { SDL_SCANCODE_BACKSLASH, "\\" },
    { SDL_SCANCODE_SEMICOLON, ";" }, { SDL_SCANCODE_APOSTROPHE, "'" }, { SDL_SCANCODE_GRAVE, "`" }, { SDL_SCANCODE_COMMA, "," },
    { SDL_SCANCODE_PERIOD, "." }, { SDL_SCANCODE_SLASH, "/" }, { SDL_SCANCODE_CAPSLOCK, "CapsLock" },
    { SDL_SCANCODE_PRINTSCREEN, "PrintScreen" }, { SDL_SCANCODE_SCROLLLOCK, "ScrollLock" }, { SDL_SCANCODE_PAUSE, "Pause" },
    { SDL_SCANCODE_INSERT, "Insert" }, { SDL_SCANCODE_HOME, "Home" }, { SDL_SCANCODE_PAGEUP, "PageUp" },
    { SDL_SCANCODE_DELETE, "Delete" }, { SDL_SCANCODE_END, "End" }, { SDL_SCANCODE_PAGEDOWN, "PageDown" },
    { SDL_SCANCODE_RIGHT, "Right" }, { SDL_SCANCODE_LEFT, "Left" }, { SDL_SCANCODE_DOWN, "Down" }, { SDL_SCANCODE_UP, "Up" },
    { SDL_SCANCODE_NUMLOCKCLEAR, "Numlock" }, { SDL_SCANCODE_KP_DIVIDE, "Keypad /" }, { SDL_SCANCODE_KP_MULTIPLY, "Keypad *" },
    { SDL_SCANCODE_KP_MINUS, "Keypad -" }, { SDL_SCANCODE_KP_PLUS, "Keypad +" }, { SDL_SCANCODE_KP_ENTER, "Keypad Enter" },
    { SDL_SCANCODE_KP_1, "Keypad 1" }, { SDL_SCANCODE_KP_2, "Keypad 2" }, { SDL_SCANCODE_KP_3, "Keypad 3" },
    { SDL_SCANCODE_KP_4, "Keypad 4" }, { SDL_SCANCODE_KP_5, "Keypad 5" }, { SDL_SCANCODE_KP_6, "Keypad 6" },
    { SDL_SCANCODE_KP_7, "Keypad 7" }, { SDL_SCANCODE_KP_8, "Keypad 8" }, { SDL_SCANCODE_KP_9, "Keypad 9" },
    { SDL_SCANCODE_KP_0, "Keypad 0" }, { SDL_SCANCODE_KP_PERIOD, "Keypad ." },
    { SDL_SCANCODE_LCTRL, "Left Ctrl" }, { SDL_SCANCODE_LSHIFT, "Left Shift" }, { SDL_SCANCODE_LALT, "Left Alt" },
    { SDL_SCANCODE_LGUI, "Left GUI" }, { SDL_SCANCODE_RCTRL, "Right Ctrl" }, { SDL_SCANCODE_RSHIFT, "Right Shift" },
    { SDL_SCANCODE_RALT, "Right Alt" }, { SDL_SCANCODE_RGUI, "Right GUI" },
};
} // namespace

const char* SDL_GetScancodeName(SDL_Scancode sc)
{
    static char names[SDL_SCANCODE_COUNT][4];
    int s = static_cast<int>(sc);
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) {
        names[s][0] = static_cast<char>('A' + (s - SDL_SCANCODE_A));
        return names[s];
    }
    if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_0) {
        names[s][0] = s == SDL_SCANCODE_0 ? '0' : static_cast<char>('1' + (s - SDL_SCANCODE_1));
        return names[s];
    }
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F12) {
        std::snprintf(names[s], sizeof names[s], "F%d", 1 + (s - SDL_SCANCODE_F1));
        return names[s];
    }
    for (const KeyName& k : kKeyNames) {
        if (k.sc == s) {
            return k.name;
        }
    }
    return "";
}

SDL_Scancode SDL_GetScancodeFromName(const char* name)
{
    if (!name || !*name) {
        return SDL_SCANCODE_UNKNOWN;
    }
    for (int s = 1; s < SDL_SCANCODE_COUNT; s++) {
        const char* n = SDL_GetScancodeName(static_cast<SDL_Scancode>(s));
        if (*n && strcasecmp(n, name) == 0) {
            return static_cast<SDL_Scancode>(s);
        }
    }
    return SDL_SCANCODE_UNKNOWN;
}

bool SDL_SetClipboardText(const char* text)
{
    // (the page writes it: the worker's main thread posts it there)
    MAIN_THREAD_ASYNC_EM_ASM({ postMessage({ clipboard: UTF8ToString($0) }); _free($0); }, strdup(text ? text : ""));
    return true;
}

bool SDL_OpenURL(const char* url)
{
    if (!url || (std::strncmp(url, "https://", 8) != 0 && std::strncmp(url, "http://", 7) != 0)) {
        return false; // (web pages only)
    }
    MAIN_THREAD_ASYNC_EM_ASM({ postMessage({ openUrl: UTF8ToString($0) }); _free($0); }, strdup(url));
    return true;
}
