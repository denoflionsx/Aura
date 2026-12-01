#ifndef ANIMATION_BINDINGS_H
#define ANIMATION_BINDINGS_H

#include <algorithm>
#include "imoq/vector.h"

class ccAnmCtrl;
class ccMaterial;

struct AnimationSlot {
    unsigned int lcnum;
    ccAnmCtrl* ctrl;
};

// Slots are assigned in order of first use, independently for each animation.
class AnimationSlots {
public:
    explicit AnimationSlots(unsigned int chunkCount)
        : byChunk(chunkCount, -1)
    {
    }

    unsigned int Get(unsigned int chunk)
    {
        int& index = byChunk.at(chunk);
        if (index < 0) {
            index = entries.size();
            entries.push_back({ chunk, nullptr });
        }
        return index;
    }

    int Find(unsigned int chunk) const
    {
        return byChunk.at(chunk);
    }

    imoq::Vector<AnimationSlot> entries;

private:
    imoq::Vector<int> byChunk;
};

class ccAnmModifyMat {
public:
    const char* name;
    imoq::Vector<ccMaterial*> substitutes;

    void Bind(ccMaterial* material)
    {
        if (std::find(substitutes.begin(), substitutes.end(), material) == substitutes.end()) {
            substitutes.push_back(material);
        }
    }
};

class ccAnmModifyMatAll {
public:
    imoq::Vector<ccAnmModifyMat> materials;

    static void AddName(ccAnmModifyMatAll*& table, const char* name)
    {
        if (!table) {
            table = new ccAnmModifyMatAll;
        }
        table->materials.push_back({ name, {} });
    }
};

#endif
