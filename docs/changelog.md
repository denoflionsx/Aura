# Aura changelog

The game shows this file on the desktop's board, as the thread "Aura changelog": each `##`
section is a post (a long one continues in the next), newest first, headed by the day its changes
were made (YYYY-MM-DD: add to today's section, or start one; never "Latest"). Its posts show as new again
after every update. Keep lines short and plain: the board shows 38 characters a line, and `#`
can't be shown (it starts the game's colour codes). A post holds 24 of those lines; keep a day to one
post, two at most: fold a change into the line it belongs with, say what changed, matter-of-factly,
and leave reasons, instructions and details to the docs and the commit.

## 2027-01-02
- Added: Aero 1.4.9 lists what each status icon means, under Personal, Status icons.
- Fixed: Aero 1.4.9 tells Slow from Haste, and its countdowns show real seconds, not half. Effects from gear no longer keep its frames from fading.
- Fixed: with UI mods, the status icons of a party member in another room blinked and moved the frames below. Effects from another player's gear could also be missing.
- Fixed: Aero 1.4.9, Aether 1.2.5 and Obsidian 1.2.9 showed effects from gear, such as No Damage, with seconds left.

## 2027-01-01
- Fixed: on servers, others didn't see a change of body or colours, so a player in Elk's body wasn't counted as Elk at the Chaos Gate.
- Fixed: a player could be invited to a party already full with the game's own characters.
- Fixed: Aero 1.4.8 handles /p, /s, /tell and /ch, tags staff in chat and keeps refused messages for editing. Right-click a player's line to block or report them.
- Fixed: Aero marks gear your class can't wear in Items, Equipment and search.
- Fixed: changing body in a field crashed the game, and in a dungeon its chests and portals were gone.
- Fixed: on servers, a field visited again after a while sometimes had no portals or enemies.
- Fixed: items and spells could be wasted on a party member in another room.
- Fixed: the camera could stay at the pen after feeding a grunty.
- Fixed: with another body or class, the swing that breaks a box was cut short. The box now breaks when the blow lands.
- Fixed: the on-screen keyboard couldn't type into sliders, such as the levels in Aero's Chaos Gate, after the first time.
- Fixed: Obsidian 1.2.8 and Aether 1.2.4 mark armor too heavy for your class instead of offering it.
- Fixed: an error in Aether's notice about shortcuts the crossbar moved.

## 2026-12-31
- Fixed: board posts written before entering The World were signed Player.
- Fixed: on servers, a party member at another point of the story couldn't move back in town after some story scenes.
- Fixed: on servers, chests from portals on raised dungeon floors were under the floor.
- Fixed: on servers, condition tarots such as The Hanged Man sometimes did nothing to an enemy.
- Fixed: a player who joined a party in a field or dungeon wasn't on the party list until the next town.
- Fixed: the loot window didn't get R3 with Aero's First Person on it, and stayed at 0s after leaving mid-roll.
- New: the board and the mailbox each have a Story tab and a Players tab. This changelog is under Players.
- New: write posts and mail on the board and in the mailbox themselves, with New thread, New mail or Reply. F8 and F6 still work anywhere.
- New: a screen keyboard there for controllers and phones.
- New: Aero 1.4.6 lists online players under Party to invite, trade with or remove.
- Changed: a trade request now says the other player is still choosing items.

## 2026-12-29
- Fixed: on some phones, a UI mod's map was scrambled with MSAA on.
- Fixed: targeting and hotbar messages showed twice with some UI mods.
- Fixed: party members sometimes stood still in dungeons.
- Fixed: battle music kept playing and stacked in some fields.
- Fixed: Mage's Souls and stat books couldn't be used with some UI mods.
- New: Targeting messages on or off (Aura Settings, Controls).

## 2026-12-28
- Fixed: a player with Kite's own body never showed in the party: no HP or SP, and no healing or trading with them.
- Fixed: on servers, a story Data Bug fight you lost or left counted as won when you came back, with no fight and no Virus Core. It now plays again.
- Fixed: in single player, using an item or skill from Aero's Personal menu did nothing.

