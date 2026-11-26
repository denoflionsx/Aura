// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 748
#pragma name_counter 900000 after 37
#pragma name_counter 785 after 41
#pragma name_counter 958 after 149
#pragma name_counter 1193 after 309
#pragma name_counter 1215 after 324
#pragma name_counter 1431 after 527
#include "cchalt.h"
#include "libcdvd.h"
#include "sifdev.h"
#include "string.h"
#include "source/datatbl.h"
#include "source/filelib.h"
#ifdef PC_PORT
#include "pc_files.h"
static FILEDATA g_overlayFD; // (an overlay entry's size and flag in its table entry's place)
#endif
#include "source/loaddisp.h"
#include "system/cdvd.h"
#include "system/font.h"
#include "system/libccs.h"
#include "system/ringbuff.h"
#include "system/sprite.h"
#include "system/sysmem.h"
#include "system/thread.h"
#include "system/ungzip.h"

class FILELIST {
public:
    /* 0x00 */ int category;
    /* 0x04 */ char name[32];
    /* 0x24 */ signed short deleteCnt;
    /* 0x26 */ signed short addFlag;
}; /* size 0x28 */
#ifndef PC_PORT
typedef char check_size_FILELIST[sizeof(FILELIST) == 0x28 ? 1 : -1];
#endif

static int addFileCheck;

static FILEDATA directCCSTbl[16];
static int directNum;

static char* categoryPathTbl[20] = {
    "cdrom0:\\DATA\\cmn.bin",  "cdrom0:\\DATA\\gcmn.bin",   "cdrom0:\\DATA\\demo.bin",    "cdrom0:\\DATA\\desktop.bin", "cdrom0:\\DATA\\toppage.bin",
    "cdrom0:\\DATA\\menu.bin", "cdrom0:\\DATA\\effect.bin", "cdrom0:\\DATA\\equip.bin",   "cdrom0:\\DATA\\skill.bin",   "cdrom0:\\DATA\\spc.bin",
    "cdrom0:\\DATA\\pc.bin",   "cdrom0:\\DATA\\npc.bin",    "cdrom0:\\DATA\\gimmick.bin", "cdrom0:\\DATA\\enemy.bin",   "cdrom0:\\DATA\\boss.bin",
    "cdrom0:\\DATA\\town.bin", "cdrom0:\\DATA\\field.bin",  "cdrom0:\\DATA\\dungeon.bin", "cdrom0:\\DATA\\event.bin",   "cdrom0:\\DATA\\",
};

static FILEDATA* categoryFDTbl[20] = {
    cmnCCSTbl, gcmnCCSTbl, demoCCSTbl,    desktopCCSTbl, toppageCCSTbl, menuCCSTbl, effectCCSTbl, equipCCSTbl,   skillCCSTbl, spcCCSTbl,
    pcCCSTbl,  npcCCSTbl,  gimmickCCSTbl, enemyCCSTbl,   bossCCSTbl,    townCCSTbl, fieldCCSTbl,  dungeonCCSTbl, eventCCSTbl, directCCSTbl,
};

static ulong cateCDOfsTbl[20] = {
#include "source/datatbl_offsets.inc"
};

int sceneFileListNum;
int sceneFileListNumOld;
FILELIST sceneFileList[128];
static FILELIST dbgList[128];
static FILELIST* list3[128];
static unsigned char exist[128];
static ccStream* ccsLoad[128];
static ulong* ccsPtr2[128];
static int existNum;
static int existCheckFlag;

// FAKEMATCH. Both file-list searches normalize the lookup name into a 64-byte buffer.
static int CompareFileListName(const char (&name)[64], const FILELIST& entry)
{
    return strcmp(name, entry.name);
}

static int fileConflictCheck(ccFileList* check);
static void ccFileListLoad(void* data);
FILEDATA* searchFname(FILELIST* list);
static void ccLoadFLStart();
static int loadCheck();

