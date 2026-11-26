#include "stdlib.h"
#include "source/lattice.h"
#include "source/player.h"
#include "source/world_man.h"
#include "system/sysmem.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"

// Unused; retail's link dropped it
static unsigned long latticeGIFtag1[2];
static ulong latticeGIFtag2[2] = { 0x44, 0x42 };
static ulong latticeGIFtag3[2] = { 0x4026400000008000, 0x5151 };
static ulong latticeGIFtag11[2] = { 0x3000000000000001, 0xEEE };
// Red and green share the first word, blue and alpha the second
#define LATTICE_RGBA(r, g, b, a) { (ulong)(g) << 32 | (r), (ulong)(a) << 32 | (b) }
static ulong latticeAttributeColorTable[8][2] = {
    LATTICE_RGBA(0xF0, 0xF0, 0xF0, 0x80), LATTICE_RGBA(0x00, 0xF0, 0xF0, 0x80), LATTICE_RGBA(0xF0, 0x80, 0x00, 0x80), LATTICE_RGBA(0x00, 0x00, 0xF0, 0x80),
    LATTICE_RGBA(0xF0, 0x00, 0x00, 0x80), LATTICE_RGBA(0x00, 0xF0, 0x00, 0x80), LATTICE_RGBA(0xF0, 0xF0, 0x00, 0x80), LATTICE_RGBA(0xF0, 0x00, 0xF0, 0x80),
};

ccLattice::ccLattice(int n, int c)
{


    Init(n, c);
}

ccLattice::~ccLattice()
{

    if (packetTop) {
        delete packetTop;
    }
}

void ccLattice::Init(int n, int c)
{
    int i;
    int j;

    nFlag = 0;
    num = 0;
    color = c;
    packetSize = 0;
    sortZ = 0.0f;
    maxX = 16;
    maxY = n;
    subdivisionX = 0;
    subdivisionY = 0;
    alpha = 0x30;
    head = 0;
    tail = 0;


    iNum = 0;
    iFlag = 0;

    cFlag = 0;

    colorTbl = (u_long128*)latticeAttributeColorTable[color];
    packetTop = 0;

    for (i = 0; i < maxX; i++) {
        vertex[i].cnt = 0;

        for (j = 0; j < maxY; j++) {
            vertex[i].calcFlag[j] = 0;
        }
    }
}

void ccLattice::ClearCnt()
{
    int i;

    if (cFlag == 1) {

        for (i = 0; i < maxX; i++) {
            vertex[i].cnt = 0;
        }

        cFlag = 0;

        tail = head;
    }
}

// FAKEMATCH: bound assignment
void ccLattice::MakePacket(int x, int a, int b, int k)
{
    struct S {
        ccQW* pack;
        ccQW v1;
        ccQW v2;
        ccQW c;
        sceVu0FVECTOR tp;
    };
    S* s;
    int ptr;
    int n;
    unsigned int kick;
    kick = 0;



    s = (S*)ccSpadAlloc(sizeof(S));


    if (vertex[x].calcFlag[a]) {
        sceVu0CopyVector(s->v1.fv, (float*)vertex[x].pos2[a]);
    }
    else {
        ccTransPosFW2LW(s->tp, vertex[x].pos[a]);
        sceVu0RotTransPers(s->v1.i32, ccLayer::active->view->world_screen, s->tp, 0);
        sceVu0CopyVector((float*)vertex[x].pos2[a], s->v1.fv);
        vertex[x].calcFlag[a] = 1;
        sortZ += vertex[x].pos[a][2];
    }

    if (vertex[x].calcFlag[b]) {
        sceVu0CopyVector(s->v2.fv, (float*)vertex[x].pos2[b]);
    }
    else {
        ccTransPosFW2LW(s->tp, vertex[x].pos[b]);
        sceVu0RotTransPers(s->v2.i32, ccLayer::active->view->world_screen, s->tp, 0);
        sceVu0CopyVector((float*)vertex[x].pos2[b], s->v2.fv);
        vertex[x].calcFlag[b] = 1;
        sortZ += vertex[x].pos[b][2];
    }


    if (s->v1.ui32[2] > (unsigned)(ptr = -1) || s->v1.i32[2] < 0 || s->v2.i32[2] < 0) {


        kick = 0x8000;
    }

    s->v1.i32[0] -= 0x7000;
    s->v1.i32[1] -= 0x7200;
    s->v2.i32[0] -= 0x7000;
    s->v2.i32[1] -= 0x7200;


    if (abs(s->v1.i32[0]) > 0x2800 || abs(s->v1.i32[1]) > 0x2400 || abs(s->v2.i32[0]) > 0x2800 || abs(s->v2.i32[1]) > 0x2400) {


        kick = 0x8000;
    }
    if (vertex[x].cnt < 5) {
        n = alpha * vertex[x].cnt / 5;
    }
    else {
        n = alpha;
    }
    s->c.ul128 = *(u_long128*)latticeAttributeColorTable[color & 0xF];
    s->c.i32[3] = n;


    ptr = num * 4 + 6;
    s->pack = &packetTop[packetSize * flip];


    if (k) {
        kick = 0x8000;
    }

    s->pack[ptr].ul128 = s->c.ul128;
    s->pack[(int)(ptr + 1)].ul128 = 0;
    s->pack[(int)(ptr + 1)].i32[0] = s->v1.i32[0] + 0x7000;
    s->pack[(int)(ptr + 1)].i32[1] = s->v1.i32[1] + 0x7200;
    s->pack[(int)(ptr + 1)].i32[2] = s->v1.i32[2];
    s->pack[(int)(ptr + 1)].ui32[3] = kick;

    s->pack[(int)(ptr + 2)].ul128 = s->c.ul128;
    s->pack[(int)(ptr + 3)].ul128 = 0;
    s->pack[(int)(ptr + 3)].i32[0] = s->v2.i32[0] + 0x7000;
    s->pack[(int)(ptr + 3)].i32[1] = s->v2.i32[1] + 0x7200;
    s->pack[(int)(ptr + 3)].i32[2] = s->v2.i32[2];
    s->pack[(int)(ptr + 3)].ui32[3] = kick;


    num++;


    ccSys->spadAdrs = (upointer)s;
}

