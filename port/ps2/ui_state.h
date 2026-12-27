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
#define IMOQ_UI_STORAGE 198 /* the shared storage: imoq::kSharedStorageSlots (game/include/source/constants.h) */
#define IMOQ_UI_QUEST_TASKS 5
#define IMOQ_UI_MEMBERS 21  /* the cast: imoq::kTotalCharacterCount */
#define IMOQ_UI_CONDITIONS 16
#define IMOQ_UI_NPCS 24
#define IMOQ_MENU_AURA 93
#define IMOQ_AURA_ROWS 12
#define IMOQ_OPT_ROWS 40 /* menu.options rows (a bag's worth: the Springs of Myst lists every piece) */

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
    int face;     /* the party: the face panel's portrait, TEX_xwin_f<face> in menu/XWIN_F00.CCS, 100 and up a mod body's own, 1000 and up another player's (net/looks.h); else -1 */
    int head;     /* the party: the slot of the heads picture its head is drawn in (port/game/heads.cpp), else -1 */
    unsigned key; /* this character, while it exists (ids repeat: two goblins); 0 none. port/game/ui_state.cpp */
    /* The skill it's using (ccChar::skillID; the normal attack, 1, isn't counted), else 0; its state
       (1 requested, 2 acting: ccChar::skillStatus), whether it's an item's, and its name. */
    short acting_id, acting_state, acting_item;
    char acting_name[32];
    short cond_total[IMOQ_UI_CONDITIONS]; /* each condition's length as it was applied (its time
                                             left then; port/game/ui_state.cpp keeps it); 0 not on */
    /* The party (the status page, menu.cpp StatusMenuDisp): its stats as shown (value / 10):
       physical attack, defence, accuracy, evasion, magical the same, then earth, water, fire, wood,
       thunder, darkness, spirit, body (ccSpcParam.real); added effects (life drain, skill drain,
       critical, death, no damage: ccCondition); EXP towards the next level (1000 a level);
       equipment ids by slot (weapon, head, body, hand, leg; -1 none); skills (skillList; -1 none),
       and which are usable now (Kite's: the skill menu's own check, bit i). */
    short stats[16];
    short effects[5];
    short exp;
    short equip[5];
    short skills[20];
    short skill_acquired[20];
    unsigned skills_usable;
    short protect_break; /* enemies: Protect Break's count left (PPcount; 300 when it begins, one a
                            game update; bosses count their own way); 0 not in it */
    short drainable;     /* the target menu would offer Data Drain on it now (menu.cpp: TargetMenu) */
    /* Stat raises and lowerings on it now (Ap Vorma, Dek Vorma, fountains, traps ...: the
       character's temp stats, ccSpcParam/ccEnemyParam/ccBossParam.temp, as the game adds them),
       in stats' order: the change (the game's units, ten to a point of the status page's), its time
       left (.time, one a game update) and its length as applied (port/game/ui_state.cpp keeps it). */
    short stat_change[16], stat_time[16], stat_total[16];
} imoq_ui_char;

/* A speech bubble over a character's head (game.bubbles). */
typedef struct imoq_ui_bubble {
    unsigned key, serial;
    short frames_left, on_screen;
    float box[4]; /* where it's drawn (fractions of the picture), when on_screen */
    char name[40];
    char text[160];
} imoq_ui_bubble;

typedef struct imoq_ui_item {
    short category, id, count;
    short usable; /* the item menu would let Kite use it now */
    char name[40];
    short acquired; /* acquisition order, 0 unknown */
} imoq_ui_item;

/* What the game's tables say of a skill or an item (port/game/ui_data.cpp; any thread: they don't
   change). Text is the game's, printable ASCII ('?' for other bytes), colour codes taken out. */
typedef struct imoq_ui_skill_info {
    char name[40];
    char description[3][80];
    int cost, type, target_type, level;
    int element; /* its attribute (ccSkillAttributeCheck): 2 Earth ... 7 Darkness; -1 none */
} imoq_ui_skill_info;

