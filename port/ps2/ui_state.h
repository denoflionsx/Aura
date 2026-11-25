/* What UI mods read of the game (docs/ui-mods.md, milestone 3): a snapshot the game fills on its own
   thread at each buffer swap (port/game/ui_state.cpp, through the ui_state hook), while UI mods are
   drawing, and the host reads under a lock (port/host/ui_mods.cpp turns it into the `game` table).
   Plain C: the game and the host both include it. */
#ifndef IMOQ_UI_STATE_H
#define IMOQ_UI_STATE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IMOQ_UI_PARTY 3
#define IMOQ_UI_ENEMIES 16
#define IMOQ_UI_ITEMS 40
#define IMOQ_UI_CONDITIONS 16

/* The game's conditions, in ccCondition's order: each its time left as the game counts it (0: not
   on). Their names, in the same order, are in ui_mods.cpp. */
typedef struct imoq_ui_char {
    int present;
    char name[40];
    int id;     /* the cast member (spcParam index) for the party, the enemy kind for enemies */
    int type;   /* ccCharBaseParam::type */
    int level;
    int job;    /* the party: class 0-5 (Twin Blade ... Wavemaster); others -1 */
    int hp, hp_max, sp, sp_max;
    int gold;   /* Kite only */
    float pos[3], dir[3];
    float distance; /* from Kite */
    short cond[IMOQ_UI_CONDITIONS];
    float speed_value;
    int targeted; /* Kite's target */
    int face;     /* the party: the face panel's portrait, TEX_xwin_f<face> in menu/XWIN_F00.CCS; else -1 */
    unsigned key; /* this character, while it exists (ids repeat: two goblins); 0 none. port/game/ui_state.cpp */
    /* The skill it's using (ccChar::skillID; the normal attack, 1, isn't counted), else 0; its state
       (1 requested, 2 acting: ccChar::skillStatus), whether it's an item's, and its name. */
    short acting_id, acting_state, acting_item;
    char acting_name[32];
    short cond_total[IMOQ_UI_CONDITIONS]; /* each condition's length as it was applied (its time
                                             left then; port/game/ui_state.cpp keeps it); 0 not on */
    short protect_break; /* enemies: Protect Break's count left (PPcount; 300 when it begins, one a
                            game update; bosses count their own way); 0 not in it */
    short drainable;     /* the target menu would offer Data Drain on it now (menu.cpp: TargetMenu) */
} imoq_ui_char;

typedef struct imoq_ui_item {
    short category, id, count;
    char name[40];
} imoq_ui_item;

#define IMOQ_UI_PAD_ACTIONS 11

/* A damage, heal or SP number the game showed (gamectrl.cpp: ccEntryFlyFontNew), for on("damage"). */
typedef struct imoq_ui_damage {
    unsigned target_key, source_key; /* source 0: not known (poison: the game names the victim) */
    short target_id, source_id;      /* as imoq_ui_char.id */
    int amount;                      /* what the number shows (-1: MISS) */
    short color;                     /* the number's: 2 HP damage, 20 heal, 5 SP gain, 3 SP loss */
    short skill;                     /* the skill (skillTbl index; 0 or 1: a normal attack, none) */
    short crit;                      /* a critical hit (common.cpp: CalcBattleDamage) */
    char skill_name[32];
} imoq_ui_damage;

/* The game's thread: one shown (kept only while UI mods draw; at most a few hundred waiting). */
void imoq_ui_damage_push(const imoq_ui_damage* d);

/* The game: whether a UI mod draws the open menu itself (hide the menu layer), and whether one
   asked to close it (taken: 1 once). */
int imoq_menu_hidden(void);
int imoq_menu_close_take(void);

/* A character's key (imoq_ui_char.key) from its address: game code finds it again by the same. */
static inline unsigned imoq_ui_key(const void* c)
{
    unsigned long long a = (unsigned long long)(size_t)c;
    unsigned k = (unsigned)(a ^ (a >> 32)) * 2654435761u;
    return k ? k : 1u;
}

typedef struct imoq_ui_state {
    unsigned seq;     /* counts snapshots */
    int valid;        /* a scene is running (the game object exists) */
    int status;       /* ccGame::status */
    int area;         /* 0 town, 1 field, 2 dungeon (-1: none) */
    int server, town, field, dungeon, floor, block, area_level;
    int paused, in_battle;
    unsigned frames;  /* game frames (buffer swaps) */
    imoq_ui_char party[IMOQ_UI_PARTY]; /* [0] Kite */
    imoq_ui_char target;
    int enemy_count;
    imoq_ui_char enemies[IMOQ_UI_ENEMIES];
    int item_count;
    imoq_ui_item items[IMOQ_UI_ITEMS]; /* Kite's */
    int erosion; /* Kite's infection from Data Drain (saveData->erosion, 0-100) */
    /* The game's open menu (ccMenuCtrl: the type its dispatch runs, menu.cpp ccThMenu), its parent
       and the first of its chain (menuList[].prev); -1 none. */
    short menu_type, menu_parent, menu_root;
    /* The player's button for each of the game's actions (saveData->assignPAD*, the game's ccPad bits):
       action, personal, chat, option, map, ok, cancel, cam_in, cam_out, cam_reset, cam_mode. */
    unsigned short pad_assign[IMOQ_UI_PAD_ACTIONS];
} imoq_ui_state;

#ifdef __cplusplus
}
#endif

#endif
