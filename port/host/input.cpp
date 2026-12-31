// Controller input: see input.h.
#include "host/input.h"
#include "host/settings.h"
#include "host/aura.h"
#ifdef IMOQ_UI_MODS
#include "host/ui_mods.h"
#include "ps2/ui_state_host.h"
#endif

#include "host/debug_overlay.h"
#include "host/host.h"
#include "host/overlay_online.h"
#include "host/touch.h"
#include "host/software_keyboard.h"

#include "ps2/actions.h"
#include "ps2/auto_attack.h"
#include "ps2/ps2.h"
#include "ps2/pointer.h"
#include "ps2/text_input.h"
#include "include/pc_input.h"
#include "include/pc_language.h"
#include "ps2/ps2_log.h"

#ifdef __ANDROID__
#include "android/android.h"
#endif
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace host::input {

namespace {

// The DualShock 2 controls the game reads: the 16 buttons, then each stick direction. Each is an
// action bound to any number of inputs (keys, mouse buttons and wheel, gamepad buttons and axes).
enum Control {
    C_CROSS, C_CIRCLE, C_SQUARE, C_TRIANGLE, C_L1, C_R1, C_L2, C_R2, C_L3, C_R3, C_START, C_SELECT,
    C_UP, C_DOWN, C_LEFT, C_RIGHT,
    C_LX_NEG, C_LX_POS, C_LY_NEG, C_LY_POS, C_RX_NEG, C_RX_POS, C_RY_NEG, C_RY_POS,
    C_COUNT
};
constexpr int kButtonControls = C_LX_NEG;
constexpr int kMaxBindings = 4;
constexpr float kMaxWalk = 0.84f; // Below the threshold for leaving a run.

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

// An input a control is bound to.
struct Source {
    enum Kind { NONE, KEY, MOUSE, WHEEL, PAD_BUTTON, PAD_AXIS } kind = NONE;
    int index = 0; // scancode, mouse button (SDL_BUTTON_*), SDL_GamepadButton, SDL_GamepadAxis
    int sign = 1;  // axis direction; wheel: up +1, down -1
    bool operator==(const Source& o) const { return kind == o.kind && index == o.index && sign == o.sign; }
};

struct Bindings {
    std::vector<Source> src[C_COUNT];
    int inner_deadzone = 5;
    int outer_deadzone = 90;
    bool mouse_camera = false;   // the mouse turns the camera (the right stick)
    float mouse_sens = 1.0f;
    bool mouse_invert_y = false;
    bool mouse_hold = true;      // ...only while the right button is held (else always, the pointer captured)
    bool wheel_zoom = true;      // with the mouse camera, the wheel moves it nearer or farther (unless bound)
    SDL_Scancode walk_key = SDL_SCANCODE_LSHIFT;
    float walk = 0.8f;
    int touch = touch::AUTO; // the on-screen controls
    float touch_size = 1.0f;
    bool aura_keyboard = false;
    bool pad_targets = false;
    bool pad_release = false;
    bool stick_look = false;
    bool bumper_targets = false;
    bool target_messages = true;
    bool pad_cursor = true;
    bool trackpad = true;
};
int g_keys_blocked;   // 1 blocked; 2 until every key is let go (the Enter that sent a chat line is also Start)

Bindings g_bind;
std::vector<SDL_Gamepad*> g_pads; // open gamepads, in connection order
SDL_JoystickID g_chosen = 0;      // gamepad that drives port 1 (0: the first one)
float g_level[C_COUNT];           // last read strength of each control, 0..1 (window display)

// Rebinding in progress: which control and which of its bindings (-1: a new one); armed once the
// click that started it is over, so that click isn't taken as the input.
int g_capture = -1;
int g_capture_slot = -1;
bool g_capture_armed = false;
bool sWaitForRelease = false;
bool g_dirty = false;

// The mouse, between updates: motion (the camera) and wheel steps, the latter held a few updates
// so the game, which reads the pad once a frame, sees them.
int g_wheel_hold[2]; // up, down: updates left pressed
bool g_text_mode = false; // the game's name entry takes typed text (update)
bool g_key_after_text[SDL_SCANCODE_COUNT]; // typing or navigating a panel owns each key until release
bool g_relative = false;   // the pointer is captured for the mouse camera
bool g_look_held = false;  // the right button is held down for the mouse camera
float g_look_x = 0, g_look_y = 0; // where the pointer was when it was, to put it back
// ... the same point on the desktop (X11: held there during the hold, issue #9)
float g_look_gx = 0, g_look_gy = 0;

struct ControllerCursor {
    bool stick = false;
    bool touch = false;
    bool tap = false;
    bool secondary = false;
    bool left = false;
    bool right = false;
    bool toggle = false;
    bool cancel_toggle = false;
    bool consumed[SDL_GAMEPAD_BUTTON_COUNT] = {};
    ImVec2 position = { -1, -1 };
    ImVec2 finger;
    float distance = 0;
    float scroll = 0;
    Uint64 touched = 0;
};

ControllerCursor sCursor;

Source key(SDL_Scancode code)
{
    return { Source::KEY, code };
}

Source button(SDL_GamepadButton button)
{
    return { Source::PAD_BUTTON, button };
}

Source axis(SDL_GamepadAxis axis, int sign)
{
    return { Source::PAD_AXIS, axis, sign };
}

Source mouse(int button)
{
    return { Source::MOUSE, button };
}

Source wheel(int sign)
{
    return { Source::WHEEL, 0, sign };
}

Bindings defaults()
{
    Bindings b;
    const SDL_Scancode keys[C_COUNT] = {
        SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V,       // cross circle square triangle
        SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_PAGEUP, SDL_SCANCODE_PAGEDOWN, // L1 R1 L2 R2 (1-0: left for UI mods' hotkeys)
        SDL_SCANCODE_F, SDL_SCANCODE_H, SDL_SCANCODE_RETURN, SDL_SCANCODE_BACKSPACE,
        SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
        SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_W, SDL_SCANCODE_S,       // left stick
        SDL_SCANCODE_J, SDL_SCANCODE_L, SDL_SCANCODE_I, SDL_SCANCODE_K,       // right stick
    };
    const Source pads[C_COUNT] = {
        button(SDL_GAMEPAD_BUTTON_SOUTH), button(SDL_GAMEPAD_BUTTON_EAST), button(SDL_GAMEPAD_BUTTON_WEST), button(SDL_GAMEPAD_BUTTON_NORTH),
        button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER), axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 1),
        axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1), button(SDL_GAMEPAD_BUTTON_LEFT_STICK), button(SDL_GAMEPAD_BUTTON_RIGHT_STICK),
        button(SDL_GAMEPAD_BUTTON_START), button(SDL_GAMEPAD_BUTTON_BACK), button(SDL_GAMEPAD_BUTTON_DPAD_UP),
        button(SDL_GAMEPAD_BUTTON_DPAD_DOWN), button(SDL_GAMEPAD_BUTTON_DPAD_LEFT), button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT),
        axis(SDL_GAMEPAD_AXIS_LEFTX, -1), axis(SDL_GAMEPAD_AXIS_LEFTX, 1), axis(SDL_GAMEPAD_AXIS_LEFTY, -1), axis(SDL_GAMEPAD_AXIS_LEFTY, 1),
        axis(SDL_GAMEPAD_AXIS_RIGHTX, -1), axis(SDL_GAMEPAD_AXIS_RIGHTX, 1), axis(SDL_GAMEPAD_AXIS_RIGHTY, -1), axis(SDL_GAMEPAD_AXIS_RIGHTY, 1),
    };
    for (int c = 0; c < C_COUNT; c++) {
        b.src[c] = { key(keys[c]), pads[c] };
    }
    return b;
}

// ---- names (imoq_input.ini) and labels (the window) ----

const char* mouse_name(int b)
{
    switch (b) {
    case SDL_BUTTON_LEFT: return "left";
    case SDL_BUTTON_MIDDLE: return "middle";
    case SDL_BUTTON_RIGHT: return "right";
    case SDL_BUTTON_X1: return "x1";
    case SDL_BUTTON_X2: return "x2";
    default: return "?";
    }
}

std::string source_name(const Source& s)
{
    switch (s.kind) {
    case Source::KEY: {
        const char* n = SDL_GetScancodeName(static_cast<SDL_Scancode>(s.index));
        return n && *n ? std::string("key:") + n : "";
    }
    case Source::MOUSE: return std::string("mouse:") + mouse_name(s.index);
    case Source::WHEEL: return s.sign > 0 ? "wheel:up" : "wheel:down";
    case Source::PAD_BUTTON: {
        const char* n = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(s.index));
        return n ? std::string("pad:button:") + n : "";
    }
    case Source::PAD_AXIS: {
        const char* n = SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(s.index));
        return n ? std::string("pad:axis:") + n + (s.sign < 0 ? "-" : "+") : "";
    }
    default: return "";
    }
}

