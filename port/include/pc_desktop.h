/* The port's own pages in the desktop's Options menu (docs/desktop.md): drawn by the game in its
   menu windows (dtmenu.cpp), their rows given by the host (port/host/desktop_options.cpp). A row
   is a label and its value; Left and Right (or OK, or a click) step the value. */
#ifndef PC_DESKTOP_H
#define PC_DESKTOP_H

#ifdef __cplusplus
extern "C" {
#endif

/* A page's number is its desktop menu's less 13 (dtmenu.cpp: Display 13 ... PC Settings 19), so
   every number keeps its place: The World's sign-in (17) and Updates (18) are the online branch's
   pages, never shown here, but PC Settings is page 6 all the same (without them it was page 4,
   and its menu, opened as page 6, had no rows). */
enum { PC_DT_PAGE_DISPLAY = 0, PC_DT_PAGE_GAME, PC_DT_PAGE_DATA, PC_DT_PAGE_MODS, PC_DT_PAGE_WORLD, PC_DT_PAGE_UPDATES, PC_DT_PAGE_SETTINGS, PC_DT_PAGES };
/* A row: a choice (Left/Right step it), text (OK edits it with the keyboard), an action (OK), or
   information only. */
enum { PC_DT_CHOICE = 0, PC_DT_TEXT, PC_DT_ACTION, PC_DT_INFO };

int imoq_smooth_running(void);
int imoq_dt_page_available(int page);

/* A page opened (what it shows of the files and the mods is read then, and after a change it makes,
   not every frame). */
void imoq_dt_page_opened(int page);

/* How many rows page has; row i's label and value (printable ASCII). */
int imoq_dt_rows(int page);
void imoq_dt_row(int page, int i, char* label, int label_size, char* value, int value_size);
/* The row the cursor goes to as page's rows change (a long list's More), once, or -1. */
int imoq_dt_cursor(int page);
/* Steps row i's value (dir -1 or 1), or runs an action row: 1 if something changed (saved at once). */
int imoq_dt_step(int page, int i, int dir);
int imoq_dt_kind(int page, int i);
/* A text row's text, and setting it (saved at once). */
void imoq_dt_text(int page, int i, char* text, int size);
int imoq_dt_text_max(int page, int i); // how many letters it takes
void imoq_dt_set_text(int page, int i, const char* text);
/* The page row i opens (OK on it), or -1. */
int imoq_dt_opens(int page, int i);
/* Moves row i up (dir -1) or down (1) in its list (the mods' order): its new place, or i. */
int imoq_dt_move(int page, int i, int dir);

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

/* The Updates page (port/host/desktop_updates.cpp), and whether an update waits (the taskbar's start
   button pulses). */
int imoq_dt_updates_rows(void);
int imoq_dt_updates_kind(int i);
void imoq_dt_updates_row(int i, char* label, int label_size, char* value, int value_size);
int imoq_dt_updates_step(int i, int dir);
int imoq_dt_update_waiting(void);

#ifdef __cplusplus
}
#endif

#endif