void ccInitFileList()
{

    int i;

    sceneFileListNum = 0;
    for (i = 0; i < 128; i++) {
        sceneFileList[i].category = -1;
        strcpy(sceneFileList[i].name, "NULL");
        sceneFileList[i].deleteCnt = 0;
        sceneFileList[i].addFlag = -1;
    }
    for (i = 0; i < 16; i++) {
        strcpy(directCCSTbl[i].fn, "NULL");
        directCCSTbl[i].ofs = 0;
        directCCSTbl[i].size = 0;
        directCCSTbl[i].flag = 0;
    }
    directNum = 0;

    addFileCheck = 0;
    existCheckFlag = 0;
}

int ccFileListDeleteOne(ccFileList* fl)
{
    int i;
    int j;
    int j2;
    char name[64];
    char* tmp;

    j = 0;
    if (fl->category == -1 || fl->name == 0) {
        return 0;
    }

    strcpy(name, fl->name);
    tmp = strchr(name, '.');
    if (tmp) {
        strupr(name);
    }
    else {
        strcat(name, ".ccs");
        strupr(name);
    }

    for (i = 0; i < sceneFileListNum; i++) {
        if (fl->category == dbgList[i].category) {
            if (CompareFileListName(name, dbgList[i]) == 0) {
                dbgList[i].deleteCnt--;
                if (dbgList[i].deleteCnt == 0) {
                    delete ccsLoad[i];
                    if (fl->category == 19) {
                        directNum--;
                    }
                    ccsLoad[i] = 0;
                    dbgList[i].category = -1;
                    strcpy(dbgList[i].name, "NULL");




                    for (j2 = 0; j2 < sceneFileListNum; j2++) {
                        if (fl->category == sceneFileList[j2].category) {
                            if (CompareFileListName(name, sceneFileList[j2]) == 0) {
                                sceneFileList[j2].category = -1;
                                strcpy(sceneFileList[j2].name, "NULL");
                                sceneFileList[j2].deleteCnt = 0;
                                for (; j2 < sceneFileListNum; j2++) {
                                    sceneFileList[j2].category = sceneFileList[j2 + 1].category;
                                    strcpy(sceneFileList[j2].name, sceneFileList[j2 + 1].name);
                                    sceneFileList[j2].deleteCnt = sceneFileList[j2 + 1].deleteCnt;
                                    sceneFileList[j2].addFlag = sceneFileList[j2 + 1].addFlag;
                                }
                                break;
                            }
                        }
                    }
                    sceneFileListNum--;

                    for (j2 = i; j2 < sceneFileListNumOld; j2++) {
                        dbgList[j2] = dbgList[j2 + 1];
                    }
















                    for (j2 = i; j2 < sceneFileListNumOld; j2++) {
                        ccsLoad[j2] = ccsLoad[j2 + 1];
                    }
                    sceneFileListNumOld--;




                    return 1;
                }
            }
        }
    }
    return 0;
}

void ccAddFileList(ccFileList* fl)
{
    int i;
    FILELIST* sfl;
    char* tmp;
    i = sceneFileListNum;

    sfl = &sceneFileList[i];





    while (fl->category >= 0 && fl->name != 0) {
        if (i >= 127) {

            ccHalt();
            break;
        }

        if (fileConflictCheck(fl)) {
            fl++;
            continue;
        }
        sfl->deleteCnt++;
        sfl->category = fl->category;
        sfl->addFlag = -1;
        strcpy(sfl->name, fl->name);

        tmp = strchr(sfl->name, '.');
        if (tmp) {
            strupr(sfl->name);
        }
        else {
            strcat(sfl->name, ".ccs");
            strupr(sfl->name);
        }

        if (fl->category == 19) {
            if (directNum >= 16) {

                fl++;
                continue;
            }

            strcpy(directCCSTbl[directNum].fn, fl->name);

            directCCSTbl[directNum].ofs = 0;
            directCCSTbl[directNum].size = -1;
            directCCSTbl[directNum].flag = 0;
            directNum++;
        }
        sfl++;
        fl++;
        i++;
        sceneFileListNum = i;
    }
    sfl->category = -1;

    strcpy(sfl->name, "NULL");
    sceneFileListNum = i;
}

