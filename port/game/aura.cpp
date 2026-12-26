#include "portability.h"
#include "pc_desktop.h"
#include "pc_input.h"
#include "pc_language.h"
#include "pc_loc.h"
#include "source/ccSaveData.h"
#include "source/menu.h"
#include "source/mother.h"
#include "source/sndlib.h"
#include "system/font.h"
#include "system/system.h"
#include "libpad.h"
#include "../ps2/ui_state.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

void PC_RandomizerPage();

namespace {

static_assert(kMenuAura == IMOQ_MENU_AURA);
constexpr int kRows = IMOQ_AURA_ROWS;
struct Cursor {
    int Page, Selected, First;
};

ccLayer* sLayer;
constexpr int kButtons = 2 * kRows + 4;
ccKanji* sText[kButtons + 3];
PcHitItems<kRows> sHits;
PcHitItems<3> sButtons;
Cursor sStack[PC_DT_PAGES];
PC_AuraRow sRows[kRows];
int sDepth = -1, sCount, sVisible;
unsigned sRevision;
bool sConfirm, sEditing;
char sEdit[64];

Cursor& Current()
{
    return sStack[sDepth];
}

void Refresh(bool changed = false)
{
    const int count = sDepth < 0 ? 0 : sConfirm ? 2 : imoq_dt_rows(Current().Page);
    changed |= sCount != count;
    sCount = count;
    sVisible = std::min(kRows, sCount);
    if (sCount && !sConfirm) {
        auto& cursor = Current();
        cursor.Selected = std::clamp(cursor.Selected, 0, sCount - 1);
        cursor.First = std::clamp(cursor.First, std::max(0, cursor.Selected - kRows + 1), std::min(cursor.Selected, sCount - sVisible));
        for (int index = 0; index < sVisible; ++index) {
            const auto row = imoq_dt_row(cursor.Page, cursor.First + index);
            auto& slot = sRows[index];
            changed = changed || slot.Kind != row.Kind || slot.Opens != row.Opens || std::strcmp(slot.Label, row.Label);
            slot = row;
        }
    }
    if (changed) {
        ++sRevision;
        sHits = {};
        sButtons = {};
    }
}

void Enter(bool change_page, int group = -1)
{
    if (change_page) {
        imoq_dt_page_opened(sDepth < 0 ? -1 : Current().Page, group);
    }
    Refresh(true);
}

void Back()
{
    if (Current().Page == PC_DT_PAGE_WORLD && imoq_dt_world_back()) {
        ccSeOn(19);
        return;
    }
    --sDepth;
    const bool was_confirm = sConfirm;
    sConfirm = false;
    Enter(!was_confirm);
    ccSeOn(19);
}

bool Choose(int direction)
{
    const auto& cursor = Current();
    const auto& row = sRows[cursor.Selected - cursor.First];
    if (row.Kind == PC_DT_INFO || row.Kind == PC_DT_DISABLED || (direction && row.Kind != PC_DT_CHOICE && row.Kind != PC_DT_BINDING)) {
        return false;
    }
    if (sConfirm) {
        if (!cursor.Selected) {
            Back();
            return true;
        }
        sConfirm = false;
        --sDepth;
        const bool changed = imoq_dt_step(Current().Page, Current().Selected, 0);
        Enter(false);
        return changed;
    }
    if (row.Kind == PC_DT_TEXT) {
        imoq_dt_text(cursor.Page, cursor.Selected, sEdit, sizeof(sEdit));
        sEditing = true;
        return true;
    }
    if (row.Kind != PC_DT_CONFIRM && row.Opens < 0) {
        return imoq_dt_step(cursor.Page, cursor.Selected, direction);
    }
    if (sDepth + 1 >= PC_DT_PAGES) {
        return false;
    }
    if (row.Kind == PC_DT_CONFIRM) {
        sRows[1] = row;
        sRows[1].Kind = PC_DT_ACTION;
        sRows[0] = {};
        std::snprintf(sRows[0].Label, sizeof(sRows[0].Label), "%s", TRG("options.cancel", "Cancel"));
        sRows[0].Kind = PC_DT_ACTION;
        sRows[0].Opens = -1;
        sConfirm = true;
        sStack[++sDepth] = { cursor.Page };
        Enter(false);
    }
    else {
        sStack[++sDepth] = { row.Opens };
        Enter(true, row.Opens == cursor.Page ? cursor.Selected : -1);
    }
    return true;
}

void Move(int direction)
{
    auto& cursor = Current();
    if (cursor.Page == PC_DT_PAGE_MODS) {
        cursor.Selected = imoq_dt_move(cursor.Page, cursor.Selected, direction);
    }
    else {
        cursor.Selected = std::clamp(cursor.Selected + direction * kRows, 0, sCount - 1);
        cursor.First = (cursor.Selected / kRows) * kRows;
    }
}

bool Mod_Action(const imoq_ui_action& action)
{
    if (action.kind != IMOQ_ACT_AURA || action.who != sRevision || imoq_dt_busy()) {
        return false;
    }
    auto& cursor = Current();
    if (action.category == IMOQ_ACT_BACK) {
        Back();
        return true;
    }
    if (action.category == IMOQ_ACT_PAGE) {
        if (sCount <= kRows || action.id < 0 || action.id > (sCount - 1) / kRows) {
            return false;
        }
        cursor.Selected = cursor.First = action.id * kRows;
        return true;
    }
    if (action.category != IMOQ_ACT_CHOOSE || action.id < cursor.First || action.id >= cursor.First + sVisible) {
        return false;
    }
    cursor.Selected = action.id;
    if (action.count == -3 || action.count == 3) {
        Move(action.count / 3);
        return true;
    }
    return Choose(action.count);
}

void Edit_Text()
{
    const auto& cursor = Current();
    constexpr int capacity = sizeof(sEdit) - 1;
    const int limit = cursor.Page == PC_DT_PAGE_WORLD ? std::min(capacity, imoq_dt_world_text_max(cursor.Selected)) : capacity;
    int length = static_cast<int>(std::strlen(sEdit));
    imoq_text_want();
    int key;
    while ((key = imoq_text_take()) != 0 && key != 13 && key != 27) {
        if (key == 8 && length) {
            sEdit[--length] = 0;
        }
        else if (key >= 32 && key < 127 && length < limit) {
            sEdit[length++] = static_cast<char>(key);
            sEdit[length] = 0;
        }
    }
    const auto pressed = ccSys->pad[0].push;
    if (key == 27 || (pressed & saveData->assignPADcancel) || PC_PointerBack()) {
        sEditing = false;
        ccSeOn(19);
    }
    else if (key == 13 || (pressed & (SCE_PADstart | saveData->assignPADok))) {
        imoq_dt_set_text(cursor.Page, cursor.Selected, sEdit);
        sEditing = false;
        ccSeOn(18);
    }
}

bool Navigate()
{
    const auto& pad = ccSys->pad[0];
    auto& cursor = Current();
    const int wheel = PC_WheelStep(-1) ? -1 : PC_WheelStep(1);
    if (wheel) {
        const int first = std::clamp(cursor.First + wheel, 0, sCount - sVisible);
        if (first == cursor.First) {
            return false;
        }
        cursor.First = first;
        cursor.Selected = std::clamp(cursor.Selected, first, first + sVisible - 1);
        return true;
    }
    const auto revision = sRevision;
    int slot = cursor.Selected - cursor.First;
    const int pointer = PC_ListPointer(sHits, &slot);
    const int previous = cursor.Selected;
    if (pointer && slot < sVisible) {
        cursor.Selected = cursor.First + slot;
    }
    const int kind = sRows[cursor.Selected - cursor.First].Kind;
    float x, y;
    const int button = pointer == 2 && previous == cursor.Selected && PC_PointerClicked(&x, &y) ? sButtons.At(x, y) : -1;
    if (button >= 0) {
        if (cursor.Page == PC_DT_PAGE_MODS) {
            Move(button ? 1 : -1);
        }
        else {
            ccSeOn(Choose(button ? button : -1) ? 17 : 7);
        }
    }
    else if (pointer == 2 || (pad.push & saveData->assignPADok)) {
        ccSeOn(Choose(0) ? 18 : 7);
    }
    else if (kind == PC_DT_BINDING && (pad.push & SCE_PADRleft)) {
        ccSeOn(Choose(2) ? 19 : 7);
    }
    else if (pad.push & (SCE_PADL1 | SCE_PADR1) && (sCount > kRows || cursor.Page == PC_DT_PAGE_MODS)) {
        Move(pad.push & SCE_PADL1 ? -1 : 1);
    }
    else if (pad.repeat & SCE_PADLup) {
        cursor.Selected = (cursor.Selected + sCount - 1) % sCount;
    }
    else if (pad.repeat & SCE_PADLdown) {
        cursor.Selected = (cursor.Selected + 1) % sCount;
    }
    else if (pad.repeat & (SCE_PADLleft | SCE_PADLright)) {
        ccSeOn(Choose(pad.repeat & SCE_PADLleft ? -1 : 1) ? 17 : 7);
    }
    if (cursor.Selected != previous && revision == sRevision) {
        ccSeOn(17);
    }
    return cursor.Selected != previous || pointer || pad.repeat || pad.push;
}

const char* Title()
{
    if (sConfirm) {
        return TRG("options.confirm", "Confirm this action?");
    }
    if (const char* group = imoq_dt_group()) {
        return group;
    }
    return Current().Page == PC_DT_PAGE_SETTINGS ? TRG("options.categories", "Categories") : imoq_dt_title(Current().Page);
}

const char* Controls(const PC_AuraRow& row)
{
    if (sConfirm) {
        return TRG("options.accept_hint", "OK   Select    Cancel   Go back");
    }
    if (Current().Page == PC_DT_PAGE_MODS && row.Kind == PC_DT_CHOICE) {
        return TRG("options.reorder", "L1 / R1   Move up or down");
    }
    if (sCount > kRows) {
        if (row.Kind == PC_DT_CHOICE) {
            return TRG("options.change_page_hint", "Left / Right   Change    L1 / R1   Page");
        }
        return TRG("options.page_hint", "L1 / R1   Previous or next page");
    }
    if (row.Kind == PC_DT_CHOICE) {
        return TRG("options.change_hint", "Left / Right   Change    Cancel   Back");
    }
    if (row.Kind == PC_DT_INFO || row.Kind == PC_DT_DISABLED) {
        return TRG("options.back_hint", "Cancel   Back");
    }
    return TRG("options.select_hint", "OK   Select    Cancel   Back");
}

const char* Hint(const PC_AuraRow& row)
{
    return sConfirm ? sRows[1].Hint : row.Hint;
}

void Text(int index, const char* text, int x, int y, int width, int color, int alpha, bool right = false)
{
    if (!text || !text[0]) {
        return;
    }
    auto* font = sText[index];
    const int length = ccKanjiStrWidth(text, 0);
    font->SetPos(right ? x - std::min(length, width) : x, y);
    font->SetColor(color);
    font->SetAlpha(alpha);
    font->Disp(text, -1, length > width ? static_cast<float>(width) / length : 1.0f);
}

} // namespace

