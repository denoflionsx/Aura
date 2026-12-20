// Controller input: see input.h.
#include "host/input.h"
#ifdef IMOQ_UI_MODS
#include "host/ui_mods.h"
#include "ps2/ui_state_host.h"
#endif

#include "host/debug_overlay.h"
#include "host/host.h"
#include "host/touch.h"

#include "ps2/actions.h"
#include "ps2/auto_attack.h"
#include "ps2/ps2.h"
#include "ps2/pointer.h"
#include "ps2/text_input.h"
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
};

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
bool g_key_after_text[SDL_SCANCODE_COUNT]; // keys down as typing ended: not the pad's until let go
bool g_relative = false;   // the pointer is captured for the mouse camera
bool g_look_held = false;  // the right button is held down for the mouse camera
float g_look_x = 0, g_look_y = 0; // where the pointer was when it was, to put it back
// ... the same point on the desktop (X11: held there during the hold, issue #9)
float g_look_gx = 0, g_look_gy = 0;
uint32_t g_motion_events = 0;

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
    std::FILE* f = std::fopen(config_path().c_str(), "w");
    if (!f) {
        return;
    }
    std::fprintf(f,
        "# Aura controls (Game > Controller). Separate bindings with commas.\n"
        "# key:<key>, mouse:<button>, wheel:up|down, pad:button:<button>, pad:axis:<axis>+ or -.\n\n[options]\n"
        "inner_deadzone=%.2f\nouter_deadzone=%.2f\nmouse_camera=%d\nmouse_sensitivity=%.2f\nmouse_invert_y=%d\nmouse_hold_right=%d\nwheel_zoom=%d\n"
        "# Maximum left stick input while walking.\nwalk_key=%s\nwalk=%.2f\n"
        "# On-screen controls: 0 on Android, 1 after any touch, 2 never.\ntouch_controls=%d\ntouch_size=%.2f\n\n[bindings]\n",
        g_bind.inner_deadzone / 100.0, g_bind.outer_deadzone / 100.0,
        g_bind.mouse_camera ? 1 : 0, g_bind.mouse_sens, g_bind.mouse_invert_y ? 1 : 0, g_bind.mouse_hold ? 1 : 0,
        g_bind.wheel_zoom ? 1 : 0, g_bind.walk_key ? SDL_GetScancodeName(g_bind.walk_key) : "none", g_bind.walk,
        g_bind.touch, g_bind.touch_size);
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

