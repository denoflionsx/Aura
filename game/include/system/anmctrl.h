#ifndef ANMCTRL_H
#define ANMCTRL_H

class ccStreamReader;

class ccAnmIndex;

// CCS frame data; flag 1 = fixed, 2 = keyed linear
class ccAnmCtrl {
public:
    /* 0x00 */ unsigned short ccstag;
}; /* size 0x2 */

class ccAnmCtrlWork {
public:
    /* 0x00 */ ccAnmCtrlWork* next;
    /* 0x04 */ ccAnmCtrl* ctrl;
    /* 0x08 */ ccAnmIndex* anmIndex;
} __attribute__((aligned(16))); /* size 0x10 */

class ccAnmIndexCntTbl {
public:
    /* 0x00 */ unsigned int lcnum;
    /* 0x04 */ ccAnmCtrl* ctrl;
}; /* size 0x8 */

class ccAnmCtrlColorFix {
public:
    /* 0x00 */ unsigned int val;
}; /* size 0x4 */

class ccAnmCtrlColorFixWork {
public:
    /* 0x00 */ unsigned int val;
} __attribute__((aligned(16))); /* size 0x10 */

class ccAnmCtrlColorLinerKey {
public:
    /* 0x00 */ unsigned int time;
    /* 0x04 */ unsigned int val;
}; /* size 0x8 */

class ccAnmCtrlColorLiner {
public:
    /* 0x00 */ unsigned int keyNum;
    /* 0x04 */ ccAnmCtrlColorLinerKey keyTbl[0];
}; /* size 0x4 */

class ccAnmCtrlColorLinerWork {
public:
    /* 0x00 */ unsigned int val;
    /* 0x04 */ unsigned int fcnt;
    /* 0x08 */ ccAnmCtrlColorLinerKey* key;
} __attribute__((aligned(16))); /* size 0x10 */

class ccAnmCtrlFloatFix {
public:
    /* 0x00 */ float val;
}; /* size 0x4 */

class ccAnmCtrlFloatFixWork {
public:
    /* 0x00 */ float val;
} __attribute__((aligned(16))); /* size 0x10 */

class ccAnmCtrlFloatLinerKey {
public:
    /* 0x00 */ unsigned int time;
    /* 0x04 */ float val;
}; /* size 0x8 */

class ccAnmCtrlFloatLiner {
public:
    /* 0x00 */ unsigned int keyNum;
    /* 0x04 */ ccAnmCtrlFloatLinerKey keyTbl[0];
}; /* size 0x4 */

class ccAnmCtrlFloatLinerWork {
public:
    /* 0x00 */ float val;
    /* 0x04 */ unsigned int fcnt;
    /* 0x08 */ ccAnmCtrlFloatLinerKey* key;
} __attribute__((aligned(16))); /* size 0x10 */

class ccAnmCtrlFVec3Fix {
public:
    /* 0x00 */ float x;
    /* 0x04 */ float y;
    /* 0x08 */ float z;
}; /* size 0xc */

class ccAnmCtrlFVec3FixWork {
public:
    /* 0x00 */ ccAnmCtrlFVec3Fix* fix;
} __attribute__((aligned(16))); /* size 0x10 */

class ccAnmCtrlFVec3LinerKey {
public:
    /* 0x00 */ unsigned int time;
    /* 0x04 */ float x;
    /* 0x08 */ float y;
    /* 0x0C */ float z;
}; /* size 0x10 */

class ccAnmCtrlFVec3Liner {
public:
    /* 0x00 */ unsigned int keyNum;
    /* 0x04 */ ccAnmCtrlFVec3LinerKey keyTbl[0];
}; /* size 0x4 */

class ccAnmCtrlFVec3LinerWork {
public:
    /* 0x00 */ float x;
    /* 0x04 */ float y;
    /* 0x08 */ float z;
    /* 0x0C */ unsigned int fcnt;
    /* 0x10 */ ccAnmCtrlFVec3LinerKey* key;
} __attribute__((aligned(16))); /* size 0x20 */

// Stored in degrees
class ccAnmCtrlRotFix {
public:
    /* 0x00 */ float vec[4];
}; /* size 0x10 */

class ccAnmCtrlRotFixWork {
public:
    /* 0x00 */ sceVu0FMATRIX mat;
}; /* size 0x40 */

class ccAnmCtrlRotLinerKey {
public:
    /* 0x00 */ float axis[4] __attribute__((aligned(16)));
    /* 0x10 */ unsigned int time;
}; /* size 0x20 */

class ccAnmCtrlRotLiner {
public:
    /* 0x00 */ unsigned int keyNum;
    /* 0x10 */ sceVu0FMATRIX mat;
    /* 0x50 */ ccAnmCtrlRotLinerKey keyTbl[0];
}; /* size 0x50 */

class ccAnmCtrlRotLinerWork {
public:
    /* 0x00 */ float mat[4][4] __attribute__((aligned(16)));
    /* 0x40 */ unsigned int fcnt;
    /* 0x44 */ ccAnmCtrlRotLinerKey* key;
}; /* size 0x50 */

