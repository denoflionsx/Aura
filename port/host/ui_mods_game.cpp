// UI mods' `game` table (milestone 3 of docs/ui-mods.md): the snapshot the game filled at its last
// buffer swap (port/ps2/ui_state.h), as plain Lua tables made afresh each frame, so a mod can't
// change what another reads, and nothing it does reaches the game.
#include "host/ui_mods_internal.h"

#include "host/debug_overlay.h"
#include "host/host.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace host::ui_mods {

namespace {

// ccCondition's fields, in order (ui_state.h): each a time left as the game counts it.
const char* const kConditions[IMOQ_UI_CONDITIONS] = { "dead", "hold", "drain_hp", "drain_sp", "critical", "dying", "invincible", "regen_sp", "curse", "sleep",
    "confusion", "charm", "regen_hp", "poison", "paralysis", "speed" };
const char* const kJobs[6] = { "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster" };

void set_num(lua_State* L, const char* k, double v)
{
    lua_pushnumber(L, v);
    lua_setfield(L, -2, k);
}

void set_int(lua_State* L, const char* k, lua_Integer v)
{
    lua_pushinteger(L, v);
    lua_setfield(L, -2, k);
}

void set_str(lua_State* L, const char* k, const char* v)
{
    lua_pushstring(L, v);
    lua_setfield(L, -2, k);
}

void set_bool(lua_State* L, const char* k, bool v)
{
    lua_pushboolean(L, v);
    lua_setfield(L, -2, k);
}

void push_vec(lua_State* L, const float* v)
{
    lua_createtable(L, 0, 3);
    set_num(L, "x", v[0]);
    set_num(L, "y", v[1]);
    set_num(L, "z", v[2]);
}

// character.portrait: the face panel's picture for a party member (menu.cpp: menuFaceCcsList; the
// panel draws its 96x96 corner of the 128x128 texture), or nothing.
void push_portrait(lua_State* L, int face)
{
    if (face < 0 || face > 18) {
        return;
    }
    char tex[16];
    std::snprintf(tex, sizeof tex, "TEX_xwin_f%02d", face);
    lua_createtable(L, 0, 6);
    set_str(L, "file", "menu/XWIN_F00.CCS");
    set_str(L, "texture", tex);
    set_num(L, "u0", 0.0);
    set_num(L, "v0", 0.0);
    set_num(L, "u1", 0.75);
    set_num(L, "v1", 0.75);
    lua_setfield(L, -2, "portrait");
}

// A character: { name, id, type, level, job, job_name, hp, hp_max, sp, sp_max, gold, pos, facing,
// distance, conditions = { poison = time left, ... only those on }, speed_value, targeted }.
void push_char(lua_State* L, const imoq_ui_char& c)
{
    lua_createtable(L, 0, 18);
    set_str(L, "name", c.name);
    set_int(L, "id", c.id);
    set_int(L, "key", c.key);
    set_int(L, "type", c.type);
    set_int(L, "level", c.level);
    set_int(L, "hp", c.hp);
    set_int(L, "hp_max", c.hp_max);
    set_int(L, "sp", c.sp);
    set_int(L, "sp_max", c.sp_max);
    if (c.job >= 0 && c.job < 6) {
        set_int(L, "job", c.job);
        set_str(L, "job_name", kJobs[c.job]);
    }
    if (c.gold) {
        set_int(L, "gold", c.gold);
    }
    push_vec(L, c.pos);
    lua_setfield(L, -2, "pos");
    set_num(L, "facing", std::atan2(c.dir[1], c.dir[0])); // (radians, on the ground plane: z is up)
    set_num(L, "distance", c.distance);
    lua_createtable(L, 0, 4);
    for (int k = 0; k < IMOQ_UI_CONDITIONS; k++) {
        if (c.cond[k] != 0) {
            set_int(L, kConditions[k], c.cond[k]);
        }
    }
    lua_setfield(L, -2, "conditions");
    set_num(L, "speed_value", c.speed_value);
    set_bool(L, "targeted", c.targeted != 0);
    set_bool(L, "dead", c.cond[0] != 0);
    push_portrait(L, c.face);
}

} // namespace

