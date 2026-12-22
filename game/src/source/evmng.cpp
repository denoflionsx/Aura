#include <cstdint>
#include "source/itemtbl.h"
#include "source/constants.h"
#include "pc_language.h"
#include "pc_loc.h"
#include "source/savext.h"
#include "source/testhook.h"
#include "source/evmng.h"
#include "cchalt.h"
#include "source/common.h"
#include "source/desktop_flags.h"
#include "source/dog.h"
#include "source/enesub.h"
#include "source/gmgate.h"
#include "source/menuwin.h"
#include "source/pgbreed.h"
#include "source/pgrace.h"
#include "source/stfroll.h"
#include "source/mpeg.h"
#include "source/strdemo.h"
#include "source/strmsg.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "source/event.h"
#include "source/entctrl.h"
#include "source/spcchar.h"
#include "source/party.h"
#include "source/menu.h"
#include "source/player.h"
#include "source/calc.h"
#include "source/mother.h"
#include "source/ccSaveData.h"
#include <vector>
#include "source/world_man.h"
#include "source/camera.h"
#include "system/thread.h"
#include "system/system.h"
#include "system/syslayer.h"
#include "system/sprite.h"
#include "system/font.h"
#include "system/libccs.h"
#include "source/message.h"
#include "source/dtmenu.h"
#include "source/stream.h"
#include "source/dungeon.h"
#include "source/enemy.h"
#include "system/syshelper.h"
#include "system/fade.h"
#include "source/NameEntry.h"
void PC_CharacterCreation(); // port/game/charcreate.cpp: right after the name entry
int PC_MouseCameraLesson(int zoom, int reset); // port/game/mouse_camera.cpp: the mouse camera counts in the tutorial's camera lesson
bool PC_MouseCamera(short* yaw, short* pitch, float* zoom, int mode); // ... and turns the lesson's camera
int PC_MouseCameraReset(int reset); // ... and the middle button's reset counts in its reset step
int PC_NetMemberSlot(int i); // port/game/net_members.cpp: party place i is another player's
int PC_NetMemberIs(ccChar* c); // ... c is another player's party member
int PC_CastOf(int id); // ... the cast member an id stands for (another player's: an alias)
int PC_StandInPlace(int code); // ... the party place of another player standing in for cast member code, or -1
// port/game/net_story.cpp: the party's story is the leader's (docs/online.md).
class ccMessage;
void PC_StoryEventStart(int grp, int ev, int once); // an event plays in full (eventSub); once: per scene load
void PC_StoryEventEnd(int grp, int ev, int done); // ... and has ended; done: it set its flag
void PC_StoryScene(); // a scene starts (MenuBan)
int PC_StoryFollowing(); // a member following its leader: the leader's events, not its own
int PC_StoryServerRuns(); // ... the mmo server's story: none of this game's groups run (400-499 too)
void PC_StoryNextVolume(int clears); // net_story.cpp
void PC_StoryEventOp(int on); // Execute: a story change of an event's under way (net_story.cpp: PC_StoryInput)
int PC_StoryNext(int* grp, int* ev); // ... the next of them to play here
int PC_StoryHold(); // ... this scene's load waits for the leader's
void PC_StoryTaken(int played); // ... it has played (1), or can't any more (0)
void PC_StoryReplay(int on); // ... one plays
void PC_StoryAnswered(int grp, int msg, int select); // a question was answered
void PC_StoryAnswerWait(ccMessage* box, int grp, int msg); // a question waits: the leader's answer, on a member
void PC_StoryJump(); // port/game/debug_tools.cpp: --story-to (and online, story progress)
int PC_StoryCatchUpNext(int* grp, int* ev); // a leader's event this game missed, to take now (flags only)
void PC_StorySoloArea(int code, int member); // an event closed area code to a party: solo (member -1) or Kite and member only
void PC_StoryOperate(int num, int flag); // an action Kite tries (CheckOperate): to a dedicated server's instance running the story
int PC_StoryStep(int grp, int ev, int tag); // a lesson step the player does (0x25-0x27, 0x96, 0x99): its number in the event
void PC_StoryStepDone(int step); // ... done here (the party's leader: to the instance)
int PC_StoryPlayersTargetable(); // net_story.cpp: whether the story has Kite on the target list
void PC_StoryKiteReset(); // ... a new scene put him back
void PC_StoryKiteListed(int on); // the event put Kite on the target list (1) or took him off (MenuBan, MenuClr, 0x42)
int PC_ApGift(int grp, int category, int id); // port/game/archipelago.cpp: an Archipelago location (found, not given): 1
int PC_ApDrainHeld(); // port/game/archipelago.cpp: the room shuffles Data Drain (the bracelet gives no skill): 1
int PC_ApKeyword(int grp, int code, int shown); // port/game/archipelago.cpp: an area keyword the Archipelago room holds (not given): 1
int PC_ApMember(int grp, int code); // port/game/archipelago.cpp: a member address the Archipelago room holds (not given): 1
void PC_ApEnding(int grp); // ... an ending was reached (0x94)
void PC_ApHold(); // ... what the room holds back, told to the server running the story
// The party-size condition an event's checks met (CheckOpen, then its Execute): 1 "the party has
// members", 2 "someone besides evPartyMember is in it"; 0 none.
static int evPartySize;
static int evPartyMember;
#include "source/effect.h"
#include "source/skill.h"
#include "source/gamectrl.h"
#include "source/sndlib.h"
#include "source/personal.h"
#include "source/merchan.h"
#include "source/rtownnpc.h"
#include "source/spc.h"
#include "source/book.h"
#include "source/boss.h"
#include "source/evmsg.h"
#include "source/evtbl.h"
#include "source/menumsg.h"
#include "source/vector.h"
#include "source/filelib.h"
#include "system/cdvd.h"
#include "system/sysmem.h"
static bool s_pc_volume_change; // (0x93 moving the game to the next volume: the scene torn down)
#include <iterator>
#include "imoq/text.h"

namespace {

struct EventCamCtrlScratch {
    sceVu0FVECTOR pos;
    sceVu0FVECTOR view;
    sceVu0FVECTOR rot;
    sceVu0FMATRIX m;
};

struct EventCamzCtrlScratch {
    sceVu0FVECTOR pos;
    sceVu0FVECTOR view;
};

struct EventCamzMoveScratch {
    sceVu0FVECTOR pos;
};

struct EventCamzSplineScratch {
    sceVu0FVECTOR p0;
    sceVu0FVECTOR p1;
    sceVu0FVECTOR p2;
    sceVu0FVECTOR p3;
};

} // namespace

class ccEvTown {
public:
    signed short town;
};

class ccEvField {
public:
    signed short town;
    signed short field;
};

class ccEvDungeon {
public:
    signed short town;
    signed short field;
    signed short dungeon;
};

class ccEvPointNum {
public:
    signed short num;
};

class ccEvNumComp {
public:
    signed short num;
    signed short comp;
};

class ccEvMember {
public:
    signed short code;
};

class ccEvInput {
public:
    signed short pad;
};

class ccEvOpenFriendship {
public:
    signed short code;
    signed short num;
    signed short comp;
};

class ccEvItem {
public:
    signed short code;
    signed short category;
    signed short id;
    signed short num;
    signed short comp;
};

class ccEvNews {
public:
    signed short news;
};

class ccEvMail {
public:
    signed short msg;
};

class ccEvBbs {
public:
    signed short thread;
    signed short msg;
};

class ccEvSelect {
public:
    signed short num;
    signed short select;
};

class ccEvMarker {
public:
    signed short marker;
    signed short bounds;
    signed short comp;
};

class ccEvOperate {
public:
    signed short num;
    signed short except;
};

class ccEvRoom {
public:
    signed short floor;
    signed short block;
};

class ccEvFlagGrp {
public:
    signed short grp;
};

class ccEvAddGold {
public:
    signed short code;
    signed short num;
};

class ccEvAddItem {
public:
    signed short code;
    signed short category;
    signed short id;
    signed short num;
};

class ccEvAffect {
public:
    signed short type;
    signed short code;
    signed short param;
};

class ccEvAreaCodeAdd {
public:
    signed short code;
};

class ccEvVirus {
public:
    signed short code;
};

class ccEvBossSmoke {
public:
    signed short floor;
    signed short block;
    signed short px;
    signed short py;
    signed short pz;
};

class ccEvCamChgCp {
public:
    signed short rot[2];
    signed short dist;
    signed short rate;
};

class ccEvCamChgVpChar {
public:
    signed short type;
    signed short code;
    signed short height;
    signed short rate;
};

class ccEvCamChgVpMarker {
public:
    signed short marker;
    signed short rate;
};

class ccEvCamChgVpPos {
public:
    signed short p0;
    signed short p1;
    signed short p2;
    signed short rate;
};

class ccEvCamSetCp {
public:
    signed short rot[2];
    signed short dist;
};

class ccEvCamSetVpChar {
public:
    signed short type;
    signed short code;
    signed short height;
};

class ccEvCamSetVpMarker {
public:
    signed short marker;
};

class ccEvCamSetVpPos {
public:
    signed short p0;
    signed short p1;
    signed short p2;
};

class ccEvCamera {
public:
    signed short type;
    signed short code;
    signed short height;
    signed short rot[2];
    signed short dist;
};

class ccEvCamzChg {
public:
    signed short v0;
    signed short v1;
    signed short v2;
    signed short c0;
    signed short c1;
    signed short c2;
    signed short vpRate;
    signed short cpRate;
};

class ccEvCamzInpChg {
public:
    signed short num;
    signed short vpRate;
    signed short cpRate;
    signed short alpha;
};

class ccEvCamzInpSet {
public:
    signed short num;
    signed short v0;
    signed short v1;
    signed short v2;
    signed short c0;
    signed short c1;
    signed short c2;
};

class ccEvCamzSet {
public:
    signed short v0;
    signed short v1;
    signed short v2;
    signed short c0;
    signed short c1;
    signed short c2;
};

class ccEvCamzType {
public:
    signed short vsType;
    signed short csType;
};

class ccEvChangeReq {
public:
    signed short num;
};

class ccEvCondition {
public:
    signed short code;
    signed short skill;
};

class ccEvDtItem {
public:
    signed short type;
    signed short id;
};

class ccEvDtList {
public:
    signed short num;
};

class ccEvExecFriendship {
public:
    signed short code;
    signed short num;
};

class ccEvExecStatus {
public:
    signed short index;
    signed short num;
};

class ccEvFade {
public:
    signed short cnt;
    signed short alpha;
};

class ccEvFrameRate {
public:
    signed short rate;
};

class ccEvMailMemSave {
public:
    signed short msg;
    signed short code;
};

class ccEvMarker2Pos {
public:
    signed short marker;
    signed short posnum;
};

class ccEvMenuReq {
public:
    signed short num;
};

class ccEvMessage {
public:
    signed short msg;
};

class ccEvNum {
public:
    signed short num;
};

class ccEvOverlay {
public:
    signed short num;
};

class ccEvPcAct {
public:
    signed short code;
    signed short param;
};

class ccEvPcMoveChar {
public:
    signed short code;
    signed short typet;
    signed short codet;
    signed short rot;
    signed short dist;
};

class ccEvPcMoveMarker {
public:
    signed short code;
    signed short marker;
};

class ccEvPcMovePos {
public:
    signed short code;
    signed short p0;
    signed short p1;
    signed short p2;
};

class ccEvPcMoveRD {
public:
    signed short code;
    signed short rot;
    signed short dist;
};

class ccEvPcPos {
public:
    signed short code;
    signed short marker;
};

class ccEvPcPosDirect {
public:
    signed short code;
    signed short p0;
    signed short p1;
    signed short p2;
};

class ccEvPcRot {
public:
    signed short code;
    signed short dirc;
    signed short chg;
};

class ccEvPcRotChar {
public:
    signed short code;
    signed short typet;
    signed short codet;
    signed short chg;
};

class ccEvPiroCol {
public:
    signed short code;
};

class ccEvRadiator {
public:
    signed short rtype;
    signed short type;
    signed short code;
    signed short px;
    signed short py;
    signed short pz;
    signed short dy;
    signed short dz;
};

class ccEvRoomBan {
public:
    signed short field;
    signed short dungeon;
    signed short floor;
    signed short block;
};

class ccEvSetPoint {
public:
    signed short floor;
    signed short block;
    signed short evnum;
};

class ccEvSetPos {
public:
    signed short floor;
    signed short block;
    signed short posnum;
    signed short dirc;
    signed short pos[3];
};

class ccEvSoundCtrl {
public:
    signed short cmd;
    signed short param0;
    signed short param1;
    signed short param2;
};

class ccEvSpcCol {
public:
    signed short code;
    signed short r;
    signed short g;
    signed short b;
    signed short rate;
};

class ccEvStream {
public:
    signed short num;
};

class ccEvTalkNum {
public:
    signed short code;
    signed short num;
};

class ccEvWait {
public:
    signed short count;
};

extern ccEvTbl* eventTbl[10];

extern ccEvMsgData** evMsgTbl[10];
extern ccEvMsgData** evMsgTblp[10];

static void ccThCameraExecute(ccTscb* tscb);
static void ccThEvHold(ccTscb* tscb);

static void eventSub(int grp);
static void PC_EventLogFrame(); // (IMOQ_LOG_EVENTS, below)
static int eventReplay(int grp, int ev);
static void eventCatchUp(int grp, int ev);
static int s_pc_catching_up; // online, steps taken flags only to keep up with a party (0x7c)
void PC_StoryCatchingUp(int on) { s_pc_catching_up = on; } // (net_story.cpp: whole groups)
static int s_pc_scene_seen; // Execute went over a scene's start or a stream (PC_StoryStepScene)
static void ccRegisterRegularGimmick();
static void ccRegisterDifficultyEnemy();
static void ccRegisterRegularNpc();
static void ccRegisterRandomNpc(int entNum);
static void ccEntryRandomNpc();

// Empty line reads as null
inline const char* MessageLineOrNull(ccEvMsgData* msg, int n)
{
    const char* s;

    s = ccKanjiStrSeparate(msg->str, n);
    if (!*s) {
        s = 0;
    }

    return s;
}

static inline char GetWebnews(ccSaveData* sd, int id)
{
    return sd->GetWebnewsList(id);
}
static inline char GetBbs(ccSaveData* sd, int th, int msg)
{
    return ccBbsState(sd, th, msg);
}
static inline void ClearBbs(ccSaveData* sd, int th, int msg)
{
    ccSetBbsState(sd, th, msg, 0);
}
static inline void ClearOperateState(ccEvent* event)
{
    event->operateSet = -1;
    event->operateTarget = 0;
}

static inline void ClearAreaCodeSet(ccEvent* event)
{
    event->areaCodeSet[0] = -1;
    event->areaCodeSet[1] = -1;
    event->areaCodeSet[2] = -1;
}

static inline void SetAffectColor(ccChar* ch, unsigned int color, int rate)
{
    ch->affectColorFix = 1;
    ch->affectColor = color;
    ch->affectColorRate = rate;
}

// Online: a stand-in's id to the story (see EvMemberPlace below): another player's member, whose
// alias id stands for its body's cast member, when that cast member's own isn't here. So scenes
// place, walk and colour them as the cast member; what would end a body (DelSpc) or how it next
// appears (bootParam) takes the real id (manager->registry[i].id).
static int EvRegistryId(ccSPC* manager, int listNum)
{
    int id = manager->registry[listNum].id;
    ccSpcChar* ch = manager->registry[listNum].charPtr;

    if (id < imoq::kTotalCharacterCount || !ch || !PC_NetMemberIs(ch)) {
        return id;
    }

    int cast = PC_CastOf(id);

    for (int i = 0; i < std::ssize(manager->registry); i++) {
        if (manager->registry[i].id == cast) {
            return id;
        }
    }

    return cast;
}

static inline int RegistryIDOf(ccSPC* manager, int listNum)
{
    return EvRegistryId(manager, listNum);
}

// A party member's id as RegistryIDOf gives it (a stand-in's: its cast member's), for the scene
// commands that look party members up by place and then compare with it.
static int EvPartyId(int id)
{
    for (int i = 0; id >= 0 && i < std::ssize(ccSpcManager.registry); i++) {
        if (ccSpcManager.registry[i].id == id) {
            return RegistryIDOf(&ccSpcManager, i);
        }
    }

    return id;
}
#define EV_PARTY_ID(id) EvPartyId(id)

static inline ccSpcChar* RegistryCharOf(ccSPC* manager, int listNum)
{
    return manager->registry[listNum].charPtr;
}

