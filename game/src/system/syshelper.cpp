#include "system/syshelper.h"
#include "libvu0.h"
#include <cstring>
#include <iterator>

float clipx = 320.0f;
float clipy = 240.0f;

// The port's widescreen option: horizontal screen scale (3/4 for 16:9, else 1).
extern "C" float PC_WidescreenScale(void);

int ccCmpChunkName(const char* first, const char* second)
{
    return std::strncmp(first, second, sizeof(ccChunkName)) == 0;
}

void ccSetSearchChunkName(ccSearchChunkName& match, const char* name)
{
    std::strncpy(match.name, name, sizeof(ccChunkName));
    match.name[sizeof(ccChunkName)] = 0;
    match.flag = std::strpbrk(match.name, "?*") != nullptr;
}

ccChunkIndex* ccGetExternalIndex(ccChunkIndex* index)
{
    while (index && index->ccstag == 0xA00) {
        auto* external = static_cast<ccExtObjChunk*>(index->chunk);
        if (!external || !external->objIndex || !external->objIndex->chunk) {
            return nullptr;
        }
        index = external->objIndex->chunk->index;
    }
    return index;
}

ccChunkIndex* ccGetExternalCCSIndex(ccChunkIndex* index)
{
    return index->path[0] == '#' && index->chunk ? index->chunk->index : index;
}

ccChunkIndex* ccMatchIndex(const ccSearchChunkName& match, ccChunkIndex* index)
{
    if (std::strncmp(match.name, "EXT", 3) == 0) {
        if (index->ccstag != 0xA00) {
            return nullptr;
        }
    }
    else {
        index = ccGetExternalIndex(index);
        if (!index) {
            return nullptr;
        }
    }
    bool matches = match.flag ? ccMatchStr(index->name, match.name) : ccCmpChunkName(index->name, match.name);
    return matches ? index : nullptr;
}

void ccSetViewScreenClipMatrix(
    sceVu0FMATRIX m,
    sceVu0FMATRIX mc,
    sceVu0FMATRIX mcs,
    float scrz,
    float ax,
    float ay,
    float cx,
    float cy,
    float zmin,
    float zmax,
    float nearz,
    float farz
)
{
    float gsx;
    float gsy;
    sceVu0FMATRIX mt;

    // Widescreen: a narrower x scale shows more of the scene across the same pixels, and the
    // clip volume widens by as much, so culling and clipping follow the wider view.
    float wide = PC_WidescreenScale();
    if (wide != 1.0f) {
        ax *= wide;
        gsx = nearz * (clipx / wide) / scrz;
    }
    else {
        gsx = nearz * clipx / scrz;
    }
    gsy = nearz * clipy / scrz;

    sceVu0UnitMatrix(m);
    m[0][0] = scrz;
    m[1][1] = scrz;
    m[2][2] = 0.0f;
    m[3][3] = 0.0f;
    m[3][2] = 1.0f;
    m[2][3] = 1.0f;

    sceVu0UnitMatrix(mt);
    mt[0][0] = ax;
    mt[1][1] = ay;
    mt[2][2] = farz * nearz * (-zmin + zmax) / (-nearz + farz);
    mt[3][2] = (-zmax * nearz + zmin * farz) / (-nearz + farz);
    mt[3][0] = cx;
    mt[3][1] = cy;
    sceVu0MulMatrix(m, mt, m);

    sceVu0UnitMatrix(mc);
    mc[0][0] = 2.0f * nearz / (gsx + gsx);
    mc[1][1] = 2.0f * nearz / (gsy + gsy);
    mc[2][2] = (farz + nearz) / (farz - nearz);
    mc[3][2] = -2.0f * (farz * nearz) / (farz - nearz);
    mc[2][3] = 1.0f;
    mc[3][3] = 0.0f;

    sceVu0UnitMatrix(mcs);
    mcs[0][0] = scrz * ax * gsx / nearz;
    mcs[1][1] = scrz * ay * gsy / nearz;
    mcs[2][2] = (-zmax + zmin) / 2.0f;
    mcs[3][2] = (zmax + zmin) / 2.0f;
    mcs[3][0] = cx;
    mcs[3][1] = cy;
    mcs[3][3] = 1.0f;
}

void ccRotate(float& rot, float rad)
{
    rot += rad;
    if (rad > 0.0f) {
        if (rot > 3.14159265f) {
            rot -= 6.2831853f;
        }
    }
    else if (rot < -3.14159265f) {
        rot += 6.2831853f;
    }
}

// Retail quirk: tests *sp == '?', not *p0
static char* ccMatchStr2(const char* sp, const char* p0, const char* p1, int f)
{
    char* c0;
    char* c1;

    for (; *sp; sp++) {
        if (*sp == *p0 || *sp == '?') {
            c1 = (char*)&p0[1];
            for (c0 = (char*)sp + 1; c1 != p1; c1++, c0++) {
                if (*c0 != *c1 && *c1 != '?') {
                    goto mismatch;
                }
            }
            return c0;
        }
    mismatch:
        if (!f) {
            return 0;
        }
    }
    return 0;
}

// Pattern p0: '*' any run, '?' any character
int ccMatchStr(const char* sp, const char* p0)
{
    int f;
    char* p1;

    if (*p0 == 0) {
        return 1;
    }
    f = 0;

    for (;;) {
        if (*p0 == 0) {
            if (f == 1 || *sp == 0) {
                return 1;
            }
            return 0;
        }
        if (*p0 == '*') {
            f = 1;
            p0++;
            continue;
        }
        for (p1 = (char*)p0; *p1 != 0 && *p1 != '*'; p1++) {
        }
        if ((sp = ccMatchStr2(sp, p0, p1, f)) == 0) {
            return 0;
        }
        p0 = p1;
        f = 0;
    }
}