void PC_Aura_Open(ccLayer* layer, int page)
{
    if (layer != sLayer) {
        PC_Aura_Free(sLayer);
        sLayer = layer;
        for (auto& text : sText) {
            text = new ccKanji(2, 16);
            text->SetDrawLayer(layer);
        }
    }
    sDepth = 0;
    sStack[0] = { page };
    sConfirm = sEditing = false;
    Enter(true);
}

void PC_Aura_Close()
{
    if (sDepth >= 0) {
        sDepth = -1;
        sEditing = false;
        Enter(true);
    }
}

void PC_Aura_Free(ccLayer* layer)
{
    if (layer != sLayer || !layer) {
        return;
    }
    PC_Aura_Close();
    for (auto& text : sText) {
        delete text;
    }
    sLayer = nullptr;
}

bool PC_Aura_Update(ccMenuWindow* window)
{
    if (sDepth < 0) {
        return true;
    }
    if (Current().Page == PC_DT_PAGE_WORLD) {
        PC_RandomizerPage();
        if (imoq_dt_world_result()) {
            PC_Aura_Close();
            return true;
        }
        if (const int row = imoq_dt_world_cursor(); row >= 0) {
            Current().Selected = row;
            sEditing = false;
        }
    }
    Refresh();
    if (sEditing) {
        Edit_Text();
        return false;
    }
    const auto& pad = ccSys->pad[0];
    if (imoq_menu_close_take()) {
        PC_Aura_Close();
        return true;
    }
    const auto revision = sRevision;
    imoq_ui_action action;
    if (imoq_ui_action_take(&action)) {
        action.ok = Mod_Action(action);
        if (!action.ok) {
            std::snprintf(action.reason, sizeof(action.reason), "settings changed");
        }
        imoq_ui_action_done(&action);
    }
    else if (imoq_dt_busy()) {
        return false;
    }
    else if ((pad.push & saveData->assignPADcancel) || PC_PointerBack()) {
        Back();
    }
    else if (!sVisible || !Navigate()) {
        return false;
    }
    if (revision != sRevision) {
        window->InitCursol(0);
    }
    else {
        Refresh();
    }
    return sDepth < 0;
}

