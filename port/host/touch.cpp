// On-screen controls: see touch.h.
#include "host/touch.h"

#include "host/debug_overlay.h"
#include "host/host.h"
#include "host/input.h"
#include "host/overlay_online.h"
#ifdef IMOQ_UI_MODS
#include "host/ui_mods.h"
#endif

#include "ps2/actions.h"
#include "ps2/auto_attack.h"
#include "ps2/pointer.h"
#include "ps2/ps2.h"
#include "ps2/text_input.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace host::touch {

namespace {

SDL_Window* g_window;
int g_mode = AUTO;
float g_size = 1.0f;
#ifdef __ANDROID__
bool g_touching = true; // the last input was a finger's, not a gamepad's
#else
bool g_touching = false;
#endif

enum Kind { STICK, DPAD, BUTTON, LOOK, WINDOW };
struct Finger {
    SDL_FingerID id;
    Kind kind;
    float x0, y0, x, y; // where it landed and is, in the window's units
    float left_x, left_y; // the drag not given to the game yet
    bool moved;
    int button; // index in g_buttons
    enum { PRESSED, WAITING, SCROLLING } window = PRESSED; // on a window that scrolls: not pressed until it's clear which
    Uint64 at = 0; // when it landed (ms)
};
std::vector<Finger> g_fingers;

// Buttons outside the pad, after its 16 bits.
constexpr uint32_t kMenu = 1u << 16, kAutoAttack = 1u << 17, kChat = 1u << 18;
enum Shape { ROUND, PILL };
struct Button {
    uint32_t bit;
    Shape shape;
    const char* label;
    float x, y;
    int hold; // updates it stays down for, so the game (which reads the pad once a frame) sees a tap
    bool down;
};
Button g_buttons[] = {
    { ps2::PAD_CROSS, ROUND, nullptr }, { ps2::PAD_CIRCLE, ROUND, nullptr },
    { ps2::PAD_SQUARE, ROUND, nullptr }, { ps2::PAD_TRIANGLE, ROUND, nullptr },
    { ps2::PAD_L1, PILL, "L1" }, { ps2::PAD_L2, PILL, "L2" }, { ps2::PAD_R1, PILL, "R1" }, { ps2::PAD_R2, PILL, "R2" },
    { ps2::PAD_SELECT, PILL, "SELECT" }, { kMenu, PILL, nullptr }, { ps2::PAD_START, PILL, "START" },
    { kAutoAttack, ROUND, "AUTO" }, { kChat, PILL, "CHAT" },
};
constexpr int kHold = 4;
constexpr uint16_t kDirections[4] = { ps2::PAD_UP, ps2::PAD_RIGHT, ps2::PAD_DOWN, ps2::PAD_LEFT };

struct Layout {
    float w = 0, h = 0, dp = 1;        // the window, and one density-independent pixel (1/160 inch)
    float l = 0, t = 0, r = 0, b = 0;  // the part with no rounded corner or camera hole
    float u = 0;                       // a round button's diameter
    float stick_x = 0, stick_y = 0, pad_x = 0, pad_y = 0;
    bool list = false; // a game menu is open: the D-pad is in the stick's place, off the help line
} g_at;

uint32_t g_dpad;     // directions held
int g_dpad_hold[4];
float g_stick_x, g_stick_y;

void place()
{
    int w = 0, h = 0;
    SDL_GetWindowSize(g_window, &w, &h);
    SDL_Rect safe = { 0, 0, w, h };
    SDL_GetWindowSafeArea(g_window, &safe);
    Layout& a = g_at;
    a.w = static_cast<float>(w), a.h = static_cast<float>(h);
    a.dp = std::max(0.5f, SDL_GetWindowDisplayScale(g_window) / std::max(0.1f, SDL_GetWindowPixelDensity(g_window)));
    const float edge = 12.0f * a.dp;
    a.l = std::max(static_cast<float>(safe.x), edge), a.t = std::max(static_cast<float>(safe.y), edge * 0.5f);
    a.r = std::min(static_cast<float>(safe.x + safe.w), a.w - edge), a.b = std::min(static_cast<float>(safe.y + safe.h), a.h - edge);
    a.u = std::min(std::min(0.145f * a.h, 64.0f * a.dp) * g_size, (a.r - a.l) / 10.2f); // (a narrow window: both thumbs' groups still fit)
    const float u = a.u;
    a.stick_x = a.l + 1.5f * u, a.stick_y = a.b - 3.0f * u;
    a.list = ps2::pointer::list_open();
    a.pad_x = a.list ? a.stick_x : a.l + 4.2f * u, a.pad_y = a.list ? a.stick_y : a.b - 1.1f * u; // (right of the party's bars)
    const float fx = a.r - 1.5f * u, fy = a.b - 1.5f * u, middle = a.w * 0.5f;
    const float shoulders = std::max(a.t + (online::started() ? 0.315f : 0.22f) * a.h, // (under the chat's lines)
        a.stick_y - 2.5f * u); // (a tall window, such as a foldable's: within the thumb's reach)
    const float at[][2] = {
        { fx, fy + u }, { fx + u, fy }, { fx - u, fy }, { fx, fy - u },
        { a.l + 0.6f * u, shoulders }, { a.l + 1.9f * u, shoulders },
        { fx - 1.5f * u, fy - 1.15f * u }, { fx - 2.4f * u, fy - 0.35f * u }, // (round the face buttons, below the map)
        { middle - 1.3f * u, a.t + 0.25f * u }, { middle, a.t + 0.25f * u }, { middle + 1.3f * u, a.t + 0.25f * u },
        { fx - 2.1f * u, a.b - 0.5f * u }, { middle + 2.6f * u, a.t + 0.25f * u },
    };
    for (size_t i = 0; i < std::size(g_buttons); i++) {
        g_buttons[i].x = at[i][0], g_buttons[i].y = at[i][1];
    }
}

bool auto_attack_there()
{
    int on = 0;
    imoq_actions_entries(nullptr, 0, &on);
    return on && imoq_auto_attack_enabled();
}

bool shown(const Button& b)
{
    return b.bit == kAutoAttack ? auto_attack_there() : b.bit != kChat || online::started();
}

// The button at (x, y), a little outside it too; -1: none.
int button_at(float x, float y)
{
    int best = -1;
    float nearest = 1.0f;
    for (size_t i = 0; i < std::size(g_buttons); i++) {
        const Button& b = g_buttons[i];
        const float rx = g_at.u * 0.64f, ry = g_at.u * (b.shape == PILL ? 0.45f : 0.64f);
        const float d = std::hypot((x - b.x) / rx, (y - b.y) / ry);
        if (shown(b) && d < nearest) {
            nearest = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

void press(int i)
{
    Button& b = g_buttons[i];
    b.hold = kHold;
    if (b.bit == kMenu) {
        overlay::toggle_menu();
    }
    else if (b.bit == kAutoAttack) {
        imoq_auto_attack_request(IMOQ_AUTO_ATTACK_TOGGLE);
    }
    else if (b.bit == kChat) {
        overlay::online_ui::g_chat_open ? overlay::online_ui::close_chat() : overlay::online_ui::open_chat();
    }
}

void point_dpad(Finger& f)
{
    const float x = f.x - g_at.pad_x, y = f.y - g_at.pad_y;
    g_dpad = 0;
    if (std::hypot(x, y) < g_at.u * 0.2f) {
        return;
    }
    // Eight ways: a direction within 67.5 degrees of the finger's is down.
    const float far = std::hypot(x, y) * 0.3827f;
    const bool on[4] = { -y > far, x > far, y > far, -x > far };
    for (int i = 0; i < 4; i++) {
        if (on[i]) {
            g_dpad |= kDirections[i];
            g_dpad_hold[i] = kHold;
        }
    }
}

// A finger on an ImGui window is its mouse.
void mouse(const Finger& f, int down) // down: 1 pressed, 0 let go, -1 moved
{
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(f.x, f.y);
    if (down >= 0) {
        io.AddMouseButtonEvent(0, down == 1);
    }
    if (down == 0) {
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); // (nothing stays highlighted)
    }
}

// Presses where the finger landed.
void press_window(Finger& f)
{
    Finger first = f;
    first.x = f.x0, first.y = f.y0;
    mouse(first, 1);
    f.window = Finger::PRESSED;
}

bool game_has_pointer()
{
#ifdef IMOQ_UI_MODS
    if (ui_mods::menu_takes_pad()) {
        return false; // (a UI mod draws the open menu: the hidden one gets no taps)
    }
#endif
    return true;
}

void land(SDL_FingerID id, float x, float y)
{
    Finger f = { id, LOOK, x, y, x, y, 0, 0, false, -1 };
    if (overlay::window_at(x, y) || overlay::wants_pointer()) {
        f.kind = WINDOW;
        f.at = SDL_GetTicks();
        if (overlay::scroll_at(x, y, 0.0f)) {
            f.window = Finger::WAITING;
            mouse(f, -1);
        }
        else {
            mouse(f, 1);
        }
    }
    else if (visible()) {
        auto held = [](Kind k) { return std::any_of(g_fingers.begin(), g_fingers.end(), [&](const Finger& g) { return g.kind == k; }); };
        if (int b = button_at(x, y); b >= 0) {
            f.kind = BUTTON;
            f.button = b;
            press(b);
        }
        else if (!held(DPAD) && std::hypot(x - g_at.pad_x, y - g_at.pad_y) < g_at.u * 1.15f) {
            f.kind = DPAD;
            point_dpad(f);
        }
        else if (!held(STICK) && !g_at.list && x < g_at.w * 0.4f && y > g_at.h * 0.38f) {
            f.kind = STICK;
        }
    }
    float px, py;
    if (f.kind == LOOK && game_has_pointer() && host::picture_point(x, y, &px, &py)) {
        ps2::pointer::move(px, py); // (the row under it lights up)
    }
    g_fingers.push_back(f);
}

void move(Finger& f, float x, float y)
{
    const float dx = x - f.x, dy = y - f.y;
    f.x = x, f.y = y;
    if (!f.moved && std::hypot(x - f.x0, y - f.y0) > 10.0f * g_at.dp) {
        f.moved = true;
    }
    switch (f.kind) {
    case WINDOW:
        if (f.window == Finger::WAITING && f.moved) {
            // Up or down scrolls; across is a slider's.
            if (std::fabs(y - f.y0) > std::fabs(x - f.x0)) {
                f.window = Finger::SCROLLING;
            }
            else {
                press_window(f);
            }
        }
        if (f.window == Finger::SCROLLING) {
            overlay::scroll_at(f.x0, f.y0, dy);
        }
        else if (f.window == Finger::PRESSED) {
            mouse(f, -1);
        }
        break;
    case DPAD:
        point_dpad(f);
        break;
    case BUTTON:
        // Sliding on to another button presses it (not the menu's, by accident).
        if (int b = button_at(x, y); b >= 0 && b != f.button && g_buttons[b].bit < kMenu && g_buttons[f.button].bit < kMenu) {
            f.button = b;
            press(b);
        }
        break;
    case LOOK:
        if (!f.moved) {
            break;
        }
        if (const Finger* other = [&]() -> const Finger* {
                for (const Finger& g : g_fingers) {
                    if (&g != &f && g.kind == LOOK) return &g;
                }
                return nullptr;
            }()) {
            // Two fingers: apart is nearer, by the share of the screen's height.
            const float was = std::hypot(x - dx - other->x, y - dy - other->y), now = std::hypot(x - other->x, y - other->y);
            ps2::mouse_add(0.0f, 0.0f, (was - now) / g_at.h * 2400.0f);
        }
        else if (g_at.list) {
            // A list follows the finger, a row for each of about its height.
            f.left_y += dy;
            const float row = 28.0f * g_at.dp;
            while (std::fabs(f.left_y) >= row) {
                ps2::pointer::wheel(f.left_y > 0 ? -1 : 1);
                f.left_y -= f.left_y > 0 ? row : -row;
            }
        }
        else {
            const float turn = 26000.0f / g_at.h; // (a drag of the screen's height: about 140 degrees)
            ps2::mouse_add(-dx * turn, dy * turn * 0.6f, 0.0f);
        }
        break;
    case STICK:
        break;
    }
}

void lift(const Finger& f, bool cancelled)
{
    if (f.kind == WINDOW) {
        if (f.window == Finger::WAITING && !cancelled) {
            Finger tap = f;
            press_window(tap);
            mouse(tap, 0);
        }
        else if (f.window == Finger::PRESSED) {
            mouse(f, 0);
        }
        else {
            ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        }
        if (!cancelled && !f.moved && !overlay::window_at(f.x, f.y)) {
            overlay::close_menu(); // (a tap beside the menu bar)
        }
    }
    else if (f.kind == DPAD) {
        g_dpad = 0;
    }
    else if (!f.moved && !cancelled && (f.kind == LOOK || f.kind == STICK) && game_has_pointer()) {
        if (ps2::text::wanted() && SDL_HasScreenKeyboardSupport() && !SDL_ScreenKeyboardShown(g_window)) {
            SDL_StopTextInput(g_window); // (the keyboard was put away: a tap brings it back)
            SDL_StartTextInput(g_window);
        }
        float x, y;
        if (host::picture_point(f.x, f.y, &x, &y)) {
            ps2::pointer::click(x, y);
            ps2::pointer::release();
        }
    }
}

void lift_all()
{
    for (const Finger& f : g_fingers) {
        lift(f, true);
    }
    g_fingers.clear();
    g_dpad = 0;
}

#if IMOQ_TEST_SWITCHES
// IMOQ_TEST_TOUCH=at,x,y,frames[,x2,y2];...: fingers for testing, from update `at` for that many,
// moving to (x2, y2); places are shares of the window (0..1).
void test_fingers()
{
    struct Touch {
        int at, n;
        float x, y, x2, y2;
    };
    static const std::vector<Touch> touches = [] {
        std::vector<Touch> all;
        // at,x,y,frames[,x2,y2];...: scripted fingers (see test_fingers)
        for (const char* e = std::getenv("IMOQ_TEST_TOUCH"); e && *e;) {
            Touch t;
            const int got = std::sscanf(e, "%d,%f,%f,%d,%f,%f", &t.at, &t.x, &t.y, &t.n, &t.x2, &t.y2);
            if (got == 4) {
                t.x2 = t.x, t.y2 = t.y;
            }
            if ((got == 4 || got == 6) && t.n > 0) {
                all.push_back(t);
            }
            e = std::strchr(e, ';');
            e = e ? e + 1 : nullptr;
        }
        return all;
    }();
    static int frame;
    frame++;
    for (size_t i = 0; i < touches.size(); i++) {
        const Touch& t = touches[i];
        if (frame < t.at || frame > t.at + t.n) {
            continue;
        }
        const float along = static_cast<float>(frame - t.at) / static_cast<float>(t.n);
        SDL_Event e = {};
        e.type = frame == t.at ? SDL_EVENT_FINGER_DOWN : frame == t.at + t.n ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION;
        e.tfinger.touchID = 1;
        e.tfinger.fingerID = 1000 + i;
        e.tfinger.x = t.x + (t.x2 - t.x) * along;
        e.tfinger.y = t.y + (t.y2 - t.y) * along;
        e.tfinger.windowID = SDL_GetWindowID(g_window);
        SDL_PushEvent(&e);
    }
}
#endif

} // namespace

void init(SDL_Window* window)
{
    g_window = window;
}

void set(int mode, float size)
{
    g_mode = std::clamp(mode, static_cast<int>(AUTO), static_cast<int>(OFF));
    g_size = std::clamp(size, 0.6f, 1.6f);
}

bool visible()
{
#ifdef __ANDROID__
    constexpr bool kAuto = true;
#else
    constexpr bool kAuto = false;
#endif
    return g_window && (g_mode == ON || (g_mode == AUTO && kAuto)) && g_touching && !overlay::wants_pointer() && !overlay::screen_up();
}

bool in_use()
{
    return g_window && g_touching && g_mode != OFF;
}

float chat_width()
{
    place();
    return g_at.w * 0.5f - 2.0f * g_at.u;
}

bool event(const SDL_Event& e)
{
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (std::abs(e.gaxis.value) < 16000) {
            return false;
        }
        [[fallthrough]];
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        g_touching = false; // (a gamepad is used: out of its way)
        return false;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        lift_all();
        return false;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        break;
    default:
        return false;
    }
    if (!g_window) {
        return true;
    }
    place();
    const float x = e.tfinger.x * g_at.w, y = e.tfinger.y * g_at.h;
    auto f = std::find_if(g_fingers.begin(), g_fingers.end(), [&](const Finger& g) { return g.id == e.tfinger.fingerID; });
    if (e.type == SDL_EVENT_FINGER_DOWN) {
        if (f != g_fingers.end()) {
            g_fingers.erase(f);
        }
        land(e.tfinger.fingerID, x, y); // (while a gamepad had hidden the controls: only a tap)
        g_touching = true;
    }
    else if (f != g_fingers.end()) {
        if (e.type == SDL_EVENT_FINGER_MOTION) {
            move(*f, x, y);
        }
        else {
            const Finger gone = *f;
            g_fingers.erase(f);
            lift(gone, e.type == SDL_EVENT_FINGER_CANCELED);
        }
    }
    return true;
}

void update()
{
#if IMOQ_TEST_SWITCHES
    test_fingers();
#endif
    g_stick_x = g_stick_y = 0.0f;
    for (Button& b : g_buttons) {
        b.hold = std::max(0, b.hold - 1);
        b.down = b.hold > 0;
    }
    for (Finger& f : g_fingers) {
        if (f.kind == WINDOW && f.window == Finger::WAITING && !f.moved && SDL_GetTicks() - f.at > 300) {
            press_window(f); // (held still: to drag what's there)
        }
    }
    for (int& h : g_dpad_hold) {
        h = std::max(0, h - 1);
    }
    if (!visible()) {
        g_dpad = 0;
        return;
    }
    for (const Finger& f : g_fingers) {
        if (f.kind == BUTTON) {
            g_buttons[f.button].down = true;
        }
        else if (f.kind == STICK && f.moved) {
            const float reach = g_at.u * 0.7f;
            const float x = (f.x - f.x0) / reach, y = (f.y - f.y0) / reach, length = std::max(1.0f, std::hypot(x, y));
            g_stick_x = x / length, g_stick_y = y / length;
        }
    }
}

uint16_t buttons()
{
    uint32_t bits = g_dpad;
    for (const Button& b : g_buttons) {
        bits |= b.down ? b.bit : 0;
    }
    for (int i = 0; i < 4; i++) {
        bits |= g_dpad_hold[i] ? kDirections[i] : 0;
    }
    return static_cast<uint16_t>(bits);
}

void stick(float* x, float* y)
{
    *x = g_stick_x;
    *y = g_stick_y;
}

void draw()
{
    place();
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    const float u = g_at.u, line = std::max(1.5f, 1.6f * g_at.dp);
    auto fill = [](bool down) { return down ? IM_COL32(120, 190, 255, 130) : IM_COL32(10, 16, 28, 85); };
    auto edge = [](bool down) { return down ? IM_COL32(255, 255, 255, 220) : IM_COL32(255, 255, 255, 110); };
    auto text = [&](float x, float y, float size, const char* s, ImU32 colour) {
        const ImVec2 n = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, s);
        d->AddText(ImGui::GetFont(), size, ImVec2(x - n.x * 0.5f, y - n.y * 0.5f), colour, s);
    };

