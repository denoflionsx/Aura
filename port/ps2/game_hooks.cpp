// The game's hooks, as registered (game_hooks.h), and the runtime's names for them: each calls
// the hook, or does without (no game, or a game without that hook).
#include "ps2/game_hooks.h"

#include "ps2/kernel.h"
#include "ps2/memory.h"

#if defined(_WIN32)
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {

const imoq_game_hooks* g_game;

} // namespace

extern "C" {

void imoq_set_game(const imoq_game_hooks* hooks)
{
    g_game = hooks;
}

int imoq_ee_current_thread(void)
{
    return ps2::kernel_current_thread();
}

int imoq_host_alloc_forced(void)
{
    return ps2::host_alloc_forced() ? 1 : 0;
}

int imoq_host_pid(void)
{
#if defined(_WIN32)
    return _getpid();
#else
    return static_cast<int>(getpid());
#endif
}

#define HOOK(name) (g_game && g_game->name)

void imoq_party_poll()
{
    if (HOOK(party_poll)) {
        g_game->party_poll();
    }
}

void imoq_appearance_poll()
{
    if (HOOK(appearance_poll)) {
        g_game->appearance_poll();
    }
}

void imoq_drain_poll()
{
    if (HOOK(drain_poll)) {
        g_game->drain_poll();
    }
}

void imoq_randomizer_poll()
{
    if (HOOK(randomizer_poll)) {
        g_game->randomizer_poll();
    }
}

void imoq_debug_items_poll()
{
    if (HOOK(debug_items_poll)) {
        g_game->debug_items_poll();
    }
}

void imoq_infection_poll()
{
    if (HOOK(infection_poll)) {
        g_game->infection_poll();
    }
}

int imoq_infection_there()
{
    return HOOK(infection_memory) ? 1 : 0;
}

unsigned char* imoq_infection_memory(unsigned int va, unsigned int n, bool write)
{
    return g_game->infection_memory(va, n, write);
}

void imoq_body_change(int id)
{
    if (HOOK(body_change)) {
        g_game->body_change(id);
    }
}

int imoq_body_change_pending()
{
    return HOOK(body_change_pending) ? g_game->body_change_pending() : -1;
}

void imoq_look_set(const int* look)
{
    if (HOOK(look_set)) {
        g_game->look_set(look);
    }
}

void imoq_look_get(int* look)
{
    if (HOOK(look_get)) {
        g_game->look_get(look);
        return;
    }
    for (int i = 0; i < 9; i++) { // no look: as it comes (each group's hue 0, saturation and value 100)
        look[i] = i % 3 ? 100 : 0;
    }
    look[9] = 0;
}

void imoq_body_set(int id)
{
    if (HOOK(body_set)) {
        g_game->body_set(id);
    }
}

int imoq_body_active()
{
    return HOOK(body_active) ? g_game->body_active() : 0;
}

int imoq_coop_status(const char** name, unsigned* seq)
{
    return HOOK(coop_status) ? g_game->coop_status(name, seq) : 0;
}

int imoq_party_info(int n, int* state)
{
    return HOOK(party_info) ? g_game->party_info(n, state) : 0;
}

void imoq_party_request(int n, int on)
{
    if (HOOK(party_request)) {
        g_game->party_request(n, on);
    }
}

int imoq_save_snapshot(void* data, int capacity, void* info_out)
{
    return HOOK(save_snapshot) ? g_game->save_snapshot(data, capacity, info_out) : -1;
}

int imoq_save_info_size()
{
    return HOOK(save_info_size) ? g_game->save_info_size() : 0;
}

int imoq_save_migrate(const void* in, int in_size, void* out, int out_capacity)
{
    return HOOK(save_migrate) ? g_game->save_migrate(in, in_size, out, out_capacity) : 0;
}

void imoq_game_heap_dump()
{
    if (HOOK(heap_dump)) {
        g_game->heap_dump();
    }
}

void imoq_warp_to(int area, int floor, int room)
{
    if (HOOK(warp_to)) {
        g_game->warp_to(area, floor, room);
    }
}

void imoq_give_item(int category, int id, int count)
{
    if (HOOK(give_item)) {
        g_game->give_item(category, id, count);
    }
}

int imoq_fill_ui_state(struct imoq_ui_state* out)
{
    if (!HOOK(ui_state)) {
        return 0;
    }
    g_game->ui_state(out);
    return 1;
}

int imoq_fill_presence(struct imoq_presence* out)
{
    if (!HOOK(presence)) {
        return 0;
    }
    g_game->presence(out);
    return 1;
}

int imoq_warp_info(int* here, int* points, int max, int* busy)
{
    if (HOOK(warp_info)) {
        return g_game->warp_info(here, points, max, busy);
    }
    here[0] = here[1] = here[2] = here[3] = -1;
    *busy = 0;
    return 0;
}

int imoq_scene_report(char* buf, int size)
{
    if (HOOK(scene_report)) {
        return g_game->scene_report(buf, size);
    }
    if (size > 0) {
        buf[0] = 0;
    }
    return 0;
}

} // extern "C"
