// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 3285 after 2042
#pragma name_counter 3866 after 2379

#include "cchalt.h"
#include "libvu0.h"
#include "math.h"
#include "portability.h"
#include "string.h"
#include "system/anmctrl.h"
#include "system/font.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/ringbuff.h"
#include "system/shadow.h"
#include "system/syspcm.h"
#include "system/sysview.h"
#include "system/thread.h"
#include "system/syslayer.h"
#include "system/sysmem.h"

#pragma optimization_level 4

ccStream* ccscRoot;
ccStream* pcmTransStream;

ccStreamReader::ccStreamReader()
{
}

ccStreamReader::~ccStreamReader()
{
}

void ccStreamReader::SetStreamBuffer(void* blockAdrs, int blockSize, short blockNum, short (*check)(), short flag)
{
    OpenBuffer(blockAdrs, blockSize, blockNum);
}

void ccStreamReader::SetDataAdrs(void* dataAdrs)
{
    OpenData(dataAdrs);
}

// FAKEMATCH
static int DroppedSysCount()
{
    return ccSys->count;
}

void (*funcDefaultNoteProcess)(ccAnmNote*);

void ccStream::Init(ccStreamReader* _reader)
{



    cpathIndex = 0;
    chunkIndex = 0;
    cpathIndexNum = 0;
    chunkIndexNum = 0;
    ccsName[0] = 0;


    cnoObjRoot = 0;
    cnoCameraRoot = 0;
    cptr = &defaultCamera;
    sceVu0CopyVector(ambient, ccDefAmbientColor);
    defaultShadow = 0;
    defaultLayer = 0;


    bboxChunkRoot = 0;
    clumpChunkRoot = 0;
    texChunkRoot = 0;
    clutChunkRoot = 0;
    effChunkRoot = 0;
    lightChunkRoot = 0;
    materialChunkRoot = 0;
    camChunkRoot = 0;
    modelChunkRoot = 0;
    objChunkRoot = 0;
    extObjChunkRoot = 0;
    hitChunkRoot = 0;
    anmChunkRoot = 0;
    partChunkRoot = 0;
    dummyPointChunkRoot = 0;
    dummyPosRotChunkRoot = 0;
    layerChunkTbl = 0;




    anmIndex = 0;
    anm = 0;


    funcNoteProcess = funcDefaultNoteProcess;

    modifyMat = 0;
    drawLayerList = 0;

    chunkFlag = 1;
    shadowChunkFlag = 1;
    sceneSizeTbl = 0;
    frameOffsetTbl = 0;
    frameDataStart = 0;



    dupFlag = 0;
    noteRoot = 0;
    frameNow = 0;
    frameEnd = 0;
    frameMax = 1;
    frameSpd = 0x100;
    frameCnt = 0;
    ctrl = 0;
    error = 0;
    state = 0;
    section = 0;
    overCheck = 0;

    sceneTscb = 0;
    interp = 0;
    interpAlpha = 1.0f;
    debugCam.spd = 0.0f;
    sceVu0UnitMatrix(debugCam.mat);

    if (!_reader) {
        _reader = new ccStreamReader;
        dupFlag |= 2;
    }
    reader = _reader;
    readBuff = _reader;


    next = ccscRoot;
    ccscRoot = this;
}

ccStream::ccStream(ccStreamReader* reader)
{
    Init(reader);
    dataTop = 0;
}

#ifdef PC_PORT
void PC_CcsMissing(const char* name); // port/game/heap_debug.cpp: which file, in the log, before the halt
#endif
ccStream* ccStream::GetCCSAdrs(const char* name)
{
    ccStream* ccs;

    for (ccs = ccscRoot; ccs; ccs = ccs->next) {
        if (strcmp(ccs->ccsName, name) == 0) {
            return ccs;
        }
    }

#ifdef PC_PORT
    PC_CcsMissing(name);
#endif
    ccHalt();
    return 0;
}

// A missing stream is not fatal
ccStream* ccStream::GetCCSAdrsNE(const char* name)
{
    ccStream* ccs;
    for (ccs = ccscRoot; ccs; ccs = ccs->next) {
        if (strcmp(ccs->ccsName, name) == 0) {
            return ccs;
        }
    }
    return 0;
}

ccStream* ccStream::GetCCSAdrs(ccStream* check)
{
    ccStream* ccs;
    for (ccs = ccscRoot; ccs; ccs = ccs->next) {
        if (check == ccs) {
            return ccs;
        }
    }
    return 0;
}

static inline int OwnsIndex(ccStream* ccs, ccChunkIndex* idx)
{
    return idx >= ccs->chunkIndex && idx < &ccs->chunkIndex[ccs->chunkIndexNum] ? 1 : 0;
}

// Unbinds other streams' references first; index 0 is the stream
ccStream::~ccStream()
{
    ccStream* ccs;
    int i;
    ccChunkIndex* index;
    void* chunk;
    void* subst;
    ccStream* now;
    for (ccs = ccscRoot; ccs != this; ccs = ccs->next) {
        if (!ccs) {
            return;
        }
    }

    InterpDestroy();

    if (layerChunkTbl) {
        delete layerChunkTbl;
        layerChunkTbl = 0;
    }


    if (dupFlag & 2) {
        delete reader;
        reader = 0;
        dupFlag &= ~2;
    }


    for (ccs = ccscRoot; ccs; ccs = ccs->next) {


        if (ccs != this) {


            chunkFlag = 0;
            for (i = 0; i < ccs->chunkIndexNum; i++) {

                index = &ccs->chunkIndex[i];

                if (index->path[0] == '#') {


                    if (index->chunk && index->chunk != (ccChunkBasis*)4) {



                        if (OwnsIndex(this, index->chunk->index)) {
                            index->chunk = (ccChunkBasis*)4;
                            index->ccstag = 0;
                            chunkFlag = 1;
                        }
                    }
                }
            }
            ccs->chunkFlag |= chunkFlag;
        }
    }



    for (i = 1; i < chunkIndexNum; i++) {
        index = &chunkIndex[i];

        if (index->path[0] == '#') {
            index->chunk = 0;
            index->subst = 0;
        }

        chunk = index->chunk;
        subst = index->subst;
        switch (index->ccstag) {
        case 0x1900:
            if (chunk) {
                delete (ccMorpherChunk*)chunk;
            }
            index->subst = 0;
            index->chunk = 0;
            break;
        case 0x600:
            if (subst) {
                delete (ccLight*)subst;
            }
            if (chunk) {
                DelLightChunk(chunk);
            }
            index->subst = 0;
            index->chunk = 0;
            break;
        case 0x500:
            if (subst) {
                delete (ccCam*)subst;
            }
            if (chunk) {
                DelCamChunk((ccCamChunk*)chunk);
            }
            index->chunk = 0;
            index->subst = 0;
            break;
        case 0x700:
            if (chunk) {
                delete (ccAnmChunk*)chunk;
            }
            index->chunk = 0;
            break;
        case 0x900:
            if (subst) {
                delete (ccClump*)subst;
            }
            if (chunk) {
                DelClumpChunk((ccClumpChunk*)chunk);
            }
            index->chunk = 0;
            index->subst = 0;
            break;

        case 0x1700:
            if (chunk) {
                delete (ccLayerChunk*)chunk;
            }
            index->chunk = 0;
            index->subst = 0;
            break;

        case 0x1800:
            if (chunk) {
                delete (ccShadowChunk*)chunk;
            }
            index->chunk = 0;
            index->subst = 0;
            break;

        case 0x100:

            if (chunk) {
                DelObjChunk((ccObjChunk*)chunk);
            }
            index->chunk = 0;
            index->subst = 0;
            break;
        case 0xA00:

            if (chunk) {
                ccFree(chunk);
                index->chunk = 0;
            }
            index->subst = 0;
            break;
        case 0xD00:

            if (chunk) {
                DelPartChunk((ccPartChunk*)chunk);
            }
            index->chunk = 0;
            index->subst = 0;
            break;
        case 0xE00:
            if (chunk) {
                DelEffChunk((ccEffChunk*)chunk);
            }
            index->subst = 0;
            index->chunk = 0;
            break;
        case 0xB00:
            if (chunk) {
                DelHitChunk((ccHitChunk*)chunk);
            }
            index->chunk = 0;
            index->subst = 0;
            break;
        case 0xC00:
            if (chunk) {
                DelBboxChunk((ccBboxChunk*)chunk);
            }
            index->chunk = 0;
            index->subst = 0;
            break;
        case 0x800:

            if (chunk) {
                DelModelChunk((ccModelChunk*)chunk);
            }
            index->chunk = 0;
            index->subst = 0;
            break;
        case 0x200:
            if (subst) {
                delete (ccMaterial*)subst;
            }
            if (chunk) {
                DelMaterialChunk((ccMaterialChunk*)chunk);
            }
            index->chunk = 0;
            index->subst = 0;
            break;
        case 0x300:
            if (chunk) {
                delete (ccTexChunk*)chunk;
            }
            index->chunk = 0;
            break;
        case 0x400:
            if (chunk) {
                delete (ccClutChunk*)chunk;
            }
            index->chunk = 0;
            break;
        case 0x1300:
            if (chunk) {
                ccFree(chunk);
            }
            index->chunk = 0;
            break;
        case 0x1400:

            if (chunk) {
                ccFree(chunk);
            }
            index->chunk = 0;
            break;
        case 0x1000:
            index->chunk = 0;
            break;
        }
    }












    ccFree(chunkIndex);
    ccFree(cpathIndex);
    ccFree(sceneSizeTbl);
    chunkIndex = 0;
    cpathIndex = 0;
    sceneSizeTbl = 0;



    if (ccscRoot) {
        if (ccscRoot == this) {
            ccscRoot = next;
        }
        else {
            for (now = ccscRoot; now->next; now = now->next) {
                if (now->next == this) {
                    now->next = now->next->next;
                    break;
                }
            }
        }
    }
}

