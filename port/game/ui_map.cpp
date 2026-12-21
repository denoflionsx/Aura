// UI mods' game.map (issue #2, section 18; docs/ui-mods-api.md): what the minimap's drawing code
// places, recorded as it draws (DrawMap in dungeon.cpp and the towns, WORLD::DrawMiniMap in
// world.cpp), in the map view's own units, and turned into the picture's (0-1 across the view, as
// the Vulkan renderer's map picture shows it) when the snapshot is filled.
//
// Every map moves as one piece round Kite (the arrow), so a world position's place is Kite's plus
// its offset from him times the map's scale: the drawing code gives Kite's place (the arrow's
// position) and that scale (map units per world unit).
#include "pc_language.h"
#include "portability.h" // decomp headers use its macros in inline code
#include "source/enetable.h"
#include "source/menu.h"
#include "source/pgrace.h"
#include "source/player.h"
#include "source/roottown.h"
#include "source/world_man.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "string.h"
#include <stdlib.h>

#include "../ps2/ps2_log.h"
#include "../ps2/ui_state.h"

namespace {

struct MapRecord {
    short kind;
    short top;
    float kite[2], kite_pos[2], scale[2], facing;
    int icons;
    imoq_ui_map_icon icon[IMOQ_UI_MAP_ICONS]; // (u, v: map units until filled)
    int rooms;
    float room[15][2];
};

MapRecord g_map;       // the one being drawn, or last drawn
unsigned g_drawn = 0;  // map draws (PC_UiMapBegin)
unsigned g_seen = 0;   // ... as the last fill saw them
int g_quiet = 0;       // fills since the last draw

} // namespace

// The drawing code starts the map (kind: 1 town, 2 field, 3 dungeon).
void PC_UiMapBegin(int kind)
{
    // IMOQ_TEST_MAP_PORTALS=1 (testing): every 300 map draws, how many portals a dungeon's map
    // shows (the floors runner test: none once the server has them all cleared)
    static int test = -1;
    if (test < 0) {
        const char* e = getenv("IMOQ_TEST_MAP_PORTALS");
        test = e && atoi(e) > 0;
    }
    if (test && g_map.kind == 3 && g_drawn % 300 == 0) {
        int portals = 0;
        for (int i = 0; i < g_map.icons; i++) {
            portals += g_map.icon[i].kind == 1;
        }
        ps2_log("[map] IMOQ_TEST_MAP_PORTALS: the dungeon map shows %d portal(s)", portals);
    }
    memset(&g_map, 0, sizeof g_map);
    g_map.kind = (short)kind;
    g_drawn++;
}

// Kite's arrow is at (x, y) in the map's units; the map moves sx, sy of them per world unit.
void PC_UiMapKite(float x, float y, float sx, float sy)
{
    g_map.kite[0] = x;
    g_map.kite[1] = y;
    g_map.scale[0] = sx;
    g_map.scale[1] = sy;
    if (plw.pw) {
        g_map.kite_pos[0] = plw.pw->pos[0];
        g_map.kite_pos[1] = plw.pw->pos[1];
        g_map.facing = plw.pw->dirc[2]; // (the arrow's rotation)
    }
}

// An icon the map draws at (x, y) (its centre, the map's units); pos: its world x, y if known.
void PC_UiMapIcon(int kind, float x, float y, int index, const char* name, const float* pos, int faded)
{
    if (g_map.icons >= IMOQ_UI_MAP_ICONS) {
        return;
    }
    imoq_ui_map_icon* ic = &g_map.icon[g_map.icons++];
    memset(ic, 0, sizeof *ic);
    ic->kind = (short)kind;
    ic->index = (short)index;
    ic->u = x;
    ic->v = y;
    ic->faded = (short)(faded != 0);
    if (pos) {
        ic->has_pos = 1;
        ic->pos[0] = pos[0];
        ic->pos[1] = pos[1];
    }
    if (!name && kind == IMOQ_MAP_OBJECT && index >= 0 && index < 45) {
        name = gimmickTbl[index].param.base.name; // (the dungeon's objects: the game's own names)
    }
    PC_KanjiText(ic->name, sizeof ic->name, name);
}

// Town maps scroll over a fixed atlas. Keep the off-screen shops for the full view.
void PC_UiTownMap(std::span<const ICONPOS> places, int top, float x, float y, float sx, float sy)
{
    PC_UiMapBegin(1);
    PC_UiMapKite(x, y, sx, sy);
    g_map.top = static_cast<short>(top);
    if (ccCheckGusoRace()) {
        return;
    }
    for (int index = 0; index < std::ssize(places); index++) {
        PC_UiMapIcon(IMOQ_MAP_PLACE, places[index].x, places[index].y - top, index, nullptr, nullptr, 0);
    }
}

// A dungeon room the map shows (explored), by its centre.
void PC_UiMapRoom(float x, float y)
{
    if (g_map.rooms < 15) {
        g_map.room[g_map.rooms][0] = x;
        g_map.room[g_map.rooms][1] = y;
        g_map.rooms++;
    }
}

// port/game/ui_state.cpp: the snapshot's map fields. A map drawn since the last fill (or a frame
// or two before: the game's frames and the swaps aren't always one for one) is there; else none.
void PC_UiMapFill(imoq_ui_state* s)
{
    if (g_drawn != g_seen) {
        g_seen = g_drawn;
        g_quiet = 0;
    }
    // Personal keeps drawing the map layer, but stops updating its markers.
    else if (s->menu_root >= kMenuPersonalTown && s->menu_root <= kMenuPersonalDungeon) {
        g_quiet = 0;
    }
    else if (++g_quiet > 3) {
        g_map.kind = 0;
    }
    ccView* v = worldman && worldman->mapLayer ? worldman->mapLayer->view : 0;
    if (!g_map.kind || !v || v->w <= 0 || v->h <= 0) {
        s->map_kind = 0;
        return;
    }
    float w = v->w, h = v->h;
    s->map_kind = g_map.kind;
    s->map_top = g_map.top;
    s->map_kite_u = g_map.kite[0] / w;
    s->map_kite_v = g_map.kite[1] / h;
    s->map_kite_pos[0] = g_map.kite_pos[0];
    s->map_kite_pos[1] = g_map.kite_pos[1];
    s->map_scale_u = g_map.scale[0] / w;
    s->map_scale_v = g_map.scale[1] / h;
    s->map_facing = g_map.facing;
    s->map_icon_count = (short)g_map.icons;
    for (int i = 0; i < g_map.icons; i++) {
        s->map_icons[i] = g_map.icon[i];
        s->map_icons[i].u /= w;
        s->map_icons[i].v /= h;
    }
    s->map_room_count = (short)g_map.rooms;
    memcpy(s->map_rooms, g_map.room, sizeof g_map.room);
}
