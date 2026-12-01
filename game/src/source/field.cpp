#include "source/field.h"

#include "cchalt.h"
#include "libvu0.h"
#include "source/world_man.h"
#include "system/libcc3d.h"
#include <iterator>
#include "source/constants.h"
#ifdef PC_PORT
#include "pc_vk_render.h"
#endif

FIELD::FIELD(int chipCount)
    : chips(chipCount)
    , quads(chipCount * 2)
{
    quad.Resize(quads, quads);
    vn.Resize(quads, quads);
    map.Resize(quads, quads);
    color.Resize(quads, quads);
    check.Resize(chips, chips);
    check2.Resize(chips, chips);
    check3.Resize(chips, chips);
    mnt.Resize(chips, chips);

    chg = flagy = flagx = 0;
    minx = 0.0f;
    miny = 0.0f;
    maxx = chips * kChipUnits;
    maxy = chips * kChipUnits;

    my = mx = 0;

    for (int i = 0; i < quads; i++) {
        for (int j = 0; j < quads; j++) {
            color[i][j][0] = color[i][j][1] = color[i][j][2] = 128.0f;
        }
    }
}
FIELD::~FIELD()
{
}

void FIELD::SetCCS(ccStream* p)
{
    ccsc = p;
}

#ifdef PC_PORT
extern "C" void ps2_log(const char* fmt, ...);
#endif
float FIELD::GetHeight(int x, int y)
{
    // Negative coordinates land one quad short of the far edge (retail behavior)
    if (x >= quads) {
        x -= quads;
    }
    if (x < 0) {
        x += quads - 1;
    }
    if (y >= quads) {
        y -= quads;
    }
    if (y < 0) {
        y += quads - 1;
    }

#ifdef PC_PORT
    // One wrap leaves a point further out (snow falling past a field's edge) outside the map,
    // which the PS2 read as whatever lay there and a host can't: wrap it the whole way
    if (static_cast<unsigned>(x) >= static_cast<unsigned>(quads) || static_cast<unsigned>(y) >= static_cast<unsigned>(quads)) {
        static int logged;
        if (logged++ < 4) {
            ps2_log("[field] GetHeight outside the map: quad %d, %d (%d quads)", x, y, quads);
        }
        if (quads <= 0) {
            return 0.0f;
        }
        x = ((x % quads) + quads) % quads;
        y = ((y % quads) + quads) % quads;
    }
#endif
    return map[x][y];
}

void FIELD::SetHeight(int x, int y, float z)
{
    if (x >= quads) {
        x -= quads;
    }
    if (y >= quads) {
        y -= quads;
    }
    map[x][y] = z < 0.0f ? 0.0f : z;
}

void FIELD::MakeField(int type)
{
    check.Fill(0);
    check2.Fill(0);
    check3.Fill(0);

    switch (type) {
    case 0:
        for (int i = 0; i < quads; i++) {
            for (int j = 0; j < quads; j++) {
                map[i][j] = fieldrand(64) & 0xFF;
            }
        }
        break;
    case 1:
        map.Fill(0.0f);
        break;
    }
}

static inline void SetMeshVertex(FIELD* field, ccModelDmaVertex* v, ccModelDmaColor* c, float scale, int x, int y, float& max, float& min)
{
    float h;
    float col[4];

    h = field->GetHeight(x, y);
    if (h > max) {
        max = h;
    }

    if (h < min) {
        min = h;
    }

    h = 4096.0f * (h / scale);
    v->z = h;
    field->GetColor(col, x, y);
    c->r = col[0];
    c->g = col[1];
    c->b = col[2];
}

static inline void SetMeshHeight(FIELD* field, ccModel* model, ccModelDmaVertex* vertexData, ccModelDmaColor* colorData, int x, int y)
{
    float min;
    float max;

    min = -5000.0f;
    max = 5000.0f;
    SetMeshVertex(field, &vertexData[0], &colorData[0], model->vertexScale, x - 1, y, max, min);
    SetMeshVertex(field, &vertexData[1], &colorData[1], model->vertexScale, x - 1, y - 1, max, min);
    SetMeshVertex(field, &vertexData[2], &colorData[2], model->vertexScale, x, y, max, min);
    SetMeshVertex(field, &vertexData[3], &colorData[3], model->vertexScale, x, y - 1, max, min);
    SetMeshVertex(field, &vertexData[4], &colorData[4], model->vertexScale, x, y, max, min);
    SetMeshVertex(field, &vertexData[5], &colorData[5], model->vertexScale, x - 1, y - 1, max, min);
    model->bbox->center[2] = (min + max) / 2.0f;
    model->bbox->vertex[0][2] = min;
    model->bbox->vertex[1][2] = max;
}