Source parse_pad(const std::string& v) // "button:a", "axis:leftx-" (the old [gamepad] form)
{
    Source s;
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

Source parse_source(const std::string& v)
{
    Source s;
    if (v.rfind("key:", 0) == 0) {
        SDL_Scancode k = SDL_GetScancodeFromName(v.c_str() + 4);
        if (k != SDL_SCANCODE_UNKNOWN) {
            s = key(k);
        }
    }
    else if (v.rfind("mouse:", 0) == 0) {
        std::string m = v.substr(6);
        int b = m == "left" ? SDL_BUTTON_LEFT : m == "middle" ? SDL_BUTTON_MIDDLE : m == "right" ? SDL_BUTTON_RIGHT : m == "x1" ? SDL_BUTTON_X1 : m == "x2" ? SDL_BUTTON_X2 : 0;
        if (b) {
            s = mouse(b);
        }
    }
    else if (v == "wheel:up" || v == "wheel:down") {
        s = wheel(v == "wheel:up" ? 1 : -1);
    }
    else if (v.rfind("pad:", 0) == 0) {
        s = parse_pad(v.substr(4));
    }
    return s;
}

SDL_Gamepad* chosen_pad()
{
    for (SDL_Gamepad* p : g_pads) {
        if (!g_chosen || SDL_GetGamepadID(p) == g_chosen) {
            return p;
        }
    }
    return g_pads.empty() ? nullptr : g_pads.front();
}

bool Is_Selected_Gamepad(SDL_JoystickID id)
{
    SDL_Gamepad* pad = chosen_pad();
    return pad && SDL_GetGamepadID(pad) == id;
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

std::string source_label(const Source& s)
{
    switch (s.kind) {
    case Source::KEY: {
        const char* n = SDL_GetScancodeName(static_cast<SDL_Scancode>(s.index));
        return n && *n ? n : "?";
    }
    case Source::MOUSE: {
        static const char* names[] = { "?", "Mouse left", "Mouse middle", "Mouse right", "Mouse 4", "Mouse 5" };
        return s.index >= 1 && s.index <= 5 ? names[s.index] : "Mouse ?";
    }
    case Source::WHEEL: return s.sign > 0 ? "Wheel up" : "Wheel down";
    case Source::PAD_BUTTON: {
        const char* face = face_label(chosen_pad(), static_cast<SDL_GamepadButton>(s.index));
        if (face) {
            return std::string("Pad ") + face;
        }
        const char* n = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(s.index));
        return std::string("Pad ") + (n ? n : "?");
    }
    case Source::PAD_AXIS: {
        const char* n = SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(s.index));
        bool trigger = s.index == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || s.index == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        return std::string("Pad ") + (n ? n : "?") + (trigger ? "" : s.sign < 0 ? " -" : " +");
    }
    default: return "-";
    }
}

// ---- imoq_input.ini ----

std::string config_path()
{
    const char* base = SDL_GetBasePath(); // owned by SDL
    return std::string(base ? base : "") + "imoq_input.ini";
}

void save()
{
    if (!g_bind.pad_targets && imoq_target_party_index() >= 0) {
        imoq_target_request(IMOQ_TARGET_PARTY_CLEAR);
    }
    std::FILE* f = std::fopen(config_path().c_str(), "w");
    if (!f) {
        return;
    }
    std::fprintf(f,
        "# Aura controls (Game > Controller). Separate bindings with commas.\n"
        "# key:<key>, mouse:<button>, wheel:up|down, pad:button:<button>, pad:axis:<axis>+ or -.\n\n[options]\n"
        "inner_deadzone=%.2f\nouter_deadzone=%.2f\nmouse_camera=%d\nmouse_sensitivity=%.2f\nmouse_invert_y=%d\nmouse_hold_right=%d\nwheel_zoom=%d\n"
        "# Maximum left stick input while walking.\nwalk_key=%s\nwalk=%.2f\n"
        "# On-screen controls: 0 on Android, 1 after any touch, 2 never.\ntouch_controls=%d\ntouch_size=%.2f\n"
        "aura_keyboard=%d\npad_cursor=%d\ntrackpad=%d\npad_targets=%d\npad_release=%d\nstick_look=%d\nbumper_targets=%d\ntarget_messages=%d\n\n[bindings]\n",
        g_bind.inner_deadzone / 100.0, g_bind.outer_deadzone / 100.0,
        g_bind.mouse_camera ? 1 : 0, g_bind.mouse_sens, g_bind.mouse_invert_y ? 1 : 0, g_bind.mouse_hold ? 1 : 0,
        g_bind.wheel_zoom ? 1 : 0, g_bind.walk_key ? SDL_GetScancodeName(g_bind.walk_key) : "none", g_bind.walk,
        g_bind.touch, g_bind.touch_size, g_bind.aura_keyboard, g_bind.pad_cursor, g_bind.trackpad,
        g_bind.pad_targets, g_bind.pad_release, g_bind.stick_look, g_bind.bumper_targets,
        g_bind.target_messages);
    touch::set(g_bind.touch, g_bind.touch_size);
    for (int c = 0; c < C_COUNT; c++) {
        std::string line;
        for (const Source& s : g_bind.src[c]) {
            std::string n = source_name(s);
            if (!n.empty()) {
                line += (line.empty() ? "" : ",") + n;
            }
        }
        std::fprintf(f, "%s=%s\n", kControls[c].key, line.c_str());
    }
    std::fclose(f);
    g_dirty = false;
}

void add_source(int c, const Source& s)
{
    if (s.kind == Source::NONE || static_cast<int>(g_bind.src[c].size()) >= kMaxBindings) {
        return;
    }
    if (std::find(g_bind.src[c].begin(), g_bind.src[c].end(), s) == g_bind.src[c].end()) {
        g_bind.src[c].push_back(s);
    }
}

void load()
{
    g_bind = defaults();
    std::FILE* f = std::fopen(config_path().c_str(), "r");
    if (!f) {
        save(); // first run: write the defaults so the file can be edited by hand too
        return;
    }
    // The file before input actions had a key under [keyboard] and a gamepad input under
    // [gamepad] per control: read into bindings the same way.
    bool cleared[C_COUNT] = {};
    bool old_layout = false;
    int inner = g_bind.inner_deadzone;
    int outer = g_bind.outer_deadzone;
    bool has_inner = false;
    std::string section;
    char line[1024];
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
            old_layout |= section == "[keyboard]" || section == "[gamepad]";
            continue;
        }
        size_t eq = l.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string k = l.substr(0, eq), v = l.substr(eq + 1);
        if (section == "[options]") {
            if (k == "inner_deadzone" || k == "outer_deadzone" || k == "deadzone") {
                char* end;
                const float value = std::strtof(v.c_str(), &end);
                if (end == v.c_str() || *end || !std::isfinite(value) || value < 0.0f || value > 1.0f) {
                    continue;
                }
                const int percent = static_cast<int>(std::lround(value * 100.0f));
                if (k == "outer_deadzone") {
                    outer = percent;
                }
                else if (k == "inner_deadzone") {
                    inner = percent;
                    has_inner = true;
                }
                else if (!has_inner && percent != 15) {
                    inner = percent; // Only migrate custom settings.
                }
            }
            else if (k == "wheel_zoom") {
                g_bind.wheel_zoom = std::atoi(v.c_str()) != 0;
            }
            else if (k == "mouse_hold_right") {
                g_bind.mouse_hold = std::atoi(v.c_str()) != 0;
            }
            else if (k == "mouse_camera") {
                g_bind.mouse_camera = std::atoi(v.c_str()) != 0;
            }
            else if (k == "mouse_sensitivity") {
                g_bind.mouse_sens = std::clamp(static_cast<float>(std::atof(v.c_str())), 0.05f, 10.0f);
            }
            else if (k == "mouse_invert_y") {
                g_bind.mouse_invert_y = std::atoi(v.c_str()) != 0;
            }
            else if (k == "walk_key") {
                g_bind.walk_key = v == "none" ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(v.c_str());
            }
            else if (k == "aura_keyboard") {
                g_bind.aura_keyboard = std::atoi(v.c_str()) != 0;
            }
            else if (k == "pad_cursor") {
                g_bind.pad_cursor = std::atoi(v.c_str()) != 0;
            }
            else if (k == "pad_targets") {
                g_bind.pad_targets = std::atoi(v.c_str()) != 0;
            }
            else if (k == "pad_release") {
                g_bind.pad_release = std::atoi(v.c_str()) != 0;
            }
            else if (k == "stick_look") {
                g_bind.stick_look = std::atoi(v.c_str()) != 0;
            }
            else if (k == "bumper_targets") {
                g_bind.bumper_targets = std::atoi(v.c_str()) != 0;
            }
            else if (k == "target_messages") {
                g_bind.target_messages = std::atoi(v.c_str()) != 0;
            }
            else if (k == "trackpad") {
                g_bind.trackpad = std::atoi(v.c_str()) != 0;
            }
            else if (k == "touch_controls") {
                g_bind.touch = std::clamp(std::atoi(v.c_str()), 0, 2);
            }
            else if (k == "touch_size") {
                const float size = std::strtof(v.c_str(), nullptr);
                if (std::isfinite(size)) {
                    g_bind.touch_size = std::clamp(size, 0.6f, 1.6f);
                }
            }
            else if (k == "walk") {
                const float walk = std::strtof(v.c_str(), nullptr);
                if (std::isfinite(walk)) {
                    g_bind.walk = std::clamp(walk, 0.4f, kMaxWalk);
                }
            }
            continue;
        }
        for (int c = 0; c < C_COUNT; c++) {
            if (k != kControls[c].key) {
                continue;
            }
            auto drop = [&](bool pad_kind) { // (the old layout set the key and the gamepad input apart)
                auto& v = g_bind.src[c];
                v.erase(std::remove_if(v.begin(), v.end(), [&](const Source& x) {
                    bool is_pad = x.kind == Source::PAD_BUTTON || x.kind == Source::PAD_AXIS;
                    return is_pad == pad_kind;
                }), v.end());
            };
            if (section == "[bindings]" && !cleared[c]) {
                g_bind.src[c].clear(); // (the file says all it's bound to)
                cleared[c] = true;
            }
            else if (section == "[keyboard]") {
                drop(false);
            }
            else if (section == "[gamepad]") {
                drop(true);
            }
            if (section == "[bindings]") {
                size_t start = 0;
                while (start <= v.size()) {
                    size_t comma = v.find(',', start);
                    std::string item = v.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                    add_source(c, parse_source(item));
                    if (comma == std::string::npos) {
                        break;
                    }
                    start = comma + 1;
                }
            }
            else if (section == "[keyboard]" && v != "none") {
                SDL_Scancode sc = SDL_GetScancodeFromName(v.c_str());
                if (sc != SDL_SCANCODE_UNKNOWN) {
                    add_source(c, key(sc));
                }
            }
            else if (section == "[gamepad]") {
                add_source(c, parse_pad(v));
            }
        }
    }
    if (inner < outer) {
        g_bind.inner_deadzone = inner;
        g_bind.outer_deadzone = outer;
    }
    std::fclose(f);
    touch::set(g_bind.touch, g_bind.touch_size);
    // Move the old trigger defaults together to free the number row for hotbars.
    bool moved = false;
    for (int c : { static_cast<int>(C_L2), static_cast<int>(C_R2) }) {
        for (Source& s : g_bind.src[c]) {
            if (s.kind == Source::KEY && s.index == (c == C_L2 ? SDL_SCANCODE_1 : SDL_SCANCODE_3)) {
                s = key(c == C_L2 ? SDL_SCANCODE_PAGEUP : SDL_SCANCODE_PAGEDOWN);
                moved = true;
            }
        }
    }
    if (old_layout || moved) {
        save(); // (written in the bindings layout from now on)
    }
}

