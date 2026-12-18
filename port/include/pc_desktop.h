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
    PC_DT_PAGE_WORLD,
    PC_DT_PAGE_GAME_UPDATES,
    PC_DT_PAGE_ARCHIPELAGO,
    PC_DT_PAGE_CONTROLS,
    PC_DT_PAGE_BINDINGS,
    PC_DT_PAGE_POINTER,
    PC_DT_PAGE_INTERFACE,
    PC_DT_PAGE_GET_MODS,
    PC_DT_PAGE_PACKS,
    PC_DT_PAGE_UPDATES,
    PC_DT_PAGE_SHORTCUTS,
    PC_DT_PAGE_MOD_MENU,
    PC_DT_PAGE_TOOLS,
    PC_DT_PAGE_PARTY,
    PC_DT_PAGES
};
enum { PC_DT_CHOICE, PC_DT_ACTION, PC_DT_INFO, PC_DT_CONFIRM, PC_DT_BINDING, PC_DT_DISABLED, PC_DT_TEXT };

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
void imoq_dt_text(int page, int index, char* text, int size);
void imoq_dt_set_text(int page, int index, const char* text);
int imoq_dt_busy(void);
int imoq_dt_hidden(void);

/* The World's sign-in (port/host/desktop_world.cpp): its page opened (the lobby refreshed); whether
   to skip it (a session already running); whether the player chose to go on to The World (1). */
void imoq_dt_world_begin(void);
int imoq_dt_world_skip(void);
int imoq_dt_world_result(void);
int imoq_dt_world_rows(void);
int imoq_dt_world_kind(int i);
void imoq_dt_world_row(int i, char* label, int label_size, char* value, int value_size);
void imoq_dt_world_text(int i, char* text, int size);
int imoq_dt_world_text_max(int i);
void imoq_dt_world_set_text(int i, const char* text);
int imoq_dt_world_step(int i);
/* Its character screen (a server that keeps several characters): the quick start's way through it
   (the character played last, no asking); Cancel goes back a step within it (1: it did); the row
   the cursor goes to as the page's rows change, or -1. */
void imoq_dt_world_auto(void);
int imoq_dt_world_back(void);
int imoq_dt_world_cursor(void);
/* The page as a randomizer's question before the login (port/game/randomizer.cpp): who asks ("": still
   waiting for a program), and the player's choice: 1 yes, 0 without it, -1 none (backed out). */
void imoq_dt_world_program(const char* name);
int imoq_dt_world_program_choice(void);

/* The Updates page (port/host/desktop_updates.cpp), and whether an update waits (the taskbar's start
   button pulses). */
int imoq_dt_updates_rows(void);
int imoq_dt_updates_kind(int i);
void imoq_dt_updates_row(int i, char* label, int label_size, char* value, int value_size);
int imoq_dt_updates_step(int i, int dir);
int imoq_dt_update_waiting(void);

/* The Archipelago page (port/net/archipelago.cpp): the room's address, slot and password, the
   connection's status, Connect and Disconnect. */
int imoq_dt_ap_rows(void);
int imoq_dt_ap_kind(int i);
void imoq_dt_ap_row(int i, char* label, int label_size, char* value, int value_size);
void imoq_dt_ap_text(int i, char* text, int size);
void imoq_dt_ap_set_text(int i, const char* text);
int imoq_dt_ap_step(int i);

#ifdef __cplusplus
}

class ccLayer;
class ccMenuWindow;
struct imoq_ui_state;

void PC_Aura_Open(ccLayer* layer, int page = PC_DT_PAGE_SETTINGS);
bool PC_Aura_Update(ccMenuWindow* window);
void PC_Aura_Draw(ccMenuWindow* window, int alpha);
void PC_Aura_Close();
void PC_Aura_Free(ccLayer* layer);
void PC_Aura_Snapshot(imoq_ui_state* state);
#endif