    // The stick: where it is held, else where a thumb would rest.
    const Finger* stick = nullptr;
    for (const Finger& f : g_fingers) {
        stick = f.kind == STICK ? &f : stick;
    }
    const ImVec2 base = stick ? ImVec2(stick->x0, stick->y0) : ImVec2(g_at.stick_x, g_at.stick_y);
    const ImVec2 knob(base.x + g_stick_x * u * 0.7f, base.y + g_stick_y * u * 0.7f);
    if (!g_at.list) {
        d->AddCircleFilled(base, u, fill(false));
        d->AddCircle(base, u, edge(false), 0, line);
        d->AddCircleFilled(knob, u * 0.42f, stick ? IM_COL32(120, 190, 255, 130) : IM_COL32(255, 255, 255, 50));
        d->AddCircle(knob, u * 0.42f, edge(stick != nullptr), 0, line);
    }

    // The D-pad: a disc with an arrow each way.
    const ImVec2 pad(g_at.pad_x, g_at.pad_y);
    d->AddCircleFilled(pad, u * 0.95f, fill(false));
    d->AddCircle(pad, u * 0.95f, edge(false), 0, line);
    const uint16_t held = buttons();
    for (int i = 0; i < 4; i++) {
        const float ax = i == 1 ? 1.0f : i == 3 ? -1.0f : 0.0f, ay = i == 0 ? -1.0f : i == 2 ? 1.0f : 0.0f;
        const ImVec2 c(pad.x + ax * u * 0.58f, pad.y + ay * u * 0.58f);
        const float s = u * 0.2f;
        const ImVec2 p[3] = { ImVec2(c.x + ax * s, c.y + ay * s), ImVec2(c.x - ax * s * 0.6f - ay * s, c.y - ay * s * 0.6f + ax * s),
            ImVec2(c.x - ax * s * 0.6f + ay * s, c.y - ay * s * 0.6f - ax * s) };
        d->AddTriangleFilled(p[0], p[1], p[2], held & kDirections[i] ? IM_COL32(120, 190, 255, 230) : IM_COL32(255, 255, 255, 120));
    }

