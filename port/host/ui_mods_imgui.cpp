// UI mods' ImGui binding (milestone 2 of docs/ui-mods.md): the global `ui` table, bound closely to
// Dear ImGui so its documentation applies, with snake_case names.
//
// Colours are numbers 0xAARRGGBB (0xff40c060: opaque green), or tables { r, g, b [, a] } of 0-1.
// Sizes and positions are in the window's pixels; ui.scale() is the overlay's UI scale (fonts
// already follow it), for mods that size things by it.
//
// Every Begin/Push a call makes is tracked (ui_mods_internal.h: Scope); an End/Pop that doesn't
// match the newest is an error, and what the call left open is closed after it. Calls that return
// whether something opened (begin_table, tree_node, begin_tooltip) open a scope only when it did,
// as ImGui expects its End only then.
#include "host/ui_mods_internal.h"
#include "host/ui_mods.h"

#include "host/debug_overlay.h"
#include "host/input.h"
#ifndef __EMSCRIPTEN__
#include "host/software_keyboard.h"
#endif
#include "include/pc_unifont.h"
#include "ps2/cdvd.h"
#include "ps2/png.h"
#include "ps2/tex_replace.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/mod_bodies.h"
#include "net/looks.h"
#include "include/pc_vk_render.h"
#include "ps2/tex_dump.h"
#endif

#include <imgui.h>
#include <imgui_internal.h>

#include <SDL3/SDL.h>
#include <set>

#include <algorithm>
#include <list>
#include <memory>
#include <cctype>
#include <ctime>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace host::ui_mods {

// ---- scopes ----

namespace {

// ui.open_url (request 40): the sites the player has let open this run, the link waiting for their
// answer, and the self-test's record of what would have opened (or gone on the clipboard).
std::set<std::string> g_link_hosts;
struct LinkAsk {
    std::string mod, url, host;
} g_link_ask;
std::vector<std::string>* g_link_test = nullptr;

void open_link(const std::string& url)
{
    if (g_link_test) {
        g_link_test->push_back("open:" + url);
        return;
    }
    SDL_OpenURL(url.c_str());
}

const char* scope_name(Scope s)
{
    switch (s) {
    case Scope::Window: return "a window (begin_window)";
    case Scope::Child: return "a child (begin_child)";
    case Scope::Group: return "a group (begin_group)";
    case Scope::Table: return "a table (begin_table)";
    case Scope::Tree: return "a tree node (tree_node)";
    case Scope::Tooltip: return "a tooltip (begin_tooltip)";
    case Scope::StyleColor: return "a style colour (push_style_color)";
    case Scope::StyleVar: return "a style variable (push_style_var)";
    case Scope::Id: return "an id (push_id)";
    case Scope::ItemWidth: return "an item width (push_item_width)";
    case Scope::TextWrap: return "a text wrap (push_text_wrap)";
    case Scope::Menu: return "a menu (begin_menu)";
    case Scope::Context: return "a context menu (begin_context)";
    case Scope::MenuBar: return "a menu bar (begin_menu_bar)";
    case Scope::Font: return "a font (push_font)";
    case Scope::DragSource: return "a drag source (begin_drag_source)";
    case Scope::DropTarget: return "a drop target (begin_drop_target)";
    }
    return "?";
}

void close_one(Mod& mod, Scope s)
{
    switch (s) {
    case Scope::Window: ImGui::End(); break;
    case Scope::Child: ImGui::EndChild(); break;
    case Scope::Group:
        ImGui::EndGroup();
        ImGui::PopItemFlag();
        break;
    case Scope::Table: ImGui::EndTable(); break;
    case Scope::Tree: ImGui::TreePop(); break;
    case Scope::Tooltip: ImGui::EndTooltip(); break;
    case Scope::StyleColor: ImGui::PopStyleColor(); break;
    case Scope::StyleVar: ImGui::PopStyleVar(); break;
    case Scope::Id: ImGui::PopID(); break;
    case Scope::ItemWidth: ImGui::PopItemWidth(); break;
    case Scope::TextWrap: ImGui::PopTextWrapPos(); break;
    case Scope::Menu:
        if (mod.native_menu) {
            --mod.native_menu->Depth;
        }
        else {
            ImGui::EndMenu();
        }
        break;
    case Scope::MenuBar: ImGui::EndMenuBar(); break;
    case Scope::Context: ImGui::EndPopup(); break;
    case Scope::Font: ImGui::PopFont(); break;
    case Scope::DragSource: ImGui::EndDragDropSource(); break;
    case Scope::DropTarget: ImGui::EndDragDropTarget(); break;
    }
}

} // namespace

void scope_open(Mod& m, Scope s)
{
    m.scopes.push_back(s);
}

void scope_close(lua_State* L, Scope s, const char* what)
{
    Mod& m = mod_of(L);
    if (m.scopes.size() <= m.base) {
        luaL_error(L, "%s, but nothing is open%s", what, m.base ? " (the settings window is the runtime's)" : "");
    }
    if (m.scopes.back() != s) {
        luaL_error(L, "%s, but %s", what, m.scopes.empty() ? "nothing is open" : (std::string("the newest thing open is ") + scope_name(m.scopes.back())).c_str());
    }
    m.scopes.pop_back();
    close_one(m, s);
}

void unwind(Mod& m)
{
    while (m.scopes.size() > m.base) {
        close_one(m, m.scopes.back());
        m.scopes.pop_back();
    }
}

void need_window(lua_State* L)
{
    const Mod& m = mod_of(L);
    for (Scope s : m.scopes) {
        if (s == Scope::Window || s == Scope::Tooltip || s == Scope::Menu) { // (a menu's contents are a window of ImGui's)
            return;
        }
    }
    luaL_error(L, "draw inside ui.begin_window ... ui.end_window");
}

void need_menu(lua_State* L)
{
    const Mod& m = mod_of(L);
    for (Scope s : m.scopes) {
        if (s == Scope::Menu || s == Scope::MenuBar || s == Scope::Context) {
            return;
        }
    }
    luaL_error(L, "only inside a menu: on(\"menu_bar\"), ui.begin_menu or ui.begin_menu_bar");
}

void need_table(lua_State* L)
{
    const Mod& m = mod_of(L);
    for (Scope s : m.scopes) {
        if (s == Scope::Table) {
            return;
        }
    }
    luaL_error(L, "only inside ui.begin_table ... ui.end_table");
}

bool local_time(long long when, std::tm* out)
{
    std::time_t t = static_cast<std::time_t>(when);
#ifdef _WIN32
    return localtime_s(out, &t) == 0;
#else
    return localtime_r(&t, out) != nullptr;
#endif
}

namespace {

// ---- arguments ----

float num(lua_State* L, int i)
{
    return static_cast<float>(luaL_checknumber(L, i));
}

float optnum(lua_State* L, int i, float def)
{
    return static_cast<float>(luaL_optnumber(L, i, def));
}

std::string text_args(lua_State* L, int from)
{
    std::string out;
    int n = lua_gettop(L);
    for (int i = from; i <= n; i++) {
        size_t len = 0;
        const char* t = luaL_tolstring(L, i, &len);
        out += (i > from ? "\t" : "") + std::string(t, len);
        lua_pop(L, 1);
    }
    return out;
}

const char* label_arg(lua_State* L, int i)
{
    const char* s = luaL_checkstring(L, i);
    if (!*s) {
        luaL_error(L, "an empty label (give it one, or \"##name\" for none shown)");
    }
    return s;
}

// A colour argument: 0xAARRGGBB or { r, g, b [, a] } of 0-1.
ImU32 color_arg(lua_State* L, int i)
{
    if (lua_istable(L, i)) {
        float c[4] = { 1, 1, 1, 1 };
        for (int k = 0; k < 4; k++) {
            lua_rawgeti(L, i, k + 1);
            if (lua_isnumber(L, -1)) {
                c[k] = static_cast<float>(lua_tonumber(L, -1));
            }
            lua_pop(L, 1);
        }
        return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3]));
    }
    lua_Integer v = luaL_checkinteger(L, i);
    unsigned a = static_cast<unsigned>(v >> 24) & 0xff, r = static_cast<unsigned>(v >> 16) & 0xff, g = static_cast<unsigned>(v >> 8) & 0xff,
             b = static_cast<unsigned>(v) & 0xff;
    return IM_COL32(r, g, b, a);
}

ImU32 optcolor(lua_State* L, int i, ImU32 def)
{
    return lua_isnoneornil(L, i) ? def : color_arg(L, i);
}

// Optional texture coordinates at i..i+3 (u0, v0, u1, v1; 0-1): the whole image without them.
void uv_args(lua_State* L, int i, ImVec2* uv0, ImVec2* uv1)
{
    *uv0 = ImVec2(optnum(L, i, 0), optnum(L, i + 1, 0));
    *uv1 = ImVec2(optnum(L, i + 2, 1), optnum(L, i + 3, 1));
}

ImVec4 color4(ImU32 c)
{
    return ImGui::ColorConvertU32ToFloat4(c);
}

void push_color(lua_State* L, const float* c)
{
    unsigned r = static_cast<unsigned>(std::lround(std::clamp(c[0], 0.0f, 1.0f) * 255)), g = static_cast<unsigned>(std::lround(std::clamp(c[1], 0.0f, 1.0f) * 255)),
             b = static_cast<unsigned>(std::lround(std::clamp(c[2], 0.0f, 1.0f) * 255)), a = static_cast<unsigned>(std::lround(std::clamp(c[3], 0.0f, 1.0f) * 255));
    lua_pushinteger(L, static_cast<lua_Integer>(a) << 24 | r << 16 | g << 8 | b);
}

// "window_bg", "WindowBg", "windowbg": a name in ImGui's own order, spelt any of those ways.
std::string squash(const char* s)
{
    std::string out;
    for (; *s; s++) {
        if (*s != '_') {
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(*s)));
        }
    }
    return out;
}

// A name squashed into a small buffer, without allocating (false: too long to be one of ImGui's).
bool squash_to(const char* s, char (&out)[48], size_t* n)
{
    *n = 0;
    for (; *s; s++) {
        if (*s != '_') {
            if (*n + 1 >= sizeof out) {
                return false;
            }
            out[(*n)++] = static_cast<char>(std::tolower(static_cast<unsigned char>(*s)));
        }
    }
    out[*n] = 0;
    return true;
}

// Squashed name -> index, built once (mods push a whole theme per window every frame).
// The keys are std::string, so the table may move; lookups squash into a stack buffer.
struct SquashedTable {
    std::unordered_map<std::string, int> index;
    int find(const char* name) const
    {
        char buf[48];
        size_t n;
        if (!squash_to(name, buf, &n)) {
            return -1;
        }
        thread_local std::string key; // (reused: no allocation once grown)
        key.assign(buf, n);
        auto it = index.find(key);
        return it == index.end() ? -1 : it->second;
    }
};

int style_color_arg(lua_State* L, int i)
{
    static const SquashedTable colors = [] {
        SquashedTable t;
        for (int c = 0; c < ImGuiCol_COUNT; c++) {
            t.index.emplace(squash(ImGui::GetStyleColorName(c)), c);
        }
        return t;
    }();
    int c = colors.find(luaL_checkstring(L, i));
    if (c >= 0) {
        return c;
    }
    luaL_error(L, "no style colour \"%s\" (ImGui's names: text, window_bg, button, frame_bg, plot_histogram, ...)", lua_tostring(L, i));
    return 0;
}

