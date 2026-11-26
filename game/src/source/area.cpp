#include "source/eventarea.h"
#include "system/libcc3d.h"
#include "system/libccs2.h"

// The destructor visits every slot, regardless of modelNum and anmNum.
template <class T, int count> static inline int Pointer_Array_Count(T* (&)[count])
{
    return count;
}

EVENTAREA::EVENTAREA()
{
    int i;

    for (i = 0; i < Pointer_Array_Count(bg); i++) {
        bg[i] = 0;
    }
}

EVENTAREA::~EVENTAREA()
{
    int i;

    for (i = 0; i < Pointer_Array_Count(modelArray); i++) {
        delete modelArray[i];
    }
    for (i = 0; i < Pointer_Array_Count(anmArray); i++) {
        delete anmArray[i];
    }
    for (i = lightNum - 1; i > 0; i--) {
        cc3d->DelLightGrp(lightList[i]);
    }
    for (i = 0; i < Pointer_Array_Count(bg); i++) {
        delete bg[i];
    }

    delete lgtAnm;
}

// WORLD_MAN forwards center changes to the active event area.
void EVENTAREA::SetCenter(float x, float y)
{
    cx = x;
    cy = y;
}

void EVENTAREA::AddCenter(float x, float y)
{
    cx += x;
    cy += y;
}
