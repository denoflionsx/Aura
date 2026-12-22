#include <iterator>
#include <cstddef>
#include <cstring>
#include "system/cdvd.h"
#include "source/strtbl.h"

#include "source/strtbl_files.inc"

STREAMDATA* streamTbl[] = {
    str_title1E_31A650,  str_title1E_31A690,  str_str0001E_31A6D0, str_str0090E_31A720, str_str0110E_31A770, str_str0120E_31A7C0, str_str0130E_31A810,
    str_str0150E_31A860, str_str0240E_31A8B0, str_str0250E_31A900, str_str0300E_31A950, str_str0301E_31A9A0, str_str0305E_31A9F0, str_str0350E_31AA40,
    str_str0570E_31AA90, str_str0580E_31AAE0, str_str0610E_31AB50, str_str9101E_31ABA0, str_str9102E_31ABF0, str_strdummy_31CDA0, str_str9104E_31AC40,
    str_title2E_31AC90,  str_title2E_31ACD0,  str_str0695E_31AD10, str_str0710E_31AD60, str_str0770E_31ADB0, str_str0780E_31AE00, str_str0820E_31AE50,
    str_str0880E_31AEC0, str_str0885E_31AF10, str_str0932E_31AF60, str_str1040E_31AFB0, str_str1041E_31B000, str_str1050E_31B050, str_str1070E_31B0A0,
    str_str1090E_31B0F0, str_str9201E_31B140, str_str9202E_31B190, str_str9203E_31B1E0, str_str9204E_31B230, str_str9205E_31B280, str_str9206E_31B2D0,
    str_str9207E_31B320, str_str9301E_31B370, str_str9302E_31B3C0, str_str9303E_31B410, str_str9304E_31B460, str_strdummy_31CDA0, str_str9902E_31B4B0,
    str_str9903E_31B500, str_title3E_31B550,  str_title3E_31B590,  str_str1195E_31B5D0, str_str1200E_31B620, str_str1210E_31B670, str_str1250E_31B6C0,
    str_str1270E_31B710, str_str1280E_31B760, str_str1310E_31B7B0, str_str1420E_31B800, str_str1430E_31B850, str_str1460E_31B8A0, str_str1492E_31B8F0,
    str_str1500E_31B940, str_str1610E_31B990, str_str1620E_31B9E0, str_str9401E_31BA30, str_str9402E_31BA80, str_str9408E_31BAD0, str_str9502E_31BB20,
    str_str9503E_31BB70, str_str9504E_31BBC0, str_str9505E_31BC10, str_str9912E_31BC60, str_str9913E_31BCB0, str_title4E_31BD00,  str_title4E_31BD40,
    str_str1795E_31BD80, str_str1800E_31BDD0, str_str1930E_31BE20, str_str1931E_31BE70, str_str1940E_31BEC0, str_str1980E_31BF10, str_str2020E_31BF60,
    str_str2021E_31BFB0, str_str2030E_31C000, str_str2031E_31C070, str_str2060E_31C0F0, str_str2061E_31C160, str_str2062E_31C1D0, str_str2063E_31C240,
    str_str2064E_31C2B0, str_strdummy_31C340, str_str2070E_31C380, str_str2080E_31C3D0, str_str9601E_31C440, str_str9602E_31C490, str_str9603E_31C4E0,
    str_str9604E_31C530, str_str9701E_31C580, str_str9702E_31C5D0, str_str9703E_31C620, str_str9704E_31C670, str_str9705E_31C6C0, str_str9706E_31C710,
    str_str9801E_31C760, str_str9802E_31C7B0, str_str9824E_31C800, str_str9922E_31C850, str_str9923E_31C8A0, str_str9932E_31C8F0, str_str9934E_31C940,
    str_str6100E_319C00, str_str7000E_319C40, str_str8000E_31A2D0, str_str8100E_31A310, str_str8200E_31A350, str_str8300E_31A390, str_str8801E_31A3D0,
    str_str8802E_31A420, str_str8803E_31A470, str_str8804E_31A4C0, str_str8805E_31A510, str_str8806E_31A560, str_str8807E_31A5B0, str_str8808E_31A600,
    str_str3001E_31CAD0, str_str3010E_31C990, str_str3020E_31C9E0, str_str3030E_31CA30, str_str3040E_31CA80, str_str3110E_31CB20, str_str3111E_31CB70,
    str_str3200E_31CBC0, str_str3340E_31CC10, str_str3420E_31CC60, str_str3430E_31CCB0, str_str3440E_31CD00, str_str3450E_31CD50, str_strdummy_31CDA0,
};

