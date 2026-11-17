// The game's hooks, as registered (game_hooks.h), and the runtime's names for them: each calls
// the hook, or does without (no game, or a game without that hook).
#include "ps2/game_hooks.h"

#include "ps2/kernel.h"
#include "ps2/memory.h"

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

unsigned char* imoq_ee_ram(void)
{
    return ps2::ee_ram();
}

int imoq_host_alloc_forced(void)
{
    return ps2::host_alloc_forced() ? 1 : 0;
}

#define HOOK(name) (g_game && g_game->name)

void imoq_party_poll()
{
    if (HOOK(party_poll)) {
        g_game->party_poll();
    }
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

int imoq_warp_info(int* here, int* points, int max, int* busy)
{
    if (HOOK(warp_info)) {
        return g_game->warp_info(here, points, max, busy);
    }
    here[0] = here[1] = here[2] = here[3] = -1;
    *busy = 0;
    return 0;
}

} // extern "C"
