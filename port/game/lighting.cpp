#include "../ps2/cdvd.h"
#include "../ps2/holiday_textures.h"
#include "../ps2/memory.h"
#include "../render/color.h"
#include "../render/draw_flags.h"
#include "../render/geometry.h"
#include "pc_timestep.h"
#include "pc_vk_render.h"
#include "source/common.h"
#include "source/dungeon.h"
#include "source/gamectrl.h"
#include "source/party.h"
#include "source/gimmick.h"
#include "source/mother.h"
#include "source/world_man.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/ringbuff.h"
#include "system/sysblt.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/thread.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <span>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <vector>

extern const ccStream* gDrawingStream;
extern const void* g_pc_vk_cur_obj;

struct LightBounds {
    float Center[3], Spacing, FloorZ;
};

static void Area_Lights(DUNGEON* dungeon);
static LightBounds Scene_Bounds(const ccStream* stream, const DUNGEON* dungeon);
static uint64_t Compute_Scene_Key(const ccStream* stream, const DUNGEON* dungeon, const LightBounds& bounds);
static WORLD* Active_Field();
static DUNGEON* Active_Dungeon();

struct SeenWorldTransform {
    std::array<float, 16> World;
    uint64_t Hash;
    uint32_t Frame;
    bool Moving;
};

static uint64_t sPropScene = 0;
static std::unordered_map<const void*, SeenWorldTransform> sSeenWorld;

static uint64_t Hash_Mix(uint64_t hash, uint64_t value)
{
    return (hash ^ value) * 1099511628211ull;
}

static uint64_t Hash_String(uint64_t hash, const char* text)
{
    if (!text) {
        return hash;
    }
    for (const unsigned char* cursor = reinterpret_cast<const unsigned char*>(text); *cursor; ++cursor) {
        hash = Hash_Mix(hash, *cursor);
    }
    return hash;
}

static uint64_t Prop_Stable_Hash(const ccModel& model)
{
    uint64_t hash = 14695981039346656037ull;
    const auto* object = static_cast<const ccObj*>(g_pc_vk_cur_obj);
    if (object && object->index && object->index->name[0]) {
        hash = Hash_String(hash, object->index->name);
    }
    if (model.index) {
        hash = Hash_String(hash, model.index->name);
        hash = Hash_String(hash, model.index->path);
    }
    hash = Hash_Mix(hash, model.mmatNum);
    if (model.mmatNum > 0 && model.mmat) {
        hash = Hash_Mix(hash, model.mmat[0].vertexNum);
    }
    return hash;
}

static uint64_t Set_Prop_Scene(const ccStream* stream, const DUNGEON* dungeon, const LightBounds& bounds)
{
    constexpr uint64_t scrolling = 1ull << 63;
    const uint64_t key = (Compute_Scene_Key(stream, dungeon, bounds) & ~scrolling) | (Active_Field() ? scrolling : 0);
    if (key != sPropScene) {
        sPropScene = key;
        sSeenWorld.clear();
    }
    return key;
}

class ChunkLabel {
public:
    explicit ChunkLabel(const char* name)
    {
        size_t length = 0;
        while (length < sizeof(ccChunkName) && name[length]) {
            const char letter = name[length];
            text[length++] = letter >= 'A' && letter <= 'Z' ? letter + ('a' - 'A') : letter;
        }
        text[length] = 0;
    }

    bool Contains(std::initializer_list<const char*> words) const
    {
        for (auto word : words) {
            if (std::strstr(text, word)) {
                return true;
            }
        }
        return false;
    }

private:
    char text[sizeof(ccChunkName) + 1];
};

static bool Fixed_Scenery(const ccModel& model)
{
    return model.index && ChunkLabel(model.index->name).Contains({ "flo", "flr", "gnd", "bac", "sky", "moo", "clo" });
}

// In-memory cutscenes have keys instead of animation controllers. Classify each prop before its first visible frame.
void PC_Mark_Moving_Props(const ccStream& stream)
{
    char* data;
    const auto bytes = stream.readBuff->CheckReadBlock(&data);
    std::span frames(data, bytes);
    ps2::HostAllocScope host_alloc;
    std::vector<CCSTRM_FSET_OBJ> previous(stream.chunkIndexNum);
    constexpr size_t transform = offsetof(CCSTRM_FSET_OBJ, transparency) - offsetof(CCSTRM_FSET_OBJ, tx);
    struct Chunk {
        u16 Tag;
        u16 Flags;
        u32 Words;
    } header;
    while (frames.size() >= sizeof(header)) {
        std::memcpy(&header, frames.data(), sizeof(header));
        frames = frames.subspan(sizeof(header));
        if (header.Words > frames.size() / sizeof(u32)) {
            break;
        }
        const auto* payload = frames.data();
        frames = frames.subspan(header.Words * sizeof(u32));
        if (header.Tag != 0x101 || header.Words != sizeof(CCSTRM_FSET_OBJ) / sizeof(u32)) {
            continue;
        }
        CCSTRM_FSET_OBJ key;
        std::memcpy(&key, payload, sizeof(key));
        if (key.myID >= previous.size() || stream.anmIndex[key.myID].ccstag != 0x100) {
            continue;
        }
        auto* object = static_cast<ccObj*>(stream.anmIndex[key.myID].subst);
        if (!object || !object->model || object->modifier || object->AnimatedTransform) {
            continue;
        }
        auto& last = previous[key.myID];
        if ((last.dispSW & key.dispSW & 1) && last.transparency > 0 && key.transparency > 0 && std::memcmp(&last.tx, &key.tx, transform) != 0) {
            const float shift = std::max({ std::abs(key.tx - last.tx), std::abs(key.ty - last.ty), std::abs(key.tz - last.tz) });
            if (shift < 250 && !Fixed_Scenery(*object->model)) {
                object->AnimatedTransform = true;
            }
        }
        last = key;
    }
}

static bool Detect_Moving_World_Prop(const ccModel& model, const sceVu0FMATRIX world)
{
    // A draw list shares its room and light grid.
    static uint32_t sLastFrame = ~0u;
    static const ccStream* sLastStream = nullptr;
    const auto frame = PC_RenderFrameCount();
    if (sLastFrame != frame || sLastStream != gDrawingStream) {
        const auto* dungeon = Active_Dungeon();
        Set_Prop_Scene(gDrawingStream, dungeon, Scene_Bounds(gDrawingStream, dungeon));
        sLastFrame = frame;
        sLastStream = gDrawingStream;
    }
    ps2::HostAllocScope host_alloc;
    const void* key = g_pc_vk_cur_obj ? g_pc_vk_cur_obj : static_cast<const void*>(&model);
    auto [entry, first] = sSeenWorld.try_emplace(key);
    auto& state = entry->second;
    if (first) {
        if (Fixed_Scenery(model)) {
            return false;
        }
        state.Hash = Prop_Stable_Hash(model);
        state.Moving = PC_VkAutoDynIsKnown(sPropScene, state.Hash);
    }
    if (state.Moving || !state.Hash || (!first && state.Frame == frame)) {
        return state.Moving;
    }
    std::array<float, 16> current;
    std::memcpy(current.data(), world, sizeof(current));
    if (!first) {
        float shift = 0.0f;
        for (size_t index = 0; index < current.size(); ++index) {
            shift = std::max(shift, std::abs(current[index] - state.World[index]));
        }
        // Large jumps between cuts move the set.
        if (shift > 1e-3f && shift < 250.0f) {
            state.Moving = true;
            PC_VkAutoDynRecord(sPropScene, state.Hash);
            return true;
        }
    }
    state.World = current;
    state.Frame = frame;
    return false;
}

static bool Is_Enclosed_Interior(const ccStream* stream, const DUNGEON* dungeon)
{
    if (dungeon && dungeon->type < 8) {
        return true;
    }
    if (stream) {
        return ccCmpChunkName(stream->ccsName, "str0090") || ccCmpChunkName(stream->ccsName, "str0240") ||
               ccCmpChunkName(stream->ccsName, "str0250") || ccCmpChunkName(stream->ccsName, "str0300") ||
               ccCmpChunkName(stream->ccsName, "str0301");
    }
    if (!worldman || !game) {
        return false;
    }
    if (worldman->eventAreaFlag || worldman->flag == 1) {
        const int area = worldman->eventAreaNumber;
        if (area == 43 || area == 126) {
            return true;
        }
        if ((area == 15 || area == 16) && game->GetBlock() == 1) {
            return true;
        }
    }
    return false;
}

static bool Is_Backdrop_Layer(const ccDrawModelParam& parameters)
{
    if (gDrawingStream || !worldman || parameters.env != cc3d) {
        return false;
    }
    for (const auto* layer : worldman->bgLayer) {
        if (layer && parameters.layer == layer) {
            return true;
        }
    }
    return false;
}

