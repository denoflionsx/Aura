// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 741 after 24
#pragma name_counter 774 after 43
#include "cchalt.h"
#include "math.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "source/ccnavi.h"
#include "source/mother.h"
#include "source/navitbl.h"
#include "source/vector.h"
#include "source/world_man.h"
#include "system/libccs.h"
#include "system/libhit.h"
#include "system/syshelper.h"
#include "system/sysmem.h"

typedef u128 u_long128;

class list {
public:
    /* 0x00 */ char num;
    /* 0x04 */ float dist;
}; /* size 0x8 */
#ifndef PC_PORT
typedef char check_size_list[sizeof(list) == 0x8 ? 1 : -1];
#endif

unsigned char buf[65536];
signed short buf2[65536];

int bufFlag;
int searchDepth;
int landMarkNum;
ccLandmark* naviMapPtr;
unsigned char** naviMainLineTbl;
int linkCheckFlag;
char linkCheckMatrix[128][128];
unsigned char jctLink[64];
unsigned char ccNaviNearestRoute[16];
unsigned char ccNaviTempRoute[16];

void ccSetNaviMap()
{
    int i, j;
    ccDummyPosChunk* dp;
    char num[4];
    char markerName[14];
    char markerTAB[11] = "DMY_marker";


    landMarkNum = naviMarkTable[game->town];
    naviMapPtr = naviMapTownTable[game->town];
    naviMainLineTbl = naviMainLinesOfTownTable[game->town];

    for (i = 0; i < landMarkNum; i++) {
        for (j = 0; j < landMarkNum; j++) {
            linkCheckMatrix[i][j] = 0;
        }
    }





    for (i = 1; i < landMarkNum; i++) {
        strcpy(markerName, markerTAB);
        sprintf(num, "%02d", i);
        strcat(markerName, num);
        dp = (ccDummyPosChunk*)worldman->roottown->ccs->GetChunkAdrsF(markerName, 0);
        sceVu0CopyVector(naviMapPtr[i].pos, dp->pos);
    }
}

int ccNaviSearchLandmark(int name)
{
    int i;

    for (i = 1; i < landMarkNum; i++) {
        if (name == naviMapPtr[i].name) {
            return i;
        }
    }

    return -1;
}

int ccNaviGetLandmarkPos(float* pos, int num)
{

    if (num <= 0 || num > landMarkNum) {










        return 0;
    }

    sceVu0CopyVector(pos, naviMapPtr[num].pos);
    return 1;
}

int ccNaviSearchNearLandmark(float* pos)
{
    int i;
    int result;
    float d;
    float dist;
    sceVu0FVECTOR tp;
    result = -1;
    dist = 10000.0f;




    for (i = 1; i < landMarkNum; i++) {
        sceVu0SubVector(tp, naviMapPtr[i].pos, pos);


        if (fabs(tp[2]) > 301.0) {
            continue;
        }
        tp[2] = 0.0f;
        tp[3] = 1.0f;
        d = sqrtf(sceVu0InnerProduct(tp, tp));

        if (d < dist) {
            result = i;
            dist = d;
        }
    }








    return result;
}

int ccNaviSearchNearLandmarkN(float* pos, int n)
{
    int i;
    int j;
    int k;
    int result;
    float d;
    sceVu0FVECTOR tp;
    list* lp;




    lp = (list*)ccMalloc(n * sizeof(list));
    for (i = 0; i < n; i++) {
        lp[i].num = -1;
        lp[i].dist = 10000.0f;
    }


    for (i = 1; i < landMarkNum; i++) {
        sceVu0SubVector(tp, naviMapPtr[i].pos, pos);


        if (fabs(tp[2]) > 301.0) {
            continue;
        }

        tp[2] = 0.0f;
        tp[3] = 1.0f;
        d = sqrtf(sceVu0InnerProduct(tp, tp));

        for (j = 0; j < n; j++) {
            if (d < lp[j].dist) {
                for (k = n - 1; k > j; k--) {
                    lp[k] = lp[k - 1];
                }
                lp[j].num = i;
                lp[j].dist = d;
                break;
            }
        }
    }

    result = lp[n - 1].num;
    ccFree(lp);

    return result;
}

