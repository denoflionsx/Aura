// Native Vulkan renderer C/C++98 bridge included by game/ units.
// High-level render commands travel in ccLayer's double-buffered ccDrawPacketCtrl via VIF 0x0F
// native-call packets so layer ordering, ccDLSort, and flipFlag frozen layers are preserved 100%.
#ifndef PC_VK_RENDER_H
#define PC_VK_RENDER_H

#ifdef __cplusplus
extern "C" {
#endif

// Non-zero when the native Vulkan renderer is active.
int PC_VkActive(void);

// Non-zero when high-FPS interpolation is enabled (pads frustum culling so entering chunks are present).
int PC_VkPadFrustumCull(void);

// Static 3D mesh command (ccModel::Draw, unlit or lit).
typedef struct PcVkStaticMesh {
    unsigned long long instanceId;   // ccObj* or unique draw owner for interpolation matching
    unsigned long long cameraId;     // ccView* for shared VP(t) camera interpolation
    unsigned long long meshKey;      // ccMmat* or vertexData pointer (cache key)
    unsigned long long texKey;       // ccTexChunk* (or 0)
    unsigned long long clutKey;      // ccClutChunk* (or 0)
    float localWorld[4][4];          // Object local -> world matrix (column-major VU0)
    float worldView[4][4];           // Camera world -> view matrix
    float viewScreen[4][4];          // Camera view -> PS2 screen matrix
    float lightNormal[4][4];         // Local-space light directions (rows 0..2)
    float lightColor[4][4];          // Light colors (cols 0..2) + ambient (col 3)
    float fog[4];                    // fogMin, fogMax, fogB, fogA
    unsigned int fogColor;           // 0xBBGGRR
    float vertexScale;               // model->vertexScale
    float transparency;              // combined material * object alpha [0..1]
    float uvOffset[2];               // material UV scroll (normalized)
    unsigned int vertexNum;
    unsigned int modelType;          // ccModel::type (bit 0: lit, 0x200: default col, 0x400: no ST)
    unsigned int prim;               // GS PRIM bits (bit 5: fog, bit 6: abe, bit 4: tme)
    unsigned int dynamicVerts;       // 1 if modified per frame (ccMorpher / FIELD_MESH / water)
    unsigned int isWaterRefract;     // 1 if sampling scene color copy (water refraction)
    unsigned long long tex0;         // GS TEX0 (for TBP/PSM/TW/TH/TFX/TCC fallback)
    unsigned long long tex1;         // GS TEX1 (for Classic PS2 MMAG/MMIN)
    unsigned long long clamp;        // GS CLAMP (WMS/WMT/MINU/MAXU/MINV/MAXV)
    unsigned long long alpha;        // GS ALPHA_1
    unsigned long long test;         // GS TEST_1 (ATE/ATST/AREF/AFAIL/ZTE/ZTST)
    unsigned long long zbuf;         // GS ZBUF_1 (ZMSK bit 32)
    unsigned int scissor[4];         // SCAX0, SCAY0, SCAX1, SCAY1
    const short* vertex;             // ccModelDmaVertex (x, y, z)
    const signed char* normal;       // ccModelDmaNormal (x, y, z, adc)
    const unsigned char* color;      // ccModelDmaColor (r, g, b, a)
    const unsigned short* st;        // ccModelDmaST (s, t)
} PcVkStaticMesh;

// Skinned 3D mesh command (ccModel::DrawBoneType, mc03m / mc03b / mc04).
typedef struct PcVkSkinnedMesh {
    unsigned long long instanceId;   // ccObj* for skeleton interpolation matching
    unsigned long long cameraId;     // ccView*
    unsigned long long meshKey;      // mmat->csBoneData pointer (immutable parsed skin cache key)
    unsigned long long texKey;       // ccTexChunk*
    unsigned long long clutKey;      // ccClutChunk*
    float localWorld[4][4];
    float worldView[4][4];
    float viewScreen[4][4];
    float lightNormal[4][4];
    float lightColor[4][4];
    float fog[4];
    unsigned int fogColor;
    float transparency;
    float uvOffset[2];
    unsigned int vertexNum;
    unsigned int offsetNum;          // mmat->offsetNum (0 = mc03m 1-bone, >0 = mc03b multi-bone)
    unsigned int boneFlag;           // model->boneFlag (non-zero = mc04 non-uniform scale)
    unsigned int boneCount;          // number of bone matrices (up to 64)
    unsigned int prim;
    unsigned long long tex0;
    unsigned long long tex1;
    unsigned long long clamp;
    unsigned long long alpha;
    unsigned long long test;
    unsigned long long zbuf;
    unsigned int scissor[4];
    const void* csBoneData;          // mmat->csBoneData
    unsigned int csBoneSize;         // mmat->csBoneSize (quadwords)
    unsigned int pad;
    float boneMatrices[64][4][4];    // inv(local_world) * objTbl[i]->lwMatrix
} PcVkSkinnedMesh;

// Shadow volume command (ccShadowModel::Draw).
typedef struct PcVkShadowVolume {
    unsigned long long instanceId;   // ccObj*
    unsigned long long cameraId;     // ccView*
    unsigned long long meshKey;      // mmat->csBoneData
    float localWorld[4][4];
    float worldView[4][4];
    float viewScreen[4][4];
    float lightNormal[4];            // shadow light direction in local space
    float shadowVector[4];           // extrusion vector in local space (scaled by shadowLength)
    float vertexScale;
    int shadowType;                  // shd->type (1, 2, 3)
    int shadowAlpha;                 // 0..128
    unsigned int normalCount;        // mmat->dmaTagSize
    const void* csBoneData;          // DecodeShadowModel buffer
    unsigned int csBoneSize;         // byte size of csBoneData
    unsigned int scissor[4];
} PcVkShadowVolume;

// Post-processing / framebuffer effect command.
typedef enum PcVkPostFxKind {
    PC_VK_POSTFX_SCENE_COPY = 0, // Snapshot current scene color for water refraction (MakePacketDrawBuffTrans)
    PC_VK_POSTFX_DOF = 1,        // Depth-of-field (ccBufferSampling type 1)
    PC_VK_POSTFX_REFLEX = 2,     // Radial / transform feedback blur (ccBufferSampling type 0 / SetReflex)
    PC_VK_POSTFX_NOISE = 3,      // Raster noise (ccRasterNoize)
    PC_VK_POSTFX_INVERT = 4,     // Color inversion (ccBufferReverce)
    PC_VK_POSTFX_SHADOW_END = 5  // Composite accumulated stencil shadows
} PcVkPostFxKind;

typedef struct PcVkPostFx {
    int kind;                        // PcVkPostFxKind
    int blendType;                   // alphaBlendTbl index
    unsigned int color;              // RGBA (PS2 0..128 alpha)
    float zPos;                      // Eye-space Z threshold for DoF
    float cx, cy;                    // Center offset for Reflex
    float sx, sy;                    // Scale for Reflex
    float ox, oy;                    // Translation for Reflex
    float roll;                      // Rotation radians for Reflex
    float projA, projB;              // Linearization constants from active view->view_screen
    unsigned int scissor[4];
} PcVkPostFx;

// VIF 0x0F native-call executors (stored in ccLayer packet chains).
void PC_VkExecStaticMesh(void* cmd);
void PC_VkExecSkinnedMesh(void* cmd);
void PC_VkExecShadowVolume(void* cmd);
void PC_VkExecPostFx(void* cmd);

// Frame lifecycle (called around ccSystem::Ctrl's SendDMA).
void PC_VkSetFrameBuffers(unsigned int fbp0, unsigned int fbp1);
void PC_VkBeginFrame(int screenW, int screenH, unsigned int clearRgba);
void PC_VkEndFrame(void);

// Asset destruction hooks (prevent dangling cache pointers / VRAM leaks when areas unload).
void PC_VkInvalidateMesh(const void* key);
void PC_VkInvalidateTexture(const void* key);

// Mark a ccMmat as having per-frame in-place vertex/color/ST mutations (e.g. waterUVModifi).
void PC_VkMarkDynamicMmat(const void* mmat);

// Register texture identity metadata when ccTexChunk / ccClutChunk uploads via ccBltData.
void PC_VkNoteTexChunk(const void* texChunk, unsigned long long tex0, const void* bltData, int width, int height, int psm);
void PC_VkNoteClutChunk(const void* clutChunk, unsigned long long tex0, const void* bltData, int psm);

// Fixed-aspect screen hints (Book of Ryu, Staff Roll, SimplePlayStream 3D cutscene override).
void PC_SetBookFixedAspect(int on);
void PC_SetStaffRollFixedAspect(int on);
void PC_SetStream3DOverride(int on);

#ifdef __cplusplus
}
#endif

#endif
