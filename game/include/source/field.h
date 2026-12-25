#ifndef FIELD_H
#define FIELD_H

#include "libvu0.h"
#include "imoq/grid.h"
#include "source/constants.h"

class ccClump;
class ccDistantLight;
class ccModel;
class ccStream;

class tagQUAD {
public:
    /* 0x00 */ sceVu0FVECTOR pos[4];
    /* 0x40 */ sceVu0FVECTOR face[2];
}; /* size 0x60 */

// Wrapping terrain for generated fields: a square of `chips` placement cells, each split into
// 2x2 height quads. Sizes are per instance (FIELD(chips)); coordinates wrap at the edges.
class FIELD {
public:
    static constexpr float kChipUnits = 1200.0f; // world units per chip
    static constexpr float kQuadUnits = kChipUnits / 2;
    static float Draw_Fade(float distance);
    static void Draw_Model(ccModel* model, float* position, float fade);

    int chips; // chips per side
    int quads; // height quads per side (2 per chip)
    imoq::Grid<tagQUAD> quad;
    imoq::Grid<float[4], 16> vn;
    int flagx;
    int flagy;
    int chg;
    int mx;
    int my;
    int cx;
    int cy;
    float minx;
    float miny;
    float maxx;
    float maxy;
    imoq::Grid<float> map;
    imoq::Grid<float[4], 16> color;
    imoq::Grid<char> check;
    imoq::Grid<char> check2;
    imoq::Grid<char> check3;
    imoq::Grid<char> mnt;
    ccStream* ccsc;

    explicit FIELD(int chips = imoq::kFieldChipGrid);
    ~FIELD();
    // Quad or chip coordinate wrapped onto the grid (up to one grid past either edge)
    int WrapQuad(int v) const
    {
        return v >= quads ? v - quads : v < 0 ? v + quads : v;
    }
    int WrapChip(int v) const
    {
        return v >= chips ? v - chips : v < 0 ? v + chips : v;
    }
    void SetCCS(ccStream* p);
    float GetHeight(int x, int y);
    void SetHeight(int x, int y, float z);
    void MakeField(int type);
    void SetSmallMESH(int x, int y, ccModel* model);
    void SetObjectPosition2(unsigned int x, unsigned int y, int w, int h, ccClump* clump, int flatflag, float z);
    int CheckArea(int x, int y, int x2, int y2);
    int CheckAreaHeight(int x, int y, int w, int h);
    int CheckMount(int x, int y, int x2, int y2);
    void Flat(int x, int y, int w, int h);
    void Hide(int x, int y, int w, int h);
    void CalcWorldMeshPosition(float* pos, int x, int y);
    void GetColor(float* n, int x, int y);
    void CalcQuadVertexNormal();
    void CalcVertexColor(float* ambient, ccDistantLight* light);
    void InitQuad();
};

void Lambert(float* light, float* n, float* color, float* ambient, float* lightcolor);

#endif
