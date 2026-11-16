// Symbols the Itanium C++ ABI needs that Metrowerks' ABI never referenced.
//
// Metrowerks compiles `delete p` as a call to the class's deleting destructor, emitted
// in the class's own unit, and drops unreferenced vtables at link time. Clang calls
// operator delete in the caller's unit and emits a vtable wherever its key function is
// defined, so a few references appear on PC that retail never had.

#include "portability.h" // decomp headers use its macros in inline code
#include "source/effect2.h"
#include "system/sysmem.h"

// ccBltGrp::operator delete (system/sysblt.h) calls _ccFree, which sysmem.cpp defines
// `static` in system.cpp's unit. On PC `delete bltGrp` in font.cpp expands that inline
// operator there, so it needs an external definition; ccFree is exactly _ccFree.
void _ccFree(void* adrs)
{
    ccFree(adrs);
}

// ccDrawElement (source/effect2.h) declares Draw without a body: retail never creates
// a plain ccDrawElement, and its 21 subclasses supply their own. Clang still emits the
// base vtable in effect2.cpp's unit. Reaching this means a call retail could not make.
void ccDrawElement::Draw()
{
    __builtin_trap();
}
