#ifndef PARTY_H
#define PARTY_H

class ccChar;

class ccParty {
public:
    /* 0x00 */ ccChar* memberChar[3];
    /* 0x0C */ int memberID[3];
    /* 0x18 */ int num;

    ccChar* GetMemberChar(int n)
    {
        return memberChar[n];
    }

    int GetMemberID(int n)
    {
        return memberID[n];
    }

    int GetNum()
    {
        return num;
    }

    void InitParty();
    int AddMember(int spcID);
    void DelMember(int listNum);
    int CheckMemberID(int spcID);
    int CheckAnnihilation();
    int GetAliveNum();
}; /* size 0x1c */

extern ccParty ccPartyManager;

int getPartyMenberID(int n);
ccChar* getPartyMenberChar(int n);
int getPartyMenberNum();
unsigned char checkPartyAnnihilation();
int getPartyAliveNum();
int checkPartyMenberNum(int n);
void resignParty(int spcID);

#endif
