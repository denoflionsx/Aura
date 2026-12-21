# IMOQ Online changelog

The game shows this file on the desktop's board, as the thread "IMOQ Online changelog": each `##`
section is a post (a long one continues in the next), newest first, headed by the day its changes
were made (YYYY-MM-DD: add to today's section, or start one; never "Latest"). Its posts show as new again
after every update. Keep lines short and plain: the board shows 38 characters a line, and `#`
can't be shown (it starts the game's colour codes).

## 2026-12-20
- Aura is an Android app too, for phones with Android 10 or newer: on-screen controls or a controller, online play, and mods. Get it from the download page.
- Mac Anu is decorated for winter from December 1 to January 6: Christmas trees, strings of lights, wreaths, a snowman by the gate, snow on the ground and falling snow. It works with HD texture packs. To turn it off, or have it all year: PC Settings, Display, Holiday decorations, then restart.
- Dun Loireag is decorated for winter too, with lantern posts at its bridges and a snow Grunty at the ranch.
- Carmina Gadelica is decorated too: lights along its streets, a big tree against the skyline, and a family of snowmen.
- Fort Ouph is decorated too: lights at its bridges, trees around its terraces, and a grey winter sky.
- Net Slum is decorated too: lights from wall to wall across its streets, and snow that settles in square blocks like the broken data under it.
- The spirits of the Springs of Myst wear Christmas hats in the same season: Monsieur a red one, Grandpa a green one.
- Aura, the girl of the story, wears a Christmas hat in her cutscenes in the same season.
- While the story has one of these towns corrupted, the decorations are corrupted as well: blue-green snow with code burning through it, and digits falling among the snowflakes.
- The Aether interface mod is updated to 1.0.1: names over other players can show at any distance.
- Aether 1.0.2: its Options and Save pages, and the other game menus it draws, are no longer nearly invisible.
- The Mods window has an Add a mod button: choose a mod's .zip file and the game checks it and puts it in place. If you have that mod already, it asks first and keeps your old copy. Remove takes a mod out at the next start. Both need a restart.
- UI mods in a .zip work. Before, most zips showed in the list but their scripts never ran, unless you unpacked them.
- Android: the first save on a new install no longer closes the game.
- A save folder left half made, as by that crash, no longer answers every save with Load Failed. The game offers to create the save data again.
- Android: Download under PC Settings, Updates opens your browser instead of closing the game. The Open folder rows under Data no longer close it either.
- Android: foldable phones work. Folding or unfolding keeps the game open, also when it locks the phone, and the picture and touch controls fit both screens.
- Android: phones with PowerVR graphics no longer show black rectangles, or solid ones round grass and other cut-out pictures.
- The minimap keeps the size and place you gave it in Edit HUD Layout when you come back to a town. In widescreen it also stays in its corner, with its icons in the right spots.
- Servers that keep your character: saving from the save screen also puts a copy on your own memory card, in the file you pick, so you can play it offline. If the connection is gone, the copy is still saved. The server goes on playing its own copy, and autosave still goes only to the server.
- Fixed: on servers that keep your character, virus cores, Ryu Books and Grunty food you found were gone the next time you joined, and spent cores came back. The same for areas unlocked with gate hacking and the wallpapers, music and movies from Ryu Books. Once the server is updated, those found since you last joined come back by themselves; for older ones, ask the server's owner.
- Server owners can make every new character start from a New Game (the option fresh-characters), so nobody brings in items or levels from another save. The character screen tells you when a server does.
- Parties in the story work as they should again. In the same chapter as your party's leader, the story's progress is saved for all of you; what the leader has already played of that chapter counts for you too. In another chapter or volume, you play the leader's story while in the party, and your own comes back afterwards.
- Servers that keep your character: going back to town before your party's leader no longer holds you on the loading screen for half a minute.
- MMO servers: magic portals you clear stay cleared while anyone is in the field, as in the original game. They all return once everyone has left. Before, they came back after five minutes, and one that had left a treasure box stood there and never opened. Wandering enemies still come back.
- Item descriptions no longer run on into another item's text.
- Closing the chat with Esc no longer leaves T and the F keys dead until someone speaks or you change area. It happened when nothing else was on screen.
- Android: the on-screen keyboard no longer garbles what you type after a double space (the quick full stop) or a new line.
- Windows taller than 4:3 show bars above and below. Before, the picture was stretched.
- Saving with no interface mods running no longer deletes what your mods keep with that save, such as a hotbar's slots.
- Mods: an imported character can have several large textures (body, head, eyes, mouth). They share the room for a body's textures and are all drawn at full size. Before, the import could fail or some came out blurred.
- Mods: a new body keeps its own colours on your screen. Before, your character's clothes colour was put over it, so it could look black to you while others saw it right.
- Model mods: two materials with similar long names no longer end up with the same picture. There's also a new guide to making your own character models, custom-models.md in the project's docs folder.
- Importing a character in Studio: big goggles or a visor over the brow no longer warp the head.
- Fixed: on dedicated servers, speed charms and other buffs were taken from you after a story scene or after using a Spring of Myst. Ailments no longer come back that way either.
- Windows: control settings are saved also when the game's folder has a long dash, Japanese letters or other special characters in its name.
- Auto-attack works by holding the attack button: set PC Settings, Game, Auto-attack to Hold attack, and Kite keeps attacking until you let go. On a keyboard R still turns it on and off by itself. L1 + R3 on a gamepad no longer does.