class ccObjChunk : public ccCoordChunk {
public:
    /* 0x10 */ ccObjChunk* next;
    /* 0x14 */ ccChunkIndex* modelIndex;
    /* 0x18 */ ccChunkIndex* shadowIndex;
    /* 0x1C */ ccChunkIndex* modifierIndex;
    /* 0x20 */ ccChunkIndex* layerIndex;
    /* 0x24 */ ccChunkIndex* slayerIndex;
}; /* size 0x28 */

class ccAnmIndexTbl {
public:
    /* 0x00 */ ccChunkIndex* index;
    /* 0x04 */ ccAnmCtrl* ctrl;
}; /* size 0x8 */

class ccAnmObjCtrlFlag {
public:
    unsigned int trans : 3;
    unsigned int rot : 3;
    unsigned int scale : 3;
    unsigned int tp : 3;
};

class ccAnmMatCtrlFlag {
public:
    unsigned int upos : 3;
    unsigned int vpos : 3;
};

class ccAnmLightCtrlFlag {
public:
    unsigned int trans : 3;
    unsigned int rot : 3;
    unsigned int color : 3;
    unsigned int intensity : 3;
    unsigned int farDownStart : 3;
    unsigned int farDownEnd : 3;
    unsigned int hotSpot : 3;
    unsigned int fallOff : 3;
};

class ccAnmObjCtrl : public ccAnmCtrl {
public:
    class ccAnmObjCtrlFlag flag;
    void* trans;
    void* rot;
    void* scale;
    void* tp;
};

class ccAnmMatCtrl : public ccAnmCtrl {
public:
    /* 0x04 */ ccAnmMatCtrlFlag flag;
    /* 0x08 */ void* upos;
    /* 0x0C */ void* vpos;
}; /* size 0x10 */

class ccAnmDistantLightCtrl : public ccAnmCtrl {
public:
    class ccAnmLightCtrlFlag flag;
    void* rot;
    void* color;
    void* intensity;
};

class ccAnmDirectLightCtrl : public ccAnmCtrl {
public:
    class ccAnmLightCtrlFlag flag;
    void* trans;
    void* rot;
    void* color;
    void* intensity;
    void* farDownStart;
    void* farDownEnd;
    void* hotSpot;
    void* fallOff;
};

class ccAnmSpotLightCtrl : public ccAnmCtrl {
public:
    class ccAnmLightCtrlFlag flag;
    void* trans;
    void* rot;
    void* color;
    void* intensity;
    void* farDownStart;
    void* farDownEnd;
    void* hotSpot;
    void* fallOff;
};

class ccAnmOmniLightCtrl : public ccAnmCtrl {
public:
    class ccAnmLightCtrlFlag flag;
    void* trans;
    void* color;
    void* intensity;
    void* farDownStart;
    void* farDownEnd;
};

class ccPartChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccPartChunk* next;
    /* 0x0C */ ccChunkIndex* parentIndex;
}; /* size 0x10 */

class ccLayerChunk : public ccChunkBasis {
public:
    /* 0x08 */ short pri;
}; /* size 0xC */

class ccMorpherChunk : public ccChunkBasis {
public:
    /* 0x08 */ ccChunkIndex* modelIndex;
}; /* size 0xC */

unsigned int ccAnmCtrlColor_GetSize(unsigned int flag);
void ccAnmCtrlColor_Init(char*& work, void* ctrl, unsigned int flag);
void ccAnmCtrlColor_Set(float* val, char*& work, unsigned int time, unsigned int flag);
void* ccAnmCtrlColor_SetCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, unsigned int flag, unsigned int frameMax);
unsigned int ccAnmCtrlFloat_GetSize(unsigned int flag);
void ccAnmCtrlFloat_Init(char*& work, void* ctrl, unsigned int flag);
void ccAnmCtrlFloat_Set(float& val, char*& work, unsigned int time, unsigned int flag, float defval);
#ifdef PC_PORT
void ccAnmCtrlFloatUV_Set(float& val, char*& work, unsigned int time, unsigned int flag, float defval);
#endif
void* ccAnmCtrlFloat_SetCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, unsigned int flag, unsigned int frameMax);
unsigned int ccAnmCtrlFVec3_GetSize(unsigned int flag);
void ccAnmCtrlFVec3_Init(char*& work, void* ctrl, unsigned int flag);
void* ccAnmCtrlFVec3_SetCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, unsigned int flag, unsigned int frameMax);
unsigned int ccAnmCtrlRot_GetSize(unsigned int flag);
void ccAnmCtrlRot_Init(char*& work, void* ctrl, unsigned int flag);
void* ccAnmCtrlRot_SetCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, unsigned int flag, unsigned int frameMax);
void ccAnmCtrlRot_Set(float (*m0)[4], char*& work, unsigned int time, unsigned int flag);

void ccAnmCtrlFVec3_Set(float* vec, char*& work, unsigned int time, unsigned int flag);
void ccAnmCtrlFVec3_Set(float (*m1)[4], char*& work, unsigned int time, unsigned int flag);

#endif