static bool Is_Secondary_Backdrop(const ccModel& model)
{
    return model.index && ChunkLabel(model.index->name).Contains({ "clo", "mou", "moo", "dat" });
}

static bool Scene_View(const ccDrawModelParam& parameters)
{
    if (gDrawingStream) {
        return parameters.env == gDrawingStream->drawEnv && parameters.view == gDrawingStream->defaultLayer->view;
    }
    return worldman && parameters.env == cc3d && parameters.view == sysLayer.view && parameters.layer != worldman->charLayer;
}

static bool Painted_Backdrop(const ccModel& model)
{
    if (!model.index) {
        return false;
    }
    const std::string_view name(model.index->name);
    if (name.size() >= 12 && name.starts_with("MDL_se")) {
        const auto suffix = name.substr(9, 3);
        return suffix == "ba1" || suffix == "bg1" || suffix == "bac" || suffix == "clo" || suffix == "dom" || suffix == "moo";
    }
    if (name.size() >= 10 && (name.starts_with("MDL_sr") || name.starts_with("MDL_sf"))) {
        return ChunkLabel(name.data() + 6).Contains({ "bac", "sky", "clo", "bg" });
    }
    if (gDrawingStream && name.size() >= 7 && name.starts_with("MDL_")) {
        return ChunkLabel(name.data() + 4).Contains({ "bac", "sky", "dom", "clo", "bg1", "bg2", "mou", "moo" });
    }
    return false;
}

static bool Is_Foliage(const char* text)
{
    const ChunkLabel name(text);
    return !name.Contains({ "stre", "trea" }) &&
           name.Contains({ "tree", "tre0", "tre1", "tre2", "leaf", "bush", "foli", "hana", "kusa", "shru", "plnt" });
}

static bool Is_Water(const char* name)
{
    return ChunkLabel(name).Contains({ "water", "wat0", "wat1", "wat2", "wat3", "wat4", "_wat", "f_8s40_" });
}

static const ccChunkIndex* Texture_Index(const ccMaterial* material)
{
    return material && material->tex.texChunk ? material->tex.texChunk->index : nullptr;
}

static bool Matches_Model(const ccModel& model, bool (*match)(const char*), bool textures)
{
    if (model.index && match(model.index->name)) {
        return true;
    }
    for (int index = 0; index < model.mmatNum; ++index) {
        const auto* material = model.mmat[index].material;
        if (!material || (index && model.mmat[index - 1].material == material)) {
            continue;
        }
        if (material->chunk && material->chunk->index && match(material->chunk->index->name)) {
            return true;
        }
        const auto* texture = textures ? Texture_Index(material) : nullptr;
        if (texture && match(texture->name)) {
            return true;
        }
    }
    return false;
}

static std::string_view Chunk_Path(const ccChunkIndex& chunk)
{
    std::string_view path = chunk.path ? chunk.path : "";
    if (path.starts_with(' ') || path.starts_with('#')) {
        path.remove_prefix(1);
    }
    return path;
}

static unsigned int Costume_Tags(std::string_view texture, std::string_view path)
{
    struct Costume {
        std::string Texture, Cast;
        unsigned int Mask, Hair;
    };
    static const auto costumes = [] {
        ps2::HostAllocScope host;
        std::vector<Costume> rows;
        std::vector<uint8_t> bytes;
        if (ps2::cdvd_read_file("textures/lighting/costumes.txt", &bytes)) {
            std::istringstream file(std::string(bytes.begin(), bytes.end()));
            Costume row;
            while (file >> row.Texture >> row.Cast >> row.Mask >> row.Hair) {
                if (row.Mask >= 1 && row.Mask <= 64 && row.Hair >= 1 && row.Hair <= 40) {
                    rows.push_back(row);
                }
            }
            std::sort(rows.begin(), rows.end(), [](const Costume& a, const Costume& b) { return a.Texture < b.Texture; });
        }
        return rows;
    }();
    if (costumes.empty()) {
        return 0;
    }
    // Several residents and SIGN guests reuse party texture names with different UVs.
    const bool variant = texture.size() > 2 && texture[texture.size() - 2] == 'v' && texture.back() >= '1' && texture.back() <= '9';
    if (variant) {
        texture.remove_suffix(2);
    }
    const std::string_view cast = variant || path.starts_with("c\\town\\") ? "Town" : path.starts_with("c\\sig\\") ? "Guest" : "Party";
    auto outfit = std::lower_bound(costumes.begin(), costumes.end(), texture, [](const Costume& row, std::string_view key) {
        return row.Texture < key;
    });
    for (; outfit != costumes.end() && outfit->Texture == texture; ++outfit) {
        if (outfit->Cast == "Any" || outfit->Cast == cast) {
            return MeshFlag::Costume(outfit->Mask, outfit->Hair);
        }
    }
    return 0;
}

// Event and boss projects include sets, projections and particle cards.
static unsigned int Actor_Tags(const ccChunkIndex& texture, std::string_view path, unsigned int actor)
{
    const std::string_view label(texture.name);
    if (!label.starts_with("TEX_")) {
        return actor;
    }
    if (path.starts_with("s\\d\\") || label == "TEX_se4_6ob3_1" || label == "TEX_ex04stag" || label == "TEX_ex8dom") {
        return 0;
    }
    if (label == "TEX_cube_eff" || label.starts_with("TEX_face_aur") || path.starts_with("x\\effect\\") || path.starts_with("x\\filter\\")) {
        return MeshFlag::FogOnly;
    }
    if (!path.starts_with("d\\") && !path.starts_with("e\\x\\")) {
        return actor;
    }
    if (ChunkLabel(texture.name).Contains({ "bod", "eye", "paint", "swh", "fac", "cmia", "eud1down",
            "bra", "br_", "core", "hibn", "mon", "ivy", "seed", "ex8bri" })) {
        return actor;
    }
    return MeshFlag::FogOnly;
}

static unsigned int Material_Tags(const ChunkLabel& label)
{
    unsigned int tags = 0;
    if (label.Contains({ "face", "kao", "head", "eye", "mouth" })) {
        tags |= MeshFlag::FaceHead;
    }
    if (label.Contains({ "hair", "kami" })) {
        tags |= MeshFlag::Hair;
    }
    if (label.Contains({ "metal", "swo", "swd", "blade", "shld", "shie", "axe" })) {
        tags |= MeshFlag::Metal;
    }
    return tags;
}

