# Aero

Requires Aura mod level 4. Add `aero.zip` under **Game → Mods**, enable Aero and restart. To load the source directly, point `IMOQ_UI_MOD` at this folder.

## Controls

The game's Personal button opens the regular menu. **Live Personal** keeps the world running. Move with the left stick or WASD. The right stick controls the camera when the focused description fits.

| Action | Keyboard and mouse | Controller |
| --- | --- | --- |
| Live Personal | P | L2 + Start |
| Enter a category or select a row | Click or press Enter | Confirm |
| Switch tabs or party members | Click a tab or portrait | L1 / R1 |
| Scroll lists | Wheel or arrows | Up / Down, Left / Right to move one screen |
| Scroll details | Wheel over the description | Right stick |
| Return to categories, then close | Esc or Backspace in Live Personal | Cancel |
| Chaos Gate lists | Click a row, then Warp or Star. Use arrows and Enter to warp | Confirm to warp, Square (Xbox X, Nintendo Y) to star or unstar |
| Pin or unpin a quest | Click Pin or Unpin | Confirm on the quest |
| Window options | Right-click | R3 in a menu |
| Use a slot | Click or press 1 through =, hold Shift for row two | Hold a trigger set and press a direction or face button |
| Switch banks | Shift+Space or the bank button | L2 + L1 or R2 + R1. With both triggers held, either shoulder |
| Target | Click a frame or enemy row | R2 + L1 for allies, L2 + R1 for enemies |
| Auto-attack | Auto button | R2 + Start |

Each bank has four sets of eight slots. Hold **L2**, **R2**, **L2 → R2** or **R2 → L2**. For the last two, keep the first trigger held. Simultaneous presses count as L2 first. Release either to return to the remaining trigger's set. Keyboard rows share the first 24 slots.

- **Controller** — Highlight a category to preview it. Confirm to enter, then confirm a skill or item. Choose **Assign to action bar** and press the chord or select a slot on the diagram. L1 / R1 switches banks. To remove an assignment, choose **Clear a slot** first.
- **Keyboard and mouse** — Drag a skill or item onto the bar, or choose **Assign to action bar** and click a slot or press its shortcut. Drag slots to swap them. Right-click a slot to clear it. Hover a unit and press a hotkey to cast on it without changing targets.

The first unmodified tap of L2 offers to move first person to R3 if that click is free. Change this under **Personal → System** or disable controller shortcuts to restore the game's held trigger actions.

## Customization

- Toggle **Core controls** and **Context controls** separately from the system bar or **Personal → System**.
- **Personal → System** and **Mods → Aero → Settings** offer automatic, Sony, Xbox, Nintendo and generic glyphs. Choose live or stock portraits. Rebind keyboard shortcuts under **Mods**.
- Open a window's menu to change its scale or reset its position and scale. **Original menu** returns supported interactions to the game.
- Press **Ctrl+F6** or hold **L3** and press **Triangle / Y** in the world to edit the HUD. Drag and scroll, or select a window with the shoulders, move with the left stick or D-pad and scale with the triggers. The top face button resets that window. Cancel or Start finishes.
- On desktop, tap **L3** when unassigned to toggle a pointer. Move with the right stick, click with L1 / LB, right-click with R1 / RB and scroll with the D-pad. A supported trackpad also moves the pointer. Tap with one finger to click or two to right-click.
- Select a text box with the controller or press **Start** while editing. Aura uses the system keyboard when available. **F4** switches keyboards. Choose **Use Aura keyboard** in Controls to prefer the built-in one. Use the D-pad or left stick to select a key, L1/R1 to move the caret, L3 for Shift and Start to finish. The bottom row includes accented letters, kana and Hangul. Use the system IME for kanji.

## Lists and saves

**Newest** and **Oldest** use the last addition to a stack or the time a skill was learned. Earlier saves load directly. Entries without history sort as oldest in game order. Keep the entire `memcard` folder, including `dhextNN` and `dhmodNN`, when moving saves.

Existing assignments stay in place. New slots start empty. Slots, locks and the pinned quest stay with the character. Chaos Gate stars use server and word IDs across language changes.

Aero displays dialogue, speech bubbles and choices. Click to advance or use the game’s controls. Tutorials, Gate Hacking and the registration grid retain their native controls. Renderers without a live map texture keep the original minimap.

Aero reads game icons and portraits at runtime. `tools/make_textures.py` generates the glass panels, gauges and buttons. The bundled Droid Sans font comes from Dear ImGui under Apache 2.0.
