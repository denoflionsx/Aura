#include "pc_artwork.h"
#include "pc_vk_render.h"
#include "../assets/language.h"
#include "system/anmctrl.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libcc3d.h"
#include "system/sysblt.h"
#include "system/syshelper.h"
#include <cstring>
#include <string_view>

extern ccStream* ccscRoot;

static void Align_Title_Labels(ccAnmChunk& animation, bool japanese)
{
    for (u32 index = 0; index < animation.indexNum; ++index) {
        const auto& entry = animation.indexTbl[index];
        if (!entry.index || !entry.ctrl || entry.ctrl->ccstag != 0x102) {
            continue;
        }
        auto* object = static_cast<ccAnmObjCtrl*>(entry.ctrl);
        if (object->flag.trans != 1 || !object->trans) {
            continue;
        }
        auto& position = *static_cast<ccAnmCtrlFVec3Fix*>(object->trans);
        const std::string_view name = entry.index->name;
        if (name == "EXT_xdtmen1n" || name == "EXT_xdtmen1nf") {
            position.x = japanese ? 18050.719f : 14072.106f;
        }
        else if (name == "EXT_xdtcc0") {
            position.x = japanese ? -2260.254f : 514.61f;
        }
        else if (name == "EXT_xdtcc1") {
            position.x = japanese ? 9258.771f : -11034.016f;
        }
        else if (name.starts_with("EXT_xdtver")) {
            position.x = japanese ? 22000 : 21500;
        }
        else if (name == "EXT_xdnihon") {
            position.x = japanese ? 20500 : 12954.61f;
            position.y = japanese ? 4700 : -17357.264f;
        }
    }
}

static void Align_Title_Artwork(std::string_view name, ccMmatChunk& mesh, std::string_view language)
{
    auto* vertex = mesh.vertexData;
    auto* uv = mesh.stData;
    const bool japanese = language == "japanese";
    const bool korean = language == "korean";

    // The Japanese edition label replaces the year suffix. Its mesh is separate on Japanese discs.
    if (name == "MDL_xdnihon" && mesh.vertexNum == 4) {
        const s16 half_width = japanese ? 2077 : 960;
        const s16 half_height = japanese ? 519 : 656;
        vertex[0].x = vertex[1].x = -half_width;
        vertex[2].x = vertex[3].x = half_width;
        vertex[0].y = vertex[2].y = half_height;
        vertex[1].y = vertex[3].y = -half_height;
        uv[0].s = uv[1].s = japanese ? 143 : 207;
        uv[2].s = uv[3].s = japanese ? 245 : 254;
    }
    if (name == "MDL_xdtcc0" && mesh.vertexNum >= 4) {
        uv[2].s = uv[3].s = japanese ? 254 : 253;
    }
    if (mesh.vertexNum != 8) {
        return;
    }
    if (name == "MDL_xdtcc0") {
        vertex[4].x = vertex[6].x = japanese ? 6729 : 3590;
        vertex[5].x = vertex[7].x = japanese ? 4652 : 2630;
        vertex[4].y = vertex[5].y = japanese ? 5255 : -328;
        vertex[6].y = vertex[7].y = japanese ? 5774 : 328;
        uv[5].s = uv[7].s = japanese ? 143 : 207;
        uv[4].s = uv[6].s = japanese ? 245 : 254;
    }
    else if (name == "MDL_xdthelpb") {
        const s16 extra = japanese || language == "english" || language == "pal" ? 0 : 166;
        vertex[2].x = vertex[3].x = vertex[4].x = vertex[5].x = extra;
        vertex[6].x = vertex[7].x = 2064 + extra;
    }
    else if (name == "MDL_xdthelp1" || name == "MDL_xdthelp4") {
        // The unused second quad stretches the end of another caption on translated sheets.
        vertex[6] = vertex[4];
        vertex[7] = vertex[5];
        if (name == "MDL_xdthelp4") {
            uv[0].t = uv[2].t = japanese ? 31 : 34;
        }
    }
    else if (name == "MDL_xdthelp2" || name == "MDL_xdthelp3") {
        // Korean splits a word across the two quads.
        const bool board = name == "MDL_xdthelp2";
        uv[1].t = uv[3].t = (board ? 128 : 64) + (japanese ? 1 : 0);
        const s16 end = board ? 242 : 243;
        uv[2].s = uv[3].s = uv[6].s = uv[7].s = korean ? end : 254;
        uv[4].s = uv[5].s = korean ? 3 : 1;
    }
}

