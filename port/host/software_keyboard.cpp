// Keep the real InputText active so its edits, limits, validation and IME still apply. The game's own
// writing page (port/game/write_page.cpp) has no InputText: its keys go to the queue the page types
// from (ps2/text_input.h), and it shows the text itself, above the keyboard.
#include "host/software_keyboard.h"

#include "host/input.h"
#include "include/pc_input.h"
#include "ps2/text_input.h"
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

namespace host::SoftwareKeyboard {
namespace {

enum Page { Latin, UpperLatin, Symbols, MoreSymbols, Accents, UpperAccents, Kana, ShiftedKana, Hangul };

constexpr const char32_t* kRows[][5] = {
    { U"1234567890", U"qwertyuiop", U"asdfghjkl'", U"zxcvbnm,." },
    { U"!@#$%^&*()", U"QWERTYUIOP", U"ASDFGHJKL\"", U"ZXCVBNM?!" },
    { U"+-*/=<>|\\~", U"!@#$%^&*()", U"[]{}:;'\"_®", U"\x60.,?€£¥©°" },
    { U"¡¿…«»“”‘’•", U"~±×÷°≤≥≠≈π", U"€£¥¢₩©®™`¶", U"←↑↓→★☆♪♡♥" },
    { U"áéíóúàèìòù", U"äëïöüâêîôû", U"ãõñçßæøåœÿ", U"¡¿ýšžłðþğ" },
    { U"ÁÉÍÓÚÀÈÌÒÙ", U"ÄËÏÖÜÂÊÎÔÛ", U"ÃÕÑÇẞÆØÅŒŸ", U"¡¿ÝŠŽŁÐÞĞ" },
    { U"あいうえおかきくけこ", U"さしすせそたちつてと", U"なにぬねのはひふへほ", U"まみむめもやゆよー", U"らりるれろわをん。、" },
    { U"ぁぃぅぇぉがぎぐげご", U"ざじずぜぞだぢづでど", U"っゔ「」・ばびぶべぼ", U"ぱぴぷぺぽゃゅょー", U"１２３４５６７８９０" },
};
constexpr char32_t kInitials[] = U"ㄱㄲㄴㄷㄸㄹㅁㅂㅃㅅㅆㅇㅈㅉㅊㅋㅌㅍㅎ";
constexpr int kLetters[] = { 10, 10, 10, 9, 10 };
enum Control { SymbolPage, AccentPage, KanaPage, HangulPage, MoveLeft, Space, MoveRight, Cancel, Done };
constexpr Control kControls[] = { SymbolPage, AccentPage, KanaPage, HangulPage, MoveLeft, Space, Space, MoveRight, Cancel, Done, Done };
constexpr int kColumns = IM_ARRAYSIZE(kControls);

struct Keyboard {
    ImGuiID field = 0;
    bool visible = false;
    bool host = false;
    bool shift = false;
    Page page = Latin;
    bool katakana = false;
    int initial = -1;
    char32_t syllable = 0;
    int row = 1, column = 4;
    Uint32 buttons = 0;
    Uint64 repeat = 0;
    ImRect panel;
    ImVec2 click;
    bool clicked = false;
};

// The field being typed in. A slider or drag box is one only while it takes a typed number: ImGui keeps
// the last field's text, so once typed in, it would pass for one each time it is only being moved.
ImGuiInputTextState* Typed_Field()
{
    ImGuiInputTextState* field = ImGui::GetInputTextState(GImGui->ActiveId);
    if (field && (field->Flags & ImGuiInputTextFlags_TempInput) && GImGui->TempInputId != field->ID) {
        return nullptr;
    }
    return field;
}

Keyboard sKeyboard;
bool sToggle;
constexpr ImGuiID kGamePage = 0x50414745; // (Keyboard::field: the game's page)

bool On_Page()
{
    return sKeyboard.field == kGamePage;
}

bool Page_Waits()
{
    return ps2::text::wanted() && ps2::text::page();
}

bool Multiline()
{
    return On_Page() || (GImGui->InputTextState.Flags & ImGuiInputTextFlags_Multiline);
}

void Add_Letter(char32_t letter)
{
    if (On_Page()) {
        ps2::text::push(static_cast<int>(letter));
    }
    else {
        ImGui::GetIO().AddInputCharacter(letter);
    }
}

void Put_Away()
{
    if (sKeyboard.visible) {
        input::Wait_For_Release();
    }
    const Uint32 held = sKeyboard.buttons;
    const ImGuiID field = sKeyboard.field;
    sKeyboard = {};
    sKeyboard.field = field;
    sKeyboard.buttons = held;
}

int Controls_Row()
{
    return sKeyboard.page == Kana ? 5 : 4;
}

int Key_At(int row, int column)
{
    if (row == Controls_Row()) {
        return kControls[column];
    }
    if (row == 3 && column < 9 && sKeyboard.initial >= 0) {
        return std::min(column, sKeyboard.syllable ? 7 : 0);
    }
    return std::min(column, kLetters[row]);
}

void Key_Press(ImGuiKey key)
{
    if (On_Page()) {
        const int code = key == ImGuiKey_Backspace ? 8 : key == ImGuiKey_Delete ? PC_KEY_DELETE : key == ImGuiKey_LeftArrow ? PC_KEY_LEFT :
            key == ImGuiKey_RightArrow ? PC_KEY_RIGHT : 13;
        ps2::text::push(code);
        return;
    }
    ImGuiIO& input = ImGui::GetIO();
    input.AddKeyEvent(key, true);
    input.AddKeyEvent(key, false);
}

// Pick the initial, then a vowel, then the finished syllable (first choice has no final consonant).
char32_t Letter(int row, int index)
{
    const auto& board = sKeyboard;
    if (board.page == Hangul) {
        if (!row) {
            return kRows[Latin][0][index];
        }
        const int key = (row - 1) * 10 + index;
        if (board.syllable) {
            return key < 28 ? board.syllable + key : 0;
        }
        if (board.initial >= 0) {
            return key < 21 ? 0xAC00 + (board.initial * 21 + key) * 28 : 0;
        }
        return key < 19 ? kInitials[key] : U"?!,.-_@+()"[key - 19];
    }
    const char32_t letter = kRows[board.page + board.shift][row][index];
    return board.page == Kana && board.katakana && letter >= U'ぁ' && letter <= U'ゖ' ? letter + 0x60 : letter;
}

char32_t Pending_Syllable()
{
    return sKeyboard.syllable ? sKeyboard.syllable : kInitials[sKeyboard.initial];
}

void Commit_Syllable()
{
    auto& board = sKeyboard;
    if (board.initial >= 0) {
        Add_Letter(Pending_Syllable());
        board.initial = -1;
        board.syllable = 0;
    }
}

void Erase()
{
    if (sKeyboard.syllable) {
        sKeyboard.syllable = 0;
    }
    else if (sKeyboard.initial >= 0) {
        sKeyboard.initial = -1;
    }
    else {
        Key_Press(ImGuiKey_Backspace);
    }
}

void Submit()
{
    if (On_Page()) {
        ps2::text::push(PC_KEY_DONE);
        return;
    }
    const auto& field = GImGui->InputTextState;
    const bool control = (field.Flags & ImGuiInputTextFlags_Multiline) && !(field.Flags & ImGuiInputTextFlags_CtrlEnterForNewLine);
    if (control) {
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
    }
    Key_Press(ImGuiKey_Enter);
    if (control) {
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
    }
}

void Press_Control(Control key)
{
    if (key != Cancel) {
        Commit_Syllable();
    }
    switch (key) {
    case MoveLeft: Key_Press(ImGuiKey_LeftArrow); break;
    case Space: Add_Letter(' '); break;
    case MoveRight: Key_Press(ImGuiKey_RightArrow); break;
    case Cancel:
        if (On_Page()) {
            Put_Away(); // (the page stays, for its buttons)
        }
        else {
            Key_Press(ImGuiKey_Escape);
        }
        break;
    case Done: Submit(); break;
    default:
        constexpr Page pages[] = { Symbols, Accents, Kana, Hangul };
        sKeyboard.page = sKeyboard.page == pages[key] ? Latin : pages[key];
        sKeyboard.shift = false;
        sKeyboard.row = Controls_Row();
        break;
    }
}

void Activate(int row, int index)
{
    Keyboard& board = sKeyboard;
    if (row == Controls_Row()) {
        Press_Control(static_cast<Control>(index));
        return;
    }
    if (index == kLetters[row]) {
        switch (row) {
        case 0: Erase(); break;
        case 1: Key_Press(ImGuiKey_Delete); break;
        case 2:
            if (board.page == Hangul) {
                Commit_Syllable();
            }
            else {
                board.shift = !board.shift;
            }
            break;
        case 3:
            if (Multiline()) {
                Commit_Syllable();
                Key_Press(ImGuiKey_Enter);
            }
            else {
                sToggle = true;
            }
            break;
        case 4: board.katakana = !board.katakana; break;
        }
        return;
    }
    const char32_t letter = Letter(row, index);
    if (!letter) {
        return;
    }
    if (board.page == Hangul) {
        const int key = (row - 1) * 10 + index;
        if (!row) {
            Commit_Syllable();
        }
        else if (board.syllable) {
            board.syllable = 0;
            board.initial = -1;
        }
        else if (board.initial >= 0) {
            board.syllable = letter;
            board.row = 1;
            board.column = 0;
            return;
        }
        else if (key < 19) {
            board.initial = key;
            return;
        }
    }
    Add_Letter(letter);
    board.shift = false;
}

Uint32 Buttons(SDL_Gamepad* pad)
{
    Uint32 held = 0;
    if (pad) {
        for (int index = 0; index <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT; ++index) {
            if (SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(index))) {
                held |= 1u << index;
            }
        }
        const int x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
        const int y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        if (std::max(std::abs(x), std::abs(y)) > 16000) {
            const bool horizontal = std::abs(x) > std::abs(y);
            held |= 1u << (horizontal ? (x > 0 ? SDL_GAMEPAD_BUTTON_DPAD_RIGHT : SDL_GAMEPAD_BUTTON_DPAD_LEFT) :
                                        (y > 0 ? SDL_GAMEPAD_BUTTON_DPAD_DOWN : SDL_GAMEPAD_BUTTON_DPAD_UP));
        }
    }
    return held;
}

} // namespace

