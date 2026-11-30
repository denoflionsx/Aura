// Native Vulkan renderer C/C++98 bridge included by game/ units.
// Commands travel in ccLayer's double-buffered ccDrawPacketCtrl via VIF 0x0F packets
// to preserve layer ordering, ccDLSort, and flipFlag frozen layers.
#ifndef PC_VK_RENDER_H
#define PC_VK_RENDER_H

#ifdef __cplusplus
extern "C" {
#endif

int PC_VkActive(void);
int PC_VkPadFrustumCull(void);
/* UI mods' map picture (port/game/hud_scale.cpp): whether a mod draws it (lately), and the minimap
   layer's SCISSOR_1 value this frame (0: no map) with whether its draws stay off the screen. */
int PC_VkMapWanted(void);
void PC_VkSetMapLayer(unsigned long long scissor, int offscreen);
/* The map layer's tags (syslayer.cpp AddAll, while a mod wants the picture): its draws are those
   between a call with a non-null argument and one with null. */
void PC_VkMapTag(void* begin);
/* UI mods' portraits (port/game/heads.cpp): whether a mod draws one (lately); the heads layers'
   tags (their draws go into the heads picture, not the screen), and each slot's view (its draws are
   that slot's: their scissor, the slot's frame on the screen, fills the slot's square). */
int PC_VkHeadsWanted(void);
void PC_VkHeadTag(void* begin);
void PC_VkSetHeadView(int slot, const void* view);

typedef struct PcVkStaticMesh {
    unsigned long long instanceId, cameraId, meshKey;
    float localWorld[4][4], worldView[4][4], viewScreen[4][4];
    float lightNormal[4][4], lightColor[4][4];
    float fog[4];
    unsigned int fogColor;
    float vertexScale, transparency, uvOffset[2];
    unsigned int vertexNum, modelType, prim, dynamicVerts, isWaterRefract;
    unsigned long long tex0, tex1, clamp, alpha, test, zbuf;
    unsigned int scissor[4];
    const short* vertex;
    const signed char* normal;
    const unsigned char* color;
    const unsigned short* st;
} PcVkStaticMesh;

typedef struct PcVkSkinnedMesh {
    unsigned long long instanceId, cameraId, meshKey;
    float localWorld[4][4], worldView[4][4], viewScreen[4][4];
    float lightNormal[4][4], lightColor[4][4];
    float fog[4];
    unsigned int fogColor;
    float transparency, uvOffset[2];
    unsigned int vertexNum, offsetNum, boneFlag, boneCount, prim;
    unsigned long long tex0, tex1, clamp, alpha, test, zbuf;
    unsigned int scissor[4];
    const void* csBoneData;
    unsigned int csBoneSize, pad;
    float boneMatrices[64][4][4];
} PcVkSkinnedMesh;

typedef struct PcVkShadowVolume {
    unsigned long long instanceId, cameraId, meshKey;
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

void PC_VkInvalidateMesh(const void* key);
void PC_VkInvalidateTex(const void* key);
unsigned int PC_VkTexEpoch(void);
void PC_VkMarkDynamicMmat(const void* mmat);

void PC_SetBookFixedAspect(int on);
void PC_SetStaffRollFixedAspect(int on);
void PC_SetStream3DOverride(int on);

#ifdef __cplusplus
}
#endif

#endif
