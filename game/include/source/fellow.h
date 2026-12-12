#ifndef FELLOW_H
#define FELLOW_H

#include "source/spcchar.h"

class ccFellow : public ccSpcChar {
public:
    /* 0x200 bit 0 */ unsigned char followSW : 1;
    /* 0x200 bit 1 */ unsigned char targetFlag : 1;
    /* 0x204 */ int dispWait;
    /* 0x208 */ int atkDellay;
    /* 0x20C */ float distTg;
    /* 0x210 */ float dircTg;
    /* 0x214 */ float hitZOffset;
    /* 0x220 */ sceVu0FVECTOR diskOffset;
    /* 0x230 */ sceVu0FVECTOR movePos;
    /* 0x240 */ char** motionTbl;

    ccFellow()
    {
    }
    ~ccFellow();
    void Initialize(char** mtbl);
    void SetTargetDirc();
    void Action();
    virtual void Brains()
    {
    }
    virtual void Move();
    virtual void Privately()
    {
    }
    virtual void Main();
    virtual int Attack(ccChar* tp, int);
    virtual void Influence();
    virtual void CheckNote(ccAnmNote* note);
    virtual int UseSkill(int sid, ccChar* tp);
}; /* size 0x250 */

void ccFellowCheckNote(ccAnmNote* note);
void fellowsAffectFunc(ccChar* ch);

int PC_FellowRecordId(int listNum, int id); // port/game/net_members.cpp: the record of the cast member body in place listNum
// Number of fellow definitions; valid character IDs are 1..ccFellowCount().
int ccFellowCount();
// Spawns party character `id` (1-based); returns 0 for an unknown ID.
ccSpcChar* ccFellowStart(int id, int listNum, int cmd);

#endif