// The game gets the mouse when the overlay doesn't want it (no window open, ImGui not over it).
bool mouse_for_game()
{
#ifdef IMOQ_UI_MODS
    if (ui_mods::menu_takes_pad()) {
        return false; // (a UI mod draws the open menu itself: the hidden one gets no clicks)
    }
#endif
    return !overlay::wants_pointer() && !(ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse);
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
        return desk && keys && keys[s.index] ? 1.0f : 0.0f;
    case Source::MOUSE:
        if (s.index == SDL_BUTTON_RIGHT && g_bind.mouse_camera && g_bind.mouse_hold) {
            return 0.0f; // (the right button is the mouse camera's)
        }
        return desk && mouse_for_game() && (mouse_buttons & SDL_BUTTON_MASK(s.index)) ? 1.0f : 0.0f;
    case Source::WHEEL:
        return desk && g_wheel_hold[s.sign > 0 ? 0 : 1] > 0 ? 1.0f : 0.0f;
    case Source::PAD_BUTTON:
        return p && SDL_GetGamepadButton(p, static_cast<SDL_GamepadButton>(s.index)) ? 1.0f : 0.0f;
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

// Whether a wheel direction is bound to a control: then it presses that rather than zooming.
bool wheel_bound(int dir)
{
    for (int c = 0; c < C_COUNT; c++) {
        for (const Source& s : g_bind.src[c]) {
            if (s.kind == Source::WHEEL && s.sign == dir) {
                return true;
            }
        }
    }
    return false;
}

bool mouse_bound(int button)
{
    for (int c = 0; c < C_COUNT; c++) {
        for (const Source& s : g_bind.src[c]) {
            if (s.kind == Source::MOUSE && s.index == button) {
                return true;
            }
        }
    }
    return false;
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

const char* g_last_device = ""; // (last_device: the kind of input used last)

void event(const SDL_Event& e)
{
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
        g_last_device = "keyboard";
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_WHEEL:
        g_last_device = "mouse";
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        g_last_device = "pad";
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (e.gaxis.value > 16000 || e.gaxis.value < -16000) {
            g_last_device = "pad";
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
        if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) {
            g_pads.push_back(p);
        }
        return;
    }
    case SDL_EVENT_GAMEPAD_REMOVED:
        for (auto pad = g_pads.begin(); pad != g_pads.end(); ++pad) {
            if (SDL_GetGamepadID(*pad) == e.gdevice.which) {
                if (*pad == chosen_pad()) {
                    sWaitForRelease = false;
                    g_capture = -1;
                }
                SDL_CloseGamepad(*pad);
                g_pads.erase(pad);
                break;
            }
        }
        return;
    case SDL_EVENT_TEXT_INPUT:
        if (g_text_mode && e.text.text) {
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
        if (e.button.button == SDL_BUTTON_LEFT && !g_relative && mouse_for_game() && !mouse_bound(SDL_BUTTON_LEFT)) { // (bound to a control: that control)
            float x, y;
            if (host::picture_point(e.button.x, e.button.y, &x, &y)) {
                ps2::pointer::click(x, y); // (the game's own screens: what's under it, pc_input.h)
            }
        }
        if (e.button.button == SDL_BUTTON_RIGHT && !g_relative && mouse_for_game() && !mouse_bound(SDL_BUTTON_RIGHT)) {
            float x, y;
            if (host::picture_point(e.button.x, e.button.y, &x, &y)) {
                ps2::pointer::back(); // (the game's own screens: Cancel)
            }
        }
        return; // (the right button's hold for the mouse camera: update(), from its state)
    case SDL_EVENT_WINDOW_FOCUS_LOST:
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
        if (!mouse_for_game()) {
            return;
        }
        if (!wheel_bound(dir)) {
            ps2::pointer::wheel(-dir); // (the game's own screens scroll with it: up is SDL's positive)
        }
        if (g_bind.mouse_camera && g_bind.wheel_zoom && !wheel_bound(dir)) {
            float notches = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
            ps2::mouse_add(0.0f, 0.0f, -notches * kZoomPerNotch); // up: nearer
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
            g_motion_events++;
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

std::string last_device()
{
    if (touch::visible()) {
        return "pad"; // (the on-screen one)
    }
    return g_last_device;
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

void Wait_For_Release()
{
    sWaitForRelease = true;
}

SDL_Gamepad* Navigation_Pad()
{
    return capturing() || sWaitForRelease ? nullptr : chosen_pad();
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
    if (sWaitForRelease) {
        sWaitForRelease = Pad_Held(pad);
        return;
    }
    if (!SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_STICK) || !SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) {
        return;
    }
    if (!capturing()) {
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

void update()
{
    SDL_Gamepad* controller = chosen_pad();
    Update_Menu_Chord(controller);
    const bool controller_menu = overlay::Controller_Menu();

    // The game's name entry asks for typed text while it's open (port/ps2/text_input.h).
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
            if (!want) {
                int n = 0;
                const bool* held = SDL_GetKeyboardState(&n);
                for (int k = 0; held && k < n && k < SDL_SCANCODE_COUNT; k++) {
                    g_key_after_text[k] = held[k];
                }
            }
            g_text_mode = want;
            ps2_log("[input] typing into the game's name entry: %s", want ? "on (the keyboard types; Return confirms)" : "off");
        }
    }
    const bool* keys = SDL_GetKeyboardState(nullptr);
    SDL_MouseButtonFlags mouse_buttons = SDL_GetMouseState(nullptr, nullptr);
    if (g_capture >= 0 && !(mouse_buttons & SDL_BUTTON_LMASK)) {
        g_capture_armed = true; // (the click that started it is over)
    }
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
        if (right != ((mouse_buttons & SDL_BUTTON_RMASK) != 0)) {
            static int said;
            if (said++ < 5) {
                ps2_log("[input] mouse camera: the right button is %s, though SDL has it %s", right ? "down" : "up", right ? "up" : "down");
            }
        }
#else
        bool right = (mouse_buttons & SDL_BUTTON_RMASK) != 0;
#endif
        if (g_bind.mouse_camera && g_bind.mouse_hold) {
            if (right && !right_was) {
                if (!capturing() && !(ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse)) {
                    g_look_held = true;
                    SDL_GetMouseState(&g_look_x, &g_look_y);
                    SDL_GetGlobalMouseState(&g_look_gx, &g_look_gy);
                }
                else {
                    ps2_log("[input] mouse camera: the right button went to %s", capturing() ? "the control being bound" : "the overlay (it has the pointer)");
                }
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
        if (middle && !middle_was && g_bind.mouse_camera && mouse_for_game() && !capturing()) {
            bool bound = false;
            for (int c = 0; c < C_COUNT && !bound; c++) {
                for (const Source& src : g_bind.src[c]) {
                    bound = bound || (src.kind == Source::MOUSE && src.index == SDL_BUTTON_MIDDLE);
                }
            }
            if (!bound) {
                ps2::mouse_reset_press();
            }
        }
        middle_was = middle;
        SDL_Window* w = SDL_GetKeyboardFocus();
        bool engaged = g_bind.mouse_hold ? g_look_held : !overlay::wants_pointer();
        bool want = w && g_bind.mouse_camera && engaged && !capturing();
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
            ps2_log("[input] mouse camera: pointer %s%s%s", g_relative ? "captured" : "free",
                want && !ok ? " (SDL refused: " : "", want && !ok ? SDL_GetError() : "");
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
        static uint32_t last_log = 0;
        uint32_t now = static_cast<uint32_t>(SDL_GetTicks());
        if (g_relative && g_motion_events && now - last_log > 1000) {
            last_log = now;
            ps2_log("[input] mouse camera: %u motion events in the last second", g_motion_events);
            g_motion_events = 0;
        }
    }
    // Targeting (port/game/targeting.cpp), while skills and items work without a menu (a field, no
    // menu: port/ps2/actions.h): Tab locks the next enemy out (Shift: back), Esc lets the game pick
    // again, Ctrl+F1-F3 choose who heals go to (Kite, the members).
    int actions_on = 0;
    imoq_actions_entries(nullptr, 0, &actions_on);
    bool bar = actions_on && !controller_menu && !g_text_mode && !capturing() && !(ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
    static const SDL_Scancode target_keys[5] = { SDL_SCANCODE_TAB, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3 };
    static bool target_was[5];
    for (int i = 0; i < 5; i++) {
        bool down = bar && keys[target_keys[i]] && (i < 2 || keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);
        if (down && !target_was[i]) {
            bool shift = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
            imoq_target_request(i == 0 ? (shift ? IMOQ_TARGET_PREV : IMOQ_TARGET_NEXT) : i == 1 ? IMOQ_TARGET_CLEAR : IMOQ_TARGET_ALLY + i - 2);
        }
        target_was[i] = down;
    }
    // Auto-attack (port/game/auto_attack.cpp), with the Game page's Auto-attack row on: R toggles it
    // (unless the controls gave R to a pad button), and so does L1 + R3 on the gamepad (R3 is a
    // button the game never reads).
    {
        static bool key_was, pad_was;
        bool enabled = imoq_auto_attack_enabled() != 0;
        bool r_bound = false;
        for (int c = 0; c < C_COUNT && !r_bound; c++) {
            for (const Source& s : g_bind.src[c]) {
                r_bound = r_bound || (s.kind == Source::KEY && s.index == SDL_SCANCODE_R);
            }
        }
        bool key_down = enabled && bar && !r_bound && keys[SDL_SCANCODE_R] && !(SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI));
        if (key_down && !key_was) {
            imoq_auto_attack_request(IMOQ_AUTO_ATTACK_TOGGLE);
        }
        key_was = key_down;
        bool pad_down = enabled && actions_on && !controller_menu && controller && SDL_GetGamepadButton(controller, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
            && SDL_GetGamepadButton(controller, SDL_GAMEPAD_BUTTON_RIGHT_STICK) && !SDL_GetGamepadButton(controller, SDL_GAMEPAD_BUTTON_LEFT_STICK);
        if (pad_down && !pad_was) {
            imoq_auto_attack_request(IMOQ_AUTO_ATTACK_TOGGLE);
        }
        pad_was = pad_down;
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
    auto levels = [&](SDL_Gamepad* pad, bool desk, float* level) {
        for (int c = 0; c < C_COUNT; c++) {
            float v = 0.0f;
            for (const Source& s : g_bind.src[c]) {
                v = std::max(v, source_level(s, pad, desk, keys, mouse_buttons));
            }
            level[c] = v;
        }
    };
    auto pad_state = [&](const float* level, SDL_Gamepad* device, float push) {
        ps2::PadState pad;
        pad.connected = true;
        const bool reserved = device && device == controller && (controller_menu || sWaitForRelease);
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
    touch::update();
    if (touch::visible()) {
        const uint16_t held = touch::buttons();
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
    const bool walking = keys && g_bind.walk_key && keys[g_bind.walk_key];
    ps2::PadState pad1 = pad_state(g_level, p, walking ? g_bind.walk : 1.0f);
#ifdef IMOQ_UI_MODS
    // A UI mod draws the game's open menu itself (menu.replace): the pad moves through its windows
    // (ImGui's gamepad navigation), not the hidden menu, but for Cancel, which closes the menu.
    // A replaced tutorial waiting for OK or Action (request 45) gets that button's press as well:
    // one pressed while it waits, kept until it's let go (so the game sees the release too). On a
    // step that waits for a row, OK does the step for the player (the row, then OK: request 45b).
    static uint16_t last1;
    static uint16_t passing;
    if (ui_mods::menu_takes_pad()) {
        uint16_t cancel = ui_mods::cancel_button();
        if (cancel && (pad1.buttons & cancel) && !(last1 & cancel)) {
            ps2::menu_close_request();
        }
        uint16_t pass = ui_mods::tutorial_button() & ~cancel;
        uint16_t choose = ui_mods::tutorial_choose_button() & ~cancel; // (a "choose" step: OK does it, request 45b)
        if (choose && (pad1.buttons & choose) && !(last1 & choose)) {
            ui_mods::tutorial_choose();
        }
        passing = (passing | (pad1.buttons & ~last1 & pass)) & pad1.buttons;
        last1 = pad1.buttons;
        pad1.buttons = passing;
        pad1.lx = pad1.ly = pad1.rx = pad1.ry = 0x80;
    }
    else {
        last1 = pad1.buttons;
        passing = 0;
    }
#endif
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
