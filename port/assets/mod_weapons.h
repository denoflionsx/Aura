#pragma once
// A weapon a mod adds (port/assets/mod_weapons.cpp: weapons.json), for the game's side
// (port/game/weapons.cpp). Plain data: the two sides are built apart.

enum { IMOQ_ADDED_WEAPON_FIRST = 1000 }; // the first number an added weapon can have, past the game's own

struct imoq_mod_weapon {
    char key[32];       // its "id" in weapons.json
    char name[17];
    char file[24];      // its model's file under equip/; "" when that can't be used
    char text[31];      // the middle line of its description
    char skills[3][32]; // skills it gives, by name or number; "" none
    int id;             // IMOQ_ADDED_WEAPON_FIRST and up
    int cls;            // 0-5: the class that uses it
    int level, price;
    int glow;           // auraSW: -1 none, 0 plain, 2-7 Earth to Darkness
    int shops;          // bit s: sold in server s's weapon shop
    short stats[16];    // as the menus show them (the game keeps ten times that)
    short effects[5];
};

extern "C" int imoq_mod_weapon_count(void); // -1 before the mods are read
extern "C" int imoq_mod_weapon_get(int i, imoq_mod_weapon* out);
