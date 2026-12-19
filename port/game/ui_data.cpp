// UI mods' lookups of the game's own tables (ui_state.h: imoq_ui_skill_info_get,
// imoq_ui_item_info_get, imoq_ui_enemy_info_get), for game.skill_info, game.item_info and the gate's
// enemies: what the skill and item menus show of each. The tables don't change, so the host's thread
// reads them directly.
#include "pc_language.h"
#include "portability.h"
#include "source/common.h"
#include "source/enetable.h"
#include "source/skill.h"
#include "source/skilltbl.h"
#include "string.h"
#include "../ps2/ui_state.h"

namespace {

// The game's text, as UI mods get it: printable ASCII ('?' for other bytes), colour codes (#Y, #W,
// ...) taken out, line n of a '\0'-separated block.
void copy_text(char* dst, int size, const char* src, int line)
{
    int o = 0;
    if (src) {
        for (int l = 0; l < line && *src; l++) { // (to line n: past n terminators, in a block that ends "\0\0")
            src += strlen(src) + 1;
        }
        for (int i = 0; src[i] && o < size - 1; i++) {
            unsigned char c = (unsigned char)src[i];
            if (c == '#' && src[i + 1]) { // (a colour code: two characters)
                i++;
                continue;
            }
            char u[3];
            if (int n = PC_AccentUtf8(src + i, u)) {
                for (int k = 0; o + n < size && k < n; k++) {
                    dst[o + k] = u[k];
                }
                o += o + n < size ? n : 0;
                continue;
            }
            if (c >= 0x80) { // (a two-byte character)
                dst[o++] = '?';
                if (src[i + 1]) {
                    i++;
                }
                continue;
            }
            dst[o++] = c >= 0x20 && c < 0x7f ? (char)c : '?';
        }
    }
    dst[o] = 0;
}

// The tables' sizes (equiptbl_text.inc, itemtbl_text.inc): the game's getters don't check.
int table_size(int category)
{
    static const int kSizes[16] = { 82, 77, 97, 75, 74, 76, 69, 68, 67, 68, // weapons by class, head, body, hand, leg
        24, 72, 34, 3, 22, 291 };                                          // items: R, D, U, X, T, E
    return category >= 0 && category < 16 ? kSizes[category] : 0;
}

} // namespace

extern "C" int imoq_ui_skill_info_get(int id, imoq_ui_skill_info* out)
{
    if (id < 0 || id >= 304 || !out || !skillTbl[id].name) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    const ccSkillParam& sp = skillTbl[id];
    copy_text(out->name, sizeof out->name, sp.name, 0);
    for (int l = 0; l < 3; l++) {
        copy_text(out->description[l], sizeof out->description[l], sp.str, l);
    }
    out->cost = sp.cost;
    out->type = sp.type;
    out->target_type = sp.targetType;
    out->level = sp.level;
    out->element = ccSkillAttributeCheck(const_cast<ccSkillParam*>(&sp));
    return 1;
}

// An enemy's strongest attribute as ccChar::CheckCharAttribute (common.cpp) works it out from the
// same table: 2 Earth (soil), 3 Water, 4 Fire, 5 Wood (wind), 6 Thunder, 7 Darkness, -1 a tie for the
// highest; with flag 1, the one opposite it (the attribute an Elemental Hit needs: skill.cpp).
static int enemy_attribute(const ccAttribute& att, int flag)
{
    const int v[6] = { att.soil, att.water, att.fire, att.wind, att.thunder, att.dark };
    int mn = v[0], an = 2;
    for (int i = 1; i < 6; i++) {
        if (mn < v[i]) {
            mn = v[i];
            an = 2 + i;
        }
        else if (mn == v[i]) {
            an = -1;
        }
    }
    static const int kOpposite[8] = { -1, -1, 5, 4, 3, 2, 7, 6 };
    return an >= 0 && flag ? kOpposite[an] : an;
}

extern "C" int imoq_ui_enemy_info_get(int id, imoq_ui_enemy_info* out)
{
    if (id < 0 || id >= ccGetEnemyCount() || !out) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    const ccEnemyParamData& e = enemyTbl[id].param;
    copy_text(out->name, sizeof out->name, e.base.name, 0);
    out->level = e.base.level;
    out->element = enemy_attribute(e.elm.attribute, 0);
    out->weak_to = enemy_attribute(e.elm.attribute, 1);
    return 1;
}

extern "C" int imoq_ui_item_info_get(int category, int id, imoq_ui_item_info* out)
{
    if (!out || id < 0 || id >= table_size(category)) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    out->equip_slot = -1;
    out->job = -1;
    out->skill = -1;
    out->skills[0] = out->skills[1] = out->skills[2] = -1;
    if (category <= 9) { // equipment: weapons by class (0-5), head, body, hand, leg (6-9)
        ccEquipmentParam* ep = ccGetEquipParam(category, id);
        if (!ep || !ep->name) {
            return 0;
        }
        copy_text(out->name, sizeof out->name, ep->name, 0);
        for (int l = 0; l < 3; l++) {
            copy_text(out->description[l], sizeof out->description[l], ep->str, l);
        }
        out->price = ep->price;
        out->equip_slot = category <= 5 ? 0 : category - 5;
        out->job = category <= 5 ? category : -1;
        out->level = ep->level;
        for (int k = 0; k < 3; k++) {
            out->skills[k] = ep->skillID[k];
        }
        const signed short* e = &ep->elm.battleAbility.pAtk;
        for (int k = 0; k < 16; k++) {
            out->stats[k] = (short)(e[k] / 10);
        }
        const signed short* be = &ep->beff.drainHP;
        for (int k = 0; k < 5; k++) {
            out->effects[k] = be[k];
        }
        return 1;
    }
    ccItemParam* ip = ccGetItemParam((category << 16) | (id & 0xFFFF));
    if (!ip || !ip->name) {
        return 0;
    }
    copy_text(out->name, sizeof out->name, ip->name, 0);
    for (int l = 0; l < 3; l++) {
        copy_text(out->description[l], sizeof out->description[l], ip->str, l);
    }
    out->price = ip->price;
    out->skill = ip->skillID > 0 && ip->skillID < 304 ? ip->skillID : -1;
    return 1;
}