// ---- reading ----

// Wheel zoom works over the game even with the menu bar open.
bool mouse_for_game(bool zoom = false)
{
#ifdef IMOQ_UI_MODS
    if (ui_mods::menu_takes_pad() || ui_mods::editor_open()) {
        return false;
    }
#endif
    return (zoom || !overlay::wants_pointer()) && !(ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse);
}

// Strength 0..1 of an input (gamepad ones from `p`; keyboard and mouse ones when `desk`).
float source_level(const Source& s, SDL_Gamepad* p, bool desk, const bool* keys, SDL_MouseButtonFlags mouse_buttons)
{
    switch (s.kind) {
    case Source::KEY:
        // (typing into the game's name entry: the keys are letters, not the pad; Return and Tab go
        // to it as typed codes too, issue #8: Return finishes the name, Tab goes on to the next)
        if (g_text_mode) {
            return 0.0f;
        }
        // (the Return or Esc that ended the typing, still held, isn't a press of OK or Cancel)
        if (s.index >= 0 && s.index < SDL_SCANCODE_COUNT && g_key_after_text[s.index]) {
            if (keys && keys[s.index]) {
                return 0.0f;
            }
            g_key_after_text[s.index] = false;
        }
        return desk && keys && !g_keys_blocked && keys[s.index] ? 1.0f : 0.0f;
    case Source::MOUSE:
        if (s.index == SDL_BUTTON_RIGHT && g_bind.mouse_camera && g_bind.mouse_hold) {
            return 0.0f; // (the right button is the mouse camera's)
        }
        return desk && mouse_for_game() && (mouse_buttons & SDL_BUTTON_MASK(s.index)) ? 1.0f : 0.0f;
    case Source::WHEEL:
        return desk && g_wheel_hold[s.sign > 0 ? 0 : 1] > 0 ? 1.0f : 0.0f;
    case Source::PAD_BUTTON: {
        bool down = p && SDL_GetGamepadButton(p, static_cast<SDL_GamepadButton>(s.index));
        if (desk && s.index >= 0 && s.index < SDL_GAMEPAD_BUTTON_COUNT) {
            // A pointer click or scroll belongs to the cursor until release.
            bool& consumed = sCursor.consumed[s.index];
            consumed = down && (consumed || Cursor_Active());
            down = down && !consumed;
        }
        return down ? 1.0f : 0.0f;
    }
    case Source::PAD_AXIS: {
        if (!p) {
            return 0.0f;
        }
        // Apply the deadzone to each stick as a pair.
        float v = SDL_GetGamepadAxis(p, static_cast<SDL_GamepadAxis>(s.index)) / 32767.0f * static_cast<float>(s.sign);
        return std::clamp(v, 0.0f, 1.0f);
    }
    default:
        return 0.0f;
    }
}

uint8_t Stick_Byte(float value)
{
    return static_cast<uint8_t>(std::clamp(std::lround(128.0f + value * 128.0f), 0L, 255L));
}

void Stick_Bytes(float x, float y, uint8_t& horizontal, uint8_t& vertical, float limit = 1.0f)
{
    const float length = std::sqrt(x * x + y * y);
    const float travel = length * 100.0f;
    if (travel <= g_bind.inner_deadzone) {
        horizontal = vertical = 128;
        return;
    }

    const float strength = (travel - g_bind.inner_deadzone) / (g_bind.outer_deadzone - g_bind.inner_deadzone);
    const float scale = std::min(limit, strength) / length;
    horizontal = Stick_Byte(x * scale);
    vertical = Stick_Byte(y * scale);
}

// Mouse look's scale: the game's angle units (65536 a turn) per pixel of motion.
constexpr float kLookPerPixel = 24.0f;
// ... and camera distance per wheel notch (mouse_camera.cpp keeps it within 280-1950).
constexpr float kZoomPerNotch = 120.0f;

bool Is_Bound(const Source& source, Control except = C_COUNT)
{
    for (int control = 0; control < C_COUNT; ++control) {
        const auto& sources = g_bind.src[control];
        if (control != except && std::find(sources.begin(), sources.end(), source) != sources.end()) {
            return true;
        }
    }
    return false;
}

} // namespace

static void Open_Gamepad(SDL_JoystickID id)
{
    if (SDL_Gamepad* pad = SDL_OpenGamepad(id)) {
        g_pads.push_back(pad);
        const char* name = SDL_GetGamepadName(pad);
        ps2_log("[input] controller connected: %s", name ? name : "unnamed");
    }
}

void init()
{
    load();
    int n = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++) {
        Open_Gamepad(ids[i]);
    }
    SDL_free(ids);
}

void shutdown()
{
    if (g_dirty) {
        save();
    }
    if (SDL_Window* w = SDL_GetKeyboardFocus()) {
        SDL_SetWindowRelativeMouseMode(w, false);
    }
    for (SDL_Gamepad* p : g_pads) {
        SDL_CloseGamepad(p);
    }
    g_pads.clear();
}

namespace {

// The input that completes a rebinding.
void captured(const Source& s)
{
    if (g_capture < 0) {
        return;
    }
    auto& v = g_bind.src[g_capture];
    if (std::find(v.begin(), v.end(), s) == v.end()) {
        if (g_capture_slot >= 0 && g_capture_slot < static_cast<int>(v.size())) {
            v[static_cast<size_t>(g_capture_slot)] = s;
        }
        else if (static_cast<int>(v.size()) < kMaxBindings) {
            v.push_back(s);
        }
        save();
    }
    g_capture = -1;
}

} // namespace

static void Set_Stick_Cursor(bool active)
{
    if (sCursor.stick != active) {
        sCursor.stick = active;
        ps2_log("[input] controller pointer %s", active ? "on" : "off");
    }
}

static void Leave_Cursor()
{
    Set_Stick_Cursor(false);
    sCursor.touch = false;
    sCursor.cancel_toggle = true; // Releasing L3 must not turn it back on.
}

static void Reset_Cursor()
{
    const bool left = sCursor.left, right = sCursor.right;
    Set_Stick_Cursor(false);
    sCursor = {};
    // Cursor_Frame sends the releases through the same queue as the presses.
    sCursor.left = left;
    sCursor.right = right;
}

bool Cursor_Active()
{
    return sCursor.stick || sCursor.touch;
}

const char* Cursor_Source()
{
    if (!Cursor_Active() || SoftwareKeyboard::Active()) {
        return nullptr;
    }
    return sCursor.stick ? "stick" : "trackpad";
}

static void Trackpad(const SDL_GamepadTouchpadEvent& event)
{
    if (!g_bind.trackpad || !Is_Selected_Gamepad(event.which) || capturing() || SoftwareKeyboard::Active() || !ImGui::GetCurrentContext()) {
        return;
    }
    if (event.finger != 0) {
        if (event.type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN) {
            sCursor.secondary = true;
        }
        return;
    }
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    if (event.type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN) {
        if (sCursor.position.x < 0) {
            sCursor.position = { size.x * 0.5f, size.y * 0.5f };
        }
        sCursor.touched = SDL_GetTicks();
        sCursor.secondary = false;
        sCursor.distance = 0;
        sCursor.touch = true;
    }
    else if (event.type == SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION && sCursor.touch) {
        const float dx = event.x - sCursor.finger.x;
        const float dy = event.y - sCursor.finger.y;
        sCursor.distance += std::abs(dx) + std::abs(dy);
        sCursor.position.x += dx * size.x;
        sCursor.position.y += dy * size.y;
    }
    else if (event.type == SDL_EVENT_GAMEPAD_TOUCHPAD_UP) {
        sCursor.tap = sCursor.touched && SDL_GetTicks() - sCursor.touched < 240 && sCursor.distance < 0.025f;
    }
    sCursor.finger = { event.x, event.y };
}

const char* g_last_device = ""; // (last_device: the kind of input used last)
const char* sLastAction = "";
const char* sLastKeyDevice = nullptr;

// A page of text (ps2/text_input.h): letters by code point, line ends as 10.
static void type_text(const char* text)
{
    while (*text) {
        const int bytes = PC_Utf8Length(text);
        const int c = bytes ? static_cast<int>(PC_Codepoint(text, bytes)) : static_cast<unsigned char>(*text);
        if (c == '\n' || c >= 32) {
            ps2::text::push(c);
        }
        text += bytes ? bytes : 1;
    }
}

