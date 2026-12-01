#ifndef SEARCH_RESULT_H
#define SEARCH_RESULT_H

#include "imoq/vector.h"

class ccChunkBasis;

template <class Pointer> struct ccSearchMatch {
    Pointer adrs;
    unsigned short ccstag;
};

template <class Pointer> class ccSearchResult {
public:
    imoq::Vector<ccSearchMatch<Pointer>> entries;

    void SetTbl(Pointer data, unsigned short ccstag = 0)
    {
        for (const auto& entry : entries) {
            if (entry.adrs == data) {
                return;
            }
        }
        entries.push_back({ data, ccstag });
    }
};

using ccChunkSearchResult = ccSearchResult<ccChunkBasis*>;
using ccSubstSearchResult = ccSearchResult<void*>;
using ccSubstSearchTbl = ccSearchMatch<void*>;

#endif
