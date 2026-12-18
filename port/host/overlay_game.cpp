#include "host/debug_overlay.h"
#include "host/host.h"
#include "host/overlay_online.h"
#include "include/pc_hud.h"
#include "include/pc_loc.h"
#include "ps2/actions.h"
#include "ps2/auto_attack.h"
#include "ps2/ui_state_host.h"
#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <mutex>
#include <utility>
#include <string>
#include <vector>

namespace host::overlay {

// Quick pickup's toasts (issue #6, the Game page's Quick pickup): each item a pickup put straight into
// Kite's items (menu.cpp PcQuickTake) shows as a line just above where the message window comes,
// newest at the bottom, for three seconds, fading out the last half second. They take no input.
// A UI mod hides them with hud.hide("pickup_toast") (drawing its own from on("pickup")).
struct PickupToast {
    std::string text;
    double t0;
    int notice = 0;
};
std::vector<PickupToast> g_pickup_toasts;
constexpr double kToastLife = 3.0;

std::mutex g_text_toasts_mutex;
std::vector<std::string> g_text_toasts; // (any thread: taken by pickup_toasts_update)

void online_ui::text_toast(const std::string& text)
{
    std::lock_guard<std::mutex> lock(g_text_toasts_mutex);
    if (g_text_toasts.size() < 16) {
        g_text_toasts.push_back(text);
    }
}

bool pickup_toasts_update()
{
    {
        std::lock_guard<std::mutex> lock(g_text_toasts_mutex);
        for (std::string& t : g_text_toasts) {
            g_pickup_toasts.push_back({ std::move(t), -1.0, IMOQ_NOTICE_ACTION });
        }
        g_text_toasts.clear();
    }
    imoq_ui_pickup p[16];
    int n = ps2::ui_state_pickup_toast_take(p, 16);
    double now = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    for (int i = 0; i < n; i++) {
        std::string t = p[i].count > 1 ? PC_LocFormat(TR("windows.obtained_0_x_1", "Obtained {0} x{1}!"), { p[i].name, std::to_string(p[i].count) })
                                   : PC_LocFormat(TR("windows.obtained_0", "Obtained {0}!"), { p[i].name });
        g_pickup_toasts.push_back({ t, -1.0 }); // (its clock starts when first drawn)
    }
    char line[160];
    const int notice = imoq_actions_said(line, sizeof line);
    g_pickup_toasts.erase(std::remove_if(g_pickup_toasts.begin(), g_pickup_toasts.end(), [&](const PickupToast& toast) {
        return (notice == IMOQ_NOTICE_TARGET && toast.notice == notice) || (toast.t0 >= 0.0 && now - toast.t0 > kToastLife);
    }), g_pickup_toasts.end());
    if (notice && line[0]) {
        g_pickup_toasts.push_back({ line, -1.0, notice });
    }
    while (g_pickup_toasts.size() > 5) {
        g_pickup_toasts.erase(g_pickup_toasts.begin());
    }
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
    bool hide_pickups = imoq_hud_hidden(PC_HUD_PICKUP_TOAST);
    float rx = 0, ry = 0, rw = ImGui::GetIO().DisplaySize.x, rh = ImGui::GetIO().DisplaySize.y;
    host::picture_window_rect(&rx, &ry, &rw, &rh);
    float y = ry + rh * 0.70f;
    for (int i = static_cast<int>(g_pickup_toasts.size()) - 1; i >= 0; i--) {
        const PickupToast& t = g_pickup_toasts[static_cast<size_t>(i)];
        if (!t.notice && hide_pickups) {
            continue;
        }
        float age = static_cast<float>(now - t.t0);
        float a = age < kToastLife - 0.5 ? 1.0f : std::max(0.0f, static_cast<float>((kToastLife - age) / 0.5));
        const bool target = t.notice == IMOQ_NOTICE_TARGET;
        ImGui::SetNextWindowPos(ImVec2(rx + rw * 0.5f, target ? ry + rh * 0.21f : y), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
        ImGui::SetNextWindowBgAlpha(0.6f * a);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, a);
        char id[32];
        std::snprintf(id, sizeof id, "##pickup_toast%d", i);
        ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing
            | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin(id, nullptr, f)) {
            ImGui::TextColored(ImVec4(0.55f, 1.0f, 0.55f, 1.0f), "%s", t.text.c_str());
            if (!target) {
                y -= ImGui::GetWindowHeight() + px(4);
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }
}

// Auto-attack's marker (port/game/auto_attack.cpp): a small label in the picture's bottom right
// corner while it's on, bright while it swings, dim while it waits (out of reach, a menu, the stick
// held...). A UI mod hides it with hud.hide("auto_attack") (drawing its own from game.auto_attack).
bool auto_attack_marker_wanted()
{
    return imoq_auto_attack_scene() && imoq_auto_attack_on() && !imoq_hud_hidden(PC_HUD_AUTO_ATTACK);
}

void draw_auto_attack_marker()
{
    float rx = 0, ry = 0, rw = ImGui::GetIO().DisplaySize.x, rh = ImGui::GetIO().DisplaySize.y;
    host::picture_window_rect(&rx, &ry, &rw, &rh);
    bool swinging = imoq_auto_attack_swinging() != 0;
    ImGui::SetNextWindowPos(ImVec2(rx + rw - px(12.0f), ry + rh - px(12.0f)), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGuiWindowFlags f = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing
        | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("##auto_attack", nullptr, f)) {
        ImGui::TextColored(swinging ? ImVec4(1.0f, 0.72f, 0.3f, 1.0f) : ImVec4(0.75f, 0.75f, 0.75f, 0.8f), "%s", TR("windows.auto_attack", "Auto-attack"));
    }
    ImGui::End();
}

} // namespace host::overlay