void ccAddFileListOne(ccFileList* fl)
{
    FILELIST* sfl;
    char* tmp;
    sfl = &sceneFileList[sceneFileListNum];



    if (fl->category == -1 || fl->name == 0) {
        return;
    }





    if (sceneFileListNum <= 126) {

        if (fileConflictCheck(fl)) {
            return;
        }
        sfl->deleteCnt++;
        sfl->category = fl->category;
        sfl->addFlag = -1;

        strcpy(sfl->name, fl->name);

        tmp = strchr(sfl->name, '.');
        if (tmp) {
            strupr(sfl->name);
        }
        else {
            strcat(sfl->name, ".ccs");
            strupr(sfl->name);
        }

        if (fl->category == 19) {
            if (directNum > 15) {
                return;
            }


            strcpy(directCCSTbl[directNum].fn, fl->name);

            directCCSTbl[directNum].ofs = 0;
            directCCSTbl[directNum].size = -1;
            directCCSTbl[directNum].flag = 0;
            directNum++;
        }


        sfl[1].category = -1;
        strcpy(sfl[1].name, "NULL");
        sceneFileListNum++;
    }
    else {
        ccHalt();
    }
}

void ccAddFileListName(int c, char* n)
{
    ccFileList fl;
    FILELIST* sfl;
    char* tmp;
    sfl = &sceneFileList[sceneFileListNum];


    fl.category = c;
    fl.name = n;

    if (fl.category == -1 || fl.name == 0) {
        return;
    }





    if (sceneFileListNum <= 126) {

        if (fileConflictCheck(&fl)) {
            return;
        }
        sfl->deleteCnt++;
        sfl->category = c;
        sfl->addFlag = -1;
        strcpy(sfl->name, n);

        tmp = strchr(sfl->name, '.');
        if (tmp) {
            strupr(sfl->name);
        }
        else {
            strcat(sfl->name, ".ccs");
            strupr(sfl->name);
        }
        if (c == 19) {
            if (directNum > 15) {
                return;
            }


            strcpy(directCCSTbl[directNum].fn, n);
            strupr(directCCSTbl[directNum].fn);
            directCCSTbl[directNum].ofs = 0;
            directCCSTbl[directNum].size = -1;
            directCCSTbl[directNum].flag = 0;
            directNum++;
        }


        sfl[1].category = -1;
        strcpy(sfl[1].name, "NULL");
        sceneFileListNum++;
    }
    else {
        ccHalt();
    }
}

static int fileConflictCheck(ccFileList* check)
{
    int i;
    char name[64];
    char* tmp;

    strcpy(name, check->name);
    tmp = strchr(name, '.');
    if (tmp) {
        strupr(name);
    }
    else {
        strcat(name, ".ccs");
        strupr(name);
    }

    for (i = 0; i < sceneFileListNum; i++) {
        if (CompareFileListName(name, sceneFileList[i]) == 0) {
            if (check->category) {


                sceneFileList[i].deleteCnt++;
            }
            return 1;
        }
    }
    return 0;
}

void ccFileExistCheck(int loadtype)
{
    int i;
    int j;
    int num;


    if (existCheckFlag && !loadtype) {
        return;
    }
    num = 0;
    for (i = 0; i < sceneFileListNumOld; i++) {

        if (dbgList[i].category == 0) {
            exist[i] = 1;
            num++;
            continue;
        }


        for (j = 0; j < sceneFileListNum; j++) {
            if (dbgList[i].addFlag == 1 && !loadtype) {


                exist[i] = 0;
                break;
            }
            if (dbgList[i].category == sceneFileList[j].category && strcmp(dbgList[i].name, sceneFileList[j].name) == 0) {


                exist[i] = 1;
                num++;

                break;
            }
            exist[i] = 0;
        }
        if (!exist[i]) {
            delete ccsLoad[i];
            ccsLoad[i] = 0;
            dbgList[i].category = -1;
            strcpy(dbgList[i].name, "NULL");
        }
    }


















    existNum = num;
    existCheckFlag = 1;
}

