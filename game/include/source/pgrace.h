#ifndef PGRACE_H
#define PGRACE_H

#include "source/gimmick.h"

class ccEntry;
class ccTscb;

// One of a race course's three flags, gimmick 0x2D.
class ccRaceFlag : public ccGimmick {
public:
    /* 0x1E0 */ int no;
    /* 0x1E4 */ int unk1E4;
    /* 0x1E8 */ int cnt;
    // Draw alpha, 0 to 1; the town maps scale it to their flag icons.
    /* 0x1EC */ float fadeAlpha;
    /* 0x1F0 */ unsigned char passFlag;

    ccRaceFlag(ccEntry* ent);
    unsigned char main();
    float GetAlpha();
    void effect();
}; /* size 0x200 */

// A default ranking line of a race course.
class ccGusoRaceRecord {
public:
    /* 0x0 */ const char* name;
    /* 0x4 */ short time;
    /* 0x6 */ short npcNum;
}; /* size 0x8 */

// A rival Grunty of a race course.
class ccGusoRaceRival {
public:
    /* 0x0 */ short npcNum;
    /* 0x2 */ short param[3];
}; /* size 0x8 */

// A race time, converted from frames at 30 per second.
class ccGusoRaceTime {
public:
    /* 0x0 */ char hour;
    /* 0x1 */ char min;
    /* 0x2 */ char sec;
    // Hundredths of a second
    /* 0x3 */ char frac;
}; /* size 0x4 */

// The ride tuning of a race, copied to ccGusoRace.
class ccGusoRaceTune {
public:
    /* 0x0 */ float maxSpeed;
    /* 0x4 */ float accel;
    /* 0x8 */ float moveRate;
    /* 0xC */ float stopRate;
}; /* size 0x10 */

class ccAnm;
class ccLayer;
class ccMask;
class ccScFade;
class ccStream;

// The running Grunty race.
class ccGusoRace {
public:
    /* 0x00 */ int unk0;
    /* 0x04 */ ccScFade* fade;
    // Start countdown, from xp_text.
    /* 0x08 */ ccAnm* countAnm;
    /* 0x0C */ ccStream* countCcs;
    // Result cup and placing from xp_cup, created at the goal.
    /* 0x10 */ ccAnm* cupAnm;
    /* 0x14 */ ccStream* cupCcs;
    /* 0x18 */ ccAnm* rankAnm;
    /* 0x1C */ ccStream* rankCcs;
    /* 0x20 */ ccAnm* chnutAnm;
    /* 0x24 */ ccStream* chnutCcs;
    // ANM_xp_out_a and ANM_xp_over_a from xp_text.
    /* 0x28 */ ccAnm* outAnm;
    /* 0x2C */ ccAnm* overAnm;
    /* 0x30 */ ccStream* textCcs;
    // HUD sprites from xp_text: race time, the three flag icons, three more times.
    /* 0x34 */ ccMask* timeMask;
    /* 0x38 */ ccMask* flagMask[3];
    /* 0x44 */ ccMask* timeMask2[3];
    /* 0x50 */ ccLayer* modelLayer;
    /* 0x54 */ ccLayer* hudLayer;
    // Copies of raceFlag at the start.
    /* 0x58 */ ccRaceFlag* flag[3];
    // The course's ride tuning: speed limit, acceleration, and the movement
    // smoothing while steering and while stopping
    /* 0x64 */ float maxSpeed;
    /* 0x68 */ float accel;
    /* 0x6C */ float moveRate;
    /* 0x70 */ float stopRate;
    /* 0x74 */ int course;
    /* 0x78 */ int fadeNo;
    // game->server when the race starts; indexes the per-course position tables.
    /* 0x7C */ int server;
    // 0 countdown, 1 running, 2 goal, 3 finished.
    /* 0x80 */ int step;
    /* 0x84 */ unsigned int goalStep;
    /* 0x88 */ int cnt;
    /* 0x8C */ short countCnt;
    /* 0x8E */ short countNum;
    // Race time in frames, at most 18000.
    /* 0x90 */ short time;
    // The race time at each flag passed.
    /* 0x92 */ short splitTime[3];
    // Camera scene of the opening and closing demos; 7 once the race is over.
    /* 0x98 */ short sceneStep;
    /* 0x9A */ ccGusoRaceTime dispTime;
    /* 0x9E */ char flagNum;
    // Flags passed so far, by ccRaceFlag::no
    /* 0x9F */ char flagOrder[3];
    // Placing, 1 to 3, after the goal.
    /* 0xA2 */ char rank;
    // 1 once the race stops (every flag passed or the time limit), 2 once the
    // result has been shown.
    /* 0xA3 */ char finishFlag;
    /* 0xA4 */ unsigned char startFlag;
    /* 0xA5 */ unsigned char overFlag;
    // Set to run the race again.
    /* 0xA6 */ unsigned char retryFlag;
    /* 0xA7 */ unsigned char endFlag;
    /* 0xA8 */ int unkA8;
    /* 0xAC */ int lastCourse;

    ccGusoRace();
    ~ccGusoRace();
    void StartRace();
    void OpeningDemo();
    void CountDown();
    void Main();
    void Goal();
    void SetResult();
    void TimeOver();
    void DrawTime();
    ccGusoRaceTime ConvTime(short t);
    void Retry();

    void SetTune(ccGusoRaceTune* t)
    {
        maxSpeed = t->maxSpeed;
        accel = t->accel;
        moveRate = t->moveRate;
        stopRate = t->stopRate;
    }
}; /* size 0xb0 */

// The race in progress, 0 when none runs.
extern ccGusoRace* gusoRace;
// Flags by ccRaceFlag::no, 0 while not entered.
extern ccRaceFlag* raceFlag[3];

void ccSetRaceFlag(int no);
ccChar* ccEntryPgFlag(ccEntry* ent);

void ccThGusoRace(ccTscb* tsm);
void ccPassGusoRaceFlag(int no);
unsigned char ccCheckGusoRaceEnd();
unsigned char ccCheckGusoRace();
void ccInitGusoRace();
void ccStartGusoRace(int course);
// Courses are numbered from 1; each returns the course's three entries.
ccGusoRaceRecord* ccGetGusoRaceRecord(int course);
ccGusoRaceRival* ccGetGusoRaceRival(int course);

#endif
