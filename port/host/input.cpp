// Controller input: see input.h.
#include "host/input.h"

#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace host::input {

namespace {

// The DualShock 2 controls: the 16 buttons, then each stick direction.
enum Control {
    C_CROSS, C_CIRCLE, C_SQUARE, C_TRIANGLE, C_L1, C_R1, C_L2, C_R2, C_L3, C_R3, C_START, C_SELECT,
    C_UP, C_DOWN, C_LEFT, C_RIGHT,
    C_LX_NEG, C_LX_POS, C_LY_NEG, C_LY_POS, C_RX_NEG, C_RX_POS, C_RY_NEG, C_RY_POS,
    C_COUNT
};
constexpr int kButtonControls = C_LX_NEG;

struct ControlInfo {
    const char* key;   // name in imoq_input.ini
    const char* label; // shown in the window
    uint16_t bit;      // PS2 button bit (buttons only)
};
const ControlInfo kControls[C_COUNT] = {
    { "cross", "Cross", ps2::PAD_CROSS },
    { "circle", "Circle", ps2::PAD_CIRCLE },
    { "square", "Square", ps2::PAD_SQUARE },
    { "triangle", "Triangle", ps2::PAD_TRIANGLE },
    { "l1", "L1", ps2::PAD_L1 },
    { "r1", "R1", ps2::PAD_R1 },
    { "l2", "L2", ps2::PAD_L2 },
    { "r2", "R2", ps2::PAD_R2 },
    { "l3", "L3", ps2::PAD_L3 },
    { "r3", "R3", ps2::PAD_R3 },
    { "start", "Start", ps2::PAD_START },
    { "select", "Select", ps2::PAD_SELECT },
    { "up", "D-pad up", ps2::PAD_UP },
    { "down", "D-pad down", ps2::PAD_DOWN },
    { "left", "D-pad left", ps2::PAD_LEFT },
    { "right", "D-pad right", ps2::PAD_RIGHT },
    { "lstick_left", "Left stick left", 0 },
    { "lstick_right", "Left stick right", 0 },
    { "lstick_up", "Left stick up", 0 },
    { "lstick_down", "Left stick down", 0 },
    { "rstick_left", "Right stick left", 0 },
    { "rstick_right", "Right stick right", 0 },
    { "rstick_up", "Right stick up", 0 },
    { "rstick_down", "Right stick down", 0 },
};

// A gamepad source: a button, or one direction of an axis.
struct PadSource {
    enum Kind { NONE, BUTTON, AXIS } kind = NONE;
    int index = 0; // SDL_GamepadButton or SDL_GamepadAxis
    int sign = 1;  // axis direction
};

struct Bindings {
    SDL_Scancode key[C_COUNT] = {};
    PadSource pad[C_COUNT];
    float deadzone = 0.15f;
};

Bindings g_bind;
std::vector<SDL_Gamepad*> g_pads; // open gamepads, in connection order
SDL_JoystickID g_chosen = 0;      // gamepad that drives port 1 (0: the first one)
float g_level[C_COUNT];           // last read strength of each control, 0..1 (window display)

// Rebinding in progress: which control, keyboard or gamepad (-1: none).
int g_capture = -1;
bool g_capture_pad = false;
bool g_dirty = false;

PadSource button(SDL_GamepadButton b)
{
    PadSource s;
    s.kind = PadSource::BUTTON;
    s.index = b;
    return s;
}

PadSource axis(SDL_GamepadAxis a, int sign)
{
    PadSource s;
    s.kind = PadSource::AXIS;
    s.index = a;
    s.sign = sign;
    return s;
}

Bindings defaults()
{
    Bindings b;
    const SDL_Scancode keys[C_COUNT] = {
        SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V,       // cross circle square triangle
        SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_1, SDL_SCANCODE_3,       // L1 R1 L2 R2
        SDL_SCANCODE_F, SDL_SCANCODE_H, SDL_SCANCODE_RETURN, SDL_SCANCODE_BACKSPACE,
        SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
        SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_W, SDL_SCANCODE_S,       // left stick
        SDL_SCANCODE_J, SDL_SCANCODE_L, SDL_SCANCODE_I, SDL_SCANCODE_K,       // right stick
    };
    std::copy(keys, keys + C_COUNT, b.key);
    b.pad[C_CROSS] = button(SDL_GAMEPAD_BUTTON_SOUTH);
    b.pad[C_CIRCLE] = button(SDL_GAMEPAD_BUTTON_EAST);
    b.pad[C_SQUARE] = button(SDL_GAMEPAD_BUTTON_WEST);
    b.pad[C_TRIANGLE] = button(SDL_GAMEPAD_BUTTON_NORTH);
    b.pad[C_L1] = button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    b.pad[C_R1] = button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    b.pad[C_L2] = axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 1);
    b.pad[C_R2] = axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1);
    b.pad[C_L3] = button(SDL_GAMEPAD_BUTTON_LEFT_STICK);
    b.pad[C_R3] = button(SDL_GAMEPAD_BUTTON_RIGHT_STICK);
    b.pad[C_START] = button(SDL_GAMEPAD_BUTTON_START);
    b.pad[C_SELECT] = button(SDL_GAMEPAD_BUTTON_BACK);
    b.pad[C_UP] = button(SDL_GAMEPAD_BUTTON_DPAD_UP);
    b.pad[C_DOWN] = button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    b.pad[C_LEFT] = button(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    b.pad[C_RIGHT] = button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    b.pad[C_LX_NEG] = axis(SDL_GAMEPAD_AXIS_LEFTX, -1);
    b.pad[C_LX_POS] = axis(SDL_GAMEPAD_AXIS_LEFTX, 1);
    b.pad[C_LY_NEG] = axis(SDL_GAMEPAD_AXIS_LEFTY, -1);
    b.pad[C_LY_POS] = axis(SDL_GAMEPAD_AXIS_LEFTY, 1);
    b.pad[C_RX_NEG] = axis(SDL_GAMEPAD_AXIS_RIGHTX, -1);
    b.pad[C_RX_POS] = axis(SDL_GAMEPAD_AXIS_RIGHTX, 1);
    b.pad[C_RY_NEG] = axis(SDL_GAMEPAD_AXIS_RIGHTY, -1);
    b.pad[C_RY_POS] = axis(SDL_GAMEPAD_AXIS_RIGHTY, 1);
    return b;
}