void ccStream::DelBboxChunk(ccBboxChunk* chunk)
{
    ccFree(chunk);
}

void ccStream::DelModelChunk(ccModelChunk* modelChunk)
{
    ccMmatChunk* mmatChunk;

    for (mmatChunk = modelChunk->mmat; mmatChunk < &modelChunk->mmat[modelChunk->mmatNum]; mmatChunk++) {
        ccFree(mmatChunk->csBoneData);
        ccFree(mmatChunk->stData);
        ccFree(mmatChunk->colorData);
        ccFree(mmatChunk->normalData);
        ccFree(mmatChunk->vertexData);
        ccFree(mmatChunk->dmaTagData);
        ccFree(mmatChunk->offsetTbl);
        ccFree(mmatChunk->boneData);
        ccFree(mmatChunk->bone2Id);
    }

    ccFree(modelChunk);
}

void ccStream::DelClumpChunk(ccClumpChunk* chunk)
{
    ccFree(chunk->parentTbl);
    ccFree(chunk);
}

void ccStream::DelPartChunk(ccPartChunk* chunk)
{
    ccFree(chunk);
}

void ccStream::DelObjChunk(ccObjChunk* chunk)
{
    ccFree(chunk);
}

void ccStream::DelEffChunk(ccEffChunk* chunk)
{
    ccFree(chunk);
}

void ccStream::DelHitChunk(ccHitChunk* chunk)
{
    ccFree(chunk->hitModel);
    ccFree(chunk);
}

void ccStream::DelMaterialChunk(ccMaterialChunk* chunk)
{
    ccFree(chunk);
}

void ccStream::DelCamChunk(ccCamChunk* chunk)
{
    ccFree(chunk);
}

void ccStream::DelLightChunk(void* chunk)
{
    ccFree(chunk);
}

// Retail halts on a 'CCSF' first word
void ccStream::DecodeSetup()
{
    unsigned int vcheck;
    unsigned short category;
    if (dataTop) {
        reader->OpenData(dataTop);
    }
    readBuff = reader;
    readBuff->overCheck = overCheck;

    vcheck = readBuff->ReadU32();


    if (vcheck == 0x46534343) {

        ccHalt();
    }


    version = 0x80;


    readBuff->ReadU32();
    category = vcheck;
    if (category != 1) {
        ccHalt();
    }
    readBuff->ReadU32();
    DecodeHeaderSection();

    category = readBuff->ReadU16();
    readBuff->ReadU16();
    readBuff->ReadU32();
    if (category != 2) {
        ccHalt();
    }
    DecodeIndexSection();


    category = readBuff->ReadU16();
    readBuff->ReadU16();
    readBuff->ReadU32();
    if (category != 3) {
        ccHalt();
    }
    DecodeSetupSection();
}

// '#' paths are external references and never match
void ccStream::GetChunkAdrs(const char* name, ccChunkSearchResult* result)
{
    ccSearchChunkName tmp;
    ccChunkIndex* index;
    int i;
    ccSetSearchChunkName(tmp, name);


    for (i = 0; i < chunkIndexNum; i++) {
        if (chunkIndex[i].path[0] != '#') {
            if ((index = ccMatchIndex(tmp, &chunkIndex[i]))) {

                result->SetTbl(index->chunk);
            }
        }
    }
}

// Halts on a missing chunk unless f is set
ccChunkBasis* ccStream::GetChunkAdrsF(const char* name, int f)
{
    ccSearchChunkName tmp;
    ccChunkIndex* index;
    int i;
    ccSetSearchChunkName(tmp, name);

    for (i = 0; i < chunkIndexNum; i++) {
        if (chunkIndex[i].path[0] != '#') {
            if ((index = ccMatchIndex(tmp, &chunkIndex[i]))) {

                return index->chunk;
            }
        }
    }

    if (!f) {


        ccHalt();
    }
    return 0;
}

// During a scene, substitutes come from its animation index
void* ccStream::GetSubstAdrsF(const char* name, int f)
{
    ccSearchChunkName tmp;
    ccChunkIndex* index;
    unsigned int l_chunkIndexNum;
    ccChunkIndex* l_chunkIndex;
    ccAnmIndex* l_anmIndex;
    unsigned int i;
    l_chunkIndexNum = chunkIndexNum;
    l_chunkIndex = chunkIndex;
    l_anmIndex = anmIndex;

    ccSetSearchChunkName(tmp, name);


    for (i = 0; i < l_chunkIndexNum; i++) {
        if (l_chunkIndex[i].path[0] != '#') {
            if ((index = ccMatchIndex(tmp, &l_chunkIndex[i]))) {
                if (state & 8) {

                    return l_anmIndex[i].subst;
                }

                return l_chunkIndex[i].subst;
            }
        }
    }

    if (!f) {


        ccHalt();
    }
    return 0;
}

// Local chunk number to animation slot; adds new ones
static inline unsigned int GetObjectALCNum(ccAnmIndexCntTbl* tbl, unsigned int& num, unsigned int lcnum)
{
    unsigned int i;

    lcnum = lcnum * 4 + 1;
    for (i = 0; i < num; i++) {
        if (tbl[i].lcnum == lcnum) {
            goto found;
        }
    }

    tbl[i].lcnum = lcnum;
    tbl[i].ctrl = 0;
    num = i + 1;
found:
    return i;
}

static inline unsigned int CopyU32(ccStreamReader* readPtr, unsigned char*& dataPtr)
{
    return *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
}

// Flag word: each clear bit means a value follows
static void ConvALCNum_Obj(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    unsigned int flag;

    unsigned int alc = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    *((unsigned int*&)dataPtr)++ = alc;
    flag = CopyU32(readPtr, dataPtr);
    if (!(flag & 0x2)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x4)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x8)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x10)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x20)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x40)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x80)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x100)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x200)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x400)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x800)) {
        *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    }
}

// Object-style flag word: position, target, roll, lens
static void ConvALCNum_Camera(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    unsigned int flag;

    unsigned int alc = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    *((unsigned int*&)dataPtr)++ = alc;
    flag = CopyU32(readPtr, dataPtr);
    if (!(flag & 0x2)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x4)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x8)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x10)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x20)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x40)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x80)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
    if (!(flag & 0x100)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
}