struct VarName {
    const char* name;
    ImGuiStyleVar var;
    bool vec;
};
const VarName kVars[] = {
    { "alpha", ImGuiStyleVar_Alpha, false },
    { "disabled_alpha", ImGuiStyleVar_DisabledAlpha, false },
    { "window_padding", ImGuiStyleVar_WindowPadding, true },
    { "window_rounding", ImGuiStyleVar_WindowRounding, false },
    { "window_border_size", ImGuiStyleVar_WindowBorderSize, false },
    { "window_min_size", ImGuiStyleVar_WindowMinSize, true },
    { "window_title_align", ImGuiStyleVar_WindowTitleAlign, true },
    { "child_rounding", ImGuiStyleVar_ChildRounding, false },
    { "child_border_size", ImGuiStyleVar_ChildBorderSize, false },
    { "popup_rounding", ImGuiStyleVar_PopupRounding, false },
    { "popup_border_size", ImGuiStyleVar_PopupBorderSize, false },
    { "frame_padding", ImGuiStyleVar_FramePadding, true },
    { "frame_rounding", ImGuiStyleVar_FrameRounding, false },
    { "frame_border_size", ImGuiStyleVar_FrameBorderSize, false },
    { "item_spacing", ImGuiStyleVar_ItemSpacing, true },
    { "item_inner_spacing", ImGuiStyleVar_ItemInnerSpacing, true },
    { "indent_spacing", ImGuiStyleVar_IndentSpacing, false },
    { "cell_padding", ImGuiStyleVar_CellPadding, true },
    { "scrollbar_size", ImGuiStyleVar_ScrollbarSize, false },
    { "scrollbar_rounding", ImGuiStyleVar_ScrollbarRounding, false },
    { "grab_min_size", ImGuiStyleVar_GrabMinSize, false },
    { "grab_rounding", ImGuiStyleVar_GrabRounding, false },
    { "tab_rounding", ImGuiStyleVar_TabRounding, false },
    { "button_text_align", ImGuiStyleVar_ButtonTextAlign, true },
    { "selectable_text_align", ImGuiStyleVar_SelectableTextAlign, true },
};

ImGuiCond cond_arg(lua_State* L, int i)
{
    const char* c = luaL_optstring(L, i, "always");
    if (std::strcmp(c, "first") == 0) {
        return ImGuiCond_FirstUseEver;
    }
    if (std::strcmp(c, "once") == 0) {
        return ImGuiCond_Once;
    }
    if (std::strcmp(c, "appearing") == 0) {
        return ImGuiCond_Appearing;
    }
    if (std::strcmp(c, "always") == 0) {
        return ImGuiCond_Always;
    }
    luaL_error(L, "\"%s\": when is always, first, once or appearing", c);
    return ImGuiCond_Always;
}

bool opt_flag(lua_State* L, int t, const char* key)
{
    if (!lua_istable(L, t)) {
        return false;
    }
    lua_getfield(L, t, key);
    bool v = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return v;
}

int ret_bool(lua_State* L, bool v)
{
    lua_pushboolean(L, v);
    return 1;
}

// ---- windows ----

// Recheck after Begin for first-frame and auto-sized windows.
void keep_on_screen()
{
    ImVec2 d = ImGui::GetIO().DisplaySize;
    if (d.x <= 0 || d.y <= 0) {
        return;
    }
    ImVec2 p = ImGui::GetWindowPos(), z = ImGui::GetWindowSize();
    ImVec2 nz(std::min(z.x, d.x), std::min(z.y, d.y));
    if (nz.x != z.x || nz.y != z.y) {
        ImGui::SetWindowSize(nz);
    }
    const ImVec2 np = Clamp_Position(p, nz);
    if (np.x != p.x || np.y != p.y) {
        ImGui::SetWindowPos(np);
    }
}

int l_begin_window(lua_State* L)
{
    Mod& m = mod_of(L);
    const char* title = luaL_checkstring(L, 1);
    if (!*title) {
        return luaL_error(L, "a window needs a title");
    }
    ImGuiWindowFlags f = ImGuiWindowFlags_NoFocusOnAppearing;
    static const std::pair<const char*, ImGuiWindowFlags> kFlags[] = {
        { "no_title", ImGuiWindowFlags_NoTitleBar },
        { "no_background", ImGuiWindowFlags_NoBackground },
        { "auto_resize", ImGuiWindowFlags_AlwaysAutoResize },
        { "no_move", ImGuiWindowFlags_NoMove },
        { "no_resize", ImGuiWindowFlags_NoResize },
        { "no_scrollbar", ImGuiWindowFlags_NoScrollbar },
        { "no_scroll", ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse },
        { "no_nav", ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus },
        { "no_inputs", ImGuiWindowFlags_NoInputs },
        { "no_collapse", ImGuiWindowFlags_NoCollapse },
        { "no_saved", ImGuiWindowFlags_NoSavedSettings },
        { "menu_bar", ImGuiWindowFlags_MenuBar },
    };
    for (const auto& [key, flag] : kFlags) {
        if (opt_flag(L, 2, key)) {
            f |= flag;
        }
    }
    const bool sized = !(f & (ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize));
    if (layout_mode()) { // (the player moves and sizes them: see ui_mods_settings.cpp)
        f &= ~(ImGuiWindowFlags_NoMouseInputs | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus);
        f |= ImGuiWindowFlags_NoNav;
    }
    std::string id = std::string(title) + "##ui:" + m.name; // (each mod's windows its own)
    const bool dragging = layout_dragging(id);
    const ImGuiWindow* automatic = (f & ImGuiWindowFlags_AlwaysAutoResize) ? ImGui::FindWindowByName(id.c_str()) : nullptr;
    const char* avoid = nullptr;
    if (!sized && lua_istable(L, 2)) {
        if (lua_getfield(L, 2, "avoid") == LUA_TSTRING) {
            avoid = lua_tostring(L, -1);
        }
        lua_pop(L, 1);
    }
    layout_before(m, title, sized, dragging, automatic ? automatic->Size : ImVec2(), avoid);
    auto& next = GImGui->NextWindowData;
    if (automatic && (next.HasFlags & ImGuiNextWindowDataFlags_HasPos) && next.PosPivotVal.x == 0 && next.PosPivotVal.y == 0) {
        next.PosVal = Clamp_Position(next.PosVal, automatic->Size);
    }
    const bool menu = opt_flag(L, 2, "menu") && (menu_takes_pad() || m.navigating);
    ImGuiWindow* focused = GImGui->NavWindow;
    const bool restore = menu && input::last_device(m.keyboard_navigation) != "mouse" && (!focused || id != focused->RootWindow->Name);
    if ((restore || opt_flag(L, 2, "focus")) && !layout_mode() && !overlay::screen_up() && !overlay::Controller_Menu() && !ImGui::GetIO().WantTextInput &&
        GImGui->OpenPopupStack.empty() && (menu || !overlay::wants_pointer())) {
        f &= ~ImGuiWindowFlags_NoFocusOnAppearing;
        ImGui::SetNextWindowFocus();
    }
    bool open = ImGui::Begin(id.c_str(), nullptr, f);
    // Taking focus from an overlay after the first frame skips ImGui's initial item selection.
    if (restore && GImGui->NavWindow == ImGui::GetCurrentWindow() && !GImGui->NavId && !GImGui->NavInitRequest) {
        ImGui::NavInitWindow(GImGui->NavWindow, false);
    }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        m.focused = ImGui::GetCurrentWindow()->RootWindow->ID;
    }
    scope_open(m, Scope::Window);
    keep_on_screen();
    layout_after(m, title, sized, dragging);
    return ret_bool(L, open);
}

int l_end_window(lua_State* L)
{
    scope_close(L, Scope::Window, "end_window");
    return 0;
}

// ui.set_next_window_pos(x, y [, when [, pivot_x, pivot_y]]): when "always" (the default),
// "first" (the first time ever), "once" (each load) or "appearing"; the pivot is the point of the
// window put at (x, y), 0-1 (0, 0: its top left).
int l_layout_mode(lua_State* L)
{
    lua_pushboolean(L, layout_mode());
    return 1;
}

// ui.set_layout_mode(on): layout mode on or off, as Ctrl+F6, only on the player's click (as
// input.press: a widget or menu item of this mod's clicked in this call). True when it acted.
int l_set_layout_mode(lua_State* L)
{
    Mod& m = mod_of(L);
    bool on = lua_toboolean(L, 1);
    if (!m.gesture) {
        return ret_bool(L, false);
    }
    m.gesture = false;
    if (on != layout_mode()) {
        layout_toggle();
    }
    return ret_bool(L, true);
}

// ui.clear_layout(title): forgets where the player put this mod's window `title` (its place and
// size), so the mod places it again. Not in layout mode (the player is placing windows then).
int l_clear_layout(lua_State* L)
{
    const char* title = luaL_checkstring(L, 1);
    if (!layout_mode()) {
        layout_forget(mod_of(L), title);
    }
    return 0;
}

// ui.layout_scale(title): the player's scale for this mod's window (1 unless they changed it with
// the wheel in layout mode); the mod sizes its contents by it.
int l_layout_scale(lua_State* L)
{
    lua_pushnumber(L, std::lround(layout_scale(mod_of(L), luaL_checkstring(L, 1)) * 100.0) / 100.0); // (to hundredths: 1.1, not 1.1000000238)
    return 1;
}

int l_set_layout_scale(lua_State* L)
{
    const char* title = label_arg(L, 1);
    const float scale = num(L, 2);
    if (std::isfinite(scale)) {
        mod_of(L).layout[title].scale = std::clamp(scale, 0.5f, 3.0f);
    }
    return 0;
}

// ---- menus ----

