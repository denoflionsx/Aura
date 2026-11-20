#ifndef CCNAVI_H
#define CCNAVI_H

#include "libvu0.h"

class ccLandmark {
public:
    /* 0x00 */ sceVu0FVECTOR pos;
    /* 0x10 */ int name;
    /* 0x14 */ char link[8];
    /* 0x1C */ signed char near[4];
    /* 0x20 */ signed char line[4];
}; /* size 0x30 */
#ifndef PC_PORT
typedef char check_size_ccLandmark[sizeof(ccLandmark) == 0x30 ? 1 : -1];
#endif

class ccPathPos {
public:
    /* 0x00 */ unsigned char x;
    /* 0x01 */ unsigned char y;
    /* 0x02 */ unsigned char prev;
    /* 0x03 */ unsigned char next;
}; /* size 0x4 */
#ifndef PC_PORT
typedef char check_size_ccPathPos[sizeof(ccPathPos) == 0x4 ? 1 : -1];
#endif

class ccPath {
public:
    /* 0x00 */ int num;
    /* 0x04 */ int max;
    /* 0x08 */ ccPathPos* pos;
}; /* size 0xc */
#ifndef PC_PORT
typedef char check_size_ccPath[sizeof(ccPath) == 0xc ? 1 : -1];
#endif

class ccNaviBeaconPos {
public:
    /* 0x00 */ unsigned char x;
    /* 0x01 */ unsigned char y;
}; /* size 0x2 */
#ifndef PC_PORT
typedef char check_size_ccNaviBeaconPos[sizeof(ccNaviBeaconPos) == 0x2 ? 1 : -1];
#endif

class ccNaviBeacon {
public:
    /* 0x00 */ int num;
    /* 0x04 */ ccNaviBeaconPos* pos;
}; /* size 0x8 */
#ifndef PC_PORT
typedef char check_size_ccNaviBeacon[sizeof(ccNaviBeacon) == 0x8 ? 1 : -1];
#endif

class ccNavi {
public:
    /* 0x00 */ sceVu0FVECTOR goalPos;
    /* 0x10 */ signed short startX;
    /* 0x12 */ signed short startY;
    /* 0x14 */ signed short goalX;
    /* 0x16 */ signed short goalY;
    /* 0x18 */ signed short name;
    /* 0x1A */ signed short finishFlag;
    /* 0x1C */ signed short step;
    /* 0x1E */ signed short landmark;
    /* 0x20 */ float dist;
    /* 0x24 */ float dirc;
    /* 0x28 */ signed short mapX;
    /* 0x2A */ signed short mapY;
    /* 0x2C */ signed short mapS;
    /* 0x2E */ unsigned char route[48];
    /* 0x60 */ ccNaviBeacon beacon;

    ccNavi();
    ~ccNavi();
    int RouteSearchByMap(float* start, float* goal);
    unsigned char* SetRouteP2M(unsigned char* rt, int start, int goal);
    unsigned char* SetRouteM2M(unsigned char* rt, int start, int goal);
    unsigned char* SetRouteL2L(unsigned char* rt, int startJCT, int goalJCT);
    unsigned char* SetRouteM2P(unsigned char* rt, int start, int goal);
    unsigned char* SetRouteMainLine(unsigned char* rt, int num, int start, int goal);
    void SetRouteOptimize(unsigned char* rt, float*, float*);
    unsigned char* SearchRouteMainLineLink(unsigned char* rt, int startJCT, int goalJCT);
    float CheckMainLineLink(unsigned char* path, int sml, int gml, int sjct, int gjct, int sw);
    float CheckDistMainLine(int ml, int sjct, int gjct);
    unsigned int CheckCommonMainLine(int jct1, int jct2);
    unsigned char* SetRouteMainLineLink(unsigned char* rt, unsigned char* link);
    int GetDestination(float* p);
    void DispNaviRoute(int);
    void SetDungeonMapInfo();
    int PathFindingInDungeon(float* s, float* g);
    int PathFindingInDungeon(int sx, int sy, int gx, int gy);
    int HeuristicType1(short* bp);
    int ShortPath(short* bp, int x, int y);
    int MakeBeaconTbl(ccPath* tbl, short* bp, int gx, int gy);
    int SetBeacon(ccPath* tbl);
    int LinkInfo(short* bp, int x, int y);
    int MinimumLinkDirc(short* bp, int x, int y);
    int LinkNum(short* bp, int x, int y);
    void CheckBeaconPos(float* p, int n);
    void CheckBeaconPos2D(float* p, int n);

    int GetName()
    {
        return name;
    }
}; /* size 0x70 */
#ifndef PC_PORT
typedef char check_size_ccNavi[sizeof(ccNavi) == 0x70 ? 1 : -1];
#endif

void ccSetNaviMap();
int ccNaviSearchLandmark(int name);
int ccNaviGetLandmarkPos(float* pos, int num);
int ccNaviSearchNearLandmark(float* pos);
int ccNaviSearchNearLandmarkN(float* pos, int n);
void SetPathFindingMap();

extern int landMarkNum;
extern ccLandmark* naviMapPtr;

#endif