// ---- imoq_input.ini ----

std::string config_path()
{
    const char* base = SDL_GetBasePath(); // owned by SDL
    return std::string(base ? base : "") + "imoq_input.ini";
}

std::string pad_source_name(const PadSource& s)
{
    if (s.kind == PadSource::BUTTON) {
        const char* n = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(s.index));
        return n ? std::string("button:") + n : "none";
    }
    if (s.kind == PadSource::AXIS) {
        const char* n = SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(s.index));
        return n ? std::string("axis:") + n + (s.sign < 0 ? "-" : "+") : "none";
    }
    return "none";
}

PadSource parse_pad_source(const std::string& v)
{
    PadSource s;
    if (v.rfind("button:", 0) == 0) {
        SDL_GamepadButton b = SDL_GetGamepadButtonFromString(v.c_str() + 7);
        if (b != SDL_GAMEPAD_BUTTON_INVALID) {
            s = button(b);
        }
    }
    else if (v.rfind("axis:", 0) == 0 && v.size() > 6) {
        std::string name = v.substr(5, v.size() - 6);
        SDL_GamepadAxis a = SDL_GetGamepadAxisFromString(name.c_str());
        if (a != SDL_GAMEPAD_AXIS_INVALID) {
            s = axis(a, v.back() == '-' ? -1 : 1);
        }
    }
    return s;
}

void save()
{
    std::FILE* f = std::fopen(config_path().c_str(), "w");
    if (!f) {
        return;
    }
    std::fprintf(f, "# IMOQ controller bindings (edit in game: the ` menu, Game, Controller)\n\n[options]\ndeadzone=%.2f\n\n[keyboard]\n", g_bind.deadzone);
    for (int c = 0; c < C_COUNT; c++) {
        std::fprintf(f, "%s=%s\n", kControls[c].key, g_bind.key[c] ? SDL_GetScancodeName(g_bind.key[c]) : "none");
    }
    std::fprintf(f, "\n[gamepad]\n");
    for (int c = 0; c < C_COUNT; c++) {
        std::fprintf(f, "%s=%s\n", kControls[c].key, pad_source_name(g_bind.pad[c]).c_str());
    }
    std::fclose(f);
    g_dirty = false;
}

