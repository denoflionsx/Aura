#ifndef SDMNG_H
#define SDMNG_H

#include "source/constants.h"

#include <span>

class ccItemList;

class ccEquipment;
class ccSpcParam;

class ccTscb;

class ccSaveDataInfo {
public:
    /* 0x00 */ char status;
    /* 0x01 */ char level;
    /* 0x02 */ char clearFlag;
    /* 0x03 */ char parodyFlag;
    /* 0x04 */ char name[18];
    /* 0x16 */ unsigned short sum;
    /* 0x18 */ int playtime;
}; /* size 0x1c */

class ccSaveSys {
public:
    /* 0x000 */ ccSaveDataInfo info[12];
    /* 0x150 */ ccSaveDataInfo infoPrev[12];
    /* 0x2A0 */ int port;
    /* 0x2A4 */ int fileNum;
    /* 0x2A8 */ int result;
    /* 0x2AC */ int proccess;
    /* 0x2B0 */ int operate;
    /* 0x2B4 */ ccTscb* tscb;
    /* 0x2B8 */ int ImportVolume = 0;

    int GetPort()
    {
        return port;
    }

    int GetFileNum()
    {
        return fileNum;
    }

    int GetResult()
    {
        return result;
    }

    int GetProccess()
    {
        return proccess;
    }

    int ReadSlot(int vol = imoq::kUnifiedSaveVolume, bool require_clear = false);
    int WriteSlot();
    bool ReadInfo(int vol = imoq::kUnifiedSaveVolume);

    ccSaveDataInfo* GetInfo(int n)
    {
        return &info[n];
    }

    ccSaveDataInfo* GetInfoPrev(int n)
    {
        return &infoPrev[n];
    }

    void InitInfo();
    int CheckRightInfo(ccSaveDataInfo* inf);
    void BootCheckProccess();
    int CheckClearData();
    void MainProccess();
    ccSaveSys();
    void StartReq(int op);
    void EndReq();
    void SlotSelectReq();
    void LoadInfoReq(int pn);
    void LoadInfoPrevReq(int pn, int volume);
    void LoadSelectReq();
    void LoadDataReq(int fn);
    void LoadDataPrevReq(int fn);
    void SaveSelectReq();
    void SaveDataReq(int fn);
    void BootCheckReq();
    void NextProccess(int sel);
    const char* GetMessage(int pn);
}; /* size 0x2bc */

extern ccSaveSys* saveSys;

void ccChangeEquipment(ccEquipment* eq, std::span<short> sl, int type, int e, ccSpcParam* d);
const char* ccGetItemComment(int category, int id);
int ccGetItemTradeRate(short* tbl, int category, int id);
int ccGetItemEditCode(int code);

extern short f_limitTbl[];

void ccAddSkill(std::span<short>, int);
int ccCheckSkillCount(ccEquipment*, int, ccSpcParam*);
void ccDelSkill(std::span<short>, int);
int ccGetEquipmentNum(ccEquipment*, int);

const char* ccGetItemName(int category, int id);
const char* ccGetItemName(ccItemList* il);
int ccGetItemIcon(int category, int id);
int ccGetItemIcon(ccItemList* il);
int ccGetItemPrice(int category, int id);
int ccGetItemPrice(ccItemList* il);

#endif