ccNavi::ccNavi()
{
    int i;

    ZERO_VECTOR(goalPos);
    name = -1;
    finishFlag = 1;
    step = 0;
    landmark = 0;
    dist = 0.0f;
    dirc = 0.0f;
    for (i = 0; i < 48; i++) {
        route[i] = 0;
    }
    beacon.num = 0;
    beacon.pos = 0;

    if (game->GetArea() == 2) {
        SetDungeonMapInfo();
    }
}

ccNavi::~ccNavi()
{


    if (beacon.pos) {
        ccFree(beacon.pos);
    }
}

static inline int NearLine(int m)
{
    return abs(naviMapPtr[m].near[0]);
}

int ccNavi::RouteSearchByMap(float* start, float* goal)
{
    int smp;
    int gmp;
    int slp;
    int glp;
    int result;
    unsigned char* temp;
    sceVu0FVECTOR sp;
    sceVu0FVECTOR gp;
    sceVu0FVECTOR tp;
    int i;
    int nn;
    result = 1;












    smp = ccNaviSearchNearLandmark(start);


    gmp = ccNaviSearchNearLandmark(goal);


    if (smp == gmp) {

        sceVu0CopyVector(sp, start);
        sceVu0CopyVector(gp, goal);
        sp[2] += 150.0f;
        gp[2] += 150.0f;
        tp[0] = ccHitCheckLM2(sp, gp, result);



        route[0] = 0xFE;



        route[1] = smp;






        route[2] = 0xFF;

        if (tp[0] == -1.0f) {
            result = 0;
        }
    }
    else {


        for (i = 0; i < 8; i++) {
            if (naviMapPtr[smp].link[i] == -1) {
                break;
            }
            if (gmp == naviMapPtr[smp].link[i]) {


                route[0] = 0xFE;
                route[1] = smp;
                route[2] = gmp;
                route[3] = 0xFF;
                goto set;
            }
        }


        slp = NearLine(smp);


        glp = NearLine(gmp);


        temp = route;


        temp = SetRouteP2M(temp, 0xFE, smp);


        if (smp != slp) {
            temp = SetRouteM2M(temp, smp, slp);
        }


        if (slp != glp) {
            temp = SetRouteL2L(temp, slp, glp);
        }


        if (gmp != glp) {
            temp = SetRouteM2M(temp, glp, gmp);
        }


        SetRouteM2P(temp, gmp, 0xFF);


        temp = route;
        SetRouteOptimize(temp, start, goal);
    }
set:

    name = naviMapPtr[gmp].name;


    finishFlag = 0;


    step = 0;
    while (route[++step] != 0xFF) {
    }



    if (step >= 40) {
        nn = 0;
        while (route[++nn] != 0xFF) {
        }




        CC_HALT()
    }


    ccNaviGetLandmarkPos(tp, smp);
    sceVu0SubVector(tp, tp, start);
    dist = sqrtf(sceVu0InnerProduct(tp, tp));


    dirc = atan2f(tp[0], -1.0f * tp[1]);


    landmark = 1;


    sceVu0CopyVector(goalPos, goal);

    return result;
}

unsigned char* ccNavi::SetRouteP2M(unsigned char* rt, int start, int goal)
{
    rt[0] = start;
    rt[1] = goal;

    return rt + 2;
}

unsigned char* ccNavi::SetRouteM2M(unsigned char* rt, int start, int goal)
{
    int i;

    if (start == goal) {
        rt[0] = start;
        return rt + 1;
    }


    for (i = 0; i < 8; i++) {
        if (goal == naviMapPtr[start].link[i]) {
            rt[0] = start;
            rt[1] = goal;
            return rt + 2;
        }
    }





    CC_HALT()

    return rt;
}

unsigned char* ccNavi::SetRouteL2L(unsigned char* rt, int startJCT, int goalJCT)
{
    int i;
    int j;
    int l1;
    int l2;



    if (startJCT == goalJCT) {
        rt[0] = goalJCT;
        return rt + 1;
    }


    for (i = 0; i < 4; i++) {
        l1 = naviMapPtr[startJCT].line[i];
        if (l1 < 0) {
            break;
        }

        for (j = 0; j < 4; j++) {
            l2 = naviMapPtr[goalJCT].line[j];
            if (l2 < 0) {
                break;
            }

            if (l1 == l2) {

                rt = SetRouteMainLine(rt, l1, startJCT, goalJCT);
                return rt;
            }
        }
    }








    return SearchRouteMainLineLink(rt, startJCT, goalJCT);
}