/* An enemy as the tables have it (game.gate_status / gate_find's enemies). */
typedef struct imoq_ui_enemy_info {
    char name[40];
    int level;
    int element; /* its strongest attribute, 2 Earth ... 7 Darkness; -1 a tie (ccChar::CheckCharAttribute(0)) */
    int weak_to; /* the attribute that hits it elementally (CheckCharAttribute(1): Earth-Wood, Water-Fire, Thunder-Darkness) */
} imoq_ui_enemy_info;

typedef struct imoq_ui_item_info {
    char name[40];
    char description[3][80];
    int price;      /* what a shop asks (it pays half) */
    int equip_slot; /* 0 weapon, 1 head, 2 body, 3 hand, 4 leg; -1 not equipment */
    int job;        /* a weapon's class (0-5); -1 any */
    int level;      /* equipment: the level of class it needs (the equipment menu lists it from) */
    int skill;      /* consumables: the skill it casts; -1 none */
    short skills[3];/* equipment: the skills it gives (-1 none) */
    short stats[16];/* equipment: as imoq_ui_char.stats (value / 10) */
    short effects[5];
} imoq_ui_item_info;

/* 1 when there's such a skill (id) or item (category, id). */
int imoq_ui_skill_info_get(int id, imoq_ui_skill_info* out);
int imoq_ui_item_info_get(int category, int id, imoq_ui_item_info* out);
/* 1 when there's such an enemy (enemyTbl index). */
int imoq_ui_enemy_info_get(int id, imoq_ui_enemy_info* out);

#define IMOQ_UI_PAD_ACTIONS 11

/* A damage, heal or SP number the game showed (gamectrl.cpp: ccEntryFlyFontNew), for on("damage"). */
typedef struct imoq_ui_damage {
    unsigned target_key, source_key; /* source 0: not known (poison: the game names the victim) */
    short target_id, source_id;      /* as imoq_ui_char.id */
    int amount;                      /* what the number shows (-1: MISS) */
    short color;                     /* the number's: 2 HP damage, 20 heal, 5 SP gain, 3 SP loss */
    short skill;                     /* the skill (skillTbl index; 0 or 1: a normal attack, none) */
    short crit;                      /* a critical hit (common.cpp: CalcBattleDamage) */
    short elemental;                 /* an Elemental Hit: the game showed its popup for this hit (particle.cpp) */
    short element;                   /* ... the attack's element, as CheckCharAttribute: 2 Earth .. 7 Darkness; 0 none */
    char skill_name[32];
} imoq_ui_damage;

/* The game's thread: one shown (kept only while UI mods draw; at most a few hundred waiting). */
void imoq_ui_damage_push(const imoq_ui_damage* d);

/* An item Kite picked up (menu.cpp GetItemMenu, as it goes into his items; the online branch's quick
   pickup too), for on("pickup") and the online branch's pickup toasts. */
enum { IMOQ_PICKUP_OTHER, IMOQ_PICKUP_FIELD, IMOQ_PICKUP_CHEST, IMOQ_PICKUP_OBJECT };
typedef struct imoq_ui_pickup {
    short category, id, count, source; /* source: IMOQ_PICKUP_* (a field's pickup, a chest, a broken object) */
    short quick;                       /* the online branch's quick pickup: no box was shown (its toast is) */
    char name[40];
} imoq_ui_pickup;
void imoq_ui_pickup_push(const imoq_ui_pickup* p);

/* The game: whether a UI mod draws the open menu itself (hide the menu layer), and whether one
   asked to close it (taken: 1 once). */
int imoq_menu_hidden(int type);
int imoq_menu_close_take(void);
/* menu.claim("personal") (mmo-server milestone 5b): whether a drawing mod claims the Personal
   button, and the game leaving a press of it to the mods (on a field a server runs, where the
   game's menu would stop Kite's game while the world goes on). */
int imoq_personal_claimed(void);
void imoq_personal_press(void);
/* menu.open("personal"): a mod asked for the game's own Personal menu after all (taken: 1 once). */
int imoq_personal_open_take(void);

