// Inside the UI mods runtime (ui_mods.cpp): a mod's state, shared with the API's parts
// (ui_mods_imgui.cpp: the ImGui binding).
#pragma once

#include "ps2/ui_state.h"

#include <imgui.h>

#include <cstdint>
#include <map>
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
enum class Scope { Window, Child, Group, Table, Tree, Tooltip, StyleColor, StyleVar, Id, ItemWidth, TextWrap };

// One of a mod's images (ui/**/*.png): its pixels, and the overlay's texture once made.
struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> rgba; // R, G, B, A bytes in memory order
    uint64_t texture = 0;       // (0: not made yet, or can't be: drawn as an outline)
    bool tried = false;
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
    std::map<std::string, Image> images;                // by path below ui/ ("icons/hp.png")
    std::map<std::string, Image> game_images;           // by "file|texture" (ui.game_image)
    unsigned hud_hidden = 0;                            // the game's HUD parts it hides (pc_hud.h bits)
};

Mod& mod_of(lua_State* L);

// Scopes: open one; close one (an error unless the newest is of that kind); close what a call left.
void scope_open(Mod& m, Scope s);
void scope_close(lua_State* L, Scope s, const char* what);
void unwind(Mod& m);
// The call is inside a window (or a child of one): an error otherwise.
void need_window(lua_State* L);
// Inside a table: an error otherwise.
void need_table(lua_State* L);

// The ImGui binding: the global `ui` table.
void open_imgui(lua_State* L);

// PNG (non-interlaced; grey, grey + alpha, RGB, RGBA of 8 bits, indexed of 1-8 bits with its PLTE
// and tRNS) into R, G, B, A bytes.
bool decode_png(const std::string& bytes, int* w, int* h, std::vector<uint32_t>* rgba, std::string* why);

// The overlay's textures for mods' images (made when first drawn; all freed at a reload).
void free_images(Mod& m);

// The `game` table (ui_mods_game.cpp) from the snapshot (null: none yet), and a place as a table
// (for on("area")).
void set_game_table(lua_State* L, const imoq_ui_state* s);
void push_place(lua_State* L, const imoq_ui_state& s);

} // namespace host::ui_mods
