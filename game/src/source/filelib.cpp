#include "pc_artwork.h"
#include <algorithm>
#include <iterator>
#include <stdio.h>
#include <stdlib.h>
#include "libcdvd.h"
#include <vector>
#include "string.h"
#include "source/datatbl.h"
#include "source/filelib.h"
#include "pc_files.h"
#include "pc_room.h"
extern "C" void ps2_log(const char* fmt, ...);
#include "source/loaddisp.h"
#include "source/sndlib.h"
#include "system/cdvd.h"
#include "system/libccs.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/thread.h"
#include "system/ungzip.h"
#include "imoq/text.h"

namespace {

constexpr int kDirectCategory = 19;

struct FileListEntry {
    int category = -1;
    char name[sizeof(ccStream::ccsName) + sizeof(".CCS") - 1] {};
    unsigned int references = 1;
    bool added = false;
    ccStream* stream = nullptr;

    bool Matches(const FileListEntry& other) const
    {
        return category == other.category && strcmp(name, other.name) == 0;
    }
};

FILEDATA* const kCategoryFdTbl[] = {
    cmnCCSTbl, gcmnCCSTbl, demoCCSTbl,    desktopCCSTbl, toppageCCSTbl, menuCCSTbl, effectCCSTbl, equipCCSTbl,   skillCCSTbl, spcCCSTbl,
    pcCCSTbl,  npcCCSTbl,  gimmickCCSTbl, enemyCCSTbl,   bossCCSTbl,    townCCSTbl, fieldCCSTbl,  dungeonCCSTbl, eventCCSTbl, nullptr,
};

const ulong kCateCdOfsTbl[] = {
#include "source/datatbl_offsets.inc"
};

static const char* categoryPathTbl[20] = {
    "cdrom0:\\DATA\\cmn.bin",  "cdrom0:\\DATA\\gcmn.bin",   "cdrom0:\\DATA\\demo.bin",    "cdrom0:\\DATA\\desktop.bin", "cdrom0:\\DATA\\toppage.bin",
    "cdrom0:\\DATA\\menu.bin", "cdrom0:\\DATA\\effect.bin", "cdrom0:\\DATA\\equip.bin",   "cdrom0:\\DATA\\skill.bin",   "cdrom0:\\DATA\\spc.bin",
    "cdrom0:\\DATA\\pc.bin",   "cdrom0:\\DATA\\npc.bin",    "cdrom0:\\DATA\\gimmick.bin", "cdrom0:\\DATA\\enemy.bin",   "cdrom0:\\DATA\\boss.bin",
    "cdrom0:\\DATA\\town.bin", "cdrom0:\\DATA\\field.bin",  "cdrom0:\\DATA\\dungeon.bin", "cdrom0:\\DATA\\event.bin",   "cdrom0:\\DATA\\",
};
static_assert(std::size(kCategoryFdTbl) == std::size(kCateCdOfsTbl));
static_assert(kDirectCategory + 1 == std::size(kCategoryFdTbl));

std::vector<FileListEntry> g_sceneList;
std::vector<FileListEntry> g_loadedList;
bool g_existCheckFlag = false;
// While files are added to a running scene, those let go of wait here (ccFileListDeleteOne): the load
// works on g_sceneList by place, and an entry's new user counts in g_loadedList only once it is done.
int g_adding = 0;
std::vector<FileListEntry> g_letGo;

[[noreturn]] void FileError(const char* reason, const char* name)
{
    fprintf(stderr, "CCS: %s: %s\n", reason, name);
    abort();
}

void NormalizeCcsName(FileListEntry& entry, const char* name)
{
    const bool needsExtension = !strchr(name, '.');
    if (strlen(name) + (needsExtension ? 4 : 0) >= sizeof(entry.name)) {
        FileError("name too long", name);
    }
    strcpy(entry.name, name);
    if (needsExtension) {
        imoq::AppendText(entry.name, ".CCS");
    }
    strupr(entry.name);
}

void AddSingleFileEntry(int category, const char* name)
{
    if (category < 0 || !name) {
        return;
    }
    if (category > kDirectCategory) {
        FileError("unknown file category", name);
    }
    FileListEntry entry;
    entry.category = category;
    NormalizeCcsName(entry, name);
    for (auto& requested : g_sceneList) {
        // The scene namespace is shared across categories.
        if (strcmp(requested.name, entry.name) == 0) {
            if (category != 0) {
                ++requested.references;
            }
            return;
        }
    }
    g_sceneList.push_back(entry);
}

auto FindLoaded(const FileListEntry& entry)
{
    return std::find_if(g_loadedList.begin(), g_loadedList.end(), [&](const auto& loaded) {
        return loaded.stream && loaded.Matches(entry);
    });
}

struct DiscFile {
    unsigned int sector;
    unsigned int size;
    bool compressed;
    unsigned int unpacked = 0;
};

DiscFile ResolveFile(const FileListEntry& entry)
{
    if (entry.category == kDirectCategory) {
        char path[sizeof("\\DATA\\") + sizeof(entry.name) + sizeof(";1")];
        imoq::FormatText(path, "\\DATA\\%s;1", entry.name);
        sceCdlFILE file;
        if (sceCdSearchFile(&file, path) && file.size) {
            return { file.lsn, file.size, false };
        }
    }
    else {
        {
            // The asset overlay (pc_files.h): the entry from a folder, its size and flag as the
            // file has them.
            unsigned int lsn;
            unsigned int size;
            int flag;
            if (PC_DataOverride(categoryPathTbl[entry.category], entry.name, &lsn, &size, &flag)) {
                return { lsn, size, flag != 0, static_cast<unsigned int>(flag) };
            }
        }
        for (auto* file = kCategoryFdTbl[entry.category]; file->fn[0] && strcmp(file->fn, "NULL") != 0; ++file) {
            if (strcmp(file->fn, entry.name) == 0 && file->size > 0) {
                unsigned int sector = ccCd->fpData.lsn + (kCateCdOfsTbl[entry.category] >> 11) + ((file->ofs + 0x7ff) >> 11);
                return { sector, static_cast<unsigned int>(file->size), file->flag != 0, static_cast<unsigned int>(file->flag) };
            }
        }
    }
    FileError("missing or empty file", entry.name);
}

struct PendingRead {
    usize request;
    DiscFile file;
};

} // namespace