// Groups of 16-bit vertex triples, each padded to a word
static void ConvALCNum_ModelVertex(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    unsigned int i;
    unsigned int j;
    unsigned int n;
    unsigned int m;
    unsigned int alc = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    *((unsigned int*&)dataPtr)++ = alc;
    n = CopyU32(readPtr, dataPtr);
    for (i = 0; i < n; i++) {

        m = CopyU32(readPtr, dataPtr);
        for (j = 0; j < m; j++) {
            *((unsigned short*&)dataPtr)++ = readPtr->ReadU16();
            *((unsigned short*&)dataPtr)++ = readPtr->ReadU16();
            *((unsigned short*&)dataPtr)++ = readPtr->ReadU16();
        }
        readPtr->ReadPadding(4);
        dataPtr = (unsigned char*)(((upointer)dataPtr + 3) & ~3);
    }
}

static void ConvALCNum_FsetMatCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num, unsigned int frameMax)
{
    union {
        unsigned int value;
        ccAnmMatCtrlFlag packed;
    } input;
    const unsigned int alc = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    input.value = readPtr->ReadU32();

    ccAnmMatCtrl* ctrl = new ccAnmMatCtrl;
    ctrl->ccstag = 0x202;
    ctrl->flag = input.packed;
    // Each texture coordinate uses three bits of the packed control word.
    ctrl->upos = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, input.value, frameMax);

    ctrl->vpos = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, input.value >> 3, frameMax);
    // Keep the first controller. Fixed channels point into the frame data.
    if (tbl[alc].ctrl == 0) {
        tbl[alc].ctrl = ctrl;
    }
    else {
        if (ctrl->upos != 0 && ctrl->flag.upos != 1) {
            ccFree(ctrl->upos);
        }
        if (ctrl->vpos != 0 && ctrl->flag.vpos != 1) {
            ccFree(ctrl->vpos);
        }
        delete ctrl;
    }
}

// Header is tag, padding, size word; returns the tag
static inline unsigned short ConvChunkHeader(ccStreamReader* readPtr, unsigned char*& dataPtr)
{
    unsigned short tag = readPtr->ReadU16();

    *((unsigned short*&)dataPtr)++ = tag;
    readPtr->ReadPadding(4);
    dataPtr = (unsigned char*)(((spointer)dataPtr + 3) & ~3);
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    return tag;
}

// Count, then a target slot and weight word per entry
static inline void ConvALCNum_Morpher(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    *((unsigned int*&)dataPtr)++ = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    unsigned int n;
    unsigned int i;

    *((unsigned short*&)dataPtr)++ = n = readPtr->ReadU16();
    readPtr->ReadPadding(4);
    dataPtr = (unsigned char*)(((upointer)dataPtr + 3) & ~3);
    for (i = 0; i < n; i++) {
        *((unsigned int*&)dataPtr)++ = GetObjectALCNum(tbl, num, readPtr->ReadU32());
        *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    }
}

// Mesh count, then a word count and words per mesh
static inline void ConvALCNum_ModelNormal(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    unsigned int m;
    unsigned int n;
    unsigned int i;
    unsigned int j;
    unsigned int alc = GetObjectALCNum(tbl, num, readPtr->ReadU32());

    *((unsigned int*&)dataPtr)++ = alc;
    n = CopyU32(readPtr, dataPtr);
    for (i = 0; i < n; i++) {
        m = CopyU32(readPtr, dataPtr);
        for (j = 0; j < m; j++) {
            *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
        }
    }
}

// Rotation, color word, optional extra word
static inline void ConvALCNum_DistantLight(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    *((unsigned int*&)dataPtr)++ = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    unsigned int flag;

    flag = CopyU32(readPtr, dataPtr);
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    if (flag & 0x20) {
        *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    }
}

// Position, rotation, color, attenuation
static inline void ConvALCNum_DirectLight(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    *((unsigned int*&)dataPtr)++ = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
}

// Position, rotation, color, attenuation, cone
static inline void ConvALCNum_SpotLight(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    *((unsigned int*&)dataPtr)++ = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
}

// Position, color, attenuation
static inline void ConvALCNum_OmniLight(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    *((unsigned int*&)dataPtr)++ = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
    *((float*&)dataPtr)++ = readPtr->ReadFloat();
}

// Tag 0x108: two words, meaning unknown
static inline void ConvALCNum_Obj108(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    *((unsigned int*&)dataPtr)++ = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
    *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
}

static void ConvALCNum_FsetObjCtrl(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num, unsigned int frameMax)
{
    ccAnmObjCtrl* ctrl;
    const unsigned int alc = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    const unsigned int flag = readPtr->ReadU32();

    ctrl = new ccAnmObjCtrl;
    ctrl->ccstag = 0x102;
    *(unsigned int*)&ctrl->flag = flag;
    tbl[alc].ctrl = ctrl;
    ctrl->trans = ccAnmCtrlFVec3_SetCtrl(readPtr, dataPtr, flag, frameMax);
    ctrl->rot = ccAnmCtrlRot_SetCtrl(readPtr, dataPtr, flag >> 3, frameMax);
    ctrl->scale = ccAnmCtrlFVec3_SetCtrl(readPtr, dataPtr, flag >> 6, frameMax);
    ctrl->tp = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, flag >> 9, frameMax);
}

static void ConvALCNum_FsetDistantLight(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num, unsigned int frameMax)
{
    ccAnmDistantLightCtrl* ctrl = new ccAnmDistantLightCtrl;

    ctrl->ccstag = 0x603;
    tbl[GetObjectALCNum(tbl, num, readPtr->ReadU32())].ctrl = ctrl;
    *(unsigned int*)&ctrl->flag = readPtr->ReadU32();
    ctrl->rot = ccAnmCtrlRot_SetCtrl(readPtr, dataPtr, ctrl->flag.rot, frameMax);
    ctrl->color = ccAnmCtrlColor_SetCtrl(readPtr, dataPtr, ctrl->flag.color, frameMax);
    ctrl->intensity = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.intensity, frameMax);
}

static void ConvALCNum_FsetDirectLight(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num, unsigned int frameMax)
{
    ccAnmDirectLightCtrl* ctrl = new ccAnmDirectLightCtrl;

    ctrl->ccstag = 0x605;
    tbl[GetObjectALCNum(tbl, num, readPtr->ReadU32())].ctrl = ctrl;
    *(unsigned int*)&ctrl->flag = readPtr->ReadU32();
    ctrl->trans = ccAnmCtrlFVec3_SetCtrl(readPtr, dataPtr, ctrl->flag.trans, frameMax);
    ctrl->rot = ccAnmCtrlRot_SetCtrl(readPtr, dataPtr, ctrl->flag.rot, frameMax);
    ctrl->color = ccAnmCtrlColor_SetCtrl(readPtr, dataPtr, ctrl->flag.color, frameMax);
    ctrl->intensity = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.intensity, frameMax);
    ctrl->farDownStart = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.farDownStart, frameMax);
    ctrl->farDownEnd = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.farDownEnd, frameMax);
    ctrl->hotSpot = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.hotSpot, frameMax);
    ctrl->fallOff = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.fallOff, frameMax);
}

static void ConvALCNum_FsetSpotLight(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num, unsigned int frameMax)
{
    ccAnmSpotLightCtrl* ctrl = new ccAnmSpotLightCtrl;

    ctrl->ccstag = 0x607;
    tbl[GetObjectALCNum(tbl, num, readPtr->ReadU32())].ctrl = ctrl;
    *(unsigned int*)&ctrl->flag = readPtr->ReadU32();
    ctrl->trans = ccAnmCtrlFVec3_SetCtrl(readPtr, dataPtr, ctrl->flag.trans, frameMax);
    ctrl->rot = ccAnmCtrlRot_SetCtrl(readPtr, dataPtr, ctrl->flag.rot, frameMax);
    ctrl->color = ccAnmCtrlColor_SetCtrl(readPtr, dataPtr, ctrl->flag.color, frameMax);
    ctrl->intensity = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.intensity, frameMax);
    ctrl->farDownStart = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.farDownStart, frameMax);
    ctrl->farDownEnd = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.farDownEnd, frameMax);
    ctrl->hotSpot = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.hotSpot, frameMax);
    ctrl->fallOff = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.fallOff, frameMax);
}

