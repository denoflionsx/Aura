#ifndef PC_VK_RENDER_H
#define PC_VK_RENDER_H

#ifdef __cplusplus
extern "C" {
#endif

int PC_VkActive(void);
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