unsigned char* ccNavi::SetRouteM2P(unsigned char* rt, int start, int goal)
{
    rt[0] = start;
    rt[1] = goal;

    return rt + 2;
}

unsigned char* ccNavi::SetRouteMainLine(unsigned char* rt, int num, int start, int goal)
{
    unsigned char* line;
    int f;
    int i;
    int j;
    int k;

    line = naviMainLineTbl[num];
    k = line[2];
    j = line[k * 2 + 3];
    k = k * 2 + 4;
    f = 0;


    for (i = 0; i < j; i++, k++) {
        if (start == line[k]) {
            goto found;
        }
        if (goal == line[k]) {
            f = 1;
        }
    }



    CC_HALT()
found:


    if (f) {
        while (goal != line[k]) {
            *rt++ = line[k];
            k--;
        }
    }
    else {
        while (goal != line[k]) {
            *rt++ = line[k];
            k++;
        }
    }

    *rt = goal;

    return rt + 1;
}

void ccNavi::SetRouteOptimize(unsigned char* rt, float*, float*)
{
    int s;
    int g;
    unsigned char* p1;
    unsigned char* p2;

    s = 0xFE;
    g = 0xFF;
    p1 = rt;
    while (*p1 == s) {
        p1++;
    }

    p2 = p1;
    p1 = rt;

    while (1) {

        if (*p2 == g) {
            break;
        }
        if (*p1 != *p2) {
            p1[1] = *p2;
            p1++;
        }
        p2++;
    }










    p1[1] = g;
}

unsigned char* ccNavi::SearchRouteMainLineLink(unsigned char* rt, int startJCT, int goalJCT)
{
    int i;
    int j;
    int ln1;
    int ln2;
    int ml;
    int findIT;
    float dn;
    float dd;
    findIT = 0;
    dn = 50000.0f;



    jctLink[0] = 0;
    ccNaviNearestRoute[0] = 0;
    searchDepth = 0;

    for (i = 0; i < landMarkNum; i++) {
        for (j = 0; j < landMarkNum; j++) {
            linkCheckMatrix[i][j] = 0;
        }
    }
















    for (i = 0; i < 4; i++) {
        ln1 = naviMapPtr[startJCT].line[i];
        if (ln1 < 0) {
            break;
        }
        ml = ln1;
        linkCheckFlag = 0;











        for (j = 0; j < 4; j++) {
            ln2 = naviMapPtr[goalJCT].line[j];
            if (ln2 < 0) {
                break;
            }







            linkCheckFlag |= 1 << ml;










            ccNaviTempRoute[0] = 0;
            dd = CheckMainLineLink(ccNaviTempRoute, ml, ln2, startJCT, goalJCT, 1);


            if (ccNaviTempRoute[0]) {















                if (dn > dd) {
                    int t;
                    dn = dd;
                    for (t = 0; t < 16; t++) {
                        ccNaviNearestRoute[t] = ccNaviTempRoute[t];
                    }
                }

                findIT++;
            }
        }
    }

    {
        int t;
















        for (t = 0; t < ccNaviNearestRoute[0]; t++) {
            jctLink[0]++;
            jctLink[jctLink[0]] = ccNaviNearestRoute[t + 1];
        }
    }

    jctLink[0]++;
    jctLink[jctLink[0]] = startJCT;






    return SetRouteMainLineLink(rt, jctLink);
}