static void ConvALCNum_FsetOmniLight(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num, unsigned int frameMax)
{
    ccAnmOmniLightCtrl* ctrl = new ccAnmOmniLightCtrl;

    ctrl->ccstag = 0x609;
    tbl[GetObjectALCNum(tbl, num, readPtr->ReadU32())].ctrl = ctrl;
    *(unsigned int*)&ctrl->flag = readPtr->ReadU32();
    ctrl->trans = ccAnmCtrlFVec3_SetCtrl(readPtr, dataPtr, ctrl->flag.trans, frameMax);
    ctrl->color = ccAnmCtrlColor_SetCtrl(readPtr, dataPtr, ctrl->flag.color, frameMax);
    ctrl->intensity = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.intensity, frameMax);
    ctrl->farDownStart = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.farDownStart, frameMax);
    ctrl->farDownEnd = ccAnmCtrlFloat_SetCtrl(readPtr, dataPtr, ctrl->flag.farDownEnd, frameMax);
}

// Flag word and up to two values
static inline void ConvALCNum_Material(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num)
{
    *((unsigned int*&)dataPtr)++ = GetObjectALCNum(tbl, num, readPtr->ReadU32());
    unsigned int flag;

    flag = CopyU32(readPtr, dataPtr);
    if (!(flag & 1)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }

    if (!(flag & 2)) {
        *((float*&)dataPtr)++ = readPtr->ReadFloat();
    }
}

// Local chunk numbers become animation slots; builds keyed controllers
void ccAnmChunk::ConvLCNum2ALCNum(ccStreamReader* readPtr, unsigned char*& dataPtr, ccAnmIndexCntTbl* tbl, unsigned int& num, unsigned short version)
{
    unsigned int frame = 0;

    do {
        switch (ConvChunkHeader(readPtr, dataPtr)) {
        case 0x1901:
            ConvALCNum_Morpher(readPtr, dataPtr, tbl, num);
            break;
        case 0x101:
            ConvALCNum_Obj(readPtr, dataPtr, tbl, num);
            break;
        case 0x802:
            ConvALCNum_ModelVertex(readPtr, dataPtr, tbl, num);
            break;
        case 0x803:
            ConvALCNum_ModelNormal(readPtr, dataPtr, tbl, num);
            break;
        case 0x502:
            ConvALCNum_Camera(readPtr, dataPtr, tbl, num);
            break;
        case 0x601:
            ambient = CopyU32(readPtr, dataPtr) & 0xFFFFFF;
            break;
        case 0x602:
            ConvALCNum_DistantLight(readPtr, dataPtr, tbl, num);
            break;
        case 0x604:
            ConvALCNum_DirectLight(readPtr, dataPtr, tbl, num);
            break;
        case 0x606:
            ConvALCNum_SpotLight(readPtr, dataPtr, tbl, num);
            break;
        case 0x608:
            ConvALCNum_OmniLight(readPtr, dataPtr, tbl, num);
            break;
        case 0xFF01:
            frame = CopyU32(readPtr, dataPtr);
            if (frame == 1) {
                data = (unsigned int*)dataPtr;
            }
            break;
        case 0x108:
            ConvALCNum_Obj108(readPtr, dataPtr, tbl, num);
            break;
        case 0x102:
            ConvALCNum_FsetObjCtrl(readPtr, dataPtr, tbl, num, frameMax);
            break;
        case 0x202:
            ConvALCNum_FsetMatCtrl(readPtr, dataPtr, tbl, num, frameMax);
            break;
        case 0x603:
            ConvALCNum_FsetDistantLight(readPtr, dataPtr, tbl, num, frameMax);
            break;
        case 0x605:
            ConvALCNum_FsetDirectLight(readPtr, dataPtr, tbl, num, frameMax);
            break;
        case 0x607:
            ConvALCNum_FsetSpotLight(readPtr, dataPtr, tbl, num, frameMax);
            break;
        case 0x609:
            ConvALCNum_FsetOmniLight(readPtr, dataPtr, tbl, num, frameMax);
            break;
        case 0x201:
            ConvALCNum_Material(readPtr, dataPtr, tbl, num);
            flag |= 1;
            break;
        case 0x5:
            *((unsigned int*&)dataPtr)++ = readPtr->ReadU32();
            break;
        default:
            ccHalt();
            break;
        }

        if (num >= 1024) {
            ccHalt();
        }
    } while (frame < 0xFFFFFF00);
}

#include "system/anmctrl.cpp"

static ccAnmIndexCntTbl ALCNumTbl[1024];

// Converts indices, trims the chunk, links coordinates to parents
void ccStream::MakeAnimeIndex(ccAnmChunk* anmChunk)
{
    ccAnmIndexCntTbl* tbl;
    unsigned int num;
    unsigned char* readPtr;
    unsigned int i;
    unsigned int j;
    ccChunkIndex* index;
    upointer resize;
    ccCoordChunk* coord;
    tbl = ALCNumTbl;
    num = 0;
    readPtr = (unsigned char*)anmChunk->data;





    anmChunk->ConvLCNum2ALCNum(readBuff, readPtr, tbl, num, version);
    resize = ((upointer)readPtr + 15) & ~15;
    resize -= (upointer)anmChunk;
    if (resize > 0x20) {
        ccMemReduce(anmChunk, resize);
    }





    anmChunk->indexNum = num;
    anmChunk->indexTbl = (ccAnmIndexTbl*)ccMalloc(num * sizeof(ccAnmIndexTbl));
    for (i = j = 0; i < num; i++) {
        anmChunk->indexTbl[i].index = &chunkIndex[tbl[i].lcnum >> 2];
        anmChunk->indexTbl[i].ctrl = tbl[i].ctrl;
    }





    anmChunk->matNum = 0;
    anmChunk->parentTbl = (signed short*)ccMalloc(num * sizeof(signed short));
    for (i = j = 0; i < anmChunk->indexNum; i++) {
        index = anmChunk->indexTbl[i].index;
        switch (index->ccstag) {
        case 0x100:
        case 0xA00:
        case 0xE00:
        case 0xD00:
            coord = (ccCoordChunk*)index->chunk;

            for (j = 0; j < anmChunk->indexNum; j++) {
                if (coord->parentIndex == anmChunk->indexTbl[j].index) {

                    anmChunk->parentTbl[i] = j;
                    goto next;
                }
            }
            break;
        case 0x200:
            anmChunk->matNum++;
            break;
        }
        anmChunk->parentTbl[i] = -1;
    next:;
    }
}

// Resolves external references (chunk == 4) by path, both ways
void ccStream::CompleteIndexChunkAdrs()
{
    ccStream* ccs;
    ccChunkIndex* index;
    int i;
    int j;
    unsigned int l_chunkIndexNum;



    for (ccs = ccscRoot; ccs; ccs = ccs->next) {


        if (ccs != this) {

            if (ccs->chunkFlag) {


                chunkFlag = 0;
                for (i = 0; i < ccs->chunkIndexNum; i++) {


                    index = &ccs->chunkIndex[i];

                    if ((spointer)index->chunk == 4) {


                        for (j = 0; j < chunkIndexNum; j++) {
                            if (ccCmpChunkPathName(index->path, index->name, &chunkIndex[j], 2)) {

                                index->ccstag = chunkIndex[j].ccstag;
                                index->chunk = chunkIndex[j].chunk;
                                goto found;
                            }
                        }

                        chunkFlag = 1;
                    }
                found:;
                }
                ccs->chunkFlag = chunkFlag;
            }
        }
    }



    chunkFlag = 0;
    l_chunkIndexNum = chunkIndexNum;
    for (i = 0; i < l_chunkIndexNum; i++) {
        index = &chunkIndex[i];



        if ((spointer)index->chunk == 4) {


            for (ccs = ccscRoot; ccs; ccs = ccs->next) {

                if (ccs != this) {

                    for (j = 0; j < ccs->chunkIndexNum; j++) {


                        if (ccCmpChunkPathName(index->path, index->name, &ccs->chunkIndex[j], 2)) {

                            index->ccstag = ccs->chunkIndex[j].ccstag;
                            index->chunk = ccs->chunkIndex[j].chunk;






                            goto resolved;
                        }
                    }
                }
            }

            chunkFlag = 1;
        }
    resolved:;
    }
}

