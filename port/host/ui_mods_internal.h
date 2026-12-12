// Inside the UI mods runtime (ui_mods.cpp): a mod's state, shared with the API's parts
// (ui_mods_imgui.cpp: the ImGui binding).
#pragma once

#include <ctime>
#include "host/aura.h"
#include "ps2/actions.h"
#include "ps2/ui_state_host.h"

#include <imgui.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
}

namespace host::ui_mods {

// What a call opened and has to close: ImGui requires each Begin to have its End and each Push its
// Pop, in order. A mod's call leaves this stack as it found it: what it left open is closed after
// it (unwind), in reverse.
enum class Scope { Window, Child, Group, Table, Tree, Tooltip, StyleColor, StyleVar, Id, ItemWidth, TextWrap, Menu, MenuBar, Context, Font, DragSource, DropTarget };

// One of a mod's images (ui/**/*.png): its pixels, and the overlay's texture once made.
struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> rgba; // R, G, B, A bytes in memory order
    uint64_t texture = 0;       // (0: not made yet, or can't be: drawn as an outline)
    bool tried = false;
};

struct GameImage : Image {
    uint64_t Pending = 0;
    uint64_t Original = 0; // Still referenced by draw lists when a replacement arrives.
};

// One of a mod's fonts (ui/**/*.ttf, *.otf): its file, and the overlay's font once added (again
// after the atlas is rebuilt: gen).
struct ModFont {
    std::string bytes;
    ImFont* font = nullptr;
    unsigned gen = 0;
};

// Where the player put one of a mod's windows (layout mode): fractions of the window it's in, and
// its size over the UI scale.
struct Layout {
    float x = -1, y = 0, w = 0, h = 0; // x < 0 keeps the mod's anchor
    float scale = 1; // the player's scale for it (the wheel in layout mode: ui.layout_scale)
};

// A hotkey a mod registered (input.bind: ui_mods_hotkeys.cpp): sc 0 when it has no key (cleared,
// or the key it wanted is taken: clash says by what).
struct Hotkey {
    std::string id, name, deflt;
    int sc = 0, mods = 0;
    std::string clash;
};

struct PadChord {
    uint16_t modifier, button;
    std::string id, double_id;
    int double_ms;
    bool reverse = false;
};

struct Mod {
    std::string name;
    int files = 0;
    lua_State* L = nullptr;
    size_t bytes = 0;
    long long left = 0;
    std::vector<std::pair<std::string, int>> handlers; // event, function ref (registration order)
    bool frame_stopped = false;                         // an error in a frame handler (until a reload)
    std::string error;                                  // the last error
    std::vector<Scope> scopes;                          // this call's (see Scope)
    size_t base = 0;                                    // scopes the runtime opened (its settings window): not the mod's to close
    std::map<std::string, Image> images;                // by path below ui/ ("icons/hp.png")
    std::map<std::string, GameImage> game_images;       // by "file|texture" (ui.game_image)
    std::map<std::string, ModFont> fonts;               // by path below ui/ ("fonts/x.ttf")
    unsigned hud_hidden = 0;                            // the game's HUD parts it hides (pc_hud.h bits)
    unsigned long long effects_hidden = 0;              // kinds of effects on characters it hides, on everyone (a bit per kind)
    unsigned long long effects_hidden_party = 0;        // the same, on the party only
    std::map<std::string, Layout> layout;               // by window title (layout mode)
    std::string settings_saved;                         // what its settings file holds
    std::string settings_seen;                          // its settings at the last check (written once they stop changing)
    std::string savedata_alias;                         // same mod packaged as a folder or zip
    std::string savedata_pushed;                        // its savedata as last handed to the save (ps2/savedata.h)
    unsigned savedata_quiet = 0;                        // checks to skip (a savedata too large to keep: looked at less often)
    aura::Page* native_menu = nullptr;
    bool settings_open = false;                         // its settings window is open
    bool menu_stopped = false;                          // an error in its on("menu_bar") handler (until a reload)
    std::vector<int> protected_items;                   // category << 16 | id
    ps2::MenuMask menus_replaced;                       // menu types it draws itself (menu.replace)
    int loot_auto = 0;                                  // game.loot_auto (request 66): 1 need, 2 greed, 3 pass, 0 off
    std::vector<std::string> menus_claimed;             // menu ids whose button it takes (menu.claim)
    bool gesture = false;                               // the player clicked one of its widgets in this call (input.press may act)
    std::vector<Hotkey> hotkeys;                        // input.bind's
    std::vector<PadChord> pad_chords;                   // renewed by the frame handler
    bool in_frame = false;
    bool navigating = false;
    bool keyboard_navigation = false;
    bool scrollable = false;
    float scroll = 0;
    bool focused = false;
    bool gesture_next = false;                          // the next call is the player's action (a hotkey)
};

