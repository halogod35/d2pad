# Controls

The default button layout of d2pad. Everything in world mode can be remapped in `d2pad.ini` (see [CONFIG.md](CONFIG.md)).

**Button names are Xbox names, by position:** A = bottom, B = right, X = left, Y = top, Select = Back/View. The 8BitDo N30 Pro has Nintendo labels, so its printed **B** is A here, **A** is B, **Y** is X, and **X** is Y.

Two modes switch automatically: **world mode** (walking and fighting) and **UI mode** (a panel, the Esc menu, an NPC menu, or the skill picker is open). Out of game, the pad drives the menus.

All world-mode buttons can be remapped in `d2pad.ini` `[Bindings]` ([CONFIG.md](CONFIG.md#bindings)). The tables show the defaults.

## World mode

| Input | Action | With LT held |
|---|---|---|
| Left stick | Walk (light push) / run (full push); release = stop | (same) |
| Right stick | Aim a held skill at a ground point in that direction (overrides auto-target) | (same) |
| **A** | Interact with the highlighted item / chest / door / NPC / exit / your own corpse; if there is none, or a monster is close, **cast the left skill** | Skill hotkey **F11** (meant for Town Portal) |
| **X** | Skill hotkey **F1** | **F6** |
| **B** | Skill hotkey **F2** (first ends an NPC's speech) | **F7** |
| **Y** | Skill hotkey **F3** | **F8** |
| **RB** | Skill hotkey **F4** | **F9** |
| **RT** | Skill hotkey **F5** | **F10** |
| **LB** | Tap: swap weapons. Hold: show item labels; the right stick then jumps the highlight from label to label and A picks that item | (same) |
| **D-pad** | Belt: Up = column 1, Right = 2, Down = 3, Left = 4 | Give that belt potion to your **mercenary** (= Shift + belt key) |
| **L3** | Character screen | Mercenary inventory |
| **R3** | Inventory | Skill tree |
| **Select** | Automap (on release). Hold + right stick: pan the automap | **Skill picker** (on release) |
| **Start** | Game menu (Esc) (on release) | (same) |
| **Back + Start, hold 1 s** | Failsafe: force world mode | |

- **Skill buttons cast while held** at the auto-target. The stick then only aims. If the target is out of reach of a melee skill, d2pad **runs** you to it (the game's own walk-to-attack would walk, whatever its Run/Walk toggle), then attacks. Ranged skills and spells cast from where you stand. Picking up / using things with A runs too.
- An F-key whose skill is an **aura or passive is only selected**, never cast (a Paladin aura stays on).
- An F-key casts with the hand you assigned it to, exactly like the keyboard F-key.

## UI mode (inventory, stash, cube, vendor, waypoint, character, skill tree, merc, quest log, Charsi's Imbue and Larzuk's Add Sockets, player trade)

| Input | Action |
|---|---|
| D-pad / left stick | Jump the cursor to the next cell, item, slot, or button in that direction (repeats when held) |
| Right stick | Move the cursor freely |
| **A** | Left click (pick up / place / buy / use a button) |
| **X** | Right click (use or drink an item, e.g. a potion or scroll) |
| **Y** | Vendor: sell (Ctrl-click). Stash or cube open: move the item to the other container. Otherwise Shift-click |
| **B** | Close the panel (a real Esc keypress, as from the keyboard). With an item on the cursor: put it back where it came from (never drops it). With the identify cursor up: end it (the panel stays open) |
| **LB / RB** | Previous / next tab (stash pages, vendor tabs, skill-tree pages, waypoint acts); a vendor's missing tabs are skipped (Anya: I, II, IV); swap weapons if the panel has no tabs |
| L3, R3, Select, Start | Keep their bindings, but only for panel actions (inventory, character, skill tree, merc, automap, menu, skill picker); e.g. R3 closes the inventory again |

- **Turbo / repeat filter.** In a panel, a press of A, X, Y, or B that comes sooner than `repeat_min_ms` (150 ms) after the last accepted press of the same button is ignored, so a turbo button or key bounce can't flood the game.
- **One shop click at a time.** In the vendor, trade, stash, and cube panels d2pad sends one A/X/Y click and then waits until the game shows its result (gold changed, the item on the cursor changed, the shop's transaction finished; at most 1.5 s) before it sends the next one. Holding turbo on a vendor item therefore buys at the speed the game confirms, and the log says `shop: click held until the transaction completes …` once.
- **Automap / Select in the shop, stash, or cube does nothing**, exactly like Tab on the keyboard there (the game allows only a few hotkeys while those panels are open; the log says `game input gate 2`).
- The belt is reachable from the inventory: D-pad down to the belt row, Up opens the expanded belt rows.
- With unspent stat points, the character screen's four **+** buttons are targets; A adds one point.
- **Identify.** X on a Tome or Scroll of Identify brings up the game's identify cursor. The D-pad then moves it over the items as usual (every row, the top row included) and **A** identifies the item under it. **B** ends the identify cursor without using it (d2pad right-clicks the empty inventory background, so nothing under the cursor is used), Y does nothing meanwhile. If the panel is closed with the identify cursor still up, the first walk, cast, or interact in the world ends it, as a map click does.
- **Horadric Cube:** the grid, the **Transmute** button (D-pad down from the grid), and the **close** button are targets; Y moves items between the cube and the inventory. The mercenary screen's close button is a target too.
- The waypoint panel opens with the cursor on your current area's row.
- **Charsi's Imbue and Larzuk's Add Sockets** (NPC menu, D-pad + A). The window, the inventory, and the belt are targets. The cursor order is: the item in the inventory, the window's item box (the D-pad comes to the window at the box, never straight to the buttons), then the axe (Imbue / Add Sockets) and then Cancel, both below the box. **A** on the box puts the held item there, and the cursor moves to the axe at once, so a second **A** imbues or sockets the item. **B** with the item on the anvil takes it back to the inventory cell it came from and closes the window. The game's own Esc and Cancel would leave it on the cursor; **A on Cancel** does the same as B. B with the item on the cursor returns it to its cell and keeps the window open.
- **Trading with another player** (multiplayer, in town). A on a nearby player asks to trade (B cancels the request). In the trade window your own offer grid, your inventory, the inventory's gold button, Accept (check mark), and Cancel are targets; the other player's offer is only shown. A puts items in or takes them out, the inventory's gold button opens the gold dialog (as above) for the gold you offer, A on Accept accepts, and B or A on Cancel ends the trade (your items come back).
- **Gold buttons.** The inventory's gold button (drop; with the stash open: deposit) and the stash's Withdraw button are targets.

**The gold dialog** ("How much gold would you like to drop / deposit / withdraw?"). While it is open the pad only drives it:

| Input | Action |
|---|---|
| D-pad / left stick Left / Right | Step x10 / ÷10: 1, 10, 100, 1,000, 10,000, or 100,000. It starts at the largest step that is not above the most you can move; the cursor points at the digit being stepped |
| D-pad / left stick Up / Down | Add / subtract one step, from 0 to the most you can move: your gold for drop and deposit; for withdraw, the stash's gold, but at most what still fits in your inventory (the game's own carry limit, level × 10,000, minus the gold you carry), because the game moves nothing when a withdraw does not fit. Held: repeats, faster after 1.5 s and again after 3 s |
| **X** | Half of the most you can move (rounded down) |
| **Y** | All of it |
| **A** | OK |
| **B** | Cancel |

The dialog opens at the game's own amount (deposit: all your gold; drop and withdraw: empty, which is 0). The keyboard and mouse still work in it (typed digits, Backspace, its arrows, Enter = OK, Esc = Cancel), and d2pad continues from whatever amount they left.

**The shop's Yes/No question.** A *left* click (A) on a vendor item makes the game ask "Buy … ? Yes / No" (X = right click buys without asking). While that question is open the pad only drives it: D-pad Up/Down moves the highlight, **A** answers with the highlighted line (Yes first), **B** = No. Holding turbo A on an item therefore buys one at a time: click, Yes, click, Yes … (the log shows `ui: shop Yes/No prompt open` / `closed … answered by A`).

**Esc menu and NPC dialog menus** use the game's own menu keys:

| Input | Action |
|---|---|
| D-pad / left stick Up / Down | Move the highlight |
| Left / Right | Move a slider (Options) |
| **A** | Select (Enter). At most one Enter per 0.5 s: in game, an extra Enter would open the chat box |
| **B** | Back / close (Esc) |
| Start | Close the Esc menu |

**Hiring a mercenary** (Greiz, Kashya, Asheara, Qual-Kehk: Hire): D-pad Up / Down moves through the "Hire which Mercenary?" list, **A** hires the highlighted one (the same as clicking its row), then the game asks "This Mercenary will replace your current one": **A** = Yes, **B** = No. **B** closes the list.

**Chat box.** In game, Enter opens the chat line. d2pad itself only sends Enter in the Esc and NPC menus (A), and if the chat line still opens right after such an Enter, d2pad closes it again. Whenever the chat line is open, **B or Start closes it** (whatever they are bound to); while it is open the game ignores its hotkeys, so L3/R3/Select do nothing.

## Out-of-game menus (main menu, character select, character creation)

This layout is fixed.

| Input | Action |
|---|---|
| D-pad / left stick | Move to the next button, character slot, or class figure. In the character list, Up / Down at the top or bottom visible row scroll the list one row; the cursor leaves the list only at its end |
| Right stick | Free cursor |
| **A** | Click |
| **B** | Back (Esc). Ignored on the main menu, where Esc would quit the game |
| **Start** (on release) | The screen's OK button, else Enter |
| **LB / RB** | Character select: scroll the list by one page (4 rows) |

On character select, Left / Right in the button row go from button to button: Create New, Convert to Expansion (only when the selected character is a classic one; the game greys it out otherwise), and Delete. Delete and Convert to Expansion ask Yes / No with No highlighted. **B** or **A** on No cancels, and the cursor goes back to the button you pressed (so a Delete pressed by mistake leaves you on Delete). After Yes the cursor goes to the first character in the list.
| A / B / Start on a movie or splash | Skip it (the intro, the act movies, and the Cinematics menu; the button is not passed on to the screen behind) |
| **Back + Start, hold 1 s** | Menu failsafe: reset d2pad's menu state (nothing is clicked) |

## Name entry (Create New Character, while the name box has focus)

| Input | Action |
|---|---|
| D-pad Up / Down | Start a new letter (Up starts at A, Down at Z), then cycle it through A–Z, `-`, `_` |
| D-pad Right | Accept the letter |
| D-pad Left | Delete the last letter |
| **Y** | Upper / lower case (the first letter starts upper case) |
| **X** | Random name |
| Left stick | Still moves to the other controls (class, OK, …) |
| Start | OK |

Names are limited to 15 characters; letters the game refuses are skipped and logged.

## Skill picker (LT + Select)

Opens the game's own skill list for the **right hand**. The cursor starts on your current skill.

| Input | Action |
|---|---|
| D-pad / left stick | Move between the skill icons |
| **X / Y / RB / RT** | Bind the highlighted skill to F1 / F3 / F4 / F5 |
| **LT + X / B / Y / RB / RT** | Bind it to F6 / F7 / F8 / F9 / F10 |
| **LT + A** | Bind it to F11 |
| **B** tap | Close the picker |
| **B** held 0.5 s | Bind it to F2 (see [`b_hold_binds_f2`](CONFIG.md#features)) |
| **A** | Make it your **left skill** (d2pad switches to the left list for you) |
| **LB** | Switch between the right-hand and left-hand list |
| Right stick | Free cursor |

The picker follows your bindings: if you rebind X to `skill_3`, X binds F3 here. Only X, Y, RB, RT, B (each with or without LT), and LT+A bind in the picker.

## Failsafe

If the pad ever seems stuck (a panel or menu that won't close, buttons that do nothing), **hold Back + Start for 1 second**. d2pad then:

1. resets all of its own state (held keys and clicks, casts, walking, cursor snap, shop pacing);
2. **closes what is open**, one step about every 0.1 s: the chat line, then real Esc keypresses alternating with clicks on the open panel's close button (up to 7 steps);
3. returns to world mode **only when the game shows no panel any more**. If a panel still won't close, d2pad **stays in UI mode** (it never walks or casts behind an open panel) and logs `FAILSAFE: gave up …`; close it with the mouse, or leave the game.

Neither Esc nor the automap fires when you let go. The log shows `FAILSAFE: …` lines for every step.

## How the features work

- **Auto-target.** Outside town, a skill button aims at the nearest live hostile monster within `auto_target_range` (15 subtiles) inside ±`cone_degrees` (45°) of the direction you face (the last left-stick direction). A monster right next to you (3 subtiles) counts from any side. If nothing is in that cone, the nearest live hostile in any direction within range is taken. With no target at all the skill is cast in place at a point a few steps ahead (you stand still, you never walk). The right stick overrides it with a manual aim point.
- **Target lock.** While you hold a skill button, the monster it picked first stays the target, even if another one comes closer, until it dies, disappears, or gets farther than range × `lock_range_factor` (22.5 subtiles). Then, still holding, it locks the **nearest** live hostile around you at once (any side; if you are pushing the left stick, the cone in that direction first) and keeps casting. Crossing into another area mid-fight keeps the held skill going. A dead monster is dropped from the lock on the next click (its corpse is never a target), and releasing the button never walks you anywhere.
- **Interact.** The nearest item, chest, shrine, door, portal, well, stash, waypoint, exit, or talkable NPC within `interact_range` (5 subtiles), preferring what is in front of you, is highlighted: the game shows its name or outline itself. A runs there and uses it. If a hostile monster is within `combat_priority_range` (5), A attacks instead. An item you can't pick up (inventory full) is skipped for 10 s.
- **Your corpse.** After a death your corpse is highlighted like an item when you come near it (`<name>'s Corpse`), and A retrieves it, even with monsters close, because your gear is on it. Other players' corpses are never highlighted.
- **Panning the automap.** Hold Select and move the right stick: the automap view moves that way (faster the further you push). If the map is closed it opens first. Letting go of Select after a pan does not close the map; a plain tap of Select still toggles it. The game centres the map on you again each time it opens. Same as the arrow keys on the keyboard, in finer steps. Off with `map_pan = 0`.
- **Picking one item from a pile.** Hold LB: the game shows the item labels. Flick the right stick up / down / left / right and the highlight jumps to the nearest label in that direction (hold the stick to keep stepping); the cursor sits on that label, so the game itself highlights it. A picks up exactly that item. Let go of LB to leave. d2pad reads the label positions from the game's own label layout, so this also works in a pile where the labels are stacked.
- **Mercenary potions.** LT + D-pad gives the potion of that belt column to your mercenary, exactly like Shift + the belt key. The game only lets a mercenary drink healing and rejuvenation potions; with no living mercenary or an empty column nothing is sent (the log says why).
- **Auto-refill.** When you drink a potion from a belt column, d2pad moves a matching potion from your inventory into the belt, the same way Shift+click does. It never takes from the stash or cube, and doesn't act while you trade, use the stash/cube/NPC menu/Esc menu, hold an item on the cursor, or are dead. If you take a belt potion out by hand, that column is left alone until you drink from it again. The game's server picks the exact box. Turn it off with `auto_refill = 0`.
- **Cursor hiding.** In world mode the game's hand cursor is not drawn while the pad is the input you used last. It comes back for panels, for an item on the cursor, and as soon as the real mouse moves. Names, outlines, and monster life bars still show. Turn it off with `hide_cursor = 0`.
- **The real mouse and keyboard keep working.** A real mouse move takes the cursor back until the next pad input.
- **Crash safety.** If the game window goes away, d2pad's thread stops; if the game's main thread has ended but the process is still running 2 s later, d2pad ends the process, so a crashed game never hangs around.

## First-time setup

1. **Bind your skills with the picker.** Press **LT + Select**, move to a skill, press the button you want it on (X = F1, LT+X = F6, …). The game draws the F-key label on the icon. Press **A** on your main attack to make it your left skill (that's what A casts). B closes.
2. **F9/F10/F11 labels.** Binding and casting F9/F10/F11 (LT+RB, LT+RT, LT+A) works without a key, but the game only draws their icon labels if a key is bound to *Skill 9* / *Skill 10* / *Skill 11* in **Options → Configure Controls**. Bind any keys there if you want the labels; it's cosmetic.
3. **Town Portal on LT+A.** With a Tome of Town Portal (or TP scrolls) in your inventory, the game lists *Town Portal* in its skill list. Open the picker (LT+Select), move to the Town Portal icon, and press **LT+A**: it is now on F11, and LT+A opens a portal outside town. There is also an optional action `town_portal` that uses the tome/scroll directly without a skill slot; it is not bound by default, bind it yourself if you want it.
4. **One skill per hotkey.** The game removes a skill from its old hotkey when you bind it to another one. That's game behaviour, not d2pad.
5. **Paladin auras.** Put your attack (e.g. Zeal, Sacrifice) on the **left** hand with A in the picker, and your aura on an F-key button. Pressing the aura's button only selects it, so the aura stays on while you attack with **A** (A never changes your skills). Pressing a button whose skill is a right-hand attack replaces the aura, as in the base game; press the aura's button again afterwards.
6. **Warcries** (Howl, Shout, Battle Orders) are cast like any other skill, not just selected.
7. **Mercenary:** LT+L3 opens its inventory once you have hired one.
