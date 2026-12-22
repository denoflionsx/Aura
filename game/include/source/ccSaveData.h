#ifndef CCSAVEDATA_H
#define CCSAVEDATA_H

#include "source/savext.h"
#include "types.h"
#include "libvu0.h"
#include "source/common.h"

#include "source/constants.h"
#include "source/inventory.h"

#include <span>

// One character's skill slots (imoq::kSpcSkillMax entries).
using ccSkillList = std::span<short>;

class ccTradeList {
public:
    /* 0x00 */ ccItemList lst { -1, -1, 0 };
    /* 0x04 */ int sw = 0;
}; /* size 0x8 */

class GROWTH_PARAM {
public:
    /* 0x00 */ signed short level;
    /* 0x02 */ signed short size;
    /* 0x04 */ signed short smell;
    /* 0x06 */ signed short crooked;
    /* 0x08 */ signed short cruel;
    /* 0x0A */ signed short iq;
    /* 0x0C */ signed short pure;
    /* 0x0E */ signed short type[3];
    /* 0x14 */ int foodNum;
}; /* size 0x18 */

// A best time of a Grunty race course
class ccGusoRaceRank {
public:
    /* 0x0 */ signed short time; // Frames at 30 Hz. Zero selects the course default.
    /* 0x2 */ signed short npcNum;
}; /* size 0x4 */

class ccSaveData;
extern ccSaveData* saveData;
void PC_StoryInput(int kind, int a, int b, int value); // port/game/net_story.cpp

class ccSaveData {
public:
    /* 0x00 */ char plName[24];
    /* 0x18 */ char plRealName[24];
    /* 0x30 */ ccItemList itemList[18][40];
    /* 0xB70 */ ccItemList plItemList[99];
    /* 0xCFC */ char impItemList[320];
    /* 0xE3C */ ccItemList spcTradeList[17][16];
    /* 0x127C */ ccItemList npcTradeList[48][16];
    /* 0x1E7C */ char tpcTradeListSW[24][3];
    /* 0x1EC4 */ signed short skillList[18][imoq::kSpcSkillMax];
    /* 0x2194 */ GROWTH_PARAM growth[5];
    /* 0x220C */ char talkNum[18];
    /* 0x2220 */ int partyMemberFlag;
    /* 0x2224 */ int partyMemberCall;
    /* 0x2228 */ int partyMemberCallStore;
    /* 0x222C */ int partyMemberExp;
    /* 0x2230 */ int partyMemberSave;
    /* 0x2234 */ signed short townMoveFlag;
    /* 0x2236 */ char dtWallpaper;
    /* 0x2237 */ char dtBgm;
    /* 0x2238 */ int dtWallpaperList[3];
    /* 0x2244 */ int dtBgmList[3];
    /* 0x2250 */ int dtStrList[5];
    /* 0x2264 */ char mailList[512];
    /* 0x2464 */ signed short mailOrderList[512];
    /* 0x2864 */ char webnewsList[128];
    /* 0x28E4 */ char bbsList[128][48];
    /* 0x40E4 */ int eventEntry[160][6];
    /* 0x4FE4 */ int gateList[5][5];
    /* 0x5048 */ int gateListMark[5][5];
    /* 0x50AC */ int gateRecord[5][20];
    /* 0x523C */ int wordList[imoq::kKeywordCount / 32];
    /* 0x5278 */ signed short gateOrderList[5][64];
    /* 0x54F8 */ slong eventFlag[512];
    /* 0x64F8 */ char eventStatus[80];
    /* 0x6548 */ char areaBan[32][4];
    /* 0x65C8 */ int protectArea[5];
    /* 0x65DC */ int fountainRecord[100];
    /* 0x676C */ signed short fountainNum;
    /* 0x676E */ signed short erosion;
    /* 0x6770 */ char newGameFlag;
    /* 0x6771 */ char plcol;
    /* 0x6772 */ char crisis;
    /* 0x6773 */ char tactics;
    /* 0x6774 */ char timeIdolRank;
    /* 0x6775 */ char timeIdolRankStr[5][2][20];
    /* 0x683D */ char hyProccess[8][4];
    /* 0x685D */ unsigned char hyItem;
    /* 0x685E */ signed short drainCount;
    /* 0x6860 */ signed short drainEvolution;
    /* 0x6862 */ signed short areaCount;
    /* 0x6864 */ signed short circleCount;
    /* 0x6866 */ signed short circleCompleteFieldCount;
    /* 0x6868 */ signed short circleCompleteDungeonCount;
    /* 0x686A */ char pcTradeCount[77];
    /* 0x68B7 */ char enemyKillCount[313];
    /* 0x69F0 */ signed short enemyKillArea[313][4];
    /* 0x73B8 */ int partyTime[17];
    /* 0x73FC */ int spcPresent[17];
    /* 0x7440 */ signed short itemBoxCount;
    /* 0x7442 */ signed short itemObjCount;
    /* 0x7444 */ signed short symbolCount;
    /* 0x7446 */ signed short pucciFoodCount[20];
    /* 0x746E */ signed short itemIdolCount;
    /* 0x7470 */ signed short fountainCount[2];
    /* 0x7474 */ signed short inuCount[9];
    /* 0x7488 */ ccSpcParam spcParam[18];
    /* 0x8400 */ int playTime;
    /* 0x8404 */ signed short assignPADaction;
    /* 0x8406 */ signed short assignPADpersonal;
    /* 0x8408 */ signed short assignPADchat;
    /* 0x840A */ signed short assignPADoption;
    /* 0x840C */ signed short assignPADmap;
    /* 0x840E */ signed short assignPADok;
    /* 0x8410 */ signed short assignPADcancel;
    /* 0x8412 */ signed short assignPADcamIn;
    /* 0x8414 */ signed short assignPADcamOut;
    /* 0x8416 */ signed short assignPADcamReset;
    /* 0x8418 */ signed short assignPADcamMode;
    /* 0x841A */ signed short screenX;
    /* 0x841C */ signed short screenY;
    /* 0x841E */ signed short mainVol;
    /* 0x8420 */ signed short seVol;
    /* 0x8422 */ signed short bgmVol;
    /* 0x8424 */ signed short output;
    /* 0x8426 */ char lastTown;
    /* 0x8427 */ char drainDemo;
    /* 0x8428 */ char vibration;
    /* 0x8429 */ char camType;
    /* 0x842A */ char clearFlag;
    /* 0x842B */ char parodyFlag;
    /* 0x842C */ char voice;
    /* 0x842D */ char mapMode[3];
    /* 0x8430 */ char strWinMode;
    /* 0x8431 */ char cameraMode;
    /* 0x8432 */ ccGusoRaceRank raceRank[4][3];
    /* 0x8462 */ char raceRankFlag[4][3]; // Prize claims per course and place, up to three.
    /* 0x846E */ char reserved[190];

