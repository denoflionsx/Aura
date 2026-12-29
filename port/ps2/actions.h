/* Skills and items without a menu: a UI mod's hotbar uses them (input.use_skill,
   input.use_item; game.actions lists them). port/game/actions.cpp runs them as the skill and item
   menus would; this is what it and the mods' runtime share: the game publishes what Kite can use,
   the runtime asks for one. Callable from any thread. */
#ifndef IMOQ_ACTIONS_H
#define IMOQ_ACTIONS_H

#include "targeting.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { IMOQ_ACTIONS_MAX = 80 };
enum { IMOQ_ACTION_NONE = 0, IMOQ_ACTION_SKILL = 1, IMOQ_ACTION_ITEM = 2 };

typedef struct imoq_action_entry {
    int kind;      /* IMOQ_ACTION_SKILL or _ITEM */
    int id;        /* the skill id, or the item's category << 16 | id */
    char name[32];
    int cost;      /* SP (skills) */
    int count;     /* how many Kite carries (items) */
    int usable;    /* now: enough SP, a target in reach, Kite free to act */
} imoq_action_entry;

/* Game (each frame): whether skills and items work now (in a field, no menu), and what Kite can
   use. */
void imoq_actions_publish(int active, const imoq_action_entry* entries, int n);
/* Game (each frame a menu is open): nothing works without a menu now. The one that publishes sleeps
   under a still screen's menu, and would leave them active for all of it. */
void imoq_actions_menu_open(void);
/* The runtime: the same, as last published. */
int imoq_actions_entries(imoq_action_entry* out, int max, int* active);

/* The runtime: use (kind, id) now; game: the next asked for (0: none). */
void imoq_action_use(int kind, int id);
int imoq_action_take(int* kind, int* id);

/* Targeting's requests are port/ps2/targeting.h's; actions add heal targets. */
enum {
    IMOQ_TARGET_ALLY = 10 /* + k (Ctrl+F1-F3): party place k receives heals (0: Kite, the default) */
};

/* The latest notice. Reading returns its kind or zero if unchanged. */
enum { IMOQ_NOTICE_ACTION = 1, IMOQ_NOTICE_TARGET };
void imoq_actions_say(const char* text, int kind);
int imoq_actions_said(char* text, int size);

#ifdef __cplusplus
}
#endif

#endif
