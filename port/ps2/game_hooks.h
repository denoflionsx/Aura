/* What the runtime and host need from the game: its entry point and the hooks they call into it
   (polls each frame, the overlay's body and look controls, the debug save). The game fills a table
   of them in one call, imoq_game_register: the only name the runtime takes from the game (a game
   library would export just that), with no game at all (the self test) every hook is optional.

   The runtime's own imoq_* functions for these (game_hooks.cpp) call the registered hook, or do
   what the game would do without one. */
#ifndef IMOQ_GAME_HOOKS_H
#define IMOQ_GAME_HOOKS_H

#ifdef __cplusplus
extern "C" {
#endif

#define IMOQ_GAME_HOOKS_VERSION 1

typedef struct imoq_game_hooks {
    unsigned int version;               /* IMOQ_GAME_HOOKS_VERSION, set by the runtime */
    const char* name;                   /* for logs */
    int (*game_main)(void);             /* the EE program's main (port/main.cpp boots it) */
    /* port/ps2/libgraph.cpp, each buffer swap on the game thread */
    void (*party_poll)(void);
    void (*appearance_poll)(void);
    void (*drain_poll)(void);
    void (*debug_items_poll)(void);
    /* port/host/debug_overlay.cpp */
    void (*body_change)(int id);
    int (*body_change_pending)(void);
    void (*look_set)(const int* look);
    void (*look_get)(int* look);
    void (*body_set)(int id);
    int (*body_active)(void);
    int (*coop_status)(const char** name, unsigned* seq);
    int (*party_info)(int n, int* state);
    void (*party_request)(int n, int on);
    /* port/ps2/libmc.cpp: the debug save */
    int (*save_snapshot)(void* data, int capacity, void* info_out);
    int (*save_info_size)(void);
    /* ... a save in this build's in-memory layout (what modern builds wrote before saves kept the
       PS2's) rewritten in the file's layout: out's size, or 0 if in isn't one */
    int (*save_migrate)(const void* in, int in_size, void* out, int out_capacity);
    /* port/crash.cpp: the game heap's report when the program crashes */
    void (*heap_dump)(void);
    /* port/host/debug_overlay.cpp: the debug warp (the ` menu) */
    void (*warp_to)(int area, int floor, int room);
    int (*warp_info)(int* here, int* points, int max, int* busy);
    void (*give_item)(int category, int id, int count);
    /* port/host/debug_overlay.cpp: the performance report's scene (where Kite is, the party, the
       loaded files) as text into buf; its length */
    int (*scene_report)(char* buf, int size);
    /* port/ps2/ui_state.cpp, each buffer swap while UI mods draw: the snapshot they read */
    void (*ui_state)(struct imoq_ui_state* out);
} imoq_game_hooks;

/* The game's (port/game/game_hooks.cpp) or the self test's: fills in its hooks. */
void imoq_game_register(imoq_game_hooks* hooks);

/* What the game asks of the runtime in C (its allocator, port/game/allocator.cpp): the EE thread
   running now (-1: not an EE thread), EE RAM, and whether host allocation is forced
   (ps2::HostAllocScope). The rest goes through the PS2 SDK's own functions and the port's other C
   bridges (port/net/presence.h, port/ps2/actions.h). */
int imoq_ee_current_thread(void);
unsigned char* imoq_ee_ram(void);
unsigned int imoq_ee_ram_size(void); /* its size in bytes (ps2::ee_ram_size) */
int imoq_host_alloc_forced(void);

/* port/main.cpp, at startup: the game's hooks, as registered; then the runtime uses them. */
void imoq_set_game(const imoq_game_hooks* hooks);

/* The runtime's names for the hooks (game_hooks.cpp), as its callers use them. */
void imoq_party_poll(void);
void imoq_appearance_poll(void);
void imoq_drain_poll(void);
void imoq_debug_items_poll(void);
void imoq_body_change(int id);
int imoq_body_change_pending(void);
void imoq_look_set(const int* look);
void imoq_look_get(int* look);
void imoq_body_set(int id);
int imoq_body_active(void);
int imoq_coop_status(const char** name, unsigned* seq);
int imoq_party_info(int n, int* state);
void imoq_party_request(int n, int on);
int imoq_save_snapshot(void* data, int capacity, void* info_out);
int imoq_save_info_size(void);
int imoq_save_migrate(const void* in, int in_size, void* out, int out_capacity);
void imoq_game_heap_dump(void);
void imoq_warp_to(int area, int floor, int room);
int imoq_warp_info(int* here, int* points, int max, int* busy);
void imoq_give_item(int category, int id, int count);
int imoq_scene_report(char* buf, int size);
int imoq_fill_ui_state(struct imoq_ui_state* out); /* 0 without the hook */

#ifdef __cplusplus
}
#endif

#endif
