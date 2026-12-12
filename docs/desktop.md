# The desktop

Start `imoq.exe` or `imoq`. On the first run, select all four US disc images to build `base.zip`. Subsequent launches go to the title and then the desktop. Quick Start skips those screens.

## Settings

Click the desktop's **Start** button or press Start on the controller to open **Options**. Select **PC Settings**.

| Page | Settings |
| --- | --- |
| Display | Aspect ratio, UI scale and graphics |
| Game | Gameplay, autosave and startup options |
| Data | Game data, saves folder, rebuild and Mods |
| Mods | Enable, disable and reorder installed mods |
| Updates | Check, download and install a game update |

Use the mouse or controller. Select **Restart now** when a change requires it. The desktop saves game
settings in `imoq.ini`. See [the web build](web.md) for browser storage and controls.

Switch fullscreen with **Alt+Enter** or the **Display** page. The **Game** page offers three live settings.

- **Quick pickup** skips confirmation for items that fit in the bag.
- **Party orders** keeps skill orders between fights and areas by default. Select **Original** to let them expire.
- **Auto-attack** enables R or L1 + R3 to toggle attacks on an enemy in reach. Moving pauses attacks.

Tab cycles enemies, Shift+Tab cycles back and Esc releases the target. Ctrl+F1 through Ctrl+F3
choose Kite or a party member for heals from a mod's hotbar.

## The World

Choose **The World** on the desktop. The sign-in screen lets you log in alone, host a session, join by address (the official server, `dothack.online`, is filled in) or choose a session from a lobby. A failed join leaves the reason on the sign-in screen. See [Online play](online.md) and the [server guide](mmo-admins.md).

## Updates

In **PC Settings → Updates**, check for a release, download it, then choose **Install and restart**. The game checks the download against its `update.json` manifest. Saves, mods and game data stay in the installation. The dedicated server uses [its own updater](mmo-admins.md#updating) and `server-update.json`.