// ... and the keys that move in it; false for the others.
static bool page_key(const SDL_KeyboardEvent& key)
{
    static const std::pair<SDL_Scancode, int> kKeys[] = { { SDL_SCANCODE_LEFT, PC_KEY_LEFT }, { SDL_SCANCODE_RIGHT, PC_KEY_RIGHT }, { SDL_SCANCODE_UP, PC_KEY_UP },
        { SDL_SCANCODE_DOWN, PC_KEY_DOWN }, { SDL_SCANCODE_HOME, PC_KEY_HOME }, { SDL_SCANCODE_END, PC_KEY_END }, { SDL_SCANCODE_DELETE, PC_KEY_DELETE } };
    const bool ctrl = (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
    if (ctrl && key.key == SDLK_V) {
        if (char* text = SDL_GetClipboardText()) {
            type_text(text);
            SDL_free(text);
        }
        return true;
    }
    if (ctrl && (key.scancode == SDL_SCANCODE_RETURN || key.scancode == SDL_SCANCODE_KP_ENTER)) {
        if (!key.repeat) {
            ps2::text::push(PC_KEY_SEND);
        }
        return true;
    }
    for (const auto& [code, c] : kKeys) {
        if (key.scancode == code) {
            ps2::text::push(c);
            return true;
        }
    }
    return false;
}

void event(const SDL_Event& e)
{
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
        Trackpad(e.gtouchpad);
        return;
    case SDL_EVENT_KEY_DOWN:
        Leave_Cursor();
        g_last_device = sLastAction = sLastKeyDevice = "keyboard";
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (g_relative || (!e.motion.xrel && !e.motion.yrel)) {
            break;
        }
        [[fallthrough]];
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_WHEEL:
        Leave_Cursor();
        g_last_device = "mouse";
        if (e.type != SDL_EVENT_MOUSE_MOTION) {
            sLastAction = "mouse";
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (Is_Selected_Gamepad(e.gbutton.which)) {
            const auto key = e.gbutton.button;
            if (key == SDL_GAMEPAD_BUTTON_LEFT_STICK) {
                sCursor.cancel_toggle = false;
            }
            else if (key == SDL_GAMEPAD_BUTTON_TOUCHPAD && g_bind.trackpad) {
                sCursor.touch = true;
                sCursor.touched = 0;
            }
            else if (key <= SDL_GAMEPAD_BUTTON_NORTH || key == SDL_GAMEPAD_BUTTON_BACK || key == SDL_GAMEPAD_BUTTON_START || key == SDL_GAMEPAD_BUTTON_RIGHT_STICK) {
                Leave_Cursor();
            }
            else if (key != SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && key != SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                sCursor.touch = false;
            }
            // Another event can dismiss the cursor before the next poll.
            if (key < SDL_GAMEPAD_BUTTON_COUNT) {
                sCursor.consumed[key] = Cursor_Active();
            }
            g_last_device = sLastAction = sLastKeyDevice = "pad";
        }
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (std::abs(e.gaxis.value) > 16000 && Is_Selected_Gamepad(e.gaxis.which)) {
            sCursor.touch = false;
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
                Leave_Cursor();
            }
            g_last_device = sLastAction = sLastKeyDevice = "pad";
        }
        break;
    default:
        break;
    }
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED: {
        for (SDL_Gamepad* p : g_pads) {
            if (SDL_GetGamepadID(p) == e.gdevice.which) {
                return;
            }
        }
        Open_Gamepad(e.gdevice.which);
        return;
    }
    case SDL_EVENT_GAMEPAD_REMOVED:
        for (auto pad = g_pads.begin(); pad != g_pads.end(); ++pad) {
            if (SDL_GetGamepadID(*pad) == e.gdevice.which) {
                if (*pad == chosen_pad()) {
                    sWaitForRelease = false;
                    Reset_Cursor();
                    g_capture = -1;
                }
                SDL_CloseGamepad(*pad);
                g_pads.erase(pad);
                ps2_log("[input] controller disconnected");
                if (g_pads.empty() && sLastKeyDevice && std::strcmp(sLastKeyDevice, "pad") == 0) {
                    if (std::strcmp(g_last_device, "pad") == 0) {
                        g_last_device = "";
                    }
                    if (std::strcmp(sLastAction, "pad") == 0) {
                        sLastAction = "";
                    }
                    sLastKeyDevice = nullptr;
                }
                break;
            }
        }
        return;
    case SDL_EVENT_TEXT_INPUT:
        if (g_text_mode && e.text.text && ps2::text::page()) {
            type_text(e.text.text);
        }
        else if (g_text_mode && e.text.text) {
            for (const char* c = e.text.text; *c; c++) {
                if (*c > 0x20 && *c < 0x7f) {
                    ps2::text::push(*c); // (the game takes what its own grids have)
                }
            }
        }
        return;
    case SDL_EVENT_KEY_DOWN:
        if (g_text_mode && e.key.scancode == SDL_SCANCODE_BACKSPACE) {
            ps2::text::push(8);
            return;
        }
        if (g_text_mode && ps2::text::page() && page_key(e.key)) {
            return;
        }
        if (g_text_mode && !e.key.repeat && (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_KP_ENTER)) {
            ps2::text::push(13); // (the name done: the grid's Enter, pressed)
            return;
        }
        if (g_text_mode && !e.key.repeat && e.key.scancode == SDL_SCANCODE_ESCAPE) {
            ps2::text::push(27); // (leave the text as it was: the desktop's text rows; a name entry ignores it)
            return;
        }
        if (g_text_mode && !e.key.repeat && e.key.scancode == SDL_SCANCODE_TAB) {
            ps2::text::push((e.key.mod & SDL_KMOD_SHIFT) ? 11 : 9); // (on to the next name; Shift: back)
            return;
        }
        if (g_capture < 0 && !e.key.repeat && e.key.scancode == SDL_SCANCODE_M && (e.key.mod & SDL_KMOD_CTRL)) {
            g_bind.mouse_camera = !g_bind.mouse_camera; // Ctrl+M: the mouse camera on or off, anywhere
            save();
            ps2_log("[input] mouse camera %s (Ctrl+M)", g_bind.mouse_camera ? "on" : "off");
            return;
        }
        if (g_capture >= 0 && !e.key.repeat) {
            if (e.key.scancode == SDL_SCANCODE_ESCAPE) {
                g_capture = -1;
            }
            else {
                captured(key(e.key.scancode));
                g_key_after_text[e.key.scancode] = true;
            }
        }
        return;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button == SDL_BUTTON_LEFT) {
            ps2::pointer::release(); // (a drag over a game screen ends)
        }
        return;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (g_capture >= 0 && g_capture_armed) {
            captured(mouse(e.button.button));
            return;
        }
        if (e.button.button == SDL_BUTTON_LEFT && !g_relative && mouse_for_game() && !Is_Bound(mouse(SDL_BUTTON_LEFT))) { // (bound to a control: that control)
            float x, y;
            if (host::picture_point(e.button.x, e.button.y, &x, &y)) {
                ps2::pointer::click(x, y); // (the game's own screens: what's under it, pc_input.h)
            }
        }
        if (e.button.button == SDL_BUTTON_RIGHT && !g_relative && mouse_for_game() && !Is_Bound(mouse(SDL_BUTTON_RIGHT))) {
            float x, y;
            if (host::picture_point(e.button.x, e.button.y, &x, &y)) {
                ps2::pointer::back(); // (the game's own screens: Cancel)
            }
        }
        return; // (the right button's hold for the mouse camera: update(), from its state)
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        Reset_Cursor();
        g_look_held = false;
        return;
    case SDL_EVENT_MOUSE_WHEEL: {
        int dir = e.wheel.y > 0 ? 1 : e.wheel.y < 0 ? -1 : 0;
        if (!dir) {
            return;
        }
        if (g_capture >= 0 && g_capture_armed) {
            captured(wheel(dir));
            return;
        }
        const bool bound = Is_Bound(wheel(dir));
        const bool zoom = !bound && !aura::Active() && g_bind.mouse_camera && g_bind.wheel_zoom && !overlay::Controller_Menu();
        if (!g_relative && !mouse_for_game(zoom)) {
            return;
        }
        if (!bound) {
            if (!overlay::wants_pointer()) {
                ps2::pointer::wheel(-dir);
            }
            if (zoom) {
                const float notches = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
                ps2::mouse_add(0.0f, 0.0f, -notches * kZoomPerNotch);
            }
            return;
        }
        g_wheel_hold[dir > 0 ? 0 : 1] = 4; // (the game reads the pad once a frame: held a few fields)
        return;
    }
    case SDL_EVENT_MOUSE_MOTION:
        if (!g_relative && mouse_for_game()) {
            float x, y;
            if (host::picture_point(e.motion.x, e.motion.y, &x, &y)) {
                ps2::pointer::move(x, y);
            }
        }
        if (g_bind.mouse_camera && g_relative) {
            // Straight to the camera's angles (port/game/mouse_camera.cpp), not through the stick.
            float k = kLookPerPixel * g_bind.mouse_sens;
            ps2::mouse_add(-e.motion.xrel * k, (g_bind.mouse_invert_y ? -1.0f : 1.0f) * e.motion.yrel * k, 0.0f);
        }
        return;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (g_capture >= 0 && Is_Selected_Gamepad(e.gbutton.which)) {
            // Bind a stick click on release so clicking both can cancel the rebind.
            const auto button_code = static_cast<SDL_GamepadButton>(e.gbutton.button);
            const bool stick = button_code == SDL_GAMEPAD_BUTTON_LEFT_STICK || button_code == SDL_GAMEPAD_BUTTON_RIGHT_STICK;
            if (e.type == (stick ? SDL_EVENT_GAMEPAD_BUTTON_UP : SDL_EVENT_GAMEPAD_BUTTON_DOWN)) {
                captured(button(button_code));
                sWaitForRelease = true;
            }
        }
        return;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (g_capture >= 0 && std::abs(e.gaxis.value) > 24000 && Is_Selected_Gamepad(e.gaxis.which)) {
            captured(axis(static_cast<SDL_GamepadAxis>(e.gaxis.axis), e.gaxis.value < 0 ? -1 : 1));
            sWaitForRelease = true;
        }
        return;
    default:
        return;
    }
}

