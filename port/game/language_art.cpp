#include "pc_artwork.h"
#include "pc_vk_render.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libcc3d.h"
#include "system/sysblt.h"
#include "system/syshelper.h"
#include <cstring>

extern ccStream* ccscRoot;

void PC_LocalizeArtwork(ccStream* stream, bool refresh)
{
    if (!PC_ArtActive(stream, stream->ccsName)) {
        return;
    }
    for (unsigned slot = 1; slot < stream->chunkIndexNum; ++slot) {
        const auto& entry = stream->chunkIndex[slot];
        if (!entry.chunk || (entry.path && entry.path[0] == '#')) {
            continue;
        }
        if (entry.ccstag == 0x800) {
            auto* model = static_cast<ccModelChunk*>(entry.chunk);
            auto* mesh = model->mmat;
            if (model->mmatNum == 1 && mesh && mesh->vertexNum == 4 && mesh->vertexData && mesh->stData) {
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
}
