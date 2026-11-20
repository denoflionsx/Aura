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
#ifdef __MWERKS__
typedef char check_size_ccFellow[sizeof(ccFellow) == 0x250 ? 1 : -1];
#endif

void ccFellowCheckNote(ccAnmNote* note);
void fellowsAffectFunc(ccChar* ch);

ccSpcChar* ccFellow01Start(int listNum, int cmd);
ccSpcChar* ccFellow02Start(int listNum, int cmd);
ccSpcChar* ccFellow03Start(int listNum, int cmd);
ccSpcChar* ccFellow04Start(int listNum, int cmd);
ccSpcChar* ccFellow05Start(int listNum, int cmd);
ccSpcChar* ccFellow06Start(int listNum, int cmd);
ccSpcChar* ccFellow07Start(int listNum, int cmd);
ccSpcChar* ccFellow08Start(int listNum, int cmd);
ccSpcChar* ccFellow09Start(int listNum, int cmd);
ccSpcChar* ccFellow10Start(int listNum, int cmd);
ccSpcChar* ccFellow11Start(int listNum, int cmd);
ccSpcChar* ccFellow12Start(int listNum, int cmd);
ccSpcChar* ccFellow13Start(int listNum, int cmd);
ccSpcChar* ccFellow14Start(int listNum, int cmd);
ccSpcChar* ccFellow15Start(int listNum, int cmd);
ccSpcChar* ccFellow16Start(int listNum, int cmd);
ccSpcChar* ccFellow17Start(int listNum, int cmd);

#endif