int l_begin_context(lua_State* L)
{
    need_window(L);
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    const bool mouse = ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    const bool pad = focused && !(ImGui::GetCurrentWindow()->Flags & ImGuiWindowFlags_NoNavInputs) && (menu_takes_pad() || mod_of(L).navigating)
        && !overlay::Controller_Menu() && !ImGui::GetIO().WantTextInput && ImGui::IsKeyReleased(ImGuiKey_GamepadR3);
    if (mouse || pad) {
        ImGui::OpenPopup("##context");
    }
    if (pad && !mouse) {
        const ImVec2 position = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
        ImGui::SetNextWindowPos(ImVec2(position.x + size.x * 0.5f, position.y + size.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    }
    const bool open = ImGui::BeginPopup("##context");
    if (open) {
        scope_open(mod_of(L), Scope::Context);
    }
    return ret_bool(L, open);
}

int l_end_context(lua_State* L)
{
    scope_close(L, Scope::Context, "end_context");
    return 0;
}

// ui.begin_menu(label [, enabled]): true when it's open; then ui.end_menu().
int l_begin_menu(lua_State* L)
{
    need_menu(L);
    bool enabled = lua_isnoneornil(L, 2) ? true : lua_toboolean(L, 2) != 0;
    auto* page = mod_of(L).native_menu;
    const char* label = label_arg(L, 1);
    const bool open = page ? page->Submenu(label, enabled) : ImGui::BeginMenu(label, enabled);
    if (open) {
        scope_open(mod_of(L), Scope::Menu);
    }
    return ret_bool(L, open);
}

int l_end_menu(lua_State* L)
{
    scope_close(L, Scope::Menu, "end_menu");
    return 0;
}

// ui.menu_item(label [, shortcut, selected, enabled]): clicked, selected (flipped when clicked).
// The shortcut is text only. A click counts as the player's (input.press).
int l_menu_item(lua_State* L)
{
    need_menu(L);
    const char* shortcut = lua_isnoneornil(L, 2) ? nullptr : luaL_checkstring(L, 2);
    bool selected = lua_toboolean(L, 3) != 0;
    bool enabled = lua_isnoneornil(L, 4) ? true : lua_toboolean(L, 4) != 0;
    bool clicked;
    if (auto* page = mod_of(L).native_menu) {
        const char* name = label_arg(L, 1);
        const char* value = lua_isnoneornil(L, 3) ? (shortcut ? shortcut : "") : selected ? TRG("options.on", "On") : TRG("options.off", "Off");
        clicked = page->Add({ name, value, enabled ? PC_DT_ACTION : PC_DT_DISABLED });
        if (clicked) {
            selected = !selected;
        }
    }
    else {
        clicked = ImGui::MenuItem(label_arg(L, 1), shortcut, &selected, enabled);
    }
    if (clicked) {
        input_clicked(L);
    }
    lua_pushboolean(L, clicked);
    lua_pushboolean(L, selected);
    return 2;
}

// ui.begin_menu_bar(): a window's menu bar (begin_window's menu_bar option); true when shown,
// then ui.end_menu_bar().
int l_begin_menu_bar(lua_State* L)
{
    need_window(L);
    bool open = ImGui::BeginMenuBar();
    if (open) {
        scope_open(mod_of(L), Scope::MenuBar);
    }
    return ret_bool(L, open);
}

int l_end_menu_bar(lua_State* L)
{
    scope_close(L, Scope::MenuBar, "end_menu_bar");
    return 0;
}

int l_set_next_window_pos(lua_State* L)
{
    ImGui::SetNextWindowPos(ImVec2(num(L, 1), num(L, 2)), cond_arg(L, 3), ImVec2(optnum(L, 4, 0), optnum(L, 5, 0)));
    return 0;
}

int l_set_next_window_size(lua_State* L)
{
    ImGui::SetNextWindowSize(ImVec2(num(L, 1), num(L, 2)), cond_arg(L, 3));
    return 0;
}

int l_set_next_window_bg_alpha(lua_State* L)
{
    ImGui::SetNextWindowBgAlpha(num(L, 1));
    return 0;
}

int l_window_pos(lua_State* L)
{
    need_window(L);
    ImVec2 p = ImGui::GetWindowPos();
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    return 2;
}

int l_window_size(lua_State* L)
{
    need_window(L);
    ImVec2 p = ImGui::GetWindowSize();
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    return 2;
}

int l_drag_header(lua_State* L)
{
    need_window(L);
    const float height = num(L, 1);
    const float top = optnum(L, 2, ImGui::GetWindowPos().y);
    // ImGui starts moving the root at frame end, even for clicks in a child.
    if (!layout_mode() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const float y = ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left].y;
        if (y < top || y >= top + height) {
            ImGui::GetCurrentWindow()->Flags |= ImGuiWindowFlags_NoMove;
        }
    }
    return 0;
}

int l_is_window_hovered(lua_State* L)
{
    need_window(L);
    return ret_bool(L, ImGui::IsWindowHovered());
}

int l_set_window_font_scale(lua_State* L)
{
    need_window(L);
    ImGui::SetWindowFontScale(std::clamp(num(L, 1), 0.25f, 8.0f));
    return 0;
}

// ui.begin_child(id, width, height [, border, flattened, reset])
int l_begin_child(lua_State* L)
{
    need_window(L);
    const char* id = label_arg(L, 1);
    ImGuiChildFlags flags = lua_toboolean(L, 4) ? ImGuiChildFlags_Borders : ImGuiChildFlags_None;
    if (lua_toboolean(L, 5)) {
        flags |= ImGuiChildFlags_NavFlattened;
    }
    const bool reset = lua_toboolean(L, 6);
    if (reset) {
        ImGui::SetNextWindowScroll(ImVec2(-1, 0));
    }
    const bool open = ImGui::BeginChild(id, ImVec2(optnum(L, 2, 0), optnum(L, 3, 0)), flags);
    const bool overflow = open && ImGui::GetScrollMaxY() > 0;
    Mod& mod = mod_of(L);
    if (overflow && (flags & ImGuiChildFlags_NavFlattened) && (menu_takes_pad() || mod.navigating) && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        mod.scrollable = true;
        if (!reset && mod.scroll != 0) {
            // ImGui rounds scroll positions to pixels. Carry subpixel motion across fast frames.
            float* remainder = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("##scroll_fraction"));
            const float delta = mod.scroll * ImGui::GetFontSize() * 32 * ImGui::GetIO().DeltaTime + *remainder;
            const float pixels = std::trunc(delta);
            *remainder = delta - pixels;
            ImGui::SetScrollY(ImGui::GetScrollY() + pixels);
        }
    }
    scope_open(mod, Scope::Child);
    lua_pushboolean(L, open);
    lua_pushboolean(L, overflow);
    return 2;
}

int l_follow_end(lua_State* L)
{
    need_window(L);
    const ImGuiWindow* window = ImGui::GetCurrentWindow();
    // Respect an upward scroll queued by the right stick in begin_child.
    if (lua_toboolean(L, 1) || (window->Scroll.y >= window->ScrollMax.y - 1 && window->ScrollTarget.y >= window->Scroll.y)) {
        ImGui::SetScrollHereY(1.0f);
    }
    return 0;
}

// Only submit the visible rows and a neighbour on either side for directional navigation.
int l_begin_list(lua_State* L)
{
    need_window(L);
    const char* id = label_arg(L, 1);
    const float width = num(L, 2);
    const lua_Integer rows = luaL_checkinteger(L, 3), count = luaL_checkinteger(L, 4);
    const float stride = num(L, 5);
    if (!(std::isfinite(width) && width > 0 && stride >= 1 && rows > 0 && count >= 0 && std::max(rows, count) * stride < 16777216)) {
        return luaL_error(L, "invalid list dimensions");
    }
    const int size = static_cast<int>(count), visible = static_cast<int>(rows);
    int target = static_cast<int>(std::clamp<lua_Integer>(luaL_optinteger(L, 6, -1), -1, count));
    ImGuiContext& context = *GImGui;
    ImGuiWindow* origin = context.NavWindow;
    const ImGuiID child = ImGui::GetID(id);
    const bool focused = origin && origin->ParentWindow == context.CurrentWindow && origin->ChildId == child;
    auto* positions = mod_of(L).keyboard_navigation ? ImGui::GetStateStorage() : nullptr;
    int page = 0;
    if (target < 0 && size > 1 && focused && context.NavMoveScoringItems && !(context.CurrentItemFlags & ImGuiItemFlags_NoNav)) {
        const ImGuiDir direction = context.NavMoveDir;
        const int row = 1 + static_cast<int>(origin->NavRectRel[context.NavLayer].GetCenter().y / stride);
        if (positions && (context.NavMoveFlags & ImGuiNavMoveFlags_ScrollToEdgeY)) {
            target = direction == ImGuiDir_Down ? 1 : size;
        }
        else if (positions && (context.NavMoveFlags & ImGuiNavMoveFlags_IsPageMove)) {
            page = context.NavMoveClipDir == ImGuiDir_Down ? visible : -visible;
            target = std::clamp(row + page, 1, size);
        }
        else if (size > visible && (direction == ImGuiDir_Left || direction == ImGuiDir_Right)) {
            page = direction == ImGuiDir_Right ? visible : -visible;
            target = std::clamp(row + page, 1, size);
        }
        else if (lua_toboolean(L, 7) && !(context.NavMoveFlags & (ImGuiNavMoveFlags_IsPageMove | ImGuiNavMoveFlags_IsTabbing))) {
            if (row == 1 && direction == ImGuiDir_Up) {
                target = size;
            }
            else if (row == size && direction == ImGuiDir_Down) {
                target = 1;
            }
        }
        if (target > 0) {
            ImGui::NavMoveRequestCancel();
        }
    }
    if (target >= 0) {
        const int top = focused ? static_cast<int>(std::round(origin->Scroll.y / stride)) : positions ? positions->GetInt(child) : 0;
        const int first = target ? std::clamp(top + page, target - visible, target - 1) : 0;
        ImGui::SetNextWindowScroll(ImVec2(0, std::max(first, 0) * stride));
    }
    ImGui::SetNextWindowContentSize(ImVec2(0, std::floor(size * stride)));
    const auto flags = size > visible ? ImGuiWindowFlags_AlwaysVerticalScrollbar : ImGuiWindowFlags_None;
    ImGui::BeginChild(id, ImVec2(width, std::ceil(visible * stride)), ImGuiChildFlags_NavFlattened, flags);
    scope_open(mod_of(L), Scope::Child);
    const int first = static_cast<int>(ImGui::GetScrollY() / stride);
    if (positions) {
        positions->SetInt(child, static_cast<int>(std::round(ImGui::GetScrollY() / stride)));
    }
    lua_pushinteger(L, std::max(1, first));
    lua_pushinteger(L, std::min(size, first + visible + 2));
    lua_pushinteger(L, target);
    return 3;
}

int l_end_child(lua_State* L)
{
    scope_close(L, Scope::Child, "end_child");
    return 0;
}

int l_begin_group(lua_State* L)
{
    need_window(L);
    // ImGui otherwise scores a closer row in a neighbouring column on Up/Down.
    ImGuiContext& context = *GImGui;
    const float width = optnum(L, 1, 0);
    bool skip = (context.CurrentItemFlags & ImGuiItemFlags_NoNav) != 0 || (!lua_isnoneornil(L, 2) && !lua_toboolean(L, 2));
    ImGuiWindow* origin = context.NavWindow;
    if (width > 0 && context.NavMoveScoringItems && origin && origin->RootWindow == context.CurrentWindow->RootWindow) {
        const ImRect source = ImGui::WindowRectRelToAbs(origin, origin->NavRectRel[context.NavLayer]);
        if (context.NavMoveDir == ImGuiDir_Up || context.NavMoveDir == ImGuiDir_Down) {
            const float left = ImGui::GetCursorScreenPos().x;
            skip |= source.GetCenter().x < left || source.GetCenter().x >= left + width;
        }
        else if (context.NavMoveDir == ImGuiDir_Left || context.NavMoveDir == ImGuiDir_Right) {
            // A single scanline can fall in the gap between two rows in the next column.
            context.NavScoringRect.Min.y = source.Min.y;
            context.NavScoringRect.Max.y = source.Max.y;
        }
    }
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, skip);
    ImGui::BeginGroup();
    scope_open(mod_of(L), Scope::Group);
    return 0;
}

int l_end_group(lua_State* L)
{
    scope_close(L, Scope::Group, "end_group");
    return 0;
}

// ---- text ----

int l_text(lua_State* L)
{
    need_window(L);
    std::string t = text_args(L, 1);
    ImGui::TextUnformatted(t.c_str(), t.c_str() + t.size());
    return 0;
}

// ui.text_colored(color, ...)
int l_text_colored(lua_State* L)
{
    need_window(L);
    ImU32 c = color_arg(L, 1);
    std::string t = text_args(L, 2);
    ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextUnformatted(t.c_str(), t.c_str() + t.size());
    ImGui::PopStyleColor();
    return 0;
}

int l_text_disabled(lua_State* L)
{
    need_window(L);
    std::string t = text_args(L, 1);
    ImGui::TextDisabled("%s", t.c_str());
    return 0;
}

int l_text_wrapped(lua_State* L)
{
    need_window(L);
    std::string t = text_args(L, 1);
    ImGui::TextWrapped("%s", t.c_str());
    return 0;
}