void load()
{
    g_bind = defaults();
    std::FILE* f = std::fopen(config_path().c_str(), "r");
    if (!f) {
        save(); // first run: write the defaults so the file can be edited by hand too
        return;
    }
    std::string section;
    char line[256];
    while (std::fgets(line, sizeof(line), f)) {
        std::string l(line);
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ')) {
            l.pop_back();
        }
        if (l.empty() || l[0] == '#') {
            continue;
        }
        if (l[0] == '[') {
            section = l;
            continue;
        }
        size_t eq = l.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string k = l.substr(0, eq), v = l.substr(eq + 1);
        if (section == "[options]" && k == "deadzone") {
            g_bind.deadzone = std::clamp(static_cast<float>(std::atof(v.c_str())), 0.0f, 0.9f);
            continue;
        }
        for (int c = 0; c < C_COUNT; c++) {
            if (k != kControls[c].key) {
                continue;
            }
            if (section == "[keyboard]") {
                g_bind.key[c] = v == "none" ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(v.c_str());
            }
            else if (section == "[gamepad]") {
                g_bind.pad[c] = parse_pad_source(v);
            }
        }
    }
    std::fclose(f);
}

// ---- gamepads ----

SDL_Gamepad* chosen_pad()
{
    for (SDL_Gamepad* p : g_pads) {
        if (SDL_GetGamepadID(p) == g_chosen) {
            return p;
        }
    }
    return g_pads.empty() ? nullptr : g_pads.front();
}

// Strength 0..1 of a gamepad source.
float source_level(SDL_Gamepad* p, const PadSource& s)
{
    if (!p) {
        return 0.0f;
    }
    if (s.kind == PadSource::BUTTON) {
        return SDL_GetGamepadButton(p, static_cast<SDL_GamepadButton>(s.index)) ? 1.0f : 0.0f;
    }
    if (s.kind == PadSource::AXIS) {
        // Raw deflection: stick pairs get a radial deadzone in stick_bytes(), and digital
        // controls bound to an axis press at half travel.
        float v = SDL_GetGamepadAxis(p, static_cast<SDL_GamepadAxis>(s.index)) / 32767.0f * static_cast<float>(s.sign);
        return std::clamp(v, 0.0f, 1.0f);
    }
    return 0.0f;
}

uint8_t stick_byte(float v)
{
    // Centred on 127, never 128: the game's SetAnalogStick (syspad.cpp) only computes an
    // angle when the Y byte differs from 128, so a pure left/right push read as "down".
    v = std::clamp(v, -1.0f, 1.0f);
    return static_cast<uint8_t>(std::lround(127.0f + v * (v < 0 ? 127.0f : 128.0f)));
}

// One stick's two bytes from its four direction levels. A radial deadzone, then the round
// gate of a modern pad stretched onto the DualShock 2's square one: the game ignores each
// axis within 48 of centre, so on a round gate diagonals lose their smaller axis and the
// character snaps to the four directions.
void stick_bytes(float xneg, float xpos, float yneg, float ypos, uint8_t* bx, uint8_t* by)
{
    float x = xpos - xneg;
    float y = ypos - yneg;
    float len = std::sqrt(x * x + y * y);
    float dz = g_bind.deadzone;
    if (len <= dz) {
        *bx = stick_byte(0.0f);
        *by = stick_byte(0.0f);
        return;
    }
    float mag = std::min(1.0f, (len - dz) / (1.0f - dz));
    float scale = mag / std::max(std::abs(x), std::abs(y));
    *bx = stick_byte(x * scale);
    *by = stick_byte(y * scale);
}

const char* face_label(SDL_Gamepad* p, SDL_GamepadButton b)
{
    if (!p) {
        return nullptr;
    }
    switch (SDL_GetGamepadButtonLabel(p, b)) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
    case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
    case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
    case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
    default: return nullptr;
    }
}