static inline ccDummyPosRotChunk* EventMarker(const char* name)
{
    return (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF(name, 0);
}

static inline void SetEntryType(ccEvent* event, int index, int type)
{
    event->entry[index].type = type;
}

static inline void SetEntryMcType(ccEvent* event, int index, int type)
{
    event->entryMc[index].type = type;
}

static inline void SetBossEntry(ccEvent* event, int id)
{
    event->bossEntry = id;
}

static inline void SetRegistNpc(ccEvent* event, int index, int id)
{
    event->registNpc[index] = id;
}

static inline void SetEnablePhase(ccEvent* event, int phase)
{
    event->enablePhase = phase;
}

static inline void SetDtForbid(ccDtMenu* menu, int f)
{
    menu->forbid = f;
}

static inline void RequestDtMenu(ccDtMenu* menu, int request)
{
    menu->openReqNum = request;
}

static inline void SetRotSpeedImpl(ccAI* ai, short sp)
{
    ai->gRotSp = sp;
}

static inline void SetRotSpeed(ccAI* ai, short sp)
{
    SetRotSpeedImpl(ai, sp);
}

static inline void SetGoalDegImpl(ccAI* ai, unsigned short d)
{
    ai->gDeg = d;
}

static inline void SetGoalDeg(ccAI* ai, unsigned short d)
{
    SetGoalDegImpl(ai, d);
}

static inline void ClearManualSWImpl(ccAI* ai)
{
    ai->manualSW = 0;
}

static inline void ClearManualSW(ccAI* ai)
{
    ClearManualSWImpl(ai);
}

static inline void SetBbs3(ccSaveData* sd, int v, int th, int msg)
{
    ccSetBbsState(sd, th, msg, v);
}

// Flag bits from 64 up live in the save extension (ccSetEventBit); `data` is always saveData.
static inline void SetEventFlag(ccSaveData*, int grp, int num)
{
    ccSetEventBit(grp, num, true);
}

static inline void ClearEventFlag(ccSaveData*, int grp, int num)
{
    ccSetEventBit(grp, num, false);
}

static inline void RequestMenuImpl(ccMenuCtrl* menu, short request, short mode)
{
    menu->openReqNum = request;
    menu->mode = mode;
    menu->firstTime = 1;
}

static inline void RequestMenu(ccMenuCtrl* menu, int request, int mode)
{
    RequestMenuImpl(menu, request, mode);
}

inline void SetTargetForbid(short f, ccMenuCtrl* m)
{
    m->targetForbid = f;
}

// Status IDs past the retail table live in the save extension; `data` is always saveData
static inline void SetEventStatus(ccSaveData*, int index, int num)
{
    ccSetEventStatus(index, num);
}

static inline void SetNewsState(ccSaveData* data, int id, int state)
{
    data->SetWebnewsState(id, state);
}

static inline int CheckPartyMemberCall(ccSaveData* data, int member)
{
    return data->partyMemberCall & (1 << member);
}

static inline void ClearPartyMemberCall(ccSaveData* data, int member)
{
    data->partyMemberCall &= ~(1 << member);
}

static inline void SetPartyMemberFlag(ccSaveData* data, int member)
{
    data->partyMemberFlag |= 1 << member;
}

static inline void SetPartyMemberCall(ccSaveData* data, int member)
{
    data->partyMemberCall |= 1 << member;
}

static inline void SetPartyMemberExp(ccSaveData* data, int member)
{
    data->partyMemberExp |= 1 << member;
}

static inline void ClearPartyMemberExp(ccSaveData* data, int member)
{
    data->partyMemberExp &= ~(1 << member);
}

static inline void StorePartyMemberCall(ccSaveData* data)
{
    data->partyMemberCallStore = data->partyMemberCall;
    data->partyMemberCall |= 0x80000000;
}

static inline void RestorePartyMemberCall(ccSaveData* data)
{
    data->partyMemberCall = data->partyMemberCallStore;
    data->partyMemberCallStore = 0;
}

static inline void SetGateMark(ccSaveData* s, int t, int n)
{
    s->gateListMark[t][n / 32] |= 1 << (n % 32);
}

static inline void ClearGateMark(ccSaveData* s, int t, int n)
{
    s->gateListMark[t][n / 32] &= ~(1 << (n % 32));
}

static inline void SetInterNoiz(ccMenuCtrl* menu, int type)
{
    menu->interNoiz = type;
}

static inline void SetCrisis(ccSaveData* data, int crisis)
{
    data->crisis = crisis;
}

static inline void SetPlayerColor(ccSaveData* data, int col)
{
    data->plcol = col;
}

static inline void SetTownMoveFlag(ccSaveData* data, int town)
{
    data->townMoveFlag |= 1 << town;
}

static inline int CheckPartyMemberSave(ccSaveData* data, int member)
{
    return data->partyMemberSave & (1 << member);
}

static inline int FriendshipOf(ccSaveData* data, int id)
{
    ccSpcParam* d;

    d = data->GetSpcParam(id);
    return d->friendship;
}

static inline int CheckPartyMemberFlag(ccSaveData* data, int member)
{
    return data->partyMemberFlag & (1 << member);
}

inline ulong CheckEventFlag(ccSaveData*, int grp, int num)
{
    return ccCheckEventBit(grp, num);
}

// The PS2 uses the low five bits of the shift count, including for -1.
static constexpr u32 Operation_Bit(int number)
{
    return 1u << (static_cast<u32>(number) & 31);
}

static constexpr ulong Operation_Mask(int number, bool except, bool special)
{
    if (number >= 0 && !except) {
        return Operation_Bit(number);
    }

    const int first = special ? 19 : 0;
    const int end = special ? 29 : 18;
    ulong mask = 0;
    for (int index = first; index < end; ++index) {
        if (index != number) {
            mask |= Operation_Bit(index);
        }
    }
    return mask;
}

#include "source/namemsg.h"

static const char* markerEvTbl[33] = {
    "DMY_gate",        "DMY_marker_ev01", "DMY_marker_ev02", "DMY_marker_ev03", "DMY_marker_ev04", "DMY_marker_ev05", "DMY_marker_ev06",
    "DMY_marker_ev07", "DMY_marker_ev08", "DMY_marker_ev09", "DMY_marker_ev10", "DMY_marker_ev11", "DMY_marker_ev12", "DMY_marker_ev13",
    "DMY_marker_ev14", "DMY_marker_ev15", "DMY_marker_ev16", "DMY_marker_ev17", "DMY_marker_ev18", "DMY_marker_ev19", "DMY_marker_ev20",
    "DMY_marker_ev21", "DMY_marker_ev22", "DMY_marker_ev23", "DMY_marker_ev24", "DMY_marker_ev25", "DMY_marker_ev26", "DMY_marker_ev27",
    "DMY_marker_ev28", "DMY_marker_ev29", "DMY_marker_ev30", "DMY_marker71",    "DMY_marker30",
};

bool ccEventMarkerPos(int num, float* out)
{
    if (game->GetArea() == 0) {
        if (num < 0 || num >= std::ssize(markerEvTbl) || !worldman->roottown) {
            return false;
        }
        ccDummyPosRotChunk* dmy = EventMarker(markerEvTbl[num]);
        if (!dmy) {
            return false;
        }
        sceVu0CopyVector(out, dmy->pos);
        return true;
    }
    for (int i = 0; i < std::ssize(eventMng->evPos); i++) {
        ccEvPos* ep = eventMng->GetEvPos(i);
        if (ep->posnum == num) {
            sceVu0CopyVector(out, ep->pos);
            return true;
        }
    }
    return false;
}

ccEvTbl* eventTbl[10] = {
    eventTblM1, eventTblS1, eventTblM2, eventTblS2, eventTblM3, eventTblS3, eventTblM4, eventTblS4, eventTblM, eventTblM + 50,
};

ccEvMsgData** evMsgTbl[10] = {
    evMsgTblM1, evMsgTblS1, evMsgTblM2, evMsgTblS2, evMsgTblM3, evMsgTblS3, evMsgTblM4, evMsgTblS4, 0, 0,
};

ccEvMsgData** evMsgTblp[10] = {
    evMsgTblM1p, evMsgTblS1, evMsgTblM2p, evMsgTblS2, evMsgTblM3p, evMsgTblS3, evMsgTblM4p, evMsgTblS4, 0, 0,
};

// Event numbers are bank * kEventBankSize + index; the save keeps one flag word per event.
static ccEvTbl* FindEvent(int grp)
{
    if (grp < 0 || grp >= std::ssize(eventTbl) * imoq::kEventBankSize) {
        return 0;
    }
    return &eventTbl[grp / imoq::kEventBankSize][grp % imoq::kEventBankSize];
}

// port/game/net_story.cpp: whether script group grp has a script (some numbers are never used:
// Vol. 1's main story is groups 1-4 and 10-31)
int PC_EventGroupExists(int grp)
{
    ccEvTbl* tbl = FindEvent(grp);
    return tbl && tbl->tbl && *tbl->tbl != -1;
}

// Dialogue for an event, using the parody text when that mode is on.
static ccEvMsgData* EventMessages(int grp)
{
    if (grp < 0 || grp >= std::ssize(evMsgTbl) * imoq::kEventBankSize) {
        return 0;
    }
    ccEvMsgData** bank = (saveData->parodyFlag ? evMsgTblp : evMsgTbl)[grp / imoq::kEventBankSize];
    return bank ? bank[grp % imoq::kEventBankSize] : 0;
}

// Stand-ins (online): another player in the party whose body is a cast member's counts as that
// cast member to the story (its party checks, what Kite examines, whom a scene moves), so a party
// can be made up as an event needs. Only other players: Kite is always himself, and the game's own
// member (an NPC, the leader's or its copy) comes first. Their party ids are aliases (port/game/
// net_members.cpp), never the cast member's own.
static int EvMemberPlace(int code)
{
    int i = ccPartyManager.CheckMemberID(code);

    if (i != -1 || code < 0) {
        return i;
    }

    return PC_StandInPlace(code);
}

// The id a character has to the story: a stand-in's is the cast member's.
static int EvCharId(ccChar* ch, int id)
{
    return PC_NetMemberIs(ch) ? PC_CastOf(id) : id;
}
#define EV_MEMBER_PLACE(code) EvMemberPlace(code)
#define EV_CHAR_ID(ch, id) EvCharId(ch, id)

static bool Matches_Target(ccChar* character, const ccEvTarget& target)
{
    if (target.type < 0 || target.type >= 32) {
        return false;
    }
    const auto* base = character->GetBaseParam();
    return (base->type & (1u << target.type)) && EV_CHAR_ID(character, base->id) == target.code;
}

ccEvent::ccEvent()
{
    Init();
}

void ccEvent::Init()
{
    int i;

    enablePhase = -1;

    for (i = 0; i < std::ssize(entry); i++) {
        ccEvEntry* ent = &entry[i];
        ent->type = -1;
        ent->code = -1;
        ent->marker = -1;
    }
    for (i = 0; i < std::ssize(entryMc); i++) {
        ccEvEntryMc* ent = &entryMc[i];
        ent->type = -1;
        ent->code = -1;
        ent->marker = -1;
    }
    for (i = 0; i < std::ssize(target); i++) {
        ccEvTarget* t = &target[i];
        t->type = -1;
        t->code = -1;
    }
    for (i = 0; i < std::ssize(evPos); i++) {
        ccEvPos* ep = &evPos[i];
        ep->floor = -1;
        ep->block = -1;
        ep->posnum = -1;
    }
    for (i = 0; i < std::ssize(evPoint); i++) {
        ccEvPoint* ep = &evPoint[i];
        ep->floor = -1;
        ep->block = -1;
        ep->evnum = -1;
    }
    for (i = 0; i < std::ssize(areaCode); i++) {
        ccEvAreaCode* ea = &areaCode[i];
        ea->code = -1;
        ea->except = -1;
    }

    ClearCurrentOpen();

    entryNpcNum = 0;
    registNpcNum = 0;
    operateSet = -1;
    operate = 0;
    operateTarget = 0;

    areaCodeSet[0] = -1;
    areaCodeSet[1] = -1;
    areaCodeSet[2] = -1;

    msgSelect = 0;
    msgNum = 0;
    crisis = 0;
    fadeNum = -1;
    puppetShow = 0;

    actEvent = -1;
    status = 0;
    bossEntry = -1;
    bossTscb = 0;
    camTscb = 0;
    holdTscb = 0;
}

void ccEvent::ClearCurrentOpen()
{
    currentOpen.phase.phase = -1;
    currentOpen.phase.comp = -1;
    currentOpen.status.status = -1;
    currentOpen.scene.area = -1;
    currentOpen.scene.town = -1;
    currentOpen.scene.field = -1;
    currentOpen.scene.dungeon = -1;
    currentOpen.scene.floor = -1;
    currentOpen.scene.block = -1;
    currentOpen.flag.num = -1;
    currentOpen.openStatus.index = -1;
    currentOpen.openStatus.num = -1;
    currentOpen.openStatus.comp = -1;
    currentOpen.openStatusRangeFlag = 0;
}

signed short* ccEvent::SetCurrentOpen(signed short* tbl)
{
    signed short* eot;
    signed short tag;

    eot = tbl + 1;
    tag = *eot++;
    switch (tag) {
    case 3: {
        ccEvPhase* eos = (ccEvPhase*)eot;
        eot = (signed short*)(eos + 1);
        currentOpen.phase = *eos;

        break;
    }
    case 4: {
        ccEvGstatus* eos = (ccEvGstatus*)eot;
        eot = (signed short*)(eos + 1);
        currentOpen.status.status = eos->status;
        if (eos->status != 5) {
            currentOpen.scene.area = -1;
            currentOpen.scene.town = -1;
            currentOpen.scene.field = -1;
            currentOpen.scene.dungeon = -1;
            currentOpen.scene.floor = -1;
            currentOpen.scene.block = -1;
        }

        break;
    }
    case 6: {
        ccEvScene* eos = (ccEvScene*)eot;
        eot = (signed short*)(eos + 1);
        currentOpen.scene = *eos;

        break;
    }
    case 7: {
        ccEvTown* eos = (ccEvTown*)eot;
        eot = (signed short*)(eos + 1);
        currentOpen.scene.area = 0;
        currentOpen.scene.town = eos->town;
        currentOpen.scene.field = -1;
        currentOpen.scene.dungeon = -1;
        currentOpen.scene.floor = -1;
        currentOpen.scene.block = -1;

        break;
    }
    case 8: {
        ccEvField* eos = (ccEvField*)eot;
        eot = (signed short*)(eos + 1);
        currentOpen.scene.area = 1;
        currentOpen.scene.town = eos->town;
        currentOpen.scene.field = eos->field;
        currentOpen.scene.dungeon = -1;
        currentOpen.scene.floor = -1;
        currentOpen.scene.block = -1;

        break;
    }
    case 9: {
        ccEvDungeon* eos = (ccEvDungeon*)eot;
        eot = (signed short*)(eos + 1);
        currentOpen.scene.area = 2;
        currentOpen.scene.town = eos->town;
        currentOpen.scene.field = eos->field;
        currentOpen.scene.dungeon = eos->dungeon;
        currentOpen.scene.floor = -1;
        currentOpen.scene.block = -1;

        break;
    }
    case 2: {
        ccEvFlagLocal* eos = (ccEvFlagLocal*)eot;
        eot = (signed short*)(eos + 1);
        currentOpen.flag.num = eos->num;

        break;
    }
    case 5: {
        ccEvPointNum* eos = (ccEvPointNum*)eot;
        eot = (signed short*)(eos + 1);
        for (int i = 0; i < std::ssize(evPoint); i++) {
            ccEvPoint* p = this->GetEvPoint(i);
            if (p->evnum == eos->num) {
                currentOpen.scene.floor = p->floor;
                currentOpen.scene.block = p->block;
                break;
            }
        }

        break;
    }
    case 10: {
        ccEvOpenStatus* eos = (ccEvOpenStatus*)eot;
        eot = (signed short*)(eos + 1);
        currentOpen.openStatus = *eos;
        currentOpen.openStatusRangeFlag = 0;

        break;
    }
    case 11: {
        ccEvOpenStatus* eos = (ccEvOpenStatus*)eot;
        eot = (signed short*)(eos + 1);
        currentOpen.openStatus = *eos;
        currentOpen.openStatusRangeFlag = 1;
        break;
    }
    }
    return eot;
}

ccEvent* eventMng;

int ccEvent::CheckCurrentOpen(int grp)
{
    int ret;
    int onum0;
    int onum1;
    int phase;
    ccEvScene* sc;
    int num;

    ret = 0;

    onum0 = 0;
    onum1 = 0;

    if (currentOpen.phase.phase >= 0) {
        onum0++;
        phase = eventMng->GetEnablePhase();
        switch (currentOpen.phase.comp) {
        case 0:
            if (phase == currentOpen.phase.phase) {
                onum1++;
            }
            break;
        case 1:
            if (phase >= currentOpen.phase.phase) {
                onum1++;
            }
            break;
        case 2:
            if (phase <= currentOpen.phase.phase) {
                onum1++;
            }
            break;
        }
        if (onum0 != onum1) {
            return 0;
        }
    }

    if (currentOpen.status.status >= 0) {
        onum0++;
        if (currentOpen.status.status == game->GetStatus()) {
            onum1++;
        }
        if (onum0 != onum1) {
            return 0;
        }
    }

    if (currentOpen.scene.area >= 0) {
        onum0++;
        sc = &currentOpen.scene;
        if (sc->area == game->GetArea() && (sc->town < 0 || sc->town == game->GetTown()) && (sc->field < 0 || sc->field == game->GetField())
            && (sc->dungeon < 0 || sc->dungeon == game->GetDungeon()) && (sc->floor < 0 || sc->floor == game->GetFloor())
            && (sc->block < 0 || sc->block == game->GetBlock())) {
            onum1++;
        }
        if (onum0 != onum1) {
            return 0;
        }
    }

    if ((num = currentOpen.flag.num) >= 0) {
        onum0++;
        if (CheckEventFlag(saveData, grp, ccEventStepBit(num))) {
            onum1++;
        }
        if (onum0 != onum1) {
            return 0;
        }
    }

    if (currentOpen.openStatus.index >= 0) {
        onum0++;
        num = EventStatus(saveData, currentOpen.openStatus.index);
        if (!currentOpen.openStatusRangeFlag) {
            switch (currentOpen.openStatus.comp) {
            case 0:
                if (num == currentOpen.openStatus.num) {
                    onum1++;
                }
                break;
            case 1:
                if (num >= currentOpen.openStatus.num) {
                    onum1++;
                }
                break;
            case 2:
                if (num <= currentOpen.openStatus.num) {
                    onum1++;
                }
                break;
            }
            if (onum0 != onum1) {
                return 0;
            }
        }
        else {
            if (num >= currentOpen.openStatus.num && num <= currentOpen.openStatus.comp) {
                onum1++;
            }
            if (onum0 != onum1) {
                return 0;
            }
        }
    }

    if (onum0 == onum1) {
        ret = 1;
    }
    return ret;
}

int ccEvent::CheckOpen(signed short*& eot, int grp, int ev, int lv)
{
    int ret;
    int i;
    int onum0;
    int onum1;
    int tag;

    ret = 0;
    onum0 = 0;
    onum1 = 0;
    evPartySize = 0;
    if (ev >= 0) {
        if (lv > 0) {
            onum0++;
            if (CheckCurrentOpen(grp) == 1) {
                onum1++;
            }
        }
    }

    for (;;) {
        tag = *eot++;
        if (!tag) {
            break;
        }

        switch (tag) {
        case 1: {
            ccEvFlagGrp* eos = (ccEvFlagGrp*)eot;

            eot += sizeof(ccEvFlagGrp) / sizeof(signed short);
            if (lv > 0) {
                if (onum0 == onum1) {
                    onum0++;
                    if (CheckEventFlag(saveData, eos->grp, 62)) {
                        onum1++;
                    }
                }
            }
            break;
        }
        case 2: {
            ccEvFlagLocal* eos = (ccEvFlagLocal*)eot;

            eot += sizeof(ccEvFlagLocal) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (CheckEventFlag(saveData, grp, ccEventStepBit(eos->num))) {
                    onum1++;
                }
            }
            break;
        }
        case 3: {
            ccEvPhase* eos = (ccEvPhase*)eot;

            eot += sizeof(ccEvPhase) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                i = eventMng->GetEnablePhase();
                switch (eos->comp) {
                case 0:
                    if (i == eos->phase) {
                        onum1++;
                    }
                    break;
                case 1:
                    if (i >= eos->phase) {
                        onum1++;
                    }
                    break;
                case 2:
                    if (i <= eos->phase) {
                        onum1++;
                    }
                    break;
                }
            }
            break;
        }
        case 4: {
            ccEvGstatus* eos = (ccEvGstatus*)eot;

            eot += sizeof(ccEvGstatus) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (eos->status == game->GetStatus()) {
                    onum1++;
                }
            }
            break;
        }
        case 5: {
            ccEvPointNum* eos = (ccEvPointNum*)eot;

            eot += sizeof(ccEvPointNum) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                for (i = 0; i < std::ssize(evPoint); i++) {
                    ccEvPoint* p = this->GetEvPoint(i);

                    if (p->evnum == eos->num) {
                        if (p->floor == game->GetFloor() && p->block == game->GetBlock()) {
                            onum1++;
                        }
                        break;
                    }
                }
            }
            break;
        }
        case 6: {
            ccEvScene* eos = (ccEvScene*)eot;

            eot += sizeof(ccEvScene) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (eos->area == game->GetArea() && eos->town == game->GetTown() && eos->field == game->GetField() && eos->dungeon == game->GetDungeon()
                    && eos->floor == game->GetFloor() && eos->block == game->GetBlock()) {
                    onum1++;
                }
            }
            break;
        }
        case 7: {
            ccEvTown* eos = (ccEvTown*)eot;

            eot += sizeof(ccEvTown) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (game->GetArea() == 0) {
                    if (eos->town == game->GetTown()) {
                        onum1++;
                    }
                }
            }
            break;
        }
        case 8: {
            ccEvField* eos = (ccEvField*)eot;

            eot += sizeof(ccEvField) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (game->GetArea() == 1) {
                    if (eos->town == game->GetTown()) {
                        if (eos->field == game->GetField()) {
                            onum1++;
                        }
                    }
                }
            }
            break;
        }
        case 9: {
            ccEvDungeon* eos = (ccEvDungeon*)eot;

            eot += sizeof(ccEvDungeon) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (game->GetArea() == 2) {
                    if (eos->town == game->GetTown()) {
                        if (eos->field == game->GetField()) {
                            if (eos->dungeon == game->GetDungeon()) {
                                onum1++;
                            }
                        }
                    }
                }
            }
            break;
        }
        case 40: {
            ccEvRoom* eos = (ccEvRoom*)eot;

            eot += sizeof(ccEvRoom) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (eos->floor == game->GetFloor()) {
                    if (eos->block == game->GetBlock()) {
                        onum1++;
                    }
                }
            }
            break;
        }
        case 10: {
            ccEvOpenStatus* eos = (ccEvOpenStatus*)eot;

            eot += sizeof(ccEvOpenStatus) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                int num = EventStatus(saveData, eos->index);
                switch (eos->comp) {
                case 0:
                    if (num == eos->num) {
                        onum1++;
                    }
                    break;
                case 1:
                    if (num >= eos->num) {
                        onum1++;
                    }
                    break;
                case 2:
                    if (num <= eos->num) {
                        onum1++;
                    }
                    break;
                }
            }
            break;
        }
        case 11: {
            ccEvOpenStatus* eos = (ccEvOpenStatus*)eot;

            eot += sizeof(ccEvOpenStatus) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                int num = EventStatus(saveData, eos->index);
                if (num >= eos->num && num <= eos->comp) {
                    onum1++;
                }
            }
            break;
        }
        case 12: {
            const auto* condition = reinterpret_cast<const ccEvAreaCode*>(eot);

            eot += sizeof(ccEvAreaCode) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                EVENTAREA_INFO* info = worldman->GetEventAreaInfo(condition->code);
                WORDPARAM* a = worldman->GetWordParamFromEvCode(condition->code, 0);
                WORDPARAM* b = worldman->GetWordParamFromEvCode(condition->code, 1);
                WORDPARAM* c = worldman->GetWordParamFromEvCode(condition->code, 2);
                if (areaCodeSet[0] >= 0 && areaCodeSet[1] >= 0 && areaCodeSet[2] >= 0) {
                    if (info->server == game->GetServer()) {
                        if (areaCodeSet[0] == a->ID && areaCodeSet[1] == b->ID && areaCodeSet[2] == c->ID) {
                            if (!condition->except) {
                                onum1++;
                            }
                        }
                        else if (condition->except == 1) {
                            onum1++;
                        }
                    }
                    else if (condition->except == 1) {
                        onum1++;
                    }
                }
            }
            break;
        }
        case 13: {
            const auto* condition = reinterpret_cast<const ccEvTarget*>(eot);

            eot += sizeof(ccEvTarget) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (operateSet == 9 && ccCheckTarget(operateTarget) && Matches_Target(operateTarget, *condition)) {
                    onum1++;
                }
            }
            break;
        }
        case 14: {
            const auto* condition = reinterpret_cast<const ccEvOperate*>(eot);
            eot += sizeof(ccEvOperate) / sizeof(*eot);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                const bool forbidden = (operate & Operation_Bit(operateSet)) != 0;
                if (!condition->except) {
                    onum1 += condition->num == -1 ? !forbidden : condition->num == operateSet;
                }
                else if (condition->except == 1) {
                    onum1 += condition->num == -1 ? forbidden : operateSet != -1 && condition->num != operateSet;
                }
            }
            break;
        }
        case 15: {
            const auto* condition = reinterpret_cast<const ccEvMarker*>(eot);

            eot += sizeof(ccEvMarker) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                sceVu0FVECTOR pos;
                sceVu0FVECTOR posP;
                sceVu0FVECTOR posPl;

                switch (game->GetArea()) {
                case 0: {
                    ccDummyPosRotChunk* dmy = EventMarker(markerEvTbl[condition->marker]);

                    sceVu0CopyVector(pos, dmy->pos);
                    break;
                }
                case 1:
                case 2:
                    for (int i = 0; i < std::ssize(evPos); i++) {
                        ccEvPos* ep = this->GetEvPos(i);

                        if (ep->posnum == condition->marker) {
                            sceVu0CopyVector(pos, ep->pos);
                            break;
                        }
                    }
                    break;
                }

                ccTransPosW2P(posP, pos);
                sceVu0CopyVector(posPl, plw.pw->posP);
                float dist = ccGetDist(posP, posPl);
                float bounds = 10.0f * condition->bounds;
                switch (condition->comp) {
                case 0:
                    if (bounds == dist) {
                        onum1++;
                    }
                    break;
                case 2:
                    if (!(bounds < dist)) {
                        onum1++;
                    }
                    break;
                case 1:
                    if (bounds <= dist) {
                        onum1++;
                    }
                    break;
                }
            }
            break;
        }
        case 16: {
            ccEvSelect* eos = (ccEvSelect*)eot;

            eot += sizeof(ccEvSelect) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (msgNum == eos->num && msgSelect == eos->select) {
                    onum1++;
                }
            }
            break;
        }
        case 17: {
            ccEvBbs* eos = (ccEvBbs*)eot;

            eot += sizeof(ccEvBbs) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (ccBbsState(saveData, eos->thread, eos->msg) == 3) {
                    onum1++;
                }
            }
            break;
        }
        case 18: {
            ccEvMail* eos = (ccEvMail*)eot;

            eot += sizeof(ccEvMail) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                int msg = saveData->GetMailStatus(eos->msg);
                if (msg == 4 || msg == 5 || msg == 6) {
                    onum1++;
                }
            }
            break;
        }
        case 19: {
            ccEvMail* eos = (ccEvMail*)eot;

            eot += sizeof(ccEvMail) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (saveData->GetMailStatus(eos->msg) == 4) {
                    onum1++;
                }
            }
            break;
        }
        case 20: {
            ccEvMail* eos = (ccEvMail*)eot;

            eot += sizeof(ccEvMail) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (saveData->GetMailStatus(eos->msg) == 5) {
                    onum1++;
                }
            }
            break;
        }
        case 21: {
            ccEvMail* eos = (ccEvMail*)eot;

            eot += sizeof(ccEvMail) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (saveData->GetMailStatus(eos->msg) == 6) {
                    onum1++;
                }
            }
            break;
        }
        case 22: {
            ccEvNews* eos = (ccEvNews*)eot;

            eot += sizeof(ccEvNews) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (saveData->GetWebnewsList(eos->news) == 3) {
                    onum1++;
                }
            }
            break;
        }
        case 23: {
            ccEvMember* eos = (ccEvMember*)eot;

            eot += sizeof(ccEvMember) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (eos->code == -1) {
                    if (ccPartyManager.GetNum() >= 2) {
                        onum1++;
                        evPartySize = 1;
                    }
                }
                else if (EV_MEMBER_PLACE(eos->code) != -1) {
                    onum1++;
                }
            }
            break;
        }
        case 24: {
            ccEvMember* eos = (ccEvMember*)eot;

            eot += sizeof(ccEvMember) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (eos->code == -1) {
                    if (ccPartyManager.GetNum() < 2) {
                        onum1++;
                    }
                }
                else if (EV_MEMBER_PLACE(eos->code) == -1) {
                    onum1++;
                }
            }
            break;
        }
        case 25: {
            ccEvMember* eos = (ccEvMember*)eot;

            eot += sizeof(ccEvMember) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (ccPartyManager.GetNum() == 2) {
                    if (EV_MEMBER_PLACE(eos->code) != -1) {
                        onum1++;
                    }
                }
            }
            break;
        }
        case 26: {
            ccEvMember* eos = (ccEvMember*)eot;

            eot += sizeof(ccEvMember) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                for (int i = 1; i < 3; i++) {
                    int id = ccPartyManager.GetMemberID(i);

                    if (id != -1 && id != eos->code && !(PC_NetMemberSlot(i) && PC_CastOf(id) == eos->code)) {
                        evPartySize = 2;
                        evPartyMember = eos->code;
                        onum1++;
                        break;
                    }
                }
            }
            break;
        }
        case 27: {
            ccEvMember* eos = (ccEvMember*)eot;

            eot += sizeof(ccEvMember) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (CheckPartyMemberCall(saveData, eos->code)) {
                    onum1++;
                }
            }
            break;
        }
        case 28: {
            ccEvTarget* eos = (ccEvTarget*)eot;

            eot += sizeof(ccEvTarget) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                ccEntryObj* lobj = 0;
                int num = 0;
                switch (eos->type) {
                case 2:
                    for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                        if (eos->code == RegistryIDOf(&ccSpcManager, i)) {
                            onum1++;
                            break;
                        }
                    }
                    break;
                case 6:
                case 5:
                    lobj = g_entCtrl->enHead;
                    num = g_entCtrl->enNum;
                    break;
                case 20:
                    lobj = g_entCtrl->gimHead;
                    num = g_entCtrl->gimNum;
                    break;
                case 7:
                    if (bossEntry == eos->code) {
                        if (bossTscb) {
                            if (bossTscb->GetParamValue(0) == 0) {
                                onum1++;
                            }
                        }
                    }
                    break;
                }

                if (eos->type != 2 && eos->type != 7) {
                    int en = 0;

                    if (num) {
                        for (i = 0; i < num; i++) {
                            ccCharBaseParam* bp = lobj->GetBaseParam();

                            if ((bp->type & (1 << eos->type)) && bp->id == eos->code) {
                                en++;
                                break;
                            }

                            lobj = lobj->next;
                        }
                    }

                    if (en) {
                        onum1++;
                    }
                }
            }
            break;
        }
        case 29: {
            ccEvTarget* eos = (ccEvTarget*)eot;

            eot += sizeof(ccEvTarget) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                ccEntryObj* lobj = 0;
                int num = 0;
                switch (eos->type) {
                case 6:
                case 5:
                    lobj = g_entCtrl->enHead;
                    num = g_entCtrl->enNum;
                    break;
                case 20:
                    lobj = g_entCtrl->gimHead;
                    num = g_entCtrl->gimNum;
                    break;
                case 7:
                    if (bossEntry == eos->code) {
                        if (bossTscb) {
                            if (bossTscb->GetParamValue(0) != 0) {
                                onum1++;
                            }
                        }
                    }
                    break;
                }

                if (eos->type != 7) {
                    int en = 0;

                    if (num) {
                        for (i = 0; i < num; i++) {
                            ccCharBaseParam* bp = lobj->GetBaseParam();

                            if ((bp->type & (1 << eos->type)) && bp->id == eos->code) {
                                en++;
                                break;
                            }

                            lobj = lobj->next;
                        }
                    }

                    if (!en) {
                        onum1++;
                    }
                }
            }
            break;
        }
        case 30: {
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                int ret = 0;
                if (ccCheckActiveObject() == 0) {
                    ret++;
                }

                if (!ret) {
                    ccEntryObj* lobj = g_entCtrl->gimHead;

                    for (i = 0; i < g_entCtrl->gimNum; i++) {
                        if (lobj->objFlag) {
                            if (lobj->base->type & 0x100000) {
                                if (lobj->cmndFlag != 1) {
                                    ret++;
                                    break;
                                }
                            }
                        }

                        lobj = lobj->next;
                    }
                }

                if (!ret) {
                    onum1++;
                }
            }
            break;
        }
        case 31: {
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (!g_entCtrl->enNum && !g_entCtrl->mcNum) {
                    onum1++;
                }
            }
            break;
        }
        case 32: {
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (ccMenu->CheckMenuType() == -1) {
                    onum1++;
                }
            }
            break;
        }
        case 33: {
            const auto* condition = reinterpret_cast<const ccEvItem*>(eot);

            eot += sizeof(ccEvItem) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                ccItemList* il;
                int ret = 0;
                if (static_cast<int>(condition->num) == 0 && (condition->comp == 2 || condition->comp == 0)) {
                    il = saveData->GetItemList(condition->code);
                    for (i = 0; i < 40; il++, i++) {
                        if (il->category == condition->category && il->id == condition->id) {
                            ret++;
                            break;
                        }
                    }

                    if (condition->code == 0 && ret == 0) {
                        char* imp = saveData->GetImpItemList();

                        if (condition->category == 15 && imp[condition->id] > 0) {
                            break;
                        }
                    }

                    if (!ret) {
                        onum1++;
                    }
                }
                else {
                    il = saveData->GetItemList(condition->code);
                    for (i = 0; i < 40; il++, i++) {
                        if (il->category == condition->category && il->id == condition->id) {
                            switch (condition->comp) {
                            case 0:
                                if (il->num == static_cast<int>(condition->num)) {
                                    ret++;
                                }
                                break;
                            case 1:
                                if (il->num >= static_cast<int>(condition->num)) {
                                    ret++;
                                }
                                break;
                            case 2:
                                if (il->num <= static_cast<int>(condition->num)) {
                                    ret++;
                                }
                                break;
                            }
                            break;
                        }
                    }

                    if (condition->code == 0 && ret == 0) {
                        char* imp = saveData->GetImpItemList();

                        if (condition->category == 15) {
                            if (imp[condition->id] > 0) {
                                switch (condition->comp) {
                                case 0:
                                    if (imp[condition->id] == static_cast<int>(condition->num)) {
                                        ret++;
                                    }
                                    break;
                                case 1:
                                    if (imp[condition->id] >= static_cast<int>(condition->num)) {
                                        ret++;
                                    }
                                    break;
                                case 2:
                                    if (imp[condition->id] <= static_cast<int>(condition->num)) {
                                        ret++;
                                    }
                                    break;
                                }
                            }
                        }
                    }

                    if (ret) {
                        onum1++;
                    }
                }
            }
            break;
        }
        case 34: {
            ccEvOpenFriendship* eos = (ccEvOpenFriendship*)eot;

            eot += sizeof(ccEvOpenFriendship) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                int num = FriendshipOf(saveData, eos->code);
                switch (eos->comp) {
                case 0:
                    if (num == eos->num) {
                        onum1++;
                    }
                    break;
                case 1:
                    if (num >= eos->num) {
                        onum1++;
                    }
                    break;
                case 2:
                    if (num <= eos->num) {
                        onum1++;
                    }
                    break;
                }
            }
            break;
        }
        case 35: {
            ccEvInput* eos = (ccEvInput*)eot;

            eot += sizeof(ccEvInput) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (PC_PadFixedPush(0) & eos->pad) {
                    onum1++;
                }
            }
            break;
        }
        case 36: {
            ccEvTarget* eos = (ccEvTarget*)eot;

            eot += sizeof(ccEvTarget) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                ccChar* ch = GetEnemy(eos->code);
                if (ch) {
                    ccEnemyParam* ep = (ccEnemyParam*)ch->personality;

                    if (ep->PPcount) {
                        onum1++;
                    }
                }
            }
            break;
        }
        case 37: {
            ccEvMember* eos = (ccEvMember*)eot;

            eot += sizeof(ccEvMember) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (CheckPartyMemberFlag(saveData, eos->code)) {
                    onum1++;
                }
            }
            break;
        }
        case 38: {
            ccEvMember* eos = (ccEvMember*)eot;

            eot += sizeof(ccEvMember) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                if (CheckPartyMemberSave(saveData, eos->code)) {
                    onum1++;
                }
            }
            break;
        }
        case 39: {
            ccEvNumComp* eos = (ccEvNumComp*)eot;

            eot += sizeof(ccEvNumComp) / sizeof(signed short);
            if (lv > 0 && onum0 == onum1) {
                onum0++;
                switch (eos->comp) {
                case 0:
                    if (volumeNum == eos->num) {
                        onum1++;
                    }
                    break;
                case 1:
                    if (volumeNum >= eos->num) {
                        onum1++;
                    }
                    break;
                case 2:
                    if (volumeNum <= eos->num) {
                        onum1++;
                    }
                    break;
                }
            }
            break;
        }
        }
    }

    if (onum0 == onum1) {
        ret = 1;
    }

    return ret;
}

struct PcRenderRateFiberScope {
    ccTscb* tsm;
    unsigned int savedMask;

    PcRenderRateFiberScope()
        : tsm(ccCheckThreadMoving(GetThreadId()))
        , savedMask(0)
    {
        if (tsm) {
            savedMask = tsm->mask & CC_TH_FIXED;
            tsm->mask &= ~CC_TH_FIXED;
            PC_SetFiberFixedDt(0);
        }
    }

    ~PcRenderRateFiberScope()
    {
        if (savedMask) {
            tsm->mask |= savedMask;
            PC_SetFiberFixedDt(1);
        }
    }
};

extern "C" void ps2_log(const char* fmt, ...);
// An event fade asks the menu controller for its fade, but the MENU thread is deleted and made
// again around a scene change (a gate hack's transfer), and at the render rate a fade could run in
// between: the PS2 read a null ccMenu's fields from low memory; a host can't. Wait a little for the
// new one (about 2 s of ticks), else no fade.
static bool PC_EventMenuReady()
{
    for (int i = 0; !ccMenu && i < 60; i++) {
        ccBreathThread(1);
    }
    if (!ccMenu) {
        static int logged;
        if (logged++ < 4) {
            ps2_log("[event] a fade with no menu controller: skipped");
        }
    }
    return ccMenu != nullptr;
}

static bool Wait_For_Event_Menu(bool desktop, bool dialogue)
{
    if (desktop) {
        auto* menu = dtMenu;
        while (menu && dtMenu == menu) {
            const int type = menu->CheckMenuType();
            if ((type == -1 || type == 7) && (!dialogue || menu->openReqNum < 0)) {
                if (menu->menu == -1) {
                    menu->openReqNum = kDtMenuFade;
                }
                return true;
            }
            ccBreathThread(1);
        }
    }
    else {
        auto* menu = ccMenu;
        while (menu && ccMenu == menu) {
            const int type = menu->CheckMenuType();
            if (type == -1 || (dialogue && type == 62)) {
                return true;
            }
            ccBreathThread(1);
        }
    }
    return false;
}

// After a volume's credits, and each time a cleared save is loaded: stay in the volume (its party
// members, dungeons and shops as they are) or go on to the next.
static bool s_pc_ask_volume;
void PC_AskNextVolume(int ask) { s_pc_ask_volume = ask; } // (sdmng.cpp LoadGame: asked on the desktop, if the save stays)

static bool Go_To_Next_Volume()
{
    s_pc_ask_volume = false;
    const char* test = getenv("IMOQ_TEST_ASK_VOLUME"); // (testing: asks in the story runner too; its answers in turn, 1 stay, 2 go on, the last for the rest)
    if (ccTestArmed() && !test) {
        return true; // (the story runner plays on)
    }
    static const char* const names[kMaxVolume] = { "INFECTION", "MUTATION", "OUTBREAK", "QUARANTINE" };
    if (!Wait_For_Event_Menu(true, false) || !ccMsg) {
        return false;
    }
    const char* now = names[volumeNum - 1];
    const char* next = names[volumeNum];
    const std::string question = PC_LocFormat(TRG("next_volume.go_on_now", "Go on to {0} now?"), { next });
    const std::string stay = PC_LocFormat(TRG("next_volume.stay_in", "Stay in {0}"), { now });
    const std::string go = PC_LocFormat(TRG("next_volume.go_on_to", "Go on to {0}"), { next });
    const ccMsgData data { 3, nullptr, { nullptr, question.c_str(), stay.c_str(), go.c_str() } };
    auto* message = ccMsg;
    auto* menu = dtMenu;
    message->Change(&data, nullptr, -1, -1);
    if (test && *test) {
        static int asked;
        const int count = (int)strlen(test);
        message->select = test[asked < count ? asked : count - 1] == '2';
        asked++;
    }
    ccBreathThread(5);
    int answer = 0;
    while (ccMsg == message && dtMenu == menu && !(answer = message->Check())) {
        ccBreathThread(1);
    }
    if (dtMenu == menu) {
        menu->externFlag = 1;
    }
    ccBreathThread(10);
    ps2_log("[volume] Vol. %d cleared: %s", volumeNum, answer == 2 ? "going on" : "staying");
    return answer == 2;
}

static void Start_Next_Volume()
{
    PC_StoryNextVolume(saveData->clearFlag); // (the server running the story: it goes on too)
    if (saveData->LoadGame(true)) {
        ccAllSoundOff();
        Play_Volume_Opening(volumeNum);
        ccBreathThread(1);
    }
    ccWakeAllThread();
    SetDtForbid(dtMenu, 0);
    game->ChangeRequest(3, 7);
}

template <typename OpenMessage> static int Show_Standalone_Message(OpenMessage open, int close_ticks)
{
    auto* layer = new ccLayer(242, nullptr);
    layer->view->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 0.85714287f);
    ccInitMenuWindow(layer);
    auto* window = menuWin;
    auto* message = new ccMessage;
    message->layer = layer;
    ccMsg = message;
    open(*message);

    int answer = 0;
    {
        PcRenderRateFiberScope render_scope;
        auto draw = [&] {
            ccBreathThread(1);
            ccLayer::active = layer;
            message->Disp();
            window->Trans();
        };

        for (int tick = 0; tick < 10; tick += PC_IsFixedTick()) {
            draw();
        }
        while (!(answer = message->Check())) {
            draw();
        }
        for (int tick = 0; tick < close_ticks; tick += PC_IsFixedTick()) {
            draw();
        }
    }
    ccBreathThread(2);
    delete message;
    if (menuWin == window) {
        menuWin = nullptr;
    }
    delete window;
    delete layer;
    return answer;
}