int l_bullet_text(lua_State* L)
{
    need_window(L);
    std::string t = text_args(L, 1);
    ImGui::BulletText("%s", t.c_str());
    return 0;
}

// ui.text_size(text): its width and height as drawn now.
int l_text_size(lua_State* L)
{
    ImVec2 s = ImGui::CalcTextSize(luaL_checkstring(L, 1));
    lua_pushnumber(L, s.x);
    lua_pushnumber(L, s.y);
    return 2;
}

int l_push_text_wrap(lua_State* L)
{
    need_window(L);
    ImGui::PushTextWrapPos(optnum(L, 1, 0));
    scope_open(mod_of(L), Scope::TextWrap);
    return 0;
}

int l_pop_text_wrap(lua_State* L)
{
    scope_close(L, Scope::TextWrap, "pop_text_wrap");
    return 0;
}

// ---- widgets ----

// ui.button(label [, width, height]): true when clicked.
// A widget's click: returned, and noted as the player's (what lets input.press act: ui_mods_input.cpp).
int clicked(lua_State* L, bool yes)
{
    if (yes) {
        input_clicked(L);
    }
    return ret_bool(L, yes);
}

int l_button(lua_State* L)
{
    need_window(L);
    return clicked(L, ImGui::Button(label_arg(L, 1), ImVec2(optnum(L, 2, 0), optnum(L, 3, 0))));
}

int l_small_button(lua_State* L)
{
    need_window(L);
    return clicked(L, ImGui::SmallButton(label_arg(L, 1)));
}

// ui.invisible_button(id, width, height): an area that takes clicks (true when clicked).
int l_invisible_button(lua_State* L)
{
    need_window(L);
    ImVec2 size(std::max(1.0f, num(L, 2)), std::max(1.0f, num(L, 3)));
    return clicked(L, ImGui::InvisibleButton(label_arg(L, 1), size, ImGuiButtonFlags_EnableNav));
}

// ui.checkbox(label, value): changed, value.
int l_checkbox(lua_State* L)
{
    need_window(L);
    bool v = lua_toboolean(L, 2);
    bool changed = ImGui::Checkbox(label_arg(L, 1), &v);
    lua_pushboolean(L, changed);
    lua_pushboolean(L, v);
    return 2;
}

// ui.radio_button(label, active): true when clicked.
int l_radio_button(lua_State* L)
{
    need_window(L);
    return ret_bool(L, ImGui::RadioButton(label_arg(L, 1), lua_toboolean(L, 2)));
}

// ui.slider(label, value, min, max [, format]): changed, value (a number). ui.slider_int: whole.
int l_slider(lua_State* L)
{
    need_window(L);
    float v = num(L, 2);
    bool changed = ImGui::SliderFloat(label_arg(L, 1), &v, num(L, 3), num(L, 4), luaL_optstring(L, 5, "%.3f"));
    lua_pushboolean(L, changed);
    lua_pushnumber(L, v);
    return 2;
}

int l_slider_int(lua_State* L)
{
    need_window(L);
    int v = static_cast<int>(luaL_checkinteger(L, 2));
    bool changed = ImGui::SliderInt(label_arg(L, 1), &v, static_cast<int>(luaL_checkinteger(L, 3)), static_cast<int>(luaL_checkinteger(L, 4)), luaL_optstring(L, 5, "%d"));
    lua_pushboolean(L, changed);
    lua_pushinteger(L, v);
    return 2;
}

// ui.drag(label, value [, speed, min, max, format]): changed, value.
int l_drag(lua_State* L)
{
    need_window(L);
    float v = num(L, 2);
    bool changed = ImGui::DragFloat(label_arg(L, 1), &v, optnum(L, 3, 1), optnum(L, 4, 0), optnum(L, 5, 0), luaL_optstring(L, 6, "%.3f"));
    lua_pushboolean(L, changed);
    lua_pushnumber(L, v);
    return 2;
}

// ui.input_text(label, text [, max length]): changed, text.
// ui.input_text(label, text [, max, { enter, focus, hint }]): changed, text, entered. enter: Enter
// ends the edit and `entered` is true (which counts as the player's action, as a click: chat.say);
// focus: the keyboard goes to it this frame; hint: grey text while it's empty.
int l_input_text(lua_State* L)
{
    need_window(L);
    size_t len = 0;
    const char* t = luaL_checklstring(L, 2, &len);
    size_t cap = static_cast<size_t>(std::clamp<lua_Integer>(luaL_optinteger(L, 3, 256), 1, 4096));
    std::vector<char> buf(cap + 1, '\0');
    std::memcpy(buf.data(), t, std::min(len, cap));
    bool enter = opt_flag(L, 4, "enter");
    if (opt_flag(L, 4, "focus")) {
        ImGui::SetKeyboardFocusHere();
    }
    std::string hint;
    if (lua_istable(L, 4)) {
        lua_getfield(L, 4, "hint");
        if (lua_isstring(L, -1)) {
            hint = lua_tostring(L, -1);
        }
        lua_pop(L, 1);
    }
    ImGuiInputTextFlags f = enter ? ImGuiInputTextFlags_EnterReturnsTrue : 0;
    bool r = hint.empty() ? ImGui::InputText(label_arg(L, 1), buf.data(), buf.size(), f)
                          : ImGui::InputTextWithHint(label_arg(L, 1), hint.c_str(), buf.data(), buf.size(), f);
    bool entered = enter && r;
    bool changed = enter ? std::strncmp(buf.data(), t, len) != 0 || std::strlen(buf.data()) != len : r;
    if (entered) {
        input_clicked(L); // (Enter in a mod's box: the player's own action)
    }
    lua_pushboolean(L, changed);
    lua_pushstring(L, buf.data());
    lua_pushboolean(L, entered);
    return 3;
}

// ui.color_edit(label, color [, no_alpha]): changed, color (0xAARRGGBB).
int l_color_edit(lua_State* L)
{
    need_window(L);
    ImVec4 c = color4(color_arg(L, 2));
    float f[4] = { c.x, c.y, c.z, c.w };
    bool changed = lua_toboolean(L, 3) ? ImGui::ColorEdit3(label_arg(L, 1), f) : ImGui::ColorEdit4(label_arg(L, 1), f, ImGuiColorEditFlags_AlphaBar);
    lua_pushboolean(L, changed);
    push_color(L, f);
    return 2;
}

// ui.combo(label, index, { "item", ... }): changed, index (1-based).
int l_combo(lua_State* L)
{
    need_window(L);
    const char* label = label_arg(L, 1);
    int idx = static_cast<int>(luaL_checkinteger(L, 2)) - 1;
    luaL_checktype(L, 3, LUA_TTABLE);
    std::vector<std::string> items;
    int n = static_cast<int>(lua_rawlen(L, 3));
    for (int i = 1; i <= std::min(n, 256); i++) {
        lua_rawgeti(L, 3, i);
        size_t len = 0;
        const char* s = luaL_tolstring(L, -1, &len);
        items.emplace_back(s, len);
        lua_pop(L, 2);
    }
    std::vector<const char*> ptrs;
    for (const std::string& s : items) {
        ptrs.push_back(s.c_str());
    }
    bool changed = !ptrs.empty() && ImGui::Combo(label, &idx, ptrs.data(), static_cast<int>(ptrs.size()));
    lua_pushboolean(L, changed);
    lua_pushinteger(L, idx + 1);
    return 2;
}

// ui.selectable(label [, selected]): true when clicked.
int l_selectable(lua_State* L)
{
    need_window(L);
    return clicked(L, ImGui::Selectable(label_arg(L, 1), lua_toboolean(L, 2)));
}

// ui.progress(fraction [, width, height, overlay text, fill colour, background colour]): a bar;
// width 0 (or nil) fills the line.
int l_progress(lua_State* L)
{
    need_window(L);
    float f = std::clamp(num(L, 1), 0.0f, 1.0f);
    float w = optnum(L, 2, 0), h = optnum(L, 3, 0);
    const char* overlay = lua_isnoneornil(L, 4) ? "" : luaL_checkstring(L, 4);
    int pushed = 0;
    if (!lua_isnoneornil(L, 5)) {
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color_arg(L, 5));
        pushed++;
    }
    if (!lua_isnoneornil(L, 6)) {
        ImGui::PushStyleColor(ImGuiCol_FrameBg, color_arg(L, 6));
        pushed++;
    }
    ImGui::ProgressBar(f, ImVec2(w <= 0 ? -FLT_MIN : w, h), overlay);
    ImGui::PopStyleColor(pushed);
    return 0;
}

// ui.collapsing_header(label [, open at first]): true when open (no end call).
int l_collapsing_header(lua_State* L)
{
    need_window(L);
    return ret_bool(L, ImGui::CollapsingHeader(label_arg(L, 1), lua_toboolean(L, 2) ? ImGuiTreeNodeFlags_DefaultOpen : 0));
}

// ui.tree_node(label): true when open, and then end it with ui.tree_pop().
int l_tree_node(lua_State* L)
{
    need_window(L);
    bool open = ImGui::TreeNode(label_arg(L, 1));
    if (open) {
        scope_open(mod_of(L), Scope::Tree);
    }
    return ret_bool(L, open);
}

int l_tree_pop(lua_State* L)
{
    scope_close(L, Scope::Tree, "tree_pop");
    return 0;
}

// ui.tooltip(...): text in a tooltip when the item before is hovered.
int l_tooltip(lua_State* L)
{
    need_window(L);
    if (ImGui::IsItemHovered()) {
        std::string t = text_args(L, 1);
        ImGui::SetTooltip("%s", t.c_str());
    }
    return 0;
}

// ui.begin_tooltip(): true when a tooltip window opened (draw into it, then ui.end_tooltip()).
int l_begin_tooltip(lua_State* L)
{
    if (input::last_device() == "pad" && ImGui::IsItemFocused() && !(GImGui->NextWindowData.HasFlags & ImGuiNextWindowDataFlags_HasPos)) {
        const ImRect& item = GImGui->LastItemData.Rect;
        const ImGuiViewport* view = ImGui::GetMainViewport();
        const bool left = item.GetCenter().x > view->GetCenter().x;
        const float gap = ImGui::GetFontSize() * 0.5f;
        const float y = item.GetCenter().y;
        ImGui::SetNextWindowPos(ImVec2(left ? item.Min.x - gap : item.Max.x + gap, y), ImGuiCond_Always, ImVec2(left ? 1.f : 0.f, (y - view->Pos.y) / view->Size.y));
    }
    bool open = ImGui::BeginTooltip();
    if (open) {
        scope_open(mod_of(L), Scope::Tooltip); // (drawing calls work inside it, as in a window)
    }
    return ret_bool(L, open);
}

int l_end_tooltip(lua_State* L)
{
    scope_close(L, Scope::Tooltip, "end_tooltip");
    return 0;
}

// ---- tables ----

// ui.begin_table(id, columns [, options]): true when it's shown, and then end it with
// ui.end_table(). Options: borders, row_bg, resizable, sizing_fixed.
int l_begin_table(lua_State* L)
{
    need_window(L);
    const char* id = label_arg(L, 1);
    int cols = static_cast<int>(std::clamp<lua_Integer>(luaL_checkinteger(L, 2), 1, 64));
    ImGuiTableFlags f = 0;
    if (opt_flag(L, 3, "borders")) {
        f |= ImGuiTableFlags_Borders;
    }
    if (opt_flag(L, 3, "row_bg")) {
        f |= ImGuiTableFlags_RowBg;
    }
    if (opt_flag(L, 3, "resizable")) {
        f |= ImGuiTableFlags_Resizable;
    }
    if (opt_flag(L, 3, "sizing_fixed")) {
        f |= ImGuiTableFlags_SizingFixedFit;
    }
    bool open = ImGui::BeginTable(id, cols, f);
    if (open) {
        scope_open(mod_of(L), Scope::Table);
    }
    return ret_bool(L, open);
}

