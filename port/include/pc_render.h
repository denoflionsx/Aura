// The render-command layer (docs/modernization.md, milestone 5): records the game's draw code
// fills in place of VIF/VU1 packets, and their executors (port/ps2/render_native.cpp). A record
// travels in the layer's display list as a native-call packet (VIF1 command 0x0F), so it runs in
// the order the layer's lists and depth sort give, as the packets it replaces did.
// C and C++98 compatible: game code includes it.
#ifndef PC_RENDER_H
#define PC_RENDER_H

#ifdef __cplusplus
extern "C" {
#endif

// A static model's mesh (ccModel::Draw, an mmat): what the material packet and the model packet
// sent (GS registers, VU1 object parameters, the vertex batches) for the microcode: unlit,
// mc01_Start with mc_DrawTriFast (wholly inside the view) or mc_DrawTriSFast (clipped); lit
// (type 1), mc02_Start with mc_DrawTriL or mc_DrawTriLC.
typedef struct PcStaticMesh {
    float localScreen[4][4]; // the matrix packet's (mc_SetMatrix: VF01-VF04)
    float fog[4];            // fogMin, fogMax, fogB, fogA (VF15)
    float t;                 // transparency (VF16.w)
    unsigned int primTag;    // PrimTag(prim): the first batch's GIF tag, upper word (VF17.y)
    unsigned int uv;         // the material's UV offset, u | v << 16 (VIF1's ROW: ST unpack in offset mode)
    unsigned int vertexNum;
    unsigned int type;       // the model's type bits (1: lit, 0x200: default colors, 0x400: no ST)
    unsigned int clip;       // crosses the view's edges (the bounding box check's 2): mc_DrawTriSFast
    unsigned long long gsRegs[8][2]; // the material's A+D writes (data, register)
    unsigned int objParam[8];        // the material packet's VU1 qw 8-9 (mc_SetObjParam's VF16, VF17)
    const short* vertex;             // ccModelDmaVertex: x, y, z
    const signed char* normal;       // ccModelDmaNormal: x, y, z (lit), and s, the strip flag (ADC)
    const unsigned char* color;      // ccModelDmaColor (unlit, unless type 0x200)
    const unsigned short* st;        // ccModelDmaST (unless type 0x400)
    // What localScreen is made of (localScreen = viewScreen x worldView x localWorld), for
    // interpolated frames to move the camera rather than blend each mesh's matrix (milestone 4):
    float localWorld[4][4]; // the mesh's placement (its local_world times its vertex scale)
    float worldView[4][4];  // the view's camera (ccView::world_view)
    float viewScreen[4][4]; // and projection (ccView::view_screen)
    unsigned int camera;    // 1: the three are set
    unsigned int pad2[3];
} PcStaticMesh;

void PC_RenderStaticMesh(void* mesh); // the executor (a native-call packet's function)

// The game sends a frame's lists (ccSystem::Ctrl, before SendDMA): the records that follow are the
// next frame's (milestone 4: interpolated frames pair each with the frame before's).
void PC_RenderFrame(void);

// A sprite batch (ccSprite::SendPacket: the sprites, the menus, the fonts): its GS state (the
// texture, test, depth and blend registers as A+D) and its quads (a GIF packet in the sprite's
// format, ccSprite::SetPrim's tag), with the texture's identity (its chunk and palette, or the
// image group), for a renderer that keeps textures by what they are rather than where in GS
// memory they went. The executor sends both packets as the sprite's own VIF DIRECTs did.
typedef struct PcSpriteBatch {
    const void* state;      // GIF packet: the tag and 7 A+D (ccSpriteTex from its giftag)
    unsigned int stateQwc;
    const void* quads;      // GIF packet (0 when there are none)
    unsigned int quadsQwc;
    const void* texChunk;   // ccTexChunk, or 0
    const void* clutChunk;  // ccClutChunk, or 0
    const void* bltGrp;     // ccBltGrp (an image group in place of a chunk), or 0
    int ctrl, type, nreg, count;
} PcSpriteBatch;

void PC_RenderSpriteBatch(void* batch);

// A texture or CLUT upload (ccBltData::MakePacketLoadDataSub: every chunk's image data, each
// mip level and palette): the transfer's registers and the image's data, which stays the chunk's
// (ccBltData::dataAdrs). Without the GPU renderer the executor sends the packets the game did (a
// DIRECT of BITBLTBUF, TRXPOS, TRXREG, TRXDIR and the IMAGE tag, then the data); with it the
// upload goes by identity (gs::upload_identity): one copy of each distinct content, and GS memory
// written only when something reads it there.
typedef struct PcTexUpload {
    const void* data;            // the image's quadwords
    unsigned int qwc;
    unsigned int pad;
    unsigned long long bitbltbuf; // destination fields only (the source half 0, as the packet had)
    unsigned long long trxreg;
    const void* blt;             // the ccBltData (which source the data is: its copy is kept by it)
} PcTexUpload;

void PC_RenderTexUpload(void* upload);

// IMOQ_NATIVE_RENDER=0: the game builds the VIF/VU1 packets as before (comparisons).
int PC_NativeRender(void);

#ifdef __cplusplus
}
#endif

#endif