inline void ccLattice::ClearCalcFlag()
{
    int i;
    int j;

    for (i = 0; i < maxX; i++) {
        for (j = 0; j < maxY; j++) {
            vertex[i].calcFlag[j] = 0;
        }
    }
}

inline void AddSort(float z, ccQW* pack)
{
    ccLayer::active->sort.Add(z, (_sceDmaTag*)pack, (_sceDmaTag*)pack);
}

void ccLattice::SendPacket()
{
    ccQW* pack;
    unsigned int qwc;
    ccLayer* alp;



    if (iFlag) {


        if (num >= 2) {

            pack = &packetTop[packetSize * flip];
            qwc = ((num * 4 + 6) * sizeof(ccQW) + 15) >> 4;


            pack[0].ul128 = 0;
            pack[0].ul64[0] = qwc - 1 + 0x20000000;


            pack[0].ui32[2] = 0x11000000;
            pack[0].ui32[3] = (num * 4 + 5) | 0x50000000;
















            pack[1].ul64[0] = latticeGIFtag11[0];
            pack[1].ul64[1] = latticeGIFtag11[1];


            pack[2].ul64[0] = 0x73001;

            pack[2].ul64[1] = 0x47;


            pack[3].ul64[0] = ccSys->zbuf_1;
            pack[3].ul64[1] = 0x4E;


            pack[4].ul64[0] = latticeGIFtag2[0];
            pack[4].ul64[1] = latticeGIFtag2[1];


            pack[5].ul64[0] = latticeGIFtag3[0];
            pack[5].ul64[1] = latticeGIFtag3[1];
            pack[5].ui32[0] |= num;



            sortZ /= 2.0f * num;

            alp = ccLayer::GetActive();


            worldman->SetActiveLayer(3);
            AddSort(sortZ, pack);

            ccLayer::active = alp;
        }
    }
    nFlag = 0;
    num = 0;
    sortZ = 0.0f;
    ClearCalcFlag();
    flip = (flip + 1) & 1;
}

void ccLattice::SetPos(float* pos, int number)
{

    sceVu0CopyVector(vertex[head].pos[number], pos);
    if (nFlag) {
        sceVu0CopyVector(vertex[tail].pos[number], pos);
    }
}

void ccLattice::NextVertex()
{
    int n;

    // Between ticks only an empty ring advances (a trail starts at once); SetPos stays live at render rate.
    if (!PC_IsFixedTick() && head != tail) {
        return;
    }
    if (head == tail) {
        nFlag = 1;
    }

    if (--head < 0) {
        head = maxX - 1;
    }
    if (head == tail) {
        if (--tail < 0) {
            tail = maxX - 1;
        }
    }
    vertex[head].cnt = 6;


    if (!iFlag) {
        if ((n = ++iNum) >= 16) {
            iFlag = 1;
        }
    }
}

// Allocates the double-buffered packet area for the whole lattice
static inline void AllocPacket(ccLattice* l)
{
    l->sortZ = 0.0f;
    l->flip = 0;
    l->packetSize = l->maxX * (l->maxY - 1) * 4 + 6;
    l->packetTop = (ccQW*)ccMalloc(l->packetSize * 32);
}

void ccLattice::Disp()
{
    int i;
    int j;
    int x1;
    int y1;
    int y2;
    ccLayer* alp;
    if (head != tail) {

        if (!packetTop) {
            AllocPacket(this);
        }

        alp = ccLayer::GetActive();
        worldman->SetActiveLayer(3);


        y1 = 0;
        MakePacket(head, y1, y1 + 1, 1);
        for (;;) {

            y2 = y1 + 1;
            x1 = head + 1;
            if (x1 >= 16) {
                x1 = 0;
            }

            while (x1 != tail) {
                MakePacket(x1, y1, y2, 0);
                if (++x1 >= 16) {
                    x1 = 0;
                }
            }

            MakePacket(x1, y1, y2, 0);

            y1++;
            if (y1 >= maxY - 1) {
                break;
            }
            MakePacket(head, y1, y1 + 1, 1);
        }
    }

    SendPacket();

    ccLayer::active = alp;
    if (!PC_IsFixedTick()) {
        return;
    }
    for (i = 0, j = 0; i < 16; i++) {
        if (vertex[i].cnt > 0) {
            if (--vertex[i].cnt <= 0) {
                vertex[i].cnt = 0;
                j++;
                if (--tail < 0) {
                    tail = 15;
                }
            }
        }
        else {
            j++;
        }
    }


    if (j == 16 && head != tail) {
        tail = head;
    }
}
