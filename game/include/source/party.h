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
#ifdef PC_PORT
        // Event scripts ask for member 3 of a party of three (0-2): on the PS2 that read memberID[0],
        // Kite's 0, as a null pointer; with 8-byte pointers it reads two IDs as one (logged upstream)
        if (n < 0 || n >= 3) {
            return nullptr;
        }
#endif
        return memberChar[n];
    }

    int GetMemberID(int n)
    {
#ifdef PC_PORT
        if (n < 0 || n >= 3) {
            return -1;
        }
#endif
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