const std::vector<std::unique_ptr<Mod>>& mods_loaded();

Mod& mod_of(lua_State* L);
void say(const Mod& m, const std::string& line); // a line in the log, with the mod's name

// Scopes: open one; close one (an error unless the newest is of that kind); close what a call left
// (down to m.base).
void scope_open(Mod& m, Scope s);
void scope_close(lua_State* L, Scope s, const char* what);
void unwind(Mod& m);
// The call is inside a window (or a child of one): an error otherwise.
void need_window(lua_State* L);
// Inside a table: an error otherwise.
void need_table(lua_State* L);
// Inside a menu (begin_menu, the runtime's menu for on("menu_bar")) or a window's menu bar.
void need_menu(lua_State* L);

// The ImGui binding: the global `ui` table.
void open_imgui(lua_State* L);

// Actions (ui_mods_input.cpp): the global `input` table; the snapshot it acts by (null: none);
// a click on a mod's widget (what lets it press).
void open_input(lua_State* L);
// The game's menus (ui_mods_menu.cpp): the global `menu`; the snapshot it reads (null: none).
void open_menu(lua_State* L);
void menu_set_state(const imoq_ui_state* s);
void push_key_items_options(lua_State* L, const imoq_ui_state& s); // game.key_items, game.options (ui_mods_menu.cpp)
int l_gate_status(lua_State* L); // game.gate_status (ui_mods_menu.cpp: it resolves words as menu.act("gate") does)
int l_gate_find(lua_State* L);   // game.gate_find (ui_mods_menu.cpp)
// Whether the open menu is one a mod that draws replaced (frame(): published to the game).
bool publish_replacements(ps2::MenuMask hidden);
bool may_act_menu(Mod& m); // menu.close: the player's click (as input.press)
void menu_close_request();
void personal_open_request(); // menu.open("personal")
// menu.act's results from the game since the last call (on("menu_act"), to the mod that asked);
// tests: actions queued into a vector instead, and results given by hand.
struct MenuActResult {
    std::string mod, action;
    bool ok = false;
    std::string reason;
};
std::vector<MenuActResult> menu_act_new_results();
void menu_act_test(std::vector<imoq_ui_action>* queued);
void publish_protected(); // (ui_mods.cpp: the mods' locked items, to the game)
void loot_auto_frame(); // (ui_mods.cpp, each frame: game.loot_auto's answers to new loot rolls)
// The answers to Kite's party invitations since the last call (on("party_invite"); online builds).
struct InviteAnswer {
    int peer = -1;
    std::string name;
    bool accepted = false;
    std::string reason; // "declined", "party full" (it filled up meanwhile), "left" (the session)
};
std::vector<InviteAnswer> invite_answers();
// The same for the trades Kite asked for (on("trade_request"), request 65): "declined", "busy", "left".
std::vector<InviteAnswer> trade_answers();
// The self-test: dialog.next/choose's requests (-1 OK, 0/1 a choice) go here instead of the game.
void dialog_test(std::vector<int>* asked);
// The self-test: the registration screen's actions ("kind:text") go here instead of the game.
void name_test(std::vector<std::string>* asked);
// ui.open_url's question (the overlay's own window), drawn after the mods each frame; the self-test's
// record of the links that would open and the text that would go on the clipboard.
void draw_link_confirm();
void links_test(std::vector<std::string>* out);