/* UI mods' menu.act (issue #2, section 13): an action of the game's open menu, queued by the host
   and run by the game's menu thread as the menu runs it on confirm (port/game/ui_actions.cpp). */
enum {
    IMOQ_ACT_USE_ITEM = 1,
    IMOQ_ACT_USE_SKILL,
    IMOQ_ACT_EQUIP,
    IMOQ_ACT_DISCARD,
    IMOQ_ACT_BUY,
    IMOQ_ACT_SELL,
    IMOQ_ACT_GATE,
    IMOQ_ACT_GATE_TOWN,
    IMOQ_ACT_CHOOSE, /* menu.choose: id the row */
    IMOQ_ACT_BACK,   /* menu.back */
    IMOQ_ACT_PAGE,   /* menu.page: a tabbed list's tab id (from 0) */
    IMOQ_ACT_TUTORIAL, /* the tutorial's step, as the press it waits for */
    IMOQ_ACT_USE_KEY_ITEM, /* the Key Items page's OK on key item id */
    IMOQ_ACT_OPTION, /* an option (id: IMOQ_OPT_*) set to count, as its Options screen sets it */
    IMOQ_ACT_PARTY_ADD,     /* the Party menu's Add, confirmed: cast member id */
    IMOQ_ACT_PARTY_REMOVE,  /* ... Remove: the member with key target */
    IMOQ_ACT_PARTY_DISBAND, /* ... Disband */
    IMOQ_ACT_GATE_OUT,      /* the Personal menu's Gate Out, confirmed */
    IMOQ_ACT_LOG_OUT,       /* ... Log Out, confirmed */
    IMOQ_ACT_DEPOSIT,       /* storage: Kite's item (category, id) x count into it */
    IMOQ_ACT_WITHDRAW,      /* ... its item x count into Kite's */
    IMOQ_ACT_SAVE,          /* the save screen's file id (0-11), confirmed; the result when it's written */
    IMOQ_ACT_BOX_TAKE,      /* a full bag at a box: Kite's item (category, id) thrown away for the find */
    IMOQ_ACT_BOX_LEAVE,     /* ... the find left */
    IMOQ_ACT_TRADE,         /* a trade: the partner's offer (category, id) for words[]/counts[] */
    IMOQ_ACT_PRESENT,       /* a present: Kite's item (category, id) x count */
    IMOQ_ACT_FEED,          /* the Grunty: food (key item id 26-41) x count */
    IMOQ_ACT_SAVE_CARD,     /* the save screen's card: id 0 or 1 */
    IMOQ_ACT_AURA,
    IMOQ_ACT_OPEN_AURA,
};

/* The game's options (game.options, menu.act("option")), as the Options menu's screens set them
   (saveData): the controller's camera type (0-3: A-1, A-2, B-1, B-2), vibration (0/1), the picture's
   position (x -48..48, y -16..16), the volumes (0-32), the output (0 Mono, 1 Stereo), the voices (0
   English, 1 Japanese), the text window (0/1). */
enum {
    IMOQ_OPT_CONTROLLER,
    IMOQ_OPT_VIBRATION,
    IMOQ_OPT_SCREEN_X,
    IMOQ_OPT_SCREEN_Y,
    IMOQ_OPT_MAIN_VOLUME,
    IMOQ_OPT_BGM_VOLUME,
    IMOQ_OPT_SE_VOLUME,
    IMOQ_OPT_OUTPUT,
    IMOQ_OPT_VOICE,
    IMOQ_OPT_TEXT_WINDOW,
    IMOQ_OPT_COUNT
};
typedef struct imoq_ui_action {
    unsigned seq;            /* the host's, to match the result */
    int kind;
    int category, id, count; /* the item (category, id) and how many; a skill: id */
    unsigned who, target;    /* characters' keys (imoq_ui_char.key): who equips, what it goes to (0: none) */
    int words[3];            /* the gate: the three words' ids (0-479); a trade: what Kite gives (category << 16 | id, -1 none) */
    int counts[3];           /* a trade: how many of each */
    int ok;                  /* the result: 1 the game did it */
    char reason[40];         /* else why not */
} imoq_ui_action;