bool Active()
{
    return sKeyboard.visible;
}

const char* Modifier_Label()
{
    return sKeyboard.page == Hangul ? "Add" : "Shift";
}

bool Bounds(float& x, float& y, float& width, float& height)
{
    if (!Active() || sKeyboard.panel.GetWidth() <= 0) {
        return false;
    }
    x = sKeyboard.panel.Min.x;
    y = sKeyboard.panel.Min.y;
    width = sKeyboard.panel.GetWidth();
    height = sKeyboard.panel.GetHeight();
    return true;
}

bool Event(const SDL_Event& event)
{
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_F4 && !event.key.repeat && !(event.key.mod & SDL_KMOD_ALT) &&
        ((ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput) || Page_Waits())) {
        sToggle = true;
        return true;
    }
    if (!Active()) {
        return false;
    }
    ImVec2 point;
    bool pressed;
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        point = { event.button.x, event.button.y };
        pressed = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT;
    }
    else if (event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_MOTION || event.type == SDL_EVENT_FINGER_UP) {
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        point = { event.tfinger.x * size.x, event.tfinger.y * size.y };
        pressed = event.type == SDL_EVENT_FINGER_DOWN;
    }
    else {
        return false;
    }
    if (!sKeyboard.panel.Contains(point)) {
        return false;
    }
    if (pressed) {
        sKeyboard.clicked = true;
        sKeyboard.click = point;
    }
    return true;
}

