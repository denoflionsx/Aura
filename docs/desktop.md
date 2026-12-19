# The desktop

Start `imoq.exe` or `imoq`. On the first run, select all four US disc images to build `base.zip`. Subsequent launches go to the title and then the desktop. Quick Start skips those screens.

## Settings

Click the desktop's **Start** button or press Start on the controller to open **Options**. Select **PC Settings**.

| Page | Settings |
| --- | --- |
| Display | Window, widescreen, renderer, title logo, HUD size and graphics |
| Game | Gameplay, autosave and startup options |
| Data | Game data, saves folder, rebuild and Mods |
| Mods | Enable, disable and reorder installed mods |
| Updates | Check, download and install a game update |

A list longer than the window ends with **More**, which steps through its pages.

Use the mouse or controller. Select **Restart now** when a change requires it. The desktop saves game
settings in `imoq.ini`. See [the web build](web.md) for browser storage and controls.

Switch fullscreen with **Alt+Enter** or the **Display** page. The **Game** page offers three live settings.

- **Quick pickup** skips confirmation for items that fit in the bag.
- **Party orders** keeps skill orders between fights and areas by default. Select **Original** to let them expire.
- **Auto-attack** enables R or L1 + R3 to toggle attacks on an enemy in reach. Moving pauses attacks.

The title screen shows Aura's logo, contributed by sabrielkytori, in place of each volume's. Set
**Display → Title logo** to **Original** for the game's own. The paraLLEl-GS and Built-in renderers
always show the game's own.

Tab cycles enemies, Shift+Tab cycles back and Esc releases the target. Ctrl+F1 through Ctrl+F3
choose Kite or a party member for heals from a mod's hotbar.

## The World

Choose **The World** on the desktop. The sign-in screen has **Play offline**; **Online now**, the lobby's list, with the official server first, then other servers (always on, each a world of its own), then games players host (open while they play), each marked (when there are more than fit, a **More** row shows the next ten); **Host a game** from your PC; and **Join by address** for a server the list doesn't show (type its address and it joins, `dothack.online` for the official one). **Game list from** is the lobby: the official one, `dothack.online`, unless you type another; clear it for none. While a join runs, its row says Joining..., and if it fails, why. See [Online play](online.md) and the [server guide](mmo-admins.md).

## Updates

When the check at start (`update-check`, on by default) finds a release, a notice in the top right corner says so for 15 seconds, and PC Settings' Updates row says "a new version" until it's installed. In **PC Settings → Updates**, check for a release, download it, then choose **Install and restart**. The game checks the download against its `update.json` manifest. Saves, mods and game data stay in the installation. The dedicated server uses [its own updater](mmo-admins.md#updating) and `server-update.json`.