int ccEvent::Execute(signed short*& eot, int grp, int ev, int lv)
{
    int i;
    int ret;
    int fset;
    int tag;

    status = 1;
    ret = 0;
    fset = 0;
    if (lv > 0) {
        fset = 1;
    }

    for (;;) {
        tag = *eot++;
        if (!tag) {
            break;
        }
        PC_StoryEventOp(tag >= 0x66 && tag <= 0x70); // (these never wait: BBS, mail and news writes now are the event's)

        switch (tag) {
        case 0x1: {
            ccEvFlagGrp* eos = (ccEvFlagGrp*)eot;

            eot = (signed short*)(eos + 1);
            if (lv >= 1) {
                i = eos->grp;
                int ig = i;
                if (ig < 0) {
                    ig = grp;
                }

                SetEventFlag(saveData, ig, 63);
                if (i == -2) {
                    SetEventFlag(saveData, ig, 62);
                }
            }
            break;
        }
        case 0x2: {
            ccEvFlagLocal* eos = (ccEvFlagLocal*)eot;

            eot = (signed short*)(eos + 1);
            if (lv >= 1) {
                if (eos->num >= 0) {
                    SetEventFlag(saveData, grp, ccEventStepBit(eos->num)); // any step; late ones use the save extension
                }
                else {
                    for (i = 0; i < ev; i++) {
                        ccSetEventBit(grp, ccEventStepBit(i), true);
                    }
                }
            }
            break;
        }
        case 0x3: {
            ccEvFlagLocal* eos = (ccEvFlagLocal*)eot;

            eot = (signed short*)(eos + 1);
            if (lv >= 1) {
                ClearEventFlag(saveData, grp, ccEventStepBit(eos->num));
            }
            break;
        }
        case 0x4: {
            if (lv >= 1) {
                fset = 0;
            }
            break;
        }
        case 0x5: {
            ccEvWait* eos = (ccEvWait*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                i = 0;
                while (i++ <= eos->count) {
                    ccBreathThread(1);
                }
            }
            break;
        }
        case 0x7: {
            if (lv > 1) {
                msgNum = 0;
                msgSelect = 0;
            }
            break;
        }
        case 0x6:
        case 0x8:
        case 0x9: {
            const auto* instruction = reinterpret_cast<const ccEvMessage*>(eot);
            const int number = instruction->msg;
            eot++;
            if (lv <= 1) {
                break;
            }

            const auto* messages = EventMessages(grp);
            if (!messages || number < 0 || !messages[number].str) {
                break;
            }

            const auto& text = messages[number];
            const int message_mode = text.emode & 0xff;
            const bool dialogue = tag == 0x6;
            const bool instant = tag == 0x9;
            auto open = [&](ccMessage& message) {
                if (dialogue) {
                    message.Change(&text, text.name, grp, number);
                }
                else {
                    const char* lines[3];
                    for (int index = 0; index < 3; index++) {
                        const char* line = ccKanjiStrSeparate(text.str, index);
                        lines[index] = *line ? line : nullptr;
                    }
                    message.ChangeInfo(lines[0], lines[1], lines[2], nullptr, grp, number);
                    if (instant) {
                        message.windowStatus = 0;
                        message.windowAlpha = 0;
                    }
                }
            };

            if (eventMng->enablePhase < 4) {
                const int answer = Show_Standalone_Message(open, dialogue ? 15 : 8);
                if (dialogue && message_mode == 3) {
                    msgNum = number;
                    msgSelect = answer;
                }
                break;
            }

            const int status = game->GetStatus();
            const bool desktop = status == 2 || status == 3;
            if (!Wait_For_Event_Menu(desktop, dialogue) || !ccMsg) {
                // Consume the rest of the event without applying it.
                lv = 0;
                fset = 0;
                break;
            }
            auto* message = ccMsg;
            auto* desktop_menu = dtMenu;
            open(*message);
            ccBreathThread(instant ? 10 : 5);

            int answer = 0;
            while (ccMsg == message && (!desktop || dtMenu == desktop_menu)) {
                answer = message->Check();
                if (answer) {
                    break;
                }
                if (!desktop && dialogue && message_mode == 3) {
                    PC_StoryAnswerWait(message, grp, number);
                }
                ccBreathThread(1);
            }
            if (!answer) {
                lv = 0;
                fset = 0;
                break;
            }

            if (!dialogue) {
                if (!desktop || message_mode == 0) {
                    message->Close();
                }
                if (desktop && message_mode == 0 && dtMenu == desktop_menu) {
                    desktop_menu->externFlag = 1;
                }
                ccBreathThread(10);
            }
            else {
                if (!desktop && message_mode == 3) {
                    PC_StoryAnswered(grp, number, answer);
                    msgNum = number;
                    msgSelect = answer;
                }
                if (message_mode == 0 || (!desktop && message_mode == 3)) {
                    if (desktop && dtMenu == desktop_menu) {
                        desktop_menu->externFlag = 1;
                    }
                    ccBreathThread(10);
                }
                ccBreathThread(1);
            }
            break;
        }
        case 0xa: {
            ccEvStream* eos = (ccEvStream*)eot;

            eot = (signed short*)(eos + 1);
            s_pc_scene_seen = 1;
            if (lv > 1) {
                if (game->GetStatus() == 5 && game->GetArea() == game->GetAreaPrev()) {
                    switch (game->GetArea()) {
                    case 0:
                        ccSetFileListTownDel();
                        break;
                    case 1:
                        fieldSel();
                        ccSetFileListFieldDel();
                        break;
                    case 2:
                        dungeonSel();
                        ccSetFileListDungeonDel();
                        break;
                    }

                    ccFileExistCheck(0);
                }

                PC_StoryScene(); // a realtime cutscene: the party plays it too, starting now
                ccEventStream(eos->num, 1);
                if (game->GetStatus() == 5) {
                    if (game->GetArea() == game->GetAreaPrev()) {
                        switch (game->GetArea()) {
                        case 0:
                            ccSetFileListTown();
                            break;
                        case 1:
                            fieldSel();
                            ccSetFileListField();
                            break;
                        case 2:
                            dungeonSel();
                            ccSetFileListDungeon();
                            break;
                        }

                        ccFileExistCheck(0);
                    }
                }
            }
            break;
        }
        case 0xb: {
            ccEvEntry* eos = (ccEvEntry*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                if (AddEntry(eos) == -1) {
                    CC_HALT()
                }
            }
            break;
        }
        case 0xc: {
            ccEvEntryMc* eos = (ccEvEntryMc*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                if (AddEntryMc(eos) == -1) {
                    CC_HALT()
                }
            }
            break;
        }
        case 0xd: {
            ccEvTarget* eos = (ccEvTarget*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                if (eos->type == 2) {
                    for (i = 0; i < 3; i++) {
                        if (eos->code == ccPartyManager.GetMemberID(i)) {
                            ccPartyManager.DelMember(i);
                            break;
                        }
                    }

                    for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                        if (eos->code == ccSpcManager.registry[i].id) { // never a stand-in's body (EvRegistryId)
                            ccSpcManager.DelSpc(i);
                        }
                    }
                }
                else if (eos->type == 6 || eos->type == 5) {
                    ccEntryObj* ch = GetEnemy(eos->code);

                    if (ch) {
                        g_entCtrl->deleteEnemy(ch);
                    }
                }
                else if (eos->type == -1) {
                    g_entCtrl->deleteAllObject();
                }
            }
            break;
        }
        case 0xe: {
            ccEvOperate* eos = (ccEvOperate*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                AddOperate(eos->num, eos->except, 0);
            }
            break;
        }
        case 0xf: {
            ccEvOperate* eos = (ccEvOperate*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                DelOperate(eos->num, eos->except, 0);
            }
            break;
        }
        case 0xa5: {
            ccEvOperate* eos = (ccEvOperate*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                AddOperate(eos->num, eos->except, 1);
            }
            break;
        }
        case 0xa6: {
            ccEvOperate* eos = (ccEvOperate*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                DelOperate(eos->num, eos->except, 1);
            }
            break;
        }
        case 0x10: {
            ccEvTarget* eos = (ccEvTarget*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                AddTarget(eos);
            }
            break;
        }
        case 0x11: {
            ccEvTarget* eos = (ccEvTarget*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                DelTarget(eos);
            }
            break;
        }
        case 0x12: {
            s_pc_scene_seen = 1;
            if (lv > 1) {
                MenuBan();
            }
            break;
        }
        case 0x13: {
            if (lv > 1) {
                MenuClr();
            }
            break;
        }
        case 0x14: {
            ccEvAreaCode* eos = (ccEvAreaCode*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                if (evPartySize && eos->except == 0) { // closed for the party's size: a solo area (port/game/net_story.cpp)
                    PC_StorySoloArea(eos->code, evPartySize == 2 ? evPartyMember : -1);
                }
                AddAreaCode(eos);
            }
            break;
        }
        case 0x15: {
            ccEvAreaCode* eos = (ccEvAreaCode*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                DelAreaCode(eos);
            }
            break;
        }
        case 0x66: {
            ccEvDtList* eos = (ccEvDtList*)eot;

            eot = (signed short*)(eos + 1);
            if (lv >= 1) {
                if (WallOn(saveData, eos->num) == 0) {
                    SetWallFlag(saveData, eos->num);
                }
            }
            break;
        }
        case 0x67: {
            ccEvDtList* eos = (ccEvDtList*)eot;

            eot = (signed short*)(eos + 1);
            if (lv >= 1) {
                if (BgmOn(saveData, eos->num) == 0) {
                    SetBgmFlag(saveData, eos->num);
                }
            }
            break;
        }
        case 0x68: {
            ccEvBbs* eos = (ccEvBbs*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                if (!GetBbs(saveData, eos->thread, eos->msg)) {
                    ccSetBbsState(saveData, eos->thread, eos->msg, 1);
                }
            }
            else if (lv > 0) {
                SetBbs3(saveData, 3, eos->thread, eos->msg);
            }
            break;
        }
        case 0x69: {
            ccEvBbs* eos = (ccEvBbs*)eot;

            eot = (signed short*)(eos + 1);
            if (lv >= 1) {
                ClearBbs(saveData, eos->thread, eos->msg);
            }
            break;
        }
        case 0x6a: {
            ccEvBbs* eos = (ccEvBbs*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                if (!GetBbs(saveData, eos->thread, eos->msg)) {
                    ccSetBbsState(saveData, eos->thread, eos->msg, 7);
                }
            }
            else if (lv > 0) {
                SetBbs3(saveData, 3, eos->thread, eos->msg);
            }
            break;
        }
        case 0x6b: {
            ccEvMail* eos = (ccEvMail*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                int msg = eos->msg;
                if (!saveData->GetMailStatus(msg)) {
                    saveData->NewMail(eos->msg);
                }
            }
            else if (lv > 0) {
                saveData->ReadNewMail(eos->msg);
            }
            break;
        }
        case 0x6c: {
            ccEvMail* eos = (ccEvMail*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                int msg = eos->msg;
                if (!saveData->GetMailStatus(msg)) {
                    int vol = (grp / 50) / 2;

                    if (saveData->clearFlag <= vol) {
                        saveData->NewMail(eos->msg);
                    }
                }
            }
            else if (lv > 0) {
                int vol = (grp / 50) / 2;

                if (SaveOf()->clearFlag <= vol) {
                    SaveOf()->ReadNewMail(eos->msg);
                }
            }
            break;
        }
        case 0x6d: {
            ccEvMailMemSave* eos = (ccEvMailMemSave*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                int msg = eos->msg;
                if (!saveData->GetMailStatus(msg) && (CheckPartyMemberSave(saveData, eos->code))) {
                    saveData->NewMail(eos->msg);
                }
            }
            else if (lv > 0 && (CheckPartyMemberSave(saveData, eos->code))) {
                saveData->ReadNewMail(eos->msg);
            }
            break;
        }
        case 0x6e: {
            ccEvMail* eos = (ccEvMail*)eot;

            eot = (signed short*)(eos + 1);
            if (lv >= 1) {
                saveData->SetMailStatus(eos->msg, 0);
            }
            break;
        }
        case 0x6f: {
            ccEvNews* eos = (ccEvNews*)eot;

            eot = (signed short*)(eos + 1);
            if (lv >= 1) {
                if (!GetWebnews(saveData, eos->news)) {
                    SetNewsState(saveData, eos->news, 1);
                }
            }
            break;
        }
        case 0x70: {
            ccEvNews* eos = (ccEvNews*)eot;

            eot = (signed short*)(eos + 1);
            if (lv >= 1) {
                SetNewsState(saveData, eos->news, 0);
            }
            break;
        }
        case 0x16: {
            ccEvCamSetVpPos* eos = (ccEvCamSetVpPos*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 0;
                cam.vpRate = 0.0f;
                cam.vpTarget[0] = 10.0f * eos->p0;
                cam.vpTarget[1] = 10.0f * eos->p1;
                cam.vpTarget[2] = 10.0f * eos->p2;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x17: {
            ccEvCamSetVpChar* eos = (ccEvCamSetVpChar*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 0;
                cam.vpRate = 0.0f;
                ccChar* ch;
                int t = 1 << eos->type;
                if (t & 4) {
                    ch = GetSpc(eos->code);
                }
                else if (t & 0x18) {
                    ch = GetNpc(eos->code);
                }
                else if (t & 0x60) {
                    ch = GetEnemy(eos->code);
                }
                else {
                    ch = ccCheckTargetTypeId(t, eos->code);
                }

                if (!ch) {
                    ch = ccPartyManager.GetMemberChar(0);
                }

                sceVu0CopyVector(cam.vpTarget, ch->pos);
                cam.vpTarget[2] += 10.0f * eos->height;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x18: {
            ccEvCamSetVpChar* eos = (ccEvCamSetVpChar*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 1;
                cam.vpRate = 0.0f;
                cam.charType = eos->type;
                cam.charID = eos->code;
                cam.height = 10.0f * eos->height;
                ccChar* ch;
                int t = 1 << eos->type;
                if (t & 4) {
                    ch = GetSpc(eos->code);
                }
                else if (t & 0x18) {
                    ch = GetNpc(eos->code);
                }
                else if (t & 0x60) {
                    ch = GetEnemy(eos->code);
                }
                else {
                    ch = ccCheckTargetTypeId(t, eos->code);
                }

                if (!ch) {
                    ch = ccPartyManager.GetMemberChar(0);
                }

                sceVu0CopyVector(cam.vpTarget, ch->pos);
                cam.vpTarget[2] += 10.0f * eos->height;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x19: {
            ccEvCamSetVpMarker* eos = (ccEvCamSetVpMarker*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 0;
                cam.vpRate = 0.0f;
                switch (game->GetArea()) {
                case 0: {
                    ccDummyPosRotChunk* dmy = EventMarker(markerEvTbl[eos->marker]);

                    sceVu0CopyVector(cam.vpTarget, dmy->pos);
                    break;
                }
                case 1:
                case 2:
                    for (int i = 0; i < std::ssize(evPos); i++) {
                        ccEvPos* ep = this->GetEvPos(i);

                        if (ep->posnum == eos->marker) {
                            sceVu0CopyVector(cam.vpTarget, ep->pos);
                            break;
                        }
                    }
                    break;
                }

                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x1a: {
            ccEvCamSetVpPos* eos = (ccEvCamSetVpPos*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 0;
                cam.vpRate = 0.0f;
                sceVu0FVECTOR pos;

                pos[0] = 10.0f * eos->p0;
                pos[1] = 10.0f * eos->p1;
                pos[2] = 10.0f * eos->p2;
                sceVu0SubVector(pos, pos, cam.vpTarget);
                pos[0] /= 2.0f;
                pos[1] /= 2.0f;
                pos[2] /= 2.0f;
                sceVu0AddVector(cam.vpTarget, cam.vpTarget, pos);
                cam.vpTarget[3] = 1.0f;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x1b: {
            ccEvCamSetVpChar* eos = (ccEvCamSetVpChar*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 0;
                cam.vpRate = 0.0f;
                sceVu0FVECTOR pos;
                ccChar* ch;
                int t = 1 << eos->type;
                if (t & 4) {
                    ch = GetSpc(eos->code);
                }
                else if (t & 0x18) {
                    ch = GetNpc(eos->code);
                }
                else if (t & 0x60) {
                    ch = GetEnemy(eos->code);
                }
                else {
                    ch = ccCheckTargetTypeId(t, eos->code);
                }

                if (!ch) {
                    ch = ccPartyManager.GetMemberChar(0);
                }

                sceVu0CopyVector(pos, ch->pos);
                pos[2] += 10.0f * eos->height;
                sceVu0SubVector(pos, pos, cam.vpTarget);
                pos[0] /= 2.0f;
                pos[1] /= 2.0f;
                pos[2] /= 2.0f;
                sceVu0AddVector(cam.vpTarget, cam.vpTarget, pos);
                cam.vpTarget[3] = 1.0f;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x1c: {
            ccEvCamSetVpMarker* eos = (ccEvCamSetVpMarker*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 0;
                cam.vpRate = 0.0f;
                sceVu0FVECTOR pos;

                switch (game->GetArea()) {
                case 0: {
                    ccDummyPosRotChunk* dmy = EventMarker(markerEvTbl[eos->marker]);

                    sceVu0CopyVector(pos, dmy->pos);
                    break;
                }
                case 1:
                case 2:
                    for (int i = 0; i < std::ssize(evPos); i++) {
                        ccEvPos* ep = this->GetEvPos(i);

                        if (ep->posnum == eos->marker) {
                            sceVu0CopyVector(pos, ep->pos);
                            break;
                        }
                    }
                    break;
                }

                sceVu0SubVector(pos, pos, cam.vpTarget);
                pos[0] /= 2.0f;
                pos[1] /= 2.0f;
                pos[2] /= 2.0f;
                sceVu0AddVector(cam.vpTarget, cam.vpTarget, pos);
                cam.vpTarget[3] = 1.0f;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x1d: {
            ccEvCamChgVpPos* eos = (ccEvCamChgVpPos*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 0;
                cam.vpRate = eos->rate;
                cam.vpTarget[0] = 10.0f * eos->p0;
                cam.vpTarget[1] = 10.0f * eos->p1;
                cam.vpTarget[2] = 10.0f * eos->p2;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x1e: {
            ccEvCamChgVpChar* eos = (ccEvCamChgVpChar*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 0;
                cam.vpRate = eos->rate;
                ccChar* ch;
                int t = 1 << eos->type;
                if (t & 4) {
                    ch = GetSpc(eos->code);
                }
                else if (t & 0x18) {
                    ch = GetNpc(eos->code);
                }
                else if (t & 0x60) {
                    ch = GetEnemy(eos->code);
                }
                else {
                    ch = ccCheckTargetTypeId(t, eos->code);
                }

                if (!ch) {
                    ch = ccPartyManager.GetMemberChar(0);
                }

                sceVu0CopyVector(cam.vpTarget, ch->pos);
                cam.vpTarget[2] += 10.0f * eos->height;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x1f: {
            ccEvCamChgVpChar* eos = (ccEvCamChgVpChar*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 1;
                cam.vpRate = eos->rate;
                cam.charType = eos->type;
                cam.charID = eos->code;
                cam.height = 10.0f * eos->height;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x20: {
            ccEvCamChgVpMarker* eos = (ccEvCamChgVpMarker*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.vpCtrl = 0;
                cam.vpRate = eos->rate;
                switch (game->GetArea()) {
                case 0: {
                    ccDummyPosRotChunk* dmy = EventMarker(markerEvTbl[eos->marker]);

                    sceVu0CopyVector(cam.vpTarget, dmy->pos);
                    break;
                }
                case 1:
                case 2:
                    for (int i = 0; i < std::ssize(evPos); i++) {
                        ccEvPos* ep = this->GetEvPos(i);

                        if (ep->posnum == eos->marker) {
                            sceVu0CopyVector(cam.vpTarget, ep->pos);
                            break;
                        }
                    }
                    break;
                }

                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x21: {
            ccEvCamSetCp* eos = (ccEvCamSetCp*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.cpCtrl = 2;
                cam.cpRate = 0.0f;
                cam.rotTarget[0] = eos->rot[0];
                cam.rotTarget[1] = eos->rot[1];
                cam.distTarget = 10.0f * eos->dist;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x22: {
            ccEvCamChgCp* eos = (ccEvCamChgCp*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.cpCtrl = 2;
                cam.cpRate = eos->rate;
                cam.rotTarget[0] = eos->rot[0];
                cam.rotTarget[1] = eos->rot[1];
                cam.distTarget = 10.0f * eos->dist;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x23: {
            ccEvCamChgCp* eos = (ccEvCamChgCp*)eot;

            eot = (signed short*)(eos + 1);
            if (lv > 1) {
                cam.cpCtrl = 3;
                cam.cpRate = DEG2RAD(eos->rate);
                cam.rotTarget[0] = eos->rot[0];
                cam.rotTarget[1] = eos->rot[1];
                cam.pcOrbitFrac = 0.0f;
                cam.distTarget = 10.0f * eos->dist;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x24: {
            if (lv > 1) {
                cam.cpCtrl = 4;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }
            }
            break;
        }
        case 0x25: {
            if (lv > 1) {
                ccEvMsgData* sm;
                ccMsgData m{};

                sm = EventMessages(grp);
                if (camCtrlType) {
                    sm += 55;
                }
                else {
                    sm += 7;
                }

                m.emode = sm->emode;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(sm->str, 0);
                m.str[2] = ccKanjiStrSeparate(sm->str, 1);
                m.str[3] = ccKanjiStrSeparate(sm->str, 2);
                if (camCtrlType) {
                    ccMsg->Open(&m, sm->GetName(), 3, 55);
                }
                else {
                    ccMsg->Open(&m, sm->GetName(), 3, 7);
                }

                cam.cpCtrl = 5;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }

                int i = 0;
                PC_MouseCameraLesson(0, 1);
                int step = PC_StoryStep(grp, ev, 0x25); // (the camera lesson: the player's, net_story.cpp)
                while (i < 150) {
                    if (ccTestBootActive()) { // test boots answer the camera prompts, as they do messages
                        i++;
                    }
                    else if (camCtrlType) {
                        if (ccSys->pad[0].direct & 12) {
                            i++;
                        }
                    }
                    else if (ccSys->pad[0].powR >= 32) {
                        i++;
                    }
                    i += PC_MouseCameraLesson(0, 0); // (turning with the mouse, as L1/R1 or the stick: issue #10)

                    ccBreathThread(1);
                }
                PC_StoryStepDone(step);

                ccEvVoiceStop();
                ccMsg->Close();
            }
            break;
        }
        case 0x26: {
            if (lv > 1) {
                ccEvMsgData* sm;
                ccMsgData m{};

                sm = EventMessages(grp);
                if (camCtrlType) {
                    sm += 56;
                }
                else {
                    sm += 9;
                }

                m.emode = sm->emode;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(sm->str, 0);
                m.str[2] = ccKanjiStrSeparate(sm->str, 1);
                m.str[3] = ccKanjiStrSeparate(sm->str, 2);
                if (camCtrlType) {
                    ccMsg->Open(&m, sm->GetName(), 3, 56);
                }
                else {
                    ccMsg->Open(&m, sm->GetName(), 3, 9);
                }

                cam.cpCtrl = 6;
                if (!camTscb) {
                    camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                }

                int i = 0;
                PC_MouseCameraLesson(1, 1);
                int step = PC_StoryStep(grp, ev, 0x26);
                while (i < 150) {
                    if (ccTestBootActive()) {
                        i++;
                    }
                    else if (camCtrlType) {
                        if (ccSys->pad[0].powR >= 32) {
                            i++;
                        }
                    }
                    else if (ccSys->pad[0].direct & 10) {
                        i++;
                    }
                    i += PC_MouseCameraLesson(1, 0); // (zooming with the wheel, as the stick or L2/R2: issue #10)

                    ccBreathThread(1);
                }
                PC_StoryStepDone(step);

                ccEvVoiceStop();
                ccMsg->Close();
            }
            break;
        }
        case 0x27: {
            if (lv > 1) {
                ccEvMsgData* sm;
                ccMsgData m{};

                sm = EventMessages(grp);
                if (camCtrlType) {
                    sm += 57;
                }
                else {
                    sm += 11;
                }

                m.emode = sm->emode;
                m.str[0] = 0;
                m.str[1] = ccKanjiStrSeparate(sm->str, 0);
                m.str[2] = ccKanjiStrSeparate(sm->str, 1);
                m.str[3] = ccKanjiStrSeparate(sm->str, 2);
                if (camCtrlType) {
                    ccMsg->Open(&m, sm->GetName(), 3, 57);
                }
                else {
                    ccMsg->Open(&m, sm->GetName(), 3, 11);
                }

                int step = PC_StoryStep(grp, ev, 0x27);
                PC_MouseCameraReset(1);
                for (;;) {
                    if (camCtrlType) {
                        i = 2;
                    }
                    else {
                        i = 4;
                    }
                    if ((PC_PadFixedPush(0) & i) || PC_MouseCameraReset(0) || ccTestBootActive()) { // (the mouse camera's reset: issue #10)
                        PC_StoryStepDone(step);
                        cam.cpCtrl = 7;
                        if (!camTscb) {
                            camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
                        }
                        break;
                    }

                    ccBreathThread(1);
                }

                ccBreathThread(45);
                ccEvVoiceStop();
                ccMsg->Close();
            }
        } break;
    case 0x30: {
        ccEvCamera* eos = (ccEvCamera*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            cam.vpCtrl = 1;
            cam.vpRate = 0.0f;
            cam.charType = eos->type;
            cam.charID = eos->code;
            cam.height = 10.0f * eos->height;
            ccChar* ch;
            int t = 1 << eos->type;
            if (t & 4) {
                ch = GetSpc(eos->code);
            }
            else if (t & 0x18) {
                ch = GetNpc(eos->code);
            }
            else if (t & 0x60) {
                ch = GetEnemy(eos->code);
            }
            else {
                ch = ccCheckTargetTypeId(t, eos->code);
            }

            if (!ch) {
                ch = ccPartyManager.GetMemberChar(0);
            }

            sceVu0CopyVector(cam.vpTarget, ch->pos);
            cam.vpTarget[2] += 10.0f * eos->height;
            cam.cpCtrl = 2;
            cam.cpRate = 0.0f;
            cam.rotTarget[0] = eos->rot[0];
            cam.rotTarget[1] = eos->rot[1];
            cam.distTarget = 10.0f * eos->dist;
            if (!camTscb) {
                camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
            }
        }
        break;
    }
    case 0x28: {
        ccEvCamz* lzp;
        sceVu0FVECTOR lvec;
        ccEvCamzSet* eos = (ccEvCamzSet*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            lzp = &cam.zcam[0];
            lzp->ctrlType = 8;
            lzp->spdType = 0;
            lzp->rate = 0.0f;
            lzp->cnt = 0.0f;
            lvec[0] = 10.0f * eos->v0;
            lvec[1] = 10.0f * eos->v1;
            lvec[2] = 10.0f * eos->v2;
            lvec[3] = 1.0f;
            sceVu0CopyVector(lzp->target, lvec);
            cam.vpCtrl = 8;
            cam.vpRate = 0.0f;
            sceVu0CopyVector(cam.vpTarget, lvec);
            lzp = &cam.zcam[1];
            lzp->ctrlType = 8;
            lzp->spdType = 0;
            lzp->rate = 0.0f;
            lzp->cnt = 0.0f;
            lvec[0] = 10.0f * eos->c0;
            lvec[1] = 10.0f * eos->c1;
            lvec[2] = 10.0f * eos->c2;
            lvec[3] = 1.0f;
            sceVu0CopyVector(lzp->target, lvec);
            cam.cpCtrl = 8;
            cam.cpRate = 0.0f;
            if (!camTscb) {
                camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
            }
        }
        break;
    }
    case 0x29: {
        ccEvCamz* lzp;
        sceVu0FVECTOR lvec;
        ccEvCamzChg* eos = (ccEvCamzChg*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            lzp = &cam.zcam[0];
            lzp->ctrlType = 8;
            lzp->rate = eos->vpRate;
            lzp->cnt = 0.0f;
            lvec[0] = 10.0f * eos->v0;
            lvec[1] = 10.0f * eos->v1;
            lvec[2] = 10.0f * eos->v2;
            lvec[3] = 1.0f;
            sceVu0CopyVector(lzp->target, lvec);
            sceVu0CopyVector(lzp->start, cam.vp);
            sceVu0CopyVector(lzp->now, cam.vp);
            cam.vpCtrl = 8;
            cam.vpRate = eos->vpRate;
            sceVu0CopyVector(cam.vpTarget, lvec);
            lzp = &cam.zcam[1];
            lzp->ctrlType = 8;
            lzp->rate = eos->cpRate;
            lzp->cnt = 0.0f;
            lvec[0] = 10.0f * eos->c0;
            lvec[1] = 10.0f * eos->c1;
            lvec[2] = 10.0f * eos->c2;
            lvec[3] = 1.0f;
            sceVu0CopyVector(lzp->target, lvec);
            sceVu0CopyVector(lzp->start, cam.cp);
            sceVu0CopyVector(lzp->now, cam.cp);
            cam.cpCtrl = 8;
            cam.vpRate = eos->cpRate;
            if (!camTscb) {
                camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
            }
        }
        break;
    }
    case 0x2a: {
        ccEvCamz* lzp;
        ccEvCamzType* eos = (ccEvCamzType*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            lzp = &cam.zcam[0];
            lzp->spdType = eos->vsType;
            lzp = &cam.zcam[1];
            lzp->spdType = eos->csType;
        }
        break;
    }
    case 0x2b: {
        ccEvCamz* lzp;
        sceVu0FVECTOR lvec;
        ccEvCamzInpSet* eos = (ccEvCamzInpSet*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->num > 16) {
                eos->num = 16;
            }

            lzp = &cam.zcam[0];
            lvec[0] = 10.0f * eos->v0;
            lvec[1] = 10.0f * eos->v1;
            lvec[2] = 10.0f * eos->v2;
            lvec[3] = 1.0f;
            sceVu0CopyVector(lzp->inpPos[eos->num], lvec);
            lzp = &cam.zcam[1];
            lvec[0] = 10.0f * eos->c0;
            lvec[1] = 10.0f * eos->c1;
            lvec[2] = 10.0f * eos->c2;
            lvec[3] = 1.0f;
            sceVu0CopyVector(lzp->inpPos[eos->num], lvec);
        }
        break;
    }
    case 0x2c: {
        ccEvCamz* lzp;
        ccEvCamzInpChg* eos = (ccEvCamzInpChg*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->num > 16) {
                eos->num = 16;
            }

            lzp = &cam.zcam[0];
            lzp->ctrlType = 9;
            lzp->inpNum = eos->num;
            lzp->inpAlpha = eos->alpha / 10.0f;
            lzp->rate = eos->vpRate;
            lzp->cnt = 0.0f;
            cam.vpCtrl = 9;
            cam.vpRate = eos->vpRate;
            lzp = &cam.zcam[1];
            lzp->ctrlType = 9;
            lzp->inpNum = eos->num;
            lzp->inpAlpha = eos->alpha / 10.0f;
            lzp->rate = eos->cpRate;
            lzp->cnt = 0.0f;
            cam.cpCtrl = 9;
            cam.vpRate = eos->cpRate;
            if (!camTscb) {
                camTscb = ccStartThread(ccThCameraExecute, 33, 0x800);
            }
        }
        break;
    }
    case 0x2d: {
        ccChar* ch = 0;
        ccEntryParam param;
        ccEvRadiator* eos = (ccEvRadiator*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->type) {
                int t = 1 << eos->type;

                if (t & 4) {
                    ch = GetSpc(eos->code);
                }
                else if (t & 0x18) {
                    ch = GetNpc(eos->code);
                }
                else if (t & 0x60) {
                    ch = GetEnemy(eos->code);
                }
                else {
                    ch = ccCheckTargetTypeId(t, eos->code);
                }
            }
            else {
                ch = 0;
            }

            param = {};
            param.pos[0] = 10.0f * eos->px;
            param.pos[1] = 10.0f * eos->py;
            param.pos[2] = 10.0f * eos->pz;
            param.dirc[0] = 0.0f;
            param.dirc[1] = DEG2RAD(eos->dy);
            param.dirc[2] = DEG2RAD(eos->dz);
            param.type = 1;
            param.id = 19;
            param.area = game->GetArea();
            param.floor = game->GetFloor();
            param.block = game->GetBlock();
            param.entRoot = 0;
            param.param[2] = eos->rtype;
            param.radiatorTarget = ch;
            switch (game->GetArea()) {
            case 0:
                param.areaNum = game->GetTown();
                break;
            case 1:
                param.areaNum = game->GetField();
                break;
            case 2:
                param.areaNum = game->GetDungeon();
                break;
            }

            g_entCtrl->entryObject(&param, 1);
        }
        break;
    }
    case 0x2e: {
        ccEvBossSmoke* eos = (ccEvBossSmoke*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccEntryParam param;
            ccEntryObj* lobj = g_entCtrl->gimHead;
            int i;

            for (i = 0; i < g_entCtrl->gimNum; i++) {
                if (lobj->entParam.id == 19) {
                    goto found;
                }

                lobj = lobj->next;
            }

            param = {};
            param.pos[0] = 10.0f * eos->px;
            param.pos[1] = 10.0f * eos->py;
            param.pos[2] = 10.0f * eos->pz;
            param.dirc[0] = 0.0f;
            param.dirc[1] = 0.0f;
            param.dirc[2] = 0.0f;
            param.type = 1;
            param.id = 19;
            param.area = 2;
            param.floor = eos->floor;
            param.block = eos->block;
            param.entRoot = 0;
            param.areaNum = game->GetDungeon();
            g_entCtrl->entryObject(&param, 1);
        }
    found:
        break;
    }
    case 0x2f: {
        if (lv > 1) {
            ccEntryObj* lobj = g_entCtrl->gimHead;

            for (int i = 0; i < g_entCtrl->gimNum; i++) {
                if (lobj->entParam.id == 19) {
                    g_entCtrl->deleteGimmick(lobj);
                }

                lobj = lobj->next;
            }
        }
        break;
    }
    case 0x31: {
        if (lv > 1) {
            changeCamera(1);
            camResetFlag = 0;
            if (camTscb) {
                ccDeleteThread(camTscb);
                camTscb = 0;
            }
        }
        break;
    }
    case 0x32: {
        if (lv > 1) {
            changeCamera(normalCamID);
            camResetFlag = 0;
            cameraSoftReset();
            if (camTscb) {
                ccDeleteThread(camTscb);
                camTscb = 0;
            }
        }
        break;
    }
    case 0x33: {
        ccEvPcAct* eos = (ccEvPcAct*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->code == 29 || eos->code == 158) {
                ccMerchan* ch = (ccMerchan*)GetNpc(eos->code);

                if (ch) {
                    ch->actNum = eos->param;
                    ch->actProcess = 0;
                }
            }
            else {
                ccRtownPC* ch = (ccRtownPC*)GetNpc(eos->code);

                if (ch) {
                    ch->evActNum = eos->param;
                    ch->evActProcess = 0;
                }
            }
        }
        break;
    }
    case 0x34: {
        ccEvPcMovePos* eos = (ccEvPcMovePos*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->code != 29 && eos->code != 158) {
                ccRtownPC* ch = (ccRtownPC*)GetNpc(eos->code);

                if (ch) {
                    ch->evActNum = -1;
                    ch->evActProcess = 0;
                    sceVu0FVECTOR pos;

                    pos[0] = 10.0f * eos->p0;
                    pos[1] = 10.0f * eos->p1;
                    pos[2] = 10.0f * eos->p2;
                    pos[3] = 1.0f;
                    sceVu0CopyVector(ch->evNextPos, pos);
                }
            }
        }
        break;
    }
    case 0x35: {
        ccEvPcMoveRD* eos = (ccEvPcMoveRD*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->code != 29 && eos->code != 158) {
                ccRtownPC* ch = (ccRtownPC*)GetNpc(eos->code);

                if (ch) {
                    ch->evActNum = -1;
                    ch->evActProcess = 0;
                    sceVu0FVECTOR pos;

                    sceVu0CopyVector(pos, ch->pos);
                    float rot = DEG2RAD(eos->rot);
                    float dist = 10.0f * eos->dist;
                    pos[0] += dist * sinf(rot);
                    pos[1] -= dist * cosf(rot);
                    sceVu0CopyVector(ch->evNextPos, pos);
                }
            }
        }
        break;
    }
    case 0x36: {
        ccEvPcMoveMarker* eos = (ccEvPcMoveMarker*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->code != 29 && eos->code != 158) {
                ccRtownPC* ch = (ccRtownPC*)GetNpc(eos->code);

                if (ch) {
                    ch->evActNum = -1;
                    ch->evActProcess = 0;
                    sceVu0FVECTOR pos;

                    switch (game->GetArea()) {
                    case 0: {
                        ccDummyPosRotChunk* dmy = EventMarker(markerEvTbl[eos->marker]);

                        sceVu0CopyVector(pos, dmy->pos);
                        break;
                    }
                    case 1:
                    case 2:
                        for (int i = 0; i < std::ssize(evPos); i++) {
                            ccEvPos* ep = this->GetEvPos(i);

                            if (ep->posnum == eos->marker) {
                                sceVu0CopyVector(pos, ep->pos);
                                break;
                            }
                        }
                        break;
                    }

                    pos[3] = 1.0f;
                    sceVu0CopyVector(ch->evNextPos, pos);
                }
            }
        }
        break;
    }
    case 0x37: {
        ccEvPcMoveChar* eos = (ccEvPcMoveChar*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->code != 29 && eos->code != 158) {
                ccRtownPC* ch = (ccRtownPC*)GetNpc(eos->code);

                if (ch) {
                    ch->evActNum = -1;
                    ch->evActProcess = 0;
                    ccChar* tch = 0;
                    int t = 1 << eos->typet;
                    if (t & 4) {
                        tch = GetSpc(eos->codet);
                    }
                    else if (t & 0x18) {
                        tch = GetNpc(eos->codet);
                    }
                    else if (t & 0x60) {
                        tch = GetEnemy(eos->codet);
                    }

                    if (tch) {
                        sceVu0FVECTOR post;

                        sceVu0CopyVector(post, tch->pos);
                        float rot = DEG2RAD(eos->rot);
                        float dist = 10.0f * eos->dist;
                        post[0] += dist * sinf(rot);
                        post[1] -= dist * cosf(rot);
                        sceVu0CopyVector(ch->evNextPos, post);
                    }
                }
            }
        }
        break;
    }
    case 0x3c: {
        ccEvPcAct* eos = (ccEvPcAct*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch = 0;

            if (eos->code >= 0) {
                for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                    if (RegistryIDOf(&ccSpcManager, i) == eos->code) {
                        ch = RegistryCharOf(&ccSpcManager, i);
                        break;
                    }
                }

                if (ch) {
                    switch (eos->param) {
                    case 0:
                        ClearManualSW(ch->ai);
                        break;
                    case 1:
                        if (ch->GetBaseParam()->id == 0) {
                            ch->ManualModeAI(1);
                        }
                        else {
                            ClearManualSW(ch->ai);
                        }
                        break;
                    case 2:
                    case 8:
                        ch->ManualModeAI(1);
                        ch->ai->SetRemoteCmd(0);
                        break;
                    case 3:
                        ch->ManualModeAI(1);
                        ch->ai->SetRemoteCmd(3);
                        break;
                    case 4:
                        ch->ManualModeAI(1);
                        ch->ai->SetRemoteCmd(4);
                        break;
                    case 5:
                        ch->ManualModeAI(1);
                        ch->ai->SetRemoteCmd(5);
                        break;
                    case 6:
                        ch->ManualModeAI(1);
                        ch->ai->SetRemoteCmd(6);
                        break;
                    case 7:
                        ch->ManualModeAI(1);
                        ch->ai->SetRemoteCmd(7);
                        break;
                    }

                    switch (eos->param) {
                    case 1:
                    case 8:
                        ch->noDeathFlag = 1;
                        ccEntryCmnd(ch);
                        break;
                    case 5:
                        ch->noDeathFlag = 1;
                        break;
                    default:
                        ch->noDeathFlag = 0;
                        break;
                    }
                }
            }
            else if (eos->code == -3) {
                for (int j = 0; j < 3; j++) {
                    int code = ccPartyManager.GetMemberID(j);

                    if (code >= 0) {
                        for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                            if (code == ccSpcManager.registry[i].id) {
                                ch = ccSpcManager.registry[i].charPtr;
                                if (ch) {
                                    switch (eos->param) {
                                    case 0:
                                    case 1:
                                        ClearManualSW(ch->ai);
                                        break;
                                    case 2:
                                    case 8:
                                        ch->ManualModeAI(1);
                                        ch->ai->SetRemoteCmd(0);
                                        break;
                                    case 3:
                                        ch->ManualModeAI(1);
                                        ch->ai->SetRemoteCmd(3);
                                        break;
                                    case 4:
                                        ch->ManualModeAI(1);
                                        ch->ai->SetRemoteCmd(4);
                                        break;
                                    case 5:
                                        ch->ManualModeAI(1);
                                        ch->ai->SetRemoteCmd(5);
                                        break;
                                    case 6:
                                        ch->ManualModeAI(1);
                                        ch->ai->SetRemoteCmd(6);
                                        break;
                                    case 7:
                                        ch->ManualModeAI(1);
                                        ch->ai->SetRemoteCmd(7);
                                        break;
                                    }

                                    switch (eos->param) {
                                    case 1:
                                    case 8:
                                        ch->noDeathFlag = 1;
                                        ccEntryCmnd(ch);
                                        break;
                                    case 5:
                                        ch->noDeathFlag = 1;
                                        break;
                                    default:
                                        ch->noDeathFlag = 0;
                                        break;
                                    }
                                }
                                break;
                            }
                        }
                    }
                }
            }
            else {
                int code = EV_PARTY_ID(ccPartyManager.GetMemberID(-eos->code));

                if (code >= 0) {
                    for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                        if (code == RegistryIDOf(&ccSpcManager, i)) {
                            ch = ccSpcManager.registry[i].charPtr;
                            if (ch) {
                                switch (eos->param) {
                                case 0:
                                case 1:
                                    ClearManualSW(ch->ai);
                                    break;
                                case 2:
                                case 8:
                                    ch->ManualModeAI(1);
                                    ch->ai->SetRemoteCmd(0);
                                    break;
                                case 3:
                                    ch->ManualModeAI(1);
                                    ch->ai->SetRemoteCmd(3);
                                    break;
                                case 4:
                                    ch->ManualModeAI(1);
                                    ch->ai->SetRemoteCmd(4);
                                    break;
                                case 5:
                                    ch->ManualModeAI(1);
                                    ch->ai->SetRemoteCmd(5);
                                    break;
                                case 6:
                                    ch->ManualModeAI(1);
                                    ch->ai->SetRemoteCmd(6);
                                    break;
                                case 7:
                                    ch->ManualModeAI(1);
                                    ch->ai->SetRemoteCmd(7);
                                    break;
                                }

                                switch (eos->param) {
                                case 1:
                                case 8:
                                    ch->noDeathFlag = 1;
                                    ccEntryCmnd(ch);
                                    break;
                                case 5:
                                    ch->noDeathFlag = 1;
                                    break;
                                default:
                                    ch->noDeathFlag = 0;
                                    break;
                                }
                            }
                            break;
                        }
                    }
                }
            }
        }
        break;
    }
    case 0x3d: {
        ccEvPcMovePos* eos = (ccEvPcMovePos*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch;

            if (eos->code >= 0) {
                ch = GetSpc(eos->code);
            }
            else {
                ch = (ccSpcChar*)ccPartyManager.GetMemberChar(-eos->code);
            }

            if (ch) {
                ch->ManualModeAI(1);
                ch->ai->SetRemoteCmd(1);
                sceVu0FVECTOR pos;

                pos[0] = 10.0f * eos->p0;
                pos[1] = 10.0f * eos->p1;
                pos[2] = 10.0f * eos->p2;
                pos[3] = 1.0f;
                ch->ai->SetGoalPos(pos, 0);
            }
        }
        break;
    }
    case 0xa4: {
        ccEvPcMovePos* eos = (ccEvPcMovePos*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch;

            if (eos->code >= 0) {
                ch = GetSpc(eos->code);
            }
            else {
                ch = (ccSpcChar*)ccPartyManager.GetMemberChar(-eos->code);
            }

            if (ch) {
                ch->ManualModeAI(1);
                ch->ai->SetRemoteCmd(2);
                sceVu0FVECTOR pos;

                pos[0] = 10.0f * eos->p0;
                pos[1] = 10.0f * eos->p1;
                pos[2] = 10.0f * eos->p2;
                pos[3] = 1.0f;
                ch->ai->SetGoalPos(pos, 0);
            }
        }
        break;
    }
    case 0x3e: {
        ccEvPcMoveRD* eos = (ccEvPcMoveRD*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch = 0;

            for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                if (eos->code == RegistryIDOf(&ccSpcManager, i)) {
                    ch = RegistryCharOf(&ccSpcManager, i);
                    break;
                }
            }

            if (ch) {
                ch->ManualModeAI(1);
                ch->ai->SetRemoteCmd(1);
                sceVu0FVECTOR pos;

                sceVu0CopyVector(pos, ch->pos);
                float rot = DEG2RAD(eos->rot);
                float dist = 10.0f * eos->dist;
                pos[0] += dist * sinf(rot);
                pos[1] -= dist * cosf(rot);
                ch->ai->SetGoalPos(pos, 0);
            }
        }
        break;
    }
    case 0x3f: {
        ccEvPcMoveMarker* eos = (ccEvPcMoveMarker*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch = 0;

            for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                if (eos->code == RegistryIDOf(&ccSpcManager, i)) {
                    ch = RegistryCharOf(&ccSpcManager, i);
                    break;
                }
            }

            if (ch) {
                ch->ManualModeAI(1);
                ch->ai->SetRemoteCmd(1);
                sceVu0FVECTOR pos;

                switch (game->GetArea()) {
                case 0: {
                    ccDummyPosRotChunk* dmy = EventMarker(markerEvTbl[eos->marker]);

                    sceVu0CopyVector(pos, dmy->pos);
                    break;
                }
                case 1:
                case 2:
                    for (int i = 0; i < std::ssize(evPos); i++) {
                        ccEvPos* ep = this->GetEvPos(i);

                        if (ep->posnum == eos->marker) {
                            sceVu0CopyVector(pos, ep->pos);
                            break;
                        }
                    }
                    break;
                }

                pos[3] = 1.0f;
                ch->ai->SetGoalPos(pos, 0);
            }
        }
        break;
    }
    case 0x40: {
        ccEvPcMoveChar* eos = (ccEvPcMoveChar*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch = 0;

            for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                if (eos->code == RegistryIDOf(&ccSpcManager, i)) {
                    ch = RegistryCharOf(&ccSpcManager, i);
                    break;
                }
            }

            if (ch) {
                ch->ManualModeAI(1);
                ch->ai->SetRemoteCmd(1);
                ccChar* tch = 0;
                int t = 1 << eos->typet;
                if (t & 4) {
                    tch = GetSpc(eos->codet);
                }
                else if (t & 0x18) {
                    tch = GetNpc(eos->codet);
                }
                else if (t & 0x60) {
                    tch = GetEnemy(eos->codet);
                }

                if (tch) {
                    sceVu0FVECTOR post;

                    sceVu0CopyVector(post, tch->pos);
                    float rot = DEG2RAD(eos->rot);
                    float dist = 10.0f * eos->dist;
                    post[0] += dist * sinf(rot);
                    post[1] -= dist * cosf(rot);
                    ch->ai->SetGoalPos(post, 0);
                }
            }
        }
        break;
    }
    case 0x41: {
        ccEvPcAct* eos = (ccEvPcAct*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->code >= 0) {
                for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                    if (eos->code == ccSpcManager.registry[i].id) { // never a stand-in's (EvRegistryId)
                        ccSpcManager.registry[i].bootParam = eos->param;
                        break;
                    }
                }
            }
            else if (eos->code == -3) {
                for (int j = 0; j < 3; j++) {
                    // Not another player's member: how its body starts is ours (port/game/net_members.cpp).
                    int code = PC_NetMemberSlot(j) ? -1 : EV_PARTY_ID(ccPartyManager.GetMemberID(j));

                    if (code >= 0) {
                        for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                            if (code == RegistryIDOf(&ccSpcManager, i)) {
                                ccSpcManager.registry[i].bootParam = eos->param;
                                break;
                            }
                        }
                    }
                }
            }
            else {
                int code = PC_NetMemberSlot(-eos->code) ? -1 : EV_PARTY_ID(ccPartyManager.GetMemberID(-eos->code)); // (as above)

                if (code >= 0) {
                    for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                        if (code == RegistryIDOf(&ccSpcManager, i)) {
                            ccSpcManager.registry[i].bootParam = eos->param;
                            break;
                        }
                    }
                }
            }
        }
        break;
    }
    case 0x42: {
        ccEvPcAct* eos = (ccEvPcAct*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->code >= 0) {
                for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                    if (eos->code == RegistryIDOf(&ccSpcManager, i)) {
                        ccSpcChar* ch = ccSpcManager.registry[i].charPtr;

                        if (ch) {
                            if (eos->param) {
                                ccEntryCmnd(ch);
                            }
                            else {
                                ccDeleteCmnd(ch);
                            }
                        }
                        break;
                    }
                }
            }
            else if (eos->code == -3) {
                for (int j = 0; j < 3; j++) {
                    int code = EV_PARTY_ID(ccPartyManager.GetMemberID(j));

                    if (code >= 0) {
                        for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                            if (code == RegistryIDOf(&ccSpcManager, i)) {
                                ccSpcChar* ch = ccSpcManager.registry[i].charPtr;

                                if (ch) {
                                    if (eos->param) {
                                        ccEntryCmnd(ch);
                                    }
                                    else {
                                        ccDeleteCmnd(ch);
                                    }
                                }
                                break;
                            }
                        }
                    }
                }
            }
            else {
                int code = EV_PARTY_ID(ccPartyManager.GetMemberID(-eos->code));

                if (code >= 0) {
                    for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                        if (code == RegistryIDOf(&ccSpcManager, i)) {
                            ccSpcChar* ch = ccSpcManager.registry[i].charPtr;

                            if (ch) {
                                if (eos->param) {
                                    ccEntryCmnd(ch);
                                }
                                else {
                                    ccDeleteCmnd(ch);
                                }
                            }
                            break;
                        }
                    }
                }
            }
            PC_StoryKiteListed(ccCheckTarget(ccPartyManager.GetMemberChar(0))); // (the event's will for Kite: net_story.cpp)
        }
        break;
    }
    case 0x38: {
        ccEvPcPos* eos = (ccEvPcPos*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = GetNpc(eos->code);

            if (ch) {
                switch (game->GetArea()) {
                case 0: {
                    ccDummyPosRotChunk* dmy = (ccDummyPosRotChunk*)GetChunk(worldman->roottown->ccs, markerEvTbl[eos->marker]);

                    sceVu0CopyVector(ch->pos, dmy->pos);
                    sceVu0CopyVector(ch->dirc, dmy->rot);
                    break;
                }
                case 1:
                case 2:
                    for (int i = 0; i < std::ssize(evPos); i++) {
                        ccEvPos* ep = this->GetEvPos(i);

                        if (ep->posnum == eos->marker) {
                            sceVu0CopyVector(ch->pos, ep->pos);
                            sceVu0FVECTOR rot;

                            rot[0] = 0.0f;
                            rot[1] = 0.0f;
                            rot[2] = ep->dirc;
                            rot[3] = 1.0f;
                            sceVu0CopyVector(ch->dirc, rot);
                            break;
                        }
                    }
                    break;
                }
            }
        }
        break;
    }
    case 0x39: {
        ccEvPcPosDirect* eos = (ccEvPcPosDirect*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = GetNpc(eos->code);

            if (ch) {
                sceVu0FVECTOR pos;

                pos[0] = 10.0f * eos->p0;
                pos[1] = 10.0f * eos->p1;
                pos[2] = 10.0f * eos->p2;
                pos[3] = 1.0f;
                sceVu0CopyVector(ch->pos, pos);
            }
        }
        break;
    }
    case 0x3a: {
        ccEvPcRot* eos = (ccEvPcRot*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = GetNpc(eos->code);

            if (ch) {
                sceVu0FVECTOR rot;

                rot[0] = 0.0f;
                rot[1] = 0.0f;
                rot[2] = DEG2RAD(eos->dirc);
                rot[3] = 1.0f;
                if (eos->chg) {
                    ccEntryObj* lo = (ccEntryObj*)ch;
                    int p = eos->chg == 1 ? 64 : eos->chg;

                    lo->grotDeg = eos->dirc;
                    lo->grotSpd = p;
                }
                else {
                    sceVu0CopyVector(ch->dirc, rot);
                }
            }
        }
        break;
    }
    case 0x3b: {
        ccEvPcRotChar* eos = (ccEvPcRotChar*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = GetNpc(eos->code);

            if (ch) {
                ccChar* tch = 0;
                int t = 1 << eos->typet;

                if (t & 4) {
                    tch = GetSpc(eos->codet);
                }
                else if (t & 0x18) {
                    tch = GetNpc(eos->codet);
                }
                else if (t & 0x60) {
                    tch = GetEnemy(eos->codet);
                }

                if (tch) {
                    sceVu0FVECTOR pos;
                    sceVu0FVECTOR post;
                    sceVu0FVECTOR rot;

                    sceVu0CopyVector(pos, ch->pos);
                    sceVu0CopyVector(post, tch->pos);
                    rot[0] = 0.0f;
                    rot[1] = 0.0f;
                    rot[2] = ccGetDirc(pos, post);
                    rot[3] = 1.0f;
                    if (eos->chg) {
                        ccEntryObj* lo = (ccEntryObj*)ch;
                        int p = eos->chg == 1 ? 64 : eos->chg;

                        lo->grotDeg = RAD2DEG(rot[2]);
                        lo->grotSpd = p;
                    }
                    else {
                        sceVu0CopyVector(ch->dirc, rot);
                    }
                }
            }
        }
        break;
    }
    case 0x43: {
        ccEvPcPos* eos = (ccEvPcPos*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch;

            if (eos->code >= 0) {
                ch = GetSpc(eos->code);
            }
            else {
                ch = (ccSpcChar*)ccPartyManager.GetMemberChar(-eos->code);
            }

            if (ch) {
                switch (game->GetArea()) {
                case 0: {
                    ccDummyPosRotChunk* dmy = (ccDummyPosRotChunk*)GetChunk(worldman->roottown->ccs, markerEvTbl[eos->marker]);

                    sceVu0CopyVector(ch->pos, dmy->pos);
                    ch->ai->SetDircZ(RAD2DEG(dmy->rot[2]));
                    break;
                }
                case 1:
                case 2:
                    if (eos->marker >= 0) {
                        for (int i = 0; i < std::ssize(evPos); i++) {
                            ccEvPos* ep = this->GetEvPos(i);

                            if (ep->posnum == eos->marker) {
                                sceVu0CopyVector(ch->pos, ep->pos);
                                ch->ai->SetDircZ(RAD2DEG(ep->dirc));
                                break;
                            }
                        }
                    }
                    else {
                        sceVu0FVECTOR tp;

                        sceVu0CopyVector(tp, ch->pos);
                        float td = ccGetDircPL(tp);
                        tp[0] = -200.0f * sinf(td);
                        tp[1] = 200.0f * cosf(td);
                        ccTransPosP2W(tp, tp);
                        sceVu0CopyVector(ch->pos, tp);
                    }
                    break;
                }
            }
        }
        break;
    }
    case 0x44: {
        ccEvPcPos* eos = (ccEvPcPos*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch = (ccSpcChar*)ccPartyManager.GetMemberChar(1);

            if (ch) {
                if (eos->code == CharacterIDOf(ch)) {
                    ch = (ccSpcChar*)ccPartyManager.GetMemberChar(2);
                }
            }
            else {
                ch = (ccSpcChar*)ccPartyManager.GetMemberChar(2);
            }

            if (ch && eos->code == CharacterIDOf(ch)) {
                ch = 0;
            }

            if (ch) {
                switch (game->GetArea()) {
                case 0: {
                    ccDummyPosRotChunk* dmy = (ccDummyPosRotChunk*)GetChunk(worldman->roottown->ccs, markerEvTbl[eos->marker]);

                    sceVu0CopyVector(ch->pos, dmy->pos);
                    ch->ai->SetDircZ(RAD2DEG(dmy->rot[2]));
                    break;
                }
                case 1:
                case 2:
                    for (int i = 0; i < std::ssize(evPos); i++) {
                        ccEvPos* ep = this->GetEvPos(i);

                        if (ep->posnum == eos->marker) {
                            sceVu0CopyVector(ch->pos, ep->pos);
                            ch->ai->SetDircZ(RAD2DEG(ep->dirc));
                            break;
                        }
                    }
                    break;
                }
            }
        }
        break;
    }
    case 0x46: {
        ccEvPcPosDirect* eos = (ccEvPcPosDirect*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch;

            if (eos->code >= 0) {
                ch = GetSpc(eos->code);
            }
            else {
                ch = (ccSpcChar*)ccPartyManager.GetMemberChar(-eos->code);
            }

            if (ch) {
                sceVu0FVECTOR pos;

                pos[0] = 10.0f * eos->p0;
                pos[1] = 10.0f * eos->p1;
                pos[2] = 10.0f * eos->p2;
                pos[3] = 1.0f;
                sceVu0CopyVector(ch->pos, pos);
            }
        }
        break;
    }
    case 0x45: {
        ccEvPcPosDirect* eos = (ccEvPcPosDirect*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch = (ccSpcChar*)ccPartyManager.GetMemberChar(1);

            if (ch) {
                if (eos->code == CharacterIDOf(ch)) {
                    ch = (ccSpcChar*)ccPartyManager.GetMemberChar(2);
                }
            }
            else {
                ch = (ccSpcChar*)ccPartyManager.GetMemberChar(2);
            }

            if (ch && eos->code == CharacterIDOf(ch)) {
                ch = 0;
            }

            if (ch) {
                sceVu0FVECTOR pos;

                pos[0] = 10.0f * eos->p0;
                pos[1] = 10.0f * eos->p1;
                pos[2] = 10.0f * eos->p2;
                pos[3] = 1.0f;
                sceVu0CopyVector(ch->pos, pos);
            }
        }
        break;
    }
    case 0x47: {
        ccEvPcRot* eos = (ccEvPcRot*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch;

            if (eos->code >= 0) {
                ch = GetSpc(eos->code);
            }
            else {
                ch = (ccSpcChar*)ccPartyManager.GetMemberChar(-eos->code);
            }

            if (ch) {
                if (eos->chg) {
                    if (eos->chg == 1) {
                        SetRotSpeed(ch->ai, 64);
                    }
                    else {
                        SetRotSpeed(ch->ai, eos->chg);
                    }

                    SetGoalDeg(ch->ai, eos->dirc);
                }
                else {
                    ch->ai->SetDircZ(eos->dirc);
                }
            }
        }
        break;
    }
    case 0x48: {
        ccEvPcRotChar* eos = (ccEvPcRotChar*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSpcChar* ch;

            if (eos->code >= 0) {
                ch = GetSpc(eos->code);
            }
            else {
                ch = (ccSpcChar*)ccPartyManager.GetMemberChar(-eos->code);
            }

            if (ch) {
                ccChar* tch = 0;
                int t = 1 << eos->typet;

                if (t & 4) {
                    tch = GetSpc(eos->codet);
                }
                else if (t & 0x18) {
                    tch = GetNpc(eos->codet);
                }
                else if (t & 0x60) {
                    tch = GetEnemy(eos->codet);
                }

                if (tch) {
                    sceVu0FVECTOR pos;
                    sceVu0FVECTOR post;

                    sceVu0CopyVector(pos, ch->pos);
                    sceVu0CopyVector(post, tch->pos);
                    float dirc = ccGetDirc(pos, post);
                    if (eos->chg) {
                        if (eos->chg == 1) {
                            SetRotSpeed(ch->ai, 64);
                        }
                        else {
                            SetRotSpeed(ch->ai, eos->chg);
                        }

                        unsigned short deg = RAD2DEG(dirc);
                        SetGoalDeg(ch->ai, deg);
                    }
                    else {
                        ch->ai->SetDircZ(RAD2DEG(dirc));
                    }
                }
            }
        }
        break;
    }
    case 0x49: {
        ccEvCondition* eos = (ccEvCondition*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = GetSpc(eos->code);

            if (ch) {
                ccItemSkillCompel(ch, ch, eos->skill, 0);
            }
        }
        break;
    }
    case 0x4a: {
        ccEvPcPos* eos = (ccEvPcPos*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = GetEnemy(eos->code);

            if (ch) {
                for (int i = 0; i < std::ssize(evPos); i++) {
                    ccEvPos* ep = this->GetEvPos(i);

                    if (ep->posnum == eos->marker) {
                        sceVu0CopyVector(ch->pos, ep->pos);
                        sceVu0FVECTOR rot;

                        rot[0] = 0.0f;
                        rot[1] = 0.0f;
                        rot[2] = ep->dirc;
                        rot[3] = 1.0f;
                        sceVu0CopyVector(ch->dirc, rot);
                        break;
                    }
                }
            }
        }
        break;
    }
    case 0x4b: {
        ccEvAffect* eos = (ccEvAffect*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = 0;
            int t = 1 << eos->type;

            if (t & 4) {
                ch = GetSpc(eos->code);
            }
            else if (t & 0x18) {
                ch = GetNpc(eos->code);
            }
            else if (t & 0x60) {
                ch = GetEnemy(eos->code);
            }

            if (ch) {
                ch->affectMask |= 1 << eos->param;
            }
        }
        break;
    }
    case 0x4c: {
        ccEvAffect* eos = (ccEvAffect*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = 0;
            int t = 1 << eos->type;

            if (t & 4) {
                ch = GetSpc(eos->code);
            }
            else if (t & 0x18) {
                ch = GetNpc(eos->code);
            }
            else if (t & 0x60) {
                ch = GetEnemy(eos->code);
            }

            if (ch) {
                ch->affectMask &= ~(1 << eos->param);
            }
        }
        break;
    }
    case 0x4d: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccPartyManager.AddMember(eos->code);
            if (enablePhase >= 4) {
                ccMenu->SetMenuFace(eos->code);
            }
        }
        break;
    }
    case 0x4e: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->code >= 0) {
                for (i = 0; i < 3; i++) {
                    if (eos->code == ccPartyManager.GetMemberID(i)) {
                        ccPartyManager.DelMember(i);
                        break;
                    }
                }
            }
            else if (eos->code == -3) {
                for (i = 0; i < 3; i++) {
                    if (PC_NetMemberSlot(i)) { // another player's place: scenes never take them out of the party
                        continue;
                    }
                    ccPartyManager.DelMember(i);
                }
            }
            else {
                for (i = 0; i < 3; i++) {
                    if (-eos->code == i && !PC_NetMemberSlot(i)) {
                        ccPartyManager.DelMember(i);
                        break;
                    }
                }
            }
        }
        break;
    }
    case 0x4f: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            SetPartyMemberFlag(saveData, eos->code);
            SetPartyMemberExp(saveData, eos->code);
        }
        break;
    }
    case 0x50: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1 && PC_ApMember(grp, eos->code)) {
            break; // (the address is the Archipelago room's: a find, the room sends it)
        }
        if (lv >= 1) {
            if (lv > 1) {
                ccSeOn(74);
                char first[128], second[128];
                const char* name = saveData->GetSpcParam(eos->code)->base.name;
                const char* sentence = PC_Text("Execute/0");
                PC_Fill(first, sentence ? sentence : ccKanjiStrSeparate(getItemMenuStr, 0), name);
                if (const char* format = PC_Text("Execute/1")) {
                    PC_Fill(second, format, name);
                }
                else {
                    PC_Fill(second, "#Y%s%s", name, ccKanjiStrSeparate(getItemMenuStr, 6));
                }
                DispInfo(first, second, nullptr);
            }

            SetPartyMemberFlag(saveData, eos->code);
            SetPartyMemberExp(saveData, eos->code);
        }
        break;
    }
    case 0x51: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            SetPartyMemberCall(saveData, eos->code);
            if (SaveOf()->partyMemberCall & 0x80000000) {
                saveData->partyMemberCallStore |= 1 << eos->code;
            }
        }
        break;
    }
    case 0x52: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            ccSaveData* sd = saveData;
            if (!(sd->partyMemberCall & 0x80000000)) {
                sd->partyMemberCall |= 1 << eos->code;
            }
            else {
                sd->partyMemberCallStore |= 1 << eos->code;
            }
        }
        break;
    }
    case 0x53: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            ClearPartyMemberCall(saveData, eos->code);
            if (SaveOf()->partyMemberCall & 0x80000000) {
                saveData->partyMemberCallStore &= ~(1 << eos->code);
            }
        }
        break;
    }
    case 0x54: {
        if (lv >= 1) {
            StorePartyMemberCall(saveData);
            for (i = 0; i < 21; i++) {
                ClearPartyMemberCall(saveData, i);
            }
        }
        break;
    }
    case 0x55: {
        if (lv >= 1) {
            RestorePartyMemberCall(saveData);
        }
        break;
    }
    case 0x56: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            SetPartyMemberExp(saveData, eos->code);
        }
        break;
    }
    case 0x57: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            ClearPartyMemberExp(saveData, eos->code);
        }
        break;
    }
    case 0x58: {
        if (lv > 1) {
            saveData->partyMemberSave = 0;
            for (i = 0; i < 3; i++) {
                int id = ccPartyManager.GetMemberID(i);

                if (id >= 0 && !PC_NetMemberSlot(i)) { // not another player's (port/game/net_members.cpp)
                    saveData->partyMemberSave |= 1 << id;
                }
            }
        }
        break;
    }
    case 0x59: {
        ccEvAreaCodeAdd* eos = (ccEvAreaCodeAdd*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1 && PC_ApKeyword(grp, eos->code, 0)) {
            break;
        }
        if (lv >= 1) {
            EVENTAREA_INFO* info = worldman->GetEventAreaInfo(eos->code);
            WORDPARAM* a = worldman->GetWordParamFromEvCode(eos->code, 0);
            WORDPARAM* b = worldman->GetWordParamFromEvCode(eos->code, 1);
            WORDPARAM* c = worldman->GetWordParamFromEvCode(eos->code, 2);

            saveData->SetGateList(info->server, eos->code);
            SetWordFlag(saveData, a->ID);
            SetWordFlag(saveData, b->ID);
            SetWordFlag(saveData, c->ID);
        }
        break;
    }
    case 0x5a: {
        ccEvAreaCodeAdd* eos = (ccEvAreaCodeAdd*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1 && PC_ApKeyword(grp, eos->code, 1)) {
            break;
        }
        if (lv >= 1) {
            EVENTAREA_INFO* info = worldman->GetEventAreaInfo(eos->code);
            WORDPARAM* a = worldman->GetWordParamFromEvCode(eos->code, 0);
            WORDPARAM* b = worldman->GetWordParamFromEvCode(eos->code, 1);
            WORDPARAM* c = worldman->GetWordParamFromEvCode(eos->code, 2);

            if (lv > 1) {
                ccSeOn(74);
                char str0[64];

                imoq::CopyText(str0, "#B");
                imoq::AppendText(str0, ccKanjiStrSeparate(serverStr, info->server));
                imoq::AppendText(str0, " ");
                imoq::AppendText(str0, info->wordA);
                imoq::AppendText(str0, " ");
                imoq::AppendText(str0, info->wordB);
                imoq::AppendText(str0, " ");
                imoq::AppendText(str0, info->wordC);
                DispInfo(str0, ccKanjiStrSeparate(getItemMenuStr, 7), 0);
            }

            saveData->SetGateList(info->server, eos->code);
            SetWordFlag(saveData, a->ID);
            SetWordFlag(saveData, b->ID);
            SetWordFlag(saveData, c->ID);
        }
        break;
    }
    case 0x5b: {
        ccEvAreaCodeAdd* eos = (ccEvAreaCodeAdd*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            EVENTAREA_INFO* info = worldman->GetEventAreaInfo(eos->code);

            SetGateMark(saveData, info->server, eos->code);
        }
        break;
    }
    case 0x5c: {
        ccEvAreaCodeAdd* eos = (ccEvAreaCodeAdd*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            EVENTAREA_INFO* info = worldman->GetEventAreaInfo(eos->code);

            ClearGateMark(saveData, info->server, eos->code);
        }
        break;
    }
    case 0x5d: {
        ccEvAddItem* eos = (ccEvAddItem*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1 && eos->code == 0 && PC_ApGift(grp, eos->category, eos->id)) {
            break;
        }
        if (lv >= 1) {
            ccChar* spc;

            if (lv > 1 && eos->code != 0 && eos->category >= 0 && eos->category < 10 && (spc = GetSpc(eos->code))) {
                ccMenu->AddSpcItem(spc, eos->category, eos->id, eos->num, 0);
            }
            else {
                saveData->AddItem(eos->code, eos->category, eos->id, eos->num);
            }
        }
        break;
    }
    case 0x5e: {
        ccEvAddItem* eos = (ccEvAddItem*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1 && eos->code == 0 && PC_ApGift(grp, eos->category, eos->id)) {
            break;
        }
        if (lv >= 1) {
            if (lv > 1) {
                ccMenu->itemNum = (eos->category << 16) | (unsigned short)eos->id;
                {
                    ccMenuCtrl* m = ccMenu;
                    m->openReqNum = kMenuGetItem;
                    m->mode = 0;
                    m->firstTime = 1;
                }
                ccBreathThread(1);
                while (ccMenu->CheckMenuType() != -1) {
                    ccBreathThread(1);
                }

                SetPanelStatus(3, ccMenu);
            }
            else {
                saveData->AddItem(eos->code, eos->category, eos->id, eos->num);
            }
        }
        break;
    }
    case 0x5f: {
        ccEvAddItem* eos = (ccEvAddItem*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            saveData->DelItem(eos->code, eos->category, eos->id, eos->num);
        }
        break;
    }
    case 0x60: {
        ccEvAddGold* eos = (ccEvAddGold*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            ccSpcParam* ch = saveData->GetSpcParam(eos->code);

            ch->base.gold += eos->num;
            if (ch->base.gold > imoq::kMaxGold) {
                ch->base.gold = imoq::kMaxGold;
            }
            else if (ch->base.gold < 0) {
                ch->base.gold = 0;
            }
        }
        break;
    }
    case 0xa7: {
        ccEvDtItem* eos = (ccEvDtItem*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            // Parody mode collects no movies
            if (saveData->parodyFlag && eos->type == 2) {
                break;
            }
            if (lv > 1) {
                ccSeOn(74);
                char str0[64];
                char str1[8];

                str0[0] = 0;
                switch (eos->type) {
                case 0:
                    imoq::CopyText(str0, bookWallPaperAdd);
                    break;
                case 1:
                    imoq::CopyText(str0, bookBgmAdd);
                    break;
                case 2:
                    imoq::CopyText(str0, bookMovieAdd);
                    break;
                }

                dec2sjis(eos->id, str1, 3, 0);
                imoq::AppendText(str0, str1);
                imoq::AppendText(str0, bookItemAddMsg);
                DispInfo(str0, 0, 0);
            }

            int dtid = eos->id - 1;
            if (dtid < 0) {
                dtid = 0;
            }

            switch (eos->type) {
            case 0:
                SetWallFlag(saveData, dtid);
                break;
            case 1:
                SetBgmFlag(saveData, dtid);
                break;
            case 2:
                SetStrFlag(saveData, dtid);
                break;
            }
        }
        break;
    }
    case 0x61: {
        if (lv > 1) {
            SetInterNoiz(ccMenu, 2);
        }
        break;
    }
    case 0x62: {
        if (lv > 1) {
            SetInterNoiz(ccMenu, 1);
        }
        break;
    }
    case 0x63: {
        // The noise type is a parameter, 1 to 3 selecting types 3 to 5
        ccEvNum* eos = (ccEvNum*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            int type = 0;

            if (eos->num > 0 && eos->num < 4) {
                type = eos->num + 2;
            }
            SetInterNoiz(ccMenu, type);
        }
        break;
    }
    case 0x64: {
        ccEvScene* eos = (ccEvScene*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            game->ChangeScene(eos->area, eos->town, eos->field, eos->dungeon, eos->floor, eos->block);
        }
        break;
    }
    case 0x65: {
        ccEvChangeReq* eos = (ccEvChangeReq*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            // Request 5 no longer returns to the last town
            game->ChangeRequest(eos->num, 7);
        }
        break;
    }
    case 0x73: {
        ccEvNum* eos = (ccEvNum*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            if (eos->num) {
                SetCrisis(saveData, 1);
            }
            else {
                SetCrisis(saveData, 0);
            }
        }
        break;
    }
    case 0x71: {
        ccEvFrameRate* eos = (ccEvFrameRate*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccSys->SetFrameRate(eos->rate);
        }
        break;
    }
    case 0x72: {
        ccEvOverlay* eos = (ccEvOverlay*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1 && static_cast<u32>(eos->num) <= static_cast<u32>(GameOverlay::World)) {
            auto overlay = static_cast<GameOverlay>(eos->num);
            ccLoadOverlay(overlay);
            if (overlay == GameOverlay::World) {
                ccSetKeyItemCatalogSize(ccGetItemCount(15));
            }
        }
        break;
    }
    case 0x74: {
        ccEvSetPoint* eos = (ccEvSetPoint*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            SetEventPoint(eos->floor, eos->block, eos->evnum);
        }
        break;
    }
    case 0x75: {
        ccEvSetPos* eos = (ccEvSetPos*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            sceVu0FVECTOR pos;

            pos[0] = 10.0f * eos->pos[0];
            pos[1] = 10.0f * eos->pos[1];
            pos[2] = 10.0f * eos->pos[2];
            pos[3] = 1.0f;
            SetEventPos(eos->floor, eos->block, eos->posnum, DEG2RAD(eos->dirc), pos);
        }
        break;
    }
    case 0x76: {
        ccEvAreaCodeAdd* eos = (ccEvAreaCodeAdd*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            switch (eos->code) {
            case 13:
            case 1:
            case 2:
            case 3:
            case 4:
            case 5:
            case 6:
            case 7:
            case 8:
            case 9:
            case 10:
            case 11:
            case 12:
                if (game->GetArea()) {
                    worldman->Quit();
                }

                worldman->eventAreaNumber = eos->code;
                break;
            // Area 126 is entered without leaving the current one
            case 126:
                worldman->eventAreaNumber = eos->code;
                break;
            default: {
                WORDPARAM* a = worldman->GetWordParamFromEvCode(eos->code, 0);
                WORDPARAM* b = worldman->GetWordParamFromEvCode(eos->code, 1);
                WORDPARAM* c = worldman->GetWordParamFromEvCode(eos->code, 2);

                worldman->SimGenerateCode(a->ID, b->ID, c->ID);
                break;
            }
            }
        }
        break;
    }
    case 0x77: {
        if (lv > 1) {
            ClearOperateState(this);
        }
        break;
    }
    case 0x78: {
        if (lv > 1) {
            ClearAreaCodeSet(this);
        }
        break;
    }
    case 0x79: {
        if (lv > 1) {
            SetMapStatus(1, ccMenu);
        }
        break;
    }
    case 0x7a: {
        if (lv > 1) {
            ccSeOn(97);
            while (!worldman->ShowMap()) {
                ccBreathThread(1);
            }
        }
        break;
    }
    case 0x7b: {
        if (lv > 1) {
            ccSeOn(228);
            sceVu0FVECTOR pos;

            sceVu0CopyVector(pos, cmndTarget->pos);
            effRemoveTrap(pos, -1, -1);
            ccBreathThread(20);
            cmndTarget->EntryAffect(plw.pw, 12, 0, 0, 0);
        }
        break;
    }
    case 0x7c: {
        ccEvVirus* eos = (ccEvVirus*)eot;

        eot = (signed short*)(eos + 1);
        // (not as a member online catches up on a party's story: the cores are kept and the gate stays
        // locked in their save, as when they play the step live)
        if (lv < 2 && lv > 0 && !s_pc_catching_up) {
            WORDPARAM* a = worldman->GetWordParamFromEvCode(eos->code, 0);
            WORDPARAM* b = worldman->GetWordParamFromEvCode(eos->code, 1);
            WORDPARAM* c = worldman->GetWordParamFromEvCode(eos->code, 2);

            worldman->SimGenerateCode(a->ID, b->ID, c->ID);
            EVENTAREA_INFO* info = worldman->GetEventAreaInfo(eos->code);
            BreakProtect(saveData, eos->code);
            if (info->protect[1]) {
                saveData->DelItem(0, 15, info->protect[0], info->protect[1]);
            }

            if (info->protect[3]) {
                saveData->DelItem(0, 15, info->protect[2], info->protect[3]);
            }

            if (info->protect[5]) {
                saveData->DelItem(0, 15, info->protect[4], info->protect[5]);
            }

            if (info->protect[7]) {
                saveData->DelItem(0, 15, info->protect[6], info->protect[7]);
            }
        }
        break;
    }
    case 0x7d: {
        ccEvTown* eos = (ccEvTown*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            SetTownMoveFlag(saveData, eos->town);
        }
        break;
    }
    case 0x7e: {
        if (lv >= 1) {
            SetPlayerColor(saveData, 1);
            if (!PC_ApDrainHeld()) { // (an Archipelago room's Data Drain comes as an item)
                saveData->AddSkill(0, 2);
            }
        }
        break;
    }
    case 0x7f: {
        if (lv > 1) {
            worldman->GoPrevRoom();
        }
        break;
    }
    case 0x80: {
        ccEvRoomBan* eos = (ccEvRoomBan*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            saveData->SetAreaBan(eos->field, eos->dungeon, eos->floor, eos->block);
        }
        break;
    }
    case 0x81: {
        ccEvRoomBan* eos = (ccEvRoomBan*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            saveData->ClearAreaBan(eos->field, eos->dungeon, eos->floor, eos->block);
        }
        break;
    }
    case 0x82: {
        ccEvRoom* eos = (ccEvRoom*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            worldman->RoomSelect(eos->floor, eos->block);
        }
        break;
    }
    case 0x83: {
        ccEvPointNum* eos = (ccEvPointNum*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            for (int i = 0; i < std::ssize(evPoint); i++) {
                ccEvPoint* p = this->GetEvPoint(i);

                if (p->evnum == eos->num) {
                    worldman->RoomSelect(p->floor, p->block);
                    break;
                }
            }
        }
        break;
    }
    case 0x84: {
        ccEvTarget* eos = (ccEvTarget*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (!holdTscb) {
                holdTscb = ccStartThread(ccThEvHold, 33, 0x800);
                if (holdTscb) {
                    holdTscb->SetParam(0, eos->type);
                    holdTscb->SetParam(1, eos->code);
                }
            }
        }
        break;
    }
    case 0x85: {
        if (lv > 1) {
            if (holdTscb) {
                ccDeleteThread(holdTscb);
                holdTscb = 0;
            }
        }
        break;
    }
    case 0x87: {
        ccEvSpcCol* eos = (ccEvSpcCol*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                if (eos->code == RegistryIDOf(&ccSpcManager, i)) {
                    ccChar* ch = RegistryCharOf(&ccSpcManager, i);

                    if (ch) {
                        SetAffectColor(ch, eos->r | ((eos->b << 16) | (eos->g << 8)), (int)(float)eos->rate);
                    }
                    break;
                }
            }
        }
        break;
    }
    case 0x88: {
        ccEvMember* eos = (ccEvMember*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                if (eos->code == RegistryIDOf(&ccSpcManager, i)) {
                    ccChar* ch = ccSpcManager.registry[i].charPtr;

                    if (ch) {
                        ch->affectColorFix = 0;
                        ch->affectColor = 0;
                        ch->affectColorRate = 0;
                    }
                    break;
                }
            }
        }
        break;
    }
    case 0x89: {
        ccEvPiroCol* eos = (ccEvPiroCol*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccEvMsgData* sm = EventMessages(grp);
            ccChar* ch = 0;
            int cnt;

            for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                if (RegistryIDOf(&ccSpcManager, i) == 8) {
                    ch = RegistryCharOf(&ccSpcManager, i);
                    break;
                }
            }

            if (ch) {
                switch (saveData->eventStatus[1]) {
                case 0:
                    ch->affectColorFix = 0;
                    ch->affectColor = 0;
                    ch->affectColorRate = 0;
                    break;
                case 1:
                    scFadeDef->EntryFlash(8, 0x602080ff);
                    SetAffectColor(ch, 0x2080ff, 65);
                    ccBreathThread(5);
                    [[fallthrough]];
                case 2:
                    SetAffectColor(ch, 0x2080ff, 65);
                    break;
                case 3:
                    ccSeOn(74);
                    sm += saveData->eventStatus[24];
                    DispInfo(ccKanjiStrSeparate(sm->str, 0), 0, 0);
                    scFadeDef->EntryFlash(8, 0x608080ff);
                    SetAffectColor(ch, 0x8080ff, 65);
                    ccBreathThread(5);
                    [[fallthrough]];
                case 4:
                    SetAffectColor(ch, 0x8080ff, 65);
                    break;
                case 5:
                    ccSeOn(74);
                    sm += saveData->eventStatus[24];
                    DispInfo(ccKanjiStrSeparate(sm->str, 0), 0, 0);
                    scFadeDef->EntryFlash(8, 0x6000ffff);
                    SetAffectColor(ch, 0x40c8ff, 65);
                    ccBreathThread(5);
                    [[fallthrough]];
                case 6:
                    SetAffectColor(ch, 0x40c8ff, 65);
                    break;
                case 7: {
                    ccSeOn(74);
                    sm += saveData->eventStatus[24];
                    DispInfo(ccKanjiStrSeparate(sm->str, 0), 0, 0);
                    scFadeDef->EntryFlash(8, 0x60ffffff);
                    cnt = 1;
                    for (int i = 0; i < 13; i++) {
                        if (i & 1) {
                            for (int j = 0; j <= cnt; j++) {
                                SetAffectColor(ch, 0x2080ff, (65.0f * j) / cnt);
                                ccBreathThread(1);
                            }
                        }
                        else {
                            for (int j = cnt; j >= 0; j--) {
                                SetAffectColor(ch, 0x2080ff, (65.0f * j) / cnt);
                                ccBreathThread(1);
                            }
                        }

                        cnt++;
                    }
                    break;
                }
                case 8:
                    SetAffectColor(ch, 0x2080ff, 65);
                    break;
                case 9: {
                    int col = 0;

                    switch (eos->code) {
                    case 0:
                        ccSeOn(74);
                        sm += saveData->eventStatus[24];
                        DispInfo(ccKanjiStrSeparate(sm->str, 0), 0, 0);
                        scFadeDef->EntryFlash(8, 0x60ffffff);
                        break;
                    case 1:
                        col = 0x2080ff;
                        break;
                    case 2:
                        col = 0x8080ff;
                        break;
                    case 3:
                        col = 0x204070;
                        break;
                    case 4:
                        col = 0xff;
                        break;
                    case 5:
                        scFadeDef->EntryFlash(20, 0x80ffffff);
                        ch->affectColorFix = 0;
                        ch->affectColor = 0;
                        ch->affectColorRate = 0;
                        break;
                    }

                    if (eos->code != 0 && eos->code != 5) {
                        scFadeDef->EntryFlash(8, 0x60ffffff);
                        for (int j = 6; j >= 0; j--) {
                            SetAffectColor(ch, col, (65.0f * j) / 6.0f);
                            ccBreathThread(1);
                        }

                        for (int j = 0; j <= 6; j++) {
                            SetAffectColor(ch, col, (65.0f * j) / 6.0f);
                            ccBreathThread(1);
                        }
                    }
                    break;
                }
                case 10:
                    ch->affectColorFix = 0;
                    ch->affectColor = 0;
                    ch->affectColorRate = 0;
                    break;
                case 11: {
                    scFadeDef->EntryFlash(8, 0x60ffffff);
                    cnt = 1;
                    for (int i = 0; i < 13; i++) {
                        if (i & 1) {
                            for (int j = 0; j <= cnt; j++) {
                                SetAffectColor(ch, 0x2080ff, (65.0f * j) / cnt);
                                ccBreathThread(1);
                            }
                        }
                        else {
                            for (int j = cnt; j >= 0; j--) {
                                SetAffectColor(ch, 0x2080ff, (65.0f * j) / cnt);
                                ccBreathThread(1);
                            }
                        }

                        cnt++;
                    }

                    SetAffectColor(ch, 0x2080ff, 65);
                    break;
                }
                case 12: {
                    scFadeDef->EntryFlash(8, 0x60ffffff);
                    cnt = 1;
                    for (int i = 0; i < 13; i++) {
                        if (i & 1) {
                            for (int j = 0; j <= cnt; j++) {
                                SetAffectColor(ch, 0x8080ff, (65.0f * j) / cnt);
                                ccBreathThread(1);
                            }
                        }
                        else {
                            for (int j = cnt; j >= 0; j--) {
                                SetAffectColor(ch, 0x8080ff, (65.0f * j) / cnt);
                                ccBreathThread(1);
                            }
                        }

                        cnt++;
                    }

                    SetAffectColor(ch, 0x8080ff, 65);
                    break;
                }
                case 13: {
                    scFadeDef->EntryFlash(8, 0x60ffffff);
                    cnt = 1;
                    for (int i = 0; i < 13; i++) {
                        if (i & 1) {
                            for (int j = 0; j <= cnt; j++) {
                                SetAffectColor(ch, 0x40c8ff, (65.0f * j) / cnt);
                                ccBreathThread(1);
                            }
                        }
                        else {
                            for (int j = cnt; j >= 0; j--) {
                                SetAffectColor(ch, 0x40c8ff, (65.0f * j) / cnt);
                                ccBreathThread(1);
                            }
                        }

                        cnt++;
                    }

                    SetAffectColor(ch, 0x40c8ff, 65);
                    break;
                }
                }
            }
        }
        break;
    }
    case 0x8a: {
        ccEvExecStatus* eos = (ccEvExecStatus*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            SetEventStatus(saveData, eos->index, eos->num);
        }
        break;
    }
    case 0x8b: {
        ccEvExecStatus* eos = (ccEvExecStatus*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            int num = EventStatus(saveData, eos->index);
            SetEventStatus(saveData, eos->index, num + eos->num);
        }
        break;
    }
    case 0x8c: {
        ccEvExecStatus* eos = (ccEvExecStatus*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            int num = EventStatus(saveData, eos->index);
            SetEventStatus(saveData, eos->index, num - eos->num);
        }
        break;
    }
    case 0x8d: {
        ccEvAreaCodeAdd* eos = (ccEvAreaCodeAdd*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            BreakProtect(saveData, eos->code);
        }
        break;
    }
    case 0x8e: {
        ccEvTalkNum* eos = (ccEvTalkNum*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            int tn = eos->num;

            if (eos->code == 1 && saveData->parodyFlag) {
                tn = 0;
            }

            saveData->SetTalkNum(eos->code, tn);
        }
        break;
    }
    case 0x8f: {
        if (lv > 1) {
            registNpcNum = 16;
        }
        break;
    }
    case 0x90: {
        ccEvMarker2Pos* eos = (ccEvMarker2Pos*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccDummyPosRotChunk* dmy = nullptr;

            switch (game->GetArea()) {
            case 0:
                dmy = EventMarker(markerEvTbl[eos->marker]);
                break;
            case 1:
                if (game->GetField()) {
                    dmy = (ccDummyPosRotChunk*)GetChunk(worldman->eventmap->ccs, markerEvTbl[eos->marker]);
                }
                else {
                    CC_HALT()
                }
                break;
            case 2: {
                int dn = game->GetDungeon();

                dmy = (ccDummyPosRotChunk*)GetChunk(worldman->dungeon[dn]->ccs, markerEvTbl[eos->marker]);
                break;
            }
            }

            SetEventPos(game->GetFloor(), game->GetBlock(), eos->posnum, dmy->rot[2], dmy->pos);
        }
        break;
    }
    case 0x91: {
        ccEvFade* eos = (ccEvFade*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1 && !PC_EventMenuReady()) {
            break; // (no menu controller: no fade)
        }
        if (lv > 1) {
            ccScFade* fd = ccMenu->menuFade;
            // Clears the fades first
            fd->Init();
            int fn = fd->EntryFade(eos->cnt, 0, eos->alpha << 24, 0.0f, 0.0f, SCREEN_W, 448.0f);

            eventMng->fadeNum = fn;
        }
        break;
    }
    case 0x92: {
        ccEvFade* eos = (ccEvFade*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1 && !PC_EventMenuReady()) {
            break; // (no menu controller: no fade)
        }
        if (lv > 1) {
            ccScFade* fd = ccMenu->menuFade;
            int fn = eventMng->GetFadeNum();

            // Without a running fade, start one from the given colour
            if (fn >= 0 && fn < 4) {
                fd->ContinueFade(eventMng->GetFadeNum(), eos->cnt, eos->alpha << 24);
            }
            else {
                fd->Init();
                fn = fd->EntryFade(eos->cnt, eos->alpha << 24, 0, 0.0f, 0.0f, SCREEN_W, 448.0f);
                eventMng->fadeNum = fn;
            }
        }
        break;
    }
    case 0x93: {
        if (lv > 1) {
            s_pc_volume_change = true; // (PC_StoryFactsSend waits: the lists it walks go)
            SetPauseFlag(1, game);
            SetDtForbid(dtMenu, 1);
            ccSleepAllThread();
            if (volumeNum < kMaxVolume) {
                ccTscb* tscb = ccStartThread(ccThStaffRoll, 33, 0x800);
                tscb->SetParam(0, 0);
                while (!tscb->param[0]) {
                    ccBreathThread(1);
                }
                ccDeleteThread(tscb);
                ccBreathThread(30);
            }
            SetPauseFlag(0, game);
            ccSys->SetFrameRate(2);
            if (!saveData->parodyFlag) {
                if (volumeNum == 3) {
                    for (int i = 57; i <= 66; i++) {
                        char str0[64];
                        char str1[8];
                        ccSeOn(74);
                        imoq::CopyText(str0, bookWallPaperAdd);
                        dec2sjis(i, str1, 3, 0);
                        imoq::AppendText(str0, str1);
                        imoq::AppendText(str0, bookItemAddMsg);
                        DispInfo(str0, 0, 0);
                        SetWallFlag(saveData, i - 1);
                    }
                    ccBreathThread(30);
                }
                else if (volumeNum == 4) {
                    for (int i = 77; i <= 86; i++) {
                        char str0[64];
                        char str1[8];
                        ccSeOn(74);
                        imoq::CopyText(str0, bookWallPaperAdd);
                        dec2sjis(i, str1, 3, 0);
                        imoq::AppendText(str0, str1);
                        imoq::AppendText(str0, bookItemAddMsg);
                        DispInfo(str0, 0, 0);
                        SetWallFlag(saveData, i - 1);
                    }
                    ccBreathThread(30);
                }
                RequestDtMenu(dtMenu, 8);
                ccBreathThread(1);
                while (dtMenu->CheckMenuType() != -1) {
                    ccBreathThread(1);
                }
            }

            const bool stays = !saveData->parodyFlag && volumeNum < kMaxVolume && !Go_To_Next_Volume();
            if (!saveData->parodyFlag && volumeNum < kMaxVolume && !stays) {
                Start_Next_Volume();
            }
            else {
                if (volumeNum < kMaxVolume) {
                    ccSndBgmCtrl();
                }
                ccBreathThread(1);
                ccWakeAllThread();
                SetDtForbid(dtMenu, 0);
                s_pc_volume_change = false; // (no scene change: after ChangeRequest it waits for
                                            // the next scene's ccStartThEvent, the teardown between)
                if (stays) {
                    DispInfo(TRG("next_volume.you_can_go_on_when", "You can go on when you next load this save."), 0, 0);
                }
            }
        }
        break;
    }
    case 0x94: {
        if (lv > 1) {
            PC_ApEnding(grp);
            if (!saveData->parodyFlag) {
                saveData->clearFlag++;
            }
        }
        break;
    }
    case 0x95: {
        ccEvExecFriendship* eos = (ccEvExecFriendship*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            saveData->AddFriendship(eos->code, eos->num);
        }
        break;
    }
    case 0x96: {
        ccEvMenuReq* eos = (ccEvMenuReq*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            RequestMenu(ccMenu, eos->num, 1);
            ccBreathThread(2);
            int step = PC_StoryStep(grp, ev, 0x96); // (the tutorial's menu lessons: the player's)
            while (ccMenu->CheckMenuType() != -1) {
                ccBreathThread(1);
            }
            PC_StoryStepDone(step);
        }
        break;
    }
    case 0x97: {
        if (lv > 1) {
            ccSpcConditionEffectON();
        }
        break;
    }
    case 0x98: {
        if (lv > 1) {
            ccSpcConditionEffectOFF();
        }
        break;
    }
    case 0x99: {
        if (lv > 1) {
            SetPanelStatus(1, ccMenu);
            SetTargetForbid(0, ccMenu);
            cmndTargetFix = 1;
            int step = PC_StoryStep(grp, ev, 0x99);
            // (a player following an instance's story: its enemy is a mirror of the
            // instance's, which may come a moment later or go: none, and the lesson ends)
            for (int w = 0; !cmndTarget && w < 60 * 30; w++) {
                ccBreathThread(1);
            }
            if (!ccCheckTarget(cmndTarget) || !(cmndTarget->base->type & 0x60)) {
                cmndTargetFix = 0;
                SetPanelStatus(3, ccMenu);
                SetMapStatus(3, ccMenu);
                PC_StoryStepDone(step);
                break;
            }
            auto* enemy = static_cast<ccEnemy*>(cmndTarget);
            enemy->entParam.param[2] = 0;
            while (ccCheckTarget(cmndTarget) && !cmndTarget->condition.dead) {
                ccBreathThread(1);
                if (!ccCheckTarget(cmndTarget) || !(cmndTarget->base->type & 0x60)) {
                    break;
                }
                if (!ccSkillCheck(plw.pw)) {
                    if (PC_PadFixedPush(0) & saveData->assignPADok) {
                        ccSkillRequest(plw.pw, cmndTarget, 1);
                        SetPlAttack(1, ccMenu);
                    }
                    else {
                        ccMenu->plAttack = 0;
                    }
                }
            }

            cmndTargetFix = 0;
            ccMenu->plAttack = 0;
            SetPanelStatus(3, ccMenu);
            SetMapStatus(3, ccMenu);
            PC_StoryStepDone(step);
        }
        break;
    }
    case 0x9a: {
        ccEvNum* eos = (ccEvNum*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            if (eos->num) {
                SetTargetForbid(1, ccMenu);
            }
            else {
                SetTargetForbid(0, ccMenu);
            }
        }
        break;
    }
    case 0x9b: {
        ccEvTown* eos = (ccEvTown*)eot;

        eot = (signed short*)(eos + 1);
        if (lv >= 1) {
            saveData->lastTown = eos->town;
        }
        break;
    }
    case 0x9c: {
        if (lv > 1 && !ccTestBootNewGame()) {
            NameEntry_Control* nameEntry = new NameEntry_Control;
            int flg = 0;

            {
                PcRenderRateFiberScope pcRenderScope;
                while (!flg) {
                    ccBreathThread(1);
                    flg = nameEntry->Main();
                }
            }

            ccBreathThread(2);
            delete nameEntry;
            PC_CharacterCreation();
        }
        break;
    }
    case 0x9d: {
        if (lv > 1) {
            ccMenu->SetMenuForbid(1);
            SetTargetForbid(1, ccMenu);
            SetPanelStatus(3, ccMenu);
            SetMapStatus(3, ccMenu);
            while (ccCheckGtHackAnm()) {
                ccBreathThread(1);
            }

            ccMenu->SetMenuForbid(0);
            SetTargetForbid(0, ccMenu);
            SetPanelStatus(1, ccMenu);
            SetMapStatus(1, ccMenu);
        }
        break;
    }
    case 0x9e: {
        if (lv > 1) {
            worldman->dungeon[game->GetDungeon()]->OpenDoor(game->GetFloor(), game->GetBlock());
        }
        break;
    }
    case 0x9f: {
        if (lv > 1) {
            worldman->dungeon[game->GetDungeon()]->CloseDoor2(game->GetFloor(), game->GetBlock());
        }
        break;
    }
    case 0xa0: {
        ccEvSoundCtrl* snd = (ccEvSoundCtrl*)eot;

        eot = (signed short*)(snd + 1);
        if (lv > 1) {
            ccSndEvRequest(snd->cmd, snd->param0, snd->param1, snd->param2);
        }
        break;
    }
    case 0xa1: {
        ccEvTarget* eos = (ccEvTarget*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = 0;
            int t = 1 << eos->type;

            if (t & 4) {
                ch = GetSpc(eos->code);
            }
            else if (t & 0x18) {
                ch = GetNpc(eos->code);
            }
            else if (t & 0x60) {
                ch = GetEnemy(eos->code);
            }

            if (ch) {
                ch->transDist = 0;
            }
        }
        break;
    }
    case 0xa2: {
        ccEvTarget* eos = (ccEvTarget*)eot;

        eot = (signed short*)(eos + 1);
        if (lv > 1) {
            ccChar* ch = 0;
            int t = 1 << eos->type;

            if (t & 4) {
                ch = GetSpc(eos->code);
            }
            else if (t & 0x18) {
                ch = GetNpc(eos->code);
            }
            else if (t & 0x60) {
                ch = GetEnemy(eos->code);
            }

            if (ch) {
                ch->transDist = 1;
            }
        }
        break;
    }
    case 0xa3: {
        if (lv > 1) {
            game->SetInBattleDist(-1.0f);
            AddOperate(14, 0, 0);
        }
        break;
    }
    // Mail 324 once one town has raised three adult Grunties
    case 0xa8: {
        if (lv > 1 && !saveData->GetMailStatus(324)) {
            for (int town = 1; town < 5; town++) {
                int n = 0;

                for (int type = 0; type < 3; type++) {
                    if (ccPgAdultCheck(town, type) >= 0) {
                        n++;
                    }
                }
                if (n >= 3) {
                    saveData->NewMail(324);
                    break;
                }
            }
        }
        break;
    }
    case 0xa9: {
        if (lv > 1) {
            static ccFileList endingFL[] = {
                { 3, "ending.ccs" },
                { -1, 0 },
            };
            SetPauseFlag(1, game);
            sceVu0FVECTOR zero;
            ZERO_VECTOR(zero);
            sceVu0CopyVector(plw.pw->pos, zero);
            ccLoadFLAdd(endingFL);
            ccStartStaffRoll4();
        }
        break;
    }
    }
}