## 2026-12-19
- MMO servers: plain chat reaches everyone on the server, always. Before, on a server with more than about 30 players, or between two channels of a town, some players missed lines.
- MMO servers: a host can join the chat with a Discord channel. Players see [Discord] before the name of someone writing there. The game tells you when a server does this. Party chat and private messages never go to Discord.
- MMO servers: where the chat is joined with Discord, you can link your Discord account. Type /discord in the game and post the code it gives you in the channel. What you write there then shows under your character's name. /discord off removes the link. A mute or ban in the game holds on Discord's side too, and a server can give linked players a role.
- MMO servers can post to Discord: the server opening and stopping, story bosses beaten and volumes finished, and who comes and goes if its admin wants that. Staff can have a channel of their own for what staff did and for faults. Bosses beaten and volumes finished can go to a channel of their own (progress-webhook). All of it is off until an admin adds a webhook (docs/mmo-admins.md, Messages to Discord).
- Your Discord profile can show where you are in The World, your level and class, and the story characters in your party. Online it shows how many players your party has, without naming them, and the server's name if you joined it from the public lobby's list. It needs the Discord app on the same computer. PC Settings, Game, Discord status: On, Without the area, Without the server, Without both, or Off.
- Friends can join you from Discord. On a server from the public lobby's list, your profile has a Join button. It starts their game if needed, then joins your server, not your party. If they're already in The World, they're asked first and log out before joining. The button is gone while your party is full, or if your status hides the server.
- Discord game invites say that Aura can be joined on a computer. Someone whose Discord app can't join now gets a reason instead of an invite with no button. Joining needs Discord's own desktop app; some custom ones can't.
- Party members see each other in the story's fields and dungeons again, and can heal, help and target each other there. The leader's own party members show there too.
- Aura's own menus, notices and online windows are in French, German, Italian and Spanish too, when the game is in that language. Corrections from native speakers are welcome (docs/translations.md).
- Mods: Aura's own text can be translated: PC Settings, The World's sign-in, online play's menus, notices and windows. A mod's LANG/game.json and LANG/ui.json hold the translations, by string id (docs/translations.md).
- The title screen shows Aura's own logo, made by sabrielkytori. To have the original back: PC Settings, Display, Title logo, then Restart now.
- Aura's logo shows on the title screen with an HD texture pack too. Before, the pack's copy of the original logo covered it. Title logo on Original shows the pack's.
- PC Settings: Widescreen, Window size, Renderer and Super-sampling are on the Display page now. Long lists come in pages: choose More at the bottom for the next one.
- The game can be in French, German, Italian or Spanish: the story, menus, mail, news and the pictures with words. The words come from your own European discs. Put their disc images beside the game, choose PC Settings, Game, Language, and restart. Quarantine's disc is needed; each other volume's adds its own story. Players with different languages can play together.
- Choosing a language without its European discs opens a window that asks for them, in that language, when the game restarts. Only Quarantine's is needed. PC Settings, Game, Language discs opens it again to add another volume.
- MMO servers: damage meters work again for everyone. They only counted for whoever joined first after the server started; for anyone else, hits on enemies came without saying who made them. A story boss's target and spells also show on the right player now.
- Windows: opening the game from Explorer no longer opens an empty console window beside it. Started from a terminal, it still prints there.
- Online: the loot window works with a controller, and with the keyboard. Press R3 (H on the keyboard) while it asks, pick Need, Greed or Pass with the D-pad and press your OK button. Cancel or R3 goes back to the game. You can keep moving with the stick meanwhile. Before, it needed the mouse.
- Online: no Need, Greed or Pass when there is nobody to roll against. Alone, or with only AI party members, you just get the item from the box.
- MMO server: server scripts can change a player's class, and read their class and level. Your weapon, and armour the new class can't wear, go into your bag. The game checks for room first, and nothing changes if it doesn't all fit. A ready-made class change character for servers is in examples/server-content.
- MMO server: server scripts can use the Administrator and the towns' shopkeepers for their own characters. The class change character is an Administrator now, and faces the street.
- UI mods: what a server's characters say and ask, party invitations and trade offers no longer bring up the mod's own Character window over them. Obsidian shows each in one window, with the speaker's name.
- The game keeps the logs of its last five starts beside imoq.log (imoq.1.log is the newest), so after a crash you can start again and still send the crash's log. A log now says which version it's from and whether the game closed normally.
- Mods can have a version and say where their latest one is. At the start the game looks for newer versions of the mods that do, such as Obsidian, Aether and Aero; a notice says so, and the Mods window has an Update button: the game downloads the new version, and the next start puts it in place. Your old copy is kept in the mods folder, in .old. The checks can be turned off there.
- MMO server: there is an admin panel now, a web page for whoever runs the server. It shows who is online and every open field and dungeon with a map of its players, enemies and boxes. It also manages accounts and characters: roles, kicks, mutes, bans, link codes, gifts, rollbacks, renaming, deleting and restoring characters, deleting whole accounts. It is off until the server's options set a port for it.
- MMO server: admins can have logins of their own for the panel, with a password and an authenticator app, so it can be put on the internet behind https. The server's owner invites and removes them.
- MMO server: the new console command delete-account removes a player's whole account for good, and rename gives a character another name.
- MMO server: the console's code command no longer writes the link code into the log, where anyone who can read the log could use it. The code goes into a file in the server's data folder.
- MMO server: forgetting an account's devices also cancels a link code made before. Naming a character by its account and slot works for accounts with more than two characters.
- MMO server: setting up an admin panel login shows a QR code to scan with your authenticator app, so there is no key to type.
- MMO server: the admin panel can take the number off a character's name once its other owner is gone: rename it to the name without the number. Before, the panel did nothing.