bool capturing()
{
#ifdef IMOQ_UI_MODS
    if (ui_mods::hotkey_capturing()) {
        return true; // (the Mods window waits for a mod hotkey's key: the game sees none either)
    }
#endif
    return g_capture >= 0;
}

void block_keyboard(bool on)
{
    g_keys_blocked = on ? 1 : (g_keys_blocked ? 2 : 0);
}

bool bindings_of(const char* control, ControlBindings* out)
{
    *out = ControlBindings();
    for (int c = 0; c < C_COUNT; c++) {
        if (std::strcmp(kControls[c].key, control) != 0) {
            continue;
        }
        for (const Source& src : g_bind.src[c]) {
            switch (src.kind) {
            case Source::KEY: {
                const char* n = SDL_GetScancodeName(static_cast<SDL_Scancode>(src.index));
                if (n && *n) {
                    out->keys.push_back(n);
                }
                break;
            }
            case Source::MOUSE:
                out->mouse.push_back(mouse_name(src.index));
                break;
            case Source::WHEEL:
                out->wheel.push_back(src.sign > 0 ? "up" : "down");
                break;
            case Source::PAD_BUTTON:
                if (const char* n = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(src.index))) {
                    out->pad.push_back(n);
                }
                break;
            case Source::PAD_AXIS:
                if (const char* n = SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(src.index))) {
                    bool trigger = src.index == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || src.index == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
                    out->pad.push_back(std::string(n) + (trigger ? "" : src.sign < 0 ? "-" : "+"));
                }
                break;
            default:
                break;
            }
        }
        return true;
    }
    return false;
}

const char* last_key_device()
{
    return touch::visible() ? "pad" : sLastKeyDevice;
}

std::string last_device(bool ignore_motion)
{
    if (Cursor_Source()) {
        return "mouse";
    }
    if (touch::visible()) {
        return "pad"; // (the on-screen one)
    }
    return ignore_motion ? sLastAction : g_last_device;
}

std::string pad_type()
{
    if (touch::visible()) {
        return "playstation";
    }
    SDL_Gamepad* p = chosen_pad();
    if (!p) {
        return "";
    }
    switch (SDL_GetGamepadType(p)) {
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE:
        return "xbox";
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
        return "playstation";
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
        return "nintendo";
    default:
        return "other";
    }
}

std::string key_use(int scancode)
{
    for (int c = 0; c < C_COUNT; c++) {
        for (const Source& s : g_bind.src[c]) {
            if (s.kind == Source::KEY && s.index == scancode) {
                return kControls[c].label;
            }
        }
    }
    return "";
}

bool Target_Messages()
{
    return g_bind.target_messages;
}

bool Prefer_Aura_Keyboard()
{
    return g_bind.aura_keyboard;
}

void Wait_For_Release()
{
    sWaitForRelease = true;
}

SDL_Gamepad* Navigation_Pad()
{
    return capturing() || sWaitForRelease ? nullptr : chosen_pad();
}

void Navigation_Sticks(bool enabled)
{
    static_assert(C_COUNT - C_LX_NEG == ImGuiKey_GamepadRStickDown - ImGuiKey_GamepadLStickLeft + 1);
    enabled = enabled && !sWaitForRelease && !capturing();
    const float deadzone = g_bind.inner_deadzone / 100.0f;
    for (int index = 0; index < C_COUNT - C_LX_NEG; ++index) {
        const float strength = enabled ? std::max(0.0f, (g_level[C_LX_NEG + index] - deadzone) / (1.0f - deadzone)) : 0.0f;
        ImGui::GetIO().AddKeyAnalogEvent(static_cast<ImGuiKey>(ImGuiKey_GamepadLStickLeft + index), strength > 0.1f, strength);
    }
}

static bool Pad_Held(SDL_Gamepad* pad)
{
    for (int button_index = 0; button_index < SDL_GAMEPAD_BUTTON_COUNT; ++button_index) {
        if (SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(button_index))) {
            return true;
        }
    }
    for (int axis_index = 0; axis_index < SDL_GAMEPAD_AXIS_COUNT; ++axis_index) {
        if (std::abs(SDL_GetGamepadAxis(pad, static_cast<SDL_GamepadAxis>(axis_index))) > 8000) {
            return true;
        }
    }
    return false;
}

static void Update_Menu_Chord(SDL_Gamepad* pad)
{
    if (!pad) {
        if (overlay::Controller_Menu()) {
            overlay::Toggle_Controller_Menu();
        }
        sWaitForRelease = false;
        return;
    }
    if (SoftwareKeyboard::Active() || !SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_STICK) || !SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) {
        return;
    }
    if (!capturing()) {
        Reset_Cursor();
        overlay::Toggle_Controller_Menu();
        return;
    }
    g_capture = -1;
#ifdef IMOQ_UI_MODS
    if (ui_mods::hotkey_capturing()) {
        ui_mods::hotkey_key(SDL_SCANCODE_ESCAPE, 0, false, false);
    }
#endif
    sWaitForRelease = true;
}

static void Update_Cursor(SDL_Gamepad* pad)
{
    if (!pad || !ImGui::GetCurrentContext() || capturing() || sWaitForRelease || SoftwareKeyboard::Active()) {
        sCursor.toggle = false;
        return;
    }
    const auto held = [pad](SDL_GamepadButton button) { return SDL_GetGamepadButton(pad, button); };
    const bool left = held(SDL_GAMEPAD_BUTTON_LEFT_STICK);
    if (left && !sCursor.toggle) {
        bool available = g_bind.pad_cursor;
#ifdef IMOQ_UI_MODS
        available |= ui_mods::active();
        if (const auto state = ps2::ui_state_latest(); state && state->valid) {
            // The game's assignments use byte-swapped pad bits.
            for (const auto assignment : state->pad_assign) {
                if (assignment & (ps2::PAD_L3 << 8)) {
                    available = false;
                    break;
                }
            }
        }
#endif
        sCursor.toggle = available && !Is_Bound(button(SDL_GAMEPAD_BUTTON_LEFT_STICK), C_L3);
    }
#ifdef IMOQ_UI_MODS
    if (sCursor.toggle && held(SDL_GAMEPAD_BUTTON_NORTH) && ui_mods::active() && !ui_mods::menu_takes_pad() && !overlay::Controller_Menu()) {
        Reset_Cursor();
        ui_mods::toggle_layout();
        Wait_For_Release();
        return;
    }
#endif
    if (!left && sCursor.toggle) {
        sCursor.toggle = false;
        Set_Stick_Cursor(g_bind.pad_cursor && !sCursor.cancel_toggle && !Cursor_Active());
        sCursor.touch = false;
    }
    if (!Cursor_Active()) {
        return;
    }
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 size = io.DisplaySize;
    if (sCursor.position.x < 0) {
        sCursor.position = { size.x * 0.5f, size.y * 0.5f };
    }
    if (sCursor.stick) {
        const auto speed = [pad](SDL_GamepadAxis axis) {
            const float value = SDL_GetGamepadAxis(pad, axis) / 32768.0f;
            const float amount = std::max(0.0f, (std::abs(value) - 0.16f) / 0.84f);
            return std::copysign(amount * amount, value);
        };
        const float step = std::min(0.05f, io.DeltaTime) * size.y;
        sCursor.position.x += speed(SDL_GAMEPAD_AXIS_RIGHTX) * step * 1.6f;
        sCursor.position.y += speed(SDL_GAMEPAD_AXIS_RIGHTY) * step * 1.6f;
        sCursor.scroll += (held(SDL_GAMEPAD_BUTTON_DPAD_UP) - held(SDL_GAMEPAD_BUTTON_DPAD_DOWN)) * step / 55;
    }
    sCursor.position.x = std::clamp(sCursor.position.x, 0.0f, std::max(0.0f, size.x - 1));
    sCursor.position.y = std::clamp(sCursor.position.y, 0.0f, std::max(0.0f, size.y - 1));
}