void PC_Aura_Draw(ccMenuWindow* window, int alpha)
{
    if (sDepth < 0 || !sVisible || alpha <= 0 || imoq_dt_hidden() || (!sEditing && Current().Page != PC_DT_PAGE_WORLD && imoq_menu_hidden(kMenuAura))) {
        return;
    }
    const auto& cursor = Current();
    const int selected = cursor.Selected - cursor.First;
    // Under a phone's keyboard, the row being typed in is shown alone, above it.
    const bool alone = sEditing && imoq_text_covered();
    const int first = alone ? selected : 0, rows = alone ? 1 : sVisible;
    const bool scroll = !alone && sCount > sVisible;
    const int x = 46, y = alone ? 60 : 202 - 10 * rows;
    const int left = x + 20, right = x + (scroll ? 383 : 397);
    window->SetColor(7);
    window->SetAlpha(alpha);
    window->SetPos(x, y);
    window->DispSquare(28, rows + 3, cursor.Page == PC_DT_PAGE_WORLD ? "THE WORLD" : "AURA SETTINGS");
    if (scroll) {
        window->SetPos(x, y + 20);
        window->DispScrollBar(28, sVisible, cursor.First, sCount);
    }
    const int highlight = y + 36 + (selected - first) * 20;
    window->DispSelectCursol(x, highlight, scroll ? 27 : 28, highlight, alpha, 3);
    char count[24];
    std::snprintf(count, sizeof(count), "%d / %d", cursor.Selected + 1, sCount);
    PC_HitBoxBegin();
    Text(0, Title(), left, y + 16, 268, 6, alpha);
    Text(1, count, right, y + 16, 108, 7, alpha, true);
    float header[4];
    const bool measured = PC_HitBoxEnd(header);
    for (int slot = first; slot < first + rows; ++slot) {
        const auto& row = sRows[slot];
        const int top = y + 36 + (slot - first) * 20;
        const bool heading = row.Kind == PC_DT_INFO && !row.Value[0];
        const int opacity = row.Kind == PC_DT_DISABLED ? alpha * 3 / 5 : alpha;
        const bool binding = row.Kind == PC_DT_BINDING;
        const bool arrows = row.Kind == PC_DT_CHOICE || (binding && cursor.Page == PC_DT_PAGE_BINDINGS);
        const bool reorder = cursor.Page == PC_DT_PAGE_MODS && arrows;
        const int end = right - (binding ? 64 : 0) - (reorder ? 70 : arrows ? 20 : 0);
        char link[sizeof(row.Value) + 4];
        const char* value = row.Value;
        if (sEditing && slot == selected) {
            const auto length = std::strlen(sEdit);
            std::snprintf(link, sizeof(link), "%s%c", sEdit + (length > 23 ? length - 23 : 0), ccSys->count & 0x20 ? '_' : ' ');
            value = link;
        }
        else if (row.Opens >= 0) {
            std::snprintf(link, sizeof(link), "%s  >", value);
            value = link;
        }
        const int space = std::min(ccKanjiStrWidth(value, 0), end - left - 165);
        if (slot == selected) {
            sButtons = {};
            const auto button = [&](int index, const char* label, int start, int width) {
                sButtons.Begin();
                Text(kButtons + index, label, start, top, width, 6, alpha);
                sButtons.End(index);
            };
            if (binding) {
                button(2, arrows ? TRG("options.clear", "Clear") : TRG("options.default", "Default"), right - 55, 55);
            }
            if (reorder) {
                button(0, TRG("options.up", "Up"), end + 8, 25);
                button(1, TRG("options.down", "Down"), end + 38, 32);
            }
            else if (arrows) {
                button(0, " < ", end - space - 19, 18);
                button(1, " > ", end + 2, 18);
            }
        }
        sHits.Begin();
        Text(4 + 2 * slot, row.Label, left, top, end - left - space - (arrows ? 24 : 12), heading ? 6 : 7, opacity);
        Text(5 + 2 * slot, value, end, top, space, row.Opens >= 0 ? 6 : 20, opacity, true);
        sHits.End(slot);
        if (measured && sHits.Shown(slot)) {
            auto& box = sHits.box[slot];
            const float margin = (box[3] - box[1]) / 8;
            box[0] = header[0];
            box[1] -= margin;
            box[2] = header[2];
            box[3] += margin;
        }
    }
    const int footer = y + 38 + 20 * rows;
    Text(2, Hint(sRows[selected]), left, footer, right - left, 6, alpha);
    Text(3, Controls(sRows[selected]), left, footer + 20, right - left, 7, alpha);
}