    void SetDefaultWord();
    void InitTradeItem();
    void RepairTradeItemVolume();
    int GetEquipmentNum(int id, int type);
    void ChangeEquipment(int id, int type, int e);
    void AddSkill(int pid, int n);
    void AddItem(int pid, int ca, int iid, int n);
    int GetItemSlot(int pid);
    int GetPlItemSlot();
    void DelItem(int pid, int ca, int iid, int n);
    void AddPlItem(int ca, int iid, int n);
    void DelPlItem(int ca, int iid, int n);
    int GetPlItemNum(int ca, int iid);
    void AddFriendship(int sid, int num);
    void DelSpcTradeList(int pid, int n);
    void DelNpcTradeList(int pid, int n);
    int CheckEventEntry(int num);
    void ClearEventEntry(int num);
    void SetGateList(int t, int n);
    void SetGateRecord(int t, int n);
    int CheckFountain(int w);
    int CheckAreaBan(int field, int dungeon, int floor, int block);
    void SetAreaBan(int field, int dungeon, int floor, int block);
    void ClearAreaBan(int field, int dungeon, int floor, int block);
    static constexpr int kMaxTradeCount = 99;
    char* TradeCountSlot(int charType, int id);
    int CheckTradeCount(int charType, int id);
    void AddTradeCount(int charType, int id);
    void AddLvErosion(int n, float f);
    void SetTimeIdolRank(int r, char* n, char* t);
    int CheckTimeIdolRankIn(int t);
    void NewMail(int num);
    void ReadNewMail(int num);
    ccSaveData();
    ~ccSaveData();
    void Init(int f);
    void InitSpcParam();
    void SetSpcBaseMsg();
    void SetSpcItemTown();
    void SetTradeItemTown();
    void NewGame(int f);
    bool LoadGame(bool next_volume = false); // next_volume: a cleared save goes on to the next volume
    void ConvGame();