void FIELD::SetSmallMESH(int x, int y, ccModel* model)
{
    ccMmat* mat;
    ccModelDmaVertex* vertexData;
    ccModelDmaColor* colorData;

    mat = model->mmat;
    vertexData = mat->vertexData;
    colorData = mat->colorData;

    SetMeshHeight(this, model, vertexData, colorData, x, y);
#ifdef PC_PORT
    PC_VkInvalidateMesh(mat);
#endif
}

void FIELD::SetObjectPosition2(unsigned int x, unsigned int y, int w, int h, ccClump* clump, int flatflag, float z)
{
    int i;
    int j;

    if (!check.Contains(x, y)) {
        CC_HALT()
    }

    for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
            check[x + i][y + j] = flatflag + 1;
        }
    }
}

int FIELD::CheckArea(int x, int y, int x2, int y2)
{
    int i;
    int j;

    for (j = y; j < y2; j++) {
        for (i = x; i < x2; i++) {
            if (check[i][j] != 0) {
                return check[i][j];
            }
        }
    }

    return 0;
}

int FIELD::CheckAreaHeight(int x, int y, int w, int h)
{
    int i;
    int j;
    int k;
    float min = 65535.0f, max = -65535.0f;

    for (j = y * 2; j < (y + h) * 2; j++) {
        for (i = x * 2; i < (x + w) * 2; i++) {
            for (k = 0; k < 4; k++) {
                if (quad[i][j].pos[k][2] > max) {
                    max = quad[i][j].pos[k][2];
                }
                if (quad[i][j].pos[k][2] < min) {
                    min = quad[i][j].pos[k][2];
                }
            }
        }
    }

    if (max - min > 64.0f) {
        return 1;
    }
    return 0;
}

int FIELD::CheckMount(int x, int y, int x2, int y2)
{
    int i;
    int j;

    for (j = y; j < y2; j++) {
        for (i = x; i < x2; i++) {
            if (mnt[i][j] != 0) {
                return mnt[i][j];
            }
        }
    }

    return 0;
}

void FIELD::Flat(int x, int y, int w, int h)
{
    int i;
    int j;

    for (j = y * 2; j < h + y * 2; j++) {
        for (i = x * 2; i < w + x * 2; i++) {
            map[i >= quads ? i - quads : i][j >= quads ? j - quads : j] = 0.0f;
        }
    }
}

void FIELD::Hide(int x, int y, int w, int h)
{
    int i;
    int j;

    for (j = y; j < h + y; j++) {
        for (i = x; i < w + x; i++) {
            if (!check3.Contains(i, j)) {
                CC_HALT()
                continue;
            }
            check3[i][j] = 1;
        }
    }
}

void FIELD::CalcWorldMeshPosition(float* pos, int x, int y)
{
    pos[0] = kQuadUnits + kChipUnits * x;
    pos[1] = kQuadUnits + kChipUnits * y;
    pos[2] = 0.0f;
    pos[3] = 1.0f;
}

void FIELD::GetColor(float* n, int x, int y)
{
    sceVu0CopyVector(n, color[WrapQuad(x)][WrapQuad(y)]);
}

static inline tagQUAD* GetQuad(FIELD* field, int x, int y)
{
    return &field->quad[field->WrapQuad(x)][field->WrapQuad(y)];
}

void FIELD::CalcQuadVertexNormal()
{
    int i, j;
    sceVu0FVECTOR n, tmp;

    for (j = 0; j < quads; j++) {
        for (i = 0; i < quads; i++) {
            sceVu0AddVector(n, quad[i][j].face[0], quad[i][j].face[1]);
            sceVu0CopyVector(tmp, GetQuad(this, i - 1, j - 1)->face[0]);
            sceVu0AddVector(n, n, tmp);
            sceVu0CopyVector(tmp, GetQuad(this, i - 1, j - 1)->face[1]);
            sceVu0AddVector(n, n, tmp);

            sceVu0CopyVector(tmp, GetQuad(this, i - 1, j)->face[1]);
            sceVu0AddVector(n, n, tmp);

            sceVu0CopyVector(tmp, GetQuad(this, i + 1, j - 1)->face[0]);
            sceVu0AddVector(n, n, tmp);

            sceVu0DivVector(n, n, 6.0f);

            sceVu0Normalize(vn[i][j], n);
        }
    }
}

