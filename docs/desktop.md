# The desktop

Start `imoq.exe` or `imoq`. On the first run, select the [four disc images](series.md#game-data) from one region (US, PAL, JP or KR) to build `base.zip`. Subsequent launches go to the title and then the desktop. **Aura Settings → Game → Start in The World** skips those screens.

## Settings

Choose **OPTION → Aura Settings** at the title screen. On the desktop, press Triangle or use **Start → Options → Aura Settings**. In The World, open **Personal → Aura Settings** or press Start and choose **Aura Settings** below **Data Drain**. The example HUDs also have shortcuts. In Aero use **Personal → Options**, in Aether use the **Personal** window, and in Obsidian use **Character**. With older Aero versions, right-click Personal and choose **Original menu**.

| Page | Settings |
| --- | --- |
| Display | Fullscreen, window size, aspect ratio, letterbox and resolution |
| Graphics | Renderer, filtering, MSAA, super-sampling, depth of field, anti-flicker, shadows, field distance and [modern lighting](lighting.md) |
| Frame rate | Frame limit, V-sync and motion |
| HUD | Size, anchoring, position and layout editor |
| Controls | Bindings, gamepad, mouse camera, keyboard and touch |
| Game | Language, gameplay, autosave and Discord |
| System | Startup, title logo and holiday decorations |
| Data | Game data, rebuild, mods and folders |
| Mods and interface | Load order, Aura's own mods, files, updates, UI mod settings, shortcuts and layout |
| Tools | Performance monitor and party members |
| Updates | Check, download and install a game update |

Move up and down or scroll. Use Left/Right to change a value, OK to select and Cancel or right-click to go back. L1/R1 turn pages in long lists and reorder entries in **Mods**. On **Bindings**, use Left/Right to pick a slot, OK to bind it and Square to clear it.

Changes are saved as you go. Choose **Restart now** for settings marked **on restart**. See [the web build](web.md) for browser storage and controls.

Switch fullscreen with **Alt+Enter** or the **Display** page. These **Game** page settings, among others, apply at once.

- **Language** switches text and available artwork. The SDL toolbar also has **Game → Language**.
  To import more [text and artwork](translations.md), select **Language discs** and restart.
- **Quick pickup** skips confirmation for items that fit in the bag, Data Drain's included.
- **Party orders** keeps skill orders between fights and areas by default. Select **Original** to let them expire.
- **Auto-attack** set to **Hold attack** keeps Kite attacking an enemy in reach for as long as you hold the attack button.
  On a keyboard R also turns it on and off, so you don't have to hold; moving pauses that one.

The title screen shows Aura's logo, contributed by sabrielkytori, in place of each volume's. Set
**System → Title logo** to **Original** for the game's own, or a texture pack's. The paraLLEl-GS and Built-in renderers
always show the game's own.

From December 1 to January 6 the root towns but Lia Fail are decorated for winter: trees, lights,
wreaths, snowmen or a snow Grunty, falling snow and snow on the ground, laid over a texture pack's
pictures too. While the story has a town corrupted, its decorations are corrupted with it. At the
Springs of Myst, Monsieur wears a red Christmas hat and Grandpa a green one, and Aura, the girl of the story, wears one in her cutscenes.
To disable the Christmas reskin, press `~` and choose **Game → Holiday decorations → Off**, then restart.
The same setting appears under **Aura Settings → System**. **In season** follows the calendar and **Winter** keeps the decorations on all year.
On December 31 and January 1 they celebrate New Year's as well: confetti falls with the snow, and
fireworks go off over the roofs, with a finale at midnight by your own clock (or when you first come to a
town within the hour after it). Not in the corrupted towns. **New Year's** has them on all year.
The paraLLEl-GS and Built-in renderers show the decorations and falling snow, without the snowy
ground and grey sky.

Tab cycles enemies, Shift+Tab cycles back and Esc releases the target. Ctrl+F1 through Ctrl+F3
choose Kite or a party member for heals from a mod's hotbar.

## Controller targeting and camera

The four options below are off by default under **Aura Settings → Controls** or **Game → Controller**.
Targeting applies during play in fields and dungeons. Menus and trigger shortcuts keep their inputs.

- **D-pad targeting** replaces D-pad movement. Left/right cycle enemies. Up/down cycle Kite and
  party members for hotbar heals and revives without changing the enemy lock. Move with the left stick.
- **Cancel releases target** clears the lock and D-pad selection, restoring the Ctrl+F1–F3 choice.
- **Right stick free look** lets you turn and tilt. Hold R3 and tilt to zoom. R2 resets the camera.
- **Bumper targeting** requires free look. L1/R1 cycle enemies.

**Targeting messages** is on by default. Turn it off to hide "Target: ...", "Heals go to ..." and
"No enemy near.", for the keyboard's targeting too.

## Controller pointer

When L3 is unassigned, click it to toggle the pointer. Move with the right stick and scroll
with the D-pad. L1/LB clicks and R1/RB right-clicks. Press a trigger, face button, R3,
Start or Select to resume play. On a trackpad,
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

When the check at start (`update-check`, on by default) finds a release, a notice in the top right corner says so for 15 seconds, and Aura Settings' Updates row says "a new version" until it's installed. In **Aura Settings → Updates**, check for a release, download it, then choose **Install and restart**. The game checks the download against its `update.json` manifest. Saves, mods and game data stay in the installation. The dedicated server uses [its own updater](mmo-admins.md#updating) and `server-update.json`.