void ccLoadResourceFL()
{
    ccTscb* tsm;
    ccTscb* tsm2;
    int i;
    int sec;


    if (sceneFileListNum) {


        ccFileExistCheck(0);
        addFileCheck = 1;
        tsm2 = 0;
        i = 0;
        sec = 0;
        tsm = ccStartThread(ccFileListLoad, 16, 0x1000);
        tsm->param[0] = 1;
        tsm->param[1] = 0;
        tsm->param[2] = 0;











        while (tsm->param[0]) {
            ccBreathThread(1);
        }
        ccDeleteThread(tsm);
    }
}

void FileReadTh(ccTscb* tsm)
{
    ccRingBufferTh* rp;
    unsigned int rest;
    ccCdvd* ccCd;
    unsigned int blocksize;
    unsigned int sect;
    char* radrs;
    unsigned int rsize;
    tsm->mask |= 6;
    tsm->name = "File Read";




    while (1) {
        while (tsm->param[1] == 0) {
            tsm->Breath(1);
        }
        rest = tsm->param[1];
        rp = (ccRingBufferTh*)tsm->param[2];
        rp = (ccRingBufferTh*)tsm->param[2];






















        ccCd = (ccCdvd*)tsm->param[3];
        ccCd = (ccCdvd*)tsm->param[3];
        blocksize = rp->GetBlockSize();

        while (rest) {




            rsize = rp->CheckWriteBlock(&radrs);
            if (rsize) {

                if (blocksize != rsize) {

                    ccHalt();
                }


                rsize = rsize < rest ? rsize : rest;

                sect = (rsize + 0x7FF) >> 11;
                ccCd->ReadSt(sect, radrs);


                rp->SetWriteBlock(rsize);

                rest -= rsize;
            }
        }
        rp->EndWriteBlock();



        tsm->param[1] = 0;
    }
}

void UngzipTh(ccTscb* tsm)
{
    ccUngzip* ungzip;
    tsm->name = "File Ungzip";
    tsm->mask |= 6;
    while (1) {




        while (tsm->param[1] == 0) {
            tsm->Breath(1);
        }
        ungzip = (ccUngzip*)tsm->param[2];

        if (ungzip) {

            ungzip->Decode(0);
        }


        tsm->param[1] = 0;
    }
}