float ccNavi::CheckMainLineLink(unsigned char* path, int sml, int gml, int sjct, int gjct, int sw)
{
    int a;
    int s;
    int p;
    unsigned char* nearest;
    unsigned char* temp;
    float dn;
    float dd;
    unsigned char* m;
    unsigned int linkCheckFlagOrg;
    dn = 50000.0f;




    if (++searchDepth > 4) {



        searchDepth--;
        return -1.0f;
    }






    if (sml == gml) {
        if (sjct == gjct) {

            dn = 0.0f;


            path[0]++;
            path[path[0]] = gjct;
        }
        else {
            dn = CheckDistMainLine(sml, sjct, gjct);


            path[0]++;
            path[path[0]] = gjct;


            path[0]++;
            path[path[0]] = sjct;
        }









        searchDepth--;
        return dn;
    }

    nearest = (unsigned char*)ccMalloc(16);
    temp = (unsigned char*)ccMalloc(16);


    if (sw) {

        nearest[0] = 0;


        m = naviMainLineTbl[sml];









        for (a = 0; a < m[2]; a++) {
            s = m[a * 2 + 3];
            p = m[a * 2 + 4];


            if (!(linkCheckFlag & (1 << s))) {













                if (s != gml) {
                    linkCheckFlag |= 1 << s;
                }
                linkCheckFlagOrg = linkCheckFlag;









                temp[0] = 0;
                dd = CheckMainLineLink(temp, s, gml, p, gjct, 1);

                linkCheckFlag = linkCheckFlagOrg;

                if (temp[0]) {















                    if (dn > dd) {
                        int t;
                        dn = dd;
                        for (t = 0; t < 16; t++) {
                            nearest[t] = temp[t];
                        }
                    }
                }
            }
        }


        if (nearest[0]) {
            int t;

            for (t = 0; t < nearest[0]; t++) {
                path[0]++;
                path[path[0]] = nearest[t + 1];
            }


            path[0]++;
            path[path[0]] = sjct;


            dn += CheckDistMainLine(sml, sjct, nearest[nearest[0]]);
        }
    }









    ccFree(nearest);
    ccFree(temp);
    searchDepth--;

    return dn;
}

float ccNavi::CheckDistMainLine(int ml, int sjct, int gjct)
{
    int a;
    int b;
    int i;
    int j;
    unsigned char* m;
    float dn;
    sceVu0FVECTOR tp;
    dn = 0.0f;



    if (sjct == gjct) {
        return dn;
    }

    m = naviMainLineTbl[ml];

    j = m[2];
    j = j * 2 + 4;
    i = m[j - 1];

    for (a = 0; a < i; a++) {
        b = m[j + a];

        if (b == sjct) {
            b = gjct;
            goto found;
        }
        else if (b == gjct) {
            b = sjct;
            goto found;
        }
    }





    CC_HALT()
found:

    while (b != m[j + a]) {
        sceVu0SubVector(tp, naviMapPtr[static_cast<int>(m[j + a])].pos, naviMapPtr[static_cast<int>(m[j + a + 1])].pos);
        dn += sqrtf(sceVu0InnerProduct(tp, tp));
        a++;
    }

    return dn;
}

unsigned int ccNavi::CheckCommonMainLine(int jct1, int jct2)
{
    int a;
    int b;
    int i;
    int j;
    unsigned int result;

    result = 0;


    for (i = 0; i < 4; i++) {
        a = naviMapPtr[jct1].line[i];
        if (a < 0) {
            break;
        }

        for (j = 0; j < 4; j++) {
            b = naviMapPtr[jct2].line[j];
            if (b < 0) {
                break;
            }

            if (a == b) {
                result = (result << 8) | a;
            }
        }
    }

    return result;
}

unsigned char* ccNavi::SetRouteMainLineLink(unsigned char* rt, unsigned char* link)
{
    int i;
    int k;
    int line;
    int start;
    int goal;
    unsigned int j;
    float d;
    float dd;
    for (i = link[0]; i >= 2; i--) {
        d = 50000.0f;
        start = link[i];
        goal = link[i - 1];


        j = CheckCommonMainLine(start, goal);

        if (!j) {

            CC_HALT()
        }
    next_line:


        k = j & 0xFF;
        j >>= 8;


        dd = CheckDistMainLine(k, start, goal);


        if (d >= dd) {
            d = dd;
            line = k;
        }

        if (j) {
            goto next_line;
        }
        rt = SetRouteMainLine(rt, line, start, goal);
    }

    return rt;
}

int ccNavi::GetDestination(float* p)
{

    switch (game->GetArea()) {

    case 0:
        if (landmark < step) {
            sceVu0CopyVector(p, naviMapPtr[route[landmark]].pos);
            return landmark;
        }
        sceVu0CopyVector(p, goalPos);
        return 0;



    case 2:
        if (landmark < step) {
            CheckBeaconPos(p, landmark);
            return landmark;
        }
        sceVu0CopyVector(p, goalPos);
        return 0;
    case 1:
        break;
    }




    return 0;
}

void ccNavi::DispNaviRoute(int)
{
    int i;

    i = 0;
}