void PC_Aura_Snapshot(imoq_ui_state* state)
{
    if (sDepth < 0 || Current().Page == PC_DT_PAGE_WORLD || sEditing) {
        return;
    }
    const auto& cursor = Current();
    state->menu_type = state->menu_root = kMenuAura;
    std::snprintf(state->opt_page_name, sizeof(state->opt_page_name), "%s", sConfirm ? "confirm" : imoq_dt_id(cursor.Page));
    PC_KanjiText(state->aura.title, sizeof(state->aura.title), Title());
    state->opt_count = sVisible;
    state->opt_selected = sVisible ? cursor.Selected - cursor.First : -1;
    state->opt_disabled = 0;
    state->opt_pages = sCount > kRows ? (sCount + kRows - 1) / kRows : 0;
    state->opt_page = cursor.Selected / kRows;
    state->opt_current = -1;
    auto& aura = state->aura;
    aura.revision = sRevision;
    aura.first = cursor.First;
    aura.total = sCount;
    aura.busy = imoq_dt_busy();
    for (int slot = 0; slot < sVisible; ++slot) {
        const auto& row = sRows[slot];
        state->opt_item[slot] = -1;
        PC_KanjiText(aura.label[slot], sizeof(aura.label[slot]), row.Label);
        PC_KanjiText(aura.value[slot], sizeof(aura.value[slot]), row.Value);
        const char* hint = Hint(row);
        PC_KanjiText(aura.hint[slot], sizeof(aura.hint[slot]), hint ? hint : Controls(row));
        aura.kind[slot] = row.Kind;
        aura.opens[slot] = row.Opens;
        if (aura.busy || row.Kind == PC_DT_INFO || row.Kind == PC_DT_DISABLED) {
            state->opt_disabled |= 1ull << slot;
        }
    }
}
