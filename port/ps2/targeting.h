/* Target lock requests, host to game (port/game/targeting.cpp). Callable from any thread. */
#ifndef IMOQ_TARGETING_H
#define IMOQ_TARGETING_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    IMOQ_TARGET_NEXT = 1,  /* Tab: lock the nearest enemy, then the next one out */
    IMOQ_TARGET_PREV = 2,  /* Shift+Tab: back */
    IMOQ_TARGET_CLEAR = 3, /* Esc: the game picks again */
    IMOQ_TARGET_PARTY_NEXT,
    IMOQ_TARGET_PARTY_PREV,
    IMOQ_TARGET_PARTY_CLEAR
};

/* Game: whether targeting works now (field or dungeon, no menu); requests are dropped otherwise. */
void imoq_target_set_active(int active);
int imoq_target_active(void);

/* A combat lock or a controller heal target can be canceled. */
void imoq_target_publish(int locked, int party_index);
int imoq_target_locked(void);
int imoq_target_party_index(void); /* 0 is Kite, -1 for no override */

/* Keys (IMOQ_TARGET_*); take: 0 when none. */
void imoq_target_request(int r);
int imoq_target_take(void);
/* input.target: the character with this imoq_ui_key; take: 0 when none. */
void imoq_target_key(unsigned key);
unsigned imoq_target_key_take(void);
/* input.hover_target: lapses 0.1 s after the last call; get: 0 when none. */
void imoq_target_hover(unsigned key);
unsigned imoq_target_hover_get(void);

#ifdef __cplusplus
}
#endif

#endif