void ccNavi::SetDungeonMapInfo()
{
    sceVu0IVECTOR mm;


    worldman->Get2DMapInfo(mm);
    mapX = mm[0];
    mapY = mm[1];
    mapS = mm[2];
}

int ccNavi::PathFindingInDungeon(float* s, float* g)
{
    sceVu0FVECTOR s2;
    sceVu0FVECTOR g2;

    worldman->Get2DPos(s, s2);
    worldman->Get2DPos(g, g2);

    return PathFindingInDungeon((int)s2[0], (int)s2[1], (int)g2[0], (int)g2[1]);
}

int ccNavi::PathFindingInDungeon(int sx, int sy, int gx, int gy)
{
    int result;
    int x;
    int y;
    int tx;
    int ty;
    int n;
    unsigned char* t;
    ccPath linkTbl;
    if (!bufFlag) {
        return -1;
    }

    if (game->GetArea() == 2) {








        if (sx == gx && sy == gy) {
            return 0;
        }


        if (sx < mapX || sx > mapX + mapS - 1 || sy < mapY || sy > mapY + mapS - 1 || gx < mapX || gx > mapX + mapS - 1 || gy < mapY || gy > mapY + mapS - 1) {



            return 0;
        }



        if (!(buf[gy + (gx << 8)] & 0xF)) {






            return -1;
        }




        t = worldman->Get2DMapPtr();




        if (t) {


            for (x = mapX; x < mapX + mapS; x++) {
                for (y = mapY; y < mapY + mapS; y++) {
                    buf2[y + (x << 8)] = -1;
                    buf[y + (x << 8)] &= 0xF;
                }
            }


            buf2[sy + (sx << 8)] = 0;


            buf2[gy + (gx << 8)] = -2;


            n = HeuristicType1(buf2);

            if (n) {
                tx = n & 0xFFFF;
                ty = n >> 16;
                gx = tx;
                gy = ty;
                result = 2;


                if (sx == gx && sy == gy) {
                    return result;
                }



                return 2;
            }



            if (!ShortPath(buf2, gx, gy)) {




                return 0;
            }




            if (!MakeBeaconTbl(&linkTbl, buf2, gx, gy)) {




                return 0;
            }





            SetBeacon(&linkTbl);


            name = 0;
            landmark = 0;
            startX = sx;
            startY = sy;
            goalX = gx;
            goalY = gy;
            finishFlag = 0;
            ccFree(linkTbl.pos);

            result = 1;

            return result;
        }
    }

    return 0;
}

int ccNavi::HeuristicType1(short* bp)
{
    int a;
    int b;
    int x;
    int y;
    int n;
    int m;
    int result;
    b = 0;
repeat:


    for (x = mapX; x < mapX + mapS; x++) {
        for (y = mapY; y < mapY + mapS; y++) {


            a = bp[y + (x << 8)];


            if (a == -2) {

                if ((result = LinkNum(bp, x, y)) > 1) {
                    return 0;
                }
            }


            if (a == b) {


                if (y - 1 >= 0) {
                    n = bp[(y - 1) + (x << 8)];
                    m = buf[(y - 1) + (x << 8)];
                    if (n == -1 && m) {
                        bp[(y - 1) + (x << 8)] = b + 1;
                    }
                }


                if (x + 1 < 256) {
                    n = bp[y + ((x + 1) << 8)];
                    m = buf[y + (x << 8) + 0x100];
                    if (n == -1 && m) {
                        bp[y + ((x + 1) << 8)] = b + 1;
                    }
                }


                if (y + 1 < 256) {
                    n = bp[(y + 1) + (x << 8)];
                    m = buf[(y + 1) + (x << 8)];
                    if (n == -1 && m) {
                        bp[(y + 1) + (x << 8)] = b + 1;
                    }
                }


                if (x - 1 >= 0) {
                    n = bp[y + ((x - 1) << 8)];
                    m = buf[y + (x << 8) - 0x100];
                    if (n == -1 && m) {
                        bp[y + ((x - 1) << 8)] = b + 1;
                    }
                }
            }
        }
    }

    b++;

    if (b < mapS * 14 / 10) {
        goto repeat;
    }




















































    return 0;
}

