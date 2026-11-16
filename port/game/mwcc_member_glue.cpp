// Calls the decomp makes through Metrowerks-mangled member names.
//
// To reproduce retail code, a few IMOQ_Decomp units call a member function through an
// extern "C" declaration of its MWCC-mangled symbol, passing `this` as the first argument
// (for example `HitDisable__5ccAnmFv(anm)` for `anm->HitDisable()`). Clang mangles members
// differently, so those symbols don't exist on PC; each function here supplies one and
// forwards to the member. Upstream keeps replacing these with direct calls: drop an entry
// once no unit references its name. Compiled with the game's flags (see CMakeLists.txt).

// Visibility guard that declares ccChar::ClearCondition(ccSpcParam*) (source/common.h).
#define CCCHAR_CHECK_LEVEL_UP

#include "portability.h" // decomp headers use its macros in inline code
// libcc3d.cpp's order: its headers expect syshelper/anmctrl first.
#include "system/syshelper.h"
#include "system/anmctrl.h"
#include "system/libcc3d.h"
#include "system/libccs2.h"
#include "source/common.h"

extern "C" {

// spc.cpp
void ClearCondition__6ccCharFP10ccSpcParam(ccChar* ch, ccSpcParam* sp)
{
    ch->ClearCondition(sp);
}

// dungeon.cpp
void ChangeClut__5ccEffFP11ccClutChunkP11ccClutChunk(ccEff* eff, ccClutChunk* clut, ccClutChunk* check)
{
    eff->ChangeClut(clut, check);
}

void HitDisable__5ccAnmFv(ccAnm* anm)
{
    anm->HitDisable();
}

// town03.cpp
void ChangeTex__7ccModelFP10ccTexChunkP10ccTexChunk(ccModel* model, ccTexChunk* tex, ccTexChunk* check)
{
    model->ChangeTex(tex, check);
}

} // extern "C"
