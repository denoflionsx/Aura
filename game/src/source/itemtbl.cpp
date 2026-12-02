#include <iterator>
#include "source/itemtbl.h"
#include "source/common.h"

#include "source/itemtbl_text.inc"

std::span<ccItemParam> ccGetItemTable(int category)
{
    static constexpr std::span<ccItemParam> tables[] = {
        itemTblR, itemTblD, itemTblU, itemTblX, itemTblT, itemTblE,
    };
    if (category < 10 || category - 10 >= std::ssize(tables)) {
        return {};
    }
    return tables[category - 10];
}

int ccGetItemCount(int category)
{
    return static_cast<int>(ccGetItemTable(category).size());
}

struct KeyItemTab {
    int firstId;
    int page;
};

// Desktop unlocks occupy the hidden range. New items default to the special-items tab.
static constexpr KeyItemTab keyItemTabs[] = {
    { 0, 2 }, { 26, 1 }, { 42, 0 }, { 74, -1 }, { 273, 3 }, { 281, 0 },
};

int ccGetKeyItemPage(int id)
{
    int page = -1;
    for (const auto& tab : keyItemTabs) {
        if (id < tab.firstId) {
            break;
        }
        page = tab.page;
    }
    return page;
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/itemtbl_registry.inc" // (the asset overlay's text patching)
#endif
