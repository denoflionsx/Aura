#include "source/roottown.h"

#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"
#include <iterator>

// Each town owns the map layer it installs in WORLD_MAN, and its masks use that layer.
// The animated lights belong to lgtAnm. The draw environment also keeps them
// in its light group while the town is loaded.

ROOTTOWN::~ROOTTOWN()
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

    delete lgtAnm;

    delete bg;
    for (i = 0; i < std::ssize(cbg); i++) {
        delete cbg[i];
    }

    delete worldman->mapLayer;
#ifdef PC_PORT
    worldman->mapLayer = 0;
#endif
    delete map[0];
    delete map[1];
    delete map[2];
    delete map[3];
}

void ROOTTOWN::SetCenter(float x, float y)
{
    cx = x;
    cy = y;
}
void ROOTTOWN::AddCenter(float x, float y)
{
    cx += x;
    cy += y;
}
float ROOTTOWN::GetHeight(float, float)
{
    return 0.0f;
}