// Unresolved links are (index << 2) | 1
static inline void ResolveIndex(ccStream* ccs, unsigned int& index)
{
    if (index & 1) {
        index = reinterpret_cast<upointer>(&ccs->chunkIndex[index >> 2]);
    }
}

void ccStream::CompleteChunkAdrs()
{
    int i;
    int j;
    ccChunkIndex* index;
    ccChunkBasis* chunk;
    ccMmatChunk* mmat;

    for (i = 0; i < chunkIndexNum; i++) {


        index = &chunkIndex[i];
        if ((spointer)(chunk = index->chunk) == 4) {
            continue;
        }

        switch (index->ccstag) {

        case 0x800:

            if (chunk) {


                for (mmat = ((ccModelChunk*)chunk)->mmat; mmat < &((ccModelChunk*)chunk)->mmat[((ccModelChunk*)chunk)->mmatNum]; mmat++) {
                    ResolveIndex(this, reinterpret_cast<unsigned int&>(mmat->materialIndex));



                    for (j = 0; j < mmat->boneNum; j++) {
                        ResolveIndex(this, reinterpret_cast<unsigned int&>(mmat->boneData[j]));
                    }
                }
            }
            break;
        }
    }
}

// Null while missing or still external (4)
static inline ccChunkBasis* LoadedChunk(ccChunkIndex* index)
{
    if (index->chunk && index->chunk != (ccChunkBasis*)4) {
        return index->chunk;
    }

    return 0;
}

void ccStream::CompleteChunk()
{
    int i;
    int j;
    ccHitChunk* hitChunk;
    ccBboxChunk* bboxChunk;
    ccBboxChunk* next;
    ccChunkIndex* objIndex;
    ccClumpChunk* clumpChunk;
    ccStream* ccs;
    ccChunkIndex* modelIndex;
    ccChunkIndex* parentObjIndex;
    int checkFlag;
    int n;
    ccModelChunk* model;
    for (hitChunk = hitChunkRoot; hitChunk; hitChunk = hitChunk->next) {


        if (LoadedChunk(hitChunk->modelIndex)) {
            ((ccModelChunk*)LoadedChunk(hitChunk->modelIndex))->hitIndex = hitChunk->index;
        }
    }




    for (bboxChunk = bboxChunkRoot; bboxChunk; bboxChunk = next) {


        if (LoadedChunk(bboxChunk->modelIndex)) {

            ((ccModelChunk*)LoadedChunk(bboxChunk->modelIndex))->bbox = bboxChunk->bbox;
        }


        next = bboxChunk->next;

        bboxChunk->index->chunk = 0;
        ccFree(bboxChunk);
    }
    bboxChunkRoot = 0;











    for (clumpChunk = clumpChunkRoot; clumpChunk; clumpChunk = clumpChunk->next) {


        clumpChunk->parentTbl = (signed short*)ccMalloc(clumpChunk->objNum * sizeof(signed short));

        for (i = 0; i < clumpChunk->objNum; i++) {


            objIndex = clumpChunk->objIndexTbl[i];


            if (objIndex->ccstag == 0x100) {
                ccChunkBasis* chunk = LoadedChunk(((ccObjChunk*)objIndex->chunk)->modelIndex);
                if (chunk) {
                    if (static_cast<ccModelChunk*>(chunk)->type & 6) {

                        static_cast<ccModelChunk*>(chunk)->objIndexTbl = clumpChunk->objIndexTbl;
                        static_cast<ccModelChunk*>(chunk)->objIndexNum = clumpChunk->objNum;
                    }
                }
            }


            for (j = 0; j < clumpChunk->objNum; j++) {
                if (((ccCoordChunk*)objIndex->chunk)->parentIndex == clumpChunk->objIndexTbl[j]) {
                    clumpChunk->parentTbl[i] = j;
                    goto found;
                }
            }
            j = -1;
        found:
            clumpChunk->parentTbl[i] = j;
        }
    }

    // Clump shadow models move to their parent's shadow





    for (ccs = ccscRoot; ccs; ccs = ccs->next) {


        if (ccs->shadowChunkFlag) {


            for (clumpChunk = ccs->clumpChunkRoot; clumpChunk; clumpChunk = clumpChunk->next) {


                if (clumpChunk->shadowCheckFlag) {
                    checkFlag = 0;


                    for (i = 0; i < clumpChunk->objNum; i++) {



                        objIndex = ccGetExternalIndex(clumpChunk->objIndexTbl[i]);
                        if (objIndex) {

                            if (objIndex->ccstag == 0x100) {
                                modelIndex = ((ccObjChunk*)objIndex->chunk)->modelIndex;
                                if (modelIndex->chunk && (((ccModelChunk*)modelIndex->chunk)->type & 8)) {



                                    parentObjIndex = ccGetExternalIndex(clumpChunk->objIndexTbl[clumpChunk->parentTbl[i]]);
                                    if (parentObjIndex) {
                                        if (parentObjIndex->ccstag == 0x100) {
                                            ((ccObjChunk*)parentObjIndex->chunk)->shadowIndex = modelIndex;
                                        }
                                    }

                                    clumpChunk->objNum--;
                                    for (j = i; j < clumpChunk->objNum; j++) {

                                        n = clumpChunk->parentTbl[j + 1];
                                        if (i <= n) {
                                            n--;
                                        }
                                        clumpChunk->parentTbl[j] = n;
                                        clumpChunk->objIndexTbl[j] = clumpChunk->objIndexTbl[j + 1];
                                    }
                                    i--;
                                }
                            }
                        }
                        else {
                            checkFlag = 1;
                        }
                    }
                    clumpChunk->shadowCheckFlag = checkFlag;
                }
            }
        }
    }






    for (model = modelChunkRoot; model; model = model->next) {
    }
}

inline void ccStream::CompleteSubst()
{
    for (ccMaterialChunk* mc = materialChunkRoot; mc; mc = mc->next) {
        mc->index->subst = new ccMaterial(mc);
    }

    for (ccLightChunk* lc = lightChunkRoot; lc; lc = lc->next) {
        lc->index->subst = ccCreateLight(lc);
    }
}

void ccStream::CompleteDecodeSetup()
{



    CompleteIndexChunkAdrs();















    CompleteChunkAdrs();


    CompleteChunk();


    CompleteSubst();
}

void ccAnmNote::DelAll()
{
    ccAnmNote* now;
    ccAnmNote* nxt;

    for (now = this; now; now = nxt) {
        nxt = now->next;
        delete now;
    }
}

// Flag bit 0: the index owns its scene object
void ccStream::DeleteAnmIndex()
{
    ccAnmIndex* l_anmIndex;
    unsigned int l_indexNum, i;
    l_anmIndex = anmIndex;
    l_indexNum = chunkIndexNum;


    for (i = 0; i < l_indexNum; i++) {
        if (l_anmIndex[i].flag & 1) {
            switch (l_anmIndex[i].ccstag) {
            case 0x900:
                delete (ccClump*)l_anmIndex[i].subst;
                break;
            case 0x800:
                delete (ccModel*)l_anmIndex[i].subst;
                break;
            case 0x1800:
                delete (ccStreamShadow*)l_anmIndex[i].subst;
                break;
            case 0x1700:
                delete (ccLayer*)l_anmIndex[i].subst;
                break;
            case 0x1900:
                delete (ccModifier*)l_anmIndex[i].subst;
                break;
            case 0x500:
                delete (ccCam*)l_anmIndex[i].subst;
                break;
            }
        }
    }
    ccFree(anmIndex);
    anmIndex = 0;
}

