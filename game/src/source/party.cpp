#include "source/party.h"
#include "source/player.h"
#include "source/spc.h"
#include "source/spcchar.h"
#include <iterator>

ccParty ccPartyManager;
int partyStrategy;

void ccParty::InitParty()
{
    int i;

    num = 1;
    memberChar[0] = plw.pw;
    memberID[0] = (unsigned short)ccGetCharParam(0)->base.id;

    for (i = 1; i < 3; i++) {
        memberChar[i] = 0;
        memberID[i] = -1;
    }
}

int PC_FileAdding(); // filelib.cpp

int ccParty::AddMember(int spcID)
{
    int i;

    // One at a time: a member takes the place only once loaded, so two loading at once (one invited
    // from the menu over the running world as another player joins) would take the same one.
    while (PC_FileAdding()) {
        ccBreathThread(1);
    }

    for (i = 0; i < std::ssize(memberID); i++) {
        if (memberID[i] == -1) {
            memberChar[i] = inviteSpc(spcID);

            if (memberChar[i] == 0) {
                return -1;
            }

            memberID[i] = (unsigned short)spcID;

            num++;
            return i;
        }
    }

    return -1;
}

void ccParty::DelMember(int listNum)
{
    if (listNum > 0) {
        if (memberID[listNum] != -1) {
            memberChar[listNum] = 0;

            disbandSpc(memberID[listNum]);

            memberID[listNum] = -1;
            num--;
        }
    }
}

int ccParty::CheckMemberID(int spcID)
{
    int i;

    for (i = 0; i < std::ssize(memberID); i++) {
        if (memberID[i] == (unsigned short)spcID) {
            return i;
        }
    }

    return -1;
}

int getPartyMenberID(int n)
{
    return ccPartyManager.memberID[n];
}

ccChar* getPartyMenberChar(int n)
{
    return ccPartyManager.memberChar[n];
}

int getPartyMenberNum()
{
    return ccPartyManager.num;
}

inline int ccParty::CheckAnnihilation()
{
    int n;
    int i;
    int dead;

    n = num;
    i = 0;
    dead = 0;
    for (; i < 3; i++) {
        ccChar* c = memberChar[i];

        if (c) {
            int d = c->condition.dead;

            if (d != 0 && d != 5) {
                dead++;
            }
        }
    }

    return dead == n;
}

unsigned char checkPartyAnnihilation()
{
    return ccPartyManager.CheckAnnihilation();
}

// The party size less the members CheckAnnihilation counts as dead.
inline int ccParty::GetAliveNum()
{
    int n;
    int i;
    int dead;

    n = num;
    i = 0;
    dead = 0;
    for (; i < 3; i++) {
        ccChar* c = memberChar[i];

        if (c) {
            int d = c->condition.dead;

            if (d != 0 && d != 5) {
                dead++;
            }
        }
    }

    return n - dead;
}

int getPartyAliveNum()
{
    return ccPartyManager.GetAliveNum();
}

int checkPartyMenberNum(int n)
{
    return ccPartyManager.CheckMemberID(n);
}

void resignParty(int spcID)
{
    int listNum;

    listNum = ccPartyManager.CheckMemberID(spcID);
    if (listNum != -1) {
        ccPartyManager.DelMember(listNum);
    }
}
