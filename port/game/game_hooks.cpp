// The game's side of port/ps2/game_hooks.h: its entry point and hooks, given to the runtime in one
// call (the name a game library would export).
#include "../ps2/game_hooks.h"

int ps2_game_main(); // IMOQ_Decomp's system/main.cpp (main, renamed by CMakeLists.txt)

void game_party_poll();      // debug_party.cpp
void game_appearance_poll(); // appearance.cpp
void game_drain_poll();      // debug_drain.cpp
void game_debug_items_poll(); // debug_items.cpp
void game_randomizer_poll(); // randomizer.cpp
void game_body_change(int id); // body.cpp
int game_body_change_pending();
void game_look_set(const int* look); // appearance.cpp
void game_look_get(int* look);
void game_body_set(int id); // body.cpp
int game_body_active();
int game_coop_status(const char** name, unsigned* seq); // coop.cpp
int game_party_info(int n, int* state); // debug_party.cpp
void game_party_request(int n, int on);
int game_save_snapshot(void* data, int capacity, void* info_out); // debug_save.cpp
int game_save_info_size();
int game_save_migrate(const void* in, int in_size, void* out, int out_capacity);
void game_heap_dump(); // heap_debug.cpp
void game_warp_to(int area, int floor, int room); // debug_tools.cpp
int game_warp_info(int* here, int* points, int max, int* busy);
void game_give_item(int category, int id, int count);
int game_scene_report(char* buf, int size); // scene_report.cpp
void game_ui_state(struct imoq_ui_state* out); // ui_state.cpp
void game_presence(struct imoq_presence* out); // presence.cpp
void game_infection_poll(); // infection_ap.cpp
unsigned char* game_infection_memory(unsigned int va, unsigned int n, bool write);

extern "C" void imoq_game_register(imoq_game_hooks* h)
{
    h->name = "Aura";
    h->game_main = ps2_game_main;
    h->party_poll = game_party_poll;
    h->appearance_poll = game_appearance_poll;
    h->drain_poll = game_drain_poll;
    h->debug_items_poll = game_debug_items_poll;
    h->randomizer_poll = game_randomizer_poll;
    h->body_change = game_body_change;
    h->body_change_pending = game_body_change_pending;
    h->look_set = game_look_set;
    h->look_get = game_look_get;
    h->body_set = game_body_set;
    h->body_active = game_body_active;
    h->coop_status = game_coop_status;
    h->party_info = game_party_info;
    h->party_request = game_party_request;
    h->save_snapshot = game_save_snapshot;
    h->save_info_size = game_save_info_size;
    h->save_migrate = game_save_migrate;
    h->heap_dump = game_heap_dump;
    h->warp_to = game_warp_to;
    h->warp_info = game_warp_info;
    h->give_item = game_give_item;
    h->scene_report = game_scene_report;
    h->ui_state = game_ui_state;
    h->presence = game_presence;
    h->infection_poll = game_infection_poll;
    h->infection_memory = game_infection_memory;
}
