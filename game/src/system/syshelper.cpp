#include "system/syshelper.h"
#include "cchalt.h"
#include "libvu0.h"

float clipx = 320.0f;
float clipy = 240.0f;
// Unused; retail's link dropped it
float SinCosTbl[1025];

#ifdef PC_PORT
// The port's widescreen option: horizontal screen scale (3/4 for 16:9, else 1).
extern "C" float PC_WidescreenScale(void);
#endif

// Compares 30 of 32 bytes; ignores the last two
int ccCmpChunkName(const char* name1, const char* name2)
{
    if (*(const u64*)(name1 + 0) == *(const u64*)(name2 + 0) && *(const u64*)(name1 + 8) == *(const u64*)(name2 + 8)
        && *(const u64*)(name1 + 16) == *(const u64*)(name2 + 16) && ((*(const u64*)(name1 + 24) ^ *(const u64*)(name2 + 24)) & 0x0000FFFFFFFFFFFFull) == 0) {
        return 1;
    }

    return 0;
}

// flag: 0 full word, 1 bytes 1-3, 2 exclude '#', 3 require '#'
int ccCmpChunkPathName(const char* cpath, const char* cname, ccChunkIndex* index, int flag)
{
    char* s1;

    if (ccCmpChunkName(cname, index->name)) {
        s1 = index->path;
        switch (flag) {
        case 0:
            if (*(u32*)cpath != *(u32*)s1) {
                return 0;
            }
            break;
        case 1:
            if (((u8*)cpath)[1] != ((u8*)s1)[1] || ((u16*)cpath)[1] != ((u16*)s1)[1]) {
                return 0;
            }
            break;
        case 2:
            if (s1[0] == '#' || ((u8*)cpath)[1] != ((u8*)s1)[1] || ((u16*)cpath)[1] != ((u16*)s1)[1]) {
                return 0;
            }
            break;
        case 3:
            if (s1[0] != '#' || ((u8*)cpath)[1] != ((u8*)s1)[1] || ((u16*)cpath)[1] != ((u16*)s1)[1]) {
                return 0;
            }
            break;
        }

        if (((u32*)cpath)[1] == ((u32*)s1)[1] && ((u64*)cpath)[1] == ((u64*)s1)[1] && ((u64*)cpath)[2] == ((u64*)s1)[2] && ((u64*)cpath)[3] == ((u64*)s1)[3]) {
            return 1;
        }
    }

    return 0;
}

void ccSetSearchChunkName(ccSearchChunkName& tmp, const char* name)
{
    int i;
    int f;

    f = 0;
    for (i = 0; i < sizeof(tmp.name); i++) {
        if (name[i] == '?' || name[i] == '*') {
            f = 1;
        }

        if (name[i] == 0) {
            break;
        }

        tmp.name[i] = name[i];
    }

    for (; i < sizeof(tmp.name); i++) {
        tmp.name[i] = 0;
    }

    tmp.flag = f != 0;
}

// ccstag 0xA00 marks an external-object index
ccChunkIndex* ccGetExternalIndex(const ccChunkIndex* index)
{
    ccCoordChunk* coordChunk;

    while (index->ccstag == 0xA00) {
        coordChunk = (ccCoordChunk*)((ccExtObjChunk*)index->chunk)->objIndex->chunk;
        if (coordChunk == 0 || coordChunk == (ccCoordChunk*)4) {
            return 0;
        }

        index = coordChunk->index;
    }

    return (ccChunkIndex*)index;
}

// A '#' path refers to another CCS file's index
ccChunkIndex* ccGetExternalCCSIndex(const ccChunkIndex* index)
{
    return index->path[0] == '#' ? index->chunk->index : (ccChunkIndex*)index;
}

// EXT names match external indices; others resolve first
ccChunkIndex* ccMatchIndex(const ccSearchChunkName& match, const ccChunkIndex* index)
{
    int f;

    if (match.name[0] == 'E' && match.name[1] == 'X' && match.name[2] == 'T') {
        if (index->ccstag != 0xA00) {
            return 0;
        }
    }
    else {
        index = ccGetExternalIndex(index);
        if (index == 0) {
            return 0;
        }
    }

    if (match.flag) {
        f = ccMatchStr(index->name, match.name);
    }
    else {
        f = ccCmpChunkName(index->name, match.name);
    }

    return f ? (ccChunkIndex*)index : 0;
}

static inline void Grow_Search_Table_Capacity(u16& capacity)
{
    if (capacity >= 0x8000) {
        ccHalt();
    }

    capacity *= 2;
}

template <class Entry> static inline void Reset_Search_Table(Entry*& table, u16& count, u16& capacity, u16& requested_size)
{
    if (table) {
        delete[] table;
    }

    if (requested_size == 0) {
        requested_size = 64;
    }

    table = new Entry[requested_size];
    capacity = requested_size;
    count = 0;
}

void ccChunkSearchResult::Reset(unsigned short tSize)
{
    Reset_Search_Table(tbl, num, tblSize, tSize);
}

void ccChunkSearchResult::SetTbl(ccChunkBasis* data)
{
    int i;
    ccChunkSearchTbl* newTbl;

    for (i = 0; i < num; i++) {
        if (tbl[i].adrs == data) {
            return;
        }
    }

    if (num == tblSize) {
        Grow_Search_Table_Capacity(tblSize);
        newTbl = new ccChunkSearchTbl[tblSize];
        for (i = 0; i < num; i++) {
            newTbl[i] = tbl[i];
        }

        delete[] tbl;
        tbl = newTbl;
    }

    tbl[num++].adrs = data;
}

void ccSubstSearchResult::Reset(unsigned short tSize)
{
    Reset_Search_Table(tbl, num, tblSize, tSize);
}

void ccSubstSearchResult::SetTbl(void* data, unsigned short ccstag)
{
    int i;
    ccSubstSearchTbl* newTbl;

    for (i = 0; i < num; i++) {
        if (tbl[i].adrs == data) {
            return;
        }
    }

    if (num == tblSize) {
        Grow_Search_Table_Capacity(tblSize);
        newTbl = new ccSubstSearchTbl[tblSize];
        for (i = 0; i < num; i++) {
            newTbl[i] = tbl[i];
        }

        delete[] tbl;
        tbl = newTbl;
    }

    tbl[num].adrs = data;
    tbl[num++].ccstag = ccstag;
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

#ifdef PC_PORT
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
#else
    gsx = nearz * clipx / scrz;
#endif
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
            c1 = (char*)p0 + 1;
            c0 = (char*)sp + 1;
            while (c1 != p1) {
                if (*c0 != *c1 && *c1 != '?') {
                    goto mismatch;
                }

                c1++;
                c0++;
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

    f = 0;
    if (*p0 == 0) {
        return 1;
    }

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

        p1 = (char*)p0;
        while (*p1 != 0 && *p1 != '*') {
            p1++;
        }

        if ((sp = ccMatchStr2(sp, p0, p1, f)) == 0) {
            return 0;
        }

        p0 = p1;
        f = 0;
    }
}