    void CheckWriteBbs(int& th, int& msg);
    void SetSoundEnv();
    int GetItemNum(int pid, int ca, int iid);
    int CheckMail(int num);
    // Mail, news and desktop unlock IDs past the retail tables are kept in saveData's extension
    int GetMailStatus(int number) const
    {
        if (number >= 0 && number < static_cast<int>(sizeof(mailList))) {
            return mailList[number];
        }
        return this == saveData ? ccSaveTableValue(SaveTable::Mail, number - sizeof(mailList)) : 0;
    }

    void SetMailStatus(int number, int status)
    {
        if (this == saveData && GetMailStatus(number) != status) {
            PC_StoryInput(1, number, 0, status); // (port/game/net_story.cpp: the player's, to a server running the story)
        }
        if (number >= 0 && number < static_cast<int>(sizeof(mailList))) {
            mailList[number] = status;
        }
        else if (number >= 0 && this == saveData) {
            ccSetSaveTableValue(SaveTable::Mail, number - sizeof(mailList), status);
        }
    }

    // The no-th received mail, -1 past the last. Entries past the retail order list are kept in
    // saveData's extension.
    int GetMailOrder(int no) const
    {
        if (no >= 0 && no < static_cast<int>(std::size(mailOrderList))) {
            return mailOrderList[no];
        }
        return this == saveData && no >= 0 ? ccSaveTableValue(SaveTable::MailOrder, no - std::size(mailOrderList)) - 1 : -1;
    }
    bool HasUnreadMail() const;

    // Enemy IDs past the retail tables are recorded in saveData's extension (savext.h)
    void AddEnemyKill(int id)
    {
        ccAddEnemyKill(id);
    }

    void SetEnemyKillArea(int id, int server, int a, int b, int c)
    {
        short* area = ccEnemyKillArea(id);
        area[0] = server;
        area[1] = a;
        area[2] = b;
        area[3] = c;
    }

    void SetFountain(int w);

    int IsPartyMember(int n)
    {
        return partyMemberFlag & (1 << n);
    }

    // Out of line; ids from 18 index a second table
    ccItemList* GetItemList(int n);

    // Out of line; ids from 18 index a second table
    ccSkillList GetSkillList(int n);

    // Out of line; ids from 18 index a second table
    ccSpcParam* GetSpcParam(int n);

    int GetDrainEvolution()
    {
        return drainEvolution;
    }

    int GetDtWallpaper()
    {
        return dtWallpaper;
    }

    GROWTH_PARAM* GetGrowth(int n)
    {
        return &growth[n];
    }

    int GetTimeIdolRank()
    {
        return timeIdolRank;
    }

    int GetDrainCount()
    {
        return drainCount;
    }

    int GetAreaCount()
    {
        return areaCount;
    }

    int GetErosion()
    {
        return erosion;
    }

    // Key item quantities: for saveData this covers every key item, including those past the
    // retail table (ccKeyItems)
    std::span<char> KeyItems()
    {
        if (this == saveData) {
            return ccKeyItems();
        }
        return impItemList;
    }

    char* GetImpItemList()
    {
        return KeyItems().data();
    }

    // Out of line; ids from 18 index a second table
    ccItemList* GetSpcTradeList(int n);

    int GetCircleCount()
    {
        return circleCount;
    }

    int GetItemBoxCount()
    {
        return itemBoxCount;
    }

    int GetFountainCount(int n)
    {
        return fountainCount[n];
    }

    int GetCrisis()
    {
        return crisis;
    }

    // Shared storage: for saveData this includes the extension slots (ccSharedStorage)
    std::span<ccItemList> GetPlItemList();

    char GetMapMode(int n)
    {
        return mapMode[n];
    }

    // Out of line; ids from 18 index a second table
    int GetTalkNum(int id);

    // Out of line; ids from 18 index a second table
    int GetPartyTime(int id);

    // Evmng's party-time update moved here; ids from 18 index a second table
    void UpdatePartyTime(int id);

    int GetTactics()
    {
        return tactics;
    }

    int GetWebnewsList(int id)
    {
        if (id >= 0 && id < static_cast<int>(sizeof(webnewsList))) {
            return webnewsList[id];
        }
        return this == saveData ? ccSaveTableValue(SaveTable::WebNews, id - sizeof(webnewsList)) : 0;
    }

    void SetWebnewsState(int id, int state)
    {
        if (this == saveData && GetWebnewsList(id) != state) {
            PC_StoryInput(2, id, 0, state);
        }
        if (id >= 0 && id < static_cast<int>(sizeof(webnewsList))) {
            webnewsList[id] = state;
        }
        else if (id >= 0 && this == saveData) {
            ccSetSaveTableValue(SaveTable::WebNews, id - sizeof(webnewsList), state);
        }
    }

