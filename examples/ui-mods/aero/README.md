# Aero

Requires Aura mod level 5. Add `aero.zip` under **Game → Mods**, enable Aero and restart. To load the source directly, point `IMOQ_UI_MOD` at this folder.

## Controls

On a server field, the Personal button opens **Live Personal**, including during combat. Choose **Original menu** from the window menu for the game's own controls. Move with the left stick or WASD. The right stick controls the camera when the focused description fits.

| Action | Keyboard and mouse | Controller |
| --- | --- | --- |
| Live Personal | P | L2 + Start |
| Cycle Personal categories | Up / Down | Up / Down |
| Enter a category or select a row | Click or press Enter | Confirm |
| Switch tabs or party members | Click a tab or portrait | L1 / R1 |
| Scroll lists | Wheel or arrows | Up / Down, Left / Right to move one screen |
| Scroll details | Wheel over the description | Right stick |
| Return to categories, then close | Esc or Backspace in Live Personal | Cancel |
| Chaos Gate lists | Click a row, then Warp or Star. Use arrows and Enter to warp | Confirm to warp, Square (Xbox X, Nintendo Y) to star or unstar |
| Pin or unpin a quest | Click Pin or Unpin | Confirm on the quest |
| Window options | Right-click | R3 in a menu |
| Use a slot | Click or press 1 through = with the bar’s modifier | Hold a trigger set and press a direction or face button |
| Target | Click a frame or enemy row | R2 + L1 for allies, L2 + R1 for enemies |
| Auto-attack | R when enabled | R2 + Start |

## Action bars

- **Controller** — Hold **L2**, **R2**, **L2 → R2** or **R2 → L2** for four sets of eight slots. For another four sets, tap and release the first trigger, then hold it and finish the same sequence. The active set moves forward. Release either trigger to use the remaining one. Simultaneous presses start on the left.
- **Keyboard** — From the bottom up, the four bars use **1 through =**, **Shift**, **Ctrl** and **Alt**. The first two are visible by default. Under **Personal → Options → Keyboard hotbars**, show or hide each bar and choose its rows and columns. Hidden shortcuts still work. Move each bar separately in the HUD editor.
- **Assign** — Choose a skill or item, select **Assign to action bar**, then press a shortcut or pick a slot. Select **Clear a slot** to remove an assignment. With a mouse, drag actions onto the bar, drag slots to swap them or right-click to clear a slot. Hover a unit to cast on it without changing targets.

**Personal → Options** sets the double-tap window from 50 to 500 ms (default **200 ms** between presses). Disable double-tap hotbars for immediate single taps. The first unused L2 tap offers to move first person to R3 if free. Disable controller shortcuts to restore the game’s held trigger actions.

## Customization

- Toggle **Core controls** and **Context controls** separately from the system bar or **Personal → Options**.
- **Personal → Options** and **Mods → Aero → Settings** offer automatic, Sony, Xbox, Nintendo and generic glyphs. Choose live or stock portraits. Rebind keyboard shortcuts under **Mods**.
- Drag a window by its header, or anywhere if it has none. Open its menu to change scale or reset position and scale. **Original menu** returns supported interactions to the game.
- Press **Ctrl+F6** or hold **L3** and press **Triangle / Y** in the world to edit the HUD. Drag and scroll, or select a window with the shoulders, move with the left stick or D-pad and scale with the triggers. The top face button resets that window. Cancel or Start finishes.
- On desktop, tap **L3** when unassigned to toggle a pointer. Move with the right stick, click with L1 / LB, right-click with R1 / RB and scroll with the D-pad. A supported trackpad also moves the pointer. Tap with one finger to click or two to right-click.
- Select a text box with the controller or press **Start** while editing. Aura uses the system keyboard when available. **F4** switches keyboards. Choose **Use Aura keyboard** in Controls to prefer the built-in one. Use the D-pad or left stick to select a key, L1/R1 to move the caret, L3 for Shift and Start to finish. The bottom row includes accented letters, kana and Hangul. Use the system IME for kanji.

## Lists and saves

**Newest** and **Oldest** use the last addition to a stack or the time a skill was learned. Earlier saves load directly. Entries without history sort as oldest in game order. Keep the entire `memcard` folder, including `dhextNN` and `dhmodNN`, when moving saves.

Existing assignments stay in place. New slots start empty. Slots, locks and the pinned quest stay with the character. Chaos Gate stars use server and word IDs across language changes.

Aero displays dialogue, speech bubbles and choices. Click to advance or use the game’s controls. Tutorials and Gate Hacking retain their native controls. Registration offers the original letter grid. Renderers without a live map texture keep the original minimap.

Aero reads game icons and portraits at runtime. `tools/make_textures.py` generates the glass panels, gauges and buttons. The bundled Droid Sans font comes from Dear ImGui under Apache 2.0.