int l_end_table(lua_State* L)
{
    scope_close(L, Scope::Table, "end_table");
    return 0;
}

int l_table_setup_column(lua_State* L)
{
    need_table(L);
    ImGui::TableSetupColumn(luaL_checkstring(L, 1), lua_isnoneornil(L, 2) ? 0 : ImGuiTableColumnFlags_WidthFixed, optnum(L, 2, 0));
    return 0;
}

int l_table_headers_row(lua_State* L)
{
    need_table(L);
    ImGui::TableHeadersRow();
    return 0;
}

int l_table_next_row(lua_State* L)
{
    need_table(L);
    ImGui::TableNextRow();
    return 0;
}

int l_table_next_column(lua_State* L)
{
    need_table(L);
    return ret_bool(L, ImGui::TableNextColumn());
}

// ---- layout ----

// ui.same_line([offset, spacing])
int l_same_line(lua_State* L)
{
    need_window(L);
    ImGui::SameLine(optnum(L, 1, 0), optnum(L, 2, -1));
    return 0;
}

#define SIMPLE(fn, call) \
    int fn(lua_State* L) \
    { \
        need_window(L); \
        call; \
        return 0; \
    }
int l_separator(lua_State* L)
{
    need_window(L);
    if (!mod_of(L).native_menu) {
        ImGui::Separator();
    }
    return 0;
}
SIMPLE(l_new_line, ImGui::NewLine())
SIMPLE(l_spacing, ImGui::Spacing())
SIMPLE(l_dummy, ImGui::Dummy(ImVec2(num(L, 1), num(L, 2))))
SIMPLE(l_indent, ImGui::Indent(optnum(L, 1, 0)))
SIMPLE(l_unindent, ImGui::Unindent(optnum(L, 1, 0)))
SIMPLE(l_set_next_item_width, ImGui::SetNextItemWidth(num(L, 1)))
SIMPLE(l_set_cursor_pos, ImGui::SetCursorPos(ImVec2(num(L, 1), num(L, 2))))
#undef SIMPLE

int l_cursor_pos(lua_State* L)
{
    need_window(L);
    ImVec2 p = ImGui::GetCursorPos();
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    return 2;
}

// ui.cursor_screen_pos(): where the next item goes, in the window's pixels on screen (for draw lists).
int l_cursor_screen_pos(lua_State* L)
{
    need_window(L);
    ImVec2 p = ImGui::GetCursorScreenPos();
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    return 2;
}

int l_content_region_avail(lua_State* L)
{
    need_window(L);
    ImVec2 p = ImGui::GetContentRegionAvail();
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    return 2;
}

// ---- style ----

// ui.push_style_color(name, color): name as ImGui's (text, window_bg, button, ...).
int l_push_style_color(lua_State* L)
{
    ImGui::PushStyleColor(style_color_arg(L, 1), color_arg(L, 2));
    scope_open(mod_of(L), Scope::StyleColor);
    return 0;
}

// ui.pop_style_color([count])
int l_pop_style_color(lua_State* L)
{
    for (lua_Integer n = luaL_optinteger(L, 1, 1); n > 0; n--) {
        scope_close(L, Scope::StyleColor, "pop_style_color");
    }
    return 0;
}

// ui.push_style_var(name, value) or (name, x, y) for those with two values.
int l_push_style_var(lua_State* L)
{
    static const SquashedTable vars = [] {
        SquashedTable t;
        for (size_t k = 0; k < std::size(kVars); k++) {
            t.index.emplace(squash(kVars[k].name), static_cast<int>(k));
        }
        return t;
    }();
    int k = vars.find(luaL_checkstring(L, 1));
    if (k >= 0) {
        const VarName& v = kVars[k];
        if (v.vec) {
            ImGui::PushStyleVar(v.var, ImVec2(num(L, 2), optnum(L, 3, num(L, 2))));
        }
        else {
            ImGui::PushStyleVar(v.var, num(L, 2));
        }
        scope_open(mod_of(L), Scope::StyleVar);
        return 0;
    }
    return luaL_error(L, "no style variable \"%s\" (alpha, window_padding, window_rounding, frame_padding, frame_rounding, item_spacing, ...)", lua_tostring(L, 1));
}

int l_pop_style_var(lua_State* L)
{
    for (lua_Integer n = luaL_optinteger(L, 1, 1); n > 0; n--) {
        scope_close(L, Scope::StyleVar, "pop_style_var");
    }
    return 0;
}

// ui.push_id(name or number): what follows has ids of its own (the same labels in a loop).
int l_push_id(lua_State* L)
{
    if (lua_isinteger(L, 1)) {
        ImGui::PushID(static_cast<int>(lua_tointeger(L, 1)));
    }
    else {
        ImGui::PushID(luaL_checkstring(L, 1));
    }
    scope_open(mod_of(L), Scope::Id);
    return 0;
}

int l_pop_id(lua_State* L)
{
    scope_close(L, Scope::Id, "pop_id");
    return 0;
}

int l_push_item_width(lua_State* L)
{
    need_window(L);
    ImGui::PushItemWidth(num(L, 1));
    scope_open(mod_of(L), Scope::ItemWidth);
    return 0;
}

int l_pop_item_width(lua_State* L)
{
    scope_close(L, Scope::ItemWidth, "pop_item_width");
    return 0;
}

// ---- drag and drop (issue #2, section 20) ----
// As ImGui's: after the item to drag, begin_drag_source; after the item to drop onto,
// begin_drop_target; payloads are strings (copied), of a kind (a name of the mod's own, up to 32
// characters). Not in layout mode. A drop accepted counts as the player's click (input.press,
// input.use_skill, menu.act).

int l_begin_drag_source(lua_State* L)
{
    need_window(L);
    bool on = !layout_mode() && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None);
    if (on) {
        scope_open(mod_of(L), Scope::DragSource);
    }
    lua_pushboolean(L, on);
    return 1;
}

int l_end_drag_source(lua_State* L)
{
    scope_close(L, Scope::DragSource, "end_drag_source");
    return 0;
}

const char* drag_kind(lua_State* L, int i)
{
    size_t n = 0;
    const char* k = luaL_checklstring(L, i, &n);
    if (n == 0 || n > 32) {
        luaL_argerror(L, i, "a payload kind: 1 to 32 characters");
    }
    return k;
}

// ui.set_drag_payload(kind, text) --> bool (accepted by a target this frame).
int l_set_drag_payload(lua_State* L)
{
    Mod& m = mod_of(L);
    if (m.scopes.size() <= m.base || m.scopes.back() != Scope::DragSource) {
        return luaL_error(L, "set_drag_payload outside begin_drag_source");
    }
    const char* kind = drag_kind(L, 1);
    size_t n = 0;
    const char* text = luaL_checklstring(L, 2, &n);
    std::string payload = std::string(m.name) + '\0' + std::string(text, n); // (whose: one mod's drops aren't another's)
    lua_pushboolean(L, ImGui::SetDragDropPayload(kind, payload.data(), payload.size()));
    return 1;
}

int l_begin_drop_target(lua_State* L)
{
    need_window(L);
    bool on = !layout_mode() && ImGui::BeginDragDropTarget();
    if (on) {
        scope_open(mod_of(L), Scope::DropTarget);
    }
    lua_pushboolean(L, on);
    return 1;
}

int l_end_drop_target(lua_State* L)
{
    scope_close(L, Scope::DropTarget, "end_drop_target");
    return 0;
}

// A payload's text, when it is this mod's (else nullptr).
bool payload_text(const Mod& m, const ImGuiPayload* p, std::string* text)
{
    if (!p || !p->Data || p->DataSize <= 0) {
        return false;
    }
    std::string all(static_cast<const char*>(p->Data), static_cast<size_t>(p->DataSize));
    size_t z = all.find('\0');
    if (z == std::string::npos || all.compare(0, z, m.name) != 0) {
        return false;
    }
    *text = all.substr(z + 1);
    return true;
}

// ui.accept_drop(kind) --> text in the frame it's dropped here, else nil.
int l_accept_drop(lua_State* L)
{
    Mod& m = mod_of(L);
    if (m.scopes.size() <= m.base || m.scopes.back() != Scope::DropTarget) {
        return luaL_error(L, "accept_drop outside begin_drop_target");
    }
    const char* kind = drag_kind(L, 1);
    const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kind);
    std::string text;
    if (!p || !p->IsDelivery() || !payload_text(m, p, &text)) {
        lua_pushnil(L);
        return 1;
    }
    m.gesture = true; // (the player's drop: as a click)
    lua_pushlstring(L, text.data(), text.size());
    return 1;
}

// ui.drag_payload() --> kind, text while one of this mod's is being dragged, else nil.
int l_drag_payload(lua_State* L)
{
    const ImGuiPayload* p = ImGui::GetDragDropPayload();
    std::string text;
    if (!p || !payload_text(mod_of(L), p, &text)) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushstring(L, p->DataType);
    lua_pushlstring(L, text.data(), text.size());
    return 2;
}

// ---- fonts ----

// ui.fonts(): the mod's fonts, by path below ui/ ("fonts/NotoSans-Regular.ttf"), in name order.
int l_fonts(lua_State* L)
{
    Mod& m = mod_of(L);
    lua_createtable(L, static_cast<int>(m.fonts.size()), 0);
    int n = 0;
    for (const auto& [name, f] : m.fonts) {
        lua_pushstring(L, name.c_str());
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}

// ui.push_font(name [, size]): text (widgets, ui.text, draw lists' :text) is in that font, at
// size pixels (default: the current size), until ui.pop_font(). Inside windows and outside.
int l_push_font(lua_State* L)
{
    Mod& m = mod_of(L);
    std::string name = luaL_checkstring(L, 1);
    float size = lua_isnoneornil(L, 2) ? 0.0f : std::clamp(num(L, 2), 4.0f, 256.0f);
    auto it = m.fonts.find(name);
    if (it == m.fonts.end()) {
        return luaL_error(L, "no font \"%s\" (a .ttf or .otf in the mod's ui folder, named from there: ui.fonts())", name.c_str());
    }
    ModFont& f = it->second;
    unsigned gen = overlay::fonts_generation();
    if (!f.font || f.gen != gen) { // (first use, or the atlas was rebuilt)
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false; // (the mod keeps the file while the font is there)
        std::snprintf(cfg.Name, sizeof cfg.Name, "%s/%s", m.name.c_str(), name.c_str());
        f.font = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(f.bytes.data(), static_cast<int>(f.bytes.size()), 13.0f, &cfg);
        if (f.font) {
            cfg.MergeMode = true;
            cfg.DstFont = f.font;
            ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(imoq_unifont), static_cast<int>(imoq_unifont_size), 13.0f, &cfg);
        }
        f.gen = gen;
    }
    ImGui::PushFont(f.font ? f.font : ImGui::GetFont(), size); // (one that didn't load: the current one, so pops still match)
    scope_open(m, Scope::Font);
    return 0;
}

int l_pop_font(lua_State* L)
{
    scope_close(L, Scope::Font, "pop_font");
    return 0;
}

// ---- state ----

int l_scale(lua_State* L)
{
    lua_pushnumber(L, overlay::ui_scale());
    return 1;
}