    // Out of line, by character id; GetNpcTradeIndex picks the row, rows from 48 in a second table
    ccItemList* GetNpcTradeList(int id);

    int GetNpcTradeIndex(int id);

    // Presents by character id; ids from 18 index a second table
    int GetSpcPresent(int id);

    int GetInuCount(int n)
    {
        return inuCount[n];
    }

    short* GetEnemyKillArea(int n)
    {
        return ccEnemyKillArea(n);
    }

    int GetPucciFoodCount(int n)
    {
        return pucciFoodCount[n];
    }

    // Party members 18 to 20 and six new NPCs live in ccSaveDataEx
    void SetTradeCount(int charType, int id, int n);
    int SetGusoRaceRecord(int course, short time, short no);
    void SetTalkNum(int id, int n);
    void SetPartyTime(int id, int t);
    void SetSpcPresent(int id, int n);
    void AddSpcPresent(int id, int n);
}; /* size 0x8530 */

extern ccSaveData* saveData;
// A save file keeps the PS2's layout (0x8530 bytes, 32-bit pointers), so the port's saves and the
// PS2's (PCSX2's cards, real cards) are the same files: the game's ccSaveData is wider here (its
// characters' name pointers are native), so it goes through these on the way to and from the card.
// The checksum in the save's system entry is the PS2's, over the file's bytes.
#define PC_SAVE_FILE_SIZE 0x8530
void PC_SaveDataPack(const ccSaveData* sd, unsigned char* file);
void PC_SaveDataUnpack(ccSaveData* sd, const unsigned char* file);
// ccSaveDataEx after it in a slot's file (Mutation onwards)
#define PC_SAVE_EX_FILE_SIZE 0x854
#define PC_SAVE_SLOT_FILE_SIZE (PC_SAVE_FILE_SIZE + PC_SAVE_EX_FILE_SIZE)
class ccSaveDataEx;
void PC_SaveDataExPack(const ccSaveDataEx* sd, unsigned char* file);
void PC_SaveDataExUnpack(ccSaveDataEx* sd, const unsigned char* file);
unsigned short PC_SaveDataSum(const unsigned char* file);

// Keyword IDs past the retail wordList bits are kept in the save extension of saveData
inline void SetWordFlag(ccSaveData* data, int id)
{
    if (id >= 0 && id < imoq::kKeywordCount) {
        data->wordList[id / 32] |= 1U << (id % 32);
    }
    else if (data == saveData) {
        ccLearnKeyword(id);
    }
}

// What ccSaveData holds for party members 0 to 17, for members 18 to 20
class ccSaveDataEx {
public:
    /* 0x000 */ ccItemList itemList[3][40];
    /* 0x1E0 */ ccItemList spcTradeList[3][16];
    /* 0x2A0 */ ccItemList npcTradeList[6][16];
    /* 0x420 */ signed short skillList[3][imoq::kSpcSkillMax];
    /* 0x498 */ char talkNum[3];
    /* 0x49C */ int partyTime[3];
    /* 0x4A8 */ int spcPresent[3];
    /* 0x4B4 */ ccSpcParam spcParam[3];
    // Members 18 to 20, then the six new NPCs
    /* 0x748 */ char pcTradeCount[9];
    /* 0x754 */ int flag[16][4];

    ccItemList* GetItemList(int n)
    {
        return itemList[n];
    }

    ccItemList* GetSpcTradeList(int n)
    {
        return spcTradeList[n];
    }

    ccItemList* GetNpcTradeList(int n)
    {
        return npcTradeList[n];
    }

    ccSkillList GetSkillList(int n)
    {
        return skillList[n];
    }

    ccSpcParam* GetSpcParam(int n)
    {
        return &spcParam[n];
    }

    void UpdatePartyTime(int n);

    void AddTradeCount(int n)
    {
        pcTradeCount[n]++;
        if (pcTradeCount[n] > 99) {
            pcTradeCount[n] = 99;
        }
    }

    void AddSpcPresent(int n, int add)
    {
        spcPresent[n] += add;
        if (spcPresent[n] > 9999999) {
            spcPresent[n] = 9999999;
        }
    }

    ccSaveDataEx();
    int GetFlagIndex(int id);
    void ClearFlag();
    void SetFlag(int id, int n);
    int CheckFlag(int id, int n);
}; /* size 0x854 */