int ccNavi::ShortPath(short* bp, int x, int y)
{
    int a;




    for (;;) {
        a = MinimumLinkDirc(bp, x, y);

        if (a == -1) {



            return 0;
        }








        buf[y + (x << 8)] |= 0x80;


        switch (a) {
        case 0:
            y--;
            break;
        case 1:
            x++;
            break;
        case 2:
            y++;
            break;
        case 3:
            x--;
            break;
        }


        if (bp[y + (x << 8)] == 0) {







            buf[y + (x << 8)] |= 0x80;
            return 1;
        }
        else if (bp[y + (x << 8)] & 0x80) {
            break;
        }
    }



    return 0;
}

int ccNavi::MakeBeaconTbl(ccPath* tbl, short* bp, int gx, int gy)
{
    int x;
    int y;
    int i;
    int n;
    for (x = mapX; x < mapX + mapS; x++) {
        for (y = mapY; y < mapY + mapS; y++) {
            i = buf[y + (x << 8)];
            if (!(i & 0x80)) {
                bp[y + (x << 8)] = -1;
            }
        }
    }


    n = 0;
    x = gx;
    y = gy;

    while (bp[y + (x << 8)] != 0) {

        if (bp[y + (x << 8)] != -1) {


            i = LinkInfo(bp, x, y);


            if (bp[y + (x << 8)] == -2 || i == 3 || i == 6 || i == 12 || i == 9) {


                buf[y + (x << 8)] |= 0x20;
            }
        }


        n++;


        i = MinimumLinkDirc(bp, x, y);


        switch (i) {
        case 0:
            y--;
            break;

        case 1:
            x++;
            break;

        case 2:
            y++;
            break;

        case 3:
            x--;
            break;

        default:




            return 0;
        }
    }


    tbl->num = n;
    int result = n;
    x = gx;
    y = gy;

    tbl->pos = (ccPathPos*)ccMalloc(n * 4);


    while (bp[y + (x << 8)] != 0) {


        tbl->pos[n - 1].x = x;
        tbl->pos[n - 1].y = y;
        tbl->pos[n - 1].prev = n - 2;
        tbl->pos[n - 1].next = n;
        n--;


        i = MinimumLinkDirc(bp, x, y);


        switch (i) {
        case 0:
            y--;
            break;

        case 1:
            x++;
            break;

        case 2:
            y++;
            break;

        case 3:
            x--;
            break;

        default:




            return 0;
        }
    }

    tbl->pos[0].prev = 0xFF;
    tbl->pos[tbl->num - 1].next = 0xFF;
    tbl->max = tbl->num;

    return result;
}

int ccNavi::SetBeacon(ccPath* tbl)
{
    int i;
    int n;
    i = 0;
    n = 0;



    if (beacon.pos) {
        ccFree(beacon.pos);
    }


    beacon.pos = (ccNaviBeaconPos*)ccMalloc(tbl->num * 4);
    for (;;) {



        beacon.pos[n].x = tbl->pos[i].x;
        beacon.pos[n].y = tbl->pos[i].y;

        n++;
        if (tbl->pos[i].next == 0xFF) {
            break;
        }
        i = tbl->pos[i].next;
    }

    beacon.num = n;
    step = n;

    for (i = 0; i < n; i++) {
        route[i] = i;
    }

    return n;
}

int ccNavi::LinkInfo(short* bp, int x, int y)
{
    int result;

    result = 0;




    if (y - 1 >= mapY) {




        result |= bp[(y - 1) + (x << 8)] != -1 ? 1 : 0;
    }



    if (x + 1 < mapX + mapS) {




        result |= bp[y + ((x + 1) << 8)] != -1 ? 2 : 0;
    }



    if (y + 1 < mapY + mapS) {




        result |= bp[(y + 1) + (x << 8)] != -1 ? 4 : 0;
    }



    if (x - 1 >= mapX) {




        result |= bp[y + ((x - 1) << 8)] != -1 ? 8 : 0;
    }


    return result;
}