## 2026-12-18
- MMO server: only your party rolls for a box you open. Everyone in the same field used to get the roll, strangers too. For players outside the party the box now just opens, and the result shows to the party alone.
- Online: party orders such as First Aid! or Everyone gather! no longer show in everyone's chat. The players in your party get them as party chat; with none, they stay over your own character, as in the original game.
- Online: losing the server is hard to miss now. When it goes quiet for 2 seconds, a banner at the top counts down while the game waits for it. If the connection ends, a panel in the middle says why, and after you close it an Offline badge stays in the corner until you join again. Before, the only sign was one line in the party log.
- The World's top page no longer shows NEW on BOARD for good. The changelog has grown past the 64 posts a board thread holds, and its oldest posts, which the board can't show, counted as unread forever. NEW now counts only the posts the board lists.
- Ctrl+F1 to Ctrl+F3 choose a heal target. F2 still opens graphics settings.
- The default picture is 4:3. Choose Widescreen for 16:9.
- MMO server: going back to a field right after being downed there brings its enemies back. The server kept the field open for a minute with everything you'd cleared still cleared, so its magic portals were gone and nothing came for five minutes (the dungeon, always a new floor, had enemies). A field nobody is in now has its portals and groups ready again for whoever arrives, as the game makes a field anew each visit.
- Online: the tutorial's Goblin no longer fights back during Orca's battle lesson. In the original game it stands still however often you strike it while Orca holds it, but the server let it swing back each time it was hit, which wore new characters down to 1 HP. A server update is enough for this; updated games also tell the server when a hold is a scene's.
- MMO server: losing a story fight (the party's wipe gates everyone out to town) no longer counts it as won. The fight plays again when you go back, as after a dropped connection.
- Save anywhere writes a whole save again, as the save screen does: the party block from Mutation on and the save's extra file came along only with the save screen's saves.
- The save converter (saves.html) brings in saves from all four original games, PCSX2 cards or .psu exports, next to Aura's own: pick which of the 12 files each goes in. Clear saves start the next volume, as the next disc would have. Infection saves need this version.
- Saves from PCSX2 memory cards import again: `--import-saves` and `--export-saves` used the Vol. 1 save folder, not the combined game's (BASLUS-20564DOTHACK).
- The website has a save converter (saves.html): it turns a PCSX2 card or a .psu into a saves ZIP for Aura, and a saves ZIP into a .psu for PCSX2, all in the browser.
- The log no longer says `imoq.ini: unknown option "auto-attack" (ignored)`. The setting always worked: only the check at start didn't know it.
- IMOQ Studio: the parody mode board's posts open again. A button symbol past the first seven (%H to %Z) has no picture in the game's English font, and measuring one stopped the studio.
- IMOQ Studio: a list's group that holds the open table (or matches the search) closes when clicked again. It was reopened at once.
- UI mods: other online players near you in a town or field are in game.npcs (kind "player", with their level, HP and where their head is), so mods that draw their own names over players, Obsidian too, show theirs (issue 25).
- Online: Grunty foods lying side by side all count when picked up one after another. The server took any food within 200 of one already picked up as the same one and took the item back (issue 26).
- Online servers run up to 256 fields and dungeon floors at once (was 16: past them no more opened), so `max-players` can go well past 15.
- Fixed a crash when making a new character after leaving The World (or after a server sends you back to your own save): Kite's recolouring still pointed at his old palettes.
- Online: when a player's game stops sending where they are for 5 seconds, the server's enemies leave them (and their AI partners) alone until it's heard again. A player whose game went quiet was being fought as a frozen copy and downed while, on their screen, they were fighting on. The server log now says when this happens, and counts hits on enemies it doesn't have.
- IMOQ Studio on Windows: unpacking the game data no longer crashes after the DATA.BIN entries, so sound banks, voices and text are unpacked too.
- Online: AI party members' hits on the server's enemies count again. The server worked them out as if the player had swung from where they stood, so a partner fighting beside an enemy you'd stepped back from (or fighting on with you down) missed every time: an enemy the party couldn't hurt while it kept hitting them.
- Vol. 1-3 trade, shop and treasure items are their own volume's again. Since the four games were merged, NPCs and party members offered Vol. 4 items in every volume (level 50-70 equipment in Vol. 1's first town), and some shops and treasure boxes held Vol. 4 stock. Saves that got Vol. 4 offers get their volume's when loaded; offers you traded for stay.
- Updates: when the game finds a new version at start, a notice in the top right corner says so, and where to install it (the desktop's PC Settings > Updates).
- The World's sign-in is simpler: Play offline; Online now, every server and hosted game the lobby lists, with the official server first and each marked official, server or player's game (More pages through a long list); Host a game; and Join by address, which joins as soon as you type one. A join shows Joining... or why it failed on its own row. The character screen after joining reads more plainly too.
- Online: the official lobby, dothack.online, is now the default, so Online now lists what's up right away, and a game you host from The World is listed for others. Clear Game list from for no lobby.

## 2026-12-17
- Full screen: Alt+Enter switches the window to full screen and back. The Fullscreen setting moved from PC Settings' Game page to Display, and it now switches at once, without a restart. Both are kept for the next start.
- Online: The World's sign-in and the browser player's Online server box now start with the official server, dothack.online, filled in. Type another address to join a different server; in the browser, clear the box to play solo (it remembers).
- Builds: the testing switches (IMOQ_TEST_ variables, --debug-strong, --debug-mode, --test-hook, --warp-to and the like, and the Debug menu's Warp and Save anywhere) are no longer in the released game. The game says so if one is set, and starts without it.
- Online: the tutorial's Goblin can no longer knock you out. During Orca's lesson it hits back when you strike it, and a character with little HP could go down there with no way to go on; on the server its hits now leave you at 1 HP in the tutorial field.

## 2026-12-15
- UI mods: Resurrect used from a mod's inventory or skill list without picking someone (Obsidian's bags) now goes to the first knocked-out party member. It went to Kite, who wasn't down, so nothing happened; a mod's hotbar already did this.
- Auto-attack: turn on PC Settings, Game, Auto-attack, then press R (or L1 + R3 on a gamepad) in a field. While it's on, Kite keeps swinging his normal combo at his target whenever it's an enemy within reach and he's free; it never walks him there. Moving or using a skill or item pauses it; when that enemy goes down it moves on to the nearest other enemy within reach, and it turns off when the fight ends. An Auto-attack label shows in the bottom right corner while it's on.
- Online in a browser: when the connection to the server closes, the message now gives the close code (1006 means the network or a proxy cut it), and the server's log says why it saw the connection close. This is to find the cause of browser players being dropped after a room change.
- Online: enemies now attack your AI party members, as on the PS2. The server didn't know about them, so once every player was down the enemies stood still and the fight could never end. Story bosses still go only for players.
- Online: if your game closes or crashes during a story fight, the fight now happens again when you come back, as on the PS2. The server used to keep the step that brought the enemy in, so the scene after the fight played as if you had won.
- Online: an upgrade from a Spring of Myst is no longer taken back. The game told the server the spring stood at 0,0 (the spring is gone by the time an upgrade is given), so the server thought you were too far from it. Gold and silver axes were not affected.
- Browser: the level 1 falling spells (Raining Rocks and its kin) no longer stop the game with "remainder by zero". The desktop builds were not affected.
- Online: enemies from a portal no longer turn untargetable after a long walk in one direction across a field's edges. The server counted on past the edge and, after more than one lap, sent enemies a whole field away from where your game showed them: they chased you, but the target cursor couldn't find them. The server now sends them where your game has you, and the game folds any distance back into the field.

## 2026-12-14
- Room changes on Quick and Instant (PC Settings, Game) now feel almost seamless in dungeons. At a door the screen no longer goes black: the room you leave stays on screen until the next one is drawn, about 20-30 ms later (it was about 400 ms on Instant). Kite keeps running in the same step and facing, and your party comes through the door behind you instead of appearing ahead of you. Original is unchanged; with the paraLLEl-GS renderer the doors still fade.
- The game's window is titled "Aura - .hack//QUARANTINE" (it said IMOQ), and every build has the Aura mark as its icon, on Windows and Linux.
- Server packages are named `Aura-server-<version>-<platform>` (they were `imoq_mmo-…`). The programs inside keep their names (`imoq_mmo`, `imoq_mmo.ini`), so scripts and self-updates carry on as before.
- Online: an item from a Spring of Myst is no longer taken back when you stood at the edge of the spring's reach. The server now allows the whole distance the game lets you use a spring from.
- A Risky Treasure's explosion hurts again: it takes 3/4 of your HP, as on the PS2 (it took 1). The same goes for any attack that carries that effect.
- Obsidian's Chaos Gate has a Find Areas tab: the areas Kite's words make within a Battle Level range around his, the ones whose enemies your party's skills hit elementally first, each with a Warp button. For UI mods: `game.gate_find` reads every three words at the open gate in a second or so, `game.gate_status` gives an area's enemies (with the element that hits each elementally), and `game.skill_info` gives a skill's element.
- Online: the server remembers each character's used Springs of Myst, as the game's own save does. A spring you used on an earlier visit gives nothing more, even if your game says otherwise. After 100 other springs the oldest comes back, as offline.
- Linux handhelds with no desktop and only OpenGL ES graphics (such as an R36S on dArkOS) can open the game's window now. On a slow computer drawing without a GPU, the game keeps showing new pictures instead of freezing on the last frame of a movie, however slowly they come.
- Online: coming back to a field soon after clearing it no longer shows portals that never open. The portals you cleared stay cleared, and your game no longer shows them. When one comes back, its circle shows again for everyone in the field, including whoever cleared it.

## 2026-12-13
- Mods: the UI mods window (`) shows each mod's Settings and Reset layout buttons beside its name. A long list of what the mod hides pushed them off the window, so Obsidian's settings couldn't be reached in the browser.
- Mods: Obsidian now stands in for the game's other menus too. Storage, saving, shops (with a Sell list), trades, the Grunty's food, the party's orders, springs and questions show only Obsidian's window, and any other list menu (people, party members, symbols, idols, Data Drain ...) gets a window in its look with its choices, Back and Close. "Every other game menu" in its settings turns this off. It also uses the rest of the UI mod API: locks from other mods, effects on the party alone, pad buttons, ids in the combat log, and Set on the registration screen.
- Online: games and servers now only play with the same version. An older or newer game is turned away when joining, with both versions named and a note to update (in the browser, reload the page). Everyone needs this update to play online.
- Mods: on MMO servers, what a mod keeps with your character (Obsidian's hotbar and item locks) is kept now. It's kept on your device (in the browser, with your saves). Before, it was lost each time you logged in.
- Mods: "always Need, Greed or Pass" answers every roll in a dungeon too. Before, it skipped the dungeon's first rolls after a field's.
- Online: the browser player no longer crashes when a scene starts with another player in your party (their HP gauge before it was filled).
- MMO servers: a side event that sends an enemy after you (the Gob Kings' tag) no longer ends at once with its reward before the enemy is beaten.
- Mods: a mod can answer every loot roll by itself: always Need, Greed or Pass. Obsidian has it in its Loot window and in Settings, Combat.
- Fixed: shopkeepers and other people with short lines could show stray lines from other messages under theirs.
- MMO servers: a Spring of Myst's every gift is kept: the gold or silver axe, and your item back with both axes. Before, the server took those back.
- Mods: on MMO servers, damage events say who hit: you, your AI party members or another player in the party. Before, every hit counted as yours, so damage meters gave you everyone's damage.
- Online: joining another player's party, your own party members like BlackRose leave it, as the leader's come along. Before, they stayed with you but weren't in the leader's party.

## 2026-12-12
- Mods: a mod can ask a player in your party to trade, as the Party menu does. Obsidian has a Trade button on its Party page.
- Party orders stay: an order like Skills! or Magic! lasts until you give another, through fights and new areas. Options, Game page, Party orders: Original brings back the game's way.
- Mods: on MMO servers, damage events for your own hits and misses say they're yours (source was empty).
- Mods: a mod can lock items so they aren't lost by accident. A locked item can't be sold, discarded, thrown away, thrown into a Spring of Myst, traded or given, in any menu. In Obsidian, right click an item in the bags to lock or unlock it.
- MMO servers: Protect Break shows only when the server breaks the protection, so Data Drain works whenever it shows. Before, your game could show a break the server never made.
- MMO servers: Grunty food picked up in a field is kept. Before, the server often took it back.
- MMO servers: the item a Spring of Myst gives is kept. Before, the server took it back, and the item thrown in was lost.
- MMO servers: party members like BlackRose can use their skills again. The server refused them as not paid for.
- Tab targeting: Cross no longer swings at a locked enemy that is too far away to hit. It attacks only within the reach the game itself targets at, as the original does.
- MMO servers: hosts can log every hit's roll, to see why attacks miss: start the server with --log-rolls, or type rolls on in its console.
- Mods: a mod can invite a player to your party, leave it or remove someone, as the Online window does. Obsidian has it on its Party page.
- Mods: a mod can hide the names over other players and draw its own.
- Mods: portraits made from the 3D models show the whole head of imported characters. Mia and Nuke Usagimaru show their faces too.
- Mods: more detailed bodies can be shared with other players, up to 65,536 points in one material (it was 16,384). Players need this version to see them. If a body can't be shared, the log says what is too large.
- MMO servers: staff tags [MOD], [GM] and [ADMIN] appear on nameplates and in chat. The server strips these prefixes from character names.
- MMO servers: game masters can visit a player with /teleport or bring one to them with /summon. Moves wait for scenes to finish. Moving to a player outside your party leaves your party.
- MMO servers: admins can use /restart to restart the server and /update to check for or install an update.
- MMO servers: a server can have moderators, game masters and admins. They type commands in the chat, such as /kick or /mute; /help lists theirs. Only the server sees what they type.
- The chat shows more lines while it is open.
- MMO servers: a party member's skill or item shows on the one it was used on. An Antidote they use on themselves no longer cures you.
- Fixed: the game could crash when someone in your party left or refreshed their browser.
- MMO servers: your character is saved by itself within seconds of getting, giving or spending something. Leaving without saving no longer brings back what you traded away.
- Trades: an offer left waiting for a minute is withdrawn, and can't be accepted later.
- MMO servers: a Risky Treasure you disarm holds the better items, not Fortune Wires.
- MMO servers: enemies and bosses move and attack at the game's own speed. They were twice as fast. Poison and other conditions last twice as long as before, as in the game.
- MMO servers: beaten enemies in a field come back after five minutes, not 30 seconds, and only once everyone has left the spot.
- Browser: joining by address no longer stops the game. A plain address such as dothack.online works, and one the browser won't open says why.
- Browser: Tab, Shift+Tab, Esc and F1 to F3 choose targets, as in the desktop game.
- Browser: hotkeys can use 1 and 3. The list wrongly said L2 and R2 were on them.
- MMO servers: another player's custom body, face or voice no longer goes missing when you two join at about the same time.
- Joining by address: an address can be up to 63 letters long. In the browser, typing a t in it no longer opens the chat.
- Browser: resizing the window with a UI mod on no longer drops frames.
- MMO servers update themselves now: the server says when a newer version is out, and typing update at its console installs it and restarts, warning players first.
- Browser player: PC Settings has the Game page now, with Room changes, Quick pickup and Autosave.
- Fixed: in a session a player hosts, a story boss now changes on every player's screen when it is Data Drained. The others kept seeing it as it was.
- The old dedicated server (imoq_server and the --server option) is gone: servers are imoq_mmo now. Sessions a player hosts work as before.

## 2026-12-11
- MMO servers: you now have 8 characters on each server. After joining, choose who to play, start a new one in an empty place, or delete one by typing its name. Each has its own items, story, mail and name; nothing is shared between them. The character you had is the first.
- MMO servers: play the same characters on several devices, the browser included, without moving server-keys.txt. On the device that has them choose Link another device; on the other, Enter a link code. The code works once, for 10 minutes. Never give it to anyone else.
- MMO servers: logging out to the desktop keeps your server character in play while you stay connected, so its mail, board posts and news are there. Before, the desktop showed your own save's, and the story could stop at a mail that never came. Your own save comes back when the session ends or you choose another character.
- MMO servers: in the tutorial, the first Goblin no longer comes and attacks while Orca is still explaining. Enemies and portals now leave you alone while a scene holds you.
- Online: when a session ends, a line in the chat says so and why (a server's reason for removing you too).
- Online build 7: games and servers must both be updated to play together.
- Fixed: typing a T in the desktop's own text rows while online opened the chat, and the rest went into it.

## 2026-12-10
- The old ALTIMIT launcher is gone from the packages. Start imoq (imoq.exe on Windows): the game's desktop does everything the launcher did.
- Dedicated servers: when no server could open your area right away, the hub's notice was misread as a private chat line, so you waited the full 15 seconds. It's read now.
- Fixed: a crash when a skill missed after the enemy that used it had died.

## 2026-12-07
- PC Settings: Room changes (Game page) shortens the fade between rooms in a dungeon, through doors and on the stairs. Original keeps the game's fades, Quick shortens them, Instant all but skips them. Entering and leaving a dungeon fade as before.
- Online: a party member no longer crashes now and then when following the leader into a dungeon or another area while the leader's enemies are dying.

## 2026-12-06
- Imported models: a texture larger than the game holds (a body's is 512 pixels at most) is now drawn at its full size, up to 8 times that, by the Vulkan renderer. Look colours still recolour it. Other players without the mod see the smaller copy.
- UI mods: loot rolls as data. game.loot lists the open rolls (the item, the seconds left, each player's choice as it comes in, then the rolls and who won), game.loot_choose answers, and hud.hide("loot_roll") hides the game's window. Obsidian draws the rolls in its own window, with the item's icon and tooltip.
- UI mods: game.players lists the other players online with their level, class, HP and SP, and whether they're in your party; player name plates in game.npcs carry the same. The party invite (and trade offer) and the return-to-title question are now menus a mod can read (menu.options gives the question and who asked) and answer with menu.choose. Obsidian shows a level and HP bar on player plates, who's online by the chat, and these questions as a window with buttons.
- Online: when the party's leader takes the stairs, the others now arrive at the stairs of the new floor. They were often put elsewhere on the floor, or outside its rooms.
- A character playing another class's moves (Natsume as a Blademaster, say) no longer floats or sinks into the ground in attacks and skills: the hips follow the move, at the character's own leg length.
- UI mods: a chat window can stay open after a line is sent (chat.say and chat.tell with keep_open), so the next line can be typed at once. Obsidian's chat works this way: an empty Enter or Esc closes it.
- Online: a new body (one added by a mod, such as a character imported in IMOQ Studio as a new body) is now shared like other custom looks, so other players see it instead of the cast member it stands in for. They don't need the mod. Models imported with their own proportions or a motion kit are shared too, moves included.

## 2026-12-05
- IMOQ Studio: importing a character with the model's proportions onto a short-necked body (most of them, CTU2BODY among them) no longer flips the shoulders and collar up around the face.
- Autosave pauses the game for less time: it no longer waits between its steps.
- A UI mod's data kept with a save (savedata) is no longer damaged when the save is rewritten with less in it, and numbered slots load back as numbers.
- UI mods: hiding people's name plates now hides Monsieur's at the Springs of Myst too, and the spring is listed among the people nearby.
- Shared looks use less memory in long sessions: a look is built once for everyone who wears it, and dropped a few minutes after the last of them leaves. A host used to keep every look until it closed, and in time refused new ones. Looks also no longer hold up play while they transfer.
- On a dedicated server, the hub gives your area its server as soon as you head there; you used to wait up to half a second more on the loading screen. Idle area servers use less CPU.
- On a dedicated server you now see every other player there, up to 15. Only 8 used to show, and a server's helpers took player places.
- The first start sets up the game data from the four discs about three times as fast, and uses less memory while it does.
- A host sends much less in a busy session: where each player is goes out 20 times a second only to those in the same place, and once a second to the rest.
- The game now draws at most 240 frames a second. With v-sync off and no frame limit it used to run at thousands, using two cores and much of the graphics card for nothing.
- Starting with mods that everyone must share is faster: their files are checked again only when they change.
- Smoother loading with texture packs and zipped mods, and less work each frame for UI mods that show the 2D faces.
- Mods use less memory: the models, voice lines, cutscenes and sound banks they change are read as the game plays them. A large zipped file no longer stalls the game while it unpacks, and UI mod pictures load in one go.
- Online play sends where you are 20 times a second, whatever your frame rate. A fast screen (144 Hz, or no frame cap) used to send several times as much to everyone.
- IMOQ Studio: motion kits. Import a character has a **Motions** choice: the body's own, or a kit, whose clips become how the new body stands, walks and runs. One is built in, Universal (a relaxed stand, a walk and a sprint from Quaternius's Universal Animation Library, CC0). The preview can show the model standing, walking or running. Your own kits are folders in the game's studio/kits (clips as .glb and a kit.json table: docs/modernization.md, "Motion kits").
- IMOQ Studio: import a character. In Models, a body made editable in Blender has **Import a character...**: choose any rigged model (an Ocarina of Time player model, .zobj, or a .gltf / .glb from Blender, Mixamo or elsewhere), check how its bones are matched to the body's and how it looks fitted on the body, and write it over that body, or add it as a new body with its own name (it moves as the body it came from, and shows after the cast in character creation and the F7 list). The game uses it the next time it starts; **Put the original body back** undoes a replacement. An unrigged .obj works too: it gets a skeleton from its shape (a character standing upright, arms out or down; capes, hoods and long coats are fine, and a model split into pieces is read piece by piece), a model of many triangles is brought down to 8000, and the body takes the model's own arm, leg and trunk lengths so a stocky or long-limbed character isn't stretched to the body's build (untick **Keep the model's proportions** to stretch it instead). The bone table's **Tilt** tips a part forward or back: a few degrees on the head lifts a face that looks at the ground.

## 2026-12-04
- Linux: the game now runs on Debian 13 and other distributions with glibc 2.41 or newer. It used to need the newest (2.43).
- Fixed: a model from Blender with a very large mesh on one material (over about 33,000 vertices) crashed the game while loading. Bodies of any size load now (bigger ones cost frame rate); shared looks still take up to 16,384 vertices a part.
- Mods: faces that change. A body from Blender with a material named FACE_EYES_4 (an image of four eye pictures side by side) blinks now and then, and one named FACE_MOUTH_4 moves its mouth while the character talks (any chat bubble over them). Any count from 2 to 16 works.
- Fixed: a texture from Blender wider than it was tall could lose its colours or not show at all, and textures from Blender with more than 8 colours had some colours swapped.
- Mods: bones added in Blender are kept: they join the body's skeleton, moving as the body's own motions in the glTF move them, else holding their place on their parent. Such a body isn't shared online yet.
- Mods: textures from Blender can be bigger (up to 512 pixels a side) and full colour (more than 256 colours), as much as fits in the room a body's textures have. Shared looks carry them too.
- Fixed: a new texture from Blender could be placed over the game's effect and font textures.
- Mods: models from Blender keep up to four bones on each vertex (it was two), so imported characters bend more smoothly.
- Shared looks: a mod's whole new model of your character (a new mesh with its own textures, from Blender) is shared too, not only edits of the game's. Others need this update to see it.
- Fixed: your colours from character creation turned a mod's own textures on your body dark. They keep their colours now.
- Mods can add new bodies: a bodies.json in the mod names each body file it brings, the cast member it stands in for (voice, face, story) and its class. They show in character creation and the F7 list. A body needs no moves of its own: the ones it lacks come from its stand-in and its class, fitted to it.
- Fixed: joining a host that isn't up let you log in to The World as if it were. The World's sign-in now waits for the host to accept (its Join row says Joining...), then goes on by itself, or says why the join failed.
- Fixed: typing an address to join (or another text row on the desktop) with the keyboard, there was no way out of the box. Return keeps what you typed, Esc leaves it as it was.

## 2026-12-03
- Fixed: a character whose class isn't its body's (a Natsume Blademaster) used the body's attacks, spells and skills, so skills ran on long after their effect (issue 16). They use the class's own moves now, fitted to the body.
- Fixed: a save's body wasn't loaded: you were Kite again after loading.
- Fixed (UI mods): a model portrait could turn to the side and snap back as you ran, or slide off the face while SP refilled.
- Fixed (UI mods): a mod's HUD showed through Aura's chase in the tutorial dungeon and the cathedral's scenes with BlackRose. Recorded scenes and movies count as cutscenes now.
- UI mods: effects on characters can be hidden one kind at a time (the next kind shows instead), and the tint a condition gives can be hidden too. Obsidian has both under Parts.
- UI mods: the Springs of Myst's whole list of equipment, Monsieur's scene as a cutscene, and the people near with their names (game.npcs). Obsidian has a spring window and names over people.
- Fixed: with many save files on the card, an autosave or the save screen could stall the game for good (issue 17).
- Fixed: with a UI mod drawing the tutorial (Obsidian), Cancel closed Orca's lesson, so the tutorial could go on without him in the party.
- Obsidian: skills drag onto the action bar from the Character window (icon or name); the bar shows while that window or the bags are open, in towns too.
- Fixed (UI mods): after the window size or UI scale changed, a mod's window placed in Layout mode could stick out past the picture. Obsidian's data bar lost its buttons that way; it also shows Restart and Quit now.
- UI mods: tools (Fortune Wire, Sprite Ocarina, Fairy's Orb) can go on a mod's hotbar: game.actions lists them, greyed as the item menu greys them, and input.use_item uses them.
- UI mods: ui.clock gives your computer's time, and each chat line has the time it came in. Obsidian shows the clock and stamps its chat.
- Fixed (Windows): building the four volumes' game data failed and started again for ever. It builds now, and a build that fails says why and waits.
- Fixed: right after an update, the game could start on the old game data and fill imoq.log until the disk was full.

## 2026-12-02
- The port's own hotbar is retired: keys 1-0, the bar over the party panels, the F10 window and imoq_hotbar.txt are gone. A UI mod gives you a hotbar now (Aero and Obsidian have one, keys 1-0), its slots kept with your save. Fixes the bar forgetting its slots (issue 15).
- UI mods: savedata (kept with the save), game.actions, input.use_skill and input.use_item. input.use_hotbar, input.set_hotbar and game.hotbar are gone: a mod's hotbar keeps its own slots.
- New: a party member whose story is at another point than the leader's (even in another volume) plays the leader's story while in the party, and gets their own back when they leave. Saving meanwhile keeps your own story.
- New: all four volumes in one game (Infection, Mutation, Outbreak and Quarantine). The first start after this update builds the game data again, from your disc images of all four volumes.

## 2026-12-01
- Fixed: a missed attack could show garbage after MISS.
- Fixed: in crowded scenes the town's ground, buildings and sky could vanish behind the characters (the game ran out of room for its draws).
- Fixed: a gate hack that worked never took the party to the protected area (Mia's lesson and every hacked area after it), and backing out of one could freeze the game.

## 2026-11-30
- Fixed (UI mods): with the effects on characters hidden, the poison or paralysis tint stayed after it ended.
- UI mods: the tutorial dungeon's scene after the trapped box counts as a scene between its lines too.
- Fixed: with a large texture pack, the game could freeze for good at a scene change after a long session (it ran out of open files).
- Autosave waits until the opening is over: none while Orca is in the party.
- UI mods: stat raises and lowerings (Ap Vorma, Pure Water...) with their time left, and the effects on characters can be hidden. Obsidian shows them in its frames.
- UI mods: the tutorial's scripted scenes count as scenes, so a mod's HUD stays off while the game's is.

## 2026-11-29
- UI mods: portraits can show each party member's head from their 3D model, in their own colours (yours from the setup, other players' too). Obsidian uses them.
- UI mods: skill lists and the chat lesson's list come whole (every page, with its type), and mods can read the keys and buttons your controls use and what you play with.
- New: Restart and Quit in the overlay's Game menu (asked first). Restart starts the game again from its logos.
- New: the middle mouse button resets the camera, and the tutorial's camera lesson takes it.
- Fixed: the servers' symbols (Delta, Lambda...) showed as ? in UI mods' text.
- UI mods: a replaced tutorial's row steps take OK, the skills lesson lists its skills, and "Add Orca" names the right row.

## 2026-11-28
- UI mods that replace the tutorial's menus still take OK and Action from the pad or keys; Obsidian's tutorial panel now stands in for them.
- Fixed (Linux): holding the right button to turn the camera let the pointer leave the window. It now stays put during the hold.
- Fixed: after loading a character, a new game's (or another save's) Mailer and News kept old read marks: new mail had no mark, and opening it didn't clear "new".
- Fixed: in the tutorial's camera lesson the mouse and wheel didn't move the camera, so the lesson couldn't be passed with them. They now turn and zoom it, and count.
- UI mods can show Kite's thoughts over black their own way; Obsidian shows them as centred lines.

## 2026-11-27
- Fixed: on a new game, the keyboard couldn't finish the user registration: Return now finishes each name (Tab goes on, Shift+Tab goes back).
- Fixed: the character setup screen after registration flickered on displays faster than 60 Hz.
- Fixed: above 60 fps the character setup missed left and right presses (body, colours); at high frame rates nothing changed.
- Fixed: in the character setup, bodies other than the first showed the wrong textures.
- UI mods can show the new game's registration their own way; Obsidian has its own registration window.
- New: autosave (PC Settings, Game; off by default). The game saves by itself when you leave a town, come back to one, or both, to the memory card's last files in turn (never over a save of your own), with a short "Autosaved" notice.
- New: party chat. Type /p text to talk to your party only (they see the bubble, no one else does); /s text or plain text goes to everyone. Lines are marked [Party] or [All].
- New: private messages. In the chat, type /tell name text (or /t) to send a line only that player sees. UI mods can send them too, copy lines and open links (the game asks you first for each site).
- Fixed: closing a shop or a storage keeper's menu with a UI mod's menu left the camera on the keeper.

## 2026-11-26
- UI mods can trade and give presents, feed the Grunty, give the party's orders from the chat menu, and take the tutorial's steps. Obsidian has a window for each.
- Fixed: inviting a party member from a UI mod with no menu open left the field frozen and black.
- UI mods can show speech bubbles their own way (who said it, the line, where); Obsidian draws its own and keeps the lines in its combat log's Said tab. Online players' lines too.
- UI mods can change their own hotkeys from their settings ("press the new key"); Obsidian's settings have a Hotkeys section.
- UI mods can show the game's message window their own way: what it says, who's speaking, a question's choices, and go on with a click. Obsidian has its own dialog box (in event scenes too).
- UI mods can use storage (put items in, take them out), save at a save point, and choose what to throw away when Kite's items are full at a box. Obsidian has a window for each.
- UI mods can change the options with no menu open; Obsidian's Options button opens its own window.
- UI mods can hide the game's CRITICAL text; Obsidian's combat text shows its own.
- UI mods can Gate Out and Log Out, and show the Area Info page (keywords, level, element). Obsidian's Character window has an Area tab and both buttons. Your party follows a Gate Out.
- Classes grow differently: each levels up as its class does in the story (Wavemasters more magic and SP, Heavy Axemen more HP and attack). Your body is only a look. Characters you've made are put on their class's growth once, keeping what items gave them.
- Fixed: a crash using the Fortune Wire on a Risky Treasure with a UI mod on.
- UI mods can open the chat (a chat window's click-to-chat box).
- UI mods can read the mouse wheel (zoom a minimap, scroll their own windows).
- UI mods can hide the game's LEVEL UP text, to show their own.
- UI mods know when a hit is an Elemental Hit, and its element, and can hide the game's popup.
- UI mods can have hotkeys. Change or clear them in the Mods window, under each mod.
- UI mods can list your key items and use them, and read and change the game's options.
- UI mods can use items and skills and change equipment without the game's menu open, and add or remove party members.
- New: Quick pickup (PC Settings, Game). Treasure, broken objects and Grunty's food go straight into your items with a short line on screen, no box to confirm and no halt. Off by default.

## 2026-11-25
- Obsidian's Chaos Gate shows the STATUS of the words, as the game's own gate does (which word decides each part of the area).
- Fixed: the game stopped after a UI mod used the Fortune Wire.
- Fixed: a crash opening PC Settings after coming back to the desktop from The World.
- Fixed: a crash logging back into The World after a game over, with a UI mod on.
- UI mods: heals now say which skill they came from (a Health Drink shows as Repth).
- UI mods can use the Fortune Wire on a nearby treasure and the Sprite Ocarina, and are told why not when they can't.
- UI mods can now go through any menu's choices (party, merchants' Talk, the gate), and know when a cutscene or the message window is up.
- New: IMOQ Studio (imoq_studio beside the game). Edit items, shops, enemies, dialogue, mail, textures, fonts, voices and sounds as a mod, in plain words, and test it in the game.
- Mods can now replace voice lines and the English font, and choose what an NPC says.
- UI mods: Obsidian, a whole HUD in one mod (examples/ui-mods/obsidian): frames, map, hotbar, bags, a character window, combat text, a meter, and its own Chaos Gate menu.
- UI mods can now warp at the Chaos Gate: by keyword, or to another server's town.

## 2026-11-24
- Dedicated servers: the tutorial works. Its enemy waits in its circle until the fight lesson, and the server follows you through each lesson.
- Fixed: texture packs made the world see-through and slow with the Vulkan renderer.
- UI mods: Lua scripts in a mod's ui folder can draw your own HUD (frames, bars, an action bar). They are yours alone: others in a session don't need them. A sample is in examples/ui-mods.
- New renderer: Vulkan, now the default. gs-backend = parallel (or builtin) in imoq.ini, or the launcher, for the old ones.
- Graphics & Display settings in the ` menu (F2): resolution, aspect, filtering, shadows, frame rate, and a HUD layout you can drag.
- Character creation works with the mouse: click or scroll a row to change it, drag your character to turn it.
- Character creation shows your character in 3D, turning, in the colours you pick.
- The mouse in the game's menus: the title, DATALOAD, OPTION, the desktop and its apps, The World's menu and board, and the field menu's lists. Point to move the cursor, click to choose, right-click to go back. Click a volume bar to set it.
- The mouse wheel scrolls mail, the board, news and menu lists.
- Name entry: type your names on the keyboard. Backspace takes a letter off, Return goes to OK.
- Widescreen is on by default (Accessory, or widescreen = false, for 4:3).
- GPU renderer: its resolution follows your window or screen (Auto), and the ` menu's windows grow with it (Menu size in Accessory).

## 2026-11-23
- GPU renderer: sharper. 2x resolution by default, and the PS2's anti-flicker blur is off (Accessory or anti-flicker = true brings it back).
- GPU renderer: no more memory climbing into gigabytes during play.
- Testers: gs-backend = gpu with gpu-report = true in imoq.ini logs what the new renderer still does the old way. Send imoq.log.
- More memory for the game: 128 MB instead of the PS2's 32, so bigger mods and busier servers fit.
- Servers can keep players' characters (--server-saves): there you play and save the server's copy, and your memory card isn't touched.
- Your key for each such server is in server-keys.txt beside the game: keep it, it's your character there.
- Servers can script NPCs that talk, give items and run shops.

## 2026-11-22
- The game runs from its own data now: the first launch builds base.zip from your disc image, then the image isn't needed.
- That folder must be one the game can write to.
- Mods: folders or zips in mods/, over the game's data, in load_order.txt's order. The ` menu (Game) lists them.
- Much faster loading: the disc's speed isn't imitated any more.
- New renderer option: --gs-backend gpu, with --gpu-scale for a sharper picture.
- Old saves are converted to the PS2's layout once, the first time; the originals go to memcard-backup.
- Controls: any key, mouse button, wheel or pad input for each control, up to four each (` menu, Game, Controller).
- Frame interpolation (GPU renderer): fixed holes and dark patches on bodies, and frames between showing up in the frames after.
- The launcher can turn on frame interpolation (Accessory, with the GPU renderer).
- Fixed: the tools menu listed every item twice.
- Online with mods: players must share the mods that change the game (world, story, enemies, items...). Mods that only change looks, sound or wording can differ.
- The lobby shows each session's mods; joining with different ones says which.
- Shared looks: others see your mods' look of your character (its body's model, textures and colours, and its voice), and you see theirs.
- A look is rebuilt from each game's own data and checked first: only models, textures, palettes and voice lines change. Nothing that runs.
- --looks on, send, receive or off. The Online window (F4) shows each player's look.
- The launcher never installs a build older than yours, whatever the update source offers.
- Texture packs (GPU renderer): higher-resolution textures from a mod's textures/ folder or zip. Recolours still work.
- --dump-all-textures writes every texture in the game data, named for packs.
- The F3 report's Copy button says where you were, your party, the options and mods.

## 2026-11-19
- Fixed: crashes after the title screen sat for a while (and after a game over).
- Losing to a story boss is a game over again, as in the game, not a trip to town.
- Fixed: a crash at the end of the last chapter's dungeon (the bracelet's light).
- Fixed: a crash in the last chapter's ending cutscene.
- A party member who fell behind follows the leader all the way down a dungeon's stairs.
- Fixed: the loot window, the hotbar window and menus sometimes ignored clicks for a few seconds after opening.
- Fixed: in a maximized window the overlay's windows (chat, menus) were cut off at the edges.
- Data Drain can go on the hotbar: it drains the locked (or nearest) enemy whose protection is broken.
- Fixed: using an item on another player from the item menu could crash the game.
- Loot: several rolls can be open at once, each with its own buttons and timer.
- HUD size in the ` menu (Game): the map and panels resize at once.
- Antidote and Restorative cure the other player, not just their copy on your screen.
- Fixed: a level-1 falling spell (Rue Zot and others) crashed every player's game.
- VU1 work about a fifth faster: smoother towns and cutscenes on slower machines.
- A Sprite Ocarina takes the whole party out of the dungeon, whoever plays it.
- Party members follow between the two dungeons of an area that has no field.
- Tab locks an enemy, Shift+Tab goes back, Esc lets go. The hotbar attacks only the locked one.
- F1-F3 choose who the hotbar's heals go to.
- The ` key opens a tools menu with every window.
- Trades start from the Party menu's Trade row, and the player asked can turn one down.
- Joining a party further in the story warns you, and offers to catch up first.
- The mouse camera tilts up and down too.
- The launcher can update the game.
- This changelog, on the board.

## 2026-11-17
- Lobby joins work when the host is behind a router.
- A player's new body shows to the party.
- Members catch up on the leader's story they missed.
- Solo areas tell the party why the gate turns it away.
- The party's story is the leader's, played in step on every game.
- Players stand in for the story's characters.
- A hotbar: keys 1-0 use skills and items without a menu.
- Other players' attacks, skills, items and conditions show on their party members.
- The leader's NPC party members show in members' games.
- Trades, mail and board posts between players.
- A lobby server lists sessions.
- The ALTIMIT launcher.
- Mouse look, wheel zoom and a walk key.
- HUD scale option.
- Linux: the name entry no longer crashes.

## 2026-11-16
- Field combat: a party fights the leader's enemies, with experience, drops and loot rolls.
- Knocked-out players, revivals, and no game over online.
- Data Drain on a shared enemy.
- Parties: invitations, gating out together, following the leader between floors.
- Other players as the game's own party members, in their colours and with their weapons.
- Town presence and chat bubbles.
- Character creation, body colours and portraits.
- Widescreen fixes.