// A slot stores both blocks consecutively, with no trailing struct alignment.
enum {
    SAVE_SLOT_BYTES = sizeof(ccSaveData) + sizeof(ccSaveDataEx)
};

extern ccSaveDataEx* saveDataEx;

extern ccItemList tpcTradeList[][3][4];

extern ccTradeList npcDefTradeList[][16];
extern signed short npcTradeRateTbl[][14];
extern ccTradeList spcDefTradeList[][16];
ccTradeList (*PC_InfectionPartyTrades())[16]; // port/game/infection_ap.cpp: Archipelago-Infection's, or null
extern signed short spcTradeRateTbl[][14];
extern signed short spcTradeRateTbl2[][14];
extern ccItemList spcTradeLimitList[][16];

inline ccSaveData* SaveOf()
{
    return saveData;
}

// "#0" and "#1" in messages expand to these
inline char* PlName()
{
    return saveData->plName;
}

inline char* PlRealName()
{
    return saveData->plRealName;
}

// Status IDs past the retail table live in saveData's extension (savext.h)
inline char EventStatus(ccSaveData* s, int id)
{
    return s == saveData ? ccEventStatus(id) : (id >= 0 && id < static_cast<int>(sizeof(s->eventStatus)) ? s->eventStatus[id] : 0);
}

// Unlock bit `id` of a desktop table: retail bits first, then saveData's extension
template <std::size_t N> inline bool DesktopUnlocked(ccSaveData* sd, const int (&bits)[N], SaveTable table, int id)
{
    constexpr int kRetailBits = static_cast<int>(N * 32);
    if (id < 0) {
        return false;
    }
    if (id < kRetailBits) {
        return bits[id / 32] & (1 << (id % 32));
    }
    return sd == saveData && ccSaveTableValue(table, id - kRetailBits);
}

template <std::size_t N> inline void SetDesktopUnlocked(ccSaveData* sd, int (&bits)[N], SaveTable table, int id)
{
    constexpr int kRetailBits = static_cast<int>(N * 32);
    if (id >= 0 && id < kRetailBits) {
        bits[id / 32] |= 1 << (id % 32);
    }
    else if (id >= 0 && sd == saveData) {
        ccSetSaveTableValue(table, id - kRetailBits, 1);
    }
}

inline int WallOn(ccSaveData* sd, int no)
{
    return DesktopUnlocked(sd, sd->dtWallpaperList, SaveTable::Wallpaper, no);
}

inline int BgmOn(ccSaveData* sd, int no)
{
    return DesktopUnlocked(sd, sd->dtBgmList, SaveTable::Bgm, no);
}

inline int MovieOn(ccSaveData* sd, int no)
{
    return DesktopUnlocked(sd, sd->dtStrList, SaveTable::Movie, no);
}

// BBS post read state: the retail table holds 128 threads of 48 posts; saveData keeps other
// posts in its extension
inline bool RetailBbsPost(int th, int msg)
{
    return th >= 0 && msg >= 0 && th < static_cast<int>(std::size(saveData->bbsList)) && msg < static_cast<int>(std::size(saveData->bbsList[0]));
}

inline int ccBbsState(ccSaveData* sd, int th, int msg)
{
    if (RetailBbsPost(th, msg)) {
        return sd->bbsList[th][msg];
    }
    return sd == saveData && th >= 0 && msg >= 0 ? ccSaveTableValue(SaveTable::Bbs, th, msg) : 0;
}

inline void ccSetBbsState(ccSaveData* sd, int th, int msg, int value)
{
    if (sd == saveData && ccBbsState(sd, th, msg) != value) {
        PC_StoryInput(0, th, msg, value);
    }
    if (RetailBbsPost(th, msg)) {
        sd->bbsList[th][msg] = value;
    }
    else if (sd == saveData && th >= 0 && msg >= 0) {
        ccSetSaveTableValue(SaveTable::Bbs, th, value, msg);
    }
}

inline int BbsFlag(int th, int msg)
{
    return ccBbsState(SaveOf(), th, msg);
}

inline int CheckPartyMemberExp(ccSaveData* data, int member)
{
    return data->partyMemberExp & (1 << member);
}

inline int GetCamType(ccSaveData* sd)
{
    return sd->camType;
}

inline void SetCamType(ccSaveData* sd, int t)
{
    sd->camType = t;
}

inline void BreakProtect(ccSaveData* s, int code)
{
    s->protectArea[code / 32] |= 1 << (code % 32);
}

inline ccSkillList SkillListOf(ccSaveData* s, int id)
{
    return s->GetSkillList(id);
}

#endif