// Japanese-voice tables for the Vol 1/2 streams (banks 6 and 7); 0 where the stream is the same in
// both languages.
STREAMDATA* streamTblJp[] = {
    jpV1_strTitle1_1Tbl,
    jpV1_strTitle1_2Tbl,
    jpV1_str0001Tbl,
    jpV1_str0090Tbl,
    jpV1_str0110Tbl,
    jpV1_str0120Tbl,
    jpV1_str0130Tbl,
    jpV1_str0150Tbl,
    jpV1_str0240Tbl,
    jpV1_str0250Tbl,
    jpV1_str0300Tbl,
    jpV1_str0301Tbl,
    jpV1_str0305Tbl,
    jpV1_str0350Tbl,
    jpV1_str0570Tbl,
    jpV1_str0580Tbl,
    jpV1_str0610Tbl,
    jpV1_str9101Tbl,
    jpV1_str9102Tbl,
    0,
    jpV1_str9104Tbl,
    jpV2_strTitle2_1Tbl,
    jpV2_strTitle2_2Tbl,
    jpV2_str0695Tbl,
    jpV2_str0710Tbl,
    jpV2_str0770Tbl,
    jpV2_str0780Tbl,
    jpV2_str0820Tbl,
    jpV2_str0880Tbl,
    jpV2_str0885Tbl,
    jpV2_str0932Tbl,
    jpV2_str1040Tbl,
    jpV2_str1041Tbl,
    jpV2_str1050Tbl,
    jpV2_str1070Tbl,
    jpV2_str1090Tbl,
    jpV2_str9201Tbl,
    jpV2_str9202Tbl,
    jpV2_str9203Tbl,
    jpV2_str9204Tbl,
    jpV2_str9205Tbl,
    jpV2_str9206Tbl,
    jpV2_str9207Tbl,
    jpV2_str9301Tbl,
    jpV2_str9302Tbl,
    jpV2_str9303Tbl,
    jpV2_str9304Tbl,
    0,
    jpV2_str9902Tbl,
    jpV2_str9903Tbl,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
};
static_assert(std::size(streamTblJp) == std::size(streamTbl));

// REGION.TBL stores each retail STREAMDATA row without its 32-bit name pointer.
extern "C" bool PC_SetStreamTables(const unsigned char* rows, size_t bytes)
{
    const unsigned char end[16] {};
    static_assert(sizeof(STREAMDATA) == offsetof(STREAMDATA, ofs) + sizeof end);
    auto read = [&](STREAMDATA* table) {
        for (auto* row = table;; ++row) {
            if (bytes < sizeof end || (row->name == nullptr) != (std::memcmp(rows, end, sizeof end) == 0)) {
                return false;
            }
            std::memcpy(reinterpret_cast<unsigned char*>(row) + offsetof(STREAMDATA, ofs), rows, sizeof end);
            rows += sizeof end;
            bytes -= sizeof end;
            if (!row->name) {
                return true;
            }
        }
    };
    for (int code = 0; code < std::ssize(streamTbl); ++code) {
        STREAMDATA* table = streamTbl[code];
        if (!read(table) || table->type < 0 || table->type > 6) {
            return false;
        }
        if (table == str_str7000E_319C40 && (!read(str7000TblPre) || !read(str7000TblTown) || !read(str7000TblTownC) || !read(str7000TblAfter))) {
            return false;
        }
        streamTblJp[code] = nullptr;
    }
    return !bytes;
}

int ccGetStreamCount()
{
    return static_cast<int>(std::size(streamTbl));
}

STREAMDATA* ccGetStreamData(int code, int voice)
{
    if (code < 0 || code >= ccGetStreamCount()) {
        return 0;
    }
    if (voice == 0 && streamTblJp[code] && ccCd->fpStreamP[streamTblJp[code]->type].size) { // (a bank that's there: cdvd.cpp)
        return streamTblJp[code];
    }
    return streamTbl[code];
}

STREAMDATA* ccGetGateHackTown(int town, bool crisis)
{
    static_assert(std::size(str7000TblTown) == std::size(str7000TblTownC));
    const int count = (std::ssize(str7000TblTown) - 1) / 2;
    const auto index = town >= 0 && town < count ? town : 0;
    return (crisis ? str7000TblTownC : str7000TblTown) + index * 2;
}

STREAMDATA* ccGetGateHackDestination(int area)
{
    for (const auto& out : str7000Out) {
        if (out.areaNum == area && out.tblNum >= 0 && out.tblNum < (std::ssize(str7000TblAfter) - 1) / 2) {
            return &str7000TblAfter[out.tblNum * 2];
        }
    }
    return str7000TblAfter;
}

#include "pc_text.h"
#include "source/strtbl_registry.inc" // (the asset overlay's text patching)

// port/ps2/exec_assets.cpp (STREAM/STRJP.TBL, written with the Japanese Vol. 1/2 banks the first
// launch builds: port/assets/jp_banks.cpp): row `row` of stream `code`'s Japanese table points
// into the bank as built here (the decomp's own build lays them out differently).
extern "C" int PC_SetJpStreamRow(int code, int row, unsigned int ofs, unsigned int size, unsigned int gzip)
{
    if (code < 0 || code >= (int)std::size(streamTblJp) || !streamTblJp[code] || streamTblJp[code] == streamTbl[code]) {
        return 0;
    }
    STREAMDATA* t = streamTblJp[code];
    for (int i = 0; i < row; i++) {
        if (i > 0 && !t[i].name && !t[i].size) {
            return 0; // (past its end)
        }
    }
    t[row].ofs = (int)ofs;
    t[row].size = (int)size;
    t[row].gzip = gzip;
    return 1;
}