void PC_LocalizeArtwork(ccStream* stream, bool refresh)
{
    const bool title = !std::strcmp(stream->ccsName, "xdttopen0");
    if (!title && !PC_ArtActive(stream, stream->ccsName)) {
        return;
    }
    const std::string_view language = title ? assets::language_pictures() : std::string_view{};
    for (unsigned slot = 1; slot < stream->chunkIndexNum; ++slot) {
        const auto& entry = stream->chunkIndex[slot];
        if (!entry.chunk || (entry.path && entry.path[0] == '#')) {
            continue;
        }
        if (title && entry.ccstag == 0x700) {
            Align_Title_Labels(*static_cast<ccAnmChunk*>(entry.chunk), language == "japanese");
            continue;
        }
        if (entry.ccstag == 0x800) {
            auto* model = static_cast<ccModelChunk*>(entry.chunk);
            auto* mesh = model->mmat;
            if (model->mmatNum != 1 || !mesh->vertexData || !mesh->stData) {
                continue;
            }
            if (title) {
                Align_Title_Artwork(entry.name, *mesh, language);
            }
            if (mesh->vertexNum == 4) {
                unsigned char quad[44] {};
                std::memcpy(quad + 4, mesh->vertexData, 24);
                std::memcpy(quad + 28, mesh->stData, 16);
                if (PC_ArtPatch(stream, stream->ccsName, slot, quad, sizeof(quad))) {
                    std::memcpy(mesh->vertexData, quad + 4, 24);
                    std::memcpy(mesh->stData, quad + 28, 16);
                }
            }
            continue;
        }

        auto* texture = entry.ccstag == 0x300 ? static_cast<ccTexChunk*>(entry.chunk) : nullptr;
        auto* palette = entry.ccstag == 0x400 ? static_cast<ccClutChunk*>(entry.chunk) : nullptr;
        if (!texture && !palette) {
            continue;
        }
        if (title && texture && !std::strcmp(entry.name, "TEX_xdtcomo3")) {
            // The Japanese disc alpha-tests the soft edges of selected text.
            texture->flag |= 8;
        }
        auto* pixels = texture ? texture->bltData : palette->bltData;
        if (pixels) {
            if (PC_ArtPatch(stream, stream->ccsName, slot, pixels->dataAdrs, pixels->dataSize * 16)) {
                PC_VkInvalidateTex(pixels);
            }
        }
        else if (refresh) {
            unsigned size;
            const auto* bytes = PC_ArtPixels(stream, stream->ccsName, slot, size);
            if (!bytes) {
                continue;
            }
            ccBltData upload;
            if (texture) {
                upload.Init(0, texture->psm, texture->w, texture->h);
                upload.SetBuffAdrs(texture->tex0.TBP0);
            }
            else {
                upload.Init(1, palette->cpsm, palette->w, palette->h);
                upload.SetBuffAdrs(palette->tex0.CBP);
            }
            if (upload.dataAdrs && upload.dataSize * 16 == size) {
                std::memcpy(upload.dataAdrs, bytes, size);
                upload.LoadData();
            }
        }
    }
}

void PC_UpdateDesktopLabels();

void PC_RefreshLanguage()
{
    PC_UpdateDesktopLabels();
    for (auto* stream = ccscRoot; stream; stream = stream->next) {
        PC_LocalizeArtwork(stream, true);
    }
    PC_VkInvalidateQuads();
}
