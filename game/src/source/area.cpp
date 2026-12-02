#include <iterator>
#include "source/eventarea.h"
#include "system/libcc3d.h"
#include "system/libccs2.h"

// The destructor visits every slot, regardless of modelNum and anmNum.
EVENTAREA::EVENTAREA()
{
    int i;

    for (i = 0; i < std::ssize(bg); i++) {
        bg[i] = 0;
    }
}

EVENTAREA::~EVENTAREA()
{
    int i;

    for (i = 0; i < std::ssize(modelArray); i++) {
        delete modelArray[i];
    }
    for (i = 0; i < std::ssize(anmArray); i++) {
        delete anmArray[i];
    }
    for (i = lightNum - 1; i > 0; i--) {
        cc3d->DelLightGrp(lightList[i]);
    }
    for (i = 0; i < std::ssize(bg); i++) {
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