static void ccFileListLoad(void* data);
static void ccLoadFLStart();

void ccInitFileList()
{
    g_sceneList.clear();
    g_existCheckFlag = 0;
    g_adding = 0; // (a load whose thread the scene change ended)
    g_letGo.clear();
}

// port/game/net_presence.cpp: one more user of a loaded file, which then stays until the scene
// changes whoever else lets go of it (ccFileListDeleteOne).
void PC_FileHold(ccStream* stream)
{
    for (auto* list : { &g_loadedList, &g_sceneList }) {
        for (auto& entry : *list) {
            if (stream && entry.stream == stream) {
                ++entry.references;
            }
        }
    }
}

static int LetGoOfFile(const FileListEntry& key);

int ccFileListDeleteOne(ccFileList* fl)
{
    if (!fl || fl->category == -1 || !fl->name) {
        return 0;
    }

    FileListEntry key;
    key.category = fl->category;
    NormalizeCcsName(key, fl->name);
    if (g_adding > 0) {
        g_letGo.push_back(key);
        return 0;
    }
    return LetGoOfFile(key);
}

static int LetGoOfFile(const FileListEntry& key)
{
    auto loaded = FindLoaded(key);
    if (loaded == g_loadedList.end()) {
        return 0;
    }
    auto requested = std::find_if(g_sceneList.begin(), g_sceneList.end(), [&](const auto& entry) {
        return entry.Matches(key);
    });
    if (--loaded->references) {
        if (requested != g_sceneList.end()) {
            requested->references = loaded->references;
        }
        return 0;
    }
    delete loaded->stream;
    g_loadedList.erase(loaded);
    if (requested != g_sceneList.end()) {
        g_sceneList.erase(requested);
    }
    return 1;
}

void ccAddFileList(ccFileList* fl)
{
    if (!fl) {
        return;
    }
    while (fl->category >= 0 && fl->name != nullptr) {
        AddSingleFileEntry(fl->category, fl->name);
        ++fl;
    }
}

void ccAddFileListOne(ccFileList* fl)
{
    if (!fl) {
        return;
    }
    AddSingleFileEntry(fl->category, fl->name);
}

void ccAddFileListName(int c, const char* n)
{
    AddSingleFileEntry(c, n);
}

void ccFileExistCheck(int loadtype)
{
    if (g_existCheckFlag && !loadtype) {
        return;
    }

    for (auto& loaded : g_loadedList) {
        if (!loaded.stream || loaded.category == 0) {
            continue;
        }
        const bool requested = std::any_of(g_sceneList.begin(), g_sceneList.end(), [&](const auto& entry) { return loaded.Matches(entry); });
        if (requested && (loadtype || !loaded.added)) {
            continue;
        }

        FileListEntry actual;
        NormalizeCcsName(actual, loaded.stream->ccsName);
        if (strcmp(loaded.name, actual.name) == 0) {
            if (PC_RoomTiming()) {
                PC_RoomTime(loaded.added ? "freed an added file (category)" : "freed a file (category)", loaded.category);
                ps2_log("[room]   %s", loaded.name);
            }
            delete loaded.stream;
            loaded.stream = nullptr;
        }
    }

    g_existCheckFlag = 1;
}