PC_StoryEventOp(0);
if (fset) {
    ccSetEventBit(grp, ccEventStepBit(ev), true);
}

status = 0;
return ret;
}

void ccEvent::MenuBan()
{
    int i;

    PC_StoryScene();

    puppetShow = 1;

    dneFlag = 1;

    normalCamID = checkCameraID();

    int one = 1;
    SetForbid(one, ccMenu);
    SetTargetForbid(one, ccMenu);

    SetPanelStatus(0, ccMenu);
    SetMapStatus(0, ccMenu);

    ccStoreSpcCondition();

    for (i = 0; i < 3; i++) {
        ccSpcChar* ch = (ccSpcChar*)ccPartyManager.GetMemberChar(i);
        if (ch) {
            int mode = ch->ai->manualSW;
            spcMode[i] = mode;

            ch->ManualModeAI(1);
            ch->ai->SetRemoteCmd(0);
        }
    }

    ccSpcConditionEffectOFF();

    for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
        ccSpcChar* ch = ccSpcManager.GetCharPtr(i);
        if (ch) {
            ccDeleteCmnd(ch);

            ch->ClearCondition((ccSpcParam*)ch->personality);

            ch->transDist = 0;
        }
    }
    PC_StoryKiteListed(0);
}

void ccEvent::MenuClr()
{
    int i;
    puppetShow = 0;

    dneFlag = 0;

    SetForbid(0, ccMenu);
    SetTargetForbid(0, ccMenu);
    SetPanelStatus(1, ccMenu);
    SetMapStatus(1, ccMenu);

    for (i = 0; i < std::ssize(ccSpcManager.registry); i++) {
        ccSpcChar* ch = ccSpcManager.GetCharPtr(i);
        if (ch) {
            if (ch->actNum != 14) {
                ccEntryCmnd(ch);
            }

            ccRestoreSpcCondition(ch);

            ch->ConditionAdjustment();

            ch->transDist = 1;

            ch->skillStatus = ch->skillID = 0;
        }
    }

    PC_StoryKiteListed(1);
    for (i = 0; i < 3; i++) {
        ccSpcChar* ch = (ccSpcChar*)ccPartyManager.GetMemberChar(i);
        if (ch) {
            if (game->area == 0) {
                if (spcMode[i]) {
                    ch->ManualModeAI(1);
                }
                else {
                    ch->ai->manualSW = 0;
                }

                if (i == 0) {
                    ch->ai->manualSW = 0;
                }
            }
            else {
                ch->ai->manualSW = 0;
            }
        }
    }

    ccSpcConditionEffectON();

    menuClrWait = 2;
}