// After SDL's mouse poll, in the same coordinates as a physical mouse.
void Cursor_Frame()
{
    ImGuiIO& io = ImGui::GetIO();
    const bool visible = Cursor_Source() != nullptr;
    SDL_Gamepad* pad = visible ? Navigation_Pad() : nullptr;
    if (pad) {
        io.AddMousePosEvent(sCursor.position.x, sCursor.position.y);
    }
    else if (io.MouseDrawCursor && std::strcmp(g_last_device, "mouse") != 0) {
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    }
    io.MouseDrawCursor = visible;
    const bool left = pad && ((sCursor.tap && !sCursor.secondary) || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_TOUCHPAD) ||
        SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
    const bool right = pad && ((sCursor.tap && sCursor.secondary) || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
    const float wheel = std::trunc(sCursor.scroll);
    sCursor.tap = false;
    sCursor.scroll -= wheel;
    if (left != sCursor.left) {
        io.AddMouseButtonEvent(0, left);
        if (!left) {
            ps2::pointer::release();
        }
    }
    if (right != sCursor.right) {
        io.AddMouseButtonEvent(1, right);
    }
    if (pad && wheel) {
        io.AddMouseWheelEvent(0, wheel);
    }
    float x, y;
    if (pad && mouse_for_game() && !overlay::window_at(sCursor.position.x, sCursor.position.y) && host::picture_point(sCursor.position.x, sCursor.position.y, &x, &y)) {
        ps2::pointer::move(x, y);
        if (left && !sCursor.left) {
            ps2::pointer::click(x, y);
        }
        if (right && !sCursor.right) {
            ps2::pointer::back();
        }
        if (wheel) {
            ps2::pointer::wheel(-static_cast<int>(wheel));
        }
    }
    sCursor.left = left;
    sCursor.right = right;
}

uint16_t Target_Buttons()
{
    uint16_t targets = 0;
    if (g_bind.pad_targets) {
        targets |= ps2::PAD_LEFT | ps2::PAD_RIGHT | ps2::PAD_UP | ps2::PAD_DOWN;
    }
    if (g_bind.stick_look && g_bind.bumper_targets) {
        targets |= ps2::PAD_L1 | ps2::PAD_R1;
    }
    if (g_bind.pad_release) {
        targets |= ps2::PAD_CIRCLE | ps2::PAD_CROSS | ps2::PAD_SQUARE | ps2::PAD_TRIANGLE;
    }
    return targets;
}

static void Filter_Controller(ps2::PadState& pad, uint16_t physical, bool blocked)
{
    pad.free_camera = g_bind.stick_look;
    const uint16_t targets = Target_Buttons();
    bool gameplay = (targets || pad.free_camera) && !blocked && !aura::Active() && !overlay::screen_up();
#ifdef IMOQ_UI_MODS
    gameplay = gameplay && !ui_mods::menu_takes_pad() && !ui_mods::live_navigation() && !ui_mods::hotkey_capturing();
#endif
    static bool zoom;
    zoom = gameplay && pad.free_camera && (pad.buttons & ps2::PAD_R3) && (zoom || std::abs(pad.ry - 128) >= 16);
    pad.stick_zoom = zoom;
    pad.target_buttons = gameplay && !(physical & (ps2::PAD_L2 | ps2::PAD_R2)) ? targets : 0;
#ifdef IMOQ_UI_MODS
    ui_mods::Filter_Pad(pad, physical, blocked);
#endif
    pad.target_buttons &= physical & pad.buttons;
}

void update()
{
    SDL_Gamepad* controller = chosen_pad();
    bool layout = aura::Active() && settings::get().hud_edit_mode;
#ifdef IMOQ_UI_MODS
    layout |= ui_mods::editor_open();
#endif
    const bool editing = layout || (ImGui::GetCurrentContext() && !GImGui->OpenPopupStack.empty());
    static bool was_editing;
    if (sWaitForRelease || (was_editing && !editing)) {
        sWaitForRelease = controller && Pad_Held(controller);
    }
    was_editing = editing;
    if (layout) {
        Reset_Cursor();
    }
    else {
        if (!sWaitForRelease) {
            Update_Menu_Chord(controller);
        }
        Update_Cursor(controller);
    }
    const bool controller_menu = overlay::Controller_Menu();

    // Keep the key that ended name entry out of the game until release.
    const bool was_typing = g_text_mode;
    {
        bool want = ps2::text::wanted() && !controller_menu;
#ifdef IMOQ_UI_MODS
        want = want && !ui_mods::menu_takes_pad(); // (a mod draws the registration screen: the keys are its text boxes')
#endif
        if (want != g_text_mode) {
            SDL_Window* w = SDL_GetKeyboardFocus();
            if (w) {
                if (want) {
                    ps2::text::clear();
                    SDL_StartTextInput(w);
                }
                else {
                    SDL_StopTextInput(w);
                }
            }
            g_text_mode = want;
            ps2_log("[input] typing into the game's name entry: %s", want ? "on (the keyboard types; Return confirms)" : "off");
        }
#ifdef __ANDROID__
        if (ps2::text::take_moved() && want) {
            android_new_text();
        }
#endif
        SDL_Window* window = want ? SDL_GetKeyboardFocus() : nullptr;
        ps2::text::set_covered(want && (SoftwareKeyboard::Active() || (window && SDL_ScreenKeyboardShown(window))));
        ps2::text::set_pad(touch::visible() ? 2 : last_device() == "pad" ? 1 : 0);
    }
    const bool* keys = SDL_GetKeyboardState(nullptr);
    SDL_MouseButtonFlags mouse_buttons = SDL_GetMouseState(nullptr, nullptr);
    if (g_capture >= 0 && !(mouse_buttons & SDL_BUTTON_LMASK)) {
        g_capture_armed = true; // (the click that started it is over)
    }
    const bool typing = SoftwareKeyboard::Active() || (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
    if (typing || (was_typing && !g_text_mode)) {
        std::copy_n(keys, SDL_SCANCODE_COUNT, g_key_after_text);
    }
#ifdef IMOQ_UI_MODS
    const bool navigating = ui_mods::live_navigation();
    const bool keyboard = ui_mods::keyboard_navigation();
    if (navigating || keyboard) {
        for (auto key : { SDL_SCANCODE_ESCAPE, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_SPACE,
                          SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_DOWN, SDL_SCANCODE_UP }) {
            g_key_after_text[key] = keys[key];
        }
    }
    if (keyboard) {
        for (auto key : { SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_F,
                          SDL_SCANCODE_TAB, SDL_SCANCODE_PAGEUP, SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_HOME, SDL_SCANCODE_END }) {
            g_key_after_text[key] = keys[key];
        }
    }
#else
    constexpr bool navigating = false;
#endif
    // The mouse camera: the pointer captured while the game has the window, freed for the overlay.
    // Held mode goes by the right button's state each frame, not its events: around the switch out
    // of relative mode a press or release can go missing or come twice (it took two clicks to turn
    // again after a hold).
    {
        static bool right_was;
#ifdef _WIN32
        // Windows: the button as the system has it. Leaving relative mode can leave SDL's own state
        // with the right button down after it was let go, so the next press looked like no change
        // and only the click after it turned the camera.
        bool right = (SDL_GetGlobalMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK) != 0;
#else
        bool right = (mouse_buttons & SDL_BUTTON_RMASK) != 0;
#endif
        if (g_bind.mouse_camera && g_bind.mouse_hold) {
            if (right && !right_was && !capturing() && !(ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse)) {
                g_look_held = true;
                SDL_GetMouseState(&g_look_x, &g_look_y);
                SDL_GetGlobalMouseState(&g_look_gx, &g_look_gy);
            }
            if (!right) {
                g_look_held = false;
            }
        }
        else {
            g_look_held = false;
        }
        right_was = right;
        // The middle button resets the camera (the game's camera reset button, issue #10), unless the
        // player gave it to a control of their own.
        static bool middle_was;
        bool middle = (mouse_buttons & SDL_BUTTON_MMASK) != 0;
        if (middle && !middle_was && g_bind.mouse_camera && mouse_for_game() && !navigating && !capturing() && !Is_Bound(mouse(SDL_BUTTON_MIDDLE))) {
            ps2::mouse_reset_press();
        }
        middle_was = middle;
        SDL_Window* w = SDL_GetKeyboardFocus();
        bool engaged = g_bind.mouse_hold ? g_look_held : !overlay::wants_pointer() && !navigating;
        bool want = w && !aura::Active() && g_bind.mouse_camera && engaged && !capturing() && !Cursor_Active() && !typing;
        if (want != g_relative) {
            bool ok = w ? SDL_SetWindowRelativeMouseMode(w, want) : true;
            if (!want) {
                for (SDL_Window* other : { w, SDL_GetMouseFocus() }) {
                    if (other) {
                        SDL_SetWindowRelativeMouseMode(other, false);
                    }
                }
                if (w && g_bind.mouse_hold) {
                    SDL_WarpMouseInWindow(w, g_look_x, g_look_y); // (the pointer back where the hold began)
                }
            }
            g_relative = want && ok;
            static bool reported_failure = false;
            if (want && !ok && !reported_failure) {
                ps2_log("[input] mouse capture failed: %s", SDL_GetError());
                reported_failure = true;
            }
        }
        // X11 (XWayland too: this build has no Wayland backend) confines the pointer only once no
        // button is down: SDL holds the grab back while one is, so the hold's pointer went free and
        // out of the window, and the grab came at the release (issue #9: the tester's X trace). Put
        // the pointer back where the hold began instead. The camera turns by the raw motion, which
        // a warp doesn't make, and SDL leaves the pointer's own motion alone in relative mode.
        {
            static const bool x11 = [] {
                const char* d = SDL_GetCurrentVideoDriver();
                return d && std::strcmp(d, "x11") == 0;
            }();
            if (x11 && g_relative && g_bind.mouse_hold && g_look_held) {
                float gx, gy;
                SDL_GetGlobalMouseState(&gx, &gy);
                if (std::fabs(gx - g_look_gx) >= 1.0f || std::fabs(gy - g_look_gy) >= 1.0f) {
                    SDL_WarpMouseGlobal(g_look_gx, g_look_gy);
                }
            }
        }
    }
    if (g_keys_blocked == 2) {
        bool held = false;
        for (int c = 0; c < C_COUNT && !held; c++) {
            for (const Source& s : g_bind.src[c]) {
                held = held || (s.kind == Source::KEY && keys[s.index]);
            }
        }
        g_keys_blocked = held ? 2 : 0;
    }
    // Targeting (port/game/targeting.cpp), while skills and items work without a menu (a field, no
    // menu: port/ps2/actions.h): Tab locks the next enemy out (Shift: back), Esc lets the game pick
    // again, Ctrl+F1-F3 choose who heals go to (Kite, the members).
    int actions_on = 0;
    imoq_actions_entries(nullptr, 0, &actions_on);
    bool bar = actions_on && !aura::Active() && !editing && !controller_menu && !g_keys_blocked && !g_text_mode && !capturing() && !typing;
    static const SDL_Scancode target_keys[5] = { SDL_SCANCODE_TAB, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3 };
    static bool target_was[5];
    for (int i = 0; i < 5; i++) {
        bool down = bar && keys[target_keys[i]] && (i < 2 || keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);
        if (down && !target_was[i] && !(navigating && i < 2)) {
            bool shift = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
            imoq_target_request(i == 0 ? (shift ? IMOQ_TARGET_PREV : IMOQ_TARGET_NEXT) : i == 1 ? IMOQ_TARGET_CLEAR : IMOQ_TARGET_ALLY + i - 2);
        }
        target_was[i] = down;
    }
    // Auto-attack (port/game/auto_attack.cpp), with the Game page's Auto-attack row on: R toggles it
    // (unless the controls gave R to a pad button). Holding Action down needs nothing here.
    {
        static bool key_was;
        bool key_down = imoq_auto_attack_enabled() && bar && keys[SDL_SCANCODE_R] && !Is_Bound(key(SDL_SCANCODE_R)) &&
            !(SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI));
        if (key_down && !key_was) {
            imoq_auto_attack_request(IMOQ_AUTO_ATTACK_TOGGLE);
        }
        key_was = key_down;
    }
    SDL_Gamepad* p = controller;
    // Co-op: port 2 gets a gamepad other than port 1's; with only one, port 1 keeps the
    // keyboard and mouse and the gamepad goes to port 2.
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
        static bool logged = false;
        static SDL_JoystickID last_port2 = 0;
        const SDL_JoystickID port2 = p2 ? SDL_GetGamepadID(p2) : 0;
        if (!logged || port2 != last_port2) {
            logged = true;
            last_port2 = port2;
            const char* n2 = p2 ? SDL_GetGamepadName(p2) : nullptr;
            const char* n1 = p ? SDL_GetGamepadName(p) : nullptr;
            ps2_log("[input] co-op: port 1 = keyboard%s%s, port 2 = %s", p ? " + " : "", p ? (n1 ? n1 : "gamepad") : "",
                p2 ? (n2 ? n2 : "gamepad") : "nothing (connect a gamepad)");
        }
    }
    uint16_t physical = 0;
    auto levels = [&](SDL_Gamepad* pad, bool desk, float* level) {
        for (int c = 0; c < C_COUNT; c++) {
            float v = 0.0f;
            for (const Source& s : g_bind.src[c]) {
                const float strength = source_level(s, pad, desk, keys, mouse_buttons);
                if (desk && strength >= 0.5f && (s.kind == Source::PAD_BUTTON || s.kind == Source::PAD_AXIS)) {
                    physical |= kControls[c].bit;
                }
                v = std::max(v, strength);
            }
            level[c] = v;
        }
    };
    // Physical chat typing leaves the controller free until Start summons the keyboard.
    SDL_Window* window = typing ? SDL_GetKeyboardFocus() : nullptr;
    const bool summon = typing && controller && SDL_GetGamepadButton(controller, SDL_GAMEPAD_BUTTON_START);
    const bool pad_typing = SoftwareKeyboard::Active() || summon || (typing && !g_keys_blocked) || (window && SDL_ScreenKeyboardShown(window));
    auto pad_state = [&](const float* level, SDL_Gamepad* device, float push) {
        ps2::PadState pad;
        pad.connected = true;
        const bool reserved = (level == g_level && editing) || (device && device == controller && (controller_menu || sWaitForRelease || pad_typing));
        if (!reserved && !capturing()) {
            for (int c = 0; c < kButtonControls; c++) {
                if (level[c] >= 0.5f) {
                    pad.buttons |= kControls[c].bit;
                }
            }
            Stick_Bytes(level[C_LX_POS] - level[C_LX_NEG], level[C_LY_POS] - level[C_LY_NEG], pad.lx, pad.ly, push);
            Stick_Bytes(level[C_RX_POS] - level[C_RX_NEG], level[C_RY_POS] - level[C_RY_NEG], pad.rx, pad.ry);
        }
        return pad;
    };
    levels(p, true, g_level);
    if (Cursor_Active()) {
        // Keep the left stick free for movement.
        std::fill(g_level, g_level + C_LX_NEG, 0.0f);
        std::fill(g_level + C_RX_NEG, g_level + C_COUNT, 0.0f);
        physical = 0;
    }
    if (sCursor.toggle) {
        g_level[C_L3] = 0;
        physical &= ~ps2::PAD_L3;
    }
    touch::update();
    if (touch::visible()) {
        const uint16_t held = touch::buttons();
        physical |= held;
        for (int c = 0; c < kButtonControls; c++) {
            if (held & kControls[c].bit) {
                g_level[c] = 1.0f;
            }
        }
        float x, y;
        touch::stick(&x, &y);
        g_level[C_LX_NEG] = std::max(g_level[C_LX_NEG], -x);
        g_level[C_LX_POS] = std::max(g_level[C_LX_POS], x);
        g_level[C_LY_NEG] = std::max(g_level[C_LY_NEG], -y);
        g_level[C_LY_POS] = std::max(g_level[C_LY_POS], y);
    }
    const bool walking = !g_keys_blocked && keys && g_bind.walk_key && keys[g_bind.walk_key];
    ps2::PadState pad1 = pad_state(g_level, p, walking ? g_bind.walk : 1.0f);
    static const bool scripted = std::getenv("IMOQ_INPUT") != nullptr; // (its presses go through host::test_pad instead)
    static SDL_JoystickID previous_pad;
    const SDL_JoystickID current_pad = p ? SDL_GetGamepadID(p) : 0;
    const bool changed_pad = previous_pad && previous_pad != current_pad;
    previous_pad = current_pad;
    const bool blocked = changed_pad || editing || controller_menu || sWaitForRelease || capturing() || typing || g_text_mode || Cursor_Active();
    if (!scripted) {
        // The loot window before the UI mods: a mod may have a button of its (R3) for itself.
        const uint16_t left = overlay::online_ui::loot_pad(pad1.buttons);
        physical &= ~(pad1.buttons & ~left);
        pad1.buttons = left;
        Filter_Controller(pad1, physical, blocked);
    }
    ps2::pad_set_state(0, pad1);
    if (ps2::coop()) {
        ps2::PadState pad2;
        if (p2) {
            float level[C_COUNT];
            levels(p2, false, level);
            pad2 = pad_state(level, p2, 1.0f);
        }
        ps2::pad_set_state(1, pad2);
    }
    for (int& h : g_wheel_hold) {
        h = std::max(0, h - 1);
    }
}

