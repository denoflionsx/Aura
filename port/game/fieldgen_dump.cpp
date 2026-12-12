// IMOQ_TEST_FIELDDUMP=<file>: what the game's field generator did, for the from-scratch server's
// port of it (docs/mmo-server.md, milestone 4b). world.cpp and world_man.cpp mark each stage of
// laying a field out (the generator's seed and draw count after it) and each magic circle spot;
// after SetMagicCircle the whole is written as JSON: the marks, the circles, the start point, the
// dungeon entrance, the 80 x 80 heightmap and the chip grid's occupied cells.
#include "portability.h"
#include "source/ccSaveData.h"
#include "source/field.h"
#include "source/mother.h"
#include "source/world.h"
#include "source/world_man.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <array>
#include <string>
#include <vector>

namespace {
struct Mark {
    std::string stage;
    unsigned int seed;
    int count;
};
struct Circle {
    float pos[3];
    int portal;
};
std::vector<Mark> g_marks;
std::vector<Circle> g_circles;
std::vector<std::array<int, 3>> g_food; // type, row, food points of each object SetFood looks at

const char* dump_path()
{
    static const char* p = getenv("IMOQ_TEST_FIELDDUMP");
    return p && *p ? p : nullptr;
}
} // namespace

void PC_FieldGenMark(const char* stage)
{
    if (!dump_path()) {
        return;
    }
    if (!strcmp(stage, "seeded")) {
        g_marks.clear();
        g_circles.clear();
        g_food.clear();
    }
    g_marks.push_back({ stage, seed, randcnt });
}

void PC_FieldGenCircle(const float* pos, int portal)
{
    if (!dump_path()) {
        return;
    }
    g_circles.push_back({ { pos[0], pos[1], pos[2] }, portal });
}

void PC_FieldGenFood(int type, int idx, int points)
{
    if (!dump_path()) {
        return;
    }
    g_food.push_back({ type, idx, points });
}

void PC_FieldGenDump(WORLD* w)
{
    const char* path = dump_path();
    if (!path || !w || !w->field) {
        return;
    }
    FILE* f = fopen(path, "w");
    if (!f) {
        printf("[fieldgen] IMOQ_TEST_FIELDDUMP: can't write %s\n", path);
        return;
    }
    WORDPARAM* wp = worldman->wordparam;
    fprintf(f, "{\"words\":[%d,%d,%d],\"server\":%d,\"fieldSeed\":%u,", worldman->A, worldman->B, worldman->C, game->server, worldman->fieldSeed);
    fprintf(f, "\"param\":{\"fieldType\":%d,\"weather\":%d,\"dungeonSize\":%d,\"ground\":%d,\"object\":%d,\"areaLevel\":%d,\"enemyOfs\":%d,\"itemOfs\":%d,\"circleOfs\":%d},",
            wp->fieldType, wp->weather, wp->dungeonSize, wp->ground, wp->object, wp->areaLevel, wp->enemyOfs, wp->itemOfs, wp->circleOfs);
    fprintf(f, "\"eventArea\":%d,\"time\":%d,\"crisis\":%d,\"hacked\":%d,", worldman->eventAreaNumber, worldman->GetTime(), saveData->crisis, w->isHacked);
    fprintf(f, "\"marks\":[");
    for (size_t i = 0; i < g_marks.size(); i++) {
        fprintf(f, "%s{\"stage\":\"%s\",\"seed\":%u,\"count\":%d}", i ? "," : "", g_marks[i].stage.c_str(), g_marks[i].seed, g_marks[i].count);
    }
    fprintf(f, "],\"circles\":[");
    for (size_t i = 0; i < g_circles.size(); i++) {
        const Circle& c = g_circles[i];
        fprintf(f, "%s{\"pos\":[%.3f,%.3f,%.3f],\"portal\":%d}", i ? "," : "", c.pos[0], c.pos[1], c.pos[2], c.portal);
    }
    const float* s = worldman->fieldStartPos;
    const float* d = worldman->dungeonPos[0];
    fprintf(f, "],\"food\":[");
    for (size_t i = 0; i < g_food.size(); i++) {
        fprintf(f, "%s[%d,%d,%d]", i ? "," : "", g_food[i][0], g_food[i][1], g_food[i][2]);
    }
    fprintf(f, "],\"start\":[%.3f,%.3f,%.3f],\"dungeon\":[%.3f,%.3f,%.3f],", s[0], s[1], s[2], d[0], d[1], d[2]);
    FIELD* fl = w->field;
    fprintf(f, "\"chips\":%d,\"heights\":[", fl->chips);
    for (int y = 0; y < fl->quads; y++) {
        for (int x = 0; x < fl->quads; x++) {
            fprintf(f, "%s%.3f", x || y ? "," : "", fl->map[x][y]);
        }
    }
    fprintf(f, "],\"check\":\"");
    for (int y = 0; y < fl->chips; y++) {
        for (int x = 0; x < fl->chips; x++) {
            fputc('0' + (fl->check[x][y] & 0xF), f);
        }
    }
    fprintf(f, "\"}\n");
    fclose(f);
    printf("[fieldgen] IMOQ_TEST_FIELDDUMP: field %d %d %d (server %d) written to %s: %zu marks, %zu circles\n", worldman->A, worldman->B, worldman->C,
           game->server, path, g_marks.size(), g_circles.size());
}