std::string pad_source_label(const PadSource& s)
{
    if (s.kind == PadSource::BUTTON) {
        const char* face = face_label(chosen_pad(), static_cast<SDL_GamepadButton>(s.index));
        if (face) {
            return face;
        }
        const char* n = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(s.index));
        return n ? n : "?";
    }
    if (s.kind == PadSource::AXIS) {
        const char* n = SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(s.index));
        bool trigger = s.index == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || s.index == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        return std::string(n ? n : "?") + (trigger ? "" : s.sign < 0 ? " -" : " +");
    }
    return "-";
}

} // namespace

void init()
{
    load();
    int n = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++) {
        if (SDL_Gamepad* p = SDL_OpenGamepad(ids[i])) {
            g_pads.push_back(p);
        }
    }
    SDL_free(ids);
}

void shutdown()
{
    if (g_dirty) {
        save();
    }
    for (SDL_Gamepad* p : g_pads) {
        SDL_CloseGamepad(p);
    }
    g_pads.clear();
}

void event(const SDL_Event& e)
{
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED: {
        for (SDL_Gamepad* p : g_pads) {
            if (SDL_GetGamepadID(p) == e.gdevice.which) {
                return;
            }
        }
        if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) {
            g_pads.push_back(p);
        }
        return;
    }
    case SDL_EVENT_GAMEPAD_REMOVED:
        for (size_t i = 0; i < g_pads.size(); i++) {
            if (SDL_GetGamepadID(g_pads[i]) == e.gdevice.which) {
                SDL_CloseGamepad(g_pads[i]);
                g_pads.erase(g_pads.begin() + static_cast<long>(i));
                break;
            }
        }
        return;
    case SDL_EVENT_KEY_DOWN:
        if (g_capture >= 0 && !g_capture_pad && !e.key.repeat) {
            if (e.key.scancode != SDL_SCANCODE_ESCAPE) {
                g_bind.key[g_capture] = e.key.scancode;
                save();
            }
            g_capture = -1;
        }
        return;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (g_capture >= 0 && g_capture_pad) {
            g_bind.pad[g_capture] = button(static_cast<SDL_GamepadButton>(e.gbutton.button));
            save();
            g_capture = -1;
        }
        return;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (g_capture >= 0 && g_capture_pad && std::abs(e.gaxis.value) > 24000) {
            g_bind.pad[g_capture] = axis(static_cast<SDL_GamepadAxis>(e.gaxis.axis), e.gaxis.value < 0 ? -1 : 1);
            save();
            g_capture = -1;
        }
        return;
    default:
        return;
    }
}

bool capturing()
{
    return g_capture >= 0;
}

// One port's pad state from keyboard and gamepad levels (0..1 per control).
ps2::PadState pad_from_levels(const float* level)
{
    ps2::PadState pad;
    pad.connected = true;
    if (!capturing()) {
        for (int c = 0; c < kButtonControls; c++) {
            if (level[c] >= 0.5f) {
                pad.buttons |= kControls[c].bit;
            }
        }
        stick_bytes(level[C_LX_NEG], level[C_LX_POS], level[C_LY_NEG], level[C_LY_POS], &pad.lx, &pad.ly);
        stick_bytes(level[C_RX_NEG], level[C_RX_POS], level[C_RY_NEG], level[C_RY_POS], &pad.rx, &pad.ry);
    }
    return pad;
}