void ccLoadResourceFL()
{
    if (g_sceneList.empty()) {
        return;
    }

    if (ccSnd) {
        ccEvVoiceStop();
    }

    ccFileExistCheck(0);
    ccTscb* tsm = ccStartThread(ccFileListLoad, 16, 0x1000);
    tsm->param[0] = 1;
    tsm->param[1] = 0;
    tsm->param[2] = 0;

    while (tsm->param[0]) {
        ccBreathThread(1);
    }
    ccDeleteThread(tsm);
}

void FileReadTh(ccTscb* tsm)
{
    tsm->mask |= 6;
    tsm->name = "File Read";

    for (;;) {
        while (tsm->param[1] == 0) {
            tsm->Breath(1);
        }
        auto* buffer = tsm->GetPointer<ccRingBufferTh>(2);
        ccCd->Read_Blocks(*buffer, static_cast<usize>(tsm->param[1]));
        tsm->param[1] = 0;
    }
}

void UngzipTh(ccTscb* tsm)
{
    tsm->name = "File Ungzip";
    tsm->mask |= 6;

    for (;;) {
        while (tsm->param[1] == 0) {
            tsm->Breath(1);
        }
        ccUngzip* ungzip = tsm->GetPointer<ccUngzip>(2);
        if (ungzip) {
            ungzip->Decode();
        }
        tsm->param[1] = 0;
    }
}

// Destroy locals before parking the thread. Deleting a fiber skips its destructors.
static void LoadSceneFiles(ccTscb* tsm)
{
    std::vector<PendingRead> pending;
    for (usize index = 0; index < g_sceneList.size(); ++index) {
        auto& req = g_sceneList[index];
        if (auto loaded = FindLoaded(req); loaded != g_loadedList.end()) {
            req.stream = loaded->stream;
            req.added = loaded->added;
        }
        else {
            pending.push_back({ index, ResolveFile(req) });
        }
    }
    // Preserve category dependencies and the requested order of standalone CCS files.
    std::sort(pending.begin(), pending.end(), [](const auto& a, const auto& b) {
        const int category = g_sceneList[a.request].category;
        if (category != g_sceneList[b.request].category) {
            return category < g_sceneList[b.request].category;
        }
        if (category != kDirectCategory && a.file.sector != b.file.sector) {
            return a.file.sector < b.file.sector;
        }
        return a.request < b.request;
    });

    if (!pending.empty()) {
        if (tsm->param[1] == 0 && !ccLoadDispCheck()) {
            ccLoadDispInit();
        }
        if (ccSnd) {
            ccSnd->wordsOffFlag = 1;
        }
    }

    ccStreamReader* rb0 = new ccStreamReader;
    ccStreamReader* rb1 = new ccStreamReader;
    char* buff0 = static_cast<char*>(ccMemalign(0x80, 0x20000));
    char* buff1 = static_cast<char*>(ccMemalign(0x80, 0x20000));
    rb0->OpenBuffer(buff0, 0x8000, 4);
    rb1->OpenBuffer(buff1, 0x8000, 4);
    ccUngzip ungzip(*rb1, *rb0);
    ccTscb* tsm0 = ccStartThread(FileReadTh, 14, 0x800);
    ccTscb* tsm1 = ccStartThread(UngzipTh, 15, 0x10000);

    for (const auto& read : pending) {
        auto& req = g_sceneList[read.request];
        // Fall back to streaming when the entry does not fit in memory.
        unsigned artwork_size;
        const auto* artwork = PC_ArtFile(req.name, &artwork_size);
        if (artwork || (req.category != kDirectCategory && PC_FastLoad())) {
            unsigned int need = read.file.compressed ? read.file.unpacked : read.file.size;
            char* mem = artwork ? nullptr : static_cast<char*>(ccMemalignTryTop(0x40, need));
            if (artwork || (mem && PC_ReadEntry(read.file.sector, read.file.size, read.file.compressed, mem, need))) {
                ccStreamReader* rm = new ccStreamReader;
                rm->OpenDataSize(artwork ? const_cast<unsigned char*>(artwork) : static_cast<void*>(mem), artwork ? artwork_size : need);
                req.stream = new ccStream(rm);
                req.stream->DecodeSetup();
                delete rm;
                req.stream->reader = 0;
                req.stream->readBuff = 0;
                if (mem) {
                    ccFree(mem);
                }
                req.added = tsm->param[1] != 0;
                continue;
            }
            if (mem) {
                ccFree(mem);
            }
        }
        ccCd->StInit();
        ccCd->StStart(read.file.sector);

        if (read.file.compressed) {
            tsm0->SetParam(2, rb1);
            tsm1->SetParam(2, &ungzip);
        }
        else {
            tsm0->SetParam(2, rb0);
            tsm1->SetParam(2, 0);
        }

        tsm0->SetParam(1, read.file.size);
        tsm1->SetParam(1, read.file.size);
        ccBreathThread(1);

        req.stream = new ccStream(rb0);
        req.stream->DecodeSetup();
        rb0->CancelReadBlock();
        rb0->EndReadBlock();

        while (tsm0->param[1] || tsm1->param[1]) {
            ccBreathThread(1);
        }

        req.added = tsm->param[1] != 0;
        sceCdStStop();
    }

    ccDeleteThread(tsm1);
    ccDeleteThread(tsm0);
    ccFree(buff1);
    ccFree(buff0);
    delete rb1;
    delete rb0;

    // Drop the previous scene's allocation when loading a smaller scene.
    g_loadedList = std::vector(g_sceneList);
    if (ccSnd) {
        ccSnd->wordsOffFlag = 0;
    }
    if (PC_RoomTiming()) {
        long long bytes = 0;
        for (const auto& read : pending) {
            bytes += read.file.size;
        }
        PC_RoomTime("files read (files, bytes)", static_cast<long long>(pending.size()), bytes);
    }
}