void FIELD::CalcVertexColor(float* ambient, ccDistantLight* light)
{
    int i, j;
    sceVu0FVECTOR direc;

    light->GetDirc(direc);

    for (i = 0; i < quads; i++) {
        for (j = 0; j < quads; j++) {
            Lambert(direc, vn[i][j], color[i][j], ambient, light->GetColor());
        }
    }
}

void FIELD::InitQuad()
{
    int i;
    int j;
    sceVu0FVECTOR ln;
    float x1;
    float y1;
    float z1;
    float x2;
    float y2;
    float z2;
    float x3;
    float y3;
    float z3;
    for (j = 0; j < quads; j++) {
        for (i = 0; i < quads; i++) {
            quad[i][j].pos[0][0] = kQuadUnits * i;
            quad[i][j].pos[0][1] = kQuadUnits * j;
            quad[i][j].pos[0][2] = GetHeight(i, j);

            quad[i][j].pos[1][0] = kQuadUnits * (i + 1);
            quad[i][j].pos[1][1] = kQuadUnits * j;
            quad[i][j].pos[1][2] = GetHeight(i + 1, j);

            quad[i][j].pos[2][0] = kQuadUnits * i;
            quad[i][j].pos[2][1] = kQuadUnits * (j + 1);
            quad[i][j].pos[2][2] = GetHeight(i, j + 1);

            quad[i][j].pos[3][0] = kQuadUnits * (i + 1);
            quad[i][j].pos[3][1] = kQuadUnits * (j + 1);
            quad[i][j].pos[3][2] = GetHeight(i + 1, j + 1);

            x1 = quad[i][j].pos[2][0];
            y1 = quad[i][j].pos[2][1];
            z1 = quad[i][j].pos[2][2];

            x2 = quad[i][j].pos[0][0];
            y2 = quad[i][j].pos[0][1];
            z2 = quad[i][j].pos[0][2];

            x3 = quad[i][j].pos[3][0];
            y3 = quad[i][j].pos[3][1];
            z3 = quad[i][j].pos[3][2];

            ln[0] = (y2 - y1) * (z3 - z2) - (z2 - z1) * (y3 - y2);
            ln[1] = (z2 - z1) * (x3 - x2) - (x2 - x1) * (z3 - z2);
            ln[2] = (x2 - x1) * (y3 - y2) - (y2 - y1) * (x3 - x2);
            ln[3] = 1.0f;
            sceVu0Normalize(quad[i][j].face[0], ln);

            x1 = quad[i][j].pos[1][0];
            y1 = quad[i][j].pos[1][1];
            z1 = quad[i][j].pos[1][2];

            x2 = quad[i][j].pos[3][0];
            y2 = quad[i][j].pos[3][1];
            z2 = quad[i][j].pos[3][2];

            x3 = quad[i][j].pos[2][0];
            y3 = quad[i][j].pos[2][1];
            z3 = quad[i][j].pos[2][2];

            ln[0] = (y2 - y1) * (z3 - z2) - (z2 - z1) * (y3 - y2);
            ln[1] = (z2 - z1) * (x3 - x2) - (x2 - x1) * (z3 - z2);
            ln[2] = (x2 - x1) * (y3 - y2) - (y2 - y1) * (x3 - x2);
            ln[3] = 1.0f;
            sceVu0Normalize(quad[i][j].face[1], ln);
        }
    }

    CalcQuadVertexNormal();
}

// Clamps a lit color component to the 0 to 255 range
static inline void ClampColor(float& c)
{
    if (c < 0.0f) {
        c = 0.0f;
    }
    else if (c > 255.0f) {
        c = 255.0f;
    }
}

void Lambert(float* light, float* n, float* color, float* ambient, float* lightcolor)
{
    int i;
    sceVu0FMATRIX m0;
    sceVu0FVECTOR lv;
    float w;
    sceVu0UnitMatrix(m0);
    sceVu0RotMatrixX(m0, m0, light[0]);
    sceVu0RotMatrixY(m0, m0, light[1]);
    sceVu0RotMatrixZ(m0, m0, light[2]);
    sceVu0ApplyMatrix(lv, m0, lightVector);
    sceVu0Normalize(lv, lv);

    w = sceVu0InnerProduct(n, lv);

    w *= -1.0f;
    if (w < 0.0f) {
        w = 0.0f;
    }

    for (i = 0; i < 3; i++) {
        color[i] = color[i] * (ambient[i] + w * lightcolor[i]);
        ClampColor(color[i]);
    }
}