/* game.gate_status: what the gate's Warp/Cancel screen shows for three words, worked out by the
   game's menu thread on the gate's first page (menu.cpp PC_UiGatePreview). */
typedef struct imoq_gate_preview {
    int ids[3];
    int ok;                          /* 0: it couldn't (the gate's first page isn't open) */
    int level, element, prot, story; /* Battle Level; Element (0 Earth ... 5 Darkness); the hack first; a story area */
    short enemies[3];                /* the area's enemy group (enemyTbl indices; -1 none): what Battle Level is the highest of */
} imoq_gate_preview;
/* The game's menu thread: the words asked for (1) or none (0); then the answer. */
int imoq_gate_preview_take(int ids[3]);
void imoq_gate_preview_done(const imoq_gate_preview* p);

/* game.gate_find: every three words of the gate's columns, worked out as game.gate_status's are, a
   few hundred a frame. The game's menu thread takes the next words of the scan for its server (1),
   or none (0: no scan, or it's done, or it's another server's); then gives the answer (a preview
   that couldn't: ok 0, the words are asked again later). */
int imoq_gate_scan_take(int server, int ids[3]);
void imoq_gate_scan_done(const imoq_gate_preview* p);

/* The game's menu thread: the next queued action (1) or none (0); then its result. */
int imoq_ui_action_take(imoq_ui_action* out);
/* dialog.next / dialog.choose (request 37): the newest asking, taken by the message window's check
   (message.cpp ccMessage::Check) within a second: 0 none, 1 OK, 2 + n choice n (0 or 1). */
int imoq_ui_dialog_take(void);
/* menu.act("trade_request", player) (request 65): the newest asking, taken by the game's trades
   (net_trade.cpp) within a second: the player's peer, or -1 none. */
int imoq_ui_trade_request_take(void);
/* The registration screen's actions (request 43): the newest asking, taken by the screen's own loop
   (NameEntry.cpp) within a second: 0 none, else 1 OK on a message, 2/3 set the user / character
   name to text, 4 the grid's Enter (with text: the name being typed set first), 5 Default, 6 YES,
   7 NO, 8 One Back. */
int imoq_ui_name_take(char* text, int size);
/* Autosave (issue #7, port/game/autosave.cpp): a save done or not, for the overlay's notice and UI
   mods' on("autosave"). */
typedef struct imoq_autosave {
    int file; /* 0-11, -1 none chosen */
    int ok;
    char why[48];
} imoq_autosave;
void imoq_autosave_done(int file, int ok, const char* why);
void imoq_ui_action_done(const imoq_ui_action* a);

/* A character's key (imoq_ui_char.key) from its address: game code finds it again by the same. */
static inline unsigned imoq_ui_key(const void* c)
{
    unsigned long long a = (unsigned long long)(size_t)c;
    unsigned k = (unsigned)(a ^ (a >> 32)) * 2654435761u;
    return k ? k : 1u;
}

/* The minimap (game.map, port/game/ui_map.cpp): what its drawing code placed, in the picture's
   coordinates (0-1 across the map's rectangle, as ui.map_image shows it). */
#define IMOQ_UI_MAP_ICONS 64
enum {
    IMOQ_MAP_PORTAL = 1, /* a magic portal (its symbol fades once opened) */
    IMOQ_MAP_OBJECT,     /* a dungeon's object the map marks (name: the game's) */
    IMOQ_MAP_UP,         /* the floor's way up (its start) */
    IMOQ_MAP_DOWN,       /* the way down */
    IMOQ_MAP_PLACE,      /* a town's marked place (a shop's bubble, by index) */
    IMOQ_MAP_DUNGEON,    /* a field's dungeon entrance */
};
typedef struct imoq_ui_map_icon {
    short kind, index, has_pos, faded;
    float u, v;
    float pos[2]; /* the world position, when the game keeps one (has_pos) */
    char name[32];
} imoq_ui_map_icon;

