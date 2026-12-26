#include "libvu0.h"
#include "math.h"
#include "source/field.h"
#include "source/fieldmesh.h"
#include "source/player.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "pc_vk_render.h"

#include <algorithm>
#include <bit>

FIELD_MESH::FIELD_MESH()
{
    disp = 1;
    model = 0;
    mx = my = 0;
    ofs_x = ofs_y = 0.0f;
    pos[0] = pos[1] = pos[2] = 0.0f;
    rot[0] = rot[1] = rot[2] = 0.0f;
    return;
}

FIELD_MESH::~FIELD_MESH()
{
    if (model) {
        delete model;
    }
}

void FIELD_MESH::SetParent(FIELD* p)
{
    parent = p;
}

void FIELD_MESH::SetClump(ccStream* ccs, const char* name)
{
    model = new ccModel((ccModelChunk*)ccs->GetChunkAdrsF(name, 0));
    model->Duplicate(39);
}

void FIELD::Draw_Model(ccModel* model, float* position, float fade)
{
    if (fade <= 0.0f) {
        return;
    }
    sceVu0FMATRIX matrix;
    sceVu0UnitMatrix(matrix);
    sceVu0TransMatrix(matrix, matrix, position);

    ccDrawModelParam draw{};
    draw.local_world = &matrix;
    draw.layer = ccLayer::active;
    draw.view = draw.layer->view;
    draw.env = ccDrawEnv::active;
    draw.transparency = fade;
    draw.tex1 = std::bit_cast<ulong>(draw.env->tex1);
    draw.prim = 0x2C;
    model->Draw(&draw);
}

float FIELD::Draw_Fade(float distance)
{
    const int radius = PC_FieldRadius();
    const float remaining = (radius ? radius : 6) * kChipUnits - distance;
    const float width = radius > 8 ? 2400.0f : 500.0f;
    return remaining >= width ? 1.0f : fmaxf(remaining, 0.0f) / width;
}

void FIELD_MESH::draw()
{
    sceVu0FVECTOR local;
    ccTransPosW2P(local, pos);
    ccTransPosP2W(wp, local);

    ofs_x = local[0];
    ofs_y = local[1];
    if (dispSW) {
        const float distance = sqrt(ofs_x * ofs_x + ofs_y * ofs_y);
        FIELD::Draw_Model(model, wp, FIELD::Draw_Fade(distance));
    }
}

void FIELD_MESH::SetMESH2(int x, int y, int, int)
{
    auto* mat = model->mmat;
    minz = 5000.0f;
    maxz = -5000.0f;

    // Four quads share a 3x3 grid. Preserve strip flags and vertex alpha.
    struct Sample {
        s16 height;
        u8 red, green, blue;
        s8 nx, ny, nz;
    };
    Sample grid[9];
    const auto pack = [](float value) {
        return static_cast<s8>(std::clamp(value * 127.0f, -127.0f, 127.0f));
    };
    for (int row = 0; row < 3; ++row) {
        const int grid_y = parent->WrapQuad(2 * y + row);
        for (int column = 0; column < 3; ++column) {
            const int grid_x = parent->WrapQuad(2 * x + column);
            auto& sample = grid[3 * row + column];
            const float height = parent->map[grid_x][grid_y];
            minz = std::min(minz, height);
            maxz = std::max(maxz, height);
            sample.height = 4096.0f * (height / model->vertexScale);
            const float* color = parent->color[grid_x][grid_y];
            sample.red = color[0];
            sample.green = color[1];
            sample.blue = color[2];
            if (mat->normalData) {
                const float* normal = parent->vn[grid_x][grid_y];
                sample.nx = pack(normal[0]);
                sample.ny = pack(normal[1]);
                sample.nz = pack(normal[2]);
            }
        }
    }

    static constexpr u8 corners[] = { 3, 0, 4, 1, 4, 0, 4, 1, 5, 2, 5, 1, 6, 3, 7, 4, 7, 3, 7, 4, 8, 5, 8, 4 };
    int index = 0;
    for (u8 corner : corners) {
        const auto& sample = grid[corner];
        mat->vertexData[index].z = sample.height;
        auto& color = mat->colorData[index];
        color = { sample.red, sample.green, sample.blue, color.a };
        if (mat->normalData) {
            auto& normal = mat->normalData[index];
            normal = { sample.nx, sample.ny, sample.nz, normal.s };
        }
        ++index;
    }

    model->bbox->center[2] = (minz + maxz) / 2.0f;

    model->bbox->vertex[0][2] = minz;
    model->bbox->vertex[1][2] = maxz;
    PC_VkInvalidateMesh(mat);
}

void FIELD_MESH::RelocateMesh(int x, int y)
{
    mx = x;
    my = y;

    pos[0] = FIELD::kQuadUnits + FIELD::kChipUnits * x;
    pos[1] = FIELD::kQuadUnits + FIELD::kChipUnits * y;

    dispSW = parent->check3[x][y] != 1;
    SetMESH2(x, y, 2, 2);
}