int l_font_size(lua_State* L)
{
    lua_pushnumber(L, ImGui::GetFontSize());
    return 1;
}

// ui.display_size(): the window's size in pixels.
int l_display_size(lua_State* L)
{
    ImVec2 s = ImGui::GetIO().DisplaySize;
    lua_pushnumber(L, s.x);
    lua_pushnumber(L, s.y);
    return 2;
}

int l_mouse_pos(lua_State* L)
{
    ImVec2 p = ImGui::GetMousePos();
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    return 2;
}

// ui.mouse_wheel(): this frame's vertical wheel movement (ImGui's MouseWheel), positive away from
// the player; 0 when none. Read-only, as mouse_pos: the game doesn't get the wheel while the mouse is
// over a window that takes input (WantCaptureMouse).
int l_mouse_wheel(lua_State* L)
{
    lua_pushnumber(L, ImGui::GetIO().MouseWheel);
    return 1;
}

// ui.set_clipboard(text) --> ok [, reason]: puts text on the system's clipboard (request 40). On the
// player's click only, one a click.
int l_set_clipboard(lua_State* L)
{
    size_t n = 0;
    const char* text = luaL_checklstring(L, 1, &n);
    if (n > 65536) {
        return luaL_error(L, "ui.set_clipboard: at most 64 KB");
    }
    if (!may_act_menu(mod_of(L))) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "no click");
        return 2;
    }
    if (g_link_test) {
        g_link_test->push_back("clipboard:" + std::string(text, n));
    }
    else {
        SDL_SetClipboardText(std::string(text, n).c_str());
    }
    lua_pushboolean(L, 1);
    return 1;
}

// ui.open_url(url) --> ok [, reason]: an http(s) link in the system's browser (request 40), on the
// player's click only. The first time a site's asked for (each run), the overlay asks the player
// "Open <host>?" itself; ok is true when it's opened or asked.
int l_open_url(lua_State* L)
{
    std::string url = luaL_checkstring(L, 1);
    std::string lower = url;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    size_t start = lower.rfind("https://", 0) == 0 ? 8 : lower.rfind("http://", 0) == 0 ? 7 : 0;
    bool printable = url.size() <= 2048 && std::all_of(url.begin(), url.end(), [](unsigned char c) { return c > 0x20 && c < 0x7f; });
    size_t end = url.find_first_of("/?#", start);
    std::string host = start ? lower.substr(start, end == std::string::npos ? std::string::npos : end - start) : "";
    if (size_t at = host.rfind('@'); at != std::string::npos) {
        host = host.substr(at + 1); // (user@host: the host is what's asked about)
    }
    if (!start || !printable || host.empty()) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "not an http(s) link");
        return 2;
    }
    Mod& m = mod_of(L);
    if (!may_act_menu(m)) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "no click");
        return 2;
    }
    if (g_link_hosts.count(host)) {
        open_link(url);
    }
    else {
        g_link_ask = { m.name, url, host }; // (the newest asking replaces one not yet answered)
    }
    lua_pushboolean(L, 1);
    return 1;
}

// An old item submitted later in a sibling window would reclaim focus and cancel the move.
void Release_Previous_Item(lua_State* L)
{
    ImGuiContext& context = *GImGui;
    if (mod_of(L).keyboard_navigation && context.NavWindow && context.NavWindow != context.CurrentWindow &&
        context.NavWindow->RootWindow == context.CurrentWindow->RootWindow && !context.DragDropActive && !context.MovingWindow) {
        context.NavId = 0;
    }
}

int l_focus_next(lua_State* L)
{
    need_window(L);
    if (!(GImGui->CurrentItemFlags & ImGuiItemFlags_NoNav)) {
        Release_Previous_Item(L);
        ImGui::SetKeyboardFocusHere();
    }
    return 0;
}

int l_default_focus(lua_State* L)
{
    need_window(L);
    ImGuiContext& context = *GImGui;
    ImGuiWindow* window = context.CurrentWindow;
    if (context.CurrentItemFlags & ImGuiItemFlags_NoNav) {
        return 0;
    }
    const bool restore = context.NavWindow == window && !context.NavId && !context.NavMoveScoringItems && !window->Appearing;
    if ((restore || lua_toboolean(L, 1)) && context.LastItemData.ID && !overlay::Controller_Menu() && context.OpenPopupStack.empty() && !layout_mode()) {
        Release_Previous_Item(L);
        ImGui::FocusItem();
    }
    else {
        ImGui::SetItemDefaultFocus();
    }
    return 0;
}

int l_keyboard_bounds(lua_State* L)
{
#ifndef __EMSCRIPTEN__
    float x, y, width, height;
    if (SoftwareKeyboard::Bounds(x, y, width, height)) {
        lua_pushnumber(L, x);
        lua_pushnumber(L, y);
        lua_pushnumber(L, width);
        lua_pushnumber(L, height);
        lua_pushstring(L, SoftwareKeyboard::Modifier_Label());
        return 5;
    }
#endif
    return 0;
}

int l_keyboard_navigation(lua_State* L)
{
    mod_of(L).keyboard_navigation = lua_toboolean(L, 1);
    return 0;
}

bool Navigation_Focused()
{
    return ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput && GImGui->OpenPopupStack.empty();
}

int l_category_step(lua_State* L)
{
    need_window(L);
    int step = 0;
    if (Navigation_Focused()) {
        step = ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) - ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false);
        if (!step && mod_of(L).keyboard_navigation && !ImGui::GetIO().KeyMods) {
            step = ImGui::IsKeyPressed(ImGuiKey_E, false) - ImGui::IsKeyPressed(ImGuiKey_Q, false);
        }
        if (step) {
            input_clicked(L);
        }
    }
    lua_pushinteger(L, step);
    return 1;
}

int l_section_step(lua_State* L)
{
    need_window(L);
    int step = 0;
    ImGuiContext& context = *GImGui;
    if (Navigation_Focused() && mod_of(L).keyboard_navigation && !context.ActiveId) {
        if ((context.IO.KeyMods & ~ImGuiMod_Shift) == 0 && ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
            step = context.IO.KeyShift ? -1 : 1;
        }
        else if (lua_toboolean(L, 1) && context.NavMoveScoringItems && context.NavWindow && context.NavWindow->ParentWindow == context.CurrentWindow) {
            step = (context.NavMoveDir == ImGuiDir_Right) - (context.NavMoveDir == ImGuiDir_Left);
        }
        if (step) {
            ImGui::NavMoveRequestCancel();
        }
    }
    lua_pushinteger(L, step);
    return 1;
}

int l_secondary_action(lua_State* L)
{
    need_window(L);
    return ret_bool(L, Navigation_Focused() && mod_of(L).keyboard_navigation && !ImGui::GetIO().KeyMods && ImGui::IsKeyPressed(ImGuiKey_F, false));
}

int l_is_item_active(lua_State* L)
{
    need_window(L);
    return ret_bool(L, ImGui::IsItemActive());
}

int l_is_item_focused(lua_State* L)
{
    need_window(L);
    return ret_bool(L, ImGui::IsItemFocused());
}

int l_is_item_hovered(lua_State* L)
{
    need_window(L);
    return ret_bool(L, ImGui::IsItemHovered());
}

// ui.is_item_clicked([button]): button 0 left (the default), 1 right, 2 middle.
int l_is_item_clicked(lua_State* L)
{
    need_window(L);
    return clicked(L, ImGui::IsItemClicked(static_cast<int>(std::clamp<lua_Integer>(luaL_optinteger(L, 1, 0), 0, 4))));
}

int l_time(lua_State* L)
{
    lua_pushnumber(L, ImGui::GetTime());
    return 1;
}

// ui.clock() --> hour, minute, second, year, month, day: the computer's local time (request 57: a
// chat's timestamps; ui.time counts from the session's start). Read only: os isn't a mod's.
int l_clock(lua_State* L)
{
    std::tm t;
    if (!local_time(static_cast<long long>(std::time(nullptr)), &t)) {
        return 0;
    }
    lua_pushinteger(L, t.tm_hour);
    lua_pushinteger(L, t.tm_min);
    lua_pushinteger(L, t.tm_sec);
    lua_pushinteger(L, t.tm_year + 1900);
    lua_pushinteger(L, t.tm_mon + 1);
    lua_pushinteger(L, t.tm_mday);
    return 6;
}

int l_delta_time(lua_State* L)
{
    lua_pushnumber(L, ImGui::GetIO().DeltaTime);
    return 1;
}

// ui.rgba(r, g, b [, a]): 0-255 each, as a colour number.
int l_rgba(lua_State* L)
{
    auto c = [&](int i, lua_Integer def) { return static_cast<lua_Integer>(std::clamp<lua_Integer>(luaL_optinteger(L, i, def), 0, 255)); };
    lua_pushinteger(L, c(4, 255) << 24 | c(1, 0) << 16 | c(2, 0) << 8 | c(3, 0));
    return 1;
}

// ---- images ----

Image* image_of(lua_State* L, int i)
{
    Mod& m = mod_of(L);
    std::string name = luaL_checkstring(L, i);
    auto it = m.images.find(name);
    if (it == m.images.end()) {
        luaL_error(L, "no image \"%s\" (a PNG in the mod's ui folder, named from there: \"icons/hp.png\")", name.c_str());
    }
    Image& img = it->second;
    if (!img.tried) {
        img.tried = true;
        img.texture = overlay::make_texture(img.w, img.h, [&](uint32_t* output) {
            std::copy(img.rgba.begin(), img.rgba.end(), output);
        });
    }
    return &img;
}

#ifdef IMOQ_HAVE_ASSETS
// A CCS file's textures, decoded once for the pictures taken from it (the 19 menu portraits share
// one file, read and decoded for each before): the last few files kept, for every mod. Null when
// the file isn't there or doesn't decode.
std::shared_ptr<const std::vector<assets::CcsTexture>> ccs_textures_of(const std::string& path)
{
    using Textures = std::shared_ptr<const std::vector<assets::CcsTexture>>;
    static std::list<std::pair<std::string, Textures>> recent; // (most recent first; the render thread's)
    for (auto it = recent.begin(); it != recent.end(); ++it) {
        if (it->first == path) {
            recent.splice(recent.begin(), recent, it);
            return it->second;
        }
    }
    Textures textures;
    std::vector<uint8_t> bytes;
    if (ps2::cdvd_read_file(path, &bytes)) {
        if (bytes.size() > 2 && bytes[0] == 0x1f && bytes[1] == 0x8b) {
            bytes = assets::gunzip_bytes(bytes);
        }
        try {
            textures = std::make_shared<const std::vector<assets::CcsTexture>>(assets::ccs_textures(bytes));
        }
        catch (...) {
        }
    }
    recent.emplace_front(path, textures);
    if (recent.size() > 4) {
        recent.pop_back();
    }
    return textures;
}
#endif