typedef struct imoq_ui_state {
    unsigned seq;     /* counts snapshots */
    const char* language;
    int valid;        /* a scene is running (the game object exists) */
    int status;       /* ccGame::status */
    int area;         /* 0 town, 1 field, 2 dungeon (-1: none) */
    int server, town, field, dungeon, floor, block, area_level;
    int paused, in_battle;
    /* Trades with other players (request 65: menu.act("trade_request")): whether Kite could ask for
       one now (no trade under way, not in a fight; the host adds no menu open) and the players in
       his party whose characters are here, to trade with (peers). */
    short trade_free, trade_peer_count;
    short trade_peers[2];
    unsigned frames;  /* game frames (buffer swaps) */
    imoq_ui_char party[IMOQ_UI_PARTY]; /* [0] Kite */
    imoq_ui_char target;
    int enemy_count;
    imoq_ui_char enemies[IMOQ_UI_ENEMIES];
    /* The people Kite can talk to here (game.npcs, request 56), nearest first: the cast not in the
       party, player characters, NPCs, merchants, the elf shop, the save keeper, the Grunty breeder,
       the Springs of Myst's Monsieur. kind: what Action on them opens (gamectrl.cpp's order, 0-7 as
       ui_mods_game.cpp names them); height: the character's, as the game raises speech bubbles.
       Online, other players' avatars too (kind 1), with their peer (-1 for the game's own). */
    short npc_count;
    struct {
        unsigned key;
        char name[40];
        int type;
        int peer;
        short kind, targeted;
        float pos[3], height, distance;
    } npcs[IMOQ_UI_NPCS];
    int item_count;
    imoq_ui_item items[IMOQ_UI_ITEMS]; /* Kite's */
    int erosion; /* Kite's infection from Data Drain (saveData->erosion, 0-100) */
    /* The game's open menu (ccMenuCtrl: the type its dispatch runs, menu.cpp ccThMenu), its parent
       and the first of its chain (menuList[].prev); -1 none. */
    short menu_type, menu_parent, menu_root, menu_closing;
    char new_mail[128];
    /* The main camera this frame (sysLayer.view->world_screen, as the game places its own tags:
       gamectrl.cpp ccCalcTagPos) and the game's screen size, for ui.world_to_screen. */
    float world_screen[16];
    int screen_w, screen_h, have_camera;
    /* While a shop is open (menu 24 and its pages): its kind (0 items, 1 equipment, 2 magic) and
       the items it sells (packed codes, category << 16 | id; menu.cpp BuyMenu's list). */
    short shop_kind, shop_count;
    int shop_items[64];
    /* While the Chaos Gate is open (menu 28 and its pages): the server (0-4: Delta, Theta, Lambda,
       Sigma, Omega); the words Kite knows, each with its column (0-2); the warp history (three
       words each, newest first); the event keywords (gateOrderList: three words each). */
    short gate_server, gate_word_count, gate_record_count, gate_event_count;
    struct {
        short id, column;
        char text[24];
    } gate_words[200];
    char gate_records[20][3][24];
    char gate_events[64][3][24];
    char gate_event_notes[64][160]; /* Word List's help for each: where the keywords come from */
    short gate_record_ids[20][3], gate_event_ids[64][3]; /* their words' ids (menu.act "gate") */
    short gate_towns; /* Other Servers' root towns Kite may warp to now (bit n: server n), 0 while the story keeps him */
    /* Each word's priority and the gate STATUS rows it affects (bit n: Field Type, Dungeon, Weather,
       Ground Level, Structures, Area Level, Monsters, Items, Magic Portals: its parameter isn't 0xFF),
       by word id, while the gate is open (game.gate_status). */
    short gate_word_pri[480];
    unsigned short gate_word_marks[480];
    /* The player's button for each of the game's actions (saveData->assignPAD*, the game's ccPad bits):
       action, personal, chat, option, map, ok, cancel, cam_in, cam_out, cam_reset, cam_mode. */
    unsigned short pad_assign[IMOQ_UI_PAD_ACTIONS];
    /* The minimap, when the game drew one this frame: its kind (0 none, 1 town, 2 field, 3
       dungeon); a world (x, y) to the picture: u = kite_u + (x - kite_x) * scale_u, the same for v
       (it moves with Kite, who is at kite_u, kite_v); his facing; its icons; the dungeon's explored
       rooms (their centres, world x, y). */
    short map_kind, map_icon_count, map_room_count, map_top;
    float map_kite_u, map_kite_v, map_kite_pos[2], map_scale_u, map_scale_v, map_facing;
    imoq_ui_map_icon map_icons[IMOQ_UI_MAP_ICONS];
    float map_rooms[15][2];
    /* An event scene plays (ccEvent::MenuBan, puppetShow: the game's HUD is off). */
    int cutscene;
    int book; /* a Ryu Book's pages are open (game.book) */
    int hud_hidden; /* the game has its own party panels off (or fading out): an event's, a menu's (request 53) */
    /* The message window, when the game drew it this frame or the last: 1 a character's message, 2 a
       notice, 3 a yes/no question, 4 narration (words with no window; 0 none); its rectangle in
       fractions of the picture (all 0 when nothing of it was drawn). */
    short dialog_kind;
    float dialog_box[4];
    /* The field menu's open list (menu.options): its rows as drawn (the list text the menu made),
       greyed rows (bit n), the cursor's row, the window's title; count 0 when the open menu isn't a
       list of choices. */
    short opt_count, opt_selected;
    unsigned long long opt_disabled;
    char opt_title[24];
    /* A tabbed list (the party chat's: Skill Usage, Strategy, Members): its tab, how many, their
       names; the row the game marks as in force now (the Strategy in use), -1 none. */
    short opt_page, opt_pages, opt_current;
    char opt_tabs[5][24]; /* (a whole list's: each page's heading, opt_row_page's) */
    char opt_label[IMOQ_OPT_ROWS][40];
    /* A list of several pages shown as one (Kite's skill lists, 4 and 81: requests 46, 48): each row's
       page (opt_row_page, -1 when the list isn't one) and the row the tutorial wants in it (opt_want,
       -1 none). */
    signed char opt_row_page[IMOQ_OPT_ROWS];
    short opt_want;
    /* A question the open menu asks (request 61): its page's name in place of the menu's own
       ("invite": another player's party invitation, in the party menu; "reset": Options' Reset,
       both its questions; "dialogue": a server's character talks or asks; "dialogue_end",
       "party_end": the menu of one opening or closing), empty none; its words, lines split by '\n'; who asks (an invitation's
       player, the server's character). */
    char opt_page_name[16];
    char opt_question[160];
    char opt_from[32];
    struct {
        unsigned revision;
        int first, total, busy;
        char title[96], label[IMOQ_AURA_ROWS][96];
        char value[IMOQ_AURA_ROWS][96], hint[IMOQ_AURA_ROWS][128];
        signed char kind[IMOQ_AURA_ROWS], opens[IMOQ_AURA_ROWS];
    } aura;
    /* An item list (the Springs of Myst's, 41: request 56): each row's item, category << 16 | id, and
       how many; -1 for a row that isn't an item. */
    int opt_item[IMOQ_OPT_ROWS];
    short opt_item_count[IMOQ_OPT_ROWS];
    /* Kite's key items, as the Key Items page lists them (menu.cpp ImportantItemMenu: its pages in
       order): the item (category 15), its page, how many, whether the page would let him use it now. */
    short key_item_count;
    struct {
        short id, page, count, usable, acquired;
    } key_items[96];
    /* The options (IMOQ_OPT_*), when a save is loaded (options_valid). */
    short options_valid;
    short options[IMOQ_OPT_COUNT];
    /* The Member Address list (game.members: the Party menu's Add lists them): each cast member Kite
       has met, their class and level, in the party now, would come now (CanCall). */
    short member_count;
    struct {
        short id, job, level, in_party, available;
        char name[24];
    } members[IMOQ_UI_MEMBERS];
    /* The game's Personal menu could open now (gamectrl.cpp's checks for its button, out of battle):
       the Personal actions run without it (request 27). */
    short personal_ready;
    /* The Personal menu's Gate Out and Log Out could be done here now (menu.cpp PC_UiGateOutCheck). */
    short gate_out_ok, log_out_ok;
    /* The Area Info page (game.area_info) for a field or dungeon: its three keywords (their ids,
       texts, priorities and the gate STATUS rows each affects, as gate_word_pri/marks), the Battle
       Level, the Element (0 Earth .. 5 Darkness). area_info_valid 0 in a town. */
    short area_info_valid, area_battle_level, area_element;
    short area_word_ids[3], area_word_pri[3];
    unsigned short area_word_marks[3];
    char area_words[3][24];
    /* The message window's words (game.dialog, request 37), with dialog_kind: the speaker's name (a
       character's message), its text lines in UTF-8, whole (full) and as typed so far (text); a
       question's two choices and the cursor (0 or 1); waiting: the page is done, waiting for OK. */
    short dialog_lines, dialog_choices, dialog_select, dialog_waiting, dialog_alpha, dialog_closing;
    char dialog_speaker[40];
    char dialog_full[4][160];
    char dialog_text[4][160];
    char dialog_choice[2][80];
    /* Storage (game.storage, request 36): what's kept in it, while its menu is open (storage_open);
       IMOQ_UI_STORAGE slots, 99 of each. */
    short storage_open, storage_count;
    imoq_ui_item storage[IMOQ_UI_STORAGE];
    /* Saving (game.saves, request 36): the save screen's twelve files on the chosen card, while its
       file list is up (saves_ready); each file's level, playtime (frames), name, and whether it's
       used, cleared (a volume's end) or a parody (the game's colours). */
    short saves_ready, saves_card;
    struct {
        short used, level, cleared, parody;
        int playtime;
        char name[24];
    } saves[12];
    /* A full bag at a box (game.box, request 36): the find, while the game asks what to throw away
       for it (box_open). */
    short box_open, box_category, box_id;
    char box_name[40];
    /* The speech bubbles up now (game.bubbles, request 39: ccChat's open slots): the speaker's key
       and name, the line (UTF-8), the frames left; serial: which opening it is (a new one each
       time a bubble opens, for on("bubble")). */
    short bubble_count;
    imoq_ui_bubble bubbles[4];
    /* A tutorial (menus 75-85, request 36.9): what its step waits for: 1 a button (tutorial_button:
       0 Personal, 1 chat, 2 action, 3 OK), 2 a row (tutorial_row, on tutorial_page) and OK; 0 it's
       talking or waiting (its words are game.dialog). */
    short tutorial_step, tutorial_button, tutorial_row, tutorial_page;
    short tutorial_word; /* the gate lesson's word, 1-3, 4 once all are picked; 0 elsewhere */
    /* The new game's registration screen (game.name_entry, request 43), when it ran this frame or
       the last: its stage (1 a message, 2 typing, 3 Proceed?, 0 between), the message is done,
       the name being typed (1 user, 2 character), YES/NO (1, 2), each name's longest, its message
       lines (UTF-8), the two names. */
    short name_open, name_stage, name_waiting, name_field, name_selected, name_max_user, name_max_char, name_lines;
    char name_msg[3][64];
    char name_user[24], name_char[24];
    /* The Grunty being fed (game.grunty, request 36.5), while the feeding list waits: its key, name,
       growth (level, size, smell, crooked, cruel, iq, pure, foods eaten), the foods Kite has (key
       item ids 26-41, how many, what each does to size .. pure). grunty_open 0 otherwise. */
    /* The save screen's card choice (game.save_cards, request 41), while it asks: each slot's card
       (present, free KB, label), the cursor. save_cards_open 0 otherwise. */
    short save_cards_open, save_card_selected;
    short save_card_present[2];
    int save_card_free[2];
    char save_card_label[2][24];
    short grunty_open, grunty_food_count;
    unsigned grunty_key;
    char grunty_name[40];
    short grunty_growth[8];
    struct {
        short id, count;
        short effect[6];
        char name[40];
    } grunty_foods[16];
    /* A trade (game.trade, request 36.4): while its lists wait for a choice, stage 1 (what Kite
       wants) or 2 (what he gives); the partner; their offers (item, how many, their worth to the
       partner; a fixed trade's: the items it wants and how many); each of Kite's items' worth to
       the partner (one of it). */
    short trade_stage, trade_fixed, trade_offer_count, trade_value_count;
    unsigned trade_partner_key;
    char trade_partner[40];
    struct {
        short category, id, count;
        int worth;
        short need_category[3], need_id[3], need_count[3];
        char name[40];
    } trade_offers[16];
    struct {
        short category, id;
        int worth;
    } trade_values[40];
} imoq_ui_state;