void ccEvent::DispInfo(const char* line0, const char* line1, const char* line2)
{
    auto open = [&](ccMessage& message) {
        message.ChangeInfo(line0, line1, line2, nullptr, -1, -1);
    };
    if (eventMng->enablePhase < 4) {
        Show_Standalone_Message(open, 8);
        return;
    }

    const int status = game->GetStatus();
    const bool desktop = status == 2 || status == 3;
    if (!Wait_For_Event_Menu(desktop, false) || !ccMsg) {
        return;
    }

    auto* message = ccMsg;
    auto* desktop_menu = dtMenu;
    open(*message);
    ccBreathThread(5);
    while (ccMsg == message && (!desktop || dtMenu == desktop_menu)) {
        if (message->Check()) {
            message->Close();
            if (desktop && dtMenu == desktop_menu) {
                desktop_menu->externFlag = 1;
                ccBreathThread(1);
            }
            break;
        }
        ccBreathThread(1);
    }
    ccBreathThread(10);
}

ccSpcChar* ccEvent::GetSpc(int code)
{
    ccSpcChar* ch;

    ch = 0;

    if (code >= 0) {
        for (int i = 0; i < std::ssize(ccSpcManager.registry); i++) {
            if (code == ccSpcManager.registry[i].id) {
                ch = ccSpcManager.registry[i].charPtr;
                break;
            }
        }
        int place = ch ? -1 : EvMemberPlace(code); // none of the cast member's own: a stand-in (EvMemberPlace)
        if (place > 0) {
            ch = (ccSpcChar*)ccPartyManager.GetMemberChar(place);
        }
    }
    else {
        int n;
        code = ccPartyManager.GetMemberID(n = -code);
        if (code >= 0) {
            for (int i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                if (code == ccSpcManager.registry[i].id) {
                    ch = ccSpcManager.registry[i].charPtr;
                    break;
                }
            }
        }
    }
    return ch;
}

