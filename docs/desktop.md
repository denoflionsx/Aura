# The desktop

Start `imoq.exe` or `imoq`. On the first run, select the [four disc images](series.md#game-data) from one region (US, PAL, JP or KR) to build `base.zip`. Subsequent launches go to the title and then the desktop. **PC Settings → Game → Start in The World** skips those screens.

## Settings

Click the desktop's **Start** button or press Start on the controller to open **Options**. Select **PC Settings**.

| Page | Settings |
| --- | --- |
| Display | Window, widescreen, renderer, title logo, holiday decorations, HUD size and graphics |
| Game | Language, gameplay, autosave, Discord status and startup options |
| Data | Game data, saves folder, rebuild and Mods |
| Mods | Enable, disable and reorder installed mods |
| Updates | Check, download and install a game update |

A list longer than the window ends with **More**, which steps through its pages.

Use the mouse or controller. Select **Restart now** when a change requires it. The desktop saves game
settings in `imoq.ini`. See [the web build](web.md) for browser storage and controls.

Switch fullscreen with **Alt+Enter** or the **Display** page. These **Game** page settings, among others, apply at once.

- **Language** switches text and available artwork. The SDL toolbar also has **Game → Language**.
  To import more [text and artwork](translations.md), select **Language discs** and restart.
- **Quick pickup** skips confirmation for items that fit in the bag, Data Drain's included.
- **Party orders** keeps skill orders between fights and areas by default. Select **Original** to let them expire.
- **Auto-attack** set to **Hold attack** keeps Kite attacking an enemy in reach for as long as you hold the attack button.
  On a keyboard R also turns it on and off, so you don't have to hold; moving pauses that one.

The title screen shows Aura's logo, contributed by sabrielkytori, in place of each volume's. Set
**Display → Title logo** to **Original** for the game's own, or a texture pack's. The paraLLEl-GS and Built-in renderers
always show the game's own.

From December 1 to January 6 the root towns but Lia Fail are decorated for winter: trees, lights,
wreaths, snowmen or a snow Grunty, falling snow and snow on the ground, laid over a texture pack's
pictures too. While the story has a town corrupted, its decorations are corrupted with it. At the
Springs of Myst, Monsieur wears a red Christmas hat and Grandpa a green one, and Aura, the girl of the story, wears one in her cutscenes. **Display
→ Holiday decorations** turns it **Off** or keeps it on all year (**Winter**), from the next start.
On December 31 and January 1 they celebrate New Year's as well: confetti falls with the snow, and
fireworks go off over the roofs, with a finale at midnight by your own clock (or when you first come to a
town within the hour after it). Not in the corrupted towns. **New Year's** has them on all year.
The paraLLEl-GS and Built-in renderers show the decorations and falling snow, without the snowy
ground and grey sky.

Tab cycles enemies, Shift+Tab cycles back and Esc releases the target. Ctrl+F1 through Ctrl+F3
choose Kite or a party member for heals from a mod's hotbar.

## Controller pointer

When L3 is unassigned, click it to toggle the pointer. Move with the right stick and scroll
with the D-pad. The left shoulder clicks and the right shoulder right-clicks. On a trackpad,
swipe to move, tap to click or tap with two fingers to right-click. Configure **Controller
cursor** and **Trackpad** in Controls.

## Controller text entry

Select a text field with the controller or press **Start** while editing. Aura opens the system
keyboard when available. Press **F4** to switch keyboards or choose **Use Aura keyboard** in Controls.

On Aura's keyboard, use the D-pad or left stick to select a key. The bottom face button types,
left erases, top inserts a space and right cancels. Use L3 for Shift, the shoulders to move
the caret and Start to finish.

Choose **é** for accents, **あ** for kana or **한** for Hangul. Shift shows small and voiced kana.
**ア** switches to katakana. For Hangul, choose the initial, vowel and completed syllable.
The first choice has no final consonant. Use the system IME for kanji.

## The World

Choose **The World** on the desktop. The sign-in screen has **Play offline**; **Online now**, the lobby's list, with the official server first, then other servers (always on, each a world of its own), then games players host (open while they play), each marked (when there are more than fit, a **More** row shows the next ten); **Host a game** from your PC; and **Join by address** for a server the list doesn't show (type its address and it joins, `dothack.online` for the official one). **Game list from** is the lobby: the official one, `dothack.online`, unless you type another; clear it for none. While a join runs, its row says Joining..., and if it fails, why. See [Online play](online.md) and the [server guide](mmo-admins.md).

## Updates

When the check at start (`update-check`, on by default) finds a release, a notice in the top right corner says so for 15 seconds, and PC Settings' Updates row says "a new version" until it's installed. In **PC Settings → Updates**, check for a release, download it, then choose **Install and restart**. The game checks the download against its `update.json` manifest. Saves, mods and game data stay in the installation. The dedicated server uses [its own updater](mmo-admins.md#updating) and `server-update.json`.