static void Target_Options(aura::Page* page)
{
    auto toggle = [page](const char* label, bool& value, const char* hint, const char* blocked = nullptr) {
        if (page) {
            page->Toggle(label, value, blocked, hint);
            return;
        }
        ImGui::BeginDisabled(blocked != nullptr);
        if (ImGui::Checkbox(PC_LocGameToUi(label).c_str(), &value)) {
            save();
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", PC_LocGameToUi(blocked ? blocked : hint).c_str());
        }
    };
    toggle(TRG("options.pad_targets", "D-pad targeting"), g_bind.pad_targets,
        TRG("options.pad_targets_hint", "Left/right   Enemy    Up/down   Heal target"));
    toggle(TRG("options.pad_release", "Cancel releases target"), g_bind.pad_release,
        TRG("options.pad_release_hint", "Cancel clears the enemy lock and D-pad heal target."));
    toggle(TRG("options.stick_look", "Right stick free look"), g_bind.stick_look,
        TRG("options.stick_look_hint", "Hold R3 and tilt to zoom. R2 resets the camera."));
    toggle(TRG("options.bumper_targets", "Bumper targeting"), g_bind.bumper_targets,
        TRG("options.bumper_targets_hint", "L1 / R1 cycle enemies in fields and dungeons."),
        g_bind.stick_look ? nullptr : TRG("options.needs_stick_look", "Turn on Right stick free look first."));
    toggle(TRG("options.target_messages", "Targeting messages"), g_bind.target_messages,
        TRG("options.target_messages_hint", "Show who you target or heal on the screen."));
}

