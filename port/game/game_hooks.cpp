// The game's side of port/ps2/game_hooks.h: its entry point and hooks, given to the runtime in one
// call (the name a game library would export).
#include "../ps2/game_hooks.h"

int ps2_game_main(); // IMOQ_Decomp's system/main.cpp (main, renamed by CMakeLists.txt)

void game_party_poll();      // debug_party.cpp
int game_coop_status(const char** name, unsigned* seq); // coop.cpp
int game_party_info(int n, int* state); // debug_party.cpp
void game_party_request(int n, int on);
int game_save_snapshot(void* data, int capacity, void* info_out); // debug_save.cpp
int game_save_info_size();
int game_save_migrate(const void* in, int in_size, void* out, int out_capacity);
void game_heap_dump(const unsigned long long* registers, int count); // heap_debug.cpp
void game_drain_poll();
void game_debug_items_poll();
void game_warp_to(int area, int floor, int room); // debug_tools.cpp
int game_warp_info(int* here, int* points, int max, int* busy);
void game_give_item(int category, int id, int count);
int game_scene_report(char* buf, int size); // scene_report.cpp
void game_ui_state(struct imoq_ui_state* out); // ui_state.cpp
void game_presence(struct imoq_presence* out); // presence.cpp

extern "C" void imoq_game_register(imoq_game_hooks* h)
{
    h->name = "Aura";
    h->game_main = ps2_game_main;
    h->party_poll = game_party_poll;
    h->coop_status = game_coop_status;
    h->party_info = game_party_info;
    h->party_request = game_party_request;
    h->save_snapshot = game_save_snapshot;
    h->save_info_size = game_save_info_size;
    h->save_migrate = game_save_migrate;
    h->heap_dump = game_heap_dump;
    h->drain_poll = game_drain_poll;
    h->debug_items_poll = game_debug_items_poll;
    h->warp_to = game_warp_to;
    h->warp_info = game_warp_info;
    h->give_item = game_give_item;
    h->scene_report = game_scene_report;
    h->ui_state = game_ui_state;
    h->presence = game_presence;
}