## 2026-12-27
- Fixed: the dungeon vanished for a moment while a Fairy's Orb, used without a menu, mapped it.
- Online, menus no longer stop the world: Personal, Party and Start's options in towns, fields and dungeons. Kite stands still while one is open.
- Fixed: online, the screen stayed black after inviting an NPC, and Ryu Books flickered and hid their scene.
- Online, disarming or springing a trapped chest no longer stops the game.
- Fixed: a Fortune Wire pressed fast used two on one chest, and crashed if another player got to the chest first.
- Fixed: crashes in Data Drain, as two members joined, after a cutscene or Ryu Book, and entering a goblin hunt.
- UI mods: shortcuts can be on L1 and R1, or all four. Key items take one click in Obsidian and Aero.
- Fixed: after a disconnect, autosave said the character can't be saved. Saving in town still keeps a card copy.
- Online, more messages are in the chat instead of a box: traps, symbols, Zeit Statue times, the Fairy's Orb, stat gains and the bracelet's evolution.
- Mods: an added character can have its own portrait, and other players see it. They also see a change from an added character to the normal one. Pictures can have surface maps for Toon shading.
- Fixed: on Android, the right stick and triggers could go dead after chat.
- The holiday towns' snow has finer detail over the enhanced textures. Fixed: wrong colour in shade with modern lighting, and grass through it.
- Board posts and mail can have accents and symbols such as hearts.
- Fixed: with Illustrated models, Japanese and Korean discs showed English boss attack names and credits. Bosses and cutscenes keep their original models there.

## 2026-12-26
- New: Aura Settings replaces PC Settings. It opens from OPTION at the title, the desktop, Personal and Start.
- New: optional modern lighting, with shadows, grass and fog (Aura Settings, Graphics). Off by default.
- New: HD textures and illustrated models to download (Aura Settings, Graphics, Enhanced artwork). Windows and Linux.
- New: optional controller targeting and right stick free look (Aura Settings, Controls).
- New: Get mods in Aura Settings (Mods and interface) lists Obsidian, Aether and Aero, and adds them. So does Add to Aura on the website.
- Mods: a replaced character can follow the chosen clothes, hair and skin colours.
- Installing an update asks first.
- Phones: a name or address being typed stays above the keyboard.
- Fixed: thin gaps in the title tabs of menus.
- Fixed: Studio imports characters with 3ds Max skeletons.
- Aether 1.2.0: a bar for controllers, with sets of eight slots on L2, R2 or both. Some window shortcuts move. Settings under Crossbar.

## 2026-12-25
- Obsidian: a bar for controllers. Hold L2, R2 or both for sets of eight slots. Settings under Controller.
- Fixed: characters too dark on some Android phones.

## 2026-12-24
- New: a game you host can connect to an outside randomizer program (randomizer-api in imoq.ini; off by default).
- Fixed: the title screen kept the original logo in Japanese and Korean.

