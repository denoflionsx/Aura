# Mods and online play

Players in an online session must agree on everything the game shares or replays from its own data. They may differ in what each one only sees or hears. Aura sorts every file a mod changes into one of four kinds, and compares only the shared ones.

## What's shared and what isn't

| Kind | What's in it | Online |
|---|---|---|
| **Shared** | The world (fields, dungeons, towns, their objects and people, the Chaos Gate's keywords), the story (events, cutscenes), the gameplay tables (enemies, bosses, skills, items, equipment, levels, shops, drops, trade rates, characters' data), and anything not known to be personal. | Must match: everyone in the session needs the same shared mods, in the same order. |
| **Visual** | Characters (`pc`, `spc`), equipment's models (`equip`), effects (`effect`). | Each player sees their own. Your character's body and voice reach the others as a shared look (below). |
| **Personal** | The interface (`desktop`, `menu`, `toppage`), voices, sound banks, movies, the English font sheets, the wording (dialogue, menus, mail and board text), translations (`LANG/`), [[Texture_packs|texture packs]], [[UI_mods|UI mods]]. | Yours alone. No one else needs them. |
| **Ignored** | Files the game doesn't read, such as a mod's readme. | Not compared. |

## The content fingerprint

The game makes a fingerprint of the base data and every shared file of the mods, in load order. Joining a session sends it, and the host refuses a different one, naming both sides' shared mods ("different game data: mods the host plays with: …; yours: …"). The Online window (F4) says when a session's mods differ from yours.

## Getting a server's mods

If you join a server or a hosted game that plays with other mods, Aura can get them from it. It shows their names and size and asks first. After the download it starts again with them and joins.

- They're used only for that session. The next time you start Aura, your own mods are back. After you leave the server and log out, **Restart now** brings them back at once.
- Your UI mods, texture packs and looks stay on. Your own mods that change shared files are left out meanwhile.
- A server can't send UI mods, sounds, movies or programs.
- Joining the same server again needs no new download, unless its mods changed.

> **Warning** Only take mods from servers you trust.

A server can turn this off, and some mods can't be sent. The browser version can't take mods. You then need to add the mods yourself ([[Mod_folders]]).

Mods load when the game starts, so a session's mods never change while it runs.

Whatever arrives from other players is also checked against your own game's tables. An item, enemy, body or class index that's out of range is refused or replaced, never used.

## Shared looks

The players in a session see each other's custom looks. Your game offers what your mods make of your own character: the body's model, textures and palettes, and that body's voice. The others rebuild the look for your character alone: your town avatar, your party member, and the lines it says when it uses skills.

- `--looks on` (the default), `send`, `receive` or `off`.
- The Online window (F4) shows each player's look and its state, and what yours gives the others, or why it can't.

### What a look may hold

A look is a recipe rebuilt on the receiver's own game data, never a file that's run or written to disk:

- **Body edits.** Models, textures and palettes replaced, each held to the shape of what it replaces. Everything else is the receiver's own.
- **Whole models.** New meshes, materials and textures of their own, checked against everything the game's loader trusts: names defined, every part on one skeleton of at most 64 bones, at most four weights a vertex, textures of 8 to 512 pixels a side, motions only of the kinds the game reads.
- **New bodies** go as a look of the body they stand in for, so players without the mod still see them ([[New_bodies]]).
- **New weapons** aren't looks. They come with the server's mods, above ([[New_weapons]]).
- **Voices.** Parts of a voice bank replaced. The bank stays the same size as the game's.

A mod that changes more than that (its own skeleton, added motions) works on your screen, but isn't shared. Your log and the Online window say so.

### Limits

- One body look and your voice (its Japanese and English banks) at most.
- A body look up to 2 MB and a voice look up to 24 MB, compressed.
- 64 MB per player, 256 MB kept in all.

Looks are sent in small chunks, so the session's other messages never wait long behind them.

## Not shared yet

Weapons' looks (`equip`), effects, battle cries (sound banks), and the party panel's and mail's portraits.

## In the browser player

The browser player plays online too, joining a server by its address. The same rules apply: its game data and shared mods must match the server's. See [[Browser_player_mods#Playing online]].

## See also

- [[Mod_folders]]
- [[New_bodies]]
- [[New_weapons]]
- [[UI_mods#online|UI mods online]]