static void ccFileListLoad(void* data)
{
    ccTscb* tsm;
    FILELIST* list;
    char* openfile;
    char openDirectFile[64];
    FILEDATA* fdata;
    FILEDATA* fdcmp1;
    FILEDATA* fdcmp2;
    int fd, i, j;
    FILELIST tempList;
    int cmp, chgFlag, index, endFlag, category, existFlag, setup;
    signed short openNum;
    unsigned int ofsSect;
    ccStreamReader* rb0;
    ccStreamReader* rb1;
    char* buff0;
    char* buff1;
    ccUngzip* ungzip;
    ccTscb* tsm0;
    ccTscb* tsm1;
    int gzip;








    tsm = (ccTscb*)data;
    tsm->name = "FILE_LOAD";
    tsm->mask |= 0x16;







    for (i = 0; i < sceneFileListNum; i++) {
        list3[i] = (FILELIST*)ccMalloc(sizeof(FILELIST));
    }

    cmp = 0;

    for (i = 0; i < 20; i++) {
        list = sceneFileList;
        for (j = 0; j < sceneFileListNum; j++, list++) {
            if (i == list->category) {
                list3[cmp]->category = list->category;
                strcpy(list3[cmp]->name, list->name);
                list3[cmp]->deleteCnt = list->deleteCnt;
                list3[cmp]->addFlag = list->addFlag;
                cmp++;
            }
        }
    }


    for (i = 0; i < sceneFileListNum; i++) {
        sceneFileList[i] = *list3[i];
        ccFree(list3[i]);
    }

    cmp = 0;
    endFlag = 0;


    for (i = 0; i < 20; i++) {
        if (i == sceneFileList[cmp].category) {
            do {
                index = cmp;
                chgFlag = 0;

                while (category = sceneFileList[index].category == sceneFileList[index + 1].category) {
                    fdcmp1 = searchFname(&sceneFileList[index]);
                    fdcmp2 = searchFname(&sceneFileList[index + 1]);
                    if (fdcmp1->ofs > fdcmp2->ofs) {
                        tempList = sceneFileList[index];
                        sceneFileList[index] = sceneFileList[index + 1];
                        sceneFileList[index + 1] = tempList;
                        chgFlag = 1;
                    }
                    index++;
                }

            } while (chgFlag);

            while (i == sceneFileList[cmp].category) {
                cmp++;
                if (cmp >= sceneFileListNum) {
                    cmp = 0;
                    endFlag = 1;
                    break;
                }
            }
        }

        if (endFlag) {
            break;
        }
    }





    setup = 0;

    if (existNum) {
        cmp = 0;
        for (i = 0; i < existNum; i++) {
            while (1) {
                if (ccsLoad[cmp]) {
                    ccsPtr2[i] = (ulong*)ccsLoad[cmp];
                    cmp++;
                    break;
                }
                cmp++;
            }
        }
    }
    cmp = 0;
    openNum = 0;


    if (loadCheck()) {

        if (tsm->param[1] == 0) {
            if (!ccLoadDispCheck()) {
                ccLoadDispInit();
            }
        }
    }












    rb0 = new ccStreamReader;
    rb1 = new ccStreamReader;
    buff0 = (char*)ccMemalign(0x80, 0x20000);
    buff1 = (char*)ccMemalign(0x80, 0x20000);
    rb0->OpenBuffer(buff0, 0x8000, 4);
    rb1->OpenBuffer(buff1, 0x8000, 4);
    ungzip = new ccUngzip;
    ungzip->SetBuffer(rb1, rb0);








    tsm0 = ccStartThread(FileReadTh, 14, 0x800);
    tsm0->param[0] = 0;
    tsm0->param[1] = 0;
    tsm1 = ccStartThread(UngzipTh, 15, 0x10000);
    tsm1->param[0] = 0;
    tsm1->param[1] = 0;



    for (i = 0; i < sceneFileListNum; i++) {
        existFlag = 0;
        for (j = 0; j < sceneFileListNumOld; j++) {
            if (dbgList[j].category == sceneFileList[i].category && strcmp(dbgList[j].name, sceneFileList[i].name) == 0) {


                existFlag = 1;

                ccsLoad[i] = (ccStream*)ccsPtr2[cmp];
                cmp++;

                if (openNum) {
                    if (i == sceneFileListNum - 1 || sceneFileList[i].category == 19) {


                        sceClose(fd);
                        openNum--;
                    }
                    else if (sceneFileList[i].category != sceneFileList[i + 1].category) {

                        sceClose(fd);
                        openNum--;
                    }

                    else if (tsm->param[1]) {
                        sceClose(fd);
                        openNum--;
                    }
                }

                break;
            }
        }
        if (!existFlag) {


            if (sceneFileList[i].category == 19) {

                openfile = categoryPathTbl[sceneFileList[i].category];
                strcpy(openDirectFile, openfile);
                strcat(openDirectFile, sceneFileList[i].name);
                fd = sceOpen(openDirectFile, 1);

                if (fd < 0) {
                    return;
                }

                openNum++;

                fdata = searchFname(&sceneFileList[i]);
                if (fdata->size == -1) {
                    fdata->size = sceLseek(fd, 0, 2);
                }
            }
            else {















                fdata = searchFname(&sceneFileList[i]);

                ofsSect = ccCd->fpData.lsn + (cateCDOfsTbl[sceneFileList[i].category] >> 11) + (fdata->ofs + 0x7FF) / 0x800;
#ifdef PC_PORT
                {
                    // The asset overlay (pc_files.h): the entry from a folder, its size and flag
                    // as the file has them.
                    unsigned int lsn;
                    unsigned int size;
                    int flag;
                    if (PC_DataOverride(categoryPathTbl[sceneFileList[i].category], sceneFileList[i].name, &lsn, &size, &flag)) {
                        g_overlayFD = *fdata;
                        g_overlayFD.ofs = 0;
                        g_overlayFD.size = (int)size;
                        g_overlayFD.flag = flag;
                        fdata = &g_overlayFD;
                        ofsSect = lsn;
                    }
                }
#endif
                ccCd->StInit();
            }




            if (sceneFileList[i].category == 19) {
                sceLseek(fd, fdata->ofs, 0);
            }
            else {

                ccCd->StStart(ofsSect);
            }






















            gzip = fdata->flag ? 1 : 0;
#ifdef PC_PORT
            // Loading at the hardware's speed: the whole entry read (inflated) at once and decoded
            // from memory, in place of the File Read and Ungzip threads passing it on through the
            // ring buffers a block a game tick (a game tick per file at the least). The game's way
            // when memory is short, for the directly opened files (category 19), and with
            // IMOQ_DISC_SPEED=1.
            if (sceneFileList[i].category != 19 && PC_FastLoad()) {
                unsigned int need = gzip ? (unsigned int)fdata->flag : (unsigned int)fdata->size;
                // From the heap's top (flag 2: clear of the chunks the decode allocates from the
                // bottom, so its freeing leaves no hole under them), null when there's no room
                // (flag 1: ccMemalign would halt) and the threads load it as they always did.
                char* mem = (char*)ccMemalignTryTop(0x40, need + 0x40);
                if (mem && PC_ReadEntry(ofsSect, (unsigned int)fdata->size, gzip, mem, need)) {
                    ccStreamReader* rm = new ccStreamReader;
                    rm->OpenData(mem);
                    ccsLoad[i] = new ccStream(rm);
                    ccsLoad[i]->DecodeSetup();
                    delete rm;
                    ccsLoad[i]->reader = 0;
                    ccsLoad[i]->readBuff = 0;
                    ccFree(mem);
                    setup++;
                    sceneFileList[i].addFlag = tsm->param[1] ? 1 : 0;
                    sceCdStStop();
                    continue;
                }
                if (mem) {
                    ccFree(mem);
                }
            }
#endif
            if (gzip) {
                tsm0->SetParam(2, (spointer)rb1);
                tsm1->SetParam(2, (spointer)ungzip);
            }
            else {
                tsm0->SetParam(2, (spointer)rb0);
                tsm1->SetParam(2, 0);
            }





            tsm0->SetParam(3, (spointer)ccCd);



            tsm0->SetParam(1, fdata->size);
            tsm1->SetParam(1, fdata->size);
            ccBreathThread(1);




            ccsLoad[i] = new ccStream(rb0);
            ccsLoad[i]->DecodeSetup();
            rb0->CancelReadBlock();
            rb0->EndReadBlock();
            setup++;




            while (tsm0->param[1] || tsm1->param[1]) {

                ccBreathThread(1);
            }





            if (tsm->param[1]) {
                sceneFileList[i].addFlag = 1;
            }
            else {
                sceneFileList[i].addFlag = 0;
            }






















            sceCdStStop();
        }
    }





    ccDeleteThread(tsm1);
    ccDeleteThread(tsm0);
    ccFree(buff1);
    ccFree(buff0);
    delete ungzip;
    delete rb1;
    delete rb0;


    for (i = 0; i < sceneFileListNum; i++) {
        dbgList[i] = sceneFileList[i];
    }
    sceneFileListNumOld = sceneFileListNum;

    category = openNum;
    if (category) {

        tsm->param[2] = 1;
        while (1) {
            tsm->Breath(1);
        }
    }
    else {
        tsm->param[0] = 0;
        while (1) {
            tsm->Breath(1);
        }
    }
}

