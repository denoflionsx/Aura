// The game's HUD parts UI mods can hide (docs/ui-mods.md, milestone 4: hud.hide): the game asks
// before it draws each (port/ps2/ui_state.cpp keeps which, as the host's mods asked). C++98: game
// code includes it.
#ifndef PC_HUD_H
#define PC_HUD_H

enum {
    PC_HUD_PARTY_PANELS = 0, // the party's face, HP and SP panels (menu.cpp, ccMenuCtrl::Disp)
    PC_HUD_CONDITIONS = 1,   // their condition icons
    PC_HUD_TARGET = 2,       // the target's name and HP panel
    PC_HUD_MINIMAP = 3,      // the map in the top right corner (worldman->mapLayer) and the icons over it
    PC_HUD_DAMAGE = 4,       // damage numbers and their words (MISS ...) over characters
    PC_HUD_ENEMY_BARS = 5,   // the HP gauges (and Protect Break's) over the enemies on screen
    PC_HUD_HOTBAR = 6,       // the online branch's old hotbar, retired: nothing draws it now (kept: the parts are numbered)
    PC_HUD_LEVEL_UP = 7,     // the LEVEL UP text over a character who gains a level (effect.cpp, effLevelUp)
    PC_HUD_ELEMENTAL_HIT = 8, // the Elemental Hit popup over an enemy hit on its element (effect.cpp, effAttributeCritical)
    PC_HUD_PICKUP_TOAST = 9, // the online branch's quick pickup toasts (port/host/pickup_toast.cpp; nothing elsewhere)
    PC_HUD_MAP_ARROW = 10,   // Kite's arrow on the minimap (towns, fields, dungeons): off the screen and the map picture
    PC_HUD_CRITICAL_HIT = 11, // the CRITICAL text over a character struck by a critical hit (particle.cpp, ccParticleCritical: effect 151)
    PC_HUD_MESSAGE_WINDOW = 12, // the message window (message.cpp, ccMessage::Disp): its box, text and cursors; it still runs
    PC_HUD_SPEECH_BUBBLES = 13, // the speech bubbles over characters' heads (message.cpp, ccChatMsg::Disp); they still come and go
    PC_HUD_NAME_ENTRY = 14, // the new game's registration screen (NameEntry.cpp): its windows, grid and text; it still runs
    PC_HUD_CONDITION_EFFECTS = 15, // the effects drawn on characters while a condition or a stat change lasts
                                   // (common.cpp, ccChar::DispConditionEffect: Ap Vorma's shields ...); still on
    PC_HUD_PARTY_CONDITION_EFFECTS = 16, // the same, on the party only
    PC_HUD_NPC_NAMES = 17, // the name plate of a person Kite targets (the target panel, for the people game.npcs
                           // lists) and the Springs of Myst's Monsieur's (menu.cpp FountainMenuDisp3)
    PC_HUD_CONDITION_GLOW = 18, // the tint a condition gives a character (poison's purple, paralysis' ...: ccChar::Draw,
                                // ccBoss::Draw by conditionNum); the conditions and their effects stay
    PC_HUD_LOOT_ROLL = 19, // the online branch's Need/Greed loot roll window (port/host/debug_overlay.cpp, draw_loot)
    PC_HUD_PLAYER_NAMES = 20, // the online branch's names over other players' heads, in the party or not
                              // (net_presence.cpp, draw_tag; request 63)
    PC_HUD_AUTO_ATTACK = 21,
    PC_HUD_MAIL_NOTICE = 22,
    PC_HUD_PARTS = 23
};

extern "C" int imoq_hud_hidden(int part);

// One kind of those effects hidden (hud.hide_effect, request 55): the kind is the game's own number
// for it (ccChar::conditionNum, 0-35: 0 poison ... 22 haste, 23-34 raises; names in
// port/host/ui_mods.cpp kEffectKinds); party: asked for a party member (the "party only" hides
// count too).
extern "C" int imoq_effect_hidden(int kind, int party);

// Items a UI mod locked (menu.protect): the game's menus won't sell, discard, throw away, throw in,
// trade or give them (menu.cpp: PC_ItemRefused). By the item's category and id.
extern "C" int imoq_item_protected(int category, int id);

#endif