int ccNavi::MinimumLinkDirc(short* bp, int x, int y)
{
    signed short n;
    signed short m;
    signed short d;

    m = 0x7FFF;
    d = -1;



    if (y - 1 >= mapY) {




        n = bp[(y - 1) + (x << 8)];
        if (n >= 0 && n < m) {
            m = n;
            d = 0;
        }
    }



    if (x + 1 < mapX + mapS) {




        n = bp[y + ((x + 1) << 8)];
        if (n >= 0 && n < m) {
            m = n;
            d = 1;
        }
    }



    if (y + 1 < mapY + mapS) {




        n = bp[(y + 1) + (x << 8)];
        if (n >= 0 && n < m) {
            m = n;
            d = 2;
        }
    }



    if (x - 1 >= mapX) {




        n = bp[y + ((x - 1) << 8)];
        if (n >= 0 && n < m) {
            m = n;
            d = 3;
        }
    }

    return d;
}

int ccNavi::LinkNum(short* bp, int x, int y)
{
    int n;
    int t;

    n = 0;




    if (y - 1 >= mapY) {




        t = bp[(y - 1) + (x << 8)];
        if (t > 0 && (t & 0xF)) {
            n++;
        }
    }



    if (x + 1 < mapX + mapS) {




        t = bp[y + ((x + 1) << 8)];
        if (t > 0 && (t & 0xF)) {
            n++;
        }
    }



    if (y + 1 < mapY + mapS) {




        t = bp[(y + 1) + (x << 8)];
        if (t > 0 && (t & 0xF)) {
            n++;
        }
    }



    if (x - 1 >= mapX) {




        t = bp[y + ((x - 1) << 8)];
        if (t > 0 && (t & 0xF)) {
            n++;
        }
    }


    return n;
}

#pragma optimization_level 1

void ccNavi::CheckBeaconPos(float* p, int n)
{

    sceVu0FVECTOR b;

    *(u_long128*)b = 0;
    b[0] = beacon.pos[route[n]].x;
    b[1] = beacon.pos[route[n]].y;
    worldman->Get3DPos(p, b);
}
#pragma optimization_level reset

#pragma optimization_level 1

void ccNavi::CheckBeaconPos2D(float* p, int n)
{
    *(u_long128*)p = 0;
    p[0] = beacon.pos[route[n]].x;
    p[1] = beacon.pos[route[n]].y;
}
#pragma optimization_level reset

static inline int NaviBit0(unsigned char* t, int x, int y)
{
    if (y - 1 < 0) {
        return 0;
    }

    if (t[(y - 1) + (x << 8)] != 0 && t[(y - 1) + (x << 8)] != 4) {
        return 1;
    }

    return 0;
}

static inline int NaviBit1(unsigned char* t, int x, int y)
{
    if (x + 1 > 255) {
        return 0;
    }

    if (t[y + (x << 8) + 256] != 0 && t[y + (x << 8) + 256] != 4) {
        return 2;
    }

    return 0;
}

static inline int NaviBit2(unsigned char* t, int x, int y)
{
    if (y + 1 > 255) {
        return 0;
    }

    if (t[(y + 1) + (x << 8)] != 0 && t[(y + 1) + (x << 8)] != 4) {
        return 4;
    }

    return 0;
}

static inline int NaviBit3(unsigned char* t, int x, int y)
{
    if (x - 1 < 0) {
        return 0;
    }

    if (t[y + (x << 8) - 256] != 0 && t[y + (x << 8) - 256] != 4) {
        return 8;
    }

    return 0;
}

static inline int NaviBitSum(int b8, int b4, int b2, int b1)
{
    return b1 + (b2 + (b8 + b4));
}

void SetPathFindingMap()
{
    int a;
    int x;
    int y;
    unsigned char* t;
    sceVu0IVECTOR mm;

    if (game->GetArea() == 2) {
        worldman->Get2DMapInfo(mm);
        t = worldman->Get2DMapPtr();
        if (t) {
            for (x = mm[0]; x < mm[0] + mm[2]; x++) {
                for (y = mm[1]; y < mm[1] + mm[2]; y++) {
                    buf[y + (x << 8)] = 0;
                }
            }

            for (x = mm[0]; x < mm[0] + mm[2]; x++) {
                for (y = mm[1]; y < mm[1] + mm[2]; y++) {
                    if ((a = t[y + (x << 8)]) != 0) {
                        if (a != 4) {
                            buf[y + (x << 8)] = NaviBitSum(NaviBit3(t, x, y), NaviBit2(t, x, y), NaviBit1(t, x, y), NaviBit0(t, x, y));
                        }
                    }
                }
            }

            bufFlag = 1;
        }
    }
}