FILEDATA* searchFname(FILELIST* list)
{
    FILEDATA* fdata;
    char tmp[32];
    char tmp2[32];
    int i;

    fdata = categoryFDTbl[list->category];

    if (list->category != 19) {
        while (strcmp(fdata->fn, "NULL")) {
            if (strcmp(list->name, fdata->fn) == 0) {
                break;
            }
            fdata++;
        }
    }
    else {
        for (i = 0; list->name[i]; i++) {
            if (list->name[i] == '.') {
                break;
            }
            tmp[i] = list->name[i];
        }
        tmp[i] = 0;
        while (strcmp(fdata->fn, "NULL")) {
            for (i = 0; fdata->fn[i]; i++) {
                if (fdata->fn[i] == '.') {
                    break;
                }
                tmp2[i] = fdata->fn[i];
            }
            tmp2[i] = 0;
            strupr(tmp2);
            if (strcmp(tmp, tmp2) == 0) {
                break;
            }
            fdata++;
        }
    }


    if (strcmp(fdata->fn, "NULL") == 0) {
        while (1) {



            ccBreathThread(1);
            font->SetType(0);
            font->SetColor(7);
            font->SetLocate(8.0f, 12.0f);
            font->MakePacketStr((char*)"FILE NONE", 0);
        }
    }

    return fdata;
}

