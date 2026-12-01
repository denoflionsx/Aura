#include <iterator>
#include "source/equiptbl.h"
#include "source/common.h"

#include "source/equiptbl_text.inc"

std::span<ccEquipmentParam> ccGetEquipTable(int category)
{
    static constexpr std::span<ccEquipmentParam> tables[] = {
        equipmentWeapon1Tbl, equipmentWeapon2Tbl, equipmentWeapon3Tbl, equipmentWeapon4Tbl, equipmentWeapon5Tbl,
        equipmentWeapon6Tbl, equipmentHeadTbl,    equipmentBodyTbl,    equipmentArmTbl,     equipmentLegTbl,
    };
    if (category < 0 || category >= std::ssize(tables)) {
        return {};
    }
    return tables[category];
}

int ccGetEquipCount(int category)
{
    return static_cast<int>(ccGetEquipTable(category).size());
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/equiptbl_registry.inc" // (the asset overlay's text patching)
#endif