ccEntryObj* ccEvent::GetNpc(int code)
{
    ccEntryObj* ch;
    ccEntryObj* ret;
    int t;
    int i;

    ch = g_entCtrl->npcHead;
    ret = 0;

    if (code == 29 || code == 158) {
        t = 0x10;
    }
    else {
        t = 8;
    }

    for (i = 0; i < g_entCtrl->npcNum; i++) {
        if ((t & ch->base->type) && code == ch->base->id) {
            ret = ch;
            break;
        }
        ch = ch->next;
    }
    return ret;
}

ccEntryObj* ccEvent::GetEnemy(int code)
{
    ccEntryObj* ch;
    ccEntryObj* ret;
    int i;

    ch = g_entCtrl->enHead;
    ret = 0;
    for (i = 0; i < g_entCtrl->enNum; i++) {
        if ((ch->GetBaseParam()->type & 0x60) && code == ch->GetBaseParam()->id) {
            ret = ch;
            break;
        }
        ch = ch->next;
    }
    return ret;
}

int ccEvent::AddTarget(ccEvTarget* e)
{
    int ret = -1;
    for (int i = 0; i < std::ssize(target); i++) {
        ccEvTarget* t = GetTarget(i);
        if (t->type == e->type && t->code == e->code) {
            return -1;
        }
    }
    for (int i = 0; i < std::ssize(target); i++) {
        ccEvTarget* t = GetTarget(i);
        if (t->type == -1) {
            *t = *e;
            ret = 0;
            break;
        }
    }
    return ret;
}

void ccEvent::DelTarget(ccEvTarget* e)
{
    int i;
    ccEvTarget* t;

    for (i = 0; i < std::ssize(target); i++) {
        t = GetTarget(i);
        if (t->type == e->type && t->code == e->code) {
            t->type = -1;
            t->code = -1;
            break;
        }
    }
}

int ccEvent::AddEntry(ccEvEntry* e)
{
    int ret;
    int i;
    ccEvEntry* ent;

    ret = -1;
    for (i = 0; i < std::ssize(entry); i++) {
        ent = GetEntry(i);
        if (ent->type == -1) {
            *ent = *e;
            ret = 0;
            break;
        }
    }
    return ret;
}

int ccEvent::AddEntryMc(ccEvEntryMc* e)
{
    int ret;
    int i;
    ccEvEntryMc* ent;

    ret = -1;
    for (i = 0; i < std::ssize(entryMc); i++) {
        ent = GetEntryMc(i);
        if (ent->type == -1) {
            *ent = *e;
            ret = 0;
            break;
        }
    }
    return ret;
}

void ccEvent::AddAreaCode(ccEvAreaCode* e)
{
    for (int i = 0; i < std::ssize(areaCode); i++) {
        ccEvAreaCode* ac = GetAreaCode(i);
        if (ac->code == e->code && ac->except == e->except) {
            return;
        }
    }
    for (int i = 0; i < std::ssize(areaCode); i++) {
        ccEvAreaCode* ac = GetAreaCode(i);
        if (ac->code < 0) {
            *ac = *e;

            break;
        }
    }
}

void ccEvent::DelAreaCode(ccEvAreaCode* e)
{
    int i;
    ccEvAreaCode* ent;

    for (i = 0; i < std::ssize(areaCode); i++) {
        if (areaCode[i].code == e->code && areaCode[i].except == e->except) {
            ent = &areaCode[i];

            ent->code = -1;
            ent->except = -1;
        }
    }
}

int ccEvent::CheckAreaCode(signed short c0, signed short c1, signed short c2)
{
    int ret;
    int i;
    ccEvAreaCode* t;
    int ac;
    int bc;
    int cc;
    int sv;
    EVENTAREA_INFO* info;
    WORDPARAM* a;
    WORDPARAM* b;
    WORDPARAM* c;
    areaCodeSet[0] = c0;
    areaCodeSet[1] = c1;
    areaCodeSet[2] = c2;
    ret = 1;

    for (i = 0; i < std::ssize(areaCode); i++) {
        t = GetAreaCode(i);

        sv = cc = bc = ac = -1;
        if (t->code >= 0) {
            info = worldman->GetEventAreaInfo(t->code);
            a = worldman->GetWordParamFromEvCode(t->code, 0);
            b = worldman->GetWordParamFromEvCode(t->code, 1);
            c = worldman->GetWordParamFromEvCode(t->code, 2);
            ac = a->ID;
            bc = b->ID;
            cc = c->ID;
            sv = info->server;
        }

        if (t->except == 0) {
            if (ac == c0 && bc == c1 && cc == c2 && sv == game->GetServer()) {
                ret = 0;
            }
        }
        else if (t->except == 1) {
            if (ac != c0 || bc != c1 || cc != c2 || sv != game->GetServer()) {
                ret = 0;
            }
        }
    }
    return ret;
}

int ccEvent::CheckOperate(int num, int flag)
{
    PC_StoryOperate(num, flag);
    if (num < 0) {
        return 1;
    }
    if (!flag && operateSet < 0) {
        operateSet = num;
    }
    if (num == 9 && cmndTarget) {
        operateTarget = cmndTarget;
        for (const auto& candidate : target) {
            if (Matches_Target(operateTarget, candidate)) {
                return 0;
            }
        }
    }
    return !(operate & Operation_Bit(num));
}

void ccEvent::AddOperate(int num, int except, int sf)
{
    operate |= Operation_Mask(num, except, sf);
}

void ccEvent::DelOperate(int num, int except, int sf)
{
    operate &= ~Operation_Mask(num, except, sf);
}

void ccEvent::SetEventPos(int floor, int block, int posnum, float dirc, float* pos)
{
    for (int i = 0; i < std::ssize(evPos); i++) {
        ccEvPos* ep = GetEvPos(i);
        if (ep->posnum < 0) {
            ep->floor = floor;
            ep->block = block;
            ep->posnum = posnum;
            ep->dirc = dirc;
            sceVu0CopyVector(ep->pos, pos);
            ep->pos[3] = 1.0f;
            break;
        }
    }
}

void ccEvent::SetEventPoint(int floor, int block, int evnum)
{
    int i;
    ccEvPoint* ep;

    for (i = 0; i < std::ssize(evPoint); i++) {
        ep = this->GetEvPoint(i);
        if (evPoint[i].evnum < 0) {
            ep->floor = floor;
            ep->block = block;
            ep->evnum = evnum;
            break;
        }
    }
}

// Camera angles are 1/65536-turn units; the dynamic timestep's sub-unit steps are made in radians.
static inline float PcUnitsRad(float units)
{
    return units * (3.1415927f / 32768.0f);
}

static inline float PcWrapRad(float r)
{
    while (r > 3.1415927f) {
        r -= 6.2831855f;
    }

    while (r < -3.1415927f) {
        r += 6.2831855f;
    }

    return r;
}

// The right stick's turn and tilt: whole units as retail, radians under the dynamic timestep (a slight tilt is
// under one unit per rendered frame).
static void PcStickCam(ccEvCamCtrl& cam, float dt)
{
    if (!PC_DynamicTimestepActive()) {
        short pow;
        short r;

        pow = 2.0f * sinf(ccSys->pad[0].dircR) * ccSys->pad[0].powR;
        if (camRevLR) {
            pow = -pow;
        }

        cam.rot[1] = DEG2RAD(RAD2DEG(cam.rot[1]) - pow);
        pow = 2.0f * cosf(ccSys->pad[0].dircR) * ccSys->pad[0].powR;
        if (camRevUD) {
            pow = -pow;
        }

        r = RAD2DEG(cam.rot[0]);
        r -= pow;
        if (r < 0x7FFF && r > 0x1FFF) {
            r = 0x1FFF;
        }

        if (r < 0x380) {
            r = 0x380;
        }

        cam.rot[0] = DEG2RAD(r);
        return;
    }

    float pow = 2.0f * sinf(ccSys->pad[0].dircR) * ccSys->pad[0].powR * dt;

    if (camRevLR) {
        pow = -pow;
    }

    cam.rot[1] = PcWrapRad(cam.rot[1] - PcUnitsRad(pow));
    pow = 2.0f * cosf(ccSys->pad[0].dircR) * ccSys->pad[0].powR * dt;
    if (camRevUD) {
        pow = -pow;
    }

    cam.rot[0] -= PcUnitsRad(pow);
    if (cam.rot[0] > DEG2RAD(0x1FFF)) {
        cam.rot[0] = DEG2RAD(0x1FFF);
    }

    if (cam.rot[0] < DEG2RAD(0x380)) {
        cam.rot[0] = DEG2RAD(0x380);
    }
}

// The mouse camera in the tutorial's camera lesson (cpCtrl 5 and 6, issue #10): the lesson turns its own camera, not
// the field's (camera.cpp), so the mouse is applied here as there, by the change it makes (sub-unit turns kept), and
// counts toward the lesson. zoom: the wheel moves the camera in and out (the zoom step).
static void PcMouseCam(ccEvCamCtrl& cam, bool zoom)
{
    short yaw = RAD2DEG(cam.rot[1]);
    short pitch = RAD2DEG(cam.rot[0]);
    const short yaw0 = yaw, pitch0 = pitch;
    float dist = cam.dist;
    PC_MouseCamera(&yaw, &pitch, zoom ? &dist : 0, camCtrlType ? 1 : 0);
    cam.rot[1] = PcWrapRad(cam.rot[1] + PcUnitsRad((float)(short)(yaw - yaw0)));
    int r = RAD2DEG(cam.rot[0]) + (short)(pitch - pitch0);
    cam.rot[0] = DEG2RAD(r > 0x1FFF ? 0x1FFF : r < 0x380 ? 0x380 : r);
    cam.dist = dist;
}

// A frame's share of v: 1/rate of it as retail (divided: x * (1 / rate) can differ in the last bit), dt/rate of
// it under the dynamic timestep.
static inline void PcCamEase(float* v, float rate, float dt)
{
    if (PC_DynamicTimestepActive()) {
        float step = dt < rate ? (dt / rate) : 1.0f;

        v[0] *= step;
        v[1] *= step;
        v[2] *= step;
    }
    else {
        v[0] /= rate;
        v[1] /= rate;
        v[2] /= rate;
    }
}

void ccEvent::CamCtrl()
{
    EventCamCtrlScratch* s;
    if (cam.vpCtrl == 8) {
        CamzCtrl();
        return;
    }
    if (cam.vpCtrl == 9) {
        CamzInpCtrl();
        return;
    }

    s = static_cast<EventCamCtrlScratch*>(ccSpadAlloc(sizeof(EventCamCtrlScratch)));

    if (cam.vpCtrl == 1) {
        ccChar* ch = 0;
        int t = 1 << cam.charType;
        if (t & 4) {
            ch = GetSpc(cam.charID);
        }
        else if (t & 0x18) {
            ch = GetNpc(cam.charID);
        }
        else if (t & 0x60) {
            ch = GetEnemy(cam.charID);
        }
        else {
            ch = ccCheckTargetTypeId(t, cam.charID);
        }
        if (!ch) {
            ch = ccPartyManager.GetMemberChar(0);
        }
        sceVu0CopyVector(cam.vpTarget, ch->pos);
        cam.vpTarget[2] += cam.height;
    }

    float dt = PC_DtScale();

    if (cam.vpRate) {
        sceVu0SubVector(s->view, cam.vpTarget, cam.vp);
        PcCamEase(s->view, cam.vpRate, dt);
        sceVu0AddVector(cam.vp, cam.vp, s->view);
        cam.vp[3] = 1.0f;
        cam.vpRate -= dt;
        if (cam.vpRate < 0.0f) {
            cam.vpRate = 0.0f;
        }
    }
    else {
        sceVu0CopyVector(cam.vp, cam.vpTarget);
    }
    sceVu0CopyVector(s->view, cam.vp);

    cameraSetView(s->view, camID);

    switch (cam.cpCtrl) {
    case 3:
        // The orbit turns rotTarget[1], which the command sets to its start angle; the sub-unit turn is carried.
        if (PC_DynamicTimestepActive()) {
            cam.rotTarget[1] += (short)PC_StepFrac((float)RAD2DEG(cam.cpRate) * dt, &cam.pcOrbitFrac);
        }
        else {
            cam.rotTarget[1] += RAD2DEG(cam.cpRate);
        }

        cam.rot[0] = DEG2RAD(cam.rotTarget[0]);
        cam.rot[1] = DEG2RAD(cam.rotTarget[1]);
        cam.dist = cam.distTarget;
        break;
    case 2:

        if (cam.cpRate) {
            s->rot[0] = DEG2RAD(cam.rotTarget[0]) - cam.rot[0];
            if (s->rot[0] > 3.1415927f) {
                s->rot[0] = -(6.2831855f - s->rot[0]);
            }
            else if (s->rot[0] < -3.1415927f) {
                s->rot[0] = 6.2831855f + s->rot[0];
            }
            s->rot[1] = DEG2RAD(cam.rotTarget[1]) - cam.rot[1];
            if (s->rot[1] > 3.1415927f) {
                s->rot[1] = -(6.2831855f - s->rot[1]);
            }
            else if (s->rot[1] < -3.1415927f) {
                s->rot[1] = 6.2831855f + s->rot[1];
            }
            s->rot[2] = cam.distTarget - cam.dist;
            PcCamEase(s->rot, cam.cpRate, dt);
            cam.rot[0] += s->rot[0];
            if (s->rot[0] > 1.5707964f) {
                s->rot[0] = -(3.1415927f - s->rot[0]);
            }
            else if (s->rot[0] < 1.5707964f) {
                s->rot[0] = 3.1415927f + s->rot[0];
            }
            cam.rot[1] += s->rot[1];
            if (s->rot[1] > 1.5707964f) {
                s->rot[1] = -(3.1415927f - s->rot[1]);
            }
            else if (s->rot[1] < 1.5707964f) {
                s->rot[1] = 3.1415927f + s->rot[1];
            }
            cam.dist += s->rot[2];
            cam.cpRate -= dt;
            if (cam.cpRate < 0.0f) {
                cam.cpRate = 0.0f;
            }
        }
        else {
            cam.rot[0] = DEG2RAD(cam.rotTarget[0]);
            cam.rot[1] = DEG2RAD(cam.rotTarget[1]);
            cam.dist = cam.distTarget;
        }
        break;
    case 4:
        break;
    case 5:
        if (camCtrlType) {
            short pow = 0;
            if (ccSys->pad[0].direct & 8) {
                if (ccSys->pad[0].pow[9] > 10) {
                    pow += (ccSys->pad[0].pow[9] - 10) * 2 + 0x180;
                }
                else if (!ccSys->pad[0].pow[9]) {
                    pow += 500;
                }
            }

            if (ccSys->pad[0].direct & 4) {
                if (ccSys->pad[0].pow[8] > 10) {
                    pow += -0x180 - (ccSys->pad[0].pow[8] - 10) * 2;
                }
                else if (!ccSys->pad[0].pow[8]) {
                    pow -= 500;
                }
            }

            if (camRevLR) {
                pow = -pow;
            }

            if (PC_DynamicTimestepActive()) {
                cam.rot[1] = PcWrapRad(cam.rot[1] + PcUnitsRad((float)pow * dt));
            }
            else {
                cam.rot[1] = DEG2RAD(pow + RAD2DEG(cam.rot[1]));
            }

            cam.rot[0] = DEG2RAD(0x5E8);
        }
        else {
            PcStickCam(cam, dt);
        }
        PcMouseCam(cam, false);

        break;
    case 6:

        if (camCtrlType) {
            short pow = 0;
            if (ccSys->pad[0].direct & 8) {
                if (ccSys->pad[0].pow[9] > 10) {
                    pow += (ccSys->pad[0].pow[9] - 10) * 2 + 0x180;
                }
                else if (!ccSys->pad[0].pow[9]) {
                    pow += 500;
                }
            }

            if (ccSys->pad[0].direct & 4) {
                if (ccSys->pad[0].pow[8] > 10) {
                    pow += -0x180 - (ccSys->pad[0].pow[8] - 10) * 2;
                }
                else if (!ccSys->pad[0].pow[8]) {
                    pow -= 500;
                }
            }

            if (camRevLR) {
                pow = -pow;
            }

            if (PC_DynamicTimestepActive()) {
                cam.rot[1] = PcWrapRad(cam.rot[1] + PcUnitsRad((float)pow * dt));
            }
            else {
                cam.rot[1] = DEG2RAD(pow + RAD2DEG(cam.rot[1]));
            }

            cam.rot[0] = DEG2RAD(0x5E8);

            float powUD = ccSys->pad[0].powR * cosf(ccSys->pad[0].dircR);

            if (fabs(powUD) > 64.0) {
                if (powUD > 0.0f) {
                    powUD -= 32.0f;
                }
                else {
                    powUD += 32.0f;
                }

                powUD *= 0.4f * dt;
                if (camRevUD) {
                    powUD = -powUD;
                }
                cam.dist += powUD;
            }
        }
        else {
            PcStickCam(cam, dt);
            if (ccSys->pad[0].direct & saveData->assignPADcamIn) {
                float pow = 30.0f;

                if (ccSys->pad[0].pow[9] > 128) {
                    pow += 0.75f * (ccSys->pad[0].pow[9] - 128);
                }
                else if (!ccSys->pad[0].pow[9]) {
                    pow += 95.25f;
                }

                cam.dist -= pow * dt;
            }

            if (ccSys->pad[0].direct & saveData->assignPADcamOut) {
                float pow = 30.0f;

                if (ccSys->pad[0].pow[11] > 128) {
                    pow += 0.75f * (ccSys->pad[0].pow[11] - 128);
                }
                else if (!ccSys->pad[0].pow[11]) {
                    pow += 95.25f;
                }

                cam.dist += pow * dt;
            }
        }
        PcMouseCam(cam, true);
        if (cam.dist < 280.0f) {
            cam.dist = 280.0f;
        }
        if (cam.dist > 1950.0f) {
            cam.dist = 1950.0f;
        }
        break;
    case 7: {
        short tr1;
        short r0;
        short r1;
        short dv;
        sceVu0CopyVector(s->rot, plw.pw->dirc);
        tr1 = RAD2DEG(s->rot[2]);

        r0 = RAD2DEG(cam.rot[0]);
        r1 = RAD2DEG(cam.rot[1]);
        dv = tr1 - r1;

        if (abs(dv) > 0x5000) {
            if (dv > 0) {
                dv = 0x5000;
            }
            else {
                dv = -0x5000;
            }
        }
        if (abs(dv) < 0x80) {
            if (dv > 0) {
                dv = 0x80;
            }
            else {
                dv = -0x80;
            }
        }

        float k = PC_DampFactor(0.25f, dt); // 0.25f when the dynamic timestep is off

        if (PC_DynamicTimestepActive()) {
            cam.rot[1] = PcWrapRad(cam.rot[1] + PcUnitsRad((float)dv * k));
            if (abs((short)(tr1 - RAD2DEG(cam.rot[1]))) < 33) {
                cam.rot[1] = DEG2RAD(tr1);
            }

            cam.rot[0] += PcUnitsRad((float)(0x5E8 - r0) * k);
            if (abs((short)(0x5E8 - RAD2DEG(cam.rot[0]))) < 0x80) {
                cam.rot[0] = DEG2RAD(0x5E8);
            }
        }
        else {
            r1 += (short)(dv >> 2);
            if (abs(tr1 - r1) < 33) {
                r1 = tr1;
            }
            r0 += (short)((0x5E8 - r0) >> 2);
            if (abs(0x5E8 - r0) < 0x80) {
                r0 = 0x5E8;
            }
            cam.rot[0] = DEG2RAD(r0);
            cam.rot[1] = DEG2RAD(r1);
        }

        if (fabs(970.0f - cam.dist) < 4.0) {
            cam.dist = 970.0f;
        }

        cam.dist += k * (970.0f - cam.dist);
        break;
    }
    }

    if (cam.cpCtrl != 4) {
        ZERO_VECTOR(s->pos);
        s->pos[1] = cam.dist;
        sceVu0UnitMatrix(s->m);
        sceVu0RotMatrixX(s->m, s->m, cam.rot[0]);
        sceVu0RotMatrixZ(s->m, s->m, cam.rot[1]);
        sceVu0ApplyMatrix(s->pos, s->m, s->pos);
        sceVu0AddVector(s->pos, s->view, s->pos);

        cameraSetPos(s->pos, camID);
    }

    sceVu0CopyVector(cam.cp, s->pos);

    cameraGetRot(s->rot, camID);
    cameraSetRot(s->rot, camID);

    ccSpadFree(s);
}