void menu_act_test_result(const imoq_ui_action& a);
// Online chat (ui_mods_chat.cpp; the online branch's): the global `chat`; its new lines as
// on("chat") events, each frame.
void open_chat(lua_State* L);
struct ChatEvent {
    unsigned seq = 0;
    std::string name, text;
    bool self = false;
    bool tell = false; // a private line: from name to us, or from us (self) to `to`
    std::string to;
    std::string channel = "all"; // "all", "party", "tell" (request 42)
    int staff = 0; // an mmo server's staff: 1 moderator, 2 game master, 3 admin
    long long when = 0; // when it came in, the computer's clock (seconds since 1970; 0: not known)
};
// The computer's local time of `when` (seconds since 1970): ui.clock, chat lines' time (request 57).
bool local_time(long long when, std::tm* out);
std::vector<ChatEvent> chat_new_lines(); // since the last call (none off the online branch)
void push_chat_line(lua_State* L, const ChatEvent& e);
const char* staff_name(int staff); // "moderator", "gm", "admin" (1 to 3), ""
void input_set_state(const imoq_ui_state* s);
void input_clicked(lua_State* L);
void input_test_presses(std::vector<unsigned>* presses); // (tests: presses go here, not to the pad)

// PNG (non-interlaced; grey, grey + alpha, RGB, RGBA of 8 bits, indexed of 1-8 bits with its PLTE
// and tRNS) into R, G, B, A bytes.
bool decode_png(const std::string& bytes, int* w, int* h, std::vector<uint32_t>* rgba, std::string* why);

// The overlay's textures for mods' images (made when first drawn; all freed at a reload), and
// their fonts (added when first used; removed at a reload).
void free_images(Mod& m);
void free_fonts(Mod& m);
// A font file's first bytes are a TrueType or OpenType font's.
bool font_file(const std::string& bytes);

// The `game` table (ui_mods_game.cpp) from the snapshot (null: none yet), and a place as a table
// (for on("area")).
void set_game_table(lua_State* L, const imoq_ui_state* s);
void push_place(lua_State* L, const imoq_ui_state& s);
// ui.world_to_screen (ui_mods_game.cpp) and the snapshot's camera it uses.
int l_world_to_screen(lua_State* L);
void world_set_state(const imoq_ui_state* s);
// Tests: game.actions' list from these (null: the game's own).
void set_test_actions(const imoq_action_entry* e, int n);
bool action_usable(int kind, int id); // input.use_skill / use_item (ui_mods_game.cpp)

// Hotkeys (ui_mods_hotkeys.cpp): input.bind and input.hotkey; the presses since the last call, as
// (mod, id).
void open_hotkeys(lua_State* L);
void queue_hotkey(const Mod& mod, const std::string& id);
bool navigation_cancel();
bool Aura_Key(int sc, bool repeat);
std::vector<std::pair<std::string, std::string>> hotkeys_pressed();
void hotkeys_test_dir(const std::string& dir);
void hotkeys_test_capture(const std::string& mod, const std::string& id); // (the Mods window's rebinding, begun)

// Settings and layouts (ui_mods_settings.cpp): the settings table, loaded; saved when changed.
void settings_open_api(Mod& m);
void settings_save(Mod& m, bool now = false); // (now: unloading; else written once unchanged for a check)
void savedata_open_api(Mod& m); // its savedata table: the loaded save's
bool savedata_take();           // each frame: a save loaded since (its file parsed)
void savedata_reset(Mod& m);    // ... then each mod's table is that save's
void savedata_push(Mod& m, bool now = false);     // a mod's changes to the store
void settings_test_dir(const std::string& dir);
bool layout_mode();
void layout_toggle();
ImVec2 Clamp_Position(ImVec2 position, ImVec2 size);
bool layout_dragging(const std::string& id);
void layout_before(const Mod& m, const std::string& title, bool sized, bool dragging, ImVec2 auto_size, const char* avoid);
void layout_after(Mod& m, const std::string& title, bool sized, bool dragging);
void layout_reset(Mod& m);
void layout_forget(Mod& m, const std::string& title); // ui.clear_layout
float layout_scale(const Mod& m, const std::string& title); // ui.layout_scale
bool draw_layout_panel(); // true: "Reset all" was clicked

} // namespace host::ui_mods
