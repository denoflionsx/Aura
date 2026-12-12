#include "source/roottown.h"

#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs2.h"
#include "system/sprite.h"
#include "system/syslayer.h"

ccLayer* ROOTTOWN::Create_Map_Layer(short priority)
{
    auto* layer = new ccLayer(priority, nullptr);
    layer->SetFrame(340.0f, 36.0f, 160.0f, 160.0f);
    return layer;
}

void ROOTTOWN::Init_Lighting(const char* animation, std::span<const LIGHT_INFO> lights)
{
    lgtAnm = new ccAnm;
    lgtAnm->SetLightEnv(LIGHT_ENV_GLOBAL);
    lgtAnm->SetAnm(static_cast<ccAnmChunk*>(ccs->GetChunkAdrsF(animation, 0)), 0);
    lgtAnm->AnimateForward();

    sceVu0FVECTOR ambient;
    lgtAnm->GetAmbient(ambient);
    cc3d->SetAmbient(ambient);
    for (const auto& light : lights) {
        if (light.type == 0) {
            worldman->SetLightDirection(static_cast<ccDistantLight*>(GetSubst(lgtAnm, light.lightName)));
        }
    }
}

ROOTTOWN::~ROOTTOWN()
{
    for (auto* model : modelArray) {
        delete model;
    }
    for (auto* animation : anmArray) {
        delete animation;
    }
    delete lgtAnm;
    delete bg;
    for (auto* clump : cbg) {
        delete clump;
    }
    delete worldman->mapLayer;
    worldman->mapLayer = nullptr;
    for (auto* mask : map) {
        delete mask;
    }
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