## 2026-12-23
- Fixed: pressing the action button while a Fortune Wire was in use set off the trap or gave a second item.
- Fixed: with Obsidian or Aero, Ryu Books opened behind the menu and couldn't be closed.
- First setup: names a damaged disc image, says when Aura's folder can't be written to, and accepts quoted and long paths.
- Fixed: on Linux and Android, the game crashed at startup in languages other than English.
- New: after a volume's credits, stay in it or go on to the next. A save that stayed asks again when loaded.
- Fixed: a member whose party leader was in another volume saw two Chaos Gates, and crashed on logging out.
- New: block or report a player from the chat (Obsidian's too) or the Online window. Chat, mail and the board ask you to accept terms of use once.

## 2026-12-22
- Server scripts: questions with up to 24 choices, conversations that wait for answers, item exchanges, and items by name.
- The Class Master example lists all classes on one page. New example: the Core Decompiler, who takes a Virus Core apart into two simpler ones.
- Obsidian: menus and tutorial reworked for mouse, keyboard and pad.
- New: mods can add weapons (weapons.json), in single player and online.
- New: servers send their mods to players who join without them. They are used only on that server.
- Data Drain: infection notices are chat lines on servers. Quick pickup covers drained items in single player.
- Fixed: a crash in towns after changing weapons with another player using the same one nearby.
- Fixed: party members losing story steps or scenes on servers when the leader moved on or loaded slower.
- Dungeon story scenes bring party members on the floor to the leader. Members follow into every dungeon. Catching up keeps Virus Cores.
- Fixed: story lines at the Chaos Gate not playing on servers.
- Fixed on servers: quest items staying in the bag after use, and drained items lost at a door.
- Fixed: Volume 3's cathedral scene stopping early when the area's side quests were unfinished.
- Fixed: Kyvia fights on servers stopping, with ailments that kept coming back or Kite unable to act. Ailments stay gone after a boss is beaten.
- Fixed server boss fights: crashes, stuck attack names, stray brothers.
- Fixed: on servers, Data Bugs took ten times the damage they should and could be killed by hits. They need a Data Drain, as offline.

## 2026-12-21
- New: Obsidian has a quest log (O) and a quest tracker. Mods can read quests.
- New: Obsidian lists a town's traders and their offers (N), and shows the Word List's hints. Mods can read both.
- Fixed: a crash when changing areas online with a UI mod on and other players nearby.
- Gott Statue items are rolled for on servers. Quest items go to each member on the quest.
- Hosted games run on a server. Hosting starts from a town. Servers can update themselves (update auto).
- Fixed: the ghost town's portal (SERVER2), unseen portals on dungeon floors gone back to, and stories with your own saves on servers.
- Fixed: hits on running enemies, such as the goblins, not counting on servers.
- Fixed: members stuck on a black screen or sent to another field when following the leader.
- Fixed: the screen staying dark after using a book from Obsidian.
- Fixed: mod windows leaving out some storage items, party members and portraits.
- Server scripts identify players by character name.
- Characters added by mods attack at their class's speed.
- Weapons changed by mods keep their own colours.

## 2026-12-20
- New: Android version (Android 10 and newer) with touch controls, gamepad support, online play and mods.
- New: winter decorations in towns and on some characters, December 1 to January 6, with New Year's fireworks. Setting: PC Settings, Display, Holiday decorations.
- New: Hold attack setting for auto-attack (PC Settings, Game). R still toggles it on a keyboard; L1 + R3 is removed.
- Mods window: Add a mod and Remove buttons. UI mods work from a .zip.
- Fixes for Aether (1.0.2) and imported characters.
- Servers that keep characters: saving also writes a copy to your memory card.
- Servers: virus cores, Ryu Books, Grunty food and gate hacks are kept. Recent losses are restored.
- Servers: story scenes and springs no longer remove buffs.
- Servers: cleared portals stay cleared until everyone leaves the field.
- Servers: party members in the same chapter share story progress. Others play the leader's story and get their own back after.
- Fixed: the minimap losing its place, keys not working after closing chat with Esc, wrong item descriptions, a stretched picture in tall windows, and settings not saving in folders with special characters.

## 2026-12-19
- New: French, German, Italian and Spanish, from your own European discs (PC Settings, Game, Language).
- New: Discord status, joining friends from Discord, and chat links for servers.
- New: Aura title logo by sabrielkytori. The original can be chosen in PC Settings, Display.
- New: mods can be updated from the Mods window.
- New for server owners: a web admin panel, class changes for scripts, and safer link codes.
- Fixed: party members not seeing or helping each other in story areas.
- Loot rolls work with a controller (R3) or keyboard (H), and are skipped when you're the only player.
- Servers: plain chat reaches everyone, and damage meters work for all players.
- PC Settings: all picture settings are under Display, and long lists have pages.
- Windows: no empty console window. The last five logs are kept.

## 2026-12-18
- New: simpler sign-in. Online lists all servers and hosted games, with the official lobby as the default.
- New: save converter on the website for PCSX2 cards and .psu saves of all four games.
- New: update notice at the start.
- A message appears when the connection to a server is lost.
- Only your party rolls for boxes you open and sees your party orders.
- The default picture is 4:3; Widescreen is 16:9. Ctrl+F1 to F3 choose a heal target.
- Fixed: Vol. 1 to 3 trades, shops and treasure using Vol. 4 items.
- Servers: enemies return when you re-enter a field, lost story fights replay, AI partners' hits count, and disconnected players aren't attacked.
- Servers hold many more fields and players.
- Fixed: the tutorial's Goblin fighting back during Orca's lesson.
- Fixed: a crash making a character after leaving The World, NEW stuck on the board, and Studio crashes.

## 2026-12-17
- Alt+Enter switches full screen on and off.
- Joining by address starts with the official server, dothack.online, filled in.
- The tutorial's Goblin can no longer knock you out online.
- Testing switches are removed from the released game.

## 2026-12-15
- New: auto-attack (PC Settings, Game).
- Online: enemies also attack AI party members.
- Online: a story fight interrupted by a crash replays when you return.
- Online: Spring of Myst upgrades are kept, and portal enemies can always be targeted.
- UI mods: Resurrect targets the knocked-out party member.
- Browser: fixed falling spells stopping the game. A lost connection shows its reason.

## 2026-12-14
- Quick and Instant room changes have no black screen, and the party follows you through the door.
- The game is now called Aura and has its own icon.
- Fixed: Risky Treasure explosions doing no damage. They take 3/4 of your HP.
- Obsidian: the Chaos Gate has a Find Areas tab, by level and element.
- Online: used springs stay used, items from a spring's edge are kept, and cleared portals are hidden.
- Linux: supports handhelds with only OpenGL ES.

## 2026-12-13
- This update is required to play online. Games and servers must have the same version.
- Obsidian replaces all of the game's menus. Its settings can be opened in the browser.
- Mods can answer loot rolls automatically: Need, Greed or Pass.
- Servers: hotbars and item locks are kept, springs keep all their gifts, the Gob Kings' tag no longer ends early, and damage events say who hit.
- Your AI members leave when you join another player's party.
- Fixed: a browser crash in scenes with a party, and stray lines under speech.

## 2026-12-12
- Servers update themselves and support moderators, game masters and admins, with tags and chat commands (/help).
- Servers save characters within seconds.
- Fixed: enemies on servers moving twice as fast as they should. Beaten enemies return after five minutes.
- Servers: food, spring gifts and disarmed treasures are kept, and AI partners can use skills.
- Mods can lock items, trade, invite to a party and draw names over players. Obsidian does all four.
- Mods: more detailed bodies can be shared with other players.
- Party orders last until you give another.
- Cross only attacks enemies within reach.
- Browser: added joining by address, target keys and a Game page in PC Settings.
- Fixed: a crash when a party member left.

## 2026-12-11
- Servers: 8 characters each, with their own items, story and mail.
- Servers: link codes let you use the same characters on several devices. Keep yours private.
- Servers: the desktop shows your server character's mail and news while connected.
- Servers: enemies don't attack during scenes.
- The chat says when and why a session ended.

## 2026-12-10
- The separate launcher is removed. Start imoq instead.
- Fixed: a 15-second wait for some areas on dedicated servers, and a crash when a skill missed.

## 2026-12-07
- New: Room changes setting (PC Settings, Game) for the fade between dungeon rooms: Original, Quick or Instant.
- Fixed: a crash when following the party's leader into another area.

## 2026-12-06
- Online: the party arrives at the stairs on a new floor.
- Online: new bodies from mods are shared with other players.
- Imported models show large textures at full size.
- UI mods: loot rolls, players online, invites and trade offers. Obsidian has windows for them, and its chat can stay open.
- Fixed: characters with another class's moves floating or sinking.

## 2026-12-05
- IMOQ Studio: import 3D models as characters, over a body or as a new one, with motion kits.
- Online: you see every other player on a server, up to 15. Hosts use less bandwidth and storage.
- The first start is about three times as fast, loading is smoother, and mods use less memory.
- The frame rate is limited to 240.
- Autosave pauses the game for less time.

## 2026-12-04
- Linux: supports Debian 13 and others with glibc 2.41.
- Mods can add new bodies. Blender models can have larger textures, new bones, smoother bends, and faces that blink and talk.
- Online: a mod's new model of your character is shared.
- Joining waits for the host and shows why it failed.
- Fixed: a crash and wrong colours with Blender models, and text rows you couldn't leave.

## 2026-12-03
- Characters use their class's moves with any body, and saves remember the body.
- UI mods: a spring window, names over people, tools on the hotbar and a clock.
- Fixed: the game stalling with many save files, and its log filling the disk after an update.
- Fixed: Cancel closing Orca's lesson, and mod windows out of place.
- Fixed (Windows): building the game data restarting endlessly.

## 2026-12-02
- New: all four volumes in one game. The game data is built again from your four disc images.
- New: a party member at another point of the story plays the leader's, and gets their own back after.
- The built-in hotbar is removed. The mods Aero and Obsidian have one, kept with your save.

## 2026-12-01
- Fixed: gate hacks not taking the party to the protected area.
- Fixed: towns vanishing in crowded scenes, and garbage after MISS.

## 2026-11-30
- Fixed: a freeze after long sessions with a large texture pack.
- Autosave waits until the opening is over.
- UI mods show stat changes with their time left, and are hidden in the tutorial's scenes.

## 2026-11-29
- UI mods: party portraits from the 3D models, and complete skill lists.
- New: Restart and Quit in the ` menu.
- New: the middle mouse button resets the camera.

## 2026-11-28
- The tutorial works with UI mods that replace its menus, and its camera lesson works with the mouse.
- Fixed: mail read marks carrying over to another save.

## 2026-11-27
- New: autosave (PC Settings, Game; off by default).
- New: party chat (/p) and private messages (/tell name text).
- Fixed: the character setup on screens faster than 60 Hz, and registering with the keyboard.
- Obsidian has its own registration window.

## 2026-11-26
- Growth depends on class. Your body only changes your look.
- New: Quick pickup (PC Settings, Game) puts treasure straight into your items.
- UI mods can use nearly all menus: items, skills, equipment, shops, storage, trades, saving, options, dialogue and hotkeys. Obsidian has a window for each.
- Fixed: a crash with the Fortune Wire.

## 2026-11-25
- New: IMOQ Studio, for modding items, enemies, dialogue, pictures and sounds.
- New: Obsidian, a complete HUD mod.
- UI mods can use the Chaos Gate and every menu's choices.
- Mods can replace voice lines and the English font.
- Fixed: crashes after returning to the desktop and after a game over.

## 2026-11-24
- New: Vulkan renderer, now the default, sized to your window.
- New: UI mods for custom HUDs.
- New: mouse support in all the game's menus, and typing for names.
- New: graphics and HUD layout settings (F2).
- Character creation shows your character in 3D.
- Dedicated servers: the tutorial works.

## 2026-11-23
- Servers can keep players' characters. Your key to them is server-keys.txt; don't delete it.
- Servers can have their own NPCs that talk, give items and run shops.
- The picture is sharper, and mods have more memory.

## 2026-11-22
- The disc image is needed only for the first start, which builds the game's data. Loading is much faster.
- New: mods, as folders or zips in mods/, and texture packs.
- New: every control can be set to any key or button.
- Online: players see each other's looks. Mods that change the game must be shared.

## 2026-11-19
- The launcher can update the game, and this changelog is on the board.
- Tab locks an enemy, F1 to F3 choose who gets heals, and ` opens the tools menu.
- Several loot rolls can be open at once.
- The party stays together on stairs and between dungeons, and a Sprite Ocarina takes everyone out.
- Losing to a story boss is a game over again.
- Fixed: several crashes, including in the last chapter.

## 2026-11-17
- Online: the party follows its leader's story.
- Online: trades, mail and board posts between players.
- Online: a lobby lists sessions, and joining works through a router.
- New: a hotbar, mouse look, wheel zoom and a walk key.

## 2026-11-16
- First online version: shared parties, fights and loot, revivals, chat bubbles, and your own character.