void ccEvent::CamzCtrl()
{
    ccEvCamz* lzp;
    EventCamzCtrlScratch* s;
    sceVu0FVECTOR cp;
    sceVu0FVECTOR vp;
    sceVu0FVECTOR vo;
    sceVu0FVECTOR vd;
    sceVu0FMATRIX mm;
    float dz;
    float dd;
    s = static_cast<EventCamzCtrlScratch*>(ccSpadAlloc(sizeof(EventCamzCtrlScratch)));

    lzp = &cam.zcam[0];
    if (cam.zcam[0].rate) {
        CamzMovMain(lzp);
    }
    else {
        sceVu0CopyVector(lzp->now, lzp->target);
    }

    sceVu0CopyVector(s->view, lzp->now);
    cameraSetView(s->view, camID);

    sceVu0CopyVector(cam.vp, lzp->now);

    lzp = &cam.zcam[1];
    if (cam.zcam[1].rate) {
        CamzMovMain(lzp);
    }
    else {
        sceVu0CopyVector(lzp->now, lzp->target);
    }

    sceVu0CopyVector(s->pos, lzp->now);
    cameraSetPos(s->pos, camID);

    sceVu0CopyVector(cam.cp, lzp->now);

    // Apply the camera shake, as cameraSet does for the field camera
    sceVu0SubVector(vo, activeCamPtr->view, activeCamPtr->pos);
    vo[2] = 0.0f;
    dz = atan2(vo[0], -1.0f * vo[1]);
    sceVu0UnitMatrix(mm);
    sceVu0RotMatrixZ(mm, mm, dz);
    sceVu0MulMatrix(mm, mm, vibrateMatrix);
    sceVu0ApplyMatrix(vo, mm, vibrateOffset);
    sceVu0ScaleVector(vo, vo, 0.5f);
    sceVu0SubVector(vd, activeCamPtr->view, activeCamPtr->pos);
    dd = sqrtf(sceVu0InnerProduct(vd, vd));
    if (dd < 280.0f) {
        dd = dd / 280.0f;
    }
    else {
        dd = 1.0f;
    }
    sceVu0AddVector(cp, activeCamPtr->pos, vo);
    sceVu0AddVector(vp, activeCamPtr->view, vo);
    sceVu0ScaleVector(vo, vo, dd);
    sceVu0AddVector(vp, vp, vo);
    cameraSetView(vp, camID);
    cameraSetPos(cp, camID);

    cameraGetRot(s->pos, camID);
    cameraSetRot(s->pos, camID);
    ccSpadFree(s);
}

void ccEvent::CamzMovMain(ccEvCamz* lzp)
{
    float lper;
    EventCamzMoveScratch* s;
    float dt = PC_DtScale();

    s = static_cast<EventCamzMoveScratch*>(ccSpadAlloc(sizeof(EventCamzMoveScratch)));

    if (lzp->cnt < lzp->rate) {
        lzp->cnt += dt;
        if (lzp->cnt > lzp->rate) {
            lzp->cnt = lzp->rate;
        }
    }
    float rate = lzp->rate;
    lper = lzp->cnt / rate;

    switch (lzp->spdType) {
    default:
    case 0:
    case 1:
        sceVu0SubVector(s->pos, lzp->target, lzp->now);
        if (PC_DynamicTimestepActive()) {
            float step = (lzp->spdType == 1) ? PC_DampFactor(1.0f / rate, dt) : (dt < rate ? (dt / rate) : 1.0f);

            s->pos[0] *= step;
            s->pos[1] *= step;
            s->pos[2] *= step;
        }
        else {
            s->pos[0] /= rate;
            s->pos[1] /= rate;
            s->pos[2] /= rate;
        }

        sceVu0AddVector(lzp->now, lzp->now, s->pos);
        lzp->now[3] = 1.0f;

        if (lzp->spdType != 1) {
            lzp->rate -= dt;
            if (lzp->rate < 0.0f) {
                lzp->rate = 0.0f;
            }
        }
        break;

    case 2:
        lper = sinf(3.1415927f * (0.5f * lper));

        sceVu0SubVector(s->pos, lzp->target, lzp->start);

        s->pos[0] *= lper;
        s->pos[1] *= lper;
        s->pos[2] *= lper;
        sceVu0AddVector(lzp->now, lzp->start, s->pos);

        lzp->now[3] = 1.0f;
        break;

    case 3:
        sceVu0SubVector(s->pos, lzp->target, lzp->start);
        s->pos[0] *= lper;
        s->pos[1] *= lper;
        s->pos[2] *= lper;
        sceVu0AddVector(lzp->now, lzp->start, s->pos);
        lzp->now[3] = 1.0f;
        break;
    }

    ccSpadFree(s);
}

void ccEvent::CamzInpCtrl()
{
    ccEvCamz* lzp;
    EventCamzCtrlScratch* s;

    s = static_cast<EventCamzCtrlScratch*>(ccSpadAlloc(sizeof(EventCamzCtrlScratch)));

    lzp = &cam.zcam[0];
    if (cam.zcam[0].rate) {
        CamzInpMain(lzp);
    }
    else {
        sceVu0CopyVector(lzp->now, lzp->target);
    }

    sceVu0CopyVector(s->view, lzp->now);
    cameraSetView(s->view, camID);

    sceVu0CopyVector(cam.vp, lzp->now);

    lzp = &cam.zcam[1];
    if (cam.zcam[1].rate) {
        CamzInpMain(lzp);
    }
    else {
        sceVu0CopyVector(lzp->now, lzp->target);
    }

    sceVu0CopyVector(s->pos, lzp->now);
    cameraSetPos(s->pos, camID);

    sceVu0CopyVector(cam.cp, lzp->now);

    cameraGetRot(s->pos, camID);
    cameraSetRot(s->pos, camID);
    ccSpadFree(s);
}

void ccEvent::CamzInpMain(ccEvCamz* lzp)
{
    float lper0;
    float lper1;
    int lnum;
    float i;
    EventCamzSplineScratch* s;
    s = static_cast<EventCamzSplineScratch*>(ccSpadAlloc(sizeof(EventCamzSplineScratch)));

    if (lzp->cnt < lzp->rate) {
        lzp->cnt += PC_DtScale();
        if (lzp->cnt > lzp->rate) {
            lzp->cnt = lzp->rate;
        }
    }
    lper0 = lzp->cnt / lzp->rate;

    lper1 = (lzp->inpNum - 1) * lper0;
    lnum = (int)lper1;

    switch (lzp->spdType) {
    case 4:

        lnum--;

        if (lnum < 0) {
            lnum = 0;
        }

        if (lnum > lzp->inpNum - 4) {
            lnum = lzp->inpNum - 4;
        }

        i = lnum;
        lper1 -= i;
        lper1 /= 3.0f;

        eneSplineB(lzp->now, lzp->inpPos[lnum], lzp->inpPos[lnum + 1], lzp->inpPos[lnum + 2], lzp->inpPos[lnum + 3], lper1);

        break;
    default:
    case 5:
        lnum--;

        if (lnum < 0) {
            lnum = 0;

            sceVu0SubVector(s->p0, lzp->inpPos[lnum + 1], lzp->inpPos[lnum + 2]);
            sceVu0AddVector(s->p0, s->p0, lzp->inpPos[lnum + 1]);
            sceVu0CopyVector(s->p1, lzp->inpPos[lnum]);
            sceVu0CopyVector(s->p2, lzp->inpPos[lnum + 1]);
            sceVu0CopyVector(s->p3, lzp->inpPos[lnum + 2]);
        }
        else if (lnum > lzp->inpNum - 4) {
            i = 1.0f + lnum;
            lper1 -= i;

            sceVu0CopyVector(s->p0, lzp->inpPos[lnum]);
            sceVu0CopyVector(s->p1, lzp->inpPos[lnum + 1]);
            sceVu0CopyVector(s->p2, lzp->inpPos[lnum + 2]);
            sceVu0SubVector(s->p3, lzp->inpPos[lnum + 1], lzp->inpPos[lnum + 2]);
            sceVu0AddVector(s->p3, s->p3, lzp->inpPos[lnum + 2]);
        }
        else {
            i = 1.0f + lnum;
            lper1 -= i;

            sceVu0CopyVector(s->p0, lzp->inpPos[lnum]);
            sceVu0CopyVector(s->p1, lzp->inpPos[lnum + 1]);
            sceVu0CopyVector(s->p2, lzp->inpPos[lnum + 2]);
            sceVu0CopyVector(s->p3, lzp->inpPos[lnum + 3]);
        }
        eneSplineH(lzp->now, s->p0, s->p1, s->p2, s->p3, lper1, lzp->inpAlpha);
        break;
    }

    ccSpadFree(s);
}

static void ccThCameraExecute(ccTscb* tscb)
{
    tscb->name = "EV CAM EXEC";
    changeCamera(3);
    for (;;) {
        eventMng->CamCtrl();

        tscb->Breath(1);
    }
}

static void ccThEvHold(ccTscb* tscb)
{
    int cate;
    int id;
    tscb->name = "EVENT HOLD";
    tscb->mask |= CC_TH_FIXED;
    cate = tscb->GetParamValue(0);
    id = tscb->GetParamValue(1);
    for (;;) {
        tscb->Breath(1);

        switch (cate) {
        case 5:
        case 6: {
            ccEntryObj* lobj = g_entCtrl->enHead;
            int num = g_entCtrl->enNum;
            if (num) {
                for (int i = 0; i < num; i++) {
                    ccCharBaseParam* bp = lobj->GetBaseParam();
                    if ((bp->type & (1 << cate)) && bp->id == id) {
                        lobj->EntryAffect(0, 5, 0, 0, 0);
                        if (id == 130) {
                            sceVu0FVECTOR pos0;
                            sceVu0FVECTOR pos1;
                            sceVu0CopyVector(pos0, plw.pw->pos);
                            sceVu0CopyVector(pos1, lobj->pos);
                            pos0[2] = ccGetDirc(pos1, pos0);
                            pos0[0] = 0.0f;
                            pos0[1] = 0.0f;
                            pos0[3] = 1.0f;
                            sceVu0CopyVector(lobj->dirc, pos0);
                        }
                    }
                    lobj = lobj->next;
                }
            }
            break;
        }
        case 7: {
            ccTscb* bossTscb = eventMng->bossTscb;
            if (id == eventMng->GetBossEntry() && bossTscb) {
                if (bossTscb->param[0]) {
                    ccChar* ch = ccCheckTargetTypeId(1 << cate, id);
                    ch->EntryAffect(0, 5, 0, 0, 0);
                }
            }

            break;
        }
        default:
            for (;;) {
                tscb->Breath(1);
            }
        }
    }
}

// Scenes started (ccStartThEvent), for the facts (PC_StoryFactsSend): the top page and the desktop
// are one place to the server's story, yet each load completes the events finished before it.
static int s_pc_scene_starts;
int PC_StorySceneStarts() { return s_pc_scene_starts; } // (net_story.cpp: a new load's phases are held anew)

void ccStartThEvent()
{
    s_pc_scene_starts++;
    s_pc_volume_change = false; // (a new scene: the next volume's, or a reload)
    PC_StoryKiteReset(); // (a new scene enters Kite on the target list again: an event's 0x37
                           // taking him off lasts only its scene; else G218's field stayed shut)
    eventMng->registNpcNum = 0;

    eventMng->Init();

    ccClearGtHack();

    for (int group = 0; group < std::ssize(eventTbl) * imoq::kEventBankSize; group++) {
        if (ccEventWordValue(group) & imoq::kEventLockedBit) {
            ccEventWord(group) |= imoq::kEventCompleteBit;
        }
    }
}

void ccEnableThEvent(int lv)
{
    eventMng->enablePhase = lv;
    switch (lv) {
    case 0:
        for (;;) {
            int ph = eventMng->GetEnablePhase();
            if (ph == 1 || ph < 0) {
                break;
            }
            ccBreathThread(1);
        }
        break;
    case 2:
        for (;;) {
            int ph = eventMng->GetEnablePhase();
            if (ph == 3 || ph < 0) {
                break;
            }
            ccBreathThread(1);
        }
        break;
    }
}

void ccDisableThEvent()
{
    SetEnablePhase(eventMng, -1);
}

void ccStartEvent(int vol, int sf)
{
    int i;
    int grp;

    // Counts on from the clears already recorded
    for (i = SaveOf()->clearFlag + 1; i < vol; i++) {
        SaveOf()->clearFlag++;
    }
    grp = 0;
    if (vol >= 2) {
        for (grp = 0; grp < 50; grp++) {
            ccEventFlagSet(grp);
        }
        if (!sf) {
            SaveOf()->eventFlag[62] |= 0x4000000000000000L;
        }
        else {
            for (grp = 50; grp < 100; grp++) {
                ccEventFlagSet(grp);
            }
        }
        grp = 100;
    }
    if (vol >= 3) {
        SaveOf()->crisis = 1;

        for (grp = 100; grp < 150; grp++) {
            ccEventFlagSet(grp);
        }
        if (!sf) {
            saveData->eventFlag[163] |= 0x4000000000000000L;
        }
        else {
            for (grp = 150; grp < 200; grp++) {
                ccEventFlagSet(grp);
            }
        }
        grp = 200;
    }
    if (vol >= 4) {
        for (grp = 200; grp < 250; grp++) {
            ccEventFlagSet(grp);
        }
        if (!sf) {
            saveData->eventFlag[263] |= 0x4000000000000000L;
        }
        else {
            for (grp = 250; grp < 300; grp++) {
                ccEventFlagSet(grp);
            }
        }
        grp = 300;
    }
    ccEventWord(grp) |= 0x4000000000000000L;
}

void ccEventStream(int num, int mf)
{
    unsigned int bgcol;
    ccTscb* tsmStrm;
    ccStream* ccs;
    ccEvMsgData* sm;
    ccLayer* msgLayer;
    ccMsgData m{};
    bgcol = ccSys->bgColor;
    ccSys->SetClearColor(0);

    tsmStrm = ccStartThread(ccThExecuteStream, 33, 0x1000);
    tsmStrm->SetParam(0, num);

    // The stream is only there while it plays, and its playing state (8) only while it plays: this
    // fiber runs on ticks, so a scene skipped at once (a test boot's) can start and end (0x20)
    // between two of them, unseen
    while (!(ccs = ccGetStreamAdrs()) && tsmStrm->param[0] != -1) {
        ccBreathThread(1);
    }

    while (ccs && ccGetStreamAdrs() == ccs && !(ccs->state & (8 | 0x20))) {
        ccBreathThread(1);
    }

    sm = 0;
    if (mf) {
        sm = ccGetStreamMessages(num, saveData->parodyFlag);
    }

    if (sm) {
        msgLayer = new ccLayer(242, 0);
        msgLayer->view->SetFrame(0.0f, 0.0f, 512.0f, 384.0f, 256.0f, 192.0f, 1.0f, 0.85714287f);
        ccInitMenuWindow(msgLayer);
        ccMsg = new ccMessage;
        ccMsg->layer = msgLayer;
    }

    {
        PcRenderRateFiberScope pcRenderScope;
        for (;;) {
            if (tsmStrm->param[0] == -1) {
                if (sm) {
                    ccMsg->Close();
                }
                break;
            }

            if (sm) {
                int msg = ccGetStreamDemoMsg();
                if (msg == -1) {
                    ccMsg->Close();
                }
                else if (msg != -2) {
                    ccEvMsgData* smn = &sm[msg];

                    if (saveData->strWinMode || (smn->emode & 0x800)) {
                        m.emode = 512;
                        m.str[0] = 0;
                        m.str[1] = ccKanjiStrSeparate(smn->str, 0);
                        m.str[2] = ccKanjiStrSeparate(smn->str, 1);
                        m.str[3] = ccKanjiStrSeparate(smn->str, 2);
                        ccMsg->Change(&m, smn->GetName(), -1, -1);
                    }
                }
                ccLayer::active = msgLayer;
                ccMsg->Disp();
                menuWin->Trans();
            }
            ccBreathThread(1);
        }
    }

    ccDeleteThread(tsmStrm);

    if (sm) {
        ccBreathThread(3);
        delete ccMsg;
        delete menuWin;
        delete msgLayer;
    }

    ccSys->SetClearColor(bgcol & 0xFFFFFF);
}

void ccThEvent(ccTscb* tscb)
{
    tscb->name = "EVENT";
    tscb->mask |= 3 | CC_TH_FIXED;
    for (;;) {
        ClearOperateState(eventMng);
        ClearAreaCodeSet(eventMng);
        tscb->Breath(1);

        if (game->status == 5 && eventMng->enablePhase >= 4) {
            if (compulsionGameOver) {
                continue;
            }
            // The Grunty race holds events too
            if (gusoRace) {
                continue;
            }
        }
        if (game->GetStatus() == 5 && !game->gameCntStop && eventMng->enablePhase >= 4) {
            for (int i = 1; i < 3; i++) {
                int id = ccPartyManager.GetMemberID(i);

                if (id > 0 && !PC_NetMemberSlot(i)) { // another player's isn't the cast member's time
                    saveData->UpdatePartyTime(id);
                    if (saveData->GetPartyTime(id) % 7560 == 0) {
                        saveData->AddFriendship(id, 1);
                    }
                }
            }
        }

        if (eventMng->enablePhase < 0) {
            continue;
        }
        eventMng->actEvent = -1;

        PC_StoryJump(); // port/game/debug_tools.cpp: --story-to, once in a town
        {
            int cgrp, cev;

            while (PC_StoryCatchUpNext(&cgrp, &cev)) {
                eventCatchUp(cgrp, cev);
            }
        }

        if (PC_StoryFollowing()) {
            int grp, ev;

            while (PC_StoryNext(&grp, &ev)) {
                int r = eventReplay(grp, ev);

                if (r < 0) {
                    break; // not yet: its phase of the scene's start hasn't come
                }

                PC_StoryTaken(r);
            }

            if (PC_StoryHold()) {
                continue; // the load doesn't go on (the switch below) until the leader's has
            }
        }
        else {
            // Each volume's story precedes its sidequests. Earlier sidequests stay available.
            const int main_bank = (volumeNum - 1) * 2;
            for (int bank = 0; bank < imoq::kVolumeCount * 2; bank++) {
                if (bank % 2 == 0 && bank != main_bank) {
                    continue;
                }
                for (int index = 0; index < imoq::kEventBankSize && eventMng->enablePhase >= 0; index++) {
                    eventSub(bank * imoq::kEventBankSize + index);
                }
            }
        }

        if (!saveData->parodyFlag && !PC_StoryServerRuns() && eventMng->enablePhase >= 0) {
            const auto complete = [](int group) {
                return (saveData->eventFlag[group] & imoq::kEventCompleteBit) != 0;
            };
            const bool opening = (complete(100) && !complete(101)) || (complete(200) && !complete(203));
            const bool mistral_away = complete(203) && !complete(308);
            if (!opening || mistral_away) {
                for (int group = imoq::kMailBankStart; group < imoq::kMailBankEnd && eventMng->enablePhase >= 0; group++) {
                    if (!mistral_away || group < 407 || group >= 411) {
                        eventSub(group);
                    }
                }
            }
        }

        PC_EventLogFrame(); // (IMOQ_LOG_EVENTS)
        if (s_pc_ask_volume && game->status == 2 && eventMng->enablePhase >= 4 && ccTestHook.desktopIdle) { // (the desktop up, nothing open)
            if (!ccSaveBetweenVolumes(saveData)) {
                s_pc_ask_volume = false;
            }
            else if (Go_To_Next_Volume()) {
                s_pc_volume_change = true;
                SetDtForbid(dtMenu, 1);
                ccSleepAllThread();
                Start_Next_Volume();
            }
        }

        switch (eventMng->enablePhase) {
        case 0:

            eventMng->enablePhase = 1;
            while (eventMng->enablePhase == 1) {
                tscb->Breath(1);
            }
            break;
        case 2:

            eventMng->enablePhase = 3;
            while (eventMng->enablePhase == 3) {
                tscb->Breath(1);
            }
            break;
        case 4:
            if (worldman->hackFlag == 3) {
                if (ccMenu) {
                    ccMenu->interNoiz = 1;
                }
            }
            SetEnablePhase(eventMng, 5);
            break;
        }
    }
}

// IMOQ_LOG_EVENTS=FILE (a test aid, docs/environment.md): each step that opens (eventSub), and every
// 30th frame where none did, with what the conditions read: the place, the leader's actions, the
// party, the zone and the story (net_story.cpp's capture, written when it changed). One JSON object
// a line. The mmo server's conditions (imoq_world::story) are checked against it.
std::vector<unsigned char> PC_NetStoryCapture(); // port/game/net_story.cpp
extern "C" unsigned imoq_clock_ms(void); // port/net/presence.h
extern "C" void imoq_story_facts_send(int section, const void* data, int size);

static FILE* g_eventLog;
static int g_eventLogOpened; // steps opened this frame
static int g_eventLogFrame;
static std::vector<unsigned char> g_eventLogStory;

// The object lists, for the recorder and the server's facts, which run at any moment: only once
// the scene is up (phase 5). During a load's phases (right after the tutorial dungeon's 4.2
// stream, at phase 2) the room's objects are being rebuilt and their links are garbage.
// Not on the desktop (area -1): it has none, and after a volume's end (0x93: ConvGame, the
// opening movie) the lists there are still the last field's, never torn down (Vol. 4's crash).
static bool PC_ObjectListsUp()
{
    return g_entCtrl && eventMng && eventMng->GetEnablePhase() == 5 && game && game->area >= 0;
}

// ccCheckActiveObject there (0 while the lists aren't up); a bad link still ends the walk.
static int PC_ActiveObjectsSafe()
{
    auto ok = [](ccEntryObj* p) { return p && (uintptr_t)p != (uintptr_t)-1 && (uintptr_t)p != 0xFFFFFFFFu; };
    if (!PC_ObjectListsUp()) {
        return 0;
    }
    ccEntryObj* o = g_entCtrl->enHead;
    for (int i = 0; i < g_entCtrl->enNum && ok(o); i++, o = o->next) {
        if (o->objFlag) {
            return 0;
        }
    }
    o = g_entCtrl->mcHead;
    for (int i = 0; i < g_entCtrl->mcNum && ok(o); i++, o = o->next) {
        if (o->objFlag) {
            return 0;
        }
    }
    return 1;
}

static void PC_EventLog(int grp, int ev)
{
    static int tried;
    if (!tried) {
        tried = 1;
        const char* path = getenv("IMOQ_LOG_EVENTS");
        if (path && *path) {
            g_eventLog = fopen(path, "w");
            ps2_log(g_eventLog ? "[story] IMOQ_LOG_EVENTS: writing %s" : "[story] IMOQ_LOG_EVENTS: couldn't write %s", path);
        }
    }
    if (!g_eventLog || !saveData || !game) {
        return;
    }
    FILE* f = g_eventLog;
    ccEvent* e = eventMng;
    fprintf(f, "{\"frame\":%d,\"open\":", g_eventLogFrame);
    if (grp >= 0) {
        fprintf(f, "[%d,%d]", grp, ev);
    }
    else {
        fprintf(f, "null");
    }
    fprintf(f, ",\"facts\":{\"status\":%d,\"area\":%d,\"town\":%d,\"field\":%d,\"dungeon\":%d,\"floor\":%d,\"block\":%d,\"server\":%d,\"phase\":%d", game->GetStatus(), game->GetArea(),
            game->GetTown(), game->GetField(), game->GetDungeon(), game->GetFloor(), game->GetBlock(), game->GetServer(), e->GetEnablePhase());
    fprintf(f, ",\"words\":[%d,%d,%d],\"operate\":%d,\"operate_set\":%d", e->areaCodeSet[0], e->areaCodeSet[1], e->areaCodeSet[2], (int)e->operate, e->operateSet);
    if (e->operateSet == 9 && ccCheckTarget(e->operateTarget)) {
        ccCharBaseParam* bp = e->operateTarget->GetBaseParam();
        fprintf(f, ",\"target\":[%d,%d]", bp->type, EV_CHAR_ID(e->operateTarget, bp->id));
    }
    fprintf(f, ",\"msg\":[%d,%d],\"points\":[", e->msgNum, e->msgSelect);
    for (int i = 0; i < std::ssize(e->evPoint); i++) {
        fprintf(f, "%s[%d,%d,%d]", i ? "," : "", e->evPoint[i].evnum, e->evPoint[i].floor, e->evPoint[i].block);
    }
    fprintf(f, "],\"markers\":[");
    int n = 0;
    auto marker = [&](int num, float* pos) {
        sceVu0FVECTOR p;
        ccTransPosW2P(p, pos);
        fprintf(f, "%s[%d,[%g,%g,%g]]", n++ ? "," : "", num, p[0], p[1], p[2]);
    };
    if (game->GetArea() == 0) {
        for (int m = 0; worldman && worldman->roottown && m < std::ssize(markerEvTbl); m++) {
            // (not ccEventMarkerPos: a marker the town lacks halts it)
            ccDummyPosRotChunk* dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF(markerEvTbl[m], 1);
            if (dmy) {
                marker(m, dmy->pos);
            }
        }
    }
    else {
        for (int i = 0; i < std::ssize(e->evPos); i++) {
            marker(e->evPos[i].posnum, e->evPos[i].pos);
        }
    }
    float* kite = plw.pw ? plw.pw->posP : 0;
    fprintf(f, "],\"kite\":[%g,%g,%g],\"party\":%d,\"places\":[", kite ? kite[0] : 0.0f, kite ? kite[1] : 0.0f, kite ? kite[2] : 0.0f, ccPartyManager.GetNum());
    for (int c = 0; c < 21; c++) {
        fprintf(f, "%s%d", c ? "," : "", EV_MEMBER_PLACE(c));
    }
    fprintf(f, "],\"slots\":[");
    for (int i = 1; i < 3; i++) {
        int id = ccPartyManager.GetMemberID(i);
        fprintf(f, "%s[%d,%d]", i > 1 ? "," : "", id, id != -1 && PC_NetMemberSlot(i) ? PC_CastOf(id) : id);
    }
    fprintf(f, "],\"cast\":[");
    for (int i = 0; i < 5; i++) {
        fprintf(f, "%s%d", i ? "," : "", RegistryIDOf(&ccSpcManager, i));
    }
    fprintf(f, "],\"enemies\":[");
    // (a list's links can be stale mid-scene-change, -1 for an end: the recorder stops there; the
    // game walks them only when a condition asks)
    auto ok = [](ccEntryObj* p) { return p && (uintptr_t)p != (uintptr_t)-1 && (uintptr_t)p != 0xFFFFFFFFu; };
    ccEntryObj* o = g_entCtrl ? g_entCtrl->enHead : 0;
    for (int i = 0; ok(o) && i < g_entCtrl->enNum; i++, o = o->next) {
        ccCharBaseParam* bp = o->GetBaseParam();
        fprintf(f, "%s[%d,%d]", i ? "," : "", bp->type, bp->id);
    }
    fprintf(f, "],\"gimmicks\":[");
    o = g_entCtrl ? g_entCtrl->gimHead : 0;
    for (int i = 0; ok(o) && i < g_entCtrl->gimNum; i++, o = o->next) {
        ccCharBaseParam* bp = o->GetBaseParam();
        fprintf(f, "%s[%d,%d,%d,%d]", i ? "," : "", bp->type, bp->id, (int)o->objFlag, (int)o->cmndFlag);
    }
    fprintf(f, "],\"circles\":%d", g_entCtrl ? g_entCtrl->mcNum : 0);
    if (e->bossTscb) {
        fprintf(f, ",\"boss\":[%d,%s]", e->bossEntry, e->bossTscb->GetParamValue(0) != 0 ? "true" : "false");
    }
    fprintf(f, ",\"active\":%d,\"menu\":%d,\"pad\":%d,\"bag\":[", PC_ActiveObjectsSafe(), ccMenu ? ccMenu->CheckMenuType() : -1, (int)PC_PadFixedPush(0));
    ccItemList* il = saveData->GetItemList(0);
    for (int i = 0; i < 40; i++) {
        fprintf(f, "%s[%d,%d,%d]", i ? "," : "", il[i].category, il[i].id, il[i].num);
    }
    fprintf(f, "],\"friendship\":[");
    for (int c = 0; c < 21; c++) {
        fprintf(f, "%s%d", c ? "," : "", FriendshipOf(saveData, c));
    }
    fprintf(f, "],\"volume\":%d,\"parody\":%s}", volumeNum, saveData->parodyFlag ? "true" : "false");
    std::vector<unsigned char> story = PC_NetStoryCapture();
    if (story != g_eventLogStory) {
        fprintf(f, ",\"story\":\"");
        for (unsigned char b : story) {
            fprintf(f, "%02x", b);
        }
        fprintf(f, "\"");
        g_eventLogStory = story;
    }
    fprintf(f, "}\n");
    fflush(f);
    if (grp >= 0) {
        g_eventLogOpened++;
    }
}