void ccStream::DelSceneObject()
{
    ccLightChunk* lightChunk;

    InterpDestroy();
    state &= ~0x40;


    ccFree(frameOffsetTbl);
    frameOffsetTbl = 0;



    for (lightChunk = lightChunkRoot; lightChunk; lightChunk = lightChunk->next) {
        drawEnv->lightGrp.DelGrp((ccLight*)lightChunk->index->subst);
    }










    if (noteRoot) {
        noteRoot->DelAll();
        noteRoot = 0;
    }


    if (drawLayerList) {
        delete drawLayerList;
    }


    if (anmIndex) {
        DeleteAnmIndex();
    }



    if (modifyMat) {
        delete modifyMat;
    }


    if (defaultShadow && (dupFlag & 8)) {

        delete defaultShadow;
    }


    if (defaultLayer && (dupFlag & 4)) {

        delete defaultLayer;
    }


    if (drawEnv && (dupFlag & 1)) {

        delete drawEnv;
    }

    drawLayerList = 0;
    defaultLayer = 0;
    defaultShadow = 0;
    modifyMat = 0;
    dupFlag &= ~0xD;
}

ccStreamDrawLayerList::~ccStreamDrawLayerList()
{
    ccStreamDrawLayer* now;

    ccStreamDrawLayer* nxt;

    for (now = root; now; now = nxt) {
        nxt = now->next;
        delete now;
    }
    root = 0;
}

void ccStreamDrawLayerList::Draw()
{
    ccStreamDrawLayer* now;
    ccStreamDrawObj* onow;
    ccCoord* coord;
    for (now = root; now; now = now->next) {

        ccLayer::active = now->layer;
        if (now->layer->flipFlag > 0 ? 0 : 1) {


            for (onow = now->root; onow; onow = onow->next) {
                coord = onow->coord;
                switch (coord->ccstag) {
                case 0x100:
                    if (onow->shadow) {

                        ccDrawEnv::active->shadowPacket = onow->shadow;
                        ccDrawEnv::active->shadowLength = onow->shadow->length;
                        sceVu0CopyVector(ccDrawEnv::active->shadowVector, onow->shadow->dirc);
                        (ccDrawEnv::active)->SetShadowAlpha(onow->shadow->alpha);
                    }

                    ((ccObj*)coord)->Draw(1.0f);
                    break;
                case 0xE00:
                    ((ccEffObj*)coord)->DrawNoAnm();
                    break;
                }
            }
        }
    }
}

void ccStreamDrawLayerList::SetTransparency(float t)
{
    ccStreamDrawLayer* now;
    ccStreamDrawObj* onow;
    ccCoord* coord;

    for (now = root; now; now = now->next) {

        ccLayer::active = now->layer;



        for (onow = now->root; onow; onow = onow->next) {
            coord = onow->coord;
            switch (coord->ccstag) {
            case 0x100:
                ((ccObj*)coord)->SetTransparency(t);
                break;
            case 0xE00:
                ((ccEffObj*)coord)->SetTransparency(t);
                break;
            }
        }
    }
}

ccShadowChunk::ccShadowChunk()
{
    pri = buffx = buffy = buffw = buffh = zbuffx = zbuffy = 0;






    multi = 1;
    shift = 0;
    length = 1000.0f;
}

// matNum entries, 16 substitutes each
static inline ccAnmModifyMatAll* NewModifyMatAll(unsigned int matNum)
{
    ccAnmModifyMatAll* mma;
    unsigned int i;

    mma = (ccAnmModifyMatAll*)ccMalloc(matNum * (sizeof(ccAnmModifyMat) + 16 * sizeof(ccMaterial*)) + sizeof(ccAnmModifyMatAll));
    mma->modifyMatNum = matNum;
    mma->matNum = 0;
    mma->substTbl = (ccMaterial**)&mma->modifyMatTbl[matNum];
    for (i = 0; i < matNum; i++) {
        mma->modifyMatTbl[i].substTbl = &mma->substTbl[i * 16];
        mma->modifyMatTbl[i].substNum = 0;
    }

    return mma;
}

static inline void AddModifyMatName(ccAnmModifyMatAll* mma, char (*name)[30])
{
    mma->modifyMatTbl[mma->matNum++].name = name;
}

static inline void AddStreamDrawObj(ccStreamDrawLayerList* layerList, ccLayer* objLayer, ccStreamDrawObj* drawObj)
{
    ccStreamDrawLayer* dl;

    for (dl = layerList->root; dl; dl = dl->next) {
        if (dl->layer == objLayer) {
            goto found;
        }
    }

    dl = new ccStreamDrawLayer(objLayer);
    dl->next = layerList->root;
    layerList->root = dl;
found:
    drawObj->next = dl->root;
    dl->root = drawObj;
}