// IMOQ_TEST_HITDUMP=<file> (mmo-server milestone 4d): every hit model the game has entered
// (ccModelHitTop: the field objects' walls and floors), gathered every 300 frames while the run
// goes on (an object's hit joins when it is first drawn near Kite, so IMOQ_TEST_GOTO tours the
// field), and written each time: per model its translation (rm[3]), its type and object mask,
// and its mesh; each mesh once, as its polygons (vp1..vp3, the attribute the loader made).
#include "system/libhit.h"
#include "system/libccs2.h"
#include "source/party.h"
float ccLandHitCheck(float* pos, unsigned int mask);
#include <map>
#include <tuple>
extern ccModelHit* ccModelHitTop;
extern ccModelHit* ccModelHitTail;

void PC_HitDump()
{
    static const char* path = [] {
        const char* p = getenv("IMOQ_TEST_HITDUMP");
        return p && *p ? p : (const char*)nullptr;
    }();
    static int tick;
    if (!path || ++tick % 300 != 0) {
        return;
    }
    // queries around Kite as the game answers them: per point (x, y, z0) the ground for enemies
    // and for players, a wall ray 400 east at z0 + 100 for enemies (distance or -1), and a sphere
    // of 150 at z0 + 100 against enemy walls (its push, or none)
    static std::vector<std::array<float, 11>> samples;
    if (ccChar* kite = ccPartyManager.GetMemberChar(0); kite && samples.size() < 6000) {
        for (int i = -4; i <= 4; i++) {
            for (int j = -4; j <= 4; j++) {
                float z0 = kite->pos[2];
                float p[4] = { kite->pos[0] + i * 250.0f, kite->pos[1] + j * 250.0f, z0, 1.0f };
                float q[4] = { p[0], p[1], z0, 1.0f };
                float ze = ccLandHitCheck(q, 0x20000002);
                q[2] = z0;
                float zp = ccLandHitCheck(q, 0x20000001);
                float a[4] = { p[0], p[1], z0 + 100.0f, 1.0f };
                float b[4] = { p[0] + 400.0f, p[1], z0 + 100.0f, 1.0f };
                float wd = ccHitCheckLM2(a, b, 0x40000002);
                float off[4] = { 0, 0, 0, 0 };
                float c[4] = { p[0], p[1], z0 + 100.0f, 1.0f };
                float sd = ccModelHitCheckQ(off, c, 150.0f, 0x40000002, 1);
                samples.push_back({ p[0], p[1], z0, ze, zp, wd, b[0], b[1], sd, off[0], off[1] });
            }
        }
    }
    static std::map<const HIT_MODEL*, int> meshes;
    static std::map<std::tuple<int, int, int, int>, std::array<int, 3>> models; // (mesh, x, y, z) -> type, mask, sw
    for (ccModelHit* m = ccModelHitTop; m; m = m->GetNext()) {
        auto it = meshes.find(m->data);
        int id = it == meshes.end() ? (meshes[m->data] = (int)meshes.size()) : it->second;
        models[{ id, (int)lroundf(m->rm[3][0]), (int)lroundf(m->rm[3][1]), (int)lroundf(m->rm[3][2]) }] = { m->type, (int)m->hitObjMask, m->hitSW };
        if (m == ccModelHitTail) {
            break;
        }
    }
    FILE* f = fopen(path, "w");
    if (!f) {
        return;
    }
    fprintf(f, "{\"models\":[");
    bool first = true;
    for (auto& [k, v] : models) {
        fprintf(f, "%s[%d,%d,%d,%d,%d,%d,%d]", first ? "" : ",", std::get<0>(k), std::get<1>(k), std::get<2>(k), std::get<3>(k), v[0], v[1], v[2]);
        first = false;
    }
    fprintf(f, "],\"samples\":[");
    for (size_t i = 0; i < samples.size(); i++) {
        const auto& v = samples[i];
        fprintf(f, "%s[%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f]", i ? "," : "", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10]);
    }
    fprintf(f, "],\"meshes\":{");
    first = true;
    for (auto& [data, id] : meshes) {
        fprintf(f, "%s\"%d\":[", first ? "" : ",", id);
        first = false;
        const HIT_OBJECT* obj = (const HIT_OBJECT*)(data + 1);
        for (int i = 0; i < data->objectNum; i++) {
            fprintf(f, "%s[", i ? "," : "");
            const HIT_POLYGON* p = (const HIT_POLYGON*)(obj + 1);
            for (int j = 0; j < obj->polygonNum; j++, p++) {
                fprintf(f, "%s[%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%u]", j ? "," : "", p->vp1[0], p->vp1[1], p->vp1[2], p->vp2[0], p->vp2[1], p->vp2[2], p->vp3[0],
                        p->vp3[1], p->vp3[2], p->attlibute);
            }
            fprintf(f, "]");
            obj = (const HIT_OBJECT*)p;
        }
        fprintf(f, "]");
    }
    fprintf(f, "}}\n");
    fclose(f);
}
