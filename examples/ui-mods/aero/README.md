# Aero

Requires Aura mod level 7. Add `aero.zip` under **Game → Mods**, enable Aero and restart. To load the source directly, point `IMOQ_UI_MOD` at this folder.

## Controls

Press **Start** and choose **Aura Settings** below **Data Drain**, or open **Options → Aura Settings** in either Personal menu. On server fields, the Personal button opens **Live Personal** even during combat. Choose **Original menu** from the window menu for the game's own controls. The left stick moves Kite and the right stick controls the camera when the focused description fits.

| Action | Keyboard and mouse | Controller (default layout) |
| --- | --- | --- |
| Live Personal | P | L2 + Start |
| Navigate menus | Arrows or WASD | D-pad |
| Select | Click, Enter or Space | Confirm |
| Switch tabs or party members | Q / E or click | L1 / R1 |
| Change sections | Tab / Shift+Tab | D-pad |
| Scroll lists | Wheel, PgUp / PgDn, Home / End | Up / Down, Left / Right to move one screen |
| Scroll details | Wheel over the description | Right stick |
| Go back | Esc or Backspace | Cancel |
| Chaos Gate | Left / Right for columns, F to star, Enter to advance or warp | Confirm to advance or warp, Square (Xbox X, Nintendo Y) to star |
| Map and legend | Click the minimap or open Personal → Map | Personal → Map |
| Pin or unpin a quest | Click Pin or Unpin | Confirm on the quest |
| Window options | Right-click | R3 in a menu |
| Use a slot | Click or press 1 through = with the bar’s modifier | Hold a trigger set and press a direction or face button |
| Edit action bar | Right-click a bar or open Personal → Options | Hold L2 or R2 and press Select |
| Target | Click a frame or enemy row, Tab / Shift+Tab for enemies | R2 + L1 for allies, L2 + R1 for enemies |
| Heal target | Ctrl+F1 through Ctrl+F3 | Up / Down with D-pad targeting |
| Release target | Esc | Cancel (opt-in) |
| Auto-attack | R when enabled | R2 + Start |

In **Aura Settings → Controls**, enable **D-pad targeting** to move with the left stick and cycle enemies with Left / Right. Up / Down moves the green cross between party members without losing the enemy lock. For L1 / R1 cycling, enable **Right stick free look** and **Bumper targeting**. These options and **Cancel releases target** are off by default.

## Action bars

- **Edit action bar** — Pick a filled slot, then another to move or swap. Pick the same slot twice to confirm removal. Pick an empty slot to assign an action. **Clear set** and **Clear all** ask first. **Undo** reverses the last edit. **Suggest** fills empty bars only when no assignments exist.
- **Hotbar layout** — Choose Automatic, Controller, Keyboard or Both in Options. Automatic follows the last keyboard or controller input. Using a mouse or touch keeps the layout. Keyboard and controller slots share assignments.
- **Controller** — Hold **L2**, **R2**, **L2 → R2** or **R2 → L2** for four sets of eight slots. For another four sets, tap and release the first trigger, then hold it and finish the same sequence. The active set moves forward. Release either trigger to use the remaining one. Simultaneous presses start on the left.
- **Hold for shortcuts** — In Options, choose **L1 and R1** to swap shoulder pairs. **L1 + Start** opens Live Personal and **L1 + R2** targets the next enemy. Choose **L1, R1, L2 and R2** for one set per button. Tap **L1** or **R1** to switch menu tabs or cycle enemies with bumper targeting enabled.
- **Keyboard** — From the bottom up, the four bars use **1 through =**, **Shift**, **Ctrl** and **Alt**. The first two are visible by default. Under **Personal → Options → Keyboard hotbars**, show or hide each bar and choose its rows and columns. Hidden shortcuts still work. Move each bar separately in the HUD editor.
- **Assign** — Choose a skill or item, select **Assign to action bar**, then press a shortcut or pick a slot. Select **Clear a slot** to remove an assignment. With a mouse, drag actions onto the bar, drag slots to swap them or right-click to clear a slot. Hover a unit to cast on it without changing targets.

**Personal → Options** sets the double-tap window from 50 to 500 ms (default **200 ms** between presses). Disable double-tap hotbars for immediate single taps. When L2 holds shortcuts, its first unused tap offers to move first person to R3 if free. Disable controller shortcuts to restore the game’s held shoulder actions.

## Customization

- Toggle **Core controls** and **Context controls** separately from the system bar or **Personal → Options**.
- **Personal → Options** and **Mods → Aero → Settings** offer automatic, Sony, Xbox, Nintendo and generic glyphs. Choose live or stock portraits. Rebind keyboard shortcuts under **Mods**.
- Drag a window by its header, or anywhere if it has none. Open its menu to change scale or reset position and scale. **Original menu** returns supported interactions to the game.
- Press **Ctrl+F6** or hold **L3** and press **Triangle / Y** in the world to edit the HUD. Drag and scroll, or select a window with the shoulders, move with the left stick or D-pad and scale with the triggers. The top face button resets that window. Cancel or Start finishes.
- On desktop, tap **L3** when unassigned to toggle a pointer. Move with the right stick, click with L1 / LB, right-click with R1 / RB and scroll with the D-pad. Press a trigger, face button, R3, Start or Select to resume play. A supported trackpad also moves the pointer. Tap with one finger to click or two to right-click.
- Select a text box with the controller or press **Start** while editing. Aura uses the system keyboard when available. **F4** switches keyboards. Choose **Use Aura keyboard** in Controls to prefer the built-in one. Use the D-pad or left stick to select a key, L1/R1 to move the caret, L3 for Shift and Start to finish. The bottom row includes accented letters, kana and Hangul. Use the system IME for kanji.

**Personal → Status icons** shows each icon a character can have, with its name and what it does. Icons with no seconds under them come from gear or last until something ends them.

## Playing with others

**Personal → Party** lists online players above member addresses. Select a player, then choose **Invite**. Party leaders can also choose **Remove from party** and confirm within four seconds.

To trade with a nearby party member outside combat, open **Live Personal** (**P** or **L2 + Start** by default) and choose **Party → Ask to trade**.

Press **T** to chat. Plain text and `/s message` go to everyone. Use `/p message` or `/party message` for your party, and `/tell name message` or `/t name message` for one player. Quote names with spaces, as in `/t "Black Rose" Ready?`.

On servers, `/ch` shows your town channel, `/ch 2` moves to channel 2, `/ch new` opens one and `/ch any` picks one with room. Outside a town, they choose your channel in the next one. Staff are marked **[MOD]**, **[GM]** or **[ADMIN]**. With the chat open, right-click a player's line to block or report them.

Party lines are green and marked **[Party]**. Private lines are purple and show **To** or **From**. If a message is refused, edit it in the box and press **Enter** to retry. **Esc** closes the box.

## Lists and saves

**Newest** and **Oldest** use the last addition to a stack or the time a skill was learned. Earlier saves load directly. Entries without history sort as oldest in game order. Keep the entire `memcard` folder, including `dhextNN` and `dhmodNN`, when moving saves.

Existing assignments stay in place. New slots start empty. Slots, locks and the pinned quest stay with the character. Chaos Gate stars use server and word IDs across language changes.

Aero displays dialogue, speech bubbles and choices. Click to advance or use the game’s controls. Tutorials and Gate Hacking retain their native controls. Registration offers the original letter grid. Renderers without a live map texture keep the original minimap.

Aero reads game icons and portraits at runtime. `tools/make_textures.py` generates the glass panels, gauges and buttons. The bundled Droid Sans font comes from Dear ImGui under Apache 2.0.