void push_place(lua_State* L, const imoq_ui_state& s)
{
    static const char* kinds[] = { "town", "field", "dungeon" };
    lua_createtable(L, 0, 10);
    set_str(L, "kind", s.area >= 0 && s.area <= 2 ? kinds[s.area] : "none");
    set_int(L, "area", s.area);
    set_int(L, "server", s.server);
    set_int(L, "town", s.town);
    set_int(L, "field", s.field);
    set_int(L, "dungeon", s.dungeon);
    set_int(L, "floor", s.floor);
    set_int(L, "block", s.block);
    set_int(L, "level", s.area_level);
}

void set_game_table(lua_State* L, const imoq_ui_state* s)
{
    lua_createtable(L, 0, 12);
    set_bool(L, "valid", s && s->valid);
    // game.screen: the picture's rectangle in the window's pixels (where ImGui draws), and the UI scale.
    lua_createtable(L, 0, 5);
    float x = 0, y = 0, w = 0, h = 0;
    if (!picture_window_rect(&x, &y, &w, &h)) {
        ImVec2 d = ImGui::GetIO().DisplaySize;
        w = d.x;
        h = d.y;
    }
    set_num(L, "x", x);
    set_num(L, "y", y);
    set_num(L, "w", w);
    set_num(L, "h", h);
    set_num(L, "scale", overlay::ui_scale());
    lua_setfield(L, -2, "screen");
    if (s && s->valid) {
        set_int(L, "frames", s->frames);
        set_int(L, "seq", s->seq);
        set_bool(L, "paused", s->paused != 0);
        push_place(L, *s);
        lua_setfield(L, -2, "place");
        lua_createtable(L, 0, 1);
        set_bool(L, "active", s->in_battle != 0);
        lua_setfield(L, -2, "battle");
        lua_createtable(L, IMOQ_UI_PARTY, 0);
        int n = 0;
        for (int i = 0; i < IMOQ_UI_PARTY; i++) {
            if (s->party[i].present) {
                push_char(L, s->party[i]);
                lua_rawseti(L, -2, ++n);
            }
        }
        if (n > 0) {
            lua_rawgeti(L, -1, 1);
            lua_setfield(L, -3, "player");
        }
        lua_setfield(L, -2, "party");
        if (s->target.present) {
            imoq_ui_char t = s->target;
            for (int i = 0; i < IMOQ_UI_PARTY && t.face < 0; i++) { // (a party member targeted: their face)
                if (s->party[i].present && s->party[i].id == t.id && s->party[i].type == t.type && !strcmp(s->party[i].name, t.name)) {
                    t.face = s->party[i].face;
                }
            }
            push_char(L, t);
            lua_setfield(L, -2, "target");
        }
        lua_createtable(L, s->enemy_count, 0);
        for (int i = 0; i < s->enemy_count && i < IMOQ_UI_ENEMIES; i++) {
            push_char(L, s->enemies[i]);
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "enemies");
        lua_createtable(L, s->item_count, 0);
        for (int i = 0; i < s->item_count && i < IMOQ_UI_ITEMS; i++) {
            lua_createtable(L, 0, 4);
            set_str(L, "name", s->items[i].name);
            set_int(L, "category", s->items[i].category);
            set_int(L, "id", s->items[i].id);
            set_int(L, "count", s->items[i].count);
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "items");
    }
    else {
        lua_newtable(L);
        lua_setfield(L, -2, "party");
        lua_newtable(L);
        lua_setfield(L, -2, "enemies");
        lua_newtable(L);
        lua_setfield(L, -2, "items");
    }
    lua_setglobal(L, "game");
}

} // namespace host::ui_mods