/* The quest log (game.quests): port/game/quests.cpp works it out from the event scripts, a few times
   a second while a mod reads it. */
enum { /* a task's kind (ui_mods_game.cpp kTaskKinds) */
    IMOQ_TASK_MAIL, IMOQ_TASK_BOARD, IMOQ_TASK_NEWS, IMOQ_TASK_DESKTOP, IMOQ_TASK_LOGIN, IMOQ_TASK_TOWN,
    IMOQ_TASK_FIELD, IMOQ_TASK_DUNGEON, IMOQ_TASK_SEARCH, IMOQ_TASK_TALK, IMOQ_TASK_GATE, IMOQ_TASK_PARTY,
    IMOQ_TASK_ITEM, IMOQ_TASK_FIGHT,
};
typedef struct imoq_ui_quest_task {
    short kind, done;
    short known;     /* field, dungeon, gate: Kite knows its keywords (else words is empty) */
    short server;    /* the server (town, field, dungeon, gate), else -1 */
    short id;        /* the cast member (party, talk to one), else -1 */
    short count;     /* item: how many */
    char name[64];   /* the mail's or post's subject, the town, the character, the item */
    char from[32];   /* mail: who from */
    char words[3][24];
    char text[224];  /* the task in a sentence, in the player's language */
} imoq_ui_quest_task;
typedef struct imoq_ui_quest {
    short id, side, volume, task_count;
    char title[64];
    imoq_ui_quest_task tasks[IMOQ_UI_QUEST_TASKS];
} imoq_ui_quest;
typedef struct imoq_ui_quests {
    int valid; /* a character is loaded */
    int open_count, done_count;
    imoq_ui_quest open[32];
    struct {
        short id, side, volume;
        char title[64];
    } done[256];
} imoq_ui_quests;
int imoq_ui_quests_wanted(void);                      /* the game: a mod read it within a second */
void imoq_ui_quests_set(const imoq_ui_quests* q);     /* the game's */
int imoq_ui_quests_get(imoq_ui_quests* out);          /* the host's: asks for it, and 1 with the latest */

/* The town's traders (game.town_traders): the wandering player characters the game drew for this
   visit, in view or not, and what each offers now. Filled like the quest log. */
#define IMOQ_UI_TRADERS 16
typedef struct imoq_ui_trader {
    short id;         /* its npcTbl entry (30-79, 120, 121, 180-183) */
    short in_view;    /* near enough to be shown */
    short fixed;      /* a fixed trade: each offer wants certain items */
    short offer_count;
    unsigned key;     /* 0 while it's nowhere yet (pos and distance unset): it walks in when Kite is near */
    float pos[3], distance;
    char name[40];
    struct {
        short category, id, count, affordable;
        int worth;
        short need_category[3], need_id[3], need_count[3];
        char name[40], need_name[3][40];
    } offers[16];
} imoq_ui_trader;
typedef struct imoq_ui_traders {
    int valid; /* a character is loaded */
    int count; /* 0 outside the towns */
    imoq_ui_trader list[IMOQ_UI_TRADERS];
} imoq_ui_traders;
int imoq_ui_traders_wanted(void);
void imoq_ui_traders_set(const imoq_ui_traders* t);
int imoq_ui_traders_get(imoq_ui_traders* out);

#ifdef __cplusplus
}
#endif

#endif
