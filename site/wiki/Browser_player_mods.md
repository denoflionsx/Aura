# Mods in the browser player

The [browser player](../play/) reads the same `mods` folder as the Windows and Linux versions: its folders, zips and texture packs. Nothing is uploaded. Files are read from your disk as the game needs them.

## Choosing the folder

On the player's start screen, under **Mods folder**, click **Choose folder** and pick the native game's `mods` folder.

- In Chrome and Edge the page remembers the folder, and asks to read it again at each visit.
- In other browsers, choose it at each visit.

Turn mods on and off in **Aura Settings**, **Data**, **Mods**. Your choices are kept in the browser with your saves, and apply at the next start (**Restart now**).

## What works

| | Browser player |
|---|---|
| Folder and zip mods (text, models, sound, cutscenes) | Yes |
| UI mods (Lua) | Yes, drawn by WebGPU. `` ` `` opens their window: load again, move windows, settings, hotkeys. |
| The minimap picture and model portraits for UI mods | Yes |
| Blender edits and imported characters | Yes. Packed model files are kept in the browser, so the next start doesn't pack them again. |
| Texture packs | Yes |
| Online play | Yes: see [[#Playing online]]. |
| New bodies and shared looks | In the build, not yet tested in the browser. |

## Playing online

The browser player joins an Aura server, as the native game does. Browsers can't use the game's own connection, so it joins the server's WebSocket instead. Servers take browser players and native players in the same world.

1. On the start screen, **Online server** has the official server, `wss://dothack.online/imoq`, filled in. To join another, put its address there:
   - `wss://server.example/imoq`, the address the server's host gives you;
   - or just `server.example`, which the page turns into `wss://server.example/imoq` (`ws://` when the page itself isn't served over https).
2. Start the game. It joins the server as it starts, and you go online when you enter The World.

The page remembers the last address, and a link can give one: `play/?server=server.example`. Clear the box to play alone; the page remembers that too. The World page on the game's desktop lists the servers and games online (the official server first), and can also join a server by its address.

In the game the online windows are the native ones: the session window (F4), your look (F7), chat (T), mail (F6) and the board (F8). The `` ` `` window has buttons for them too.

> **Note** Your game data and the mods everyone must share have to match the server's, as in the native game. See [[Mods_online]].

### From a lobby's list

A lobby lists the servers that are up. Give the player the lobby's address with a link, `play/?lobby=lobby.example`, or type it in the lobby field on The World page of the game's desktop (it's kept for the next start). The World page and the session window (F4) then list the servers.

A browser joins a listed server at the WebSocket address the server gives the lobby. Servers that don't give one, and sessions hosted from a player's game, show **No browsers**: join those from the Windows or Linux game.

The browser can't host a session.

### Your characters on servers

A server that keeps characters knows you by a key your game makes the first time you join it. The browser keeps these keys with your saves, in its storage for the site. Clearing the site's data, or playing in a private window, loses them, and the server then sees a new player.

**Download saves**, under the saves on the start screen, gives a zip with your saves and `server-keys.txt`. Keep it. To play your characters in another browser, choose that zip as the **Memory card ZIP**. To play them in the Windows or Linux game, put `server-keys.txt` beside the game. Each site address has its own storage, so a player at a different address counts as a different browser.

On an MMO server there's an easier way: on the device that has your characters choose **Link another device**, and on the other choose **Enter a link code**. The code works once, for 10 minutes. Never give it to anyone else.

## Your folder is never written

The game writes some files beside a mod's files: a glTF import's converted pictures, the unpacked copy of a zipped mod. In the browser those go to memory for that session, and to the browser's own storage, never into your folder.

## See also

- [[Getting_started]]
- [[UI_mods]]