static void ccFileListLoad(void* data)
{
    ccTscb* tsm = static_cast<ccTscb*>(data);
    tsm->name = "FILE_LOAD";
    tsm->mask |= 0x16;

    LoadSceneFiles(tsm);
    tsm->param[0] = 0;

    for (;;) {
        tsm->Breath(1);
    }
}

void ccLoadFLAdd(ccFileList* fl)
{
    ccAddFileList(fl);
    if (!g_sceneList.empty()) {
        ccLoadFLStart();
    }
}

void ccLoadFLAddOne(ccFileList* fl)
{
    ccAddFileListOne(fl);
    if (!g_sceneList.empty()) {
        ccLoadFLStart();
    }
}

// Whether a file is being added to the scene (it takes frames; a scene change forgets it).
int PC_FileAdding()
{
    return g_adding;
}

static void ccLoadFLStart()
{
    if (ccSnd) {
        ccEvVoiceStop();
    }

    g_adding++;
    ccFileExistCheck(1);
    ccTscb* tsm = ccStartThread(ccFileListLoad, 16, 0x1000);
    tsm->param[0] = 1;
    tsm->param[1] = 1;
    while (tsm->param[0]) {
        ccBreathThread(1);
    }
    ccDeleteThread(tsm);
    if (g_adding > 0 && --g_adding == 0) {
        const auto letGo = std::move(g_letGo);
        g_letGo.clear();
        for (const auto& key : letGo) {
            LetGoOfFile(key);
        }
    }
}

extern "C" void ps2_log(const char* fmt, ...);
// port/game/heap_debug.cpp (a CCS asked for but not loaded): the scene's file list
void PC_SceneFileListLog()
{
    ps2_log("[ccs] the scene's file list (%d):", (int)g_sceneList.size());
    for (int i = 0; i < std::ssize(g_sceneList); i++) {
        const FileListEntry& e = g_sceneList[i];
        ps2_log("[ccs]   %d %s (cat %d, added %d, loaded %d)", i, e.name, e.category, e.added ? 1 : 0, e.stream ? 1 : 0);
    }
}

// --extract-data and --unpack share the regional DATA.BIN catalog (port/assets/archive.cpp).
extern "C" void PC_AssetsEntry(const char* category_path, const char* name, unsigned int lsn, unsigned int size);
extern "C" int PC_AssetsUnpackAll(const char* dir, bool extract);
extern "C" int PC_AssetsUnpack(const char* dir, bool extract)
{
    sceCdlFILE fp;
    int c;
    FILEDATA* fd;

    if (!sceCdSearchFile(&fp, "\\DATA\\DATA.BIN;1")) {
        return 0;
    }
    for (c = 0; c < 19; c++) {
        for (fd = kCategoryFdTbl[c]; fd->fn[0] && strcmp(fd->fn, "NULL"); fd++) {
            unsigned int lsn = fp.lsn + (unsigned int)(kCateCdOfsTbl[c] >> 11) + (unsigned int)((fd->ofs + 0x7FF) / 0x800);
            PC_AssetsEntry(categoryPathTbl[c], fd->fn, lsn, (unsigned int)fd->size);
        }
    }
    return PC_AssetsUnpackAll(dir, extract);
}


#include "pc_text.h"
#include "source/filelib_registry.inc"