// Builds scene objects, binds animation slots, sorts layer draw lists
void ccStream::InitScene(ccLayer* layer, ccDrawEnv* drawEnv)
{
    int i;
    int j;
    int k;
    int l;
    int l_chunkIndexNum;
    ccChunkIndex* l_chunkIndexTbl;
    ccChunkIndex* index;
    ccAnmIndex* l_anmIndex;
    ccStreamShadow* shadow;
    int matNum;
    ccMaterialChunk* matChunk;
    l_chunkIndexNum = chunkIndexNum;
    l_chunkIndexTbl = chunkIndex;


    l_anmIndex = (ccAnmIndex*)ccMalloc(l_chunkIndexNum * sizeof(ccAnmIndex));
    for (i = 0; i < l_chunkIndexNum; i++) {




        index = ccGetExternalCCSIndex(&l_chunkIndexTbl[i]);

        l_anmIndex[i].subst = index->subst;
        l_anmIndex[i].flag = 0;
        l_anmIndex[i].ccstag = index->ccstag;
        l_anmIndex[i].work = 0;


        index->anmIndex = &l_anmIndex[i];
    }



    if (drawEnv) {
        this->drawEnv = drawEnv;
    }
    else {
        this->drawEnv = new ccDrawEnv;
        dupFlag |= 1;
    }


    shadow = 0;
    if (layerChunkTbl) {

        if (layerChunkTbl->defaultLayerChunk) {
            layer = new ccLayer(layerChunkTbl->defaultLayerChunk->pri, layer->view);
            dupFlag |= 4;
        }


        if (layerChunkTbl->defaultShadowChunk) {
            shadow = new ccStreamShadow(layerChunkTbl->defaultShadowChunk, layer->view);
            dupFlag |= 8;
        }
    }
    defaultLayer = layer;
    defaultShadow = shadow;
    matNum = 0;








    for (matChunk = materialChunkRoot; matChunk; matChunk = matChunk->next, matNum++) {
    }
    if (matNum) {

        modifyMat = NewModifyMatAll(matNum);

        for (i = 0; i < l_chunkIndexNum; i++) {
            if (l_chunkIndexTbl[i].ccstag == 0x200) {
                AddModifyMatName(modifyMat, &l_chunkIndexTbl[i].name);
            }
        }
    }

    ccClumpChunk* chunk;
    ccClump* clump;
    ccObj* obj;
    ccEffObj* eff;
    ccModel* model;
    ccCoord* coord;

    cptr = 0;
    k = 0;

    for (i = 0; i < l_chunkIndexNum; i++) {
        ccChunkIndex* index = &l_chunkIndexTbl[i];

        switch (index->ccstag) {
        case 0x900: {
            chunk = (ccClumpChunk*)index->chunk;
            clump = new ccClump(chunk);
            l_anmIndex[i].subst = clump;
            l_anmIndex[i].flag = 1;

            for (l = 0; l < clump->objNum; l++) {


                coord = clump->objTbl[l];
                switch (coord->ccstag) {
                case 0x100: {
                    obj = (ccObj*)coord;

                    obj->SetTransparency(0.0f);



                    obj->index = chunk->objIndexTbl[l];

                    if (obj->index->anmIndex) {
                        obj->index->anmIndex->subst = obj;
                        obj->index->anmIndex->ccstag = 0x100;
                        obj->index->anmIndex->flag = 6;
                    }
                    model = obj->model;
                    if (model) {

                        if (model->index->anmIndex) {
                            if (model->index->anmIndex->subst && (model->index->anmIndex->flag & 1)) {

                                delete (ccModel*)model->index->anmIndex->subst;
                            }
                            model->index->anmIndex->subst = model;
                            model->index->anmIndex->flag = 0;
                        }

                        if (modifyMat) {

                            for (j = 0; j < model->useMatNum; j++) {

                                AddSubstMaterial(modifyMat, model->useMatTbl[j]);
                            }
                        }
                    }
                    break;
                }
                case 0xE00:
                    eff = (ccEffObj*)coord;


                    eff->SetTransparency(0.0f);



                    eff->index = chunk->objIndexTbl[l];
                    if (eff->index->anmIndex) {
                        eff->index->anmIndex->subst = eff;
                        eff->index->anmIndex->ccstag = 0xE00;
                        eff->index->anmIndex->flag = 6;
                    }
                    break;

                case 0xD00:
                    ccHalt();
                    break;
                }
            }
            break;
        }
        case 0x800:
            if (index->chunk && index->chunk != (ccChunkBasis*)4) {

                l_anmIndex[i].subst = new ccModel((ccModelChunk*)index->chunk, 0, 0);
                l_anmIndex[i].flag = 1;
            }
            break;

        case 0x500:
            if (!cptr) {
                l_anmIndex[i].subst = cptr = new ccCam((ccCamChunk*)index->chunk);
                l_anmIndex[i].flag = 1;
            }
            break;
        case 0x1900:


            l_anmIndex[i].subst = new ccMorpher;
            l_anmIndex[i].flag = 1;
            break;

        case 0x200:

            l_anmIndex[i].subst = &modifyMat->modifyMatTbl[k++];
            break;

        case 0x1800:
            if (!((ccShadowChunk*)index->chunk)->buffw) {

                ccHalt();
            }
            l_anmIndex[i].subst = new ccStreamShadow((ccShadowChunk*)index->chunk, layer->view);
            l_anmIndex[i].flag = 1;
            break;

        case 0x1700:
            l_anmIndex[i].subst = new ccLayer(((ccLayerChunk*)index->chunk)->pri, layer->view);
            l_anmIndex[i].flag = 1;
            break;
        }
    }



    if (drawLayerList) {
        ccHalt();
    }
    ccStreamDrawLayerList* layerList;
    layerList = new ccStreamDrawLayerList;
    for (j = 0; j < l_chunkIndexNum; j++) {
        ccChunkIndex* index = &l_chunkIndexTbl[j];

        switch (index->ccstag) {
        case 0x900: {
            clump = (ccClump*)l_anmIndex[j].subst;

            for (i = 0; i < clump->objNum; i++) {





                coord = clump->objTbl[i];
                ccChunkIndex* layerIndex;
                ccChunkIndex* shadowIndex;
                ccStreamDrawObj* drawObj;
                switch (coord->ccstag) {
                case 0x100: {
                    ccChunkIndex* modifierIndex;
                    if (((ccObj*)coord)->index->ccstag == 0xA00) {
                        ccExtObjChunk* chunk = (ccExtObjChunk*)((ccObj*)coord)->index->chunk;
                        layerIndex = chunk->layerIndex;
                        shadowIndex = chunk->slayerIndex;
                        modifierIndex = chunk->modifierIndex;
                    }
                    else {
                        ccObjChunk* chunk = (ccObjChunk*)((ccObj*)coord)->index->chunk;
                        layerIndex = chunk->layerIndex;
                        shadowIndex = chunk->slayerIndex;
                        modifierIndex = chunk->modifierIndex;
                    }
                    if (modifierIndex) {
                        ((ccObj*)coord)->modifier = (ccModifier*)modifierIndex->anmIndex->subst;
                    }
                    break;
                }
                case 0xE00:
                    if (((ccEffObj*)coord)->index->ccstag == 0xA00) {
                        ccExtObjChunk* chunk = (ccExtObjChunk*)((ccEffObj*)coord)->index->chunk;
                        layerIndex = chunk->layerIndex;
                        shadowIndex = chunk->slayerIndex;
                    }
                    else {
                        ccEffChunk* chunk = (ccEffChunk*)((ccEffObj*)coord)->index->chunk;
                        layerIndex = chunk->layerIndex;
                        shadowIndex = 0;
                    }
                    break;
                case 0xD00:
                    continue;
                }



                ccLayer* objLayer = layerIndex ? (ccLayer*)layerIndex->anmIndex->subst : layer;
                if (layerChunkTbl) {
                    ccStreamShadow* objShadow = shadowIndex ? (ccStreamShadow*)shadowIndex->anmIndex->subst : shadow;
                    drawObj = new ccStreamDrawObj(coord, objShadow);
                }
                else {
                    drawObj = new ccStreamDrawObj(coord, shadow);
                }
                AddStreamDrawObj(layerList, objLayer, drawObj);
            }
            break;
        }
        }
    }

    drawLayerList = layerList;






    if (!cptr) {
        sceVu0FVECTOR pos = { 0.0f, 0.0f, -100.0f, 1.0f };
        sceVu0FVECTOR rot = { 0.0f, 0.0f, 0.0f, 0.0f };
        cptr = new ccCam(0);
        cptr->SetMatrix_PosRotXYZ(pos, rot);
    }

    ccLightChunk* lightChunk;


    for (lightChunk = lightChunkRoot; lightChunk; lightChunk = lightChunk->next) {
        this->drawEnv->lightGrp.AddGrp((ccLight*)lightChunk->index->subst);
    }

    int l_indexNum;

    l_indexNum = chunkIndexNum;
    for (i = 0; i < l_indexNum; i++) {
        ccEffObj* eff;
        if (l_anmIndex[i].ccstag == 0xE00 && (eff = (ccEffObj*)l_anmIndex[i].subst)) {


            eff->EndAnm();
        }
    }


    if (noteRoot) {
        noteRoot->DelAll();
        noteRoot = 0;
    }


    for (i = 0; i < l_chunkIndexNum; i++) {




        index = ccGetExternalCCSIndex(&l_chunkIndexTbl[i]);
        index->anmIndex = 0;
    }


    if (readBuff->buffType == 2 || readBuff->buffType == 1) {
#ifdef PC_PORT
        frameOffsetTbl = (upointer*)ccMalloc(frameMax * sizeof(upointer));
#else
        frameOffsetTbl = (unsigned int*)ccMalloc(frameMax * sizeof(unsigned int));
#endif
        for (i = 0; i < frameMax; i++) {
            frameOffsetTbl[i] = 0;
        }
        frameOffsetTbl[0] = (upointer)frameDataStart;
    }


    ctrl &= ~0x10;
    state |= 0x48;
    anmIndex = l_anmIndex;
    InterpInit();
}

void ccStream::NoteProcess()
{
    if (funcNoteProcess) {
        for (ccAnmNote* note = noteRoot; note; note = note->next) {
            funcNoteProcess(note);
        }
    }
}