// One of the game's pictures: a texture in one of its CCS files ("menu/XWIN_F00.CCS",
// "TEX_xwin_f00": a menu portrait), with its own palette, turned upright. Read once per mod and
// kept; an outline when the file or texture isn't there.
Image* game_image_of(lua_State* L, int fi, int ti)
{
    Mod& m = mod_of(L);
    std::string file = luaL_checkstring(L, fi), tex = luaL_checkstring(L, ti);
    // The party's heads (character.portrait while they're drawn: file "@head", texture its slot):
    // the renderer's picture of them, the slot's part of it given by the portrait's u0..v1.
    if (file == "@head") {
        static Image heads;
        heads.w = heads.h = 256;
        heads.texture = overlay::heads_texture();
        return &heads;
    }
    auto [entry, inserted] = m.game_images.try_emplace(file + "|" + tex);
    auto& img = entry->second;
#ifdef IMOQ_HAVE_ASSETS
    // A mod body's own portrait (character.portrait: file "@portrait", texture the body's place).
    if (file == "@portrait") {
        std::shared_ptr<const assets::BodyPortrait> theirs; // ("p7": another player's)
        const assets::BodyPortrait* p = nullptr;
        if (inserted && tex[0] == 'p') {
            theirs = online::looks::portrait(std::atoi(tex.c_str() + 1));
            p = theirs.get();
        }
        else if (inserted) {
            p = assets::mod_body_portrait(std::atoi(tex.c_str()));
        }
        if (p) {
            img.w = img.h = assets::BodyPortrait::kSize;
            const int size = assets::BodyPortrait::kSize * assets::BodyPortrait::kScale;
            img.texture = overlay::make_texture(size, size, [&](uint32_t* output) {
                for (int y = size - 1; y >= 0; --y) {
                    output = std::transform(p->large->data() + y * size, p->large->data() + (y + 1) * size, output,
                        [](uint32_t c) { return (c & 0x00ffffffu) | (std::min(255u, (c >> 24) * 2) << 24); });
                }
            });
        }
        return &img;
    }
#endif
    if (!inserted && (!img.Pending || !gs::texrep::ready(img.Pending))) {
        return &img;
    }
#ifdef IMOQ_HAVE_ASSETS
    img.Pending = 0;
    std::string path = file;
    std::replace(path.begin(), path.end(), '\\', '/');
    if (squash(path.substr(0, 5).c_str()) != "data/") {
        path = "DATA/" + path;
    }
    if (auto textures = ccs_textures_of(path)) {
        for (const assets::CcsTexture& t : *textures) {
            if (squash(t.name.c_str()) != squash(tex.c_str()) || t.w <= 0 || t.h <= 0) {
                continue;
            }
            gs::texrep::Replacement image;
            if (PC_VkActive() && gs::texrep::active()) {
                const auto key = gs::texdump::key(t.bits, t.w, t.h, t.indices.data());
                image = gs::texrep::lookup(key, t.w, t.h, t.bits, t.indices.data(), t.palette.data());
                if (image.Pending) {
                    img.Pending = image.Id;
                }
                if (img.texture && !image.Pixels) {
                    break;
                }
            }
            // Lua sizes and crop coordinates stay in original pixels.
            img.w = t.w;
            img.h = t.h;
            const int width = t.w * image.Scale;
            const int height = t.h * image.Scale;
            auto rgba = [](uint32_t color) {
                return (color & 0x00ffffffu) | (std::min(255u, (color >> 24) * 2) << 24);
            };
            auto write = [&](uint32_t* output) {
                for (int y = height - 1; y >= 0; --y) {
                    if (image.Pixels) {
                        const auto* input = image.Pixels->data() + y * width;
                        std::transform(input, input + width, output, rgba);
                    }
                    else {
                        const auto* indices = t.indices.data() + y * width;
                        std::transform(indices, indices + width, output, [&](uint8_t index) {
                            return rgba(t.palette[index]);
                        });
                    }
                    output += width;
                }
            };
            if (auto texture = overlay::make_texture(width, height, write)) {
                img.Original = img.texture;
                img.texture = texture;
            }
            break;
        }
    }
#endif
    return &img;
}

// ui.game_image(file, texture [, width, height, tint, u0, v0, u1, v1]): one of the game's
// textures, as above (a menu portrait's face: u 0-0.68, v 0-0.75 of its 128x128).
int l_game_image(lua_State* L)
{
    need_window(L);
    Image* img = game_image_of(L, 1, 2);
    ImVec2 size(optnum(L, 3, img->w > 0 ? static_cast<float>(img->w) : 32.0f), optnum(L, 4, img->h > 0 ? static_cast<float>(img->h) : 32.0f));
    if (img->texture) {
        ImVec2 uv0, uv1;
        uv_args(L, 6, &uv0, &uv1);
        ImGui::ImageWithBg(static_cast<ImTextureID>(img->texture), size, uv0, uv1, ImVec4(0, 0, 0, 0), color4(optcolor(L, 5, IM_COL32_WHITE))); // (ImGui 1.92: the tint is ImageWithBg's)
    }
    else {
        ImGui::Dummy(size);
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(255, 255, 255, 96));
    }
    return 0;
}

// ui.map_image(width, height [, tint, u0, v0, u1, v1]) --> bool: the game's minimap as it draws it
// (the Vulkan renderer's picture of the map layer, square: the map's rectangle on the screen), also
// while hud.hide("minimap") keeps the game's own off the screen. false (an outlined space) when
// there's none: another renderer, or no map now.
int l_map_image(lua_State* L)
{
    need_window(L);
    ImVec2 size(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_checknumber(L, 2)));
    unsigned long long t = overlay::map_texture();
    if (t) {
        ImVec2 uv0, uv1;
        uv_args(L, 4, &uv0, &uv1);
        ImGui::ImageWithBg(static_cast<ImTextureID>(t), size, uv0, uv1, ImVec4(0, 0, 0, 0), color4(optcolor(L, 3, IM_COL32_WHITE)));
    }
    else {
        ImGui::Dummy(size);
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(255, 255, 255, 96));
    }
    lua_pushboolean(L, t);
    return 1;
}

// ui.game_image_size(file, texture): its width and height (0, 0 when it isn't there).
int l_game_image_size(lua_State* L)
{
    Image* img = game_image_of(L, 1, 2);
    lua_pushinteger(L, img->w);
    lua_pushinteger(L, img->h);
    return 2;
}

// ui.image_size(name): its width and height in pixels.
int l_image_size(lua_State* L)
{
    Image* img = image_of(L, 1);
    lua_pushinteger(L, img->w);
    lua_pushinteger(L, img->h);
    return 2;
}

// ui.image(name [, width, height, tint, u0, v0, u1, v1]): one of the mod's PNGs (its own size by
// default; a part of it with texture coordinates).
int l_image(lua_State* L)
{
    need_window(L);
    Image* img = image_of(L, 1);
    ImVec2 size(optnum(L, 2, static_cast<float>(img->w)), optnum(L, 3, static_cast<float>(img->h)));
    if (img->texture) {
        ImVec2 uv0, uv1;
        uv_args(L, 5, &uv0, &uv1);
        ImGui::ImageWithBg(static_cast<ImTextureID>(img->texture), size, uv0, uv1, ImVec4(0, 0, 0, 0), color4(optcolor(L, 4, IM_COL32_WHITE))); // (ImGui 1.92: the tint is ImageWithBg's)
    }
    else {
        ImGui::Dummy(size); // (no overlay to make it in: its place, outlined)
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), IM_COL32(255, 255, 255, 96));
    }
    return 0;
}

// ---- draw lists ----

// ui.draw_list(layer): "window" (the current window's), "foreground" (over every window) or
// "background" (under every window, over the game). Returns a list whose methods draw.
ImDrawList* list_of(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_getfield(L, 1, "_layer");
    int layer = static_cast<int>(lua_tointeger(L, -1));
    lua_pop(L, 1);
    if (layer == 0) {
        need_window(L);
        return ImGui::GetWindowDrawList();
    }
    return layer == 1 ? ImGui::GetForegroundDrawList() : ImGui::GetBackgroundDrawList();
}

ImVec2 v2(lua_State* L, int i)
{
    return ImVec2(num(L, i), num(L, i + 1));
}



// :rect(x1, y1, x2, y2, color [, rounding, thickness])
int d_rect(lua_State* L)
{
    list_of(L)->AddRect(v2(L, 2), v2(L, 4), color_arg(L, 6), optnum(L, 7, 0), 0, optnum(L, 8, 1));
    return 0;
}

// :rect_filled(x1, y1, x2, y2, color [, rounding])
int d_rect_filled(lua_State* L)
{
    list_of(L)->AddRectFilled(v2(L, 2), v2(L, 4), color_arg(L, 6), optnum(L, 7, 0));
    return 0;
}

// :rect_gradient(x1, y1, x2, y2, top left, top right, bottom right, bottom left)
int d_rect_gradient(lua_State* L)
{
    list_of(L)->AddRectFilledMultiColor(v2(L, 2), v2(L, 4), color_arg(L, 6), color_arg(L, 7), color_arg(L, 8), color_arg(L, 9));
    return 0;
}

// :line(x1, y1, x2, y2, color [, thickness])
int d_line(lua_State* L)
{
    list_of(L)->AddLine(v2(L, 2), v2(L, 4), color_arg(L, 6), optnum(L, 7, 1));
    return 0;
}

// :circle(x, y, radius, color [, thickness, segments]) and :circle_filled(x, y, radius, color [, segments])
int d_circle(lua_State* L)
{
    list_of(L)->AddCircle(v2(L, 2), num(L, 4), color_arg(L, 5), static_cast<int>(luaL_optinteger(L, 7, 0)), optnum(L, 6, 1));
    return 0;
}

int d_circle_filled(lua_State* L)
{
    list_of(L)->AddCircleFilled(v2(L, 2), num(L, 4), color_arg(L, 5), static_cast<int>(luaL_optinteger(L, 6, 0)));
    return 0;
}

// :triangle_filled(x1, y1, x2, y2, x3, y3, color)
int d_triangle_filled(lua_State* L)
{
    list_of(L)->AddTriangleFilled(v2(L, 2), v2(L, 4), v2(L, 6), color_arg(L, 8));
    return 0;
}

std::vector<ImVec2> points(lua_State* L, int i)
{
    luaL_checktype(L, i, LUA_TTABLE);
    std::vector<ImVec2> pts;
    int n = static_cast<int>(lua_rawlen(L, i));
    for (int k = 1; k + 1 <= std::min(n, 2048); k += 2) {
        lua_rawgeti(L, i, k);
        lua_rawgeti(L, i, k + 1);
        pts.emplace_back(static_cast<float>(luaL_checknumber(L, -2)), static_cast<float>(luaL_checknumber(L, -1)));
        lua_pop(L, 2);
    }
    return pts;
}

// :poly({ x1, y1, x2, y2, ... }, color [, closed, thickness])
int d_poly(lua_State* L)
{
    std::vector<ImVec2> pts = points(L, 2);
    if (pts.size() >= 2) {
        list_of(L)->AddPolyline(pts.data(), static_cast<int>(pts.size()), color_arg(L, 3), lua_toboolean(L, 4) ? ImDrawFlags_Closed : 0, optnum(L, 5, 1));
    }
    return 0;
}

// :poly_filled({ x1, y1, ... }, color): a convex polygon.
int d_poly_filled(lua_State* L)
{
    std::vector<ImVec2> pts = points(L, 2);
    if (pts.size() >= 3) {
        list_of(L)->AddConvexPolyFilled(pts.data(), static_cast<int>(pts.size()), color_arg(L, 3));
    }
    return 0;
}

// :text(x, y, color, text [, size])
int d_text(lua_State* L)
{
    ImDrawList* dl = list_of(L);
    const char* t = luaL_checkstring(L, 5);
    if (lua_isnoneornil(L, 6)) {
        dl->AddText(v2(L, 2), color_arg(L, 4), t);
    }
    else {
        dl->AddText(ImGui::GetFont(), std::clamp(num(L, 6), 4.0f, 256.0f), v2(L, 2), color_arg(L, 4), t);
    }
    return 0;
}