void Update(SDL_Window* window, SDL_Gamepad* controller)
{
    Keyboard& board = sKeyboard;
    ImGuiInputTextState* field = Typed_Field();
    const bool toggle = sToggle;
    sToggle = false;
    const int asked = ps2::text::take_keyboard();
    const bool page = !field && Page_Waits();
    if (!page && (!field || (field->Flags & ImGuiInputTextFlags_ReadOnly))) {
        if (board.visible) {
            input::Wait_For_Release();
        }
        if (board.field) {
            SDL_ResetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD);
            board = {};
        }
        return;
    }
    const Uint32 held = Buttons(controller);
    const Uint32 pressed = held & ~board.buttons;
    const ImGuiID id = page ? kGamePage : field->ID;
    const ImGuiInputTextFlags flags = page ? ImGuiInputTextFlags_Multiline : field->Flags;
    const bool fresh = id != board.field;
    if (fresh) {
        board = {};
        board.field = id;
    }
    if (page && asked == 0) {
        Put_Away();
        if (SDL_ScreenKeyboardShown(window)) {
            SDL_StopTextInput(window);
        }
        return;
    }
    board.buttons = held;
    const bool summon = !board.visible && (pressed & (1u << SDL_GAMEPAD_BUTTON_START));
    const ImGuiIO& io = ImGui::GetIO();
    const bool automatic = (page ? asked == 1 && !board.visible && !SDL_ScreenKeyboardShown(window) : fresh) && (input::last_device() == "pad" || io.MouseDrawCursor || io.MouseSource == ImGuiMouseSource_TouchScreen || !SDL_HasKeyboard()
        || SDL_GetHintBoolean(SDL_HINT_ENABLE_STEAM_SCREEN_KEYBOARD, false) || SDL_ScreenKeyboardShown(window));
    if (toggle || summon || automatic) {
        const bool showing = SDL_ScreenKeyboardShown(window);
        const bool prefer_host = !input::Prefer_Aura_Keyboard();
        const bool use_host = automatic && !toggle ? prefer_host : board.visible || (prefer_host && !board.host && !showing);
        board.host = use_host && SDL_HasScreenKeyboardSupport();
        const bool hide = board.visible && !board.host;
        if (showing && !board.host) {
            SDL_StopTextInput(window);
        }
        SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, board.host ? "1" : "0");
        SDL_PropertiesID properties = SDL_CreateProperties();
        SDL_SetBooleanProperty(properties, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN, (flags & ImGuiInputTextFlags_Multiline) != 0);
        if (flags & ImGuiInputTextFlags_Password) {
            SDL_SetNumberProperty(properties, SDL_PROP_TEXTINPUT_TYPE_NUMBER, SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN);
        }
        const bool started = SDL_StartTextInputWithProperties(window, properties);
        SDL_DestroyProperties(properties);
        board.host &= started;
        board.visible = !board.host && !hide;
        board.repeat = SDL_GetTicks() + 380;
        return;
    }
    if (!board.visible) {
        return;
    }
    const Uint64 now = SDL_GetTicks();
    const bool repeat = held && now >= board.repeat;
    if (pressed || repeat) {
        board.repeat = now + (pressed ? 380 : 85);
    }
    const auto key = [&](SDL_GamepadButton button, bool repeats = false) {
        return ((repeats && repeat ? held : pressed) & (1u << button)) != 0;
    };
    const int dx = key(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true) - key(SDL_GAMEPAD_BUTTON_DPAD_LEFT, true);
    const int dy = key(SDL_GAMEPAD_BUTTON_DPAD_DOWN, true) - key(SDL_GAMEPAD_BUTTON_DPAD_UP, true);
    const int rows = Controls_Row() + 1;
    board.row = (board.row + dy + rows) % rows;
    if (dx) {
        const int from = Key_At(board.row, board.column);
        do {
            board.column = (board.column + dx + kColumns) % kColumns;
        } while (Key_At(board.row, board.column) == from);
    }
    if (key(SDL_GAMEPAD_BUTTON_EAST)) {
        Press_Control(Cancel);
    }
    else if (key(SDL_GAMEPAD_BUTTON_START)) {
        Press_Control(Done);
    }
    else if (key(SDL_GAMEPAD_BUTTON_SOUTH)) {
        Activate(board.row, Key_At(board.row, board.column));
    }
    else if (key(SDL_GAMEPAD_BUTTON_NORTH, true)) {
        Press_Control(Space);
    }
    else if (key(SDL_GAMEPAD_BUTTON_WEST, true)) {
        Erase();
    }
    else if (key(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true)) {
        Press_Control(MoveLeft);
    }
    else if (key(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true)) {
        Press_Control(MoveRight);
    }
    else if (key(SDL_GAMEPAD_BUTTON_LEFT_STICK)) {
        Activate(2, kLetters[2]);
    }
}