static void ccStream_PlaySceneThread(ccTscb* tscb)
{
    ccStream* ccsc;
    void* func;
    unsigned int flag;
    ccsc = (ccStream*)tscb->param[1];
    func = (void*)tscb->param[2];
    flag = tscb->param[3];


    tscb->name = ccsc->ccsName;

    ccsc->PlaySceneMain(tscb, func, flag);


    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

ccTscb* ccStream::PlayScene(unsigned int pri, void* func, unsigned int flag)
{
    sceneTscb = ccStartThread(ccStream_PlaySceneThread, pri, 0x800);
    sceneTscb->param[0] = 0;
    sceneTscb->param[1] = (spointer)this;
    sceneTscb->param[2] = (spointer)func;
    sceneTscb->param[3] = flag;
    return sceneTscb;
}

// Unused; retail's link dropped them
static int xx;
int drawScene;
inline void ccStreamDrawLayerList::OffFlip()
{
    ccLayer* l;
    ccStreamDrawLayer* dl;

    for (dl = root; dl; dl = dl->next) {
        l = dl->layer;
        if (++l->flipFlag > 126) {
            l->flipFlag = 126;
        }
    }
}

inline void ccStreamDrawLayerList::OnFlip()
{
    ccLayer* l;
    ccStreamDrawLayer* dl;

    for (dl = root; dl; dl = dl->next) {
        l = dl->layer;
        if (--l->flipFlag < 0) {
            l->flipFlag = 0;
        }
    }
}

inline void ccStream::DrawScene()
{
    ccLayer* layer;
    ccDrawEnv* env;

    env = ccDrawEnv::active;
    layer = ccLayer::active;
    ccDrawEnv::active = drawEnv;
    ccLayer::active = defaultLayer;
    if (!(PC_DynamicTimestepActive() && InterpApply(interpAlpha))) {
        cptr->SetMatrix_PosRotXYZDebug(camPos, camRot, debugCam.mat);
    }
    defaultLayer->view->SetView(*cptr, 0);
    sceVu0CopyVector(drawEnv->lightColor[3], ambient);
    if (drawLayerList) {
        drawLayerList->Draw();
    }

    ccLayer::active = layer;
    ccDrawEnv::active = env;
}

// flag bits: 0 loop, 1 print status, 2 hold last frame
void ccStream::PlaySceneMain(ccTscb* tscb, void* func, unsigned int flag)
{
    static const double kStreamHz = 30000.0 / 1001.0;
    int first_decode = 1;
    int skip_first_dt = 0;
    int decoded = 0;
    int pcm_synced = 0;
    double smooth_frame = 0.0;
    int decoded_after_first = 0;
    double drain_wait_sec = 0.0;
    double stream_phase = 0.0;
    if (state & 0x80) {
        ccPcmSound::active->StartPlay();
    }

    do {
    top:
        if (!(state & 0x10)) {
            int ticks = 1;
            if (first_decode) {
                first_decode = 0;
                skip_first_dt = 1;
            }
            else if (PC_DynamicTimestepActive()) {
                if ((ctrl & 1) && !(ctrl & 4)) {
                    ticks = 0;
                }
                else if ((state & 0x80) && PC_PcmClockActive() && frameSpd == 256) {
                    // Lock audio cutscenes to the host PCM queue without blocking EE: drain the prebuffer to classic's ~0.15 s
                    // (7000 frames), then advance with dt and pull onto the live queue depth.
                    double dt_sec = (double)PC_Dt60() * (1001.0 / 60000.0);
                    unsigned int queued = PC_PcmQueuedFrames();
                    if (!pcm_synced) {
                        ticks = 0;
                        stream_phase = 0.0;
                        if (queued > 7000u && drain_wait_sec < 0.5) {
                            drain_wait_sec += dt_sec > 0.05 ? 0.05 : dt_sec;
                        }
                        else {
                            pcm_synced = 1;
                        }
                    }
                    else {
                        smooth_frame += dt_sec * kStreamHz;
                        if (queued > 0u) {
                            double queue_target = (double)decoded_after_first + (7000.0 - (double)queued) * (kStreamHz / 48000.0);
                            double err = queue_target - smooth_frame;
                            if (err > 2.0 || err < -2.0) {
                                smooth_frame = queue_target;
                            }
                            else {
                                double k = dt_sec * 4.0;
                                if (k > 1.0) {
                                    k = 1.0;
                                }
                                smooth_frame += err * k;
                            }
                        }
                        if (smooth_frame < (double)decoded_after_first) {
                            smooth_frame = (double)decoded_after_first;
                        }
                        ticks = (int)floor(smooth_frame) - decoded_after_first;
                        if (ticks > 4) {
                            ticks = 4;
                        }
                        decoded_after_first += ticks;
                        stream_phase = smooth_frame - (double)decoded_after_first;
                        if (stream_phase > 1.0) {
                            stream_phase = 1.0;
                        }
                    }
                }
                else if (skip_first_dt) {
                    // Absorb the single frame dt spike from DecodeSetup() before advancing frame 2.
                    skip_first_dt = 0;
                    ticks = 0;
                    stream_phase = 0.0;
                }
                else {
                    // Streams with embedded PCM audio (state & 0x80) run at NTSC 29.97 Hz.
                    double step = (state & 0x80) ? ((double)PC_Dt60() * 0.5) : (double)PC_DtScale();
                    stream_phase += step;
                    ticks = (int)floor(stream_phase);
                    if (ticks > 4) {
                        ticks = 4;
                        stream_phase = 0.0;
                    }
                    else {
                        stream_phase -= (double)ticks;
                    }
                }
            }
            if (ticks > 0) {
                // Hide layers while the frame decodes
                drawLayerList->OffFlip();
                for (int t = 0; t < ticks && !(state & 0x10); t++) {
                    DecodeFrameSection();
                    decoded = 1;
                    if (t + 1 < ticks && !(state & 0x10)) {
                        // Process subtitle/BGM/FX notes before the next DecodeFrameSection clears noteRoot.
                        NoteProcess();
                    }
                }
                drawLayerList->OnFlip();
            }
        }

        tscb->Breath(1);
        if (ctrl & 0x10) {
            ctrl &= ~0x10;
            goto end;
        }

        if (func) {
            ((void (*)(ccStream*))func)(this);
        }

        if (!PC_DynamicTimestepActive() || decoded) {
            NoteProcess();
            decoded = 0;
        }
        interpAlpha = (!(state & 0x10) && !(ctrl & 1) && frameSpd == 256) ? (float)stream_phase : 1.0f;
        DrawScene();
        if (flag & 2) {
            PrtDebugStatus(0, 26);
        }

        if (!(state & 0x10)) {
            goto top;
        }

        if (flag & 1) {
            ResetScene();
            first_decode = 1;
            pcm_synced = 0;
            smooth_frame = 0.0;
            decoded_after_first = 0;
            drain_wait_sec = 0.0;
            stream_phase = 0.0;
            goto top;
        }

        if (!(flag & 4)) {
            break;
        }
    } while (flag & 4);
    tscb->Breath(2);
end:
    DelSceneObject();
    state |= 0x20;
}

void ccStream::EndScene()
{

    if (state & 0x80) {
        ccPcmSound::active->EndPlay();
    }

    if (sceneTscb) {
        ctrl |= 0x10;
        sceneTscb = 0;
    }
    state &= ~8;
}

void ccStream::ResetScene()
{
    ccAnmIndex* l_anmIndex;
    int l_indexNum;
    int i;
    if (frameOffsetTbl) {
        readBuff = reader;
        frameCnt = 0;
        frameNow = 0;

        error = 0;
        ctrl = 0x20;
        section = 2;
        state &= ~0x34;
        InterpReset();


        l_anmIndex = anmIndex;
        l_indexNum = chunkIndexNum;

        for (i = 0; i < l_indexNum; i++) {
            if (l_anmIndex[i].ccstag == 0xE00 && l_anmIndex[i].subst) {


                ((ccEffObj*)l_anmIndex[i].subst)->EndAnm();
            }
        }
    }
}

static void ccStream_DebugPlaySceneThread(ccTscb* tscb)
{
    ccStream* ccsc;

    ccsc = (ccStream*)tscb->param[1];
    tscb->name = ccsc->ccsName;
    ccsc->PlaySceneMain(tscb, 0, 2);
    ccDeleteThread(tscb);
    for (;;) {
        tscb->Breath(1);
    }
}

// FAKEMATCH
static ccTscb* DroppedDebugPlayScene(ccStream* ccsc, unsigned int pri)
{
    ccsc->sceneTscb = ccStartThread(ccStream_DebugPlaySceneThread, pri, 0x800);
    ccsc->sceneTscb->param[1] = (spointer)ccsc;
    return ccsc->sceneTscb;
}

void ccStream::PrtDebugStatus(int lx, int ly)
{
    // Status, frame and stream name share one advancing font cursor.
    font->SetColor(7);
    font->SetLocate(lx, ly);
    if (state & 0x20) {
        font->MakePacketStr("  END(", 0);
    }
    else if (ctrl & 1) {
        font->MakePacketStr("PAUSE(", 0);
    }
    else {
        font->MakePacketStr(" PLAY(", 0);
    }
    font->MakeNum(0, 4, frameNow);
    font->MakePacketStr(")", 0);
    font->MakePacketStr(ccsName, 0);
}

// FAKEMATCH
static void DroppedTypes(ccUngzip* uz, ccSubstSearchResult* result)
{
    struct S {
        sceVu0FVECTOR v0;
        sceVu0FVECTOR v1;
        sceVu0FMATRIX m0;
        sceVu0FMATRIX m1;
    };
    S s;
    char buf[256];

    uz->crc = 0;
    result->num = 0;
    sceVu0MulMatrix(s.m0, s.m1, s.m0);
    sceVu0ApplyMatrix(s.v0, s.m0, s.v1);
    font->MakePacketStr(buf, 0);
}
