/* Auto-attack (port/game/auto_attack.cpp), between the host and the game. While it's
   on, or the player holds Action down, the game presses Action for Kite, as a player mashing it would, whenever he is in a fight,
   free, and his target is a live enemy within a normal attack's reach. Callable from any thread. */
#ifndef IMOQ_AUTO_ATTACK_H
#define IMOQ_AUTO_ATTACK_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    IMOQ_AUTO_ATTACK_OFF = 0,
    IMOQ_AUTO_ATTACK_ON = 1,
    IMOQ_AUTO_ATTACK_TOGGLE = 2
};

/* Host: the R key, the touch screen's AUTO or a UI mod (input.auto_attack) asks for one of the above. */
void imoq_auto_attack_request(int what);
/* Game: the next request, or -1 when none. */
int imoq_auto_attack_take(void);

/* Game, each frame: whether it's on and whether it presses this frame's checks (swinging); scene:
   whether a scene runs at all (game.auto_attack is nil without one). */
void imoq_auto_attack_publish(int scene, int on, int swinging);
/* Host: what the game last published (0 or 1 each). */
int imoq_auto_attack_scene(void);
int imoq_auto_attack_on(void);
int imoq_auto_attack_swinging(void);

/* The Aura Settings row (port/host/desktop_options.cpp, Game page): whether holding Action down
   keeps attacking and the R key and AUTO work. Off by default; a UI mod's input.auto_attack works either way. */
int imoq_auto_attack_enabled(void);

#ifdef __cplusplus
}
#endif

#endif