void update()
{
    const bool* keys = SDL_GetKeyboardState(nullptr);
    SDL_Gamepad* p = chosen_pad();
    // Co-op: port 2 gets a gamepad other than port 1's; with only one, port 1 keeps the
    // keyboard and the gamepad goes to port 2.
    SDL_Gamepad* p2 = nullptr;
    if (ps2::coop()) {
        for (SDL_Gamepad* q : g_pads) {
            if (q != p) {
                p2 = q;
                break;
            }
        }
        if (!p2 && p) {
            p2 = p;
            p = nullptr;
        }
        static SDL_Gamepad* logged = reinterpret_cast<SDL_Gamepad*>(1);
        if (p2 != logged) {
            logged = p2;
            const char* n2 = p2 ? SDL_GetGamepadName(p2) : nullptr;
            const char* n1 = p ? SDL_GetGamepadName(p) : nullptr;
            ps2_log("[input] co-op: port 1 = keyboard%s%s, port 2 = %s", p ? " + " : "", p ? (n1 ? n1 : "gamepad") : "",
                p2 ? (n2 ? n2 : "gamepad") : "nothing (connect a gamepad)");
        }
    }
    for (int c = 0; c < C_COUNT; c++) {
        float k = g_bind.key[c] && keys[g_bind.key[c]] ? 1.0f : 0.0f;
        g_level[c] = std::max(k, source_level(p, g_bind.pad[c]));
    }
    ps2::pad_set_state(0, pad_from_levels(g_level));
    if (ps2::coop()) {
        ps2::PadState pad2;
        if (p2) {
            float level[C_COUNT];
            for (int c = 0; c < C_COUNT; c++) {
                level[c] = source_level(p2, g_bind.pad[c]);
            }
            pad2 = pad_from_levels(level);
        }
        ps2::pad_set_state(1, pad2);
    }
}

void draw_window(bool* open)
{
    ImGui::SetNextWindowSize(ImVec2(470, 640), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(60, 40), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Controller", open)) {
        ImGui::End();
        return;
    }
    // Gamepad choice
    SDL_Gamepad* cur = chosen_pad();
    const char* cur_name = cur ? SDL_GetGamepadName(cur) : "(none connected: keyboard only)";
    if (ImGui::BeginCombo("Gamepad", cur_name ? cur_name : "?")) {
        for (SDL_Gamepad* p : g_pads) {
            const char* n = SDL_GetGamepadName(p);
            ImGui::PushID(p);
            if (ImGui::Selectable(n ? n : "?", p == cur)) {
                g_chosen = SDL_GetGamepadID(p);
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (ImGui::SliderFloat("Stick deadzone", &g_bind.deadzone, 0.0f, 0.6f, "%.2f")) {
        g_dirty = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        save();
    }
    if (g_capture >= 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), g_capture_pad ? "Press a gamepad button or move a stick/trigger for %s (Esc cancels)"
                                                                          : "Press a key for %s (Esc cancels)",
            kControls[g_capture].label);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            g_capture = -1;
        }
    }
    else {
        ImGui::TextDisabled("Click a binding to change it, right-click to clear it.");
    }
    if (ImGui::BeginTable("bindings", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Control", ImGuiTableColumnFlags_WidthStretch, 1.3f);
        ImGui::TableSetupColumn("Keyboard", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Gamepad", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 50.0f);
        ImGui::TableHeadersRow();
        for (int c = 0; c < C_COUNT; c++) {
            ImGui::PushID(c);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(kControls[c].label);
            ImGui::TableNextColumn();
            {
                bool waiting = g_capture == c && !g_capture_pad;
                std::string label = waiting ? "..." : g_bind.key[c] ? SDL_GetScancodeName(g_bind.key[c]) : "-";
                if (ImGui::Button((label + "##key").c_str(), ImVec2(-1, 0))) {
                    g_capture = c;
                    g_capture_pad = false;
                }
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    g_bind.key[c] = SDL_SCANCODE_UNKNOWN;
                    save();
                }
            }
            ImGui::TableNextColumn();
            {
                bool waiting = g_capture == c && g_capture_pad;
                std::string label = waiting ? "..." : pad_source_label(g_bind.pad[c]);
                if (ImGui::Button((label + "##pad").c_str(), ImVec2(-1, 0))) {
                    g_capture = c;
                    g_capture_pad = true;
                }
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    g_bind.pad[c] = PadSource {};
                    save();
                }
            }
            ImGui::TableNextColumn();
            ImGui::ProgressBar(g_level[c], ImVec2(-1, 0), "");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ImGui::Button("Reset to defaults")) {
        g_bind = defaults();
        save();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Saved to %s", config_path().c_str());
    ImGui::End();
}

} // namespace host::input