// :image(name, x1, y1, x2, y2 [, tint, u0, v0, u1, v1])
int d_image(lua_State* L)
{
    ImDrawList* dl = list_of(L);
    Image* img = image_of(L, 2);
    if (img->texture) {
        ImVec2 uv0, uv1;
        uv_args(L, 8, &uv0, &uv1);
        dl->AddImage(static_cast<ImTextureID>(img->texture), v2(L, 3), v2(L, 5), uv0, uv1, optcolor(L, 7, IM_COL32_WHITE));
    }
    else {
        dl->AddRect(v2(L, 3), v2(L, 5), IM_COL32(255, 255, 255, 96));
    }
    return 0;
}

// :game_image(file, texture, x1, y1, x2, y2 [, tint, u0, v0, u1, v1])
int d_game_image(lua_State* L)
{
    ImDrawList* dl = list_of(L);
    Image* img = game_image_of(L, 2, 3);
    if (img->texture) {
        ImVec2 uv0, uv1;
        uv_args(L, 9, &uv0, &uv1);
        dl->AddImage(static_cast<ImTextureID>(img->texture), v2(L, 4), v2(L, 6), uv0, uv1, optcolor(L, 8, IM_COL32_WHITE));
    }
    else {
        dl->AddRect(v2(L, 4), v2(L, 6), IM_COL32(255, 255, 255, 96));
    }
    return 0;
}

// draw_list:map_image(x1, y1, x2, y2 [, tint, u0, v0, u1, v1]) --> bool: as ui.map_image.
int d_map_image(lua_State* L)
{
    ImDrawList* dl = list_of(L);
    unsigned long long t = overlay::map_texture();
    if (t) {
        ImVec2 uv0, uv1;
        uv_args(L, 7, &uv0, &uv1);
        dl->AddImage(static_cast<ImTextureID>(t), v2(L, 2), v2(L, 4), uv0, uv1, optcolor(L, 6, IM_COL32_WHITE));
    }
    lua_pushboolean(L, t);
    return 1;
}

int l_draw_list(lua_State* L)
{
    const char* layer = luaL_optstring(L, 1, "window");
    int n = std::strcmp(layer, "window") == 0 ? 0 : std::strcmp(layer, "foreground") == 0 ? 1 : std::strcmp(layer, "background") == 0 ? 2 : -1;
    if (n < 0) {
        return luaL_error(L, "no draw list \"%s\" (window, foreground, background)", layer);
    }
    if (n == 0) {
        need_window(L);
    }
    // One table per layer, kept in the registry (a mod may ask for one per shape: no garbage made).
    static const char* keys[] = { "imoq.draw_list.window", "imoq.draw_list.foreground", "imoq.draw_list.background" };
    if (lua_getfield(L, LUA_REGISTRYINDEX, keys[n]) == LUA_TTABLE) {
        return 1;
    }
    lua_pop(L, 1);
    lua_createtable(L, 0, 1);
    lua_pushinteger(L, n);
    lua_setfield(L, -2, "_layer");
    luaL_setmetatable(L, "ui.draw_list");
    lua_pushvalue(L, -1);
    lua_setfield(L, LUA_REGISTRYINDEX, keys[n]);
    return 1;
}

} // namespace

void open_imgui(lua_State* L)
{
    static const luaL_Reg ui[] = {
        { "begin_window", l_begin_window },
        { "end_window", l_end_window },
        { "layout_mode", l_layout_mode },
        { "set_layout_mode", l_set_layout_mode },
        { "clear_layout", l_clear_layout },
        { "layout_scale", l_layout_scale },
        { "set_layout_scale", l_set_layout_scale },
        { "begin_context", l_begin_context },
        { "end_context", l_end_context },
        { "begin_menu", l_begin_menu },
        { "end_menu", l_end_menu },
        { "menu_item", l_menu_item },
        { "begin_menu_bar", l_begin_menu_bar },
        { "end_menu_bar", l_end_menu_bar },
        { "set_next_window_pos", l_set_next_window_pos },
        { "set_next_window_size", l_set_next_window_size },
        { "set_next_window_bg_alpha", l_set_next_window_bg_alpha },
        { "window_pos", l_window_pos },
        { "window_size", l_window_size },
        { "drag_header", l_drag_header },
        { "is_window_hovered", l_is_window_hovered },
        { "set_window_font_scale", l_set_window_font_scale },
        { "begin_child", l_begin_child },
        { "begin_list", l_begin_list },
        { "end_child", l_end_child },
        { "follow_end", l_follow_end },
        { "begin_group", l_begin_group },
        { "end_group", l_end_group },
        { "text", l_text },
        { "text_colored", l_text_colored },
        { "text_disabled", l_text_disabled },
        { "text_wrapped", l_text_wrapped },
        { "bullet_text", l_bullet_text },
        { "text_size", l_text_size },
        { "push_text_wrap", l_push_text_wrap },
        { "pop_text_wrap", l_pop_text_wrap },
        { "button", l_button },
        { "small_button", l_small_button },
        { "invisible_button", l_invisible_button },
        { "checkbox", l_checkbox },
        { "radio_button", l_radio_button },
        { "slider", l_slider },
        { "slider_int", l_slider_int },
        { "drag", l_drag },
        { "input_text", l_input_text },
        { "color_edit", l_color_edit },
        { "combo", l_combo },
        { "selectable", l_selectable },
        { "progress", l_progress },
        { "collapsing_header", l_collapsing_header },
        { "tree_node", l_tree_node },
        { "tree_pop", l_tree_pop },
        { "tooltip", l_tooltip },
        { "begin_tooltip", l_begin_tooltip },
        { "end_tooltip", l_end_tooltip },
        { "begin_table", l_begin_table },
        { "end_table", l_end_table },
        { "table_setup_column", l_table_setup_column },
        { "table_headers_row", l_table_headers_row },
        { "table_next_row", l_table_next_row },
        { "table_next_column", l_table_next_column },
        { "same_line", l_same_line },
        { "separator", l_separator },
        { "new_line", l_new_line },
        { "spacing", l_spacing },
        { "dummy", l_dummy },
        { "indent", l_indent },
        { "unindent", l_unindent },
        { "set_next_item_width", l_set_next_item_width },
        { "set_cursor_pos", l_set_cursor_pos },
        { "cursor_pos", l_cursor_pos },
        { "cursor_screen_pos", l_cursor_screen_pos },
        { "content_region_avail", l_content_region_avail },
        { "push_style_color", l_push_style_color },
        { "pop_style_color", l_pop_style_color },
        { "push_style_var", l_push_style_var },
        { "pop_style_var", l_pop_style_var },
        { "push_id", l_push_id },
        { "pop_id", l_pop_id },
        { "push_item_width", l_push_item_width },
        { "pop_item_width", l_pop_item_width },
        { "scale", l_scale },
        { "font_size", l_font_size },
        { "display_size", l_display_size },
        { "mouse_pos", l_mouse_pos },
        { "mouse_wheel", l_mouse_wheel },
        { "set_clipboard", l_set_clipboard },
        { "open_url", l_open_url },
        { "is_item_hovered", l_is_item_hovered },
        { "is_item_active", l_is_item_active },
        { "focus_next", l_focus_next },
        { "default_focus", l_default_focus },
        { "keyboard_bounds", l_keyboard_bounds },
        { "keyboard_navigation", l_keyboard_navigation },
        { "section_step", l_section_step },
        { "secondary_action", l_secondary_action },
        { "category_step", l_category_step },
        { "is_item_focused", l_is_item_focused },
        { "is_item_clicked", l_is_item_clicked },
        { "time", l_time },
        { "clock", l_clock },
        { "delta_time", l_delta_time },
        { "rgba", l_rgba },
        { "image", l_image },
        { "image_size", l_image_size },
        { "begin_drag_source", l_begin_drag_source },
        { "end_drag_source", l_end_drag_source },
        { "set_drag_payload", l_set_drag_payload },
        { "begin_drop_target", l_begin_drop_target },
        { "end_drop_target", l_end_drop_target },
        { "accept_drop", l_accept_drop },
        { "drag_payload", l_drag_payload },
        { "fonts", l_fonts },
        { "push_font", l_push_font },
        { "pop_font", l_pop_font },
        { "game_image", l_game_image },
        { "map_image", l_map_image },
        { "game_image_size", l_game_image_size },
        { "draw_list", l_draw_list },
        { nullptr, nullptr },
    };
    luaL_newlib(L, ui);
    lua_setglobal(L, "ui");
    static const luaL_Reg dl[] = {
        { "rect", d_rect },
        { "rect_filled", d_rect_filled },
        { "rect_gradient", d_rect_gradient },
        { "line", d_line },
        { "circle", d_circle },
        { "circle_filled", d_circle_filled },
        { "triangle_filled", d_triangle_filled },
        { "poly", d_poly },
        { "poly_filled", d_poly_filled },
        { "text", d_text },
        { "image", d_image },
        { "game_image", d_game_image },
        { "map_image", d_map_image },
        { nullptr, nullptr },
    };
    luaL_newmetatable(L, "ui.draw_list");
    luaL_newlib(L, dl);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
}

// ---- images ----

bool font_file(const std::string& b)
{
    if (b.size() < 12) {
        return false;
    }
    std::string tag = b.substr(0, 4);
    return tag == std::string("\0\1\0\0", 4) || tag == "OTTO" || tag == "true" || tag == "ttcf";
}

void free_fonts(Mod& m)
{
    unsigned gen = overlay::fonts_generation();
    for (auto& [name, f] : m.fonts) {
        if (f.font && f.gen == gen && ImGui::GetCurrentContext()) {
            ImGui::GetIO().Fonts->RemoveFont(f.font);
        }
        f.font = nullptr;
    }
}

void free_images(Mod& m)
{
    std::vector<unsigned long long> ids;
    for (auto& [name, img] : m.images) {
        if (img.texture) {
            ids.push_back(img.texture);
            img.texture = 0;
        }
        img.tried = false;
    }
    for (auto& [name, img] : m.game_images) {
        if (img.Original) {
            ids.push_back(img.Original);
        }
        if (img.texture) {
            ids.push_back(img.texture);
        }
    }
    m.game_images.clear();
    if (!ids.empty()) {
        overlay::free_textures(ids.data(), static_cast<int>(ids.size()));
    }
}

bool decode_png(const std::string& bytes, int* width, int* height, std::vector<uint32_t>* rgba, std::string* why)
{
    ps2::PngImage image;
    if (!image.Decode(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), 4096, ps2::PngImage::Mode::Color, *why)) {
        return false;
    }
    *width = static_cast<int>(image.Width);
    *height = static_cast<int>(image.Height);
    *rgba = std::move(image.Pixels);
    return true;
}

// The overlay's question for a mod's ui.open_url to a site not yet let open: its own window, so a mod
// can't answer it.
void draw_link_confirm()
{
    if (g_link_ask.url.empty()) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.4f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowFocus();
    if (ImGui::Begin("Open a link?##ui-mods-link", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::Text("The mod \"%s\" wants to open a page on", g_link_ask.mod.c_str());
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", g_link_ask.host.c_str());
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 32.0f);
        ImGui::TextDisabled("%s", g_link_ask.url.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("Open")) {
            g_link_hosts.insert(g_link_ask.host); // (asked once a run for each site)
            open_link(g_link_ask.url);
            g_link_ask = {};
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            g_link_ask = {};
        }
    }
    ImGui::End();
}

void links_test(std::vector<std::string>* out)
{
    g_link_test = out;
    g_link_hosts.clear();
    g_link_ask = {};
}

} // namespace host::ui_mods