void ccLoadFLAdd(ccFileList* fl)
{

    ccAddFileList(fl);

    if (sceneFileListNum) {

        ccLoadFLStart();
    }
}

void ccLoadFLAddOne(ccFileList* fl)
{
    ccAddFileListOne(fl);

    if (sceneFileListNum) {

        ccLoadFLStart();
    }
}

static void ccLoadFLStart()
{
    ccTscb* tsm;
    int i;
    int sec;



    ccFileExistCheck(1);
    i = 0;
    sec = 0;
    tsm = ccStartThread(ccFileListLoad, 16, 0x1000);
    tsm->param[0] = 1;
    tsm->param[1] = 1;
    while (tsm->param[0]) {
        ccBreathThread(1);
    }
    ccDeleteThread(tsm);
}

static int loadCheck()
{
    int i;
    int j;
    int loadCheckFlag;

    for (i = 0; i < sceneFileListNum; i++) {
        loadCheckFlag = 0;
        for (j = 0; j < sceneFileListNumOld; j++) {
            if (dbgList[j].category == sceneFileList[i].category && strcmp(dbgList[j].name, sceneFileList[i].name) == 0) {


                loadCheckFlag = 1;
                break;
            }
        }
        if (!loadCheckFlag) {


            return 1;
        }
    }

    return 0;
}

#ifdef PC_PORT
// --extract-data DIR (pc_files.h): every DATA.BIN entry written out as the disc has it, by section.
extern "C" int PC_ExtractData(const char* dir)
{
    sceCdlFILE fp;
    int c;
    int n;
    FILEDATA* fd;

    n = 0;
    if (!sceCdSearchFile(&fp, "\\DATA\\DATA.BIN;1")) {
        return 0;
    }
    for (c = 0; c < 19; c++) {
        for (fd = categoryFDTbl[c]; fd->fn[0] && strcmp(fd->fn, "NULL"); fd++) { // (a table ends at an empty name)
            unsigned int lsn = fp.lsn + (unsigned int)(cateCDOfsTbl[c] >> 11) + (unsigned int)((fd->ofs + 0x7FF) / 0x800);
            n += PC_ExtractEntry(dir, categoryPathTbl[c], fd->fn, lsn, (unsigned int)fd->size);
        }
    }
    return n;
}

// --unpack DIR: every DATA.BIN entry as the decomp's asset tools unpack it (port/assets/archive.cpp).
extern "C" void PC_AssetsEntry(const char* category_path, const char* name, unsigned int lsn, unsigned int size);
extern "C" int PC_AssetsUnpackAll(const char* dir);
extern "C" int PC_AssetsUnpack(const char* dir)
{
    sceCdlFILE fp;
    int c;
    FILEDATA* fd;

    if (!sceCdSearchFile(&fp, "\\DATA\\DATA.BIN;1")) {
        return 0;
    }
    for (c = 0; c < 19; c++) {
        for (fd = categoryFDTbl[c]; fd->fn[0] && strcmp(fd->fn, "NULL"); fd++) {
            unsigned int lsn = fp.lsn + (unsigned int)(cateCDOfsTbl[c] >> 11) + (unsigned int)((fd->ofs + 0x7FF) / 0x800);
            PC_AssetsEntry(categoryPathTbl[c], fd->fn, lsn, (unsigned int)fd->size);
        }
    }
    return PC_AssetsUnpackAll(dir);
}

#endif
