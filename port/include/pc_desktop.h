// PC Settings pages drawn by the game's desktop.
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
int imoq_dt_text_max(int page, int i);
void imoq_dt_set_text(int page, int i, const char* text);
/* The page row i opens (OK on it), or -1. */
int imoq_dt_opens(int page, int i);
/* Moves row i up (dir -1) or down (1) in its list (the mods' order): its new place, or i. */
int imoq_dt_move(int page, int i, int dir);

#ifdef __cplusplus
}
#endif

#endif