void Draw()
{
    Keyboard& board = sKeyboard;
    ImGuiInputTextState* field = Typed_Field();
    // ImGui starts SDL text input at EndFrame. Defer the screen keyboard until we supply the field's properties.
    if (field && board.field != field->ID && !(field->Flags & ImGuiInputTextFlags_ReadOnly)) {
        SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0");
    }
    const bool page = !field && On_Page() && Page_Waits();
    if (!board.visible || (!page && (!field || board.field != field->ID))) {
        return;
    }
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const int controls_row = Controls_Row();
    const float preferred = std::max(ImGui::GetFontSize() * 4.2f, screen.y / 12.0f);
    const float unit = std::min({ screen.x / 12.0f, screen.y / (controls_row + 4.5f), preferred });
    const float height = unit * 0.73f;
    const float left = (screen.x - unit * kColumns) * 0.5f;
    const float top = screen.y - height * (controls_row + 1.45f);
    // (over the page, which shows the text itself, a line only for a syllable being put together)
    board.panel = { left - unit * 0.18f, top - height * (page && board.page != Hangul ? 0.18f : 1.26f), screen.x - left + unit * 0.18f, top + height * (controls_row + 1.18f) };
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    const float corner = unit * 0.11f;
    const auto outline = IM_COL32(113, 220, 242, 213);
    draw->AddRectFilled(board.panel.Min, board.panel.Max, IM_COL32(5, 24, 42, 247), corner);
    draw->AddRect(board.panel.Min, board.panel.Max, outline, corner);
    ImFont* font = ImGui::GetFont();
    const float size = unit * 0.38f;
    const float line = top - height * 0.87f;
    if (page) {
        if (board.initial >= 0) {
            char pending[5] = {};
            ImTextCharToUtf8(pending, Pending_Syllable());
            draw->AddText(font, size, { left + corner, line }, outline, pending);
        }
    }
    else if (!(field->Flags & ImGuiInputTextFlags_Password) && field->TextA.Data) {
        const char* cursor = field->TextA.Data + field->GetCursorPos();
        const char* text = cursor;
        const char* end = field->TextA.Data + field->TextLen;
        while (text > field->TextA.Data && text[-1] != '\n') {
            --text;
        }
        const float prefix = font->CalcTextSizeA(size, FLT_MAX, 0, text, cursor).x;
        const bool composing = board.initial >= 0;
        const float start = std::min(left + corner, screen.x - left - prefix - corner - (composing ? size : 0.0f));
        draw->PushClipRect({ left, line }, { screen.x - left, line + size * 1.2f });
        if (field->HasSelection()) {
            const auto edge = [&](int offset) {
                const char* stop = std::clamp<const char*>(field->TextA.Data + offset, text, end);
                return start + font->CalcTextSizeA(size, FLT_MAX, 0, text, stop).x;
            };
            const float first = edge(field->GetSelectionStart()), last = edge(field->GetSelectionEnd());
            draw->AddRectFilled({ std::min(first, last), line }, { std::max(first, last), line + size }, IM_COL32(20, 115, 145, 255));
        }
        if (composing) {
            char pending[5] = {};
            ImTextCharToUtf8(pending, Pending_Syllable());
            draw->AddText(font, size, { start, line }, IM_COL32_WHITE, text, cursor);
            draw->AddText(font, size, { start + prefix, line }, outline, pending);
            draw->AddLine({ start + prefix, line + size }, { start + prefix + size, line + size }, outline, 2);
            draw->AddText(font, size, { start + prefix + size, line }, IM_COL32_WHITE, cursor, end);
        }
        else {
            draw->AddText(font, size, { start, line }, IM_COL32_WHITE, text, end);
            draw->AddLine({ start + prefix, line }, { start + prefix, line + size }, outline, 2);
        }
        draw->PopClipRect();
    }
    const char* controls[] = {
        board.page == Symbols ? "ABC" : "#+=", board.page == Accents ? "ABC" : "é", board.page == Kana ? "ABC" : "あ", board.page == Hangul ? "ABC" : "한",
        "<", "Space", ">", "Esc", "Done"
    };
    const char* mode = Multiline() ? "Enter" : SDL_HasScreenKeyboardSupport() ? "System" : "Hide";
    const char* ends[] = { "<-", "Del", Modifier_Label(), mode, board.katakana ? "あ" : "ア" };
    int clicked = -1;
    for (int row = 0; row <= controls_row; ++row) {
        for (int column = 0; column < kColumns;) {
            const int first = column;
            const int index = Key_At(row, first);
            do {
                ++column;
            } while (column < kColumns && Key_At(row, column) == index);
            const float y = top + height * row;
            const ImRect rect(left + unit * first + 2, y + 2, left + unit * column - 2, y + height - 2);
            if (board.clicked && rect.Contains(board.click)) {
                board.row = row;
                board.column = first;
                clicked = index;
            }
            const bool selected = row == board.row && index == Key_At(row, board.column);
            const bool shift = row == 2 && index == kLetters[row] && board.shift;
            const bool action = row == controls_row || index == kLetters[row];
            const auto color = selected ? IM_COL32(11, 131, 165, 255) : shift ? IM_COL32(35, 119, 103, 255) : action ? IM_COL32(15, 76, 105, 255) : IM_COL32(26, 53, 73, 255);
            draw->AddRectFilled(rect.Min, rect.Max, color, corner);
            draw->AddRectFilled(rect.Min, { rect.Max.x, rect.GetCenter().y }, IM_COL32(158, 230, 255, selected ? 50 : 16), corner, ImDrawFlags_RoundCornersTop);
            draw->AddRect(rect.Min, rect.Max, selected ? IM_COL32_WHITE : IM_COL32(99, 196, 225, 107), corner, 0, selected ? 2.5f : 1.0f);
            char character[5] = {};
            if (!action) {
                ImTextCharToUtf8(character, Letter(row, index));
            }
            const char* label = row == controls_row ? controls[index] : action ? ends[row] : character;
            const float scale = action ? unit * 0.26f : size;
            const float width = font->CalcTextSizeA(scale, FLT_MAX, 0, label).x;
            draw->AddText(font, scale, { rect.GetCenter().x - width / 2, rect.GetCenter().y - scale / 2 }, IM_COL32_WHITE, label);
        }
    }
    if (clicked >= 0) {
        Activate(board.row, clicked);
    }
    board.clicked = false;
}

} // namespace host::SoftwareKeyboard