    for (const Button& b : g_buttons) {
        if (!shown(b)) {
            continue;
        }
        const bool down = b.down || (b.bit == kAutoAttack && imoq_auto_attack_on());
        const ImVec2 c(b.x, b.y);
        if (b.shape == PILL) {
            const ImVec2 r(u * 0.56f, u * (b.bit == ps2::PAD_START || b.bit == ps2::PAD_SELECT || b.bit >= kMenu ? 0.22f : 0.3f));
            const ImVec2 p0(c.x - r.x, c.y - r.y), p1(c.x + r.x, c.y + r.y);
            d->AddRectFilled(p0, p1, fill(down), r.y);
            d->AddRect(p0, p1, edge(down), r.y, 0, line);
        }
        else {
            d->AddCircleFilled(c, u * 0.47f, fill(down));
            d->AddCircle(c, u * 0.47f, edge(down), 0, line);
        }
        const float s = u * 0.2f, thick = line * 1.7f;
        const int a = down ? 255 : 190;
        switch (b.bit) {
        case ps2::PAD_CROSS:
            d->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), IM_COL32(150, 180, 255, a), thick);
            d->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x + s, c.y - s), IM_COL32(150, 180, 255, a), thick);
            break;
        case ps2::PAD_CIRCLE:
            d->AddCircle(c, s * 1.15f, IM_COL32(255, 130, 130, a), 0, thick);
            break;
        case ps2::PAD_SQUARE:
            d->AddRect(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), IM_COL32(255, 160, 225, a), 0.0f, 0, thick);
            break;
        case ps2::PAD_TRIANGLE:
            d->AddTriangle(ImVec2(c.x, c.y - s * 1.15f), ImVec2(c.x + s * 1.2f, c.y + s * 0.9f), ImVec2(c.x - s * 1.2f, c.y + s * 0.9f), IM_COL32(130, 235, 195, a), thick);
            break;
        case kMenu:
            for (int i = -1; i <= 1; i++) {
                const float y = c.y + static_cast<float>(i) * u * 0.1f;
                d->AddLine(ImVec2(c.x - s, y), ImVec2(c.x + s, y), IM_COL32(255, 255, 255, a), line);
            }
            break;
        default:
            text(c.x, c.y, u * (b.shape == ROUND || b.bit == ps2::PAD_START || b.bit == ps2::PAD_SELECT || b.bit == kChat ? 0.21f : 0.3f), b.label, IM_COL32(255, 255, 255, a));
            break;
        }
    }
}

} // namespace host::touch