void draw_window(bool* open)
{
    ImGui::SetNextWindowSize(ImVec2(overlay::px(620), overlay::px(680)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(overlay::px(60), overlay::px(40)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Controller", open)) {
        ImGui::End();
        return;
    }
    // Gamepad choice
    SDL_Gamepad* cur = chosen_pad();
    const char* cur_name = cur ? SDL_GetGamepadName(cur) : "(none connected: keyboard and mouse only)";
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
    bool changed = false;
    changed |= ImGui::SliderInt("Inner deadzone", &g_bind.inner_deadzone, 0, g_bind.outer_deadzone - 1, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    bool done = ImGui::IsItemDeactivatedAfterEdit();
    changed |= ImGui::SliderInt("Outer deadzone", &g_bind.outer_deadzone, g_bind.inner_deadzone + 1, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    done |= ImGui::IsItemDeactivatedAfterEdit();
    ImGui::TextDisabled("Both sticks reach full input at the outer deadzone.");
    changed |= ImGui::SliderFloat("Walk speed", &g_bind.walk, 0.45f, kMaxWalk, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    done |= ImGui::IsItemDeactivatedAfterEdit();
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Hold %s to walk.", g_bind.walk_key ? SDL_GetScancodeName(g_bind.walk_key) : "the walk key (none set)");
    }
    Target_Options(nullptr);
    if (ImGui::Checkbox("Controller cursor", &g_bind.pad_cursor)) {
        Set_Stick_Cursor(false);
        save();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Click the left stick to toggle. Move with the right stick. Scroll with the directional pad.");
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Trackpad", &g_bind.trackpad)) {
        sCursor.touch = false;
        save();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Slide to move. Tap to click. Tap with two fingers to right-click.");
    }
    if (ImGui::Checkbox("Use Aura keyboard instead of system keyboard", &g_bind.aura_keyboard)) {
        save();
    }
    ImGui::TextDisabled("Select a text field with the controller. F4 switches keyboards while typing.");
    if (ImGui::Checkbox("Mouse turns the camera", &g_bind.mouse_camera)) {
        save();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Moving the mouse works the right stick (the camera). Ctrl+M turns it on or off.\nThe middle button resets the camera (the game's camera reset button), unless bound to a control.");
    }
    if (g_bind.mouse_camera) {
        ImGui::SameLine();
        if (ImGui::Checkbox("Invert Y", &g_bind.mouse_invert_y)) {
            save();
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Hold right button", &g_bind.mouse_hold)) {
            save();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("On: the mouse turns the camera only while the right button is held.\nOff: always, with the pointer captured while the overlay's windows and menu are closed.");
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Wheel zooms", &g_bind.wheel_zoom)) {
            save();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("The wheel moves the camera nearer (up) or farther (down).\nA wheel direction bound to a control presses that instead.");
        }
        changed |= ImGui::SliderFloat("Mouse sensitivity", &g_bind.mouse_sens, 0.1f, 5.0f, "%.2f");
        done |= ImGui::IsItemDeactivatedAfterEdit();
    }
    {
        static const char* const kTouch[] = { "On Android", "After any touch", "Never" };
        if (ImGui::Combo("On-screen controls", &g_bind.touch, kTouch, 3)) {
            save();
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("For touch screens. Using a gamepad hides them; a touch brings them back.");
        }
        if (g_bind.touch != touch::OFF) {
            changed |= ImGui::SliderFloat("On-screen size", &g_bind.touch_size, 0.6f, 1.6f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
            done |= ImGui::IsItemDeactivatedAfterEdit();
        }
    }
    if (changed) {
        g_dirty = true;
    }
    if (done) {
        save();
    }
    const bool controller_menu = overlay::Controller_Menu();
    if (g_capture >= 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Input for %s (Esc or L3 + R3 cancels)", kControls[g_capture].label);
    }
    else if (controller_menu) {
        const char* clear = face_label(cur, SDL_GAMEPAD_BUTTON_NORTH);
        ImGui::TextDisabled("Select a binding to change it, %s to clear, + to add.", clear ? clear : "top face button");
    }
    else {
        ImGui::TextDisabled("Click an input to change it, right-click it to remove it, + to add one (up to %d).", kMaxBindings);
    }
    if (ImGui::BeginTable("bindings", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Control", ImGuiTableColumnFlags_WidthFixed, 130.0f);
        ImGui::TableSetupColumn("Inputs", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 50.0f);
        ImGui::TableHeadersRow();
        for (int c = 0; c < C_COUNT; c++) {
            ImGui::PushID(c);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(kControls[c].label);
            ImGui::TableNextColumn();
            auto& v = g_bind.src[c];
            int remove = -1;
            for (int i = 0; i < static_cast<int>(v.size()); i++) {
                ImGui::PushID(i);
                bool waiting = g_capture == c && g_capture_slot == i;
                std::string label = waiting ? "..." : source_label(v[static_cast<size_t>(i)]);
                if (ImGui::Button(label.c_str())) {
                    g_capture = c;
                    g_capture_slot = i;
                    g_capture_armed = false;
                }
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right) || (controller_menu && ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp))) {
                    remove = i;
                }
                ImGui::SameLine();
                ImGui::PopID();
            }
            if (static_cast<int>(v.size()) < kMaxBindings) {
                bool waiting = g_capture == c && g_capture_slot < 0;
                if (ImGui::Button(waiting ? "...##add" : "+##add")) {
                    g_capture = c;
                    g_capture_slot = -1;
                    g_capture_armed = false;
                }
            }
            if (remove >= 0) {
                v.erase(v.begin() + remove);
                save();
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

namespace host::aura {

void Controls(Page& page)
{
    using namespace input;
    const int step = page.Direction < 0 ? -1 : 1;
    const auto slider = [&](const char* label, float& value, int increment, int low, int high, const char* hint, const char* blocked = nullptr) {
        const int percent = static_cast<int>(std::round(value * 100));
        if (page.Add({ label, std::to_string(percent) + "%", blocked ? PC_DT_DISABLED : PC_DT_CHOICE, blocked ? blocked : hint })) {
            value = std::clamp(percent + step * increment, low, high) * 0.01f;
        }
    };
    if (page.Id == PC_DT_PAGE_BINDINGS) {
        static int slots[C_COUNT] {};
        for (int control = 0; control < C_COUNT; ++control) {
            auto& sources = g_bind.src[control];
            const int count = static_cast<int>(sources.size());
            const int choices = std::min(count + 1, kMaxBindings);
            int& slot = slots[control];
            slot = std::min(slot, choices - 1);
            const bool waiting = control == g_capture;
            const char* hint = waiting ? TRG("options.bind_cancel", "Esc or L3 + R3   Cancel")
                                       : TRG("options.bind_hint", "Left / Right   Slot    OK   Set    Square   Clear");
            std::string value = waiting ? TRG("options.bind_wait", "Press a button...") :
                slot == count ? TRG("options.bind_add", "+ Add") : source_label(sources[slot]);
            if (!page.Add({ kControls[control].label, std::to_string(slot + 1) + "  " + value, PC_DT_BINDING, hint })) {
                continue;
            }
            if (page.Direction == 0) {
                g_capture = control;
                g_capture_slot = slot < count ? slot : -1;
                g_capture_armed = false;
            }
            else if (page.Direction == 2) {
                if (slot < count) {
                    sources.erase(sources.begin() + slot);
                    save();
                }
            }
            else {
                slot = (slot + step + choices) % choices;
            }
        }
        page.Busy = capturing();
        return;
    }
    if (page.Id == PC_DT_PAGE_CONTROLS) {
        page.Link(PC_DT_PAGE_BINDINGS);
        page.Link(PC_DT_PAGE_POINTER);
        auto* pad = chosen_pad();
        const char* name = pad ? SDL_GetGamepadName(pad) : nullptr;
        if (page.Add({ TRG("options.gamepad", "Gamepad"), name ? name : TRG("options.none", "None"), g_pads.size() > 1 ? PC_DT_CHOICE : PC_DT_INFO,
                TRG("options.gamepad_hint", "Choose the main controller.") })) {
            const auto index = std::find(g_pads.begin(), g_pads.end(), pad) - g_pads.begin();
            g_chosen = SDL_GetGamepadID(g_pads[(index + g_pads.size() + step) % g_pads.size()]);
        }
        int& inner = g_bind.inner_deadzone;
        int& outer = g_bind.outer_deadzone;
        if (page.Add({ TRG("options.deadzone_in", "Inner deadzone"), std::to_string(inner) + "%", PC_DT_CHOICE,
                TRG("options.inner_hint", "Ignore small stick movements.") })) {
            inner = std::clamp(inner + step, 0, outer - 1);
        }
        if (page.Add({ TRG("options.deadzone_out", "Outer deadzone"), std::to_string(outer) + "%", PC_DT_CHOICE,
                TRG("options.outer_hint", "Reach full input at this tilt.") })) {
            outer = std::clamp(outer + step, inner + 1, 100);
        }
        slider(TRG("options.walk_speed", "Walk speed"), g_bind.walk, 1, 45, static_cast<int>(kMaxWalk * 100),
            TRG("options.walk_hint", "Set speed while holding the walk key."));
        Target_Options(&page);
        if (page.Toggle(TRG("options.pad_cursor", "Controller cursor"), g_bind.pad_cursor, nullptr, TRG("options.cursor_hint", "L3   Toggle cursor    Right stick   Move"))) {
            Set_Stick_Cursor(false);
        }
        if (page.Toggle(TRG("options.trackpad", "Trackpad"), g_bind.trackpad, nullptr, TRG("options.trackpad_hint", "Slide to move the cursor. Tap to click."))) {
            sCursor.touch = false;
        }
        page.Toggle(TRG("options.aura_keyboard", "Aura keyboard"), g_bind.aura_keyboard, nullptr, TRG("options.keyboard_hint", "F4 switches keyboards while typing."));
        if (page.Add({ TRG("options.reset_controls", "Reset controls"), "", PC_DT_CONFIRM, TRG("options.reset_controls_hint", "Restore all default controls.") })) {
            g_bind = defaults();
            Reset_Cursor();
        }
    }
    else {
        page.Toggle(TRG("options.mouse_camera", "Mouse camera"), g_bind.mouse_camera, nullptr, TRG("options.camera_hint", "Ctrl + M   Toggle mouse camera"));
        const char* blocked = g_bind.mouse_camera ? nullptr : TRG("options.needs_camera", "Turn on Mouse camera to change this.");
        page.Toggle(TRG("options.invert_y", "Invert Y"), g_bind.mouse_invert_y, blocked, TRG("options.invert_hint", "Reverse vertical camera movement."));
        page.Toggle(TRG("options.hold_right", "Hold right button"), g_bind.mouse_hold, blocked, TRG("options.hold_hint", "Hold right-click to look around."));
        page.Toggle(TRG("options.wheel_zoom", "Wheel zoom"), g_bind.wheel_zoom, blocked, TRG("options.zoom_hint", "Scroll up to zoom in and down to zoom out."));
        slider(TRG("options.sensitivity", "Mouse sensitivity"), g_bind.mouse_sens, 5, 10, 500,
            TRG("options.sensitivity_hint", "Set how fast the camera turns."), blocked);
        const char* touch_modes[] = { TRG("options.android", "On Android"), TRG("options.after_touch", "After any touch"), TRG("options.never", "Never") };
        if (page.Add({ TRG("options.touch_controls", "On-screen controls"), touch_modes[g_bind.touch], PC_DT_CHOICE,
                TRG("options.touch_hint", "Choose when touch buttons appear.") })) {
            g_bind.touch = (g_bind.touch + step + 3) % 3;
        }
        slider(TRG("options.touch_size", "On-screen size"), g_bind.touch_size, 5, 60, 160, TRG("options.touch_size_hint", "Resize the touch buttons."),
            g_bind.touch == touch::OFF ? TRG("options.needs_touch", "Enable on-screen controls to change this.") : nullptr);
    }
    if (page.Applied) {
        save();
    }
}

} // namespace host::aura
