#ifndef PC_VK_RENDER_H
#define PC_VK_RENDER_H

#ifdef __cplusplus
extern "C" {
#endif

int PC_VkActive(void);
int PC_VkLighting(int stream);
int PC_FieldRadius(void);
int PC_VkWorldDof(void);
void PC_VkBeginField(float span, int weather, int type);
int PC_VkGrassBorder(int column, int row, int edge, float size);
void PC_VkBeginRoom(void);
void PC_VkEndTerrain(void);
int PC_VkFieldBounds(float x, float y, float chip_size);
void PC_VkDiscardSurfaces(void);
void PC_VkKeepLighting(void);
void PC_VkLightBackdrop(const void* mesh);
void PC_VkLightCloud(const void* mesh, float height, const float* origin, float scroll);
void PC_VkGrassWind(float height, float x, float y);
void PC_VkLightMeshTag(const void* mesh, unsigned int flags, int head_bone);
void PC_VkUprightFace(const void* mesh, const float bounds[2][4]);
void PC_VkLightDynamicCaster(const void* mesh_key, const float world[4][4]);
typedef struct PcVkGround {
    const char* Name;
    const unsigned char* Pixels;
    const unsigned int* Palette;
    const unsigned short* Coordinates;
    unsigned int Width, Height;
    int Hacked;
    int Quadrant;
    int FieldChips;
    int Tree, Spring;
    unsigned int FieldSeed, PlantCount;
    const short* PlantVertices;
    const unsigned short* PlantCoordinates;
} PcVkGround;

int PC_VkGrassEnabled(void);
int PC_VkDustEnabled(void);
int PC_VkGrassStep(const float* position, float ground, float angle, float speed, unsigned int surface);
void PC_VkGrassCanopy(const float world[4][4], float scale, const short* vertices, unsigned int count);
void PC_VkGrassSpring(const void* mesh, unsigned int seed);
void PC_VkGrassClearing(const float* center, float radius);
void PC_VkLightPlayer(const float* position, float width);
void PC_VkGrassActor(const float* position, float width);
void PC_VkLightSurface(const void* mesh_key, const float world[4][4], float scale, const short* vertices, const signed char* normals,
                       const unsigned char* colors, unsigned int count, const unsigned int* palette, unsigned int entries,
                       const PcVkGround* ground);
void PC_VkLightSkySample(const float world[4][4], float scale, const short* vertices, const unsigned char* colors,
                         unsigned int count, const unsigned int* palette, unsigned int entries);
void PC_VkLightDoor(int slot, const float center[3], const float half_extent[3], float openness);
void PC_VkLightEnvironment(const void* camera, const float* ambient, const float* direction, const float* sun,
                           const float* fill_direction, const float* fill_color, const float* center,
                           float spacing, float floor_z, float shelter, int stream, unsigned long long scene_key);
int PC_VkAutoDynIsKnown(unsigned long long scene_key, unsigned long long prop_hash);
void PC_VkAutoDynRecord(unsigned long long scene_key, unsigned long long prop_hash);
int PC_VkLight(const float* position, const float* color, float intensity, float start, float end);
void PC_VkLightCone(const float* direction, int type, float inner, float outer);
int PC_VkPadFrustumCull(void);
int PC_VkMapWanted(void);
void PC_VkSetMapLayer(unsigned long long scissor, int offscreen);
void PC_VkMapTag(void* begin);
int PC_VkHeadsWanted(void);
void PC_VkHeadTag(void* begin);
void PC_VkSaveHeads(const char* path); // (tests: the heads picture to a file)
void PC_VkSetHeadView(int slot, const void* view);

typedef struct PcVkStaticMesh {
    const void* instanceId;
    const void* cameraId;
    const void* meshKey;
    float localWorld[4][4], worldView[4][4], viewScreen[4][4];
    float lightNormal[4][4], lightColor[4][4];
    float fog[4];
    unsigned int fogColor;
    float vertexScale, transparency, uvOffset[2];
    unsigned int vertexNum, modelType, prim, dynamicVerts, isWaterRefract;
    float cameraOpacity;
    unsigned long long tex0, tex1, clamp, alpha, test, zbuf;
    unsigned int scissor[4];
    const short* vertex;
    const signed char* normal;
    const unsigned char* color;
    const unsigned short* st;
} PcVkStaticMesh;

typedef struct PcVkSkinnedMesh {
    const void* instanceId;
    const void* cameraId;
    const void* meshKey;
    float localWorld[4][4], worldView[4][4], viewScreen[4][4];
    float lightNormal[4][4], lightColor[4][4];
    float fog[4];
    unsigned int fogColor;
    float transparency, uvOffset[2];
    unsigned int vertexNum, offsetNum, boneFlag, boneCount, prim;
    float cameraOpacity;
    unsigned long long tex0, tex1, clamp, alpha, test, zbuf;
    unsigned int scissor[4];
    const void* csBoneData;
    unsigned int csBoneSize, pad;
    float boneMatrices[64][4][4];
} PcVkSkinnedMesh;

typedef struct PcVkShadowVolume {
    const void* instanceId;
    const void* cameraId;
    const void* meshKey;
    float localWorld[4][4], worldView[4][4], viewScreen[4][4];
    float lightNormal[4], shadowVector[4];
    float vertexScale;
    int shadowType, shadowAlpha;
    unsigned int normalCount;
    const void* csBoneData;
    unsigned int csBoneSize;
    unsigned int scissor[4];
} PcVkShadowVolume;

typedef enum PcVkPostFxKind {
    PC_VK_POSTFX_SCENE_COPY = 0, // Water refraction scene snapshot
    PC_VK_POSTFX_DOF = 1,        // Depth of field
    PC_VK_POSTFX_REFLEX = 2,     // Radial / transform feedback blur
    PC_VK_POSTFX_NOISE = 3,      // Raster noise
    PC_VK_POSTFX_INVERT = 4,     // Color inversion
    PC_VK_POSTFX_SHADOW_END = 5  // Composite accumulated stencil shadows
} PcVkPostFxKind;

typedef struct PcVkPostFx {
    int kind, blendType, page;
    unsigned int color;
    float zPos, cx, cy, sx, sy, ox, oy, roll, projA, projB;
    unsigned int scissor[4];
} PcVkPostFx;

void PC_VkExecStaticMesh(void* cmd);
void PC_VkExecSkinnedMesh(void* cmd);
void PC_VkExecShadowVolume(void* cmd);
void PC_VkExecPostFx(void* cmd);

void PC_VkSetFrameBuffers(unsigned int fbp0, unsigned int fbp1, int curPage);
void PC_VkBeginFrame(int screenW, int screenH, unsigned int clearRgba);
void PC_VkEndFrame(void);
// Holding the picture through a seamless room change (render::hold_picture, scene_capture.h): on at
// the door, let go once the new room is drawn after its fade-in.
void PC_VkHoldPicture(int on);
void PC_VkHoldPictureUntilDrawn(void (*let_go)(int static_meshes));

void PC_VkInvalidateMesh(const void* key);
void PC_VkInvalidateQuads(void);
void PC_VkInvalidateTex(const void* key);

typedef struct PcFontCell {
    unsigned short Index;
    unsigned char Left, Top, Start, Width;
} PcFontCell;

typedef struct PcFontRun {
    unsigned char Height, Count;
    PcFontCell Cells[128];
} PcFontRun;

int PC_VkFont(void);
int PC_VkGlyph(unsigned code);
void PC_VkWaitForSurfaces(void);
void PC_VkPreloadSurface(unsigned int width, unsigned int height, unsigned int bits, const void* pixels, const void* palette);
unsigned int PC_VkTexEpoch(void);
void PC_VkMarkDynamicMmat(const void* mmat);

void PC_SetBookFixedAspect(int on);
void PC_SetStaffRollFixedAspect(int on);
void PC_SetStream3DOverride(int on);

#ifdef __cplusplus
}
#endif

#endif
