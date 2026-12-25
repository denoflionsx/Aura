// Aura Settings. The title, desktop and Personal menus share one navigator.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PC_DT_PAGE_SETTINGS,
    PC_DT_PAGE_DISPLAY,
    PC_DT_PAGE_GRAPHICS,
    PC_DT_PAGE_LIGHTING,
    PC_DT_PAGE_MOTION,
    PC_DT_PAGE_HUD,
    PC_DT_PAGE_GAME,
    PC_DT_PAGE_SYSTEM,
    PC_DT_PAGE_DATA,
    PC_DT_PAGE_MODS,
    PC_DT_PAGE_CONTROLS,
    PC_DT_PAGE_BINDINGS,
    PC_DT_PAGE_POINTER,
    PC_DT_PAGE_INTERFACE,
    PC_DT_PAGE_PACKS,
    PC_DT_PAGE_UPDATES,
    PC_DT_PAGE_SHORTCUTS,
    PC_DT_PAGE_MOD_MENU,
    PC_DT_PAGE_TOOLS,
    PC_DT_PAGE_PARTY,
    PC_DT_PAGES
};
enum { PC_DT_CHOICE, PC_DT_ACTION, PC_DT_INFO, PC_DT_CONFIRM, PC_DT_BINDING, PC_DT_DISABLED };

int imoq_smooth_running(void);
void imoq_dt_page_opened(int page, int group);
const char* imoq_dt_group(void);
const char* imoq_dt_title(int page);
const char* imoq_dt_id(int page);
int imoq_dt_rows(int page);
typedef struct {
    char Label[96], Value[96];
    const char* Hint;
    int Kind, Opens;
} PC_AuraRow;

PC_AuraRow imoq_dt_row(int page, int index);
int imoq_dt_step(int page, int index, int direction);
int imoq_dt_move(int page, int index, int direction);
int imoq_dt_busy(void);
int imoq_dt_hidden(void);

#ifdef __cplusplus
}

class ccLayer;
class ccMenuWindow;
struct imoq_ui_state;

void PC_Aura_Open(ccLayer* layer);
bool PC_Aura_Update(ccMenuWindow* window);
void PC_Aura_Draw(ccMenuWindow* window, int alpha);
void PC_Aura_Close();
void PC_Aura_Free(ccLayer* layer);
void PC_Aura_Snapshot(imoq_ui_state* state);
#endif