static int Head_Bone(const ccModel& model)
{
    if (!(model.type & 4) || !model.objTbl) {
        return -1;
    }
    for (unsigned int index = 0; index < model.objNum; ++index) {
        const auto* coordinate = model.objTbl[index];
        const auto* object = coordinate && coordinate->ccstag == 0x100 ? static_cast<const ccObj*>(coordinate) : nullptr;
        if (object && object->index && ChunkLabel(object->index->name).Contains({ " head" })) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

static unsigned int Actor_Material(const ccMaterial* material, unsigned int flags)
{
    if (!material) {
        return flags;
    }
    if (const auto* texture = Texture_Index(material)) {
        const auto path = Chunk_Path(*texture);
        flags = Actor_Tags(*texture, path, flags);
        if (!(flags & MeshFlag::Actor)) {
            return flags;
        }
        flags |= Material_Tags(ChunkLabel(texture->name));
        if (flags & MeshFlag::HeadLocal) {
            flags |= Costume_Tags(texture->name, path);
        }
    }
    if (material->chunk && material->chunk->index) {
        flags |= Material_Tags(ChunkLabel(material->chunk->index->name));
    }
    return flags;
}

static bool Tag_Actor(const ccModel& model)
{
    if (!model.index) {
        return false;
    }
    const auto path = Chunk_Path(*model.index);
    const char* name = model.index->name;
    const std::string_view label(name);
    const bool enemy = path.starts_with("e\\") && !path.starts_with("e\\x\\x\\") && path.find("\\se") == std::string_view::npos;
    const bool character = path.starts_with("c\\");
    const bool staged = gDrawingStream && path.starts_with("d\\")
        && (label.starts_with("MDL_c") || label.starts_with("MDL_e") || label.starts_with("MDL_1") || path.find("bod") != std::string_view::npos
            || label.starts_with("MDL_t0mia") || label == "MDL_har_1" || label.starts_with("MDL_aur_face"));
    const bool resident = label.starts_with("MDL_xgfood") || label == "MDL_xgwater1" || label == "MDL_xgwater2"
        || label.starts_with("MDL_sft5rei") || label == "MDL_sft5sant" || label == "MDL_sft5sled" || label == "MDL_sft5brid" || label == "MDL_srzdog1";
    if (!character && !enemy && !staged && !resident) {
        return false;
    }

    const ChunkLabel lower(name);
    unsigned int flags = MeshFlag::Actor | Material_Tags(lower);
    if (enemy || (staged && label.starts_with("MDL_e") && label != "MDL_elkbody" && label != "MDL_ebu2body")) {
        flags |= MeshFlag::Enemy;
    }
    if (path.starts_with("c\\w\\") || lower.Contains({ "swh" }) || (label.starts_with("MDL_cw") && name[6] >= '0' && name[6] <= '9')) {
        flags |= MeshFlag::Metal;
    }
    if (lower.Contains({ "fac", "hed", "beafn", "sorfn", "bt0nf", "c1ha2f" })) {
        flags |= MeshFlag::FaceHead;
    }
    const int head_bone = Head_Bone(model);
    const bool face = !(model.type & 4) && (flags & MeshFlag::FaceHead) && !(flags & MeshFlag::Enemy);
    const bool upright = face && model.bbox && (model.bbox->center[2] > 60.0f || label.starts_with("MDL_caurhed"));
    const bool head_space = !(flags & MeshFlag::Enemy) && (head_bone >= 0 || (face && !upright));
    if (head_space) {
        flags |= MeshFlag::HeadLocal;
    }
    unsigned int material_tags = 0;
    for (int index = 0; index < model.mmatNum; ++index) {
        const auto& part = model.mmat[index];
        const auto* material = part.material;
        if (!index || model.mmat[index - 1].material != material) {
            material_tags = Actor_Material(material, flags);
        }
        const void* mesh_key = (model.type & 4) ? part.csBoneData : &part;
        if (!(material_tags & MeshFlag::Actor)) {
            PC_VkLightMeshTag(mesh_key, material_tags, -1);
            continue;
        }
        unsigned int tags = material_tags;
        if (head_bone >= 0 && !part.offsetNum && part.csBoneData && part.csBoneSize >= 3) {
            // mc03m stores the VU matrix address in the first single-bone packet.
            const unsigned int address = static_cast<const unsigned int*>(part.csBoneData)[8];
            const unsigned int bone = (address - 20u) / 4u;
            if (static_cast<int>(bone) == head_bone) {
                tags |= MeshFlag::FaceHead;
            }
        }
        PC_VkLightMeshTag(mesh_key, tags, head_bone);
        if (upright) {
            PC_VkUprightFace(mesh_key, model.bbox->vertex);
        }
    }
    return true;
}

// A town texture's mean colour as the holidays' season paints it, or 0: it isn't painted.
static unsigned int Season_Color(const ccMmat& part)
{
    const auto* texture = part.material ? part.material->tex.texChunk : nullptr;
    const auto* palette = part.material ? part.material->tex.clutChunk : nullptr;
    if (!texture || !texture->index || std::strncmp(texture->index->name, "TEX_sr", 6) != 0 || texture->psm != SCE_GS_PSMT8 || !texture->bltData ||
        !palette || palette->cpsm != SCE_GS_PSMCT32 || !palette->bltData || palette->bltData->dataSize < 64) {
        return 0;
    }
    const unsigned int width = texture->w;
    const unsigned int height = texture->h;
    if (!width || !height || width * height > texture->bltData->dataSize * 16u) {
        return 0;
    }
    return gs::holiday::painted_mean(width, height, reinterpret_cast<const unsigned char*>(texture->bltData->dataAdrs),
        reinterpret_cast<const unsigned int*>(palette->bltData->dataAdrs));
}

struct SurfacePalette {
    const unsigned int* Colors = nullptr;
    unsigned int Count = 0;
    unsigned int Season = 0;
};

// The colours a surface's light goes by: its palette's or, painted for the season, that one colour.
static void Read_Palette(SurfacePalette& palette, const ccModel& model, const ccMmat& part)
{
    if (model.type & 0x400) {
        return;
    }
    palette.Season = Season_Color(part);
    if (palette.Season) {
        palette.Colors = &palette.Season;
        palette.Count = 1;
        return;
    }
    const auto* chunk = part.material->tex.clutChunk;
    if (chunk && chunk->cpsm == SCE_GS_PSMCT32 && chunk->bltData) {
        palette.Colors = reinterpret_cast<const unsigned int*>(chunk->bltData->dataAdrs);
        palette.Count = chunk->bltData->dataSize * 4;
    }
}

static void Sample_Sky_Model(const ccModel& model, const sceVu0FMATRIX world)
{
    for (int index = 0; index < model.mmatNum; ++index) {
        const auto& part = model.mmat[index];
        if (!part.vertexData || !part.material) {
            continue;
        }
        PC_VkLightMeshTag(&part, MeshFlag::Sky, -1);
        PC_VkLightBackdrop(&part);
        SurfacePalette palette;
        Read_Palette(palette, model, part);
        PC_VkLightSkySample(
            world,
            model.vertexScale,
            reinterpret_cast<const short*>(part.vertexData),
            reinterpret_cast<const unsigned char*>(part.colorData),
            part.vertexNum,
            palette.Colors,
            palette.Count
        );
    }
}

static void Tag_Model_Parts(const ccModel& model, unsigned int flags)
{
    if (!flags) {
        return;
    }
    for (int index = 0; index < model.mmatNum; ++index) {
        PC_VkLightMeshTag(&model.mmat[index], flags, -1);
    }
}

static void Mark_Backdrop_Only(const ccModel& model)
{
    for (int index = 0; index < model.mmatNum; ++index) {
        PC_VkLightBackdrop(&model.mmat[index]);
    }
}

static bool Casts_Shadow(const ccModel& model)
{
    return !(model.type & 4) && (model.test & 0x10000) && (model.test & 0x300F) != 0x1001 && model.alpha.D == 1 && model.alpha.B == 1;
}

static void Record_Dynamic_Casters(const ccModel& model, const sceVu0FMATRIX world, float transparency)
{
    if (!Casts_Shadow(model)) {
        return;
    }
    for (int index = 0; index < model.mmatNum; ++index) {
        const auto& part = model.mmat[index];
        if (!part.vertexData || !part.material || part.material->transparency * transparency < 0.5f) {
            continue;
        }
        PC_VkLightDynamicCaster(&part, world);
    }
}

static ROOTTOWN* Active_Town()
{
    return !gDrawingStream && worldman && game && game->GetArea() == 0 ? worldman->roottown : nullptr;
}

static WORLD* Active_Field()
{
    return !gDrawingStream && worldman && game && game->GetArea() == 1 && !worldman->eventAreaFlag ? worldman->world : nullptr;
}

static DUNGEON* Active_Dungeon()
{
    return !gDrawingStream && worldman ? worldman->Current_Dungeon() : nullptr;
}

static PcVkGround Grass_Texture(const ccMmat& part, int quadrant, bool tree, bool spring = false)
{
    const auto* texture = part.material ? part.material->tex.texChunk : nullptr;
    const auto* palette = part.material ? part.material->tex.clutChunk : nullptr;
    if (!texture || !texture->index || !part.stData || texture->psm != SCE_GS_PSMT8 || !texture->bltData || !palette || palette->cpsm != SCE_GS_PSMCT32 || !palette->bltData) {
        return {};
    }
    const unsigned int width = texture->w;
    const unsigned int height = texture->h;
    if (!width || !height || width * height > texture->bltData->dataSize * 16u || palette->bltData->dataSize < 64) {
        return {};
    }
    const auto* field = Active_Field();
    return {
        texture->index->name, reinterpret_cast<const unsigned char*>(texture->bltData->dataAdrs),
        reinterpret_cast<const unsigned int*>(palette->bltData->dataAdrs), reinterpret_cast<const unsigned short*>(part.stData),
        width, height, field && field->isHacked != 2, quadrant, field && field->field ? field->field->chips : 0,
        tree, spring, field || Active_Dungeon() ? worldman->fieldSeed : 0u, 0, nullptr, nullptr
    };
}

static const ccMmat* Grass_Cards(const ccModel& model)
{
    for (int index = 0; index < model.mmatNum; ++index) {
        const auto& part = model.mmat[index];
        const auto* texture = Texture_Index(part.material);
        if (!texture || !part.vertexData || !part.stData || part.vertexNum % 4 != 0) {
            continue;
        }
        const std::string_view name(texture->name);
        if (!name.starts_with("TEX_s")) {
            continue;
        }
        static constexpr std::string_view atlases[] = {
            "TEX_sfaobj_j", "TEX_sfaobj2_j", "TEX_sfbobj1_f", "TEX_sfbobj2_b", "TEX_sfcobj1_h", "TEX_sfcobj2_f", "TEX_sfdobj1_i", "TEX_sfdobj2_b",
            "TEX_sfgobj_k", "TEX_sfgobj2_5", "TEX_sfhobj1_b", "TEX_sfhobj2_c", "TEX_sfiobj1_f", "TEX_sfiobj2_g", "TEX_sfkobj1_d", "TEX_sfkobj2_a",
            "TEX_sfmobj1_c", "TEX_sfmobj2_f", "TEX_sfpobj_a", "TEX_sfpobj2_a", "TEX_sf6obj_c", "TEX_sr6obj_c"
        };
        if (std::find(std::begin(atlases), std::end(atlases), name) != std::end(atlases)) {
            return &part;
        }
    }
    return nullptr;
}

static void Capture_Model(const ccModel& model, const sceVu0FMATRIX world, float transparency, bool baked_field = false, const FCOVER* cover = nullptr, bool tree = false)
{
    if (!Casts_Shadow(model)) {
        return;
    }
    const bool background = !baked_field && Painted_Backdrop(model);
    if ((model.type & 0x203) != 0) {
        if (!background) {
            Record_Dynamic_Casters(model, world, baked_field ? 1.0f : transparency);
        }
        else {
            Mark_Backdrop_Only(model);
        }
        return;
    }
    if (background) {
        if (Is_Enclosed_Interior(gDrawingStream, Active_Dungeon()) || Is_Secondary_Backdrop(model)) {
            Mark_Backdrop_Only(model);
        }
        else {
            Sample_Sky_Model(model, world);
        }
        return;
    }
    const bool grass = PC_VkGrassEnabled();
    const bool spring = grass && baked_field && model.index && std::strstr(model.index->name, "4lak1");
    // The third palm includes its own sand tile.
    tree = tree || (grass && baked_field && model.index && std::strcmp(model.index->name, "MDL_sfd4tre3") == 0);
    const auto* plants = grass && model.mmatNum > 1 ? Grass_Cards(model) : nullptr;
    for (int index = 0; index < model.mmatNum; ++index) {
        const auto& part = model.mmat[index];
        if (!part.vertexData || !part.normalData || !part.colorData || !part.material) {
            continue;
        }
        if (!baked_field && part.material->transparency * transparency < 0.95f) {
            continue;
        }
        SurfacePalette palette;
        Read_Palette(palette, model, part);
        PcVkGround ground[2] {};
        if (grass && !palette.Season) { // (nothing grows through a holiday's snow)
            ground[0] = Grass_Texture(part, -1, tree, spring);
            if (plants && plants != &part && ground[0].Pixels) {
                ground[0].PlantVertices = reinterpret_cast<const short*>(plants->vertexData);
                ground[0].PlantCoordinates = reinterpret_cast<const unsigned short*>(plants->stData);
                ground[0].PlantCount = plants->vertexNum;
            }
            if (cover && cover->model && cover->model->mmatNum) {
                const int quadrant = (cover->pos[0] > 0.0f ? 1 : 0) + (cover->pos[1] > 0.0f ? 2 : 0);
                ground[1] = Grass_Texture(cover->model->mmat[0], quadrant, tree);
                ground[1].Coordinates = ground[0].Coordinates;
            }
        }
        PC_VkLightSurface(
            &part,
            world,
            model.vertexScale,
            reinterpret_cast<const short*>(part.vertexData),
            reinterpret_cast<const signed char*>(part.normalData),
            reinterpret_cast<const unsigned char*>(part.colorData),
            part.vertexNum,
            palette.Colors,
            palette.Count,
            ground[0].Pixels ? ground : nullptr
        );
    }
}

static bool Model_In_Clump(const ccClump* clump, const ccModel* model)
{
    if (!clump || !clump->objTbl) {
        return false;
    }
    for (unsigned index = 0; index < clump->objNum; ++index) {
        const auto* object = static_cast<const ccObj*>(clump->objTbl[index]);
        if (object && object->model == model) {
            return true;
        }
    }
    return false;
}

static bool Model_In_Anm(const ccAnm* animation, const ccModel* model)
{
    if (!animation || !animation->anmIndex || !animation->anmChunk) {
        return false;
    }
    for (unsigned index = 0; index < animation->anmChunk->indexNum; ++index) {
        const auto& entry = animation->anmIndex[index];
        if (entry.ccstag == 0x100 && entry.subst && static_cast<const ccObj*>(entry.subst)->model == model) {
            return true;
        }
        if (entry.ccstag == 0x900 && entry.subst && Model_In_Clump(static_cast<const ccClump*>(entry.subst), model)) {
            return true;
        }
    }
    return false;
}

static bool Is_Dynamic_World_Model(const ccModel& model, bool field)
{
    const auto* object = static_cast<const ccObj*>(g_pc_vk_cur_obj);
    if (object && object->AnimatedTransform) {
        return true;
    }
    if (field) {
        return false;
    }
    if (gDrawingStream && model.index && std::string_view(model.index->name).starts_with("MDL_kakera")) {
        return true;
    }
    if (const auto* town = Active_Town()) {
        for (const auto* animated : town->anmArray) {
            if (!animated) {
                continue;
            }
            if (Model_In_Anm(animated->anm, &model) || Model_In_Clump(animated->clump, &model)) {
                return true;
            }
        }
        // Carmina Gadelica airship (town03Ship) is drawn outside town->anmArray.
        const char* model_name = model.index ? model.index->name : nullptr;
        if (town->townCode == 2 && model_name && (ChunkLabel(model_name).Contains({ "shi" }) || !std::strncmp(model_name, "MDL_sr3per", 10))) {
            return true;
        }
    }
    if (const auto* dungeon = Active_Dungeon()) {
        auto animated = [&](const auto& list) {
            return std::any_of(list.begin(), list.end(), [&](const auto* item) { return Model_In_Anm(item, &model); });
        };
        return animated(dungeon->door) || animated(dungeon->anmobj) || animated(dungeon->anmobj2);
    }
    return false;
}

// Scrolling a UV moves the texture in the opposite direction along the mesh.
static void Capture_Wind(const ccMmat& part, const sceVu0FMATRIX world, float height)
{
    const float u = part.material->ScrollU, v = part.material->ScrollV;
    if (!part.stData || !part.normalData) {
        return;
    }
    for (unsigned index = 2; index < part.vertexNum; ++index) {
        if (part.normalData[index].s > 0) {
            continue;
        }
        const auto* uv = part.stData + index - 2;
        const float s1 = uv[1].s - uv[0].s, t1 = uv[1].t - uv[0].t;
        const float s2 = uv[2].s - uv[0].s, t2 = uv[2].t - uv[0].t;
        const float determinant = s1 * t2 - s2 * t1;
        if (determinant == 0.0f) {
            continue;
        }
        const auto* points = part.vertexData + index - 2;
        const float a = (v * s2 - u * t2) / determinant;
        const float b = (u * t1 - v * s1) / determinant;
        const float x = a * (points[1].x - points[0].x) + b * (points[2].x - points[0].x);
        const float y = a * (points[1].y - points[0].y) + b * (points[2].y - points[0].y);
        const float z = a * (points[1].z - points[0].z) + b * (points[2].z - points[0].z);
        const float dx = world[0][0] * x + world[1][0] * y + world[2][0] * z;
        const float dy = world[0][1] * x + world[1][1] * y + world[2][1] * z;
        if (dx != 0.0f || dy != 0.0f) {
            PC_VkGrassWind(height, dx, dy);
            return;
        }
    }
}

static void Capture_Clouds(const ccModel& model, const sceVu0FMATRIX world)
{
    const bool wind = PC_VkGrassEnabled() || PC_VkDustEnabled();
    const bool shadows = ChunkLabel(model.index->name).Contains({ "clo" });
    for (int index = 0; index < model.mmatNum; ++index) {
        const auto& part = model.mmat[index];
        if (!part.vertexData || !part.material || !part.material->tex.texChunk) {
            continue;
        }
        const bool moving = wind && (part.material->ScrollU != 0.0f || part.material->ScrollV != 0.0f);
        if (!shadows && !moving) {
            continue;
        }
        float height = std::numeric_limits<float>::lowest();
        for (unsigned vertex = 0; vertex < part.vertexNum; ++vertex) {
            const auto& point = part.vertexData[vertex];
            const float z = world[0][2] * point.x + world[1][2] * point.y + world[2][2] * point.z;
            height = std::max(height, world[3][2] + z * (model.vertexScale / 4096.0f));
        }
        if (moving) {
            Capture_Wind(part, world, height);
        }
        if (shadows && height > 500.0f) {
            const float* origin = Active_Field() ? worldman->fieldStartPos : world[3];
            PC_VkLightCloud(&part, height, origin, (part.material->v & 0xfff) / 4096.0f);
        }
    }
}

static bool Field_Prop(const ccDrawModelParam& parameters)
{
    return !parameters.modifier && PC_FieldRadius() && Active_Field() && (parameters.layer == worldman->objLayer || parameters.layer == worldman->obj2Layer);
}

float PC_Prop_Depth(const ccDrawModelParam& parameters)
{
    // Sort wind-animated layers together so they cannot swap order as they sway.
    const auto* object = static_cast<const ccObj*>(g_pc_vk_cur_obj);
    if (object && object->AnimatedTransform && object->parent && Field_Prop(parameters) && PC_VkLighting(parameters.env != cc3d)) {
        sceVu0FVECTOR clip;
        sceVu0ApplyMatrix(clip, parameters.view->world_screen, object->parent->lwMatrix[3]);
        if (clip[3] > 0.0f) {
            return clip[2] / clip[3];
        }
    }
    return parameters.center[2];
}

static bool Unlit_Prop(const ccModel& model)
{
    // Keep the authored colors of captions, flat panels and effects.
    if (model.index && (Chunk_Path(*model.index).starts_with("d\\d\\sss\\") || ChunkLabel(model.index->name).Contains({ "bord_a" }))) {
        return true;
    }
    if (model.mmatNum != 1 || (model.type & 4)) {
        return false;
    }
    const auto* texture = Texture_Index(model.mmat->material);
    return texture && (Chunk_Path(*texture).starts_with("d\\eff\\") || std::string_view(texture->name).starts_with("TEX_xdhd")
        || ChunkLabel(texture->name).Contains({ "xddhib", "smork", "smok", "kemuri" }));
}

// holiday.cpp: off while it draws a decoration out of its place, whose surfaces are captured in it.
bool PC_CaptureSurfaces = true;

void PC_Capture_Surfaces(const ccModel& model, const ccDrawModelParam& parameters)
{
    if (!PC_CaptureSurfaces) {
        return;
    }
    const bool modern = PC_VkLighting(parameters.env != cc3d);
    if (parameters.transparency > 0.0f && parameters.transparency < 1.0f && Field_Prop(parameters)) {
        Tag_Model_Parts(model, MeshFlag::FadingProp);
    }
    if (!modern) {
        if (PC_FieldRadius() > 8 && Is_Backdrop_Layer(parameters)) {
            if (const auto* field = Active_Field()) {
                PC_VkFieldBounds(field->ofs_x, field->ofs_y, FIELD::kChipUnits);
                Mark_Backdrop_Only(model);
            }
        }
        return;
    }
    if (!parameters.view || Tag_Actor(model) || (!gDrawingStream && worldman && parameters.layer == worldman->charLayer)) {
        return;
    }
    // A modifier can animate a cloud deck without making it a lit surface.
    if (gDrawingStream && model.index && std::string_view(model.index->name).starts_with("MDL_se") && Painted_Backdrop(model) && Is_Secondary_Backdrop(model)) {
        Capture_Clouds(model, *parameters.local_world);
        Mark_Backdrop_Only(model);
        return;
    }
    if (parameters.modifier) {
        return;
    }
    if (gDrawingStream && Unlit_Prop(model)) {
        Tag_Model_Parts(model, MeshFlag::FogOnly);
        return;
    }
    const auto* field = Active_Field();
    // WORLD::DrawMesh submits terrain and its decals here. Capture_Field handles the unfaded grid.
    if (field && parameters.layer == worldman->floorLayer && parameters.env == cc3d && parameters.view == sysLayer.view) {
        Tag_Model_Parts(model, MeshFlag::BakedField);
        return;
    }
    const bool allow_sky = !Is_Enclosed_Interior(gDrawingStream, Active_Dungeon());
    const bool is_bg_layer = Is_Backdrop_Layer(parameters);
    const bool painted = !is_bg_layer && Painted_Backdrop(model);
    if (allow_sky && model.index && (is_bg_layer || painted)) {
        Capture_Clouds(model, *parameters.local_world);
    }
    const auto* town = Active_Town();
    if (town && PC_VkDustEnabled() && model.index && model.mmatNum == 1 && !(model.type & 0x203) && !std::strncmp(model.index->name, "MDL_sr4tre", 10)) {
        const auto& part = model.mmat[0];
        if (part.vertexData) {
            PC_VkGrassCanopy(*parameters.local_world, model.vertexScale, reinterpret_cast<const short*>(part.vertexData), part.vertexNum);
        }
    }
    // Only primary sky domes contribute to sky color.
    const bool is_town_sky = town && Model_In_Clump(town->bg, &model);
    if (is_bg_layer || is_town_sky || (!gDrawingStream && !(parameters.prim & 0x20) && painted)) {
        const bool is_primary_sky = (is_bg_layer && worldman && parameters.layer == worldman->bgLayer[0]) ||
            (!Is_Secondary_Backdrop(model) && (is_town_sky || !is_bg_layer));
        if (allow_sky && is_primary_sky) {
            Sample_Sky_Model(model, *parameters.local_world);
        }
        else {
            Mark_Backdrop_Only(model);
        }
        return;
    }
    if (!Scene_View(parameters)) {
        return;
    }
    if ((!gDrawingStream && parameters.layer == worldman->refLayer) || Matches_Model(model, Is_Water, false)) {
        Tag_Model_Parts(model, MeshFlag::Water);
        return;
    }
    if (!gDrawingStream) {
        const auto* layer = parameters.layer;
        if (!(parameters.prim & 0x20) || (layer != worldman->floorLayer && layer != worldman->objLayer && layer != worldman->obj2Layer)) {
            return;
        }
    }
    // Capture_Town includes culled buildings.
    if (town) {
        for (const auto* object : town->modelArray) {
            if (object && object->model == &model) {
                return;
            }
        }
    }
    if (field && PC_FieldRadius() > 8) {
        const auto& position = (*parameters.local_world)[3];
        const float tile = FIELD::kChipUnits;
        const float x = (std::floor(field->ofs_x / tile) + 0.5f) * tile;
        const float y = (std::floor(field->ofs_y / tile) + 0.5f) * tile;
        if (std::max(std::abs(position[0] - x), std::abs(position[1] - y)) > 10.5f * tile) {
            Tag_Model_Parts(model, MeshFlag::BakedField);
            return;
        }
    }
    if (Matches_Model(model, Is_Foliage, true)) {
        Tag_Model_Parts(model, MeshFlag::Foliage);
    }
    else if (const auto* cards = Grass_Cards(model)) {
        PC_VkLightMeshTag(cards, MeshFlag::Foliage, -1);
    }
    // Keep animated casters out of the static bake.
    const bool banner = model.index && ChunkLabel(model.index->name).Contains({ "fla", "ban" });
    if (banner || Is_Dynamic_World_Model(model, field != nullptr) || (!field && Detect_Moving_World_Prop(model, *parameters.local_world))) {
        if (gDrawingStream && painted && std::string_view(model.index->name).starts_with("MDL_se")) {
            Mark_Backdrop_Only(model);
            return;
        }
        unsigned int flags = MeshFlag::Dynamic | (field ? MeshFlag::BakedField : 0u);
        if (banner) {
            flags |= MeshFlag::Banner;
        }
        Tag_Model_Parts(model, flags);
        Record_Dynamic_Casters(model, *parameters.local_world, parameters.transparency);
        return;
    }
    if (field) {
        Tag_Model_Parts(model, MeshFlag::BakedField);
    }
    Capture_Model(model, *parameters.local_world, parameters.transparency, field != nullptr);
}

static void Capture_Town(const ROOTTOWN& town)
{
    for (int index = 0; index < static_cast<int>(town.modelArray.size()); ++index) {
        const auto* object = town.modelArray[index];
        if (!object || !object->model) {
            continue;
        }
        // Skip low-detail copies, reflections, ray cones and duplicates.
        if ((town.townCode == 0 && (index == 29 || index == 30)) ||
            (town.townCode == 2 && ((index >= 4 && index <= 7) || (index >= 17 && index <= 20) || (index >= 23 && index <= 33))) ||
            (town.townCode == 3 && (index == 14 || index == 15))) {
            continue;
        }
        sceVu0FMATRIX world;
        sceVu0UnitMatrix(world);
        std::copy_n(object->pos, 3, world[3]);
        Capture_Model(*object->model, world, 1.0f);
    }
}

static void Capture_Field(const WORLD& world)
{
    if (!world.field) {
        return;
    }
    const int base_x = static_cast<int>(std::floor(world.ofs_x / FIELD::kChipUnits));
    const int base_y = static_cast<int>(std::floor(world.ofs_y / FIELD::kChipUnits));
    const int radius = PC_VkFieldBounds(world.ofs_x, world.ofs_y, FIELD::kChipUnits);
    if (PC_VkGrassEnabled()) {
        if (world.waterSurface && (world.fieldType == 9 || world.fieldType == 10)) {
            const auto* water = static_cast<const ccObj*>(world.waterSurface->GetSubstAdrsF("OBJ_water00", true));
            if (water && water->model && water->model->mmatNum) {
                PC_VkGrassSpring(water->model->mmat, worldman->fieldSeed);
            }
        }
        for (const auto* object : world.fobj2) {
            const bool replaces_ground = world.field->check3[object->mx / 2][object->my / 2] != 0;
            const float size = std::hypot(object->w, object->h);
            PC_VkGrassClearing(object->wp, size * (replaces_ground ? 0.5f : 0.24f));
        }
        for (int column = 0; column < world.fobj.Width(); ++column) {
            for (int row = 0; row < world.fobj.Height(); ++row) {
                const auto* object = world.fobj[column][row];
                if (object && object->type == 3) {
                    PC_VkGrassClearing(object->wp, FIELD::kChipUnits * 0.7071f);
                }
            }
        }
    }
    auto capture = [&](int column, int row, bool border = false) {
        const auto* chip = world.chip[world.field->WrapChip(column)][world.field->WrapChip(row)];
        if (!chip || !chip->model || !chip->dispSW || (border && (chip->model->type & 0x203))) {
            return;
        }
        sceVu0FMATRIX world_mat;
        sceVu0UnitMatrix(world_mat);
        world_mat[3][0] = FIELD::kQuadUnits + FIELD::kChipUnits * static_cast<float>(column);
        world_mat[3][1] = FIELD::kQuadUnits + FIELD::kChipUnits * static_cast<float>(row);
        world_mat[3][2] = 0.0f;
        const auto* object = world.fobj[chip->mx][chip->my];
        Capture_Model(*chip->model, world_mat, 1.0f, true, world.fcover[chip->mx][chip->my], object && object->type == 4);
    };
    for (int column = base_x - radius; column <= base_x + radius; ++column) {
        for (int row = base_y - radius; row <= base_y + radius; ++row) {
            capture(column, row);
        }
    }
    // Plant a tile on each side before a whole new row scrolls into view.
    const int edge = radius + 1;
    const int offset = PC_VkGrassBorder(base_x, base_y, edge, FIELD::kChipUnits);
    if (offset < edge) {
        capture(base_x + offset, base_y + edge, true);
        capture(base_x + edge, base_y - offset, true);
        capture(base_x - offset, base_y - edge, true);
        capture(base_x - edge, base_y + offset, true);
    }
}

static void Capture_Dungeon_Doors(const DUNGEON& dungeon)
{
    const int count = std::min<int>(static_cast<int>(dungeon.door.size()), 4);
    for (int slot = 0; slot < count; ++slot) {
        const auto* door = dungeon.door[slot];
        if (!door) {
            continue;
        }
        float openness = 0.0f;
        if (door->anmChunk && door->anmChunk->frameMax > 0) {
            const float progress = std::clamp(static_cast<float>(door->frameNow) / static_cast<float>(door->anmChunk->frameMax), 0.0f, 1.0f);
            openness = dungeon.doorFlag ? progress : (dungeon.stillOpenDoor ? 1.0f : 1.0f - progress);
        }
        else {
            openness = dungeon.stillOpenDoor ? 1.0f : 0.0f;
        }
        const float center[3] = { door->matrix[3][0], door->matrix[3][1], door->matrix[3][2] + 180.0f };
        const float half_extent[3] = { 220.0f, 220.0f, 200.0f };
        PC_VkLightDoor(slot, center, half_extent, openness);
    }
}

static void Static_Lights(DUNGEON* dungeon)
{
    const auto* town = worldman->roottown;
    if (worldman->flag == 0 && town && town->townCode == 2) {
        const float position[] = { -1800.0f, 5200.0f, 260.0f };
        const float normal[] = { 0.73f, 0.77f, 0.58f };
        const float crisis[] = { 0.77f, 0.55f, 0.45f };
        PC_VkLight(position, town->cbg[0] ? crisis : normal, 0.45f, 220.0f, 850.0f);
    }
    const auto* area = worldman->eventmap;
    const int field = worldman->eventAreaNumber;
    if (worldman->flag == 1 && field >= 1 && field <= 8 && area && area->lightList.size() > 9) {
        const auto* west = area->lightList[9];
        if (west && west->type == 4 && west->grpRoot == &cc3d->lightGrp) {
            const auto* light = static_cast<const ccOmniLight*>(west);
            const float east[] = { 1200.0f, -2700.0f, 100.0f };
            const float green[] = { 0.31f, 0.65f, 0.30f };
            float linear_color[3] {};
            render::Srgb_To_Linear(light->color, linear_color);
            PC_VkLight(east, field == 8 ? green : linear_color, light->intensity, light->farDownStart, light->farDownEnd);
        }
    }
    if (!dungeon || !dungeon->room.Contains(dungeon->level, game->GetBlock())) {
        return;
    }
    const auto* room = dungeon->room[dungeon->level][game->GetBlock()];
    if (!room || !room->anmChunk || !room->anmChunk->index) {
        return;
    }
    const auto* name = room->anmChunk->index->name;
    const auto* origin = room->matrix[3];
    if (ccCmpChunkName(name, "ANM_se1_7sh2a")) {
        const float color[] = { 0.57f, 1.0f, 0.84f };
        for (float offset : { 1800.0f, 4200.0f }) {
            const float position[] = { origin[0], origin[1] - offset, origin[2] + 600.0f };
            PC_VkLight(position, color, 1.0f, 600.0f, 1200.0f);
        }
    }
    else if (ccCmpChunkName(name, "ANM_se3_5_2a") && room->anmChunk->stream) {
        const float amber[] = { 1.0f, 0.55f, 0.16f };
        char marker[] = "DMY_sm_dummy00";
        for (char digit = '0'; digit <= '5'; ++digit) {
            marker[sizeof(marker) - 2] = digit;
            const auto* vent = static_cast<const ccDummyPosChunk*>(room->anmChunk->stream->GetChunkAdrsF(marker, 1));
            if (vent) {
                const float position[] = { origin[0] + vent->pos[0], origin[1] + vent->pos[1], origin[2] + vent->pos[2] };
                PC_VkLight(position, amber, 0.24f, 100.0f, 490.0f);
            }
        }
    }
}

// Fit the playable area. Some sky shells extend almost 200,000 units.
static LightBounds Scene_Bounds(const ccStream* stream, const DUNGEON* dungeon)
{
    if (stream) {
        if (ccCmpChunkName(stream->ccsName, "str0090")) {
            return { { 2700, 0, 450 }, 250, 0.0f };
        }
        if (ccCmpChunkName(stream->ccsName, "str0110") || ccCmpChunkName(stream->ccsName, "str0120")) {
            return { { 0, 0, 600 }, 200, 0.0f };
        }
        if (ccCmpChunkName(stream->ccsName, "str0130")) {
            return { { 0, 0, 650 }, 325, 0.0f };
        }
        return {};
    }
    if (const auto* town = Active_Town()) {
        constexpr LightBounds bounds[] = {
            { { -300, -300, 900 }, 300, 0.0f }, { { 0, -2125, 1275 }, 425, 0.0f }, { { -1800, 450, 900 }, 450, 0.0f },
            { { 0, 900, 900 }, 450, 0.0f }, { { -900, 0, 1125 }, 275, 0.0f }, { { 0, 0, 525 }, 100, 0.0f }
        };
        if (town->townCode >= 0 && town->townCode < static_cast<int>(std::size(bounds))) {
            return bounds[town->townCode];
        }
    }
    if (dungeon && game && dungeon->pos.Contains(dungeon->level, game->GetBlock())) {
        const auto block = game->GetBlock();
        const auto* origin = dungeon->pos[dungeon->level][block];
        const auto* room = dungeon->room[dungeon->level][block];
        const float floor_z = room ? room->matrix[3][2] : origin[2];
        if (room && room->anmChunk && room->anmChunk->index) {
            const auto* name = room->anmChunk->index->name;
            if (ccCmpChunkName(name, "ANM_se1_7sh2a")) {
                return { { origin[0], origin[1] - 2475, floor_z + 1125 }, 225, floor_z };
            }
            if (ccCmpChunkName(name, "ANM_se3_5_2a")) {
                return { { origin[0], origin[1] + 2000, floor_z + 600 }, 200, floor_z };
            }
            if (!std::strncmp(name, "ANM_se", 6)) {
                return { { origin[0], origin[1], floor_z + 1200 }, 300, floor_z };
            }
        }
        const auto size = dungeon->animIdx[dungeon->level][block].size;
        const float spacing = size == 0 ? 100.0f : size == 1 ? 150.0f : 250.0f;
        if (dungeon->type >= 8) {
            return { { origin[0], origin[1], floor_z + 1000 }, std::max(spacing, 200.0f), floor_z };
        }
        return { { origin[0], origin[1], floor_z + 450 }, spacing, floor_z };
    }
    if (!worldman || !game || game->GetArea() != 1) {
        return {};
    }
    if (!worldman->eventAreaFlag && worldman->world) {
        const auto* world = worldman->world;
        constexpr float tile = FIELD::kChipUnits;
        return { { (std::floor(world->ofs_x / tile) + 0.5f) * tile, (std::floor(world->ofs_y / tile) + 0.5f) * tile, 900 }, tile / 4, 0.0f };
    }
    const auto* area = worldman->eventmap;
    if (!area) {
        return {};
    }
    const int field = worldman->eventAreaNumber;
    if (field >= 1 && field <= 8) {
        return { { 0, 0, 600 }, 200, 0.0f };
    }
    switch (field) {
    case 9:
    case 10:
    case 11:
        return { { 0, 0, 2700 }, 450, 0.0f };
    case 12:
        return { { -750, -7000, 750 }, 300, 0.0f };
    case 13:
        return area->cx > 12000 ? LightBounds { { 24100, 0, 0 }, 150, 0.0f } : LightBounds { { 0, -325, 650 }, 325, 0.0f };
    case 15:
        return game->GetBlock() == 1 ? LightBounds { { 0, 2800, 875 }, 175, 0.0f } : LightBounds { { 0, 0, 825 }, 275, 0.0f };
    case 16:
        return { { 0, -3750, -250 }, 250, -500.0f };
    case 43:
        return { { 0, 0, 500 }, 150, 0.0f };
    case 66:
        return { { 0, 1000, 3000 }, 550, 0.0f };
    case 67:
        return { { 0, 3850, 2100 }, 350, 0.0f };
    case 91:
        return { { -475, 475, 2375 }, 450, 0.0f };
    default:
        return {};
    }
}

static uint64_t Compute_Scene_Key(const ccStream* stream, const DUNGEON* dungeon, const LightBounds& bounds)
{
    uint64_t hash = 14695981039346656037ull;
    if (stream) {
        hash = Hash_Mix(hash, 0x5354524Du);
        return Hash_String(hash, stream->ccsName);
    }
    if (!game || !worldman) {
        return 0;
    }
    hash = Hash_Mix(hash, game->GetArea() + 1);
    if (const auto* town = Active_Town()) {
        hash = Hash_Mix(hash, town->townCode);
        hash = Hash_Mix(hash, town->cbg[0] ? 1u : 0u);
        return hash;
    }
    if (dungeon && dungeon->room.Contains(dungeon->level, game->GetBlock())) {
        const auto* room = dungeon->room[dungeon->level][game->GetBlock()];
        hash = Hash_Mix(hash, dungeon->type);
        hash = Hash_Mix(hash, worldman->texType);
        hash = Hash_Mix(hash, worldman->clutType);
        if (room && room->anmChunk && room->anmChunk->index) {
            hash = Hash_String(hash, room->anmChunk->index->name);
        }
        const int rot_q = static_cast<int>(std::lround(dungeon->rotate[dungeon->level][game->GetBlock()] * 100.0f));
        hash = Hash_Mix(hash, rot_q);
        hash = Hash_Mix(hash, std::lround(bounds.Center[0]));
        hash = Hash_Mix(hash, std::lround(bounds.Center[1]));
        return hash;
    }
    if (worldman->eventAreaFlag) {
        hash = Hash_Mix(hash, 0x45564E54u);
        hash = Hash_Mix(hash, worldman->eventAreaNumber);
        hash = Hash_Mix(hash, game->GetBlock());
        return hash;
    }
    if (const auto* field = Active_Field()) {
        hash = Hash_Mix(hash, field->fieldType);
        hash = Hash_Mix(hash, field->bgNum);
        hash = Hash_Mix(hash, reinterpret_cast<uintptr_t>(field));
        hash = Hash_Mix(hash, reinterpret_cast<uintptr_t>(field->ccs));
        return hash;
    }
    return hash;
}

struct DirectionalLight {
    float Direction[3] {};
    float Color[3] {};
};

struct SceneLights {
    DirectionalLight Sun, Fill;
    float SunScore = -2.0f;
    float FillPower = 0.0f;
};

static void Select_Sun(SceneLights& lights, const ccDistantLight& distant, const float* axis, const float* shadow)
{
    if (!(distant.intensity > 0.0f)) {
        return;
    }
    // Match the lighting coefficients from ccDistantLight::CheckRange.
    const float power = (distant.color[0] + distant.color[1] + distant.color[2]) * distant.intensity;
    if (!(power > 1e-5f)) {
        return;
    }
    const float alignment = render::Dot3(axis, shadow);
    const float score = alignment + 0.35f * std::min(power, 2.0f) - (std::fabs(axis[2]) > 0.98f ? 0.20f : 0.0f);
    DirectionalLight candidate;
    for (int channel = 0; channel < 3; ++channel) {
        candidate.Direction[channel] = -axis[channel];
        candidate.Color[channel] = distant.color[channel] * distant.intensity;
    }
    if (score > lights.SunScore) {
        const auto& previous = lights.Sun.Color;
        const float previous_power = previous[0] + previous[1] + previous[2];
        if (lights.SunScore > -1.5f && previous_power > lights.FillPower) {
            lights.FillPower = previous_power;
            lights.Fill = lights.Sun;
        }
        lights.SunScore = score;
        lights.Sun = candidate;
    }
    else if (power > lights.FillPower) {
        lights.FillPower = power;
        lights.Fill = candidate;
    }
}

static void Capture_Cone(const auto& light, const float* position, const float* axis, float inner, float outer)
{
    if (light.intensity > 0.0f && outer > 0.0f) {
        float color[3];
        render::Srgb_To_Linear(light.color, color);
        if (PC_VkLight(position, color, light.intensity, light.farDownStart, light.farDownEnd)) {
            PC_VkLightCone(axis, light.type, inner, outer);
        }
    }
}

static void Collect_Light_Group(ccLight* head, const ccDrawEnv* environment, const DUNGEON* dungeon, float floor_z, SceneLights& lights)
{
    for (auto* light = head; light; light = light->GetNext()) {
        if (light->type < 1 || light->type > 4) {
            continue;
        }
        sceVu0FVECTOR axis = { 0.0f, 0.0f, -1.0f, 0.0f };
        if (light->type != 4) {
            for (ccCoord* coordinate = light; coordinate; coordinate = coordinate->parent) {
                sceVu0ApplyMatrix(axis, coordinate->matrix, axis);
            }
            render::Normalize(axis, 1e-5f);
        }
        if (light->type == 1) {
            Select_Sun(lights, *static_cast<ccDistantLight*>(light), axis, environment->shadowVector);
            continue;
        }

        sceVu0FVECTOR point = { 0.0f, 0.0f, 0.0f, 1.0f };
        for (ccCoord* coordinate = light; coordinate; coordinate = coordinate->parent) {
            sceVu0ApplyMatrix(point, coordinate->matrix, point);
        }
        if (light->type == 2) {
            const auto* cylinder = static_cast<ccDirectLight*>(light);
            Capture_Cone(*cylinder, point, axis, cylinder->hotSpot, cylinder->fallOff);
        }
        else if (light->type == 3) {
            const auto* spot = static_cast<ccSpotLight*>(light);
            Capture_Cone(*spot, point, axis, spot->hotSpotTan, spot->fallOffTan);
        }
        else {
            auto* omni = static_cast<ccOmniLight*>(light);
            if (omni->intensity <= 0.0f) {
                continue;
            }
            const float* position = point;
            float start = omni->farDownStart;
            float end = omni->farDownEnd > 0.0f ? omni->farDownEnd : 4000.0f;
            if (dungeon) {
                for (const auto* torch : dungeon->roomlight) {
                    if (torch && torch->light == omni) {
                        position = torch->effPos;
                        const float height = position[2] - floor_z;
                        end = std::max(300.0f, std::hypot(height, 300.0f));
                        start = std::min(start, end * 0.6f);
                        break;
                    }
                }
            }
            float linear_color[3] {};
            render::Srgb_To_Linear(omni->color, linear_color);
            PC_VkLight(position, linear_color, omni->intensity, start, end);
        }
    }
}

static void Capture_Characters()
{
    const auto* player = getPartyMenberNum() > 0 ? getPartyMenberChar(0) : nullptr;
    if (player) {
        PC_VkLightPlayer(player->pos, player->base ? player->base->width : 32.0f);
    }
    if (!PC_VkGrassEnabled()) {
        return;
    }
    // Players, enemies, town NPCs and Grunties. Skip gates, portals and items.
    constexpr int characters = 0x1f000000 | 0x1fff;
    for (const auto* root : { cmndPcRoot, cmndEneRoot, cmndObjRoot }) {
        for (const auto* actor = root; actor; actor = actor->cmndLink) {
            if (actor != player && actor->base && actor->setTransparency > 0.0f && (actor->base->type & characters)) {
                PC_VkGrassActor(actor->pos, actor->base->width);
            }
        }
    }
}

void PC_Capture_Lights()
{
    const auto* stream = gDrawingStream;
    auto* environment = stream ? stream->drawEnv : cc3d;
    auto* camera = stream ? stream->defaultLayer->view : sysLayer.view;
    if (!environment || !camera || (!stream && (!worldman || ccDrawEnv::active != cc3d))) {
        return;
    }
    // Menu replays skip model submission.
    if (!stream && sysLayer.flipFlag > 0) {
        PC_VkKeepLighting();
        return;
    }
    auto* dungeon = Active_Dungeon();
    const auto bounds = Scene_Bounds(stream, dungeon);

    SceneLights lights;
    Collect_Light_Group(environment->lightGrp.begin, environment, dungeon, bounds.FloorZ, lights);
    if (environment->localLightGrp) {
        Collect_Light_Group(environment->localLightGrp->begin, environment, dungeon, bounds.FloorZ, lights);
    }
    if (dungeon && game && dungeon->room.Contains(dungeon->level, game->GetBlock())) {
        if (const auto* room = dungeon->room[dungeon->level][game->GetBlock()]; room && room->lightGrp.begin) {
            Collect_Light_Group(room->lightGrp.begin, environment, dungeon, bounds.FloorZ, lights);
        }
    }

    float shelter = 0.0f;
    if (Is_Enclosed_Interior(stream, dungeon)) {
        shelter = 1.0f;
    }
    else if (dungeon && dungeon->type >= 8) {
        shelter = 0.40f;
    }

    if (!stream) {
        if (const auto* town = Active_Town()) {
            Capture_Town(*town);
        }
        else if (const auto* field = Active_Field()) {
            PC_VkBeginField(field->field ? field->field->maxx : 0.0f, worldman->GetWeather(), field->fieldType);
            Capture_Field(*field);
            PC_VkEndTerrain();
        }
        if (dungeon) {
            Capture_Dungeon_Doors(*dungeon);
        }
        if (game && game->GetArea() >= 0 && game->GetArea() <= 2) {
            Static_Lights(dungeon);
            Area_Lights(dungeon);
        }
        Capture_Characters();
    }
    const uint64_t key = Set_Prop_Scene(stream, dungeon, bounds);
    PC_VkLightEnvironment(
        camera, environment->lightColor[3], lights.Sun.Direction, lights.Sun.Color, lights.Fill.Direction, lights.Fill.Color,
        bounds.Center, bounds.Spacing, bounds.FloorZ, shelter, stream != nullptr, key
    );
}

static void Magma_Lights(const DUNGEON& dungeon)
{
    const auto* spark = dungeon.fire.front();
    const auto* palette = spark && spark->eff ? spark->eff->tex.clutChunk : nullptr;
    const auto* data = palette && palette->cpsm == SCE_GS_PSMCT32 ? palette->bltData : nullptr;
    if (!data || !data->dataAdrs) {
        return;
    }
    const auto* colors = reinterpret_cast<const unsigned char*>(data->dataAdrs);
    float tint[3] = {};
    float weight = 0.0f;
    for (unsigned index = 0; index < std::min(256u, data->dataSize * 4); ++index) {
        const auto* color = colors + 4 * index;
        weight += color[3];
        for (int channel = 0; channel < 3; ++channel) {
            const float value = color[channel] / 255.0f;
            tint[channel] += color[3] * value * value;
        }
    }
    if (weight > 0.0f) {
        for (const auto* fire : dungeon.fire) {
            if (fire) {
                const float position[] = { fire->basePos[0], fire->basePos[1], fire->basePos[2] + 300.0f };
                PC_VkLight(position, tint, 0.30f / weight, 210.0f, 720.0f);
            }
        }
    }
}

static void Ember_Lights(const ccAnm* animation)
{
    if (!animation || !animation->anmIndex || animation->localtp <= 0.0f) {
        return;
    }
    constexpr float color[] = { 1.0f, 0.31f, 0.045f };
    for (unsigned index = 0; index < animation->anmChunk->indexNum; ++index) {
        const auto& part = animation->anmIndex[index];
        if (part.ccstag != 0x100 || !(part.flag & 4)) {
            continue;
        }
        const auto* shell = static_cast<const ccObj*>(part.subst);
        if (shell && shell->model && shell->localtp > 0.0f && shell->localtp < 1.0f) {
            const auto* origin = shell->lwMatrix[3];
            const float position[] = { origin[0], origin[1], origin[2] + 155.0f };
            PC_VkLight(position, color, 0.34f * shell->localtp * animation->localtp, 120.0f, 460.0f);
        }
    }
}

static void Field_Lights(const WORLD& world)
{
    if (world.fieldType == 0) {
        constexpr float bases[][2] = { { 600, -600 }, { 600, 600 }, { -220, 800 }, { -800, 215 }, { -590, -580 } };
        const float color[] = { 1.0f, world.isHacked == 3 ? 0.28f : 0.17f, 0.025f };
        for (const auto* entrance : world.fobj2) {
            if (entrance->type == 0 && entrance->disp && entrance->anm) {
                for (const auto& base : bases) {
                    const float position[] = { entrance->pos[0] + base[0], entrance->pos[1] + base[1], entrance->pos[2] + 240.0f };
                    PC_VkLight(position, color, 0.38f * entrance->anm->localtp, 190.0f, 660.0f);
                }
            }
        }
    }
    else if (world.fieldType == 1) {
        for (const auto* object : world.fobj2) {
            if ((object->type == 1 || object->type == 2) && object->disp) {
                Ember_Lights(object->anm);
            }
        }
        const int x = static_cast<int>(std::floor(world.ofs_x / FIELD::kChipUnits));
        const int y = static_cast<int>(std::floor(world.ofs_y / FIELD::kChipUnits));
        const int radius = std::min(PC_FieldRadius(), 8);
        for (int column = x - radius; column <= x + radius; ++column) {
            for (int row = y - radius; row <= y + radius; ++row) {
                const auto* chip = world.chip[world.field->WrapChip(column)][world.field->WrapChip(row)];
                const auto* object = world.fobj[chip->mx][chip->my];
                if (object && object->type == 3) {
                    Ember_Lights(object->anm);
                }
            }
        }
    }
}

static void Area_Lights(DUNGEON* dungeon)
{
    if (dungeon && !dungeon->fire.empty()) {
        Magma_Lights(*dungeon);
    }
    if (game->GetArea() == 1 && !worldman->eventmap && worldman->world && worldman->world->snowfirst) {
        Field_Lights(*worldman->world);
    }

    const auto* thread = ccCheckThreadMovingName("ENTRY");
    if (!thread || thread->del || !thread->tmng) {
        return;
    }
    const auto* entries = static_cast<const ccEntryCtrl*>(thread->tmng);
    if (Active_Town()) {
        for (const auto* gate = entries->gimHead; gate; gate = gate->next) {
            if (gate->objFlag && gate->entParam.id == 0x10 && gate->anm) {
                constexpr float blue[] = { 0.21f, 0.64f, 1.0f };
                const float position[] = { gate->pos[0], gate->pos[1], gate->pos[2] + 185.0f };
                PC_VkLight(position, blue, 0.72f * gate->anm->localtp, 180.0f, 590.0f);
            }
        }
    }
    constexpr float gold[] = { 1.0f, 0.91f, 0.24f };
    for (auto* object = entries->mcHead; object; object = object->next) {
        const auto* portal = static_cast<const ccGimmick*>(object);
        if (!portal->objFlag || portal->freezeFlag || portal->actNum >= 4 || !portal->anm || !portal->anm->anmIndex) {
            continue;
        }
        const float distance = std::hypot(portal->posP[0], portal->posP[1]);
        if (distance >= 7000.0f) {
            continue;
        }
        const auto* ring = static_cast<const ccObj*>(portal->anm->GetSubstAdrsF("OBJ_xmagcir1", true));
        if (ring) {
            const float fade = std::min((7000.0f - distance) / 600.0f, 1.0f);
            PC_VkLight(portal->pos, gold, 0.38f * ring->localtp * portal->setTransparency * fade, 180.0f, 560.0f);
        }
    }
}