// The mmo server's story (milestone 7d, port/game/net_story.cpp): what the story's conditions read
// that only this game sees, to the server running its story, in sections (each sent when it
// changes; mmo/server/src/proto.rs: parse_story_facts reads them). now: send what changed at once
// (before a "done": the server's next pass reads them).
void PC_StoryFactsSend(int now)
{
    if (!game || !saveData || !eventMng || s_pc_volume_change) {
        return;
    }
    PC_ApHold();
    struct W {
        std::vector<unsigned char> b;
        void i8(int v) { b.push_back((unsigned char)(signed char)v); }
        void u8(int v) { b.push_back((unsigned char)v); }
        void i16(int v)
        {
            short s = (short)v;
            unsigned char* p = (unsigned char*)&s;
            b.insert(b.end(), p, p + 2);
        }
        void i32(int v)
        {
            unsigned char* p = (unsigned char*)&v;
            b.insert(b.end(), p, p + 4);
        }
        void f32(float v)
        {
            unsigned char* p = (unsigned char*)&v;
            b.insert(b.end(), p, p + 4);
        }
    };
    ccEvent* e = eventMng;
    auto ok = [](ccEntryObj* p) { return p && (uintptr_t)p != (uintptr_t)-1 && (uintptr_t)p != 0xFFFFFFFFu; };
    W sec[6];
    // 0 core
    W& c = sec[0];
    c.i8(game->GetStatus());
    c.i8(game->GetArea());
    c.i8(game->GetTown());
    c.i16(game->GetField());
    c.i8(game->GetDungeon());
    c.i8(game->GetFloor());
    c.i8(game->GetBlock());
    c.i8(game->GetServer());
    c.i8(e->GetEnablePhase());
    for (int k = 0; k < 3; k++) {
        c.i16(e->areaCodeSet[k]);
    }
    c.i32((int)e->operate);
    c.i16(e->msgNum);
    c.i16(e->msgSelect);
    float* kite = plw.pw ? plw.pw->posP : 0;
    for (int k = 0; k < 3; k++) {
        c.f32(kite ? kite[k] : 0.0f);
    }
    c.i8(ccPartyManager.GetNum());
    for (int m = 0; m < 21; m++) {
        c.i8(EV_MEMBER_PLACE(m));
    }
    for (int i = 1; i < 3; i++) {
        int id = ccPartyManager.GetMemberID(i);
        c.i16(id);
        c.i16(id != -1 && PC_NetMemberSlot(i) ? PC_CastOf(id) : id);
    }
    for (int i = 0; i < 5; i++) {
        c.i16(RegistryIDOf(&ccSpcManager, i));
    }
    c.i8(g_entCtrl ? g_entCtrl->mcNum : 0);
    c.i16(e->bossTscb ? e->bossEntry : -1);
    c.u8(e->bossTscb && e->bossTscb->GetParamValue(0) != 0 ? 1 : 0);
    c.i8(PC_ActiveObjectsSafe());
    c.i8(ccMenu ? ccMenu->CheckMenuType() : -1);
    c.i32((int)PC_PadFixedPush(0));
    c.i8(volumeNum);
    c.u8(saveData->parodyFlag ? 1 : 0);
    for (int m = 0; m < 21; m++) {
        c.i16(FriendshipOf(saveData, m));
    }
    c.u8(PC_StoryPlayersTargetable() ? 1 : 0); // (the server's fields: enemies and portals leave Kite be while off)
    c.u8(s_pc_scene_starts & 0xFF);              // (a new scene at the same place: its load starts anew)
    // 1 event points
    sec[1].u8((int)std::ssize(e->evPoint));
    for (int i = 0; i < std::ssize(e->evPoint); i++) {
        sec[1].i16(e->evPoint[i].evnum);
        sec[1].i16(e->evPoint[i].floor);
        sec[1].i16(e->evPoint[i].block);
    }
    // 2 markers, in the player's space
    W mk;
    int nm = 0;
    auto marker = [&](int num, float* pos) {
        if (nm >= 60) {
            return;
        }
        sceVu0FVECTOR p;
        ccTransPosW2P(p, pos);
        mk.i16(num);
        mk.f32(p[0]);
        mk.f32(p[1]);
        mk.f32(p[2]);
        nm++;
    };
    if (game->GetArea() == 0) {
        for (int m = 0; worldman && worldman->roottown && m < std::ssize(markerEvTbl); m++) {
            ccDummyPosRotChunk* dmy = (ccDummyPosRotChunk*)worldman->roottown->ccs->GetChunkAdrsF(markerEvTbl[m], 1);
            if (dmy) {
                marker(m, dmy->pos);
            }
        }
    }
    else {
        for (int i = 0; i < std::ssize(e->evPos); i++) {
            marker(e->evPos[i].posnum, e->evPos[i].pos);
        }
    }
    sec[2].u8(nm);
    sec[2].b.insert(sec[2].b.end(), mk.b.begin(), mk.b.end());
    // 3 Kite's bag
    ccItemList* il = saveData->GetItemList(0);
    for (int i = 0; i < 40; i++) {
        sec[3].u8(il[i].category);
        sec[3].i16(il[i].id);
        sec[3].i16(il[i].num);
    }
    // 4 enemies, 5 gimmicks
    W en, gm;
    int ne = 0, ng = 0;
    ccEntryObj* o = PC_ObjectListsUp() ? g_entCtrl->enHead : 0;
    for (int i = 0; ok(o) && i < g_entCtrl->enNum && ne < 150; i++, o = o->next, ne++) {
        ccCharBaseParam* bp = o->GetBaseParam();
        if (!bp) {
            ne--; // (not sent: not counted)
            continue;
        }
        en.i32(bp->type);
        en.i16(bp->id);
    }
    o = PC_ObjectListsUp() ? g_entCtrl->gimHead : 0;
    for (int i = 0; ok(o) && i < g_entCtrl->gimNum && ng < 120; i++, o = o->next, ng++) {
        ccCharBaseParam* bp = o->GetBaseParam();
        if (!bp) {
            ng--;
            continue;
        }
        gm.i32(bp->type);
        gm.i16(bp->id);
        gm.i8((int)o->objFlag);
        gm.i8((int)o->cmndFlag);
    }
    sec[4].u8(ne);
    sec[4].b.insert(sec[4].b.end(), en.b.begin(), en.b.end());
    sec[5].u8(ng);
    sec[5].b.insert(sec[5].b.end(), gm.b.begin(), gm.b.end());
    // each section as it changes (Kite walking changes the core: a few times a second then)
    static std::vector<unsigned char> sent[6];
    static unsigned last_ms[6];
    unsigned t = imoq_clock_ms();
    // The Chaos Gate's words last one tick (ccThEvent): they never wait. The press on "Warp" has
    // just changed the core, so they came within its 100 ms and the server's story missed them.
    const bool words = e->areaCodeSet[0] >= 0;
    for (int k = 0; k < 6; k++) {
        if (sec[k].b == sent[k] || (!now && !(k == 0 && words) && t - last_ms[k] < 100)) {
            continue;
        }
        imoq_story_facts_send(k, sec[k].b.data(), (int)sec[k].b.size());
        sent[k] = sec[k].b;
        last_ms[k] = t;
    }
}

// ... the frame's end: a sample when nothing opened
static void PC_EventLogFrame()
{
    if (!g_eventLogOpened && g_eventLogFrame % 30 == 0) {
        PC_EventLog(-1, -1);
    }
    g_eventLogOpened = 0;
    g_eventLogFrame++;
}

static void eventSub(int grp)
{
    ccEvTbl* tbl;
    signed short* eot;
    int ev;
    if (ccEventWordValue(grp) & (imoq::kEventCompleteBit | imoq::kEventLockedBit)) {
        return;
    }
    // (Super-ROM: SIGN-02 to SIGN-05 were only on Vol. 2's disc. Vol. 3's M304 plays in the same cathedral,
    // and theirs would send Kite to town in the middle of it: they wait for it.)
    if (grp >= 165 && grp <= 168 && (ccEventWordValue(203) & imoq::kEventCompleteBit) && !(ccEventWordValue(204) & imoq::kEventCompleteBit)) {
        return;
    }
    tbl = FindEvent(grp);
    eot = tbl ? tbl->tbl : 0;
    if (!eot) {
        return;
    }
    if (!eventMng->CheckOpen(eot, grp, -1, 2)) {
        return;
    }

    eventMng->ClearCurrentOpen();

    ev = 0;
    for (;; ev++) { // runs to the script terminator; steps past 61 use extension bits
        if (*eot == -1) {
            break;
        }

        while (*eot == -2) {
            eot = eventMng->SetCurrentOpen(eot);
        }

        if (!ccCheckEventBit(grp, ccEventStepBit(ev))) {
            if (eventMng->CheckOpen(eot, grp, ev, 2)) {
                PC_EventLog(grp, ev); // (IMOQ_LOG_EVENTS)
                // An event opened at one phase of the scene's load (not 5, which lasts) plays once per load.
                PC_StoryEventStart(grp, ev, eventMng->currentOpen.phase.phase >= 0 && eventMng->currentOpen.phase.phase < 5 && eventMng->currentOpen.phase.comp == 0);
                eventMng->Execute(eot, grp, ev, 2);
                PC_StoryEventEnd(grp, ev, ccCheckEventBit(grp, ccEventStepBit(ev)));
            }
            else {
                eventMng->Execute(eot, grp, ev, 0);
            }
        }
        else {
            eventMng->CheckOpen(eot, grp, ev, 0);
            eventMng->Execute(eot, grp, ev, 0);
        }
    }
}

// Online, a member following its leader (port/game/net_story.cpp): one of the leader's events, as
// eventSub would play it here, unless this save has already had it. Its conditions on the save
// aside (the leader's game met them), but not its phase of the scene's start (CheckCurrentOpen:
// enablePhase), which it keeps as the leader's did: the scene is in a state it was written for (a
// stream at phase 0 frees the field's files before anything draws from them; a scene at 4 needs
// the menus). Before its phase it waits (-1); past one it needed exactly it can't play (0).
// 1: played, or had already.
static int eventReplay(int grp, int ev)
{
    ccEvTbl* tbl;
    signed short* eot;
    int i;

    if (ev < 0) {
        return 0;
    }

    if (ccCheckEventBit(grp, ccEventStepBit(ev))) {
        return 1;
    }

    tbl = FindEvent(grp);
    eot = tbl ? tbl->tbl : 0;
    if (!eot) {
        return 0;
    }

    eventMng->CheckOpen(eot, grp, -1, 0);
    eventMng->ClearCurrentOpen();
    for (i = 0;; i++) { // runs to the script terminator, as eventSub
        if (*eot == -1) {
            return 0;
        }

        while (*eot == -2) {
            eot = eventMng->SetCurrentOpen(eot);
        }

        eventMng->CheckOpen(eot, grp, i, 0);
        if (i == ev) {
            int need = eventMng->currentOpen.phase.phase;
            int phase = eventMng->GetEnablePhase();

            if (need >= 0) {
                switch (eventMng->currentOpen.phase.comp) {
                case 0:
                    if (phase != need) {
                        return phase < need ? -1 : 0;
                    }
                    break;
                case 1:
                    if (phase < need) {
                        return -1;
                    }
                    break;
                case 2:
                    if (phase > need) {
                        return 0;
                    }
                    break;
                }
            }

            PC_StoryReplay(1);
            eventMng->Execute(eot, grp, i, 2);
            PC_StoryReplay(0);
            return 1;
        }

        eventMng->Execute(eot, grp, i, 0);
    }

    return 0;
}

// Online, a leader's event this game missed (port/game/net_story.cpp: it wasn't in the party then,
// or not there in time): what it gives, flags only (level 1, as ccEventFlagSet takes a whole group),
// so this save keeps up with the party's story.
static void eventCatchUp(int grp, int ev)
{
    ccEvTbl* tbl;
    signed short* eot;
    int i;

    if (ev < 0 || ccCheckEventBit(grp, ccEventStepBit(ev))) {
        return;
    }

    tbl = FindEvent(grp);
    eot = tbl ? tbl->tbl : 0;
    if (!eot) {
        return;
    }

    eventMng->CheckOpen(eot, grp, -1, 0);
    eventMng->ClearCurrentOpen();
    for (i = 0; *eot != -1; i++) { // runs to the script terminator, as ccEventFlagSet
        while (*eot == -2) {
            eot = eventMng->SetCurrentOpen(eot);
        }

        eventMng->CheckOpen(eot, grp, i, 0);
        s_pc_catching_up = i == ev;
        eventMng->Execute(eot, grp, i, i == ev ? 1 : 0);
        s_pc_catching_up = 0;
        if (i == ev) {
            return;
        }
    }
}

// Online (net_story.cpp): whether step ev of a group shows a scene (it takes the menus, 0x12, or plays a
// stream), rather than only placing characters or setting flags. Read over, nothing done (level 0).
int PC_StoryStepScene(int grp, int ev)
{
    ccEvTbl* tbl = FindEvent(grp);
    signed short* eot = tbl ? tbl->tbl : 0;
    int scene = 0;

    if (!eot || ev < 0 || ccCheckEventBit(grp, ccEventStepBit(ev))) {
        return 0; // (or had already)
    }

    const auto open = eventMng->currentOpen;
    eventMng->CheckOpen(eot, grp, -1, 0);
    for (int i = 0; *eot != -1; i++) {
        while (*eot == -2) {
            eot = eventMng->SetCurrentOpen(eot);
        }

        eventMng->CheckOpen(eot, grp, i, 0);
        s_pc_scene_seen = 0;
        eventMng->Execute(eot, grp, i, 0);
        if (i == ev) {
            scene = s_pc_scene_seen;
            break;
        }
    }
    eventMng->currentOpen = open;
    return scene;
}

void ccEventFlagSet(int grp)
{
    ccEvTbl* tbl;
    signed short* eot;
    int ev;
    if (ccEventWordValue(grp) & (imoq::kEventCompleteBit | imoq::kEventLockedBit)) {
        return;
    }
    tbl = FindEvent(grp);
    eot = tbl ? tbl->tbl : 0;
    if (!eot) {
        return;
    }
    eventMng->CheckOpen(eot, grp, -1, 0);
    ev = 0;
    for (;; ev++) { // runs to the script terminator; steps past 61 use extension bits
        if (*eot == -1) {
            break;
        }

        while (*eot == -2) {
            eot = eventMng->SetCurrentOpen(eot);
        }
        eventMng->CheckOpen(eot, grp, ev, 0);
        eventMng->Execute(eot, grp, ev, 1);
    }
}

void ccEntryEventMng()
{
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;

    // Field 126 enters nothing
    if (game->field == 126) {
        return;
    }
    for (int i = 0; i < std::ssize(eventMng->entry); i++) {
        ccEvEntry* ent = eventMng->GetEntry(i);

        if (ent->type != -1) {
            int t = 1 << ent->type;

            if (t & 7) {
                for (int i = 0; i < std::ssize(ccSpcManager.registry); i++) {
                    if (ent->code == RegistryIDOf(&ccSpcManager, i)) {
                        ccSpcChar* ch = ccSpcManager.GetCharPtr(i);

                        if (ent->marker >= 0) {
                            switch (game->GetArea()) {
                            case 0:
                                // Marker 99 keeps the character where it stands
                                if (ent->marker < 99) {
                                    ccDummyPosRotChunk* dmy = EventMarker(markerEvTbl[ent->marker]);

                                    sceVu0CopyVector(pos, dmy->pos);
                                    sceVu0CopyVector(rot, dmy->rot);
                                }
                                else {
                                    sceVu0CopyVector(pos, ch->pos);
                                    sceVu0CopyVector(rot, ch->dirc);
                                }
                                break;
                            case 1:
                            case 2: {
                                ccEvPos* ep = 0;

                                for (int i = 0; i < std::ssize(eventMng->evPos); i++) {
                                    ep = eventMng->GetEvPos(i);
                                    if (ep->posnum == ent->marker) {
                                        sceVu0CopyVector(pos, ep->pos);
                                        break;
                                    }
                                }

                                if (ep->floor >= 9999 && ep->block >= 9999) {
                                    sceVu0FVECTOR posP;

                                    sceVu0CopyVector(posP, plw.pw->pos);
                                    sceVu0AddVector(pos, pos, posP);
                                }

                                rot[0] = 0.0f;
                                rot[1] = 0.0f;
                                rot[2] = ep->dirc;
                                rot[3] = 1.0f;
                                break;
                            }
                            }
                        }
                        else {
                            ZERO_VECTOR(pos);
                            ZERO_VECTOR(rot);
                        }

                        sceVu0CopyVector(ch->pos, pos);
                        ch->ai->SetDircZ(RAD2DEG(rot[2]));
                        if (ent->param == 5) {
                            ccEntryCmnd(ch);
                        }
                        break;
                    }
                }
            }
            else if (t & 0x60) {
                ccEvPos* ep = 0;

                for (int i = 0; i < std::ssize(eventMng->evPos); i++) {
                    ep = eventMng->GetEvPos(i);
                    if (ep->posnum == ent->marker) {
                        break;
                    }
                }

                ccEntryParam param;
                if (ep->posnum == ent->marker) {
                    sceVu0CopyVector(param.pos, ep->pos);
                    if (ep->floor >= 9999 && ep->block >= 9999) {
                        sceVu0FVECTOR posP;

                        sceVu0CopyVector(posP, plw.pw->pos);
                        sceVu0AddVector(param.pos, param.pos, posP);
                    }

                    param.dirc[0] = 0.0f;
                    param.dirc[1] = 0.0f;
                    param.dirc[2] = ep->dirc;
                    param.dirc[3] = 1.0f;
                }
                else {
                    ZERO_VECTOR(param.pos);
                    ZERO_VECTOR(param.dirc);
                }

                param.type = 0;
                param.id = ent->code;
                param.area = game->GetArea();
                param.floor = game->GetFloor();
                param.block = game->GetBlock();
                param.entRoot = 0;
                param.param[2] = 0;
                switch (game->GetArea()) {
                case 1:
                    param.areaNum = game->GetField();
                    break;
                case 2:
                    worldman->dungeon[game->GetDungeon()]->CloseDoor(game->GetFloor(), game->GetBlock());
                    param.areaNum = game->GetDungeon();
                    break;
                }

                if (ent->param == 0 || ent->param == 1) {
                    g_entCtrl->entryObject(&param, 1);
                }
                else {
                    g_entCtrl->entryObject(&param, ent->param);
                }

                SetEntryType(eventMng, i, -1);
            }
            else if (t & 0x80) {
                ccTscb* tscb = ccBossEntryStart(ent->code);

                eventMng->bossTscb = tscb;
                SetBossEntry(eventMng, ent->code);
            }
            else if (t & 0x18) {
                ccChar* ch = 0;

                if (t & 0x10) {
                    ch = ccSetMerchant(ent->code);
                }
                // Event NPCs place themselves
                else if (ent->param == -1) {
                    ccSetEventRtownPC(ent->code);
                }
                else {
                    ch = ccSetRtownPC(ent->code, -1);
                }

                if (ch) {
                    if (ent->marker >= 0) {
                        switch (game->GetArea()) {
                        case 0: {
                            ccDummyPosRotChunk* dmy = EventMarker(markerEvTbl[ent->marker]);

                            sceVu0CopyVector(pos, dmy->pos);
                            sceVu0CopyVector(rot, dmy->rot);
                            break;
                        }
                        case 1:
                        case 2: {
                            ccEvPos* ep = 0;

                            for (int i = 0; i < std::ssize(eventMng->evPos); i++) {
                                ep = eventMng->GetEvPos(i);
                                if (ep->posnum == ent->marker) {
                                    break;
                                }
                            }

                            sceVu0CopyVector(pos, ep->pos);
                            if (ep->floor >= 9999 && ep->block >= 9999) {
                                sceVu0FVECTOR posP;

                                sceVu0CopyVector(posP, plw.pw->pos);
                                sceVu0AddVector(pos, pos, posP);
                            }

                            rot[0] = 0.0f;
                            rot[1] = 0.0f;
                            rot[2] = ep->dirc;
                            rot[3] = 1.0f;
                            break;
                        }
                        }
                    }
                    else {
                        ZERO_VECTOR(pos);
                        ZERO_VECTOR(rot);
                    }

                    sceVu0CopyVector(ch->pos, pos);
                    sceVu0CopyVector(ch->dirc, rot);
                }
            }

            SetEntryType(eventMng, i, -1);
        }
    }

    for (int i = 0; i < std::ssize(eventMng->entryMc); i++) {
        ccEvEntryMc* ent = eventMng->GetEntryMc(i);

        if (ent->type != -1) {
            if (ent->type == 0 || ent->type == 1) {
                ccEvPos* ep = 0;

                for (int i = 0; i < std::ssize(eventMng->evPos); i++) {
                    ep = eventMng->GetEvPos(i);
                    if (ep->posnum == ent->marker) {
                        break;
                    }
                }

                ccEntryParam param;
                if (ep->posnum == ent->marker) {
                    sceVu0CopyVector(param.pos, ep->pos);
                    if (ep->floor >= 9999 && ep->block >= 9999) {
                        sceVu0FVECTOR posP;

                        sceVu0CopyVector(posP, plw.pw->pos);
                        sceVu0AddVector(param.pos, param.pos, posP);
                    }
                }
                else {
                    ZERO_VECTOR(param.pos);
                }

                param.type = 1;
                param.id = 15;
                param.area = game->GetArea();
                param.floor = game->GetFloor();
                param.block = game->GetBlock();
                param.entRoot = 0;
                param.x = (int)(param.pos[0] / 600.0f);
                param.y = (int)(param.pos[1] / 600.0f);
                switch (game->GetArea()) {
                case 1:
                    param.areaNum = game->GetField();
                    break;
                case 2:
                    param.areaNum = game->GetDungeon();
                    worldman->dungeon[game->GetDungeon()]->CloseDoor(game->GetFloor(), game->GetBlock());
                    break;
                }

                param.param[0] = -1;
                param.param[1] = ent->type;
                param.param[2] = ent->code;
                if (ent->param == 0 || ent->param == 1) {
                    param.param[3] = 1;
                }
                else {
                    param.param[3] = ent->param;
                }

                g_entCtrl->entryObject(&param);
                SetEntryMcType(eventMng, i, -1);
            }
        }
    }

    if (game->GetArea() == 0) {
        ccSetMerchant(0);
        ccSetChaosGate();
        switch (game->GetTown()) {
        case 0:
            ccEntryRandomNpc();
            break;
        case 1:
            ccSetDog();
            [[fallthrough]];
        case 2:
        case 3:
        // Town 4 gets its random NPCs too
        case 4:
            ccSetChibiGuso();
            ccEntryRandomNpc();
            break;
        }
    }
}

static void ccEntryRandomNpc()
{
    if (game->area == 0) {
        for (int i = 0; i < 16; i++) {
            int id = eventMng->registNpc[i];
            if (id != -1) {
                ccSetRtownPC(id, i);
            }
        }
    }
}

void ccRegisterEventMng(int flag)
{
    ccInitRegisterAll();

    // Field 126 registers nothing
    if (game->field == 126) {
        return;
    }
    if (flag) {
        ccRegisterRegularGimmick();
        return;
    }

    switch (game->field) {
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
        break;
    default:
    case 0: {
        int de = 0;
        for (int i = 0; i < std::ssize(eventMng->entry); i++) {
            ccEvEntry* ent = eventMng->GetEntry(i);
            int t = ent->type;
            if (t != -1) {
                if (t & 0x40) {
                    de = 1;
                    break;
                }
            }
        }
        if (!de) {
            ccRegisterDifficultyEnemy();
        }
        break;
    }
    }

    ccRegisterRegularGimmick();
    ccRegisterRegularNpc();

    for (int i = 0; i < std::ssize(eventMng->entry); i++) {
        ccEvEntry* ent = eventMng->GetEntry(i);
        int t = ent->type;
        if (t != -1) {
            t = 1 << t;
            if (t & 7) {
                int sn = ccSpcManager.EntrySpc(ent->code);
                if (sn >= 0) {
                    ccSpcManager.registry[sn].bootParam = ent->param;
                }
            }
            else if (t & 0x60) {
                int lid = ent->code;

                ccRegisterEnemyOne(lid);
            }
            else if (t & 0x80) {
                ccSetFileListBoss(ent->code);
            }
            else if (t & 0x18) {
                ccRegisterNpc(ent->code);
                eventMng->registNpcNum++;
            }
        }
    }

    for (int i = 0; i < std::ssize(eventMng->entryMc); i++) {
        ccEvEntryMc* ent = eventMng->GetEntryMc(i);
        if (ent->type != -1) {
            int lid;
            if (ent->type == 0) {
                lid = ent->code;

                ccRegisterEnemyOne(lid);
            }
            else if (ent->type == 1) {
                ccRegisterGimmick(ent->code);
            }
        }
    }

    int n = *(volatile int*)&ccSpcManager.registryNum;
    eventMng->registNpcNum += n;

    ccRegisterRandomNpc(eventMng->registNpcNum);
}

static void ccRegisterDifficultyEnemy()
{
    int lsv;
    int ltp;
    int lrk;

    switch (game->area) {
    case 0:
        break;
    case 1:
    case 2:
        if (game->field > 0) {
            lsv = game->server;
            ltp = 6;
            EVENTAREA_INFO* info = worldman->GetEventAreaInfo();
            lrk = info->enemy;
            switch (lrk) {
            case 255: {
                WORDPARAM* wp = worldman->wordparam;

                lrk = (wp->areaLevel - 1) * 25 + 10 + wp->enemyOfs;
                break;
            }
            }

            if (lrk < 0) {
                lrk = 0;
            }

            // Dungeon types 8 and 9 add no floor bonus
            if (game->area == 2 && worldman->GetDungeonType() != 8 && worldman->GetDungeonType() != 9) {
                int fl = game->floor + 1;

                if (fl < 0) {
                    fl = 0;
                }

                lrk += fl;
            }
        }
        else {
            lsv = game->server;
            ltp = worldman->GetFieldAttrb();
            WORDPARAM* wp = worldman->wordparam;
            lrk = (wp->areaLevel - 1) * 25 + 10 + wp->enemyOfs;
            if (game->area == 2 && worldman->GetDungeonType() != 8 && worldman->GetDungeonType() != 9) {
                int fl = game->floor + 1;

                if (fl < 0) {
                    fl = 0;
                }

                lrk += fl;
            }
        }

        eventMng->entServer = lsv;
        eventMng->entWorldType = ltp;
        eventMng->entWorldRank = lrk;
        ccRegisterEnemyList(lsv, ltp, lrk);
        break;
    }
}

static void ccRegisterRegularGimmick()
{
    switch (game->area) {
    case 0:
        ccRegisterGimmick(0x10);
        return;
    case 1:
        ccRegisterGimmick(0);
        ccRegisterGimmick(1);
        ccRegisterGimmick(6);
        ccRegisterGimmick(0xF);
        ccRegisterGimmick(0x12);
        ccRegisterGimmick(0x14);
        ccRegisterGimmick(0x15);
        switch (worldman->GetFieldType()) {
        case 0:
            ccRegisterGimmick(0x17);
            break;
        case 1:
            ccRegisterGimmick(0x18);
            break;
        case 2:
            ccRegisterGimmick(0x19);
            break;
        case 3:
            ccRegisterGimmick(0x1A);
            break;
        case 5:
            ccRegisterGimmick(0x1B);
            break;
        case 6:
            ccRegisterGimmick(0x1C);
            break;
        case 7:
            ccRegisterGimmick(0x1D);
            break;
        case 8:
            ccRegisterGimmick(0x1E);
            break;
        case 9:
            ccRegisterGimmick(0x1F);
            break;
        case 10:
            ccRegisterGimmick(0x20);
            break;
        }
        break;
    case 2:
        ccRegisterGimmick(0);
        ccRegisterGimmick(1);
        ccRegisterGimmick(2);
        ccRegisterGimmick(3);
        ccRegisterGimmick(4);
        ccRegisterGimmick(5);
        ccRegisterGimmick(6);
        ccRegisterGimmick(0xF);
        ccRegisterGimmick(0x11);
        ccRegisterGimmick(0x13);

        ccRegisterGimmick(0x16);
        switch (worldman->GetDungeonType()) {
        case 0:
        case 4:
            ccRegisterGimmick(0x22);
            ccRegisterGimmick(7);
            ccRegisterGimmick(8);
            ccRegisterGimmick(0xA);
            ccRegisterGimmick(0xC);
            break;

        case 1:
        case 5:
            ccRegisterGimmick(0x23);
            ccRegisterGimmick(7);
            ccRegisterGimmick(8);
            ccRegisterGimmick(9);
            ccRegisterGimmick(0xC);
            break;

        case 2:
        case 6:
            ccRegisterGimmick(0x24);
            ccRegisterGimmick(9);
            ccRegisterGimmick(0xA);
            ccRegisterGimmick(0xB);
            ccRegisterGimmick(0xC);
            break;

        case 3:
        case 7:
            ccRegisterGimmick(0x25);
            ccRegisterGimmick(0xB);
            ccRegisterGimmick(0xC);
            ccRegisterGimmick(0xD);
            ccRegisterGimmick(0xE);
            break;

        case 8:
        case 9:
            ccRegisterGimmick(0x21);
            break;
        }
        if (worldman->timeSym != 0) {
            ccRegisterGimmick(0x2C);
        }
        else {
            switch (worldman->GetFieldAttrb()) {
            case 1:
                ccRegisterGimmick(0x26);
                break;
            case 2:
                ccRegisterGimmick(0x27);
                break;
            case 3:
                ccRegisterGimmick(0x28);
                break;
            case 4:
                ccRegisterGimmick(0x29);
                break;
            case 0:
                ccRegisterGimmick(0x2A);
                break;
            case 5:
                ccRegisterGimmick(0x2B);
                break;
            }
        }
        if (worldman->GetFieldType() == 4) {
            ccRegisterGimmick(0x14);
        }
        break;
    }
}

static void ccRegisterRegularNpc()
{
    switch (game->area) {
    case 0:
        ccRegisterInu();
        ccRegisterMerchant();
        break;
    }
}

static void ccRegisterRandomNpc(int entNum)
{
    // NPCs for the extra random slots, unlocked by event flags
    static int extraNpc[6] = { 180, 181, 183, 182, 120, 121 };

    if (game->area == 0) {
        for (int i = 0; i < std::ssize(eventMng->registNpc); i++) {
            SetRegistNpc(eventMng, i, -1);
        }

        int m = 16 - entNum;
        switch (game->server) {
        case 1:
            m -= 2;
            break;
        case 2:
            m -= 6;
            break;
        case 3:
            m -= 2;
            break;
        case 4:
            m -= 10;
            break;
        }
        if (m > 0) {
            char list[56];

            for (int i = 0; i < 56; i++) {
                list[i] = 0;
            }
            if (!CheckEventFlag(saveData, 300, 62)) {
                list[50] = 1;
                list[51] = 1;
                list[52] = 1;
            }
            if (!CheckEventFlag(saveData, 358, 62)) {
                list[53] = 1;
            }
            if (!CheckEventFlag(saveData, 315, 62)) {
                list[54] = 1;
                list[55] = 1;
            }

            for (int i = 0; i < m; i++) {
                int id;

                if (i < 3) {
                    id = ccRand() % 50;
                }
                else {
                    id = ccRand() % 56;
                }
                if (id < 0) {
                    id = -id;
                }
                for (;;) {
                    if (!list[id]) {
                        list[id] = 1;
                        if (id > 49) {
                            id = extraNpc[id - 50];
                        }
                        else {
                            id += 30;
                        }
                        if (!ccRegisterNpc(id)) {
                            SetRegistNpc(eventMng, i, id);
                        }
                        break;
                    }
                    id++;
                    if (id >= 56) {
                        id = 0;
                    }
                }
            }
        }
    }
}

int gtHackFlag;

void ccClearGtHack()
{
    if (game->area == 1 || (game->area == 2 && (worldman->GetDungeonType() == 8 || worldman->GetDungeonType() == 9))) {
        if (game->areaPrev == 0) {
            return;
        }
    }
    gtHackFlag = 0;
}

void ccSetGtHack()
{
    gtHackFlag = 1;
}

int ccCheckGtHack()
{
    return gtHackFlag;
}

#include "pc_text.h"
#include "source/evmng_registry.inc"
